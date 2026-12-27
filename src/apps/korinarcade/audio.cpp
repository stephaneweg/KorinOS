// audio.cpp -- Korin Arcade : les effets et la musique de la salle, sur le synthé de Korinville (audio.cpp là-bas).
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
	static const float UP[5] = { 76, 79, 83, 86, 91 }, FAN[7] = { 67, 72, 76, 79, 76, 79, 84 }, LEV[7] = { 60, 64, 67, 72, 76, 79, 84 }, DOWN[5] = { 72, 67, 63, 58, 48 }, SMALL[3] = { 79, 84, 88 }, BELL[2] = { 88, 84 };
	if (is ("coin")) add (0, 1319 * d, .15f, .08f, p, 2, .5f), add (.06f, 1976 * d, .19f, .26f, p, 2.01f, .7f);
	else if (is ("insert")) nz (0, 4200 * d, .06f, .03f, .4f, p), add (.05f, 1568 * d, .045f, .10f, p, 2, .6f);
	else if (is ("pop") || is ("serve")) add (0, 520 * d, .22f, .09f, p).slide = 3.2f;
	else if (is ("item") || is ("fixed")) arp (is ("item") ? UP : SMALL, is ("item") ? 5 : 3, .055f, .12f, .35f, 2, .9f, .45f);
	else if (is ("upgrade")) arp (UP, 5, .045f, .10f, .5f, 3.01f, 1.6f, .5f), nz (0, 1500, .18f, .08f, .4f);
	else if (is ("fanfare")) { arp (FAN, 7, .09f, .15f, .4f, 1, 1.8f, .4f); for (int i = 0; i < 3; i++) add (.63f, mtof (60 + (float) i * 4), .08f, 1.2f, 0, 2, 1).wet = .4f; }
	else if (is ("level")) { arp (LEV, 7, .08f, .15f, .45f, 1, 1.7f, .4f); for (int i = 0; i < 9; i++) add (.6f + i * .04f, mtof (84 + (float) (i * 7 % 24)), .045f, .5f, g_r.f (-.6f, .6f), 3, .6f).wet = .7f; }
	else if (is ("event")) for (int i = 0; i < 12; i++) add (i * .05f, mtof (60 + (float) (i % 4) * 4 + (float) (i / 4) * 5), .11f, .12f, i & 1 ? .4f : -.4f, 1, 2.2f, .08f).wet = .35f;
	else if (is ("jackpot")) for (int i = 0; i < 18; i++) add (i * .045f, mtof (84 + (float) (i & 1) * 7 + (float) (i / 6) * 2), .09f, .10f, g_r.f (-.6f, .6f), 2, 1.2f).wet = .4f;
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
	else if (is ("powerdown")) arp (DOWN, 5, .11f, .20f, .4f, 1, 2.5f, .3f), add (0, 160, .3f, .8f).slide = -2;
	else if (is ("powerup")) add (0, 80, .3f, .7f).slide = 2, arp (LEV, 7, .05f, .10f, .3f, 1, 2, .3f);
	else if (is ("drum")) for (int i = 0; i < 22; i++) nz (i * .055f, 1500, .05f + .010f * (float) i, .05f, .7f, i & 1 ? .1f : -.1f);
	else if (is ("no")) add (0, 196, .22f, .12f, 0, 1, 1.5f), add (.11f, 165, .22f, .18f, 0, 1, 1.5f);
	else if (is ("click")) add (0, 900 * d, .15f, .035f, 0).slide = -2, nz (0, 3000, .07f, .02f);
	else if (is ("open")) add (0, 420, .14f, .09f).slide = 3, add (.05f, 740, .08f, .10f);
	else if (is ("close")) add (0, 640, .12f, .09f).slide = -3;
	else if (is ("turn")) nz (0, 900, .16f, .16f, 1.0f), add (0, 300, .10f, .14f).slide = 2.5f;
}

// --- la musique : une boucle de salle d'arcade, basse en croches, arpège, une mélodie qui revient ; plus douce fermé ---

static const int PR[6][4] = { { 5, 3, 0, 4 }, { 0, 4, 5, 3 }, { 5, 0, 3, 4 }, { 3, 4, 5, 5 }, { 1, 4, 0, 5 }, { 5, 4, 3, 4 } }, SC[7] = { 0, 2, 4, 5, 7, 9, 11 };
static struct { double next = .8; int step = 0, bar = 0, prog = 0, lead = 0, key = 0, pat = 0; int motif[2][16]; } N;
static float dg (int d) { int o = d >= 0 ? d / 7 : -((6 - d) / 7); return (float) (SC[d - o * 7] + o * 12); }

static void music (float dt, const AudioMood &a)
{
	N.next -= dt;
	if (N.next > 0) return;
	if (N.step == 0 && N.bar % 16 == 0) {
		N.prog = g_r.i (6), N.lead = g_r.i (3), N.pat = g_r.i (3); static const int K[5] = { 0, -3, 2, 5, -5 }; if (g_r.i (3) == 0) N.key = K[g_r.i (5)];
		for (auto &m : N.motif) { int d = 5 + g_r.i (4); for (int i = 0; i < 16; i++) { float p = i % 4 == 0 ? .7f : i % 2 == 0 ? .45f : i % 4 == 3 ? .30f : .10f; if (g_r.f () > p) { m[i] = -99; continue; } d = std::clamp (d + g_r.i (5) - 2, 2, 12), m[i] = d; } }
	}
	int s = N.step, bar = N.bar % 16, ph = bar / 4, c = PR[(N.prog + (ph == 2 ? 1 : 0)) % 6][bar % 4];
	bool party = a.night > .9f, calm = a.busy < .12f; float bpm = party ? 124 : calm ? 88 : 104 + a.busy * 8, st = 15 / bpm, g = .5f, k = (float) N.key, root = 36 + k + dg (c) + (c > 4 ? 0 : 12);
	auto v = [&] (float n, float amp, float dec, float pan, float ratio, float idx, float id, float wet) { Voice &q = add (0, mtof (n), amp * g, dec, pan, ratio, idx, id); q.music = true, q.wet = wet; };
	bool brk = ph == 2 && bar % 4 < 2;
	if (!calm ? s % 2 == 0 && !(brk && s % 8) : s % 8 == 0) v (root + (s % 4 == 2 && !calm ? 12 : 0), .30f, calm ? .7f : .20f, 0, 1, 1.4f, .07f, .03f);
	static const int AR[3][8] = { { 0, 2, 4, 7, 4, 2, 4, 2 }, { 0, 4, 2, 4, 7, 4, 9, 4 }, { 7, 4, 2, 0, 2, 4, 2, 4 } };
	if (!calm || s % 4 == 0) v (60 + k + dg (c + AR[N.pat][(s + (bar & 1) * 2) % 8] - (c > 3 ? 7 : 0)), calm ? .10f : .070f, calm ? 1.1f : .13f, s & 1 ? .45f : -.45f, 1, calm ? .6f : 1.9f, calm ? .3f : .05f, .35f);
	if (s == 0 && (brk || calm || ph == 3)) for (int i = 0; i < 3; i++) v (60 + k + dg (c + i * 2 - (c > 3 ? 7 : 0)), .060f, 2.0f, -.3f + .3f * (float) i, 1.004f, .5f, 1.2f, .6f);
	int d = N.motif[ph == 2 || (bar & 3) == 3][s];
	if (d > -99 && bar >= 2 && !(calm && s % 4) && !(brk && s % 4)) {
		if (s % 8 == 0) d = d / 2 * 2 + (d / 2 * 2 - c % 2) % 2;
		float n = 65 + k + dg (d - 1); if (n > 89) n -= 12;
		if (calm) v (n, .12f, 1.4f, .2f, 3.5f, .6f, .3f, .7f); else if (N.lead == 0) v (n, .13f, .32f, .1f, 1, 2.0f, .20f, .35f); else if (N.lead == 1) v (n, .14f, .28f, .1f, 2, 1.5f, .10f, .4f); else v (n, .15f, .45f, .1f, 4, .9f, .06f, .45f);
	}
	if (!calm) {
		if (s % 4 == 0 && (party || !brk) && (party || s % 8 == 0)) { Voice &q = add (0, 112, .42f * g, .11f); q.slide = -6, q.music = true; }
		if (s % 8 == 4 && !brk) { Voice &q = nz (0, 1800, .20f * g, .09f, .7f, .05f); q.music = true, q.wet = .35f; }
		if (s % 2 == (party ? 0 : 1) || a.busy > .5f) { Voice &q = nz (0, 8000, (s % 4 == 2 ? .060f : .026f) * g, s % 4 == 2 ? .05f : .025f, 1, .3f); q.music = true; }
	}
	N.next += st;
	if (++N.step == 16) N.step = 0, N.bar++;
}

}
