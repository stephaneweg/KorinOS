// defs_gen.h -- généré par tools/gen_consts.py depuis defs.json : ne pas modifier à la main.
#pragma once
#include <string>
#include "core/var.h"

namespace Defs {
inline long SAVE_VERSION = 1;
inline std::string SAVE_PATH = "user://savegame.json";
inline double PROD_SPEED = 1.0;
inline double TIME_SPEED = 1.0;
inline double BUILDING_COST_BONUS = 0.35;
inline double RESEARCH_COST_BONUS = 0.3;
inline bool TIME_FOLLOWS_COST = true;
inline double HEX_SIZE = 1.3;
inline long HOME_RADIUS = 7;
inline long HOME_START_RADIUS = 2;
inline long COLONY_START_RADIUS = 1;
inline double BIOMASS_PER_COLON = 0.8;
inline double PIRATE_REGEN_SECONDS = 21600.0;
inline long MAX_REPORTS = 60;
extern Var RES;
extern Var RES_INFO;
extern Var START_RESOURCES;
extern Var TERRAIN;
extern Var BIOMES;
extern Var BUILDING_ORDER;
extern Var CATEGORIES;
extern Var BUILDINGS;
extern Var FOOTPRINTS;
extern Var EXTENSION_TERRAIN;
inline double MOVE_COST_FACTOR = 0.15;
inline double MOVE_TIME_FACTOR = 0.3;
extern Var RESEARCH_CATEGORIES;
extern Var RESEARCH_ORDER;
inline double GRAVITON_ENERGY = 20000.0;
extern Var RESEARCH;
extern Var SHIP_ORDER;
inline double DEBRIS_RATIO = 0.3;
extern Var SHIPS;
extern Var PIRATE_TURRET;
extern Var MISSIONS;
extern Var QUESTS;
inline long EMPIRE_START_COUNT = 4;
inline long EMPIRE_MAX = 8;
extern Var EMPIRE_SPAWN_HOURS;
inline double EMPIRE_BASE_INCOME = 60.0;
inline double EMPIRE_ECO_INCOME = 45.0;
inline long EMPIRE_ATTACK_MIN_HQ = 3;
inline double EMPIRE_ATTACK_COOLDOWN = 28800.0;
inline double EMPIRE_INTEL_TTL = 86400.0;
inline double EMPIRE_WAR_COOLDOWN = 36000.0;
inline double EMPIRE_COLONIZE_COOLDOWN = 259200.0;
inline double COLONIST_COLONIZE_COOLDOWN = 129600.0;
inline long EMPIRE_MAX_PLANETS = 4;
extern Var PLANET_DISCOVERY_HOURS;
inline long PLANET_MAX = 70;
inline double ALLIANCE_THRESHOLD = 60.0;
inline double ALLIANCE_COOLDOWN = 43200.0;
inline long MAX_NEWS = 40;
extern Var PERSONALITY_ORDER;
extern Var PERSONALITIES;
inline double EMPIRE_NEAR_DISTANCE = 260.0;
extern Var EMPIRE_NAMES;
extern Var EMPIRE_COLORS;
extern Var PLANET_PREFIX;
extern Var PLANET_SUFFIX;
void load_consts ();
}
