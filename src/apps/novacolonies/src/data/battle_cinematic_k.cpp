// battle_cinematic_k.cpp -- généré par tools/gen_consts.py : ne pas modifier à la main.
#include "data/battle_cinematic_k.h"

namespace BattleK {
Var SUPERLASER_COLOR;

static const char *const s_parts[] = {
	R"__json__({"SUPERLASER_COLOR":[0.35,1.0,0.45,1.0]})__json__",
};

void load_consts ()
{
	std::string s;
	for (const char *p : s_parts) s += p;
	Var d = json_parse (s);
	SUPERLASER_COLOR = d.at ("SUPERLASER_COLOR");
}
}
