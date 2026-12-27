// combat.h -- résolution de combat par piles d'unités, jusqu'à 6 rounds simultanés (porté de scripts/core/combat.gd).
// Les dégâts sont répartis au prorata des points de coque restants ; le bouclier absorbe une partie des dégâts.
#pragma once
#include "core/common.h"

namespace Combat {
constexpr int MAX_ROUNDS = 6;
constexpr double DAMAGE_MULT = 3.0;	// rend les combats décisifs en quelques rounds

Var stack (const std::string &key, const std::string &name, long count, double atk, double shield, double hull);
Var fleet_stacks (const Var &state, const Var &ships, double defense_mult = 1.0);
Var colony_defense_stacks (const Var &state, const Var &colony);
Var pirate_stacks (long level, const Var &garrison, long turrets);
long alive (const Var &stacks);
double damage (const Var &stacks);
double rapid_fire (const std::string &attacker_key, const std::string &target_key);
Var resolve (Var att, Var def);
Var record (const Var &result, const std::string &attacker_side, const std::string &defender_side, const std::string &place);
Var survivors (const Var &stacks);
Var summary_lines (const Var &stacks);
Var losses_value (const Var &stacks);
}
