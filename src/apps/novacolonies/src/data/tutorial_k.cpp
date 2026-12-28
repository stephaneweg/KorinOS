// tutorial_k.cpp -- généré par tools/gen_consts.py : ne pas modifier à la main.
#include "data/tutorial_k.h"

namespace TutorialK {
Var STEPS;
Var TIPS;

static const char *const s_parts[] = {
	R"__json__({"STEPS":["welcome","view","controls","resources","mine","crystal","energy","quests","explore","colonists","building","menus"],"TIPS":["research","shipyard","galaxy","empires","reports","energy","raid"]})__json__",
};

void load_consts ()
{
	std::string s;
	for (const char *p : s_parts) s += p;
	Var d = json_parse (s);
	STEPS = d.at ("STEPS");
	TIPS = d.at ("TIPS");
}
}
