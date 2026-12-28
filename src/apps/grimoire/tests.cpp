// tests.cpp -- Grimoire : ce que « grimoire --selftest » vérifie. D'abord le moteur (dés, règles, refus, mémoire), puis le jeu
// ouvert : ses fichiers sont cohérents, ses scènes se rejoignent, et, pour « corbeaux », l'histoire va jusqu'à ses deux fins.
#include "game.h"
#include <stdio.h>
#include <string.h>
#include <algorithm>

namespace gr {

#define EACH(v, list) for (const Val *v = (list).first (); v; v = v->next)

struct Check {
	std::string &rep; int bad = 0, n = 0;
	void operator() (bool ok, const std::string &what) { n++; if (!ok) bad++, rep += "  FAUX  " + what + "\n"; }
};
static bool ok (const std::string &r) { return !r.compare (0, 10, "{\"ok\":true"); }
static std::string state (const World &w) { return w.partyJson () + w.sceneJson (true) + w.digest (); }

// un combat joué seul : chaque héros soigne, lance ou frappe ; -> le nombre de tours, -1 s'il ne finit pas
static int fight (World &w)
{
	for (int n = 0; n < 400; n++) {
		w.ev.clear ();
		if (w.turn < 0 || !w.ended.empty ()) return n;
		Actor *a = w.current (), *foe = nullptr;
		if (!a || a->kind != "hero") return -1;
		for (Actor *q : w.here ()) if (q->side == "foes" && q->up () && !q->hidden && (!foe || dist (a->at, q->at) < dist (a->at, foe->at))) foe = q;
		std::string me = str ("%d", a->player), r = "{";
		if (foe) {
			if (!a->spells.empty ()) r = w.call ("lancer_sort", "{\"joueur\":" + me + ",\"sort\":\"" + a->spells[0] + "\",\"cible\":\"" + (a->spells[0] == "soin" ? a->id : foe->id) + "\"}");
			if (!ok (r)) r = w.call ("attaquer", "{\"joueur\":" + me + ",\"cible\":\"" + foe->id + "\"}");
		}
		if (w.turn >= 0 && w.current () == a) w.call ("fin_de_tour", "{}");
	}
	return -1;
}

static void engine (Check &C)
{
	auto V = [] (const std::string &n) { return n == "v" ? 15.0 : n == "mod" ? 2.0 : 0.0; };
	C (eval ("floor((v - 10) / 2) + 1", V).total == 3, "une expression");
	C (eval ("1 + 2 * 3 > 6 and not 0", V).total == 1, "les priorités");
	C (!eval ("1d20 + )", V).err.empty (), "une expression fausse se dit fausse");
	double lo = 99, hi = 0, sum = 0, adv = 0;
	for (int i = 0; i < 6000; i++) { double t = eval ("1d20", V).total; lo = std::min (lo, t), hi = std::max (hi, t), sum += t, adv += eval ("1d20", V, 1).total; }
	C (lo == 1 && hi == 20 && sum / 6000 > 10.1 && sum / 6000 < 10.9, str ("un dé à vingt faces, moyenne %.2f", sum / 6000));
	C (adv / 6000 > 13.3 && adv / 6000 < 14.3, str ("l'avantage, moyenne %.2f", adv / 6000));
	C (eval ("2d6", V, 0, 2).dice.size () == 4, "un coup critique double les dés");
	C (fold ("Éléonore À L'Œuvre") == fold ("eleonore a l'oeuvre"), "les noms sans accents");
	auto s = sentences ("Halte ! Qui va là ? Le vieux M. Odilon vous regarde… puis il s'en va, sans un mot, vers la rivière.");
	C (!s.empty () && s.size () <= 4, str ("la coupe en phrases : %zu", s.size ()));
	C (speakable ("**Attention** aux _loups_").find ('*') == std::string::npos, "le texte dit sans mise en forme");
	std::vector<short> a (44100 * 2, 1000);
	size_t k = ear::to16k (a).size ();
	C (k > 15900 && k < 16100, str ("le micro à 16 kHz : %zu", k));
	std::string w = ear::wav (std::vector<short> (160, 0));
	C (w.size () == 44 + 320 && !w.compare (0, 4, "RIFF"), "l'en-tête WAV");
}

static void content (Check &C, Table &t)
{
	const World &w = *t.world;
	auto has = [&] (const Val &m, const std::string &where) { if (m.isStr () && *m.asStr ()) C (model (m.asStr ()) >= 0, where + " : modèle « " + m.asStr () + " »"); else if (m.isArr ()) EACH (q, m) C (model (q->asStr ()) >= 0, where + " : modèle « " + q->asStr () + " »"); };
	EACH (l, (*w.game)["legend"]) has ((*l)["model"], std::string ("légende ") + l->key);
	for (const char *kind : { "heroes", "monsters" }) EACH (h, (*w.rules)[kind]) {
		has ((*h)["model"], h->key), has ((*h)["held"], h->key);
		C ((*w.rules)["items"][(*h)["weapon"].asStr ()].isObj (), std::string (h->key) + " : son arme");
		EACH (q, (*h)["items"]) C ((*w.rules)["items"][q->asStr ()].isObj (), std::string (h->key) + " : objet " + q->asStr ());
		EACH (q, (*h)["spells"]) C ((*w.rules)["spells"][q->asStr ()].isObj (), std::string (h->key) + " : sort " + q->asStr ());
	}
	EACH (e, (*w.game)["effects"]) C ((*e)["color"].size () == 3, std::string ("effet ") + e->key);
	for (const char *style : { "openai", "anthropic" }) { Json j; std::string s = w.toolsJson (style); C (j.d.parse (s.data (), s.size ()) && (*j).size () >= 17, std::string ("les outils pour ") + style); }
	World q;
	std::string err;
	C (q.load (*t.files, err), "le jeu se relit : " + err);
	std::vector<std::string> all;
	EACH (h, (*w.rules)["heroes"]) if (all.size () < 8) all.push_back (h->key);
	C (q.start (all, err), "une partie à " + str ("%zu", all.size ()) + " : " + err);
	std::set<std::string> done;
	std::vector<std::string> todo { q.areaId };
	while (!todo.empty ()) {	// toutes les zones où mène un « goto »
		std::string id = todo.back (), text;
		todo.pop_back ();
		if (!done.insert (id).second) continue;
		q.loadArea (id, err, true);
		C (err.empty (), "zone " + id + " : " + err);
		if (!err.empty ()) { err.clear (); continue; }
		Area &a = *q.areas[id];
		EACH (s, (**a.j)["scenes"]) {
			std::string here = id + "/" + s->key;
			Cell o;
			C (a.origin (s->key, o), here + " est dans la grille");
			C (*(*s)["name"].asStr () && *(*s)["description"].asStr (), here + " a un nom et une description");
			EACH (p, (*s)["props"]) has ((*p)["model"], here);
			EACH (p, (*s)["objects"]) has ((*p)["model"], here);
			EACH (p, (*s)["actors"]) if ((*p)["type"].isStr ()) C ((*w.rules)["monsters"][(*p)["type"].asStr ()].isObj (), here + " : " + (*p)["type"].asStr ()); else has ((*p)["model"], here), has ((*p)["held"], here);
			Reply r;
			C (q.enter (id, s->key, r, true), here + " : le groupe entre");
			for (Actor *h : q.heroes ()) { C (q.inScene (h->at) && !a.tiles[(size_t) (h->at.y * a.w () + h->at.x)].block, here + " : " + h->name + " a une place"); for (Actor *g : q.here ()) C (g == h || !(g->at == h->at) || g->dead, here + " : deux personnages au même endroit"); }
			q.ev.clear ();
		}
		if (t.files->read ("areas/" + id + ".json", text)) for (size_t p = 0; (p = text.find ("\"area\"", p)) != std::string::npos;) { size_t b = text.find ('"', p + 6) + 1; todo.push_back (text.substr (b, text.find ('"', b) - b)), p = b; }
	}
}

static void refusals (Check &C, Table &t)
{
	World w;
	std::string err;
	w.load (*t.files, err);
	if (!w.start ({ t.heroes[0], t.heroes[std::min<size_t> (1, t.heroes.size () - 1)] }, err)) return C (false, "une partie : " + err);
	w.ev.clear ();
	static const char *const BAD[][2] = { { "attaquer", "{\"joueur\":1,\"cible\":\"personne\"}" }, { "lancer_sort", "{\"joueur\":1,\"sort\":\"téléportation\"}" }, { "interagir", "{\"joueur\":1,\"cible\":\"dragon\",\"action\":\"parler\"}" },
		{ "deplacer", "{\"vers\":\"la lune\"}" }, { "deplacer", "{\"case\":[99,99]}" }, { "tester", "{\"joueur\":7,\"competence\":\"force\",\"difficulte\":\"facile\",\"raison\":\"x\"}" }, { "tester", "{\"joueur\":1,\"competence\":\"cuisine\",\"difficulte\":\"facile\",\"raison\":\"x\"}" },
		{ "utiliser_objet", "{\"joueur\":1,\"objet\":\"bazooka\"}" }, { "donner_objet", "{\"joueur\":1,\"objet\":\"bazooka\"}" }, { "modifier_pv", "{\"cible\":\"1\",\"valeur\":-500,\"raison\":\"météore\"}" }, { "terminer", "{\"issue\":\"victoire\"}" },
		{ "terminer", "{\"issue\":\"defeat\"}" }, { "fin_de_tour", "{}" }, { "effet", "{\"nom\":\"licorne\"}" }, { "parler", "{\"texte\":\"bonjour\",\"personnage\":\"le roi de Prusse\"}" }, { "lancer_des", "{\"formule\":\"999d999\",\"raison\":\"x\"}" }, { "ouvrir_portail", "{}" }, { "tester", "{pas du json" } };
	for (auto &b : BAD) {
		std::string before = state (w), r = w.call (b[0], b[1]);
		Json j;
		C (!ok (r) && r.find ("\"erreur\"") != std::string::npos && j.d.parse (r.data (), r.size ()), std::string ("refusé, avec sa raison : ") + b[0] + " " + b[1] + " -> " + r.substr (0, 140));
		C (state (w) == before, std::string ("un refus ne change rien : ") + b[0]);
	}
	for (int i = 0; i < 60; i++) w.call ("noter", str ("{\"type\":\"%s\",\"texte\":\"note %d : le joueur préfère parler que se battre\",\"joueur\":1}", i % 3 ? "joueur" : "decision", i));
	C (w.notes.size () <= 40, str ("les notes ont un plafond : %zu", w.notes.size ()));
	C (w.digest ().size () < 9000, str ("le condensé reste court : %zu octets", w.digest ().size ()));
	Actor *h = w.hero (1);
	h->hp = 3, w.flags["essai"] = 7;
	std::string p = t.host.saves + "/essai.json", was = state (w);
	World q;
	q.load (*t.files, err);
	C (w.save (p) && q.resume (p, err), "sauver et reprendre : " + err);
	C (state (q) == was && q.flag ("essai") == 7 && q.areaId == w.areaId && q.sceneId == w.sceneId, "la partie reprise est la même");
	spit (p, "{\"cassé\":");
	World z;
	z.load (*t.files, err);
	C (!z.resume (p, err), "une sauvegarde abîmée est refusée");
	remove (p.c_str ());
}

// « Le Pont aux Corbeaux », de bout en bout, sans LLM
static void story (Check &C, Table &t, bool peace)
{
	World w;
	std::string err, r;
	w.load (*t.files, err);
	if (!w.start ({ "aldric", "mira", "sylve", "anselme" }, err)) return C (false, err);
	std::string tag = peace ? "paix : " : "combat : ";
	auto must = [&] (const char *tool, const char *args) {	// (une zone peut arrêter la marche : on repart, comme le ferait le MJ)
		r = w.call (tool, args);
		if (r.find ("arrete_en_chemin") != std::string::npos && w.turn < 0) r = w.call (tool, args);
		w.ev.clear (); C (ok (r), tag + tool + " " + args + " -> " + r.substr (0, 200));
	};
	auto wont = [&] (const char *tool, const char *args) { r = w.call (tool, args), w.ev.clear (); C (!ok (r), tag + "devait être refusé : " + tool + " " + args + " -> " + r.substr (0, 200)); };
	auto at = [&] (const char *s) { C (w.sceneId == s, tag + "devait être dans " + s + ", est dans " + w.sceneId); };
	must ("interagir", "{\"joueur\":1,\"cible\":\"odile\",\"action\":\"parler\"}"), must ("interagir", "{\"joueur\":2,\"cible\":\"aubergiste\",\"action\":\"parler\"}");
	C (w.quests[0].shown, tag + "la quête s'ouvre");
	must ("deplacer", "{\"vers\":\"sud\"}"), at ("champs"), must ("deplacer", "{\"vers\":\"est\"}"), at ("berge");
	if (peace) must ("interagir", "{\"joueur\":2,\"cible\":\"barque\",\"action\":\"fouiller\"}"), C (w.when (Json ().d.root (), nullptr) && (w.hero (2)->has ("sceau") || w.hero (1)->has ("sceau")), tag + "le sceau est trouvé");
	must ("deplacer", "{\"vers\":\"nord\"}"), at ("pont"), must ("deplacer", "{\"vers\":\"nord\"}"), at ("foret"), must ("deplacer", "{\"vers\":\"sud\"}"), at ("pont");
	if (peace) must ("interagir", "{\"joueur\":1,\"cible\":\"grukk\",\"action\":\"donner_a_manger\"}"), wont ("interagir", "{\"joueur\":1,\"cible\":\"grukk\",\"action\":\"donner_a_manger\"}");
	else { must ("commencer_combat", "{\"ennemis\":[\"grukk\",\"snik\",\"frouf\"]}"); int n = fight (w); C (n >= 0, tag + str ("le combat du pont finit (%d tours)", n)); if (!w.ended.empty ()) { C (w.ended == "defeat", tag + "la défaite se dit"); return; } for (Actor *a : w.heroes ()) a->hp = a->hpMax, a->down = a->dead = false; }
	bool key = false;
	for (Actor *a : w.heroes ()) key |= a->has ("cle_argent");
	C (key, tag + "la clé d'argent est au groupe");
	must ("deplacer", "{\"vers\":\"est\"}"), at ("lisiere"), must ("deplacer", "{\"vers\":\"nord\"}"), at ("cimetiere");
	must ("deplacer", "{\"case\":[7,5]}");
	C (w.turn >= 0, tag + "les morts se lèvent");
	wont ("deplacer", "{\"vers\":\"sud\"}");
	auto heal = [&] { for (Actor *a : w.heroes ()) a->hp = a->hpMax, a->down = a->dead = false, a->saveKo = 0; };
	heal ();
	int n = fight (w);
	C (n >= 0, tag + str ("le combat du cimetière finit (%d tours)", n));
	if (!w.ended.empty ()) return;
	heal ();
	must ("interagir", "{\"joueur\":1,\"cible\":\"porte_crypte\",\"action\":\"ouvrir\"}"), at ("entree");
	wont ("deplacer", "{\"vers\":\"est\"}");
	must ("interagir", "{\"joueur\":2,\"cible\":\"registres\",\"action\":\"lire\"}");
	for (int i = 0; i < 40 && w.sceneId == "entree"; i++) { w.call ("interagir", "{\"joueur\":1,\"cible\":\"grille\",\"action\":\"forcer\"}"), heal (), w.call ("deplacer", "{\"vers\":\"est\"}"), w.ev.clear (); }
	at ("salle"), heal ();
	wont ("rendre_la_paix", "{\"joueur\":1}");
	must ("deplacer", "{\"vers\":\"nord\"}"), at ("tombeau");
	if (peace) must ("rendre_la_paix", "{\"joueur\":2}"), C (w.ended == "paix", tag + "la fin « paix » : " + w.ended);
	else {
		wont ("rendre_la_paix", "{\"joueur\":1}"), wont ("terminer", "{\"issue\":\"paix\"}");
		must ("commencer_combat", "{\"ennemis\":[\"roi\",\"garde_1\",\"garde_2\"]}"), n = fight (w);
		C (n >= 0 && (w.ended == "victoire" || w.ended == "defeat"), tag + str ("le combat du roi finit (%d tours), « %s »", n, w.ended.c_str ()));
	}
	C (w.ended.empty () || !ok (w.call ("deplacer", "{\"vers\":\"sud\"}")), tag + "rien ne bouge après la fin");
}

int selftest (Table &t, std::string &rep)
{
	Check C { rep };
	D.seed (4242);
	engine (C), content (C, t), refusals (C, t);
	if (t.id == "corbeaux") for (int i = 0; i < 12; i++) story (C, t, i % 3 == 0);
	rep += str ("grimoire : %d vérifications\n", C.n);
	return C.bad;
}

}
