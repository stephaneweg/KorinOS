// audio.cpp -- Grimoire : les effets et la musique de la table, sur le synthé de Korinville. Un nom d'effet inconnu ne fait
// rien : les jeux nomment ici ce qu'ils demandent (« sound » d'un effet, l'effet sound). La voix du MJ s'ajoute par-dessus.
#define KV_OWN_SOUNDS
#include "../korinville/audio.h"
namespace kv { static void music (float, const AudioMood &); }
#include "../korinville/audio.cpp"

namespace kv {

static void arp (const float *n, int k, float step, float amp, float dec, float ratio, float idx, float wet) { for (int i = 0; i < k; i++) add ((float) i * step, mtof (n[i]), amp, dec, -.3f + .6f * (float) i / (float) k, ratio, idx, dec * .5f).wet = wet; }

void audioPlay (const char *n)
{
	auto is = [&] (const char *s) { return !strcmp (n, s); };
	float p = g_r.f (-.25f, .25f), d = g_r.f (.96f, 1.04f);
	static const float WIN[7] = { 62, 66, 69, 74, 69, 74, 78 }, LOSE[5] = { 62, 58, 55, 50, 46 }, ITEM[4] = { 74, 78, 81, 86 }, SECRET[5] = { 69, 72, 76, 79, 83 }, HEAL[5] = { 74, 76, 81, 83, 88 };
	auto wood = [&] (float t, float f, float a) { add (t, f * d, a, .05f, p, 2.76f, 1.4f, .02f), nz (t, f * 2.2f, a * .6f, .02f, .5f, p); };
	if (is ("dice")) for (int i = 0; i < 7; i++) wood ((float) (i * i) * .017f + (float) i * .05f, 900 + (float) g_r.i (500), .20f - .02f * (float) i);
	else if (is ("step")) nz (0, 420 * d, .10f, .05f, .8f, p);
	else if (is ("swing")) nz (0, 1100 * d, .20f, .12f, .5f, p);
	else if (is ("shoot")) add (0, 330 * d, .18f, .10f, p, 1.5f, 2, .03f).slide = -2, nz (.02f, 3000, .13f, .10f, .5f, p);
	else if (is ("hit") || is ("hurt")) nz (0, 1300 * d, .34f, .05f, .5f, p), add (0, 150 * d, .40f, .13f, p, 1.41f, 2, .04f).slide = -2;
	else if (is ("fall")) add (.05f, 90, .5f, .25f, p).slide = -1.5f, nz (.05f, 380, .32f, .16f, .8f, p);
	else if (is ("cast")) for (int i = 0; i < 7; i++) add ((float) i * .035f, mtof (69 + (float) (i * 5 % 17)) * d, .06f, .30f, p, 3, 1).wet = .6f;
	else if (is ("heal")) arp (HEAL, 5, .07f, .09f, .8f, 2, .6f, .7f);
	else if (is ("item")) arp (ITEM, 4, .07f, .12f, .5f, 2, .8f, .5f);
	else if (is ("quest")) arp (SECRET, 3, .13f, .13f, .9f, 1, 1.2f, .6f);
	else if (is ("secret")) arp (SECRET, 5, .09f, .11f, .8f, 3.5f, .8f, .7f);
	else if (is ("victory")) arp (WIN, 7, .12f, .15f, .7f, 1, 1.7f, .5f);
	else if (is ("defeat")) arp (LOSE, 5, .28f, .18f, 1.4f, 1, 1.6f, .7f);
	else if (is ("combat")) for (int i = 0; i < 3; i++) add ((float) i * .22f, 74, .6f, .30f, 0).slide = -1.2f, add ((float) i * .22f, mtof (i == 2 ? 57.0f : 50.0f), .13f, .5f, 0, 1.005f, 2.2f, .4f).wet = .4f;
	else if (is ("spawn") || is ("rumble")) add (0, 56, .55f, 1.0f, p).slide = -.5f, nz (0, 230, .42f, .8f, .9f, p);
	else if (is ("open")) for (int i = 0; i < 5; i++) add ((float) i * .08f, (170 + (float) i * 14) * d, .10f, .12f, p, 2.3f, 3.5f, .08f);
	else if (is ("close")) add (0, 95, .45f, .16f, p).slide = -1, nz (0, 600, .22f, .06f, .7f, p);
	else if (is ("locked")) wood (0, 380, .22f), wood (.11f, 340, .22f);
	else if (is ("trap")) nz (0, 2600, .30f, .05f, .5f, p), add (0, 200, .28f, .16f, p, 1.5f, 3, .06f).slide = 3;
	else if (is ("fire")) nz (0, 700, .38f, .40f, .9f, p), nz (.05f, 1500, .18f, .30f, .9f, p);
	else if (is ("boom")) nz (0, 300, .9f, .6f, .9f), add (0, 70, .8f, .6f).slide = -1.5f, nz (.03f, 1200, .35f, .25f, .8f);
	else if (is ("ice")) for (int i = 0; i < 8; i++) add ((float) i * .03f, mtof (91 + (float) (i * 7 % 13)), .045f, .35f, p, 2.7f, 1.2f).wet = .7f;
	else if (is ("bell")) add (0, mtof (62), .22f, 2.2f, 0, 3.5f, 1.2f, .8f).wet = .7f, add (.01f, mtof (69), .10f, 1.6f, 0, 2.7f, 1, .5f).wet = .7f;
	else if (is ("crow")) for (int i = 0; i < 3; i++) for (int k = 0; k < 2; k++) { Voice &v = add ((float) i * .30f + g_r.f (0, .06f), (620 - (float) k * 45) * d, .10f, .15f, g_r.f (-.7f, .7f), .5f, 5, 2); v.slide = -1.2f, v.att = .02f, v.wet = .35f; }
	else if (is ("thunder")) { nz (0, 160, .9f, 1.6f, .9f), nz (0, 900, .4f, .15f, .6f), nz (.35f, 110, .6f, 1.4f, .9f, .4f); }
	else if (is ("wind")) { Voice &v = nz (0, 500, .30f, 1.4f, .25f, p); v.att = .5f, v.wet = .3f; }
	else if (is ("splash")) nz (0, 1600, .36f, .22f, .9f, p), nz (.12f, 2600, .20f, .30f, .9f, p);
	else if (is ("page")) nz (0, 2600, .13f, .12f, .9f, p);
	else if (is ("micon")) add (0, 660, .10f, .06f, 0), add (.06f, 990, .10f, .09f, 0);
	else if (is ("micoff")) add (0, 880, .08f, .06f, 0), add (.06f, 590, .08f, .09f, 0);
	else if (is ("yourturn")) add (0, mtof (74), .08f, .5f, 0, 2, .6f).wet = .5f, add (.14f, mtof (81), .08f, .7f, 0, 2, .6f).wet = .5f;
	else if (is ("click") || is ("tap")) add (0, 900 * d, .13f, .035f, 0).slide = -2, nz (0, 3000, .06f, .02f);
}

// --- la musique : une harpe et un bourdon en dorien, qui laissent la place à la voix ; un tambour et une basse en combat ---

static const int SC[7] = { 0, 2, 3, 5, 7, 9, 10 }, PR[4][4] = { { 0, 6, 3, 0 }, { 0, 2, 6, 0 }, { 0, 3, 4, 0 }, { 5, 6, 0, 0 } };
static struct { double next = .5; int step = 0, bar = 0, prog = 0; int motif[8]; } N;
static float dg (int d) { int o = d >= 0 ? d / 7 : -((6 - d) / 7); return (float) (SC[d - o * 7] + o * 12); }

static void music (float dt, const AudioMood &a)
{
	if ((N.next -= dt) > 0) return;
	bool fight = a.busy > .5f;
	if (!N.step && N.bar % 8 == 0) { N.prog = g_r.i (4); int d = 7 + g_r.i (4); for (int &m : N.motif) m = g_r.f () < .42f ? -99 : (d = std::clamp (d + g_r.i (5) - 2, 5, 13)); }
	int s = N.step, c = PR[N.prog][N.bar % 4]; float st = fight ? .185f : .33f;
	auto v = [&] (float n, float amp, float dec, float pan, float ratio, float idx, float wet) -> Voice & { Voice &q = add (0, mtof (n), amp * .5f, dec, pan, ratio, idx, dec * .3f); q.music = true, q.wet = wet; return q; };
	float root = 38 + dg (c) - (c > 3 ? 12 : 0);
	if (!s) { Voice &q = v (root, fight ? .22f : .17f, st * 8, -.1f, 1.003f, .8f, .4f); q.att = fight ? .02f : .5f; Voice &r = v (root + 7, .09f, st * 8, .2f, 1.003f, .6f, .5f); r.att = .7f; }
	static const int AR[8] = { 0, 4, 7, 9, 11, 9, 7, 4 };
	if (!fight ? s % 2 == 0 || g_r.f () < .35f : true) v (50 + dg (c + AR[s]) - (c > 3 ? 12 : 0), fight ? .06f : .085f, fight ? .25f : 1.3f, s & 1 ? .4f : -.4f, 2.0f, .7f, .55f);
	if (int d = N.motif[s]; d > -99 && N.bar % 4 >= 1 && !(a.night > .8f && s % 2)) { Voice &q = v (62 + dg (d), .075f, fight ? .5f : 1.2f, .2f, 1, .5f, .7f); q.att = .05f; }
	if (fight) {
		if (s == 0 || s == 3 || s == 6) { Voice &q = add (0, 82, s ? .20f : .32f, .20f); q.slide = -2, q.music = true; }
		if (s % 2) { Voice &q = nz (0, 4200, .035f, .04f, .9f, .3f); q.music = true; }
		v (root + (s % 4 == 2 ? 7.0f : 0.0f), .15f, .18f, -.1f, 1, 1.8f, .1f);
	}
	N.next += st;
	if (++N.step == 8) N.step = 0, N.bar++;
}

}
