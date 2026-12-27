// rules.h -- formules du jeu : coûts, durées, limites, production (porté de scripts/core/rules.gd).
// Fonctions pures sur l'état (Var : dictionnaires partagés comme dans GDScript).
#pragma once
#include "core/common.h"

namespace Rules {
constexpr double EPS = 0.001;

long new_id (Var &state);
double rand01 (Var &state);
Var colony_by_id (const Var &state, long id);
Var current_colony (const Var &state);
Var planet_by_id (const Var &state, long id);
Var colony_planet (const Var &state, const Var &colony);
long research_level (const Var &state, const std::string &id);
Var tile_at (const Var &colony, int q, int r);
Var building (const Var &colony, long id);
Var building_at (const Var &colony, int q, int r);

long footprint_size (const std::string &type, long level);
std::vector<V2i> footprint_cells (int q, int r, int dir, int size);
std::vector<V2i> building_cells (const Var &b);
bool footprint_free (const Var &colony, int q, int r, int dir, int size, long bid);
int find_footprint_dir (const Var &colony, int q, int r, int size, long bid, int prefer = 0);
void release_cells (Var &colony, long bid);
void place_building (Var &colony, Var &b, int q, int r, int dir, int size);
Array buildings_of (const Var &colony, const std::string &type);
long level_of (const Var &colony, const std::string &type);
long hq_level (const Var &colony);
long best_level (const Var &state, const std::string &type);
Var job_for_building (const Var &colony, long building_id);
Var job_on_tile (const Var &colony, int q, int r);
long owned_count (const Var &colony);

Var scaled (const Var &base, double factor, long level);
Var multiply (const Var &cost, double m);
Var building_cost (const std::string &type, long level);
double building_time (const Var &state, const std::string &type, long level);
Var research_cost (const std::string &id, long level);
double research_time (const Var &state, const std::string &id, long level);
long research_lab_level (const Var &state);
Var ship_cost (const std::string &type, long count);
double ship_time (const Var &state, const Var &colony, const std::string &type);
bool can_afford (const Var &colony, const Var &cost);
std::string missing_text (const Var &colony, const Var &cost);
void pay (Var &colony, const Var &cost);
void add_resources (Var &colony, const Var &amounts, double ratio = 1.0);

long max_count (const Var &colony, const std::string &type);
long allowed_level (const Var &colony, const std::string &type);
long builder_slots (const Var &state);
long busy_builders (const Var &colony);
long drone_slots (const Var &colony);
long busy_drones (const Var &colony);
long max_colonies (const Var &state);
Var requirement_status (const Var &state, const Var &colony, const Var &req);
bool requirements_met (const Var &state, const Var &colony, const Var &req);

double growth (long level);
double prod_at (const Var &def, const std::string &res, long level);
double consume_at (const Var &def, const std::string &res, long level);
double energy_at (const Var &def, long level);
double colons_at (const Var &def, long level);
double workers_at (const Var &def, long level);
double storage_at (const Var &def, long level);
Var turret_stats (const Var &state, long level);
double tile_multiplier (const std::string &type, const Var &tile);
double res_bonus (const Var &state, const std::string &res);
Var effect_lines (const Var &state, const std::string &type, long level, const Var &tile);

double caps (const Var &state, const Var &colony);
Var colony_rates (const Var &state, const Var &colony);

long ring_distance (int q, int r);
bool is_explorable (const Var &colony, int q, int r);
Var explore_cost (int q, int r);
double explore_time (const Var &state, int q, int r);
Var clear_cost (const Var &tile);
double clear_time (const Var &state, const Var &tile);
Var terraform_cost (const Var &tile);
double terraform_time (const Var &state, const Var &tile);

Var ship_stats (const Var &state, const std::string &type);
long ships_total (const Var &ships);
double ship_speed (const Var &state, const std::string &type);
double fleet_speed (const Var &state, const Var &ships);
long owned_ships (const Var &state, const std::string &type);
double satellite_energy (const Var &state, const Var &colony);
double raid_alert_seconds (const Var &state);
double debris_total (const Var &planet);
Var add_debris (Var &planet, const Var &stacks_a, const Var &stacks_b);
V2 planet_pos (const Var &p);
double planet_distance (const Var &a, const Var &b);
double travel_time (const Var &state, double dist, const Var &ships);
double fuel_cost (double dist, const Var &ships);
double cargo_capacity (const Var &state, const Var &ships);
double player_power (const Var &state);
}
