//
// main.cpp -- Diagram, the diagrams of the office suite (docs/DESIGN-DIAGRAMMES.md, mock-up b): the ribbon, the shapes'
// library on the left, the board in the middle (the engine's page: src/lib/diagram), the properties on the right, the
// pages' tabs at the foot. A document is a .diagram.svg in HOME:/documents/diagram, written by itself a second after a
// change (answer 3). Under 900 px wide (the Pi): the side panels hide, ☰ shows the library.
//
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <string>
#include <vector>
#include "canvas.h"

using namespace dga;

static const char *APP = "diagram";
enum { RIB1 = 40, LIB_W = 248, PROP_W = 288, PAGES_H = 34, CAP_W = 112 };
static int RIB2 = 44;

// ---- the document ------------------------------------------------------------------------------------------------------
static dg::Doc g_doc;
static dg::Editor g_ed;
static std::string g_path;				// its file ("": not yet written)
static bool g_dirty; static unsigned g_changedAt, g_savedAt;
static size_t g_undoN;

static unsigned ticks () { struct timespec t; clock_gettime (CLOCK_MONOTONIC, &t); return (unsigned) t.tv_sec * 100u + (unsigned) (t.tv_nsec / 10000000); }
static std::string home_dir () { const char *h = getenv ("HOME"); return std::string (h && *h ? h : "/home"); }
static std::string docs_dir () { return home_dir () + "/documents/diagram"; }
static void make_dirs (const std::string &p) { for (size_t i = 1; i <= p.size (); i++) if (i == p.size () || p[i] == '/') mkdir (p.substr (0, i).c_str (), 0755); }
static bool file_exists (const std::string &p) { struct stat st; return stat (p.c_str (), &st) == 0; }
static bool write_all (const std::string &path, const std::string &data)
{
	std::string tmp = path + ".tmp";
	int f = open (tmp.c_str (), O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (f < 0) return false;
	size_t done = 0;
	while (done < data.size ()) { long k = write (f, data.data () + done, data.size () - done); if (k <= 0) { close (f); unlink (tmp.c_str ()); return false; } done += (size_t) k; }
	close (f);
	if (rename (tmp.c_str (), path.c_str ()) != 0) { unlink (tmp.c_str ()); return false; }
	return true;
}
static std::string base_name (const std::string &p)
{
	size_t s = p.find_last_of ('/');
	std::string b = s == std::string::npos ? p : p.substr (s + 1);
	if (b.size () > 12 && b.compare (b.size () - 12, 12, ".diagram.svg") == 0) b.resize (b.size () - 12);
	else if (b.size () > 4 && b.compare (b.size () - 4, 4, ".svg") == 0) b.resize (b.size () - 4);
	return b;
}
static bool g_embed;					// (--embed: a Folio page's diagram; its file is not the last one opened)
static std::string doc_name () { return g_embed ? std::string (TR ("Diagramme de Folio")) : g_path.empty () ? std::string (TR ("Sans titre")) : base_name (g_path); }

// ---- widgets -----------------------------------------------------------------------------------------------------------
static long g_view, g_lib, g_pagesBar, g_tools[4], g_tabs, g_title, g_saved, g_bLib, g_bUndo, g_bRedo;
static int g_tab;
static bool g_libShown = true, g_propShown = true, g_narrow;
static int g_vx, g_vy, g_vw, g_vh;			// the board's view in the window
static float g_zoom = 1, g_ox = -40, g_oy = -40;	// the page's point at the view's top left
static bool g_showGrid = true;
static bool g_caretOn = true; static unsigned g_blinkAt;
static int g_libSel = -1;				// (the library's shape chosen: the tool T_SHAPE draws it)
static void layout_window (int w, int h);
static void refresh_props ();
static void refresh_title ();

static dg::Page &page () { return g_ed.pg (); }
static void changed ()
{
	g_dirty = true; g_changedAt = ticks ();
	refresh_title ();
}
// After an event: the changes the editor made (its undo grew, a text being typed) mark the document.
// The page grown to hold its shapes (as Visio does: a diagram never runs off its page); by sheets' halves.
static void page_fit ()
{
	dg::Page &pg = page ();
	float r = 0, b = 0;
	for (const dg::Shape &s : pg.shapes) { r = fmaxf (r, s.r.r ()); b = fmaxf (b, s.r.b ()); }
	for (const dg::Link &l : pg.links) for (const dg::Pt &q : l.path) { r = fmaxf (r, q.x); b = fmaxf (b, q.y); }
	while (r + 20 > pg.w) pg.w += 1123 / 2.0f;
	while (b + 20 > pg.h) pg.h += 794 / 2.0f;
}
static void after_edit ()
{
	if (g_ed.mode == dg::EM_NONE) page_fit ();
	size_t n = g_ed.undo.size () + g_ed.redo.size () * 1000;
	if (n != g_undoN || !g_ed.editId.empty ()) { g_undoN = n; changed (); }
	ui_view_dirty (g_view);
	ui_view_dirty (g_pagesBar);
	static int tool = -1;
	if (g_ed.tool != tool) { tool = g_ed.tool; if (tool != dg::T_SHAPE) g_libSel = -1; ui_view_dirty (g_lib); }
	refresh_props ();
}

// ---- writing and reading -----------------------------------------------------------------------------------------------
static void save ()
{
	if (!g_dirty) return;
	if (g_path.empty ())							// (a new document: its name, the first free one)
	{
		make_dirs (docs_dir ());
		for (int i = 1; i < 1000; i++)
		{
			char t[64]; snprintf (t, sizeof t, i == 1 ? "%s" : "%s %d", TR ("Diagramme"), i);
			std::string p = docs_dir () + "/" + t + ".diagram.svg";
			if (!file_exists (p)) { g_path = p; break; }
		}
	}
	if (!g_ed.editId.empty ()) dg::text_apply (g_ed);			// (the text being typed: written as it is)
	if (write_all (g_path, dg::svg_write (g_doc))) { g_dirty = false; g_savedAt = (unsigned) time (0); if (!g_embed) write_all (docs_dir () + "/.last", g_path); }
	refresh_title ();
}
static bool load (const std::string &path)
{
	int n = 0;
	char *b = read_file (path.c_str (), &n);
	if (!b) return false;
	dg::Doc d;
	bool ok = dg::svg_read (b, (size_t) n, d);
	delete[] b;
	if (!ok) return false;
	g_doc = d;
	dg::ed_init (g_ed, &g_doc);
	g_path = path; g_dirty = false; g_undoN = 0;
	make_dirs (docs_dir ());
	if (!g_embed) write_all (docs_dir () + "/.last", g_path);		// (reopened at the next start)
	return true;
}
static void new_doc ()
{
	save ();
	g_doc = dg::doc_new ();
	g_doc.pages[0].name = TR ("Page 1");
	g_doc.pages[0].layers[0].name = TR ("Calque 1");
	dg::ed_init (g_ed, &g_doc);
	g_path.clear (); g_dirty = false; g_undoN = 0;
	g_ox = -40; g_oy = -40;
}

// ---- the board ---------------------------------------------------------------------------------------------------------
static dg::Pt to_page (long mx, long my) { return { (float) mx / g_zoom + g_ox, (float) my / g_zoom + g_oy }; }
static void board_paint (long, long w, long h)
{
	g_vw = (int) w; g_vh = (int) h;
	ui_fill (0, 0, w, h, jet (J_CREUX));
	dg::Page &pg = page ();
	int px = (int) lroundf (-g_ox * g_zoom), py = (int) lroundf (-g_oy * g_zoom), pw = (int) lroundf (pg.w * g_zoom), ph = (int) lroundf (pg.h * g_zoom);
	ui_fill (px + 3, py + 3, pw, ph, ui_mix (jet (J_CREUX), 0x000000, 24));
	unsigned paper = theme_color (0xFFFFFF, true);
	ui_fill (px, py, pw, ph, paper);
	ui_frame (px - 1, py - 1, pw + 2, ph + 2, jet (J_LIGNE));
	if (g_showGrid && pg.grid > 0 && pg.grid * g_zoom >= 7)			// the grid
	{
		unsigned gc = ui_mix (paper, jet (J_LIGNE), 120);
		for (float x = pg.grid; x < pg.w; x += pg.grid) { int vx = px + (int) lroundf (x * g_zoom); if (vx >= 0 && vx < w) ui_fill (vx, wmax (py, 0), 1, wmin (ph, (int) h), gc); }
		for (float y = pg.grid; y < pg.h; y += pg.grid) { int vy = py + (int) lroundf (y * g_zoom); if (vy >= 0 && vy < h) ui_fill (wmax (px, 0), vy, wmin (pw, (int) w), 1, gc); }
	}
	UiCanvas cv; cv.zoom = g_zoom; cv.ox = g_ox; cv.oy = g_oy; cv.themed = true;
	g_ed.zoom = g_zoom;
	dg::draw_page (cv, pg);
	dg::draw_overlay (g_ed, cv, g_caretOn);
}
static void scroll_to_caret () {}
static long board_mouse (long, long kind, long mx, long my, long info)
{
	int clicks = (int) (info & 255), buttons = (int) (info >> 8 & 255), mods = (int) (info >> 16);
	int m = ((mods & UI_MOD_SHIFT) ? dg::MOD_SHIFT : 0) | ((mods & UI_MOD_CTRL) ? dg::MOD_CTRL : 0);
	dg::Pt p = to_page (mx, my);
	if (kind == 1 && (buttons & 2) && !(buttons & 1)) return 0;		// (the right button: UN_CONTEXT, the menu)
	if (kind == 1) { ui_w_focus (g_view); dg::ed_down (g_ed, p, m, clicks); g_caretOn = true; g_blinkAt = ticks (); after_edit (); return 0; }
	if (kind == 0) { dg::ed_move (g_ed, p, (buttons & 1) != 0); ui_view_dirty (g_view); ui_cursor (!g_ed.hover.empty () && g_ed.hoverPort >= 0 ? UC_HAND : UC_ARROW); return 0; }
	if (kind == 2) { dg::ed_up (g_ed, p); after_edit (); return 0; }
	if (kind == 3) { g_ed.hover.clear (); ui_view_dirty (g_view); }
	return 0;
}
static void zoom_at (float z, long mx, long my)
{
	z = fmaxf (0.25f, fminf (4, z));
	dg::Pt p = to_page (mx, my);
	g_zoom = z; g_ox = p.x - (float) mx / g_zoom; g_oy = p.y - (float) my / g_zoom;
	ui_view_dirty (g_view); ui_view_dirty (g_pagesBar);
}
static void zoom_fit ()
{
	dg::Page &pg = page ();
	g_zoom = fmaxf (0.25f, fminf (2, fminf ((g_vw - 48) / pg.w, (g_vh - 48) / pg.h)));
	g_ox = -(g_vw / g_zoom - pg.w) / 2; g_oy = -(g_vh / g_zoom - pg.h) / 2;
	ui_view_dirty (g_view); ui_view_dirty (g_pagesBar);
}
static long board_wheel (long, long notches)
{
	long mods = ui_ev_field (&ui, EV_MODS);
	if (mods & UI_MOD_CTRL) { zoom_at (g_zoom * (notches > 0 ? 1.1f : 1 / 1.1f), g_vw / 2, g_vh / 2); return 0; }
	if (mods & UI_MOD_SHIFT) g_ox -= notches * 60 / g_zoom; else g_oy -= notches * 60 / g_zoom;
	ui_view_dirty (g_view);
	return 0;
}
static std::string utf8_of (unsigned c) { std::string o; dg::xml_put_utf8 (o, c); return o; }
static void command (long id);
static long board_key (long, long hid, long ch, long mods)
{
	int m = ((mods & UI_MOD_SHIFT) ? dg::MOD_SHIFT : 0) | ((mods & UI_MOD_CTRL) ? dg::MOD_CTRL : 0) | ((mods & UI_MOD_ALT) ? dg::MOD_ALT : 0);
	bool ctrl = (mods & UI_MOD_CTRL) && !(mods & UI_MOD_ALT);
	int k = hid == KEY_LEFT ? dg::K_LEFT : hid == KEY_RIGHT ? dg::K_RIGHT : hid == KEY_UP ? dg::K_UP : hid == KEY_DOWN ? dg::K_DOWN
	      : hid == KEY_DELETE ? dg::K_DELETE : hid == KEY_BACKSPACE ? dg::K_BACKSPACE : hid == KEY_ENTER ? dg::K_ENTER : hid == KEY_ESC ? dg::K_ESC
	      : hid == KEY_HOME ? dg::K_HOME : hid == KEY_END ? dg::K_END : hid == 0x3B ? dg::K_F2 : dg::K_NONE;
	if (ctrl && g_ed.editId.empty () && (ch == 'c' || ch == 'x' || ch == 'v' || ch == 'C' || ch == 'X' || ch == 'V' || ch == 3 || ch == 24 || ch == 22)) return -1;	// (the menu's)
	std::string s;
	if (k == dg::K_NONE && ch >= ' ' && (!ctrl || g_ed.editId.empty ())) { k = dg::K_CHAR; s = utf8_of ((unsigned) ch); }
	if (k == dg::K_NONE && ctrl && ch > 0 && ch < 27) { k = dg::K_CHAR; s = std::string (1, (char) ('a' + ch - 1)); }
	if (k == dg::K_NONE) return -1;
	bool taken = dg::ed_key (g_ed, k, s, m);
	g_caretOn = true; g_blinkAt = ticks ();
	after_edit ();
	return taken ? 0 : -1;
}

// ---- the library of shapes (on the left) -------------------------------------------------------------------------------
enum { CELL = 52, LIB_PAD = 12, HEAD_H = 34 };
static int g_libCols = 4;
struct LibItem { int kind; int x, y; };				// (kind: an index in dg::KINDS, -1 a heading of its library)
static std::vector<LibItem> g_libItems;
static int g_libScroll;
static void lib_layout (int w)
{
	g_libItems.clear ();
	g_libCols = wmax (1, (w - 2 * LIB_PAD) / CELL);
	int y = 8 - g_libScroll;
	const char *lib = 0;
	int col = 0;
	for (int i = 0; i < dg::NKINDS; i++)
	{
		if (!lib || strcmp (lib, dg::KINDS[i].lib))
		{
			if (col) y += CELL;
			lib = dg::KINDS[i].lib; col = 0;
			g_libItems.push_back ({ -1 - i, LIB_PAD, y });
			y += HEAD_H;
		}
		g_libItems.push_back ({ i, LIB_PAD + col * CELL, y });
		if (++col == g_libCols) { col = 0; y += CELL; }
	}
}
static void lib_paint (long, long w, long h)
{
	ui_fill (0, 0, w, h, jet (J_FACE));
	ui_fill (w - 1, 0, 1, h, jet (J_LIGNE));
	lib_layout ((int) w);
	for (const LibItem &it : g_libItems)
	{
		if (it.kind < 0) { ui_text ((long) TR (dg::KINDS[-1 - it.kind].lib), it.x, it.y + 22, jet (J_TEXTE1), 14, (long) ui.font_b, 0); continue; }
		bool sel = it.kind == g_libSel && g_ed.tool == dg::T_SHAPE;
		if (sel) { ui_rbox (it.x, it.y, CELL - 4, CELL - 4, 6, jet (J_ACCENT), jet (J_ACCENT)); ui_rbox (it.x + 1, it.y + 1, CELL - 6, CELL - 6, 5, jet (J_ACCENT_CLAIR), jet (J_ACCENT_CLAIR)); }
		dg::Shape s; s.type = dg::KINDS[it.kind].id; s.st = dg::style_default (); s.st.lineW = 1.5f;
		float sw = 34, sh = 24;
		if (s.type == "basic.circle" || s.type == "flow.connector") sw = sh = 26;
		else if (s.type == "basic.diamond" || s.type == "flow.decision" || s.type == "basic.triangle") sh = 28;
		s.r = { (CELL - 4 - sw) / 2, (CELL - 4 - sh) / 2, sw, sh };
		if (s.type == "basic.text") { s.text = "Aa"; s.st.fill = dg::NONE; s.st.line = dg::NONE; s.st.fontSize = 17; s.st.text = 0x14171C; }
		if (s.type == "basic.container") { s.r = { 7, 9, 34, 26 }; s.st.fill = 0xF4F6F9; s.st.line = 0x8A93A0; }
		UiCanvas cv; cv.zoom = 1; cv.ox = (float) -it.x; cv.oy = (float) -it.y; cv.themed = true;
		dg::draw_shape (cv, s);
	}
}
static long lib_mouse (long, long kind, long mx, long my, long info)
{
	if (kind != 1) return 0;
	int clicks = (int) (info & 255);
	for (const LibItem &it : g_libItems)
	{
		if (it.kind < 0 || mx < it.x || mx >= it.x + CELL - 4 || my < it.y || my >= it.y + CELL - 4) continue;
		dg::text_end (g_ed);
		g_libSel = it.kind;
		g_ed.tool = dg::T_SHAPE; g_ed.shapeType = dg::KINDS[it.kind].id;
		if (clicks >= 2)							// (a double click: the shape at the view's middle)
		{
			dg::Pt c = to_page (g_vw / 2, g_vh / 2);
			dg::ed_down (g_ed, c, 0, 1); dg::ed_up (g_ed, c);
			g_libSel = -1;
			after_edit ();
		}
		ui_view_dirty (g_lib);
		ui_w_focus (g_view);
		return 0;
	}
	return 0;
}
static long lib_wheel (long, long n) { g_libScroll = wmax (0, g_libScroll - (int) n * 40); ui_view_dirty (g_lib); return 0; }
static void tool_select ()
{
	g_libSel = -1;
	ui_view_dirty (g_lib);
}

// ---- the properties (on the right) -------------------------------------------------------------------------------------
static long p_head, p_fillL, p_fill, p_noFill, p_lineL, p_line, p_lineW, p_dash, p_textL, p_size, p_bold, p_italic, p_align,
            p_linkL, p_route, p_start, p_end, p_round, p_shadow, p_pageL, p_grid, p_links;
static bool g_refreshing;
static const float WIDTHS[] = { 0.75f, 1, 1.5f, 2, 3, 4 };
static const int SIZES[] = { 9, 10, 11, 12, 13, 14, 16, 18, 20, 24, 28, 32, 40 };
static int nearest (const float *v, int n, float x) { int b = 0; for (int i = 1; i < n; i++) if (fabsf (v[i] - x) < fabsf (v[b] - x)) b = i; return b; }
static int nearest_i (const int *v, int n, float x) { int b = 0; for (int i = 1; i < n; i++) if (fabsf ((float) v[i] - x) < fabsf ((float) v[b] - x)) b = i; return b; }
static void props_build ()
{
	long c = ui_metric (UMT_CTL);
	p_head = ui_label (0, 0, 10, 24, (long) "", 0);
	p_fillL = ui_label (0, 0, 10, 20, (long) TR ("Remplissage"), ULB_DIM);
	p_fill = ui_colorpicker (0, 0, 40, c, 0xE4EEFC);
	p_noFill = ui_checkbox (0, 0, 160, 24, (long) TR ("Aucun"), 1);
	p_lineL = ui_label (0, 0, 10, 20, (long) TR ("Trait"), ULB_DIM);
	p_line = ui_colorpicker (0, 0, 40, c, 0x2F6FD0);
	p_lineW = ui_dropdown (0, 0, 90, c, (long) "0,75 px|1 px|1,5 px|2 px|3 px|4 px");
	p_dash = ui_dropdown (0, 0, 120, c, (long) TR ("Continu|Tirets|Pointill\xC3\xA9s"));
	p_textL = ui_label (0, 0, 10, 20, (long) TR ("Texte"), ULB_DIM);
	p_size = ui_dropdown (0, 0, 80, c, (long) "9|10|11|12|13|14|16|18|20|24|28|32|40");
	p_bold = ui_checkbox (0, 0, 90, 24, (long) TR ("Gras"), 1);
	p_italic = ui_checkbox (0, 0, 90, 24, (long) TR ("Italique"), 1);
	p_align = ui_dropdown (0, 0, 120, c, (long) TR ("\xC3\x80 gauche|Centr\xC3\xA9|\xC3\x80 droite"));
	p_linkL = ui_label (0, 0, 10, 20, (long) TR ("Lien"), ULB_DIM);
	p_route = ui_dropdown (0, 0, 120, c, (long) TR ("Coud\xC3\xA9|Droit|Courbe"));
	p_start = ui_dropdown (0, 0, 110, c, (long) TR ("Aucune|Fl\xC3\xA8" "che|Ouverte|Losange|Rond"));
	p_end = ui_dropdown (0, 0, 110, c, (long) TR ("Aucune|Fl\xC3\xA8" "che|Ouverte|Losange|Rond"));
	p_round = ui_checkbox (0, 0, 120, 24, (long) TR ("Arrondi"), 1);
	p_shadow = ui_checkbox (0, 0, 120, 24, (long) TR ("Ombre"), 1);
	p_pageL = ui_label (0, 0, 10, 20, (long) TR ("Page"), ULB_DIM);
	p_grid = ui_checkbox (0, 0, 200, 24, (long) TR ("Grille et magn\xC3\xA9tisme"), 1);
	p_links = ui_dropdown (0, 0, 160, c, (long) TR ("Liens coud\xC3\xA9s|Liens droits|Liens courbes"));
}
static const long *const PROP_ALL[] = { &p_head, &p_fillL, &p_fill, &p_noFill, &p_lineL, &p_line, &p_lineW, &p_dash, &p_textL, &p_size, &p_bold, &p_italic, &p_align,
	&p_linkL, &p_route, &p_start, &p_end, &p_round, &p_shadow, &p_pageL, &p_grid, &p_links };
static int g_propX, g_propY, g_propH;
// The panel: the shape's, the link's, or the page's settings.
static void props_place ()
{
	for (const long *w : PROP_ALL) ui_w_show (*w, false);
	if (!g_propShown || g_narrow) return;
	ui_fill (g_propX + 1, g_propY, PROP_W - 1, g_propH, jet (J_FACE));		// (the panel cleared: what it showed before goes)
	int x = g_propX + 16, y = g_propY + 12, w = PROP_W - 32, c = (int) ui_metric (UMT_CTL);
	auto row = [&] (long wd, int h) { ui_w_move (wd, x, y, w, h); ui_w_show (wd, true); y += h + 6; };
	auto pair = [&] (long a, int wa, long b) { ui_w_move (a, x, y, wa, c); ui_w_show (a, true); if (b) { ui_w_move (b, x + wa + 8, y, w - wa - 8, c); ui_w_show (b, true); } y += c + 8; };
	dg::Page &pg = page ();
	bool link = !g_ed.selLink.empty () && pg.link (g_ed.selLink), shape = !g_ed.sel.empty ();
	row (p_head, 24); y += 4;
	if (shape)
	{
		row (p_fillL, 20); pair (p_fill, 48, p_noFill);
		row (p_lineL, 20); pair (p_line, 48, p_lineW); row (p_dash, c);
		row (p_textL, 20); pair (p_size, 80, p_align);
		pair (p_bold, (w - 8) / 2, p_italic);
		pair (p_round, (w - 8) / 2, p_shadow);
	}
	else if (link)
	{
		row (p_lineL, 20); pair (p_line, 48, p_lineW); row (p_dash, c);
		row (p_linkL, 20); row (p_route, c); pair (p_start, (w - 8) / 2, p_end);
		row (p_textL, 20); pair (p_size, 80, 0);
	}
	else { row (p_pageL, 20); row (p_grid, 24); row (p_links, c); }
	ui_w_draw (0);
	ui_update (g_propX, g_propY, PROP_W, g_propH);
}
static void refresh_props ()
{
	if (!p_head) return;
	g_refreshing = true;
	dg::Page &pg = page ();
	const dg::Shape *s = g_ed.sel.empty () ? 0 : pg.shape (g_ed.sel[0]);
	const dg::Link *l = g_ed.selLink.empty () ? 0 : pg.link (g_ed.selLink);
	char t[96];
	if (s && g_ed.sel.size () > 1) snprintf (t, sizeof t, TR ("%d formes"), (int) g_ed.sel.size ());
	else if (s) snprintf (t, sizeof t, "%s", TR (dg::kind_of (s->type) ? dg::kind_of (s->type)->name : "Forme"));
	else if (l) snprintf (t, sizeof t, "%s", TR ("Lien"));
	else snprintf (t, sizeof t, "%s", pg.name.c_str ());
	ui_w_set_text (p_head, (long) t);
	const dg::Style *st = s ? &s->st : l ? &l->st : 0;
	if (st)
	{
		ui_w_set_value (p_fill, st->fill == dg::NONE ? 0xFFFFFF : st->fill); ui_w_set_value (p_noFill, st->fill == dg::NONE);
		ui_w_set_value (p_line, st->line == dg::NONE ? 0x000000 : st->line);
		ui_w_set_value (p_lineW, nearest (WIDTHS, 6, st->lineW)); ui_w_set_value (p_dash, st->dash);
		ui_w_set_value (p_size, nearest_i (SIZES, 13, st->fontSize)); ui_w_set_value (p_bold, st->bold); ui_w_set_value (p_italic, st->italic);
		ui_w_set_value (p_align, st->align); ui_w_set_value (p_round, st->rounded); ui_w_set_value (p_shadow, st->shadow);
	}
	if (l) { ui_w_set_value (p_route, l->route); ui_w_set_value (p_start, l->startEnd); ui_w_set_value (p_end, l->endEnd); }
	ui_w_set_value (p_grid, g_showGrid && pg.grid > 0); ui_w_set_value (p_links, pg.defRoute);
	g_refreshing = false;
	props_place ();
}
// A property changed: the selection's, one action for the undo.
static void prop_changed (long w)
{
	if (g_refreshing) return;
	dg::Page &pg = page ();
	if (w == p_grid) { g_showGrid = ui_w_get_value (p_grid) != 0; if (pg.grid <= 0 && g_showGrid) pg.grid = 18.9f; changed (); ui_view_dirty (g_view); return; }
	if (w == p_links) { pg.defRoute = (int) ui_w_get_value (p_links); changed (); return; }
	dg::ed_commit (g_ed);
	auto apply = [&] (dg::Style &st) {
		if (w == p_fill || w == p_noFill) st.fill = ui_w_get_value (p_noFill) ? dg::NONE : (unsigned) ui_w_get_value (p_fill) & 0xFFFFFF;
		if (w == p_fill) { st.fill = (unsigned) ui_w_get_value (p_fill) & 0xFFFFFF; }
		if (w == p_line) st.line = (unsigned) ui_w_get_value (p_line) & 0xFFFFFF;
		if (w == p_lineW) st.lineW = WIDTHS[wmax (0L, wmin (5L, ui_w_get_value (p_lineW)))];
		if (w == p_dash) st.dash = (int) ui_w_get_value (p_dash);
		if (w == p_size) st.fontSize = (float) SIZES[wmax (0L, wmin (12L, ui_w_get_value (p_size)))];
		if (w == p_bold) st.bold = ui_w_get_value (p_bold) != 0;
		if (w == p_italic) st.italic = ui_w_get_value (p_italic) != 0;
		if (w == p_align) st.align = (int) ui_w_get_value (p_align);
		if (w == p_round) st.rounded = ui_w_get_value (p_round) != 0;
		if (w == p_shadow) st.shadow = ui_w_get_value (p_shadow) != 0;
	};
	for (const std::string &id : g_ed.sel) if (dg::Shape *s = pg.shape (id)) apply (s->st);
	if (dg::Link *l = g_ed.selLink.empty () ? 0 : pg.link (g_ed.selLink))
	{
		apply (l->st);
		if (w == p_route) l->route = (int) ui_w_get_value (p_route);
		if (w == p_start) l->startEnd = (int) ui_w_get_value (p_start);
		if (w == p_end) l->endEnd = (int) ui_w_get_value (p_end);
	}
	dg::route_all (pg);
	after_edit ();
	changed ();
}

// ---- the pages' tabs (at the foot) ------------------------------------------------------------------------------------
static std::vector<std::pair<int, int>> g_tabX;		// (each page's tab: its left, its width)
static void pages_paint (long, long w, long h)
{
	ui_fill (0, 0, w, h, jet (J_FACE));
	ui_fill (0, 0, w, 1, jet (J_LIGNE));
	g_tabX.clear ();
	int x = 44;
	ui_text ((long) "+", 16, 23, jet (J_TEXTE2), 18, (long) ui.font, 0);
	for (size_t i = 0; i < g_doc.pages.size (); i++)
	{
		const std::string &n = g_doc.pages[i].name;
		int tw = (int) ui_text_width ((long) n.c_str (), 13, (long) ui.font_b) + 28;
		bool cur = (int) i == g_ed.page;
		if (cur) { ui_fill (x, 1, tw, h - 1, jet (J_SURFACE)); ui_fill (x + 8, h - 3, tw - 16, 3, jet (J_ACCENT)); }
		ui_text ((long) n.c_str (), x + 14, 22, cur ? jet (J_TEXTE1) : jet (J_TEXTE2), 13, cur ? (long) ui.font_b : (long) ui.font, 0);
		g_tabX.push_back ({ x, tw });
		x += tw + 2;
	}
	char z[32]; snprintf (z, sizeof z, "%d %%", (int) lroundf (g_zoom * 100));
	int zw = (int) ui_text_width ((long) z, 13, (long) ui.font);
	ui_text ((long) z, (int) w - 16 - zw, 22, jet (J_TEXTE2), 13, (long) ui.font, 0);
}
static void rename_page ();
static long pages_mouse (long, long kind, long mx, long, long info)
{
	if (kind != 1) return 0;
	if (mx < 40) { command (20); return 0; }				// (+: a new page)
	for (size_t i = 0; i < g_tabX.size (); i++)
		if (mx >= g_tabX[i].first && mx < g_tabX[i].first + g_tabX[i].second)
		{
			dg::text_end (g_ed);
			g_ed.page = (int) i; g_ed.sel.clear (); g_ed.selLink.clear (); g_ed.undo.clear (); g_ed.redo.clear (); g_undoN = 0;
			if ((info & 255) >= 2) rename_page ();
			after_edit ();
			return 0;
		}
	return 0;
}

// ---- dialogs -----------------------------------------------------------------------------------------------------------
static bool ask_text (const char *title, const char *label, std::string &value)
{
	long d = ui_dialog_begin (460, 190, (long) title);
	ui_label (20, 20, 420, 20, (long) label, ULB_DIM);
	long tb = ui_textbox (20, 44, 420, 32, 0);
	ui_w_set_text (tb, (long) value.c_str ());
	long e = ui_dialog_button (d, 0, (long) TR ("OK"), 1, UB_DEFAULT, 460 - 20);
	ui_dialog_button (d, 1, (long) TR ("Annuler"), 0, 0, e);
	ui_dialog_cancel (d, 0);
	ui_w_focus (tb);
	long r = ui_dialog_run (d, 0, 0);
	value = (const char *) ui_w_get_text (tb);
	ui_dialog_end (d);
	return r == 1 && !value.empty ();
}
static void rename_page ()
{
	std::string n = page ().name;
	if (!ask_text (TR ("Renommer la page"), TR ("Nom de la page"), n)) return;
	dg::ed_commit (g_ed);
	page ().name = n;
	changed (); ui_view_dirty (g_pagesBar);
}
static void rename_doc ()
{
	std::string n = doc_name ();
	if (!ask_text (TR ("Renommer le diagramme"), TR ("Nom du diagramme"), n)) return;
	for (char &c : n) if (c == '/' || c == ':' || c == '\\') c = '-';
	g_dirty = true; save ();
	std::string to = docs_dir () + "/" + n + ".diagram.svg";
	if (!g_path.empty () && g_path.compare (0, docs_dir ().size (), docs_dir ()) != 0) { size_t s = g_path.find_last_of ('/'); to = g_path.substr (0, s + 1) + n + ".diagram.svg"; }
	if (file_exists (to)) { ui_message ((long) TR ("Renommer le diagramme"), (long) TR ("Un diagramme porte d\xC3\xA9j\xC3\xA0 ce nom."), UM_OK); return; }
	if (rename (g_path.c_str (), to.c_str ()) == 0) g_path = to;
	refresh_title ();
}

// ---- export: PDF, SVG; print ---------------------------------------------------------------------------------------------
static void export_pdf_to (pdfw::Writer &w, bool all)
{
	for (size_t i = 0; i < g_doc.pages.size (); i++)
	{
		if (!all && (int) i != g_ed.page) continue;
		dg::Page &pg = g_doc.pages[i];
		dg::route_all (pg);
		bool land = pg.w > pg.h;
		float sw = land ? 841.9f : 595.3f, sh = land ? 595.3f : 841.9f, m = 28;
		float k = fminf ((sw - 2 * m) / pg.w, (sh - 2 * m) / pg.h);
		w.outline (0, pg.name.c_str (), w.pages (), 0);
		w.begin_page (sw, sh);
		if (w.page_wanted ())
		{
			PdfCanvas cv (&w, k, (sw - pg.w * k) / 2, (sh - pg.h * k) / 2);
			dg::draw_page (cv, pg);
		}
		w.end_page ();
	}
}
static void cmd_export (int kind)					// 0 PDF, 1 SVG
{
	save ();
	std::string def = doc_name () + (kind == 0 ? ".pdf" : ".svg");
	char path[512] = "";
	ui_file_filter ((long) (kind == 0 ? "*.pdf" : "*.svg"));
	long ok = ui_file_save ((long) "HOME:/documents", (long) def.c_str (), (long) path, sizeof path);
	ui_file_filter (0);
	if (!ok || !path[0]) return;
	std::string out = path, ext = kind == 0 ? ".pdf" : ".svg";
	if (out.size () < 4 || out.compare (out.size () - 4, 4, ext) != 0) out += ext;
	bool done = false;
	if (kind == 0)
	{
		pdfw::Writer w;
		w.info (doc_name ().c_str (), 0, 0, "Diagram (Korin OS)");
		export_pdf_to (w, true);
		unsigned n = 0; unsigned char *pdf = w.finish (&n);
		done = pdf && n && write_all (out, std::string ((const char *) pdf, n));
		delete[] pdf;
	}
	else
	{
		dg::Doc one = g_doc;							// (the page shown, alone: a plain image with its diagram)
		dg::Page p = one.pages[(size_t) g_ed.page]; one.pages = { p };
		done = write_all (out, dg::svg_write (one));
	}
	if (!done) ui_message ((long) TR ("Exporter"), (long) TR ("Le fichier n'a pas pu \xC3\xAA" "tre \xC3\xA9" "crit."), UM_OK);
}
static void cmd_print ()
{
	PrintPrinter pr[4];
	if (!printerkit_kit_open () || print_printers ((long) pr, 4) <= 0)
	{
		ui_message ((long) TR ("Imprimer"), (long) TR ("Aucune imprimante n'est install\xC3\xA9" "e. Ajoutez-en une dans R\xC3\xA9glages \xE2\x80\xBA Imprimantes, ou exportez en PDF."), UM_OK);
		return;
	}
	long j = print_ask (doc_name ().c_str (), (int) g_doc.pages.size (), g_ed.page + 1, 841.9f, 595.3f);
	if (!j) return;
	{ PrintWriter w (j); export_pdf_to (w, true); }
	print_end (j);
}

// ---- the clipboard -----------------------------------------------------------------------------------------------------
static void cmd_copy (bool cut)
{
	if (!g_ed.editId.empty ()) return;
	std::string svg = dg::ed_copy (g_ed);
	if (svg.empty ()) return;
	ui_clip_put ((long) "x-diagram", (long) svg.data (), (long) svg.size (), 0);
	if (cut) { dg::ed_delete (g_ed); after_edit (); }
}
static void cmd_paste ()
{
	static const char XS[] = "x-diagram\0";
	long rank = 0, n = uikit_call3 ((long (*) ()) ui_clip_take, (long) XS, 0, 0, 0, &rank, 0);
	if (n <= 0) return;
	std::string b ((size_t) n, '\0');
	long got = uikit_call3 ((long (*) ()) ui_clip_take, (long) XS, (long) &b[0], n, 0, &rank, 0);
	if (got <= 0) return;
	b.resize ((size_t) got);
	dg::Pt at = to_page (g_vw / 3, g_vh / 3);
	if (!g_ed.sel.empty ()) { dg::Rect r = dg::sel_bounds (g_ed); at = { r.x + 24, r.y + 24 }; }
	dg::ed_paste (g_ed, b, at);
	after_edit ();
}

// ---- arrange -----------------------------------------------------------------------------------------------------------
enum { AR_LEFT, AR_CENTER, AR_RIGHT, AR_TOP, AR_MIDDLE, AR_BOTTOM, AR_HSPREAD, AR_VSPREAD, AR_FRONT, AR_BACK };
static void cmd_arrange (int op)
{
	dg::Page &pg = page ();
	std::vector<dg::Shape *> s;
	for (const std::string &id : g_ed.sel) if (dg::Shape *x = pg.shape (id)) s.push_back (x);
	if (s.empty ()) return;
	dg::ed_commit (g_ed);
	dg::Rect b = dg::sel_bounds (g_ed);
	if (op <= AR_BOTTOM && s.size () > 1)
		for (dg::Shape *x : s)
		{
			if (op == AR_LEFT) x->r.x = b.x; if (op == AR_RIGHT) x->r.x = b.r () - x->r.w; if (op == AR_CENTER) x->r.x = b.cx () - x->r.w / 2;
			if (op == AR_TOP) x->r.y = b.y; if (op == AR_BOTTOM) x->r.y = b.b () - x->r.h; if (op == AR_MIDDLE) x->r.y = b.cy () - x->r.h / 2;
		}
	if ((op == AR_HSPREAD || op == AR_VSPREAD) && s.size () > 2)
	{
		bool h = op == AR_HSPREAD;
		std::sort (s.begin (), s.end (), [h] (const dg::Shape *a, const dg::Shape *c) { return h ? a->r.x < c->r.x : a->r.y < c->r.y; });
		float total = 0; for (dg::Shape *x : s) total += h ? x->r.w : x->r.h;
		float gap = ((h ? b.w : b.h) - total) / (float) (s.size () - 1), at = h ? b.x : b.y;
		for (dg::Shape *x : s) { if (h) x->r.x = at; else x->r.y = at; at += (h ? x->r.w : x->r.h) + gap; }
	}
	if (op == AR_FRONT || op == AR_BACK)
	{
		std::vector<dg::Shape> chosen, rest;
		for (const dg::Shape &x : pg.shapes) (dg::is_sel (g_ed, x.id) ? chosen : rest).push_back (x);
		pg.shapes = op == AR_FRONT ? rest : chosen;
		for (const dg::Shape &x : op == AR_FRONT ? chosen : rest) pg.shapes.push_back (x);
	}
	dg::route_all (pg);
	after_edit ();
}
static void cmd_layout (bool tree)
{
	dg::Page &pg = page ();
	if (pg.shapes.empty ()) return;
	dg::ed_commit (g_ed);
	if (tree)
	{
		std::string root = g_ed.sel.empty () ? "" : g_ed.sel[0];
		if (root.empty ())							// (the root: a shape no link reaches)
			for (const dg::Shape &s : pg.shapes) { bool in = false; for (const dg::Link &l : pg.links) if (l.to == s.id) in = true; if (!in && dg::layable (s)) { root = s.id; break; } }
		if (!root.empty ()) dg::layout_tree (pg, root);
	}
	else dg::layout_layers (pg, 40, 40);
	after_edit ();
}
// A quick style: a palette's fill and line (the selection, or the next shapes' if nothing is chosen).
static const unsigned QUICK[6][2] = { { 0xE4EEFC, 0x2F6FD0 }, { 0xE3F4EA, 0x1E8A5A }, { 0xFFF1D6, 0xB07A00 }, { 0xFCE4E4, 0xC8373D }, { 0xEEE6FB, 0x7448D0 }, { 0xF1F3F6, 0x4C5563 } };
static void cmd_quick (int k)
{
	dg::Page &pg = page ();
	if (g_ed.sel.empty ()) return;
	dg::ed_commit (g_ed);
	for (const std::string &id : g_ed.sel) if (dg::Shape *s = pg.shape (id)) { s->st.fill = QUICK[k][0]; s->st.line = QUICK[k][1]; }
	after_edit ();
}

// ---- the menus, the ribbon ----------------------------------------------------------------------------------------------
enum {
	M_NEW = 1, M_OPEN, M_RENAME, M_EXPPDF, M_EXPSVG, M_PRINT, M_COPYAS,
	M_UNDO = 10, M_REDO, M_CUT, M_COPY, M_PASTE, M_DELETE, M_SELALL, M_DUP,
	M_NEWPAGE = 20, M_RENPAGE, M_DELPAGE,
	M_SELECT = 30, M_LINK, M_TEXT, M_CONTAINER,
	M_AR = 40, /* … M_AR + AR_BACK */ M_TREE = 55, M_LAYERS,
	M_ZOOMIN = 60, M_ZOOMOUT, M_ZOOM100, M_ZOOMFIT, M_GRID, M_LIBPANE, M_PROPPANE,
	M_ABOUT = 99
};
static const char MENUS[] =
	"M*\n" "I99\t\xC3\x80 propos de Diagram\n"
	"MFichier\n" "I1\tNouveau diagramme\tCtrl+N\n" "I2\tOuvrir\xE2\x80\xA6\tCtrl+O\n" "I3\tRenommer\xE2\x80\xA6\n" "-\n"
	"I4\tExporter en PDF\xE2\x80\xA6\tCtrl+Maj+E\n" "I5\tExporter la page en SVG\xE2\x80\xA6\n" "I6\tImprimer\xE2\x80\xA6\tCtrl+P\n"
	"M\xC3\x89" "dition\n" "I10\tAnnuler\tCtrl+Z\n" "I11\tR\xC3\xA9tablir\tCtrl+Y\n" "-\n" "I12\tCouper\tCtrl+X\n" "I13\tCopier\tCtrl+C\n" "I14\tColler\tCtrl+V\n"
	"I17\tDupliquer\tCtrl+D\n" "I15\tSupprimer\tSuppr\n" "-\n" "I16\tTout choisir\tCtrl+A\n"
	"MInsertion\n" "I30\tChoisir\tV\n" "I31\tLien\tL\n" "I32\tTexte\tT\n" "I33\tConteneur\n" "-\n" "I20\tNouvelle page\n"
	"MDisposition\n" "I40\tAligner \xC3\xA0 gauche\n" "I41\tCentrer\n" "I42\tAligner \xC3\xA0 droite\n" "I43\tAligner en haut\n" "I44\tAligner au milieu\n" "I45\tAligner en bas\n" "-\n"
	"I46\tR\xC3\xA9partir horizontalement\n" "I47\tR\xC3\xA9partir verticalement\n" "-\n" "I48\tPremier plan\n" "I49\tArri\xC3\xA8re-plan\n" "-\n"
	"I55\tOrganigramme (en arbre)\n" "I56\tLogigramme (en couches)\n"
	"MPage\n" "I20\tNouvelle page\n" "I21\tRenommer la page\xE2\x80\xA6\n" "I22\tSupprimer la page\n"
	"MAffichage\n" "I60\tZoom avant\tCtrl++\n" "I61\tZoom arri\xC3\xA8re\tCtrl+-\n" "I62\tTaille r\xC3\xA9" "elle\tCtrl+0\n" "I63\tToute la page\n" "-\n"
	"I64\tGrille\n" "I65\tFormes\n" "I66\tPropri\xC3\xA9t\xC3\xA9s\n";

struct Tool { long w; int width, gap; };
static std::vector<Tool> g_row[4];
static long tool (int tab, const char *glyph, const char *label, const char *tip, int fl, int width = 0)
{
	long b = ui_toolbar_add (g_tools[tab], (long) glyph, (long) label, fl & ~UTB_SEP);
	if (tip) ui_w_tip (b, (long) TR (tip));
	int wd = width ? width : label ? 40 + (int) ui_text_width ((long) TR (label), 13, (long) ui.font) : (int) ui_metric (UMT_CTL);
	g_row[tab].push_back ({ b, wd, fl & UTB_SEP ? 14 : 2 });
	return b;
}
static long b_cut, b_copy, b_paste, b_select, b_link, b_text, b_rect, b_round, b_ellipse, b_diamond, b_quick[6],
            b_al[10], b_tree, b_layers, b_newPage, b_container, b_zoomIn, b_zoomOut, b_zoomFit, b_grid;
static void build_tools ()
{
	int c = (int) ui_metric (UMT_CTL);
	RIB2 = c + 12;
	for (int i = 0; i < 4; i++) g_tools[i] = ui_toolbar (0, RIB1, 100, RIB2);
	b_paste = tool (0, "\xE2\x96\xA3", 0, "Coller (Ctrl+V)", 0);
	b_cut = tool (0, "\xE2\x9C\x82", 0, "Couper (Ctrl+X)", 0);
	b_copy = tool (0, "\xE2\x8A\x9E", 0, "Copier (Ctrl+C)", 0);
	b_select = tool (0, "\xE2\x86\x96", 0, "Choisir (V)", UTB_TOGGLE | UTB_SEP);
	b_link = tool (0, "\xE2\x86\x97", 0, "Relier deux formes (L)", UTB_TOGGLE);
	b_text = tool (0, "T", 0, "Texte libre (T)", UTB_TOGGLE);
	b_rect = tool (0, "\xE2\x96\xAD", 0, "Rectangle", UTB_SEP);
	b_round = tool (0, "\xE2\x96\xA2", 0, "Rectangle arrondi", 0);
	b_ellipse = tool (0, "\xE2\x97\x8B", 0, "Ellipse", 0);
	b_diamond = tool (0, "\xE2\x97\x87", 0, "Losange (d\xC3\xA9" "cision)", 0);
	for (int i = 0; i < 6; i++) b_quick[i] = tool (0, "Ab", 0, "Style rapide", i == 0 ? UTB_SEP : 0);
	b_newPage = tool (1, "+", "Nouvelle page", "Nouvelle page", 0);
	b_container = tool (1, "\xE2\x96\xA2", "Conteneur", "Un conteneur (un cadre titr\xC3\xA9)", UTB_SEP);
	static const char *const AL[10][2] = { { "\xE2\x87\xA4", "Aligner \xC3\xA0 gauche" }, { "\xE2\x86\x94", "Centrer" }, { "\xE2\x87\xA5", "Aligner \xC3\xA0 droite" },
		{ "\xE2\xA4\x92", "Aligner en haut" }, { "\xE2\x86\x95", "Aligner au milieu" }, { "\xE2\xA4\x93", "Aligner en bas" },
		{ "\xE2\x87\xBF", "R\xC3\xA9partir horizontalement" }, { "\xE2\x87\xB5", "R\xC3\xA9partir verticalement" }, { "\xE2\x96\xA3", "Premier plan" }, { "\xE2\x96\xA2", "Arri\xC3\xA8re-plan" } };
	for (int i = 0; i < 10; i++) b_al[i] = tool (2, AL[i][0], 0, AL[i][1], i == 6 || i == 8 ? UTB_SEP : 0);
	b_tree = tool (2, "\xE2\x8A\xA4", "Organigramme", "Ranger en arbre (les formes reli\xC3\xA9" "es sous la forme choisie)", UTB_SEP);
	b_layers = tool (2, "\xE2\x87\x9F", "Logigramme", "Ranger en couches, du haut vers le bas", 0);
	b_zoomOut = tool (3, "\xE2\x88\x92", 0, "Zoom arri\xC3\xA8re (Ctrl+-)", 0);
	b_zoomIn = tool (3, "+", 0, "Zoom avant (Ctrl++)", 0);
	b_zoomFit = tool (3, "\xE2\x9B\xB6", "Toute la page", "Toute la page", 0);
	b_grid = tool (3, "#", "Grille", "Grille et magn\xC3\xA9tisme", UTB_TOGGLE | UTB_SEP);
	ui_w_set_value (b_grid, 1);
}
static void place_row (int tab, int y, int h, int w)
{
	int x = 8;
	for (Tool &t : g_row[tab])
	{
		bool fits = x + t.gap + t.width <= w - 8;
		ui_w_show (t.w, fits);
		if (fits) { ui_w_move (t.w, x + t.gap, y, t.width, h); x += t.gap + t.width; }
	}
}
static void refresh_tools ()
{
	ui_w_set_value (b_select, g_ed.tool == dg::T_SELECT);
	ui_w_set_value (b_link, g_ed.tool == dg::T_LINK);
	ui_w_set_value (b_text, g_ed.tool == dg::T_TEXT);
	ui_w_set_value (g_bUndo, 0);
}
static void refresh_title ()
{
	if (!g_title) return;
	std::string t = doc_name ();
	ui_w_set_text (g_title, (long) t.c_str ());
	char s[64];
	if (g_dirty) snprintf (s, sizeof s, "%s", TR ("Modifi\xC3\xA9"));
	else snprintf (s, sizeof s, "%s", TR ("Enregistr\xC3\xA9"));
	ui_w_set_text (g_saved, (long) s);
	char wt[160]; snprintf (wt, sizeof wt, "%s \xE2\x80\x94 Diagram", t.c_str ());
	(void) wt;			// (the menu bar keeps the app's name: the document's is in the ribbon)
}

static void layout_window (int w, int h)
{
	ui_fill (0, 0, w, h, jet (J_FACE));
	g_narrow = w < 900;
	ui_w_move (g_bLib, 8, 4, 32, 32);
	ui_w_move (g_bUndo, 44, 4, 32, 32);
	ui_w_move (g_bRedo, 78, 4, 32, 32);
	int tw = wmin (260, wmax (120, w / 6));
	ui_w_move (g_title, 118, 8, tw, 24);
	int tx = 118 + tw + 16, tabsW = wmin (420, wmax (240, w - tx - CAP_W - 140));
	ui_w_move (g_tabs, tx, 4, tabsW, 32);
	ui_w_move (g_saved, w - CAP_W - 120, 8, 110, 24);
	ui_w_show (g_saved, w >= 760);
	ui_fill (0, RIB1, w, 1, jet (J_LIGNE));
	for (int i = 0; i < 4; i++)
	{
		ui_w_move (g_tools[i], 0, RIB1 + 1, w, RIB2);
		ui_w_show (g_tools[i], i == g_tab);
		if (i == g_tab) place_row (i, RIB1 + 1 + 6, RIB2 - 12, w);
		else for (Tool &t : g_row[i]) ui_w_show (t.w, false);
	}
	int top = RIB1 + 1 + RIB2, bottom = h - PAGES_H, x = 0, right = w;
	bool lib = g_libShown, prop = g_propShown && !g_narrow;
	ui_w_show (g_lib, lib);
	if (lib) { ui_w_move (g_lib, 0, top, LIB_W, bottom - top); x = LIB_W; }
	if (prop)
	{
		right = w - PROP_W;
		ui_fill (right, top, PROP_W, bottom - top, jet (J_FACE));
		ui_fill (right, top, 1, bottom - top, jet (J_LIGNE));
		g_propX = right; g_propY = top; g_propH = bottom - top;
	}
	ui_w_move (g_view, x, top, right - x, bottom - top);
	g_vx = x; g_vy = top; g_vw = right - x; g_vh = bottom - top;
	ui_w_move (g_pagesBar, 0, bottom, w, PAGES_H);
	props_place ();
	ui_view_dirty (g_view); ui_view_dirty (g_lib); ui_view_dirty (g_pagesBar);
	ui_w_draw (0);
	ui_view_flush ();
	ui_update_all ();
}
static void on_resize (long w, long h) { layout_window ((int) w, (int) h); }

static void command (long id)
{
	if (id >= M_AR && id <= (long) M_AR + (long) AR_BACK) { cmd_arrange ((int) (id - M_AR)); return; }
	switch (id)
	{
	case M_NEW: new_doc (); refresh_title (); break;
	case M_OPEN:
	{
		save ();
		char b[512] = "";
		make_dirs (docs_dir ());
		ui_file_filter ((long) "*.svg");
		long r = ui_file_open ((long) "HOME:/documents/diagram", (long) b, sizeof b);
		ui_file_filter (0);
		if (r && b[0] && !load (b)) ui_message ((long) TR ("Ouvrir"), (long) TR ("Ce fichier n'est pas un diagramme (un SVG sans diagramme dedans)."), UM_OK);
		refresh_title ();
		break;
	}
	case M_RENAME: if (!g_embed) rename_doc (); break;
	case M_EXPPDF: cmd_export (0); break;
	case M_EXPSVG: cmd_export (1); break;
	case M_PRINT: cmd_print (); break;
	case M_UNDO: dg::text_end (g_ed); dg::ed_undo (g_ed); dg::route_all (page ()); break;
	case M_REDO: dg::ed_redo (g_ed); dg::route_all (page ()); break;
	case M_CUT: cmd_copy (true); break;
	case M_COPY: cmd_copy (false); break;
	case M_PASTE: cmd_paste (); break;
	case M_DELETE: dg::ed_delete (g_ed); break;
	case M_SELALL: dg::ed_key (g_ed, dg::K_CHAR, "a", dg::MOD_CTRL); break;
	case M_DUP: dg::ed_key (g_ed, dg::K_CHAR, "d", dg::MOD_CTRL); break;
	case M_NEWPAGE:
	{
		dg::text_end (g_ed);
		char n[64]; snprintf (n, sizeof n, TR ("Page %d"), (int) g_doc.pages.size () + 1);
		dg::Page p = dg::page_new (g_doc.new_id ('p'), n);
		p.layers[0].name = TR ("Calque 1");
		g_doc.pages.push_back (p);
		g_ed.page = (int) g_doc.pages.size () - 1; g_ed.sel.clear (); g_ed.selLink.clear (); g_ed.undo.clear (); g_ed.redo.clear ();
		changed ();
		break;
	}
	case M_RENPAGE: rename_page (); break;
	case M_DELPAGE:
		if (g_doc.pages.size () > 1 && ui_message ((long) TR ("Supprimer la page"), (long) TR ("Supprimer cette page et ce qu'elle contient ?"), UM_YESNO) == 1)
		{
			g_doc.pages.erase (g_doc.pages.begin () + g_ed.page);
			g_ed.page = wmin (g_ed.page, (int) g_doc.pages.size () - 1); g_ed.sel.clear (); g_ed.selLink.clear (); g_ed.undo.clear (); g_ed.redo.clear ();
			changed ();
		}
		break;
	case M_SELECT: dg::text_end (g_ed); g_ed.tool = dg::T_SELECT; tool_select (); break;
	case M_LINK: dg::text_end (g_ed); g_ed.tool = dg::T_LINK; tool_select (); break;
	case M_TEXT: dg::text_end (g_ed); g_ed.tool = dg::T_TEXT; tool_select (); break;
	case M_CONTAINER: dg::text_end (g_ed); g_ed.tool = dg::T_SHAPE; g_ed.shapeType = "basic.container"; tool_select (); break;
	case M_TREE: cmd_layout (true); break;
	case M_LAYERS: cmd_layout (false); break;
	case M_ZOOMIN: zoom_at (g_zoom * 1.25f, g_vw / 2, g_vh / 2); break;
	case M_ZOOMOUT: zoom_at (g_zoom / 1.25f, g_vw / 2, g_vh / 2); break;
	case M_ZOOM100: zoom_at (1, g_vw / 2, g_vh / 2); break;
	case M_ZOOMFIT: zoom_fit (); break;
	case M_GRID: g_showGrid = !g_showGrid; ui_w_set_value (b_grid, g_showGrid); if (g_showGrid && page ().grid <= 0) page ().grid = 18.9f; refresh_props (); break;
	case M_LIBPANE: g_libShown = !g_libShown; layout_window ((int) ui.w, (int) ui.h); break;
	case M_PROPPANE: g_propShown = !g_propShown; layout_window ((int) ui.w, (int) ui.h); break;
	case M_ABOUT: ui_message ((long) "Diagram", (long) TR ("Diagram, les diagrammes de Korin OS : organigrammes, logigrammes, sch\xC3\xA9mas ; des liens qui suivent les formes ; enregistrement automatique."), UM_OK); break;
	}
	refresh_tools ();
	after_edit ();
}
// The right button on the board: the menu of what is under it.
static void board_context (int vx, int vy)
{
	dg::Pt p = to_page (vx, vy);
	dg::text_end (g_ed);
	dg::Shape *s = dg::hit_shape (g_ed, p);
	dg::Link *l = s ? 0 : dg::hit_link (g_ed, p);
	if (s && !dg::is_sel (g_ed, s->id)) { g_ed.sel = { s->id }; g_ed.selLink.clear (); }
	if (l) { g_ed.sel.clear (); g_ed.selLink = l->id; }
	ui_view_dirty (g_view); refresh_props ();
	static const char SHAPE[] = "Couper\0Copier\0Coller\0Dupliquer\0-\0Modifier le texte\0-\0Premier plan\0Arri\xC3\xA8re-plan\0-\0Organigramme depuis cette forme\0-\0Supprimer\0";
	static const char LINK[] = "Lien coud\xC3\xA9\0Lien droit\0Lien courbe\0-\0Modifier l'\xC3\xA9tiquette\0-\0Supprimer\0";
	static const char NONE_[] = "Coller\0-\0Nouvelle page\0Toute la page\0";
	const char *items = s ? SHAPE : l ? LINK : NONE_;
	char t[600]; int n = 0;
	for (const char *q = items; *q; q += strlen (q) + 1) { const char *tr = TR (q); size_t k = strlen (tr); memcpy (t + n, tr, k + 1); n += (int) k + 1; }
	t[n] = 0;
	long k = ui_popup_local (vx + g_vx, vy + g_vy, (long) t, 260);
	if (s) switch (k) { case 0: command (M_CUT); break; case 1: command (M_COPY); break; case 2: command (M_PASTE); break; case 3: command (M_DUP); break;
	                    case 5: dg::text_begin (g_ed, s->id, false); break; case 7: command ((long) M_AR + (long) AR_FRONT); break; case 8: command ((long) M_AR + (long) AR_BACK); break;
	                    case 10: command (M_TREE); break; case 12: command (M_DELETE); break; }
	else if (l) switch (k)
	{
	case 0: case 1: case 2: dg::ed_commit (g_ed); if (dg::Link *x = page ().link (g_ed.selLink)) x->route = (int) k; dg::route_all (page ()); break;
	case 4: dg::text_begin (g_ed, l->id, true); break;
	case 6: command (M_DELETE); break;
	}
	else switch (k) { case 0: command (M_PASTE); break; case 2: command (M_NEWPAGE); break; case 3: command (M_ZOOMFIT); break; }
	after_edit ();
}

static void on_widget (long w, long code)
{
	if (w == g_view && code == UN_CONTEXT) { board_context ((int) ui_ev_field (&ui, EV_X) - g_vx, (int) ui_ev_field (&ui, EV_Y) - g_vy); return; }
	if (w == g_tabs && code == UN_CHANGE) { g_tab = (int) ui_w_get_value (g_tabs); layout_window ((int) ui.w, (int) ui.h); return; }
	if (code == UN_CHANGE || code == UN_ACTIVATE)
		for (const long *p : PROP_ALL) if (w == *p && w != p_head) { prop_changed (w); return; }
	if (code != UN_ACTIVATE) return;
	if (w == g_bLib) command (M_LIBPANE);
	else if (w == g_bUndo) command (M_UNDO);
	else if (w == g_bRedo) command (M_REDO);
	else if (w == b_cut) command (M_CUT);
	else if (w == b_copy) command (M_COPY);
	else if (w == b_paste) command (M_PASTE);
	else if (w == b_select) command (M_SELECT);
	else if (w == b_link) command (M_LINK);
	else if (w == b_text) command (M_TEXT);
	else if (w == b_rect || w == b_round || w == b_ellipse || w == b_diamond)
	{
		dg::text_end (g_ed);
		g_ed.tool = dg::T_SHAPE; g_ed.shapeType = w == b_rect ? "basic.rect" : w == b_round ? "basic.rounded" : w == b_ellipse ? "basic.ellipse" : "flow.decision";
		g_libSel = -1; for (int i = 0; i < dg::NKINDS; i++) if (g_ed.shapeType == dg::KINDS[i].id) g_libSel = i;
		ui_view_dirty (g_lib);
	}
	else if (w == b_newPage) command (M_NEWPAGE);
	else if (w == b_container) command (M_CONTAINER);
	else if (w == b_tree) command (M_TREE);
	else if (w == b_layers) command (M_LAYERS);
	else if (w == b_zoomIn) command (M_ZOOMIN);
	else if (w == b_zoomOut) command (M_ZOOMOUT);
	else if (w == b_zoomFit) command (M_ZOOMFIT);
	else if (w == b_grid) command (M_GRID);
	else
	{
		for (int i = 0; i < 6; i++) if (w == b_quick[i]) { cmd_quick (i); return; }
		for (int i = 0; i < 10; i++) if (w == b_al[i]) { command ((long) M_AR + i); return; }
	}
	ui_w_focus (g_view);
}

static void build_window ()
{
	ui_menu ((long) MENUS);
	g_bLib = ui_pushbutton (0, 0, 32, 32, (long) "\xE2\x98\xB0", UB_GHOST); ui_w_tip (g_bLib, (long) TR ("Montrer ou cacher les formes"));
	g_bUndo = ui_pushbutton (0, 0, 32, 32, (long) "\xE2\x86\xB6", UB_GHOST); ui_w_tip (g_bUndo, (long) TR ("Annuler (Ctrl+Z)"));
	g_bRedo = ui_pushbutton (0, 0, 32, 32, (long) "\xE2\x86\xB7", UB_GHOST); ui_w_tip (g_bRedo, (long) TR ("R\xC3\xA9tablir (Ctrl+Y)"));
	g_title = ui_label (0, 0, 10, 24, (long) "", 0);
	g_tabs = ui_segmented (0, 0, 300, 32, (long) TR ("Accueil|Insertion|Disposition|Affichage"));
	g_saved = ui_label (0, 0, 110, 24, (long) TR ("Enregistr\xC3\xA9"), ULB_DIM | ULB_RIGHT);
	build_tools ();
	g_lib = ui_view (0, 0, 10, 10, 0);
	ui_view_on (g_lib, (long) lib_paint, (long) lib_mouse, 0, (long) lib_wheel);
	g_view = ui_view (0, 0, 10, 10, UVW_FOCUS);
	ui_view_on (g_view, (long) board_paint, (long) board_mouse, (long) board_key, (long) board_wheel);
	g_pagesBar = ui_view (0, 0, 10, PAGES_H, 0);
	ui_view_on (g_pagesBar, (long) pages_paint, (long) pages_mouse, 0, 0);
	props_build ();
}

int main (int argc, char **argv)
{
	if (!uikit_open (&ui) || !archivekit_kit_open ()) return 1;
	char dict[96];
	snprintf (dict, sizeof dict, "/apps/%s.app/lang-%s.txt", APP, (const char *) ui_lang ());
	ui_tr_load ((long) dict);
	s_jet = (const unsigned *) ui_tokens ();
	long scr[4] = { 1024, 768, 0, 0 };
	ui_screen ((long) scr);
	int sw = (int) scr[0], sh = (int) (scr[1] - scr[2] - scr[3]);
	int w = sw <= 1280 ? sw - 40 : wmin (sw - 120, 1600), h = sw <= 1280 ? sh - 40 : wmin (sh - 80, 1000);
	if (ui_window_ex (-1, -1, w, h, (long) "Diagram", WF_RESIZABLE) <= 0) return 1;
	if (sw <= 1280) ui_maximize ();
	ui_min_size (640, 420);
	ui_on_resize ((long) on_resize, 0);
	new_doc ();
	bool embed = argc > 2 && !strcmp (argv[1], "--embed");		// (a diagram of a Folio page: its file only; not the last one)
	if (embed) { g_embed = true; if (!load (argv[2])) ui_message ((long) "Diagram", (long) TR ("Ce fichier n'est pas un diagramme."), UM_OK); }
	else if (argc > 1 && argv[1][0]) { if (!load (argv[1])) ui_message ((long) "Diagram", (long) TR ("Ce fichier n'est pas un diagramme."), UM_OK); }
	else															// (the last one, as it was left)
	{
		int n = 0;
		char *last = read_file ((docs_dir () + "/.last").c_str (), &n);
		if (last) { std::string p (last, (size_t) n); delete[] last; if (file_exists (p)) load (p); }
	}
	build_window ();
	g_narrow = ui.w < 900;
	if (g_narrow) g_libShown = false;
	layout_window ((int) ui.w, (int) ui.h);
	zoom_fit ();
	refresh_title (); refresh_tools (); refresh_props ();
	ui_w_focus (g_view);
	for (;;)
	{
		long t = ui_event (50);
		if (t == WEV_CLOSE) break;
		if (t == WEV_MENU) command (ui_ev_field (&ui, EV_CODE));
		else if (t > 0)
		{
			long code = 0, taken = 0;
			long wid = uikit_w_event (&code, &taken);
			if (code) on_widget (wid, code);
			if (t == WEV_KEY && ui_ev_field (&ui, EV_KIND) && !taken)
			{
				long id = ui_menu_key (0);
				if (id >= 0) command (id);
			}
		}
		unsigned now = ticks ();
		if (!g_ed.editId.empty () && now - g_blinkAt >= 53) { g_caretOn = !g_caretOn; g_blinkAt = now; ui_view_dirty (g_view); }
		if (g_dirty && now - g_changedAt >= 100 && g_ed.mode == dg::EM_NONE) save ();
		ui_view_flush ();
	}
	dg::text_end (g_ed);
	if (g_dirty) save ();
	return 0;
}
