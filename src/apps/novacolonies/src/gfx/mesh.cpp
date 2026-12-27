// mesh.cpp -- voir mesh.h.
#include "gfx/mesh.h"

Mesh::~Mesh ()
{
	if (vao) glDeleteVertexArrays (1, &vao);
	if (vbo) glDeleteBuffers (1, &vbo);
	if (ibo) glDeleteBuffers (1, &ibo);
}

void Mesh::upload ()
{
	if (!vao) glGenVertexArrays (1, &vao);
	if (!vbo) glGenBuffers (1, &vbo);
	if (!ibo) glGenBuffers (1, &ibo);
	glBindVertexArray (vao);
	glBindBuffer (GL_ARRAY_BUFFER, vbo);
	glBufferData (GL_ARRAY_BUFFER, cpu_v.size () * sizeof (Vertex), cpu_v.data (), GL_STATIC_DRAW);
	glBindBuffer (GL_ELEMENT_ARRAY_BUFFER, ibo);
	glBufferData (GL_ELEMENT_ARRAY_BUFFER, cpu_i.size () * 4, cpu_i.data (), GL_STATIC_DRAW);
	glEnableVertexAttribArray (0);
	glVertexAttribPointer (0, 3, GL_FLOAT, GL_FALSE, sizeof (Vertex), (void *) offsetof (Vertex, p));
	glEnableVertexAttribArray (1);
	glVertexAttribPointer (1, 3, GL_FLOAT, GL_FALSE, sizeof (Vertex), (void *) offsetof (Vertex, n));
	glEnableVertexAttribArray (2);
	glVertexAttribPointer (2, 2, GL_FLOAT, GL_FALSE, sizeof (Vertex), (void *) offsetof (Vertex, uv));
	glEnableVertexAttribArray (3);
	glVertexAttribPointer (3, 4, GL_FLOAT, GL_FALSE, sizeof (Vertex), (void *) offsetof (Vertex, c));
	glBindVertexArray (0);
	aabb = AABB ();
	for (auto &v : cpu_v) aabb.expand (v.p);
}

void MeshBuilder::begin (MatRef m)
{
	if (!surf.empty () && surf.back ().count == 0 && surf.back ().first == idx.size ())
	{
		surf.back ().material = m;
		return;
	}
	if (!surf.empty ()) surf.back ().count = (unsigned) idx.size () - surf.back ().first;
	Surface s;
	s.first = (unsigned) idx.size ();
	s.material = m;
	surf.push_back (s);
}

uint32_t MeshBuilder::add (Vec3 p)
{
	Vertex vx;
	vx.p = p;
	vx.n = cur_n;
	vx.uv = cur_uv;
	vx.c = cur_c;
	v.push_back (vx);
	return (uint32_t) v.size () - 1;
}

uint32_t MeshBuilder::add (const Vertex &vx)
{
	v.push_back (vx);
	return (uint32_t) v.size () - 1;
}

void MeshBuilder::generate_normals ()
{
	for (size_t i = 0; i + 2 < idx.size (); i += 3)
	{
		Vertex &a = v[idx[i]], &b = v[idx[i + 1]], &c = v[idx[i + 2]];
		// (Godot : faces avant dans le sens horaire vu de face ; la normale va vers l'observateur)
		Vec3 n = (c.p - a.p).cross (b.p - a.p).normalized ();
		a.n = b.n = c.n = n;
	}
}

MeshRef MeshBuilder::build ()
{
	if (surf.empty ()) begin (nullptr);
	surf.back ().count = (unsigned) idx.size () - surf.back ().first;
	auto m = std::make_shared<Mesh> ();
	m->cpu_v = std::move (v);
	m->cpu_i = std::move (idx);
	m->surfaces = std::move (surf);
	m->upload ();
	v.clear ();
	idx.clear ();
	surf.clear ();
	return m;
}

// ---------------------------------------------------------------- primitives

namespace Prim {

// Les primitives sont construites avec des faces « horaires vues de face » comme Godot, puis le rendu
// considère le sens horaire comme avant (glFrontFace (GL_CW)).

MeshRef sphere (float radius, float height, int radial, int rings, bool hemisphere)
{
	MeshBuilder b;
	b.begin ();
	float scale = height * (hemisphere ? 1.0f : 0.5f);
	int point = 0;
	for (int j = 0; j <= rings + 1; j++)
	{
		float v = (float) j / (rings + 1);
		float w, y;
		if (hemisphere)
		{
			w = std::sin (0.5f * PI_F * v);
			y = scale * std::cos (0.5f * PI_F * v);
		}
		else
		{
			w = std::sin (PI_F * v);
			y = scale * std::cos (PI_F * v);
		}
		for (int i = 0; i <= radial; i++)
		{
			float u = (float) i / radial;
			float x = std::sin (u * TAU_F), z = std::cos (u * TAU_F);
			Vertex vx;
			vx.p = Vec3 (x * radius * w, y, z * radius * w);
			vx.n = Vec3 (x * w * scale, radius * (y / scale), z * w * scale).normalized ();
			vx.uv = Vec2 (u, v);
			b.add (vx);
			if (i > 0 && j > 0)
			{
				int prevrow = point - (radial + 1) - 1 + 1;	// (voir SphereMesh de Godot)
				int thisrow = point;
				(void) prevrow;
				int pr = (j - 1) * (radial + 1), tr = j * (radial + 1);
				b.tri (pr + i - 1, pr + i, tr + i - 1);
				b.tri (pr + i, tr + i, tr + i - 1);
				(void) thisrow;
			}
			point++;
		}
	}
	if (hemisphere)
	{
		// fond plat
		uint32_t c0 = (uint32_t) b.v.size ();
		Vertex cv;
		cv.p = Vec3 (0, 0, 0);
		cv.n = Vec3 (0, -1, 0);
		cv.uv = Vec2 (0.5f, 0.5f);
		b.add (cv);
		for (int i = 0; i <= radial; i++)
		{
			float u = (float) i / radial;
			Vertex vx;
			vx.p = Vec3 (std::sin (u * TAU_F) * radius, 0, std::cos (u * TAU_F) * radius);
			vx.n = Vec3 (0, -1, 0);
			b.add (vx);
			if (i > 0) b.tri (c0, c0 + i + 1, c0 + i);
		}
	}
	return b.build ();
}

MeshRef cylinder (float top, float bottom, float height, int radial, int rings, bool caps)
{
	MeshBuilder b;
	b.begin ();
	float side_slope = (bottom - top) / height;
	for (int j = 0; j <= rings + 1; j++)
	{
		float v = (float) j / (rings + 1);
		float radius = top + (bottom - top) * v;
		float y = height * 0.5f - height * v;
		for (int i = 0; i <= radial; i++)
		{
			float u = (float) i / radial;
			float x = std::sin (u * TAU_F), z = std::cos (u * TAU_F);
			Vertex vx;
			vx.p = Vec3 (x * radius, y, z * radius);
			vx.n = Vec3 (x, side_slope, z).normalized ();
			vx.uv = Vec2 (u, v * 0.5f);
			b.add (vx);
			if (i > 0 && j > 0)
			{
				int pr = (j - 1) * (radial + 1), tr = j * (radial + 1);
				b.tri (pr + i - 1, pr + i, tr + i - 1);
				b.tri (pr + i, tr + i, tr + i - 1);
			}
		}
	}
	if (caps)
	{
		for (int side = 0; side < 2; side++)
		{
			float radius = side == 0 ? top : bottom;
			if (radius <= 0) continue;
			float y = side == 0 ? height * 0.5f : -height * 0.5f;
			Vec3 n (0, side == 0 ? 1.f : -1.f, 0);
			uint32_t c0 = (uint32_t) b.v.size ();
			Vertex cv;
			cv.p = Vec3 (0, y, 0);
			cv.n = n;
			cv.uv = Vec2 (0.25f, 0.75f);
			b.add (cv);
			for (int i = 0; i <= radial; i++)
			{
				float u = (float) i / radial;
				Vertex vx;
				vx.p = Vec3 (std::sin (u * TAU_F) * radius, y, std::cos (u * TAU_F) * radius);
				vx.n = n;
				b.add (vx);
				if (i > 0)
				{
					if (side == 0) b.tri (c0, c0 + i, c0 + i + 1);
					else b.tri (c0, c0 + i + 1, c0 + i);
				}
			}
		}
	}
	return b.build ();
}

MeshRef torus (float inner, float outer, int rings, int ring_segments)
{
	MeshBuilder b;
	b.begin ();
	float min_r = std::min (inner, outer), max_r = std::max (inner, outer);
	float radius = (max_r - min_r) * 0.5f;
	for (int i = 0; i <= rings; i++)
	{
		float inc_i = (float) i / rings;
		float angi = inc_i * TAU_F;
		Vec2 normali (std::sin (angi), std::cos (angi));
		for (int j = 0; j <= ring_segments; j++)
		{
			float inc_j = (float) j / ring_segments;
			float angj = inc_j * TAU_F;
			Vec2 normalj (-std::cos (angj), std::sin (angj));
			Vec2 normalk = normalj * radius + Vec2 (min_r + radius, 0);
			Vertex vx;
			vx.p = Vec3 (normali.x * normalk.x, normalk.y, normali.y * normalk.x);
			vx.n = Vec3 (normali.x * normalj.x, normalj.y, normali.y * normalj.x);
			vx.uv = Vec2 (inc_i, inc_j);
			b.add (vx);
			if (i > 0 && j > 0)
			{
				int a = (ring_segments + 1) * i + j - 1, bb = (ring_segments + 1) * (i - 1) + j - 1;
				int c = (ring_segments + 1) * (i - 1) + j, d = (ring_segments + 1) * i + j;
				b.tri (a, bb, c);
				b.tri (a, c, d);
			}
		}
	}
	return b.build ();
}

MeshRef box (Vec3 s)
{
	MeshBuilder b;
	b.begin ();
	Vec3 h = s * 0.5f;
	const Vec3 N[6] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
	for (auto n : N)
	{
		Vec3 u = std::fabs (n.y) > 0.5f ? Vec3 (1, 0, 0) : Vec3 (0, 1, 0);
		Vec3 w = n.cross (u);
		Vec3 c = n * h;
		Vec3 du = u * h, dw = w * h;
		uint32_t base = (uint32_t) b.v.size ();
		b.cur_n = n;
		b.cur_uv = Vec2 (0, 0); b.add (c - du - dw);
		b.cur_uv = Vec2 (1, 0); b.add (c + du - dw);
		b.cur_uv = Vec2 (1, 1); b.add (c + du + dw);
		b.cur_uv = Vec2 (0, 1); b.add (c - du + dw);
		// horaire vu de l'extérieur
		b.tri (base, base + 2, base + 1);
		b.tri (base, base + 3, base + 2);
	}
	return b.build ();
}

MeshRef quad (Vec2 s)
{
	MeshBuilder b;
	b.begin ();
	b.cur_n = Vec3 (0, 0, 1);
	b.cur_uv = Vec2 (0, 1); b.add (Vec3 (-s.x / 2, -s.y / 2, 0));
	b.cur_uv = Vec2 (1, 1); b.add (Vec3 (s.x / 2, -s.y / 2, 0));
	b.cur_uv = Vec2 (1, 0); b.add (Vec3 (s.x / 2, s.y / 2, 0));
	b.cur_uv = Vec2 (0, 0); b.add (Vec3 (-s.x / 2, s.y / 2, 0));
	b.tri (0, 2, 1);
	b.tri (0, 3, 2);
	return b.build ();
}

MeshRef plane (Vec2 s, int sub)
{
	MeshBuilder b;
	b.begin ();
	b.cur_n = Vec3 (0, 1, 0);
	int n = sub + 1;
	for (int j = 0; j <= n; j++)
		for (int i = 0; i <= n; i++)
		{
			b.cur_uv = Vec2 ((float) i / n, (float) j / n);
			b.add (Vec3 (-s.x / 2 + s.x * i / n, 0, -s.y / 2 + s.y * j / n));
		}
	for (int j = 0; j < n; j++)
		for (int i = 0; i < n; i++)
		{
			uint32_t a = j * (n + 1) + i;
			b.tri (a, a + 1, a + n + 1);
			b.tri (a + 1, a + n + 2, a + n + 1);
		}
	return b.build ();
}

MeshRef screen_quad ()
{
	static MeshRef q;
	if (q) return q;
	MeshBuilder b;
	b.begin ();
	b.add (Vec3 (-1, -1, 0));
	b.add (Vec3 (1, -1, 0));
	b.add (Vec3 (1, 1, 0));
	b.add (Vec3 (-1, 1, 0));
	b.tri (0, 1, 2);
	b.tri (0, 2, 3);
	q = b.build ();
	return q;
}
}
