// defs.h -- Korin Arcade : ce que le jeu contient (tables dans defs.cpp). Les textes sont en français, traduits par tr ().
#pragma once
#include <stdint.h>

namespace kv {

const char *tr (const char *fr);
void sfx (const char *n);

constexpr int GW = 26, GH = 22, OX = 26, OZ = 20;	// la grille du bâtiment, et sa place dans le monde du moteur
constexpr float DAYLEN = 300;				// une journée de 10 h à 22 h, en secondes

enum Fam { F_NONE, RETRO, FLIP, TICKETS, DUO, SIMU, MUSIC, NFAM };
enum Cat { K_ARCADE, K_FUN, K_SNACK, K_PRIZE, K_STAFF, K_DECOR, NCAT, K_HIDDEN };
enum Pose { PO_IDLE, PO_WALK, PO_SIT, PO_PLAY, PO_CHEER, PO_DANCE, PO_HIT, PO_DRIVE, PO_WORK, PO_CARRY, PO_EATSIT, PO_THROW, PO_SAD, PO_WAVE, PO_EAT };
enum Seat { S_NONE, S_FRONT, S_TWO, S_ENDX, S_ENDZ, S_CHAIRS, S_BOOTH, S_STOOLS, S_RIDE, S_BENCH, S_COUNTER, S_SERVE };
enum Flag { FL_STUDIO = 1, FL_WORK = 2, FL_FOOD = 4, FL_DRINK = 8, FL_WALL = 16, FL_RUG = 32, FL_BIN = 64, FL_CLAW = 128, FL_MOD = 256, FL_WIDE = 512, FL_BIG = 1024, FL_MUSIC = 2048 };

struct Def {
	const char *id, *name, *text;
	int cat, fam, w, d, level, cost;
	int fun, price; float dur;	// machines : agrément (0 à 100), prix de la partie, durée en secondes ; sièges : -
	int tickets;			// gagnés par partie, en moyenne
	int noise, beauty;		// bruit et charme autour (rayon 3)
	int seat, pose;
	int flags;
	float power;			// ce qu'elle coûte par jour en courant et en entretien, en part de son prix (0 : rien)
};
extern const Def DEFS[]; extern const int NDEFS;
int defOf (const char *id);
float kvaOf (int def);				// la puissance d'un objet en marche, en kVA

struct FamDef { const char *name, *corner; uint32_t col; const char *icon; };
extern const FamDef FAMS[NFAM];

// les pièces du bâtiment
struct RoomDef { const char *name, *text; int x, z, w, d, cost, level, star; bool staff; int needs; int rent; };	// needs : bits des pièces dont une est voulue ; rent : ce qu'elle ajoute au loyer de la semaine
constexpr int NROOMS = 9;
enum { R_HALL, R_WEST, R_EAST, R_BACK, R_NWEST, R_NEAST, R_STUDIO, R_SHOP, R_STAGE };
extern const RoomDef ROOMS[NROOMS];
struct StyleDef { const char *name; int cost, level, beauty; };
constexpr int NFLOORS = 14, NWALLS = 10;
extern const StyleDef FLOORS[NFLOORS], WALLS[NWALLS];

// le snack : cost est le prix des ingrédients, need un module de cuisine (id d'un objet) ; sel, sucre, frais
struct Dish { const char *id, *name, *model; int cost, price, level; const char *need; int salt, sweet, fresh, fill; };
constexpr int NDISHES = 14;
extern const Dish DISHES[NDISHES];
// la réserve : les plats de la carte, puis ce que vendent les distributeurs et les chariots. On les achète finis, par caisses.
constexpr int NGOODS = NDISHES + 2, G_CAN = NDISHES, G_CORN = NDISHES + 1, G_ICE = 10, CRATE = 10;
struct Good { const char *name, *model; int cost, keep, level; };	// le prix de l'un, les jours où il se garde
Good goodOf (int g);
struct Supplier { const char *name, *text, *model; int variant; float price; int days, min, keep, star; };	// days : 0 dans l'heure
enum { SU_MARKET, SU_WHOLE, SU_FLASH, NSUPPLIERS };
extern const Supplier SUPPLIERS[NSUPPLIERS];

// l'électricité : les contrats, et ce qui aide à consommer moins
struct GridDef { float kva; int cost; };
constexpr int NGRIDS = 8;
extern const GridDef GRIDS[NGRIDS];
constexpr float KWH = 1.5f, SUBSCRIPTION = 12, MAINT = .01f, STANDBY = .30f, SOLARKVA = 4;	// le kWh ; par kVA et par semaine ; par jour, en part du prix
enum { GR_ECO = 1, GR_BATTERY = 2 };
enum { CT_INSURE = 1, CT_NIGHT = 2, CT_GREEN = 4, NCONTRACTS = 3 };
struct ContractDef { const char *name, *text, *icon; };
extern const ContractDef CONTRACTS[NCONTRACTS];

// la facture de la semaine
enum { BL_WAGES, BL_POWER, BL_MAINT, BL_RENT, BL_GOODS, BL_INSURE, NBL };
extern const char *const BILLNAMES[NBL], *const BILLICONS[NBL];
// ce qu'on explique une fois
struct TellDef { const char *who, *title, *text; };
enum { TL_POWER, TL_BILL, TL_STOCK, TL_TRIP, TL_STAR2, TL_STAR3, TL_STAR4, TL_OLD, TL_STRIKE, NTELLS };
extern const TellDef TELLS[NTELLS];

struct Duo { int a, b; const char *name; };
extern const Duo DUOS[]; extern const int NDUOS;

struct Prize { const char *name, *model; int tickets, cost, level; };
constexpr int NPRIZES = 18;
extern const Prize PRIZES[NPRIZES];

// les clients
enum { G_TEEN, G_FAMILY, G_NOSTALGIC, G_PRO, G_VIDEO, G_COLLECTOR, NTYPES };
struct TypeDef { const char *name, *likes, *hates; float fam[NFAM]; float money, patience, hunger, dirt, noise; int star; const char *models[5]; };
extern const TypeDef TYPES[NTYPES];
extern const char *const FIRST[]; extern const int NFIRST;

// l'équipe
enum { T_HOST, T_TECH, T_COOK, T_DEV, T_MANAGER, NTRADES };
struct TradeDef { const char *name, *text, *model; int wage, level; };
extern const TradeDef TRADES[NTRADES];
struct TraitDef { const char *name, *text; };
constexpr int NTRAITS = 8;
extern const TraitDef TRAITS[NTRAITS];

// le studio
constexpr int NGENRES = 8, NTHEMES = 10, NTOUCHES = 6, NDILEMMAS = 12;
struct GenreDef { const char *name, *word; };
struct ThemeDef { const char *name, *word, *icon; };
struct TouchDef { const char *name, *text, *word; int8_t with[NGENRES]; };
extern const GenreDef GENRES[NGENRES];
extern const ThemeDef THEMES[NTHEMES];
extern const TouchDef TOUCHES[NTOUCHES];
extern const uint8_t MATCH[NGENRES][NTHEMES];	// 0 bizarre à 3 évident
struct Choice { const char *text, *result; float days, score, bugs, hype; int cost; };	// cost : en centièmes du budget
struct Dilemma { const char *who, *text; Choice c[2]; };
extern const Dilemma DILEMMAS[NDILEMMAS];

struct RareDef { const char *name, *text; int year, fun, price; };
constexpr int NRARES = 12;
extern const RareDef RARES[NRARES];

// objectifs, quêtes, médailles : un compteur (St) ou un état (>= S_STATE)
enum Stat {
	ST_PLAYS, ST_COLLECT, ST_REPAIR, ST_CLEAN, ST_GUESTS, ST_DISHES, ST_PRIZES, ST_EARNED, ST_PLACED, ST_HIRED, ST_GAMES, ST_HITS, ST_RARES, ST_EVENTS, ST_UPGRADES,
	ST_DAYS, ST_HAPPY, ST_LICENCES, ST_WEEKS, ST_RECYCLED, ST_AUCTIONS, ST_SERVED, ST_FAMPLAYS, ST_DECOR = ST_FAMPLAYS + NFAM, ST_ROOMS, ST_COMBOS, ST_BILLS, ST_CRATES, ST_GRID, ST_SOLAR, ST_COUNTERS = 40,
	S_MACHINES, S_DAYGUESTS, S_DAYMONEY, S_RATING, S_CORNERS, S_STAFF, S_BESTGAME, S_FAMILIES, S_LEVEL, S_HAVE, S_MENU, S_SHELF, S_BEAUTY, S_STAR, S_COMBO, S_ROOM, S_DAYDISHES, S_MATCHES, S_SKILL
};
struct Goal { int stat; const char *what; int64_t n; const char *text; };
struct StarDef { const char *name, *text; Goal g[5]; };
extern const StarDef STARS[5];	// STARS[k] : les objectifs qui mènent à l'étoile k + 1 (le premier : vide)

struct PersonDef { const char *name, *role, *model; int variant; };
enum { W_GILDA, W_LEO, W_NINA, W_BARNABE, W_ZOE, W_MARCEL, W_ISA, W_ROBERT, W_DJ, NPEOPLE };
extern const PersonDef PEOPLE[NPEOPLE];
struct QuestDef { int who, level, star, after; const char *title, *text; Goal g[3]; int coins, xp, parts; const char *thanks; };
extern const QuestDef QUESTS[]; extern const int NQUESTS;
struct MedalDef { const char *name, *text, *icon; int stat; int64_t n[3]; };
constexpr int NMEDALS = 20;
extern const MedalDef MEDALS[NMEDALS];

// ce qui se passe
enum { EV_NONE, EV_HAPPY, EV_TOURNEY, EV_DANCE, EV_BIRTHDAY, EV_RETRO, EV_VIRAL, EV_POWER, EV_BUS, EV_INSPECT, EV_RECORD, EV_HEAT, EV_RAIN, EV_CRITIC, EV_SCHOOL, EV_ALERT, EV_TRUCKS, NEVENTS };
struct EventDef { const char *name, *text, *icon; int level, star, cost; float dur; bool launched; };	// cost : en parts de la recette d'une bonne journée, sur 100
extern const EventDef EVENTS[NEVENTS];

struct CityDef { const char *name, *text; float money, guests, build; };
constexpr int NCITIES = 4;
extern const CityDef CITIES[NCITIES];

}
