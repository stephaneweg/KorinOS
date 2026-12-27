// fx3d_k.cpp -- généré par tools/gen_consts.py : ne pas modifier à la main.
#include "data/fx3d_k.h"

namespace Fx3DK {
Var SIDE_COLORS;
Var SHIP_SCALE;

static const char *const s_parts[] = {
	R"__json__({"SIDE_COLORS":{"player":[0.35,0.85,1.0,1.0],"pirate":[1.0,0.36,0.2,1.0]},"SHIP_SCALE":{"probe":0.7,"solar_satellite":0.8,"fighter":0.85,"heavy_fighter":0.95,"corvette":1.0,"cargo":0.95,"large_cargo":1.1,"recycler":1.1,"cruiser":1.25,"colony":1.2,"battleship":1.5,"tracker":1.5,"bomber":1.5,"destroyer":1.6,"reaper":1.7,"deathstar":5.0,"turret":0.9}})__json__",
};

void load_consts ()
{
	std::string s;
	for (const char *p : s_parts) s += p;
	Var d = json_parse (s);
	SIDE_COLORS = d.at ("SIDE_COLORS");
	SHIP_SCALE = d.at ("SHIP_SCALE");
}
}
