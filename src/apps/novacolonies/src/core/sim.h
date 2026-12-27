// sim.h -- simulation événementielle en temps réel (porté de scripts/core/sim.gd).
// Entre deux événements (fin de chantier, arrivée de flotte, ressource épuisée...) tous les taux sont constants :
// l'intégration est exacte, que l'on avance de 0,25 s pendant le jeu ou de plusieurs jours au lancement.
#pragma once
#include "core/common.h"

namespace Sim {
constexpr long MAX_ITER = 200000;

// avance l'état jusqu'à target (unix) ; log reçoit les événements ; rend les colonies modifiées ({id: true}, -1 = global)
Var advance (Var &state, double target, Var &log);
double next_event_time (const Var &state);
void schedule_discovery (Var &state, double t);
void log_event (Var &log, long colony_id, const std::string &kind, const std::string &text, double t);	// _log
void count (Var &state, const std::string &key, long amount = 1);
void add_report (Var &state, const std::string &kind, const std::string &title, const Var &lines, double t, const Var &battle = Var ());
void regen_planet (Var &p, double t);
bool fire_superlaser (Var &state, Var &f, Var &lines, const std::string &place);
void debris_lines (Var &lines, const Var &planet, const Var &added);
void check_raid_schedule (Var &state, double t);
Var raid_fleet (const Var &state);
}
