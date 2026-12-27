// defs.h -- Donjon SARL : ce que le jeu contient (tables dans defs.cpp). Les textes sont en français, traduits par tr ().
#pragma once
#include <stdint.h>

namespace kv {

const char *tr (const char *fr);
void sfx (const char *n);

constexpr int OX = 22, OZ = 24;		// la place du donjon dans le monde du moteur
constexpr int NCOL = 6, NSLOT = 12;	// colonnes de salles ; places : 0 à 5 la rangée du fond, 6 à 11 celle de devant
constexpr int NPLACE = 12;		// places des coulisses, deux par colonne
constexpr float DAYLEN = 300;		// une journée de 9 h à 21 h, en secondes

enum Fam { F_NONE, FIGHT, TRAP, PUZZLE, REST, LOOT, FINAL, NFAM };
struct FamDef { const char *name, *icon; uint32_t col; const char *text; };
extern const FamDef FAMS[NFAM];

// les salles
enum RoomKind { RK_PATROL, RK_CHEST, RK_SPIKES, RK_CAMP, RK_CRYPT, RK_BKNIGHT, RK_ARROWS, RK_GOBLINS, RK_FOUNTAIN, RK_LEVERS, RK_BOULDER, RK_MIMIC, RK_DUEL, RK_MERCHANT, RK_STATUES, RK_BRIDGE, RK_LICH, RK_LIBRARY, RK_GOLD, RK_TALKDOOR,
	RK_LAB, RK_ARENA, RK_PANORAMA, RK_FLAMES, RK_GOLEM, RK_DRAGON, NROOMDEFS };
struct RoomDef { const char *id, *name, *text, *icon; int fam, level, cost; float value, danger, surprise, rest, loot, dur; const char *who; };	// value : sa part du billet ; who : la vedette
extern const RoomDef ROOMS[NROOMDEFS];
int roomOf (const char *id);

// les coulisses
enum PlaceKind { PK_LODGE, PK_WORKSHOP, PK_VAULT, PK_CANTEEN, PK_INFIRMARY, PK_COMPLAINTS, PK_COSTUMES, PK_CONTROL, PK_TUNNEL, PK_SCHOOL, NPLACES };
struct PlaceDef { const char *id, *name, *text, *icon; int level, cost; bool local; };	// local : ne sert que les salles voisines
extern const PlaceDef PLACES[NPLACES];

// les héros
enum { H_BARBARIAN, H_MAGE, H_THIEF, H_KNIGHT, H_RANGER, H_FAMILY, H_VETERAN, H_BARD, NTYPES };
struct TypeDef { const char *name, *plural, *text, *models[3]; int star; float courage, purse; float like[NFAM]; const char *item[2]; const char *hit; };
extern const TypeDef TYPES[NTYPES];
constexpr int NFIRST = 40;
extern const char *FIRST[NFIRST];

// les enchaînements
struct ChainDef { const char *name, *text; const char *seq[3]; };	// un nom de salle, « .fight » une famille, « .void » un couloir vide
constexpr int NCHAINS = 30;
extern const ChainDef CHAINS[NCHAINS];

// l'équipe
enum { T_SETTER, T_ACTOR, T_STAR, T_HOST, NTRADES };
struct TradeDef { const char *name, *text, *model; int wage, level; };
extern const TradeDef TRADES[NTRADES];
enum { TR_HAM, TR_DISCREET, TR_FAST, TR_CLUMSY, TR_CHATTY, TR_CHEAP, TR_GIFTED, TR_FUNNY, TR_ZEALOUS, TR_DREAMER, NTRAITS };
struct TraitDef { const char *name, *text; };
extern const TraitDef TRAITS[NTRAITS];

// les choix
enum { B_FUN, B_CROWD, B_SPEED, B_DOUBT, B_WAGE, NBUFFS };
extern const char *BUFFS[NBUFFS];
struct Choice { const char *text, *result; int money, xp; float rep; int buff; float days; };	// money : en centièmes d'une journée ; buff < 0 : l'inverse de -buff - 1 ; NBUFFS : rien
struct Dilemma { int who; const char *title, *text; int star; Choice c[2]; };
constexpr int NDILEMMAS = 16;
extern const Dilemma DILEMMAS[NDILEMMAS];

// objectifs, quêtes, médailles : un compteur (ST_) ou un état (S_)
enum Stat {
	ST_GROUPS, ST_HEROES, ST_HAPPY, ST_CHORES, ST_SWEEPS, ST_EARNED, ST_BUILT, ST_HIRED, ST_UPGRADES, ST_EVENTS, ST_PROMPTS, ST_DIVERSIONS, ST_FIVES, ST_CHAINS, ST_KO, ST_FALLS, ST_BEERS, ST_SOUVENIRS, ST_WEEKS, ST_DAYS, ST_COINS, ST_CHOICES,
	ST_FINALS, ST_CAUGHT, ST_FAMSCENES, ST_COUNTERS = 40,
	S_ROOMS, S_DAYGROUPS, S_DAYMONEY, S_RATING, S_STAFF, S_LEVEL, S_HAVE, S_PLACE, S_COLS, S_TAVERN, S_SHOP, S_COMBO, S_NOTE, S_FAMS, S_STAR, S_ROOMLEVEL, S_SKILL, S_COURSE
};
struct Goal { int stat; const char *what; int64_t n; const char *text; };
struct StarDef { const char *name, *text; Goal g[5]; };
extern const StarDef STARS[5];	// STARS[k] : les objectifs qui mènent à l'étoile k + 1 (le premier : vide)

enum { W_ALDRIC, W_GRUMEAU, W_OSCAR, W_THORVALD, W_PERCEVAL, W_OUBLIETTE, W_ROSE, W_PINCE, W_GERARD, W_MORTIMER, W_GUILDA, NPEOPLE };
struct PersonDef { const char *name, *role, *model; int variant; uint32_t col; };
extern const PersonDef PEOPLE[NPEOPLE];
struct QuestDef { int who, level, star, after; const char *title, *text; Goal g[3]; int coins, xp; const char *thanks; };
extern const QuestDef QUESTS[]; extern const int NQUESTS;
struct MedalDef { const char *name, *text, *icon; int stat; int64_t n[3]; };
constexpr int NMEDALS = 20;
extern const MedalDef MEDALS[NMEDALS];

// ce qui se passe
enum { EV_NONE, EV_HORROR, EV_STAG, EV_TOURNEY, EV_FAMILY, EV_TREASURE, EV_THEATRE, EV_INSPECT, EV_MONSTER, EV_STRIKE, EV_CHOSEN, EV_BLACKOUT, EV_BUS, EV_RAIN, EV_CRITIC, NEVENTS };
struct EventDef { const char *name, *text, *icon; int level, star, cost; float dur; bool launched; };	// cost : en centièmes d'une journée
extern const EventDef EVENTS[NEVENTS];

// le lieu, la pierre
struct CityDef { const char *name, *text, *icon; int stone; float money, crowd, build; };
constexpr int NCITIES = 4;
extern const CityDef CITIES[NCITIES];
struct StoneDef { const char *name; int cost, level; };
constexpr int NSTONES = 5;
extern const StoneDef STONES[NSTONES];

// les avis : ce qu'ils racontent en sortant
enum Why { WY_GREAT, WY_FINAL, WY_CHAIN, WY_ROOM, WY_OK, WY_DULL, WY_SAME, WY_HARD, WY_MESS, WY_SEEN, WY_WAIT, WY_PRICE, WY_NOFINAL, WY_CAUGHT, WY_LEFT, NWHY };
struct ReviewDef { const char *t[4]; };	// %s : une salle
extern const ReviewDef REVIEWS[NWHY];

}
