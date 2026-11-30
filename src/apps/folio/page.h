//
// page.h -- Folio's page (a ui_view): the title, the date, and the note containers ("boxes") placed freely on
// the page (docs/DESIGN-CARNET.md §4 a-c). Each box is one of Letters' documents, laid out by Letters' engine
// (layout.h) at the box's width and drawn here; the box being edited has its document in wr::g_doc, so Letters'
// editing (edit.h: typing, deleting, formats, lists, undo, the clipboard) works on it unchanged.
//
// Clicking on the page's empty space starts a new box there; a box left empty is removed. A box is dragged by its
// bar (above its text) and made wider or narrower by its right handle. A paragraph has a note tag (to do, important,
// question...: Ctrl+1 to Ctrl+9), drawn in the box's margin; a to-do's box is ticked by a click. Addresses of the
// web are found as they are typed: a click opens them in Jet.
//
#ifndef _folio_page_h
#define _folio_page_h

#include <spawn.h>
#include <algorithm>
#include "../letters/app.h"
#include "store.h"

extern char **environ;

namespace fo {

using namespace wr;

// ---- the theme, and the document's colours in it -------------------------------------------------------------------
static bool dark () { return s_jet && (s_jet[TJ_DARK / 4] & 1) != 0; }
// The document keeps Givre's value of its colours; Onyx Noir shows another one, kept readable on the dark page
// (DESIGN-CARNET.md §9.3).
static const unsigned DOC_COLORS[][2] = {
	{ 0xC0262D, 0xF27A7A }, { 0xB04E0A, 0xF2A05C }, { 0x1E7B34, 0x6CCB7A }, { 0x1F5FC8, 0x7DB4F2 }, { 0x6B3FC4, 0xB39AF7 },
	{ 0x5F6877, 0xA6ADB8 }, { 0x0B6E69, 0x4CC9BE },						// text
	{ 0xFFF07A, 0x5E4E0B }, { 0xC6F0C2, 0x1E4A2A }, { 0xCDE3FF, 0x1B3A60 }, { 0xFFD2E8, 0x5A2142 }, { 0xFFE0B5, 0x5C3512 },	// highlighter
	{ 0x2F6FD0, 0x5E9BEF }, { 0x0B7F7A, 0x2FB5AC }, { 0x2E8B3E, 0x5BBE69 }, { 0x6E7F12, 0xAFC04A }, { 0xA87A00, 0xEBC04A },
	{ 0xC85A12, 0xF2964F }, { 0xC8373D, 0xF07272 }, { 0xBF3A86, 0xEE7DBF }, { 0x7448D0, 0xA88BF5 }, { 0x7E62B8, 0xC2AAF0 },
	{ 0x8B5E3C, 0xC9966E }, { 0x6B7480, 0xA2AAB6 },						// sections
	{ 0xB07A00, 0xF1B33B }, { 0x1E8A5A, 0x46A758 },						// tags
};
static int lum255 (unsigned c) { return (int) (((c >> 16 & 255) * 299 + (c >> 8 & 255) * 587 + (c & 255) * 114) / 1000); }
// A colour of the document as the theme shows it: the table's, or (a free colour) lightened on the dark page.
static unsigned doc_color (unsigned c, bool hilite = false)
{
	if (!dark ()) return c;
	for (const auto &e : DOC_COLORS) if (e[0] == c) return e[1];
	if (hilite) return lum255 (c) > 110 ? ui_mix (c, 0x101216, 170) : c;
	return lum255 (c) < 140 ? ui_mix (c, 0xFFFFFF, 130) : c;
}
// The paper of a page (Page::color): Givre's, Onyx Noir's (DESIGN-CARNET.md §9.3).
static const unsigned PAGE_COLORS[7][2] = { { 0, 0 }, { 0xEEF4FC, 0x18212E }, { 0xEEF7EE, 0x17241C }, { 0xFFF9E0, 0x25221A },
	{ 0xFCEEF4, 0x271C23 }, { 0xF3F4F6, 0x202328 }, { 0xF8F3EA, 0x25211B } };
static const unsigned SECTION_COLORS[12] = { 0x2F6FD0, 0x0B7F7A, 0x2E8B3E, 0x6E7F12, 0xA87A00, 0xC85A12, 0xC8373D, 0xBF3A86, 0x7448D0, 0x7E62B8, 0x8B5E3C, 0x6B7480 };

// ---- Folio's styles (Letters' table, with the notes' fonts: DejaVu Sans, 11 pt) ---------------------------------
static const Style FOLIO_STYLES[ST_COUNT] = {	// (sizes in half-points that make whole pixels at 100 %: 21 = 14 px, 27 = 18 px, 33 = 22 px)
	{ "Normal",      "DejaVu Sans",      21, 0,         AUTO,     AL_LEFT, 0,   0,   120, 0,   0, false },
	{ "Heading 1",   "DejaVu Sans",      33, CF_BOLD,   0x1F5FC8, AL_LEFT, 120, 40,  100, 0,   0, true },
	{ "Heading 2",   "DejaVu Sans",      27, CF_BOLD,   0x1F5FC8, AL_LEFT, 120, 20,  100, 0,   0, true },
	{ "Heading 3",   "DejaVu Sans",      21, CF_BOLD,   0x1F5FC8, AL_LEFT, 80,  0,   120, 0,   0, true },
	{ "Title",       "DejaVu Sans",      39, 0,         AUTO,     AL_LEFT, 0,   0,   100, 0,   0, false },
	{ "Subtitle",    "DejaVu Sans",      27, 0,         0x5F6877, AL_LEFT, 0,   60,  100, 0,   0, false },
	{ "Quote",       "DejaVu Sans",      21, CF_ITALIC, 0x5F6877, AL_LEFT, 60,  60,  120, 360, 0, false },
	{ "Plain Text",  "DejaVu Sans Mono", 21, 0,         AUTO,     AL_LEFT, 0,   0,   100, 0,   0, false },
	{ "TOC 1",       "DejaVu Sans",      21, 0,         AUTO,     AL_LEFT, 0,   0,   120, 0,   0, false },
	{ "TOC 2",       "DejaVu Sans",      21, 0,         AUTO,     AL_LEFT, 0,   0,   120, 240, 0, false },
	{ "TOC 3",       "DejaVu Sans",      21, 0,         AUTO,     AL_LEFT, 0,   0,   120, 480, 0, false },
	{ "TOC Heading", "DejaVu Sans",      27, CF_BOLD,   AUTO,     AL_LEFT, 0,   0,   100, 0,   0, false },
	{ "Header",      "DejaVu Sans",      18, 0,         AUTO,     AL_LEFT, 0,   0,   100, 0,   0, false },
	{ "Footer",      "DejaVu Sans",      18, 0,         AUTO,     AL_LEFT, 0,   0,   100, 0,   0, false },
};

// ---- note tags (OneNote's first nine: Ctrl+1 to Ctrl+9) -------------------------------------------------------------
enum { TAG_TODO = 1, TAG_IMPORTANT, TAG_QUESTION, TAG_REMEMBER, TAG_DEFINITION, TAG_IDEA, TAG_CONTACT, TAG_ADDRESS, TAG_PHONE, TAG_COUNT };
static const char *const TAG_NAMES[TAG_COUNT] = { "", "\xC3\x80 faire", "Important", "Question", "\xC3\x80 retenir", "D\xC3\xA9" "finition",
	"Id\xC3\xA9" "e", "Contact", "Adresse", "T\xC3\xA9l\xC3\xA9phone" };
static const char *const TAG_GLYPHS[TAG_COUNT] = { "", "", "\xE2\x98\x85", "?", "\xE2\x9A\x91", "\xE2\x9C\x8E", "\xE2\x98\xBC", "\xE2\x98\xBA", "\xE2\x8C\x82", "\xE2\x98\x8E" };
static const unsigned TAG_COLORS[TAG_COUNT] = { 0, 0x1E8A5A, 0xB07A00, 0x7448D0, 0xB07A00, 0x1E8A5A, 0xA87A00, 0x1F5FC8, 0x1F5FC8, 0x1F5FC8 };

// ---- the page's geometry (px at 100 %) ------------------------------------------------------------------------------
enum { TITLE_X = 56, TITLE_Y = 28, TITLE_W = 640, FIRST_Y = 140,
       PAD_L = 30, PAD_R = 12, PAD_T = 4, PAD_B = 8, BAR_H = 10, TAG_X = 26 };

// ---- the state --------------------------------------------------------------------------------------------------------
static Page *g_page;				// the page shown (0: none)
static Box *g_act;				// the box edited (its document is wr::g_doc), 0: none
static Box *g_hover;				// the box under the mouse
static Box *g_obj;				// the image or file chosen (0: none)
static long g_pview;				// the page's view
static int g_vw, g_vh;				// its size
static int g_pvx, g_pvy;			// its place in the window (main's layout: a drop, a menu)
static int g_sy;				// scrolled (px)
static bool g_caretOn = true;
static unsigned g_blinkAt;
static void (*g_onPageChange) ();		// main's: the page changed (to be written; the title in the list)
static const char *g_emptyText;			// what the view says with no page (0: nothing)
static void (*g_onPageLink) (const std::string &title);	// main's: a link [[page]] clicked (the page shown, or made)
static bool (*g_onWikiStart) (std::string &title);	// ... « [[ » typed: a page chosen (false: none)
static void (*g_onBanner) (int button);		// ... a button of the read-only page's banner
static const char *g_bannerText;			// (the banner of a version, of a page in the recycle bin: 0 none)
static const char *g_bannerButtons[3];
static bool g_versionTaken;			// (the page shown: its state before this visit kept as a version)
static void (*g_onSecure) (const char *id, bool menu, int x, int y);	// secure.h's: a secured passage clicked twice, or its menu
static bool (*g_secureShown) (const char *id);	// ... shown in clear
// sheetobj.h's: a piece of Sheet laid out, drawn, clicked, a key on it, its menu
// A diagram (diagobj.h): its drawing at (x, y) of the view, the mouse and the keys while it is edited in place (x, y
// from its top left; kind: 1 press, 0 move, 2 release), its menu, whether it is being edited.
static void (*g_diagDraw) (Box *b, int x, int y);
static void (*g_diagMouse) (Box *b, int kind, int x, int y, int clicks, int mods);
static bool (*g_diagKey) (Box *b, long hid, long ch, long mods);
static void (*g_diagMenu) (Box *b, int vx, int vy);
static bool (*g_diagEditing) (Box *b);
static void (*g_diagStop) (Box *b);			// (the editing ends: a press elsewhere)
static void (*g_sheetLayout) (Box *b);
static void (*g_sheetDraw) (Box *b, int x, int y);
static void (*g_sheetMouse) (Box *b, int x, int y, int clicks);
static bool (*g_sheetKey) (Box *b, long hid, long ch, long mods);
static void (*g_sheetMenu) (Box *b, int vx, int vy);
static bool (*g_sheetOnLabel) (Box *b, int x);	// ... x of its label on « Open in Sheet »

static void page_touch ()
{
	if (!g_page) return;
	g_page->dirty = true;
	g_page->changedAt = ticks ();
	if (g_onPageChange) g_onPageChange ();
}

// ---- the box being edited ------------------------------------------------------------------------------------------
static Doc *box_doc (Box *b) { return b == g_act ? &g_doc : &b->doc; }
static const Doc *s_layDoc; static const CharFmt *s_layFmt;
// Letters' layout works on L.d: its fonts' cache belongs to one document.
static void layout_use (Doc *d)
{
	if (L.d == d && s_layDoc == d && s_layFmt == d->fmt) return;
	L.d = d; s_layDoc = d; s_layFmt = d->fmt;
	layout_reset_fonts ();
}
static bool box_empty (Box *b)
{
	if (b->kind != BK_TEXT) return false;
	Doc *d = box_doc (b);
	return d->n == 1 && d->p[0]->len == 0 && d->p[0]->pf.tag == 0 && d->p[0]->pf.list == LS_NONE;
}
static void act_leave ()
{
	if (!g_act) return;
	Box *b = g_act;
	doc_seal (g_doc);
	b->caret = g_caret; b->anchor = g_anchor;
	std::swap (g_doc, b->doc);
	g_act = 0;
	s_layDoc = 0;
	if (!b->title && box_empty (b) && g_page)
	{
		for (size_t i = 0; i < g_page->boxes.size (); i++) if (g_page->boxes[i] == b) { g_page->boxes.erase (g_page->boxes.begin () + (long) i); break; }
		if (g_hover == b) g_hover = 0;
		box_free (b);
		page_touch ();
	}
	if (g_pview) ui_view_dirty (g_pview);
}
static void act_enter (Box *b)
{
	g_obj = 0;
	if (g_act == b || b->kind != BK_TEXT) return;
	act_leave ();
	std::swap (g_doc, b->doc);
	g_act = b;
	g_caret = doc_clamp (g_doc, b->caret); g_anchor = doc_clamp (g_doc, b->anchor);
	g_atEnd = false; g_typeCf = -1; g_goalX = -1;
	s_layDoc = 0;
	layout_use (&g_doc);
}

// ---- layout ----------------------------------------------------------------------------------------------------------
// ---- the pocket layout (the Pi, a narrow window): the boxes shown in one column -------------------------------------
// The page is not changed: each box keeps its own place (Box::hx, hy, hw, hh, written to the page), shown in the order
// of its place (top to bottom, then left to right), as wide as the view. Moving a box, resizing it: on the PC.
static bool g_column;
static void (*g_onPageTouch) ();		// (pocket: a touch on the page closes the drawer)
enum { COL_X = 40, COL_GAP = 20 };
static void column_leave ()
{
	if (!g_page) return;
	for (Box *b : g_page->boxes)
		if (b->inCol) { b->x = b->hx; b->y = b->hy; b->w = b->hw; if (b->kind == BK_IMAGE || b->kind == BK_DIAGRAM) b->h = b->hh; b->inCol = false; doc_dirty_all (b == g_act ? g_doc : b->doc); }
}
// A box made in the pocket layout: its own place under the others.
static void column_adopt (Box *b)
{
	if (!g_column || !g_page || b->inCol) return;
	int bottom = 140;
	for (Box *o : g_page->boxes) if (o != b && !o->title) bottom = wmax (bottom, box_y (o) + box_h (o));
	b->hx = 56; b->hy = bottom + 24; b->hw = b->kind == BK_TEXT ? 600 : b->w; b->hh = b->h; b->inCol = true;
}

static void box_place (Box *b)
{
	if (b->title) { b->x = g_column ? COL_X : (int) TITLE_X; b->y = TITLE_Y; b->w = g_column ? wmax (g_vw - COL_X - 16, 200) : (int) TITLE_W; }
}
// ---- tables in the text (Letters' tables: a run of paragraphs, each in a cell) -------------------------------------
// A paragraph's left edge in its box (1/64 px): a cell's inside, else the box's.
static inline int para_dx64 (const Para *q) { return in_table (q) ? q->x64 : 0; }
static inline int px64_round (int v) { return ((v + 32) >> 6) << 6; }	// (whole pixels: the grid's lines fall on them)
static int cell_pad_x () { return px64_round (tw2px64 (CELL_PAD_X)); }
static int cell_pad_y () { return px64_round (tw2px64 (CELL_PAD_Y)); }
// The table whose run starts at paragraph i, laid out from y (1/64 px from the box's top): its columns, its cells'
// paragraphs in them (their tops in b->py, their left edges in x64), its rows. -> the paragraph after the run.
static int table_layout (Box *b, Doc *d, int i, int *y)
{
	Table *t = para_table (*d, d->p[i]);
	int tb = d->p[i]->pf.tbl, j = i + 1;
	while (j < d->n && d->p[j]->pf.tbl == tb) j++;
	int nr = t->nrows, nc = t->ncols;
	t->colX64[0] = 0;
	for (int c = 0; c < nc; c++) t->colX64[c + 1] = t->colX64[c] + wmax (px64_round (tw2px64 (t->colW[c])), 64 * 24);
	t->w64 = t->colX64[nc];
	t->x64 = px64_round (tw2px64 (t->indent));
	int padX = cell_pad_x (), padY = cell_pad_y ();
	std::vector<int> ch ((size_t) (nr * nc), 0);
	for (int k = i; k < j; k++)
	{
		Para *q = d->p[k];
		int r = wclamp ((int) q->pf.row, 0, nr - 1), c = wclamp ((int) q->pf.col, 0, nc - 1);
		int cs = wclamp ((int) tcell (t, r, c).cs, 1, nc - c);
		para_ensure (q, wmax (t->colX64[c + cs] - t->colX64[c] - 2 * padX, 64 * 8));
		q->x64 = t->x64 + t->colX64[c] + padX;
		bool first = k == i || !same_cell (d->p[k - 1], q);
		ch[(size_t) (r * nc + c)] += (first ? 0 : tw2px64 (q->pf.before)) + q->h64 + tw2px64 (q->pf.after);
	}
	for (int r = 0; r < nr; r++)
	{
		int h = tw2px64 (t->rowH[r]);
		for (int c = 0; c < nc; c++) { const TCell &cl = tcell (t, r, c); if (!cl.covered && cl.rs <= 1) h = wmax (h, ch[(size_t) (r * nc + c)] + 2 * padY); }
		t->rowH64[r] = px64_round (wmax (h, 2 * padY + 64 * 18));
	}
	for (int r = 0; r < nr; r++)					// (a cell over several rows: its last row grows)
		for (int c = 0; c < nc; c++)
		{
			const TCell &cl = tcell (t, r, c);
			if (cl.covered || cl.rs <= 1) continue;
			int last = wmin (r + (int) cl.rs, nr) - 1, have = 0;
			for (int rr = r; rr <= last; rr++) have += t->rowH64[rr];
			int need = ch[(size_t) (r * nc + c)] + 2 * padY;
			if (need > have) t->rowH64[last] += px64_round (need - have + 63);
		}
	int y0 = px64_round (*y);
	for (int r = 0; r < nr; r++) { t->rowPage[r] = 0; t->rowY64[r] = y0; y0 += t->rowH64[r]; }
	std::fill (ch.begin (), ch.end (), 0);
	for (int k = i; k < j; k++)
	{
		Para *q = d->p[k];
		int r = wclamp ((int) q->pf.row, 0, nr - 1), c = wclamp ((int) q->pf.col, 0, nc - 1);
		bool first = k == i || !same_cell (d->p[k - 1], q);
		int &o = ch[(size_t) (r * nc + c)];
		if (!first) o += tw2px64 (q->pf.before);
		b->py[(size_t) k] = t->rowY64[r] + padY + o;
		o += q->h64 + tw2px64 (q->pf.after);
	}
	*y = y0;
	return j;
}
// The cell (its owner) of table t under (x64, y64) of the box, clamped to the table; false: y not in its rows.
static bool table_cell_at (const Table *t, int x64, int y64, int *row, int *col)
{
	int nr = t->nrows, nc = t->ncols;
	if (y64 < t->rowY64[0] || y64 >= t->rowY64[nr - 1] + t->rowH64[nr - 1]) return false;
	int r = 0, c = 0;
	while (r + 1 < nr && y64 >= t->rowY64[r + 1]) r++;
	int x = x64 - t->x64;
	while (c + 1 < nc && x >= t->colX64[c + 1]) c++;
	cell_owner (t, r, c, row, col);
	return true;
}

static void box_layout (Box *b)
{
	if (b->kind == BK_IMAGE) return;			// (its size is its own)
	if (b->kind == BK_SHEET) { if (g_sheetLayout) g_sheetLayout (b); return; }
	if (b->kind == BK_FILE) { b->w = 132; b->h = 112; return; }
	if (b->kind == BK_OTHER || b->kind == BK_DIAGRAM) return;	// (its size: as written)
	box_place (b);
	Doc *d = box_doc (b);
	layout_use (d);
	number_lists (d->p, d->n);
	for (int i = 0; i < d->n; i++)				// (a table wider than its box: the box grows)
		if (in_table (d->p[i]) && (i == 0 || d->p[i - 1]->pf.tbl != d->p[i]->pf.tbl))
			if (Table *t = para_table (*d, d->p[i])) { int tw = 0; for (int c = 0; c < t->ncols; c++) tw += wmax ((tw2px64 (t->colW[c]) + 32) >> 6, 24); b->w = wmax (b->w, tw + ((tw2px64 (t->indent) + 32) >> 6) + 2); }
	int w64 = b->w << 6, y = 0;
	b->py.resize ((size_t) d->n);
	for (int i = 0; i < d->n; )
	{
		Para *q = d->p[i];
		if (in_table (q) && para_table (*d, q))
		{
			if (i) y += 64 * 4;
			i = table_layout (b, d, i, &y);
			if (i < d->n) y += 64 * 4;
			continue;
		}
		if (i) y += tw2px64 (q->pf.before);
		b->py[(size_t) i] = y;
		para_ensure (q, w64);
		y += q->h64;
		if (i < d->n - 1) y += tw2px64 (q->pf.after);
		i++;
	}
	b->h = wmax ((y + 63) >> 6, 18);
}
static int title_bottom ()			// the line under the title (page coordinates)
{
	Box *t = g_page->boxes[0];
	return TITLE_Y + wmax (t->h, 36) + 6;
}
static int page_height ()
{
	int h = FIRST_Y;
	if (g_page) for (Box *b : g_page->boxes) h = wmax (h, b->y + b->h + PAD_B);
	return h + 240;
}
static int title_bottom ();
static void layout_page ()
{
	if (!g_page) return;
	if (!g_column) { for (Box *b : g_page->boxes) box_layout (b); return; }
	std::vector<Box *> order;
	for (Box *b : g_page->boxes)
	{
		if (!b->inCol) { b->hx = b->x; b->hy = b->y; b->hw = b->w; b->hh = b->h; b->inCol = true; }	// (its own place, kept)
		if (b->title) box_layout (b); else order.push_back (b);
	}
	std::stable_sort (order.begin (), order.end (), [] (const Box *a, const Box *b) { return a->hy / 40 != b->hy / 40 ? a->hy < b->hy : a->hx < b->hx; });
	int cw = wmax (g_vw - COL_X - 16, 200), y = title_bottom () + 40;
	for (Box *b : order)
	{
		b->x = COL_X; b->y = y + (b->kind == BK_SHEET ? 24 : 0);
		if (b->kind == BK_TEXT) { if (b->w != cw) { b->w = cw; doc_dirty_all (b == g_act ? g_doc : b->doc); } }
		else if (b->kind == BK_IMAGE || b->kind == BK_DIAGRAM) { b->w = wmin (b->hw, cw); b->h = b->hw > 0 ? (int) ((long long) b->hh * b->w / b->hw) : b->hh; }
		box_layout (b);
		y = b->y + b->h + COL_GAP + (b->kind == BK_TEXT ? BAR_H + PAD_B : 0);
	}
}
static void clamp_scroll ()
{
	int m = wmax (0, page_height () - g_vh);
	g_sy = wclamp (g_sy, 0, m);
}

// ---- the web's addresses in a paragraph ----------------------------------------------------------------------------
struct Span { int a, b, kind; };			// kind: 1 an address of the web, 2 a link to a page ([[title]])
static bool is_url_end (unsigned c) { return c == ' ' || c == '\t' || c == 0x0B || c == 0xA0 || c == '"' || c == '<' || c == '>' || c == 0xAB || c == 0xBB; }
static int find_urls (const Para *q, Span *out, int cap)
{
	int n = 0;
	auto at = [&] (int i, const char *w) { for (int k = 0; w[k]; k++) if (i + k >= q->len || lower ((int) q->ch[i + k]) != w[k]) return false; return true; };
	for (int i = 0; i < q->len && n < cap; i++)
	{
		if (i > 0 && !is_url_end (q->ch[i - 1]) && q->ch[i - 1] != '(') continue;
		if (!(at (i, "https://") || at (i, "http://") || at (i, "www."))) continue;
		int j = i;
		while (j < q->len && !is_url_end (q->ch[j])) j++;
		while (j > i && (q->ch[j - 1] == '.' || q->ch[j - 1] == ',' || q->ch[j - 1] == ';' || q->ch[j - 1] == ':' || q->ch[j - 1] == '!'
		                 || q->ch[j - 1] == '?' || q->ch[j - 1] == ')')) j--;
		if (j - i > 7) { out[n].a = i; out[n].b = j; out[n].kind = 1; n++; }
		i = j;
	}
	for (int i = 0; i + 4 < q->len && n < cap; i++)		// [[a page's title]]
	{
		if (q->ch[i] != '[' || q->ch[i + 1] != '[') continue;
		int j = i + 2;
		while (j + 1 < q->len && j - i < 160 && q->ch[j] != ']' && q->ch[j] != '[' && q->ch[j] != 0x0B) j++;
		if (j + 1 < q->len && q->ch[j] == ']' && q->ch[j + 1] == ']' && j > i + 2) { out[n].a = i; out[n].b = j + 2; out[n].kind = 2; n++; i = j + 1; }
	}
	return n;
}
// What a character is in the links of its paragraph: 0 nothing, 1 an address, 2 a page link's brackets, 3 its title.
static int link_kind (const Span *u, int n, int i)
{
	for (int k = 0; k < n; k++)
		if (i >= u[k].a && i < u[k].b) return u[k].kind == 1 ? 1 : (i < u[k].a + 2 || i >= u[k].b - 2) ? 2 : 3;
	return 0;
}
static std::string para_slice (const Para *q, int a, int b)
{
	std::string s;
	for (int i = a; i < b; i++) { char u[8]; int m = tf_utf8 (q->ch[i], u); s.append (u, (size_t) m); }
	return s;
}
// Jet opens it (a new window).
static void open_url (std::string url)
{
	if (url.compare (0, 4, "www.") == 0) url = "https://" + url;
	char *argv[] = { (char *) "/apps/jet.app/main", (char *) url.c_str (), 0 };
	pid_t p;
	posix_spawn (&p, argv[0], 0, 0, argv, environ);
}

// ---- drawing ---------------------------------------------------------------------------------------------------------
static int s_ox, s_oy;				// the page's origin in the view (px)
static void draw_tag (int tag, bool done, int x, int base)
{
	unsigned c = doc_color (TAG_COLORS[tag]);
	if (tag == TAG_TODO)
	{
		int y = base - 13;
		if (done) ui_rbox (x, y, 16, 16, 4, c, c);
		else { ui_rbox (x, y, 16, 16, 4, jet (J_LIGNE_FORTE), jet (J_LIGNE_FORTE)); ui_rbox (x + 1, y + 1, 14, 14, 3, jet (J_SURFACE), jet (J_SURFACE)); }
		if (done)
		{
			unsigned ink = jet (J_SURFACE);
			ui_vp_line ((x + 4) * 16, (y + 8) * 16, (x + 7) * 16, (y + 11) * 16, 28, ink);
			ui_vp_line ((x + 7) * 16, (y + 11) * 16, (x + 12) * 16, (y + 5) * 16, 28, ink);
		}
		return;
	}
	if (tag == TAG_QUESTION)
	{
		ui_vp_disc ((x + 8) * 16, (base - 5) * 16, 8 * 16, c);
		ui_text ((long) "?", x + 4, base, jet (J_SURFACE), 12, (long) ui.font_b, 0);
		return;
	}
	ui_text ((long) TAG_GLYPHS[tag], x, base + 1, c, 16, (long) ui.font, 0);
}

// One line of a paragraph of box b (its top at top64, view's 1/64 px).
static void draw_line (Box *b, const Doc *d, int pi, const Para *q, int li, int tx, int top64, const Span *urls, int nurls)
{
	const Line &ln = q->ln[li];
	int top = top64 >> 6, bot = (top64 + ln.h64 + 63) >> 6;
	if (bot < 0 || top > g_vh) return;
	const int *xs = q->xs;
	int tx64 = tx << 6;
	auto xAt = [&] (int i) { return i < ln.end ? xs[i] : i == q->len ? wmax (xs[i], ln.xEnd64) : ln.xEnd64; };	// (a paragraph's end: after its last character)
	bool done = (q->pf.tag & 0x7F) == TAG_TODO && (q->pf.tag & 0x80);
	// the highlighter
	for (int i = ln.start; i < ln.end; )
	{
		unsigned hl = d->fmt[q->cf[i]].hilite;
		int j = i + 1;
		while (j < ln.end && d->fmt[q->cf[j]].hilite == hl) j++;
		if (hl != AUTO)
		{
			int raise = 0; TFont *f = cf_font (q->cf[i], &raise);
			int b64 = top64 + ln.base64 + raise;
			int ht = f ? (b64 - f->ascent) >> 6 : top, hb = f ? (b64 + f->descent + 63) >> 6 : bot;
			int x0 = (tx64 + xAt (i)) >> 6, x1 = (tx64 + xAt (j)) >> 6;
			ui_fill (x0, ht, x1 - x0, hb - ht, doc_color (hl, true));
		}
		i = j;
	}
	// the selection
	if (b == g_act && has_sel ())
	{
		Pos a = sel_a (), e = sel_b ();
		if (pi >= a.p && pi <= e.p)
		{
			int s = pi == a.p ? wmax (ln.start, a.o) : ln.start;
			int t = pi == e.p ? wmin (ln.end, e.o) : ln.end;
			bool mark = pi < e.p && li == q->nln - 1;
			if (s < t || mark)
			{
				int x0 = (tx64 + (s < ln.end ? xs[s] : ln.xEnd64)) >> 6, x1 = (tx64 + xAt (t)) >> 6;
				if (mark) x1 += 6;
				ui_fill (x0, top, wmax (x1 - x0, 1), bot - top, jet (J_ACCENT_CLAIR));
			}
		}
	}
	// the list's marker, the tag
	int base = (top64 + ln.base64 + 32) >> 6;
	if (li == 0 && q->pf.list)
	{
		unsigned mk[16]; int mn = list_marker (q, mk);
		TFont *f = cf_font (marker_font_cf (q));
		if (f)
		{
			int mx = tx64 + tw2px64 (wmax (0, q->pf.left + q->pf.first));
			for (int k = 0; k < mn; k++) { char u[8]; tf_utf8 (mk[k], u); tf_text (f, u, (mx + 32) >> 6, base, done ? jet (J_TEXTE3) : jet (J_TEXTE1)); mx += tf_advance (f, mk[k]); }
		}
	}
	if (li == 0 && (q->pf.tag & 0x7F) && (q->pf.tag & 0x7F) < TAG_COUNT) draw_tag (q->pf.tag & 0x7F, (q->pf.tag & 0x80) != 0, tx - TAG_X, base);
	// the characters: word by word (a word of one format), where the layout put them
	char word[512];
	for (int i = ln.start; i < ln.end; )
	{
		unsigned short cf = q->cf[i];
		int fl = d->fmt[cf].fld;
		if (q->ch[i] == FIELD_CHAR && fl > 0 && fl <= d->nfld && d->fld[fl - 1].kind == FK_APP)	// a secured passage
		{
			TFont *font = cf_font (cf);
			int x0 = (tx64 + xs[i]) >> 6, x1 = (tx64 + xAt (i + 1)) >> 6;
			bool shown = g_secureShown && g_secureShown (d->fld[fl - 1].arg);
			int bh = font ? (font->ascent + font->descent) >> 6 : 16, by = base - (font ? font->ascent >> 6 : 12) - 2;
			unsigned bg = shown ? jet (J_ACCENT_CLAIR) : jet (J_CREUX), edge = shown ? jet (J_ACCENT) : jet (J_LIGNE_FORTE);
			ui_rbox (x0, by, x1 - x0, bh + 4, 5, edge, edge);
			ui_rbox (x0 + 1, by + 1, x1 - x0 - 2, bh + 2, 4, bg, bg);
			int lx = x0 + 7, ly = base - 8;				// the padlock
			unsigned lc = shown ? jet (J_ACCENT) : jet (J_TEXTE2);
			ui_rbox (lx, ly, 9, 7, 1, lc, lc);
			ui_vp_line ((lx + 2) * 16, ly * 16, (lx + 2) * 16, (ly - 3) * 16, 20, lc);
			ui_vp_line ((lx + 7) * 16, ly * 16, (lx + 7) * 16, (ly - 3) * 16, 20, lc);
			ui_vp_line ((lx + 2) * 16, (ly - 3) * 16, (lx + 4) * 16 + 8, (ly - 5) * 16, 20, lc);
			ui_vp_line ((lx + 4) * 16 + 8, (ly - 5) * 16, (lx + 7) * 16, (ly - 3) * 16, 20, lc);
			unsigned t[80]; int tn = field_chars (q, i, 0, t, 80);
			if (font && tn > 3)
			{
				int x = (tx64 + xs[i]) + tf_advance (font, t[0]) + tf_advance (font, t[1]) + tf_advance (font, t[2]);
				std::string u8;
				for (int k = 3; k < tn; k++) { char c8[8]; int l = tf_utf8 (t[k], c8); u8.append (c8, (size_t) l); }
				tf_text (font, u8.c_str (), (x + 32) >> 6, base, shown ? jet (J_TEXTE1) : jet (J_TEXTE2));
				if (shown) { memset (t, 0, sizeof t); for (char &ch : u8) ch = 0; }
			}
			i++;
			continue;
		}
		int lk = link_kind (urls, nurls, i);
		bool link = lk == 1 || lk == 3;
		int j = i, n = 0;
		while (j < ln.end && q->cf[j] == cf && n < 500 && j - i < 12)		// (a long word in pieces: each one where the layout puts it)
		{
			if (link_kind (urls, nurls, j) != lk) break;
			unsigned c = q->ch[j];
			if (j > i && (c == ' ' || q->ch[j - 1] == ' ')) break;
			if (c == '\t' || c == 0x0B || c == OBJ_CHAR || c == FIELD_CHAR) { if (j == i) j++; break; }
			n += tf_utf8 (c, word + n);
			j++;
		}
		word[n] = 0;
		const CharFmt &f = d->fmt[cf];
		int raise = 0; TFont *font = cf_font (cf, &raise);
		unsigned col = done ? jet (J_TEXTE3) : lk == 1 ? doc_color (0x1F5FC8) : lk == 3 ? doc_color (0x6B3FC4) : lk == 2 ? jet (J_TEXTE3)
		             : f.color == AUTO ? jet (J_TEXTE1) : doc_color (f.color);
		if (font && n && word[0] != ' ')
		{
			int x = (tx64 + xs[i] + 32) >> 6, y = base + (raise >> 6);
			tf_text (font, word, x, y, col);
		}
		if (font && ((f.flags & (CF_UNDER | CF_STRIKE)) || link || done))
		{
			int x0 = (tx64 + xs[i]) >> 6, x1 = (tx64 + xAt (j)) >> 6;
			int th = wmax (1, font->ulThick >> 6);
			if ((f.flags & CF_UNDER) || link) ui_fill (x0, base + wmax (1, font->ulPos >> 6), x1 - x0, th, col);
			if ((f.flags & CF_STRIKE) || done) ui_fill (x0, base - (font->xHeight >> 7), x1 - x0, th, col);
		}
		i = j > i ? j : i + 1;
	}
}

static void box_frame (Box *b, bool strong)
{
	int x = s_ox + b->x - PAD_L, y = s_oy + b->y - PAD_T, w = b->w + PAD_L + PAD_R, h = b->h + PAD_T + PAD_B;
	unsigned line = jet (strong ? J_LIGNE_FORTE : J_LIGNE);
	ui_frame (x, y, w, h, line);
	ui_fill (x, y - BAR_H - 1, w, BAR_H + 1, jet (J_CREUX));
	ui_frame (x, y - BAR_H - 1, w, BAR_H + 2, line);
	for (int k = -1; k <= 1; k++) ui_fill (x + w / 2 + k * 5 - 1, y - BAR_H / 2 - 2, 2, 2, jet (J_TEXTE3));
	if (strong && !g_column)					// (its width's handle; pocket: none)
	{
		int hx = x + w - 4, hy = y + h / 2 - 11;
		ui_rbox (hx, hy, 8, 22, 3, line, line);
		ui_rbox (hx + 1, hy + 1, 6, 20, 2, jet (J_SURFACE), jet (J_SURFACE));
	}
}

// ---- images and files ---------------------------------------------------------------------------------------------
static std::string media_path (const Box *b) { return g_page->nb->path + "/" + b->src; }
static void image_load (Box *b)
{
	if (b->pxTried) return;
	b->pxTried = true;
	int n = 0;
	char *d = read_all (media_path (b), &n);
	if (!d) return;
	int w = 0, h = 0;
	b->px = image_pixels ((const unsigned char *) d, (unsigned) n, &w, &h);
	delete[] d;
	if (b->px) { b->iw = w; b->ih = h; }
}
static void obj_handles (int x, int y, int w, int h)
{
	unsigned a = jet (J_ACCENT);
	ui_frame (x - 1, y - 1, w + 2, h + 2, a);
	static const int HX[8] = { 0, 1, 2, 0, 2, 0, 1, 2 }, HY[8] = { 0, 0, 0, 1, 1, 2, 2, 2 };
	for (int i = 0; i < 8; i++)
	{
		int cx = x + HX[i] * w / 2 - 5, cy = y + HY[i] * h / 2 - 5;
		ui_fill (cx, cy, 10, 10, a);
		ui_fill (cx + 2, cy + 2, 6, 6, jet (J_SURFACE));
	}
}
static void draw_image (Box *b)
{
	int x = s_ox + b->x, y = s_oy + b->y, w = b->w, h = b->h;
	if (y > g_vh || y + h < 0) return;
	image_load (b);
	if (!b->px)
	{
		ui_fill (x, y, w, h, jet (J_CREUX));
		ui_frame (x, y, w, h, jet (J_LIGNE_FORTE));
		ui_text_fit ((long) b->name.c_str (), x + 8, y + 20, jet (J_TEXTE2), 12, (long) ui.font, w - 16);
	}
	else
	{
		if (b->cw != w || b->ch != h || !b->cache)		// (scaled once to its size: an average down, the nearest up)
		{
			delete[] b->cache;
			b->cache = new unsigned[(size_t) w * h];
			b->cw = w; b->ch = h;
			for (int j = 0; j < h; j++)
			{
				int sy0 = (int) ((long long) j * b->ih / h), sy1 = wmax (sy0 + 1, (int) ((long long) (j + 1) * b->ih / h));
				for (int i = 0; i < w; i++)
				{
					int sx0 = (int) ((long long) i * b->iw / w), sx1 = wmax (sx0 + 1, (int) ((long long) (i + 1) * b->iw / w));
					unsigned a = 0, r = 0, g = 0, bl = 0, n = 0;
					for (int yy = sy0; yy < wmin (sy1, sy0 + 4) && yy < b->ih; yy++)
						for (int xx = sx0; xx < wmin (sx1, sx0 + 4) && xx < b->iw; xx++)
						{ unsigned p = b->px[(size_t) yy * b->iw + xx]; a += p >> 24; r += p >> 16 & 255; g += p >> 8 & 255; bl += p & 255; n++; }
					if (!n) n = 1;
					b->cache[(size_t) j * w + i] = (a / n) << 24 | (r / n) << 16 | (g / n) << 8 | (bl / n);
				}
			}
		}
		long pw = 0, ph = 0;
		uint32_t *cv = uikit_canvas_pixels (g_pview, &pw, &ph);
		int x0 = wmax (x, 0), y0 = wmax (y, 0), x1 = wmin (x + w, (int) pw), y1 = wmin (y + h, wmin (g_vh, (int) ph));
		for (int j = y0; j < y1; j++)
		{
			const unsigned *sp = b->cache + (size_t) (j - y) * w;
			uint32_t *dp = cv + (size_t) j * pw;
			for (int i = x0; i < x1; i++)
			{
				unsigned p = sp[i - x], al = p >> 24;
				if (al >= 255) dp[i] = p & 0xFFFFFF;
				else if (al) dp[i] = (uint32_t) ui_mix (dp[i] & 0xFFFFFF, p & 0xFFFFFF, (int) al + 1);
			}
		}
	}
	if (b == g_obj) obj_handles (x, y, w, h);
	else if (b == g_hover) ui_frame (x - 1, y - 1, w + 2, h + 2, jet (J_LIGNE_FORTE));
}
// A file's badge: its kind's colour (the document's colours), its extension.
static unsigned file_color (const std::string &ext)
{
	if (ext == "pdf") return 0xD93A3F;
	if (ext == "xlsx" || ext == "xls" || ext == "ods" || ext == "csv") return 0x1E8A5A;
	if (ext == "docx" || ext == "doc" || ext == "odt" || ext == "rtf" || ext == "txt" || ext == "md") return 0x2F6FD0;
	if (ext == "pptx" || ext == "odp") return 0xC85A12;
	if (ext == "mp3" || ext == "opus" || ext == "wav" || ext == "ogg" || ext == "flac") return 0x7448D0;
	if (ext == "png" || ext == "jpg" || ext == "jpeg" || ext == "bmp" || ext == "gif" || ext == "webp") return 0x0B7F7A;
	return 0x6B7480;
}
static std::string file_ext (const std::string &name)
{
	size_t d = name.find_last_of ('.');
	std::string e = d == std::string::npos || d + 6 < name.size () ? "" : name.substr (d + 1);
	for (char &c : e) c = (char) lower ((unsigned char) c);
	return e;
}
static std::string size_text (long long n)
{
	char t[32];
	if (n < 1024) snprintf (t, sizeof t, TR ("%lld octets"), n);
	else if (n < 1024 * 1024) snprintf (t, sizeof t, TR ("%lld Ko"), (n + 512) / 1024);
	else { long long d = (n * 10 + 512 * 1024) / (1024 * 1024); snprintf (t, sizeof t, TR ("%lld,%lld Mo"), d / 10, d % 10); }
	return t;
}
static void draw_file (Box *b)
{
	int x = s_ox + b->x, y = s_oy + b->y;
	if (y > g_vh || y + 112 < 0) return;
	if (b == g_obj) ui_rbox (x, y, 132, 112, 8, jet (J_ACCENT_CLAIR), jet (J_ACCENT_CLAIR));
	else if (b == g_hover) ui_rbox (x, y, 132, 112, 8, jet (J_CREUX), jet (J_CREUX));
	int ix = x + 44, iy = y + 6;					// the page: its edges, its folded corner
	ui_rbox (ix, iy, 44, 54, 3, jet (J_LIGNE_FORTE), jet (J_LIGNE_FORTE));
	ui_rbox (ix + 1, iy + 1, 42, 52, 2, jet (J_SURFACE), jet (J_SURFACE));
	ui_fill (ix + 30, iy + 1, 13, 12, jet (J_LIGNE));
	std::string ext = file_ext (b->name);
	std::string up = ext; for (char &c : up) c = (char) (c >= 'a' && c <= 'z' ? c - 32 : c);
	if (up.empty ()) up = "?";
	unsigned c = doc_color (file_color (ext));
	ui_rbox (ix - 4, iy + 28, 36, 16, 3, c, c);
	int tw = (int) ui_text_width ((long) up.c_str (), 10, (long) ui.font_b);
	ui_text ((long) up.c_str (), ix - 4 + (36 - tw) / 2, iy + 40, 0xFFFFFF, 10, (long) ui.font_b, 0);
	int nw = (int) ui_text_width ((long) b->name.c_str (), 12, (long) ui.font);
	ui_text_fit ((long) b->name.c_str (), x + wmax (4, (132 - nw) / 2), y + 80, jet (J_TEXTE1), 12, (long) ui.font, 124);
	std::string sz = size_text (b->size);
	int sw = (int) ui_text_width ((long) sz.c_str (), 12, (long) ui.font);
	ui_text ((long) sz.c_str (), x + (132 - sw) / 2, y + 98, jet (J_TEXTE3), 12, (long) ui.font, 0);
}

// A table's cells: their shading, their lines (as its borders say; none: faint guides while its box is edited).
static void draw_table (Box *b, const Table *t)
{
	int ox = s_ox + b->x + (t->x64 >> 6), oy = s_oy + b->y, nr = t->nrows, nc = t->ncols;
	if (oy + ((t->rowY64[nr - 1] + t->rowH64[nr - 1]) >> 6) < 0 || oy + (t->rowY64[0] >> 6) > g_vh) return;
	unsigned line = t->bcolor == AUTO ? jet (J_LIGNE_FORTE) : doc_color (t->bcolor & 0xFFFFFF);
	int lw = t->bw >= 12 ? 2 : 1;
	for (int r = 0; r < nr; r++)
		for (int c = 0; c < nc; c++)
		{
			const TCell &cl = tcell (t, r, c);
			if (cl.covered) continue;
			int ce = wmin (c + (int) cl.cs, nc), re = wmin (r + (int) cl.rs, nr) - 1;
			int x0 = ox + (t->colX64[c] >> 6), x1 = ox + (t->colX64[ce] >> 6);
			int y0 = oy + (t->rowY64[r] >> 6), y1 = oy + ((t->rowY64[re] + t->rowH64[re]) >> 6);
			if (cl.fill != AUTO) ui_fill (x0, y0, x1 - x0, y1 - y0, doc_color (cl.fill & 0xFFFFFF, true));
			if (t->border == TB_ALL) { ui_fill (x0, y0, x1 - x0 + lw, lw, line); ui_fill (x0, y1, x1 - x0 + lw, lw, line); ui_fill (x0, y0, lw, y1 - y0, line); ui_fill (x1, y0, lw, y1 - y0, line); }
			else if (t->border == TB_ROWS) { ui_fill (x0, y0, x1 - x0, lw, line); ui_fill (x0, y1, x1 - x0, lw, line); }
			else if (t->border == TB_NONE && b == g_act) { for (int x = x0; x < x1; x += 4) { ui_fill (x, y0, 2, 1, jet (J_LIGNE)); ui_fill (x, y1, 2, 1, jet (J_LIGNE)); } for (int y = y0; y < y1; y += 4) { ui_fill (x0, y, 1, 2, jet (J_LIGNE)); ui_fill (x1, y, 1, 2, jet (J_LIGNE)); } }
		}
	if (t->border == TB_OUTER)
	{
		int x0 = ox, x1 = ox + (t->colX64[nc] >> 6), y0 = oy + (t->rowY64[0] >> 6), y1 = oy + ((t->rowY64[nr - 1] + t->rowH64[nr - 1]) >> 6);
		ui_fill (x0, y0, x1 - x0 + lw, lw, line); ui_fill (x0, y1, x1 - x0 + lw, lw, line); ui_fill (x0, y0, lw, y1 - y0, line); ui_fill (x1, y0, lw, y1 - y0, line);
	}
}

// An object of a later version of Folio (a diagram…): its place, what it is, kept as it is.
static void draw_other (Box *b)
{
	int x = s_ox + b->x, y = s_oy + b->y, w = b->w, h = b->h;
	if (w <= 0 || y > g_vh || y + h < 0) return;
	ui_fill (x, y, w, h, jet (J_CREUX));
	ui_frame (x, y, w, h, b == g_obj ? jet (J_ACCENT) : jet (J_LIGNE_FORTE));
	std::string what = b->name.empty () ? std::string (TR ("Objet")) : b->name;
	ui_text_fit ((long) what.c_str (), x + 10, y + 22, jet (J_TEXTE1), 13, (long) ui.font_b, w - 20);
	ui_text_wrap ((long) TR ("Cet objet vient d'une version plus r\xC3\xA9" "cente de Folio : il est gard\xC3\xA9 tel quel. Mettez Folio \xC3\xA0 jour pour le voir."),
	              x + 10, y + 44, w - 20, jet (J_TEXTE2), (long) ui.font, 12, 0);
}

static void draw_box (Box *b)
{
	if (b->kind == BK_IMAGE) { draw_image (b); return; }
	if (b->kind == BK_FILE) { draw_file (b); return; }
	if (b->kind == BK_OTHER) { draw_other (b); return; }
	if (b->kind == BK_DIAGRAM) { if (g_diagDraw) g_diagDraw (b, s_ox + b->x, s_oy + b->y); if (b == g_obj && !(g_diagEditing && g_diagEditing (b))) obj_handles (s_ox + b->x, s_oy + b->y, b->w, b->h); else if (b == g_hover && b != g_obj) ui_frame (s_ox + b->x - 1, s_oy + b->y - 1, b->w + 2, b->h + 2, jet (J_LIGNE_FORTE)); return; }
	if (b->kind == BK_SHEET) { if (g_sheetDraw) g_sheetDraw (b, s_ox + b->x, s_oy + b->y); return; }
	Doc *d = box_doc (b);
	layout_use (d);
	if (!b->title && (b == g_act || b == g_hover)) box_frame (b, b == g_act);
	int tx = s_ox + b->x;
	for (int i = 0; i < d->n; i++)				// the tables' cells: their shading, their lines
		if (in_table (d->p[i]) && (i == 0 || d->p[i - 1]->pf.tbl != d->p[i]->pf.tbl))
			if (const Table *t = para_table (*d, d->p[i])) draw_table (b, t);
	Span urls[16];
	for (int i = 0; i < d->n; i++)
	{
		const Para *q = d->p[i];
		int ptop64 = ((s_oy + b->y) << 6) + b->py[(size_t) i];
		if ((ptop64 >> 6) > g_vh || ((ptop64 + q->h64) >> 6) < 0) continue;
		int nu = find_urls (q, urls, 16);
		for (int l = 0; l < q->nln; l++) draw_line (b, d, i, q, l, tx + (para_dx64 (q) >> 6), ptop64 + q->ln[l].y64, urls, nu);
	}
	// the caret
	if (b == g_act && !has_sel () && g_caretOn)
	{
		const Para *q = d->p[g_caret.p];
		int l = line_of (q, g_caret.o, g_atEnd);
		const Line &ln = q->ln[l];
		int x = tx + ((para_dx64 (q) + x_of (q, g_caret.o, g_atEnd) + 32) >> 6);
		int y = s_oy + b->y + ((b->py[(size_t) g_caret.p] + ln.y64) >> 6);
		ui_fill (x, y, 2, wmax (ln.h64 >> 6, 12), jet (J_TEXTE1));
	}
}

static const char *const MONTHS_FR[12] = { "janvier", "f\xC3\xA9vrier", "mars", "avril", "mai", "juin", "juillet", "ao\xC3\xBBt", "septembre", "octobre", "novembre", "d\xC3\xA9" "cembre" };
static const char *const DAYS_FR[7] = { "dimanche", "lundi", "mardi", "mercredi", "jeudi", "vendredi", "samedi" };

// The banner of a version, of the recycle bin: what is shown, its buttons (the first one: the main one).
static void draw_banner (int w)
{
	ui_fill (0, 0, w, 48, jet (J_CREUX));
	ui_fill (0, 47, w, 1, jet (J_LIGNE));
	int bx = w - 16, room = w - 16;
	for (int i = 0; i < 3; i++) if (g_bannerButtons[i]) room -= (int) ui_text_width ((long) g_bannerButtons[i], 13, (long) ui.font) + 36;
	ui_text_fit ((long) g_bannerText, 16, 30, jet (J_TEXTE1), 14, (long) ui.font_b, room - 24);
	for (int i = 2; i >= 0; i--)
	{
		if (!g_bannerButtons[i]) continue;
		int bw = (int) ui_text_width ((long) g_bannerButtons[i], 13, (long) ui.font) + 28;
		bx -= bw;
		unsigned bg = i == 0 ? jet (J_ACCENT) : jet (J_LIGNE_FORTE), in = i == 0 ? jet (J_ACCENT) : jet (J_SURFACE);
		ui_rbox (bx, 8, bw, 32, 8, bg, bg);
		ui_rbox (bx + 1, 9, bw - 2, 30, 7, in, in);
		ui_text ((long) g_bannerButtons[i], bx + 14, 29, i == 0 ? (s_jet[TJ_ACCENT_INK / 4] & 0xFFFFFF) : jet (J_TEXTE1), 13, (long) ui.font, 0);
		bx -= 8;
	}
}
static void page_paint (long, long w, long h)
{
	g_vw = (int) w; g_vh = (int) h;
	unsigned paper = g_page && g_page->color > 0 && g_page->color < 7 ? PAGE_COLORS[g_page->color][dark () ? 1 : 0] : jet (J_SURFACE);
	ui_fill (0, 0, w, h, paper);
	if (!g_page)
	{
		if (g_emptyText) ui_text_wrap ((long) g_emptyText, 56, g_bannerText ? 112 : 64, wmin ((int) w - 112, 560), jet (J_TEXTE2), (long) ui.font, 15, 0);
		if (g_bannerText) draw_banner ((int) w);
		return;
	}
	layout_page ();
	clamp_scroll ();
	s_ox = 0; s_oy = -g_sy;
	if (g_bannerText) s_oy += 48;					// (the banner of a version, of the recycle bin)
	if (g_page->rules)						// the rule lines (under the title), the grid
	{
		unsigned rc = dark () ? (g_page->rules == 1 ? 0x2E3440 : 0x262B34) : (g_page->rules == 1 ? 0xD5DCE7 : 0xE3E8EF);
		int step = g_page->rules == 1 ? 22 : g_page->rules == 2 ? 19 : 38, top = g_page->rules == 1 ? title_bottom () + 40 : title_bottom () + 30;
		for (int y = top; y + s_oy < (int) h; y += step) if (y + s_oy >= 0) ui_fill (0, y + s_oy, w, 1, rc);
		if (g_page->rules > 1) for (int x = 0; x < (int) w; x += step) ui_fill (x, wmax (0, top + s_oy), 1, h, rc);
	}
	// the title, its line, the date and time
	Box *t = g_page->boxes[0];
	int ly = s_oy + title_bottom ();
	ui_fill (s_ox + t->x, ly, t->w, 1, jet (J_LIGNE_FORTE));
	if (g_page->created)
	{
		time_t tt = (time_t) g_page->created; struct tm tm; gmtime_r (&tt, &tm);
		char dt[80], hm[16];
		snprintf (dt, sizeof dt, "%s %d %s %d", TR (DAYS_FR[tm.tm_wday]), tm.tm_mday, TR (MONTHS_FR[tm.tm_mon]), tm.tm_year + 1900);
		snprintf (hm, sizeof hm, "%02d:%02d", tm.tm_hour, tm.tm_min);
		int x2 = (int) ui_text ((long) dt, s_ox + t->x, ly + 22, jet (J_TEXTE2), 13, (long) ui.font, 0);
		ui_text ((long) hm, x2 + 24, ly + 22, jet (J_TEXTE2), 13, (long) ui.font, 0);
	}
	if (box_empty (t) && g_act != t) ui_text ((long) TR ("Titre de la page"), s_ox + t->x, s_oy + TITLE_Y + 28, jet (J_TEXTE3), 26, (long) ui.font, 0);
	for (Box *b : g_page->boxes) draw_box (b);
	if (g_bannerText) draw_banner ((int) w);
	// a thin scroll bar
	int ph = page_height ();
	if (ph > g_vh)
	{
		int th = wmax (40, g_vh * g_vh / ph), ty = (g_vh - th) * g_sy / wmax (1, ph - g_vh);
		ui_rbox ((int) w - 10, ty + 2, 6, th - 4, 3, jet (J_LIGNE_FORTE), jet (J_LIGNE_FORTE));
	}
}

// ---- hit tests ---------------------------------------------------------------------------------------------------------
// The place of box b nearest (px, py) (page coordinates).
static Pos box_hit (Box *b, int px, int py, bool *atEnd)
{
	Doc *d = box_doc (b);
	layout_use (d);
	int y64 = (py - b->y) << 6, x64 = (px - b->x) << 6;
	int i = -1;
	for (int k = 0; k < d->n; )					// (a table's rows under y: the cell under x, clamped)
	{
		const Para *q = d->p[k];
		if (!in_table (q)) { k++; continue; }
		int j = k + 1;
		while (j < d->n && d->p[j]->pf.tbl == q->pf.tbl) j++;
		const Table *t = para_table (*d, q);
		int r, c;
		if (t && table_cell_at (t, x64, y64, &r, &c))
			for (int m = k; m < j; m++)
				if (d->p[m]->pf.row == r && d->p[m]->pf.col == c && (i < 0 || b->py[(size_t) m] <= y64)) i = m;
		if (i >= 0) break;
		k = j;
	}
	if (i < 0)							// (else the text's paragraphs: the last one above y)
		for (int k = 0; k < d->n; k++)
		{
			if (in_table (d->p[k])) continue;
			if (i < 0 || b->py[(size_t) k] <= y64) i = k;
			else break;
		}
	if (i < 0) i = 0;
	const Para *q = d->p[i];
	int rel = y64 - b->py[(size_t) i], l = 0;
	while (l + 1 < q->nln && rel >= q->ln[l].y64 + q->ln[l].h64) l++;
	return mkpos (i, offset_at_x (q, l, x64 - para_dx64 (q), atEnd));
}
enum { HIT_NONE, HIT_TEXT, HIT_BAR, HIT_RESIZE, HIT_TAG, HIT_OBJ, HIT_OBJSIZE, HIT_CELL };
static Box *box_at (int px, int py, int *part, int *para)
{
	if (!g_page) return 0;
	*para = -1;
	for (size_t k = g_page->boxes.size (); k-- > 0; )
	{
		Box *b = g_page->boxes[k];
		if (b->kind == BK_SHEET)				// (its label above: moves it; its cells: chosen)
		{
			if (px >= b->x && px < b->x + wmax (b->w, 420) && py >= b->y - 24 && py < b->y)		// (its label, « Open in Sheet »)
			{ *part = b == g_obj && g_sheetOnLabel && g_sheetOnLabel (b, px - b->x) ? HIT_CELL : HIT_OBJ; if (*part == HIT_CELL || px < b->x + b->w) return b; }
			if (px >= b->x && px < b->x + b->w && py >= b->y && py < b->y + b->h) { *part = HIT_CELL; return b; }
			continue;
		}
		if (b->kind != BK_TEXT)
		{
			if (b->kind == BK_DIAGRAM && b == g_obj && g_diagEditing && g_diagEditing (b) && px >= b->x && px < b->x + b->w && py >= b->y && py < b->y + b->h) { *part = HIT_CELL; return b; }
			if (b == g_obj && (b->kind == BK_IMAGE || b->kind == BK_DIAGRAM) && px >= b->x + b->w - 8 && px < b->x + b->w + 8 && py >= b->y + b->h - 8 && py < b->y + b->h + 8)
			{ *part = HIT_OBJSIZE; return b; }
			if (px >= b->x && px < b->x + b->w && py >= b->y && py < b->y + b->h) { *part = HIT_OBJ; return b; }
			continue;
		}
		int x0 = b->x - PAD_L, x1 = b->x + b->w + PAD_R, y0 = b->y - PAD_T, y1 = b->y + b->h + PAD_B;
		if (b->title) { x0 = b->x - 8; y0 = b->y - 4; y1 = title_bottom () - 2; x1 = b->x + b->w; }
		bool framed = !b->title && (b == g_act || b == g_hover);
		if (framed && px >= x1 - 6 && px < x1 + 6 && py >= (y0 + y1) / 2 - 14 && py < (y0 + y1) / 2 + 14) { *part = HIT_RESIZE; return b; }
		if (!b->title && px >= x0 && px < x1 && py >= y0 - BAR_H - 2 && py < y0) { *part = framed ? HIT_BAR : HIT_TEXT; return b; }
		if (px < x0 || px >= x1 || py < y0 || py >= y1) continue;
		if (!b->title && px < b->x - 4)
		{
			Doc *d = box_doc (b);
			for (int i = 0; i < d->n && i < (int) b->py.size (); i++)
			{
				int t = b->y + (b->py[(size_t) i] >> 6), lh = d->p[i]->nln ? d->p[i]->ln[0].h64 >> 6 : 18;
				if (py >= t && py < t + lh && (d->p[i]->pf.tag & 0x7F)) { *part = HIT_TAG; *para = i; return b; }
			}
		}
		*part = HIT_TEXT;
		return b;
	}
	*part = HIT_NONE;
	return 0;
}
// The address of the web at a place (empty: none).
static std::string url_at (Box *b, Pos p)
{
	Doc *d = box_doc (b);
	if (p.p < 0 || p.p >= d->n) return std::string ();
	Span u[16]; int n = find_urls (d->p[p.p], u, 16);
	for (int k = 0; k < n; k++)
		if (p.o >= u[k].a && p.o < u[k].b)
			return u[k].kind == 2 ? "wiki:" + para_slice (d->p[p.p], u[k].a + 2, u[k].b - 2) : para_slice (d->p[p.p], u[k].a, u[k].b);
	return std::string ();
}

// The secured passage at a place of box b (the character after it or before it, under x): its id, or 0.
static const char *secure_at (Box *b, Pos p, int px)
{
	Doc *d = box_doc (b);
	if (p.p < 0 || p.p >= d->n) return 0;
	const Para *q = d->p[p.p];
	int x64 = ((px - b->x) << 6) - para_dx64 (q);
	for (int i = p.o - 1; i <= p.o; i++)
	{
		if (i < 0 || i >= q->len || q->ch[i] != FIELD_CHAR) continue;
		int fl = d->fmt[q->cf[i]].fld;
		if (fl <= 0 || fl > d->nfld || d->fld[fl - 1].kind != FK_APP) continue;
		int l = line_of (q, i);
		int x1 = i + 1 < q->ln[l].end ? q->xs[i + 1] : q->ln[l].xEnd64;
		if (x64 >= q->xs[i] - 64 && x64 <= x1 + 64) return d->fld[fl - 1].arg;
	}
	return 0;
}

// ---- the mouse -----------------------------------------------------------------------------------------------------------
enum { MM_NONE, MM_SELECT, MM_MOVE, MM_RESIZE, MM_LINK, MM_OBJMOVE, MM_OBJSIZE, MM_DIAG };
static int m_mode, m_x0, m_y0, m_bx, m_by, m_bw, m_bh;
static std::string m_url;

static void wake () { g_caretOn = true; g_blinkAt = ticks (); if (g_pview) ui_view_dirty (g_pview); }

static void ensure_caret_visible ()
{
	if (!g_act || !g_page) return;
	box_layout (g_act);
	const Para *q = g_doc.p[g_caret.p];
	int l = line_of (q, g_caret.o, g_atEnd);
	int y = g_act->y + ((g_act->py[(size_t) g_caret.p] + q->ln[l].y64) >> 6), h = q->ln[l].h64 >> 6;
	if (y - 40 < g_sy) g_sy = wmax (0, y - 40);
	else if (y + h + 40 > g_sy + g_vh) g_sy = y + h + 40 - g_vh;
}

static Box *box_create (int px, int py)
{
	Box *b = box_new (false);
	b->x = wmax ((int) PAD_L + 8, px); b->y = wmax (title_bottom () + 40, py - 10);
	b->w = wclamp (g_vw - b->x - 60, 200, 700);
	doc_put (b->doc, 0, para_styled (b->doc, ST_NORMAL));
	g_page->boxes.push_back (b);
	column_adopt (b);
	return b;
}

// The banner's buttons (right to left, as drawn): the one under x, or -1.
static int banner_button_at (int x, int y)
{
	if (y < 8 || y >= 40) return -1;
	int bx = g_vw - 16;
	for (int i = 2; i >= 0; i--)
	{
		if (!g_bannerButtons[i]) continue;
		int bw = (int) ui_text_width ((long) g_bannerButtons[i], 13, (long) ui.font) + 28;
		bx -= bw;
		if (x >= bx && x < bx + bw) return i;
		bx -= 8;
	}
	return -1;
}
static void table_menu (int vx, int vy);
static void page_context (int vx, int vy);
static long page_mouse (long, long kind, long mx, long my, long info)
{
	if (!g_page && !g_bannerText) return 0;
	if (g_bannerText)
	{
		if (my < 48) { if (kind == 1 && (info >> 8 & 1)) { int k = banner_button_at ((int) mx, (int) my); if (k >= 0 && g_onBanner) g_onBanner (k); } ui_cursor (UC_ARROW); return 0; }
		my -= 48;
	}
	if (!g_page || g_page->readOnly) { ui_cursor (UC_ARROW); return 0; }	// (looked at: nothing changes)
	int px = (int) mx - s_ox, py = (int) my + g_sy;
	int clicks = (int) (info & 255), buttons = (int) (info >> 8 & 255), mods = (int) (info >> 16);
	bool shift = (mods & UI_MOD_SHIFT) != 0;
	int part = HIT_NONE, para = -1;
	if (kind == 3) { if (g_hover) { g_hover = 0; ui_view_dirty (g_pview); } return 0; }
	if (kind == 0 && !(buttons & 1))
	{
		Box *b = box_at (px, py, &part, &para);
		if (b && part == HIT_CELL && b->kind == BK_DIAGRAM && g_diagMouse) { g_diagMouse (b, 0, px - b->x, py - b->y, 0, mods); ui_cursor (UC_ARROW); ui_view_dirty (g_pview); return 0; }
		if (b != g_hover) { g_hover = b; ui_view_dirty (g_pview); }
		bool link = false;
		if (b && part == HIT_TEXT) { bool ae; link = !url_at (b, box_hit (b, px, py, &ae)).empty (); }
		ui_cursor (part == HIT_CELL ? UC_ARROW : part == HIT_BAR || part == HIT_OBJ ? UC_MOVE : part == HIT_RESIZE ? UC_HRESIZE : part == HIT_OBJSIZE ? UC_NWSE
		           : part == HIT_TAG || link ? UC_HAND : UC_TEXT);
		return 0;
	}
	if (kind == 1 && g_onPageTouch) g_onPageTouch ();
	if (kind == 1 && (buttons & 2) && !(buttons & 1))		// (the right button: as UN_CONTEXT, a passage's, a table's menu)
	{
		page_context ((int) mx, (int) my + (g_bannerText ? 48 : 0));
		return 0;
	}
	if (kind == 1 && (buttons & 1))
	{
		Box *b = box_at (px, py, &part, &para);
		m_x0 = px; m_y0 = py; m_mode = MM_NONE;
		if (g_obj && g_obj->kind == BK_DIAGRAM && g_diagEditing && g_diagEditing (g_obj) && !(b == g_obj && part == HIT_CELL) && g_diagStop) g_diagStop (g_obj);
		if (b && part == HIT_CELL && b->kind == BK_DIAGRAM)
		{
			if (g_diagMouse) g_diagMouse (b, 1, px - b->x, py - b->y, clicks, mods);
			m_mode = MM_DIAG;
			ui_view_dirty (g_pview);
			return 0;
		}
		if (b && part == HIT_CELL)
		{
			act_leave ();
			bool was = g_obj == b;
			g_obj = b;
			if (g_sheetLayout) g_sheetLayout (b);
			if (g_sheetMouse && (was || py >= b->y)) g_sheetMouse (b, px - b->x, py - b->y, clicks);
			m_mode = MM_NONE;
			ui_view_dirty (g_pview);
			return 0;
		}
		if (b && (part == HIT_OBJ || part == HIT_OBJSIZE))
		{
			act_leave ();
			g_obj = b;
			m_bx = b->x; m_by = b->y; m_bw = b->w; m_bh = b->h;
			m_mode = g_column || b->kind == BK_OTHER ? MM_NONE : part == HIT_OBJ ? MM_OBJMOVE : MM_OBJSIZE;	// (an unknown object: where it is)
			if (clicks == 2 && part == HIT_OBJ && b->kind == BK_DIAGRAM) { m_mode = MM_NONE; if (g_diagMouse) g_diagMouse (b, 1, px - b->x, py - b->y, 2, mods); ui_view_dirty (g_pview); return 0; }	// (edited in place)
			if (clicks == 2 && part == HIT_OBJ && b->kind != BK_SHEET && b->kind != BK_OTHER) { m_mode = MM_NONE; ui_assoc_open ((long) media_path (b).c_str ()); }	// (opened by its app)
			ui_view_dirty (g_pview);
			return 0;
		}
		g_obj = 0;
		if (b && (part == HIT_BAR || part == HIT_RESIZE))
		{
			if (b != g_act) act_enter (b);
			if (!g_column) { m_mode = part == HIT_BAR ? MM_MOVE : MM_RESIZE; m_bx = b->x; m_by = b->y; m_bw = b->w; }	// (pocket: on the PC)
		}
		else if (b && part == HIT_TAG)
		{
			Doc *d = box_doc (b);
			Para *q = d->p[para];
			if ((q->pf.tag & 0x7F) == TAG_TODO) { q->pf.tag ^= 0x80; q->dirty = true; page_touch (); }
		}
		else if (b)
		{
			act_enter (b);
			bool ae = false;
			Pos p = box_hit (b, px, py, &ae);
			const char *sid = secure_at (b, p, px);
			if (sid && (clicks == 2 || (buttons & 2)) && g_onSecure)
			{
				set_caret (p, false);
				std::string id = sid;					// (the menu or the dialog may change the box)
				m_mode = MM_NONE;
				g_onSecure (id.c_str (), (buttons & 2) != 0, (int) mx, (int) my);
				wake ();
				return 0;
			}
			m_url = url_at (b, p);
			if (clicks == 2) { Pos a, e; word_at (p, a, e); set_caret (a, false); set_caret (e, true); }
			else if (clicks >= 3) { set_caret (mkpos (p.p, 0), false); set_caret (mkpos (p.p, g_doc.p[p.p]->len), true); }
			else set_caret (p, shift, ae);
			m_mode = !m_url.empty () && clicks == 1 && !shift ? MM_LINK : MM_SELECT;
		}
		else
		{
			act_leave ();
			if (py > title_bottom () + 10) { Box *nb = box_create (px, py); act_enter (nb); }
		}
		wake ();
		return 0;
	}
	if (kind == 0 && (buttons & 1) && m_mode == MM_DIAG && g_obj && g_diagMouse) { g_diagMouse (g_obj, 0, px - g_obj->x, py - g_obj->y, 1, mods); ui_view_dirty (g_pview); return 0; }
	if (kind == 2 && m_mode == MM_DIAG && g_obj && g_diagMouse) { m_mode = MM_NONE; g_diagMouse (g_obj, 2, px - g_obj->x, py - g_obj->y, 0, mods); ui_view_dirty (g_pview); return 0; }
	if (kind == 0 && (buttons & 1))
	{
		if (m_mode == MM_LINK && (abs (px - m_x0) > 4 || abs (py - m_y0) > 4)) m_mode = MM_SELECT;
		if (m_mode == MM_SELECT && g_act) { bool ae = false; Pos p = box_hit (g_act, px, py, &ae); set_caret (p, true, ae); }
		else if (m_mode == MM_MOVE && g_act)
		{
			g_act->x = wmax ((int) PAD_L, m_bx + px - m_x0);
			g_act->y = wmax (title_bottom () + (int) BAR_H + 8, m_by + py - m_y0);
		}
		else if (m_mode == MM_RESIZE && g_act) { g_act->w = wclamp (m_bw + px - m_x0, 120, 4000); doc_dirty_all (g_doc); }
		else if (m_mode == MM_OBJMOVE && g_obj)
		{
			g_obj->x = wmax (8, m_bx + px - m_x0);
			g_obj->y = wmax (title_bottom () + 12, m_by + py - m_y0);
		}
		else if (m_mode == MM_OBJSIZE && g_obj)		// (its proportions kept)
		{
			int w = wclamp (m_bw + px - m_x0, 24, 4000);
			g_obj->w = w; g_obj->h = wmax (8, (int) ((long long) w * m_bh / wmax (1, m_bw)));
		}
		wake ();
		return 0;
	}
	if (kind == 2)
	{
		if (m_mode == MM_LINK && m_url.compare (0, 5, "wiki:") == 0) { std::string t = m_url.substr (5); m_mode = MM_NONE; if (g_onPageLink) g_onPageLink (t); return 0; }
		if (m_mode == MM_LINK && !m_url.empty ()) open_url (m_url);
		if (m_mode == MM_MOVE || m_mode == MM_RESIZE || ((m_mode == MM_OBJMOVE || m_mode == MM_OBJSIZE) && (px != m_x0 || py != m_y0))) page_touch ();
		m_mode = MM_NONE;
		ui_view_dirty (g_pview);
	}
	return 0;
}
// The right button on the page (UIKit gives it to the program: UN_CONTEXT), at (vx, vy) of the view: a secured
// passage's menu.
static void page_context (int vx, int vy)
{
	if (!g_page || g_page->readOnly) return;
	if (g_bannerText) vy -= 48;
	int px = vx - s_ox, py = vy + g_sy, part = HIT_NONE, para = -1;
	Box *b = box_at (px, py, &part, &para);
	if (b && b->kind == BK_SHEET && g_sheetMenu) { act_leave (); g_obj = b; g_sheetMenu (b, vx, vy); ui_view_dirty (g_pview); return; }
	if (b && b->kind == BK_DIAGRAM && g_diagMenu) { act_leave (); g_obj = b; g_diagMenu (b, vx, vy); ui_view_dirty (g_pview); return; }
	if (!b || b->kind != BK_TEXT || part != HIT_TEXT) return;
	bool ae = false;
	Pos p = box_hit (b, px, py, &ae);
	const char *sid = secure_at (b, p, px);
	if (!sid && in_table (box_doc (b)->p[p.p]))			// (a table: its menu, the caret in the cell)
	{
		act_enter (b);
		if (!has_sel () || !in_table (g_doc.p[sel_a ().p])) set_caret (p, false);
		table_menu (vx, vy);
		return;
	}
	if (!sid || !g_onSecure) return;
	std::string id = sid;
	act_enter (b);
	set_caret (p, false);
	g_onSecure (id.c_str (), true, vx, vy);
	wake ();
}
static long page_wheel (long, long notches)
{
	g_sy -= (int) notches * 60;
	clamp_scroll ();
	ui_view_dirty (g_pview);
	return 0;
}

// ---- the keys ------------------------------------------------------------------------------------------------------------
static void pf_tag (Para *q, int tag) { int cur = q->pf.tag & 0x7F; q->pf.tag = (unsigned char) (tag == 0 || cur == tag ? 0 : tag); q->dirty = true; }

// Up / Down: the line above or below, under the column kept (g_goalX: from the box's left edge); in a table, the cell
// above or below (the box searched downwards or upwards from the caret's line).
static void vertical_move (int dir, bool shift)
{
	Box *b = g_act;
	if (!b) return;
	box_layout (b);
	const Para *q = g_doc.p[g_caret.p];
	int l = line_of (q, g_caret.o, g_atEnd);
	if (g_goalX < 0) g_goalX = para_dx64 (q) + x_of (q, g_caret.o, g_atEnd);
	int gx = g_goalX;
	bool ae = false;
	if (l + dir >= 0 && l + dir < q->nln)
	{
		int o = offset_at_x (q, l + dir, gx - para_dx64 (q), &ae);
		set_caret (mkpos (g_caret.p, o), shift, ae);
		g_goalX = gx;
		return;
	}
	int cp = g_caret.p, top = b->py[(size_t) cp] + q->ln[l].y64, bot = top + q->ln[l].h64;
	for (int y = dir > 0 ? bot + 64 : top - 64; y >= 0 && y < (b->h << 6); y += dir * 64 * 3)
	{
		Pos p = box_hit (b, b->x + (gx >> 6), b->y + (y >> 6), &ae);
		if (p.p != cp)
		{
			set_caret (p, shift, ae);
			g_goalX = gx;
			return;
		}
	}
	set_caret (dir < 0 ? mkpos (0, 0) : doc_end (g_doc), shift);
	g_goalX = gx;
}

// "* " or "- " typed at a paragraph's start: a bulleted list; "1. ": a numbered one (as OneNote does).
static void auto_list ()
{
	Para *q = g_doc.p[g_caret.p];
	if (q->pf.list || g_caret.o < 2 || g_caret.o > 3 || q->ch[g_caret.o - 1] != ' ') return;
	int kind = 0;
	if (g_caret.o == 2 && (q->ch[0] == '*' || q->ch[0] == '-')) kind = LS_BULLET;
	if (g_caret.o == 3 && q->ch[0] == '1' && (q->ch[1] == '.' || q->ch[1] == ')')) kind = LS_NUMBER;
	if (!kind) return;
	int p = g_caret.p, e = g_caret.o;			// (the marker typed and its space: taken away)
	set_caret (mkpos (p, 0), false); set_caret (mkpos (p, e), true);
	ed_delete (false, false);
	ed_para (pf_list, kind);
}

static void goto_first_box ()
{
	Box *first = 0;
	for (Box *b : g_page->boxes) if (!b->title && (!first || b->y < first->y)) first = b;
	if (!first) first = box_create (TITLE_X, FIRST_Y);
	act_enter (first);
	set_caret (mkpos (0, 0), false);
}

// ---- images and files put on the page ---------------------------------------------------------------------------
static void obj_delete ()
{
	if (!g_obj || !g_page) return;
	for (size_t i = 0; i < g_page->boxes.size (); i++) if (g_page->boxes[i] == g_obj) { g_page->boxes.erase (g_page->boxes.begin () + (long) i); break; }
	if (g_hover == g_obj) g_hover = 0;
	box_free (g_obj);
	g_obj = 0;
	page_touch ();
	ui_view_dirty (g_pview);
}
// Where something pasted goes: in place of an empty note container (the one just started by a click), under the one
// being edited, under the object chosen, else under everything.
static void insert_point (int *x, int *y)
{
	if (g_act && !g_act->title)
	{
		bool empty = box_empty (g_act);
		box_layout (g_act);
		*x = g_act->x; *y = empty ? g_act->y : g_act->y + g_act->h + PAD_B + 24;
		act_leave ();
		return;
	}
	if (g_obj) { *x = g_obj->x; *y = g_obj->y + g_obj->h + 24; return; }
	act_leave ();
	*x = TITLE_X;
	*y = FIRST_Y;
	for (Box *b : g_page->boxes) if (!b->title) { box_layout (b); *y = wmax (*y, b->y + b->h + PAD_B + 24); }
}
// Bytes put on the page at (x, y): an image (when it is one) or an attached file; it is chosen. 0: not kept.
static Box *obj_add (const unsigned char *b, size_t n, const std::string &name, int x, int y, bool asImage)
{
	if (!g_page) return 0;
	std::string rel = media_add (*g_page->nb, b, n, name);
	if (rel.empty ()) return 0;
	Box *o = box_new (false);
	o->src = rel; o->name = safe_name (name); o->size = (long long) n;
	o->x = x; o->y = y;
	int w = 0, h = 0;
	unsigned *px = asImage ? image_pixels (b, (unsigned) n, &w, &h) : 0;
	if (px)
	{
		o->kind = BK_IMAGE; o->px = px; o->iw = w; o->ih = h; o->pxTried = true;
		int maxw = wclamp (g_vw - x - 60, 160, 900);			// (a big picture made to fit the page)
		o->w = wmin (w, maxw); o->h = wmax (8, (int) ((long long) h * o->w / wmax (1, w)));
	}
	else { o->kind = BK_FILE; o->w = 132; o->h = 112; }
	g_page->boxes.push_back (o);
	column_adopt (o);
	g_obj = o;
	if (o->y + wmin (o->h, 200) > g_sy + g_vh || o->y < g_sy) g_sy = wmax (0, o->y - 60);	// (shown where it went)
	page_touch ();
	ui_view_dirty (g_pview);
	return o;
}
static bool is_image_name (const std::string &n) { std::string e = file_ext (n); return e == "png" || e == "jpg" || e == "jpeg" || e == "bmp"; }
// Files (one path a line) put on the page at (x, y), side by side (x < 0: where pasting goes).
static int paths_add (const char *list, int x, int y)
{
	if (!g_page) return 0;
	if (x < 0) insert_point (&x, &y);
	int k = 0, x0 = x;
	std::string all (list);
	size_t a = 0;
	while (a < all.size ())
	{
		size_t e = all.find ('\n', a);
		std::string p = all.substr (a, e == std::string::npos ? std::string::npos : e - a);
		a = e == std::string::npos ? all.size () : e + 1;
		while (!p.empty () && (p.back () == '\r' || p.back () == ' ')) p.pop_back ();
		if (p.empty () || is_dir (p)) continue;
		int n = 0;
		char *d = read_all (p, &n);
		if (!d) continue;
		Box *o = obj_add ((const unsigned char *) d, (size_t) n, p, x, y, is_image_name (p));
		delete[] d;
		if (!o) continue;
		k++;
		if (o->kind == BK_FILE) { x += 140; if (x > x0 + 4 * 140) { x = x0; y += 120; } }
		else { y += o->h + 16; x = x0; }
	}
	return k;
}

static long page_key (long, long hid, long ch, long mods)
{
	if (!g_page || g_page->readOnly) return -1;
	bool shift = (mods & UI_MOD_SHIFT) != 0, ctrl = (mods & UI_MOD_CTRL) != 0, alt = (mods & UI_MOD_ALT) != 0;
	if (g_obj && g_obj->kind == BK_SHEET && g_sheetKey && g_sheetKey (g_obj, hid, ch, mods)) { ui_view_dirty (g_pview); return 0; }
	if (g_obj && g_obj->kind == BK_DIAGRAM && g_diagKey && g_diagKey (g_obj, hid, ch, mods)) { ui_view_dirty (g_pview); return 0; }
	if (g_obj)					// an image, a file chosen: deleted, moved by the arrows, opened
	{
		int step = shift ? 10 : 1;
		switch (hid)
		{
		case KEY_DELETE: case KEY_BACKSPACE: obj_delete (); return 0;
		case KEY_ESC: g_obj = 0; break;
		case KEY_ENTER: if (g_obj->kind == BK_DIAGRAM) { if (g_diagMouse) g_diagMouse (g_obj, 1, 0, 0, 2, 0); break; } if (g_obj->kind != BK_SHEET && g_obj->kind != BK_OTHER) ui_assoc_open ((long) media_path (g_obj).c_str ()); break;
		case KEY_LEFT: case KEY_RIGHT: case KEY_UP: case KEY_DOWN: if (g_column || g_obj->kind == BK_OTHER) break;	// (pocket: moved on the PC)
			if (hid == KEY_LEFT) { g_obj->x = wmax (8, g_obj->x - step); page_touch (); break; }
			if (hid == KEY_RIGHT) { g_obj->x += step; page_touch (); break; }
			if (hid == KEY_UP) { g_obj->y = wmax (title_bottom () + 12, g_obj->y - step); page_touch (); break; }
			g_obj->y += step; page_touch (); break;
		default: return -1;
		}
		ui_view_dirty (g_pview);
		return 0;
	}
	if (!g_act)
	{
		if (hid == KEY_TAB || hid == KEY_ENTER || hid == KEY_DOWN) { goto_first_box (); wake (); return 0; }
		return -1;
	}
	Pos c = g_caret;
	switch (hid)
	{
	case KEY_LEFT:
		if (has_sel () && !shift) { set_caret (sel_a (), false); break; }
		set_caret (ctrl ? word_left (c) : pos_left (c), shift);
		break;
	case KEY_RIGHT:
		if (has_sel () && !shift) { set_caret (sel_b (), false); break; }
		set_caret (ctrl ? word_right (c) : pos_right (c), shift);
		break;
	case KEY_UP: case KEY_DOWN:
		if (g_act->title && hid == KEY_DOWN) { goto_first_box (); break; }
		vertical_move (hid == KEY_UP ? -1 : 1, shift);
		break;
	case KEY_HOME:
		if (ctrl) set_caret (mkpos (0, 0), shift);
		else { const Para *q = g_doc.p[c.p]; set_caret (mkpos (c.p, q->ln[line_of (q, c.o, g_atEnd)].start), shift); }
		break;
	case KEY_END:
		if (ctrl) set_caret (doc_end (g_doc), shift);
		else
		{
			const Para *q = g_doc.p[c.p]; int l = line_of (q, c.o, g_atEnd); const Line &ln = q->ln[l];
			int e = ln.end; bool last = l == q->nln - 1;
			if (!last && e > ln.start && (q->ch[e - 1] == ' ' || q->ch[e - 1] == 0x0B)) { e--; last = true; }
			set_caret (mkpos (c.p, e), shift, !last);
		}
		break;
	case KEY_ENTER:
		if (ctrl || alt) return -1;
		if (g_act->title) { goto_first_box (); break; }
		if (shift) { unsigned lb = 0x0B; ed_type (&lb, 1); break; }
		{
			Para *q = g_doc.p[c.p];
			if (!has_sel () && q->len == 0 && q->pf.tag && !q->pf.list) { ed_para (pf_tag, 0); break; }	// (an empty to-do: the tag ends)
			ed_enter ();
			g_doc.p[g_caret.p]->pf.tag &= 0x7F;			// (the next to-do is not done)
		}
		break;
	case KEY_TAB:
		if (g_act->title) { goto_first_box (); break; }
		if (ctrl) return -1;
		if (in_table (g_doc.p[c.p])) { ed_cell_tab (shift); break; }	// (a table: the next cell; the last one: a new row)
		ed_para (pf_indent, shift ? -1 : 1);
		break;
	case KEY_BACKSPACE:
		if (!has_sel () && c.o == 0 && c.p == 0 && g_doc.p[0]->pf.tag) { ed_para (pf_tag, 0); break; }
		ed_delete (false, ctrl);
		break;
	case KEY_DELETE: ed_delete (true, ctrl); break;
	case KEY_ESC:
		if (has_sel ()) set_caret (g_caret, false);
		else act_leave ();
		break;
	default:
		if (ctrl && !alt && (ch == '.' || ch == '/'))			// (Ctrl+. bullets, Ctrl+/ numbers: OneNote's)
		{ ed_para (pf_list, ch == '.' ? LS_BULLET : LS_NUMBER); break; }
		if ((!ctrl || alt) && ((ch >= 32 && ch < 127) || (ch >= 0xA0 && ch < 0x110000)))	// (AltGr: [ { @ # € on AZERTY)
		{
			unsigned u = (unsigned) ch;
			ed_type (&u, 1, ED_TYPE);
			if (u == ' ' && !g_act->title) auto_list ();
			if (u == '[' && g_caret.o >= 2 && g_doc.p[g_caret.p]->ch[g_caret.o - 2] == '[' && !g_act->title && g_onWikiStart)
			{
				std::string t;
				if (g_onWikiStart (t))					// (a page chosen: its title and the brackets closed)
				{
					t += "]]";
					unsigned *w = new unsigned[t.size () + 1];
					int m = utf8_cps (t, w, (int) t.size () + 1);
					ed_type (w, m);
					delete[] w;
				}
			}
		}
		else return -1;
	}
	if (g_act) ensure_caret_visible ();
	wake ();
	return 0;
}

// ---- commands on the selection (the menus, the toolbar) -------------------------------------------------------------
static bool editing () { return g_act != 0; }
static void cmd_toggle (unsigned short flag) { if (editing ()) { ed_toggle (flag); wake (); } }
static void cmd_style (int st) { if (editing () && !g_act->title) { ed_para (pf_style, st); wake (); } }
static void cmd_list (int kind) { if (editing () && !g_act->title) { ed_para (pf_list, kind); wake (); } }
static void cmd_indent (int dir) { if (editing () && !g_act->title) { ed_para (pf_indent, dir); wake (); } }
static void cmd_tag (int tag) { if (editing () && !g_act->title) { ed_para (pf_tag, tag); wake (); } }
static void cmd_align (int a) { if (editing ()) { ed_para (pf_align, a); wake (); } }
static void cmd_color (unsigned c, bool hilite)
{
	if (!editing ()) return;
	CfChange ch; ch.what = hilite ? CH_HILITE : CH_COLOR; ch.color = c; ch.hilite = c;
	ch.ow = ch.oh = 0; ch.font = ch.size = 0; ch.setFlags = ch.clearFlags = 0;
	ed_format (ch); wake ();
}
static void cmd_clear_format () { if (editing ()) { ed_clear_format (); wake (); } }
static void cmd_select_all () { if (editing ()) { set_caret (mkpos (0, 0), false); set_caret (doc_end (g_doc), true); wake (); } }

// ---- tables in the text (Insert > Table; the table's menu) -----------------------------------------------------------
static bool in_a_table () { return editing () && !g_act->title && in_table (g_doc.p[g_caret.p]); }
// A table of nr x nc cells at the caret, as wide as its box (OneNote's look: thin grey lines).
static void cmd_table_insert (int nr, int nc)
{
	if (!editing () || g_act->title || in_table (g_doc.p[g_caret.p])) return;
	g_doc.page.left = g_doc.page.right = 0;
	g_doc.page.w = px642tw (wmax (g_act->w - 8, 160) << 6);
	ed_insert_table (nr, nc);
	if (Table *t = para_table (g_doc, g_doc.p[g_caret.p])) { t->bcolor = 0x9AA3AF; t->bw = 4; }
	wake ();
}
enum { TO_ROW_ABOVE, TO_ROW_BELOW, TO_COL_LEFT, TO_COL_RIGHT, TO_DEL_ROWS, TO_DEL_COLS, TO_DEL_TABLE, TO_MERGE, TO_SPLIT,
       TO_EVEN, TO_BORDERS_ALL, TO_BORDERS_NONE, TO_BORDERS_ROWS, TO_HEADER_SHADE, TO_NO_SHADE, TO_SELECT };
static void cmd_table (int op)
{
	if (!in_a_table ()) return;
	switch (op)
	{
	case TO_ROW_ABOVE: ed_table_rows (false); break;
	case TO_ROW_BELOW: ed_table_rows (true); break;
	case TO_COL_LEFT: ed_table_cols (false); break;
	case TO_COL_RIGHT: ed_table_cols (true); break;
	case TO_DEL_ROWS: ed_table_del_rows (); break;
	case TO_DEL_COLS: ed_table_del_cols (); break;
	case TO_DEL_TABLE: ed_table_delete (); break;
	case TO_MERGE: ed_table_merge (); break;
	case TO_SPLIT: ed_table_split (); break;
	case TO_EVEN: ed_table_even (); break;
	case TO_NO_SHADE: ed_table_fill (AUTO); break;
	case TO_HEADER_SHADE: ed_table_fill (0xE3EAF3); break;
	case TO_SELECT: ed_table_select (SEL_TABLE); break;
	case TO_BORDERS_ALL: case TO_BORDERS_NONE: case TO_BORDERS_ROWS:
	{
		int ta, tb;
		Table *t = table_at (g_caret.p, &ta, &tb);
		if (!t) break;
		Table *nt = table_copy (t);
		nt->border = (unsigned char) (op == TO_BORDERS_ALL ? TB_ALL : op == TO_BORDERS_NONE ? TB_NONE : TB_ROWS);
		ed_table_set (g_caret.p, nt);
		break;
	}
	}
	wake ();
}
// The table's menu (the right button in a table), at the view's point (vx, vy).
static void table_menu (int vx, int vy)
{
	static const char ITEMS[] = "Ins\xC3\xA9rer une ligne au-dessus\0Ins\xC3\xA9rer une ligne au-dessous\0Ins\xC3\xA9rer une colonne \xC3\xA0 gauche\0"
		"Ins\xC3\xA9rer une colonne \xC3\xA0 droite\0-\0Supprimer les lignes\0Supprimer les colonnes\0Supprimer le tableau\0-\0"
		"Fusionner les cellules\0Scinder la cellule\0Largeurs de colonnes \xC3\xA9gales\0-\0Toutes les bordures\0Lignes seulement\0Sans bordure\0-\0"
		"Ombrer les cellules\0Retirer l'ombrage\0-\0Choisir le tableau\0";
	static const int OPS[] = { TO_ROW_ABOVE, TO_ROW_BELOW, TO_COL_LEFT, TO_COL_RIGHT, -1, TO_DEL_ROWS, TO_DEL_COLS, TO_DEL_TABLE, -1,
		TO_MERGE, TO_SPLIT, TO_EVEN, -1, TO_BORDERS_ALL, TO_BORDERS_ROWS, TO_BORDERS_NONE, -1, TO_HEADER_SHADE, TO_NO_SHADE, -1, TO_SELECT };
	char t[1024]; int n = 0;
	for (const char *p = ITEMS; *p; p += strlen (p) + 1) { const char *s2 = TR (p); size_t l = strlen (s2); if (n + (int) l + 2 >= (int) sizeof t) break; memcpy (t + n, s2, l + 1); n += (int) l + 1; }
	t[n] = 0;
	long k = ui_popup_local (vx + g_pvx, vy + g_pvy, (long) t, 300);
	if (k >= 0 && k < (long) (sizeof OPS / sizeof OPS[0]) && OPS[k] >= 0) cmd_table (OPS[k]);
}

static void page_create_view (int x, int y, int w, int h)
{
	g_pview = ui_view (x, y, w, h, UVW_FOCUS);
	ui_view_on (g_pview, (long) page_paint, (long) page_mouse, (long) page_key, (long) page_wheel);
	g_vw = w; g_vh = h;
}

// The page shown (the one before left: its box closed).
static void page_show (Page *p)
{
	act_leave ();
	g_page = p; g_hover = 0; g_obj = 0; g_sy = 0; m_mode = MM_NONE;
	if (g_pview) ui_view_dirty (g_pview);
}

} // namespace fo

#endif
