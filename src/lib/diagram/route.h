//
// route.h -- the links' routes (docs/DESIGN-DIAGRAMMES.md §14.4).
//
// Orthogonal (the default): the shapes, grown by MARGIN, are obstacles; a sparse grid is made of the lines along their
// edges, the ports' stubs and the middles between them (the corridors' axes); an A* on it, by (node, heading), finds
// the path of least cost: its length plus BEND for each bend. A link attached to a shape (PORT_AUTO) may leave by any
// of its four sides: the search starts from all of them and ends on any of the other shape's (one search). Then the
// separation spreads the segments of different links that lie on one another. Straight: from border to border,
// towards the other's centre. Curve: a cubic Bezier whose tangents leave the ports square (path: its 4 points).
//
#ifndef DG_ROUTE_H
#define DG_ROUTE_H

#include <algorithm>
#include <queue>
#include "shapes.h"

namespace dg {

static const float MARGIN = 12, BEND = 40, SEP = 6, PORT_TAKEN = 90;	// (px; a bend costs as BEND px of length)

struct RouteEnd { Pt at; Pt stub; int dir; float extra; };	// (extra: a side already taken by another link)	// a candidate end: its point, its stub (MARGIN out), its heading (0 N, 1 E, 2 S, 3 W; -1 any)
static inline int dir_of (Pt v) { return fabsf (v.x) > fabsf (v.y) ? (v.x > 0 ? 1 : 3) : (v.y > 0 ? 2 : 0); }
static const float DX[4] = { 0, 1, 0, -1 }, DY[4] = { -1, 0, 1, 0 };

static void route_ends (const Page &pg, const std::string &id, int port, Pt freePt, std::vector<RouteEnd> &out)
{
	out.clear ();
	const Shape *s = id.empty () ? 0 : pg.shape (id);
	if (!s) { out.push_back ({ freePt, freePt, -1, 0 }); return; }
	Port p[8];
	int n = shape_ports (*s, p);
	for (int i = 0; i < n; i++)
	{
		if (port != PORT_AUTO && port != i) continue;
		int d = dir_of (p[i].out);
		Pt stub = { p[i].at.x + DX[d] * MARGIN, p[i].at.y + DY[d] * MARGIN };
		if (d == 0) stub.y = fminf (stub.y, s->r.y - MARGIN);
		if (d == 2) stub.y = fmaxf (stub.y, s->r.b () + MARGIN);
		if (d == 1) stub.x = fmaxf (stub.x, s->r.r () + MARGIN);
		if (d == 3) stub.x = fminf (stub.x, s->r.x - MARGIN);
		out.push_back ({ p[i].at, stub, d, 0 });
	}
	if (out.empty ()) route_ends (pg, id, PORT_AUTO, freePt, out);
}

// The obstacles: the shapes (not containers nor free texts), grown.
static void route_obstacles (const Page &pg, std::vector<Rect> &ob)
{
	ob.clear ();
	for (const Shape &s : pg.shapes) if (s.type != "basic.container" && s.type != "basic.text") ob.push_back (s.r.grow (MARGIN - 0.5f));
}
static inline bool inside_any (const std::vector<Rect> &ob, float x, float y)
{
	for (const Rect &r : ob) if (x > r.x && x < r.r () && y > r.y && y < r.b ()) return true;
	return false;
}

static void simplify (std::vector<Pt> &p)
{
	std::vector<Pt> o;
	for (const Pt &q : p)
	{
		if (!o.empty () && fabsf (o.back ().x - q.x) < 0.01f && fabsf (o.back ().y - q.y) < 0.01f) continue;
		while (o.size () >= 2)
		{
			Pt a = o[o.size () - 2], b = o.back ();
			bool col = (fabsf (a.x - b.x) < 0.01f && fabsf (b.x - q.x) < 0.01f) || (fabsf (a.y - b.y) < 0.01f && fabsf (b.y - q.y) < 0.01f);
			if (!col) break;
			o.pop_back ();
		}
		o.push_back (q);
	}
	p.swap (o);
}

// One orthogonal route between candidate ends (A* on the sparse grid). -> false: none (the ends shut in).
static bool route_ortho (const std::vector<Rect> &ob, const std::vector<RouteEnd> &A, const std::vector<RouteEnd> &B, std::vector<Pt> &out)
{
	std::vector<float> xs, ys;
	float minx = 1e9f, miny = 1e9f, maxx = -1e9f, maxy = -1e9f;
	for (const std::vector<RouteEnd> *e : { &A, &B }) for (const RouteEnd &q : *e) { xs.push_back (q.stub.x); ys.push_back (q.stub.y); minx = fminf (minx, q.stub.x); maxx = fmaxf (maxx, q.stub.x); miny = fminf (miny, q.stub.y); maxy = fmaxf (maxy, q.stub.y); }
	// (the obstacles near the ends: within their box, grown; then the edges of the ones that matter)
	float pad = 240;
	std::vector<Rect> near;
	for (const Rect &r : ob) if (r.r () > minx - pad && r.x < maxx + pad && r.b () > miny - pad && r.y < maxy + pad) near.push_back (r);
	for (Rect &r : near)							// (a shape too near an end, its margin over the end's stub: its own box only)
		for (const std::vector<RouteEnd> *e : { &A, &B })
			for (const RouteEnd &q : *e)
				if (q.stub.x > r.x && q.stub.x < r.r () && q.stub.y > r.y && q.stub.y < r.b ()) r = r.grow (-(MARGIN - 1.5f));
	for (const Rect &r : near) { xs.push_back (r.x); xs.push_back (r.r ()); ys.push_back (r.y); ys.push_back (r.b ()); }
	xs.push_back (minx - pad); xs.push_back (maxx + pad); ys.push_back (miny - pad); ys.push_back (maxy + pad);
	auto uniq = [] (std::vector<float> &v) { std::sort (v.begin (), v.end ()); std::vector<float> o; for (float f : v) if (o.empty () || f - o.back () > 0.25f) o.push_back (f); v.swap (o); };
	uniq (xs); uniq (ys);
	auto mids = [] (std::vector<float> &v) { size_t n = v.size (); for (size_t i = 0; i + 1 < n; i++) v.push_back ((v[i] + v[i + 1]) / 2); };
	mids (xs); mids (ys); uniq (xs); uniq (ys);
	int nx = (int) xs.size (), ny = (int) ys.size ();
	auto ix = [&] (float x) { return (int) (std::lower_bound (xs.begin (), xs.end (), x - 0.3f) - xs.begin ()); };
	auto iy = [&] (float y) { return (int) (std::lower_bound (ys.begin (), ys.end (), y - 0.3f) - ys.begin ()); };
	std::vector<unsigned char> blocked ((size_t) nx * ny);
	for (int j = 0; j < ny; j++) for (int i = 0; i < nx; i++) blocked[(size_t) j * nx + i] = inside_any (near, xs[(size_t) i], ys[(size_t) j]);
	// edges: between neighbours on a line, free if the middle of the segment is free
	auto free_h = [&] (int i, int j) { return !inside_any (near, (xs[(size_t) i] + xs[(size_t) i + 1]) / 2, ys[(size_t) j]); };	// (i, j) -> (i + 1, j)
	auto free_v = [&] (int i, int j) { return !inside_any (near, xs[(size_t) i], (ys[(size_t) j] + ys[(size_t) j + 1]) / 2); };
	// A*: states (node, heading)
	const float INF = 1e30f;
	size_t NS = (size_t) nx * ny * 4;
	std::vector<float> g (NS, INF);
	std::vector<int> from (NS, -1);
	struct QE { float f; int s; bool operator< (const QE &o) const { return f > o.f; } };
	std::priority_queue<QE> pq;
	std::vector<int> goalNode (B.size ()), goalDir (B.size ());
	for (size_t k = 0; k < B.size (); k++) { goalNode[k] = iy (B[k].stub.y) * nx + ix (B[k].stub.x); goalDir[k] = B[k].dir < 0 ? -1 : (B[k].dir + 2) & 3; }	// (arriving: heading into the shape)
	auto h = [&] (int node) {
		float x = xs[(size_t) (node % nx)], y = ys[(size_t) (node / nx)], best = INF;
		for (const RouteEnd &e : B) best = fminf (best, fabsf (x - e.stub.x) + fabsf (y - e.stub.y));
		return best;
	};
	for (const RouteEnd &e : A)
	{
		int node = iy (e.stub.y) * nx + ix (e.stub.x);
		for (int d = 0; d < 4; d++)
		{
			if (e.dir >= 0 && d != e.dir) continue;
			size_t s = (size_t) node * 4 + d;
			float c = dist (e.at, e.stub) + e.extra;
			if (c < g[s]) { g[s] = c; from[s] = -2; pq.push ({ c + h (node), (int) s }); }
		}
	}
	int best = -1; float bestCost = INF;
	while (!pq.empty ())
	{
		QE q = pq.top (); pq.pop ();
		if (q.f >= bestCost) break;
		int s = q.s, node = s / 4, d = s % 4;
		if (q.f > g[(size_t) s] + h (node) + 0.01f) continue;
		for (size_t k = 0; k < B.size (); k++)
			if (node == goalNode[k])
			{
				float c = g[(size_t) s] + (goalDir[k] >= 0 && d != goalDir[k] ? (((d + 2) & 3) == goalDir[k] ? 3 * BEND : BEND) : 0) + dist (B[k].stub, B[k].at) + B[k].extra;
				if (c < bestCost) { bestCost = c; best = s; }
			}
		int i = node % nx, j = node / nx;
		for (int nd = 0; nd < 4; nd++)
		{
			if (nd == ((d + 2) & 3)) continue;					// (no turning back)
			int ni = i + (nd == 1) - (nd == 3), nj = j + (nd == 2) - (nd == 0);
			if (ni < 0 || nj < 0 || ni >= nx || nj >= ny) continue;
			int nn = nj * nx + ni;
			if (blocked[(size_t) nn]) continue;
			bool ok = nd == 1 ? free_h (i, j) : nd == 3 ? free_h (ni, j) : nd == 2 ? free_v (i, j) : free_v (i, nj);
			if (!ok) continue;
			float c = g[(size_t) s] + fabsf (xs[(size_t) ni] - xs[(size_t) i]) + fabsf (ys[(size_t) nj] - ys[(size_t) j]) + (nd != d ? BEND : 0);
			size_t ns = (size_t) nn * 4 + nd;
			if (c < g[ns]) { g[ns] = c; from[ns] = s; pq.push ({ c + h (nn), (int) ns }); }
		}
	}
	if (best < 0) return false;
	std::vector<Pt> rev;
	int node = best / 4;
	const RouteEnd *gb = 0;
	for (size_t k = 0; k < B.size (); k++) if (node == goalNode[k]) { gb = &B[k]; break; }
	rev.push_back (gb->at);
	for (int s = best; s >= 0; s = from[(size_t) s]) { int nd = s / 4; rev.push_back ({ xs[(size_t) (nd % nx)], ys[(size_t) (nd / nx)] }); }	// (from[] = -2 at a start)
	// (the start's point: the candidate whose stub is the first node)
	Pt first = rev.back ();
	for (const RouteEnd &e : A) if (fabsf (e.stub.x - first.x) < 0.3f && fabsf (e.stub.y - first.y) < 0.3f) { rev.push_back (e.at); break; }
	out.assign (rev.rbegin (), rev.rend ());
	simplify (out);
	return true;
}

// Two links that leave the same point (or reach the same point): their common trunk is one line (an organisation chart's
// bus), not spread.
static bool same_end (const Link &a, const Link &b)
{
	if (a.path.empty () || b.path.empty ()) return false;
	return (!a.from.empty () && a.from == b.from && dist (a.path.front (), b.path.front ()) < 1) || (!a.to.empty () && a.to == b.to && dist (a.path.back (), b.path.back ()) < 1);
}
// The separation: segments of different links on the same line, overlapping, are spread SEP apart (their ends' first
// and last segments, at the shapes, stay).
static void separate (Page &pg)
{
	for (int axis = 0; axis < 2; axis++)
	{
		struct Seg { int link, idx; float c, a, b; };
		std::vector<Seg> segs;
		for (int li = 0; li < (int) pg.links.size (); li++)
		{
			const Link &l = pg.links[(size_t) li];
			if (l.route != ROUTE_ORTHO) continue;
			for (int i = 1; i + 2 < (int) l.path.size (); i++)		// (inner segments only)
			{
				Pt p = l.path[(size_t) i], q = l.path[(size_t) i + 1];
				bool horiz = fabsf (p.y - q.y) < 0.01f;
				if ((axis == 0) != horiz) continue;
				segs.push_back ({ li, i, horiz ? p.y : p.x, horiz ? fminf (p.x, q.x) : fminf (p.y, q.y), horiz ? fmaxf (p.x, q.x) : fmaxf (p.y, q.y) });
			}
		}
		std::vector<bool> done (segs.size ());
		for (size_t i = 0; i < segs.size (); i++)
		{
			if (done[i]) continue;
			std::vector<size_t> grp = { i };
			for (size_t j = i + 1; j < segs.size (); j++)
				if (!done[j] && fabsf (segs[j].c - segs[i].c) < 0.5f && segs[j].link != segs[i].link)
					for (size_t k : grp)
						if (segs[j].a < segs[k].b - 1 && segs[j].b > segs[k].a + 1 && !same_end (pg.links[(size_t) segs[j].link], pg.links[(size_t) segs[k].link]))
						{ grp.push_back (j); break; }
			if (grp.size () < 2) continue;
			for (size_t n = 0; n < grp.size (); n++)
			{
				done[grp[n]] = true;
				const Seg &s = segs[grp[n]];
				float off = ((float) n - (grp.size () - 1) / 2.0f) * SEP;
				Link &l = pg.links[(size_t) s.link];
				if (axis == 0) { l.path[(size_t) s.idx].y += off; l.path[(size_t) s.idx + 1].y += off; }
				else { l.path[(size_t) s.idx].x += off; l.path[(size_t) s.idx + 1].x += off; }
			}
		}
	}
}

// A link's route (its path), as its kind says.
static void route_link (const Page &pg, Link &l, const std::vector<Rect> &ob)
{
	l.path.clear ();
	const Shape *a = l.from.empty () ? 0 : pg.shape (l.from), *b = l.to.empty () ? 0 : pg.shape (l.to);
	if (l.route == ROUTE_STRAIGHT || (a && a == b))
	{
		Pt pa = a ? Pt { a->r.cx (), a->r.cy () } : l.p0, pb = b ? Pt { b->r.cx (), b->r.cy () } : l.p1;
		std::vector<RouteEnd> e;
		if (a && l.fromPort != PORT_AUTO) { route_ends (pg, l.from, l.fromPort, l.p0, e); pa = e[0].at; }
		if (b && l.toPort != PORT_AUTO) { route_ends (pg, l.to, l.toPort, l.p1, e); pb = e[0].at; }
		Pt sa = a && l.fromPort == PORT_AUTO ? shape_border_toward (*a, pb) : pa, sb = b && l.toPort == PORT_AUTO ? shape_border_toward (*b, pa) : pb;
		l.path = { sa, sb };
		return;
	}
	std::vector<RouteEnd> A, B;
	route_ends (pg, l.from, l.fromPort, l.p0, A);
	route_ends (pg, l.to, l.toPort, l.p1, B);
	// a side of a shape already taken by another link's end (routed before this one): dearer (they would lie on each other)
	auto taken = [&] (const std::string &shape, const RouteEnd &e) {
		if (shape.empty () || e.dir < 0) return 0.0f;
		for (const Link &o : pg.links)
		{
			if (&o == &l || o.path.size () < 2) continue;
			if (o.from == shape && dist (o.path.front (), e.at) < 1) return (float) PORT_TAKEN;
			if (o.to == shape && dist (o.path.back (), e.at) < 1) return (float) PORT_TAKEN;
		}
		return 0.0f;
	};
	if (A.size () > 1) for (RouteEnd &e : A) e.extra = taken (l.from, e);
	if (B.size () > 1) for (RouteEnd &e : B) e.extra = taken (l.to, e);
	if (l.route == ROUTE_CURVE)
	{
		float best = 1e30f; RouteEnd ea = A[0], eb = B[0];
		for (const RouteEnd &x : A) for (const RouteEnd &y : B) { float d = dist (x.at, y.at); if (d < best) { best = d; ea = x; eb = y; } }
		float k = fmaxf (30, best / 3);
		Pt c1 = ea.dir >= 0 ? Pt { ea.at.x + DX[ea.dir] * k, ea.at.y + DY[ea.dir] * k } : ea.at;
		Pt c2 = eb.dir >= 0 ? Pt { eb.at.x + DX[eb.dir] * k, eb.at.y + DY[eb.dir] * k } : eb.at;
		l.path = { ea.at, c1, c2, eb.at };
		return;
	}
	if (!route_ortho (ob, A, B, l.path))					// (shut in: a straight line, as a last resort)
	{
		l.route = ROUTE_STRAIGHT; route_link (pg, l, ob); l.route = ROUTE_ORTHO;
	}
}
// All the page's links.
static void route_all (Page &pg)
{
	std::vector<Rect> ob;
	route_obstacles (pg, ob);
	for (Link &l : pg.links) l.path.clear ();
	for (Link &l : pg.links) route_link (pg, l, ob);
	separate (pg);
}
// The links of some shapes (they moved): faster, while a shape is dragged (no separation).
static void route_some (Page &pg, const std::vector<std::string> &moved)
{
	std::vector<Rect> ob;
	route_obstacles (pg, ob);
	for (Link &l : pg.links)
		for (const std::string &id : moved)
			if (l.from == id || l.to == id) { route_link (pg, l, ob); break; }
}

} // namespace dg

#endif
