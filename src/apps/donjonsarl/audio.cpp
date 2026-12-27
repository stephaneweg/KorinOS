// audio.cpp -- Donjon SARL : les effets et la musique du donjon, sur le synthé de Korinville (audio.cpp là-bas).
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
	static const float HARP[5] = { 74, 77, 81, 86, 89 }, SPOOK[4] = { 57, 60, 63, 66 }, SAD[4] = { 69, 65, 62, 57 };
	auto wood = [&] (float t, float f, float a) { add (t, f * d, a, .06f, g_r.f (-.4f, .4f), 2.76f, 1.4f, .02f), nz (t, f * 2.2f, a * .5f, .02f, .5f, p); };
	if (is ("coin")) add (0, 1319 * d, .15f, .08f, p, 2, .5f), add (.06f, 1976 * d, .19f, .26f, p, 2.01f, .7f);
	else if (is ("bones")) for (int i = 0; i < 6; i++) wood ((float) i * .035f, 420 + (float) (i * 5 % 4) * 170, .16f - .01f * (float) i);
	else if (is ("clatter")) for (int i = 0; i < 9; i++) wood ((float) (i * i) * .008f, 900 - (float) i * 70 + (float) g_r.i (200), .13f - .010f * (float) i);
	else if (is ("trap")) nz (0, 2600, .22f, .05f, .5f, p), add (0, 180 * d, .24f, .14f, p, 1.5f, 2.5f, .05f).slide = 3;
	else if (is ("puzzle") || is ("lever")) add (0, 240 * d, .22f, .07f, p, 1.41f, 2, .03f), add (.09f, 180 * d, .26f, .10f, p, 1.41f, 2, .04f), nz (.09f, 900, .2f, .05f, .6f, p);
	else if (is ("chest")) add (0, 150, .18f, .16f, p, 1.3f, 3, .2f).slide = 1.5f, add (.14f, 1568 * d, .12f, .25f, p, 2, .8f), add (.20f, 2093 * d, .10f, .30f, p, 2, .8f);
	else if (is ("tidy")) nz (0, 2400, .16f, .09f, .9f, p), nz (.08f, 3300, .14f, .10f, .9f, p);
	else if (is ("pick")) add (0, 1568 * d, .13f, .10f, p, 2, .6f);
	else if (is ("body")) add (0, 120, .30f, .12f, p).slide = -2, nz (0, 500, .22f, .08f, .8f, p);
	else if (is ("thud") || is ("rumble")) add (0, 70, .55f, is ("rumble") ? .9f : .4f, p).slide = -1, nz (0, 260, .45f, is ("rumble") ? .7f : .25f, .9f, p);
	else if (is ("hit")) nz (0, 1600 * d, .18f, .04f, .5f, p), add (0, 620 * d, .10f, .09f, p, 2.7f, 2.2f, .04f);
	else if (is ("spell")) for (int i = 0; i < 6; i++) add ((float) i * .03f, mtof (80 + (float) (i * 4)) * d, .05f, .20f, p, 3, 1).wet = .5f;
	else if (is ("fire")) nz (0, 700, .30f, .35f, .9f, p), nz (.05f, 1500, .15f, .25f, .9f, p);
	else if (is ("dart")) add (0, 500 * d, .18f, .07f, p).slide = 5, add (.09f, 260, .16f, .09f, p).slide = 4;
	else if (is ("scare")) arp (SPOOK, 4, .03f, .07f, .5f, 1.01f, 2.4f, .5f);
	else if (is ("laugh")) for (int i = 0; i < 4; i++) add ((float) i * .09f, (330 - (float) i * 22) * d, .08f, .07f, p, 1, 2.2f, .06f).slide = 2;
	else if (is ("talk")) for (int i = 0; i < 4; i++) add ((float) i * .07f, (170 + (float) g_r.i (90)) * d, .07f, .05f, p, 1, 2.5f, .06f);
	else if (is ("cheer") || is ("applause")) { for (int i = 0; i < (is ("applause") ? 26 : 8); i++) nz (g_r.f (0, is ("applause") ? .9f : .3f), 1500 + (float) g_r.i (1500), .045f, .02f, .6f, g_r.f (-.6f, .6f)); for (int i = 0; i < 3; i++) add ((float) i * .05f, (420 + (float) i * 90) * d, .05f, .22f, p, 1, 1.8f, .2f).slide = .8f; }
	else if (is ("ko")) add (0, 700, .20f, .5f, p).slide = -2.4f, arp (SMALL, 3, .10f, .05f, .2f, 3, .8f, .5f);
	else if (is ("chain")) { arp (HARP, 5, .06f, .13f, .7f, 3, 1.2f, .6f); for (int i = 0; i < 7; i++) add (.34f + (float) i * .04f, mtof (86 + (float) (i * 5 % 17)), .04f, .5f, g_r.f (-.6f, .6f), 3, .6f).wet = .7f; }
	else if (is ("bubble")) add (0, 520 * d, .16f, .08f, p).slide = 3, add (.09f, 660 * d, .16f, .10f, p).slide = 3;
	else if (is ("seen")) add (0, 640, .12f, .12f, p, 1, 1.6f), add (.12f, 610, .12f, .22f, p, 1, 1.6f);
	else if (is ("caught") || is ("sad")) arp (SAD, 4, .16f, .17f, .5f, 1, 2.2f, .3f);
	else if (is ("bat")) { for (int i = 0; i < 7; i++) nz ((float) i * .07f, 1100, .20f, .04f, .8f, -.6f + .2f * (float) i); add (.1f, 3100, .06f, .10f, 0).slide = 2, add (.3f, 3400, .06f, .10f, .2f).slide = 2; }
	else if (is ("ticket")) add (0, 1175 * d, .08f, .07f, p, 2, .5f), nz (0, 3600, .06f, .03f, .5f, p);
	else if (is ("beer")) add (0, 1900 * d, .08f, .12f, p, 2.7f, 1.2f), add (.05f, 1500 * d, .07f, .14f, p, 2.7f, 1.2f);
	else if (is ("door")) add (0, 95, .20f, .30f, p, 1.5f, 3, .3f).slide = .8f;
	else if (is ("splash")) nz (0, 1200, .14f, .12f, .9f, p), add (.03f, 900 * d, .08f, .10f, p).slide = 3;
	else if (is ("smoke")) nz (0, 500, .30f, .5f, .95f, p), add (0, 200, .14f, .3f, p).slide = 4;
	else if (is ("roar")) { add (0, 82, .42f, .9f, p, .51f, 5, .7f).slide = -.6f; nz (0, 380, .40f, .8f, .9f, p); }
	else if (is ("solve")) arp (UP, 5, .05f, .09f, .35f, 2, .9f, .5f);
	else if (is ("loot")) for (int i = 0; i < 8; i++) add ((float) i * .045f, 1400 + (float) g_r.i (900), .06f, .16f, g_r.f (-.5f, .5f), 2, .7f);
	else if (is ("pop")) add (0, 520 * d, .22f, .09f, p).slide = 3.2f;
	else if (is ("item")) arp (UP, 5, .055f, .12f, .35f, 2, .9f, .45f);
	else if (is ("fanfare")) { arp (FAN, 7, .10f, .15f, .4f, 1, 1.8f, .4f); for (int i = 0; i < 3; i++) add (.70f, mtof (60 + (float) i * 4), .08f, 1.2f, 0, 2, 1).wet = .4f; }
	else if (is ("event")) for (int i = 0; i < 9; i++) add ((float) i * .10f, mtof (i % 3 == 2 ? 67.0f : 60.0f), .14f, .14f, i & 1 ? .3f : -.3f, 1, 2.4f, .1f).wet = .35f;
	else if (is ("upgrade")) arp (UP, 5, .045f, .10f, .5f, 3.01f, 1.6f, .5f), nz (0, 1500, .18f, .08f, .4f);
	else if (is ("level")) { arp (LEV, 7, .08f, .15f, .45f, 1, 1.7f, .4f); for (int i = 0; i < 9; i++) add (.6f + i * .04f, mtof (84 + (float) (i * 7 % 24)), .045f, .5f, g_r.f (-.6f, .6f), 3, .6f).wet = .7f; }
	else if (is ("combo")) for (int i = 0; i < 5; i++) add (i * .04f, mtof (76 + i * 2.0f), .11f, .22f, p, 2, 1).wet = .4f;
	else if (is ("tap")) nz (0, 900, .55f, .06f, .5f, p), add (0, 150 * d, .45f, .10f, p, 1.41f, 2, .04f).slide = -1.5f;
	else if (is ("place")) add (0, 130, .5f, .13f, p).slide = -2.5f, nz (0, 700, .35f, .10f, .8f);
	else if (is ("paint")) for (int i = 0; i < 3; i++) nz (i * .10f, 1500 + i * 400.0f, .20f, .10f, .9f);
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

// --- la musique : une petite troupe — basson en pizzicato, clavecin, cloches — en mineur, qui trottine ; elle s'épaissit
//     quand les salles se remplissent, et se fait berceuse la nuit et sur l'écran titre ---------------------------------

static const int PR[5][4] = { { 0, 5, 3, 4 }, { 0, 3, 0, 4 }, { 0, 6, 5, 4 }, { 5, 3, 0, 4 }, { 3, 0, 5, 4 } }, SC[7] = { 0, 2, 3, 5, 7, 8, 11 };
static struct { double next = .8; int step = 0, bar = 0, prog = 0, key = 2, lead = 0; int motif[2][12]; } N;
static float dg (int d) { int o = d >= 0 ? d / 7 : -((6 - d) / 7); return (float) (SC[d - o * 7] + o * 12); }

static void music (float dt, const AudioMood &a)
{
	N.next -= dt;
	if (N.next > 0) return;
	if (N.step == 0 && N.bar % 16 == 0) {
		N.prog = g_r.i (5), N.lead = g_r.i (3); static const int K[4] = { 2, 0, -3, 4 }; if (g_r.i (3) == 0) N.key = K[g_r.i (4)];
		for (auto &m : N.motif) { int d = 7 + g_r.i (3); for (int i = 0; i < 12; i++) { float p = i % 6 == 0 ? .85f : i % 3 == 0 ? .6f : i % 3 == 2 ? .45f : .15f; if (g_r.f () > p) { m[i] = -99; continue; } d = std::clamp (d + g_r.i (5) - 2, 4, 13), m[i] = d; } }
	}
	int s = N.step, bar = N.bar % 16, ph = bar / 4, c = PR[(N.prog + (ph == 2 ? 2 : 0)) % 5][bar % 4];	// une mesure : douze pas, à 6/8
	bool calm = a.busy < .12f; float bpm = calm ? 76 : 92 + a.busy * 14, st = 60 / bpm / 3, g = .5f, k = (float) N.key;
	auto v = [&] (float n, float amp, float dec, float pan, float ratio, float idx, float id, float wet) { Voice &q = add (0, mtof (n), amp * g, dec, pan, ratio, idx, id); q.music = true, q.wet = wet; };
	float root = 38 + k + dg (c) + (c > 4 ? -12 : 0);
	if (s == 0 || s == 6) v (root + (s ? 7 : 0), .30f, calm ? .8f : .26f, -.1f, 1, 2.2f, .08f, .12f);	// basson
	else if (!calm && s % 3 == 0) v (root + 12, .16f, .16f, -.1f, 1, 1.8f, .05f, .10f);
	static const int AR[12] = { 0, 2, 4, 7, 4, 2, 0, 2, 4, 6, 4, 2 };	// clavecin
	if (!calm ? s % 3 != 0 || ph == 3 : s % 3 == 0) v (62 + k + dg (c + AR[s] - (c > 3 ? 7 : 0)), calm ? .080f : .050f, calm ? .9f : .22f, s & 1 ? .45f : -.45f, 3.0f, calm ? .7f : 1.3f, .10f, .4f);
	int d = N.motif[ph == 2 || (bar & 3) == 3][s];
	if (d > -99 && bar >= 2 && !(calm && s % 3)) {
		if (s % 6 == 0) d = d / 2 * 2 + c % 2;	// (sur l'accord)
		float n = 62 + k + dg (d - 2); if (n > 88) n -= 12;
		if (calm) v (n, .11f, 1.6f, .25f, 3.5f, .6f, .3f, .75f);		// cloches
		else if (N.lead == 0) v (n, .13f, .34f, .15f, 1, 1.6f, .25f, .4f);	// hautbois
		else if (N.lead == 1) v (n, .12f, .20f, .15f, 4, 1.0f, .05f, .5f);	// xylophone (en os)
		else v (n, .12f, .50f, .15f, 2, 1.1f, .20f, .5f);
	}
	if (!calm) {
		if (s % 12 == 0) { Voice &q = add (0, 78, .34f * g, .16f); q.slide = -3, q.music = true; }
		if (s % 6 == 3) { Voice &q = nz (0, 5200, .055f * g, .04f, .9f, .3f); q.music = true; }
		if (a.busy > .55f && s % 3 == 2) { Voice &q = add (0, 760, .10f * g, .04f, -.3f, 2.76f, 1.4f, .02f); q.music = true; }
	}
	N.next += st;
	if (++N.step == 12) N.step = 0, N.bar++;
}

}
