// planet_mesh_k.cpp -- généré par tools/gen_consts.py : ne pas modifier à la main.
#include "data/planet_mesh_k.h"

namespace PlanetMeshK {
Var LOOKS;

static const char *const s_parts[] = {
	R"__json__({"LOOKS":{"desert":{"low":[0.72,0.38,0.22,1.0],"high":[0.92,0.62,0.4,1.0],"relief":0.06,"craters":9,"crater_depth":0.12,"crater_col":[0.78,0.32,0.2,1.0],"cracks":0.04,"crack_col":[0.5,0.24,0.14,1.0]},"lush":{"low":[0.14,0.54,0.22,1.0],"high":[0.44,0.76,0.32,1.0],"relief":0.07,"craters":0,"cracks":0.0,"sea":-0.05,"sea_col":[0.18,0.46,0.84,1.0],"sea_deep":[0.12,0.33,0.72,1.0]},"ice":{"low":[0.26,0.62,0.8,1.0],"high":[0.62,0.84,0.94,1.0],"relief":0.04,"craters":2,"crater_depth":0.06,"crater_col":[0.36,0.62,0.84,1.0],"cracks":0.06,"crack_col":[0.1,0.34,0.58,1.0]},"volcanic":{"low":[0.13,0.11,0.12,1.0],"high":[0.34,0.29,0.28,1.0],"relief":0.08,"craters":6,"crater_depth":0.12,"crater_col":[0.95,0.4,0.1,1.0],"crater_glow":0.55,"cracks":0.05,"crack_col":[0.92,0.36,0.06,1.0],"crack_glow":0.6},"toxic":{"low":[0.4,0.42,0.2,1.0],"high":[0.64,0.62,0.34,1.0],"relief":0.06,"craters":5,"crater_depth":0.09,"crater_col":[0.44,0.44,0.2,1.0],"cracks":0.0,"sea":-0.15,"sea_col":[0.4,0.72,0.22,1.0],"sea_deep":[0.3,0.6,0.18,1.0]}}})__json__",
};

void load_consts ()
{
	std::string s;
	for (const char *p : s_parts) s += p;
	Var d = json_parse (s);
	LOOKS = d.at ("LOOKS");
}
}
