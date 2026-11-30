//
// layout.h -- the automatic layouts (docs/DESIGN-DIAGRAMMES.md §14.5): a tree (an organisation chart: each one's
// subordinates under them, the parent centred over them) and layers (a flowchart: the links' direction downwards, the
// loops reversed, each shape on the layer of its longest path from a start, the order in a layer by barycentres, then
// the x's that follow their parents). One action for the undo (the caller pushes the page before). Locked shapes stay.
//
#ifndef DG_LAYOUT_H
#define DG_LAYOUT_H

#include <map>
#include "route.h"

namespace dg {

static bool layable (const Shape &s) { return s.type != "basic.container" && s.type != "basic.text" && !s.locked; }

// ---- a tree ----------------------------------------------------------------------------------------------------------
static const float TREE_GAP_X = 28, TREE_GAP_Y = 56;
struct TNode { int shape; std::vector<int> kids; float sub; };	// (sub: its subtree's width)
static float tree_measure (std::vector<TNode> &n, const Page &pg, int i)
{
	float w = 0;
	for (size_t k = 0; k < n[(size_t) i].kids.size (); k++) w += (k ? TREE_GAP_X : 0) + tree_measure (n, pg, n[(size_t) i].kids[k]);
	n[(size_t) i].sub = fmaxf (w, pg.shapes[(size_t) n[(size_t) i].shape].r.w);
	return n[(size_t) i].sub;
}
static void tree_place (std::vector<TNode> &n, Page &pg, int i, float left, float top)
{
	Shape &s = pg.shapes[(size_t) n[(size_t) i].shape];
	float kidsW = 0, rowH = 0;
	for (size_t k = 0; k < n[(size_t) i].kids.size (); k++) { kidsW += (k ? TREE_GAP_X : 0) + n[(size_t) n[(size_t) i].kids[k]].sub; rowH = fmaxf (rowH, 0); }
	s.r.x = left + (n[(size_t) i].sub - s.r.w) / 2;
	s.r.y = top;
	float x = left + (n[(size_t) i].sub - kidsW) / 2;
	for (int k : n[(size_t) i].kids) { tree_place (n, pg, k, x, top + s.r.h + TREE_GAP_Y); x += n[(size_t) k].sub + TREE_GAP_X; }
}
// The tree hanging from shape rootId (the links from a shape to another: a parent to its child), its top left kept.
static void layout_tree (Page &pg, const std::string &rootId)
{
	std::map<std::string, int> idx;
	for (size_t i = 0; i < pg.shapes.size (); i++) idx[pg.shapes[i].id] = (int) i;
	if (!idx.count (rootId)) return;
	std::vector<TNode> n;
	std::map<int, int> node;
	std::vector<int> stack = { idx[rootId] };
	n.push_back ({ idx[rootId], {}, 0 }); node[idx[rootId]] = 0;
	while (!stack.empty ())							// (breadth first: a shape reached twice keeps its first parent)
	{
		int s = stack.front (); stack.erase (stack.begin ());
		for (Link &l : pg.links)
		{
			if (l.from != pg.shapes[(size_t) s].id || !idx.count (l.to)) continue;
			int c = idx[l.to];
			if (node.count (c) || !layable (pg.shapes[(size_t) c])) continue;
			node[c] = (int) n.size (); n.push_back ({ c, {}, 0 });
			n[(size_t) node[s]].kids.push_back (node[c]);
			stack.push_back (c);
			l.fromPort = PORT_S; l.toPort = PORT_N; l.route = ROUTE_ORTHO;
		}
	}
	Rect r0 = pg.shapes[(size_t) idx[rootId]].r;
	tree_measure (n, pg, 0);
	tree_place (n, pg, 0, r0.cx () - n[0].sub / 2, r0.y);
	float minx = 1e9f;							// (kept on the page: moved right if it ran off its left)
	for (const TNode &t : n) minx = fminf (minx, pg.shapes[(size_t) t.shape].r.x);
	if (minx < 20) for (const TNode &t : n) pg.shapes[(size_t) t.shape].r.x += 20 - minx;
	route_all (pg);
}

// ---- layers ----------------------------------------------------------------------------------------------------------
static const float LAYER_GAP_X = 48, LAYER_GAP_Y = 52;
// All the linked shapes in layers, from (x0, y0).
static void layout_layers (Page &pg, float x0, float y0)
{
	int n = (int) pg.shapes.size ();
	std::map<std::string, int> idx;
	for (int i = 0; i < n; i++) idx[pg.shapes[(size_t) i].id] = i;
	std::vector<std::vector<int>> out ((size_t) n), in ((size_t) n);
	std::vector<bool> used ((size_t) n);
	for (const Link &l : pg.links)
	{
		if (!idx.count (l.from) || !idx.count (l.to)) continue;
		int a = idx[l.from], b = idx[l.to];
		if (a == b || !layable (pg.shapes[(size_t) a]) || !layable (pg.shapes[(size_t) b])) continue;
		out[(size_t) a].push_back (b); used[(size_t) a] = used[(size_t) b] = true;
	}
	// the loops: the edges that go back in a depth-first walk, reversed
	std::vector<int> state ((size_t) n);
	std::vector<std::pair<int, int>> edges;
	std::vector<int> order;
	for (int i = 0; i < n; i++) order.push_back (i);
	std::stable_sort (order.begin (), order.end (), [&] (int a, int b) { return pg.shapes[(size_t) a].r.y < pg.shapes[(size_t) b].r.y; });	// (the top ones first: the starts)
	for (int r : order)
	{
		if (!used[(size_t) r] || state[(size_t) r]) continue;
		std::vector<std::pair<int, size_t>> st = { { r, 0 } };
		state[(size_t) r] = 1;
		while (!st.empty ())
		{
			int v = st.back ().first; size_t &k = st.back ().second;
			if (k >= out[(size_t) v].size ()) { state[(size_t) v] = 2; st.pop_back (); continue; }
			int w = out[(size_t) v][k++];
			if (state[(size_t) w] == 1) edges.push_back ({ w, v });			// (back: reversed)
			else { edges.push_back ({ v, w }); if (!state[(size_t) w]) { state[(size_t) w] = 1; st.push_back ({ w, 0 }); } }
		}
	}
	for (int i = 0; i < n; i++) { out[(size_t) i].clear (); in[(size_t) i].clear (); }
	for (auto &e : edges) { out[(size_t) e.first].push_back (e.second); in[(size_t) e.second].push_back (e.first); }
	// the layers: the longest path from a start
	std::vector<int> layer ((size_t) n, -1), indeg ((size_t) n);
	std::vector<int> q;
	for (int i = 0; i < n; i++) { indeg[(size_t) i] = (int) in[(size_t) i].size (); if (used[(size_t) i] && !indeg[(size_t) i]) { q.push_back (i); layer[(size_t) i] = 0; } }
	for (size_t h = 0; h < q.size (); h++)
	{
		int v = q[h];
		for (int w : out[(size_t) v]) { layer[(size_t) w] = std::max (layer[(size_t) w], layer[(size_t) v] + 1); if (--indeg[(size_t) w] == 0) q.push_back (w); }
	}
	int nl = 0;
	for (int i = 0; i < n; i++) if (used[(size_t) i]) nl = std::max (nl, layer[(size_t) i] + 1);
	if (!nl) return;
	std::vector<std::vector<int>> rows ((size_t) nl);
	for (int i : order) if (used[(size_t) i] && layer[(size_t) i] >= 0) rows[(size_t) layer[(size_t) i]].push_back (i);
	// the order in each layer: the barycentres of the neighbours, a few sweeps down and up
	std::vector<float> pos ((size_t) n);
	auto number = [&] () { for (auto &r : rows) for (size_t k = 0; k < r.size (); k++) pos[(size_t) r[k]] = (float) k; };
	number ();
	for (int pass = 0; pass < 6; pass++)
	{
		bool down = pass % 2 == 0;
		for (int li = down ? 1 : nl - 2; down ? li < nl : li >= 0; li += down ? 1 : -1)
		{
			std::vector<int> &r = rows[(size_t) li];
			std::vector<std::pair<float, int>> bary;
			for (size_t k = 0; k < r.size (); k++)
			{
				const std::vector<int> &nb = down ? in[(size_t) r[k]] : out[(size_t) r[k]];
				float s = 0; int c = 0;
				for (int w : nb) if (layer[(size_t) w] == li + (down ? -1 : 1)) { s += pos[(size_t) w]; c++; }
				bary.push_back ({ c ? s / c : (float) k, r[k] });
			}
			std::stable_sort (bary.begin (), bary.end (), [] (const std::pair<float, int> &a, const std::pair<float, int> &b) { return a.first < b.first; });
			for (size_t k = 0; k < r.size (); k++) r[k] = bary[k].second;
			number ();
		}
	}
	// the places: a layer a row; each shape under its parents when there is room, the order kept
	float y = y0;
	std::vector<float> cx ((size_t) n);
	for (int li = 0; li < nl; li++)
	{
		std::vector<int> &r = rows[(size_t) li];
		float rowH = 0;
		for (int i : r) rowH = fmaxf (rowH, pg.shapes[(size_t) i].r.h);
		float x = x0;
		for (int i : r)
		{
			Shape &s = pg.shapes[(size_t) i];
			float want = x + s.r.w / 2, c = 0; int k = 0;
			for (int p : in[(size_t) i]) if (layer[(size_t) p] == li - 1) { c += cx[(size_t) p]; k++; }
			if (k) want = fmaxf (want, c / k);
			cx[(size_t) i] = want;
			s.r.x = want - s.r.w / 2; s.r.y = y + (rowH - s.r.h) / 2;
			x = s.r.r () + LAYER_GAP_X;
		}
		y += rowH + LAYER_GAP_Y;
	}
	for (Link &l : pg.links) { l.fromPort = l.toPort = PORT_AUTO; }
	route_all (pg);
}

} // namespace dg

#endif
