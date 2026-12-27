// galaxy_window_k.cpp -- généré par tools/gen_consts.py : ne pas modifier à la main.
#include "data/galaxy_window_k.h"

namespace GalaxyWinK {
Var CARGO_MISSIONS;

static const char *const s_parts[] = {
	R"__json__({"CARGO_MISSIONS":["transport","colonize","deploy"]})__json__",
};

void load_consts ()
{
	std::string s;
	for (const char *p : s_parts) s += p;
	Var d = json_parse (s);
	CARGO_MISSIONS = d.at ("CARGO_MISSIONS");
}
}
