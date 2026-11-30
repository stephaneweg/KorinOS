//
// render.h -- a page drawn on a Canvas (docs/DESIGN-DIAGRAMMES.md §14.3): the realisations (SVG here, svgio.h; PDF by
// pdfwrite.h; the app's view by UIKit) fill paths, stroke them, set lines of text. The engine cuts the texts into lines
// (Canvas::text_width), makes the arrows, the rounded corners of the links, the labels.
//
#ifndef DG_RENDER_H
#define DG_RENDER_H

#include "route.h"

namespace dg {

struct Canvas
{
	virtual ~Canvas () {}
	virtual void fill (const Path &p, unsigned rgb) = 0;
	virtual void stroke (const Path &p, unsigned rgb, float w, int dash, bool round) = 0;
	// a line of text at (x, baseline): its left end, its middle or its right end there (anchor: AL_*); w: its width
	// as text_width measured it (a canvas that measures otherwise, SVG's reader, anchors it itself)
	virtual void text (float x, float base, const std::string &s, float size, bool bold, bool italic, unsigned rgb, int anchor, float w) = 0;
	// its width (an estimate of DejaVu Sans's by default: the app measures with UIKit)
	virtual float text_width (const std::string &s, float size, bool bold)
	{
		float w = 0;
		for (size_t i = 0; i < s.size (); i++)
		{
			unsigned char c = (unsigned char) s[i];
			if ((c & 0xC0) == 0x80) continue;
			w += c == ' ' ? 0.318f : c == 'i' || c == 'l' || c == 'j' || c == '.' || c == ',' || c == ':' || c == '\'' ? 0.28f
			   : c == 'm' || c == 'w' || c == 'M' || c == 'W' ? 0.86f : c >= 'A' && c <= 'Z' ? 0.7f : c >= '0' && c <= '9' ? 0.636f : 0.6f;
		}
		return w * size * (bold ? 1.08f : 1.0f);
	}
	// the colour of the document's colour c as shown (a view in Onyx Noir maps them; the paper: as it is)
	virtual unsigned color (unsigned c, bool fill) { (void) fill; return c; }
};

// ---- for canvases that only fill polygons and draw segments (the app's view: ui_vp_poly, ui_vp_line) ----------------
// A path as polylines (its curves cut in pieces of about `tol` px); closed ones end on their first point.
static void flatten (const Path &p, std::vector<std::vector<Pt>> &out, float tol = 0.5f)
{
	out.clear ();
	for (size_t i = 0; i < p.pt.size (); i++)
	{
		unsigned char v = p.verb[i];
		if (v == PV_MOVE || out.empty ()) { out.push_back ({ p.pt[i] }); if (v == PV_MOVE) continue; }
		std::vector<Pt> &c = out.back ();
		if (v == PV_LINE) c.push_back (p.pt[i]);
		else if (v == PV_CLOSE) { if (c.size () > 1) c.push_back (c[0]); }
		else if (v == PV_CURVE && i + 2 < p.pt.size ())
		{
			Pt a = c.back (), b = p.pt[i], cc = p.pt[i + 1], d = p.pt[i + 2];
			float len = dist (a, b) + dist (b, cc) + dist (cc, d);
			int n = (int) fminf (64, fmaxf (2, sqrtf (len / fmaxf (tol, 0.05f)) * 1.5f));
			for (int k = 1; k <= n; k++)
			{
				float t = (float) k / n, u = 1 - t;
				c.push_back ({ u * u * u * a.x + 3 * u * u * t * b.x + 3 * u * t * t * cc.x + t * t * t * d.x, u * u * u * a.y + 3 * u * u * t * b.y + 3 * u * t * t * cc.y + t * t * t * d.y });
			}
			i += 2;
		}
	}
}
// A polyline cut into dashes (DASH_*, lengths in line widths: 4 on, 2.5 off; dotted: 1 on, 2 off).
static void dashes (const std::vector<Pt> &line, int dash, float w, std::vector<std::vector<Pt>> &out)
{
	out.clear ();
	if (dash == DASH_NONE) { out.push_back (line); return; }
	float on = dash == DASH_DASHED ? 4 * w : w, off = dash == DASH_DASHED ? 2.5f * w : 2 * w, left = on;
	bool drawing = true;
	std::vector<Pt> cur;
	if (!line.empty ()) cur.push_back (line[0]);
	for (size_t i = 1; i < line.size (); i++)
	{
		Pt a = line[i - 1], b = line[i];
		float d = dist (a, b), at = 0;
		while (d - at > left)
		{
			at += left;
			Pt q = { a.x + (b.x - a.x) * at / d, a.y + (b.y - a.y) * at / d };
			if (drawing) { cur.push_back (q); out.push_back (cur); cur.clear (); }
			else cur = { q };
			drawing = !drawing; left = drawing ? on : off;
		}
		left -= d - at;
		if (drawing) cur.push_back (b);
	}
	if (drawing && cur.size () > 1) out.push_back (cur);
}

// ---- text ------------------------------------------------------------------------------------------------------------
// The lines of a text in a width (words kept whole when they fit; a word longer than the width: cut).
static void wrap_text (Canvas &cv, const std::string &text, float size, bool bold, float width, std::vector<std::string> &lines)
{
	lines.clear ();
	size_t at = 0;
	while (at <= text.size ())
	{
		size_t nl = text.find ('\n', at);
		std::string para = text.substr (at, nl == std::string::npos ? std::string::npos : nl - at);
		at = nl == std::string::npos ? text.size () + 1 : nl + 1;
		std::string cur;
		size_t i = 0;
		while (i < para.size ())
		{
			size_t j = para.find (' ', i);
			std::string word = para.substr (i, j == std::string::npos ? std::string::npos : j - i);
			i = j == std::string::npos ? para.size () : j + 1;
			std::string tryLine = cur.empty () ? word : cur + " " + word;
			if (cv.text_width (tryLine, size, bold) <= width || cur.empty ())
			{
				if (cur.empty () && cv.text_width (word, size, bold) > width && width > size)	// (a word too long: cut)
				{
					std::string piece;
					for (size_t k = 0; k < word.size (); )
					{
						size_t n = 1; while (k + n < word.size () && ((unsigned char) word[k + n] & 0xC0) == 0x80) n++;
						std::string t = piece + word.substr (k, n);
						if (!piece.empty () && cv.text_width (t, size, bold) > width) { lines.push_back (piece); piece = word.substr (k, n); }
						else piece = t;
						k += n;
					}
					cur = piece;
				}
				else cur = tryLine;
			}
			else { lines.push_back (cur); cur = word; }
		}
		lines.push_back (cur);
	}
}
// A text in a box, its lines aligned (h: AL_*, v: VA_*).
static void draw_text_box (Canvas &cv, const std::string &text, Rect box, const Style &st, unsigned rgb)
{
	if (text.empty ()) return;
	std::vector<std::string> lines;
	wrap_text (cv, text, st.fontSize, st.bold, box.w, lines);
	float lh = st.fontSize * 1.3f, h = lh * (float) lines.size ();
	float y = st.valign == VA_TOP ? box.y : st.valign == VA_BOTTOM ? box.b () - h : box.cy () - h / 2;
	for (const std::string &l : lines)
	{
		float w = cv.text_width (l, st.fontSize, st.bold);
		float x = st.align == AL_LEFT ? box.x : st.align == AL_RIGHT ? box.r () : box.cx ();
		cv.text (x, y + st.fontSize * 1.02f, l, st.fontSize, st.bold, st.italic, rgb, st.align, w);
		y += lh;
	}
}

// ---- shapes ----------------------------------------------------------------------------------------------------------
static void draw_shape (Canvas &cv, const Shape &s)
{
	Path out, detail;
	shape_outline (s, out, &detail);
	if (s.st.shadow && s.st.fill != NONE)
	{
		Path sh = out;
		for (Pt &p : sh.pt) { p.x += 3; p.y += 3; }
		cv.fill (sh, cv.color (0xC9D0DA, true));
	}
	if (s.st.fill != NONE && s.type != "basic.text") cv.fill (out, cv.color (s.st.fill, true));
	if (s.st.line != NONE && s.st.lineW > 0 && s.type != "basic.text")
	{
		cv.stroke (out, cv.color (s.st.line, false), s.st.lineW, s.st.dash, s.st.rounded);
		if (!detail.empty ()) cv.stroke (detail, cv.color (s.st.line, false), s.st.lineW, DASH_NONE, false);
	}
	Style ts = s.st;
	if (s.type == "basic.container") { ts.valign = VA_MIDDLE; ts.bold = true; }
	draw_text_box (cv, s.text, shape_text_rect (s), ts, cv.color (s.st.text, false));
}

// ---- links -----------------------------------------------------------------------------------------------------------
// An end's mark at tip, coming from `from`; -> how far back the line stops (under a filled mark).
static float draw_end (Canvas &cv, int kind, Pt tip, Pt from, unsigned rgb, float lw)
{
	if (kind == END_NONE) return 0;
	float dx = tip.x - from.x, dy = tip.y - from.y, len = sqrtf (dx * dx + dy * dy);
	if (len < 0.01f) return 0;
	dx /= len; dy /= len;
	float L = 9 + lw * 2, W = 4.5f + lw;
	Pt back = { tip.x - dx * L, tip.y - dy * L }, nx = { -dy * W, dx * W };
	Path p;
	if (kind == END_ARROW)
	{
		p.move (tip.x, tip.y); p.line (back.x + nx.x, back.y + nx.y); p.line (back.x - nx.x, back.y - nx.y); p.close ();
		cv.fill (p, rgb);
		return L * 0.8f;
	}
	if (kind == END_OPEN)
	{
		p.move (back.x + nx.x, back.y + nx.y); p.line (tip.x, tip.y); p.line (back.x - nx.x, back.y - nx.y);
		cv.stroke (p, rgb, lw, DASH_NONE, true);
		return 0;
	}
	if (kind == END_DIAMOND)
	{
		Pt mid = { tip.x - dx * L, tip.y - dy * L }, end = { tip.x - dx * 2 * L, tip.y - dy * 2 * L };
		p.move (tip.x, tip.y); p.line (mid.x + nx.x, mid.y + nx.y); p.line (end.x, end.y); p.line (mid.x - nx.x, mid.y - nx.y); p.close ();
		cv.fill (p, rgb);
		return 2 * L * 0.95f;
	}
	Rect c = { tip.x - dx * W - W, tip.y - dy * W - W, 2 * W, 2 * W };		// END_CIRCLE
	path_ellipse (p, c);
	cv.fill (p, rgb);
	return 2 * W * 0.9f;
}
// The length of a polyline, and the point at a fraction of it (and its segment).
static float poly_len (const std::vector<Pt> &p) { float l = 0; for (size_t i = 1; i < p.size (); i++) l += dist (p[i - 1], p[i]); return l; }
static Pt poly_at (const std::vector<Pt> &p, float frac, int *seg = 0)
{
	float want = poly_len (p) * frac;
	for (size_t i = 1; i < p.size (); i++)
	{
		float d = dist (p[i - 1], p[i]);
		if (want <= d || i + 1 == p.size ())
		{
			float t = d > 0 ? fminf (1, want / d) : 0;
			if (seg) *seg = (int) i - 1;
			return { p[i - 1].x + (p[i].x - p[i - 1].x) * t, p[i - 1].y + (p[i].y - p[i - 1].y) * t };
		}
		want -= d;
	}
	if (seg) *seg = 0;
	return p.empty () ? Pt { 0, 0 } : p[0];
}
static Pt cubic_at (const std::vector<Pt> &c, float t)
{
	float u = 1 - t;
	return { u * u * u * c[0].x + 3 * u * u * t * c[1].x + 3 * u * t * t * c[2].x + t * t * t * c[3].x,
	         u * u * u * c[0].y + 3 * u * u * t * c[1].y + 3 * u * t * t * c[2].y + t * t * t * c[3].y };
}
static void draw_link (Canvas &cv, const Link &l, unsigned paper)
{
	if (l.path.size () < 2) return;
	unsigned rgb = cv.color (l.st.line, false);
	float lw = l.st.lineW;
	std::vector<Pt> p = l.path;
	bool curve = l.route == ROUTE_CURVE && p.size () == 4;
	// the ends' marks first: the line stops under them
	Pt endFrom = curve ? cubic_at (p, 0.95f) : p[p.size () - 2], startFrom = curve ? cubic_at (p, 0.05f) : p[1];
	float cutEnd = draw_end (cv, l.endEnd, p.back (), endFrom, rgb, lw);
	float cutStart = draw_end (cv, l.startEnd, p.front (), startFrom, rgb, lw);
	auto pull = [] (Pt &tip, Pt from, float d) { float L = dist (tip, from); if (L > d + 0.5f && d > 0) { tip.x += (from.x - tip.x) * d / L; tip.y += (from.y - tip.y) * d / L; } };
	Path path;
	if (curve)
	{
		pull (p[3], p[2], cutEnd); pull (p[0], p[1], cutStart);
		path.move (p[0].x, p[0].y); path.curve (p[1].x, p[1].y, p[2].x, p[2].y, p[3].x, p[3].y);
	}
	else
	{
		pull (p.back (), p[p.size () - 2], cutEnd); pull (p.front (), p[1], cutStart);
		path.move (p[0].x, p[0].y);
		float rad = l.st.rounded && l.route == ROUTE_ORTHO ? 6 : 0;
		for (size_t i = 1; i < p.size (); i++)
		{
			if (rad > 0 && i + 1 < p.size ())				// (a corner: a small arc)
			{
				Pt a = p[i - 1], b = p[i], c = p[i + 1];
				float r = fminf (rad, fminf (dist (a, b), dist (b, c)) / 2);
				float ax = (a.x - b.x) / fmaxf (dist (a, b), 0.01f), ay = (a.y - b.y) / fmaxf (dist (a, b), 0.01f);
				float cx = (c.x - b.x) / fmaxf (dist (b, c), 0.01f), cy = (c.y - b.y) / fmaxf (dist (b, c), 0.01f);
				Pt p1 = { b.x + ax * r, b.y + ay * r }, p2 = { b.x + cx * r, b.y + cy * r };
				path.line (p1.x, p1.y);
				path.curve (p1.x - ax * r * KAPPA, p1.y - ay * r * KAPPA, p2.x - cx * r * KAPPA, p2.y - cy * r * KAPPA, p2.x, p2.y);
			}
			else path.line (p[i].x, p[i].y);
		}
	}
	cv.stroke (path, rgb, lw, l.st.dash, true);
	if (!l.label.empty ())						// the label, on a patch of the paper
	{
		Pt at = curve ? cubic_at (l.path, l.labelAt) : poly_at (l.path, l.labelAt);
		std::vector<std::string> lines;
		wrap_text (cv, l.label, l.st.fontSize, l.st.bold, 160, lines);
		float w = 0; for (const std::string &s : lines) w = fmaxf (w, cv.text_width (s, l.st.fontSize, l.st.bold));
		float lh = l.st.fontSize * 1.3f, h = lh * (float) lines.size ();
		Path bg; path_rrect (bg, { at.x - w / 2 - 4, at.y - h / 2 - 1, w + 8, h + 2 }, 3);
		cv.fill (bg, cv.color (paper, true));
		float y = at.y - h / 2;
		for (const std::string &s : lines) { float tw = cv.text_width (s, l.st.fontSize, l.st.bold); cv.text (at.x, y + l.st.fontSize * 1.02f, s, l.st.fontSize, l.st.bold, l.st.italic, cv.color (l.st.text, false), AL_CENTER, tw); y += lh; }
	}
}

// A page: its containers, its links, its shapes (as their layers say: hidden ones not drawn).
static void draw_page (Canvas &cv, const Page &pg, unsigned paper = 0xFFFFFF)
{
	auto hidden = [&] (const std::string &layer) { for (const Layer &y : pg.layers) if (y.id == layer) return y.hidden; return false; };
	for (const Shape &s : pg.shapes) if (s.type == "basic.container" && !hidden (s.layer)) draw_shape (cv, s);
	for (const Link &l : pg.links) if (!hidden (l.layer)) draw_link (cv, l, paper);
	for (const Shape &s : pg.shapes) if (s.type != "basic.container" && !hidden (s.layer)) draw_shape (cv, s);
}

} // namespace dg

#endif
