// models_k.h -- généré par tools/gen_consts.py depuis models.json : ne pas modifier à la main.
#pragma once
#include <string>
#include "core/var.h"

namespace ModelsK {
inline std::string KAY = "res://assets/kaykit/%s.gltf";
inline std::string PART = "res://assets/ships/Spacestation_%s.obj";
extern Var LOOKS;
extern Var SHIP_BLUEPRINTS;
extern Var DEATH_STAR_DISH;
extern Var CRAFTPIX;
extern Var CRAFTPIX_CRUISERS;
inline std::string CRAFTPIX_DIR = "res://assets/craftpix/";
inline std::string CRAFTPIX_PALETTE = "res://assets/craftpix/corvettes_frigates/T_Spase_64.png";
extern Var PLAYER_ACCENT;
void load_consts ();
}
