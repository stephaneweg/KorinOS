// host.cpp -- Grimoire sur le banc d'essai Linux, conduit par un script sur l'entrée.
//   host L H données parties jeu [mod…] < script
//   start h1 h2… | wait s | until (la parole revient aux joueurs, 90 s au plus) | say n texte | tool nom {json} | go zone scène
//   key c|code | hold s (Espace) | mic fichier.wav | click x y (720 de haut) | fire effet x y | view (la scène, sans interface)
//   mimic brut imitation sortie [1 : une femme] | give n objet (dans son sac) | shot f.ppm | state | digest | selftest | hurry | age s (vieillit la partie) | real (temps réel, pour les services)
#include "../korinville/host_egl.h"
#include "../../src/apps/grimoire/game.h"
#include "../../src/apps/grimoire/mimic.h"
#include "../../src/apps/korinville/ui.h"
#include "../../src/apps/korinville/audio.h"
#include <string.h>
#include <unistd.h>
#include <chrono>
#include <iostream>
#include <sstream>
using namespace kv;
using gr::T;

static std::vector<short> micQ; static size_t micAt;
static double micDue;	// (le micro suit le temps du banc)
static int micRead (short *b, int n) { int k = std::min (n, (int) micDue); micDue -= k; for (int i = 0; i < k * 2; i++) b[i] = micAt < micQ.size () ? micQ[micAt++] : 0; return k; }

int main (int n, char **a)
{
	if (n < 6) return puts ("host L H données parties jeu [mod…]"), 2;
	int W_ = atoi (a[1]), H_ = atoi (a[2]);
	if (!hostGL (W_, H_)) return puts ("pas de GL"), 1;
	GameHost h;
	h.data = a[3], h.saves = a[4], h.unixTime = 1.8e9, h.quality = getenv ("QUALITY") ? atoi (getenv ("QUALITY")) : 2;
	gr::plat.games = { a[5] };
	for (int i = 6; i < n; i++) gr::plat.mods.push_back (a[i]);
	gr::plat.micOpen = [] { return true; }, gr::plat.micRead = micRead;
	std::string err, l;
	setvbuf (stdout, nullptr, _IOLBF, 0);
	gr::traceTools = getenv ("TOOLS") != nullptr;
	if (!gameInit (h, err)) return printf ("init : %s\n", err.c_str ()), 1;
	double t = 0;
	bool real = false, bare = false;
	auto frame = [&] (double step) {
		auto b = std::chrono::steady_clock::now ();
		t += step, micDue += step * 44100;
		if (bare) T.stage.update ((float) step, (float) t), T.stage.draw ((int) hostFbo, W_, H_), T.last = t;
		else gameFrame (W_, H_, t, (int) hostFbo);
		glFinish ();
		if (step > 0) { static double keep; keep += step; static short buf[4096 * 2]; while (keep > .02) memset (buf, 0, sizeof buf), gr::speech::mix (buf, 882, 1), keep -= .02; }
		double ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now () - b).count ();
		if (getenv ("TIMES")) fprintf (stderr, "%.0f ", ms);
		if (real && ms < step * 1000) usleep ((useconds_t) ((step * 1000 - ms) * 1000));
		for (auto &s : gameSounds ()) if (getenv ("SOUNDS")) printf ("~%s ", s.c_str ());
		gameSounds ().clear ();
	};
	auto run = [&] (double s) { for (double e = t + s; t < e - 1e-6;) frame (std::min (1 / 15.0, e - t)); };
	run (.2);
	while (std::getline (std::cin, l)) {
		std::istringstream i (l); std::string c; i >> c; float x = 0, y = 0;
		if (c == "wait") i >> x, run (x);
		else if (c == "start") { T.picked.clear (); for (std::string s; i >> s;) T.picked.push_back (s); if (!T.begin (false, err)) printf ("start : %s\n", err.c_str ()); run (.1); }
		else if (c == "until") { for (int k = 0; k < 1350 && !T.canTalk () && T.world->ended.empty () && !T.failed; k++) frame (1 / 15.0); run (.2); }
		else if (c == "say") { int p; i >> p; std::getline (i >> std::ws, l); T.active = p, T.says (p, l), run (.1); }
		else if (c == "tool") { std::string nm; i >> nm; l.clear (); std::getline (i >> std::ws, l); printf ("%s -> %s\n", nm.c_str (), T.world->call (nm, l.empty () ? "{}" : l).c_str ()), run (.1); }
		else if (c == "go") { std::string ar, sc; i >> ar >> sc; gr::Reply r; T.world->ev.clear (), T.stage.skip (), T.master = gr::makeMaster (T.cfg, *T.world), T.phase = gr::Table::IDLE; bool ok = T.world->enter (ar, sc, r, true); printf ("go %s %s : %d %s\n", ar.c_str (), sc.c_str (), ok, r.err.c_str ()); run (.2); }
		else if (c == "key") { std::string k; i >> k; int v = k.size () > 1 ? atoi (k.c_str ()) : k[0]; gameKey (v, v < 256 ? (unsigned) v : 0, true), run (.07), gameKey (v, 0, false), run (.07); }
		else if (c == "type") { std::getline (i >> std::ws, l); for (char k : l) gameKey (300, (unsigned char) k, true); run (.1); }
		else if (c == "hold") { i >> x; gameKey (300 + 0x2C, ' ', true), run (x * .5), gameKey (300 + 0x2C, ' ', true), run (x * .5), gameKey (300 + 0x2C, 0, false), run (.07); }
		else if (c == "mimic") {	// un son brut (s16 mono, 24 kHz) imité, par morceaux de 100 ms comme il arrive du service
			std::string f, as, o; bool wo = false; i >> f >> as >> o >> wo;
			auto v = hostFile (f.c_str ());
			gr::Mimic m (gr::mimicry (as), wo);
			std::vector<short> in (v.size () / 2), out;
			memcpy (in.data (), v.data (), in.size () * 2);
			auto t0 = std::chrono::steady_clock::now ();
			for (size_t k = 0; k < in.size (); k += 2400) { auto q = m.push ({ in.begin () + (long) k, in.begin () + (long) std::min (in.size (), k + 2400) }, k + 2400 >= in.size ()); out.insert (out.end (), q.begin (), q.end ()); }
			auto rms = [] (const std::vector<short> &s) { double a = 0; for (short q : s) a += (double) q * q; return sqrt (a / (double) std::max<size_t> (1, s.size ())); };
			printf ("%s : %.2f s -> %.2f s, volume %.2f, %.1f ms\n", as.c_str (), (double) in.size () / 24000, (double) out.size () / 24000, rms (out) / rms (in), std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now () - t0).count ());
			if (FILE *q = fopen (o.c_str (), "wb")) fwrite (out.data (), 2, out.size (), q), fclose (q);
		}
		else if (c == "mic") { std::string f; i >> f; auto v = hostFile (f.c_str ()); micQ.assign ((v.size () > 44 ? v.size () - 44 : 0) / 2, 0), micAt = 0; if (!micQ.empty ()) memcpy (micQ.data (), v.data () + 44, micQ.size () * 2); }
		else if (c == "click") i >> x >> y, gameMouse (x * U.s, y * U.s), run (.07), gameButton (0, true), run (.07), gameButton (0, false), run (.1);
		else if (c == "fire") { std::string f; i >> f; int cx, cy; i >> cx >> cy; gr::Ev &e = T.world->emit (gr::E_FX); e.text = f, e.at = { cx, cy }; }
		else if (c == "light") i >> T.world->light, T.stage.reset (), run (.1);
		else if (c == "view") bare = !bare;
		else if (c == "age") i >> x, T.world->played += x;
		else if (c == "real") real = true;
		else if (c == "hurry") T.hurry = true;
		else if (c == "shot") { std::string f; i >> f; hostShot (f.c_str ()); }
		else if (c == "give") { int p; std::string it; i >> p >> it; T.world->hero (p)->items.push_back (it); }
		else if (c == "digest") printf ("%s\n", T.world->digest ().c_str ());
		else if (c == "selftest") { std::string r; int b = gameSelftest (r); printf ("%s%d échec(s)\n", r.c_str (), b); if (b) return 1; }
		else if (c == "state") printf ("%d triangles, t %.1f écran %d phase %d zone %s/%s joueur %d combat %d fin « %s » avis « %s » sous-titre « %s »\n", G.tris, t, T.screen, T.phase, T.world->areaId.c_str (), T.world->sceneId.c_str (), T.active, T.world->turn, T.world->ended.c_str (), T.notice.c_str (), T.stage.sub.text.c_str ());
		else if (!c.empty () && c[0] != '#') printf ("? %s\n", l.c_str ());
		fflush (stdout);
	}
	T.leave (), gr::speech::stop (), gr::ear::stop ();
	GLenum e = glGetError ();
	if (e) printf ("erreur GL %x\n", e);
	return e != 0;
}
