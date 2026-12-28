// city.h -- Korinville : la ville, ses règles et sa sauvegarde. Rien de graphique ici : le jeu (game.cpp) agit par ces
// fonctions et lit les événements (ev) ; le robot d'équilibrage (tools/korinville/bot.cpp) fait de même.
#pragma once
#include <string>
#include <vector>
#include "data.h"
#include "gfx.h"

namespace kv {

constexpr int PLOT = 8, PW = MAPW / PLOT, PH = MAPH / PLOT;	// les terrains à acheter
constexpr int RAILX = 2;		// la voie ferrée, du nord au sud, à l'ouest
constexpr int AVENUE = 36;		// l'avenue d'origine, de la gare au port

enum State : uint8_t { SITE, IDLE, RUN, READY, WAIT };	// WAIT : une merveille attend ses matériaux

struct Bld {
	int def = 0, x = 0, z = 0, rot = 0;
	State st = IDLE;
	int hits = 0, stage = 0, stars = 1, crop = -1, variant = 0;
	double t0 = 0, t1 = 0;		// début et fin de la durée en cours (horloge du jeu)
	bool road = false;		// (calculé) une route le touche
	int deco = 0;			// (calculé) % des décorations voisines
	float pop = 0;			// (affichage) animation : apparition, clic
	int w () const { return rot & 1 ? DEFS[def].d : DEFS[def].w; }
	int d () const { return rot & 1 ? DEFS[def].w : DEFS[def].d; }
	const Def &D () const { return DEFS[def]; }
	v3 mid () const { return { x + w () * 0.5f, 0, z + d () * 0.5f }; }
	bool done () const { return st != SITE && st != WAIT; }
};

enum EvKind { E_COINS, E_GOODS, E_XP, E_ENERGY, E_GEMS, E_PERMIT, E_MAT, E_POP, E_ITEM, E_LEVEL, E_QUEST, E_HIT, E_BUILT, E_PLACED, E_SOLD, E_CLEARED, E_SUPPLY,
	E_PLANT, E_UPGRADE, E_COMBO, E_MEDAL, E_RANK, E_EXPAND, E_TRIP, E_TRIPBACK, E_NO };
struct Ev { EvKind k; v3 p; int n; int a; std::string s; };	// a : matière, collection * 8 + objet…

struct QuestRun { int q; int n[3]; };
struct TripRun { int id = -1; double t0 = 0, t1 = 0; bool back () const { return id >= 0 && t1 <= 0; } };
struct Order { int who = 0, goods = 0, mat = -1, matN = 0, coins = 0, xp = 0, gems = 0, permits = 0; double ready = 0; };

struct City {
	std::string name = "Korinville";
	uint32_t seed = 1;
	double clock = 0;		// secondes de jeu, hors-ligne compris
	double played = 0;
	double realAt = 0;		// l'heure du monde à la dernière sauvegarde (0 : inconnue)
	int64_t coins = 0;
	int goods = 0, gems = 0, permits = 0, level = 1, xp = 0, energy = 0;
	double energyT = 0;
	int mats[NMAT] = { 0, 0, 0, 0 };
	bool relax = false;		// énergie illimitée
	std::vector<Bld> b;		// (un trou : def < 0)
	std::vector<uint8_t> plots;	// PW x PH : à nous
	std::vector<uint8_t> cleared;	// cases défrichées
	std::vector<uint8_t> roads;	// cases de route
	std::vector<uint8_t> questDone;	// par rang dans QUESTS
	std::vector<QuestRun> quests;	// en cours
	std::vector<uint8_t> items;	// NCOLLS * 5
	std::vector<int> collDone;
	int64_t stats[NSTAT] = {};
	uint8_t medals[32] = {};
	std::vector<Order> orders;
	TripRun train, ship;
	int rank = 0, expansions = 0, tuto = 0;
	int day = 0, streak = 0;	// bonus du jour : dernier jour servi, série
	double balloonAt = 90;
	std::vector<int> histPop; std::vector<float> histCoins; double histAt = 0;
	uint8_t snd = 7, mus = 5;	// (réglages gardés avec la ville)

	// dérivé
	std::vector<int16_t> at;	// case -> bâtiment, -1
	std::vector<uint8_t> water;	// 1 : eau ou plage
	std::vector<float> shore;	// (fine) distance au rivage
	int popul = 0, popCap = 0, goodsCap = 0, bonus = 0;
	bool dirtyMap = true;		// les textures sont à refaire
	int combo = 0; double comboT = 0;
	std::vector<Ev> ev;
	std::string why;		// pourquoi la dernière action a échoué
	Rng rng;

	void fresh (const std::string &nm, uint32_t sd);
	void tick (double dt);
	void refresh ();		// recalcule le dérivé
	std::string save () const;
	bool load (const std::string &s);
	void offline (double secs);

	int energyMax () const { return 30 + 2 * level; }
	int wild (int x, int z) const;	// 0, ou 1..6 arbre, 7..9 rocher
	bool inside (int x, int z) const { return x >= 0 && z >= 0 && x < MAPW && z < MAPH; }
	bool owned (int x, int z) const { return inside (x, z) && plots[(size_t) (z / PLOT * PW + x / PLOT)]; }
	bool isRoad (int x, int z) const { return inside (x, z) && roads[(size_t) (z * MAPW + x)]; }
	int bAt (int x, int z) const { return inside (x, z) ? at[(size_t) (z * MAPW + x)] : -1; }
	int count (int def, bool doneOnly = false) const;

	// ce qu'on peut faire ; false : why dit pourquoi
	bool canPlace (int def, int x, int z, int rot, int ignore = -1);	// (les arbres et les rochers ne gênent pas : clearLot)
	int wildIn (int def, int x, int z, int rot) const;	// combien il y en a sous le bâtiment
	bool clearLot (int def, int x, int z, int rot);		// les déblayer, une énergie chacun
	bool afford (int def);
	bool unlocked (int def) { return DEFS[def].level <= level; }
	int limit (int def) const;	// combien on peut en bâtir (0 : sans limite)
	int bestRot (int def, int x, int z) const;
	int place (int def, int x, int z, int rot, int variant = 0);	// -> indice, -1 ; route : 0
	bool move (int i, int x, int z, int rot);
	bool sell (int i);
	bool unroad (int x, int z);
	bool act (int i);		// le geste principal : marteler, encaisser, récolter, livrer
	bool plant (int i, int crop);
	bool supply (int i);
	bool stageMats (int i);		// apporter les matériaux de l'étape suivante d'une merveille
	bool upgrade (int i);
	int64_t upgradeCost (const Bld &q, int m[NMAT]) const;
	int upgradeLevel (const Bld &q) const { return q.D ().level + (q.stars == 1 ? 2 : 6); }
	bool speedUp (int i);
	int speedCost (double left) const { return left <= 0 ? 0 : 1 + (int) (left / 900); }
	bool clear (int x, int z);
	bool plotForSale (int px, int pz) const;
	int64_t plotCost (int &permit) const;
	bool buyPlot (int px, int pz);
	bool tripStart (bool isShip, int id);
	bool tripCollect (bool isShip);
	bool orderFill (int i);
	void orderDrop (int i);
	bool questReady (const QuestRun &q) const;
	int questCount (const QuestRun &q, int t) const;
	bool questClaim (int i);
	bool collReady (int c) const;
	bool collTrade (int c);
	bool dailyReady (int today) const { return today > day; }
	void daily (int today);		// sert le bonus du jour
	int dailyGift (int k, int &what) const;	// le contenu du jour k (0..6) : what 0 pièces 1 marchandises 2 énergie 3 permis 4 gemmes
	void balloonGift (v3 p);
	bool buyEnergy ();
	bool buyMat (int m, int n);
	int incomeOf (const Bld &q) const;	// ce que rapportera la récolte, bonus compris
	int outputOf (const Bld &q) const;	// matières d'une usine
	int popOf (const Bld &q) const;

	void gain (EvKind k, int64_t n, v3 p, int a = 0);
	void addXp (int n, v3 p);
	void goal (int kind, const char *what, int n = 1);
private:
	bool no (const char *t) { why = tr (t); return false; }
	bool useEnergy (v3 p);
	void drop (int source, v3 p, float chance);
	void questFeed ();
	void medalCheck ();
	Order newOrder ();
	void start (Bld &q);
	void bumpCombo (v3 p, int pay);
};

const char *matName (int m);
const char *matIcon (int m);

}
