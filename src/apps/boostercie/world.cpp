// world.cpp -- Booster & Cie : le complexe à l'écran (world.h). Les sols et les poses s'ajoutent aux shaders de Korinville
// (gfxLimb, gfxFloor) ; les murs du côté de la caméra sont bas, ceux du fond portent les affiches. Chaque lieu a sa
// lumière : chaude au magasin, sombre avec une lampe par table dans la salle de jeu, froide à l'imprimerie.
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
				if (po == 1 || po == 20) a = sin (t * 9.0) * 0.72 * sd;
				else if (po == 19) a = sin (t * 15.0) * 1.05 * sd;
				else if (po == 2 || po == 10 || po == 7 || po == 15 || po == 16) a = -1.48;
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
				else if (po == 9 || po == 20) a = -1.25;
				else if (po == 10 || po == 14) a = m == 13 ? -1.15 - 0.95 * max (0.0, sin (t * 2.2)) : -0.95;
				else if (po == 11) a = m == 13 ? -0.8 - 1.5 * sin (t * 3.4) : -0.5;
				else if (po == 12) a = 0.20;
				else if (po == 13) { a = m == 13 ? -2.75 : 0.0; side = m == 13 ? sin (t * 9.0) * 0.38 : 0.0; }
				else if (po == 15) { a = -1.02 + sin (t * 1.1) * 0.05; if (m == 13) a -= 0.55 * smoothstep (0.80, 0.98, sin (t * 1.25 + i_a.x * 3.0)); }	// un éventail de cartes, et parfois on pose
				else if (po == 16) a = m == 13 ? -1.02 + sin (t * 6.5) * 0.13 : -0.86;
				else if (po == 17) a = m == 13 ? -0.95 + sin (t * 1.4) * 0.16 : 0.05;
				else if (po == 18) a = -1.45 + sin (t * 24.0) * 0.22;
				else if (po == 19) a = -sin (t * 15.0) * 0.95 * sd;
			}
			mat2 r = r2 (a); d.yz = r * d.yz; n.yz = r * n.yz;
			if (side != 0.0) { mat2 k = r2 (side); d.xy = k * d.xy; n.xy = k * n.xy; }
		}
		else if (m == 24) { float k = i_tint.g; mat2 r = r2 (sin (t * 1.4) * 0.8 * k); d.xz = r * d.xz; n.xz = r * n.xz; }
		else if (m == 30) { mat2 r = r2 (t * 5.0 * i_tint.g); d.yz = r * d.yz; n.yz = r * n.yz; }		// les rouleaux
		else if (m == 31) d.y -= abs (sin (t * 3.2)) * 0.17 * i_tint.g;					// la lame, la pince
		else if (m == 32) { d.x += sin (t * 2.3) * 0.26 * i_tint.g; d.z += cos (t * 1.7) * 0.10 * i_tint.g; }	// le laser
		else if (m == 33) { float k = i_tint.g; mat2 r = r2 (sin (t * 2.4) * 1.1 * k); d.xz = r * d.xz; n.xz = r * n.xz; }	// le bras
)";

static const char *FLOORFN = R"(
float star5 (vec2 p, float r) { float a = atan (p.x, p.y), k = cos (floor (0.5 + a * 0.7958) * 1.2566 - a) * length (p); return k - r * (0.62 + 0.38 * cos (a * 5.0) * 0.4); }
mat2 r2_ (float a) { float c = cos (a), s = sin (a); return mat2 (c, s, -s, c); }
float suit (vec2 p, int k)	// pique, coeur, carreau, trefle : une distance approchée
{
	if (k == 2) return abs (p.x) * 1.25 + abs (p.y) - 0.16;
	if (k == 3) { vec2 q = vec2 (abs (p.x), p.y); return min (min (length (q - vec2 (0.0, 0.07)), length (q - vec2 (0.08, -0.03))) - 0.075, max (abs (p.x) - 0.018 - max (0.0, -p.y - 0.06) * 0.6, abs (p.y + 0.09) - 0.07)); }
	float s = k == 0 ? 1.0 : -1.0; vec2 q = vec2 (abs (p.x), p.y * s);
	float d = min (length (q - vec2 (0.065, -0.035)) - 0.075, max (q.x * 0.80 + q.y * 0.62 - 0.115, -q.y - 0.045));
	return k == 0 ? min (d, max (abs (p.x) - 0.015 - max (0.0, -p.y - 0.08) * 0.6, abs (p.y + 0.11) - 0.06)) : d;
}
float seam (vec2 q, float w) { vec2 a = abs (fract (q) - 0.5); return smoothstep (0.5 - w - 0.012, 0.5 - w + 0.006, max (a.x, a.y)); }
)";
static const char *FLOOR = R"(
	if (kind >= 9 && kind <= 25) {
		float fz = 0.93 + 0.14 * n3;	// (le grain)
		vec2 iw = floor (w); float ck = mod (iw.x + iw.y, 2.0);
		if (kind == 9) { float col = floor (w.x * 4.0), y = w.y * 0.7 + hash_ (vec2 (col, 2.0)) * 3.0; c = mix (vec3 (0.62, 0.42, 0.23), vec3 (0.74, 0.53, 0.31), hash_ (vec2 (col, floor (y)))) * (0.93 + 0.12 * n3); float g = max (smoothstep (0.455, 0.485, abs (fract (w.x * 4.0) - 0.5)), smoothstep (0.488, 0.496, abs (fract (y) - 0.5))); c *= 1.0 - 0.35 * g; spec = 0.12; }
		else if (kind == 10) { c = vec3 (0.32, 0.33, 0.36) * (0.86 + 0.2 * n2) * fz; c *= 1.0 - 0.18 * seam (w * 0.5, 0.004); spec = 0.10; }
		else if (kind == 11) { c = mix (vec3 (0.105, 0.050, 0.190), vec3 (0.135, 0.065, 0.235), n2) * fz; vec2 q = w * 0.72, i = floor (q + 0.5); q -= i; int k = int (mod (i.x + i.y * 2.0, 4.0)); float d = suit (q * 1.15, k), e = 0.9 / u_px; vec3 k1 = k == 1 || k == 2 ? vec3 (0.62, 0.12, 0.26) : vec3 (0.42, 0.28, 0.66); c = mix (c, k1, (1.0 - smoothstep (-e, e, d)) * 0.62); }
		else if (kind == 12) { c = mix (vec3 (0.86, 0.80, 0.68), vec3 (0.80, 0.42, 0.24), ck) * (0.96 + 0.06 * n3); c *= 1.0 - 0.18 * seam (w, 0.005); spec = 0.2; }
		else if (kind == 13) { c = mix (vec3 (0.80, 0.75, 0.66), vec3 (0.87, 0.82, 0.73), hash_ (floor (w * 2.0))); c *= 1.0 - 0.22 * seam (w * 2.0, 0.008); spec = 0.2; }
		else if (kind == 14) { c = mix (vec3 (0.030, 0.045, 0.150), vec3 (0.045, 0.065, 0.200), n2) * fz; vec2 q = w * 0.8, i = floor (q); float h = hash_ (i + 3.0); vec2 o = vec2 (hash_ (i + 9.0), hash_ (i + 4.0)) * 0.4 - 0.2; vec2 v = r2_ (h * 6.0) * (fract (q) - 0.5 - o); float e = 0.8 / u_px, d = star5 (v, 0.09 + 0.10 * h); c = mix (c, h < 0.6 ? vec3 (0.88, 0.66, 0.22) : vec3 (0.50, 0.62, 0.95), (1.0 - smoothstep (-e, e, d)) * step (h, 0.82) * 0.85); }
		else if (kind == 15) { vec2 q = w * 2.2; float cl = floor (q.x), u = fract (q.x), sg = mod (cl, 2.0) < 1.0 ? 1.0 : -1.0, y = (q.y + sg * u * 0.9) * 1.8, k = floor (y); c = mix (vec3 (0.52, 0.32, 0.16), vec3 (0.68, 0.45, 0.25), hash_ (vec2 (cl, k))) * (0.94 + 0.12 * n3); float g = max (smoothstep (0.44, 0.48, abs (fract (y) - 0.5)), smoothstep (0.47, 0.49, abs (u - 0.5))); c *= 1.0 - 0.35 * g; spec = 0.12; }
		else if (kind == 16) { float y = fract (w.y * 0.9 + sin (w.x * 3.1416) * 0.12); c = mix (vec3 (0.030, 0.230, 0.300), vec3 (0.045, 0.310, 0.370), smoothstep (0.45, 0.55, y)) * fz; c = mix (c, vec3 (0.55, 0.85, 0.80), (1.0 - smoothstep (0.02, 0.035, abs (y - 0.5))) * 0.45); }
		else if (kind == 17) { float col = floor (w.x * 4.0), y = w.y * 0.7 + hash_ (vec2 (col, 2.0)) * 3.0; c = mix (vec3 (0.20, 0.095, 0.055), vec3 (0.29, 0.145, 0.085), hash_ (vec2 (col, floor (y)))) * (0.92 + 0.14 * n3); float g = max (smoothstep (0.455, 0.485, abs (fract (w.x * 4.0) - 0.5)), smoothstep (0.488, 0.496, abs (fract (y) - 0.5))); c *= 1.0 - 0.45 * g; spec = 0.12; }
		else if (kind == 18) { vec2 q = vec2 (w.x + w.y, w.x - w.y); float k = mod (floor (q.x) + floor (q.y), 2.0); c = mix (vec3 (0.185, 0.065, 0.330), vec3 (0.290, 0.110, 0.470), k) * fz; vec2 a = abs (fract (q) - 0.5); c = mix (c, vec3 (0.95, 0.68, 0.20), smoothstep (0.462, 0.474, max (a.x, a.y)) * 0.9); }
		else if (kind == 19) { float v = abs (texture (u_noise, w * 0.13 + n2 * 0.05).r - 0.5); c = mix (vec3 (0.86, 0.84, 0.82), vec3 (0.55, 0.54, 0.57), 1.0 - smoothstep (0.0, 0.06, v)); c *= 1.0 - 0.18 * seam (w, 0.003); spec = 0.45; }
		else if (kind == 20) { c = mix (vec3 (0.42, 0.030, 0.055), vec3 (0.50, 0.045, 0.070), n2) * fz; vec2 q = vec2 (w.x + w.y, w.x - w.y) * 0.5, v = abs (fract (q) - 0.5); float e = 0.6 / u_px, l = abs (max (v.x, v.y) - 0.44); c = mix (c, vec3 (0.86, 0.60, 0.22), (1.0 - smoothstep (0.012 - e, 0.012 + e, l)) * 0.75); float d = suit ((fract (q) - 0.5) * 1.1, 2); c = mix (c, vec3 (0.86, 0.60, 0.22), (1.0 - smoothstep (0.0, 0.02, abs (d + 0.05))) * 0.6); }
		else if (kind == 21) { c = vec3 (0.74, 0.71, 0.66) * (0.97 + 0.05 * n3); for (int k = 0; k < 2; k++) { float sc = k == 0 ? 6.0 : 11.0; vec2 q = w * sc + float (k) * 3.3, i = floor (q); float h = hash_ (i); vec2 o = vec2 (hash_ (i + 5.0), hash_ (i + 8.0)) * 0.6 - 0.3; vec2 v = fract (q) - 0.5 - o; if (max (abs (v.x + v.y * h), abs (v.y)) < 0.13 + 0.08 * h) c = h < 0.3 ? vec3 (0.78, 0.33, 0.27) : h < 0.6 ? vec3 (0.20, 0.42, 0.44) : h < 0.8 ? vec3 (0.86, 0.62, 0.25) : vec3 (0.35, 0.33, 0.37); } spec = 0.25; }
		else if (kind == 22) { vec2 i = floor (w * 4.0); float h = hash_ (i), r = length (fract (w * 0.25) - 0.5); c = mix (vec3 (0.10, 0.085, 0.16), vec3 (0.16, 0.13, 0.24), h); float b = smoothstep (0.03, 0.02, abs (r - 0.36)) + smoothstep (0.03, 0.02, abs (r - 0.20)) + step (0.93, h); c = mix (c, mix (vec3 (0.85, 0.58, 0.18), vec3 (1.0, 0.80, 0.36), hash_ (i + 7.0)), min (1.0, b)); c *= 1.0 - 0.35 * seam (w * 4.0, 0.03); spec = 0.5; }
		else if (kind == 23) { c = mix (vec3 (0.50, 0.48, 0.49), vec3 (0.57, 0.55, 0.54), hash_ (floor (w * 2.0))) * (0.92 + 0.13 * n3); c *= 1.0 - 0.17 * seam (w * 2.0, 0.012); }
		else if (kind == 24) {	// la rue : deux cases, mask 1 le bord nord, 2 le bord sud
			c = vec3 (0.092, 0.098, 0.125) * (0.90 + 0.22 * n3) * (0.93 + 0.14 * n1);
			float e = mask == 1 ? f.y : 1.0 - f.y, m = mask == 1 ? 1.0 - f.y : f.y;
			c = mix (c, vec3 (0.86, 0.86, 0.80), (1.0 - smoothstep (0.02, 0.03, m)) * step (0.5, fract (w.x * 0.5)) * 0.85);
			c *= mix (0.6, 1.0, smoothstep (0.0, 0.07, e));
			if (vr == 1) { float sx = abs (fract (w.x * 3.0) - 0.5); c = mix (c, vec3 (0.88), step (sx, 0.24) * 0.85); }
		}
		else if (kind == 25) { c = vec3 (0.24, 0.245, 0.27) * (0.88 + 0.24 * n3); if (vr == 1) { float b = min (f.x, 1.0 - f.x); c = mix (c, vec3 (0.85), 1.0 - smoothstep (0.03, 0.045, b)); } }
		if (kind < 23 && mask != 0) {	// l'imprimerie : une bande jaune le long des murs, des hachures devant le quai
			float e = 0.6 / u_px, d = 9.0;
			if ((mask & 1) != 0) d = min (d, 1.0 - f.y); if ((mask & 2) != 0) d = min (d, 1.0 - f.x); if ((mask & 4) != 0) d = min (d, f.y); if ((mask & 8) != 0) d = min (d, f.x);
			if (vr != 2) c = mix (c, vec3 (0.92, 0.66, 0.10), (1.0 - smoothstep (0.028 - e, 0.028 + e, abs (d - 0.20))) * 0.85);
			else c = mix (c, vec3 (0.92, 0.66, 0.10), smoothstep (0.24, 0.25, abs (fract ((w.x + w.y) * 1.5) - 0.5)) * step (0.10, d) * step (d, 0.62) * 0.85);
		}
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
	if (defM.empty ()) for (int i = 0; i < NDEFS; i++) {
		defM.push_back (M (DEFS[i].id));
		Stock s; for (int k = 0; k < 3; k++) s.m[k] = M ((std::string (DEFS[i].id) + "_" + std::to_string (k)).c_str ());
		stockM.push_back (s);
	}
	bits.clear (), cars.clear (), seenRev = -1, dirty = true, hover = hidden = -1, busX = -99;
	static const float LZ[2] = { OZ + GH + 3.55f, OZ + GH + 4.45f };
	for (int i = 0; i < 7; i++) cars.push_back ({ M (("car" + std::to_string (r.i (4))).c_str ()), r.i (4), r.f (-10, 90), LZ[i & 1], r.f (2.6f, 4.0f) * (i & 1 ? -1 : 1) });
}

void World::paint (House &h)
{
	seenRev = h.rev, seenName = h.name, dirty = false;
	scene.clear (), walls.clear (), sign.clear ();
	cells.assign ((size_t) (MAPW * MAPH * 4), 0), fine.assign ((size_t) (FW * FH * 4), 0), lights.assign ((size_t) (FW * FH * 4), 0);
	for (size_t i = 0; i < fine.size (); i += 4) fine[i] = 255;
	auto cell = [&] (int x, int z) -> uint8_t * { return &cells[(size_t) (z * MAPW + x) * 4]; };
	const int ZS = OZ + GH;		// le trottoir commence ici
	auto tree = [&] (float x, float z, uint32_t k) { put (k % 3 ? "tree_a" : "tree_b", { x, 0, z }, hashf ((int) x, (int) z, 4) * 6.28f, .85f + .4f * hashf ((int) x, (int) z, 5), hashf ((int) x, (int) z, 6)); };
	for (int z = 0; z < MAPH; z++) for (int x = 0; x < MAPW; x++) {
		uint8_t *p = cell (x, z);
		int gx = x - OX, gz = z - OZ;
		if ((z >= ZS && z < ZS + 3) || z == ZS + 5 || z == ZS + 6) p[0] = gx >= GW + 3 && gx < GW + 6 && z < ZS + 3 ? 25 : 23;	// (la sortie de la cour coupe le trottoir)
		else if (z == ZS + 3 || z == ZS + 4) p[0] = 24, p[1] = z == ZS + 3 ? 1 : 2, p[2] = gx == DOOR || gx == DOOR + 1;
		else if (gx >= -7 && gx < 0 && gz >= 0 && gz < GH) p[0] = 25, p[2] = gz % 6 < 4 && gx < -1;	// le parking
		else if (gx >= GW && gx < GW + 7 && gz >= 5 && gz < GH) p[0] = 25;				// la cour du camion
		else if (gx >= -1 && gx <= GW && gz >= -1 && gz < GH) {
			int q = House::roomAt (gx, gz);
			if (q >= 0 && h.open (q)) {
				int zn = ROOMS[q].zone; p[0] = (uint8_t) (9 + look (h, zn, false));
				if (zn == Z_PRESS) for (int k = 0; k < 4; k++) { int e = h.edge (gx, gz, k); if (e) p[1] |= (uint8_t) (1 << k); if (e == 5) p[2] = 2; }
			} else if (q >= 0) {
				p[0] = 4;
				if (saleMode && h.roomReady (q)) {
					const RoomDef &R = ROOMS[q];
					p[3] |= (uint8_t) (2 | (sale == q ? 4 : 0) | (gx == R.x + R.w - 1 ? 16 : 0) | (gz == R.z + R.d - 1 ? 32 : 0) | (gx == R.x ? 64 : 0) | (gz == R.z ? 128 : 0));
				}
			} else p[0] = 23;
		}
	}
	// les chantiers des pièces à vendre
	for (int k = 0; k < NROOMS; k++) if (!h.open (k)) {
		const RoomDef &R = ROOMS[k];
		float cx = OX + R.x + R.w * .5f, cz = OZ + R.z + R.d * .5f;
		if (h.roomReady (k)) put ("forsale", { cx, 0, cz }, PI / 4, 1.5f);
		for (int i = 0; i < 6; i++) { float a = hashf (k, i, 1), b = hashf (k, i, 2); v3 p { OX + R.x + .8f + a * (R.w - 1.6f), 0, OZ + R.z + .8f + b * (R.d - 1.6f) }; if (fabsf (p.x - cx) + fabsf (p.z - cz) < 1.8f) continue; put (i % 3 == 0 ? "pallet" : i % 3 == 1 ? "cone" : "bush", p, a * 6, 1, b); }
	}
	// la rue, la cour, les arbres, les immeubles, et l'usine de Cartamax
	for (int x = 3; x < MAPW; x += 7) {
		if (x != 59) put ("streetlamp", { x + .5f, 0, ZS + 2.72f }, 0), lamp (lights, x + .5f, ZS + 3.2f, 3.4f, .80f * dusk, .62f * dusk, .38f * dusk);
		put ("streetlamp", { x + 4.0f, 0, ZS + 5.28f }, PI), lamp (lights, x + 4.0f, ZS + 4.8f, 3.4f, .80f * dusk, .62f * dusk, .38f * dusk);
	}
	put ("drum", { OX + GW + .7f, 0, OZ + 12.4f }, 0), put ("pallet", { OX + GW + .8f, 0, OZ + 6.5f }, .1f), put ("pallet", { OX + GW + .8f, .14f, OZ + 6.5f }, .3f), put ("pallet", { OX + GW + 1.0f, 0, OZ + 14.0f }, 1.5f), put ("cone", { OX + GW + 2.4f, 0, OZ + 5.6f }, 0), put ("cone", { OX + GW + 6.4f, 0, OZ + 5.6f }, 0);
	put ("streetlamp", { OX + GW + .5f, 0, OZ + 11.5f }, PI / 2, .9f), lamp (lights, OX + GW + 1.6f, OZ + 10.0f, 3.6f, .80f * dusk, .66f * dusk, .42f * dusk);
	for (int x = 1; x < MAPW; x += 4) if (x < OX - 6 || x > OX + GW + 7) tree (x + .5f, ZS + 7.6f, (uint32_t) x); else put ("bush", { x + .5f, 0, ZS + 7.4f }, x * 1.7f, 1.1f, hashf (x, 3));
	for (int z = 6; z < GH; z += 3) put (z % 2 ? "bush" : "pine", { OX + GW + 7.6f, 0, OZ + z + .5f }, z * 1.3f, z % 2 ? 1.1f : .75f, hashf (z, 3));
	uint32_t s = 77;
	auto bld = [&] (float x, float z, float ry, uint32_t k) { char n[8]; snprintf (n, sizeof n, "bld%u", k % 8); put (n, { x, 0, z }, ry, 1.1f, hashf ((int) x, (int) z, 8), (int) (k / 8 % 3)); lamp (lights, x, z + 1.2f, 3, .5f * dusk, .38f * dusk, .24f * dusk); };
	for (int x = 4; x < MAPW; x += 6) bld ((float) x, OZ - 12.0f, 0, hash2 (x, 1, s)), bld (x + 1.0f, ZS + 13.0f, PI, hash2 (x, 2, s));
	for (int z = 14; z < ZS; z += 6) { if (z != 26 && z != 32) bld (OX - 14.0f, (float) z, PI / 2, hash2 (z, 3, s)); bld (OX + GW + 13.0f, (float) z, -PI / 2, hash2 (z, 4, s)); }
	put ("bld_r", { OX - 13.0f, 0, OZ + 9.0f }, PI / 2, 1.5f), put ("vanx", { OX - 9.4f, 0, OZ + 13.4f }, 2.6f), lamp (lights, OX - 10.5f, OZ + 9.0f, 3.4f, .42f * dusk, .46f * dusk, .54f * dusk);
	for (int z = 1; z < MAPH; z++) for (int x = 1; x < MAPW; x++) {
		uint8_t *p = cell (x, z);
		if (p[0] || (x > OX - 8 && x < OX + GW + 8 && z > OZ - 2)) continue;
		float q = hashf (x, z, s);
		bool near_ = (abs (z - (OZ - 12)) < 3) || abs (z - (ZS + 13)) < 3 || abs (x - (OX - 13)) < 5 || abs (x - (OX + GW + 13)) < 3;
		if (q < .08f && !near_) tree (x + .5f, z + .5f, hash2 (x, z, 9)); else if (q > .95f && !near_) put ("bush", { x + .5f, 0, z + .5f }, q * 90, 1, q);
	}
	for (int z = 0; z < 4; z++) if (hashf (z, 5, s) < .8f) { char n[8]; snprintf (n, sizeof n, "car%d", (int) (hash2 (z, 6, s) % 4)); put (n, { OX - 4.5f + (z & 1) * 1.0f, 0, OZ + 2.0f + z * 5.0f }, PI / 2 * (z & 1 ? 1 : -1), 1, 0, (int) (hash2 (z, 7, s) % 4)); }

	// les murs
	auto dark = [&] (float x0, float z0, float x1, float z1, float a) { for (int j = std::max (0, (int) (z0 * FINE)); j < std::min ((float) FH, z1 * FINE); j++) for (int i = std::max (0, (int) (x0 * FINE)); i < std::min ((float) FW, x1 * FINE); i++) { uint8_t &q = fine[(size_t) (j * FW + i) * 4 + 1]; q = std::max (q, (uint8_t) (a * 255)); } };
	int mw[NWALLS], ml[NWALLS]; for (int i = 0; i < NWALLS; i++) { std::string n = "w" + std::to_string (i); mw[i] = M (n.c_str ()), ml[i] = M ((n + "l").c_str ()); }
	int doorM = M ("wdoor"), fr = M ("front"), frh = M ("fronth"), po = M ("post"), poh = M ("posth"), dk = M ("dock"), dkl = M ("dockl");
	for (int z = 0; z < GH; z++) for (int x = 0; x < GW; x++) {
		if (!h.owned (x, z)) continue;
		int q = House::roomAt (x, z), zn = ROOMS[q].zone;
		for (int k = 0; k < 4; k++) {
			int e = h.edge (x, z, k);
			if (!e || e == 4) continue;
			v3 p { OX + x + .5f + (k == 1 ? .5f : k == 3 ? -.5f : 0), 0, OZ + z + .5f + (k == 0 ? .5f : k == 2 ? -.5f : 0) };
			float ry = (float) ((k + 2) & 3) * PI / 2;
			int nx = x + (k == 1) - (k == 3), nz = z + (k == 0) - (k == 2);
			bool inner = h.owned (nx, nz);
			if (e == 5) { if (z == DOCKZ) walls.push_back ({ dk, dkl, inst ({ p.x, 0, p.z - .5f }, ry), 1 }); continue; }
			if (e == 2) { if (k == 2 || k == 3) walls.push_back ({ doorM, doorM, inst (p, ry), -1 }); continue; }
			if (e == 3) { walls.push_back ({ frh, fr, inst (p, 0), 0 }); continue; }
			if (inner && (k == 0 || k == 1)) continue;	// (une cloison : une fois)
			walls.push_back ({ inner ? ml[look (h, zn, true)] : mw[look (h, zn, true)], ml[look (h, zn, true)], inst (p, ry), inner ? -1 : k });
			if (k == 0) dark (p.x - .5f, p.z - .35f, p.x + .5f, p.z, .5f); else if (k == 2) dark (p.x - .5f, p.z, p.x + .5f, p.z + .35f, .5f); else if (k == 1) dark (p.x - .35f, p.z - .5f, p.x, p.z + .5f, .5f); else dark (p.x, p.z - .5f, p.x + .35f, p.z + .5f, .5f);
		}
	}
	for (int x = 0; x <= GW; x++) { bool a = x > 0 && h.owned (x - 1, GH - 1), b = x < GW && h.owned (x, GH - 1); if (a != b || (a && b && x % 5 == 0 && x != DOOR + 1)) walls.push_back ({ poh, po, inst ({ (float) OX + x, 0, (float) ZS }), 0 }); }
	v3 door { OX + DOOR + 1.0f, 0, (float) ZS };
	put ("gate", door, 0), put ("mat", { door.x, 0.005f, door.z + .62f }, 0), lamp (lights, door.x, door.z + .5f, 2.6f, .62f * (.4f + .6f * dusk), .40f * (.4f + .6f * dusk), .30f * (.4f + .6f * dusk));
	// le nom, en lettres posées sur la façade
	{
		std::string up; for (size_t i = 0; i < h.name.size (); i++) { unsigned char c = (unsigned char) h.name[i]; if (c == 0xC3 && i + 1 < h.name.size ()) { unsigned char d = (unsigned char) h.name[++i] & 0x1F; static const char *T = "AAAAAAACEEEEIIIIDNOOOOO OUUUUY  "; up += T[d]; } else if (c < 0x80) up += (char) toupper (c); }
		float wd = 0; auto adv = [] (char c) { return c == ' ' ? .22f : c == 'I' || c == '1' || c == '!' ? .22f : c == 'M' || c == 'W' ? .42f : .335f; };
		for (char c : up) wd += adv (c);
		const float cx = OX + 18.0f;
		float sc = std::min (1.45f, 3.6f / std::max (.5f, wd)), x = cx - wd * sc / 2;
		for (int i = 0; i < 4; i++) sign.push_back ({ M ("signboard"), inst ({ cx - 1.5f + i, .60f, ZS + .02f }), 1 });
		for (char c : up) { char n[8]; snprintf (n, sizeof n, "L_%c", c); int m = c == ' ' ? -1 : M (n); if (m >= 0) sign.push_back ({ m, inst ({ x + adv (c) * sc / 2, .60f + .31f - .18f * sc, ZS + .10f }, 0, sc), 1 }); x += adv (c) * sc; }
		lamp (lights, cx, ZS + .7f, 2.2f, .42f * (.3f + .7f * dusk), .28f * (.3f + .7f * dusk), .50f * (.3f + .7f * dusk));
	}
	// la lumière : chaque lieu a la sienne, puis les lampes, les vitrines et les tables
	static const uint8_t AMB[NZONES][3] = { { 124, 114, 100 }, { 66, 54, 100 }, { 132, 120, 100 }, { 110, 116, 122 } };
	for (int z = 0; z < GH * FINE; z++) for (int x = 0; x < GW * FINE; x++) if (h.owned (x / FINE, z / FINE)) {
		uint8_t *p = &lights[(size_t) ((z + OZ * FINE) * FW + x + OX * FINE) * 4]; const uint8_t *c = AMB[House::zoneAt (x / FINE, z / FINE)];
		p[0] = c[0], p[1] = c[1], p[2] = c[2], p[3] = 255;
	}
	auto L = [&] (v2 p, float rad, float r_, float g, float b) { lamp (lights, OX + p.x, OZ + p.y, rad, r_, g, b); };
	for (const Item &q : h.items) if (q.def >= 0) {
		const Def &d = q.D ();
		v2 m = q.mid (); float ry = q.r * PI / 2; v2 f { sinf (ry), cosf (ry) };
		if (!(d.flags & (FL_RUG | FL_WALL))) { float in = d.cat == K_DECOR ? .22f : .10f; dark (OX + q.x + in, OZ + q.z + in, OX + q.x + q.w () - in, OZ + q.z + q.d () - in, d.seat == S_PAIR || d.seat == S_FOUR || d.cat == K_DECOR ? .45f : .75f); }
		float a, b, c;
		if (d.seat == S_FILM) L (m, 2.8f, 1.0f, .86f, .62f), L (m + f * 1.4f, 2.2f, .55f, .30f, .70f);
		else if (q.table ()) L (m, d.d > 1 ? 2.1f : 1.7f, .86f, .64f, .36f);
		else if (d.fam == P_SINGLE) L (m + f * .3f, 1.8f, .82f, .72f, .52f);
		else if (q.shelf ()) { rgb (FAMS[d.fam].col, a, b, c); L (m + f * .7f, 1.5f + .15f * d.w, .40f + a * .30f, .36f + b * .30f, .30f + c * .30f); }
		else if (!strncmp (d.id, "n_", 2)) { static const uint32_t K[3] = { 0xffd23c, 0x40d0ff, 0xff4f8a }; rgb (K[(size_t) q.def % 3], a, b, c); L (m, 2.6f, a * .72f, b * .72f, c * .72f); }
		else if (!strcmp (d.id, "lamp")) L (m, 2.6f, .92f, .66f, .34f);
		else if (d.flags & (FL_FOOD | FL_DRINK) || q.till ()) L (m + f * .5f, 1.8f, .60f, .50f, .36f);
		else if (!strcmp (d.id, "desk_a") || !strcmp (d.id, "lightbox")) L (m, 1.7f, .84f, .74f, .54f);
		else if (!strcmp (d.id, "desk_c")) L (m, 1.4f, .60f, .66f, .74f);
		else if (!strcmp (d.id, "aquarium") || !strcmp (d.id, "wscreen")) L (m + f * .4f, 2.2f, .20f, .60f, .80f);
		else if (!strcmp (d.id, "fountain") || !strcmp (d.id, "goldcard") || !strcmp (d.id, "trophies") || !strcmp (d.id, "bigpack")) L (m, 2.2f, .85f, .68f, .30f);
		else if (q.mach ()) L (m + f * .6f, 1.6f, .60f, .62f, .60f);
		else if (!strcmp (d.id, "bleacher")) L (m + f * .6f, 1.6f, .30f, .32f, .74f);
	}
	for (int k = 0; k < 2; k++) {	// l'ombre de contact, floutée
		std::vector<uint8_t> t ((size_t) (FW * FH)); for (size_t i = 0; i < t.size (); i++) t[i] = fine[i * 4 + 1];
		for (int z = 1; z < FH - 1; z++) for (int x = 1; x < FW - 1; x++) { size_t i = (size_t) (z * FW + x), w = (size_t) FW; fine[i * 4 + 1] = (uint8_t) ((t[i] * 4 + (t[i - 1] + t[i + 1] + t[i - w] + t[i + w]) * 2 + t[i - w - 1] + t[i - w + 1] + t[i + w - 1] + t[i + w + 1]) / 16); }
	}
	G.setCells (cells.data ()), G.setFine (fine.data ()), G.setLights (lights.data ());
}

Light World::light (const House &h, float time, float yaw) const
{
	Light l;
	float hr = h.night ? 22.5f : h.hour (), day = 1 - smooth (18.0f, 21.2f, hr), gold = smooth (16.0f, 18.6f, hr) * (1 - smooth (19.2f, 21.2f, hr));
	float rain = h.evNow == EV_RAIN ? 1 : 0;
	l.sunDir = norm ({ cosf (.95f) * sinf (yaw - 1.0f), sinf (.95f), cosf (.95f) * cosf (yaw - 1.0f) });
	l.sunCol = lerp (v3 { .14f, .17f, .34f }, lerp (v3 { 1.08f, 1.00f, .88f }, v3 { 1.18f, .66f, .40f }, gold), day) * (1 - .45f * rain);
	l.sky = lerp (v3 { .115f, .125f, .27f }, lerp (v3 { .46f, .52f, .64f }, v3 { .48f, .38f, .50f }, gold), day);
	l.ground = lerp (v3 { .06f, .06f, .12f }, v3 { .27f, .26f, .25f }, day);
	l.night = 1 - day, l.time = time;
	l.glow = .80f + .25f * l.night;
	l.indoor = .46f + .10f * l.night;
	return l;
}

// --- ce qui bouge -----------------------------------------------------------------------------------------------------

void World::burst (v3 p, int n, uint32_t col, float speed, int kind, float size)
{
	static const uint32_t K[6] = { 0xffc62e, 0xe5484d, 0x3fb54a, 0x2f86f0, 0xb06cff, 0xff8fc0 };
	for (int i = 0; i < n && bits.size () < 900; i++) { float a = r.f (0, 6.28f), e = r.f (.2f, 1.3f), v = speed * r.f (.4f, 1); uint32_t c = col ? col : K[r.i (6)]; bits.push_back ({ p, { cosf (a) * cosf (e) * v, sinf (e) * v, sinf (a) * cosf (e) * v }, r.f (.5f, 1.1f), 1.1f, size * r.f (.7f, 1.3f), 0, 5.5f, c, kind }); }
}
void World::dust (v3 p, float w, float d) { for (int i = 0; i < 12 && bits.size () < 900; i++) { float a = i * .5236f; v3 o { cosf (a) * w * .5f, .06f, sinf (a) * d * .5f }; bits.push_back ({ p + o, o * 1.4f, .5f, .5f, .13f, .22f, 0, 0xd8d0e8, 0 }); } }

static v2 local (const Item &q, float x, float z) { float ry = q.r * PI / 2; return q.mid () + v2 { cosf (ry) * x + sinf (ry) * z, -sinf (ry) * x + cosf (ry) * z }; }
static int filmed (const House &h) { for (size_t i = 0; i < h.items.size (); i++) if (h.items[i].def >= 0 && h.items[i].D ().seat == S_FILM) return (int) i; return -1; }

void World::update (House &h, float dt, float time, const View &)
{
	float dk = roundf (light (h, 0, 0).night * 5) / 5;	// les lampadaires s'allument le soir, par paliers
	if (dk != dusk) dusk = dk, dirty = true;
	if (dirty || seenRev != h.rev || seenName != h.name) paint (h);
	bool show = h.evNow && (EVENTS[h.evNow].match || h.evNow == EV_PREVIEW);
	if ((lightT -= dt) <= 0 && (show || seenShow)) {	// les projecteurs, un soir de tournoi ou d'avant-première
		lightT = .10f;
		if (show) {
			moving = lights;
			static const uint32_t K[4] = { 0xff5fa0, 0x50b0ff, 0xffd030, 0xb070ff };
			v2 c = h.evNow == EV_PREVIEW ? v2 { DOOR + 1, 17 } : v2 { 5, h.open (R_PLAY2) ? 14.f : 18.f }; if (int k = filmed (h); k >= 0 && EVENTS[h.evNow].match) c = h.items[(size_t) k].mid ();
			for (int i = 0; i < 6; i++) { float a, b, q, t = time * (.6f + .1f * i) + i * 1.05f; rgb (K[i & 3], a, b, q); lamp (moving, OX + c.x + cosf (t) * (2 + .4f * i), OZ + c.y + sinf (t * 1.3f) * (2 + .3f * i), 1.5f, a * .9f, b * .9f, q * .9f); }
			G.setLights (moving.data ());
		} else G.setLights (lights.data ());
		seenShow = show;
	}
	for (Car &c : cars) { c.x += c.sp * dt; if (c.x > MAPW + 12) c.x = -12; if (c.x < -12) c.x = MAPW + 12; }
	bool bus = h.evNow == EV_BUS || h.evNow == EV_SCHOOL;
	if (bus && busX < -90) busX = -16;
	if (busX > -90) { float stop = OX + 9; float v = busX < stop - .2f ? std::min (5.0f, (stop - busX) * 1.2f + .4f) : bus && h.evT > EVENTS[h.evNow].dur - 14 ? 0 : 4; busX += v * dt; if (busX > MAPW + 10) busX = -99; }
	// la fumée des pannes, celle de la vieille presse, les étincelles
	if ((spark -= dt) <= 0) {
		spark = .16f;
		for (const Item &q : h.items) {
			if (q.def < 0 || !q.mach ()) continue;
			if (q.state == 1 && r.i (2)) { v3 p = at (q.mid (), top (q) * .8f); bits.push_back ({ p + v3 { r.f (-.2f, .2f), 0, r.f (-.2f, .2f) }, { r.f (-.1f, .1f), .5f, 0 }, 1.1f, 1.1f, .10f, .20f, 0, 0x585468, 0 }); if (r.i (4) == 0) burst (p, 5, 0xffd860, 1.6f, 1, .05f); }
			else if (q.busy > 0 && !strcmp (q.D ().id, "press_a") && r.i (4) == 0) bits.push_back ({ at (local (q, -.55f, -.15f), 1.15f), { .05f, .45f, 0 }, 1.6f, 1.6f, .06f, .16f, 0, 0xd8d4e0, 0 });
		}
		if (h.evNow && EVENTS[h.evNow].match && h.evPhase == 2) if (int k = filmed (h); k >= 0 && r.i (3) == 0) burst (at (h.items[(size_t) k].mid (), 1.7f), 1, 0, 1.2f, 2, .05f);
	}
	for (Bit &b : bits) b.life -= dt, b.v.y -= b.grav * dt, b.p = b.p + b.v * dt, b.p.y = std::max (.03f, b.p.y);
	bits.erase (std::remove_if (bits.begin (), bits.end (), [] (const Bit &b) { return b.life <= 0; }), bits.end ());
}

int World::modelOf (int def) const { return def >= 0 && (size_t) def < defM.size () ? defM[(size_t) def] : -1; }
int World::variantOf (const House &h, const Item &q) const	// les couleurs : celles de l'extension présentée, ou de la dernière sortie
{
	auto th = [&] (int e, int no) { return e >= 0 && (size_t) e < h.exts.size () ? 1 + h.exts[(size_t) e].theme : no; };
	const Def &d = q.D ();
	if (d.fam == P_BOOST) return th (q.ext, 1);
	if (d.fam == P_START || q.till () || !strcmp (d.id, "banner") || !strcmp (d.id, "bigpack") || !strcmp (d.id, "table_c") || !strcmp (d.id, "table_d") || !strcmp (d.id, "film")) return th (h.latest (), 1);
	if (q.table ()) return 1 + (q.x * 3 + q.z) % 10;
	return 0;
}
float World::top (const Item &q) const { int m = modelOf (q.def); return m < 0 ? .5f : G.models[(size_t) m].hi.y + (q.D ().flags & FL_WALL ? .55f : 0); }

Inst World::place (const House &, int def, v2 mid, int rot, int variant) const
{
	const Def &d = DEFS[def];
	float ry = rot * PI / 2, off = 0, y = 0;
	if (d.flags & FL_WALL) off = -.38f, y = .52f;
	if (!strcmp (d.id, "bookshelf")) off = -.60f, y = .55f;
	if (d.cat == K_SHOP && d.fam >= P_BOOST && d.fam <= P_ACC) off = -.14f;	// (dos au mur)
	if (!strcmp (d.id, "library")) off = -.22f;
	return inst ({ OX + mid.x + sinf (ry) * off, y, OZ + mid.y + cosf (ry) * off }, ry, 1, hashf ((int) (mid.x * 2), (int) (mid.y * 2), 9), variant);
}

bool World::isHigh (int dir, float yaw) const
{
	if (dir < 0) return true;
	static const float NX[4] = { 0, 1, 0, -1 }, NZ[4] = { 1, 0, -1, 0 };
	return NX[dir] * sinf (yaw) + NZ[dir] * cosf (yaw) < -.05f;
}

void World::piles (const House &h, const Item &q)	// ce qui attend sur une machine : à gauche ce qui entre, à droite ce qui sort
{
	static int M_[4]; if (!M_[1]) M_[1] = M ("sheets"), M_[2] = M ("cards_p"), M_[3] = M ("packs_p");
	const Def &d = q.D (); int k = d.fam - M_PRESS, th = 0; float ry = q.r * PI / 2;
	for (const Job &j : h.jobs) if (j.done < j.qty) { th = j.ext >= 0 && (size_t) j.ext < h.exts.size () ? 1 + h.exts[(size_t) j.ext].theme : 7; break; }
	float w = d.w * .5f - .20f, y = d.fam == M_PRESS ? .46f : d.w > 1 ? .42f : .44f, z = d.fam == M_PRESS ? .04f : .20f; const float H = .13f;
	auto pile = [&] (int m, int n, float x) { int c = std::min (5, (n * 3 + d.cap - 1) / std::max (1, d.cap)); for (int i = 0; i < c; i++) G.add (m, inst (at (local (q, x, z), y + H * i), ry + (hashf (i, q.x, q.z) - .5f) * .16f, d.w > 1 ? .85f : .62f, 0, th)); };
	if (k > 0 && q.in > 0) pile (M_[k], q.in, -w);
	if (q.out > 0) pile (M_[k + 1], q.out, w);
}
void World::pallets (const House &h)	// les cartons en stock, dans l'ordre des palettes
{
	std::vector<uint8_t> v; int max = std::max (1, h.palletMax ()), slots = 0;
	for (const Item &q : h.items) if (q.def >= 0 && q.D ().cat == K_PRESS && q.D ().cap && !q.mach ()) slots += 12;
	if (!slots) return;
	for (const Ext &e : h.exts) for (int i = 0, c = e.stock ? std::max (1, (int) ((int64_t) e.stock * slots / max)) : 0; i < c && (int) v.size () < slots; i++) v.push_back ((uint8_t) (1 + e.theme));
	size_t at_ = 0; int m = M ("carton");
	for (const Item &q : h.items) if (q.def >= 0 && q.D ().cat == K_PRESS && q.D ().cap && !q.mach ()) {
		bool big = q.D ().w > 1; float ry = q.r * PI / 2;
		for (int i = 0; i < 12 && at_ < v.size (); i++, at_++) {
			float x = big ? ((i & 3) - 1.5f) * .42f : ((i & 1) - .5f) * .39f, z = big ? 0 : ((i >> 1 & 1) - .5f) * .37f, y = big ? .155f + .494f * (i >> 2) : .105f + .272f * (i >> 2);
			G.add (m, inst (at (local (q, x, z), y), ry + (hashf (i, q.x, 7) - .5f) * .14f, .77f, 0, v[at_]));
		}
	}
}

void World::drawItem (House &h, const Item &q, float time, bool ghost, bool ok)
{
	const Def &d = q.D ();
	int m = modelOf (q.def), var = variantOf (h, q);
	Inst i = place (h, q.def, q.mid (), q.r, var);
	if (!strcmp (d.id, "goldcard")) i.a[1] += .02f;
	if (ghost) { i.a[1] += .03f; if (!ok) i.tint[0] = 255, i.tint[1] = 60, i.tint[2] = 50, i.tint[3] = 120; G.ghost (m, i); return; }
	i.tint[1] = (q.mach () && q.state == 0 && q.busy > 0) || !strcmp (d.id, "goldcard") ? 255 : 0;
	if (q.hit > 0) { float k = sinf (q.hit * 9) * q.hit * .10f; i.b[1] = 1 + k, i.b[0] = 1 - k * .5f; }
	if (q.state == 1) i.tint[0] = 10, i.tint[1] = 10, i.tint[2] = 26, i.tint[3] = 150, i.a[3] += sinf (time * 26) * .012f;
	else if ((int) (&q - h.items.data ()) == hover) i.tint[0] = i.tint[1] = i.tint[2] = 255, i.tint[3] = 34;
	G.add (m, i);
	if (q.shelf () && q.n > 0) { const Stock &s = stockM[(size_t) q.def]; int c = std::max (1, q.cap ()), k = std::min (3, (q.n * 3 + c - 1) / c); i.tint[1] = 0; for (int j = 0; j < k; j++) G.add (s.m[j], i); }
	if (q.mach ()) piles (h, q);
	if (!strcmp (d.id, "desk_c") && h.proj.phase == PH_READY) {	// la maquette attend sur le premier bureau
		bool first = true; for (const Item &o : h.items) { if (&o == &q) break; first &= o.def != q.def; }
		if (first) { G.add (M ("pack"), inst (at (local (q, .1f, .05f), .95f + .05f * sinf (time * 2.4f)), time * 1.5f, 1.35f, 0, 1 + h.proj.e.theme)); }
	}
	if (q.up) {	// les améliorations se voient : une petite étoile qui tourne, une par niveau
		int n = (q.up & 1) + (q.up >> 1 & 1) + (q.up >> 2 & 1);
		for (int s = 0; s < n; s++) G.add (M ("i_star"), inst (at (q.mid () + v2 { (s - (n - 1) * .5f) * .22f, 0 }, top (q) + .04f), time * 1.4f + s, .20f));
	}
}

// le camion : il attend au quai, se fait charger, file par la cour, et revient ; n sa place, h son cap
static void vanAt (float t, v2 &p, float &ry)	// t < 0 : au quai
{
	struct K { float t; v2 p; float ry; };
	static const K R[] = { { 0, { 31.55f, 10 }, PI / 2 }, { 4.0f, { 31.55f, 10 }, PI / 2 }, { 5.0f, { 33.4f, 10.4f }, PI / 3 }, { 5.8f, { 34.4f, 12.4f }, .1f }, { 7.4f, { 34.5f, 22.4f }, 0 }, { 8.1f, { 35.6f, 25.2f }, 1.0f }, { 8.7f, { 38, 25.55f }, PI / 2 }, { 10.4f, { 62, 25.55f }, PI / 2 },
		{ 10.41f, { 62, 26.45f }, 3 * PI / 2 }, { 11.6f, { 38, 26.45f }, 3 * PI / 2 }, { 12.1f, { 34.8f, 24.6f }, 3.4f }, { 13.0f, { 34.5f, 9.0f }, PI }, { 13.3f, { 33.6f, 9.4f }, 2.3f }, { 14.0f, { 31.55f, 10 }, PI / 2 } };
	if (t < 0) { p = R[0].p, ry = R[0].ry; return; }
	for (size_t i = 1; i < sizeof R / sizeof *R; i++) if (t < R[i].t) { float k = (t - R[i - 1].t) / (R[i].t - R[i - 1].t); p = R[i - 1].p + (R[i].p - R[i - 1].p) * k, ry = lerp (R[i - 1].ry, R[i].ry, k); return; }
	p = R[0].p, ry = R[0].ry;
}

void World::draw (House &h, float time, float, float yaw)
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
	pallets (h);
	static const char *TR[3] = { "trash0", "trash1", "trash2" };
	for (const Trash &t : h.trash) if (G.visible (at (t.p), .3f)) G.add (M (TR[t.kind % 3]), inst (at (t.p, .01f), t.a, 1.25f));
	auto hand = [&] (int m, v2 p, float ry, float f, float y, float s, int var = 0, float turn = 0) { G.add (m, inst (at (p + v2 { sinf (ry) * f, cosf (ry) * f }, y), ry + turn, s, 0, var)); };
	static int fan = -2, cos_[4]; if (fan == -2) { fan = M ("fan"); for (int i = 0; i < 4; i++) cos_[i] = M (("cos" + std::to_string (i)).c_str ()); }
	bool party = h.evNow == EV_THEME;
	for (const Guest &g : h.guests) {
		if (g.st == GS_GONE || !G.visible (at (g.p), .5f)) continue;
		int m = party && g.person < 0 && g.reg < 0 && !g.shady && g.id % 3 == 0 ? cos_[g.id / 3 & 3] : M (g.model);
		float y = g.y, ry = g.ry, t = time + g.phase * 6.28f; int po = g.pose;
		if (po == PO_CHEER) y += fabsf (sinf (t * 6)) * .14f; else if (po == PO_WALK) y += fabsf (sinf (t * 9)) * .025f; else if (po == PO_RUN) y += fabsf (sinf (t * 15)) * .05f;
		const char *hd = g.hand; bool sit = po == PO_CARDS || po == PO_SIT || po == PO_EATSIT;
		Inst i = inst (at (g.p, y), ry, g.type == G_NEW && g.id % 2 ? .86f : 1, g.phase, g.variant);
		if (hd && po == PO_WALK) po = 20;	// il marche les bras pris
		pose (i, po); G.add (m, i);
		if (po == PO_CARDS) hand (fan, g.p, ry, .29f, y + .47f, 1.35f, 1 + (g.id + (g.seat & 1)) % 10, PI);
		else if (hd && po != PO_RUN) {
			bool food = hd[0] == 'f'; float s = food ? .62f : !strcmp (hd, "pack") ? .62f : !strcmp (hd, "bag") ? .95f : !strcmp (hd, "startbox") ? .62f : !strcmp (hd, "card") ? .75f : .7f;
			if (sit) hand (M (hd), g.p, g.ry, .40f, .475f, food ? .80f : s, g.handV); else hand (M (hd), g.p, ry, .27f, y + (food ? .42f : .36f), s, g.handV);
		} else if (hd) hand (M (hd), g.p, ry, .24f, y + .40f, .8f, g.handV);
		if (g.shady == SH_WEIGH && po == PO_SHAKE) hand (M ("packi"), g.p, ry, .30f, y + .46f, .34f, 1 + g.id % 10);
	}
	for (const Worker &w : h.staff) {
		if (h.night || !G.visible (at (w.p), .5f)) continue;
		int po = w.pose; bool desk = w.task == 2 && (w.trade == T_CONCEPT || w.trade == T_ARTIST); float y = po == PO_WALK ? fabsf (sinf (time * 9)) * .025f : 0;
		const char *load = nullptr; int var = 0;
		if (w.load > 0 && (po == PO_WALK || po == PO_CARRY)) {
			load = "carton", var = w.ext >= 0 && (size_t) w.ext < h.exts.size () ? 1 + h.exts[(size_t) w.ext].theme : 1;
			if (w.job == 5 && w.item >= 0 && (size_t) w.item < h.items.size () && h.items[(size_t) w.item].mach ()) { int f = h.items[(size_t) w.item].D ().fam; load = f == M_PRESS ? "sheets" : f == M_CUT ? "cards_p" : "packs_p"; }
			po = po == PO_WALK ? 20 : PO_CARRY;
		}
		if (desk) po = po == PO_SIT ? PO_SIT : PO_DRAW, y = .13f;
		Inst i = inst (at (w.p, y), w.ry, 1, hashf (w.first, w.trade, 2), w.variant);
		pose (i, po); G.add (M (w.model), i);
		if (load) hand (M (load), w.p, w.ry, .34f, y + .34f, .72f, var);
	}
	if (h.stat[ST_ORDERS] > 0 || h.level >= 4) { v2 p; float ry; vanAt (h.truck, p, ry); G.add (M ("van"), inst (at (p), ry, 1, 0, 0)); if (h.truck >= 0 && h.truck < 3.6f) for (int i = 0; i < 2; i++) { float k = fmodf (h.truck * .55f + i * .5f, 1.0f); G.add (M ("carton"), inst (at ({ 29.3f + 1.3f * k, 10 + (i - .5f) * .3f }, .35f + sinf (k * PI) * .5f), PI / 2, .75f, 0, 1 + (h.latest () >= 0 ? h.exts[(size_t) h.latest ()].theme : 0))); } }
	for (Car &c : cars) if (G.visible ({ c.x, 0, c.z }, 1)) G.add (c.m, inst ({ c.x, 0, c.z }, c.sp > 0 ? PI / 2 : -PI / 2, 1, 0, c.v));
	if (busX > -90) G.add (M ("bus"), inst ({ busX, 0, OZ + GH + 3.5f }, PI / 2, 1));
	if (h.evNow && EVENTS[h.evNow].launched) for (int s = -1; s <= 1; s += 2) G.add (M (EVENTS[h.evNow].match ? "banner" : "balloons"), inst ({ OX + DOOR + 1 + s * 1.55f, 0, OZ + GH + .5f }, 0, 1.2f, s * .2f, h.evExt >= 0 && (size_t) h.evExt < h.exts.size () ? 1 + h.exts[(size_t) h.evExt].theme : 1));
	if (h.evNow == EV_RAIN && G.view.half < 20) for (int i = 0; i < 160 * density; i++) {	// (dehors seulement)
		float x = OX - 6 + hashf (i, 1) * (GW + 14), z = OZ + GH + hashf (i, 2) * 9, t = fmodf (time * 1.7f + hashf (i, 3), 1.0f);
		G.particle ({ { x, 6 * (1 - t), z }, .035f, .5f, 0xbcd4ff, 0 });
	}
	for (const Bit &b : bits) { float k = b.life / b.max; uint32_t c = b.col; G.particle ({ b.p, b.size + b.grow * (1 - k), (b.kind == 0 ? .5f : 1.0f) * std::min (1.0f, k * 2), (c & 0xff) << 16 | (c & 0xff00) | (c >> 16 & 0xff), b.kind }); }
}

}
