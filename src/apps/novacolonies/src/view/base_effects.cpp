// base_effects.cpp -- porté de scripts/view/base_effects.gd.
#include "view/base_effects.h"
#include "audio/sfx.h"
#include "core/rules.h"
#include "view/fx3d.h"

BaseEffects::BaseEffects () { root = Node3D::make ("BaseEffects"); }

void BaseEffects::clear ()
{
	for (auto &c : root->children) c->queue_free ();
}

static Vec3 forward_rotated (float a) { return Vec3 (0, 0, -1).rotated (Vec3 (0, 1, 0), a); }

// tween d'une position (le nœud est dans le repère de root, à l'origine du monde)
static void move_to (const TweenRef &tw, const NodeRef &m, std::function<Vec3 ()> from, Vec3 to, float dur, int ease)
{
	std::weak_ptr<Node3D> wm = m;
	auto start = std::make_shared<Vec3> ();
	auto begun = std::make_shared<bool> (false);
	tw->method ([wm, from, to, start, begun] (float v) {
		auto n = wm.lock ();
		if (!n) return;
		if (!*begun)
		{
			*start = from ();
			*begun = true;
		}
		n->position = start->lerp (to, v);
	}, 0, 1, dur, ease);
}

void BaseEffects::launch (const Var &ships, Vec3 pad)
{
	int i = 0;
	for (auto &key : pick (ships))
	{
		NodeRef m = ship (key, "player", Color (0.45f, 0.85f, 1.0f));
		m->position = pad + Vec3 ((float) grandf_range (-0.6, 0.6), 0.3f, (float) grandf_range (-0.6, 0.6));
		m->rotation.y = (float) (grandf () * TAU_F);
		Vec3 away = pad + forward_rotated ((float) (grandf () * TAU_F)) * FAR + Vec3 (0, FAR_UP, 0);
		TweenRef tw = Tweens::create (m);
		std::weak_ptr<Node3D> wm = m;
		tw->interval (i * 0.35f);
		tw->callback ([pad] () { Sfx::at ("thruster", pad); });
		auto y0 = std::make_shared<float> (0);
		auto begun = std::make_shared<bool> (false);
		tw->method ([wm, y0, begun, pad] (float v) {
			auto n = wm.lock ();
			if (!n) return;
			if (!*begun)
			{
				*y0 = n->position.y;
				*begun = true;
			}
			n->position.y = *y0 + (pad.y + 3.0f - *y0) * v;
		}, 0, 1, 1.0f, Ease::OUT_SINE);
		tw->callback ([wm, away] () {
			if (auto n = wm.lock ()) face (n, away);
		});
		move_to (tw, m, [wm] () { auto n = wm.lock (); return n ? n->position : Vec3 (); }, away, 2.6f, Ease::IN_QUAD);
		tw->callback ([wm] () {
			if (auto n = wm.lock ()) n->queue_free ();
		});
		i++;
	}
}

void BaseEffects::land (const Var &ships, Vec3 pad)
{
	int i = 0;
	for (auto &key : pick (ships))
	{
		NodeRef m = ship (key, "player", Color (0.45f, 0.85f, 1.0f));
		Vec3 hover = pad + Vec3 ((float) grandf_range (-0.6, 0.6), 3.0f, (float) grandf_range (-0.6, 0.6));
		m->position = pad + forward_rotated ((float) (grandf () * TAU_F)) * FAR + Vec3 (0, FAR_UP, 0);
		m->visible = false;
		TweenRef tw = Tweens::create (m);
		std::weak_ptr<Node3D> wm = m;
		tw->interval (i * 0.4f);
		tw->callback ([wm, hover] () {
			if (auto n = wm.lock ())
			{
				n->visible = true;
				face (n, hover);
			}
			Sfx::at ("engine", hover);
		});
		move_to (tw, m, [wm] () { auto n = wm.lock (); return n ? n->position : Vec3 (); }, hover, 2.6f, Ease::OUT_QUAD);
		tw->method ([wm, hover, pad] (float v) {
			if (auto n = wm.lock ()) n->position.y = hover.y + (pad.y + 0.3f - hover.y) * v;
		}, 0, 1, 1.0f, Ease::IN_OUT_SINE);
		tw->callback ([wm] () {
			if (auto n = wm.lock ()) n->queue_free ();
		});
		i++;
	}
}

static std::vector<NodeRef> alive (const std::vector<std::weak_ptr<Node3D>> &nodes)
{
	std::vector<NodeRef> out;
	for (auto &w : nodes)
		if (auto m = w.lock ())
			if (!m->freed && !m->meta.count ("dead")) out.push_back (m);
	return out;
}

void BaseEffects::raid (const Var &battle, Vec3 center, const std::vector<Vec3> &targets, const std::vector<Vec3> &turrets)
{
	Sfx::ui ("alarm");
	Sfx::at ("engine", center + Vec3 (0, 5, 0));
	const Var &units = battle ("attacker") ("units");
	const Var &last = battle ("rounds").at (battle ("rounds").size () - 1) ("att");
	Var starts = D ();
	long start_total = 0, end_total = 0;
	for (int i = 0; i < units.size (); i++)
	{
		const Var &u = units.at (i);
		starts[u ("key")] = starts.get (u ("key"), 0).i () + u ("start").i ();
		start_total += u ("start").i ();
		end_total += last.at (i).i ();
	}
	auto pirates = std::make_shared<std::vector<std::weak_ptr<Node3D>>> ();
	for (auto &key : pick (starts))
	{
		NodeRef m = ship (key, "pirate", Color (1.0f, 0.45f, 0.2f), 1.3f);
		float ang = (float) (grandf () * TAU_F);
		float r1 = (float) grandf_range (4.0, 7.0), h = (float) grandf_range (4.5, 6.5), r2 = (float) grandf_range (4.0, 7.0);
		Vec3 orbit = center + Vec3 (std::cos (ang) * r1, h, std::sin (ang) * r2);
		m->position = center + Vec3 (std::cos (ang), 0, std::sin (ang)) * FAR + Vec3 (0, FAR_UP, 0);
		face (m, orbit);
		std::weak_ptr<Node3D> wm = m;
		TweenRef tw = Tweens::create (m);
		auto cur = [wm] () { auto n = wm.lock (); return n ? n->position : Vec3 (); };
		move_to (tw, m, cur, orbit, 2.4f, Ease::OUT_QUAD);
		for (int k = 0; k < 3; k++)
		{
			float a2 = ang + (k + 1) * 0.9f;
			Vec3 wp = center + Vec3 (std::cos (a2) * 6.0f, (float) grandf_range (4.5, 6.5), std::sin (a2) * 6.0f);
			tw->callback ([wm, wp] () {
				if (auto n = wm.lock ()) face (n, wp);
			});
			move_to (tw, m, cur, wp, 1.4f, Ease::IN_OUT_SINE);
		}
		pirates->push_back (m);
	}
	int to_kill = (int) std::lround (pirates->size () * (1.0 - (double) end_total / std::max (1.0, (double) start_total)));
	int per_step = (int) std::ceil (to_kill / 6.0);
	NodeRef self = root;
	TweenRef timeline = Tweens::create (root);
	timeline->interval (2.4f);
	auto volley = [pirates, targets, turrets, self] () {
		auto al = alive (*pirates);
		for (auto &m : al)
		{
			if (targets.empty () || grandf () < 0.35) continue;
			Vec3 t = targets[grandi () % targets.size ()];
			Vec3 hit = t + Vec3 ((float) grandf_range (-0.4, 0.4), (float) grandf_range (0.2, 0.9), (float) grandf_range (-0.4, 0.4));
			Fx3D::bolt (self, m->position, hit, Fx3D::SIDE_PIRATE, (float) grandf_range (0, 0.4), 0.45f, true);
		}
		for (auto &tp : turrets)
		{
			if (al.empty ()) break;
			NodeRef target = al[grandi () % al.size ()];
			Fx3D::bolt (self, tp + Vec3 (0, 1.2f, 0), target->position, Fx3D::SIDE_PLAYER, (float) grandf_range (0, 0.3), 0.5f);
		}
	};
	auto kill_one = [pirates, self] () {
		auto al = alive (*pirates);
		if (al.empty ()) return;
		NodeRef m = al[grandi () % al.size ()];
		Fx3D::explosion (self, m->position, 0.7f);
		Fx3D::destroy (m, 4.0f);
	};
	for (int step = 0; step < 8; step++)
	{
		timeline->callback (volley);
		if (step >= 2)
		{
			int n = std::min (per_step, to_kill);
			for (int k = 0; k < n; k++) timeline->callback (kill_one);
			to_kill -= n;
		}
		timeline->interval (0.55f);
	}
	timeline->callback ([pirates, center] () {
		for (auto &m : alive (*pirates))
		{
			Vec3 away = center + forward_rotated ((float) (grandf () * TAU_F)) * FAR + Vec3 (0, FAR_UP, 0);
			face (m, away);
			std::weak_ptr<Node3D> wm = m;
			TweenRef tw = Tweens::create (m);
			move_to (tw, m, [wm] () { auto n = wm.lock (); return n ? n->position : Vec3 (); }, away, 2.5f, Ease::IN_QUAD);
			tw->callback ([wm] () {
				if (auto n = wm.lock ()) n->queue_free ();
			});
		}
	});
}

// représentation d'une flotte : au plus MAX_SHIPS modèles, au prorata des types
std::vector<std::string> BaseEffects::pick (const Var &ships)
{
	std::vector<std::string> out;
	long total = Rules::ships_total (ships);
	if (total <= 0) return out;
	for (auto &key : Defs::SHIP_ORDER.arr ())
	{
		long n = ships.get (key, 0).i ();
		if (n > 0)
			for (long k = 0; k < std::max (1L, (long) std::lround ((double) n / total * MAX_SHIPS)); k++) out.push_back (key.s ());
	}
	if (out.size () > MAX_SHIPS) out.resize (MAX_SHIPS);
	return out;
}

NodeRef BaseEffects::ship (const std::string &key, const std::string &side, Color glow, float scale)
{
	// l'Étoile de la mort reste lisible au-dessus de la base (sinon plus grosse que les bâtiments)
	NodeRef m = Fx3D::unit_model (key, side, SHIP_SCALE * scale * (key == "deathstar" ? 0.35f : 1.0f));
	NodeRef g = Node3D::mesh_instance (Prim::sphere (0.1f * scale, 0.2f * scale), Fx3D::mat ("add", glow));
	g->cast_shadow = false;
	g->position = Vec3 (0.42f * scale, 0, 0);
	m->add_child (g);
	root->add_child (m);
	return m;
}

// oriente le nez du vaisseau (-X local des modèles) vers target
void BaseEffects::face (const NodeRef &m, Vec3 target)
{
	if (!m || m->position.distance_to (target) < 0.01f) return;
	Vec3 s = m->use_basis ? m->basis.get_scale () : m->scale;
	Basis b = Basis::looking_at (target - m->position) * Basis (Vec3 (0, 1, 0), -PI_F / 2);
	m->basis = b.scaled_local (s);
	m->use_basis = true;
}
