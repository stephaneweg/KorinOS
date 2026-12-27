// cloud_veil_k.h -- généré par tools/gen_consts.py depuis cloud_veil.json : ne pas modifier à la main.
#pragma once
#include <string>
#include "core/var.h"

namespace CloudVeilK {
inline long MASK_RES = 128;
extern Var LAYERS;
inline double REVEAL_TIME = 1.6;
inline double CLEAR_OWNED = 1.0;
inline double CLEAR_SPOTTED = 0.62;
inline double CLEAR_FRONTIER = 0.4;
void load_consts ();
}
