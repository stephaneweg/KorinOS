// panels.cpp -- Korinville : le tableau de bord et les panneaux (play.h). Tout est redessiné à chaque image (ui.h).
#include "play.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>

namespace kv {

static const char *HUD_IC[6] = { "i_coin", "i_goods", "i_energy", "i_people", "i_gem", "i_permit" };
static const char *CAT_NAME[NCAT] = { "Maisons", "Commerces", "Champs", "Industrie", "Services", "Merveilles", "Décors", "Réserves", "Routes", "" };
static const char *CAT_IC[NCAT] = { "i_house", "i_shop", "i_farm", "i_factory", "i_civic", "i_wonder", "i_decor", "i_storage", "i_road", "" };
static const uint32_t CAT_COL[NCAT] = { 0x3fb54a, 0x2f86f0, 0xc98a2e, 0x6b7a99, 0x8458e0, 0xe5487f, 0x2fb59a, 0xb8683a, 0x5a6784, 0 };

// --- la main qui montre (l'apprentissage) -----------------------------------------------------------------------------

struct Guide { bool on = false; float x = 0, y = 0; };
static Guide g_g;
static int g_wantTab = -1, g_wantDef = -1;		// ce que la quête en cours demande dans la boutique
static void point (float x, float y) { g_g = { true, x, y }; }

static const Task *guideTask (int *qi = nullptr)	// la première tâche à faire de la première quête, tant que l'on apprend
{
	if (P.screen != 1 || C.level > 4 || C.quests.empty ()) return nullptr;
	const QuestRun &q = C.quests[0];
	if (q.q > 7) return nullptr;
	if (qi) *qi = 0;
	for (int t = 0; t < 3; t++) if (QUESTS[q.q].t[t].text && C.questCount (q, t) < QUESTS[q.q].t[t].n) return &QUESTS[q.q].t[t];
	return nullptr;
}

static bool pointAt (int i, float up = 0.9f)	// un bâtiment, s'il est à l'écran
{
	v2 p = G.project (C.b[(size_t) i].mid () + v3 { 0, up, 0 });
	p = { p.x / U.s, p.y / U.s };
	if (p.x < 60 || p.y < 100 || p.x > U.w - 60 || p.y > U.h - 90) return false;
	point (p.x, p.y);
	return true;
}

static void guideWorld ()
{
	g_wantTab = g_wantDef = -1;
	if (P.screen != 1 || P.modal ()) { const Task *t = guideTask (); if (t && (t->kind == G_PLACE || t->kind == G_BUILT) && t->what) g_wantDef = defOf (t->what), g_wantTab = DEFS[g_wantDef].cat; if (t && t->kind == G_PLACECAT) g_wantTab = DECOR; return; }
	if (C.level <= 2 && !C.quests.empty () && C.questReady (C.quests[0])) { point (46, 150); return; }
	for (size_t i = 0; i < C.b.size () && C.level <= 2; i++) if (C.b[i].def >= 0 && C.b[i].st == SITE && P.mode == M_SELECT) { if (pointAt ((int) i)) return; }
	const Task *t = guideTask ();
	if (!t || P.mode != M_SELECT) return;
	auto find = [&] (auto f) { for (size_t i = 0; i < C.b.size (); i++) if (C.b[i].def >= 0 && f (C.b[i]) && pointAt ((int) i, C.b[i].D ().cat == FIELD ? 0.2f : 0.9f)) return true; return false; };
	switch (t->kind) {
	case G_PLACE: case G_PLACECAT: if (t->what && !strcmp (t->what, "road")) point (U.w - 122, U.h - 44); else point (U.w - 54, U.h - 60); break;
	case G_PLANT: find ([] (const Bld &b) { return b.D ().cat == FIELD && b.st == IDLE; }) || find ([] (const Bld &b) { return b.D ().cat == FIELD && b.st == READY; }); break;
	case G_HARVEST: case G_CROP: find ([] (const Bld &b) { return b.D ().cat == FIELD && b.st == READY; }) || find ([] (const Bld &b) { return b.D ().cat == FIELD && b.st == IDLE; }); break;
	case G_SUPPLY: find ([] (const Bld &b) { return b.D ().cat == SHOP && b.st == IDLE; }) || find ([] (const Bld &b) { return b.D ().cat == SHOP && b.st == READY; }); break;
	case G_COLLECT: find ([] (const Bld &b) { return b.D ().cat == HOUSE && b.st == READY; }); break;
	default: break;
	}
}

static void guideHand ()
{
	if (!g_g.on || P.flies.size () > 12) return;
	float b = fabsf (sinf ((float) P.t * 3.4f)) * 12;
	U.pie (g_g.x, g_g.y, 26 + b, 1, C_GOLD, 0.55f * (1 - b / 14), 22 + b);
	U.icon ("i_hand", g_g.x + 24 + b * .6f, g_g.y + 28 + b, 56);
}

// --- morceaux ---------------------------------------------------------------------------------------------------------

static void pill (int k, float x, float y, float w, const std::string &t, float frac, uint32_t col, const std::string &help)
{
	float pz = clampf (1 - (float) (P.t - P.hudPop[k]) / 0.25f, 0, 1);
	U.rect (x, y, w, 34, 17, C_NIGHT, 0.78f);
	if (frac >= 0) { float q = std::max (28.0f, (w - 6) * clampf (frac, 0, 1)); U.rect (x + 3, y + 3, q, 28, 14, col, 0.85f), U.rect (x + 12, y + 6, std::max (0.0f, q - 18), 7, 3.5f, 0xffffff, 0.22f); }
	U.icon (HUD_IC[k], x + 13, y + 17, 42 + pz * 12);
	U.fit (x + 34 + (w - 44) / 2, y + 23, 17, w - 44, t, 0xffffff, CENTER, TITLE, 1, C_NIGHT, 1.6f);
	P.hudPos[k] = { x + 13, y + 17 };
	if (U.hot (x, y, w, 34)) U.tip = help;
}

static bool cost (float x, float y, const char *ico, int64_t n, bool ok, float size = 15)	// une icône et un nombre
{
	U.icon (ico, x + size * 0.7f, y - size * 0.35f, size * 1.7f);
	U.text (x + size * 1.65f, y, size, num (n), ok ? C_INK : C_RED, LEFT, TITLE);
	return ok;
}
static float costW (int64_t n, float size = 15) { return size * 2.1f + U.width (num (n), size, TITLE); }

static float g_x, g_y;
// le cadre d'un panneau : fond assombri, titre en ruban, croix ; faux quand on le ferme
static bool frame (const std::string &title, const char *ico, float W, float H, uint32_t col = C_BLUE, bool closable = true)
{
	float k = U.pop ((float) (P.t - P.panelT));
	U.rect (0, 0, U.w, U.h, 0, 0x0b1530, 0.50f * std::min (1.0f, (float) (P.t - P.panelT) * 6));
	W = std::min (W, U.w - 30), H = std::min (H, U.h - 60);
	g_x = (U.w - W) / 2, g_y = (U.h - H) / 2 + 14 + (1 - k) * 60;
	U.panel (g_x, g_y, W, H);
	float tw = std::max (220.0f, U.width (title, 25, TITLE) + 110), tx = U.w / 2 - tw / 2;
	U.rect (tx - 20, g_y - 12, 50, 38, 8, 0x000000, 0.0f);
	U.shadow (tx, g_y - 24, tw, 46, 16, 8, 0.3f);
	U.rect (tx, g_y - 21, tw, 46, 16, (col >> 1) & 0x7f7f7f);
	U.rect (tx, g_y - 24, tw, 46, 16, col), U.rect (tx + 8, g_y - 21, tw - 16, 14, 7, 0xffffff, 0.20f);
	if (ico) U.icon (ico, tx + 30, g_y - 2, 52);
	U.text (U.w / 2 + (ico ? 16 : 0), g_y + 7, 25, title, 0xffffff, CENTER, TITLE, 1, (col >> 1) & 0x7f7f7f, 2);
	if (closable) {
		float cx = g_x + W - 8, cy = g_y + 4;
		bool o = U.hot (cx - 20, cy - 20, 40, 40);
		U.pie (cx, cy + 2, 19, 1, 0x9c2d31), U.pie (cx, cy, 19, 1, 0xffffff), U.pie (cx, cy, 16.5f, 1, o ? 0xff6a6e : C_RED);
		U.line (cx - 5.5f, cy - 5.5f, cx + 5.5f, cy + 5.5f, 4, 0xffffff), U.line (cx + 5.5f, cy - 5.5f, cx - 5.5f, cy + 5.5f, 4, 0xffffff);
		if (U.area (cx - 20, cy - 20, 40, 40)) { P.close (); return false; }
		if (U.released && !P.overUi) return true;
	}
	return true;
}

static void stat (float x, float y, const char *ico, const std::string &a, const std::string &b)
{
	U.icon (ico, x + 12, y - 5, 26);
	U.text (x + 30, y, 14, a, C_SOFT);
	U.text (x + 288, y, 14.5f, b, C_INK, RIGHT, TITLE);
}

static std::string perks (const Def &d) { return d.cat == DECOR ? fmt (tr ("+%d %% aux loyers et recettes à %d cases"), d.bonus, d.radius) : tr (d.desc); }

// --- le tableau de bord -----------------------------------------------------------------------------------------------

static bool buildable (int i) { return DEFS[i].cat != FIXED; }

static void questTip (const QuestRun &q)
{
	const Quest &k = QUESTS[q.q];
	std::string s = tr (k.title);
	for (int t = 0; t < 3; t++) if (k.t[t].text) s += fmt ("\n%s  %s/%s", tr (k.t[t].text), num (C.questCount (q, t)).c_str (), num (k.t[t].n).c_str ());
	U.tip = s;
}

static void infoCard ()
{
	Bld &q = C.b[(size_t) P.sel];
	if (q.def < 0) { P.sel = -1; return; }
	const Def &d = q.D ();
	int c = d.cat, m[NMAT] = {};
	bool canUp = (c == HOUSE || c == SHOP || c == FACTORY || c == STORE) && q.done () && q.stars < 3;
	float dh = U.para (0, 0, 300, 13.5f, perks (d), 0, LEFT, false);
	int lines = 0;
	if (c == HOUSE) lines = 3; else if (c == SHOP) lines = 4; else if (c == FACTORY) lines = 2; else if (c == STORE) lines = 1; else if (c == CIVIC || c == WONDER || c == FIXED) lines = 2; else if (c == DECOR || c == FIELD) lines = 0;
	float H = 124 + dh + lines * 25 + (q.st == RUN && (d.time || c == FIELD) ? 42 : 0) + (canUp ? 88 : 0) + (q.st == WAIT ? 92 : 0) + 60, W = 336, x = U.w - W - 18, y = std::min (112.0f, U.h - H - 110);
	y = std::max (y, 96.0f);
	float k = U.pop ((float) (P.t - P.panelT) * 1.0f); (void) k;
	U.panel (x, y, W, H);
	U.rect (x, y, W, 104, 20, CAT_COL[c == FIXED ? CIVIC : c], 1), U.rect (x, y + 60, W, 44, 0, CAT_COL[c == FIXED ? CIVIC : c]);
	U.pie (x + 58, y + 50, 46, 1, 0xffffff, 0.28f);
	bool grow = c == FIELD && q.crop >= 0 && q.st != IDLE;
	U.icon (c != FIELD ? d.id : grow ? ("crop_" + std::string (CROPS[q.crop].id) + "_b").c_str () : "i_farm", x + 58, y + 48, 104);
	U.fit (x + 112, y + 42, 21, W - 150, tr (d.name), 0xffffff, LEFT, TITLE, 1, C_NIGHT, 1.4f);
	if (c == HOUSE || c == SHOP || c == FACTORY || c == STORE) for (int s = 0; s < 3; s++) U.icon ("i_star", x + 124 + s * 27, y + 70, 28, 0, s < q.stars ? 1 : 0.55f, s >= q.stars);
	else U.text (x + 112, y + 72, 14, grow ? fmt ("%s · +%d", tr (CROPS[q.crop].name), CROPS[q.crop].goods) : std::string (c == FIELD ? tr ("À semer") : tr (CAT_NAME[c == FIXED ? (int) CIVIC : c])), 0xffffff, LEFT, BODY, 0.9f);
	if (U.round (x + W - 22, y + 22, 14, "i_cross", C_RED, "")) { P.sel = -1; return; }
	float X = x + 18, Y = y + 116;
	Y += U.para (X, Y, 300, 13.5f, perks (d)) + 18;
	if (c == HOUSE) stat (X, Y, "i_people", tr ("Habitants"), fmt ("%d", C.popOf (q))), Y += 25;
	if (c == SHOP || c == FACTORY) stat (X, Y, "i_goods", tr ("Marchandises"), fmt ("%d", d.goods)), Y += 25;
	if (c == HOUSE || c == SHOP || (c != FACTORY && c != STORE && lines && d.pay)) stat (X, Y, "i_coin", c == HOUSE ? tr ("Loyer") : tr ("Recette"), num (C.incomeOf (q)) + " / " + dur (d.time)), Y += 25;
	else if (lines == 2 && c != FACTORY) Y += 25;
	if (c == FACTORY) stat (X, Y, matIcon (d.out), tr ("Production"), fmt ("%d / %s", C.outputOf (q), dur (d.time).c_str ())), Y += 25;
	if (c == STORE) stat (X, Y, "i_storage", tr ("Places"), fmt ("%d", d.goods * (q.stars + 1) / 2)), Y += 25;
	if (c == SHOP) stat (X, Y, "i_people", tr ("Clients nécessaires"), fmt ("%d", d.pop)), Y += 25;
	if (c == HOUSE || c == SHOP) stat (X, Y, "i_decor", tr ("Décors voisins, ville"), fmt ("+%d %%", q.deco + C.bonus)), Y += 25;
	if (c == CIVIC || c == WONDER || c == FIXED) stat (X, Y, "i_people", tr ("Places d'habitants"), fmt ("+%d", C.popOf (q))), Y += 25;
	Y -= 14;
	if (q.st == RUN && (d.time || c == FIELD)) {
		double left = q.t1 - C.clock;
		U.bar (X, Y + 4, 178, 16, (float) (1 - left / std::max (1.0, q.t1 - q.t0)), C_GREEN);
		U.text (X + 89, Y + 17, 12, dur (left), C_INK, CENTER, TITLE);
		if (U.button (X + 190, Y - 3, 110, 28, fmt ("%d", C.speedCost (left)), C_PURPLE, C.gems >= C.speedCost (left), "i_gem", 15)) C.speedUp (P.sel), sfx ("gem");
		if (U.hot (X + 190, Y - 3, 110, 28)) U.tip = tr ("Finir tout de suite");
		Y += 42;
	}
	if (q.st == WAIT) {
		U.text (X, Y + 12, 14, fmt (tr ("Étape %d sur 3 : il faut"), q.stage + 1), C_INK, LEFT, TITLE);
		float cx = X; bool ok = true;
		for (int i = 0; i < NMAT; i++) if (d.mats[i]) { int n = (d.mats[i] + 2) / 3; ok &= cost (cx, Y + 38, matIcon (i), n, C.mats[i] >= n), cx += costW (n) + 10; }
		if (U.button (X, Y + 48, 300, 34, tr ("Apporter les matériaux"), C_GREEN, ok, "i_hammer")) { if (C.stageMats (P.sel)) P.sel = -1; return; }
		Y += 92;
	}
	if (canUp) {
		int64_t cc = C.upgradeCost (q, m);
		bool lv = C.upgradeLevel (q) <= C.level, ok = C.coins >= cc && lv;
		float cx = X;
		cost (cx, Y + 14, "i_coin", cc, C.coins >= cc), cx += costW (cc) + 8;
		for (int i = 0; i < NMAT; i++) if (m[i]) cost (cx, Y + 14, matIcon (i), m[i], C.mats[i] >= m[i]), ok &= C.mats[i] >= m[i], cx += costW (m[i]) + 8;
		if (U.button (X, Y + 26, 300, 38, lv ? fmt (tr ("Améliorer : %d étoiles"), q.stars + 1) : fmt (tr ("Amélioration au niveau %d"), C.upgradeLevel (q)), C_GREEN, ok, "i_star")) { if (!C.upgrade (P.sel)) toast (C.why, "i_cross"); }
		Y += 88;
	}
	// déplacer, couleur, démolir
	float bx = X; float by = y + H - 48;
	bool fix = c == FIXED && strcmp (d.id, "civ_townhall");
	if (U.button (bx, by, 94, 34, tr ("Bouger"), C_BLUE, !fix, nullptr, 14)) { int s = P.sel; setMode (M_MOVE), P.held = s, L.hidden = s, P.rot = q.rot, P.rotLock = false, P.moveOnce = true; return; }
	if (U.button (bx + 103, by, 94, 34, tr ("Couleur"), C_PURPLE, c == HOUSE, nullptr, 14)) q.variant = (q.variant + 1) % 8, q.pop = 0.5f, sfx ("pop");
	if (U.button (bx + 206, by, 94, 34, tr ("Démolir"), C_RED, c != FIXED, nullptr, 14)) P.confirm = P.sel, P.open (PN_CONFIRM);
}

void hud ()
{
	if (!P.shownInit) P.shown[0] = (float) C.coins, P.shownInit = true;
	float dc = (float) C.coins - P.shown[0];
	P.shown[0] = fabsf (dc) < 1 ? (float) C.coins : P.shown[0] + dc * std::min (1.0f, P.dt * 7);
	g_g.on = false;
	if (P.photo) { if (P.t - P.panelT < 0) return; U.text (U.w / 2, U.h - 18, 13, tr ("Mode photo — P pour revenir"), 0xffffff, CENTER, BODY, 0.75f, C_NIGHT, 1.5f); return; }
	U.blocked = P.modal ();
	// le niveau
	float px = clampf (1 - (float) (P.t - P.hudPop[6]) / 0.25f, 0, 1);
	U.rect (44, 14, 186, 44, 22, C_NIGHT, 0.78f);
	U.fit (92, 31, 15, 128, C.name, 0xffffff, LEFT, TITLE);
	U.bar (92, 38, 126, 13, C.level >= MAXLEVEL ? 1 : (float) C.xp / (float) xpFor (C.level), 0x49b6ff, 0x0f1a33);
	U.icon ("i_star", 48, 38, 78 + px * 14);
	U.text (48, 47, 24, fmt ("%d", C.level), 0xffffff, CENTER, TITLE, 1, 0x9a5a00, 3);
	P.hudPos[6] = { 48, 38 };
	if (U.hot (10, 10, 220, 52)) U.tip = fmt ("%s — %s\n%s", C.name.c_str (), tr (RANKS[C.rank].name), C.level >= MAXLEVEL ? tr ("Niveau maximal") : fmt (tr ("%s / %s d'expérience"), num (C.xp).c_str (), num (xpFor (C.level)).c_str ()).c_str ());
	if (U.area (10, 10, 220, 52)) P.open (PN_STATS), sfx ("open");
	// (une fenêtre étroite serre les compteurs ; les boutons de la fenêtre prennent le coin)
	float x = 250, cap = P.caps / U.s, k = clampf ((U.w - 72 - cap - 250) / 794, .5f, 1);
	pill (0, x, 14, 132 * k, num ((int64_t) (P.shown[0] + 0.5f)), -1, 0, tr ("Pièces : les loyers, les commerces et les commandes")), x += 150 * k;
	pill (1, x, 14, 138 * k, fmt ("%s / %s", num (C.goods).c_str (), num (C.goodsCap).c_str ()), (float) C.goods / (float) C.goodsCap, 0xd98232, tr ("Marchandises : vos champs les produisent, vos commerces les vendent\nLes réserves augmentent la place")), x += 156 * k;
	std::string et = C.relax ? "∞" : fmt ("%d / %d", C.energy, C.energyMax ());
	if (C.relax) et = tr ("libre");
	pill (2, x, 14, 122 * k, et, C.relax ? 1 : (float) C.energy / (float) C.energyMax (), 0xe0a80e, C.relax ? tr ("Énergie illimitée (mode détente)") : C.energy < C.energyMax () ? fmt (tr ("Énergie : chaque récolte en demande 1\n+1 dans %s"), dur (20 - (C.clock - C.energyT)).c_str ()) : std::string (tr ("Énergie : chaque récolte en demande 1")));
	if (!C.relax) { float bx = x + 122 * k; bool o = U.hot (bx - 13, 18, 26, 26); U.pie (bx, 31, 13, 1, o ? 0x5fd06a : C_GREEN), U.line (bx - 6, 31, bx + 6, 31, 3.4f, 0xffffff), U.line (bx, 25, bx, 37, 3.4f, 0xffffff); if (U.area (bx - 13, 18, 26, 26)) P.open (PN_ENERGY), sfx ("open"); }
	x += 150 * k;
	pill (3, x, 14, 142 * k, fmt ("%s / %s", num (C.popul).c_str (), num (C.popCap).c_str ()), (float) C.popul / (float) std::max (1, C.popCap), 0x3a8fd8, tr ("Habitants / places\nLes services publics et les merveilles augmentent les places")), x += 160 * k;
	pill (4, x, 14, 78 * k, num (C.gems), -1, 0, tr ("Gemmes : niveaux, médailles, quêtes et collections en donnent\nElles accélèrent un travail ou remplissent l'énergie")), x += 96 * k;
	pill (5, x, 14, 78 * k, num (C.permits), -1, 0, tr ("Permis : il en faut pour acheter des terrains"));
	if (C.level >= 3) {
		float mx = 250;
		for (int m = 0; m < NMAT; m++) {
			static const int LV[NMAT] = { 3, 5, 9, 14 };
			if (C.level < LV[m] && !C.mats[m]) continue;
			float pz = clampf (1 - (float) (P.t - P.hudPop[7 + m]) / 0.25f, 0, 1);
			U.rect (mx, 55, 72, 25, 12.5f, C_NIGHT, 0.70f), U.icon (matIcon (m), mx + 11, 67, 32 + pz * 10), U.text (mx + 44, 72.5f, 14, num (C.mats[m]), 0xffffff, CENTER, TITLE);
			P.hudPos[7 + m] = { mx + 11, 67 };
			if (U.hot (mx, 55, 72, 25)) U.tip = std::string (tr ("Matériaux : ")) + matName (m);
			if (U.area (mx, 55, 72, 25)) P.arg = m, P.open (PN_SHOPMAT), sfx ("open");
			mx += 84;
		}
	} else for (int m = 0; m < NMAT; m++) P.hudPos[7 + m] = { 280, 66 };
	if (U.round (U.w - 34 - cap, 34, 21, "i_gear", 0x6b7a99, tr ("Menu (Échap)"))) P.open (PN_MENU);

	// les quêtes
	float y = 118;
	for (size_t i = 0; i < C.quests.size (); i++, y += 74) {
		const QuestRun &q = C.quests[i];
		const Quest &k = QUESTS[q.q];
		bool rd = C.questReady (q);
		float tot = 0, n = 0, bob = rd ? fabsf (sinf ((float) P.t * 4)) * 5 : 0;
		for (int t = 0; t < 3; t++) if (k.t[t].text) n += 1, tot += (float) C.questCount (q, t) / (float) k.t[t].n;
		bool o = U.hot (14, y, 64, 64);
		U.shadow (16, y, 60, 60, 30, 7, .3f);
		U.pie (46, y + 30 - bob, 31, 1, 0xffffff), U.pie (46, y + 30 - bob, 28, 1, PEOPLE[k.who].col);
		U.icon (G.model (PEOPLE[k.who].model), 46, y + 28 - bob, 58, 0, 1, false, 0.35f, 1.0f);
		U.pie (46, y + 30 - bob, 31, tot / std::max (1.0f, n), C_GREEN, 1, 27);
		if (rd) U.pie (68, y + 10 - bob, 12, 1, 0xffffff), U.icon ("i_check", 68, y + 10 - bob, 26);
		if (o) questTip (q);
		if (U.area (14, y, 64, 64)) P.arg = (int) i, P.open (PN_QUEST), sfx ("open");
	}

	// les outils
	float by = U.h - 48, bx = U.w - 54;
	bool land = C.permits > 0 || C.expansions == 0; int pm; int64_t pc = C.plotCost (pm);
	if (U.round (bx, by - 6, 38, "i_hammer", C_ORANGE, tr ("Construire (B)"))) P.open (PN_SHOP);
	auto tool = [&] (float X, const char *ic, uint32_t col, const char *h, int m, int bad = 0) { if (U.round (X, by, 25, ic, col, tr (h), P.mode == m, bad)) setMode (P.mode == m ? M_SELECT : m); };
	tool (bx - 72, "i_road", 0x5a6784, "Tracer une route (T)", M_ROAD);
	tool (bx - 130, "i_move", C_BLUE, "Déplacer (M)", M_MOVE);
	tool (bx - 188, "i_bulldoze", C_RED, "Démolir (X)", M_SELL);
	tool (bx - 246, "i_land", C_GREEN, "Agrandir la ville (L)", M_LAND, land && C.coins >= pc && C.permits >= pm && C.level >= 3 ? -1 : 0);
	int no = 0, na = 0;
	for (auto &o : C.orders) no += o.ready <= C.clock && C.goods >= o.goods && (o.mat < 0 || C.mats[o.mat] >= o.matN);
	for (int c = 0; c < NCOLLS; c++) na += C.collReady (c);
	if (C.level >= 4 && U.round (bx + 6, by - 78, 25, "i_orders", 0xc98a2e, tr ("Commandes (C)"), false, no)) P.open (PN_ORDERS);
	if (U.round (bx + 6, by - (C.level >= 4 ? 136 : 78), 25, "i_album", C_PURPLE, tr ("Collections (O)"), false, na)) P.open (PN_ALBUM);
	P.hudPos[11] = { bx + 6, by - (C.level >= 4 ? 136 : 78) };
	if (U.round (bx + 6, by - (C.level >= 4 ? 194 : 136), 25, "i_trophy", 0xd9a514, tr ("Médailles"))) P.open (PN_MEDALS);
	// la vue
	if (U.round (36, by + 8, 20, "i_rotate", 0x2fb59a, tr ("Tourner la vue (A, E)"))) P.quarter++, sfx ("turn");
	for (int i = 0; i < 2; i++) {
		float zx = 82 + i * 42; bool o = U.hot (zx - 18, by - 10, 36, 36);
		U.shadow (zx - 18, by - 10, 36, 36, 18, 6, .3f), U.pie (zx, by + 8, 18, 1, 0xffffff), U.pie (zx, by + 8, 16, 1, o ? 0x55a0ff : C_BLUE);
		U.line (zx - 7, by + 8, zx + 7, by + 8, 4, 0xffffff); if (!i) U.line (zx, by + 1, zx, by + 15, 4, 0xffffff);
		if (U.area (zx - 18, by - 10, 36, 36)) P.wantHalf *= i ? 1.3f : 1 / 1.3f, sfx ("click");
	}

	// la série de récoltes
	if (C.combo > 1) {
		float f = 1 - (float) (C.clock - C.comboT) / 5, W = 210, X = U.w / 2 - W / 2;
		U.rect (X, 92, W, 40, 20, C_NIGHT, 0.8f), U.bar (X + 14, 116, W - 28, 8, f, 0xff6fb8, 0x0f1a33);
		U.text (U.w / 2, 111, 17, fmt (tr ("Série ×%d !"), C.combo), 0xffd0ea, CENTER, TITLE);
	}
	// l'outil en main
	if (P.mode != M_SELECT) {
		std::string t, s; const char *ic = "i_hammer"; bool rot = false;
		if (P.mode == M_BUILD) t = tr (DEFS[P.def].name), ic = DEFS[P.def].id, rot = true, s = P.toolWild ? fmt (tr ("Déblaie %d arbres ou rochers (énergie)"), P.toolWild) : P.ghostRoad ? std::string (tr ("Cliquez pour bâtir")) : tr ("Au bord d'une route, il pourra ouvrir");
		if (P.mode == M_ROAD) t = tr ("Route"), ic = "i_road", s = P.toolCost ? fmt (tr ("%s pièces"), num (P.toolCost).c_str ()) : std::string (tr ("Tirez pour tracer : 10 pièces la case"));
		if (P.mode == M_MOVE) t = tr ("Déplacer"), ic = "i_move", rot = P.held >= 0, s = P.held >= 0 ? tr ("Choisissez sa nouvelle place") : tr ("Touchez un bâtiment");
		if (P.mode == M_SELL) t = tr ("Démolir"), ic = "i_bulldoze", s = tr ("Bâtiment, décor, route, arbre ou rocher");
		if (P.mode == M_LAND) t = tr ("Agrandir la ville"), ic = "i_land";
		if (P.mode == M_PLANT) t = std::string (tr ("Semer : ")) + tr (CROPS[P.crop].name), ic = "i_farm", s = tr ("Passez sur les champs libres, bouton tenu");
		float W = std::min (560.0f, 170 + std::max (U.width (t, 19, TITLE), U.width (s, 14)) + (rot ? 110 : 0) + 100), X = U.w / 2 - W / 2 - 60, Y = U.h - 82;
		X = std::max (150.0f, X);
		U.shadow (X, Y, W, 62, 20, 10), U.rect (X, Y, W, 62, 20, 0xffffff), U.hot (X, Y, W, 62);
		U.icon (ic, X + 38, Y + 30, 62);
		U.text (X + 76, Y + 27, 19, t, C_INK, LEFT, TITLE);
		if (P.mode == M_LAND) { cost (X + 76, Y + 49, "i_coin", pc, C.coins >= pc); if (pm) cost (X + 84 + costW (pc), Y + 49, "i_permit", pm, C.permits >= pm); }
		else U.text (X + 76, Y + 47, 14, s, C_SOFT);
		float r = X + W - 100;
		if (U.button (r, Y + 13, 88, 34, tr ("Terminé"), C_RED, true, nullptr, 14)) setMode (M_SELECT);
		if (rot && U.button (r - 104, Y + 13, 96, 34, tr ("Tourner"), C_BLUE, true, nullptr, 14)) P.rot = (P.rot + 1) & 3, P.rotLock = true;
	}
	if (P.sel >= 0) infoCard ();
	guideWorld ();
	guideHand ();
	U.blocked = false;
	// les avis
	float ty = 142;
	for (auto &t : P.toasts) {
		float a = (float) (P.t - t.t), al = std::min (1.0f, std::min (a * 6, (3.6f - a) * 3));
		if (a > 3.6f) continue;
		float W = std::min (U.w - 200, U.width (t.s, 15.5f) + 72), X = U.w / 2 - W / 2, Y = ty - (1 - U.pop (a)) * 24;
		U.rect (X, Y, W, 42, 21, C_NIGHT, 0.90f * al), U.icon (t.ico, X + 25, Y + 21, 40, 0, al), U.fit (X + 52, Y + 27, 15.5f, W - 66, t.s, 0xffffff, LEFT, BODY, al);
		ty += 50 * al;
	}
	P.toasts.erase (std::remove_if (P.toasts.begin (), P.toasts.end (), [] (const Toast &t) { return P.t - t.t > 3.6; }), P.toasts.end ());
}

// --- la boutique ------------------------------------------------------------------------------------------------------

static void shop ()
{
	const float W = 1010, H = 600;
	if (!frame (tr ("Construire"), "i_hammer", W, H, C_ORANGE)) return;
	static const int TABS[7] = { HOUSE, SHOP, FIELD, FACTORY, CIVIC, WONDER, DECOR };
	float x = g_x + 18, y = g_y + 44;
	for (int i = 0; i < 7; i++, y += 72) {
		int c = TABS[i]; bool on = P.tab == c, nw = false;
		for (int d = 0; d < NDEFS; d++) nw |= (DEFS[d].cat == c || (c == FIELD && DEFS[d].cat == STORE)) && DEFS[d].level == C.level && !C.count (d) && buildable (d) && C.level > 1;
		bool o = U.hot (x, y, 122, 64);
		if (on) U.rect (x - 4, y, 136, 64, 16, CAT_COL[c]); else U.rect (x, y, 122, 64, 16, o ? 0xffffff : 0xdfe6f3);
		U.icon (CAT_IC[c], x + 61, y + 24, 46);
		U.fit (x + 61, y + 57, 14, 112, c == FIELD ? tr ("Ferme") : tr (CAT_NAME[c]), on ? 0xffffff : C_SOFT, CENTER, TITLE);
		if (nw && !on) U.pie (x + 112, y + 10, 7, 1, 0xffffff), U.pie (x + 112, y + 10, 5.5f, 1, C_RED);
		if (U.area (x, y, 122, 64)) P.tab = c, sfx ("click");
		if (g_wantTab >= 0 && !on && (g_wantTab == c || (g_wantTab == STORE && c == FIELD)) && C.level <= 4) point (x + 90, y + 30);
	}
	std::vector<int> v;
	for (int i = 1; i < NDEFS; i++) if (DEFS[i].cat == P.tab || (P.tab == FIELD && DEFS[i].cat == STORE)) v.push_back (i);
	std::stable_sort (v.begin (), v.end (), [] (int a, int b) { return DEFS[a].level < DEFS[b].level; });
	float gx = g_x + 162, gy = g_y + 44, gw = 826, gh = H - 66, cw = 198, ch = 246;
	float rows = ceilf ((float) v.size () / 4);
	float so = U.scroll (100 + P.tab, gx, gy, gw, gh, rows * (ch + 12));
	U.clip (gx - 4, gy, gw + 6, gh);
	for (size_t i = 0; i < v.size (); i++) {
		int id = v[i];
		const Def &d = DEFS[id];
		float X = gx + (float) (i % 4) * (cw + 10), Y = gy + 4 + (float) (i / 4) * (ch + 12) - so;
		if (Y > gy + gh || Y + ch < gy) continue;
		bool lk = d.level > C.level, o = U.hot (X, Y, cw, ch);
		U.shadow (X, Y, cw, ch, 16, 6, .18f, 3);
		U.rect (X, Y, cw, ch, 16, lk ? 0xdde3ee : 0xffffff);
		U.rect (X + 6, Y + 6, cw - 12, 124, 12, lk ? 0xcfd7e5 : 0xdff1ff, 1, lk ? 0xc4cddd : 0xbfe3c4);
		if (d.cat == FIELD) U.icon ("i_farm", X + cw / 2, Y + 66, 110, 0, 1, lk); else U.icon (d.id, X + cw / 2, Y + 66 - (o && !lk ? 4 : 0), o && !lk ? 138 : 128, 0, 1, lk);
		U.fit (X + cw / 2, Y + 150, 16, cw - 14, tr (d.name), lk ? C_SOFT : C_INK, CENTER, TITLE);
		int cnt = C.count (id), lim = C.limit (id);
		if (cnt || lim) { std::string s = lim ? fmt ("%d/%d", cnt, std::max (lim, cnt)) : fmt ("×%d", cnt); float w = U.width (s, 13, TITLE) + 14; U.rect (X + cw - w - 11, Y + 11, w, 21, 10, C_NIGHT, 0.65f), U.text (X + cw - 11 - w / 2, Y + 26, 13, s, 0xffffff, CENTER, TITLE); }
		if (lk) {
			U.icon ("i_lock", X + cw / 2, Y + 66, 60);
			U.text (X + cw / 2, Y + 214, 17, fmt (tr ("Niveau %d"), d.level), C_SOFT, CENTER, TITLE);
		} else {
			// ce que cela apporte
			float sx = X + 12, sy = Y + 172;
			if (d.cat == HOUSE) cost (sx, sy, "i_people", d.pop, true, 13.5f), U.icon ("i_coin", sx + 62, sy - 5, 23), U.text (sx + 75, sy, 13.5f, num (d.pay) + " / " + dur (d.time), C_INK, LEFT, TITLE);
			else if (d.cat == SHOP) U.icon ("i_coin", sx + 9, sy - 5, 23), U.text (sx + 22, sy, 13.5f, num (d.pay) + " / " + dur (d.time), C_INK, LEFT, TITLE), cost (X + cw - 62, sy, "i_people", d.pop, C.popul >= d.pop, 13.5f);
			else if (d.cat == FACTORY) U.icon (matIcon (d.out), sx + 9, sy - 5, 25), U.text (sx + 24, sy, 13.5f, fmt ("%d / %s", d.outN, dur (d.time).c_str ()), C_INK, LEFT, TITLE), cost (X + cw - 58, sy, "i_goods", d.goods, true, 13.5f);
			else if (d.cat == STORE) cost (sx, sy, "i_storage", d.goods, true, 13.5f);
			else if (d.cat == CIVIC || d.cat == WONDER) cost (sx, sy, "i_people", d.pop, true, 13.5f), U.text (X + cw - 12, sy, 13.5f, fmt ("+%d %%", d.bonus), C_GREEN, RIGHT, TITLE), U.icon ("i_coin", X + cw - 58, sy - 5, 23);
			else if (d.cat == DECOR) U.icon ("i_coin", sx + 9, sy - 5, 23), U.text (sx + 22, sy, 13.5f, fmt ("+%d %%", d.bonus), C_GREEN, LEFT, TITLE), U.text (X + cw - 12, sy, 13, fmt (tr ("à %d cases"), d.radius), C_SOFT, RIGHT);
			else U.text (X + cw / 2, sy, 13, tr ("à semer"), C_SOFT, CENTER);
			float mx = X + 12;
			bool any = false;
			for (int m = 0; m < NMAT; m++) if (d.mats[m]) { int n = d.cat == WONDER ? (d.mats[m] + 2) / 3 : d.mats[m]; cost (mx, Y + 197, matIcon (m), n, C.mats[m] >= n, 12.5f), mx += costW (n, 12.5f) + 5, any = true; }
			if (d.cat == WONDER && any) U.text (X + cw - 12, Y + 197, 13, "×3", C_SOFT, RIGHT, TITLE);
			bool ok = C.afford (id);
			if (U.button (X + 12, Y + ch - 42, cw - 24, 32, d.gems ? num (d.gems) : num (d.cost), ok ? C_GREEN : C_GREY, true, d.gems ? "i_gem" : "i_coin", 17)) {
				C.afford (id);
				if (ok) { P.close (), setBuild (id); U.unclip (); return; }
				toast (C.why, "i_cross"), U.click = "no";
			}
			if (g_wantDef == id && C.level <= 4) { U.unclip (); point (X + cw / 2, Y + ch - 26); U.clip (gx - 4, gy, gw + 6, gh); }
		}
		if (o && !lk && d.desc[0] && U.my < Y + 150) U.tip = tr (d.desc);
	}
	U.unclip ();
}

// --- les cultures -----------------------------------------------------------------------------------------------------

static void crops ()
{
	int n = 0;
	while (n < NCROPS && (n == 0 || CROPS[n - 1].level <= C.level)) n++;	// (la suivante, verrouillée, donne envie)
	float cw = 112, W = std::min (n * (cw + 8) + 26, U.w - 40), H = 176, x = U.w / 2 - W / 2, y = U.h - H - 14 + (1 - U.pop ((float) (P.t - P.panelT))) * 60;
	U.panel (x, y, W, H);
	U.text (U.w / 2, y + 23, 17, tr ("Que semer ?"), C_INK, CENTER, TITLE);
	if (U.round (x + W - 6, y + 6, 15, "i_cross", C_RED, "")) { P.close (); return; }
	for (int i = 0; i < n; i++) {
		const Crop &c = CROPS[i];
		float X = x + 17 + i * (cw + 8), Y = y + 34;
		bool lk = c.level > C.level, o = U.hot (X, Y, cw, 130);
		U.rect (X, Y, cw, 130, 14, lk ? 0xdde3ee : o ? 0xfff3cf : 0xffffff);
		if (i == P.crop && !lk) U.border (X, Y, cw, 130, 14, 3, C_GOLD);
		U.icon (("crop_" + std::string (c.id) + "_b").c_str (), X + cw / 2, Y + 34, 62, 0, 1, lk);
		U.fit (X + cw / 2, Y + 78, 14, cw - 8, tr (c.name), lk ? C_SOFT : C_INK, CENTER, TITLE);
		if (lk) { U.icon ("i_lock", X + cw / 2, Y + 34, 36), U.text (X + cw / 2, Y + 104, 13, fmt (tr ("Niveau %d"), c.level), C_SOFT, CENTER, TITLE); continue; }
		U.icon ("i_goods", X + 18, Y + 92, 22), U.text (X + 31, Y + 97, 13.5f, fmt ("+%d", c.goods), C_GREEN, LEFT, TITLE), U.text (X + cw - 8, Y + 97, 12.5f, dur (c.time), C_SOFT, RIGHT);
		U.icon ("i_coin", X + 34, Y + 114, 23), U.text (X + 48, Y + 119, 14, num (c.cost), C.coins >= c.cost ? C_INK : C_RED, LEFT, TITLE);
		if (U.area (X, Y, cw, 130)) { P.crop = i, setMode (M_PLANT), sfx ("click"); return; }
	}
}

// --- gare et port -----------------------------------------------------------------------------------------------------

static void trips (bool s)
{
	const Trip *T = s ? SHIPS : TRAINS; int n = s ? NSHIPS : NTRAINS;
	if (!frame (s ? tr ("Port") : tr ("Gare"), s ? "i_ship" : "i_train", 820, 560, s ? 0x2f7fc8 : 0xb8483a)) return;
	TripRun &r = s ? C.ship : C.train;
	float x = g_x + 22, y = g_y + 42, w = 776;
	if (r.id >= 0) {
		const Trip &t = T[r.id];
		U.rect (x, y, w, 62, 16, 0xfff3cf);
		U.icon (s ? "i_ship" : "i_train", x + 38, y + 30, 60);
		U.text (x + 78, y + 26, 17, fmt ("%s — %s", tr (t.name), tr (t.place)), C_INK, LEFT, TITLE);
		if (r.back ()) { U.text (x + 78, y + 47, 14, tr ("De retour, les soutes pleines !"), C_GREEN); if (U.button (x + w - 172, y + 13, 158, 36, tr ("Décharger"), C_GREEN, true, "i_chest")) { C.tripCollect (s), P.close (); return; } }
		else { double left = r.t1 - C.clock; U.bar (x + 78, y + 36, 440, 14, (float) (1 - left / std::max (1.0, r.t1 - r.t0)), C_BLUE); U.text (x + w - 20, y + 48, 17, dur (left), C_INK, RIGHT, TITLE); }
		y += 72;
	}
	float gh = g_y + 560 - 20 - y; gh = std::min (gh, U.h - 90 - (y - g_y));
	float so = U.scroll (s ? 201 : 200, x, y, w, gh, n * 82.0f);
	U.clip (x - 2, y, w + 4, gh);
	for (int i = 0; i < n; i++) {
		const Trip &t = T[i];
		float Y = y + i * 82 - so;
		if (Y > y + gh || Y < y - 82) continue;
		bool lk = t.level > C.level;
		U.rect (x, Y, w, 74, 15, lk ? 0xdde3ee : 0xffffff);
		static const char *VT[8] = { "loco_a", "loco_a", "loco_a", "loco_a", "loco_b", "loco_b", "loco_b", "loco_c" }, *VS[7] = { "ship_a", "ship_a", "ship_b", "ship_b", "ship_liner", "ship_b", "ship_liner" };
		U.icon (s ? VS[i] : VT[i], x + 42, Y + 37, 72, 0, 1, lk);
		U.text (x + 88, Y + 28, 17, tr (t.name), lk ? C_SOFT : C_INK, LEFT, TITLE);
		U.text (x + 88, Y + 53, 14, std::string (tr (t.place)) + " · " + dur (t.time), C_SOFT);
		if (lk) { U.icon ("i_lock", x + w - 118, Y + 37, 36), U.text (x + w - 92, Y + 43, 16, fmt (tr ("Niveau %d"), t.level), C_SOFT, LEFT, TITLE); continue; }
		float a = x + 330;
		U.text (a, Y + 24, 12.5f, tr ("Emporte"), C_SOFT);
		if (t.coins) cost (a, Y + 52, "i_coin", t.coins, C.coins >= t.coins, 16); else if (!t.goods) U.text (a, Y + 52, 14, "—", C_SOFT);
		if (t.goods) cost (a + (t.coins ? costW (t.coins, 16) + 6 : 0), Y + 52, "i_goods", t.goods, C.goods >= t.goods, 16);
		a = x + 490;
		U.text (a, Y + 24, 12.5f, tr ("Rapporte"), C_SOFT);
		if (t.rCoins) cost (a, Y + 52, "i_coin", t.rCoins, true, 16), a += costW (t.rCoins, 16) + 6;
		if (t.rGoods) cost (a, Y + 52, "i_goods", t.rGoods, true, 16), a += costW (t.rGoods, 16) + 6;
		if (t.rMatN) cost (a, Y + 52, matIcon (t.rMat), t.rMatN, true, 16), a += costW (t.rMatN, 16) + 6;
		if (t.rPermit) cost (a, Y + 52, "i_permit", t.rPermit, true, 16);
		if (U.button (x + w - 118, Y + 18, 104, 36, tr ("Partir"), C_GREEN, r.id < 0 && C.coins >= t.coins && C.goods >= t.goods)) { if (C.tripStart (s, i)) { P.close (); lookTo (C.b[(size_t) (s ? 2 : 1)].mid (), 7); U.unclip (); return; } }
	}
	U.unclip ();
}

// --- commandes --------------------------------------------------------------------------------------------------------

static void orders ()
{
	if (!frame (tr ("Commandes"), "i_orders", 860, 440, 0xc98a2e)) return;
	for (size_t i = 0; i < C.orders.size (); i++) {
		Order &o = C.orders[i];
		float x = g_x + 24 + (float) i * 274, y = g_y + 46, w = 264, h = 370;
		U.shadow (x, y, w, h, 16, 6, .16f, 3), U.rect (x, y, w, h, 16, 0xfffaf0);
		if (o.ready > C.clock) {
			U.icon ("i_clock", x + w / 2, y + 140, 90), U.text (x + w / 2, y + 220, 16, tr ("Prochaine commande dans"), C_SOFT, CENTER), U.text (x + w / 2, y + 250, 24, dur (o.ready - C.clock), C_INK, CENTER, TITLE);
			continue;
		}
		const Person &p = PEOPLE[o.who];
		U.pie (x + 46, y + 48, 32, 1, p.col), U.icon (G.model (p.model), x + 46, y + 45, 62, 0, 1, false, .35f);
		U.fit (x + 88, y + 45, 17, w - 100, tr (p.name), C_INK, LEFT, TITLE), U.fit (x + 88, y + 64, 13, w - 100, tr (p.role), C_SOFT);
		U.text (x + 18, y + 108, 13.5f, tr ("Il me faut"), C_SOFT);
		bool ok = true;
		auto line = [&] (float Y, const char *ic, const std::string &n, int have, int want) { U.icon (ic, x + 34, Y, 42), U.text (x + 60, Y + 5, 15, n, C_INK), U.text (x + w - 18, Y + 6, 17, fmt ("%s/%s", num (std::min (have, want)).c_str (), num (want).c_str ()), have >= want ? C_GREEN : C_RED, RIGHT, TITLE), ok &= have >= want; };
		line (y + 136, "i_goods", tr ("marchandises"), C.goods, o.goods);
		if (o.mat >= 0) line (y + 178, matIcon (o.mat), matName (o.mat), C.mats[o.mat], o.matN);
		U.rect (x + 14, y + 210, w - 28, 66, 12, 0xeaf6e6);
		float cx = x + 24;
		cost (cx, y + 238, "i_coin", o.coins, true, 17), cost (cx, y + 264, "i_star", o.xp, true, 14);
		if (o.gems) cost (cx + 120, y + 252, "i_gem", o.gems, true, 17);
		if (o.permits) cost (cx + 120, y + 252, "i_permit", o.permits, true, 17);
		if (U.button (x + 14, y + 290, w - 28, 38, tr ("Livrer"), C_GREEN, ok, "i_check")) { C.orderFill ((int) i), sfx ("built"); }
		if (U.button (x + 60, y + 336, w - 120, 24, tr ("Refuser"), C_GREY, true, nullptr, 13)) C.orderDrop ((int) i);
	}
}

// --- quêtes -----------------------------------------------------------------------------------------------------------

static void rewards (float cx, float y, int coins, int xp, int gems, int permits, int energy, float sz = 18)
{
	struct { const char *i; int n; } r[5] = { { "i_coin", coins }, { "i_star", xp }, { "i_gem", gems }, { "i_permit", permits }, { "i_energy", energy } };
	float w = 0;
	for (auto &a : r) if (a.n) w += costW (a.n, sz) + 14;
	float x = cx - w / 2 + 7;
	for (auto &a : r) if (a.n) cost (x, y, a.i, a.n, true, sz), x += costW (a.n, sz) + 14;
}

static void quest ()
{
	if (P.arg >= (int) C.quests.size ()) { P.close (); return; }
	const QuestRun q = C.quests[(size_t) P.arg];
	const Quest &k = QUESTS[q.q];
	const Person &p = PEOPLE[k.who];
	int nt = 0;
	for (auto &t : k.t) nt += t.text != nullptr;
	float H = 268 + nt * 50;
	if (!frame (tr (k.title), "i_quest", 640, H, p.col)) return;
	U.pie (g_x + 96, g_y + 112, 74, 1, p.col, 0.20f), U.icon (G.model (p.model), g_x + 96, g_y + 108, 156, 0, 1, false, .35f);
	U.rect (g_x + 186, g_y + 46, 428, 112, 18, 0xffffff), U.line (g_x + 176, g_y + 112, g_x + 192, g_y + 104, 14, 0xffffff);
	U.text (g_x + 204, g_y + 72, 16, fmt ("%s, %s", tr (p.name), tr (p.role)), p.col, LEFT, TITLE);
	U.para (g_x + 204, g_y + 80, 396, 16, tr (k.say), C_INK);
	float y = g_y + 186;
	for (int t = 0; t < 3; t++) if (k.t[t].text) {
		int n = C.questCount (q, t); bool d = n >= k.t[t].n;
		U.rect (g_x + 24, y, 592, 42, 13, d ? 0xe2f5de : 0xffffff);
		U.fit (g_x + 42, y + 27, 16, 360, tr (k.t[t].text), C_INK);
		if (d) U.icon ("i_check", g_x + 588, y + 21, 38); else U.bar (g_x + 420, y + 14, 110, 14, (float) n / (float) k.t[t].n, C_BLUE), U.text (g_x + 604, y + 27, 15, fmt ("%s/%s", num (n).c_str (), num (k.t[t].n).c_str ()), C_INK, RIGHT, TITLE);
		y += 50;
	}
	rewards (g_x + 190, y + 40, k.coins, k.xp, k.gems, k.permits, k.energy);
	bool rd = C.questReady (q);
	if (U.button (g_x + 400, y + 10, 214, 46, rd ? tr ("Merci !") : tr ("À l'ouvrage"), rd ? C_GREEN : C_BLUE, true, rd ? "i_gift" : nullptr, 19) || P.enter) {
		int i = P.arg;
		P.close ();
		if (rd) C.questClaim (i), confetti (60), sfx ("quest");
	}
	if (rd && C.level <= 2) point (g_x + 520, y + 40);
}

// --- collections, médailles, chiffres ---------------------------------------------------------------------------------

static void album ()
{
	if (!frame (tr ("Collections"), "i_album", 900, 590, C_PURPLE)) return;
	float x = g_x + 20, y = g_y + 38, w = 860, gh = std::min (590.0f, U.h - 60) - 58, so = U.scroll (300, x, y, w, gh, NCOLLS * 122.0f);
	static const char *FROM[8] = { "dans les maisons", "dans les commerces", "dans les champs", "avec les trains", "avec les bateaux", "sous les arbres et les rochers", "dans les services et merveilles", "dans les usines" };
	U.clip (x - 2, y, w + 4, gh);
	for (int c = 0; c < NCOLLS; c++) {
		const Collection &k = COLLS[c];
		float Y = y + 4 + c * 122 - so;
		if (Y > y + gh || Y < y - 122) continue;
		bool rd = C.collReady (c);
		U.rect (x, Y, w, 114, 16, rd ? 0xfff3cf : 0xffffff);
		U.fit (x + 18, Y + 28, 18, 200, tr (k.name), C_INK, LEFT, TITLE);
		U.para (x + 18, Y + 36, 190, 13, fmt (tr ("À trouver %s"), tr (FROM[c == 0 ? 0 : k.source])));
		U.text (x + 18, Y + 98, 13, fmt (tr ("Échangée %d fois"), C.collDone[(size_t) c]), C_SOFT);
		for (int i = 0; i < 5; i++) {
			int n = C.items[(size_t) (c * 5 + i)]; float X = x + 226 + i * 82;
			U.rect (X, Y + 12, 76, 90, 13, n ? 0xe9e1fb : 0xe3e8f1), U.icon (k.it[i].model, X + 38, Y + 46, 64, 0, n ? 1 : 0.35f, !n);
			U.fit (X + 38, Y + 95, 11, 72, tr (k.it[i].name), n ? C_INK : C_GREY, CENTER);
			if (n > 1) U.pie (X + 66, Y + 20, 11, 1, C_PURPLE), U.text (X + 66, Y + 24.5f, 12, fmt ("%d", n), 0xffffff, CENTER, TITLE);
		}
		float m = 1 + C.level * 0.12f;
		rewards (x + 750, Y + 36, (int) (k.coins * m), (int) (k.xp * m), 0, 0, 0, 14), rewards (x + 750, Y + 60, 0, 0, k.gems, k.permits, k.energy, 14);
		if (U.button (x + 662, Y + 70, 176, 34, tr ("Échanger"), C_GREEN, rd, "i_gift", 15)) C.collTrade (c), confetti (60), sfx ("quest");
	}
	U.unclip ();
}

static void medals ()
{
	if (!frame (tr ("Médailles"), "i_trophy", 900, 580, 0xd9a514)) return;
	float x = g_x + 20, y = g_y + 38, w = 860, gh = std::min (580.0f, U.h - 60) - 58, so = U.scroll (301, x, y, w, gh, (NMEDALS + 1) / 2 * 84.0f);
	static const uint32_t MC[4] = { 0xb8c2d4, 0xc9793a, 0x8fa0b8, 0xe0a50c };
	U.clip (x - 2, y, w + 4, gh);
	for (int i = 0; i < NMEDALS; i++) {
		const Medal &m = MEDALS[i];
		int t = C.medals[i], nx = std::min (t, 2);
		int64_t v = C.stats[m.stat];
		float X = x + (i & 1) * 432, Y = y + 4 + i / 2 * 84 - so;
		if (Y > y + gh || Y < y - 84) continue;
		U.rect (X, Y, 424, 76, 15, 0xffffff);
		U.pie (X + 42, Y + 38, 30, 1, MC[t]), U.pie (X + 42, Y + 38, 25, 1, t ? 0xfff6df : 0xe3e8f1), U.icon (m.icon, X + 42, Y + 38, 46, 0, 1, !t);
		U.fit (X + 84, Y + 25, 16.5f, 200, tr (m.name), C_INK, LEFT, TITLE);
		for (int s = 0; s < 3; s++) U.icon ("i_star", X + 350 + s * 26, Y + 20, 26, 0, s < t ? 1 : .5f, s >= t);
		U.bar (X + 84, Y + 34, 322, 12, t >= 3 ? 1 : (float) v / (float) m.n[nx], MC[t >= 3 ? 3 : t + 1]);
		U.fit (X + 84, Y + 65, 13, 320, t >= 3 ? fmt ("%s %s", num (v).c_str (), tr (m.text)) : fmt ("%s / %s %s", num (v).c_str (), num (m.n[nx]).c_str (), tr (m.text)), C_SOFT);
	}
	U.unclip ();
}

static void stats ()
{
	if (!frame (C.name, "i_chart", 860, 540, 0x2fb59a)) return;
	int cn[NCAT] = {}; double perH = 0;
	for (auto &q : C.b) if (q.def >= 0) { int c = q.D ().cat; cn[c]++; if (q.done () && q.D ().pay && q.D ().time) perH += C.incomeOf (q) * 3600.0 / q.D ().time; }
	float x = g_x + 24, y = g_y + 40;
	U.rect (x, y, 812, 74, 16, 0xffffff);
	U.icon ("i_wonder", x + 40, y + 36, 60), U.text (x + 80, y + 32, 22, tr (RANKS[C.rank].name), C_INK, LEFT, TITLE);
	if (C.rank + 1 < NRANKS) U.bar (x + 80, y + 44, 420, 14, (float) C.popul / (float) RANKS[C.rank + 1].pop, 0x2fb59a), U.text (x + 516, y + 57, 14, fmt (tr ("%s à %s habitants"), tr (RANKS[C.rank + 1].name), num (RANKS[C.rank + 1].pop).c_str ()), C_SOFT);
	else U.text (x + 80, y + 57, 14, tr ("Le plus haut rang : bravo !"), C_SOFT);
	y += 86;
	struct { const char *i, *n; std::string v; } l[10] = {
		{ "i_house", "Maisons", num (cn[HOUSE]) }, { "i_shop", "Commerces", num (cn[SHOP]) }, { "i_farm", "Champs", num (cn[FIELD]) }, { "i_factory", "Industrie", num (cn[FACTORY]) }, { "i_civic", "Services", num (cn[CIVIC]) },
		{ "i_coin", "Recettes possibles par heure", num ((int64_t) perH) }, { "i_smile", "Bonus de la ville", fmt ("+%d %%", C.bonus) }, { "i_land", "Terrains achetés", num (C.expansions) }, { "i_quest", "Quêtes accomplies", fmt ("%d / %d", (int) std::count (C.questDone.begin (), C.questDone.end (), 1), NQUESTS) }, { "i_clock", "Temps de jeu", dur (C.played) } };
	for (int i = 0; i < 10; i++) {
		float X = x + i / 5 * 412, Y = y + i % 5 * 34;
		U.rect (X, Y, 400, 29, 10, 0xffffff), U.icon (l[i].i, X + 20, Y + 14, 30), U.fit (X + 42, Y + 20, 14.5f, 240, tr (l[i].n), C_SOFT), U.text (X + 386, Y + 20, 15, l[i].v, C_INK, RIGHT, TITLE);
	}
	y += 184;
	U.rect (x, y, 812, 184, 16, 0xffffff);
	U.text (x + 18, y + 26, 15, tr ("Habitants, au fil du temps"), C_INK, LEFT, TITLE);
	size_t n = C.histPop.size ();
	float x0 = x + 64, x1 = x + 790, y0 = y + 164, y1 = y + 46;
	int mx = std::max (10, C.popul);
	for (int v : C.histPop) mx = std::max (mx, v);
	for (int i = 0; i <= 2; i++) { float Y = lerp (y0, y1, i / 2.0f); U.line (x0, Y, x1, Y, 1, C_LINE), U.text (x0 - 8, Y + 4, 12, num (mx * i / 2), C_SOFT, RIGHT); }
	auto pt = [&] (size_t i) { int v = i < n ? C.histPop[i] : C.popul; return v2 { lerp (x0, x1, (float) i / (float) std::max<size_t> (n, 1)), lerp (y0, y1, (float) v / (float) mx) }; };
	for (size_t i = 0; i < n; i++) { v2 a = pt (i), b = pt (i + 1); U.line (a.x, a.y, b.x, b.y, 3, 0x2fb59a); }
	v2 e = pt (n); U.pie (e.x, e.y, 6, 1, 0xffffff), U.pie (e.x, e.y, 4.5f, 1, 0x2fb59a);
}

// --- annonces ---------------------------------------------------------------------------------------------------------

static void rays (float cx, float cy, uint32_t c)
{
	for (int i = 0; i < 12; i++) { float a = i * PI / 6 + (float) P.t * 0.35f; U.line (cx + cosf (a) * 40, cy + sinf (a) * 40, cx + cosf (a) * 150, cy + sinf (a) * 150, 22, c, 0.16f); }
}

static void levelUp ()
{
	std::vector<int> v; std::vector<int> cr;
	for (int i = 1; i < NDEFS; i++) if (DEFS[i].level == P.arg && buildable (i)) v.push_back (i);
	for (int i = 0; i < NCROPS; i++) if (CROPS[i].level == P.arg) cr.push_back (i);
	int extra = 0;
	for (int i = 0; i < NTRAINS; i++) extra += TRAINS[i].level == P.arg;
	size_t n = std::min<size_t> (6, v.size () + cr.size ());
	float H = n ? 470 : 330;
	if (!frame (tr ("Niveau supérieur !"), nullptr, 680, H, C_ORANGE, false)) return;
	float cx = U.w / 2, k = U.pop ((float) (P.t - P.panelT) - 0.15f);
	rays (cx, g_y + 116, C_GOLD);
	U.icon ("i_star", cx, g_y + 116, 170 * k), U.text (cx, g_y + 138, 60 * std::max (.1f, k), fmt ("%d", P.arg), 0xffffff, CENTER, TITLE, 1, 0x9a5a00, 5);
	U.text (cx, g_y + 226, 15, tr ("Énergie rechargée"), C_SOFT, CENTER);
	rewards (cx, g_y + 256, 40 * P.arg, 0, P.arg % 5 ? 1 : 3, P.arg % 3 == 0, 0, 20);
	if (n) {
		U.text (cx, g_y + 292, 16, tr ("Débloqué"), C_INK, CENTER, TITLE);
		float w = 100, x = cx - (float) n * w / 2;
		for (size_t i = 0; i < n; i++, x += w) {
			bool b = i < v.size ();
			std::string m = b ? DEFS[v[i]].id : "crop_" + std::string (CROPS[cr[i - v.size ()]].id) + "_b";
			U.rect (x + 3, g_y + 302, w - 6, 98, 13, 0xffffff), U.icon (m.c_str (), x + w / 2, g_y + 342, 76), U.fit (x + w / 2, g_y + 392, 12, w - 12, tr (b ? DEFS[v[i]].name : CROPS[cr[i - v.size ()]].name), C_INK, CENTER);
		}
	}
	if (U.button (cx - 90, g_y + H - 58, 180, 44, tr ("Continuer"), C_GREEN, true, nullptr, 19) || P.enter) P.close ();
}

static void announce (const std::string &title, const char *ico, const std::string &big, const std::string &text, uint32_t col, int gems, int stars = 0)
{
	if (!frame (title, nullptr, 520, 370, col, false)) return;
	float cx = U.w / 2, k = U.pop ((float) (P.t - P.panelT) - 0.15f);
	rays (cx, g_y + 118, col);
	U.icon (ico, cx, g_y + 116, 150 * k);
	for (int s = 0; s < stars; s++) U.icon ("i_star", cx + (s - (stars - 1) * .5f) * 40, g_y + 196, 42);
	U.text (cx, g_y + 244, 24, big, C_INK, CENTER, TITLE), U.para (cx - 220, g_y + 252, 440, 15, text, C_SOFT, CENTER);
	if (gems) cost (cx - costW (gems, 18) / 2, g_y + 298, "i_gem", gems, true, 18);
	if (U.button (cx - 90, g_y + 312, 180, 42, tr ("Continuer"), C_GREEN, true, nullptr, 18) || P.enter) P.close ();
}

static void daily ()
{
	if (!frame (tr ("Cadeau du jour"), "i_gift", 780, 330, 0xe5487f, false)) return;
	int st = P.arg == C.day + 1 ? C.streak : 0;
	static const char *IC[5] = { "i_coin", "i_goods", "i_energy", "i_permit", "i_gem" };
	for (int i = 0; i < 7; i++) {
		int w, n = C.dailyGift (i, w), d = st % 7; float x = g_x + 24 + i * 105, y = g_y + 48;
		bool on = i == d, past = i < d;
		U.rect (x, y, 100, 150, 15, on ? 0xfff0c0 : 0xffffff);
		if (on) U.border (x, y, 100, 150, 15, 3.5f, C_GOLD);
		U.text (x + 50, y + 26, 14, fmt (tr ("Jour %d"), i + 1), on ? C_ORANGE : C_SOFT, CENTER, TITLE);
		U.icon (IC[w], x + 50, y + 76, on ? 82 : 66, 0, past ? .5f : 1, past), U.text (x + 50, y + 136, 17, num (n), C_INK, CENTER, TITLE);
		if (past) U.icon ("i_check", x + 78, y + 100, 40);
	}
	U.text (U.w / 2, g_y + 226, 15, tr ("Revenez chaque jour : le septième cadeau est le plus beau."), C_SOFT, CENTER);
	if (U.button (U.w / 2 - 100, g_y + 252, 200, 46, tr ("Merci !"), C_GREEN, true, "i_gift", 19) || P.enter) C.daily (P.arg), sfx ("quest"), P.close ();
}

// --- petits panneaux --------------------------------------------------------------------------------------------------

static void energy ()
{
	if (!frame (tr ("Énergie"), "i_energy", 520, 330, 0xe0a80e)) return;
	U.icon ("i_battery", g_x + 90, g_y + 130, 130);
	U.para (g_x + 174, g_y + 58, 320, 15.5f, tr ("Chaque récolte, chaque coup de marteau demande 1 énergie. Elle revient toute seule, même quand vous ne jouez pas."), C_INK);
	double full = (C.energyMax () - C.energy) * 20.0 - (C.clock - C.energyT);
	U.text (g_x + 174, g_y + 168, 15, C.energy >= C.energyMax () ? std::string (tr ("Elle est pleine.")) : fmt (tr ("Pleine dans %s"), dur (full).c_str ()), C_SOFT);
	if (U.button (g_x + 24, g_y + 212, 230, 44, fmt (tr ("Remplir : %d"), 3), C_PURPLE, C.gems >= 3, "i_gem", 17)) { if (C.buyEnergy ()) P.close (); }
	if (U.button (g_x + 266, g_y + 212, 230, 44, tr ("Mode détente"), 0x2fb59a, true, "i_smile", 17)) C.relax = true, P.close (), toast (tr ("Énergie illimitée : bâtissez à votre rythme."), "i_smile");
	U.text (U.w / 2, g_y + 288, 13, tr ("Le mode détente rend l'énergie illimitée. Menu, Réglages pour revenir."), C_SOFT, CENTER);
}

static void shopMat ()
{
	if (!frame (tr ("Matériaux"), "i_brick", 640, 350, 0xb8683a)) return;
	U.para (g_x + 30, g_y + 40, 580, 14.5f, tr ("Les usines les fabriquent avec des marchandises ; les trains et les bateaux en rapportent. En dépannage, contre une gemme :"), C_SOFT, CENTER);
	for (int m = 0; m < NMAT; m++) {
		static const int N[NMAT] = { 10, 8, 10, 8 }, PR[NMAT] = { 1, 1, 2, 2 };
		float x = g_x + 24 + m * 150, y = g_y + 100;
		U.rect (x, y, 142, 214, 15, 0xffffff), U.icon (matIcon (m), x + 71, y + 58, 100), U.text (x + 71, y + 126, 17, matName (m), C_INK, CENTER, TITLE), U.text (x + 71, y + 148, 14, fmt (tr ("en réserve : %d"), C.mats[m]), C_SOFT, CENTER);
		if (U.button (x + 12, y + 164, 118, 36, fmt ("+%d : %d", N[m], PR[m]), C_PURPLE, C.gems >= PR[m], "i_gem", 15)) C.buyMat (m, N[m]);
	}
}

static void confirm ()
{
	if (P.confirm < 0 || P.confirm >= (int) C.b.size () || C.b[(size_t) P.confirm].def < 0) { P.close (); return; }
	const Bld &q = C.b[(size_t) P.confirm];
	if (!frame (tr ("Démolir ?"), "i_bulldoze", 460, 270, C_RED)) return;
	U.icon (q.D ().id, g_x + 90, g_y + 116, 130);
	U.fit (g_x + 170, g_y + 86, 19, 270, tr (q.D ().name), C_INK, LEFT, TITLE);
	U.para (g_x + 170, g_y + 96, 270, 14.5f, fmt (tr ("Vous récupérez %s pièces. Les matériaux sont perdus."), num (q.D ().cost / 4).c_str ()));
	if (U.button (g_x + 24, g_y + 200, 200, 44, tr ("Démolir"), C_RED, true, nullptr, 17)) { int i = P.confirm; P.close (); if (!C.sell (i)) toast (C.why, "i_cross"); }
	if (U.button (g_x + 236, g_y + 200, 200, 44, tr ("Garder"), C_BLUE, true, nullptr, 17)) P.close ();
}

static void welcome ()
{
	if (!frame (tr ("Bienvenue !"), "i_smile", 660, 370, PEOPLE[0].col, false)) return;
	U.icon (G.model ("girl_b"), g_x + 108, g_y + 150, 210, 0, 1, false, .35f);
	U.text (g_x + 220, g_y + 66, 19, tr ("Léa, adjointe au maire"), PEOPLE[0].col, LEFT, TITLE);
	U.para (g_x + 220, g_y + 76, 410, 16.5f, fmt (tr ("Bonjour ! La mairie de %s est bâtie, une famille est installée et deux champs poussent déjà. Le reste de la vallée, c'est à vous de l'inventer.\n\nMes amis et moi vous donnerons des idées : touchez nos portraits, à gauche. Un train et un bateau attendront bientôt vos ordres."), C.name.c_str ()), C_INK);
	if (U.button (U.w / 2 - 20, g_y + 302, 220, 48, tr ("Au travail !"), C_GREEN, true, "i_hammer", 19) || P.enter) P.close ();
}

static void help ()
{
	if (!frame (tr ("Comment jouer"), "i_quest", 880, 560, C_BLUE)) return;
	static const struct { const char *i, *t, *s; } K[8] = {
		{ "i_house", "Des maisons", "Elles amènent des habitants et paient un loyer. Une route doit les toucher." },
		{ "i_farm", "Des champs", "Semez, attendez, récoltez : les marchandises remplissent vos réserves." },
		{ "i_shop", "Des commerces", "Livrez-leur des marchandises, puis encaissez la recette." },
		{ "i_civic", "Des services", "Écoles, poste, hôpital… : ils font de la place pour plus d'habitants." },
		{ "i_factory", "Des matériaux", "Usines, trains et bateaux donnent bois, brique, verre et acier." },
		{ "i_star", "Des étoiles", "Un clic droit (ou un appui long) sur un bâtiment ouvre sa fiche : améliorez-le." },
		{ "i_decor", "Des décors", "Chaque décor augmente les recettes des bâtiments voisins." },
		{ "i_land", "Des terrains", "Agrandissez la ville contre des pièces et des permis." } };
	for (int i = 0; i < 8; i++) {
		float x = g_x + 22 + (i & 1) * 422, y = g_y + 40 + i / 2 * 94;
		U.rect (x, y, 414, 86, 15, 0xffffff), U.icon (K[i].i, x + 42, y + 42, 68), U.text (x + 86, y + 28, 17, tr (K[i].t), C_INK, LEFT, TITLE), U.para (x + 86, y + 34, 316, 14, tr (K[i].s));
	}
	U.para (g_x + 30, g_y + 428, 820, 14, tr ("Souris : tirer pour se déplacer, molette pour zoomer, clic pour agir ; bouton tenu, passez sur plusieurs récoltes à la suite.\nClavier : flèches se déplacer, A et E tourner la vue, B construire, T route, M déplacer, X démolir, L terrains, C commandes, O collections, R tourner un bâtiment, P photo, F9 plein écran, Échap menu."), C_SOFT);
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
	if (!frame (tr ("Réglages"), "i_gear", 540, 480, 0x6b7a99)) return;
	Options o = P.o;
	static const char *Q[4] = { "Légère", "Moyenne", "Belle", "Superbe" }, *D[3] = { "Jour et nuit", "Toujours le jour", "Toujours la nuit" }, *S[3] = { "Petits", "Normaux", "Grands" };
	float y = g_y + 44;
	setRow (y, "Qualité de l'image", P.o.quality, 0, 3, tr (Q[P.o.quality])), y += 52;
	setRow (y, "Effets sonores", P.o.sound, 0, 10, P.o.sound ? fmt ("%d0 %%", P.o.sound) : std::string (tr ("Coupés"))), y += 52;
	setRow (y, "Musique", P.o.music, 0, 10, P.o.music ? fmt ("%d0 %%", P.o.music) : std::string (tr ("Coupée"))), y += 52;
	setRow (y, "Textes et boutons", P.o.ui, 0, 2, tr (S[P.o.ui])), y += 52;
	setRow (y, "Lumière", P.o.day, 0, 2, tr (D[P.o.day])), y += 52;
	if (P.screen == 1) { int r = C.relax; setRow (y, "Énergie", r, 0, 1, r ? tr ("Illimitée (détente)") : tr ("Normale")); C.relax = r; } else U.text (U.w / 2, y + 28, 13.5f, tr ("L'énergie illimitée se règle dans une partie."), C_SOFT, CENTER);
	if (o.quality != P.o.quality) applyQuality ();
	if (memcmp (&o, &P.o, sizeof o)) saveOptions ();
	if (U.button (g_x + 150, g_y + 420, 240, 42, tr ("Terminé"), C_GREEN, true, nullptr, 17)) { P.close (); if (P.screen == 1) P.open (PN_MENU); }
}

static void menu ()
{
	if (!frame (tr ("Menu"), "i_gear", 380, 424, 0x6b7a99)) return;
	float x = g_x + 50, y = g_y + 48;
	auto b = [&] (const char *t, uint32_t c, const char *ic) { bool r = U.button (x, y, 280, 46, tr (t), c, true, ic, 18); y += 58; return r; };
	if (b ("Reprendre", C_GREEN, "i_check")) P.close ();
	if (b ("Réglages", C_BLUE, "i_gear")) P.open (PN_OPTIONS);
	if (b ("Comment jouer", C_BLUE, "i_quest")) P.open (PN_HELP);
	if (b ("Statistiques", 0x2fb59a, "i_chart")) P.open (PN_STATS);
	if (b ("Plein écran", C_PURPLE, "i_land")) askFull ();
	if (b ("Écran titre", C_RED, "i_house")) toTitle ();
}

// --- l'écran titre ----------------------------------------------------------------------------------------------------

static SlotInfo g_slot[3];
static bool g_slotsRead;

static void newCity ()
{
	if (!frame (tr ("Nouvelle ville"), "i_land", 500, 250, C_GREEN)) { P.typing = false; return; }
	U.text (g_x + 34, g_y + 66, 16, tr ("Son nom"), C_SOFT);
	U.rect (g_x + 30, g_y + 78, 440, 50, 14, 0xffffff), U.border (g_x + 30, g_y + 78, 440, 50, 14, 2.5f, C_BLUE);
	float w = U.text (g_x + 48, g_y + 110, 22, P.input, C_INK, LEFT, TITLE);
	if (fmodf ((float) P.t, 1) < .55f) U.rect (g_x + 50 + w, g_y + 90, 2.5f, 26, 1, C_BLUE);
	if (U.button (g_x + 150, g_y + 168, 200, 48, tr ("Fonder"), C_GREEN, !P.input.empty (), "i_hammer", 19) || (P.enter && !P.input.empty ())) { P.typing = false, g_slotsRead = false; startNew (P.arg, P.input); }
}

static void delCity ()
{
	if (!frame (tr ("Effacer cette ville ?"), "i_bulldoze", 460, 230, C_RED)) return;
	U.para (g_x + 30, g_y + 56, 400, 17, fmt (tr ("« %s » sera perdue pour toujours."), g_slot[P.arg].name.c_str ()), C_INK, CENTER);
	if (U.button (g_x + 24, g_y + 152, 200, 46, tr ("Effacer"), C_RED, true, nullptr, 17)) remove (slotPath (P.arg).c_str ()), g_slotsRead = false, P.close ();
	if (U.button (g_x + 236, g_y + 152, 200, 46, tr ("Garder"), C_BLUE, true, nullptr, 17)) P.close ();
}

static void title ()
{
	if (!g_slotsRead) { for (int i = 0; i < 3; i++) g_slot[i] = slotInfo (i); g_slotsRead = true; }
	U.blocked = P.panel != PN_NONE;
	U.fade (0, U.h * 0.40f, U.w, U.h * 0.60f, 0x0b1c40, 0, 0.72f);
	static const char *N = "Korinville"; static const uint32_t K[5] = { 0xffc62e, 0xff7a59, 0x5fd06a, 0x4fb4ff, 0xc08bff };
	float sz = 118, w = U.width (N, sz, TITLE), x = U.w / 2 - w / 2;
	for (int i = 0; N[i]; i++) {
		std::string c (1, N[i]); float y = 178 + sinf ((float) P.t * 1.6f + i * 0.55f) * 6;
		U.text (x + 3, y + 8, sz, c, 0x0b1c40, LEFT, TITLE, 0.45f, 0x0b1c40, 10), U.text (x, y, sz, c, K[i % 5], LEFT, TITLE, 1, 0xffffff, 9);
		x += U.width (c, sz, TITLE);
	}
	U.text (U.w / 2, 232, 21, tr ("Votre vallée, votre ville"), 0xffffff, CENTER, TITLE, 1, C_NIGHT, 2.4f);
	float cw = 262, y = U.h - 312;
	for (int i = 0; i < 3; i++) {
		float X = U.w / 2 + (i - 1.5f) * (cw + 18) + 9;
		SlotInfo &s = g_slot[i];
		bool o = U.hot (X, y, cw, 196);
		U.shadow (X, y, cw, 196, 22, 16, .4f), U.rect (X - 3, y - 3, cw + 6, 202, 24, o ? C_GOLD : 0xffffff), U.rect (X, y, cw, 196, 21, 0xf7f9fe, 1, 0xe4ecf8);
		if (!s.used) {
			U.icon ("i_land", X + cw / 2, y + 62, 100), U.text (X + cw / 2, y + 128, 18, tr ("Nouvelle ville"), C_INK, CENTER, TITLE);
			if (U.button (X + 36, y + 144, cw - 72, 40, tr ("Fonder"), C_GREEN, true, "i_hammer", 17)) P.arg = i, P.panel = PN_NEW, P.panelT = P.t, P.input = "Korinville", P.typing = true;
			continue;
		}
		if (s.bad) { U.icon ("i_cross", X + cw / 2, y + 60, 70), U.para (X + 20, y + 96, cw - 40, 14, tr ("Cette sauvegarde est abîmée ; le fichier est resté en place."), C_SOFT, CENTER); }
		else {
			U.icon ("civ_townhall", X + 52, y + 54, 96), U.fit (X + 104, y + 42, 20, cw - 140, s.name, C_INK, LEFT, TITLE), U.text (X + 104, y + 64, 14, tr (RANKS[s.rank].name), C_SOFT);
			cost (X + 24, y + 118, "i_star", s.level, true, 16), cost (X + 96, y + 118, "i_people", s.pop, true, 16), U.icon ("i_clock", X + 186, y + 112, 27), U.fit (X + 202, y + 118, 13, 54, dur (s.played), C_INK, LEFT, TITLE);
			if (U.button (X + 24, y + 140, cw - 48, 44, tr ("Jouer"), i == P.slot ? C_GREEN : C_BLUE, true, "i_check", 19)) { g_slotsRead = false; if (!startLoad (i)) sfx ("no"); return; }
		}
		if (U.round (X + cw - 20, y + 20, 13, "i_cross", C_GREY, tr ("Effacer"))) P.arg = i, P.panel = PN_DELETE, P.panelT = P.t;
	}
	float bx = U.w / 2 - 252;
	if (U.button (bx, U.h - 78, 160, 42, tr ("Réglages"), C_BLUE, true, "i_gear", 16)) P.panel = PN_OPTIONS, P.panelT = P.t;
	if (U.button (bx + 172, U.h - 78, 160, 42, tr ("Comment jouer"), C_PURPLE, true, nullptr, 16)) P.panel = PN_HELP, P.panelT = P.t;
	if (U.button (bx + 344, U.h - 78, 160, 42, tr ("Quitter"), C_RED, true, nullptr, 16)) askQuit ();
	U.text (U.w - 14, U.h - 12, 12, tr ("Modèles 3D : Kenney (CC0) et Korin"), 0xffffff, RIGHT, BODY, 0.75f);
	U.blocked = false;
}

void panels ()
{
	if (P.screen == 0) { g_g.on = false; title (); }
	if (P.panel == PN_NONE) return;
	if (P.modal ()) g_g.on = false, guideWorld ();
	switch (P.panel) {
	case PN_SHOP: shop (); break;
	case PN_CROPS: crops (); break;
	case PN_TRAIN: trips (false); break;
	case PN_SHIP: trips (true); break;
	case PN_ORDERS: orders (); break;
	case PN_QUEST: quest (); break;
	case PN_ALBUM: album (); break;
	case PN_MEDALS: medals (); break;
	case PN_STATS: stats (); break;
	case PN_MENU: menu (); break;
	case PN_HELP: help (); break;
	case PN_LEVEL: levelUp (); break;
	case PN_MEDAL: announce (tr ("Médaille !"), MEDALS[P.arg].icon, tr (MEDALS[P.arg].name), fmt ("%s %s", num (MEDALS[P.arg].n[P.arg2 - 1]).c_str (), tr (MEDALS[P.arg].text)), 0xd9a514, P.arg2, P.arg2); break;
	case PN_RANK: announce (tr ("La ville grandit !"), "civ_townhall", fmt ("%s : %s", C.name.c_str (), tr (RANKS[P.arg].name)), fmt (tr ("%s habitants ont choisi de vivre ici."), num (C.popul).c_str ()), 0x2fb59a, RANKS[P.arg].gems); break;
	case PN_DAILY: daily (); break;
	case PN_ENERGY: energy (); break;
	case PN_SHOPMAT: shopMat (); break;
	case PN_CONFIRM: confirm (); break;
	case PN_WELCOME: welcome (); break;
	case PN_NEW: newCity (); break;
	case PN_OPTIONS: options (); break;
	case PN_DELETE: delCity (); break;
	default: P.panel = PN_NONE; break;
	}
	if (P.modal ()) guideHand ();
}

}
