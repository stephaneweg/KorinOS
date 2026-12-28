// host.cpp -- Booster & Cie sur le banc d'essai Linux, conduit par un script sur l'entrée (coordonnées : 720 de haut).
//   wait s | move x y | down | up | click x y | rclick x y | wclick x z | wdrag x0 z0 x1 z1 (cases de la salle) | wheel n | key c|code
//   panel n [a b] | tab n | proj thème (-1 : jusqu'à la maquette) | dil | story n | truck | half h | at x z | hour h | sel n | mode n | build id | give | level n | load f | event n | shot f.ppm | selftest | state
#include "../korinville/host_egl.h"
#include "state.h"
#include <string.h>
#include <algorithm>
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
	h.data = n > 3 ? a[3] : "data", h.saves = n > 4 ? a[4] : "/tmp/bcsaves", h.lang = n > 5 ? a[5] : "fr", h.unixTime = 1.8e9;
	std::string err, l;
	if (!gameInit (h, err)) return printf ("init : %s\n", err.c_str ()), 1;
	double t = 0;
	auto run = [&] (double s, double step = 0) { if (step <= 0) step = getenv ("STEP") ? atof (getenv ("STEP")) : 1 / 11.0; for (double e = t + s; t < e;) {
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
		else if (c == "wheel") i >> x, gameWheel (x), run (0.4);
		else if (c == "key") { std::string k; i >> k; int v = k.size () > 1 ? atoi (k.c_str ()) : k[0]; gameKey (v, (unsigned) v, true), run (0.05), gameKey (v, 0, false), run (0.05); }
		else if (c == "panel") { int u = 0, v = 0; i >> x >> u >> v; P.queue.clear (), P.open ((int) x), P.arg = u, P.arg2 = v, run (0.8); }
		else if (c == "caps") i >> x, gameCaps (x);
		else if (c == "tab") i >> P.tab, run (0.5);
		else if (c == "half") i >> x, P.half = P.wantHalf = x, run (0.1);
		else if (c == "at") i >> x >> y, P.at = P.want = { OX + x, 0, OZ + y }, run (0.1);
		else if (c == "hour") i >> x, A.t = (x - 10) / 12 * DAYLEN, run (0.05);
		else if (c == "sel") i >> P.sel, run (0.3);
		else if (c == "mode") { int m; i >> m, setMode (m), run (0.1); }
		else if (c == "build") { std::string d; i >> d; setBuild (defOf (d.c_str ())), run (0.1); }
		else if (c == "give") A.money += 500000, A.ideas += 200, run (.1);
		else if (c == "level") i >> A.level, run (.1);
		else if (c == "star") i >> A.star, run (.1);
		else if (c == "event") { int e; i >> e; A.evNow = e, A.evT = EVENTS[e].dur * .7f; run (.5); }
		else if (c == "break") { int k; i >> k; A.items[(size_t) k].state = 1, A.items[(size_t) k].taps = 3, run (.2); }
		else if (c == "ending") { P.queue.clear (), P.panel = PN_NONE; for (int k = 0; k < 9000 && !A.night; k++) A.tick (.05f); run (1.5); }
		else if (c == "proj") { i >> P.arg; A.proj.dil = -1; if (!A.proj.phase) A.money += 90000, A.startExt (P.arg, P.arg % 3, P.arg % 6, 1, -1, A.extName (P.arg, 1)); else if (P.arg < 0) for (int k = 0; k < 9000 && A.proj.phase != PH_READY; k++) { A.tick (.05f); if (A.proj.dil >= 0) A.answer (0); if (A.night) A.nextDay (); } run (.3); }
		else if (c == "dil") A.proj.dil = 1, P.open (PN_DILEMMA), run (.6);
		else if (c == "story") { i >> A.news.story, A.news.story = std::clamp (A.news.story, 0, NSTORIES - 1), A.news.ext = 0, A.news.card = 0, P.open (PN_NEWS), run (.6); }
		else if (c == "truck") A.truck = .3f, run (1);
		else if (c == "load") { std::string f; i >> f; auto v = hostFile (f.c_str ()); printf ("load %d\n", A.load (std::string (v.begin (), v.end ()))); if (A.night) A.nextDay (); W.reset (), P.screen = 1, P.demo = false, P.slot = 2, P.panel = PN_NONE; for (int k = 0; k < 900; k++) A.tick (.05f); A.ev.clear (), run (0.5); }
		else if (c == "shot") { std::string f; i >> f; hostShot (f.c_str ()); }
		else if (c == "selftest") { std::string r; int b = gameSelftest (r); printf ("%s%d échec(s)\n", r.c_str (), b); if (b) return 1; }
		else if (c == "weights") { std::vector<std::pair<int, std::string>> v; for (auto &m : G.models) v.push_back ({ m.count / 3, m.name }); std::sort (v.rbegin (), v.rend ()); for (int k = 0; k < 70; k++) printf ("%s %d%s", v[(size_t) k].second.c_str (), v[(size_t) k].first, k % 10 == 9 ? "\n" : ", "); }
		else if (c == "state") printf ("t %.1f écran %d panneau %d mode %d niveau %d étoile %d argent %lld jour %d h %.1f clients %zu objets %zu quêtes %zu%s, %d triangles\n", t, P.screen, P.panel, P.mode, A.level, A.star, (long long) A.money, A.day, A.hour (), A.guests.size (), A.items.size (), A.quests.size (), A.quests.empty () ? "" : (std::string (" [") + QUESTS[A.quests[0].q].title + "]").c_str (), G.tris);
		else if (!c.empty () && c[0] != '#') printf ("? %s\n", l.c_str ());
		gameSounds ().clear ();
	}
	GLenum e = glGetError ();
	if (e) printf ("erreur GL %x\n", e);
	return e != 0;
}
