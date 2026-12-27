// cloud_veil.h -- voile de nuages continu au-dessus d'une colonie, percé là où le territoire est révélé
// (porté de scripts/view/cloud_veil.gd) : masque calculé depuis l'état des cases, flouté, déformé par le shader.
#pragma once
#include <map>
#include "core/common.h"
#include "gfx/scene.h"

struct TileView;

struct CloudVeil
{
	static constexpr int MASK_RES = 128;
	static constexpr float REVEAL_TIME = 1.6f;
	NodeRef node;
	float half = 30.0f;
	std::vector<MatRef> mats;
	TexRef tex_new;
	std::string sig;
	TweenRef tween;
	float reveal = 1.0f;

	void setup (const Var &colony, int outer_rings);
	void update (const Var &colony, const std::map<std::string, TileView> &view_tiles);
	std::vector<float> build_mask (const Var &colony, const std::map<std::string, TileView> &view_tiles);
};
