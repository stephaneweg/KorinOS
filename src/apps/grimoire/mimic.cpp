// mimic.cpp -- Grimoire : les imitations du MJ (mimic.h).
#include "mimic.h"
#include <math.h>
#include <algorithm>

namespace gr {
const std::vector<Mimicry> &mimicries ()
{
	static const std::vector<Mimicry> t = {	// hauteur, débit, grain, tremblement, étouffement (Hz), écho, volume ; hauteur et débit par une femme
		{ "grave", "un homme grave", .87f, 1.07f, 0, 0, 0, 0, 1, 0, 0 },
		{ "rauque", "une brute, un chef gobelin", .80f, 1.15f, 2.8f, 0, 5000, 0, .42f, 0, 0 },
		{ "aigu", "un petit gobelin nerveux", 1.38f, .85f, 0, 0, 0, 0, 1, 0, 0 },
		{ "enfant", "un enfant", 1.32f, .86f, 0, 0, 0, 0, 1, 1.22f, .90f },
		{ "jeune", "un adolescent, un naïf", 1.13f, .92f, 0, 0, 0, 0, 1, 0, 0 },
		{ "femme", "une femme", 1.18f, .86f, 0, 0, 0, 0, 1, 1.05f, .97f },
		{ "douce", "une voix basse et triste", 1.13f, .80f, 0, 0, 3600, 0, .95f, .96f, .94f },
		{ "vieille", "une vieille dame", 1.20f, .76f, 0, 1, 0, 0, 1, .92f, .96f },
		{ "vieux", "un vieil homme bourru", .90f, .98f, 1.3f, 1, 0, 0, .85f, 0, 0 },
		{ "caverneux", "un mort, un spectre", .76f, 1.10f, 0, 0, 0, 1, .95f, 0, 0 },
		{ "géant", "un dragon, un géant", .68f, 1.22f, 1.6f, 0, 0, .7f, .75f, 0, 0 },
		{ "pierre", "un golem, une statue", .72f, 1.02f, 3.2f, 0, 3400, .4f, .48f, 0, 0 },
	};
	return t;
}
const Mimicry *mimicry (const std::string &n)
{
	for (auto &m : mimicries ()) if (n == m.name) return &m;
	return nullptr;
}

enum { HOP = 480, SEEK = 240 };		// 20 ms, et 10 ms de part et d'autre pour raccorder les ondes
void Mimic::emit (float v, std::vector<short> &out)
{
	auto old = [&] (float d) {	// (une valeur dite il y a d échantillons)
		float p = (float) wet.size () - 1 - d;
		if (p < 0) return 0.0f;
		size_t i = (size_t) p; float f = p - (float) i;
		return wet[i] * (1 - f) + (i + 1 < wet.size () ? wet[i + 1] : wet[i]) * f;
	};
	if (m->grit > 0) v = tanhf (v * m->grit);
	if (m->dull > 0) { float k = 1 - expf (-6.2832f * m->dull / 24000); low += (v - low) * k, low2 += (low - low2) * k, v = low2; }
	wet.push_back (v);
	if (wet.size () > 16384) wet.erase (wet.begin (), wet.begin () + 8192);
	if (m->shake > 0) v = old (20 + 15 * m->shake * sinf ((float) (n % 4000) * (6.2832f / 4000)));	// (6 fois par seconde)
	if (m->echo > 0) v = v * .82f + (old (2160) * .32f + old (4080) * .2f) * m->echo;
	n++;
	out.push_back ((short) std::max (-32767.0f, std::min (32767.0f, v * m->gain * 32767)));
}
std::vector<short> Mimic::push (const std::vector<short> &in, bool last)
{
	if (!m) return in;
	std::vector<short> out;
	for (short s : in) raw.push_back ((float) s / 32768);
	for (; at + 1 < (double) raw.size (); at += pitch) { size_t i = (size_t) at; float f = (float) (at - (double) i); x.push_back (raw[i] * (1 - f) + raw[i + 1] * f); }
	size_t gone = std::min (raw.size (), (size_t) at);
	raw.erase (raw.begin (), raw.begin () + (long) gone), at -= (double) gone;
	if (last) x.insert (x.end (), 2 * HOP + SEEK, 0.0f);
	while (pos + 2 * HOP + SEEK <= (double) x.size ()) {
		long c = (long) pos, best = c;
		if (tail.empty ()) for (long i = 0; i < HOP; i++) emit (x[(size_t) (c + i)], out);
		else {
			float top = -1e9f;	// (là où l'onde continue le mieux celle qu'on vient de dire)
			for (long q = std::max (0L, c - SEEK); q <= c + SEEK; q += 3) {
				float ab = 0, bb = 1e-6f;
				for (long i = 0; i < HOP; i += 4) { float b = x[(size_t) (q + i)]; ab += tail[(size_t) i] * b, bb += b * b; }
				float r = ab / sqrtf (bb);
				if (r > top) top = r, best = q;
			}
			for (long i = 0; i < HOP; i++) { float f = .5f - .5f * cosf (3.14159f * ((float) i + .5f) / HOP); emit (tail[(size_t) i] * (1 - f) + x[(size_t) (best + i)] * f, out); }
		}
		tail.assign (x.begin () + best + HOP, x.begin () + best + 2 * HOP);
		pos += HOP * (double) tempo;
	}
	long d = std::max (0L, std::min ((long) x.size (), (long) pos - SEEK));
	x.erase (x.begin (), x.begin () + d), pos -= (double) d;
	if (last && m->echo > 0) for (int i = 0; i < 4200; i++) emit (0, out);
	return out;
}
}
