// tutorial.h -- le didacticiel du nouveau joueur (porté de scripts/ui/tutorial.gd) : ARIA, IA de bord, étapes qui
// se valident seules, conseils à la première ouverture des fenêtres, mise en évidence des contrôles.
#pragma once
#include "ui/hud_parts.h"

struct TutorialGuide : Control
{
	HudImpl *hud = nullptr;
	virtual void restart () {}
	virtual void process_guide (float) {}
	virtual void on_window_opened (const std::string &) {}
};
std::shared_ptr<TutorialGuide> make_tutorial (HudImpl *hud);
