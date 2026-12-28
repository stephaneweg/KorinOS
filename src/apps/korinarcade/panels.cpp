// panels.cpp -- Korin Arcade : le tableau de bord et les panneaux (state.h). Tout est redessiné à chaque image (ui.h).
#include "state.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>

namespace kv {

static const char *DAYS[7] = { "Lundi", "Mardi", "Mercredi", "Jeudi", "Vendredi", "Samedi", "Dimanche" };
constexpr uint32_t C_PINK = 0xe0489a, C_TEAL = 0x1fa7a0, C_SLATE = 0x6b7a99;

// --- la main qui montre (l'apprentissage) -----------------------------------------------------------------------------

struct Guide { bool on = false; float x = 0, y = 0; };
static Guide g_g;
static int g_wantTab = -1, g_wantDef = -1;		// ce que la quête en cours demande dans le catalogue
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
	for (int k = 0; k < 3 && !g; k++) if (QUESTS[q.q].g[k].text && A.value (QUESTS[q.q].g[k], &q, k) < QUESTS[q.q].g[k].n) g = &QUESTS[q.q].g[k];
	if (!g) { if (P.panel == PN_NONE && P.mode == M_SELECT) point (46, 112); return; }
	bool build = false;
	switch (g->stat) {
	case ST_PLACED: g_wantTab = TB_ARCADE, g_wantDef = defOf ("cab_shoot"), build = true; break;
	case ST_DECOR: g_wantTab = TB_DECOR, g_wantDef = defOf ("plant_a"), build = true; break;
	case S_HAVE: g_wantDef = defOf (g->what), g_wantTab = DEFS[g_wantDef].cat == K_SNACK ? TB_SNACK : TB_DECOR, build = true; break;
	case S_ROOM: g_wantTab = TB_ROOM, build = A.money >= A.roomCost (g->what[0] - '0'); break;
	case ST_COLLECT: case S_COMBO: if (P.panel == PN_NONE) for (size_t i = 0; i < A.items.size (); i++) if (A.items[i].def >= 0 && A.items[i].boxN > 1 && pointAt ((int) i)) return; break;
	case ST_REPAIR: if (P.panel == PN_NONE) for (size_t i = 0; i < A.items.size (); i++) if (A.items[i].state == 1 && pointAt ((int) i)) return; break;
	case ST_CLEAN: if (P.panel == PN_NONE && !A.trash.empty ()) { v2 p = screenOf (W.at (A.trash[0].p)); point (p.x, p.y); } break;
	default: break;
	}
	if (build && P.panel == PN_NONE && P.mode == M_SELECT) point (U.w - 54, U.h - 54);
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

// --- les fiches -------------------------------------------------------------------------------------------------------

static void close_ (float x, float y) { if (U.round (x, y, 14, "i_crossw", C_RED, "")) P.sel = P.selG = -1; }

static void itemCard ()
{
	if ((size_t) P.sel >= A.items.size () || A.items[(size_t) P.sel].def < 0) { P.sel = -1; return; }
	Item &q = A.items[(size_t) P.sel];
	const Def &d = q.D ();
	bool mach = q.machine (), shop = q.shop ();
	const char *txt = q.rare >= 0 ? RARES[q.rare].text : d.text;
	float dh = *txt ? U.para (0, 0, 300, 13.5f, tr (txt), 0, LEFT, false) : 0;
	int lines = mach ? 7 + (d.fam != F_NONE) : shop ? 7 : d.seat == S_COUNTER || d.seat == S_SERVE ? 2 : 1;
	float H_ = 122 + dh + (float) lines * 24 + (mach ? 92 : 0) + 58, w = 336, x = U.w - w - 86, y = std::max (96.0f, std::min (112.0f, U.h - H_ - 80));
	U.panel (x, y, w, H_);
	uint32_t col = mach ? FAMS[d.fam].col : d.cat == K_SNACK ? C_ORANGE : d.cat == K_DECOR ? C_TEAL : C_PURPLE;
	col = ((col >> 16 & 255) * 3 / 4) << 16 | ((col >> 8 & 255) * 3 / 4) << 8 | (col & 255) * 3 / 4;
	U.rect (x, y, w, 100, 20, col), U.rect (x, y + 60, w, 40, 0, col);
	U.pie (x + 56, y + 50, 44, 1, 0xffffff, .28f);
	U.icon (W.modelOf (q), x + 56, y + 48, 100, W.variantOf (q));
	U.fit (x + 108, y + 42, 21, w - 146, A.itemName (q), 0xffffff, LEFT, TITLE, 1, C_NIGHT, 1.4f);
	std::string sub = q.game >= 0 ? fmt (tr ("%s · note %s"), tr (GENRES[A.games[(size_t) q.game].genre].name), note (A.games[(size_t) q.game].score).c_str ()) : q.rare >= 0 ? fmt (tr ("Rareté de %d"), RARES[q.rare].year) : mach ? tr (FAMS[d.fam].name) : "";
	U.fit (x + 108, y + 70, 14, w - 130, sub, 0xffffff, LEFT, BODY, .9f);
	close_ (x + w - 22, y + 22);
	if (P.sel < 0) return;
	if (mach || shop) { if (U.round (x + w - 22, y + 56, 14, "i_bolt", q.off ? C_SLATE : C_GREEN, tr (q.off ? "La rallumer" : "L'éteindre : elle ne consomme plus, et personne n'y joue"))) A.setOff (P.sel, !q.off), sfx ("click"); }
	float X = x + 18, Y = y + 112;
	if (dh > 0) Y += U.para (X, Y, 300, 13.5f, tr (txt)) + 16; else Y += 8;
	if (mach || shop) {
		if (mach) stat (X, Y, 300, "i_star", tr ("Amusement"), fmt ("%d", (int) A.fun (q)), A.fun (q) > 90 ? C_GREEN : C_INK), Y += 24;
		stat (X, Y, 300, "i_coin", tr (mach ? "Prix d'une partie" : "Prix"), num (A.priceOf (q))), Y += 24;
		stat (X, Y, 300, "i_clock", tr ("Aujourd'hui"), fmt (tr ("%d parties, %s"), q.playsToday, num (q.today).c_str ())), Y += 24;
		stat (X, Y, 300, "i_box", tr ("Dans la caisse"), fmt ("%s (%d/%d)", num (q.box).c_str (), q.boxN, A.boxCap ())), Y += 24;
		if (mach) stat (X, Y, 300, "i_wrench", tr ("Usure"), fmt ("%d %%", (int) (q.wear * 100)), q.wear > .5f ? C_RED : C_INK), Y += 24;
		if (mach && d.fam) stat (X, Y, 300, FAMS[d.fam].icon, q.corner >= 0 ? tr (FAMS[d.fam].corner) : tr ("Coin à thème"), q.corner >= 0 ? "+20 %" : tr ("4 côte à côte"), q.corner >= 0 ? C_GREEN : C_SOFT), Y += 24;
		stat (X, Y, 300, "i_bolt", tr ("Puissance"), q.off ? std::string (tr ("éteinte")) : dec (kvaOf (q.def), 1) + " kVA"), Y += 24;
		int64_t net = A.netOf (q); stat (X, Y, 300, "i_stats", tr ("Net du jour, tout payé"), signedNum (net), net < 0 ? C_RED : 0x2b8a36); if (U.hot (X, Y - 16, 300, 22)) U.tip = fmt (tr ("Courant et entretien déduits\nHier : %s"), signedNum ((int64_t) q.net).c_str ()); Y += 24;
		if (shop) { int g = Hall::goodOfItem (q); stat (X, Y, 300, "i_box", tr ("En stock"), num (A.have (g)), A.have (g) ? C_INK : C_RED), Y += 24; }
	} else if (d.seat == S_COUNTER) stat (X, Y, 300, "i_food", tr ("Plats à la carte"), fmt ("%d / 6", A.readyN ())), Y += 24, stat (X, Y, 300, "i_coin", tr ("Aujourd'hui"), num (q.today)), Y += 24;
	else if (d.seat == S_SERVE) stat (X, Y, 300, "i_gift", tr ("Lots en vitrine"), fmt ("%d / %d", A.shelfN (), A.shelfMax ())), Y += 24, stat (X, Y, 300, "i_tick", tr ("Lots remis"), num (q.plays)), Y += 24;
	else { if (d.beauty) stat (X, Y, 300, "i_heart", tr ("Charme"), fmt ("+%d", d.beauty)); Y += 24; }
	if (mach) {
		static const char *N[3] = { "Écran", "Son", "Monnayeur" }, *T[3] = { "Écran neuf : +14 % d'amusement", "Haut-parleurs : +8 % d'amusement, et on l'entend de loin", "Monnayeur rapide : +18 % par partie" };
		U.text (X, Y + 2, 14, tr ("Améliorer"), C_INK, LEFT, TITLE);
		for (int s = 0; s < 3; s++) {
			int64_t c; int pc = A.upCost (q, s, c); float bx = X + (float) s * 102;
			bool has = q.up >> s & 1, o = U.hot (bx, Y + 10, 96, 68);
			U.rect (bx, Y + 10, 96, 68, 13, has ? 0xdff5e1 : o ? 0xfff3cf : 0xffffff);
			U.fit (bx + 48, Y + 28, 13.5f, 88, tr (N[s]), has ? 0x2b8a36 : C_INK, CENTER, TITLE);
			if (has) U.icon ("i_check", bx + 48, Y + 54, 34);
			else {
				cost (bx + 8, Y + 48, "i_parts", pc, A.parts >= pc, 12.5f), cost (bx + 8, Y + 68, "i_coin", c, A.money >= c, 12.5f);
				if (U.area (bx, Y + 10, 96, 68) && !A.upgrade (P.sel, s)) fail ();
			}
			if (o) U.tip = tr (T[s]);
		}
		Y += 92;
	}
	float by = y + H_ - 46;
	if (U.button (X, by, 70, 32, tr ("Bouger"), C_BLUE, true, nullptr, 13.5f)) { int s = P.sel; setMode (M_MOVE), P.held = s, W.hidden = s, P.rot = A.items[(size_t) s].r, P.rotLock = false, P.moveOnce = true; return; }
	if (U.button (X + 76, by, 70, 32, tr ("Ranger"), C_PURPLE, true, nullptr, 13.5f)) { A.store (P.sel), P.sel = -1; return; }
	if (U.hot (X + 76, by, 70, 32)) U.tip = tr ("Dans la réserve, à reposer quand vous voulez");
	if (U.button (X + 152, by, 70, 32, tr ("Vendre"), C_RED, true, nullptr, 13.5f)) { A.sell (P.sel), P.sel = -1; return; }
	if (U.hot (X + 152, by, 70, 32)) U.tip = fmt (tr ("Vous récupérez %s"), num (A.resale (q)).c_str ());
	if (mach) { if (U.button (X + 228, by, 72, 32, fmt ("+%d", A.recycleParts (q)), C_SLATE, q.game < 0 && q.rare < 0, "i_parts", 13.5f)) { A.recycle (P.sel), P.sel = -1; return; } if (U.hot (X + 228, by, 72, 32)) U.tip = tr ("Recycler : la démonter contre des pièces détachées"); }
	else if (d.seat == S_COUNTER) { if (U.button (X + 228, by, 72, 32, tr ("Carte"), C_ORANGE, true, nullptr, 13.5f)) P.open (PN_SNACK); }
	else if (d.seat == S_SERVE) { if (U.button (X + 228, by, 72, 32, tr ("Lots"), C_PINK, true, nullptr, 13.5f)) P.open (PN_PRIZES); }
	else if (!strcmp (d.id, "desk")) { if (U.button (X + 228, by, 72, 32, tr ("Studio"), C_PURPLE, true, nullptr, 13.5f)) P.open (PN_STUDIO); }
	else if (!strcmp (d.id, "bench")) { if (U.button (X + 228, by, 72, 32, tr ("Atelier"), C_SLATE, true, nullptr, 13.5f)) P.open (PN_MARKET); }
}

static void guestCard ()
{
	const Guest *g = A.guest (P.selG);
	if (!g || !g->inside) { P.selG = -1; return; }
	const TypeDef &T = TYPES[g->type];
	float w = 300, h = 226, x = U.w - w - 86, y = 112;
	U.panel (x, y, w, h);
	personPic (g->model, g->variant, x + 54, y + 58, 100);
	U.text (x + 106, y + 38, 20, g->person >= 0 ? tr (PEOPLE[g->person].name) : FIRST[g->first], C_INK, LEFT, TITLE);
	U.text (x + 106, y + 58, 14, tr (T.name), C_SOFT);
	U.icon (g->mood > 72 ? "i_happy" : g->mood > 42 ? "i_soso" : "i_sad", x + 118, y + 80, 28), U.bar (x + 138, y + 73, 140, 13, g->mood / 100, g->mood > 72 ? C_GREEN : g->mood > 42 ? C_GOLD : C_RED);
	const char *s = g->st == GS_PLAY ? "« Encore une, et j'arrête. »" : g->st == GS_WAIT ? "« C'est bientôt mon tour ? »" : g->st == GS_EAT ? "« Miam. »" : g->st == GS_ORDER ? "« Une petite faim… »" : g->hunger > .7f ? "« J'ai un creux. »" : g->tickets > 60 ? "« Regardez tous ces tickets ! »" : g->mood < 42 ? "« Bof… »" : g->money < 5 ? "« Je n'ai plus un sou. »" : "« À quoi je joue, maintenant ? »";
	U.text (x + 18, y + 118, 14.5f, tr (s), C_INK);
	stat (x + 16, y + 142, w - 32, "i_coin", tr ("Dans sa poche"), num ((int64_t) g->money)), stat (x + 16, y + 164, w - 32, "i_tick", tr ("Tickets"), num (g->tickets));
	U.fit (x + 18, y + 190, 13, w - 36, std::string (tr ("Aime : ")) + tr (T.likes), C_SOFT), U.fit (x + 18, y + 209, 13, w - 36, std::string (tr ("Déteste : ")) + tr (T.hates), C_SOFT);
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
	U.bar (94, 36, 74, 12, A.level >= A.maxLevel () ? 1 : (float) A.xp / (float) A.need (A.level), 0xff62c0, 0x0f1a33);
	stars (182, 42, 15, A.star, 5);
	U.icon ("i_star", 48, 38, 80 + px * 14);
	U.text (48, 47, 24, fmt ("%d", A.level), 0xffffff, CENTER, TITLE, 1, 0x9a5a00, 3);
	P.hudPos[2] = { 48, 38 };
	if (U.hot (10, 10, 240, 54)) U.tip = fmt ("%s — %s\n", A.name.c_str (), tr (STARS[A.star - 1].name)) + (A.level >= 30 ? std::string (tr ("Niveau maximal")) : A.level >= A.maxLevel () ? std::string (tr ("Une étoile de plus débloque les niveaux suivants")) : fmt (tr ("%s / %s d'expérience"), num (A.xp).c_str (), num (A.need (A.level)).c_str ()));
	if (U.area (10, 10, 240, 54)) P.open (PN_STAR), sfx ("open");
	int in = 0; for (const Guest &g : A.guests) in += g.inside;
	int cp = A.capacity ();
	float x = 268, cap = P.caps / U.s, right = U.w - cap - 66 - 252, k = clampf ((right - x) / 566, .55f, 1);
	pill (0, "i_coin", x, 14, 150 * k, num ((int64_t) floorf (P.shown + .5f)), -1, 0, fmt (tr ("Votre argent\nRecette du jour : %s"), num (A.d.in ()).c_str ()) + "\n" + fmt (tr ("À garder pour la facture : %s"), num (A.owed ()).c_str ()) + (A.loan > 0 ? "\n" + fmt (tr ("À rendre à Gilda : %s"), num (A.loan).c_str ()) : "")), x += 166 * k;
	if (A.money < A.owed ()) U.pie (x - 24 * k, 20, 7, 1, 0xffffff), U.pie (x - 24 * k, 20, 5.5f, 1, C_ORANGE);
	pill (1, "i_parts", x, 14, 92 * k, num (A.parts), -1, 0, tr ("Pièces détachées : elles améliorent les machines\nLe recyclage, le marché et les quêtes en donnent")), x += 108 * k;
	pill (3, "i_heart", x, 14, 118 * k, dec (A.rep, 1) + " / 5", A.rep / 5, 0xd9487e, tr ("Réputation : des clients contents en parlent autour d'eux\nElle fait venir plus de monde")), x += 134 * k;
	pill (5, "i_people", x, 14, 140 * k, fmt ("%d / %d", in, cp), (float) in / (float) std::max (1, cp), in >= cp ? C_RED : 0x3a8fd8, fmt (tr ("Clients dans la salle / places\nAujourd'hui : %d entrés, %d ravis"), A.d.guests, A.d.happy) + (A.d.away ? "\n" + fmt (tr ("%d sont repartis : c'était plein"), A.d.away) : ""));
	// l'heure
	float cx = U.w - cap - 62 - 246;
	U.rect (cx, 12, 238, 50, 24, C_NIGHT, .80f);
	U.pie (cx + 27, 37, 18, 1, 0x0f1a33), U.pie (cx + 27, 37, 18, clampf (A.t / DAYLEN, 0, 1), A.weekday () > 4 ? 0xffc62e : 0x55b8ff), U.pie (cx + 27, 37, 12, 1, C_NIGHT);
	U.text (cx + 54, 34, 18, clockText (), 0xffffff, LEFT, TITLE), U.fit (cx + 54, 53, 12.5f, 78, fmt (tr ("Jour %d"), A.day), 0xb8c6e4);
	if (U.hot (cx, 12, 130, 50)) U.tip = fmt (tr ("%s, jour %d"), tr (DAYS[A.weekday ()]), A.day);
	{	// la ligne électrique : fine, et bien visible quand elle fatigue
		float f = A.kva / A.cap (), gx = cx, gw = 238, gy = 66; bool hot_ = f > .85f && !A.dark ();
		uint32_t col = A.dark () ? C_GREY : f > 1 ? C_RED : f > .85f ? C_ORANGE : C_GREEN;
		U.rect (gx, gy, gw, 24, 12, C_NIGHT, .80f); if (hot_) U.border (gx, gy, gw, 24, 12, 2.5f, col, .55f + .45f * sinf ((float) P.t * (f > 1 ? 14 : 6)));
		U.icon ("i_bolt", gx + 15, gy + 12, 28), U.bar (gx + 30, gy + 7, 110, 10, f, col, 0x0f1a33), U.fit (gx + gw - 12, gy + 17, 13, 82, fmt ("%s / %s kVA", dec (A.kva, 1).c_str (), fmt ("%d", (int) A.cap ()).c_str ()), 0xffffff, RIGHT, TITLE);
		P.hudPos[6] = { gx + 15, gy + 12 };
		if (U.hot (gx, gy, gw, 24)) U.tip = tr ("La puissance que tirent vos machines, et la limite de la ligne\nTouchez pour l'augmenter ou consommer moins");
		if (U.area (gx, gy, gw, 24)) P.open (PN_ENERGY), sfx ("open");
	}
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
		static const uint32_t K[NPEOPLE] = { 0xe59ac0, 0x6fc3ff, 0xb79cff, 0x9aa6bd, 0x8fdc9a, 0xffc07a, 0xffe08a, 0xd9b28c, 0xff9ad0 };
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
			vy -= 50;
		};
		b ("i_stats", C_BLUE, "Bilan et prix", PN_STATS);
		b ("i_bill", 0x2f9f5a, "L'argent", PN_MONEY, A.bills.empty () ? 0 : -1);
		b ("host", C_GREEN, "L'équipe", PN_STAFF);
		int ne = 0; for (int e = 1; e < NEVENTS; e++) ne += EVENTS[e].launched && A.canLaunch (e);
		if (A.level >= 5) b ("i_event", C_PINK, "Événements", PN_EVENTS, ne && A.evNow == 0 ? ne : 0);
		if (A.level >= 5) b ("i_food", C_ORANGE, "Le snack", PN_SNACK);
		bool dry = false, sells = false; for (int g = 0; g < NGOODS; g++) if (A.active (g)) sells = true, dry |= !A.have (g);
		if (sells) b ("i_shelf", C_TEAL, "Le stock du snack", PN_STOCK, dry ? -1 : 0), P.hudPos[5] = { vx, vy + 50 };
		if (A.level >= 7) b ("i_gift", 0xd2527f, "Les lots", PN_PRIZES);
		if (A.open (R_STUDIO)) b ("i_bulb", C_PURPLE, "Le studio", PN_STUDIO, !A.proj.on && A.devRate () > 0 ? -1 : 0, A.proj.on ? A.proj.prog : -1);
		if (A.open (R_SHOP)) { int nl = 0; for (auto &l : A.lots) nl += l.state == 0 || l.state == 3; b ("i_wrench", C_SLATE, "Marché et atelier", PN_MARKET, nl, A.resto.empty () ? -1 : A.resto[0].prog); }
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
		if (A.evNow == EV_RECORD && A.evItem >= 0 && U.area (X, cy, w, 44)) lookTo (W.at (A.items[(size_t) A.evItem].mid ()), 4.5f);
		cy += 52;
	}
	if (A.combo > 1 && A.comboT > 0) {
		float w = 210, X = U.w / 2 - w / 2;
		U.rect (X, cy, w, 40, 20, C_NIGHT, 0.8f), U.bar (X + 14, cy + 24, w - 28, 8, A.comboT / 2.2f, 0xff6fb8, 0x0f1a33);
		U.text (U.w / 2, cy + 19, 17, fmt (tr ("Série ×%d !"), A.combo), 0xffd0ea, CENTER, TITLE);
		cy += 48;
	}
	if (A.dark () && !P.modal ()) {	// le tableau électrique
		float w = 330, h = A.trip ? 204 : 156, X = U.w / 2 - w / 2, Y = U.h / 2 - 50;
		if (A.trip && U.button (X + 20, Y + 156, w - 40, 34, tr ("Éteindre les plus gourmandes"), C_ORANGE, true, "i_bolt", 14)) { int n = A.shed (); toast (n ? fmt (tr ("%d machines éteintes."), n) : std::string (tr ("Rien à éteindre : la ligne tient.")), "i_bolt"); }
		U.panel (X, Y, w, h), U.text (U.w / 2, Y + 32, 19, tr ("Relancez les disjoncteurs !"), C_INK, CENTER, TITLE);
		for (int i = 0; i < 3; i++) {
			float lx = X + 45 + (float) i * 88, ly = Y + 48; bool done = i >= A.breakers;
			U.rect (lx, ly, 64, 92, 12, 0x3a4668), U.rect (lx + 24, ly + 12, 16, 68, 8, 0x1b2440);
			U.rect (lx + 10, done ? ly + 12 : ly + 52, 44, 26, 8, done ? C_GREEN : C_RED), U.pie (lx + 32, ly + 8, 5, 1, done ? 0x7dff9a : 0x803030);
			if (!done && i == A.breakers - 1) { U.border (lx, ly, 64, 92, 12, 3, C_GOLD, .5f + .5f * sinf ((float) P.t * 8)); if (U.area (lx, ly, 64, 92)) A.breaker (); }
			else U.hot (lx, ly, 64, 92);
		}
	}
	// l'outil en main
	if (P.mode != M_SELECT) {
		std::string t, s, ic = "i_build"; bool rot = false; int var = 0; int64_t c = 0;
		if (P.mode == M_BUILD) {
			Item q; if (P.from >= 0 && (size_t) P.from < A.stock.size ()) q = A.stock[(size_t) P.from]; else q.def = P.def, q.skin = P.skin, c = A.costOf (P.def);
			t = A.itemName (q), rot = true, var = W.variantOf (q); int m = W.modelOf (q); ic = m >= 0 ? G.models[(size_t) m].name : "";
			s = DEFS[P.def].flags & FL_WALL ? tr ("Visez un mur") : tr ("Cliquez pour poser");
		}
		if (P.mode == M_MOVE) t = tr ("Déplacer"), ic = "i_move", rot = P.held >= 0, s = P.held >= 0 ? tr ("Choisissez sa nouvelle place") : tr ("Touchez un objet");
		if (P.mode == M_SELL) t = tr ("Vendre"), ic = "i_sell", s = tr ("60 % du prix ; vos jeux et vos raretés vont en réserve");
		if (P.mode == M_FLOOR || P.mode == M_WALL) {
			bool f = P.mode == M_FLOOR; t = tr ((f ? FLOORS : WALLS)[P.style].name), ic = "i_build", s = tr ("Touchez une pièce");
			int q = Hall::roomAt (P.hx, P.hz); if (q >= 0 && A.open (q) && !P.overUi) c = A.styleCost (q, !f, P.style), s = (f ? A.floorS : A.wallS)[q] == P.style ? tr ("Déjà posé ici") : tr (Hall::zone (q) == R_HALL ? "Toute la section jeu" : ROOMS[q].name);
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

// --- le catalogue : un tiroir en bas de l'écran, la salle reste visible -----------------------------------------------

static void shop ()
{
	static const struct { const char *n, *i; uint32_t c; } T[NTABS] = { { "Machines", "cab_shoot", 0x2f86f0 }, { "Snack", "i_food", C_ORANGE }, { "Lots", "i_gift", 0xd2527f }, { "Coulisses", "i_wrench", C_SLATE }, { "Décors", "plant_c", 0x2f9f5a }, { "Sols", "rug_b", 0x8a5a34 }, { "Murs", "poster1", 0x5560b8 }, { "Agrandir", "i_door", C_GREEN }, { "Réserve", "i_box", C_TEAL } };
	float h = 262, y = U.h - h + (1 - U.pop ((float) (P.t - P.panelT))) * 120, W_ = U.w;
	U.shadow (0, y, W_, h + 30, 22, 14, .4f), U.rect (0, y, W_, h + 40, 22, C_PANEL), U.hot (0, y - 44, W_, h + 44);
	float tw = std::min (112.0f, (W_ - 90) / (float) (int) NTABS), x = 14;
	bool sale = P.tab == TB_ROOM;
	if (sale != W.saleMode) W.saleMode = sale, W.dirty = true;
	for (int i = 0; i < NTABS; i++, x += tw) {
		bool on = P.tab == i, o = U.hot (x, y - 32, tw - 6, 40), nw = false;
		if (i < TB_FLOOR && A.level > 1) for (int d = 0; d < NDEFS; d++) { static const int CT[5] = { K_ARCADE, K_SNACK, K_PRIZE, K_STAFF, K_DECOR }; nw |= DEFS[d].cat == CT[i] && DEFS[d].level == A.level && !A.count (DEFS[d].id); }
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
	static const int CT[5] = { K_ARCADE, K_SNACK, K_PRIZE, K_STAFF, K_DECOR };
	if (P.tab < TB_FLOOR) { for (int i = 0; i < NDEFS; i++) if (DEFS[i].cat == CT[P.tab] || (P.tab == TB_PRIZE && DEFS[i].tickets && DEFS[i].cat == K_ARCADE)) v.push_back (i); std::stable_sort (v.begin (), v.end (), [] (int a, int b) { return DEFS[a].level < DEFS[b].level; }); n = (int) v.size (); }
	else n = P.tab == TB_FLOOR ? NFLOORS : P.tab == TB_WALL ? NWALLS : P.tab == TB_ROOM ? NROOMS - 1 : (int) A.stock.size ();
	float cw = 158, ch = 218, gy = y + 24, so = U.scroll (200 + (int) P.tab, 0, y + 12, W_, h - 12, (float) n * (cw + 10) + 24, true);
	if (!n) U.text (W_ / 2, y + 130, 17, tr ("La réserve est vide. Ce que vous rangez, vos jeux et vos raretés arrivent ici."), C_SOFT, CENTER);
	for (int i = 0; i < n; i++) {
		float X = 16 + (float) i * (cw + 10) - so;
		if (X > W_ || X + cw < 0) continue;
		bool o = U.hot (X, gy, cw, ch), lk = false, ok = true; int lv = 0; int64_t c = 0; const char *ic = "", *name = ""; std::string nm, tip; int var = 0, cnt = 0;
		U.shadow (X, gy, cw, ch, 16, 6, .18f, 3);
		Item st;
		if (P.tab < TB_FLOOR) { const Def &d = DEFS[v[(size_t) i]]; lk = d.level > A.level, lv = d.level, c = A.costOf (v[(size_t) i]), ic = d.id, name = d.name, cnt = A.count (d.id), tip = tr (d.text); }
		else if (P.tab == TB_FLOOR || P.tab == TB_WALL) { const StyleDef &d = (P.tab == TB_FLOOR ? FLOORS : WALLS)[i]; lk = d.level > A.level, lv = d.level, c = d.cost, name = d.name; }
		else if (P.tab == TB_ROOM) { int k = i + 1; lk = !A.roomReady (k, &nm) && !A.open (k), c = A.roomCost (k), name = ROOMS[k].name, tip = tr (ROOMS[k].text); }
		else { st = A.stock[(size_t) i]; nm = A.itemName (st), var = W.variantOf (st), ic = W.modelOf (st) >= 0 ? G.models[(size_t) W.modelOf (st)].name : ""; }
		ok = A.money >= c;
		U.rect (X, gy, cw, ch, 16, lk ? 0xdde3ee : 0xffffff), U.rect (X + 6, gy + 6, cw - 12, 104, 12, lk ? 0xcfd7e5 : 0xe4dcff, 1, lk ? 0xc4cddd : 0xc7dcff);
		if (P.tab == TB_FLOOR) {
			static const uint32_t A1[NFLOORS] = { 0x241c4a, 0x8a8d98, 0xd04040, 0xb98a55, 0xe2e6ea, 0x14142e, 0x202028, 0x1f5a80, 0x5a3626, 0x6a3a9a, 0xeae6e0, 0x101a38, 0xddd6ca, 0xff60c0 }, B1[NFLOORS] = { 0x30b8e0, 0x9a9da8, 0xf0ead8, 0xc99c66, 0xf2f4f6, 0xf040a0, 0xe8e8e4, 0xf0a070, 0x6c4431, 0xf0b040, 0xc8c4c8, 0x30d0ff, 0xc06a50, 0x50e0ff };
			for (int a = 0; a < 4; a++) for (int b = 0; b < 7; b++) U.rect (X + 12 + (float) b * 19.4f, gy + 12 + (float) a * 23.5f, 18, 22, 3, (a + b) & 1 ? A1[i] : B1[i], lk ? .4f : 1);
		} else if (P.tab == TB_WALL) U.icon (("w" + std::to_string (i)).c_str (), X + cw / 2, gy + 58, 112, 0, 1, lk);
		else if (P.tab == TB_ROOM) {
			const RoomDef &R = ROOMS[i + 1];
			for (int k = 0; k < NROOMS; k++) U.rect (X + 21 + (float) ROOMS[k].x * 4.4f, gy + 10 + (float) ROOMS[k].z * 4.4f, (float) ROOMS[k].w * 4.4f - 1.5f, (float) ROOMS[k].d * 4.4f - 1.5f, 2.5f, k == i + 1 ? C_GOLD : A.open (k) ? C_GREEN : 0xb4c0d6);
			(void) R;
		} else U.icon (ic, X + cw / 2, gy + 58 - (o && !lk ? 3 : 0), o && !lk ? 116 : 106, var, 1, lk);
		U.fit (X + cw / 2, gy + 130, 15, cw - 14, name[0] ? std::string (tr (name)) : nm, lk ? C_SOFT : C_INK, CENTER, TITLE);
		if (P.tab < TB_FLOOR && !lk) if (float kv = kvaOf (v[(size_t) i]); kv > 0) { std::string s = dec (kv, 1) + " kVA"; bool big = A.d.peak + kv * .7f > A.cap (); float w = U.width (s, 12, TITLE) + 12; U.rect (X + 11, gy + 11, w, 20, 9, big ? C_RED : C_NIGHT, big ? .9f : .55f), U.text (X + 11 + w / 2, gy + 25, 12, s, 0xffffff, CENTER, TITLE); if (big && U.hot (X + 11, gy + 11, w, 20)) tip = tr ("La ligne électrique risque de ne pas suivre."); }
		if (cnt) { std::string s = fmt ("×%d", cnt); float w = U.width (s, 13, TITLE) + 14; U.rect (X + cw - w - 11, gy + 11, w, 21, 10, C_NIGHT, 0.65f), U.text (X + cw - 11 - w / 2, gy + 26, 13, s, 0xffffff, CENTER, TITLE); }
		if (lk && P.tab != TB_ROOM) { U.icon ("i_lock", X + cw / 2, gy + 58, 52), U.text (X + cw / 2, gy + 190, 16, fmt (tr ("Niveau %d"), lv), C_SOFT, CENTER, TITLE); continue; }
		if (P.tab < TB_FLOOR) {
			const Def &d = DEFS[v[(size_t) i]];
			if (d.cat == K_ARCADE) {
				U.icon ("i_star", X + 18, gy + 147, 21), U.bar (X + 30, gy + 142, 60, 9, (float) d.fun / 100, 0xff62c0), U.icon ("i_coin", X + 104, gy + 147, 21), U.text (X + 115, gy + 152, 13.5f, num (d.price), C_INK, LEFT, TITLE);
				U.pie (X + 17, gy + 165, 5, 1, FAMS[d.fam].col), U.fit (X + 28, gy + 169, 12.5f, 74, tr (FAMS[d.fam].name), C_SOFT);
				if (d.tickets) U.icon ("i_tick", X + 110, gy + 164, 21), U.text (X + 121, gy + 169, 12.5f, num (d.tickets), C_SOFT, LEFT, TITLE); else if (d.seat == S_TWO || d.seat == S_ENDX) U.icon ("i_people", X + 110, gy + 164, 22), U.text (X + 122, gy + 169, 12.5f, "×2", C_SOFT, LEFT, TITLE);
			} else if (d.beauty > 0) U.icon ("i_heart", X + cw / 2 - 14, gy + 152, 22), U.text (X + cw / 2, gy + 157, 14, fmt ("+%d", d.beauty), C_PINK, LEFT, TITLE);
			else U.para (X + 10, gy + 138, cw - 20, 12, tr (d.text), C_SOFT, CENTER, true, 2);
		} else if (P.tab == TB_FLOOR || P.tab == TB_WALL) { const StyleDef &d = (P.tab == TB_FLOOR ? FLOORS : WALLS)[i]; if (d.beauty) U.icon ("i_heart", X + cw / 2 - 14, gy + 152, 22), U.text (X + cw / 2, gy + 157, 14, fmt ("+%d", d.beauty), C_PINK, LEFT, TITLE); }
		else if (P.tab == TB_ROOM) {
			int k = i + 1;
			if (A.open (k)) { U.icon ("i_check", X + cw / 2, gy + 180, 44); continue; }
			if (lk) { U.icon ("i_lock", X + cw / 2, gy + 58, 44), U.para (X + 10, gy + 150, cw - 20, 13, nm, C_SOFT, CENTER, true, 3); continue; }
			U.text (X + cw / 2, gy + 150, 13, fmt (tr ("%d × %d cases"), ROOMS[k].w, ROOMS[k].d), C_SOFT, CENTER), U.fit (X + cw / 2, gy + 169, 12.5f, cw - 12, fmt (tr ("loyer : +%s par semaine"), num ((int64_t) ((float) ROOMS[k].rent * CITIES[A.city].build + .5f)).c_str ()), C_ORANGE, CENTER, TITLE);
		} else if (st.game >= 0) U.text (X + cw / 2, gy + 156, 14, fmt (tr ("Note %s"), note (A.games[(size_t) st.game].score).c_str ()), C_PURPLE, CENTER, TITLE);
		else if (st.rare >= 0) U.text (X + cw / 2, gy + 156, 14, tr ("Rareté"), C_ORANGE, CENTER, TITLE);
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
	static const uint32_t K[NTRADES] = { 0xbfe6c4, 0xffd9a8, 0xffc0c0, 0xd8c8ff, 0xffe9a8 };
	U.rect (x + 6, y + 6, 70, 70, 12, K[k.trade]), personPic (k.model, k.variant, x + 41, y + 40, 76);
	U.fit (x + 86, y + 25, 17, w - 200, FIRST[k.first], C_INK, LEFT, TITLE);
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
	U.text (g_x + 24, g_y + 54, 18, fmt (tr ("Avec vous : %d sur %d"), (int) A.staff.size () - (A.manager () != nullptr), A.staffMax ()), C_INK, LEFT, TITLE);
	int w = 0; for (auto &k : A.staff) w += k.wage ();
	if (w) U.text (g_x + 440, g_y + 54, 14, fmt (tr ("%s par jour"), num (w).c_str ()), C_SOFT, RIGHT);
	float gh = 490, so = U.scroll (300, g_x + 18, g_y + 66, 424, gh, (float) A.staff.size () * 90);
	U.clip (g_x + 18, g_y + 66, 424, gh);
	if (A.staff.empty ()) U.para (g_x + 40, g_y + 150, 380, 15, tr ("Personne pour l'instant : vous ramassez les pièces, vous réparez et vous servez vous-même. C'est amusant, au début."), C_SOFT, CENTER);
	for (size_t i = 0; i < A.staff.size (); i++) { float y = g_y + 68 + (float) i * 90 - so; if (y > g_y + 66 + gh || y < g_y - 30) continue; size_t n = A.staff.size (); workerCard (g_x + 20, y, 410, A.staff[i], false, (int) i); if (A.staff.size () != n) break; }
	U.unclip ();
	U.text (g_x + 462, g_y + 54, 18, tr ("Ils attendent dehors"), C_INK, LEFT, TITLE);
	for (size_t i = 0; i < A.cand.size (); i++) workerCard (g_x + 458, g_y + 68 + (float) i * 90, 420, A.cand[i], true, (int) i);
	U.para (g_x + 462, g_y + 528, 412, 13.5f, tr ("Trois niveaux, appris en travaillant. Les salaires se paient le dimanche, avec la facture."), C_SOFT);
}

// --- le snack, les lots -----------------------------------------------------------------------------------------------

static void snack ()
{
	if (!frame (tr ("Le snack"), "i_food", 940, 590, C_ORANGE)) return;
	bool bar = A.count ("snackbar");
	U.text (g_x + 24, g_y + 54, 18, tr ("Votre carte"), C_INK, LEFT, TITLE);
	if (U.button (g_x + 180, g_y + 34, 170, 30, tr ("Le stock"), C_TEAL, true, "i_shelf", 14)) { P.open (PN_STOCK); return; }
	U.text (g_x + 640, g_y + 54, 14, tr ("Les prix"), C_SOFT, RIGHT), notch (g_x + 652, g_y + 34, A.price[1], "Doux : on revient. Élevé : on râle un peu.");
	for (int i = 0; i < 6; i++) {
		float x = g_x + 22 + (float) i * 150, y = g_y + 72; int k = A.menu[i]; bool ok = k >= 0 && A.dishOk (k), o = U.hot (x, y, 142, 118);
		U.rect (x, y, 142, 118, 15, P.slotSel == i ? 0xfff3cf : 0xffffff); if (P.slotSel == i) U.border (x, y, 142, 118, 15, 3, C_GOLD); else if (k < 0) U.border (x + 3, y + 3, 136, 112, 13, 2, C_LINE);
		if (k >= 0) {
			U.icon (DISHES[k].model, x + 71, y + 44, 82, 0, 1, !ok), U.fit (x + 71, y + 92, 14, 132, tr (DISHES[k].name), C_INK, CENTER, TITLE);
			U.text (x + 71, y + 109, 12.5f, ok ? A.have (k) ? fmt (tr ("%d en stock"), A.have (k)) : std::string (tr ("en rupture")) : std::string (tr ("cuisine absente")), ok && A.have (k) ? C_SOFT : C_RED, CENTER);
			if (U.round (x + 128, y + 14, 11, "i_crossw", C_RED, tr ("Retirer de la carte"))) { A.menu[i] = -1, P.slotSel = i; continue; }
		} else U.text (x + 71, y + 64, 14, tr ("Place libre"), C_GREY, CENTER);
		if (o && U.area (x, y, 118, 118)) P.slotSel = i, sfx ("click");
	}
	// les duos
	std::string du;
	for (int i = 0; i < NDUOS; i++) { bool a = false, b = false; for (int k : A.menu) if (k >= 0 && A.dishOk (k)) a |= k == DUOS[i].a, b |= k == DUOS[i].b; if (a && b) du += (du.empty () ? "" : ", ") + std::string (tr (DUOS[i].name)); }
	U.fit (g_x + 24, g_y + 216, 14.5f, 890, du.empty () ? std::string (tr ("Certains plats vont bien ensemble : trouvez les duos, ils se vendent 10 % plus cher.")) : std::string (tr ("Duos à la carte (+10 %) : ")) + du, du.empty () ? C_SOFT : 0x2b8a36, LEFT, du.empty () ? BODY : TITLE);
	for (int k = 0; k < NDISHES; k++) {
		const Dish &D = DISHES[k];
		float x = g_x + 22 + (float) (k % 7) * 129, y = g_y + 232 + (float) (k / 7) * 150;
		bool on = std::find (A.menu, A.menu + 6, k) != A.menu + 6, lv = D.level <= A.level, ok = A.dishOk (k), o = U.hot (x, y, 122, 142);
		U.rect (x, y, 122, 142, 14, !lv ? 0xdde3ee : on ? 0xdff5e1 : o ? 0xfff3cf : 0xffffff);
		U.icon (D.model, x + 61, y + 42, 74, 0, 1, !ok), U.fit (x + 61, y + 92, 13.5f, 112, tr (D.name), lv ? C_INK : C_SOFT, CENTER, TITLE);
		if (!lv) { U.icon ("i_lock", x + 61, y + 42, 34), U.text (x + 61, y + 114, 13, fmt (tr ("Niveau %d"), D.level), C_SOFT, CENTER, TITLE); continue; }
		U.text (x + 61, y + 111, 13, fmt ("%d / %d", D.price, D.cost), C_SOFT, CENTER);
		if (!ok) U.fit (x + 61, y + 131, 12, 114, std::string (tr ("Il faut : ")) + tr (DEFS[defOf (D.need)].name), C_RED, CENTER);
		else if (on) U.icon ("i_check", x + 61, y + 127, 24);
		else {
			U.text (x + 61, y + 131, 12.5f, tr ("Ajouter"), C_BLUE, CENTER, TITLE);
			if (U.area (x, y, 122, 142)) { int s = P.slotSel; if (s < 0 || s > 5) { s = 0; while (s < 6 && A.menu[s] >= 0) s++; } if (s < 6) A.menu[s] = k, P.slotSel = -1, sfx ("pop"); else toast (tr ("Six plats au plus : choisissez une place."), "i_food"), sfx ("no"); }
		}
	}
	int ck = 0; for (auto &w : A.staff) ck += w.trade == T_COOK;
	U.fit (g_x + 24, g_y + 556, 14, 890, !bar ? tr ("Installez d'abord le comptoir du snack (catalogue, Snack).") : !ck ? tr ("Sans cuisinier, touchez le comptoir pour servir vous-même.") : tr ("Ce que vous vendez s'achète fini, dans « Le stock ». Des tables gardent les clients plus longtemps."), bar ? C_SOFT : C_RED);
}

static void prizes ()
{
	if (!frame (tr ("Les lots"), "i_gift", 940, 590, 0xd2527f)) return;
	int mx = A.shelfMax ();
	U.text (g_x + 24, g_y + 54, 18, fmt (tr ("En vitrine : %d sur %d"), A.shelfN (), mx), C_INK, LEFT, TITLE);
	U.text (g_x + 640, g_y + 54, 14, tr ("Les tickets demandés"), C_SOFT, RIGHT), notch (g_x + 652, g_y + 34, A.price[2], "Doux : les clients repartent ravis, et vous coûtent plus.");
	if (!mx) U.para (g_x + 200, g_y + 100, 540, 16, tr ("Installez un comptoir à lots : les machines à tickets attireront bien plus de monde."), C_SOFT, CENTER);
	for (int i = 0; i < mx; i++) {
		float cw = mx > 6 ? 74 : 148, x = g_x + 22 + (float) i * (cw + 1.5f), y = g_y + 72; int k = A.shelf[i]; bool o = U.hot (x, y, cw - 6, 104);
		U.rect (x, y, cw - 6, 104, 14, P.slotSel == i ? 0xfff3cf : 0xffffff); if (P.slotSel == i) U.border (x, y, cw - 6, 104, 14, 3, C_GOLD);
		if (k >= 0) { U.icon (PRIZES[k].model, x + cw / 2 - 3, y + 42, 72); U.icon ("i_tick", x + cw / 2 - 22, y + 87, 20), U.text (x + cw / 2 - 10, y + 92, 13.5f, num (PRIZES[k].tickets), C_INK, LEFT, TITLE); if (U.round (x + cw - 16, y + 12, 10, "i_crossw", C_RED, tr ("Retirer"))) { A.shelf[i] = -1, P.slotSel = i; continue; } }
		if (o && U.area (x, y, cw - 26, 104)) P.slotSel = i, sfx ("click");
	}
	for (int k = 0; k < NPRIZES; k++) {
		const Prize &D = PRIZES[k];
		float x = g_x + 22 + (float) (k % 9) * 100, y = g_y + 192 + (float) (k / 9) * 166;
		bool on = std::find (A.shelf, A.shelf + mx, k) != A.shelf + mx, lv = D.level <= A.level, o = U.hot (x, y, 94, 156);
		U.rect (x, y, 94, 156, 14, !lv ? 0xdde3ee : on ? 0xdff5e1 : o ? 0xfff3cf : 0xffffff), U.icon (D.model, x + 47, y + 44, 74, 0, 1, !lv);
		U.fit (x + 47, y + 94, 13, 86, tr (D.name), lv ? C_INK : C_SOFT, CENTER, TITLE);
		if (!lv) { U.icon ("i_lock", x + 47, y + 44, 32), U.text (x + 47, y + 120, 13, fmt (tr ("Niveau %d"), D.level), C_SOFT, CENTER, TITLE); continue; }
		cost (x + 16, y + 115, "i_tick", D.tickets, true, 13), cost (x + 16, y + 134, "i_coin", D.cost, true, 13);
		if (on) { U.icon ("i_check", x + 78, y + 14, 24); continue; }
		if (mx && U.area (x, y, 94, 156)) { int s = P.slotSel; if (s < 0 || s >= mx) { s = 0; while (s < mx && A.shelf[s] >= 0) s++; } if (s < mx) A.shelf[s] = k, P.slotSel = -1, sfx ("pop"); else toast (tr ("La vitrine est pleine : choisissez une place."), "i_gift"), sfx ("no"); }
	}
	U.fit (g_x + 24, g_y + 550, 14, 890, tr ("Le client paie en tickets, vous payez le lot. Un gros lot fait rêver, un petit fait plaisir : gardez des deux."), C_SOFT);
}

// --- le studio --------------------------------------------------------------------------------------------------------

static uint32_t scoreCol (int s) { return s >= 80 ? 0x2b9a3a : s >= 60 ? C_ORANGE : C_RED; }

static void studio ()
{
	if (!frame (tr ("Le studio"), "i_bulb", 1010, 600, C_PURPLE)) return;
	float x = g_x + 24, y = g_y + 44;
	if (A.proj.on) {
		const Project &p = A.proj;
		U.rect (x, y, 560, 230, 18, 0xffffff);
		U.icon (("stu" + std::to_string (p.genre)).c_str (), x + 92, y + 116, 200, 1 + p.theme);
		U.fit (x + 196, y + 44, 24, 350, p.name, C_INK, LEFT, TITLE);
		U.text (x + 196, y + 70, 15, fmt ("%s · %s · %s", tr (GENRES[p.genre].name), tr (THEMES[p.theme].name), tr (TOUCHES[p.touch].name)), C_SOFT);
		U.bar (x + 196, y + 92, 340, 24, p.prog, C_PURPLE), U.text (x + 366, y + 110, 15, fmt ("%d %%", (int) (p.prog * 100)), C_INK, CENTER, TITLE);
		float left = A.devRate () > 0 ? (1 - p.prog) * p.days / A.devRate () : -1;
		U.text (x + 196, y + 142, 15, left < 0 ? std::string (tr ("Personne aux bureaux : embauchez un créateur.")) : fmt (tr ("Encore %s jours de travail"), dec (left, 1).c_str ()), left < 0 ? C_RED : C_SOFT);
		U.text (x + 196, y + 172, 14, tr ("Bugs"), C_SOFT), U.bar (x + 250, y + 162, 120, 11, p.bugs, C_RED), U.text (x + 196, y + 196, 14, tr ("Attente"), C_SOFT), U.bar (x + 250, y + 186, 120, 11, clampf (p.hype, 0, 1), C_PINK);
	} else {
		U.rect (x, y, 560, 536, 18, 0xffffff);
		auto grid = [&] (const char *t, float yy, int n, int per, int &v, auto name, auto icon, auto mark) {
			U.text (x + 16, yy, 15, tr (t), C_INK, LEFT, TITLE);
			float w = 530.0f / (float) per;
			for (int i = 0; i < n; i++) {
				float X = x + 14 + (float) (i % per) * w, Y = yy + 8 + (float) (i / per) * 46; bool on = v == i;
				U.rect (X, Y, w - 6, 40, 11, on ? C_PURPLE : U.hot (X, Y, w - 6, 40) ? 0xe9e0ff : 0xf1f4fb);
				const char *ic = icon (i); if (ic) U.icon (ic, X + 19, Y + 20, 34);
				U.fit (X + (ic ? 36 : 8) + (w - (ic ? 50 : 22)) / 2, Y + 25, 13.5f, w - (ic ? 50 : 22), tr (name (i)), on ? 0xffffff : C_INK, CENTER, TITLE);
				int m = mark (i); for (int k = 0; k < m - 1; k++) U.pie (X + w - 14 - (float) k * 8, Y + 7, 3.2f, 1, m >= 4 ? C_GOLD : m == 3 ? C_GREEN : C_GREY); if (m == 1) U.pie (X + w - 14, Y + 7, 3.2f, 1, C_RED);
				if (U.area (X, Y, w - 6, 40)) v = i, sfx ("click");
			}
		};
		if (P.sequel >= (int) A.games.size ()) P.sequel = -1;
		if (P.sequel >= 0) { const Game &o = A.games[(size_t) P.sequel]; P.genre = o.genre, P.theme = o.theme; }
		grid ("Le genre", y + 30, NGENRES, 4, P.genre, [] (int i) { return GENRES[i].name; }, [] (int i) { static std::string s[NGENRES]; if (s[i].empty ()) s[i] = "stu" + std::to_string (i); return s[i].c_str (); }, [] (int i) { return (int) A.known[i][P.theme]; });
		grid ("Le thème", y + 152, NTHEMES, 5, P.theme, [] (int i) { return THEMES[i].name; }, [] (int i) { return THEMES[i].icon; }, [] (int i) { return (int) A.known[P.genre][i]; });
		grid ("La touche en plus", y + 274, NTOUCHES, 6, P.touch, [] (int i) { return TOUCHES[i].name; }, [] (int) { return (const char *) nullptr; }, [] (int) { return 0; });
		U.text (x + 16, y + 352, 13.5f, tr (TOUCHES[P.touch].text), C_SOFT);
		static const char *DF[3] = { "Pour tous", "Normal", "Corsé" };
		U.text (x + 16, y + 384, 15, tr ("La difficulté"), C_INK, LEFT, TITLE);
		for (int i = 0; i < 3; i++) if (U.button (x + 150 + (float) i * 128, y + 366, 120, 30, tr (DF[i]), P.diff == i ? C_PURPLE : C_GREY, true, nullptr, 14)) P.diff = i;
		int k = A.known[P.genre][P.theme]; static const char *KN[5] = { "Accord encore inconnu : à essayer !", "Accord bizarre", "Accord moyen", "Bon accord", "Accord parfait" };
		U.text (x + 16, y + 424, 14.5f, tr (KN[k]), k == 4 ? 0xb07a00 : k == 3 ? 0x2b8a36 : k == 1 ? C_RED : C_SOFT, LEFT, TITLE);
		if (P.sequel >= 0) { U.fit (x + 545, y + 424, 14, 260, fmt (tr ("Suite de %s"), A.games[(size_t) P.sequel].name.c_str ()), C_PINK, RIGHT, TITLE); if (U.button (x + 16, y + 440, 150, 30, tr ("Un jeu neuf"), C_BLUE, true, nullptr, 14)) P.sequel = -1; }
		int64_t c = A.projCost (P.sequel);
		if (U.button (x + 150, y + 478, 260, 44, fmt (tr ("Lancer : %s"), num (c).c_str ()), C_GREEN, A.money >= c, "i_bulb", 18)) { if (!A.startGame (P.genre, P.theme, P.touch, P.diff, P.sequel)) fail (); else P.sequel = -1, sfx ("event"); }
		if (!A.devRate ()) U.text (x + 280, y + 470, 13.5f, tr ("Il faut un créateur à son bureau."), C_RED, CENTER);
	}
	// les jeux sortis
	float gx = g_x + 600, gw = 386;
	U.text (gx, g_y + 60, 17, fmt (tr ("Vos jeux : %d"), (int) A.games.size ()), C_INK, LEFT, TITLE);
	float gh = 508, so = U.scroll (320, gx, g_y + 72, gw, gh, (float) A.games.size () * 98);
	U.clip (gx, g_y + 72, gw, gh);
	for (size_t j = 0; j < A.games.size (); j++) {
		int i = (int) (A.games.size () - 1 - j); Game &q = A.games[(size_t) i]; float Y = g_y + 74 + (float) j * 98 - so;
		if (Y > g_y + 72 + gh || Y < g_y - 30) continue;
		U.rect (gx, Y, gw - 12, 90, 14, 0xffffff), U.icon (("stu" + std::to_string (q.genre)).c_str (), gx + 36, Y + 44, 78, 1 + q.theme);
		U.fit (gx + 74, Y + 24, 16, 226, q.name, C_INK, LEFT, TITLE), U.text (gx + gw - 26, Y + 30, 24, note (q.score), scoreCol (q.score), RIGHT, TITLE);
		U.fit (gx + 74, Y + 43, 12.5f, 230, fmt (tr ("Sorti le jour %d · %d borne%s"), q.day, q.copies, q.copies > 1 ? "s" : ""), C_SOFT);
		if (U.button (gx + 74, Y + 52, 94, 30, num (A.copyCost (i)), C_BLUE, q.copies < 3, "i_box", 13)) { if (!A.copy (i)) fail (); else sfx ("pop"), toast (tr ("Une borne de plus dans la réserve."), "i_box"); }
		if (U.hot (gx + 74, Y + 52, 94, 30)) U.tip = tr ("Une borne de plus (trois au plus)");
		if (U.button (gx + 174, Y + 52, 98, 30, q.sold ? std::string (tr ("Vendue")) : num (A.licence (i)), C_GOLD, !q.sold, "i_card", 13)) A.sellLicence (i);
		if (U.hot (gx + 174, Y + 52, 98, 30)) U.tip = tr ("Vendre la licence aux autres salles, une seule fois\nVous gardez vos bornes");
		if (U.button (gx + 278, Y + 52, 88, 30, tr ("Suite"), C_PINK, !A.proj.on, nullptr, 13)) P.sequel = i;
	}
	if (A.games.empty ()) U.para (gx + 20, g_y + 170, gw - 50, 15, tr ("Rien encore. Choisissez un genre et un thème qui vont bien ensemble : la critique est sévère, mais juste."), C_SOFT, CENTER);
	U.unclip ();
}

static void dilemma ()
{
	if (A.proj.dil < 0) { P.close (); return; }
	const Dilemma &q = DILEMMAS[A.proj.dil];
	if (!frame (tr ("Une décision"), "i_bulb", 660, 350, C_PURPLE, false)) return;
	personPic (q.who, 0, g_x + 104, g_y + 130, 190);
	U.fit (g_x + 214, g_y + 60, 15, 420, A.proj.name, C_PURPLE, LEFT, TITLE);
	U.para (g_x + 214, g_y + 72, 420, 18, tr (q.text), C_INK);
	for (int i = 0; i < 2; i++) {
		const Choice &c = q.c[i]; float x = g_x + 24 + (float) i * 310, y = g_y + 232;
		std::string s; auto ad = [&] (const std::string &t) { s += (s.empty () ? "" : " · ") + t; };
		if (c.cost) ad (fmt (tr ("coûte %s"), num ((int64_t) A.proj.cost * c.cost / 100).c_str ())); if (c.days) ad (tr (c.days > 0 ? "plus long" : "plus rapide")); if (c.bugs) ad (tr (c.bugs > 0 ? "plus de bugs" : "moins de bugs")); if (c.hype > 0) ad (tr ("fait parler"));
		U.text (x + 151, y + 74, 13.5f, s.empty () ? std::string (tr ("sans surprise")) : s, C_SOFT, CENTER);
		if (U.button (x, y, 302, 50, tr (c.text), i ? C_BLUE : C_GREEN, true, nullptr, 17)) { A.answer (i); std::string r = tr (c.result); P.close (), toast (r, "i_bulb"); return; }
	}
}

static void gameOut ()
{
	if (P.arg < 0 || (size_t) P.arg >= A.games.size ()) { P.close (); return; }
	const Game &g = A.games[(size_t) P.arg];
	if (!frame (tr ("Le verdict"), "i_star", 780, 520, C_PURPLE, false)) return;
	float t = (float) (P.t - P.panelT);
	U.icon (("stu" + std::to_string (g.genre)).c_str (), g_x + 130, g_y + 170, 260, 1 + g.theme);
	U.fit (g_x + 260, g_y + 66, 28, 490, g.name, C_INK, LEFT, TITLE), U.text (g_x + 260, g_y + 92, 15, fmt ("%s · %s", tr (GENRES[g.genre].name), tr (THEMES[g.theme].name)), C_SOFT);
	static const char *WHO[3] = { "Joystick Hebdo", "Nina filme", "Le Quotidien" };
	static const char *R[5][3] = {
		{ "« J'ai préféré la file d'attente. »", "« Mes abonnés m'ont demandé si j'allais bien. »", "« Il s'allume. »" }, { "« Des idées. Mal rangées. »", "« J'ai souri. Une fois. »", "« Honnête, sans plus. »" },
		{ "« Une bonne partie, puis une autre. »", "« Pas mal du tout ! »", "« Notre stagiaire y joue encore. »" }, { "« On en redemande, et on en rêve. »", "« ABONNEZ-VOUS, mais jouez-y d'abord ! »", "« La file fait le tour du pâté de maisons. »" },
		{ "« Il y a un avant et un après. »", "« J'ai pleuré. En direct. »", "« Chef-d'œuvre. Nous pesons nos mots. »" } };
	int tier = g.score >= 90 ? 4 : g.score >= 75 ? 3 : g.score >= 60 ? 2 : g.score >= 42 ? 1 : 0;
	for (int i = 0; i < 3; i++) {
		float a = clampf ((t - .5f - (float) i * .7f) * 4, 0, 1), y = g_y + 112 + (float) i * 72; if (a <= 0) continue;
		int s = std::clamp (g.score + (int) (hashf (P.arg, i, 5) * 14) - 7, 5, 100);
		U.rect (g_x + 260 + (1 - a) * 40, y, 490, 64, 14, 0xffffff, a);
		U.text (g_x + 280 + (1 - a) * 40, y + 25, 14, tr (WHO[i]), C_SOFT, LEFT, TITLE, a), U.fit (g_x + 280 + (1 - a) * 40, y + 49, 16, 380, tr (R[tier][i]), C_INK, LEFT, BODY, a), U.text (g_x + 730 + (1 - a) * 40, y + 43, 28, note (s), scoreCol (s), RIGHT, TITLE, a);
	}
	float a = clampf ((t - 2.8f) * 3, 0, 1);
	static int drum; if (a > 0 && drum != P.arg + 1) { drum = P.arg + 1; sfx (g.score >= 75 ? "fanfare" : g.score >= 50 ? "item" : "no"); if (g.score >= 80) confetti (200); }
	if (a > 0) {
		float z = U.pop ((t - 2.8f));
		U.pie (g_x + 130, g_y + 380, 66 * z, 1, scoreCol (g.score)), U.pie (g_x + 130, g_y + 380, 58 * z, 1, 0xffffff), U.text (g_x + 130, g_y + 397, 46 * z, note (g.score), scoreCol (g.score), CENTER, TITLE);
		static const char *V[4] = { "Accord bizarre", "Accord moyen", "Bon accord", "Accord parfait" }; int m = MATCH[g.genre][g.theme];
		U.text (g_x + 260, g_y + 360, 16, fmt ("%s + %s : %s", tr (GENRES[g.genre].name), tr (THEMES[g.theme].name), tr (V[m])), m > 1 ? 0x2b8a36 : C_SOFT, LEFT, TITLE);
		U.para (g_x + 260, g_y + 372, 480, 15, tr ("La première borne vous attend dans la réserve. Les nouveautés attirent beaucoup de monde les premiers jours."), C_SOFT);
	}
	if (U.button (g_x + 310, g_y + 448, 200, 46, tr ("Installer"), C_GREEN, a > 0, "i_box", 18) || (P.enter && a > 0)) { P.close (); int s = -1; for (size_t i = 0; i < A.stock.size (); i++) if (A.stock[i].game == P.arg) s = (int) i; if (s >= 0) setBuild (A.stock[(size_t) s].def, s); return; }
	if (U.button (g_x + 524, g_y + 448, 200, 46, tr ("Plus tard"), C_BLUE, a > 0, nullptr, 18)) P.close ();
}

// --- le marché et l'atelier -------------------------------------------------------------------------------------------

static void marketP ()
{
	if (!frame (tr ("Marché et atelier"), "i_wrench", 980, 570, C_SLATE)) return;
	float x = g_x + 24;
	U.text (x, g_y + 56, 18, tr ("Les lots de la semaine"), C_INK, LEFT, TITLE), U.text (g_x + 610, g_y + 56, 13.5f, tr ("Renouvelés chaque lundi"), C_SOFT, RIGHT);
	if (A.lots.empty ()) U.para (x + 60, g_y + 160, 460, 16, tr ("Le marché ouvre lundi matin. Barnabé y sera aussi, hélas."), C_SOFT, CENTER);
	for (size_t i = 0; i < A.lots.size (); i++) {
		Lot &l = A.lots[i]; float y = g_y + 70 + (float) i * 134;
		U.rect (x, y, 588, 126, 16, 0xffffff);
		Item t; t.def = l.kind == 1 ? defOf ("rare0") : l.def, t.rare = l.rare;
		U.rect (x + 8, y + 8, 118, 110, 13, l.kind == 1 ? 0xffe9b8 : 0xe3e9f5); if (l.kind == 2) U.icon ("i_parts", x + 67, y + 62, 100); else U.icon (W.modelOf (t), x + 67, y + 62, 118, l.kind == 1 ? 11 + l.rare : 0);
		std::string n = l.kind == 2 ? fmt (tr ("Une caisse de %d pièces"), l.n) : A.itemName (t);
		U.fit (x + 140, y + 32, 19, 270, n, C_INK, LEFT, TITLE);
		U.para (x + 140, y + 40, 270, 13.5f, l.kind == 1 ? fmt (tr ("Rareté de %d. À restaurer."), RARES[l.rare].year) + " " + tr (RARES[l.rare].text) : l.kind == 0 ? std::string (tr ("Usée, mais avec un bon écran. À restaurer : elle ressort améliorée.")) : std::string (tr ("Des vis, des boutons et une odeur de soudure.")), C_SOFT, LEFT, true, 4);
		U.text (x + 574, y + 30, 14, tr (l.state == 3 ? "Votre offre tient" : l.state == 1 ? "À vous !" : l.state == 2 ? "Parti chez Barnabé" : "Mise de Barnabé"), l.state == 3 || l.state == 1 ? 0x2b8a36 : C_SOFT, RIGHT, TITLE);
		if (l.state != 2) U.text (x + 574, y + 56, 20, num (l.bid), C_INK, RIGHT, TITLE), U.icon ("i_coin", x + 560 - U.width (num (l.bid), 20, TITLE), y + 49, 28);
		if (l.state == 0) {
			if (U.button (x + 424, y + 74, 152, 38, num (A.bidOf ((int) i)), C_ORANGE, A.money >= A.bidOf ((int) i), "i_hand", 16)) { if (!A.bid ((int) i)) fail (); else sfx (l.state == 3 ? "item" : "tap"); }
			if (U.hot (x + 424, y + 74, 152, 38)) U.tip = tr ("Surenchérir. Barnabé suit… jusqu'au moment où il ne suit plus.");
		} else if (l.state == 3 && U.button (x + 424, y + 74, 152, 38, tr ("Adjugé !"), C_GREEN, true, "i_check", 16)) A.settle ((int) i), sfx ("fanfare"), confetti (50);
	}
	// l'établi
	float bx = g_x + 632;
	U.text (bx, g_y + 56, 18, tr ("À l'établi"), C_INK, LEFT, TITLE);
	bool bench = A.count ("bench"); int te = 0; for (auto &w : A.staff) te += w.trade == T_TECH;
	if (A.resto.empty ()) U.para (bx + 10, g_y + 130, 300, 15, tr ("Rien à restaurer. Gagnez une borne au marché."), C_SOFT, CENTER);
	for (size_t i = 0; i < A.resto.size () && i < 4; i++) {
		Resto &z = A.resto[i]; float y = g_y + 70 + (i ? 176 + (float) (i - 1) * 76 : 0), h = i ? 68 : 168;
		U.rect (bx, y, 326, h, 16, 0xffffff);
		Item t; t.def = z.def, t.rare = z.rare; int var = z.rare >= 0 ? 11 + z.rare : 0;
		if (i) { U.icon (W.modelOf (t), bx + 36, y + 34, 60, var), U.fit (bx + 72, y + 40, 16, 240, A.itemName (t), C_INK, LEFT, TITLE); continue; }
		U.icon (W.modelOf (t), bx + 62, y + 80, 130, var), U.fit (bx + 128, y + 34, 18, 190, A.itemName (t), C_INK, LEFT, TITLE);
		U.bar (bx + 128, y + 46, 184, 18, z.prog, C_ORANGE), U.text (bx + 220, y + 60, 13, fmt ("%d %%", (int) (z.prog * 100)), C_INK, CENTER, TITLE);
		U.para (bx + 128, y + 70, 186, 13, !bench ? tr ("Il faut un établi dans l'atelier.") : te ? tr ("Un technicien y travaille dès qu'aucune machine n'est en panne.") : tr ("Embauchez un technicien, ou frottez vous-même."), bench ? C_SOFT : C_RED);
		static double last; if (U.button (bx + 128, y + 122, 184, 36, tr ("Frotter"), C_BLUE, bench && P.t - last > .12, "i_hand", 15)) { last = P.t; A.polish (0); sfx ("clean"); if (z.prog >= 1) z.prog = 1; }
	}
	stat (bx, g_y + 540, 326, "i_parts", tr ("Pièces détachées"), num (A.parts));
}

// --- les événements ---------------------------------------------------------------------------------------------------

static void eventsP ()
{
	if (!frame (tr ("Événements"), "i_event", 900, 560, C_PINK)) return;
	int n = 0;
	for (int e = 1; e < NEVENTS; e++) if (EVENTS[e].launched) {
		const EventDef &q = EVENTS[e]; std::string y_; bool ok = A.canLaunch (e, &y_), lk = A.level < q.level || A.star < q.star;
		float y = g_y + 44 + (float) n++ * 92;
		U.rect (g_x + 22, y, 856, 84, 16, lk ? 0xdde3ee : 0xffffff), U.icon (q.icon, g_x + 70, y + 41, 82, 0, 1, lk);
		U.text (g_x + 124, y + 32, 20, tr (q.name), lk ? C_SOFT : C_INK, LEFT, TITLE), U.para (g_x + 124, y + 38, 500, 14.5f, tr (q.text), C_SOFT);
		if (lk) { U.icon ("i_lock", g_x + 678, y + 40, 32), U.text (g_x + 700, y + 46, 15, y_, C_SOFT, LEFT, TITLE); continue; }
		if (U.button (g_x + 680, y + 12, 180, 40, num (A.eventCost (e)), C_PINK, ok, "i_coin", 17)) { if (A.launch (e)) P.close (); else fail (); return; }
		if (!ok) U.fit (g_x + 770, y + 71, 13, 210, y_, C_RED, CENTER); else U.text (g_x + 770, y + 71, 13, dur (q.dur), C_SOFT, CENTER);
	}
	U.para (g_x + 40, g_y + 510, 820, 14, tr ("Le bon moment, c'est en fin d'après-midi, quand la salle est déjà pleine. Le reste — bus, panne de courant, inspecteur… — arrive sans prévenir."), C_SOFT, CENTER);
}

// --- l'étoile, les quêtes ---------------------------------------------------------------------------------------------

static void goalRow (float x, float y, float w, const Goal &g, int64_t v)
{
	bool ok = v >= g.n;
	U.rect (x, y, w, 46, 13, ok ? 0xdff5e1 : 0xffffff), U.icon (ok ? "i_check" : "i_star", x + 26, y + 23, ok ? 32 : 28, 0, ok ? 1 : .5f, !ok);
	U.fit (x + 50, y + 29, 16, w - 200, tr (g.text), C_INK);
	bool r = g.stat == S_RATING, b = g.stat == S_BESTGAME; auto f = [&] (int64_t n) { return r || b ? note ((int) n) : num (n); };
	U.bar (x + w - 138, y + 16, 124, 15, (float) v / (float) std::max<int64_t> (1, g.n), ok ? C_GREEN : C_GOLD), U.text (x + w - 76, y + 28, 12, f (std::min (v, g.n)) + " / " + f (g.n), C_INK, CENTER, TITLE);
}
static void starP ()
{
	if (A.star >= 5) {
		if (!frame (tr ("La légende"), "i_star", 640, 330, 0xd9a514)) return;
		stars (U.w / 2 - 110, g_y + 84, 60, 5, 5);
		U.para (g_x + 40, g_y + 130, 560, 17, tr ("Cinq étoiles. Il n'y en a pas de sixième, on a demandé. Vous pouvez continuer ici, ou tout recommencer dans une autre ville, avec une réputation qui vous précède."), C_INK, CENTER);
		if (U.button (g_x + 190, g_y + 256, 260, 46, tr ("Une autre ville"), C_PURPLE, true, "van", 18)) P.open (PN_CITY);
		return;
	}
	const StarDef &s = STARS[A.star];
	if (!frame (tr (s.name), "i_star", 700, 480, 0xd9a514)) return;
	stars (U.w / 2 - 74, g_y + 62, 40, A.star, 5);
	U.text (U.w / 2, g_y + 104, 16, tr (s.text), C_SOFT, CENTER);
	U.text (g_x + 30, g_y + 134, 15, fmt (tr ("Trois objectifs sur cinq, et le niveau %d"), A.maxLevel () - (A.star == 1 ? 1 : 2)), C_INK, LEFT, TITLE), U.text (g_x + 670, g_y + 134, 15, fmt (tr ("Niveau %d"), A.level), A.level >= A.maxLevel () - (A.star == 1 ? 1 : 2) ? 0x2b8a36 : C_RED, RIGHT, TITLE);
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
	U.para (g_x + 214, g_y + 72, 480, 17, tr (rd ? Q.thanks : Q.text), C_INK);
	for (int k = 0, j = 0; k < 3; k++) if (Q.g[k].text) goalRow (g_x + 28, g_y + 212 + (float) j++ * 52, 664, Q.g[k], A.value (Q.g[k], &q, k));
	float y = g_y + 224 + (float) n * 52, x = g_x + 30;
	U.text (x, y + 30, 15, tr ("Récompense"), C_SOFT), x += U.width (tr ("Récompense"), 15) + 12, cost (x, y + 30, "i_coin", Q.coins, true, 16), x += costW (Q.coins, 16) + 8, cost (x, y + 30, "i_star", Q.xp, true, 16), x += costW (Q.xp, 16) + 8; if (Q.parts) cost (x, y + 30, "i_parts", Q.parts, true, 16);
	if (U.button (g_x + 500, y + 4, 192, 42, tr (rd ? "Merci !" : "J'y vais"), rd ? C_GREEN : C_BLUE, true, nullptr, 17) || P.enter) { int a = P.arg; P.close (); if (rd) A.claim (a), confetti (50); }
}

// --- le bilan ---------------------------------------------------------------------------------------------------------

static void graph (float x, float y, float w, float h)
{
	U.rect (x, y, w, h, 16, 0xffffff);
	U.text (x + 18, y + 26, 15, tr ("Recettes des derniers jours"), C_INK, LEFT, TITLE);
	U.pie (x + w - 190, y + 20, 5, 1, 0x2f86f0), U.text (x + w - 180, y + 25, 13, tr ("Machines"), C_SOFT), U.pie (x + w - 90, y + 20, 5, 1, C_ORANGE), U.text (x + w - 80, y + 25, 13, tr ("Snack"), C_SOFT);
	size_t n = std::min<size_t> (A.hist.size (), 14);
	if (!n) { U.text (x + w / 2, y + h / 2 + 10, 15, tr ("Le premier bilan arrive ce soir."), C_SOFT, CENTER); return; }
	int64_t mx = 1; for (size_t i = A.hist.size () - n; i < A.hist.size (); i++) mx = std::max (mx, A.hist[i].in ());
	float bw = std::min (54.0f, (w - 50) / (float) n), H_ = h - 84, by = y + h - 28;
	for (int k = 1; k <= 3; k++) { float gy = by - H_ * (float) k / 3; U.line (x + 18, gy, x + w - 18, gy, 1, C_LINE); }
	U.text (x + 20, by - H_ - 5, 11.5f, num (mx), C_SOFT);
	for (size_t i = 0; i < n; i++) {
		const DaySum &d = A.hist[A.hist.size () - n + i]; float X = x + 24 + (float) i * bw, a = H_ * (float) d.games / (float) mx, b = H_ * (float) d.snack / (float) mx; bool o = U.hot (X, y + 34, bw - 6, h - 40);
		if (a > 1) U.rect (X, by - a, bw - 8, a, 4, o ? 0x5aa2f8 : 0x2f86f0); if (b > 1) U.rect (X, by - a - b - 1.5f, bw - 8, b, 4, o ? 0xffb64d : C_ORANGE);
		U.text (X + (bw - 8) / 2, by + 16, 11.5f, fmt ("%d", d.day), (d.day - 1) % 7 > 4 ? C_PINK : C_SOFT, CENTER);
		if (o) U.tip = fmt (tr ("%s, jour %d\nMachines %s, snack %s\nRésultat %s\n%d clients"), tr (DAYS[(d.day - 1) % 7]), d.day, num (d.games).c_str (), num (d.snack).c_str (), signedNum (d.net ()).c_str (), d.guests);
	}
}
static void statsP ()
{
	if (!frame (tr ("Bilan et prix"), "i_stats", 960, 590, C_BLUE)) return;
	graph (g_x + 22, g_y + 40, 560, 270);
	float x = g_x + 600, y = g_y + 40;
	U.rect (x, y, 338, 150, 16, 0xffffff), U.text (x + 16, y + 26, 15, tr ("Le prix des parties"), C_INK, LEFT, TITLE), notch (x + 38, y + 38, A.price[0], "Doux : ils jouent plus et sortent contents. Élevé : l'inverse, mais ça rapporte tout de suite.");
	int64_t pw = A.hist.empty () ? A.maintenance () : A.hist.back ().power, wg = 0; for (auto &w : A.staff) wg += w.wage ();
	stat (x + 16, y + 98, 306, "i_bolt", tr ("Courant et entretien, par jour"), num (pw)), stat (x + 16, y + 124, 306, "i_people", tr ("Salaires, par jour"), num (wg));
	y += 162;
	U.rect (x, y, 338, 160, 16, 0xffffff); personPic ("barnabe", 0, x + 46, y + 56, 84);
	U.text (x + 96, y + 28, 15, tr ("La semaine contre Mégafun"), C_INK, LEFT, TITLE);
	int64_t m = std::max<int64_t> (1, std::max (A.weekG, A.rivalG));
	U.text (x + 96, y + 52, 13, tr ("Vous"), C_SOFT), U.bar (x + 170, y + 42, 110, 13, (float) A.weekG / (float) m, C_GREEN), U.text (x + 324, y + 53, 14, num (A.weekG), C_INK, RIGHT, TITLE);
	U.text (x + 96, y + 76, 13, "Mégafun", C_SOFT), U.bar (x + 170, y + 66, 110, 13, (float) A.rivalG / (float) m, C_RED), U.text (x + 324, y + 77, 14, num (A.rivalG), C_INK, RIGHT, TITLE);
	U.para (x + 18, y + 98, 304, 13.5f, fmt (tr ("Le plus de clients avant dimanche soir gagne la semaine. Semaines gagnées : %d sur %d."), (int) A.stat[ST_WEEKS], A.weeks), C_SOFT);
	// la salle
	float X = g_x + 22, Y = g_y + 326;
	U.rect (X, Y, 275, 196, 16, 0xffffff), U.rect (X + 285, Y, 275, 196, 16, 0xffffff), U.rect (X + 578, Y + 48, 338, 148, 16, 0xffffff);
	int mc = 0, br = 0, un = 0; for (auto &q : A.items) if (q.def >= 0) mc += q.machine (), br += q.state == 1, un += !q.reach;
	stat (X + 14, Y + 32, 247, "i_build", tr ("Machines"), num (mc)), stat (X + 14, Y + 60, 247, "i_wrench", tr ("En panne"), num (br), br ? C_RED : C_INK), stat (X + 14, Y + 88, 247, "i_bulb", tr ("Coins à thème"), num ((int64_t) A.corners.size ())), stat (X + 14, Y + 116, 247, "i_heart", tr ("Charme"), fmt ("%d", (int) A.beauty ())), stat (X + 14, Y + 144, 247, "i_broom", tr ("Déchets par terre"), num ((int64_t) A.trash.size ()), A.trash.size () > 8 ? C_RED : C_INK), stat (X + 14, Y + 172, 247, "i_door", tr ("Hors d'atteinte"), num (un), un ? C_RED : C_INK);
	X += 285;
	stat (X + 14, Y + 32, 247, "i_people", tr ("Clients en tout"), num (A.stat[ST_GUESTS])), stat (X + 14, Y + 60, 247, "i_happy", tr ("Repartis ravis"), num (A.stat[ST_HAPPY])), stat (X + 14, Y + 88, 247, "cab_maze", tr ("Parties jouées"), num (A.stat[ST_PLAYS])), stat (X + 14, Y + 116, 247, "i_food", tr ("Plats servis"), num (A.stat[ST_DISHES])), stat (X + 14, Y + 144, 247, "i_coin", tr ("Gagné en tout"), num (A.stat[ST_EARNED])), stat (X + 14, Y + 172, 247, "i_clock", tr ("Temps de jeu"), dur (A.played));
	X += 293;
	// ce qui marche le mieux aujourd'hui
	U.text (X + 16, Y + 74, 15, tr ("Les vedettes du jour"), C_INK, LEFT, TITLE);
	std::vector<const Item *> v; for (auto &q : A.items) if (q.def >= 0 && q.today > 0) v.push_back (&q);
	std::sort (v.begin (), v.end (), [] (const Item *a, const Item *b) { return a->today > b->today; });
	for (size_t i = 0; i < v.size () && i < 4; i++) { float yy = Y + 98 + (float) i * 26; U.icon (W.modelOf (*v[i]), X + 28, yy - 5, 28, W.variantOf (*v[i])), U.fit (X + 46, yy, 14, 200, A.itemName (*v[i]), C_SOFT), U.text (X + 322, yy, 14.5f, num (v[i]->today), C_INK, RIGHT, TITLE); }
	if (U.button (g_x + 22, g_y + 536, 200, 38, tr ("Médailles"), 0xd9a514, true, "i_trophy", 15)) P.open (PN_MEDALS);
	if (A.borrowable () > 0 && A.money < 300 * A.star) { if (U.button (g_x + 234, g_y + 536, 300, 38, tr ("Demander à tante Gilda"), C_PURPLE, true, "gilda", 15)) P.open (PN_LOAN); }
	if (A.loan > 0) U.text (g_x + 920, g_y + 562, 14, fmt (tr ("À rendre à Gilda : %s"), num (A.loan).c_str ()), C_PURPLE, RIGHT, TITLE);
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

// --- la gestion : l'énergie, l'argent, la réserve ---------------------------------------------------------------------

static std::string kvaText (float v) { return dec (v, 1); }
static void toggle (float x, float y, float w, const char *n, bool &v, const char *help)
{
	bool o = U.hot (x, y, w, 34);
	U.rect (x, y, w, 34, 12, o ? 0xfff3cf : 0xffffff), U.fit (x + 12, y + 22, 14, w - 74, tr (n), C_INK);
	U.rect (x + w - 54, y + 6, 44, 22, 11, v ? C_GREEN : C_GREY), U.pie (x + w - (v ? 21 : 43), y + 17, 9, 1, 0xffffff);
	if (o) U.tip = tr (help);
	if (U.area (x, y, w, 34)) v = !v, sfx ("click");
}
static uint32_t loadCol (float f) { return f > 1 ? C_RED : f > .85f ? C_ORANGE : C_GREEN; }

static void buyRow (float x, float y, float w, const char *ico, const char *n, const std::string &s, const std::string &b, bool have, bool on, const char *help, int &hit, int id)
{
	U.rect (x, y, w, 56, 14, have ? 0xdff5e1 : 0xffffff), U.icon (ico, x + 28, y + 27, 48), U.fit (x + 56, y + 24, 15, w - 190, tr (n), C_INK, LEFT, TITLE), U.fit (x + 56, y + 43, 12.5f, w - 190, s, C_SOFT);
	if (U.hot (x, y, w - 130, 56)) U.tip = tr (help);
	if (have) U.icon ("i_check", x + w - 34, y + 27, 36); else if (U.button (x + w - 124, y + 12, 112, 32, b, on ? C_GREEN : C_GREY, true, nullptr, 13.5f)) hit = id;
}

static void energyP ()
{
	if (!frame (tr ("L'énergie"), "i_bolt", 960, 590, 0xd9a514)) return;
	float x = g_x + 22, y = g_y + 40, cap = A.cap (), top = cap * 1.15f; int now = std::clamp ((int) A.hour () - 10, 0, 11);
	for (int i = 0; i < 12; i++) top = std::max (top, std::max (A.loadH[i], A.loadY[i]) * 1.05f);
	U.rect (x, y, 560, 236, 16, 0xffffff), U.text (x + 16, y + 26, 15, tr ("La charge, heure par heure"), C_INK, LEFT, TITLE);
	float bx = x + 52, by = y + 200, bh = 150;
	for (int i = 0; i < 12; i++) {
		float X = bx + (float) i * 41;
		if (A.loadY[i] > 0) U.rect (X, by - bh * A.loadY[i] / top, 34, bh * A.loadY[i] / top, 5, 0xdde4f1);
		if (A.loadH[i] > 0) U.rect (X + 6, by - bh * A.loadH[i] / top, 22, bh * A.loadH[i] / top, 5, loadCol (A.loadH[i] / cap), i == now ? 1 : .85f);
		U.text (X + 17, by + 17, 12, fmt ("%d h", i + 10), i == now ? C_INK : C_SOFT, CENTER);
	}
	float cy = by - bh * cap / top; U.line (bx - 6, cy, bx + 492, cy, 2.5f, C_RED), U.text (bx - 10, cy + 5, 13, kvaText (cap), C_RED, RIGHT, TITLE);
	U.text (x + 544, y + 26, 12.5f, tr ("en gris : hier"), C_SOFT, RIGHT);
	// le contrat
	x = g_x + 600; U.rect (x, y, 338, 236, 16, 0xffffff), U.text (x + 16, y + 26, 15, tr ("Votre ligne"), C_INK, LEFT, TITLE);
	U.bar (x + 16, y + 38, 306, 18, A.kva / cap, loadCol (A.kva / cap)), U.text (x + 169, y + 52, 13, fmt (tr ("%s sur %s kVA"), kvaText (A.kva).c_str (), kvaText (cap).c_str ()), C_INK, CENTER, TITLE);
	stat (x + 16, y + 82, 306, "i_plug", tr ("Consommé aujourd'hui"), fmt ("%d kWh", (int) A.d.kwh));
	stat (x + 16, y + 106, 306, "i_coin", tr ("Abonnement, par semaine"), num ((int64_t) (cap * SUBSCRIPTION + .5f)));
	stat (x + 16, y + 130, 306, "i_sun", tr ("Le soleil, en ce moment"), kvaText (A.sun) + " kVA");
	if (A.gadgets & GR_BATTERY) stat (x + 16, y + 154, 306, "i_bolt", tr ("Batterie"), fmt ("%d %%", (int) (A.battery * 2.5f)));
	if (A.gridNext >= 0) U.para (x + 16, y + 172, 306, 14, A.gridDay > A.day ? fmt (tr ("L'électricienne passe %s : %s kVA."), A.gridDay - A.day == 1 ? tr ("demain") : tr ("après-demain"), kvaText (GRIDS[A.gridNext].kva).c_str ()) : std::string (tr ("L'électricienne arrive ce matin.")), 0x2b8a36, CENTER);
	else if (A.grid + 1 < NGRIDS) {
		const GridDef &q = GRIDS[A.grid + 1];
		U.text (x + 169, y + 180, 12.5f, fmt (tr ("abonnement : %s par semaine, délai : deux jours"), num ((int64_t) (q.kva * SUBSCRIPTION + .5f)).c_str ()), C_SOFT, CENTER);
		if (U.button (x + 16, y + 190, 306, 36, fmt (tr ("Passer à %s kVA"), kvaText (q.kva).c_str ()) + "  ·  " + num (q.cost), A.money >= q.cost ? C_GREEN : C_GREY, true, "i_bolt", 15)) { if (!A.askGrid ()) fail (); else toast (tr ("Demande envoyée : l'électricienne passe dans deux jours."), "i_bolt"), sfx ("item"); }
	} else U.text (x + 169, y + 206, 14, tr ("La plus grosse ligne du quartier"), C_SOFT, CENTER);
	// consommer moins
	x = g_x + 22, y = g_y + 288; int hit = 0, left = 0; int64_t lc = 0; for (int k = 0; k < NROOMS; k++) if (A.open (k) && !(A.led >> k & 1)) left++, lc += A.ledCost (k);
	auto st = [&] (int s, int64_t c) { return A.star < s ? fmt (tr ("%d étoiles"), s) : num (c); };
	buyRow (x, y, 455, "i_bulb", "Ampoules LED", left ? fmt (tr ("%d pièces à équiper"), left) : std::string (tr ("Partout")), st (2, lc), !left, A.star >= 2 && A.money >= lc, "L'éclairage tire moitié moins, et la salle est plus belle.", hit, 1);
	buyRow (x + 463, y, 453, "i_clock", "Veille automatique", tr ("Une machine sans joueur tire deux fois moins"), st (3, A.gadgetCost (GR_ECO)), A.gadgets & GR_ECO, A.star >= 3 && A.money >= A.gadgetCost (GR_ECO), "En veille, une machine garde un tiers de sa puissance. Avec elle, un sixième.", hit, 2);
	buyRow (x, y + 62, 455, "i_sun", "Ombrières solaires", fmt (tr ("%d sur 3, sur le parking"), A.solar), st (3, A.solarCost ()), A.solar >= 3, A.star >= 3 && A.money >= A.solarCost (), "Jusqu'à 4 kVA chacune à midi. Rien le soir, peu sous la pluie.", hit, 3);
	buyRow (x + 463, y + 62, 453, "i_plug", "Batterie", tr ("Aide la ligne le soir, efface les coupures"), st (4, A.gadgetCost (GR_BATTERY)), A.gadgets & GR_BATTERY, A.star >= 4 && A.money >= A.gadgetCost (GR_BATTERY), "Elle prend le soleil en trop et rend quand la ligne approche de sa limite.", hit, 4);
	if (hit == 1) { bool ok = true; for (int k = 0; k < NROOMS && ok; k++) if (A.open (k) && !(A.led >> k & 1)) ok = A.buyLed (k); if (!ok) fail (); else sfx ("upgrade"); }
	else if (hit) { bool ok = hit == 2 ? A.buyGadget (GR_ECO) : hit == 3 ? A.buySolar () : A.buyGadget (GR_BATTERY); if (!ok) fail (); else sfx ("upgrade"); }
	// les contrats
	y += 132; U.text (x + 4, y + 14, 15, tr ("Les contrats"), C_INK, LEFT, TITLE); if (A.star < 3) U.text (x + 110, y + 14, 13, tr ("à partir de trois étoiles"), C_SOFT);
	for (int i = 0; i < NCONTRACTS; i++) { bool v = A.contracts >> i & 1, w = v; toggle (x + (float) i * 308, y + 24, 300, CONTRACTS[i].name, v, CONTRACTS[i].text); if (v != w && !A.toggleContract (1 << i)) fail (); }
	y += 76; int off = A.offN ();
	if (U.button (x, y, 300, 38, tr ("Éteindre les plus gourmandes"), C_ORANGE, true, "i_bolt", 14.5f)) { int n = A.shed (); toast (n ? fmt (tr ("%d machines éteintes."), n) : std::string (tr ("Rien à éteindre : la ligne tient.")), "i_bolt"); }
	if (off && U.button (x + 308, y, 300, 38, fmt (tr ("Tout rallumer (%d)"), off), C_GREEN, true, "i_bulb", 14.5f)) for (size_t i = 0; i < A.items.size (); i++) if (A.items[i].def >= 0 && A.items[i].off) A.setOff ((int) i, false);
	if (U.button (x + 616, y, 300, 38, tr (W.heat ? "Couleurs normales (G)" : "Voir ce qui rapporte (G)"), C_BLUE, true, "i_stats", 14.5f)) W.heat = !W.heat, P.close ();
}

static void moneyP ()
{
	if (!frame (tr ("L'argent"), "i_bill", 960, 590, C_GREEN)) return;
	float x = g_x + 22, y = g_y + 40;
	// les sept jours qui viennent
	int64_t inc = 0; int n = 0; for (size_t i = A.hist.size (); i-- > 0 && n < 3; n++) inc += A.hist[i].games + A.hist[i].snack - A.hist[i].lots; if (n) inc /= n;
	int64_t v[8], need = A.dayNeed (), owed = A.owed (), m = A.money, hi = 1, lo = 0; bool flag[8] = {}; v[0] = m;
	int64_t bills = 0; for (auto &b : A.bills) bills += b.total ();
	int64_t run = owed - bills; m -= bills;
	for (int i = 1; i < 8; i++) { int wd = (A.weekday () + i - 1) % 7; m += inc, run += need; if (wd == 6) m -= run, run = 0, flag[i] = true; v[i] = m; }
	for (int64_t k : v) hi = std::max (hi, k), lo = std::min (lo, k);
	U.rect (x, y, 560, 226, 16, 0xffffff), U.text (x + 16, y + 26, 15, tr ("Si tout continue comme ces jours-ci"), C_INK, LEFT, TITLE);
	auto Y = [&] (int64_t k) { return y + 186 - 126 * (float) (k - lo) / (float) std::max<int64_t> (1, hi - lo); };
	U.line (x + 20, Y (0), x + 540, Y (0), 1.5f, C_LINE);
	for (int i = 0; i < 8; i++) {
		float X = x + 46 + (float) i * 67;
		if (i) U.line (X - 67, Y (v[i - 1]), X, Y (v[i]), 4, v[i] < 0 ? C_RED : C_GREEN);
		U.text (X, y + 210, 12, i ? std::string (tr (DAYS[(A.weekday () + i - 1) % 7])).substr (0, 3) : std::string (tr ("Là")), C_SOFT, CENTER);
	}
	for (int i = 0; i < 8; i++) { float X = x + 46 + (float) i * 67; U.pie (X, Y (v[i]), 6, 1, v[i] < 0 ? C_RED : C_GREEN); if (flag[i]) U.icon ("i_bill", X, Y (v[i]) - 20, 30); if (!i || i == 7 || flag[i]) U.text (X, Y (v[i]) + (flag[i] ? (Y (v[i]) > y + 176 ? -38.0f : 20.0f) : -11.0f), 12.5f, num (v[i]), v[i] < 0 ? C_RED : C_INK, CENTER, TITLE, 1, 0xffffff, 3); }
	// la prochaine facture
	float X = g_x + 600; U.rect (X, y, 338, 226, 16, 0xffffff), U.text (X + 16, y + 26, 15, tr ("La facture de dimanche"), C_INK, LEFT, TITLE);
	int64_t sum = 0; float yy = y + 52;
	for (int i = 0; i < NBL; i++) { if (i >= BL_GOODS && !A.due[i]) continue; stat (X + 16, yy, 306, BILLICONS[i], tr (BILLNAMES[i]), num (A.due[i])), sum += A.due[i], yy += 24; }
	U.line (X + 16, y + 172, X + 322, y + 172, 2, C_LINE), stat (X + 16, y + 194, 306, "i_bill", tr ("À garder de côté"), num (owed), A.money < owed ? C_RED : C_INK), U.text (X + 322, y + 214, 12.5f, fmt (tr ("environ %s de plus chaque jour"), num (need).c_str ()), C_SOFT, RIGHT);
	// ce qui attend d'être payé
	y += 240;
	if (A.bills.empty ()) { U.rect (x, y, 560, 92, 16, 0xdff5e1), U.icon ("i_check", x + 44, y + 44, 54), U.text (x + 84, y + 42, 17, tr ("Aucune facture en attente"), 0x2b8a36, LEFT, TITLE), U.fit (x + 84, y + 64, 13.5f, 460, A.trust >= 3 ? fmt (tr ("%d semaines sans retard : les fournisseurs vous font crédit jusqu'au dimanche."), A.trust) : std::string (tr ("Après trois semaines sans retard, les fournisseurs feront crédit.")), C_SOFT); }
	else {
		const Bill &b = A.bills[0]; int left = b.limit () - A.day;
		U.rect (x, y, 560, 92, 16, b.late ? 0xffdfe0 : C_CREAM), U.icon ("i_bill", x + 44, y + 44, 70), U.text (x + 88, y + 34, 18, fmt (tr ("À payer : %s"), num (b.total ()).c_str ()), C_INK, LEFT, TITLE);
		U.fit (x + 88, y + 56, 13.5f, 320, b.late ? std::string (tr (A.strike () ? "En retard : l'équipe est en grève." : "En retard : l'équipe fera grève lundi.")) : fmt (tr ("avant vendredi soir (%d jours)"), std::max (0, left)), b.late ? C_RED : C_SOFT);
		if (A.bills.size () > 1) U.text (x + 88, y + 76, 13, fmt (tr ("et %d autre"), (int) A.bills.size () - 1), C_RED);
		if (U.button (x + 416, y + 24, 130, 44, tr ("Payer"), A.money >= b.total () ? C_GREEN : C_GREY, true, "i_coin", 17)) { if (!A.payBill (0)) fail (); }
	}
	U.rect (X, y, 338, 92, 16, 0xffffff), stat (X + 16, y + 30, 306, "i_door", tr ("Loyer, par semaine"), num (A.rentWeek ())), U.para (X + 16, y + 42, 306, 13, tr ("Il monte à chaque pièce ajoutée. Le prix des travaux se paie une fois."), C_SOFT);
	y += 106;
	toggle (x, y, 560, "Payer les factures toutes seules", A.autoPay, "Dimanche soir, si l'argent est là");
	toggle (x, y + 40, 560, "Gilda m'aide pour tout", A.assist, "Elle paie, commande, dépanne le stock et fait augmenter la ligne. Rien ne saute. Vous gardez le reste.");
	if (A.loan > 0) U.text (X + 169, y + 22, 14, fmt (tr ("À rendre à Gilda : %s"), num (A.loan).c_str ()), C_PURPLE, CENTER, TITLE);
	else if (U.button (X, y, 338, 34, tr ("Demander à tante Gilda"), C_PURPLE, A.money < owed + 300 * A.star, "gilda", 14.5f)) { P.open (PN_LOAN); return; }
	if (U.button (X, y + 40, 338, 34, tr (W.heat ? "Couleurs normales (G)" : "Voir ce qui rapporte (G)"), C_BLUE, true, "i_stats", 14.5f)) { W.heat = !W.heat, P.close (); return; }
	// ce qui coûte plus qu'il ne rapporte
	const Item *w = nullptr; for (auto &q : A.items) if (q.def >= 0 && q.machine () && q.age >= 2 && (!w || q.net < w->net)) w = &q;
	if (w && w->net < 0) U.icon (W.modelOf (*w), x + 20, y + 98, 36, W.variantOf (*w)), U.fit (x + 44, y + 103, 14, 860, fmt (tr ("La lanterne rouge : %s a coûté %s de plus qu'elle n'a rapporté hier."), A.itemName (*w).c_str (), num (-(int64_t) w->net).c_str ()), C_RED);
	else { const Item *b = nullptr; for (auto &q : A.items) if (q.def >= 0 && q.machine () && (!b || q.net > b->net)) b = &q; if (b && b->net > 0) U.icon (W.modelOf (*b), x + 20, y + 98, 36, W.variantOf (*b)), U.fit (x + 44, y + 103, 14, 860, fmt (tr ("La meilleure hier : %s, %s une fois tout payé."), A.itemName (*b).c_str (), num ((int64_t) b->net).c_str ()), 0x2b8a36); }
}

static void stockP ()
{
	if (!frame (tr ("Le stock du snack"), "i_shelf", 980, 600, C_TEAL)) return;
	std::vector<int> v; for (int g = 0; g < NGOODS; g++) if (A.active (g) || A.have (g) || A.incoming (g)) v.push_back (g);
	float x = g_x + 20, y = g_y + 38, W_ = 940;
	int st = A.stored (), mx = A.storeMax (), n = 0; int64_t c = 0;
	for (int g = 0; g < NGOODS; g++) n += P.cart[g], c += A.cratePrice (g, P.sup) * P.cart[g];
	U.text (x + 4, y + 20, 15, fmt (tr ("%d caisses sur %d"), st + n, mx), st + n > mx ? C_RED : C_INK, LEFT, TITLE), U.bar (x + 170, y + 8, 250, 14, (float) (st + n) / (float) mx, st + n > mx ? C_RED : C_TEAL);
	if (U.hot (x, y, 420, 28)) U.tip = tr ("Une étagère de réserve ou un grand frigo ajoute douze caisses. Une caisse : dix pièces.");
	U.fit (x + W_, y + 20, 13.5f, 480, A.promo >= 0 ? fmt (tr ("Promotion de la semaine : %s, 30 %% de moins"), tr (goodOf (A.promo).name)) : std::string (tr ("On achète fini, on vend frais : ce qui périme est perdu.")), A.promo >= 0 ? C_ORANGE : C_SOFT, RIGHT);
	y += 34;
	static const float CX[6] = { 210, 330, 428, 520, 676, 830 }; static const char *H[6] = { "En stock", "Vendus par jour", "En route", "Garder (caisses)", "Commander", "La caisse" };
	for (int i = 0; i < 6; i++) U.fit (x + CX[i] + 24, y + 12, 12.5f, 130, tr (H[i]), C_SOFT, CENTER);
	y += 18;
	float rh = std::min (42.0f, 350 / (float) std::max<size_t> (1, v.size ()));
	if (v.empty ()) U.text (x + W_ / 2, y + 120, 16, tr ("Rien à vendre pour l'instant : un distributeur, ou un comptoir et sa carte."), C_SOFT, CENTER);
	auto step = [&] (float X, float Y, int &k, int lo, int hi) { for (int s : { -1, 1 }) { float q = X + 24 + (float) s * 34; bool o = U.hot (q - 12, Y - 12, 24, 24); U.pie (q, Y, 12, 1, o ? C_BLUE : 0xc3cee2), U.line (q - 5, Y, q + 5, Y, 3, 0xffffff); if (s > 0) U.line (q, Y - 5, q, Y + 5, 3, 0xffffff); if (U.area (q - 12, Y - 12, 24, 24)) k = std::clamp (k + s, lo, hi), sfx ("click"); } };
	for (int g : v) {
		const Good q = goodOf (g); int h = A.have (g), in = A.incoming (g), last = A.lastDay (g); bool on = A.active (g); float cy = y + rh / 2;
		U.rect (x, y + 1, W_, rh - 3, 10, !on ? 0xe6ebf4 : !h ? 0xffe3e3 : 0xffffff), U.icon (q.model, x + 24, cy, rh * .92f, 0, 1, !h), U.fit (x + 48, cy + 5, 14.5f, 150, tr (q.name), on ? C_INK : C_SOFT, LEFT, TITLE);
		U.text (x + CX[0] + 12, cy + 5, 15.5f, num (h), h ? C_INK : C_RED, CENTER, TITLE);
		if (h) { int d = last - A.day; U.text (x + CX[0] + 62, cy + 5, 12, d <= 0 ? std::string (tr ("ce soir !")) : fmt (tr ("%d j"), d), d <= 1 ? C_ORANGE : C_SOFT, CENTER); }
		U.text (x + CX[1] + 24, cy + 5, 14, on ? fmt ("%d", (int) (A.sold[g] + .5f)) + (A.soldDay[g] ? fmt ("  (%d)", A.soldDay[g]) : std::string ()) : std::string (tr ("hors carte")), C_SOFT, CENTER);
		U.text (x + CX[2] + 24, cy + 5, 14.5f, in ? "+" + num (in) : "-", in ? 0x2b8a36 : C_GREY, CENTER, TITLE);
		step (x + CX[3], cy, A.hold[g], -1, 40), U.text (x + CX[3] + 24, cy + 5, 13.5f, A.hold[g] < 0 ? std::string (tr ("auto")) : fmt ("%d", A.hold[g]), A.hold[g] < 0 ? C_BLUE : C_INK, CENTER, TITLE);
		step (x + CX[4], cy, P.cart[g], 0, 40), U.text (x + CX[4] + 24, cy + 5, 15, fmt ("%d", P.cart[g]), P.cart[g] ? C_INK : C_GREY, CENTER, TITLE);
		int64_t p = A.cratePrice (g, P.sup); cost (x + CX[5] - 6, cy + 5, "i_coin", p, true, 14); if (A.promo == g) U.text (x + CX[5] + 74, cy + 5, 12.5f, "-30 %", C_ORANGE, CENTER, TITLE);
		y += rh;
	}
	// le fournisseur
	y = g_y + 446;
	for (int s = 0; s < NSUPPLIERS; s++) {
		std::string why; bool ok = A.supplierOk (s, &why), o = U.hot (x + (float) s * 232, y, 224, 64); float X = x + (float) s * 232;
		U.rect (X, y, 224, 64, 14, P.sup == s ? 0xdff5e1 : o ? 0xfff3cf : 0xffffff); if (P.sup == s) U.border (X, y, 224, 64, 14, 3, C_GREEN);
		personPic (SUPPLIERS[s].model, SUPPLIERS[s].variant, X + 30, y + 32, 58), U.fit (X + 60, y + 26, 14.5f, 156, tr (SUPPLIERS[s].name), ok ? C_INK : C_SOFT, LEFT, TITLE);
		U.fit (X + 60, y + 47, 12.5f, 156, ok ? tr (s == SU_MARKET ? "demain matin" : s == SU_WHOLE ? "après-demain, -15 %" : "dans l'heure, +40 %") : why, ok ? C_SOFT : C_RED);
		if (o) U.tip = tr (SUPPLIERS[s].text);
		if (U.area (X, y, 224, 64)) P.sup = s, sfx ("click");
	}
	if (U.button (x + 704, y + 6, 236, 50, n ? fmt (tr ("Commander %d"), n) + "  ·  " + num (c) : std::string (tr ("Commander")), n ? C_GREEN : C_GREY, true, "i_truck", 16)) { if (A.order (P.cart, P.sup)) { for (int &k : P.cart) k = 0; toast (tr (P.sup == SU_FLASH ? "Flash est en route." : "C'est commandé."), "i_truck"), sfx ("item"); } else fail (); }
	// la commande type
	y += 74; bool au = A.autoOrder || A.assist; toggle (x, y, 300, "Commande type, chaque soir", A.autoOrder, "Elle rachète ce qui se vend. « Garder » : auto suit les ventes ; un nombre fixe un niveau ; zéro, jamais.");
	if (au) {
		U.text (x + 316, y + 22, 13.5f, tr ("Jours d'avance"), C_SOFT); for (int i = 1; i < 5; i++) if (U.button (x + 426 + (float) i * 34, y + 2, 30, 30, fmt ("%d", i), A.cover == i ? C_BLUE : C_GREY, true, nullptr, 14)) A.cover = i;
		for (int s = 0; s < 2; s++) if (U.button (x + 612 + (float) s * 166, y + 2, 160, 30, tr (s ? "Au grossiste" : "Au marché"), A.autoSup == s ? C_BLUE : C_GREY, true, nullptr, 13.5f)) { if (A.star >= SUPPLIERS[s].star) A.autoSup = s; else toast (tr ("À partir de deux étoiles."), "i_cross"); }
	}
}

static void tellP ()
{
	const TellDef &q = TELLS[std::clamp (P.arg, 0, NTELLS - 1)];
	if (!frame (tr (q.title), nullptr, 660, 310, C_PURPLE, false)) return;
	personPic (q.who, 0, g_x + 104, g_y + 150, 200);
	U.para (g_x + 214, g_y + 50, 420, 16.5f, tr (q.text), C_INK);
	int to = P.arg == TL_POWER || P.arg == TL_TRIP || P.arg == TL_STAR3 || P.arg == TL_STAR4 ? PN_ENERGY : P.arg == TL_STOCK || P.arg == TL_STAR2 ? PN_STOCK : PN_MONEY;
	if (U.button (g_x + 214, g_y + 246, 200, 44, tr ("D'accord"), C_GREEN, true, nullptr, 17) || P.enter) { P.close (); return; }
	if (U.button (g_x + 424, g_y + 246, 210, 44, tr ("Voir"), C_BLUE, true, to == PN_ENERGY ? "i_bolt" : to == PN_STOCK ? "i_shelf" : "i_bill", 16)) P.open (to);
}

// --- les annonces -----------------------------------------------------------------------------------------------------

static void dayP ()
{
	if (!A.night || A.hist.empty ()) { P.close (); return; }
	const DaySum &d = A.hist.back ();
	if (!frame (fmt (tr ("Bilan du jour %d"), d.day), "i_clock", 760, 540, 0x3a3f8a, false)) return;
	float t = (float) (P.t - P.panelT), x = g_x + 28, y = g_y + 44;
	struct R { const char *i, *n; int64_t v; }; const R r[7] = { { "i_coin", "Machines", d.games }, { "i_food", "Snack", d.snack }, { "i_box", "Stock et lots", -d.lots }, { "i_people", "Salaires", -d.wages }, { "i_bolt", "Courant et entretien", -d.power }, { "i_door", "Loyer", -d.rent }, { "i_card", "Divers", d.other } };
	U.rect (x, y, 390, 300, 18, 0xffffff);
	int64_t sum = 0;
	for (int i = 0; i < 7; i++) { float a = clampf ((t - .25f - (float) i * .12f) * 5, 0, 1); if (a > 0) stat (x + 18, y + 32 + (float) i * 30, 354, r[i].i, tr (r[i].n), signedNum ((int64_t) ((float) r[i].v * a)), r[i].v < 0 ? C_RED : C_INK); sum += r[i].v; }
	U.line (x + 18, y + 230, x + 372, y + 230, 2, C_LINE);
	float a = clampf ((t - 1.2f) * 4, 0, 1); U.text (x + 18, y + 272, 22, tr ("Résultat"), C_INK, LEFT, TITLE, a), U.fit (x + 18, y + 290, 12.5f, 230, A.weekday () == 6 && A.lastBill ? fmt (tr (A.bills.empty () ? "Facture de la semaine : %s, payée" : "Facture de la semaine : %s, à payer"), num (A.lastBill).c_str ()) : fmt (tr ("À garder pour dimanche : %s"), num (A.owed ()).c_str ()), A.money < A.owed () ? C_RED : C_SOFT, LEFT, BODY, a), U.text (x + 372, y + 274, 30 * (.7f + .3f * U.pop (t - 1.2f)), signedNum (sum), sum < 0 ? C_RED : 0x2b9a3a, RIGHT, TITLE, a);
	float X = x + 406;
	U.rect (X, y, 298, 300, 18, 0xffffff);
	const DaySum *p = A.hist.size () > 1 ? &A.hist[A.hist.size () - 2] : nullptr;
	auto cmp = [&] (int i, const char *ic, const char *n, int v, int o) { float yy = y + 36 + (float) i * 34; stat (X + 16, yy, 214, ic, tr (n), num (v)); if (p && v != o) U.text (X + 284, yy, 13, signedNum (v - o), v > o ? 0x2b9a3a : C_RED, RIGHT, TITLE); };
	cmp (0, "i_people", "Clients", d.guests, p ? p->guests : 0), cmp (1, "i_happy", "Ravis", d.happy, p ? p->happy : 0), cmp (2, "cab_maze", "Parties", d.plays, p ? p->plays : 0), cmp (3, "i_food", "Plats", d.dishes, p ? p->dishes : 0), cmp (4, "i_gift", "Lots", d.prizes, p ? p->prizes : 0);
	stat (X + 16, y + 206, 214, "i_heart", tr ("Réputation"), dec (d.rep, 2)); if (p) { float dr = d.rep - p->rep; U.text (X + 284, y + 206, 13, (dr < 0 ? "-" : "+") + dec (fabsf (dr), 2), dr >= 0 ? 0x2b9a3a : C_RED, RIGHT, TITLE); }
	U.line (X + 16, y + 230, X + 282, y + 230, 2, C_LINE);
	U.text (X + 16, y + 256, 13.5f, tr ("La semaine"), C_SOFT), U.text (X + 282, y + 256, 14, fmt ("%s – %s", num (A.weekG).c_str (), num (A.rivalG).c_str ()), A.weekG >= A.rivalG ? 0x2b9a3a : C_INK, RIGHT, TITLE), U.bar (X + 16, y + 268, 266, 12, (float) A.weekG / (float) std::max<int64_t> (1, A.rivalG), C_GREEN);
	// un conseil : ce qui a le plus gêné
	int br = 0, full = 0; for (auto &q : A.items) if (q.def >= 0) br += q.state == 1, full += !q.reach;
	const Item *red = nullptr; for (auto &q : A.items) if (q.def >= 0 && q.machine () && q.age >= 3 && !q.off && q.net < -4 && (!red || q.net < red->net)) red = &q;
	std::string c = A.overdue () ? std::string (tr ("Une facture traîne, mon grand. Paie-la, ou demande-moi.")) : A.bills.size () && A.money < A.owed () ? std::string (tr ("La caisse ne couvre pas la facture. Tu as jusqu'à vendredi.")) : d.peak > A.cap () * .95f && A.gridNext < 0 && !A.assist ? std::string (tr ("Les néons ont tremblé, ce soir. Une ligne plus grosse, ou quelques machines éteintes ?")) : red && A.day % 3 == 0 ? fmt (tr ("%s te coûte %s par jour. Une autre machine ferait mieux à sa place."), A.itemName (*red).c_str (), num (-(int64_t) red->net).c_str ()) : d.away > 8 ? fmt (tr ("%d personnes sont reparties : c'était plein. Plus de machines ou une pièce de plus, et elles entreront."), d.away) : full ? std::string (tr ("Une machine est hors d'atteinte : gardez une case libre devant.")) : A.trash.size () > 10 ? std::string (tr ("Le sol colle. Des poubelles, et quelqu'un pour les vider ?")) : A.level >= 5 && !A.count ("snackbar") ? std::string (tr ("On m'a demandé dix fois où manger. Un comptoir du snack changerait tout.")) : A.count ("prizebar") && A.shelfN () < 4 ? std::string (tr ("La vitrine est presque vide : ajoutez des lots.")) : A.corners.empty () ? std::string (tr ("Quatre machines de la même famille côte à côte, et vous avez un coin à thème : +20 %.")) : A.beauty () < 6 ? std::string (tr ("Quelques plantes, un néon, un joli sol : on reste plus longtemps là où c'est beau.")) : d.happy * 3 < d.guests ? std::string (tr ("Ils s'ennuient un peu : variez les machines, améliorez les anciennes.")) : std::string (tr ("Belle journée. Demain, on fait mieux."));
	personPic ("gilda", PEOPLE[W_GILDA].variant, x + 44, y + 366, 96), U.rect (x + 96, y + 322, 608, 78, 16, C_CREAM), U.para (x + 114, y + 334, 574, 15.5f, c, C_INK);
	if (U.button (U.w / 2 - 130, g_y + 474, 260, 48, t < 1.4f ? tr ("Passer") : tr ("Demain matin"), C_GREEN, true, "i_clock", 19) || P.enter) { if (t < 1.4f) P.panelT -= 2; else { P.close (); A.nextDay (); gameSave (); } }
}
static void weekP ()
{
	bool w = P.arg;
	if (!frame (tr (w ? "Semaine gagnée !" : "Semaine perdue"), "i_trophy", 620, 330, w ? 0xd9a514 : C_SLATE, false)) return;
	personPic ("barnabe", 0, g_x + 100, g_y + 140, 190);
	U.text (g_x + 210, g_y + 76, 20, fmt (tr ("Vous %s, Mégafun %s"), num (A.lastWeek[0]).c_str (), num (A.lastWeek[1]).c_str ()), C_INK, LEFT, TITLE);
	U.para (g_x + 210, g_y + 92, 380, 16.5f, tr (w ? "« Une erreur du compteur. Un coup de vent. Un lundi férié… » Barnabé cherche encore. Vous, vous encaissez la prime et des pièces." : "« Ne le prenez pas mal. Quatre étages, voyez-vous. » La semaine prochaine, un événement au bon moment peut tout changer."), C_INK);
	if (U.button (g_x + 200, g_y + 262, 220, 46, tr ("Continuer"), C_GREEN, true, nullptr, 18) || P.enter) P.close (); if (w && P.t - P.panelT < .05) confetti (120);
}
static void levelP ()
{
	int lv = P.arg;
	std::vector<std::pair<const char *, const char *>> v; for (int i = 0; i < NDEFS; i++) if (DEFS[i].level == lv && DEFS[i].cat != K_HIDDEN) v.push_back ({ DEFS[i].id, DEFS[i].name });
	for (auto &d : DISHES) if (d.level == lv) v.push_back ({ d.model, d.name }); for (auto &d : PRIZES) if (d.level == lv) v.push_back ({ d.model, d.name });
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
	static const char *N[5] = { "", "La grande salle et l'aile est sont à vendre, l'équipe grandit, et des compétiteurs passent la porte.", "Le studio et l'atelier ouvrent : créez vos jeux, restaurez des raretés. Les vidéastes arrivent.", "La scène vous attend, et les plus belles machines du monde avec.", "Vous êtes la référence. Mégafun a mis votre photo dans sa salle de réunion. Avec des fléchettes." };
	U.para (g_x + 60, g_y + 190, 580, 16, tr (N[std::clamp (P.arg, 1, 5) - 1]), C_SOFT, CENTER);
	U.text (U.w / 2, g_y + 282, 20, "+" + num (P.arg2), 0x2b9a3a, CENTER, TITLE);
	if (U.button (U.w / 2 - 110, g_y + 318, 220, 48, tr ("En avant !"), C_GREEN, true, nullptr, 19) || P.enter) P.close ();
}
static void rareP ()
{
	Item t; bool rr = P.arg >= 1000; t.def = rr ? defOf ("rare0") : P.arg, t.rare = rr ? P.arg - 1000 : -1;
	if (!frame (tr (rr ? "Une rareté restaurée !" : "Comme neuve !"), "i_wrench", 640, 370, C_ORANGE, false)) return;
	U.pie (g_x + 150, g_y + 176, 118, 1, rr ? 0xffe9b8 : 0xe3e9f5), U.icon (W.modelOf (t), g_x + 150, g_y + 172, 250, rr ? 11 + t.rare : 0);
	U.fit (g_x + 296, g_y + 92, 26, 320, A.itemName (t), C_INK, LEFT, TITLE);
	U.para (g_x + 296, g_y + 106, 310, 16.5f, rr ? fmt (tr ("Sortie en %d. "), RARES[t.rare].year) + tr (RARES[t.rare].text) : std::string (tr ("Elle ressort avec un écran neuf, déjà améliorée.")), C_SOFT);
	if (U.button (g_x + 296, g_y + 294, 150, 46, tr ("Installer"), C_GREEN, true, nullptr, 17) || P.enter) { P.close (); if (!A.stock.empty ()) setBuild (A.stock.back ().def, (int) A.stock.size () - 1); return; }
	if (U.button (g_x + 460, g_y + 294, 150, 46, tr ("Plus tard"), C_BLUE, true, nullptr, 17)) P.close ();
}
static void bugP ()
{
	if ((size_t) P.arg >= A.items.size () || A.items[(size_t) P.arg].state != 2) { P.close (); return; }
	const Item &q = A.items[(size_t) P.arg]; bool g = q.game >= 0;
	if (!frame (tr (g ? "Un bug !" : "Elle s'est déréglée"), "i_bug", 640, 320, C_PURPLE)) return;
	U.icon (W.modelOf (q), g_x + 110, g_y + 140, 190, W.variantOf (q)), U.fit (g_x + 220, g_y + 66, 20, 390, A.itemName (q), C_INK, LEFT, TITLE);
	U.para (g_x + 220, g_y + 78, 390, 16.5f, tr (g ? "Un raccourci secret donne des parties gratuites. Les joueurs l'ont trouvé avant vous." : "Elle crache des tickets à toute vitesse. Une file se forme déjà."), C_INK);
	if (U.button (g_x + 24, g_y + 226, 290, 46, tr ("Réparer tout de suite"), C_GREEN, true, "i_wrench", 16)) { A.debug (P.arg, true), P.close (); return; }
	if (U.button (g_x + 326, g_y + 226, 290, 46, tr ("Laisser faire 45 s"), C_ORANGE, true, "i_people", 16)) { A.debug (P.arg, false), P.close (); return; }
	U.text (g_x + 471, g_y + 294, 13, tr ("gratuit pour eux, tout le monde en parle"), C_SOFT, CENTER);
}
static void eventEnd ()
{
	const EventDef &e = EVENTS[std::clamp (P.arg, 1, NEVENTS - 1)];
	if (!frame (tr (e.name), nullptr, 560, 280, C_PINK)) return;
	U.icon (e.icon, g_x + 92, g_y + 124, 140), U.para (g_x + 180, g_y + 64, 350, 17, P.args, C_INK);
	if (P.arg2) U.text (g_x + 180, g_y + 164, 24, signedNum (P.arg2), P.arg2 < 0 ? C_RED : 0x2b9a3a, LEFT, TITLE);
	if (U.button (g_x + 180, g_y + 212, 200, 44, tr ("Continuer"), C_GREEN, true, nullptr, 17) || P.enter) P.close ();
}
static void loanP ()
{
	int64_t n = A.borrowable (); if (!n) { P.close (); return; }
	if (!frame (tr ("Tante Gilda"), nullptr, 620, 310, C_PURPLE)) return;
	personPic ("gilda", PEOPLE[W_GILDA].variant, g_x + 104, g_y + 140, 200);
	U.para (g_x + 214, g_y + 56, 380, 16.5f, fmt (tr ("« Fauché ? Ça arrive aux meilleurs. Ton oncle, c'était tous les jeudis. Je te prête %s. Tu me rendras %s, un peu chaque soir. Et mange quelque chose. »"), num (n).c_str (), num (n * 11 / 10).c_str ()), C_INK);
	if (U.button (g_x + 214, g_y + 238, 180, 46, tr ("Merci tata"), C_GREEN, true, nullptr, 17)) A.borrow (), P.close (), sfx ("coin"); else if (U.button (g_x + 408, g_y + 238, 180, 46, tr ("Ça ira"), C_BLUE, true, nullptr, 17)) P.close ();
}
static void cityP ()
{
	if (!frame (tr ("Une autre ville"), "van", 920, 440, C_PURPLE)) return;
	U.para (g_x + 60, g_y + 40, 800, 15.5f, fmt (tr ("Vous confiez cette salle à Zoé et repartez de zéro ailleurs, étoile comprise. Votre renom vous suit : +%d %% de recettes, et une plus grosse cagnotte. Cette partie est remplacée par la nouvelle."), (A.bonus + 1) * 15), C_SOFT, CENTER);
	for (int i = 0; i < NCITIES; i++) {
		static const char *IC[4] = { "bld1", "palm", "pine", "bld3" }; float x = g_x + 22 + (float) i * 220;
		U.rect (x, g_y + 112, 212, 300, 16, i == A.city ? C_CREAM : 0xffffff), U.icon (IC[i], x + 106, g_y + 184, 120), U.text (x + 106, g_y + 262, 18, tr (CITIES[i].name), C_INK, CENTER, TITLE), U.para (x + 12, g_y + 270, 188, 14, tr (CITIES[i].text), C_SOFT, CENTER);
		if (U.button (x + 16, g_y + 364, 180, 38, tr ("Partir"), C_GREEN, true, "van", 16)) { std::string n = A.name; int b = A.bonus + 1; startNew (P.slot, n, i, b, A.assist); return; }
	}
}
static void welcome ()
{
	if (!frame (A.bonus ? tr (CITIES[A.city].name) : tr ("Bienvenue !"), "gilda", 700, 360, 0xb84a86, false)) return;
	personPic ("gilda", PEOPLE[W_GILDA].variant, g_x + 116, g_y + 166, 230);
	U.text (g_x + 234, g_y + 66, 19, tr ("Tante Gilda"), 0xb84a86, LEFT, TITLE);
	U.para (g_x + 234, g_y + 76, 440, 16.5f, tr (A.bonus ? "Une nouvelle ville, un nouveau garage, et deux bornes qui marchent. Tu connais la chanson. Cette fois, tout le monde connaît la tienne." : "Voilà mon garage. Et voilà les deux bornes de ton oncle Paul. Elles marchent encore, je crois. Il rêvait d'une vraie salle : des machines partout, une odeur de pop-corn, des gens qui rient.\n\nMoi, j'ai mes émissions. Alors les clés sont à toi. Ouvre, ramasse les pièces, et achète la suite."), C_INK);
	if (U.button (U.w / 2 - 10, g_y + 290, 230, 48, tr ("Ouvrir la salle"), C_GREEN, true, "i_door", 19) || P.enter) P.close ();
}

// --- le menu ----------------------------------------------------------------------------------------------------------

static void help ()
{
	if (!frame (tr ("Comment jouer"), "i_help", 900, 530, C_BLUE)) return;
	static const struct { const char *i, *t, *s; } K[8] = {
		{ "i_coin", "Les pièces", "Une machine pleine s'arrête. Bouton tenu, passez de l'une à l'autre : la série rapporte plus." }, { "i_wrench", "Les pannes", "Elle fume ? Trois tapes. Un technicien le fera plus tard à votre place." },
		{ "cab_shoot", "Les coins à thème", "Quatre machines d'une même famille côte à côte : +20 % d'amusement." }, { "i_food", "Le snack", "Une faim calmée, c'est un client qui reste. Composez la carte, posez des tables." },
		{ "i_tick", "Les lots", "Les machines à tickets marchent bien mieux avec une belle vitrine." }, { "i_bulb", "Le studio", "Un genre, un thème, une touche : créez vos jeux et cherchez les bons accords." },
		{ "i_heart", "La réputation", "Beau, propre, varié : ils sortent contents et reviennent plus nombreux." }, { "i_star", "Les étoiles", "Trois objectifs sur cinq : de nouvelles pièces, machines et gens." } };
	for (int i = 0; i < 8; i++) { float x = g_x + 22 + (float) (i & 1) * 432, y = g_y + 40 + (float) (i / 2) * 94; U.rect (x, y, 424, 86, 15, 0xffffff), U.icon (K[i].i, x + 42, y + 42, 66), U.text (x + 86, y + 28, 17, tr (K[i].t), C_INK, LEFT, TITLE), U.para (x + 86, y + 34, 326, 14, tr (K[i].s)); }
	U.para (g_x + 30, g_y + 430, 840, 14, tr ("Souris : tirer pour se déplacer, molette pour zoomer, clic pour agir, clic droit ou appui long pour la fiche d'une machine.\nClavier : flèches se déplacer, A et E tourner la vue, B catalogue, M déplacer, X vendre, R tourner un objet, Espace pause, 1 et 3 la vitesse, C recentrer, P photo, F9 plein écran, Échap menu."), C_SOFT);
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
	float t = (float) P.t, cy = U.h * .2f, fl = sinf (t * 21) * sinf (t * 3.3f) > .93f ? .55f : 1;	// (un néon qui grésille)
	U.text (U.w / 2, cy, 92, "KORIN", 0x7de8ff, CENTER, TITLE, 1, 0x1668c8, 7);
	U.text (U.w / 2, cy + 82, 92, "ARCADE", 0xffd1f0, CENTER, TITLE, fl, 0xd0308c, 7);
	U.text (U.w / 2, cy + 122, 19, tr ("Votre salle, vos bornes, vos règles"), 0xffffff, CENTER, BODY, .95f, 0x140c34, 2);
	if (P.panel != PN_NONE) return;
	float w = 270, x0 = U.w / 2 - (w * 3 + 32) / 2, y = U.h * .52f;
	for (int i = 0; i < 3; i++) {
		float x = x0 + (float) i * (w + 16); bool o = U.hot (x, y, w, 176); float up = o ? 5 : 0;
		U.shadow (x, y - up, w, 176, 22, 14, .45f), U.rect (x, y - up, w, 176, 22, 0xffffff, .97f, 0xe9e4ff);
		if (s[i].bad) { U.icon ("i_cross", x + w / 2, y + 56, 60), U.para (x + 20, y + 92, w - 40, 14, tr ("Cette sauvegarde est illisible."), C_RED, CENTER); }
		else if (s[i].used) {
			U.fit (x + w / 2, y + 36 - up, 22, w - 60, s[i].name, C_INK, CENTER, TITLE), stars (x + w / 2 - 46, y + 60 - up, 26, s[i].star, 5);
			U.text (x + w / 2, y + 96 - up, 15, fmt (tr ("Niveau %d, jour %d"), s[i].level, s[i].day), C_SOFT, CENTER), U.text (x + w / 2, y + 114 - up, 13, tr (CITIES[s[i].city].name) + std::string (" · ") + dur (s[i].played), C_SOFT, CENTER);
			if (U.button (x + 40, y + 126 - up, w - 80, 38, tr ("Jouer"), C_GREEN, true, nullptr, 18)) { startLoad (i); return; }
		} else {
			U.icon ("i_star", x + w / 2, y + 58 - up, 74), U.text (x + w / 2, y + 112 - up, 15, tr ("Une place libre"), C_SOFT, CENTER);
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
	if (!frame (tr ("Nouvelle partie"), "i_star", 520, 370, C_PINK)) { P.typing = false; return; }
	U.text (U.w / 2, g_y + 64, 17, tr ("Quel nom sur la façade ?"), C_INK, CENTER, TITLE);
	U.rect (g_x + 60, g_y + 82, 400, 52, 16, 0xffffff), U.border (g_x + 60, g_y + 82, 400, 52, 16, 2.5f, C_PINK);
	bool cur = fmodf ((float) P.t, 1) < .5f; U.text (U.w / 2, g_y + 116, 20, P.input.empty () ? (cur ? "|" : "") : P.input + (cur ? "|" : " "), C_INK, CENTER, TITLE);
	if (P.input.empty ()) U.text (U.w / 2, g_y + 158, 14, tr ("Sans rien écrire : Korin Arcade"), C_SOFT, CENTER);
	for (int i = 0; i < 2; i++) {
		float X = g_x + 40 + (float) i * 224; bool on = P.help == (i == 1), o = U.hot (X, g_y + 176, 216, 92);
		U.rect (X, g_y + 176, 216, 92, 14, on ? 0xdff5e1 : o ? 0xfff3cf : 0xffffff); if (on) U.border (X, g_y + 176, 216, 92, 14, 3, C_GREEN);
		U.icon (i ? "gilda" : "manager", X + 34, g_y + 218, 74), U.text (X + 66, g_y + 204, 16, tr (i ? "Gilda m'aide" : "Je gère tout"), C_INK, LEFT, TITLE);
		U.para (X + 66, g_y + 212, 144, 12.5f, tr (i ? "Commandes et factures se font seules. À changer quand on veut." : "Le stock, le courant, les factures : à vous de jouer."), C_SOFT);
		if (U.area (X, g_y + 176, 216, 92)) P.help = i == 1, sfx ("click");
	}
	if (U.button (g_x + 150, g_y + 290, 220, 48, tr ("Ouvrir"), C_GREEN, true, "i_door", 18) || P.enter) { P.typing = false, P.enter = false; startNew (P.arg, P.input, 0, 0, P.help); }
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
	case PN_SHOP: shop (); break; case PN_STAFF: staff (); break; case PN_SNACK: snack (); break; case PN_PRIZES: prizes (); break; case PN_STUDIO: studio (); break; case PN_DILEMMA: dilemma (); break; case PN_GAME: gameOut (); break;
	case PN_MARKET: marketP (); break; case PN_EVENTS: eventsP (); break; case PN_STAR: starP (); break; case PN_STATS: statsP (); break; case PN_MEDALS: medals (); break; case PN_MENU: menu (); break; case PN_OPTIONS: options (); break;
	case PN_HELP: help (); break; case PN_WELCOME: welcome (); break; case PN_NEW: newP (); break; case PN_DELETE: deleteP (); break; case PN_LEVEL: levelP (); break; case PN_STARUP: starUp (); break; case PN_DAY: dayP (); break;
	case PN_WEEK: weekP (); break; case PN_QUEST: questP (); break; case PN_LOAN: loanP (); break; case PN_CITY: cityP (); break; case PN_RARE: rareP (); break; case PN_BUG: bugP (); break; case PN_EVENT: eventEnd (); break;
	case PN_ENERGY: energyP (); break; case PN_MONEY: moneyP (); break; case PN_STOCK: stockP (); break; case PN_TELL: tellP (); break;
	default: break;
	}
	if (P.screen == 1 && !P.photo && !P.modal ()) guideHand ();
}

}
