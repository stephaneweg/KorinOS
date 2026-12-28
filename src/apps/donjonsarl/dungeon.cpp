// dungeon.cpp -- Donjon SARL : les règles (dungeon.h). Les groupes de héros et leur parcours, la note, le doute, l'équipe,
// l'argent, la progression, les événements, la sauvegarde. La mise en scène est dans scenes.cpp.
#include "dungeon.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <type_traits>

namespace kv {

Dungeon A;
const char *CHORE_ICON[9] = { "i_bones", "i_zzz", "i_wrench", "i_puzzle", "i_loot", "i_final", "i_hand", "i_broom", "i_coin" };

// --- un corps ---------------------------------------------------------------------------------------------------------

void Body::step (float dt)
{
	ct += dt;
	if (emoT > 0 && (emoT -= dt) <= 0) emo = nullptr;
	if (dur > 0 && ct >= dur) clip = then, ct -= dur, dur = 0;
	if (delay > 0) delay -= dt;
	else if (!way.empty ()) {
		float left = speed * dt;
		if (dur <= 0 && clip != gait) play (gait);
		while (left > 0 && !way.empty ()) {
			v2 d = way.front () - p; float l = hypotf (d.x, d.y);
			if (l > .02f) want = atan2f (d.x, d.y);
			if (l <= left) { p = way.front (), left -= l, way.erase (way.begin ()); if (way.empty ()) { if (clip == gait) play (then && dur > 0 ? then : "idle"); gait = "walk", speed = 2.1f; if (eye.x > -90) look (eye); } }
			else p = p + d * (left / l), left = 0;
		}
	}
	float q = remainderf (want - ry, 2 * PI);
	ry += q * std::min (1.0f, dt * 9);
}

// --- le plan ----------------------------------------------------------------------------------------------------------

int Dungeon::slotAt (v2 p) const
{
	int c = (int) floorf (p.x / 6);
	if (p.x < 0 || c >= cols) return -1;
	return p.y >= 0 && p.y < 6 ? c : p.y >= 13 && p.y < 19 ? NCOL + c : -1;
}
int Dungeon::placeAt (v2 p) { int k = (int) floorf (p.x / 3); return p.x >= 0 && k < NPLACE && p.y >= 7.6f && p.y < 11.4f ? k : -1; }
int Dungeon::order (int slot) const { return slot < NCOL ? slot : 2 * cols - 1 - (slot - NCOL); }

std::vector<Step> Dungeon::course (float courage) const
{
	std::vector<Step> v; bool gap = false, cut = false; int from = 0, to = 2 * cols;
	int tk = -1; for (int k = 0; k < cols * 2; k++) if (place[k].def == PK_TUNNEL) { tk = k; break; }
	if (tk >= 0 && courage < 2.5f && tk / 2 < cols - 1) from = tk / 2 + 1, to = 2 * cols - 1 - tk / 2;
	for (int i = 0; i < 2 * cols; i++) {
		if (i >= from && i < to && from) { cut = true, gap = false; continue; }
		int s = i < cols ? i : NCOL + (2 * cols - 1 - i);
		if (room[s].def < 0) { gap = true; continue; }
		v.push_back ({ s, gap, cut }), gap = cut = false;
	}
	return v;
}
bool Dungeon::near (int slot, int kind) const { int c = slot % NCOL; for (int k = std::max (0, c * 2 - 2); k < std::min (cols * 2, c * 2 + 4); k++) if (place[k].def == kind) return true; return false; }
int Dungeon::count (int def) const { int n = 0; for (int i = 0; i < NSLOT; i++) n += room[i].def == def; return n; }
int Dungeon::countPlace (int kind) const { int n = 0; for (auto &p : place) n += p.def == kind; return n; }
int Dungeon::courseN () const { int n = 0; for (auto &q : room) n += q.def >= 0; return n; }
int Dungeon::famsN () const { unsigned m = 0; for (auto &q : room) if (q.def >= 0) m |= 1u << q.D ().fam; return __builtin_popcount (m); }

int64_t Dungeon::costOf (int def) const { int n = count (def); for (auto &q : store) n += q.def == def; return (int64_t) ((float) ROOMS[def].cost * CITIES[city].build * (1 + .5f * (float) n)) / 10 * 10; }
int64_t Dungeon::placeCost (int k) const { return (int64_t) ((float) PLACES[k].cost * CITIES[city].build * (1 + .6f * (float) countPlace (k))) / 10 * 10; }
int64_t Dungeon::colCost () const { static const int C[NCOL + 1] = { 0, 0, 0, 900, 4200, 15000, 52000 }; return cols >= NCOL ? 0 : (int64_t) ((float) C[cols + 1] * CITIES[city].build); }
int64_t Dungeon::upCost (const Room &q) const { return q.level >= 3 ? 0 : (int64_t) ((float) q.D ().cost * (q.level == 1 ? 1.1f : 3.2f) + 60) / 10 * 10; }
int64_t Dungeon::tavernCost () const { static const int C[3] = { 700, 4500, 22000 }; return tavern < 3 ? C[tavern] : 0; }
int64_t Dungeon::shopCost () const { static const int C[3] = { 3200, 11000, 36000 }; return shop < 3 ? C[shop] : 0; }
int64_t Dungeon::resale (const Room &q) const { return (int64_t) ((float) q.D ().cost * (.55f + .3f * (float) (q.level - 1))); }

static bool no (Dungeon &d, const char *w) { d.why = tr (w); d.say (E_NO); return false; }

bool Dungeon::install (int slot, int def, int from)
{
	if (slot < 0 || !owned (slot)) return no (*this, "Il faut une place du parcours.");
	if (busy (slot)) return no (*this, "Des héros sont dedans. Attendez qu'ils sortent.");
	if (from >= 0) { if ((size_t) from >= store.size ()) return false; def = store[(size_t) from].def; }
	else {
		if (def < 0 || def >= NROOMDEFS || ROOMS[def].level > level) return no (*this, "Pas encore : il vous manque un niveau.");
		if (money < costOf (def)) return no (*this, "Pas assez d'argent.");
		pay (costOf (def));
	}
	Room n; if (from >= 0) n = store[(size_t) from], store.erase (store.begin () + from); else n.def = def, stat[ST_BUILT]++;
	if (room[slot].def >= 0) { Room o = room[slot]; store.push_back (o); }
	room[slot] = n, dress (slot), rebuild (), addXp (from < 0 ? 4 + ROOMS[def].level * 2 : 0, loc (slot, 3, 3), true), say (E_BUILT, loc (slot, 3, 3), 0, slot);
	return true;
}
bool Dungeon::swap (int a, int b)
{
	if (a < 0 || b < 0 || a == b || !owned (a) || !owned (b)) return no (*this, "Il faut une place du parcours.");
	if (busy (a) || busy (b)) return no (*this, "Des héros sont dedans. Attendez qu'ils sortent.");
	std::swap (room[a], room[b]);
	for (Worker &w : staff) if (w.slot == a) w.slot = b; else if (w.slot == b) w.slot = a;
	dress (a), dress (b), rebuild (), say (E_BUILT, loc (b, 3, 3), 1, b);
	return true;
}
bool Dungeon::stash (int slot)
{
	if (!owned (slot) || room[slot].def < 0) return false;
	if (busy (slot)) return no (*this, "Des héros sont dedans. Attendez qu'ils sortent.");
	store.push_back (room[slot]), room[slot] = Room (), dress (slot), rebuild (), say (E_BUILT, loc (slot, 3, 3), 1, slot);
	return true;
}
bool Dungeon::sell (int i)
{
	if (i < 0 || (size_t) i >= store.size ()) return false;
	int64_t n = resale (store[(size_t) i]);
	store.erase (store.begin () + i), money += n, d.other += n, say (E_MONEY, { -1, -1 }, n, 1);
	return true;
}
bool Dungeon::upgrade (int slot)
{
	if (!owned (slot) || room[slot].def < 0) return false;
	Room &q = room[slot];
	if (q.level >= 3) return no (*this, "Cette salle est déjà au mieux.");
	if (q.level >= star) return no (*this, "Il faut une étoile de plus.");
	if (money < upCost (q)) return no (*this, "Pas assez d'argent.");
	pay (upCost (q)), q.level++, stat[ST_UPGRADES]++, rev++, addXp (6 + q.D ().level, loc (slot, 3, 3), true), say (E_BUILT, loc (slot, 3, 3), 2, slot);
	return true;
}
bool Dungeon::setPlace (int k, int kind)
{
	if (k < 0 || k >= cols * 2 || star < 2) return no (*this, "Les coulisses ouvrent à la deuxième étoile.");
	if (kind < 0 || kind >= NPLACES || PLACES[kind].level > level) return no (*this, "Pas encore : il vous manque un niveau.");
	if (place[k].def >= 0) return no (*this, "Cette place est prise.");
	if (!PLACES[kind].local && countPlace (kind)) return no (*this, "Un seul suffit pour tout le donjon.");
	if (kind == PK_TUNNEL && k / 2 >= cols - 1) return no (*this, "Trop près de l'escalier : il ne raccourcirait rien.");
	if (money < placeCost (kind)) return no (*this, "Pas assez d'argent.");
	pay (placeCost (kind)), place[k].def = kind, stat[ST_BUILT]++, rebuild (), addXp (10 + PLACES[kind].level, { (float) k * 3 + 1.5f, 9.5f }, true), say (E_BUILT, { (float) k * 3 + 1.5f, 9.5f });
	return true;
}
bool Dungeon::clearPlace (int k)
{
	if (k < 0 || k >= NPLACE || place[k].def < 0) return false;
	int64_t n = PLACES[place[k].def].cost / 2; money += n, d.other += n, say (E_MONEY, { (float) k * 3 + 1.5f, 9.5f }, n, 1), place[k] = Place (), rebuild ();
	return true;
}
bool Dungeon::dig ()
{
	if (cols >= NCOL) return no (*this, "Il n'y a plus rien à creuser. C'est de la roche, puis la mer.");
	if (cols >= star + 2) return no (*this, "Il faut une étoile de plus.");
	if (money < colCost ()) return no (*this, "Pas assez d'argent.");
	if (std::any_of (groups.begin (), groups.end (), [&] (Group &g) { return g.st > G_QUEUE && g.st < G_SHOP; })) { for (Group &g : groups) for (Step &s : g.path) (void) s; }
	pay (colCost ()), cols++, rebuild (), addXp (30 * cols, { (float) cols * 6 - 3, 9 }, true), say (E_COL, { (float) cols * 6 - 3, 9 }, cols);
	return true;
}
bool Dungeon::buyTavern ()
{
	if (star < 2) return no (*this, "Il faut une étoile de plus.");
	if (tavern >= 3) return no (*this, "Déjà au mieux.");
	if (money < tavernCost ()) return no (*this, "Pas assez d'argent.");
	pay (tavernCost ()), tavern++, rev++, addXp (25 * tavern, { -3.5f, 3 }, true), say (E_BUILT, { -3.5f, 3 }); return true;
}
bool Dungeon::buyShop ()
{
	if (star < 3) return no (*this, "Il faut une étoile de plus.");
	if (shop >= 3) return no (*this, "Déjà au mieux.");
	if (money < shopCost ()) return no (*this, "Pas assez d'argent.");
	pay (shopCost ()), shop++, rev++, addXp (40 * shop, { -3.5f, 16 }, true), say (E_BUILT, { -3.5f, 16 }); return true;
}
bool Dungeon::setStone (int k)
{
	if (k < 0 || k >= NSTONES || k == stone) return false;
	if (!(stones >> k & 1)) { if (STONES[k].level > level) return no (*this, "Pas encore : il vous manque un niveau."); if (money < STONES[k].cost) return no (*this, "Pas assez d'argent."); pay (STONES[k].cost), stones |= 1u << k; }
	stone = k, rev++, say (E_BUILT, { (float) cols * 3, 9 }, 3); return true;
}

void Dungeon::rebuild ()
{
	rev++;
	for (Worker &w : staff) { if (w.slot >= 0 && !fits (w, w.slot)) w.slot = -1; w.chore = 0; if (w.st) w.st = 0, w.b.stop (); }
	for (Worker &w : staff) if (w.slot < 0 && (w.trade == T_ACTOR || w.trade == T_STAR)) for (int i = 0; i < NSLOT; i++) if (fits (w, i) && std::none_of (staff.begin (), staff.end (), [&] (Worker &q) { return q.slot == i; })) { w.slot = i; break; }
}

// --- le spectacle : la note -------------------------------------------------------------------------------------------

float Dungeon::fun (int def, int lv, int notch, int type, float courage, Track &k, float ext, bool last) const
{
	const RoomDef &D = ROOMS[def]; const TypeDef &T = TYPES[type];
	static const float DN[3] = { .60f, 1, 1.35f }, SN[3] = { .88f, 1, 1.10f };
	float d = D.danger * DN[notch], s = D.surprise * SN[notch], like = T.like[D.fam];
	if (type == H_FAMILY && D.fam == FIGHT && d < 1.7f) like = 1.05f;	// (tout doux, même les petits tapent)
	float x = (43 + 6.5f * (float) (lv - 1) + std::min (11.0f, D.value * .4f)) * like + s * 3.1f + D.loot * 4.5f + ext;
	if (evNow == EV_HORROR && (D.fam == FIGHT || D.fam == TRAP)) x += 14;
	if (evNow == EV_TREASURE && D.fam == LOOT) x += 16;
	if (evNow == EV_TOURNEY && D.fam == FIGHT) x += 10;
	if (D.fam == REST) x += k.tension >= 4 ? 17 : k.tension < 1.5f ? -14 : 2;
	if (D.danger > 0) { float over = d - courage; if (over > .8f) x -= (over - .8f) * 13; else if (over < -2.2f) x += (over + 2.2f) * 8; }
	if (k.last == D.fam) k.run++; else k.run = 0;
	x *= k.run == 0 ? 1 : k.run == 1 ? .86f : .66f;
	if (k.rooms >> def & 1) x *= .72f;
	if (!(k.fams >> D.fam & 1)) x += 4;
	int nf = __builtin_popcount (k.fams);
	if (D.fam == FINAL) x += (float) std::min (nf, 5) * 2.6f + std::min (10.0f, k.tension) * 1.1f, x *= last ? 1 : .72f;
	if (type == H_VETERAN) x += (float) nf * 3.2f - 7;
	k.fams |= 1u << D.fam, k.rooms |= 1u << def, k.last = D.fam;
	k.tension = D.fam == REST ? std::max (0.0f, k.tension - D.rest * 1.5f) : k.tension + d + s * .4f;
	return clampf (x, 0, 100);
}
float Dungeon::extra (int slot) const
{
	float x = near (slot, PK_COSTUMES) ? 6.0f : 0;
	for (const Worker &w : staff) if (w.slot == slot) x += 4.0f + 3.0f * (float) w.level + (w.has (TR_HAM) ? 3 : w.has (TR_FUNNY) ? 2 : w.has (TR_CLUMSY) ? -1 : 0);
	return x + (buff[B_FUN] > 0 ? 6 : buff[B_FUN] < 0 ? -5 : 0);
}
float Dungeon::ticket (const std::vector<Step> &p) const
{
	static const float PN[3] = { .78f, 1, 1.25f };
	float v = 4; for (const Step &s : p) if (room[s.slot].def >= 0) v += valueOf (room[s.slot]);
	return v * PN[price] * CITIES[city].money * (1 + .15f * (float) bonus);
}
int Dungeon::chainAt (const std::vector<Step> &p, size_t i) const
{
	int best = -1; size_t bl = 0;
	for (int c = 0; c < NCHAINS; c++) {
		const ChainDef &C = CHAINS[c]; size_t n = C.seq[2] ? 3 : 2; bool ok = true; long j = (long) i;
		for (size_t q = n; q-- && ok; ) {
			const char *w = C.seq[q];
			if (!strcmp (w, ".void")) { ok = (size_t) (j + 1) < p.size () && p[(size_t) (j + 1)].gap; continue; }
			if (j < 0 || room[p[(size_t) j].slot].def < 0) { ok = false; break; }
			const RoomDef &D = room[p[(size_t) j].slot].D ();
			static const char *F[NFAM] = { "", ".fight", ".trap", ".puzzle", ".rest", ".loot", ".final" };
			ok = w[0] == '.' ? !strcmp (w, F[D.fam]) : !strcmp (w, D.id);
			if (q && p[(size_t) j].gap && strcmp (C.seq[q - 1], ".void")) ok = false;	// (un couloir vide coupe l'élan)
			j--;
		}
		if (!ok) continue;
		size_t len = n * 2 + (C.seq[0][0] != '.') + (C.seq[1][0] != '.');
		if (len > bl) bl = len, best = c;
	}
	return best;
}

void Dungeon::doubt (Group &g, float n, int w)
{
	if (countPlace (PK_CONTROL)) n *= .75f;
	if (buff[B_DOUBT] > 0) n *= .7f;
	if (g.special == EV_STAG) n *= .4f;	// (ils ont bu)
	g.doubt += n; if (w == WY_SEEN) g.spy++;
}

// --- la main du joueur ------------------------------------------------------------------------------------------------

int Dungeon::sweep (v2 p, float rad)
{
	int n = 0;
	for (size_t i = chores.size (); i--; ) if (hypotf (chores[i].p.x - p.x, chores[i].p.y - p.y) < rad && !(chores[i].must () && room[chores[i].slot].group > 0)) {	// (pas devant les héros)
		if (settle ((int) i, true)) n++, combo++, comboT = 1.6f, addXp (1);
	}
	if (n && combo == 4) stat[ST_SWEEPS]++;
	if (n && combo >= 3) say (E_COMBO, p, combo);
	bestCombo = std::max (bestCombo, combo);
	return n;
}
bool Dungeon::diversion ()
{
	if (divert > 0) return no (*this, "La chauve-souris reprend son souffle.");
	int n = 0; for (Group &g : groups) if (g.st > G_QUEUE && g.st < G_SHOP) { n++; g.doubt = std::max (0.0f, g.doubt - 45); for (Hero &h : g.h) if (!h.out) { h.b.feel ("i_bat", 2); if (h.b.dur <= 0 && !h.b.moving () && g.st != G_SCENE) h.b.play ("look", 1.6f); } }
	if (!n) return no (*this, "Personne à distraire pour l'instant.");
	divert = countPlace (PK_CONTROL) ? 22 : 45, divertT = 2.6f, stat[ST_DIVERSIONS]++, say (E_DIVERT);
	return true;
}
bool Dungeon::tapMonster ()
{
	if (evNow != EV_MONSTER || monsterSlot < 0) return false;
	say (E_TAP, monster.p, monsterTaps); monster.play ("hit", .4f);
	if (--monsterTaps <= 0) { evGain = goodDay () / 8, evT = 0; }
	else { std::vector<int> v; for (int i = 0; i < cols; i++) v.push_back (i), v.push_back (i + NCOL); monsterSlot = v[(size_t) r.i ((int) v.size ())]; monster.p = loc (monsterSlot, r.f (1.5f, 4.5f), r.f (2.5f, 4.5f)); }
	return true;
}
void Dungeon::breaker () { if (evNow == EV_BLACKOUT && breakers > 0) { breakers--, say (E_BREAKER, { -1, -1 }, breakers); if (!breakers) evT = 0; } }
int64_t Dungeon::strikeCost () const { return goodDay () / 5 + 60; }
bool Dungeon::payStrike () { if (evNow != EV_STRIKE) return false; if (money < strikeCost ()) return no (*this, "Pas assez d'argent."); evA = 1, pay (strikeCost ()), d.other -= strikeCost (), evT = 0; return true; }

// --- un groupe --------------------------------------------------------------------------------------------------------

float Dungeon::interval () const
{
	float h = hour (), k = (.62f + .13f * rep) * (1 + .13f * (float) (star - 1)) * CITIES[city].crowd * (1 + .02f * (float) std::min (bonus, 10));
	if (h > 12 && h < 14.5f) k *= 1.2f;
	if (buff[B_CROWD] > 0) k *= 1.15f; else if (buff[B_CROWD] < 0) k *= .87f;
	if (evNow == EV_RAIN) k *= 1.3f; else if (evNow && EVENTS[evNow].launched) k *= 1.25f;
	if (price == 0) k *= 1.08f; else if (price == 2) k *= .93f;
	return clampf (27 / k, 12.5f, 40);
}

static const v2 QSPOT[6] = { { -1.5f, 3.1f }, { -3.7f, 3.5f }, { -5.7f, 3.0f }, { -8.6f, 3.2f }, { -8.8f, 6.2f }, { -8.8f, 9.4f } };
static const v2 FORM[5] = { { .35f, -.35f }, { .15f, .55f }, { -.55f, -.65f }, { -.70f, .35f }, { -1.1f, 0 } };

void Dungeon::spawnGroup (int special, bool grand)
{
	Group g; g.id = nextId++, g.special = special, g.grand = grand;
	int n = 2 + (r.f () < .62f) + (r.f () < .16f + .05f * (float) star) + (grand ? 1 : 0); n = std::min (n, 4);
	bool fam = special == EV_FAMILY || (!special && !grand && star >= 2 && evNow != EV_HORROR && r.f () < .20f);
	std::vector<int> can; for (int i = 0; i < NTYPES; i++) if (TYPES[i].star <= star && i != H_FAMILY) can.push_back (i);
	int main = can[(size_t) r.i ((int) can.size ())];
	for (int i = 0; i < n; i++) {
		Hero h; h.type = fam ? H_FAMILY : i && r.f () < .7f ? can[(size_t) r.i ((int) can.size ())] : main;
		if (special == EV_STAG) h.type = H_BARBARIAN; else if (special == EV_TOURNEY) h.type = star >= 3 && r.f () < .4f ? H_VETERAN : H_KNIGHT; else if (special == EV_TREASURE && r.f () < .6f) h.type = H_THIEF; else if (special == EV_THEATRE && star >= 3 && r.f () < .55f) h.type = H_BARD;
		const TypeDef &T = TYPES[h.type];
		h.first = r.i (NFIRST), h.courage = T.courage + r.f (-.4f, .6f), h.purse = T.purse * r.f (.8f, 1.25f);
		h.b.model = T.models[h.type == H_FAMILY ? (i == 0 ? 0 : 1 + r.i (2)) : r.i (3)], h.b.var = h.type == H_VETERAN ? 7 : r.i (5), h.b.item[0] = T.item[0], h.b.item[1] = T.item[1];
		if (h.type == H_FAMILY && i) h.b.scale = r.f (.60f, .72f), h.courage -= .3f;
		if (h.type == H_FAMILY && !i && r.f () < .5f) h.b.model = "ranger", h.b.item[1] = nullptr;
		h.b.p = v2 { -10.2f, 32 } + v2 { FORM[i].y * .8f, -FORM[i].x * 1.2f }, h.b.ry = h.b.want = PI, h.b.speed = 2.3f;
		g.h.push_back (h);
	}
	auto star_ = [&] (int who, int type) { Hero &h = g.h[0]; h.person = who, h.b.model = PEOPLE[who].model, h.b.var = PEOPLE[who].variant, h.b.scale = 1; h.type = type, h.b.item[0] = TYPES[type].item[0], h.b.item[1] = TYPES[type].item[1]; };
	if (special == EV_INSPECT) star_ (W_PINCE, H_KNIGHT); else if (special == EV_CRITIC) star_ (W_GUILDA, H_RANGER); else if (special == EV_CHOSEN) g.h[0].b.hat = "x_crown";
	else if (!special && !fam && weekday () == 1 && t > 60 && std::none_of (reviews.begin (), reviews.end (), [&] (Review &q) { return q.day == day && q.person == W_PERCEVAL; }) && std::none_of (groups.begin (), groups.end (), [] (Group &q) { return q.h[0].person == W_PERCEVAL; })) star_ (W_PERCEVAL, H_KNIGHT);
	else if (star >= 5 && !special && !fam && weekday () == 4 && r.f () < .15f && std::none_of (groups.begin (), groups.end (), [] (Group &q) { return q.h[0].person == W_OUBLIETTE; })) star_ (W_OUBLIETTE, H_VETERAN);
	float cmin = 9; for (Hero &h : g.h) cmin = std::min (cmin, h.courage);
	g.path = course (cmin); if (special == EV_CHOSEN || special == EV_INSPECT) g.path = course ();
	int k = 0; for (Group &q : groups) k += q.st <= G_QUEUE;
	for (size_t i = 0; i < g.h.size (); i++) { Body &b = g.h[i].b; b.go (v2 { -10.2f, QSPOT[std::min (k, 5)].y } + v2 { FORM[i].y * .6f, FORM[i].x * .5f }); }
	groups.push_back (g);
}

void Dungeon::queue_ ()
{
	int k = 0;
	for (Group &g : groups) if (g.st == G_QUEUE) {
		int s = std::min (k++, 5);
		if (g.spot == s) continue;
		g.spot = s;
		for (size_t i = 0; i < g.h.size (); i++) { Body &b = g.h[i].b; if (b.p.x < -7.5f && s < 3) b.go ({ -7.6f, 3.1f }); b.go (QSPOT[s] + v2 { FORM[i].x, FORM[i].y }), b.eye = s < 3 ? v2 { 0.5f, 3 } : v2 { -6, 3 }, b.delay = .15f * (float) i; }
	}
}

// le groupe quitte la salle où il est, et va vers la suivante (ou vers la sortie)
void Dungeon::advance (Group &g)
{
	v2 from; bool in = g.st == G_DOOR || g.st == G_SCENE; int prev = in ? g.path[(size_t) g.at].slot : -1;
	if (in) { room[prev].group = -1, room[prev].t = 1.4f, g.at++; }
	else {
		g.at = 0, d.groups++, stat[ST_GROUPS]++, d.heroes += (int) g.h.size (), stat[ST_HEROES] += (int64_t) g.h.size (), weekG += (int64_t) g.h.size ();
		g.ticket = ticket (g.path) * (g.grand ? 2 : 1);
		int64_t n = (int64_t) (g.ticket * (float) g.h.size () + .5f); d.tickets += n, earn (n, { .2f, 3 }, 0, true), say (E_TICKET, { 0, 3 });
	}
	g.wait = 0;
	bool leaving = (size_t) g.at >= g.path.size ();
	int s = leaving ? -1 : g.path[(size_t) g.at].slot;
	if (!leaving) room[s].group = g.id, room[s].t = -1, g.st = G_WALK;
	float shopX = -3.6f; if (leaving) g.st = shop ? G_SHOP : G_LEAVE, g.t = 0;
	int i = 0;
	for (Hero &h : g.h) {
		if (h.out) continue;
		Body &b = h.b; int k = i++;
		b.stop (), b.delay = .22f * (float) k, b.speed = 2.6f, b.gait = h.b.model[0] == 'k' && h.b.model[1] == 'i' ? "walk2" : "walk", b.dur = 0; if (b.clip != b.gait) b.play ("idle");
		auto go = [&] (float x, float z) { b.go ({ x, z }); };
		if (prev >= 0) {
			bool cut = !leaving && g.path[(size_t) g.at].cut;
			if (cut) { int tk = 0; for (int q = 0; q < cols * 2; q++) if (place[q].def == PK_TUNNEL) { tk = q; break; } float x = tunnelX (tk); go (x, 5.2f), go (x, 13.9f), b.speed = 3; }
			else {
				v2 e = loc (prev, 6, 3); go (e.x, e.y);
				if (prev < NCOL && (leaving || s >= NCOL)) go ((float) cols * 6 + 1.5f, 3), go ((float) cols * 6 + 1.5f, 16), go ((float) cols * 6, 16);
			}
		} else { go (0, 3); if (!leaving && s >= NCOL) go ((float) cols * 6 + 1.5f, 3), go ((float) cols * 6 + 1.5f, 16), go ((float) cols * 6, 16); }
		if (leaving) { go (0, 16); if (shop) { static const v2 T[4] = { { -.4f, -.7f }, { .9f, .4f }, { -1.6f, .3f }, { .2f, .9f } }; go (shopX + T[k & 3].x, 15.6f + T[k & 3].y), b.eye = { -3.5f + (k & 1 ? 2.0f : -1.4f), 13.5f }; } }
		else { static const v2 SPOT[4] = { { 1.7f, 3.3f }, { 1.3f, 4.4f }, { 2.3f, 4.5f }, { 1.0f, 2.5f } }; v2 q = loc (s, SPOT[k & 3].x, SPOT[k & 3].y); b.go (q), b.eye = loc (s, 4, 3); }
	}
}

void Dungeon::knock (Group &g, int slot)	// trop dur pour l'un d'eux
{
	const Room &R = room[slot]; static const float DN[3] = { .60f, 1, 1.35f };
	if (g.special == EV_CHOSEN || g.ko) return;
	for (Hero &h : g.h) if (!h.out) {
		float over = R.D ().danger * DN[R.notch] - h.courage;
		if (over < 1.3f || r.f () > .06f + .10f * over) continue;
		stat[ST_KO]++, d.ko++, g.ko++, g.hard = R.def, say (E_KO, h.b.p);
		h.why = WY_HARD, h.fav = R.def;
		if (h.type == H_FAMILY) { h.b.feel ("i_fear", 2.5f); h.sum -= 25; continue; }	// (les petits ont eu peur, c'est tout)
		h.out = true, h.b.hide = true;
		Patient q; q.b = h.b, q.b.hide = false, q.b.stop (), q.b.play ("ko", .8f, "lie"), q.t = 2.2f, q.bed = -1; beds.push_back (q);
		if (!countPlace (PK_INFIRMARY)) { int64_t n = (int64_t) g.ticket; pay (n), d.other -= n; }
		break;
	}
	if (!g.lead ()) g.h[0].out = false, g.h[0].b.hide = false;
}

static int pickWhy (const Dungeon &d, const Group &g, const Hero &h, float sat)
{
	if (g.caught) return WY_CAUGHT;
	if (h.why == WY_HARD) return WY_HARD;
	bool fin = !g.path.empty () && d.room[g.path.back ().slot].def >= 0 && d.room[g.path.back ().slot].D ().fam == FINAL;
	if (sat >= 66) return fin && h.last >= h.best - 4 && h.last > 74 ? WY_FINAL : g.nchain && h.first % 3 == 0 ? WY_CHAIN : h.first % 2 && h.fav >= 0 ? WY_ROOM : WY_GREAT;
	if (g.spy) return WY_SEEN;
	if (g.mess > 1) return WY_MESS;
	if (g.wait > 40) return WY_WAIT;
	if (h.k.run >= 2) return WY_SAME;
	if (sat >= 53) return h.fav >= 0 && h.first % 2 ? WY_ROOM : WY_OK;
	if (d.price == 2) return WY_PRICE;
	if (!fin && d.star > 1) return WY_NOFINAL;
	return WY_DULL;
}

void Dungeon::rate (Group &g)
{
	int fam = 0; for (const Step &s : g.path) fam += room[s.slot].def >= 0;
	bool fin = !g.path.empty () && room[g.path.back ().slot].def >= 0 && room[g.path.back ().slot].D ().fam == FINAL;
	float tot = 0; int cnt = 0;
	for (Hero &h : g.h) {
		float n = (float) std::max (1, h.n), sat = .5f * h.sum / n + .25f * h.best + .25f * h.last;
		sat += (float) std::min (g.nchain, 4) * 2.2f - .28f * g.doubt - std::min (16.0f, std::max (0.0f, g.wait - 25) * .4f) - (price == 2 ? 6.0f : price == 0 ? -5.0f : 0);
		if (star > 1 && !fin) sat -= 9;
		sat -= 4.0f * (float) std::max (0, star + 1 - fam); sat += 3 - 5.6f * (float) (star - 1);	// (on attend toujours un peu plus)
		if (g.special && EVENTS[g.special].launched) sat += 4;
		if (h.out) sat = countPlace (PK_INFIRMARY) ? std::max (sat - 8, 45.0f) : 25;
		if (g.caught) sat = 5; if (g.angry) sat = 15;
		h.note = sat >= 80 ? 5 : sat >= 66 ? 4 : sat >= 52 ? 3 : sat >= 37 ? 2 : 1;
		int w = g.angry ? WY_LEFT : pickWhy (*this, g, h, sat);
		float k = g.special == EV_CRITIC && h.person >= 0 ? 10.0f : g.special == EV_THEATRE ? 3 : h.type == H_BARD || g.grand ? 2 : 1;
		float pull = ((float) h.note - rep) * .0085f * k; if (pull < 0 && countPlace (PK_COMPLAINTS)) pull *= .5f;
		rep = clampf (rep + pull, 1, 5);
		stat[ST_HAPPY] += h.note >= 4, d.happy += h.note >= 4, stat[ST_FIVES] += h.note == 5, d.stars += h.note, d.notes++; tot += (float) h.note, cnt++;
		if (&h == &g.h[0] || h.note <= 2 || h.person >= 0 || r.f () < .2f) { Review q; q.day = day, q.stars = h.note, q.why = w, q.k = r.i (4), q.def = w == WY_FINAL && fin ? room[g.path.back ().slot].def : w == WY_HARD && g.hard >= 0 ? g.hard : h.fav, q.type = h.type, q.first = h.first, q.person = h.person; if ((w == WY_ROOM || w == WY_FINAL) && q.def < 0) q.why = WY_OK; if ((w == WY_HARD || w == WY_MESS) && q.def < 0) q.k &= 2; reviews.push_back (q); }
	}
	if (reviews.size () > 40) reviews.erase (reviews.begin (), reviews.end () - 40);
	float m = tot / (float) std::max (1, cnt); g.stars = (int) (m + .5f);
	bestNote = std::max (bestNote, (int) (m * 10));
	if (!g.angry) addXp ((int) ((m * 2.4f + (float) fam) * (1 + .40f * (float) (star - 1))));
	say (E_STARS, g.lead () ? g.lead ()->b.p : v2 { -3, 16 }, (int64_t) (m * 10), g.stars);
	if (g.special == EV_INSPECT) evA = m >= 3.7f ? 1 : -1, evT = 0; else if (g.special == EV_CRITIC) evA = g.stars, evT = 0; else if (g.special == EV_CHOSEN) evA = !g.caught && fin && g.h[0].last >= 62 ? 1 : -1, evT = 0;
}

void Dungeon::out (Group &g)	// dehors, vers la route
{
	g.st = G_LEAVE, g.t = 0; int i = 0;
	for (Hero &h : g.h) if (!h.out) {
		Body &b = h.b; b.stop (), b.delay = .25f * (float) i++; b.speed = g.caught ? 3.4f : 2.3f, b.gait = g.caught ? "run" : "walk", b.dur = 0;
		if (b.p.x > -6.9f) { if (b.p.y < 7) b.go ({ -7.3f, 3 }); else { if (b.p.x > 0) b.go ({ -.4f, 16 }); b.go ({ -7.6f, 16.0f }); } }
		b.go ({ -11.2f + .25f * (float) (i & 1), 17.0f }), b.go ({ -11.2f + .25f * (float) (i & 1), 34 });
	}
}

void Dungeon::stepGroup (Group &g, float dt)
{
	bool still = true; for (Hero &h : g.h) { if (!h.out) still &= !h.b.moving (); h.b.step (dt); }
	g.t += dt;
	bool strikeNow = evNow == EV_BLACKOUT && g.st == G_SCENE; if (strikeNow) doubt (g, dt * 2.2f, WY_SEEN);
	if (g.doubt >= 100 && !g.caught && g.st > G_QUEUE && g.st < G_SHOP) {	// ils ont compris
		g.caught = true, stat[ST_CAUGHT]++, say (E_CAUGHT, g.lead ()->b.p);
		for (Step &s : g.path) if (room[s.slot].group == g.id) room[s.slot].group = -1, room[s.slot].t = 1.5f, room[s.slot].prompt = 0;
		for (Hero &h : g.h) h.b.feel ("i_sad", 4);
		int cur = std::clamp (g.at, 0, (int) g.path.size () - 1), s = g.path.empty () ? 0 : g.path[(size_t) cur].slot;
		if (room[s].def >= 0) end (s, g);
		rate (g), out (g);
		for (Hero &h : g.h) if (!h.out) { std::vector<v2> w = h.b.way; h.b.way.clear (); if (s < NCOL && h.b.p.y < 7) { h.b.go ({ .2f, 3 }); h.b.go ({ -7.3f, 3 }); h.b.go ({ -11.2f, 6 }); } else h.b.go ({ 0, 16 }), h.b.go ({ -7.6f, 16.0f }), h.b.go ({ -11.2f, 17 }); h.b.go ({ -11.2f, 34 }); }
		return;
	}
	switch (g.st) {
	case G_ARRIVE: if (still) g.st = G_QUEUE, g.spot = -1, queue_ (); break;
	case G_QUEUE: {
		g.wait += dt * (evNow == EV_RAIN ? .3f : tavern ? .55f : 1); g.seen += dt;
		if (tavern && g.spot >= 0 && g.spot < 3 && still && g.seen > 3) {	// une chope
			g.seen = -999; bool bar = std::any_of (staff.begin (), staff.end (), [&] (Worker &w) { return w.trade == T_HOST && w.slot == 0; });
			float pr = (2 + .11f * ticket (g.path)) * (.8f + .35f * (float) tavern) * (evNow == EV_RAIN || evNow == EV_STAG ? 1.8f : 1) * (bar ? 1.35f : .8f);
			for (const Worker &w : staff) if (w.trade == T_HOST && w.slot == 0) pr *= 1 + .12f * (float) (w.level - 1) + (w.has (TR_CHATTY) ? .25f : 0);
			int64_t n = 0; for (Hero &h : g.h) if (r.f () < .72f) { n += (int64_t) (pr * h.purse + .5f), d.beers++, stat[ST_BEERS]++; if (h.b.dur <= 0) h.b.play ("drink", 2.6f), h.b.feel ("i_beer"); }
			if (n) d.tavern += n, earn (n, g.h[0].b.p, 1, true), say (E_BEER, g.h[0].b.p);
		}
		const Group *first = nullptr; for (const Group &q : groups) if (q.st == G_QUEUE) { first = &q; break; }
		if (first == &g && still) {
			float cmin = 9; for (Hero &h : g.h) cmin = std::min (cmin, h.courage); g.path = course (g.special == EV_CHOSEN || g.special == EV_INSPECT ? 9 : cmin);
			if (!g.path.empty ()) { int s = g.path[0].slot; if (room[s].group <= 0) g.delay += dt; if (room[s].group == 0 && (!doable (s) || g.delay > (manned (s) ? 11 : 7))) { advance (g), queue_ (); break; } }
		}
		if (g.wait > 62 && g.special != EV_INSPECT) { g.angry = true, d.away += (int) g.h.size (); for (Hero &h : g.h) h.b.feel ("i_sad", 4); rate (g), out (g), queue_ (); }
		break; }
	case G_WALK: if (still) g.st = G_SCENE, begin (g.path[(size_t) g.at].slot, g); break;
	case G_SCENE: break;		// (stepRoom)
	case G_DOOR: {
		g.wait += dt * .8f;
		if ((size_t) g.at + 1 >= g.path.size ()) { advance (g); break; }
		int s = g.path[(size_t) g.at + 1].slot;
		if (room[s].def < 0) { g.path.erase (g.path.begin () + g.at + 1); break; }
		if (room[s].group <= 0) g.delay += dt;	// (la patience part de la salle libre : le temps de la remettre en place)
		if (room[s].group == 0 && (!doable (s) || g.delay > (manned (s) ? 10 : 6))) advance (g);
		else if (g.delay > 2.5f && r.f () < dt * .25f) for (Hero &h : g.h) if (!h.out && h.b.dur <= 0 && r.f () < .5f) h.b.play ("yawn", 2.0f), h.b.feel ("i_clock");
		break; }
	case G_SHOP:
		if (still && g.t > 5.5f) {
			bool till = false; float pr = (2 + .16f * g.ticket) * (.75f + .35f * (float) shop); for (const Worker &w : staff) if (w.trade == T_HOST && w.slot == 1) till = true, pr *= 1 + .12f * (float) (w.level - 1) + (w.has (TR_CHATTY) ? .25f : 0);
			pr *= till ? 1.35f : .8f;
			int64_t n = 0; for (Hero &h : g.h) if (!h.out && r.f () < clampf (h.favS / 105 + (h.type == H_FAMILY ? .15f : 0), .08f, .95f)) { n += (int64_t) (pr * h.purse + .5f), d.gifts++, stat[ST_SOUVENIRS]++, h.b.hat = "x_prize", h.b.play ("cheer", .9f), h.b.feel ("i_bag"); }
			if (n) d.shop += n, earn (n, { -3.5f, 14.6f }, 2, true), say (E_GIFT, { -3.5f, 14.6f });
			rate (g), out (g);
		}
		break;
	case G_LEAVE: if (!g.stars) rate (g), out (g); if (still && g.t > 1) g.st = G_GONE; break;
	default: break;
	}
}

void Dungeon::stepRoom (int s, float dt)
{
	Room &R = room[s];
	for (Fx &f : R.fx) { float q = f.t - f.v, m = f.s * dt; f.v = fabsf (q) <= m ? f.t : f.v + (q > 0 ? m : -m); }
	for (size_t i = 0; i < R.cast.size (); i++) {
		Actor &c = R.cast[i]; c.b.step (dt);
		if (c.st == AC_RISE && (c.t -= dt) <= 0) {	// debout : il rentre à sa place
			c.st = AC_READY; v2 q = c.home;
			if (hypotf (c.b.p.x - q.x, c.b.p.y - q.y) > .2f && !c.b.moving ()) c.b.go (q); c.b.eye = loc (s, .5f, 3.6f);
			if (R.group == 0 && r.f () < .25f) c.b.feel ("i_cup", 1.5f);
		} else if (c.st == AC_READY && R.def == RK_CRYPT && R.group <= 0 && !c.b.moving () && !c.b.hide) { c.b.hide = true, R.set ((int) i, 0, 3); }
	}
	if (R.group < 0) { if ((R.t -= dt) <= 0) R.group = 0, R.t = -1; return; }
	if (R.group == 0 || R.t < 0) {
		if (R.group == 0 && !doable (s) && r.f () < dt * .06f && !R.cast.empty ()) { Actor &c = R.cast[(size_t) r.i ((int) R.cast.size ())]; if (c.st == AC_READY && !c.b.moving () && c.b.dur <= 0 && strcmp (c.b.model, "dragon")) { static const char *K[4] = { "look", "yawn", "dance", "swing" }; int k = r.i (4); c.b.play (K[k], k == 3 ? .72f : k == 1 ? 2.0f : 2.4f, c.b.clip); } }
		return;
	}
	Group *g = group (R.group); if (!g) { R.group = 0, R.t = -1; return; }
	float a = R.t, b = R.t + dt; R.t = b;
	scene (s, *g, a, b);
	if (b < R.D ().dur) return;
	R.t = -1, R.prompt = 0;
	// la note de cette salle
	size_t i = (size_t) g->at; bool last = i + 1 >= g->path.size (); float ex = extra (s) + (R.prompted ? 8 : R.missed ? -7 : 0) - 7.0f * (float) std::min (g->mess, 4);
	if (evNow == EV_MONSTER && monsterSlot == s) ex += 14;
	int ch = chainAt (g->path, i);
	if (ch >= 0) { ex += 7, g->nchain++; if (!chain[ch]) { chain[ch] = 1, stat[ST_CHAINS]++; int64_t n = goodDay () / 12 + 30; earn (n, loc (s, 3, 3), 3, true), addXp (15 + level * 2, loc (s, 3, 3), true); } say (E_CHAIN, loc (s, 3, 2.6f), chain[ch]++ == 1, ch); chain[ch] = std::min<uint8_t> (chain[ch], 2); }
	float tot = 0; int cnt = 0;
	for (Hero &h : g->h) if (!h.out) {
		float x = fun (R.def, R.level, R.notch, h.type, h.courage, h.k, ex, last);
		h.sum += x, h.n++, h.last = x; if (x > h.best) h.best = x; if (x > h.favS) h.favS = x, h.fav = R.def;
		float &m = R.by[h.type]; m = m <= 0 ? x : lerp (m, x, .2f); tot += x, cnt++;
		h.b.feel (x >= 80 ? "i_wow" : x >= 62 ? "i_happy" : x >= 45 ? "i_soso" : "i_sad", 2.0f);
	}
	tot /= (float) std::max (1, cnt); R.avg = R.avg <= 0 ? tot : lerp (R.avg, tot, .15f);
	say (E_NOTE, loc (s, 2.5f, 3), (int64_t) tot, s);
	knock (*g, s);
	for (Worker &w : staff) if (w.slot == s && w.trade != T_HOST) w.xp += 1;
	end (s, *g);
	g->st = G_DOOR, g->delay = 0;
}

// --- l'équipe ---------------------------------------------------------------------------------------------------------

int Dungeon::staffMax () const { static const int M[5] = { 2, 5, 9, 14, 20 }; return M[star - 1]; }
int Dungeon::wage (const Worker &w) const { return (int) ((float) TRADES[w.trade].wage * (.7f + .3f * (float) w.level) * (1 + .75f * (float) (star - 1)) * (w.has (TR_CHEAP) ? .66f : 1) * (buff[B_WAGE] > 0 ? .7f : buff[B_WAGE] < 0 ? 1.3f : 1)); }
bool Dungeon::fits (const Worker &w, int s) const
{
	if (w.trade == T_HOST) return s == 0 || s == 1;
	if (s < 0 || !owned (s) || room[s].def < 0) return false;
	int f = room[s].D ().fam; return w.trade == T_STAR ? f == FINAL : w.trade == T_ACTOR ? f == FIGHT || f == TRAP || f == PUZZLE : false;
}
Worker *Dungeon::worker (int id) { for (Worker &w : staff) if (w.id == id) return &w; return nullptr; }
Group *Dungeon::group (int id) { for (Group &g : groups) if (g.id == id) return &g; return nullptr; }

static void look (Worker &w)
{
	static const char *GOB[3] = { "gob_a", "gob_b", "gob_d" }, *HST[4] = { "innkeeper", "seller", "nurse", "clerk" };
	w.b.model = w.trade == T_SETTER ? GOB[w.first % 3] : w.trade == T_HOST ? HST[w.first % 4] : w.trade == T_ACTOR ? "sk_rogue" : "sk_mage";
	w.b.var = w.trade == T_SETTER ? 5 : w.trade == T_HOST ? w.var : w.var % 4;
}
void Dungeon::candidates ()
{
	cand.clear ();
	for (int k = 0; k < NTRADES; k++) for (int i = 0; i < 2; i++) { Worker w; w.trade = k, w.level = 1 + (star >= 4 && r.f () < .35f), w.trait = r.i (NTRAITS), w.first = r.i (NFIRST), w.var = r.i (5); look (w); cand.push_back (w); }
}
void Dungeon::home (Worker &w, bool now)
{
	int i = 0; for (Worker &q : staff) { if (&q == &w) break; i += q.trade == w.trade; }
	v2 p = w.trade == T_HOST ? (w.slot == 0 ? v2 { -3.4f, .95f } : w.slot == 1 ? v2 { -3.4f, 13.55f } : v2 { -2.0f - (float) i * .7f, 10 }) : v2 { 1.4f + fmodf ((float) i * 2.7f, (float) cols * 6 - 3), i & 1 ? 12.2f : 6.9f };
	if (w.trade == T_ACTOR || w.trade == T_STAR) p.y = 12.4f;
	if (now) w.b.p = p, w.b.stop ();
	w.b.eye = w.trade == T_HOST ? v2 { p.x, p.y + 3 } : v2 { p.x + 1, p.y + 1 };
	if (now) w.b.look (w.b.eye);
}
bool Dungeon::hire (int c)
{
	if (c < 0 || (size_t) c >= cand.size ()) return false;
	Worker w = cand[(size_t) c];
	if (TRADES[w.trade].level > level) return no (*this, "Pas encore : il vous manque un niveau.");
	if ((int) staff.size () >= staffMax ()) return no (*this, "L'équipe est au complet. Une étoile de plus, et on verra.");
	int64_t n = wage (w) * 2; if (money < n) return no (*this, "Pas assez d'argent.");
	pay (n), d.other -= n, w.id = nextId++, w.slot = -1, stat[ST_HIRED]++;
	if (w.trade == T_HOST) { bool a = false, b = false; for (Worker &q : staff) if (q.trade == T_HOST) a |= q.slot == 0, b |= q.slot == 1; w.slot = !a ? 0 : !b && star >= 3 ? 1 : -1; }
	cand.erase (cand.begin () + c), staff.push_back (w), rebuild (), home (staff.back (), true), addXp (8, staff.back ().b.p, true), say (E_BUILT, staff.back ().b.p, 1);
	Worker q; q.trade = w.trade, q.trait = r.i (NTRAITS), q.first = r.i (NFIRST), q.var = r.i (5), look (q), cand.insert (cand.begin () + c, q);
	return true;
}
void Dungeon::fire (int s) { if (s < 0 || (size_t) s >= staff.size ()) return; for (Chore &c : chores) if (c.who == staff[(size_t) s].id) c.who = 0; staff.erase (staff.begin () + s), rebuild (); }
bool Dungeon::assign (int s, int slot)
{
	if (s < 0 || (size_t) s >= staff.size ()) return false;
	Worker &w = staff[(size_t) s];
	if (!fits (w, slot)) return no (*this, "Ce n'est pas une salle pour lui.");
	for (Worker &q : staff) if (&q != &w && q.slot == slot && (q.trade == T_HOST) == (w.trade == T_HOST)) q.slot = w.slot;
	w.slot = slot; if (w.trade == T_HOST) home (w, true); return true;
}

static float serviceX (int s) { return (float) (s % NCOL) * 6 + (s < NCOL ? 5.4f : .6f); }
static void toRoom (Body &b, int s, v2 to)	// des coulisses à la salle, par la porte de service
{
	float aisle = s < NCOL ? 6.9f : 12.2f, x = serviceX (s);
	if (fabsf (b.p.y - aisle) > 1) { float gx = roundf (b.p.x / 3) * 3; b.go ({ gx, b.p.y > 9.5f ? 12.2f : 6.9f }), b.go ({ gx, aisle }); }
	b.go ({ x, aisle }), b.go ({ x, s < NCOL ? 5.4f : 13.6f }), b.go (to);
}
static void toWings (Body &b, int s) { b.stop (), b.go ({ serviceX (s), s < NCOL ? 5.4f : 13.6f }), b.go ({ serviceX (s), s < NCOL ? 6.9f : 12.2f }); }

void Dungeon::stepWorker (Worker &w, float dt)
{
	w.b.step (dt);
	if (w.xp >= (w.level == 1 ? 60.0f : 200.0f) / (countPlace (PK_SCHOOL) ? 2 : 1) / (w.has (TR_GIFTED) ? 2 : 1) && w.level < 3) w.level++, w.xp = 0, say (E_SKILL, w.b.p, w.level, 0, FIRST[w.first]);
	if (w.trade == T_HOST) {
		if (w.b.dur <= 0 && r.f () < dt * .3f) { const Group *g = nullptr; for (auto &q : groups) if (w.slot == 0 ? q.st == G_QUEUE && q.spot >= 0 && q.spot < 3 : q.st == G_SHOP) g = &q; if (g) w.b.play (r.i (2) ? "talk" : "use", 1.6f), w.xp += 1; }
		return;
	}
	if (w.trade != T_SETTER) { if (!w.b.moving () && w.b.dur <= 0 && r.f () < dt * .15f) { static const char *K[4] = { "swing", "bow", "dance", "talk" }; w.b.play (K[r.i (4)], 1.8f); } return; }
	float rate = (.75f + .27f * (float) w.level) * (w.has (TR_FAST) ? 1.35f : w.has (TR_DREAMER) ? .85f : 1) * (countPlace (PK_CANTEEN) ? 1.25f : 1) * (buff[B_SPEED] > 0 ? 1.25f : buff[B_SPEED] < 0 ? .8f : 1);
	Chore *c = nullptr; for (Chore &q : chores) if (q.id == w.chore) c = &q;
	int in = slotAt (w.b.p);
	if (in >= 0 && w.st != 3 && room[in].group > 0) {	// des héros ! on se sauve
		Group *g = group (room[in].group); bool near_ = false; if (g) for (Hero &h : g->h) near_ |= !h.out && slotAt (h.b.p) == in;
		if (near_) {
			if (!w.has (TR_DISCREET) && g->special != EV_MONSTER) doubt (*g, 14, WY_SEEN), say (E_SEEN, w.b.p), w.b.feel ("i_eye", 2), g->h[0].b.feel ("i_doubt", 2.2f);
			if (c) c->who = 0; w.chore = 0, w.st = 3, w.b.dur = 0, w.b.gait = "flee", w.b.speed = 3.4f * rate, toWings (w.b, in); return;
		}
	}
	if (w.st == 3) { if (!w.b.moving ()) w.st = 0; return; }
	if (w.st && !c) { w.st = 0, w.chore = 0; if (in >= 0 && !w.b.moving ()) toWings (w.b, in), w.b.speed = 2.6f * rate; else w.b.stop (); }
	if (w.st == 1 && !w.b.moving ()) {
		w.st = 2; static const float D[9] = { 1.5f, 1.6f, 1.9f, 1.8f, 1.6f, 2.6f, 1.2f, 1.1f, .6f }; w.t = D[c->kind] / rate; w.b.look (c->p);
		static const char *K[9] = { "crank", "wave", "hammer", "hammer", "pick", "push", "pick", "crank", "pick" }; w.b.play (K[c->kind]);
	}
	if (w.st == 2 && (w.t -= dt) <= 0) {
		int i = (int) (c - &chores[0]), s = c->slot; settle (i, false), w.xp += 1, w.st = 0, w.chore = 0, w.b.play ("idle");
		bool more = std::any_of (chores.begin (), chores.end (), [&] (Chore &q) { return q.slot == s && !q.who; }); if (!more) toWings (w.b, s), w.b.speed = 2.6f * rate;
	}
	if (w.st || (evNow == EV_STRIKE) || (w.b.moving () && in >= 0 && !chores.empty () && false)) return;
	// le plus pressé : une salle vide que l'on attend bientôt
	float best = 1e9f; Chore *q = nullptr;
	for (Chore &k : chores) if (!k.who && room[k.slot].group <= 0) {
		if (k.kind == CH_COIN && !w.has (TR_ZEALOUS) && w.level < 2) continue;
		float e = hypotf (k.p.x - w.b.p.x, k.p.y - w.b.p.y) + (k.must () ? 0 : 25);
		for (const Group &g : groups) if (g.st > G_QUEUE && g.st < G_SHOP && (size_t) g.at + 1 < g.path.size () && g.path[(size_t) g.at + 1].slot == k.slot) e -= g.st == G_DOOR ? 40 : 12;	// (à la porte : d'abord)
			else if (g.st == G_QUEUE && g.delay > 0 && !g.path.empty () && g.path[0].slot == k.slot) e -= 40;
		if (room[k.slot].group < 0 && !w.has (TR_ZEALOUS)) e += 6;
		if (e < best) best = e, q = &k;
	}
	if (q) {
		q->who = w.id, w.chore = q->id, w.st = 1; bool same = in == q->slot; w.b.stop (), w.b.speed = 2.9f * rate, w.b.gait = "run", w.b.dur = 0;
		if (in >= 0 && !same) { w.b.go ({ serviceX (in), in < NCOL ? 5.4f : 13.6f }), w.b.go ({ serviceX (in), in < NCOL ? 6.9f : 12.2f }); Body k = w.b; k.p = w.b.way.back (), k.way.clear (); toRoom (k, q->slot, q->p); w.b.way.insert (w.b.way.end (), k.way.begin (), k.way.end ()); }
		else if (same) w.b.go (q->p + v2 { 0, .45f }); else toRoom (w.b, q->slot, q->p + v2 { 0, .45f });
		w.b.eye = q->p;
	} else if (!w.b.moving () && in < 0 && r.f () < dt * .12f && w.b.dur <= 0) { if (r.f () < .5f) w.b.go ({ clampf (w.b.p.x + r.f (-4, 4), .6f, (float) cols * 6 - .6f), w.b.p.y > 9.5f ? 12.2f : 6.9f }); else { static const char *K[4] = { "yawn", "dance", "talk", "look" }; w.b.play (K[r.i (4)], 2); } }
	else if (!w.b.moving () && in >= 0) toWings (w.b, in);
}

void Dungeon::add (int s, int kind, v2 p, int a) { Chore c; c.id = nextId++, c.slot = s, c.kind = kind, c.p = p, c.a = a; if (chores.size () < 160) chores.push_back (c); }

// --- l'argent, l'expérience -------------------------------------------------------------------------------------------

void Dungeon::earn (int64_t n, v2 p, int w, bool show)
{
	if (n <= 0) return;
	money += n, stat[ST_EARNED] += n; if (w > 2) d.other += n; if (evNow && EVENTS[evNow].launched) evGain += n;
	if (loan > 0 && false) loan = 0;
	say (E_MONEY, p, n, show);
}
int64_t Dungeon::need (int lv) const { return (int64_t) (34 * powf ((float) lv, 1.85f) + 20) / 5 * 5; }
void Dungeon::addXp (int n, v2 p, bool show)
{
	if (n <= 0) return;
	xp += n;
	if (show) say (E_XP, p, n);
	while (level < cap () && xp >= need (level)) xp -= need (level), level++, money += 40 * level, say (E_LEVEL, { -1, -1 }, level), quests_ ();
	if (level >= cap ()) xp = std::min (xp, need (level));
}
int64_t Dungeon::goodDay () const { int64_t m = 0; size_t n = hist.size (); for (size_t i = n > 5 ? n - 5 : 0; i < n; i++) m = std::max (m, hist[i].in ()); return std::max<int64_t> (m, 350 * star); }
int64_t Dungeon::borrowable () const { return loan > 0 ? 0 : 300 + goodDay () / 2; }
bool Dungeon::borrow () { int64_t n = borrowable (); if (!n) return false; loan = n * 11 / 10, money += n; return true; }

// --- les objectifs ----------------------------------------------------------------------------------------------------

int64_t Dungeon::value (const Goal &g, const QRun *q, int k) const
{
	if (!g.text && !g.n) return 0;
	if (g.stat < ST_COUNTERS) return stat[g.stat] - (q ? q->base[k] : 0);
	switch (g.stat) {
	case S_ROOMS: { unsigned m = 0; for (auto &r_ : room) if (r_.def >= 0) m |= 1u << r_.def; return __builtin_popcount (m); }
	case S_COURSE: return courseN ();
	case S_DAYGROUPS: { int m = d.groups; for (auto &h : hist) m = std::max (m, q ? (h.day >= q->base[k] ? h.groups : 0) : h.groups); return m; }
	case S_DAYMONEY: { int64_t m = d.in (); for (auto &h : hist) m = std::max (m, h.in ()); return m; }
	case S_RATING: return (int64_t) (rep * 10 + .001f);
	case S_STAFF: { int64_t n = 0; for (const Worker &w : staff) n += !g.what || w.trade == T_SETTER; return n; }	// (g.what : les régisseurs seulement)
	case S_LEVEL: return level;
	case S_HAVE: { int i = roomOf (g.what); return count (i); }
	case S_PLACE: for (int i = 0; i < NPLACES; i++) if (!strcmp (PLACES[i].id, g.what)) return countPlace (i); return 0;
	case S_COLS: return cols; case S_TAVERN: return tavern; case S_SHOP: return shop; case S_COMBO: return bestCombo; case S_NOTE: return bestNote; case S_FAMS: return famsN (); case S_STAR: return star;
	case S_ROOMLEVEL: { int n = 0; for (auto &r_ : room) n += r_.def >= 0 && r_.level >= 3; return n; }
	case S_SKILL: { int m = 1; for (auto &w : staff) m = std::max (m, w.level); return m; }
	default: return 0;
	}
}
int Dungeon::goalsDone () const { if (star >= 5) return 0; int n = 0; for (const Goal &g : STARS[star].g) n += value (g) >= g.n; return n; }
bool Dungeon::starReady () const { return star < 5 && goalsDone () >= 3 && level >= needLevel (); }
void Dungeon::nextStar ()
{
	if (!starReady ()) return;
	star++; static const int P[6] = { 0, 0, 600, 3500, 14000, 60000 }; money += P[star], say (E_STAR, { -1, -1 }, P[star], star), candidates (), quests_ (), rev++; xp = 0;
}
bool Dungeon::questReady (const QRun &q) const { for (int k = 0; k < 3; k++) if (QUESTS[q.q].g[k].text && value (QUESTS[q.q].g[k], &q, k) < QUESTS[q.q].g[k].n) return false; return true; }
void Dungeon::claim (int i)
{
	if (i < 0 || (size_t) i >= quests.size () || !questReady (quests[(size_t) i])) return;
	int q = quests[(size_t) i].q; quests.erase (quests.begin () + i), questDone[(size_t) q] = 1;
	int64_t n = QUESTS[q].coins; money += n, d.other += n, say (E_QUEST, { -1, -1 }, n), addXp (QUESTS[q].xp, { -1, -1 }, false), quests_ ();
}
void Dungeon::quests_ ()
{
	questDone.resize ((size_t) NQUESTS, 0);
	for (int i = 0; i < NQUESTS && quests.size () < 3; i++) {
		const QuestDef &Q = QUESTS[i];
		if (questDone[(size_t) i] || Q.level > level || Q.star > star || (Q.after >= 0 && !questDone[(size_t) Q.after]) || std::any_of (quests.begin (), quests.end (), [&] (QRun &q) { return q.q == i; })) continue;
		QRun q; q.q = i; for (int k = 0; k < 3; k++) if (Q.g[k].text) q.base[k] = Q.g[k].stat < ST_COUNTERS && Q.g[k].stat != ST_CHAINS ? stat[Q.g[k].stat] : 0;
		quests.push_back (q), say (E_NEWQUEST, { -1, -1 }, i);
	}
}
void Dungeon::medals_ () { for (int i = 0; i < NMEDALS; i++) while (medal[i] < 3 && value ({ MEDALS[i].stat, nullptr, 0, "" }) >= MEDALS[i].n[medal[i]]) { int64_t n = goodDay () * (medal[i] + 1) / 8; medal[i]++, money += n, d.other += n, say (E_MEDAL, { -1, -1 }, n, i); } }

// --- ce qui se passe --------------------------------------------------------------------------------------------------

int64_t Dungeon::eventCost (int e) const { return goodDay () * EVENTS[e].cost / 100 / 10 * 10; }
bool Dungeon::canLaunch (int e, std::string *w) const
{
	const EventDef &E = EVENTS[e]; auto n = [&] (const char *s) { if (w) *w = tr (s); return false; };
	if (E.star > star) return n ("Il faut une étoile de plus.");
	if (E.level > level) return n ("Pas encore : il vous manque un niveau.");
	if (cool[e] > 0) return n ("On vient de le faire. Laissez-leur le temps d'en parler.");
	if (evNow || night || closing || t > DAYLEN - 60) return n ("Pas maintenant.");
	if (money < eventCost (e)) return n ("Pas assez d'argent.");
	return true;
}
bool Dungeon::launch (int e) { if (!canLaunch (e, &why)) { say (E_NO); return false; } pay (eventCost (e)), d.other -= eventCost (e), stat[ST_EVENTS]++, cool[e] = 4, startEvent (e); return true; }
void Dungeon::startEvent (int e)
{
	evNow = e, evT = EVENTS[e].dur, evGain = 0, evA = 0; say (E_EVENT, { -1, -1 }, 0, e);
	if (EVENTS[e].launched) for (int i = 0; i < 2; i++) spawnGroup (e);
	if (e == EV_INSPECT || e == EV_CHOSEN || e == EV_CRITIC) spawnGroup (e);
	if (e == EV_BUS) bus = 4, spawn = 2;
	if (e == EV_BLACKOUT) breakers = 3;
	if (e == EV_MONSTER) { std::vector<int> v; for (int i = 0; i < cols; i++) v.push_back (i), v.push_back (i + NCOL); monsterSlot = v[(size_t) r.i ((int) v.size ())], monsterTaps = 4, monster = Body (), monster.model = "truemonster", monster.p = loc (monsterSlot, 3.4f, 3.6f); }
}
void Dungeon::endEvent ()
{
	int e = evNow; int64_t n = 0; std::string s; evNow = 0; float rp = 0;
	switch (e) {
	case EV_INSPECT: if (evA > 0) n = goodDay () / 5, rp = .08f, s = tr ("La fausse moustache est tombée d'émotion. La Guilde verse une prime."); else rp = -.05f, s = tr (evA < 0 ? "« Des progrès à faire. Beaucoup. » Elle a repris sa moustache et elle est partie." : "Elle est repartie sans rien dire. C'est peut-être bon signe."); break;
	case EV_CHOSEN: if (evA > 0) n = goodDay () / 4, rp = .10f, s = tr ("La prophétie est accomplie ! Le village fait la fête, et envoie un panier."); else s = tr ("Il a perdu. Ou gagné sans panache. On a relu la prophétie : il y avait une tache."); break;
	case EV_CRITIC: s = tr (evA >= 4 ? "Une page entière dans la Gazette, avec un dessin. On vous reconnaît presque." : evA == 3 ? "« Honnête. » Dans la Gazette, c'est un compliment." : "Il a écrit « courant d'air » trois fois. Le chevalier noir le prend mal."); break;
	case EV_MONSTER: if (monsterTaps <= 0) n = evGain, s = tr ("Il est ressorti avec une saucisse. Une ménagerie vous l'achète un bon prix."); else s = tr ("Il est parti tout seul, à la fin du service. Il a laissé un pourboire."), n = goodDay () / 20; monsterSlot = -1; evGain = 0; break;
	case EV_STRIKE: s = tr (evA ? "Prime versée. Ils reprennent en chantant, les mâchoires claquent." : "Ils ont repris d'eux-mêmes : rester debout, ça use."); if (!evA) buff[B_SPEED] = 0; break;
	case EV_BLACKOUT: breakers = 0, s = tr (evT <= 0 && evA == 0 ? "La lumière revient. Le carton est redevenu de la pierre." : ""); break;
	case EV_BUS: s = tr ("Le car repart. Ils ont tout dessiné."); break; case EV_RAIN: s = tr ("La pluie cesse. Ils avaient oublié pourquoi ils étaient entrés."); break;
	default: n = 0, s = tr ("Quelle affluence ! Tout le monde en redemande."); break;
	}
	rep = clampf (rep + rp, 1, 5);
	if (n) money += n, d.other += n, stat[ST_EARNED] += n;
	say (E_EVENTEND, { -1, -1 }, EVENTS[e].launched ? evGain : n, e, s);
}
void Dungeon::stepEvent (float dt)
{
	if (evNow) {
		evT -= dt;
		if (evNow == EV_MONSTER) { monster.step (dt); if (!monster.moving () && r.f () < dt * .5f) monster.go (loc (monsterSlot, r.f (1.5f, 4.5f), r.f (2.5f, 4.8f))), monster.speed = 1; Group *g = monsterSlot >= 0 && room[monsterSlot].group > 0 ? group (room[monsterSlot].group) : nullptr; if (g && g->st == G_SCENE && r.f () < dt * .6f) for (Hero &h : g->h) if (!h.out) h.b.feel ("i_fear"); }
		if (evT <= 0) endEvent ();
		return;
	}
	if (evPlan && t >= evAt && !closing) { int e = evPlan; evPlan = 0; if (EVENTS[e].star <= star) startEvent (e); }
}

void Dungeon::answer (int c)
{
	if (dil < 0) return;
	const Choice &C = DILEMMAS[dil].c[c & 1]; int64_t n = goodDay () * C.money / 100;
	money += n, d.other += n, rep = clampf (rep + C.rep, 1, 5), stat[ST_CHOICES]++;
	if (C.buff < 0) buff[-1 - C.buff] = -C.days; else if (C.buff < NBUFFS) buff[C.buff] = C.days;
	dilSeen |= 1u << dil, dil = -1; if (n > 0) say (E_MONEY, { -1, -1 }, n, 1); addXp (C.xp ? C.xp : 10);
}

// --- le temps ---------------------------------------------------------------------------------------------------------

void Dungeon::tick (float dt)
{
	if (night) return;
	played += dt, t += dt;
	if (comboT > 0 && (comboT -= dt) <= 0) combo = 0;
	divert = std::max (0.0f, divert - dt), divertT = std::max (0.0f, divertT - dt);
	if (!closing && t >= DAYLEN) closing = true, say (E_CLOSE);
	// les arrivées
	int wait = 0; for (Group &g : groups) wait += g.st <= G_QUEUE;
	if (!closing && (spawn -= dt) <= 0) {
		if (bus > 0) bus--, spawn = 4, spawnGroup ();
		else if (star >= 4 && !grandDone && t > DAYLEN - 62) grandDone = true, spawn = 40, spawnGroup (0, true), say (E_GRAND);
		else { spawn = interval () * r.f (.8f, 1.2f); if (t < DAYLEN - 20 && wait < 6) spawnGroup (evNow && EVENTS[evNow].launched && r.f () < .75f ? evNow : 0); }
	}
	for (size_t i = 0; i < groups.size (); i++) stepGroup (groups[i], dt);
	for (int i = 0; i < NSLOT; i++) if (room[i].def >= 0) stepRoom (i, dt);
	groups.erase (std::remove_if (groups.begin (), groups.end (), [] (Group &g) { return g.st == G_GONE; }), groups.end ());
	// ce qui se remet tout seul, grâce aux coulisses
	for (size_t i = chores.size (); i--; ) {
		Chore &c = chores[i]; if (room[c.slot].group > 0) continue;
		c.age += dt; float after = 1e9f;
		if (c.kind == CH_BONES && evNow != EV_STRIKE && near (c.slot, PK_LODGE)) after = 5.5f + .6f * (float) (c.a & 3); else if ((c.kind == CH_TRAP || c.kind == CH_PUZZLE) && near (c.slot, PK_WORKSHOP)) after = 6.5f + .5f * (float) (c.a & 3); else if (c.kind == CH_CHEST && near (c.slot, PK_VAULT)) after = 6.5f;
		else if (c.kind == CH_COIN) after = 45;
		if (c.age < after) continue;
		if (c.kind == CH_COIN) chores.erase (chores.begin () + (long) i); else settle ((int) i, false);
	}
	for (Worker &w : staff) stepWorker (w, dt);
	for (size_t i = beds.size (); i--; ) {
		Patient &q = beds[i]; q.b.step (dt), q.t -= dt;
		if (q.t > 0) continue;
		int inf = -1; for (int k = 0; k < NPLACE; k++) if (place[k].def == PK_INFIRMARY) inf = k;
		if (q.bed < 0 && inf >= 0) { q.bed = (int) (i & 1), q.t = 14, q.b.p = { (float) inf * 3 + 1.05f + .95f * (float) q.bed, 9.3f }, q.b.y = .32f, q.b.ry = q.b.want = 0, q.b.play ("lie"); }
		else { if (q.bed >= 0) say (E_CHEER, q.b.p, 1); beds.erase (beds.begin () + (long) i); }
	}
	for (Shot &s : shots) s.t += dt;
	shots.erase (std::remove_if (shots.begin (), shots.end (), [] (Shot &s) { return s.t >= s.dur; }), shots.end ());
	stepEvent (dt);
	if (fmodf (t, 2) < dt) medals_ ();
	if (closing && groups.empty ()) endDay ();
	else if (closing && t > DAYLEN + 150) { for (Group &g : groups) if (!g.stars) rate (g); for (Room &q : room) if (q.group) q.group = 0, q.t = -1; groups.clear (); }	// (personne n'est oublié dedans)
}

void Dungeon::endDay ()
{
	if (evNow) evT = 0, endEvent ();
	night = true, stat[ST_DAYS]++;
	for (const Worker &w : staff) d.wages += wage (w);
	for (auto &q : room) if (q.def >= 0) d.upkeep += (int64_t) (ROOMS[q.def].value * 1.6f * (float) q.level);
	d.upkeep += tavern * 12 * star + shop * 20 * star; pay (d.wages + d.upkeep);
	if (loan > 0) { int64_t n = std::min (loan, std::max<int64_t> (20, d.in () / 4)); if (money > n) money -= n, loan -= n, d.other -= n; }
	d.day = day, d.rep = rep, hist.push_back (d); if (hist.size () > 40) hist.erase (hist.begin ());
	float rv = (float) rivalG; float pace = (22 + 6.3f * (float) star) * (1 + .01f * (float) std::min (weeks, 15)) * (1 + .10f * (float) (stat[ST_WEEKS] > 2)); rivalG = (int64_t) (rv + pace * r.f (.8f, 1.15f));
	for (float &b : buff) b = b > 0 ? std::max (0.0f, b - 1) : std::min (0.0f, b + 1);
	medals_ (), say (E_NIGHT);
	if (weekday () == 6) { bool w = weekG > rivalG; lastWeek[0] = weekG, lastWeek[1] = rivalG, weeks++; if (w) { stat[ST_WEEKS]++; int64_t n = goodDay () / 2; money += n, d.other += n; addXp (40 * star); } say (E_WEEK, { -1, -1 }, w), weekG = rivalG = 0; }
}
void Dungeon::nextDay ()
{
	if (!night) return;
	night = closing = false, day++, t = 0, d = DaySum (), grandDone = false, spawn = 2.5f, bus = 0;
	groups.clear (), beds.clear (), shots.clear (); chores.clear (); dressAll (); for (Worker &w : staff) w.st = 0, w.chore = 0, home (w, true);
	for (int &c : cool) c = std::max (0, c - 1);
	if (day % 3 == 0) candidates ();
	static const int EVS[8] = { EV_RAIN, EV_BUS, EV_INSPECT, EV_MONSTER, EV_STRIKE, EV_CHOSEN, EV_BLACKOUT, EV_CRITIC };
	evPlan = 0;
	if (day > 2 && r.f () < .62f) { std::vector<int> v; for (int e : EVS) if (EVENTS[e].level <= level && EVENTS[e].star <= star && !cool[e] && (e != EV_STRIKE || staff.size () > 2)) v.push_back (e); if (!v.empty ()) evPlan = v[(size_t) r.i ((int) v.size ())], evAt = r.f (50, DAYLEN - 130), cool[evPlan] = 3; }
	dil = -1;
	if (day >= dilDay && day > 2) { std::vector<int> v; for (int i = 0; i < NDILEMMAS; i++) if (!(dilSeen >> i & 1) && DILEMMAS[i].star <= star && (DILEMMAS[i].who != W_GERARD || count (RK_DRAGON) || star >= 3) && (DILEMMAS[i].who != W_MORTIMER || count (RK_LICH))) v.push_back (i); if (v.empty ()) dilSeen = 0; else dil = v[(size_t) r.i ((int) v.size ())], dilDay = day + 3, say (E_DILEMMA); }
	quests_ (), say (E_MORNING);
}

void Dungeon::fresh (const std::string &nm, uint32_t sd, int cty, int bon)
{
	*this = Dungeon ();
	name = nm, seed = sd, r = Rng (sd), city = cty, bonus = bon, stone = CITIES[cty].stone, stones = 1u << stone;
	money = 260 + 1500 * bon;
	room[0].def = RK_PATROL, room[NCOL].def = RK_PATROL, room[NCOL + 1].def = RK_CHEST;	// la rangée du fond : une salle, puis un trou
	rebuild (), dressAll (), candidates (), quests_ (); spawn = 1.5f, dilDay = 4;
	ev.clear ();
}

// --- la sauvegarde : une seule description pour écrire et relire ------------------------------------------------------

struct Ar {
	bool in; std::string s; size_t p = 0; bool bad = false;
	void num (double &v) { if (!in) { char t[40]; snprintf (t, sizeof t, "%.9g ", v); s += t; return; } if (p >= s.size ()) { bad = true; v = 0; return; } char *e; const char *b = s.c_str () + p; v = strtod (b, &e); if (e == b || !(v > -1e15 && v < 1e15)) bad = true, v = 0; p = (size_t) (e - s.c_str ()) + 1; }
	template<class T> void io (T &v) { if constexpr (std::is_integral_v<T> && sizeof (T) == 8) { if (!in) { s += std::to_string (v) + " "; return; } char *e; const char *b = s.c_str () + std::min (p, s.size ()); v = (T) strtoll (b, &e, 10); if (e == b) bad = true; p = (size_t) (e - s.c_str ()) + 1; } else { double d = (double) v; num (d); if (in) v = std::is_same_v<T, bool> ? d != 0 : (T) (std::is_floating_point_v<T> ? d : clampD (d)); } }
	static double clampD (double d) { return d < -2147483647.0 ? -2147483647.0 : d > 4294967295.0 ? 4294967295.0 : d; }
	void io (std::string &v) { int n = (int) v.size (); io (n); if (!in) { s += v + " "; return; } if (n < 0 || n > 400 || p + (size_t) n > s.size ()) { bad = true; return; } v = s.substr (p, (size_t) n), p += (size_t) n + 1; }
	template<class T, class F> void vec (std::vector<T> &v, F f, int max) { int n = (int) v.size (); io (n); if (in) { if (bad || n < 0 || n > max) { bad = true, v.clear (); return; } v.assign ((size_t) n, T ()); } for (auto &q : v) if (!bad) f (q); }
	template<class T, size_t N> void arr (T (&v)[N]) { for (T &q : v) io (q); }
	template<class... T> void all (T &...v) { (io (v), ...); }
	void lim (int &v, int lo, int hi) { io (v); if (in && (v < lo || v > hi)) bad = true, v = lo; }
	void def (int &v) { std::string id = !in && v >= 0 ? ROOMS[v].id : "-"; io (id); if (in) { v = id == "-" ? -1 : roomOf (id.c_str ()); if (v < 0 && id != "-") bad = true; } }	// (par nom : la table peut grandir)
};
static void room_ (Ar &a, Room &q) { a.def (q.def), a.lim (q.level, 1, 3), a.lim (q.notch, 0, 2), a.all (q.plays, q.avg), a.arr (q.by); }
static void body (Ar &a, Dungeon &h)
{
	a.io (h.name), a.lim (h.city, 0, NCITIES - 1), a.lim (h.bonus, 0, 1000), a.all (h.seed, h.r.s, h.money, h.loan, h.xp), a.lim (h.level, 1, 30), a.lim (h.star, 1, 5), a.all (h.rep, h.day, h.t, h.night);
	a.arr (h.stat), a.all (h.bestCombo, h.bestNote), a.lim (h.cols, 2, NCOL);
	for (Room &q : h.room) room_ (a, q);
	a.vec (h.store, [&] (Room &q) { room_ (a, q); if (a.in && q.def < 0) a.bad = true; }, 200);
	for (Place &q : h.place) a.lim (q.def, -1, NPLACES - 1), a.lim (q.level, 1, 3);
	a.lim (h.tavern, 0, 3), a.lim (h.shop, 0, 3), a.lim (h.stone, 0, NSTONES - 1), a.lim (h.price, 0, 2), a.io (h.stones);
	auto wk = [&] (Worker &w) { a.lim (w.trade, 0, NTRADES - 1), a.lim (w.level, 1, 3), a.lim (w.trait, 0, NTRAITS - 1), a.lim (w.first, 0, NFIRST - 1), a.lim (w.var, 0, 4), a.lim (w.slot, -1, NSLOT - 1), a.io (w.xp); if (a.in) look (w); };
	a.vec (h.staff, wk, 60), a.vec (h.cand, wk, 60);
	for (auto &c : h.chain) { int v = c; a.lim (v, 0, 2), c = (uint8_t) v; }
	a.arr (h.buff), a.lim (h.dil, -1, NDILEMMAS - 1), a.all (h.dilDay, h.dilSeen);
	a.vec (h.quests, [&] (QRun &q) { a.lim (q.q, 0, NQUESTS - 1), a.arr (q.base); }, 10), a.vec (h.questDone, [&] (uint8_t &q) { a.io (q); }, 500);
	for (int &k : h.medal) a.lim (k, 0, 3);
	a.all (h.weekG, h.rivalG), a.arr (h.lastWeek), a.io (h.weeks);
	a.vec (h.reviews, [&] (Review &q) { a.io (q.day), a.lim (q.stars, 1, 5), a.lim (q.why, 0, NWHY - 1), a.lim (q.k, 0, 3), a.lim (q.def, -1, NROOMDEFS - 1), a.lim (q.type, 0, NTYPES - 1), a.lim (q.first, 0, NFIRST - 1), a.lim (q.person, -1, NPEOPLE - 1); }, 100);
	auto sum = [&] (DaySum &d) { a.all (d.day, d.groups, d.heroes, d.happy, d.ko, d.away, d.beers, d.gifts, d.stars, d.notes, d.tickets, d.tavern, d.shop, d.wages, d.upkeep, d.other, d.rep); };
	sum (h.d), a.vec (h.hist, sum, 60);
	a.lim (h.evPlan, 0, NEVENTS - 1), a.io (h.evAt), a.arr (h.cool), a.all (h.finale, h.grandDone, h.played);
}
std::string Dungeon::save () { Ar a { false, "DS1 ", 0, false }; body (a, *this); uint32_t c = 7; for (char k : a.s) c = c * 31 + (uint8_t) k; return a.s + "fin " + std::to_string (c) + "\n"; }
bool Dungeon::load (const std::string &s)
{
	size_t e = s.rfind ("fin ");
	if (s.compare (0, 4, "DS1 ") || e == std::string::npos) return false;
	uint32_t c = 7; for (size_t i = 0; i < e; i++) c = c * 31 + (uint8_t) s[i];
	if (strtoul (s.c_str () + e + 4, nullptr, 10) != c) return false;
	Ar a { true, s.substr (0, e), 4, false };
	static Dungeon h; h = Dungeon ();
	body (a, h);
	if (a.bad) return false;
	h.questDone.resize ((size_t) NQUESTS, 0);
	for (int i = 0; i < NSLOT; i++) if (!h.owned (i)) h.room[i] = Room ();
	uint32_t rs = h.r.s;
	for (Worker &w : h.staff) w.id = h.nextId++;
	std::vector<int> sl; for (Worker &w : h.staff) sl.push_back (w.slot);
	h.rebuild (); for (size_t i = 0; i < sl.size (); i++) h.staff[i].slot = sl[i] >= 0 && !h.fits (h.staff[i], sl[i]) ? -1 : sl[i];
	h.dressAll (); for (Worker &w : h.staff) h.home (w, true);
	if (h.t >= DAYLEN && !h.night) h.closing = true;
	h.spawn = 1, h.r.s = rs, *this = h;
	return true;
}

}
