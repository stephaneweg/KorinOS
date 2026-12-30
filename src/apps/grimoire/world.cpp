// world.cpp -- Grimoire : l'état du jeu, les règles, les effets écrits dans un jeu, la sauvegarde (world.h).
#include "world.h"
#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <queue>

namespace gr {

static const Val &each0 () { return Val::null (); }
#define EACH(v, list) for (const Val *v = (list).first (); v; v = v->next)
static std::vector<std::string> strs (const Val &l) { std::vector<std::string> o; EACH (v, l) o.push_back (v->asStr ()); return o; }
static std::string ids (const std::vector<std::string> &l) { std::string s = "["; for (auto &x : l) s += (s.size () > 1 ? "," : "") + quote (x); return s + "]"; }

void Reply::num (const char *k, double v) { f.push_back ({ k, v == floor (v) ? str ("%lld", (long long) v) : str ("%.2f", v) }); }
void Reply::txt (const char *k, const std::string &v) { f.push_back ({ k, quote (v) }); }
void Reply::yes (const char *k, bool v) { f.push_back ({ k, v ? "true" : "false" }); }
std::string Reply::json () const
{
	std::string s = ok ? "{\"ok\":true" : "{\"ok\":false,\"erreur\":" + quote (err);
	for (auto &k : f) s += "," + quote (k.first) + ":" + k.second;
	if (!tell.empty ()) s += ",\"infos\":" + ids (tell);
	return s + "}";
}

const Val *Area::legend (char c, const Val &common) const
{
	char k[2] = { c, 0 };
	for (const Val *l : { &(**j)["legend"], &common }) for (const Val *v = l->first (); v; v = v->next) if (v->key && !strcmp (v->key, k)) return v;	// (find () ne distingue pas les majuscules)
	return nullptr;
}

// --- chargement -------------------------------------------------------------------------------------------------------

bool World::load (const Files &f, std::string &err)
{
	files = &f;
	if (!f.json ("game.json", game, err) || !f.json ("rules.json", rules, err)) return false;
	if (!(*game)["start"].isObj () || !(*rules)["heroes"].isObj ()) { err = "game.json : « start » manque, ou rules.json : « heroes »"; return false; }
	return true;
}

void World::loadArea (const std::string &id, std::string &err, bool)
{
	if (areas.count (id)) return;
	auto a = std::make_shared<Area> ();
	a->id = id, a->j = std::make_shared<Json> ();
	std::string file = "areas/" + id + ".json";
	if (!files->json (file, *a->j, err)) return;
	const Val &j = **a->j;
	a->sw = j["scene"][0].asInt (16), a->sh = j["scene"][1].asInt (9);
	const Val &g = j["grid"];
	a->gh = (int) g.size (), a->gw = (int) g[0].size ();
	if (a->gw < 1 || a->gh < 1 || a->sw < 4 || a->sh < 4 || a->w () > 64 || a->h () > 62) { err = file + " : la grille des scènes doit tenir dans 64 x 62 cases"; return; }
	a->tiles.resize ((size_t) (a->w () * a->h ()));
	for (auto &t : a->tiles) t.block = true;
	int gy = 0;
	EACH (row, g) {
		int gx = 0;
		if ((int) row->size () != a->gw) { err = file + " : les lignes de « grid » n'ont pas toutes la même longueur"; return; }
		EACH (s, *row) {
			std::string n = s->asStr ();
			a->grid.push_back (n);
			if (!n.empty ()) {
				const Val &sc = j["scenes"][n.c_str ()], &m = sc["map"];
				if (!sc.isObj () || (int) m.size () != a->sh) { err = file + " : la scène « " + n + " » manque ou n'a pas " + str ("%d", a->sh) + " lignes"; return; }
				int y = 0;
				EACH (l, m) {
					if ((int) l->slen_ != a->sw) { err = file + str (" : scène « %s », ligne %d : %u caractères au lieu de %d", n.c_str (), y + 1, l->slen_, a->sw); return; }
					for (int x = 0; x < a->sw; x++) {
						Tile &t = a->tiles[(size_t) ((gy * a->sh + y) * a->w () + gx * a->sw + x)];
						t.ch = l->s[x];
						const Val *k = a->legend (t.ch, (*game)["legend"]);
						if (!k) { err = file + str (" : scène « %s » : « %c » n'est pas dans la légende", n.c_str (), t.ch); return; }
						t.block = (*k)["block"].asBool ();
					}
					y++;
				}
			}
			gx++;
		}
		gy++;
	}
	// ce qui est posé à la main bouche ses cases
	EACH (s, j["scenes"]) {
		Cell o;
		if (!a->origin (s->key, o)) continue;
		EACH (p, (*s)["props"]) if ((*p)["block"].isArr ()) {
			float bw = (float) (*p)["block"][0].asDouble (1), bh = (float) (*p)["block"][1].asDouble (1), cx = (float) (*p)["at"][0].asDouble (), cy = (float) (*p)["at"][1].asDouble ();
			for (int y = 0; y < a->sh; y++) for (int x = 0; x < a->sw; x++)
				if (fabsf ((float) x + .5f - cx) < bw / 2 && fabsf ((float) y + .5f - cy) < bh / 2) a->tiles[(size_t) ((o.y + y) * a->w () + o.x + x)].block = true;
		}
	}
	areas[id] = a;
}

void World::place (Actor &a, const Val &d)	// d : ce que rules.json dit du héros, du monstre ou du personnage
{
	const Val &r = *rules;
	a.name = d["name"].asStr (a.id.c_str ()), a.model = d["model"].asStr ("knight"), a.role = d["role"].asStr (), a.voice = d["voice"].asStr (), a.weapon = d["weapon"].asStr ();
	a.level = d["level"].asInt (1), a.armor = d["armor"].asInt (10), a.speed = d["speed"].asInt (r["speed"].asInt (6)), a.big = d["big"].asInt ();
	a.hpMax = a.hp = std::max (1, d["hp"].isStr () ? (int) eval (d["hp"].asStr (), [&] (const std::string &n) { return n == "players" ? (double) heroes ().size () : 0; }).total : d["hp"].asInt (4));	// (« 20 + 10 * players »)
	EACH (v, d["abilities"]) a.abil[v->key] = v->asInt (10);
	EACH (v, d["resources"]) a.res[v->key] = v->asInt ();
	a.profs = strs (d["skills"]), a.items = strs (d["items"]), a.spells = strs (d["spells"]), a.held = strs (d["held"]);
}

Actor *World::spawn (const Val &d, Cell o, Reply *r)
{
	Actor a;
	a.id = d["id"].asStr (), a.def = d["type"].asStr (), a.area = areaId;
	const Val &m = (*rules)["monsters"][a.def.c_str ()];
	a.kind = m.isObj () ? "monster" : "npc", a.side = m.isObj () ? "foes" : "neutral";
	place (a, m.isObj () ? m : d);
	if (m.isObj () && d["name"].isStr ()) a.name = d["name"].asStr ();
	if (d["side"].isStr ()) a.side = d["side"].asStr ();
	if (d["role"].isStr ()) a.role = d["role"].asStr ();
	if (d["voice"].isStr ()) a.voice = d["voice"].asStr ();
	a.hidden = d["hidden"].asBool ();
	a.at = { o.x + d["at"][0].asInt (), o.y + d["at"][1].asInt () };
	a.face = (float) d["face"].asDouble (0);
	std::string base = a.id.empty () ? a.def : a.id;
	auto taken = [&] (const std::string &i) { for (auto &q : actors) if (q.id == i) return true; return false; };
	a.id = base;
	for (int k = 2; a.id.empty () || taken (a.id); k++) a.id = base + str ("_%d", k);
	// deux monstres du même nom se distinguent par un numéro
	int n = 1;
	for (auto &q : actors) if (q.area == a.area && q.def == a.def && !a.def.empty () && !q.dead) n++;
	if (n > 1 && a.kind == "monster" && !d["name"].isStr ()) a.name += str (" %d", n);
	if (r && !free (a.at)) {	// apparu en cours de jeu : la case libre la plus proche
		Cell best = a.at; int bd = INT_MAX;
		for (int y = -4; y <= 4; y++) for (int x = -4; x <= 4; x++) { Cell c { a.at.x + x, a.at.y + y }; if (free (c) && inScene (c) && dist (c, a.at) < bd) best = c, bd = dist (c, a.at); }
		a.at = best;
	}
	actors.push_back (a);
	if (r && !a.hidden) { Ev &e = emit (E_SPAWN, a.id); e.at = a.at, e.extra = d["fx"].asStr (); }
	return &actors.back ();
}

void World::populate (Area &a)
{
	if (!populated.insert (a.id).second) return;
	EACH (s, (**a.j)["scenes"]) {
		Cell o;
		if (!a.origin (s->key, o)) continue;
		EACH (n, (*s)["actors"]) if (when ((*n)["when"])) spawn (*n, o, nullptr);
		EACH (p, (*s)["objects"]) {
			Object q;
			q.id = (*p)["id"].asStr (), q.name = (*p)["name"].asStr (q.id.c_str ()), q.area = a.id, q.def = p;
			q.at = { o.x + (*p)["at"][0].asInt (), o.y + (*p)["at"][1].asInt () }, q.w = std::max (1, (*p)["size"][0].asInt (1)), q.h = std::max (1, (*p)["size"][1].asInt (1));
			q.locked = (*p)["locked"].asBool (), q.hidden = (*p)["hidden"].asBool (), q.open = (*p)["open"].asBool ();
			objects.push_back (q);
		}
		EACH (z, (*s)["zones"]) {
			Zone q;
			q.id = (*z)["id"].asStr (), q.area = a.id, q.def = z;
			q.x = o.x + (*z)["cells"][0].asInt (), q.y = o.y + (*z)["cells"][1].asInt (), q.w = (*z)["cells"][2].asInt (1), q.h = (*z)["cells"][3].asInt (1), q.hidden = (*z)["hidden"].asBool ();
			zones.push_back (q);
		}
	}
}

bool World::start (const std::vector<std::string> &hs, std::string &err)
{
	if (hs.empty () || hs.size () > 8) { err = "de un à huit joueurs"; return false; }
	actors.clear (), objects.clear (), zones.clear (), flags.clear (), visited.clear (), notes.clear (), quests.clear (), order.clear (), populated.clear (), ev.clear ();
	noteId = 0, turn = -1, round = 0, ended.clear (), waiting.clear (), called.clear (), vote = Vote (), speaker = speeches = 0, agreed = false, played = 0, areaId.clear (), sceneId.clear ();
	int n = 0;
	for (auto &h : hs) {
		const Val &d = (*rules)["heroes"][h.c_str ()];
		if (!d.isObj ()) { err = "héros inconnu : " + h; return false; }
		Actor a;
		a.id = a.def = h, a.kind = "hero", a.side = "heroes", a.player = ++n;
		place (a, d);
		actors.push_back (a);
	}
	EACH (q, (*game)["quests"]) quests.push_back ({ q->key, (*q)["name"].asStr (q->key), false, false });
	const Val &s = (*game)["start"];
	light = s["light"].asStr ("day");
	EACH (f, s["flags"]) flags[f->key] = f->asDouble ();
	Reply r;
	if (!enter (s["area"].asStr (), s["scene"].asStr (), r, true)) { err = r.err; return false; }
	return true;
}

// le groupe arrive dans une scène ; snap : posé à son entrée (une autre zone, le début), sinon il y est déjà venu à pied
bool World::enter (const std::string &id, const std::string &scene, Reply &r, bool snap)
{
	std::string err;
	bool other = id != areaId;
	loadArea (id, err, true);
	if (!err.empty ()) return r.fail (err);
	Area &a = *areas[id];
	Cell o;
	if (!a.origin (scene, o)) return r.fail ("scène inconnue : " + scene);
	std::string from = sceneId, fromArea = areaId;
	areaId = id, sceneId = scene;
	populate (a);
	const Val &s = a.scene (scene);
	if (snap || other) {
		const Val &e = s["entry"].isObj () ? (s["entry"][fromArea.c_str ()].isArr () ? s["entry"][fromArea.c_str ()] : s["entry"]["default"]) : s["entry"];
		Cell c { o.x + e[0].asInt (a.sw / 2), o.y + e[1].asInt (a.sh / 2) };
		for (Actor *h : heroes ()) h->area = id, h->at = { -100, -100 };
		for (Actor *h : heroes ()) {
			Cell best = c; int bd = INT_MAX;
			for (int y = o.y; y < o.y + a.sh; y++) for (int x = o.x; x < o.x + a.sw; x++) { int d = dist ({ x, y }, c) * 8 + abs (x - c.x) + abs (y - c.y); if (d < bd && free ({ x, y }) && !path (*h, c, 0, true).empty ()) best = { x, y }, bd = d; else if (d < bd && free ({ x, y })) best = { x, y }, bd = d; }
			h->at = best, h->face = (float) e[2].asDouble (0);
		}
		if (s["light"].isStr ()) light = s["light"].asStr ();
		show ();
	} else {
		Ev &e = emit (E_SCENE);
		e.to = scene, e.text = s["name"].asStr ();
		if (s["light"].isStr () && light != s["light"].asStr ()) light = s["light"].asStr (), emit (E_LIGHT).text = light;
	}
	bool first = visited.insert (id + "/" + scene).second;
	r.txt ("scene", s["name"].asStr (scene.c_str ()));
	if (first) r.txt ("description", s["description"].asStr ());
	r.raw ("etat", sceneJson (true));
	Actor *lead = heroes (true).empty () ? nullptr : heroes (true)[0];
	if (first) run (s["on"]["first"], lead, nullptr, r);
	run (s["on"]["enter"], lead, nullptr, r);
	return true;
}

void World::show ()
{
	const Area *a = area ();
	if (!a) return;
	Ev &e = emit (E_AREA);
	e.to = sceneId, e.text = a->scene (sceneId)["name"].asStr (), e.extra = light;
}

// --- retrouver ce que nomme un LLM ------------------------------------------------------------------------------------

Actor *World::hero (int p) { for (auto &a : actors) if (a.player == p) return &a; return nullptr; }
Actor *World::actor (const std::string &n)
{
	if (n.empty ()) return nullptr;
	for (auto &a : actors) if (a.id == n && a.area == areaId) return &a;
	std::string f = fold (n);
	if (isdigit ((unsigned char) f[0]) && f.size () < 3) return hero (atoi (f.c_str ()));
	if (!f.compare (0, 6, "joueur")) return hero (atoi (f.c_str () + 6));
	for (auto &a : actors) if (a.area == areaId && !a.hidden && same (a.name, n)) return &a;
	Actor *hit = nullptr;	// le début d'un nom, s'il n'y en a qu'un ici
	for (auto &a : actors) if (a.area == areaId && !a.hidden && !a.dead && inScene (a.at) && fold (a.name).find (f) != std::string::npos) { if (hit) return nullptr; hit = &a; }
	return hit;
}
Object *World::object (const std::string &n)
{
	for (auto &o : objects) if (o.area == areaId && o.id == n) return &o;
	for (auto &o : objects) if (o.area == areaId && !o.hidden && same (o.name, n) && inScene (o.at)) return &o;
	return nullptr;
}
Actor *World::current () { return turn >= 0 && (size_t) turn < order.size () ? actor (order[(size_t) turn]) : nullptr; }
std::vector<Actor *> World::heroes (bool up) { std::vector<Actor *> o; for (auto &a : actors) if (a.kind == "hero" && (!up || a.up ())) o.push_back (&a); return o; }
std::vector<Actor *> World::here () { std::vector<Actor *> o; for (auto &a : actors) if (a.area == areaId && !a.hidden && !a.dead && inScene (a.at)) o.push_back (&a); return o; }
std::string World::itemName (const std::string &id) const { return (*rules)["items"][id.c_str ()]["name"].asStr (id.c_str ()); }

bool World::when (const Val &v, const Actor *who) const
{
	if (v.isNull ()) return true;
	if (v.isBool ()) return v.asBool ();
	Roll r = eval (v.asStr (), [&] (const std::string &n) -> double {
		if (!n.compare (0, 4, "has.")) { for (auto &a : actors) if (a.kind == "hero" && a.has (n.substr (4))) return 1; return 0; }
		if (!n.compare (0, 5, "dead.")) { for (auto &a : actors) if (a.id == n.substr (5)) return a.dead; return 0; }
		if (!n.compare (0, 5, "open.")) { for (auto &o : objects) if (o.id == n.substr (5)) return o.open; return 0; }
		if (!n.compare (0, 3, "hp.")) { for (auto &a : actors) if (a.id == n.substr (3)) return a.dead ? 0 : 100.0 * a.hp / std::max (1, a.hpMax); return 0; }	// (en centièmes)
		if (!n.compare (0, 3, "in.")) return sceneId == n.substr (3);
		if (n == "minutes") return floor (played / 60);
		if (n == "combat") return turn >= 0;
		if (n == "players") { double k = 0; for (auto &a : actors) k += a.kind == "hero"; return k; }
		if (n == "foes") { double k = 0; for (auto &a : actors) k += a.area == areaId && a.side == "foes" && a.up () && !a.hidden && inScene (a.at); return k; }
		if (who && !n.compare (0, 4, "who.")) return var (who, n.substr (4), "", false);
		return flag (n);
	});
	return r.err.empty () && r.total != 0;
}

// --- les règles -------------------------------------------------------------------------------------------------------

double World::var (const Actor *a, const std::string &n, const std::string &abil, bool prof) const
{
	if (!a) return 0;
	auto mod = [&] (const std::string &k) { auto i = a->abil.find (k); int v = i == a->abil.end () ? 10 : i->second; return eval (expr ("mod", "floor((v - 10) / 2)"), [&] (const std::string &q) { return q == "v" ? (double) v : 0; }).total; };
	auto profv = [&] { return eval (expr ("proficiency", "2 + floor((level - 1) / 4)"), [&] (const std::string &q) { return q == "level" ? (double) a->level : 0; }).total; };
	if (n == "mod") return abil.empty () ? 0 : mod (abil);
	if (n == "prof") return prof ? profv () : 0;
	if (n == "proficiency") return profv ();
	if (n == "level") return a->level;
	if (n == "armor") return a->armor;
	if (n == "hp") return a->hp;
	if (n == "hpMax") return a->hpMax;
	if (!n.compare (0, 4, "mod_")) return mod (n.substr (4));
	auto i = a->abil.find (n);
	if (i != a->abil.end ()) return i->second;
	auto k = a->res.find (n);
	return k != a->res.end () ? k->second : flag (n);
}
Roll World::roll (const Actor *a, const std::string &e, const std::string &abil, bool prof, int adv, int mult) const
{
	return eval (e, [&] (const std::string &n) { return var (a, n, abil, prof); }, adv, mult);
}

bool World::free (Cell c, const Actor *me, bool allies) const
{
	const Area *a = area ();
	if (!a || c.x < 0 || c.y < 0 || c.x >= a->w () || c.y >= a->h ()) return false;
	bool block = a->tiles[(size_t) (c.y * a->w () + c.x)].block;
	for (auto &o : objects) if (o.area == areaId && !o.gone && !o.hidden && c.x >= o.at.x && c.y >= o.at.y && c.x < o.at.x + o.w && c.y < o.at.y + o.h) {
		const Val &d = *o.def;
		if (d["bridges"].asBool ()) block = !o.open;		// (un pont-levis : ouvert, il rend sa case praticable)
		else if (d["block"].asBool (true) && !(o.open && d["passage"].asBool ())) block = true;
	}
	if (block) return false;
	for (auto &q : actors) if (&q != me && q.area == areaId && !q.hidden && !q.dead && dist (q.at, c) <= q.big && !(allies && me && (q.side == me->side || (turn < 0 && q.side == "neutral")))) return false;
	return true;
}

std::vector<Cell> World::path (const Actor &me, Cell to, int reach, bool allies, const std::string &scene2) const
{
	const Area *a = area ();
	std::vector<Cell> out;
	if (!a) return out;
	int W = a->w (), H = a->h ();
	std::vector<int> cost ((size_t) (W * H), INT_MAX), from ((size_t) (W * H), -1);
	typedef std::pair<int, int> P;
	std::priority_queue<P, std::vector<P>, std::greater<P>> q;
	auto ix = [&] (Cell c) { return c.y * W + c.x; };
	if (me.at.x < 0 || me.at.y < 0 || me.at.x >= W || me.at.y >= H) return out;
	cost[(size_t) ix (me.at)] = 0, q.push ({ 0, ix (me.at) });
	int end = -1;
	while (!q.empty ()) {
		auto [d, i] = q.top ();
		q.pop ();
		if (d > cost[(size_t) i]) continue;
		Cell c { i % W, i / W };
		if (dist (c, to) <= reach && (c == me.at || free (c, &me)) && (reach < 1 || c == to || sight (c, to))) { end = i; break; }
		for (int k = 0; k < 8; k++) {
			static const int DX[8] = { 1, -1, 0, 0, 1, 1, -1, -1 }, DY[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
			Cell n { c.x + DX[k], c.y + DY[k] };
			if (n.x < 0 || n.y < 0 || n.x >= W || n.y >= H) continue;
			std::string s = a->sceneAt (n);
			if (s != sceneId && (scene2.empty () || s != scene2)) continue;
			if (!free (n, &me, allies)) continue;
			if (k >= 4 && (!free ({ c.x + DX[k], c.y }, &me, true) || !free ({ c.x, c.y + DY[k] }, &me, true))) continue;	// (pas à travers un angle)
			int nd = d + (k < 4 ? 10 : 14);
			if (nd < cost[(size_t) ix (n)]) cost[(size_t) ix (n)] = nd, from[(size_t) ix (n)] = i, q.push ({ nd, ix (n) });
		}
	}
	for (int i = end; i >= 0; i = from[(size_t) i]) out.push_back ({ i % W, i / W });
	std::reverse (out.begin (), out.end ());
	return out;	// (la première case est celle du départ)
}

bool World::sight (Cell a, Cell b) const
{
	const Area *m = area ();
	int n = dist (a, b);
	for (int i = 1; i < n; i++) {
		Cell c { (int) lround (a.x + (double) (b.x - a.x) * i / n), (int) lround (a.y + (double) (b.y - a.y) * i / n) };
		const Tile &t = m->tiles[(size_t) (c.y * m->w () + c.x)];
		const Val *l = m->legend (t.ch, (*game)["legend"]);
		if (t.block && !(l && (*l)["see"].asBool ())) return false;
		for (auto &o : objects) if (o.area == areaId && !o.gone && !o.open && (*o.def)["passage"].asBool () && c.x >= o.at.x && c.y >= o.at.y && c.x < o.at.x + o.w && c.y < o.at.y + o.h) return false;
	}
	return true;
}

static std::string diceJson (const Roll &r) { std::string s = "["; for (auto &d : r.dice) s += (s.size () > 1 ? "," : "") + str ("%s%d%s", d.dropped ? "\"(" : "", d.value, d.dropped ? ")\"" : ""); return s + "]"; }

bool World::test (Actor &a, const std::string &skill, int dc, int adv, const std::string &why, Reply &r)
{
	const Val &sk = (*rules)["skills"], &ab = (*rules)["abilities"];
	std::string abil, name, key;
	EACH (s, sk) if (same (s->key, skill) || same ((*s)["name"].asStr (), skill)) abil = (*s)["ability"].asStr (), name = (*s)["name"].asStr (), key = s->key;
	if (abil.empty ()) EACH (s, ab) if (same (s->key, skill) || same (s->asStr (), skill)) abil = s->key, name = s->asStr (), key = s->key;
	if (abil.empty ()) { std::string l; EACH (s, sk) l += std::string (l.empty () ? "" : ", ") + s->key; EACH (s, ab) l += std::string (", ") + s->key; return r.fail ("compétence inconnue : " + skill + " ; possibles : " + l); }
	bool prof = std::find (a.profs.begin (), a.profs.end (), key) != a.profs.end ();
	Roll q = roll (&a, expr ("test", "1d20 + mod + prof"), abil, prof, adv);
	bool ok = q.total >= dc;
	Ev &e = emit (E_DICE, a.id);
	e.text = name, e.extra = why, e.dice = q.dice, e.a = (int) q.total, e.b = dc, e.c = q.first, e.ok = ok;
	r.raw ("des", diceJson (q)), r.num ("total", q.total), r.num ("difficulte", dc), r.yes ("reussite", ok), r.num ("marge", q.total - dc);
	a.tests++, a.passed += ok;
	return ok;
}

void World::heal (Actor &t, int n, Reply &r)
{
	if (t.dead) { r.fail (t.name + " est mort"); return; }
	int hp = std::min (t.hpMax, t.hp + n), d = hp - t.hp;
	t.hp = hp;
	Ev &e = emit (E_HP, t.id);
	e.a = d, e.b = t.hp, e.c = t.hpMax;
	if (t.down && t.hp > 0) t.down = t.stable = false, t.saveOk = t.saveKo = 0, emit (E_DOWN, t.id).a = 0, r.tell.push_back (t.name + " reprend connaissance.");
}

void World::hurt (Actor &t, int n, const std::string &type, Actor *by, Reply &r)
{
	const Val &d = (*rules)[t.kind == "hero" ? "heroes" : "monsters"][t.def.c_str ()];
	std::string note;
	EACH (v, d["resist"]) if (same (v->asStr (), type)) n /= 2, note = "résiste";
	EACH (v, d["weak"]) if (same (v->asStr (), type)) n *= 2, note = "vulnérable";
	EACH (v, d["immune"]) if (same (v->asStr (), type)) n = 0, note = "immunisé";
	for (auto &c : t.conditions) EACH (v, (*rules)["conditions"][c.c_str ()]["resist"]) if (same (v->asStr (), type)) n /= 2, note = "résiste";
	if (!note.empty ()) r.tell.push_back (t.name + " est " + (note == "résiste" ? "résistant" : note) + " (" + type + ").");
	n = std::max (0, n);
	t.taken += std::min (n, t.hp);
	if (by) by->dealt += std::min (n, t.hp);
	t.hp = std::max (0, t.hp - n);
	Ev &e = emit (E_HP, t.id);
	e.a = -n, e.b = t.hp, e.c = t.hpMax;
	if (t.hp > 0) {	// les paliers d'un adversaire : « hurt » : [{ "below": 0.5, "do": [...] }], une fois chacun
		int k = 0; std::string id = t.id;
		EACH (v, d["hurt"]) { std::string mark = str ("palier:%s:%d", id.c_str (), k++); if (t.hp <= t.hpMax * (*v)["below"].asDouble () && !flag (mark)) flags[mark] = 1, run ((*v)["do"], &t, nullptr, r); }
	}
	if (t.hp > 0 || !t.up ()) {
		if (t.down && !t.dead && n > 0) { t.stable = false; if (++t.saveKo >= (*rules)["dying"]["failures"].asInt (3)) die (t, by, r); }
		return;
	}
	if (t.kind == "hero" && (*rules)["dying"].isObj ()) {
		t.down = true, t.stable = false, t.saveOk = t.saveKo = 0;
		emit (E_DOWN, t.id).a = 1;
		r.tell.push_back (t.name + " tombe à 0 PV, inconscient et mourant : un soin le relève.");
		if (heroes (true).empty ()) run ((*game)["on"]["defeat"], &t, nullptr, r);
	} else die (t, by, r);
}

bool World::addCondition (Actor &t, const std::string &c)
{
	EACH (v, (*rules)[t.kind == "hero" ? "heroes" : "monsters"][t.def.c_str ()]["steady"]) if (c == v->asStr ()) return false;	// (ce qui ne prend pas sur lui)
	if (std::find (t.conditions.begin (), t.conditions.end (), c) == t.conditions.end ()) t.conditions.push_back (c);
	return true;
}

// les réserves pleines d'un héros à son niveau : celles du départ, puis ce que chaque niveau change
void World::restHero (Actor &h, bool revive, Reply &r)
{
	if (h.dead && !revive) return;
	if (h.dead) {
		h.dead = false, h.down = true, h.hp = 0;
		if (Actor *l = heroes (true).empty () ? nullptr : heroes (true)[0]) if (l->area == h.area) { h.at = { -100, -100 }; for (int k = 1, ok = 0; k < 8 && !ok; k++) for (int y = -k; y <= k && !ok; y++) for (int x = -k; x <= k && !ok; x++) { Cell c { l->at.x + x, l->at.y + y }; if (free (c, &h) && inScene (c)) h.at = c, ok = 1, emit (E_WALK).walks.push_back ({ h.id, { c } }); } }
	}
	heal (h, h.hpMax, r);
	const Val &d = (*rules)["heroes"][h.def.c_str ()];
	EACH (v, d["resources"]) h.res[v->key] = v->asInt ();
	EACH (l, d["levels"]) if (atoi (l->key) <= h.level) EACH (v, (*l)["resources"]) h.res[v->key] = v->asInt ();
}

void World::level (Actor &h, int n, Reply &r)
{
	const Val &d = (*rules)["heroes"][h.def.c_str ()];
	while (h.level < n) {
		h.level++;
		const Val &l = d["levels"][str ("%d", h.level).c_str ()];
		h.hpMax += l["hp"].asInt (), h.armor += l["armor"].asInt ();
		if (!h.dead && !h.down) h.hp += l["hp"].asInt ();
		EACH (v, l["abilities"]) h.abil[v->key] = v->asInt ();
		EACH (v, l["resources"]) h.res[v->key] = v->asInt ();
		EACH (v, l["spells"]) h.spells.push_back (v->asStr ());
		Ev &e = emit (E_HP, h.id);
		e.a = 0, e.b = h.hp, e.c = h.hpMax;
		r.tell.push_back (h.name + str (" passe au niveau %d. ", h.level) + l["tell"].asStr ());
	}
}

void World::die (Actor &t, Actor *by, Reply &r)
{
	if (t.dead) return;
	t.dead = true, t.down = false;
	if (by) by->kills++;
	emit (E_DOWN, t.id).a = 2;
	r.tell.push_back (t.name + (t.kind == "hero" ? " meurt." : " est vaincu."));
	const Area *m = area ();
	std::string id = t.id;
	Actor *w = by ? by : &t;
	EACH (s, (**m->j)["scenes"]) EACH (n, (*s)["actors"]) if (id == (*n)["id"].asStr ()) run ((*n)["on"]["defeat"], w, nullptr, r);
}

bool World::attack (Actor &a, Actor &t, const std::string &weapon, int adv, Reply &r)
{
	const Val &items = (*rules)["items"];
	std::string wid = a.weapon;
	if (!weapon.empty ()) { wid.clear (); for (auto &i : a.items) if (same (i, weapon) || same (itemName (i), weapon)) wid = i; if (wid.empty ()) return r.fail (a.name + " n'a pas « " + weapon + " » ; objets : " + ids (a.items)); }
	const Val &w = items[wid.c_str ()].isObj () ? items[wid.c_str ()] : items["unarmed"];
	int range = w["range"].asInt (1), d = gap (a, t);
	if (d > range) return r.fail (str ("hors de portée : %s est à %d cases, %s porte à %d. Déplacer d'abord %s.", t.name.c_str (), d, w["name"].asStr ("l'attaque"), range, a.name.c_str ()));
	if (d > 1 && !sight (a.at, t.at)) return r.fail ("quelque chose cache la cible");
	std::string abil = w["ability"].asStr ("for");
	for (auto &c : t.conditions) if ((*rules)["conditions"][c.c_str ()]["exposed"].asBool ()) adv++;
	for (auto &c : a.conditions) if ((*rules)["conditions"][c.c_str ()]["hindered"].asBool ()) adv--;
	if (t.down) adv++;
	Roll q = roll (&a, expr ("attack", "1d20 + mod + prof"), abil, true, adv < 0 ? -1 : adv > 0);
	int ac = (int) roll (&t, expr ("defense", "armor")).total, critAt = (*rules)["critical"].asInt (20);
	bool crit = q.first >= critAt, hit = crit || (q.first > 1 && q.total >= ac);
	a.face = (float) atan2 (t.at.x - a.at.x, t.at.y - a.at.y);
	Ev &e = emit (E_ATTACK, a.id);
	e.to = t.id, e.text = w["name"].asStr ("attaque"), e.extra = w["fx"].asStr (), e.dice = q.dice, e.a = (int) q.total, e.b = ac, e.c = q.first, e.ok = hit, e.crit = crit, e.ranged = d > 1 && range > 2;
	r.txt ("attaquant", a.name), r.txt ("cible", t.name), r.num ("jet", q.total), r.num ("defense", ac), r.yes ("touche", hit);
	if (crit) r.yes ("critique", true);
	if (q.first == 1) r.yes ("maladresse", true);
	if (!hit) return true;
	Roll dm = roll (&a, std::string (w["damage"].asStr ("1")) + " + " + expr ("damage", "mod"), abil, true, 0, crit ? 2 : 1);
	int n = std::max (1, (int) dm.total);
	r.num ("degats", n);
	hurt (t, n, w["type"].asStr ("physique"), &a, r);
	r.txt ("etat_cible", t.dead ? "vaincu" : t.down ? "à terre" : t.hp * 2 <= t.hpMax ? "mal en point" : "debout");
	return true;
}

// --- les effets écrits dans un jeu ------------------------------------------------------------------------------------

void World::setFlag (const std::string &f, double v, Reply &r)
{
	flags[f] = v;
	for (auto &q : quests) {
		const Val &d = (*game)["quests"][q.id.c_str ()];
		if (!q.shown && when (d["when"])) { q.shown = true; Ev &e = emit (E_QUEST); e.text = q.name; r.tell.push_back ("Nouvel objectif : " + q.name); }
		if (q.shown && !q.done && d["done"].isStr () && when (d["done"])) { q.done = true; Ev &e = emit (E_QUEST); e.text = q.name, e.ok = true; r.tell.push_back ("Objectif accompli : " + q.name); }
	}
}

// un effet : un objet dont le premier champ connu dit quoi faire (docs/GRIMOIRE.md, « Les effets »)
void World::run (const Val &l, Actor *who, Object *obj, Reply &r, int depth)
{
	if (depth > 8) { r.tell.push_back ("(effets du jeu trop imbriqués)"); return; }
	std::string whoId = who ? who->id : "", objId = obj ? obj->id : "";
	EACH (e, l) {
		const Val &x = *e;
		who = whoId.empty () ? nullptr : actor (whoId), obj = objId.empty () ? nullptr : object (objId);	// (spawn déplace le tableau)
		if (!when (x["when"], who)) { run (x["else"], who, obj, r, depth + 1); continue; }
		Cell o;
		if (area ()) area ()->origin (x["scene"].asStr (sceneId.c_str ()), o);
		auto at = [&] () -> Cell { return x["at"].isArr () ? Cell { o.x + x["at"][0].asInt (), o.y + x["at"][1].asInt () } : obj ? obj->at : who ? who->at : o; };
		std::vector<Actor *> target;
		std::string to = x["to"].asStr ("who");
		if (to == "all") target = heroes ();
		else if (to == "seen") { int far = x["range"].asInt (99); if (who) for (Actor *h : heroes (true)) if (inScene (h->at) && gap (*who, *h) <= far && sight (who->at, h->at)) {
			auto sg = [] (int v) { return v > 0 ? 1 : v < 0 ? -1 : 0; };	// (un pilier tout contre lui, vers celui qui le voit, l'abrite aussi)
			int dx = sg (who->at.x - h->at.x), dy = sg (who->at.y - h->at.y);
			bool safe = false;
			for (Cell c : { Cell { h->at.x + dx, h->at.y }, Cell { h->at.x, h->at.y + dy } }) safe |= !(c == h->at) && gap (*who, *h) > 1 && !sight (h->at, { 2 * c.x - h->at.x, 2 * c.y - h->at.y });
			if (!safe) target.push_back (h);
		} }	// (un pilier protège du souffle)
		else if (to == "who") { if (who) target.push_back (who); }
		else if (Actor *t = actor (to)) target.push_back (t);
		if (x["tell"].isStr ()) r.tell.push_back (x["tell"].asStr ());
		if (x["flag"].isStr ()) setFlag (x["flag"].asStr (), x["value"].asDouble (1), r);
		if (x["give"].isStr ()) { if (target.empty () && !heroes ().empty ()) target.push_back (heroes ()[0]); if (!target.empty ()) { std::string i = x["give"].asStr (); r.tell.push_back (stow (target[0], i, r)->name + " reçoit : " + itemName (i) + "."); } }
		if (x["take"].isStr ()) for (Actor *h : heroes ()) { auto i = std::find (h->items.begin (), h->items.end (), x["take"].asStr ()); if (i != h->items.end ()) { h->items.erase (i); break; } }
		if (x["open"].isStr () || x["close"].isStr ()) if (Object *q = object (x["open"].asStr (x["close"].asStr ()))) { q->open = x["open"].isStr (), q->locked = false, q->hidden = false; Ev &g = emit (E_OPEN, q->id); g.a = q->open; }
		if (x["show"].isStr ()) { if (Object *q = object (x["show"].asStr ())) q->hidden = false, emit (E_SHOW, q->id).a = 1; for (auto &q : actors) if (q.area == areaId && q.id == x["show"].asStr () && q.hidden) { q.hidden = false; Ev &g = emit (E_SPAWN, q.id); g.at = q.at, g.extra = x["fx"].asStr (); } }
		if (x["remove"].isStr ()) { if (Object *q = object (x["remove"].asStr ())) q->gone = true, emit (E_SHOW, q->id).a = 0; if (Actor *q = actor (x["remove"].asStr ())) if (q->kind != "hero") { q->hidden = true; Ev &g = emit (E_REMOVE, q->id); g.extra = x["fx"].asStr (); } }
		if (x["reveal"].isStr ()) for (auto &z : zones) if (z.area == areaId && z.id == x["reveal"].asStr () && z.hidden) z.hidden = false, emit (E_REVEAL, z.id);
		if (x["side"].isStr ()) for (Actor *t : target) t->side = x["side"].asStr ();
		if (x["spawn"].isObj ()) { std::string s = x["count"].isStr () ? x["count"].asStr () : str ("%d", x["count"].asInt (1)); int n = (int) roll (who, replaceAll (s, "players", str ("%d", (int) heroes ().size ()))).total; for (int i = 0; i < n && i < 12; i++) spawn (x["spawn"], o, &r); }
		if (x["hurt"].isStr ()) { std::vector<std::string> t; for (Actor *q : target) t.push_back (q->id); for (auto &q : t) if (Actor *v = actor (q)) if (!v->dead) { int n = (int) roll (v, x["hurt"].asStr ()).total; r.tell.push_back (str ("%s perd %d PV.", v->name.c_str (), n)); hurt (*v, n, x["type"].asStr ("physique"), nullptr, r); } }
		if (x["heal"].isStr ()) for (Actor *t : target) if (!t->dead) { int n = (int) roll (t, x["heal"].asStr ()).total; heal (*t, n, r); r.tell.push_back (str ("%s regagne des PV (%d sur %d).", t->name.c_str (), t->hp, t->hpMax)); }
		if (x["level"].isNum ()) for (Actor *t : heroes ()) level (*t, x["level"].asInt (), r);
		if (x["rest"].asBool ()) for (Actor *t : heroes ()) restHero (*t, x["revive"].asBool (), r);
		if (x["dismiss"].isStr ()) for (Actor *q : here ()) if (q->def == x["dismiss"].asStr () && q->kind == "monster") { q->hidden = true; Ev &g = emit (E_REMOVE, q->id); g.extra = x["fx"].asStr (); }
		if (x["wield"].isStr ()) for (Actor *t : target) {	// (son arme de tous les jours, et ce qu'on lui voit en main)
			const Val &i = (*rules)["items"][x["wield"].asStr ()];
			t->weapon = x["wield"].asStr ();
			if (!t->has (t->weapon)) t->items.push_back (t->weapon);
			if (i["held"].isStr ()) { if (t->held.empty ()) t->held.push_back (""); t->held[0] = i["held"].asStr (); emit (E_ANIM, t->id).text = "cheer"; }
		}
		if (x["armor"].isNum ()) for (Actor *t : target) t->armor = std::max (1, t->armor + x["armor"].asInt ());
		if (x["condition"].isStr ()) for (Actor *t : target) if (!t->dead) addCondition (*t, x["condition"].asStr ());
		if (x["anim"].isStr ()) for (Actor *t : target) emit (E_ANIM, t->id).text = x["anim"].asStr ();
		if (x["cure"].isStr ()) for (Actor *t : target) t->conditions.erase (std::remove (t->conditions.begin (), t->conditions.end (), x["cure"].asStr ()), t->conditions.end ());
		if (x["test"].isStr ()) for (Actor *t : std::vector<Actor *> (target)) {	// un test, puis ce qui suit selon l'issue
			std::string id = t->id;
			if (!t->up ()) continue;
			Reply q;
			bool ok = test (*t, x["test"].asStr (), x["dc"].asInt (12), 0, x["why"].asStr (), q);
			r.tell.push_back (str ("%s : %s %s (%s).", t->name.c_str (), x["test"].asStr (), ok ? "réussi" : "raté", x["why"].asStr ("")));
			run (ok ? x["pass"] : x["fail"], actor (id), obj, r, depth + 1);
		}
		if (x["fx"].isStr () && !x["spawn"].isObj () && !x["show"].isStr () && !x["remove"].isStr () && !x["dismiss"].isStr ()) { Ev &g = emit (E_FX); g.text = x["fx"].asStr (), g.at = at (); }
		if (x["sound"].isStr ()) emit (E_SOUND).text = x["sound"].asStr ();
		if (x["light"].isStr ()) light = x["light"].asStr (), emit (E_LIGHT).text = light;
		if (x["say"].isStr ()) { Ev &g = emit (E_SAY, x["by"].asStr ()); g.text = x["say"].asStr (), g.extra = x["emotion"].asStr ("neutral"); }
		if (x["do"].isArr ()) run (x["do"], who, obj, r, depth + 1);
		if (x["goto"].isObj () && turn >= 0) turn = -1, order.clear (), emit (E_COMBAT).a = -1;	// (on quitte le combat)
		if (x["goto"].isObj ()) enter (x["goto"]["area"].asStr (areaId.c_str ()), x["goto"]["scene"].asStr (), r, true);
		if (x["combat"].asBool () && turn < 0) combatStart (r);
		if (x["end"].isStr () && ended.empty ()) { ended = x["end"].asStr (); Ev &g = emit (E_END); g.text = ended, g.extra = x["text"].asStr (); r.tell.push_back ("La partie se termine (" + ended + ") : raconter la fin."); }
	}
}

// --- les déplacements -------------------------------------------------------------------------------------------------

bool World::step (Actor &a, Cell c, Reply &r)	// a vient d'entrer sur la case c
{
	a.at = c;
	std::string id = a.id;
	for (size_t i = 0; i < zones.size (); i++) {
		Zone &z = zones[i];
		const Val &d = *z.def;
		if (z.area != areaId || !z.in (c) || strcmp (d["on"].asStr ("enter"), "enter") || (z.fired && d["once"].asBool (true)) || a.kind != "hero" || (z.known && d["avoidable"].asBool ()) || !when (d["when"], &a)) continue;
		z.fired = true;
		run (d["do"], &a, nullptr, r);
		if (d["stop"].asBool (true) || !actor (id) || !actor (id)->up ()) return false;
	}
	return true;
}

bool World::moveOne (Actor &a, Cell to, int reach, int maxSteps, Reply &r)
{
	std::vector<Cell> p = path (a, to, reach, true);
	if (p.empty ()) return r.fail (a.name + " ne peut pas y aller : le chemin est bouché");
	if (p.size () < 2) return true;
	if ((int) p.size () - 1 > maxSteps) return r.fail (str ("trop loin : %d cases à parcourir, il en reste %d à ce tour", (int) p.size () - 1, std::max (0, maxSteps)));
	std::string id = a.id;
	size_t evAt = ev.size ();
	emit (E_WALK).walks.push_back ({ id, { p[0] } });
	for (size_t i = 1; i < p.size (); i++) {
		ev[evAt].walks[0].path.push_back (p[i]);
		Actor *q = actor (id);
		q->moved++, q->face = (float) atan2 (p[i].x - p[i - 1].x, p[i].y - p[i - 1].y);
		if (!step (*q, p[i], r)) { r.yes ("arrete_en_chemin", true); break; }
	}
	return true;
}

bool World::moveGroup (Actor &lead, Cell to, int reach, const std::string &scene2, Reply &r)
{
	std::vector<Cell> p = path (lead, to, reach, true, scene2);
	if (p.empty ()) return r.fail ("le groupe ne peut pas y aller : le chemin est bouché");
	std::string id = lead.id;
	std::map<std::string, std::vector<Cell>> tracks;
	std::vector<std::string> party;
	for (Actor *h : heroes (true)) party.push_back (h->id);
	size_t evAt = ev.size ();
	emit (E_WALK);
	std::vector<Cell> done { p[0] };
	bool stopped = false;
	for (size_t i = 1; i < p.size () && !stopped; i++) {
		done.push_back (p[i]);
		Actor *q = actor (id);
		q->face = (float) atan2 (p[i].x - p[i - 1].x, p[i].y - p[i - 1].y);
		stopped = !step (*q, p[i], r);
	}
	if (actor (id) == nullptr) return true;	// (un effet a changé de zone)
	Cell end = actor (id)->at;
	if (areaId != actor (id)->area || !(end == done.back ())) return true;
	tracks[id] = done;
	std::string there = area ()->sceneAt (end);
	// les autres suivent et se rangent autour, dans la scène où est le premier
	for (auto &h : party) {
		if (h == id) continue;
		Actor *q = actor (h);
		if (!q || !q->up ()) continue;
		Cell best = q->at; int bd = INT_MAX;
		for (int y = -4; y <= 4; y++) for (int x = -4; x <= 4; x++) {
			Cell c { end.x + x, end.y + y };
			if (!free (c, q) || area ()->sceneAt (c) != there) continue;
			bool trap = false;
			for (auto &z : zones) trap |= z.area == areaId && z.in (c) && !z.fired && (*z.def)["do"].size ();
			if (trap) continue;
			int d = dist (c, end) * 10 + abs (c.x - q->at.x) + abs (c.y - q->at.y) + (dist (c, end) > 1 ? 0 : -2);
			if (d < bd) { std::vector<Cell> t = path (*q, c, 0, true, there); if (!t.empty ()) bd = d, best = c, tracks[h] = t; }
		}
		if (bd < INT_MAX) { q->at = best; auto &t = tracks[h]; if (t.size () > 1) q->face = (float) atan2 (t.back ().x - t[t.size () - 2].x, t.back ().y - t[t.size () - 2].y); }
	}
	for (auto &h : party) if (tracks.count (h) && tracks[h].size () > 1) ev[evAt].walks.push_back ({ h, tracks[h] });
	if (stopped) r.yes ("arrete_en_chemin", true);
	// un héros à terre est porté par les autres
	if (there != sceneId) for (Actor *h : heroes ()) if (!h->up () && !h->dead) for (int k = 1; k < 5; k++) { bool ok = false; for (int y = -k; y <= k && !ok; y++) for (int x = -k; x <= k && !ok; x++) { Cell c { end.x + x, end.y + y }; if (free (c, h) && area ()->sceneAt (c) == there) h->at = c, ok = true, ev[evAt].walks.push_back ({ h->id, { c } }); } if (ok) break; }
	if (there != sceneId) enter (areaId, there, r);
	return true;
}

// --- le combat --------------------------------------------------------------------------------------------------------

void World::combatStart (Reply &r)
{
	std::vector<std::pair<double, std::string>> o;
	int foes = 0;
	vote = Vote ();
	for (Actor *a : here ()) if (a->up () && (a->kind == "hero" || a->side == "foes" || a->side == "heroes")) {
		o.push_back ({ roll (a, expr ("initiative", "1d20 + mod_dex")).total + (a->kind == "hero" ? .5 : 0), a->id });
		foes += a->side == "foes", a->acted = false, a->moved = 0;
	}
	if (!foes) { r.tell.push_back ("Aucun ennemi ici : pas de combat."); return; }
	std::sort (o.begin (), o.end (), [] (auto &a, auto &b) { return a.first > b.first; });
	order.clear ();
	for (auto &q : o) order.push_back (q.second);
	turn = -1, round = 1;
	Ev &e = emit (E_COMBAT);
	e.a = 1, e.list = order;
	std::vector<std::string> n;
	for (auto &i : order) n.push_back (actor (i)->name);
	r.raw ("initiative", ids (n));
	turn = 0;
	Actor *c = current ();
	if (c && c->side != "foes" && c->up ()) { emit (E_TURN, c->id).a = round; r.txt ("au_tour_de", c->name); }
	else { turn = -1; combatNext (r); }
}

void World::combatCheck (Reply &r)
{
	if (turn < 0) return;
	for (Actor *a : here ()) if (a->side == "foes" && a->up ()) return;
	turn = -1, order.clear ();
	emit (E_COMBAT).a = 0;
	r.yes ("combat_termine", true), r.tell.push_back ("Le combat est terminé : plus aucun ennemi debout.");
	for (Actor *h : heroes ()) { if (h->down && !h->dead) heal (*h, 1, r); h->conditions.erase (std::remove_if (h->conditions.begin (), h->conditions.end (), [&] (auto &c) { return !(*rules)["conditions"][c.c_str ()]["lasting"].asBool (); }), h->conditions.end ()); }
	Actor *l = heroes (true).empty () ? nullptr : heroes (true)[0];
	run (area ()->scene (sceneId)["on"]["victory"], l, nullptr, r);
}

// passe au combattant suivant ; les ennemis jouent seuls, jusqu'au prochain héros debout
void World::combatNext (Reply &r)
{
	std::vector<std::string> log;
	std::string sc = sceneId, ar = areaId;
	for (int guard = 0; guard < 64 && !order.empty (); guard++) {
		if (++turn >= (int) order.size ()) turn = 0, round++;
		Actor *a = current ();
		if (!a || a->dead || a->hidden) continue;
		a->acted = false, a->moved = 0;
		if (a->down) {	// le jet contre la mort
			const Val &d = (*rules)["dying"];
			if (a->stable) continue;
			Roll q = roll (a, d["roll"].asStr ("1d20"));
			bool ok = q.total >= d["dc"].asInt (10);
			Ev &e = emit (E_DICE, a->id);
			e.text = "Contre la mort", e.dice = q.dice, e.a = (int) q.total, e.b = d["dc"].asInt (10), e.c = q.first, e.ok = ok;
			if (q.first == 20) { heal (*a, 1, r); log.push_back (a->name + " tire un 20 naturel et se relève avec 1 PV."); }
			else { int &n = ok ? a->saveOk : a->saveKo; n++; log.push_back (str ("%s, à terre, jet contre la mort : %s (%d réussis, %d ratés).", a->name.c_str (), ok ? "réussi" : "raté", a->saveOk, a->saveKo)); }
			if (a->saveOk >= d["successes"].asInt (3)) a->stable = true, log.push_back (a->name + " est stabilisé.");
			if (a->saveKo >= d["failures"].asInt (3)) die (*a, nullptr, r);
			if (!a->up ()) continue;
		}
		if (a->side != "foes") {
			emit (E_TURN, a->id).a = round;
			r.txt ("au_tour_de", a->name), r.num ("joueur", a->player), r.num ("manche", round);
			break;
		}
		emit (E_TURN, a->id).a = round;
		Reply q;
		foeTurn (*a, q);
		for (auto &t : q.tell) log.push_back (t);
		if (turn < 0 || !ended.empty () || sc != sceneId || ar != areaId) break;	// (fini, ou un effet a déplacé le groupe)
		if (heroes (true).empty ()) break;
	}
	if (!log.empty ()) r.raw ("ce_qui_s_est_passe", ids (log));
	if (heroes (true).empty () && ended.empty ()) r.tell.push_back ("Tout le groupe est à terre.");
}

void World::foeTurn (Actor &a, Reply &r)
{
	Actor *t = nullptr; size_t best = SIZE_MAX;
	const Val &w = (*rules)["items"][a.weapon.c_str ()];
	int range = w["range"].asInt (1);
	for (auto &c : a.conditions) if ((*rules)["conditions"][c.c_str ()]["skip"].asBool ()) { r.tell.push_back (a.name + " ne peut pas agir (" + c + ")."); a.conditions.erase (std::find (a.conditions.begin (), a.conditions.end (), c)); return; }
	const Val &d = (*rules)["monsters"][a.def.c_str ()];
	EACH (v, d["turns"]) {	// ce qu'il fait à la place de son attaque, une manche sur « every »
		int every = std::max (1, (*v)["every"].asInt (1));
		if (round % every != (*v)["from"].asInt (0) % every || !when ((*v)["when"], &a)) continue;
		run ((*v)["do"], &a, nullptr, r);
		if ((*v)["instead"].asBool (true)) return;
	}
	std::vector<Cell> way;
	for (Actor *h : here ()) if (h->side == "heroes" && h->up ()) {
		std::vector<Cell> p = path (a, h->at, range + a.big, true);
		if (p.empty () && !a.speed && gap (a, *h) <= range && sight (a.at, h->at)) p.push_back (a.at);
		if (!p.empty () && p.size () < best) best = p.size (), t = h, way = p;
	}
	if (!t) { r.tell.push_back (a.name + (a.speed ? " cherche un passage." : " n'atteint personne.")); return; }
	std::string aid = a.id, tid = t->id;
	if (way.size () > 1) {
		size_t n = std::min (way.size (), (size_t) a.speed + 1);
		while (n > 1 && !free (way[n - 1], &a)) n--;
		way.resize (n);
		if (n > 1) { a.at = way.back (), a.face = (float) atan2 (way[n - 1].x - way[n - 2].x, way[n - 1].y - way[n - 2].y); emit (E_WALK).walks.push_back ({ a.id, way }); }
	}
	if (gap (a, *t) > range || (range > 1 && !sight (a.at, t->at))) { r.tell.push_back (a.name + " s'approche de " + t->name + "."); return; }
	for (int blow = std::max (1, d["attacks"].asInt (1)); blow > 0 && turn >= 0; blow--) {
	if (!actor (aid) || !actor (aid)->up () || !actor (tid) || !actor (tid)->up ()) break;
	Reply q;
	attack (*actor (aid), *actor (tid), "", 0, q);
	std::string dmg;
	bool hit = false;
	for (auto &k : q.f) { if (k.first == "degats") dmg = k.second; if (k.first == "touche") hit = k.second == "true"; }
	Actor *aa = actor (aid), *tt = actor (tid);
	if (aa && tt) r.tell.push_back (aa->name + (hit ? " touche " + tt->name + " (" + dmg + str (" dégâts, il lui reste %d PV).", tt->hp) : " attaque " + tt->name + " et le manque."));
	for (auto &s : q.tell) r.tell.push_back (s);
	}
}

// --- ce que sait le MJ ------------------------------------------------------------------------------------------------

std::string World::mimicOf (const Actor &a) const
{
	auto ar = areas.find (a.area);
	if (ar != areas.end ()) EACH (s, (**ar->second->j)["scenes"]) EACH (d, (*s)["actors"]) if (a.id == (*d)["id"].asStr () && (*d)["mimic"].isStr ()) return (*d)["mimic"].asStr ();
	return (*rules)["monsters"][a.def.c_str ()]["mimic"].asStr (a.mimic.c_str ());
}
std::vector<World::Slot> World::bag (const Actor &a, bool quest) const
{
	std::vector<Slot> o;
	bool hand = false;
	for (auto &i : a.items) {
		if (i == a.weapon && !hand) { hand = true; continue; }
		if ((*rules)["items"][i.c_str ()]["quest"].asBool () != quest) continue;
		auto s = std::find_if (o.begin (), o.end (), [&] (const Slot &q) { return q.id == i; });
		if (s == o.end ()) o.push_back ({ i, 1 }); else s->n++;
	}
	return o;
}
bool World::room (const Actor &a, const std::string &item) const
{
	if (!bagSize () || (*rules)["items"][item.c_str ()]["quest"].asBool ()) return true;
	auto b = bag (a);
	for (auto &s : b) if (s.id == item) return true;
	return (int) b.size () < bagSize ();
}
Actor *World::stow (Actor *h, const std::string &item, Reply &r)
{
	Actor *to = h;
	if (!room (*h, item)) for (Actor *o : heroes (true)) if (to == h && o != h && room (*o, item)) to = o;
	if (to != h) r.tell.push_back ("Le sac de " + h->name + " est plein : c'est " + to->name + " qui prend.");
	else if (!room (*h, item)) r.tell.push_back ("Tous les sacs sont pleins : " + h->name + " déborde. Lui faire utiliser, donner ou jeter quelque chose (jeter_objet).");
	to->items.push_back (item);
	Ev &e = emit (E_GIVE, to->id);
	e.text = itemName (item), e.extra = item;
	return to;
}
std::string World::bags () const
{
	std::string s;
	auto list = [&] (const std::vector<Slot> &b) { std::string l; for (auto &i : b) l += (l.empty () ? "" : ", ") + itemName (i.id) + (i.n > 1 ? str (" ×%d", i.n) : ""); return l; };
	for (auto &a : actors) if (a.kind == "hero") {
		auto b = bag (a);
		std::string l = list (b), q = list (bag (a, true));
		s += (s.empty () ? "" : " ; ") + a.name + " a " + (a.weapon.empty () ? "les mains vides" : "en main " + itemName (a.weapon)) + (l.empty () ? ", rien dans son sac" : ", dans son sac " + l);
		if (bagSize ()) s += str (" (%d cases sur %d)", (int) b.size (), bagSize ());
		if (!q.empty ()) s += ", et pour la quête " + q;
	}
	return s;
}
std::string World::owns (const char *when) const
{
	std::string out, w = when ? when : "";
	bool all = true, any = false;
	for (size_t p = 0; (p = w.find ("has.", p)) != std::string::npos;) {
		p += 4;
		size_t e = p;
		while (e < w.size () && (isalnum ((unsigned char) w[e]) || w[e] == '_')) e++;
		std::string id = w.substr (p, e - p), who;
		for (auto &a : actors) if (a.kind == "hero" && a.has (id)) who += (who.empty () ? "" : " et ") + a.name;
		out += (any ? " ; " : "") + itemName (id) + (who.empty () ? " : personne dans le groupe ne l'a" : " : " + who + " l'a, donc le groupe l'a"), all &= !who.empty (), any = true;
		p = e;
	}
	return !any ? "" : " [Vérifié par le moteur : " + out + "." + (all ? " Ce n'est donc pas un objet qui manque." : "") + "]";
}
std::string World::partyJson () const
{
	std::string s = "[";
	for (auto &a : actors) if (a.kind == "hero") {
		std::vector<std::string> it;
		for (auto &i : a.items) it.push_back (i + " (" + itemName (i) + ")");
		std::string res, sp;
		for (auto &k : a.res) res += (res.empty () ? "" : ",") + quote (k.first) + str (":%d", k.second);
		s += std::string (s.size () > 1 ? "," : "") + str ("{\"joueur\":%d,\"id\":%s,\"nom\":%s,\"role\":%s,\"pv\":\"%d/%d\",\"etat\":%s,\"en_main\":%s,\"objets\":%s", a.player, quote (a.id).c_str (), quote (a.name).c_str (), quote (a.role).c_str (), a.hp, a.hpMax,
			quote (a.dead ? "mort" : a.down ? "à terre" : "debout").c_str (), quote (a.weapon.empty () ? "" : itemName (a.weapon)).c_str (), ids (it).c_str ());
		if (!a.spells.empty ()) s += ",\"sorts\":" + ids (a.spells);
		if (!res.empty ()) s += ",\"reserves\":{" + res + "}";
		if (!a.conditions.empty ()) s += ",\"conditions\":" + ids (a.conditions);
		if (a.area == areaId && !a.dead) { std::string p = beside (a); if (!p.empty ()) s += ",\"pres_de\":" + quote (p); }
		s += "}";
	}
	return s + "]";
}

std::string World::sceneJson (bool full) const
{
	const Area *a = area ();
	if (!a) return "{}";
	Cell o;
	a->origin (sceneId, o);
	const Val &s = a->scene (sceneId);
	World &me = const_cast<World &> (*this);
	std::string out = "{\"id\":" + quote (sceneId) + ",\"nom\":" + quote (s["name"].asStr ()) + ",\"lumiere\":" + quote (light);
	if (full) {
		std::string gm = s["gm"].asStr ();
		EACH (k, (*game)["secrets"]) if (when ((*k)["when"])) gm += std::string (gm.empty () ? "" : " ") + (*k)["text"].asStr ();	// (l'intrigue, à mesure)
		EACH (k, s["secrets"]) if (when ((*k)["when"])) gm += std::string (" ") + (*k)["text"].asStr ();
		if (!gm.empty ()) out += ",\"pour_le_mj\":" + quote (gm);
	}
	static const struct { const char *n; int dx, dy; } DIR[4] = { { "nord", 0, -1 }, { "est", 1, 0 }, { "sud", 0, 1 }, { "ouest", -1, 0 } };
	std::string ex;
	for (auto &d : DIR) {
		std::string n = a->sceneAt ({ o.x + a->sw / 2 + d.dx * a->sw, o.y + a->sh / 2 + d.dy * a->sh });
		if (n.empty ()) continue;
		bool open = false;
		for (int i = 0; i < (d.dx ? a->sh : a->sw) && !open; i++) {
			Cell in = d.dx ? Cell { d.dx > 0 ? o.x + a->sw - 1 : o.x, o.y + i } : Cell { o.x + i, d.dy > 0 ? o.y + a->sh - 1 : o.y };
			auto walk = [&] (Cell c) { if (!a->tiles[(size_t) (c.y * a->w () + c.x)].block) return true; for (auto &q : objects) if (q.area == areaId && q.open && (*q.def)["bridges"].asBool () && c.x >= q.at.x && c.y >= q.at.y && c.x < q.at.x + q.w && c.y < q.at.y + q.h) return true; return false; };
			open = walk (in) && walk ({ in.x + d.dx, in.y + d.dy });
		}
		if (open) ex += (ex.empty () ? "" : ",") + quote (d.n) + ":" + quote (visited.count (areaId + "/" + n) ? a->scene (n)["name"].asStr () : "(pas encore vu)");
	}
	out += ",\"sorties\":{" + ex + "},\"presents\":[";
	bool any = false;
	for (Actor *q : me.here ()) {
		if (q->kind == "hero" && turn < 0) continue;
		out += std::string (any ? "," : "") + "{\"id\":" + quote (q->id) + ",\"nom\":" + quote (q->name) + str (",\"case\":[%d,%d],\"camp\":", q->at.x - o.x, q->at.y - o.y) + quote (q->side == "foes" ? "ennemi" : q->side == "heroes" ? "groupe" : "neutre");
		if (q->kind == "monster") out += str (",\"pv\":\"%d/%d\"", q->hp, q->hpMax);
		if (full && !q->role.empty () && q->kind != "hero") out += ",\"role\":" + quote (q->role);
		if (!q->conditions.empty ()) out += ",\"conditions\":" + ids (q->conditions);
		std::vector<std::string> act;
		EACH (z, (**a->j)["scenes"]) EACH (d, (*z)["actors"]) if (q->id == (*d)["id"].asStr ()) EACH (k, (*d)["on"]) if (strcmp (k->key, "defeat")) act.push_back (k->key);
		if (!act.empty ()) out += ",\"actions\":" + ids (act);
		out += "}", any = true;
	}
	out += "],\"objets\":[", any = false;
	for (auto &q : objects) if (q.area == areaId && !q.gone && !q.hidden && inScene (q.at)) {
		std::vector<std::string> act;
		EACH (k, (*q.def)["on"]) act.push_back (k->key);
		out += std::string (any ? "," : "") + "{\"id\":" + quote (q.id) + ",\"nom\":" + quote (q.name) + (q.open ? ",\"ouvert\":true" : "") + (q.locked ? ",\"verrouille\":true" : "") + (act.empty () ? "" : ",\"actions\":" + ids (act));
		if (full && (*q.def)["gm"].isStr ()) out += ",\"pour_le_mj\":" + quote ((*q.def)["gm"].asStr ());
		out += "}", any = true;
	}
	out += "]";
	std::vector<std::string> dec;
	for (auto &d : decor ()) if (std::find (dec.begin (), dec.end (), d.first) == dec.end ()) dec.push_back (d.first);
	if (!dec.empty ()) out += ",\"decor\":" + ids (dec);
	if (turn >= 0) { Actor *c = me.current (); out += str (",\"combat\":{\"manche\":%d,\"au_tour_de\":%s}", round, quote (c ? c->id : "").c_str ()); }
	return out + "}";
}

std::string World::handOver (const Actor &h)
{
	Actor *c = turn >= 0 ? current () : nullptr;	// (un petit modèle oublie fin_de_tour, et le joueur suivant se ferait refuser)
	return c && c != &h && c->kind == "hero" && c->acted ? call ("fin_de_tour", "{}") : "";
}

std::string World::canDo () const
{
	const Area *a = area ();
	std::string out;
	if (!a) return out;
	auto add = [&] (const std::string &id, const Val &on) {
		std::string l;
		EACH (k, on) if (strcmp (k->key, "defeat") && !(!strcmp (k->key, "parler") && flag ("fait:" + id + ":parler")) && (!k->isObj () || (when ((*k)["when"]) && !((*k)["once"].asBool (true) && flag ("fait:" + id + ":" + fold (k->key)))))) l += (l.empty () ? "" : ", ") + std::string (k->key);
		if (!l.empty ()) out += (out.empty () ? "" : " ; ") + id + " (" + l + ")";
	};
	for (Actor *q : const_cast<World *> (this)->here ()) EACH (z, (**a->j)["scenes"]) EACH (d, (*z)["actors"]) if (q->id == (*d)["id"].asStr () && !q->dead) add (q->id, (*d)["on"]);
	for (auto &q : objects) if (q.area == areaId && !q.gone && !q.hidden && inScene (q.at)) add (q.id, (*q.def)["on"]);
	return out;
}

std::string World::digest () const
{
	std::string s = str ("Temps de jeu : %d min. Lieux vus : ", (int) (played / 60));
	bool f = true;
	for (auto &v : visited) { size_t p = v.find ('/'); auto a = areas.find (v.substr (0, p)); if (a != areas.end ()) s += (f ? "" : ", ") + std::string (a->second->scene (v.substr (p + 1))["name"].asStr ()), f = false; }
	s += ".\nObjectifs :";
	for (auto &q : quests) if (q.shown) s += "\n- " + q.name + (q.done ? " (accompli)" : " (en cours)");
	s += "\nStatistiques :";
	for (auto &a : actors) if (a.kind == "hero") s += str ("\n- joueur %d, %s : a parlé %d fois, %d tests dont %d réussis, %d ennemis vaincus, %d dégâts infligés, %d subis", a.player, a.name.c_str (), a.spoke, a.tests, a.passed, a.kills, a.dealt, a.taken);
	static const char *const T[3][2] = { { "decision", "Décisions importantes" }, { "joueur", "Ce que tu as observé des joueurs" }, { "fait", "Faits à retenir" } };
	for (auto &t : T) {
		std::string l;
		for (auto &n : notes) if (n.type == t[0]) l += str ("\n- [%d] ", n.id) + (n.player ? str ("joueur %d : ", n.player) : "") + n.text;
		if (!l.empty ()) s += std::string ("\n") + t[1] + " :" + l;
	}
	return s;
}

// --- la sauvegarde ----------------------------------------------------------------------------------------------------

bool World::save (const std::string &path) const
{
	json::Writer w (true);
	auto list = [&] (const char *k, const std::vector<std::string> &l) { w.key (k), w.beginArr (true); for (auto &s : l) w.str (s.c_str ()); w.endArr (); };
	auto map = [&] (const char *k, const std::map<std::string, int> &m) { w.key (k), w.beginObj (true); for (auto &s : m) w.key (s.first.c_str ()), w.integer (s.second); w.endObj (); };
	auto text = [&] (const char *k, const std::string &s) { w.key (k), w.str (s.c_str ()); };
	auto num = [&] (const char *k, long long n) { w.key (k), w.integer (n); };
	w.beginObj ();
	num ("format", 1), text ("game", (*game)["id"].asStr ()), text ("area", areaId), text ("scene", sceneId), text ("light", light), text ("ended", ended), num ("played", (long long) played), num ("turn", turn), num ("round", round), list ("order", order);
	w.key ("flags"), w.beginObj (); for (auto &f : flags) w.key (f.first.c_str ()), w.num (f.second); w.endObj ();
	list ("visited", { visited.begin (), visited.end () }), list ("populated", { populated.begin (), populated.end () });
	w.key ("quests"), w.beginArr (); for (auto &q : quests) { w.beginObj (true), text ("id", q.id), num ("shown", q.shown), num ("done", q.done), w.endObj (); } w.endArr ();
	w.key ("notes"), w.beginArr (); for (auto &n : notes) { w.beginObj (true), num ("id", n.id), text ("type", n.type), num ("player", n.player), text ("text", n.text), w.endObj (); } w.endArr ();
	w.key ("actors"), w.beginArr ();
	for (auto &a : actors) {
		w.beginObj ();
		text ("id", a.id), text ("name", a.name), text ("model", a.model), text ("kind", a.kind), text ("side", a.side), text ("area", a.area), text ("weapon", a.weapon), text ("voice", a.voice), text ("mimic", a.mimic), text ("def", a.def), text ("role", a.role);
		w.key ("n"), w.beginArr (true);
		for (int v : { a.player, a.at.x, a.at.y, a.hp, a.hpMax, a.armor, a.level, a.speed, (int) a.hidden, (int) a.dead, (int) a.down, (int) a.stable, a.saveOk, a.saveKo, (int) a.acted, a.moved, a.tests, a.passed, a.kills, a.dealt, a.taken, a.spoke, (int) lroundf (a.face * 1000), a.big, a.stamp }) w.integer (v);
		w.endArr ();
		map ("abil", a.abil), map ("res", a.res), list ("profs", a.profs), list ("items", a.items), list ("spells", a.spells), list ("held", a.held), list ("conditions", a.conditions);
		w.endObj ();
	}
	w.endArr ();
	w.key ("objects"), w.beginArr (); for (auto &o : objects) { w.beginObj (true), text ("id", o.id), text ("area", o.area), num ("open", o.open), num ("locked", o.locked), num ("hidden", o.hidden), num ("gone", o.gone), w.endObj (); } w.endArr ();
	w.key ("zones"), w.beginArr (); for (auto &z : zones) { w.beginObj (true), text ("id", z.id), text ("area", z.area), num ("hidden", z.hidden), num ("fired", z.fired), num ("known", z.known), w.endObj (); } w.endArr ();
	w.endObj ();
	return spit (path, std::string (w.data (), w.size ()));
}

bool World::resume (const std::string &path, std::string &err)
{
	std::string t;
	Json d;
	if (!slurp (path, t)) { err = "pas de sauvegarde"; return false; }
	if (!d.d.parse (t.data (), t.size ()) || (*d)["format"].asInt () != 1) { err = "sauvegarde abîmée ou d'une autre version"; return false; }
	if (strcmp ((*d)["game"].asStr (), (*game)["id"].asStr ())) { err = "cette sauvegarde est celle d'un autre jeu"; return false; }
	World n;
	n.files = files;
	if (!n.load (*files, err)) return false;
	const Val &j = *d;
	for (auto &id : strs (j["populated"])) {
		n.loadArea (id, err, false);
		if (!err.empty ()) return false;
		n.areaId = id, n.populate (*n.areas[id]);
	}
	n.areaId = j["area"].asStr (), n.sceneId = j["scene"].asStr (), n.light = j["light"].asStr (), n.ended = j["ended"].asStr (), n.played = j["played"].asDouble (), n.turn = j["turn"].asInt (-1), n.round = j["round"].asInt (), n.order = strs (j["order"]);
	Cell o;
	if (!n.area () || !n.area ()->origin (n.sceneId, o)) { err = "le jeu a changé : la scène de la sauvegarde n'y est plus"; return false; }
	EACH (f, j["flags"]) n.flags[f->key] = f->asDouble ();
	for (auto &v : strs (j["visited"])) n.visited.insert (v);
	EACH (q, (*n.game)["quests"]) n.quests.push_back ({ q->key, (*q)["name"].asStr (q->key), false, false });
	EACH (s, j["quests"]) for (auto &q : n.quests) if (q.id == (*s)["id"].asStr ()) q.shown = (*s)["shown"].asInt (), q.done = (*s)["done"].asInt ();
	EACH (s, j["notes"]) n.notes.push_back ({ (*s)["id"].asInt (), (*s)["type"].asStr (), (*s)["text"].asStr (), (*s)["player"].asInt () }), n.noteId = std::max (n.noteId, (*s)["id"].asInt ());
	n.actors.clear ();
	EACH (s, j["actors"]) {
		const Val &q = *s, &k = q["n"];
		Actor a;
		a.id = q["id"].asStr (), a.name = q["name"].asStr (), a.model = q["model"].asStr (), a.kind = q["kind"].asStr (), a.side = q["side"].asStr (), a.area = q["area"].asStr (), a.weapon = q["weapon"].asStr (), a.voice = q["voice"].asStr (), a.mimic = q["mimic"].asStr (), a.def = q["def"].asStr (), a.role = q["role"].asStr ();
		int i = 0;
		auto g = [&] { return k[(unsigned) i++].asInt (); };
		a.player = g (), a.at.x = g (), a.at.y = g (), a.hp = g (), a.hpMax = g (), a.armor = g (), a.level = g (), a.speed = g (), a.hidden = g (), a.dead = g (), a.down = g (), a.stable = g (), a.saveOk = g (), a.saveKo = g (), a.acted = g (), a.moved = g (), a.tests = g (), a.passed = g (), a.kills = g (), a.dealt = g (), a.taken = g (), a.spoke = g (), a.face = (float) g () / 1000, a.big = g (), a.stamp = g ();
		EACH (v, q["abil"]) a.abil[v->key] = v->asInt ();
		EACH (v, q["res"]) a.res[v->key] = v->asInt ();
		a.profs = strs (q["profs"]), a.items = strs (q["items"]), a.spells = strs (q["spells"]), a.held = strs (q["held"]), a.conditions = strs (q["conditions"]);
		n.actors.push_back (a);
	}
	EACH (s, j["objects"]) for (auto &q : n.objects) if (q.id == (*s)["id"].asStr () && q.area == (*s)["area"].asStr ()) q.open = (*s)["open"].asInt (), q.locked = (*s)["locked"].asInt (), q.hidden = (*s)["hidden"].asInt (), q.gone = (*s)["gone"].asInt ();
	EACH (s, j["zones"]) for (auto &q : n.zones) if (q.id == (*s)["id"].asStr () && q.area == (*s)["area"].asStr ()) q.hidden = (*s)["hidden"].asInt (), q.fired = (*s)["fired"].asInt (), q.known = (*s)["known"].asInt ();
	if (n.heroes ().empty ()) { err = "sauvegarde sans héros"; return false; }
	// (les documents JSON ne se copient pas : le contenu passe d'un monde à l'autre, le jeu déjà lu reste)
	areas.swap (n.areas), actors.swap (n.actors), objects.swap (n.objects), zones.swap (n.zones), flags.swap (n.flags), visited.swap (n.visited), notes.swap (n.notes), quests.swap (n.quests), order.swap (n.order), populated.swap (n.populated);
	areaId = n.areaId, sceneId = n.sceneId, light = n.light, ended = n.ended, played = n.played, turn = n.turn, round = n.round, noteId = n.noteId;
	ev.clear (), waiting.clear (), called.clear (), vote = Vote (), speaker = speeches = 0, agreed = false;
	for (auto &a : actors) speeches = std::max (speeches, a.stamp);
	show ();
	if (turn >= 0) { Ev &e = emit (E_COMBAT); e.a = 1, e.list = order; if (Actor *c = current ()) emit (E_TURN, c->id).a = round; }
	(void) each0;
	return true;
}

}
