// tile_mesh.cpp -- porté de scripts/view/tile_mesh.gd.
#include "view/tile_mesh.h"
#include "core/gd_random.h"

namespace TileMesh {

Vec3 corner (int i, float size)
{
	float a = deg2rad (60.0f * i - 30.0f);
	return Vec3 (size * std::cos (a), 0, size * std::sin (a));
}

// Godot : faces avant dans le sens horaire vues de l'extérieur
void tri (MeshBuilder &st, Vec3 a, Vec3 b, Vec3 c, Vec3 hint, Color color)
{
	Vec3 n = (b - a).cross (c - a).normalized ();
	if (n.dot (hint) > 0.0f) std::swap (b, c);
	else n = -n;
	// (les couleurs de sommet de Godot sont passées telles quelles au shader)
	Vec4 col (color.r, color.g, color.b, color.a);
	for (Vec3 v : { a, b, c })
	{
		Vertex vx;
		vx.p = v;
		vx.n = n;
		vx.uv = Vec2 (v.x, v.z);
		vx.c = col;
		uint32_t i = st.add (vx);
		st.idx.push_back (i);
	}
}

void quad (MeshBuilder &st, Vec3 a, Vec3 b, Vec3 c, Vec3 d, Vec3 hint, Color color)
{
	tri (st, a, b, c, hint, color);
	tri (st, a, c, d, hint, color);
}

void emit_prism (MeshBuilder &st, Vec3 origin, float radius, float depth, float bevel, Color color)
{
	float top_r = radius - bevel;
	float yb = -bevel * 0.8f;
	for (int i = 0; i < 6; i++)
	{
		Vec3 c0 = corner (i, 1.0f), c1 = corner ((i + 1) % 6, 1.0f);
		Vec3 mid = (c0 + c1).normalized ();
		Vec3 t0 = origin + c0 * top_r, t1 = origin + c1 * top_r;
		Vec3 o0 = origin + c0 * radius + Vec3 (0, yb, 0), o1 = origin + c1 * radius + Vec3 (0, yb, 0);
		Vec3 d0 = origin + c0 * radius + Vec3 (0, -depth, 0), d1 = origin + c1 * radius + Vec3 (0, -depth, 0);
		tri (st, origin, t0, t1, Vec3 (0, 1, 0), color);
		quad (st, t0, t1, o1, o0, mid + Vec3 (0, 1, 0), color);
		quad (st, o0, o1, d1, d0, mid, color);
	}
}

MeshRef hex_prism (float radius, float depth, float bevel, Color color)
{
	MeshBuilder st;
	st.begin ();
	emit_prism (st, Vec3 (), radius, depth, bevel, color);
	return st.build ();
}

MeshRef hex_ring (float inner, float outer)
{
	MeshBuilder st;
	st.begin ();
	for (int i = 0; i < 6; i++)
	{
		Vec3 c0 = corner (i, 1.0f), c1 = corner ((i + 1) % 6, 1.0f);
		quad (st, c0 * inner, c1 * inner, c1 * outer, c0 * outer, Vec3 (0, 1, 0), Color (1, 1, 1));
	}
	return st.build ();
}

MeshRef crystal_cluster (long seed_value, int count, float spread, float scale)
{
	GdRng rng ((uint64_t) seed_value);
	MeshBuilder st;
	st.begin ();
	for (int i = 0; i < count; i++)
	{
		float h = (float) rng.randf_range (0.35, 1.0) * scale;
		if (i == 0) h = 1.1f * scale;
		float rad = (float) rng.randf_range (0.08, 0.16) * scale;
		float bx = (float) rng.randf_range (-spread, spread);
		float bz = (float) rng.randf_range (-spread, spread);
		Vec3 base (bx, -0.05f, bz);
		if (i == 0) base = Vec3 (0, -0.05f, 0);
		float a1 = (float) (rng.randf () * TAU_F);
		float a2 = (float) rng.randf_range (-0.45, 0.45);
		float a3 = (float) rng.randf_range (-0.45, 0.45);
		Basis basis = Basis (Vec3 (0, 1, 0), a1) * Basis (Vec3 (1, 0, 0), a2) * Basis (Vec3 (0, 0, 1), a3);
		Vec3 axis_mid = base + basis.xform (Vec3 (0, h * 0.4f, 0));
		Vec3 tip = base + basis.xform (Vec3 (0, h, 0));
		for (int k = 0; k < 6; k++)
		{
			float b0a = k * TAU_F / 6.0f, b1a = (k + 1) * TAU_F / 6.0f;
			Vec3 c0 (std::cos (b0a) * rad, 0, std::sin (b0a) * rad), c1 (std::cos (b1a) * rad, 0, std::sin (b1a) * rad);
			Vec3 b0 = base + basis.xform (c0), b1 = base + basis.xform (c1);
			Vec3 u0 = base + basis.xform (c0 + Vec3 (0, h * 0.72f, 0)), u1 = base + basis.xform (c1 + Vec3 (0, h * 0.72f, 0));
			Vec3 face_hint = (b0 + b1 + u0 + u1) * 0.25f - axis_mid;
			quad (st, b0, b1, u1, u0, face_hint, Color (1, 1, 1));
			tri (st, u0, u1, tip, (u0 + u1 + tip) / 3.0f - axis_mid, Color (1, 1, 1));
		}
	}
	return st.build ();
}
}
