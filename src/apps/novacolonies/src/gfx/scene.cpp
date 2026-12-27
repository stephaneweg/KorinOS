// scene.cpp -- voir scene.h.
#include "gfx/scene.h"
#include <algorithm>
#include <cstdlib>

Transform Node3D::local () const
{
	if (use_basis) return Transform (basis, position);
	return Transform (Basis::from_euler (rotation).scaled_local (scale), position);
}

Transform Node3D::global_transform () const
{
	Transform t = local ();
	for (Node3D *p = parent; p; p = p->parent) t = p->local () * t;
	return t;
}

void Node3D::set_global_position (Vec3 p)
{
	if (!parent)
	{
		position = p;
		return;
	}
	position = parent->global_transform ().affine_inverse ().xform (p);
}

void Node3D::look_at (Vec3 target, Vec3 up)
{
	Transform g = global_transform ();
	Vec3 s = local ().basis.get_scale ();
	Basis b = Basis::looking_at (target - g.origin, up);
	if (parent)
	{
		Basis pb = parent->global_transform ().basis.orthonormalized ();
		b = pb.inverse () * b;
	}
	basis = b.scaled_local (s);
	use_basis = true;
}

void Node3D::rotate_y (float a)
{
	if (use_basis) basis = Basis (Vec3 (0, 1, 0), a) * basis;
	else rotation.y += a;
}

void Node3D::add_child (const NodeRef &c)
{
	if (c->parent) c->parent->remove_child (c.get ());
	c->parent = this;
	children.push_back (c);
}

void Node3D::remove_child (Node3D *c)
{
	for (size_t i = 0; i < children.size (); i++)
		if (children[i].get () == c)
		{
			c->parent = nullptr;
			children.erase (children.begin () + i);
			return;
		}
}

void Node3D::clear_children ()
{
	for (auto &c : children) c->parent = nullptr;
	children.clear ();
}

NodeRef Node3D::find (const std::string &n)
{
	for (auto &c : children)
	{
		if (c->name == n) return c;
		if (auto r = c->find (n)) return r;
	}
	return nullptr;
}

void Node3D::each (const std::function<void (Node3D &)> &f)
{
	f (*this);
	for (auto &c : std::vector<NodeRef> (children)) c->each (f);
}

static void aabb_walk (Node3D &n, const Transform &xf, AABB &out)
{
	if (n.mesh && !n.mesh->aabb.empty) out.merge (n.mesh->aabb.transformed (xf));
	for (auto &c : n.children) aabb_walk (*c, xf * c->local (), out);
}

AABB Node3D::visual_aabb ()
{
	AABB out;
	aabb_walk (*this, Transform (), out);
	return out;
}

bool Node3D::visible_in_tree () const
{
	for (const Node3D *n = this; n; n = n->parent)
		if (!n->visible) return false;
	return true;
}

NodeRef Node3D::make (const std::string &name)
{
	auto n = std::make_shared<Node3D> ();
	n->name = name;
	return n;
}

NodeRef Node3D::mesh_instance (MeshRef m, MatRef mat)
{
	auto n = make ();
	n->mesh = std::move (m);
	n->material_override = std::move (mat);
	return n;
}

NodeRef Node3D::omni (Color c, float energy, float range)
{
	auto n = make ("light");
	n->light = true;
	n->light_color = c;
	n->light_energy = energy;
	n->omni_range = range;
	return n;
}

// ---------------------------------------------------------------- Tween

Tween &Tween::prop (float *target, float to, float duration, int ease)
{
	Step s;
	s.target = target;
	s.to = to;
	s.duration = duration;
	s.ease = ease;
	steps.push_back (s);
	return *this;
}

Tween &Tween::prop_from (float *target, float from, float to, float duration, int ease)
{
	prop (target, to, duration, ease);
	steps.back ().from = from;
	steps.back ().from_current = false;
	return *this;
}

Tween &Tween::method (std::function<void (float)> f, float from, float to, float duration, int ease)
{
	Step s;
	s.method = std::move (f);
	s.from = from;
	s.to = to;
	s.from_current = false;
	s.duration = duration;
	s.ease = ease;
	steps.push_back (s);
	return *this;
}

Tween &Tween::interval (float duration)
{
	Step s;
	s.duration = duration;
	steps.push_back (s);
	return *this;
}

Tween &Tween::callback (std::function<void ()> f)
{
	Step s;
	s.callback = std::move (f);
	steps.push_back (s);
	return *this;
}

Tween &Tween::parallel ()
{
	if (!steps.empty ()) steps.back ().parallel = true;	// (marque : la suivante part avec celle-ci)
	return *this;
}

Tween &Tween::delay (float d)
{
	if (!steps.empty ()) steps.back ().delay = d;
	return *this;
}

static float apply_ease (int e, float t)
{
	switch (e)
	{
	case 1: return ease_out_cubic (t);
	case 2: return ease_in_cubic (t);
	case 3: return ease_in_out_sine (t);
	case 4: return ease_out_back (t);
	case 5: return std::sin (t * PI_F / 2);
	case 6: return t * t;
	case 7: return 1 - (1 - t) * (1 - t);
	case 8: return t < 0.5f ? 2 * t * t : 1 - (-2 * t + 2) * (-2 * t + 2) / 2;
	case 9: return 1 - std::cos (t * PI_F / 2);
	case 10: return t >= 1 ? 1 : 1 - std::pow (2.f, -10 * t);
	default: return t;
	}
}

bool Tween::step (float dt)
{
	if (killed) return false;
	if (has_owner && owner.expired ()) return false;
	if (has_owner)
		if (auto o = owner.lock ())
			if (o->freed) return false;
	while (cur < steps.size ())
	{
		// le groupe courant : cette étape et celles qui la suivent en parallèle
		size_t end = cur;
		while (end < steps.size () && steps[end].parallel && end + 1 < steps.size ()) end++;
		bool all_done = true;
		for (size_t k = cur; k <= end; k++)
		{
			Step &s = steps[k];
			s.t += dt;
			float lt = s.t - s.delay;
			if (lt < 0)
			{
				all_done = false;
				continue;
			}
			if (!s.started)
			{
				s.started = true;
				if (s.target && s.from_current) s.from = *s.target;
			}
			float u = s.duration > 0 ? std::min (1.f, lt / s.duration) : 1.f;
			float e = apply_ease (s.ease, u);
			if (s.target) *s.target = s.from + (s.to - s.from) * e;
			if (s.method) s.method (s.from + (s.to - s.from) * e);
			if (u >= 1.f)
			{
				if (s.callback)
				{
					auto cb = s.callback;
					s.callback = nullptr;
					cb ();
					if (killed) return false;
				}
			}
			else all_done = false;
		}
		if (!all_done) return true;
		// (le temps restant n'est pas reporté : assez précis pour des mises en scène)
		cur = end + 1;
		dt = 0;
	}
	return false;
}

namespace Tweens {
static std::vector<TweenRef> s_list;

TweenRef create (const NodeRef &owner)
{
	auto t = std::make_shared<Tween> ();
	if (owner)
	{
		t->owner = owner;
		t->has_owner = true;
	}
	s_list.push_back (t);
	return t;
}

void update (float dt)
{
	auto list = s_list;
	std::vector<TweenRef> keep;
	for (auto &t : list)
		if (t->step (dt)) keep.push_back (t);
	// (des tweens créés pendant la mise à jour)
	for (size_t i = list.size (); i < s_list.size (); i++) keep.push_back (s_list[i]);
	s_list = keep;
}

void clear () { s_list.clear (); }
}

// ---------------------------------------------------------------- mise à jour

static float frand () { return (float) rand () / (float) RAND_MAX; }

static void update_particles (Node3D &n, Particles &p, float dt)
{
	if (!p.started && p.emitting)
	{
		p.started = true;
		p.parts.assign (p.amount, Particles::P ());
		p.emit_acc = 0;
		p.time = 0;
	}
	if (!p.started) return;
	p.time += dt;
	Transform g = n.global_transform ();
	auto spawn = [&] (Particles::P &q) {
		q.age = 0;
		q.life = p.lifetime * (1.f - p.randomness * frand ());
		Vec3 d = p.direction.normalized ();
		float sp = deg2rad (p.spread);
		// direction au hasard dans un cône
		float a = frand () * TAU_F, c = std::cos (sp * frand ());
		Vec3 ax = std::fabs (d.y) < 0.9f ? d.cross (Vec3 (0, 1, 0)).normalized () : d.cross (Vec3 (1, 0, 0)).normalized ();
		Vec3 ay = d.cross (ax);
		float s = std::sqrt (std::max (0.f, 1 - c * c));
		Vec3 dir = d * c + (ax * std::cos (a) + ay * std::sin (a)) * s;
		float v = p.vel_min + (p.vel_max - p.vel_min) * frand ();
		Vec3 start;
		if (p.emission_sphere > 0)
		{
			Vec3 r (frand () * 2 - 1, frand () * 2 - 1, frand () * 2 - 1);
			start = r.normalized () * p.emission_sphere * std::cbrt (frand ());
		}
		q.pos = p.local_coords ? start : g.xform (start);
		q.vel = p.local_coords ? dir * v : g.basis.xform (dir * v);
		q.scale = p.scale_min + (p.scale_max - p.scale_min) * frand ();
		q.damping = p.damping_min + (p.damping_max - p.damping_min) * frand ();
	};
	float cycle = std::max (0.01f, p.lifetime);
	int n_emit = 0;
	if (p.emitting)
	{
		if (p.explosiveness >= 0.99f)
		{
			// tout d'un coup au début de chaque cycle
			if (p.emit_acc <= 0)
			{
				n_emit = p.amount;
				p.emit_acc = cycle;
			}
			p.emit_acc -= dt;
		}
		else
		{
			p.emit_acc += dt * p.amount / cycle;
			n_emit = (int) p.emit_acc;
			p.emit_acc -= n_emit;
		}
	}
	for (auto &q : p.parts)
	{
		if (q.age >= 0)
		{
			q.age += dt;
			if (q.age >= q.life) q.age = -1;
			else
			{
				Vec3 grav = p.local_coords ? g.basis.inverse ().xform (p.gravity) : p.gravity;
				q.vel += grav * dt;
				if (q.damping > 0)
				{
					float sp = q.vel.length ();
					if (sp > 0) q.vel = q.vel * (std::max (0.f, sp - q.damping * dt) / sp);
				}
				q.pos += q.vel * dt;
			}
		}
		if (q.age < 0 && n_emit > 0)
		{
			spawn (q);
			n_emit--;
		}
	}
	if (p.one_shot && p.time > p.lifetime) p.emitting = false;
}

static void walk_update (Node3D &n, float dt, float time)
{
	if (n.process) n.process (n, dt);
	if (n.spin_speed != 0)
	{
		Basis r (n.spin_axis.normalized (), n.spin_speed * dt);
		if (n.use_basis) n.basis = n.basis * r;
		else
		{
			n.basis = Basis::from_euler (n.rotation).scaled_local (n.scale) * r;
			n.use_basis = true;
		}
	}
	if (n.bob)
	{
		if (!n.bob_init)
		{
			n.bob_base = n.position;
			n.bob_phase = frand () * TAU_F;
			n.bob_init = true;
		}
		n.position = n.bob_base + Vec3 (0, std::sin (time * 2.5f + n.bob_phase) * 0.12f, 0);
	}
	if (n.particles) update_particles (n, *n.particles, dt);
	for (size_t i = 0; i < n.children.size ();)
	{
		if (n.children[i]->freed)
		{
			n.children[i]->parent = nullptr;
			n.children.erase (n.children.begin () + i);
			continue;
		}
		NodeRef keep = n.children[i];
		walk_update (*keep, dt, time);
		i++;
	}
}

void scene_update (Node3D &root, float dt, float time) { walk_update (root, dt, time); }
