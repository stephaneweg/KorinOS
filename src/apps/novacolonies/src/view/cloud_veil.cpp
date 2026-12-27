// cloud_veil.cpp -- porté de scripts/view/cloud_veil.gd.
#include "view/cloud_veil.h"
#include "data/cloud_veil_k.h"
#include "view/base_view.h"

void CloudVeil::setup (const Var &colony, int outer_rings)
{
	half = (float) (Defs::HEX_SIZE * Hex::SQRT3 * (double) (colony ("radius").i () + outer_rings + 1));
	node = Node3D::make ("CloudVeil");
	ShaderRef shader = Shaders::load (res ("res://shaders/cloud_veil.gdshader"));
	for (auto &l : CloudVeilK::LAYERS.arr ())
	{
		auto m = std::make_shared<Material> ();
		m->shader = shader;
		m->render_priority = 10 + (int) mats.size ();
		m->set ("half_size", half);
		m->set ("density", l.at (1).f ());
		m->set ("seed_offset", l.at (2).f ());
		m->set ("fade_start", 0.72f);
		m->set ("fade_end", 0.98f);
		auto mi = Node3D::mesh_instance (Prim::plane (Vec2 (half * 2, half * 2)), m);
		mi->position.y = l.at (0).f ();
		mi->cast_shadow = false;
		node->add_child (mi);
		mats.push_back (m);
	}
}

static std::string signature (const Var &colony, const std::map<std::string, TileView> &view_tiles)
{
	int counts[3] = { 0, 0, 0 };
	for (auto &p : colony ("tiles").dct ().items)
	{
		long s = p.second ("s").i ();
		if (s > 0) counts[s - 1]++;
		else
		{
			auto it = view_tiles.find (p.first.sref ());
			if (it != view_tiles.end () && it->second.frontier > 0.5f) counts[2]++;
		}
	}
	return fmt ("%d|%d|%d|%d", { colony ("id").i (), counts[0], counts[1], counts[2] });
}

void CloudVeil::update (const Var &colony, const std::map<std::string, TileView> &view_tiles)
{
	std::string s = signature (colony, view_tiles);
	if (s == sig) return;
	bool first = sig.empty ();
	sig = s;
	auto data = build_mask (colony, view_tiles);
	TexRef tex = Tex::from_rf (MASK_RES, MASK_RES, data.data ());
	TexRef old = first ? tex : tex_new;
	tex_new = tex;
	for (auto &m : mats)
	{
		m->set ("mask_old", old);
		m->set ("mask_new", tex);
		m->set ("reveal", first ? 1.0f : 0.0f);
	}
	if (!first)
	{
		if (tween) tween->kill ();
		tween = Tweens::create (node);
		auto ms = mats;
		tween->method ([ms] (float v) {
			for (auto &m : ms) m->set ("reveal", v);
		}, 0.0f, 1.0f, REVEAL_TIME);
	}
}

// flou boîte séparable par sommes glissantes (bords répliqués)
static std::vector<float> blur (const std::vector<float> &src, int n, int r)
{
	float inv = 1.0f / (2 * r + 1);
	std::vector<float> tmp (n * n), out (n * n);
	for (int y = 0; y < n; y++)
	{
		int row = y * n;
		float acc = 0;
		for (int i = -r; i <= r; i++) acc += src[row + std::clamp (i, 0, n - 1)];
		for (int x = 0; x < n; x++)
		{
			tmp[row + x] = acc * inv;
			acc += src[row + std::min (x + r + 1, n - 1)] - src[row + std::max (x - r, 0)];
		}
	}
	for (int x = 0; x < n; x++)
	{
		float acc = 0;
		for (int i = -r; i <= r; i++) acc += tmp[std::clamp (i, 0, n - 1) * n + x];
		for (int y = 0; y < n; y++)
		{
			out[y * n + x] = acc * inv;
			acc += tmp[std::min (y + r + 1, n - 1) * n + x] - tmp[std::max (y - r, 0) * n + x];
		}
	}
	return out;
}

std::vector<float> CloudVeil::build_mask (const Var &colony, const std::map<std::string, TileView> &view_tiles)
{
	int n = MASK_RES;
	float px = 2.0f * half / n;
	std::vector<float> clear (n * n, 0.0f);
	for (int y = 0; y < n; y++)
		for (int x = 0; x < n; x++)
		{
			V2i h = Hex::from_world (V3 (-half + (x + 0.5) * px, 0.0, -half + (y + 0.5) * px));
			std::string key = Hex::key (h.x, h.y);
			const Var &t = colony ("tiles") (key.c_str ());
			if (t.is_nil ()) continue;
			float v = 0;
			long s = t ("s").i ();
			if (s == 2) v = CloudVeilK::CLEAR_OWNED;
			else if (s == 1) v = CloudVeilK::CLEAR_SPOTTED;
			else
			{
				auto it = view_tiles.find (key);
				if (it != view_tiles.end () && it->second.frontier > 0.5f) v = CloudVeilK::CLEAR_FRONTIER;
			}
			clear[y * n + x] = v;
		}
	return blur (blur (clear, n, 2), n, 2);
}
