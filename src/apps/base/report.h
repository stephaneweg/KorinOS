//
// report.h -- a report in Base (docs/DESIGN-BASE-DE-DONNEES.md, screen i ; study §6.3): its preview (the page as it
// will come out, on white paper whatever the theme: the report's own colours are the document's, black on white,
// everything around the page follows the theme's tokens), page by page, zoomed ; « Exporter en PDF » (Letters' PDF
// writer: DejaVu embedded as subsets, the text stays text) and « Imprimer » (PrinterKit: the same drawing). The pages
// come from src/lib/dbforms/dbreports.h, laid out once with one measure of texts (UIKit's DejaVu at 64 px, scaled):
// the preview, the PDF and the paper have the same lines and the same pages.
//
// « État rapide » (quick_report): a list of a table's or a query's records, its fields in columns, a total under each
// amount, « Page n sur N ».
//
#ifndef _base_report_h
#define _base_report_h

#include <math.h>
#include <memory>
#include "ui.h"
#include "reportrun.h"
#include "../letters/pdfwrite.h"
#include <pdfprint.h>

namespace bu {

// ---- the measure of texts (points), the same for the layout, the preview and the PDF --------------------------------------
static long r_font (bool bold, bool italic) { return ui_font_get (bold ? (italic ? UFN_BOLDITALIC : UFN_BOLD) : italic ? UFN_ITALIC : UFN_SANS); }
static const int R_REF_PX = 64;
static float r_measure (const std::string &s, float size, bool bold)
{
	return (float) ui_text_width ((long) s.c_str (), R_REF_PX, r_font (bold, false)) * size / (float) R_REF_PX;
}

// ---- the PDF's fonts (DejaVu, as Diagram and Folio embed them) ------------------------------------------------------------
enum { RF_FACES = 4 };
static const char *const RF_FILE[RF_FACES] = { "DejaVuSans", "DejaVuSans-Bold", "DejaVuSans-Oblique", "DejaVuSans-BoldOblique" };
static struct { char *data; int len; const unsigned char *cmap; bool tried; } s_rttf[RF_FACES];
static inline unsigned rbe16 (const unsigned char *p) { return (unsigned) p[0] << 8 | p[1]; }
static inline unsigned rbe32 (const unsigned char *p) { return (unsigned) p[0] << 24 | (unsigned) p[1] << 16 | (unsigned) p[2] << 8 | p[3]; }
static bool rttf_load (int face)
{
	if (s_rttf[face].tried) return s_rttf[face].cmap != 0;
	s_rttf[face].tried = true;
	char path[96];
#if defined(__x86_64__)
	snprintf (path, sizeof path, "/res/fonts/%s.ttf", RF_FILE[face]);
#else
	snprintf (path, sizeof path, "/fonts/%s.ttf", RF_FILE[face]);
#endif
	FILE *f = fopen (path, "rb");
	if (!f) return false;
	fseek (f, 0, SEEK_END); long sz = ftell (f); fseek (f, 0, SEEK_SET);
	s_rttf[face].data = new char[(size_t) sz + 1];
	s_rttf[face].len = (int) fread (s_rttf[face].data, 1, (size_t) sz, f);
	fclose (f);
	const unsigned char *b = (const unsigned char *) s_rttf[face].data;
	int len = s_rttf[face].len;
	if (len < 12) return false;
	for (int i = 0, n = (int) rbe16 (b + 4); i < n && 12 + i * 16 + 16 <= len; i++)
	{
		const unsigned char *e = b + 12 + i * 16;
		if (memcmp (e, "cmap", 4)) continue;
		unsigned off = rbe32 (e + 8);
		if (off + 4 > (unsigned) len) return false;
		for (int j = 0, k = (int) rbe16 (b + off + 2); j < k && off + 4 + j * 8 + 8 <= (unsigned) len; j++)
		{
			const unsigned char *r = b + off + 4 + j * 8;
			unsigned so = off + rbe32 (r + 4);
			if (so + 14 > (unsigned) len) continue;
			if (rbe16 (b + so) == 4 && ((rbe16 (r) == 3 && rbe16 (r + 2) == 1) || rbe16 (r) == 0)) { s_rttf[face].cmap = b + so; return true; }
		}
	}
	return false;
}
static unsigned rttf_gid (const unsigned char *m, unsigned cp)
{
	if (cp > 0xFFFF) return 0;
	int seg = (int) rbe16 (m + 6) / 2;
	const unsigned char *ends = m + 14, *starts = ends + seg * 2 + 2, *deltas = starts + seg * 2, *ranges = deltas + seg * 2;
	for (int i = 0; i < seg; i++)
	{
		if (cp > rbe16 (ends + i * 2)) continue;
		unsigned st = rbe16 (starts + i * 2);
		if (cp < st) return 0;
		unsigned ro = rbe16 (ranges + i * 2);
		if (!ro) return (cp + rbe16 (deltas + i * 2)) & 0xFFFF;
		unsigned g = rbe16 (ranges + i * 2 + ro + (cp - st) * 2);
		return g ? (g + rbe16 (deltas + i * 2)) & 0xFFFF : 0;
	}
	return 0;
}
static unsigned r_next_cp (const std::string &s, size_t &i)
{
	unsigned c = (unsigned char) s[i++];
	if (c < 0x80) return c;
	int n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
	c &= 0x3F >> n;
	while (n-- > 0 && i < s.size ()) c = c << 6 | ((unsigned char) s[i++] & 0x3F);
	return c;
}
// The pages into a PDF writer (or PrinterKit's PrintWriter): each glyph where the measure puts it.
static void report_pdf (pdfw::Writer &w, const bf::Report &r, const std::vector<bf::RPage> &pages)
{
	int fid[RF_FACES] = { -2, -2, -2, -2 };
	for (const bf::RPage &pg : pages)
	{
		w.begin_page (r.pageW, r.pageH);
		if (w.page_wanted ())
			for (const bf::ROp &o : pg.ops)
			{
				if (o.kind == bf::RO_LINE)
				{
					float xy[4] = { o.x, o.y, o.x + o.w, o.y + o.h };
					unsigned char vb[2] = { 0, 1 };
					w.path_ex (xy, vb, 2, o.rgb, o.lw, 0, 0, false);
					continue;
				}
				if (o.kind == bf::RO_FRAME)
				{
					float xy[10] = { o.x, o.y, o.x + o.w, o.y, o.x + o.w, o.y + o.h, o.x, o.y + o.h, o.x, o.y };
					unsigned char vb[5] = { 0, 1, 1, 1, 1 };
					w.path_ex (xy, vb, 5, o.rgb, o.lw, 0, 0, false);
					continue;
				}
				int face = (o.bold ? 1 : 0) + (o.italic ? 2 : 0);
				if (fid[face] == -2) fid[face] = rttf_load (face) ? w.add_font ((const unsigned char *) s_rttf[face].data, (unsigned) s_rttf[face].len) : -1;
				if (fid[face] < 0) continue;
				long uf = r_font (o.bold, o.italic);
				float sc = o.size / (float) R_REF_PX;
				for (size_t i = 0; i < o.s.size ();)
				{
					size_t at = i;
					unsigned cp = r_next_cp (o.s, i);
					float dx = at ? (float) ui_text_prefix ((long) o.s.c_str (), (long) at, R_REF_PX, uf) * sc : 0;
					// (the face is already the bold or the oblique one: no made bold nor slant on it)
					if (cp != ' ' && cp != 0xA0) w.glyph (fid[face], o.size, o.x + dx, o.base, rttf_gid (s_rttf[face].cmap, cp), cp, o.rgb, false, false);
				}
			}
		w.end_page ();
	}
}

// ---- a quick report from a table or a query (« État rapide ») ---------------------------------------------------------------
static bf::RCtl r_label (const std::string &t, float x, float y, float w, float h, float size, bool bold, int align = bf::RA_LEFT)
{
	bf::RCtl c; c.kind = bf::R_LABEL; c.text = t; c.x = x; c.y = y; c.w = w; c.h = h; c.size = size; c.bold = bold; c.align = align; return c;
}
static bf::RCtl r_text (const std::string &t, float x, float y, float w, float h, float size, bool bold, int align = bf::RA_LEFT)
{
	bf::RCtl c = r_label (t, x, y, w, h, size, bold, align); c.kind = bf::R_TEXT; return c;
}
static bf::RCtl r_line (float x, float y, float w, float lw = 0.75f) { bf::RCtl c; c.kind = bf::R_LINE; c.x = x; c.y = y; c.w = w; c.h = 0; c.lineW = lw; return c; }
static bf::Report quick_report (const std::string &name, const std::string &source, bool sourceQuery, const bm::Table &t)
{
	bf::Report r;
	r.name = name; r.source = source; r.sourceQuery = sourceQuery;
	float W = r.bodyW ();
	// the columns: each field its width by its kind, as many as fit (landscape when more than 7)
	std::vector<const bm::Field *> fs;
	for (const bm::Field &f : t.fields) if (f.kind != bm::K_BLOB && f.kind != bm::K_AUTO) fs.push_back (&f);
	if (fs.size () > 7) { std::swap (r.pageW, r.pageH); W = r.bodyW (); }
	auto width = [] (int k) { return k == bm::K_MEMO ? 160.f : k == bm::K_DATE ? 62.f : k == bm::K_DATETIME ? 90.f : k == bm::K_MONEY ? 72.f : k == bm::K_INT || k == bm::K_REAL ? 50.f : k == bm::K_BOOL ? 36.f : 110.f; };
	float total = 0;
	std::vector<float> ws;
	for (const bm::Field *f : fs) { ws.push_back (width (f->kind)); total += ws.back () + 6; }
	float k = total > W ? W / total : 1.f;
	if (k < 0.6f)		// (too many: the first ones that fit)
	{
		float acc = 0; size_t n = 0;
		while (n < fs.size () && acc + (ws[n] + 6) * 0.6f <= W) acc += (ws[n++] + 6) * 0.6f;
		fs.resize (n); ws.resize (n); k = 0.6f;
	}
	r.rhead.h = 40;
	r.rhead.ctls = { r_label (name, 0, 0, W * 0.7f, 26, 18, true), r_text ("=Format(Date();\"jj/mm/aaaa\")", W * 0.7f, 6, W * 0.3f, 16, 9, false, bf::RA_RIGHT) };
	r.phead.h = 22;
	r.detail.h = 16;
	r.rfoot.h = 26;
	float x = 0;
	bool any = false;
	for (size_t i = 0; i < fs.size (); i++)
	{
		const bm::Field &f = *fs[i];
		float w = ws[i] * k;
		bool num = f.kind == bm::K_INT || f.kind == bm::K_REAL || f.kind == bm::K_MONEY;
		int al = num ? bf::RA_RIGHT : f.kind == bm::K_BOOL ? bf::RA_CENTER : bf::RA_LEFT;
		r.phead.ctls.push_back (r_label (f.caption.empty () ? f.name : f.caption, x, 2, w, 14, 9, true, al));
		bf::RCtl c = r_text (f.name, x, 1, w, 14, 9, false, al);
		c.canGrow = f.kind == bm::K_MEMO;
		r.detail.ctls.push_back (c);
		if (f.kind == bm::K_MONEY) { r.rfoot.ctls.push_back (r_text ("=Somme([" + f.name + "])", x - 20, 6, w + 20, 14, 9, true, bf::RA_RIGHT)); any = true; }
		x += w + 6 * k;
	}
	r.phead.ctls.push_back (r_line (0, 19, W, 1));
	r.rfoot.ctls.push_back (r_line (0, 2, W, 1));
	r.rfoot.ctls.push_back (r_text ("=Compte(*) & \" enregistrement(s)\"", 0, 6, 200, 14, 9, false));
	(void) any;
	r.pfoot.h = 20;
	r.pfoot.ctls = { r_text ("=\"Page \" & [Page] & \" sur \" & [Pages]", 0, 4, W, 14, 8, false, bf::RA_CENTER) };
	return r;
}

// ---- the preview ------------------------------------------------------------------------------------------------------------
static const int RP_STRIP = 46;
struct RPreview
{
	bf::Report rep;
	std::string orig;			// (the name it was opened by)
	std::unique_ptr<ReportRun> run;
	std::vector<bf::RPage> pages;
	std::string problem;
	long view = 0;
	long bFirst = 0, bPrev = 0, lPos = 0, bNext = 0, bLast = 0, bZoom = 0, bPrint = 0, bPdf = 0;
	int cur = 0, zoom = 0, scroll = 0, docH = 0;		// zoom: 0 the whole page, 1 the width, 2 100 %, 3 75 %, 4 150 %
	int vw = 0, vh = 0;
	bool shown = false;
	bool (*ask_params) (const bq::Built &b, std::vector<std::string> &vals) = 0;
	bool paramsMissing = false;

	void build ()
	{
		bFirst = ui_pushbutton (-200, -200, 36, 32, (long) "\xE2\x87\xA4", UB_GHOST); ui_w_tip (bFirst, (long) TR ("Premi\xC3\xA8re page"));
		bPrev = ui_pushbutton (-200, -200, 36, 32, (long) "\xE2\x97\x80", UB_GHOST); ui_w_tip (bPrev, (long) TR ("Page pr\xC3\xA9" "c\xC3\xA9" "dente"));
		lPos = ui_label (-200, -200, 120, 24, (long) "", 0);
		bNext = ui_pushbutton (-200, -200, 36, 32, (long) "\xE2\x96\xB6", UB_GHOST); ui_w_tip (bNext, (long) TR ("Page suivante"));
		bLast = ui_pushbutton (-200, -200, 36, 32, (long) "\xE2\x87\xA5", UB_GHOST); ui_w_tip (bLast, (long) TR ("Derni\xC3\xA8re page"));
		bZoom = ui_dropdown (-200, -200, 150, 32, (long) TR ("Page enti\xC3\xA8re|Largeur|100 %|75 %|150 %"));
		bPrint = ui_pushbutton (-200, -200, 110, 32, (long) TR ("Imprimer\xE2\x80\xA6"), 0);
		bPdf = ui_pushbutton (-200, -200, 150, 32, (long) TR ("Exporter en PDF\xE2\x80\xA6"), 0);
		show (false);
	}
	long *widgets (int &k)
	{
		static long w[8];
		long a[] = { bFirst, bPrev, lPos, bNext, bLast, bZoom, bPrint, bPdf };
		k = 8; memcpy (w, a, sizeof a);
		return w;
	}
	void show (bool on)
	{
		shown = on;
		if (on) return;
		int k; long *w = widgets (k);
		for (int i = 0; i < k; i++) ui_w_show (w[i], 0);
		if (view) ui_w_show (view, 0);
	}
	// the report from the base (or the designer's), laid out
	bool open (const std::string &name)
	{
		rep = bf::Report (); rep.name = orig = name;
		if (!bf::from_json (g_db.object_def ("report", name), rep)) { problem = TR ("La d\xC3\xA9" "finition de cet \xC3\xA9tat ne se lit pas."); pages.clear (); return false; }
		rep.name = name;
		return start ();
	}
	bool start ()
	{
		problem.clear (); pages.clear (); cur = 0; scroll = 0; paramsMissing = false;
		run.reset (new ReportRun (g_db));
		run->meas = r_measure;
		FSource s = data_source (g_db, rep.source, rep.sourceQuery);
		if (!s.problem.empty ()) { problem = s.problem; return false; }
		if (s.query && !s.b.params.empty () && (!ask_params || !ask_params (s.b, run->pvals)))
		{
			paramsMissing = true;
			problem = TR ("Les param\xC3\xA8tres de la requ\xC3\xAAte n'ont pas \xC3\xA9t\xC3\xA9 donn\xC3\xA9s : rouvrez l'\xC3\xA9tat pour les donner.");
			return false;
		}
		if (!run->load (rep)) { problem = run->problem; return false; }
		pages = bf::layout_report (rep, *run);
		if (view) ui_view_dirty (view);
		return true;
	}
	std::string expr_problem () const { return run ? run->problem : std::string (); }
	// the base closes (or another opens): the prepared statements go first, nothing of this base kept
	void reset ()
	{
		run.reset ();
		pages.clear (); orig.clear (); problem.clear (); cur = 0; scroll = 0;
		if (view) ui_view_dirty (view);
	}
	// laid out again from the base (F5 ; the report opened again: its data may have changed)
	void refresh ()
	{
		std::vector<std::string> keep = run ? run->pvals : std::vector<std::string> ();
		int at = cur;
		rep = bf::Report (); rep.name = orig;
		if (!bf::from_json (g_db.object_def ("report", orig), rep)) return;
		rep.name = orig;
		problem.clear (); pages.clear ();
		run.reset (new ReportRun (g_db));
		run->meas = r_measure;
		run->pvals = keep;
		if (!run->load (rep)) problem = run->problem;
		else pages = bf::layout_report (rep, *run);
		go (at);
	}

	void place (int x, int y, int w, int h)
	{
		ui_fill (x, y, w, RP_STRIP, jet (J_FACE));
		ui_fill (x, y + RP_STRIP - 1, w, 1, jet (J_LIGNE));
		int bx = x + 10, by = y + 7;
		bool ok = problem.empty () && !pages.empty ();
		auto put = [&] (long wd, int wid, int gap, bool on) { if (on) { bx += gap; ui_w_move (wd, bx, by + (wd == lPos ? 5 : 0), wid, wd == lPos ? 24 : 32); bx += wid; } ui_w_show (wd, on); };
		put (bFirst, 36, 0, ok); put (bPrev, 36, 6, ok); put (lPos, 110, 6, ok); put (bNext, 36, 6, ok); put (bLast, 36, 6, ok);
		put (bZoom, 150, 18, ok); put (bPrint, 110, 18, ok); put (bPdf, 150, 6, ok);
		ui_w_set_value (bZoom, zoom);
		pos_text ();
		ui_w_move (view, x, y + RP_STRIP, w, h - RP_STRIP);
		ui_w_show (view, 1);
		ui_view_dirty (view);
	}
	void pos_text ()
	{
		char b[64];
		snprintf (b, sizeof b, TR ("Page %d sur %d"), cur + 1, (int) pages.size ());
		if (lPos) ui_w_set_text (lPos, (long) b);
	}
	// points to pixels of the view
	double scale () const
	{
		double fit = wmin ((double) (vw - 60) / rep.pageW, (double) (vh - 40) / rep.pageH), wid = (double) (vw - 60) / rep.pageW;
		switch (zoom) { case 0: return wmax (0.2, fit); case 1: return wmax (0.2, wid); case 3: return 0.75 * 96 / 72; case 4: return 1.5 * 96 / 72; default: return 96.0 / 72; }
	}
	void paint (long w, long h)
	{
		vw = (int) w; vh = (int) h;
		ui_fill (0, 0, w, h, desk ());
		if (!problem.empty () || pages.empty ())
		{
			text (problem.empty () ? std::string (TR ("Cet \xC3\xA9tat n'a pas de page.")) : problem, 30, 40, jet (J_TEXTE1), 14, false, (int) w - 60);
			return;
		}
		double sc = scale ();
		int pw = (int) lround (rep.pageW * sc), ph = (int) lround (rep.pageH * sc);
		docH = ph + 40;
		scroll = wmax (0, wmin (scroll, docH - (int) h));
		int ox = wmax (30, ((int) w - pw) / 2), oy = 20 - scroll;
		// the paper: white, its shadow (the paper's colours are the document's, not the theme's)
		ui_fill (ox + 3, oy + 3, pw, ph, jet (J_LIGNE_FORTE));
		ui_fill (ox, oy, pw, ph, 0xFFFFFF);
		for (const bf::ROp &o : pages[(size_t) cur].ops)
		{
			int x = ox + (int) lround (o.x * sc), y = oy + (int) lround (o.y * sc);
			if (o.kind == bf::RO_LINE || o.kind == bf::RO_FRAME)
			{
				int t = wmax (1, (int) lround (o.lw * sc));
				int x2 = ox + (int) lround ((o.x + o.w) * sc), y2 = oy + (int) lround ((o.y + o.h) * sc);
				if (o.kind == bf::RO_FRAME)
				{
					ui_fill (x, y, x2 - x, t, o.rgb); ui_fill (x, y2 - t, x2 - x, t, o.rgb);
					ui_fill (x, y, t, y2 - y, o.rgb); ui_fill (x2 - t, y, t, y2 - y, o.rgb);
				}
				else if (y == y2) ui_fill (wmin (x, x2), y, abs (x2 - x) + 1, t, o.rgb);
				else if (x == x2) ui_fill (x, wmin (y, y2), t, abs (y2 - y) + 1, o.rgb);
				else ui_vp_line (x * 16, y * 16, x2 * 16, y2 * 16, t * 16, o.rgb);
				continue;
			}
			int px = (int) lround (o.size * sc);
			if (px < 3) { ui_fill (x, oy + (int) lround ((o.base - o.size * 0.5f) * sc), wmax (1, (int) lround (o.w * sc)), 1, ui_mix (0xFFFFFF, o.rgb, 120)); continue; }
			ui_text ((long) o.s.c_str (), x, oy + (int) lround (o.base * sc), o.rgb, px, r_font (o.bold, o.italic), 0);
		}
	}
	void go (int p)
	{
		cur = wmax (0, wmin (p, (int) pages.size () - 1));
		scroll = 0;
		pos_text ();
		ui_view_dirty (view);
	}
	long wheel (long n)
	{
		if (docH > vh) { scroll = wmax (0, wmin (scroll - (int) n * 60, docH - vh)); ui_view_dirty (view); }
		else go (cur - (int) n);
		return 0;
	}
	long key (long hid, long, long)
	{
		switch (hid)
		{
		case KEY_PGDN: case KEY_RIGHT: go (cur + 1); return 0;
		case 0x4B: case KEY_LEFT: go (cur - 1); return 0;
		case KEY_HOME: go (0); return 0;
		case 0x4D: go ((int) pages.size () - 1); return 0;
		case 0x3E: refresh (); return 0;			// (F5 : les données relues)
		case KEY_DOWN: return wheel (-1);
		case KEY_UP: return wheel (1);
		}
		return -1;
	}
	// ---- PDF, printing ---------------------------------------------------------------------------------------------
	void export_pdf ()
	{
		if (pages.empty ()) return;
		char path[512] = "";
		ui_file_filter ((long) "*.pdf");
		long ok = ui_file_save ((long) "HOME:/documents", (long) (rep.name + ".pdf").c_str (), (long) path, sizeof path);
		ui_file_filter (0);
		if (!ok || !path[0]) return;
		std::string out = path;
		if (out.size () < 4 || strcasecmp (out.c_str () + out.size () - 4, ".pdf")) out += ".pdf";
		pdfw::Writer w;
		w.info (rep.name.c_str (), 0, 0, "Base (Korin OS)");
		report_pdf (w, rep, pages);
		unsigned n = 0;
		unsigned char *pdf = w.finish (&n);
		FILE *f = pdf && n ? fopen (out.c_str (), "wb") : 0;
		bool done = f && fwrite (pdf, 1, n, f) == n;
		if (f) fclose (f);
		delete[] pdf;
		if (!done) say (TR ("Exporter en PDF"), TR ("Le fichier n'a pas pu \xC3\xAAtre \xC3\xA9" "crit."));
		else
		{
			char m[600]; snprintf (m, sizeof m, TR ("%d page(s) export\xC3\xA9" "e(s) : %s"), (int) pages.size (), out.c_str ());
			say (TR ("Exporter en PDF"), m);
		}
	}
	void print ()
	{
		if (pages.empty ()) return;
		PrintPrinter pr[4];
		if (!printerkit_kit_open () || print_printers ((long) pr, 4) <= 0)
		{
			say (TR ("Imprimer"), TR ("Aucune imprimante n'est install\xC3\xA9" "e. Ajoutez-en une dans R\xC3\xA9glages \xE2\x80\xBA Imprimantes, ou exportez en PDF."));
			return;
		}
		long j = print_ask (rep.name.c_str (), (int) pages.size (), cur + 1, rep.pageW, rep.pageH);
		if (!j) return;
		{ PrintWriter w (j); report_pdf (w, rep, pages); }
		print_end (j);
	}
	bool widget (long w, long code)
	{
		int k; long *all = widgets (k);
		bool mine = false;
		for (int i = 0; i < k; i++) if (all[i] == w) mine = true;
		if (!mine) return false;
		if (w == bZoom) { if (code == UN_CHANGE) { zoom = (int) ui_w_get_value (bZoom); scroll = 0; ui_view_dirty (view); } return true; }
		if (code != UN_ACTIVATE) return true;
		if (w == bFirst) go (0);
		else if (w == bPrev) go (cur - 1);
		else if (w == bNext) go (cur + 1);
		else if (w == bLast) go ((int) pages.size () - 1);
		else if (w == bPdf) export_pdf ();
		else if (w == bPrint) print ();
		return true;
	}
	std::string status () const
	{
		if (!problem.empty ()) return problem;
		std::string s = rep.name + " \xC2\xB7 " + std::to_string (pages.size ()) + TR (" page(s)") + " \xC2\xB7 " + std::to_string (run ? run->rows () : 0) + TR (" enregistrement(s)");
		std::string e = expr_problem ();
		if (!e.empty ()) s += std::string (" \xC2\xB7 ") + TR ("expression refus\xC3\xA9" "e : ") + e;
		return s;
	}
};

} // namespace bu
#endif
