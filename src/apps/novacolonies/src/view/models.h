// models.h -- composition des modèles 3D (porté de scripts/view/models.gd) : bâtiments (KayKit Space Base Bits)
// par tranche de niveau, décor, vaisseaux (blocs OBJ, modèles CraftPix à bande teinte, Étoile de la mort
// procédurale), effets procéduraux, matériaux du jeu, chantier (coupe) et fantôme de placement.
#pragma once
#include "core/common.h"
#include "core/gd_random.h"
#include "gfx/scene.h"

namespace Models {
extern std::string ship_set;		// "mix" (par défaut) ou "cruisers"
extern const Color PLAYER_ACCENT;
extern const Vec3 DEATH_STAR_DISH;

NodeRef kaykit (const std::string &name);
NodeRef part (const std::string &name);
NodeRef add (const NodeRef &parent, const std::string &name, Vec3 pos = Vec3 (), float rot_y = 0, float s = 1);
int look_index (const std::string &type, long level, long size = 3);
int look_size (const std::string &type, long level, long size = 3);
NodeRef building (const std::string &type, long level, long size = 3);
bool has_craftpix (const std::string &type);
NodeRef ship (const std::string &type, Color accent = PLAYER_ACCENT);
NodeRef craftpix_ship (const std::string &type, Color accent);
MatRef craftpix_material (Color accent);
NodeRef death_star ();
NodeRef fx (const std::string &name);
MeshRef crystal_mesh (int variant);
void set_alt (const NodeRef &node);
void decorate (const NodeRef &parent, const Var &tile, const std::string &biome);
NodeRef tree (GdRng &rng);
NodeRef drone ();
NodeRef work_site ();
NodeRef smoke ();
void apply_ghost (const NodeRef &node, bool valid);
std::vector<MatRef> apply_construction (const NodeRef &node);	// les matériaux dont animer cut_y
AABB visual_aabb (const NodeRef &node);
MatRef mat (const std::string &key);
}
