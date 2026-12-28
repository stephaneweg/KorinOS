// audio.cpp -- Booster & Cie : les effets et la musique du complexe, sur le synthé de Korinville (audio.cpp là-bas).
#define KV_OWN_SOUNDS
#include "../korinville/audio.h"
namespace kv { static void music (float, const AudioMood &); }
#include "../korinville/audio.cpp"

namespace kv {

static void arp (const float *n, int k, float step, float amp, float dec, float ratio, float idx, float wet) { for (int i = 0; i < k; i++) add ((float) i * step, mtof (n[i]), amp, dec, -.3f + .6f * (float) i / (float) k, ratio, idx, .15f).wet = wet; }

void audioPlay (const char *n)
{
	auto is = [&] (const char *s) { return !strcmp (n, s); };
	float p = g_r.f (-0.25f, 0.25f), d = g_r.f (0.97f, 1.03f);
	static const float UP[5] = { 76, 79, 83, 86, 91 }, FAN[7] = { 67, 72, 76, 79, 76, 79, 84 }, LEV[7] = { 60, 64, 67, 72, 76, 79, 84 }, SMALL[3] = { 79, 84, 88 }, BELL[2] = { 88, 84 };
	if (is ("coin")) add (0, 1319 * d, .15f, .08f, p, 2, .5f), add (.06f, 1976 * d, .19f, .26f, p, 2.01f, .7f);
	else if (is ("rip")) for (int i = 0; i < 7; i++) nz (i * .018f, 3200 + 420.0f * (float) i, .13f, .035f, .8f, p);
	else if (is ("shuffle")) for (int i = 0; i < 12; i++) nz (i * .026f, (2300 + 130.0f * (float) (i % 5)) * d, .10f + .006f * (float) i, .022f, .7f, p);
	else if (is ("push")) nz (0, 1100, .22f, .12f, .9f, p), add (.07f, 180 * d, .28f, .09f, p).slide = -1.5f, nz (.11f, 2600, .10f, .05f, .6f, p);
	else if (is ("press")) for (int i = 0; i < 4; i++) { float t = i * .16f; add (t, 92, .34f, .10f, -.2f, 1.5f, 1.6f, .05f).slide = -1.6f; nz (t + .07f, 1900, .15f, .06f, .7f, .2f); }
	else if (is ("truck")) { add (0, 58, .30f, 1.1f, .3f, 1.02f, 2.6f, .9f).slide = .7f; add (.05f, 330, .13f, .16f, .3f, 1.26f, .8f), add (.30f, 330, .13f, .26f, .3f, 1.26f, .8f); nz (0, 420, .12f, .8f, 1.0f, .3f); }
	else if (is ("pop") || is ("serve")) add (0, 520 * d, .22f, .09f, p).slide = 3.2f;
	else if (is ("item") || is ("fixed")) arp (is ("item") ? UP : SMALL, is ("item") ? 5 : 3, .055f, .12f, .35f, 2, .9f, .45f);
	else if (is ("upgrade")) arp (UP, 5, .045f, .10f, .5f, 3.01f, 1.6f, .5f), nz (0, 1500, .18f, .08f, .4f);
	else if (is ("fanfare")) { arp (FAN, 7, .09f, .15f, .4f, 1, 1.8f, .4f); for (int i = 0; i < 3; i++) add (.63f, mtof (60 + (float) i * 4), .08f, 1.2f, 0, 2, 1).wet = .4f; }
	else if (is ("level")) { arp (LEV, 7, .08f, .15f, .45f, 1, 1.7f, .4f); for (int i = 0; i < 9; i++) add (.6f + i * .04f, mtof (84 + (float) (i * 7 % 24)), .045f, .5f, g_r.f (-.6f, .6f), 3, .6f).wet = .7f; }
	else if (is ("event")) for (int i = 0; i < 12; i++) add (i * .05f, mtof (60 + (float) (i % 4) * 4 + (float) (i / 4) * 5), .11f, .12f, i & 1 ? .4f : -.4f, 1, 2.2f, .08f).wet = .35f;
	else if (is ("combo")) for (int i = 0; i < 5; i++) add (i * .04f, mtof (76 + i * 2.0f), .11f, .22f, p, 2, 1).wet = .4f;
	else if (is ("tap")) nz (0, 900, .55f, .06f, .5f, p), add (0, 150 * d, .45f, .10f, p, 1.41f, 2, .04f).slide = -1.5f;
	else if (is ("tap2")) nz (0, 1200, .5f, .06f, .5f, p), add (0, 200 * d, .4f, .10f, p, 1.41f, 2, .04f), add (.08f, 990, .16f, .30f, p, 2, .8f).wet = .4f;
	else if (is ("break")) add (0, 420, .16f, .35f, p, 1.5f, 3, .4f).slide = -3, nz (.05f, 2600, .14f, .22f, .9f, p);
	else if (is ("bug")) for (int i = 0; i < 6; i++) add (i * .06f, 200 + (float) g_r.i (9) * 90, .08f, .06f, p, 1, 3);
	else if (is ("place")) add (0, 130, .5f, .13f, p).slide = -2.5f, nz (0, 700, .35f, .10f, .8f);
	else if (is ("clean")) nz (0, 2400, .16f, .09f, .9f, p), nz (.08f, 3300, .14f, .10f, .9f, p);
	else if (is ("paint")) for (int i = 0; i < 3; i++) nz (i * .10f, 1500 + i * 400.0f, .20f, .10f, .9f);
	else if (is ("prize")) arp (SMALL, 3, .07f, .06f, .3f, 4, .8f, .5f);
	else if (is ("bell")) arp (BELL, 2, .28f, .20f, 1.0f, 3.5f, 1.1f, .6f);
	else if (is ("drum")) for (int i = 0; i < 22; i++) nz (i * .055f, 1500, .05f + .010f * (float) i, .05f, .7f, i & 1 ? .1f : -.1f);
	else if (is ("no")) add (0, 196, .22f, .12f, 0, 1, 1.5f), add (.11f, 165, .22f, .18f, 0, 1, 1.5f);
	else if (is ("click")) add (0, 900 * d, .15f, .035f, 0).slide = -2, nz (0, 3000, .07f, .02f);
	else if (is ("open")) add (0, 420, .14f, .09f).slide = 3, add (.05f, 740, .08f, .10f);
	else if (is ("close")) add (0, 640, .12f, .09f).slide = -3;
	else if (is ("turn")) nz (0, 900, .16f, .16f, 1.0f), add (0, 300, .10f, .14f).slide = 2.5f;
}

// --- la musique : un petit trio de boutique (contrebasse, guitare pincée, un vibraphone), en swing ; plus feutrée quand
//     c'est calme, un ostinato tendu pendant les tournois ---------------------------------------------------------------

static const int PR[6][4] = { { 1, 4, 0, 5 }, { 0, 5, 1, 4 }, { 3, 4, 2, 5 }, { 0, 3, 1, 4 }, { 5, 1, 4, 0 }, { 3, 2, 1, 0 } }, SC[7] = { 0, 2, 4, 5, 7, 9, 11 };
static struct { double next = .8; int step = 0, bar = 0, prog = 0, lead = 0, key = 0; int motif[2][16]; } N;
static float dg (int d) { int o = d >= 0 ? d / 7 : -((6 - d) / 7); return (float) (SC[d - o * 7] + o * 12); }

static void music (float dt, const AudioMood &a)
{
	N.next -= dt;
	if (N.next > 0) return;
	if (N.step == 0 && N.bar % 16 == 0) {
		N.prog = g_r.i (6), N.lead = g_r.i (3); static const int K[5] = { 0, -2, 3, 5, -4 }; if (g_r.i (3) == 0) N.key = K[g_r.i (5)];
		for (auto &m : N.motif) { int d = 4 + g_r.i (4); for (int i = 0; i < 16; i++) { float p = i % 8 == 0 ? .75f : i % 4 == 2 ? .55f : i % 2 == 0 ? .35f : .16f; if (g_r.f () > p) { m[i] = -99; continue; } d = std::clamp (d + g_r.i (5) - 2, 1, 11), m[i] = d; } }
	}
	int s = N.step, bar = N.bar % 16, ph = bar / 4, c = PR[(N.prog + (ph == 2 ? 2 : 0)) % 6][bar % 4];
	bool duel = a.night > .9f, calm = a.busy < .12f; float bpm = duel ? 112 : calm ? 76 : 90 + a.busy * 10, st = 15 / bpm, g = .5f, k = (float) N.key + (duel ? -3 : 0), root = 36 + k + dg (c) + (c > 4 ? 0 : 12);
	float sw = duel ? 0 : s % 2 ? st * .30f : 0;	// le swing
	auto v = [&] (float n, float amp, float dec, float pan, float ratio, float idx, float id, float wet) { Voice &q = add (sw, mtof (n), amp * g, dec, pan, ratio, idx, id); q.music = true, q.wet = wet; };
	bool brk = ph == 2 && bar % 4 < 2;
	// la contrebasse marche : fondamentale, quinte, approche
	if (duel ? s % 4 == 0 || s % 8 == 3 : calm ? s % 8 == 0 : s % 4 == 0) { static const int WK[4] = { 0, 2, 4, 6 }; int w = duel ? 0 : WK[s / 4]; v (36 + k + dg (c + w) + (c + w > 6 ? 0 : 12) - (c + w > 9 ? 12 : 0), .32f, calm ? .8f : .32f, 0, 1, .9f, .05f, .05f); }
	if (duel && s % 2 == 0) v (root + 24 + (s % 8 == 6 ? dg (4) : s % 4 == 2 ? dg (2) : 0), .055f, .12f, s & 2 ? .4f : -.4f, 1, 2.2f, .05f, .3f);
	// la guitare pose l'accord, en retard d'un temps
	if (duel ? s == 0 : calm ? s == 2 : s == 4 || s == 10 || (s == 15 && bar & 1)) for (int i = 0; i < 3; i++) { Voice &q = add (sw + .012f * (float) i, mtof (60 + k + dg (c + 2 + i * 2 - (c > 3 ? 7 : 0))), .058f * g, calm ? 1.3f : .34f, -.35f + .12f * (float) i, 3.0f, .9f, .05f); q.music = true, q.wet = .3f; }
	int d = N.motif[ph == 2 || (bar & 3) == 3][s];
	if (d > -99 && bar >= 2 && !(calm && s % 4) && !(brk && s % 8) && !(duel && bar & 1)) {
		if (s % 8 == 0) d = d / 2 * 2 + (d / 2 * 2 - c % 2) % 2;
		float n = 67 + k + dg (d - 1); if (n > 88) n -= 12;
		if (N.lead == 0) v (n, .12f, calm ? 1.4f : .7f, .25f, 4, .5f, .10f, .55f); else if (N.lead == 1) v (n, .12f, .45f, .2f, 2, .9f, .08f, .45f); else v (n, .11f, .9f, .25f, 3.5f, .5f, .2f, .6f);
	}
	if (!calm) {	// des balais sur la caisse claire
		if (s % 8 == 0 && (duel || a.busy > .35f)) { Voice &q = add (0, 96, .30f * g, .10f); q.slide = -5, q.music = true; }
		if (s % 8 == 4 && !brk) { Voice &q = nz (sw, 2600, .10f * g, .12f, .9f, .1f); q.music = true, q.wet = .3f; }
		if (s % 4 == 0 || s % 4 == 3) { Voice &q = nz (sw, 7200, (s % 4 ? .030f : .045f) * g, .04f, 1, .3f); q.music = true; }
	}
	N.next += st;
	if (++N.step == 16) N.step = 0, N.bar++;
}

}
