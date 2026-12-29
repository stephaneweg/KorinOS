// tools.cpp -- Grimoire : les outils du MJ. C'est tout ce qu'un LLM peut faire à la partie : chaque appel est vérifié, et un
// appel impossible est refusé avec sa raison (le MJ se corrige) sans rien changer. Un jeu ajoute les siens (game.json, « tools »).
#include "master.h"
#include "mimic.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>

namespace gr {

#define EACH(v, list) for (const Val *v = (list).first (); v; v = v->next)

struct Param { const char *name, *type, *help; bool need; };
struct Tool { const char *name, *help; std::vector<Param> params; bool (*fn) (World &, const Val &, Reply &); };

static std::string list (const Val &o) { std::string s; EACH (v, o) s += std::string (s.empty () ? "" : ", ") + v->key; return s; }
static bool isDir (const std::string &s, int &dx, int &dy)
{
	std::string f = fold (s);
	dx = f == "est" || f == "droite" ? 1 : f == "ouest" || f == "gauche" ? -1 : 0, dy = f == "sud" || f == "bas" ? 1 : f == "nord" || f == "haut" ? -1 : 0;
	return dx || dy;
}

struct Tools {
	// un héros debout, désigné par son numéro, son id ou son nom ; en combat, celui dont c'est le tour
	static Actor *player (World &w, const Val &v, Reply &r, bool act)
	{
		std::string n = v.isStr () ? v.asStr () : v.isNull () ? "" : str ("%d", v.asInt ());
		Actor *a = n.empty () && w.turn >= 0 ? w.current () : w.actor (n);
		if (!a || a->kind != "hero") { r.fail ("joueur inconnu : « " + n + " » (donner son numéro)"); return nullptr; }
		if (!a->up ()) { r.fail (a->name + (a->dead ? " est mort" : " est à terre et ne peut rien faire")); return nullptr; }
		if (act && w.turn >= 0) {
			if (w.current () != a) { r.fail ("ce n'est pas son tour : c'est à " + (w.current () ? w.current ()->name : "?")); return nullptr; }
			if (a->acted) { r.fail (a->name + " a déjà agi à ce tour : appeler fin_de_tour"); return nullptr; }
		}
		return a;
	}
	static int difficulty (World &w, const Val &v)
	{
		if (v.isStr ()) { EACH (d, (*w.rules)["difficulties"]) if (same (d->key, v.asStr ())) return d->asInt (); int n = atoi (v.asStr ()); if (n) return std::max (2, std::min (30, n)); return 12; }
		return std::max (2, std::min (30, v.asInt (12)));
	}
	// l'approche : hors combat il y va seul, les autres restent où ils sont ; en combat le héros marche de ce qui lui reste
	static bool near (World &w, Actor &a, Cell to, int reach, Reply &r)
	{
		if (dist (a.at, to) <= reach && (w.turn < 0 || reach < 2 || w.sight (a.at, to))) return true;	// (en combat, il se place aussi pour voir sa cible)
		if (w.turn >= 0) return w.moveOne (a, to, reach, a.speed - a.moved, r);
		return w.walkTo (a, to, reach, r);
	}
	static bool goes (const Val &v)	// des effets qui emmènent tout le groupe ailleurs
	{
		if (v.isObj () && v["goto"].isObj ()) return true;
		if (v.isObj () || v.isArr ()) EACH (k, v) if (goes (*k)) return true;
		return false;
	}
	// ce qui engage tout le groupe, à l'initiative d'un joueur, se vote d'abord ; -> vrai : le vote est ouvert, ne rien faire
	static bool toVote (World &w, const std::string &what, const char *tool, const std::string &args, Reply &r)
	{
		Actor *by = w.speaker ? w.hero (w.speaker) : nullptr;
		if (w.turn >= 0 || w.agreed || !by || !by->up () || w.heroes (true).size () < 2) return false;
		w.askVote (*by, what, tool, args, r);
		return true;
	}

	static bool state (World &w, const Val &, Reply &r)
	{
		r.raw ("scene", w.sceneJson (true)), r.raw ("groupe", w.partyJson ()), r.txt ("memoire", w.digest ());
		return true;
	}
	static const Val &knows (World &w, const std::string &npc)	// ce qu'il dit quand on lui parle (« on.parler »)
	{
		EACH (s, (**w.area ()->j)["scenes"]) EACH (d, (*s)["actors"]) if (npc == (*d)["id"].asStr ()) return (*d)["on"]["parler"];
		return Val::null ();
	}
	static bool say (World &w, const Val &a, Reply &r)
	{
		std::string t = a["texte"].asStr (), who = a["personnage"].asStr (), id, tail;	// tail : le récit après ses paroles
		if (t.empty ()) return r.fail ("texte vide");
		if (t.size () > 700) return r.fail ("réplique trop longue : 600 caractères au plus");
		if (!who.empty () && !same (who, "mj") && !same (who, "narrateur")) {
			Actor *q = w.actor (who);
			if (!q || q->hidden || !w.inScene (q->at)) return r.fail ("« " + who + " » n'est pas ici");
			if (q->kind == "hero") return r.fail ("ne pas parler à la place d'un joueur");
			if (q->dead) return r.fail (q->name + " est mort");
			id = q->id;
			const Val &k = knows (w, id);	// la première fois, ce qu'il sait vient du jeu, pas du MJ
			if (k.size () && w.turn < 0 && !w.flag ("fait:" + id + ":parler") && w.when (k["when"])) {
				w.flags["fait:" + id + ":parler"] = 1;
				auto l = w.heroes (true);
				w.run (k.isObj () ? k["do"] : k, l.empty () ? nullptr : l[0], nullptr, r);
				if (w.actor (id)) return r.fail ("réplique pas encore dite : lire dans « infos » ce que " + w.actor (id)->name + " a à dire ici, puis rappeler parler avec ses mots à lui, sans tout dire d'un coup");
			}
			Actor *p = w.actor (id);
			if (!p) return true;
			if (const char *m = a["imitation"].asStr (); mimicry (m)) p->mimic = m;
			for (const std::string &n : { p->name, p->id }) if (t.size () > n.size () && same (t.substr (0, n.size ()), n)) { size_t i = t.find_first_not_of (" \t", n.size ()); if (i != std::string::npos && t[i] == ':') { i = t.find_first_not_of (" \t", i + 1); t = i == std::string::npos ? "" : t.substr (i); } }
			if (t.size () > p->name.size () + 2 && same (t.substr (0, p->name.size ()), p->name) && t.find ("«") == std::string::npos) { emitSpeech (w, "", t, "neutral"); return true; }	// (« Magni s'approche » : du récit)
			// « Il s'approche. « Halte ! » » : le récit au narrateur, les guillemets au personnage
			size_t b = t.find ("«"), e = b == std::string::npos ? b : t.find ("»", b);
			if (e != std::string::npos) {
				auto trim = [] (const std::string &q) { size_t i = q.find_first_not_of (" \t\n"), j = q.find_last_not_of (" \t\n"); return i == std::string::npos ? std::string () : q.substr (i, j - i + 1); };
				std::string before = trim (t.substr (0, b)), in = trim (t.substr (b + 2, e - b - 2)), after = trim (t.substr (e + 2));
				size_t nb = in.find_first_not_of ("\xc2\xa0 ");
				if (before.size () > 12 && !speakable (before).empty ()) emitSpeech (w, "", before, "neutral");
				if (nb != std::string::npos && after.size () > 12 && after.find ("«") == std::string::npos) tail = after, after.clear ();
				t = nb == std::string::npos ? before : before.size () > 12 || !tail.empty () ? in + (after.empty () ? "" : " " + after) : t;
			}
			// une phrase qu'il a déjà dite ne se redit pas
			std::string out;
			for (auto &q : sentences (t)) { std::string f; for (char c : fold (q)) if (isalnum ((unsigned char) c)) f += c; if (f.size () > 14 && std::find (w.told.begin (), w.told.end (), f) != w.told.end ()) continue; out += (out.empty () ? "" : " ") + q; }
			if (out.empty ()) return r.fail (p->name + " l'a déjà dit, mot pour mot : dire autre chose, ou rendre la parole");
			t = out;
		}
		emitSpeech (w, id, t, a["emotion"].asStr ("neutral"));
		if (!tail.empty ()) emitSpeech (w, "", tail, "neutral");
		return true;
	}
	static bool move (World &w, const Val &a, Reply &r)
	{
		std::string to = a["vers"].asStr ();
		int dx, dy;
		Actor *me = w.speaker ? w.hero (w.speaker) : nullptr;	// (sans précision : celui qui vient de parler, seul ; une direction : tout le groupe)
		bool all = a["qui"].isStr () && same (a["qui"].asStr (), "groupe"), any = a["qui"].isNull () || (a["qui"].isStr () && !*a["qui"].asStr ());
		bool alone = w.turn < 0 && any && me && me->up () && !isDir (to, dx, dy);
		bool group = w.turn < 0 && !alone && (any || all);
		if (w.turn < 0 && !group && a["qui"].isStr ()) if (Actor *n = w.actor (a["qui"].asStr ())) if (n->kind == "npc") {	// un personnage se déplace dans la scène
			Cell c; int reach = 1;
			if (!target (w, a, to, n, c, reach, r)) return false;
			return w.moveOne (*n, c, reach, 60, r);
		}
		Actor *h;
		if (group) { auto l = w.heroes (true); if (l.empty ()) return r.fail ("plus personne debout"); h = me && me->up () ? me : l[0]; }
		else if (alone) h = me;
		else if (!(h = player (w, a["qui"], r, false))) return false;
		if (w.turn >= 0 && w.current () != h) return r.fail ("ce n'est pas son tour : c'est à " + (w.current () ? w.current ()->name : "?"));
		if (isDir (to, dx, dy)) {
			if (w.turn >= 0) return r.fail ("on ne quitte pas la scène en plein combat");
			return leave (w, *h, dx, dy, to, r);
		}
		Cell c; int reach = 1;
		if (!target (w, a, to, h, c, reach, r)) return false;
		if (w.turn >= 0) { if (!w.moveOne (*h, c, reach, h->speed - h->moved, r)) return false; r.num ("pas_restants", std::max (0, h->speed - h->moved)); return true; }
		return group ? w.moveGroup (*h, c, reach, "", r) : w.walkTo (*h, c, reach, r);
	}
	static bool target (World &w, const Val &a, const std::string &to, const Actor *h, Cell &c, int &reach, Reply &r)
	{
		Cell o;
		w.area ()->origin (w.sceneId, o);
		if (a["case"].isArr () && to.empty ()) { c = { o.x + a["case"][0].asInt (-1), o.y + a["case"][1].asInt (-1) }, reach = 0; if (!w.inScene (c)) return r.fail (str ("case hors de la scène (%d x %d)", w.area ()->sw, w.area ()->sh)); if (!w.free (c, h)) reach = 1; return true; }	// (une case prise : juste à côté)
		if (Actor *t = w.actor (to)) if (!t->hidden && w.inScene (t->at)) { c = t->at, reach += t->big; return true; }
		if (Object *t = w.object (to)) if (!t->hidden && !t->gone && w.inScene (t->at)) { c = t->at; return true; }
		if (!to.empty () && w.decorAt (h, to, c)) return true;
		return r.fail ("destination inconnue : « " + to + " ». Donner l'id d'un personnage ou d'un objet présent, un mot de « decor », une case, ou nord, sud, est, ouest");
	}
	static bool leave (World &w, Actor &h, int dx, int dy, const std::string &way, Reply &r)
	{
		const Area *a = w.area ();
		Cell o;
		a->origin (w.sceneId, o);
		std::string n = a->sceneAt ({ o.x + a->sw / 2 + dx * a->sw, o.y + a->sh / 2 + dy * a->sh });
		if (n.empty ()) return r.fail ("rien dans cette direction");
		const Val &s = a->scene (n);
		if (!w.when (s["when"], &h)) return r.fail (std::string ("passage impossible : ") + s["blocked"].asStr ("le chemin est fermé"));
		Cell best; int bd = 1 << 30;	// deux pas après le bord : tout le groupe tient dans la nouvelle scène
		for (int i = 0; i < (dx ? a->sh : a->sw); i++) for (int depth = 1; depth <= 2; depth++) {
			Cell c = dx ? Cell { dx > 0 ? o.x + a->sw - 1 + depth : o.x - depth, o.y + i } : Cell { o.x + i, dy > 0 ? o.y + a->sh - 1 + depth : o.y - depth };
			if (!w.free (c, &h, true)) continue;
			int d = (int) w.path (h, c, 0, true, n).size ();
			if (d && d - depth * 3 < bd) bd = d - depth * 3, best = c;
		}
		if (bd == 1 << 30) return r.fail ("le chemin est bouché de ce côté");
		if (toVote (w, "partir vers " + std::string (dx > 0 ? "l'est" : dx < 0 ? "l'ouest" : dy > 0 ? "le sud" : "le nord"), "deplacer", "{\"vers\":" + quote (way) + "}", r)) return r.ok;
		return w.moveGroup (h, best, 0, n, r);
	}
	static bool check (World &w, const Val &a, Reply &r)
	{
		Actor *h = player (w, a["joueur"], r, true);
		if (!h) return false;
		int adv = same (a["avantage"].asStr (), "avantage") ? 1 : same (a["avantage"].asStr (), "desavantage") ? -1 : 0;
		w.test (*h, a["competence"].asStr (), difficulty (w, a["difficulte"]), adv, a["raison"].asStr (), r);
		if (r.ok && w.turn >= 0) h->acted = true;
		return r.ok;
	}
	static bool dice (World &w, const Val &a, Reply &r)
	{
		Roll q = eval (a["formule"].asStr (), nullptr);
		if (!q.err.empty () || q.dice.empty ()) return r.fail ("formule illisible, exemple : 2d6+1");
		Ev &e = w.emit (E_DICE);
		e.text = a["raison"].asStr (), e.dice = q.dice, e.a = (int) q.total, e.b = 0;
		r.num ("total", q.total);
		return true;
	}
	static bool interact (World &w, const Val &a, Reply &r)
	{
		Actor *h = player (w, a["joueur"], r, true);
		if (!h) return false;
		std::string id = a["cible"].asStr (), act = a["action"].asStr (), hid = h->id;
		Object *o = w.object (id);
		Actor *n = o ? nullptr : w.actor (id);
		if (o && (o->hidden || o->gone || !w.inScene (o->at))) o = nullptr;
		if (n && (n->hidden || n->kind == "hero" || !w.inScene (n->at))) n = nullptr;
		if (!o && !n) return r.fail ("« " + id + " » n'est pas ici ; voir la liste des objets et des présents (lire_etat)");
		const Val *on = nullptr;
		if (o) on = &(*o->def)["on"];
		else EACH (s, (**w.area ()->j)["scenes"]) EACH (d, (*s)["actors"]) if (n->id == (*d)["id"].asStr ()) on = &(*d)["on"];
		const Val *todo = nullptr;
		if (on) EACH (v, *on) if (same (v->key, act)) todo = v;
		bool open = o && same (act, "ouvrir");
		if (!todo && !open) return r.fail ("action impossible : « " + act + " » ; ici : " + (on && on->size () ? list (*on) : "aucune") + ". Pour le reste, raconter, ou faire un tester.");
		Cell at = o ? o->at : n->at;
		int reach = 1 + (n ? n->big : 0);
		std::string key = o ? o->id : n->id;
		if (!near (w, *h, at, reach, r)) return false;
		h = w.actor (hid), o = w.object (key);
		if (!h || !h->up () || dist (h->at, at) > (o ? std::max (o->w, o->h) : reach)) { r.tell.push_back ("Arrêté avant d'arriver."); return true; }
		w.emit (E_ANIM, hid).text = "interact";
		if (w.turn >= 0) h->acted = true;
		if (open && o->open) return r.fail ("c'est déjà ouvert");
		if (open && o->locked) {
			std::string k = (*o->def)["key"].asStr ();
			bool have = false;
			for (Actor *q : w.heroes ()) have |= !k.empty () && q->has (k);
			if (!have) { w.emit (E_SOUND).text = "locked"; r.f.push_back ({ "verrouille", "true" }); r.tell.push_back ((*o->def)["lockedText"].asStr ("C'est verrouillé.")); if ((*o->def)["pick"].isNum ()) r.tell.push_back (str ("Peut se crocheter : tester, puis action crocheter (difficulté %d).", (*o->def)["pick"].asInt ())); return true; }
			o->locked = false, r.tell.push_back ("La clé tourne dans la serrure.");
		}
		std::string mark = "fait:" + key + ":" + fold (act);
		const Val &t = todo ? *todo : Val::null ();
		if (t.isObj ()) {
			if (!w.when (t["when"], h)) return r.fail (std::string (t["refuse"].asStr ("impossible maintenant")) + w.owns (t["when"].asStr ()));
			for (const char *k : { "words", "without" }) if (t[k].size () && !w.heard.empty ()) {
				bool in = false;
				std::string said = " " + fold (w.heard) + " ";
				for (char &c : said) if (!isalnum ((unsigned char) c)) c = ' ';
				EACH (q, t[k]) in |= said.find (" " + fold (q->asStr ()) + " ") != std::string::npos;
				if (in != (*k == 'w' && k[4] == 's')) return r.fail (in ? "le joueur a donné la bonne réponse : appeler l'action qui convient" : "ce n'est pas la bonne réponse : le joueur n'a pas dit le mot attendu ; appeler l'action qui convient, sans donner la réponse");
			}
			if (t["once"].asBool (true) && w.flag (mark)) { r.tell.push_back (t["again"].asStr ("Déjà fait : il n'y a plus rien de neuf.")); return true; }
		}
		if (goes (t.isObj () ? t["do"] : t)) {
			std::string what = replaceAll (act, "_", " ") + " (" + (o ? o->name : n->name) + ")";
			if (toVote (w, what, "interagir", dumpJson (a), r)) return r.ok;
		}
		bool again = w.flag (mark);
		w.flags[mark] = 1;
		if (open) { o->open = true; Ev &e = w.emit (E_OPEN, key); e.a = 1; }
		if (t.isArr () && again) { EACH (x, t) if ((*x)["tell"].isStr ()) r.tell.push_back ((*x)["tell"].asStr ()); }	// (une simple liste ne redonne rien : elle redit)
		else w.run (t.isObj () ? t["do"] : t, h, o, r);
		if (n && same (act, "parler") && w.actor (key) && w.turn < 0) r.tell.push_back ("Le faire répondre maintenant par l'outil parler (personnage : " + key + ") : il réagit d'abord à ce que le joueur vient de dire, puis donne l'essentiel avec ses mots à lui, sans recopier ces lignes.");
		return true;
	}
	static bool strike (World &w, const Val &a, Reply &r)
	{
		if (w.turn < 0) return r.fail ("pas de combat en cours : appeler commencer_combat d'abord");
		Actor *h = player (w, a["joueur"], r, true);
		if (!h) return false;
		Actor *t = w.actor (a["cible"].asStr ());
		if (!t || t->hidden || t->dead || !w.inScene (t->at)) return r.fail ("cible absente ou déjà vaincue");
		if (t->side != "foes") return r.fail (t->name + " n'est pas un ennemi");
		std::string hid = h->id, tid = t->id, weapon = a["arme"].asStr ();
		const Val &items = (*w.rules)["items"];
		int range = items[h->weapon.c_str ()]["range"].asInt (1);
		for (auto &i : h->items) if (!weapon.empty () && (same (i, weapon) || same (w.itemName (i), weapon))) range = items[i.c_str ()]["range"].asInt (1);
		if (!near (w, *h, t->at, range + t->big, r)) return false;
		h = w.actor (hid), t = w.actor (tid);
		if (!h || !h->up () || !t) return true;
		int adv = same (a["avantage"].asStr (), "avantage") ? 1 : same (a["avantage"].asStr (), "desavantage") ? -1 : 0;
		if (!w.attack (*h, *t, weapon, adv, r)) return false;
		if ((h = w.actor (hid))) h->acted = true;
		return true;
	}
	static bool spell (World &w, const Val &a, Reply &r)
	{
		Actor *h = player (w, a["joueur"], r, true);
		if (!h) return false;
		const Val *s = nullptr; std::string id;
		for (auto &k : h->spells) { const Val &q = (*w.rules)["spells"][k.c_str ()]; if (same (k, a["sort"].asStr ()) || same (q["name"].asStr (), a["sort"].asStr ())) s = &q, id = k; }
		if (!s) { std::string l; for (auto &k : h->spells) l += (l.empty () ? "" : ", ") + k; return r.fail (h->name + " ne connaît pas ce sort ; il connaît : " + (l.empty () ? "aucun" : l)); }
		const Val &x = *s;
		EACH (c, x["cost"]) if (h->res[c->key] < c->asInt ()) return r.fail (std::string ("plus assez de ") + c->key);
		std::string to = x["to"].asStr ("foe");
		Actor *t = to == "self" ? h : w.actor (a["cible"].isStr () ? a["cible"].asStr () : a["cible"].isNum () ? str ("%d", a["cible"].asInt ()) : "");
		if (!t || t->hidden || t->dead || !w.inScene (t->at)) return r.fail ("cible absente");
		if (to == "foe" && t->side != "foes") return r.fail (t->name + " n'est pas un ennemi");
		if (to == "foe" && w.turn < 0) return r.fail ("pas de combat en cours : appeler commencer_combat d'abord");
		if (to == "ally" && t->side == "foes") return r.fail (t->name + " est un ennemi");
		int range = x["range"].asInt (6);
		if (w.turn < 0 && t != h && (gap (*h, *t) > range || !w.sight (h->at, t->at))) { std::string i = h->id, j = t->id; if (!near (w, *h, t->at, range + t->big, r)) return false; h = w.actor (i), t = w.actor (j); if (!h || !h->up () || !t) return true; }
		if (gap (*h, *t) > range || !w.sight (h->at, t->at)) return r.fail (str ("hors de portée ou caché (portée %d cases)", range));
		EACH (c, x["cost"]) h->res[c->key] -= c->asInt ();
		if (w.turn >= 0) h->acted = true;
		std::string hid = h->id, abil = x["ability"].asStr ("int");
		h->face = (float) atan2 (t->at.x - h->at.x, t->at.y - h->at.y);
		std::vector<std::string> hits;
		int rad = x["radius"].asInt (0);
		for (Actor *q : w.here ()) if (q == t || (rad && to == "foe" && q->side == "foes" && gap (*q, *t) <= rad)) hits.push_back (q->id);
		{ Ev &e = w.emit (E_ANIM, hid); e.text = "cast", e.to = t->id, e.extra = x["fx"].asStr ("magic"), e.a = 1; }
		r.txt ("sort", x["name"].asStr (id.c_str ()));
		int dc = (int) w.roll (h, w.expr ("spellDc", "8 + mod + prof"), abil, true).total;
		std::string res;
		for (auto &k : hits) {
			t = w.actor (k), h = w.actor (hid);
			bool full = true;
			if (x["save"].isStr ()) {
				Roll q = w.roll (t, w.expr ("save", "1d20 + mod"), x["save"].asStr ());
				full = q.total < dc;
				Ev &e = w.emit (E_DICE, k);
				e.text = std::string ("Résiste : ") + x["name"].asStr (), e.dice = q.dice, e.a = (int) q.total, e.b = dc, e.c = q.first, e.ok = !full;
			}
			res += (res.empty () ? "" : ",") + quote (t->name + (x["save"].isStr () ? full ? " subit le sort" : " résiste en partie" : ""));
			if (x["damage"].isStr ()) { int n = (int) w.roll (h, x["damage"].asStr (), abil, true).total; w.hurt (*t, full ? n : n / 2, x["type"].asStr ("magie"), h, r); }
			if (x["heal"].isStr ()) w.heal (*t, std::max (1, (int) w.roll (h, x["heal"].asStr (), abil, true).total), r);
			if (full && !t->dead && x["condition"].isStr () && !w.addCondition (*t, x["condition"].asStr ())) r.tell.push_back (t->name + " n'y est pas sensible.");
			w.run (x["do"], t, nullptr, r);
		}
		r.raw ("effet", "[" + res + "]");
		return r.ok;
	}
	static bool use (World &w, const Val &a, Reply &r)
	{
		Actor *h = player (w, a["joueur"], r, true);
		if (!h) return false;
		std::string id;
		for (auto &i : h->items) if (same (i, a["objet"].asStr ()) || same (w.itemName (i), a["objet"].asStr ())) id = i;
		if (id.empty ()) return r.fail (h->name + " n'a pas cet objet");
		const Val &d = (*w.rules)["items"][id.c_str ()];
		if (!d["use"].isArr ()) return r.fail (w.itemName (id) + " ne s'utilise pas seul ; pour une serrure ou un lieu : interagir");
		Actor *t = a["cible"].isNull () ? h : w.actor (a["cible"].isStr () ? a["cible"].asStr () : str ("%d", a["cible"].asInt ()));
		if (!t || !w.inScene (t->at) || t->dead) return r.fail ("cible absente");
		std::string hid = h->id, tid = t->id;
		if (!near (w, *h, t->at, 1, r)) return false;
		if (!(h = w.actor (hid)) || !h->up ()) return true;
		w.emit (E_ANIM, hid).text = "use";
		if (w.turn >= 0) h->acted = true;
		if (d["consume"].asBool (true)) h->items.erase (std::find (h->items.begin (), h->items.end (), id));
		w.run (d["use"], w.actor (tid), nullptr, r);
		return true;
	}
	static bool life (World &w, const Val &a, Reply &r)
	{
		Actor *t = w.actor (a["cible"].isStr () ? a["cible"].asStr () : str ("%d", a["cible"].asInt ()));
		int v = a["valeur"].asInt (), lim = (*w.rules)["gmMaxDamage"].asInt (10);
		if (!t || t->hidden || t->dead) return r.fail ("cible absente");
		if (!v) return r.fail ("valeur nulle");
		if (abs (v) > lim) return r.fail (str ("au plus %d PV d'un coup hors des attaques et des sorts", lim));
		if (v < 0) {	// (un petit modèle « raconte » les coups en retirant des points : ils sont déjà comptés)
			if (w.turn >= 0) return r.fail ("en combat, les outils ont déjà compté tous les dégâts : ne rien retirer, raconter ce qui s'est passé puis rendre la parole");
			if (w.wounded) return r.fail ("une seule blessure par parole de joueur : raconter la suite");
			if (t->hp <= 1) return r.fail ("trop faible pour être blessé hors d'un combat");
			w.wounded = true, v = std::max (v, 1 - t->hp);
		}
		if (v > 0) w.heal (*t, v, r); else w.hurt (*t, -v, a["type"].asStr ("physique"), nullptr, r);
		r.num ("pv", t->hp);
		return r.ok;
	}
	static bool bags (World &w, const Val &a, Reply &r)
	{
		r.raw ("groupe", w.partyJson ());
		r.tell.push_back ("Ce que porte un héros sert à tout le groupe : inutile que ce soit celui qui parle.");
		if (same (a["montrer"].asStr (), "oui")) w.bagsUntil = w.played + 15;
		return true;
	}
	static bool give (World &w, const Val &a, Reply &r)
	{
		Actor *h = player (w, a["joueur"], r, false);
		if (!h) return false;
		std::string id, back;
		EACH (i, (*w.rules)["items"]) if (same (i->key, a["objet"].asStr ()) || same ((*i)["name"].asStr (), a["objet"].asStr ())) id = i->key;
		if (id.empty ()) return r.fail ("cet objet n'existe pas dans ce jeu : ne pas l'inventer");
		if (!a["de"].isNull ()) {
			Actor *f = w.actor (a["de"].isStr () ? a["de"].asStr () : str ("%d", a["de"].asInt ()));
			if (!a["contre"].isNull ()) EACH (i, (*w.rules)["items"]) if (same (i->key, a["contre"].asStr ()) || same ((*i)["name"].asStr (), a["contre"].asStr ())) back = i->key;
			if (f && !back.empty ()) {	// (un petit modèle inverse souvent un échange : une seule lecture est possible, la bonne)
				if (f == h && f->has (id)) { for (Actor *o : w.heroes (true)) if (o != f && o->has (back)) { h = o; break; } }
				else if (f != h && !f->has (id) && h->has (id) && f->has (back)) std::swap (f, h);
			}
			if (!f || !f->has (id)) {
				std::string who;
				for (Actor *o : w.heroes ()) if (o->has (id)) who += (who.empty () ? "" : " et ") + str ("%s (de : %d)", o->name.c_str (), o->player);
				return r.fail ("celui qui donne n'a pas cet objet ; " + (who.empty () ? "personne ne l'a" : "c'est " + who + " qui l'a") + ". joueur : qui reçoit ; de : qui donne");
			}
			if (f == h) return r.fail ("joueur et de sont la même personne. joueur : qui reçoit ; de : qui donne");
			if (id == f->weapon && std::count (f->items.begin (), f->items.end (), id) == 1) return r.fail ("c'est l'arme que " + f->name + " a en main : il la garde");
			if (!a["contre"].isNull ()) {	// (un échange : les deux sacs peuvent être pleins)
				if (back.empty () || !h->has (back)) return r.fail (h->name + " n'a pas cet objet à échanger");
				if (back == h->weapon && std::count (h->items.begin (), h->items.end (), back) == 1) return r.fail ("c'est l'arme que " + h->name + " a en main : il la garde");
			}
			auto hi = h->items, fi = f->items;
			f->items.erase (std::find (f->items.begin (), f->items.end (), id));
			if (!back.empty ()) h->items.erase (std::find (h->items.begin (), h->items.end (), back));
			if (!w.room (*h, id) || (!back.empty () && !w.room (*f, back))) {
				h->items = hi, f->items = fi;
				return r.fail (std::string ("le sac de ") + (w.room (*h, id) ? f->name : h->name) + " est plein : proposer un échange (contre), ou de jeter quelque chose");
			}
			if (!back.empty ()) f->items.push_back (back), r.tell.push_back (h->name + " donne en échange : " + w.itemName (back) + ".");
		} else if (!(*w.rules)["items"][id.c_str ()]["gm"].asBool ()) return r.fail (w.itemName (id) + " se trouve dans le décor (interagir) : le MJ ne le donne pas de lui-même");
		else if (!w.room (*h, id)) return r.fail ("le sac de " + h->name + " est plein : le donner à un autre, ou lui faire jeter ou utiliser quelque chose d'abord");
		h->items.push_back (id);
		Ev &e = w.emit (E_GIVE, h->id);
		e.text = w.itemName (id), e.extra = id;
		return true;
	}
	static bool drop (World &w, const Val &a, Reply &r)
	{
		Actor *h = player (w, a["joueur"], r, false);
		if (!h) return false;
		std::string id;
		for (auto &i : h->items) if (same (i, a["objet"].asStr ()) || same (w.itemName (i), a["objet"].asStr ())) id = i;
		if (id.empty ()) return r.fail (h->name + " n'a pas cet objet");
		if ((*w.rules)["items"][id.c_str ()]["quest"].asBool ()) return r.fail (w.itemName (id) + " sert à la quête, et ne prend pas de place : le garder");
		if (id == h->weapon && std::count (h->items.begin (), h->items.end (), id) == 1) return r.fail ("c'est l'arme qu'il a en main : il la garde");
		h->items.erase (std::find (h->items.begin (), h->items.end (), id));
		r.tell.push_back (h->name + " laisse derrière lui : " + w.itemName (id) + ".");
		return true;
	}
	static bool fight (World &w, const Val &a, Reply &r)
	{
		if (w.turn >= 0) return r.fail ("le combat est déjà commencé");
		EACH (e, a["ennemis"]) if (Actor *n = w.actor (e->asStr ())) if (n->kind != "hero" && !n->hidden && w.inScene (n->at)) n->side = "foes";
		w.combatStart (r);
		return w.turn >= 0 ? true : r.fail ("aucun ennemi ici : donner dans « ennemis » les id de présents devenus hostiles");
	}
	static bool next (World &w, const Val &, Reply &r)
	{
		if (w.turn < 0) return r.fail ("pas de combat en cours");
		w.combatNext (r);
		return true;
	}
	static bool effect (World &w, const Val &a, Reply &r)
	{
		std::string n = a["nom"].asStr ();
		bool known = false;
		EACH (f, (*w.game)["effects"]) known |= same (f->key, n), n = same (f->key, n) ? f->key : n;
		if (!known) return r.fail ("effet inconnu ; possibles : " + list ((*w.game)["effects"]));
		Cell c = w.heroes ().empty () ? Cell () : w.heroes ()[0]->at;
		std::string to = a["cible"].asStr ();
		if (!to.empty ()) { if (Actor *t = w.actor (to)) c = t->at; else if (Object *o = w.object (to)) c = o->at; else return r.fail ("cible absente"); }
		Ev &e = w.emit (E_FX);
		e.text = n, e.at = c;
		return true;
	}
	static bool choices (World &w, const Val &a, Reply &r)
	{
		std::vector<std::string> l;
		EACH (c, a["choix"]) if (c->isStr () && c->slen_) l.push_back (c->asStr ());
		if (l.size () < 2 || l.size () > 4) return r.fail ("de deux à quatre choix");
		for (auto &s : l) if (s.size () > 90) return r.fail ("choix trop long : 80 caractères au plus");
		Ev &e = w.emit (E_CHOICES);
		e.list = l;
		if (!a["joueur"].isNull ()) if (Actor *h = w.actor (a["joueur"].isStr () ? a["joueur"].asStr () : str ("%d", a["joueur"].asInt ()))) e.who = h->id;
		return true;
	}
	static bool wait (World &w, const Val &a, Reply &r)
	{
		if (w.turn >= 0 && w.current () && w.current ()->acted) return r.fail (w.current ()->name + " a fini d'agir : appeler fin_de_tour, raconter ce que font les ennemis, puis rendre la parole");
		std::string who;
		if (w.turn >= 0 && w.current ()) who = w.current ()->id;
		else if (!a["joueur"].isNull ()) {
			std::string n = a["joueur"].isStr () ? a["joueur"].asStr () : str ("%d", a["joueur"].asInt ());
			Actor *h = same (n, "tous") || n == "0" ? nullptr : w.actor (n);
			if (h && h->kind == "hero" && h->player != w.speaker) who = h->id;
		}
		if (w.vote.open && !w.voters ().empty ()) who.clear (), r.txt ("la_parole_est_a", w.voters ()[0]->name);
		w.waiting = who, w.endsTurn = true;
		return true;
	}
	static bool propose (World &w, const Val &a, Reply &r)
	{
		Actor *h = player (w, a["joueur"], r, false);
		if (!h) return false;
		std::string t = a["proposition"].asStr (), way = a["vers"].asStr ();
		if (way.empty ()) way = World::way (t);	// (« partir vers l'est » : le moteur saura le faire)
		if (t.empty () || t.size () > 140) return r.fail ("proposition : quelques mots, 120 caractères au plus");
		if (w.agreed) return r.fail ("le groupe vient de dire oui : agir");
		int dx, dy;
		if (!way.empty () && isDir (way, dx, dy)) { w.speaker = h->player; if (leave (w, *h, dx, dy, way, r) || a["vers"].isStr ()) return r.ok; r.ok = true, r.err.clear (); }
		return w.askVote (*h, t, "", "", r);
	}
	static bool ballot (World &w, const Val &a, Reply &r)
	{
		std::string v = fold (a["voix"].asStr ());
		if (v == "retirer") { if (!w.vote.open) return r.fail ("aucun vote en cours"); w.vote = Vote (); r.tell.push_back ("La proposition est retirée, rien ne se fait."); return true; }
		if (v != "oui" && v != "non" && v != "abstention") return r.fail ("voix : oui, non, abstention, ou retirer");
		if (w.vote.open && w.speaker && w.speaker != w.vote.by) if (Actor *h = w.actor (a["joueur"].isStr () ? a["joueur"].asStr () : str ("%d", a["joueur"].asInt ()))) if (h->player != w.speaker) return r.fail ("ne pas voter à la place d'un joueur : " + h->name + " n'a pas parlé, c'est " + w.hero (w.speaker)->name + " qui vient de le faire");
		Actor *h = player (w, a["joueur"], r, false);
		if (!h) return false;
		if (w.speaker == w.vote.by && w.vote.open) return r.fail ("personne n'a encore répondu : attendre_joueur, chacun votera de sa voix");
		return w.cast (h->player, v == "oui" ? 1 : v == "non" ? -1 : 0, w.heard, r);
	}
	static bool note (World &w, const Val &a, Reply &r)
	{
		std::string t = fold (a["type"].asStr ()), x = a["texte"].asStr ();
		if (t != "decision" && t != "joueur" && t != "fait") return r.fail ("type : decision, joueur ou fait");
		if (x.empty () || x.size () > 260) return r.fail ("une phrase, 240 caractères au plus");
		int p = a["joueur"].isStr () ? atoi (a["joueur"].asStr ()) : a["joueur"].asInt ();
		if (t == "joueur" && !w.hero (p)) return r.fail ("donner le numéro du joueur observé");
		std::vector<int> old;
		EACH (i, a["remplace"]) old.push_back (i->asInt ());
		size_t gone = 0;
		for (auto &n : w.notes) gone += std::find (old.begin (), old.end (), n.id) != old.end ();
		if (w.notes.size () - gone >= 40) return r.fail ("mémoire pleine (40 notes) : fondre d'anciennes notes en une seule, en donnant leurs numéros dans « remplace »");
		w.notes.erase (std::remove_if (w.notes.begin (), w.notes.end (), [&] (const Note &n) { return std::find (old.begin (), old.end (), n.id) != old.end (); }), w.notes.end ());
		Note n;
		n.id = ++w.noteId, n.type = t, n.text = x, n.player = w.hero (p) ? p : 0;
		w.notes.push_back (n);
		r.num ("note", n.id);
		return true;
	}
	static bool finish (World &w, const Val &a, Reply &r)
	{
		if (!w.ended.empty ()) return r.fail ("la partie est déjà terminée");
		std::string i = a["issue"].asStr ();
		const Val &e = (*w.game)["endings"][i.c_str ()];
		if (!e.isObj ()) return r.fail ("issue inconnue ; possibles : " + list ((*w.game)["endings"]));
		if (!w.when (e["when"])) return r.fail ("cette fin n'est pas encore possible : la quête continue");
		w.ended = i;
		Ev &v = w.emit (E_END);
		v.text = i, v.extra = e["text"].asStr ();
		w.endsTurn = true;
		return true;
	}
};

static const std::vector<Tool> &table ()
{
	static const std::vector<Tool> T = {
		{ "lire_etat", "Relit l'état complet : scène, objets, présents, groupe, mémoire. À appeler en cas de doute.", {}, Tools::state },
		{ "parler", "Fait dire une réplique à un personnage présent, avec sa voix. La narration, elle, s'écrit directement en texte : elle est lue à voix haute.",
			{ { "texte", "string", "La réplique, sans guillemets ni didascalie", true }, { "personnage", "string", "L'id du personnage présent (ou « narrateur » pour le récit)", true }, { "emotion", "neutral|happy|sad|excited|curious|angry", "Le ton", false },
			  { "imitation", "grave|rauque|aigu|enfant|jeune|femme|douce|vieille|vieux|caverneux|géant|pierre", "Ta façon de l'imiter, d'après ce qu'il est ; elle lui reste. Le jeu l'a prévue pour ses personnages importants : ne sert que pour les autres", false } }, Tools::say },
		{ "deplacer", "Déplace un héros dans la scène : lui seul bouge, les autres restent où ils sont. À appeler dès qu'un joueur s'approche de quelque chose, se place, se cache ou s'éloigne. Vers nord, sud, est ou ouest : tout le groupe passe dans la scène voisine (le moteur fait voter les autres d'abord).",
			{ { "vers", "string", "nord, sud, est, ouest, l'id d'un objet ou d'un présent, ou un mot de « decor »", false }, { "case", "case", "[colonne, ligne] dans la scène, à la place de « vers »", false }, { "qui", "string", "Le numéro du joueur qui bouge (par défaut celui qui vient de parler), l'id d'un personnage, ou « groupe » si tous y vont ensemble", false } }, Tools::move },
		{ "tester", "Le moteur lance les dés pour une action incertaine d'un joueur et donne l'issue. À appeler avant de raconter le résultat. Jamais pour ce qui est évident.",
			{ { "joueur", "integer", "Numéro du joueur", true }, { "competence", "string", "Compétence ou caractéristique", true }, { "difficulte", "string", "Un des niveaux des règles, ou un nombre", true }, { "raison", "string", "Ce qui est tenté, en quelques mots, montré à l'écran", true }, { "avantage", "aucun|avantage|desavantage", "Selon la situation", false } }, Tools::check },
		{ "lancer_des", "Lance des dés sans joueur ni enjeu précis (météo, hasard).", { { "formule", "string", "Par exemple 2d6+1", true }, { "raison", "string", "Pourquoi", true } }, Tools::dice },
		{ "interagir", "Un joueur agit sur un objet ou un personnage présent, avec une des actions listées pour lui. Le moteur approche ce joueur, seul, et applique ce que prévoit le scénario.",
			{ { "joueur", "integer", "Numéro du joueur", true }, { "cible", "string", "L'id de l'objet ou du personnage", true }, { "action", "string", "Une des « actions » de la cible, ou ouvrir", true } }, Tools::interact },
		{ "commencer_combat", "Commence un combat : le moteur tire l'initiative et fait jouer les ennemis seuls.", { { "ennemis", "list", "Les id de présents neutres devenus hostiles", false } }, Tools::fight },
		{ "attaquer", "En combat, le héros dont c'est le tour attaque un ennemi (il s'approche s'il le peut).",
			{ { "joueur", "integer", "Numéro du joueur", true }, { "cible", "string", "L'id de l'ennemi", true }, { "arme", "string", "Une de ses armes, sinon l'habituelle", false }, { "avantage", "aucun|avantage|desavantage", "Selon la situation ou l'idée du joueur", false } }, Tools::strike },
		{ "lancer_sort", "Un joueur lance un des sorts qu'il connaît.", { { "joueur", "integer", "Numéro du joueur", true }, { "sort", "string", "Le sort", true }, { "cible", "string", "L'id de la cible", false } }, Tools::spell },
		{ "utiliser_objet", "Un joueur utilise un objet de son sac (potion…).", { { "joueur", "integer", "Numéro du joueur", true }, { "objet", "string", "L'objet", true }, { "cible", "string", "Un autre joueur, sinon lui-même", false } }, Tools::use },
		{ "fin_de_tour", "En combat, termine le tour du héros. Les ennemis jouent, puis le résultat dit ce qui s'est passé et à qui de jouer.", {}, Tools::next },
		{ "modifier_pv", "Hors combat seulement pour blesser (valeur négative) : une chute, une brûlure. Ou soigne : un repas… Jamais pour les coups d'un combat, déjà comptés", { { "cible", "string", "Numéro du joueur ou id", true }, { "valeur", "integer", "Points de vie, signés", true }, { "raison", "string", "Pourquoi", true } }, Tools::life },
		{ "inventaire", "Ce que chaque héros a en main et dans son sac, d'après le moteur. À appeler avant de dire que quelqu'un a, ou n'a pas, un objet, si le moindre doute existe ; et quand un joueur demande ce qu'il porte.",
			{ { "montrer", "non|oui", "oui : l'affiche aussi sur la table, quand un joueur le demande", false } }, Tools::bags },
		{ "donner_objet", "Donne un objet existant du jeu à un joueur, ou d'un joueur à un autre.", { { "joueur", "integer", "Qui reçoit", true }, { "objet", "string", "L'objet", true }, { "de", "string", "Le joueur qui le donne", false }, { "contre", "string", "Un échange : l'objet que celui qui reçoit donne en retour", false } }, Tools::give },
		{ "jeter_objet", "Un joueur se débarrasse d'un objet de son sac, pour faire de la place. L'objet est perdu : seulement si le joueur l'a dit.", { { "joueur", "integer", "Numéro du joueur", true }, { "objet", "string", "L'objet", true } }, Tools::drop },
		{ "effet", "Montre un effet visuel et sonore.", { { "nom", "string", "Un effet du jeu", true }, { "cible", "string", "Un id présent", false } }, Tools::effect },
		{ "proposer_choix", "Affiche deux à quatre pistes sur la table. Les joueurs restent libres de faire autre chose.", { { "choix", "list", "Les pistes, courtes", true }, { "joueur", "integer", "À qui elles s'adressent", false } }, Tools::choices },
		{ "proposer_vote", "Un joueur propose quelque chose qui engage tout le groupe (partir, négocier, attaquer par surprise, se séparer d'un objet, suivre un plan) : les autres votent, à tour de rôle ; sa voix compte déjà pour un oui. Pas pour ce qu'un joueur fait seul.",
			{ { "joueur", "integer", "Le numéro de celui qui propose", true }, { "proposition", "string", "Ce qu'il propose, à l'infinitif, en quelques mots", true }, { "vers", "string", "Si c'est partir dans une direction : nord, sud, est ou ouest", false } }, Tools::propose },
		{ "voter", "Pendant un vote, la voix du joueur qui vient de parler, quand il s'est prononcé.", { { "joueur", "integer", "Son numéro", true }, { "voix", "oui|non|abstention|retirer", "Sa réponse ; retirer : l'auteur renonce à sa proposition", true } }, Tools::ballot },
		{ "noter", "Ta mémoire à long terme : une décision importante, ce que tu observes du comportement d'un joueur, un fait à retenir. Tu oublies tout le reste après cinq minutes.",
			{ { "type", "decision|joueur|fait", "La sorte de note", true }, { "texte", "string", "Une phrase", true }, { "joueur", "integer", "Le joueur observé", false }, { "remplace", "ints", "Numéros des notes que celle-ci remplace", false } }, Tools::note },
		{ "terminer", "Termine l'aventure, quand sa fin est atteinte.", { { "issue", "string", "Une des fins du jeu", true } }, Tools::finish },
		{ "attendre_joueur", "Rend la parole aux joueurs : le micro ne s'ouvre qu'après. À appeler à la fin de chacun de tes tours, après la narration.", { { "joueur", "integer", "Le joueur à qui tu t'adresses, 0 : le moteur donne la parole au suivant", false } }, Tools::wait },
	};
	return T;
}

static std::string schema (const std::vector<Param> &ps)
{
	std::string s = "{\"type\":\"object\",\"properties\":{", need;
	bool any = false;
	for (auto &p : ps) {
		std::string t = p.type, k;
		if (t == "case") k = "\"type\":\"array\",\"items\":{\"type\":\"integer\"},\"minItems\":2,\"maxItems\":2";
		else if (t == "list") k = "\"type\":\"array\",\"items\":{\"type\":\"string\"}";
		else if (t == "ints") k = "\"type\":\"array\",\"items\":{\"type\":\"integer\"}";
		else if (t.find ('|') != std::string::npos) k = "\"type\":\"string\",\"enum\":[\"" + replaceAll (t, "|", "\",\"") + "\"]";
		else k = "\"type\":\"" + t + "\"";
		s += (any ? "," : "") + quote (p.name) + ":{" + k + ",\"description\":" + quote (p.help) + "}", any = true;
		if (p.need) need += (need.empty () ? "" : ",") + quote (p.name);
	}
	return s + "},\"required\":[" + need + "]}";
}

std::string World::toolsJson (const char *style) const
{
	bool claude = !strcmp (style, "anthropic"), mcp = !strcmp (style, "mcp");
	std::string s = "[";
	auto add = [&] (const std::string &n, const std::string &h, const std::string &p) {
		s += s.size () > 1 ? "," : "";
		if (claude || mcp) s += "{\"name\":" + quote (n) + ",\"description\":" + quote (h) + (mcp ? ",\"inputSchema\":" : ",\"input_schema\":") + p + "}";
		else s += "{\"type\":\"function\",\"function\":{\"name\":" + quote (n) + ",\"description\":" + quote (h) + ",\"parameters\":" + p + "}}";
	};
	for (auto &t : table ()) add (t.name, t.help, schema (t.params));
	EACH (t, (*game)["tools"]) {	// les outils du jeu
		std::vector<Param> ps;
		EACH (p, (*t)["params"]) ps.push_back ({ p->key, (*p)["type"].asStr ("string"), (*p)["help"].asStr (), (*p)["required"].asBool () });
		add (t->key, (*t)["help"].asStr (), schema (ps));
	}
	return s + "]";
}

std::string World::call (const std::string &name, const std::string &args)
{
	Reply r;
	endsTurn = false;
	json::Doc d;
	std::string a = args.empty () ? "{}" : args;
	if (!d.parse (a.data (), a.size (), json::TOLERANT) || !d.root ().isObj ()) r.fail ("arguments illisibles : un objet JSON est attendu");
	else if (!ended.empty () && name != "parler" && name != "attendre_joueur" && name != "lire_etat" && name != "effet" && name != "noter") r.fail ("la partie est terminée : conclure, puis attendre_joueur");
	else {
		const Val &v = d.root ();
		bool found = false;
		for (auto &t : table ()) if (name == t.name) {
			found = true;
			for (auto &p : t.params) if (p.need && v[p.name].isNull ()) { r.fail (std::string ("argument manquant : ") + p.name); break; }
			if (r.ok) t.fn (*this, v, r);
		}
		if (!found) EACH (t, (*game)["tools"]) if (name == t->key) {
			found = true;
			Actor *who = v["joueur"].isNull () ? (heroes (true).empty () ? nullptr : heroes (true)[0]) : actor (v["joueur"].isStr () ? v["joueur"].asStr () : str ("%d", v["joueur"].asInt ()));
			if (!when ((*t)["when"], who)) r.fail (std::string ((*t)["refuse"].asStr ("impossible maintenant")) + owns ((*t)["when"].asStr ()));
			else run ((*t)["do"], who, nullptr, r);
		}
		if (!found) r.fail ("outil inconnu : " + name);
	}
	combatCheck (r);
	return r.json ();
}

}
