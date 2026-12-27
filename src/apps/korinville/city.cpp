// city.cpp -- Korinville : les règles (voir city.h).
#include "city.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>

namespace kv {

const char *matName (int m) { static const char *N[NMAT] = { "bois", "brique", "verre", "acier" }; return tr (N[m]); }
const char *matIcon (int m) { static const char *N[NMAT] = { "i_wood", "i_brick", "i_glass", "i_steel" }; return N[m]; }

// --- le terrain -------------------------------------------------------------------------------------------------------

static float coast (float z, uint32_t seed)	// x du rivage ; droit devant le port
{
	float a = (float) (seed % 97) * 0.07f;
	float x = 66 + sinf (z * 0.21f + a) * 1.9f + sinf (z * 0.083f + a * 2) * 2.4f + sinf (z * 0.47f + a * 3) * 0.6f;
	return lerp (66.5f, x, smooth (4, 9, fabsf (z - (AVENUE + 1))));
}

static float shoreAt (float x, float z, uint32_t seed)	// distance (en cases, > 0 sur la terre), à peu près
{
	float s = coast (z, seed) - x;
	// deux lacs : au nord-ouest et au sud
	auto lake = [&] (float cx, float cz, float r, float e) {
		float dx = x - cx, dz = (z - cz) * e, a = atan2f (dz, dx);
		return sqrtf (dx * dx + dz * dz) - r * (1 + 0.14f * sinf (a * 3 + (float) (seed % 7)) + 0.07f * sinf (a * 5));
	};
	s = std::min (s, lake (17.5f, 13, 4.6f, 1.25f));
	return std::min (s, lake (44, 60, 4.2f, 1.1f));
}

int City::wild (int x, int z) const
{
	if (!inside (x, z) || cleared[(size_t) (z * MAPW + x)]) return 0;
	size_t c = (size_t) (z * MAPW + x);
	if (water[c] || roads[c] || at[c] >= 0 || (x >= RAILX - 1 && x <= RAILX + 1)) return 0;
	float grove = sinf (x * 0.37f + (float) (seed % 13)) * sinf (z * 0.31f + (float) (seed % 17)) * 0.5f + 0.5f;
	float h = hashf (x, z, seed);
	if (owned (x, z)) { if (h > 0.06f + 0.16f * grove) return 0; }
	else if (h > 0.10f + 0.42f * grove * grove) return 0;
	uint32_t k = hash2 (x, z, seed + 7);
	return k % 11 == 0 ? 7 + (int) (k / 11 % 3) : 1 + (int) (k / 11 % 6);
}

// --- naissance --------------------------------------------------------------------------------------------------------

void City::fresh (const std::string &nm, uint32_t sd)
{
	uint8_t s0 = snd, m0 = mus;
	*this = City ();
	snd = s0, mus = m0;
	name = nm, seed = sd ? sd : 1, rng.s = seed * 2654435761u | 1;
	coins = 500, goods = 40, gems = 5, permits = 1, energy = energyMax ();
	plots.assign (PW * PH, 0), cleared.assign (MAPW * MAPH, 0), roads.assign (MAPW * MAPH, 0);
	questDone.assign ((size_t) NQUESTS, 0), items.assign ((size_t) NCOLLS * 5, 0), collDone.assign ((size_t) NCOLLS, 0);
	for (int z = 4; z < 6; z++) for (int x = 3; x < 5; x++) plots[(size_t) (z * PW + x)] = 1;
	for (int x = 6; x < 62; x++) roads[(size_t) (AVENUE * MAPW + x)] = 1;
	for (int z = AVENUE + 1; z < AVENUE + 6; z++) roads[(size_t) (z * MAPW + 35)] = 1;
	auto add = [&] (const char *id, int x, int z, int rot) { Bld q; q.def = defOf (id), q.x = x, q.z = z, q.rot = rot, b.push_back (q); };
	add ("civ_townhall", 29, 32, 0);
	add ("station", RAILX + 1, AVENUE - 3, 1);
	add ("harbor", 62, AVENUE - 2, 1);
	add ("house2", 34, 34, 0);
	add ("field", 29, 38, 0);
	add ("field", 31, 38, 0);
	b[0].st = RUN, b[0].t1 = 120, b[3].st = RUN, b[3].t1 = 25;
	for (int i = 4; i < 6; i++) b[(size_t) i].crop = 0, b[(size_t) i].st = i == 4 ? READY : RUN, b[(size_t) i].t1 = 40;
	refresh ();
	for (int i = 0; i < 3; i++) orders.push_back (newOrder ());
	questFeed ();
}

void City::refresh ()
{
	const int FW = MAPW * FINE, FH = MAPH * FINE;
	if (shore.empty ()) {
		shore.resize ((size_t) (FW * FH));
		for (int z = 0; z < FH; z++) for (int x = 0; x < FW; x++) shore[(size_t) (z * FW + x)] = shoreAt ((x + 0.5f) / FINE, (z + 0.5f) / FINE, seed);
		water.assign (MAPW * MAPH, 0);
		for (int z = 0; z < MAPH; z++) for (int x = 0; x < MAPW; x++) {
			float m = 9;
			for (int j = 0; j < FINE; j++) for (int i = 0; i < FINE; i++) m = std::min (m, shore[(size_t) ((z * FINE + j) * FW + x * FINE + i)]);
			water[(size_t) (z * MAPW + x)] = m < 0.55f;
		}
	}
	at.assign (MAPW * MAPH, -1);
	popul = 0, popCap = 0, goodsCap = 150, bonus = 0;
	for (size_t i = 0; i < b.size (); i++) {
		Bld &q = b[i];
		if (q.def < 0) continue;
		for (int z = 0; z < q.d (); z++) for (int x = 0; x < q.w (); x++) if (inside (q.x + x, q.z + z)) at[(size_t) ((q.z + z) * MAPW + q.x + x)] = (int16_t) i;
		q.road = false;
		for (int x = 0; x < q.w (); x++) q.road |= isRoad (q.x + x, q.z - 1) || isRoad (q.x + x, q.z + q.d ());
		for (int z = 0; z < q.d (); z++) q.road |= isRoad (q.x - 1, q.z + z) || isRoad (q.x + q.w (), q.z + z);
		if (q.D ().cat == HOUSE) popul += popOf (q);		// (réservés dès le chantier)
		if (!q.done ()) continue;
		int c = q.D ().cat;
		if (c == CIVIC || c == WONDER || !strcmp (q.D ().id, "civ_townhall")) popCap += popOf (q), bonus += q.D ().bonus;
		if (c == STORE) goodsCap += q.D ().goods * (q.stars + 1) / 2;
	}
	for (Bld &q : b) if (q.def >= 0) {
		q.deco = 0;
		int c = q.D ().cat;
		if (c != HOUSE && c != SHOP) continue;
		for (const Bld &d : b) if (d.def >= 0 && d.D ().cat == DECOR) {
			int dx = std::max ({ d.x - (q.x + q.w () - 1), q.x - (d.x + d.w () - 1), 0 }), dz = std::max ({ d.z - (q.z + q.d () - 1), q.z - (d.z + d.d () - 1), 0 });
			if (std::max (dx, dz) <= d.D ().radius) q.deco += d.D ().bonus;
		}
		q.deco = std::min (q.deco, 100);
	}
	stats[S_POP] = std::max<int64_t> (stats[S_POP], popul);
	dirtyMap = true;
}

int City::count (int def, bool doneOnly) const
{
	int n = 0;
	for (const Bld &q : b) n += q.def == def && (!doneOnly || q.done ());
	return n;
}

int City::popOf (const Bld &q) const { return q.D ().pop * (3 + q.stars) / 4; }
int City::incomeOf (const Bld &q) const
{
	static const float K[4] = { 0, 1, 1.45f, 2.1f };
	return (int) (q.D ().pay * K[q.stars] * (1 + (q.deco + bonus) * 0.01f) + 0.5f);
}
int City::outputOf (const Bld &q) const { static const int K[4] = { 0, 2, 3, 5 }; return q.D ().outN * K[q.stars] / 2; }

// --- gains ------------------------------------------------------------------------------------------------------------

void City::gain (EvKind k, int64_t n, v3 p, int a)
{
	if (n <= 0) return;
	switch (k) {
	case E_COINS: coins += n, stats[S_EARNED] += n; goal (G_EARN, nullptr, (int) std::min<int64_t> (n, 1 << 30)); break;
	case E_GOODS: goods = std::max (goods, std::min (goodsCap, goods + (int) n)); break;
	case E_ENERGY: energy += (int) n; break;
	case E_GEMS: gems += (int) n; break;
	case E_PERMIT: permits += (int) n; break;
	case E_MAT: mats[a] += (int) n; break;
	default: break;
	}
	ev.push_back ({ k, p, (int) n, a, "" });
}

void City::addXp (int n, v3 p)
{
	if (n <= 0) return;
	ev.push_back ({ E_XP, p, n, 0, "" });
	if (level >= MAXLEVEL) return;
	xp += n;
	while (level < MAXLEVEL && xp >= xpFor (level)) {
		xp -= xpFor (level), level++;
		energy = std::max (energy, energyMax ());
		coins += 40 * level, gems += level % 5 ? 1 : 3, permits += level % 3 == 0;
		ev.push_back ({ E_LEVEL, p, level, 0, "" });
		goal (G_LEVEL, nullptr);
		questFeed ();
	}
}

bool City::useEnergy (v3 p)
{
	if (relax) return true;
	if (energy <= 0) { ev.push_back ({ E_NO, p, 1, 0, "" }); return no ("Plus d'énergie : elle revient avec le temps, ou contre des gemmes."); }
	energy--;
	return true;
}

void City::drop (int source, v3 p, float chance)
{
	if (rng.f () > chance) return;
	for (int c = 0; c < NCOLLS; c++) if (COLLS[c].source == source) {
		// le plus rare en dernier ; un objet qui manque a un peu plus de chances
		static const float W[5] = { 30, 26, 20, 14, 10 };
		float t = 0, w[5];
		for (int i = 0; i < 5; i++) t += w[i] = W[i] * (items[(size_t) (c * 5 + i)] ? 1 : 1.8f);
		float r = rng.f () * t; int i = 0;
		while (i < 4 && r > w[i]) r -= w[i++];
		uint8_t &n = items[(size_t) (c * 5 + i)];
		if (n < 99) n++;
		ev.push_back ({ E_ITEM, p, 1, c * 8 + i, "" });
	}
}

void City::bumpCombo (v3 p, int pay)
{
	combo = clock - comboT < 5 ? combo + 1 : 1, comboT = clock;
	stats[S_COMBO] = std::max<int64_t> (stats[S_COMBO], combo);
	if (combo % 5 == 0) {
		int n = std::max (5, pay * std::min (combo, 50) / 40);
		ev.push_back ({ E_COMBO, p, combo, n, "" });
		gain (E_COINS, n, p);
	}
}

// --- bâtir ------------------------------------------------------------------------------------------------------------

int City::limit (int def) const
{
	const Def &d = DEFS[def];
	if (d.cat == WONDER) return 1;
	if (d.cat == CIVIC) return 1 + std::max (0, level - d.level) / 9;
	if (d.cat == FACTORY) return 1 + std::max (0, level - d.level) / 6;
	return 0;
}

bool City::afford (int def)
{
	const Def &d = DEFS[def];
	if (d.level > level) return no ("Ce bâtiment se débloque à un niveau plus élevé.");
	if (limit (def) && count (def) >= limit (def)) return no (d.cat == WONDER ? "Une merveille est unique." : "Vous en avez déjà assez pour votre niveau.");
	if (d.cat == HOUSE && popul + d.pop > popCap) return no ("Plus de place pour de nouveaux habitants : bâtissez un service public.");
	if (d.cat == SHOP && popul < d.pop) return no ("Il n'y a pas encore assez d'habitants pour ce commerce.");
	if (d.gems > gems) return no ("Il manque des gemmes.");
	if (d.cost > coins) return no ("Il manque des pièces.");
	for (int m = 0; m < NMAT; m++) if (mats[m] < (d.cat == WONDER ? (d.mats[m] + 2) / 3 : d.mats[m])) return no ("Il manque des matériaux : les usines, les trains et les bateaux en rapportent.");
	return true;
}

bool City::canPlace (int def, int x, int z, int rot, int ignore)
{
	const Def &d = DEFS[def];
	int w = rot & 1 ? d.d : d.w, h = rot & 1 ? d.w : d.d;
	for (int j = z; j < z + h; j++) for (int i = x; i < x + w; i++) {
		if (!owned (i, j)) return no ("Ce terrain n'est pas à vous.");
		size_t c = (size_t) (j * MAPW + i);
		if (water[c] || (i >= RAILX - 1 && i <= RAILX + 1)) return no ("On ne bâtit pas ici.");
		if (roads[c]) return no ("Une route passe ici.");
		if (at[c] >= 0 && at[c] != ignore) return no ("La place est prise.");
	}
	return true;
}

int City::wildIn (int def, int x, int z, int rot) const
{
	const Def &d = DEFS[def];
	int w = rot & 1 ? d.d : d.w, h = rot & 1 ? d.w : d.d, n = 0;
	for (int j = z; j < z + h; j++) for (int i = x; i < x + w; i++) n += wild (i, j) != 0;
	return n;
}

bool City::clearLot (int def, int x, int z, int rot)
{
	const Def &d = DEFS[def];
	int w = rot & 1 ? d.d : d.w, h = rot & 1 ? d.w : d.d, n = wildIn (def, x, z, rot);
	if (!relax && energy < n) return no ("Pas assez d'énergie pour déblayer les arbres et les rochers.");
	for (int j = z; j < z + h; j++) for (int i = x; i < x + w; i++) if (wild (i, j)) clear (i, j);
	return true;
}

int City::bestRot (int def, int x, int z) const	// la façade (z+ à l'angle 0) vers une route
{
	const Def &d = DEFS[def];
	for (int r : { 0, 1, 3, 2 }) {
		int w = r & 1 ? d.d : d.w, h = r & 1 ? d.w : d.d, n = 0;
		if (r == 0) for (int i = 0; i < w; i++) n += isRoad (x + i, z + h);
		if (r == 1) for (int i = 0; i < h; i++) n += isRoad (x + w, z + i);
		if (r == 2) for (int i = 0; i < w; i++) n += isRoad (x + i, z - 1);
		if (r == 3) for (int i = 0; i < h; i++) n += isRoad (x - 1, z + i);
		if (n) return r;
	}
	return -1;
}

int City::place (int def, int x, int z, int rot, int variant)
{
	const Def &d = DEFS[def];
	if (!canPlace (def, x, z, rot) || !afford (def) || !clearLot (def, x, z, rot)) { ev.push_back ({ E_NO, { x + .5f, 0, z + .5f }, 0, 0, "" }); return -1; }
	coins -= d.cost, gems -= d.gems;
	for (int m = 0; m < NMAT; m++) mats[m] -= d.cat == WONDER ? (d.mats[m] + 2) / 3 : d.mats[m];
	if (d.cat == ROAD) {
		roads[(size_t) (z * MAPW + x)] = 1, cleared[(size_t) (z * MAPW + x)] = 1;
		refresh ();
		ev.push_back ({ E_PLACED, { x + .5f, 0, z + .5f }, 0, def, "" });
		goal (G_PLACE, d.id), goal (G_ROAD, nullptr);
		return 0;
	}
	Bld q;
	q.def = def, q.x = x, q.z = z, q.rot = rot, q.variant = variant, q.hits = d.hits, q.pop = 1;
	q.st = d.hits ? SITE : IDLE;
	size_t i = 0;
	while (i < b.size () && b[i].def >= 0) i++;
	if (i == b.size ()) b.push_back (q); else b[i] = q;
	refresh ();
	ev.push_back ({ E_PLACED, q.mid (), (int) i, def, "" });
	static const char *CN[NCAT] = { "house", "shop", "field", "factory", "civic", "wonder", "decor", "store", "road", "" };
	goal (G_PLACE, d.id), goal (G_PLACECAT, CN[d.cat]);
	if (d.cat == DECOR || d.cat == FIELD) addXp (1 + d.cost / 400 + d.gems, q.mid ());
	return (int) i;
}

bool City::move (int i, int x, int z, int rot)
{
	Bld &q = b[(size_t) i];
	if (q.D ().cat == FIXED && strcmp (q.D ().id, "civ_townhall")) return no ("Ce bâtiment ne se déplace pas.");
	if (!canPlace (q.def, x, z, rot, i) || !clearLot (q.def, x, z, rot)) return false;
	q.x = x, q.z = z, q.rot = rot, q.pop = 1;
	refresh ();
	ev.push_back ({ E_PLACED, q.mid (), i, q.def, "" });
	return true;
}

bool City::sell (int i)
{
	Bld &q = b[(size_t) i];
	const Def &d = q.D ();
	if (d.cat == FIXED) return no ("Ce bâtiment appartient à la ville.");
	if ((d.cat == CIVIC || d.cat == WONDER) && q.done () && popul > popCap - popOf (q)) return no ("Trop d'habitants dépendent de ce service.");
	v3 p = q.mid ();
	int back = d.cost / 4;
	q.def = -1;
	refresh ();
	coins += back;
	ev.push_back ({ E_SOLD, p, back, 0, "" });
	return true;
}

bool City::unroad (int x, int z)
{
	if (!isRoad (x, z) || !owned (x, z)) return no ("Pas de route à vous ici.");
	roads[(size_t) (z * MAPW + x)] = 0, coins += 2;
	refresh ();
	ev.push_back ({ E_SOLD, { x + .5f, 0, z + .5f }, 2, 0, "" });
	return true;
}

// --- faire vivre ------------------------------------------------------------------------------------------------------

void City::start (Bld &q) { q.st = RUN, q.t0 = clock, q.t1 = clock + q.D ().time; }

bool City::act (int i)
{
	Bld &q = b[(size_t) i];
	const Def &d = q.D ();
	v3 p = q.mid ();
	q.pop = std::max (q.pop, 0.5f);
	if (q.st == SITE) {
		if (!useEnergy (p)) return false;
		q.hits--;
		ev.push_back ({ E_HIT, p, q.hits, i, "" });
		addXp (1, p);
		if (q.hits > 0) return true;
		if (d.cat == WONDER && q.stage < 2) {
			q.stage++, q.st = WAIT;
			addXp (d.xp / 2, p);
			dirtyMap = true;
			return true;
		}
		q.pop = 1, q.stage = 0;
		if (d.cat == SHOP || d.cat == FACTORY || d.cat == STORE) q.st = IDLE; else start (q);
		refresh ();
		stats[S_BUILT]++, stats[S_WONDER] += d.cat == WONDER;
		ev.push_back ({ E_BUILT, p, i, q.def, "" });
		if (d.cat == HOUSE) ev.push_back ({ E_POP, p, popOf (q), 0, "" });
		addXp (d.xp * 3 + d.hits, p);
		goal (G_BUILT, d.id);
		return true;
	}
	if (q.st == WAIT) return stageMats (i);
	if (q.st != READY) {
		if (d.cat == FIXED && d.cost == 0 && d.pop == 0) return no ("");
		if ((d.cat == SHOP || d.cat == FACTORY) && q.st == IDLE) return supply (i);
		return no ("");
	}
	if (d.cat == FIELD) {
		if (goods >= goodsCap) { ev.push_back ({ E_NO, p, 0, 0, "" }); return no ("Les réserves sont pleines : bâtissez de quoi stocker, ou livrez vos commerces."); }
		if (!useEnergy (p)) return false;
		const Crop &c = CROPS[q.crop];
		gain (E_GOODS, c.goods, p), addXp (c.xp, p);
		bumpCombo (p, c.goods), drop (SRC_CROP, p, 0.13f);
		stats[S_HARVEST]++;
		goal (G_HARVEST, nullptr), goal (G_CROP, c.id);
		q.st = IDLE, dirtyMap = true;		// (la culture reste connue : on la propose au semis suivant)
		return true;
	}
	if (!q.road && d.cat != DECOR) { ev.push_back ({ E_NO, p, 0, 0, "" }); return no ("Ce bâtiment a besoin d'une route."); }
	if (!useEnergy (p)) return false;
	if (d.cat == FACTORY) {
		int n = outputOf (q);
		gain (E_MAT, n, p, d.out), addXp (d.xp, p), drop (SRC_FACTORY, p, 0.22f), bumpCombo (p, 20);
		stats[S_MAKE] += n;
		char w[2] = { (char) ('0' + d.out), 0 };
		goal (G_MAKE, w, n);
		q.st = IDLE;
		return true;
	}
	int n = incomeOf (q);
	gain (E_COINS, n, p), addXp (d.xp, p), bumpCombo (p, n);
	stats[S_COLLECT]++;
	if (d.cat == HOUSE) goal (G_COLLECT, "house"), drop (SRC_HOUSE, p, 0.11f);
	else if (d.cat == SHOP) goal (G_COLLECT, "shop"), drop (SRC_SHOP, p, 0.15f);
	else goal (G_COLLECT, "civic"), drop (SRC_CIVIC, p, 0.25f);
	if (d.cat == SHOP) q.st = IDLE; else start (q);
	return true;
}

bool City::supply (int i)
{
	Bld &q = b[(size_t) i];
	const Def &d = q.D ();
	if (q.st != IDLE) return no ("");
	if (!q.road) { ev.push_back ({ E_NO, q.mid (), 0, 0, "" }); return no ("Ce bâtiment a besoin d'une route."); }
	if (goods < d.goods) { ev.push_back ({ E_NO, q.mid (), 0, 0, "" }); return no ("Pas assez de marchandises : récoltez vos champs, ou envoyez un train."); }
	goods -= d.goods;
	start (q), q.pop = 0.6f;
	ev.push_back ({ E_SUPPLY, q.mid (), d.goods, i, "" });
	if (d.cat == SHOP) stats[S_SUPPLY]++, goal (G_SUPPLY, nullptr);
	addXp (1, q.mid ());
	return true;
}

bool City::plant (int i, int crop)
{
	Bld &q = b[(size_t) i];
	if (q.D ().cat != FIELD || q.st != IDLE) return no ("Ce champ est occupé.");
	const Crop &c = CROPS[crop];
	if (c.level > level) return no ("Cette culture se débloque plus tard.");
	if (coins < c.cost) { ev.push_back ({ E_NO, q.mid (), 0, 0, "" }); return no ("Il manque des pièces."); }
	coins -= c.cost;
	q.crop = crop, q.st = RUN, q.t0 = clock, q.t1 = clock + c.time, q.pop = 0.5f;
	ev.push_back ({ E_PLANT, q.mid (), c.cost, crop, "" });
	goal (G_PLANT, nullptr);
	return true;
}

bool City::stageMats (int i)
{
	Bld &q = b[(size_t) i];
	const Def &d = q.D ();
	if (q.st != WAIT) return no ("");
	for (int m = 0; m < NMAT; m++) if (mats[m] < (d.mats[m] + 2) / 3) { ev.push_back ({ E_NO, q.mid (), 0, 0, "" }); return no ("Il manque des matériaux pour l'étape suivante."); }
	for (int m = 0; m < NMAT; m++) mats[m] -= (d.mats[m] + 2) / 3;
	q.st = SITE, q.hits = d.hits;
	ev.push_back ({ E_SUPPLY, q.mid (), 0, i, "" });
	return true;
}

int64_t City::upgradeCost (const Bld &q, int m[NMAT]) const
{
	const Def &d = q.D ();
	int64_t c = d.cost + d.gems * 150;
	for (int k = 0; k < NMAT; k++) m[k] = q.stars == 1 ? (d.mats[k] + 1) / 2 : d.mats[k];
	m[WOOD] += 2 * q.stars + d.level / 3;
	if (q.stars == 2) m[BRICK] += 3;
	return q.stars == 1 ? c * 4 / 5 : c * 9 / 5;
}

bool City::upgrade (int i)
{
	Bld &q = b[(size_t) i];
	int c = q.D ().cat, m[NMAT];
	if (c != HOUSE && c != SHOP && c != FACTORY && c != STORE) return no ("Ce bâtiment ne s'améliore pas.");
	if (!q.done () || q.stars >= 3) return no ("");
	if (upgradeLevel (q) > level) return no ("Il faut un niveau plus élevé pour cette amélioration.");
	int64_t cost = upgradeCost (q, m);
	if (c == HOUSE && popul - popOf (q) + q.D ().pop * (4 + q.stars) / 4 > popCap) return no ("Plus de place pour de nouveaux habitants : bâtissez un service public.");
	if (coins < cost) return no ("Il manque des pièces.");
	for (int k = 0; k < NMAT; k++) if (mats[k] < m[k]) return no ("Il manque des matériaux : les usines, les trains et les bateaux en rapportent.");
	coins -= cost;
	for (int k = 0; k < NMAT; k++) mats[k] -= m[k];
	int before = popOf (q);
	q.stars++, q.pop = 1;
	refresh ();
	stats[S_UPGRADE]++;
	ev.push_back ({ E_UPGRADE, q.mid (), q.stars, i, "" });
	if (c == HOUSE) ev.push_back ({ E_POP, q.mid (), popOf (q) - before, 0, "" });
	addXp (q.D ().xp * 4 + 5, q.mid ());
	goal (G_UPGRADE, nullptr);
	return true;
}

bool City::speedUp (int i)
{
	Bld &q = b[(size_t) i];
	if (q.st != RUN) return no ("");
	int c = speedCost (q.t1 - clock);
	if (gems < c) return no ("Il manque des gemmes.");
	gems -= c, q.t1 = clock;
	return true;
}

bool City::clear (int x, int z)
{
	int w = wild (x, z);
	if (!w) return no ("");
	if (!owned (x, z)) return no ("Ce terrain n'est pas à vous.");
	v3 p { x + .5f, 0, z + .5f };
	if (!useEnergy (p)) return false;
	cleared[(size_t) (z * MAPW + x)] = 1;
	ev.push_back ({ E_CLEARED, p, w, 0, "" });
	gain (E_COINS, 4 + rng.i (6 + level), p);
	if (rng.f () < 0.55f) gain (E_MAT, 1, p, w >= 7 ? BRICK : WOOD);
	addXp (1, p), drop (SRC_WILD, p, 0.22f);
	stats[S_CLEAR]++, goal (G_CLEAR, nullptr);
	dirtyMap = true;
	return true;
}

// --- terrains ---------------------------------------------------------------------------------------------------------

bool City::plotForSale (int px, int pz) const
{
	if (px < 0 || pz < 0 || px >= PW || pz >= PH || plots[(size_t) (pz * PW + px)]) return false;
	int land = 0;
	for (int z = pz * PLOT; z < (pz + 1) * PLOT; z++) for (int x = px * PLOT; x < (px + 1) * PLOT; x++) land += !water[(size_t) (z * MAPW + x)];
	if (land < 20) return false;
	auto o = [&] (int x, int z) { return x >= 0 && z >= 0 && x < PW && z < PH && plots[(size_t) (z * PW + x)]; };
	return o (px - 1, pz) || o (px + 1, pz) || o (px, pz - 1) || o (px, pz + 1);
}

int64_t City::plotCost (int &permit) const
{
	int n = expansions;
	permit = n < 1 ? 0 : n < 14 ? 1 : n < 34 ? 2 : 3;
	double c = 260 * pow (n + 1, 2.05);
	int64_t r = c < 2000 ? 50 : c < 20000 ? 500 : 5000;
	return (int64_t) (c / (double) r + 0.5) * r;
}

bool City::buyPlot (int px, int pz)
{
	int pm; int64_t c = plotCost (pm);
	if (!plotForSale (px, pz)) return no ("Ce terrain n'est pas à vendre.");
	if (coins < c) return no ("Il manque des pièces.");
	if (permits < pm) return no ("Il manque des permis : les quêtes, les trains et les collections en donnent.");
	coins -= c, permits -= pm, expansions++;
	plots[(size_t) (pz * PW + px)] = 1;
	refresh ();
	v3 p { (px + .5f) * PLOT, 0, (pz + .5f) * PLOT };
	ev.push_back ({ E_EXPAND, p, 0, 0, "" });
	stats[S_EXPAND]++, goal (G_EXPAND, nullptr);
	addXp (10 + 4 * expansions, p);
	return true;
}

// --- trains, bateaux, commandes ---------------------------------------------------------------------------------------

static v3 tripPos (const City &c, bool s)
{
	int d = defOf (s ? "harbor" : "station");
	for (const Bld &q : c.b) if (q.def == d) return q.mid ();
	return {};
}

bool City::tripStart (bool s, int id)
{
	TripRun &t = s ? ship : train;
	const Trip &r = s ? SHIPS[id] : TRAINS[id];
	if (t.id >= 0) return no (s ? "Le bateau est déjà en route." : "Le train est déjà en route.");
	if (r.level > level) return no ("Cette ligne ouvre à un niveau plus élevé.");
	if (coins < r.coins) return no ("Il manque des pièces.");
	if (goods < r.goods) return no ("Pas assez de marchandises : récoltez vos champs, ou envoyez un train.");
	coins -= r.coins, goods -= r.goods;
	t.id = id, t.t0 = clock, t.t1 = clock + r.time;
	ev.push_back ({ E_TRIP, tripPos (*this, s), id, s, "" });
	goal (s ? G_SHIP : G_TRAIN, nullptr);
	return true;
}

bool City::tripCollect (bool s)
{
	TripRun &t = s ? ship : train;
	if (!t.back ()) return no ("");
	const Trip &r = s ? SHIPS[t.id] : TRAINS[t.id];
	v3 p = tripPos (*this, s);
	float k = 1 + 0.5f * bonus * 0.01f;
	if (s && count (defOf ("won_light"), true)) k += 0.25f;
	gain (E_COINS, (int) (r.rCoins * k), p), gain (E_GOODS, r.rGoods, p), addXp (r.rXp, p), gain (E_PERMIT, r.rPermit, p);
	if (r.rMatN) gain (E_MAT, (int) (r.rMatN * k), p, r.rMat);
	drop (s ? SRC_SHIP : SRC_TRAIN, p, 0.55f);
	stats[s ? S_SHIP : S_TRAIN]++;
	t = TripRun ();
	return true;
}

Order City::newOrder ()
{
	Order o;
	o.who = rng.i (NPEOPLE);
	int k = 1 + rng.i (3);
	o.goods = (int) (std::min<float> ((float) goodsCap * 0.8f, (14 + 9.0f * level + 0.22f * level * level) * k * rng.f (0.6f, 1.0f)) / 5) * 5;
	o.coins = (int) (o.goods * (2.3f + 0.075f * level));
	o.xp = 3 + (int) (level * 0.9f * k);
	if (level >= 6 && rng.f () < 0.5f) {
		o.mat = level >= 18 ? rng.i (4) : level >= 12 ? rng.i (3) : level >= 9 ? rng.i (2) : 0;
		o.matN = 2 + rng.i (2 + level / 4);
		static const int V[NMAT] = { 45, 80, 130, 220 };
		o.coins += o.matN * V[o.mat] * 3 / 2, o.xp += o.matN;
	}
	if (rng.f () < 0.09f) o.gems = 1; else if (rng.f () < 0.16f) o.permits = 1;
	return o;
}

bool City::orderFill (int i)
{
	Order &o = orders[(size_t) i];
	if (o.ready > clock) return no ("");
	if (goods < o.goods) return no ("Pas assez de marchandises : récoltez vos champs, ou envoyez un train.");
	if (o.mat >= 0 && mats[o.mat] < o.matN) return no ("Il manque des matériaux : les usines, les trains et les bateaux en rapportent.");
	goods -= o.goods;
	if (o.mat >= 0) mats[o.mat] -= o.matN;
	v3 p { 0, -1, 0 };		// (y < 0 : du milieu de l'écran)
	gain (E_COINS, o.coins, p), gain (E_GEMS, o.gems, p), gain (E_PERMIT, o.permits, p), addXp (o.xp, p);
	o = newOrder (), o.ready = clock + 300;
	stats[S_ORDER]++, goal (G_ORDER, nullptr);
	return true;
}

void City::orderDrop (int i) { orders[(size_t) i] = newOrder (), orders[(size_t) i].ready = clock + 180; }

// --- quêtes, collections, médailles -----------------------------------------------------------------------------------

void City::questFeed ()
{
	// au plus quatre quêtes ouvertes ; les premières se suivent une à une (c'est l'apprentissage)
	size_t room = level < 2 ? 1 : level < 4 ? 2 : 4;
	for (int i = 0; i < NQUESTS && quests.size () < room; i++) {
		if (questDone[(size_t) i] || QUESTS[i].level > level) continue;
		bool on = false;
		for (auto &q : quests) on |= q.q == i;
		if (!on) quests.push_back ({ i, { 0, 0, 0 } }), ev.push_back ({ E_QUEST, {}, i, 0, "" });
	}
}

int City::questCount (const QuestRun &q, int t) const
{
	const Task &k = QUESTS[q.q].t[t];
	if (!k.text) return 0;
	int n = q.n[t];
	if (k.kind == G_POP) n = popul;
	else if (k.kind == G_BUILT) n = std::max (n, count (defOf (k.what), true));
	else if (k.kind == G_PLACE && k.n == 1) n = std::max (n, count (defOf (k.what)));
	return std::min (n, k.n);
}

bool City::questReady (const QuestRun &q) const
{
	for (int t = 0; t < 3; t++) if (QUESTS[q.q].t[t].text && questCount (q, t) < QUESTS[q.q].t[t].n) return false;
	return true;
}

void City::goal (int kind, const char *what, int n)
{
	for (QuestRun &q : quests) for (int t = 0; t < 3; t++) {
		const Task &k = QUESTS[q.q].t[t];
		if (k.text && k.kind == kind && (!k.what || (what && !strcmp (k.what, what)))) q.n[t] = std::min (q.n[t] + n, k.n);
	}
}

bool City::questClaim (int i)
{
	QuestRun r = quests[(size_t) i];
	if (!questReady (r)) return no ("");
	const Quest &q = QUESTS[r.q];
	quests.erase (quests.begin () + i);
	questDone[(size_t) r.q] = 1;
	v3 p { 0, -1, 0 };
	gain (E_COINS, q.coins, p), gain (E_GEMS, q.gems, p), gain (E_PERMIT, q.permits, p), gain (E_ENERGY, q.energy, p), addXp (q.xp, p);
	questFeed ();
	return true;
}

bool City::collReady (int c) const { for (int i = 0; i < 5; i++) if (!items[(size_t) (c * 5 + i)]) return false; return true; }

bool City::collTrade (int c)
{
	if (!collReady (c)) return no ("");
	for (int i = 0; i < 5; i++) items[(size_t) (c * 5 + i)]--;
	const Collection &k = COLLS[c];
	v3 p { 0, -1, 0 };
	float m = 1 + level * 0.12f;
	gain (E_COINS, (int) (k.coins * m), p), gain (E_GEMS, k.gems, p), gain (E_PERMIT, k.permits, p), gain (E_ENERGY, k.energy, p), addXp ((int) (k.xp * m), p);
	collDone[(size_t) c]++;
	stats[S_COLL]++, goal (G_COLLECTION, nullptr);
	return true;
}

void City::medalCheck ()
{
	for (int i = 0; i < NMEDALS; i++) while (medals[i] < 3 && stats[MEDALS[i].stat] >= MEDALS[i].n[medals[i]]) {
		medals[i]++;
		gems += medals[i];
		ev.push_back ({ E_MEDAL, {}, i, medals[i], "" });
	}
	while (rank + 1 < NRANKS && popul >= RANKS[rank + 1].pop) rank++, gems += RANKS[rank].gems, ev.push_back ({ E_RANK, {}, rank, 0, "" });
}

int City::dailyGift (int k, int &what) const
{
	static const int W[7] = { 0, 1, 2, 0, 3, 1, 4 };
	what = W[k];
	switch (k) { case 0: return 60 * level + 40; case 1: return 40 + 8 * level; case 2: return 20; case 3: return 150 * level + 100; case 4: return 1; case 5: return 80 + 16 * level; default: return 5; }
}

void City::daily (int today)
{
	streak = today == day + 1 ? streak + 1 : 1, day = today;
	int what, n = dailyGift ((streak - 1) % 7, what);
	static const EvKind K[5] = { E_COINS, E_GOODS, E_ENERGY, E_PERMIT, E_GEMS };
	gain (K[what], n, { 0, -1, 0 });
}

void City::balloonGift (v3 p)
{
	float r = rng.f ();
	if (r < 0.40f) gain (E_COINS, 30 + level * (12 + rng.i (14)), p);
	else if (r < 0.62f) gain (E_GOODS, 20 + level * 5, p);
	else if (r < 0.80f) gain (E_ENERGY, 8 + rng.i (8), p);
	else if (r < 0.92f) gain (E_MAT, 2 + level / 6, p, level > 16 ? rng.i (4) : level > 9 ? rng.i (3) : rng.i (2));
	else if (r < 0.97f) gain (E_GEMS, 1, p);
	else gain (E_PERMIT, 1, p);
	addXp (3 + level / 3, p);
	stats[S_GIFT]++, goal (G_GIFT, nullptr);
}

bool City::buyEnergy ()
{
	if (gems < 3) return no ("Il manque des gemmes.");
	gems -= 3;
	gain (E_ENERGY, energyMax (), { 0, -1, 0 });
	return true;
}

bool City::buyMat (int m, int n)
{
	int c = m == WOOD || m == BRICK ? 1 : 2;
	if (gems < c) return no ("Il manque des gemmes.");
	gems -= c;
	gain (E_MAT, n, { 0, -1, 0 }, m);
	return true;
}

// --- le temps ---------------------------------------------------------------------------------------------------------

void City::tick (double dt)
{
	clock += dt, played += dt, stats[S_PLAYED] = (int64_t) played;
	const double RG = 20;
	if (energy >= energyMax ()) energyT = clock;
	else while (clock - energyT >= RG) { energyT += RG; if (++energy >= energyMax ()) { energyT = clock; break; } }
	for (Bld &q : b) if (q.def >= 0 && q.st == RUN && clock >= q.t1) {
		if (q.D ().cat == DECOR) { q.st = IDLE; continue; }
		q.st = READY, q.pop = std::max (q.pop, 0.35f);
	}
	for (int s = 0; s < 2; s++) {
		TripRun &t = s ? ship : train;
		if (t.id >= 0 && t.t1 > 0 && clock >= t.t1) t.t1 = 0, ev.push_back ({ E_TRIPBACK, tripPos (*this, s), t.id, s, "" });
	}
	if (clock >= histAt) {
		histAt = clock + 600;
		histPop.push_back (popul), histCoins.push_back ((float) stats[S_EARNED]);
		if (histPop.size () > 240) {	// un point sur deux
			size_t n = 0;
			for (size_t i = 0; i < histPop.size (); i += 2) histPop[n] = histPop[i], histCoins[n++] = histCoins[i];
			histPop.resize (n), histCoins.resize (n);
		}
	}
	if (clock - comboT > 5) combo = 0;
	medalCheck ();
	questFeed ();
}

void City::offline (double secs)
{
	secs = clampf ((float) secs, 0, 30 * 86400.0f);
	double p = played;
	tick (secs);
	played = p, stats[S_PLAYED] = (int64_t) p;
	if (balloonAt < clock) balloonAt = clock + 40;
}

// --- sauvegarde : du texte, une clé par ligne ; une clé inconnue est ignorée ------------------------------------------

std::string City::save () const
{
	std::string s = "korinville 1\n";
	char t[256];
	auto P = [&] (const char *f, auto... a) { snprintf (t, sizeof t, f, a...); s += t; };
	auto L = [&] (const char *k, const auto &v) { s += k; for (auto x : v) { snprintf (t, sizeof t, " %lld", (long long) x); s += t; } s += '\n'; };
	s += "name " + name + "\n";
	P ("seed %u\nclock %.1f\nplayed %.1f\nreal %.0f\ncoins %lld\n", seed, clock, played, realAt, (long long) coins);
	P ("res %d %d %d %d %d %d %.1f %d %d %d %d\n", goods, gems, permits, level, xp, energy, energyT, mats[0], mats[1], mats[2], mats[3]);
	P ("misc %d %d %d %d %d %d %.1f %u %d %d %.1f\n", relax, rank, expansions, tuto, day, streak, balloonAt, rng.s, snd, mus, histAt);
	auto bits = [&] (const char *k, const std::vector<uint8_t> &v) {	// longueurs de plages
		s += k;
		size_t i = 0; uint8_t c = 0;
		while (i < v.size ()) { size_t j = i; while (j < v.size () && (v[j] != 0) == (c != 0)) j++; snprintf (t, sizeof t, " %zu", j - i); s += t; i = j, c = !c; }
		s += '\n';
	};
	bits ("plots", plots), bits ("cleared", cleared), bits ("roads", roads);
	for (int i = 0; i < NQUESTS; i++) if (questDone[(size_t) i]) s += std::string ("done ") + QUESTS[i].title + "\n";
	for (auto &q : quests) P ("quest %d %d %d ", q.n[0], q.n[1], q.n[2]), s += std::string (QUESTS[q.q].title) + "\n";
	L ("items", items), L ("colls", collDone), L ("stats", stats), L ("medals", medals), L ("hpop", histPop), L ("hcoins", histCoins);
	for (auto &o : orders) P ("order %d %d %d %d %d %d %d %d %.1f\n", o.who, o.goods, o.mat, o.matN, o.coins, o.xp, o.gems, o.permits, o.ready);
	P ("train %d %.1f %.1f\nship %d %.1f %.1f\n", train.id, train.t0, train.t1, ship.id, ship.t0, ship.t1);
	for (auto &q : b) if (q.def >= 0)
		P ("b %s %d %d %d %d %d %d %d %s %d %.1f %.1f\n", q.D ().id, q.x, q.z, q.rot, (int) q.st, q.hits, q.stage, q.stars, q.crop >= 0 ? CROPS[q.crop].id : "-", q.variant, q.t0, q.t1);
	s += "end\n";
	return s;
}

bool City::load (const std::string &s)
{
	if (s.compare (0, 13, "korinville 1\n") || s.size () < 5 || s.compare (s.size () - 4, 4, "end\n")) return false;
	City c;
	c.plots.assign (PW * PH, 0), c.cleared.assign (MAPW * MAPH, 0), c.roads.assign (MAPW * MAPH, 0);
	c.questDone.assign ((size_t) NQUESTS, 0), c.items.assign ((size_t) NCOLLS * 5, 0), c.collDone.assign ((size_t) NCOLLS, 0);
	std::vector<uint8_t> taken (MAPW * MAPH, 0);
	size_t i = 13;
	while (i < s.size ()) {
		size_t e = s.find ('\n', i);
		if (e == std::string::npos) break;
		std::string l = s.substr (i, e - i);
		i = e + 1;
		size_t sp = l.find (' ');
		std::string k = l.substr (0, sp), v = sp == std::string::npos ? "" : l.substr (sp + 1);
		const char *p = v.c_str ();
		auto num = [&] () { char *q; double d = strtod (p, &q); if (q == p) return 0.0; p = q; return d == d ? d : 0.0; };
		auto in = [&] (double lo, double hi) { double d = num (); return (int) (d < lo ? lo : d > hi ? hi : d); };
		auto bits = [&] (std::vector<uint8_t> &o) { size_t at = 0; uint8_t f = 0; while (at < o.size () && *p) { int n = in (0, (double) (o.size () - at)); if (n == 0 && f) break; while (n--) o[at++] = f; f = !f; } };
		auto quest = [&] (const std::string &t) { for (int q = 0; q < NQUESTS; q++) if (t == QUESTS[q].title) return q; return -1; };
		if (k == "name") c.name = v.substr (0, 40);
		else if (k == "seed") c.seed = (uint32_t) strtoul (p, nullptr, 10);
		else if (k == "clock") c.clock = num ();
		else if (k == "played") c.played = num ();
		else if (k == "real") c.realAt = num ();
		else if (k == "coins") c.coins = std::max (0LL, strtoll (p, nullptr, 10));
		else if (k == "res") {
			c.goods = in (0, 1e9), c.gems = in (0, 1e9), c.permits = in (0, 1e9), c.level = in (1, MAXLEVEL), c.xp = in (0, 1e9), c.energy = in (0, 1e6), c.energyT = num ();
			for (int &m : c.mats) m = in (0, 1e9);
		} else if (k == "misc") {
			c.relax = in (0, 1), c.rank = in (0, NRANKS - 1), c.expansions = in (0, 1000), c.tuto = in (0, 1000), c.day = in (0, 1e8), c.streak = in (0, 1e6), c.balloonAt = num ();
			c.rng.s = (uint32_t) num (), c.rng.s += !c.rng.s, c.snd = (uint8_t) in (0, 10), c.mus = (uint8_t) in (0, 10), c.histAt = num ();
		} else if (k == "plots") bits (c.plots);
		else if (k == "cleared") bits (c.cleared);
		else if (k == "roads") bits (c.roads);
		else if (k == "done") { int q = quest (v); if (q >= 0) c.questDone[(size_t) q] = 1; }
		else if (k == "quest") { QuestRun q; for (int &n : q.n) n = in (0, 1e9); while (*p == ' ') p++; q.q = quest (p); if (q.q >= 0 && c.quests.size () < 4) c.quests.push_back (q); }
		else if (k == "items") for (auto &x : c.items) x = (uint8_t) in (0, 99);
		else if (k == "colls") for (auto &x : c.collDone) x = in (0, 1e6);
		else if (k == "stats") for (auto &x : c.stats) x = (int64_t) num ();
		else if (k == "medals") for (auto &x : c.medals) x = (uint8_t) in (0, 3);
		else if (k == "hpop") while (*p && c.histPop.size () < 300) c.histPop.push_back (in (0, 1e9));
		else if (k == "hcoins") while (*p && c.histCoins.size () < 300) c.histCoins.push_back ((float) num ());
		else if (k == "order" && c.orders.size () < 3) {
			Order o; o.who = in (0, NPEOPLE - 1), o.goods = in (0, 1e6), o.mat = in (-1, NMAT - 1), o.matN = in (0, 1e6), o.coins = in (0, 1e9), o.xp = in (0, 1e6), o.gems = in (0, 99), o.permits = in (0, 99), o.ready = num ();
			c.orders.push_back (o);
		} else if (k == "train") c.train.id = in (-1, NTRAINS - 1), c.train.t0 = num (), c.train.t1 = num ();
		else if (k == "ship") c.ship.id = in (-1, NSHIPS - 1), c.ship.t0 = num (), c.ship.t1 = num ();
		else if (k == "b") {
			size_t z = v.find (' ');
			Bld q;
			if (z == std::string::npos || (q.def = defOf (v.substr (0, z).c_str ())) < 0) continue;	// (un bâtiment disparu du jeu)
			p += z;
			q.x = in (0, MAPW - 1), q.z = in (0, MAPH - 1), q.rot = in (0, 3), q.st = (State) in (0, 4), q.hits = in (0, 99), q.stage = in (0, 2), q.stars = in (1, 3);
			while (*p == ' ') p++;
			std::string cr;
			while (*p && *p != ' ') cr += *p++;
			for (int n = 0; n < NCROPS; n++) if (cr == CROPS[n].id) q.crop = n;
			q.variant = in (0, 15), q.t0 = num (), q.t1 = num ();
			if (q.D ().cat == FIELD && q.st != IDLE && q.crop < 0) q.st = IDLE;
			bool ok = q.x + q.w () <= MAPW && q.z + q.d () <= MAPH;
			for (int a = 0; ok && a < q.d (); a++) for (int n = 0; n < q.w (); n++) ok &= !taken[(size_t) ((q.z + a) * MAPW + q.x + n)];
			if (!ok) continue;		// (un fichier abîmé : pas deux bâtiments au même endroit)
			for (int a = 0; a < q.d (); a++) for (int n = 0; n < q.w (); n++) taken[(size_t) ((q.z + a) * MAPW + q.x + n)] = 1;
			c.b.push_back (q);
		}
	}
	if (c.count (defOf ("civ_townhall")) != 1 || c.count (defOf ("station")) != 1 || c.count (defOf ("harbor")) != 1) return false;
	c.refresh ();
	while (c.orders.size () < 3) c.orders.push_back (c.newOrder ());
	c.histCoins.resize (c.histPop.size ());
	c.ev.clear ();
	*this = c;
	return true;
}

}
