// galaxy_view_3d_k.cpp -- généré par tools/gen_consts.py : ne pas modifier à la main.
#include "data/galaxy_view_3d_k.h"

namespace GalaxyK {
Var SPY_COLOR;
Var PIRATE_ACCENT;

static const char *const s_parts[] = {
	R"__json__({"SPY_COLOR":[0.2,0.75,1.0,1.0],"PIRATE_ACCENT":[0.95,0.22,0.12,1.0]})__json__",
};

void load_consts ()
{
	std::string s;
	for (const char *p : s_parts) s += p;
	Var d = json_parse (s);
	SPY_COLOR = d.at ("SPY_COLOR");
	PIRATE_ACCENT = d.at ("PIRATE_ACCENT");
}
}
