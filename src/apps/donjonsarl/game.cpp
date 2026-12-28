// game.cpp -- Donjon SARL : la partie. Caméra, outils, gestes, bulles, effets, sauvegardes (game.h de Korinville) ; le
// tableau de bord et les panneaux sont dans panels.cpp, les règles dans dungeon.cpp, l'image dans world.cpp.
#include "state.h"
#include <GLES3/gl3.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <algorithm>
#include <map>

namespace kv {

Play P;
static GameHost H;
static std::vector<std::string> g_snd;
static bool g_quit, g_full, g_fullAsk;
static std::map<std::string, std::string> g_dict;
static v3 centre () { return { (float) OX + (float) A.cols * 3 - 1.5f, 0, OZ + 9.5f }; }

const char *tr (const char *fr)
{
	if (!fr || !*fr) return "";
	if (H.tr) { const char *r = H.tr (fr); return r == fr && !strcmp (fr, "virgule") ? "," : r; }
	auto it = g_dict.find (fr);
	if (it != g_dict.end ()) return it->second.c_str ();
	return !strcmp (fr, "virgule") ? "," : fr;
}
void sfx (const char *n) { if (g_snd.size () < 12) g_snd.push_back (n); }

static std::string readAll (const std::string &p)
{
	std::string s;
	if (FILE *f = fopen (p.c_str (), "rb")) {
		char t[16384]; size_t n;
		while ((n = fread (t, 1, sizeof t, f)) > 0) s.append (t, n);
		fclose (f);
	}
	return s;
}
static bool writeAll (const std::string &p, const std::string &s)	// à côté, puis à la place : jamais de fichier à moitié écrit
{
	std::string t = p + ".new";
	FILE *f = fopen (t.c_str (), "wb");
	if (!f) return false;
	bool ok = fwrite (s.data (), 1, s.size (), f) == s.size ();
	ok &= fclose (f) == 0;
	if (!ok) { remove (t.c_str ()); return false; }
	if (rename (t.c_str (), p.c_str ()) == 0) return true;
	remove (p.c_str ());		// (FAT : le renommage ne remplace pas toujours)
	return rename (t.c_str (), p.c_str ()) == 0;
}

static void loadLang (const std::string &dir, const std::string &l)
{
	g_dict.clear ();
	std::string s = l == "fr" ? "" : readAll (dir + "/lang/" + l + ".txt");
	size_t i = 0;
	while (i < s.size ()) {
		size_t e = s.find ('\n', i);
		if (e == std::string::npos) e = s.size ();
		std::string q = s.substr (i, e - i);
		i = e + 1;
		size_t t = q.find (" = ");
		if (q.empty () || q[0] == '#' || t == std::string::npos) continue;
		auto un = [] (std::string v) { size_t p = 0; while ((p = v.find ("\\n", p)) != std::string::npos) v.replace (p, 2, "\n"); while (!v.empty () && v.back () == '\r') v.pop_back (); return v; };
		g_dict[un (q.substr (0, t))] = un (q.substr (t + 3));
	}
}

// --- réglages et parties ----------------------------------------------------------------------------------------------

std::string slotPath (int i) { return H.saves + "/dungeon" + std::to_string (i + 1) + ".txt"; }

void applyQuality ()
{
	Quality q;
	switch (H.quality >= 0 ? H.quality : P.o.quality) {
	case 0: q.msaa = 1, q.shadow = 1024, q.bloom = false, q.scale = 0.7f, W.density = 0.5f; break;
	case 1: q.msaa = 2, q.shadow = 1536, q.bloom = true, q.scale = 0.85f, W.density = 0.8f; break;
	case 2: q.msaa = 4, q.shadow = 2048, q.bloom = true, q.scale = 1, W.density = 1; break;
	default: q.msaa = 4, q.shadow = 4096, q.bloom = true, q.scale = 1.4f, W.density = 1.3f; break;
	}
	if (H.soft && P.o.quality == 0) q.shadow = 512, q.scale = 0.45f, W.density = 0.3f;	// (le processeur dessine)
	G.setQuality (q);
	W.dirty = true;
}

void saveOptions () { writeAll (H.saves + "/options.txt", fmt ("quality %d\nsound %d\nmusic %d\nui %d\nslot %d\n", P.o.quality, P.o.sound, P.o.music, P.o.ui, P.slot)); }
static void loadOptions ()
{
	std::string s = readAll (H.saves + "/options.txt");
	auto get = [&] (const char *k, int d, int lo, int hi) { size_t p = s.find (std::string (k) + " "); if (p == std::string::npos) return d; int v = atoi (s.c_str () + p + strlen (k) + 1); return std::clamp (v, lo, hi); };
	P.o.quality = get ("quality", H.soft ? 0 : H.modest ? 1 : 2, 0, 3), P.o.sound = get ("sound", 7, 0, 10), P.o.music = get ("music", 5, 0, 10), P.o.ui = get ("ui", 1, 0, 2), P.slot = get ("slot", -1, -1, 2);
}

SlotInfo slotInfo (int i)
{
	SlotInfo r;
	std::string s = readAll (slotPath (i));
	if (s.empty ()) return r;
	static Dungeon c;
	r.used = true;
	if (!c.load (s)) { r.bad = true; return r; }
	r.name = c.name, r.level = c.level, r.star = c.star, r.day = c.day, r.city = c.city, r.played = c.played;
	return r;
}

void gameSave ()
{
	if (P.screen != 1 || P.slot < 0 || P.demo) return;
	if (!writeAll (slotPath (P.slot), A.save ())) toast (tr ("La partie n'a pas pu être enregistrée."), "i_cross");
	saveOptions ();
	P.saveT = P.t;
}

static void enter ()
{
	P.screen = 1, P.demo = false, P.mode = M_SELECT, P.panel = PN_NONE, P.none (), P.queue.clear (), P.flies.clear (), P.pops.clear (), P.toasts.clear ();
	P.at = P.want = centre (), P.half = 15, P.wantHalf = 8.6f, P.quarter = 0, P.yaw = PI / 4, P.speed = 1, P.shownInit = false;
	W.reset (), W.slotsOn = 0;
	A.ev.clear ();
	P.saveT = P.enterT = P.t;
	if (A.night) P.queue.push_back ({ PN_DAY, 0, 0, "" });
	if (A.dil >= 0) P.queue.push_back ({ PN_DILEMMA, 0, 0, "" });
	saveOptions ();
}

void startNew (int slot, const std::string &name, int city, int bonus)
{
	P.slot = slot;
	uint32_t seed = (uint32_t) (P.t * 1000) * 2654435761u ^ (uint32_t) (int64_t) H.unixTime;
	A.fresh (name.empty () ? "Donjon SARL" : name, seed % 100000 + 1, city, bonus);
	enter ();
	gameSave ();
	P.queue.push_back ({ PN_WELCOME, 0, 0, "" });
}

bool startLoad (int slot)
{
	static Dungeon c;
	if (!c.load (readAll (slotPath (slot)))) return false;
	A = c, P.slot = slot;
	enter ();
	return true;
}

void toTitle ()
{
	gameSave ();
	P.screen = 0, P.panel = PN_NONE, P.mode = M_SELECT, P.demo = true;
	P.queue.clear (), P.flies.clear (), P.toasts.clear (), P.pops.clear (), P.bubs.clear (), P.none ();
	if (!A.load (readAll (H.data + "/demo.txt"))) A.fresh ("Donjon SARL", 3);
	if (A.night) A.nextDay ();
	for (int i = 0; i < 1100; i++) A.tick (.05f);
	A.ev.clear ();
	P.yaw = PI / 4, P.quarter = 0;
	W.reset (), W.slotsOn = 0;
}

// --- petits effets ----------------------------------------------------------------------------------------------------

void toast (const std::string &s, const std::string &ico)
{
	if (s.empty ()) return;
	for (auto &t : P.toasts) if (t.s == s) { t.t = P.t; return; }
	P.toasts.push_back ({ s, ico, P.t });
	if (P.toasts.size () > 3) P.toasts.erase (P.toasts.begin ());
}
void fail () { if (!A.why.empty ()) toast (A.why, "i_cross"); A.why.clear (); }

v2 screenOf (v3 p) { v2 q = G.project (p); return { q.x / U.s, q.y / U.s }; }
static v2 evAt (v2 p, float up = .9f) { return p.x < 0 && p.y < 0 ? v2 { U.w / 2, U.h / 2 } : screenOf (W.at (p, up)); }

static void flyTo (const std::string &ico, v2 a, int hud, int n, const std::string &label, uint32_t col, float size = 1)
{
	n = std::clamp (n, 0, 7);
	for (int i = 0; i < n && P.flies.size () < 120; i++) { float h = P.r.f (-1, 1); P.flies.push_back ({ ico, a, { h * 46, -70 - P.r.f () * 50 }, hud, P.t + i * 0.045, 0.40f + P.r.f () * 0.15f, 0 }); }
	if (label.empty ()) return;
	int same = 0;
	for (auto &q : P.pops) same += P.t - q.t < 0.12 && fabsf (q.p.x - a.x) < 40 && fabsf (q.p.y - a.y) < 60;
	if (P.pops.size () < 40) P.pops.push_back ({ label, { a.x, a.y - 16 + same * 22.0f }, col, P.t, size, "" });
}

void confetti (int n)
{
	static const uint32_t K[6] = { 0xffc62e, 0xe5484d, 0x3fb54a, 0x2f86f0, 0x8458e0, 0xff8fc0 };
	for (int i = 0; i < n; i++) { float a = P.r.f (0, 6.28f), v = P.r.f (120, 620); P.conf.push_back ({ { U.w / 2 + cosf (a) * 60, U.h * 0.36f }, { cosf (a) * v, sinf (a) * v * 0.8f - 260 }, K[P.r.i (6)], P.r.f (0, 6), P.r.f (1.6f, 3.0f), P.r.f (5, 10) }); }
}

// un bruit de la scène : seulement ce qu'on voit, et pas dix fois à la seconde
static void near_ (const char *n, bool vis, double gap = .08)
{
	static std::map<std::string, double> last;
	if (!vis || P.half > 15) return;
	double &l = last[n]; if (P.t - l < gap) return;
	l = P.t, sfx (n);
}
static void say_ (v2 a, const std::string &s, uint32_t c, float size = 1, const char *ico = "") { if (P.pops.size () < 40) P.pops.push_back ({ s, a, c, P.t, size, ico }); }

static void events ()
{
	std::vector<Ev> ev;
	ev.swap (A.ev);
	for (auto &e : ev) {
		v2 a = evAt (e.p);
		bool vis = a.x > -40 && a.y > -40 && a.x < U.w + 40 && a.y < U.h + 40;
		switch (e.k) {
		case E_MONEY: if (e.a) flyTo ("i_coin", a, 0, 2 + (int) (log10f ((float) e.n + 1) * 1.4f), "+" + num (e.n), 0xffd84a), sfx ("coin"); break;
		case E_XP: flyTo ("i_star", a, 2, 1 + (int) e.n / 40, fmt ("+%d xp", (int) e.n), 0xa8dcff); break;
		case E_LEVEL: P.queue.push_back ({ PN_LEVEL, (int) e.n, 0, "" }); break;
		case E_STAR: P.queue.push_back ({ PN_STARUP, e.a, (int) e.n, "" }); break;
		case E_NEWQUEST: if (P.t - P.enterT > 2) toast (fmt (tr ("Nouvelle quête : %s"), tr (QUESTS[e.n].title)), PEOPLE[QUESTS[e.n].who].model); break;
		case E_QUEST: flyTo ("i_coin", { 60, 200 }, 0, 6, "+" + num (e.n), 0xffd84a), sfx ("fanfare"); break;
		case E_MEDAL: toast (fmt (tr ("Médaille : %s (+%s)"), tr (MEDALS[e.a].name), num (e.n).c_str ()), "i_trophy"), sfx ("item"); break;
		case E_CHORE: {
			static const char *S[9] = { "bones", "bones", "trap", "puzzle", "chest", "bones", "tidy", "tidy", "pick" };
			if (e.n) W.burst (W.at (e.p, .4f), 8, e.a == CH_CHEST || e.a == CH_COIN ? 0xffd860 : 0xc8f0ff, 1.8f, 1, .06f), sfx (S[e.a]); else near_ (S[e.a], vis, .3); break; }
		case E_COMBO: say_ ({ a.x, a.y - 44 }, fmt (tr ("Série ×%d !"), (int) e.n), 0xffd070, 1.0f + .05f * (float) std::min<int64_t> (e.n, 10)), sfx ("combo"); break;
		case E_FALL: W.puff (W.at (e.p, .1f), e.a == 2 ? 14 : 6, 0xcfc4b4, e.a == 2 ? .20f : .12f, .6f), near_ (e.a == 2 ? "thud" : e.a ? "clatter" : "body", vis); if (e.a == 2 && vis) P.shake = .16f; break;
		case E_HIT: near_ ("hit", vis, .14); break;
		case E_SPELL: near_ ("spell", vis, .2); break;
		case E_FIRE: near_ ("fire", vis, .2); break;
		case E_TRAP: near_ (e.a == 2 ? "dart" : e.a == 3 ? "rumble" : "trap", vis, .12); break;
		case E_SCARE: near_ ("scare", vis, .5); break;
		case E_LAUGH: near_ ("laugh", vis, .5); break;
		case E_CHEER: near_ ("cheer", vis, .4); if (e.n == 1) W.burst (W.at (e.p, .6f), 8, 0x9affb0, 1.4f, 1, .05f); break;
		case E_KO: W.burst (W.at (e.p, .9f), 16, 0xffe070, 2, 1, .07f); if (vis) say_ (a, tr ("Assommé !"), 0xffb0a0, .9f), sfx ("ko"); break;
		case E_CHAIN:
			if (e.n) W.burst (W.at (e.p, .6f), 60, 0, 3.6f, 2, .06f), say_ (vis ? a : v2 { U.w / 2, U.h * .4f }, fmt ("%s !", tr (CHAINS[e.a].name)), 0xffffff, 1.4f, "i_chain"), toast (fmt (tr ("Enchaînement découvert : %s"), tr (CHAINS[e.a].name)), "i_chain"), sfx ("chain");
			else if (vis) say_ ({ a.x, a.y - 24 }, tr (CHAINS[e.a].name), 0xb8e0ff, .75f, "i_chain");
			break;
		case E_PROMPT: near_ ("bubble", vis, .3); break;
		case E_PROMPTED: W.burst (W.at (e.p, 1.1f), 18, 0x90d8ff, 2, 1, .06f), say_ (a, tr ("Bien soufflé !"), 0xa8e4ff, .95f), sfx ("item"); break;
		case E_SEEN: if (vis) say_ (a, tr ("Vu !"), 0xffa090, .9f, "i_eye"); near_ ("seen", vis, .4); break;
		case E_CAUGHT: say_ (a, tr ("C'est du carton !"), 0xff8070, 1.4f), toast (tr ("Un groupe a tout compris. La diversion, avant qu'il soit trop tard !"), "i_eye"), sfx ("caught"); break;
		case E_DIVERT: sfx ("bat"), P.shake = .1f; break;
		case E_BUILT: W.puff (W.at (e.p, .1f), 22, 0xd8ccbc, .22f, .8f), W.burst (W.at (e.p, .4f), 14, 0xffe090, 2.6f, 1, .06f); sfx (e.n == 2 ? "upgrade" : e.n == 3 ? "paint" : "place"); break;
		case E_COL: W.puff (W.at (e.p, .1f), 40, 0xb09880, .35f, 1.2f), confetti (60), P.shake = .3f, sfx ("thud"), sfx ("fanfare"), toast (tr ("La galerie est ouverte : deux salles de plus !"), "i_build"); P.want = centre (), P.wantHalf = std::max (P.wantHalf, 9.5f); break;
		case E_NOTE: if (vis && P.half < 14) say_ (a, fmt ("%d", (int) e.n), e.n >= 62 ? 0xa0ffb0 : e.n >= 45 ? 0xffe8a0 : 0xffb0a0, .95f, e.n >= 80 ? "i_wow" : e.n >= 62 ? "i_happy" : e.n >= 45 ? "i_soso" : "i_sad"); break;
		case E_STARS: { std::string s; for (int i = 0; i < e.a; i++) s += "*"; if (vis) flyTo ("i_star", a, 3, e.a, "", 0), say_ ({ a.x, a.y - 14 }, fmt ("%.1f", (double) e.n / 10), e.a >= 4 ? 0xffe070 : e.a == 3 ? 0xe0e8f8 : 0xffa090, 1.2f); near_ (e.a >= 4 ? "applause" : "door", vis, .5); break; }
		case E_TICKET: near_ ("ticket", vis); break;
		case E_BEER: near_ ("beer", vis, .4); break;
		case E_GIFT: near_ ("ticket", vis); break;
		case E_ENTER: near_ ("door", vis, .3); break;
		case E_EVENT: if (EVENTS[e.a].launched) confetti (60); sfx (e.a == EV_BLACKOUT ? "powerdown" : e.a == EV_MONSTER ? "roar" : "event"), toast (fmt ("%s — %s", tr (EVENTS[e.a].name), tr (EVENTS[e.a].text)), EVENTS[e.a].icon); break;
		case E_EVENTEND: P.queue.push_back ({ PN_EVENT, e.a, (int) std::clamp<int64_t> (e.n, -2000000000, 2000000000), e.s }); break;
		case E_BREAKER: sfx (e.n > 0 ? "tap" : "powerup"); break;
		case E_TAP: W.burst (W.at (e.p, .8f), 14, 0xb0ff90, 2.4f, 1, .07f), sfx ("tap"); break;
		case E_CLOSE: toast (tr ("21 h : on ne prend plus personne."), "i_clock"), sfx ("bell"); break;
		case E_GRAND: toast (tr ("La grande séance ! Le dernier groupe paie double."), "i_final"), sfx ("drum"); break;
		case E_NIGHT: P.queue.insert (P.queue.begin (), { PN_DAY, 0, 0, "" }), gameSave (); break;
		case E_WEEK: P.queue.push_back ({ PN_WEEK, (int) e.n, 0, "" }); break;
		case E_MORNING: sfx ("bell"); break;
		case E_SKILL: toast (fmt (tr ("%s passe au niveau %d."), e.s.c_str (), (int) e.n), "i_star"), sfx ("item"); break;
		case E_DILEMMA: P.queue.push_back ({ PN_DILEMMA, 0, 0, "" }); break;
		case E_NO: if (e.n) near_ ("no", vis); else sfx ("no"); break;
		case E_SMOKE: W.puff (W.at (e.p, .6f), 26, 0xa070d0, .30f, 1.5f), near_ ("smoke", vis); break;
		case E_ROAR: near_ ("roar", vis, .5); if (vis) P.shake = .3f; break;
		case E_COINS: near_ ("splash", vis, .2); break;
		case E_TALK: near_ ("talk", vis, .5); break;
		case E_PUZZLE: near_ (e.a == 2 ? "solve" : "lever", vis, .1); break;
		case E_LOOT: W.burst (W.at (e.p, .7f), 24, 0xffd860, 2.8f, 1, .07f), near_ ("loot", vis, .2); break;
		default: break;
		}
	}
}

// --- viser ------------------------------------------------------------------------------------------------------------

static void pick ()
{
	v3 g = G.ground (U.mx * U.s, U.my * U.s);
	P.gx = g.x - OX, P.gz = g.z - OZ;
	P.hs = P.hp = P.hbub = P.hfix = -1, P.hg = 0, P.hmonster = false;
	if (U.over || P.screen != 1) return;
	for (const Bub &b : P.bubs) if (hypotf (b.p.x - U.mx, b.p.y - U.my) < b.r * 1.2f) { P.hbub = b.slot; return; }
	if (A.monsterSlot >= 0) { v2 s = screenOf (W.at (A.monster.p, .5f)); if (hypotf (s.x - U.mx, s.y - U.my) < clampf (300 / P.half, 24, 70)) { P.hmonster = true; return; } }
	if (P.mode == M_SELECT && P.panel == PN_NONE) { float bd = 1; for (const Bub &b : P.fixes) { float l = hypotf (b.p.x - U.mx, b.p.y - U.my) / (b.r * 1.3f); if (l < bd) bd = l, P.hfix = b.slot; } if (P.hfix >= 0) return; }
	P.hs = A.slotAt ({ P.gx, P.gz }), P.hp = Dungeon::placeAt ({ P.gx, P.gz }); if (P.hp >= A.cols * 2) P.hp = -1;
	if (P.mode == M_SELECT) { float bd = clampf (17 * 7 / P.half, 9, 26); for (const Group &q : A.groups) if (q.st < G_GONE) for (const Hero &h : q.h) if (!h.out) { v2 s = screenOf (W.at (h.b.p, .5f * h.b.scale)); float l = hypotf (s.x - U.mx, (s.y - U.my) * .7f); if (l < bd) bd = l, P.hg = q.id; } }
}

// --- outils -----------------------------------------------------------------------------------------------------------

void setMode (int m)
{
	P.mode = m, P.held = -1, W.hidden = -1, P.moveOnce = false;
	W.slotsOn = m == M_ROOM || m == M_MOVE ? 1 : m == M_PLACE ? 2 : 0;
	if (m != M_SELECT) { P.none (); if (P.panel != PN_SHOP || m == M_MOVE) P.panel = PN_NONE; }
}
void setRoom (int def, int from) { setMode (M_ROOM), P.def = def, P.from = from, P.panel = PN_NONE; }
void setPlace (int kind) { setMode (M_PLACE), P.def = kind, P.panel = PN_NONE; }
void scare () { if (!A.diversion ()) fail (); }

static bool sweepable () { for (const Chore &c : A.chores) if (hypotf (c.p.x - P.gx, c.p.y - P.gz) < .75f && !(c.must () && A.room[c.slot].group > 0)) return true; return false; }

// la main est sur des bulles, du point (x0, y0) à la souris : ce qu'elles montrent se remet en place
static void sweepFixes (float x0, float y0)
{
	std::vector<int> ids; float dx = U.mx - x0, dy = U.my - y0, l2 = dx * dx + dy * dy;
	for (const Bub &b : P.fixes) {
		float k = l2 > 0 ? clampf (((b.p.x - x0) * dx + (b.p.y - y0) * dy) / l2, 0, 1) : 1;
		if (hypotf (b.p.x - x0 - dx * k, b.p.y - y0 - dy * k) < b.r * 1.3f) ids.push_back (b.slot);
	}
	for (int id : ids) for (const Chore &c : A.chores) if (c.id == id) { A.sweep (c.p, .3f); break; }
}

static void release (bool clicked)	// le bouton gauche se relève sur le donjon
{
	if (!clicked) return;
	switch (P.mode) {
	case M_SELECT:
		if (P.panel == PN_SHOP) { P.close (); return; }
		if (P.hbub >= 0) { A.prompt (P.hbub); return; }
		if (P.hmonster) { A.tapMonster (); return; }
		if (P.hg) P.none (), P.selG = P.hg, sfx ("open");
		else if (P.hs >= 0) { P.none (); if (A.room[P.hs].def >= 0) P.sel = P.hs, sfx ("open"); else P.tab = TB_ROOMS, P.open (PN_SHOP), sfx ("open"); }
		else if (P.hp >= 0) { P.none (); if (A.place[P.hp].def >= 0) P.selP = P.hp, sfx ("open"); else if (A.star >= 2) P.tab = TB_BACK, P.open (PN_SHOP), sfx ("open"); }
		else if (P.gx >= -7 && P.gx < 0 && ((P.gz >= 0 && P.gz < 6 && !A.tavern && A.star > 1) || (P.gz >= 13 && P.gz < 19 && !A.shop && A.star > 2))) P.none (), P.tab = TB_GROW, P.open (PN_SHOP), sfx ("open");
		else P.none ();
		break;
	case M_ROOM:
		if (P.hs < 0) break;
		if (A.install (P.hs, P.def, P.from)) { setMode (M_SELECT); } else fail ();
		break;
	case M_PLACE: if (P.hp >= 0) { if (A.setPlace (P.hp, P.def)) { if (!PLACES[P.def].local || A.money < A.placeCost (P.def)) setMode (M_SELECT); } else fail (); } break;
	case M_MOVE:
		if (P.held < 0) { if (P.hs >= 0 && A.room[P.hs].def >= 0) { if (A.busy (P.hs)) toast (tr ("Des héros sont dedans. Attendez qu'ils sortent."), "i_cross"), sfx ("no"); else P.held = P.hs, W.hidden = P.hs, sfx ("open"); } }
		else if (P.hs >= 0) { if (P.hs == P.held) { P.held = -1, W.hidden = -1; break; } if (A.swap (P.held, P.hs)) { bool once = P.moveOnce; P.held = -1, W.hidden = -1; if (once) setMode (M_SELECT); } else fail (); }
		break;
	default: break;
	}
}

// --- entrées ----------------------------------------------------------------------------------------------------------

static float g_px, g_py, g_dx, g_dy;	// en pixels : appui, dernier point
static float g_sx, g_sy;	// la souris à l'image d'avant, dans l'unité des panneaux
static bool g_rdown, g_moved;
static bool g_keys[512];

void gameMouse (float x, float y) { P.mpx = x, P.mpy = y; }
void gameButton (int b, bool d)
{
	if (b == 0) { if (d) U.pressed = true; else U.released = true; U.down = d; if (d) g_px = g_dx = P.mpx, g_py = g_dy = P.mpy, g_moved = false; }
	else if (b == 1) { g_rdown = d; if (d) g_px = g_dx = P.mpx, g_py = g_dy = P.mpy, g_moved = false; else if (!g_moved) P.rclick = true; }
}
void gameCaps (float px) { P.caps = px; }
void gameWheel (float n) { U.wheel += n; }

void gameKey (int k, unsigned ch, bool d)
{
	if (k >= 0 && k < 512) g_keys[k] = d;
	if (!d) return;
	if (P.typing) {
		if (k == K_BACK) { while (!P.input.empty () && (P.input.back () & 0xC0) == 0x80) P.input.pop_back (); if (!P.input.empty ()) P.input.pop_back (); }
		else if (k == K_ENTER) P.enter = true;
		else if (k == K_ESC) P.typing = false, P.panel = PN_NONE;
		else if (ch >= 32 && ch != 127 && P.input.size () < 24 && U.width (P.input, 20) < 200) {
			if (ch < 0x80) P.input += (char) ch;
			else if (ch < 0x800) P.input += (char) (0xC0 | ch >> 6), P.input += (char) (0x80 | (ch & 63));
		}
		return;
	}
	if (k == K_F9 || k == K_F11) { g_full = !g_full, g_fullAsk = true; return; }
	if (P.screen != 1) return;
	if (k == K_ESC) {
		if (P.panel == PN_DILEMMA || P.panel == PN_DAY) return;
		if (P.panel != PN_NONE) P.close ();
		else if (P.sel >= 0 || P.selP >= 0 || P.selG) P.none ();
		else if (P.mode != M_SELECT) setMode (M_SELECT);
		else P.open (PN_MENU);
		return;
	}
	if (k == K_F1) { P.open (PN_HELP); return; }
	if (P.modal ()) { if (k == K_ENTER) P.enter = true; return; }
	int c = ch >= 'A' && ch <= 'Z' ? (int) ch + 32 : (int) ch;
	switch (c) {
	case 'e': P.quarter++, sfx ("turn"); break;
	case 'a': P.quarter--, sfx ("turn"); break;
	case 'b': if (P.panel == PN_SHOP) P.close (); else P.open (PN_SHOP), sfx ("open"); break;
	case 'm': setMode (M_MOVE); break;
	case 'v': case 'd': scare (); break;
	case 'l': P.open (PN_COURSE), sfx ("open"); break;
	case 'p': P.photo = !P.photo; break;
	case ' ': P.speed = P.speed ? 0 : 1, sfx ("click"); break;
	case '1': case '&': P.speed = 1; break;
	case '3': case '"': P.speed = 3; break;
	case '+': P.wantHalf /= 1.25f; break;
	case '-': P.wantHalf *= 1.25f; break;
	case 'c': P.want = centre (); break;
	default: break;
	}
}

static void camera (float dt)
{
	const float LO = 2.4f, HI = 19;
	auto pan = [&] (float px, float py) { v3 a = G.ground (g_dx, g_dy), b = G.ground (px, py); P.want = P.want + (a - b); P.at = P.at + (a - b); };
	bool free_ = P.screen == 1 && !P.modal ();
	if ((U.down || g_rdown) && hypotf (P.mpx - g_px, P.mpy - g_py) > 7 * U.s) g_moved = true;
	if (free_ && g_moved && !P.uiPress && ((U.down && !P.sweeping) || g_rdown)) pan (P.mpx, P.mpy);
	g_dx = P.mpx, g_dy = P.mpy;
	if (free_ && U.wheel != 0 && !P.overUi) {
		float h0 = P.wantHalf;
		P.wantHalf = clampf (P.wantHalf * powf (0.86f, U.wheel), LO, HI);
		v3 g = G.ground (P.mpx, P.mpy);
		P.want = P.want + (v3 { g.x, 0, g.z } - P.want) * (1 - P.wantHalf / h0);
		U.wheel = 0;
	}
	float v = P.half * 1.5f * dt, r = 0, u = 0;
	if (free_) r = (g_keys[K_RIGHT] ? 1.0f : 0) - (g_keys[K_LEFT] ? 1.0f : 0), u = (g_keys[K_UP] ? 1.0f : 0) - (g_keys[K_DOWN] ? 1.0f : 0);
	v3 R { cosf (P.yaw), 0, -sinf (P.yaw) }, F { -sinf (P.yaw), 0, -cosf (P.yaw) };
	P.want = P.want + R * (r * v) + F * (u * v * 1.4f);
	P.want.x = clampf (P.want.x, OX - 12, OX + 6 * A.cols + 8), P.want.z = clampf (P.want.z, OZ - 3, OZ + 25), P.want.y = 0;
	P.wantHalf = clampf (P.wantHalf, LO, HI);
	float k = 1 - expf (-dt * 11);
	P.at = lerp (P.at, P.want, k), P.half = lerp (P.half, P.wantHalf, k);
	P.yaw = lerp (P.yaw, PI / 4 + P.quarter * PI / 2, 1 - expf (-dt * 8));
	P.shake = std::max (0.0f, P.shake - dt);
}

void lookTo (v3 p, float half) { P.want = p, P.want.y = 0; if (half > 0) P.wantHalf = half; }

// --- bulles au-dessus du donjon ----------------------------------------------------------------------------------------

static void bubble (v2 p, float r, const char *ico, uint32_t ring, float frac, float phase, uint32_t fill = 0xe8eef8)
{
	p.y += sinf ((float) P.t * 3 + phase) * r * 0.10f;
	U.shadow (p.x - r, p.y - r, r * 2, r * 2, r, 5, 0.28f, 3);
	U.line (p.x - r * .3f, p.y + r * .7f, p.x, p.y + r * 1.32f, r * 0.34f, 0xffffff), U.line (p.x + r * .3f, p.y + r * .7f, p.x, p.y + r * 1.32f, r * 0.34f, 0xffffff);
	U.pie (p.x, p.y, r, 1, 0xffffff), U.pie (p.x, p.y, r * 0.9f, 1, fill);
	U.pie (p.x, p.y, r * 0.98f, frac, ring, 1, r * 0.80f);
	U.icon (ico, p.x, p.y, r * 1.5f);
}

static void bubbles ()
{
	P.bubs.clear (), P.fixes.clear ();
	if (P.photo) return;
	float r = clampf (15 * 7.5f / P.half, 12, 26);
	if (P.mode == M_SELECT) {	// ce qui est à remettre : une bulle à toucher (jamais devant les héros), les plus proches de nous par-dessus
		for (const Chore &c : A.chores) if (c.must () && A.room[c.slot].group <= 0) {
			v2 p = screenOf (W.at (c.p, .75f)); float q = r * .92f * std::min (1.0f, c.age * 5 + .3f); p.y -= q * 1.3f;
			if (p.x > -30 && p.y > -30 && p.x < U.w + 30 && p.y < U.h + 30) P.fixes.push_back ({ c.id, p, q });
		}
		std::sort (P.fixes.begin (), P.fixes.end (), [] (const Bub &a, const Bub &b) { return a.p.y < b.p.y; });
		for (int hot = 0; hot < 2; hot++) for (const Bub &b : P.fixes) if ((b.slot == P.hfix) == (hot == 1)) for (const Chore &c : A.chores) if (c.id == b.slot) { bubble (b.p, b.r * (hot ? 1.18f : 1), CHORE_ICON[c.kind], hot ? C_GREEN : C_ORANGE, 1, (float) c.id, hot ? 0xa8e8b0 : 0xffcf7a); break; }
	}
	for (int i = 0; i < NSLOT; i++) if (A.room[i].prompt > 0) {	// un trou de mémoire : le souffleur
		const Room &q = A.room[i]; v2 at = q.promptBy >= 0 && (size_t) q.promptBy < q.cast.size () ? q.cast[(size_t) q.promptBy].b.p : Dungeon::loc (i, 3.5f, 2);
		v2 p = screenOf (W.at (at, 1.7f)); p.y -= r; float k = 1.35f + .12f * sinf ((float) P.t * 9);
		bubble (p, r * k, "i_bubble", q.prompt < 1.2f ? C_RED : C_BLUE, q.prompt / 3.2f, (float) i), P.bubs.push_back ({ i, p, r * k });
	}
	for (const Group &g : A.groups) if (g.st > G_QUEUE && g.st < G_SHOP && g.doubt > 12) if (const Hero *h = g.lead ()) {	// ce qu'ils soupçonnent
		v2 p = screenOf (W.at (h->b.p, 1.75f)); if (p.x < -20 || p.y < -20 || p.x > U.w + 20 || p.y > U.h + 20) continue;
		float w = r * 3.2f; bool hot = g.doubt > 60; float s = hot ? 1 + .12f * sinf ((float) P.t * 12) : 1;
		U.rect (p.x - w / 2, p.y - 6 * s, w, 12 * s, 6 * s, C_NIGHT, .8f), U.rect (p.x - w / 2 + 2, p.y - 4 * s, std::max (6.0f, (w - 4) * clampf (g.doubt / 100, 0, 1)), 8 * s, 4 * s, hot ? C_RED : C_ORANGE), U.icon ("i_eye", p.x - w / 2, p.y, r * 1.3f * s);
	}
	for (const Group &g : A.groups) if (g.st == G_QUEUE && g.wait > 22 && g.spot >= 0) if (const Hero *h = g.lead ()) { v2 p = screenOf (W.at (h->b.p, 1.6f)); U.pie (p.x, p.y, r * .7f, 1, 0xffffff, .9f), U.pie (p.x, p.y, r * .62f, clampf (g.wait / 62, 0, 1), g.wait > 45 ? C_RED : C_GOLD, 1, r * .3f), U.icon ("i_clock", p.x, p.y, r * .9f); }
	if (W.slotsOn == 1) for (int i = 0; i < NSLOT; i++) if (A.owned (i)) {	// le rang et la famille de chaque salle, quand on compose
		v2 p = screenOf (W.at (Dungeon::loc (i, 3, 3), .3f)); const Room &q = A.room[i]; uint32_t c = q.def >= 0 ? FAMS[q.D ().fam].col : C_GREY;
		if (i == P.held) continue;
		U.pie (p.x, p.y, 21, 1, 0xffffff, .95f), U.pie (p.x, p.y, 18, 1, c, .95f), U.text (p.x, p.y + 7, 20, fmt ("%d", A.order (i) + 1), 0xffffff, CENTER, TITLE, 1, C_NIGHT, 1.6f);
		if (q.def >= 0) U.icon (FAMS[q.D ().fam].icon, p.x + 17, p.y - 15, 28);
	}
	if (P.mode == M_SELECT && !P.modal ()) for (int i = 0; i < NSLOT; i++) if (A.owned (i) && A.room[i].def < 0) {	// une place vide : un signe pour la remplir
		v2 p = screenOf (W.at (Dungeon::loc (i, 3, 3), .1f)); float q = clampf (150 / P.half, 13, 26) * (P.hs == i ? 1.15f : 1);
		U.pie (p.x, p.y, q, 1, 0xffffff, .55f), U.pie (p.x, p.y, q * .86f, 1, C_GREEN, .8f), U.line (p.x - q * .45f, p.y, p.x + q * .45f, p.y, q * .22f, 0xffffff), U.line (p.x, p.y - q * .45f, p.x, p.y + q * .45f, q * .22f, 0xffffff);
	}
	if (P.mode != M_SELECT || P.panel != PN_NONE || U.over || P.sel >= 0 || P.selP >= 0 || P.selG) return;
	if (P.hfix >= 0) U.tip = tr ("Touchez pour remettre en place");
	else if (P.hmonster) U.tip = fmt (tr ("Un vrai monstre ! Touchez-le encore %d fois"), A.monsterTaps);
	else if (P.hg) { if (const Group *g = A.group (P.hg)) if (const Hero *h = g->lead ()) U.tip = fmt ("%s\n%s", h->person >= 0 ? tr (PEOPLE[h->person].name) : FIRST[h->first], tr (TYPES[h->type].name)); }
	else if (P.hs >= 0) {
		const Room &q = A.room[P.hs]; int n = A.doable (P.hs);
		if (q.def < 0) U.tip = tr ("Une place vide : touchez pour y installer une salle");
		else U.tip = std::string (tr (q.D ().name)) + (n && q.group <= 0 ? "\n" + fmt (tr ("%d à remettre en place : touchez les bulles, ou passez dessus bouton tenu"), n) : q.avg > 0 ? "\n" + fmt (tr ("Note moyenne : %d"), (int) q.avg) : "");
	} else if (P.hp >= 0) U.tip = A.place[P.hp].def >= 0 ? tr (PLACES[A.place[P.hp].def].name) : A.star >= 2 ? tr ("Une place dans les coulisses") : tr ("Les coulisses ouvrent à la deuxième étoile.");
}

// --- dessiner l'outil en main -----------------------------------------------------------------------------------------

static v4 g_cur, g_curCol;

static void toolGhost ()
{
	g_cur = {}, g_curCol = {};
	int hs = P.mode == M_ROOM || P.mode == M_MOVE ? P.hs : -1, hp = P.mode == M_PLACE ? P.hp : -1;
	static int l0 = -1, l1 = -1; if (l0 != hs || l1 != hp) l0 = hs, l1 = hp;
	W.hover = P.mode == M_SELECT && !P.hg && P.hbub < 0 ? P.hs : hs, W.hoverPlace = P.mode == M_SELECT && !P.hg ? P.hp : hp, W.hoverBody = P.selG ? P.selG : P.hg;
	if (P.screen != 1 || U.over) return;
	auto rect = [&] (float x, float z, float w, float h, v4 c) { g_cur = { (float) OX + x, (float) OZ + z, (float) OX + x + w, (float) OZ + z + h }, g_curCol = c; };
	const v4 OK_ { .35f, .92f, .35f, .65f }, NO { .95f, .22f, .18f, .75f };
	if ((P.mode == M_ROOM || (P.mode == M_MOVE && P.held >= 0)) && P.hs >= 0) {
		bool mv = P.mode == M_MOVE, ok = !A.busy (P.hs);
		Room q; if (mv) q = A.room[P.held]; else if (P.from >= 0 && (size_t) P.from < A.store.size ()) q = A.store[(size_t) P.from]; else q.def = P.def, ok &= A.money >= A.costOf (P.def);
		q.cast.clear (); for (Fx &f : q.fx) f = Fx ();
		rect ((float) (P.hs % NCOL) * 6, P.hs < NCOL ? 0 : 13, 6, 6, ok ? OK_ : NO);
		W.hidden = P.hs; W.roomGhost (P.hs, q, ok);
	} else if (P.mode == M_MOVE) { W.hidden = P.held; if (P.hs >= 0) rect ((float) (P.hs % NCOL) * 6, P.hs < NCOL ? 0 : 13, 6, 6, { 1, 1, 1, .35f }); }
	else if (P.mode == M_ROOM) W.hidden = -1;
	if (P.mode == M_PLACE && P.hp >= 0) { bool ok = A.place[P.hp].def < 0 && A.money >= A.placeCost (P.def) && !(P.def == PK_TUNNEL && P.hp / 2 >= A.cols - 1); rect ((float) P.hp * 3, 8, 3, 3, ok ? OK_ : NO); if (A.place[P.hp].def < 0) W.placeGhost (P.hp, P.def, ok); }
	if (P.mode == M_SELECT && P.hs >= 0 && !P.hg) { if (sweepable ()) G.ghost (World::model ("i_hand"), inst (W.at ({ P.gx, P.gz }, .9f), P.yaw, .5f)); }
}

// --- une image --------------------------------------------------------------------------------------------------------

void Play::open (int p) { panel = p, panelT = t, none (), slotSel = -1; if (mode != M_SELECT) setMode (M_SELECT); }
void Play::close () { panel = PN_NONE, enter = false, typing = false, panelT = t, sfx ("close"); }

bool gameInit (const GameHost &h, std::string &err)
{
	H = h;
	mkdir (H.saves.c_str (), 0755);
	if (!H.tr) loadLang (H.data, H.lang);
	std::string pak = readAll (H.data + "/dungeon.pak"), font = readAll (H.data + "/font.bin");
	if (pak.empty ()) { err = tr ("Le fichier des modèles (dungeon.pak) manque."); return false; }
	World::hooks ();
	if (!G.init ((const uint8_t *) pak.data (), pak.size (), err) || !U.init ((const uint8_t *) font.data (), font.size (), err)) return false;
	loadOptions ();
	int slot = P.slot;
	toTitle ();
	P.slot = slot;
	applyQuality ();
	return true;
}

void gameFrame (int w, int h, double t, int fbo)
{
	if (w < 16 || h < 16) return;
	float dt = clampf ((float) (t - P.t), 0, 0.1f);
	P.t = t, P.dt = dt;
	static const float UZ[3] = { 0.85f, 1.0f, 1.2f };
	U.begin (w, h, (float) t, UZ[P.o.ui], P.mpx, P.mpy);
	const float TH = 6.4f;
	if (P.screen == 0) P.want = { OX + 6 + 12 * (.5f + .5f * sinf ((float) t * 0.045f)), 0, OZ + 8 + 4 * cosf ((float) t * 0.037f) }, P.wantHalf = TH, P.at = P.want;
	if (U.pressed) P.uiPress = P.overUi;
	camera (dt);
	bool run = P.screen == 0 || (!P.modal () && P.speed > 0);
	if (run) for (int i = 0; i < (P.screen ? P.speed : 1); i++) A.tick (dt);
	if (P.screen == 0) { if (A.t > 220) A.t = 90; if (A.night) A.nextDay (); A.evPlan = 0, A.dil = -1; A.ev.clear (); if (fmodf ((float) t, 3) < dt) for (int i = 0; i < NSLOT; i++) if (A.room[i].group <= 0) for (size_t k = A.chores.size (); k--; ) if (A.chores[k].slot == i) { A.sweep (A.chores[k].p, .3f); break; } }
	View v;
	v.at = P.at, v.half = P.screen ? P.half : TH, v.yaw = P.yaw, v.w = w, v.h = h;
	if (P.shake > 0) v.at = v.at + v3 { sinf (P.shake * 90) * P.shake * .4f, 0, cosf (P.shake * 70) * P.shake * .4f };
	U.over = P.overUi && P.screen == 1;
	G.thumbBudget = H.soft ? 1 : 5;
	W.update (A, run ? dt : 0, (float) t);
	G.begin (v, W.light (A, (float) t, P.yaw));
	pick ();
	toolGhost ();
	if (P.screen == 1 && !P.overUi && !P.modal () && P.mode == M_SELECT && P.panel == PN_NONE) {	// la main qui passe et remet tout en place
		static float lx, lz;
		if (U.pressed) { P.sweeping = P.hbub < 0 && !P.hmonster && (P.hfix >= 0 || sweepable ()); if (P.sweeping) { sweepFixes (U.mx, U.my), lx = P.gx, lz = P.gz; if (P.hfix < 0) A.sweep ({ P.gx, P.gz }, .75f); P.none (); } }
		else if (U.down && P.sweeping && g_moved) { sweepFixes (g_sx, g_sy); float d = hypotf (P.gx - lx, P.gz - lz); int n = d < 8 && d > .5f ? (int) (d / .5f) : 0; for (int i = 0; i <= n; i++) { float k = n ? (float) i / (float) n : 1; A.sweep ({ lerp (n ? lx : P.gx, P.gx, k), lerp (n ? lz : P.gz, P.gz, k) }, .75f); } lx = P.gx, lz = P.gz; }
	}
	if (U.released) { if (P.screen == 1 && !P.uiPress && !P.modal () && !P.sweeping) release (!g_moved && !P.overUi); P.sweeping = false; }
	g_sx = U.mx, g_sy = U.my;
	if (P.rclick) {
		P.rclick = false;
		if (P.screen == 1) { if (P.panel != PN_NONE) { if (P.panel != PN_DILEMMA && P.panel != PN_DAY) P.close (); } else if (P.mode != M_SELECT) setMode (M_SELECT); else P.none (); }
	}
	W.signs = P.screen != 1;
	W.draw (A, (float) t, P.yaw);
	int grid = 0;
	if (H.flat) glBindFramebuffer (GL_FRAMEBUFFER, (GLuint) fbo), glClearColor (0.16f, 0.14f, 0.3f, 1), glClear (GL_COLOR_BUFFER_BIT); else G.render (fbo, grid, g_cur, g_curCol);

	if (P.screen == 1) events ();
	U.over = false;
	if (P.screen == 1) bubbles (), hud ();
	panels ();
	for (auto &f : P.flies) {	// ce qui vole vers le tableau de bord
		float a = (float) ((P.t - f.t0) / f.up);
		if (a < 0) continue;
		v2 p;
		float sz = 30;
		if (a < 1) p = { f.a.x + f.v.x * a, f.a.y + f.v.y * (a * 2 - a * a) + (a > .5f ? (a - .5f) * 30 : 0) }, sz = 18 + 14 * a;
		else {
			float b = (float) ((P.t - f.t0 - f.up) / 0.45), e = b * b;
			if (b >= 1) { if (!f.done) f.done = 1, P.hudPop[f.hud] = P.t; continue; }
			v2 s { f.a.x + f.v.x, f.a.y + f.v.y + 15 }, g = P.hudPos[f.hud];
			p = { lerp (s.x, g.x, e), lerp (s.y, g.y, e) }, sz = lerp (32, 22, b);
		}
		U.icon (f.ico.c_str (), p.x, p.y, sz);
	}
	P.flies.erase (std::remove_if (P.flies.begin (), P.flies.end (), [] (const Fly &f) { return f.done; }), P.flies.end ());
	for (auto &q : P.pops) {
		float a = (float) (P.t - q.t) / 1.4f;
		if (a > 1) continue;
		if (!q.ico.empty ()) U.icon (q.ico.c_str (), q.p.x - U.width (q.s, 19 * q.size, TITLE) / 2 - 15 * q.size, q.p.y - 46 * a - 7 * q.size, 32 * q.size, 0, std::min (1.0f, (1 - a) * 3));
		U.text (q.p.x, q.p.y - 46 * a, 19 * q.size * std::max (0.2f, U.pop (a * 0.8f)), q.s, q.col, CENTER, TITLE, std::min (1.0f, (1 - a) * 3), C_NIGHT, 2.6f);
	}
	P.pops.erase (std::remove_if (P.pops.begin (), P.pops.end (), [] (const Pop &q) { return P.t - q.t > 1.4; }), P.pops.end ());
	for (auto &c : P.conf) {
		c.v.y += 760 * dt, c.v = c.v * (1 - 1.1f * dt), c.p = c.p + c.v * dt, c.life -= dt, c.a += dt * 7;
		float s = sinf (c.a) * c.s;
		U.line (c.p.x - s, c.p.y - c.s * .4f, c.p.x + s, c.p.y + c.s * .4f, c.s * 0.9f, c.col, std::min (1.0f, c.life * 2));
	}
	P.conf.erase (std::remove_if (P.conf.begin (), P.conf.end (), [] (const Conf &c) { return c.life <= 0 || c.p.y > U.h + 30; }), P.conf.end ());
	P.overUi = U.over || P.modal () || P.screen == 0;
	if (U.click) sfx (U.click), U.click = nullptr;
	if (P.photo) U.tip.clear ();
	U.end (fbo);
	P.enter = false;
	// les annonces en attente, une à la fois
	if (P.screen == 1 && A.night && P.panel == PN_NONE && std::none_of (P.queue.begin (), P.queue.end (), [] (const Wait &q) { return q.panel == PN_DAY; })) P.queue.insert (P.queue.begin (), { PN_DAY, 0, 0, "" });	// (la nuit ne finit que par son bilan)
	if (P.screen == 1 && P.panel == PN_NONE && !P.queue.empty () && P.mode == M_SELECT && P.t - P.panelT > 0.5 && P.flies.size () < 3) {
		Wait q = P.queue.front ();
		P.queue.erase (P.queue.begin ());
		if (q.panel == PN_DILEMMA && A.dil < 0) return;
		P.open (q.panel), P.arg = q.a, P.arg2 = q.b, P.args = q.s;
		if (q.panel == PN_LEVEL) confetti (140), sfx ("level");
		else if (q.panel == PN_STARUP) confetti (220), sfx ("fanfare");
		else sfx ("open");
	}
	if (P.screen == 1 && P.t - P.saveT > 45) gameSave ();
}

bool gameQuit () { return g_quit; }
void askQuit () { gameSave (), saveOptions (), g_quit = true; }
void askFull () { g_full = !g_full, g_fullAsk = true; }
bool gameFullscreen (bool &on) { on = g_full; bool a = g_fullAsk; g_fullAsk = false; return a; }
std::vector<std::string> &gameSounds () { return g_snd; }
GameMood gameMood ()
{
	int n = 0; bool boss = false; for (const Group &g : A.groups) n += g.st > G_QUEUE && g.st < G_SHOP; for (const Room &q : A.room) boss |= q.def >= 0 && q.D ().fam == FINAL && q.t >= 0;
	return { A.night ? .3f : smooth (16, 21, A.hour ()), P.speed == 0 && P.screen ? 0 : clampf ((float) n / 5 + (boss ? .5f : 0), 0, 1), P.o.sound, P.o.music, P.screen == 0, P.half, A.evNow == EV_BLACKOUT ? 1.0f : 0 };
}

// --- vérification automatique : une partie courte par les mêmes gestes que le joueur ----------------------------------

int gameSelftest (std::string &rep)
{
	int bad = 0;
	auto ok = [&] (bool c, const char *n) { rep += std::string (c ? "ok    " : "ÉCHEC ") + n + "\n"; bad += !c; };
	static Dungeon s; s = A;
	A.fresh ("Essai", 7);
	ok (A.courseN () == 3 && A.money >= 250, "le donjon de départ");
	A.money = 2000; ok (A.install (1, RK_CHEST), "installer une salle");
	ok (!A.install (0, RK_DRAGON), "pas de dragon au niveau 1");
	for (int i = 0; i < 1400; i++) A.tick (.05f);
	ok (A.stat[ST_GROUPS] > 0 && A.stat[ST_FALLS] > 0, "des héros entrent et des squelettes tombent");
	int n = 0; for (int i = 0; i < 1200 && !A.stat[ST_CHORES]; i++) { A.tick (.05f); for (size_t k = 0; k < A.chores.size () && !A.stat[ST_CHORES]; k++) n += A.sweep (A.chores[k].p, .6f); }
	ok (n > 0 && A.stat[ST_CHORES] > 0, "remettre un squelette debout");
	ok (A.swap (0, 1) || A.busy (0) || A.busy (1), "échanger deux salles");
	std::string t = A.save (); static Dungeon k, k2;
	ok (k.load (t) && k2.load (k.save ()) && k.save () == k2.save () && k.money == A.money, "la sauvegarde relue est identique");
	ok (!k.load (t.substr (0, t.size () / 2)), "une sauvegarde tronquée est refusée");
	for (int i = 0; i < 12000 && !A.night; i++) A.tick (.05f);
	ok (A.night && A.hist.size () == 1 && A.groups.empty () && !A.reviews.empty (), "la journée se termine, avec des avis");
	A.nextDay (); ok (A.day == 2 && !A.night, "le lendemain commence");
	bool m = true;
	auto has = [&] (const char *q) { if (q && *q && G.model (q) < 0) m = false, rep += std::string ("      modèle absent : ") + q + "\n"; };
	for (auto &q : ROOMS) { has (q.icon); for (int l = 1; l < 4; l++) { Room r; r.def = (int) (&q - ROOMS), r.level = l; propsOf (r, 0, [&] (const Prop &p) { has (p.m); }); } }
	for (int i = 0; i < NPLACES; i++) { has (PLACES[i].icon); propsOfPlace (i, 0, [&] (const Prop &p) { has (p.m); }); }
	for (auto &q : TYPES) { for (auto x : q.models) has (x); for (auto x : q.item) has (x); }
	for (auto &q : MEDALS) has (q.icon); for (auto &q : PEOPLE) has (q.model); for (auto &q : TRADES) has (q.model); for (auto &q : CITIES) has (q.icon);
	for (int i = 1; i < NEVENTS; i++) has (EVENTS[i].icon); for (int i = 1; i < NFAM; i++) has (FAMS[i].icon); for (auto q : CHORE_ICON) has (q);
	for (auto q : { "h_wrench", "x_crown", "x_arrow", "x_soot", "x_prize", "truemonster", "cart", "bat", "dart", "lampok", "lampbad", "lampbusy", "bigsign" }) has (q);
	ok (m, "chaque salle, accessoire, personnage et icône a son modèle");
	bool c = true; for (auto q : { "idle", "walk", "walk2", "walk3", "run", "ready", "swing", "slash", "cast", "throw", "dance", "bow", "talk", "look", "think", "scared", "sulk", "laugh", "cheer", "triumph", "jump", "hit", "hit2", "block", "ko", "lie", "getup", "flee", "sneak", "pull", "push", "pick", "interact", "ground", "kneel", "wave", "yawn", "oops", "sit", "drink", "use", "hammer", "crank", "fall0", "fall1", "fall2", "pile0", "pile1", "pile2", "rise0", "rise1", "rise2", "dr_idle", "dr_roar", "dr_fire", "dr_hit", "dr_fall", "dr_dead", "dr_rise" }) if (G.clip (q) < 0) c = false, rep += std::string ("      geste absent : ") + q + "\n";
	ok (c, "chaque geste a son animation");
	A = s;
	W.reset ();
	return bad;
}

}
