// ao.cpp -- occlusion ambiante par sommet, cuite par pack.py (g++ -O2 -shared -fPIC -fopenmp).
// Rayons en cosinus autour de la normale contre les triangles du modele (BVH) et contre le sol y = 0.
#include <math.h>
#include <stdint.h>
#include <algorithm>
#include <vector>

struct V { float x, y, z; };
static V operator- (V a, V b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
static V operator+ (V a, V b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
static V operator* (V a, float s) { return { a.x * s, a.y * s, a.z * s }; }
static float dot (V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static V cross (V a, V b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }

struct Node { V lo, hi; int left, first, count; };
struct Bvh {
	std::vector<Node> n;
	std::vector<int> id;
	const V *p; const int *t;
	V cen (int i) const { return (p[t[i * 3]] + p[t[i * 3 + 1]] + p[t[i * 3 + 2]]) * (1 / 3.0f); }
	int make (int first, int count)
	{
		Node k; k.lo = { 1e9f, 1e9f, 1e9f }; k.hi = { -1e9f, -1e9f, -1e9f };
		for (int i = first; i < first + count; i++) for (int c = 0; c < 3; c++) {
			V v = p[t[id[i] * 3 + c]];
			k.lo = { std::min (k.lo.x, v.x), std::min (k.lo.y, v.y), std::min (k.lo.z, v.z) };
			k.hi = { std::max (k.hi.x, v.x), std::max (k.hi.y, v.y), std::max (k.hi.z, v.z) };
		}
		k.first = first; k.count = count; k.left = -1;
		int me = (int) n.size (); n.push_back (k);
		if (count > 6) {
			V d = k.hi - k.lo; int ax = d.x > d.y ? (d.x > d.z ? 0 : 2) : (d.y > d.z ? 1 : 2);
			auto key = [&] (int i) { V c = cen (i); return ax == 0 ? c.x : ax == 1 ? c.y : c.z; };
			std::nth_element (id.begin () + first, id.begin () + first + count / 2, id.begin () + first + count, [&] (int a, int b) { return key (a) < key (b); });
			int l = make (first, count / 2); int r = make (first + count / 2, count - count / 2);
			n[me].left = l; n[me].first = r; n[me].count = 0;
		}
		return me;
	}
	float hit (V o, V d, float best) const
	{
		int st[64], sp = 0; st[sp++] = 0;
		V inv = { 1 / (fabsf (d.x) < 1e-7f ? 1e-7f : d.x), 1 / (fabsf (d.y) < 1e-7f ? 1e-7f : d.y), 1 / (fabsf (d.z) < 1e-7f ? 1e-7f : d.z) };
		while (sp) {
			const Node &k = n[st[--sp]];
			float a = (k.lo.x - o.x) * inv.x, b = (k.hi.x - o.x) * inv.x, t0 = std::min (a, b), t1 = std::max (a, b);
			a = (k.lo.y - o.y) * inv.y, b = (k.hi.y - o.y) * inv.y; t0 = std::max (t0, std::min (a, b)), t1 = std::min (t1, std::max (a, b));
			a = (k.lo.z - o.z) * inv.z, b = (k.hi.z - o.z) * inv.z; t0 = std::max (t0, std::min (a, b)), t1 = std::min (t1, std::max (a, b));
			if (t1 < 0 || t0 > t1 || t0 > best) continue;
			if (k.left >= 0) { st[sp++] = k.left; st[sp++] = k.first; continue; }
			for (int i = k.first; i < k.first + k.count; i++) {
				const int *q = t + id[i] * 3; V e1 = p[q[1]] - p[q[0]], e2 = p[q[2]] - p[q[0]], h = cross (d, e2);
				float det = dot (e1, h); if (fabsf (det) < 1e-9f) continue;
				V s = o - p[q[0]]; float u = dot (s, h) / det; if (u < 0 || u > 1) continue;
				V c = cross (s, e1); float v = dot (d, c) / det; if (v < 0 || u + v > 1) continue;
				float tt = dot (e2, c) / det; if (tt > 1e-4f && tt < best) best = tt;
			}
		}
		return best;
	}
};

extern "C" void bake_ao (const float *P, const float *N, int nv, const int *T, int nt, float maxd, int ground, float *out)
{
	Bvh b; b.p = (const V *) P; b.t = T; b.id.resize (nt); for (int i = 0; i < nt; i++) b.id[i] = i;
	b.make (0, nt);
	const int R = 64;
	#pragma omp parallel for schedule(dynamic, 64)
	for (int i = 0; i < nv; i++) {
		V n = ((const V *) N)[i], o = ((const V *) P)[i] + n * 0.004f;
		V u = fabsf (n.y) < 0.9f ? cross ({ 0, 1, 0 }, n) : cross ({ 1, 0, 0 }, n); float l = sqrtf (dot (u, u)); u = u * (1 / l); V w = cross (n, u);
		float occ = 0;
		for (int r = 0; r < R; r++) {
			float a = (r + 0.5f) / R, ph = r * 2.399963f, s = sqrtf (a), c = sqrtf (1 - a);
			V d = u * (s * cosf (ph)) + w * (s * sinf (ph)) + n * c;
			float t = b.hit (o, d, maxd);
			if (ground && d.y < -1e-4f) t = std::min (t, std::max (0.0f, -o.y / d.y) + 0.12f);
			if (t < maxd) { float k = 1 - t / maxd; occ += k; }
		}
		out[i] = 1 - occ / R;
	}
}
