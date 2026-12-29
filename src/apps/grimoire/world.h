// world.h -- Grimoire : l'état du jeu et ses règles. Le moteur fait autorité : tout changement passe par un outil (tools.cpp),
// qui vérifie, applique, et décrit ce qui se voit par des événements (Ev) que la scène joue ensuite (stage.cpp).
// Tout ce qui est propre à un jeu vient de ses fichiers : game.json, rules.json, areas/*.json (docs/GRIMOIRE.md).
#pragma once
#include <algorithm>
#include <deque>
#include <set>
#include "core.h"

namespace gr {

struct Cell { int x = 0, y = 0; bool operator== (const Cell &o) const { return x == o.x && y == o.y; } bool operator< (const Cell &o) const { return y != o.y ? y < o.y : x < o.x; } };
inline int dist (Cell a, Cell b) { int dx = a.x > b.x ? a.x - b.x : b.x - a.x, dy = a.y > b.y ? a.y - b.y : b.y - a.y; return dx > dy ? dx : dy; }

struct Actor {
	std::string id, name, model, kind, side, area, weapon, voice, mimic, def, role;	// kind : hero, npc, monster ; side : heroes, foes, neutral ; def : son entrée dans rules.json
	int player = 0;		// la place à table d'un héros (1 à 8)
	Cell at;
	float face = 0;
	int hp = 1, hpMax = 1, armor = 10, level = 1, speed = 6;
	std::map<std::string, int> abil, res;
	std::vector<std::string> profs, items, spells, held, conditions;
	bool hidden = false, dead = false, down = false, stable = false;
	int saveOk = 0, saveKo = 0;
	int big = 0;		// ce qu'il occupe autour de sa case (1 : trois cases sur trois)
	bool acted = false; int moved = 0;	// le tour de combat en cours
	int tests = 0, passed = 0, kills = 0, dealt = 0, taken = 0, spoke = 0;	// pour le condensé du MJ et le bilan
	int stamp = 0;		// le rang de sa dernière parole : le plus petit parle ensuite
	bool up () const { return !dead && !down; }
	bool has (const std::string &item) const { for (auto &i : items) if (i == item) return true; return false; }
};

inline int gap (const Actor &a, const Actor &b) { return std::max (&a == &b ? 0 : 1, dist (a.at, b.at) - a.big - b.big); }	// de bord à bord

struct Object {
	std::string id, name, area;
	Cell at; int w = 1, h = 1;
	bool open = false, locked = false, hidden = false, gone = false;
	const Val *def = nullptr;
};
struct Zone { std::string id, area; int x = 0, y = 0, w = 1, h = 1; bool hidden = false, fired = false, known = false; const Val *def = nullptr; bool in (Cell c) const { return c.x >= x && c.y >= y && c.x < x + w && c.y < y + h; } };

struct Tile { char ch = ' '; bool block = false; };
struct Area {
	std::string id;
	std::shared_ptr<Json> j;
	int sw = 16, sh = 9, gw = 1, gh = 1;		// la taille d'une scène, en cases ; la grille des scènes
	std::vector<std::string> grid;			// l'id de chaque scène ("" : rien)
	std::vector<Tile> tiles;
	int w () const { return sw * gw; }
	int h () const { return sh * gh; }
	std::string sceneAt (Cell c) const { return c.x < 0 || c.y < 0 || c.x >= w () || c.y >= h () ? "" : grid[(size_t) (c.y / sh * gw + c.x / sw)]; }
	bool origin (const std::string &scene, Cell &o) const { for (size_t i = 0; i < grid.size (); i++) if (grid[i] == scene) { o = { (int) i % gw * sw, (int) i / gw * sh }; return true; } return false; }
	const Val &scene (const std::string &s) const { return (**j)["scenes"][s.c_str ()]; }
	const Val *legend (char c, const Val &common) const;
};

// ce qui se voit et s'entend, dans l'ordre
enum EvKind { E_SAY, E_AREA, E_SCENE, E_WALK, E_SPAWN, E_REMOVE, E_FACE, E_ANIM, E_DICE, E_ATTACK, E_HP, E_DOWN, E_OPEN, E_SHOW, E_REVEAL, E_FX, E_SOUND, E_GIVE, E_TOAST, E_CHOICES, E_VOTE, E_COMBAT, E_TURN, E_LIGHT, E_QUEST, E_END };
struct Walk { std::string who; std::vector<Cell> path; };
struct Ev {
	EvKind k;
	std::string who, to, text, extra;	// (selon k : voir stage.cpp)
	int a = 0, b = 0, c = 0;
	bool ok = false, crit = false, ranged = false;
	Cell at;
	std::vector<Walk> walks;
	std::vector<Die> dice;
	std::vector<std::string> list;
	int voice = 0;			// E_SAY : la voix demandée d'avance (speech.h)
};

struct Note { int id = 0; std::string type, text; int player = 0; };	// ce que le MJ retient : decision, joueur, fait
struct Quest { std::string id, name; bool done = false, shown = false; };

struct Vote {			// une proposition pour tout le groupe : l'auteur compte pour un oui
	bool open = false; int by = 0;
	std::string what, heard, words, tool, args;	// tool, args : ce que le moteur fera si c'est oui
	std::map<int, int> votes;			// joueur -> 1, -1, 0 (s'abstient)
};

struct Reply {			// la réponse d'un outil
	bool ok = true;
	std::string err;
	std::vector<std::pair<std::string, std::string>> f;	// nom -> JSON
	std::vector<std::string> tell;				// ce que le moteur apprend au MJ
	void num (const char *k, double v), txt (const char *k, const std::string &v), yes (const char *k, bool v), raw (const char *k, const std::string &j) { f.push_back ({ k, j }); }
	bool fail (const std::string &e) { ok = false, err = e; return false; }
	std::string json () const;
};

struct World {
	const Files *files = nullptr;
	Json game, rules;
	std::map<std::string, std::shared_ptr<Area>> areas;
	std::string areaId, sceneId, light;
	std::deque<Actor> actors;		// (deque : un ajout ne déplace pas les autres)
	std::vector<Object> objects;
	std::vector<Zone> zones;
	std::map<std::string, double> flags;
	std::set<std::string> visited;		// « zone/scène »
	std::vector<Note> notes; int noteId = 0;
	std::vector<Quest> quests;
	std::vector<std::string> order; int turn = -1, round = 0;	// le combat (turn < 0 : aucun)
	std::string ended, waiting;		// l'issue de la partie ; à qui le MJ a donné la parole (0 : tous)
	std::deque<Ev> ev;
	double played = 0;
	bool wounded = false;		// le MJ a déjà blessé quelqu'un lui-même depuis la dernière parole
	std::string heard;			// la dernière parole d'un joueur (« words » : une énigme se juge ici, pas chez le MJ)
	std::deque<std::string> told;		// ce que les personnages viennent de dire (outil parler)

	int speaker = 0, speeches = 0;		// qui vient de parler (0 : personne) ; le compte des paroles
	std::string called;			// le héros que le MJ interroge dans sa dernière question
	Vote vote; bool agreed = false;		// agreed : le groupe vient de dire oui, le MJ peut agir pour tous

	bool load (const Files &f, std::string &err);				// le jeu, sans partie
	bool start (const std::vector<std::string> &heroes, std::string &err);	// une partie neuve : l'id des héros, dans l'ordre des joueurs
	bool save (const std::string &path) const;
	bool resume (const std::string &path, std::string &err);
	void show ();								// refait la scène à l'écran

	Area *area () { auto i = areas.find (areaId); return i == areas.end () ? nullptr : i->second.get (); }
	const Area *area () const { return const_cast<World *> (this)->area (); }
	Actor *actor (const std::string &idOrName);		// (tolérant : id, nom, « joueur 2 »)
	Actor *hero (int player);
	Object *object (const std::string &idOrName);
	std::string handOver (const Actor &h);	// h parle : si le héros dont c'est le tour a déjà agi, son tour finit ; -> la réponse, ou ""
	Actor *current ();					// à qui de jouer, en combat
	std::vector<Actor *> heroes (bool upOnly = false), here ();
	bool inScene (Cell c) const { const Area *a = area (); return a && a->sceneAt (c) == sceneId; }
	std::string itemName (const std::string &id) const;
	double flag (const std::string &f) const { auto i = flags.find (f); return i == flags.end () ? 0 : i->second; }
	bool when (const Val &v, const Actor *who = nullptr) const;	// une condition d'un jeu (absente : vraie)

	// la vie du groupe (party.cpp)
	void spoken (Actor &h);
	Actor *nextUp ();
	int whoseTurn ();				// à qui est la parole
	std::string hint ();
	std::vector<Actor *> voters ();
	bool askVote (Actor &by, const std::string &what, const std::string &tool, const std::string &args, Reply &r);
	static int ballot (const std::string &text);
	bool cast (int player, int voice, const std::string &words, Reply &r);
	void closeVote (Reply &r);
	std::vector<std::pair<std::string, Cell>> decor () const;
	bool decorAt (const Actor *a, const std::string &name, Cell &c) const;
	std::string beside (const Actor &a) const;
	static std::string way (const std::string &text);	// « vers l'est » -> est
	std::string understand (Actor &h, const std::string &text);
	bool walkTo (Actor &a, Cell to, int reach, Reply &r);

	// les outils (tools.cpp)
	std::string toolsJson (const char *style) const;	// « openai » (Mistral) ou « anthropic »
	std::string call (const std::string &tool, const std::string &args);	// -> JSON, ne lève jamais
	bool endsTurn = false;			// l'outil appelé rend la parole aux joueurs

	std::string sceneJson (bool full) const;	// ce que voit le MJ
	std::string canDo () const;			// ce que l'outil interagir permet ici et maintenant : « id (action, action) »
	std::string partyJson () const;
	std::string mimicOf (const Actor &a) const;	// comment le MJ l'imite (mimic.h) : ce que dit le jeu, sinon son choix
	struct Slot { std::string id; int n; };
	std::vector<Slot> bag (const Actor &a, bool quest = false) const;	// son sac sans ce qu'il a en main, le même objet sur une case ; quest : ses objets de quête, qui n'en prennent pas
	int bagSize () const { return (*rules)["bag"].asInt (0); }	// (0 : sans limite)
	bool room (const Actor &a, const std::string &item) const;
	Actor *stow (Actor *h, const std::string &item, Reply &r);	// range un objet trouvé : chez lui, sinon chez un compagnon qui a de la place
	std::string bags () const;			// ce que chacun a en main et dans son sac, en une phrase par héros
	std::string owns (const char *when) const;	// après un refus : qui porte les objets que la condition demande
	double bagsUntil = 0;				// les sacs s'affichent sur la table jusque-là (temps de jeu)
	std::string digest () const;			// le condensé : statistiques, décisions, comportement des joueurs

	// les règles
	double var (const Actor *a, const std::string &n, const std::string &abil, bool prof) const;
	Roll roll (const Actor *a, const std::string &expr, const std::string &abil = "", bool prof = false, int adv = 0, int mult = 1) const;
	std::string expr (const char *name, const char *def) const { return (*rules)["expr"][name].asStr (def); }
	bool free (Cell c, const Actor *me = nullptr, bool throughAllies = false) const;
	std::vector<Cell> path (const Actor &a, Cell to, int reach, bool allies, const std::string &scene2 = "") const;	// reach : s'arrêter à cette distance
	bool sight (Cell a, Cell b) const;
	bool test (Actor &a, const std::string &skill, int dc, int adv, const std::string &why, Reply &r);
	bool attack (Actor &a, Actor &t, const std::string &weapon, int adv, Reply &r);
	void hurt (Actor &t, int n, const std::string &type, Actor *by, Reply &r);
	void heal (Actor &t, int n, Reply &r);
	void die (Actor &t, Actor *by, Reply &r);
	void level (Actor &h, int n, Reply &r);	// jusqu'au niveau n : rules.json, « levels » du héros
	void restHero (Actor &h, bool revive, Reply &r);
	bool addCondition (Actor &t, const std::string &c);
	void run (const Val &effects, Actor *who, Object *obj, Reply &r, int depth = 0);	// les effets écrits dans le jeu
	bool enter (const std::string &areaId_, const std::string &scene, Reply &r, bool snap = false);
	bool moveGroup (Actor &lead, Cell to, int reach, const std::string &scene2, Reply &r);
	bool moveOne (Actor &a, Cell to, int reach, int maxSteps, Reply &r);
	void combatStart (Reply &r), combatNext (Reply &r), combatCheck (Reply &r), foeTurn (Actor &a, Reply &r);
	void setFlag (const std::string &f, double v, Reply &r);
	Actor *spawn (const Val &d, Cell o, Reply *r);
	void loadArea (const std::string &id, std::string &err, bool fresh);
	Ev &emit (EvKind k, const std::string &who = "") { ev.push_back (Ev ()); ev.back ().k = k, ev.back ().who = who; return ev.back (); }
private:
	std::set<std::string> populated;	// les zones dont les habitants et les objets sont placés
	void populate (Area &a);
	bool step (Actor &a, Cell c, Reply &r);	// -> faux : quelque chose arrête la marche
	void place (Actor &a, const Val &def);
	friend struct Tools;
};

}
