// fx3d.h -- effets 3D partagés (porté de scripts/view/fx3d.gd) : vaisseaux animables, tirs laser, impacts de
// bouclier, explosions, destruction. Les positions sont dans le repère du parent donné.
#pragma once
#include "gfx/scene.h"

namespace Fx3D {
extern const Color SIDE_PLAYER, SIDE_PIRATE;		// SIDE_COLORS
extern const Color ACCENT_PIRATE;			// SHIP_ACCENTS.pirate
Color side_color (const std::string &side);
float ship_scale (const std::string &key);
MatRef mat (const std::string &kind, Color col = Color (1, 1, 1));
NodeRef unit_model (const std::string &key, const std::string &side, float scale = 1.0f, Color accent = Color (0, 0, 0, 0));
void bolt (const NodeRef &parent, Vec3 from, Vec3 to, Color col, float delay, float size = 1.0f, bool explode = false);
void impact (const NodeRef &parent, Vec3 pos, float size = 1.0f);
void explosion (const NodeRef &parent, Vec3 pos, float size = 1.0f);
void destroy (const NodeRef &node, float fall = 1.5f);
}

// hasard global de Godot (randf, randi, randf_range)
double grandf ();
long grandi ();
double grandf_range (double a, double b);
