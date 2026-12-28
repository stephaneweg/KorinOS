// panels.cpp -- Booster & Cie : le tableau de bord et les panneaux (state.h). Tout est redessiné à chaque image (ui.h).
#include "state.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>

namespace kv {

static const char *DAYS[7] = { "Lundi", "Mardi", "Mercredi", "Jeudi", "Vendredi", "Samedi", "Dimanche" };

// --- la main qui montre (l'apprentissage) -----------------------------------------------------------------------------

struct Guide { bool on = false; float x = 0, y = 0; };
static Guide g_g;
static int g_wantTab = -1, g_wantDef = -1;		// ce que la quête en cours demande dans le catalogue
static v2 g_extBtn { -1, -1 }, g_evBtn { -1, -1 };
static void point (float x, float y) { g_g = { true, x, y }; }
static bool pointAt (int i)
{
	v2 p = screenOf (W.at (A.items[(size_t) i].mid (), .8f));
	if (p.x < 60 || p.y < 100 || p.x > U.w - 90 || p.y > U.h - 80) return false;
	point (p.x, p.y);
	return true;
}
static void guide ()
{
	g_wantTab = g_wantDef = -1;
	if (P.screen != 1 || A.level > 4 || A.quests.empty () || A.quests[0].q > 7) return;
	const QRun &q = A.quests[0];
	const Goal *g = nullptr;
	bool idle = P.panel == PN_NONE && P.mode == M_SELECT;
	for (int k = 0; k < 3 && !g; k++) if (QUESTS[q.q].g[k].text && A.value (QUESTS[q.q].g[k], &q, k) < QUESTS[q.q].g[k].n) g = &QUESTS[q.q].g[k];
	if (!g) { if (idle) point (46, 112); return; }
	bool build = false;
	auto first = [&] (auto f) { if (idle) for (size_t i = 0; i < A.items.size (); i++) if (A.items[i].def >= 0 && f (A.items[i], (int) i) && pointAt ((int) i)) return; };
	switch (g->stat) {
	case ST_PLACED: g_wantTab = TB_SHOP, g_wantDef = defOf ("shelf_start"), build = true; break;
	case S_TABLES: g_wantTab = TB_PLAY, g_wantDef = defOf ("table_a"), build = true; break;
	case ST_DECOR: g_wantTab = TB_DECOR, g_wantDef = defOf ("plant_a"), build = true; break;
	case S_HAVE: { static const int T[NCAT] = { TB_SHOP, TB_PLAY, TB_SNACK, TB_PRESS, TB_STUDIO, TB_DECOR }; g_wantDef = defOf (g->what), g_wantTab = T[DEFS[g_wantDef].cat], build = true; break; }
	case S_ROOM: g_wantTab = TB_ROOM, build = A.money >= A.roomCost (g->what[0] - '0'); break;
	case ST_COLLECT: first ([] (const Item &i, int) { return i.boxN > 3; }); break;
	case ST_REFILL: first ([] (const Item &i, int) { return i.shelf () && A.canRefill (i); }); break;
	case ST_REPAIR: first ([] (const Item &i, int) { return i.state == 1; }); break;
	case ST_PRINTED: first ([] (const Item &i, int k) { return i.mach () && i.out > 0 && needs (k); }); break;
	case ST_EXTS: if (A.proj.phase == PH_READY) first ([] (const Item &i, int) { return !strcmp (i.D ().id, "desk_c"); }); else if (A.proj.phase == PH_NONE && A.jobs.empty () && idle && g_extBtn.x > 0) point (g_extBtn.x, g_extBtn.y); break;
	case ST_EVENTS: if (idle && g_evBtn.x > 0 && A.canLaunch (EV_TOURNEY)) point (g_evBtn.x, g_evBtn.y); break;
	default: break;
	}
	if (build && idle) point (U.w - 54, U.h - 54);
}
static void guideHand ()
{
	if (!g_g.on || P.flies.size () > 12) return;
	float b = fabsf (sinf ((float) P.t * 3.4f)) * 12;
	U.pie (g_g.x, g_g.y, 26 + b, 1, C_GOLD, 0.55f * (1 - b / 14), 22 + b);
	U.icon ("i_hand", std::min (g_g.x + 24 + b * .6f, U.w - 22), std::min (g_g.y + 28 + b, U.h - 20 + b * .5f), 56);
}

// --- morceaux ---------------------------------------------------------------------------------------------------------

void personPic (const char *model, int variant, float x, float y, float size) { U.icon (G.model (model), x, y, size, variant, 1, false, .35f, 1); }

static void pill (int k, const char *ic, float x, float y, float w, const std::string &t, float frac, uint32_t col, const std::string &help)
{
	float pz = clampf (1 - (float) (P.t - P.hudPop[k]) / 0.25f, 0, 1);
	U.rect (x, y, w, 34, 17, C_NIGHT, 0.80f);
	if (frac >= 0) { float q = std::max (28.0f, (w - 6) * clampf (frac, 0, 1)); U.rect (x + 3, y + 3, q, 28, 14, col, 0.85f), U.rect (x + 12, y + 6, std::max (0.0f, q - 18), 7, 3.5f, 0xffffff, 0.22f); }
	U.icon (ic, x + 13, y + 17, 42 + pz * 12);
	U.fit (x + 34 + (w - 44) / 2, y + 23, 17, w - 44, t, 0xffffff, CENTER, TITLE, 1, C_NIGHT, 1.6f);
	P.hudPos[k] = { x + 13, y + 17 };
	if (U.hot (x, y, w, 34)) U.tip = help;
}
static void cost (float x, float y, const char *ico, int64_t n, bool ok, float size = 15)
{
	U.icon (ico, x + size * 0.7f, y - size * 0.35f, size * 1.7f);
	U.text (x + size * 1.65f, y, size, num (n), ok ? C_INK : C_RED, LEFT, TITLE);
}
static float costW (int64_t n, float size = 15) { return size * 2.1f + U.width (num (n), size, TITLE); }

static float g_x, g_y;
static bool frame (const std::string &title, const char *ico, float w, float h, uint32_t col = C_BLUE, bool closable = true)	// faux quand on le ferme
{
	float k = U.pop ((float) (P.t - P.panelT));
	U.rect (0, 0, U.w, U.h, 0, 0x0b1530, 0.50f * std::min (1.0f, (float) (P.t - P.panelT) * 6));
	w = std::min (w, U.w - 30), h = std::min (h, U.h - 60);
	g_x = (U.w - w) / 2, g_y = (U.h - h) / 2 + 14 + (1 - k) * 60;
	U.panel (g_x, g_y, w, h);
	float tw = std::max (220.0f, U.width (title, 25, TITLE) + 110), tx = U.w / 2 - tw / 2;
	U.shadow (tx, g_y - 24, tw, 46, 16, 8, 0.3f);
	U.rect (tx, g_y - 21, tw, 46, 16, (col >> 1) & 0x7f7f7f);
	U.rect (tx, g_y - 24, tw, 46, 16, col), U.rect (tx + 8, g_y - 21, tw - 16, 14, 7, 0xffffff, 0.20f);
	if (ico) U.icon (ico, tx + 30, g_y - 2, 52);
	U.text (U.w / 2 + (ico ? 16 : 0), g_y + 7, 25, title, 0xffffff, CENTER, TITLE, 1, (col >> 1) & 0x7f7f7f, 2);
	if (closable) {
		float cx = g_x + w - 8, cy = g_y + 4;
		bool o = U.hot (cx - 20, cy - 20, 40, 40);
		U.pie (cx, cy + 2, 19, 1, 0x9c2d31), U.pie (cx, cy, 19, 1, 0xffffff), U.pie (cx, cy, 16.5f, 1, o ? 0xff6a6e : C_RED);
		U.line (cx - 5.5f, cy - 5.5f, cx + 5.5f, cy + 5.5f, 4, 0xffffff), U.line (cx + 5.5f, cy - 5.5f, cx - 5.5f, cy + 5.5f, 4, 0xffffff);
		if (U.area (cx - 20, cy - 20, 40, 40)) { P.close (); return false; }
	}
	return true;
}
static void stat (float x, float y, float w, const char *ico, const std::string &a, const std::string &b, uint32_t c = C_INK)
{
	U.icon (ico, x + 12, y - 5, 26);
	U.fit (x + 30, y, 14, w - 40 - U.width (b, 14.5f, TITLE), a, C_SOFT);
	U.text (x + w, y, 14.5f, b, c, RIGHT, TITLE);
}
static void stars (float x, float y, float s, int n, int of) { for (int i = 0; i < of; i++) U.icon ("i_star", x + (float) i * s * .92f, y, s, 0, i < n ? 1 : .5f, i >= n); }
static void notch (float x, float y, int &v, const char *help)	// un prix à trois crans
{
	static const char *N[3] = { "Doux", "Normal", "Élevé" }; static const uint32_t K[3] = { C_GREEN, C_BLUE, C_ORANGE };
	for (int i = 0; i < 3; i++) if (U.button (x + (float) i * 88, y, 84, 30, tr (N[i]), v == i ? K[i] : C_GREY, true, nullptr, 14)) v = i;
	if (U.hot (x, y, 260, 30)) U.tip = tr (help);
}
static std::string dec (float v, int n) { std::string s = fmt (n == 1 ? "%.1f" : "%.2f", v); size_t p = s.find ('.'); if (p != s.npos) s[p] = tr ("virgule")[0]; return s; }
static std::string note (int s) { return dec ((float) s / 10, 1); }
static std::string signedNum (int64_t n) { return n < 0 ? "-" + num (-n) : "+" + num (n); }

static void para_ (float x, float y, float w, float h, float size, const std::string &t, uint32_t c = C_SOFT, Align al = LEFT)	// réduit pour tenir en hauteur
{
	while (size > 11 && U.para (x, y, w, size, t, c, al, false) > h) size -= .5f;
	U.para (x, y, w, size, t, c, al);
}
static uint32_t mix (uint32_t a, uint32_t b, float k) { uint32_t r = 0; for (int s = 0; s < 24; s += 8) { float p = (float) (a >> s & 255), q = (float) (b >> s & 255); r |= (uint32_t) (p + (q - p) * k) << s; } return r; }
static const uint32_t STATEC[NCARDSTATES] = { 0x3fb54a, 0x2f86f0, 0xd9503a, 0xd9a514, 0x8a93a8, 0x8a93a8, 0x9c2d31, 0xd98a00, 0xe0489a };

// Une carte : le cadre du thème, la créature dans son paysage, le nom. fame allume le bord ; new_ : jamais montrée encore.
static void cardPic (float x, float y, float w, int theme, const Card &c, bool gold = false, float a = 1, bool state = false)
{
	const ThemeDef &T = THEMES[theme]; float h = w * 1.40f, m = w * .06f;
	bool star = gold || c.state == C_LEGEND || c.state == C_CULT, odd = c.state == C_MISPRINT;
	U.shadow (x, y, w, h, w * .09f, w * .05f, .30f * a, w * .02f);
	U.rect (x, y, w, h, w * .09f, star ? 0xffe08a : 0xfffdf6, a, star ? 0xe0a21c : 0xe6e0d2);
	U.rect (x + m, y + m, w - 2 * m, h - 2 * m, w * .055f, odd ? 0xff9cd0 : T.col, a, odd ? 0xc0508c : T.col2);
	float ax = x + 1.7f * m, ay = y + 3.4f * m, aw = w - 3.4f * m, ah = h * .50f;
	U.rect (ax, ay, aw, ah, w * .04f, mix (T.col, 0xffffff, .72f), a, mix (T.col2, 0xffffff, .30f));
	U.pie (x + w / 2, ay + ah * .56f, ah * .44f, 1, 0xffffff, .28f * a);
	float ph = odd ? PI : 0; (void) ph;
	U.icon (("c" + std::to_string (theme) + std::to_string (c.noun)).c_str (), x + w / 2, ay + ah * .50f, ah * 1.22f, 0, a);
	U.fit (x + w / 2, y + m * 2.75f, w * .066f, w * .7f, tr (T.name), 0xffffff, CENTER, TITLE, .85f * a);
	U.rect (x + 1.7f * m, ay + ah + m * .7f, aw, h - (ay - y) - ah - 2.6f * m, w * .04f, 0xfffaf0, .95f * a);
	float s = w * .092f; std::string n = c.name, n2;	// le nom, sur deux lignes s'il est long
	if (U.width (n, s, TITLE) > aw - 6) { size_t mid = n.size () / 2, best = std::string::npos; for (size_t i = 1; i + 1 < n.size (); i++) if (n[i] == ' ' && (best == std::string::npos || (i > mid ? i - mid : mid - i) < (best > mid ? best - mid : mid - best))) best = i; if (best != std::string::npos) n2 = n.substr (best + 1), n = n.substr (0, best); }
	float ny = ay + ah + m * .7f + s * 1.15f;
	U.fit (x + w / 2, ny, s, aw - 6, n, C_INK, CENTER, TITLE, a); if (!n2.empty ()) U.fit (x + w / 2, ny + s * 1.05f, s, aw - 6, n2, C_INK, CENTER, TITLE, a);
	float by = y + h - m * 3.1f;
	if (state) { U.rect (x + 2.4f * m, by - w * .055f, w - 4.8f * m, w * .115f, w * .057f, STATEC[c.state], a), U.fit (x + w / 2, by + w * .032f, w * .078f, w * .66f, tr (CARDSTATES[c.state]), 0xffffff, CENTER, TITLE, a); }
	else for (int i = 0; i < 5; i++) U.pie (x + w / 2 + ((float) i - 2) * w * .115f, by, w * .036f, 1, (float) i < 1 + c.str * 4.6f ? T.col : 0xd8d0c0, a);
}
static void packPic (float cx, float cy, float s, int theme, float a = 1, bool grey = false)	// un sachet : bords dentelés, reflet, la créature du thème
{
	const ThemeDef &T = THEMES[theme]; float h = s * .94f, w = h * .64f, x = cx - w / 2, y = cy - h / 2, e = h * .075f; uint32_t c = grey ? 0xb4bac8 : T.col, d = grey ? 0x8a92a4 : T.col2, foil = mix (c, 0xffffff, .42f);
	if (s > 60) U.shadow (x, y + e, w, h - e, w * .05f, w * .06f, .32f * a, w * .03f);
	int n = s > 90 ? 13 : 7; float t = w / (float) n;
	for (int k = 0; k < n; k++) for (int b = 0; b < 2; b++) U.pie (x + ((float) k + .5f) * t, b ? y + h - t * .45f : y + t * .45f, t * .56f, 1, foil, a);
	U.rect (x, y + t * .4f, w, h - t * .8f, w * .02f, foil, a);
	if (s > 90) for (int k = 0; k < 3; k++) for (int b = 0; b < 2; b++) { float yy = (b ? y + h - e : y + t * .45f) + (float) k * e * .24f; U.rect (x, yy, w, std::max (1.0f, e * .08f), 0, mix (c, 0, .15f), .45f * a); }
	U.rect (x, y + e, w, h - 2 * e, w * .03f, c, a, d);
	U.pie (cx, cy + h * .02f, w * .40f, 1, 0xffffff, .20f * a), U.pie (cx, cy + h * .02f, w * .33f, 1, 0xffffff, .22f * a);
	U.icon (THEMES[theme].icon, cx, cy + h * .02f, w * .98f, 0, a, grey);
	if (s > 90) U.fit (cx, y + e + h * .085f, h * .066f, w * .86f, "BOOSTER & CIE", 0xfff3c0, CENTER, TITLE, a, mix (d, 0, .35f), h * .010f), U.rect (cx - w * .30f, y + h - e - h * .115f, w * .60f, h * .066f, h * .033f, 0xffffff, .92f * a), U.fit (cx, y + h - e - h * .066f, h * .042f, w * .54f, tr ("10 cartes"), mix (d, 0, .2f), CENTER, TITLE, a);
	else U.rect (x + w * .14f, y + e + h * .05f, w * .72f, h * .055f, h * .02f, 0xfff3c0, .9f * a);
	U.rect (x + w * .07f, y + e, w * .09f, h - 2 * e, 0, 0xffffff, .20f * a), U.rect (x + w * .19f, y + e, w * .03f, h - 2 * e, 0, 0xffffff, .16f * a), U.rect (x + w * .93f, y + e, w * .07f, h - 2 * e, 0, 0x000000, .10f * a);
}
static uint32_t scoreCol (int s) { return s >= 78 ? 0x2b9a3a : s >= 55 ? C_ORANGE : C_RED; }
static std::string dirText (const Ext &e) { return fmt ("%s · %s · %s", tr (THEMES[e.theme].name), tr (INTENTS[e.intent].name), tr (TOUCHES[e.touch].name)); }

// --- les fiches -------------------------------------------------------------------------------------------------------

static void close_ (float x, float y) { if (U.round (x, y, 14, "i_crossw", C_RED, "")) P.sel = P.selG = -1; }

static void itemCard ()
{
	if ((size_t) P.sel >= A.items.size () || A.items[(size_t) P.sel].def < 0) { P.sel = -1; return; }
	Item &q = A.items[(size_t) P.sel];
	const Def &d = q.D ();
	bool mach = q.mach (), shelf = q.shelf (), table = q.table (), snack = q.snack (), up = mach || shelf || table || snack;
	struct Up { int s; const char *n, *t; };
	static const Up UM[3] = { { 0, "Cadence", "Elle tourne 22 % plus vite" }, { 1, "Graissage", "Deux fois moins de pannes" }, { 2, "Tapis roulant", "Sa pile avance toute seule jusqu'à la machine suivante, ou jusqu'aux palettes" } },
		US[2] = { { 0, "Éclairage", "On la voit de la porte : +14 % d'attrait" }, { 1, "Tablettes", "Elle contient moitié plus" } }, UT[3] = { { 0, "Tapis neuf", "+14 % d'attrait" }, { 1, "Chaises", "On y est mieux : +8 % d'attrait" }, { 2, "Chronomètre", "Une vraie partie : +25 % par joueur" } }, UF[1] = { { 2, "Belle carte", "+18 % par vente" } };
	const Up *ups = mach ? UM : shelf ? US : table ? UT : UF; int nu = !up ? 0 : mach || table ? 3 : shelf ? 2 : 1;
	bool stock = d.cat == K_PRESS && d.fam == F_NONE && d.cap;
	const char *txt = d.text;
	float dh = *txt ? U.para (0, 0, 300, 13.5f, tr (txt), 0, LEFT, false) : 0;
	int lines = shelf ? 4 : mach ? 4 : table ? 4 + A.shopTable (q) : snack ? 3 : stock ? 3 : q.till () ? 2 : 1;
	if (shelf && d.fam == P_BOOST) lines += 2;
	float H_ = 126 + dh + (float) lines * 24 + (nu ? 92 : 0) + 58, w = 336, x = U.w - w - 86, y = std::max (96.0f, std::min (112.0f, U.h - H_ - 80));
	U.panel (x, y, w, H_);
	uint32_t col = d.fam ? FAMS[d.fam].col : d.cat == K_SNACK ? C_ORANGE : d.cat == K_DECOR ? C_TEAL : d.cat == K_PRESS ? C_SLATE : C_PURPLE;
	col = mix (col, 0, .25f);
	U.rect (x, y, w, 100, 20, col), U.rect (x, y + 60, w, 40, 0, col);
	U.pie (x + 56, y + 50, 44, 1, 0xffffff, .28f);
	U.icon (W.modelOf (q.def), x + 56, y + 48, 100, W.variantOf (A, q));
	U.fit (x + 108, y + 42, 21, w - 146, A.itemName (q), 0xffffff, LEFT, TITLE, 1, C_NIGHT, 1.4f);
	U.fit (x + 108, y + 70, 14, w - 130, d.fam ? tr (FAMS[d.fam].name) : d.cat == K_DECOR ? tr ("Décor") : "", 0xffffff, LEFT, BODY, .9f);
	close_ (x + w - 22, y + 22);
	if (P.sel < 0) return;
	float X = x + 18, Y = y + 112;
	if (dh > 0) Y += U.para (X, Y, 300, 13.5f, tr (txt)) + 20; else Y += 8;
	auto row = [&] (const char *ic, const char *n, const std::string &v, uint32_t c = C_INK) { stat (X, Y, 300, ic, tr (n), v, c), Y += 24; };
	if (shelf) {
		if (d.fam == P_BOOST) {	// ce qu'il montre : on touche pour choisir
			bool o = U.hot (X, Y - 14, 300, 42), gone = q.pin >= 0 && q.ext != q.pin;
			U.rect (X, Y - 14, 300, 42, 13, o ? 0xfff3cf : 0xffffff);
			if (q.ext >= 0) { const Ext &e = A.exts[(size_t) q.ext]; packPic (X + 20, Y + 7, 36, e.theme), U.fit (X + 42, Y + 3, 15, 190, e.name, C_INK, LEFT, TITLE), U.text (X + 266, Y + 13, 17, note (e.score), scoreCol (e.score), RIGHT, TITLE); } else U.text (X + 42, Y + 3, 15, tr ("Vide"), C_RED);
			U.fit (X + 42, Y + 20, 12.5f, 190, tr (gone ? "Votre choix est épuisé : en attendant" : q.pin >= 0 ? "Votre choix" : "Choisie par l'équipe"), gone ? C_ORANGE : q.pin >= 0 ? C_PURPLE : C_SOFT);
			U.line (X + 281, Y + 1, X + 287, Y + 7, 3, C_PURPLE), U.line (X + 287, Y + 7, X + 281, Y + 13, 3, C_PURPLE);
			if (o) U.tip = tr ("Choisir l'extension présentée");
			if (U.area (X, Y - 14, 300, 42)) { int s = P.sel; P.open (PN_SHELF), P.arg = s, sfx ("open"); return; }
			Y += 48;
		}
		row ("i_fun", "Attrait", fmt ("%d", (int) A.fun (q)), A.fun (q) > 80 ? 0x2b9a3a : C_INK), row ("i_coin", "Prix", num (A.priceOf (q))), row ("i_box", "Contenu", fmt ("%d / %d", q.n, q.cap ()), q.n ? C_INK : C_RED), row ("i_clock", "Visites aujourd'hui", num (q.usesToday));
	} else if (mach) {
		row ("i_print", "En une fois", fmt (tr ("%d en %s s"), d.cap, dec (d.dur / (q.up & 1 ? 1.22f : 1), 1).c_str ())), row ("i_box", "Attend devant", d.fam == M_PRESS ? fmt (tr ("%d à imprimer"), [] { int n = 0; for (auto &j : A.jobs) n += j.qty - j.begun; return n; } ()) : num (q.in)), row ("i_check", "Prêt à avancer", num (q.out)), row ("i_wrench", "Usure", fmt ("%d %%", (int) (q.wear * 100)), q.wear > .5f ? C_RED : C_INK);
	} else if (table) row ("i_fun", "Attrait", fmt ("%d", (int) A.fun (q)), A.fun (q) > 80 ? 0x2b9a3a : C_INK), row ("i_coin", "Prix par joueur", num (A.priceOf (q))), row ("i_clock", "Aujourd'hui", fmt (tr ("%d parties, %s"), q.usesToday, num (q.today).c_str ())), row ("i_box", "À ramasser", fmt ("%s (%d/%d)", num (q.box).c_str (), q.boxN, A.boxCap ())), A.shopTable (q) ? row ("i_heart", "Au magasin", tr ("donne envie d'acheter"), 0x2b9a3a) : void ();
	else if (snack) row ("i_coin", "Prix", num (A.priceOf (q))), row ("i_clock", "Aujourd'hui", fmt (tr ("%d ventes, %s"), q.usesToday, num (q.today).c_str ())), row ("i_box", "À ramasser", fmt ("%s (%d/%d)", num (q.box).c_str (), q.boxN, A.boxCap ()));
	else if (q.till ()) row ("i_clock", "Aujourd'hui", fmt (tr ("%d clients, %s"), q.usesToday, num (q.today).c_str ())), row ("i_box", "Dans la caisse", fmt ("%s (%d/%d)", num (q.box).c_str (), q.boxN, A.boxCap ()));
	else if (stock) {
		int need = 0, ord = 0; for (auto &o : A.items) if (o.shelf () && o.D ().fam == P_BOOST) need += o.cap () - o.n;
		for (auto &o : A.orders) if (o.state == 1 && !o.kind) ord += o.n;
		int sn = A.palletN (), sm = A.palletMax ();
		row ("i_box", "Sur les palettes, en tout", fmt ("%s / %s", num (sn).c_str (), num (sm).c_str ()), sn >= sm ? C_RED : C_INK), row ("rack_a", "Place dans les présentoirs", num (need));
		row ("i_van", "Commandes à livrer", A.level < 4 ? fmt (tr ("Niveau %d"), 4) : num (ord));
	}
	else { if (d.beauty) stat (X, Y, 300, "i_heart", tr ("Charme"), fmt ("+%d", d.beauty)); Y += 24; }
	if (nu) {
		U.text (X, Y + 2, 14, tr ("Améliorer"), C_INK, LEFT, TITLE);
		for (int k = 0; k < nu; k++) {
			int s = ups[k].s; int64_t c; int pc = A.upCost (q, s, c); float bx = X + (float) k * 102;
			bool has = q.up >> s & 1, o = U.hot (bx, Y + 10, 96, 68);
			U.rect (bx, Y + 10, 96, 68, 13, has ? 0xdff5e1 : o ? 0xfff3cf : 0xffffff);
			U.fit (bx + 48, Y + 28, 13.5f, 88, tr (ups[k].n), has ? 0x2b8a36 : C_INK, CENTER, TITLE);
			if (has) U.icon ("i_check", bx + 48, Y + 54, 34);
			else {
				cost (bx + 8, Y + 48, "i_ideas", pc, A.ideas >= pc, 12.5f), cost (bx + 8, Y + 68, "i_coin", c, A.money >= c, 12.5f);
				if (U.area (bx, Y + 10, 96, 68) && !A.upgrade (P.sel, s)) fail ();
			}
			if (o) U.tip = tr (ups[k].t);
		}
		Y += 92;
	}
	float by = y + H_ - 46;
	if (U.button (X, by, 70, 32, tr ("Bouger"), C_BLUE, true, nullptr, 13.5f)) { int s = P.sel; setMode (M_MOVE), P.held = s, W.hidden = s, P.rot = A.items[(size_t) s].r, P.rotLock = false, P.moveOnce = true; return; }
	if (U.button (X + 76, by, 70, 32, tr ("Ranger"), C_PURPLE, true, nullptr, 13.5f)) { A.store (P.sel), P.sel = -1; return; }
	if (U.hot (X + 76, by, 70, 32)) U.tip = tr ("Dans la réserve, à reposer quand vous voulez");
	if (U.button (X + 152, by, 70, 32, tr ("Vendre"), C_RED, true, nullptr, 13.5f)) { A.sell (P.sel), P.sel = -1; return; }
	if (U.hot (X + 152, by, 70, 32)) U.tip = fmt (tr ("Vous récupérez %s"), num (A.resale (q)).c_str ());
	if (shelf) { if (U.button (X + 228, by, 72, 32, tr ("Garnir"), C_GREEN, q.n < q.cap (), nullptr, 13.5f)) { if (!A.refill (P.sel, false)) toast (tr ("Rien sur les palettes : lancez un tirage"), "i_boxno"), sfx ("no"); else sfx ("pop"); } }
	else if (mach || stock) { if (U.button (X + 228, by, 72, 32, tr ("Tirages"), C_SLATE, true, nullptr, 13.5f)) P.open (PN_PRESS); if (stock && U.hot (X + 228, by, 72, 32)) U.tip = tr ("Retirer une extension, livrer une commande"); }
	else if (d.cat == K_STUDIO) { if (U.button (X + 228, by, 72, 32, tr ("Atelier"), C_PURPLE, true, nullptr, 13.5f)) P.open (A.proj.phase == PH_READY ? PN_MOCK : PN_EXT); }
	else if (table && !A.shopTable (q)) { if (U.button (X + 228, by, 72, 32, tr ("Tournoi"), C_PINK, A.level >= 4, nullptr, 13.5f)) P.open (PN_EVENTS); }
	else if (q.till ()) { if (U.button (X + 228, by, 72, 32, tr ("Prix"), C_ORANGE, true, nullptr, 13.5f)) P.open (PN_STATS); }
}

static void guestCard ()
{
	const Guest *g = A.guest (P.selG);
	if (!g || !g->inside) { P.selG = -1; return; }
	const TypeDef &T = TYPES[g->type];
	float w = 310, h = 230, x = U.w - w - 86, y = 112;
	U.panel (x, y, w, h);
	personPic (g->model, g->variant, x + 54, y + 58, 100);
	U.fit (x + 106, y + 38, 20, w - 150, tr (g->person >= 0 ? PEOPLE[g->person].name : g->reg >= 0 ? REGS[g->reg].name : FIRST[g->first]), C_INK, LEFT, TITLE);
	U.text (x + 106, y + 58, 14, g->reg >= 0 ? fmt (tr ("Un habitué, %d visites"), A.regs[g->reg].visits) : std::string (tr (T.name)), C_SOFT);
	U.icon (g->mood > 72 ? "i_happy" : g->mood > 42 ? "i_soso" : "i_sad", x + 118, y + 80, 28), U.bar (x + 138, y + 73, 150, 13, g->mood / 100, g->mood > 72 ? C_GREEN : g->mood > 42 ? C_GOLD : C_RED);
	const char *s = g->final ? "« Ne me parlez pas. C'est la finale. »" : g->st == GS_PLAY ? "« Attends. J'ai une carte pour ça. »" : g->st == GS_PAY || g->st == GS_WAIT ? "« Je n'en prends qu'un. Bon, trois. »" : g->st == GS_BROWSE ? "« Celui-là, je le sens bien. »" : g->st == GS_WATCH ? "« Chut. Il va piocher. »" : g->st == GS_EAT ? "« Surtout pas sur les cartes. »" : g->pose == PO_CHEER ? "« UNE DORÉE ! »" : g->hunger > .7f ? "« J'ai un creux. »" : g->basketN ? "« On les ouvre maintenant ? »" : g->mood < 42 ? "« Bof… »" : g->money < 4 ? "« Il me manque un jeton. Un seul. »" : "« On fait une partie ? »";
	U.fit (x + 18, y + 118, 14.5f, w - 34, tr (s), C_INK);
	stat (x + 16, y + 142, w - 32, "i_coin", tr ("Dans sa poche"), num ((int64_t) g->money)), stat (x + 16, y + 164, w - 32, "table_a", tr ("Parties jouées"), num (g->plays));
	U.fit (x + 18, y + 190, 13, w - 36, std::string (tr ("Aime : ")) + tr (T.likes), C_SOFT), U.fit (x + 18, y + 211, 13, w - 36, std::string (tr ("Déteste : ")) + tr (T.hates), C_SOFT);
	close_ (x + w - 20, y + 20);
	U.pie (screenOf (W.at (g->p, .02f)).x, screenOf (W.at (g->p, .02f)).y, 20 * 7 / P.half, 1, C_GOLD, .9f, 17 * 7 / P.half);
}

// --- le tableau de bord -----------------------------------------------------------------------------------------------

static void questTip (const QRun &q)
{
	const QuestDef &k = QUESTS[q.q];
	std::string s = tr (k.title);
	for (int t = 0; t < 3; t++) if (k.g[t].text) s += fmt ("\n%s  %s/%s", tr (k.g[t].text), num (std::min (A.value (k.g[t], &q, t), k.g[t].n)).c_str (), num (k.g[t].n).c_str ());
	U.tip = s;
}
static std::string clockText () { float h = A.night ? 22 : A.hour (); int m = (int) (h * 6) * 10; return fmt ("%02d:%02d", m / 60, m % 60); }

void hud ()
{
	if (!P.shownInit) P.shown = (float) A.money, P.shownInit = true;
	float dc = (float) A.money - P.shown;
	P.shown = fabsf (dc) < 1 ? (float) A.money : P.shown + dc * std::min (1.0f, P.dt * 7);
	g_g.on = false;
	if (P.photo) { U.text (U.w / 2, U.h - 18, 13, tr ("Mode photo — P pour revenir"), 0xffffff, CENTER, BODY, 0.75f, C_NIGHT, 1.5f); return; }
	U.blocked = P.modal ();
	// l'enseigne : le niveau, les étoiles
	float px = clampf (1 - (float) (P.t - P.hudPop[2]) / 0.25f, 0, 1);
	U.rect (44, 12, 206, 50, 24, C_NIGHT, 0.80f);
	U.fit (94, 30, 15, 146, A.name, 0xffffff, LEFT, TITLE);
	U.bar (94, 36, 74, 12, A.level >= A.cap () ? 1 : (float) A.xp / (float) A.need (A.level), 0xff62c0, 0x0f1a33);
	stars (182, 42, 15, A.star, 5);
	U.icon ("i_star", 48, 38, 80 + px * 14);
	U.text (48, 47, 24, fmt ("%d", A.level), 0xffffff, CENTER, TITLE, 1, 0x9a5a00, 3);
	P.hudPos[2] = { 48, 38 };
	if (U.hot (10, 10, 240, 54)) U.tip = fmt ("%s — %s\n", A.name.c_str (), tr (STARS[A.star - 1].name)) + (A.level >= 30 ? std::string (tr ("Niveau maximal")) : A.level >= A.cap () ? std::string (tr ("Une étoile de plus débloque les niveaux suivants")) : fmt (tr ("%s / %s d'expérience"), num (A.xp).c_str (), num (A.need (A.level)).c_str ()));
	if (U.area (10, 10, 240, 54)) P.open (PN_STAR), sfx ("open");
	int in = 0; for (const Guest &g : A.guests) in += g.inside;
	int cp = A.capacity ();
	float x = 266, cap = P.caps / U.s, right = U.w - cap - 66 - 252, k = clampf ((right - x) / 668, .60f, 1);
	pill (0, "i_coin", x, 14, 136 * k, num ((int64_t) floorf (P.shown + .5f)), -1, 0, fmt (tr ("Votre argent\nRecette du jour : %s"), num (A.d.in ()).c_str ()) + (A.loan > 0 ? "\n" + fmt (tr ("À rendre à Marcel : %s"), num (A.loan).c_str ()) : "")), x += 148 * k;
	pill (1, "i_ideas", x, 14, 88 * k, num (A.ideas), -1, 0, tr ("Des idées : elles améliorent les meubles et donnent un coup de génie à l'atelier\nQuêtes, concours, habitués et projets oubliés en donnent")), x += 100 * k;
	pill (3, "i_heart", x, 14, 112 * k, dec (A.rep, 1) + " / 5", A.rep / 5, 0xd9487e, tr ("Confiance : des clients contents en parlent autour d'eux\nElle fait venir plus de monde")), x += 124 * k;
	pill (5, "i_people", x, 14, 134 * k, fmt ("%d / %d", in, cp), (float) in / (float) std::max (1, cp), in >= cp ? C_RED : 0x3a8fd8, fmt (tr ("Clients chez vous / places\nAujourd'hui : %d entrés, %d ravis"), A.d.guests, A.d.happy) + (A.d.away ? "\n" + fmt (tr ("%d sont repartis : c'était plein"), A.d.away) : ""));
	x += 146 * k;
	int sn = A.palletN (), sm = A.palletMax (); if (right - x > 90) pill (6, "i_box", x, 14, 150 * k, fmt ("%s / %s", num (sn).c_str (), num (sm).c_str ()), (float) sn / (float) std::max (1, sm), sn >= sm ? C_RED : sn < 25 ? C_ORANGE : C_TEAL, tr ("Boosters prêts à vendre, sur les palettes : les présentoirs s'y servent\nVides : retirez une extension. Pleines : garnissez, livrez, ou ajoutez une palette"));
	// l'heure
	float cx = U.w - cap - 62 - 246;
	U.rect (cx, 12, 238, 50, 24, C_NIGHT, .80f);
	U.pie (cx + 27, 37, 18, 1, 0x0f1a33), U.pie (cx + 27, 37, 18, clampf (A.t / DAYLEN, 0, 1), A.weekday () > 4 ? 0xffc62e : 0x55b8ff), U.pie (cx + 27, 37, 12, 1, C_NIGHT);
	U.text (cx + 54, 34, 18, clockText (), 0xffffff, LEFT, TITLE), U.fit (cx + 54, 53, 12.5f, 78, fmt (tr ("Jour %d"), A.day), 0xb8c6e4);
	if (U.hot (cx, 12, 130, 50)) U.tip = fmt (tr ("%s, jour %d"), tr (DAYS[A.weekday ()]), A.day);
	static const int SP[3] = { 0, 1, 3 };
	for (int i = 0; i < 3; i++) {
		float bx = cx + 150 + (float) i * 31; bool on = P.speed == SP[i], o = U.hot (bx - 14, 22, 28, 30);
		U.pie (bx, 37, 13.5f, 1, on ? C_GREEN : o ? 0x4a5f8c : 0x33456e);
		if (i == 0) U.line (bx - 3.5f, 32, bx - 3.5f, 42, 3.2f, 0xffffff), U.line (bx + 3.5f, 32, bx + 3.5f, 42, 3.2f, 0xffffff);
		else for (int j = 0; j < i; j++) { float a = bx - (i == 2 ? 4.5f : 2) + (float) j * 6; U.line (a, 32, a + 5, 37, 3, 0xffffff), U.line (a + 5, 37, a, 42, 3, 0xffffff); }
		if (o) U.tip = tr (i == 0 ? "Pause (Espace)" : i == 1 ? "Vitesse normale (1)" : "Trois fois plus vite (3)");
		if (U.area (bx - 14, 22, 28, 30)) P.speed = SP[i], sfx ("click");
	}
	if (U.round (U.w - 34 - cap, 36, 21, "i_menu", C_SLATE, tr ("Menu (Échap)"))) P.open (PN_MENU);

	// les quêtes, puis l'étoile
	float y = 82;
	for (size_t i = 0; i < A.quests.size (); i++, y += 72) {
		const QRun &q = A.quests[i]; const QuestDef &Q = QUESTS[q.q];
		bool rd = A.questReady (q);
		float tot = 0, n = 0, bob = rd ? fabsf (sinf ((float) P.t * 4)) * 5 : 0;
		for (int t = 0; t < 3; t++) if (Q.g[t].text) n += 1, tot += clampf ((float) A.value (Q.g[t], &q, t) / (float) std::max<int64_t> (1, Q.g[t].n), 0, 1);
		static const uint32_t K[NPEOPLE] = { 0xb79cff, 0xffc4de, 0x9aa6bd, 0xff9ad0, 0x8fdc9a, 0xffc07a, 0xffa8a0, 0xd9c08c, 0xffe08a };
		U.shadow (16, y, 60, 60, 30, 7, .3f);
		U.pie (46, y + 30 - bob, 31, 1, 0xffffff), U.pie (46, y + 30 - bob, 28, 1, K[Q.who]);
		personPic (PEOPLE[Q.who].model, PEOPLE[Q.who].variant, 46, y + 28 - bob, 58);
		U.pie (46, y + 30 - bob, 31, tot / std::max (1.0f, n), C_GREEN, 1, 27);
		if (rd) U.pie (68, y + 10 - bob, 12, 1, 0xffffff), U.icon ("i_check", 68, y + 10 - bob, 26);
		if (U.hot (14, y, 64, 64)) questTip (q);
		if (U.area (14, y, 64, 64)) P.arg = (int) i, P.open (PN_QUEST), P.arg = (int) i, sfx ("open");
	}
	if (A.star < 5) {
		bool rd = A.starReady (); int n = A.goalsDone ();
		float b = rd ? fabsf (sinf ((float) P.t * 4)) * 5 : 0;
		U.shadow (16, y, 60, 60, 30, 7, .3f), U.pie (46, y + 30 - b, 31, 1, 0xffffff), U.pie (46, y + 30 - b, 28, 1, 0x3a3f7a), U.icon ("i_star", 46, y + 28 - b, 50);
		U.pie (46, y + 30 - b, 31, (float) std::min (n, 3) / 3, C_GOLD, 1, 27);
		U.text (46, y + 59 - b, 14, fmt ("%d/3", std::min (n, 3)), 0xffffff, CENTER, TITLE, 1, C_NIGHT, 2.4f);
		if (U.hot (14, y, 64, 64)) U.tip = fmt (tr ("Étoile suivante : %s\n%d objectifs sur 3"), tr (STARS[A.star].name), std::min (n, 3));
		if (U.area (14, y, 64, 64)) P.open (PN_STAR), sfx ("open");
	}

	auto face = [&] (const char *m, int var, uint32_t col, const char *badge, const std::string &tip) {	// quelqu'un attend votre avis
		float b = fabsf (sinf ((float) P.t * 3.4f)) * 5; bool hit = false;
		U.shadow (16, y, 60, 60, 30, 7, .3f), U.pie (46, y + 30 - b, 31, 1, 0xffffff), U.pie (46, y + 30 - b, 28, 1, col), personPic (m, var, 46, y + 28 - b, 58), U.pie (68, y + 10 - b, 13, 1, 0xffffff), U.icon (badge, 68, y + 10 - b, 27, !strcmp (badge, "pack") ? 1 + A.proj.e.theme : 0);
		if (U.hot (14, y, 64, 64)) U.tip = tip;
		hit = U.area (14, y, 64, 64), y += 72; return hit;
	};
	y += A.star < 5 ? 72 : 0;
	if (A.proj.phase == PH_READY && face ("coder", 0, 0xffb0d8, "pack", tr ("La maquette est prête : à vous de dire si on sort"))) P.open (PN_MOCK), sfx ("open");
	if (A.news.story >= 0) { const Story &s = STORIES[A.news.story]; if (face (PEOPLE[s.who].model, PEOPLE[s.who].variant, 0xffe08a, "i_news", fmt (tr ("%s a quelque chose à vous raconter"), tr (PEOPLE[s.who].name)))) P.open (PN_NEWS), sfx ("open"); }

	// les outils
	float bx = U.w - 54, by = U.h - 48;
	int nstock = (int) A.stock.size ();
	bool nw = false; for (int i = 0; i < NDEFS; i++) nw |= DEFS[i].level == A.level && A.level > 1 && DEFS[i].cat != K_HIDDEN && !A.count (DEFS[i].id);
	if (U.round (bx, by - 6, 38, "i_build", C_ORANGE, tr ("Catalogue (B)"), P.panel == PN_SHOP, nw ? -1 : 0)) { if (P.panel == PN_SHOP) P.close (); else P.open (PN_SHOP); }
	if (P.panel != PN_SHOP) {
		if (U.round (bx - 72, by, 25, "i_move", C_BLUE, tr ("Déplacer (M)"), P.mode == M_MOVE)) setMode (P.mode == M_MOVE ? M_SELECT : M_MOVE);
		if (U.round (bx - 130, by, 25, "i_sell", C_RED, tr ("Vendre (X)"), P.mode == M_SELL)) setMode (P.mode == M_SELL ? M_SELECT : M_SELL);
		if (U.round (bx - 188, by, 25, "i_box", C_TEAL, tr ("La réserve"), false, nstock)) P.tab = TB_STOCK, P.open (PN_SHOP), sfx ("open");
		P.hudPos[4] = { bx - 188, by };
		float vx = bx + 10, vy = by - 76;
		auto b = [&] (const char *ic, uint32_t c, const char *h, int pn, int badge = 0, float ring = -1) {
			if (U.round (vx, vy, 24, ic, c, tr (h), false, badge)) P.open (pn), sfx ("open");
			if (ring >= 0) U.pie (vx, vy, 27, ring, C_GOLD, 1, 23);
			vy -= 56;
		};
		b ("i_stats", C_BLUE, "Bilan et prix", PN_STATS);
		b ("host", C_GREEN, "L'équipe", PN_STAFF);
		b ("i_album", C_PURPLE, "L'album et les habitués", PN_ALBUM);
		int no = 0; for (auto &o : A.orders) no += o.state == 0 || A.canShip (o);
		b ("i_print", C_SLATE, "Imprimerie et commandes", PN_PRESS, no ? no : sn < 25 && A.jobs.empty () ? -1 : 0);
		g_extBtn = { vx, vy }; b ("i_bulb", 0xd2527f, "L'atelier", A.proj.phase == PH_READY ? PN_MOCK : PN_EXT, A.proj.phase == PH_NONE && A.jobs.empty () ? -1 : 0, A.proj.phase ? A.proj.prog : -1);
		int ne = 0; for (int e = 1; e < NEVENTS; e++) ne += EVENTS[e].launched && A.canLaunch (e);
		g_evBtn = { vx, vy }; if (A.level >= 4) b ("i_event", C_PINK, "Événements", PN_EVENTS, ne && A.evNow == 0 ? ne : 0);
		// la vue
		if (U.round (36, by + 8, 20, "i_rotate", C_TEAL, tr ("Tourner la vue (A, E)"))) P.quarter++, sfx ("turn");
		for (int i = 0; i < 2; i++) {
			float zx = 82 + (float) i * 42; bool o = U.hot (zx - 18, by - 10, 36, 36);
			U.shadow (zx - 18, by - 10, 36, 36, 18, 6, .3f), U.pie (zx, by + 8, 18, 1, 0xffffff), U.pie (zx, by + 8, 16, 1, o ? 0x55a0ff : C_BLUE);
			U.line (zx - 7, by + 8, zx + 7, by + 8, 4, 0xffffff); if (!i) U.line (zx, by + 1, zx, by + 15, 4, 0xffffff);
			if (U.area (zx - 18, by - 10, 36, 36)) P.wantHalf *= i ? 1.3f : 1 / 1.3f, sfx ("click");
		}
	}

	// ce qui se passe
	float cy = 76;
	if (A.evNow) {
		const EventDef &e = EVENTS[A.evNow]; float w = 250, X = U.w / 2 - w / 2;
		U.rect (X, cy, w, 44, 22, C_NIGHT, .86f), U.icon (e.icon, X + 26, cy + 21, 46), U.fit (X + 54, cy + 20, 16, w - 70, tr (e.name), 0xffffff, LEFT, TITLE);
		U.bar (X + 54, cy + 27, w - 76, 8, clampf (A.evT / e.dur, 0, 1), C_PINK, 0x0f1a33);
		if (U.hot (X, cy, w, 44)) U.tip = tr (e.text);
		if (e.match) { static const char *PH[3] = { "Les rondes", "Les demi-finales", "La finale !" }; U.text (X + w + 10, cy + 27, 15, tr (PH[std::clamp (A.evPhase, 0, 2)]), 0xffffff, LEFT, TITLE, 1, C_NIGHT, 2.4f); }
		if (U.area (X, cy, w, 44)) { v2 p { DOOR + 1, 18 }; if (e.match) { p = { 5, 17 }; if (const Guest *g = A.guest (A.fin[0])) p = g->p; } lookTo (W.at (p), 5); }
		cy += 52;
	}
	if (A.combo > 1 && A.comboT > 0) {
		float w = 210, X = U.w / 2 - w / 2;
		U.rect (X, cy, w, 40, 20, C_NIGHT, 0.8f), U.bar (X + 14, cy + 24, w - 28, 8, A.comboT / 2.2f, 0xff6fb8, 0x0f1a33);
		U.text (U.w / 2, cy + 19, 17, fmt (tr ("Série ×%d !"), A.combo), 0xffd0ea, CENTER, TITLE);
		cy += 48;
	}
	// l'outil en main
	if (P.mode != M_SELECT) {
		std::string t, s, ic = "i_build"; bool rot = false; int var = 0; int64_t c = 0;
		if (P.mode == M_BUILD) {
			Item q; if (P.from >= 0 && (size_t) P.from < A.stock.size ()) q = A.stock[(size_t) P.from]; else q.def = P.def, c = A.costOf (P.def);
			t = A.itemName (q), rot = true, var = W.variantOf (A, q); int m = W.modelOf (q.def); ic = m >= 0 ? G.models[(size_t) m].name : "";
			s = DEFS[P.def].flags & FL_WALL ? tr ("Visez un mur") : tr (DEFS[P.def].flags & FL_SHOP ? "Salle de jeu, ou magasin : une partie donne envie d'acheter" : "Cliquez pour poser");
		}
		if (P.mode == M_MOVE) t = tr ("Déplacer"), ic = "i_move", rot = P.held >= 0, s = P.held >= 0 ? tr ("Choisissez sa nouvelle place") : tr ("Touchez un objet");
		if (P.mode == M_SELL) t = tr ("Vendre"), ic = "i_sell", s = tr ("Vous récupérez 60 % du prix");
		if (P.mode == M_FLOOR || P.mode == M_WALL) {
			bool f = P.mode == M_FLOOR; t = tr ((f ? FLOORS : WALLS)[P.style].name), ic = "i_build", s = tr ("Touchez un lieu : tout le lieu change");
			int q = House::roomAt (P.hx, P.hz); if (q >= 0 && A.open (q) && !P.overUi) c = A.styleCost (ROOMS[q].zone, !f, P.style), s = (f ? A.floorS : A.wallS)[ROOMS[q].zone] == P.style ? tr ("Déjà posé ici") : tr (ZONES[ROOMS[q].zone]);
		}
		float w = std::min (600.0f, 170 + std::max (U.width (t, 19, TITLE), U.width (s, 14)) + (rot ? 110 : 0) + 100 + (c ? costW (c) + 14 : 0)), X = std::max (150.0f, U.w / 2 - w / 2 - 60), Y = U.h - 82;
		U.shadow (X, Y, w, 62, 20, 10), U.rect (X, Y, w, 62, 20, 0xffffff), U.hot (X, Y, w, 62);
		U.icon (ic.c_str (), X + 38, Y + 30, 62, var);
		U.text (X + 76, Y + 27, 19, t, C_INK, LEFT, TITLE), U.text (X + 76, Y + 47, 14, s, C_SOFT);
		float r = X + w - 100;
		if (U.button (r, Y + 13, 88, 34, tr ("Terminé"), C_RED, true, nullptr, 14)) { bool back = P.mode == M_FLOOR || P.mode == M_WALL || P.mode == M_BUILD; setMode (M_SELECT); if (back) P.open (PN_SHOP); }
		if (rot) { r -= 104; if (U.button (r, Y + 13, 96, 34, tr ("Tourner"), C_BLUE, true, nullptr, 14)) P.rot = (P.rot + 1) & 3, P.rotLock = true; }
		if (c) cost (r - costW (c) - 6, Y + 36, "i_coin", c, A.money >= c);
	}
	if (P.sel >= 0) itemCard (); else if (P.selG >= 0) guestCard ();
	guide ();
	U.blocked = false;
	// les avis
	float ty = cy + 14;
	for (auto &t : P.toasts) {
		float a = (float) (P.t - t.t), al = std::min (1.0f, std::min (a * 6, (3.8f - a) * 3));
		if (a > 3.8f) continue;
		float w = std::min (U.w - 230, U.width (t.s, 15.5f) + 72), X = U.w / 2 - w / 2, Y = ty - (1 - U.pop (a)) * 24;
		U.rect (X, Y, w, 42, 21, C_NIGHT, 0.90f * al), U.icon (t.ico.c_str (), X + 25, Y + 21, 40, 0, al), U.fit (X + 52, Y + 27, 15.5f, w - 66, t.s, 0xffffff, LEFT, BODY, al);
		ty += 50 * al;
	}
	P.toasts.erase (std::remove_if (P.toasts.begin (), P.toasts.end (), [] (const Toast &t) { return P.t - t.t > 3.8; }), P.toasts.end ());
}

// --- le catalogue : un tiroir en bas de l'écran, le complexe reste visible --------------------------------------------

static const int CT[6] = { K_SHOP, K_PLAY, K_SNACK, K_PRESS, K_STUDIO, K_DECOR };	// les onglets de meubles, dans l'ordre de Tab
static void shop ()
{
	static const struct { const char *n, *i; uint32_t c; } T[NTABS] = { { "Magasin", "rack_a", 0x7a5cf0 }, { "Jeu", "table_a", 0x3fae5a }, { "Buvette", "i_food", C_ORANGE }, { "Imprimerie", "press_a", C_SLATE }, { "Atelier", "desk_c", 0xd2527f }, { "Décors", "plant_c", 0x2f9f5a }, { "Sols", "rug_a", 0x8a5a34 }, { "Murs", "poster1", 0x5560b8 }, { "Agrandir", "i_door", C_GREEN }, { "Réserve", "i_box", C_TEAL } };
	float h = 262, y = U.h - h + (1 - U.pop ((float) (P.t - P.panelT))) * 120, W_ = U.w;
	U.shadow (0, y, W_, h + 30, 22, 14, .4f), U.rect (0, y, W_, h + 40, 22, C_PANEL), U.hot (0, y - 44, W_, h + 44);
	float tw = std::min (112.0f, (W_ - 90) / (float) (int) NTABS), x = 14;
	bool sale = P.tab == TB_ROOM;
	if (sale != W.saleMode) W.saleMode = sale, W.dirty = true;
	for (int i = 0; i < NTABS; i++, x += tw) {
		bool on = P.tab == i, o = U.hot (x, y - 32, tw - 6, 40), nw = false;
		if (i < TB_FLOOR && A.level > 1) for (int d = 0; d < NDEFS; d++) { nw |= DEFS[d].cat == CT[i] && DEFS[d].level == A.level && !A.count (DEFS[d].id); }
		if (i == TB_STOCK) nw = !A.stock.empty ();
		if (i == TB_ROOM) for (int r = 1; r < NROOMS; r++) nw |= A.roomReady (r) && A.money >= A.roomCost (r);
		float up = on ? 38 : 32;
		U.rect (x, y - up, tw - 6, up + 14, 13, on ? T[i].c : o ? 0xe8eefa : 0xcfd8ea);
		U.icon (T[i].i, x + 20, y - up / 2 + 3, 34), U.fit (x + 38 + (tw - 48) / 2, y - up / 2 + 8, 14, tw - 50, tr (T[i].n), on ? 0xffffff : C_SOFT, CENTER, TITLE);
		if (nw && !on) U.pie (x + tw - 12, y - up + 5, 7, 1, 0xffffff), U.pie (x + tw - 12, y - up + 5, 5.5f, 1, C_RED);
		if (U.area (x, y - 32, tw - 6, 40)) P.tab = i, sfx ("click");
		if (g_wantTab == i && !on) point (x + tw / 2, y - 14);
	}
	U.rect (0, y, W_, 20, 0, C_PANEL);
	if (U.round (W_ - 30, y - 6, 17, "i_crossw", C_RED, "")) { P.close (); return; }
	std::vector<int> v;
	int n = 0;
	if (P.tab < TB_FLOOR) { for (int i = 0; i < NDEFS; i++) if (DEFS[i].cat == CT[P.tab]) v.push_back (i); std::stable_sort (v.begin (), v.end (), [] (int a, int b) { return DEFS[a].level < DEFS[b].level; }); n = (int) v.size (); }
	else n = P.tab == TB_FLOOR ? NFLOORS : P.tab == TB_WALL ? NWALLS : P.tab == TB_ROOM ? NROOMS - 1 : (int) A.stock.size ();
	float cw = 158, ch = 218, gy = y + 24, so = U.scroll (200 + (int) P.tab, 0, y + 12, W_, h - 12, (float) n * (cw + 10) + 24, true);
	if (!n) U.text (W_ / 2, y + 130, 17, tr ("La réserve est vide. Ce que vous rangez arrive ici."), C_SOFT, CENTER);
	for (int i = 0; i < n; i++) {
		float X = 16 + (float) i * (cw + 10) - so;
		if (X > W_ || X + cw < 0) continue;
		bool o = U.hot (X, gy, cw, ch), lk = false, ok = true; int lv = 0; int64_t c = 0; const char *ic = "", *name = ""; std::string nm, tip; int var = 0, cnt = 0;
		U.shadow (X, gy, cw, ch, 16, 6, .18f, 3);
		Item st;
		if (P.tab < TB_FLOOR) { const Def &d = DEFS[v[(size_t) i]]; lk = d.level > A.level, lv = d.level, c = A.costOf (v[(size_t) i]), ic = d.id, name = d.name, cnt = A.count (d.id), tip = tr (d.text); }
		else if (P.tab == TB_FLOOR || P.tab == TB_WALL) { const StyleDef &d = (P.tab == TB_FLOOR ? FLOORS : WALLS)[i]; lk = d.level > A.level, lv = d.level, c = d.cost, name = d.name; }
		else if (P.tab == TB_ROOM) { int k = i + 1; lk = !A.roomReady (k, &nm) && !A.open (k), c = A.roomCost (k), name = ROOMS[k].name, tip = tr (ROOMS[k].text); }
		else { st = A.stock[(size_t) i]; nm = A.itemName (st), var = W.variantOf (A, st), ic = W.modelOf (st.def) >= 0 ? G.models[(size_t) W.modelOf (st.def)].name : ""; }
		ok = A.money >= c;
		U.rect (X, gy, cw, ch, 16, lk ? 0xdde3ee : 0xffffff), U.rect (X + 6, gy + 6, cw - 12, 104, 12, lk ? 0xcfd7e5 : 0xe4dcff, 1, lk ? 0xc4cddd : 0xc7dcff);
		if (P.tab == TB_FLOOR) {
			static const uint32_t A1[NFLOORS] = { 0xc08a50, 0x84878f, 0x3a2256, 0xefe2c4, 0xece4d2, 0x141c4a, 0xa06c3a, 0x0c5a6c, 0x4a2a1a, 0x4a2078, 0xf0ece8, 0x8a1226, 0xdcd6ca, 0x241e3a }, B1[NFLOORS] = { 0xd2a066, 0x979aa2, 0x9a3a68, 0xd98a50, 0xf6efe0, 0xf0c040, 0xb98450, 0x147a8a, 0x60382a, 0x6a30a0, 0xd0ccd2, 0xe0a840, 0xc89a70, 0xe0a030 };
			for (int a = 0; a < 4; a++) for (int b = 0; b < 7; b++) U.rect (X + 12 + (float) b * 19.4f, gy + 12 + (float) a * 23.5f, 18, 22, 3, (a + b) & 1 ? A1[i] : B1[i], lk ? .4f : 1);
		} else if (P.tab == TB_WALL) U.icon (("w" + std::to_string (i)).c_str (), X + cw / 2, gy + 58, 112, 0, 1, lk);
		else if (P.tab == TB_ROOM) {
			const RoomDef &R = ROOMS[i + 1];
			for (int k = 0; k < NROOMS; k++) U.rect (X + 21 + (float) ROOMS[k].x * 3.85f, gy + 10 + (float) ROOMS[k].z * 4.2f, (float) ROOMS[k].w * 3.85f - 1.5f, (float) ROOMS[k].d * 4.2f - 1.5f, 2.5f, k == i + 1 ? C_GOLD : A.open (k) ? C_GREEN : 0xb4c0d6);
			(void) R;
		} else U.icon (ic, X + cw / 2, gy + 58 - (o && !lk ? 3 : 0), o && !lk ? 116 : 106, var, 1, lk);
		U.fit (X + cw / 2, gy + 130, 15, cw - 14, name[0] ? std::string (tr (name)) : nm, lk ? C_SOFT : C_INK, CENTER, TITLE);
		if (cnt) { std::string s = fmt ("×%d", cnt); float w = U.width (s, 13, TITLE) + 14; U.rect (X + cw - w - 11, gy + 11, w, 21, 10, C_NIGHT, 0.65f), U.text (X + cw - 11 - w / 2, gy + 26, 13, s, 0xffffff, CENTER, TITLE); }
		if (lk && P.tab != TB_ROOM) { U.icon ("i_lock", X + cw / 2, gy + 58, 52), U.text (X + cw / 2, gy + 190, 16, fmt (tr ("Niveau %d"), lv), C_SOFT, CENTER, TITLE); continue; }
		if (P.tab < TB_FLOOR) {
			const Def &d = DEFS[v[(size_t) i]];
			if (d.fun || d.price) {
				if (d.fun) U.icon ("i_fun", X + 18, gy + 147, 21), U.bar (X + 30, gy + 142, 60, 9, (float) d.fun / 100, 0xff62c0); else U.icon ("i_food", X + 18, gy + 147, 21), U.text (X + 30, gy + 152, 12.5f, tr (d.flags & FL_FOOD ? d.flags & FL_DRINK ? "Repas" : "Goûter" : "Boisson"), C_SOFT);
				U.icon ("i_coin", X + 110, gy + 147, 21), U.text (X + 121, gy + 152, 13.5f, num (d.price), C_INK, LEFT, TITLE);
				U.pie (X + 17, gy + 165, 5, 1, FAMS[d.fam].col), U.fit (X + 28, gy + 169, 12.5f, 70, tr (FAMS[d.fam].name), C_SOFT);
				if (d.cap) U.icon ("i_box", X + 110, gy + 164, 21), U.text (X + 121, gy + 169, 12.5f, num (d.cap), C_SOFT, LEFT, TITLE); else if (d.fam == F_PLAY) U.icon ("i_people", X + 110, gy + 164, 22), U.text (X + 122, gy + 169, 12.5f, d.seat == S_FOUR ? "×4" : "×2", C_SOFT, LEFT, TITLE);
			} else if (d.fam >= M_PRESS) U.icon (FAMS[d.fam].icon, X + 18, gy + 147, 21), U.fit (X + 32, gy + 152, 13, 116, tr (FAMS[d.fam].name), C_SOFT), U.icon ("i_print", X + 18, gy + 165, 21), U.fit (X + 32, gy + 170, 13, 116, fmt (tr ("%d par jour"), (int) ((float) d.cap * DAYLEN / d.dur / 10) * 10), C_INK, LEFT, TITLE);
			else if (d.cat == K_PRESS && d.cap) U.icon ("i_box", X + 50, gy + 152, 24), U.text (X + 66, gy + 158, 15, "+" + num (d.cap), C_INK, LEFT, TITLE);
			else if (d.beauty > 0 && d.cat == K_DECOR) U.icon ("i_heart", X + cw / 2 - 14, gy + 152, 22), U.text (X + cw / 2, gy + 157, 14, fmt ("+%d", d.beauty), C_PINK, LEFT, TITLE);
			else U.para (X + 10, gy + 138, cw - 20, 12, tr (d.text), C_SOFT, CENTER, true, 2);
		} else if (P.tab == TB_FLOOR || P.tab == TB_WALL) { const StyleDef &d = (P.tab == TB_FLOOR ? FLOORS : WALLS)[i]; if (d.beauty) U.icon ("i_heart", X + cw / 2 - 14, gy + 152, 22), U.text (X + cw / 2, gy + 157, 14, fmt ("+%d", d.beauty), C_PINK, LEFT, TITLE); }
		else if (P.tab == TB_ROOM) {
			int k = i + 1;
			if (A.open (k)) { U.icon ("i_check", X + cw / 2, gy + 180, 44); continue; }
			if (lk) { U.icon ("i_lock", X + cw / 2, gy + 58, 44), U.para (X + 10, gy + 150, cw - 20, 13, nm, C_SOFT, CENTER, true, 3); continue; }
			U.text (X + cw / 2, gy + 156, 13, fmt (tr ("%d × %d cases"), ROOMS[k].w, ROOMS[k].d), C_SOFT, CENTER);
		}
		std::string lb = P.tab == TB_STOCK ? tr ("Poser") : c ? num (c) + (P.tab == TB_FLOOR || P.tab == TB_WALL ? std::string (tr (" / 10 cases")) : "") : tr ("Gratuit");
		if (U.button (X + 10, gy + ch - 40, cw - 20, 32, lb, ok ? C_GREEN : C_GREY, true, P.tab == TB_STOCK || !c ? nullptr : "i_coin", 15)) {
			if (!ok) toast (tr ("Pas assez d'argent."), "i_cross"), U.click = "no";
			else if (P.tab < TB_FLOOR) { int id = v[(size_t) i]; setBuild (id); return; }
			else if (P.tab == TB_FLOOR || P.tab == TB_WALL) { P.style = i; int m = P.tab == TB_FLOOR ? M_FLOOR : M_WALL; P.panel = PN_NONE, setMode (m); return; }
			else if (P.tab == TB_ROOM) { if (!A.buyRoom (i + 1)) fail (); else W.dirty = true; return; }
			else { setBuild (st.def, i); return; }
		}
		if (P.tab < TB_FLOOR && g_wantDef == v[(size_t) i]) point (X + cw / 2, gy + ch - 24);
		if (o && !tip.empty () && U.my < gy + 112) U.tip = tip;
	}
}

// --- l'équipe ---------------------------------------------------------------------------------------------------------

static void workerCard (float x, float y, float w, const Worker &k, bool cand, int idx)
{
	U.rect (x, y, w, 82, 15, 0xffffff);
	static const uint32_t K[NTRADES] = { 0xbfe6c4, 0xffd9a8, 0xd8c8ff, 0xffc8e4, 0xfff0a8, 0xffcfa0, 0xc0cce8 };
	U.rect (x + 6, y + 6, 70, 70, 12, K[k.trade]), personPic (k.model, k.variant, x + 41, y + 40, 76);
	U.fit (x + 86, y + 25, 17, w - 200, A.who (k), C_INK, LEFT, TITLE);
	U.text (x + 86, y + 44, 13.5f, tr (TRADES[k.trade].name), C_SOFT), stars (x + 94 + U.width (tr (TRADES[k.trade].name), 13.5f), y + 40, 15, k.level, 3);
	U.icon ("i_heart", x + 95, y + 61, 20), U.fit (x + 108, y + 66, 13, w - 220, tr (TRAITS[k.trait].name), C_PURPLE, LEFT, TITLE);
	if (U.hot (x, y, w - 110, 82)) U.tip = fmt ("%s\n%s : %s", tr (TRADES[k.trade].text), tr (TRAITS[k.trait].name), tr (TRAITS[k.trait].text));
	cost (x + w - 106, y + 27, "i_coin", k.wage (), true, 13.5f), U.text (x + w - 14, y + 27, 12, tr ("/ jour"), C_SOFT, RIGHT);
	if (cand) {
		bool lk = TRADES[k.trade].level > A.level;
		if (U.button (x + w - 108, y + 40, 96, 32, lk ? fmt (tr ("Niveau %d"), TRADES[k.trade].level) : std::string (tr ("Embaucher")), C_GREEN, !lk, nullptr, 13.5f)) { if (!A.hire (idx)) fail (); else sfx ("item"); }
	} else if (U.button (x + w - 108, y + 40, 96, 32, tr ("Renvoyer"), C_RED, true, nullptr, 13.5f)) A.fire (idx);
}
static void staff ()
{
	if (!frame (tr ("L'équipe"), "host", 900, 580, C_GREEN)) return;
	U.text (g_x + 24, g_y + 54, 18, fmt (tr ("Avec vous : %d sur %d"), (int) A.staff.size (), A.staffMax ()), C_INK, LEFT, TITLE);
	int w = 0; for (auto &k : A.staff) w += k.wage ();
	if (w) U.text (g_x + 440, g_y + 54, 14, fmt (tr ("%s par jour"), num (w).c_str ()), C_SOFT, RIGHT);
	float gh = 490, so = U.scroll (300, g_x + 18, g_y + 66, 424, gh, (float) A.staff.size () * 90);
	U.clip (g_x + 18, g_y + 66, 424, gh);
	if (A.staff.empty ()) U.para (g_x + 40, g_y + 150, 380, 15, tr ("Personne. Vous vendez, vous imprimez et vous dessinez. C'est amusant, au début."), C_SOFT, CENTER);
	for (size_t i = 0; i < A.staff.size (); i++) { float y = g_y + 68 + (float) i * 90 - so; if (y > g_y + 66 + gh || y < g_y - 30) continue; size_t n = A.staff.size (); workerCard (g_x + 20, y, 410, A.staff[i], false, (int) i); if (A.staff.size () != n) break; }
	U.unclip ();
	U.text (g_x + 462, g_y + 54, 18, tr ("Ils attendent dehors"), C_INK, LEFT, TITLE);
	float ch = 440, co = U.scroll (301, g_x + 454, g_y + 66, 436, ch, (float) A.cand.size () * 90);
	U.clip (g_x + 454, g_y + 66, 436, ch);
	for (size_t i = 0; i < A.cand.size (); i++) { float y = g_y + 68 + (float) i * 90 - co; if (y > g_y + 66 + ch || y < g_y - 30) continue; size_t n = A.cand.size (); workerCard (g_x + 458, y, 416, A.cand[i], true, (int) i); if (A.cand.size () != n) break; }
	U.unclip ();
	U.para (g_x + 462, g_y + 514, 412, 13, tr ("De nouvelles têtes chaque matin. On apprend en travaillant : trois niveaux. Le premier salaire se paie à l'embauche, les suivants chaque soir."), C_SOFT);
}

// --- l'atelier : la direction, puis ce que l'équipe en fait ------------------------------------------------------------

static std::string sequelName (const std::string &n, int part)	// « Orbite » -> « Orbite II » -> « Orbite III »
{
	static const char *R[] = { "II", "III", "IV", "V", "VI", "VII", "VIII", "IX", "X" };
	std::string b = n; size_t p = b.rfind (' ');
	if (p != std::string::npos) for (auto r : R) if (b.substr (p + 1) == r) { b = b.substr (0, p); break; }
	return b + " " + (part < 9 ? std::string (R[part]) : std::to_string (part + 2));
}
static void newName () { P.extName = P.parent >= 0 ? sequelName (A.exts[(size_t) P.parent].name, A.exts[(size_t) P.parent].part) : A.extName (P.theme, (uint32_t) P.title); }

static void development ()
{
	const Project &p = A.proj; const Ext &e = p.e; const ThemeDef &T = THEMES[e.theme];
	if (!frame (tr ("L'atelier au travail"), "i_pen", 980, 560, C_PURPLE)) return;
	float x = g_x + 24, y = g_y + 44;
	U.rect (x, y, 270, 440, 18, mix (T.col, 0xffffff, .55f), 1, mix (T.col2, 0xffffff, .25f));
	float s = .55f + .45f * p.prog; packPic (x + 135, y + 190, 330 * s, e.theme, .35f + .65f * p.prog, p.prog < .12f);
	U.fit (x + 135, y + 396, 22, 250, e.name, 0xffffff, CENTER, TITLE, 1, C_NIGHT, 2.2f), U.fit (x + 135, y + 420, 13, 250, dirText (e), 0xffffff, CENTER, BODY, 1, C_NIGHT, 1.4f);
	float X = x + 294, w = 638, left = A.devRate () > 0 ? (1 - p.prog) * p.days * 1.35f / A.devRate () : -1;
	U.bar (X, y + 6, w, 28, p.prog, C_PURPLE), U.text (X + w / 2, y + 26, 16, fmt ("%d %%", (int) (p.prog * 100)), C_INK, CENTER, TITLE);
	U.fit (X, y + 58, 15, 400, left < 0 ? std::string (tr ("Personne aux bureaux : embauchez un concepteur.")) : left < .15f ? std::string (tr ("Presque fini !")) : fmt (tr ("Encore %s jours de travail environ"), dec (left, 1).c_str ()), left < 0 ? C_RED : C_SOFT);
	int gc = A.geniusCost ();
	if (U.button (X + w - 222, y + 42, 222, 36, fmt (tr ("Coup de génie : %d"), gc), C_GOLD, A.ideas >= gc, "i_ideas", 15)) { if (A.genius ()) sfx ("upgrade"), confetti (30); else fail (); }
	if (U.hot (X + w - 222, y + 42, 222, 36)) U.tip = tr ("Des idées contre du temps gagné, et le point faible renforcé");
	U.text (X, y + 104, 16, tr ("Les trouvailles"), C_INK, LEFT, TITLE);
	if (e.cards.empty ()) U.para (X + 40, y + 160, w - 80, 15, tr ("Des brouillons, des miettes et beaucoup de silence. La première trouvaille ne tardera pas."), C_SOFT, CENTER);
	size_t n = e.cards.size (); float cw = std::min (112.0f, (w - 10) / (float) std::max<size_t> (5, n) - 12);
	for (size_t i = 0; i < n; i++) cardPic (X + (float) i * (cw + 12), y + 118, cw, e.theme, e.cards[i]);
	size_t from = e.log.size () > 4 ? e.log.size () - 4 : 0; float ly = y + 300;
	for (size_t i = from; i < e.log.size (); i++, ly += 36) U.rect (X, ly, w, 32, 10, 0xffffff), U.icon ("i_bulb", X + 18, ly + 15, 26), U.fit (X + 36, ly + 21, 14, w - 48, e.log[i], C_INK);
	U.fit (g_x + 490, g_y + 528, 14, 900, tr ("Pas besoin de rester ici : l'équipe vous appellera quand la maquette sera prête."), C_SOFT, CENTER);
}

static void extP ()
{
	if (A.proj.phase == PH_READY) { P.open (PN_MOCK); return; }
	if (A.proj.phase == PH_DEV) { development (); return; }
	if (!frame (tr ("Une nouvelle extension"), "i_bulb", 1040, 620, C_PURPLE)) { P.typing = false; return; }
	float x = g_x + 24, y = g_y + 40;
	if (P.parent >= (int) A.exts.size ()) P.parent = -1;
	if (P.parent >= 0) P.theme = A.exts[(size_t) P.parent].theme;
	if (P.extName.empty ()) newName ();
	auto cell = [&] (float X, float Y, float w, float h, bool on) { bool o = U.hot (X, Y, w, h); U.rect (X, Y, w, h, 13, on ? C_PURPLE : o ? 0xe9e0ff : 0xffffff); return U.area (X, Y, w, h); };
	U.text (x, y + 14, 16, tr ("1. Le thème"), C_INK, LEFT, TITLE);
	for (int i = 0; i < NTHEMES; i++) {
		float X = x + (float) (i % 5) * 130, Y = y + 24 + (float) (i / 5) * 84; bool on = P.theme == i, lock = P.parent >= 0 && !on;
		bool k = cell (X, Y, 124, 78, on);
		U.pie (X + 32, Y + 40, 27, 1, THEMES[i].col, lock ? .3f : .9f), U.icon (THEMES[i].icon, X + 32, Y + 37, 62, 0, lock ? .4f : 1);
		U.fit (X + 91, Y + (i == A.trend ? 34 : 45), 14, 58, tr (THEMES[i].name), on ? 0xffffff : C_INK, CENTER, TITLE);
		if (i == A.trend) U.rect (X + 68, Y + 48, 48, 18, 9, C_PINK), U.fit (X + 92, Y + 61, 11.5f, 44, tr ("en vogue"), 0xffffff, CENTER, TITLE);
		if (U.hot (X, Y, 124, 78)) U.tip = i == A.trend ? tr ("Le thème de la semaine : on ne parle que de ça") : tr (THEMES[i].name);
		if (k && !lock) P.theme = i, P.title++, newName (), sfx ("click");
	}
	y += 214;
	U.text (x, y, 16, tr ("2. L'intention"), C_INK, LEFT, TITLE);
	for (int i = 0; i < NINTENTS; i++) {
		float X = x + (float) i * 216.5f, Y = y + 10; bool on = P.intent == i; int kn = A.known[P.theme][i];
		if (cell (X, Y, 210, 76, on)) P.intent = i, sfx ("click");
		U.icon (INTENTS[i].icon, X + 30, Y + 36, 46), U.fit (X + 58, Y + 24, 15.5f, 110, tr (INTENTS[i].name), on ? 0xffffff : C_INK, LEFT, TITLE), U.para (X + 58, Y + 27, 148, 12, tr (INTENTS[i].text), on ? 0xe9e0ff : C_SOFT, LEFT, true, 3);
		static const uint32_t K[5] = { 0, C_RED, C_GREY, C_GREEN, C_GOLD }; if (kn) U.pie (X + 194, Y + 16, 7, 1, 0xffffff), U.pie (X + 194, Y + 16, 5.5f, 1, K[kn]);
	}
	y += 112;
	U.text (x, y, 16, tr ("3. La touche"), C_INK, LEFT, TITLE);
	for (int i = 0; i < NTOUCHES; i++) {
		float X = x + (float) (i % 3) * 216.5f, Y = y + 10 + (float) (i / 3) * 52; bool on = P.touch == i;
		if (cell (X, Y, 210, 46, on)) P.touch = i, sfx ("click");
		U.icon (TOUCHES[i].icon, X + 26, Y + 22, 38, i ? 0 : 1 + P.theme), U.fit (X + 50, Y + 28, 15, 150, tr (TOUCHES[i].name), on ? 0xffffff : C_INK, LEFT, TITLE);
		if (U.hot (X, Y, 210, 46)) U.tip = tr (TOUCHES[i].text) + (TOUCHES[i].cost > 0 ? "\n" + fmt (tr ("Budget + %d %%"), (int) (TOUCHES[i].cost * 100 + .5f)) : "");
	}
	y += 138;
	U.text (x, y, 16, tr ("4. L'ambition"), C_INK, LEFT, TITLE);
	static const char *Z[3] = { "Petite série", "Vraie extension", "Grand soir" }, *ZT[3] = { "Vite faite, peu de budget. Trois cartes vedettes.", "Quelques jours, un budget honnête. Quatre cartes vedettes.", "Long et cher, mais tout le monde l'attendra. Six cartes vedettes." };
	for (int i = 0; i < 3; i++) { float X = x + (float) i * 216.5f; bool on = P.size == i; if (cell (X, y + 10, 210, 46, on)) P.size = i, sfx ("click"); U.text (X + 105, y + 38, 15.5f, tr (Z[i]), on ? 0xffffff : C_INK, CENTER, TITLE); if (U.hot (X, y + 10, 210, 46)) U.tip = tr (ZT[i]); }
	U.fit (x, y + 80, 13, 640, P.parent >= 0 ? fmt (tr ("La suite de « %s » : elle est attendue. À la cinquième, on se lasse."), A.exts[(size_t) P.parent].name.c_str ()) : std::string (tr ("Pour une suite, ouvrez l'album et choisissez l'extension à prolonger.")), P.parent >= 0 ? C_PINK : C_SOFT);
	// à droite : ce que ça donne
	const ThemeDef &T = THEMES[P.theme]; float px = g_x + 696, py = g_y + 42, pw = 320;
	U.rect (px, py, pw, 330, 18, mix (T.col, 0xffffff, .55f), 1, mix (T.col2, 0xffffff, .25f));
	packPic (px + pw / 2, py + 158 + 4 * sinf ((float) P.t * 2), 300, P.theme);
	for (int s = -1; s <= 1; s += 2) U.icon (("c" + std::to_string (P.theme) + std::to_string (s < 0 ? 1 : 2)).c_str (), px + pw / 2 + (float) s * 116, py + 250, 92);
	U.rect (px + 14, py + 288, pw - 72, 34, 12, 0xffffff), U.border (px + 14, py + 288, pw - 72, 34, 12, 2, P.typing ? C_PINK : C_LINE);
	bool cur = P.typing && fmodf ((float) P.t, 1) < .5f;
	U.fit (px + 14 + (pw - 72) / 2, py + 311, 17, pw - 88, (P.typing ? P.input : P.extName) + (cur ? "|" : ""), C_INK, CENTER, TITLE);
	if (P.typing) { P.extName = P.input; if (P.enter || (U.pressed && !U.hot (px + 14, py + 288, pw - 72, 34))) P.typing = P.enter = false; }
	else if (U.area (px + 14, py + 288, pw - 72, 34)) P.typing = true, P.input = P.extName;
	if (U.round (px + pw - 32, py + 305, 17, "i_rotate", C_TEAL, tr ("Un autre nom"))) { P.typing = false; if (P.parent < 0) P.title++; newName (); }
	int k = A.known[P.theme][P.intent]; static const char *KN[5] = { "Accord inconnu : à découvrir à la sortie", "Un drôle de mariage", "Un accord moyen", "Un bon accord", "Une évidence" };
	U.fit (px + pw / 2, py + 356, 15, pw, tr (KN[k]), k == 4 ? 0xb07a00 : k == 3 ? 0x2b8a36 : k == 1 ? C_RED : C_SOFT, CENTER, TITLE);
	int C = 0, I = 0, nc = A.team (T_CONCEPT, &C), na = A.team (T_ARTIST, &I);
	stat (px, py + 388, pw, "coder", tr ("Concepteurs"), fmt ("%d", nc), nc ? C_INK : C_RED), stat (px, py + 414, pw, "artist", tr ("Illustrateurs"), fmt ("%d", na), na ? C_INK : C_ORANGE);
	static const float D[3] = { .8f, 1.25f, 1.9f }; float dv = A.devRate () > 0 ? D[P.size] * 1.35f / A.devRate () : 0;
	stat (px, py + 440, pw, "i_clock", tr ("Temps de travail"), dv > 0 ? fmt (tr ("%s jours"), dec (dv, 1).c_str ()) : "–");
	bool again = false; for (auto &o : A.exts) again |= o.theme == P.theme && P.parent < 0 && A.day - o.day < 12;
	if (again) U.fit (px + pw / 2, py + 464, 13, pw, tr ("Encore ce thème ? On vient d'en sortir une."), C_ORANGE, CENTER);
	int64_t c = A.projCost (P.size, P.touch);
	if (U.button (px, py + 474, pw, 52, fmt (tr ("Au travail : %s"), num (c).c_str ()), C_GREEN, A.money >= c && nc, "i_coin", 20)) {
		std::string nm = P.extName; while (!nm.empty () && nm.back () == ' ') nm.pop_back ();
		if (!A.startExt (P.theme, P.intent, P.touch, P.size, P.parent, nm)) fail (); else P.parent = -1, P.extName.clear (), P.typing = false, sfx ("event"), P.panelT = P.t;
	}
	if (A.quests.size () && A.quests[0].q == 2 && !P.typing) point (px + pw / 2, py + 500);
}

static void dilemma ()
{
	if (A.proj.dil < 0) { P.close (); return; }
	const Dilemma &q = DILEMMAS[A.proj.dil]; const Ext &e = A.proj.e;
	if (!frame (tr ("On vous demande"), "i_bulb", 720, 370, C_PURPLE, false)) return;
	const char *who = q.who, *name = !strcmp (who, "coder") ? "Nadia" : !strcmp (who, "artist") ? tr ("L'illustratrice") : !strcmp (who, "worker") ? "Bruno" : !strcmp (who, "girl_a") ? "Léa" : !strcmp (who, "victor") ? "Victor" : !strcmp (who, "ines") ? "Inès" : !strcmp (who, "rosa") ? "Rosa" : !strcmp (who, "host") ? "Sam" : "Tom";
	const char *m = who;
	personPic (m, 0, g_x + 110, g_y + 140, 210);
	U.text (g_x + 224, g_y + 60, 18, name, C_PURPLE, LEFT, TITLE), packPic (g_x + 672, g_y + 60, 64, e.theme), U.fit (g_x + 636, g_y + 60, 14, 280, e.name, C_SOFT, RIGHT);
	para_ (g_x + 224, g_y + 76, 400, 120, 19, tr (q.text), C_INK);
	for (int i = 0; i < 2; i++) {
		const Choice &c = q.c[i]; float x = g_x + 24 + (float) i * 340, y = g_y + 252;
		std::string s; auto ad = [&] (const std::string &t) { s += (s.empty () ? "" : " · ") + t; };
		if (c.cost) ad (fmt (tr ("coûte %s"), num ((int64_t) A.proj.cost * c.cost / 100).c_str ())); if (c.days) ad (tr (c.days > 0 ? "plus long" : "plus rapide")); if (c.hype > .04f) ad (tr ("fait parler"));
		U.text (x + 166, y + 76, 13.5f, s.empty () ? std::string (tr ("sans surprise")) : s, C_SOFT, CENTER);
		if (U.button (x, y, 332, 52, tr (c.text), i ? C_BLUE : C_GREEN, true, nullptr, 17)) { A.answer (i); std::string r = tr (c.result); P.close (), toast (r, "i_bulb"); return; }
	}
}

// --- la maquette : trois cartes, trois avis, et c'est vous qui dites si l'on sort -------------------------------------

static int tier (float v) { return v > .80f ? 3 : v > .62f ? 2 : v > .45f ? 1 : 0; }
static void mockP ()
{
	if (A.proj.phase != PH_READY) { P.close (); return; }
	const Ext &e = A.proj.e; const ThemeDef &T = THEMES[e.theme];
	bool run = P.page == 1;
	if (!frame (tr (run ? "Le tirage" : "La maquette"), run ? "i_print" : "pack", 1000, 580, C_PINK)) return;
	float t = (float) (P.t - P.panelT), x = g_x + 24, y = g_y + 42;
	U.rect (x, y, 270, 446, 18, mix (T.col, 0xffffff, .55f), 1, mix (T.col2, 0xffffff, .25f));
	packPic (x + 135, y + 186 + 5 * sinf ((float) P.t * 2), 320, e.theme);
	U.fit (x + 135, y + 398, 23, 250, e.name, 0xffffff, CENTER, TITLE, 1, C_NIGHT, 2.2f), U.fit (x + 135, y + 424, 13, 250, dirText (e), 0xffffff, CENTER, BODY, 1, C_NIGHT, 1.4f);
	float X = x + 292, w = 660;
	if (!run) {
		std::vector<size_t> top; for (size_t i = 0; i < e.cards.size (); i++) top.push_back (i);
		std::stable_sort (top.begin (), top.end (), [&] (size_t a, size_t b) { return e.cards[a].fame + e.cards[a].str * .3f > e.cards[b].fame + e.cards[b].str * .3f; });
		for (size_t i = 0; i < top.size () && i < 3; i++) { float a = clampf ((t - .15f - (float) i * .16f) * 5, 0, 1); if (a > 0) cardPic (X + 26 + (float) i * 212, y + (1 - a) * 30, 172, e.theme, e.cards[top[i]], i == 0 && e.touch == 0, a); }
		static const char *V[3][4][2] = {
			{ { "« J'ai regardé l'horloge. Souvent. »", "« On s'ennuie poliment. »" }, { "« Une partie, ça va. Deux, on discute. »", "« Il y a une bonne idée. Elle est timide. »" }, { "« Encore une ! Non, la dernière. Bon, encore une. »", "« J'ai perdu trois fois. J'ai adoré. »" }, { "« J'ai raté mon bus. Deux fois. Exprès. »", "« Je n'ai pas vu passer la soirée. Ni le chat. »" } },
			{ { "« Le monstre a trois coudes. Du même côté. »", "« C'est… une couleur. »" }, { "« Correct. On les range sans honte. »", "« Certains dessins me regardent bien. D'autres louchent. »" }, { "« Celle-là, je l'encadre. »", "« Quels fonds ! On voudrait y habiter. »" }, { "« Je n'ose pas les toucher. Je les touche quand même. »", "« Mon coffre est trop petit. »" } },
			{ { "« Une carte gagne tout. Je l'ai. Je gagne. »", "« J'ai trouvé la faille avant la fin des règles. »" }, { "« Deux cartes à surveiller. De très près. »", "« C'est jouable. J'ai mis des notes en marge. »" }, { "« Bien réglé. Il faudra réfléchir. »", "« J'ai perdu, et c'était ma faute. C'est bon signe. »" }, { "« Je cherche la faille depuis hier. Il n'y en a pas. »", "« Au millimètre. J'ai la larme au sifflet. »" } } };
		static const struct { const char *n, *ic, *m; int v; const char *what; } W3[3] = { { "Léa", "i_fun", "girl_a", 0, "Le plaisir" }, { "Marcel", "i_paint", "man_b", 2, "Les dessins" }, { "Tom", "i_bal", "referee", 0, "L'équilibre" } };
		float g[3] = { e.fun, e.art, e.bal }; int weak = A.weakest ();
		for (int i = 0; i < 3; i++) {
			float a = clampf ((t - .7f - (float) i * .22f) * 5, 0, 1), Y = y + 262 + (float) i * 62; if (a <= 0) continue;
			int k = tier (g[i]); U.rect (X, Y, w, 56, 14, 0xffffff, a), personPic (W3[i].m, W3[i].v, X + 32, Y + 28, 56);
			U.icon (W3[i].ic, X + 76, Y + 20, 26, 0, a), U.text (X + 92, Y + 24, 14, fmt ("%s · %s", W3[i].n, tr (W3[i].what)), C_SOFT, LEFT, TITLE, a);
			U.fit (X + 64, Y + 45, 16, w - 190, tr (V[i][k][(A.day + i) & 1]), C_INK, LEFT, BODY, a);
			static const char *F[4] = { "i_sad", "i_soso", "i_happy", "i_happy" }; U.icon (F[k], X + w - 34, Y + 28, k == 3 ? 46 : 38, 0, a);
			if (i == weak && k < 3) U.text (X + w - 62, Y + 34, 13, tr ("à retravailler"), C_ORANGE, RIGHT, TITLE, a);
		}
		float by = g_y + 510;
		if (U.button (x, by, 300, 50, tr ("On sort !"), C_GREEN, true, "pack", 21)) { P.page = 1, P.panelT = P.t - 1, P.run = 1, P.paper = std::min (P.paper, 2); if (PAPERS[P.paper].level > A.level) P.paper = 0; return; }
		int64_t pc = A.polishCost ();
		if (U.button (x + 316, by, 330, 50, fmt (tr ("Encore un peu : %s"), num (pc).c_str ()), C_BLUE, A.money >= pc, "i_pen", 17)) { if (A.polish ()) P.close (), toast (tr ("L'équipe reprend la maquette. On vous rappelle."), "i_pen"); else fail (); return; }
		if (U.hot (x + 316, by, 330, 50)) U.tip = tr (A.proj.more ? "Une fois de plus : le gain diminue, et l'attente finit par lasser" : "Une demi-journée de plus, et le point faible progresse");
		if (U.button (x + 662, by, 290, 50, tr ("On oublie"), C_SLATE, true, "i_box", 17)) { A.drop (), P.close (), toast (tr ("Au tiroir. Les bonnes idées, elles, resserviront."), "i_ideas"); return; }
		if (U.hot (x + 662, by, 290, 50)) U.tip = fmt (tr ("Le projet part au tiroir et laisse %d idées"), 4 + 2 * e.size + A.star);
		return;
	}
	// le tirage
	static const char *N[3] = { "Prudent", "Normal", "Énorme" }, *TX[3] = { "Trois jours de vente. Une rupture, ça crée des légendes.", "Une bonne semaine de vente.", "Deux semaines. Il faudra de la place, et du succès." };
	U.text (X, y + 14, 16, tr ("Combien de boosters ?"), C_INK, LEFT, TITLE);
	for (int i = 0; i < 3; i++) {
		float cx = X + (float) i * 222, cy = y + 24; bool on = P.run == i, o = U.hot (cx, cy, 214, 178); int q = A.runQty (i);
		U.rect (cx, cy, 214, 178, 15, on ? 0xffe4f2 : o ? 0xfff3fa : 0xffffff); if (on) U.border (cx, cy, 214, 178, 15, 3, C_PINK);
		int n = i == 0 ? 1 : i == 1 ? 3 : 6; for (int k = 0; k < n; k++) { int row = k < 3 ? 0 : k < 5 ? 1 : 2, col = k < 3 ? k : k < 5 ? k - 3 : 0, in = row == 0 ? std::min (n, 3) : row == 1 ? 2 : 1; U.icon ("carton", cx + 107 + ((float) col - (float) (in - 1) / 2) * 44, cy + 72 - (float) row * 27, 56, 1 + e.theme); }
		U.text (cx + 107, cy + 118, 17, fmt ("%s : %s", tr (N[i]), num (q).c_str ()), C_INK, CENTER, TITLE), U.para (cx + 12, cy + 126, 190, 13, tr (TX[i]), C_SOFT, CENTER);
		if (U.area (cx, cy, 214, 178)) P.run = i, sfx ("click");
	}
	U.text (X, y + 230, 16, tr ("Sur quel papier ?"), C_INK, LEFT, TITLE);
	for (int i = 0; i < NPAPERS; i++) {
		const PaperDef &p = PAPERS[i]; float cx = X + (float) i * 222, cy = y + 240; bool on = P.paper == i, lk = p.level > A.level, o = U.hot (cx, cy, 214, 84);
		U.rect (cx, cy, 214, 84, 15, lk ? 0xdde3ee : on ? 0xffe4f2 : o ? 0xfff3fa : 0xffffff); if (on) U.border (cx, cy, 214, 84, 15, 3, C_PINK);
		static const uint32_t PC[3] = { 0xf4efe2, 0xdfe8ff, 0xffe9b0 }; U.rect (cx + 14, cy + 16, 36, 50, 5, PC[i], 1, mix (PC[i], 0, .10f)), U.border (cx + 14, cy + 16, 36, 50, 5, 1.5f, mix (PC[i], 0, .25f));
		U.fit (cx + 62, cy + 26, 15, 142, tr (p.name), lk ? C_SOFT : C_INK, LEFT, TITLE); if (lk) U.icon ("i_lock", cx + 32, cy + 40, 30), U.text (cx + 62, cy + 50, 14, fmt (tr ("Niveau %d"), p.level), C_SOFT); else U.para (cx + 62, cy + 31, 146, 12.5f, tr (p.text), C_SOFT, LEFT, true, 3);
		if (!lk && U.area (cx, cy, 214, 84)) P.paper = i, sfx ("click");
	}
	int q = A.runQty (P.run); int64_t c = A.runCost (q, P.paper), pr = (int64_t) (4 * LINES[A.line].money * (1 + .15f * (float) A.bonus) * PAPERS[P.paper].price * (e.touch == 0 ? 1.12f : 1) + .5f);
	stat (X, y + 356, 320, "i_coin", tr ("Le papier et l'encre"), num (c), A.money >= c ? C_INK : C_RED), stat (X, y + 382, 320, "pack", tr ("Prix d'un booster"), num (pr)), stat (X + 340, y + 356, 320, "i_box", tr ("Place sur les palettes"), num (std::max (0, A.palletMax () - A.palletN ())), A.palletMax () - A.palletN () < q ? C_ORANGE : C_INK), stat (X + 340, y + 382, 320, "i_clock", tr ("Boosters vendus par jour"), num ((int64_t) A.dayDemand ()));
	if (A.palletMax () - A.palletN () < q) U.fit (X, y + 410, 13.5f, w, tr ("Les palettes ne prendront pas tout d'un coup : l'ensacheuse attendra que ça se vende."), C_ORANGE);
	else U.fit (X, y + 410, 13.5f, w, tr ("La sortie a lieu dès que le premier tiers est en cartons : faites avancer les piles, la foule attend."), C_SOFT);
	if (U.button (x, g_y + 510, 200, 50, tr ("Retour"), C_SLATE, true, nullptr, 17)) { P.page = 0, P.panelT = P.t - 9; return; }
	if (U.button (x + 560, g_y + 510, 392, 50, fmt (tr ("Lancer la presse : %s"), num (c).c_str ()), C_GREEN, A.money >= c, "i_print", 20)) { if (A.print (P.run, P.paper)) { P.close (), sfx ("press"), toast (tr ("La presse démarre. Feuilles, cartes, sachets… et la sortie."), "press_a"); lookTo (W.at ({ 24.5f, 9 }), 6); } else fail (); }
	if (A.money < c && P.run > 0) U.text (x + 552, g_y + 542, 14, tr ("Un tirage plus petit ?"), C_ORANGE, RIGHT);
}

static void outP ()
{
	if (P.arg < 0 || (size_t) P.arg >= A.exts.size ()) { P.close (); return; }
	const Ext &g = A.exts[(size_t) P.arg]; const ThemeDef &T = THEMES[g.theme];
	if (!frame (tr ("C'est sorti !"), "i_star", 860, 540, C_PINK, false)) return;
	float t = (float) (P.t - P.panelT), x = g_x + 24, y = g_y + 42;
	U.rect (x, y, 270, 400, 18, mix (T.col, 0xffffff, .55f), 1, mix (T.col2, 0xffffff, .25f)), packPic (x + 135, y + 176, 310, g.theme);
	U.fit (x + 135, y + 356, 23, 250, g.name, 0xffffff, CENTER, TITLE, 1, C_NIGHT, 2.2f), U.fit (x + 135, y + 380, 13, 250, dirText (g), 0xffffff, CENTER, BODY, 1, C_NIGHT, 1.4f);
	static const struct { const char *n, *m; int v; } WHO[3] = { { "« Pioche », le magazine", "man_d", 1 }, { "Inès", "ines", 0 }, { "La file d'attente", "girl_c", 2 } };
	static const char *R[5][3][2] = {
		{ { "« Les cartes sont rectangulaires. »", "« Le sachet s'ouvre facilement. »" }, { "« Mes abonnés m'ont demandé si j'allais bien. »", "« J'ai filmé le chat, finalement. »" }, { "« On a confondu avec le ticket de caisse. »", "« J'en ai pris un. Par gentillesse. »" } },
		{ { "« Des idées, mal rangées. »", "« Il y a une bonne carte. Cherchez-la. »" }, { "« J'ai souri. Une fois. »", "« Pas mal, si on plisse les yeux. »" }, { "« Je les prends pour le dessin du dragon. Il n'y a pas de dragon. »", "« Ça ira très bien dans le tiroir des autres. »" } },
		{ { "« Honnête, vif, bien plié. »", "« On joue, on rejoue, on oublie l'heure. »" }, { "« Vous avez bien fait de vous abonner ! »", "« J'en ai ouvert huit pendant la vidéo. »" }, { "« Un pour moi. Et un pour quand je l'aurai fini. »", "« Mon frère a déjà la vedette. Je boude. »" } },
		{ { "« Une extension dont on retient le nom. »", "« On en redemande, et on en rêve. »" }, { "« J'AI CRIÉ. Les voisins aussi. »", "« Cent mille vues, et je n'ai montré que le sachet. »" }, { "« On est là depuis six heures. Il en est huit. »", "« J'ai fait un échange. Je suis RICHE. »" } },
		{ { "« Il y a un avant et un après. »", "« Chef-d'œuvre. Nous pesons nos mots. Et les boosters. »" }, { "« J'ai pleuré. En direct. »", "« Je ne vends plus la mienne. Même contre la maison. »" }, { "« La file fait le tour du pâté de maisons et se rejoint. »", "« Un monsieur a demandé la presse en mariage. »" } } };
	int k = g.score >= 88 ? 4 : g.score >= 74 ? 3 : g.score >= 58 ? 2 : g.score >= 42 ? 1 : 0; float X = x + 292, w = 520;
	for (int i = 0; i < 3; i++) {
		float a = clampf ((t - .5f - (float) i * .65f) * 4, 0, 1), Y = y + (float) i * 78; if (a <= 0) continue;
		int s = std::clamp (g.score + (int) (hashf (P.arg, i, 5) * 14) - 7, 5, 100);
		U.rect (X + (1 - a) * 40, Y, w, 70, 14, 0xffffff, a), personPic (WHO[i].m, WHO[i].v, X + 34 + (1 - a) * 40, Y + 35, 62);
		U.text (X + 70 + (1 - a) * 40, Y + 26, 14, tr (WHO[i].n), C_SOFT, LEFT, TITLE, a), U.fit (X + 70 + (1 - a) * 40, Y + 51, 16, w - 150, tr (R[k][i][(int) (hashf (P.arg, i, 9) * 2)]), C_INK, LEFT, BODY, a), U.text (X + w - 14 + (1 - a) * 40, Y + 45, 27, note (s), scoreCol (s), RIGHT, TITLE, a);
	}
	float a = clampf ((t - 2.6f) * 3, 0, 1);
	static int drum; if (a > 0 && drum != P.arg + 1) { drum = P.arg + 1; sfx (g.score >= 74 ? "fanfare" : g.score >= 48 ? "item" : "no"); if (g.score >= 78) confetti (200); }
	if (a > 0) {
		float z = U.pop (t - 2.6f);
		U.pie (X + 70, y + 318, 64 * z, 1, scoreCol (g.score)), U.pie (X + 70, y + 318, 56 * z, 1, 0xffffff), U.text (X + 70, y + 334, 44 * z, note (g.score), scoreCol (g.score), CENTER, TITLE);
		static const char *V[4] = { "un drôle de mariage", "un accord moyen", "un bon accord", "une évidence" }; int m = MATCH[g.theme][g.intent];
		U.fit (X + 152, y + 276, 16, w - 160, fmt ("%s + %s : %s", tr (THEMES[g.theme].name), tr (INTENTS[g.intent].name), tr (V[m])), m > 1 ? 0x2b8a36 : C_SOFT, LEFT, TITLE);
		para_ (X + 152, y + 288, w - 160, 90, 15, tr (g.score >= 74 ? "On en parlera longtemps, et elle se vendra longtemps. Gardez du papier de côté pour un retirage." : g.score >= 50 ? "Elle fera de belles journées, puis on demandera la suivante. L'équipe est déjà en train de gribouiller." : "Personne n'est parfait, et les cartons partiront quand même. L'équipe a appris beaucoup. Surtout quoi éviter."), C_SOFT);
	}
	if (U.button (g_x + 330, g_y + 468, 260, 50, tr ("Voir la file"), C_GREEN, a > 0, "i_people", 19) || (P.enter && a > 0)) { P.close (), lookTo (W.at ({ DOOR + 2, 19 }), 5.5f); return; }
	if (U.button (g_x + 606, g_y + 468, 200, 50, tr ("Continuer"), C_BLUE, a > 0, nullptr, 18)) P.close ();
}

// --- l'album : les extensions et leurs cartes, les habitués -----------------------------------------------------------

static void albumP ()
{
	if (!frame (tr ("L'album"), "i_album", 1080, 620, C_PURPLE)) return;
	for (int i = 0; i < 2; i++) if (U.button (g_x + 24 + (float) i * 156, g_y + 34, 148, 32, tr (i ? "Les habitués" : "Les extensions"), P.page == i ? C_PURPLE : C_GREY, true, nullptr, 15)) P.page = i;
	float x = g_x + 24, y = g_y + 78;
	if (P.page == 1) {
		for (int i = 0; i < NREGS; i++) {
			const RegDef &r = REGS[i]; const Reg &s = A.regs[i]; float X = x + (float) (i % 2) * 520, Y = y + (float) (i / 2) * 104;
			U.rect (X, Y, 510, 96, 15, s.visits ? 0xffffff : 0xdde3ee), U.icon (G.model (r.model), X + 48, Y + 47, 92, r.variant, s.visits ? 1 : .35f, !s.visits, .35f, 1);
			if (!s.visits) { U.text (X + 100, Y + 54, 16, tr ("Pas encore croisé"), C_SOFT); continue; }
			int k = s.visits >= 16 ? 3 : s.visits >= 9 ? 2 : s.visits >= 4 ? 1 : 0; static const int NX[4] = { 4, 9, 16, 16 };
			U.text (X + 100, Y + 28, 18, tr (r.name), C_INK, LEFT, TITLE), U.text (X + 494, Y + 28, 13, fmt (tr ("%d visites"), s.visits) + (s.wins ? fmt (tr (" · tournois gagnés : %d"), s.wins) : ""), C_SOFT, RIGHT);
			para_ (X + 100, Y + 34, 390, 36, 15, tr (r.line[k]), C_INK); if (k < 3) U.bar (X + 100, Y + 78, 120, 8, (float) s.visits / (float) NX[k], C_GOLD); else U.icon ("i_heart", X + 110, Y + 80, 22);
		}
		return;
	}
	int n = (int) A.exts.size (); if (P.album < 0 || P.album >= n) P.album = n - 1;
	float lh = 520, so = U.scroll (330, x, y, 318, lh, (float) n * 78);
	U.clip (x, y, 318, lh);
	for (int j = 0; j < n; j++) {
		int i = n - 1 - j; const Ext &e = A.exts[(size_t) i]; float Y = y + 2 + (float) j * 78 - so; if (Y > y + lh || Y < y - 80) continue;
		bool on = P.album == i, o = U.hot (x, Y, 306, 72);
		U.rect (x, Y, 306, 72, 14, on ? 0xe9e0ff : o ? 0xf4efff : 0xffffff); if (on) U.border (x, Y, 306, 72, 14, 2.5f, C_PURPLE);
		packPic (x + 32, Y + 36, 74, e.theme), U.fit (x + 66, Y + 30, 16, 180, e.name, C_INK, LEFT, TITLE), U.fit (x + 66, Y + 50, 13, 176, e.out ? fmt (tr ("Jour %d · %s vendus"), e.day, num (e.sold).c_str ()) : std::string (tr ("Sous presse")), C_SOFT);
		if (e.out) U.text (x + 292, Y + 44, 22, note (e.score), scoreCol (e.score), RIGHT, TITLE);
		if (U.area (x, Y, 306, 72)) P.album = i, sfx ("click");
	}
	U.unclip ();
	const Ext &e = A.exts[(size_t) P.album]; const ThemeDef &T = THEMES[e.theme]; float X = x + 334, w = 698;
	U.rect (X, y, w, 306, 18, mix (T.col, 0xffffff, .55f), 1, mix (T.col2, 0xffffff, .25f));
	U.fit (X + 20, y + 32, 23, w - 260, e.name, 0xffffff, LEFT, TITLE, 1, C_NIGHT, 2.2f), U.fit (X + w - 18, y + 30, 14, 230, dirText (e), 0xffffff, RIGHT, BODY, 1, C_NIGHT, 1.4f);
	size_t c = e.cards.size (); float gap = 12, cw = std::min (158.0f, (w - 40 - gap * (float) (c - 1)) / (float) std::max<size_t> (1, c)), tw = (float) c * cw + (float) (c - 1) * gap;
	for (size_t i = 0; i < c; i++) {
		float cx = X + w / 2 - tw / 2 + (float) i * (cw + gap), cy = y + 172 - cw * .70f; cardPic (cx, cy, cw, e.theme, e.cards[i], false, 1, e.out);
		if (U.hot (cx, cy, cw, cw * 1.4f)) U.tip = fmt (tr ("%s\n%s\nForce : %d sur 10 · Renommée : %d sur 10"), e.cards[i].name.c_str (), tr (CARDSTATES[e.cards[i].state]), (int) (e.cards[i].str * 10 + .5f), std::min (10, (int) (e.cards[i].fame * 10 + .5f)));
	}
	float Y = y + 318;
	U.rect (X, Y, 430, 202, 15, 0xffffff), U.text (X + 16, Y + 24, 15, tr ("Son histoire"), C_INK, LEFT, TITLE);
	float hh = 0; for (auto &s : e.log) hh += U.para (0, 0, 392, 13.5f, s, 0, LEFT, false) + 7;
	float sc = U.scroll (340 + P.album, X, Y + 32, 430, 162, hh); U.clip (X, Y + 32, 430, 162); float ly = Y + 34 - sc; for (size_t i = e.log.size (); i-- > 0;) ly += U.para (X + 16, ly, 392, 13.5f, e.log[i], C_SOFT) + 7; U.unclip ();
	float sx = X + 446, sw = w - 446;
	stat (sx, Y + 18, sw, "pack", tr ("Vendus"), num (e.sold)), stat (sx, Y + 42, sw, "i_box", tr ("En cartons"), num (e.stock), e.stock ? C_INK : C_RED), stat (sx, Y + 66, sw, "i_coin", tr ("Rapporté"), num (e.earned)), stat (sx, Y + 90, sw, "i_heart", tr ("Envie du public"), fmt ("%d %%", (int) (A.interest (e) * 100)));
	if (U.button (sx, Y + 108, sw, 40, tr ("Retirer"), C_TEAL, e.out, "i_print", 16)) { P.open (PN_PRESS); return; }
	if (U.button (sx, Y + 156, sw, 40, tr ("Imaginer la suite"), C_PINK, e.out && A.proj.phase == PH_NONE, "i_bulb", 16)) { P.parent = P.album, P.theme = e.theme, P.intent = e.intent, P.extName.clear (), P.open (PN_EXT); return; }
}

// --- l'imprimerie : le carnet, les retirages, les commandes -----------------------------------------------------------

static void pressP ()
{
	if (!frame (tr ("Imprimerie et commandes"), "i_print", 1060, 610, C_SLATE)) return;
	float x = g_x + 24, y = g_y + 44;
	U.text (x, y + 12, 17, tr ("Le carnet de la presse"), C_INK, LEFT, TITLE);
	if (A.jobs.empty ()) U.rect (x, y + 22, 500, 60, 14, 0xffffff), U.fit (x + 250, y + 57, 14.5f, 470, tr ("Rien sous presse. Le chat dort sur la presse encore tiède."), C_SOFT, CENTER);
	for (size_t i = 0; i < A.jobs.size () && i < 3; i++) {
		const Job &j = A.jobs[i]; float Y = y + 22 + (float) i * 58; U.rect (x, Y, 500, 52, 14, 0xffffff);
		if (j.kind == 2) U.icon ("sheets", x + 28, Y + 26, 44); else packPic (x + 28, Y + 26, 50, A.exts[(size_t) j.ext].theme);
		U.fit (x + 56, Y + 22, 15, 250, j.kind == 2 ? std::string (tr ("Affiches et cartes de visite")) : A.exts[(size_t) j.ext].name, C_INK, LEFT, TITLE), U.text (x + 56, Y + 41, 12.5f, tr (j.kind == 0 ? "La sortie" : j.kind == 1 ? "Un retirage" : "Travail pour un client"), C_SOFT);
		U.bar (x + 320, Y + 18, 164, 16, (float) j.done / (float) std::max (1, j.qty), C_TEAL), U.text (x + 402, Y + 31, 12, fmt ("%s / %s", num (j.done).c_str (), num (j.qty).c_str ()), C_INK, CENTER, TITLE);
	}
	if (A.jobs.size () > 3) U.text (x + 500, y + 12, 13.5f, fmt (tr ("et %d de plus"), (int) A.jobs.size () - 3), C_SOFT, RIGHT);
	y += 204;
	int sN = A.palletN (), sM = A.palletMax ();
	U.text (x, y + 12, 17, tr ("En cartons"), C_INK, LEFT, TITLE), U.bar (x + 120, y - 1, 200, 16, (float) sN / (float) std::max (1, sM), sN >= sM ? C_RED : C_TEAL), U.text (x + 220, y + 12, 12, fmt ("%s / %s", num (sN).c_str (), num (sM).c_str ()), C_INK, CENTER, TITLE);
	for (int i = 0; i < 3; i++) { static const char *N[3] = { "Prudent", "Normal", "Énorme" }; if (U.button (x + 330 + (float) i * 58, y - 5, 54, 24, tr (N[i]), P.run == i ? C_TEAL : C_GREY, true, nullptr, 11.5f)) P.run = i; }
	std::vector<int> v; for (int i = 0; i < (int) A.exts.size (); i++) if (A.exts[(size_t) i].out) v.push_back (i);
	std::stable_sort (v.begin (), v.end (), [] (int a, int b) { return A.interest (A.exts[(size_t) a]) > A.interest (A.exts[(size_t) b]); });
	float lh = 306, so = U.scroll (350, x, y + 24, 512, lh, (float) v.size () * 62); int q = A.runQty (P.run);
	U.clip (x, y + 24, 512, lh);
	for (size_t j = 0; j < v.size (); j++) {
		const Ext &e = A.exts[(size_t) v[j]]; float Y = y + 26 + (float) j * 62 - so; if (Y > y + 24 + lh || Y < y - 40) continue; int job = A.extJob (v[j]); float in = A.interest (e);
		U.rect (x, Y, 500, 56, 14, 0xffffff), packPic (x + 28, Y + 28, 54, e.theme), U.fit (x + 58, Y + 24, 15, 190, e.name, C_INK, LEFT, TITLE);
		U.icon ("i_heart", x + 66, Y + 40, 18), U.bar (x + 78, Y + 36, 90, 9, std::min (1.0f, in / 1.6f), in > .8f ? C_GREEN : in > .4f ? C_GOLD : C_GREY); if (U.hot (x + 58, Y + 30, 120, 22)) U.tip = tr ("L'envie du public. Une vieille extension se vend encore, mais doucement.");
		U.text (x + 320, Y + 34, 16, num (e.stock), e.stock ? C_INK : C_RED, RIGHT, TITLE), U.icon ("i_box", x + 338, Y + 28, 26); if (job) U.text (x + 178, Y + 45, 12, fmt (tr ("+ %s sous presse"), num (job).c_str ()), C_TEAL);
		int64_t c = A.runCost (q, e.paper); if (U.button (x + 358, Y + 10, 132, 36, num (q), C_TEAL, A.money >= c, "i_print", 15)) { if (A.reprint (v[j], P.run)) sfx ("press"); else fail (); } if (U.hot (x + 358, Y + 10, 132, 36)) U.tip = fmt (tr ("Retirer %s boosters pour %s"), num (q).c_str (), num (c).c_str ());
	}
	U.unclip ();
	// les commandes
	float X = g_x + 548, w = 488; y = g_y + 44;
	U.text (X, y + 12, 17, tr ("Les autres magasins appellent"), C_INK, LEFT, TITLE);
	if (A.orders.empty ()) U.rect (X, y + 22, w, 90, 14, 0xffffff), U.para (X + 24, y + 44, w - 48, 14.5f, A.level < 4 ? fmt (tr ("Le téléphone sonnera à partir du niveau %d."), 4) : std::string (tr ("Le téléphone est calme. De nouvelles demandes arrivent le matin.")), C_SOFT, CENTER);
	for (size_t i = 0; i < A.orders.size () && i < 6; i++) {
		const Order &o = A.orders[i]; float Y = y + 22 + (float) i * 84; U.rect (X, Y, w, 78, 14, o.state ? 0xe4f6f4 : 0xffffff), U.icon (o.kind ? "sheets" : "carton", X + 40, Y + 40, 62, o.kind ? 0 : 1);
		U.fit (X + 80, Y + 27, 16, 230, CLIENTS[o.client], C_INK, LEFT, TITLE), U.fit (X + 80, Y + 47, 14, 236, o.kind ? fmt (tr ("%s feuilles à imprimer"), num (o.n).c_str ()) : fmt (tr ("%s boosters en cartons"), num (o.n).c_str ()), C_SOFT);
		int l = o.due - A.day; U.text (X + 80, Y + 66, 13, l <= 0 ? std::string (tr ("Dernier jour")) : fmt (tr ("Encore %d jours"), l), l <= 0 ? C_RED : C_SOFT), cost (X + 330, Y + 28, "i_coin", o.pay, true, 16);
		if (o.state) { bool ok = A.canShip (o); if (U.button (X + 330, Y + 38, 146, 32, tr (A.truck >= 0 ? "En route…" : "Charger"), C_GREEN, ok && A.truck < 0, "i_van", 15)) { if (!A.ship ((int) i)) fail (); else { P.close (); lookTo (W.at ({ 28, 11 }), 7); } return; } if (!ok && U.hot (X + 330, Y + 38, 146, 32)) U.tip = fmt (tr ("Il manque %s boosters sur les palettes"), num (o.n - sN).c_str ()); }
		else if (U.button (X + 330, Y + 38, 146, 32, tr ("Accepter"), C_BLUE, true, nullptr, 15)) { if (!A.accept ((int) i)) fail (); else sfx ("item"); return; }
	}
	U.para (X, g_y + 562, w, 13, tr ("Le camion prend d'abord vos invendus. Un coursier le charge tout seul. Une commande en retard coûte un peu de confiance."), C_SOFT);
}

// --- la vie des cartes ------------------------------------------------------------------------------------------------

static Card g_told; static int g_toldTheme = -1; static int g_toldWho = 0;
static void newsP ()
{
	if (A.news.story < 0) { P.close (); return; }
	const Story &s = STORIES[A.news.story]; Card *k = A.newsCard (); const PersonDef &W_ = PEOPLE[s.who];
	if (!frame (tr (s.when == N_MISPRINT ? "Un petit souci à l'imprimerie" : "On en parle"), "i_news", 780, 420, s.when == N_MISPRINT ? C_ORANGE : C_PINK)) return;
	float w = k ? 340 : 510;
	personPic (W_.model, W_.variant, g_x + 110, g_y + 150, 210), U.text (g_x + 224, g_y + 62, 18, tr (W_.name), C_PINK, LEFT, TITLE), U.text (g_x + 234 + U.width (tr (W_.name), 18, TITLE), g_y + 62, 14, tr (W_.role), C_SOFT);
	para_ (g_x + 224, g_y + 78, w, 170, 19, k ? fmt (tr (s.text), k->name.c_str ()) : std::string (tr (s.text)), C_INK);
	if (k) { int th = A.exts[(size_t) A.news.ext].theme; Card c = *k; if (s.when == N_MISPRINT) c.state = C_MISPRINT; cardPic (g_x + 588, g_y + 38, 160, th, c), U.fit (g_x + 668, g_y + 284, 13, 180, A.exts[(size_t) A.news.ext].name, C_SOFT, CENTER); }
	for (int i = 0; i < 2; i++) {
		const Answer &a = s.a[i]; float x = g_x + 24 + (float) i * 370, y = g_y + 304; std::string e; auto ad = [&] (const char *t) { e += (e.empty () ? "" : " · ") + std::string (tr (t)); };
		int64_t in = A.hist.empty () ? 150 : std::max<int64_t> (150, A.hist.back ().in ());
		if (a.rep >= .02f) ad ("on vous aime"); if (a.rep <= -.02f) ad ("on râle un peu"); if (a.fame >= .15f) ad ("elle devient célèbre"); if (a.buzz >= .05f) ad ("ça se vend"); if (a.ideas) ad ("des idées"); if (a.money) e += (e.empty () ? "" : " · ") + signedNum (in * a.money / 100);
		U.fit (x + 181, y + 76, 13.5f, 356, e.empty () ? std::string (tr ("sans conséquence, sans doute")) : e, C_SOFT, CENTER);
		if (U.button (x, y, 362, 52, tr (a.text), i ? C_BLUE : C_GREEN, true, nullptr, 17)) {
			g_toldTheme = k ? A.exts[(size_t) A.news.ext].theme : -1, g_toldWho = s.who; int ne = A.news.ext, nc = A.news.card; std::string r = tr (a.result);
			A.tell (i); if (g_toldTheme >= 0) g_told = A.exts[(size_t) ne].cards[(size_t) nc];
			P.open (PN_TOLD), P.args = r, sfx ("item"); return;
		}
	}
}
static void toldP ()
{
	const PersonDef &W_ = PEOPLE[g_toldWho]; bool c = g_toldTheme >= 0;
	if (!frame (tr ("Et alors…"), "i_news", c ? 600 : 520, 330, C_PINK)) return;
	if (c) cardPic (g_x + 30, g_y + 36, 170, g_toldTheme, g_told, false, 1, true); else personPic (W_.model, W_.variant, g_x + 100, g_y + 140, 180);
	float X = g_x + (c ? 230 : 200), w = c ? 340 : 290;
	para_ (X, g_y + 60, w, 150, 20, P.args, C_INK);
	if (U.button (X, g_y + 256, 200, 46, tr ("Très bien"), C_GREEN, true, nullptr, 17) || P.enter) P.close ();
}

// --- les événements ---------------------------------------------------------------------------------------------------

static void eventsP ()
{
	if (!frame (tr ("Événements"), "i_event", 900, 610, C_PINK)) return;
	int n = 0;
	for (int e = 1; e < NEVENTS; e++) if (EVENTS[e].launched) {
		const EventDef &q = EVENTS[e]; std::string y_; bool ok = A.canLaunch (e, &y_), lk = A.level < q.level || A.star < q.star;
		float y = g_y + 44 + (float) n++ * 74;
		U.rect (g_x + 22, y, 856, 68, 16, lk ? 0xdde3ee : 0xffffff), U.icon (q.icon, g_x + 70, y + 33, 68, 0, 1, lk);
		U.text (g_x + 124, y + 27, 18, tr (q.name), lk ? C_SOFT : C_INK, LEFT, TITLE), para_ (g_x + 124, y + 32, 530, 34, 13.5f, tr (q.text), C_SOFT);
		if (lk) { U.icon ("i_lock", g_x + 678, y + 33, 30), U.text (g_x + 700, y + 38, 15, y_, C_SOFT, LEFT, TITLE); continue; }
		if (U.button (g_x + 680, y + 8, 180, 36, num (A.eventCost (e)), C_PINK, ok, "i_coin", 17)) { if (A.launch (e)) P.close (); else fail (); return; }
		if (!ok) U.fit (g_x + 770, y + 60, 12.5f, 210, y_, C_RED, CENTER); else U.text (g_x + 770, y + 60, 12.5f, dur (q.dur), C_SOFT, CENTER);
	}
	static const char *F[3] = { "Amical", "Classique", "Gros lots" }, *FT[3] = { "Peu de frais, beaucoup de rires", "Des inscriptions, un tableau, une coupe", "Des lots, de la tension, plus de confiance" };
	U.text (g_x + 40, g_y + 580, 15, tr ("La formule des tournois"), C_INK, LEFT, TITLE);
	for (int i = 0; i < 3; i++) { if (U.button (g_x + 260 + (float) i * 128, g_y + 560, 120, 32, tr (F[i]), A.fmt_ == i ? C_PINK : C_GREY, true, nullptr, 14)) A.fmt_ = i; if (U.hot (g_x + 260 + (float) i * 128, g_y + 560, 120, 32)) U.tip = tr (FT[i]); }
	U.fit (g_x + 664, g_y + 580, 13, 214, tr ("Le bon moment : vers 17 h, tables pleines."), C_SOFT);
}

// --- l'étoile, les quêtes ---------------------------------------------------------------------------------------------

static void goalRow (float x, float y, float w, const Goal &g, int64_t v)
{
	bool ok = v >= g.n;
	U.rect (x, y, w, 46, 13, ok ? 0xdff5e1 : 0xffffff), U.icon (ok ? "i_check" : "i_star", x + 26, y + 23, ok ? 32 : 28, 0, ok ? 1 : .5f, !ok);
	U.fit (x + 50, y + 29, 16, w - 200, tr (g.text), C_INK);
	bool r = g.stat == S_RATING, b = g.stat == S_BESTEXT; auto f = [&] (int64_t n) { return r || b ? note ((int) n) : num (n); };
	U.bar (x + w - 138, y + 16, 124, 15, (float) v / (float) std::max<int64_t> (1, g.n), ok ? C_GREEN : C_GOLD), U.text (x + w - 76, y + 28, 12, f (std::min (v, g.n)) + " / " + f (g.n), C_INK, CENTER, TITLE);
}
static void starP ()
{
	if (A.star >= 5) {
		if (!frame (tr ("La légende"), "i_star", 640, 330, 0xd9a514)) return;
		stars (U.w / 2 - 110, g_y + 84, 60, 5, 5);
		U.para (g_x + 40, g_y + 130, 560, 17, tr ("Cinq étoiles. Il n'y en a pas de sixième, on a demandé. Vous pouvez continuer ici, ou lancer une nouvelle gamme ailleurs, avec un nom qui vous précède."), C_INK, CENTER);
		if (U.button (g_x + 190, g_y + 256, 260, 46, tr ("Une nouvelle gamme"), C_PURPLE, true, "i_album", 18)) P.open (PN_LINE);
		return;
	}
	const StarDef &s = STARS[A.star];
	if (!frame (tr (s.name), "i_star", 700, 480, 0xd9a514)) return;
	stars (U.w / 2 - 74, g_y + 62, 40, A.star, 5);
	U.text (U.w / 2, g_y + 104, 16, tr (s.text), C_SOFT, CENTER);
	U.text (g_x + 30, g_y + 134, 15, fmt (tr ("Trois objectifs sur cinq, et le niveau %d"), A.starLevel ()), C_INK, LEFT, TITLE), U.text (g_x + 670, g_y + 134, 15, fmt (tr ("Niveau %d"), A.level), A.level >= A.starLevel () ? 0x2b8a36 : C_RED, RIGHT, TITLE);
	for (int i = 0; i < 5; i++) goalRow (g_x + 28, g_y + 146 + (float) i * 52, 644, s.g[i], A.value (s.g[i]));
	if (U.button (g_x + 220, g_y + 416, 260, 46, tr ("Décrocher l'étoile"), C_GREEN, A.starReady (), "i_star", 18)) { P.close (); A.nextStar (); }
}
static void questP ()
{
	if (P.arg < 0 || (size_t) P.arg >= A.quests.size ()) { P.close (); return; }
	const QRun &q = A.quests[(size_t) P.arg]; const QuestDef &Q = QUESTS[q.q]; const PersonDef &W_ = PEOPLE[Q.who];
	int n = 0; for (auto &g : Q.g) n += g.text != nullptr;
	if (!frame (tr (Q.title), nullptr, 720, 290 + (float) n * 52, C_BLUE)) return;
	personPic (W_.model, W_.variant, g_x + 104, g_y + 124, 200);
	U.text (g_x + 214, g_y + 60, 18, tr (W_.name), C_BLUE, LEFT, TITLE), U.text (g_x + 224 + U.width (tr (W_.name), 18, TITLE), g_y + 60, 14, tr (W_.role), C_SOFT);
	bool rd = A.questReady (q);
	para_ (g_x + 214, g_y + 72, 480, 130, 17, tr (rd ? Q.thanks : Q.text), C_INK);
	for (int k = 0, j = 0; k < 3; k++) if (Q.g[k].text) goalRow (g_x + 28, g_y + 212 + (float) j++ * 52, 664, Q.g[k], A.value (Q.g[k], &q, k));
	float y = g_y + 224 + (float) n * 52, x = g_x + 30;
	U.text (x, y + 30, 15, tr ("Récompense"), C_SOFT), x += U.width (tr ("Récompense"), 15) + 12, cost (x, y + 30, "i_coin", Q.coins, true, 16), x += costW (Q.coins, 16) + 8, cost (x, y + 30, "i_star", Q.xp, true, 16), x += costW (Q.xp, 16) + 8; if (Q.ideas) cost (x, y + 30, "i_ideas", Q.ideas, true, 16);
	if (U.button (g_x + 500, y + 4, 192, 42, tr (rd ? "Merci !" : "J'y vais"), rd ? C_GREEN : C_BLUE, true, nullptr, 17) || P.enter) { int a = P.arg; P.close (); if (rd) A.claim (a), confetti (50); }
}

// --- le bilan ---------------------------------------------------------------------------------------------------------

static const uint32_t GC[3] = { 0x7a5cf0, 0x3fae5a, 0xff9a3c };	// magasin, salle, commandes
static void graph (float x, float y, float w, float h)
{
	static const char *N[3] = { "Magasin", "Salle de jeu", "Commandes" };
	U.rect (x, y, w, h, 16, 0xffffff);
	U.text (x + 18, y + 26, 15, tr ("Recettes des derniers jours"), C_INK, LEFT, TITLE);
	float lx = x + w - 14; for (int k = 2; k >= 0; k--) lx -= U.width (tr (N[k]), 13), U.text (lx, y + 25, 13, tr (N[k]), C_SOFT), U.pie (lx - 9, y + 20, 5, 1, GC[k]), lx -= 28;
	size_t n = std::min<size_t> (A.hist.size (), 14);
	if (!n) { U.text (x + w / 2, y + h / 2 + 10, 15, tr ("Le premier bilan arrive ce soir."), C_SOFT, CENTER); return; }
	int64_t mx = 1; for (size_t i = A.hist.size () - n; i < A.hist.size (); i++) mx = std::max (mx, A.hist[i].in ());
	float bw = std::min (54.0f, (w - 50) / (float) n), H_ = h - 84, by = y + h - 28;
	for (int k = 1; k <= 3; k++) { float gy = by - H_ * (float) k / 3; U.line (x + 18, gy, x + w - 18, gy, 1, C_LINE); }
	U.text (x + 20, by - H_ - 5, 11.5f, num (mx), C_SOFT);
	for (size_t i = 0; i < n; i++) {
		const DaySum &d = A.hist[A.hist.size () - n + i]; float X = x + 24 + (float) i * bw, yy = by; bool o = U.hot (X, y + 34, bw - 6, h - 40);
		const int64_t v[3] = { d.shop, d.play, d.trade };
		for (int k = 0; k < 3; k++) { float a = H_ * (float) v[k] / (float) mx; if (a > 1) U.rect (X, yy - a, bw - 8, a, 4, o ? mix (GC[k], 0xffffff, .25f) : GC[k]), yy -= a + 1.5f; }
		U.text (X + (bw - 8) / 2, by + 16, 11.5f, fmt ("%d", d.day), (d.day - 1) % 7 > 4 ? C_PINK : C_SOFT, CENTER);
		if (o) U.tip = fmt (tr ("%s, jour %d\nMagasin %s, salle %s, commandes %s\nRésultat %s\n%d clients, %d boosters"), tr (DAYS[(d.day - 1) % 7]), d.day, num (d.shop).c_str (), num (d.play).c_str (), num (d.trade).c_str (), signedNum (d.net ()).c_str (), d.guests, d.boost);
	}
}
static void statsP ()
{
	if (!frame (tr ("Bilan et prix"), "i_stats", 960, 590, C_BLUE)) return;
	graph (g_x + 22, g_y + 40, 560, 270);
	float x = g_x + 600, y = g_y + 40;
	static const char *PN[3] = { "Boosters", "Kits, accessoires, vitrines", "Tables et buvette" }, *PT[3] = { "Doux : on en prend un de plus. Élevé : on le repose, parfois.", "Doux : on remplit le panier. Élevé : on compare avec Cartamax.", "Doux : ils jouent plus et sortent contents. Élevé : l'inverse, mais ça rapporte tout de suite." };
	U.rect (x, y, 338, 214, 16, 0xffffff), U.text (x + 16, y + 26, 15, tr ("Les prix"), C_INK, LEFT, TITLE);
	for (int i = 0; i < 3; i++) U.text (x + 38, y + 48 + (float) i * 58, 13.5f, tr (PN[i]), C_SOFT), notch (x + 38, y + 54 + (float) i * 58, A.price[i], PT[i]);
	y += 224;
	U.rect (x, y, 338, 144, 16, 0xffffff); personPic ("victor", 0, x + 46, y + 56, 84);
	U.text (x + 96, y + 28, 15, tr ("La semaine contre Cartamax"), C_INK, LEFT, TITLE);
	int64_t m = std::max<int64_t> (1, std::max (A.weekG, A.rivalG));
	U.text (x + 96, y + 52, 13, tr ("Vous"), C_SOFT), U.bar (x + 170, y + 42, 100, 13, (float) A.weekG / (float) m, C_GREEN), U.text (x + 324, y + 53, 14, num (A.weekG), C_INK, RIGHT, TITLE);
	U.text (x + 96, y + 76, 13, "Cartamax", C_SOFT), U.bar (x + 170, y + 66, 100, 13, (float) A.rivalG / (float) m, C_RED), U.text (x + 324, y + 77, 14, num (A.rivalG), C_INK, RIGHT, TITLE);
	U.para (x + 18, y + 90, 304, 13, fmt (tr ("Le plus de boosters vendus avant dimanche soir gagne la semaine. Semaines gagnées : %d sur %d."), (int) A.stat[ST_WEEKS], A.weeks), C_SOFT);
	float X = g_x + 22, Y = g_y + 326;
	U.rect (X, Y, 275, 196, 16, 0xffffff), U.rect (X + 285, Y, 275, 196, 16, 0xffffff), U.rect (X + 578, Y + 92, 338, 104, 16, 0xffffff);
	int br = 0, un = 0, em = 0; int64_t pw = 0, wg = 0; for (auto &q : A.items) if (q.def >= 0) br += q.state == 1, un += !q.reach, em += q.shelf () && !q.n, pw += (int64_t) ((float) q.D ().cost * q.D ().power); for (auto &w : A.staff) wg += w.wage ();
	stat (X + 14, Y + 32, 247, "i_bolt", tr ("Courant, par jour"), num (pw)), stat (X + 14, Y + 60, 247, "i_people", tr ("Salaires, par jour"), num (wg)), stat (X + 14, Y + 88, 247, "i_box", tr ("Rayons vides"), num (em), em ? C_RED : C_INK), stat (X + 14, Y + 116, 247, "i_heart", tr ("Charme"), fmt ("%d", (int) A.beauty ())), stat (X + 14, Y + 144, 247, "i_broom", tr ("Emballages par terre"), num ((int64_t) A.trash.size ()), A.trash.size () > 8 ? C_RED : C_INK), stat (X + 14, Y + 172, 247, un ? "i_door" : "i_wrench", tr (un ? "Hors d'atteinte" : "Machines coincées"), num (un ? un : br), un || br ? C_RED : C_INK);
	X += 285;
	stat (X + 14, Y + 32, 247, "i_people", tr ("Clients en tout"), num (A.stat[ST_GUESTS])), stat (X + 14, Y + 60, 247, "i_happy", tr ("Repartis ravis"), num (A.stat[ST_HAPPY])), stat (X + 14, Y + 88, 247, "pack", tr ("Boosters vendus"), num (A.stat[ST_BOOST])), stat (X + 14, Y + 116, 247, "table_a", tr ("Parties jouées"), num (A.stat[ST_GAMES])), stat (X + 14, Y + 144, 247, "i_coin", tr ("Gagné en tout"), num (A.stat[ST_EARNED])), stat (X + 14, Y + 172, 247, "i_clock", tr ("Temps de jeu"), dur (A.played));
	X += 293; Y += 92;
	U.text (X + 16, Y + 24, 15, tr ("Ce qui se vend"), C_INK, LEFT, TITLE);
	std::vector<int> v; for (int i = 0; i < (int) A.exts.size (); i++) if (A.exts[(size_t) i].out) v.push_back (i); std::stable_sort (v.begin (), v.end (), [] (int a, int b) { return A.interest (A.exts[(size_t) a]) > A.interest (A.exts[(size_t) b]); });
	for (size_t i = 0; i < v.size () && i < 3; i++) { const Ext &e = A.exts[(size_t) v[i]]; float yy = Y + 46 + (float) i * 24; packPic (X + 28, yy - 5, 28, e.theme), U.fit (X + 46, yy, 14, 170, e.name, C_SOFT), U.bar (X + 226, yy - 10, 96, 10, std::min (1.0f, A.interest (e) / 1.6f), C_PINK); }
	if (U.button (g_x + 22, g_y + 536, 200, 38, tr ("Médailles"), 0xd9a514, true, "i_trophy", 15)) P.open (PN_MEDALS);
	if (A.borrowable () > 0 && A.money < 300 * A.star) { if (U.button (g_x + 234, g_y + 536, 300, 38, tr ("Demander un coup de main"), C_PURPLE, true, "man_b", 15)) P.open (PN_LOAN); }
	if (A.loan > 0) U.text (g_x + 920, g_y + 562, 14, fmt (tr ("À rendre à Marcel : %s"), num (A.loan).c_str ()), C_PURPLE, RIGHT, TITLE);
}
static void medals ()
{
	if (!frame (tr ("Médailles"), "i_trophy", 980, 590, 0xd9a514)) return;
	for (int i = 0; i < NMEDALS; i++) {
		const MedalDef &m = MEDALS[i]; int k = A.medal[i]; int64_t v = A.value ({ m.stat, nullptr, 0, nullptr }), n = m.n[std::min (k, 2)];
		float x = g_x + 20 + (float) (i % 4) * 236, y = g_y + 38 + (float) (i / 4) * 108; static const uint32_t K[4] = { 0xc3ccdc, 0xc98a52, 0xaebcd2, 0xffc62e };
		U.rect (x, y, 228, 100, 15, 0xffffff), U.pie (x + 44, y + 48, 34, 1, K[k]), U.pie (x + 44, y + 48, 28, 1, 0xffffff, .35f), U.icon (m.icon, x + 44, y + 46, 58, 0, 1, !k);
		U.fit (x + 88, y + 28, 15, 134, tr (m.name), C_INK, LEFT, TITLE), U.fit (x + 88, y + 47, 13, 134, tr (m.text), C_SOFT);
		if (k < 3) U.bar (x + 88, y + 58, 128, 12, (float) v / (float) n, C_GOLD), U.text (x + 152, y + 86, 12, num (std::min (v, n)) + " / " + num (n), C_SOFT, CENTER, TITLE); else U.text (x + 88, y + 74, 14, tr ("Or !"), 0xb07a00, LEFT, TITLE);
	}
}

// --- les annonces -----------------------------------------------------------------------------------------------------

static std::string advice (const DaySum &d)	// un conseil : ce qui a le plus gêné
{
	int br = 0, un = 0, sh = 0, rk = 0, tb = 0, food = 0, em = 0; for (auto &q : A.items) if (q.def >= 0) br += q.state == 1, un += !q.reach, sh += q.shelf (), rk += q.D ().fam == P_BOOST, tb += q.table () && !A.shopTable (q), food += q.snack (), em += q.shelf () && !q.n;
	int l = A.latest (); int stock = A.palletN ();
	std::vector<std::string> v; auto no = [&] (bool c, const char *s) { if (c) v.push_back (tr (s)); };
	no (stock < 20 && A.jobs.empty (), "Les palettes sont vides et la presse dort. Un retirage, ou une nouvelle extension ?");
	no (d.miss > 12, "Des gens sont repartis sans booster : le présentoir était vide. Un deuxième, ou un vendeur de plus ?");
	if (d.away > 8) v.push_back (fmt (tr ("%d personnes sont reparties : c'était plein. Une pièce de plus, et elles entreront."), d.away));
	no (un, "Un meuble est hors d'atteinte : gardez une case libre devant."), no (br, "Une machine est encore coincée. Trois tapes, et elle repart.");
	no (A.proj.phase == PH_READY, "La maquette attend sur le bureau de Nadia. Elle la regarde. Elle nous regarde.");
	no (A.proj.phase == PH_NONE && A.jobs.empty () && (l < 0 || A.day - A.exts[(size_t) l].day > 2), "Les crayons sont taillés et les bureaux sont vides. On imagine une nouvelle extension ?");
	no (A.level >= 2 && !tb, "Ils jouent assis par terre. Une salle de jeu, avec des chaises, changerait tout.");
	no (tb > 2 && !food, "Une partie, ça creuse. Un distributeur près des tables ?"), no (A.trash.size () > 10, "Le sol disparaît sous les emballages. Des poubelles, et un arbitre pour les vider ?");
	no (rk < 2, "Un seul présentoir pour tout le monde… Un deuxième ferait des merveilles."), no (A.beauty () < 8, "Quelques plantes, une affiche, un beau sol : on reste plus longtemps là où c'est beau.");
	no (d.happy * 3 < d.guests, "Ils repartent un peu vite. Plus de tables, et des rayons bien garnis, ça les retiendrait."), no (A.exts.size () > 3 && stock > 400 && A.level >= 4, "Des cartons plein le fond : les autres magasins en veulent peut-être.");
	if (v.empty ()) v.push_back (tr ("Belle journée. Demain, on fait mieux."));
	return v[(size_t) (d.day % std::min<int> (2, (int) v.size ()))];
}
static void dayP ()
{
	if (!A.night || A.hist.empty ()) { P.close (); return; }
	const DaySum &d = A.hist.back ();
	if (!frame (fmt (tr ("Bilan du jour %d"), d.day), "i_clock", 760, 560, 0x3a3f8a, false)) return;
	float t = (float) (P.t - P.panelT), x = g_x + 28, y = g_y + 44;
	struct R { const char *i, *n; int64_t v; }; const R r[8] = { { "till", "Magasin", d.shop }, { "table_a", "Tables et buvette", d.play }, { "i_van", "Commandes", d.trade }, { "i_print", "Papier et encre", -d.paper }, { "i_box", "Marchandises", -d.goods }, { "i_people", "Salaires", -d.wages }, { "i_bolt", "Courant et entretien", -d.power }, { "i_card", "Atelier et divers", d.other } };
	U.rect (x, y, 390, 316, 18, 0xffffff);
	int64_t sum = 0;
	for (int i = 0; i < 8; i++) { float a = clampf ((t - .2f - (float) i * .11f) * 5, 0, 1); if (a > 0) stat (x + 18, y + 32 + (float) i * 28, 354, r[i].i, tr (r[i].n), signedNum ((int64_t) ((float) r[i].v * a)), r[i].v < 0 ? C_RED : C_INK); sum += r[i].v; }
	U.line (x + 18, y + 248, x + 372, y + 248, 2, C_LINE);
	float a = clampf ((t - 1.2f) * 4, 0, 1); U.text (x + 18, y + 290, 22, tr ("Résultat"), C_INK, LEFT, TITLE, a), U.text (x + 372, y + 292, 30 * (.7f + .3f * U.pop (t - 1.2f)), signedNum (sum), sum < 0 ? C_RED : 0x2b9a3a, RIGHT, TITLE, a);
	float X = x + 406;
	U.rect (X, y, 298, 316, 18, 0xffffff);
	const DaySum *p = A.hist.size () > 1 ? &A.hist[A.hist.size () - 2] : nullptr;
	auto cmp = [&] (int i, const char *ic, const char *n, int v, int o) { float yy = y + 32 + (float) i * 30; stat (X + 16, yy, 214, ic, tr (n), num (v)); if (p && v != o) U.text (X + 284, yy, 13, signedNum (v - o), v > o ? 0x2b9a3a : C_RED, RIGHT, TITLE); };
	cmp (0, "i_people", "Clients", d.guests, p ? p->guests : 0), cmp (1, "i_happy", "Ravis", d.happy, p ? p->happy : 0), cmp (2, "pack", "Boosters", d.boost, p ? p->boost : 0), cmp (3, "table_a", "Parties", d.games, p ? p->games : 0), cmp (4, "i_food", "Goûters", d.snacks, p ? p->snacks : 0);
	stat (X + 16, y + 182, 214, "i_boxno", tr ("Rayon vide"), num (d.miss), d.miss > 12 ? C_RED : C_INK);
	stat (X + 16, y + 212, 214, "i_heart", tr ("Confiance"), dec (d.rep, 2)); if (p) { float dr = d.rep - p->rep; U.text (X + 284, y + 212, 13, (dr < 0 ? "-" : "+") + dec (fabsf (dr), 2), dr >= 0 ? 0x2b9a3a : C_RED, RIGHT, TITLE); }
	U.line (X + 16, y + 236, X + 282, y + 236, 2, C_LINE);
	U.text (X + 16, y + 264, 13.5f, tr ("La semaine contre Cartamax"), C_SOFT), U.text (X + 282, y + 306, 14, fmt ("%s – %s", num (A.weekG).c_str (), num (A.rivalG).c_str ()), A.weekG >= A.rivalG ? 0x2b9a3a : C_INK, RIGHT, TITLE), U.bar (X + 16, y + 276, 266, 12, (float) A.weekG / (float) std::max<int64_t> (1, A.rivalG), C_GREEN);
	personPic ("host", 0, x + 44, y + 380, 96), U.rect (x + 96, y + 336, 608, 78, 16, C_CREAM), para_ (x + 114, y + 350, 574, 56, 16, advice (d), C_INK);
	if (U.button (U.w / 2 - 130, g_y + 490, 260, 48, t < 1.4f ? tr ("Passer") : tr ("Demain matin"), C_GREEN, true, "i_clock", 19) || P.enter) { if (t < 1.4f) P.panelT -= 2; else { P.close (); A.nextDay (); gameSave (); } }
}
static void weekP ()
{
	bool w = P.arg;
	if (!frame (tr (w ? "Semaine gagnée !" : "Semaine perdue"), "i_trophy", 640, 330, w ? 0xd9a514 : C_SLATE, false)) return;
	personPic ("victor", 0, g_x + 100, g_y + 140, 190);
	U.fit (g_x + 210, g_y + 76, 20, 400, fmt (tr ("Vous %s, Cartamax %s"), num (A.lastWeek[0]).c_str (), num (A.lastWeek[1]).c_str ()), C_INK, LEFT, TITLE);
	static const char *WT[3] = { "« Une erreur de comptage. Un jour férié. Le vent. » Victor cherche encore. Vous, vous encaissez la prime.", "« Nous avons quatre usines. QUATRE. » Il recompte les usines. La prime est à vous.", "« Je n'ai pas perdu, j'ai observé. » Il a observé la prime partir chez vous." },
		*LT[3] = { "« Ne le prenez pas mal. Quatre usines, voyez-vous. » Une sortie au bon moment peut tout changer.", "« Je vous envoie une carte. Une des miennes. Elle est grise. » La semaine prochaine sera meilleure.", "« C'était serré. Non, je plaisante. » Un présentoir de plus, un événement, et il rira moins." };
	para_ (g_x + 210, g_y + 92, 400, 150, 16.5f, tr ((w ? WT : LT)[A.weeks % 3]), C_INK);
	if (U.button (g_x + 210, g_y + 262, 220, 46, tr ("Continuer"), C_GREEN, true, nullptr, 18) || P.enter) P.close (); if (w && P.t - P.panelT < .05) confetti (120);
}
static void levelP ()
{
	int lv = P.arg;
	std::vector<std::pair<const char *, const char *>> v; for (int i = 0; i < NDEFS; i++) if (DEFS[i].level == lv && DEFS[i].cat != K_HIDDEN) v.push_back ({ DEFS[i].id, DEFS[i].name });
	for (auto &t : TRADES) if (t.level == lv && lv > 1) v.insert (v.begin (), { t.model, t.name });
	int n = std::min<int> ((int) v.size (), 6);
	if (!frame (fmt (tr ("Niveau %d !"), lv), "i_star", 760, n ? 400 : 260, C_PINK, false)) return;
	U.icon ("i_star", U.w / 2, g_y + 86, 130 * U.pop ((float) (P.t - P.panelT))), U.text (U.w / 2, g_y + 100, 38, fmt ("%d", lv), 0xffffff, CENTER, TITLE, 1, 0x9a5a00, 4);
	if (n) U.text (U.w / 2, g_y + 172, 16, tr ("Nouveau au catalogue"), C_SOFT, CENTER, TITLE);
	for (int i = 0; i < n; i++) { float x = U.w / 2 - (float) n * 58 + (float) i * 116; U.rect (x + 4, g_y + 184, 108, 126, 14, 0xffffff), U.icon (v[(size_t) i].first, x + 58, g_y + 236, 88), U.fit (x + 58, g_y + 300, 13, 100, tr (v[(size_t) i].second), C_INK, CENTER, TITLE); }
	if (U.button (U.w / 2 - 110, g_y + (n ? 328.0f : 190.0f), 220, 48, tr ("Super !"), C_GREEN, true, nullptr, 19) || P.enter) P.close ();
}
static void starUp ()
{
	const StarDef &s = STARS[std::clamp (P.arg, 1, 5) - 1];
	if (!frame (tr (s.name), "i_crown", 700, 390, 0xd9a514, false)) return;
	for (int i = 0; i < 5; i++) { float z = U.pop ((float) (P.t - P.panelT) - .2f - (float) i * .15f); U.icon ("i_star", U.w / 2 - 140 + (float) i * 70, g_y + 96, (i < P.arg ? 84 : 58) * std::max (.01f, z), 0, i < P.arg ? 1 : .5f, i >= P.arg); }
	U.text (U.w / 2, g_y + 170, 18, tr (s.text), C_INK, CENTER, TITLE);
	static const char *N[5] = { "", "L'aile du magasin et la grande salle sont à vendre. Des créatifs et des collectionneurs passent la porte.", "Le grand atelier et la halle d'impression vous attendent. Des spéculateurs aussi : ils ont des lunettes noires.", "L'arène est à vous, si vous la voulez. Des gradins, des caméras, un championnat.", "Vous êtes la référence. Cartamax a mis votre photo dans sa salle de réunion. Avec des fléchettes." };
	U.para (g_x + 60, g_y + 190, 580, 16, tr (N[std::clamp (P.arg, 1, 5) - 1]), C_SOFT, CENTER);
	U.text (U.w / 2, g_y + 282, 20, "+" + num (P.arg2), 0x2b9a3a, CENTER, TITLE);
	if (U.button (U.w / 2 - 110, g_y + 318, 220, 48, tr ("En avant !"), C_GREEN, true, nullptr, 19) || P.enter) P.close ();
}
static void eventEnd ()
{
	const EventDef &e = EVENTS[std::clamp (P.arg, 1, NEVENTS - 1)];
	if (!frame (tr (e.name), nullptr, 600, 300, C_PINK)) return;
	U.icon (e.icon, g_x + 92, g_y + 124, 140), para_ (g_x + 180, g_y + 60, 396, 90, 17, P.args, C_INK);
	if (P.arg2) U.text (g_x + 180, g_y + 178, 24, signedNum (P.arg2), P.arg2 < 0 ? C_RED : 0x2b9a3a, LEFT, TITLE);
	if (U.button (g_x + 180, g_y + 228, 200, 44, tr ("Continuer"), C_GREEN, true, nullptr, 17) || P.enter) P.close ();
}
static void shelfP ()	// ce que montre un présentoir
{
	int it = P.arg; if ((size_t) it >= A.items.size () || !A.items[(size_t) it].shelf () || A.items[(size_t) it].D ().fam != P_BOOST) { P.close (); return; }
	if (!frame (tr ("Que présenter ici ?"), "rack_a", 620, 520, C_PURPLE)) { P.sel = it; return; }
	const Item &q = A.items[(size_t) it];
	std::vector<int> v { -1 }; for (int i = (int) A.exts.size (); i-- > 0;) if (A.exts[(size_t) i].out) v.push_back (i);
	std::stable_sort (v.begin () + 1, v.end (), [] (int a, int b) { return (A.exts[(size_t) a].stock > 0) > (A.exts[(size_t) b].stock > 0); });	// (de la plus récente à la plus ancienne, les épuisées à la fin)
	float x = g_x + 24, y = g_y + 40, w = 572, lh = 410, so = U.scroll (360, x, y, w, lh, (float) v.size () * 72); int pick = -2;
	U.clip (x, y, w, lh);
	for (size_t j = 0; j < v.size (); j++) {
		int i = v[j]; float Y = y + 2 + (float) j * 72 - so; if (Y > y + lh || Y < y - 74) continue;
		bool on = q.pin == i, o = U.hot (x, Y, w - 12, 66);
		U.rect (x, Y, w - 12, 66, 14, on ? 0xe9e0ff : o ? 0xf4efff : 0xffffff); if (on) U.border (x, Y, w - 12, 66, 14, 2.5f, C_PURPLE);
		if (i < 0) U.icon ("i_people", x + 34, Y + 33, 50), U.text (x + 70, Y + 29, 17, tr ("L'équipe choisit"), C_INK, LEFT, TITLE), U.fit (x + 70, Y + 50, 14, 470, tr ("Elle met ce que le public demande le plus, et varie d'un présentoir à l'autre."), C_SOFT);
		else {
			const Ext &e = A.exts[(size_t) i]; float in = A.interest (e); int sh = 0; for (auto &k : A.items) sh += k.shelf () && k.D ().fam == P_BOOST && k.ext == i && k.n;
			packPic (x + 34, Y + 33, 58, e.theme), U.fit (x + 70, Y + 27, 17, 270, e.name, e.stock ? C_INK : C_SOFT, LEFT, TITLE);
			U.icon ("i_heart", x + 79, Y + 46, 19), U.bar (x + 92, Y + 41, 90, 10, std::min (1.0f, in / 1.6f), in > .8f ? C_GREEN : in > .4f ? C_GOLD : C_GREY); if (U.hot (x + 70, Y + 34, 114, 24)) U.tip = tr ("L'envie du public. Une vieille extension se vend encore, mais doucement.");
			if (sh) U.fit (x + 194, Y + 51, 13, 150, fmt (tr (sh > 1 ? "sur %d présentoirs" : "sur %d présentoir"), sh), C_SOFT);
			if (e.stock) U.text (x + 440, Y + 40, 17, num (e.stock), C_INK, RIGHT, TITLE), U.icon ("i_box", x + 460, Y + 34, 28); else U.text (x + 474, Y + 39, 14, tr ("Épuisée"), C_RED, RIGHT, TITLE);
			U.text (x + 544, Y + 42, 22, note (e.score), scoreCol (e.score), RIGHT, TITLE);
		}
		if (U.area (x, Y, w - 12, 66)) pick = i;
	}
	U.unclip ();
	U.para (g_x + 30, g_y + 474, 560, 13.5f, tr ("Quand votre choix est épuisé, une autre extension prend sa place jusqu'au prochain tirage."), C_SOFT, CENTER);
	if (pick > -2) { A.setPin (it, pick), P.close (), P.sel = it, sfx ("pop"); }
}
static void loanP ()
{
	int64_t n = A.borrowable (); if (!n) { P.close (); return; }
	if (!frame ("Marcel", nullptr, 640, 310, C_PURPLE)) return;
	personPic ("man_b", 2, g_x + 104, g_y + 140, 200);
	para_ (g_x + 214, g_y + 56, 400, 170, 16.5f, fmt (tr ("« Fauchés ? J'ai connu ça, avec les timbres. Je vous prête %s. Vous me rendrez %s, un peu chaque soir. Et si vous retrouvez la carte 12 dans un carton, elle est pour moi. »"), num (n).c_str (), num (n * 11 / 10).c_str ()), C_INK);
	if (U.button (g_x + 214, g_y + 238, 180, 46, tr ("Merci Marcel"), C_GREEN, true, nullptr, 17)) A.borrow (), P.close (), sfx ("coin"); else if (U.button (g_x + 408, g_y + 238, 180, 46, tr ("Ça ira"), C_BLUE, true, nullptr, 17)) P.close ();
}
static void lineP ()
{
	if (!frame (tr ("Une nouvelle gamme"), "i_album", 920, 440, C_PURPLE)) return;
	U.para (g_x + 60, g_y + 40, 800, 15.5f, fmt (tr ("Vous confiez la maison à Nadia et repartez d'un garage, étoile comprise. Votre nom vous suit : +%d %% de recettes, et une plus grosse cagnotte. Cette partie est remplacée par la nouvelle."), (A.bonus + 1) * 15), C_SOFT, CENTER);
	for (int i = 0; i < NLINES; i++) {
		float x = g_x + 22 + (float) i * 220;
		U.rect (x, g_y + 112, 212, 300, 16, i == A.line ? C_CREAM : 0xffffff), U.icon (LINES[i].icon, x + 106, g_y + 184, 120), U.text (x + 106, g_y + 262, 18, tr (LINES[i].name), C_INK, CENTER, TITLE), U.para (x + 12, g_y + 270, 188, 14, tr (LINES[i].text), C_SOFT, CENTER);
		if (U.button (x + 16, g_y + 364, 180, 38, tr ("S'installer"), C_GREEN, true, "i_van", 16)) { std::string n = A.name; int b = A.bonus + 1; startNew (P.slot, n, i, b); return; }
	}
}
static void welcome ()
{
	if (!frame (A.bonus ? tr (LINES[A.line].name) : tr ("Bienvenue !"), "pack", 740, 390, C_PURPLE, false)) return;
	personPic ("coder", 0, g_x + 110, g_y + 170, 210), personPic ("host", 0, g_x + 54, g_y + 236, 130), personPic ("worker", 0, g_x + 176, g_y + 240, 130);
	U.text (g_x + 250, g_y + 66, 19, "Nadia, Sam, Bruno", C_PURPLE, LEFT, TITLE);
	para_ (g_x + 250, g_y + 78, 460, 230, 16.5f, tr (A.bonus ? "Un nouveau garage, la même odeur d'encre. Bruno a emporté la vieille presse, le chat est venu tout seul. Cette fois, on connaît la chanson, et la chanson nous connaît." : "Trois amis, une vieille presse et un jeu de cartes inventé un dimanche de pluie. Nadia imagine les cartes, Bruno les imprime, Sam les vend.\n\nVous, vous tenez la maison : vous dites où l'on va, vous décidez quand on sort, et vous poussez les murs. On a tiré 150 boosters des « Premiers Monstres ». On ouvre ?"), C_INK);
	if (U.button (U.w / 2 - 10, g_y + 320, 230, 48, tr ("On ouvre !"), C_GREEN, true, "i_door", 19) || P.enter) P.close ();
}

// --- le menu ----------------------------------------------------------------------------------------------------------

static void help ()
{
	if (!frame (tr ("Comment jouer"), "i_help", 900, 530, C_BLUE)) return;
	static const struct { const char *i, *t, *s; } K[8] = {
		{ "i_hand", "Le geste", "Bouton tenu, passez d'une bulle à l'autre : caisses, rayons, piles de l'imprimerie. La série rapporte plus." }, { "i_bulb", "La direction", "Un thème, une intention, une touche. L'équipe invente les cartes ; vous tranchez quand elle hésite." },
		{ "pack", "La maquette", "Trois cartes, trois avis. On sort, on retravaille, ou on oublie : c'est vous qui dites." }, { "i_print", "L'imprimerie", "Presse, massicot, ensacheuse. Les boosters finissent sur les palettes, et les présentoirs s'y servent." },
		{ "table_a", "La salle de jeu", "On vient pour les boosters, on reste pour les tables. Un tournoi remplit tout. Une petite table au magasin donne envie d'acheter." }, { "i_news", "La vie des cartes", "Trop forte, adorée, boudée, ratée : on viendra vous en parler, et votre réponse compte." },
		{ "i_heart", "La confiance", "Beau, propre, bien garni, des prix honnêtes : on revient, et on en parle." }, { "i_star", "Les étoiles", "Trois objectifs sur cinq : de nouvelles pièces, de nouveaux publics, une équipe plus grande." } };
	for (int i = 0; i < 8; i++) { float x = g_x + 22 + (float) (i & 1) * 432, y = g_y + 40 + (float) (i / 2) * 94; U.rect (x, y, 424, 86, 15, 0xffffff), U.icon (K[i].i, x + 42, y + 42, 66), U.text (x + 86, y + 28, 17, tr (K[i].t), C_INK, LEFT, TITLE), para_ (x + 86, y + 34, 326, 44, 14, tr (K[i].s)); }
	U.para (g_x + 30, g_y + 430, 840, 14, tr ("Souris : tirer pour se déplacer, molette pour zoomer, clic pour agir, clic droit ou appui long pour la fiche d'un meuble.\nClavier : flèches se déplacer, A et E tourner la vue, B catalogue, M déplacer, X vendre, R tourner un objet, Espace pause, 1 et 3 la vitesse, C recentrer, P photo, F9 plein écran, Échap menu."), C_SOFT);
}
static void setRow (float y, const char *n, int &v, int lo, int hi, const std::string &val)
{
	U.rect (g_x + 24, y, 492, 44, 13, 0xffffff), U.text (g_x + 42, y + 28, 16, tr (n), C_INK);
	if (U.button (g_x + 262, y + 6, 36, 30, "–", C_BLUE, v > lo, nullptr, 18)) v--;
	U.fit (g_x + 388, y + 28, 16, 168, val, C_INK, CENTER, TITLE);
	if (U.button (g_x + 470, y + 6, 36, 30, "+", C_BLUE, v < hi, nullptr, 18)) v++;
}
static void options ()
{
	if (!frame (tr ("Réglages"), "i_menu", 540, 370, C_SLATE)) return;
	Options o = P.o;
	static const char *Q[4] = { "Légère", "Moyenne", "Belle", "Superbe" }, *S[3] = { "Petits", "Normaux", "Grands" };
	float y = g_y + 44;
	setRow (y, "Qualité de l'image", P.o.quality, 0, 3, tr (Q[P.o.quality])), y += 52;
	setRow (y, "Effets sonores", P.o.sound, 0, 10, P.o.sound ? fmt ("%d0 %%", P.o.sound) : std::string (tr ("Coupés"))), y += 52;
	setRow (y, "Musique", P.o.music, 0, 10, P.o.music ? fmt ("%d0 %%", P.o.music) : std::string (tr ("Coupée"))), y += 52;
	setRow (y, "Textes et boutons", P.o.ui, 0, 2, tr (S[P.o.ui]));
	if (o.quality != P.o.quality) applyQuality ();
	if (memcmp (&o, &P.o, sizeof o)) saveOptions ();
	if (U.button (g_x + 150, g_y + 306, 240, 42, tr ("Terminé"), C_GREEN, true, nullptr, 17)) { P.close (); if (P.screen == 1) P.open (PN_MENU); }
}
static void menu ()
{
	if (!frame (tr ("Menu"), "i_menu", 380, 480, C_SLATE)) return;
	float x = g_x + 50, y = g_y + 48;
	auto b = [&] (const char *t, uint32_t c, const char *ic) { bool r = U.button (x, y, 280, 46, tr (t), c, true, ic, 18); y += 58; return r; };
	if (b ("Reprendre", C_GREEN, "i_check")) P.close ();
	else if (b ("Sauver", C_BLUE, "i_box")) gameSave (), P.close (), toast (tr ("Partie enregistrée."), "i_check");
	else if (b ("Réglages", C_SLATE, "i_menu")) P.open (PN_OPTIONS);
	else if (b ("Comment jouer", C_TEAL, "i_help")) P.open (PN_HELP);
	else if (b ("Plein écran", C_PURPLE, "i_photo")) askFull (), P.close ();
	else if (b ("Écran titre", C_ORANGE, "i_door")) toTitle ();
	else if (b ("Quitter", C_RED, "i_crossw")) askQuit ();
}

// --- l'écran titre ----------------------------------------------------------------------------------------------------

static void title ()
{
	static SlotInfo s[3]; static double at = -9; static int seen = -1;
	if (P.t - at > 3 || seen != P.panel) { for (int i = 0; i < 3; i++) s[i] = slotInfo (i); at = P.t, seen = P.panel; }
	U.fade (0, 0, U.w, U.h * .5f, 0x140c34, .75f, 0), U.fade (0, U.h * .5f, U.w, U.h * .5f, 0x140c34, 0, .82f);
	float t = (float) P.t, cy = U.h * .20f;
	for (int k = 0; k < 7; k++) {	// un éventail de cartes derrière le titre, la vedette posée en dernier
		static const int CT[7][2] = { { 1, 2 }, { 4, 2 }, { 6, 0 }, { 0, 0 }, { 5, 0 }, { 7, 1 }, { 9, 1 } }; int i = k < 3 ? k : k < 6 ? k + 1 : 3; float d = (float) (i - 3), w = i == 3 ? 128 : 112 - fabsf (d) * 6;
		Card c; c.noun = CT[i][1], c.str = .5f + .1f * (float) (i % 3), c.name = tr (THEMES[CT[i][0]].noun[c.noun]);
		cardPic (U.w / 2 + d * 118 - w / 2, cy - 108 + d * d * 7 + 4 * sinf (t * 1.3f + d), w, CT[i][0], c, i == 3);
	}
	U.text (U.w / 2, cy + 116, 84, "BOOSTER & CIE", 0xfff3c0, CENTER, TITLE, 1, 0x6a2fb0, 8);
	U.text (U.w / 2, cy + 152, 19, tr ("Des cartes, une presse, un magasin et des gens formidables"), 0xffffff, CENTER, BODY, .95f, 0x140c34, 2);
	if (P.panel != PN_NONE) return;
	float w = 270, x0 = U.w / 2 - (w * 3 + 32) / 2, y = U.h * .54f;
	for (int i = 0; i < 3; i++) {
		float x = x0 + (float) i * (w + 16); bool o = U.hot (x, y, w, 176); float up = o ? 5 : 0;
		U.shadow (x, y - up, w, 176, 22, 14, .45f), U.rect (x, y - up, w, 176, 22, 0xffffff, .97f, 0xe9e4ff);
		if (s[i].bad) { U.icon ("i_cross", x + w / 2, y + 56, 60), U.para (x + 20, y + 92, w - 40, 14, tr ("Cette sauvegarde est illisible."), C_RED, CENTER); }
		else if (s[i].used) {
			U.fit (x + w / 2, y + 36 - up, 22, w - 60, s[i].name, C_INK, CENTER, TITLE), stars (x + w / 2 - 46, y + 60 - up, 26, s[i].star, 5);
			U.text (x + w / 2, y + 96 - up, 15, fmt (tr ("Niveau %d, jour %d"), s[i].level, s[i].day), C_SOFT, CENTER), U.text (x + w / 2, y + 114 - up, 13, tr (LINES[s[i].line].name) + std::string (" · ") + dur (s[i].played), C_SOFT, CENTER);
			if (U.button (x + 40, y + 126 - up, w - 80, 38, tr ("Jouer"), C_GREEN, true, nullptr, 18)) { startLoad (i); return; }
		} else {
			packPic (x + w / 2, y + 50 - up, 96, i * 3), U.text (x + w / 2, y + 112 - up, 15, tr ("Une place libre"), C_SOFT, CENTER);
			if (U.button (x + 40, y + 126 - up, w - 80, 38, tr ("Nouvelle partie"), C_PINK, true, nullptr, 16)) P.arg = i, P.input = "", P.panel = PN_NEW, P.panelT = P.t, P.typing = true;
		}
		if ((s[i].used || s[i].bad) && U.round (x + w - 18, y + 18 - up, 13, "i_crossw", C_RED, tr ("Effacer cette partie"))) P.arg = i, P.panel = PN_DELETE, P.panelT = P.t;
	}
	float by = y + 206;
	if (U.button (U.w / 2 - 278, by, 176, 42, tr ("Réglages"), C_SLATE, true, "i_menu", 16)) P.panel = PN_OPTIONS, P.panelT = P.t;
	if (U.button (U.w / 2 - 88, by, 176, 42, tr ("Comment jouer"), C_TEAL, true, "i_help", 16)) P.panel = PN_HELP, P.panelT = P.t;
	if (U.button (U.w / 2 + 102, by, 176, 42, tr ("Quitter"), C_RED, true, "i_crossw", 16)) askQuit ();
}
static void newP ()
{
	if (!frame (tr ("Nouvelle partie"), "i_star", 520, 280, C_PINK)) { P.typing = false; return; }
	U.text (U.w / 2, g_y + 64, 17, tr ("Quel nom sur la façade ?"), C_INK, CENTER, TITLE);
	U.rect (g_x + 60, g_y + 82, 400, 52, 16, 0xffffff), U.border (g_x + 60, g_y + 82, 400, 52, 16, 2.5f, C_PINK);
	bool cur = fmodf ((float) P.t, 1) < .5f; U.text (U.w / 2, g_y + 116, 20, P.input.empty () ? (cur ? "|" : "") : P.input + (cur ? "|" : " "), C_INK, CENTER, TITLE);
	if (P.input.empty ()) U.text (U.w / 2, g_y + 158, 14, tr ("Sans rien écrire : Booster & Cie"), C_SOFT, CENTER);
	if (U.button (g_x + 150, g_y + 194, 220, 48, tr ("Ouvrir"), C_GREEN, true, "i_door", 18) || P.enter) { P.typing = false, P.enter = false; startNew (P.arg, P.input); }
}
static void deleteP ()
{
	if (!frame (tr ("Effacer ?"), "i_cross", 460, 220, C_RED)) return;
	U.para (g_x + 40, g_y + 56, 380, 16, tr ("Cette partie sera perdue pour de bon."), C_INK, CENTER);
	if (U.button (g_x + 24, g_y + 146, 200, 44, tr ("Effacer"), C_RED, true, nullptr, 17)) remove (slotPath (P.arg).c_str ()), P.close (); else if (U.button (g_x + 236, g_y + 146, 200, 44, tr ("Garder"), C_BLUE, true, nullptr, 17)) P.close ();
}

void panels ()
{
	if (P.screen == 0) title ();
	switch (P.panel) {
	case PN_SHOP: shop (); break; case PN_STAFF: staff (); break; case PN_EXT: extP (); break; case PN_DILEMMA: dilemma (); break; case PN_MOCK: mockP (); break; case PN_OUT: outP (); break; case PN_ALBUM: albumP (); break; case PN_PRESS: pressP (); break;
	case PN_NEWS: newsP (); break; case PN_TOLD: toldP (); break; case PN_EVENTS: eventsP (); break; case PN_STAR: starP (); break; case PN_STATS: statsP (); break; case PN_MEDALS: medals (); break; case PN_MENU: menu (); break; case PN_OPTIONS: options (); break;
	case PN_HELP: help (); break; case PN_WELCOME: welcome (); break; case PN_NEW: newP (); break; case PN_DELETE: deleteP (); break; case PN_LEVEL: levelP (); break; case PN_STARUP: starUp (); break; case PN_DAY: dayP (); break;
	case PN_WEEK: weekP (); break; case PN_QUEST: questP (); break; case PN_LOAN: loanP (); break; case PN_SHELF: shelfP (); break; case PN_LINE: lineP (); break; case PN_EVENT: eventEnd (); break;
	default: break;
	}
	if (P.screen == 1 && !P.photo && (!P.modal () || P.panel == PN_EXT)) guideHand ();
}

}
