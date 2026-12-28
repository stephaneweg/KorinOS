// world.cpp -- Donjon SARL : le monde à l'écran (world.h). Le parcours, les coulisses, la taverne et la boutique ; les murs du
// côté de la caméra sont bas. Les sols et les accessoires animés s'ajoutent aux shaders de Korinville (gfxLimb, gfxFloor).
#include "world.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <map>

namespace kv {

World W;

// --- les shaders ------------------------------------------------------------------------------------------------------

// i_tint.g porte la position de l'accessoire, de 0 à 1 (couvercle, piques, porte...).
static const char *LIMB = R"(
		else if (m >= 30 && m <= 45) {
			float P = i_tint.g, a = 0.0; int ax = 0;
			if (m == 30) a = -P * 1.9;
			else if (m == 31) d.y += (P - 1.0) * 0.70;
			else if (m == 32) { ax = 1; a = P * 1.7; }
			else if (m == 37) { ax = 1; a = -P * 1.7; }
			else if (m == 33) a = mix (-0.65, 0.65, P);
			else if (m == 34) { ax = 1; a = P * 3.14159; }
			else if (m == 35) d.y += P * 1.15;
			else if (m == 36) { d.y -= P * P * 3.0; ax = 2; a = P * 1.4; }
			else if (m == 38) a = P * 5.7;
			else if (m == 39) { float k = 1.0 + 0.16 * sin (t * 11.0 + i_b.z * 40.0) + 0.09 * sin (t * 23.0); d.y *= k; d.xz *= 2.0 - k; }
			else if (m == 40) { d.y += P * 0.55 * sin (t * 1.7 + float (d.x) * 0.0 + i_b.z * 6.0) - (1.0 - P) * 0.62; ax = 1; a = P * sin (t * 1.1) * 0.9; }
			else if (m == 41) d.y -= abs (sin (t * 9.0)) * 0.09 * P;
			else if (m == 42) { d.x += P * 0.62; ax = 2; a = -P * 0.35; }
			else if (m == 43) { ax = 2; a = -sin (t * 16.0) * 0.8; }
			else if (m == 44) { ax = 2; a = sin (t * 16.0) * 0.8; }
			mat2 r = r2 (a);
			if (ax == 0) { d.yz = r * d.yz; n.yz = r * n.yz; }
			else if (ax == 1) { d.xz = r * d.xz; n.xz = r * n.xz; }
			else { d.xy = r * d.xy; n.xy = r * n.xy; }
		}
)";

static const char *FLOORFN = R"(
float seam (vec2 q, float w) { vec2 a = abs (fract (q) - 0.5); return smoothstep (0.5 - w - 0.012, 0.5 - w + 0.006, max (a.x, a.y)); }
vec3 slab_ (vec2 w, vec3 a, vec3 b, float n3, float wear)
{	// de grandes dalles un peu inégales, aux joints doux
	vec2 q = w; q.x += 0.5 * mod (floor (q.y), 2.0);
	vec2 i = floor (q), g = abs (fract (q) - 0.5);
	vec3 c = mix (a, b, hash_ (i)) * (0.95 + 0.10 * n3);
	float e = max (g.x, g.y);
	c *= 1.0 - 0.34 * smoothstep (0.462, 0.485, e);
	c *= 1.0 + 0.07 * (smoothstep (0.42, 0.45, e) - smoothstep (0.45, 0.475, e));
	return c * wear;
}
vec3 board_ (vec2 w, vec3 a, vec3 b, float n3)
{
	float col = floor (w.x * 3.0), y = w.y * 0.5 + hash_ (vec2 (col, 2.0)) * 3.0;
	vec3 c = mix (a, b, hash_ (vec2 (col, floor (y)))) * (0.92 + 0.14 * n3);
	return c * (1.0 - 0.42 * max (smoothstep (0.455, 0.485, abs (fract (w.x * 3.0) - 0.5)), smoothstep (0.490, 0.497, abs (fract (y) - 0.5))));
}
)";
static const char *FLOOR = R"(
	if (kind >= 9 && kind <= 18) {
		if (kind == 9) {	// le donjon : une seule pierre partout, vr dit laquelle
			vec3 a = vr == 1 ? vec3 (0.60, 0.47, 0.31) : vr == 2 ? vec3 (0.27, 0.22, 0.38) : vr == 3 ? vec3 (0.42, 0.55, 0.65) : vr == 4 ? vec3 (0.33, 0.34, 0.37) : vec3 (0.37, 0.30, 0.27);
			c = slab_ (w, a, a * vec3 (1.16, 1.14, 1.12), n3, 0.94 + 0.10 * n1); spec = 0.10;
		}
		else if (kind == 10) c = board_ (w, vec3 (0.30, 0.22, 0.16), vec3 (0.37, 0.28, 0.20), n3);		// les coulisses
		else if (kind == 11) { c = board_ (w, vec3 (0.45, 0.27, 0.13), vec3 (0.56, 0.35, 0.18), n3); spec = 0.10; }	// la taverne, la boutique
		else if (kind == 12) { vec2 q = vec2 (w.x + w.y, w.x - w.y) * 0.5; float k = mod (floor (q.x) + floor (q.y), 2.0); c = mix (vec3 (0.29, 0.10, 0.12), vec3 (0.35, 0.13, 0.14), k) * (0.95 + 0.09 * n3); }	// le bureau
		else if (kind == 13) { vec2 q = w * 2.0; q.x += 0.5 * mod (floor (q.y), 2.0); vec2 g = abs (fract (q) - 0.5); c = mix (vec3 (0.46, 0.43, 0.39), vec3 (0.56, 0.53, 0.48), hash_ (floor (q))) * (0.92 + 0.13 * n3); c *= 1.0 - 0.28 * smoothstep (0.40, 0.48, max (g.x, g.y)); }	// le parvis
		else if (kind == 14) { c = mix (vec3 (0.43, 0.31, 0.20), vec3 (0.52, 0.39, 0.26), n2) * (0.90 + 0.18 * n3); float r = abs (f.x - (mask == 1 ? 0.75 : 0.25)); c *= 1.0 - 0.13 * (1.0 - smoothstep (0.06, 0.16, r)); }	// le chemin
		else if (kind == 15) { c = mix (vec3 (0.31, 0.24, 0.19), vec3 (0.40, 0.31, 0.24), n2) * (0.84 + 0.30 * n3); vec2 q = w * 3.0; if (hash_ (floor (q)) > 0.86) c = mix (c, vec3 (0.50, 0.46, 0.42), 1.0 - smoothstep (0.20, 0.30, length (fract (q) - 0.5))); }	// à creuser
		vr = 0;
	}
)";
void World::hooks () { gfxLimb = LIMB, gfxFloor = FLOOR, gfxFloorFn = FLOORFN; }

// --- les modèles et les clips, gardés par nom -------------------------------------------------------------------------

int World::model (const char *n) { static std::map<const void *, int> k; auto i = k.find (n); if (i != k.end ()) return i->second; return k[n] = G.model (n); }	// (des chaînes constantes)
int World::clip (const char *n) { static std::map<const void *, int> k; auto i = k.find (n); if (i != k.end ()) return i->second; return k[n] = G.clip (n); }
constexpr int FW = MAPW * FINE, FH = MAPH * FINE;

void World::put (const char *m, v3 p, float ry, float s, float ph, int var) { int k = G.model (m); if (k >= 0) { const ModelInfo &q = G.models[(size_t) k]; scene.push_back ({ k, inst (p, ry, s, ph, var), std::max (q.hi.x - q.lo.x, q.hi.y) * s }); } }
void World::lamp (float x, float z, float rad, float R, float Gg, float B)
{
	float c[3] = { R, Gg, B };
	int x0 = std::max (0, (int) ((x - rad) * FINE)), x1 = std::min (FW - 1, (int) ((x + rad) * FINE)), z0 = std::max (0, (int) ((z - rad) * FINE)), z1 = std::min (FH - 1, (int) ((z + rad) * FINE));
	for (int j = z0; j <= z1; j++) for (int i = x0; i <= x1; i++) {
		float dx = (i + .5f) / FINE - x, dz = (j + .5f) / FINE - z, k = 1 - sqrtf (dx * dx + dz * dz) / rad;
		if (k <= 0) continue;
		k = k * k * (3 - 2 * k);
		uint8_t *p = &lights[(size_t) (j * FW + i) * 4];
		for (int q = 0; q < 3; q++) { float a = p[q] / 255.0f, b = c[q] * k; p[q] = (uint8_t) (255 * std::min (1.0f, sqrtf (a * a + b * b))); }
	}
}
void World::dark (float x0, float z0, float x1, float z1, float a) { for (int j = std::max (0, (int) (z0 * FINE)); j < std::min ((float) FH, z1 * FINE); j++) for (int i = std::max (0, (int) (x0 * FINE)); i < std::min ((float) FW, x1 * FINE); i++) { uint8_t &q = fine[(size_t) (j * FW + i) * 4 + 1]; q = std::max (q, (uint8_t) (a * 255)); } }
void World::reset () { bits.clear (), seenRev = -1, dirty = true, hover = hoverPlace = hidden = -1, cartZ = -8; }

// --- les accessoires des salles ---------------------------------------------------------------------------------------

void propsOf (const Room &q, float time, const std::function<void (const Prop &)> &f)
{
	if (q.def < 0) return;
	auto fx = [&] (int i) { return q.fx[i].v; };
	auto p = [&] (const char *m, float u, float v, float ry = 0, float s = 1, float y = 0, int var = -1) { f ({ m, u, v, y, ry, s, var }); };
	auto mv = [&] (const char *m, float u, float v, float P, float ry = 0, float s = 1, float y = 0, int var = -1) { f ({ m, u, v, y, ry, s, var, P }); };
	switch (q.def) {
	case RK_PATROL: p ("rug_b", 3.6f, 3.3f, .1f, 2.0f), p ("barrels", 1.0f, .8f, .3f), p ("crates", 2.0f, .75f, .1f, .9f), p ("hay", .8f, 5.2f, .5f), p ("skull", 4.5f, 5.2f, -.7f), p ("boneb", 4.1f, 5.35f, .6f, 1, .06f), p ("swords", 3.7f, .27f, 0, 1, 1.15f); break;
	case RK_CRYPT: for (int i = 0; i < 3; i++) mv ("coffin", 1.9f + 1.1f * (float) i, 1.3f, fx (i)); p ("grave_b", 1.0f, .7f), p ("candles", .9f, 5.2f, 0, 1.2f), p ("gravestone", 4.6f, 5.3f, .2f), p ("pumpkins", 1.3f, 5.3f, .3f), p ("shrine", 4.95f, 1.0f, 0, .9f); break;
	case RK_BKNIGHT: p ("rug_a", 3.6f, 3.1f, 0, 3.1f), p ("drapes", 3.3f, .32f), p ("candelabra", 1.4f, .8f), p ("candelabra", 5.0f, .8f), p ("pillard", .8f, 5.1f, .3f, .55f), p ("swordsg", 3.3f, .52f, 0, 1.2f, 1.25f); break;
	case RK_GOBLINS: p ("tent", 1.5f, 1.0f, .4f, 1.15f), p ("campfire", 2.9f, .9f, 0, .7f), p ("boxes", 4.4f, .95f, .2f, .8f), p ("broken", .9f, 5.0f, .5f), p ("barreld", 4.6f, 5.2f, .3f, .8f), p ("bottle", 2.2f, .7f); break;
	case RK_DUEL: p ("rug_b", 3.3f, 3.2f, 0, 2.7f), p ("swordsg", 2.2f, .27f, 0, 1.1f, 1.1f), p ("swords", 4.2f, .27f, 0, 1.1f, 1.1f), p ("rack", 1.2f, .7f), p ("pedestal", 4.8f, .85f, 0, .8f), p ("h_shieldk", 4.65f, .85f, 0, 1.1f, -.15f, 0), p ("stool", .9f, 5.2f); break;
	case RK_ARENA: p ("arenaring", 3.6f, 3.2f), p ("bleachers", 2.4f, 1.15f, 0, .95f), p ("brazier", .8f, 5.1f), p ("brazier", 4.8f, .8f); break;
	case RK_LIBRARY: p ("cabinet", 1.2f, .55f, 0, 1.15f), p ("cabinet", 2.2f, .55f, 0, 1.15f), p ("cabinet", 3.2f, .55f, 0, 1.15f), p ("cabinet", 4.2f, .55f, 0, 1.15f), mv ("books", 3.1f, 2.6f, fx (0)), p ("tables", 1.0f, 5.1f), p ("bookset", 1.0f, 5.1f, .3f, 1, .57f), p ("lamp", 4.7f, 5.2f), p ("rug_a", 3.7f, 3.6f, 0, 2.4f); break;

	case RK_SPIKES: mv ("spikes", 3.4f, 3.4f, fx (0), 0, 1.25f), p ("skullc", 1.0f, .9f, .3f), p ("boneb", 1.4f, 1.0f, .3f, 1, .06f), p ("pillard", 4.6f, .8f, 0, .6f), p ("dead_c", .9f, 5.2f, 1, .5f), p ("wetfloor", 4.7f, 5.2f, .4f); break;
	case RK_ARROWS: p ("arrowface", 3.4f, .55f, 0, 1.2f), p ("barrel", 1.0f, .8f), p ("barrel", 1.7f, .7f, 1, .9f), p ("crates", 4.6f, .9f, .4f, .8f), p ("hay", .8f, 5.2f), p ("propbin", 4.4f, 5.3f, PI, .8f);
		for (int i = 0; i < 3; i++) p ("dart", 1.6f + 1.3f * (float) i, 5.35f, .8f * (float) i, 1, .08f); break;
	case RK_BOULDER: p ("ramp", 3.6f, .85f), mv ("boulder", 3.6f, 1.0f + 4.0f * fx (0), fx (0), 0, 1, .58f * (1 - std::min (1.0f, fx (0) * 3.2f))), p ("rubble", 1.0f, .9f, 0, .5f), p ("barrel", 4.9f, .8f, 0, .9f), p ("rock_a", .9f, 5.2f, 0, .5f), p ("wetfloor", 2.0f, 5.3f, .3f); break;
	case RK_BRIDGE: p ("pit", 3.3f, 3.2f), p ("bridgeside", 3.3f, 2.33f), p ("bridgeside", 3.3f, 4.07f); for (int i = 0; i < 6; i++) if (fx (i) < .98f) mv ("plank", 2.25f + .42f * (float) i, 3.2f, fx (i), 0, 1, .02f);
		p ("torchpole", 1.6f, 1.2f), p ("torchpole", 5.0f, 1.2f), p ("rope", 1.0f, 5.2f), p ("skull", 3.0f, 5.35f, .4f), p ("dead_a", 3.3f, .8f, 0, .45f); break;
	case RK_FLAMES: for (int i = 0; i < 3; i++) p ("firehead", 2.1f + 1.0f * (float) i, 1.0f); p ("barrier", 3.1f, 5.3f, 0, .8f), p ("bucket", 1.0f, 1.0f, 0, 1.3f), p ("skullc", 1.0f, 5.1f, .5f), p ("wetfloor", 4.7f, 5.2f); break;

	case RK_LEVERS: for (int i = 0; i < 3; i++) mv ("lever", 2.6f + .8f * (float) i, 1.5f, fx (i), 0, 1.1f); mv ("gatebars", 5.8f, 3, fx (3), PI / 2, 1, 0, 0), p ("gear", 2.2f, .5f, 0, 1.4f, .5f), p ("gear", 3.4f, .4f, .2f, 2.0f, .7f), p ("gear", 4.4f, .5f, 0, 1.3f, .4f), p ("plaque", 1.0f, 1.0f, .5f), p ("column", .9f, 5.2f), p ("column", 4.6f, 5.3f); break;
	case RK_STATUES: { for (int i = 0; i < 2; i++) p ("pedestal", 2.9f + 1.5f * (float) i, 2.0f, 0, 1.25f); for (int i = 0; i < 2; i++) f ({ i ? "knight" : "mage", 2.9f + 1.5f * (float) i, 2.0f, .25f, (i ? -1.0f : 1.0f) * (-.6f + 2.2f * fx (i)), 1.1f, 8, -2 }); p ("column", 1.1f, .9f, 0, 1.4f), p ("column", 4.95f, 1.1f, 0, 1.4f), p ("cactus", 1.0f, 5.2f, 0, 1.2f), p ("plaque", 3.65f, .7f, 0, .9f); break; }
	case RK_TALKDOOR: mv ("talkdoor", 3.6f, .75f, fx (0), 0, 1.05f), p ("candelabra", 2.1f, .7f), p ("candelabra", 5.0f, 1.0f), p ("chairw", 1.0f, 5.1f, 2.4f), p ("skull", 1.0f, 1.0f, .5f), p ("rug_a", 3.6f, 2.2f, 0, 1.4f); break;
	case RK_LAB: p ("labtable", 2.4f, .7f), p ("cabinet", 4.1f, .55f, 0, 1.1f), p ("cauldron", 3.8f, 2.6f, 0, 1.15f), p ("bottleb", 1.0f, 1.2f), p ("bottle", 1.2f, 5.2f, 0, 1.2f), p ("crateh", 4.6f, 5.2f, .3f, .8f), p ("stool", .8f, 4.9f); break;

	case RK_CAMP: p ("campfire", 3.2f, 3.2f), p ("log", 2.0f, 2.9f, 1.4f), p ("log", 3.3f, 4.6f, .1f), p ("log", 4.4f, 3.6f, 1.9f), p ("tent", 1.6f, 1.0f, .3f, 1.25f), p ("stew", 4.4f, 1.1f, .2f, 1.1f), p ("pine_c", 3.1f, .8f, 0, .55f), p ("lanternst", 4.9f, 1.0f, .4f), p ("trunk", .9f, 5.2f, .4f); break;
	case RK_FOUNTAIN: p ("fountain", 3.5f, 3.0f), p ("bench", 2.2f, .9f, 0, 1.2f), p ("bench", 4.2f, .9f, 0, 1.2f), p ("cactus", 1.0f, .9f, 0, 1.4f), p ("bush", 1.0f, 5.2f), p ("bush", 4.5f, 5.3f, 1.2f), p ("lamp", 3.2f, .7f); break;
	case RK_MERCHANT: p ("merchant", 3.4f, 1.4f), p ("rug_a", 3.2f, 3.2f, 0, 2.2f), p ("trunk", 1.2f, 1.0f, .5f, 1.1f), p ("boxes", 5.0f, 1.0f, .3f, .7f), p ("lantern", 2.1f, 1.1f), p ("pumpkiny", 1.0f, 5.2f), p ("platef", 4.6f, 5.3f); break;
	case RK_PANORAMA: p ("panorama", 2.7f, .55f), p ("rail", 2.7f, 1.9f), p ("telescope", 4.9f, 1.7f, PI, 1.1f), p ("benchd", 3.2f, 4.6f, PI, 1.0f), p ("cactus", 1.0f, 5.2f, 0, 1.2f); break;

	case RK_CHEST: p ("rug_b", 3.6f, 2.5f, 0, 1.7f), mv ("chest", 3.6f, 2.4f, fx (0), -.5f, 1.15f), p ("chestfill", 3.6f, 2.4f, -.5f, 1.1f), p ("candles", 2.5f, .8f, 0, 1.3f), p ("candles", 4.7f, .9f, 0, 1.3f), p ("coins1", 4.3f, 2.9f), p ("column", 1.0f, .9f), p ("crateh", .9f, 5.2f, .3f, .8f); break;
	case RK_MIMIC: p ("rug_b", 3.6f, 2.5f, 0, 1.7f), mv ("mimic", 3.6f, 2.4f, fx (0), -.5f, 1.15f + .12f * fx (1) * (1 + sinf (time * 14) * .5f), .10f * fx (1) * fabsf (sinf (time * 9))), p ("candles", 2.5f, .8f, 0, 1.3f), p ("coins1", 4.3f, 2.9f), p ("boneb", 2.9f, 3.0f, .5f, 1, .06f), p ("skullc", 4.7f, .9f), p ("column", 1.0f, .9f), p ("plaque", .9f, 5.2f, .4f, .8f); break;
	case RK_GOLD: p ("goldheap", 3.9f, 2.6f, 0, 1.05f - .15f * fx (0)), p ("chestg", 2.2f, 1.0f, .3f), p ("chestg", 4.9f, 1.1f, -.4f, .9f), p ("coins2", 3.1f, 1.0f), p ("coins3", 1.1f, 1.0f), p ("swordsg", 3.4f, .3f, 0, 1.1f, 1.1f), p ("coins1", .9f, 5.2f), p ("coins2", 4.5f, 5.3f); break;

	case RK_LICH: p ("throne", 4.6f, 1.0f, -.3f, 1.15f), p ("divan", 2.6f, 1.2f, .25f, 1.1f), p ("tissues", 3.6f, 1.2f), p ("candelabra", 1.3f, .8f), p ("rug_a", 3.6f, 3.0f, 0, 3.0f), p ("bookset", 1.0f, 5.2f, .4f, 1.2f, .15f), p ("crystals", 4.4f, 5.4f, PI, .7f); break;
	case RK_GOLEM: p ("crateh", 1.0f, .9f, .2f), p ("cratec", 1.9f, .8f, .5f), p ("boxes", 4.8f, .95f, .2f, .85f), p ("rubble", .5f, 5.2f, 0, .5f), p ("boxsm", 4.5f, 5.3f, .5f, 1.2f), p ("signpost", 3.1f, .7f, 0, .75f); break;
	case RK_DRAGON: p ("goldheap", 4.2f, 2.4f, 0, 1.25f, -.12f), p ("coins3", 1.1f, .9f), p ("chestg", 1.9f, .8f, .4f, .9f), p ("coins2", 4.5f, 5.3f), p ("dead_a", .8f, 5.3f, .6f, .4f), p ("skull", 1.6f, 5.3f, .4f), p ("divan", 4.9f, .65f, 0, .8f); break;
	default: break;
	}
	// le niveau se voit : des bannières, puis des braseros et des cristaux
	int fam = q.D ().fam; static const int BN[NFAM] = { 0, 0, 1, 2, 3, 4, 3 };
	static const char *BA[5] = { "ban0", "ban1", "ban2", "ban3", "ban4" };
	if (q.level >= 2) p (BA[BN[fam]], .55f, .25f, 0, .8f, -.1f, 0), p (BA[BN[fam]], 4.55f, .25f, 0, .8f, -.1f, 0);
	if (q.level >= 3) p ("brazier", .55f, 1.85f, 0, .85f), p ("brazier", .55f, 4.25f, 0, .85f);
}

// un lieu des coulisses, 3 sur 3 (u de l'ouest, v du nord)
void propsOfPlace (int kind, float time, const std::function<void (const Prop &)> &f)
{
	auto p = [&] (const char *m, float u, float v, float ry = 0, float s = 1, float y = 0, int var = 0) { f ({ m, u, v, y, ry, s, var }); };
	(void) time;
	switch (kind) {
	case PK_LODGE: p ("vanity", 1.0f, .5f), p ("coffee", 2.3f, .45f), p ("couch", 1.1f, 2.4f, PI, .9f), p ("rug_a", 1.5f, 1.6f, 0, 1.2f), p ("stool", 1.0f, 1.0f), p ("skullc", 2.5f, 2.4f, -.6f); break;
	case PK_WORKSHOP: p ("workbench", 1.0f, .5f), p ("grind", 2.4f, .75f), p ("gear", 2.5f, 2.4f, 0, 1.3f), p ("spikes", 1.0f, 2.1f, .2f, .6f), p ("anvil", 1.9f, 1.9f, .4f), p ("saw", .8f, .5f, 0, .8f, .66f); break;
	case PK_VAULT: p ("coins3", .8f, .8f, 0, 1.2f), p ("chestg", 1.8f, .7f, .1f, .9f), p ("coins2", 2.5f, 1.0f, 0, 1.2f), p ("tablem", 1.6f, 2.0f), p ("coins1", 1.6f, 2.0f, 0, 1, .42f), p ("keyring", 2.5f, 2.3f, .3f, .8f, .05f), p ("trunk", .6f, 2.2f, 1.5f); break;
	case PK_CANTEEN: p ("stove", .7f, .6f), p ("counterk", 1.5f, .6f), p ("fridge", 2.4f, .6f), p ("kt_table", 1.5f, 1.95f, 0, 1.0f), p ("stewbowl", 1.4f, 1.95f, 0, 1, .4f), p ("stool", .6f, 1.9f), p ("stool", 2.4f, 1.95f), p ("stew", .7f, .55f, 0, .8f, .72f); break;
	case PK_INFIRMARY: p ("cot", 1.05f, 1.3f), p ("cot", 2.0f, 1.3f), p ("aid", 2.7f, .5f), p ("cabinet", .5f, .4f, 0, .7f), p ("stool", 1.5f, 2.4f); break;
	case PK_COMPLAINTS: p ("desk", 1.4f, 1.1f, PI), p ("chairw", 1.4f, .6f), p ("board", 1.4f, .16f, 0, 1, .1f), p ("boxsm", 2.5f, .6f, .2f, 1.2f), p ("boxsm", 2.5f, .6f, .5f, 1, .5f), p ("boxsm", 2.4f, 1.2f, .1f, 1.1f), p ("armchair", 1.4f, 2.3f, PI, .9f), p ("cactus", .4f, .6f); break;
	case PK_COSTUMES: p ("rack", .9f, .6f), p ("rack", 1.1f, 1.6f, .1f), p ("vanity", 2.3f, .5f), p ("propbin", 2.2f, 2.1f, .3f, .9f), p ("trunk", .7f, 2.4f, .2f); break;
	case PK_CONTROL: p ("crystals", 1.5f, .9f, 0, 1.35f), p ("chairw", 1.5f, 1.7f, PI, 1.1f), p ("board", 1.5f, .16f, 0, 1.1f, .2f), p ("spot", .4f, 2.3f, .8f), p ("sleepcat", 2.5f, 2.2f, -.5f), p ("rug_b", 1.5f, 1.9f, 0, 1.3f); break;
	case PK_TUNNEL: p ("tunnel", 1.5f, 1.5f), p ("signpost", .45f, .7f, .2f, .6f); break;
	case PK_SCHOOL: p ("blackboard", 1.4f, .5f, 0, 1.2f), p ("chairw", .8f, 1.9f, PI), p ("chairw", 1.5f, 1.9f, PI), p ("chairw", 2.2f, 1.9f, PI), p ("spot", 2.6f, .6f, -.6f), p ("skullc", .5f, .7f), p ("spot", .4f, 2.4f, .6f, .9f); break;
	default: break;
	}
}

void World::prop (int slot, const Prop &p, int stone, int ghost, int glow)
{
	v2 q; float ry = p.ry;
	if (slot < 100) q = Dungeon::loc (slot, p.u, p.v), ry = Dungeon::turn (slot, p.ry); else q = { (float) (slot - 100) * 3 + p.u, 7.9f + p.v };
	Inst i = inst (at (q, p.y), ry, p.s, p.P < -1.5f ? G.clipRow (clip (p.u < 3.5f ? "bow" : "slash"), p.u < 3.5f ? .6f : .3f) : hashf ((int) (q.x * 4), (int) (q.y * 4), 3), p.var < 0 ? stone : p.var);
	if (p.P >= 0) i.tint[1] = (uint8_t) (255 * clampf (p.P, 0, 1));
	if (ghost) { i.a[1] += .03f; if (ghost == 2) i.tint[0] = 255, i.tint[1] = 60, i.tint[2] = 50, i.tint[3] = 120; G.ghost (model (p.m), i); return; }
	if (glow && p.P < 0) i.tint[0] = i.tint[1] = i.tint[2] = 255, i.tint[3] = (uint8_t) glow;
	G.add (model (p.m), i);
}
void World::roomGhost (int slot, const Room &q, bool ok) { propsOf (q, 0, [&] (const Prop &p) { prop (slot, p, A.stone, ok ? 1 : 2, 0); }); }
void World::placeGhost (int k, int kind, bool ok) { propsOfPlace (kind, 0, [&] (const Prop &p) { prop (100 + k, p, 0, ok ? 1 : 2, 0); }); }

// --- le décor ---------------------------------------------------------------------------------------------------------

void World::paint (Dungeon &h)
{
	seenRev = h.rev, seenName = h.name, seenOn = slotsOn, dirty = false;
	scene.clear (), walls.clear ();
	cells.assign ((size_t) (MAPW * MAPH * 4), 0), fine.assign ((size_t) (FW * FH * 4), 0), lights.assign ((size_t) (FW * FH * 4), 0);
	for (size_t i = 0; i < fine.size (); i += 4) fine[i] = 255;
	const int C = h.cols, X1 = 6 * C + 3, st = h.stone;
	auto T = [&] (const char *m, float x, float z, float ry = 0, float s = 1, float y = 0, int var = 0) { put (m, at ({ x, z }, y), ry, s, hashf ((int) (x * 3), (int) (z * 3), 4), var); };
	auto L = [&] (float x, float z, float rad, float a, float b, float c) { lamp (OX + x, OZ + z, rad, a, b, c); };
	for (int z = 0; z < MAPH; z++) for (int x = 0; x < MAPW; x++) {
		uint8_t *p = &cells[(size_t) (z * MAPW + x) * 4]; int gx = x - OX, gz = z - OZ;
		bool in = gz >= 0 && gz < 19;
		if (in && gx >= 0 && gx < 6 * C && (gz < 6 || gz >= 13)) {
			p[0] = 9, p[2] = (uint8_t) st; int s = gz < 6 ? gx / 6 : NCOL + gx / 6;
			if (slotsOn == 1) { p[3] |= 2 | (hover == s ? 4 : 0); int u = gx % 6, v = gz < 6 ? gz : gz - 13; if (u == 5) p[3] |= 16; if (v == 5) p[3] |= 32; if (u == 0) p[3] |= 64; if (v == 0) p[3] |= 128; }
		}
		else if (in && gx >= 6 * C && gx < X1) p[0] = 9, p[2] = (uint8_t) st;
		else if (in && gx >= 0 && gx < 6 * C) { p[0] = 10; if (slotsOn == 2 && gz >= 8 && gz < 11) { p[3] |= 2 | (hoverPlace == gx / 3 ? 4 : 0); if (gx % 3 == 2) p[3] |= 16; if (gz == 10) p[3] |= 32; if (gx % 3 == 0) p[3] |= 64; if (gz == 8) p[3] |= 128; } }
		else if (in && gx >= -7 && gx < 0) p[0] = gz >= 6 && gz < 13 ? 12 : 11;
		else if (gx >= -14 && gx < -12) p[0] = 14, p[1] = gx == -14;
		else if (gx >= -12 && gx < -7 && gz >= -2 && gz < 21) p[0] = 13;
		else if (gx >= -12 && gx < -9) p[0] = 13;
		else if (C < NCOL && in && gx >= X1 && gx < X1 + 6) p[0] = 15;
	}
	// les murs
	auto seg = [&] (const char *hi, const char *lo, float x, float z, float ry, int dir) { walls.push_back ({ G.model (hi), G.model (lo), inst (at ({ x, z }), ry, 1, 0, st), dir }); };
	auto pick = [] (float x, float z) { static const char *K[8] = { "w_a", "w_a", "w_b", "w_a", "w_c", "w_a", "w_g", "w_f" }; return K[(int) (hashf ((int) x, (int) z, 21) * 8) & 7]; };
	auto run = [&] (float x0, float z0, float len, bool alongX, int dir, float doorAt = -9) {	// dir -1 : bas, toujours
		float ry = alongX ? (dir == 0 ? PI : 0) : (dir == 3 ? PI / 2 : dir == 1 ? -PI / 2 : PI / 2);
		for (float k = 0; k < len - .1f; ) {
			bool half = len - k < 1.5f, door = fabsf (k + 1 - doorAt) < .6f; float c = k + (half ? .5f : 1);
			float x = x0 + (alongX ? c : 0), z = z0 + (alongX ? 0 : c);
			if (half) { float s = (alongX ? (dir == 0 ? .5f : -.5f) : (dir == 1 ? -.5f : .5f)); seg (dir < 0 ? "l_h" : "w_h", "l_h", alongX ? x + s : x, alongX ? z : z + s, ry, dir); }
			else seg (door ? dir < 0 ? "l_door" : "w_door" : dir < 0 ? "l_a" : pick (x, z), door ? "l_door" : "l_a", x, z, ry, dir);
			if (!door) { if (alongX) dark (OX + x - 1, OZ + z - .5f, OX + x + 1, OZ + z + .5f, .55f); else dark (OX + x - .5f, OZ + z - 1, OX + x + .5f, OZ + z + 1, .55f); }
			k += half ? 1 : 2;
		}
	};
	auto post = [&] (float x, float z, int dir) { seg (dir < 0 ? "l_post" : "w_post", "l_post", x, z, 0, dir); };
	run (-7, 0, 7, true, 2), run (0, 0, (float) X1, true, 2), run (-7, 19, 7, true, 0), run (0, 19, (float) X1, true, 0);
	run (-7, 0, 6, false, 3, 3), run (-7, 6, 7, false, 3), run (-7, 13, 6, false, 3, 3), run ((float) X1, 0, 19, false, 1);
	for (int c = 0; c <= C; c++) { float x = 6.0f * (float) c; run (x, 0, 6, false, -1, 3), run (x, 13, 6, false, -1, 3); post (x, 0, 2), post (x, 19, 0), post (x, 6, -1), post (x, 13, -1); }
	post (-7, 0, 2), post (-7, 19, 3), post (-7, 6, 3), post (-7, 13, 3), post ((float) X1, 0, 2), post ((float) X1, 19, 1);
	run (-7, 6, 7, true, -1), run (-7, 13, 7, true, -1);
	for (int c = 0; c < C; c++) {
		float x = 6.0f * (float) c;
		seg ("l_a", "l_a", x + 1, 6, 0, -1), seg ("l_a", "l_a", x + 3, 6, 0, -1), seg ("l_h", "l_h", x + 4, 6, 0, -1), seg ("sdoor", "sdoor", x + 5.4f, 6, 0, -1);
		seg ("sdoor", "sdoor", x + .6f, 13, PI, -1), seg ("l_h", "l_h", x + 1.1f, 13, 0, -1), seg ("l_a", "l_a", x + 3, 13, 0, -1), seg ("l_a", "l_a", x + 5, 13, 0, -1);
		dark (OX + x, OZ + 5.6f, OX + x + 4.8f, OZ + 6.4f, .5f), dark (OX + x + 1.2f, OZ + 12.6f, OX + x + 6, OZ + 13.4f, .5f);
	}
	for (int e = 0; e < 2; e++) { float x = e ? 6.0f * (float) C : 0; for (int k = 0; k < 3; k++) T ("bw_a", x, 7 + 2 * (float) k, PI / 2); T ("bw_h", x, 13, PI / 2); }
	// les coulisses : les cloisons des lieux, le fouillis
	for (int k = 0; k < C * 2; k++) {
		float x = 3.0f * (float) k; int d = h.place[k].def;
		if (k) T ("bw_h", x, 10.7f, PI / 2, 1), T ("bw_h", x, 9.8f, PI / 2, 1);
		if (d >= 0) { dark (OX + x + .3f, OZ + 8.1f, OX + x + 2.7f, OZ + 10.7f, .28f); static const float K[NPLACES][3] = { { .60f, .42f, .26f }, { .62f, .44f, .24f }, { .70f, .56f, .20f }, { .62f, .44f, .26f }, { .44f, .56f, .60f }, { .48f, .44f, .44f }, { .62f, .32f, .50f }, { .36f, .34f, .75f }, { .30f, .24f, .28f }, { .40f, .52f, .42f } }; L (x + 1.5f, 9.5f, 2.6f, K[d][0], K[d][1], K[d][2]); }
		else { float q = hashf (k, 7, 2); if (!slotsOn) { if (q < .33f) T ("boxes", x + .9f, 9.0f, q * 9, .8f); else if (q < .6f) T ("propbin", x + 2.0f, 8.6f, 0, .9f); else T ("lockers", x + 1.5f, 8.4f, 0, .85f); } L (x + 1.5f, 9.5f, 2.2f, .30f, .24f, .20f); }
	}
	T ("clockin", .7f, 8.4f, PI / 2), T ("board", .16f, 11.6f, PI / 2, .9f, .1f);
	// l'escalier à l'est
	float ex = 6.0f * (float) C + 1.5f;
	T ("rug_a", ex, 9.5f, PI / 2, 2.4f), T ("statue", ex, 1), T ("signpost", ex + .9f, 1.2f, -.7f, .9f), T ("candelabra", ex + .95f, 7.5f), T ("candelabra", ex + .95f, 11.5f), T ("barrels", ex + .8f, 18.1f, -.3f), T ("skullc", ex - .9f, 18.3f, .6f);
	L (ex, 3, 3.0f, .72f, .50f, .28f), L (ex, 9.5f, 3.4f, .72f, .48f, .26f), L (ex, 16, 3.0f, .72f, .50f, .28f);
	for (int k = 0; k < 4; k++) T ("torch", (float) X1 - .22f, 2.0f + 5 * (float) k, -PI / 2);
	// la taverne
	int tv = h.tavern;
	if (tv) { T ("bar", -3.4f, 1.55f, 0, tv > 1 ? 1.15f : 1), T ("keg", -5.6f, .75f), T ("shelfb", -4.2f, .28f, 0, 1.2f, 1.0f), T ("shelfb", -2.7f, .28f, 0, 1.2f, 1.0f); dark (OX - 4.9f, OZ + 1.2f, OX - 1.9f, OZ + 1.9f, .6f); }
	else T ("barrier", -3.6f, 1.9f, 0, .9f), T ("crates", -5.8f, .9f), T ("board", -3.4f, .26f, 0, 1.2f, .3f);
	if (tv > 1) T ("kegd", -1.1f, .85f, 0, .9f), T ("feast", -4.8f, 5.0f, PI / 2, .9f), T ("chairw", -4.3f, 5.55f, PI), T ("chairw", -5.3f, 5.55f, PI); else T ("tablet", -5.4f, 5.05f, .4f), T ("stool", -4.7f, 5.2f), T ("stool", -6.2f, 5.0f);
	if (tv > 2) T ("tablet", -1.4f, 5.0f, .3f), T ("stool", -2.1f, 5.2f), T ("ban3", -5.6f, .2f, 0, .8f), T ("ban3", -1.2f, .2f, 0, .8f), T ("couch", -6.3f, 1.3f, PI / 2, .9f), T ("rug_a", -3.4f, 3.2f, 0, 3);
	else T ("barrel", -.8f, 5.2f, 0, .9f), T ("rug_b", -3.4f, 3.2f, 0, 2.3f);
	T ("torch", -6.0f, .2f), T ("torch", -.9f, .2f); L (-3.5f, 1.8f, 4.4f, .92f, .62f, .30f), L (-3.5f, 4.6f, 3.6f, .62f, .42f, .22f);
	// le bureau d'Aldric
	T ("desk", -3.6f, 8.7f), T ("journal", -3.8f, 8.7f, .2f, .9f, 1.0f), T ("armchair", -3.6f, 7.4f, 0, .95f), T ("rug_a", -3.6f, 9.6f, 0, 2.2f), T ("cabinet", -6.3f, 7.0f, PI / 4, 1.1f), T ("map", -5.6f, 11.6f, .4f, 1.1f, .42f), T ("tablem", -5.6f, 11.6f, .1f, 1.1f), T ("couch", -1.3f, 11.9f, PI, .95f), T ("sleepcat", -1.5f, 7.3f, .6f, 1.2f), T ("lamp", -5.6f, 7.0f), T ("bookset", -4.0f, 8.7f, .5f, .9f, .88f), T ("candles", -3.0f, 8.7f, 0, 1, .78f), T ("cactus", -.7f, 7.0f, 0, 1.2f);
	L (-3.6f, 9.0f, 4.2f, .80f, .56f, .32f);
	// la boutique
	int sh = h.shop;
	if (sh) { T ("till", -3.5f, 14.35f), T ("souvenirs", -5.6f, 14.0f, .1f, .95f), T ("plushbin", -1.3f, 14.2f, -.1f, 1.1f), T ("postcards", -6.2f, 15.6f), T ("rug_b", -3.4f, 16.2f, 0, 2.6f); dark (OX - 4.4f, OZ + 14, OX - 2.6f, OZ + 14.7f, .6f); if (sh > 1) T ("photoboard", -5.6f, 18.2f, PI, 1.1f), T ("plushbin", -1.2f, 18.2f, PI); if (sh > 2) T ("souvenirs", -3.4f, 18.3f, PI, .95f), T ("ban1", -4.7f, 13.25f, 0, .7f); }
	else T ("digsite", -3.4f, 14.9f, 0, .7f), T ("barrier", -2.0f, 17.9f), T ("barrier", -5.0f, 17.9f), T ("boxes", -5.7f, 14.3f, .2f, .8f), T ("crates", -1.2f, 14.2f, .2f, .8f);
	L (-3.5f, 15.2f, 4.2f, sh ? .90f : .50f, sh ? .66f : .38f, sh ? .40f : .24f);
	// dehors : le parvis, le chemin, le village, le cimetière, la colline
	T ("signpost", -8.0f, .7f, .4f, 1.1f), T ("postl", -8.0f, 5.4f, -PI / 2), T ("postl", -8.0f, 13.4f, -PI / 2), T ("postl", -8.2f, 19.6f, -PI / 2), T ("pumpkin", -7.7f, 1.6f, -.8f), T ("pumpkins", -7.7f, 4.6f, -1), T ("benchd", -7.8f, 8.4f, -PI / 2), T ("benchd", -7.8f, 10.8f, -PI / 2), T ("bush", -7.7f, 12.3f, PI / 2), T ("photoboard", -8.1f, 17.9f, -PI / 2 + .5f);
	for (float z : { 5.4f, 13.4f, 19.6f }) L (-8.8f, z, 3.2f, .90f, .62f, .30f);
	{	// le nom, au-dessus de la taverne
		std::string up; for (size_t i = 0; i < h.name.size (); i++) { unsigned char c = (unsigned char) h.name[i]; if (c == 0xC3 && i + 1 < h.name.size ()) { unsigned char d = (unsigned char) h.name[++i] & 0x1F; static const char *K = "AAAAAAACEEEEIIIIDNOOOOO OUUUUY  "; up += K[d]; } else if (c < 0x80) up += (char) toupper (c); }
		auto adv = [] (char c) { return c == ' ' ? .22f : c == 'I' || c == '1' || c == '!' ? .22f : c == 'M' || c == 'W' ? .42f : .335f; };
		float wd = 0; for (char c : up) wd += adv (c);
		float sc = std::min (1.6f, 3.6f / std::max (.5f, wd)), x = -3.5f - wd * sc / 2;
		T ("bigsign", -3.5f, -.55f);
		for (char c : up) { char n[8]; snprintf (n, sizeof n, "L_%c", c); if (c != ' ' && G.model (n) >= 0) T (n, x + adv (c) * sc / 2, -.40f, 0, sc, 2.17f - .20f * sc); x += adv (c) * sc; }
	}
	uint32_t s = 40 + (uint32_t) h.city * 17;
	static const char *TR[4][3] = { { "pine_a", "pine_b", "tree_a" }, { "tree_a", "tree_b", "tree_a" }, { "pine_c", "tree_b", "pine_c" }, { "pine_a", "pine_a", "pine_c" } };
	static const char *HO[4] = { "bld0", "bld1", "bld2", "bld3" };
	for (int i = 0; i < 9; i++) { float z = -20 + 6.4f * (float) i; T (HO[hash2 (i, 1, s) & 3], -17.6f - hashf (i, 2, s) * 1.2f, z, PI / 2, 1.05f); L (-15.4f, z, 3, .55f, .38f, .20f); if (i % 2) T ("torchpole", -14.6f, z + 2.8f); if (i % 3 == 0) T (HO[hash2 (i, 5, s) & 3], -9.2f + hashf (i, 6, s), i ? 26.5f + (float) i * 1.4f : -9, i ? PI : 0, 1); }
	T ("fence", -9.5f, 22.2f), T ("fenceb", -7.5f, 22.2f);
	for (int i = 0; i < 5 + C * 3; i++) { float x = -5.6f + 2.1f * (float) i; if (x > (float) X1 + 6) break; T (i % 4 == 3 ? "fenceb" : "fence", x, 21.0f); }
	for (int i = 0; i < 26; i++) { static const char *GR[7] = { "grave_a", "gravestone", "grave_b", "cross", "gravex", "gravestone", "shrine" }; float x = -5 + 2.4f * (float) (i % 13), z = 22.8f + 2.6f * (float) (i / 13); if (x > (float) X1 + 4) continue; float q = hashf (i, 3, s); if (q < .78f) T (GR[hash2 (i, 4, s) % 7], x + q * .6f, z + hashf (i, 9) * .7f, (q - .4f) * .5f, 1.05f); else T (q < .88f ? "dead_a" : "pumpkin", x, z, q * 40, q < .88f ? .7f : 1); }
	T ("crypt", 12.5f, 31.5f, PI, .8f); T ("lanternst", 3.2f, 22.4f), T ("lanternst", 13.4f, 22.5f); L (3.2f, 22.4f, 2.4f, .55f, .30f, .65f), L (13.4f, 22.5f, 2.4f, .55f, .30f, .65f);
	if (C < NCOL) { T ("digsite", (float) X1 + 2.8f, 3.6f, .3f, 1.1f), T ("forsale", (float) X1 + 2.2f, 8.6f, PI / 4, 1.5f), T ("rubble", (float) X1 + 1.2f, 12.5f, 0, .8f), T ("rock_b", (float) X1 + 3.6f, 15.6f, 0, .9f), T ("cart", (float) X1 + 3.5f, 11.2f, .4f, .8f, .55f); }
	T ("cave", (float) X1 + (C < NCOL ? 9.6f : 5.0f), 9.5f, -PI / 2, 1.3f, .1f);
	for (int z = 1; z < MAPH; z++) for (int x = 1; x < MAPW; x++) {	// la forêt et les rochers
		float gx = (float) (x - OX), gz = (float) (z - OZ); if (cells[(size_t) (z * MAPW + x) * 4]) continue;
		if (gx > -9 && gx < (float) X1 + 7 && gz > -2.6f && gz < 28.5f) continue; if (gx < -11 && gx > -21) continue; if (gx < -6 && (gz > 23 || (gz < -5 && gz > -12))) continue; if (gx > 9 && gx < 16 && gz < 35) continue; if (gx > (float) X1 + 5 && gx < (float) X1 + 13 && gz > 4 && gz < 15) continue;
		float q = hashf (x, z, s), n = hashf (x / 5, z / 5, s + 1);
		if (q < .13f + .16f * n) T (TR[h.city][hash2 (x, z, 9) % 3], gx + .5f, gz + .5f, q * 90, .85f + n * .5f); else if (q > .975f) T (q > .988f ? "rock_a" : "rock_b", gx + .5f, gz + .5f, q * 900, .7f + n); else if (q > .955f) T ("bush", gx + .5f, gz + .5f, q * 90);
	}
	// la lumière : une base partout dedans, puis les torches et la couleur de chaque salle
	for (int z = 0; z < 19 * FINE; z++) for (int x = -7 * FINE; x < X1 * FINE; x++) {
		uint8_t *p = &lights[(size_t) ((z + OZ * FINE) * FW + x + OX * FINE) * 4]; bool back = z >= 6 * FINE && z < 13 * FINE && x >= 0 && x < 6 * C * FINE;
		uint8_t b[3] = { (uint8_t) (back ? 76 : 98), (uint8_t) (back ? 66 : 82), (uint8_t) (back ? 62 : 80) }; for (int k = 0; k < 3; k++) p[k] = std::max (p[k], b[k]); p[3] = 255;
	}
	for (int i = 0; i < NSLOT; i++) if (h.owned (i)) {
		v2 a = Dungeon::loc (i, 1.1f, .9f), b = Dungeon::loc (i, 4.9f, .9f), c = Dungeon::loc (i, 3.4f, 3.2f);
		if (i < NCOL) { v2 t = Dungeon::loc (i, 1.55f, .22f), u = Dungeon::loc (i, 5.45f, .22f); if (h.room[i].def != RK_PANORAMA) T ("torch", t.x, t.y); T ("torch", u.x, u.y); }
		else { v2 t = Dungeon::loc (i, .5f, .55f); T ("torchpole", t.x, t.y); }
		L (a.x, a.y, 3.0f, .70f, .46f, .22f), L (b.x, b.y, 3.0f, .70f, .46f, .22f);
		if (h.room[i].def >= 0) { uint32_t k = FAMS[h.room[i].D ().fam].col; float w = .52f; L (c.x, c.y, 3.6f, ((float) (k >> 16 & 255) / 255 * .6f + .4f) * w, ((float) (k >> 8 & 255) / 255 * .6f + .4f) * w, ((float) (k & 255) / 255 * .6f + .4f) * w); }
		propsOf (h.room[i], 0, [&] (const Prop &p) { v2 q = Dungeon::loc (i, p.u, p.v); int m = model (p.m); if (m < 0 || p.y > .5f || !strncmp (p.m, "rug", 3) || !strcmp (p.m, "pit") || p.P >= 0) return; const ModelInfo &I = G.models[(size_t) m]; if (I.hi.y < .2f) return; float rx = std::min (1.2f, (I.hi.x - I.lo.x) * .42f * p.s), rz = std::min (1.2f, (I.hi.z - I.lo.z) * .42f * p.s); dark (OX + q.x - rx, OZ + q.y - rz, OX + q.x + rx, OZ + q.y + rz, .5f); });
	}
	for (int k = 0; k < 2; k++) {	// l'ombre de contact, floutée
		std::vector<uint8_t> t ((size_t) (FW * FH)); for (size_t i = 0; i < t.size (); i++) t[i] = fine[i * 4 + 1];
		for (int z = 1; z < FH - 1; z++) for (int x = 1; x < FW - 1; x++) { size_t i = (size_t) (z * FW + x), w = (size_t) FW; fine[i * 4 + 1] = (uint8_t) ((t[i] * 4 + (t[i - 1] + t[i + 1] + t[i - w] + t[i + w]) * 2 + t[i - w - 1] + t[i - w + 1] + t[i + w - 1] + t[i + w + 1]) / 16); }
	}
	G.setCells (cells.data ()), G.setFine (fine.data ()), G.setLights (lights.data ());
}

Light World::light (const Dungeon &h, float time, float yaw) const
{
	Light l;
	float hr = h.night ? 22.0f : h.hour (), day = 1 - smooth (17.6f, 20.8f, hr), gold = smooth (15.5f, 18.2f, hr) * (1 - smooth (19.0f, 20.8f, hr));
	float rain = h.evNow == EV_RAIN ? 1 : 0;
	l.sunDir = norm ({ cosf (.95f) * sinf (yaw - 1.0f), sinf (.95f), cosf (.95f) * cosf (yaw - 1.0f) });
	l.sunCol = lerp (v3 { .15f, .17f, .34f }, lerp (v3 { 1.02f, .92f, .78f }, v3 { 1.16f, .62f, .36f }, gold), day) * (1 - .45f * rain);
	l.sky = lerp (v3 { .13f, .125f, .28f }, lerp (v3 { .44f, .48f, .58f }, v3 { .48f, .36f, .48f }, gold), day);
	l.ground = lerp (v3 { .07f, .06f, .12f }, v3 { .27f, .25f, .23f }, day);
	l.night = 1 - day, l.time = time;
	l.glow = (.78f + .16f * l.night + .03f * sinf (time * 7.3f) + .02f * sinf (time * 13.1f)) * (.16f + .84f * power);
	l.indoor = .50f + .10f * l.night + .14f * (1 - power);
	return l;
}

// --- ce qui bouge -----------------------------------------------------------------------------------------------------

void World::burst (v3 p, int n, uint32_t col, float speed, int kind, float size)
{
	static const uint32_t K[6] = { 0xffc62e, 0xe5484d, 0x3fb54a, 0x2f86f0, 0xb06cff, 0xff8fc0 };
	for (int i = 0; i < n && bits.size () < 900; i++) { float a = r.f (0, 6.28f), e = r.f (.2f, 1.3f), v = speed * r.f (.4f, 1); uint32_t c = col ? col : K[r.i (6)]; bits.push_back ({ p, { cosf (a) * cosf (e) * v, sinf (e) * v, sinf (a) * cosf (e) * v }, r.f (.5f, 1.1f), 1.1f, size * r.f (.7f, 1.3f), 0, 5.5f, c, kind }); }
}
void World::puff (v3 p, int n, uint32_t col, float size, float up) { for (int i = 0; i < n && bits.size () < 900; i++) { float a = r.f (0, 6.28f), v = r.f (.2f, .9f); bits.push_back ({ p, { cosf (a) * v, up * r.f (.3f, 1), sinf (a) * v }, r.f (.6f, 1.2f), 1.2f, size * r.f (.7f, 1.2f), size * 1.3f, .2f, col, 0 }); } }

void World::update (Dungeon &h, float dt, float time)
{
	if (dirty || seenRev != h.rev || seenName != h.name || seenOn != slotsOn) paint (h);
	power += ((h.evNow == EV_BLACKOUT ? 0.0f : 1.0f) - power) * std::min (1.0f, dt * 6);
	if ((cartZ += dt * 1.1f) > 48) cartZ = -26;
	auto fire = [&] (v3 p, v3 d, int n, float s) { for (int i = 0; i < n && bits.size () < 900; i++) { static const uint32_t K[4] = { 0xffe070, 0xff9a30, 0xff5a20, 0xffc040 }; float v = r.f (.7f, 1.15f), l = r.f (.45f, .8f); bits.push_back ({ p, v3 { d.x * v + r.f (-.35f, .35f), d.y * v + r.f (-.1f, .35f), d.z * v + r.f (-.35f, .35f) }, l, .8f, s, s * 1.8f, -.6f, K[r.i (4)], 0 }); } };
	if ((spark -= dt) <= 0) {
		spark = .045f;
		for (int s = 0; s < NSLOT; s++) {
			const Room &q = h.room[s]; if (q.def < 0) continue;
			float sx = s < NCOL ? 1.0f : -1.0f;
			if (q.def == RK_FLAMES) for (int i = 0; i < 3; i++) if (q.fx[i].v > .3f) fire (at (Dungeon::loc (s, 2.1f + (float) i, 1.35f), .62f), { 0, .1f, 4.4f }, 2, .16f);
			if (q.def == RK_DRAGON && q.fx[0].v > .3f && !q.cast.empty ()) { v2 p = q.cast[0].b.p, d = Dungeon::loc (s, 1.3f, 3.7f) - p; float l = std::max (.1f, hypotf (d.x, d.y)); fire (at (p + d * (1.25f / l), 1.05f), { d.x / l * 4.0f, -1.0f, d.y / l * 4.0f }, 5, .22f); }
			if (q.def == RK_LAB && r.i (3) == 0) bits.push_back ({ at (Dungeon::loc (s, 3.8f + r.f (-.2f, .2f), 2.6f), .6f), { 0, r.f (.3f, .6f), 0 }, .9f, .9f, .05f + .05f * q.fx[0].v, .06f, 0, q.fx[0].v > .5f ? 0xb070ffu : 0x70e060u, 0 });
			if (q.def == RK_FOUNTAIN && r.i (2)) bits.push_back ({ at (Dungeon::loc (s, 3.5f, 3), .95f), { r.f (-.6f, .6f), 1.3f, r.f (-.6f, .6f) }, .7f, .7f, .05f, 0, 5, 0xa8e0ff, 0 });
			if (q.def == RK_STATUES && q.fx[3].v > .5f && r.i (3) == 0) burst (at (Dungeon::loc (s, 3.65f, 2), 1.1f), 1, 0x90d0ff, 1.2f, 1, .06f);
			if (q.def == RK_CHEST && q.fx[0].v > .5f && r.i (4) == 0) burst (at (Dungeon::loc (s, 3.6f, 2.4f), .6f), 1, 0xffd860, 1.4f, 1, .06f);
			if (q.def == RK_CAMP && r.i (5) == 0) bits.push_back ({ at (Dungeon::loc (s, 3.2f + r.f (-.15f, .15f), 3.2f), .7f), { r.f (-.1f, .1f), .8f, 0 }, 1, 1, .035f, 0, -.2f, 0xffa040, 0 });
			(void) sx;
		}
	}
	for (Bit &b : bits) b.life -= dt, b.v.y -= b.grav * dt, b.p = b.p + b.v * dt, b.p.y = std::max (.03f, b.p.y);
	bits.erase (std::remove_if (bits.begin (), bits.end (), [] (const Bit &b) { return b.life <= 0; }), bits.end ());
	(void) time;
}

bool World::isHigh (int dir, float yaw) const { static const float NX[4] = { 0, 1, 0, -1 }, NZ[4] = { 1, 0, -1, 0 }; return dir >= 0 && NX[dir] * sinf (yaw) + NZ[dir] * cosf (yaw) < -.05f; }

void World::body (const Body &b, float yaw, int var)
{
	if (b.hide || !G.visible (at (b.p, .5f), .8f * b.scale + .3f)) return;
	Inst i = inst (at (b.p, b.y), b.ry, b.scale, G.clipRow (clip (b.clip), b.ct), b.var);
	bool lying = !strncmp (b.clip, "pile", 4) || !strncmp (b.clip, "fall", 4);
	G.add (model (b.model), i); i.b[3] = var >= 0 ? (float) var : 0;
	for (const char *m : b.item) if (m) G.add (model (m), i);
	if (b.hat && !lying) G.add (model (b.hat), i);
	if (b.emo) { float k = std::min (1.0f, b.emoT * 4); G.add (model (b.emo), inst (at (b.p, b.y + (strcmp (b.model, "dragon") ? 1.18f : 2.1f) * b.scale + .10f + .03f * sinf (b.emoT * 5)), yaw, .40f * k)); }
}

void World::draw (Dungeon &h, float time, float yaw)
{
	for (auto &o : scene) if (G.visible ({ o.i.a[0], o.i.a[1], o.i.a[2] }, o.r)) G.add (o.m, o.i);
	bool hi[4]; for (int k = 0; k < 4; k++) hi[k] = !low && isHigh (k, yaw);
	for (auto &w : walls) if (G.visible ({ w.i.a[0], .6f, w.i.a[2] }, 1.5f)) G.add (w.dir < 0 || hi[w.dir] ? w.hi : w.lo, w.i);
	auto lampOf = [&] (int i) { const Room &q = h.room[i]; return q.group > 0 ? "lampbusy" : h.doable (i) ? "lampbad" : "lampok"; };
	for (int i = 0; i < NSLOT; i++) if (h.owned (i) && h.room[i].def >= 0) {
		const Room &q = h.room[i]; v2 c = Dungeon::loc (i, 3, 3);
		G.add (model (lampOf (i)), inst (at ({ (float) (i % NCOL) * 6 + (i < NCOL ? 5.4f : .6f), i < NCOL ? 6.0f : 13.0f }, 1.42f), 0, 1.5f));
		if (!G.visible (at (c, .5f), 4.4f) || i == hidden) continue;
		propsOf (q, time, [&] (const Prop &p) { prop (i, p, h.stone, 0, i == hover ? 30 : 0); });
		const Worker *lead = nullptr; for (const Worker &w : h.staff) if (w.slot == i && w.trade != T_HOST) lead = &w;
		for (size_t k = 0; k < q.cast.size (); k++) { Body b = q.cast[k].b; if (!k && lead && !b.hat && strcmp (b.model, "dragon")) b.hat = "x_crown"; body (b, yaw); }
	}
	for (int k = 0; k < h.cols * 2; k++) if (h.place[k].def >= 0 && G.visible (at ({ (float) k * 3 + 1.5f, 9.5f }), 2.4f)) propsOfPlace (h.place[k].def, time, [&] (const Prop &p) { prop (100 + k, p, 0, 0, hoverPlace == k ? 30 : 0); });
	for (const Chore &c : h.chores) {
		if (!G.visible (at (c.p, .4f), .5f)) continue;
		float bob = .05f * sinf (time * 3 + c.p.x);
		if (c.kind == CH_DIRT) G.add (model ("dirt"), inst (at (c.p, .03f), (float) c.id, 1.3f));
		else if (c.kind == CH_COIN) G.add (model ("i_coin"), inst (at (c.p, .06f + bob), time * 2 + (float) c.id, .32f));
		else if (h.room[c.slot].group <= 0) {
			if (c.kind == CH_TIDY && c.a == 200) G.add (model (c.id & 1 ? "smoke" : "broken"), inst (at (c.p), (float) c.id, .55f));
			float s = .50f * std::min (1.0f, c.age * 5 + .3f); if (signs) G.add (model (CHORE_ICON[c.kind]), inst (at (c.p, .78f + bob), yaw, s));
		}
	}
	for (const Group &g : h.groups) for (const Hero &q : g.h) if (!q.out) { if (hoverBody == g.id) { Body b = q.b; if (!b.emo) b.emo = TYPES[q.type].like[LOOT] > 1.3f ? "i_loot" : "i_heart", b.emoT = 1; body (b, yaw); } else body (q.b, yaw); }
	if (!h.night) for (const Worker &w : h.staff) {
		if ((w.trade == T_ACTOR || w.trade == T_STAR) && w.slot >= 0 && !h.room[w.slot].cast.empty ()) continue;
		body (w.b, yaw);
		if (w.trade == T_SETTER && w.st == 2) G.add (model ("h_wrench"), inst (at (w.b.p), w.b.ry, 1, G.clipRow (clip (w.b.clip), w.b.ct)));
	}
	for (const Patient &q : h.beds) body (q.b, yaw);
	if (h.monsterSlot >= 0) { Inst i = inst (at (h.monster.p, .06f * fabsf (sinf (time * 5))), h.monster.ry, 1.1f + .1f * sinf (h.monster.ct * 20) * (h.monster.dur > 0)); G.add (model ("truemonster"), i); }
	{	// Aldric à son bureau, Thorvald et ses comptes
		static Body a, b; static bool ok; if (!ok) ok = true, a.model = "aldric", a.p = { -3.6f, 7.5f }, a.y = .06f, b.model = "dwarf", b.p = { -5.6f, 10.7f };
		a.clip = "sit", a.ct = time; b.clip = "think", b.ct = time; if (h.star < 2) b.hide = true; else b.hide = false; body (a, yaw), body (b, yaw);
	}
	G.add (model ("cart"), inst (at ({ -12.9f, cartZ }, .60f), -PI / 2, .8f));
	if (h.divertT > 0) for (int k = 0; k < 9; k++) { float t = 2.6f - h.divertT, a = (float) k * .7f + time * 2.2f; G.add (model ("bat"), inst (at ({ -4 + t * 17 + 1.6f * cosf (a) - .7f * (float) k, 9.5f + 7.5f * sinf (a * .7f + (float) k) }, 2.0f + .4f * sinf (a * 2)), PI / 2, 1.7f, (float) k * .1f)); }
	for (const Shot &s : h.shots) { float k = s.t / std::max (.05f, s.dur); v2 p = s.a + (s.b - s.a) * k; float y = lerp (s.y0, s.y1, k) + (s.model && strcmp (s.model, "dart") ? .8f : .15f) * 4 * k * (1 - k); v2 d = s.b - s.a; if (s.model) G.add (model (s.model), inst (at (p, y), atan2f (d.x, d.y) + (strcmp (s.model, "dart") ? k * 9 : 0), 1)); else { uint32_t c = s.col; for (int i = 0; i < 5; i++) { float q = std::max (0.0f, k - .06f * (float) i); v2 e = s.a + (s.b - s.a) * q; G.particle ({ at (e, lerp (s.y0, s.y1, q)), .20f - .03f * (float) i, .95f - .17f * (float) i, (c & 0xff) << 16 | (c & 0xff00) | (c >> 16 & 0xff), i ? 0 : 1 }); } } }
	if (h.evNow == EV_RAIN && G.view.half < 22) for (int i = 0; i < 170 * density; i++) { float x = -14 + hashf (i, 1) * 7, z = -4 + hashf (i, 2) * 30, t = fmodf (time * 1.7f + hashf (i, 3), 1.0f); G.particle ({ at ({ x, z }, 6 * (1 - t)), .035f, .5f, 0xffd4bc, 0 }); }
	for (const Bit &b : bits) { float k = b.life / b.max; uint32_t c = b.col; G.particle ({ b.p, b.size + b.grow * (1 - k), (b.kind == 0 ? .5f : 1.0f) * std::min (1.0f, k * 2), (c & 0xff) << 16 | (c & 0xff00) | (c >> 16 & 0xff), b.kind }); }
}

}
