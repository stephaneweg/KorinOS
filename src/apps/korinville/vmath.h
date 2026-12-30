// vmath.h -- Korinville : vecteurs, matrices (colonnes d'abord, comme GL), hasard.
#pragma once
#include <math.h>
#include <stdint.h>

namespace kv {

struct v2 { float x = 0, y = 0; };
struct v3 { float x = 0, y = 0, z = 0; };
struct v4 { float x = 0, y = 0, z = 0, w = 0; };
inline v2 operator+ (v2 a, v2 b) { return { a.x + b.x, a.y + b.y }; }
inline v2 operator- (v2 a, v2 b) { return { a.x - b.x, a.y - b.y }; }
inline v2 operator* (v2 a, float s) { return { a.x * s, a.y * s }; }
inline v3 operator+ (v3 a, v3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
inline v3 operator- (v3 a, v3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
inline v3 operator* (v3 a, float s) { return { a.x * s, a.y * s, a.z * s }; }
inline float dot (v3 a, v3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float dot (v2 a, v2 b) { return a.x * b.x + a.y * b.y; }
inline v3 cross (v3 a, v3 b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
inline float length (v3 a) { return sqrtf (dot (a, a)); }
inline float length (v2 a) { return sqrtf (dot (a, a)); }
inline v3 norm (v3 a) { float l = length (a); return l > 1e-9f ? a * (1 / l) : a; }
inline float clampf (float v, float a, float b) { return v < a ? a : v > b ? b : v; }
inline float lerp (float a, float b, float t) { return a + (b - a) * t; }
inline v3 lerp (v3 a, v3 b, float t) { return a + (b - a) * t; }
inline float smooth (float a, float b, float x) { float t = clampf ((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t); }
constexpr float PI = 3.14159265f;

struct m4 {
	float m[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
};
inline m4 operator* (const m4 &a, const m4 &b)
{
	m4 r;
	for (int c = 0; c < 4; c++)
		for (int l = 0; l < 4; l++) {
			float s = 0;
			for (int k = 0; k < 4; k++) s += a.m[k * 4 + l] * b.m[c * 4 + k];
			r.m[c * 4 + l] = s;
		}
	return r;
}
inline v3 xform (const m4 &a, v3 p)
{
	return { a.m[0] * p.x + a.m[4] * p.y + a.m[8] * p.z + a.m[12], a.m[1] * p.x + a.m[5] * p.y + a.m[9] * p.z + a.m[13],
			a.m[2] * p.x + a.m[6] * p.y + a.m[10] * p.z + a.m[14] };
}
inline m4 ortho (float l, float r, float b, float t, float n, float f)
{
	m4 o;
	o.m[0] = 2 / (r - l), o.m[5] = 2 / (t - b), o.m[10] = -2 / (f - n);
	o.m[12] = -(r + l) / (r - l), o.m[13] = -(t + b) / (t - b), o.m[14] = -(f + n) / (f - n);
	return o;
}
inline m4 perspective (float w, float h, float n, float f)	// w, h : la demi-largeur et la demi-hauteur vues à une unité de l'œil
{
	m4 o;
	o.m[0] = 1 / w, o.m[5] = 1 / h, o.m[10] = -(f + n) / (f - n), o.m[11] = -1, o.m[14] = -2 * f * n / (f - n), o.m[15] = 0;
	return o;
}
inline m4 lookAt (v3 eye, v3 at, v3 up)
{
	v3 f = norm (at - eye), s = norm (cross (f, up)), u = cross (s, f);
	m4 r;
	r.m[0] = s.x, r.m[4] = s.y, r.m[8] = s.z, r.m[12] = -dot (s, eye);
	r.m[1] = u.x, r.m[5] = u.y, r.m[9] = u.z, r.m[13] = -dot (u, eye);
	r.m[2] = -f.x, r.m[6] = -f.y, r.m[10] = -f.z, r.m[14] = dot (f, eye);
	return r;
}

// hasard : un état par usage (xorshift), et un hachage stable d'une case
struct Rng {
	uint32_t s = 0x9E3779B9u;
	uint32_t next () { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
	float f () { return (next () >> 8) * (1.0f / 16777216.0f); }
	float f (float a, float b) { return a + (b - a) * f (); }
	int i (int n) { return n > 0 ? (int) (next () % (uint32_t) n) : 0; }
};
inline uint32_t hash2 (int x, int y, uint32_t seed = 0)
{
	uint32_t h = (uint32_t) x * 374761393u + (uint32_t) y * 668265263u + seed * 2246822519u;
	h = (h ^ (h >> 13)) * 1274126177u;
	return h ^ (h >> 16);
}
inline float hashf (int x, int y, uint32_t seed = 0) { return (hash2 (x, y, seed) & 0xffffff) * (1.0f / 16777216.0f); }

}
