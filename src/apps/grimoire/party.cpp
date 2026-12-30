// party.cpp -- Grimoire : la vie du groupe autour de la table (world.h). À qui passe la parole, les votes, et la place de chacun
// dans la scène. Le MJ propose, le moteur tient le compte : un petit modèle s'adresse toujours au même et oublie qui a dit oui.
#include "world.h"
#include "master.h"
#include <limits.h>
#include <math.h>
#include <string.h>
#include <algorithm>

namespace gr {

#define EACH(v, list) for (const Val *v = (list).first (); v; v = v->next)

static std::string plain (const std::string &t)	// « D'accord, on y va ! » -> « d accord on y va », entouré d'espaces
{
	std::string o = " ";
	for (char c : fold (t)) if (isalnum ((unsigned char) c)) o += c; else if (o.back () != ' ') o += ' ';
	return o.back () == ' ' ? o : o + " ";
}

// --- le tour de table -------------------------------------------------------------------------------------------------

void World::spoken (Actor &h) { h.stamp = ++speeches; }

// celui qui attend la parole depuis le plus longtemps ; à égalité, le suivant autour de la table
Actor *World::nextUp ()
{
	std::vector<Actor *> l = heroes (true);
	Actor *best = nullptr; int bk = 0;
	for (Actor *h : l) {
		int k = h->player > speaker ? h->player : h->player + 1000;
		if (l.size () > 1 && h->player == speaker) continue;
		if (!best || h->stamp < best->stamp || (h->stamp == best->stamp && k < bk)) best = h, bk = k;
	}
	return best;
}

// à qui est la parole, le tour du MJ fini : le héros dont c'est le tour, celui qui doit voter, celui que le MJ vient
// d'interroger, sinon chacun à tour de rôle. Jamais deux fois de suite le même.
int World::whoseTurn ()
{
	if (turn >= 0) { Actor *c = current (); return c ? c->player : 0; }
	if (vote.open) { auto l = voters (); if (!l.empty ()) return l[0]->player; }
	Actor *n = nextUp ();
	if (!n) return 0;
	if (speeches - n->stamp >= 2 * (int) heroes (true).size ()) return n->player;	// (oublié depuis deux tours de table)
	for (const std::string &id : { called, waiting }) if (Actor *a = id.empty () ? nullptr : actor (id)) if (a->kind == "hero" && a->up () && a->player != speaker) return a->player;
	return n->player;
}

// ce que le MJ doit avoir sous les yeux à chaque parole : où est chacun, le vote, à qui s'adresser ensuite
std::string World::hint ()
{
	std::vector<Actor *> l = heroes (true);
	if (turn >= 0 || l.size () < 2) return "";
	std::string s, pl;
	for (Actor *h : l) { std::string p = beside (*h); if (!p.empty ()) pl += (pl.empty () ? "" : ", ") + h->name + " près de " + p; }
	if (!pl.empty ()) s += "\n[Places : " + pl + ".]";
	if (vote.open) {
		std::string who;
		for (Actor *v : voters ()) who += (who.empty () ? "" : ", ") + v->name;
		if (speaker == vote.by) return s + "\n[VOTE ouvert : dis en une phrase ce que propose " + actor (str ("%d", vote.by))->name + " (« " + vote.what + " »), puis demande à " + voters ()[0]->name + " si c'est d'accord. Ne fais rien de la proposition, n'en raconte pas la suite, et ne vote pas : chacun répondra de sa voix.]";
		return s + "\n[VOTE en cours : " + actor (str ("%d", vote.by))->name + " propose « " + vote.what + " ». On attend l'avis de : " + who + ". Si ce joueur se prononce, appeler voter ; s'il hésite ou pose une question, réponds-lui en une phrase, avec ce que les personnages savent et sans répéter sa question, puis redemande-lui son avis. Ne fais rien de la proposition avant la fin du vote.]";
	}
	if (Actor *n = nextUp ()) s += "\n[Ensuite, la parole passe à " + n->name + str (" (joueur %d)", n->player) + ". Ta dernière phrase est une question précise posée à " + n->name + ", pas à celui qui vient de parler.]";
	return s;
}

// --- le vote ----------------------------------------------------------------------------------------------------------

std::vector<Actor *> World::voters ()	// ceux qu'on attend encore, à partir de celui qui suit l'auteur
{
	std::vector<Actor *> l;
	for (Actor *h : heroes (true)) if (h->player != vote.by && !vote.votes.count (h->player)) l.push_back (h);
	std::sort (l.begin (), l.end (), [&] (Actor *a, Actor *b) { auto k = [&] (Actor *h) { return h->player > vote.by ? h->player : h->player + 1000; }; return k (a) < k (b); });
	return l;
}

bool World::askVote (Actor &by, const std::string &what, const std::string &tool, const std::string &args, Reply &r)
{
	if (turn >= 0) return r.fail ("pas de vote en plein combat : chacun joue son tour");
	if (vote.open) return r.fail ("un vote est déjà en cours : « " + vote.what + " »");
	if (heroes (true).size () < 2) return r.fail (by.name + " est seul : pas de vote, agir");
	vote = Vote ();
	vote.open = true, vote.by = by.player, vote.what = what, vote.tool = tool, vote.args = args, vote.heard = heard;
	std::string who;
	for (Actor *h : voters ()) who += (who.empty () ? "" : ", ") + h->name;
	r.txt ("vote_ouvert", what), r.txt ("propose_par", by.name);
	r.tell.push_back ("Rien n'est encore fait : les autres votent d'abord (" + by.name + " compte déjà pour un oui). Dis en une ou deux phrases ce que " + by.name + " propose, demande son avis à " + voters ()[0]->name + ", puis attendre_joueur. Ils voteront à tour de rôle : " + who + ".");
	return true;
}

// 1 : oui, -1 : non, 0 : ce n'est pas clair (au MJ de comprendre)
int World::ballot (const std::string &text)
{
	std::string t = plain (text);
	int no = 0, yes = 0;
	auto take = [&] (std::initializer_list<const char *> l, int &n) { for (auto w : l) for (size_t p; (p = t.find (std::string (" ") + w + " ")) != std::string::npos;) t.replace (p, strlen (w) + 2, " | "), n++; };
	take ({ "pas d accord", "pas du tout d accord", "pas question", "pas pour", "pas partant", "pas partante", "pas chaud", "pas chaude", "pas contre l idee", "surtout pas", "vraiment pas", "certainement pas", "je ne veux pas", "je veux pas", "je prefere pas", "je ne prefere pas", "je suis contre", "vote contre" }, no);
	if (plain (text).find (" pas contre ") != std::string::npos) return 1;
	take ({ "non", "nan", "nope", "jamais", "je refuse", "contre" }, no);
	take ({ "oui", "ouais", "ouaip", "ok", "okay", "d accord", "daccord", "pour", "je suis pour", "partant", "partante", "volontiers", "bien sur", "evidemment", "carrement", "absolument", "allons y", "on y va", "je vote pour", "je te suis", "je vous suis", "je le suis", "je la suis", "moi aussi", "ca marche", "ca me va", "bonne idee", "banco", "vas y", "go", "en route", "avec plaisir" }, yes);
	return no && !yes ? -1 : yes && !no ? 1 : 0;
}

// une voix (1, -1, 0 : s'abstient) ; la dernière clôt le vote, et le moteur fait aussitôt ce qui est décidé
bool World::cast (int player, int voice, const std::string &words, Reply &r)
{
	Actor *h = hero (player);
	if (!vote.open) return r.fail ("aucun vote en cours : proposer_vote d'abord");
	if (!h || !h->up ()) return r.fail ("joueur inconnu ou à terre");
	if (player == vote.by) return r.fail (h->name + " est l'auteur de la proposition : sa voix compte déjà pour un oui");
	vote.votes[player] = voice;
	if (words.size () > 14) vote.words += (vote.words.empty () ? "" : " ") + h->name + " a dit : « " + words + " »";
	auto left = voters ();
	if (left.empty ()) { closeVote (r); return true; }
	r.txt ("voix", voice > 0 ? "oui" : voice < 0 ? "non" : "abstention"), r.txt ("a_demander", left[0]->name);
	r.tell.push_back ("Demander maintenant son avis à " + left[0]->name + ", puis attendre_joueur.");
	return true;
}

void World::closeVote (Reply &r)
{
	Vote v = vote;
	int yes = 1, no = 0;
	std::string pro, con;
	for (auto &k : v.votes) if (Actor *h = hero (k.first)) { if (k.second > 0) yes++, pro += ", " + h->name; if (k.second < 0) no++, con += (con.empty () ? "" : ", ") + h->name; }
	Actor *by = hero (v.by);
	bool pass = yes > no && by && by->up ();
	vote = Vote (), agreed = pass, speaker = v.by, heard = v.heard;
	r.txt ("vote", v.what), r.txt ("resultat", pass ? "adopté" : yes == no ? "égalité, donc rejeté" : "rejeté"), r.num ("oui", yes), r.num ("non", no);
	r.txt ("pour", (by ? by->name : "") + pro);
	if (!con.empty ()) r.txt ("contre", con);
	if (!v.words.empty ()) r.txt ("paroles", v.words);
	Ev &e = emit (E_VOTE);
	e.text = v.what, e.ok = pass, e.a = yes, e.b = no;
	if (!pass) r.tell.push_back ("Le groupe ne le fait pas. Le dire avec tact, puis relancer sur autre chose.");
	else if (v.tool.empty ()) r.tell.push_back ("C'est décidé : le faire maintenant avec les outils s'il y a quelque chose à faire, puis raconter.");
	else {
		std::string q = call (v.tool, v.args);
		agreed = true;
		r.raw ("fait", q);
		r.tell.push_back ("Le moteur vient de le faire, ne pas le refaire : lire « fait » et raconter ce que le groupe découvre.");
	}
}

// --- ce qui n'attend pas le MJ ---------------------------------------------------------------------------------------

std::string World::way (const std::string &text)
{
	std::string t = plain (text);
	for (auto &d : { std::pair<const char *, const char *> { " nord ", "nord" }, { " sud ", "sud" }, { " ouest ", "ouest" }, { " l est ", "est" } }) if (t.find (d.first) != std::string::npos) return d.second;
	return "";
}

// une parole sans ambiguïté se joue tout de suite : une proposition au groupe ouvre le vote, « je vais voir la stèle » fait
// marcher ce héros. Le MJ reçoit ce qui a été fait. (Un petit modèle le raconte volontiers sans appeler l'outil.)
std::string World::understand (Actor &h, const std::string &text)
{
	if (turn >= 0 || vote.open || !h.up ()) return "";
	std::string t = plain (text), d = way (text);
	auto said = [&] (std::initializer_list<const char *> l) { for (auto w : l) if (t.find (std::string (" ") + w + " ") != std::string::npos) return true; return false; };
	if (said ({ "pas", "jamais", "pourquoi", "comment", "a dit", "ou est", "est ce que" }) && !said ({ "pourquoi pas" })) return "";
	bool idea = said ({ "je propose", "je vous propose", "et si on", "si on allait", "on devrait", "on pourrait", "on ferait mieux", "vous en pensez quoi", "vous en dites quoi", "ca vous dit", "on vote", "je suggere", "tout le monde est d accord", "vous etes d accord", "vous me suivez" });
	bool off = !d.empty () && said ({ "on va", "on part", "on y va", "on continue", "on file", "on avance", "allons", "partons", "avancons", "continuons", "en route", "je vais", "je pars", "je veux aller", "j avance", "je continue", "je marche" });
	std::string r, id = h.id;
	if (heroes (true).size () > 1 && (idea || off)) {
		if (!d.empty ()) r = call ("proposer_vote", str ("{\"joueur\":%d,\"proposition\":\"partir\",\"vers\":\"%s\"}", h.player, d.c_str ()));
		if (!vote.open && idea) {
			std::string s = text;
			while (!s.empty () && strchr (" .!\n", s.back ())) s.pop_back ();
			for (const char *k : { "je propose de ", "je propose qu'", "je propose d'", "je propose que " }) if (s.size () > strlen (k) && !((char) tolower (s[0]) + s.substr (1)).compare (0, strlen (k), k)) { s.erase (0, strlen (k)); break; }
			if (s.size () > 90) { size_t n = 90; while (n && (s[n] & 0xC0) == 0x80) n--; s = s.substr (0, n) + "…"; }
			Reply q;
			askVote (h, s, "", "", q), r = q.json ();
		}
		return vote.open || off ? r : "";
	}
	if (!said ({ "je vais", "je m approche", "m approche", "me mets", "me mettre", "me place", "me placer", "me cache", "me cacher", "me poste", "me poster", "je marche", "j avance", "je rejoins", "je cours", "je file", "je me dirige", "j examine", "j inspecte", "je vais voir", "je retourne", "je reviens" })) return "";
	// ce qu'il nomme : un objet, quelqu'un, sinon un bout de décor
	std::string to; size_t best = 0;
	auto look = [&] (const std::string &key, const std::string &name) {
		size_t n = 0; std::string p = plain (name), w;
		for (size_t i = 1; i < p.size (); i++) if (p[i] == ' ') { if (w.size () > 3 && t.find (" " + w) != std::string::npos) n += w.size (); w.clear (); } else w += p[i];
		if (n > best) best = n, to = key;
	};
	for (auto &o : objects) if (o.area == areaId && !o.hidden && !o.gone && inScene (o.at)) look (o.id, o.name);
	for (Actor *a : here ()) if (a != &h && !a->hidden) look (a->id, a->name);
	Cell c;
	for (auto &q : decor ()) if (plain (q.first).size () > 5 || t.find (plain (q.first)) != std::string::npos) if (std::string z = plain (q.first); t.find (z.substr (0, z.size () - 1)) != std::string::npos && z.size () > best + 2 && decorAt (&h, q.first, c)) best = z.size () - 2, to = q.first;
	if (to.empty ()) return "";
	r = call ("deplacer", "{\"vers\":" + quote (to) + ",\"qui\":" + quote (id) + "}");
	return r.compare (0, 10, "{\"ok\":true") ? "" : "{\"deplace_pres_de\":" + quote (to) + "," + r.substr (1);
}

// --- la place de chacun -----------------------------------------------------------------------------------------------

// ce qui se nomme dans le décor sans être un objet du jeu : « decor » du jeu donne un nom à des modèles et à des sols
std::vector<std::pair<std::string, Cell>> World::decor () const
{
	std::vector<std::pair<std::string, Cell>> l;
	const Area *a = area ();
	Cell o;
	if (!a || !a->origin (sceneId, o)) return l;
	auto name = [&] (const std::string &m) { std::string n; size_t best = 0; EACH (k, (*game)["decor"]) { size_t z = strlen (k->key); if (z > best && !m.compare (0, z, k->key)) best = z, n = k->asStr (); } return n; };
	EACH (p, a->scene (sceneId)["props"]) {
		std::string n = name ((*p)["model"].asStr ());
		Cell c { o.x + (int) ::floor ((*p)["at"][0].asDouble ()), o.y + (int) ::floor ((*p)["at"][1].asDouble ()) };
		if (!n.empty () && inScene (c)) l.push_back ({ n, c });
	}
	for (int y = 0; y < a->sh; y++) for (int x = 0; x < a->sw; x++) {
		Cell c { o.x + x, o.y + y };
		const Tile &t = a->tiles[(size_t) (c.y * a->w () + c.x)];
		const Val *k = a->legend (t.ch, (*game)["legend"]);
		if (!k || !t.block) continue;
		const Val &m = (*k)["model"];
		std::string n = name (m.isArr () ? m[0].asStr () : m.isStr () ? m.asStr () : (*k)["ground"].asStr ());
		if (!n.empty ()) l.push_back ({ n, c });
	}
	return l;
}

bool World::decorAt (const Actor *a, const std::string &name, Cell &c) const	// le plus proche de a qui porte ce nom
{
	std::string t = plain (name);
	size_t best = SIZE_MAX;
	for (auto &d : decor ()) {
		std::string n = plain (d.first);
		if (t.find (n.substr (0, n.size () - 1)) == std::string::npos) continue;
		size_t z = 0;
		if (a) { std::vector<Cell> p = path (*a, d.second, 1, true); if (p.empty ()) continue; z = p.size (); }
		if (z < best) best = z, c = d.second;
	}
	return best != SIZE_MAX;
}

std::string World::beside (const Actor &a) const	// « lutrin », « Odile », « pilier » : ce qui le touche
{
	for (auto &o : objects) if (o.area == areaId && !o.hidden && !o.gone && a.at.x >= o.at.x - 1 && a.at.y >= o.at.y - 1 && a.at.x <= o.at.x + o.w && a.at.y <= o.at.y + o.h) return o.name;
	for (Actor *q : const_cast<World *> (this)->here ()) if (q->kind != "hero" && !q->hidden && !q->dead && gap (a, *q) <= 1) return q->name;
	for (auto &d : decor ()) if (dist (d.second, a.at) <= 1) return d.first;
	return "";
}

// hors combat, un héros va seul jusque-là ; un compagnon arrêté sur la seule place libre s'écarte
bool World::walkTo (Actor &a, Cell to, int reach, Reply &r)
{
	std::string id = a.id;
	if (path (a, to, reach, true).empty ()) {
		std::vector<std::pair<Actor *, Cell>> off;
		for (Actor *h : heroes ()) if (h != &a && h->area == areaId) off.push_back ({ h, h->at }), h->at = { -99, -99 };
		std::vector<Cell> p = path (a, to, reach, true);
		for (auto &q : off) q.first->at = q.second;
		if (p.empty ()) return r.fail (a.name + " ne peut pas y aller : le chemin est bouché");
		for (auto &q : off) if (q.second == p.back () && q.first->up ()) {
			std::vector<Cell> best;
			for (int y = -3; y <= 3; y++) for (int x = -3; x <= 3; x++) {
				Cell c { q.second.x + x, q.second.y + y };
				bool trap = false;
				for (auto &z : zones) trap |= z.area == areaId && z.in (c) && !z.fired && (*z.def)["do"].size ();
				if (c == q.second || trap || !inScene (c) || !free (c, q.first)) continue;
				std::vector<Cell> t = path (*q.first, c, 0, true);
				if (!t.empty () && (best.empty () || t.size () < best.size ())) best = t;
			}
			if (best.empty ()) break;
			q.first->at = best.back (), emit (E_WALK).walks.push_back ({ q.first->id, best });
		}
	}
	if (!moveOne (a, to, reach, INT_MAX, r)) return false;
	Actor *h = actor (id);
	if (h && h->area == areaId && reach && !(h->at == to)) h->face = (float) atan2 (to.x - h->at.x, to.y - h->at.y), emit (E_FACE, id).at = to;
	return true;
}

}
