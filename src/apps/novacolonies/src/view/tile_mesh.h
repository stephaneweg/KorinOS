// tile_mesh.h -- maillages procéduraux : prismes hexagonaux biseautés, anneaux, grappes de cristaux
// (porté de scripts/view/tile_mesh.gd ; faces avant dans le sens horaire, comme Godot).
#pragma once
#include "gfx/mesh.h"

namespace TileMesh {
void tri (MeshBuilder &st, Vec3 a, Vec3 b, Vec3 c, Vec3 hint, Color color);
void quad (MeshBuilder &st, Vec3 a, Vec3 b, Vec3 c, Vec3 d, Vec3 hint, Color color);
void emit_prism (MeshBuilder &st, Vec3 origin, float radius, float depth, float bevel, Color color);
MeshRef hex_prism (float radius, float depth, float bevel = 0.07f, Color color = Color (1, 1, 1));
MeshRef hex_ring (float inner, float outer);
MeshRef crystal_cluster (long seed_value, int count = 7, float spread = 0.42f, float scale = 1.0f);
Vec3 corner (int i, float size);
}
