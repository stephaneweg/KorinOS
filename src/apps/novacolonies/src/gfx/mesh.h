// mesh.h -- maillages GL (plusieurs surfaces, chacune son matériau), constructeur (SurfaceTool) et primitives aux
// paramètres de Godot (SphereMesh, CylinderMesh, TorusMesh, BoxMesh, QuadMesh, PlaneMesh).
#pragma once
#include <GLES3/gl3.h>
#include <memory>
#include <vector>
#include "gfx/math3d.h"
#include "gfx/shader.h"

struct Vertex
{
	Vec3 p, n;
	Vec2 uv;
	Vec4 c = Vec4 (1, 1, 1, 1);
};

struct Surface
{
	unsigned first = 0, count = 0;
	MatRef material;
};

struct Mesh
{
	GLuint vao = 0, vbo = 0, ibo = 0;
	std::vector<Surface> surfaces;
	AABB aabb;
	std::vector<Vertex> cpu_v;	// gardés pour les calculs (boîtes, recopie)
	std::vector<uint32_t> cpu_i;
	~Mesh ();
	void upload ();
};
using MeshRef = std::shared_ptr<Mesh>;

struct MeshBuilder
{
	std::vector<Vertex> v;
	std::vector<uint32_t> idx;
	std::vector<Surface> surf;
	Vec3 cur_n = Vec3 (0, 1, 0);
	Vec2 cur_uv;
	Vec4 cur_c = Vec4 (1, 1, 1, 1);
	void begin (MatRef m = nullptr);
	uint32_t add (Vec3 p);			// avec la normale, l'UV et la couleur courantes
	uint32_t add (const Vertex &vx);
	void tri (uint32_t a, uint32_t b, uint32_t c) { idx.push_back (a); idx.push_back (b); idx.push_back (c); }
	void generate_normals ();		// normales plates par triangle (sommets non partagés)
	MeshRef build ();
};

namespace Prim {
MeshRef sphere (float radius = 0.5f, float height = 1.0f, int radial = 64, int rings = 32, bool hemisphere = false);
MeshRef cylinder (float top = 0.5f, float bottom = 0.5f, float height = 2.0f, int radial = 64, int rings = 4, bool caps = true);
MeshRef torus (float inner = 0.5f, float outer = 1.0f, int rings = 64, int ring_segments = 32);
MeshRef box (Vec3 size = Vec3 (1, 1, 1));
MeshRef quad (Vec2 size = Vec2 (1, 1));		// QuadMesh : plan XY, face vers +Z
MeshRef plane (Vec2 size = Vec2 (2, 2), int sub = 0);	// PlaneMesh : plan XZ, face vers +Y
MeshRef screen_quad ();				// deux triangles en -1..1 (passes plein écran)
}
