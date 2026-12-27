// galaxy_viewport_k.cpp -- généré par tools/gen_consts.py : ne pas modifier à la main.
#include "data/galaxy_viewport_k.h"

namespace GalaxyVpK {
Var PITCH_RANGE;
Var DIST_RANGE;

static const char *const s_parts[] = {
	R"__json__({"PITCH_RANGE":[-85.0,-10.0],"DIST_RANGE":[12.0,220.0]})__json__",
};

void load_consts ()
{
	std::string s;
	for (const char *p : s_parts) s += p;
	Var d = json_parse (s);
	PITCH_RANGE = d.at ("PITCH_RANGE");
	DIST_RANGE = d.at ("DIST_RANGE");
}
}
