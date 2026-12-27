// battle_cinematic.h -- rediffusion d'un combat en plein écran (porté de scripts/ui/battle_cinematic.gd) : arrivée
// des flottes, rounds de tirs, boucliers, explosions, pertes, super-laser, bilan ; Passer / Rejouer / Fermer.
#pragma once
#include "ui/hud_parts.h"

struct BattleCinematic : Control
{
	std::function<void (Var)> on_pillage;
	virtual void close () { queue_free (); }
	virtual bool input (const InputEvent &) { return false; }
	virtual void render_scene (int, int) {}
};
std::shared_ptr<BattleCinematic> make_cinematic (const Var &battle);
