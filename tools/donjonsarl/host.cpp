// host.cpp -- Donjon SARL sur le banc d'essai Linux, conduit par un script sur l'entrée (coordonnées : 720 de haut).
//   wait s | move x y | down | up | click x y | rclick x y | wclick x z | wdrag x0 z0 x1 z1 (cases du donjon) | wheel n | fixes | fix (clic sur chaque bulle) | key c|code
//   panel n [a b] | tab n | half h | at x z | hour h | sel n | mode n | room n | place n | plan | give | level n | load f | event n | shot f.ppm | selftest | state
#include "../korinville/host_egl.h"
#include "state.h"
#include <string.h>
#include <chrono>
#include <iostream>
#include <sstream>
using namespace kv;

int main (int n, char **a)
{
	int W_ = n > 1 ? atoi (a[1]) : 1280, H_ = n > 2 ? atoi (a[2]) : 720;
	if (!hostGL (W_, H_)) return puts ("pas de GL"), 1;
	GameHost h;
	h.flat = getenv ("FLAT") != nullptr;
	h.data = n > 3 ? a[3] : "data", h.saves = n > 4 ? a[4] : "/tmp/djsaves", h.lang = n > 5 ? a[5] : "fr", h.unixTime = 1.8e9;
	std::string err, l;
	if (!gameInit (h, err)) return printf ("init : %s\n", err.c_str ()), 1;
	double t = 0;
	auto run = [&] (double s, double step = 1 / 11.0) { for (double e = t + s; t < e;) {
		t += step; auto b = std::chrono::steady_clock::now (); gameFrame (W_, H_, t, (int) hostFbo), glFinish ();
		if (getenv ("TIMES")) fprintf (stderr, "%.0f ", std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now () - b).count ());
	} };
	auto mv = [&] (float x, float y) { gameMouse (x * U.s, y * U.s); };
	auto at = [&] (float x, float z) { v2 q = G.project ({ OX + x, 0, OZ + z }); gameMouse (q.x, q.y); };
	run (0.3);
	while (std::getline (std::cin, l)) {
		std::istringstream i (l); std::string c; i >> c; float x = 0, y = 0, z = 0, w = 0;
		if (c == "wait") i >> x, run (x);
		else if (c == "move") i >> x >> y, mv (x, y), run (0.1);
		else if (c == "down") gameButton (0, true), run (0.05);
		else if (c == "up") gameButton (0, false), run (0.05);
		else if (c == "click" || c == "rclick") { int b = c[0] == 'r'; i >> x >> y, mv (x, y), run (0.05), gameButton (b, true), run (0.05), gameButton (b, false), run (0.1); }
		else if (c == "wclick" || c == "wdrag") { i >> x >> y; at (x, y), run (0.12), gameButton (0, true), run (0.1); if (c == "wdrag") { i >> z >> w; for (int k = 1; k <= 12; k++) at (x + (z - x) * (float) k / 12, y + (w - y) * (float) k / 12), run (0.1); } gameButton (0, false), run (0.2); }
		else if (c == "fixes") printf ("bulles %zu, à ranger %zu, fiche %d, panneau %d\n", P.fixes.size (), A.chores.size (), P.sel, P.panel);
		else if (c == "fix") {	// clic au milieu de chaque bulle : une chose de moins, sans fiche ouverte
			int bad = 0, n = (int) P.fixes.size (); for (int k = 0; k < n && !P.fixes.empty (); k++) { Bub b = P.fixes[0]; mv (b.p.x, b.p.y), run (.02, .02); gameButton (0, true), run (.02, .02), gameButton (0, false), run (.02, .02); for (auto &q : A.chores) bad += q.id == b.slot; bad += P.sel >= 0 || P.panel != PN_NONE; }
			printf ("fix : %d clics, %d faute(s)\n", n, bad);
		}
		else if (c == "wheel") i >> x, gameWheel (x), run (0.4);
		else if (c == "key") { std::string k; i >> k; int v = k.size () > 1 ? atoi (k.c_str ()) : k[0]; gameKey (v, (unsigned) v, true), run (0.05), gameKey (v, 0, false), run (0.05); }
		else if (c == "panel") i >> x, P.open ((int) x), P.arg = P.arg2 = 0, i >> P.arg >> P.arg2, run (P.arg2 == 77 ? 4 : 0.8);
		else if (c == "caps") i >> x, gameCaps (x);
		else if (c == "tab") i >> P.tab, run (0.5);
		else if (c == "half") i >> x, P.half = P.wantHalf = x, run (0.1);
		else if (c == "at") i >> x >> y, P.at = P.want = { OX + x, 0, OZ + y }, run (0.1);
		else if (c == "hour") i >> x, A.t = (x - 9) / 12 * DAYLEN, run (0.05);
		else if (c == "sel") i >> P.sel, run (0.3);
		else if (c == "mode") { int m; i >> m, setMode (m), run (0.1); }
		else if (c == "room") { int d; i >> d; setRoom (d), run (0.1); }
		else if (c == "place") { int d; i >> d; setPlace (d), run (0.1); }
		else if (c == "selp") i >> P.selP, run (0.3);
		else if (c == "selg") { P.none (); for (auto &g : A.groups) if (g.st == G_SCENE || g.st == G_WALK) P.selG = g.id; run (0.3); }
		else if (c == "div") A.divert = 0, scare (), run (0.6);
		else if (c == "yaw") i >> P.quarter, P.yaw = PI / 4 + (float) P.quarter * PI / 2, run (0.1);
		else if (c == "until") { int d; i >> d; for (int k = 0; k < 4000; k++) { A.tick (.05f); int f = 0; for (auto &q : A.room) f |= q.def == d && q.t > 2.2f; if (f) break; } A.ev.clear (), run (.2); }
		else if (c == "stage") {	// une salle, à un moment de sa scène : stage def niveau t
			int d, lv; i >> d >> lv >> x; A.evNow = A.evPlan = 0; if (A.night) A.nextDay (); if (A.t > 150) A.t = 60; Room q; q.def = d, q.level = lv; A.room[1] = q;
			for (size_t k = A.chores.size (); k--; ) if (A.chores[k].slot == 1) A.chores.erase (A.chores.begin () + (long) k);
			for (Group &g : A.groups) if (g.st == G_SCENE || g.st == G_DOOR || g.st == G_WALK) g.st = G_GONE;
			for (Room &r : A.room) r.group = 0, r.t = -1;
			A.dress (1); for (int k = 0; k < 9000 && A.room[1].t < x; k++) A.tick (.05f);
			A.ev.clear (), P.at = P.want = { OX + 9, 0, OZ + 2.6f }, P.half = P.wantHalf = 3.3f, P.photo = true, run (.3);
		}
		else if (c == "skip") { i >> x; for (int k = 0; k < (int) (x * 20); k++) A.tick (.05f); A.ev.clear (), run (.2); }
		else if (c == "give") A.money += 500000, run (.1);
		else if (c == "level") i >> A.level, run (.1);
		else if (c == "star") i >> A.star, run (.1);
		else if (c == "event") { int e; i >> e; A.evNow = e, A.evT = EVENTS[e].dur * .7f; A.breakers = e == EV_BLACKOUT ? 3 : 0; if (e == EV_MONSTER) A.monsterSlot = 1, A.monsterTaps = 4, A.monster = Body (), A.monster.model = "truemonster", A.monster.p = Dungeon::loc (1, 3, 3); run (.5); }
		else if (c == "ending") { P.queue.clear (), P.panel = PN_NONE; for (int k = 0; k < 9000 && !A.night; k++) A.tick (.05f); run (1.5); }
		else if (c == "load") { std::string f; i >> f; auto v = hostFile (f.c_str ()); printf ("load %d\n", A.load (std::string (v.begin (), v.end ()))); if (A.night) A.nextDay (); W.reset (), P.screen = 1, P.demo = false, P.slot = 2, P.panel = PN_NONE; for (int k = 0; k < 900; k++) A.tick (.05f); A.ev.clear (), run (0.5); }
		else if (c == "shot") { std::string f; i >> f; hostShot (f.c_str ()); }
		else if (c == "selftest") { std::string r; int b = gameSelftest (r); printf ("%s%d échec(s)\n", r.c_str (), b); if (b) return 1; }
		else if (c == "state") printf ("t %.1f écran %d panneau %d mode %d niveau %d étoile %d argent %lld jour %d h %.1f groupes %zu, à ranger %zu, quêtes %zu%s, %d triangles\n", t, P.screen, P.panel, P.mode, A.level, A.star, (long long) A.money, A.day, A.hour (), A.groups.size (), A.chores.size (), A.quests.size (), A.quests.empty () ? "" : (std::string (" [") + QUESTS[A.quests[0].q].title + "]").c_str (), G.tris);
		else if (!c.empty () && c[0] != '#') printf ("? %s\n", l.c_str ());
		gameSounds ().clear ();
	}
	GLenum e = glGetError ();
	if (e) printf ("erreur GL %x\n", e);
	return e != 0;
}
