//
// export.h -- File > Export (Ctrl+Shift+E) and File > Print (Ctrl+P), docs/DESIGN-CARNET.md screen n: a page, a section
// or a notebook drawn into Letters' PDF writer (../letters/pdfwrite.h: the fonts embedded as subsets, the text stays
// text, selectable and searchable), or into PrinterKit's PrintWriter (pdfprint.h: the same drawing goes to the printer).
//
// A page of notes is wider and longer than paper: it is scaled to fit the sheet's width (never enlarged), then cut into
// A4 sheets (cut between lines of text, a table's rows, objects; an image cut only if it is longer than a sheet) or kept as one long
// page. The colours are Givre's (the paper is white, or the page's colour if asked); a secured passage is exported
// masked (its dots), never in clear; each page is a bookmark (under its section's, for a notebook).
//
#ifndef _folio_export_h
#define _folio_export_h

#include "../letters/pdfwrite.h"
#include <pdfprint.h>

namespace fo {

static const int A4W_PX = 794, A4H_PX = 1123, EX_MARGIN = 40;	// (an A4 sheet at 96 px an inch)
static const float EX_LONG_MAX = 14000.0f;		// (a PDF page: 200 inches at most, in points)

struct ExOpts
{
	bool longPage;			// one long page for each page of notes (else A4 sheets)
	bool color;			// the page's colour and rule lines on the paper
};

// ---- the fonts' files (UIKit's DejaVu, as Letters embeds them: UFN_* order) ------------------------------------------
static const char *const EX_FACE_FILE[TF_FACES] = { "DejaVuSans", "DejaVuSans-Bold", "DejaVuSansMono", "DejaVuSans-Oblique", "DejaVuSans-BoldOblique",
	"DejaVuSansMono-Bold", "DejaVuSerif", "DejaVuSerif-Bold", "DejaVuSerif-Italic", "DejaVuSerif-BoldItalic" };
static struct { char *data; int len; const unsigned char *cmap; bool tried; } s_exTtf[TF_FACES];
static inline unsigned ex_be16 (const unsigned char *p) { return (unsigned) p[0] << 8 | p[1]; }
static inline unsigned ex_be32 (const unsigned char *p) { return (unsigned) p[0] << 24 | (unsigned) p[1] << 16 | (unsigned) p[2] << 8 | p[3]; }
static bool ex_ttf (int face)
{
	if (face < 0 || face >= TF_FACES) return false;
	if (s_exTtf[face].tried) return s_exTtf[face].cmap != 0;
	s_exTtf[face].tried = true;
#if defined(__x86_64__)
	std::string path = std::string ("/res/fonts/") + EX_FACE_FILE[face] + ".ttf";
#else
	std::string path = std::string ("/fonts/") + EX_FACE_FILE[face] + ".ttf";
#endif
	s_exTtf[face].data = read_all (path, &s_exTtf[face].len);
	const unsigned char *b = (const unsigned char *) s_exTtf[face].data;
	int len = s_exTtf[face].len;
	if (!b || len < 12) return false;
	int n = (int) ex_be16 (b + 4);
	for (int i = 0; i < n && 12 + i * 16 + 16 <= len; i++)
	{
		const unsigned char *e = b + 12 + i * 16;
		if (memcmp (e, "cmap", 4)) continue;
		unsigned off = ex_be32 (e + 8);
		if (off + 4 > (unsigned) len) return false;
		const unsigned char *c = b + off;
		int k = (int) ex_be16 (c + 2);
		for (int j = 0; j < k && off + 4 + j * 8 + 8 <= (unsigned) len; j++)
		{
			const unsigned char *r = c + 4 + j * 8;
			unsigned so = off + ex_be32 (r + 4);
			if (so + 14 > (unsigned) len) continue;
			const unsigned char *st = b + so;
			if (ex_be16 (st) == 4 && ((ex_be16 (r) == 3 && ex_be16 (r + 2) == 1) || ex_be16 (r) == 0)) { s_exTtf[face].cmap = st; return true; }
		}
	}
	return false;
}
static unsigned ex_gid (const unsigned char *m, unsigned cp)	// (a cmap of format 4)
{
	if (cp > 0xFFFF) return 0;
	int seg = (int) ex_be16 (m + 6) / 2;
	const unsigned char *ends = m + 14, *starts = ends + seg * 2 + 2, *deltas = starts + seg * 2, *ranges = deltas + seg * 2;
	for (int i = 0; i < seg; i++)
	{
		if (cp > ex_be16 (ends + i * 2)) continue;
		unsigned st = ex_be16 (starts + i * 2);
		if (cp < st) return 0;
		unsigned ro = ex_be16 (ranges + i * 2);
		if (!ro) return (cp + ex_be16 (deltas + i * 2)) & 0xFFFF;
		unsigned g = ex_be16 (ranges + i * 2 + ro + (cp - st) * 2);
		return g ? (g + ex_be16 (deltas + i * 2)) & 0xFFFF : 0;
	}
	return 0;
}

// ---- the drawing: page pixels to the sheet's points ------------------------------------------------------------------
struct Ex
{
	pdfw::Writer *w;
	int fid[TF_FACES];		// each face's font in the writer (-2: not yet asked)
	float k;			// points per page pixel (0.75 at 100 %, less when the page is wider than the sheet)
	float ox;			// the page's left edge drawn (page pixels)
	float body;			// a sheet's height (page pixels)
	float top, bot;			// the part of the page on the sheet being drawn (page pixels)
	float sheetW, sheetH;		// the sheet (points)
	int sheets;
	std::vector<float> brk;		// each sheet's top (page pixels), and the page's bottom after the last
};
static float ex_x (const Ex &e, float x) { return (x - e.ox) * e.k + EX_MARGIN * 0.75f; }
static float ex_y (const Ex &e, float y) { return (y - e.top) * e.k + EX_MARGIN * 0.75f; }
static bool ex_on (const Ex &e, float y) { return y >= e.top && y < e.bot; }
static bool ex_space (unsigned cp) { return cp == ' ' || (cp >= 0x2000 && cp <= 0x200B) || cp == 0xA0 || cp == 0x202F; }
static int ex_font (Ex &e, int face)
{
	if (face < 0 || face >= TF_FACES) return -1;
	if (e.fid[face] == -2) e.fid[face] = ex_ttf (face) ? e.w->add_font ((const unsigned char *) s_exTtf[face].data, (unsigned) s_exTtf[face].len) : -1;
	return e.fid[face];
}

// One character of a face, its pen at (x, baseline) of the page.
static void ex_char (Ex &e, int face, float px, float x, float base, unsigned cp, unsigned rgb)
{
	if (ex_space (cp) || cp < 0x20) return;
	int f = ex_font (e, face);
	if (f < 0) return;
	e.w->glyph (f, px * e.k, ex_x (e, x), ex_y (e, base), ex_gid (s_exTtf[face].cmap, cp), cp, rgb);
}
// A text in UIKit's measures (a label, a cell), each character where ui_text would put it.
static void ex_text (Ex &e, const std::string &s, int face, int px, float x, float base, unsigned rgb)
{
	if (!ex_on (e, base) || s.empty ()) return;
	long font = ui_font_get (face);
	unsigned *u = new unsigned[s.size () + 1];
	int n = utf8_cps (s, u, (int) s.size () + 1), byte = 0;
	for (int i = 0; i < n; i++)
	{
		float dx = byte ? (float) ui_text_prefix ((long) s.c_str (), byte, px, font) : 0.0f;
		ex_char (e, face, (float) px, x + dx, base, u[i], rgb);
		char t[8]; byte += tf_utf8 (u[i], t);
	}
	delete[] u;
}
static void ex_rect (Ex &e, float x, float y, float w, float h, unsigned rgb)
{
	if (y + h <= e.top || y >= e.bot || w <= 0 || h <= 0) return;
	float y0 = wmax (y, e.top), y1 = wmin (y + h, e.bot);
	e.w->fill_rect (ex_x (e, x), ex_y (e, y0), w * e.k, (y1 - y0) * e.k, rgb);
}
static void ex_frame (Ex &e, float x, float y, float w, float h, unsigned rgb)
{
	ex_rect (e, x, y, w, 1, rgb); ex_rect (e, x, y + h - 1, w, 1, rgb);
	ex_rect (e, x, y, 1, h, rgb); ex_rect (e, x + w - 1, y, 1, h, rgb);
}

// A table's cells: their shading, their lines (rows on the sheet of their top).
static void ex_table (Ex &e, Box *b, const Table *t)
{
	float ox = b->x + t->x64 / 64.0f, oy = (float) b->y;
	unsigned line = t->bcolor == AUTO ? 0x9AA3AF : t->bcolor & 0xFFFFFF;
	int nr = t->nrows, nc = t->ncols;
	for (int r = 0; r < nr; r++)
	{
		if (!ex_on (e, oy + t->rowY64[r] / 64.0f)) continue;
		for (int c = 0; c < nc; c++)
		{
			const TCell &cl = tcell (t, r, c);
			if (cl.covered) continue;
			int ce = wmin (c + (int) cl.cs, nc), re = wmin (r + (int) cl.rs, nr) - 1;
			float x0 = ox + t->colX64[c] / 64.0f, x1 = ox + t->colX64[ce] / 64.0f;
			float y0 = oy + t->rowY64[r] / 64.0f, y1 = oy + (t->rowY64[re] + t->rowH64[re]) / 64.0f;
			if (cl.fill != AUTO) ex_rect (e, x0, y0, x1 - x0, y1 - y0, cl.fill & 0xFFFFFF);
			if (t->border == TB_ALL) ex_frame (e, x0, y0, x1 - x0 + 1, y1 - y0 + 1, line);
			else if (t->border == TB_ROWS) { ex_rect (e, x0, y0, x1 - x0, 1, line); ex_rect (e, x0, y1, x1 - x0, 1, line); }
		}
	}
	if (t->border == TB_OUTER)
		ex_frame (e, ox, oy + t->rowY64[0] / 64.0f, t->colX64[nc] / 64.0f + 1, (t->rowY64[nr - 1] + t->rowH64[nr - 1] - t->rowY64[0]) / 64.0f + 1, line);
}

// A note container: its lines, as the screen draws them (Givre's colours).
static void ex_box (Ex &e, Box *b)
{
	Doc *d = box_doc (b);
	layout_use (d);
	box_layout (b);
	for (int i = 0; i < d->n; i++)
		if (in_table (d->p[i]) && (i == 0 || d->p[i - 1]->pf.tbl != d->p[i]->pf.tbl))
			if (const Table *t = para_table (*d, d->p[i])) ex_table (e, b, t);
	Span urls[16];
	for (int i = 0; i < d->n; i++)
	{
		const Para *q = d->p[i];
		const float bx = b->x + para_dx64 (q) / 64.0f;		// (a cell's inside, or the box's left edge)
		float ptop = b->y + b->py[(size_t) i] / 64.0f;
		if (ptop + q->h64 / 64.0f < e.top || ptop >= e.bot) continue;
		int nu = find_urls (q, urls, 16);
		int tg = q->pf.tag & 0x7F;
		bool done = tg == TAG_TODO && (q->pf.tag & 0x80);
		for (int l = 0; l < q->nln; l++)
		{
			const Line &ln = q->ln[l];
			float base = ptop + (ln.y64 + ln.base64) / 64.0f;
			if (!ex_on (e, base)) continue;
			auto xAt = [&] (int k) { return (float) (k < ln.end ? q->xs[k] : k == q->len ? wmax (q->xs[k], ln.xEnd64) : ln.xEnd64) / 64.0f; };
			if (l == 0 && tg && tg < TAG_COUNT)						// the tag
			{
				float tx = bx - (float) TAG_X;
				unsigned c = TAG_COLORS[tg];
				if (tg == TAG_TODO)
				{
					if (done) { ex_rect (e, tx, base - 13, 16, 16, c); ex_char (e, UFN_BOLD, 13, tx + 2, base, 0x2713, 0xFFFFFF); }
					else ex_frame (e, tx, base - 13, 16, 16, 0x8A93A0);
				}
				else if (tg == TAG_QUESTION) { ex_rect (e, tx + 1, base - 12, 14, 14, c); ex_char (e, UFN_BOLD, 12, tx + 4, base, '?', 0xFFFFFF); }
				else ex_text (e, TAG_GLYPHS[tg], UFN_SANS, 16, tx, base + 1, c);
			}
			if (l == 0 && q->pf.list)							// the list's marker
			{
				unsigned mk[16]; int mn = list_marker (q, mk);
				TFont *f = cf_font (marker_font_cf (q));
				float mx = bx + tw2px64 (wmax (0, q->pf.left + q->pf.first)) / 64.0f;
				for (int k = 0; k < mn && f; k++) { ex_char (e, f->face, f->size64 / 64.0f, mx, base, mk[k], done ? 0x5F6877 : 0x14171C); mx += tf_advance (f, mk[k]) / 64.0f; }
			}
			for (int k = ln.start; k < ln.end; k++)
			{
				const CharFmt &cf = d->fmt[q->cf[k]];
				int raise = 0; TFont *f = cf_font (q->cf[k], &raise);
				if (!f) continue;
				float x = bx + q->xs[k] / 64.0f, x1 = bx + xAt (k + 1), y = base + raise / 64.0f, sz = f->size64 / 64.0f;
				float asc = f->ascent / 64.0f, hgt = (f->ascent + f->descent) / 64.0f;
				unsigned c = q->ch[k];
				if (c == FIELD_CHAR)								// a secured passage: its dots, in a frame
				{
					ex_rect (e, x, base - asc - 2, x1 - x, hgt + 4, 0xC9D0DA);
					ex_rect (e, x + 1, base - asc - 1, x1 - x - 2, hgt + 2, 0xEEF1F5);
					unsigned t[80]; int tn = field_chars (q, k, 0, t, 80);
					float fx = x;
					for (int j = 0; j < tn; j++) { ex_char (e, f->face, sz, fx, y, t[j], 0x4C5563); fx += tf_advance (f, t[j]) / 64.0f; }
					continue;
				}
				int lk = link_kind (urls, nu, k);
				unsigned col = done ? 0x5F6877 : lk == 1 ? 0x1F5FC8 : lk == 3 ? 0x6B3FC4 : lk == 2 ? 0x5F6877 : cf.color == AUTO ? 0x14171C : cf.color & 0xFFFFFF;
				if (cf.hilite != AUTO) ex_rect (e, x, y - asc, x1 - x, hgt, cf.hilite & 0xFFFFFF);
				if (c == '\t' || c == 0x0B || c == OBJ_CHAR) continue;
				ex_char (e, f->face, sz, x, y, c, col);
				float th = wmax (1.0f, f->ulThick / 64.0f);
				if ((cf.flags & CF_UNDER) || lk == 1 || lk == 3) ex_rect (e, x, base + wmax (1, f->ulPos >> 6), x1 - x, th, col);
				if ((cf.flags & CF_STRIKE) || done) ex_rect (e, x, base - f->xHeight / 128.0f, x1 - x, th, col);
			}
			for (int u = 0; u < nu; u++)							// the web's addresses: links in the PDF
				if (urls[u].kind == 1 && urls[u].a < ln.end && urls[u].b > ln.start)
				{
					int a = wmax (urls[u].a, ln.start), z = wmin (urls[u].b, ln.end);
					float x0 = bx + q->xs[a] / 64.0f, x1 = bx + xAt (z);
					std::string url = para_slice (q, urls[u].a, urls[u].b);
					if (url.compare (0, 4, "www.") == 0) url = "https://" + url;
					e.w->link_uri (ex_x (e, x0), ex_y (e, ptop + ln.y64 / 64.0f), (x1 - x0) * e.k, ln.h64 / 64.0f * e.k, url.c_str ());
				}
		}
	}
}
static void ex_image (Ex &e, Box *b)
{
	float y = (float) b->y;
	if (!ex_on (e, y)) return;
	image_load (b);
	if (!b->px) { ex_frame (e, (float) b->x, y, (float) b->w, (float) b->h, 0xB8BFC9); ex_text (e, b->name, UFN_SANS, 12, b->x + 8.0f, y + 20, 0x4C5563); return; }
	int ph = b->ih;							// (at the sheet's foot, the image is cut)
	if (y + b->h > e.bot) ph = wclamp ((int) (b->ih * (e.bot - y) / b->h), 1, b->ih);
	e.w->image (b->px, b->iw, ph, ex_x (e, (float) b->x), ex_y (e, y), b->w * e.k, (float) b->h * ph / b->ih * e.k);
}
static void ex_file (Ex &e, Box *b)
{
	if (!ex_on (e, (float) b->y)) return;
	float x = (float) b->x, y = (float) b->y;
	ex_frame (e, x + 44, y + 6, 44, 54, 0xB8BFC9);
	ex_rect (e, x + 74, y + 7, 13, 12, 0xE3E8EF);
	std::string ext = file_ext (b->name), up = ext;
	for (char &c : up) c = (char) (c >= 'a' && c <= 'z' ? c - 32 : c);
	if (up.empty ()) up = "?";
	ex_rect (e, x + 40, y + 34, 36, 16, file_color (ext));
	long fb = ui_font_get (UFN_BOLD), fn = ui_font_get (UFN_SANS);
	ex_text (e, up, UFN_BOLD, 10, x + 40 + (36 - (int) ui_text_width ((long) up.c_str (), 10, fb)) / 2, y + 46, 0xFFFFFF);
	int nw = (int) ui_text_width ((long) b->name.c_str (), 12, fn);
	ex_text (e, b->name, UFN_SANS, 12, x + wmax (4, (132 - nw) / 2), y + 80, 0x14171C);
	std::string sz = size_text (b->size);
	ex_text (e, sz, UFN_SANS, 12, x + (132 - (int) ui_text_width ((long) sz.c_str (), 12, fn)) / 2, y + 98, 0x5F6877);
}
static void ex_sheet (Ex &e, Box *b)
{
	if (b->y >= e.bot || b->y + b->h < e.top) return;
	SheetObj *o = sheet_obj (b);
	ss::Sheet *s = o ? sheet_of (o) : 0;
	if (!s) return;
	int R, C; sheet_extent (b, o, &R, &C);
	float y = (float) b->y, right = (float) b->x;
	for (int c = 0; c < C; c++) right += ss::col_w (s, c);
	for (int r = 0; r < R; r++)
	{
		int h = ss::row_h (s, r);
		float x = (float) b->x;
		if (!ex_on (e, y)) { y += h; continue; }			// (a row: on the sheet of its top)
		for (int c = 0; c < C; c++)
		{
			int w = ss::col_w (s, c);
			ss::Cell *xc = s->cells.get (r, c);
			const ss::Style &st = ss::cell_style (o->book, s, xc, r, c);
			if (st.fill != ss::AUTO) ex_rect (e, x, y, (float) w, (float) h, st.fill & 0xFFFFFF);
			ss::Shown sh; ss::cell_shown (o->book, s, xc, sh, 24);
			if (sh.text[0])
			{
				int px = wclamp (st.size * 4 / 30, 9, 40), face = st.bold && st.italic ? UFN_BOLDITALIC : st.bold ? UFN_BOLD : st.italic ? UFN_ITALIC : UFN_SANS;
				int tw = (int) ui_text_width ((long) sh.text, px, ui_font_get (face));
				int ha = st.ha == ss::HA_GENERAL ? ((sh.number || sh.boolean) ? ss::HA_RIGHT : ss::HA_LEFT) : st.ha;
				float tx = ha == ss::HA_RIGHT ? x + w - 6 - tw : ha == ss::HA_CENTER ? x + (w - tw) / 2.0f : x + 6;
				unsigned col = st.color != ss::AUTO ? st.color & 0xFFFFFF : sh.color != ss::AUTO ? sh.color & 0xFFFFFF : sh.err ? 0xC42B30 : 0x14171C;
				float base = y + h / 2.0f + px / 2.0f - 1;
				ex_text (e, sh.text, face, px, tx, base, col);
				if (st.under) ex_rect (e, tx, base + 2, (float) tw, 1, col);
			}
			ex_rect (e, x + w, y, 1, (float) h, 0xC9D0DA);
			x += w;
		}
		ex_rect (e, (float) b->x, y + h, right - b->x, 1, 0xC9D0DA);
		y += h;
	}
	ex_rect (e, (float) b->x, (float) b->y, right - b->x, 1, 0xC9D0DA);
	ex_rect (e, (float) b->x, (float) b->y, 1, y - b->y, 0xC9D0DA);
	if (!ex_on (e, (float) b->y)) ex_rect (e, (float) b->x, e.top, right - b->x, 1, 0xC9D0DA);	// (continued: its top edge)
}

// A diagram (diagobj.h): the engine draws it on the PDF, at its scale, in Givre's colours (its text stays text).
static void ex_diagram (Ex &e, Box *b)
{
	if (!ex_on (e, (float) b->y)) return;
	DiagObj *o = diag_obj (b);
	float s = diag_scale (b, o), k = s * e.k;
	dga::PdfCanvas cv (e.w, k, (b->x - o->frame.x * s - e.ox) * e.k + EX_MARGIN * 0.75f, (b->y - o->frame.y * s - e.top) * e.k + EX_MARGIN * 0.75f);
	dg::draw_page (cv, o->doc.pages[0], 0xFFFFFF);
}

// The measures of g_page on paper: its width scaled to the sheet's, its count of sheets. (Laid out as at rest: no object
// chosen, so a table shows no headings and no spare row.)
static void ex_measure (Ex &e, const ExOpts &o)
{
	layout_page ();
	int right = TITLE_X + TITLE_W, left = TITLE_X - 8, bottom = title_bottom () + 40;
	for (Box *b : g_page->boxes)
	{
		right = wmax (right, b->x + b->w + 8);
		left = wmin (left, b->kind == BK_TEXT && !b->title ? b->x - TAG_X - 4 : b->x);
		bottom = wmax (bottom, b->y + b->h + 8);
	}
	left = wmax (0, left);
	e.ox = (float) left;
	e.k = 0.75f * wmin (1.0f, (float) (A4W_PX - 2 * EX_MARGIN) / (float) (right - left));
	e.sheetW = A4W_PX * 0.75f;
	e.sheetH = A4H_PX * 0.75f;
	float m = 2 * EX_MARGIN * 0.75f;
	if (o.longPage && bottom * e.k + m <= EX_LONG_MAX)
	{
		e.sheetH = wmax (e.sheetH, bottom * e.k + m);
		e.sheets = 1;
	}
	e.body = (e.sheetH - m) / e.k;
	// the sheets' breaks: never in a line of text, a table's row, a file, nor an image smaller than a sheet
	std::vector<std::pair<float, float>> atoms;
	for (Box *b : g_page->boxes)
	{
		if (b->kind == BK_TEXT)
		{
			Doc *d = box_doc (b);
			for (int i = 0; i < d->n && i < (int) b->py.size (); i++)
			{
				if (in_table (d->p[i]))					// (a table: its rows, whole)
				{
					const Table *t = para_table (*d, d->p[i]);
					if (t && (i == 0 || d->p[i - 1]->pf.tbl != d->p[i]->pf.tbl))
						for (int r = 0; r < t->nrows; r++) atoms.push_back ({ b->y + t->rowY64[r] / 64.0f, b->y + (t->rowY64[r] + t->rowH64[r]) / 64.0f });
					continue;
				}
				for (int l = 0; l < d->p[i]->nln; l++)
				{
					const Line &ln = d->p[i]->ln[l];
					float t = b->y + (b->py[(size_t) i] + ln.y64) / 64.0f;
					atoms.push_back ({ t, t + ln.h64 / 64.0f });
				}
			}
		}
		else if (b->kind == BK_SHEET)
		{
			SheetObj *so = sheet_obj (b);
			ss::Sheet *sh = so ? sheet_of (so) : 0;
			int R = 0, C = 0;
			if (sh) sheet_extent (b, so, &R, &C);
			float y = (float) b->y;
			for (int r = 0; r < R; r++) { float h = (float) ss::row_h (sh, r); atoms.push_back ({ y, y + h }); y += h; }
		}
		else if (b->h < e.body) atoms.push_back ({ (float) b->y, (float) (b->y + b->h) });
	}
	e.brk.clear ();
	float top = 0;
	for (int guard = 0; guard < 400; guard++)
	{
		e.brk.push_back (top);
		if (top + e.body >= bottom) break;
		float bot = top + e.body;
		for (const auto &a : atoms) if (a.first > top + 1 && a.first < bot && a.second > bot) bot = a.first;
		top = bot;
	}
	e.brk.push_back (wmax ((float) bottom, top + 1));
	e.sheets = (int) e.brk.size () - 1;
}

// The page g_page into the writer (its bookmark at level). -> the count of sheets drawn.
static int ex_page (pdfw::Writer &w, const ExOpts &o, int level, const std::string &title)
{
	if (!g_page) return 0;
	Box *keepObj = g_obj; g_obj = 0;
	Ex e; e.w = &w;
	for (int i = 0; i < TF_FACES; i++) e.fid[i] = -2;
	ex_measure (e, o);
	bool keepMask = g_maskAll; g_maskAll = true;			// (the secured passages: their dots)
	unsigned paper = o.color && g_page->color > 0 && g_page->color < 7 ? PAGE_COLORS[g_page->color][0] : 0xFFFFFF;
	for (int s = 0; s < e.sheets; s++)
	{
		e.top = e.brk[(size_t) s]; e.bot = s + 1 < e.sheets ? e.brk[(size_t) s + 1] : e.top + e.body;
		if (s == 0) w.outline (level, title.empty () ? TR ("Sans titre") : title.c_str (), w.pages (), 0);
		w.begin_page (e.sheetW, e.sheetH);
		if (!w.page_wanted ()) { w.end_page (); continue; }
		if (paper != 0xFFFFFF) w.fill_rect (0, 0, e.sheetW, e.sheetH, paper);
		float wpx = (e.sheetW - 2 * EX_MARGIN * 0.75f) / e.k;
		if (o.color && g_page->rules)					// the rule lines, the grid
		{
			unsigned rc = g_page->rules == 1 ? 0xD5DCE7 : 0xE3E8EF;
			int step = g_page->rules == 1 ? 22 : g_page->rules == 2 ? 19 : 38, top = title_bottom () + (g_page->rules == 1 ? 40 : 30);
			for (int y = top; y < e.bot; y += step) if (y >= e.top) ex_rect (e, e.ox, (float) y, wpx, 1, rc);
			float gy = wmax ((float) top, e.top);
			if (g_page->rules > 1 && gy < e.bot) for (float x = e.ox; x < e.ox + wpx; x += step) ex_rect (e, x, gy, 1, e.bot - gy, rc);
		}
		if (s == 0)							// the title's line, the date and time
		{
			int ly = title_bottom ();
			ex_rect (e, TITLE_X, (float) ly, TITLE_W, 1, 0xB8BFC9);
			if (g_page->created)
			{
				time_t tt = (time_t) g_page->created; struct tm tm; gmtime_r (&tt, &tm);
				char dt[96]; snprintf (dt, sizeof dt, "%s %d %s %d     %02d:%02d", TR (DAYS_FR[tm.tm_wday]), tm.tm_mday, TR (MONTHS_FR[tm.tm_mon]), tm.tm_year + 1900, tm.tm_hour, tm.tm_min);
				ex_text (e, dt, UFN_SANS, 13, TITLE_X, (float) ly + 22, 0x4C5563);
			}
		}
		for (Box *b : g_page->boxes)
		{
			if (b->kind == BK_TEXT) ex_box (e, b);
			else if (b->kind == BK_IMAGE) ex_image (e, b);
			else if (b->kind == BK_FILE) ex_file (e, b);
			else if (b->kind == BK_DIAGRAM) ex_diagram (e, b);
			else if (b->kind == BK_OTHER && ex_on (e, (float) b->y)) { ex_frame (e, (float) b->x, (float) b->y, (float) b->w, (float) b->h, 0xB8BFC9); ex_text (e, b->name, UFN_BOLD, 13, b->x + 10.0f, b->y + 22.0f, 0x4C5563); }
			else if (b->kind == BK_SHEET) ex_sheet (e, b);
		}
		if (e.sheets > 1)						// the sheet's number, at its foot
		{
			char n[32]; snprintf (n, sizeof n, "%d / %d", s + 1, e.sheets);
			int tw = (int) ui_text_width ((long) n, 10, ui_font_get (UFN_SANS));
			float fy = e.top + e.body + EX_MARGIN * 0.5f / e.k;
			float bot = e.bot; e.bot = fy + 1;
			ex_text (e, n, UFN_SANS, 10, e.ox + (wpx - tw) / 2, fy, 0x8A93A0);
			e.bot = bot;
		}
		w.end_page ();
	}
	g_maskAll = keepMask;
	g_obj = keepObj;
	layout_page ();
	return e.sheets;
}
static int ex_count (const ExOpts &o)
{
	if (!g_page) return 0;
	Box *keepObj = g_obj; g_obj = 0;
	Ex e; e.w = 0;
	ex_measure (e, o);
	g_obj = keepObj;
	layout_page ();
	return e.sheets;
}

} // namespace fo

#endif
