// galaxy_view_3d_k.h -- généré par tools/gen_consts.py depuis galaxy_view_3d.json : ne pas modifier à la main.
#pragma once
#include <string>
#include "core/var.h"

namespace GalaxyK {
inline double HEIGHT = 10.0;
inline double FLEET_SHIP_LENGTH = 3.2;
inline double ROUTE_LIFT = 0.9;
inline double ROUTE_CLEARANCE = 1.9;
inline double FLEET_SHIP_TRANSPARENCY = 0.45;
extern Var SPY_COLOR;
inline double PICK_FACTOR = 2.2;
inline long PIRATE_OWNER = -2;
extern Var PIRATE_ACCENT;
void load_consts ();
}
