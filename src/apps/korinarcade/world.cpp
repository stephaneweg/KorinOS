// world.cpp -- Korin Arcade : le monde à l'écran (world.h). Les sols et les poses s'ajoutent aux shaders de Korinville
// (gfxLimb, gfxFloor) ; les murs du côté de la caméra sont bas, ceux du fond portent les affiches et les néons.
#include "world.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>

namespace kv {

World W;

// --- les shaders ------------------------------------------------------------------------------------------------------

// Membres des personnages : 10 et 11 les jambes, 12 et 13 les bras ; i_tint.r porte la pose (defs.h), i_tint.g l'activité
// des machines. Un angle négatif lève le membre vers l'avant.
static const char *LIMB = R"(
		else if (m >= 10 && m <= 13) {
			int po = int (i_tint.r * 255.0 + 0.5);
			float sd = (m & 1) == 0 ? 1.0 : -1.0, a = 0.0, side = 0.0;
			bool leg = m < 12;
			if (leg) {
				if (po == 1) a = sin (t * 9.0) * 0.72 * sd;
				else if (po == 2 || po == 10 || po == 7) a = -1.48;
				else if (po == 5) a = sin (t * 7.6) * 0.42 * sd;
				else if (po == 11) a = -0.35 * sd;
			} else {
				if (po == 0) a = sin (t * 1.6 + sd) * 0.07;
				else if (po == 1) a = -sin (t * 9.0) * 0.60 * sd;
				else if (po == 2) a = -0.75;
				else if (po == 3) a = -1.18 + sin (t * 10.0 + sd * 2.0) * 0.13;
				else if (po == 4) { a = -2.85 + sin (t * 12.0) * 0.22; side = 0.18 * sd; }
				else if (po == 5) { a = -1.7 - sin (t * 7.6 * 0.5 + sd * 1.57) * 1.1; side = 0.3 * sd; }
				else if (po == 6) a = m == 13 ? -1.55 + 1.0 * sin (t * 9.0) : -1.15 - 0.35 * sin (t * 9.0);
				else if (po == 7) a = -1.32 + sin (t * 2.6) * 0.24 * sd;
				else if (po == 8) a = -1.05 + sin (t * 8.0 + sd * 1.57) * 0.28;
				else if (po == 9) a = -1.25;
				else if (po == 10 || po == 14) a = m == 13 ? -1.15 - 0.95 * max (0.0, sin (t * 2.2)) : -0.95;
				else if (po == 11) a = m == 13 ? -0.8 - 1.5 * sin (t * 3.4) : -0.5;
				else if (po == 12) a = 0.20;
				else if (po == 13) { a = m == 13 ? -2.75 : 0.0; side = m == 13 ? sin (t * 9.0) * 0.38 : 0.0; }
			}
			mat2 r = r2 (a); d.yz = r * d.yz; n.yz = r * n.yz;
			if (side != 0.0) { mat2 k = r2 (side); d.xy = k * d.xy; n.xy = k * n.xy; }
		}
		else if (m == 20) d.x += sin (t * 1.9) * 0.055;
		else if (m == 21) d.y += abs (sin (t * 3.1)) * 0.06;
		else if (m == 23) d.z += sin (t * 1.5) * 0.06;
		else if (m == 24) { float k = i_tint.g; mat2 r = r2 (sin (t * 1.4) * 0.15 * k); d.xy = r * d.xy; n.xy = r * n.xy; mat2 s = r2 (sin (t * 1.9 + 1.0) * 0.07 * k); d.yz = s * d.yz; n.yz = s * n.yz; }
		else if (m == 25) d.y -= abs (sin (t * 1.3)) * 0.17;
		else if (m == 26) { d.x += sin (t * 0.9) * 0.15; d.z += cos (t * 0.7) * 0.10; }
		else if (m >= 27 && m <= 29) d.y -= 0.10 * (1.0 - smoothstep (0.1, 0.7, sin (t * 3.2 + float (m) * 2.1)));
)";

static const char *FLOORFN = R"(
float star5 (vec2 p, float r) { float a = atan (p.x, p.y), k = cos (floor (0.5 + a * 0.7958) * 1.2566 - a) * length (p); return k - r * (0.62 + 0.38 * cos (a * 5.0) * 0.4); }
vec3 dots_ (vec3 c, vec2 w, float sc, float seed, vec3 a, vec3 b, vec3 d2, float px, float dens)
{	// des confettis jetés sur une moquette : ronds, anneaux et traits ; dens : la part des cases qui en ont un
	vec2 q = w * sc, i = floor (q), f = fract (q) - 0.5;
	float h = hash_ (i + seed), k = hash_ (i + seed + 17.3);
	vec2 o = (vec2 (hash_ (i + seed + 3.1), hash_ (i + seed + 9.7)) - 0.5) * 0.5;
	vec3 col = h < 0.33 ? a : h < 0.66 ? b : d2;
	float r = length (f - o), e = 0.8 * sc / px, m;
	if (k < 0.35) m = 1.0 - smoothstep (0.09 - e, 0.09 + e, r);
	else if (k < 0.6) m = 1.0 - smoothstep (0.035 - e, 0.035 + e, abs (r - 0.15));
	else if (k < 0.85) { float an = h * 30.0; vec2 u = vec2 (cos (an), sin (an)), v = f - o; m = (1.0 - smoothstep (0.03 - e, 0.03 + e, abs (dot (v, u.yx * vec2 (-1.0, 1.0))))) * (1.0 - smoothstep (0.18, 0.20, abs (dot (v, u)))); }
	else m = 0.0;
	return mix (c, col, m * 0.9 * step (hash_ (i + seed + 41.7), dens));
}
float seam (vec2 q, float w) { vec2 a = abs (fract (q) - 0.5); return smoothstep (0.5 - w - 0.012, 0.5 - w + 0.006, max (a.x, a.y)); }
)";
static const char *FLOOR = R"(
	if (kind >= 9 && kind <= 25) {
		float fz = 0.93 + 0.14 * n3;	// (le grain)
		vec2 iw = floor (w); float ck = mod (iw.x + iw.y, 2.0);
		if (kind == 9) { c = mix (vec3 (0.050, 0.040, 0.150), vec3 (0.075, 0.045, 0.200), n2) * fz; c = dots_ (c, w, 1.9, 1.0, vec3 (0.02, 0.62, 0.85), vec3 (0.90, 0.10, 0.50), vec3 (0.95, 0.62, 0.08), u_px, 0.58); c = dots_ (c, w + 5.37, 3.3, 7.0, vec3 (0.20, 0.55, 0.30), vec3 (0.45, 0.22, 0.85), vec3 (0.02, 0.50, 0.70), u_px, 0.30); }
		else if (kind == 10) { c = vec3 (0.32, 0.33, 0.36) * (0.86 + 0.2 * n2) * fz; c *= 1.0 - 0.18 * seam (w * 0.5, 0.004); spec = 0.10; }
		else if (kind == 11) { float k = mod (floor (w.x * 2.0) + floor (w.y * 2.0), 2.0); c = mix (vec3 (0.70, 0.07, 0.07), vec3 (0.86, 0.82, 0.74), k); c *= 1.0 - 0.15 * seam (w * 2.0, 0.006); spec = 0.18; }
		else if (kind == 12 || kind == 17) { float col = floor (w.x * 4.0), y = w.y * 0.7 + hash_ (vec2 (col, 2.0)) * 3.0; vec3 A = kind == 12 ? vec3 (0.58, 0.36, 0.17) : vec3 (0.20, 0.095, 0.055), B = kind == 12 ? vec3 (0.70, 0.46, 0.24) : vec3 (0.29, 0.145, 0.085); c = mix (A, B, hash_ (vec2 (col, floor (y)))) * (0.92 + 0.14 * n3); float g = max (smoothstep (0.455, 0.485, abs (fract (w.x * 4.0) - 0.5)), smoothstep (0.488, 0.496, abs (fract (y) - 0.5))); c *= 1.0 - 0.45 * g; spec = 0.12; }
		else if (kind == 13) { c = mix (vec3 (0.76, 0.78, 0.80), vec3 (0.84, 0.85, 0.86), hash_ (floor (w * 2.0))); c *= 1.0 - 0.25 * seam (w * 2.0, 0.008); spec = 0.2; }
		else if (kind == 14) { c = vec3 (0.028, 0.030, 0.070) * fz; float y = w.y + 0.26 * sin (w.x * 3.1416 * 1.6) , b = abs (fract (y * 0.5) - 0.5), z2 = abs (fract (y * 0.5 + 0.32) - 0.5), e = 0.5 / u_px; c = mix (c, vec3 (0.95, 0.10, 0.55), 1.0 - smoothstep (0.016 - e, 0.016 + e, b)); c = mix (c, vec3 (0.05, 0.75, 0.90), 1.0 - smoothstep (0.016 - e, 0.016 + e, z2)); c = dots_ (c, w + 2.2, 1.7, 4.0, vec3 (0.95, 0.70, 0.10), vec3 (0.35, 0.90, 0.35), vec3 (0.55, 0.30, 0.95), u_px, 0.6); }
		else if (kind == 15) { float k = mod (floor (w.x * 2.0) + floor (w.y * 2.0), 2.0); c = mix (vec3 (0.045, 0.045, 0.060), vec3 (0.80, 0.80, 0.78), k) * (0.96 + 0.06 * n3); spec = 0.3; }
		else if (kind == 16) { float k = sin (w.x * 6.2832) * 0.10; float y = fract (w.y * 1.2 + k); c = mix (vec3 (0.020, 0.165, 0.290), vec3 (0.030, 0.270, 0.400), step (0.5, y)) * fz; c = dots_ (c, w, 1.45, 5.0, vec3 (0.75, 0.90, 0.85), vec3 (0.98, 0.55, 0.30), vec3 (0.10, 0.60, 0.65), u_px, 0.6); }
		else if (kind == 18) { vec2 q = vec2 (w.x + w.y, w.x - w.y); float k = mod (floor (q.x) + floor (q.y), 2.0); c = mix (vec3 (0.185, 0.065, 0.330), vec3 (0.290, 0.110, 0.470), k) * fz; vec2 a = abs (fract (q) - 0.5); c = mix (c, vec3 (0.95, 0.68, 0.20), smoothstep (0.462, 0.474, max (a.x, a.y)) * 0.9); }
		else if (kind == 19) { float v = abs (texture (u_noise, w * 0.13 + n2 * 0.05).r - 0.5); c = mix (vec3 (0.86, 0.84, 0.82), vec3 (0.55, 0.54, 0.57), 1.0 - smoothstep (0.0, 0.06, v)); c *= 1.0 - 0.18 * seam (w, 0.003); spec = 0.45; }
		else if (kind == 20) { c = vec3 (0.020, 0.024, 0.055); vec2 a = abs (fract (w * 2.0) - 0.5); float l = smoothstep (0.455, 0.480, max (a.x, a.y)); float pu = 0.65 + 0.35 * sin ((w.x + w.y) * 1.2 - u_time * 1.8); c = mix (c, vec3 (0.05, 0.80, 1.0) * pu, l); spec = 0.2; }
		else if (kind == 21) { c = vec3 (0.74, 0.71, 0.66) * (0.97 + 0.05 * n3); for (int k = 0; k < 2; k++) { float sc = k == 0 ? 6.0 : 11.0; vec2 q = w * sc + float (k) * 3.3, i = floor (q); float h = hash_ (i); vec2 o = vec2 (hash_ (i + 5.0), hash_ (i + 8.0)) * 0.6 - 0.3; vec2 v = fract (q) - 0.5 - o; if (max (abs (v.x + v.y * h), abs (v.y)) < 0.13 + 0.08 * h) c = h < 0.3 ? vec3 (0.78, 0.33, 0.27) : h < 0.6 ? vec3 (0.20, 0.42, 0.44) : h < 0.8 ? vec3 (0.86, 0.62, 0.25) : vec3 (0.35, 0.33, 0.37); } spec = 0.25; }
		else if (kind == 22) { vec2 i = floor (w); float ph = hash_ (i) * 6.2832 + u_time * (1.2 + 1.5 * hash_ (i + 4.0)); vec3 k = 0.5 + 0.5 * cos (vec3 (0.0, 2.1, 4.2) + ph); vec2 a = abs (f - 0.5); c = k * k * (0.55 + 0.45 * smoothstep (0.5, 0.1, length (f - 0.5))) * 0.95; c = mix (c, vec3 (0.03), smoothstep (0.455, 0.47, max (a.x, a.y))); spec = 0.2; }
		else if (kind == 23) { c = mix (vec3 (0.50, 0.48, 0.49), vec3 (0.57, 0.55, 0.54), hash_ (floor (w * 2.0))) * (0.92 + 0.13 * n3); c *= 1.0 - 0.17 * seam (w * 2.0, 0.012); }
		else if (kind == 24) {	// la rue : deux cases, mask 1 le bord nord, 2 le bord sud
			c = vec3 (0.092, 0.098, 0.125) * (0.90 + 0.22 * n3) * (0.93 + 0.14 * n1);
			float e = mask == 1 ? f.y : 1.0 - f.y, m = mask == 1 ? 1.0 - f.y : f.y;
			c = mix (c, vec3 (0.86, 0.86, 0.80), (1.0 - smoothstep (0.02, 0.03, m)) * step (0.5, fract (w.x * 0.5)) * 0.85);
			c *= mix (0.6, 1.0, smoothstep (0.0, 0.07, e));
			if (vr == 1) { float sx = abs (fract (w.x * 3.0) - 0.5); c = mix (c, vec3 (0.88), step (sx, 0.24) * 0.85); }
		}
		else if (kind == 25) { c = vec3 (0.24, 0.245, 0.27) * (0.88 + 0.24 * n3); if (vr == 1) { float b = min (f.x, 1.0 - f.x); c = mix (c, vec3 (0.85), 1.0 - smoothstep (0.03, 0.045, b)); } }
		vr = 0;
	}
)";
void World::hooks () { gfxLimb = LIMB, gfxFloor = FLOOR, gfxFloorFn = FLOORFN; }

// --- le décor ---------------------------------------------------------------------------------------------------------

static int M (const char *n) { return G.model (n); }
constexpr int FW = MAPW * FINE, FH = MAPH * FINE;

void World::put (const char *m, v3 p, float ry, float s, float ph, int var) { int k = M (m); if (k >= 0) { const ModelInfo &q = G.models[(size_t) k]; scene.push_back ({ k, inst (p, ry, s, ph, var), std::max (q.hi.x - q.lo.x, q.hi.y) * s }); } }

void World::lamp (std::vector<uint8_t> &t, float x, float z, float rad, float R, float Gg, float B)
{
	float c[3] = { R, Gg, B };
	int x0 = std::max (0, (int) ((x - rad) * FINE)), x1 = std::min (FW - 1, (int) ((x + rad) * FINE)), z0 = std::max (0, (int) ((z - rad) * FINE)), z1 = std::min (FH - 1, (int) ((z + rad) * FINE));
	for (int j = z0; j <= z1; j++) for (int i = x0; i <= x1; i++) {
		float dx = (i + .5f) / FINE - x, dz = (j + .5f) / FINE - z, k = 1 - sqrtf (dx * dx + dz * dz) / rad;
		if (k <= 0) continue;
		k = k * k * (3 - 2 * k);
		uint8_t *p = &t[(size_t) (j * FW + i) * 4];
		for (int q = 0; q < 3; q++) { float a = p[q] / 255.0f, b = c[q] * k; p[q] = (uint8_t) (255 * std::min (1.0f, sqrtf (a * a + b * b))); }
	}
}
static void rgb (uint32_t c, float &r, float &g, float &b) { r = (c >> 16 & 255) / 255.0f, g = (c >> 8 & 255) / 255.0f, b = (c & 255) / 255.0f; r *= r, g *= g, b *= b; r = sqrtf (r), g = sqrtf (g), b = sqrtf (b); }

void World::reset ()
{
	if (defM.empty ()) for (int i = 0; i < NDEFS; i++) defM.push_back (M (DEFS[i].id));
	bits.clear (), cars.clear (), seenRev = -1, dirty = true, hover = hidden = -1, busX = -99;
	static const float LZ[2] = { OZ + GH + 3.55f, OZ + GH + 4.45f };
	for (int i = 0; i < 7; i++) cars.push_back ({ M (("car" + std::to_string (r.i (4))).c_str ()), r.i (4), r.f (-10, 90), LZ[i & 1], r.f (2.6f, 4.0f) * (i & 1 ? -1 : 1) });
}

void World::paint (Hall &h)
{
	seenRev = h.rev, seenCity = h.city, seenName = h.name, dirty = false;
	scene.clear (), walls.clear (), sign.clear ();
	cells.assign ((size_t) (MAPW * MAPH * 4), 0), fine.assign ((size_t) (FW * FH * 4), 0), lights.assign ((size_t) (FW * FH * 4), 0);
	for (size_t i = 0; i < fine.size (); i += 4) fine[i] = 255;
	auto cell = [&] (int x, int z) -> uint8_t * { return &cells[(size_t) (z * MAPW + x) * 4]; };
	const int ZS = OZ + GH;		// le trottoir commence ici
	static const char *TREES[4][3] = { { "tree_a", "tree_b", "tree_a" }, { "palm", "palm", "tree_a" }, { "pine", "pine", "tree_b" }, { "tree_a", "tree_b", "tree_a" } };
	auto tree = [&] (float x, float z, uint32_t k) { put (TREES[h.city][k % 3], { x, 0, z }, hashf ((int) x, (int) z, 4) * 6.28f, .85f + .4f * hashf ((int) x, (int) z, 5), hashf ((int) x, (int) z, 6)); };
	for (int z = 0; z < MAPH; z++) for (int x = 0; x < MAPW; x++) {
		uint8_t *p = cell (x, z);
		int gx = x - OX, gz = z - OZ;
		if ((z >= ZS && z < ZS + 3) || z == ZS + 5 || z == ZS + 6) p[0] = 23;
		else if (z == ZS + 3 || z == ZS + 4) p[0] = 24, p[1] = z == ZS + 3 ? 1 : 2, p[2] = gx == 12 || gx == 13;
		else if (gx >= -7 && gx < 0 && gz >= 0 && gz < GH) p[0] = 25, p[2] = gz % 6 < 4 && gx < -1;	// le parking
		else if (gx >= -1 && gx <= GW && gz >= -1 && gz < GH) {
			int q = Hall::roomAt (gx, gz);
			if (q >= 0 && h.open (q)) p[0] = (uint8_t) (9 + look (h, q, false));
			else if (q >= 0) {
				p[0] = 4;
				if (saleMode && h.roomReady (q)) {
					p[3] |= 2 | (sale == q ? 4 : 0);
					const RoomDef &R = ROOMS[q];
					if (gx == R.x + R.w - 1) p[3] |= 16;
					if (gz == R.z + R.d - 1) p[3] |= 32;
					if (gx == R.x) p[3] |= 64;
					if (gz == R.z) p[3] |= 128;
				}
			} else p[0] = 23;
		} else if (h.city == 3 && z < ZS) p[0] = (x % 11 < 8 && z % 9 < 7) ? 23 : 7;
		p[3] |= 0;
	}
	// les chantiers des pièces à vendre
	for (int k = 0; k < NROOMS; k++) if (!h.open (k)) {
		const RoomDef &R = ROOMS[k];
		float cx = OX + R.x + R.w * .5f, cz = OZ + R.z + R.d * .5f;
		if (h.roomReady (k)) put ("forsale", { cx, 0, cz }, PI / 4, 1.5f);
		for (int i = 0; i < 5; i++) { float a = hashf (k, i, 1), b = hashf (k, i, 2); v3 p { OX + R.x + .8f + a * (R.w - 1.6f), 0, OZ + R.z + .8f + b * (R.d - 1.6f) }; if (fabsf (p.x - cx) + fabsf (p.z - cz) < 1.8f) continue; put (i % 3 == 0 ? "pallet" : i % 3 == 1 ? "cone" : "bush", p, a * 6, 1, b); }
	}
	// la rue, les arbres, les immeubles
	for (int x = 3; x < MAPW; x += 7) {
		put ("streetlamp", { x + .5f, 0, ZS + 2.72f }, 0), lamp (lights, x + .5f, ZS + 3.2f, 3.4f, .80f, .62f, .38f);
		put ("streetlamp", { x + 4.0f, 0, ZS + 5.28f }, PI), lamp (lights, x + 4.0f, ZS + 4.8f, 3.4f, .80f, .62f, .38f);
	}
	for (int x = 1; x < MAPW; x += 4) if (x < OX - 6 || x > OX + GW + 3) tree (x + .5f, ZS + 7.6f, (uint32_t) x); else put ("bush", { x + .5f, 0, ZS + 7.4f }, x * 1.7f, 1.1f, hashf (x, 3));
	uint32_t s = 77 + (uint32_t) h.city * 13;
	auto bld = [&] (float x, float z, float ry, uint32_t k) { char n[8]; snprintf (n, sizeof n, "bld%u", h.city == 3 ? k % 4 : h.city == 0 ? k % 8 : 4 + k % 4); put (n, { x, 0, z }, ry, h.city == 3 ? 1.35f : 1.1f, hashf ((int) x, (int) z, 8), (int) (k / 8 % 3)); lamp (lights, x, z + 1.2f, 3, .5f, .38f, .24f); };
	for (int x = 4; x < MAPW; x += 6) if (h.city != 2 || x % 12 == 4) bld ((float) x, OZ - 12.0f, 0, hash2 (x, 1, s)), bld (x + 1.0f, ZS + 13.0f, PI, hash2 (x, 2, s));
	for (int z = 14; z < ZS; z += 6) bld (OX - 14.0f, (float) z, PI / 2, hash2 (z, 3, s)), bld (OX + GW + 11.0f, (float) z, -PI / 2, hash2 (z, 4, s));
	for (int z = 1; z < MAPH; z++) for (int x = 1; x < MAPW; x++) {
		uint8_t *p = cell (x, z);
		if (p[0] || (x > OX - 8 && x < OX + GW + 1 && z > OZ - 2)) continue;
		float q = hashf (x, z, s);
		bool near_ = (abs (z - (OZ - 12)) < 3) || abs (z - (ZS + 13)) < 3 || abs (x - (OX - 14)) < 3 || abs (x - (OX + GW + 11)) < 3;
		if (q < (h.city == 2 ? .16f : .07f) && !near_) tree (x + .5f, z + .5f, hash2 (x, z, 9)); else if (q > .95f) put ("bush", { x + .5f, 0, z + .5f }, q * 90, 1, q);
	}
	for (int z = 0; z < 4; z++) if (hashf (z, 5, s) < .8f) { char n[8]; snprintf (n, sizeof n, "car%d", (int) (hash2 (z, 6, s) % 4)); put (n, { OX - 4.5f + (z & 1) * 1.0f, 0, OZ + 2.0f + z * 5.0f }, PI / 2 * (z & 1 ? 1 : -1), 1, 0, (int) (hash2 (z, 7, s) % 4)); }

	// les murs
	auto dark = [&] (float x0, float z0, float x1, float z1, float a) { for (int j = std::max (0, (int) (z0 * FINE)); j < std::min ((float) FH, z1 * FINE); j++) for (int i = std::max (0, (int) (x0 * FINE)); i < std::min ((float) FW, x1 * FINE); i++) { uint8_t &q = fine[(size_t) (j * FW + i) * 4 + 1]; q = std::max (q, (uint8_t) (a * 255)); } };
	int mw[NWALLS], ml[NWALLS]; for (int i = 0; i < NWALLS; i++) { std::string n = "w" + std::to_string (i); mw[i] = M (n.c_str ()), ml[i] = M ((n + "l").c_str ()); }
	int doorM = M ("wdoor"), fr = M ("front"), frh = M ("fronth"), po = M ("post"), poh = M ("posth");
	for (int z = 0; z < GH; z++) for (int x = 0; x < GW; x++) {
		if (!h.owned (x, z)) continue;
		int q = Hall::roomAt (x, z);
		for (int k = 0; k < 4; k++) {
			int e = h.edge (x, z, k);
			if (!e) continue;
			v3 p { OX + x + .5f + (k == 1 ? .5f : k == 3 ? -.5f : 0), 0, OZ + z + .5f + (k == 0 ? .5f : k == 2 ? -.5f : 0) };
			float ry = (float) ((k + 2) & 3) * PI / 2;
			int nx = x + (k == 1) - (k == 3), nz = z + (k == 0) - (k == 2);
			bool inner = h.owned (nx, nz);
			if (e == 2) { if (k == 2) walls.push_back ({ doorM, doorM, inst (p, ry), -1 }); continue; }
			if (e == 4) continue;
			if (e == 3) { walls.push_back ({ frh, fr, inst (p, 0), 0 }); continue; }
			if (inner && !(ROOMS[q].staff && !ROOMS[Hall::roomAt (nx, nz)].staff) && !(ROOMS[q].staff && q == R_STUDIO)) continue;	// (une cloison : une fois)
			walls.push_back ({ inner ? ml[look (h, q, true)] : mw[look (h, q, true)], ml[look (h, q, true)], inst (p, ry), inner ? -1 : k });
			if (k == 0) dark (p.x - .5f, p.z - .35f, p.x + .5f, p.z, .5f); else if (k == 2) dark (p.x - .5f, p.z, p.x + .5f, p.z + .35f, .5f); else if (k == 1) dark (p.x - .35f, p.z - .5f, p.x, p.z + .5f, .5f); else dark (p.x, p.z - .5f, p.x + .35f, p.z + .5f, .5f);
		}
	}
	for (int x = 0; x <= GW; x++) { bool a = x > 0 && h.owned (x - 1, GH - 1), b = x < GW && h.owned (x, GH - 1); if (a != b || (a && b && x % 4 == 0 && x != 12)) walls.push_back ({ poh, po, inst ({ (float) OX + x, 0, (float) ZS }), 0 }); }
	v3 door { OX + 13.0f, 0, (float) ZS };
	put ("gate", door, 0), put ("mat", { door.x, 0.005f, door.z + .62f }, 0), lamp (lights, door.x, door.z + .5f, 2.4f, .52f, .24f, .44f);
	// le compteur, la batterie ; les ombrières sur le parking
	put ("meter", { OX + 10.6f, 0, OZ + GH + .32f }, 0);
	if (h.gadgets & GR_BATTERY) put ("battery", { OX + 9.6f, 0, OZ + GH + .38f }, 0);
	for (int k = 0; k < h.solar; k++) put ("solar", { OX - 4.1f, 0, OZ + 17.6f - 5.2f * (float) k }, 0);
	// le nom, en lettres posées sur la façade
	{
		std::string up; for (size_t i = 0; i < h.name.size (); i++) { unsigned char c = (unsigned char) h.name[i]; if (c == 0xC3 && i + 1 < h.name.size ()) { unsigned char d = (unsigned char) h.name[++i] & 0x1F; static const char *T = "AAAAAAACEEEEIIIIDNOOOOO OUUUUY  "; up += T[d]; } else if (c < 0x80) up += (char) toupper (c); }
		float wd = 0; auto adv = [] (char c) { return c == ' ' ? .22f : c == 'I' || c == '1' || c == '!' ? .22f : c == 'M' || c == 'W' ? .42f : .335f; };
		for (char c : up) wd += adv (c);
		float sc = std::min (1.45f, 3.7f / std::max (.5f, wd)), x = OX + 16.1f - wd * sc / 2;
		for (int i = 0; i < 4; i++) sign.push_back ({ M ("signboard"), inst ({ OX + 14.6f + i, .60f, ZS + .02f }), 1 });
		for (char c : up) { char n[8]; snprintf (n, sizeof n, "L_%c", c); int m = c == ' ' ? -1 : M (n); if (m >= 0) sign.push_back ({ m, inst ({ x + adv (c) * sc / 2, .60f + .31f - .18f * sc, ZS + .10f }, 0, sc), 1 }); x += adv (c) * sc; }
		lamp (lights, OX + 16.1f, ZS + .7f, 2.2f, .15f, .28f, .50f);
	}
	// la lumière : les plafonniers des pièces, puis les machines, les néons et les coins à thème
	for (int z = 0; z < GH * FINE; z++) for (int x = 0; x < GW * FINE; x++) if (h.owned (x / FINE, z / FINE)) {
		uint8_t *p = &lights[(size_t) ((z + OZ * FINE) * FW + x + OX * FINE) * 4];
		bool st = ROOMS[Hall::roomAt (x / FINE, z / FINE)].staff;
		p[0] = st ? 118 : 106, p[1] = st ? 112 : 94, p[2] = st ? 104 : 112, p[3] = 255;
	}
	auto L = [&] (v2 p, float rad, float r_, float g, float b) { lamp (lights, OX + p.x, OZ + p.y, rad, r_, g, b); };
	for (const Item &q : h.items) if (q.def >= 0) {
		const Def &d = q.D ();
		v2 m = q.mid (); float ry = q.r * PI / 2; v2 f { sinf (ry), cosf (ry) };
		if (!(d.flags & (FL_RUG | FL_WALL))) { float in = d.cat == K_DECOR ? .22f : .10f; dark (OX + q.x + in, OZ + q.z + in, OX + q.x + q.w () - in, OZ + q.z + q.d () - in, d.seat == S_CHAIRS || d.cat == K_DECOR ? .45f : .8f); }
		float a, b, c;
		if (q.machine ()) { rgb (FAMS[d.fam].col, a, b, c); L (m + f * .7f, 1.5f + .2f * d.w, a * .52f, b * .52f, c * .52f); }
		else if (!strncmp (d.id, "n_", 2)) { static const uint32_t K[6] = { 0xffd23c, 0xff4f8a, 0x40d0ff, 0xff62d0, 0x5fe07a, 0xb070ff }; rgb (K[(size_t) (q.def * 7) % 6], a, b, c); L (m, 2.6f, a * .72f, b * .72f, c * .72f); }
		else if (!strcmp (d.id, "lamp")) L (m, 2.6f, .92f, .66f, .34f);
		else if (d.flags & (FL_FOOD | FL_DRINK)) L (m + f * .6f, 1.6f, .62f, .56f, .46f);
		else if (d.seat == S_COUNTER || d.seat == S_SERVE || !strcmp (d.id, "menuboard") || !strcmp (d.id, "snacksign")) L (m + f * .5f, 2.4f, .74f, .56f, .36f);
		else if (!strcmp (d.id, "jukebox") || !strcmp (d.id, "disco")) L (m + f * .4f, 2.2f, .80f, .34f, .66f);
		else if (!strcmp (d.id, "aquarium")) L (m + f * .4f, 2.2f, .20f, .60f, .80f);
		else if (!strcmp (d.id, "fountain") || !strcmp (d.id, "goldcab")) L (m, 2.6f, .85f, .68f, .30f);
	}
	for (const Corner &k : h.corners) { float a, b, c; rgb (FAMS[k.fam].col, a, b, c); L (k.p, 2.6f + .16f * k.n, a * .72f, b * .72f, c * .72f); }
	for (int k = 0; k < 2; k++) {	// l'ombre de contact, floutée
		std::vector<uint8_t> t ((size_t) (FW * FH)); for (size_t i = 0; i < t.size (); i++) t[i] = fine[i * 4 + 1];
		for (int z = 1; z < FH - 1; z++) for (int x = 1; x < FW - 1; x++) { size_t i = (size_t) (z * FW + x), w = (size_t) FW; fine[i * 4 + 1] = (uint8_t) ((t[i] * 4 + (t[i - 1] + t[i + 1] + t[i - w] + t[i + w]) * 2 + t[i - w - 1] + t[i - w + 1] + t[i + w - 1] + t[i + w + 1]) / 16); }
	}
	G.setCells (cells.data ()), G.setFine (fine.data ()), G.setLights (lights.data ());
}

Light World::light (const Hall &h, float time, float yaw) const
{
	Light l;
	float hr = h.night ? 22.5f : h.hour (), day = 1 - smooth (18.0f, 21.2f, hr), gold = smooth (16.0f, 18.6f, hr) * (1 - smooth (19.2f, 21.2f, hr));
	float rain = h.evNow == EV_RAIN ? 1 : 0;
	l.sunDir = norm ({ cosf (.95f) * sinf (yaw - 1.0f), sinf (.95f), cosf (.95f) * cosf (yaw - 1.0f) });
	l.sunCol = lerp (v3 { .14f, .17f, .34f }, lerp (v3 { 1.08f, 1.00f, .88f }, v3 { 1.18f, .66f, .40f }, gold), day) * (1 - .45f * rain);
	l.sky = lerp (v3 { .115f, .125f, .27f }, lerp (v3 { .46f, .52f, .64f }, v3 { .48f, .38f, .50f }, gold), day);
	l.ground = lerp (v3 { .06f, .06f, .12f }, v3 { .27f, .26f, .25f }, day);
	l.night = 1 - day, l.time = time;
	l.glow = (.80f + .25f * l.night) * (.10f + .90f * power);
	l.indoor = .46f + .10f * l.night + .16f * (1 - power);
	return l;
}

// --- ce qui bouge -----------------------------------------------------------------------------------------------------

void World::burst (v3 p, int n, uint32_t col, float speed, int kind, float size)
{
	static const uint32_t K[6] = { 0xffc62e, 0xe5484d, 0x3fb54a, 0x2f86f0, 0xb06cff, 0xff8fc0 };
	for (int i = 0; i < n && bits.size () < 900; i++) { float a = r.f (0, 6.28f), e = r.f (.2f, 1.3f), v = speed * r.f (.4f, 1); uint32_t c = col ? col : K[r.i (6)]; bits.push_back ({ p, { cosf (a) * cosf (e) * v, sinf (e) * v, sinf (a) * cosf (e) * v }, r.f (.5f, 1.1f), 1.1f, size * r.f (.7f, 1.3f), 0, 5.5f, c, kind }); }
}
void World::dust (v3 p, float w, float d) { for (int i = 0; i < 12 && bits.size () < 900; i++) { float a = i * .5236f; v3 o { cosf (a) * w * .5f, .06f, sinf (a) * d * .5f }; bits.push_back ({ p + o, o * 1.4f, .5f, .5f, .13f, .22f, 0, 0xd8d0e8, 0 }); } }

void World::update (Hall &h, float dt, float time, const View &)
{
	bool disco = h.evNow == EV_DANCE || h.evNow == EV_TOURNEY;
	if (dirty || seenRev != h.rev || seenCity != h.city || seenName != h.name) paint (h);
	power += ((h.dark () ? 0.0f : 1.0f) - power) * std::min (1.0f, dt * 6);
	if (h.dark () ? r.f () < dt * 2 : h.over && r.f () < dt * 5) power = h.dark () ? .5f : r.f (.35f, .8f);	// (ça clignote ; en surcharge, les néons tremblent)
	if ((lightT -= dt) <= 0 && (disco || seenDisco)) {
		lightT = .10f;
		if (disco) {
			moving = lights;
			static const uint32_t K[4] = { 0xff3fa0, 0x30d0ff, 0xffd030, 0x70ff60 };
			v2 c { 13, 15 }; for (const Corner &k : h.corners) if (k.fam == h.evFam) c = k.p;
			for (int i = 0; i < 6; i++) { float a, b, q, t = time * (.7f + .1f * i) + i * 1.05f; rgb (K[i & 3], a, b, q); lamp (moving, OX + c.x + cosf (t) * (2 + .4f * i), OZ + c.y + sinf (t * 1.3f) * (2 + .3f * i), 1.5f, a, b, q); }
			G.setLights (moving.data ());
		} else G.setLights (lights.data ());
		seenDisco = disco;
	}
	for (Car &c : cars) { if (c.sp > 0) { float z = OZ + GH + (h.van.st == 2 && fabsf (c.x - OX - h.van.x) < 5 ? 3.82f : 3.55f); c.z += clampf (z - c.z, -dt * .5f, dt * .5f); } c.x += c.sp * dt;	// (on contourne la camionnette)
		 if (c.x > MAPW + 12) c.x = -12; if (c.x < -12) c.x = MAPW + 12; }
	if (h.evNow == EV_BUS && busX < -90) busX = -16;
	if (busX > -90) { float stop = OX + 8; float v = busX < stop - .2f ? std::min (5.0f, (stop - busX) * 1.2f + .4f) : h.evNow == EV_BUS && h.evT > EVENTS[EV_BUS].dur - 14 ? 0 : 4; busX += v * dt; if (busX > MAPW + 10) busX = -99; }
	// des étincelles et de la fumée sur ce qui est en panne
	if ((spark -= dt) <= 0) {
		spark = .16f;
		for (const Item &q : h.items) if (q.def >= 0 && q.state == 1 && r.i (2)) { v3 p = at (q.mid (), top (q) * .8f); bits.push_back ({ p + v3 { r.f (-.2f, .2f), 0, r.f (-.2f, .2f) }, { r.f (-.1f, .1f), .5f, 0 }, 1.1f, 1.1f, .10f, .20f, 0, 0x585468, 0 }); if (r.i (4) == 0) burst (p, 5, 0xffd860, 1.6f, 1, .05f); }
			else if (q.def >= 0 && q.state >= 2 && r.i (2)) burst (at (q.mid (), .7f), 1, 0x80ff90, 1.2f, 1, .06f);
		if (h.evNow == EV_RECORD && h.evItem >= 0) burst (at (h.items[(size_t) h.evItem].mid (), 1.2f), 2, 0xffd040, 1.4f, 1, .06f);
		if (h.evNow == EV_DANCE) for (const Item &q : h.items) if (q.machine () && q.D ().fam == MUSIC) burst (at (q.mid (), 1.5f), 1, 0, 1.2f, 2, .05f);
	}
	for (Bit &b : bits) b.life -= dt, b.v.y -= b.grav * dt, b.p = b.p + b.v * dt, b.p.y = std::max (.03f, b.p.y);
	bits.erase (std::remove_if (bits.begin (), bits.end (), [] (const Bit &b) { return b.life <= 0; }), bits.end ());
}

int World::modelOf (int def) const { return def >= 0 && (size_t) def < defM.size () ? defM[(size_t) def] : -1; }
int World::modelOf (const Item &q) const
{
	static int stu[8], rare[4]; static bool ok;
	if (!ok) { ok = true; for (int i = 0; i < 8; i++) stu[i] = M (("stu" + std::to_string (i)).c_str ()); for (int i = 0; i < 4; i++) rare[i] = M (("rare" + std::to_string (i)).c_str ()); }
	if (q.game >= 0 && (size_t) q.game < A.games.size ()) return stu[A.games[(size_t) q.game].genre & 7];
	if (q.rare >= 0) return rare[q.rare & 3];
	return modelOf (q.def);
}
int World::variantOf (const Item &q) const { return q.game >= 0 && (size_t) q.game < A.games.size () ? 1 + A.games[(size_t) q.game].theme : q.rare >= 0 ? 11 + q.rare : q.skin; }
float World::top (const Item &q) const { int m = modelOf (q); return m < 0 ? .5f : G.models[(size_t) m].hi.y + (q.D ().flags & FL_WALL ? .55f : 0); }

Inst World::place (const Hall &, int def, v2 mid, int rot, int variant) const
{
	const Def &d = DEFS[def];
	float ry = rot * PI / 2, off = 0, y = 0;
	if (d.flags & FL_WALL) off = -.38f, y = !strcmp (d.id, "bookshelf") ? .55f : .52f;
	if (!strcmp (d.id, "bookshelf")) off = -.60f;
	if (!strcmp (d.id, "prizebar")) off = .58f;
	if (!strcmp (d.id, "skee")) off = -.16f;
	if (!strcmp (d.id, "desk")) off = .12f;
	if (!strcmp (d.id, "pin_a") || !strcmp (d.id, "pin_b") || !strcmp (d.id, "pin_c")) off = -.04f;
	return inst ({ OX + mid.x + sinf (ry) * off, y, OZ + mid.y + cosf (ry) * off }, ry, 1, hashf ((int) (mid.x * 2), (int) (mid.y * 2), 9), variant);
}

bool World::isHigh (int dir, float yaw) const
{
	if (dir < 0) return true;
	static const float NX[4] = { 0, 1, 0, -1 }, NZ[4] = { 1, 0, -1, 0 };
	return NX[dir] * sinf (yaw) + NZ[dir] * cosf (yaw) < -.05f;
}

void World::drawItem (Hall &h, const Item &q, float time, bool ghost, bool ok)
{
	const Def &d = q.D ();
	int m = modelOf (q);
	Inst i = place (h, q.def, q.mid (), q.r, variantOf (q));
	bool busy = false; for (int s : q.sit) if (s) if (const Guest *g = h.guest (s)) busy |= g->st == GS_PLAY;
	i.tint[1] = busy ? 255 : 0;
	if (ghost) { i.a[1] += .03f; if (!ok) i.tint[0] = 255, i.tint[1] = 60, i.tint[2] = 50, i.tint[3] = 120; G.ghost (m, i); return; }
	if (q.hit > 0) { float k = sinf (q.hit * 9) * q.hit * .10f; i.b[1] = 1 + k, i.b[0] = 1 - k * .5f; }
	if (q.state == 1) i.tint[0] = 10, i.tint[1] = 10, i.tint[2] = 26, i.tint[3] = 165, i.a[3] += sinf (time * 26) * .012f;
	else if (heat && (q.machine () || q.shop ())) { float n = (float) h.netOf (q, h.t < 60 && h.day > 1) / (float) std::max (60, d.cost / 25), k = clampf (n * .5f + .5f, 0, 1); i.tint[0] = (uint8_t) (240 * (1 - k)), i.tint[1] = (uint8_t) (60 + 170 * k), i.tint[2] = 50, i.tint[3] = 175; }
	else if (q.off) i.tint[0] = 8, i.tint[1] = 9, i.tint[2] = 20, i.tint[3] = 140;
	else if ((int) (&q - h.items.data ()) == hover) i.tint[0] = i.tint[1] = i.tint[2] = 255, i.tint[3] = 34;
	G.add (m, i);
	if (d.seat == S_COUNTER) {	// la carte du moment, posée sur le comptoir
		int n = 0; for (int k : h.menu) if (k >= 0 && h.dishReady (k) && n < 3) { v2 o { (n - 1) * .98f + .32f, .05f }; float ry = q.r * PI / 2; v2 p { cosf (ry) * o.x + sinf (ry) * o.y, -sinf (ry) * o.x + cosf (ry) * o.y }; G.add (M (DISHES[k].model), inst (at (q.mid () + p, .86f), ry + .5f, .85f)); n++; }
	} else if (d.seat == S_SERVE) {
		float ry = q.r * PI / 2; int n = 0, first = 0; for (const Item &o : h.items) { if (&o == &q) break; first += o.def == q.def; }
		for (int k = first * 6; k < first * 6 + 6 && k < 12; k++, n++) if (h.shelf[k] >= 0) { v2 o { (n % 6 - 2.5f) * .44f, .60f }; v2 p { cosf (ry) * o.x + sinf (ry) * o.y, -sinf (ry) * o.x + cosf (ry) * o.y }; G.add (M (PRIZES[h.shelf[k]].model), inst (at (q.mid () + p, .84f), ry, .62f)); }
		Place b = h.behind (q, 0); Inst w = inst (at (b.p), b.ry, 1, .3f); pose (w, PO_IDLE); w.a[1] = .008f * sinf (time * 3); G.add (M ("host"), w);
	} else if (!strcmp (d.id, "bench") && !h.resto.empty ()) {
		const Resto &z = h.resto[0]; float ry = q.r * PI / 2;
		Item t; t.def = z.def, t.rare = z.rare; Inst j = inst (at (q.mid () + v2 { sinf (ry) * 1.35f, cosf (ry) * 1.35f } + v2 { cosf (ry) * .75f, -sinf (ry) * .75f }), ry, .8f, 0, z.rare >= 0 ? 11 + z.rare : 0);
		(void) j; Inst k = inst (at (q.mid (), .80f), ry + time * .3f, .42f, 0, z.rare >= 0 ? 11 + z.rare : 0); G.add (modelOf (t), k);
	}
	if (q.up) {	// les améliorations se voient : une petite enseigne qui tourne, une par niveau
		int n = (q.up & 1) + (q.up >> 1 & 1) + (q.up >> 2 & 1);
		for (int s = 0; s < n; s++) G.add (M ("i_star"), inst (at (q.mid () + v2 { (s - (n - 1) * .5f) * .22f, 0 }, top (q) + .04f), time * 1.4f + s, .20f));
	}
}

void World::draw (Hall &h, float time, float, float yaw)
{
	for (auto &o : scene) if (G.visible ({ o.i.a[0], o.i.a[1], o.i.a[2] }, o.r)) G.add (o.m, o.i);
	for (auto &o : sign) if (G.visible ({ o.i.a[0], o.i.a[1], o.i.a[2] }, 1)) G.add (o.m, o.i);
	bool hi[4]; for (int k = 0; k < 4; k++) hi[k] = !low && isHigh (k, yaw);
	for (auto &w : walls) if (G.visible ({ w.i.a[0], 0, w.i.a[2] }, 1)) G.add (w.dir < 0 || hi[w.dir] ? w.hi : w.lo, w.i);
	for (size_t i = 0; i < h.items.size (); i++) {
		const Item &q = h.items[i];
		if (q.def < 0 || (int) i == hidden) continue;
		if (!G.visible (at (q.mid ()), std::max (q.w (), q.d ()) * .75f + .5f)) continue;
		if ((q.D ().flags & FL_WALL) && !hi[(q.r + 2) & 3]) continue;
		drawItem (h, q, time);
	}
	static const char *TR[3] = { "trash0", "trash1", "trash2" };
	for (const Trash &t : h.trash) if (G.visible (at (t.p), .3f)) G.add (M (TR[t.kind % 3]), inst (at (t.p, .01f), t.a, 1.25f));
	auto hand = [&] (int m, v2 p, float ry, float f, float y, float s) { G.add (m, inst (at (p + v2 { sinf (ry) * f, cosf (ry) * f }, y), ry, s)); };
	for (const Guest &g : h.guests) {
		if (!G.visible (at (g.p), .5f)) continue;
		int m = M (g.model);
		float y = g.y, ry = g.ry, t = time + g.phase * 6.28f;
		if (g.pose == PO_CHEER) y += fabsf (sinf (t * 6)) * .14f; else if (g.pose == PO_DANCE) y += fabsf (sinf (t * 7.6f)) * .06f, ry += sinf (t * 1.9f) * .9f; else if (g.pose == PO_WALK) y += fabsf (sinf (t * 9)) * .025f; else if (g.pose == PO_HIT) y += fabsf (sinf (t * 9)) * .02f;
		Inst i = inst (at (g.p, y), ry, g.type == G_TEEN ? .92f : 1, g.phase, g.variant);
		pose (i, g.pose == PO_WALK && g.prize < -1 ? PO_CARRY : g.pose);
		if (g.pose == PO_WALK && g.prize < -1) pose (i, PO_WALK);
		G.add (m, i);
		if (g.prize < -1) hand (M (PRIZES[-2 - g.prize].model), g.p, ry, .27f, y + .34f, .62f);
		else if (g.food >= 0 && g.st != GS_ORDER) {
			if (g.st == GS_EAT && g.seat >= 0) hand (M (DISHES[g.food].model), g.p, g.ry, .40f, .475f, .80f);
			else hand (M (DISHES[g.food].model), g.p, ry, .27f, y + .42f, .60f);
		}
	}
	for (const Worker &w : h.staff) {
		if (h.night || !G.visible (at (w.p), .5f)) continue;
		Inst i = inst (at (w.p, w.pose == PO_WALK ? fabsf (sinf (time * 9)) * .025f : 0), w.ry, 1, hashf (w.first, w.trade, 2), w.variant);
		pose (i, w.pose); G.add (M (w.model), i);
		if (w.spot == -9 && w.pose == PO_WAVE) hand (M ("placard"), w.p, w.ry, .16f, .52f + .04f * sinf (time * 5 + (float) w.first), 1.2f);
	}
	for (Car &c : cars) if (G.visible ({ c.x, 0, c.z }, 1)) G.add (c.m, inst ({ c.x, 0, c.z }, c.sp > 0 ? PI / 2 : -PI / 2, 1, 0, c.v));
	if (h.van.st) G.add (M ("van"), inst (at ({ h.van.x, GH + (h.van.st == 2 ? 2.98f : 2.98f + .55f * clampf (fabsf (h.van.x - 15.2f) / 5, 0, 1)) }), PI / 2, 1));
	for (const Visitor &v : h.visitors) {
		if (!G.visible (at (v.p), .6f)) continue;
		bool walk = v.pose == PO_WALK || v.pose == PO_CARRY; float y = walk ? fabsf (sinf (time * 9)) * .025f : 0;
		Inst i = inst (at (v.p, y), v.ry, 1, .2f * (float) v.kind, v.kind == V_COURIER ? v.variant : 0);
		pose (i, v.kind == V_POST && v.phase == 1 ? (int) PO_WALK : v.pose), G.add (M (v.kind == V_COURIER ? "courier" : v.kind == V_ELEC ? "worker" : "postie"), i);
		if (v.kind == V_COURIER && v.good >= 0) hand (M ("crate"), v.p, v.ry, .32f, y + .26f, 1), hand (M (goodOf (v.good).model), v.p, v.ry, .32f, y + .40f, .75f);
		else if (v.kind == V_POST && v.phase < 3) hand (M ("envelope"), v.p, v.ry, .24f, y + .36f, 1);
	}
	if (h.van.st == 2) { int n = 0; for (int k : h.cargo) n += k; for (int k = 0; k < std::min (4, (n + CRATE * 2 - 1) / (CRATE * 2)); k++) G.add (M ("crate"), inst (at ({ h.van.x - 1.55f, GH + 2.95f }, .26f * (float) k), .1f * (float) (k % 3) - .1f)); }
	if (busX > -90) G.add (M ("bus"), inst ({ busX, 0, OZ + GH + 3.5f }, PI / 2, 1));
	if (h.evNow == EV_HAPPY || h.evNow == EV_BIRTHDAY) for (int s = -1; s <= 1; s += 2) G.add (M ("balloons"), inst ({ OX + 13 + s * 1.45f, 0, OZ + GH + .5f }, 0, 1.2f, s * .2f));
	if (h.evNow == EV_RAIN && G.view.half < 20) for (int i = 0; i < 160 * density; i++) {	// (dehors seulement)
		float x = OX - 6 + hashf (i, 1) * (GW + 14), z = OZ + GH + hashf (i, 2) * 9, t = fmodf (time * 1.7f + hashf (i, 3), 1.0f);
		G.particle ({ { x, 6 * (1 - t), z }, .035f, .5f, 0xbcd4ff, 0 });
	}
	static const uint32_t CF[3] = { 0x4bc7ff, 0xff9e4b, 0x7be08a }; (void) CF;
	for (const Bit &b : bits) { float k = b.life / b.max; uint32_t c = b.col; G.particle ({ b.p, b.size + b.grow * (1 - k), (b.kind == 0 ? .5f : 1.0f) * std::min (1.0f, k * 2), (c & 0xff) << 16 | (c & 0xff00) | (c >> 16 & 0xff), b.kind }); }
}

}
