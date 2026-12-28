// planet_mesh.cpp -- porté de scripts/view/planet_mesh.gd.
#include "view/planet_mesh.h"
#include <map>
#include "core/gd_random.h"
#include "data/planet_mesh_k.h"
#include "ui/ui.h"

namespace PlanetMesh {
static std::map<std::string, MeshRef> s_cache;
static MatRef s_mat;

MatRef material ()
{
	if (!s_mat)
	{
		s_mat = std::make_shared<Material> ();
		s_mat->shader = Shaders::load (res ("res://shaders/planet.gdshader"));
		s_mat->no_shadow = true;
	}
	return s_mat;
}

NodeRef create (const std::string &biome, int64_t seed, float radius, int level)
{
	NodeRef mi = Node3D::mesh_instance (mesh (biome, seed, level), material ());
	mi->scale = Vec3 (radius, radius, radius);
	mi->cast_shadow = false;
	return mi;
}

Var look_of (const Var &planets, const std::string &place)
{
	for (auto &pl : planets.arr ())
		if (pl ("name").sref () == place) return D ({ { "biome", pl ("biome") }, { "seed", pl.get ("seed", pl ("id")).i () } });
	return D ({ { "biome", "desert" }, { "seed", 7 } });
}

static void icosphere (int level, std::vector<Vec3> &dirs, std::vector<int> &faces)
{
	float t = (1.0f + std::sqrt (5.0f)) * 0.5f;
	dirs = { { -1, t, 0 }, { 1, t, 0 }, { -1, -t, 0 }, { 1, -t, 0 }, { 0, -1, t }, { 0, 1, t }, { 0, -1, -t }, { 0, 1, -t },
		{ t, 0, -1 }, { t, 0, 1 }, { -t, 0, -1 }, { -t, 0, 1 } };
	for (auto &d : dirs) d = d.normalized ();
	faces = { 0, 11, 5, 0, 5, 1, 0, 1, 7, 0, 7, 10, 0, 10, 11, 1, 5, 9, 5, 11, 4, 11, 10, 2, 10, 7, 6, 7, 1, 8,
		3, 9, 4, 3, 4, 2, 3, 2, 6, 3, 6, 8, 3, 8, 9, 4, 9, 5, 2, 4, 11, 6, 2, 10, 8, 6, 7, 9, 8, 1 };
	for (int l = 0; l < level; l++)
	{
		std::map<long long, int> mids;
		std::vector<int> next;
		for (size_t f = 0; f < faces.size () / 3; f++)
		{
			int v[3] = { faces[f * 3], faces[f * 3 + 1], faces[f * 3 + 2] };
			int m[3];
			for (int e = 0; e < 3; e++)
			{
				int i0 = v[e], i1 = v[(e + 1) % 3];
				long long k = (long long) std::min (i0, i1) * 1000000 + std::max (i0, i1);
				auto it = mids.find (k);
				if (it == mids.end ())
				{
					mids[k] = (int) dirs.size ();
					dirs.push_back ((dirs[i0] + dirs[i1]).normalized ());
					m[e] = (int) dirs.size () - 1;
				}
				else m[e] = it->second;
			}
			next.insert (next.end (), { v[0], m[0], m[2], v[1], m[1], m[0], v[2], m[2], m[1], m[0], m[1], m[2] });
		}
		faces = next;
	}
}

static fastnoiselite::FastNoiseLite noise (int seed, float freq, int octaves, bool fractal = true)
{
	fastnoiselite::FastNoiseLite n;
	n.SetNoiseType (fastnoiselite::FastNoiseLite::NoiseType_OpenSimplex2S);
	n.SetSeed (seed);
	n.SetFrequency (freq);
	n.SetFractalType (fractal ? fastnoiselite::FastNoiseLite::FractalType_FBm : fastnoiselite::FastNoiseLite::FractalType_None);
	n.SetFractalOctaves (octaves);
	n.SetFractalLacunarity (2);
	n.SetFractalGain (0.5f);
	return n;
}

static Color col_of (const Var &v) { return UI::var_color (v); }

MeshRef mesh (const std::string &biome, int64_t seed, int level)
{
	std::string key = biome + ":" + std::to_string (seed) + ":" + std::to_string (level);
	auto it = s_cache.find (key);
	if (it != s_cache.end ()) return it->second;
	const Var &look = PlanetMeshK::LOOKS.has (biome.c_str ()) ? PlanetMeshK::LOOKS (biome.c_str ()) : PlanetMeshK::LOOKS ("desert");
	GdRng rng (gd_string_hash (key.c_str ()));
	std::vector<Vec3> dirs;
	std::vector<int> faces;
	icosphere (level, dirs, faces);
	// désordre des sommets (triangulation moins régulière, comme un modèle sculpté puis décimé)
	float edge = 1.05f / std::pow (2.0f, (float) level);
	for (auto &d : dirs)
	{
		float jx = (float) rng.randf_range (-1, 1), jy = (float) rng.randf_range (-1, 1), jz = (float) rng.randf_range (-1, 1);
		d = (d + Vec3 (jx, jy, jz) * edge * 0.2f).normalized ();
	}
	auto shape = noise ((int) rng.randi (), 1.4f, 4);
	auto bumps = noise ((int) rng.randi (), 9.0f, 5, false);
	auto cracks = noise ((int) rng.randi (), 2.2f, 2);
	auto crack_mask = noise ((int) rng.randi (), 1.1f, 5);
	float relief = look ("relief").f ();
	struct Crater { Vec3 dir; float r, depth; };
	std::vector<Crater> craters;
	for (long c = 0; c < look.get ("craters", 0).i (); c++)
	{
		double x = rng.randfn (), y = rng.randfn (), z = rng.randfn ();
		Vec3 d = Vec3 ((float) x, (float) y, (float) z).normalized ();
		float r = (float) rng.randf_range (0.14, 0.34);
		float depth = look ("crater_depth").f () * (float) rng.randf_range (0.7, 1.2);
		craters.push_back ({ d, r, depth });
	}
	bool has_sea = look.has ("sea");
	float sea_h = look.get ("sea", 0.0).f () * relief;
	size_t n = dirs.size ();
	std::vector<float> h (n), crater_part (n), crack_part (n);
	float crack_w = look.get ("cracks", 0.0).f ();
	for (size_t i = 0; i < n; i++)
	{
		Vec3 d = dirs[i];
		float v = shape.GetNoise (d.x, d.y, d.z) * relief * 1.6f + bumps.GetNoise (d.x, d.y, d.z) * relief * 0.4f;
		float cp = 0;
		for (auto &c : craters)
		{
			float dd = std::acos (clampff (d.dot (c.dir), -1, 1)) / c.r;
			if (dd < 1)
			{
				v += (dd * dd - 1) * c.depth + c.depth * 0.35f * std::pow (dd, 4.0f);
				cp = std::max (cp, 1 - dd * dd);
			}
			else if (dd < 1.5f) v += c.depth * 0.35f * std::pow (1 - (dd - 1) * 2, 2.0f);
		}
		float kp = 0;
		if (crack_w > 0)
		{
			float line = std::fabs (cracks.GetNoise (d.x, d.y, d.z));
			kp = (1 - smoothstepf (crack_w * 0.4f, crack_w, line)) * smoothstepf (-0.25f, 0.15f, crack_mask.GetNoise (d.x, d.y, d.z));
			v -= kp * relief * 0.9f;
		}
		h[i] = v;
		crater_part[i] = cp;
		crack_part[i] = kp;
	}
	Color low = col_of (look ("low")), high = col_of (look ("high"));
	MeshBuilder b;
	b.begin (material ());
	b.v.resize (n);
	for (size_t i = 0; i < n; i++)
	{
		Vertex &vx = b.v[i];
		vx.p = dirs[i] * (1.0f + (has_sea ? std::max (h[i], sea_h) : h[i]));
		vx.n = Vec3 ();
		float raw = h[i];
		Color col = low.lerp (high, clampff (raw / (relief * 2.2f) + 0.5f, 0, 1));
		float glow = 0;
		vx.uv = Vec2 (1, 0);
		float cp = crater_part[i], kp = crack_part[i];
		if (cp > 0)
		{
			col = col.lerp (col_of (look ("crater_col")), clampff (cp * 1.3f, 0, 1));
			glow = look.get ("crater_glow", 0.0).f () * smoothstepf (0.45f, 0.7f, cp);
		}
		if (kp > 0)
		{
			float k = smoothstepf (0.25f, 0.55f, kp);
			col = col.lerp (col_of (look ("crack_col")), k);
			glow = std::max (glow, (float) look.get ("crack_glow", 0.0).f () * k);
		}
		if (has_sea && raw < sea_h)
		{
			col = col_of (look ("sea_col")).lerp (col_of (look ("sea_deep")), clampff ((sea_h - raw) / relief, 0, 1));
			glow = look.get ("sea_glow", 0.0).f ();
			vx.uv = Vec2 (0.35f, 0);
		}
		if (rng.randf () < 0.5) col = col.lightened ((float) rng.randf_range (0.0, 0.03));
		else col = col.darkened ((float) rng.randf_range (0.0, 0.06));
		Vec3 lin = col.linear ();
		vx.c = Vec4 (lin.x, lin.y, lin.z, 1 - glow);
	}
	// faces avant dans le sens horaire vu de l'extérieur ; normales pondérées par l'aire
	for (size_t f = 0; f < faces.size () / 3; f++)
	{
		int ia = faces[f * 3], ib = faces[f * 3 + 1], ic = faces[f * 3 + 2];
		Vec3 a = b.v[ia].p;
		Vec3 nrm = (b.v[ib].p - a).cross (b.v[ic].p - a);
		if (nrm.dot (a + b.v[ib].p + b.v[ic].p) < 0)
		{
			nrm = -nrm;
			std::swap (ib, ic);
		}
		b.v[ia].n += nrm;
		b.v[ib].n += nrm;
		b.v[ic].n += nrm;
		b.tri (ia, ic, ib);
	}
	for (auto &vx : b.v) vx.n = vx.n.normalized ();
	MeshRef m = b.build ();
	s_cache[key] = m;
	return m;
}
}
