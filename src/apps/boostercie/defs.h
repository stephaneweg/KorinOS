// defs.h -- Booster & Cie : ce que le jeu contient (tables dans defs.cpp). Les textes sont en français, traduits par tr ().
#pragma once
#include <stdint.h>

namespace kv {

const char *tr (const char *fr);
void sfx (const char *n);

constexpr int GW = 30, GH = 22, OX = 24, OZ = 20;	// la grille du complexe, et sa place dans le monde du moteur
constexpr int DOOR = 14;				// l'entrée : les cases DOOR et DOOR + 1 du devant
constexpr float DAYLEN = 300;				// une journée de 10 h à 22 h, en secondes

// ce qu'un meuble vend ou fait ; les trois postes de l'imprimerie se suivent
enum Fam { F_NONE, P_BOOST, P_START, P_ACC, P_SINGLE, P_GOODS, F_PLAY, F_SNACK, M_PRESS, M_CUT, M_PACK, NFAM };
enum Cat { K_SHOP, K_PLAY, K_SNACK, K_PRESS, K_STUDIO, K_DECOR, NCAT, K_HIDDEN };
enum Pose { PO_IDLE, PO_WALK, PO_SIT, PO_PLAY, PO_CHEER, PO_DANCE, PO_HIT, PO_DRIVE, PO_WORK, PO_CARRY, PO_EATSIT, PO_THROW, PO_SAD, PO_WAVE, PO_EAT, PO_CARDS, PO_DRAW, PO_LOOK, PO_SHAKE, PO_RUN };
enum Seat { S_NONE, S_FRONT, S_TWO, S_PAIR, S_FOUR, S_FILM, S_BENCH, S_COUNTER, S_MACH, S_DESK };
enum Flag { FL_WALL = 1, FL_RUG = 2, FL_BIN = 4, FL_FOOD = 8, FL_DRINK = 16, FL_WATCH = 32, FL_BIG = 64, FL_SAFE = 128, FL_SHOP = 256 };

struct Def {
	const char *id, *name, *text;
	int cat, fam, w, d, level, cost;
	int fun, price; float dur;	// attrait (0 à 100), prix, durée en secondes
	int cap;			// ce que le rayon contient ; ce qu'une machine traite en une fois
	int noise, beauty;		// bruit et charme autour (rayon 3)
	int seat, pose;
	int flags;
	float power;			// ce qu'il coûte par jour en courant et en entretien, en part de son prix
};
extern const Def DEFS[]; extern const int NDEFS;
int defOf (const char *id);

struct FamDef { const char *name; uint32_t col; const char *icon; float margin; };	// margin : ce qui reste une fois l'article acheté au grossiste
extern const FamDef FAMS[NFAM];

// les pièces du complexe : quatre lieux, qui s'agrandissent
enum Zone { Z_SHOP, Z_PLAY, Z_STUDIO, Z_PRESS, NZONES };
struct RoomDef { const char *name, *text; int x, z, w, d, cost, level, star, zone, needs; };	// needs : bits des pièces dont une est voulue
constexpr int NROOMS = 9;
enum { R_SHOP, R_STUDIO, R_PRESS, R_PLAY, R_SHOP2, R_PLAY2, R_STUDIO2, R_PRESS2, R_ARENA };
extern const RoomDef ROOMS[NROOMS];
extern const char *const ZONES[NZONES];
struct StyleDef { const char *name; int cost, level, beauty; };
constexpr int NFLOORS = 14, NWALLS = 10;
extern const StyleDef FLOORS[NFLOORS], WALLS[NWALLS];

// les publics : ce qu'ils aiment, rayon par rayon
enum { G_NEW, G_PARENT, G_PRO, G_CREA, G_COLLECTOR, G_SPEC, NTYPES };
struct TypeDef { const char *name, *likes, *hates; float fam[8]; float money, patience, hunger, dirt; float intent[3]; int star; const char *models[5]; };	// fam : P_BOOST à F_PLAY ; intent : grand public, compétition, collection
extern const TypeDef TYPES[NTYPES];
extern const char *const FIRST[]; extern const int NFIRST;

// les habitués : on les reconnaît, leur histoire avance avec leurs visites
constexpr int NREGS = 10;
struct RegDef { const char *name; int type; const char *model; int variant; const char *line[4]; };	// line : à la 1re, 4e, 9e et 16e visite
extern const RegDef REGS[NREGS];

// l'équipe
enum { T_SELL, T_PRINT, T_CONCEPT, T_ARTIST, T_REF, T_COURIER, T_GUARD, NTRADES };
struct TradeDef { const char *name, *text, *model; int wage, level; };
extern const TradeDef TRADES[NTRADES];
struct TraitDef { const char *name, *text; };
constexpr int NTRAITS = 8;
extern const TraitDef TRAITS[NTRAITS];

// les extensions : une direction (thème, intention, touche, ambition), puis ce que l'équipe en fait
constexpr int NTHEMES = 10, NINTENTS = 3, NTOUCHES = 6, NNOUNS = 6, NSUFFIX = 18, NPAPERS = 3;
struct ThemeDef { const char *name, *icon; uint32_t col, col2; const char *noun[NNOUNS]; const char *title[4]; };
struct IntentDef { const char *name, *text, *icon; float w[3]; };	// w : ce qui compte pour la note : plaisir, dessins, équilibre
struct TouchDef { const char *name, *text, *icon; int8_t with[NINTENTS]; float fun, art, bal, hype, cost; };
struct PaperDef { const char *name, *text; float cost, price, art; int level; };
extern const ThemeDef THEMES[NTHEMES];
extern const IntentDef INTENTS[NINTENTS];
extern const TouchDef TOUCHES[NTOUCHES];
extern const char *const SUFFIX[NSUFFIX];
extern const PaperDef PAPERS[NPAPERS];
extern const uint8_t MATCH[NTHEMES][NINTENTS];		// 0 bizarre à 3 évident
struct FindDef { const char *text; int trade; float fun, art, bal, hype, str; };	// une trouvaille de l'équipe : %s l'auteur, %s la carte
extern const FindDef FINDS[]; extern const int NFINDS;
struct Choice { const char *text, *result; float days, fun, art, bal, hype; int cost; };	// cost : en centièmes du budget
struct Dilemma { const char *who, *text; Choice c[2]; };
extern const Dilemma DILEMMAS[]; extern const int NDILEMMAS;

// la vie des cartes : ce qu'on raconte, et ce qu'on en fait
enum When { N_ANY, N_STRONG, N_LOVED, N_FLOP, N_OLD, N_SHORT, N_UNSOLD, N_NEW, N_BANNED, N_CULT, N_MISPRINT };
enum CardState { C_NEW, C_PLAYED, C_DOMIN, C_CULT, C_TIRED, C_FLOP, C_BANNED, C_LEGEND, C_MISPRINT, NCARDSTATES };
struct Answer { const char *text, *result; float rep, fame, buzz; int money, state, ideas; };	// money : en centièmes de la recette d'un jour ; state : ce que la carte devient (-1 : rien)
struct Story { int when, who, star; const char *text; Answer a[2]; };
extern const Story STORIES[]; extern const int NSTORIES;
extern const char *const CARDSTATES[NCARDSTATES];

// objectifs, quêtes, médailles : un compteur (St) ou un état (>= S_STATE)
enum Stat {
	ST_SALES, ST_BOOST, ST_COLLECT, ST_REFILL, ST_REPAIR, ST_CLEAN, ST_GUESTS, ST_GAMES, ST_EARNED, ST_PLACED, ST_HIRED, ST_EXTS, ST_HITS, ST_EVENTS, ST_UPGRADES, ST_DAYS, ST_HAPPY, ST_WEEKS, ST_ORDERS, ST_PRINTED,
	ST_SNACKS, ST_DECOR, ST_ROOMS, ST_STORIES, ST_CULTS, ST_SINGLES, ST_DROPPED, ST_SERVED, ST_CHAMPS, ST_TABLES, ST_FINALS, ST_CAUGHT, ST_MISPRINTS, ST_COUNTERS = 40,
	S_TABLES, S_DAYGUESTS, S_DAYMONEY, S_RATING, S_STAFF, S_BESTEXT, S_LEVEL, S_HAVE, S_BEAUTY, S_STAR, S_COMBO, S_ROOM, S_DAYBOOST, S_MATCHES, S_REGULARS, S_SHELVES, S_STOCK
};
struct Goal { int stat; const char *what; int64_t n; const char *text; };
struct StarDef { const char *name, *text; Goal g[5]; };
extern const StarDef STARS[5];		// STARS[k] : les objectifs qui mènent à l'étoile k + 1 (le premier : vide)

struct PersonDef { const char *name, *role, *model; int variant; };
enum { W_NADIA, W_LEA, W_VICTOR, W_INES, W_SAM, W_BRUNO, W_ROSA, W_MARCEL, W_TOM, NPEOPLE };
extern const PersonDef PEOPLE[NPEOPLE];
struct QuestDef { int who, level, star, after; const char *title, *text; Goal g[3]; int coins, xp, ideas; const char *thanks; };
extern const QuestDef QUESTS[]; extern const int NQUESTS;
struct MedalDef { const char *name, *text, *icon; int stat; int64_t n[3]; };
constexpr int NMEDALS = 20;
extern const MedalDef MEDALS[NMEDALS];

// ce qui se passe
enum { EV_NONE, EV_TOURNEY, EV_PREVIEW, EV_SIGN, EV_DRAW, EV_OPEN, EV_THEME, EV_CHAMP, EV_VIRAL, EV_BUS, EV_SCHOOL, EV_RAIN, EV_CRITIC, EV_JAM, EV_FAMOUS, NEVENTS };
struct EventDef { const char *name, *text, *icon; int level, star, cost; float dur; bool launched, match; };	// cost : en parts de la recette d'un jour, sur 100 ; match : un tournoi
extern const EventDef EVENTS[NEVENTS];

// qui commande des cartons
constexpr int NCLIENTS = 12;
extern const char *const CLIENTS[NCLIENTS];

struct LineDef { const char *name, *text, *icon; float money, guests, build; };	// une nouvelle gamme : où l'on recommence
constexpr int NLINES = 4;
extern const LineDef LINES[NLINES];

}
