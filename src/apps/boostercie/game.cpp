// game.cpp -- Booster & Cie : la partie. Caméra, outils, gestes, bulles, effets, sauvegardes (game.h de Korinville) ; le
// tableau de bord et les panneaux sont dans panels.cpp, le complexe dans house.cpp et trade.cpp, son image dans world.cpp.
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
static const v3 CENTRE { OX + 17.0f, 0, OZ + 14.5f };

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

std::string slotPath (int i) { return H.saves + "/booster" + std::to_string (i + 1) + ".txt"; }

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
	static House c;
	r.used = true;
	if (!c.load (s)) { r.bad = true; return r; }
	r.name = c.name, r.level = c.level, r.star = c.star, r.day = c.day, r.line = c.line, r.played = c.played;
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
	P.screen = 1, P.demo = false, P.mode = M_SELECT, P.panel = PN_NONE, P.sel = P.selG = -1, P.queue.clear (), P.flies.clear (), P.hops.clear (), P.pops.clear (), P.toasts.clear ();
	P.at = P.want = CENTRE, P.half = 13, P.wantHalf = A.rooms < 8 ? 8.2f : 9.5f, P.quarter = 0, P.yaw = PI / 4, P.speed = 1, P.shownInit = false;
	W.reset (), W.saleMode = W.low = false;
	A.ev.clear ();
	P.saveT = P.enterT = P.t;
	if (A.night) P.queue.push_back ({ PN_DAY, 0, 0, "" });
	saveOptions ();
}

void startNew (int slot, const std::string &name, int line, int bonus)
{
	P.slot = slot;
	uint32_t seed = (uint32_t) (P.t * 1000) * 2654435761u ^ (uint32_t) (int64_t) H.unixTime;
	A.fresh (name.empty () ? "Booster & Cie" : name, seed % 100000 + 1, line, bonus);
	enter ();
	gameSave ();
	P.queue.push_back ({ PN_WELCOME, 0, 0, "" });
}

bool startLoad (int slot)
{
	House c;
	if (!c.load (readAll (slotPath (slot)))) return false;
	A = c, P.slot = slot;
	enter ();
	return true;
}

void toTitle ()
{
	gameSave ();
	P.screen = 0, P.panel = PN_NONE, P.mode = M_SELECT, P.demo = true, P.half = P.wantHalf = 7;
	P.queue.clear (), P.flies.clear (), P.hops.clear (), P.toasts.clear (), P.pops.clear (), P.bubs.clear (), P.sel = P.selG = -1;
	if (!A.load (readAll (H.data + "/demo.txt"))) A.fresh ("Booster & Cie", 3);
	if (A.night) A.nextDay ();
	A.t = 190, A.ev.clear ();
	P.at = P.want = CENTRE, P.yaw = PI / 4, P.quarter = 0;
	W.reset (), W.saleMode = W.low = false;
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

// les cartons d'un présentoir viennent des palettes : on les voit partir
static bool isPallet (const Item &q) { return q.def >= 0 && q.D ().cat == K_PRESS && q.D ().fam == F_NONE && q.D ().cap; }
static int firstPallet () { for (size_t i = 0; i < A.items.size (); i++) if (isPallet (A.items[i])) return (int) i; return -1; }
static float dist (v2 a, v2 b) { return hypotf (a.x - b.x, a.y - b.y); }
static void hopFrom (v2 to, int n)
{
	bool boost = false; for (auto &q : A.items) boost |= q.shelf () && q.D ().fam == P_BOOST && dist (q.mid (), to) < .1f;
	if (!boost || P.hops.size () > 30) return;
	v2 a { -99, 0 }, s = P.hudPos[6]; float bd = 1e9f;
	for (auto &q : A.items) if (isPallet (q) && G.visible (W.at (q.mid ()), 1)) { float d = dist (q.mid (), to); if (d < bd) bd = d, a = q.mid (), s = evAt (a, .6f); }
	for (int i = 0; i < std::clamp (n / 12 + 1, 1, 4); i++) P.hops.push_back ({ a, to, P.t + i * .09 });
	if (P.pops.size () < 40) P.pops.push_back ({ "-" + num (n), { s.x, s.y + (a.x < -90 ? 44.f : -16.f) }, 0xffe0b0, P.t, .9f });
}

void confetti (int n)
{
	static const uint32_t K[6] = { 0xffc62e, 0xe5484d, 0x3fb54a, 0x2f86f0, 0x8458e0, 0xff8fc0 };
	for (int i = 0; i < n; i++) { float a = P.r.f (0, 6.28f), v = P.r.f (120, 620); P.conf.push_back ({ { U.w / 2 + cosf (a) * 60, U.h * 0.36f }, { cosf (a) * v, sinf (a) * v * 0.8f - 260 }, K[P.r.i (6)], P.r.f (0, 6), P.r.f (1.6f, 3.0f), P.r.f (5, 10) }); }
}

static std::string cardModel (int theme, int noun) { return "c" + std::to_string (theme) + std::to_string (noun); }
static void events ()
{
	std::vector<Ev> ev;
	ev.swap (A.ev);
	static double lastPlay, lastPack, lastShady;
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
		case E_IDEAS: flyTo ("i_ideas", a, 1, 1 + (int) e.n / 2, "+" + num (e.n), 0xffee9a), sfx ("pop"); break;
		case E_PLACED: W.dust (W.at (e.p), 1.4f, 1.4f), sfx ("place"); break;
		case E_SOLD: W.dust (W.at (e.p), 1.3f, 1.3f); if (e.n) flyTo ("i_coin", a, 0, 3, "+" + num (e.n), 0xffd84a), sfx ("coin"); else flyTo ("i_box", a, 4, 1, "", 0), sfx ("pop"); break;
		case E_CLEANED: if (e.a) W.burst (W.at (e.p, .1f), 6, 0xc8f0ff, 1.4f, 1, .05f), sfx ("clean"); break;
		case E_SERVED: if (vis) { flyTo ("", a, 0, 0, "+" + num (e.n), 0xffe9a0, .8f); if (P.half < 6) sfx ("serve"); } break;
		case E_COMBO: if (e.n > 1) { P.pops.push_back ({ fmt (tr ("Série ×%d !"), (int) e.n), { a.x, a.y - 44 }, 0xff8fd0, P.t, 1.0f + .05f * (float) std::min<int64_t> (e.n, 10) }); sfx ("combo"); } break;
		case E_REFILL: if (e.a) hopFrom (e.p, (int) e.n), W.burst (W.at (e.p, .7f), 10, 0xffffff, 1.8f, 2, .05f), sfx ("pop"); break;
		case E_PLAY: if (vis && P.t - lastPlay > 1.2) lastPlay = P.t, sfx ("shuffle"); break;
		case E_OPENPACK:
			if (!vis || P.half > 11) break;
			if (e.n) W.burst (W.at (e.p, .7f), 30, 0xffd040, 2.4f, 1, .06f), P.pops.push_back ({ tr ("Une dorée !"), a, 0xffe14a, P.t, 1.15f }), sfx ("prize");
			else if (P.t - lastPack > 1) lastPack = P.t, W.burst (W.at (e.p, .5f), 6, e.a >= 0 ? THEMES[A.exts[(size_t) e.a].theme].col : 0xffffff, 1.4f, 2, .04f), sfx ("rip");
			break;
		case E_EVENT: if (EVENTS[e.a].launched) confetti (60); sfx ("event"), toast (fmt ("%s — %s", tr (EVENTS[e.a].name), tr (EVENTS[e.a].text)), EVENTS[e.a].icon); break;
		case E_EVENTEND: P.queue.push_back ({ PN_EVENT, e.a, (int) std::clamp<int64_t> (e.n, -2000000000, 2000000000), e.s }); break;
		case E_FINAL: toast (tr ("La finale commence. Tout le monde retient son souffle."), "trophy"), sfx ("drum"); break;
		case E_FIND: if (A.proj.phase && (size_t) e.n < A.proj.e.cards.size ()) toast (e.s, cardModel (A.proj.e.theme, A.proj.e.cards[(size_t) e.n].noun)), sfx ("item"); break;
		case E_DILEMMA: P.queue.push_back ({ PN_DILEMMA, 0, 0, "" }); break;
		case E_READY: sfx ("fanfare"), toast (tr ("La maquette est prête : elle tourne au-dessus du bureau. À vous de dire si on sort."), "pack"); if (A.stat[ST_EXTS] < 3) P.queue.push_back ({ PN_MOCK, 0, 0, "" }); break;
		case E_OUT: P.queue.push_back ({ PN_OUT, e.a, 0, "" }); break;
		case E_JOBDONE: if (e.n) flyTo ("i_coin", a, 0, 5, "+" + num (e.n), 0xffd84a), sfx ("coin"); toast (tr (e.a == 2 ? "Travail d'impression livré." : "Tirage terminé : le magasin se sert sur les palettes."), "press_a"); break;
		case E_TRUCK: flyTo ("i_coin", a, 0, 6, "+" + num (e.n), 0xffd84a), sfx ("truck"), toast (fmt (tr ("Le camion part pour « %s »."), CLIENTS[e.a]), "i_van"); break;
		case E_ORDER: toast (e.s, "i_van"), sfx ("no"); break;
		case E_NEWS: sfx ("open"); break;
		case E_REG: toast (fmt ("%s : %s", tr (REGS[e.a].name), tr (REGS[e.a].line[e.n])), REGS[e.a].model); if (vis) sfx ("item"); break;
		case E_SHADY: if (vis) sfx ("bug"); if (P.t - lastShady > 60) lastShady = P.t, toast (tr (e.n == SH_WEIGH ? "Quelqu'un secoue et pèse les boosters. Touchez-le pour le raisonner." : "Un scalpeur vide le présentoir. Touchez-le pour le raisonner."), e.n == SH_WEIGH ? "i_weigh" : "shady"); break;
		case E_CAUGHT: if (vis) P.pops.push_back ({ tr (e.n == SH_WEIGH ? "« C'est pour une recette ! »" : "« Bon. Trois, alors. »"), a, 0xffffff, P.t, .9f }), sfx (e.a ? "combo" : "pop"); break;
		case E_CULT: confetti (50), sfx ("fanfare"), toast (fmt (tr ("« %s » entre dans la légende du quartier."), e.s.c_str ()), "i_crown"); break;
		case E_CLOSE: toast (tr ("22 h : la cloche sonne, on ferme."), "i_clock"), sfx ("bell"); break;
		case E_NIGHT: P.queue.insert (P.queue.begin (), { PN_DAY, 0, 0, "" }), gameSave (); break;
		case E_WEEK: P.queue.push_back ({ PN_WEEK, (int) e.n, 0, "" }); break;
		case E_MORNING: sfx ("bell"); if (A.weekday () == 0) toast (fmt (tr ("Lundi. Cette semaine, on ne parle que d'un thème : %s."), tr (THEMES[A.trend].name)), THEMES[A.trend].icon); break;
		case E_ROOM: confetti (60), W.burst (W.at (e.p, .5f), 90, 0, 5, 2, .07f), sfx ("fanfare"), toast (fmt (tr ("%s : c'est à vous !"), tr (ROOMS[e.a].name)), "i_door"); break;
		case E_LEVELSTAFF: toast (fmt (tr ("%s passe au niveau %d."), e.s.c_str (), (int) e.n), "i_star"), sfx ("item"); break;
		case E_NO: sfx ("no"); break;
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

static void pick ()
{
	v3 g = G.ground (U.mx * U.s, U.my * U.s);
	P.gx = g.x - OX, P.gz = g.z - OZ;
	P.hx = (int) floorf (P.gx), P.hz = (int) floorf (P.gz), P.hb = P.hg = -1;
	if (U.over || P.screen != 1) return;
	for (const Bub &b : P.bubs) if (hypotf (b.p.x - U.mx, b.p.y - U.my) < b.r) { P.hb = b.item, P.hg = b.guest; return; }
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
		bool busy = P.hb >= 0 && (needs (P.hb) || A.items[(size_t) P.hb].state == 1 || A.items[(size_t) P.hb].till ());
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

bool needs (int i)	// un geste y servirait à quelque chose : la caisse, le rayon, la pile
{
	const Item &q = A.items[(size_t) i];
	if (q.def < 0 || q.state) return false;
	if (q.boxN > 0) return true;
	if (q.shelf ()) return A.canRefill (q);
	if (!q.mach () || q.out <= 0) return false;
	int to = A.nextMach (i); return to >= 0 || (to == -2 && (A.palletN () < A.palletMax () || (!A.jobs.empty () && A.jobs[0].kind == 2)));
}
bool act (int i, bool byHand)
{
	Item &q = A.items[(size_t) i];
	if (q.def < 0 || q.state) return false;
	if (q.boxN > 0) return A.collect (i, byHand) > 0;
	if (q.shelf () && A.canRefill (q)) return A.refill (i, byHand);
	if (q.mach () && q.out > 0) { if (A.push (i, byHand)) return sfx ("push"), true; fail (); }
	return false;
}
static int waiting (const Item &q)	// ceux qui attendent à cette caisse, sans personne derrière
{
	if (!q.till () || q.staffed) return 0;
	int n = 0; for (int s : q.sit) if (const Guest *g = s ? A.guest (s) : nullptr) n += g->st == GS_PAY;
	return n ? n + (int) q.line.size () : 0;
}
static bool firstDesk (int i) { if (strcmp (A.items[(size_t) i].D ().id, "desk_c")) return false; for (int k = 0; k < i; k++) if (A.items[(size_t) k].def == A.items[(size_t) i].def) return false; return true; }

static void click (int i)	// un objet du complexe
{
	Item &q = A.items[(size_t) i];
	if (q.state == 1) { A.tap (i); return; }
	if (waiting (q) && A.serve (i)) { sfx ("serve"); return; }
	if (needs (i)) { act (i); return; }
	if (firstDesk (i) && A.proj.phase == PH_READY) { P.open (PN_MOCK), sfx ("open"); return; }
	P.sel = i, P.selG = -1, sfx ("open");
}
static void sweep ()
{
	if (A.cleanAt ({ P.gx, P.gz }, .55f, true)) return;
	if (P.hb >= 0 && P.hb != P.swept && needs (P.hb)) P.swept = P.hb, act (P.hb);
}

static void release (bool clicked)	// le bouton gauche se relève sur la salle
{
	if (!clicked) return;
	switch (P.mode) {
	case M_SELECT:
		if (P.panel == PN_SHOP) { if (W.saleMode) { int q = House::roomAt (P.hx, P.hz); if (q >= 0 && !A.open (q)) { if (!A.buyRoom (q)) fail (); else W.dirty = true; } } else P.close (); return; }
		if (P.hg >= 0) { if (!A.catch_ (P.hg, true)) P.selG = P.hg, P.sel = -1, sfx ("open"); }
		else if (P.hb >= 0) P.sel = P.selG = -1, click (P.hb);
		else P.sel = P.selG = -1;
		break;
	case M_BUILD: {
		int r = bestRot (P.def), x, z;
		placeXZ (P.def, r, x, z);
		int i = A.place (P.def, x, z, r, P.from);
		if (i < 0) { fail (); break; }
		P.rot = r;
		bool more = P.from < 0 && A.money >= A.costOf (P.def) && (DEFS[P.def].cat == K_DECOR || DEFS[P.def].cat == K_PLAY || DEFS[P.def].fam == P_BOOST || !strcmp (DEFS[P.def].id, "pallet") || !strcmp (DEFS[P.def].id, "table2"));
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
	case M_SELL: if (P.hb >= 0) A.sell (P.hb); break;
	case M_FLOOR: case M_WALL: {
		int q = House::roomAt (P.hx, P.hz);
		if (q < 0 || !A.open (q)) break;
		bool ok = A.setStyle (ROOMS[q].zone, P.mode == M_WALL, P.style);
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
		else if (k == K_ESC) { P.typing = false; if (P.panel != PN_EXT) P.panel = PN_NONE; }
		else if (ch >= 32 && ch != 127 && P.input.size () < 24 && U.width (P.input, 20) < 200) {
			if (ch < 0x80) P.input += (char) ch;
			else if (ch < 0x800) P.input += (char) (0xC0 | ch >> 6), P.input += (char) (0x80 | (ch & 63));
		}
		return;
	}
	if (k == K_F9 || k == K_F11) { g_full = !g_full, g_fullAsk = true; return; }
	if (P.screen != 1) return;
	if (k == K_ESC) {
		if (P.panel == PN_DILEMMA || P.panel == PN_DAY || P.panel == PN_OUT) return;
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
	const float LO = 2.6f, HI = 19;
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
	P.want.x = clampf (P.want.x, OX - 5, OX + GW + 7), P.want.z = clampf (P.want.z, OZ - 3, OZ + GH + 6), P.want.y = 0;
	P.wantHalf = clampf (P.wantHalf, LO, HI);
	float k = 1 - expf (-dt * 11);
	P.at = lerp (P.at, P.want, k), P.half = lerp (P.half, P.wantHalf, k);
	P.yaw = lerp (P.yaw, PI / 4 + P.quarter * PI / 2, 1 - expf (-dt * 8));
	P.shake = std::max (0.0f, P.shake - dt);
}

void lookTo (v3 p, float half) { P.want = p, P.want.y = 0; if (half > 0) P.wantHalf = half; }

// --- bulles au-dessus de la salle -------------------------------------------------------------------------------------

static void bubble (v2 p, float r, const char *ico, uint32_t ring, float frac, float phase, int var = 0)
{
	p.y += sinf ((float) P.t * 3 + phase) * r * 0.10f;
	U.shadow (p.x - r, p.y - r, r * 2, r * 2, r, 5, 0.28f, 3);
	U.line (p.x - r * .3f, p.y + r * .7f, p.x, p.y + r * 1.32f, r * 0.34f, 0xffffff), U.line (p.x + r * .3f, p.y + r * .7f, p.x, p.y + r * 1.32f, r * 0.34f, 0xffffff);
	U.pie (p.x, p.y, r, 1, 0xffffff), U.pie (p.x, p.y, r * 0.9f, 1, 0xe8eef8);
	if (frac >= 0) U.pie (p.x, p.y, r * 0.98f, frac, ring, 1, r * 0.80f); else U.pie (p.x, p.y, r * 0.98f, 1, ring, 1, r * 0.86f);
	U.icon (ico, p.x, p.y, r * 1.5f, var);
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
	for (const Guest &g : A.guests) if (g.inside && (g.shady == SH_WEIGH || g.shady == SH_SCALP) && (g.st == GS_BROWSE || g.basketN > 3)) {	// les gens bizarres
		v2 p = screenOf (W.at (g.p, 1.25f)); p.y -= r;
		bubble (p, r * 1.15f, g.shady == SH_WEIGH ? "i_weigh" : "i_boxno", C_RED, -1, g.phase), P.bubs.push_back ({ -1, g.id, p, r * 1.15f });
	}
	static const char *PILE[3] = { "sheets", "cards_p", "packs_p" };
	int stock = A.palletN (), room = A.palletMax (), pal = firstPallet ();
	for (size_t i = 0; i < A.items.size (); i++) {
		const Item &q = A.items[i];
		if (q.def < 0 || (int) i == W.hidden || !G.visible (W.at (q.mid ()), 2)) continue;
		v2 p = screenOf (W.at (q.mid (), W.top (q) + .12f));
		p.y -= r * 1.3f;
		float ph = (float) (q.x * 7 + q.z * 3), f = (float) q.boxN / (float) A.boxCap ();
		const char *ic = nullptr; uint32_t c = C_GOLD; float fr = -1, k = 1; int var = 0;
		if (q.state == 1) ic = "i_wrench", c = C_RED, fr = (float) q.taps / 3, k = 1.25f;
		else if (!q.reach) ic = "i_door", c = C_RED;
		else if (int n = waiting (q)) ic = "i_hand", c = n > 3 ? C_RED : C_GREEN, k = 1.15f;
		else if (f > .30f) ic = "i_coin", fr = f, c = f >= 1 ? C_RED : C_GOLD, k = .8f + .35f * f;
		else if (q.shelf () && q.n * 2 <= q.cap ()) { if (A.canRefill (q)) ic = "i_box", c = q.n ? C_BLUE : C_ORANGE, fr = (float) q.n / (float) std::max (1, q.cap ()), k = q.n ? .85f : 1.1f; else if (!q.n) ic = "i_boxno", c = C_RED, k = .9f; }
		else if (q.mach () && q.out > 0 && !(q.up & 4)) {
			int m = q.D ().fam - M_PRESS;
			if (m == 2 && stock >= room) ic = "i_boxno", c = C_RED;
			else if (q.out >= q.D ().cap) ic = PILE[m], c = q.out > q.D ().cap * 2 ? C_RED : 0x2fa89a, fr = std::min (1.0f, (float) q.out / (float) (q.D ().cap * 2)), k = .95f;
		} else if (A.proj.phase == PH_READY && firstDesk ((int) i)) ic = "pack", c = C_PINK, k = 1.35f, var = 1 + A.proj.e.theme;
		else if ((int) i == pal && stock >= room) ic = "i_boxno", c = C_RED, k = 1.1f;
		if (!ic) continue;
		bubble (p, r * k, ic, c, fr, ph, var), P.bubs.push_back ({ (int) i, -1, p, r * k });
	}
	if (P.mode != M_SELECT || P.panel != PN_NONE || U.over || P.sel >= 0) return;
	if (P.hg >= 0) { if (const Guest *g = A.guest (P.hg)) U.tip = fmt ("%s\n%s", tr (g->person >= 0 ? PEOPLE[g->person].name : g->reg >= 0 ? REGS[g->reg].name : FIRST[g->first]), g->shady == SH_WEIGH ? tr ("Pèse les boosters : touchez-le") : g->shady == SH_SCALP ? tr ("Rafle tout le présentoir : touchez-le") : g->reg >= 0 ? tr ("Un habitué") : tr (TYPES[g->type].name)); }
	else if (P.hb >= 0) {
		const Item &q = A.items[(size_t) P.hb];
		std::string n = A.itemName (q);
		if (q.state == 1) n += "\n" + std::string (tr ("Coincée : tapez dessus !"));
		else if (q.boxN) n += "\n" + fmt (tr ("%s à ramasser"), num (q.box).c_str ());
		if (q.shelf ()) n += q.D ().fam == P_BOOST && q.ext >= 0 ? fmt ("\n« %s » : %d / %d", A.exts[(size_t) q.ext].name.c_str (), q.n, q.cap ()) : fmt ("\n%d / %d", q.n, q.cap ());
		if (q.shelf () && !q.n && !A.canRefill (q)) n += "\n" + std::string (tr ("Rien sur les palettes : lancez un tirage"));
		if (isPallet (q)) n += "\n" + fmt (tr ("%s boosters sur %s"), num (A.palletN ()).c_str (), num (A.palletMax ()).c_str ()) + "\n" + tr (A.palletN () >= A.palletMax () ? "Pleines : garnissez les présentoirs, livrez, ou ajoutez une palette" : "Les présentoirs du magasin se servent ici");
		if (q.mach () && !q.state) n += "\n" + (q.out ? fmt (tr ("%d à faire avancer"), q.out) : std::string (tr (q.busy > 0 ? "Au travail" : "Attend du travail")));
		if (!q.reach) n += "\n" + std::string (tr ("Personne ne peut l'atteindre"));
		U.tip = n;
	}
}

// --- dessiner l'outil en main -----------------------------------------------------------------------------------------

static v4 g_cur, g_curCol;

static void toolGhost ()
{
	g_cur = {}, g_curCol = {};
	W.low = false;
	int tz = -1;
	if (P.screen == 1 && !U.over && (P.mode == M_FLOOR || P.mode == M_WALL)) if (int q = House::roomAt (P.hx, P.hz); q >= 0 && A.open (q)) tz = ROOMS[q].zone;
	if (tz != W.tryZone || (tz >= 0 && (W.tryStyle != P.style || W.tryWall != (P.mode == M_WALL)))) W.tryZone = tz, W.tryStyle = P.style, W.tryWall = P.mode == M_WALL, W.dirty = true;
	if (P.screen != 1 || U.over) return;
	auto rect = [&] (int x, int z, int w, int h, v4 c) { g_cur = { (float) OX + x, (float) OZ + z, (float) OX + x + w, (float) OZ + z + h }, g_curCol = c; };
	if (P.mode == M_BUILD || (P.mode == M_MOVE && P.held >= 0)) {
		bool mv = P.mode == M_MOVE;
		Item t = mv ? A.items[(size_t) P.held] : P.from >= 0 && (size_t) P.from < A.stock.size () ? A.stock[(size_t) P.from] : Item ();
		if (!mv && P.from < 0) t.def = P.def;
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
	if (W.saleMode) { int q = House::roomAt (P.hx, P.hz); q = q >= 0 && !A.open (q) && A.roomReady (q) ? q : -1; if (q != W.sale) W.sale = q, W.dirty = true; }
}

// --- une image --------------------------------------------------------------------------------------------------------

void Play::open (int p) { panel = p, panelT = t, sel = selG = -1, page = 0; if (mode != M_SELECT) setMode (M_SELECT); }
void Play::close () { if (W.saleMode) W.saleMode = false, W.dirty = true; panel = PN_NONE, enter = false, typing = false, panelT = t, sfx ("close"); }

bool gameInit (const GameHost &h, std::string &err)
{
	H = h;
	mkdir (H.saves.c_str (), 0755);
	if (!H.tr) loadLang (H.data, H.lang);
	std::string pak = readAll (H.data + "/booster.pak"), font = readAll (H.data + "/font.bin");
	if (pak.empty ()) { err = tr ("Le fichier des modèles (booster.pak) manque."); return false; }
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
	if (P.screen == 0) P.want = { OX + 14 + 8 * sinf ((float) t * 0.043f), 0, OZ + 14 + 4 * cosf ((float) t * 0.036f) }, P.wantHalf = 6.4f, P.at = P.want;
	if (U.pressed) P.uiPress = P.overUi;
	camera (dt);
	bool run = P.screen == 0 || (!P.modal () && P.speed > 0);
	if (run) for (int i = 0; i < (P.screen ? P.speed : 1); i++) A.tick (dt);
	if (P.screen == 0) { if (A.t > 270) A.t = 150; if (A.night) A.nextDay (), A.t = 150; A.evPlan = 0; A.ev.clear (); }
	View v;
	v.at = P.at, v.half = P.screen ? P.half : 6.4f, v.yaw = P.yaw, v.w = w, v.h = h;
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
			P.sweeping = P.mode == M_SELECT && P.panel == PN_NONE && P.hg < 0 && P.hb >= 0 && needs (P.hb);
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
		if (P.screen == 1) { if (P.panel != PN_NONE) { if (P.panel != PN_DILEMMA && P.panel != PN_DAY && P.panel != PN_OUT) P.close (); } else if (P.mode != M_SELECT) setMode (M_SELECT); else if (!P.overUi) P.sel = P.hb, P.selG = -1; }
	}
	W.draw (A, (float) t, dt, P.yaw);
	int grid = P.screen == 1 && (P.mode == M_BUILD || (P.mode == M_MOVE && P.held >= 0));
	if (H.flat) glBindFramebuffer (GL_FRAMEBUFFER, (GLuint) fbo), glClearColor (0.16f, 0.14f, 0.3f, 1), glClear (GL_COLOR_BUFFER_BIT); else G.render (fbo, grid, g_cur, g_curCol);

	if (P.screen == 1) events ();
	U.over = false;
	if (P.screen == 1 && !P.demo) {	// (une fois à chaque fois que c'est plein, pas à chaque booster vendu)
		int s = A.palletN (), m = A.palletMax ();
		if (s >= m && !P.wasFull) P.wasFull = true, toast (tr ("Palettes pleines : garnissez les présentoirs, livrez, ou ajoutez une palette."), "i_boxno"); else if (s < m * 8 / 10) P.wasFull = false;
	}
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
	for (auto &h : P.hops) {
		float a = (float) (P.t - h.t0) / .55f; if (a < 0 || a > 1) continue;
		v2 s = h.a.x < -90 ? P.hudPos[6] : evAt (h.a, .6f), g = evAt (h.b, .8f); float e = a * a * (3 - 2 * a);
		U.icon ("i_box", lerp (s.x, g.x, e), lerp (s.y, g.y, e) - sinf (a * PI) * 60, 34);
	}
	P.hops.erase (std::remove_if (P.hops.begin (), P.hops.end (), [] (const Hop &h) { return P.t - h.t0 > .55; }), P.hops.end ());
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
		else if (q.panel == PN_STARUP) confetti (220), sfx ("fanfare");
		else if (q.panel == PN_OUT) sfx ("drum");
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
	return { A.evNow && EVENTS[A.evNow].match ? 1.0f : A.night ? .2f : smooth (17, 21, A.hour ()), P.speed == 0 && P.screen ? 0 : clampf ((float) n / 110, 0, 1), P.o.sound, P.o.music, P.screen == 0, P.half, 0 };
}

int gameSelftest (std::string &rep)
{
	int bad = 0;
	auto ok = [&] (bool c, const char *n) { rep += std::string (c ? "ok    " : "ÉCHEC ") + n + "\n"; bad += !c; };
	House s = A;
	A.fresh ("Essai", 7);
	ok (A.items.size () == 13 && A.staff.size () == 3 && A.exts.size () == 1, "le garage de départ");
	int b = A.place (defOf ("shelf_start"), 11, 15, 0);
	ok (b == 13 && A.items[13].reach, "poser un rayon");
	ok (A.place (defOf ("rack_a"), DOOR, GH - 1, 0) < 0, "l'entrée reste libre");
	{
		int s = 0, big = 0, wall = 0, D = defOf ("table_a"), B = defOf ("table_b");	// (une petite table va au milieu des rayons, pas une grande, et pas à cheval sur un mur)
		for (int z = 0; z < GH; z++) for (int x = 0; x < GW; x++) for (int q = 0; q < 2; q++) if (House::zoneAt (x, z) == Z_SHOP) { bool c = A.canPlace (D, x, z, q); s += c, big += A.canPlace (B, x, z, q), wall += c && House::zoneAt (q ? x : x + 1, q ? z + 1 : z) != Z_SHOP; }
		ok (s && !big && !wall, "une petite table au magasin");
	}
	for (int i = 0; i < 1600; i++) A.tick (.05f);
	ok (A.stat[ST_SALES] > 0 && !A.guests.empty (), "des clients entrent et achètent");
	int64_t m0 = A.money, box = 0; for (size_t i = 0; i < A.items.size (); i++) box += A.collect ((int) i, true);
	ok (box > 0 && A.money > m0, "vider la caisse");
	A.items[3].state = 1, A.items[3].taps = 3; for (int i = 0; i < 3; i++) A.tap (3);
	ok (A.items[3].state == 0, "débloquer la presse");
	A.money += 5000; ok (A.startExt (4, 1, 1, 0, -1, "Essai"), "donner une direction");
	for (int i = 0; i < 40000 && A.proj.phase == PH_DEV; i++) { A.tick (.05f); if (A.proj.dil >= 0) A.answer (0); if (A.night) A.nextDay (); }
	bool names = true; for (int i = 0; i < NFINDS; i++) { std::string l = findLine (i, "Nadia", "Le Kraken"); names = names && l.find ("Nadia") != l.npos && l.find ("Le Kraken") != l.npos && l.find ('$') == l.npos && l.find ('%') == l.npos; }
	ok (names, "chaque trouvaille porte ses deux noms");
	ok (A.proj.phase == PH_READY && A.proj.e.cards.size () >= 3, "l'équipe remet une maquette");
	A.money += 5000; ok (A.print (0, 0), "valider et choisir le tirage");
	for (int i = 0; i < 60000 && !A.exts[1].out; i++) { A.tick (.05f); for (size_t k = 0; k < A.items.size (); k++) { if (A.items[k].state == 1) A.tap ((int) k); if (A.items[k].mach () && A.items[k].out) A.push ((int) k, true); } if (A.night) A.nextDay (); }
	ok (A.exts[1].out, "l'extension sort de l'imprimerie");
	{
		int R = 0; for (size_t i = 0; i < A.items.size (); i++) if (A.items[i].shelf () && A.items[i].D ().fam == P_BOOST) R = (int) i;
		A.exts[0].stock += 60, A.exts[1].stock += 60; int n0 = A.palletN () + A.items[(size_t) R].n; bool good = true;
		for (int e = 0; e < 2; e++) A.setPin (R, e), good = good && A.items[(size_t) R].ext == e && A.items[(size_t) R].n > 0 && A.palletN () + A.items[(size_t) R].n == n0;
		int s0 = A.exts[1].stock; A.exts[1].stock = 0, A.items[(size_t) R].n = 0; good = good && A.pickExt (A.items[(size_t) R]) == 0; A.exts[1].stock = s0;
		House q; std::string s = A.save (); good = good && q.load (s) && q.items[(size_t) R].pin == 1;	// (gardé dans la partie, et une partie d'avant s'ouvre encore)
		ok (good, "choisir l'extension d'un présentoir");
	}
	std::string t = A.save (); static House k, k2;
	ok (k.load (t) && k2.load (k.save ()) && k.save () == k2.save () && k.money == A.money, "la sauvegarde relue est identique");
	ok (!k.load (t.substr (0, t.size () / 2)), "une sauvegarde tronquée est refusée");
	int d = A.day; for (int i = 0; i < 9000 && !A.night; i++) A.tick (.05f);
	ok (A.night && A.guests.empty (), "la journée se termine");
	A.nextDay (); ok (A.day == d + 1 && !A.night, "le lendemain commence");
	bool m = true;
	auto has = [&] (const std::string &n) { if (G.model (n.c_str ()) < 0) m = false, rep += "      modèle absent : " + n + "\n"; };
	for (int i = 0; i < NDEFS; i++) { has (DEFS[i].id); if (DEFS[i].fam >= P_BOOST && DEFS[i].fam <= P_GOODS) for (int j = 0; j < 3; j++) has (std::string (DEFS[i].id) + "_" + std::to_string (j)); }
	for (int i = 0; i < NTHEMES; i++) for (int j = 0; j < NNOUNS; j++) has (cardModel (i, j));
	for (auto &q : MEDALS) has (q.icon);
	for (auto &q : PEOPLE) has (q.model);
	for (auto &q : REGS) has (q.model);
	for (auto &q : TYPES) for (auto n : q.models) has (n);
	for (auto &q : TRADES) has (q.model);
	for (auto &q : INTENTS) has (q.icon);
	for (auto &q : TOUCHES) has (q.icon);
	for (int i = 0; i < NDILEMMAS; i++) has (DILEMMAS[i].who);
	for (int i = 1; i < NEVENTS; i++) has (EVENTS[i].icon);
	for (int i = 0; i < NFAM; i++) has (FAMS[i].icon);
	for (auto &q : LINES) has (q.icon);
	for (auto n : { "i_coin", "i_star", "i_heart", "i_people", "i_clock", "i_menu", "i_check", "i_cross", "i_crossw", "i_build", "i_move", "i_sell", "i_box", "i_stats", "i_event", "i_album", "i_print", "i_news", "i_pen", "i_van", "i_ideas", "i_weigh", "i_boxno", "i_paint", "i_fun", "i_bal", "i_lock", "i_hand", "i_rotate", "i_happy", "i_soso", "i_sad", "i_wrench", "i_bolt", "i_help", "i_photo", "i_door", "i_card", "i_crown", "i_trophy", "i_food", "shady", "sheets", "cards_p", "packs_p", "packi", "goldpack" }) has (n);
	ok (m, "chaque meuble, carte, personnage et icône a son modèle");
	A = s;
	W.reset ();
	return bad;
}

}
