// panels.cpp -- Donjon SARL : le tableau de bord et les panneaux (state.h). Tout est redessiné à chaque image (ui.h).
#include "state.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>

namespace kv {

static const char *DAYS[7] = { "Lundi", "Mardi", "Mercredi", "Jeudi", "Vendredi", "Samedi", "Dimanche" };
constexpr uint32_t C_PINK = 0xe0489a, C_TEAL = 0x1fa7a0, C_SLATE = 0x6b7a99, C_OK = 0x2b9a3a;

std::string reviewText (const Review &q)
{
	std::string s = tr (REVIEWS[q.why].t[q.k]); size_t p = s.find ("%s");
	if (p != s.npos) s.replace (p, 2, q.def >= 0 ? tr (ROOMS[q.def].name) : tr ("Le donjon"));
	return s;
}
std::string reviewName (const Review &q) { return q.person >= 0 ? tr (PEOPLE[q.person].name) : FIRST[q.first]; }

// --- la main qui montre (l'apprentissage) -----------------------------------------------------------------------------

struct Guide { bool on = false; float x = 0, y = 0; };
static Guide g_g;
static int g_wantTab = -1, g_wantDef = -1;		// ce que la quête en cours demande dans le catalogue
static void point (float x, float y) { g_g = { true, x, y }; }
static bool pointAt (v2 q, float up = .5f)
{
	v2 p = screenOf (W.at (q, up));
	if (p.x < 60 || p.y < 90 || p.x > U.w - 90 || p.y > U.h - 80) return false;
	point (p.x, p.y);
	return true;
}
static int freeSlot () { for (int k = 0; k < NCOL * 2; k++) for (int i = 0; i < NSLOT; i++) if (A.owned (i) && A.order (i) == k && A.room[i].def < 0) return i; return -1; }
static void guide ()
{
	g_wantTab = g_wantDef = -1;
	if (P.screen != 1 || A.level > 5 || A.quests.empty () || A.quests[0].q > 7) return;
	if (P.mode == M_ROOM) { int i = freeSlot (); if (i >= 0 && P.hs < 0) pointAt (Dungeon::loc (i, 3, 3)); return; }
	const QRun &q = A.quests[0];
	const Goal *g = nullptr;
	for (int k = 0; k < 3 && !g; k++) if (QUESTS[q.q].g[k].text && A.value (QUESTS[q.q].g[k], &q, k) < QUESTS[q.q].g[k].n) g = &QUESTS[q.q].g[k];
	if (!g) { if (P.panel == PN_NONE && P.mode == M_SELECT) point (46, 112); return; }
	bool build = false;
	switch (g->stat) {
	case ST_BUILT: g_wantTab = TB_ROOMS, g_wantDef = RK_CHEST, build = A.money >= A.costOf (RK_CHEST); break;
	case S_HAVE: g_wantTab = TB_ROOMS, g_wantDef = roomOf (g->what), build = A.money >= A.costOf (g_wantDef); break;
	case S_COLS: g_wantTab = TB_GROW, build = A.money >= A.colCost (); break;
	case ST_CHORES: case ST_SWEEPS: if (P.panel == PN_NONE) for (const Chore &c : A.chores) if (c.must () && A.room[c.slot].group <= 0 && pointAt (c.p, 1.0f)) return; break;
	case ST_PROMPTS: if (P.panel == PN_NONE && !P.bubs.empty ()) point (P.bubs[0].p.x, P.bubs[0].p.y); break;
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
static void notch (float x, float y, int &v, const char *a, const char *b, const char *c, const char *help, float w = 84)	// un choix à trois crans
{
	const char *N[3] = { a, b, c }; static const uint32_t K[3] = { C_GREEN, C_BLUE, C_ORANGE };
	for (int i = 0; i < 3; i++) if (U.button (x + (float) i * (w + 4), y, w, 30, tr (N[i]), v == i ? K[i] : C_GREY, true, nullptr, 14)) v = i;
	if (U.hot (x, y, w * 3 + 8, 30)) U.tip = tr (help);
}
static std::string dec (float v, int n) { std::string s = fmt (n == 1 ? "%.1f" : "%.2f", v); size_t p = s.find ('.'); if (p != s.npos) s[p] = tr ("virgule")[0]; return s; }
static std::string note (int s) { return dec ((float) s / 10, 1); }
static std::string signedNum (int64_t n) { return n < 0 ? "-" + num (-n) : "+" + num (n); }
static const char *face (float f) { return f >= 80 ? "i_wow" : f >= 62 ? "i_happy" : f >= 45 ? "i_soso" : "i_sad"; }
static uint32_t faceCol (float f) { return f >= 62 ? C_OK : f >= 45 ? 0xb07a00 : C_RED; }
static uint32_t shade (uint32_t c) { return ((c >> 16 & 255) * 3 / 4) << 16 | ((c >> 8 & 255) * 3 / 4) << 8 | (c & 255) * 3 / 4; }

// --- ce qu'un groupe ressentira : la même règle que sur scène -----------------------------------------------------------

struct Forecast { std::vector<Step> path; std::vector<float> fun, ten; std::vector<int> chain; float sum = 0; };
static Forecast forecast (int type)	// type < 0 : la moyenne de ceux qui viennent à cette étoile
{
	Forecast f; f.path = A.course (); while (!f.path.empty () && A.room[f.path.back ().slot].def < 0) f.path.pop_back ();
	size_t n = f.path.size (); f.fun.assign (n, 0), f.ten.assign (n, 0), f.chain.assign (n, -1);
	int m = 0;
	for (int t = 0; t < NTYPES; t++) if (type == t || (type < 0 && TYPES[t].star <= A.star)) {
		m++; Track k;
		for (size_t i = 0; i < n; i++) { const Room &q = A.room[f.path[i].slot]; if (q.def < 0) continue; f.fun[i] += A.fun (q.def, q.level, q.notch, t, TYPES[t].courage, k, A.extra (f.path[i].slot), i + 1 == n), f.ten[i] += k.tension; }
	}
	for (size_t i = 0; i < n; i++) { f.fun[i] /= (float) std::max (1, m), f.ten[i] /= (float) std::max (1, m), f.sum += f.fun[i]; if (A.room[f.path[i].slot].def >= 0) f.chain[i] = A.chainAt (f.path, i); }
	return f;
}

// --- les fiches -------------------------------------------------------------------------------------------------------

static void close_ (float x, float y) { if (U.round (x, y, 14, "i_crossw", C_RED, "")) P.none (); }
static void head (float x, float y, float w, uint32_t col, const char *ic, const std::string &t, const std::string &sub)
{
	col = shade (col);
	U.rect (x, y, w, 96, 20, col), U.rect (x, y + 60, w, 36, 0, col);
	U.pie (x + 54, y + 48, 42, 1, 0xffffff, .28f), U.icon (ic, x + 54, y + 46, 92);
	U.fit (x + 106, y + 42, 21, w - 144, t, 0xffffff, LEFT, TITLE, 1, C_NIGHT, 1.4f), U.fit (x + 106, y + 68, 14, w - 126, sub, 0xffffff, LEFT, BODY, .92f);
	close_ (x + w - 22, y + 22);
}
static void pips (float x, float y, const char *ic, float v, uint32_t c, const char *help)
{
	U.icon (ic, x + 10, y, 22); for (int i = 0; i < 5; i++) U.rect (x + 24 + (float) i * 9, y - 5, 7, 10, 3, C_LINE), v > (float) i + .2f ? U.rect (x + 24 + (float) i * 9, y - 5, 7, 10, 3, c) : (void) 0;
	if (U.hot (x, y - 10, 70, 20)) U.tip = tr (help);
}

static void roomCard ()
{
	if (!A.owned (P.sel) || A.room[P.sel].def < 0) { P.none (); return; }
	Room &q = A.room[P.sel]; const RoomDef &D = q.D (); bool on = A.busy (P.sel);
	float w = 340, x = U.w - w - 86, dh = U.para (0, 0, 304, 13.5f, tr (D.text), 0, LEFT, false), h = (A.star > 1 && D.fam != REST ? 398 : 374) + dh, y = std::max (92.0f, std::min (106.0f, U.h - h - 74));
	U.panel (x, y, w, h);
	head (x, y, w, FAMS[D.fam].col, D.icon, tr (D.name), fmt (tr ("%s · salle %d du parcours"), tr (FAMS[D.fam].name), A.order (P.sel) + 1));
	if (P.sel < 0) return;
	for (int i = 0; i < 3; i++) U.icon ("i_star", x + 230 + (float) i * 22, y + 84, 24, 0, i < q.level ? 1 : .45f, i >= q.level);
	float X = x + 18, Y = y + 108;
	Y += U.para (X, Y, 304, 13.5f, tr (D.text)) + 18;
	pips (X, Y, "i_skull", D.danger, C_RED, "Danger : trop pour les peureux, trop peu pour les braves"), pips (X + 76, Y, "i_wow", D.surprise, C_PINK, "Surprise"), pips (X + 152, Y, "i_rest", D.rest, C_TEAL, "Répit : la tension retombe"), pips (X + 228, Y, "i_loot", D.loot, C_GOLD, "Butin");
	Y += 28;
	U.text (X, Y + 5, 14, tr ("Le ton"), C_INK, LEFT, TITLE), notch (X + 68, Y - 15, q.notch, "Doux", "Normal", "Corsé", "Doux : moins de danger, pour les familles.\nCorsé : plus de danger et de surprise, pour les braves.\nChaque type de héros a son courage.", 74);
	Y += 34;
	// ce qu'ils en pensent
	U.rect (X - 4, Y - 14, 312, 64, 12, 0xffffff);
	U.text (X + 6, Y + 3, 13, q.avg > 0 ? fmt (tr ("Note moyenne : %d"), (int) q.avg) : std::string (tr ("Pas encore de note")), q.avg > 0 ? faceCol (q.avg) : C_SOFT, LEFT, TITLE);
	int n = 0; for (int t = 0; t < NTYPES; t++) if (TYPES[t].star <= A.star) {
		float px = X + 18 + (float) n++ * 38.5f; U.icon (G.model (TYPES[t].models[0]), px, Y + 24, 32, 0, 1, q.by[t] <= 0, .35f, 1); if (q.by[t] > 0) U.icon (face (q.by[t]), px + 11, Y + 35, 19);
		if (U.hot (px - 17, Y + 8, 36, 40)) U.tip = fmt ("%s : %s", tr (TYPES[t].plural), q.by[t] > 0 ? fmt ("%d", (int) q.by[t]).c_str () : tr ("pas encore venus"));
	}
	Y += 72;
	const Worker *hd = nullptr; for (auto &k : A.staff) if (k.slot == P.sel && k.trade != T_HOST && k.trade != T_SETTER) hd = &k;
	bool can = D.fam == FIGHT || D.fam == TRAP || D.fam == PUZZLE || D.fam == FINAL;
	stat (X, Y, 304, "i_mask", tr ("Tête d'affiche"), hd ? FIRST[hd->first] : tr (can ? "personne" : "sans objet"), hd ? C_OK : C_SOFT), Y += 23;
	stat (X, Y, 304, "i_coin", tr ("Sa part du billet"), dec (A.valueOf (q), 1)), Y += 23;
	int dn = A.doable (P.sel); stat (X, Y, 304, "i_bones", tr ("À remettre en place"), num (dn), dn ? C_RED : C_INK), Y += 23;
	bool help = A.near (P.sel, D.fam == TRAP || D.fam == PUZZLE ? PK_WORKSHOP : D.fam == LOOT ? PK_VAULT : PK_LODGE); int pk = D.fam == TRAP || D.fam == PUZZLE ? PK_WORKSHOP : D.fam == LOOT ? PK_VAULT : PK_LODGE;
	if (A.star > 1 && D.fam != REST) stat (X, Y, 304, PLACES[pk].icon, tr (PLACES[pk].name), help ? tr ("à côté") : tr ("trop loin"), help ? C_OK : C_SOFT);
	float by = y + h - 46; bool mx = q.level >= 3;
	if (U.button (X, by, 74, 32, tr ("Bouger"), C_BLUE, !on, nullptr, 13.5f)) { int s = P.sel; setMode (M_MOVE), P.held = s, W.hidden = s, P.moveOnce = true; return; }
	if (U.button (X + 80, by, 74, 32, tr ("Ranger"), C_PURPLE, !on, nullptr, 13.5f)) { if (!A.stash (P.sel)) fail (); else P.none (); return; }
	if (U.hot (X + 80, by, 74, 32)) U.tip = tr ("Dans la réserve, à reposer ou à revendre quand vous voulez");
	if (U.button (X + 160, by, 144, 32, mx ? std::string (tr ("Au mieux")) : num (A.upCost (q)), C_GREEN, !mx && q.level < A.star, mx ? nullptr : "i_up", 14)) { if (!A.upgrade (P.sel)) fail (); }
	if (!mx && U.hot (X + 160, by, 144, 32)) U.tip = q.level >= A.star ? tr ("Il faut une étoile de plus.") : tr ("Améliorer : le décor s'enrichit, la salle plaît plus et rapporte 30 % de plus");
}

static void placeCard ()
{
	if (P.selP < 0 || P.selP >= NPLACE || A.place[P.selP].def < 0) { P.none (); return; }
	const PlaceDef &D = PLACES[A.place[P.selP].def];
	float w = 320, h = 250, x = U.w - w - 86, y = 106;
	U.panel (x, y, w, h), head (x, y, w, C_SLATE, D.icon, tr (D.name), tr (D.local ? "Sert les salles voisines" : "Sert tout le donjon"));
	if (P.selP < 0) return;
	U.para (x + 18, y + 108, 284, 14.5f, tr (D.text), C_INK);
	if (D.local) U.para (x + 18, y + 164, 284, 13, tr ("Les salles de la même colonne et des colonnes d'à côté, des deux côtés du couloir."));
	if (U.button (x + 18, y + h - 46, 140, 32, "+" + num (D.cost / 2), C_RED, true, "i_sell", 14)) { A.clearPlace (P.selP), P.none (); return; }
	if (U.hot (x + 18, y + h - 46, 140, 32)) U.tip = tr ("Démonter : la moitié du prix");
}

static void groupCard ()
{
	const Group *g = A.group (P.selG); const Hero *l = g ? g->lead () : nullptr;
	if (!l || g->st >= G_GONE) { P.none (); return; }
	float w = 316, h = 176 + (float) g->h.size () * 58, x = U.w - w - 86, y = 106;
	U.panel (x, y, w, h);
	static const char *ST_[8] = { "arrive par le chemin", "attend devant la porte", "avance dans le couloir", "attend que la salle soit prête", "joue sa scène", "fait un tour à la boutique", "rentre au village", "" };
	U.fit (x + 18, y + 32, 19, 250, g->grand ? tr ("La grande séance") : g->special ? tr (EVENTS[g->special].name) : tr ("Un groupe de héros"), C_INK, LEFT, TITLE), U.fit (x + 18, y + 52, 13.5f, 280, tr (ST_[g->st]), C_SOFT);
	close_ (x + w - 20, y + 20);
	for (size_t i = 0; i < g->h.size (); i++) {
		const Hero &q = g->h[i]; float Y = y + 64 + (float) i * 58; float m = q.n ? q.sum / (float) q.n : 0;
		U.rect (x + 14, Y, w - 28, 52, 13, q.out ? 0xf6dcdc : 0xffffff), U.icon (G.model (q.b.model), x + 42, Y + 25, 50, q.b.var, 1, q.out, .35f, 1);
		U.fit (x + 72, Y + 21, 15, 120, q.person >= 0 ? tr (PEOPLE[q.person].name) : FIRST[q.first], C_INK, LEFT, TITLE), U.fit (x + 72, Y + 40, 12.5f, 120, q.out ? tr ("à l'infirmerie, ou presque") : tr (TYPES[q.type].name), C_SOFT);
		for (int c = 0; c < 5; c++) U.icon ("i_heart", x + 200 + (float) c * 13, Y + 17, 14, 0, (float) c < q.courage ? 1 : .35f, (float) c >= q.courage);
		if (q.n) U.icon (face (m), x + 210, Y + 37, 24), U.bar (x + 226, Y + 32, 62, 9, m / 100, faceCol (m)); else U.text (x + 200, Y + 41, 12.5f, tr ("impatient"), C_SOFT);
		if (U.hot (x + 14, Y, w - 28, 52)) U.tip = tr (TYPES[q.type].text);
	}
	float Y = y + h - 92;
	stat (x + 16, Y, w - 32, "i_tick", tr ("Billet payé"), num ((int64_t) (g->ticket * (float) g->h.size ()))), stat (x + 16, Y + 24, w - 32, "i_chain", tr ("Enchaînements vécus"), num (g->nchain));
	U.icon ("i_eye", x + 28, Y + 45, 26), U.fit (x + 46, Y + 50, 14, 120, tr ("Doute"), C_SOFT), U.bar (x + 150, Y + 41, w - 170, 12, g->doubt / 100, g->doubt > 60 ? C_RED : C_ORANGE);
	U.text (x + w / 2, Y + 76, 12.5f, tr (g->doubt > 60 ? "Une diversion, vite !" : g->ko ? "Il y a eu un blessé." : "Tout va bien pour l'instant."), g->doubt > 60 ? C_RED : C_SOFT, CENTER, TITLE);
	U.pie (screenOf (W.at (l->b.p, .02f)).x, screenOf (W.at (l->b.p, .02f)).y, 22 * 7 / P.half, 1, C_GOLD, .9f, 18 * 7 / P.half);
}

// --- le tableau de bord -----------------------------------------------------------------------------------------------

static void questTip (const QRun &q)
{
	const QuestDef &k = QUESTS[q.q];
	std::string s = tr (k.title);
	for (int t = 0; t < 3; t++) if (k.g[t].text) s += fmt ("\n%s  %s/%s", tr (k.g[t].text), num (std::min (A.value (k.g[t], &q, t), k.g[t].n)).c_str (), num (k.g[t].n).c_str ());
	U.tip = s;
}
static std::string clockText () { float h = A.night ? 21 : A.hour (); int m = (int) (h * 6) * 10; return fmt ("%02d:%02d", m / 60, m % 60); }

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
	int in = 0, qu = 0; for (const Group &g : A.groups) in += g.st > G_QUEUE && g.st < G_SHOP, qu += g.st == G_QUEUE;
	int doneR = 0, tot_ = 0; for (int i = 0; i < NSLOT; i++) if (A.owned (i) && A.room[i].def >= 0) tot_++, doneR += A.doable (i) > 0;
	float x = 268, cap = P.caps / U.s, right = U.w - cap - 66 - 252, k = clampf ((right - x) / 540, .55f, 1);
	pill (0, "i_coin", x, 14, 150 * k, num ((int64_t) floorf (P.shown + .5f)), -1, 0, fmt (tr ("Votre argent\nRecette du jour : %s\nBillet d'un héros : %s"), num (A.d.in ()).c_str (), dec (A.ticket (A.course ()), 1).c_str ()) + (A.loan > 0 ? "\n" + fmt (tr ("À rendre à Thorvald : %s"), num (A.loan).c_str ()) : "")), x += 166 * k;
	pill (3, "i_heart", x, 14, 118 * k, dec (A.rep, 1) + " / 5", A.rep / 5, 0xd9487e, tr ("Réputation : la moyenne de ce qu'ils racontent au village\nElle fait venir plus de groupes")), x += 134 * k;
	pill (5, "i_people", x, 14, 112 * k, qu ? fmt ("%d + %d", in, qu) : fmt ("%d", in), -1, 0, fmt (tr ("Groupes à l'intérieur + dans la file\nAujourd'hui : %d groupes, %d héros ravis"), A.d.groups, A.d.happy) + (A.d.away ? "\n" + fmt (tr ("%d groupes repartis sans entrer"), A.d.away) : "")), x += 128 * k;
	pill (6, "i_bones", x, 14, 112 * k, fmt ("%d / %d", tot_ - doneR, tot_), (float) (tot_ - doneR) / (float) std::max (1, tot_), doneR > tot_ / 2 ? C_RED : 0x4a9a6a, tr ("Salles prêtes à jouer\nLes autres attendent qu'on remette les choses en place"));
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
				U.shadow (16, y, 60, 60, 30, 7, .3f);
		U.pie (46, y + 30 - bob, 31, 1, 0xffffff), U.pie (46, y + 30 - bob, 28, 1, PEOPLE[Q.who].col);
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
	bool nw = false; for (auto &d : ROOMS) nw |= d.level == A.level && A.level > 1 && !A.count ((int) (&d - ROOMS));
	if (U.round (bx, by - 6, 38, "i_build", C_ORANGE, tr ("Catalogue (B)"), P.panel == PN_SHOP, nw ? -1 : 0)) { if (P.panel == PN_SHOP) P.close (); else P.open (PN_SHOP); }
	if (P.panel != PN_SHOP) {
		if (U.round (bx - 74, by, 27, "i_plan", C_PURPLE, tr ("Le parcours : l'ordre des salles, la tension, les enchaînements (L)"))) P.open (PN_COURSE), sfx ("open");
		if (U.round (bx - 134, by, 25, "i_move", C_BLUE, tr ("Déplacer des salles (M)"), P.mode == M_MOVE)) setMode (P.mode == M_MOVE ? M_SELECT : M_MOVE);
		if (U.round (bx - 192, by, 25, "i_box", C_TEAL, tr ("La réserve"), false, (int) A.store.size ())) P.tab = TB_STOCK, P.open (PN_SHOP), sfx ("open");
		P.hudPos[4] = { bx - 192, by };
		if (A.level >= 3) {	// la diversion
			float mx = A.countPlace (PK_CONTROL) ? 22.0f : 45.0f, dx = bx - 262, worst = 0; for (const Group &g : A.groups) if (g.st > G_QUEUE && g.st < G_SHOP) worst = std::max (worst, g.doubt);
			bool rd = A.divert <= 0; float z = rd && worst > 60 ? 3 * fabsf (sinf ((float) P.t * 6)) : 0;
			if (U.round (dx, by - 2, 30 + z, "i_bat", rd ? (worst > 60 ? C_RED : 0x5a3a8a) : C_GREY, tr ("Diversion (V) : une chauve-souris, et ils oublient ce qu'ils ont vu"))) scare ();
			if (!rd) U.pie (dx, by - 2, 33, 1 - A.divert / mx, C_GOLD, 1, 28); else if (worst > 30) U.pie (dx, by - 2, 33, worst / 100, worst > 60 ? C_RED : C_ORANGE, 1, 28);
		}
		float vx = bx + 10, vy = by - 76;
		auto b = [&] (const char *ic, uint32_t c, const char *h_, int pn, int badge = 0, float ring = -1) {
			if (U.round (vx, vy, 24, ic, c, tr (h_), false, badge)) P.open (pn), sfx ("open");
			if (ring >= 0) U.pie (vx, vy, 27, ring, C_GOLD, 1, 23);
			vy -= 56;
		};
		b ("i_stats", C_BLUE, "Bilan et prix", PN_STATS);
		b ("i_book", 0xb0762a, "Les avis", PN_REVIEWS);
		if (A.level >= 3) b ("i_mask", C_GREEN, "L'équipe", PN_STAFF, (int) A.staff.size () < A.staffMax () && A.level >= TRADES[T_SETTER].level && A.staff.empty () ? -1 : 0);
		int ne = 0; for (int e = 1; e < NEVENTS; e++) ne += EVENTS[e].launched && A.canLaunch (e);
		if (A.level >= 7) b ("i_event", C_PINK, "Événements", PN_EVENTS, ne && A.evNow == 0 ? ne : 0);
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
		if (A.evNow == EV_MONSTER && A.monsterSlot >= 0 && U.area (X, cy, w, 44)) lookTo (W.at (A.monster.p), 5);
		cy += 52;
	}
	if (A.combo > 1 && A.comboT > 0) {
		float w = 210, X = U.w / 2 - w / 2;
		U.rect (X, cy, w, 40, 20, C_NIGHT, 0.8f), U.bar (X + 14, cy + 24, w - 28, 8, A.comboT / 1.6f, C_GOLD, 0x0f1a33);
		U.text (U.w / 2, cy + 19, 17, fmt (tr ("Série ×%d !"), A.combo), 0xffe9b0, CENTER, TITLE);
		cy += 48;
	}
	if (A.evNow == EV_BLACKOUT && !P.modal ()) {	// les cristaux à rallumer
		float w = 330, h = 156, X = U.w / 2 - w / 2, Y = U.h / 2 - 90;
		U.panel (X, Y, w, h), U.text (U.w / 2, Y + 32, 19, tr ("Rallumez les cristaux !"), C_INK, CENTER, TITLE);
		for (int i = 0; i < 3; i++) {
			float lx = X + 45 + (float) i * 88, ly = Y + 48; bool done = i >= A.breakers;
			U.rect (lx, ly, 64, 92, 12, 0x3a2f55), U.icon ("i_crystal", lx + 32, ly + 46, done ? 74 : 64, 0, 1, !done);
			if (!done && i == A.breakers - 1) { U.border (lx, ly, 64, 92, 12, 3, C_GOLD, .5f + .5f * sinf ((float) P.t * 8)); if (U.area (lx, ly, 64, 92)) A.breaker (); }
			else U.hot (lx, ly, 64, 92);
		}
	}
	if (A.evNow == EV_STRIKE && !P.modal ()) { float w = 300, X = U.w / 2 - w / 2; if (U.button (X, cy, w, 38, fmt (tr ("Verser la prime : %s"), num (A.strikeCost ()).c_str ()), C_ORANGE, A.money >= A.strikeCost (), "i_coin", 16)) { if (!A.payStrike ()) fail (); } cy += 48; }
	if (A.evNow == EV_MONSTER && !P.modal ()) { U.text (U.w / 2, cy + 14, 15, fmt (tr ("Touchez-le pour l'attirer dehors : encore %d"), A.monsterTaps), 0xffffff, CENTER, TITLE, 1, C_NIGHT, 2.4f), cy += 26; }
	// l'outil en main
	if (P.mode != M_SELECT) {
		std::string t, s, ic = "i_build"; int64_t c = 0;
		if (P.mode == M_ROOM) { int d = P.from >= 0 && (size_t) P.from < A.store.size () ? A.store[(size_t) P.from].def : P.def; t = tr (ROOMS[d].name), ic = ROOMS[d].icon, c = P.from >= 0 ? 0 : A.costOf (d); s = P.hs >= 0 && A.room[P.hs].def >= 0 ? fmt (tr ("Remplace « %s », qui part en réserve"), tr (A.room[P.hs].D ().name)) : tr ("Choisissez une place du parcours"); }
		if (P.mode == M_PLACE) t = tr (PLACES[P.def].name), ic = PLACES[P.def].icon, c = A.placeCost (P.def), s = tr (PLACES[P.def].local ? "Dans les coulisses : il sert les salles voisines" : "Dans les coulisses, où vous voulez");
		if (P.mode == M_MOVE) t = tr ("Déplacer"), ic = "i_move", s = P.held >= 0 ? tr ("Choisissez sa nouvelle place : elles s'échangent") : tr ("Touchez une salle");
		float w = std::min (620.0f, 170 + std::max (U.width (t, 19, TITLE), U.width (s, 14)) + 40 + (c ? costW (c) + 14 : 0)), X = std::max (150.0f, U.w / 2 - w / 2 - 80), Y = U.h - 82;
		U.shadow (X, Y, w, 62, 20, 10), U.rect (X, Y, w, 62, 20, 0xffffff), U.hot (X, Y, w, 62);
		U.icon (ic.c_str (), X + 38, Y + 30, 62);
		U.text (X + 76, Y + 27, 19, t, C_INK, LEFT, TITLE), U.fit (X + 76, Y + 47, 14, w - 186 - (c ? costW (c) + 14 : 0), s, C_SOFT);
		float r = X + w - 100;
		if (U.button (r, Y + 13, 88, 34, tr ("Terminé"), C_RED, true, nullptr, 14)) { bool back = P.mode != M_MOVE; setMode (M_SELECT); if (back) P.open (PN_SHOP); }
		if (c) cost (r - costW (c) - 6, Y + 36, "i_coin", c, A.money >= c);
	}
	if (P.sel >= 0) roomCard (); else if (P.selP >= 0) placeCard (); else if (P.selG) groupCard ();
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

// --- le catalogue : un tiroir en bas de l'écran, le donjon reste visible ----------------------------------------------

static void shop ()
{
	static const struct { const char *n, *i; uint32_t c; } T[NTABS] = { { "Salles", "sk_minion", 0xb03a3a }, { "Coulisses", "i_gear", C_SLATE }, { "Agrandir", "i_house", C_GREEN }, { "Réserve", "i_box", C_TEAL } };
	float h = 262, y = U.h - h + (1 - U.pop ((float) (P.t - P.panelT))) * 120, W_ = U.w;
	U.shadow (0, y, W_, h + 30, 22, 14, .4f), U.rect (0, y, W_, h + 40, 22, C_PANEL), U.hot (0, y - 44, W_, h + 44);
	float tw = 150, x = 14;
	static const int GN = 3 + NSTONES;
	for (int i = 0; i < NTABS; i++, x += tw) {
		bool on = P.tab == i, o = U.hot (x, y - 32, tw - 6, 40), nw = false;
		if (i == TB_ROOMS && A.level > 1) for (auto &d : ROOMS) nw |= d.level == A.level && !A.count ((int) (&d - ROOMS));
		if (i == TB_BACK && A.star > 1) for (auto &d : PLACES) nw |= d.level == A.level && !A.countPlace ((int) (&d - PLACES));
		if (i == TB_STOCK) nw = !A.store.empty ();
		if (i == TB_GROW) nw = (A.cols < std::min (NCOL, A.star + 2) && A.money >= A.colCost ()) || (A.star > 1 && !A.tavern && A.money >= A.tavernCost ()) || (A.star > 2 && !A.shop && A.money >= A.shopCost ());
		float up = on ? 38 : 32;
		U.rect (x, y - up, tw - 6, up + 14, 13, on ? T[i].c : o ? 0xe8eefa : 0xcfd8ea);
		U.icon (T[i].i, x + 22, y - up / 2 + 3, 34), U.fit (x + 40 + (tw - 50) / 2, y - up / 2 + 8, 15, tw - 52, tr (T[i].n), on ? 0xffffff : C_SOFT, CENTER, TITLE);
		if (nw && !on) U.pie (x + tw - 12, y - up + 5, 7, 1, 0xffffff), U.pie (x + tw - 12, y - up + 5, 5.5f, 1, C_RED);
		if (U.area (x, y - 32, tw - 6, 40)) P.tab = i, sfx ("click");
		if (g_wantTab == i && !on) point (x + tw / 2, y - 14);
	}
	U.rect (0, y, W_, 20, 0, C_PANEL);
	if (U.round (W_ - 30, y - 6, 17, "i_crossw", C_RED, "")) { P.close (); return; }
	std::vector<int> v;
	if (P.tab == TB_ROOMS) { for (int i = 0; i < NROOMDEFS; i++) v.push_back (i); std::stable_sort (v.begin (), v.end (), [] (int a, int b) { return ROOMS[a].level < ROOMS[b].level; }); }
	else if (P.tab == TB_BACK) { for (int i = 0; i < NPLACES; i++) v.push_back (i); std::stable_sort (v.begin (), v.end (), [] (int a, int b) { return PLACES[a].level < PLACES[b].level; }); }
	int n = P.tab == TB_GROW ? GN : P.tab == TB_STOCK ? (int) A.store.size () : (int) v.size ();
	float cw = 164, ch = 218, gy = y + 24, so = U.scroll (200 + P.tab, 0, y + 12, W_, h - 12, (float) n * (cw + 10) + 24, true);
	if (!n) U.text (W_ / 2, y + 130, 17, tr ("La réserve est vide. Les salles que vous rangez ou remplacez arrivent ici."), C_SOFT, CENTER);
	for (int i = 0; i < n; i++) {
		float X = 16 + (float) i * (cw + 10) - so;
		if (X > W_ || X + cw < 0) continue;
		bool o = U.hot (X, gy, cw, ch), lk = false, full = false; int lv = 0, cnt = 0, fam = 0; int64_t c = 0; const char *ic = "", *name = ""; std::string tip, sub, lkT; const RoomDef *R = nullptr;
		U.shadow (X, gy, cw, ch, 16, 6, .18f, 3);
		if (P.tab == TB_ROOMS) { int k = v[(size_t) i]; R = &ROOMS[k], lk = R->level > A.level, lv = R->level, c = A.costOf (k), cnt = A.count (k); }
		else if (P.tab == TB_STOCK) R = &A.store[(size_t) i].D ();
		else if (P.tab == TB_BACK) { int k = v[(size_t) i]; const PlaceDef &d = PLACES[k]; lk = d.level > A.level || A.star < 2, lv = d.level, c = A.placeCost (k), ic = d.icon, name = d.name, tip = tr (d.text), sub = tr (d.local ? "Salles voisines" : "Tout le donjon"), cnt = A.countPlace (k), full = !d.local && cnt; }
		else if (i == 0) lk = A.cols >= std::min (NCOL, A.star + 2), full = A.cols >= NCOL, c = A.colCost (), ic = "i_build", name = "Creuser la galerie", tip = tr ("Une colonne de plus : deux salles et deux places de coulisses"), sub = fmt (tr ("%d places de salle"), A.cols * 2), lkT = tr ("Il faut une étoile de plus.");
		else if (i == 1) { static const char *N[4] = { "La taverne", "Une plus grande taverne", "Le grand comptoir", "Le grand comptoir" }; lk = A.star < 2, full = A.tavern >= 3, c = A.tavernCost (), ic = "i_beer", name = N[A.tavern], tip = tr ("Dans la file, on boit, on paie, et on s'impatiente moins"), sub = fmt (tr ("Niveau %d sur 3"), A.tavern), lkT = tr ("Il faut une étoile de plus."); }
		else if (i == 2) { static const char *N[4] = { "La boutique", "Une plus grande boutique", "Le bazar du héros", "Le bazar du héros" }; lk = A.star < 3, full = A.shop >= 3, c = A.shopCost (), ic = "i_bag", name = N[A.shop], tip = tr ("On sort toujours par la boutique : les héros contents achètent"), sub = fmt (tr ("Niveau %d sur 3"), A.shop), lkT = tr (A.star < 2 ? "Il faut deux étoiles de plus." : "Il faut une étoile de plus."); }
		else { int k = i - 3; bool own = A.stones >> k & 1; lk = !own && STONES[k].level > A.level, lv = STONES[k].level, c = own ? 0 : STONES[k].cost, name = STONES[k].name, full = A.stone == k, sub = tr ("La pierre des murs"); static const char *IC[NSTONES] = { "stone0", "stone1", "stone2", "stone3", "stone4" }; ic = IC[k]; }
		if (R) ic = R->icon, name = R->name, fam = R->fam, tip = std::string (tr (R->text)) + "\n" + tr (FAMS[fam].text);
		uint32_t fc = fam ? FAMS[fam].col : 0xb0bcd4; auto mix = [&] (float k) { uint32_t r = 0; for (int b = 0; b < 24; b += 8) r |= (uint32_t) ((float) (fc >> b & 255) * k + 255 * (1 - k)) << b; return r; };
		U.rect (X, gy, cw, ch, 16, lk ? 0xdde3ee : 0xffffff), U.rect (X + 6, gy + 6, cw - 12, 104, 12, lk ? 0xcfd7e5 : mix (.22f), 1, lk ? 0xc4cddd : mix (.45f));
		if (P.tab == TB_GROW && i >= 3) { static const uint32_t SC[NSTONES] = { 0x9a7a62, 0xd8b070, 0x8a68b8, 0x9ad0e8, 0x8c929c }; for (int a = 0; a < 4; a++) for (int b = 0; b < 5; b++) { float sh = .86f + .14f * hashf (a, b, i); uint32_t q = SC[i - 3], r = 0; for (int z = 0; z < 24; z += 8) r |= (uint32_t) ((float) (q >> z & 255) * sh) << z; U.rect (X + 14 + (float) b * 28 - (a & 1 ? 6 : 0), gy + 14 + (float) a * 22.5f, 25.5f, 20, 4, r, lk ? .4f : 1); } }
		else U.icon (ic, X + cw / 2, gy + 58 - (o && !lk ? 3 : 0), o && !lk ? 114 : 104, 0, 1, lk);
		if (fam) U.pie (X + 22, gy + 22, 13, 1, fc), U.icon (FAMS[fam].icon, X + 22, gy + 21, 24);
		U.fit (X + cw / 2, gy + 130, 15, cw - 14, tr (name), lk ? C_SOFT : C_INK, CENTER, TITLE);
		if (cnt) { std::string s = fmt ("×%d", cnt); float w = U.width (s, 13, TITLE) + 14; U.rect (X + cw - w - 11, gy + 11, w, 21, 10, C_NIGHT, 0.65f), U.text (X + cw - 11 - w / 2, gy + 26, 13, s, 0xffffff, CENTER, TITLE); }
		if (o && !tip.empty () && U.my < gy + 135) U.tip = tip;
		if (lk) { U.icon ("i_lock", X + cw / 2, gy + 58, 52); if (!lkT.empty ()) U.para (X + 10, gy + 150, cw - 20, 13, lkT, C_SOFT, CENTER, true, 3); else U.text (X + cw / 2, gy + 190, 16, A.star < 2 && P.tab == TB_BACK ? std::string (tr ("Deuxième étoile")) : fmt (tr ("Niveau %d"), lv), C_SOFT, CENTER, TITLE); continue; }
		if (R) {
			pips (X + 8, gy + 148, "i_skull", R->danger, C_RED, "Danger : trop pour les peureux, trop peu pour les braves"), pips (X + 84, gy + 148, "i_wow", R->surprise, C_PINK, "Surprise");
			if (R->rest > 0) pips (X + 8, gy + 166, "i_rest", R->rest, C_TEAL, "Répit : la tension retombe"); else if (R->loot > 0) pips (X + 8, gy + 166, "i_loot", R->loot, C_GOLD, "Butin"); else U.fit (X + 10, gy + 171, 12.5f, 70, tr (FAMS[fam].name), C_SOFT);
			U.icon ("i_tick", X + 96, gy + 166, 21), U.text (X + 108, gy + 171, 13, "+" + dec (R->value, 1), C_INK, LEFT, TITLE);
			if (U.hot (X + 84, gy + 158, 74, 18)) U.tip = tr ("Ce qu'elle ajoute au billet de chaque héros");
		} else U.fit (X + cw / 2, gy + 156, 13, cw - 16, sub, C_SOFT, CENTER);
		if (P.tab == TB_STOCK) {
			const Room &q = A.store[(size_t) i]; for (int k = 0; k < 3; k++) U.icon ("i_star", X + cw - 58 + (float) k * 18, gy + 100, 20, 0, k < q.level ? 1 : .4f, k >= q.level);
			if (U.button (X + 8, gy + ch - 40, 74, 32, tr ("Poser"), C_GREEN, true, nullptr, 14)) { setRoom (q.def, i); return; }
			if (U.button (X + 86, gy + ch - 40, 70, 32, num (A.resale (q)), C_RED, true, "i_sell", 13)) { A.sell (i); return; }
			continue;
		}
		if (full) { if (P.tab == TB_GROW && i >= 3) U.icon ("i_check", X + cw / 2, gy + ch - 24, 36); else U.text (X + cw / 2, gy + ch - 18, 14, P.tab == TB_BACK ? tr ("Déjà en place") : tr ("Au mieux"), C_OK, CENTER, TITLE); continue; }
		bool ok = A.money >= c;
		if (U.button (X + 10, gy + ch - 40, cw - 20, 32, c ? num (c) : std::string (tr ("Choisir")), ok ? C_GREEN : C_GREY, true, c ? "i_coin" : nullptr, 15)) {
			if (!ok) toast (tr ("Pas assez d'argent."), "i_cross"), U.click = "no";
			else if (P.tab == TB_ROOMS) { setRoom (v[(size_t) i]); return; }
			else if (P.tab == TB_BACK) { setPlace (v[(size_t) i]); return; }
			else if (!(i == 0 ? A.dig () : i == 1 ? A.buyTavern () : i == 2 ? A.buyShop () : A.setStone (i - 3))) fail ();
			else if (i < 3) { lookTo (W.at (i == 0 ? v2 { (float) A.cols * 6 - 3, 9 } : i == 1 ? v2 { -3, 4 } : v2 { -3, 16 }), 8); if (i) confetti (40), sfx ("fanfare"); P.close (); return; }
		}
		if (P.tab == TB_ROOMS && g_wantDef == v[(size_t) i]) point (X + cw / 2, gy + ch - 24);
		if (P.tab == TB_GROW && g_wantTab == TB_GROW && i == 0) point (X + cw / 2, gy + ch - 24);
	}
}

// --- le parcours : l'ordre des salles, la tension, les enchaînements --------------------------------------------------

static void courseP ()
{
	if (!frame (tr ("Le parcours"), "i_plan", 1060, 610, C_PURPLE)) return;
	static int type = -1; if (type >= 0 && TYPES[type].star > A.star) type = -1;
	Forecast f = forecast (type);
	int N = A.cols * 2; std::vector<int> sl ((size_t) N, 0); for (int i = 0; i < NSLOT; i++) if (A.owned (i)) sl[(size_t) A.order (i)] = i;
	float x = g_x + 22, y = g_y + 36, w = 1016, cw = (w - 8) / (float) std::max (N, 6);
	// qui regarde
	U.text (x, y + 22, 15, tr ("Vu par"), C_INK, LEFT, TITLE);
	float tx = x + U.width (tr ("Vu par"), 15, TITLE) + 12;
	auto pickT = [&] (int t, const char *ic, const std::string &nm) { bool on = type == t, o = U.hot (tx, y, 46, 34); U.rect (tx, y, 46, 34, 12, on ? C_PURPLE : o ? 0xe9e0ff : 0xffffff); if (t < 0) U.icon (ic, tx + 23, y + 16, 32); else U.icon (G.model (ic), tx + 23, y + 16, 36, 0, 1, false, .35f, 1); if (o) U.tip = nm; if (U.area (tx, y, 46, 34)) type = t, sfx ("click"); tx += 51; };
	pickT (-1, "i_people", tr ("Tout le monde")); for (int t = 0; t < NTYPES; t++) if (TYPES[t].star <= A.star) pickT (t, TYPES[t].models[0], std::string (tr (TYPES[t].plural)) + "\n" + tr (TYPES[t].text));
	U.text (g_x + 720, y + 22, 14, tr ("Prix du billet"), C_SOFT, RIGHT), notch (g_x + 732, y + 2, A.price, "Doux", "Normal", "Élevé", "Doux : plus de monde, et on pardonne davantage.\nÉlevé : plus d'argent, mais ils attendent plus.", 94);
	// les salles, dans l'ordre
	y += 50;
	U.rect (x, y, w, 120, 16, 0xffffff);
	static int from = -1; int over = -1;
	if (P.t - P.panelT < .1) from = -1;
	for (int k = 0; k < N; k++) {
		int s = sl[(size_t) k]; const Room &q = A.room[s]; float X = x + 4 + (float) k * cw, cx = X + cw / 2; bool o = U.hot (X + 2, y + 4, cw - 4, 112), bz = A.busy (s);
		if (o) over = k;
		uint32_t c = q.def >= 0 ? FAMS[q.D ().fam].col : 0xb8c2d6;
		U.rect (X + 3, y + 5, cw - 6, 110, 13, from == s ? 0xfff3cf : o ? 0xf1edff : 0xf5f7fc); if (from == s) U.border (X + 3, y + 5, cw - 6, 110, 13, 3, C_GOLD);
		U.text (X + 14, y + 22, 13, fmt ("%d", k + 1), C_SOFT, CENTER, TITLE);
		if (q.def >= 0) {
			U.pie (cx, y + 46, 30, 1, c, .22f), U.icon (q.D ().icon, cx, y + 45, std::min (68.0f, cw - 10), 0, bz ? .6f : 1), U.icon (FAMS[q.D ().fam].icon, X + cw - 17, y + 18, 24);
			U.fit (cx, y + 93, 12.5f, cw - 12, tr (q.D ().name), C_INK, CENTER, TITLE); for (int l = 0; l < q.level; l++) U.icon ("i_star", cx - (float) (q.level - 1) * 7 + (float) l * 14, y + 104, 14);
		} else U.text (cx, y + 52, 13, tr ("vide"), C_SOFT, CENTER), U.line (cx - 16, y + 62, cx + 16, y + 62, 3, C_LINE);
		if (k + 1 < N) U.line (X + cw - 3, y + 56, X + cw + 3, y + 60, 3, C_LINE), U.line (X + cw + 3, y + 60, X + cw - 3, y + 64, 3, C_LINE);
		if (o) U.tip = q.def >= 0 ? std::string (tr (q.D ().name)) + (bz ? "\n" + std::string (tr ("Des héros sont dedans.")) : from < 0 ? "\n" + std::string (tr ("Touchez-la, puis touchez sa nouvelle place")) : "") : std::string (tr ("Une place vide : un couloir, un silence. Parfois, ça sert."));
	}
	if (over >= 0 && U.released && U.my > y) {
		int s = sl[(size_t) over];
		if (from < 0) { if (A.room[s].def >= 0) { if (A.busy (s)) toast (tr ("Des héros sont dedans. Attendez qu'ils sortent."), "i_cross"), sfx ("no"); else from = s, sfx ("click"); } }
		else if (from == s) from = -1; else { if (A.swap (from, s)) sfx ("place"); else fail (); from = -1; }
	}
	// ce qu'ils ressentent : les barres (la note) et la courbe (la tension)
	y += 130; float gh = 150; U.rect (x, y, w, gh, 16, 0xffffff);
	U.text (x + 14, y + 22, 13.5f, tr ("Ce qu'ils ressentiront"), C_INK, LEFT, TITLE), U.rect (x + w - 236, y + 12, 12, 12, 4, 0x9ad0a8), U.text (x + w - 218, y + 22, 13, tr ("Plaisir"), C_SOFT), U.line (x + w - 136, y + 18, x + w - 120, y + 18, 4, C_RED), U.text (x + w - 114, y + 22, 13, tr ("Tension"), C_SOFT);
	float bx0 = y + gh - 14, H_ = gh - 58, top = 8; v2 pv { -1, 0 }; for (float v : f.ten) top = std::max (top, v * 1.05f);
	for (size_t i = 0; i < f.path.size (); i++) {
		int k = A.order (f.path[i].slot); float cx = x + 4 + ((float) k + .5f) * cw; const Room &q = A.room[f.path[i].slot]; if (q.def < 0) continue;
		float b = H_ * f.fun[i] / 100; U.rect (cx - cw * .28f, bx0 - b, cw * .56f, b, 6, f.fun[i] >= 62 ? 0x9ad0a8 : f.fun[i] >= 45 ? 0xf2d68c : 0xf0b0a8);
		U.icon (face (f.fun[i]), cx, bx0 - b - 9, 24), U.text (cx, bx0 - 5, 13, fmt ("%d", (int) f.fun[i]), C_INK, CENTER, TITLE);
		v2 t { cx, bx0 - H_ * clampf (f.ten[i] / top, 0, 1) }; if (pv.x >= 0) U.line (pv.x, pv.y, t.x, t.y, 3.5f, C_RED, .85f); U.pie (t.x, t.y, 5, 1, C_RED), pv = t;
		if (f.chain[i] >= 0) { int c = f.chain[i]; U.icon ("i_chain", cx - cw * .5f, bx0 - H_ - 2, 26); if (U.hot (cx - cw * .5f - 13, bx0 - H_ - 14, 26, 26)) U.tip = A.chain[c] ? tr (CHAINS[c].name) : tr ("Un enchaînement à découvrir : laissez un groupe le vivre"); }
	}
	// le carnet
	y += gh + 10; int kn = 0; for (int c = 0; c < NCHAINS; c++) kn += A.chain[c] != 0;
	U.text (x + 2, y + 18, 15, fmt (tr ("Le carnet d'Aldric : %d enchaînements sur %d"), kn, NCHAINS), C_INK, LEFT, TITLE);
	{ int d = 0; for (size_t i = 0; i < f.path.size (); i++) d += A.room[f.path[i].slot].def >= 0; bool fin = !f.path.empty () && A.room[f.path.back ().slot].D ().fam == FINAL; int need = A.star + 1;
		std::string s = d < need ? fmt (tr ("À cette étoile, on attend au moins %d salles."), need) : A.star > 1 && !fin ? std::string (tr ("Il manque un final à la fin du parcours.")) : A.famsN () < 4 ? std::string (tr ("Variez les genres : combat, piège, énigme, répit, trésor.")) : std::string (tr ("Bien construit. Reste à trouver le meilleur ordre.")); U.fit (x + w - 4, y + 18, 14, 500, s, d < need || (A.star > 1 && !fin) ? C_RED : C_SOFT, RIGHT, TITLE); }
	for (int c = 0; c < NCHAINS; c++) {
		float X = x + (float) (c % 6) * 170, Y = y + 28 + (float) (c / 6) * 37; bool k = A.chain[c], o = U.hot (X, Y, 165, 33), now = std::find (f.chain.begin (), f.chain.end (), c) != f.chain.end ();
		U.rect (X, Y, 165, 33, 10, now && k ? 0xdff5e1 : k ? 0xffffff : 0xe6ebf4), U.icon (k ? "i_chain" : "i_lock", X + 17, Y + 16, 24, 0, k ? 1 : .5f, !k), U.fit (X + 33, Y + 21, 12.5f, 126, k ? tr (CHAINS[c].name) : "? ? ?", k ? C_INK : C_GREY, LEFT, TITLE);
		if (o) { if (k) U.tip = tr (CHAINS[c].text); else { std::string s = tr ("À découvrir. Un indice : "); const char *q = CHAINS[c].seq[(c + A.day / 2) % 2]; static const char *FN[NFAM] = { "", ".fight", ".trap", ".puzzle", ".rest", ".loot", ".final" }; int r = roomOf (q); if (r >= 0) s += ROOMS[r].level <= A.level ? tr (ROOMS[r].name) : tr ("une salle que vous n'avez pas encore"); else if (!strcmp (q, ".void")) s += tr ("une place vide"); else for (int m = 1; m < NFAM; m++) if (!strcmp (q, FN[m])) s += tr (FAMS[m].name); U.tip = s; } }
	}
}

// --- l'équipe ---------------------------------------------------------------------------------------------------------

static void workerCard (float x, float y, float w, Worker &k, bool cand, int idx)
{
	U.rect (x, y, w, 84, 15, 0xffffff);
	static const uint32_t K[NTRADES] = { 0xbfe6c4, 0xe8dcc0, 0xd8c8ff, 0xffd9a8 };
	U.rect (x + 6, y + 6, 70, 72, 12, K[k.trade]), U.icon (G.model (k.b.model), x + 41, y + 41, 76, k.b.var, 1, false, .35f, 1);
	U.fit (x + 86, y + 25, 17, w - 200, FIRST[k.first], C_INK, LEFT, TITLE);
	U.text (x + 86, y + 44, 13.5f, tr (TRADES[k.trade].name), C_SOFT), stars (x + 94 + U.width (tr (TRADES[k.trade].name), 13.5f), y + 40, 15, k.level, 3);
	U.icon ("i_heart", x + 95, y + 63, 20), U.fit (x + 108, y + 68, 13, 80, tr (TRAITS[k.trait].name), C_PURPLE, LEFT, TITLE);
	if (U.hot (x, y, w - 210, 84)) U.tip = fmt ("%s\n%s : %s", tr (TRADES[k.trade].text), tr (TRAITS[k.trait].name), tr (TRAITS[k.trait].text));
	cost (x + w - 106, y + 27, "i_coin", A.wage (k), true, 13.5f), U.text (x + w - 14, y + 27, 12, tr ("/ jour"), C_SOFT, RIGHT);
	if (cand) {
		bool lk = TRADES[k.trade].level > A.level;
		if (U.button (x + w - 108, y + 42, 96, 32, lk ? fmt (tr ("Niveau %d"), TRADES[k.trade].level) : num (A.wage (k) * 2), C_GREEN, !lk, lk ? nullptr : "i_coin", 13.5f)) { if (!A.hire (idx)) fail (); else sfx ("item"); }
		if (U.hot (x + w - 108, y + 42, 96, 32)) U.tip = tr ("Embaucher : deux jours d'avance");
		return;
	}
	// son poste : on passe d'une salle possible à l'autre
	if (k.trade == T_SETTER) U.fit (x + 196, y + 68, 13, 100, k.st ? tr ("à l'œuvre") : tr ("en coulisses"), C_SOFT);
	else {
		std::string s = k.slot < 0 ? tr ("sans poste") : k.trade == T_HOST ? tr (k.slot == 0 ? "À la taverne" : k.slot == 1 ? "À la boutique" : "À l'infirmerie") : tr (A.room[k.slot].def >= 0 ? A.room[k.slot].D ().name : "sans poste");
		float bw = w - 312;
		if (U.button (x + 194, y + 48, bw, 27, s, k.slot < 0 ? C_ORANGE : C_BLUE, true, nullptr, 12.5f)) { int n = k.trade == T_HOST ? 3 : NSLOT; for (int j = 1; j <= n; j++) { int q = (std::max (k.slot, -1) + j + n) % n; if (q != k.slot && A.fits (k, q)) { A.assign (idx, q); break; } } }
		if (U.hot (x + 194, y + 48, bw, 27)) U.tip = tr ("Changer de poste");
	}
	if (U.button (x + w - 108, y + 42, 96, 32, tr ("Renvoyer"), C_RED, true, nullptr, 13.5f)) A.fire (idx);
}
static void staff ()
{
	if (!frame (tr ("L'équipe"), "i_mask", 980, 600, C_GREEN)) return;
	U.text (g_x + 24, g_y + 54, 18, fmt (tr ("Avec vous : %d sur %d"), (int) A.staff.size (), A.staffMax ()), C_INK, LEFT, TITLE);
	int w = 0; for (auto &k : A.staff) w += A.wage (k);
	if (w) U.text (g_x + 496, g_y + 54, 14, fmt (tr ("%s par jour"), num (w).c_str ()), C_SOFT, RIGHT);
	float gh = 510, so = U.scroll (300, g_x + 18, g_y + 66, 490, gh, (float) A.staff.size () * 92);
	U.clip (g_x + 18, g_y + 66, 490, gh);
	if (A.staff.empty ()) U.para (g_x + 60, g_y + 150, 400, 15, tr ("Personne pour l'instant : vous relevez les squelettes, vous réarmez les pièges et vous remplissez les coffres vous-même. C'est amusant, au début."), C_SOFT, CENTER);
	for (size_t i = 0; i < A.staff.size (); i++) { float y = g_y + 68 + (float) i * 92 - so; if (y > g_y + 66 + gh || y < g_y - 30) continue; size_t n = A.staff.size (); workerCard (g_x + 20, y, 478, A.staff[i], false, (int) i); if (A.staff.size () != n) break; }
	U.unclip ();
	U.text (g_x + 526, g_y + 54, 18, tr ("Ils cherchent du travail"), C_INK, LEFT, TITLE);
	float so2 = U.scroll (301, g_x + 520, g_y + 66, 442, 450, (float) A.cand.size () * 92);
	U.clip (g_x + 520, g_y + 66, 442, 450);
	for (size_t i = 0; i < A.cand.size (); i++) { float y = g_y + 68 + (float) i * 92 - so2; if (y > g_y + 520 || y < g_y - 30) continue; int64_t m = A.money; workerCard (g_x + 522, y, 428, A.cand[i], true, (int) i); if (A.money != m) break; }
	U.unclip ();
	U.para (g_x + 526, g_y + 530, 430, 13.5f, tr ("De nouvelles têtes chaque matin. On apprend en travaillant : trois niveaux. Une vedette par salle, pas deux : elles se marchent sur la cape."), C_SOFT);
}

// --- les avis ---------------------------------------------------------------------------------------------------------

static const char *adviceOf (int why)
{
	static const char *T[NWHY] = { "", "", "", "", "", "Trop calme ou trop facile pour eux. Montez le ton, ou changez une salle.", "Toujours le même genre. Alternez combat, piège, énigme, répit, trésor.", "Trop dur pour certains. Un ton plus doux, ou un raccourci pour les craintifs.", "Des salles jouées sans être prêtes. Un régisseur, ou un coup de main plus tôt.", "Ils ont vu l'envers du décor. Remettez en place avant leur arrivée, et gardez la diversion.", "Trop d'attente. Une taverne fait patienter ; une salle en désordre bloque toute la file.", "Trop cher pour ce que c'est. Baissez le prix, ou améliorez une salle.", "Il leur manque un final. Une vedette tout au bout, et tout change.", "Démasqués ! Le doute était au plus haut. La diversion le fait retomber.", "Partis sans entrer. La première salle bloque : gardez-la prête." };
	return T[why];
}
static void reviewRow (float x, float y, float w, const Review &q)
{
	U.rect (x, y, w, 70, 14, 0xffffff);
	const char *m = q.person >= 0 ? PEOPLE[q.person].model : TYPES[q.type].models[0]; personPic (m, q.person >= 0 ? PEOPLE[q.person].variant : 0, x + 36, y + 34, 60);
	U.fit (x + 72, y + 22, 14.5f, 130, reviewName (q), C_INK, LEFT, TITLE), U.text (x + 80 + std::min (130.0f, U.width (reviewName (q), 14.5f, TITLE)), y + 22, 12.5f, tr (TYPES[q.type].name), C_SOFT), stars (x + w - 92, y + 18, 18, q.stars, 5);
	U.para (x + 72, y + 28, w - 88, 14, fmt (tr ("« %s »"), reviewText (q).c_str ()), q.stars > 3 ? C_INK : q.stars > 2 ? C_SOFT : 0xa84040, LEFT, true, 2);
}
static void reviewsP ()
{
	if (!frame (tr ("Les avis"), "i_book", 980, 590, 0xb0762a)) return;
	float x = g_x + 22, gh = 520, so = U.scroll (340, x, g_y + 42, 600, gh, (float) A.reviews.size () * 76);
	U.clip (x, g_y + 42, 600, gh);
	if (A.reviews.empty ()) U.para (x + 60, g_y + 180, 460, 16, tr ("Personne n'est encore ressorti. C'est bon signe, ou très mauvais."), C_SOFT, CENTER);
	for (size_t i = 0; i < A.reviews.size (); i++) { float y = g_y + 44 + (float) i * 76 - so; if (y > g_y + 42 + gh || y < g_y - 40) continue; reviewRow (x, y, 586, A.reviews[A.reviews.size () - 1 - i]); }
	U.unclip ();
	float X = g_x + 644, Y = g_y + 44; int by[6] = {}, why[NWHY] = {}, n = (int) A.reviews.size ();
	for (auto &q : A.reviews) by[q.stars]++, why[q.why]++;
	U.rect (X, Y, 314, 186, 16, 0xffffff), U.text (X + 16, Y + 28, 15, tr ("Les derniers avis"), C_INK, LEFT, TITLE);
	for (int s = 5; s > 0; s--) { float yy = Y + 52 + (float) (5 - s) * 27; U.text (X + 26, yy + 5, 14, fmt ("%d", s), C_INK, CENTER, TITLE), U.icon ("i_star", X + 44, yy, 20), U.bar (X + 62, yy - 6, 200, 12, (float) by[s] / (float) std::max (1, n), s > 3 ? C_GREEN : s > 2 ? C_GOLD : C_RED), U.text (X + 298, yy + 5, 13, num (by[s]), C_SOFT, RIGHT, TITLE); }
	Y += 198; U.rect (X, Y, 314, 330, 16, C_CREAM), U.text (X + 16, Y + 28, 15, tr ("Ce que Grumeau a compris"), C_INK, LEFT, TITLE);
	personPic ("gob_a", 5, X + 268, Y + 44, 76);
	std::vector<int> v; for (int k = WY_DULL; k < NWHY; k++) if (why[k]) v.push_back (k); std::sort (v.begin (), v.end (), [&] (int a, int b) { return why[a] > why[b]; });
	float yy = Y + 56; if (v.empty ()) U.para (X + 16, yy, 210, 14.5f, tr (n ? "Rien à redire, chef ! J'ai relu deux fois. Bon, je sais pas lire." : "J'attends les premiers avis, chef."), C_INK);
	for (size_t i = 0; i < v.size () && i < 3; i++) { float w = i ? 282.0f : 210.0f; U.pie (X + 24, yy + 10, 10, 1, C_RED), U.text (X + 24, yy + 15, 13, num (why[v[i]]), 0xffffff, CENTER, TITLE); yy += U.para (X + 42, yy, w - 26, 14, tr (adviceOf (v[i])), C_INK) + 14; }
}

static void dilemma ()
{
	if (A.dil < 0) { P.close (); return; }
	const Dilemma &q = DILEMMAS[A.dil];
	if (!frame (tr (q.title), nullptr, 700, 360, C_PURPLE, false)) return;
	personPic (PEOPLE[q.who].model, PEOPLE[q.who].variant, g_x + 108, g_y + 136, 200);
	U.text (g_x + 220, g_y + 62, 17, tr (PEOPLE[q.who].name), C_PURPLE, LEFT, TITLE);
	U.para (g_x + 220, g_y + 74, 456, 18, tr (q.text), C_INK);
	for (int i = 0; i < 2; i++) {
		const Choice &c = q.c[i]; float x = g_x + 24 + (float) i * 330, y = g_y + 236;
		std::string s; auto ad = [&] (const std::string &t) { s += (s.empty () ? "" : " · ") + t; };
		if (c.money) ad (signedNum (A.goodDay () * c.money / 100)); if (c.rep != 0) ad (tr (c.rep > 0 ? "bon pour la réputation" : "mauvais pour la réputation"));
		if (c.buff < 0) ad (fmt (tr ("%s : l'inverse, %d j"), tr (BUFFS[-1 - c.buff]), (int) c.days)); else if (c.buff < NBUFFS) ad (fmt ("%s, %d j", tr (BUFFS[c.buff]), (int) c.days));
		U.fit (x + 161, y + 74, 13.5f, 316, s.empty () ? std::string (tr ("sans surprise")) : s, C_SOFT, CENTER);
		if (U.button (x, y, 322, 50, tr (c.text), i ? C_BLUE : C_GREEN, true, nullptr, 17)) { A.answer (i); std::string r = tr (c.result); std::string who = PEOPLE[q.who].model; P.close (), toast (r, who); return; }
	}
}

// --- les événements ---------------------------------------------------------------------------------------------------

static void eventsP ()
{
	if (!frame (tr ("Événements"), "i_event", 900, 640, C_PINK)) return;
	int n = 0;
	for (int e = 1; e < NEVENTS; e++) if (EVENTS[e].launched) {
		const EventDef &q = EVENTS[e]; std::string y_; bool ok = A.canLaunch (e, &y_), lk = A.level < q.level || A.star < q.star;
		float y = g_y + 44 + (float) n++ * 90;
		U.rect (g_x + 22, y, 856, 84, 16, lk ? 0xdde3ee : 0xffffff), U.icon (q.icon, g_x + 70, y + 41, 82, 0, 1, lk);
		U.text (g_x + 124, y + 32, 20, tr (q.name), lk ? C_SOFT : C_INK, LEFT, TITLE), U.para (g_x + 124, y + 38, 500, 14.5f, tr (q.text), C_SOFT);
		if (lk) { U.icon ("i_lock", g_x + 678, y + 40, 32), U.text (g_x + 700, y + 46, 15, y_, C_SOFT, LEFT, TITLE); continue; }
		if (U.button (g_x + 680, y + 12, 180, 40, num (A.eventCost (e)), C_PINK, ok, "i_coin", 17)) { if (A.launch (e)) P.close (); else fail (); return; }
		if (!ok) U.fit (g_x + 770, y + 71, 13, 210, y_, C_RED, CENTER); else U.text (g_x + 770, y + 71, 13, dur (q.dur), C_SOFT, CENTER);
	}
	U.para (g_x + 40, g_y + 594, 820, 14, tr ("Tout doit être prêt avant de lancer : les groupes arrivent d'un coup. Le reste — un car, une grève, l'inspecteur… — arrive sans prévenir."), C_SOFT, CENTER);
}

// --- l'étoile, les quêtes ---------------------------------------------------------------------------------------------

static void goalRow (float x, float y, float w, const Goal &g, int64_t v)
{
	bool ok = v >= g.n;
	U.rect (x, y, w, 46, 13, ok ? 0xdff5e1 : 0xffffff), U.icon (ok ? "i_check" : "i_star", x + 26, y + 23, ok ? 32 : 28, 0, ok ? 1 : .5f, !ok);
	U.fit (x + 50, y + 29, 16, w - 200, tr (g.text), C_INK);
	bool r = g.stat == S_RATING, b = false; auto f = [&] (int64_t n) { return r || b ? note ((int) n) : num (n); };
	U.bar (x + w - 138, y + 16, 124, 15, (float) v / (float) std::max<int64_t> (1, g.n), ok ? C_GREEN : C_GOLD), U.text (x + w - 76, y + 28, 12, f (std::min (v, g.n)) + " / " + f (g.n), C_INK, CENTER, TITLE);
}
static void starP ()
{
	if (A.star >= 5) {
		if (!frame (tr ("La légende"), "i_star", 640, 330, 0xd9a514)) return;
		stars (U.w / 2 - 110, g_y + 84, 60, 5, 5);
		U.para (g_x + 40, g_y + 130, 560, 17, tr ("Cinq étoiles. Il n'y en a pas de sixième, on a demandé. Vous pouvez continuer ici, ou tout recommencer ailleurs, avec une réputation qui vous précède."), C_INK, CENTER);
		if (U.button (g_x + 190, g_y + 256, 260, 46, tr ("Une franchise"), C_PURPLE, true, "i_flag", 18)) P.open (PN_CITY);
		return;
	}
	const StarDef &s = STARS[A.star];
	if (!frame (tr (s.name), "i_star", 700, 480, 0xd9a514)) return;
	stars (U.w / 2 - 74, g_y + 62, 40, A.star, 5);
	U.text (U.w / 2, g_y + 104, 16, tr (s.text), C_SOFT, CENTER);
	U.text (g_x + 30, g_y + 134, 15, fmt (tr ("Trois objectifs sur cinq, et le niveau %d"), A.needLevel ()), C_INK, LEFT, TITLE), U.text (g_x + 670, g_y + 134, 15, fmt (tr ("Niveau %d"), A.level), A.level >= A.needLevel () ? 0x2b8a36 : C_RED, RIGHT, TITLE);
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
	U.text (x, y + 30, 15, tr ("Récompense"), C_SOFT), x += U.width (tr ("Récompense"), 15) + 12, cost (x, y + 30, "i_coin", Q.coins, true, 16), x += costW (Q.coins, 16) + 8, cost (x, y + 30, "i_star", Q.xp, true, 16), x += costW (Q.xp, 16) + 8;
	if (U.button (g_x + 500, y + 4, 192, 42, tr (rd ? "Merci !" : "J'y vais"), rd ? C_GREEN : C_BLUE, true, nullptr, 17) || P.enter) { int a = P.arg; P.close (); if (rd) A.claim (a), confetti (50); }
}

// --- le bilan ---------------------------------------------------------------------------------------------------------

static void graph (float x, float y, float w, float h)
{
	U.rect (x, y, w, h, 16, 0xffffff);
	U.text (x + 18, y + 26, 15, tr ("Recettes des derniers jours"), C_INK, LEFT, TITLE);
	U.pie (x + w - 250, y + 20, 5, 1, 0x2f86f0), U.text (x + w - 240, y + 25, 13, tr ("Billets"), C_SOFT), U.pie (x + w - 160, y + 20, 5, 1, C_ORANGE), U.text (x + w - 150, y + 25, 13, tr ("Taverne et boutique"), C_SOFT);
	size_t n = std::min<size_t> (A.hist.size (), 14);
	if (!n) { U.text (x + w / 2, y + h / 2 + 10, 15, tr ("Le premier bilan arrive ce soir."), C_SOFT, CENTER); return; }
	int64_t mx = 1; for (size_t i = A.hist.size () - n; i < A.hist.size (); i++) mx = std::max (mx, A.hist[i].in ());
	float bw = std::min (54.0f, (w - 50) / (float) n), H_ = h - 84, by = y + h - 28;
	for (int k = 1; k <= 3; k++) { float gy = by - H_ * (float) k / 3; U.line (x + 18, gy, x + w - 18, gy, 1, C_LINE); }
	U.text (x + 20, by - H_ - 5, 11.5f, num (mx), C_SOFT);
	for (size_t i = 0; i < n; i++) {
		const DaySum &d = A.hist[A.hist.size () - n + i]; float X = x + 24 + (float) i * bw, a = H_ * (float) d.tickets / (float) mx, b = H_ * (float) (d.tavern + d.shop) / (float) mx; bool o = U.hot (X, y + 34, bw - 6, h - 40);
		if (a > 1) U.rect (X, by - a, bw - 8, a, 4, o ? 0x5aa2f8 : 0x2f86f0); if (b > 1) U.rect (X, by - a - b - 1.5f, bw - 8, b, 4, o ? 0xffb64d : C_ORANGE);
		U.text (X + (bw - 8) / 2, by + 16, 11.5f, fmt ("%d", d.day), (d.day - 1) % 7 > 4 ? C_PINK : C_SOFT, CENTER);
		if (o) U.tip = fmt (tr ("%s, jour %d\nBillets %s, taverne et boutique %s\nRésultat %s\n%d groupes"), tr (DAYS[(d.day - 1) % 7]), d.day, num (d.tickets).c_str (), num (d.tavern + d.shop).c_str (), signedNum (d.net ()).c_str (), d.groups);
	}
}
static void statsP ()
{
	if (!frame (tr ("Bilan et prix"), "i_stats", 960, 590, C_BLUE)) return;
	graph (g_x + 22, g_y + 40, 560, 270);
	float x = g_x + 600, y = g_y + 40;
	U.rect (x, y, 338, 150, 16, 0xffffff), U.text (x + 16, y + 26, 15, tr ("Le prix du billet"), C_INK, LEFT, TITLE), notch (x + 38, y + 38, A.price, "Doux", "Normal", "Élevé", "Doux : plus de monde, et on pardonne davantage.\nÉlevé : plus d'argent, mais ils attendent plus.");
	int64_t pw = A.tavern * 12 * A.star + A.shop * 20 * A.star, wg = 0; for (auto &q : A.room) if (q.def >= 0) pw += (int64_t) (q.D ().value * 1.6f * (float) q.level); for (auto &w : A.staff) wg += A.wage (w);
	stat (x + 16, y + 98, 306, "i_wrench", tr ("Entretien, par jour"), num (pw)), stat (x + 16, y + 124, 306, "i_people", tr ("Salaires, par jour"), num (wg));
	y += 162;
	U.rect (x, y, 338, 160, 16, 0xffffff); personPic ("rival", 1, x + 46, y + 56, 84);
	U.text (x + 96, y + 28, 15, tr ("La semaine contre Oubliettes"), C_INK, LEFT, TITLE);
	int64_t m = std::max<int64_t> (1, std::max (A.weekG, A.rivalG));
	U.text (x + 96, y + 52, 13, tr ("Vous"), C_SOFT), U.bar (x + 180, y + 42, 100, 13, (float) A.weekG / (float) m, C_GREEN), U.text (x + 324, y + 53, 14, num (A.weekG), C_INK, RIGHT, TITLE);
	U.text (x + 96, y + 76, 13, "Oubliettes", C_SOFT), U.bar (x + 180, y + 66, 100, 13, (float) A.rivalG / (float) m, C_RED), U.text (x + 324, y + 77, 14, num (A.rivalG), C_INK, RIGHT, TITLE);
	U.para (x + 18, y + 98, 304, 13.5f, fmt (tr ("Le plus de héros avant dimanche soir gagne la semaine. Semaines gagnées : %d sur %d."), (int) A.stat[ST_WEEKS], A.weeks), C_SOFT);
	float X = g_x + 22, Y = g_y + 326;
	U.rect (X, Y, 275, 196, 16, 0xffffff), U.rect (X + 285, Y, 275, 196, 16, 0xffffff), U.rect (X + 578, Y + 48, 338, 148, 16, 0xffffff);
	U.text (X + 14, Y + 26, 15, tr ("En ce moment"), C_INK, LEFT, TITLE);
	int nb = 0; for (int b = 0; b < NBUFFS; b++) if (A.buff[b] != 0) { float yy = Y + 52 + (float) nb++ * 24; bool g = A.buff[b] > 0; U.icon (g ? "i_up" : "i_sad", X + 26, yy - 5, 22), U.fit (X + 42, yy, 13.5f, 180, tr (BUFFS[b]), g ? C_INK : C_RED), U.text (X + 262, yy, 13, fmt (tr ("%d j"), (int) ceilf (fabsf (A.buff[b]))), C_SOFT, RIGHT, TITLE); if (!g && U.hot (X, yy - 16, 270, 22)) U.tip = tr ("L'inverse, pour l'instant"); }
	if (!nb) U.para (X + 14, Y + 42, 250, 13.5f, tr ("Rien de particulier. Les décisions que vous prenez avec l'équipe laissent des traces ici."));
	stat (X + 14, Y + 176, 247, "i_tick", tr ("Billet d'un héros"), dec (A.ticket (A.course ()), 1));
	X += 285;
	stat (X + 14, Y + 32, 247, "i_people", tr ("Héros en tout"), num (A.stat[ST_HEROES])), stat (X + 14, Y + 60, 247, "i_happy", tr ("Repartis ravis"), num (A.stat[ST_HAPPY])), stat (X + 14, Y + 88, 247, "i_skull", tr ("Chutes de squelettes"), num (A.stat[ST_FALLS])), stat (X + 14, Y + 116, 247, "i_ko", tr ("Héros assommés"), num (A.stat[ST_KO])), stat (X + 14, Y + 144, 247, "i_coin", tr ("Gagné en tout"), num (A.stat[ST_EARNED])), stat (X + 14, Y + 172, 247, "i_clock", tr ("Temps de jeu"), dur (A.played));
	X += 293;
	U.text (X + 16, Y + 74, 15, tr ("Les salles qui plaisent le plus"), C_INK, LEFT, TITLE);
	std::vector<const Room *> v; for (auto &q : A.room) if (q.def >= 0 && q.avg > 0) v.push_back (&q);
	std::sort (v.begin (), v.end (), [] (const Room *a, const Room *b) { return a->avg > b->avg; });
	for (size_t i = 0; i < v.size () && i < 4; i++) { float yy = Y + 98 + (float) i * 26; U.icon (v[i]->D ().icon, X + 28, yy - 5, 28), U.fit (X + 46, yy, 14, 200, tr (v[i]->D ().name), C_SOFT), U.icon (face (v[i]->avg), X + 288, yy - 5, 22), U.text (X + 322, yy, 14.5f, num ((int64_t) v[i]->avg), faceCol (v[i]->avg), RIGHT, TITLE); }
	if (U.button (g_x + 22, g_y + 536, 200, 38, tr ("Médailles"), 0xd9a514, true, "i_trophy", 15)) P.open (PN_MEDALS);
	if (A.borrowable () > 0 && A.money < 300 * A.star) { if (U.button (g_x + 234, g_y + 536, 300, 38, tr ("Voir Thorvald, le comptable"), C_PURPLE, true, "i_card", 15)) P.open (PN_LOAN); }
	if (A.loan > 0) U.text (g_x + 920, g_y + 562, 14, fmt (tr ("À rendre à Thorvald : %s"), num (A.loan).c_str ()), C_PURPLE, RIGHT, TITLE);
}
static void medals ()
{
	if (!frame (tr ("Médailles"), "i_trophy", 980, 590, 0xd9a514)) return;
	for (int i = 0; i < NMEDALS; i++) {
		const MedalDef &m = MEDALS[i]; int k = A.medal[i]; int64_t v = A.value ({ m.stat, nullptr, 0, "" }), n = m.n[std::min (k, 2)];
		float x = g_x + 20 + (float) (i % 4) * 236, y = g_y + 38 + (float) (i / 4) * 109; static const uint32_t K[4] = { 0xc3ccdc, 0xc98a52, 0xaebcd2, 0xffc62e };
		U.rect (x, y, 228, 100, 15, 0xffffff), U.pie (x + 44, y + 48, 34, 1, K[k]), U.pie (x + 44, y + 48, 28, 1, 0xffffff, .35f), U.icon (m.icon, x + 44, y + 46, 58, 0, 1, !k);
		U.fit (x + 88, y + 28, 15, 134, tr (m.name), C_INK, LEFT, TITLE), U.fit (x + 88, y + 47, 13, 134, tr (m.text), C_SOFT);
		if (k < 3) U.bar (x + 88, y + 58, 128, 12, (float) v / (float) n, C_GOLD), U.text (x + 152, y + 86, 12, num (std::min (v, n)) + " / " + num (n), C_SOFT, CENTER, TITLE); else U.text (x + 88, y + 74, 14, tr ("Or !"), 0xb07a00, LEFT, TITLE);
	}
}

// --- les annonces -----------------------------------------------------------------------------------------------------

static void dayP ()
{
	if (!A.night || A.hist.empty ()) { P.close (); return; }
	const DaySum &d = A.hist.back ();
	if (!frame (fmt (tr ("Bilan du jour %d"), d.day), "i_clock", 780, 600, 0x3a3f8a, false)) return;
	float t = (float) (P.t - P.panelT), x = g_x + 24, y = g_y + 40;
	struct R { const char *i, *n; int64_t v; }; const R r[6] = { { "i_tick", "Billets", d.tickets }, { "i_beer", "Taverne", d.tavern }, { "i_bag", "Boutique", d.shop }, { "i_people", "Salaires", -d.wages }, { "i_wrench", "Entretien", -d.upkeep }, { "i_card", "Divers", d.other } };
	U.rect (x, y, 372, 268, 18, 0xffffff);
	int64_t sum = 0;
	for (int i = 0; i < 6; i++) { float a = clampf ((t - .25f - (float) i * .14f) * 5, 0, 1); if (a > 0) stat (x + 16, y + 32 + (float) i * 30, 340, r[i].i, tr (r[i].n), signedNum ((int64_t) ((float) r[i].v * a)), r[i].v < 0 ? C_RED : C_INK); sum += r[i].v; }
	U.line (x + 16, y + 200, x + 356, y + 200, 2, C_LINE);
	float a = clampf ((t - 1.2f) * 4, 0, 1); U.text (x + 16, y + 240, 21, tr ("Résultat"), C_INK, LEFT, TITLE, a), U.text (x + 356, y + 242, 29 * (.7f + .3f * U.pop (t - 1.2f)), signedNum (sum), sum < 0 ? C_RED : C_OK, RIGHT, TITLE, a);
	float X = x + 386;
	U.rect (X, y, 346, 268, 18, 0xffffff);
	const DaySum *p = A.hist.size () > 1 ? &A.hist[A.hist.size () - 2] : nullptr;
	auto cmp = [&] (int i, const char *ic, const char *n, int v, int o) { float yy = y + 32 + (float) i * 30; stat (X + 16, yy, 254, ic, tr (n), num (v)); if (p && v != o) U.text (X + 330, yy, 13, signedNum (v - o), v > o ? C_OK : C_RED, RIGHT, TITLE); };
	cmp (0, "i_people", "Groupes", d.groups, p ? p->groups : 0), cmp (1, "i_happy", "Héros ravis", d.happy, p ? p->happy : 0), stat (X + 16, y + 92, 254, "i_ko", tr ("Assommés"), num (d.ko), d.ko > 2 ? C_RED : C_INK), stat (X + 16, y + 122, 254, "i_clock", tr ("Repartis sans entrer"), num (d.away), d.away ? C_RED : C_INK);
	float av = d.notes ? (float) d.stars / (float) d.notes : 0; stat (X + 16, y + 152, 254, "i_star", tr ("Note moyenne du jour"), dec (av, 1));
	stat (X + 16, y + 182, 254, "i_heart", tr ("Réputation"), dec (d.rep, 2)); if (p) { float dr = d.rep - p->rep; U.text (X + 330, y + 182, 13, (dr < 0 ? "-" : "+") + dec (fabsf (dr), 2), dr >= 0 ? C_OK : C_RED, RIGHT, TITLE); }
	U.line (X + 16, y + 200, X + 330, y + 200, 2, C_LINE);
	U.text (X + 16, y + 226, 13.5f, tr ("La semaine contre Oubliettes"), C_SOFT), U.text (X + 330, y + 226, 14, fmt ("%s – %s", num (A.weekG).c_str (), num (A.rivalG).c_str ()), A.weekG >= A.rivalG ? C_OK : C_INK, RIGHT, TITLE), U.bar (X + 16, y + 238, 314, 12, (float) A.weekG / (float) std::max<int64_t> (1, A.rivalG), C_GREEN);
	// le meilleur et le pire de la journée
	const Review *hi = nullptr, *lo = nullptr; for (auto &q : A.reviews) if (q.day == d.day) { if (!hi || q.stars > hi->stars) hi = &q; if (!lo || q.stars <= lo->stars) lo = &q; }
	if (hi) reviewRow (x, y + 280, lo && lo != hi && lo->stars < hi->stars ? 362 : 732, *hi); if (lo && hi && lo != hi && lo->stars < hi->stars) reviewRow (x + 370, y + 280, 362, *lo);
	// un conseil : ce qui a le plus gêné
	int why[NWHY] = {}, bw = -1; for (auto &q : A.reviews) if (q.day == d.day) why[q.why]++; for (int k = WY_DULL; k < NWHY; k++) if (why[k] > 1 && (bw < 0 || why[k] > why[bw])) bw = k;
	std::string c = bw >= 0 ? tr (adviceOf (bw)) : A.courseN () < A.cols * 2 && A.day < 6 ? tr ("Il reste une place vide. Une salle de plus, et le billet monte tout seul.") : A.star > 1 && A.staff.empty () ? tr ("Mes cousins cherchent du travail, chef. Regardez dans l'équipe.") : A.star > 1 && !A.tavern ? tr ("Ils ont soif, dans la file. J'ai vendu mon eau de pluie.") : av > 3.9f ? tr ("Belle journée, chef. Un héros m'a serré la main. Il me l'a rendue après.") : tr ("Essayez un autre ordre, chef. Le carnet d'Aldric a encore des pages collées.");
	personPic ("gob_a", 5, x + 44, y + 412, 92), U.rect (x + 94, y + 366, 638, 78, 16, C_CREAM), U.para (x + 112, y + 380, 604, 15.5f, c, C_INK);
	if (U.button (U.w / 2 - 130, g_y + 534, 260, 48, t < 1.4f ? tr ("Passer") : tr ("Demain matin"), C_GREEN, true, "i_clock", 19) || P.enter) { if (t < 1.4f) P.panelT -= 2; else { P.close (); A.nextDay (); gameSave (); } }
}
static void weekP ()
{
	bool w = P.arg;
	if (!frame (tr (w ? "Semaine gagnée !" : "Semaine perdue"), "i_trophy", 640, 330, w ? 0xd9a514 : C_SLATE, false)) return;
	personPic ("rival", 1, g_x + 104, g_y + 140, 190);
	U.fit (g_x + 214, g_y + 76, 20, 400, fmt (tr ("Vous %s, Oubliettes %s"), num (A.lastWeek[0]).c_str (), num (A.lastWeek[1]).c_str ()), C_INK, LEFT, TITLE);
	U.para (g_x + 214, g_y + 92, 396, 16.5f, tr (w ? "« Une erreur du boulier. Un jour férié. La peste, peut-être ? » Maître Oubliette cherche encore. Vous, vous encaissez la prime." : "« Quatre étages, savez-vous. Et un parking pour les chevaux. » La semaine prochaine, un événement au bon moment peut tout changer."), C_INK);
	if (U.button (g_x + 210, g_y + 262, 220, 46, tr ("Continuer"), C_GREEN, true, nullptr, 18) || P.enter) P.close (); if (w && P.t - P.panelT < .05) confetti (120);
}
static void levelP ()
{
	int lv = P.arg;
	std::vector<std::pair<const char *, const char *>> v; for (auto &d : ROOMS) if (d.level == lv) v.push_back ({ d.icon, d.name });
	if (A.star > 1) for (auto &d : PLACES) if (d.level == lv) v.push_back ({ d.icon, d.name });
	for (auto &d : TRADES) if (d.level == lv) v.push_back ({ d.model, d.name }); for (int e = 1; e < NEVENTS; e++) if (EVENTS[e].launched && EVENTS[e].level == lv) v.push_back ({ EVENTS[e].icon, EVENTS[e].name });
	if (lv == 3) v.push_back ({ "i_bat", "La diversion" });
	int n = std::min<int> ((int) v.size (), 6);
	if (!frame (fmt (tr ("Niveau %d !"), lv), "i_star", 760, n ? 400 : 260, C_PURPLE, false)) return;
	U.icon ("i_star", U.w / 2, g_y + 86, 130 * U.pop ((float) (P.t - P.panelT))), U.text (U.w / 2, g_y + 100, 38, fmt ("%d", lv), 0xffffff, CENTER, TITLE, 1, 0x9a5a00, 4);
	if (n) U.text (U.w / 2, g_y + 172, 16, tr ("Du nouveau"), C_SOFT, CENTER, TITLE);
	for (int i = 0; i < n; i++) { float x = U.w / 2 - (float) n * 58 + (float) i * 116; U.rect (x + 4, g_y + 184, 108, 126, 14, 0xffffff), U.icon (v[(size_t) i].first, x + 58, g_y + 236, 88), U.fit (x + 58, g_y + 300, 13, 100, tr (v[(size_t) i].second), C_INK, CENTER, TITLE); }
	if (U.button (U.w / 2 - 110, g_y + (n ? 328.0f : 190.0f), 220, 48, tr ("Super !"), C_GREEN, true, nullptr, 19) || P.enter) P.close ();
}
static void starUp ()
{
	const StarDef &s = STARS[std::clamp (P.arg, 1, 5) - 1];
	if (!frame (tr (s.name), "i_crown", 700, 400, 0xd9a514, false)) return;
	for (int i = 0; i < 5; i++) { float z = U.pop ((float) (P.t - P.panelT) - .2f - (float) i * .15f); U.icon ("i_star", U.w / 2 - 140 + (float) i * 70, g_y + 96, (i < P.arg ? 84 : 58) * std::max (.01f, z), 0, i < P.arg ? 1 : .5f, i >= P.arg); }
	U.fit (U.w / 2, g_y + 170, 18, 640, tr (s.text), C_INK, CENTER, TITLE);
	static const char *N[5] = { "", "Les coulisses, la taverne et une nouvelle galerie vous attendent. Les salles montent au niveau 2. Des rôdeuses et des familles arrivent.", "La boutique ouvre, le raccourci aussi. Les salles montent au niveau 3. Des vétérans, qui ont tout vu, et des bardes, qui racontent tout.", "Chaque soir, la grande séance : le dernier groupe paie double. L'arène et le golem sont au catalogue.", "Gérard cherche un engagement. Maître Oubliette a acheté un billet. Au tarif réduit." };
	U.para (g_x + 60, g_y + 190, 580, 16, tr (N[std::clamp (P.arg, 1, 5) - 1]), C_SOFT, CENTER);
	U.text (U.w / 2, g_y + 292, 20, "+" + num (P.arg2), C_OK, CENTER, TITLE);
	if (U.button (U.w / 2 - 110, g_y + 328, 220, 48, tr ("En avant !"), C_GREEN, true, nullptr, 19) || P.enter) P.close ();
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
	if (!frame (tr ("Thorvald, comptable"), nullptr, 620, 310, C_PURPLE)) return;
	personPic ("dwarf", 0, g_x + 104, g_y + 140, 200);
	U.para (g_x + 214, g_y + 56, 380, 16.5f, fmt (tr ("« Le coffre est vide. J'ai regardé deux fois, puis une troisième pour le plaisir. La banque avance %s. Vous rendrez %s, un peu chaque soir. Signez. Pas là. Là. »"), num (n).c_str (), num (n * 11 / 10).c_str ()), C_INK);
	if (U.button (g_x + 214, g_y + 238, 180, 46, tr ("Je signe"), C_GREEN, true, nullptr, 17)) A.borrow (), P.close (), sfx ("coin"); else if (U.button (g_x + 408, g_y + 238, 180, 46, tr ("Ça ira"), C_BLUE, true, nullptr, 17)) P.close ();
}
static void cityP ()
{
	if (!frame (tr ("Une franchise"), "i_flag", 920, 450, C_PURPLE)) return;
	U.para (g_x + 60, g_y + 40, 800, 15.5f, fmt (tr ("Vous confiez ce donjon à Grumeau et repartez de zéro ailleurs, étoile comprise. Votre renom vous suit : +%d %% de recettes, et une plus grosse cagnotte. Cette partie est remplacée par la nouvelle."), (A.bonus + 1) * 15), C_SOFT, CENTER);
	for (int i = 0; i < NCITIES; i++) {
		float x = g_x + 22 + (float) i * 220;
		U.rect (x, g_y + 112, 212, 316, 16, i == A.city ? C_CREAM : 0xffffff), U.icon (CITIES[i].icon, x + 106, g_y + 180, 116), U.fit (x + 106, g_y + 258, 18, 196, tr (CITIES[i].name), C_INK, CENTER, TITLE), U.para (x + 12, g_y + 268, 188, 14, tr (CITIES[i].text), C_SOFT, CENTER);
		if (U.button (x + 16, g_y + 380, 180, 38, tr ("Partir"), C_GREEN, true, "i_flag", 16)) { std::string n = A.name; int b = A.bonus + 1; startNew (P.slot, n, i, b); return; }
	}
}
static void welcome ()
{
	if (!frame (A.bonus ? tr (CITIES[A.city].name) : tr ("Bienvenue !"), "i_skull", 740, 390, 0x7a4ab0, false)) return;
	personPic ("aldric", 7, g_x + 120, g_y + 180, 240);
	U.text (g_x + 244, g_y + 66, 19, tr ("Oncle Aldric"), 0x7a4ab0, LEFT, TITLE);
	U.para (g_x + 244, g_y + 76, 470, 16.5f, tr (A.bonus ? "Un nouveau trou dans la terre, quatre squelettes et beaucoup de poussière. Tu connais la chanson. Cette fois, tout le monde connaît la tienne." : "Je te lègue mon donjon ! Enfin, ma cave. Trois salles, quatre squelettes sous contrat.\n\nLes héros viennent, ils ont très peur, ils triomphent et ils paient. Ils croient que tout est vrai. Ne leur dis jamais le contraire.\n\nToi, tu passes derrière : après chaque groupe, on relève les morts et on réarme les pièges, avant le suivant."), C_INK);
	if (U.button (U.w / 2 - 10, g_y + 322, 230, 48, tr ("Ouvrir le donjon"), C_GREEN, true, "i_door", 19) || P.enter) P.close ();
}

// --- le menu ----------------------------------------------------------------------------------------------------------

static void help ()
{
	if (!frame (tr ("Comment jouer"), "i_help", 900, 530, C_BLUE)) return;
	static const struct { const char *i, *t, *s; } K[8] = {
		{ "i_bones", "Après chaque groupe", "Les squelettes sont par terre, les pièges détendus, les coffres vides. Touchez leurs bulles, ou passez dessus bouton tenu : la série rapporte plus." }, { "i_plan", "Le parcours", "L'ordre des salles fait tout : la tension monte, retombe, puis le final. Certains enchaînements sont magiques." },
		{ "i_bubble", "Le souffleur", "Une bulle sur scène ? Un acteur a un trou. Touchez-la vite, la salle plaira davantage." }, { "i_eye", "Le doute", "Un squelette qu'on relève, un décor en carton… S'ils comprennent, c'est fini. La diversion leur fait oublier." },
		{ "i_people", "Les héros", "Chacun ses goûts et son courage. Un ton doux pour les familles, corsé pour les barbares." }, { "i_mask", "L'équipe", "Les régisseurs remettent en place, les figurants jouent les vedettes, l'accueil sert à boire." },
		{ "i_beer", "Autour", "La taverne fait patienter la file. La boutique vend des souvenirs aux héros contents." }, { "i_star", "Les étoiles", "Trois objectifs sur cinq : une galerie de plus, de nouvelles salles, et des héros plus exigeants." } };
	for (int i = 0; i < 8; i++) { float x = g_x + 22 + (float) (i & 1) * 432, y = g_y + 40 + (float) (i / 2) * 94; U.rect (x, y, 424, 86, 15, 0xffffff), U.icon (K[i].i, x + 42, y + 42, 66), U.text (x + 86, y + 28, 17, tr (K[i].t), C_INK, LEFT, TITLE), U.para (x + 86, y + 34, 330, 13.5f, tr (K[i].s)); }
	U.para (g_x + 30, g_y + 430, 840, 14, tr ("Souris : tirer pour se déplacer, molette pour zoomer, clic pour agir ou ouvrir une fiche, clic sur une bulle ou bouton tenu sur le désordre pour ranger, clic droit pour annuler.\nClavier : flèches se déplacer, A et E tourner la vue, B catalogue, L parcours, M déplacer, V diversion, Espace pause, 1 et 3 la vitesse, C recentrer, P photo, F9 plein écran, Échap menu."), C_SOFT);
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
	U.fade (0, 0, U.w, U.h * .5f, 0x1a0e28, .75f, 0), U.fade (0, U.h * .5f, U.w, U.h * .5f, 0x1a0e28, 0, .82f);
	float t = (float) P.t, cy = U.h * .2f, fl = .94f + .06f * sinf (t * 9) * sinf (t * 5.3f);	// (la lueur d'une torche)
	U.text (U.w / 2, cy, 92, "DONJON", 0xffd88a, CENTER, TITLE, 1, 0x8a3a10, 7);
	U.text (U.w / 2, cy + 82, 92, "SARL", 0xe8d8ff, CENTER, TITLE, fl, 0x5a2a9a, 7);
	U.text (U.w / 2, cy + 122, 19, tr ("Frayeurs garanties, blessures remboursées"), 0xffffff, CENTER, BODY, .95f, 0x1a0e28, 2);
	if (P.panel != PN_NONE) return;
	float w = 270, x0 = U.w / 2 - (w * 3 + 32) / 2, y = U.h * .52f;
	for (int i = 0; i < 3; i++) {
		float x = x0 + (float) i * (w + 16); bool o = U.hot (x, y, w, 176); float up = o ? 5 : 0;
		U.shadow (x, y - up, w, 176, 22, 14, .45f), U.rect (x, y - up, w, 176, 22, 0xffffff, .97f, 0xf3e8ff);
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
	if (!frame (tr ("Nouvelle partie"), "i_star", 520, 280, C_PINK)) { P.typing = false; return; }
	U.text (U.w / 2, g_y + 64, 17, tr ("Quel nom sur l'enseigne ?"), C_INK, CENTER, TITLE);
	U.rect (g_x + 60, g_y + 82, 400, 52, 16, 0xffffff), U.border (g_x + 60, g_y + 82, 400, 52, 16, 2.5f, C_PINK);
	bool cur = fmodf ((float) P.t, 1) < .5f; U.text (U.w / 2, g_y + 116, 20, P.input.empty () ? (cur ? "|" : "") : P.input + (cur ? "|" : " "), C_INK, CENTER, TITLE);
	if (P.input.empty ()) U.text (U.w / 2, g_y + 158, 14, tr ("Sans rien écrire : Donjon SARL"), C_SOFT, CENTER);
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
	float k = 1;	// les grands panneaux tiennent toujours dans la fenêtre, même avec de grands textes
	switch (P.panel) { case PN_COURSE: case PN_STAFF: case PN_REVIEWS: case PN_EVENTS: case PN_STATS: case PN_MEDALS: case PN_HELP: case PN_DAY: case PN_LEVEL: case PN_CITY: k = std::min ({ 1.0f, U.w / 1120, U.h / 720 }); if (k < 1) U.rescale (k); break; default: break; }
	switch (P.panel) {
	case PN_SHOP: shop (); break; case PN_COURSE: courseP (); break; case PN_STAFF: staff (); break; case PN_REVIEWS: reviewsP (); break; case PN_DILEMMA: dilemma (); break; case PN_EVENTS: eventsP (); break; case PN_STAR: starP (); break;
	case PN_STATS: statsP (); break; case PN_MEDALS: medals (); break; case PN_MENU: menu (); break; case PN_OPTIONS: options (); break; case PN_HELP: help (); break; case PN_WELCOME: welcome (); break; case PN_NEW: newP (); break; case PN_DELETE: deleteP (); break;
	case PN_LEVEL: levelP (); break; case PN_STARUP: starUp (); break; case PN_DAY: dayP (); break; case PN_WEEK: weekP (); break; case PN_QUEST: questP (); break; case PN_LOAN: loanP (); break; case PN_CITY: cityP (); break; case PN_EVENT: eventEnd (); break;
	default: break;
	}
	if (k < 1) U.rescale (1 / k);
	if (P.screen == 1 && !P.photo && !P.modal ()) guideHand ();
}

}
