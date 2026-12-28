// nova_logo_k.cpp -- généré par tools/gen_consts.py : ne pas modifier à la main.
#include "data/nova_logo_k.h"

namespace LogoK {
Var LIT;
Var SHADE;
Var NIGHT;
Var LAND;

static const char *const s_parts[] = {
	R"__json__({"LIT":[0.4,0.8,1.0,1.0],"SHADE":[0.07,0.17,0.38,1.0],"NIGHT":[0.03,0.07,0.18,1.0],"LAND":[0.24,0.62,0.52,1.0]})__json__",
};

void load_consts ()
{
	std::string s;
	for (const char *p : s_parts) s += p;
	Var d = json_parse (s);
	LIT = d.at ("LIT");
	SHADE = d.at ("SHADE");
	NIGHT = d.at ("NIGHT");
	LAND = d.at ("LAND");
}
}
