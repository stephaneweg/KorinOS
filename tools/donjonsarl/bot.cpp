// bot.cpp -- Donjon SARL : un joueur automatique, pour régler l'équilibre sans image. Il joue la vraie simulation.
//   bot [jours] [graine] [préfixe des sauvegardes] [une tous les N jours]        FUZZ=1 : des gestes au hasard, pour chercher les fautes
//   LAZY=1 : un joueur qui ne remet presque rien en place
#include "../../src/apps/donjonsarl/dungeon.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
using namespace kv;
namespace kv { const char *tr (const char *f) { return f; } void sfx (const char *) {} }
static Rng R; static bool lazy;

static float score ()	// ce que vaudrait le parcours pour un public moyen
{
	float tot = 0; int n = 0; auto p = A.course ();
	for (int t = 0; t < NTYPES; t++) if (TYPES[t].star <= A.star) {
		Track k; float s = 0, b = 0, l = 0;
		for (size_t i = 0; i < p.size (); i++) { const Room &q = A.room[p[i].slot]; l = A.fun (q.def, q.level, q.notch, t, TYPES[t].courage, k, A.extra (p[i].slot) + (A.chainAt (p, i) >= 0 ? 9 : 0), i + 1 == p.size ()); s += l, b = std::max (b, l); }
		tot += p.empty () ? 0 : .5f * s / (float) p.size () + .25f * b + .25f * l, n++;
	}
	return tot / (float) std::max (1, n) + A.ticket (p) * .02f;
}
static void arrange ()	// quelques échanges, on garde ce qui plaît
{
	float s = score ();
	for (int i = 0; i < 14; i++) {
		int a = R.i (NSLOT), b = R.i (NSLOT); if (a == b || !A.owned (a) || !A.owned (b) || A.busy (a) || A.busy (b)) continue;
		std::swap (A.room[a], A.room[b]); float q = score (); std::swap (A.room[a], A.room[b]);
		if (q > s + .3f && A.swap (a, b)) s = q;
	}
	for (int i = 0; i < NSLOT; i++) if (A.room[i].def >= 0) for (int k = 0; k < 3; k++) { int o = A.room[i].notch; A.room[i].notch = k; float q = score (); if (q > s + .2f) s = q; else A.room[i].notch = o; }
}
static void shop ()
{
	for (size_t i = 0; i < A.quests.size (); i++) if (A.questReady (A.quests[i])) { A.claim ((int) i); break; }
	if (A.starReady ()) A.nextStar ();
	int64_t res = 60 * A.star * A.star; for (auto &w : A.staff) res += A.wage (w);
	auto can = [&] (int64_t c) { return A.money - res >= c; };
	// ce qu'une quête demande
	auto place = [&] (int kind) { for (int k = 0; k < A.cols * 2; k++) if (A.place[k].def < 0 && can (A.placeCost (kind)) && A.setPlace (kind == PK_TUNNEL ? 0 : k, kind)) return true; return false; };
	auto room = [&] (int d) {
		if (ROOMS[d].level > A.level || !can (A.costOf (d)) || A.count (d)) return false;
		for (auto &q : A.store) if (q.def == d) return false;
		int best = -1; float bs = -1; for (int s = 0; s < NSLOT; s++) if (A.owned (s) && !A.busy (s)) { float v = A.room[s].def < 0 ? 100 : 50 - ROOMS[A.room[s].def].value * (float) A.room[s].level; if (v > bs) bs = v, best = s; }
		return best >= 0 && A.install (best, d);
	};
	for (auto &q : A.quests) for (int k = 0; k < 3; k++) {
		const Goal &g = QUESTS[q.q].g[k]; if (!g.text || A.value (g, &q, k) >= g.n) continue;
		if (g.stat == S_HAVE) { room (roomOf (g.what)); for (size_t i = 0; i < A.store.size (); i++) if (A.store[i].def == roomOf (g.what)) for (int s = 0; s < NSLOT; s++) if (A.owned (s) && !A.busy (s)) { A.install (s, 0, (int) i); break; } }
		if (g.stat == S_PLACE) for (int i = 0; i < NPLACES; i++) if (!strcmp (PLACES[i].id, g.what)) place (i);
		if (g.stat == ST_EVENTS) for (int e = 1; e < NEVENTS; e++) if (EVENTS[e].launched && A.canLaunch (e) && can (A.eventCost (e) * 2)) { A.launch (e); break; }
	}
	if (A.star >= 2 && A.tavern < A.star - 1 && can (A.tavernCost ())) A.buyTavern ();
	if (A.star >= 3 && A.shop < A.star - 2 && can (A.shopCost ())) A.buyShop ();
	if (A.cols < std::min (NCOL, A.star + 2) && A.courseN () >= A.cols * 2 && can (A.colCost ())) A.dig ();
	if ((int) A.staff.size () < A.staffMax () && R.f () < .3f) {
		int c[NTRADES] = {}; for (auto &w : A.staff) c[w.trade]++;
		int want = c[T_SETTER] * 3 <= A.courseN () - 2 ? T_SETTER : c[T_HOST] < (A.tavern > 0) + (A.shop > 0) ? T_HOST : c[T_STAR] < 1 ? T_STAR : T_ACTOR;
		for (size_t i = 0; i < A.cand.size (); i++) if (A.cand[i].trade == want && TRADES[want].level <= A.level && can (A.wage (A.cand[i]) * 4)) { A.hire ((int) i); break; }
	}
	int empty = 0; for (int s = 0; s < NSLOT; s++) empty += A.owned (s) && A.room[s].def < 0;
	std::vector<int> v; for (int d = 0; d < NROOMDEFS; d++) if (ROOMS[d].level <= A.level && !A.count (d)) v.push_back (d);
	std::sort (v.begin (), v.end (), [] (int a, int b) { return ROOMS[a].value > ROOMS[b].value; });
	for (int d : v) { if (!empty && ROOMS[d].value < 5) break; float weak = 99; for (auto &q : A.room) if (q.def >= 0) weak = std::min (weak, A.valueOf (q)); if (!empty && ROOMS[d].value <= weak * 1.2f) break; if (room (d)) { arrange (); break; } }
	if (A.star >= 2) for (int k : { PK_LODGE, PK_WORKSHOP, PK_VAULT, PK_CANTEEN, PK_INFIRMARY, PK_COSTUMES, PK_CONTROL, PK_COMPLAINTS, PK_SCHOOL }) if (PLACES[k].level <= A.level && can (A.placeCost (k) * 2) && (PLACES[k].local ? A.countPlace (k) * 3 < A.cols : !A.countPlace (k))) { place (k); break; }
	if (!empty && R.f () < .4f) for (int s = 0; s < NSLOT; s++) if (A.room[s].def >= 0 && A.room[s].level < std::min (3, A.star) && can (A.upCost (A.room[s]) * 2)) { A.upgrade (s); break; }
}

static void fuzz (int n)
{
	for (int i = 0; i < n; i++) {
		int a = R.i (NSLOT + 2) - 1, b = R.i (NSLOT + 2) - 1;
		switch (R.i (30)) {
		case 0: A.install (a, R.i (NROOMDEFS + 2) - 1); break; case 1: A.swap (a, b); break; case 2: A.stash (a); break; case 3: A.install (a, 0, R.i ((int) A.store.size () + 1)); break; case 4: A.sell (R.i ((int) A.store.size () + 1)); break; case 5: A.upgrade (a); break;
		case 6: A.setPlace (R.i (14) - 1, R.i (NPLACES + 1)); break; case 7: A.clearPlace (R.i (14) - 1); break; case 8: if (R.i (20) == 0) A.dig (); break; case 9: A.buyTavern (), A.buyShop (); break; case 10: A.setStone (R.i (7) - 1); break;
		case 11: A.hire (R.i (10) - 1); break; case 12: A.fire (R.i (10) - 1); break; case 13: A.assign (R.i (10) - 1, a); break; case 14: A.diversion (); break; case 15: A.tapMonster (), A.breaker (); break; case 16: A.payStrike (); break; case 17: A.launch (1 + R.i (NEVENTS - 1)); break;
		case 18: A.answer (R.i (2)); break; case 19: A.claim (R.i (4)); break; case 20: A.nextStar (); break; case 21: if (a >= 0 && a < NSLOT) A.prompt (a); break; case 22: A.price = R.i (3); break; case 23: if (a >= 0 && a < NSLOT && A.room[a].def >= 0) A.room[a].notch = R.i (3); break;
		case 24: { std::string s = A.save (); static Dungeon k; if (!k.load (s) || k.save () != s) { std::string u = k.save (); size_t d = 0; while (d < s.size () && d < u.size () && s[d] == u[d]) d++; printf ("RELECTURE DIFFÉRENTE à %zu : %s\n   au lieu de %s\n", d, u.substr (d > 60 ? d - 60 : 0, 160).c_str (), s.substr (d > 60 ? d - 60 : 0, 160).c_str ()); exit (1); } if (R.i (6) == 0) A = k; break; }
		case 25: if (A.night) A.nextDay (); break; case 26: A.money += 5000, A.addXp (30); break; case 27: A.borrow (); break;
		default: A.sweep ({ R.f (0, 36), R.f (0, 19) }, 1.5f); break;
		}
		if (A.level < 30 && R.i (200) == 0) A.level++; if (A.star < 5 && R.i (900) == 0) A.star++;
		A.ev.clear ();
	}
}

int main (int n, char **a)
{
	int days = n > 1 ? atoi (a[1]) : 30; uint32_t seed = n > 2 ? (uint32_t) atoi (a[2]) : 5; lazy = getenv ("LAZY"); int every = n > 4 ? atoi (a[4]) : 0;
	R = Rng (seed + 99);
	A.fresh ("Essai", seed);
	if (getenv ("FUZZ")) { for (int i = 0; i < days * 1200; i++) { A.tick (R.i (40) ? .05f : .1f); if (i % 3 == 0) fuzz (1 + R.i (3)); } printf ("fuzz : %d jours, niveau %d, étoile %d, ok\n", A.day, A.level, A.star); return 0; }
	float think = 0, react = 0; int st = A.star; std::vector<std::pair<int, float>> todo;
	printf ("jour niv ét salles gr hér ravis  note  recette taverne boutique  salaires    argent  rép  chaîn quêtes\n");
	for (int day = 0; day < days; day++) {
		if (day) A.nextDay ();
		if (A.dil >= 0) A.answer (R.i (2));
		arrange ();
		while (!A.night) {
			A.tick (.05f);
			if ((think -= .05f) <= 0) think = 4, shop ();
			if ((react -= .05f) <= 0) {	// la main : une salle toutes les 1,6 s
				react = lazy ? 9 : 1.6f; int slot = -1, m = 0; for (int s = 0; s < NSLOT; s++) { int k = A.doable (s); if (k > m && A.room[s].group <= 0) m = k, slot = s; }
				if (slot >= 0) for (size_t i = A.chores.size (); i--; ) if (i < A.chores.size () && A.chores[i].slot == slot) A.sweep (A.chores[i].p, .5f);
				for (int s = 0; s < NSLOT; s++) if (A.room[s].prompt > 0 && R.f () < .7f) A.prompt (s);
				for (auto &g : A.groups) if (g.doubt > 55 && A.divert <= 0 && !lazy) A.diversion ();
			}
			if (A.evNow == EV_BLACKOUT && R.f () < .02f) A.breaker (); if (A.evNow == EV_MONSTER && R.f () < .02f) A.tapMonster ();
			for (auto &e : A.ev) if (e.k == E_STAR) printf ("  ---- étoile %d au jour %d (%.1f h)\n", e.a, A.day, A.played / 3600);
			A.ev.clear ();
		}
		const DaySum &d = A.hist.back ();
		if (day < 12 || day % 5 == 4 || st != A.star) printf ("%4d %3d %2d %3d %5d %3d %4d %5.2f %8lld %7lld %7lld %8lld %10lld %5.2f %4d %5d  %.1f h\n", A.day, A.level, A.star, A.courseN (), d.groups, d.heroes, d.happy, (double) d.stars / std::max (1, d.notes), (long long) d.tickets, (long long) d.tavern, (long long) d.shop, (long long) (d.wages + d.upkeep), (long long) A.money, A.rep, (int) A.stat[ST_CHAINS], (int) std::count (A.questDone.begin (), A.questDone.end (), 1), A.played / 3600);
		st = A.star;
		if (every && n > 3 && day % every == 0) { std::string p = std::string (a[3]) + std::to_string (A.day) + ".txt"; if (FILE *f = fopen (p.c_str (), "w")) { std::string s = A.save (); fwrite (s.data (), 1, s.size (), f); fclose (f); } }
	}
	printf ("KO %lld, démasqués %lld, soufflés %lld, chutes %lld, semaines %lld/%d\n", (long long) A.stat[ST_KO], (long long) A.stat[ST_CAUGHT], (long long) A.stat[ST_PROMPTS], (long long) A.stat[ST_FALLS], (long long) A.stat[ST_WEEKS], A.weeks);
	for (auto &q : A.quests) { printf ("quête en cours : %s", QUESTS[q.q].title); for (int k = 0; k < 3; k++) if (QUESTS[q.q].g[k].text) printf ("  %lld/%lld", (long long) A.value (QUESTS[q.q].g[k], &q, k), (long long) QUESTS[q.q].g[k].n); printf ("\n"); }
	if (A.star < 5) for (auto &g : STARS[A.star].g) printf ("  %s : %lld\n", g.text, (long long) A.value (g));
}
