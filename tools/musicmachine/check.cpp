//
// check.cpp -- le banc de MusicMachine sur le PC : lit chaque fichier, verifie le modele, dessine tout le morceau image par
// image (sans les garder) et dit ce qu'il a trouve. --shot fichier.ppm instant largeur hauteur : garde une image.
//
#include "../../src/apps/musicmachine/scene.h"
#include <chrono>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

using namespace mm;

static bool sane (const Song &s)
{
	if (!(s.length > 0) || s.high <= s.low) return false;
	auto ok = [&] (const std::vector<Note> &v) {
		for (size_t i = 0; i < v.size (); i++)
			if (v[i].on < 0 || v[i].off < v[i].on || v[i].key < 0 || v[i].key > 127 || (i && v[i].on < v[i - 1].on)) return false;
		return true;
	};
	for (const Voice &v : s.voices)
	{
		size_t n = 0;
		if (!ok (v.notes) || v.lines.empty () || v.lines.size () > MAX_LINES) return false;
		for (const Line &l : v.lines) { if (!ok (l)) return false; n += l.size (); }
		if (n > v.notes.size ()) return false;
	}
	for (size_t i = 1; i < s.beats.size (); i++) if (s.beats[i] < s.beats[i - 1]) return false;
	return ok (s.drums);
}

int main (int argc, char **argv)
{
	int bad = 0, a = 1;
	const char *shot = 0;
	double at = 0;
	int w = 1100, h = 600;
	if (argc > 6 && !strcmp (argv[1], "--shot")) { shot = argv[2]; at = atof (argv[3]); w = atoi (argv[4]); h = atoi (argv[5]); a = 6; }
	std::vector<uint32_t> px ((size_t) (w + 7) * h);		// (un pas plus grand que l'image)
	Pixels P = { px.data (), w + 7, w, h };
	for (; a < argc; a++)
	{
		Song s;
		const char *e = load_song (argv[a], s);
		const char *base = strrchr (argv[a], '/');
		base = base ? base + 1 : argv[a];
		if (e) { printf ("%-24s refuse : %s\n", base, e); bad++; continue; }
		if (!sane (s)) { printf ("%-24s MODELE FAUX\n", base); bad++; continue; }
		size_t notes = 0, lines = 0, lost = 0;
		for (const Voice &v : s.voices) { notes += v.notes.size (); lines += v.lines.size (); size_t n = 0; for (const Line &l : v.lines) n += l.size (); lost += v.notes.size () - n; }
		if (shot)
		{
			render (P, s, at, (View) (getenv ("VIEW") ? atoi (getenv ("VIEW")) : 0));	// VIEW=0..2 : Fils, Perles, Ronde
			FILE *f = fopen (shot, "wb");
			fprintf (f, "P6\n%d %d\n255\n", w, h);
			for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { uint32_t c = px[(size_t) y * P.stride + x]; fputc (c >> 16 & 255, f); fputc (c >> 8 & 255, f); fputc (c & 255, f); }
			fclose (f);
			continue;
		}
		double ms[NVIEWS];
		for (int y = 0; y < h; y++) for (int x = w; x < P.stride; x++) px[(size_t) y * P.stride + x] = 0x5A5A5A5A;
		for (int k = 0; k < NVIEWS; k++)
		{
			auto t0 = std::chrono::steady_clock::now ();
			int frames = 0;
			for (double t = -0.5; t < s.length + 1; t += 1.11, frames++) render (P, s, t, (View) k);
			ms[k] = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now () - t0).count () / frames;
		}
		bool out = false;
		for (int y = 0; y < h; y++) for (int x = w; x < P.stride; x++) out |= px[(size_t) y * P.stride + x] != 0x5A5A5A5A;
		if (out) { printf ("%-24s DESSINE HORS DE L'IMAGE\n", base); bad++; }
		printf ("%-24s %6.1f s  %2zu voix %2zu fils %5zu notes (%zu sans fil) %4zu coups  touches %d..%d  %.1f %.1f %.1f ms/image%s\n", base, s.length,
			s.voices.size (), lines, notes, lost, s.drums.size (), s.low, s.high, ms[0], ms[1], ms[2], s.missing ? "  (greffons manquants)" : "");
	}
	return bad != 0;
}
