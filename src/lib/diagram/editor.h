//
// editor.h -- the mouse and the keys on a page (docs/DESIGN-DIAGRAMMES.md §14.2, §5): choose, move (the grid, the
// alignment guides), resize, link (from a shape's port or edge to another's: magnetic), the text edited in place, undo,
// copy and paste. The app Diagram and Folio's Diagram object give it the page's points (their view's, zoomed and
// scrolled back), the keys (K_*), and draw what draw_overlay gives on their Canvas after draw_page.
//
#ifndef DG_EDITOR_H
#define DG_EDITOR_H

#include "svgio.h"

namespace dg {

enum { T_SELECT, T_SHAPE, T_LINK, T_TEXT };				// the tools
enum { K_NONE, K_LEFT, K_RIGHT, K_UP, K_DOWN, K_DELETE, K_BACKSPACE, K_ENTER, K_ESC, K_HOME, K_END, K_TAB, K_F2, K_CHAR };
enum { MOD_SHIFT = 1, MOD_CTRL = 2, MOD_ALT = 4 };
enum { EM_NONE, EM_MOVE, EM_RESIZE, EM_MARQUEE, EM_CREATE, EM_LINK, EM_LINKEND };
static const unsigned ACCENT = 0x2F6FD0;					// (the overlay's: the app maps it to its theme's accent)

struct Editor
{
	Doc *doc;
	int page;
	float zoom;					// screen px per page px (the handles keep their size on screen)
	int tool;
	std::string shapeType;				// T_SHAPE: what is drawn
	std::vector<std::string> sel;			// the shapes chosen
	std::string selLink;				// ... or a link
	// the hover: a shape under the pointer, its port near it (the ports are shown)
	std::string hover; int hoverPort;
	// a drag
	int mode, handle;
	Pt down, last;
	std::vector<Rect> orig;
	bool changed;
	Page before;					// (the page at the drag's start: undone as one action)
	Link drag;					// EM_LINK: the link being drawn; EM_LINKEND: its end moved (which: handle 0 / 1)
	Rect marquee;
	std::vector<std::pair<int, float>> guides;	// (axis 0: x = v, 1: y = v)
	// the text edited in place
	std::string editId; bool editLink; std::string text, text0; int caret;
	// undo
	std::vector<Page> undo, redo;

	Page &pg () { return doc->pages[(size_t) page]; }
};
static void ed_init (Editor &e, Doc *d)
{
	e.doc = d; e.page = 0; e.zoom = 1; e.tool = T_SELECT; e.shapeType = "flow.process"; e.hoverPort = -1;
	e.mode = EM_NONE; e.handle = -1; e.changed = false; e.editLink = false; e.caret = 0;
	e.down = e.last = { 0, 0 }; e.marquee = { 0, 0, 0, 0 };
}
static bool is_sel (const Editor &e, const std::string &id) { for (const std::string &s : e.sel) if (s == id) return true; return false; }

// ---- undo: a page's copies -------------------------------------------------------------------------------------------
static void ed_push (Editor &e, const Page &before)
{
	e.undo.push_back (before);
	if (e.undo.size () > 100) e.undo.erase (e.undo.begin ());
	e.redo.clear ();
}
static void ed_commit (Editor &e) { ed_push (e, e.pg ()); }		// (before a change: the page as it is)
static bool ed_undo (Editor &e)
{
	if (e.undo.empty ()) return false;
	e.redo.push_back (e.pg ()); e.pg () = e.undo.back (); e.undo.pop_back ();
	e.sel.clear (); e.selLink.clear (); e.editId.clear ();
	return true;
}
static bool ed_redo (Editor &e)
{
	if (e.redo.empty ()) return false;
	e.undo.push_back (e.pg ()); e.pg () = e.redo.back (); e.redo.pop_back ();
	e.sel.clear (); e.selLink.clear (); e.editId.clear ();
	return true;
}

// ---- hit tests -------------------------------------------------------------------------------------------------------
static Shape *hit_shape (Editor &e, Pt p, const std::string &except = "")
{
	Page &pg = e.pg ();
	for (size_t i = pg.shapes.size (); i-- > 0; )
	{
		Shape &s = pg.shapes[i];
		if (s.id == except) continue;
		if (s.type == "basic.container")			// (a container: its title bar and its border only)
		{
			Rect r = s.r;
			if (r.has (p) && (p.y < r.y + 28 || p.x < r.x + 6 / e.zoom || p.x > r.r () - 6 / e.zoom || p.y > r.b () - 6 / e.zoom)) return &s;
			continue;
		}
		if (s.r.grow (2 / e.zoom).has (p)) return &s;
	}
	return 0;
}
static float seg_dist (Pt p, Pt a, Pt b)
{
	float dx = b.x - a.x, dy = b.y - a.y, l = dx * dx + dy * dy, t = l > 0 ? ((p.x - a.x) * dx + (p.y - a.y) * dy) / l : 0;
	t = fmaxf (0, fminf (1, t));
	return dist (p, { a.x + dx * t, a.y + dy * t });
}
static Link *hit_link (Editor &e, Pt p)
{
	Page &pg = e.pg ();
	float tol = 5 / e.zoom;
	for (size_t i = pg.links.size (); i-- > 0; )
	{
		Link &l = pg.links[i];
		if (l.route == ROUTE_CURVE && l.path.size () == 4)
		{
			Pt prev = l.path[0];
			for (int k = 1; k <= 24; k++) { Pt q = cubic_at (l.path, k / 24.0f); if (seg_dist (p, prev, q) < tol) return &l; prev = q; }
			continue;
		}
		for (size_t k = 1; k < l.path.size (); k++) if (seg_dist (p, l.path[k - 1], l.path[k]) < tol) return &l;
	}
	return 0;
}
// The resize handles of the one shape chosen: 0..7 (corners and middles, clockwise from the top left), -1 none.
static void handle_points (const Rect &r, Pt *h)
{
	h[0] = { r.x, r.y }; h[1] = { r.cx (), r.y }; h[2] = { r.r (), r.y }; h[3] = { r.r (), r.cy () };
	h[4] = { r.r (), r.b () }; h[5] = { r.cx (), r.b () }; h[6] = { r.x, r.b () }; h[7] = { r.x, r.cy () };
}
static int hit_handle (Editor &e, Pt p)
{
	if (e.sel.size () != 1) return -1;
	Shape *s = e.pg ().shape (e.sel[0]);
	if (!s || s->locked) return -1;
	Pt h[8]; handle_points (s->r, h);
	for (int i = 0; i < 8; i++) if (fabsf (p.x - h[i].x) <= 5 / e.zoom && fabsf (p.y - h[i].y) <= 5 / e.zoom) return i;
	return -1;
}
// The port of shape s nearest to p, within r (page px): its index, -1 none.
static int near_port (const Shape &s, Pt p, float r)
{
	Port pt[8]; int n = shape_ports (s, pt), best = -1;
	for (int i = 0; i < n; i++) { float d = dist (p, pt[i].at); if (d <= r) { r = d; best = i; } }
	return best;
}

// ---- snapping: the grid, the guides (the edges and middles of the other shapes) ----------------------------------------
static Rect snap_rect (Editor &e, Rect r, bool move)
{
	e.guides.clear ();
	Page &pg = e.pg ();
	float tol = 6 / e.zoom, bx = 1e9f, by = 1e9f, gx = 0, gy = 0;
	float xs[3] = { r.x, r.cx (), r.r () }, ys[3] = { r.y, r.cy (), r.b () };
	for (const Shape &o : pg.shapes)
	{
		if (is_sel (e, o.id)) continue;
		float ox[3] = { o.r.x, o.r.cx (), o.r.r () }, oy[3] = { o.r.y, o.r.cy (), o.r.b () };
		for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++)
		{
			if ((move || i != 1) && fabsf (xs[i] - ox[j]) < tol && fabsf (xs[i] - ox[j]) < fabsf (bx)) { bx = ox[j] - xs[i]; gx = ox[j]; }
			if ((move || i != 1) && fabsf (ys[i] - oy[j]) < tol && fabsf (ys[i] - oy[j]) < fabsf (by)) { by = oy[j] - ys[i]; gy = oy[j]; }
		}
	}
	if (fabsf (bx) < 1e8f) { if (move) r.x += bx; e.guides.push_back ({ 0, gx }); }
	else if (pg.grid > 0 && move) r.x = roundf (r.x / pg.grid) * pg.grid;
	if (fabsf (by) < 1e8f) { if (move) r.y += by; e.guides.push_back ({ 1, gy }); }
	else if (pg.grid > 0 && move) r.y = roundf (r.y / pg.grid) * pg.grid;
	return r;
}

// ---- the text edited in place --------------------------------------------------------------------------------------
static void text_begin (Editor &e, const std::string &id, bool link)
{
	e.editId = id; e.editLink = link;
	if (link) { Link *l = e.pg ().link (id); e.text = l ? l->label : ""; }
	else { Shape *s = e.pg ().shape (id); e.text = s ? s->text : ""; }
	e.caret = (int) e.text.size ();
	e.text0 = e.text;
	e.before = e.pg ();
}
static void text_apply (Editor &e)					// (shown as it is typed)
{
	if (e.editLink) { if (Link *l = e.pg ().link (e.editId)) l->label = e.text; }
	else if (Shape *s = e.pg ().shape (e.editId)) s->text = e.text;
}
static void text_end (Editor &e)
{
	if (e.editId.empty ()) return;
	text_apply (e);
	if (e.text != e.text0) ed_push (e, e.before);			// (a change: one action)
	e.editId.clear ();
}
static int utf8_prev (const std::string &s, int i) { if (i <= 0) return 0; i--; while (i > 0 && ((unsigned char) s[(size_t) i] & 0xC0) == 0x80) i--; return i; }
static int utf8_next (const std::string &s, int i) { int n = (int) s.size (); if (i >= n) return n; i++; while (i < n && ((unsigned char) s[(size_t) i] & 0xC0) == 0x80) i++; return i; }

// ---- the mouse -------------------------------------------------------------------------------------------------------
static Rect sel_bounds (Editor &e)
{
	Rect b = { 0, 0, 0, 0 }; bool any = false;
	for (const std::string &id : e.sel)
		if (const Shape *s = e.pg ().shape (id))
		{
			if (!any) { b = s->r; any = true; continue; }
			float x0 = fminf (b.x, s->r.x), y0 = fminf (b.y, s->r.y), x1 = fmaxf (b.r (), s->r.r ()), y1 = fmaxf (b.b (), s->r.b ());
			b = { x0, y0, x1 - x0, y1 - y0 };
		}
	return b;
}
static Shape &add_shape (Editor &e, const std::string &type, Rect r)
{
	Shape s = shape_new (*e.doc, type, r, "");
	if (type == "flow.decision" || type == "basic.diamond") { s.st.fill = 0xFFF1D6; s.st.line = 0xB07A00; }
	else if (type == "flow.terminator") { s.st.fill = 0xE3F4EA; s.st.line = 0x1E8A5A; }
	else if (type == "basic.note") { s.st.fill = 0xFFF8C5; s.st.line = 0xB07A00; }
	else if (type == "basic.text") { s.st.fill = NONE; s.st.line = NONE; }
	else if (type == "basic.container") { s.st.fill = 0xF4F6F9; s.st.line = 0x8A93A0; s.st.valign = VA_TOP; }
	e.pg ().shapes.push_back (s);
	return e.pg ().shapes.back ();
}
// A press at p (page px). clicks: 1, 2 (a double click).
static void ed_down (Editor &e, Pt p, int mods, int clicks)
{
	Page &pg = e.pg ();
	e.down = e.last = p; e.changed = false; e.guides.clear ();
	if (!e.editId.empty ())
	{
		Shape *es = e.editLink ? 0 : pg.shape (e.editId);
		if (es && es->r.has (p)) return;					// (in the text: the caret stays at its end)
		text_end (e);
	}
	e.before = pg;
	if (e.tool == T_SHAPE || e.tool == T_TEXT)
	{
		e.mode = EM_CREATE;
		e.marquee = { p.x, p.y, 0, 0 };
		return;
	}
	Shape *under = hit_shape (e, p);
	int port = under ? near_port (*under, p, 7 / e.zoom) : -1;
	if (e.tool == T_LINK || (port >= 0 && e.tool == T_SELECT && !(mods & MOD_SHIFT) && !is_sel (e, under->id)))
	{
		e.drag = link_new (*e.doc, under ? under->id : "", "");
		e.doc->nextId--;							// (an id taken for good only if the link is made)
		e.drag.fromPort = under ? (port >= 0 ? port : PORT_AUTO) : PORT_AUTO;
		e.drag.p0 = e.drag.p1 = p; e.drag.route = pg.defRoute;
		e.mode = EM_LINK;
		return;
	}
	int h = hit_handle (e, p);
	if (h >= 0) { e.mode = EM_RESIZE; e.handle = h; e.orig = { pg.shape (e.sel[0])->r }; return; }
	if (!e.selLink.empty ())							// (a chosen link's ends: moved, attached again)
		if (Link *l = pg.link (e.selLink))
			if (l->path.size () >= 2)
				for (int k = 0; k < 2; k++)
					if (dist (p, k ? l->path.back () : l->path.front ()) < 6 / e.zoom) { e.mode = EM_LINKEND; e.handle = k; e.drag = *l; return; }
	if (under)
	{
		if (clicks >= 2 && !under->locked) { e.sel = { under->id }; e.selLink.clear (); text_begin (e, under->id, false); e.mode = EM_NONE; return; }
		e.selLink.clear ();
		if (mods & MOD_SHIFT) { if (is_sel (e, under->id)) { e.sel.erase (std::find (e.sel.begin (), e.sel.end (), under->id)); e.mode = EM_NONE; return; } e.sel.push_back (under->id); }
		else if (!is_sel (e, under->id)) e.sel = { under->id };
		e.orig.clear ();
		for (const std::string &id : e.sel) e.orig.push_back (pg.shape (id)->r);
		e.mode = under->locked ? EM_NONE : EM_MOVE;
		return;
	}
	if (Link *l = hit_link (e, p))
	{
		e.sel.clear (); e.selLink = l->id; e.mode = EM_NONE;
		if (clicks >= 2) text_begin (e, l->id, true);
		return;
	}
	if (!(mods & MOD_SHIFT)) { e.sel.clear (); e.selLink.clear (); }
	e.mode = EM_MARQUEE; e.marquee = { p.x, p.y, 0, 0 };
}
// The pointer moved (pressed: a drag).
static void ed_move (Editor &e, Pt p, bool pressed)
{
	Page &pg = e.pg ();
	if (!pressed || e.mode == EM_NONE)
	{
		Shape *s = hit_shape (e, p);
		e.hover = s ? s->id : ""; e.hoverPort = s ? near_port (*s, p, 7 / e.zoom) : -1;
		return;
	}
	float dx = p.x - e.down.x, dy = p.y - e.down.y;
	if (!e.changed && fabsf (dx) * e.zoom < 3 && fabsf (dy) * e.zoom < 3) return;		// (a click, not yet a drag)
	e.changed = true; e.last = p;
	switch (e.mode)
	{
	case EM_MOVE:
	{
		Rect b0 = { 0, 0, 0, 0 };
		for (size_t i = 0; i < e.orig.size (); i++) { const Rect &o = e.orig[i]; if (!i) b0 = o; else { float x0 = fminf (b0.x, o.x), y0 = fminf (b0.y, o.y); b0 = { x0, y0, fmaxf (b0.r (), o.r ()) - x0, fmaxf (b0.b (), o.b ()) - y0 }; } }
		Rect moved = snap_rect (e, { b0.x + dx, b0.y + dy, b0.w, b0.h }, true);
		float sx = moved.x - b0.x, sy = moved.y - b0.y;
		for (size_t i = 0; i < e.sel.size () && i < e.orig.size (); i++)
			if (Shape *s = pg.shape (e.sel[i])) { s->r.x = e.orig[i].x + sx; s->r.y = e.orig[i].y + sy; }
		route_some (pg, e.sel);
		break;
	}
	case EM_RESIZE:
	{
		Shape *s = pg.shape (e.sel[0]);
		if (!s) break;
		Rect o = e.orig[0];
		float x0 = o.x, y0 = o.y, x1 = o.r (), y1 = o.b ();
		int h = e.handle;
		if (h == 0 || h == 6 || h == 7) x0 = fminf (o.x + dx, x1 - 8);
		if (h == 2 || h == 3 || h == 4) x1 = fmaxf (o.r () + dx, x0 + 8);
		if (h == 0 || h == 1 || h == 2) y0 = fminf (o.y + dy, y1 - 8);
		if (h == 4 || h == 5 || h == 6) y1 = fmaxf (o.b () + dy, y0 + 8);
		if (pg.grid > 0) { float g = pg.grid / 2; x0 = roundf (x0 / g) * g; y0 = roundf (y0 / g) * g; x1 = roundf (x1 / g) * g; y1 = roundf (y1 / g) * g; }
		if (x1 - x0 < 8) x1 = x0 + 8;
		if (y1 - y0 < 8) y1 = y0 + 8;
		s->r = { x0, y0, x1 - x0, y1 - y0 };
		route_some (pg, e.sel);
		break;
	}
	case EM_MARQUEE: case EM_CREATE:
		e.marquee = { fminf (e.down.x, p.x), fminf (e.down.y, p.y), fabsf (dx), fabsf (dy) };
		break;
	case EM_LINK: case EM_LINKEND:
	{
		Shape *s = hit_shape (e, p, e.mode == EM_LINK ? e.drag.from : "");
		int port = s ? near_port (*s, p, 16 / e.zoom) : -1;
		e.hover = s ? s->id : ""; e.hoverPort = port;
		bool atEnd = e.mode == EM_LINK || e.handle == 1;
		if (atEnd) { e.drag.to = s ? s->id : ""; e.drag.toPort = s ? (port >= 0 ? port : PORT_AUTO) : PORT_AUTO; e.drag.p1 = p; }
		else { e.drag.from = s ? s->id : ""; e.drag.fromPort = s ? (port >= 0 ? port : PORT_AUTO) : PORT_AUTO; e.drag.p0 = p; }
		std::vector<Rect> ob; route_obstacles (pg, ob);
		route_link (pg, e.drag, ob);
		break;
	}
	}
}
// The press ended.
static void ed_up (Editor &e, Pt p)
{
	Page &pg = e.pg ();
	int mode = e.mode;
	e.mode = EM_NONE; e.guides.clear ();
	if (mode == EM_CREATE)
	{
		Rect r = e.marquee;
		bool text = e.tool == T_TEXT;
		if (!e.changed || r.w < 8 || r.h < 8) r = text ? Rect { p.x, p.y - 12, 160, 28 } : Rect { p.x - 60, p.y - 30, 120, 60 };	// (a click: its usual size)
		if (pg.grid > 0 && !text) { r.x = roundf (r.x / pg.grid) * pg.grid; r.y = roundf (r.y / pg.grid) * pg.grid; }
		Shape &s = add_shape (e, text ? "basic.text" : e.shapeType, r);
		if (text) { s.st.align = AL_LEFT; }
		std::string id = s.id;
		ed_push (e, e.before);
		e.sel = { id }; e.selLink.clear ();
		e.tool = T_SELECT;
		text_begin (e, id, false);					// (its text typed at once)
		return;
	}
	if (mode == EM_MARQUEE)
	{
		if (e.changed)
			for (const Shape &s : pg.shapes)
				if (s.r.x >= e.marquee.x && s.r.y >= e.marquee.y && s.r.r () <= e.marquee.r () && s.r.b () <= e.marquee.b () && !is_sel (e, s.id)) e.sel.push_back (s.id);
		e.marquee = { 0, 0, 0, 0 };
		return;
	}
	if (mode == EM_LINK)
	{
		if (!e.changed || (e.drag.from.empty () && e.drag.to.empty () && dist (e.drag.p0, e.drag.p1) < 10)) return;
		if (!e.drag.from.empty () && e.drag.from == e.drag.to) return;
		Link l = e.drag; l.id = e.doc->new_id ('k');
		pg.links.push_back (l);
		route_all (pg);
		ed_push (e, e.before);
		e.sel.clear (); e.selLink = l.id; e.tool = T_SELECT;
		return;
	}
	if (mode == EM_LINKEND)
	{
		if (!e.changed) return;
		if (Link *l = pg.link (e.drag.id)) { l->from = e.drag.from; l->fromPort = e.drag.fromPort; l->p0 = e.drag.p0; l->to = e.drag.to; l->toPort = e.drag.toPort; l->p1 = e.drag.p1; }
		route_all (pg);
		ed_push (e, e.before);
		return;
	}
	if ((mode == EM_MOVE || mode == EM_RESIZE) && e.changed) { route_all (pg); ed_push (e, e.before); }
}

// ---- the keys --------------------------------------------------------------------------------------------------------
static void ed_delete (Editor &e)
{
	Page &pg = e.pg ();
	if (e.sel.empty () && e.selLink.empty ()) return;
	ed_commit (e);
	for (size_t i = pg.links.size (); i-- > 0; )
	{
		const Link &l = pg.links[i];
		if (l.id == e.selLink || is_sel (e, l.from) || is_sel (e, l.to)) pg.links.erase (pg.links.begin () + (long) i);
	}
	for (size_t i = pg.shapes.size (); i-- > 0; ) if (is_sel (e, pg.shapes[i].id)) pg.shapes.erase (pg.shapes.begin () + (long) i);
	e.sel.clear (); e.selLink.clear ();
	route_all (pg);
}
// The selection as a diagram of its own (the clipboard's x-diagram; also an SVG any app pastes as an image).
static std::string ed_copy (Editor &e)
{
	if (e.sel.empty ()) return "";
	Doc d = doc_new (); d.nextId = e.doc->nextId;
	Page &p = d.pages[0];
	Rect b = sel_bounds (e);
	p.w = b.w + 40; p.h = b.h + 40;
	for (const Shape &s : e.pg ().shapes) if (is_sel (e, s.id)) { Shape c = s; c.r.x -= b.x - 20; c.r.y -= b.y - 20; c.parent.clear (); p.shapes.push_back (c); }
	for (const Link &l : e.pg ().links) if (is_sel (e, l.from) && is_sel (e, l.to)) p.links.push_back (l);
	return svg_write (d);
}
// A diagram pasted: its shapes and links, with new ids, at `at` (their box's top left), chosen.
static bool ed_paste (Editor &e, const std::string &svg, Pt at)
{
	Doc d;
	if (!svg_read (svg.data (), svg.size (), d) || d.pages.empty ()) return false;
	Page &src = d.pages[0], &pg = e.pg ();
	if (src.shapes.empty ()) return false;
	ed_commit (e);
	float x0 = 1e9f, y0 = 1e9f;
	for (const Shape &s : src.shapes) { x0 = fminf (x0, s.r.x); y0 = fminf (y0, s.r.y); }
	std::vector<std::pair<std::string, std::string>> ids;
	e.sel.clear (); e.selLink.clear ();
	for (Shape s : src.shapes)
	{
		std::string nid = e.doc->new_id ('s');
		ids.push_back ({ s.id, nid });
		s.id = nid; s.r.x += at.x - x0; s.r.y += at.y - y0; s.layer = pg.layers.empty () ? "" : pg.layers[0].id;
		pg.shapes.push_back (s); e.sel.push_back (nid);
	}
	auto map = [&] (const std::string &id) { for (const auto &kv : ids) if (kv.first == id) return kv.second; return std::string (); };
	for (Link l : src.links) { l.id = e.doc->new_id ('k'); l.from = map (l.from); l.to = map (l.to); l.layer = pg.layers.empty () ? "" : pg.layers[0].id; pg.links.push_back (l); }
	route_all (pg);
	return true;
}
// A key (K_*; K_CHAR: ch, a character as UTF-8). -> true: taken.
static bool ed_key (Editor &e, int key, const std::string &ch, int mods)
{
	Page &pg = e.pg ();
	if (!e.editId.empty ())								// the text edited in place
	{
		switch (key)
		{
		case K_ESC: text_end (e); return true;
		case K_ENTER: if (mods & MOD_CTRL) { text_end (e); return true; } e.text.insert ((size_t) e.caret, "\n"); e.caret++; break;
		case K_BACKSPACE: if (e.caret > 0) { int p = utf8_prev (e.text, e.caret); e.text.erase ((size_t) p, (size_t) (e.caret - p)); e.caret = p; } break;
		case K_DELETE: if (e.caret < (int) e.text.size ()) { int n = utf8_next (e.text, e.caret); e.text.erase ((size_t) e.caret, (size_t) (n - e.caret)); } break;
		case K_LEFT: e.caret = utf8_prev (e.text, e.caret); break;
		case K_RIGHT: e.caret = utf8_next (e.text, e.caret); break;
		case K_HOME: { int p = e.caret; while (p > 0 && e.text[(size_t) p - 1] != '\n') p--; e.caret = p; break; }
		case K_END: { int p = e.caret; while (p < (int) e.text.size () && e.text[(size_t) p] != '\n') p++; e.caret = p; break; }
		case K_CHAR: e.text.insert ((size_t) e.caret, ch); e.caret += (int) ch.size (); break;
		default: return false;
		}
		text_apply (e);
		return true;
	}
	switch (key)
	{
	case K_DELETE: case K_BACKSPACE: ed_delete (e); return true;
	case K_ESC: e.sel.clear (); e.selLink.clear (); e.tool = T_SELECT; return true;
	case K_F2: case K_ENTER:
		if (e.sel.size () == 1) { text_begin (e, e.sel[0], false); return true; }
		if (!e.selLink.empty ()) { text_begin (e, e.selLink, true); return true; }
		return false;
	case K_LEFT: case K_RIGHT: case K_UP: case K_DOWN:
	{
		if (e.sel.empty ()) return false;
		float step = (mods & MOD_SHIFT) ? 10 : 1, dx = key == K_LEFT ? -step : key == K_RIGHT ? step : 0, dy = key == K_UP ? -step : key == K_DOWN ? step : 0;
		ed_commit (e);
		for (const std::string &id : e.sel) if (Shape *s = pg.shape (id)) if (!s->locked) { s->r.x += dx; s->r.y += dy; }
		route_all (pg);
		return true;
	}
	case K_CHAR:
		if (mods & MOD_CTRL)
		{
			char c = ch.empty () ? 0 : (char) (ch[0] | 0x20);
			if (c == 'z') { ed_undo (e); route_all (e.pg ()); return true; }
			if (c == 'y') { ed_redo (e); route_all (e.pg ()); return true; }
			if (c == 'a') { e.sel.clear (); e.selLink.clear (); for (const Shape &s : pg.shapes) e.sel.push_back (s.id); return true; }
			if (c == 'd' && !e.sel.empty ()) { Rect b = sel_bounds (e); std::string c2 = ed_copy (e); ed_paste (e, c2, { b.x + 20, b.y + 20 }); return true; }
			return false;
		}
		if (e.sel.size () == 1 && !ch.empty () && (unsigned char) ch[0] >= ' ')		// (typing on a shape: its text, anew)
		{
			text_begin (e, e.sel[0], false);
			e.text = ch; e.caret = (int) ch.size ();
			text_apply (e);
			return true;
		}
		return false;
	default: return false;
	}
}

// ---- what the editor draws over the page -----------------------------------------------------------------------------
// The caret of the text edited: (x, top) and its height (page px).
static bool caret_place (Editor &e, Canvas &cv, Pt *at, float *h)
{
	if (e.editId.empty ()) return false;
	Rect box; Style st;
	if (e.editLink)
	{
		Link *l = e.pg ().link (e.editId);
		if (!l || l->path.size () < 2) return false;
		Pt c = l->route == ROUTE_CURVE && l->path.size () == 4 ? cubic_at (l->path, l->labelAt) : poly_at (l->path, l->labelAt);
		st = l->st; box = { c.x - 80, c.y - st.fontSize, 160, st.fontSize * 2 };
	}
	else
	{
		Shape *s = e.pg ().shape (e.editId);
		if (!s) return false;
		st = s->st; box = shape_text_rect (*s);
	}
	// (the lines as draw_text_box makes them; the caret's line: the one its byte falls in)
	std::vector<std::string> lines;
	wrap_text (cv, e.text, st.fontSize, st.bold, box.w, lines);
	float lh = st.fontSize * 1.3f, hh = lh * (float) lines.size ();
	float y = st.valign == VA_TOP ? box.y : st.valign == VA_BOTTOM ? box.b () - hh : box.cy () - hh / 2;
	int left = e.caret;
	size_t li = 0, pos = 0;
	for (; li < lines.size (); li++)
	{
		size_t n = lines[li].size ();
		while (pos < e.text.size () && (e.text[pos] == ' ' || e.text[pos] == '\n') && (int) pos < left && e.text.compare (pos, n, lines[li]) != 0) pos++;
		if ((int) (pos + n) >= left || li + 1 == lines.size ()) break;
		pos += n;
	}
	if (li >= lines.size ()) li = lines.empty () ? 0 : lines.size () - 1;
	std::string line = lines.empty () ? "" : lines[li];
	int inLine = left - (int) pos; if (inLine < 0) inLine = 0; if (inLine > (int) line.size ()) inLine = (int) line.size ();
	float w = cv.text_width (line, st.fontSize, st.bold), pre = cv.text_width (line.substr (0, (size_t) inLine), st.fontSize, st.bold);
	float x0 = st.align == AL_LEFT ? box.x : st.align == AL_RIGHT ? box.r () - w : box.cx () - w / 2;
	*at = { x0 + pre, y + lh * (float) li + (lh - st.fontSize * 1.2f) / 2 };
	*h = st.fontSize * 1.2f;
	return true;
}
static void draw_overlay (Editor &e, Canvas &cv, bool caretOn)
{
	Page &pg = e.pg ();
	unsigned acc = cv.color (ACCENT, false);
	float px = 1 / e.zoom;
	auto box = [&] (Rect r, float w, int dash) { Path p; p.move (r.x, r.y); p.line (r.r (), r.y); p.line (r.r (), r.b ()); p.line (r.x, r.b ()); p.close (); cv.stroke (p, acc, w, dash, false); };
	for (const std::pair<int, float> &g : e.guides)				// the guides
	{
		Path p;
		if (g.first == 0) { p.move (g.second, 0); p.line (g.second, pg.h); } else { p.move (0, g.second); p.line (pg.w, g.second); }
		cv.stroke (p, cv.color (0xD93A3F, false), px, DASH_DASHED, false);
	}
	for (const std::string &id : e.sel)						// the shapes chosen
		if (const Shape *s = pg.shape (id))
		{
			box (s->r.grow (2 * px), px, e.sel.size () > 1 ? DASH_DASHED : DASH_NONE);
			if (e.sel.size () == 1 && !s->locked && e.editId.empty ())
			{
				Pt h[8]; handle_points (s->r, h);
				for (int i = 0; i < 8; i++)
				{
					Path q; path_rrect (q, { h[i].x - 4 * px, h[i].y - 4 * px, 8 * px, 8 * px }, 0);
					cv.fill (q, cv.color (0xFFFFFF, true)); cv.stroke (q, acc, 1.5f * px, DASH_NONE, false);
				}
			}
		}
	if (!e.selLink.empty ())							// a link chosen: its ends
		if (const Link *l = pg.link (e.selLink))
			if (l->path.size () >= 2)
				for (Pt q : { l->path.front (), l->path.back () }) { Path c; path_ellipse (c, { q.x - 4 * px, q.y - 4 * px, 8 * px, 8 * px }); cv.fill (c, acc); }
	if (e.mode == EM_LINK || e.mode == EM_LINKEND) draw_link (cv, e.drag, 0xFFFFFF);
	if (!e.hover.empty () && (e.tool == T_LINK || e.mode == EM_LINK || e.mode == EM_LINKEND || e.mode == EM_NONE))	// the ports of the shape under the pointer
		if (const Shape *s = pg.shape (e.hover))
		{
			Port p[8]; int n = shape_ports (*s, p);
			for (int i = 0; i < n; i++)
			{
				float r = (i == e.hoverPort ? 5 : 3.5f) * px;
				Path c; path_ellipse (c, { p[i].at.x - r, p[i].at.y - r, 2 * r, 2 * r });
				cv.fill (c, i == e.hoverPort ? acc : cv.color (0xFFFFFF, true)); cv.stroke (c, acc, 1.2f * px, DASH_NONE, false);
			}
		}
	if ((e.mode == EM_MARQUEE || e.mode == EM_CREATE) && e.changed) box (e.marquee, px, e.mode == EM_MARQUEE ? DASH_DASHED : DASH_NONE);
	Pt at; float h;
	if (caretOn && caret_place (e, cv, &at, &h)) { Path c; path_rrect (c, { at.x, at.y, 1.5f * px, h }, 0); cv.fill (c, cv.color (0x14171C, false)); }
}

} // namespace dg

#endif
