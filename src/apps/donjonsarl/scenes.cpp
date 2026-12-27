// scenes.cpp -- Donjon SARL : la mise en scène. Chaque salle a sa troupe (dress), son texte minuté (scene), et ce qu'elle
// laisse à remettre en place (end). Les places sont en coordonnées de la salle : u de l'entrée (0) à la sortie (6), v du mur
// du décor (0) à l'autre (6).
#include "dungeon.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>

namespace kv {

static const char *FALLS[3] = { "fall0", "fall1", "fall2" }, *PILES[3] = { "pile0", "pile1", "pile2" }, *RISES[3] = { "rise0", "rise1", "rise2" };

// --- la troupe --------------------------------------------------------------------------------------------------------

void Dungeon::dress (int slot)
{
	Room &R = room[slot];
	R.cast.clear (), R.t = -1, R.group = 0, R.prompt = 0;
	for (Fx &f : R.fx) f = Fx ();
	for (size_t i = chores.size (); i--; ) if (chores[i].slot == slot) chores.erase (chores.begin () + (long) i);
	if (R.def < 0) return;
	auto put = [&] (const char *m, float u, float v, const char *a, const char *b, int var, bool bones, const char *clip = "idle") {
		Actor c; c.home = loc (slot, u, v), c.b.p = c.home, c.b.model = m, c.b.item[0] = a, c.b.item[1] = b, c.b.var = var, c.bones = bones;
		c.b.look (loc (slot, .5f, v + .6f)), c.b.ry = c.b.want, c.b.play (clip), c.b.ct = hashf (slot, (int) R.cast.size (), 3) * 2; R.cast.push_back (c);
	};
	int k = slot % 4;
	switch (R.def) {
	case RK_PATROL: put ("sk_minion", 3.7f, 2.4f, "hb_blade", "hb_shield2", k, true), put ("sk_warrior", 4.3f, 4.0f, "hb_axe", nullptr, (k + 1) % 4, true); break;
	case RK_CRYPT: put ("sk_minion", 1.9f, 1.3f, "hb_blade", nullptr, k, true), put ("sk_rogue", 3.0f, 1.3f, "hb_blade", nullptr, (k + 2) % 4, true), put ("sk_minion", 4.1f, 1.3f, "hb_axe", nullptr, (k + 1) % 4, true); for (Actor &c : R.cast) c.b.hide = true; break;
	case RK_BKNIGHT: put ("knight", 4.0f, 3.0f, "h_swordk", "h_shieldk", 6, false, "ready"); break;
	case RK_GOBLINS: put ("gob_c", 3.5f, 2.3f, "h_hammerw", nullptr, 5, false), put ("gob_a", 4.5f, 3.2f, "h_dagger", nullptr, 5, false), put ("gob_d", 3.7f, 4.4f, "h_axe", nullptr, 5, false); break;
	case RK_DUEL: put ("sk_warrior", 3.9f, 3.2f, "hb_axe", "hb_shield", 2, true, "ready"); break;
	case RK_ARENA: put ("sk_warrior", 3.7f, 2.2f, "hb_axe", "hb_shield", 0, true, "ready"), put ("sk_warrior", 4.6f, 2.9f, "hb_blade", "hb_shield2", 1, true, "ready"), put ("sk_minion", 4.6f, 3.8f, "hb_axe", nullptr, 2, true, "ready"), put ("sk_rogue", 3.7f, 4.4f, "hb_crossbow", nullptr, 3, true, "ready"); break;
	case RK_LIBRARY: put ("sk_mage", 4.2f, 2.9f, "hb_staff", nullptr, 1, true), put ("sk_minion", 3.6f, 4.3f, "h_book", nullptr, 0, true, "think"); R.cast[1].b.item[0] = nullptr, R.cast[1].b.item[1] = "h_book"; break;
	case RK_MERCHANT: put ("dad", 3.4f, .75f, nullptr, nullptr, 3, false, "talk"); R.cast[0].b.look (loc (slot, 3.4f, 4)), R.cast[0].b.ry = R.cast[0].b.want; break;
	case RK_LICH: put ("sk_mage", 3.9f, 2.2f, "hb_staff", nullptr, 2, true, "sulk"); break;
	case RK_GOLEM: put ("golem", 4.0f, 2.9f, nullptr, nullptr, 0, false); R.cast[0].b.scale = 1.55f; break;
	case RK_DRAGON: put ("dragon", 4.1f, 2.5f, nullptr, nullptr, 0, false, "dr_idle"); R.cast[0].b.then = "dr_idle"; break;
	default: break;
	}
	R.fx[1].v = R.fx[1].t = 0;
}
void Dungeon::dressAll () { for (int i = 0; i < NSLOT; i++) dress (i); }

void Dungeon::topple (int slot, int k, v2 from)
{
	Actor &c = room[slot].cast[(size_t) k];
	if (c.st == AC_DOWN) return;
	c.st = AC_DOWN, c.fall = r.i (3), c.b.stop (), c.b.look (from), stat[ST_FALLS] += c.bones;
	if (c.bones) c.b.play (FALLS[c.fall], 1.5f, PILES[c.fall]);
	else if (!strcmp (c.b.model, "dragon")) c.b.play ("dr_fall", 2.6f, "dr_dead");
	else c.b.play ("ko", .8f, "lie");
	say (E_FALL, c.b.p, 0, c.bones ? 1 : !strcmp (c.b.model, "dragon") ? 2 : 0);
}

// --- au lever du rideau -----------------------------------------------------------------------------------------------

static const v2 SPOT[4] = { { 1.7f, 3.3f }, { 1.3f, 4.4f }, { 2.3f, 4.5f }, { 1.0f, 2.5f } };

void Dungeon::begin (int slot, Group &g)
{
	Room &R = room[slot];
	R.t = 0, R.prompt = 0, R.prompted = R.missed = false, R.promptAt = -1, R.plays++;
	g.mess = doable (slot);
	if (g.mess) {
		doubt (g, 8 * (float) std::min (g.mess, 4), WY_MESS);
		for (Hero &h : g.h) if (!h.out && r.f () < .6f) h.b.feel ("i_doubt");
	}
	stat[ST_FAMSCENES + R.D ().fam]++; if (R.D ().fam == FINAL) stat[ST_FINALS]++;
	int fam = R.D ().fam;
	if (fam != LOOT && fam != TRAP && r.f () < (fam == FINAL ? .55f : .34f)) {	// un trou de mémoire : la bulle du souffleur
		std::vector<int> v; for (size_t i = 0; i < R.cast.size (); i++) if (R.cast[i].st == AC_READY) v.push_back ((int) i);
		if (!v.empty () || fam == PUZZLE || fam == REST) R.promptAt = r.f (1.1f, 2.4f), R.promptBy = v.empty () ? -1 : v[(size_t) r.i ((int) v.size ())];
	}
	say (E_ENTER, loc (slot, 2, 3), slot, fam);
}

bool Dungeon::prompt (int slot)
{
	Room &R = room[slot];
	if (R.prompt <= 0) return false;
	R.prompt = 0, R.prompted = true, stat[ST_PROMPTS]++;
	if (R.promptBy >= 0 && (size_t) R.promptBy < R.cast.size ()) { Actor &c = R.cast[(size_t) R.promptBy]; c.b.feel ("i_bubble"); if (c.st != AC_DOWN && strcmp (c.b.model, "dragon")) c.b.play ("talk", 1.2f, c.b.then); }
	if (Group *g = group (R.group)) for (Hero &h : g->h) if (!h.out) h.b.feel ("i_wow", 1.2f);
	addXp (2), say (E_PROMPTED, loc (slot, 3.5f, 3));
	return true;
}

// --- le texte ---------------------------------------------------------------------------------------------------------

void Dungeon::scene (int slot, Group &g, float a, float b)
{
	Room &R = room[slot];
	const RoomDef &D = R.D ();
	float L = D.dur, end_ = L - 1.7f;
	auto at = [&] (float x) { return a <= x && x < b; };
	auto P = [&] (float u, float v) { return loc (slot, u, v); };
	std::vector<Hero *> h; for (Hero &q : g.h) if (!q.out) h.push_back (&q);
	std::vector<int> up; for (size_t i = 0; i < R.cast.size (); i++) if (R.cast[i].st != AC_DOWN) up.push_back ((int) i);
	if (h.empty ()) return;
	size_t nh = h.size ();
	auto all = [&] (const char *c, float d = 0, const char *t = "idle") { for (size_t i = 0; i < nh; i++) { h[i]->b.play (c, d, t); if (d <= 0) h[i]->b.ct = (float) i * .23f; } };
	auto mood = [&] (const char *ic) { for (Hero *q : h) if (r.f () < .75f) q->b.feel (ic); };
	auto look = [&] (v2 p) { for (Hero *q : h) q->b.look (p); };
	auto shot = [&] (v2 p, float y0, v2 q, float y1, const char *m, uint32_t c, float d) { shots.push_back ({ p, q, y0, y1, 0, d, m, c }); };
	auto attack = [&] (Hero &q, v2 to) {
		static const uint32_t SP[4] = { 0x8fd0ff, 0xff9ad0, 0xa0ff9a, 0xffd060 };
		q.b.look (to); const TypeDef &T = TYPES[q.type]; float d = !strcmp (T.hit, "cast") ? 1.1f : !strcmp (T.hit, "throw") ? 1.0f : !strcmp (T.hit, "dance") ? 1.0f : .72f;
		q.b.play (T.hit, d, "ready");
		if (q.type == H_MAGE) shot (q.b.p, .8f, to, .6f, nullptr, SP[r.i (4)], .5f), say (E_SPELL, q.b.p); else if (q.type == H_RANGER) shot (q.b.p, .75f, to, .6f, "dart", 0, .35f), say (E_HIT, to); else say (E_HIT, to);
	};
	auto strike = [&] (Actor &c, v2 to) { c.b.look (to); c.b.play (!strcmp (c.b.model, "sk_mage") ? "cast" : r.i (2) ? "swing" : "slash", .75f, "ready"); };
	auto after = [&] () { if (at (end_)) all (r.i (2) ? "cheer" : "triumph"), mood ("i_happy"), say (E_CHEER, P (1.8f, 3.6f), (int64_t) nh); };

	if (R.promptAt >= 0 && at (R.promptAt)) { R.prompt = 3.2f, say (E_PROMPT, P (3.5f, 3)); if (R.promptBy >= 0) { Actor &c = R.cast[(size_t) R.promptBy]; if (c.st != AC_DOWN) c.b.feel ("i_doubt", 3); } }
	if (R.prompt > 0 && (R.prompt -= b - a) <= 0) { R.missed = true, doubt (g, 7, WY_SEEN), mood ("i_soso"), say (E_LAUGH, P (3.5f, 3)); }
	if (at (0)) {
		for (size_t i = 0; i < nh; i++) h[i]->b.look (P (4.2f, 3));
		all (D.fam == REST ? "look" : g.mess ? "think" : "look");
	}

	// une bagarre de théâtre : on se jauge, on échange des coups, ils tombent l'un après l'autre
	auto fight = [&] (float t0) {
		int n = (int) R.cast.size ();
		if (at (t0 - .5f)) { all ("ready"); for (int i : up) if (!R.cast[(size_t) i].b.hide) R.cast[(size_t) i].b.play ("ready"); for (size_t i = 0; i < nh; i++) { v2 q = R.cast[(size_t) ((int) i % n)].b.p; if (h[i]->type != H_MAGE && h[i]->type != H_RANGER && h[i]->type != H_BARD) { v2 d = q - h[i]->b.p; float l = std::max (.1f, hypotf (d.x, d.y)); h[i]->b.gait = "run", h[i]->b.speed = 3, h[i]->b.go (h[i]->b.p + d * (std::max (0.0f, l - .85f - .12f * (float) i) / l)), h[i]->b.eye = q; } } }
		for (float x = t0 + .3f; x < end_ - .35f; x += .52f) if (at (x) && !up.empty ()) {
			int k = (int) ((x - t0) / .52f + .5f); Actor &c = R.cast[(size_t) up[(size_t) k % up.size ()]]; Hero &q = *h[(size_t) (k / 2) % nh];
			if (c.b.hide) continue;
			if (k % 2 == 0) { attack (q, c.b.p); if (c.b.dur <= 0 && !c.b.moving ()) c.b.play (r.i (2) ? "hit" : "block", .67f, "ready"); }
			else { strike (c, q.b.p); if (q.b.dur <= 0) q.b.play (q.type == H_KNIGHT || r.i (2) ? "block" : "hit", .6f, "ready"); if (R.notch == 2 && r.f () < .4f) q.b.feel ("i_fear", 1); }
		}
		for (int i = 0; i < n; i++) if (at (t0 + (end_ - .15f - t0) * (float) (i + 1) / (float) n) && R.cast[(size_t) i].st != AC_DOWN) {
			Hero &q = *h[(size_t) i % nh]; attack (q, R.cast[(size_t) i].b.p), topple (slot, i, q.b.p);
		}
		after ();
	};

	switch (R.def) {
	case RK_PATROL:
		if (at (.4f)) for (int i : up) R.cast[(size_t) i].b.play ("look", .9f, "ready"), R.cast[(size_t) i].b.look (P (1.5f, 3.6f));
		fight (1.5f); break;
	case RK_DUEL:
		if (at (.4f) && !up.empty ()) R.cast[0].b.play ("bow", 1.8f, "ready"), h[0]->b.play ("bow", 1.8f, "ready"), say (E_TALK, P (3.6f, 3));
		if (at (2.6f)) for (size_t i = 1; i < nh; i++) h[i]->b.play ("cheer");
		fight (2.6f); break;
	case RK_ARENA:
		if (at (.3f)) for (int i : up) R.cast[(size_t) i].b.play ("triumph", 1.1f, "ready"); if (at (.4f)) say (E_CHEER, P (3, 1), 6), all ("wave", 1.0f, "ready");
		fight (1.7f); break;
	case RK_GOBLINS:
		if (at (.3f)) { for (int i : up) R.cast[(size_t) i].b.play (i == 1 ? "scared" : "cheer", 1.0f, "ready"); mood ("i_fear"); }
		if (at (3.2f) && up.size () > 1) { Actor &p = R.cast[(size_t) up[0]], &q = R.cast[(size_t) up[1]]; p.b.look (q.b.p), p.b.play ("swing", .72f, "oops"), q.b.play ("hit2", .87f, "sulk"), q.b.feel ("i_ko"), say (E_LAUGH, q.b.p), all ("laugh", 1.1f, "ready"); }
		fight (1.4f); break;
	case RK_CRYPT:
		for (int i = 0; i < 3; i++) {
			if (at (.5f + .35f * (float) i) && R.cast[(size_t) i].st != AC_DOWN) R.set (i, 1, 1.4f), say (E_TRAP, R.cast[(size_t) i].home, 0, 1);
			if (at (1.1f + .35f * (float) i) && R.cast[(size_t) i].st != AC_DOWN) { Actor &c = R.cast[(size_t) i]; static const v2 T[3] = { { 2.9f, 2.7f }, { 3.9f, 3.1f }, { 3.5f, 4.3f } }; c.b.hide = false, c.b.play ("rise1", .95f, "ready"), c.b.delay = .95f, c.b.gait = "walk3", c.b.speed = 1.9f, c.b.go (P (T[i].x, T[i].y)), c.b.eye = P (1.5f, 3.5f); }
		}
		if (at (.9f)) all ("scared"), mood ("i_fear"), say (E_SCARE, P (1.6f, 3.6f), (int64_t) nh);
		fight (2.9f); break;
	case RK_LIBRARY:
		if (at (.5f)) R.set (0, 1, 1), all ("look"), say (E_SPELL, P (3, 1)); if (at (1.2f)) mood ("i_fear");
		if (!up.empty () && at (1.5f) && R.cast[0].st != AC_DOWN) R.cast[0].b.play ("cast", 1.1f, "ready");
		for (float x = 1.9f; x < end_ - 1; x += .8f) if (at (x)) { Hero &q = *h[(size_t) r.i ((int) nh)]; shot (P (r.f (1.8f, 4.4f), 1.4f), 1.4f, q.b.p, .9f, "bookset", 0, .5f), q.b.play ("hit", .67f, "ready"), say (E_HIT, q.b.p); }
		fight (2.2f); if (at (end_)) R.set (0, 0, 1); break;

	case RK_SPIKES:
		if (at (.8f)) h[0]->b.go (P (2.3f, 3.4f));
		if (at (1.7f)) R.set (0, 1, 9), all ("jump", 1.17f, "scared"), mood ("i_fear"), say (E_TRAP, P (3.4f, 3.4f)), say (E_SCARE, P (1.6f, 3.6f), (int64_t) nh); if (at (1.75f)) { h[0]->b.gait = "flee", h[0]->b.go (P (1.2f, 3.4f)), h[0]->b.eye = P (3.4f, 3.4f); }
		if (at (3.2f)) { R.set (0, .55f, 1), h[0]->b.gait = "walk", h[0]->b.go (P (2.35f, 3.4f)), h[0]->b.eye = P (3.4f, 3.4f); } if (at (4.0f)) h[0]->b.play ("interact", 1.3f, "laugh"), mood ("i_happy"), say (E_LAUGH, h[0]->b.p);
		after (); break;
	case RK_ARROWS:
		if (at (.6f)) all ("look");
		for (int i = 0; i < 7; i++) if (at (1.2f + .45f * (float) i)) {
			Hero &q = *h[(size_t) i % nh]; bool in = r.f () < .7f; shot (P (3.4f, .8f), .45f, in ? q.b.p : P (r.f (.8f, 2.8f), 5.2f), in ? .8f : .1f, "dart", 0, .32f);
			q.b.play (in ? "hit" : "jump", in ? .67f : 1.17f, "scared"); if (in) q.b.hat = "x_arrow", q.b.feel ("i_ko", 1); say (E_TRAP, P (3.4f, .8f), 0, 2);
		}
		if (at (4.4f)) R.set (0, 1, 2), all ("laugh"), say (E_LAUGH, P (1.8f, 3.6f)); after (); break;
	case RK_BOULDER:
		if (at (.8f)) all ("think"); if (at (1.4f)) R.set (0, 1, .62f), say (E_TRAP, P (3.6f, .9f), 0, 3), mood ("i_fear"), say (E_SCARE, P (1.6f, 3.6f), (int64_t) nh);
		if (at (1.55f)) for (size_t i = 0; i < nh; i++) h[i]->b.gait = "flee", h[i]->b.speed = 3.6f, h[i]->b.stop (), h[i]->b.go (P (.8f + .25f * (float) i, 1.2f)), h[i]->b.go (P (4.6f, 1.0f + .3f * (float) i)), h[i]->b.go (P (1.0f + .5f * (float) i, 1.7f + .2f * (float) i)), h[i]->b.eye = P (3.6f, 5);
		if (at (3.1f)) say (E_FALL, P (3.6f, 5), 0, 2); if (at (5.0f)) all ("laugh"), mood ("i_wow"); after (); break;
	case RK_BRIDGE:	// on passe un par un, et les planches tombent derrière
		for (size_t i = 0; i < nh; i++) if (at (.6f + .65f * (float) i)) { h[i]->b.gait = i + 1 == nh ? "flee" : "sneak", h[i]->b.speed = i + 1 == nh ? 2.6f : 2.0f; h[i]->b.go (P (1.8f, 3.2f)), h[i]->b.go (P (4.7f, 3.2f)), h[i]->b.go (P (5.0f + .25f * (float) (i & 1), 2.2f + .75f * (float) i)), h[i]->b.eye = P (3.3f, 3.2f); }
		for (int i = 0; i < 6; i++) if (at (2.2f + .65f * (float) (nh - 1) + .16f * (float) i)) R.set (i, 1, 1.5f), say (E_TRAP, P (2.2f + .42f * (float) i, 3.2f), 0, 1);
		if (at (2.3f + .65f * (float) (nh - 1))) mood ("i_fear"), say (E_SCARE, P (4, 3), (int64_t) nh); if (at (5.6f)) all ("scared"); after (); break;
	case RK_FLAMES:
		for (int i = 0; i < 3; i++) for (int k = 0; k < 3; k++) if (at (1.0f + .55f * (float) i + 1.6f * (float) k)) R.set (i, 1, 6), say (E_FIRE, P (2.1f + 1.0f * (float) i, 1.4f)); else if (at (1.7f + .55f * (float) i + 1.6f * (float) k)) R.set (i, 0, 4);
		if (at (1.1f)) mood ("i_fear"), all ("scared"), say (E_SCARE, P (1.6f, 3.6f), (int64_t) nh);
		for (size_t i = 0; i < nh; i++) if (at (1.9f + .8f * (float) i)) { h[i]->b.gait = "flee", h[i]->b.speed = 3.4f, h[i]->b.go (P (3.0f, 3.2f)), h[i]->b.go (P (4.9f, 2.4f + .7f * (float) i)), h[i]->b.eye = P (3, 2); if (r.f () < .5f) h[i]->b.hat = "x_soot"; }
		if (at (5.8f)) all ("laugh"), say (E_LAUGH, P (4.8f, 3.5f)); after (); break;

	case RK_LEVERS:
		if (at (.5f)) all ("think"), mood ("i_doubt");
		for (int i = 0; i < 3; i++) { Hero &q = *h[(size_t) i % nh]; float x = 1.4f + 1.7f * (float) i; static const int O[3] = { 1, 0, 2 }; if (at (x)) q.b.go (P (2.6f + .8f * (float) O[i], 2.35f)), q.b.eye = P (2.6f + .8f * (float) O[i], 1); if (at (x + 1.0f)) { q.b.play ("pull", 1.2f, i < 2 ? "sulk" : "cheer"), R.set (O[i], 1, 3), say (E_PUZZLE, P (2.6f + .8f * (float) O[i], 1.6f), i), q.b.feel (i < 2 ? "i_cross" : "i_bulb"); } }
		if (at (6.0f)) R.set (3, 1, 1.2f), say (E_TRAP, P (5.8f, 3), 0, 1); after (); break;
	case RK_STATUES:
		if (at (.5f)) all ("think"), mood ("i_doubt");
		for (int i = 0; i < 2; i++) { Hero &q = *h[(size_t) i % nh]; if (at (1.2f + .3f * (float) i)) q.b.go (P (2.9f + 1.5f * (float) i, 2.9f)), q.b.eye = P (2.9f + 1.5f * (float) i, 2); if (at (2.3f + .4f * (float) i)) q.b.play ("push"), R.set (i, 1, .42f), say (E_PUZZLE, P (2.9f + 1.5f * (float) i, 2), i); if (at (4.8f + .4f * (float) i)) q.b.play ("cheer"); }
		if (at (5.3f)) mood ("i_bulb"), say (E_SPELL, P (3.6f, 2)), R.set (3, 1, 3); after (); break;
	case RK_TALKDOOR:
		if (at (.4f)) R.set (0, 1, 1), say (E_TALK, P (3.6f, 1)), look (P (3.6f, 1)); if (at (1.8f)) all ("think"), mood ("i_doubt"); if (at (3.0f)) h[0]->b.play ("talk"), say (E_TALK, h[0]->b.p); if (at (4.0f)) R.set (0, 0, 1), say (E_NO, P (3.6f, 1), 1), h[0]->b.play ("sulk"), h[0]->b.feel ("i_cross"); if (at (4.9f)) h[nh - 1]->b.play ("talk"), h[nh - 1]->b.feel ("i_bulb"), say (E_TALK, h[nh - 1]->b.p);
		if (at (6.1f)) R.set (0, 1, 2), say (E_PUZZLE, P (3.6f, 1), 2); if (at (7.4f)) R.set (0, 0, 1); after (); break;
	case RK_LAB:
		if (at (.5f)) all ("think"); for (size_t i = 0; i < nh; i++) { if (at (.9f + .2f * (float) i)) h[i]->b.go (P (2.8f + .5f * (float) i, 3.7f + .25f * (float) (i & 1))), h[i]->b.eye = P (3.8f, 2.6f); }
		for (int i = 0; i < 4; i++) if (at (2.2f + .75f * (float) i)) { Hero &q = *h[(size_t) i % nh]; static const char *M[4] = { "bottle", "bottleb", "skull", "pumpkins" }; q.b.play ("throw", 1.2f, "look"), shot (q.b.p, .8f, P (3.8f, 2.6f), .5f, M[i], 0, .55f), R.set (0, (float) (i + 1) / 4, 2), say (E_PUZZLE, P (3.8f, 2.6f), i); }
		if (at (5.4f)) { say (E_SMOKE, P (3.8f, 2.6f)), all ("oops", 1.0f, "laugh"), mood ("i_wow"); for (Hero *q : h) if (r.f () < .6f) q->b.hat = "x_soot"; } if (at (6.2f)) say (E_LAUGH, P (3.6f, 3.6f)); after (); break;

	case RK_CAMP:
		for (size_t i = 0; i < nh; i++) { static const v2 T[4] = { { 2.1f, 3.5f }, { 3.0f, 4.5f }, { 4.2f, 4.1f }, { 2.3f, 2.4f } }; if (at (.4f + .2f * (float) i)) h[i]->b.go (P (T[i & 3].x, T[i & 3].y)), h[i]->b.eye = P (3.2f, 3.2f); if (at (1.9f + .25f * (float) i)) h[i]->b.play (i == 0 ? "talk" : "ground"), h[i]->b.feel (i == 0 ? "i_bubble" : "i_rest"); }
		if (at (2.4f)) say (E_TALK, P (3.2f, 3.2f)); if (at (4.4f)) for (size_t i = 1; i < nh; i++) h[i]->b.play ("laugh"), say (E_LAUGH, P (3.2f, 3.2f)); if (at (6.3f)) all ("cheer"), mood ("i_heart"); break;
	case RK_FOUNTAIN:
		for (size_t i = 0; i < nh; i++) { float an = .6f + 1.0f * (float) i; if (at (.4f + .2f * (float) i)) h[i]->b.go (P (3.5f - 1.45f * cosf (an), 3.0f + 1.35f * sinf (an))), h[i]->b.eye = P (3.5f, 3); if (at (2.2f + .8f * (float) i)) h[i]->b.play ("throw", 1.2f, "kneel"), shot (h[i]->b.p, .8f, P (3.5f + r.f (-.5f, .5f), 3), .25f, "coins1", 0, .6f), say (E_COINS, P (3.5f, 3)); }
		if (at (5.8f)) mood ("i_heart"), all ("cheer"); break;
	case RK_MERCHANT:
		if (at (.4f)) R.cast[0].b.play ("wave", 1.0f, "talk"), say (E_TALK, P (3.4f, 1)); for (size_t i = 0; i < nh; i++) if (at (.6f + .25f * (float) i)) h[i]->b.go (P (2.4f + .65f * (float) i, 3.0f + .4f * (float) (i & 1))), h[i]->b.eye = P (3.4f, 1); if (at (2.4f)) all ("look");
		if (at (4.0f)) { Hero &q = *h[(size_t) r.i ((int) nh)]; q.b.play ("interact", 1.3f, "cheer"), q.b.hat = "x_prize", mood ("i_happy"); } if (at (6)) all ("wave", 1.6f), R.cast[0].b.play ("bow", 1.8f, "talk"); break;
	case RK_PANORAMA:
		for (size_t i = 0; i < nh; i++) if (at (.4f + .2f * (float) i)) h[i]->b.go (P (1.2f + .75f * (float) i, 2.5f)), h[i]->b.eye = P (1.2f + .75f * (float) i, .5f); if (at (2.2f)) all ("oops", 1.0f, "look"), mood ("i_wow"); if (at (4.2f)) h[0]->b.play ("scared"), h[0]->b.feel ("i_fear"); if (at (5.6f)) all ("cheer"), mood ("i_heart"); break;

	case RK_CHEST: case RK_MIMIC: {
		bool bite = R.def == RK_MIMIC; if (at (.5f)) all ("look"), h[0]->b.go (P (2.75f, 3.1f)), h[0]->b.eye = P (3.6f, 2.4f); if (at (2.0f)) h[0]->b.play ("interact", 1.3f, bite ? "scared" : "cheer");
		if (at (2.7f)) { if (bite) R.set (0, 1, 8), R.set (1, 1, 4), all ("scared"), mood ("i_fear"), say (E_SCARE, P (1.8f, 3.6f), (int64_t) nh), say (E_TRAP, P (3.6f, 2.4f), 0, 4); else R.set (0, 1, 3), all ("cheer"), mood ("i_loot"), say (E_LOOT, P (3.6f, 2.4f)); }
		if (bite) { if (at (2.8f)) h[0]->b.gait = "flee", h[0]->b.go (P (1.3f, 2.9f)), h[0]->b.eye = P (3.6f, 2.4f); for (float x = 3.7f; x < 5.6f; x += .6f) if (at (x)) attack (*h[(size_t) r.i ((int) nh)], P (3.6f, 2.4f)), R.set (0, R.fx[0].t > .5f ? .3f : 1, 8); if (at (5.8f)) R.set (1, 0, 3), R.set (0, 1, 3), say (E_LOOT, P (3.6f, 2.4f)), mood ("i_loot"); after (); }
		else if (at (4.4f)) for (size_t i = 0; i < nh; i++) h[i]->b.go (P (2.8f + .5f * (float) i, 3.2f)), h[i]->b.eye = P (3.6f, 2.4f), h[i]->b.gait = "run"; if (!bite && at (5.4f)) all ("triumph"); break; }
	case RK_GOLD:
		if (at (.6f)) all ("oops", .9f, "cheer"), mood ("i_loot"); for (size_t i = 0; i < nh; i++) { float an = .5f + .9f * (float) i; if (at (1.5f + .15f * (float) i)) h[i]->b.gait = "run", h[i]->b.go (P (3.9f - 1.5f * cosf (an), 2.7f + 1.4f * sinf (an))), h[i]->b.eye = P (3.9f, 2.6f); if (at (3.0f + .2f * (float) i)) h[i]->b.play (i & 1 ? "dance" : "pick", i & 1 ? 0 : 1.3f, "dance"), say (E_LOOT, P (3.9f, 2.6f)); }
		if (at (3.4f)) R.set (0, 1, .4f); if (at (6.0f)) all ("cheer"), mood ("i_loot"); break;

	case RK_BKNIGHT:
		if (at (.4f) && !up.empty ()) R.cast[0].b.play ("triumph", 1.2f, "ready"), say (E_TALK, P (4, 3)), mood ("i_fear"); fight (1.9f); if (at (L - .9f) && R.cast[0].st == AC_DOWN) R.cast[0].b.feel ("i_zzz", .9f); break;
	case RK_LICH:
		if (!up.empty ()) { Body &q = R.cast[0].b; if (at (.4f)) q.play ("talk", 1.9f, "ready"), say (E_TALK, q.p); if (at (2.3f)) q.play ("cast", 1.1f, "ready"), q.feel ("i_skull"), say (E_SPELL, q.p), all ("scared"), mood ("i_fear"); if (at (2.9f)) for (Hero *w : h) shot (q.p, 1.0f, w->b.p, .6f, nullptr, 0xb06cff, .5f); if (at (4.0f)) q.play ("sulk", 1.2f, "ready"), q.feel ("i_sad"), all ("think", 1.0f, "ready"); }
		fight (5.0f); break;
	case RK_GOLEM:
		if (!up.empty ()) { Body &q = R.cast[0].b; if (at (.3f)) q.play ("triumph", 1.2f, "ready"), say (E_ROAR, q.p, 0, 1), mood ("i_fear"); for (float x = 2.0f; x < 6; x += 1.9f) if (at (x)) q.look (h[0]->b.p), q.play ("swing", .8f, "ready"), say (E_FALL, P (3, 3.4f), 0, 2), all ("jump", 1.17f, "ready"); }
		fight (1.9f); break;
	case RK_DRAGON: {
		Actor &c = R.cast[0]; Body &q = c.b; bool ok = c.st != AC_DOWN;
		if (ok) {
			if (at (.4f)) q.play ("dr_roar", 1.8f, "dr_idle"), say (E_ROAR, q.p), all ("scared"), mood ("i_fear"); if (at (1.0f)) for (size_t i = 0; i < nh; i++) h[i]->b.gait = "flee", h[i]->b.speed = 3, h[i]->b.go (P (.9f + .1f * (float) i, 2.4f + .75f * (float) i)), h[i]->b.eye = q.p;
			for (int k = 0; k < 2; k++) if (at (2.6f + 3.6f * (float) k)) q.look (P (1.5f, 3.6f)), q.play ("dr_fire", 2.2f, "dr_idle"); else if (at (3.45f + 3.6f * (float) k)) R.set (0, 1, 8), say (E_FIRE, P (3, 3), 0, 1); else if (at (4.5f + 3.6f * (float) k)) { R.set (0, 0, 6), h[(size_t) r.i ((int) nh)]->b.hat = "x_soot"; }
			for (float x = 4.7f; x < 10.6f; x += .55f) if (at (x) && !(x > 6.1f && x < 8.2f)) { attack (*h[(size_t) r.i ((int) nh)], q.p + v2 { r.f (-.3f, .3f), r.f (.1f, .4f) }); if (q.dur <= 0) q.play ("dr_hit", .6f, "dr_idle"); }
			if (at (8.4f)) for (size_t i = 0; i < nh; i++) if (h[i]->type != H_MAGE && h[i]->type != H_RANGER) h[i]->b.gait = "run", h[i]->b.go (P (2.4f, 2.6f + .7f * (float) i)), h[i]->b.eye = q.p;
			if (at (10.3f)) topple (slot, 0, P (1, 3)), say (E_ROAR, q.p, 0, 2);
		}
		after (); break; }
	default: break;
	}
}

// --- après la scène : ce qu'il faut remettre --------------------------------------------------------------------------

void Dungeon::end (int slot, Group &g)
{
	Room &R = room[slot];
	auto P = [&] (float u, float v) { return loc (slot, u, v); };
	for (size_t i = 0; i < R.cast.size (); i++) if (R.cast[i].st == AC_DOWN) {
		Actor &c = R.cast[i]; bool known = false; for (auto &q : chores) known |= q.slot == slot && q.a == (int) i && (q.kind == CH_BONES || q.kind == CH_WAKE || q.kind == CH_BOSS);
		if (!known) add (slot, R.D ().fam == FINAL ? CH_BOSS : c.bones ? CH_BONES : CH_WAKE, c.b.p, (int) i);
	}
	bool had = false; for (auto &q : chores) had |= q.slot == slot && q.a >= 100;
	if (!had) switch (R.def) {	// a : 100 + l'accessoire à remettre à zéro (et 200 : aucun)
	case RK_SPIKES: add (slot, CH_TRAP, P (3.0f, 3.1f), 100), add (slot, CH_TRAP, P (3.9f, 3.8f), 200); break;
	case RK_ARROWS: add (slot, CH_TRAP, P (3.4f, 1.1f), 100), add (slot, CH_TIDY, P (2.2f, 4.9f), 200), add (slot, CH_TIDY, P (1.2f, 3.9f), 200); break;
	case RK_BOULDER: add (slot, CH_TRAP, P (3.6f, 4.8f), 100), add (slot, CH_TIDY, P (2.4f, 2.0f), 200); break;
	case RK_BRIDGE: for (int i = 0; i < 6; i += 2) add (slot, CH_TRAP, P (2.4f + .42f * (float) i, 3.2f), 100 + i); break;
	case RK_FLAMES: for (int i = 0; i < 3; i++) add (slot, CH_TRAP, P (2.1f + 1.0f * (float) i, 1.6f), 100 + i); break;
	case RK_LEVERS: for (int i = 0; i < 3; i++) add (slot, CH_PUZZLE, P (2.6f + .8f * (float) i, 1.7f), 100 + i); break;
	case RK_STATUES: for (int i = 0; i < 2; i++) add (slot, CH_PUZZLE, P (2.9f + 1.5f * (float) i, 2.2f), 100 + i); break;
	case RK_TALKDOOR: add (slot, CH_PUZZLE, P (3.6f, 1.5f), 100); break;
	case RK_LAB: add (slot, CH_PUZZLE, P (3.8f, 2.7f), 100), add (slot, CH_TIDY, P (2.6f, 4.2f), 200); break;
	case RK_CHEST: add (slot, CH_CHEST, P (3.6f, 2.6f), 100); break;
	case RK_MIMIC: add (slot, CH_CHEST, P (3.6f, 2.6f), 100), add (slot, CH_TIDY, P (2.2f, 4.0f), 200); break;
	case RK_GOLD: add (slot, CH_CHEST, P (3.9f, 2.9f), 100), add (slot, CH_CHEST, P (2.8f, 4.0f), 200); break;
	case RK_CAMP: if (r.f () < .7f) add (slot, CH_TIDY, P (3.2f, 3.6f), 200); break;
	case RK_LICH: add (slot, CH_TIDY, P (2.9f, 3.9f), 200); break;
	case RK_GOLEM: add (slot, CH_TIDY, P (2.6f, 4.3f), 200); break;
	case RK_DRAGON: add (slot, CH_TIDY, P (2.4f, 3.0f), 200), add (slot, CH_TIDY, P (1.7f, 4.4f), 200); break;
	case RK_CRYPT: for (int i = 0; i < 3; i++) R.set (i, 1, 3); break;
	default: break;
	}
	auto n = [&] (int k) { int c = 0; for (auto &q : chores) c += q.kind == k; return c; };
	if (r.f () < .28f && n (CH_DIRT) < 14) add (slot, CH_DIRT, P (r.f (1, 5), r.f (3.9f, 5.2f)));
	int coins = (r.f () < .45f) + (R.def == RK_FOUNTAIN ? 2 : 0) + (R.D ().fam == LOOT);
	for (int i = 0; i < coins && n (CH_COIN) < 24; i++) { add (slot, CH_COIN, P (r.f (1, 5), r.f (3.4f, 5.2f))); chores.back ().n = (int) std::max (1.0f, valueOf (R) * r.f (.15f, .4f)); }
	(void) g;
}

// un élément est remis en place : l'acteur se relève, l'accessoire revient à zéro
bool Dungeon::settle (int i, bool hand)
{
	if (i < 0 || (size_t) i >= chores.size ()) return false;
	Chore c = chores[(size_t) i];
	chores.erase (chores.begin () + i);
	Room &R = room[c.slot];
	if (c.kind == CH_COIN) { stat[ST_COINS]++; earn (c.n, c.p, 4, true), say (E_CHORE, c.p, 0, c.kind); return true; }
	if (c.kind != CH_DIRT) stat[ST_CHORES]++;
	if (c.a >= 0 && c.a < 100 && (size_t) c.a < R.cast.size ()) {
		Actor &q = R.cast[(size_t) c.a];
		q.st = AC_RISE, q.t = 1.0f;
		if (q.bones) q.b.play (RISES[q.fall], .95f, "idle"); else if (!strcmp (q.b.model, "dragon")) q.b.play ("dr_rise", 1.2f, "dr_idle"), q.t = 1.2f; else q.b.play ("getup", .8f, "idle");
	} else if (c.a >= 100 && c.a < 106) { R.set (c.a - 100, 0, 3); if (R.def == RK_BRIDGE && c.a < 105) R.set (c.a - 99, 0, 3); }
	if (R.def == RK_LEVERS && !doable (c.slot)) R.set (3, 0, 2);
	if (R.def == RK_STATUES && !doable (c.slot)) R.set (3, 0, 2);
	say (E_CHORE, c.p, hand, c.kind);
	return true;
}

}
