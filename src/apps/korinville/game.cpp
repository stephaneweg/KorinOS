// game.cpp -- Korinville : la partie. Caméra, outils, écran de jeu, bulles, effets, tutoriel (game.h) ; les panneaux
// sont dans panels.cpp.
#include "play.h"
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
City C;
static GameHost H;
static std::vector<std::string> g_snd;
static bool g_quit, g_full, g_fullAsk;
static std::map<std::string, std::string> g_dict;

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

std::string slotPath (int i) { return H.saves + "/city" + std::to_string (i + 1) + ".txt"; }

void applyQuality ()
{
	Quality q;
	switch (H.quality >= 0 ? H.quality : P.o.quality) {
	case 0: q.msaa = 1, q.shadow = 1024, q.bloom = false, q.scale = 0.7f, L.density = 0.5f; break;
	case 1: q.msaa = 2, q.shadow = 1536, q.bloom = true, q.scale = 0.85f, L.density = 0.8f; break;
	case 2: q.msaa = 4, q.shadow = 2048, q.bloom = true, q.scale = 1, L.density = 1; break;
	default: q.msaa = 4, q.shadow = 4096, q.bloom = true, q.scale = 1.4f, L.density = 1.3f; break;
	}
	if (H.soft && P.o.quality == 0) q.shadow = 512, q.scale = 0.45f, L.density = 0.3f;	// (le processeur dessine)
	G.setQuality (q);
	C.dirtyMap = true;
}

void saveOptions ()
{
	writeAll (H.saves + "/options.txt", fmt ("quality %d\nsound %d\nmusic %d\nui %d\nday %d\nslot %d\n", P.o.quality, P.o.sound, P.o.music, P.o.ui, P.o.day, P.slot));
}
static void loadOptions ()
{
	std::string s = readAll (H.saves + "/options.txt");
	auto get = [&] (const char *k, int d, int lo, int hi) { size_t p = s.find (std::string (k) + " "); if (p == std::string::npos) return d; int v = atoi (s.c_str () + p + strlen (k) + 1); return std::clamp (v, lo, hi); };
	P.o.quality = get ("quality", H.soft ? 0 : H.modest ? 1 : 2, 0, 3), P.o.sound = get ("sound", 7, 0, 10), P.o.music = get ("music", 5, 0, 10), P.o.ui = get ("ui", 1, 0, 2), P.o.day = get ("day", 0, 0, 2), P.slot = get ("slot", -1, -1, 2);
}

double realNow () { return H.unixTime > 1.7e9 ? H.unixTime + P.t : 0; }

SlotInfo slotInfo (int i)
{
	SlotInfo r;
	std::string s = readAll (slotPath (i));
	City c;
	if (s.empty ()) return r;
	r.used = true;
	if (!c.load (s)) { r.bad = true; return r; }
	r.name = c.name, r.level = c.level, r.pop = c.popul, r.played = c.played, r.rank = c.rank;
	return r;
}

void gameSave ()
{
	if (P.screen != 1 || P.slot < 0 || P.demo) return;
	C.realAt = realNow ();
	bool ok = writeAll (slotPath (P.slot), C.save ());
	if (!ok) toast (tr ("La partie n'a pas pu être enregistrée."), "i_cross");
	saveOptions ();
	P.saveT = P.t;
}

static void enter ()
{
	P.screen = 1, P.demo = false, P.mode = M_SELECT, P.panel = PN_NONE, P.sel = -1, P.queue.clear (), P.flies.clear (), P.pops.clear (), P.toasts.clear ();
	P.at = P.want = { 33, 0, 36 }, P.half = 12, P.wantHalf = 7.6f, P.quarter = 0, P.yaw = PI / 4;
	P.shown[0] = (float) C.coins, P.shownInit = false;
	L.hidden = L.hover = -1, L.landMode = false;
	L.reset (C);
	P.saveT = P.t;
	saveOptions ();
}

void startNew (int slot, const std::string &name)
{
	P.slot = slot;
	uint32_t seed = (uint32_t) (P.t * 1000) * 2654435761u ^ (uint32_t) (int64_t) H.unixTime;
	C.fresh (name.empty () ? "Korinville" : name, seed % 100000 + 1);
	L.day = 0.33f;
	enter ();
	gameSave ();
	P.queue.push_back ({ PN_WELCOME, 0, 0 });
}

bool startLoad (int slot)
{
	std::string s = readAll (slotPath (slot));
	City c;
	if (!c.load (s)) return false;
	C = c, P.slot = slot;
	double now = realNow (), away = c.realAt > 0 && now > c.realAt ? now - c.realAt : 0;
	int coinsReady = 0;
	if (away > 30) C.offline (away);
	enter ();
	for (auto &q : C.b) if (q.def >= 0) coinsReady += q.st == READY;
	C.ev.clear ();
	int today = (int) (now / 86400);
	if (now > 0 && C.dailyReady (today) && C.level >= 2) P.queue.push_back ({ PN_DAILY, today, 0 });
	if (away > 600 && coinsReady) toast (fmt (tr ("Bon retour ! %d récoltes vous attendent."), coinsReady), "i_smile");
	return true;
}

void toTitle ()
{
	gameSave ();
	P.screen = 0, P.panel = PN_NONE, P.mode = M_SELECT, P.demo = true, P.half = P.wantHalf = 9;
	P.queue.clear (), P.flies.clear (), P.toasts.clear (), P.pops.clear ();
	std::string s = readAll (H.data + "/demo.txt");
	if (!C.load (s)) C.fresh ("Korinville", 3);
	C.ev.clear ();
	P.at = P.want = { 35, 0, 36 }, P.yaw = PI / 4, P.quarter = 0;
	L.landMode = false, L.hidden = L.hover = -1;
	L.reset (C);
	L.day = 0.36f;
}

// --- petits effets ----------------------------------------------------------------------------------------------------

void toast (const std::string &s, const char *ico)
{
	if (s.empty ()) return;
	for (auto &t : P.toasts) if (t.s == s) { t.t = P.t; return; }
	P.toasts.push_back ({ s, ico, P.t });
	if (P.toasts.size () > 3) P.toasts.erase (P.toasts.begin ());
}

static v2 screenOf (v3 p) { if (p.y < 0) return { U.w / 2, U.h / 2 }; v2 q = G.project (p); return { q.x / U.s, q.y / U.s }; }

static void flyTo (const char *ico, v3 from, int hud, int n, const std::string &label, uint32_t col)
{
	v2 a = screenOf ({ from.x, from.y < 0 ? from.y : from.y + 0.8f, from.z });
	n = std::clamp (n, 1, 7);
	for (int i = 0; i < n && P.flies.size () < 160; i++) {
		float h = P.r.f (-1, 1);
		P.flies.push_back ({ ico, a, { h * 46, -70 - P.r.f () * 50 }, hud, P.t + i * 0.045, 0.40f + P.r.f () * 0.15f, 0 });
	}
	if (!label.empty ()) {
		int same = 0;
		for (auto &q : P.pops) same += P.t - q.t < 0.12 && fabsf (q.p.x - a.x) < 40 && fabsf (q.p.y - a.y) < 60;
		P.pops.push_back ({ label, { a.x, a.y - 16 + same * 22.0f }, col, P.t });
	}
}

void confetti (int n)
{
	static const uint32_t K[6] = { 0xffc62e, 0xe5484d, 0x3fb54a, 0x2f86f0, 0x8458e0, 0xff8fc0 };
	for (int i = 0; i < n; i++) { float a = P.r.f (0, 6.28f), v = P.r.f (120, 620); P.conf.push_back ({ { U.w / 2 + cosf (a) * 60, U.h * 0.36f }, { cosf (a) * v, sinf (a) * v * 0.8f - 260 }, K[P.r.i (6)], P.r.f (0, 6), P.r.f (1.6f, 3.0f), P.r.f (5, 10) }); }
}

static void events ()
{
	std::vector<Ev> ev;
	ev.swap (C.ev);
	for (auto &e : ev) switch (e.k) {
	case E_COINS: flyTo ("i_coin", e.p, 0, 2 + (int) log10f ((float) e.n + 1) * 2, "+" + num (e.n), 0xffd84a), sfx ("coin"); break;
	case E_GOODS: flyTo ("i_goods", e.p, 1, 1 + e.n / 30, "+" + num (e.n), 0xffb46a), sfx ("pop"); break;
	case E_XP: flyTo ("i_star", e.p, 6, 1 + e.n / 12, fmt ("+%d xp", e.n), 0xa8dcff); break;
	case E_ENERGY: flyTo ("i_energy", e.p, 2, 1 + e.n / 8, fmt ("+%d", e.n), 0xfff08a); break;
	case E_GEMS: flyTo ("i_gem", e.p, 4, e.n, fmt ("+%d", e.n), 0x8af0ff), sfx ("gem"); break;
	case E_PERMIT: flyTo ("i_permit", e.p, 5, e.n, fmt ("+%d", e.n), 0xffffff), sfx ("gem"); break;
	case E_MAT: flyTo (matIcon (e.a), e.p, 7 + e.a, e.n, fmt ("+%d ", e.n) + matName (e.a), 0xffe0b0), sfx ("pop"); break;
	case E_POP: flyTo ("i_people", e.p, 3, std::min (5, 1 + e.n / 10), fmt ("+%d", e.n), 0xffffff); break;
	case E_ITEM: {
		const CollItem &k = COLLS[e.a / 8].it[e.a % 8];
		flyTo (k.model, e.p, 11, 1, tr (k.name), 0xe0b8ff), sfx ("item");
		if (C.collReady (e.a / 8)) toast (fmt (tr ("Collection complète : %s !"), tr (COLLS[e.a / 8].name)), "i_album");
		break;
	}
	case E_LEVEL: P.queue.push_back ({ PN_LEVEL, e.n, 0 }); break;
	case E_QUEST: P.newQuest = P.t; if (P.t - P.enterT > 2) toast (fmt (tr ("Nouvelle quête : %s"), tr (QUESTS[e.n].title)), PEOPLE[QUESTS[e.n].who].model); break;
	case E_HIT: { const Bld &q = C.b[(size_t) e.a]; L.dust (e.p, q.w () * 0.9f, q.d () * 0.9f), L.burst (e.p + v3 { 0, 0.7f, 0 }, 7, 0x50b8ff, 1.8f, 1, 0.06f), sfx ("hammer"); break; }
	case E_BUILT: L.burst (e.p + v3 { 0, 1.2f, 0 }, 70, 0, 4.2f, 2, 0.06f), sfx (DEFS[e.a].cat == WONDER ? "fanfare" : "built");
		if (DEFS[e.a].cat == WONDER) confetti (160), toast (fmt (tr ("%s : la merveille est achevée !"), tr (DEFS[e.a].name)), "i_wonder");
		break;
	case E_PLACED: L.dust (e.p, e.a >= 0 ? DEFS[e.a].w * 0.9f : 1, e.a >= 0 ? DEFS[e.a].d * 0.9f : 1), sfx ("place"); break;
	case E_SOLD: L.dust (e.p, 1.4f, 1.4f), L.dust (e.p, 0.8f, 0.8f), sfx ("crash"); break;
	case E_CLEARED: L.dust (e.p, 0.7f, 0.7f), L.burst (e.p + v3 { 0, 0.5f, 0 }, 14, e.n >= 7 ? 0xb8a090 : 0x3f9f4f, 2.2f, 2, 0.05f), sfx (e.n >= 7 ? "rock" : "chop"); break;
	case E_SUPPLY: if (e.n) P.pops.push_back ({ fmt ("-%d", e.n), screenOf (e.p + v3 { 0, 0.8f, 0 }), 0xffb46a, P.t }); sfx ("supply"); break;
	case E_PLANT: P.pops.push_back ({ fmt ("-%d", e.n), screenOf (e.p), 0xffd84a, P.t }), L.dust (e.p, 1.6f, 1.6f), sfx ("plant"); break;
	case E_UPGRADE: L.burst (e.p + v3 { 0, 1.2f, 0 }, 60, 0x40d8ff, 3.6f, 1, 0.09f), sfx ("fanfare"); break;
	case E_COMBO: P.pops.push_back ({ fmt (tr ("Série ×%d !"), e.n), screenOf (e.p + v3 { 0, 1.5f, 0 }), 0xff8fd0, P.t, 1.5f }), sfx ("combo"); break;
	case E_MEDAL: P.queue.push_back ({ PN_MEDAL, e.n, e.a }); break;
	case E_RANK: P.queue.push_back ({ PN_RANK, e.n, 0 }); break;
	case E_EXPAND: C.dirtyMap = true, confetti (40), sfx ("fanfare"); break;
	case E_TRIP: sfx (e.a ? "ship" : "train"); break;
	case E_TRIPBACK: toast (tr (e.a ? "Le bateau est de retour : touchez le port." : "Le train est de retour : touchez la gare."), e.a ? "i_ship" : "i_train"), sfx (e.a ? "ship" : "train"); break;
	case E_NO: sfx ("no"); break;
	}
}

// --- viser ------------------------------------------------------------------------------------------------------------

static bool rayBox (v3 o, v3 d, v3 lo, v3 hi, float &t)
{
	float a = -1e9f, b = 1e9f;
	const float *O = &o.x, *D = &d.x, *l = &lo.x, *h = &hi.x;
	for (int i = 0; i < 3; i++) {
		if (fabsf (D[i]) < 1e-6f) { if (O[i] < l[i] || O[i] > h[i]) return false; continue; }
		float p = (l[i] - O[i]) / D[i], q = (h[i] - O[i]) / D[i];
		if (p > q) std::swap (p, q);
		a = std::max (a, p), b = std::min (b, q);
	}
	t = a;
	return a <= b;
}

static float heightOf (const Bld &q)
{
	static std::vector<float> h;
	if (h.empty ()) for (int i = 0; i < NDEFS; i++) { int m = G.model (DEFS[i].id); h.push_back (m >= 0 ? G.models[(size_t) m].hi.y : 0.1f); }
	return q.done () ? h[(size_t) q.def] : 0.6f;
}
float buildingTop (const Bld &q) { return heightOf (q); }

static void pick ()	// ce qui est sous la souris : P.hb (bâtiment), P.hx, P.hz (case)
{
	v3 g = G.ground (U.mx * U.s, U.my * U.s);
	P.gx = g.x, P.gz = g.z;
	P.hx = (int) floorf (g.x), P.hz = (int) floorf (g.z), P.hb = -1, P.hwild = false;
	if (U.over || P.screen != 1) return;
	v3 d { cosf (G.view.pitch) * sinf (G.view.yaw), sinf (G.view.pitch), cosf (G.view.pitch) * cosf (G.view.yaw) };	// vers la caméra
	float best = -1e9f, t;
	bool flat = P.mode == M_ROAD || P.mode == M_BUILD || P.mode == M_LAND || (P.mode == M_MOVE && P.held >= 0);
	for (size_t i = 0; i < C.b.size (); i++) {
		const Bld &q = C.b[i];
		if (q.def < 0) continue;
		float in = q.D ().cat == FIELD ? 0 : 0.12f, h = flat ? 0.01f : q.D ().cat == FIELD ? 0.05f : heightOf (q) * 0.92f;
		if (rayBox (g, d, { q.x + in, 0, q.z + in }, { q.x + q.w () - in, h, q.z + q.d () - in }, t) && t > -1e8f) {
			float tt = 0; rayBox (g, d * -1, { q.x + in, 0, q.z + in }, { q.x + q.w () - in, h, q.z + q.d () - in }, tt);
			if (-tt > best) best = -tt, P.hb = (int) i;
		}
	}
	if (!flat) for (int k = 0; k < 3; k++) {	// un arbre : sa case, ou une des deux derrière la souris
		int x = (int) floorf (g.x + d.x * k * 0.55f / 0.8f), z = (int) floorf (g.z + d.z * k * 0.55f / 0.8f);
		if (C.owned (x, z) && C.wild (x, z)) {
			float tw = k * 0.7f;
			if (P.hb < 0 || tw + 0.5f > best) P.hb = -1, P.hx = x, P.hz = z, P.hwild = true;
			break;
		}
	}
}

// --- outils -----------------------------------------------------------------------------------------------------------

void setMode (int m)
{
	P.mode = m, P.held = -1, L.hidden = -1, P.roadOn = false;
	bool land = m == M_LAND;
	if (L.landMode != land) L.landMode = land, L.hoverPlot = -1, C.dirtyMap = true;
	if (m != M_SELECT) P.sel = -1, P.panel = PN_NONE;
}
void setBuild (int def) { setMode (M_BUILD), P.def = def, P.variant = P.r.i (8), P.rotLock = false; if (def == 0) setMode (M_ROAD); }

static void fail () { if (!C.why.empty ()) toast (C.why, "i_cross"); }

static void clickBuilding (int i)
{
	Bld &q = C.b[(size_t) i];
	const Def &d = q.D ();
	if (!strcmp (d.id, "station") || !strcmp (d.id, "harbor")) {
		bool s = d.id[0] == 'h';
		if ((s ? C.ship : C.train).back ()) C.tripCollect (s); else P.open (s ? PN_SHIP : PN_TRAIN), sfx ("open");
		return;
	}
	if (d.cat == FIELD && q.st == IDLE) { P.crop = q.crop >= 0 ? q.crop : 0, P.open (PN_CROPS), sfx ("open"); return; }
	if (q.st == SITE || q.st == READY || (q.st == IDLE && (d.cat == SHOP || d.cat == FACTORY) && q.road)) { if (!C.act (i)) { fail (); if (C.energy <= 0 && !C.relax) P.open (PN_ENERGY); } return; }
	P.sel = i, sfx ("open");
}

static bool sweepable (int i) { if (i < 0) return false; const Bld &q = C.b[(size_t) i]; return q.st == READY || (P.mode == M_PLANT && q.st == IDLE && q.D ().cat == FIELD); }

static void placeXZ (int def, int rot, int &x, int &z)
{
	const Def &d = DEFS[def];
	int w = rot & 1 ? d.d : d.w, h = rot & 1 ? d.w : d.d;
	x = (int) floorf (P.gx - w * 0.5f + 0.5f), z = (int) floorf (P.gz - h * 0.5f + 0.5f);
}
static int autoRot (int def, int rot)
{
	if (P.rotLock) return rot;
	int x, z;
	placeXZ (def, 0, x, z);
	int r = C.bestRot (def, x, z);
	if (r < 0) return rot;
	return r;
}

static std::vector<std::pair<int, int>> roadPath ()	// en L, le grand côté d'abord
{
	std::vector<std::pair<int, int>> v;
	int x = P.rx, z = P.rz, dx = P.hx - x, dz = P.hz - z;
	bool h = abs (dx) >= abs (dz);
	auto run = [&] (bool ax) { int n = ax ? dx : dz, s = n > 0 ? 1 : -1; for (int i = 0; i < abs (n) && v.size () < 60; i++) { if (ax) x += s; else z += s; v.push_back ({ x, z }); } };
	v.push_back ({ x, z }), run (h), run (!h);
	return v;
}

static void release (bool click)	// le bouton gauche se relève sur la ville
{
	if (P.mode == M_ROAD && P.roadOn) {
		int n = 0; bool bad = false;
		for (auto &c : roadPath ()) if (!C.isRoad (c.first, c.second)) { if (C.place (0, c.first, c.second, 0) >= 0) n++; else bad = true; }
		if (bad && !n) fail ();
		P.roadOn = false;
		return;
	}
	if (!click) return;
	switch (P.mode) {
	case M_SELECT:
		if (L.balloonOn) {
			v2 b = screenOf (L.balloon + v3 { 0, 0.6f, 0 });
			if (hypotf (b.x - U.mx, b.y - U.my) < 46 * std::max (0.6f, 8 / P.half)) { L.balloonOn = false, C.balloonAt = C.clock + 150 + P.r.i (110); C.balloonGift (L.balloon); L.burst (L.balloon, 40, 0, 3, 2, 0.07f), sfx ("item"); return; }
		}
		if (P.hb >= 0) { P.sel = -1; clickBuilding (P.hb); }
		else if (P.hwild) { if (!C.clear (P.hx, P.hz)) fail (); }
		else P.sel = -1;
		break;
	case M_BUILD: {
		int r = autoRot (P.def, P.rot), x, z;
		placeXZ (P.def, r, x, z);
		int i = C.place (P.def, x, z, r, P.variant);
		if (i < 0) { fail (); break; }
		P.rot = r, P.variant = P.r.i (8);
		int c = DEFS[P.def].cat;
		if ((c != DECOR && c != FIELD) || !C.afford (P.def)) setMode (M_SELECT);
		break;
	}
	case M_MOVE:
		if (P.held < 0) { if (P.hb >= 0) { const Bld &q = C.b[(size_t) P.hb]; if (q.D ().cat == FIXED && strcmp (q.D ().id, "civ_townhall")) toast (tr ("Ce bâtiment ne se déplace pas."), "i_cross"); else P.held = P.hb, L.hidden = P.held, P.rot = q.rot, P.rotLock = false, sfx ("open"); } }
		else {
			int x, z, r = autoRot (C.b[(size_t) P.held].def, P.rot);
			placeXZ (C.b[(size_t) P.held].def, r, x, z);
			if (C.move (P.held, x, z, r)) { P.held = -1, L.hidden = -1; if (P.moveOnce) P.moveOnce = false, setMode (M_SELECT); } else fail (), sfx ("no");
		}
		break;
	case M_SELL:
		if (P.hb >= 0) { if (C.b[(size_t) P.hb].D ().cat == FIXED) toast (tr ("Ce bâtiment appartient à la ville."), "i_cross"); else if (C.b[(size_t) P.hb].D ().cat == DECOR || C.b[(size_t) P.hb].D ().cat == FIELD) C.sell (P.hb); else P.confirm = P.hb, P.open (PN_CONFIRM); }
		else if (P.hwild) { if (!C.clear (P.hx, P.hz)) fail (); }
		else if (C.isRoad (P.hx, P.hz)) { if (!C.unroad (P.hx, P.hz)) fail (); }
		break;
	case M_LAND: {
		int px = (int) floorf (P.gx / PLOT), pz = (int) floorf (P.gz / PLOT);
		if (C.plotForSale (px, pz)) { if (!C.buyPlot (px, pz)) fail (), sfx ("no"); L.hoverPlot = -1; }
		break;
	}
	default: break;
	}
}

static void sweep ()	// passer la souris, bouton tenu, sur ce qui est prêt
{
	if (P.hb < 0 || P.hb == P.swept) return;
	if (!sweepable (P.hb)) return;
	P.swept = P.hb;
	bool plant = C.b[(size_t) P.hb].st == IDLE;
	if (!(plant ? C.plant (P.hb, P.crop) : C.act (P.hb))) { fail (); P.sweeping = false; if (C.energy <= 0 && !C.relax && !plant) P.open (PN_ENERGY); }
}

// --- entrées ----------------------------------------------------------------------------------------------------------

static float g_px, g_py, g_dx, g_dy;	// en pixels : appui, dernier point
static bool g_rdown, g_moved;
static bool g_keys[512];

void gameMouse (float x, float y) { P.mpx = x, P.mpy = y; }
void gameButton (int b, bool d)
{
	if (b == 0) { if (d) U.pressed = true; else U.released = true; U.down = d; if (d) g_px = g_dx = P.mpx, g_py = g_dy = P.mpy, g_moved = false, P.pressT = P.t; }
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
		else if (ch >= 32 && ch != 127 && U.width (P.input, 20) < 250) {
			if (ch < 0x80) P.input += (char) ch;
			else if (ch < 0x800) P.input += (char) (0xC0 | ch >> 6), P.input += (char) (0x80 | (ch & 63));
		}
		return;
	}
	if (k == K_F9 || k == K_F11) { g_full = !g_full, g_fullAsk = true; return; }
	if (P.screen != 1) return;
	if (k == K_ESC) {
		if (P.panel != PN_NONE) P.close ();
		else if (P.sel >= 0) P.sel = -1;
		else if (P.mode != M_SELECT) setMode (M_SELECT);
		else P.open (PN_MENU);
		return;
	}
	if (k == K_F1) { P.open (PN_HELP); return; }
	int c = ch >= 'A' && ch <= 'Z' ? (int) ch + 32 : (int) ch;
	if (P.panel != PN_NONE && P.panel != PN_CROPS) { if (k == K_ENTER) P.enter = true; return; }
	switch (c) {
	case 'r': P.rot = (P.rot + 1) & 3, P.rotLock = true, sfx ("click"); break;
	case 'e': P.quarter++, sfx ("turn"); break;
	case 'a': P.quarter--, sfx ("turn"); break;
	case 'b': P.open (PN_SHOP), sfx ("open"); break;
	case 't': setMode (M_ROAD); break;
	case 'm': setMode (M_MOVE); break;
	case 'x': setMode (M_SELL); break;
	case 'l': setMode (M_LAND); break;
	case 'c': P.open (PN_ORDERS); break;
	case 'o': P.open (PN_ALBUM); break;
	case 'p': P.photo = !P.photo; break;
	case '+': P.wantHalf /= 1.25f; break;
	case '-': P.wantHalf *= 1.25f; break;
	case ' ': P.want = { 33, 0, 36 }; break;
	default: break;
	}
}

static void camera (float dt)
{
	const float LO = 3.2f, HI = P.o.quality ? 19 : 14;
	auto pan = [&] (float px, float py) { v3 a = G.ground (g_dx, g_dy), b = G.ground (px, py); P.want = P.want + (a - b); P.at = P.at + (a - b); };
	bool free_ = P.screen == 1 && !P.modal ();
	if ((U.down || g_rdown) && hypotf (P.mpx - g_px, P.mpy - g_py) > 7 * U.s) g_moved = true;
	if (free_ && g_moved && !P.uiPress && ((U.down && !P.roadOn && !P.sweeping) || g_rdown)) pan (P.mpx, P.mpy);
	g_dx = P.mpx, g_dy = P.mpy;
	if (free_ && U.wheel != 0 && !P.overUi) {
		float h0 = P.wantHalf;
		P.wantHalf = clampf (P.wantHalf * powf (0.86f, U.wheel), LO, HI);
		v3 g = G.ground (P.mpx, P.mpy);
		float k = 1 - P.wantHalf / h0;
		P.want = P.want + (v3 { g.x, 0, g.z } - P.want) * k;
		U.wheel = 0;
	}
	float v = P.half * 1.5f * dt, r = 0, u = 0;
	if (free_ && !P.typing) r = (g_keys[K_RIGHT] ? 1.0f : 0) - (g_keys[K_LEFT] ? 1.0f : 0), u = (g_keys[K_UP] ? 1.0f : 0) - (g_keys[K_DOWN] ? 1.0f : 0);
	v3 R { cosf (P.yaw), 0, -sinf (P.yaw) }, F { -sinf (P.yaw), 0, -cosf (P.yaw) };
	P.want = P.want + R * (r * v) + F * (u * v * 1.4f);
	P.want.x = clampf (P.want.x, 1, MAPW - 3), P.want.z = clampf (P.want.z, 1, MAPH - 1), P.want.y = 0;
	P.wantHalf = clampf (P.wantHalf, LO, HI);
	float k = 1 - expf (-dt * 11);
	P.at = lerp (P.at, P.want, k), P.half = lerp (P.half, P.wantHalf, k);
	P.yaw = lerp (P.yaw, PI / 4 + P.quarter * PI / 2, 1 - expf (-dt * 8));
	P.shake = std::max (0.0f, P.shake - dt);
}

void lookTo (v3 p, float half) { P.want = p, P.want.y = 0; if (half > 0) P.wantHalf = half; }

// --- bulles au-dessus de la ville -------------------------------------------------------------------------------------

static void bubble (v2 p, float r, const char *ico, uint32_t ring, float frac, float phase, bool small = false)
{
	float bob = sinf ((float) P.t * 3 + phase) * r * 0.10f;
	p.y += bob;
	if (!small) {
		U.shadow (p.x - r, p.y - r, r * 2, r * 2, r, 5, 0.28f, 3);
		U.line (p.x - r * .3f, p.y + r * .7f, p.x, p.y + r * 1.32f, r * 0.34f, 0xffffff), U.line (p.x + r * .3f, p.y + r * .7f, p.x, p.y + r * 1.32f, r * 0.34f, 0xffffff);
	}
	U.pie (p.x, p.y, r, 1, 0xffffff);
	U.pie (p.x, p.y, r * 0.9f, 1, 0xe8eef8);
	if (frac >= 0) U.pie (p.x, p.y, r * 0.98f, frac, ring, 1, r * 0.80f); else U.pie (p.x, p.y, r * 0.98f, 1, ring, 1, r * 0.86f);
	U.icon (ico, p.x, p.y, r * 1.5f);
}

static void bubbles ()
{
	if (P.photo) return;
	float r = clampf (17 * 7.5f / P.half, 11, 25);
	for (size_t i = 0; i < C.b.size (); i++) {
		const Bld &q = C.b[i];
		if (q.def < 0 || (int) i == L.hidden || !G.visible (q.mid (), 2)) continue;
		const Def &d = q.D ();
		v3 m = q.mid ();
		m.y = heightOf (q) + 0.25f;
		v2 p = screenOf (m);
		p.y -= r * 1.4f;
		float ph = (float) (q.x * 7 + q.z * 3);
		bool st = !strcmp (d.id, "station"), hb = !strcmp (d.id, "harbor");
		if (st || hb) {
			const TripRun &t = st ? C.train : C.ship;
			if (t.back ()) bubble (p, r * 1.2f, "i_chest", C_GOLD, -1, ph);
			else if (t.id < 0 && C.level >= (st ? TRAINS[0].level : SHIPS[0].level)) bubble (p, r, st ? "i_train" : "i_ship", C_BLUE, -1, ph);
			continue;
		}
		if (q.st == SITE) bubble (p, r * 1.1f, "i_hammer", C_ORANGE, 1 - (float) q.hits / std::max (1, (int) d.hits), ph);
		else if (q.st == WAIT) bubble (p, r * 1.15f, "i_brick", C_PURPLE, (q.stage) / 3.0f, ph);
		else if (!q.road && d.cat != DECOR && d.cat != FIELD && d.cat != STORE) bubble (p, r, "i_road", C_RED, -1, ph);
		else if (q.st == READY) {
			if (d.cat == FIELD) { v2 c = screenOf ({ q.mid ().x, 0.35f, q.mid ().z }); bubble ({ c.x, c.y - r }, r * 0.95f, "i_goods", C_GREEN, -1, ph); }
			else bubble (p, r, d.cat == FACTORY ? matIcon (d.out) : "i_coin", C_GOLD, -1, ph);
		} else if (q.st == IDLE && (d.cat == SHOP || d.cat == FACTORY)) bubble (p, r, "i_goods", C.goods >= d.goods ? C_BLUE : C_GREY, -1, ph);
	}
	// un nom et une jauge sous la souris
	if (P.hb >= 0 && !U.over && P.mode == M_SELECT && P.panel == PN_NONE && P.sel < 0) {
		const Bld &q = C.b[(size_t) P.hb];
		const Def &d = q.D ();
		std::string n = tr (d.name);
		if (d.cat == FIELD && q.st != IDLE && q.crop >= 0) n = tr (CROPS[q.crop].name);
		if (q.st == RUN && d.cat != DECOR && d.cat != STORE) n += "\n" + dur (q.t1 - C.clock);
		else if (q.st == SITE) n += "\n" + fmt (tr ("Encore %d coups de marteau"), q.hits);
		else if (q.st == IDLE && (d.cat == SHOP || d.cat == FACTORY)) n += "\n" + fmt (tr ("Attend %d marchandises"), d.goods);
		else if (q.st == IDLE && d.cat == FIELD) n += std::string ("\n") + tr ("À semer");
		U.tip = n;
	}
}

// --- dessiner l'outil en main -----------------------------------------------------------------------------------------

static v4 g_cur, g_curCol;
static bool g_curOk;

static void toolGhost ()
{
	g_cur = {}, g_curCol = {};
	P.toolCost = P.toolWild = 0;
	if (P.screen != 1 || U.over) return;
	if (P.mode == M_BUILD || (P.mode == M_MOVE && P.held >= 0)) {
		bool mv = P.mode == M_MOVE;
		int def = mv ? C.b[(size_t) P.held].def : P.def, r = autoRot (def, P.rot), x, z;
		const Def &d = DEFS[def];
		placeXZ (def, r, x, z);
		int w = r & 1 ? d.d : d.w, h = r & 1 ? d.w : d.d;
		bool ok = C.canPlace (def, x, z, r, mv ? P.held : -1);
		bool need = d.cat == HOUSE || d.cat == SHOP || d.cat == FACTORY || d.cat == CIVIC;
		bool road = !need || C.bestRot (def, x, z) >= 0;
		g_curOk = ok;
		g_cur = { (float) x, (float) z, (float) (x + w), (float) (z + h) };
		g_curCol = !ok ? v4 { 0.95f, 0.22f, 0.18f, 0.75f } : road ? v4 { 0.35f, 0.92f, 0.35f, 0.65f } : v4 { 1.0f, 0.72f, 0.2f, 0.7f };
		Inst i = inst ({ x + w * 0.5f, 0.03f, z + h * 0.5f }, r * PI / 2, 1, 0, mv ? C.b[(size_t) P.held].variant : P.variant);
		if (!ok) i.tint[0] = 255, i.tint[1] = 60, i.tint[2] = 50, i.tint[3] = 120;
		if (d.cat != FIELD) G.ghost (G.model (d.id), i);
		P.ghostRoad = road, P.toolWild = ok ? C.wildIn (def, x, z, r) : 0;
	} else if (P.mode == M_ROAD) {
		int x0 = P.hx, z0 = P.hz, x1 = x0, z1 = z0;
		if (P.roadOn) {
			auto v = roadPath ();
			int n = 0;
			for (auto &c : v) {
				if (C.isRoad (c.first, c.second)) continue;
				bool ok = C.canPlace (0, c.first, c.second, 0);
				n += ok;
				Inst i = inst ({ c.first + .5f, 0.02f, c.second + .5f }, 0, 1);
				if (!ok) i.tint[0] = 255, i.tint[1] = 40, i.tint[2] = 40, i.tint[3] = 200;
				G.ghost (G.model ("i_road"), i);
			}
			P.toolCost = n * DEFS[0].cost;
		}
		bool ok = C.isRoad (x0, z0) || C.canPlace (0, x0, z0, 0);
		g_cur = { (float) x0, (float) z0, (float) x1 + 1, (float) z1 + 1 }, g_curCol = ok ? v4 { .35f, .92f, .35f, .7f } : v4 { .95f, .22f, .18f, .75f };
	} else if (P.mode == M_SELL || P.mode == M_SELECT || P.mode == M_PLANT || P.mode == M_MOVE) {
		v4 c = P.mode == M_SELL ? v4 { .98f, .30f, .22f, .6f } : v4 { 1, 1, 1, .38f };
		if (P.hb >= 0) { const Bld &q = C.b[(size_t) P.hb]; g_cur = { (float) q.x, (float) q.z, (float) q.x + q.w (), (float) q.z + q.d () }, g_curCol = c; }
		else if (P.hwild || (P.mode == M_SELL && C.isRoad (P.hx, P.hz) && C.owned (P.hx, P.hz))) g_cur = { (float) P.hx, (float) P.hz, P.hx + 1.0f, P.hz + 1.0f }, g_curCol = c;
	}
	if (P.mode == M_LAND) {
		int px = (int) floorf (P.gx / PLOT), pz = (int) floorf (P.gz / PLOT), h = C.plotForSale (px, pz) ? pz * PW + px : -1;
		if (h != L.hoverPlot) L.hoverPlot = h, C.dirtyMap = true;
	}
}

// --- une image --------------------------------------------------------------------------------------------------------

bool Play::modal () const { return panel != PN_NONE && panel != PN_CROPS; }
void Play::open (int p) { panel = p, panelT = t, sel = -1; if (p != PN_CROPS && mode != M_SELECT) setMode (M_SELECT); }
void Play::close () { panel = PN_NONE, enter = false, typing = false, sfx ("close"); if (mode == M_PLANT) setMode (M_SELECT); }

bool gameInit (const GameHost &h, std::string &err)
{
	H = h;
	mkdir (H.saves.c_str (), 0755);
	if (!H.tr) loadLang (H.data, H.lang);
	std::string pak = readAll (H.data + "/city.pak"), font = readAll (H.data + "/font.bin");
	if (pak.empty ()) { err = tr ("Le fichier des modèles (city.pak) manque."); return false; }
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
	if (P.screen == 0) P.want = { 34 + 6 * sinf ((float) t * 0.04f), 0, 36 + 5 * cosf ((float) t * 0.031f) }, P.wantHalf = 7.5f, P.at = P.want;
	if (U.pressed) P.uiPress = P.overUi;
	camera (dt);
	if (!P.paused) C.tick (dt);
	for (Bld &q : C.b) if (q.pop > 0) q.pop = std::max (0.0f, q.pop - dt * 1.7f);
	L.dayMode = P.o.day;
	View v;
	v.at = P.at, v.half = P.half, v.yaw = P.yaw, v.w = w, v.h = h;
	if (P.screen == 0 && P.half < 7) v.half = 7.5f;
	L.update (C, dt, (float) t, v);

	U.over = P.overUi && P.screen == 1;
	G.thumbBudget = H.soft ? 1 : 5;
	G.begin (v, L.light ((float) t, P.yaw));
	pick ();
	L.hover = P.mode == M_SELECT || P.mode == M_SELL || P.mode == M_MOVE ? P.hb : -1;
	toolGhost ();
	if (P.screen == 1 && !P.overUi && !P.modal ()) {
		if (U.pressed) {
			P.swept = -1;
			if (P.mode == M_ROAD) P.roadOn = true, P.rx = P.hx, P.rz = P.hz;
			P.sweeping = (P.mode == M_SELECT || P.mode == M_PLANT) && sweepable (P.hb);
			if (P.sweeping) sweep ();
		} else if (U.down && P.sweeping) sweep ();
		if (U.down && !g_moved && P.mode == M_SELECT && !P.sweeping && P.hb >= 0 && P.t - P.pressT > 0.55 && !P.uiPress && P.sel != P.hb) P.sel = P.hb, P.longDone = true, sfx ("open");	// appui long : la fiche
	}
	if (U.released) {
		if (P.screen == 1 && !P.uiPress && !P.modal () && !P.sweeping && !P.longDone) release (!g_moved && !P.overUi);
		else if (P.mode == M_PLANT && P.sweeping && !std::any_of (C.b.begin (), C.b.end (), [] (const Bld &q) { return q.def >= 0 && q.D ().cat == FIELD && q.st == IDLE; })) setMode (M_SELECT);
		P.sweeping = false, P.roadOn = false, P.longDone = false;
	}
	if (P.rclick) {
		P.rclick = false;
		if (P.screen == 1) { if (P.panel != PN_NONE) P.close (); else if (P.mode != M_SELECT) setMode (M_SELECT); else if (!P.overUi) P.sel = P.hb; }
	}
	L.draw (C, (float) t);
	int grid = P.screen == 1 && (P.mode == M_BUILD || P.mode == M_ROAD || (P.mode == M_MOVE && P.held >= 0));
	if (H.flat) glBindFramebuffer (GL_FRAMEBUFFER, (GLuint) fbo), glClearColor (0.3f, 0.5f, 0.3f, 1), glClear (GL_COLOR_BUFFER_BIT); else G.render (fbo, grid, g_cur, g_curCol);

	events ();
	U.over = false;
	if (P.screen == 1) bubbles (), hud ();
	panels ();
	// ce qui vole, les confettis
	for (auto &f : P.flies) {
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
		U.icon (f.ico, p.x, p.y, sz);
	}
	P.flies.erase (std::remove_if (P.flies.begin (), P.flies.end (), [] (const Fly &f) { return f.done; }), P.flies.end ());
	for (auto &q : P.pops) {
		float a = (float) (P.t - q.t) / 1.1f;
		if (a > 1) continue;
		float k = U.pop (a * 0.8f);
		U.text (q.p.x, q.p.y - 46 * a, 19 * q.size * std::max (0.2f, k), q.s, q.col, CENTER, TITLE, std::min (1.0f, (1 - a) * 3), C_NIGHT, 2.6f);
	}
	P.pops.erase (std::remove_if (P.pops.begin (), P.pops.end (), [] (const Pop &q) { return P.t - q.t > 1.1; }), P.pops.end ());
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
	if (P.screen == 1 && P.panel == PN_NONE && !P.queue.empty () && P.mode == M_SELECT && P.t - P.panelT > 0.5 && P.flies.size () < 3) {
		Wait q = P.queue.front ();
		P.queue.erase (P.queue.begin ());
		P.open (q.panel), P.arg = q.a, P.arg2 = q.b;
		if (q.panel == PN_LEVEL) confetti (140), sfx ("level");
		if (q.panel == PN_MEDAL || q.panel == PN_RANK) confetti (90), sfx ("fanfare");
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
	Light l = L.light (0, 0);
	return { l.night, clampf ((float) (L.cars.size () + L.peds.size ()) / 120, 0, 1), P.o.sound, P.o.music, P.screen == 0, P.half, smooth (48, 66, P.at.x) };
}

// --- vérification automatique : une partie courte par les mêmes gestes que le joueur ----------------------------------

int gameSelftest (std::string &rep)
{
	int bad = 0;
	auto ok = [&] (bool c, const char *n) { rep += std::string (c ? "ok    " : "ÉCHEC ") + n + "\n"; bad += !c; };
	City s = C;
	C.fresh ("Essai", 7);
	ok (C.popCap == 40 && C.popul == 8, "la ville de départ");
	int h = defOf ("house1"), x = -1, z = -1, r = 0;
	for (int j = 0; j < MAPH && x < 0; j++) for (int i = 0; i < MAPW; i++) if (C.owned (i, j) && (r = C.bestRot (h, i, j)) >= 0 && C.canPlace (h, i, j, r)) { x = i, z = j; break; }
	ok (x >= 0, "une place au bord d'une route");
	int b = C.place (h, x, z, r);
	ok (b >= 0 && C.b[(size_t) b].st == SITE, "poser une maison");
	while (b >= 0 && C.b[(size_t) b].st == SITE) if (!C.act (b)) break;
	ok (C.b[(size_t) b].st == RUN, "la bâtir au marteau");
	C.tick (61);
	int64_t c0 = C.coins;
	ok (C.act (b) && C.coins > c0, "encaisser le loyer");
	ok (C.act (4) && C.goods > 40, "récolter un champ");
	ok (C.plant (4, 0), "le ressemer");
	std::string t = C.save (); City k;
	ok (k.load (t) && k.save () == t, "la sauvegarde relue est identique");
	ok (!k.load (t.substr (0, t.size () / 2)), "une sauvegarde tronquée est refusée");
	bool m = true;
	for (int i = 0; i < NDEFS; i++) if (i > 1) m &= G.model (DEFS[i].id) >= 0;
	for (int i = 0; i < NCOLLS; i++) for (auto &q : COLLS[i].it) m &= G.model (q.model) >= 0;
	for (int i = 0; i < NMEDALS; i++) m &= G.model (MEDALS[i].icon) >= 0;
	ok (m, "chaque bâtiment, objet et médaille a son modèle");
	C = s;
	L.reset (C);
	return bad;
}

}
