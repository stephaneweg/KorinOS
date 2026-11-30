//
// svgio.h -- the format (docs/DESIGN-DIAGRAMMES.md §14.1, answer 2 of §12 bis): a .diagram.svg is an SVG 1.1 that
// any reader shows (Jet, Vector, a browser: the first page drawn, in Givre's colours, its texts as <text>), with the
// diagram itself in its <metadata>, in the namespace urn:korin:diagram:1 (prefix dg). The data are the truth: on
// reading, the drawing is ignored and the links are routed again.
//
#ifndef DG_SVGIO_H
#define DG_SVGIO_H

#include "render.h"
#include "xml.h"

namespace dg {

// ---- the drawing: an SVG canvas --------------------------------------------------------------------------------------
static std::string svg_num (float v) { char t[32]; snprintf (t, sizeof t, "%.2f", v); size_t n = strlen (t); while (n > 1 && t[n - 1] == '0') t[--n] = 0; if (n > 1 && t[n - 1] == '.') t[--n] = 0; return t; }
static std::string svg_color (unsigned c) { if (c == NONE) return "none"; char t[8]; snprintf (t, sizeof t, "#%06X", c & 0xFFFFFF); return t; }
static unsigned parse_color (const std::string &s, unsigned def)
{
	if (s == "none") return NONE;
	if (s.size () == 7 && s[0] == '#') return (unsigned) strtoul (s.c_str () + 1, 0, 16);
	return def;
}
static std::string svg_d (const Path &p)
{
	std::string d;
	for (size_t i = 0; i < p.pt.size (); i++)
	{
		const Pt &q = p.pt[i];
		switch (p.verb[i])
		{
		case PV_MOVE: d += "M" + svg_num (q.x) + " " + svg_num (q.y); break;
		case PV_LINE: d += "L" + svg_num (q.x) + " " + svg_num (q.y); break;
		case PV_CLOSE: d += "Z"; break;
		case PV_CURVE:
			if (i + 2 < p.pt.size ())
			{
				d += "C" + svg_num (q.x) + " " + svg_num (q.y) + " " + svg_num (p.pt[i + 1].x) + " " + svg_num (p.pt[i + 1].y) + " " + svg_num (p.pt[i + 2].x) + " " + svg_num (p.pt[i + 2].y);
				i += 2;
			}
			break;
		}
	}
	return d;
}
struct SvgCanvas : Canvas
{
	std::string o;
	void fill (const Path &p, unsigned rgb) override { o += "<path d=\"" + svg_d (p) + "\" fill=\"" + svg_color (rgb) + "\"/>\n"; }
	void stroke (const Path &p, unsigned rgb, float w, int dash, bool round) override
	{
		o += "<path d=\"" + svg_d (p) + "\" fill=\"none\" stroke=\"" + svg_color (rgb) + "\" stroke-width=\"" + svg_num (w) + "\"";
		if (dash == DASH_DASHED) o += " stroke-dasharray=\"" + svg_num (w * 4) + " " + svg_num (w * 2.5f) + "\"";
		if (dash == DASH_DOTTED) o += " stroke-dasharray=\"" + svg_num (w) + " " + svg_num (w * 2) + "\"";
		if (round) o += " stroke-linecap=\"round\" stroke-linejoin=\"round\"";
		o += "/>\n";
	}
	void text (float x, float base, const std::string &s, float size, bool bold, bool italic, unsigned rgb, int anchor, float) override
	{
		o += "<text x=\"" + svg_num (x) + "\" y=\"" + svg_num (base) + "\" font-size=\"" + svg_num (size) + "\"";
		if (anchor != AL_LEFT) o += anchor == AL_CENTER ? " text-anchor=\"middle\"" : " text-anchor=\"end\"";
		if (bold) o += " font-weight=\"bold\"";
		if (italic) o += " font-style=\"italic\"";
		o += " fill=\"" + svg_color (rgb) + "\" xml:space=\"preserve\">" + xml_esc (s, false) + "</text>\n";
	}
};

// ---- writing ---------------------------------------------------------------------------------------------------------
static void put_style (std::string &o, const Style &s)
{
	o += " fill=\"" + svg_color (s.fill) + "\" line=\"" + svg_color (s.line) + "\" text=\"" + svg_color (s.text) + "\" lw=\"" + svg_num (s.lineW) + "\" size=\"" + svg_num (s.fontSize) + "\"";
	if (s.dash) o += s.dash == DASH_DASHED ? " dash=\"dashed\"" : " dash=\"dotted\"";
	if (s.rounded) o += " rounded=\"1\"";
	if (s.shadow) o += " shadow=\"1\"";
	if (s.bold) o += " bold=\"1\"";
	if (s.italic) o += " italic=\"1\"";
	if (s.align != AL_CENTER) o += s.align == AL_LEFT ? " align=\"left\"" : " align=\"right\"";
	if (s.valign != VA_MIDDLE) o += s.valign == VA_TOP ? " valign=\"top\"" : " valign=\"bottom\"";
}
static const char *const END_NAMES[] = { "none", "arrow", "open", "diamond", "circle" };
static const char *const ROUTE_NAMES[] = { "orthogonal", "straight", "curved" };
static float q100 (float v) { return roundf (v * 100) / 100; }		// (the places as written: read back the same)
static std::string svg_write (Doc &d)
{
	for (Page &p : d.pages)
	{
		for (Shape &s : p.shapes) s.r = { q100 (s.r.x), q100 (s.r.y), q100 (s.r.w), q100 (s.r.h) };
		for (Link &l : p.links) { l.p0 = { q100 (l.p0.x), q100 (l.p0.y) }; l.p1 = { q100 (l.p1.x), q100 (l.p1.y) }; l.labelAt = q100 (l.labelAt); }
		route_all (p);
	}
	const Page &p1 = d.pages[0];
	std::string o = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<svg xmlns=\"http://www.w3.org/2000/svg\" xmlns:dg=\"urn:korin:diagram:1\"";
	o += " width=\"" + svg_num (p1.w) + "\" height=\"" + svg_num (p1.h) + "\" viewBox=\"0 0 " + svg_num (p1.w) + " " + svg_num (p1.h) + "\">\n<metadata>\n";
	char t[64]; snprintf (t, sizeof t, "%d", d.nextId);
	o += "<dg:diagram version=\"1\" font=\"" + xml_esc (d.font) + "\" next=\"" + t + "\">\n";
	for (const Page &p : d.pages)
	{
		o += " <dg:page id=\"" + xml_esc (p.id) + "\" name=\"" + xml_esc (p.name) + "\" w=\"" + svg_num (p.w) + "\" h=\"" + svg_num (p.h) + "\" grid=\"" + svg_num (p.grid) + "\" links=\"" + ROUTE_NAMES[p.defRoute] + "\">\n";
		for (const Layer &y : p.layers)
			o += "  <dg:layer id=\"" + xml_esc (y.id) + "\" name=\"" + xml_esc (y.name) + "\"" + (y.hidden ? " hidden=\"1\"" : "") + (y.locked ? " locked=\"1\"" : "") + "/>\n";
		for (const Shape &s : p.shapes)
		{
			o += "  <dg:shape id=\"" + xml_esc (s.id) + "\" type=\"" + xml_esc (s.type) + "\" x=\"" + svg_num (s.r.x) + "\" y=\"" + svg_num (s.r.y) + "\" w=\"" + svg_num (s.r.w) + "\" h=\"" + svg_num (s.r.h) + "\"";
			if (!s.layer.empty ()) o += " layer=\"" + xml_esc (s.layer) + "\"";
			if (!s.parent.empty ()) o += " parent=\"" + xml_esc (s.parent) + "\"";
			if (s.locked) o += " locked=\"1\"";
			put_style (o, s.st);
			o += ">";
			if (!s.text.empty ()) o += "<dg:text>" + xml_esc (s.text, false) + "</dg:text>";
			for (const auto &kv : s.data) o += "<dg:data key=\"" + xml_esc (kv.first) + "\">" + xml_esc (kv.second, false) + "</dg:data>";
			o += "</dg:shape>\n";
		}
		for (const Link &l : p.links)
		{
			o += "  <dg:link id=\"" + xml_esc (l.id) + "\"";
			if (!l.from.empty ()) { o += " from=\"" + xml_esc (l.from) + "\""; if (l.fromPort != PORT_AUTO) { snprintf (t, sizeof t, " from-port=\"%d\"", l.fromPort); o += t; } }
			else o += " x0=\"" + svg_num (l.p0.x) + "\" y0=\"" + svg_num (l.p0.y) + "\"";
			if (!l.to.empty ()) { o += " to=\"" + xml_esc (l.to) + "\""; if (l.toPort != PORT_AUTO) { snprintf (t, sizeof t, " to-port=\"%d\"", l.toPort); o += t; } }
			else o += " x1=\"" + svg_num (l.p1.x) + "\" y1=\"" + svg_num (l.p1.y) + "\"";
			o += std::string (" route=\"") + ROUTE_NAMES[l.route] + "\" start=\"" + END_NAMES[l.startEnd] + "\" end=\"" + END_NAMES[l.endEnd] + "\"";
			if (!l.layer.empty ()) o += " layer=\"" + xml_esc (l.layer) + "\"";
			put_style (o, l.st);
			if (l.label.empty ()) { o += "/>\n"; continue; }
			o += "><dg:label at=\"" + svg_num (l.labelAt) + "\">" + xml_esc (l.label, false) + "</dg:label></dg:link>\n";
		}
		o += " </dg:page>\n";
	}
	o += "</dg:diagram>\n</metadata>\n";
	SvgCanvas cv;
	draw_page (cv, p1);
	o += "<g id=\"" + xml_esc (p1.id) + "\" font-family=\"" + xml_esc (d.font) + ", sans-serif\">\n" + cv.o + "</g>\n</svg>\n";
	return o;
}

// ---- reading ---------------------------------------------------------------------------------------------------------
static int name_index (const std::string &s, const char *const *names, int n, int def) { for (int i = 0; i < n; i++) if (s == names[i]) return i; return def; }
static void get_style (const XNode &x, Style &s)
{
	s.fill = parse_color (x.get ("fill"), s.fill); s.line = parse_color (x.get ("line"), s.line); s.text = parse_color (x.get ("text"), s.text);
	s.lineW = x.num ("lw", s.lineW); s.fontSize = x.num ("size", s.fontSize);
	std::string da = x.get ("dash"); s.dash = da == "dashed" ? DASH_DASHED : da == "dotted" ? DASH_DOTTED : DASH_NONE;
	s.rounded = x.inum ("rounded", 0) != 0; s.shadow = x.inum ("shadow", 0) != 0; s.bold = x.inum ("bold", 0) != 0; s.italic = x.inum ("italic", 0) != 0;
	std::string al = x.get ("align"), va = x.get ("valign");
	s.align = al == "left" ? AL_LEFT : al == "right" ? AL_RIGHT : AL_CENTER;
	s.valign = va == "top" ? VA_TOP : va == "bottom" ? VA_BOTTOM : VA_MIDDLE;
}
// A .diagram.svg's bytes -> the diagram. -> false: not one (an SVG without our data: the app may take it as an image).
static bool svg_read (const char *b, size_t n, Doc &d)
{
	XNode root;
	if (!xml_parse (b, n, root) || root.name != "svg") return false;
	const XNode *meta = root.kid ("metadata"), *dia = meta ? meta->kid ("dg:diagram") : 0;
	if (!dia) return false;
	d = Doc ();
	d.version = dia->inum ("version", 1); d.font = dia->get ("font", "DejaVu Sans"); d.nextId = dia->inum ("next", 1);
	for (const XNode &px : dia->kids)
	{
		if (px.name != "dg:page") continue;
		Page p = page_new (px.get ("id", "p1"), px.get ("name"));
		p.layers.clear ();
		p.w = px.num ("w", 1123); p.h = px.num ("h", 794); p.grid = px.num ("grid", 18.9f);
		p.defRoute = name_index (px.get ("links"), ROUTE_NAMES, 3, ROUTE_ORTHO);
		for (const XNode &x : px.kids)
		{
			if (x.name == "dg:layer") p.layers.push_back ({ x.get ("id"), x.get ("name"), x.inum ("hidden", 0) != 0, x.inum ("locked", 0) != 0 });
			else if (x.name == "dg:shape")
			{
				Shape s; s.id = x.get ("id"); s.type = x.get ("type", "basic.rect");
				s.r = { x.num ("x", 0), x.num ("y", 0), fmaxf (4, x.num ("w", 120)), fmaxf (4, x.num ("h", 60)) };
				s.layer = x.get ("layer"); s.parent = x.get ("parent"); s.locked = x.inum ("locked", 0) != 0;
				s.st = style_default (); get_style (x, s.st);
				for (const XNode &k : x.kids)
				{
					if (k.name == "dg:text") s.text = k.text;
					else if (k.name == "dg:data") s.data.push_back ({ k.get ("key"), k.text });
				}
				p.shapes.push_back (s);
			}
			else if (x.name == "dg:link")
			{
				Link l; l.id = x.get ("id"); l.from = x.get ("from"); l.to = x.get ("to");
				l.fromPort = x.inum ("from-port", PORT_AUTO); l.toPort = x.inum ("to-port", PORT_AUTO);
				l.p0 = { x.num ("x0", 0), x.num ("y0", 0) }; l.p1 = { x.num ("x1", 0), x.num ("y1", 0) };
				l.route = name_index (x.get ("route"), ROUTE_NAMES, 3, ROUTE_ORTHO);
				l.startEnd = name_index (x.get ("start"), END_NAMES, 5, END_NONE); l.endEnd = name_index (x.get ("end"), END_NAMES, 5, END_ARROW);
				l.layer = x.get ("layer"); l.st = style_link (); get_style (x, l.st); l.labelAt = 0.5f;
				if (const XNode *lb = x.kid ("dg:label")) { l.label = lb->text; l.labelAt = fminf (1, fmaxf (0, lb->num ("at", 0.5f))); }
				p.links.push_back (l);
			}
		}
		if (p.layers.empty ()) p.layers.push_back ({ "l1", "Calque 1", false, false });
		route_all (p);
		d.pages.push_back (p);
	}
	if (d.pages.empty ()) d.pages.push_back (page_new ("p1", "Page 1"));
	return true;
}

} // namespace dg

#endif
