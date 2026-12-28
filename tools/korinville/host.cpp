#include <chrono>
// host.cpp -- Korinville sur le banc d'essai Linux : le jeu entier, sans écran, conduit par un script lu sur l'entrée.
//   wait <s> | move <x> <y> | down | up | click <x> <y> | rclick <x> <y> | drag <x0> <y0> <x1> <y1> | wheel <n> | wclick <x> <z> | wdrag <x0> <z0> <x1> <z1> | key <code|c>
//   panel <n> | half <h> | at <x> <z> | day <0..1> | load <fichier> | give | shot <fichier.ppm> | selftest | state
// Les coordonnées sont des points de l'interface (720 de haut).
#include "host_egl.h"
#include "play.h"
#include <string.h>
#include <iostream>
#include <sstream>
using namespace kv;

int main (int n, char **a)
{
	int W = n > 1 ? atoi (a[1]) : 1280, Hh = n > 2 ? atoi (a[2]) : 720;
	if (!hostGL (W, Hh)) return puts ("pas de GL"), 1;
	GameHost h;
	h.flat = getenv ("FLAT") != nullptr;
	h.data = n > 3 ? a[3] : "data", h.saves = n > 4 ? a[4] : "/tmp/kvsaves", h.lang = n > 5 ? a[5] : "fr", h.unixTime = 1.8e9;
	std::string err;
	if (!gameInit (h, err)) return printf ("init : %s\n", err.c_str ()), 1;
	double t = 0;
	auto run = [&] (double s, double step = 1 / 11.0) { for (double e = t + s; t < e;) {
			t += step;
			auto a = std::chrono::steady_clock::now ();
			gameFrame (W, Hh, t, (int) hostFbo), glFinish ();
			if (getenv ("TIMES")) fprintf (stderr, "%.0f ", std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now () - a).count ());
		} };
	auto mv = [&] (float x, float y) { gameMouse (x * U.s, y * U.s); };
	run (0.3);
	std::string l;
	while (std::getline (std::cin, l)) {
		std::istringstream i (l);
		std::string c; i >> c;
		float x = 0, y = 0, z = 0, w = 0;
		if (c == "wait") i >> x, run (x);
		else if (c == "move") i >> x >> y, mv (x, y), run (0.1);
		else if (c == "down") gameButton (0, true), run (0.05);
		else if (c == "up") gameButton (0, false), run (0.05);
		else if (c == "tap") i >> x >> y, mv (x, y), gameButton (0, true), run (0.001), gameButton (0, false), run (0.1);	// sans survol, une image par changement
		else if (c == "click" || c == "rclick") { int b = c[0] == 'r'; i >> x >> y, mv (x, y), run (0.05), gameButton (b, true), run (0.05), gameButton (b, false), run (0.1); }
		else if (c == "wclick" || c == "wdrag") {	// des cases de la carte
			auto at = [&] (float X, float Z) { v2 q = G.project ({ X, 0, Z }); gameMouse (q.x, q.y); };
			i >> x >> y; at (x, y), run (0.12), gameButton (0, true), run (0.1);
			if (c == "wdrag") { i >> z >> w; for (int k = 1; k <= 8; k++) at (x + (z - x) * k / 8, y + (w - y) * k / 8), run (0.1); }
			gameButton (0, false), run (0.2);
		}
		else if (c == "drag") { i >> x >> y >> z >> w; mv (x, y), run (0.05), gameButton (0, true), run (0.05); for (int k = 1; k <= 12; k++) mv (x + (z - x) * k / 12, y + (w - y) * k / 12), run (0.05); gameButton (0, false), run (0.1); }
		else if (c == "wheel") i >> x, gameWheel (x), run (0.4);
		else if (c == "key") { std::string k; i >> k; int v = k.size () > 1 ? atoi (k.c_str ()) : k[0]; gameKey (v, (unsigned) v, true), run (0.05), gameKey (v, 0, false), run (0.05); }
		else if (c == "panel") i >> x, P.open ((int) x), i >> P.arg >> P.arg2, run (0.6);
		else if (c == "caps") i >> x, gameCaps (x);
		else if (c == "tab") i >> P.tab, run (0.4);
		else if (c == "half") i >> x, P.half = P.wantHalf = x, run (0.1);
		else if (c == "at") i >> x >> y, P.at = P.want = { x, 0, y }, run (0.1);
		else if (c == "day") i >> L.day, run (0.05);
		else if (c == "sel") i >> P.sel, run (0.2);
		else if (c == "mode") { int m; i >> m, setMode (m), run (0.1); }
		else if (c == "build") { std::string d; i >> d; if (defOf (d.c_str ()) >= 0) setBuild (defOf (d.c_str ())); else printf ("? %s\n", d.c_str ()); run (0.1); }
		else if (c == "give") C.coins += 50000, C.permits += 9, C.gems += 50, C.energy = 200, C.goods = C.goodsCap;
		else if (c == "load") { std::string f; i >> f; auto v = hostFile (f.c_str ()); printf ("load %d\n", C.load (std::string (v.begin (), v.end ()))); L.reset (C), P.screen = 1, P.demo = false, P.slot = 2, P.panel = PN_NONE; run (0.5); for (int k = 0; k < 400; k++) L.update (C, 0.05f, 0, G.view); run (0.2); }
		else if (c == "shot") { std::string f; i >> f; hostShot (f.c_str ()); }
		else if (c == "selftest") { std::string r; int b = gameSelftest (r); printf ("%s%d échec(s)\n", r.c_str (), b); if (b) return 1; }
		else if (c == "state") printf ("t %.1f écran %d panneau %d mode %d niveau %d xp %d pièces %lld march %d énergie %d hab %d quêtes %zu%s, %d triangles\n", t, P.screen, P.panel, P.mode, C.level, C.xp, (long long) C.coins, C.goods, C.energy, C.popul, C.quests.size (), C.quests.empty () ? "" : (std::string (" [") + QUESTS[C.quests[0].q].title + "]").c_str (), G.tris);
		else if (!c.empty () && c[0] != '#') printf ("? %s\n", l.c_str ());
		gameSounds ().clear ();
	}
	GLenum e = glGetError ();
	if (e) printf ("erreur GL %x\n", e);
	return e != 0;
}
