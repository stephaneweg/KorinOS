// splash_screen_k.cpp -- généré par tools/gen_consts.py : ne pas modifier à la main.
#include "data/splash_screen_k.h"

namespace SplashK {
Var BACKGROUND;
Var SQUADRON;

static const char *const s_parts[] = {
	R"__json__({"BACKGROUND":[0.02,0.03,0.07,1.0],"SQUADRON":[["cruiser",[0.0,0.0,0.0]],["fighter",[-7.0,2.2,3.0]],["fighter",[-8.0,-2.4,-2.0]],["heavy_fighter",[-15.0,0.6,1.0]]]})__json__",
};

void load_consts ()
{
	std::string s;
	for (const char *p : s_parts) s += p;
	Var d = json_parse (s);
	BACKGROUND = d.at ("BACKGROUND");
	SQUADRON = d.at ("SQUADRON");
}
}
