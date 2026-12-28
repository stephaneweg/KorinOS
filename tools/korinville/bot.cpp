// bot.cpp -- Korinville : un joueur automatique, en temps virtuel, pour régler l'économie et chercher les blocages.
//   g++ -std=gnu++20 -O2 -I src/apps/korinville tools/korinville/bot.cpp src/apps/korinville/{city,data}.cpp -o bot && ./bot [jours] [séances/jour] [minutes/séance] [graine]
#include "city.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <map>
#include <algorithm>
using namespace kv;
namespace kv { const char *tr (const char *s) { return s; } }
static City c;
static std::map<std::string, int> fails;
static int nact, gsrc;
static std::map<std::string, long long> src;

static bool spot (int def, int &bx, int &bz, int &br)
{
	const Def &d = DEFS[def];
	bool road = d.cat != DECOR && d.cat != FIELD;
	for (int z = 0; z < MAPH; z++) for (int x = 0; x < MAPW; x++) {
		if (!c.owned (x, z)) continue;
		int r = c.bestRot (def, x, z);
		if (road && r < 0) continue;
		if (!road && r >= 0 && d.w > 1) continue;	// (les champs : loin des routes)
		if (r < 0) r = 0;
		bool hit = false;
		int w = r & 1 ? d.d : d.w, h = r & 1 ? d.w : d.d;
		for (int j = 0; j < h && !hit; j++) for (int i = 0; i < w; i++) hit |= (z + j) % 8 == 4;	// (garder les rues)
		if (!hit && c.canPlace (def, x, z, r)) { bx = x, bz = z, br = r; return true; }
	}
	return false;
}
static bool build (int def)
{
	int x, z, r;
	if (!c.afford (def)) { fails[c.why]++; return false; }
	if (!spot (def, x, z, r)) { fails["(pas de place)"]++; return false; }
	return c.place (def, x, z, r, c.rng.i (8)) >= 0;
}
static bool wantLand;
static bool step ()	// un geste ; faux : plus rien à faire
{
	for (size_t i = 0; i < c.quests.size (); i++) if (c.questReady (c.quests[i])) return c.questClaim ((int) i);
	for (int k = 0; k < NCOLLS; k++) if (c.collReady (k)) return c.collTrade (k);
	for (int s = 0; s < 2; s++) {
		TripRun &t = s ? c.ship : c.train;
		if (t.back ()) return c.tripCollect (s);
		if (t.id < 0) for (int k = (s ? NSHIPS : NTRAINS) - 1; k >= 0; k--) if (c.rng.f () < 0.5f && c.tripStart (s, k)) return true;
	}
	for (int i = 0; i < 3; i++) if ((c.orders[(size_t) i].mat < 0 || c.mats[c.orders[(size_t) i].mat] > 25 + c.orders[(size_t) i].matN) && c.orderFill (i)) return true;
	int m[NMAT];
	if (c.energy > 0) {
		for (size_t i = 0; i < c.b.size (); i++) { Bld &q = c.b[i]; if (q.def < 0) continue; if ((q.st == READY && q.D ().cat != FIELD) || q.st == SITE || (q.st == READY && c.goods < c.goodsCap)) if (c.act ((int) i)) return true; }
	}
	for (size_t i = 0; i < c.b.size (); i++) { Bld &q = c.b[i]; if (q.def < 0) continue;
		if (q.st == WAIT && c.stageMats ((int) i)) return true;
		if (q.st == IDLE && (q.D ().cat == SHOP || q.D ().cat == FACTORY) && c.supply ((int) i)) return true;
	}
	for (size_t i = 0; i < c.b.size (); i++) if (c.b[i].def >= 0 && c.b[i].D ().cat == FIELD && c.b[i].st == IDLE) {
		int want = -1;
		for (auto &q : c.quests) for (int t = 0; t < 3; t++) if (QUESTS[q.q].t[t].text && QUESTS[q.q].t[t].kind == G_CROP && c.questCount (q, t) < QUESTS[q.q].t[t].n) for (int k = 0; k < NCROPS; k++) if (!strcmp (CROPS[k].id, QUESTS[q.q].t[t].what)) want = k;
		if (want < 0) { want = c.rng.i (4); if (c.rng.i (3) == 0) want = c.rng.i (NCROPS); }
		while (want > 0 && CROPS[want].level > c.level) want--;
		if (c.plant ((int) i, want)) return true;
	}
	// les quêtes
	for (auto &q : c.quests) for (int t = 0; t < 3; t++) {
		const Task &k = QUESTS[q.q].t[t];
		if (!k.text || c.questCount (q, t) >= k.n) continue;
		if (k.kind == G_PLACE || k.kind == G_BUILT) {
			int d = defOf (k.what);
			if (DEFS[d].cat == ROAD) { for (int z = 0; z < MAPH; z++) for (int x = 0; x < MAPW; x++) if (z % 8 == 4 && c.owned (x, z) && !c.isRoad (x, z) && c.canPlace (d, x, z, 0)) return c.place (d, x, z, 0) >= 0; }
			else if (!c.count (d) || k.kind == G_PLACE) if (build (d)) return true;
		}
		if (k.kind == G_PLACECAT) if (build (defOf ("dec_tree"))) return true;
		if (k.kind == G_EXPAND) wantLand = true;
	}
	// rues
	for (int z = 4; z < MAPH; z += 8) for (int x = 0; x < MAPW; x++) if (c.owned (x, z) && !c.isRoad (x, z) && c.coins > 100 && c.canPlace (0, x, z, 0)) return c.place (0, x, z, 0) >= 0;
	int nf = c.count (1);
	if (nf < 4 + c.level && build (1)) return true;
	if (c.goodsCap < 100 + c.level * 45) for (int d = NDEFS - 1; d >= 0; d--) if (DEFS[d].cat == STORE && build (d)) return true;
	for (int d = NDEFS - 1; d >= 0; d--) if ((DEFS[d].cat == CIVIC || DEFS[d].cat == FACTORY || DEFS[d].cat == WONDER) && c.unlocked (d) && c.count (d) < c.limit (d) && c.coins > DEFS[d].cost * 1.2 && build (d)) return true;
	int shops = 0, houses = 0;
	for (auto &q : c.b) if (q.def >= 0) shops += q.D ().cat == SHOP, houses += q.D ().cat == HOUSE;
	for (size_t i = 0; i < c.b.size (); i++) { Bld &q = c.b[i]; if (q.def < 0 || q.stars > 2 || !q.done ()) continue; if (q.D ().level + 8 < c.level && (q.D ().cat == HOUSE)) continue;
		if ((q.D ().cat == SHOP || q.D ().cat == FACTORY || q.D ().cat == HOUSE) && c.upgradeCost (q, m) * 3 < c.coins && c.upgrade ((int) i)) return true; }
	if (shops * 2 <= houses) { for (int d = NDEFS - 1; d >= 0; d--) if (DEFS[d].cat == SHOP && c.unlocked (d) && c.count (d) < 3 && build (d)) return true; }
	for (int d = NDEFS - 1; d >= 0; d--) if (DEFS[d].cat == HOUSE && c.unlocked (d) && c.count (d) < 5 && build (d)) return true;
	// remplacer les vieilles maisons quand la place manque
	int pm; if (c.plotCost (pm) * 4 < c.coins) wantLand = true;
	if (fails["(pas de place)"] || wantLand) {
		for (int pz = 0; pz < PH; pz++) for (int px = 0; px < PW; px++) if (c.plotForSale (px, pz) && c.buyPlot (px, pz)) { fails.erase ("(pas de place)"); wantLand = false; return true; }
	}
	if (c.energy > c.energyMax () / 3) for (int z = 0; z < MAPH; z++) for (int x = 0; x < MAPW; x++) if (c.owned (x, z) && c.wild (x, z) && c.clear (x, z)) return true;
	return false;
}

int main (int n, char **a)
{
	int days = n > 1 ? atoi (a[1]) : 40, per = n > 2 ? atoi (a[2]) : 3, mins = n > 3 ? atoi (a[3]) : 20;
	c.fresh ("Test", n > 4 ? (uint32_t) atoi (a[4]) : 3);
	double lastLevel = 0; int lv = 1;
	for (int d = 1; d <= days; d++) {
		if (c.dailyReady (d)) c.daily (d);
		for (int s = 0; s < per; s++) {
			for (double t = 0; t < mins * 60; t += 1.6) {
				c.tick (1.6);
				if (step ()) nact++;
				if (c.clock > c.balloonAt) { c.balloonGift ({}); c.balloonAt = c.clock + 240; }
				while (c.level > lv) { lv++; if (lv <= 12 || lv % 5 == 0) printf ("niveau %2d : %6.1f min jouées (+%.1f), jour %d, %lld pièces, %d hab/%d, %d/%d march, terrains %d, mat %d %d %d %d, gemmes %d permis %d\n", lv, c.played / 60, (c.played - lastLevel) / 60, d, (long long) c.coins, c.popul, c.popCap, c.goods, c.goodsCap, c.expansions, c.mats[0], c.mats[1], c.mats[2], c.mats[3], c.gems, c.permits); lastLevel = c.played; }
				for (auto &e : c.ev) { if (e.k == E_COINS) src[e.p.y < 0 ? "commandes, quêtes" : c.bAt ((int) e.p.x, (int) e.p.z) >= 0 ? DEFS[c.b[(size_t) c.bAt ((int) e.p.x, (int) e.p.z)].def].cat == SHOP ? "commerces" : DEFS[c.b[(size_t) c.bAt ((int) e.p.x, (int) e.p.z)].def].cat == HOUSE ? "loyers" : DEFS[c.b[(size_t) c.bAt ((int) e.p.x, (int) e.p.z)].def].id : "terrain"] += e.n; if (e.k == E_GEMS) gsrc += e.n; }
				c.ev.clear ();
			}
			c.offline ((s == per - 1 ? 12 : 5) * 3600.0);
		}
		if (d % 10 == 0) { std::string sv = c.save (); City e; if (!e.load (sv) || e.save () != sv) { printf ("ERREUR : la sauvegarde relue diffère\n"); FILE *f = fopen ("/tmp/a.sav", "w"); fputs (sv.c_str (), f); fclose (f); f = fopen ("/tmp/b.sav", "w"); fputs (e.save ().c_str (), f); fclose (f); return 1; } }
	}
	printf ("fin : niveau %d, %d gestes, %.1f h jouées, %lld pièces, %d hab, terrains %d, quêtes %d/%d, sauvegarde %zu o\n", c.level, nact, c.played / 3600, (long long) c.coins, c.popul, c.expansions, (int) std::count (c.questDone.begin (), c.questDone.end (), 1), NQUESTS, c.save ().size ());
	for (auto &q : c.quests) { printf ("  en cours : %s :", QUESTS[q.q].title); for (int t = 0; t < 3; t++) if (QUESTS[q.q].t[t].text) printf (" [%s %d/%d]", QUESTS[q.q].t[t].text, c.questCount (q, t), QUESTS[q.q].t[t].n); puts (""); }
	for (auto &f : fails) if (f.second > 500) printf ("  refus %6d : %s\n", f.second, f.first.c_str ());
	for (auto &f : src) printf ("  pièces %9lld : %s\n", f.second, f.first.c_str ());
	if (n > 5) if (FILE *f = fopen (a[5], "w")) fputs (c.save ().c_str (), f), fclose (f);
	int cn[NCAT] = {}; for (auto &q : c.b) if (q.def >= 0) cn[q.D ().cat]++;
	printf ("  maisons %d commerces %d champs %d usines %d services %d merveilles %d\n", cn[HOUSE], cn[SHOP], cn[FIELD], cn[FACTORY], cn[CIVIC], cn[WONDER]);
}
