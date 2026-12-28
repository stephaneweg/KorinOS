// ui_k.cpp -- généré par tools/gen_consts.py : ne pas modifier à la main.
#include "data/ui_k.h"

namespace UIK {
Var BG;
Var BG2;
Var BG_BTN;
Var BORDER;
Var BORDER_LIGHT;
Var TEXT;
Var DIM;
Var ACCENT;
Var GREEN;
Var RED;
Var GOLD;
Var CYAN;
Var PURPLE;

static const char *const s_parts[] = {
	R"__json__({"BG":[0.07,0.085,0.15,0.95],"BG2":[0.11,0.14,0.24,0.97],"BG_BTN":[0.15,0.2,0.34,1.0],"BORDER":[0.32,0.41,0.62,1.0],"BORDER_LIGHT":[0.55,0.66,0.92,1.0],"TEXT":[0.94,0.96,1.0,1.0],"DIM":[0.63,0.69,0.82,1.0],"ACCENT":[1.0,0.55,0.12,1.0],"GREEN":[0.38,0.74,0.16,1.0],"RED":[1.0,0.38,0.32,1.0],"GOLD":[1.0,0.8,0.28,1.0],"CYAN":[0.38,0.85,1.0,1.0],"PURPLE":[0.72,0.52,1.0,1.0]})__json__",
};

void load_consts ()
{
	std::string s;
	for (const char *p : s_parts) s += p;
	Var d = json_parse (s);
	BG = d.at ("BG");
	BG2 = d.at ("BG2");
	BG_BTN = d.at ("BG_BTN");
	BORDER = d.at ("BORDER");
	BORDER_LIGHT = d.at ("BORDER_LIGHT");
	TEXT = d.at ("TEXT");
	DIM = d.at ("DIM");
	ACCENT = d.at ("ACCENT");
	GREEN = d.at ("GREEN");
	RED = d.at ("RED");
	GOLD = d.at ("GOLD");
	CYAN = d.at ("CYAN");
	PURPLE = d.at ("PURPLE");
}
}
