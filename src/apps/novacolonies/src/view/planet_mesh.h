// planet_mesh.h -- planètes sculptées façon figurines (porté de scripts/view/planet_mesh.gd) : icosphère
// désordonnée, relief par bruit, cratères, fissures, mers ; couleurs de sommet (alpha = 1 - lueur) et shader planet.
#pragma once
#include "core/common.h"
#include "gfx/scene.h"

namespace PlanetMesh {
NodeRef create (const std::string &biome, int64_t seed, float radius, int level = 4);
Var look_of (const Var &planets, const std::string &place);	// {biome, seed}
MeshRef mesh (const std::string &biome, int64_t seed, int level = 4);
MatRef material ();
}
