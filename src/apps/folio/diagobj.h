//
// diagobj.h -- a diagram in a page (docs/DESIGN-DIAGRAMMES.md §14.9, stage 3 bis): a whole diagram of the app Diagram
// (src/lib/diagram's format), kept in the notebook as embed/<id>.diagram.svg and cited by the page
// (<Embedded kind="diagram" w h src>). At rest, it is drawn in its box (its first page's content, scaled to fit), and is
// moved and sized as an image; a double click (or Enter) edits it in place with the engine's editor (choose, move,
// link, text; its menu adds shapes, lays it out, opens it in Diagram); Esc, or a press outside, gives the page back.
// Its file is written when the editing changes it; Diagram, opened on it, writes it too: Folio reads it again.
//
#ifndef _folio_diagobj_h
#define _folio_diagobj_h

#include "../diagram/canvas.h"
#include "page.h"

namespace fo {

struct DiagObj
{
	dg::Doc doc;
	dg::Editor ed;
	bool editing;
	dg::Rect frame;			// the diagram's part shown (its content, with a margin): frozen while it is edited
	size_t undoSeen;		// (the editor's undo when last written)
};
static std::string diag_path (const Box *b) { return g_page->nb->path + "/" + b->src; }
static void diag_obj_free (Box *b)
{
	DiagObj *o = (DiagObj *) b->ext;
	if (!o) return;
	delete o;
	b->ext = 0;
}
// The part of the diagram shown: its shapes' and links' bounds, with a margin (an empty one: a blank sheet).
static dg::Rect diag_content (const dg::Page &pg)
{
	float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
	for (const dg::Shape &s : pg.shapes) { x0 = fminf (x0, s.r.x); y0 = fminf (y0, s.r.y); x1 = fmaxf (x1, s.r.r ()); y1 = fmaxf (y1, s.r.b ()); }
	for (const dg::Link &l : pg.links) for (const dg::Pt &q : l.path) { x0 = fminf (x0, q.x); y0 = fminf (y0, q.y); x1 = fmaxf (x1, q.x); y1 = fmaxf (y1, q.y); }
	if (x1 < x0) return { 0, 0, 480, 240 };
	return { x0 - 16, y0 - 16, x1 - x0 + 32, y1 - y0 + 32 };
}
static DiagObj *diag_obj (Box *b)
{
	if (b->ext) return (DiagObj *) b->ext;
	DiagObj *o = new DiagObj;
	int n = 0;
	char *d = read_all (diag_path (b), &n);
	if (!d || !dg::svg_read (d, (size_t) n, o->doc) || o->doc.pages.empty ()) o->doc = dg::doc_new ();
	delete[] d;
	dg::ed_init (o->ed, &o->doc);
	o->editing = false;
	o->frame = diag_content (o->doc.pages[0]);
	o->undoSeen = 0;
	b->ext = o;
	b->extMtime = file_mtime (diag_path (b));
	return o;
}
static float diag_scale (Box *b, DiagObj *o) { return fminf (b->w / fmaxf (o->frame.w, 1), b->h / fmaxf (o->frame.h, 1)); }
static bool diag_save (Box *b)
{
	DiagObj *o = diag_obj (b);
	std::string p = diag_path (b);
	make_dirs (p.substr (0, p.find_last_of ('/')));
	if (!o->ed.editId.empty ()) dg::text_apply (o->ed);
	bool ok = write_all (p, dg::svg_write (o->doc));
	if (ok) b->extMtime = file_mtime (p);
	return ok;
}
// The box follows the diagram's content (it grew while edited: a shape dragged out of its frame), its scale kept.
static void diag_refit (Box *b, DiagObj *o)
{
	float k = diag_scale (b, o);
	o->frame = diag_content (o->doc.pages[0]);
	b->w = wmax (40, (int) lroundf (o->frame.w * k)); b->h = wmax (30, (int) lroundf (o->frame.h * k));
}

// ---- drawing -----------------------------------------------------------------------------------------------------------
static int diag_tag_w () { return (int) ui_text_width ((long) TR ("Diagramme \xC2\xB7 en modification"), 12, (long) ui.font_b) + 40; }
static void diag_draw (Box *b, int x, int y)
{
	if (y > g_vh || y + b->h < 0) return;
	DiagObj *o = diag_obj (b);
	dg::Page &pg = o->doc.pages[0];
	unsigned paper = dark () ? jet (J_SURFACE) : 0xFFFFFF;
	if (o->editing)									// (edited: its frame, its label, a faint grid)
	{
		ui_fill (x, y, b->w, b->h, paper);
		unsigned gc = ui_mix (paper, jet (J_LIGNE), 110);
		float k = diag_scale (b, o), step = 18.9f * k;
		if (step >= 6) { for (float gx = step; gx < b->w; gx += step) ui_fill (x + (int) gx, y, 1, b->h, gc); for (float gy = step; gy < b->h; gy += step) ui_fill (x, y + (int) gy, b->w, 1, gc); }
		ui_frame (x - 1, y - 1, b->w + 2, b->h + 2, jet (J_ACCENT));
		int tw = diag_tag_w ();
		ui_rbox (x - 1, y - 24, tw, 24, 4, jet (J_ACCENT), jet (J_ACCENT));
		ui_text ((long) TR ("Diagramme \xC2\xB7 en modification"), x + 24, y - 7, jet (J_SURFACE), 12, (long) ui.font_b, 0);
		ui_text ((long) "\xE2\x97\x87", x + 7, y - 7, jet (J_SURFACE), 13, (long) ui.font, 0);
	}
	dga::UiCanvas cv;
	cv.zoom = diag_scale (b, o); cv.ox = o->frame.x - x / cv.zoom; cv.oy = o->frame.y - y / cv.zoom; cv.themed = true;
	o->ed.zoom = cv.zoom;
	ui_clip (x, y, b->w, b->h);
	dg::draw_page (cv, pg, 0xFFFFFF);
	if (o->editing) dg::draw_overlay (o->ed, cv, (ticks () / 53) % 2 == 0);
	ui_clip (0, 0, 0, 0);
	if (pg.shapes.empty () && !o->editing)
		ui_text_fit ((long) TR ("Diagramme vide : double-cliquez pour dessiner."), x + 12, y + 24, jet (J_TEXTE3), 13, (long) ui.font, b->w - 24);
}

// ---- editing in place --------------------------------------------------------------------------------------------------
static void diag_stop (Box *b)
{
	DiagObj *o = diag_obj (b);
	if (!o->editing) return;
	dg::text_end (o->ed);
	o->editing = false;
	o->ed.sel.clear (); o->ed.selLink.clear (); o->ed.tool = dg::T_SELECT;
	diag_refit (b, o);
	diag_save (b);
	page_touch ();
	ui_view_dirty (g_pview);
}
static void diag_start (Box *b)
{
	DiagObj *o = diag_obj (b);
	if (o->editing) return;
	act_leave ();
	g_obj = b;
	o->editing = true;
	o->undoSeen = o->ed.undo.size ();
	ui_view_dirty (g_pview);
}
// After the editor acted: its changes written (one undo step of its own: the page's file stays as it is).
static void diag_changed (Box *b, DiagObj *o)
{
	size_t n = o->ed.undo.size () + o->ed.redo.size () * 1000;
	if (n != o->undoSeen && o->ed.mode == dg::EM_NONE) { o->undoSeen = n; diag_save (b); }
}
static dg::Pt diag_point (Box *b, DiagObj *o, int x, int y) { float k = diag_scale (b, o); return { o->frame.x + x / k, o->frame.y + y / k }; }
static void diag_mouse (Box *b, int kind, int x, int y, int clicks, int mods)
{
	DiagObj *o = diag_obj (b);
	if (!o->editing) { if (kind == 1 && clicks >= 2) diag_start (b); return; }
	int m = ((mods & UI_MOD_SHIFT) ? dg::MOD_SHIFT : 0) | ((mods & UI_MOD_CTRL) ? dg::MOD_CTRL : 0);
	dg::Pt p = diag_point (b, o, x, y);
	if (kind == 1) dg::ed_down (o->ed, p, m, clicks);
	else if (kind == 0) dg::ed_move (o->ed, p, clicks != 0);
	else if (kind == 2) { dg::ed_up (o->ed, p); diag_changed (b, o); }
}
static bool diag_key (Box *b, long hid, long ch, long mods)
{
	DiagObj *o = diag_obj (b);
	if (!o->editing) return false;
	bool ctrl = (mods & UI_MOD_CTRL) && !(mods & UI_MOD_ALT);
	if (hid == KEY_ESC && o->ed.editId.empty () && o->ed.sel.empty () && o->ed.selLink.empty ()) { diag_stop (b); return true; }	// (Esc: the page back)
	int m = ((mods & UI_MOD_SHIFT) ? dg::MOD_SHIFT : 0) | (ctrl ? dg::MOD_CTRL : 0);
	int k = hid == KEY_LEFT ? dg::K_LEFT : hid == KEY_RIGHT ? dg::K_RIGHT : hid == KEY_UP ? dg::K_UP : hid == KEY_DOWN ? dg::K_DOWN
	      : hid == KEY_DELETE ? dg::K_DELETE : hid == KEY_BACKSPACE ? dg::K_BACKSPACE : hid == KEY_ENTER ? dg::K_ENTER : hid == KEY_ESC ? dg::K_ESC
	      : hid == KEY_HOME ? dg::K_HOME : hid == KEY_END ? dg::K_END : hid == 0x3B ? dg::K_F2 : dg::K_NONE;
	std::string s;
	if (k == dg::K_NONE && ch >= ' ' && !ctrl) { k = dg::K_CHAR; char u[8]; int n = tf_utf8 ((unsigned) ch, u); s.assign (u, (size_t) n); }
	if (k == dg::K_NONE && ctrl && ch > 0 && ch < 27 && (ch == 26 || ch == 25 || ch == 1 || ch == 4)) { k = dg::K_CHAR; s = std::string (1, (char) ('a' + ch - 1)); }	// (Ctrl+Z, Y, A, D)
	if (k == dg::K_NONE) return true;							// (the page's keys wait: the diagram has them)
	dg::ed_key (o->ed, k, s, m);
	diag_changed (b, o);
	return true;
}

// ---- Diagram, opened on the file; the file read again when it changes --------------------------------------------------
static void diag_open_in_app (Box *b)
{
	diag_stop (b);
	diag_save (b);
	std::string p = diag_path (b);
	char *argv[] = { (char *) "/apps/diagram.app/main", (char *) "--embed", (char *) p.c_str (), 0 };
	pid_t pid;
	posix_spawn (&pid, argv[0], 0, 0, argv, environ);
}
static void diag_tick ()
{
	static unsigned last;
	if (!g_page || ticks () - last < 100) return;
	last = ticks ();
	for (Box *b : g_page->boxes)
	{
		if (b->kind != BK_DIAGRAM || !b->ext) continue;
		DiagObj *o = (DiagObj *) b->ext;
		if (o->editing) { if (!o->ed.editId.empty ()) ui_view_dirty (g_pview); continue; }	// (the caret blinks)
		long long m = file_mtime (diag_path (b));
		if (m == b->extMtime) continue;
		float k = diag_scale (b, o);
		diag_obj_free (b);
		DiagObj *n = diag_obj (b);
		b->w = wmax (40, (int) lroundf (n->frame.w * k)); b->h = wmax (30, (int) lroundf (n->frame.h * k));
		page_touch ();
		ui_view_dirty (g_pview);
	}
}

// ---- making one, its menu, copying it ----------------------------------------------------------------------------------
// A diagram from a .diagram.svg's bytes (0: a new, empty one) at (x, y) of the page.
static Box *diag_add (const std::string *data, int x, int y)
{
	if (!g_page) return 0;
	Box *o = box_new (false);
	o->kind = BK_DIAGRAM;
	o->src = std::string ("embed/") + o->id + ".diagram.svg";
	o->name = TR ("Diagramme");
	o->x = x; o->y = y + 24;
	dg::Doc d = dg::doc_new ();
	if (data && !dg::svg_read (data->data (), data->size (), d)) d = dg::doc_new ();
	std::string p = g_page->nb->path + "/" + o->src;
	make_dirs (p.substr (0, p.find_last_of ('/')));
	if (!write_all (p, dg::svg_write (d))) { box_free (o); return 0; }
	DiagObj *ob = diag_obj (o);
	float k = 1;
	if (ob->frame.w > 640) k = 640 / ob->frame.w;
	o->w = wmax (40, (int) lroundf (ob->frame.w * k)); o->h = wmax (30, (int) lroundf (ob->frame.h * k));
	g_page->boxes.push_back (o);
	column_adopt (o);
	g_obj = o;
	if (o->y + wmin (o->h, 200) > g_sy + g_vh || o->y < g_sy) g_sy = wmax (0, o->y - 80);
	page_touch ();
	ui_view_dirty (g_pview);
	return o;
}
static void diag_copy (Box *b)
{
	DiagObj *o = diag_obj (b);
	std::string svg = dg::svg_write (o->doc);
	ui_clip_put ((long) "x-diagram", (long) svg.data (), (long) svg.size (), 0);
}
// A shape added by the menu, at (x, y) of the object, and its text typed at once.
static void diag_add_shape (Box *b, const char *type, int x, int y)
{
	DiagObj *o = diag_obj (b);
	diag_start (b);
	o->ed.tool = dg::T_SHAPE; o->ed.shapeType = type;
	dg::Pt p = diag_point (b, o, x, y);
	dg::ed_down (o->ed, p, 0, 1); dg::ed_up (o->ed, p);
	diag_changed (b, o);
}
static void diag_menu (Box *b, int vx, int vy)
{
	DiagObj *o = diag_obj (b);
	int x = vx - s_ox - b->x, y = vy + g_sy - (g_bannerText ? 48 : 0) - b->y;
	if (o->editing)										// (in the diagram: the editor's choice under the pointer)
	{
		dg::Pt p = diag_point (b, o, x, y);
		dg::text_end (o->ed);
		if (dg::Shape *s = dg::hit_shape (o->ed, p)) { if (!dg::is_sel (o->ed, s->id)) { o->ed.sel = { s->id }; o->ed.selLink.clear (); } }
		else if (dg::Link *l = dg::hit_link (o->ed, p)) { o->ed.sel.clear (); o->ed.selLink = l->id; }
	}
	bool any = !o->ed.sel.empty () || !o->ed.selLink.empty ();
	static const char ITEMS[] = "Modifier le diagramme\0-\0Rectangle\0Rectangle arrondi\0Ellipse\0D\xC3\xA9" "cision\0D\xC3\xA9" "but ou fin\0Texte\0-\0"
		"Relier deux formes\0Supprimer ce qui est choisi\0-\0Ranger en organigramme\0Ranger en logigramme\0-\0Ouvrir dans Diagram\0Copier le diagramme\0-\0Supprimer le diagramme\0";
	char t[800]; int n = 0;
	for (const char *q = ITEMS; *q; q += strlen (q) + 1) { const char *tr = TR (q); size_t l = strlen (tr); if (n + (int) l + 2 >= (int) sizeof t) break; memcpy (t + n, tr, l + 1); n += (int) l + 1; }
	t[n] = 0;
	long k = ui_popup_local (vx + g_pvx, vy + g_pvy, (long) t, 280);
	static const char *const TYPES[] = { "basic.rect", "basic.rounded", "basic.ellipse", "flow.decision", "flow.terminator", "basic.text" };
	if (k == 0) diag_start (b);
	else if (k >= 2 && k <= 7) diag_add_shape (b, TYPES[k - 2], wclamp (x, 40, wmax (40, b->w - 40)), wclamp (y, 30, wmax (30, b->h - 30)));
	else if (k == 9) { diag_start (b); o->ed.tool = dg::T_LINK; }
	else if (k == 10 && any) { diag_start (b); dg::ed_delete (o->ed); diag_changed (b, o); }
	else if (k == 12 || k == 13)
	{
		dg::Page &pg = o->doc.pages[0];
		dg::ed_commit (o->ed);
		if (k == 12)
		{
			std::string root = o->ed.sel.empty () ? "" : o->ed.sel[0];
			if (root.empty ()) for (const dg::Shape &s : pg.shapes) { bool in = false; for (const dg::Link &l : pg.links) if (l.to == s.id) in = true; if (!in && dg::layable (s)) { root = s.id; break; } }
			if (!root.empty ()) dg::layout_tree (pg, root);
		}
		else dg::layout_layers (pg, 40, 40);
		diag_refit (b, o);
		diag_save (b);
		page_touch ();
	}
	else if (k == 15) diag_open_in_app (b);
	else if (k == 16) diag_copy (b);
	else if (k == 18) { diag_stop (b); obj_delete (); }
	ui_view_dirty (g_pview);
}

// The diagram's texts (the search's).
static std::string diag_text (Box *b)
{
	DiagObj *o = diag_obj (b);
	std::string t;
	for (const dg::Page &p : o->doc.pages) { for (const dg::Shape &s : p.shapes) if (!s.text.empty ()) t += s.text + "\n"; for (const dg::Link &l : p.links) if (!l.label.empty ()) t += l.label + "\n"; }
	return t;
}

} // namespace fo

#endif
