// cloud_veil_k.cpp -- généré par tools/gen_consts.py : ne pas modifier à la main.
#include "data/cloud_veil_k.h"

namespace CloudVeilK {
Var LAYERS;

static const char *const s_parts[] = {
	R"__json__({"LAYERS":[[0.95,0.72,0.0],[1.75,0.45,5.3]]})__json__",
};

void load_consts ()
{
	std::string s;
	for (const char *p : s_parts) s += p;
	Var d = json_parse (s);
	LAYERS = d.at ("LAYERS");
}
}
