// stage.cpp -- Grimoire : la scène en 3D (stage.h). Tout ce qui est montré est nommé par les fichiers du jeu.
#include "mimic.h"
#include "stage.h"
#include <math.h>
#include <string.h>
#include <algorithm>

namespace kv { void gfxForget (); }
namespace gr {
using namespace kv;
#define EACH(v, list) for (const Val *v = (list).first (); v; v = v->next)

// i_tint.g : de 0 à 1, où en est l'objet (couvercle, porte, grille, dé…)
static const char *LIMB = R"(
		else if (m >= 30 && m <= 47) {
			float P = i_tint.g, a = 0.0; int ax = 0;
			if (m == 30) a = -P * 1.9;
			else if (m == 32) { ax = 1; a = P * 1.7; }
			else if (m == 35) d.y += P * 1.15;
			else if (m == 39) { float k = 1.0 + 0.16 * sin (t * 11.0 + i_b.z * 40.0) + 0.09 * sin (t * 23.0); d.y *= k; d.xz *= 2.0 - k; }
			else if (m == 46) { float q = (1.0 - P) * (1.0 - P); a = q * 21.0; mat2 s = r2 (q * 13.0); d.xz = s * d.xz; n.xz = s * n.xz; }
			else if (m == 47) { d.x += P * 0.55; ax = 2; a = -P * 0.12; }
			mat2 r = r2 (a);
			if (ax == 0) { d.yz = r * d.yz; n.yz = r * n.yz; }
			else if (ax == 1) { d.xz = r * d.xz; n.xz = r * n.xz; }
			else { d.xy = r * d.xy; n.xy = r * n.xy; }
		}
)";
static const char *FLOORFN = R"(
vec3 slab_ (vec2 w, vec3 a, vec3 b, float n3, float wear)
{
	vec2 q = w; q.x += 0.5 * mod (floor (q.y), 2.0);
	vec2 i = floor (q), g = abs (fract (q) - 0.5);
	float e = max (g.x, g.y);
	return mix (a, b, hash_ (i)) * (0.93 + 0.14 * n3) * (1.0 - 0.34 * smoothstep (0.45, 0.485, e)) * wear;
}
)";
// 14 neige, 15 glace, 16 lave (elle éclaire d'elle-même)
// 9 dalles (vr : la pierre), 10 chemin de terre fondu dans l'herbe (mask : où il continue, E S O N), 11 parquet, 12 rien, 13 terre sombre
static const char *FLOOR = R"(
	if (kind >= 9 && kind <= 16) {
		if (kind == 9) {
			vec3 a = vr == 1 ? vec3 (0.42, 0.40, 0.36) : vr == 2 ? vec3 (0.27, 0.25, 0.36) : vr == 3 ? vec3 (0.34, 0.40, 0.36) : vec3 (0.33, 0.32, 0.36);
			c = slab_ (w, a, a * 1.18, n3, 0.92 + 0.12 * n1); spec = 0.10;
			if (vr == 3) c = mix (c, vec3 (0.25, 0.36, 0.20), 0.6 * smoothstep (0.50, 0.66, n2));
		}
		else if (kind == 10) {
			float e = 9.0;
			if (vr == 1) c = mix (vec3 (0.56, 0.64, 0.78), vec3 (0.78, 0.81, 0.87), smoothstep (0.25, 0.62, n1 * 0.6 + n2 * 0.4));	// (dans la neige)
			if ((mask & 1) == 0) e = min (e, 1.0 - f.x);
			if ((mask & 2) == 0) e = min (e, 1.0 - f.y);
			if ((mask & 4) == 0) e = min (e, f.x);
			if ((mask & 8) == 0) e = min (e, f.y);
			if ((mask & 3) == 0) e = min (e, 0.62 - length (max (f - 0.38, 0.0)));
			if ((mask & 9) == 0) e = min (e, 0.62 - length (max (vec2 (f.x - 0.38, 0.62 - f.y), 0.0)));
			if ((mask & 6) == 0) e = min (e, 0.62 - length (max (vec2 (0.62 - f.x, f.y - 0.38), 0.0)));
			if ((mask & 12) == 0) e = min (e, 0.62 - length (max (0.62 - f, 0.0)));
			vec3 p = mix (vec3 (0.47, 0.35, 0.22), vec3 (0.56, 0.44, 0.29), n2) * (0.88 + 0.22 * n3);
			vec2 q = w * 3.5; if (hash_ (floor (q)) > 0.88) p = mix (p, vec3 (0.58, 0.54, 0.48), 1.0 - smoothstep (0.18, 0.30, length (fract (q) - 0.5)));
			float k = smoothstep (0.02, 0.16, e + (n3 - 0.5) * 0.22);
			c = mix (c * mix (1.0, 0.86, smoothstep (-0.05, 0.06, e)), p, k);
		}
		else if (kind == 11) { float col = floor (w.y * 3.0), y = w.x * 0.5 + hash_ (vec2 (col, 2.0)) * 3.0; c = mix (vec3 (0.42, 0.26, 0.14), vec3 (0.52, 0.34, 0.19), hash_ (vec2 (col, floor (y)))) * (0.90 + 0.16 * n3); c *= 1.0 - 0.4 * max (smoothstep (0.45, 0.485, abs (fract (w.y * 3.0) - 0.5)), smoothstep (0.49, 0.497, abs (fract (y) - 0.5))); }
		else if (kind == 14) { float h = n1 * 0.6 + n2 * 0.4; c = mix (vec3 (0.56, 0.64, 0.78), vec3 (0.78, 0.81, 0.87), smoothstep (0.25, 0.62, h)) * (0.96 + 0.06 * n3); }
		else if (kind == 15) { float v = abs (n2 - 0.5) * abs (n1 - 0.48); c = mix (vec3 (0.42, 0.63, 0.78), vec3 (0.66, 0.84, 0.93), n1) * (0.94 + 0.10 * n3); c = mix (vec3 (0.90, 0.97, 1.0), c, smoothstep (0.0, 0.006, v)); spec = 0.45; }
		else if (kind == 16) { float a = texture (u_noise, w * 0.10 + vec2 (u_time * 0.010, u_time * 0.006)).r, b = texture (u_noise, w * 0.27 - vec2 (u_time * 0.012, -u_time * 0.009)).r; float k = smoothstep (0.30, 0.72, a * 0.65 + b * 0.35); c = mix (vec3 (0.16, 0.05, 0.05), mix (vec3 (0.95, 0.22, 0.04), vec3 (1.0, 0.78, 0.22), smoothstep (0.35, 0.95, k)), smoothstep (0.12, 0.42, k)); }
		else if (kind == 12) c = vec3 (0.045, 0.04, 0.06);
		else c = mix (vec3 (0.22, 0.18, 0.16), vec3 (0.31, 0.25, 0.21), n2) * (0.85 + 0.28 * n3);
		vr = 0;
	}
)";
static std::map<std::string, int> g_models, g_clips;	// (gardés par nom ; vidés quand un autre jeu s'ouvre)
void stageHooks () { gfxLimb = LIMB, gfxFloor = FLOOR, gfxFloorFn = FLOORFN, g_models.clear (), g_clips.clear (), gfxForget (); }

static int kindOf (const std::string &g)
{
	static const struct { const char *n; int k; } K[] = { { "grass", 0 }, { "paving", 2 }, { "field", 3 }, { "dirt", 4 }, { "lawn", 6 }, { "planks", 8 }, { "slabs", 9 }, { "path", 10 }, { "wood", 11 }, { "void", 12 }, { "earth", 13 }, { "snow", 14 }, { "ice", 15 }, { "lava", 16 }, { "water", 0 } };
	for (auto &k : K) if (g == k.n) return k.k;
	return 0;
}
static float hash (int x, int y, int k) { uint32_t h = (uint32_t) x * 73856093u ^ (uint32_t) y * 19349663u ^ (uint32_t) k * 83492791u; h = (h ^ h >> 13) * 1274126177u; return (float) ((h ^ h >> 16) & 0xffff) / 65536; }
static v3 vec (const Val &v, v3 d = { 0, 0, 0 }) { return v.isArr () ? v3 { (float) v[0].asDouble (), (float) v[1].asDouble (), (float) v[2].asDouble () } : d; }
int model (const std::string &n) { auto i = g_models.find (n); return i != g_models.end () ? i->second : g_models[n] = G.model (n.c_str ()); }
static int clip (const std::string &n) { auto i = g_clips.find (n); return i != g_clips.end () ? i->second : g_clips[n] = G.clip (n.c_str ()); }
static float lenOf (int c) { return c < 0 ? 0 : (float) G.clips[(size_t) c].count / std::max (1.0f, G.clips[(size_t) c].fps); }

float Stage::height (Cell c) const
{
	const Area *a = w->area ();
	if (!a || c.x < 0 || c.y < 0 || c.x >= a->w () || c.y >= a->h ()) return 0;
	const Val *l = a->legend (a->tiles[(size_t) (c.y * a->w () + c.x)].ch, (*w->game)["legend"]);
	return l ? (float) (*l)["y"].asDouble () : 0;
}

// le sol, le décor et les lampes d'une zone
void Stage::buildArea ()
{
	const Area &a = *w->area ();
	const Val &common = (*w->game)["legend"];
	constexpr int FW = MAPW * FINE, FH = MAPH * FINE;
	std::vector<uint8_t> cells ((size_t) (MAPW * MAPH * 4)), fine ((size_t) (FW * FH * 4)), lights ((size_t) (FW * FH * 4));
	std::vector<float> d ((size_t) (FW * FH), 99);
	props.clear (), lamps.clear ();
	int outside = kindOf ((**a.j)["outside"].asStr ("grass"));
	std::vector<std::string> g ((size_t) (MAPW * MAPH));
	auto at = [&] (int x, int y) -> std::string & { return g[(size_t) (y * MAPW + x)]; };
	auto put = [&] (const char *n, v3 p, float ry, float s, int var) {
		int m = model (n);
		if (m < 0) return;
		const ModelInfo &q = G.models[(size_t) m];
		props.push_back ({ m, inst (p, ry, s, hash ((int) (p.x * 7), (int) (p.z * 7), 5), var), std::max (std::max (q.hi.x - q.lo.x, q.hi.z - q.lo.z), q.hi.y) * s });
	};
	auto lamp = [&] (const Val &l, float x, float z) { if (l.isArr ()) lamps.push_back ({ x, z, (float) l[3].asDouble (3), vec (l) }); };
	const char *border = (**a.j)["border"].asStr ("");	// ce qui entoure les scènes (la vue déborde un peu)
	auto blocked = [&] (int x, int y) { return a.sceneAt ({ x, y }).empty () || a.tiles[(size_t) (y * a.w () + x)].block; };
	for (int y = -3; y < a.h () + 3; y++) for (int x = -3; x < a.w () + 3; x++) {
		bool in = !a.sceneAt ({ x, y }).empty ();
		if (!in) {	// (au bord d'une scène seulement)
			bool near = false;
			for (int j = -3; j <= 3 && !near; j++) for (int i = -3; i <= 3 && !near; i++) near = !a.sceneAt ({ x + i, y + j }).empty ();
			if (!*border || !near) continue;
		}
		const Tile t = in ? a.tiles[(size_t) (y * a.w () + x)] : Tile { *border, true };
		const Val *l = a.legend (t.ch, common);
		if (!l) continue;
		int mx = OX + x, my = OZ + y;
		at (mx, my) = (*l)["ground"].asStr ("grass");
		cells[(size_t) (my * MAPW + mx) * 4 + 2] = (uint8_t) (*l)["variant"].asInt ();
		float wx = (float) mx + .5f, wz = (float) my + .5f;
		const Val &m = (*l)["model"];
		float j = (float) (*l)["jitter"].asDouble (0), s = (float) (*l)["scale"].asDouble (1);
		std::string pick = m.isArr () ? m[(int) (hash (x + 9, y + 9, 1) * (float) m.size ())].asStr () : m.asStr ();
		if (!pick.empty ()) put (pick.c_str (), { wx + (hash (x, y, 2) - .5f) * j, (float) (*l)["my"].asDouble () - (!blocked (x, y - 1) ? (float) (*l)["cut"].asDouble () : 0), wz + (hash (x, y, 3) - .5f) * j }, (*l)["turn"].isNum () ? (float) (*l)["turn"].asDouble () : j > 0 ? hash (x, y, 4) * 6.28f : 0, s * (j > 0 ? .9f + .25f * hash (x, y, 6) : 1), 0);
		lamp ((*l)["light"], wx, wz);
		if (pick.empty () && !t.block) EACH (q, (*w->game)["scatter"][at (mx, my).c_str ()]) {	// l'herbe, les fleurs, les cailloux
			int k = (int) (q - (*w->game)["scatter"].first ());
			(void) k;
			if (hash (x * 3 + 1, y * 5 + 2, (int) (*q)[0].slen_ + (int) (*q)[0].asStr ()[0]) < (float) (*q)[1].asDouble ()) put ((*q)[0].asStr (), { wx + (hash (x, y, 7) - .5f) * .7f, 0, wz + (hash (x, y, 8) - .5f) * .7f }, hash (x, y, 9) * 6.28f, .8f + .4f * hash (x, y, 10), 0);
		}
		if (t.block && !pick.empty ()) for (int q = -3; q < 7; q++) for (int r = -3; r < 7; r++) {	// l'ombre au pied
			float dx = ((float) r + .5f) / FINE - .5f, dy = ((float) q + .5f) / FINE - .5f, k = 1 - (std::max (fabsf (dx), fabsf (dy)) - .35f) / .55f;
			uint8_t &v = fine[(size_t) ((my * FINE + q) * FW + mx * FINE + r) * 4 + 1];
			v = std::max (v, (uint8_t) (clampf (k, 0, 1) * 110));
		}
	}
	EACH (s, (**a.j)["scenes"]) {
		Cell o;
		if (!a.origin (s->key, o)) continue;
		EACH (p, (*s)["props"]) {
			float x = (float) (OX + o.x) + (float) (*p)["at"][0].asDouble (), z = (float) (OZ + o.y) + (float) (*p)["at"][1].asDouble ();
			put ((*p)["model"].asStr (), { x, (float) (*p)["y"].asDouble (), z }, (float) (*p)["turn"].asDouble (), (float) (*p)["scale"].asDouble (1), (*p)["variant"].asInt ());
			lamp ((*p)["light"], x, z);
		}
		EACH (p, (*s)["objects"]) if (!(*p)["hidden"].asBool ()) lamp ((*p)["light"], (float) (OX + o.x + (*p)["at"][0].asInt ()) + .5f, (float) (OZ + o.y + (*p)["at"][1].asInt ()) + .5f);
	}
	for (int y = 0; y < MAPH; y++) for (int x = 0; x < MAPW; x++) {
		uint8_t *c = &cells[(size_t) (y * MAPW + x) * 4];
		const std::string &n = at (x, y);
		c[0] = (uint8_t) (n.empty () ? outside : kindOf (n));
		if (n == "path") { auto same = [&] (int i, int j) { return i < 0 || j < 0 || i >= MAPW || j >= MAPH || at (i, j) == "path" || at (i, j) == "planks" || at (i, j) == "paving" || at (i, j) == "slabs"; }; c[1] = (uint8_t) (same (x + 1, y) | same (x, y + 1) << 1 | same (x - 1, y) << 2 | same (x, y - 1) << 3); for (int j = -1; j < 2; j++) for (int i = -1; i < 2; i++) if (x + i >= 0 && y + j >= 0 && x + i < MAPW && y + j < MAPH && at (x + i, y + j) == "snow") c[2] = 1; }
	}
	// la distance au rivage, signée, adoucie : des berges rondes sur une carte de cases
	std::vector<float> wet ((size_t) (FW * FH)), tmp (wet.size ());
	for (int y = 0; y < FH; y++) for (int x = 0; x < FW; x++) wet[(size_t) (y * FW + x)] = at (x / FINE, y / FINE) == "water" ? 1.0f : 0.0f;
	for (int pass = 0; pass < 3; pass++) for (int dir = 0; dir < 2; dir++) {
		for (int y = 0; y < FH; y++) for (int x = 0; x < FW; x++) { float s = 0; for (int k = -2; k <= 2; k++) { int i = std::clamp (x + (dir ? 0 : k), 0, FW - 1), j = std::clamp (y + (dir ? k : 0), 0, FH - 1); s += wet[(size_t) (j * FW + i)]; } tmp[(size_t) (y * FW + x)] = s / 5; }
		wet.swap (tmp);
	}
	std::vector<float> e (d);
	for (size_t i = 0; i < wet.size (); i++) (wet[i] > .5f ? e : d)[i] = 99, (wet[i] > .5f ? d : e)[i] = 0;	// d : jusqu'à l'eau ; e : jusqu'à la terre
	auto chamfer = [&] (std::vector<float> &q) {
		auto rel = [&] (int x, int y, int i, int j, float c) { if (i >= 0 && j >= 0 && i < FW && j < FH) q[(size_t) (y * FW + x)] = std::min (q[(size_t) (y * FW + x)], q[(size_t) (j * FW + i)] + c); };
		for (int y = 0; y < FH; y++) for (int x = 0; x < FW; x++) rel (x, y, x - 1, y, 1), rel (x, y, x, y - 1, 1), rel (x, y, x - 1, y - 1, 1.41f), rel (x, y, x + 1, y - 1, 1.41f);
		for (int y = FH - 1; y >= 0; y--) for (int x = FW - 1; x >= 0; x--) rel (x, y, x + 1, y, 1), rel (x, y, x, y + 1, 1), rel (x, y, x + 1, y + 1, 1.41f), rel (x, y, x - 1, y + 1, 1.41f);
	};
	chamfer (d), chamfer (e);
	bool dark = (*w->game)["lights"][light.c_str ()]["indoor"].asDouble () > 0;
	for (size_t i = 0; i < d.size (); i++) {
		float sh = d[i] > 0 ? .45f + d[i] / FINE * .9f : .45f - e[i] / FINE;	// (la terre se creuse sous 0,45 : le bord de l'eau tombe au bord de la case)
		fine[i * 4] = (uint8_t) clampf ((sh / 8 + .5f) * 255 + .5f, 0, 255);
		if (dark) lights[i * 4 + 3] = 255;
	}
	for (auto &l : lamps) for (int y = std::max (0, (int) ((l.z - l.r) * FINE)); y < std::min ((float) FH, (l.z + l.r) * FINE); y++) for (int x = std::max (0, (int) ((l.x - l.r) * FINE)); x < std::min ((float) FW, (l.x + l.r) * FINE); x++) {
		float dx = ((float) x + .5f) / FINE - l.x, dz = ((float) y + .5f) / FINE - l.z, k = 1 - sqrtf (dx * dx + dz * dz) / l.r;
		if (k <= 0) continue;
		k = k * k * (3 - 2 * k);
		uint8_t *p = &lights[(size_t) (y * FW + x) * 4];
		float c[3] = { l.c.x, l.c.y, l.c.z };
		for (int q = 0; q < 3; q++) { float o = p[q] / 255.0f, b = c[q] * k; p[q] = (uint8_t) (255 * std::min (1.0f, sqrtf (o * o + b * b))); }
	}
	G.setCells (cells.data ()), G.setFine (fine.data ()), G.setLights (lights.data ());
}

Light Stage::preset (const std::string &n) const
{
	const Val &l = (*w->game)["lights"][n.c_str ()];
	Light o;
	if (!l.isObj ()) return o;
	o.sunDir = vec (l["dir"], o.sunDir), o.sunCol = vec (l["sun"], o.sunCol), o.sky = vec (l["sky"], o.sky), o.ground = vec (l["ground"], o.ground);
	o.night = (float) l["night"].asDouble (), o.glow = (float) l["glow"].asDouble (o.night), o.indoor = (float) l["indoor"].asDouble ();
	return o;
}

bool Stage::cellAt (float x, float y, Cell &c) const	// la case sous un point de l'image
{
	const Area *a = w->area ();
	Cell o;
	if (!a || !a->origin (w->sceneId, o)) return false;
	float best = 1e9f;
	v2 q0 = G.project (pos (o)), q1 = G.project (pos ({ o.x + 1, o.y }));
	for (int i = 0; i < a->sh; i++) for (int j = 0; j < a->sw; j++) { Cell k { o.x + j, o.y + i }; v2 q = G.project (pos (k)); float d = hypotf (q.x - x, q.y - y); if (d < best) best = d, c = { j, i }; }
	return best < fabsf (q1.x - q0.x) * .75f;
}

int Stage::clipOf (const Vis &v, const std::string &n) { int c = clip (v.model + "_" + n); return c >= 0 ? c : clip (n); }
static bool bones (const Actor &a) { return a.model.compare (0, 8, "skeleton") == 0; }

// --- les personnages --------------------------------------------------------------------------------------------------

void Stage::rest (Vis &v, const Actor &a) { v.base = a.dead ? (clip ("fall0") >= 0 && bones (a) ? "pile0" : "lie") : a.down ? "lie" : combat && a.side != "neutral" ? "ready" : "idle"; if (clipOf (v, v.base) < 0) v.base = "idle"; }
Vis &Stage::make (const Actor &a)
{
	Vis &v = vis[a.id];
	v.model = a.model, v.held = a.held, v.p = pos (a.at), v.p.y = height (a.at), v.face = v.want = a.face, v.hp = (float) a.hp, v.hpMax = (float) a.hpMax, v.t = hash ((int) a.id.size (), a.id[0], 3) * 5, v.shown = !a.hidden, v.path.clear (), v.once.clear ();
	{ int m = model (a.model); v.tall = a.big && m >= 0 ? G.models[(size_t) m].hi.y * .9f : 1.35f; }
	if (a.kind == "hero") v.weapon = a.weapon, v.bag = w->bag (a), v.quest = w->bag (a, true);
	rest (v, a);
	return v;
}
void Stage::reset ()
{
	vis.clear (), pops.clear (), sparks.clear (), choices.clear (), order.clear (), opening.clear (), showing.clear (), props.clear ();
	cur = Cur (), sub = Subtitle (), dice = DiceShow (), combat = ended = false, turnOf.clear (), endText.clear (), toastAt = bannerAt = -99, shownArea.clear (), camScene.clear (), lightT = 1, shake = 0;
}

void Stage::aim (bool snap)
{
	const Area *a = w->area ();
	Vis *l = nullptr;
	for (auto &h : w->actors) if (h.kind == "hero" && (!l || !l->path.empty ()) && !h.dead) { Vis *v = of (h.id); if (v && (!l || !v->path.empty ())) l = v; if (l && !l->path.empty ()) break; }
	std::string s = camScene;
	if (l && !snap) { std::string n = a->sceneAt ({ (int) floorf (l->p.x) - OX, (int) floorf (l->p.z) - OZ }); if (!n.empty ()) s = n; }
	if (snap || s.empty ()) s = w->sceneId;
	Cell o;
	if (!a->origin (s, o)) return;
	v3 c { (float) (OX + o.x) + (float) a->sw / 2, 0, (float) (OZ + o.y) + (float) a->sh / 2 };
	if (snap) { cam = camFrom = camTo = c, camT = 1, camScene = s; return; }
	if (s != camScene) camScene = s, camFrom = cam, camTo = c, camT = 0;
}

void Stage::burst (const std::string &fx, v3 p, float k)
{
	effect = fx;
	const Val &e = (*w->game)["effects"][fx.c_str ()];
	if (!e.isObj ()) return;
	if (e["sound"].isStr ()) sounds.push_back (e["sound"].asStr ());
	shake = std::max (shake, (float) e["shake"].asDouble ());
	int n = (int) ((float) e["count"].asInt (24) * k);
	v3 c = vec (e["color"], { 1, .8f, .4f });
	float rad = (float) e["radius"].asDouble (.5), up = (float) e["rise"].asDouble (1), sp = (float) e["spread"].asDouble (1), life = (float) e["life"].asDouble (.9), size = (float) e["size"].asDouble (.14), grav = (float) e["gravity"].asDouble ();
	static int seq;
	for (int i = 0; i < n; i++) {
		seq++;
		float a = hash (seq, i, 1) * 6.283f, r = sqrtf (hash (seq, i, 2)), v = .5f + hash (seq, i, 3), b = .8f + .4f * hash (seq, i, 4);
		uint32_t q = (uint32_t) (clampf (c.x * b, 0, 1) * 255) | (uint32_t) (clampf (c.y * b, 0, 1) * 255) << 8 | (uint32_t) (clampf (c.z * b, 0, 1) * 255) << 16;
		sparks.push_back ({ { p.x + cosf (a) * r * rad, p.y + .2f + hash (seq, i, 5) * .7f, p.z + sinf (a) * r * rad }, { cosf (a) * sp * v, up * v, sinf (a) * sp * v }, life * v, life * v, size * (.6f + .8f * hash (seq, i, 6)), q, e["kind"].asInt (), grav });
	}
}

// --- les événements ---------------------------------------------------------------------------------------------------

void Stage::begin (Ev &e)
{
	cur.on = true, cur.t = 0, cur.len = 0, cur.hit = false;
	Vis *v = of (e.who), *t = of (e.to);
	Actor *a = w->actor (e.who);
	switch (e.k) {
	case E_SAY: {
		Actor *n = e.who.empty () ? nullptr : a;
		sub = { n ? n->name : "", e.text, n != nullptr, time };
		if (e.voice) speech::play (e.voice);
		cur.len = std::max (1.4f, (float) e.text.size () / 15);	// (le temps de lire, sans voix)
		if (v && v->shown) { play (*v, clipOf (*v, "talk") >= 0 ? "talk" : "idle"); if (Vis *h = w->heroes ().empty () ? nullptr : of ((w->hero (w->speaker) ? w->hero (w->speaker) : w->heroes ()[0])->id)) v->want = atan2f (h->p.x - v->p.x, h->p.z - v->p.z); }
		break;
	}
	case E_AREA:
		vis.clear (), sparks.clear (), opening.clear (), showing.clear ();
		light = e.extra, lightT = 1;
		for (auto &q : w->actors) if (q.area == w->areaId) make (q);
		for (auto &o : w->objects) if (o.area == w->areaId) opening[o.id] = o.open, showing[o.id] = !o.hidden && !o.gone;
		for (auto &z : w->zones) if (z.area == w->areaId) showing[z.id] = !z.hidden;
		shownArea = w->areaId, buildArea (), aim (true);
		banner = e.text, bannerAt = time, cur.len = .5f;
		break;
	case E_SCENE: banner = e.text, bannerAt = time, cur.len = .3f; break;
	case E_WALK:
		for (auto &k : e.walks) if (Vis *q = of (k.who)) { q->path = k.path, q->step = 0; if (k.path.size () < 2) { q->p = pos (k.path[0]), q->path.clear (); } }
		break;
	case E_SPAWN:
		if (a) { Vis &q = make (*a); q.p = pos (e.at), q.p.y = height (e.at), q.shown = true, q.alpha = 0; if (bones (*a) && clip ("rise0") >= 0) play (q, "rise0"), q.alpha = 1; if (!e.extra.empty ()) burst (e.extra, q.p); sounds.push_back ("spawn"); }
		cur.len = .7f;
		break;
	case E_REMOVE: if (v) { v->shown = false; if (!e.extra.empty ()) burst (e.extra, v->p); } cur.len = .3f; break;
	case E_ANIM:
		if (v) { if (a) v->held = a->held; play (*v, e.text); if (t && t != v) v->want = atan2f (t->p.x - v->p.x, t->p.z - v->p.z); }
		if (e.text == "cast") sounds.push_back ("cast");
		cur.len = e.text == "cast" ? .9f : .5f;
		break;
	case E_DICE:
		dice = { a && !e.who.empty () ? a->name : "", e.text, e.extra, e.dice, e.a, e.b, e.c, e.ok, true, false, false, time };
		sounds.push_back ("dice"), cur.len = 2.4f;
		break;
	case E_ATTACK:
		dice = { a ? a->name : "", e.text, "", e.dice, e.a, e.b, e.c, e.ok, true, true, e.crit, time };
		if (v && t) v->want = atan2f (t->p.x - v->p.x, t->p.z - v->p.z), t->want = v->want + PI;
		sounds.push_back ("dice"), cur.len = 1.9f;
		break;
	case E_HP:
		if (v) {
			v->hpAt = time, v->hp = (float) e.b, v->hpMax = (float) e.c;
			if (e.a) pops.push_back ({ str ("%+d", e.a), { v->p.x, v->p.y + v->tall, v->p.z }, e.a < 0 ? 0xff6a5cu : 0x7fe08au, time, 30 });
			if (e.a < 0) v->flash = 1, sounds.push_back (a && a->kind == "hero" ? "hurt" : "hit"); else if (e.a > 0) sounds.push_back ("heal"), burst ("heal", v->p);
			if (e.a < 0 && e.b > 0) play (*v, "hit");
		}
		cur.len = .55f;
		break;
	case E_DOWN:
		if (v && a) {
			Actor q = *a;
			q.dead = e.a == 2, q.down = e.a == 1, rest (*v, q);
			play (*v, e.a == 0 ? "getup" : v->base == "pile0" ? "fall0" : "ko"), sounds.push_back (e.a == 0 ? "heal" : "fall");
		}
		cur.len = .9f;
		break;
	case E_OPEN: { sounds.push_back (e.a ? "open" : "close"); cur.len = .7f; break; }
	case E_SHOW: cur.len = .3f; break;
	case E_REVEAL: sounds.push_back ("secret"), cur.len = .6f; break;
	case E_FX: burst (e.text, { pos (e.at).x, height (e.at), pos (e.at).z }), cur.len = .45f; break;
	case E_SOUND: sounds.push_back (e.text); break;
	case E_GIVE: if (v && a) { bool q = (*w->rules)["items"][e.extra.c_str ()]["quest"].asBool (); auto &l = q ? v->quest : v->bag; auto i = std::find_if (l.begin (), l.end (), [&] (const World::Slot &s) { return s.id == e.extra; }); if (i == l.end ()) l.push_back ({ e.extra, 1 }); else i->n++; v->got = e.extra, v->gotAt = time; }
		toast = (a ? a->name : "") + " : " + e.text, toastAt = time, sounds.push_back ("item"); if (v) burst ("item", v->p), play (*v, "pick"); cur.len = .6f; break;
	case E_TOAST: toast = e.text, toastAt = time; break;
	case E_CHOICES: choices = e.list; break;
	case E_COMBAT:
		combat = e.a > 0, order = e.list;
		if (e.a >= 0) banner = e.a ? "Combat !" : "Victoire", bannerAt = time, sounds.push_back (e.a ? "combat" : "victory"), cur.len = 1.1f;	// (-1 : le groupe a fui ou a été sauvé)
		if (!combat) turnOf.clear ();
		for (auto &q : w->actors) if (Vis *x = of (q.id)) if (!q.dead && !q.down) { rest (*x, q); if (!e.a && q.kind == "hero") play (*x, "cheer"); }
		break;
	case E_FACE: if (v) v->want = atan2f ((float) (e.at.x - (a ? a->at.x : e.at.x)), (float) (e.at.y - (a ? a->at.y : e.at.y))); break;
	case E_VOTE: toast = str ("%s : %d oui, %d non", e.ok ? "Adopté" : "Rejeté", e.a, e.b), toastAt = time, choices.clear (), sounds.push_back (e.ok ? "quest" : "locked"), cur.len = .8f; break;
	case E_TURN: turnOf = e.who, cur.len = .35f; break;
	case E_LIGHT: { bool in = (*w->game)["lights"][light.c_str ()]["indoor"].asDouble () > 0, out = (*w->game)["lights"][e.text.c_str ()]["indoor"].asDouble () > 0; lightFrom = light, light = e.text, lightT = 0; if (in != out) buildArea (); cur.len = .4f; break; }
	case E_QUEST: toast = (e.ok ? "Accompli : " : "Objectif : ") + e.text, toastAt = time, quest = true, sounds.push_back (e.ok ? "victory" : "quest"), cur.len = .4f; break;
	case E_END: ended = true, endText = e.extra, sounds.push_back (e.text == "defeat" ? "defeat" : "victory"), cur.len = .5f; break;
	default: break;
	}
}

void Stage::apply (const Ev &e)	// au milieu d'une attaque ou d'un sort : le coup porte
{
	Vis *v = of (e.who), *t = of (e.to);
	if (!v) return;
	if (e.k == E_ATTACK) {
		play (*v, e.ranged ? "throw" : hash ((int) time, 3, 1) < .5f ? "swing" : "slash");
		sounds.push_back (e.ranged ? "shoot" : "swing");
		if (e.ranged && t) for (int i = 0; i < 9; i++) { float k = (float) i / 9; v3 p = v->p + (t->p - v->p) * k; sparks.push_back ({ { p.x, .8f, p.z }, { 0, 0, 0 }, .15f + k * .25f, .15f + k * .25f, .09f, 0xc8e8ffu, 0, 0 }); }
		if (!e.ok) { if (t) pops.push_back ({ "Raté", { t->p.x, t->p.y + t->tall, t->p.z }, 0xd8dcecu, time, 22 }); if (t && t->base != "lie") play (*t, "block"); }
		else if (e.crit && t) pops.push_back ({ "Critique !", { t->p.x, t->p.y + t->tall + .35f, t->p.z }, 0xffd45cu, time, 28 }), shake = .5f;
		if (e.ok && t) burst (e.extra.empty () ? "impact" : e.extra, t->p, .8f);
	} else if (e.k == E_ANIM && e.a == 1 && t) {
		for (int i = 0; i < 12; i++) { float k = (float) i / 12; v3 p = v->p + (t->p - v->p) * k; sparks.push_back ({ { p.x, .9f, p.z }, { 0, .2f, 0 }, .15f + k * .35f, .15f + k * .35f, .13f, 0xffc0a0u, 1, 0 }); }
		burst (e.extra, t->p);
	}
}

void Stage::skip ()
{
	if (cur.on && cur.e.voice) speech::drop (cur.e.voice);
	cur.t = 1e9f;
	for (auto &v : vis) if (!v.second.path.empty ()) v.second.p = pos (v.second.path.back ()), v.second.path.clear ();
}

void Stage::update (float dt, float now, bool hurry)
{
	time = now;
	if (!busy ()) for (auto &a : w->actors) if (a.kind == "hero") if (Vis *v = of (a.id)) v->weapon = a.weapon, v->bag = w->bag (a), v->quest = w->bag (a, true);
	// la voix : demandée dès que la réplique est écrite, pour qu'elle soit prête à son tour
	for (auto &e : w->ev) if (e.k == E_SAY && !e.voice) {
		std::string v, as;
		bool woman = false;
		if (Actor *a = e.who.empty () ? nullptr : w->actor (e.who)) { if (cfg->mimic) as = w->mimicOf (*a); else v = a->voice; }
		if (const Mimicry *m = cfg->mimic == 2 ? mimicry (as) : nullptr) if (m->wpitch > 0) woman = true, v = cfg->woman;
		if (v.empty () && (e.who.empty () || cfg->mimic)) v = cfg->narrator;
		if (v.empty ()) v = (*w->game)["voice"].asStr ("fr_marie");
		int id = speech::say (e.text, v.find ("{}") != std::string::npos ? replaceAll (v, "{}", e.extra) : std::count (v.begin (), v.end (), '_') < 2 && !isdigit ((unsigned char) v.back ()) ? v + "_" + e.extra : v, as, woman);
		e.voice = id ? id : -1;
	}
	for (auto &e : w->ev) if (e.voice < 0) e.voice = 0, e.b = 1;	// (pas de voix)
	if (cur.on) {
		cur.t += dt * (hurry ? 3 : 1);
		Ev &e = cur.e;
		bool done;
		if (e.k == E_SAY && e.voice) {
			speech::State s = speech::state (e.voice);
			if (s == speech::FAILED) done = cur.t > cur.len;
			else if (s == speech::DONE) done = true;
			else { done = cur.t > 45; if (s == speech::WAITING) sub.t0 = time; }	// (une synthèse qui n'arrive jamais n'arrête pas la partie)
			if (done) speech::drop (e.voice);
		} else done = cur.t > cur.len;
		if (e.k == E_WALK) done = true;
		if ((e.k == E_ATTACK || e.k == E_ANIM) && !cur.hit && cur.t > (e.k == E_ATTACK ? 1.35f : .45f)) cur.hit = true, apply (e);
		if (done) {
			if (e.k == E_SAY) { if (Vis *v = of (e.who)) if (v->once == "talk") v->once.clear (); }
			cur.on = false;
		}
	}
	for (int guard = 0; !cur.on && !w->ev.empty () && guard < 50; guard++) {
		if (walking () && w->ev.front ().k != E_SAY) break;	// (on peut raconter en marchant)
		cur.e = w->ev.front (), w->ev.pop_front ();
		begin (cur.e);
		if (cur.len <= 0 && cur.e.k != E_SAY) cur.on = false;
	}
	if (!cur.on && w->ev.empty () && time - sub.t0 > 2 && speech::level () < .01f) sub.npc = false;
	std::string e = speech::error ();
	if (!e.empty ()) voiceError = e;
	if (dice.on && time - dice.t0 > (dice.attack ? 2.0f : 2.6f)) dice.on = false;

	bool stepped = false;
	for (auto &k : vis) {
		Vis &v = k.second;
		if (!v.path.empty ()) {
			v.step += dt * (hurry ? 9.0f : 3.4f);
			size_t i = std::min ((size_t) v.step, v.path.size () - 1);
			v3 a = pos (v.path[i]), b = i + 1 < v.path.size () ? pos (v.path[i + 1]) : a;
			float f = v.step - (float) (size_t) v.step, ya = height (v.path[i]), yb = i + 1 < v.path.size () ? height (v.path[i + 1]) : ya;
			if (i + 1 >= v.path.size ()) v.p = { a.x, ya, a.z }, v.path.clear ();
			else v.p = { kv::lerp (a.x, b.x, f), kv::lerp (ya, yb, f), kv::lerp (a.z, b.z, f) }, v.want = atan2f (b.x - a.x, b.z - a.z), stepped |= fmodf (v.step, .5f) < dt * 3.4f;
		} else if (Actor *a = w->actor (k.first)) if (w->ev.empty () && !cur.on) v.want = v.once.empty () && a->kind == "hero" && !combat ? v.want : v.want;
		float d = remainderf (v.want - v.face, 2 * PI);
		v.face += d * std::min (1.0f, dt * 11), v.t += dt, v.alpha = std::min (1.0f, v.alpha + dt * 2.5f), v.flash = std::max (0.0f, v.flash - dt * 3);
		if (!v.once.empty ()) { float l = lenOf (clipOf (v, v.once)); if (l <= 0 || time - v.once0 > (v.once == "talk" ? 60 : l)) v.once.clear (), v.t = 0; }
	}
	if (stepped && ++walked % 2) sounds.push_back ("step");
	for (auto &o : w->objects) if (o.area == shownArea) {	// (l'état du monde a de l'avance : les objets suivent quand la file est passée)
		bool wait = false;
		for (auto &q : w->ev) wait |= (q.k == E_OPEN || q.k == E_SHOW) && q.who == o.id;
		if (wait) continue;
		float &p = opening[o.id], &s = showing[o.id], tp = o.open, ts = !o.hidden && !o.gone;
		p += clampf (tp - p, -dt * 1.8f, dt * 1.8f), s += clampf (ts - s, -dt * 2.5f, dt * 2.5f);
	}
	if (w->area () && shownArea == w->areaId) aim (false);
	if (camT < 1) { camT = std::min (1.0f, camT + dt / .95f); float s = camT * camT * (3 - 2 * camT); cam = { kv::lerp (camFrom.x, camTo.x, s), 0, kv::lerp (camFrom.z, camTo.z, s) }; }
	lightT = std::min (1.0f, lightT + dt / 1.5f), shake = std::max (0.0f, shake - dt * 1.6f);
	for (auto &s : sparks) s.life -= dt, s.v.y -= s.grav * dt, s.p = s.p + s.v * dt;
	sparks.erase (std::remove_if (sparks.begin (), sparks.end (), [] (const Spark &s) { return s.life <= 0; }), sparks.end ());
	pops.erase (std::remove_if (pops.begin (), pops.end (), [&] (const Pop &p) { return time - p.t0 > 1.5f; }), pops.end ());
}

void Stage::draw (int fbo, int vw, int vh)
{
	const Area *a = w->area ();
	View v;
	v.yaw = 0, v.pitch = clampf (cfg ? cfg->view : 85, 45, 88) * PI / 180, v.fov = !cfg ? 38 * PI / 180 : cfg->above () && cfg->fov > 0 ? clampf (cfg->fov, 10, 80) * PI / 180 : 0, v.w = vw, v.h = vh, v.at = cam;
	float asp = (float) vw / (float) std::max (1, vh);
	v.half = a ? std::max ((float) a->sh / 2 * sinf (v.pitch) * 1.138f, (float) a->sw / 2 / asp) : 4.5f;
	if (attract) v.at = v.at + v3 { sinf (time * .11f) * 1.2f, 0, cosf (time * .09f) * .6f }, v.half *= .92f;
	if (shake > 0) v.at = v.at + v3 { sinf (time * 71) * shake * .16f, 0, cosf (time * 57) * shake * .16f };
	Light L = preset (light);
	if (lightT < 1) {
		Light f = preset (lightFrom);
		auto m = [&] (v3 x, v3 y) { return v3 { kv::lerp (x.x, y.x, lightT), kv::lerp (x.y, y.y, lightT), kv::lerp (x.z, y.z, lightT) }; };
		L.sunDir = m (f.sunDir, L.sunDir), L.sunCol = m (f.sunCol, L.sunCol), L.sky = m (f.sky, L.sky), L.ground = m (f.ground, L.ground), L.night = kv::lerp (f.night, L.night, lightT), L.glow = kv::lerp (f.glow, L.glow, lightT), L.indoor = kv::lerp (f.indoor, L.indoor, lightT);
	}
	L.time = time;
	G.begin (v, L);
	for (auto &p : props) if (G.visible ({ p.i.a[0], p.i.a[1], p.i.a[2] }, p.r)) G.add (p.model, p.i);
	if (a) {
		for (auto &o : w->objects) if (o.area == shownArea) {
			float s = showing[o.id];
			const Val &d = *o.def;
			if (s <= 0 || !d["model"].isStr ()) continue;
			v3 p { (float) (OX + o.at.x) + (float) o.w / 2 + (float) d["shift"][0].asDouble (), (float) d["y"].asDouble (), (float) (OZ + o.at.y) + (float) o.h / 2 + (float) d["shift"][1].asDouble () };
			if (!G.visible (p, 3)) continue;
			Inst i = inst (p, (float) d["turn"].asDouble (), (float) d["scale"].asDouble (1) * (.6f + .4f * s), 0, d["variant"].asInt ());
			i.tint[1] = (uint8_t) (opening[o.id] * 255);
			G.add (model (d["model"].asStr ()), i);
		}
		for (auto &z : w->zones) if (z.area == shownArea && showing.count (z.id) && !z.hidden && (*z.def)["model"].isStr ()) {
			Inst i = inst ({ (float) (OX + z.x) + (float) z.w / 2, (float) (*z.def)["y"].asDouble (), (float) (OZ + z.y) + (float) z.h / 2 }, 0, (float) (*z.def)["scale"].asDouble (1));
			i.tint[1] = z.fired ? 255 : 0;
			G.add (model ((*z.def)["model"].asStr ()), i);
		}
	}
	for (auto &k : vis) {
		Vis &q = k.second;
		if (!q.shown || !G.visible (q.p, 2)) continue;
		std::string c = !q.once.empty () ? q.once : !q.path.empty () ? "walk" : q.base;
		int ci = clipOf (q, c);
		if (ci < 0) ci = clipOf (q, "idle");
		Inst i = inst (q.p, q.face, .75f + .25f * q.alpha, 0, 0);
		i.b[2] = ci < 0 ? 0 : G.clipRow (ci, !q.once.empty () ? time - q.once0 : q.t);
		if (q.flash > 0) i.tint[0] = 255, i.tint[1] = 90, i.tint[2] = 70, i.tint[3] = (uint8_t) (q.flash * 170);
		G.add (model (q.model), i);
		if (q.base != "lie" && q.base != "pile0") for (auto &h : q.held) G.add (model (h), i);
	}
	const std::string &under = turnOf.empty () ? spot : turnOf;
	if (!under.empty ()) if (Vis *q = of (under)) { Inst i = inst ({ q->p.x, q->p.y + .03f, q->p.z }, time * .8f, 1 + .05f * sinf (time * 5)); G.add (model ((*w->game)["models"]["ring"].asStr ("ring")), i); }
	if (dice.on && !dice.dice.empty ()) {
		float t = time - dice.t0;
		Inst i = inst ({ cam.x, 2.2f, cam.z + .6f }, .35f, 1.5f * std::min (1.0f, t * 5));
		i.tint[1] = (uint8_t) (clampf (t / .95f, 0, 1) * 255);
		G.add (model ((*w->game)["models"]["die"].asStr ("d20")), i);
	}
	for (auto &s : sparks) { float f = s.life / s.max; G.particle ({ s.p, s.size * (.5f + .5f * f), std::min (1.0f, f * 2), s.col, s.kind }); }
	G.render (fbo, 0, { 0, 0, 0, 0 }, { 0, 0, 0, 0 });
}

}
