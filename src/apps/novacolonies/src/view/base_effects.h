// base_effects.h -- mises en scène dans la vue de la base (porté de scripts/view/base_effects.gd) : décollage et
// retour des flottes, raid pirate en direct. Purement décoratif : l'état du jeu est déjà à jour.
#pragma once
#include "core/common.h"
#include "gfx/scene.h"

struct BaseEffects
{
	static constexpr int MAX_SHIPS = 8;
	static constexpr float SHIP_SCALE = 0.32f, FAR = 70.0f, FAR_UP = 28.0f, RAID_DURATION = 9.5f;
	NodeRef root;
	BaseEffects ();
	void clear ();
	void launch (const Var &ships, Vec3 pad);
	void land (const Var &ships, Vec3 pad);
	void raid (const Var &battle, Vec3 center, const std::vector<Vec3> &targets, const std::vector<Vec3> &turrets);
	static std::vector<std::string> pick (const Var &ships);
	NodeRef ship (const std::string &key, const std::string &side, Color glow, float scale = 1.0f);
	static void face (const NodeRef &m, Vec3 target);
};
