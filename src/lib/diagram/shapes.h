//
// shapes.h -- the kinds of shape (docs/DESIGN-DIAGRAMMES.md §14.2): each one's outline in its box, its ports (where a
// link attaches: the middles of the sides, and its own), the area of its text. Libraries "De base" and "Logigramme"
// (the others come with their stages).
//
#ifndef DG_SHAPES_H
#define DG_SHAPES_H

#include "model.h"

namespace dg {

struct Kind { const char *id, *lib, *name; };
static const Kind KINDS[] = {
	{ "basic.rect", "De base", "Rectangle" },
	{ "basic.rounded", "De base", "Rectangle arrondi" },
	{ "basic.ellipse", "De base", "Ellipse" },
	{ "basic.circle", "De base", "Cercle" },
	{ "basic.diamond", "De base", "Losange" },
	{ "basic.triangle", "De base", "Triangle" },
	{ "basic.hexagon", "De base", "Hexagone" },
	{ "basic.parallelogram", "De base", "Parall\xC3\xA9logramme" },
	{ "basic.cylinder", "De base", "Cylindre" },
	{ "basic.note", "De base", "Note" },
	{ "basic.text", "De base", "Texte" },
	{ "basic.container", "De base", "Conteneur" },
	{ "flow.terminator", "Logigramme", "D\xC3\xA9" "but ou fin" },
	{ "flow.process", "Logigramme", "\xC3\x89tape" },
	{ "flow.decision", "Logigramme", "D\xC3\xA9" "cision" },
	{ "flow.data", "Logigramme", "Donn\xC3\xA9" "es" },
	{ "flow.document", "Logigramme", "Document" },
	{ "flow.predefined", "Logigramme", "Sous-processus" },
	{ "flow.manual", "Logigramme", "Saisie manuelle" },
	{ "flow.database", "Logigramme", "Base de donn\xC3\xA9" "es" },
	{ "flow.connector", "Logigramme", "Renvoi" },
	{ "flow.delay", "Logigramme", "Attente" },
};
enum { NKINDS = (int) (sizeof KINDS / sizeof KINDS[0]) };
static inline const Kind *kind_of (const std::string &id) { for (const Kind &k : KINDS) if (id == k.id) return &k; return 0; }

static const float KAPPA = 0.5522847f;			// (a quarter circle by a cubic Bezier)
static inline void path_ellipse (Path &p, Rect r)
{
	float cx = r.cx (), cy = r.cy (), rx = r.w / 2, ry = r.h / 2, kx = rx * KAPPA, ky = ry * KAPPA;
	p.move (cx + rx, cy);
	p.curve (cx + rx, cy + ky, cx + kx, cy + ry, cx, cy + ry);
	p.curve (cx - kx, cy + ry, cx - rx, cy + ky, cx - rx, cy);
	p.curve (cx - rx, cy - ky, cx - kx, cy - ry, cx, cy - ry);
	p.curve (cx + kx, cy - ry, cx + rx, cy - ky, cx + rx, cy);
	p.close ();
}
static inline void path_rrect (Path &p, Rect r, float rad)
{
	rad = fminf (rad, fminf (r.w, r.h) / 2);
	if (rad <= 0.5f) { p.move (r.x, r.y); p.line (r.r (), r.y); p.line (r.r (), r.b ()); p.line (r.x, r.b ()); p.close (); return; }
	float k = rad * (1 - KAPPA);
	p.move (r.x + rad, r.y);
	p.line (r.r () - rad, r.y); p.curve (r.r () - k, r.y, r.r (), r.y + k, r.r (), r.y + rad);
	p.line (r.r (), r.b () - rad); p.curve (r.r (), r.b () - k, r.r () - k, r.b (), r.r () - rad, r.b ());
	p.line (r.x + rad, r.b ()); p.curve (r.x + k, r.b (), r.x, r.b () - k, r.x, r.b () - rad);
	p.line (r.x, r.y + rad); p.curve (r.x, r.y + k, r.x + k, r.y, r.x + rad, r.y);
	p.close ();
}
static inline void path_poly (Path &p, const Pt *pt, int n)
{
	for (int i = 0; i < n; i++) { if (i) p.line (pt[i].x, pt[i].y); else p.move (pt[i].x, pt[i].y); }
	p.close ();
}

// A shape's outline (its fill and its line). detail: its inner lines (a cylinder's rim, a sub-process's bars), stroked only.
static void shape_outline (const Shape &s, Path &out, Path *detail = 0)
{
	const Rect r = s.r;
	const std::string &t = s.type;
	float x = r.x, y = r.y, w = r.w, h = r.h;
	if (t == "basic.ellipse" || t == "basic.circle" || t == "flow.connector") path_ellipse (out, r);
	else if (t == "basic.rounded") path_rrect (out, r, fminf (12, h / 4));
	else if (t == "flow.terminator") path_rrect (out, r, h / 2);
	else if (t == "basic.diamond" || t == "flow.decision") { Pt q[4] = { { x + w / 2, y }, { x + w, y + h / 2 }, { x + w / 2, y + h }, { x, y + h / 2 } }; path_poly (out, q, 4); }
	else if (t == "basic.triangle") { Pt q[3] = { { x + w / 2, y }, { x + w, y + h }, { x, y + h } }; path_poly (out, q, 3); }
	else if (t == "basic.hexagon") { float d = fminf (w / 4, h / 2); Pt q[6] = { { x + d, y }, { x + w - d, y }, { x + w, y + h / 2 }, { x + w - d, y + h }, { x + d, y + h }, { x, y + h / 2 } }; path_poly (out, q, 6); }
	else if (t == "basic.parallelogram" || t == "flow.data") { float d = fminf (w / 5, h * 0.6f); Pt q[4] = { { x + d, y }, { x + w, y }, { x + w - d, y + h }, { x, y + h } }; path_poly (out, q, 4); }
	else if (t == "flow.manual") { Pt q[4] = { { x, y + h * 0.3f }, { x + w, y }, { x + w, y + h }, { x, y + h } }; path_poly (out, q, 4); }
	else if (t == "basic.note") { float d = fminf (16, fminf (w, h) / 3); Pt q[5] = { { x, y }, { x + w - d, y }, { x + w, y + d }, { x + w, y + h }, { x, y + h } }; path_poly (out, q, 5);
		if (detail) { detail->move (x + w - d, y); detail->line (x + w - d, y + d); detail->line (x + w, y + d); } }
	else if (t == "basic.cylinder" || t == "flow.database")
	{
		float e = fminf (h / 4, 14), k = KAPPA;
		out.move (x, y + e);
		out.curve (x, y + e - e * k, x + w / 2 - w / 2 * k, y, x + w / 2, y);
		out.curve (x + w / 2 + w / 2 * k, y, x + w, y + e - e * k, x + w, y + e);
		out.line (x + w, y + h - e);
		out.curve (x + w, y + h - e + e * k, x + w / 2 + w / 2 * k, y + h, x + w / 2, y + h);
		out.curve (x + w / 2 - w / 2 * k, y + h, x, y + h - e + e * k, x, y + h - e);
		out.close ();
		if (detail)
		{
			detail->move (x, y + e);
			detail->curve (x, y + e + e * k, x + w / 2 - w / 2 * k, y + 2 * e, x + w / 2, y + 2 * e);
			detail->curve (x + w / 2 + w / 2 * k, y + 2 * e, x + w, y + e + e * k, x + w, y + e);
		}
	}
	else if (t == "flow.document")
	{
		float a = fminf (h / 6, 10);
		out.move (x, y); out.line (x + w, y); out.line (x + w, y + h - a);
		out.curve (x + w * 0.75f, y + h - 3 * a, x + w * 0.5f, y + h - a, x + w * 0.25f, y + h);	// (a wave at its foot)
		out.curve (x + w * 0.15f, y + h + a * 0.6f, x + w * 0.05f, y + h, x, y + h - a * 0.4f);
		out.close ();
	}
	else if (t == "flow.delay")
	{
		float rr = fminf (h / 2, w / 2), k = KAPPA;
		out.move (x, y); out.line (x + w - rr, y);
		out.curve (x + w - rr + rr * k, y, x + w, y + h / 2 - rr * k, x + w, y + h / 2);
		out.curve (x + w, y + h / 2 + rr * k, x + w - rr + rr * k, y + h, x + w - rr, y + h);
		out.line (x, y + h); out.close ();
	}
	else
	{
		path_rrect (out, r, s.st.rounded ? 8 : 0);
		if (t == "flow.predefined" && detail) { float d = fminf (12, w / 8); detail->move (x + d, y); detail->line (x + d, y + h); detail->move (x + w - d, y); detail->line (x + w - d, y + h); }
		if (t == "basic.container" && detail) { detail->move (x, y + 28); detail->line (x + w, y + 28); }
	}
}

// A shape's ports: n of them (at most 8), each a point on its outline and the way out (a unit vector). The first four:
// north, east, south, west (the middles of its sides, or its corners for a diamond).
enum { PORT_N, PORT_E, PORT_S, PORT_W };
struct Port { Pt at, out; };
static int shape_ports (const Shape &s, Port *p)
{
	const Rect r = s.r;
	float cx = r.cx (), cy = r.cy ();
	float topY = r.y, botY = r.b ();
	if (s.type == "flow.document") botY = r.b () - fminf (r.h / 6, 10) * 0.6f;
	if (s.type == "flow.manual") topY = r.y + r.h * 0.15f;
	float leftX = r.x, rightX = r.r ();
	if (s.type == "basic.parallelogram" || s.type == "flow.data") { float d = fminf (r.w / 5, r.h * 0.6f); leftX = r.x + d / 2; rightX = r.r () - d / 2; }
	if (s.type == "basic.triangle") { leftX = r.x + r.w / 4; rightX = r.r () - r.w / 4; }
	p[0] = { { cx, topY }, { 0, -1 } };
	p[1] = { { rightX, cy }, { 1, 0 } };
	p[2] = { { cx, botY }, { 0, 1 } };
	p[3] = { { leftX, cy }, { -1, 0 } };
	return 4;
}

// The area of a shape's text (its box, inset).
static Rect shape_text_rect (const Shape &s)
{
	Rect r = s.r;
	const std::string &t = s.type;
	if (t == "basic.diamond" || t == "flow.decision") return { r.x + r.w / 4, r.y + r.h / 4, r.w / 2, r.h / 2 };
	if (t == "basic.ellipse" || t == "basic.circle" || t == "flow.connector") return { r.x + r.w * 0.15f, r.y + r.h * 0.15f, r.w * 0.7f, r.h * 0.7f };
	if (t == "basic.triangle") return { r.x + r.w / 4, r.y + r.h / 2, r.w / 2, r.h / 2 - 4 };
	if (t == "basic.parallelogram" || t == "flow.data") { float d = fminf (r.w / 5, r.h * 0.6f); return { r.x + d, r.y + 4, r.w - 2 * d, r.h - 8 }; }
	if (t == "basic.cylinder" || t == "flow.database") { float e = fminf (r.h / 4, 14); return { r.x + 6, r.y + 2 * e, r.w - 12, r.h - 3 * e }; }
	if (t == "flow.document") return { r.x + 6, r.y + 4, r.w - 12, r.h - 4 - fminf (r.h / 6, 10) * 1.5f };
	if (t == "flow.predefined") { float d = fminf (12, r.w / 8); return { r.x + d + 4, r.y + 4, r.w - 2 * d - 8, r.h - 8 }; }
	if (t == "basic.container") return { r.x + 8, r.y + 4, r.w - 16, 24 };
	if (t == "basic.text") return r;
	return { r.x + 8, r.y + 4, r.w - 16, r.h - 8 };
}

// Where the line from inside the shape's box towards `to` leaves its outline (a straight link's end): its box's border,
// or its ellipse's, or its diamond's.
static Pt shape_border_toward (const Shape &s, Pt to)
{
	Rect r = s.r;
	float cx = r.cx (), cy = r.cy (), dx = to.x - cx, dy = to.y - cy;
	if (fabsf (dx) < 1e-3f && fabsf (dy) < 1e-3f) return { cx, cy };
	float t;
	if (s.type == "basic.ellipse" || s.type == "basic.circle" || s.type == "flow.connector")
		t = 1.0f / sqrtf ((dx * dx) / (r.w * r.w / 4) + (dy * dy) / (r.h * r.h / 4));
	else if (s.type == "basic.diamond" || s.type == "flow.decision")
		t = 1.0f / (fabsf (dx) / (r.w / 2) + fabsf (dy) / (r.h / 2));
	else
	{
		float tx = fabsf (dx) > 1e-3f ? (r.w / 2) / fabsf (dx) : 1e9f, ty = fabsf (dy) > 1e-3f ? (r.h / 2) / fabsf (dy) : 1e9f;
		t = fminf (tx, ty);
	}
	if (t > 1) t = 1;
	return { cx + dx * t, cy + dy * t };
}

} // namespace dg

#endif
