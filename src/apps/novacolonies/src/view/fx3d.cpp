// fx3d.cpp -- porté de scripts/view/fx3d.gd.
#include "view/fx3d.h"
#include <map>
#include <random>
#include "audio/sfx.h"
#include "data/fx3d_k.h"
#include "view/models.h"

static std::mt19937 &rng_g ()
{
	static std::mt19937 r (std::random_device {} ());
	return r;
}
double grandf () { return std::uniform_real_distribution<double> (0.0, 1.0) (rng_g ()); }
long grandi () { return (long) (rng_g () () & 0x7fffffff); }
double grandf_range (double a, double b) { return a + (b - a) * grandf (); }

namespace Fx3D {
const Color SIDE_PLAYER (0.35f, 0.85f, 1.0f), SIDE_PIRATE (1.0f, 0.36f, 0.2f);
const Color ACCENT_PIRATE (0.95f, 0.22f, 0.12f);
static std::map<std::string, MatRef> s_mats;

Color side_color (const std::string &side) { return side == "pirate" ? SIDE_PIRATE : SIDE_PLAYER; }

float ship_scale (const std::string &key) { return Fx3DK::SHIP_SCALE.get (key, 1.0).f (); }

MatRef mat (const std::string &kind, Color col)
{
	char key[64];
	snprintf (key, sizeof key, "%s:%08x", kind.c_str (), col.to_rgb () << 8 | (unsigned) (col.a * 255));
	auto it = s_mats.find (key);
	if (it != s_mats.end ()) return it->second;
	StdMat m;
	m.unshaded = true;
	if (kind == "pirate")
	{
		m.albedo = Color (1.0f, 0.15f, 0.08f, 0.3f);
		m.transparent = true;
	}
	else if (kind == "bolt") m.albedo = Color (col.r * 4.0f, col.g * 4.0f, col.b * 4.0f);
	else if (kind == "add")
	{
		m.albedo = col;
		m.cull_disabled = true;
	}
	else if (kind == "fire")
	{
		m.vertex_color = true;
		m.transparent = true;
	}
	MatRef r = m.make ();
	if (kind == "add")
	{
		// BLEND_MODE_ADD : même shader en mélange additif
		std::string code = "shader_type spatial;\nrender_mode unshaded, cull_disabled, blend_add;\nuniform vec4 albedo : source_color = vec4(1.0);\nvoid fragment() {\n\tALBEDO = albedo.rgb;\n}\n";
		auto a = std::make_shared<Material> ();
		a->shader = Shaders::compile (code, "fx_add");
		a->set_color ("albedo", col, true);
		r = a;
	}
	r->no_shadow = true;
	s_mats[key] = r;
	return r;
}

NodeRef unit_model (const std::string &key, const std::string &side, float scale, Color accent)
{
	NodeRef root = Node3D::make (key);
	Color band = accent.a > 0 ? accent : (side == "pirate" ? ACCENT_PIRATE : Models::PLAYER_ACCENT);
	NodeRef body = key == "turret" ? Models::building ("turret", 1) : Models::ship (key, band);
	float s = ship_scale (key) * scale;
	body->scale = Vec3 (s, s, s);
	float base_y = key == "turret" ? -0.8f * scale : 0.0f;
	body->position.y = base_y;
	root->add_child (body);
	root->meta["base_y"] = base_y;
	root->meta["phase"] = (float) (grandf () * TAU_F);
	// voile rouge des pirates : seulement pour les modèles en blocs (les CraftPix ont leur bande colorée)
	if (side == "pirate" && !Models::has_craftpix (key))
		body->each ([] (Node3D &n) {
			if (n.mesh) n.material_overlay = mat ("pirate");
		});
	return root;
}

void bolt (const NodeRef &parent, Vec3 from, Vec3 to, Color col, float delay, float size, bool explode)
{
	NodeRef b = Node3D::mesh_instance (Prim::box (Vec3 (0.18f, 0.18f, 2.2f) * size), mat ("bolt", col));
	b->cast_shadow = false;
	b->visible = false;
	parent->add_child (b);
	b->position = from;
	if (from.distance_to (to) > 1e-4f) b->set_basis (Basis::looking_at (to - from));
	std::weak_ptr<Node3D> wb = b;
	std::weak_ptr<Node3D> wp = parent;
	TweenRef tw = Tweens::create (b);
	tw->interval (delay);
	tw->callback ([wb, from, size] () {
		if (auto n = wb.lock ()) n->visible = true;
		Sfx::at (size < 0.9f ? "laser_small" : "laser_large", from);
	});
	tw->method ([wb, from, to] (float v) {
		if (auto n = wb.lock ()) n->position = from.lerp (to, v);
	}, 0, 1, 0.32f);
	tw->callback ([wp, to, size, explode] () {
		auto p = wp.lock ();
		if (!p) return;
		if (explode) explosion (p, to, size * 0.5f);
		else impact (p, to, size);
	});
	tw->callback ([wb] () {
		if (auto n = wb.lock ()) n->queue_free ();
	});
}

void impact (const NodeRef &parent, Vec3 pos, float size)
{
	NodeRef s = Node3D::mesh_instance (Prim::sphere (0.5f * size, 1.0f * size), mat ("add", Color (0.2f, 0.45f, 1.0f)));
	s->cast_shadow = false;
	parent->add_child (s);
	s->position = pos;
	s->scale = Vec3 (0.3f, 0.3f, 0.3f);
	Sfx::at ("shield", pos);
	std::weak_ptr<Node3D> ws = s;
	TweenRef tw = Tweens::create (s);
	tw->method ([ws] (float v) {
		if (auto n = ws.lock ()) n->scale = Vec3 (v, v, v);
	}, 0.3f, 1.3f, 0.25f);
	tw->callback ([ws] () {
		if (auto n = ws.lock ()) n->queue_free ();
	});
}

void explosion (const NodeRef &parent, Vec3 pos, float size)
{
	Sfx::at (size < 1.2f ? "explosion" : "explosion_big", pos);
	NodeRef pn = Node3D::make ("explosion");
	pn->particles = std::make_unique<Particles> ();
	Particles &p = *pn->particles;
	p.local_coords = true;
	p.emitting = false;
	p.one_shot = true;
	p.amount = 36;
	p.lifetime = 1.3f;
	p.explosiveness = 1.0f;
	p.direction = Vec3 (0, 1, 0);
	p.spread = 180.0f;
	p.vel_min = 2.0f * size;
	p.vel_max = 6.5f * size;
	p.gravity = Vec3 ();
	p.damping_min = 2.0f * size;
	p.damping_max = 4.0f * size;
	p.scale_min = 0.8f;
	p.scale_max = 2.4f;
	// les particules rétrécissent jusqu'à disparaître : 1 → 0,75 à mi-vie → 0
	p.scale_curve = { 1.0f, 0.875f, 0.75f, 0.375f, 0.0f };
	p.mesh = Prim::sphere (0.14f * size, 0.28f * size, 6, 3);
	p.material = mat ("fire");
	// dégradé (0 : jaune pâle, 0,25 : orange, 1 : rouge transparent), échantillonné régulièrement
	Color c0 (1.0f, 0.95f, 0.7f, 1.0f), c1 (1.0f, 0.45f, 0.1f, 1.0f), c2 (0.6f, 0.12f, 0.05f, 0.0f);
	p.ramp = { c0, c1, c1.lerp (c2, 1.0f / 3), c1.lerp (c2, 2.0f / 3), c2 };
	parent->add_child (pn);
	pn->position = pos;
	p.restart ();
	std::weak_ptr<Node3D> wpn = pn;
	TweenRef pt = Tweens::create (pn);
	pt->interval (2.0f);
	pt->callback ([wpn] () {
		if (auto n = wpn.lock ()) n->queue_free ();
	});
	NodeRef light = Node3D::omni (Color (1.0f, 0.6f, 0.25f), 6.0f, 7.0f * size);
	parent->add_child (light);
	light->position = pos;
	TweenRef lt = Tweens::create (light);
	lt->prop (&light->light_energy, 0.0f, 0.7f);
	std::weak_ptr<Node3D> wl = light;
	lt->callback ([wl] () {
		if (auto n = wl.lock ()) n->queue_free ();
	});
}

void destroy (const NodeRef &node, float fall)
{
	node->meta["dead"] = 1;
	Transform start = node->local ();
	Vec3 s0 = node->scale, r0 = node->rotation, p0 = node->position;
	Vec3 dr ((float) grandf_range (-2, 2), (float) grandf_range (-3, 3), (float) grandf_range (-2, 2));
	Vec3 dp ((float) grandf_range (-1, 1), -fall, (float) grandf_range (-1, 1));
	bool had_basis = node->use_basis;
	Basis b0 = node->basis;
	std::weak_ptr<Node3D> wn = node;
	TweenRef tw = Tweens::create (node);
	tw->method ([=] (float v) {
		auto n = wn.lock ();
		if (!n) return;
		// rotation et position sur 0,6 s, échelle de 0,1 à 0,6 s
		float k = std::min (1.0f, v / 0.6f);
		float ks = clampff ((v - 0.1f) / 0.5f, 0, 1);
		Vec3 sc = s0 * (1.0f + (0.05f - 1.0f) * ks);
		n->position = p0 + dp * k;
		if (had_basis)
		{
			n->basis = (b0.orthonormalized () * Basis::from_euler (dr * k)).scaled_local (b0.get_scale () * (1.0f + (0.05f - 1.0f) * ks));
			n->use_basis = true;
		}
		else
		{
			n->rotation = r0 + dr * k;
			n->scale = sc;
		}
	}, 0, 0.6f, 0.6f);
	tw->callback ([wn] () {
		if (auto n = wn.lock ()) n->queue_free ();
	});
	(void) start;
}
}
