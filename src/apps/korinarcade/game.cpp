// game.cpp -- Korin Arcade : la partie. Caméra, outils, gestes, bulles, effets, sauvegardes (game.h de Korinville) ; le
// tableau de bord et les panneaux sont dans panels.cpp, la salle dans hall.cpp, son image dans world.cpp.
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
static bool g_quit, g_full, g_fullAsk, g_v1;
static std::map<std::string, std::string> g_dict;
static const v3 CENTRE { OX + 13.0f, 0, OZ + 17.0f };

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

std::string slotPath (int i) { return H.saves + "/arcade" + std::to_string (i + 1) + ".txt"; }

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
	static Hall c;
	r.used = true;
	if (!c.load (s)) { r.bad = true; return r; }
	r.name = c.name, r.level = c.level, r.star = c.star, r.day = c.day, r.city = c.city, r.played = c.played;
	return r;
}

void gameSave ()
{
	if (P.screen != 1 || P.slot < 0 || P.demo) return;
	if (g_v1) {	// une partie d'avant la refonte : on garde l'ancien fichier à côté
		std::string o = readAll (slotPath (P.slot)), b = slotPath (P.slot); b.replace (b.size () - 4, 4, ".ka1.txt");
		if (!o.compare (0, 4, "KA1 ") && readAll (b).empty ()) writeAll (b, o);
		g_v1 = false;
	}
	if (!writeAll (slotPath (P.slot), A.save ())) toast (tr ("La partie n'a pas pu être enregistrée."), "i_cross");
	saveOptions ();
	P.saveT = P.t;
}

static void enter ()
{
	P.screen = 1, P.demo = false, P.mode = M_SELECT, P.panel = PN_NONE, P.sel = P.selG = -1, P.queue.clear (), P.flies.clear (), P.pops.clear (), P.toasts.clear ();
	P.at = P.want = CENTRE, P.half = 13, P.wantHalf = A.rooms == 1 ? 6.2f : 8.0f, P.quarter = 0, P.yaw = PI / 4, P.speed = 1, P.shownInit = false;
	W.reset (), W.saleMode = W.low = W.heat = false;
	A.ev.clear ();
	P.saveT = P.enterT = P.t;
	if (A.night) P.queue.push_back ({ PN_DAY, 0, 0, "" });
	saveOptions ();
}

void startNew (int slot, const std::string &name, int city, int bonus, bool help)
{
	P.slot = slot;
	uint32_t seed = (uint32_t) (P.t * 1000) * 2654435761u ^ (uint32_t) (int64_t) H.unixTime;
	A.fresh (name.empty () ? "Korin Arcade" : name, seed % 100000 + 1, city, bonus, help);
	g_v1 = false, enter ();
	gameSave ();
	P.queue.push_back ({ PN_WELCOME, 0, 0, "" });
}

bool startLoad (int slot)
{
	Hall c; std::string s = readAll (slotPath (slot));
	if (!c.load (s)) return false;
	A = c, P.slot = slot, g_v1 = !s.compare (0, 4, "KA1 ");
	enter ();
	return true;
}

void toTitle ()
{
	gameSave ();
	P.screen = 0, P.panel = PN_NONE, P.mode = M_SELECT, P.demo = true, P.half = P.wantHalf = 7;
	P.queue.clear (), P.flies.clear (), P.toasts.clear (), P.pops.clear (), P.bubs.clear (), P.sel = P.selG = -1;
	if (!A.load (readAll (H.data + "/demo.txt"))) A.fresh ("Korin Arcade", 3);
	if (A.night) A.nextDay ();
	A.t = 190, A.ev.clear ();
	P.at = P.want = CENTRE, P.yaw = PI / 4, P.quarter = 0;
	W.reset (), W.saleMode = W.low = W.heat = false;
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
	if (P.pops.size () < 40) P.pops.push_back ({ label, { a.x, a.y - 16 + same * 22.0f }, col, P.t, size });
}

void confetti (int n)
{
	static const uint32_t K[6] = { 0xffc62e, 0xe5484d, 0x3fb54a, 0x2f86f0, 0x8458e0, 0xff8fc0 };
	for (int i = 0; i < n; i++) { float a = P.r.f (0, 6.28f), v = P.r.f (120, 620); P.conf.push_back ({ { U.w / 2 + cosf (a) * 60, U.h * 0.36f }, { cosf (a) * v, sinf (a) * v * 0.8f - 260 }, K[P.r.i (6)], P.r.f (0, 6), P.r.f (1.6f, 3.0f), P.r.f (5, 10) }); }
}

static void events ()
{
	std::vector<Ev> ev;
	ev.swap (A.ev);
	static double lastPlay;
	for (auto &e : ev) {
		v2 a = evAt (e.p);
		bool vis = a.x > -40 && a.y > -40 && a.x < U.w + 40 && a.y < U.h + 40;
		switch (e.k) {
		case E_MONEY: if (e.a) flyTo ("i_coin", a, 0, 2 + (int) (log10f ((float) e.n + 1) * 1.6f), "+" + num (e.n), 0xffd84a), sfx ("coin"); else if (vis) flyTo ("i_coin", a, 0, 1, "+" + num (e.n), 0xffe9a0, .8f); break;
		case E_XP: flyTo ("i_star", a, 2, 1 + (int) e.n / 40, fmt ("+%d xp", (int) e.n), 0xa8dcff); break;
		case E_LEVEL: P.queue.push_back ({ PN_LEVEL, (int) e.n, 0, "" }); break;
		case E_STAR: P.queue.push_back ({ PN_STARUP, e.a, (int) e.n, "" }); break;
		case E_NEWQUEST: if (P.t - P.enterT > 2) toast (fmt (tr ("Nouvelle quête : %s"), tr (QUESTS[e.n].title)), PEOPLE[QUESTS[e.n].who].model); break;
		case E_QUEST: flyTo ("i_coin", { 60, 200 }, 0, 6, "+" + num (e.n), 0xffd84a), sfx ("fanfare"); break;
		case E_MEDAL: toast (fmt (tr ("Médaille : %s (+%s)"), tr (MEDALS[e.a].name), num (e.n).c_str ()), "i_trophy"), sfx ("item"); break;
		case E_BROKEN: if (vis) sfx ("break"); break;
		case E_TAP: W.burst (W.at (e.p, .8f), 9, 0xffd860, 2.2f, 1, .06f), P.shake = .12f, sfx (e.n > 0 ? "tap" : "tap2"); break;
		case E_FIXED: W.burst (W.at (e.p, 1.1f), 26, e.n ? 0x60c8ff : 0x7dff9a, 2.8f, 1, .07f); if (vis) sfx (e.n ? "upgrade" : "fixed"); break;
		case E_PARTS: flyTo ("i_parts", a, 1, 1 + (int) e.n / 2, "+" + num (e.n), 0xc8d4ea), sfx ("pop"); break;
		case E_PLACED: W.dust (W.at (e.p), 1.4f, 1.4f), sfx ("place"); break;
		case E_SOLD: W.dust (W.at (e.p), 1.3f, 1.3f); if (e.n) flyTo ("i_coin", a, 0, 3, "+" + num (e.n), 0xffd84a), sfx ("coin"); else flyTo ("i_box", a, 4, 1, "", 0), sfx ("pop"); break;
		case E_CLEANED: if (e.a) W.burst (W.at (e.p, .1f), 6, 0xc8f0ff, 1.4f, 1, .05f), sfx ("clean"); break;
		case E_SERVED: if (vis && e.a >= 0) flyTo ("", a, 0, 0, "+" + num (e.n), 0xffc48a, .8f); break;
		case E_COMBO: if (e.n > 1) { P.pops.push_back ({ fmt (tr ("Série ×%d !"), (int) e.n), { a.x, a.y - 44 }, 0xff8fd0, P.t, 1.0f + .05f * (float) std::min<int64_t> (e.n, 10) }); sfx ("combo"); } break;
		case E_JACKPOT: W.burst (W.at (e.p, 1.2f), 50, 0xffd040, 3.8f, 1, .09f); if (vis) P.pops.push_back ({ "JACKPOT !", a, 0xffe14a, P.t, 1.5f }), sfx ("jackpot"); break;
		case E_PRIZE: if (vis) W.burst (W.at (e.p, 1), 10, 0, 1.8f, 2, .05f), sfx ("prize"); break;
		case E_HAPPY: break;
		case E_PLAY: if (vis && P.t - lastPlay > .5) lastPlay = P.t, sfx ("insert"); break;
		case E_COIN: if (vis) W.burst (W.at (e.p, 1.2f), 5, 0xffd860, 1.8f, 1, .05f); break;
		case E_CORNER: W.burst (W.at (e.p, .4f), 80, 0, 4, 2, .06f), P.pops.push_back ({ fmt ("%s !", tr (FAMS[e.a].corner)), a, 0xffffff, P.t, 1.7f }), P.lastCorner = P.t, sfx ("fanfare"); break;
		case E_EVENT: if (EVENTS[e.a].launched) confetti (60); sfx (e.a == EV_POWER ? "powerdown" : "event"), toast (fmt ("%s — %s", tr (EVENTS[e.a].name), tr (EVENTS[e.a].text)), EVENTS[e.a].icon); break;
		case E_EVENTEND: P.queue.push_back ({ PN_EVENT, e.a, (int) std::clamp<int64_t> (e.n, -2000000000, 2000000000), e.s }); break;
		case E_BREAKER: sfx (e.n > 0 ? "tap" : "powerup"); break;
		case E_GAME: P.queue.push_back ({ PN_GAME, e.a, 0, "" }); break;
		case E_DILEMMA: P.queue.push_back ({ PN_DILEMMA, 0, 0, "" }); break;
		case E_RESTORED: P.queue.push_back ({ PN_RARE, e.a, 0, "" }); break;
		case E_BUG: if (vis) sfx ("bug"); break;
		case E_CLOSE: toast (tr ("22 h : la salle ferme."), "i_clock"), sfx ("bell"); break;
		case E_NIGHT: P.queue.insert (P.queue.begin (), { PN_DAY, 0, 0, "" }), gameSave (); break;
		case E_WEEK: P.queue.push_back ({ PN_WEEK, (int) e.n, 0, "" }); break;
		case E_MORNING: sfx ("bell"); if (A.weekday () == 0 && A.open (R_SHOP)) toast (tr ("Lundi, jour de marché : trois lots vous attendent à l'atelier."), "van"); break;
		case E_ROOM: confetti (60), W.burst (W.at (e.p, .5f), 90, 0, 5, 2, .07f), sfx ("fanfare"), toast (fmt (tr ("%s est à vous !"), tr (ROOMS[e.a].name)), "i_door"); break;
		case E_LEVELSTAFF: toast (fmt (tr ("%s passe au niveau %d."), e.s.c_str (), (int) e.n), "i_star"), sfx ("item"); break;
		case E_NO: sfx ("no"); break;
		case E_OVER: toast (tr (A.assist ? "La ligne est à sa limite : Gilda s'en occupe." : "La ligne est en surcharge ! Éteignez une machine, vite."), "i_bolt"), sfx ("bug"); break;
		case E_TRIP: sfx ("powerdown"), P.shake = .2f, toast (tr ("Tout a sauté ! Relancez les disjoncteurs."), "i_bolt"); break;
		case E_GRID: W.burst (W.at (e.p, 1), 40, 0x7fd4ff, 3.2f, 1, .07f), sfx ("powerup"), toast (fmt (tr ("Nouvelle ligne : %d kVA."), (int) (e.n / 10)), "i_bolt"); break;
		case E_BILL: if (!A.bills.empty ()) P.queue.push_back ({ PN_MONEY, 0, 0, "" }); break;
		case E_PAID: toast (fmt (tr ("Facture payée : %s."), num (e.n).c_str ()), "i_bill"), sfx ("coin"); break;
		case E_LATE: toast (tr ("Une facture est en retard : 5 % de plus, et les fournisseurs attendent."), "i_bill"), sfx ("no"), P.queue.push_back ({ PN_MONEY, 0, 0, "" }); break;
		case E_DELIVERED: W.dust (W.at (e.p), 1, 1), flyTo (e.a >= 0 ? goodOf (e.a).model : "i_box", a, 5, 0, fmt ("+%d", (int) e.n), 0xffe0a8, .9f); if (vis) sfx ("place"); break;
		case E_OUT: toast (fmt (tr ("Plus de « %s » en stock."), tr (goodOf (e.a).name)), goodOf (e.a).model); break;
		case E_WASTE: toast (fmt (tr ("%d invendus périmés ce matin."), (int) e.n) + (e.a > 0 ? " " + fmt (tr ("L'assurance rend %s."), num (e.a).c_str ()) : ""), "i_broom"); break;
		case E_TELL: P.queue.push_back ({ PN_TELL, e.a, 0, "" }); break;
		default: break;
		}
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
	t = b;	// (la face du côté de la caméra : d va vers elle)
	return a <= b;
}

static bool urgent (const Item &q) { return q.state == 1 || q.state == 2; }

static void pick ()
{
	v3 g = G.ground (U.mx * U.s, U.my * U.s);
	P.gx = g.x - OX, P.gz = g.z - OZ;
	P.hx = (int) floorf (P.gx), P.hz = (int) floorf (P.gz), P.hb = P.hg = -1;
	if (U.over || P.screen != 1) return;
	for (const Bub &b : P.bubs) if (hypotf (b.p.x - U.mx, b.p.y - U.my) < b.r) { P.hb = b.item; return; }
	v3 d { cosf (G.view.pitch) * sinf (G.view.yaw), sinf (G.view.pitch), cosf (G.view.pitch) * cosf (G.view.yaw) };
	float best = -1e9f, t;
	int rug = -1;
	for (size_t i = 0; i < A.items.size (); i++) {
		const Item &q = A.items[i];
		if (q.def < 0 || (int) i == W.hidden) continue;
		const Def &D = q.D ();
		if (D.flags & FL_RUG) { if (P.gx >= q.x && P.gz >= q.z && P.gx < q.x + q.w () && P.gz < q.z + q.d ()) rug = (int) i; continue; }
		v3 lo, hi;
		if (D.flags & FL_WALL) {
			float ry = q.r * PI / 2, fx = -sinf (ry) * .46f, fz = -cosf (ry) * .46f, hx = fabsf (cosf (ry)) * D.w * .46f + .06f, hz = fabsf (sinf (ry)) * D.w * .46f + .06f; v2 m = q.mid ();
			if (sinf (ry) * d.x + cosf (ry) * d.z < 0) continue;	// (sur un mur bas : caché)
			lo = { m.x + fx - hx, .45f, m.y + fz - hz }, hi = { m.x + fx + hx, 1.6f, m.y + fz + hz };
		} else { float in = .08f; lo = { q.x + in, 0, q.z + in }, hi = { q.x + q.w () - in, std::max (.25f, W.top (q) * .92f), q.z + q.d () - in }; }
		lo = lo + v3 { OX, 0, OZ }, hi = hi + v3 { OX, 0, OZ };
		if (rayBox (g, d, lo, hi, t) && t > best) best = t, P.hb = (int) i;
	}
	if (P.hb < 0) P.hb = rug;
	if (P.mode == M_SELECT) {	// un client : tout près de la souris, sauf si une machine attend un geste
		bool busy = P.hb >= 0 && (A.items[(size_t) P.hb].boxN > 0 || urgent (A.items[(size_t) P.hb]) || A.items[(size_t) P.hb].D ().seat == S_COUNTER);
		float bd = clampf (17 * 7 / P.half, 9, 30);
		if (!busy) for (const Guest &q : A.guests) { v2 s = screenOf (W.at (q.p, .5f + q.y)); float l = hypotf (s.x - U.mx, (s.y - U.my) * .8f); if (l < bd) bd = l, P.hg = q.id; }
	}
}

// --- outils -----------------------------------------------------------------------------------------------------------

void setMode (int m)
{
	P.mode = m, P.held = -1, W.hidden = -1;
	if (W.saleMode) W.saleMode = false, W.dirty = true;
	if (m != M_SELECT) { P.sel = P.selG = -1; if (P.panel != PN_SHOP || m == M_MOVE || m == M_SELL) P.panel = PN_NONE; }
}
void setBuild (int def, int from)
{
	setMode (M_BUILD), P.def = def, P.from = from, P.rotLock = false, P.panel = PN_NONE;
	const char *id = DEFS[def].id;
	P.skin = from >= 0 ? A.stock[(size_t) from].skin : !strcmp (id, "claw") ? P.r.i (3) : 0;
}

static void placeXZ (int def, int rot, int &x, int &z)
{
	const Def &d = DEFS[def];
	int w = rot & 1 ? d.d : d.w, h = rot & 1 ? d.w : d.d;
	x = (int) floorf (P.gx - w * .5f + .5f), z = (int) floorf (P.gz - h * .5f + .5f);
}
static int bestRot (int def)	// dos au mur ; un décor mural suit le mur le plus proche de la souris
{
	const Def &d = DEFS[def];
	if (P.rotLock && !(d.flags & FL_WALL)) return P.rot;
	int x, z;
	if (d.flags & FL_WALL) {	// la souris vise le mur lui-même : la case juste devant
		float sy = sinf (P.yaw), cy = cosf (P.yaw); int best = -1; float bd = 9;
		for (int r = 0; r < 4; r++) {
			if (sinf (r * PI / 2) * sy + cosf (r * PI / 2) * cy < 0) continue;
			placeXZ (def, r, x, z);
			if (A.autoRot (def, x, z, r) != r) continue;
			float fx = P.gx - floorf (P.gx), fz = P.gz - floorf (P.gz), l = r == 0 ? fz : r == 1 ? fx : r == 2 ? 1 - fz : 1 - fx;
			if (l < bd) bd = l, best = r;
		}
		return best < 0 ? P.rot : best;
	}
	placeXZ (def, P.rot, x, z);
	int r = A.autoRot (def, x, z, P.rot);
	return r < 0 ? P.rot : r;
}

static bool dry (const Item &q) { return q.shop () ? !A.have (Hall::goodOfItem (q)) && !q.off : q.D ().seat == S_COUNTER && A.menuN () && !A.readyN (); }	// plus rien à vendre

static void click (int i)	// un objet de la salle
{
	Item &q = A.items[(size_t) i];
	if (q.state == 1) { A.tap (i); return; }
	if (q.state == 2) { P.arg = i, P.open (PN_BUG), sfx ("open"); return; }
	if (q.D ().seat == S_COUNTER && A.serve (i)) { sfx ("serve"); return; }
	if (q.boxN > 0 && (q.machine () || q.shop ())) { A.collect (i, true); return; }
	if (dry (q)) { P.open (PN_STOCK), sfx ("open"); return; }
	P.sel = i, P.selG = -1, sfx ("open");
}
static bool sweepable (int i) { return i >= 0 && A.items[(size_t) i].boxN > 0 && !urgent (A.items[(size_t) i]); }
static void sweep ()
{
	if (A.cleanAt ({ P.gx, P.gz }, .55f, true)) return;
	if (P.hb >= 0 && P.hb != P.swept && sweepable (P.hb)) P.swept = P.hb, A.collect (P.hb, true);
}

static void release (bool clicked)	// le bouton gauche se relève sur la salle
{
	if (!clicked) return;
	switch (P.mode) {
	case M_SELECT:
		if (P.panel == PN_SHOP) { if (W.saleMode) { int q = Hall::roomAt (P.hx, P.hz); if (q >= 0 && !A.open (q)) { if (!A.buyRoom (q)) fail (); else W.dirty = true; } } else P.close (); return; }
		if (P.hg >= 0) P.selG = P.hg, P.sel = -1, sfx ("open");
		else if (P.hb >= 0) P.sel = P.selG = -1, click (P.hb);
		else P.sel = P.selG = -1;
		break;
	case M_BUILD: {
		int r = bestRot (P.def), x, z;
		placeXZ (P.def, r, x, z);
		int i = A.place (P.def, x, z, r, P.skin, P.from);
		if (i < 0) { fail (); break; }
		P.rot = r;
		bool more = P.from < 0 && A.money >= A.costOf (P.def) && (DEFS[P.def].cat == K_DECOR || DEFS[P.def].cat == K_ARCADE || DEFS[P.def].seat == S_CHAIRS || DEFS[P.def].seat == S_BOOTH);
		if (!A.items[(size_t) i].reach) toast (tr ("Personne ne peut l'atteindre : laissez une case libre devant."), "i_cross");
		if (!more) setMode (M_SELECT);
		break;
	}
	case M_MOVE:
		if (P.held < 0) { if (P.hb >= 0) P.held = P.hb, W.hidden = P.held, P.rot = A.items[(size_t) P.hb].r, P.rotLock = false, sfx ("open"); }
		else {
			int def = A.items[(size_t) P.held].def, x, z, r = bestRot (def);
			placeXZ (def, r, x, z);
			if (A.move (P.held, x, z, r)) { if (!A.items[(size_t) P.held].reach) toast (tr ("Personne ne peut l'atteindre : laissez une case libre devant."), "i_cross"); P.held = -1, W.hidden = -1; if (P.moveOnce) P.moveOnce = false, setMode (M_SELECT); } else fail (), sfx ("no");
		}
		break;
	case M_SELL: if (P.hb >= 0) { if (A.items[(size_t) P.hb].game >= 0 || A.items[(size_t) P.hb].rare >= 0) A.store (P.hb); else A.sell (P.hb); } break;
	case M_FLOOR: case M_WALL: {
		int q = Hall::roomAt (P.hx, P.hz);
		if (q < 0 || !A.open (q)) break;
		bool ok = P.mode == M_FLOOR ? A.setFloor (q, P.style) : A.setWall (q, P.style);
		if (!ok) fail (); else sfx ("paint"), W.burst (W.at ({ P.gx, P.gz }, .2f), 30, 0, 3, 2, .05f);
		break;
	}
	default: break;
	}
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
		else if (P.sel >= 0 || P.selG >= 0) P.sel = P.selG = -1;
		else if (P.mode != M_SELECT) setMode (M_SELECT);
		else P.open (PN_MENU);
		return;
	}
	if (k == K_F1) { P.open (PN_HELP); return; }
	if (P.modal ()) { if (k == K_ENTER) P.enter = true; return; }
	int c = ch >= 'A' && ch <= 'Z' ? (int) ch + 32 : (int) ch;
	switch (c) {
	case 'r': P.rot = (P.rot + 1) & 3, P.rotLock = true, sfx ("click"); break;
	case 'e': P.quarter++, sfx ("turn"); break;
	case 'a': P.quarter--, sfx ("turn"); break;
	case 'b': if (P.panel == PN_SHOP) P.close (); else P.open (PN_SHOP), sfx ("open"); break;
	case 'm': setMode (M_MOVE); break;
	case 'x': setMode (M_SELL); break;
	case 'p': P.photo = !P.photo; break;
	case 'g': W.heat = !W.heat, sfx ("click"); break;
	case ' ': P.speed = P.speed ? 0 : 1, sfx ("click"); break;
	case '1': case '&': P.speed = 1; break;
	case '3': case '"': P.speed = 3; break;
	case '+': P.wantHalf /= 1.25f; break;
	case '-': P.wantHalf *= 1.25f; break;
	case 'c': P.want = CENTRE; break;
	default: break;
	}
}

static void camera (float dt)
{
	const float LO = 2.6f, HI = 17;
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
	P.want.x = clampf (P.want.x, OX - 5, OX + GW + 5), P.want.z = clampf (P.want.z, OZ - 3, OZ + GH + 6), P.want.y = 0;
	P.wantHalf = clampf (P.wantHalf, LO, HI);
	float k = 1 - expf (-dt * 11);
	P.at = lerp (P.at, P.want, k), P.half = lerp (P.half, P.wantHalf, k);
	P.yaw = lerp (P.yaw, PI / 4 + P.quarter * PI / 2, 1 - expf (-dt * 8));
	P.shake = std::max (0.0f, P.shake - dt);
}

void lookTo (v3 p, float half) { P.want = p, P.want.y = 0; if (half > 0) P.wantHalf = half; }

// --- bulles au-dessus de la salle -------------------------------------------------------------------------------------

static void bubble (v2 p, float r, const char *ico, uint32_t ring, float frac, float phase)
{
	p.y += sinf ((float) P.t * 3 + phase) * r * 0.10f;
	U.shadow (p.x - r, p.y - r, r * 2, r * 2, r, 5, 0.28f, 3);
	U.line (p.x - r * .3f, p.y + r * .7f, p.x, p.y + r * 1.32f, r * 0.34f, 0xffffff), U.line (p.x + r * .3f, p.y + r * .7f, p.x, p.y + r * 1.32f, r * 0.34f, 0xffffff);
	U.pie (p.x, p.y, r, 1, 0xffffff), U.pie (p.x, p.y, r * 0.9f, 1, 0xe8eef8);
	if (frac >= 0) U.pie (p.x, p.y, r * 0.98f, frac, ring, 1, r * 0.80f); else U.pie (p.x, p.y, r * 0.98f, 1, ring, 1, r * 0.86f);
	U.icon (ico, p.x, p.y, r * 1.5f);
}

static void bubbles ()
{
	P.bubs.clear ();
	if (P.photo || W.low) return;
	float r = clampf (15 * 7.5f / P.half, 9, 23);
	for (const Guest &g : A.guests) if (g.emo && g.emoT > 0) {
		v2 p = screenOf (W.at (g.p, 1.12f + g.y));
		if (p.x < -20 || p.y < -20 || p.x > U.w + 20 || p.y > U.h + 20) continue;
		float a = clampf (g.emoT * 3, 0, 1), k = U.pop ((1.8f - g.emoT) * 1.6f);
		U.pie (p.x, p.y - r * .5f - (1.8f - g.emoT) * 7, r * .72f * k, 1, 0xffffff, a), U.icon (g.emo, p.x, p.y - r * .5f - (1.8f - g.emoT) * 7, r * 1.2f * k, 0, a);
	}
	for (size_t i = 0; i < A.items.size (); i++) {
		const Item &q = A.items[i];
		if (q.def < 0 || (int) i == W.hidden || !G.visible (W.at (q.mid ()), 2)) continue;
		v2 p = screenOf (W.at (q.mid (), W.top (q) + .12f));
		p.y -= r * 1.3f;
		float ph = (float) (q.x * 7 + q.z * 3), f = (float) q.boxN / (float) A.boxCap ();
		const char *ic = nullptr; uint32_t c = C_GOLD; float fr = -1, k = 1;
		if (q.state == 1) ic = "i_wrench", c = C_RED, fr = (float) q.taps / 3, k = 1.25f;
		else if (q.state == 2) ic = "i_bug", c = C_PURPLE, k = 1.25f;
		else if (!q.reach) ic = "i_door", c = C_RED;
		else if (dry (q) && f <= .3f && !A.night) ic = "i_box", c = C_RED;
		else if (f > .30f) ic = "i_coin", fr = f, c = f >= 1 ? C_RED : C_GOLD, k = .8f + .35f * f;
		else if (q.D ().seat == S_COUNTER) {
			bool staffed = false; for (const Worker &w : A.staff) staffed |= w.trade == T_COOK && w.item == (int) i;
			int n = 0; float wait = 0; for (int s : q.sit) if (const Guest *g = s ? A.guest (s) : nullptr) if (g->st == GS_ORDER) n++, wait = std::max (wait, g->wait);
			if (n && (!staffed || wait > 7)) ic = "i_food", c = wait > 14 ? C_RED : C_GREEN, k = 1.15f;
		}
		if (!ic) continue;
		bubble (p, r * k, ic, c, fr, ph), P.bubs.push_back ({ (int) i, p, r * k });
	}
	if (P.mode != M_SELECT || P.panel != PN_NONE || U.over || P.sel >= 0) return;
	if (P.hb >= 0) {
		const Item &q = A.items[(size_t) P.hb];
		std::string n = A.itemName (q);
		if (q.machine () || q.shop ()) n += q.state == 1 ? "\n" + std::string (tr ("En panne : tapez dessus !")) : q.boxN ? "\n" + fmt (tr ("%s à ramasser"), num (q.box).c_str ()) : "";
		if (!q.reach) n += "\n" + std::string (tr ("Personne ne peut l'atteindre"));
		U.tip = n;
	} else if (P.hg >= 0) { if (const Guest *g = A.guest (P.hg)) U.tip = fmt ("%s\n%s", g->person >= 0 ? tr (PEOPLE[g->person].name) : FIRST[g->first], tr (TYPES[g->type].name)); }
}

// --- dessiner l'outil en main -----------------------------------------------------------------------------------------

static v4 g_cur, g_curCol;

static void toolGhost ()
{
	g_cur = {}, g_curCol = {};
	W.low = false;
	int tz = -1;
	if (P.screen == 1 && !U.over && (P.mode == M_FLOOR || P.mode == M_WALL)) if (int q = Hall::roomAt (P.hx, P.hz); q >= 0 && A.open (q)) tz = Hall::zone (q);
	if (tz != W.tryZone || (tz >= 0 && (W.tryStyle != P.style || W.tryWall != (P.mode == M_WALL)))) W.tryZone = tz, W.tryStyle = P.style, W.tryWall = P.mode == M_WALL, W.dirty = true;
	if (P.screen != 1 || U.over) return;
	auto rect = [&] (int x, int z, int w, int h, v4 c) { g_cur = { (float) OX + x, (float) OZ + z, (float) OX + x + w, (float) OZ + z + h }, g_curCol = c; };
	if (P.mode == M_BUILD || (P.mode == M_MOVE && P.held >= 0)) {
		bool mv = P.mode == M_MOVE;
		Item t = mv ? A.items[(size_t) P.held] : P.from >= 0 && (size_t) P.from < A.stock.size () ? A.stock[(size_t) P.from] : Item ();
		if (!mv && P.from < 0) t.def = P.def, t.skin = P.skin;
		int x, z, r = bestRot (t.def);
		placeXZ (t.def, r, x, z);
		t.x = x, t.z = z, t.r = r, t.sit.clear ();
		bool ok = A.canPlace (t.def, x, z, r, mv ? P.held : -1);
		rect (x, z, t.w (), t.d (), ok ? v4 { .35f, .92f, .35f, .65f } : v4 { .95f, .22f, .18f, .75f });
		W.drawItem (A, t, (float) P.t, true, ok);
		if (!(t.D ().flags & (FL_WALL | FL_RUG)) && t.D ().seat != S_NONE) for (auto &p : A.places (t)) {	// où l'on se tiendra
			Inst i = inst (W.at ({ p.cx + .5f, p.cz + .5f }, .03f), 0, .30f); i.tint[0] = p.ok ? 90 : 255, i.tint[1] = p.ok ? 230 : 60, i.tint[2] = 90, i.tint[3] = 220;
			G.ghost (G.model ("i_happy"), i);
		}
	} else if (P.mode != M_FLOOR && P.mode != M_WALL && P.hb >= 0 && P.hg < 0 && !(A.items[(size_t) P.hb].D ().flags & FL_WALL)) { const Item &q = A.items[(size_t) P.hb]; rect (q.x, q.z, q.w (), q.d (), P.mode == M_SELL ? v4 { .98f, .30f, .22f, .6f } : v4 { 1, 1, 1, .30f }); }
	if (W.saleMode) { int q = Hall::roomAt (P.hx, P.hz); q = q >= 0 && !A.open (q) && A.roomReady (q) ? q : -1; if (q != W.sale) W.sale = q, W.dirty = true; }
}

// --- une image --------------------------------------------------------------------------------------------------------

void Play::open (int p) { panel = p, panelT = t, sel = selG = -1, slotSel = -1; if (mode != M_SELECT) setMode (M_SELECT); }
void Play::close () { if (W.saleMode) W.saleMode = false, W.dirty = true; panel = PN_NONE, enter = false, typing = false, panelT = t, sfx ("close"); }

bool gameInit (const GameHost &h, std::string &err)
{
	H = h;
	mkdir (H.saves.c_str (), 0755);
	if (!H.tr) loadLang (H.data, H.lang);
	std::string pak = readAll (H.data + "/arcade.pak"), font = readAll (H.data + "/font.bin");
	if (pak.empty ()) { err = tr ("Le fichier des modèles (arcade.pak) manque."); return false; }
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
	if (P.screen == 0) P.want = { OX + 13 + 5 * sinf ((float) t * 0.05f), 0, OZ + 13 + 3 * cosf ((float) t * 0.041f) }, P.wantHalf = 5.6f, P.at = P.want;
	if (U.pressed) P.uiPress = P.overUi;
	camera (dt);
	bool run = P.screen == 0 || (!P.modal () && P.speed > 0);
	if (run) for (int i = 0; i < (P.screen ? P.speed : 1); i++) A.tick (dt);
	if (P.screen == 0) { if (A.t > 270) A.t = 150; if (A.night) A.nextDay (), A.t = 150; A.evPlan = 0; A.ev.clear (); }
	View v;
	v.at = P.at, v.half = P.screen ? P.half : 5.6f, v.yaw = P.yaw, v.w = w, v.h = h;
	if (P.shake > 0) v.at = v.at + v3 { sinf (P.shake * 90) * P.shake * .4f, 0, cosf (P.shake * 70) * P.shake * .4f };
	W.hover = -1;
	U.over = P.overUi && P.screen == 1;
	G.thumbBudget = H.soft ? 1 : 5;
	W.update (A, run ? dt : 0, (float) t, v);
	G.begin (v, W.light (A, (float) t, P.yaw));
	pick ();
	if (P.hg < 0) W.hover = P.mode == M_SELECT || P.mode == M_SELL || (P.mode == M_MOVE && P.held < 0) ? P.hb : -1;
	toolGhost ();
	if (P.screen == 1 && !P.overUi && !P.modal ()) {
		if (U.pressed) {
			P.swept = -1;
			P.sweeping = P.mode == M_SELECT && P.panel == PN_NONE && P.hg < 0 && sweepable (P.hb);
			if (P.mode == M_SELECT && P.panel == PN_NONE && A.cleanAt ({ P.gx, P.gz }, .55f, true)) P.sweeping = true;
			else if (P.sweeping) sweep ();
		} else if (U.down && P.sweeping) sweep ();
		if (U.down && !g_moved && P.mode == M_SELECT && P.panel == PN_NONE && P.hb >= 0 && P.hb == P.swept && P.t - P.pressT > 0.55 && !P.uiPress && P.sel != P.hb) P.sel = P.hb, P.longDone = true, sfx ("open");	// appui long : la fiche
	}
	if (U.released) {
		if (P.screen == 1 && !P.uiPress && !P.modal () && !P.sweeping && !P.longDone) release (!g_moved && !P.overUi);
		P.sweeping = false, P.longDone = false;
	}
	if (P.rclick) {
		P.rclick = false;
		if (P.screen == 1) { if (P.panel != PN_NONE) { if (P.panel != PN_DILEMMA && P.panel != PN_DAY) P.close (); } else if (P.mode != M_SELECT) setMode (M_SELECT); else if (!P.overUi) P.sel = P.hb, P.selG = -1; }
	}
	W.draw (A, (float) t, dt, P.yaw);
	int grid = P.screen == 1 && (P.mode == M_BUILD || (P.mode == M_MOVE && P.held >= 0));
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
		float a = (float) (P.t - q.t) / 1.1f;
		if (a > 1) continue;
		U.text (q.p.x, q.p.y - 46 * a, 19 * q.size * std::max (0.2f, U.pop (a * 0.8f)), q.s, q.col, CENTER, TITLE, std::min (1.0f, (1 - a) * 3), C_NIGHT, 2.6f);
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
	if (P.screen == 1 && A.night && P.panel == PN_NONE && std::none_of (P.queue.begin (), P.queue.end (), [] (const Wait &q) { return q.panel == PN_DAY; })) P.queue.insert (P.queue.begin (), { PN_DAY, 0, 0, "" });	// (la nuit ne finit que par son bilan)
	if (P.screen == 1 && P.panel == PN_NONE && !P.queue.empty () && P.mode == M_SELECT && P.t - P.panelT > 0.5 && P.flies.size () < 3) {
		Wait q = P.queue.front ();
		P.queue.erase (P.queue.begin ());
		if (q.panel == PN_DILEMMA && A.proj.dil < 0) return;
		P.open (q.panel), P.arg = q.a, P.arg2 = q.b, P.args = q.s;
		if (q.panel == PN_LEVEL) confetti (140), sfx ("level");
		else if (q.panel == PN_STARUP || q.panel == PN_RARE) confetti (220), sfx ("fanfare");
		else if (q.panel == PN_GAME) sfx ("drum");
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
	int n = 0; for (const Guest &g : A.guests) n += g.inside;
	return { A.evNow == EV_DANCE ? 1.0f : A.night ? .2f : smooth (17, 21, A.hour ()), P.speed == 0 && P.screen ? 0 : clampf ((float) n / 90, 0, 1), P.o.sound, P.o.music, P.screen == 0, P.half, A.dark () ? 1.0f : 0 };
}

// --- vérification automatique : une partie courte par les mêmes gestes que le joueur ----------------------------------

int gameSelftest (std::string &rep)
{
	int bad = 0;
	auto ok = [&] (bool c, const char *n) { rep += std::string (c ? "ok    " : "ÉCHEC ") + n + "\n"; bad += !c; };
	Hall s = A;
	A.fresh ("Essai", 7);
	ok (A.items.size () == 2 && A.money >= 400, "la salle de départ");
	int b = A.place (defOf ("cab_shoot"), 12, 14, 0);
	ok (b == 2 && A.items[2].reach, "poser une machine");
	ok (A.place (defOf ("cab_shoot"), 12, GH - 1, 0) < 0, "l'entrée reste libre");
	for (int i = 0; i < 1200; i++) A.tick (.05f);
	ok (A.stat[ST_PLAYS] > 0 && A.guests.size () > 0, "des clients entrent et jouent");
	int64_t m0 = A.money; int64_t box = 0;
	for (size_t i = 0; i < A.items.size (); i++) box += A.collect ((int) i, true);
	ok (box > 0 && A.money > m0, "ramasser les pièces");
	A.items[0].state = 1, A.items[0].taps = 3; for (int i = 0; i < 3; i++) A.tap (0);
	ok (A.items[0].state == 0, "réparer d'une tape");
	std::string t = A.save (); static Hall k, k2;
	ok (k.load (t) && k2.load (k.save ()) && k.save () == k2.save () && k.money == A.money, "la sauvegarde relue est identique");
	ok (!k.load (t.substr (0, t.size () / 2)), "une sauvegarde tronquée est refusée");
	for (int i = 0; i < 9000 && !A.night; i++) A.tick (.05f);
	ok (A.night && A.hist.size () == 1 && A.guests.empty (), "la journée se termine");
	A.nextDay (); ok (A.day == 2 && !A.night, "le lendemain commence");
	{	// la gestion : une livraison, une surcharge, une facture
		A.fresh ("Gestion", 9); A.money = 90000, A.level = 12, A.star = 2; A.place (defOf ("vending"), 14, 15, 0);
		for (int i = 0; i < 900; i++) A.tick (.05f);
		ok (A.have (G_CAN) > 0 && A.stat[ST_CRATES] > 0, "le livreur remplit la réserve");
		for (auto &q : A.items) q.off = false; A.level = 30, A.star = 5, A.money = 900000; for (int i = 0; i < 6; i++) A.place (defOf (i < 4 ? "vr" : "racer"), 8 + 2 * (i % 5), 16 + 2 * (i / 5), 0);
		bool tr_ = false; for (int i = 0; i < 2400 && !tr_; i++) A.tick (.05f), tr_ = A.trip;
		ok (tr_, "une surcharge fait sauter le courant"); while (A.trip) A.breaker ();
		A.setOff (3, true); ok (A.offN () == 1 && A.askGrid () && A.gridNext == 1, "éteindre, demander plus de puissance");
		A.autoPay = false; for (int k = 0; k < 7; k++) { A.t = DAYLEN; for (int i = 0; i < 900 && !A.night; i++) A.tick (.05f); if (A.day == 7) break; A.nextDay (); }
		ok (A.bills.size () == 1 && A.grid == 1 && A.payBill (0) && A.bills.empty (), "la facture du dimanche se paie");
	}
	bool m = true;
	auto has = [&] (const char *n) { if (G.model (n) < 0) m = false, rep += std::string ("      modèle absent : ") + n + "\n"; };
	for (int i = 0; i < NDEFS; i++) has (DEFS[i].id);
	for (auto &q : DISHES) has (q.model);
	for (auto &q : PRIZES) has (q.model);
	for (auto &q : MEDALS) has (q.icon);
	for (auto &q : PEOPLE) has (q.model);
	for (auto &q : TYPES) for (auto n : q.models) has (n);
	for (auto &q : TRADES) has (q.model);
	for (auto &q : THEMES) has (q.icon);
	for (auto &q : DILEMMAS) has (q.who);
	for (int i = 1; i < NEVENTS; i++) has (EVENTS[i].icon);
	for (int i = 0; i < NFAM; i++) has (FAMS[i].icon);
	for (int g = 0; g < NGOODS; g++) has (goodOf (g).model);
	for (auto &q : SUPPLIERS) has (q.model);
	for (auto &q : CONTRACTS) has (q.icon);
	for (auto &q : BILLICONS) has (q);
	for (auto &q : TELLS) has (q.who);
	for (const char *q : { "van", "crate", "meter", "battery", "solar", "placard", "envelope", "postie", "i_bill", "i_plug", "i_sun", "i_shelf" }) has (q);
	ok (m, "chaque objet, plat, lot, personnage et icône a son modèle");
	A = s;
	W.reset ();
	return bad;
}

}
