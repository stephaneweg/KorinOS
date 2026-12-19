//
// ribbon.h -- the ribbon of Korin OS's office suite (Letters, Sheet, Slides, Base), drawn as Microsoft 365 draws its
// own (demande de l'utilisateur du 17/12/2026 : « des rubans qui ressemblent vraiment à ceux d'Office, avec la même
// disposition ») : docs/RUBAN.md.
//
//   the title bar    the Quick Access Toolbar (Save, Undo, Redo), the document's name, the search box « Rechercher »
//                    (a command by its name, Alt+Q), the window's buttons (the frame's, top right: kept free)
//   the tabs         File first (the Backstage), then the app's tabs; contextual tabs (a table, a picture) in the
//                    accent, shown while their object is chosen; the tab chosen underlined in the accent
//   the ribbon       a raised panel: groups side by side, their name under them, a separator between them, the
//                    dialog box launcher at the bottom right of a group; in a group, large buttons (an icon of 32 and
//                    their name under it, on one or two lines, ▾ for a menu), small buttons three to a column (an
//                    icon of 16 and their name), icon buttons in rows (B, I, U...), UIKit widgets (the fonts' list,
//                    the size), galleries (the styles); the chevron at the bottom right hides it (Ctrl+F1)
//
// A window too narrow for the tab shrinks its groups from the right, as Office does: large buttons become small ones,
// small ones lose their names, then the group becomes one button whose menu has its commands. A window too low (or
// Ctrl+F1, a double click on a tab) keeps the tabs only; a click on a tab brings the ribbon back.
//
// The whole thing is one ui_view (and the search box): its widgets (lists, colour buttons) are the app's, made
// AFTER create () (the latest widget wins a click) and given to it by widget (): they become the view's children,
// placed, shown and hidden here. The colours are UIKit's tokens (TJ_*), never constants.
//
// Use, in the app's loop:
//     static rb::Ribbon g_rib;
//     g_rib.create (&ui, "Letters");  ...  tabs, groups, items  ...  g_rib.place (ui.w);
//     long w = uikit_w_event (&code, &taken);
//     int id = g_rib.event (w, code);         // a command (the app's menu ids), or 0
//     if (id > 0) command (id);
//     if (press && !taken && g_rib.key (hid, mods)) ...   // Ctrl+F1, Alt+Q
// The command ids are the app's own (its menus'); they must be > 0 and < RB_FIRST.
//
#ifndef _korin_ribbon_h
#define _korin_ribbon_h

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <string>
#include <vector>
#include <uikit.h>

namespace rb {

static inline const char *rtr (const char *s) { return s ? (const char *) ui_tr ((long) s) : ""; }

// The items' flags.
enum { F_TOGGLE = 1,		// its state shows (set_on)
       F_MENU = 2,		// the whole button opens its menu
       F_SPLIT = 4,		// the button does its command, its arrow opens its menu
       F_COLOR = 8,		// a bar of its colour under the icon (set_color): text colour, highlight, fill
       F_ACCENT = 16,		// the icon in the accent
       F_BOLD = 32, F_ITALIC = 64, F_UNDER = 128, F_STRIKE = 256,	// a text icon (B, I, U, S) in its style
       F_WIDE = 512 };		// a menu entry kept out of the search (internal ones)

// The ids the ribbon gives back itself.
enum { RB_FIRST = 30000,
       RB_RECENT = 30001,	// a file of the Backstage's recent list: recent_pick ()
       RB_BACK = 30002 };	// the Backstage closed without a choice

enum { K_LARGE, K_SMALL, K_ICON, K_WIDGET, K_GALLERY };

struct MenuEntry { int id; std::string label; };
struct GalEntry { std::string name, sample; long font; int px; unsigned ink; unsigned sw[4]; int nsw; };

struct Item
{
	int kind = K_SMALL, id = 0, fl = 0, sec = 0, row = 0;
	std::string glyph, label, tip;
	std::vector<MenuEntry> menu;
	bool on = false, off = false;
	unsigned color = 0;
	long widget = 0; int ww = 0, minw = 0, menuId = 0;	// (a widget: its width, narrowest, the command in a menu)
	std::vector<GalEntry> gal; int galW = 64, galCols = 5, galTop = 0, galSel = -1;
	// placed (in the view)
	bool vis = false; int x = 0, y = 0, w = 0, h = 0, mode = K_SMALL, cols = 0;
};
struct Section { int rows; };					// 0: columns of three small items, large ones; 2, 3: rows
struct Group { std::string name, glyph; int launch = 0; std::vector<Section> secs; std::vector<int> items; int level = 0, x = 0, w = 0; };
struct Tab { std::string name; bool context = false, shown = true; std::vector<int> groups; int x = 0, w = 0; };
struct Page { std::string name, glyph, heading, info; int id = 0, kind = 0; struct Card { int id; std::string glyph, title, desc; }; std::vector<Card> cards; };
enum { PG_COMMAND, PG_CARDS, PG_RECENT, PG_INFO, PG_SEP };

// What the pointer is over.
enum { H_NONE, H_TAB, H_ITEM, H_ARROW, H_LAUNCH, H_GROUP, H_GAL, H_GALUP, H_GALDOWN, H_GALMORE, H_QAT, H_CHEVRON, H_FILE };
struct Hit { int t = H_NONE, a = -1, b = -1; bool operator== (const Hit &o) const { return t == o.t && a == o.a && b == o.b; } };

class Ribbon;
static Ribbon *s_ribbons[4];

class Ribbon
{
public:
	// ---- making it ---------------------------------------------------------------------------------------------
	void create (struct ui_vars *v, const char *app)
	{
		uv = v; m_app = app ? app : "";
		tok = (const unsigned *) ui_tokens ();
		metrics ();
		view = ui_view (0, 0, 100, height (), 0);
		ui_view_on (view, (long) s_paint, (long) s_mouse, 0, 0);
		for (int i = 0; i < 4; i++) if (!s_ribbons[i]) { s_ribbons[i] = this; break; }
		search = ui_textbox (0, 0, 10, 10, 0);
		ui_w_set_parent (search, view);
		ui_textbox_hint (search, (long) rtr ("Search (Alt+Q)"));
		ui_w_tip (search, (long) rtr ("Find a command by its name"));
	}
	// The Quick Access Toolbar's buttons (left of the title).
	void qat (int id, const char *glyph, const char *tip) { Item it; it.kind = K_ICON; it.id = id; it.glyph = glyph; it.tip = tip ? tip : ""; m_qat.push_back (it); }
	int tab (const char *name, bool context = false)
	{
		Tab t; t.name = name; t.context = context; t.shown = !context;
		m_tabs.push_back (t);
		if (m_cur < 0 && !context) m_cur = (int) m_tabs.size () - 1;
		return (int) m_tabs.size () - 1;
	}
	// A group of the last tab: its name, the glyph of its button when the window is too narrow, its launcher.
	void group (const char *name, const char *glyph = 0, int launch = 0)
	{
		Group g; g.name = name; g.glyph = glyph ? glyph : ""; g.launch = launch;
		g.secs.push_back ({ 0 });
		m_groups.push_back (g);
		m_tabs.back ().groups.push_back ((int) m_groups.size () - 1);
	}
	// A new part of the group: rows (2 or 3: icon buttons and widgets side by side), or columns (0).
	void rows (int n) { Group &g = m_groups.back (); if (g.items.empty () && g.secs.size () == 1) g.secs[0].rows = n; else g.secs.push_back ({ n }); m_row = 0; }
	void cols () { rows (0); }
	void next_row () { m_row++; }
	Item &large (int id, const char *glyph, const char *label, const char *tip = 0, int fl = 0) { return add (K_LARGE, id, glyph, label, tip, fl); }
	Item &small (int id, const char *glyph, const char *label, const char *tip = 0, int fl = 0) { return add (K_SMALL, id, glyph, label, tip, fl); }
	Item &icon (int id, const char *glyph, const char *label, const char *tip = 0, int fl = 0) { return add (K_ICON, id, glyph, label, tip, fl); }
	// An app's widget (made after create ()), in a part of rows; menuId: its command when the group is a menu.
	Item &widget (long w, int width, int minWidth, const char *label, int menuId = 0)
	{
		Item &it = add (K_WIDGET, menuId, "", label, 0, 0);
		it.widget = w; it.ww = width; it.minw = minWidth ? minWidth : width; it.menuId = menuId;
		ui_w_set_parent (w, view);
		ui_w_show (w, 0);
		return it;
	}
	Item &gallery (int id, const char *label, int entryW, int cols)
	{
		Item &it = add (K_GALLERY, id, "", label, 0, 0);
		it.galW = entryW; it.galCols = cols;
		return it;
	}
	void gal_add (Item &it, const char *name, const char *sample, long font, int px, unsigned ink = 0xFF000000)
	{
		GalEntry e; e.name = name; e.sample = sample ? sample : ""; e.font = font; e.px = px; e.ink = ink; e.nsw = 0;
		it.gal.push_back (e);
	}
	void gal_swatches (Item &it, int entry, const unsigned *c, int n) { GalEntry &e = it.gal[(size_t) entry]; e.nsw = n > 4 ? 4 : n; for (int i = 0; i < e.nsw; i++) e.sw[i] = c[i]; }
	void menu (Item &it, int id, const char *label) { it.menu.push_back ({ id, label ? label : "" }); }
	void sep (Item &it) { it.menu.push_back ({ 0, "-" }); }

	// The Backstage (File): its pages, top to bottom.
	void file_command (const char *name, const char *glyph, int id) { Page p; p.name = name; p.glyph = glyph ? glyph : ""; p.id = id; p.kind = PG_COMMAND; m_pages.push_back (p); }
	void file_page (const char *name, const char *glyph, const char *heading) { Page p; p.name = name; p.glyph = glyph ? glyph : ""; p.heading = heading; p.kind = PG_CARDS; m_pages.push_back (p); }
	void file_recent (const char *name, const char *glyph, const char *heading) { file_page (name, glyph, heading); m_pages.back ().kind = PG_RECENT; }
	void file_info (const char *name, const char *glyph, const char *heading) { file_page (name, glyph, heading); m_pages.back ().kind = PG_INFO; }
	void file_card (int id, const char *glyph, const char *title, const char *desc) { m_pages.back ().cards.push_back ({ id, glyph ? glyph : "", title, desc ? desc : "" }); }
	void file_sep () { Page p; p.kind = PG_SEP; m_pages.push_back (p); }
	// The Informations page's text (lines: "\n"), set before it is shown (the app's on_file hook, or any time).
	void set_info (const std::string &s) { for (Page &p : m_pages) if (p.kind == PG_INFO) p.info = s; }
	void (*on_file) () = 0;					// (called before the Backstage shows: set_info...)
	void (*on_layout) () = 0;				// (the ribbon's height changed: the app places its parts again)

	// The recent files (a text file of paths, the newest first).
	void recent_file (const char *path) { m_recentPath = path; recent_load (); }
	void recent_add (const char *path)
	{
		if (!path || !*path) return;
		recent_load ();
		for (size_t i = 0; i < m_recent.size (); i++) if (m_recent[i] == path) { m_recent.erase (m_recent.begin () + (long) i); break; }
		m_recent.insert (m_recent.begin (), path);
		if (m_recent.size () > 12) m_recent.resize (12);
		if (m_recentPath.empty ()) return;
		std::string t; for (const std::string &s : m_recent) t += s + "\n";
		int fd = open (m_recentPath.c_str (), O_WRONLY | O_CREAT | O_TRUNC, 0644);
		if (fd >= 0) { if (write (fd, t.data (), t.size ())) {} close (fd); }
	}
	const char *recent_pick () const { return m_pick.c_str (); }

	// ---- its state -----------------------------------------------------------------------------------------------
	int height () const { return TITLE_H + TABS_H + (collapsed () ? 0 : BODY_H); }
	bool collapsed () const { return m_collapsed || m_low; }
	void place (int w, int windowH = 0)
	{
		int h0 = height ();
		m_w = w;
		bool low = windowH > 0 && windowH < 470;
		if (low != m_low) { m_low = low; if (!low) m_peek = false; }
		if (m_peek) m_low = false;
		ui_w_move (view, 0, 0, w, height ());
		arrange ();
		ui_view_dirty (view);
		if (height () != h0 && on_layout && m_placed) on_layout ();
		m_placed = true;
	}
	void set_title (const char *t) { if (m_title != t) { m_title = t; ui_view_dirty (view); } }
	void select (int tab)
	{
		if (tab < 0 || tab >= (int) m_tabs.size () || !m_tabs[(size_t) tab].shown || tab == m_cur) return;
		m_cur = tab; arrange (); ui_view_dirty (view);
	}
	int current () const { return m_cur; }
	// A contextual tab shown or hidden (show: it is chosen, as Office does the first time).
	void show_tab (int tab, bool show, bool choose = false)
	{
		Tab &t = m_tabs[(size_t) tab];
		if (t.shown == show) return;
		t.shown = show;
		if (show && choose) m_cur = tab;
		if (!show && m_cur == tab) m_cur = m_back >= 0 && m_back < (int) m_tabs.size () && m_tabs[(size_t) m_back].shown ? m_back : first_tab ();
		if (show && !choose) m_back = m_cur;
		arrange (); ui_view_dirty (view);
	}
	void set_on (int id, bool on) { for (Item &it : m_items) if (it.id == id && it.on != on) { it.on = on; if (it.vis) ui_view_dirty (view); } for (Item &it : m_qat) if (it.id == id) it.on = on; }
	void set_enabled (int id, bool en)
	{
		for (Item &it : m_items) if (it.id == id && it.off == en) { it.off = !en; if (it.widget) ui_w_enable (it.widget, en); if (it.vis) ui_view_dirty (view); }
		for (Item &it : m_qat) if (it.id == id && it.off == en) { it.off = !en; ui_view_dirty (view); }
	}
	void set_color (int id, unsigned c) { for (Item &it : m_items) if (it.id == id && (it.fl & F_COLOR) && it.color != c) { it.color = c; if (it.vis) ui_view_dirty (view); } }
	void set_label (int id, const char *l) { for (Item &it : m_items) if (it.id == id && it.label != l) { it.label = l; arrange (); ui_view_dirty (view); } }
	void set_gallery (int id, int sel) { for (Item &it : m_items) if (it.kind == K_GALLERY && it.id == id && it.galSel != sel) { it.galSel = sel; if (it.vis) ui_view_dirty (view); } }
	int gallery_pick () const { return m_galPick; }
	Item *item (int id) { for (Item &it : m_items) if (it.id == id) return &it; return 0; }
	void toggle_collapse () { m_collapsed = !m_collapsed; m_peek = false; if (!m_collapsed && m_low) m_peek = true; relayout (); }

	// ---- events ------------------------------------------------------------------------------------------------
	// A widget's news -> the command to do (the app's id, RB_RECENT), 0: nothing (not the ribbon's, or done here).
	int event (long w, long code)
	{
		if (w == search && code == UN_ACTIVATE) return find ();
		if (w != view || code != UN_ACTIVATE) return 0;
		Hit h = m_fire; m_fire = Hit ();
		return fire (h);
	}
	// A key no widget took: Ctrl+F1 (hide the ribbon), Alt+Q (the search box). -> true: taken.
	bool key (int hid, int mods)
	{
		if (hid == 0x3A && (mods & 0x11)) { toggle_collapse (); return true; }
		if (hid == 0x14 && (mods & 0x44)) { ui_w_focus (search); return true; }
		return false;
	}
	long handle () const { return view; }
	long search_box () const { return search; }

	// ---- the drawing -----------------------------------------------------------------------------------------------
	static long s_paint (long v, long w, long h) { Ribbon *r = of (v); if (r) r->paint ((int) w, (int) h); return 0; }
	static long s_mouse (long v, long kind, long x, long y, long info) { Ribbon *r = of (v); return r ? r->mouse ((int) kind, (int) x, (int) y, info) : 0; }

private:
	struct ui_vars *uv = 0;
	const unsigned *tok = 0;
	long view = 0, search = 0;
	std::string m_app, m_title, m_recentPath, m_pick;
	std::vector<Item> m_items, m_qat;
	std::vector<Group> m_groups;
	std::vector<Tab> m_tabs;
	std::vector<Page> m_pages;
	std::vector<std::string> m_recent;
	int m_cur = -1, m_back = -1, m_row = 0, m_w = 800, m_galPick = -1;
	bool m_collapsed = false, m_low = false, m_peek = false, m_placed = false;
	Hit m_hot, m_down, m_fire;
	int m_fileX = 0, m_fileW = 0, m_qatEnd = 0;
	// the sizes (metrics ())
	int TITLE_H = 34, TABS_H = 30, BODY_H = 100, SM = 24, CH = 72, LBL = 18, PX = 13, PXS = 12, CTL = 30;

	static Ribbon *of (long v) { for (Ribbon *r : s_ribbons) if (r && r->view == v) return r; return 0; }
	unsigned J (int t) const { return tok[t / 4] & 0xFFFFFF; }
	long font () const { return (long) ui_font_get (UFN_SANS); }
	long fontb () const { return (long) ui_font_get (UFN_BOLD); }
	int first_tab () const { for (size_t i = 0; i < m_tabs.size (); i++) if (m_tabs[i].shown) return (int) i; return 0; }
	int tw (const char *s, int px, long f = 0) const { return (int) ui_text_width ((long) s, px, f ? f : font ()); }
	void metrics ()
	{
		CTL = (int) ui_metric (UMT_CTL);
		PX = (int) ui_metric (UMT_PX); if (PX < 11) PX = 13;
		PXS = (int) ui_metric (UMT_SMALL); if (PXS < 10 || PXS > PX) PXS = PX - 1;
		SM = CTL * 3 / 4; if (SM < 24) SM = 24;
		CH = 3 * SM; if (CH < 2 * CTL + 8) CH = 2 * CTL + 8;
		LBL = PXS + 7;
		TITLE_H = 34; TABS_H = PX + 17;
		BODY_H = 4 + 4 + CH + 2 + LBL + 4;
	}
	void relayout () { int w = m_w; place (w); if (on_layout) on_layout (); }
	Item &add (int kind, int id, const char *glyph, const char *label, const char *tip, int fl)
	{
		Item it; it.kind = kind; it.id = id; it.glyph = glyph ? glyph : ""; it.label = label ? label : ""; it.tip = tip ? tip : ""; it.fl = fl;
		Group &g = m_groups.back ();
		it.sec = (int) g.secs.size () - 1; it.row = m_row;
		m_items.push_back (it);
		g.items.push_back ((int) m_items.size () - 1);
		return m_items.back ();
	}
	void recent_load ()
	{
		m_recent.clear ();
		if (m_recentPath.empty ()) return;
		int fd = open (m_recentPath.c_str (), O_RDONLY);
		if (fd < 0) return;
		char b[4096]; int n = (int) read (fd, b, sizeof b - 1); close (fd);
		if (n <= 0) return;
		b[n] = 0;
		for (char *p = b; *p; )
		{
			char *e = strchr (p, '\n'); if (e) *e = 0;
			if (*p && access (p, F_OK) == 0) m_recent.push_back (p);
			if (!e) break;
			p = e + 1;
		}
	}

	// ---- layout -------------------------------------------------------------------------------------------------
	// A label on two lines (a large button's): cut at the space nearest the middle when it is wide.
	void split2 (const std::string &s, std::string &a, std::string &b) const
	{
		a = s; b.clear ();
		if (tw (s.c_str (), PX) <= 64) return;
		size_t best = std::string::npos; int bd = 1 << 30;
		for (size_t i = 0; i < s.size (); i++)
			if (s[i] == ' ') { int d = abs ((int) i - (int) s.size () / 2); if (d < bd) { bd = d; best = i; } }
		if (best == std::string::npos) return;
		a = s.substr (0, best); b = s.substr (best + 1);
	}
	bool has_menu (const Item &it) const { return (it.fl & (F_MENU | F_SPLIT)) && !it.menu.empty (); }
	int large_w (const Item &it) const
	{
		std::string a, b; split2 (rtr (it.label.c_str ()), a, b);
		int w = tw (a.c_str (), PX), w2 = tw (b.c_str (), PX) + (has_menu (it) ? 12 : 0);
		if (w2 > w) w = w2;
		if (w < 36) w = 36;
		return w + 10;
	}
	int small_w (const Item &it, bool label) const
	{
		int w = SM;
		if (label && !it.label.empty ()) w = 6 + iconSide () + 6 + tw (rtr (it.label.c_str ()), PX) + 8;
		else if (text_icon (it.glyph) && !it.glyph.empty ())		// (a text of several letters: its width)
		{
			int t = tw (it.glyph.c_str (), text_px (it, it.glyph, iconSide ()), text_font (it)) + 10;
			if (t > w) w = t;
		}
		if (has_menu (it)) w += 12;
		return w;
	}
	int iconSide () const { return SM >= 28 ? 20 : 16; }
	bool text_icon (const std::string &g) const { return g.compare (0, 6, "glyph-") != 0; }
	// A text icon's font and size: B, I, U in their style; three letters and more (abc, .00, 000) smaller.
	long text_font (const Item &it) const
	{
		return it.fl & F_BOLD ? (it.fl & F_ITALIC ? ui_font_get (UFN_BOLDITALIC) : fontb ()) : it.fl & F_ITALIC ? ui_font_get (UFN_ITALIC) : font ();
	}
	static int chars (const std::string &g) { int n = 0; for (unsigned char c : g) if ((c & 0xC0) != 0x80) n++; return n; }
	int text_px (const Item &it, const std::string &g, int side) const
	{
		int px = side <= 20 ? side - 2 : side * 3 / 4;
		if (it.fl & F_BOLD) px = side <= 20 ? side - 3 : px;
		if (chars (g) >= 3) px = px * 3 / 4;
		return px;
	}
	// A group at a level: 0 whole, 1 its large buttons small, 2 its small buttons without names, 3 one button. Places
	// its items from x0 when commit (top: the panel's inside) -> its width.
	int arrange_group (Group &g, int level, int x0, int top, bool commit)
	{
		if (level >= 3)
		{
			if (commit) for (int k : g.items) m_items[(size_t) k].vis = false;
			Item tmp; tmp.label = g.name; tmp.fl = F_MENU; tmp.menu.push_back ({ 1, "" });
			int w = large_w (tmp);
			return w + 8;
		}
		int x = x0 + 4;
		for (int s = 0; s < (int) g.secs.size (); s++)
		{
			int rowsN = g.secs[(size_t) s].rows, sx = x, sw = 0;
			if (rowsN == 0)
			{
				std::vector<int> stack;
				int stackW = 0;
				auto flush = [&] () {
					if (stack.empty ()) return;
					if (commit) for (int j : stack) m_items[(size_t) j].w = stackW;
					x += stackW + 2; stack.clear (); stackW = 0;
				};
				for (int k : g.items)
				{
					Item &it = m_items[(size_t) k];
					if (it.sec != s) continue;
					if (it.kind == K_GALLERY)
					{
						flush ();
						int cols = level == 0 ? it.galCols : level == 1 ? (it.galCols + 1) / 2 : 1;
						if (cols < 1) cols = 1;
						int w = cols * (it.galW + 2) + 18;
						if (commit) { it.vis = true; it.mode = K_GALLERY; it.cols = cols; it.x = x; it.y = top; it.w = w; it.h = CH; }
						x += w + 2;
						continue;
					}
					if (it.kind == K_LARGE && level == 0)
					{
						flush ();
						int w = large_w (it);
						if (commit) { it.vis = true; it.mode = K_LARGE; it.x = x; it.y = top; it.w = w; it.h = CH; }
						x += w + 2;
						continue;
					}
					bool label = it.kind != K_ICON && level < 2;
					int w = it.kind == K_WIDGET ? (level >= 2 ? it.minw : it.ww) : small_w (it, label);
					if (commit)
					{
						it.vis = true; it.mode = it.kind == K_WIDGET ? K_WIDGET : label ? K_SMALL : K_ICON;
						it.x = x; it.y = top + (int) stack.size () * SM; it.w = w; it.h = SM;
					}
					stack.push_back (k);
					if (w > stackW) stackW = w;
					if (stack.size () == 3) flush ();
				}
				flush ();
				sw = x - sx - 2;
			}
			else
			{
				int rh = CH / rowsN;
				for (int r = 0; r < rowsN; r++)
				{
					int rx = sx;
					for (int k : g.items)
					{
						Item &it = m_items[(size_t) k];
						if (it.sec != s || it.row != r) continue;
						bool label = it.kind == K_SMALL && level < 2;
						int w, h;
						if (it.kind == K_WIDGET) { w = level >= 2 ? it.minw : it.ww; h = CTL < rh - 2 ? CTL : rh - 2; }
						else { w = small_w (it, label); h = SM; }
						if (commit) { it.vis = true; it.mode = it.kind == K_WIDGET ? K_WIDGET : label ? K_SMALL : K_ICON; it.x = rx; it.y = top + r * rh + (rh - h) / 2; it.w = w; it.h = h; }
						rx += w + (it.kind == K_WIDGET ? 4 : 1);
					}
					if (rx - sx > sw) sw = rx - sx;
				}
				x = sx + sw + 2;
			}
			if (s + 1 < (int) g.secs.size ()) x += 6;
		}
		int w = x - x0 - 2 + 4;
		int lw = tw (rtr (g.name.c_str ()), PXS) + (g.launch ? 18 : 0) + 12;
		if (lw > w)
		{
			if (commit) { int dx = (lw - w) / 2; for (int k : g.items) m_items[(size_t) k].x += dx; }
			w = lw;
		}
		return w;
	}
	void arrange ()
	{
		for (Item &it : m_items) it.vis = false;
		// the tabs
		int x = 8;
		for (size_t i = 0; i < m_tabs.size (); i++) { Tab &t = m_tabs[i]; t.w = t.shown ? tw (rtr (t.name.c_str ()), PX) + 24 : 0; }
		m_fileW = tw (rtr ("File"), PX) + 24; m_fileX = x; x += m_fileW;
		for (Tab &t : m_tabs) { t.x = x; x += t.w; }
		// the groups of the tab
		if (m_cur >= 0 && m_cur < (int) m_tabs.size () && !collapsed ())
		{
			Tab &t = m_tabs[(size_t) m_cur];
			int avail = m_w - 8 - 30, top = TITLE_H + TABS_H + 4 + 4;
			std::vector<int> wid;
			for (int gi : t.groups) { m_groups[(size_t) gi].level = 0; }
			auto total = [&] () { int s = 0; for (int gi : t.groups) s += arrange_group (m_groups[(size_t) gi], m_groups[(size_t) gi].level, 0, top, false) + 1; return s; };
			for (int lv = 1; lv <= 3 && total () > avail; lv++)
				for (int i = (int) t.groups.size () - 1; i >= 0 && total () > avail; i--) m_groups[(size_t) t.groups[(size_t) i]].level = lv;
			int gx = 8;
			for (int gi : t.groups)
			{
				Group &g = m_groups[(size_t) gi];
				g.x = gx; g.w = arrange_group (g, g.level, gx, top, true);
				gx += g.w + 1;
			}
		}
		// the widgets: shown in place, else hidden
		for (Item &it : m_items)
			if (it.kind == K_WIDGET)
			{
				if (it.vis) ui_w_move (it.widget, it.x, it.y, it.w, it.h);
				ui_w_show (it.widget, it.vis);
			}
		// the title bar: the QAT, the search box in the middle (when it fits)
		int qx = 8;
		for (Item &q : m_qat) { q.vis = true; q.x = qx; q.y = (TITLE_H - 28) / 2 + 1; q.w = 30; q.h = 28; qx += 31; }
		m_qatEnd = qx;
		int sw = m_w >= 1100 ? 320 : m_w >= 900 ? 240 : 0;
		int sx = (m_w - sw) / 2, sh = CTL < 28 ? CTL : 28;
		if (sw && sx < m_qatEnd + 140) sw = 0;
		if (sw) ui_w_move (search, sx, (TITLE_H - sh) / 2 + 1, sw, sh);
		ui_w_show (search, sw > 0);
		m_searchX = sw ? sx : m_w;
	}
	int m_searchX = 0;

	// ---- drawing -------------------------------------------------------------------------------------------------
	void text (const char *s, int x, int y, int h, unsigned c, int px, long f = 0) const
	{
		ui_text ((long) s, x, y + h / 2 + px * 37 / 100, c, px, f ? f : font (), 0);
	}
	void text_c (const char *s, int x, int y, int w, int h, unsigned c, int px, long f = 0) const
	{
		int t = tw (s, px, f);
		text (s, x + (w - t) / 2, y, h, c, px, f);
	}
	void box (int x, int y, int w, int h, int r, unsigned fill, unsigned edge) const
	{
		ui_rbox (x, y, w, h, r, edge, edge);
		ui_rbox (x + 1, y + 1, w - 2, h - 2, r > 0 ? r - 1 : 0, fill, fill);
	}
	void chevron (int cx, int cy, unsigned c, bool up = false) const
	{
		for (int i = 0; i < 4; i++) ui_fill (cx - 3 + i, up ? cy + 1 - i : cy - 1 + i, 7 - 2 * i, 1, c);
	}
	// An icon: a glyph of tools/icons ("glyph-tb-x", or "glyph-tb-x|glyph-tb-x-a": the second in the accent), or text.
	void glyph (const Item &it, const std::string &g, int x, int y, int side, unsigned ink) const
	{
		if (g.empty ()) return;
		unsigned acc = (it.fl & F_ACCENT) || it.on ? J (TJ_ACCENT) : ink;
		if (it.off) acc = ink;
		if (!text_icon (g))
		{
			char a[48], b[48];
			size_t bar = g.find ('|');
			snprintf (a, sizeof a, "%s", g.substr (0, bar).c_str ());
			ui_glyph ((long) a, x, y, side, (it.fl & F_ACCENT) && bar == std::string::npos ? acc : ink);
			if (bar != std::string::npos) { snprintf (b, sizeof b, "%s", g.substr (bar + 1).c_str ()); ui_glyph ((long) b, x, y, side, it.off ? ink : J (TJ_ACCENT)); }
		}
		else
		{
			long f = text_font (it);
			int px = text_px (it, g, side);
			int t = tw (g.c_str (), px, f);
			int tx = x + (side - t) / 2, base = y + side / 2 + px * 37 / 100;
			ui_text ((long) g.c_str (), tx, base, (it.fl & F_ACCENT) ? acc : ink, px, f, 0);
			if (it.fl & F_UNDER) ui_fill (tx, base + 2, t, 1, ink);
			if (it.fl & F_STRIKE) ui_fill (tx - 1, base - px * 3 / 10, t + 2, 1, ink);
		}
		if (it.fl & F_COLOR) ui_fill (x + 1, y + side - 2, side - 2, 4, it.color & 0xFFFFFF);
	}
	unsigned hover () const { return J (TJ_HOVER); }
	void item_back (const Item &it, int x, int y, int w, int h, bool hot, bool down) const
	{
		unsigned panel = J (TJ_SURFACE);
		if (it.on && !it.off) box (x, y, w, h, 4, ui_mix (panel, J (TJ_ACCENT), down ? 70 : hot ? 56 : 40), ui_mix (panel, J (TJ_ACCENT), 120));
		else if (down && !it.off) ui_rbox (x, y, w, h, 4, ui_mix (hover (), J (TJ_LINE_STRONG), 90), ui_mix (hover (), J (TJ_LINE_STRONG), 90));
		else if (hot && !it.off) ui_rbox (x, y, w, h, 4, hover (), hover ());
	}
	void draw_item (int i)
	{
		Item &it = m_items[(size_t) i];
		bool hot = m_hot.t == H_ITEM && m_hot.a == i, hotA = m_hot.t == H_ARROW && m_hot.a == i;
		bool dn = m_down.t == H_ITEM && m_down.a == i, dnA = m_down.t == H_ARROW && m_down.a == i;
		unsigned ink = it.off ? J (TJ_TEXT3) : J (TJ_TEXT1);
		const char *label = rtr (it.label.c_str ());
		bool menu = has_menu (it), split = (it.fl & F_SPLIT) && menu;
		if (it.mode == K_LARGE)
		{
			int iy = it.y + 4, ly = it.y + 40;
			if (split)
			{
				int mid = it.y + 38;
				item_back (it, it.x, it.y, it.w, mid - it.y, hot || hotA, dn);
				if (hot || hotA || dn || dnA) item_back (it, it.x, mid, it.w, it.h - (mid - it.y), hotA || hot, dnA);
				if (hot || hotA) ui_fill (it.x + 3, mid, it.w - 6, 1, J (TJ_LINE));
			}
			else item_back (it, it.x, it.y, it.w, it.h, hot, dn);
			glyph (it, it.glyph, it.x + (it.w - 32) / 2, iy, 32, ink);
			std::string a, b; split2 (label, a, b);
			int lh = PX + 3;
			if (b.empty () && menu) { text_c (a.c_str (), it.x, ly, it.w, lh, ink, PX); chevron (it.x + it.w / 2, ly + lh + 6, ink); }
			else
			{
				text_c (a.c_str (), it.x, ly, it.w, lh, ink, PX);
				if (!b.empty ())
				{
					int bw = tw (b.c_str (), PX) + (menu ? 12 : 0), bx = it.x + (it.w - bw) / 2;
					text (b.c_str (), bx, ly + lh, lh, ink, PX);
					if (menu) chevron (bx + bw - 4, ly + lh + lh / 2, ink);
				}
			}
			return;
		}
		if (it.mode == K_GALLERY) { draw_gallery (i); return; }
		if (it.mode == K_WIDGET) return;
		int arrow = menu ? 12 : 0, side = iconSide ();
		if (split)
		{
			item_back (it, it.x, it.y, it.w - arrow, it.h, hot, dn);
			if (hot || hotA || dnA) item_back (it, it.x + it.w - arrow, it.y, arrow, it.h, hotA, dnA);
			if (hot || hotA) ui_fill (it.x + it.w - arrow, it.y + 3, 1, it.h - 6, J (TJ_LINE));
		}
		else item_back (it, it.x, it.y, it.w, it.h, hot, dn);
		int gx = it.mode == K_ICON ? it.x + (it.w - arrow - side) / 2 : it.x + 6;
		glyph (it, it.glyph, gx, it.y + (it.h - side) / 2, side, ink);
		if (it.mode == K_SMALL) text (label, it.x + 6 + side + 6, it.y, it.h, ink, PX);
		if (menu) chevron (it.x + it.w - 7, it.y + it.h / 2, ink);
	}
	void draw_gallery (int i)
	{
		Item &it = m_items[(size_t) i];
		unsigned panel = J (TJ_SURFACE), line = J (TJ_LINE);
		int gw = it.cols * (it.galW + 2) + 2, gh = it.h - 4;
		box (it.x, it.y + 2, gw + 16, gh, 4, panel, line);
		int n = (int) it.gal.size ();
		if (it.galTop > n - it.cols) it.galTop = n - it.cols > 0 ? n - it.cols : 0;
		ui_clip (it.x + 1, it.y + 3, gw, gh - 2);
		for (int c = 0; c < it.cols; c++)
		{
			int e = it.galTop + c;
			if (e >= n) break;
			const GalEntry &g = it.gal[(size_t) e];
			int ex = it.x + 2 + c * (it.galW + 2), ey = it.y + 4, eh = gh - 4;
			bool hot = m_hot.t == H_GAL && m_hot.a == i && m_hot.b == e;
			if (e == it.galSel) box (ex, ey, it.galW, eh, 3, ui_mix (panel, J (TJ_ACCENT), 40), J (TJ_ACCENT));
			else if (hot) ui_rbox (ex, ey, it.galW, eh, 3, hover (), hover ());
			if (g.nsw)
			{
				int sw = (it.galW - 12) / g.nsw;
				for (int k = 0; k < g.nsw; k++) ui_fill (ex + 6 + k * sw, ey + 6, sw - 2, eh - PXS - 14, g.sw[k] & 0xFFFFFF);
			}
			else if (!g.sample.empty ())
			{
				unsigned ink = g.ink >> 24 ? J (TJ_TEXT1) : g.ink & 0xFFFFFF;
				int px = g.px > eh - PXS - 8 ? eh - PXS - 8 : g.px;
				int t = tw (g.sample.c_str (), px, g.font);
				ui_clip (ex + 2, ey, it.galW - 4, eh);
				ui_text ((long) g.sample.c_str (), ex + (t < it.galW - 6 ? (it.galW - t) / 2 : 4), ey + (eh - PXS - 6) / 2 + px * 37 / 100, ink, px, g.font, 0);
				ui_clip (it.x + 1, it.y + 3, gw, gh - 2);
			}
			const char *nm = rtr (g.name.c_str ());
			int t = tw (nm, PXS);
			ui_clip (ex + 2, ey, it.galW - 4, eh);
			text (nm, ex + (t < it.galW - 4 ? (it.galW - t) / 2 : 3), ey + eh - PXS - 5, PXS + 2, J (TJ_TEXT2), PXS);
			ui_clip (it.x + 1, it.y + 3, gw, gh - 2);
		}
		ui_clip (0, 0, 0, 0);
		// the scroll's arrows and More
		int ax = it.x + gw, ah = gh / 3;
		ui_fill (ax, it.y + 3, 1, gh - 2, line);
		for (int k = 0; k < 3; k++)
		{
			int t = k == 0 ? H_GALUP : k == 1 ? H_GALDOWN : H_GALMORE;
			bool hot = m_hot.t == t && m_hot.a == i;
			if (hot) ui_fill (ax + 1, it.y + 3 + k * ah, 14, ah, hover ());
			unsigned c = (k == 0 && it.galTop == 0) || (k == 1 && it.galTop + it.cols >= n) ? J (TJ_TEXT3) : J (TJ_TEXT1);
			int cy = it.y + 3 + k * ah + ah / 2;
			if (k == 0) chevron (ax + 8, cy, c, true);
			else if (k == 1) chevron (ax + 8, cy, c);
			else { ui_fill (ax + 5, cy - 4, 7, 1, c); chevron (ax + 8, cy + 1, c); }
		}
	}
	void paint (int W, int H)
	{
		unsigned face = J (TJ_FACE), panel = J (TJ_SURFACE), line = J (TJ_LINE), ink = J (TJ_TEXT1), dim = J (TJ_TEXT2);
		ui_fill (0, 0, W, H, face);
		// the title bar: the QAT, the title
		for (size_t q = 0; q < m_qat.size (); q++)
		{
			Item &it = m_qat[q];
			bool hot = m_hot.t == H_QAT && m_hot.a == (int) q, dn = m_down.t == H_QAT && m_down.a == (int) q;
			item_back (it, it.x, it.y, it.w, it.h, hot, dn);
			glyph (it, it.glyph, it.x + (it.w - 18) / 2, it.y + (it.h - 18) / 2, 18, it.off ? J (TJ_TEXT3) : ink);
		}
		if (!m_qat.empty ()) ui_fill (m_qatEnd + 4, 9, 1, TITLE_H - 16, line);
		{
			std::string t = m_title.empty () ? m_app : m_title;
			int room = m_searchX - m_qatEnd - 24;
			int tx = m_qatEnd + 14;
			if (m_searchX >= m_w) room = m_w - 112 - tx - 8;
			if (room > 40) ui_text_fit ((long) t.c_str (), tx, TITLE_H / 2 + PX * 37 / 100 + 1, ink, PX, font (), room);
		}
		// the tabs: File, then the app's; the one chosen underlined
		int ty = TITLE_H;
		{
			bool hot = m_hot.t == H_FILE;
			if (hot) ui_rbox (m_fileX + 2, ty + 3, m_fileW - 4, TABS_H - 6, 4, hover (), hover ());
			text_c (rtr ("File"), m_fileX, ty, m_fileW, TABS_H, ink, PX);
		}
		for (size_t i = 0; i < m_tabs.size (); i++)
		{
			Tab &t = m_tabs[i];
			if (!t.shown) continue;
			bool cur = (int) i == m_cur, hot = m_hot.t == H_TAB && m_hot.a == (int) i;
			if (hot && !cur) ui_rbox (t.x + 2, ty + 3, t.w - 4, TABS_H - 6, 4, hover (), hover ());
			unsigned c = t.context ? J (TJ_ACCENT) : cur ? ink : ink;
			const char *nm = rtr (t.name.c_str ());
			text_c (nm, t.x, ty, t.w, TABS_H, c, PX, cur ? fontb () : 0);
			if (cur && !collapsed ())
			{
				int w = tw (nm, PX, fontb ());
				ui_rbox (t.x + (t.w - w) / 2, ty + TABS_H - 4, w, 3, 1, J (TJ_ACCENT), J (TJ_ACCENT));
			}
		}
		if (collapsed ()) { ui_fill (0, H - 1, W, 1, line); return; }
		// the ribbon: a raised panel, its groups
		int py = TITLE_H + TABS_H, ph = BODY_H - 4;
		box (4, py, W - 8, ph, 7, panel, ui_mix (face, line, 200));
		if (m_cur < 0) return;
		Tab &t = m_tabs[(size_t) m_cur];
		int top = py + 4, ly = top + 4 + CH + 2;
		for (size_t k = 0; k < t.groups.size (); k++)
		{
			Group &g = m_groups[(size_t) t.groups[k]];
			if (g.level >= 3)
			{
				Item tmp; tmp.label = g.name; tmp.glyph = !g.glyph.empty () ? g.glyph : first_glyph (g); tmp.fl = F_MENU; tmp.menu.push_back ({ 1, "" });
				tmp.mode = K_LARGE; tmp.x = g.x + 4; tmp.y = top + 4; tmp.w = g.w - 8; tmp.h = CH;
				bool hot = m_hot.t == H_GROUP && m_hot.a == t.groups[k], dn = m_down.t == H_GROUP && m_down.a == t.groups[k];
				item_back (tmp, tmp.x, tmp.y, tmp.w, tmp.h + LBL, hot, dn);
				glyph (tmp, tmp.glyph, tmp.x + (tmp.w - 32) / 2, tmp.y + 6, 32, ink);
				text_c (rtr (g.name.c_str ()), tmp.x, tmp.y + 44, tmp.w, PX + 3, ink, PX);
				chevron (tmp.x + tmp.w / 2, tmp.y + 44 + PX + 10, ink);
			}
			else
			{
				for (int i : g.items) if (m_items[(size_t) i].vis) draw_item (i);
				const char *nm = rtr (g.name.c_str ());
				int lw = g.w - (g.launch ? 18 : 0);
				text_c (nm, g.x, ly, lw, LBL, dim, PXS);
				if (g.launch)
				{
					int lx = g.x + g.w - 17, lyy = ly + (LBL - 12) / 2;
					bool hot = m_hot.t == H_LAUNCH && m_hot.a == t.groups[k];
					if (hot) ui_rbox (lx - 2, lyy - 2, 16, 16, 3, hover (), hover ());
					// ↘ : a corner and its arrow
					ui_fill (lx, lyy, 8, 1, dim); ui_fill (lx, lyy, 1, 8, dim);
					for (int d = 0; d < 7; d++) ui_fill (lx + 3 + d, lyy + 3 + d, 2, 1, dim);
					ui_fill (lx + 6, lyy + 10, 5, 1, dim); ui_fill (lx + 10, lyy + 6, 1, 5, dim);
				}
			}
			ui_fill (g.x + g.w, top + 6, 1, ph - 14, line);
		}
		// the chevron: hide the ribbon
		{
			int cx = W - 8 - 22, cy = py + ph - 22;
			bool hot = m_hot.t == H_CHEVRON;
			if (hot) ui_rbox (cx, cy, 18, 18, 4, hover (), hover ());
			chevron (cx + 9, cy + 9, dim, true);
		}
	}
	std::string first_glyph (const Group &g) const
	{
		for (int i : g.items) if (!m_items[(size_t) i].glyph.empty () && !text_icon (m_items[(size_t) i].glyph)) return m_items[(size_t) i].glyph;
		return "glyph-tb-layout";
	}

	// ---- the pointer ------------------------------------------------------------------------------------------------
	// "More options: Font" (a group's launcher), in the language's way.
	static std::string more_options (const std::string &group)
	{
		char t[160]; snprintf (t, sizeof t, rtr ("More options: %s"), rtr (group.c_str ()));
		return t;
	}
	static bool in (int x, int y, int rx, int ry, int rw, int rh) { return x >= rx && y >= ry && x < rx + rw && y < ry + rh; }
	Hit hit (int x, int y)
	{
		Hit h;
		if (y < TITLE_H)
		{
			for (size_t q = 0; q < m_qat.size (); q++) if (in (x, y, m_qat[q].x, m_qat[q].y, m_qat[q].w, m_qat[q].h)) { h.t = H_QAT; h.a = (int) q; }
			return h;
		}
		if (y < TITLE_H + TABS_H)
		{
			if (in (x, y, m_fileX, TITLE_H, m_fileW, TABS_H)) h.t = H_FILE;
			for (size_t i = 0; i < m_tabs.size (); i++) if (m_tabs[i].shown && in (x, y, m_tabs[i].x, TITLE_H, m_tabs[i].w, TABS_H)) { h.t = H_TAB; h.a = (int) i; }
			return h;
		}
		if (collapsed () || m_cur < 0) return h;
		int py = TITLE_H + TABS_H, ph = BODY_H - 4;
		if (in (x, y, m_w - 30, py + ph - 22, 18, 18)) { h.t = H_CHEVRON; return h; }
		Tab &t = m_tabs[(size_t) m_cur];
		int top = py + 4, ly = top + 4 + CH + 2;
		for (int gi : t.groups)
		{
			Group &g = m_groups[(size_t) gi];
			if (x < g.x || x >= g.x + g.w) continue;
			if (g.level >= 3) { if (in (x, y, g.x + 4, top + 4, g.w - 8, CH + LBL)) { h.t = H_GROUP; h.a = gi; } return h; }
			if (g.launch && in (x, y, g.x + g.w - 19, ly, 18, LBL)) { h.t = H_LAUNCH; h.a = gi; return h; }
			for (int i : g.items)
			{
				Item &it = m_items[(size_t) i];
				if (!it.vis || it.mode == K_WIDGET || !in (x, y, it.x, it.y, it.w, it.h)) continue;
				if (it.mode == K_GALLERY)
				{
					int gw = it.cols * (it.galW + 2) + 2;
					if (x >= it.x + gw) { int ah = (it.h - 4) / 3, k = (y - it.y - 3) / (ah ? ah : 1); h.t = k <= 0 ? H_GALUP : k == 1 ? H_GALDOWN : H_GALMORE; h.a = i; return h; }
					int c = (x - it.x - 2) / (it.galW + 2), e = it.galTop + c;
					if (c >= 0 && c < it.cols && e < (int) it.gal.size ()) { h.t = H_GAL; h.a = i; h.b = e; }
					return h;
				}
				bool split = (it.fl & F_SPLIT) && has_menu (it);
				if (split && (it.mode == K_LARGE ? y >= it.y + 38 : x >= it.x + it.w - 12)) h.t = H_ARROW; else h.t = H_ITEM;
				h.a = i;
				return h;
			}
		}
		return h;
	}
	const char *tip_of (const Hit &h) const
	{
		static std::string s;
		switch (h.t)
		{
		case H_QAT: return m_qat[(size_t) h.a].tip.c_str ();
		case H_FILE: return rtr ("File: open, save, print, export");
		case H_LAUNCH: s = more_options (m_groups[(size_t) h.a].name); return s.c_str ();
		case H_CHEVRON: return rtr ("Collapse the Ribbon (Ctrl+F1)");
		case H_GALMORE: return rtr ("More");
		case H_ITEM: case H_ARROW:
		{
			const Item &it = m_items[(size_t) h.a];
			if (!it.tip.empty ()) return it.tip.c_str ();
			return it.mode == K_ICON ? it.label.c_str () : 0;
		}
		case H_GAL: return m_items[(size_t) h.a].gal[(size_t) h.b].name.c_str ();
		}
		return 0;
	}
	long mouse (int kind, int x, int y, long info)
	{
		Hit h = kind == 3 ? Hit () : hit (x, y);
		if (!(h == m_hot))
		{
			m_hot = h;
			const char *t = tip_of (h);
			ui_w_tip (view, t && *t ? (long) rtr (t) : 0);
			ui_view_dirty (view);
		}
		if (kind == 1)
		{
			if (h.t == H_NONE && y < TITLE_H + TABS_H) { ui_window_drag (); return 0; }
			if (h.t == H_TAB && (info & 0xFF) >= 2) { toggle_collapse (); return 0; }
			m_down = h; ui_view_dirty (view);
			// (a tab, the gallery's arrows: at once)
			if (h.t == H_TAB)
			{
				m_down = Hit ();
				if (collapsed ()) { m_collapsed = false; if (m_low) m_peek = true; m_cur = h.a; relayout (); return 0; }
				select (h.a); return 0;
			}
			if (h.t == H_GALUP || h.t == H_GALDOWN)
			{
				Item &it = m_items[(size_t) h.a];
				it.galTop += h.t == H_GALUP ? -it.cols : it.cols;
				if (it.galTop > (int) it.gal.size () - it.cols) it.galTop = (int) it.gal.size () - it.cols;
				if (it.galTop < 0) it.galTop = 0;
				m_down = Hit ();
				return 0;
			}
			return 0;
		}
		if (kind == 2)
		{
			Hit d = m_down; m_down = Hit (); ui_view_dirty (view);
			if (d.t != H_NONE && d == h)
			{
				if (d.t == H_CHEVRON) { toggle_collapse (); return 0; }
				if ((d.t == H_ITEM || d.t == H_ARROW) && m_items[(size_t) d.a].off) return 0;
				if (d.t == H_QAT && m_qat[(size_t) d.a].off) return 0;
				m_fire = d;
				return UN_ACTIVATE;
			}
		}
		return 0;
	}

	// ---- what a click does -----------------------------------------------------------------------------------------
	int popup (int x, int y, const std::vector<MenuEntry> &m, int width = 0)
	{
		if (m.empty ()) return 0;
		std::string t;
		int w = width;
		for (const MenuEntry &e : m) { const char *l = e.label == "-" ? "-" : rtr (e.label.c_str ()); t += l; t += '\0'; int lw = tw (l, PX) + 48; if (lw > w) w = lw; }
		t += '\0';
		long r = ui_popup_local (x, y, (long) t.data (), w > 420 ? 420 : w);
		ui_view_dirty (view);
		if (r < 0 || r >= (long) m.size ()) return 0;
		return m[(size_t) r].id;
	}
	// A group as a menu (too narrow a window): its commands, its widgets' commands, its gallery's entries.
	std::vector<MenuEntry> group_menu (const Group &g, std::vector<int> *galIdx)
	{
		std::vector<MenuEntry> m;
		for (int i : g.items)
		{
			const Item &it = m_items[(size_t) i];
			if (it.kind == K_GALLERY)
			{
				for (size_t e = 0; e < it.gal.size (); e++) { m.push_back ({ it.id, it.gal[e].name }); if (galIdx) galIdx->push_back ((int) e); }
				m.push_back ({ 0, "-" }); if (galIdx) galIdx->push_back (-1);
				continue;
			}
			int id = it.kind == K_WIDGET ? it.menuId : it.id;
			if (id > 0 && !it.off) { m.push_back ({ id, it.label.empty () ? it.tip : it.label }); if (galIdx) galIdx->push_back (-1); }
			for (const MenuEntry &e : it.menu) if (e.id != id || e.label != it.label) { if (e.id == 0 && !m.empty () && m.back ().id == 0) continue; m.push_back (e); if (galIdx) galIdx->push_back (-1); }
		}
		if (g.launch) { m.push_back ({ 0, "-" }); m.push_back ({ g.launch, more_options (g.name) }); if (galIdx) { galIdx->push_back (-1); galIdx->push_back (-1); } }
		while (!m.empty () && m.back ().id == 0) { m.pop_back (); if (galIdx) galIdx->pop_back (); }
		return m;
	}
	int fire (const Hit &h)
	{
		m_galPick = -1;
		switch (h.t)
		{
		case H_QAT: return m_qat[(size_t) h.a].id;
		case H_FILE: return backstage ();
		case H_LAUNCH: return m_groups[(size_t) h.a].launch;
		case H_ITEM: case H_ARROW:
		{
			Item &it = m_items[(size_t) h.a];
			bool menu = has_menu (it);
			if (menu && ((it.fl & F_MENU) || h.t == H_ARROW))
			{
				int id = popup (it.x, it.y + it.h + 2, it.menu, it.w);
				return id;
			}
			return it.id;
		}
		case H_GROUP:
		{
			Group &g = m_groups[(size_t) h.a];
			std::vector<int> gi;
			std::vector<MenuEntry> m = group_menu (g, &gi);
			std::string t;
			for (const MenuEntry &e : m) { t += e.label == "-" ? "-" : rtr (e.label.c_str ()); t += '\0'; }
			t += '\0';
			long r = ui_popup_local (g.x + 4, TITLE_H + TABS_H + 8 + CH + LBL, (long) t.data (), 260);
			ui_view_dirty (view);
			if (r < 0 || r >= (long) m.size ()) return 0;
			m_galPick = gi[(size_t) r];
			return m[(size_t) r].id;
		}
		case H_GAL: m_galPick = h.b; return m_items[(size_t) h.a].id;
		case H_GALMORE:
		{
			Item &it = m_items[(size_t) h.a];
			std::vector<MenuEntry> m;
			for (const GalEntry &e : it.gal) m.push_back ({ 1, e.name });
			std::string t;
			for (const MenuEntry &e : m) { t += rtr (e.label.c_str ()); t += '\0'; }
			for (const MenuEntry &e : it.menu) { t += e.label == "-" ? "-" : rtr (e.label.c_str ()); t += '\0'; }
			t += '\0';
			long r = ui_popup_local (it.x, it.y + it.h, (long) t.data (), 240);
			ui_view_dirty (view);
			if (r < 0) return 0;
			if (r < (long) it.gal.size ()) { m_galPick = (int) r; return it.id; }
			r -= (long) it.gal.size ();
			return r < (long) it.menu.size () ? it.menu[(size_t) r].id : 0;
		}
		}
		return 0;
	}

	// ---- the search box (« Rechercher », Microsoft Search's place) -----------------------------------------------------
	static void fold (std::string &s)
	{
		std::string o;
		for (size_t i = 0; i < s.size (); i++)
		{
			unsigned char c = (unsigned char) s[i];
			if (c == 0xC3 && i + 1 < s.size ())
			{
				unsigned char d = (unsigned char) s[++i];
				const char *map = "aaaaaaaceeeeiiii-nooooo-ouuuuy";	// (U+00E0 ...)
				d |= 0x20;
				if (d >= 0xA0 && d < 0xA0 + 30 && map[d - 0xA0] != '-') o += map[d - 0xA0];
				continue;
			}
			if (c >= 'A' && c <= 'Z') c = (unsigned char) (c + 32);
			if (c == '.' && i + 2 < s.size () && s[i + 1] == '.') { i++; continue; }
			o += (char) c;
		}
		s = o;
	}
	int find ()
	{
		std::string q = (const char *) ui_w_get_text (search);
		fold (q);
		while (!q.empty () && q[0] == ' ') q.erase (0, 1);
		if (q.empty ()) return 0;
		std::vector<MenuEntry> m;
		auto take = [&] (int id, const std::string &label) {
			if (id <= 0 || id >= RB_FIRST || label.empty () || label == "-" || m.size () >= 14) return;
			std::string l = rtr (label.c_str ()), e = l, k = label; fold (l); fold (k);
			if (l.find (q) == std::string::npos && k.find (q) == std::string::npos) return;
			for (const MenuEntry &x : m) if (x.id == id) return;
			m.push_back ({ id, e });
		};
		for (const Item &it : m_items)
		{
			if (it.off) continue;
			take (it.kind == K_WIDGET ? it.menuId : it.id, it.label.empty () ? it.tip : it.label);
			for (const MenuEntry &e : it.menu) take (e.id, e.label);
		}
		for (const Group &g : m_groups) take (g.launch, g.name);
		for (const Page &p : m_pages) { take (p.id, p.name); for (const Page::Card &c : p.cards) take (c.id, c.title); }
		if (m.empty ()) m.push_back ({ 0, rtr ("No command by this name") });
		long sx = m_searchX;
		int id = popup ((int) sx, TITLE_H - 2, m, 300);
		if (id) { ui_w_set_text (search, (long) ""); ui_w_draw (search); }
		return id;
	}

	// ---- the Backstage (File) ---------------------------------------------------------------------------------------
	// A window without a frame over the app's: the pages on the left in the accent, the page chosen on the right.
	static Ribbon *&bs () { static Ribbon *r; return r; }
	long b_view = 0, b_dlg = 0;
	int b_page = 0, b_hot = -1, b_hotKind = 0, b_choice = 0, b_w = 0, b_h = 0;
	enum { BL_W = 220, BH_ROW = 40 };
	int page_y (int i) const
	{
		int y = 64;
		for (int k = 0; k < i; k++) y += m_pages[(size_t) k].kind == PG_SEP ? 17 : BH_ROW;
		return y;
	}
	static long b_paint (long, long w, long h) { if (bs ()) bs ()->bpaint ((int) w, (int) h); return 0; }
	static long b_mouse (long, long kind, long x, long y, long) { return bs () ? bs ()->bmouse ((int) kind, (int) x, (int) y) : 0; }
	static long b_run (long dlg, long w, long code)
	{
		Ribbon *r = bs ();
		if (r && w == r->b_view && code == UN_ACTIVATE) ui_dialog_close (dlg, r->b_choice);
		return 0;
	}
	void bpaint (int W, int H)
	{
		unsigned acc = J (TJ_ACCENT), aink = tok[TJ_ACCENT_INK / 4] & 0xFFFFFF, surf = J (TJ_SURFACE), ink = J (TJ_TEXT1), dim = J (TJ_TEXT2), line = J (TJ_LINE);
		ui_fill (0, 0, BL_W, H, acc);
		ui_fill (BL_W, 0, W - BL_W, H, surf);
		// ← back
		if (b_hotKind == 1) ui_rbox (10, 12, 36, 36, 18, ui_mix (acc, aink, 50), ui_mix (acc, aink, 50));
		ui_fill (19, 29, 18, 2, aink);
		for (int d = 0; d < 7; d++) { ui_fill (19 + d, 29 - d, 2, 1, aink); ui_fill (19 + d, 30 + d, 2, 1, aink); }
		for (size_t i = 0; i < m_pages.size (); i++)
		{
			const Page &p = m_pages[i];
			int y = page_y ((int) i);
			if (p.kind == PG_SEP) { ui_fill (18, y + 8, BL_W - 36, 1, ui_mix (acc, aink, 90)); continue; }
			bool cur = (int) i == b_page && p.kind != PG_COMMAND, hot = b_hotKind == 2 && b_hot == (int) i;
			if (cur) ui_fill (0, y, BL_W, BH_ROW, ui_mix (acc, 0, 60));
			else if (hot) ui_fill (0, y, BL_W, BH_ROW, ui_mix (acc, aink, 40));
			Item tmp;
			if (!p.glyph.empty ()) glyph (tmp, p.glyph, 20, y + (BH_ROW - 20) / 2, 20, aink);
			text (rtr (p.name.c_str ()), 52, y, BH_ROW, aink, PX + 1);
		}
		// the page
		if (b_page < 0 || b_page >= (int) m_pages.size ()) return;
		const Page &p = m_pages[(size_t) b_page];
		int x = BL_W + 40, y = 36;
		ui_text ((long) rtr (p.heading.c_str ()), x, y + 26, ink, 28, font (), 0);
		y += 64;
		if (p.kind == PG_INFO)
		{
			std::string s = p.info;
			size_t a = 0;
			while (a <= s.size ())
			{
				size_t e = s.find ('\n', a); if (e == std::string::npos) e = s.size ();
				std::string l = s.substr (a, e - a);
				size_t tab = l.find ('\t');
				if (tab != std::string::npos) { text (l.substr (0, tab).c_str (), x, y, 26, dim, PX); text (l.substr (tab + 1).c_str (), x + 180, y, 26, ink, PX); }
				else text (l.c_str (), x, y, 26, ink, PX + 1, fontb ());
				y += 28; a = e + 1;
			}
			return;
		}
		int cw = W - x - 40; if (cw > 640) cw = 640;
		for (size_t c = 0; c < p.cards.size (); c++)
		{
			const Page::Card &k = p.cards[c];
			bool hot = b_hotKind == 3 && b_hot == (int) c;
			int ch = k.desc.empty () ? 48 : 60;
			if (hot) ui_rbox (x - 8, y, cw, ch, 6, hover (), hover ());
			Item tmp;
			glyph (tmp, k.glyph.empty () ? "glyph-tb-new" : k.glyph, x + 2, y + (ch - 32) / 2, 32, J (TJ_TEXT1));
			text (rtr (k.title.c_str ()), x + 50, y + (k.desc.empty () ? 0 : 8), k.desc.empty () ? ch : 22, ink, PX + 1, fontb ());
			if (!k.desc.empty ()) ui_text_fit ((long) rtr (k.desc.c_str ()), x + 50, y + 30 + PX * 37 / 100 + 8, dim, PX, font (), cw - 60);
			y += ch + 4;
		}
		if (p.kind == PG_RECENT)
		{
			y += 16;
			text (rtr ("Recent"), x, y, 24, ink, PX + 1, fontb ());
			y += 30;
			ui_fill (x - 8, y - 2, cw, 1, line);
			if (m_recent.empty ()) text (rtr ("No document opened lately."), x, y + 6, 26, dim, PX);
			for (size_t r = 0; r < m_recent.size () && y + 50 < H; r++)
			{
				const std::string &f = m_recent[r];
				size_t sl = f.find_last_of ("/:");
				std::string nm = sl == std::string::npos ? f : f.substr (sl + 1), dir = sl == std::string::npos ? "" : f.substr (0, sl);
				bool hot = b_hotKind == 4 && b_hot == (int) r;
				if (hot) ui_rbox (x - 8, y, cw, 46, 6, hover (), hover ());
				Item tmp;
				glyph (tmp, "glyph-tb-new", x + 2, y + 12, 22, J (TJ_ACCENT));
				text (nm.c_str (), x + 40, y + 4, 20, ink, PX);
				ui_text_fit ((long) dir.c_str (), x + 40, y + 24 + PXS * 37 / 100 + 8, dim, PXS, font (), cw - 60);
				y += 48;
			}
		}
	}
	// The thing under the pointer: 1 back, 2 a page, 3 a card, 4 a recent file.
	void bhit (int x, int y, int *kind, int *idx)
	{
		*kind = 0; *idx = -1;
		if (x < BL_W)
		{
			if (in (x, y, 10, 12, 36, 36)) { *kind = 1; return; }
			for (size_t i = 0; i < m_pages.size (); i++)
				if (m_pages[i].kind != PG_SEP && y >= page_y ((int) i) && y < page_y ((int) i) + BH_ROW) { *kind = 2; *idx = (int) i; return; }
			return;
		}
		if (b_page < 0 || b_page >= (int) m_pages.size ()) return;
		const Page &p = m_pages[(size_t) b_page];
		int bx = BL_W + 40, by = 100, cw = b_w - bx - 40; if (cw > 640) cw = 640;
		if (x < bx - 8 || x >= bx - 8 + cw) return;
		for (size_t c = 0; c < p.cards.size (); c++)
		{
			int ch = p.cards[c].desc.empty () ? 48 : 60;
			if (y >= by && y < by + ch) { *kind = 3; *idx = (int) c; return; }
			by += ch + 4;
		}
		if (p.kind == PG_RECENT)
		{
			by += 16 + 30;
			for (size_t r = 0; r < m_recent.size (); r++) { if (y >= by && y < by + 46) { *kind = 4; *idx = (int) r; return; } by += 48; }
		}
	}
	long bmouse (int kind, int x, int y)
	{
		int k, i;
		bhit (x, y, &k, &i);
		if (kind == 3) k = 0;
		if (k != b_hotKind || i != b_hot) { b_hotKind = k; b_hot = i; ui_view_dirty (b_view); ui_view_flush (); }
		if (kind != 2 || !k) return 0;
		if (k == 1) { b_choice = RB_BACK; return UN_ACTIVATE; }
		if (k == 2)
		{
			const Page &p = m_pages[(size_t) i];
			if (p.kind == PG_COMMAND) { b_choice = p.id; return UN_ACTIVATE; }
			b_page = i; ui_view_dirty (b_view); ui_view_flush ();
			return 0;
		}
		if (k == 3) { b_choice = m_pages[(size_t) b_page].cards[(size_t) i].id; return UN_ACTIVATE; }
		if (k == 4) { m_pick = m_recent[(size_t) i]; b_choice = RB_RECENT; return UN_ACTIVATE; }
		return 0;
	}
	int backstage ()
	{
		if (m_pages.empty ()) return 0;
		if (on_file) on_file ();
		recent_load ();
		b_page = -1;
		for (size_t i = 0; i < m_pages.size (); i++) if (m_pages[i].kind != PG_COMMAND && m_pages[i].kind != PG_SEP) { b_page = (int) i; break; }
		for (size_t i = 0; i < m_pages.size (); i++) if (m_pages[i].kind == PG_RECENT && !m_recent.empty ()) { b_page = (int) i; break; }
		long pos[2] = { 0, 0 };
		int W = (int) uv->w, H = (int) uv->h;
		long win = uv->win;
		if (ui_window_pos ((long) pos) < 0) { pos[0] = 0; pos[1] = 0; }
		b_w = W; b_h = H; b_hot = -1; b_hotKind = 0; b_choice = 0;
		bs () = this;
		ui_dialog_at (pos[0], pos[1]);
		b_dlg = ui_dialog_begin (W, H, (long) rtr ("File"));
		b_view = ui_view (0, 0, W, H, 0);
		ui_view_on (b_view, (long) b_paint, (long) b_mouse, 0, 0);
		ui_dialog_cancel (b_dlg, RB_BACK);
		long r = ui_dialog_run (b_dlg, (long) b_run, 0);
		ui_dialog_end (b_dlg);
		b_view = 0; b_dlg = 0; bs () = 0;
		ui_window_use (win);
		m_hot = Hit (); m_down = Hit ();
		ui_view_dirty (view);
		if (r == RB_BACK || r <= 0) return 0;
		return (int) r;
	}
};

} // namespace rb

#endif
