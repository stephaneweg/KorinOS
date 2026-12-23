//
// dataview.cpp -- les bases du site : une table et ses lignes a modifier, sa structure, des requetes et leur resultat
//
#include "ui.h"
#include <algorithm>
#include <set>
#include <string.h>
#include <unistd.h>

long g_dataView;							// l'en-tete et la grille
static long s_edit, s_filter, s_struct;
static Hots s_hots;
static Base s_base;
static Str s_rel, s_table, s_sort, s_where, s_queryFile, s_note;
static bool s_desc, s_on, s_bad, s_isView;
static int s_kind;							// 0 rien, 1 une table, 2 sa structure, 3 une requete
static std::vector<std::pair<Str, std::vector<TableInfo> > > s_bases;
static std::set<Str> s_closed;
static Grid s_grid;
static long long s_at;							// le rang de la premiere ligne chargee
static std::vector<int> s_wide;
static std::vector<Column> s_cols;
static int s_row = -1, s_col, s_er = -1, s_ec;				// la case choisie ; celle que l'on modifie
static Scroll s_v, s_h;
static int s_x, s_y, s_w, s_hh;
static Code s_sql;
static int s_sqlTop, s_sqlLeft;
enum { RH = 28, HEAD = 52, COLH = 30, PAGE = 200, GUT = 54 };
static int top () { return HEAD; }

int data_kind () { return s_kind; }
static Str queries () { return g.site.path (".webstudio/queries"); }
static void dirty () { ui_view_dirty (g_dataView); }

static void bases_read ()
{
	s_bases.clear ();
	for (const Entry &e : g.site.files)
	{
		if (e.dir || !is_database (e.rel)) continue;
		Base b;
		std::vector<TableInfo> t;
		if (b.open (g.site.path (e.rel))) t = b.tables ();
		s_bases.push_back ({ e.rel, t });
	}
}
void data_open ()
{
	if (!g.site.open ()) return;
	bases_read ();
	if (s_kind) { bool there = false; for (auto &b : s_bases) there = there || b.first == s_rel; if (!there) { s_base.close (); s_kind = 0; s_rel.clear (); s_grid = Grid (); } }
	if (!s_kind && !s_bases.empty ())
	{
		for (const TableInfo &t : s_bases[0].second) if (!t.view) { data_pick ({ 1, s_bases[0].first, t.name, t.rows, 1, false }); return; }
		data_pick ({ 0, s_bases[0].first, "", 0, 0, false });
	}
	pane_dirty ();
	dirty ();
}
std::vector<DataRow> data_rows ()
{
	std::vector<DataRow> v;
	for (auto &b : s_bases)
	{
		v.push_back ({ 0, b.first, base_name (b.first), 0, 0, b.first == s_rel && !s_kind });
		if (!s_closed.count (b.first)) for (const TableInfo &t : b.second) v.push_back ({ t.view ? 2 : 1, b.first, t.name, t.view ? -1 : t.rows, 1, (s_kind == 1 || s_kind == 2) && s_rel == b.first && s_table == t.name });
	}
	std::vector<Entry> q;
	walk (queries (), q, 200);
	bool head = false;
	for (const Entry &e : q) if (!e.dir && ext_of (e.rel) == "sql") { if (!head) v.push_back ({ 3, "", TR ("Requêtes"), 0, 0, false }); head = true; v.push_back ({ 4, "", e.rel.substr (0, e.rel.size () - 4), 0, 0, s_kind == 3 && s_queryFile == e.rel }); }
	return v;
}
static bool use (const Str &rel)
{
	if (s_base.is_open () && s_rel == rel) return true;
	s_base.close ();
	s_rel = rel;
	if (s_base.open (g.site.path (rel))) return true;
	tell ("Bases de données", fmt (TR ("« %s » ne s'ouvre pas : %s"), rel.c_str (), s_base.error.c_str ()));
	s_rel.clear ();
	return false;
}
static void widths ()
{
	s_wide.clear ();
	for (size_t c = 0; c < s_grid.cols.size (); c++)
	{
		int w = text_w (s_grid.cols[c], 13, F_BOLD ()) + 40;
		for (size_t r = 0; r < s_grid.rows.size () && r < 60; r++) if (c < s_grid.rows[r].size ()) w = std::max (w, text_w (s_grid.rows[r][c].v.substr (0, 60), 13) + 24);
		s_wide.push_back (std::max (70, std::min (w, 340)));
	}
}
static void load (long long at, bool fresh)
{
	Grid n;
	s_at = std::max (0ll, at);
	s_bad = !s_base.page (s_table, s_sort, s_desc, s_where, s_at, PAGE, n);
	if (s_bad) { s_note = s_base.error; if (fresh) s_grid = Grid (); return; }
	s_note.clear ();
	s_grid = n;
	if (fresh) { widths (); s_v.pos = s_h.pos = 0; s_row = n.total ? 0 : -1; s_col = 0; }
}
static void close_edit (bool keep);
static void reload () { close_edit (false); load (s_at, false); bases_read (); pane_dirty (); redraw_all (); }
static void fill_structure ()
{
	s_cols = s_base.columns (s_table);
	ui_list_clear (s_struct);
	for (const Column &c : s_cols) ui_list_add (s_struct, (long) (c.name + "\t" + c.type + "\t" + (c.key ? TR ("Clé") : c.must ? TR ("Obligatoire") : "") + "\t" + c.def).c_str (), 0);
}
static void kind (int k) { s_kind = k; layout_all (); ribbon_state (); pane_dirty (); if (k == 1) ui_w_focus (g_dataView); }
void data_pick (const DataRow &r)
{
	close_edit (true);
	if (r.kind == 4)
	{
		Str s;
		if (!s_base.is_open () && !s_bases.empty ()) use (s_bases[0].first);
		read_all (join (queries (), r.name + ".sql"), s);
		s_sql.lang = L_SQL; s_sql.set (s); s_queryFile = r.name + ".sql"; s_sqlTop = s_sqlLeft = 0;
		s_grid = Grid (); s_note.clear (); s_bad = false;
		kind (3);
		ui_w_focus (g_sql.view);
		return;
	}
	if (!use (r.base)) return;
	if (r.kind == 0) { if (!s_closed.erase (r.base) && s_kind) s_closed.insert (r.base); if (!s_kind) kind (0); pane_dirty (); return; }
	s_isView = r.kind == 2;
	s_table = r.name; s_sort.clear (); s_desc = false; s_where.clear ();
	ui_w_set_text (s_filter, (long) "");
	fill_structure ();
	load (0, true);
	kind (s_kind == 2 ? 2 : 1);
}
bool data_make (const Str &path)
{
	make_dirs (dir_name (path));
	Base b;
	return b.open (path, true) && b.exec ("CREATE TABLE \"notes\" (\"id\" INTEGER PRIMARY KEY, \"title\" TEXT NOT NULL, \"text\" TEXT)") ;
}
void data_closed () { close_edit (false); s_base.close (); s_kind = 0; s_rel.clear (); s_table.clear (); s_bases.clear (); s_closed.clear (); s_grid = Grid (); s_queryFile.clear (); s_sql.set (""); }

// ---- la grille ---------------------------------------------------------------------------------------------------------------------------------------------
static const Cell *cell (long long r, int c)
{
	long long i = s_kind == 3 ? r : r - s_at;
	if (i < 0 || i >= (long long) s_grid.rows.size () || c < 0 || c >= (int) s_grid.rows[(size_t) i].size ()) return 0;
	return &s_grid.rows[(size_t) i][(size_t) c];
}
static long long count () { return s_kind == 3 ? (long long) s_grid.rows.size () : s_grid.total; }
static int col_x (int c) { int x = GUT - s_h.pos; for (int i = 0; i < c && i < (int) s_wide.size (); i++) x += s_wide[(size_t) i]; return x; }
static int grid_y () { return top () + COLH; }
static void show_cell ()
{
	int page = std::max (1, (s_hh - grid_y ()) / RH - 1);
	if (s_row < s_v.pos) s_v.pos = std::max (0, s_row); else if (s_row >= s_v.pos + page) s_v.pos = s_row - page + 1;
	int x = col_x (s_col), w = s_col < (int) s_wide.size () ? s_wide[(size_t) s_col] : 0;
	if (x < GUT) s_h.pos -= GUT - x; else if (x + w > s_w - 14) s_h.pos += std::min (x + w - s_w + 14, x - GUT);
	dirty ();
}
static void close_edit (bool keep)
{
	if (s_er < 0) return;
	int r = s_er;
	s_er = -1;
	ui_w_show (s_edit, 0);
	const Cell *c = cell (r, s_ec);
	Str v = (const char *) ui_w_get_text (s_edit);
	size_t i = (size_t) (r - s_at);
	if (keep && c && (c->null ? !v.empty () : v != c->v) && i < s_grid.ids.size ())
	{
		Cell n;
		n.v = v;
		if (s_base.set (s_table, s_grid.ids[i], s_grid.cols[(size_t) s_ec], n)) { load (s_at, false); status (TR ("La case est enregistrée.")); srv_reload (); }
		else tell ("Bases de données", Str (TR ("La base a refusé cette valeur :")) + "\n\n" + s_base.error);
	}
	dirty ();
}
static void open_edit (const char *with = 0)
{
	const Cell *c = cell (s_row, s_col);
	if (s_kind != 1 || !c) return;
	if (s_grid.ids.empty () || c->blob) { status (TR (c->blob ? "Une donnée binaire ne se modifie pas ici." : "Les lignes d'une vue ne se modifient pas.")); return; }
	show_cell ();
	s_er = s_row; s_ec = s_col;
	ui_w_set_text (s_edit, (long) (with ? Str (with) : c->v).c_str ());
	int x = std::max ((int) GUT, col_x (s_col));
	put_on (s_edit, g_dataView, x, grid_y () + (s_row - s_v.pos) * RH, std::max (140, std::min (s_wide[(size_t) s_col], s_w - x - 14)), RH);
	ui_w_show (s_edit, 1);
	ui_w_focus (s_edit);
	if (with) ui_textbox_select (s_edit, 1000, 1000); else ui_textbox_select (s_edit, 0, 1 << 20);
	redraw_all ();
}
static void paint_grid (int w, int h, int T)
{
	const int gy = T + COLH, rows = (h - gy) / RH + 1;
	long long n = count ();
	int all = GUT;
	for (int x : s_wide) all += x;
	s_v.set ((int) n + 1, std::max (1, (h - gy) / RH));
	s_h.set (all + 20, w);
	if (s_kind == 1 && !s_bad && n && (s_v.pos < s_at || s_v.pos + rows > s_at + (long long) s_grid.rows.size ()) && !(s_at + (long long) s_grid.rows.size () >= n && s_v.pos >= s_at)) load (std::max (0, s_v.pos - PAGE / 4), false);
	ui_clip (0, T, w, h - T);
	for (int i = 0; i < rows && s_v.pos + i < n; i++)
	{
		long long r = s_v.pos + i;
		int y = gy + i * RH;
		if (r & 1) ui_fill (0, y, w, RH, ui_mix (jet (TJ_SURFACE), jet (TJ_SUNKEN), 128));
		if (r == s_row && s_kind == 1) ui_fill (0, y, w, RH, ui_mix (jet (TJ_SURFACE), jet (TJ_ACCENT), 30));
		for (int c = 0; c < (int) s_wide.size (); c++)
		{
			int x = col_x (c), cw = s_wide[(size_t) c];
			if (x + cw < GUT || x > w) continue;
			const Cell *e = cell (r, c);
			ui_clip (std::max (x, (int) GUT), gy, std::max (1, std::min (cw, w - x)), h - gy);
			if (r == s_row && c == s_col) { ui_frame (x, y, cw, RH, jet (TJ_ACCENT)); ui_frame (x + 1, y + 1, cw - 2, RH - 2, jet (TJ_ACCENT)); }
			ui_fill (x + cw - 1, y, 1, RH, jet (TJ_LINE));
			if (!e) continue;
			Str v = e->null ? Str ("NULL") : e->blob ? fmt (TR ("(binaire, %s)"), size_text ((long long) e->v.size ()).c_str ()) : replaced (replaced (e->v.substr (0, 300), "\n", " "), "\t", " ");
			int tw = e->number ? text_w (v, 13) : 0;
			text (v, e->number && tw < cw - 20 ? x + cw - 10 - tw : x + 10, y + 19, jet (e->null || e->blob ? TJ_TEXT3 : TJ_TEXT1), 13, 0, cw - 18);
		}
		ui_clip (0, T, w, h - T);
		ui_fill (0, y, GUT - 1, RH, jet (TJ_SURFACE));
		Str k = num (r + 1);
		text (k, GUT - 12 - text_w (k, 12), y + 19, jet (TJ_TEXT3), 12);
	}
	ui_fill (0, T, w, COLH, jet (TJ_FACE));
	ui_fill (0, T + COLH - 1, w, 1, jet (TJ_LINE_STRONG));
	for (int c = 0; c < (int) s_wide.size (); c++)
	{
		int x = col_x (c), cw = s_wide[(size_t) c];
		if (x + cw < GUT || x > w) continue;
		ui_clip (std::max (x, (int) GUT), T, std::max (1, std::min (cw, w - x)), COLH);
		text (s_grid.cols[(size_t) c], x + 10, T + 20, jet (TJ_TEXT1), 13, F_BOLD (), cw - 32);
		if (s_kind == 1 && s_sort == s_grid.cols[(size_t) c]) { int ax = (x + cw - 15) * 16, ay = (T + 15) * 16, d = s_desc ? 1 : -1; ui_vp_line (ax - 60, ay - 28 * d, ax, ay + 32 * d, 24, accent ()); ui_vp_line (ax, ay + 32 * d, ax + 60, ay - 28 * d, 24, accent ()); }
		ui_fill (x + cw - 1, T + 5, 1, COLH - 10, jet (TJ_LINE));
	}
	ui_clip (0, 0, 0, 0);
	s_v.paint (w - 13, gy, 12, h - gy - 2);
	s_h.paint (GUT, h - 11, w - GUT - 16, 10, true);
}
static void paint (long, long w, long h)
{
	s_hots.clear ();
	ui_fill (0, 0, w, h, jet (TJ_SURFACE));
	if (s_bases.empty () && s_kind != 3)
	{
		text (TR ("Pas encore de base de données"), 28, 48, jet (TJ_TEXT1), 22, F_BOLD ());
		int y = 62 + wrapped (TR ("Une base SQLite est un fichier du site (.db, .sqlite). Elle se crée ici, ses tables se remplissent dans une grille ou par du SQL."), 28, 62, std::min ((int) w - 56, 640), jet (TJ_TEXT2), 13) + 16;
		s_hots.button (28, y, TR ("Créer une base..."), [] { command (M_NEWDB); }, 1);
		return;
	}
	Str t = s_kind == 3 ? (s_queryFile.empty () ? Str (TR ("Requête")) : s_queryFile.substr (0, s_queryFile.size () - 4)) : s_kind ? s_table : base_name (s_rel);
	if (s_kind == 3)
	{
		int T = 0;
		ui_fill (0, 0, w, 1, jet (TJ_LINE));
		if (s_grid.cols.empty ()) { wrapped (s_note.empty () ? Str (TR ("F5 exécute la requête, ou seulement le texte sélectionné.")) : s_note, 20, 18, (int) w - 40, s_bad ? tone (TJ_DANGER) : jet (TJ_TEXT2), 13); return; }
		paint_grid ((int) w, (int) h - 26, T);
		ui_fill (0, h - 26, w, 26, jet (TJ_FACE));
		text (s_note, 14, (int) h - 9, jet (TJ_TEXT2), 12, 0, (int) w - 28);
		return;
	}
	int tw = text (t, 20, 33, jet (TJ_TEXT1), 18, F_BOLD (), (int) w / 2);
	if (!s_kind) { text (TR ("Choisissez une table à gauche, ou créez-en une."), 20, 70, jet (TJ_TEXT2), 13); s_hots.button (20, 88, TR ("Nouvelle table..."), [] { command (M_NEWTABLE); }, 1); return; }
	if (s_bad) { wrapped (s_note, 20, 70, (int) w - 40, tone (TJ_DANGER), 13); return; }
	if (s_kind == 1) { text (fmt (TR (s_where.empty () ? "%s lignes" : "%s lignes contiennent ce texte"), num (s_grid.total).c_str ()), 20 + tw + 14, 33, jet (TJ_TEXT2), 13, 0, (int) w - tw - 290); paint_grid ((int) w, (int) h, top ()); }
	else text (base_name (s_rel), 20 + tw + 14, 33, jet (TJ_TEXT2), 13);
}
static void cell_menu (int x, int y)
{
	const Cell *c = cell (s_row, s_col);
	if (!c) return;
	bool ro = s_kind != 1 || s_grid.ids.empty ();
	int r = popup (g_dataView, x, y, { ro ? "!Modifier" : "Modifier", "Copier", ro ? "!Vider (NULL)" : "Vider (NULL)", "-", ro ? "!Supprimer la ligne..." : "Supprimer la ligne..." });
	if (r == 0) open_edit ();
	else if (r == 1) ui_clip_set ((long) c->v.data (), (long) c->v.size ());
	else if (r == 2) { Cell n; n.null = true; if (s_base.set (s_table, s_grid.ids[(size_t) (s_row - s_at)], s_grid.cols[(size_t) s_col], n)) reload (); else tell ("Bases de données", s_base.error); }
	else if (r == 4) data_command (M_DROPROW);
}
static long mouse (long v, long k, long x, long y, long i)
{
	int b = (int) (i >> 8) & 0xFF;
	static int grab = -1, gx, gw;
	const int T = s_kind == 3 ? 0 : top (), gy = T + COLH;
	if (!s_grid.cols.empty () && (s_kind == 1 || s_kind == 3))
	{
		if (s_v.mouse (k, (int) x, (int) y, b)) { close_edit (true); dirty (); return 0; }
		if (s_h.mouse (k, (int) x, (int) y, b, true)) { close_edit (true); dirty (); return 0; }
		if (grab >= 0) { if (k == 0 && (b & 1)) { s_wide[(size_t) grab] = std::max (40, gw + (int) x - gx); dirty (); } if (k == 2) grab = -1; return 0; }
		if (y >= T && y < gy && x >= GUT)
		{
			int c = 0;
			while (c < (int) s_wide.size () && x >= col_x (c + 1) + 4) c++;
			if (c >= (int) s_wide.size ()) return 0;
			bool edge = x >= col_x (c + 1) - 4;
			ui_w_cursor (v, edge ? UC_HRESIZE : UC_ARROW);
			if (k == 1 && edge) { grab = c; gx = (int) x; gw = s_wide[(size_t) c]; }
			else if (k == 1 && s_kind == 1) { close_edit (true); if (s_sort == s_grid.cols[(size_t) c]) { if (s_desc) s_sort.clear (); s_desc = !s_desc; } else { s_sort = s_grid.cols[(size_t) c]; s_desc = false; } if (s_sort.empty ()) s_desc = false; load (0, false); s_v.pos = 0; dirty (); }
			return 0;
		}
		ui_w_cursor (v, UC_ARROW);
		if (k == 1 && y >= gy)
		{
			long long r = s_v.pos + (y - gy) / RH;
			int c = 0;
			while (c < (int) s_wide.size () && x >= col_x (c + 1)) c++;
			close_edit (true);
			if (r < count () && c < (int) s_wide.size ())
			{
				s_row = (int) r;
				if (x >= GUT) s_col = c;
				if (b & 2) { int px = (int) x, py = (int) y; later ([px, py] { cell_menu (px, py); }); }
				else if ((i & 0xFF) == 2) later ([] { open_edit (); });
			}
			dirty ();
			return 0;
		}
	}
	s_hots.mouse (v, k, x, y, i);
	return 0;
}
static long key (long, long hid, long ch, long mods)
{
	if (s_kind != 1 && s_kind != 3) return -1;
	bool ctrl = (mods & UI_MOD_CTRL) != 0;
	int n = (int) count (), C = (int) s_wide.size (), page = std::max (1, (s_hh - grid_y ()) / RH - 1);
	if (!n) return -1;
	switch (hid)
	{
	case KEY_UP: s_row = std::max (0, s_row - 1); break;
	case KEY_DOWN: s_row = std::min (n - 1, s_row + 1); break;
	case KEY_LEFT: s_col = std::max (0, s_col - 1); break;
	case KEY_RIGHT: s_col = std::min (C - 1, s_col + 1); break;
	case KEY_PGUP: s_row = std::max (0, s_row - page); break;
	case KEY_PGDN: s_row = std::min (n - 1, s_row + page); break;
	case KEY_HOME: if (ctrl) s_row = 0; s_col = 0; break;
	case KEY_END: if (ctrl) s_row = n - 1; s_col = std::max (0, C - 1); break;
	case KEY_ENTER: case 0x3B: later ([] { open_edit (); }); return 0;
	case KEY_DELETE: later ([] { data_command (M_DROPROW); }); return 0;
	default:
		if (ctrl && (ch == 'c' || ch == 'C' || ch == 3)) { if (const Cell *c = cell (s_row, s_col)) ui_clip_set ((long) c->v.data (), (long) c->v.size ()); return 0; }
		if (ch >= 32 && ch < 0x100 && !ctrl && s_kind == 1)
		{
			static char u[4];
			if (ch < 0x80) { u[0] = (char) ch; u[1] = 0; } else { u[0] = (char) (0xC0 | ch >> 6); u[1] = (char) (0x80 | (ch & 63)); u[2] = 0; }
			later ([] { open_edit (u); });
			return 0;
		}
		return -1;
	}
	show_cell ();
	return 0;
}
static long wheel (long, long n) { close_edit (true); s_v.pos -= (int) n * 3; s_v.clamp (); dirty (); return 0; }
void data_init ()
{
	g_dataView = ui_view (0, 0, 10, 10, UVW_FOCUS);
	ui_view_on (g_dataView, (long) paint, (long) mouse, (long) key, (long) wheel);
	s_edit = ui_textbox (0, 0, 10, RH, 0);
	s_filter = ui_textbox (0, 0, 10, 28, 0);
	ui_textbox_hint (s_filter, (long) TR ("Filtrer"));
	ui_w_set_parent (s_edit, g_dataView);
	ui_w_set_parent (s_filter, g_dataView);
	ui_w_show (s_edit, 0);
	s_struct = ui_list (0, 0, 10, 10, UL_HEADER | UL_NOSORT);
	ui_list_column (s_struct, (long) TR ("Colonne"), 220, 0); ui_list_column (s_struct, (long) TR ("Type"), 160, 0); ui_list_column (s_struct, (long) TR ("Contrainte"), 140, 0); ui_list_column (s_struct, (long) TR ("Par défaut"), 220, 0);
	g_sql.init ();
	s_sql.lang = L_SQL;
	s_sql.set ("");
}
void data_place (int x, int y, int w, int h)
{
	close_edit (true);
	s_x = x; s_y = y; s_w = w;
	int q = s_kind == 3 ? std::max (110, h * 2 / 5) : 0;
	s_hh = h - q;
	view_place (g_sql.view, x, y, w, std::max (q, 1));
	g_sql.W = w; g_sql.H = q;
	view_place (g_dataView, x, y + q, w, h - q);
	put_on (s_filter, g_dataView, w - 240, 12, 220, 28);
	ui_w_move (s_struct, x + 1, y + top (), w - 2, std::max (20, h - top ()));
}
void data_show (bool on)
{
	s_on = on;
	if (!on) close_edit (true);
	ui_w_show (g_dataView, on);
	ui_w_show (s_filter, on && s_kind == 1);
	ui_w_show (s_struct, on && s_kind == 2);
	ui_w_show (g_sql.view, on && s_kind == 3);
	if (on && s_kind == 3) g_sql.attach (&s_sql, 0, &s_sqlTop, &s_sqlLeft); else g_sql.attach (0, 0, 0, 0);
}
void data_tick () { if (s_er >= 0 && ui_w_get_focus () != s_edit) close_edit (true); }
bool data_event (long w, long code)
{
	if (w == s_filter)
	{
		if (code == UN_CHANGE || code == UN_ACTIVATE) { s_where = trim ((const char *) ui_w_get_text (s_filter)); load (0, true); dirty (); }
		return true;
	}
	if (w == s_edit)
	{
		if (code == UN_ACTIVATE) { close_edit (true); ui_w_focus (g_dataView); if (s_row + 1 < count ()) s_row++; show_cell (); }
		return true;
	}
	return w == s_struct;
}

// ---- les commandes -------------------------------------------------------------------------------------------------------------------------------------------
static void run_query ()
{
	if (!s_base.is_open () && (s_bases.empty () || !use (s_bases[0].first))) { status (TR ("Il n'y a pas de base de données dans ce site.")); return; }
	Str q = s_sql.selected () ? s_sql.selection () : s_sql.plain ();
	if (trim (q).empty ()) return;
	long long changed = 0;
	Grid n;
	s_bad = !s_base.query (q, n, &changed);
	s_grid = n;
	s_row = -1; s_col = 0; s_v.pos = s_h.pos = 0;
	widths ();
	s_note = s_bad ? s_base.error : n.cols.empty () ? fmt (TR ("C'est fait : %s ligne(s) changée(s)."), num (changed).c_str ()) : fmt (TR ("%d ligne(s)"), (int) n.rows.size ()) + (n.total > (long long) n.rows.size () ? "  " + fmt (TR ("(les %d premières)"), (int) n.rows.size ()) : Str ()) + "    " + s_rel;
	if (!s_bad && changed) srv_reload ();
	bases_read ();
	pane_dirty ();
	redraw_all ();
}
static void new_row ()
{
	std::vector<Field> f;
	std::vector<size_t> at;
	size_t most = (size_t) std::max (3, std::min (14, ((int) ui.h - 170) / 40));
	for (size_t i = 0; i < s_cols.size () && f.size () < most; i++)
	{
		const Column &c = s_cols[i];
		Field x;
		x.label = c.name;
		bool autoid = c.key && same (c.type, "integer");
		x.hint = autoid ? Str (TR ("automatique")) : !c.def.empty () ? c.def : c.type;
		f.push_back (x);
		at.push_back (i);
	}
	for (;;)
	{
		if (!form ("Nouvelle ligne", f, "Ajouter")) return;
		std::vector<std::pair<Str, Cell> > v;
		for (size_t i = 0; i < f.size (); i++)
		{
			const Column &c = s_cols[at[i]];
			if (f[i].value.empty () && !(c.must && c.def.empty () && !c.key)) continue;
			Cell k;
			k.v = f[i].value;
			v.push_back ({ c.name, k });
		}
		if (s_base.add (s_table, v)) break;
		tell ("Nouvelle ligne", Str (TR ("La base a refusé cette ligne :")) + "\n\n" + s_base.error);
	}
	load (0, false);
	s_v.pos = std::max (0, (int) s_grid.total - 1);
	s_row = (int) s_grid.total - 1;
	bases_read ();
	pane_dirty ();
	show_cell ();
	srv_reload ();
	status (TR ("La ligne est ajoutée."));
}
static void drop_table (const Str &base, const Str &t, bool view)
{
	if (!sure (view ? "Supprimer la vue" : "Supprimer la table", fmt (TR ("Supprimer « %s » et tout son contenu ? Cela ne s'annule pas."), t.c_str ())) || !use (base)) return;
	if (!s_base.exec ((view ? "DROP VIEW " : "DROP TABLE ") + ident (t))) { tell ("Bases de données", s_base.error); return; }
	if (s_table == t) { s_kind = 0; s_grid = Grid (); }
	bases_read ();
	kind (s_kind);
}
static void new_table ()
{
	if (s_bases.empty ()) { command (M_NEWDB); return; }
	if (s_rel.empty () && !use (s_bases[0].first)) return;
	std::vector<Field> f (4);
	f[0].label = "Nom";
	f[1].label = "Colonnes"; f[1].hint = "titre TEXT, prix REAL, vu INTEGER";
	f[2].kind = 2; f[2].label = "Avec un numéro automatique (id)"; f[2].on = true;
	f[3].kind = 4; f[3].label = "Types : TEXT (du texte), INTEGER (un entier), REAL (un nombre à virgule), BLOB (des données binaires).";
	for (;;)
	{
		if (!form ("Nouvelle table", f, "Créer")) return;
		Str n = trim (f[0].value), c;
		if (n.empty ()) continue;
		if (f[2].on) c = "\"id\" INTEGER PRIMARY KEY";
		for (const Str &x : split (f[1].value, ','))
		{
			Str p = trim (x);
			if (p.empty ()) continue;
			size_t k = p.find (' ');
			c += (c.empty () ? "" : ", ") + ident (p.substr (0, k)) + (k == Str::npos ? Str (" TEXT") : p.substr (k));
		}
		if (s_base.exec ("CREATE TABLE " + ident (n) + " (" + c + ")")) { bases_read (); s_kind = 1; data_pick ({ 1, s_rel, n, 0, 1, false }); return; }
		tell ("Nouvelle table", s_base.error);
	}
}
void data_menu (const DataRow &r, int x, int y)
{
	if (r.kind == 0)
	{
		int k = popup (g_pane, x, y, { "Nouvelle table...", "Nouvelle requête", "Importer un CSV...", "-", "Ouvrir dans Base" });
		if (k >= 0 && !use (r.base)) return;
		if (k == 0) new_table (); else if (k == 1) data_command (M_NEWQUERY); else if (k == 2) data_command (M_CSVIN); else if (k == 4) data_command (M_INBASE);
	}
	else if (r.kind == 1 || r.kind == 2)
	{
		int k = popup (g_pane, x, y, { "Données", "Structure", "-", r.kind == 2 ? "!Renommer..." : "Renommer...", "Supprimer..." });
		if (k == 0 || k == 1) { data_pick (r); kind (k + 1); }
		else if (k == 3)
		{
			Str n = r.name;
			if (!use (r.base) || !ask ("Renommer la table", "Nouveau nom :", n) || trim (n).empty () || n == r.name) return;
			if (!s_base.exec ("ALTER TABLE " + ident (r.name) + " RENAME TO " + ident (trim (n)))) { tell ("Bases de données", s_base.error); return; }
			bases_read ();
			data_pick ({ 1, r.base, trim (n), 0, 1, false });
		}
		else if (k == 4) drop_table (r.base, r.name, r.kind == 2);
	}
	else if (r.kind == 4)
	{
		int k = popup (g_pane, x, y, { "Ouvrir", "Supprimer..." });
		if (k == 0) data_pick (r);
		else if (k == 1 && sure ("Supprimer", fmt (TR ("Supprimer « %s » ?"), r.name.c_str ()))) { unlink (join (queries (), r.name + ".sql").c_str ()); if (s_queryFile == r.name + ".sql") s_queryFile.clear (); pane_dirty (); }
	}
}
static void csv_out ()
{
	Str o, sql;
	if (s_kind == 3) sql = s_sql.selected () ? s_sql.selection () : s_sql.plain ();
	else sql = "SELECT * FROM " + ident (s_table) + (s_sort.empty () ? Str () : " ORDER BY " + ident (s_sort) + (s_desc ? " DESC" : ""));
	if (!s_base.export_csv (sql, o)) { tell ("Exporter en CSV", s_base.error); return; }
	char p[1024] = "";
	if (ui_file_save ((long) "HOME:/", (long) ((s_kind == 3 ? Str ("result") : s_table) + ".csv").c_str (), (long) p, sizeof p) != 1) return;
	if (write_all (p, o)) status (Str (TR ("Exporté :")) + " " + p); else tell ("Exporter en CSV", TR ("Le fichier n'a pas pu être écrit."));
}
static void csv_in ()
{
	if (s_bases.empty ()) { status (TR ("Il n'y a pas de base de données dans ce site.")); return; }
	if (s_rel.empty () && !use (s_bases[0].first)) return;
	char p[1024] = "";
	ui_file_filter ((long) "*.csv;*.tsv;*.txt");
	long r = ui_file_open ((long) "HOME:/", (long) p, sizeof p);
	ui_file_filter (0);
	redraw_all ();
	Str s;
	if (r != 1) return;
	if (!read_all (p, s)) { status (TR ("Ce fichier ne se lit pas.")); return; }
	Str t = base_name (p);
	t = t.substr (0, t.rfind ('.'));
	if (!ask ("Importer un CSV", "Dans la table (créée si elle n'existe pas) :", t) || trim (t).empty ()) return;
	long long n = 0;
	if (!s_base.import_csv (s, trim (t), &n)) { tell ("Importer un CSV", s_base.error); return; }
	bases_read ();
	s_kind = 1;
	data_pick ({ 1, s_rel, trim (t), 0, 1, false });
	srv_reload ();
	status (fmt (TR ("Lignes importées : %s"), num (n).c_str ()));
}
void data_command (int id)
{
	close_edit (true);
	switch (id)
	{
	case M_DATA: kind (1); break;
	case M_STRUCT: kind (2); break;
	case M_NEWDB: command (M_NEWDB); break;
	case M_NEWTABLE: new_table (); break;
	case M_ADDROW: if (s_kind == 1 && !s_isView) new_row (); break;
	case M_DROPROW:
	{
		size_t i = (size_t) (s_row - s_at);
		if (s_kind != 1 || s_row < 0 || i >= s_grid.ids.size ()) break;
		if (!sure ("Supprimer la ligne", fmt (TR ("Supprimer la ligne %d de « %s » ? Cela ne s'annule pas."), s_row + 1, s_table.c_str ()))) break;
		if (!s_base.drop_rows (s_table, { s_grid.ids[i] })) { tell ("Bases de données", s_base.error); break; }
		reload ();
		s_row = std::min (s_row, (int) s_grid.total - 1);
		srv_reload ();
		break;
	}
	case M_SORT: if (s_kind == 1 && s_col < (int) s_grid.cols.size ()) { const Str &c = s_grid.cols[(size_t) s_col]; if (s_sort == c) s_desc = !s_desc; else { s_sort = c; s_desc = false; } load (0, false); s_v.pos = 0; } break;
	case M_FILTER: if (s_kind == 1) ui_w_focus (s_filter); break;
	case M_ADDCOL:
	{
		std::vector<Field> f (3);
		f[0].label = "Nom"; f[1].label = "Type"; f[1].kind = 3; f[1].items = "TEXT|INTEGER|REAL|BLOB"; f[1].value = "0"; f[2].label = "Par défaut"; f[2].hint = "Vide : NULL";
		if (s_isView || !form ("Nouvelle colonne", f, "Ajouter") || trim (f[0].value).empty ()) break;
		static const char *const T[] = { "TEXT", "INTEGER", "REAL", "BLOB" };
		int t = atoi (f[1].value.c_str ());
		Str d = trim (f[2].value);
		bool number = !d.empty () && d.find_first_not_of ("0123456789.-") == Str::npos;
		if (!s_base.exec ("ALTER TABLE " + ident (s_table) + " ADD COLUMN " + ident (trim (f[0].value)) + " " + T[t & 3] + (d.empty () ? Str () : " DEFAULT " + (number ? d : "'" + replaced (d, "'", "''") + "'")))) { tell ("Nouvelle colonne", s_base.error); break; }
		fill_structure ();
		load (0, true);
		break;
	}
	case M_NEWQUERY:
		if (s_rel.empty () && !s_bases.empty ()) use (s_bases[0].first);
		s_sql.lang = L_SQL;
		s_sql.set (s_table.empty () ? Str ("SELECT ") : "SELECT * FROM " + ident (s_table) + "\nLIMIT 100;\n");
		s_queryFile.clear (); s_grid = Grid (); s_note.clear (); s_bad = false; s_sqlTop = s_sqlLeft = 0;
		kind (3);
		ui_w_focus (g_sql.view);
		break;
	case M_RUNQUERY: if (s_kind == 3) run_query (); break;
	case M_SAVEQUERY:
	{
		if (s_kind != 3) break;
		Str n = s_queryFile.empty () ? Str () : s_queryFile.substr (0, s_queryFile.size () - 4);
		if (s_queryFile.empty () && (!ask ("Enregistrer la requête", "Son nom :", n) || trim (n).empty ())) break;
		n = replaced (replaced (trim (n), "/", "-"), ":", "-");
		if (!write_all (join (queries (), n + ".sql"), s_sql.text ())) { status (TR ("La requête n'a pas pu être enregistrée.")); break; }
		s_sql.saved ();
		s_queryFile = n + ".sql";
		pane_dirty ();
		status (Str (TR ("Enregistré :")) + " " + n);
		break;
	}
	case M_TOPAGE: if (s_grid.cols.empty ()) { status (TR ("Exécutez d'abord la requête.")); break; } { Str h = html_table (s_grid); ui_clip_set ((long) h.data (), (long) h.size ()); status (TR ("Le tableau HTML est copié : collez-le dans une page.")); } break;
	case M_CSVIN: csv_in (); break;
	case M_CSVOUT: if (s_kind) csv_out (); break;
	case M_INBASE: if (!s_rel.empty () && launch ({ BASEAPP, real_path (g.site.path (s_rel)) }) <= 0) status (TR ("L'app Base n'est pas installée.")); break;
	}
	redraw_all ();
}
