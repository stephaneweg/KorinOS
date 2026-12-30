// tests.cpp -- Grimoire : ce que « grimoire --selftest » vérifie. D'abord le moteur (dés, règles, refus, mémoire), puis le jeu
// ouvert : ses fichiers sont cohérents, ses scènes se rejoignent, et l'histoire (« corbeaux », « braise ») va jusqu'à ses fins.
#include "mimic.h"
#include "game.h"
#include "../korinville/gfx.h"
#include <stdio.h>
#include <stdlib.h>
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

// le tour de table, les votes, et chacun sa place
static void party (Check &C, Table &t)
{
	World w;
	std::string err, r;
	std::vector<std::string> l;
	w.load (*t.files, err);
	EACH (h, (*w.rules)["heroes"]) if (l.size () < 4) l.push_back (h->key);
	C (w.start (l, err), "une table de quatre : " + err), w.ev.clear ();
	auto speak = [&] (int p) { w.speaker = p, w.agreed = false, w.waiting.clear (), w.called.clear (), w.heard = "…", w.spoken (*w.hero (p)); };
	auto spots = [&] { std::string s; for (Actor *h : w.heroes ()) s += str ("%d,%d ", h->at.x, h->at.y); return s; };

	emitSpeech (w, "", "Bonjour à tous !", "neutral"), emitSpeech (w, "", "Bienvenue à Hautecombe, un village enneigé où la peur se cache.", "neutral"), w.ev.clear ();
	emitSpeech (w, "", "Bonjour à tous ! Bienvenue à Hautecombe, un village enneigé où la peur se cache.", "neutral"), C (w.ev.empty (), "le narrateur ne redit pas ses phrases, même recollées"), w.ev.clear ();
	if (w.bagSize ()) {	// le sac : quatre cases, le même objet sur une, la quête à part, et rien ne se perd
		EACH (i, (*w.rules)["items"]) if ((*i)["quest"].asBool () || (*i)["gm"].asBool ()) C ((*i)["icon"].isStr () && *(*i)["icon"].asStr (), std::string ("objet sans icône : ") + i->key);
		std::vector<std::vector<std::string>> keep;
		for (Actor *h : w.heroes ()) keep.push_back (h->items), h->items = { h->weapon };
		std::vector<std::string> plain, quest;
		EACH (i, (*w.rules)["items"]) if (std::string (i->key) != "unarmed") ((*i)["quest"].asBool () ? quest : plain).push_back (i->key);
		Actor *a = w.hero (1), *b = w.hero (2);
		plain.erase (std::remove_if (plain.begin (), plain.end (), [&] (const std::string &i) { return i == a->weapon || i == b->weapon; }), plain.end ());
		Reply r;
		size_t lim = (size_t) w.bagSize ();
		for (size_t i = 0; i < lim; i++) C (w.stow (a, plain[i], r) == a, "le sac se remplit");
		C (w.stow (a, plain[0], r) == a && w.bag (*a).size () == lim && w.bag (*a)[0].n == 2, "le même objet tient sur une case");
		C (w.stow (a, quest[0], r) == a && w.bag (*a, true).size () == 1 && w.bag (*a).size () == lim, "la quête ne prend pas de place");
		C (w.stow (a, plain[lim], r) == b && b->has (plain[lim]), "sac plein : un compagnon prend");
		auto ok = [&] (const char *t, const std::string &j) { return w.call (t, j).find ("\"ok\":true") != std::string::npos; };
		C (!ok ("donner_objet", "{\"joueur\":1,\"de\":2,\"objet\":\"" + plain[lim] + "\"}") && b->has (plain[lim]), "sac plein : don refusé, rien ne bouge");
		C (ok ("donner_objet", "{\"joueur\":1,\"de\":2,\"objet\":\"" + plain[lim] + "\",\"contre\":\"" + plain[1] + "\"}") && a->has (plain[lim]) && b->has (plain[1]) && !a->has (plain[1]), "un échange");
		C (ok ("donner_objet", "{\"joueur\":2,\"de\":1,\"objet\":\"" + plain[1] + "\",\"contre\":\"" + plain[lim] + "\"}") && a->has (plain[1]) && b->has (plain[lim]), "un échange dit à l'envers");
		C (ok ("donner_objet", "{\"joueur\":1,\"de\":1,\"objet\":\"" + plain[1] + "\",\"contre\":\"" + plain[lim] + "\"}") && a->has (plain[lim]) && b->has (plain[1]), "un échange avec soi-même : l'autre est celui qui a l'objet");
		C (!ok ("jeter_objet", "{\"joueur\":1,\"objet\":\"" + quest[0] + "\"}") && !ok ("jeter_objet", "{\"joueur\":1,\"objet\":\"" + a->weapon + "\"}"), "on ne jette ni la quête ni l'arme en main");
		C (ok ("jeter_objet", "{\"joueur\":1,\"objet\":\"" + plain[2] + "\"}") && !a->has (plain[2]) && w.room (*a, plain[2]), "jeter fait de la place");
		size_t n = 0;
		for (Actor *h : w.heroes ()) h->items = keep[n++];
		w.ev.clear ();
	}
	{	// les imitations : celles du jeu existent, et le son garde sa durée et sa force
		auto ok = [&] (const Val &d) { if (d["mimic"].isStr ()) C (mimicry (d["mimic"].asStr ()) != nullptr, std::string ("imitation inconnue : ") + d["mimic"].asStr ()); };
		EACH (m, (*w.rules)["monsters"]) ok (*m);
		for (auto &a : w.areas) EACH (sc, (**a.second->j)["scenes"]) EACH (d, (*sc)["actors"]) ok (*d);
		std::vector<short> in (24000);
		for (size_t i = 0; i < in.size (); i++) in[i] = (short) (9000 * sinf ((float) i * .034f) + 3000 * sinf ((float) i * .11f));
		C (Mimic (nullptr, false).push (in, true) == in, "sans imitation, le son est intact");
		for (auto &m : mimicries ()) {
			Mimic a (&m, false), b (&m, false);
			auto whole = a.push (in, true);
			std::vector<short> bits;
			for (size_t i = 0; i < in.size (); i += 777) { auto q = b.push ({ in.begin () + (long) i, in.begin () + (long) std::min (in.size (), i + 777) }, i + 777 >= in.size ()); bits.insert (bits.end (), q.begin (), q.end ()); }
			double e = 0, want = 24000 / (m.pitch * m.tempo) + (m.echo > 0 ? 4200 : 0);
			for (short q : whole) e += (double) q * q;
			C (fabs ((double) whole.size () - want) < 1500, std::string ("imitation, durée : ") + m.name);
			C (sqrt (e / (double) whole.size ()) > 2500, std::string ("imitation, force : ") + m.name);
			C (bits.size () == whole.size () && std::equal (bits.begin (), bits.end (), whole.begin (), [] (short p, short q) { return abs (p - q) < 40; }), std::string ("imitation, par morceaux : ") + m.name);
		}
	}
	{	// les sacs : ce que l'un porte est au groupe, et un refus dit qui l'a
		std::string id = (*w.rules)["items"].first ()->key;
		for (Actor *h : w.heroes ()) h->items.erase (std::remove (h->items.begin (), h->items.end (), id), h->items.end ());
		C (w.owns (("has." + id).c_str ()).find ("personne") != std::string::npos, "un objet absent est dit absent");
		w.hero (2)->items.push_back (id);
		C (w.owns (("not vu and has." + id).c_str ()).find (w.hero (2)->name + " l'a") != std::string::npos, "un objet porté par un autre est au groupe");
		C (w.bags ().find (w.itemName (id)) != std::string::npos && w.owns ("vu").empty (), "les sacs disent tout");
		w.hero (2)->items.pop_back ();
	}
	{	// à qui le MJ s'adresse : le nom suivi d'une virgule passe avant celui dont on parle
		std::string a = w.hero (1)->name, b = w.hero (2)->name;
		emitSpeech (w, "", b + ", toi qui as l'oreille fine, redis-nous ce que disait " + a + " : d'accord ?", "neutral"), C (w.called == w.hero (2)->id, "la question va à celui qu'on interpelle"), w.ev.clear ();
		emitSpeech (w, "", "Une dernière chose : que cherches-tu donc, " + a + " ?", "neutral"), C (w.called == w.hero (1)->id, "ou au dernier nommé"), w.ev.clear (), w.called.clear ();
	}

	std::string seq;
	for (int i = 0, p = 1; i < 8; i++) speak (p), w.call ("attendre_joueur", str ("{\"joueur\":%d}", i % 2 ? 0 : p)), p = w.whoseTurn (), seq += str ("%d", p);
	C (seq == "23412341", "chacun à tour de rôle, même si le MJ redonne la parole au même : " + seq);
	speak (1), w.call ("attendre_joueur", "{\"joueur\":4}"), C (w.whoseTurn () == 4, "le MJ peut choisir quelqu'un d'autre");
	speak (4), emitSpeech (w, "", "Le vent tombe. Et toi, " + w.hero (3)->name + ", que fais-tu ?", "neutral"), C (w.whoseTurn () == 3, "la parole va à celui que la question nomme");
	for (int i = 0; i < 9; i++) speak (1 + i % 2), w.call ("attendre_joueur", str ("{\"joueur\":%d}", 2 - i % 2));
	C (w.whoseTurn () > 2, "deux joueurs ne gardent pas la parole pour eux");
	w.hero (3)->down = true, speak (2), w.spoken (*w.hero (4)), w.spoken (*w.hero (1)), C (w.whoseTurn () != 3, "pas à un héros à terre"), w.hero (3)->down = false;

	static const struct { const char *t; int v; } SAY[] = { { "Oui", 1 }, { "Ouais, on y va !", 1 }, { "D'accord", 1 }, { "Je ne suis pas d'accord", -1 }, { "Non, pas question.", -1 }, { "Je suis pas pour", -1 }, { "Moi, je suis contre", -1 }, { "Pourquoi pas", 0 },
		{ "Je suis pas contre", 1 }, { "Qu'est-ce qu'il y a là-bas ?", 0 }, { "Oui et non", 0 }, { "OK, je te suis", 1 }, { "Certainement pas !", -1 }, { "", 0 } };
	for (auto &s : SAY) C (World::ballot (s.t) == s.v, std::string ("un avis : « ") + s.t + " »");

	// une direction ouverte depuis le départ
	std::string from = w.sceneId, way;
	for (const char *d : { "nord", "est", "sud", "ouest" }) { speak (2); if (way.empty () && ok (w.call ("deplacer", std::string ("{\"vers\":\"") + d + "\"}")) && w.vote.open) way = d; else if (way.empty ()) w.vote = Vote (); }
	C (!way.empty () && w.sceneId == from && w.vote.by == 2 && w.voters ().size () == 3, "partir, à l'initiative d'un joueur, se vote d'abord");
	std::string go = "{\"vers\":\"" + way + "\"}";
	auto cast = [&] (int p, const char *v) { w.speaker = p; return w.call ("voter", str ("{\"joueur\":%d,\"voix\":\"%s\"}", p, v)); };
	speak (2), w.vote = Vote (), w.call ("deplacer", go);
	C (!ok (w.call ("voter", "{\"joueur\":3,\"voix\":\"oui\"}")), "le MJ ne vote pas à la place de ceux qui n'ont rien dit");
	C (!ok (cast (2, "non")) && !ok (w.call ("proposer_vote", "{\"joueur\":3,\"proposition\":\"chanter\"}")), "l'auteur ne vote pas, un seul vote à la fois");
	C (w.whoseTurn () == 3, "le premier votant suit l'auteur"), cast (3, "non"), C (w.whoseTurn () == 4, "puis le suivant"), cast (4, "abstention"), r = cast (1, "non");
	C (!w.vote.open && !w.agreed && w.sceneId == from && r.find ("rejeté") != std::string::npos, "deux non contre un oui : on reste");
	speak (2), w.call ("deplacer", go), cast (3, "oui"), cast (4, "non"), r = cast (1, "non");
	C (w.sceneId == from && r.find ("égalité") != std::string::npos, "à égalité, on ne le fait pas");
	speak (1), w.call ("proposer_vote", "{\"joueur\":1,\"proposition\":\"monter le camp\"}"), C (ok (cast (1, "retirer")) && !w.vote.open, "l'auteur retire sa proposition");
	speak (2), r = w.call ("proposer_vote", "{\"joueur\":2,\"proposition\":\"partir\",\"vers\":\"" + way + "\"}"), cast (3, "oui"), cast (4, "non"), C (w.sceneId == from, "personne ne bouge avant la dernière voix"), r = cast (1, "oui");
	C (!w.vote.open && w.sceneId != from, "trois oui contre un non : le moteur y va de lui-même : " + r);
	C (w.speaker == 2 && w.whoseTurn () != 2, "puis la parole passe à un autre");
	w.ev.clear ();

	// une parole sans ambiguïté se joue sans attendre le MJ
	auto hears = [&] (int p, const std::string &t) { w.vote = Vote (), w.turn = -1, speak (p), w.heard = t; return w.understand (*w.hero (p), t); };
	w.start (l, err), w.ev.clear ();
	for (const char *t2 : { "Je propose de chanter une chanson", "Et si on offrait à boire à tout le monde ?", "On devrait se reposer un peu." }) C (!hears (1, t2).empty () && w.vote.open && w.vote.by == 1, std::string ("une proposition ouvre le vote : ") + t2);
	C (hears (1, "Je propose de chanter").size () && w.vote.what == "chanter", "la proposition, sans « je propose » : " + w.vote.what);
	std::string to = way == "est" ? "l'est" : way == "ouest" ? "l'ouest" : "le " + way;
	C (!hears (2, "Allez, on y va, vers " + to + " !").empty () && w.vote.open && w.vote.tool == "deplacer", "« on y va, vers " + to + " » : un vote, et le moteur saura partir");
	for (const char *t2 : { "Je ne vais pas par là", "Comment on va au nord ?", "Bonjour tout le monde", "J'ai une idée", "Il est tard" }) C (hears (1, t2).empty () && !w.vote.open, std::string ("rien à faire tout seul : ") + t2);
	{
		std::string near; Cell c;
		for (auto &d : w.decor ()) if (near.empty () && w.decorAt (w.hero (4), d.first, c) && dist (w.hero (4)->at, c) > 1) { near = d.first; bool other = false; for (auto &o : w.objects) other |= fold (o.name).find (fold (near)) != std::string::npos; if (other) near.clear (); }
		std::string was = spots ();
		C (!hears (4, "Je vais me mettre derrière le " + near + ", sans bruit").empty () && dist (w.hero (4)->at, c) <= 9 && spots () != was && w.beside (*w.hero (4)).size (), "« derrière le " + near + " » : il y va, seul");
	}
	w.vote = Vote (), w.ev.clear ();

	// chacun sa place
	for (auto &a : w.areas) for (auto &g : a.second->grid) {
		if (g.empty ()) continue;
		w.turn = -1, w.speaker = 0;
		Reply q;
		w.enter (a.first, g, q, true), w.ev.clear ();
		if (w.turn >= 0 || w.heroes (true).size () < 4) { w.turn = -1, w.order.clear (); for (Actor *h : w.heroes ()) h->down = h->dead = false, h->hp = h->hpMax; continue; }
		std::set<std::string> seen;
		for (auto &d : w.decor ()) if (seen.insert (d.first).second && w.turn < 0) {
			Actor *h = w.hero (1 + (int) seen.size () % 4);
			Cell c;
			if (!w.decorAt (h, d.first, c)) continue;	// (hors d'atteinte : au-delà d'une rivière)
			std::string was = spots (), sc = w.sceneId;
			std::vector<Cell> o;
			for (Actor *q2 : w.heroes ()) o.push_back (q2->at);
			speak (h->player), r = w.call ("deplacer", "{\"vers\":" + quote (d.first) + "}");
			if (w.sceneId != sc || w.turn >= 0 || r.find ("arrete_en_chemin") != std::string::npos) break;	// (un piège, une rencontre)
			int moved = 0;
			for (Actor *q2 : w.heroes ()) moved += q2 != h && !(q2->at == o[(size_t) (q2->player - 1)]);
			C (ok (r) && dist (h->at, c) <= 1 && !moved, a.first + "/" + g + " : " + h->name + " va seul près de « " + d.first + " » " + r + " " + was);
		}
		w.ev.clear ();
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

// un combat joué comme à une table attentive : on relève, on boit, on s'abrite du souffle, on sonne les cloches ; -> les tours, -1 s'il ne finit pas
struct Way { bool talk, side, bells, name; };	// parler plutôt que se battre, faire les détours, sonner devant le dragon, dire son nom
static int play (World &w, const Way &how, Check &C)
{
	for (int n = 0; n < 900; n++) {
		w.ev.clear ();
		if (w.turn < 0 || !w.ended.empty ()) return n;
		Actor *a = w.current (), *foe = nullptr, *low = nullptr, *boss = w.areaId == "antre" ? w.actor ("dragon") : nullptr;
		if (!a || a->kind != "hero") return -1;
		std::string me = str ("%d", a->player), r = "{";
		auto act = [&] (const std::string &tool, const std::string &args) { if (!ok (r) && w.turn >= 0 && w.current () == a) r = w.call (tool, "{\"joueur\":" + me + "," + args + "}"); };
		auto knows = [&] (const char *s) { return std::find (a->spells.begin (), a->spells.end (), s) != a->spells.end (); };
		for (Actor *q : w.here ()) if (q->side == "foes" && q->up () && !q->hidden && (!foe || gap (*a, *q) < gap (*a, *foe) || (gap (*a, *q) == gap (*a, *foe) && q->hp < foe->hp))) foe = q;
		for (Actor *q : w.heroes ()) if (!q->dead && q != a && (q->down || q->hp * 3 < q->hpMax) && (!low || q->hp < low->hp)) low = q;
		if (boss) {
			for (const char *b : { "autel_eau", "autel_pierre", "autel_vent" }) if (how.bells && !w.flag (std::string ("chant_") + (b + 6)) && a->player % 2 == 1) { act ("interagir", str ("\"cible\":\"%s\",\"action\":\"sonner\"", b)); break; }
			if (how.name && w.flag ("connait_nom") && !w.flag ("nom_dit")) act ("appeler_par_son_nom", "\"ton\":0");
		}
		if (low && knows ("soin")) act ("lancer_sort", "\"sort\":\"soin\",\"cible\":\"" + low->id + "\"");
		if (low && low->down && a->has ("potion")) act ("utiliser_objet", "\"objet\":\"potion\",\"cible\":\"" + low->id + "\"");
		if (a->hp * 3 < a->hpMax && a->has ("potion")) act ("utiliser_objet", "\"objet\":\"potion\"");
		if (foe) {
			for (const char *s : { "lance_de_glace", "givre", "trait_de_feu", "lumiere_sacree" }) if (knows (s) && !(boss && !strcmp (s, "trait_de_feu"))) act ("lancer_sort", str ("\"sort\":\"%s\",\"cible\":\"%s\"", s, foe->id.c_str ()));
			act ("attaquer", "\"cible\":\"" + foe->id + "\"");
		}
		if (boss && w.turn >= 0 && w.current () == a && w.round % 3 == 2 && a->player % 3) {	// (il inspire : deux sur trois y pensent)
			Cell o; w.area ()->origin (w.sceneId, o);
			for (Cell c : { Cell { 4, 5 }, Cell { 10, 5 }, Cell { 5, 7 }, Cell { 9, 7 }, Cell { 4, 6 }, Cell { 11, 5 } }) if (!w.sight ({ boss->at.x, boss->at.y }, { o.x + c.x, o.y + c.y }) && ok (w.call ("deplacer", str ("{\"joueur\":%d,\"case\":[%d,%d]}", a->player, c.x, c.y)))) break;
		}
		if (w.turn >= 0 && w.current () == a) {	// (une manche sur deux, le MJ oublie de finir le tour : un autre joueur parle)
			Actor *o = nullptr;
			for (Actor *q : w.heroes ()) if (q != a) o = q;
			if (o && w.round % 2) {
				C (w.handOver (*a).empty () && w.current () == a, "il parle encore : son tour continue");
				bool did = a->acted; std::string over = w.handOver (*o);
				C (did == !over.empty (), "un autre parle : au suivant seulement s'il a agi");
				if (over.empty ()) w.call ("fin_de_tour", "{}");
			} else w.call ("fin_de_tour", "{}");
		}
	}
	return -1;
}

// « La Montagne de braise », du village à l'épilogue ; -> les défaites (2 : perdue), et tour de quoi régler les combats
static int braise (Check &C, Table &t, int players, Way how, std::string *log)
{
	static const char *TEAM[] = { "aldric", "mira", "anselme", "sylve", "brann", "nox" };
	World w;
	std::string err, r;
	w.load (*t.files, err);
	if (!w.start (std::vector<std::string> (TEAM, TEAM + players), err)) return C (false, err), 2;
	std::string tag = str ("braise à %d (%s%s%s%s) : ", players, how.talk ? "parle" : "frappe", how.side ? ", détours" : "", how.bells ? ", cloches" : "", how.name ? ", nom" : "");
	auto must = [&] (const std::string &tool, const std::string &args) {
		for (int i = 0; i < 4; i++) { r = w.call (tool, args); if (r.find ("arrete_en_chemin") == std::string::npos || w.turn >= 0) break; }
		w.ev.clear (); C (ok (r), tag + tool + " " + args + " -> " + r.substr (0, 260));
	};
	auto wont = [&] (const std::string &tool, const std::string &args) { r = w.call (tool, args), w.ev.clear (); C (!ok (r), tag + "devait être refusé : " + tool + " " + args + " -> " + r.substr (0, 200)); };
	auto use = [&] (int who, const char *what, const char *action) { return str ("{\"joueur\":%d,\"cible\":\"%s\",\"action\":\"%s\"}", who, what, action); };
	auto at = [&] (const char *s) { C (w.sceneId == s, tag + "devait être dans " + s + ", est dans " + w.sceneId); };
	auto has = [&] (const char *i) { for (Actor *a : w.heroes ()) if (a->has (i)) return true; return false; };
	auto clean = [&] { for (Actor *a : w.heroes ()) if (!a->dead) { for (int i = 0; i < 3 && a->has ("potion") && a->hp * 2 < a->hpMax; i++) w.call ("utiliser_objet", str ("{\"joueur\":%d,\"objet\":\"potion\"}", a->player)); } w.ev.clear (); };
	int lost = 0;
	auto battle = [&] (const char *what, const char *ids) {	// un combat, repris une fois si le groupe est secouru ; -> faux : perdu
		std::string ar = w.areaId, sc = w.sceneId;
		for (int k = 0; k < 2; k++) {
			if (w.turn < 0) must ("commencer_combat", std::string ("{\"ennemis\":[") + ids + "]}");
			int hp = 0, most = 0, down = 0, n = play (w, how, C), rounds = w.round;
			C (n >= 0, tag + what + " ne finit pas");
			for (Actor *a : w.heroes ()) hp += a->hp, most += a->hpMax, down += !a->up ();
			if (log) *log += str ("%s%s%d%%%s", what, lost ? "*" : " ", most ? hp * 100 / most : 0, down ? str ("(-%d)", down).c_str () : "") + str (" %dm; ", rounds);
			if (!w.ended.empty ()) { C (w.ended == "defeat" && w.flag ("secours"), tag + "une défaite ne vient qu'après un secours : " + w.ended); return lost = 2, false; }
			if (w.sceneId == sc && w.areaId == ar) {	// (les joueurs 1 et 2 font la suite de l'histoire : s'ils sont tombés, l'essai les relève)
				for (int p : { 1, 2 }) if (Actor *a = w.hero (p)) if (!a->up ()) a->dead = a->down = a->stable = false, a->hp = 5, a->at = w.heroes (true)[0]->at;
				return clean (), true;
			}
			lost = 1;
			C (w.flag ("secours") && w.turn < 0 && (int) w.heroes (true).size () == players, tag + "le groupe secouru est debout");
			Reply q; w.enter (ar, sc, q, true), w.ev.clear ();
			bool left = false;
			for (Actor *a : w.here ()) left |= a->side == "foes" && a->up () && !a->hidden;
			if (!left) return true;
		}
		return lost = 2, false;
	};
	{	// la voix des personnages : ce qu'ils savent d'abord, puis leurs seules paroles, sans nom ni redite
		auto said = [&] (const char *t) { w.ev.clear (), r = w.call ("parler", std::string ("{\"personnage\":\"magni\",\"texte\":\"") + t + "\"}"); std::string s; for (auto &e : w.ev) if (e.k == E_SAY) s += (e.who.empty () ? "MJ" : e.who) + ":" + e.text + "|"; w.ev.clear (); return s; };
		C (said ("Bonjour, voyageurs de la vallée.").empty () && !ok (r) && w.flag ("sait_cloches") > 0, tag + "Magni dit d'abord ce qu'il sait");
		C (said ("Magni : Bonjour, voyageurs de la vallée.") == "magni:Bonjour, voyageurs de la vallée.|", tag + "le nom ne se lit pas");
		C (said ("Bonjour, voyageurs de la vallée.").empty (), tag + "une redite ne se dit pas");
		C (said ("Magni s'approche en boitant. « Encore vous ? »") == "MJ:Magni s'approche en boitant.|magni:Encore vous ?|", tag + "le récit au narrateur, les paroles au personnage : " + said ("Magni recule lentement. « Ma jambe ! »"));
		{ std::string s = said ("« Laissez-moi dormir. » Sa tête retombe sur sa poitrine."); C (s == "magni:Laissez-moi dormir.|MJ:Sa tête retombe sur sa poitrine.|", tag + "le récit d'après ses paroles : " + s); }
		emitSpeech (w, "", "Le vieux nain dit : « Encore vous ? Bonjour, voyageurs de la vallée. » Il soupire longuement [silence].", "neutral");
		std::string n; for (auto &e : w.ev) if (e.k == E_SAY) n += e.text + "|";
		C (n.find ("voyageurs") == std::string::npos && n.find ("soupire") != std::string::npos && n.find ("silence") == std::string::npos, tag + "le narrateur ne redit pas : " + n), w.ev.clear ();
		if (!tag.empty () && w.turn < 0) {
			Actor *h = w.heroes ()[0]; int hp = h->hp;
			auto life = [&] { return w.call ("modifier_pv", "{\"cible\":\"1\",\"valeur\":-3,\"raison\":\"une chute\"}").find ("\"ok\":true") != std::string::npos; };
			w.wounded = false; bool a = life (), b = life ();
			C (a && !b && h->hp == hp - 3, tag + "une seule blessure de la main du MJ");
			w.wounded = false, h->hp = 2, life (); C (h->hp == 1, tag + "le MJ ne met personne à terre");
			w.wounded = false, h->hp = hp; int t = w.turn; w.turn = 0; C (!life () && h->hp == hp, tag + "ni de blessure à la main en combat"); w.turn = t, w.ev.clear ();
		}
		emitSpeech (w, "", "Le feu crépite doucement. Le feu crépite doucement. À toi !", "neutral"), n.clear ();
		for (auto &e : w.ev) if (e.k == E_SAY) n += e.text + "|";
		C (n.find ("crépite") == n.rfind ("crépite") && n.find ("crépite") != std::string::npos, tag + "le narrateur ne bégaie pas : " + n), w.ev.clear ();
		w.flags.erase ("fait:magni:parler"), w.flags.erase ("sait_cloches"), w.flags.erase ("parle_magni");
	}
	auto go = [&] (const char *way, const char *scene) { must ("deplacer", str ("{\"vers\":\"%s\"}", way)), at (scene); };

	must ("interagir", use (1, "huguette", "parler")), must ("interagir", use (2, "magni", "parler")), must ("interagir", use (2, "lison", "parler"));
	must ("interagir", use (2, "chapelle", "fouiller")), C (has ("medaillon") && has ("soupe"), tag + "le médaillon et la soupe");
	wont ("terminer", "{\"issue\":\"victoire\"}");
	go ("nord", "croisee"), C (w.turn >= 0, tag + "l'embuscade");
	if (!battle ("embuscade", "")) return 2;
	C (w.flag ("embuscade") > 0, tag + "l'embuscade est finie");
	must ("interagir", use (2, "borne", "lire"));
	// à l'ouest : Perrine, le Guet
	go ("ouest", "bois");
	for (int i = 0; i < 30 && !w.flag ("perrine_libre"); i++) w.call ("interagir", use (1, "perrine", "liberer")), clean ();
	go ("nord", "tour"), wont ("interagir", use (1, "escalier_tour", "monter"));
	if (how.talk) w.heard = "C'est une clé ?", wont ("interagir", use (2, "guet", "bonne_reponse")), w.heard = "Je sais, c'est le vent !", wont ("interagir", use (2, "guet", "mauvaise_reponse")), w.heard.clear (), must ("interagir", use (2, "guet", "mauvaise_reponse")), must ("interagir", use (2, "guet", "bonne_reponse"));
	else if (!battle ("guet", "\"guet\"")) return 2;
	must ("interagir", use (1, "escalier_tour", "monter")), C (has ("cloche_vent"), tag + "la cloche de vent");
	wont ("deplacer", "{\"vers\":\"est\"}");
	go ("sud", "bois"), go ("est", "croisee"), go ("est", "camp");
	// à l'est : Grakk, le lac
	wont ("interagir", use (1, "perche", "prendre"));
	if (how.talk) must ("interagir", use (1, "grakk", "donner_la_soupe")); else if (!battle ("grakk", "\"grakk\",\"pif\",\"paf\",\"pouf\"")) return 2;
	must ("interagir", use (1, "perche", "prendre")), must ("interagir", use (1, "cage", "delivrer")), C (has ("cloche_pierre") && w.flag ("tom_libre"), tag + "la cloche de pierre et Tom");
	go ("nord", "lac");
	if (how.talk) { if (!has ("potion")) w.hero (1)->items.push_back ("potion"); must ("interagir", use (1, "stele", "verser_une_potion")), must ("interagir", use (1, "lueur", "prendre")); }
	else { w.hero (1)->hp = std::max (w.hero (1)->hp, 11);	// (la fissure, puis la glace : dix au plus d'un coup)
		for (int i = 0; i < 40 && !has ("cloche_eau"); i++) { w.call ("interagir", use (1, "lueur", "briser_la_glace")); w.ev.clear (); if (w.hero (1)->hp < 5) w.hero (1)->hp = 5; } C (w.turn >= 0, tag + "les noyés se lèvent"); if (!battle ("lac", "")) return 2; }
	C (has ("cloche_eau"), tag + "la cloche d'eau");
	go ("sud", "camp"), go ("ouest", "croisee"), go ("nord", "porte");
	wont ("interagir", use (1, "porte_karn", "entrer"));
	must ("interagir", use (1, "feu_camp", "bivouaquer")), C (w.hero (1)->level == 3 && w.hero (1)->hp == w.hero (1)->hpMax && (int) w.heroes (true).size () == players, tag + "le bivouac : niveau 3, tout le monde debout");
	{ int l = w.hero (1)->level; r = w.call ("interagir", use (1, "feu_camp", "bivouaquer")), w.ev.clear (); C (r.find ("seconde fois") != std::string::npos && w.hero (1)->level == l, tag + "on ne bivouaque qu'une fois"); }
	must ("interagir", use (1, "socle_vent", "sonner")), wont ("interagir", use (1, "porte_karn", "entrer"));
	for (const char *s : { "socle_eau", "socle_vent", "socle_pierre" }) must ("interagir", use (1, s, "sonner"));
	must ("interagir", use (1, "porte_karn", "entrer")), at ("entree"), C (w.areaId == "karn", tag + "dans Karn");
	must ("interagir", use (1, "coffre_entree", "ouvrir")), go ("nord", "hall");
	must ("interagir", use (2, "dorin", "parler")), wont ("interagir", use (1, "treuil", "tourner")), wont ("deplacer", "{\"vers\":\"nord\"}");
	go ("ouest", "galerie");
	for (int i = 0; i < 4 && w.turn < 0 && !w.flag ("braisillons"); i++) w.call ("deplacer", "{\"case\":[6,4]}");
	C (w.turn >= 0, tag + "les braisillons bondissent");
	if (!battle ("galerie", "")) return 2;
	must ("interagir", use (1, "wagonnet", "fouiller")), go ("est", "hall");
	if (how.side) {
		go ("est", "archive"), must ("interagir", use (2, "lutrin", "lire")), must ("interagir", use (2, "carnet", "lire")), must ("interagir", use (2, "coffre_bouche", "bonne_reponse"));
		go ("nord", "tombe");
		if (how.talk) must ("interagir", use (1, "roi_karn", "rendre_hommage"));
		else { must ("interagir", use (1, "roi_karn", "arracher_le_lingot")), C (w.turn >= 0, tag + "les gardes se lèvent"); if (!battle ("tombe", "")) return 2; }
		C (has ("lingot"), tag + "le lingot");
		go ("sud", "archive"), go ("ouest", "hall"), go ("ouest", "galerie"), go ("nord", "forge");
		for (int i = 0; i < 30 && has ("lingot"); i++) { w.call ("interagir", use (1, "enclume", "forger_une_lame")); w.ev.clear (); if (w.hero (1)->hp < 5) w.hero (1)->hp = 5; }
		C (w.hero (1)->weapon == "lame_givre" && w.hero (1)->held[0] == "h_frostblade", tag + "la lame de givre est dans sa main");
		go ("sud", "galerie"), go ("est", "hall");
		for (Actor *a : w.heroes ()) if (a->has ("baume")) must ("utiliser_objet", str ("{\"joueur\":%d,\"objet\":\"baume\"}", a->player));
	}
	must ("interagir", use (1, "treuil", "tourner")), go ("nord", "seuil");
	wont ("interagir", use (1, "descente", "descendre")), wont ("interagir", use (1, "source", "se_reposer"));
	if (how.talk) must ("interagir", use (2, "ysaure", "montrer_le_medaillon")); else if (!battle ("ysaure", players > 1 ? "\"ysaure\",\"marteleur\"" : "\"ysaure\"")) return 2;
	C (w.flag ("ysaure_reglee") > 0, tag + "Ysaure ne barre plus la route");
	must ("interagir", use (1, "source", "se_reposer")), C (w.hero (1)->level == 4 && (int) w.heroes (true).size () == players, tag + "la source : niveau 4");
	must ("interagir", use (1, "descente", "descendre")), at ("antre");
	must ("interagir", use (1, "dragon", "parler")), wont ("terminer", "{\"issue\":\"alliance\"}");
	std::string path = "";
	if (!battle ("dragon", "\"dragon\"")) return 2;
	C (w.flag ("fini") > 0 && w.turn < 0, tag + "le combat du dragon a une fin");
	bool foes = false; for (Actor *a : w.here ()) foes |= a->side == "foes" && a->up () && !a->hidden;
	C (!foes, tag + "plus d'ennemi debout dans l'antre");
	must ("interagir", use (w.heroes (true)[0]->player, "faille", "remonter")), at ("village");
	const char *end = w.flag ("dragon_ami") ? "alliance" : w.flag ("dragon_dort") ? "sommeil" : "victoire";
	if (log) *log += end;
	must ("terminer", str ("{\"issue\":\"%s\"}", end)), C (w.ended == end, tag + "la fin : " + w.ended);
	return lost;
}

static void camera (Check &C)	// un clic retombe sur la case qu'on voit, et les coins de l'écran sont dessinés, dans les deux vues
{
	for (float deg : { 85.f, 58.f }) for (float fov : { 0.f, 38.f, 70.f }) {
		kv::View v;
		v.at = { 24, 0, 13 }, v.yaw = 0, v.pitch = deg * kv::PI / 180, v.half = 5, v.fov = fov * kv::PI / 180;
		kv::G.begin (v, kv::Light ());
		float off = 0; bool seen = true;
		for (float x : { 0.f, 400.f, 1280.f }) for (float y : { 0.f, 500.f, 720.f }) { kv::v3 g = kv::G.ground (x, y); kv::v2 q = kv::G.project (g); off = std::max (off, hypotf (q.x - x, q.y - y) + fabsf (g.y)), seen &= kv::G.visible (g, .5f); }
		kv::v2 c = kv::G.project (v.at);
		C (off < .5f && seen && hypotf (c.x - 640, c.y - 360) < .5f, str ("caméra à %.0f degrés, champ %.0f : %.2f points d'écart", deg, fov, off));
	}
}

int selftest (Table &t, std::string &rep)
{
	Check C { rep };
	D.seed (getenv ("GR_SEED") ? atoi (getenv ("GR_SEED")) : 4242);
	camera (C), engine (C), content (C, t), party (C, t), refusals (C, t);
	if (t.id == "corbeaux") for (int i = 0; i < 12; i++) story (C, t, i % 3 == 0);
	if (t.id == "braise") for (int k = 0, won = 0; k < 40; k++) {	// de deux à six joueurs, toutes les façons de jouer
		std::string log;
		int lost = braise (C, t, 2 + k % 5, { k % 2 == 0, k % 3 != 0, k % 4 < 2, k % 8 == 5 }, &log);
		won += lost < 2;
		if (getenv ("BALANCE")) rep += str ("%d joueurs, %s : ", 2 + k % 5, lost == 2 ? "PERDU" : lost ? "secourus" : "gagné") + log + "\n";
		if (k == 39) C (won >= 28, str ("l'aventure se gagne le plus souvent : %d fois sur 40", won));
	}
	rep += str ("grimoire : %d vérifications\n", C.n);
	return C.bad;
}

}
