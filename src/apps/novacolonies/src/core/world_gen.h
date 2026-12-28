// world_gen.h -- génération procédurale : galaxie, planètes, grille hexagonale des colonies
// (porté de scripts/core/world_gen.gd).
#pragma once
#include "core/common.h"

namespace WorldGen {
const V2 MAP_SIZE (1800, 1800);
const V2 HOME_POS (900, 900);
constexpr double GALAXY_RADIUS = 840.0;
constexpr int GALAXY_LAYOUT = 2;
constexpr int PLANET_COUNT = 40;
constexpr double PLANET_GAP = 120.0;

Var new_game (int64_t seed_value, double now);
int extend_galaxy (Var &state);
Var discover_planet (Var &state, double t);
bool spread_galaxy (Var &state);
Var pirate_garrison (long level);
Var pirate_loot (long level);
Var create_colony (Var &state, Var &planet, bool is_home, double now);
Var add_building (Var &state, Var &colony, const std::string &type, int q, int r, long level);
Var gen_tiles (int64_t seed_value, int radius, int start_r);
}
