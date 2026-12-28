// life.cpp -- Korinville : la ville à l'écran et ce qui y bouge (voir life.h).
#include "life.h"
#include <string.h>
#include <algorithm>
#include <map>
#include <string>

namespace kv {

Life L;

static const int DX[4] = { 1, 0, -1, 0 }, DZ[4] = { 0, 1, 0, -1 };
float angleTo (float dx, float dz) { return atan2f (dx, dz); }

static int M (const char *n)	// un modèle par son nom, cherché une fois
{
	static std::map<std::string, int> m;
	auto it = m.find (n);
	return it != m.end () ? it->second : m[n] = G.model (n);
}
static std::vector<int> defModel;

void Life::ids ()
{
	if (!defModel.empty ()) return;
	for (int i = 0; i < NDEFS; i++) defModel.push_back (G.model (DEFS[i].id));
	for (int i = 1; i <= 6; i++) mTree[i] = M (("wild" + std::to_string (i)).c_str ());
	for (int i = 0; i < 3; i++) mRock[i] = M (("rock" + std::to_string (i + 1)).c_str ());
}

// --- les textures du sol ----------------------------------------------------------------------------------------------

static int arms (const City &c, int x, int z) { int m = 0; for (int d = 0; d < 4; d++) m |= c.isRoad (x + DX[d], z + DZ[d]) << d; return m; }
static int pop4 (int m) { return (m & 1) + (m >> 1 & 1) + (m >> 2 & 1) + (m >> 3 & 1); }

void Life::paint (City &c)
{
	ids ();
	const int FW = MAPW * FINE, FH = MAPH * FINE;
	static std::vector<uint8_t> cells, fine, lights;
	cells.assign (MAPW * MAPH * 4, 0), fine.assign ((size_t) (FW * FH * 4), 0);
	std::vector<float> ao ((size_t) (FW * FH), 0), li ((size_t) (FW * FH * 3), 0);
	scene.clear ();
	auto put = [&] (int m, v3 p, float ry, float s, float ph = 0, int var = 0) { if (m >= 0) scene.push_back ({ m, inst (p, ry, s, ph, var), 1 }); };
	auto lamp = [&] (float x, float z, float rad, float cr, float cg, float cb) {
		int x0 = std::max (0, (int) ((x - rad) * FINE)), x1 = std::min (FW - 1, (int) ((x + rad) * FINE)), z0 = std::max (0, (int) ((z - rad) * FINE)), z1 = std::min (FH - 1, (int) ((z + rad) * FINE));
		for (int j = z0; j <= z1; j++) for (int i = x0; i <= x1; i++) {
			float dx = (i + .5f) / FINE - x, dz = (j + .5f) / FINE - z, q = 1 - (dx * dx + dz * dz) / (rad * rad);
			if (q <= 0) continue;
			size_t k = (size_t) (j * FW + i) * 3; q *= q;
			li[k] += cr * q, li[k + 1] += cg * q, li[k + 2] += cb * q;
		}
	};
	auto sale = [&] (int x, int z) { return c.plotForSale (x / PLOT, z / PLOT); };
	for (int z = 0; z < MAPH; z++) for (int x = 0; x < MAPW; x++) {
		uint8_t *p = &cells[(size_t) (z * MAPW + x) * 4];
		bool own = c.owned (x, z);
		int bi = c.bAt (x, z);
		if (!own) p[3] |= 1;
		if (landMode && sale (x, z)) {
			p[3] |= 2;
			if (hoverPlot == z / PLOT * PW + x / PLOT) p[3] |= 4;
			if (x % PLOT == PLOT - 1) p[3] |= 16;
			if (z % PLOT == PLOT - 1) p[3] |= 32;
			if (x % PLOT == 0) p[3] |= 64;
			if (z % PLOT == 0) p[3] |= 128;
		}
		if (x == RAILX) p[0] = BALLAST;
		if (c.isRoad (x, z)) {
			int m = arms (c, x, z), n = pop4 (m);
			// l'avenue sort de la gare et du port : un bras de plus vers eux
			if (c.bAt (x - 1, z) >= 0 && !strcmp (c.b[(size_t) c.bAt (x - 1, z)].D ().id, "station")) m |= 4;
			p[0] = ROADG, p[1] = (uint8_t) m;
			if (n == 2 && (m == 5 || m == 10)) for (int d = 0; d < 4; d++) if (m >> d & 1 && pop4 (arms (c, x + DX[d], z + DZ[d])) >= 3) p[1] |= (uint8_t) (16 << d);
			uint32_t h = hash2 (x, z, 5);
			if (n == 2 && (m == 5 || m == 10) && (x + z) % 3 == 0) {
				float sd = (x + z) % 2 ? 1 : -1, ox = m == 10 ? 0.41f * sd : 0, oz = m == 5 ? 0.41f * sd : 0;
				put (M ("streetlamp"), { x + .5f + ox, 0, z + .5f + oz }, angleTo (-ox, -oz), 1);
				lamp (x + .5f + ox * 0.5f, z + .5f + oz * 0.5f, 2.3f, 0.85f, 0.62f, 0.34f);
			} else if (n == 2 && h % 17 == 0) put (M ("hydrant"), { x + .5f + (m == 10 ? 0.42f : 0.2f), 0, z + .5f + (m == 5 ? 0.42f : 0.2f) }, 0, 1);
			if (n >= 3) {
				put (M ("trafficlight"), { x + .91f, 0, z + .91f }, PI * 0.5f, 1), put (M ("trafficlight"), { x + .09f, 0, z + .09f }, -PI * 0.5f, 1);
				lamp (x + .5f, z + .5f, 2.2f, 0.75f, 0.60f, 0.40f);
			}
		}
		if (bi >= 0) {
			const Bld &q = c.b[(size_t) bi];
			const Def &d = q.D ();
			p[0] = q.done () || d.cat == FIELD ? d.ground : (uint8_t) DIRT;
			if (d.ground == PAVED || d.ground == TARMAC || d.ground == SOIL || d.ground == PLANKS) {
				for (int k = 0; k < 4; k++) if (c.bAt (x + DX[k], z + DZ[k]) != bi) p[2] |= (uint8_t) (1 << k);
			}
		}
		int w = c.wild (x, z);
		float jx = hashf (x, z, 21), jz = hashf (x, z, 22), h = hashf (x, z, 23);
		if (w) {
			bool rock = w >= 7;
			put (rock ? mRock[w - 7] : mTree[w], { x + 0.3f + 0.4f * jx, 0, z + 0.3f + 0.4f * jz }, h * 6.28f, rock ? 0.85f + 0.3f * jx : 0.85f + 0.4f * h, h);
			for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) { int X = (int) ((x + 0.3f + 0.4f * jx) * FINE) + i, Z = (int) ((z + 0.3f + 0.4f * jz) * FINE) + j; ao[(size_t) (Z * FW + X)] = std::max (ao[(size_t) (Z * FW + X)], 0.6f); }
		} else if (bi < 0 && !c.isRoad (x, z) && !c.water[(size_t) (z * MAPW + x)] && x != RAILX && h < 0.26f * density)
			put (M (h < 0.10f ? "tuft1" : h < 0.19f ? "tuft2" : "daisies"), { x + 0.2f + 0.6f * jx, 0, z + 0.2f + 0.6f * jz }, jx * 6.28f, 0.8f + 0.5f * jz, h);
	}
	// le rivage d'abord : la hauteur du terrain en dépend
	for (size_t i = 0; i < (size_t) (FW * FH); i++) fine[i * 4] = (uint8_t) clampf ((c.shore[i] / 8 + 0.5f) * 255, 0, 255);
	G.setFine (fine.data ());
	// les hauteurs autour de la carte : une forêt
	for (int z = -16; z < MAPH + 16; z++) for (int x = -16; x < 60; x++) {
		if (x >= 0 && z >= 0 && z < MAPH) continue;
		if (abs (x - RAILX) < 3) continue;
		float h = hashf (x, z, 31), g = 0.5f + 0.5f * sinf (x * 0.4f) * sinf (z * 0.33f);
		if (h < 0.12f + 0.34f * g) put (mTree[1 + (int) (hash2 (x, z, 32) % 6)], { x + hashf (x, z, 33), G.landHeight (x + hashf (x, z, 33), z + 0.5f) - 0.03f, z + 0.5f }, h * 20, 0.95f + hashf (x, z, 34) * 0.55f, h);
	}
	for (int z = -20; z < MAPH + 20; z++) put (M ("rails"), { RAILX + 0.5f, 0.01f, z + 0.5f }, 0, 1);
	put (M ("pier"), { 66.6f, 0, AVENUE - 0.6f }, PI / 2, 1), put (M ("pier"), { 67.6f, 0, AVENUE - 0.6f }, PI / 2, 1), put (M ("pier"), { 66.6f, 0, AVENUE + 1.6f }, PI / 2, 1), put (M ("pier"), { 67.6f, 0, AVENUE + 1.6f }, PI / 2, 1);
	for (int i = 0; i < 5; i++) put (M ("buoy"), { 71.0f + (i & 1), -0.12f, AVENUE - 8 + i * 4.3f }, 0, 1, i * 0.2f);

	// ombres de contact et lumières des bâtiments
	for (const Bld &q : c.b) if (q.def >= 0) {
		const Def &d = q.D ();
		if (d.cat != FIELD) {
			float in = d.cat == DECOR ? 0.28f : 0.16f;
			for (int j = (int) ((q.z + in) * FINE); j < (q.z + q.d () - in) * FINE; j++) for (int i = (int) ((q.x + in) * FINE); i < (q.x + q.w () - in) * FINE; i++) ao[(size_t) (j * FW + i)] = std::max (ao[(size_t) (j * FW + i)], d.cat == DECOR ? 0.45f : 0.8f);
		}
		if (!q.done ()) continue;
		v3 m = q.mid ();
		float rr = std::max (q.w (), q.d ()) * 0.5f + 1.1f;
		if (d.cat == HOUSE) lamp (m.x, m.z, rr, 0.34f, 0.23f, 0.11f);
		else if (d.cat == SHOP) lamp (m.x, m.z, rr + 0.3f, 0.52f, 0.34f, 0.20f);
		else if (d.cat == CIVIC || !strcmp (d.id, "civ_townhall") || !strcmp (d.id, "station")) lamp (m.x, m.z, rr + 0.4f, 0.55f, 0.46f, 0.34f);
		else if (d.cat == WONDER) lamp (m.x, m.z, rr + 0.9f, 0.66f, 0.36f, 0.55f);
		else if (d.cat == FACTORY) lamp (m.x, m.z, rr, 0.40f, 0.30f, 0.16f);
		else if (!strcmp (d.id, "harbor")) lamp (m.x + 1, m.z, rr + 1, 0.45f, 0.45f, 0.42f);
		else if (!strcmp (d.id, "dec_lamp")) lamp (m.x, m.z, 2.8f, 0.95f, 0.72f, 0.42f);
		else if (!strcmp (d.id, "dec_carousel") || !strcmp (d.id, "dec_kiosk") || !strcmp (d.id, "dec_fountain")) lamp (m.x, m.z, 2.6f, 0.6f, 0.5f, 0.6f);
	}
	for (int k = 0; k < 2; k++) {	// un flou
		std::vector<float> t = ao;
		for (int z = 1; z < FH - 1; z++) for (int x = 1; x < FW - 1; x++) {
			size_t i = (size_t) (z * FW + x), W = (size_t) FW;
			ao[i] = (t[i] * 4 + (t[i - 1] + t[i + 1] + t[i - W] + t[i + W]) * 2 + t[i - W - 1] + t[i - W + 1] + t[i + W - 1] + t[i + W + 1]) / 16;
		}
	}
	lights.assign (fine.size (), 0);
	for (size_t i = 0; i < (size_t) (FW * FH); i++) {
		fine[i * 4 + 1] = (uint8_t) (clampf (ao[i], 0, 1) * 255);
		for (size_t k = 0; k < 3; k++) lights[i * 4 + k] = (uint8_t) (255 * (1 - expf (-1.25f * li[i * 3 + k])));
	}
	G.setCells (cells.data ()), G.setFine (fine.data ()), G.setLights (lights.data ());
	c.dirtyMap = false;
	// une route ôtée sous une voiture, un trottoir sous un passant
	for (Car &a : cars) if (!c.isRoad (a.x, a.z)) a.dead = true;
	for (Ped &a : peds) if (!c.isRoad (a.x, a.z) || !c.isRoad (a.tx, a.tz)) a.dead = true;
}

// --- voitures et passants ---------------------------------------------------------------------------------------------

static bool roadCell (const City &c, Rng &r, int &x, int &z)
{
	for (int k = 0; k < 60; k++) { x = r.i (MAPW), z = r.i (MAPH); if (c.isRoad (x, z) && (c.owned (x, z) || k > 40)) return true; }
	return false;
}

static int nextDir (const City &c, Rng &r, int x, int z, int d)	// en arrivant en (x, z) dans la direction d : où aller
{
	int m = arms (c, x, z), o[4], n = 0;
	for (int k = 0; k < 4; k++) if (m >> k & 1 && k != (d + 2) % 4) o[n++] = k;
	if (!n) return (d + 2) % 4;
	for (int k = 0; k < n; k++) if (o[k] == d && r.f () < 0.45f) return d;
	return o[r.i (n)];
}

void Life::spawnCar (City &c)
{
	Car a {};
	if (!roadCell (c, r, a.x, a.z)) return;
	int m = arms (c, a.x, a.z);
	if (!m || pop4 (m) > 2) return;
	do a.d = r.i (4); while (!(m >> ((a.d + 2) % 4) & 1));	// (elle vient d'un bras qui existe)
	for (auto &o : cars) if (o.x == a.x && o.z == a.z) return;
	a.nd = nextDir (c, r, a.x, a.z, a.d);
	static const char *N[] = { "car_a", "car_b", "car_c", "car_vintage", "car_truck", "car_taxi", "car_bus", "car_monster", "car_police", "car_fire" };
	int k = r.i (18), t = k < 4 ? 0 : k < 8 ? 1 : k < 10 ? 2 : k < 12 ? 3 : k < 14 ? 4 : k < 15 ? 5 : k < 16 ? 6 : k < 17 ? 7 : 8;
	if ((t == 6 && c.popul < 100) || (t == 5 && c.popul < 40)) t = 1;
	if (t == 7 && r.i (3)) t = 0;
	if (t == 8) t = r.i (2) && c.count (defOf ("civ_fire"), true) ? 9 : c.count (defOf ("civ_police"), true) ? 8 : r.i (4);
	a.model = M (N[t]), a.variant = t < 5 ? r.i (8) : 0, a.len = t == 6 || t == 9 || t == 4 ? 0.62f : 0.5f;
	a.t = r.f (), a.v = 0.8f;
	cars.push_back (a);
}

static void carPose (const Car &a, v3 &p, float &ry)
{
	const float LN = 0.165f;
	int o = a.nd;
	v2 in { a.x + .5f - DX[a.d] * .5f - DZ[a.d] * LN, a.z + .5f - DZ[a.d] * .5f + DX[a.d] * LN };
	v2 out { a.x + .5f + DX[o] * .5f - DZ[o] * LN, a.z + .5f + DZ[o] * .5f + DX[o] * LN };
	float t = a.t, u = 1 - t;
	v2 q, dv;
	if (o == a.d) q = in * u + out * t, dv = out - in;
	else {
		v2 k = o == (a.d + 2) % 4 ? v2 { a.x + .5f + DX[a.d] * 0.55f, a.z + .5f + DZ[a.d] * 0.55f }
				: v2 { DX[a.d] ? out.x : in.x, DX[a.d] ? in.y : out.y };
		q = in * (u * u) + k * (2 * u * t) + out * (t * t), dv = (k - in) * (2 * u) + (out - k) * (2 * t);
	}
	p = { q.x, 0.0f, q.y }, ry = angleTo (dv.x, dv.y);
}

void Life::spawnPed (City &c)
{
	Ped a {};
	if (!roadCell (c, r, a.x, a.z)) return;
	a.cx = r.i (2) * 2 - 1, a.cz = r.i (2) * 2 - 1, a.tx = a.x, a.tz = a.z, a.tcx = a.cx, a.tcz = a.cz, a.t = 1;
	static const char *N[] = { "girl_a", "girl_b", "girl_c", "girl_d", "girl_e", "girl_f", "man_a", "man_b", "man_d", "man_e", "man_f", "man_c", "robot" };
	int k = r.i (24);
	a.model = M (N[k > 11 ? k == 23 && c.level > 20 ? 12 : k % 11 : k]), a.speed = r.f (0.26f, 0.42f), a.phase = r.f ();
	peds.push_back (a);
}

static v3 pedNode (int x, int z, int cx, int cz) { return { x + .5f + cx * 0.415f, 0.0f, z + .5f + cz * 0.415f }; }

static void pedNext (const City &c, Rng &r, Ped &a)
{
	int fx = a.tx, fz = a.tz, fcx = a.tcx, fcz = a.tcz;
	struct O { int x, z, cx, cz; float w; } o[4];
	int n = 0;
	auto add = [&] (int x, int z, int cx, int cz, float w) {
		if (x == a.x && z == a.z && cx == a.cx && cz == a.cz) w *= 0.03f;	// (pas de demi-tour)
		o[n++] = { x, z, cx, cz, w };
	};
	bool cross = pop4 (arms (c, fx, fz)) >= 3;
	// le long de x, puis de z : dans la case (traverser un bras n'est permis qu'au carrefour), ou vers la case voisine
	add (fx, fz, -fcx, fcz, c.isRoad (fx, fz + fcz) ? (cross ? 0.25f : 0.0f) : 1);
	add (fx, fz, fcx, -fcz, c.isRoad (fx + fcx, fz) ? (cross ? 0.25f : 0.0f) : 1);
	if (c.isRoad (fx + fcx, fz)) add (fx + fcx, fz, -fcx, fcz, 1);
	if (c.isRoad (fx, fz + fcz)) add (fx, fz + fcz, fcx, -fcz, 1);
	float t = 0;
	for (int i = 0; i < n; i++) t += o[i].w;
	float q = r.f () * t; int i = 0;
	while (i < n - 1 && (q > o[i].w || o[i].w == 0)) q -= o[i++].w;
	a.x = fx, a.z = fz, a.cx = fcx, a.cz = fcz;
	if (t > 0) a.tx = o[i].x, a.tz = o[i].z, a.tcx = o[i].cx, a.tcz = o[i].cz;
	a.t = 0;
}

// --- le temps ---------------------------------------------------------------------------------------------------------

void Life::reset (City &c)
{
	ids ();
	cars.clear (), peds.clear (), bits.clear (), boats.clear (), birds.clear ();
	balloonOn = false;
	r.s = c.seed * 77 + 5;
	static const char *B[] = { "boat_sail", "boat_sail2", "boat_fish", "boat_speed", "boat_tug", "boat_row" };
	for (int i = 0; i < 9; i++) boats.push_back ({ M (B[i % 6]), r.f (0, 6.28f), r.f (1.4f, 2.6f), 75.5f + r.f (-0.5f, 2.5f), 6 + i * 8.0f, (r.i (2) ? 1 : -1) * r.f (0.10f, 0.22f) * (i % 6 == 3 ? 2.2f : 1), 1 });
	trPhase = c.train.id < 0 || c.train.back () ? 0 : 2, trZ = 0, trTrip = std::max (0, c.train.id);
	shPhase = c.ship.id < 0 || c.ship.back () ? 0 : 2, shT = 0, shTrip = std::max (0, c.ship.id);
	for (int i = 0; i < 200; i++) if ((int) cars.size () < 6 + c.popul / 9 && cars.size () < 60) spawnCar (c);
	for (Car &a : cars) a.grow = 1;
	c.dirtyMap = true;
}

void Life::puff (v3 p, uint32_t col, float size, float life, v3 vel) { if (bits.size () < 900) bits.push_back ({ p, vel, life, life, size, size * 1.6f, 0, col, 0 }); }
void Life::burst (v3 p, int n, uint32_t col, float sp, int kind, float size)
{
	for (int i = 0; i < n && bits.size () < 900; i++) {
		float a = r.f (0, 6.283f), e = r.f (0.4f, 1.3f);
		bits.push_back ({ p, { cosf (a) * sp * r.f (0.3f, 1) * 0.6f, e * sp, sinf (a) * sp * r.f (0.3f, 1) * 0.6f }, r.f (0.5f, 1.0f), 1.0f, size * r.f (0.7f, 1.4f), 0, 5.5f, col ? col : 0xff000000u | (uint32_t) r.i (3), kind });
	}
}
void Life::dust (v3 m, float w, float d)
{
	for (int i = 0; i < 26; i++) {
		float t = r.f (0, 4), x = t < 2 ? r.f (-.5f, .5f) : t < 3 ? .5f : -.5f, z = t < 1 ? .5f : t < 2 ? -.5f : r.f (-.5f, .5f);
		puff ({ m.x + x * w, 0.08f, m.z + z * d }, 0xc8dce8, r.f (0.12f, 0.24f), r.f (0.4f, 0.8f), { x * 1.2f, 0.35f, z * 1.2f });
	}
}

void Life::update (City &c, float dt, float time, const View &v)
{
	if (dayMode == 0) { bool n = day < 0.21f || day > 0.80f; day += dt / (n ? 520.0f : 780.0f); if (day >= 1) day -= 1; } else day = dayMode == 1 ? 0.42f : 0.97f;
	int nr = 0;
	static int roadN = -1; static size_t tickN = 0;
	if (roadN < 0 || tickN++ % 120 == 0) { for (uint8_t q : c.roads) nr += q; roadN = nr; }
	int wantC = (int) (std::min ({ roadN / 6, 6 + c.popul / 9, 90 }) * density), wantP = (int) (std::min ({ roadN, 6 + c.popul / 5, 130 }) * density);
	if ((int) cars.size () < wantC) spawnCar (c);
	if ((int) peds.size () < wantP) spawnPed (c);
	if ((int) cars.size () > wantC + 6) cars.back ().dead = true;

	// une voiture freine derrière celle de devant et laisse passer au carrefour
	static std::vector<int16_t> head, nx;
	head.assign (MAPW * MAPH, -1), nx.assign (cars.size (), -1);
	for (size_t i = 0; i < cars.size (); i++) { size_t k = (size_t) (cars[i].z * MAPW + cars[i].x); nx[i] = head[k], head[k] = (int16_t) i; }
	for (size_t i = 0; i < cars.size (); i++) {
		Car &a = cars[i];
		a.grow = clampf (a.grow + (a.dead ? -dt * 2 : dt * 2), 0, 1);
		if (!c.isRoad (a.x, a.z)) continue;
		int tx = a.x + DX[a.nd], tz = a.z + DZ[a.nd];
		float gap = 9;
		for (int j = head[(size_t) (a.z * MAPW + a.x)]; j >= 0; j = nx[(size_t) j]) { const Car &o = cars[(size_t) j]; if ((size_t) j != i && o.d == a.d && o.t > a.t) gap = std::min (gap, o.t - a.t); }
		if (c.isRoad (tx, tz)) {
			bool junction = pop4 (arms (c, tx, tz)) >= 3;
			for (int j = head[(size_t) (tz * MAPW + tx)]; j >= 0; j = nx[(size_t) j]) {
				const Car &o = cars[(size_t) j];
				if (o.d == a.nd) gap = std::min (gap, 1 - a.t + o.t);
				else if (junction && a.t > 0.6f && a.wait < 3 && !(o.d == (a.nd + 2) % 4 && o.nd == o.d)) gap = std::min (gap, 1.05f - a.t + 0.1f);
			}
		}
		float want = (a.nd == a.d ? 1.15f : 0.8f) * clampf ((gap - a.len - 0.12f) * 3.2f, 0, 1);
		a.v += clampf (want - a.v, -4 * dt, 1.4f * dt);
		a.wait = a.v < 0.03f ? a.wait + dt : 0;
		if (a.wait > 9) a.dead = true;
		a.t += a.v * dt;
		if (a.t >= 1) {
			if (!c.isRoad (tx, tz)) { a.dead = true, a.t = 1; continue; }
			a.t -= 1, a.x = tx, a.z = tz, a.d = a.nd, a.nd = nextDir (c, r, tx, tz, a.d);
		}
	}
	cars.erase (std::remove_if (cars.begin (), cars.end (), [] (const Car &a) { return a.dead && a.grow <= 0; }), cars.end ());
	for (Ped &a : peds) {
		a.grow = clampf (a.grow + (a.dead ? -dt * 2 : dt * 2), 0, 1);
		if (a.dead) continue;
		v3 p = pedNode (a.x, a.z, a.cx, a.cz), q = pedNode (a.tx, a.tz, a.tcx, a.tcz);
		float l = std::max (length (q - p), 0.05f);
		a.t += dt * a.speed / l;
		if (a.t >= 1) {
			if (!c.isRoad (a.tx, a.tz)) { a.dead = true; continue; }
			pedNext (c, r, a);
			p = pedNode (a.x, a.z, a.cx, a.cz), q = pedNode (a.tx, a.tz, a.tcx, a.tcz);
		}
		float w = angleTo (q.x - p.x, q.z - p.z), e = remainderf (w - a.ry, 2 * PI);
		a.ry += e * std::min (1.0f, dt * 9);
	}
	peds.erase (std::remove_if (peds.begin (), peds.end (), [] (const Ped &a) { return a.dead && a.grow <= 0; }), peds.end ());

	// le train : à quai, il part vers le sud, revient par le nord
	if (trPhase == 0 && c.train.id >= 0 && !c.train.back ()) trPhase = 1, trV = 0, trTrip = c.train.id;
	if (trPhase == 1) { trV = std::min (trV + dt * 0.9f, 7.0f), trZ += trV * dt; if (trZ > MAPH - AVENUE + 24) trPhase = 2; }
	if (trPhase == 2 && (c.train.id < 0 || c.train.back () || c.train.t1 - c.clock < 9)) trPhase = 3, trZ = -(AVENUE + 24.0f);
	if (trPhase == 3) { float d = -trZ; trV = clampf (sqrtf (2 * 0.9f * std::max (d, 0.0f)), 0.12f, 8); trZ += trV * dt; if (trZ >= 0) trZ = 0, trPhase = 0; }
	if (shPhase == 0 && c.ship.id >= 0 && !c.ship.back ()) shPhase = 1, shT = 0, shTrip = c.ship.id;
	if (shPhase == 1) { shT += dt / 16; if (shT >= 1) shPhase = 2; }
	if (shPhase == 2 && (c.ship.id < 0 || c.ship.back () || c.ship.t1 - c.clock < 14)) shPhase = 3, shT = 1;
	if (shPhase == 3) { shT -= dt / 15; if (shT <= 0) shT = 0, shPhase = 0; }
	for (Boat &b : boats) b.a += b.sp * dt;

	// oiseaux
	birdT -= dt;
	if (birds.empty () && birdT < 0) {
		float a = r.f (0, 6.28f); birdV = { cosf (a) * 1.7f, 0, sinf (a) * 1.7f };
		v3 s = v.at - birdV * 11 + v3 { r.f (-5, 5), 5.2f, r.f (-5, 5) };
		for (int i = 0, n = 5 + r.i (5); i < n; i++) birds.push_back (s + v3 { r.f (-1.6f, 1.6f), r.f (-.4f, .4f), r.f (-1.6f, 1.6f) });
	}
	for (v3 &b : birds) b = b + birdV * dt;
	if (!birds.empty () && length (birds[0] - v.at) > 34) birds.clear (), birdT = r.f (6, 22);
	// la montgolfière traverse la vue
	if (!balloonOn && c.clock >= c.balloonAt && c.level >= 2) {
		float a = v.yaw + PI / 2 * (r.i (2) * 2 - 1); v3 d { sinf (a), 0, cosf (a) };
		float w = v.half * (float) v.w / v.h + 2;
		balloon = v.at - d * w + v3 { 0, 3.2f, 0 }, balloonV = d * (w * 2 / 34), balloonOn = true, balloonCol = r.i (3);
	}
	if (balloonOn) { balloon = balloon + balloonV * dt; if (length (v3 { balloon.x - v.at.x, 0, balloon.z - v.at.z }) > 60) balloonOn = false, c.balloonAt = c.clock + 120; }

	// fumées, éclats
	static float acc; acc += dt;
	if (acc > 0.16f) {
		acc = 0;
		for (const Bld &q : c.b) if (q.def >= 0 && G.visible (q.mid (), 3)) {
			v3 m = q.mid ();
			if (q.D ().cat == FACTORY && q.st == RUN) puff ({ m.x + r.f (-.12f, .12f), 1.9f, m.z + r.f (-.12f, .12f) }, 0xd6d2cf, 0.16f, 2.4f, { 0.16f, 0.5f, 0.05f });
			if (q.D ().cat == HOUSE && q.done () && hash2 (q.x, q.z) % 3 == 0 && q.D ().h () && r.f () < 0.35f) puff ({ m.x + 0.25f, 1.25f, m.z - 0.25f }, 0xf2f2f2, 0.06f, 1.8f, { 0.08f, 0.32f, 0.03f });
			if (q.st == READY && r.f () < 0.10f) bits.push_back ({ { m.x + r.f (-.5f, .5f) * q.w (), r.f (0.1f, 1.2f), m.z + r.f (-.5f, .5f) * q.d () }, { 0, 0.45f, 0 }, 0.8f, 0.8f, 0.09f, 0, 0, 0x7fe6ff, 1 });
			if (q.D ().cat == WONDER && q.done () && r.f () < 0.12f) bits.push_back ({ { m.x + r.f (-.5f, .5f) * q.w (), r.f (0.3f, 2.4f), m.z + r.f (-.5f, .5f) * q.d () }, { 0, 0.25f, 0 }, 1, 1, 0.08f, 0, 0, 0xc8f4ff, 1 });
		}
		if (trPhase == 1 || trPhase == 3) puff ({ RAILX + .5f, 1.15f, AVENUE + .5f + trZ + 1.8f }, 0xe8e8ea, 0.15f, 1.7f, { 0.1f, 0.5f, -trV * 0.15f });
	}
	for (Bit &b : bits) { b.life -= dt; b.v.y -= b.grav * dt; b.p = b.p + b.v * dt; if (b.grav > 0 && b.p.y < 0.02f) b.p.y = 0.02f, b.v = b.v * 0.4f, b.v.y = fabsf (b.v.y); }
	bits.erase (std::remove_if (bits.begin (), bits.end (), [] (const Bit &b) { return b.life <= 0; }), bits.end ());
	(void) time;
}

Light Life::light (float time, float yaw) const
{
	Light l;
	float h = sinf ((day - 0.25f) * 2 * PI);	// hauteur du soleil : -1 à minuit, 1 à midi
	float dayk = smooth (-0.12f, 0.24f, h), gold = smooth (-0.10f, 0.10f, h) * (1 - smooth (0.12f, 0.55f, h));
	float az = yaw - 1.05f + (day - 0.5f) * 1.1f;
	float el = 0.62f + 0.42f * clampf (h, 0, 1);
	l.sunDir = norm ({ cosf (el) * sinf (az), sinf (el), cosf (el) * cosf (az) });
	v3 dayS { 1.12f, 1.03f, 0.88f }, goldS { 1.25f, 0.74f, 0.42f }, nightS { 0.105f, 0.135f, 0.26f };
	l.sunCol = lerp (nightS, lerp (dayS, goldS, gold * 0.8f), dayk);
	l.sky = lerp (v3 { 0.085f, 0.115f, 0.235f }, lerp (v3 { 0.42f, 0.50f, 0.64f }, v3 { 0.50f, 0.42f, 0.50f }, gold * 0.7f), dayk);
	l.ground = lerp (v3 { 0.050f, 0.060f, 0.110f }, v3 { 0.27f, 0.26f, 0.23f }, dayk);
	l.night = 1 - dayk, l.time = time;
	return l;
}

// --- dessiner ---------------------------------------------------------------------------------------------------------

static void drawField (const City &c, const Bld &q, float pop)
{
	if (q.st == IDLE || q.crop < 0) return;
	float g = q.st == READY ? 1 : clampf ((float) ((c.clock - q.t0) / std::max (1.0, q.t1 - q.t0)), 0, 1);
	static int A[16], B[16], sp = -2;
	if (sp == -2) { sp = G.model ("sprout"); for (int i = 0; i < NCROPS; i++) A[i] = G.model (("crop_" + std::string (CROPS[i].id) + "_a").c_str ()), B[i] = G.model (("crop_" + std::string (CROPS[i].id) + "_b").c_str ()); }
	int m = q.st == READY ? B[q.crop] : g < 0.3f ? sp : A[q.crop];
	float s = q.st == READY ? 1 : g < 0.3f ? 0.6f + g * 1.4f : 0.45f + g * 0.55f;
	s *= 1 + 0.25f * sinf (pop * PI);
	for (int i = 1; i <= 5; i++) for (int k = 0; k < 6; k++) {
		float h = hashf (q.x * 7 + i, q.z * 7 + k, 3);
		G.add (m, inst ({ q.x + i / 3.0f + (h - .5f) * .05f, 0, q.z + 0.17f + k * 0.333f + (h - .5f) * 0.08f }, h * 6.28f, s * (0.9f + 0.2f * h), h));
	}
}

void Life::draw (City &c, float time)
{
	if (c.dirtyMap) paint (c);
	for (auto &o : scene) if (G.visible ({ o.i.a[0], o.i.a[1], o.i.a[2] }, o.r)) G.add (o.model, o.i);
	for (size_t i = 0; i < c.b.size (); i++) {
		Bld &q = c.b[i];
		if (q.def < 0) continue;
		const Def &d = q.D ();
		v3 m = q.mid ();
		if (!G.visible (m, std::max (d.w, d.d) * 0.75f)) continue;
		if ((int) i == hidden) continue;
		if (d.cat == FIELD) { drawField (c, q, q.pop); continue; }
		float ry = q.rot * PI / 2, ph = hashf (q.x, q.z, 9);
		Inst in = inst (m, ry, 1, ph, q.variant);
		if (q.pop > 0) { float k = sinf (q.pop * 9) * q.pop * 0.14f; in.b[1] = 1 + k, in.b[0] = 1 - k * 0.5f; }
		if ((int) i == hover) in.tint[0] = in.tint[1] = in.tint[2] = 255, in.tint[3] = 30;
		if (q.done ()) {
			G.add (defModel[(size_t) q.def], in);
			if (q.stars > 1) {	// l'amélioration se voit : des buis dorés devant, puis des drapeaux
				float fx = sinf (ry), fz = cosf (ry), hw = d.w * 0.5f - 0.16f, hd = d.d * 0.5f - 0.13f;
				for (int s = -1; s <= 1; s += 2) {
					v3 p { m.x + fx * hd + fz * hw * s, 0, m.z + fz * hd - fx * hw * s };
					G.add (M (q.stars > 2 ? "dec_flag" : "dec_topiary"), inst (p, ry, q.stars > 2 ? 0.62f : 0.5f, ph + s * 0.1f));
				}
			}
			continue;
		}
		float tot = d.cat == WONDER ? d.hits * 3.0f : d.hits, dn = (d.cat == WONDER ? q.stage * d.hits : 0) + (q.st == WAIT ? 0 : d.hits - q.hits);
		float f = tot > 0 ? dn / tot : 0;
		char nm[24]; snprintf (nm, sizeof nm, "site_%dx%d", d.w, d.d);
		G.add (M (nm), inst (m, ry));
		if (f > 0) { in.b[1] = 0.04f + 0.96f * f, in.b[0] = 0.98f; G.add (defModel[(size_t) q.def], in); }
		if (d.w * d.d >= 9) { float r0 = std::max (d.w, d.d) * 0.5f - 0.35f; G.add (M ("crane"), inst ({ m.x - r0, 0, m.z - r0 }, 0, 1, ph)); }
	}
	for (Car &a : cars) {
		v3 p; float ry;
		carPose (a, p, ry);
		if (G.visible (p, 0.5f)) G.add (a.model, inst (p, ry, std::max (0.01f, a.grow), a.t, a.variant));
	}
	for (Ped &a : peds) {
		v3 p = lerp (pedNode (a.x, a.z, a.cx, a.cz), pedNode (a.tx, a.tz, a.tcx, a.tcz), clampf (a.t, 0, 1));
		if (G.visible (p, 0.3f)) G.add (a.model, inst (p, a.ry, std::max (0.01f, a.grow), a.phase));
	}
	// le train
	if (trPhase != 2) {
		static const char *LO[NCAT] = { "loco_a", "loco_a", "loco_a", "loco_a", "loco_b", "loco_b", "loco_b", "loco_c" };
		static const char *WG[8][2] = { { "wagon_red", "wagon_green" }, { "wagon_wood", "wagon_wood" }, { "wagon_green", "wagon_blue" }, { "wagon_red", "wagon_coal" }, { "wagon_pass", "wagon_pass" }, { "wagon_tank", "wagon_blue" }, { "wagon_coal", "wagon_tank" }, { "wagon_bullet", "wagon_bullet" } };
		float z = AVENUE + .5f + trZ + 1.8f, x = RAILX + .5f;
		for (int i = 0; i < 5; i++) { v3 p { x, 0.045f, z - i * 1.06f }; if (G.visible (p, 1)) G.add (M (i ? WG[trTrip][i & 1] : LO[trTrip]), inst (p, 0)); }
	}
	if (shPhase != 2) {
		static const char *SH[] = { "ship_a", "ship_a", "ship_b", "ship_b", "ship_liner", "ship_b", "ship_liner" };
		float t = shT * shT * (shPhase ? 1.0f : 0.0f);
		v3 p { 69.9f + 22 * t, -0.16f, AVENUE + 0.5f - 7 * sinf (std::min (1.0f, t * 1.6f) * PI / 2) };
		float ry = PI - smooth (0.02f, 0.5f, t) * (PI / 2);
		if (shPhase == 3) ry -= PI * smooth (0.03f, 0.35f, t);
		G.add (M (SH[shTrip]), inst (p, ry, 1, 0));
	}
	for (Boat &b : boats) {
		v3 p { b.cx + cosf (b.a) * b.r, -0.15f + 0.02f * sinf (time * 1.6f + b.cz), b.cz + sinf (b.a) * b.r * 1.7f };
		if (!G.visible (p, 1)) continue;
		float s = b.sp > 0 ? 1.0f : -1.0f;
		G.add (b.model, inst (p, angleTo (-sinf (b.a) * s, cosf (b.a) * 1.7f * s), b.scale));
	}
	if (light (0, 0).night < 0.5f) for (size_t i = 0; i < birds.size (); i++) if (G.visible (birds[i], 0.5f)) G.add (M ("bird"), inst (birds[i], angleTo (birdV.x, birdV.z), 1, (float) i * 0.17f));
	if (balloonOn) G.add (M ("balloon"), inst (balloon + v3 { 0, 0.12f * sinf (time), 0 }, time * 0.2f, 1.25f, 0, balloonCol));
	static const uint32_t CF[3] = { 0x4bc7ff, 0xff9e4b, 0x7be08a };
	for (const Bit &b : bits) {
		float k = b.life / b.max;
		uint32_t col = b.col >> 24 ? CF[b.col & 0xffffff] : b.col;
		G.particle ({ b.p, b.size + b.grow * (1 - k), (b.kind == 0 ? 0.55f : 1.0f) * std::min (1.0f, k * 2), col, b.kind });
	}
}

}
