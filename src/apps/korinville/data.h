// data.h -- Korinville : ce que contient le jeu (bâtiments, cultures, quêtes, collections…). Les identifiants des
// bâtiments sont les noms des modèles : c'est ce que garde la sauvegarde, l'ordre des tables peut donc changer.
#pragma once
#include <stdint.h>

namespace kv {

const char *tr (const char *fr);	// lang.cpp : la traduction d'un texte (le source est en français)

enum Cat { HOUSE, SHOP, FIELD, FACTORY, CIVIC, WONDER, DECOR, STORE, ROAD, FIXED, NCAT };
enum Ground { GRASS = 0, ROADG = 1, PAVED = 2, SOIL = 3, DIRT = 4, BALLAST = 5, LAWN = 6, TARMAC = 7, PLANKS = 8 };
enum Mat { WOOD, BRICK, GLASS, STEEL, NMAT };

struct Def {
	const char *id, *name, *desc;
	uint8_t cat, w, d, level;
	int cost, gems;		// l'un ou l'autre
	int pop;		// habitants (maison), habitants demandés pour ouvrir (commerce), places (service public)
	int pay, time, xp;	// ce que rapporte une récolte, en combien de secondes ; xp
	int goods;		// marchandises demandées (commerce, usine) ou stockées (réserve)
	uint8_t hits;		// coups de marteau pour bâtir
	int16_t mats[NMAT];
	uint8_t ground;
	int8_t bonus;		// décor : % aux voisins ; service, merveille : % à toute la ville
	uint8_t radius;
	int8_t out;		// usine : la matière produite
	uint8_t outN;
	bool h () const { return w <= 3 && level < 13 ; }	// (une cheminée qui fume)
};
extern const Def DEFS[];
extern const int NDEFS;
int defOf (const char *id);

struct Crop { const char *id, *name; int level, cost, goods, time, xp; };
extern const Crop CROPS[];
extern const int NCROPS;

struct Trip { const char *name, *place; int level, coins, goods, time; int rCoins, rGoods, rXp, rMat, rMatN, rPermit; };
extern const Trip TRAINS[], SHIPS[];
extern const int NTRAINS, NSHIPS;

struct CollItem { const char *model, *name; };
struct Collection { const char *name; int source; CollItem it[5]; int coins, xp, gems, permits, energy; };
extern const Collection COLLS[];
extern const int NCOLLS;
enum Source { SRC_HOUSE, SRC_SHOP, SRC_CROP, SRC_TRAIN, SRC_SHIP, SRC_WILD, SRC_FACTORY, SRC_CIVIC };

enum Goal { G_PLACE, G_PLACECAT, G_COLLECT, G_SUPPLY, G_PLANT, G_HARVEST, G_CROP, G_LEVEL, G_POP, G_ROAD, G_EXPAND, G_TRAIN, G_SHIP, G_UPGRADE,
	G_COLLECTION, G_ORDER, G_CLEAR, G_MAKE, G_EARN, G_GIFT, G_BUILT };
struct Task { uint8_t kind; const char *what; int n; const char *text; };
struct Quest { uint8_t who; uint8_t level; const char *title, *say; Task t[3]; int coins, xp, gems, permits, energy; };
extern const Quest QUESTS[];
extern const int NQUESTS;
struct Person { const char *model, *name, *role; uint32_t col; };
extern const Person PEOPLE[];
enum { NPEOPLE = 5 };

struct Medal { const char *icon, *name, *text; int stat; int64_t n[3]; };
extern const Medal MEDALS[];
extern const int NMEDALS;
enum Stat { S_COLLECT, S_HARVEST, S_SUPPLY, S_BUILT, S_EARNED, S_POP, S_EXPAND, S_TRAIN, S_SHIP, S_ORDER, S_CLEAR, S_COLL, S_UPGRADE, S_GIFT, S_MAKE, S_WONDER, S_PLAYED, S_COMBO, NSTAT };

struct Rank { const char *name; int pop, gems; };
extern const Rank RANKS[];
extern const int NRANKS;

int xpFor (int level);	// l'expérience pour passer au niveau suivant
constexpr int MAXLEVEL = 50;

}
