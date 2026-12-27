// rivals.h -- empires rivaux simulés (porté de scripts/core/rivals.gd ; règles : docs/EMPIRES_RIVAUX.md du jeu).
// Économie abstraite intégrée paresseusement, décisions datées selon la personnalité et le style du joueur,
// aléatoire déterministe de l'état : même résultat en direct et en rattrapage hors-ligne.
#pragma once
#include "core/common.h"

namespace Rivals {
extern bool debug;
void setup (Var &state, double now);
Var spawn (Var &state, double now, const std::string &personality, bool initial);
void spawn_event (Var &state, double t, Var &log);
Var by_id (const Var &state, long id);
Var of_planet (const Var &state, const Var &p);
bool is_home (const Var &state, const Var &p);
void relate (Var &e, double delta);
void news (Var &state, Var &log, const std::string &text, double t, const std::string &kind = "empire");
double income (const Var &e);
void accrue (Var &e, double t);
double eco_cost (const Var &e);
double tech_cost (const Var &e);
double defense_cost (const Var &e);
double colonize_cost (const Var &e);
double fleet_value (const Var &fleet);
double power (const Var &e);
Var stacks (const Var &e, const Var &ships, long turrets);
double strength (const Var &stacks_list);
Var player_style (const Var &state);
Var ranking (const Var &state);
void act (Var &state, Var e, double t, Var &log, Var &changed);
bool can_colonize (const Var &e);
Var colony_target (const Var &state, const Var &e, double t);
Var pirate_target (const Var &state, const Var &e);
Var attack_target (const Var &state, const Var &e, double t);
Var war_target (const Var &state, const Var &e, double t);
Var near_player (const Var &state, const Var &p);
void fleet_arrive (Var &state, Var &f, double t, Var &log, Var &changed);
void fleet_home (Var &state, const Var &f);
void player_attack (Var &state, Var &f, Var &target, double t, Var &log);
void lose_planet (Var &state, Var &p, double t, Var &log);
double alliance_score (const Var &state, const Var &e);
std::string check_proposal (const Var &e, double t);
bool propose_alliance (Var &state, Var &e, double t, Var &log);
void break_alliance (Var &state, Var &e, double t, Var &log);
}
