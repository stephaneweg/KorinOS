// audio.cpp -- Korinville : un petit synthé (audio.h). Des voix à modulation de fréquence ou de bruit filtré, une boîte à
// musique qui improvise sur des grilles d'accords, un écho de salle.
#include "audio.h"
#include "vmath.h"
#include <string.h>
#include <algorithm>

namespace kv {

static const float SR = 44100, TAU = 6.2831853f;

struct Voice {
	bool on = false;
	float wait = 0, t = 0, f = 440, slide = 0, amp = 0, att = 0.002f, dec = 0.2f, pan = 0, ratio = 0, idx = 0, idec = 0.1f, noise = 0, fc = 2000, q = 0.8f, wet = 0.2f;
	float ph = 0, pm = 0, lo = 0, bp = 0;
	bool music = false;
};
static Voice g_v[72];
static Rng g_r;

static Voice &add (float wait, float f, float amp, float dec, float pan = 0, float ratio = 0, float idx = 0, float idec = 0.1f)
{
	Voice *b = &g_v[0];
	for (Voice &v : g_v) if (!v.on) { b = &v; break; } else if (v.t / v.dec > b->t / b->dec) b = &v;
	*b = Voice ();
	b->on = true, b->wait = wait, b->f = f, b->amp = amp, b->dec = dec, b->pan = pan, b->ratio = ratio, b->idx = idx, b->idec = idec;
	return *b;
}
static Voice &nz (float wait, float fc, float amp, float dec, float q = 0.7f, float pan = 0) { Voice &v = add (wait, 0, amp, dec, pan); v.noise = 1, v.fc = fc, v.q = q; return v; }
[[maybe_unused]] static float mtof (float n) { return 440 * powf (2, (n - 69) / 12); }

#ifndef KV_OWN_SOUNDS	// (Korin Arcade reprend le synthé avec ses effets et sa musique : src/apps/korinarcade/audio.cpp)
void audioPlay (const char *n)
{
	auto is = [&] (const char *s) { return !strcmp (n, s); };
	float p = g_r.f (-0.25f, 0.25f), d = g_r.f (0.97f, 1.03f);
	if (is ("coin")) add (0, 1319 * d, .16f, .09f, p, 2, .5f), add (.07f, 1976 * d, .20f, .28f, p, 2.01f, .7f);
	else if (is ("pop")) add (0, 520 * d, .22f, .09f, p).slide = 3.2f;
	else if (is ("gem")) for (int i = 0; i < 4; i++) add (i * .05f, mtof (84 + (float) (i * 5 % 12) + i), .10f, .5f, p + i * .1f, 3.5f, 1.2f, .3f).wet = .5f;
	else if (is ("item")) for (int i = 0; i < 5; i++) { static const float N[5] = { 76, 79, 83, 86, 91 }; add (i * .055f, mtof (N[i]), .11f, .4f, -.3f + i * .15f, 2, .8f, .2f).wet = .5f; }
	else if (is ("hammer")) nz (0, 1900 * d, .55f, .05f, .5f), add (0, 210 * d, .40f, .09f, p, 1.41f, 2, .04f).slide = -1.5f, nz (.15f, 2300 * d, .22f, .04f, .5f);
	else if (is ("built")) for (int i = 0; i < 4; i++) { static const float N[4] = { 72, 76, 79, 84 }; add (i * .08f, mtof (N[i]), .15f, .45f, -.2f + i * .13f, 1, .9f, .2f).wet = .35f; }
	else if (is ("fanfare") || is ("level") || is ("quest")) {
		static const float A[3][7] = { { 67, 72, 76, 79, 0, 76, 79 }, { 60, 64, 67, 72, 76, 79, 84 }, { 74, 79, 83, 86, 0, 0, 0 } };
		int k = is ("fanfare") ? 0 : is ("level") ? 1 : 2;
		for (int i = 0; i < 7; i++) if (A[k][i] > 0) { float dd = i == 6 || (k == 2 && i == 3) ? 1.1f : .28f; add (i * .095f, mtof (A[k][i]), .16f, dd, -.15f, 1, 1.6f, .25f).wet = .4f, add (i * .095f, mtof (A[k][i] - 12), .10f, dd, .15f, 2, 1.0f, .2f).wet = .4f; }
		if (k == 1) for (int i = 0; i < 9; i++) add (.7f + i * .04f, mtof (84 + (float) (i * 7 % 24)), .045f, .5f, g_r.f (-.6f, .6f), 3, .6f).wet = .7f;
	} else if (is ("place")) add (0, 130, .5f, .13f, p).slide = -2.5f, nz (0, 700, .35f, .10f, .8f);
	else if (is ("crash")) for (int i = 0; i < 5; i++) nz (i * .055f, 900 - i * 120.0f, .38f, .13f, .7f, p), add (i * .055f, 95 - i * 8.0f, .3f, .12f, p).slide = -1.5f;
	else if (is ("rock")) for (int i = 0; i < 3; i++) nz (i * .07f, 1300 - i * 250.0f, .42f, .06f, .35f, p);
	else if (is ("chop")) nz (0, 1100, .45f, .05f, .4f), add (0, 170, .35f, .08f, p), nz (.13f, 3600, .14f, .35f, 1.0f);
	else if (is ("supply")) for (int i = 0; i < 3; i++) add (i * .07f, (210 + i * 45) * d, .28f, .08f, p, 1.5f, 1, .03f);
	else if (is ("plant")) nz (0, 1700, .24f, .10f, .9f), nz (.09f, 2300, .20f, .10f, .9f), add (.12f, 660, .10f, .12f, p).slide = 2;
	else if (is ("combo")) for (int i = 0; i < 6; i++) add (i * .04f, mtof (76 + i * 2.0f), .12f, .25f, p, 2, 1).wet = .4f;
	else if (is ("no")) add (0, 196, .24f, .14f, 0, 1, 1.5f), add (.12f, 165, .24f, .20f, 0, 1, 1.5f);
	else if (is ("ship")) for (int i = 0; i < 2; i++) { Voice &v = add (i * .95f, 98, .34f, i ? 1.1f : .45f, .25f, 1.005f, 2.6f, 9); v.att = .09f, v.wet = .6f; }
	else if (is ("train")) for (int i = 0; i < 2; i++) for (int k = 0; k < 3; k++) { static const float N[3] = { 74, 78, 81 }; Voice &v = add (i * .42f, mtof (N[k]), .10f, i ? .75f : .28f, -.25f, 1, .8f, 2); v.att = .03f, v.wet = .5f; }
	else if (is ("click")) add (0, 900 * d, .16f, .035f, 0).slide = -2, nz (0, 3000, .07f, .02f);
	else if (is ("open")) add (0, 420, .15f, .09f).slide = 3, add (.05f, 740, .09f, .10f);
	else if (is ("close")) add (0, 640, .13f, .09f).slide = -3;
	else if (is ("turn")) nz (0, 900, .16f, .16f, 1.0f), add (0, 300, .10f, .14f).slide = 2.5f;
}

// --- la boîte à musique : des phrases de 4 mesures, un motif qui revient, trois couleurs ------------------------------

static const int PROG[6][4] = { { 0, 4, 5, 3 }, { 0, 5, 3, 4 }, { 3, 4, 2, 5 }, { 0, 2, 3, 4 }, { 5, 3, 0, 4 }, { 1, 4, 0, 0 } };
static const int SCALE[7] = { 0, 2, 4, 5, 7, 9, 11 };
static struct { double next = 0.8; int step = 0, bar = 0, prog = 0, color = 0, key = 0, rest = 0; int motif[2][16]; float swing = 0; } M;

static float deg (int d) { int o = d >= 0 ? d / 7 : -((6 - d) / 7); return (float) (SCALE[d - o * 7] + o * 12); }

static void compose ()
{
	M.prog = g_r.i (6), M.color = g_r.i (3), M.swing = g_r.f (0, .28f);
	static const int K[4] = { 0, 5, -5, 2 };
	if (g_r.i (3) == 0) M.key = K[g_r.i (4)];
	for (auto &m : M.motif) {
		int d = 4 + g_r.i (4);
		for (int i = 0; i < 16; i++) {
			float p = i % 4 == 0 ? .72f : i % 2 == 0 ? .48f : .14f;
			if (g_r.f () > p) { m[i] = -99; continue; }
			d += g_r.i (5) - 2;
			d = std::clamp (d, 1, 11);
			m[i] = d;
		}
	}
	M.rest = g_r.i (4) == 0 ? 2 : 0;
}

static void music (float dt, const AudioMood &a)
{
	M.next -= dt;
	if (M.next > 0) return;
	float bpm = lerp (102, 76, a.night) + a.busy * 6, st = 15 / bpm;
	if (M.step == 0 && M.bar % 16 == 0) compose ();
	int s = M.step, bar = M.bar % 16, ph = bar / 4, c = PROG[(M.prog + (ph == 2)) % 6][bar % 4];
	float g = 0.55f, root = 48 + (float) M.key + deg (c), late = s & 1 ? M.swing * st : 0;
	bool quiet = a.night > 0.5f, breakd = ph == 2 && M.rest;
	auto note = [&] (float n, float amp, float dec, float pan, float ratio, float idx, float id, float wet) { Voice &v = add (late, mtof (n), amp * g, dec, pan, ratio, idx, id); v.music = true, v.wet = wet; };
	// la basse
	if (!breakd && (s == 0 || s == 10 || (s == 6 && !quiet && a.busy > .3f))) note (root - 12 + (s == 10 ? 7 : 0), .34f, .42f, 0, 1, .6f, .12f, .05f);
	// les accords : arpège de guitare (0), piano doux (1), marimba (2)
	int in = quiet ? 1 : M.color;
	if (in == 0 && s % 2 == 0) { static const int A[8] = { 0, 2, 4, 2, 7, 4, 2, 4 }; note (60 + M.key + deg (c + A[s / 2] - (c > 3 ? 7 : 0)), .13f, .55f, .3f, 2, .9f, .10f, .3f); }
	if (in == 1 && (s == 0 || (s == 8 && !quiet) || s == 14)) for (int k = 0; k < 3; k++) note (60 + M.key + deg (c + k * 2 - (c > 3 ? 7 : 0)), s == 14 ? .06f : .11f, quiet ? 1.6f : .9f, -.3f + k * .2f, 1, .55f, .5f, .45f);
	if (in == 2 && (s % 4 == 2 || s == 8)) for (int k = 0; k < 2; k++) note (60 + M.key + deg (c + k * 4 - (c > 3 ? 7 : 0)), .13f, .20f, .35f, 4, .8f, .03f, .3f);
	// la mélodie : motif A A' B A, transposé par l'accord
	int d = M.motif[ph == 2 || (bar & 3) == 3][s];
	if (d > -99 && !(quiet && s % 4) && !(breakd && (s & 3))) {
		if (s % 8 == 0) d = d / 2 * 2 + (d / 2 * 2 - c % 2) % 2;	// (appuis sur l'accord)
		float n = 67 + (float) M.key + deg (d - 2);
		if (n > 90) n -= 12;
		if (M.color == 2 && !quiet) note (n, .22f, .30f, -.2f, 4, 1.1f, .035f, .35f);
		else if (quiet) note (n, .16f, 1.5f, -.2f, 3.5f, .7f, .35f, .7f);
		else note (n, .19f, .60f, -.2f, 1, 1.3f, .18f, .4f);
	}
	// un rien de percussion
	if (!quiet && !breakd && bar >= 4) {
		if (s % 8 == 0) { Voice &v = add (0, 105, .30f * g, .10f); v.slide = -5, v.music = true; }
		if (s % 8 == 4) { Voice &v = nz (0, 1700, .12f * g, .07f, .8f, .1f); v.music = true, v.wet = .3f; }
		if (s % 2 == 0 || a.busy > .6f) { Voice &v = nz (late, 7500, (s % 4 == 2 ? .055f : .028f) * g, .030f, 1, -.35f); v.music = true; }
	}
	M.next += st;
	if (++M.step == 16) M.step = 0, M.bar++;
}

#endif

// --- l'écho : quatre peignes, deux passe-tout -------------------------------------------------------------------------

static float g_c[4][2200], g_ap[2][700]; static int g_ci[4], g_ai[2]; static float g_cl[4];
static const int CL[4] = { 1557, 1617, 1491, 1922 }, AL[2] = { 225, 556 };
static float reverb (float x)
{
	float o = 0;
	for (int i = 0; i < 4; i++) { float &b = g_c[i][g_ci[i]], y = b; g_cl[i] += (y - g_cl[i]) * .55f, b = x + g_cl[i] * .80f, g_ci[i] = (g_ci[i] + 1) % CL[i], o += y; }
	o *= .25f;
	for (int i = 0; i < 2; i++) { float &b = g_ap[i][g_ai[i]], y = b; float v = o + y * .5f; b = v, o = y - v * .5f, g_ai[i] = (g_ai[i] + 1) % AL[i]; }
	return o;
}

void audioInit (unsigned seed) { g_r.s = seed | 1; for (Voice &v : g_v) v.on = false; }

void audioRender (short *out, int n, const AudioMood &a)
{
	static float mg = 0, sg = 0, seaLp = 0, seaPh = 0, bird = 3, cricket = 0;
	const float dt = 1 / SR;
	if (a.music > 0 || mg > .001f) music ((float) n * dt, a);
	// les oiseaux du jour, les grillons de la nuit
	bird -= (float) n * dt;
#ifndef KV_OWN_SOUNDS
	if (bird <= 0) {
		bird = g_r.f (2.5f, 9);
		float p = g_r.f (-.8f, .8f), f = g_r.f (2300, 3600);
		if (a.night < .4f) for (int i = 0, k = 2 + g_r.i (4); i < k; i++) { Voice &v = add (i * g_r.f (.09f, .16f), f * g_r.f (.9f, 1.15f), .020f, .06f, p); v.slide = g_r.f (-3, 4), v.wet = .6f; }
		else if (a.night > .6f) for (int i = 0; i < 6; i++) { Voice &v = add (i * .055f, 4300, .010f, .02f, p); v.wet = .4f; }
	}
#endif
	(void) cricket;
	for (int i = 0; i < n; i++) {
		mg += (a.music - mg) * .0004f, sg += (a.sfx - sg) * .002f;
		float l = 0, r = 0, w = 0;
		for (Voice &v : g_v) {
			if (!v.on) continue;
			if (v.wait > 0) { v.wait -= dt; continue; }
			float e = v.t < v.att ? v.t / v.att : expf (-(v.t - v.att) / v.dec * 2.3f);
			if (v.t > v.att && e < .002f) { v.on = false; continue; }
			float s;
			if (v.noise > 0) {
				float x = g_r.f () * 2 - 1, f = std::min (.9f, 2 * sinf (PI * v.fc / SR));
				v.lo += f * v.bp; float hp = x - v.lo - v.q * v.bp; v.bp += f * hp; s = v.bp;
			} else {
				float f = v.f * (v.slide != 0 ? powf (2, v.slide * v.t) : 1);
				v.ph += f * dt; if (v.ph >= 1) v.ph -= floorf (v.ph);
				float md = 0;
				if (v.idx > 0) { v.pm += f * v.ratio * dt; if (v.pm >= 1) v.pm -= floorf (v.pm); md = v.idx * expf (-v.t / v.idec) * sinf (v.pm * TAU); }
				s = sinf (v.ph * TAU + md);
			}
			v.t += dt;
			s *= e * v.amp * (v.music ? mg * 1.5f : sg);
			l += s * (.5f - v.pan * .5f) * 1.3f, r += s * (.5f + v.pan * .5f) * 1.3f, w += s * v.wet;
		}
		if (a.sea > .02f) { seaPh += dt * .11f; float x = g_r.f () * 2 - 1; seaLp += (x - seaLp) * .035f; float s = seaLp * a.sea * sg * (.22f + .16f * sinf (seaPh * TAU)); l += s, r += s; }
		float rv = reverb (w);
		l += rv * .9f, r += rv * .9f;
		auto sat = [] (float x) { x *= 1.15f; return x / (1 + fabsf (x) * .35f); };
		out[i * 2] = (short) (clampf (sat (l), -1, 1) * 32000), out[i * 2 + 1] = (short) (clampf (sat (r), -1, 1) * 32000);
	}
}

}
