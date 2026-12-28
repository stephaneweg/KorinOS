// battle_cinematic.cpp -- porté de scripts/ui/battle_cinematic.gd (version PC) : déroulé en liste d'événements
// datés, joué à chaque image (passer, rejouer ou fermer à tout moment).
#include "ui/battle_cinematic.h"
#include <algorithm>
#include "audio/sfx.h"
#include "core/game.h"
#include "core/rules.h"
#include "view/fx3d.h"
#include "view/models.h"
#include "view/planet_mesh.h"

using namespace UI;

static const float INTRO = 3.2f, ROUND_TIME = 3.6f, SIDE_X = 12.0f, SUPERLASER_TIME = 5.2f;
static const int MAX_MODELS = 6;
static const Color SUPERLASER_COLOR (0.35f, 1.0f, 0.45f);

struct Cinematic : BattleCinematic
{
	Var battle;
	NodeRef world;
	Environment env;
	Camera cam;
	RenderTarget rt;
	TweenRef cam_tween;
	NodeRef planet;
	Vec3 look;
	struct Stack { std::string key; long start; std::vector<NodeRef> models; };
	struct Side { std::string side; std::vector<Stack> stacks; };
	std::map<std::string, Side> sides;
	std::map<std::string, std::vector<std::shared_ptr<Label>>> labels;
	std::vector<std::pair<float, std::function<void ()>>> events;
	float clock = 0, time = 0;
	std::shared_ptr<Label> round_label, banner_label;
	std::shared_ptr<PanelContainer> banner;
	std::shared_ptr<Button> skip, replay;
	bool lasered = false;
	int round = 0;
	bool closing = false;

	Cinematic (const Var &b) : battle (b)
	{
		set_anchors_and_offsets_preset (PRESET_FULL_RECT);
		mouse_filter = MOUSE_FILTER_STOP;
		env.sky = std::make_shared<Material> ();
		env.sky->shader = Shaders::load (res ("res://shaders/sky.gdshader"));
		env.ambient = Color (0.45f, 0.5f, 0.72f);
		env.ambient_energy = 0.7f;
		env.glow_intensity = 0.9f;
		env.saturation = 1.15f;
		env.contrast = 1.0f;
		env.exposure = 1.0f;
		env.sun_rot_deg = Vec3 (-35, -60, 0);
		env.sun_energy = 1.4f;
		env.sun_color = Color (1.0f, 0.93f, 0.82f);
		env.fill_rot_deg = Vec3 (-20, 120, 0);
		env.fill_energy = 0.6f;
		env.fill_color = Color (0.5f, 0.6f, 1.0f);
		env.shadows = false;
		cam.fov = 50;
		cam.zfar = 1000;
		build_overlay ();
		play ();
		process = [this] (Control &, float dt) { step (dt); };
	}

	void close () override
	{
		if (closing) return;
		closing = true;
		queue_free ();
	}

	void at (float t, std::function<void ()> f) { events.push_back ({ t, std::move (f) }); }
	void sort_events () { std::stable_sort (events.begin (), events.end (), [] (auto &a, auto &b) { return a.first < b.first; }); }

	void play ()
	{
		events.clear ();
		clock = 0;
		round = 0;
		lasered = false;
		banner->visible = false;
		replay->visible = false;
		skip->visible = true;
		build_scene ();
		update_labels (0);
		round_label->text = tr ("Les flottes approchent…");
		shot (Vec3 (0, 15, 36), Vec3 (), Vec3 (10, -4, -8), INTRO + 0.5f);
		for (auto &sp : sides)
			for (auto &st : sp.second.stacks)
				for (auto &m : st.models)
				{
					Vec3 home (m->meta["hx"], m->meta["hy"], m->meta["hz"]);
					Vec3 from = m->position;
					std::weak_ptr<Node3D> wm = m;
					TweenRef tw = Tweens::create (m);
					tw->method ([wm, from, home] (float v) {
						if (auto n = wm.lock ()) n->position = from.lerp (home, v);
					}, 0, 1, (float) grandf_range (2.2, 3.0), Ease::OUT_QUAD);
				}
		int rounds = battle ("rounds").size ();
		for (int r = 1; r < rounds; r++)
		{
			float t0 = INTRO + (r - 1) * ROUND_TIME;
			at (t0, [this, r] () { begin_round (r); });
			at (t0 + 0.3f, [this] () { fire_volley (); });
			at (t0 + 1.9f, [this, r] () { apply_losses (r, true); });
		}
		float end = INTRO + std::max (0, rounds - 1) * ROUND_TIME + 0.6f;
		if (battle.get ("superlaser", false).b ())
		{
			at (end, [this] () { superlaser (); });
			end += SUPERLASER_TIME;
		}
		at (end, [this] () { outro (); });
		sort_events ();
	}

	void step (float dt)
	{
		clock += dt;
		time += dt;
		if (planet) planet->rotate_y (dt * 0.04f);
		while (!events.empty () && events[0].first <= clock)
		{
			auto f = events[0].second;
			events.erase (events.begin ());
			f ();
			if (closing) return;
		}
		cam.xf = Transform::looking_at (cam.xf.origin, look);
		for (auto &sp : sides)
			for (auto &st : sp.second.stacks)
				for (auto &m : st.models)
					if (!m->freed && !m->meta.count ("dead") && !m->children.empty ())
						m->children[0]->position.y = m->meta["base_y"] + std::sin (time * 1.6f + m->meta["phase"]) * 0.18f;
		scene_update (*world, dt, time);
	}

	void begin_round (int r)
	{
		round = r;
		round_label->text = fmt (tr ("Round %d / %d"), { r, battle ("rounds").size () - 1 });
		// plans assez larges pour ne jamais passer à travers une flotte au premier plan
		if (r % 3 == 1) shot (Vec3 (-SIDE_X - 22, 10, 26), Vec3 (2, 0, 0), Vec3 (6, 1, -4), ROUND_TIME);
		else if (r % 3 == 2) shot (Vec3 (SIDE_X + 22, 11, -24), Vec3 (-2, 0, 0), Vec3 (-6, 1, 4), ROUND_TIME);
		else shot (Vec3 (0, 30, 24), Vec3 (), Vec3 (8, -3, 4), ROUND_TIME);
	}

	void outro ()
	{
		events.clear ();
		int last = battle ("rounds").size () - 1;
		if (battle.get ("superlaser", false).b () && !lasered)
		{
			lasered = true;
			for (auto &m : turret_models ())
			{
				m->meta["dead"] = 1;
				m->queue_free ();
			}
		}
		apply_losses (last, false);
		round_label->text = "";
		auto res = result_text ();
		banner_label->text = res.first;
		banner_label->add_color ("font_color", res.second);
		banner->visible = true;
		skip->visible = false;
		replay->visible = true;
		shot (Vec3 (0, 8, 30), Vec3 (), Vec3 (-8, 3, -4), 8.0f);
		if (battle.get ("pillage", false).b () && !Rules::colony_by_id (G.state, battle.get ("colony_id", -1).i ()).empty ())
		{
			round_label->text = tr ("Les assaillants descendent sur la colonie…");
			at (clock + 2.8f, [this] () {
				if (on_pillage) on_pillage (battle);
				close ();
			});
		}
	}

	std::pair<std::string, Color> result_text ()
	{
		std::string winner = battle ("winner").s ();
		bool player_attacks = battle ("attacker") ("side").sref () == "player";
		if (winner == "draw") return { tr ("COMBAT INDÉCIS"), GOLD };
		if (battle ("attacker") ("side").sref () != "player" && battle ("defender") ("side").sref () != "player")
		{
			// bataille observée entre deux autres camps
			Var names = battle.get ("names", D ());
			std::string side = winner == "attacker" ? "att" : "def";
			return { fmt (tr ("VICTOIRE DE %s"), { to_upper (tr (names (side.c_str ()).get ("name", "?"))) }), GOLD };
		}
		bool player_won = (winner == "attacker") == player_attacks;
		if (player_attacks) return player_won ? std::make_pair (tr ("VICTOIRE !"), GREEN.lightened (0.3f)) : std::make_pair (tr ("DÉFAITE"), RED);
		return player_won ? std::make_pair (tr ("RAID REPOUSSÉ !"), GREEN.lightened (0.3f)) : std::make_pair (tr ("COLONIE PILLÉE"), RED);
	}

	void shot (Vec3 from, Vec3 lk, Vec3 drift, float duration)
	{
		if (cam_tween) cam_tween->kill ();
		look = lk;
		cam.xf = Transform::looking_at (from, look);
		cam_tween = Tweens::create ();
		cam_tween->method ([this, from, drift] (float v) {
			if (!closing) cam.xf.origin = from + drift * v;
		}, 0, 1, duration, Ease::IN_OUT_SINE);
	}

	// ---------------------------------------------------------------- scène 3D

	void build_scene ()
	{
		if (world) world->queue_free ();
		sides.clear ();
		world = Node3D::make ("cinematic");
		Var lk = PlanetMesh::look_of (G.state.get ("planets", A ()), battle.get ("place", "").s ());
		planet = PlanetMesh::create (lk ("biome").s (), lk ("seed").i (), 90.0f, 5);
		planet->position = Vec3 (30, -120, -160);
		world->add_child (planet);
		spawn_side ("att", battle ("attacker"), -1.0f);
		spawn_side ("def", battle ("defender"), 1.0f);
	}

	void spawn_side (const std::string &id, const Var &info, float dir)
	{
		std::vector<Stack> stacks;
		Color accent (0, 0, 0, 0);
		Var names = battle.get ("names", D ());
		if (names.has (id.c_str ()))
		{
			const Var &c = names (id.c_str ()) ("color");
			accent = Color (c.at (0).f (), c.at (1).f (), c.at (2).f ());
		}
		const Var &units = info ("units");
		for (int i = 0; i < units.size (); i++)
		{
			const Var &u = units.at (i);
			std::string key = u ("key").s ();
			long start = std::max (1L, u ("start").i ());
			// Étoile de la mort : un seul modèle colossal en retrait ; tourelles : aucun modèle (au sol)
			bool big = key == "deathstar";
			long n = key == "turret" ? 0 : std::min (start, big ? 1L : (long) MAX_MODELS);
			std::vector<NodeRef> models;
			for (long j = 0; j < n; j++)
			{
				NodeRef m = Fx3D::unit_model (key, info ("side").s (), 1.0f, accent);
				Vec3 home (dir * (SIDE_X + i * 3.4f + (float) grandf_range (-0.5, 0.5)), (float) grandf_range (-1.0, 1.0) + (i % 2) * 1.2f,
					(j - (n - 1) * 0.5f) * 2.8f + (float) grandf_range (-0.4, 0.4));
				if (big) home = Vec3 (dir * (SIDE_X + units.size () * 3.4f + 12.0f), 6.0f, -6.0f);
				m->meta["hx"] = home.x;
				m->meta["hy"] = home.y;
				m->meta["hz"] = home.z;
				m->position = home + Vec3 (dir * 50.0f, (float) grandf_range (-3.0, 3.0), 0);
				if (dir < 0) m->rotation.y = PI_F;
				world->add_child (m);
				models.push_back (m);
			}
			stacks.push_back ({ key, start, models });
		}
		sides[id] = { info ("side").s (), stacks };
	}

	static std::vector<NodeRef> alive_in (const Stack &st)
	{
		std::vector<NodeRef> out;
		for (auto &m : st.models)
			if (!m->freed && !m->meta.count ("dead")) out.push_back (m);
		return out;
	}

	std::vector<NodeRef> alive_models (const std::string &id)
	{
		std::vector<NodeRef> out;
		for (auto &st : sides[id].stacks)
		{
			auto a = alive_in (st);
			out.insert (out.end (), a.begin (), a.end ());
		}
		return out;
	}

	// ---------------------------------------------------------------- tirs, impacts, pertes

	void fire_volley ()
	{
		bool ground = planet != nullptr;
		for (std::string id : { "att", "def" })
		{
			std::string enemy = id == "att" ? "def" : "att";
			auto targets = alive_models (enemy);
			bool enemy_turrets = ground && turrets_alive (enemy) > 0;
			Color col = Fx3D::side_color (sides[id].side);
			if (!targets.empty () || enemy_turrets)
				for (auto &s : alive_models (id))
					for (int k = 0; k < 2; k++)
					{
						if (targets.empty () || (enemy_turrets && grandf () < 0.25))
						{
							Vec3 hit = ground_point (s->position);
							Fx3D::bolt (world, s->position, hit, col, (float) grandf_range (0, 1.4), 1.0f, true);
						}
						else
						{
							NodeRef t = targets[grandi () % targets.size ()];
							Vec3 jitter ((float) grandf_range (-0.6, 0.6), (float) grandf_range (-0.4, 0.4), (float) grandf_range (-0.6, 0.6));
							Fx3D::bolt (world, s->position, t->position + jitter, col, (float) grandf_range (0, 1.4));
						}
					}
			// tourelles de ce camp : tirs depuis la surface de la planète vers les vaisseaux ennemis
			if (ground && !targets.empty ())
				for (int k = 0; k < std::min (turrets_alive (id), 4L) * 2; k++)
				{
					NodeRef t = targets[grandi () % targets.size ()];
					Fx3D::bolt (world, ground_point (t->position), t->position, col, (float) grandf_range (0, 1.4));
				}
		}
	}

	long turrets_alive (const std::string &id)
	{
		if (lasered) return 0;
		const Var &info = id == "att" ? battle ("attacker") : battle ("defender");
		const Var &counts = battle ("rounds").at (std::clamp (round - 1, 0, battle ("rounds").size () - 1)) (id.c_str ());
		long n = 0;
		for (int i = 0; i < info ("units").size (); i++)
			if (info ("units").at (i) ("key").sref () == "turret") n += counts.at (i).i ();
		return n;
	}

	Vec3 ground_point (Vec3 toward)
	{
		Vec3 jitter = Vec3 ((float) grandf_range (-1, 1), (float) grandf_range (-1, 1), (float) grandf_range (-1, 1)) * 0.08f;
		return planet->position + ((toward - planet->position).normalized () + jitter).normalized () * planet->scale.x;
	}

	void apply_losses (int r, bool animated)
	{
		for (std::string id : { "att", "def" })
		{
			const Var &counts = battle ("rounds").at (r) (id.c_str ());
			auto &stacks = sides[id].stacks;
			for (size_t i = 0; i < stacks.size (); i++)
			{
				Stack &st = stacks[i];
				auto alive = alive_in (st);
				long want = 0;
				if (counts.at ((int) i).i () > 0)
					want = std::clamp ((long) std::ceil ((double) counts.at ((int) i).i () / (double) st.start * st.models.size ()), 1L, (long) st.models.size ());
				while ((long) alive.size () > want)
				{
					size_t k = grandi () % alive.size ();
					NodeRef m = alive[k];
					alive.erase (alive.begin () + k);
					m->meta["dead"] = 1;
					if (animated) explode (m);
					else m->queue_free ();
				}
			}
		}
		update_labels (r);
	}

	void explode (const NodeRef &m)
	{
		Fx3D::explosion (world, m->position);
		Fx3D::destroy (m);
	}

	// ---------------------------------------------------------------- super-laser de l'Étoile de la mort

	NodeRef death_star ()
	{
		if (!sides.count ("att")) return nullptr;
		for (auto &st : sides["att"].stacks)
			if (st.key == "deathstar")
			{
				auto a = alive_in (st);
				if (!a.empty ()) return a[0];
			}
		return nullptr;
	}

	std::vector<NodeRef> turret_models ()
	{
		std::vector<NodeRef> out;
		if (sides.count ("def"))
			for (auto &st : sides["def"].stacks)
				if (st.key == "turret")
				{
					auto a = alive_in (st);
					out.insert (out.end (), a.begin (), a.end ());
				}
		return out;
	}

	void superlaser ()
	{
		NodeRef ds = death_star ();
		if (!ds || !planet) return;
		round_label->text = tr ("L'Étoile de la mort pointe son super-laser sur la planète…");
		float r = planet->scale.x;
		Vec3 impact = planet->position + (ds->position - planet->position).normalized () * r * 0.97f;
		Quat q0 = ds->local ().basis.get_quat ();
		Quat q1 = (Basis::looking_at (impact - ds->position) * Basis (Vec3 (0, 1, 0), -PI_F / 2)).get_quat ();
		Vec3 sc = ds->local ().basis.get_scale ();
		std::weak_ptr<Node3D> wds = ds;
		TweenRef tw = Tweens::create (ds);
		tw->method ([wds, q0, q1, sc] (float w) {
			if (auto n = wds.lock ()) n->set_basis (Basis (q0.slerp (q1, w)).scaled_local (sc));
		}, 0, 1, 1.4f, Ease::IN_OUT_SINE);
		// plan de profil : l'Étoile d'un côté, la planète de l'autre, le rayon traverse l'image
		Vec3 mid = ds->position.lerp (impact, 0.5f);
		Vec3 along = (impact - ds->position).normalized ();
		float span = ds->position.distance_to (impact);
		Vec3 side = along.cross (Vec3 (0, 1, 0)).normalized ();
		shot (mid + side * span * 1.2f + Vec3 (0, 1, 0) * span * 0.15f, mid, along * span * 0.06f, SUPERLASER_TIME);
		Sfx::at ("engine", ds->position, 4.0f);
		at (clock + 1.3f, [this, wds] () { if (auto d = wds.lock ()) superlaser_charge (d); });
		at (clock + 2.5f, [this, wds, impact] () { if (auto d = wds.lock ()) superlaser_fire (d, impact); });
		sort_events ();
	}

	void superlaser_charge (const NodeRef &ds)
	{
		if (ds->meta.count ("dead") || ds->children.empty ()) return;
		NodeRef glow = Node3D::mesh_instance (Prim::sphere (0.3f, 0.6f), Fx3D::mat ("add", SUPERLASER_COLOR));
		glow->cast_shadow = false;
		ds->children[0]->add_child (glow);
		glow->position = Models::DEATH_STAR_DISH;
		glow->scale = Vec3 (0.1f, 0.1f, 0.1f);
		std::weak_ptr<Node3D> wg = glow;
		TweenRef tw = Tweens::create (glow);
		auto setsc = [wg] (float v) { if (auto n = wg.lock ()) n->scale = Vec3 (v, v, v); };
		tw->method (setsc, 0.1f, 1.5f, 1.2f, Ease::IN_CUBIC);
		tw->interval (1.3f);
		tw->method (setsc, 1.5f, 0.0f, 0.4f);
		tw->callback ([wg] () { if (auto n = wg.lock ()) n->queue_free (); });
		Sfx::at ("shield", ds->position, 4.0f);
	}

	void superlaser_fire (const NodeRef &ds, Vec3 impact)
	{
		if (ds->meta.count ("dead") || ds->children.empty ()) return;
		Vec3 from = ds->children[0]->global_transform ().xform (Models::DEATH_STAR_DISH);
		float r = planet ? planet->scale.x : 25.0f;
		NodeRef core = beam_part (r * 0.02f, Fx3D::mat ("bolt", SUPERLASER_COLOR));
		NodeRef glow = beam_part (r * 0.055f, Fx3D::mat ("add", Color (0.18f, 0.55f, 0.25f)));
		Basis basis (Quat::between (Vec3 (0, 1, 0), (impact - from).normalized ()));
		Vec3 along = (impact - from).normalized ();
		float length = from.distance_to (impact);
		auto state = std::make_shared<std::pair<float, float>> (0.0f, 1.0f);	// avancée, épaisseur
		std::weak_ptr<Node3D> wc = core, wg = glow;
		auto update = [wc, wg, state, basis, from, along, length] () {
			float reach = std::max (state->first, 0.001f), width = std::max (state->second, 0.001f);
			for (auto w : { wc, wg })
				if (auto p = w.lock ()) p->set_transform (Transform (basis * Basis::from_scale (Vec3 (width, length * reach, width)), from + along * length * reach * 0.5f));
		};
		update ();
		TweenRef tw = Tweens::create (core);
		tw->method ([state, update] (float v) { state->first = v; update (); }, 0, 1, 0.3f, Ease::IN_QUAD);
		tw->interval (1.5f);
		tw->method ([state, update] (float v) { state->second = v; update (); }, 1, 0, 0.45f);
		tw->callback ([wc, wg] () {
			if (auto n = wg.lock ()) n->queue_free ();
			if (auto n = wc.lock ()) n->queue_free ();
		});
		Sfx::at ("laser_large", from, 6.0f, 0.0f);
		round_label->text = tr ("SUPER-LASER : toutes les installations sont détruites !");
		at (clock + 0.3f, [this, impact] () { superlaser_impact (impact); });
		sort_events ();
	}

	NodeRef beam_part (float radius, MatRef m)
	{
		NodeRef part = Node3D::mesh_instance (Prim::cylinder (radius, radius, 1.0f, 16, 1), m);
		part->cast_shadow = false;
		world->add_child (part);
		return part;
	}

	void superlaser_impact (Vec3 impact)
	{
		lasered = true;
		if (planet)
		{
			float r = planet->scale.x;
			Vec3 normal = (impact - planet->position).normalized ();
			Vec3 surface = planet->position + normal * r;
			NodeRef fire = Node3D::mesh_instance (Prim::sphere (1.0f, 2.0f), Fx3D::mat ("add", Color (1.0f, 0.5f, 0.18f)));
			fire->cast_shadow = false;
			world->add_child (fire);
			fire->position = surface;
			float s0 = r * 0.02f;
			fire->scale = Vec3 (s0, s0, s0);
			std::weak_ptr<Node3D> wf = fire;
			auto setsc = [wf] (float v) { if (auto n = wf.lock ()) n->scale = Vec3 (v, v, v); };
			TweenRef ft = Tweens::create (fire);
			ft->method (setsc, s0, r * 0.3f, 0.7f, Ease::OUT_QUAD);
			ft->method (setsc, r * 0.3f, 0.0f, 1.3f, Ease::IN_QUAD);
			ft->callback ([wf] () { if (auto n = wf.lock ()) n->queue_free (); });
			NodeRef flash = Node3D::omni (Color (1.0f, 0.7f, 0.35f), 12.0f, r * 1.2f);
			world->add_child (flash);
			flash->position = surface + normal * r * 0.15f;
			TweenRef lt = Tweens::create (flash);
			lt->prop (&flash->light_energy, 0.0f, 1.8f);
			std::weak_ptr<Node3D> wl = flash;
			lt->callback ([wl] () { if (auto n = wl.lock ()) n->queue_free (); });
			// explosions resserrées autour de l'impact
			for (int k = 0; k < 10; k++)
			{
				Vec3 jitter = Vec3 ((float) grandf_range (-1, 1), (float) grandf_range (-1, 1), (float) grandf_range (-1, 1)) * 0.12f;
				Vec3 p = planet->position + (normal + jitter).normalized () * r;
				at (clock + 0.05f + k * 0.14f, [this, p, r] () { Fx3D::explosion (world, p, r * 0.035f); });
			}
			sort_events ();
		}
		for (auto &m : turret_models ())
		{
			m->meta["dead"] = 1;
			explode (m);
		}
		update_labels (battle ("rounds").size () - 1);
	}

	// ---------------------------------------------------------------- interface

	void anchor_child (const CtrlRef &c, Preset preset, Vec2 pos, int gh = GROW_END, int gv = GROW_END)
	{
		add_child (c);
		c->set_anchors_preset (preset);
		c->grow_h = gh;
		c->grow_v = gv;
		c->offset[0] = c->offset[2] = pos.x;
		c->offset[1] = c->offset[3] = pos.y;
	}

	void build_overlay ()
	{
		auto head = vbox (2);
		head->mouse_filter = MOUSE_FILTER_IGNORE;
		auto ttl = title (fmt (tr ("BATAILLE DE %s"), { to_upper (battle.get ("place", "?").s ()) }), 30);
		ttl->h_align = ALIGN_CENTER;
		head->add_child (ttl);
		round_label = label ("", 20, GOLD, true);
		round_label->add_const ("outline_size", 6);
		round_label->h_align = ALIGN_CENTER;
		head->add_child (round_label);
		anchor_child (head, PRESET_CENTER_TOP, Vec2 (0, 20), GROW_BOTH);
		anchor_child (side_panel ("att"), PRESET_TOP_LEFT, Vec2 (20, 20));
		anchor_child (side_panel ("def"), PRESET_TOP_RIGHT, Vec2 (-20, 20), GROW_BEGIN);
		banner = panel (BG.with_alpha (0.92f), GOLD, 24.0f, 16);
		banner->mouse_filter = MOUSE_FILTER_IGNORE;
		banner_label = title ("", 44);
		banner->add_child (banner_label);
		banner->visible = false;
		anchor_child (banner, PRESET_CENTER, Vec2 (), GROW_BOTH, GROW_BOTH);
		auto buttons = hbox (10);
		skip = button (tr ("Passer"), "normal", 16);
		skip->custom_min = Vec2 (150, 44);
		skip->on_pressed = [this] () { outro (); };
		buttons->add_child (skip);
		replay = button (tr ("Rejouer"), "accent", 16);
		replay->custom_min = Vec2 (150, 44);
		replay->on_pressed = [this] () { play (); };
		buttons->add_child (replay);
		auto close_btn = button (tr ("Fermer"), "danger", 16);
		close_btn->custom_min = Vec2 (150, 44);
		close_btn->on_pressed = [this] () { close (); };
		buttons->add_child (close_btn);
		anchor_child (buttons, PRESET_CENTER_BOTTOM, Vec2 (0, -24), GROW_BOTH, GROW_BEGIN);
	}

	CtrlRef side_panel (const std::string &id)
	{
		const Var &info = id == "att" ? battle ("attacker") : battle ("defender");
		Color col = Fx3D::side_color (info ("side").s ());
		std::string name_text = tr ("Pirates");
		Var names = battle.get ("names", D ());
		if (names.has (id.c_str ()))
		{
			name_text = tr (names (id.c_str ()) ("name"));
			const Var &c = names (id.c_str ()) ("color");
			col = Color (c.at (0).f (), c.at (1).f (), c.at (2).f ());
		}
		else if (info ("side").sref () == "player")
			name_text = id == "att" ? tr ("Votre flotte") : fmt (tr ("Défenses de %s"), { battle.get ("place", "?") });
		auto p = panel (BG.with_alpha (0.85f), col, 10.0f, 10);
		p->mouse_filter = MOUSE_FILTER_IGNORE;
		auto v = vbox (3);
		p->add_child (v);
		v->add_child (label (name_text, 17, col, true));
		std::vector<std::shared_ptr<Label>> rows;
		for (int i = 0; i < info ("units").size (); i++)
		{
			auto l = label ("", 14, TEXT);
			v->add_child (l);
			rows.push_back (l);
		}
		labels[id] = rows;
		return p;
	}

	void update_labels (int r)
	{
		for (auto &lp : labels)
		{
			const Var &info = lp.first == "att" ? battle ("attacker") : battle ("defender");
			const Var &counts = battle ("rounds").at (r) (lp.first.c_str ());
			for (size_t i = 0; i < lp.second.size (); i++)
			{
				long n = counts.at ((int) i).i ();
				if (lasered && info ("units").at ((int) i) ("key").sref () == "turret") n = 0;
				lp.second[i]->text = fmt ("%s   %d / %d", { tr (info ("units").at ((int) i) ("name")), n, info ("units").at ((int) i) ("start").i () });
				lp.second[i]->add_color ("font_color", n == 0 ? RED : TEXT);
			}
		}
	}

	// ---------------------------------------------------------------- image

	void render_scene (int w, int h) override
	{
		if (closing || !world) return;
		rt.ensure (w, h, false, false);
		Renderer::render (*world, cam, env, rt, time);
	}

	void draw () override
	{
		Canvas::rect (Rect2 (Vec2 (), size), Color (0, 0, 0, 1));
		if (rt.color) Canvas::texture_id (rt.color, Rect2 (Vec2 (), size), Color (1, 1, 1, 1), true);
	}

	bool input (const InputEvent &) override { return false; }
};

std::shared_ptr<BattleCinematic> make_cinematic (const Var &battle) { return std::make_shared<Cinematic> (battle); }
