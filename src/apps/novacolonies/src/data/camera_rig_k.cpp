// camera_rig_k.cpp -- généré par tools/gen_consts.py : ne pas modifier à la main.
#include "data/camera_rig_k.h"

namespace CameraRigK {

static const char *const s_parts[] = {
	R"__json__({})__json__",
};

void load_consts ()
{
	std::string s;
	for (const char *p : s_parts) s += p;
	Var d = json_parse (s);
}
}
