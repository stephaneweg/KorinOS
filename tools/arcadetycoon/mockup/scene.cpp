#include "host_egl.h"
#include "../../../../../home/user/KorinOS/src/apps/korinville/gfx.h"
#include "../../../../../home/user/KorinOS/src/apps/korinville/ui.h"
#include <algorithm>
#include <string.h>
using namespace kv;
namespace kv { const char *tr (const char *s) { return s; } }
static void A (const char *n, float x, float z, float deg = 0, float s = 1, int var = 0, float y = 0) { int m = G.model (n); if (m < 0) { printf ("? %s\n", n); return; } G.add (m, inst ({ x, y, z }, deg * PI / 180, s, hashf ((int) (x * 9), (int) (z * 9), 5), var)); }
static float lt[MAPW * FINE * MAPH * FINE * 3];
static void L (float x, float z, float r, float cr, float cg, float cb) { for (int j = 0; j < MAPH * FINE; j++) for (int i = 0; i < MAPW * FINE; i++) { float dx = (i + .5f) / FINE - x, dz = (j + .5f) / FINE - z, d = 1 - sqrtf (dx * dx + dz * dz) / r; if (d > 0) { float *p = &lt[(j * MAPW * FINE + i) * 3]; p[0] += cr * d * d, p[1] += cg * d * d, p[2] += cb * d * d; } } }
static int np;
static void man (float x, float z, float deg) { static const char *N[] = { "man_a", "girl_a", "man_b", "girl_b", "man_c", "girl_c", "man_d", "girl_d", "man_e", "girl_e", "man_f", "girl_f" }; A (N[(np++ * 7) % 12], x, z, deg); }
int main (int c, char **v)
{
	int W = 1920, H = 1080; float night = c > 3 ? atof (v[3]) : 0.6f, half = c > 4 ? atof (v[4]) : 9.4f, ax = c > 5 ? atof (v[5]) : 30, az = c > 6 ? atof (v[6]) : 27.2f;
	if (!hostGL (W, H)) return 1;
	auto pak = hostFile (v[1]); std::string e; if (!G.init (pak.data (), pak.size (), e)) return puts (e.c_str ()), 1;
	Quality q; q.msaa = 4, q.shadow = 4096; G.setQuality (q);
	std::vector<uint8_t> cells (MAPW * MAPH * 4), fine (MAPW * FINE * MAPH * FINE * 4), li (fine.size ());
	auto cell = [&] (int x, int z, int k, int m = 0) { uint8_t *p = &cells[(z * MAPW + x) * 4]; p[0] = k, p[1] = m, p[2] = p[3] = 0; };
	for (int x = 0; x < MAPW; x++) cell (x, 41, 1, 5), cell (x, 13, 1, 5), cell (x, 39, 2), cell (x, 38, 2);
	for (int z = 0; z < MAPH; z++) if (z != 41 && z != 13) cell (44, z, 1, 10), cell (16, z, 1, 10); else cell (44, z, 1, 15), cell (16, z, 1, 15);
	for (size_t i = 0; i < fine.size (); i += 4) fine[i] = 255;
	const int X0 = 20, X1 = 40, Z0 = 18, Z1 = 37, XM = 25, XS = 31, ZB = 24, ZS = 28;
	for (int x = X0; x < X1; x++) L (x + .5f, ZB + .5f, 2.2f, x < XS ? .35f : 0, .05f, x < XS ? .55f : 0);
	for (int z = ZB; z < Z1; z++) L (X0 + .5f, z + .5f, 2.4f, .45f, .05f, .6f);
	for (int x = XS + 1; x < X1; x += 3) for (int z = Z0 + 2; z < ZS; z += 3) L (x, z, 3.6f, .62f, .42f, .2f);
	for (int x = X0 + 1; x < XS; x += 3) for (int z = Z0 + 1; z < ZB; z += 3) L (x, z, 3.4f, .5f, .55f, .6f);
	for (int x = X0 + 3; x < X1; x += 4) for (int z = ZS + 1; z < Z1; z += 4) { int k = (x + z) / 4 % 3; L (x, z, 3.6f, k == 0 ? .55f : .2f, k == 1 ? .4f : .18f, k == 2 ? .7f : .45f); }
	L (30, 38, 4, .7f, .35f, .5f), L (30, 26, 4, .3f, .3f, .5f);
	for (size_t i = 0; i < li.size () / 4; i++) for (int k = 0; k < 3; k++) li[i * 4 + k] = (uint8_t) (255 * (1 - expf (-1.25f * lt[i * 3 + k])));
	G.setCells (cells.data ()), G.setFine (fine.data ()), G.setLights (li.data ());
	View w; w.w = W, w.h = H, w.half = half, w.at = { ax, 0, az };
	Light l; float d = 1 - night; l.night = night; l.sunDir = norm ({ .55f, 1.0f, .28f }); l.sunCol = v3 { 1.0f, .93f, .82f } * (0.25f + .85f * d); l.sky = v3 { .42f, .44f, .62f } * (.45f + .65f * d); l.ground = v3 { .30f, .27f, .36f } * (.5f + .5f * d); l.time = 2;
	G.begin (w, l);
	for (int z = Z0; z < Z1; z++) for (int x = X0; x < X1; x++) {
		bool back = z < ZB && x < XS, sn = x >= XS && z < ZS;
		A (back ? (x < XM ? "parquet" : "concrete") : sn ? "tileA" : (std::string ("carpet") + char ('0' + (int) (hashf (x, z, 3) * 5.99f))).c_str (), x + .5f, z + .5f, sn || back ? 0 : 90 * (int) (hashf (z, x, 9) * 4), 1, 0, .1f);
	}
	const float F = .1f;
	auto B = [&] (const char *n, float x, float z, float deg = 0, float s = 1, int var = 0, float y = 0) { A (n, x, z, deg, s, var, y + F); };
	auto M = [&] (float x, float z, float deg) { static const char *N[] = { "man_a", "girl_a", "man_b", "girl_b", "man_c", "girl_c", "man_d", "girl_d", "man_e", "girl_e", "man_f", "girl_f" }; B (N[(np++ * 7) % 12], x, z, deg); };
	// murs du fond
	for (int x = X0; x < X1; x++) B (x < XM ? "w4" : x < XS ? "w2" : "w3", x + .5f, Z0);
	for (int z = Z0; z < Z1; z++) B (z < ZB ? "w4" : "w1", X0, z + .5f, 90);
	// cloisons
	for (int x = X0; x < XS; x++) B (x == 23 || x == 28 ? "wdoor" : "w1l", x + .5f, ZB);
	for (int z = Z0; z < ZB; z++) { if (z != 21) B ("w2l", XM, z + .5f, 90); if (z != 21) B ("w3l", XS, z + .5f, 90); }
	// façade
	for (int x = X0; x < X1; x++) if (x < 28 || x > 31) B ("front", x + .5f, Z1);
	for (int z = Z0; z < Z1; z++) B ("front", X1, z + .5f, 90);
	B ("pillar", 28, Z1), B ("pillar", 32, Z1), B ("pillar", X1, Z1), B ("pillar", X0, Z1), B ("gate", 30, Z1);
	// bornes : le long du mur de gauche, îlots
	for (int i = 0; i < 11; i++) { float z = 26.0f + i * .95f; B (("cab" + std::to_string (i * 5 % 8)).c_str (), X0 + .55f, z, 90, 1.12f); if (i % 5 != 3) M (X0 + 1.2f, z, -90); }
	for (int k = 0; k < 2; k++) for (int i = 0; i < 5; i++) { float x = 23.6f + i * .7f, z = 31.6f; B (("cab" + std::to_string ((i * 3 + k * 4 + 1) % 8)).c_str (), x, z + (k ? -.31f : .31f), k ? 180 : 0, 1.12f); if ((i + k) % 3) M (x, z + (k ? -1.0f : 1.0f), k ? 0 : 180); }
	for (int i = 0; i < 3; i++) { B ("racer", 21.9f + i * 1.15f, 25.0f, 0, 1.0f); B (i == 1 ? "girl_c" : "man_e", 21.9f + i * 1.15f, 25.35f, 180, .85f, 0, .2f); }
	B ("a_dance-machine", 27.0f, 28.4f, 0, 1.5f, 0); M (27.0f, 29.1f, 180);
	for (int i = 0; i < 4; i++) B ("prizeshelf", 26.9f + i, 24.45f - .0f);
	for (int i = 0; i < 4; i++) B ("counter", 26.9f + i, 25.75f); B ("girl_e", 27.8f, 25.2f, 0), B ("man_c", 29.5f, 25.2f, 0); M (27.2f, 26.4f, 170), M (28.6f, 26.4f, 185), M (29.4f, 26.45f, 180);
	for (int i = 0; i < 3; i++) B (i % 2 ? "skee2" : "skee", 34.0f + i * .72f, 29.6f, 0, 1.12f), i != 1 ? M (34.0f + i * .72f, 31.1f, 180) : (void) 0;
	B ("a_basketball-game", 36.9f, 29.4f, 0, 1.25f), B ("a_basketball-game", 37.9f, 29.4f, 0, 1.25f, 1), M (36.9f, 30.5f, 180);
	for (int i = 0; i < 4; i++) B ("a_claw-machine", 29.6f + (i % 2) * .85f, 31.6f + (i / 2) * .9f, i / 2 ? 0 : 180, 1.12f, i % 3); M (29.6f, 33.5f, 180), M (30.6f, 30.5f, 0), M (31.3f, 32, -90);
	for (int i = 0; i < 4; i++) B ("a_pinball", 36.6f + i * .85f, 32.6f, 0, 1.2f, i % 3), i != 2 ? M (36.6f + i * .85f, 33.5f, 180) : (void) 0;
	B ("a_air-hockey", 34.6f, 34.0f, 0, 1.5f), M (33.5f, 34, 90), M (35.7f, 34, -90); B ("a_air-hockey", 34.6f, 35.8f, 0, 1.5f, 1), M (33.5f, 35.8f, 90);
	B ("a_ticket-machine", 33.2f, 30.4f, 0, 1.1f), B ("a_vending-machine", 32.7f, 28.55f, 0, 1.15f, 1),  B ("a_gacha", 33.1f, 28.6f); B ("a_prize-wheel", 22.0f, 35.6f, 45, 1.5f), M (22.8f, 35.0f, 220);
	B ("bin", 33.0f, 33.0f), B ("bin", 27.4f, 33.6f);
	M (28.8f, 35.4f, 180), M (30.2f, 36.0f, 180), M (31.0f, 34.8f, 200), M (25.0f, 34.2f, 60), M (25.7f, 34.5f, 240), M (32.2f, 30.0f, 0);
	for (int i = 0; i < 6; i++) B (("cab" + std::to_string ((i * 3 + 2) % 8)).c_str (), 23.3f + i * .72f, 34.5f, 0, 1.12f), i % 3 ? M (23.3f + i * .72f, 35.4f, 180) : (void) 0;
	B ("a_dance-machine", 24.6f, 28.6f, 0, 1.5f, 1), M (24.6f, 29.3f, 180), B ("a_gambling-machine", 37.6f, 35.4f, 0, 1.2f), B ("a_gambling-machine", 38.4f, 35.4f, 0, 1.2f, 1), M (37.6f, 36.2f, 180), M (25.4f, 30.2f, 20), M (23.6f, 30.0f, 150), M (28.6f, 29.8f, 210), M (32.0f, 34.6f, 90), M (32.6f, 34.8f, -70), M (28.0f, 32.0f, -30), M (36.0f, 31.2f, 0);
	// snack
	static const char *K[] = { "kfridge", "ksink", "kstove", "kcount", "koven", "kcount" }; for (int i = 0; i < 6; i++) B (K[i], 32.0f + i * .95f, 18.65f); B ("khood", 33.9f, 18.6f, 0, 1, 0, .85f);
	for (int i = 0; i < 6; i++) B ("counter2", 32.0f + i, 20.7f); for (int i = 0; i < 3; i++) B ("menuboard", 35.6f + i, 18.08f, 0, 1, 0, .95f); B ("popcorn", 38.6f, 18.7f, 0, 1.3f), B ("popcorn", 39.3f, 18.7f, 0, 1.3f);
	B ("a_cash-register", 34.0f, 20.7f, 0, .6f, 0, .4f), B ("burger", 32.6f, 20.7f, 0, 1, 0, .445f), B ("fries", 33.0f, 20.8f, 40, 1, 0, .445f), B ("soda", 35.0f, 20.75f, 0, 1, 0, .445f), B ("burger", 36.1f, 20.7f, 0, 1, 0, .445f), B ("soda", 36.4f, 20.8f, 0, 1, 0, .445f);
	B ("man_b", 34.2f, 20.0f, 0), B ("girl_b", 36.0f, 19.7f, 180), B ("worker", 33.2f, 19.7f, 180); M (34.0f, 21.5f, 180), M (34.4f, 22.2f, 170), M (35.8f, 21.5f, 180);
	for (int k = 0; k < 3; k++) { float z = 22.4f + k * 1.75f; B ("booth", 39.2f, z - .42f, 0, .95f), B ("booth", 39.2f, z + .75f, 180, .95f), B ("counter2", 39.3f, z + .17f, 0, .55f, 0, 0); B ("burger", 39.2f, z + .17f, 0, .7f, 0, .25f); if (k != 1) M (39.0f, z - .28f, 0); }
	for (int i = 0; i < 4; i++) { float x = 33.0f + (i % 2) * 2.4f, z = 23.8f + (i / 2) * 2.2f; B (i % 2 ? "tab" : "tabd", x, z); B ("chair", x + .55f, z, -90), B ("chair", x - .55f, z, 90); if (i != 2) M (x - .5f, z, 90); if (i == 1 || i == 0) M (x + .5f, z, -90); }
	A ("neon4", X1 - 1.6f, Z0 + .12f, 0, 1, 0, 1.1f), A ("neon2", 32.4f, Z0 + .12f, 0, 1.0f, 0, 1.35f), A ("neon1", X0 + .13f, 29.0f, 90, 1.6f, 0, 1.12f), A ("neon3", 28.4f, ZB + .1f, 0, 1.0f, 0, 1.35f);
	for (int i = 0; i < 4; i++) A (("poster" + std::to_string (i)).c_str (), X0 + .08f, 32.0f + i * 1.0f, 90, .9f, 0, .95f);
	// atelier
	B ("bench", 26.8f, 18.6f), B ("bench", 28.5f, 18.6f), B ("pegboard", 26.8f, 18.08f, 0, 1, 0, .75f), B ("pegboard", 28.4f, 18.08f, 0, 1, 0, .75f), B ("rack", 30.3f, 18.5f), B ("rack", 30.6f, 20.0f, 90), B ("kitcab", 26.4f, 21.8f, 20, 1.12f), B ("cab3", 27.6f, 21.6f, 0, 1.12f), B ("kitcab", 28.8f, 21.9f, -15, 1.12f), B ("truck", 25.8f, 23.2f, 60), B ("crateb", 30.2f, 23.1f), B ("cratet", 29.6f, 23.3f, 30);
	B ("worker", 26.5f, 22.5f, 190), B ("worker", 28.9f, 22.6f, 175), B ("worker", 27.3f, 19.3f, 180);
	// studio
	B ("desk", 21.6f, 19.0f), B ("desk", 23.4f, 19.0f), B ("ochair", 21.6f, 19.7f, 180), B ("ochair", 23.4f, 19.7f, 180), B ("girl_d", 21.6f, 19.75f, 180, .95f, 0, .08f), B ("man_d", 23.4f, 19.75f, 180, .95f, 0, .08f), B ("whiteboard", 22.5f, 18.08f, 0, 1.1f, 0, .72f), B ("rug", 22.6f, 21.9f, 0, 1.2f), B ("sofa", 20.8f, 21.8f, 90), B ("plantA", 24.4f, 18.5f, 0, 1.3f), B ("cab6", 24.4f, 20.0f, -90, 1.1f), B ("lamp", 20.6f, 23.3f); B ("man_f", 23.6f, 22.2f, -120);
	// dehors
	for (int x = X0; x < X1; x++) if (x % 5 != 3 && (x < 27 || x > 32)) A ("bush", x + .5f, Z1 + .55f);
	for (int z = Z0; z < Z1; z += 2) A ("bush", X1 + .6f, z + .5f, 90);
	for (int i = 0; i < 9; i++) A ("tree", X1 + 2.2f, 15 + i * 3.2f), A ("tree", 14 + i * 3.4f, 16.0f), A ("tree", 18.2f, 16.5f + i * 3); A ("tree", 23, 39.8f), A ("tree", 37, 39.8f);
	A ("car", 26, 40.8f, 90), A ("car", 35, 41.25f, -90), A ("car", 43.8f, 30, 0);
	man (29.4f, 38.4f, 180), man (30.3f, 38.7f, 180), man (31.0f, 38.3f, 200), man (30.0f, 39.4f, 180), man (33.5f, 38.6f, -90), man (26.4f, 38.7f, 90), man (24.3f, 38.4f, 90), man (36.5f, 39.0f, -90);
	auto P = [&] (float x, float y, float z, uint32_t col, float s, int k = 0, float a = 1) { G.particle ({ { x, y, z }, s, a, (col & 255) << 16 | (col & 0xff00) | col >> 16, k }); };
	for (int i = 0; i < 70; i++) P (27 + cosf (i * 2.4f) * i * .02f, .5f + hashf (i, 1, 1) * 1.6f, 29 + sinf (i * 2.4f) * i * .02f, i % 3 ? 0xffd34f : 0xff7ae0, .05f, 1 + i % 2);
	G.render ((int) hostFbo, 0, {}, {});
	if (c > 7) {
		auto fb = hostFile (v[7]); if (!U.init (fb.data (), fb.size (), e)) puts (e.c_str ()); G.thumbBudget = 99;
		U.begin (W, H, 3, 1, -1, -1); float w_ = U.w, h_ = U.h; (void) h_;
		auto pill = [&] (float x, float ww, const char *ico, const char *a, const char *b, uint32_t col) { U.shadow (x, 10, ww, 46, 14, 10); U.rect (x, 10, ww, 46, 14, 0x241f4a, .94f, 0x17143a); U.icon (ico, x + 26, 33, 46); U.text (x + 52, 32, 19, a, 0xffffff, LEFT, TITLE); U.text (x + 52, 48, 11.5f, b, col); };
		pill (228, 150, "coin", "24 860", "+142 / min", 0x86f58a); pill (386, 128, "tick", "1 240", "tickets sortis", 0xc9c4f2); pill (522, 128, "face", "92 %", "contents", 0xffe066); pill (658, 150, "star", "3,5 / 5", "réputation", 0xffc62e);
		U.shadow (w_ - 268, 10, 256, 46, 14, 10), U.rect (w_ - 268, 10, 256, 46, 14, 0x241f4a, .94f, 0x17143a), U.text (w_ - 250, 40, 18, "Samedi  16:30", 0xffffff, LEFT, TITLE); const char *sp[] = { "II", "x1", "x3" }; for (int i = 0; i < 3; i++) U.rect (w_ - 116 + i * 34, 18, 30, 30, 9, i == 1 ? 0xe060ff : 0x3b3470), U.text (w_ - 101 + i * 34, 38, 13, sp[i], 0xffffff, CENTER, TITLE);
		U.text (22, 40, 33, "ARCADE", 0xffd34f, LEFT, TITLE, 1, 0x7a1fa8, 5), U.text (40, 66, 26, "TYCOON", 0x7fd4ff, LEFT, TITLE, 1, 0x7a1fa8, 5);
		struct { const char *i, *t; } S_[] = { { "cab0", "Bornes" }, { "skee", "Tickets" }, { "burger", "Snack" }, { "plantA", "Décor" }, { "worker", "Équipe" }, { "desk", "Studio" }, { "bench", "Atelier" } };
		U.shadow (12, 92, 84, 7 * 66 + 12, 16, 12), U.rect (12, 92, 84, 7 * 66 + 12, 16, 0x241f4a, .94f, 0x17143a);
		for (int i = 0; i < 7; i++) { if (i == 0) U.rect (18, 98, 72, 62, 12, 0xe060ff, .35f); U.icon (S_[i].i, 54, 122 + i * 66, 48); U.text (54, 154 + i * 66, 12, S_[i].t, 0xffffff, CENTER, BODY); }
		auto bub = [&] (float x, float y, float z, const char *ico, float fr, uint32_t col) { v2 q = G.project ({ x, y, z }); q.x /= U.s, q.y /= U.s; U.shadow (q.x - 19, q.y - 19, 38, 38, 19, 6); U.pie (q.x, q.y, 20, 1, 0xffffff); U.pie (q.x, q.y, 20, fr, col, 1, .8f); U.icon (ico, q.x, q.y, 30); };
		bub (20.6f, 1.9f, 28.9f, "wrench", .7f, C_RED), bub (35.8f, 1.5f, 21.5f, "burger", .4f, C_ORANGE), bub (28.8f, 1.7f, 21.9f, "cab3", .65f, C_BLUE), bub (22.5f, 1.8f, 19.5f, "bulb", .8f, C_PURPLE), bub (34.7f, 2.1f, 29.2f, "coin", 1, C_GREEN);
		auto pop = [&] (float x, float y, float z, const char *t, uint32_t col, float sz) { v2 q = G.project ({ x, y, z }); U.text (q.x / U.s, q.y / U.s, sz, t, col, CENTER, TITLE, 1, 0x1b1440, 4); };
		pop (27, 2.35f, 28.5f, "NOUVEAU RECORD !", 0xffd34f, 21), pop (36.9f, 2.0f, 29.4f, "+12 tickets", 0x7fd4ff, 16), pop (23.8f, 1.7f, 34.5f, "+3", 0x86f58a, 18);
		U.shadow (w_ - 330, h_ - 122, 318, 110, 18, 12), U.rect (w_ - 330, h_ - 122, 318, 110, 18, 0xffffff, 1, 0xf1ecff), U.icon ("cab3", w_ - 284, h_ - 72, 84), U.text (w_ - 236, h_ - 92, 13, "Studio : jeu en création", C_PURPLE), U.fit (w_ - 236, h_ - 68, 20, 210, "Ninja Pizza 2", C_INK, LEFT, TITLE), U.bar (w_ - 236, h_ - 56, 206, 12, .78f, 0xe060ff), U.text (w_ - 236, h_ - 24, 13, "Fun 82   Style 64   Bugs 3", C_SOFT);
		U.shadow (w_ / 2 - 200, h_ - 58, 400, 44, 22, 12), U.rect (w_ / 2 - 200, h_ - 58, 400, 44, 22, 0x241f4a, .95f, 0x17143a), U.icon ("a_dance-machine", w_ / 2 - 172, h_ - 36, 42), U.text (w_ / 2 + 14, h_ - 30, 16, "Battle de danse dans 2 min : attirez la foule !", 0xffe066, CENTER, BODY);
		U.end ((int) hostFbo);
	}
	hostShot (v[2]); printf ("%d tris %d inst\n", G.tris, G.drawn);
}
