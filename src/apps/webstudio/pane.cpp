//
// pane.cpp -- le volet de gauche : l'arbre de l'espace choisi, et les quatre espaces en bas
//
#include "ui.h"
#include <algorithm>
#include <set>

long g_pane;
static Hots s_hots;
static Scroll s_scroll;
static std::set<Str> s_open;						// les dossiers deplies
static Str s_sel;
struct Row { Str rel; const Entry *e; int depth; };
static std::vector<Row> s_rows;
static int s_treeH;
enum { R = 28, B = 32 };

void pane_dirty () { ui_view_dirty (g_pane); }
void pane_reset () { s_open.clear (); s_sel.clear (); s_scroll.pos = 0; }
Str pane_file () { return s_sel; }
Str pane_dir ()
{
	if (s_sel.empty ()) { Doc *d = g.code (); return d ? dir_name (d->rel) : Str (); }
	return is_dir (g.site.path (s_sel)) ? s_sel : dir_name (s_sel);
}
static bool shown (const Str &rel)
{
	for (Str d = dir_name (rel); !d.empty (); d = dir_name (d)) if (!s_open.count (d)) return false;
	return true;
}
static void rows ()							// les fichiers d'un dossier suivent le dossier
{
	s_rows.clear ();
	std::function<void (const Str &, int)> add = [&] (const Str &dir, int depth) {
		for (const Entry &e : g.site.files) if (dir_name (e.rel) == dir) { s_rows.push_back ({ e.rel, &e, depth }); if (e.dir && s_open.count (e.rel)) add (e.rel, depth + 1); }
	};
	add ("", 0);
}
void pane_reveal (const Str &rel)
{
	for (Str d = dir_name (rel); !d.empty (); d = dir_name (d)) s_open.insert (d);
	s_sel = rel;
	rows ();
	for (size_t i = 0; i < s_rows.size (); i++) if (s_rows[i].rel == rel && s_treeH > R) { s_scroll.set ((int) s_rows.size () * R + 12, s_treeH); s_scroll.show ((int) i * R, R + 6); }
	pane_dirty ();
}
static void toggle (const Str &rel) { if (!s_open.erase (rel)) s_open.insert (rel); pane_dirty (); }
static void activate (const Str &rel)
{
	if (is_dir (g.site.path (rel))) toggle (rel);
	else open_file (rel);
}
static void file_menu (const Str &rel, int x, int y)
{
	bool dir = rel.empty () || is_dir (g.site.path (rel));
	Strs t;
	std::vector<int> id;
	auto add = [&] (const char *s, int i) { t.push_back (s); id.push_back (i); };
	if (!dir) { add ("Ouvrir", 1); if (is_page (rel)) add ("Voir dans Jet", 2); add ("-", 0); }
	add ("Nouvelle page...", 3); add ("Nouveau fichier...", 4); add ("Nouveau dossier...", 5); add ("Ajouter des fichiers...", 6); add ("-", 0);
	if (!rel.empty ()) { add ("Renommer...", 7); add ("Supprimer...", 8); add ("-", 0); add ("Copier son adresse", 9); }
	add ("Montrer dans Fichiers", 10);
	int r = popup (g_pane, x, y, t);
	switch (r < 0 || r >= (int) id.size () ? 0 : id[(size_t) r])
	{
	case 1: open_file (rel); break;
	case 2: open_file (rel); view_in_jet (); break;
	case 3: ask_file ("page.html", false); break;
	case 4: ask_file ("", false); break;
	case 5: ask_file ("", true); break;
	case 6: command (M_ADDFILES); break;
	case 7: rename_file (rel); break;
	case 8: delete_file (rel); break;
	case 9: { Doc *d = g.code (); Str u = d ? link_to (d->rel, rel) : "/" + url_encode (rel); ui_clip_set ((long) u.data (), (long) u.size ()); status (Str (TR ("Copié :")) + " " + u); break; }
	case 10: ui_assoc_open ((long) real_path (g.site.path (dir ? rel : dir_name (rel))).c_str ()); break;
	}
}
static const char *file_glyph (const Entry &e)
{
	Str x = ext_of (e.rel);
	if (is_page (e.rel)) return "glyph-tb-code";
	if (is_image (e.rel)) return "glyph-tb-image";
	if (is_database (e.rel)) return "glyph-tb-database";
	if (x == "css") return "glyph-tb-theme";
	if (x == "js" || x == "mjs" || x == "json") return "glyph-tb-braces";
	return "glyph-tb-file";
}
static void line (int x, int y, int w, int depth, const char *gl, const Str &name, bool on, bool hot, unsigned ink = 0)
{
	if (on || hot) { unsigned c = on ? ui_mix (jet (TJ_SUNKEN), jet (TJ_ACCENT), 44) : jet (TJ_HOVER); ui_rbox (x + 6, y, w - 12, R, 6, c, c); }
	int tx = x + 12 + depth * 16;
	if (gl) { glyph (gl, tx + 14, y + 6, 16, on ? accent () : jet (TJ_TEXT3)); tx += 36; }
	text (name, tx, y + 19, ink ? ink : on ? accent () : jet (TJ_TEXT1), 13, 0, w - tx - 22);
}
static int files (int w, int y0)
{
	rows ();
	int y = y0;
	for (size_t i = 0; i < s_rows.size (); i++, y += R)
	{
		if (y + R < 0 || y > s_treeH) continue;
		const Row r = s_rows[i];
		bool on = r.rel == s_sel, open = s_open.count (r.rel) > 0;
		unsigned ink = 0;
		char mark = 0;
		for (auto &d : g.docs) if (d->rel == r.rel && d->kind == DK_CODE && d->code.dirty ()) mark = '*';
		if (!mark && g_repo.repo) for (const Diff &d : g_repo.changes) if (d.rel == r.rel || (r.e->dir && !open && begins (d.rel, (r.rel + "/").c_str ()))) mark = r.e->dir ? '.' : d.what;
		if (r.e->dir && base_name (r.rel)[0] == '.') ink = jet (TJ_TEXT3);
		line (0, y, w, r.depth, r.e->dir ? "glyph-tb-open" : file_glyph (*r.e), base_name (r.rel), on, s_hots.hover (0, y, w, R), ink);
		if (r.e->dir) chevron (16 + r.depth * 16, y + R / 2, open, jet (TJ_TEXT2));
		if (mark == '*' || mark == '.') ui_vp_disc ((w - 20) * 16, (y + R / 2) * 16, 44, mark == '*' ? jet (TJ_TEXT2) : tone (TJ_WARNING));
		else if (mark) { Str m (1, mark); text (m, w - 24, y + 18, tone (mark == 'A' ? TJ_SUCCESS : mark == 'U' ? TJ_DANGER : TJ_WARNING), 11, F_BOLD ()); }
	}
	return (int) s_rows.size () * R;
}
struct Plain { Str name; const char *gl; int depth; bool on; std::function<void ()> run; std::function<void (int, int)> menu; Str right; int head; };	// head 1 : un titre
static std::vector<Plain> plain ()
{
	std::vector<Plain> v;
	if (g.space == SP_SITE)
	{
		static const struct { const char *t, *gl; } P[] = { { "Vue d'ensemble", "glyph-tb-globe" }, { "Journal du serveur", "glyph-tb-notes" }, { "Sur ce PC", "glyph-tb-server" }, { "Publication", "glyph-tb-export" } };
		for (int i = 0; i < 4; i++) v.push_back ({ TR (P[i].t), P[i].gl, 0, g_sitePage == i, [i] { g_sitePage = i; layout_all (); }, nullptr, "", 0 });
	}
	else if (g.space == SP_DATA)
	{
		for (const DataRow &r : data_rows ())
		{
			static const char *const G[] = { "glyph-tb-database", "glyph-tb-table", "glyph-tb-eye", 0, "glyph-tb-query" };
			v.push_back ({ r.name, G[r.kind], r.depth, r.on, r.kind == 3 ? nullptr : std::function<void ()> ([r] { data_pick (r); }), [r] (int x, int y) { data_menu (r, x, y); }, r.kind == 1 && r.rows >= 0 ? num (r.rows) : Str (), r.kind == 3 });
		}
	}
	else
	{
		std::vector<Report> &L = report_list ();
		int cur = report_current ();
		if (cur >= 0 && cur < (int) L.size ())
		{
			const Report &r = L[(size_t) cur];
			v.push_back ({ TR ("Tout"), "glyph-tb-report", 0, g_reportCat < 0, [] { g_reportCat = -1; report_dirty (); pane_dirty (); }, nullptr, num (r.count (LV_ERROR) + r.count (LV_WARN) + r.count (LV_NOTE)), 0 });
			static const char *const G[] = { "glyph-tb-link", "glyph-tb-code", "glyph-tb-person", "glyph-tb-find", "glyph-tb-datetime", "glyph-lock" };
			for (int c = 0; c < CAT_COUNT; c++) { int n = r.count (LV_ERROR, c) + r.count (LV_WARN, c) + r.count (LV_NOTE, c); v.push_back ({ TR (cat_name (c)), G[c], 0, g_reportCat == c, [c] { g_reportCat = c; report_dirty (); pane_dirty (); }, nullptr, n ? num (n) : Str (), 0 }); }
		}
		if (!L.empty ()) v.push_back ({ TR ("Rapports"), 0, 0, false, nullptr, nullptr, "", 1 });
		for (int i = 0; i < (int) L.size (); i++) v.push_back ({ L[(size_t) i].when.substr (0, 16), "glyph-tb-notes", 0, i == cur, [i] { report_pick (i); }, [i] (int x, int y) { report_menu (i, x, y); }, num (L[(size_t) i].count (LV_ERROR)), 0 });
	}
	return v;
}
static void paint (long, long w, long h)
{
	s_hots.clear ();
	const unsigned bg = jet (TJ_SUNKEN);
	ui_fill (0, 0, w, h, bg);
	ui_fill (w - 1, 0, 1, h, jet (TJ_LINE));
	s_treeH = (int) h - 4 * B - 10;
	ui_clip (0, 0, w - 1, s_treeH);
	int y0 = 8 - s_scroll.pos, H = 0;
	if (g.space == SP_FILES)
	{
		s_hots.add (0, 0, (int) w - 14, s_treeH, nullptr);
		H = files ((int) w, y0);
	}
	else
	{
		int y = y0;
		for (const Plain &p : plain ())
		{
			if (p.head) { text (p.name, 14, y + 21, jet (TJ_TEXT2), 12, F_BOLD (), (int) w - 28); y += R + 4; continue; }
			line (-14, y, (int) w + 14, p.depth, p.gl, p.name, p.on, p.run && s_hots.hover (0, y, (int) w - 12, R));
			if (!p.right.empty ()) text (p.right, (int) w - 16 - text_w (p.right, 12), y + 19, jet (TJ_TEXT3), 12);
			auto m = p.menu;
			int my = y;
			s_hots.add (0, y, (int) w - 12, R, p.run, m ? std::function<void ()> ([m, my] { m (40, my + 20); }) : nullptr);
			y += R;
		}
		H = y - y0;
	}
	s_scroll.set (H + 16, s_treeH);
	s_scroll.paint ((int) w - 12, 0, 11, s_treeH);
	ui_clip (0, 0, 0, 0);
	ui_fill (0, s_treeH, w - 1, 1, jet (TJ_LINE));
	static const struct { const char *t, *gl; } S[] = { { "Site", "glyph-tb-globe" }, { "Fichiers", "glyph-tb-open" }, { "Bases de données", "glyph-tb-database" }, { "Rapports", "glyph-tb-report" } };
	for (int i = 0; i < 4; i++)
	{
		int y = s_treeH + 6 + i * B;
		bool on = g.space == i, hot = s_hots.hover (0, y, (int) w, B);
		if (on || hot) { unsigned c = on ? ui_mix (bg, jet (TJ_ACCENT), 44) : jet (TJ_HOVER); ui_rbox (6, y, w - 13, B - 2, 7, c, c); }
		glyph (S[i].gl, 16, y + 5, 20, on ? accent () : jet (TJ_TEXT2));
		text (TR (S[i].t), 46, y + 20, on ? accent () : jet (TJ_TEXT1), 13, on ? F_BOLD () : 0, (int) w - 60);
		s_hots.add (0, y, (int) w, B, [i] { go_space (i); });
	}
}
static long mouse (long v, long k, long x, long y, long info)
{
	int b = (int) (info >> 8) & 0xFF, clicks = (int) info & 0xFF;
	if (s_scroll.mouse (k, (int) x, (int) y, b)) { pane_dirty (); return 0; }
	int was = s_hots.my / R;
	s_hots.mouse (v, k, x, y, info);
	if (g.space != SP_FILES || y >= s_treeH) return 0;
	if (s_hots.my / R != was || k == 0) pane_dirty ();
	if (k != 1) return 0;
	int i = ((int) y - 8 + s_scroll.pos) / R;
	bool in = (int) y - 8 + s_scroll.pos >= 0 && i < (int) s_rows.size ();
	Str rel = in ? s_rows[(size_t) i].rel : Str ();
	s_sel = rel;
	pane_dirty ();
	if (b & 2) { int px = (int) x, py = (int) y; later ([rel, px, py] { file_menu (rel, px, py); }); return 0; }
	if (!in || !(b & 1)) return 0;
	const Row &r = s_rows[(size_t) i];
	if (r.e->dir && clicks < 2 && x < 26 + r.depth * 16) toggle (rel);
	else if (clicks == 2) later ([rel] { activate (rel); });
	return 0;
}
static long key (long, long hid, long, long mods)
{
	if (g.space != SP_FILES || (mods & (UI_MOD_CTRL | UI_MOD_ALT))) return -1;
	int at = -1, n = (int) s_rows.size ();
	for (int i = 0; i < n; i++) if (s_rows[(size_t) i].rel == s_sel) at = i;
	auto go = [&] (int i) { if (n) { pane_reveal (Str (s_rows[(size_t) std::max (0, std::min (i, n - 1))].rel)); } };
	switch (hid)
	{
	case KEY_UP: go (at - 1); return 0;
	case KEY_DOWN: go (at + 1); return 0;
	case KEY_HOME: go (0); return 0;
	case KEY_END: go (n - 1); return 0;
	case KEY_LEFT: if (at >= 0) { if (s_open.erase (s_sel)) pane_dirty (); else if (!dir_name (s_sel).empty ()) pane_reveal (dir_name (s_sel)); } return 0;
	case KEY_RIGHT: if (at >= 0 && s_rows[(size_t) at].e->dir) { s_open.insert (s_sel); pane_dirty (); } return 0;
	case KEY_ENTER: if (at >= 0) { Str r = s_sel; later ([r] { activate (r); }); } return 0;
	case KEY_DELETE: later ([] { delete_file (Str (s_sel)); }); return 0;
	case 0x3B: later ([] { rename_file (Str (s_sel)); }); return 0;		// F2
	}
	return -1;
}
static long wheel (long, long n) { s_scroll.pos -= (int) n * R * 2; s_scroll.clamp (); pane_dirty (); return 0; }
void pane_init () { g_pane = ui_view (0, 0, 10, 10, UVW_FOCUS); ui_view_on (g_pane, (long) paint, (long) mouse, (long) key, (long) wheel); }
