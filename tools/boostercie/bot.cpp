// bot.cpp -- Booster & Cie : un joueur automatique, pour régler l'équilibre sans image. Il joue la vraie simulation.
//   bot [jours] [graine] [préfixe des sauvegardes] [une tous les N jours]        FUZZ=1 : des gestes au hasard, pour chercher les fautes
#include "../../src/apps/boostercie/house.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
using namespace kv;
namespace kv { const char *tr (const char *f) { return f; } void sfx (const char *) {} }
static Rng R;

static bool okLayout () { for (auto &q : A.items) if (q.def >= 0 && !q.reach) return false; return true; }
static bool tryPlace (int def, int from = -1)
{
	const Def &d = DEFS[def];
	static int failed[256], failRev[256];	// (pas de place : on ne recherche pas à chaque geste)
	if (failed[def] == A.day && failRev[def] == A.rooms) return false;
	struct C { float s; int x, z, r; };
	std::vector<C> v;
	static bool acc[GH][GW]; memset (acc, 0, sizeof acc);
	for (auto &q : A.items) if (q.def >= 0) { for (auto &p : A.places (q)) if (p.ok && p.cz < GH) acc[p.cz][p.cx] = true; if (q.D ().seat >= S_COUNTER) for (int k = 0; k < 2; k++) { Place p = A.behind (q, k); if (p.ok && p.cz < GH) acc[p.cz][p.cx] = true; } }
	for (int z = 0; z < GH; z++) for (int x = 0; x < GW; x++) for (int rr = 0; rr < 4; rr++) {
		int r0 = A.autoRot (def, x, z, rr); if (r0 != rr || !A.canPlace (def, x, z, r0)) continue;
		Item q; q.def = def, q.x = x, q.z = z, q.r = r0;
		bool bad = false; float s = R.f (0, 1);
		if (!(d.flags & (FL_WALL | FL_RUG))) for (int j = z; j < z + q.d (); j++) for (int i = x; i < x + q.w (); i++) bad |= acc[j][i];
		auto P = A.places (q); int ok = 0; for (auto &p : P) ok += p.ok;
		if (bad || (!P.empty () && ok < (int) std::min<size_t> (P.size (), 2))) continue;
		if (d.seat >= S_COUNTER && !A.behind (q, 0).ok) continue;
		for (auto &o : A.items) if (o.def >= 0) { float l = hypotf (o.mid ().x - q.mid ().x, o.mid ().y - q.mid ().y); if (q.mach () && o.mach () && l < 2.3f) s += 3; if (d.beauty && o.def == def && l < 5 && d.cat == K_DECOR) s -= 2; if (d.seat == S_PAIR && o.table () && l < 2) s -= 1; }
		int back = (r0 + 2) & 3; s += A.edge (x, z, back) ? 1.5f : 0;
		v.push_back ({ s, x, z, r0 });
	}
	std::sort (v.begin (), v.end (), [] (const C &a, const C &b) { return a.s > b.s; });
	int tries = 0;
	for (auto &c : v) {
		if (tries++ > 5) break;
		House b = A;
		int i = A.place (def, c.x, c.z, c.r, from);
		if (i >= 0 && okLayout ()) return true;
		A = b;
	}
	failed[def] = A.day, failRev[def] = A.rooms;
	return false;
}

static void shop ()
{
	for (size_t i = 0; i < A.quests.size (); i++) if (A.questReady (A.quests[i])) { A.claim ((int) i); break; }
	if (A.starReady ()) A.nextStar ();
	for (int i = 0; i < (int) A.stock.size (); i++) if (tryPlace (A.stock[(size_t) i].def, i)) break;
	int64_t res = 60 * A.star; for (auto &w : A.staff) res += w.wage ();
	auto can = [&] (int64_t c) { return A.money - res >= c; };
	// les extensions d'abord
	Project &p = A.proj;
	if (p.phase == PH_READY) {
		if (p.more < 1 + (A.star > 2) && can (A.polishCost () * 3)) { A.polish (); return; }
		int paper = 0; for (int i = 0; i < NPAPERS; i++) if (PAPERS[i].level <= A.level && can (A.runCost (A.runQty (1), i) * 5 / 4)) paper = i;
		for (int k : { 1, 0 }) if (A.runCost (A.runQty (k), paper) <= A.money - 60) { A.print (k, paper); return; }
	}
	int l = A.latest (), wait = 0; for (auto &j : A.jobs) wait += j.kind == 0;
	if (p.phase == PH_NONE && !wait && (l < 0 || A.day - A.exts[(size_t) l].day >= 2 || A.day == 1)) {
		int size = A.star > 2 ? 2 : A.level > 6 ? 1 : 0;
		if (can (A.projCost (size, 1) * 3 / 2)) {
			int th = R.i (NTHEMES), in = R.i (NINTENTS), to = R.i (NTOUCHES);
			for (int k = 0; k < 8; k++) { int t = R.i (NTHEMES), i = R.i (NINTENTS); bool rec = false; for (auto &e : A.exts) rec |= e.theme == t && A.day - e.day < 13; if (A.known[t][i] == 4 && !rec) th = t, in = i; }
			for (int k = 0; k < NTOUCHES; k++) if (TOUCHES[k].with[in] > TOUCHES[to].with[in] && R.i (2)) to = k;
			int par = -1; for (size_t e = 0; e < A.exts.size (); e++) if (A.exts[e].score > 74 && A.day - A.exts[e].day > 7 && A.exts[e].part < 2 && R.i (3) == 0) par = (int) e, th = A.exts[e].theme, in = A.exts[e].intent;
			A.startExt (th, in, to, size, par, "");
			return;
		}
	}
	if (p.phase == PH_DEV && A.ideas > A.geniusCost () + 14) A.genius ();
	if (l >= 0 && !A.extJob (l) && (float) A.exts[(size_t) l].stock < A.dayDemand () * 1.5f && A.jobs.size () < 2 && A.interest (A.exts[(size_t) l]) > .35f && A.runCost (A.runQty (0), A.exts[(size_t) l].paper) * 2 < A.money) { A.reprint (l, 0); return; }
	for (size_t i = 0; i < A.orders.size (); i++) { if (!A.orders[i].state && (A.orders[i].kind ? A.jobs.size () < 2 : A.palletN () > A.orders[i].n * 3 / 2)) { A.accept ((int) i); return; } if (A.orders[i].state && A.truck < 0 && A.canShip (A.orders[i])) { A.ship ((int) i); return; } }
	// ce qu'une quête demande
	for (auto &q : A.quests) for (int k = 0; k < 3; k++) {
		const Goal &g = QUESTS[q.q].g[k];
		if (!g.text || A.value (g, &q, k) >= g.n) continue;
		if (g.stat == S_HAVE) { int D = defOf (g.what); if (DEFS[D].cat == K_PLAY && !A.open (R_PLAY)) continue; if (DEFS[D].level <= A.level && can (A.costOf (D)) && tryPlace (D)) return; if (DEFS[D].level <= A.level && A.money < A.costOf (D) + res && A.costOf (D) < 4000 * A.star) return; }
		if (g.stat == ST_DECOR || g.stat == S_BEAUTY) { static const char *N[] = { "plant_a", "poster0", "n_star", "plant_c", "lamp", "bunting", "banner", "knight", "dragon" }; int D = defOf (N[R.i (9)]); if (DEFS[D].level <= A.level && can (A.costOf (D))) { tryPlace (D); return; } }
	}
	int have[NTRADES] = {}; for (auto &w : A.staff) have[w.trade]++;
	int want[NTRADES] = { A.count ("till") + A.shelves () / 9, 1 + A.countFam (M_PRESS) - 1 + A.star / 2, A.count ("desk_c"), A.count ("desk_a"), A.tables () / 8 + (A.level > 9), A.star > 2, A.level > 9 };
	for (int T = 0; T < NTRADES; T++) for (size_t c = 0; c < A.cand.size (); c++) if (A.cand[c].trade == T && TRADES[T].level <= A.level && A.money > A.cand[c].wage () * 7 && have[T] < want[T]) if (A.hire ((int) c)) return;
	for (int k = 1; k < NROOMS; k++) if (A.roomReady (k) && can (A.roomCost (k))) { A.buyRoom (k); return; }
	int64_t saving = 0; for (int k = 1; k < NROOMS; k++) if (A.roomReady (k)) { int64_t c = A.roomCost (k); if (!saving || c < saving) saving = c; }
	for (int e : { EV_CHAMP, EV_THEME, EV_TOURNEY, EV_PREVIEW, EV_SIGN, EV_DRAW, EV_OPEN }) if (A.canLaunch (e) && A.t > 60 && can (A.eventCost (e) * 2)) { A.launch (e); break; }
	auto want1 = [&] (const char *id, int n, int64_t f = 1) { int D = defOf (id); if (DEFS[D].level <= A.level && A.count (id) < n && can (A.costOf (D) * f)) return tryPlace (D); return false; };
	if (want1 ("till", A.d.guests > 90 ? 1 + A.star / 2 : 1) || want1 ("desk_a", 1 + (A.star > 2)) || want1 ("desk_c", 1 + (A.star > 3), 2)) return;
	for (const char *n : { "ideas", "testtab", "coffee", "lightbox", "library", "paper", "qc", "limit", "board" }) if (!(!strcmp (n, "board") && !A.open (R_PLAY)) && want1 (n, 1, 2)) return;
	if (A.palletN () > A.palletMax () * 3 / 4 && (want1 ("pallet_b", 6) || want1 ("pallet", 9))) return;
	// la presse suit la demande
	{
		float dem = A.dayDemand () * 1.4f + (float) (A.star > 1 ? 60 * A.star * A.star : 0);
		for (int f = M_PRESS; f <= M_PACK; f++) { float cap = 0; for (auto &q : A.items) if (q.mach () && q.D ().fam == f) cap += (float) q.D ().cap * 280 / q.D ().dur; if (cap < dem) { static const char *N[3][3] = { { "press_c", "press_b", "press_a" }, { "cut_c", "cut_b", "cut_a" }, { "pack_c", "pack_b", "pack_a" } }; for (auto n : N[f - M_PRESS]) if (want1 (n, 5, 2)) return; } }
	}
	if (want1 ("vending", 1 + A.star / 2, 2) || want1 ("cookies", 1, 2) || want1 ("buvette", 1 + A.star / 3, 2) || want1 ("icecart", 1, 2)) return;
	for (auto &q : A.items) if (q.def >= 0 && (q.shelf () || q.table () || q.mach ()) && A.ideas > 12) for (int s = 0; s < 3; s++) { int64_t c; if (!(q.up >> s & 1) && A.upCost (q, s, c) <= A.ideas - 8 && can (c * 2)) { A.upgrade ((int) (&q - &A.items[0]), s); return; } }
	if (saving && A.shelves () + A.tables () > 5 + A.level && A.money > saving / 3) return;
	int best = -1; float bs = 0;
	for (int i = 0; i < NDEFS; i++) { const Def &d = DEFS[i]; Item q; q.def = i; if (d.level > A.level || !(q.shelf () || q.table ()) || !can (A.costOf (i)) || (q.table () && !A.open (R_PLAY)) || (d.flags & FL_WATCH && A.count (d.id))) continue; int n = A.count (d.id); float s = powf ((float) d.fun, 1.5f) * (q.table () ? 9 : 14) / powf ((float) d.cost, .4f) / (1 + 1.0f * (float) n) * (1.0f + (q.shelf () && A.countFam (d.fam) == 0)); if (s > bs) bs = s, best = i; }
	bool full = false;
	if (best >= 0) { if (tryPlace (best)) return; full = true; }
	if (full && A.t > 100) {	// remplacer le plus faible
		int w = -1; float ws = 1e9f; for (size_t i = 0; i < A.items.size (); i++) { auto &q = A.items[i]; if (q.def >= 0 && q.D ().cat == DEFS[best].cat && (q.shelf () || q.table ()) && q.age > 2) { float s = (float) q.D ().cost; if (s < ws) ws = s, w = (int) i; } }
		if (w >= 0 && DEFS[best].cost > 1.8f * ws) { A.sell (w); return; }
	}
	if (A.money > 900 * A.star && A.beauty () < 14 * (float) A.star) { static const char *N[] = { "plant_c", "n_star", "n_cards", "n_open", "frames", "bunting", "knight", "bigpack", "aquarium", "dragon", "trophies", "sofa", "bin", "banner" }; int D = defOf (N[R.i (14)]); if (!(DEFS[D].cat == K_PLAY && !A.open (R_PLAY)) && DEFS[D].level <= A.level && can (A.costOf (D))) tryPlace (D); }
}

static void fuzz ()
{
	int i = A.items.empty () ? 0 : R.i ((int) A.items.size ()); bool ok = (size_t) i < A.items.size () && A.items[(size_t) i].def >= 0;
	if (R.i (30) == 0) A.money += 20000 * A.star, A.ideas += 20;
	if (R.i (60) == 0) A.addXp ((int) A.need (A.level));
	if (R.i (400) == 0 && A.star < 5) A.star++;
	switch (R.i (22)) {
	case 0: if (ok) A.move (i, R.i (GW), R.i (GH), R.i (4)); break; case 1: if (ok && R.i (3) == 0) A.sell (i); else if (ok) A.setPin (i, R.i ((int) A.exts.size () + 1) - 1); break; case 2: if (ok && R.i (3) == 0) A.store (i); break; case 3: if (ok) A.upgrade (i, R.i (3)); break;
	case 4: case 5: case 6: A.place (R.i (NDEFS - 1), R.i (GW), R.i (GH), R.i (4)); break; case 7: A.hire (R.i (NTRADES)); break; case 8: if (R.i (4) == 0) A.fire (R.i (8)); break; case 9: A.launch (1 + R.i (7)); break;
	case 10: A.startExt (R.i (NTHEMES), R.i (NINTENTS), R.i (NTOUCHES), R.i (3), A.exts.empty () ? -1 : R.i ((int) A.exts.size ()) - 1, ""); break;
	case 11: if (R.i (2)) A.print (R.i (3), R.i (3)); else if (R.i (3) == 0) A.drop (); else A.polish (); break;
	case 12: if (!A.stock.empty ()) { int s = R.i ((int) A.stock.size ()); A.place (A.stock[(size_t) s].def, R.i (GW), R.i (GH), R.i (4), s); } break; case 13: A.buyRoom (R.i (NROOMS)); break;
	case 14: A.reprint (R.i ((int) A.exts.size ()), R.i (3)); break; case 15: if (!A.orders.empty ()) { int o = R.i ((int) A.orders.size ()); if (A.orders[(size_t) o].state) A.ship (o); else A.accept (o); } break;
	case 16: A.genius (); break; case 17: if (ok) A.refill (i, true), A.push (i, true); break; case 18: if (!A.guests.empty ()) A.catch_ (A.guests[(size_t) R.i ((int) A.guests.size ())].id, true); break; case 19: A.price[R.i (3)] = R.i (3); break; case 20: A.tell (R.i (2)); break;
	case 21: { std::string s = A.save (); House h; if (!h.load (s)) { printf ("RELECTURE\n"); exit (1); } h.guests.clear (); std::string t = h.save (); if (h.night && s != t) { size_t k = 0; while (k < s.size () && s[k] == t[k]) k++; printf ("DIFFÉRENT %zu\n", k); exit (1); } if (R.i (3) == 0) A = h; break; }
	}
}

int main (int n, char **a)
{
	int days = n > 1 ? atoi (a[1]) : 60; uint32_t seed = n > 2 ? (uint32_t) atoi (a[2]) : 1;
	bool fz = getenv ("FUZZ"), lazy = getenv ("LAZY");
	R.s = seed * 7919 + 1; A.fresh ("Bot", seed);
	int lv = 1, st = 1, bad = 0, sc = 0; double real = 0, st_[16] = {};
	for (int D = 0; D < days; D++) {
		float act = 0;
		while (!A.night) {
			A.tick (.1f), real += .1; act += .1f;
			if (getenv ("T")) for (auto &g : A.guests) if (g.inside) st_[g.st] += .1;
			if (act > (lazy ? 4 : 1.6f)) {	// un geste toutes les 1,6 s
				act = 0;
				bool did = false;
				if (fz && R.i (3)) fuzz ();
				if (A.proj.dil >= 0) A.answer (R.i (2)), did = true;
				if (A.news.story >= 0 && !did && R.i (4) == 0) A.tell (R.i (2)), did = true;
				for (auto &g : A.guests) if (!did && (g.shady == SH_WEIGH || g.shady == SH_SCALP) && g.inside) { did = true; bool k = A.catch_ (g.id, true); if (k) bad++; else did = false; break; }
				for (size_t i = 0; i < A.items.size () && !did; i++) if (A.items[i].def >= 0 && A.items[i].state == 1) A.tap ((int) i), did = true;
				for (size_t i = 0; i < A.items.size () && !did; i++) if (A.items[i].boxN > 14) { int k = 0; for (size_t j = 0; j < A.items.size () && k < 3; j++) if (A.items[j].boxN > 6) A.collect ((int) j, true), k++; did = true; }
				for (size_t i = 0; i < A.items.size () && !did; i++) if (A.canRefill (A.items[i])) { int k = 0; for (size_t j = 0; j < A.items.size () && k < 3; j++) if (A.canRefill (A.items[j])) A.refill ((int) j, true), k++; did = true; }
				for (size_t i = 0; i < A.items.size () && !did; i++) if (A.items[i].def >= 0 && A.items[i].mach () && A.items[i].out >= A.items[i].D ().cap) did = A.push ((int) i, true);
				if (!did && !A.trash.empty () && R.i (2)) A.cleanAt (A.trash[0].p, 1, true), did = true;
				for (size_t i = 0; i < A.items.size () && !did; i++) if (A.items[i].def >= 0 && A.items[i].till ()) did = A.serve ((int) i);
				if (!did || R.i (5) == 0) shop ();
			}
			for (auto &e : A.ev) {
				if (e.k == E_STAR) printf ("      *** étoile %d au jour %d, %.1f h\n", e.a, A.day, real / 3600);
				if (e.k == E_ROOM) printf ("      + %s\n", ROOMS[e.a].name);
				if (e.k == E_OUT) { const Ext &x = A.exts[(size_t) e.a]; printf ("      sortie « %s » %s/%s : %d (%.2f %.2f %.2f h %.2f)\n", x.name.c_str (), THEMES[x.theme].name, INTENTS[x.intent].name, (int) e.n, x.fun, x.art, x.bal, x.hype); }
				if (getenv ("EV")) { if (e.k == E_EVENTEND) printf ("      %s : %lld %s\n", EVENTS[e.a].name, (long long) e.n, e.s.c_str ()); if (e.k == E_NEWS) printf ("      histoire : %s (%s)\n", STORIES[e.a].text, A.newsCard () ? A.newsCard ()->name.c_str () : ""); if (e.k == E_FIND) printf ("      %s\n", e.s.c_str ()); }
			}
			A.ev.clear ();
		}
		const DaySum &q = A.hist.back ();
		if (A.level != lv || A.star != st || D % 5 == 4 || days <= 20) printf ("j%3d %4.1fh n%2d %d* rép %.2f %7lld | recette %5lld (mag %lld jeu %lld com %lld) -m %lld -pap %lld -sal %lld -cour %lld | clients %3d/%d ♥%d ref %d manq %d | boost %d stock %d parties %d ray %d tab %d empl %zu q %d id %d charme %.0f obj %d/%d vil %d sem %lld/%lld\n", A.day, real / 3600, A.level, A.star, A.rep, (long long) A.money, (long long) q.in (), (long long) q.shop, (long long) q.play, (long long) q.trade, (long long) q.goods, (long long) q.paper, (long long) q.wages, (long long) q.power, q.guests, A.capacity (), q.happy, q.away, q.miss, q.boost, A.palletN (), q.games, A.shelves (), A.tables (), A.staff.size (), (int) std::count (A.questDone.begin (), A.questDone.end (), 1), A.ideas, A.beauty (), A.goalsDone (), A.starLevel (), bad, (long long) A.weekG, (long long) A.rivalG);
		lv = A.level, st = A.star; (void) sc;
		if (n > 4 && A.day % atoi (a[4]) == 0) { char nm[300]; snprintf (nm, sizeof nm, "%s%d.txt", a[3], A.day); FILE *f = fopen (nm, "w"); std::string s = A.save (); fwrite (s.data (), 1, s.size (), f), fclose (f); }
		if (A.money < 0) A.borrow ();
		A.nextDay ();
		if (A.money < -500 * A.star * A.star) printf ("ruine au jour %d : %lld\n", A.day, (long long) A.money);
	}
	if (getenv ("Q")) for (auto &q : A.quests) printf ("quête %s\n", QUESTS[q.q].title);
	if (getenv ("T")) { static const char *N[] = { "marche", "file", "rayon", "caisse", "jeu", "achète", "mange", "assis", "regarde", "public", "dehors" }; for (int i = 0; i < 11; i++) printf ("%s %.0f  ", N[i], st_[i] / (double) A.stat[ST_GUESTS]); puts (""); }
	return 0;
}
