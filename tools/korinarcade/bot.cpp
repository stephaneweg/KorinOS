// bot.cpp -- Korin Arcade : un joueur automatique, pour régler l'équilibre sans image. Il joue la vraie simulation.
//   bot [jours] [graine] [préfixe des sauvegardes] [une tous les N jours]        FUZZ=1 : des gestes au hasard, pour chercher les fautes
//   PROFILE=0 il gère tout et prévoit (défaut), 1 distrait (ne garde rien, n'augmente la puissance qu'après trois coupures), 2 l'aide de gestion
//   CSV=fichier : un tableau par jour ; CHECK=1 : échoue si une borne de l'équilibre est franchie
#include "../../src/apps/korinarcade/hall.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
using namespace kv;
namespace kv { const char *tr (const char *f) { return f; } void sfx (const char *) {} }
static Rng R;

static bool okLayout () { for (auto &q : A.items) if (q.def >= 0 && !q.reach) return false; return true; }
static bool tryPlace (int def, int from = -1, int skin = 0)
{
	const Def &d = DEFS[def];
	static int failed[256], failRev[256];	// (pas de place : on ne recherche pas à chaque geste)
	if (failed[def] == A.day && failRev[def] == A.rooms) return false;
	struct C { float s; int x, z, r; };
	std::vector<C> v;
	static bool acc[GH][GW]; memset (acc, 0, sizeof acc);
	for (auto &q : A.items) if (q.def >= 0) { for (auto &p : A.places (q)) if (p.ok && p.cz < GH) acc[p.cz][p.cx] = true; if (q.D ().seat == S_COUNTER) for (int k = 0; k < 3; k++) { Place p = A.behind (q, k); if (p.ok && p.cz < GH) acc[p.cz][p.cx] = true; } }
	for (int z = 0; z < GH; z++) for (int x = 0; x < GW; x++) for (int rr = 0; rr < 4; rr++) {
		int r0 = A.autoRot (def, x, z, rr); if (r0 < 0) continue;
		if (r0 != rr) continue;
		if (!A.canPlace (def, x, z, r0)) continue;
		Item q; q.def = def, q.x = x, q.z = z, q.r = r0;
		bool bad = false; float s = R.f (0, 1);
		if (!(d.flags & (FL_WALL | FL_RUG))) for (int j = z; j < z + q.d (); j++) for (int i = x; i < x + q.w (); i++) bad |= acc[j][i];
		auto P = A.places (q); int ok = 0; for (auto &p : P) ok += p.ok;
		if (bad || (!P.empty () && ok < (int) std::min<size_t> (P.size (), 2))) continue;
		if (d.seat == S_COUNTER && !A.behind (q, 0).ok) continue;
		for (auto &o : A.items) if (o.def >= 0) { float l = hypotf (o.mid ().x - q.mid ().x, o.mid ().y - q.mid ().y); if (l < 2.3f && o.machine () && d.fam && o.D ().fam == d.fam) s += 2; if (d.beauty && o.def == def && l < 5) s -= 2; if (d.cat == K_DECOR && o.machine () && l < 3) s += .3f; if (d.seat == S_CHAIRS && !strcmp (o.D ().id, "snackbar")) s += 4 / (1 + l); }
		int back = (r0 + 2) & 3; s += A.edge (x, z, back) ? 1.5f : 0;
		if (d.cat == K_ARCADE && (z & 1)) s -= .2f;
		v.push_back ({ s, x, z, r0 });
	}
	std::sort (v.begin (), v.end (), [] (const C &a, const C &b) { return a.s > b.s; });
	int tries = 0;
	for (auto &c : v) {
		if (tries++ > 5) break;
		Hall b = A;
		int i = A.place (def, c.x, c.z, c.r, skin, from);
		if (i >= 0 && okLayout ()) return true;
		A = b;
	}
	failed[def] = A.day, failRev[def] = A.rooms;
	return false;
}

static int profile, trips, tripsAt, outs; static int64_t spent[8];
static void shop ()
{
	for (size_t i = 0; i < A.quests.size (); i++) if (A.questReady (A.quests[i])) { A.claim ((int) i); break; }
	if (A.starReady ()) A.nextStar ();
	for (int i = 0; i < (int) A.stock.size (); i++) if (tryPlace (A.stock[(size_t) i].def, i)) break;
	int64_t res = 60 * A.star + (profile == 1 ? 0 : A.owed () + A.dayNeed () * std::min (2, 7 - A.weekday ()));
	if (profile != 2) {	// la gestion
		if (A.gridNext < 0 && A.grid + 1 < NGRIDS && A.money > GRIDS[A.grid + 1].cost && (profile == 1 ? trips - tripsAt >= 3 : A.d.peak > .8f * A.cap ())) tripsAt = trips, A.askGrid ();
		A.autoSup = A.star >= 2 && profile == 0 ? SU_WHOLE : SU_MARKET;
	}
	if ((A.count ("snackbar") || A.stored () > 6) && A.stored () + 6 > A.storeMax () && A.count ("shelf_s") < 5 && A.money - res > 300) tryPlace (defOf ("shelf_s"));
	if (profile != 1) {
		if (A.star >= 3 && !A.manager () && A.level >= TRADES[T_MANAGER].level) for (size_t c = 0; c < A.cand.size (); c++) if (A.cand[c].trade == T_MANAGER) { A.hire ((int) c); break; }
		if (A.star >= 3 && !(A.gadgets & GR_ECO) && A.money - res > 4000) A.buyGadget (GR_ECO);
		if (A.star >= 3 && A.solar < 3 && A.money - res > 9000) A.buySolar ();
		if (A.star >= 4 && !(A.gadgets & GR_BATTERY) && A.money - res > 20000) A.buyGadget (GR_BATTERY);
		if (A.star >= 2) for (int k = 0; k < NROOMS; k++) if (A.open (k) && !(A.led >> k & 1) && A.money - res > 3000) { A.buyLed (k); break; }
	}
	auto can = [&] (int64_t c) { return A.money - res >= c; };
	// ce qu'une quête demande
	for (auto &q : A.quests) for (int k = 0; k < 3; k++) {
		const Goal &g = QUESTS[q.q].g[k];
		if (!g.text || A.value (g, &q, k) >= g.n) continue;
		if (g.stat == S_HAVE) { int D = defOf (g.what); if (DEFS[D].level <= A.level && can (A.costOf (D)) && tryPlace (D)) { spent[0] += A.costOf (D); return; } if (DEFS[D].level <= A.level && A.money < A.costOf (D) + res && A.costOf (D) < 4000 * A.star) return; }
		if (g.stat == ST_DECOR || g.stat == S_BEAUTY) { static const char *N[] = { "plant_a", "poster0", "n_star", "plant_c", "lamp", "n_heart", "jukebox", "hero", "dino" }; int D = defOf (N[R.i (9)]); if (DEFS[D].level <= A.level && can (A.costOf (D))) { tryPlace (D); return; } }
	}
	static const int trades[4] = { T_HOST, T_TECH, T_COOK, T_DEV };
	int have[NTRADES] = {}, mach = 0; for (auto &w : A.staff) have[w.trade]++; for (auto &q : A.items) mach += q.machine ();
	for (int T : trades) for (size_t c = 0; c < A.cand.size (); c++) if (A.cand[c].trade == T && TRADES[T].level <= A.level && A.money > A.cand[c].wage () * 6 && have[T] < (T == T_HOST ? 1 + mach / 14 : T == T_TECH ? (mach + 6) / 14 : T == T_COOK ? A.count ("snackbar") * (A.star > 2 ? 2 : 1) : A.count ("desk"))) { if (A.hire ((int) c)) return; }
	for (int k = 1; k < NROOMS; k++) if (A.roomReady (k) && can (A.roomCost (k))) { spent[1] += A.roomCost (k); A.buyRoom (k); return; }
	int saving = 0; for (int k = 1; k < NROOMS; k++) if (A.roomReady (k)) { int64_t c = A.roomCost (k); if (!saving || c < saving) saving = (int) c; }
	bool full = false;
	if (A.level >= 5 && !A.count ("snackbar")) { int D = defOf ("snackbar"); if (can (A.costOf (D))) { if (tryPlace (D)) return; } else if (mach > 5) return; }
	if (A.count ("snackbar")) {
		for (const char *n : { "stove", "fountain_s", "oven", "fridge", "kitchen", "menuboard" }) { int D = defOf (n); if (DEFS[D].level <= A.level && !A.count (n) && can (A.costOf (D))) { tryPlace (D); } }
		int seats = A.count ("table2") + A.count ("booth") * 2 + A.count ("stools"); if (seats < 2 + A.level / 3 && can (400)) { if (tryPlace (defOf (A.level >= 9 ? "booth" : "table2"))) return; }
		if (A.d.guests > 110 && A.count ("snackbar") < 1 + A.star / 3 && can (3000)) tryPlace (defOf ("snackbar"));
		// la carte : les plus chers
		int m[NDISHES], n = 0; for (int i = NDISHES - 1; i >= 0; i--) if (A.dishOk (i)) m[n++] = i; for (int i = 0; i < 6; i++) A.menu[i] = i < n ? m[i] : -1;
	}
	if (A.level >= 7 && !A.count ("prizebar") && can (1700)) { if (tryPlace (defOf ("prizebar"))) return; }
	if (A.star >= 4 && A.count ("prizebar") == 1 && can (9000)) tryPlace (defOf ("prizebar"));
	{ int n = 0; for (int i = 0; i < NPRIZES; i++) if (PRIZES[i].level <= A.level) n++; for (int i = 0; i < A.shelfMax (); i++) A.shelf[i] = n - 1 - i * std::max (1, n / std::max (1, A.shelfMax ())) >= 0 ? n - 1 - i * std::max (1, n / std::max (1, A.shelfMax ())) : -1; }
	if (A.open (R_SHOP)) { if (!A.count ("bench") && can (1900)) tryPlace (defOf ("bench")); for (int l = 0; l < (int) A.lots.size (); l++) { while (!A.lots[(size_t) l].state && A.bidOf (l) < A.lots[(size_t) l].value * 1.1 && can (A.bidOf (l) + 200) && A.resto.size () < 3) if (!A.bid (l)) break; if (A.lots[(size_t) l].state == 3) A.settle (l); } }
	if (A.open (R_STUDIO)) {
		if (A.count ("desk") < std::min (4, A.star - 1) && can (1700)) tryPlace (defOf ("desk"));
		for (const char *n : { "whiteboard", "coffee", "server" }) { int D = defOf (n); if (DEFS[D].level <= A.level && !A.count (n) && can (A.costOf (D) * 2)) tryPlace (D); }
		if (!A.proj.on && A.devRate () > 0 && can (A.projCost ())) {
			int bg = R.i (NGENRES), bt = R.i (NTHEMES); if (A.games.size () > 4) for (int g = 0; g < NGENRES; g++) for (int t = 0; t < NTHEMES; t++) if (A.known[g][t] == 4 && R.i (3) == 0) bg = g, bt = t;
			A.startGame (bg, bt, R.i (NTOUCHES), R.i (3), -1);
		}
		for (int g = 0; g < (int) A.games.size (); g++) if (!A.games[(size_t) g].sold && A.day - A.games[(size_t) g].day > 3) A.sellLicence (g);
	}
	for (int e : { EV_TOURNEY, EV_DANCE, EV_BIRTHDAY, EV_RETRO, EV_HAPPY }) if (A.canLaunch (e) && A.t > 60) { A.launch (e); break; }
	// améliorer
	for (auto &q : A.items) if (q.machine () && A.parts > 4) for (int s = 0; s < 3; s++) { int64_t c; if (!(q.up >> s & 1) && A.upCost (q, s, c) <= A.parts && can (c)) { A.upgrade ((int) (&q - &A.items[0]), s); return; } }
	// la meilleure machine
	if (saving && mach > 6 + A.level && A.money > saving / 3) return;
	int best = -1; float bs = 0;
	for (int i = 0; i < NDEFS; i++) { const Def &d = DEFS[i]; if (d.cat != K_ARCADE || d.level > A.level || !can (A.costOf (i))) continue; int n = A.count (d.id); float s = (float) d.price * powf ((float) d.fun, 1.5f) / powf ((float) d.cost, .62f) / (1 + 1.1f * (float) n) * (d.seat == S_TWO || d.seat == S_ENDX ? 1.6f : 1) * (A.countFam (d.fam) % 4 ? 1.35f : 1); if (d.tickets && !A.count ("prizebar")) s *= .5f; if (s > bs) bs = s, best = i; }
	if (best >= 0 && A.d.guests + 20 > A.count ("cab_shoot")) { if (tryPlace (best)) { spent[2] += A.costOf (best); return; } full = true; }
	if (full && A.t > 100) {	// remplacer la plus faible
		int w = -1; float ws = 1e9f; for (size_t i = 0; i < A.items.size (); i++) { auto &q = A.items[i]; if (q.machine () && q.rare < 0 && q.game < 0 && q.age > 2) { float s = (float) q.D ().cost; if (s < ws) ws = s, w = (int) i; } }
		if (w >= 0 && best >= 0 && DEFS[best].cost > 1.8f * ws) { A.recycle (w); return; }
	}
	if (A.money > 1500 * A.star && A.beauty () < 14 * (float) A.star) { static const char *N[] = { "plant_c", "n_star", "n_heart", "n_play", "jukebox", "hero", "robot", "disco", "aquarium", "dino", "trophies", "n_insert", "bin", "n_ghost" }; int D = defOf (N[R.i (14)]); if (DEFS[D].level <= A.level && can (A.costOf (D))) tryPlace (D); }
}

int main (int n, char **a)
{
	int days = n > 1 ? atoi (a[1]) : 60; uint32_t seed = n > 2 ? (uint32_t) atoi (a[2]) : 1;
	bool fuzz = getenv ("FUZZ");
	R.s = seed * 7919 + 1; profile = getenv ("PROFILE") ? atoi (getenv ("PROFILE")) : 0; A.fresh ("Bot", seed, 0, 0, profile == 2);
	FILE *csv = getenv ("CSV") ? fopen (getenv ("CSV"), "w") : nullptr; if (csv) fprintf (csv, "seed,day,star,level,rep,money,games,snack,lots,wages,power,rent,other,guests,dishes,machines,staff,kwh,peak,cap,trips,outs,waste,bill,owed,stored,room\n");
	int at[6] = {}, tripsAll = 0, wasteAll = 0; int64_t dishesAll = 0; int bestStar = 1;
	int lv = 1, st = 1; double real = 0;
	for (int D = 0; D < days; D++) {
		float act = 0;
		while (!A.night) {
			A.tick (.1f), real += .1; act += .1f; if (getenv ("T")) for (auto &g : A.guests) if (g.inside) { static double tm[16][2]; tm[g.st][0] += .1; if (g.st == GS_WALK) tm[8 + g.next][0] += .1; static int c; if (++c % 300000 == 0) { for (int i = 0; i < 16; i++) printf ("%.0f ", tm[i][0] / A.stat[ST_GUESTS]); puts (""); } }
			if (act > 1.6f) {	// un geste toutes les 1,6 s
				act = 0;
				bool did = false;
				if (fuzz && R.i (3)) {
					int i = A.items.empty () ? 0 : R.i ((int) A.items.size ()); bool ok = (size_t) i < A.items.size () && A.items[(size_t) i].def >= 0;
					if (R.i (30) == 0) A.money += 20000 * A.star, A.parts += 20; if (R.i (60) == 0) A.addXp ((int) A.need (A.level)); if (R.i (400) == 0 && A.star < 5) A.star++;
					switch (R.i (24)) {
					case 0: if (ok) A.move (i, R.i (GW), R.i (GH), R.i (4)); break; case 1: if (ok && R.i (3) == 0) A.sell (i); break; case 2: if (ok && R.i (3) == 0) A.store (i); break; case 3: if (ok && R.i (3) == 0) A.recycle (i); break;
					case 4: case 5: case 6: A.place (R.i (NDEFS - 2), R.i (GW), R.i (GH), R.i (4)); break; case 7: A.hire (R.i (5)); break; case 8: if (R.i (4) == 0) A.fire (R.i (8)); break; case 9: A.launch (1 + R.i (5)); break;
					case 10: A.startGame (R.i (NGENRES), R.i (NTHEMES), R.i (NTOUCHES), R.i (3), A.games.empty () ? -1 : R.i ((int) A.games.size ()) - 1); break; case 11: if (!A.lots.empty ()) { int l = R.i ((int) A.lots.size ()); A.bid (l); if (R.i (2)) A.settle (l); } break;
					case 12: if (!A.stock.empty ()) { int s = R.i ((int) A.stock.size ()); A.place (A.stock[(size_t) s].def, R.i (GW), R.i (GH), R.i (4), 0, s); } break; case 13: A.buyRoom (R.i (NROOMS)); break;
					case 14: if (ok && A.items[(size_t) i].state == 2) A.debug (i, R.i (2)); break; case 15: if (!A.games.empty ()) A.copy (R.i ((int) A.games.size ())), A.sellLicence (R.i ((int) A.games.size ())); break;
					case 17: { int c[NGOODS]; for (int &k : c) k = R.i (4) ? 0 : R.i (5) - 1; A.order (c, R.i (NSUPPLIERS)); break; } case 18: if (ok) A.setOff (i, R.i (2)); break; case 19: A.askGrid (); if (R.i (4) == 0) A.shed (); break;
					case 20: A.buyLed (R.i (NROOMS)), A.buySolar (), A.buyGadget (1 + R.i (2)); break; case 21: A.toggleContract (1 << R.i (3)), A.assist = R.i (6) == 0, A.autoPay = R.i (3), A.autoOrder = R.i (4), A.cover = 1 + R.i (4), A.autoSup = R.i (NSUPPLIERS); break;
					case 22: A.payBill (R.i (3) - 1); if (R.i (3) == 0) A.money = R.i (3) * 1000; break; case 23: for (int &k : A.menu) if (R.i (3) == 0) k = R.i (NDISHES + 1) - 1; A.hold[R.i (NGOODS)] = R.i (6) - 1; break;
					case 16: { std::string s = A.save (); Hall h; if (!h.load (s)) return printf ("RELECTURE\n"), 1; std::string t = h.save (); size_t k = 0; while (k < s.size () && s[k] == t[k]) k++; h.guests.clear (); if (R.i (3) == 0) A = h; if (k < s.size () && s.compare (0, 60, t, 0, 60) == 0 && s.size () != t.size () && h.night) return printf ("DIFFÉRENT %zu\n", k), 1; break; }
					}
				}
				if (A.proj.dil >= 0) A.answer (R.i (2)), did = true;
				for (size_t i = 0; i < A.items.size () && !did; i++) if (A.items[i].def >= 0 && A.items[i].state == 1) A.tap ((int) i), did = true;
				for (size_t i = 0; i < A.items.size () && !did; i++) if (A.items[i].def >= 0 && A.items[i].state == 2) A.debug ((int) i, true), did = true;
				if (A.dark () && !did) { A.breaker (), did = true; if (!A.dark () && profile == 0 && A.trip == false && A.evNow != EV_POWER && A.kva > A.cap ()) A.shed (); }
				if (!did && A.offN () && A.d.peak < .7f * A.cap () && R.i (20) == 0) for (size_t i = 0; i < A.items.size (); i++) if (A.items[i].off) { A.setOff ((int) i, false); break; }
				for (size_t i = 0; i < A.items.size () && !did; i++) if (A.items[i].boxN > 18) { int k = 0; for (size_t j = 0; j < A.items.size () && k < 3; j++) if (A.items[j].boxN > 8) A.collect ((int) j, true), k++; did = true; }
				for (size_t i = 0; i < A.items.size () && !did; i++) if (A.items[i].def >= 0 && A.items[i].D ().seat == S_COUNTER) did = A.serve ((int) i);
				if (!did && !A.trash.empty () && R.i (2)) A.cleanAt (A.trash[0].p, 1, true), did = true;
				if (!did || R.i (6) == 0) shop ();
			}
			for (auto &e : A.ev) { trips += e.k == E_TRIP, outs += e.k == E_OUT; if (e.k == E_WASTE) wasteAll += (int) e.n; if (e.k == E_STAR) printf ("      *** étoile %d au jour %d, %.1f h\n", e.a, A.day, real / 3600); if (e.k == E_ROOM) printf ("      + %s\n", ROOMS[e.a].name); if (e.k == E_GAME) printf ("      jeu %s : %d\n", A.games[(size_t) e.a].name.c_str (), (int) e.n); if (getenv ("EV") && e.k == E_EVENTEND) printf ("      %s : %lld %s\n", EVENTS[e.a].name, (long long) e.n, e.s.c_str ()); }
			A.ev.clear ();
		}
		const DaySum &q = A.hist.back (); int mach = 0; for (auto &i : A.items) mach += i.machine ();
		if (A.level != lv || A.star != st || D % 5 == 4 || days <= 20) printf ("j%3d %4.1fh niv %2d %d* rép %.2f argent %7lld recette %6lld (jeux %lld snack %lld lots -%lld sal. -%lld cour. -%lld) clients %3d/%d heureux %d refusés %d parties %d | %d mach. %zu empl. %zu coins q %d/%d pièces %d charme %.0f obj %d\n", A.day, real / 3600, A.level, A.star, A.rep, (long long) A.money, (long long) q.in (), (long long) q.games, (long long) q.snack, (long long) q.lots, (long long) q.wages, (long long) q.power, q.guests, A.capacity (), q.happy, q.away, q.plays, mach, A.staff.size (), A.corners.size (), (int) std::count (A.questDone.begin (), A.questDone.end (), 1), NQUESTS, A.parts, A.beauty (), A.goalsDone ());
		lv = A.level, st = A.star;
		if (n > 4 && A.day % atoi (a[4]) == 0) { char nm[300]; snprintf (nm, sizeof nm, "%s%d.txt", a[3], A.day); FILE *f = fopen (nm, "w"); std::string s = A.save (); fwrite (s.data (), 1, s.size (), f), fclose (f); }
		if (csv) fprintf (csv, "%u,%d,%d,%d,%.2f,%lld,%lld,%lld,%lld,%lld,%lld,%lld,%lld,%d,%d,%d,%zu,%.0f,%.1f,%.1f,%d,%d,%d,%lld,%lld,%d,%d\n", seed, A.day, A.star, A.level, A.rep, (long long) A.money, (long long) q.games, (long long) q.snack, (long long) q.lots, (long long) q.wages, (long long) q.power, (long long) q.rent, (long long) q.other, q.guests, q.dishes, mach, A.staff.size (), q.kwh, q.peak, A.cap (), trips - tripsAll, outs, q.waste, (long long) (A.weekday () == 6 ? A.lastBill : 0), (long long) A.owed (), A.stored (), A.storeMax ());
		tripsAll = trips, outs = 0, dishesAll += q.dishes; if (A.star > bestStar) bestStar = A.star, at[bestStar] = A.day;
		if (A.money < 0 || A.overdue ()) A.borrow ();
		if (!A.bills.empty ()) A.payBill (0);
		A.nextDay ();
		if (A.money < -500 * A.star * A.star) { printf ("ruine au jour %d : %lld\n", A.day, (long long) A.money); }
	}
	if (csv) fclose (csv);
	printf ("FIN graine %u profil %d : étoiles %d %d %d %d, coupures %d, invendus %d sur %lld plats, argent %lld\n", seed, profile, at[2], at[3], at[4], at[5], trips, wasteAll, (long long) dishesAll, (long long) A.money);
	if (getenv ("CHECK")) { bool bad = !at[3] || at[3] > (profile == 1 ? 38 : 32) || (profile == 0 && trips > days / 5) || (profile == 2 && trips) || wasteAll > dishesAll / 12; if (bad) return puts ("HORS DES BORNES"), 1; }
	if (getenv ("Q")) for (auto &q : A.quests) printf ("quête %s\n", QUESTS[q.q].title);
	return 0;
}
