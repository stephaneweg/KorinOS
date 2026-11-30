//
// model.h -- the diagram's model (docs/DESIGN-DIAGRAMMES.md §14): a document of pages; a page of shapes (a kind from
// shapes.h, a box, a text, a style) and links (from a shape or a point to a shape or a point, routed by route.h).
//
// The engine common to the app Diagram and Folio's Diagram object (src/lib/diagram, namespace dg): plain C++, no
// UIKit, no kit -- it builds and is tested on the host too (tools/diagram/bench.cpp). Units: pixels of the page at
// 96 per inch (an A4 page in landscape: 1123 x 794). Colours: 0xRRGGBB, Givre's values (the paper's); a view in Onyx
// Noir maps them (the app's business, as Folio's doc_color).
//
#ifndef DG_MODEL_H
#define DG_MODEL_H

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

namespace dg {

struct Pt { float x, y; };
struct Rect
{
	float x, y, w, h;
	float cx () const { return x + w / 2; }
	float cy () const { return y + h / 2; }
	float r () const { return x + w; }
	float b () const { return y + h; }
	bool has (Pt p) const { return p.x >= x && p.x <= x + w && p.y >= y && p.y <= y + h; }
	Rect grow (float d) const { return { x - d, y - d, w + 2 * d, h + 2 * d }; }
};
static inline float dist (Pt a, Pt b) { return sqrtf ((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y)); }

// A path: points, each with its verb (as pdfwrite.h's: 0 move to, 1 line to, 2 a cubic Bezier's three points, 3 close).
enum { PV_MOVE, PV_LINE, PV_CURVE, PV_CLOSE };
struct Path
{
	std::vector<Pt> pt;
	std::vector<unsigned char> verb;
	void move (float x, float y) { pt.push_back ({ x, y }); verb.push_back (PV_MOVE); }
	void line (float x, float y) { pt.push_back ({ x, y }); verb.push_back (PV_LINE); }
	void curve (float x1, float y1, float x2, float y2, float x3, float y3)
	{
		pt.push_back ({ x1, y1 }); pt.push_back ({ x2, y2 }); pt.push_back ({ x3, y3 });
		verb.push_back (PV_CURVE); verb.push_back (PV_CURVE); verb.push_back (PV_CURVE);
	}
	void close () { pt.push_back (pt.empty () ? Pt { 0, 0 } : pt.back ()); verb.push_back (PV_CLOSE); }
	bool empty () const { return pt.empty (); }
};

// ---- styles ----------------------------------------------------------------------------------------------------------
enum { DASH_NONE, DASH_DASHED, DASH_DOTTED };
enum { AL_LEFT, AL_CENTER, AL_RIGHT };
enum { VA_TOP, VA_MIDDLE, VA_BOTTOM };
static const unsigned NONE = 0xFF000000u;		// (no fill, no line)
struct Style
{
	unsigned fill, line, text;	// colours (NONE: none)
	float lineW;			// px
	int dash;			// DASH_*
	bool rounded;			// round corners (a rectangle), round line ends and joins
	bool shadow;
	float fontSize;			// px
	bool bold, italic;
	int align, valign;		// AL_*, VA_*
};
static inline Style style_default ()
{
	Style s; s.fill = 0xE4EEFC; s.line = 0x2F6FD0; s.text = 0x14171C; s.lineW = 1.5f; s.dash = DASH_NONE; s.rounded = false;
	s.shadow = false; s.fontSize = 14; s.bold = false; s.italic = false; s.align = AL_CENTER; s.valign = VA_MIDDLE;
	return s;
}
static inline Style style_link ()
{
	Style s = style_default (); s.fill = NONE; s.line = 0x4C5563; s.lineW = 1.5f; s.rounded = true; s.fontSize = 13;
	return s;
}

// ---- shapes and links ------------------------------------------------------------------------------------------------
struct Shape
{
	std::string id;
	std::string type;		// its kind (shapes.h): "basic.rect", "flow.decision"…
	Rect r;
	std::string text;		// (lines separated by '\n')
	Style st;
	std::string layer, parent;	// its layer, its container (a lane, a group): "" none
	bool locked;
	std::vector<std::pair<std::string, std::string>> data;	// (the shape's data: a person's name, function…)
};
enum { ROUTE_ORTHO, ROUTE_STRAIGHT, ROUTE_CURVE };
enum { END_NONE, END_ARROW, END_OPEN, END_DIAMOND, END_CIRCLE };
static const int PORT_AUTO = -1;			// (attached to the shape: the side chosen each time)
struct Link
{
	std::string id;
	std::string from, to;		// shapes' ids ("": a free end, at p0 / p1)
	int fromPort, toPort;		// a port of the shape (shapes.h) or PORT_AUTO
	Pt p0, p1;			// the free ends
	int route;			// ROUTE_*
	int startEnd, endEnd;		// END_*
	Style st;
	std::string label;
	float labelAt;			// (its place: a fraction of the length)
	std::string layer;
	// the route (route.h): the points of its path, from the start to the end
	std::vector<Pt> path;
};
struct Layer { std::string id, name; bool hidden, locked; };
struct Page
{
	std::string id, name;
	float w, h;			// the page's size (px)
	float grid;			// the grid's step (px; 0: none)
	int defRoute;			// a new link's route
	std::vector<Layer> layers;
	std::vector<Shape> shapes;	// (back to front)
	std::vector<Link> links;

	Shape *shape (const std::string &id) { for (Shape &s : shapes) if (s.id == id) return &s; return 0; }
	const Shape *shape (const std::string &id) const { for (const Shape &s : shapes) if (s.id == id) return &s; return 0; }
	Link *link (const std::string &id) { for (Link &l : links) if (l.id == id) return &l; return 0; }
};
struct Doc
{
	int version;
	std::string font;		// the document's font ("DejaVu Sans")
	std::vector<Page> pages;
	int nextId;			// (new ids: "s<n>", "k<n>", "p<n>")

	std::string new_id (char kind) { char t[24]; snprintf (t, sizeof t, "%c%d", kind, nextId++); return t; }
};
static inline Page page_new (const std::string &id, const std::string &name)
{
	Page p; p.id = id; p.name = name; p.w = 1123; p.h = 794; p.grid = 18.9f; p.defRoute = ROUTE_ORTHO;
	p.layers.push_back ({ "l1", "Calque 1", false, false });
	return p;
}
static inline Doc doc_new ()
{
	Doc d; d.version = 1; d.font = "DejaVu Sans"; d.nextId = 1;
	d.pages.push_back (page_new ("p1", "Page 1"));
	d.nextId = 2;
	return d;
}
static inline Shape shape_new (Doc &d, const std::string &type, Rect r, const std::string &text)
{
	Shape s; s.id = d.new_id ('s'); s.type = type; s.r = r; s.text = text; s.st = style_default (); s.layer = "l1"; s.locked = false;
	return s;
}
static inline Link link_new (Doc &d, const std::string &from, const std::string &to)
{
	Link l; l.id = d.new_id ('k'); l.from = from; l.to = to; l.fromPort = l.toPort = PORT_AUTO; l.p0 = l.p1 = { 0, 0 };
	l.route = ROUTE_ORTHO; l.startEnd = END_NONE; l.endEnd = END_ARROW; l.st = style_link (); l.labelAt = 0.5f; l.layer = "l1";
	return l;
}

} // namespace dg

#endif
