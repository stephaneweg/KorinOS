// credits_window_k.cpp -- généré par tools/gen_consts.py : ne pas modifier à la main.
#include "data/credits_window_k.h"

namespace CreditsK {
Var ASSETS;

static const char *const s_parts[] = {
	R"__json__({"ASSETS":[["models",[["KayKit : Space Base Bits (+ Extra)","Kay Lousberg — www.kaylousberg.com","CC0 1.0"],["Spaceships — Corvettes, Frigates, Destroyers, Light Cruisers","CraftPix.net","craftpix.net/file-licenses"],["Spaceship Blocks Collection","",""]]],["sounds",[["Sci-Fi Sounds","Kenney — www.kenney.nl","CC0 1.0"],["Interface Sounds","Kenney — www.kenney.nl","CC0 1.0"]]],["fonts",[["Lilita One","Juan Montoreano","SIL Open Font License 1.1"],["Nunito","The Nunito Project Authors","SIL Open Font License 1.1"]]]]})__json__",
};

void load_consts ()
{
	std::string s;
	for (const char *p : s_parts) s += p;
	Var d = json_parse (s);
	ASSETS = d.at ("ASSETS");
}
}
