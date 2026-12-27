// galaxy_view_3d.cpp -- porté de scripts/view/galaxy_view_3d.gd (sans la découpe du diorama AR).
#include "view/galaxy_view_3d.h"
#include "core/game.h"
#include "core/gd_random.h"
#include "core/rivals.h"
#include "core/rules.h"
#include "core/sim.h"
#include "core/world_gen.h"
#include "ui/ui.h"
#include "view/models.h"
#include "view/planet_mesh.h"

float GalaxyView3D::unit = 0.08f;
static const Color SPY_COLOR (0.2f, 0.75f, 1.0f);
static const Color PIRATE_ACCENT (0.95f, 0.22f, 0.12f);

static Color empire_color (const Var &e) { return Color (e ("color").at (0).f (), e ("color").at (1).f (), e ("color").at (2).f ()); }

Color GalaxyView3D::mission_color (const std::string &m)
{
	if (m == "attack") return UI::ACCENT;
	if (m == "spy") return UI::CYAN;
	if (m == "colonize") return UI::GREEN.lightened (0.2f);
	if (m == "transport") return UI::GOLD;
	if (m == "deploy") return UI::PURPLE;
	if (m == "recycle") return Color (0.6f, 0.9f, 0.5f);
	return UI::DIM;
}

Vec3 GalaxyView3D::extent () { return Vec3 ((float) WorldGen::MAP_SIZE.x * 0.5f * unit, HEIGHT, (float) WorldGen::MAP_SIZE.y * 0.5f * unit); }

Vec3 GalaxyView3D::planet_position (const Var &p)
{
	GdRng rng ((uint64_t) (p.get ("seed", 0).i () * 7919 + p ("id").i () * 104729 + 17));
	V2 pos = Rules::planet_pos (p);
	return Vec3 ((float) (pos.x - WorldGen::MAP_SIZE.x * 0.5) * unit, (float) rng.randf_range (-HEIGHT, HEIGHT), (float) (pos.y - WorldGen::MAP_SIZE.y * 0.5) * unit);
}

float GalaxyView3D::planet_radius (const Var &p) { return 0.9f + p ("size").f () * 0.2f; }

GalaxyView3D::GalaxyView3D ()
{
	root = Node3D::make ("GalaxyView3D");
	if (star_count > 0) root->add_child (make_stars ());
	route = line_mesh (UI::GOLD.with_alpha (0.4f));
	root->add_child (route);
	for (auto &p : G.state ("planets").arr ()) add_planet (p);
	refresh_labels ();
}

void GalaxyView3D::add_planet (const Var &p)
{
	long id = p ("id").i ();
	float r = planet_radius (p) * planet_scale;
	NodeRef pr = Node3D::make ("planet");
	pr->position = planet_position (p);
	root->add_child (pr);
	NodeRef body = PlanetMesh::create (p ("biome").s (), p.get ("seed", id).i (), r, 3);
	body->rotation = Vec3 (deg2rad ((float) (id % 7) * 5.0f - 15.0f), deg2rad ((float) (id * 47 % 360)), 0);
	pr->add_child (body);
	NodeRef ring = torus (r * 1.35f, r * 1.5f);
	pr->add_child (ring);
	NodeRef sel = torus (r * 1.8f, r * 2.0f);
	sel->material_override = mat (UI::GOLD);
	sel->visible = false;
	pr->add_child (sel);
	NodeRef hover = torus (r * 1.8f, r * 1.9f);
	hover->material_override = mat (Color (1, 1, 1, 0.6f));
	hover->visible = false;
	pr->add_child (hover);
	NodeRef marker = Node3D::mesh_instance (Prim::sphere (0.22f, 0.44f), mat (UI::CYAN));
	marker->position.y = r + 0.5f;
	marker->visible = false;
	pr->add_child (marker);
	// nom et statut au même point au-dessus de la planète, séparés à l'écran (décalage du texte)
	NodeRef name_label = label (p ("name").s (), 46, UI::TEXT);
	name_label->position.y = r + 0.9f;
	name_label->label->offset = Vec2 (0, 34);
	pr->add_child (name_label);
	NodeRef sub = label ("", 34, UI::DIM);
	sub->position.y = r + 0.9f;
	pr->add_child (sub);
	planets[id] = { pr, body, ring, sel, hover, marker, sub, r };
}

NodeRef GalaxyView3D::make_stars ()
{
	GdRng rng ((uint64_t) G.state.get ("seed", 1).i ());
	MeshRef sphere = Prim::sphere (0.07f, 0.14f, 6, 3);
	StdMat sm;
	sm.unshaded = true;
	sm.vertex_color = true;
	sm.transparent = true;
	MatRef m = sm.make ();
	m->no_shadow = true;
	// (MultiMesh : tout fondu dans un seul maillage, une couleur par étoile)
	MeshBuilder b;
	b.begin (m);
	Vec3 ext = extent () * Vec3 (1.3f, 1.8f, 1.3f);
	for (int i = 0; i < star_count; i++)
	{
		float x = (float) rng.randf_range (-ext.x, ext.x), y = (float) rng.randf_range (-ext.y, ext.y), z = (float) rng.randf_range (-ext.z, ext.z);
		float sc = (float) rng.randf_range (0.5, 1.6);
		float a = (float) rng.randf_range (0.3, 1.0);
		uint32_t base = (uint32_t) b.v.size ();
		for (auto &v : sphere->cpu_v)
		{
			Vertex vx = v;
			vx.p = Vec3 (x, y, z) + v.p * sc;
			Vec3 c = Color (0.8f, 0.87f, 1.0f).linear ();
			vx.c = Vec4 (c.x, c.y, c.z, a);
			b.v.push_back (vx);
		}
		for (auto i2 : sphere->cpu_i) b.idx.push_back (base + i2);
	}
	NodeRef mi = Node3D::mesh_instance (b.build ());
	mi->cast_shadow = false;
	return mi;
}

NodeRef GalaxyView3D::torus (float inner, float outer)
{
	NodeRef mi = Node3D::mesh_instance (Prim::torus (inner, outer, 40, 8));
	mi->cast_shadow = false;
	return mi;
}

NodeRef GalaxyView3D::label (const std::string &text, int font_size, Color col)
{
	NodeRef n = Node3D::make ("label");
	n->label = std::make_unique<Label3D> ();
	Label3D &l = *n->label;
	l.text = text;
	l.bold = true;
	l.font_size = font_size;
	l.pixel_size = 0.018f;
	l.outline_size = 12;
	l.modulate = col;
	l.outline = Color (0.0f, 0.01f, 0.04f, 0.95f);
	l.fixed_size = false;
	return n;
}

MatRef GalaxyView3D::mat (Color col)
{
	char key[32];
	snprintf (key, sizeof key, "%06x%02x", col.to_rgb (), (unsigned) (col.a * 255));
	auto it = mats.find (key);
	if (it != mats.end ()) return it->second;
	StdMat m;
	m.unshaded = true;
	m.transparent = true;
	m.albedo = col;
	m.cull_disabled = true;
	MatRef r = m.make ();
	r->no_shadow = true;
	mats[key] = r;
	return r;
}

MatRef GalaxyView3D::glow_mat (Color col)
{
	char key[32];
	snprintf (key, sizeof key, "g%06x%02x", col.to_rgb (), (unsigned) (col.a * 255));
	auto it = mats.find (key);
	if (it != mats.end ()) return it->second;
	auto a = std::make_shared<Material> ();
	a->shader = Shaders::compile ("shader_type spatial;\nrender_mode unshaded, cull_disabled, blend_add;\nuniform vec4 albedo : source_color = vec4(1.0);\nvoid fragment() {\n\tALBEDO = albedo.rgb;\n\tALPHA = albedo.a;\n}\n", "glow_add");
	a->set_color ("albedo", col, true);
	a->no_shadow = true;
	mats[key] = a;
	return a;
}

NodeRef GalaxyView3D::line_mesh (Color col, float radius)
{
	NodeRef mi = Node3D::mesh_instance (Prim::cylinder (radius, radius, 1.0f, 6, 1), mat (col));
	mi->cast_shadow = false;
	mi->visible = false;
	return mi;
}

void GalaxyView3D::set_line (Node3D &mi, Vec3 a, Vec3 b)
{
	Vec3 d = b - a;
	float length = d.length ();
	if (length < 0.01f)
	{
		mi.visible = false;
		return;
	}
	mi.set_transform (Transform (Basis (Quat::between (Vec3 (0, 1, 0), d / length)) * Basis::from_scale (Vec3 (1, length, 1)), (a + b) * 0.5f));
	mi.visible = true;
}

void GalaxyView3D::process (float delta)
{
	time += delta;
	label_clock -= delta;
	if (label_clock <= 0)
	{
		label_clock = 0.5f;
		refresh_labels ();
	}
	for (auto &pp : planets)
	{
		PlanetView &e = pp.second;
		e.body->rotate_y (delta * 0.15f);
		bool is_sel = pp.first == selected_id;
		e.sel->visible = is_sel;
		e.hover->visible = pp.first == hover_id && !is_sel;
		if (is_sel)
		{
			float s = 1.0f + std::sin (time * 3.0f) * 0.05f;
			e.sel->scale = Vec3 (s, s, s);
		}
	}
	update_route ();
	update_fleets ();
}

Color GalaxyView3D::ring_color (const Var &p)
{
	if (p ("colony_id").i () >= 0) return UI::GREEN.lightened (0.2f);
	if (p ("kind").sref () == "pirate") return UI::RED;
	if (p ("kind").sref () == "empire")
	{
		Var e = Rivals::of_planet (G.state, p);
		if (!e.empty ()) return empire_color (e);
	}
	return Color (0.6f, 0.64f, 0.72f);
}

void GalaxyView3D::refresh_labels ()
{
	Var &s = G.state;
	double now = G.now ();
	origin_id = Rules::colony_planet (s, G.colony ()).get ("id", -1).i ();
	for (auto &p : s ("planets").arr ())
	{
		long id = p ("id").i ();
		if (!planets.count (id))
		{
			add_planet (p);	// (planète découverte depuis)
		}
		PlanetView &e = planets[id];
		e.ring->material_override = mat (ring_color (p).with_alpha (0.85f));
		e.marker->visible = id == origin_id;
		std::string sub = tr ("Planète libre");
		Color sub_col (0.7f, 0.74f, 0.82f);
		if (p ("colony_id").i () >= 0)
		{
			sub = tr ("Votre colonie");
			sub_col = UI::GREEN.lightened (0.4f);
		}
		else if (p ("kind").sref () == "empire" && !Rivals::of_planet (s, p).empty ())
		{
			Var emp = Rivals::of_planet (s, p);
			sub = tr (emp ("name")) + (emp ("allied").b () ? tr ("  (allié)") : std::string ());
			sub_col = empire_color (emp);
		}
		else if (p ("kind").sref () == "pirate")
		{
			bool open = p ("garrison").empty () && p ("turrets").i () == 0 && p ("regen_at").f () > now;
			sub = open ? tr ("Sans défense") : fmt (tr ("Pirates niv. %d"), { p ("level").i () });
			sub_col = open ? UI::GOLD : UI::RED.lightened (0.15f);
		}
		e.sub->label->text = sub;
		e.sub->label->modulate = sub_col;
	}
}

void GalaxyView3D::update_route ()
{
	Var &s = G.state;
	Var a = Rules::planet_by_id (s, origin_id), b = Rules::planet_by_id (s, selected_id);
	if (a.empty () || b.empty () || origin_id == selected_id)
	{
		route->visible = false;
		return;
	}
	auto ends = route_ends (a, b);
	set_line (*route, ends.first, ends.second);
}

std::string GalaxyView3D::flagship (const Var &ships)
{
	std::string best;
	double best_cost = -1;
	for (auto &p : ships.dct ().items)
	{
		if (p.second.i () <= 0 || !Defs::SHIPS.has (p.first.sref ().c_str ())) continue;
		const Var &c = Defs::SHIPS (p.first) ("cost");
		double cost = c.get ("metal", 0).f () + c.get ("crystal", 0).f ();
		if (cost > best_cost)
		{
			best_cost = cost;
			best = p.first.s ();
		}
	}
	return best;
}

Var GalaxyView3D::raid_fleet (const Var &s, double now)
{
	double at = s ("raid") ("next_at").f ();
	double alert = Rules::raid_alert_seconds (s);
	if (at <= 0 || at < now || at - now > alert) return D ();
	Var colony = Rules::colony_by_id (s, s ("raid") ("colony_id").i ());
	if (colony.empty ()) return D ();
	Var target = Rules::colony_planet (s, colony);
	if (target.empty ()) return D ();
	Var origin = D ();
	for (auto &p : s ("planets").arr ())
		if (p ("kind").sref () == "pirate" && (origin.empty () || Rules::planet_distance (target, p) < Rules::planet_distance (target, origin))) origin = p;
	if (origin.empty ()) return D ();
	return D ({ { "id", -1 }, { "owner", PIRATE_OWNER }, { "mission", "attack" }, { "origin_planet", origin ("id").i () }, { "target_planet", target ("id").i () },
		{ "ships", Sim::raid_fleet (s) }, { "phase", "out" }, { "depart_at", at - alert }, { "arrive_at", at } });
}

NodeRef GalaxyView3D::fleet_ship (const std::string &type, Color accent)
{
	NodeRef r = Node3D::make ("fleet");
	NodeRef model = Models::ship (type, accent);
	AABB box = model->visual_aabb ();
	float k = FLEET_SHIP_LENGTH / std::max (box.size.x, 0.001f);
	model->scale = Vec3 (k, k, k);
	model->position = -box.center () * k;
	r->add_child (model);
	model->each ([] (Node3D &n) {
		n.transparency = FLEET_SHIP_TRANSPARENCY;
		n.cast_shadow = false;
	});
	NodeRef glow = Node3D::mesh_instance (Prim::sphere (0.18f, 0.36f), glow_mat (accent));
	glow->position = Vec3 (FLEET_SHIP_LENGTH * 0.55f, 0, 0);
	glow->cast_shadow = false;
	r->add_child (glow);
	return r;
}

NodeRef GalaxyView3D::spy_beam ()
{
	NodeRef r = Node3D::make ("spy");
	NodeRef core = line_mesh (Color (1, 1, 1), 0.05f);
	core->material_override = glow_mat (SPY_COLOR.lightened (0.35f).with_alpha (0.55f));
	r->add_child (core);
	NodeRef halo = line_mesh (Color (1, 1, 1), 0.2f);
	halo->material_override = glow_mat (SPY_COLOR.with_alpha (0.16f));
	r->add_child (halo);
	return r;
}

std::pair<Vec3, Vec3> GalaxyView3D::route_ends (const Var &o, const Var &t)
{
	Vec3 lift (0, ROUTE_LIFT * planet_scale, 0);
	Vec3 a = planet_position (o) + lift, b = planet_position (t) + lift;
	Vec3 d = b - a;
	float length = d.length ();
	if (length < 0.01f) return { a, b };
	Vec3 n = d / length;
	float ca = std::min (planet_radius (o) * planet_scale * ROUTE_CLEARANCE, length * 0.45f);
	float cb = std::min (planet_radius (t) * planet_scale * ROUTE_CLEARANCE, length * 0.45f);
	return { a + n * ca, b - n * cb };
}

float GalaxyView3D::fleet_progress (const Var &f, double now)
{
	if (f ("phase").sref () == "out") return (float) clampf ((now - f ("depart_at").f ()) / maxf (0.001, f ("arrive_at").f () - f ("depart_at").f ()), 0, 1);
	double turn_at = f.get ("turn_at", f ("arrive_at")).f ();
	return (float) (f.get ("turn_frac", 1.0).f () * clampf ((f ("return_at").f () - now) / maxf (0.001, f ("return_at").f () - turn_at), 0, 1));
}

void GalaxyView3D::update_fleets ()
{
	Var &s = G.state;
	double now = G.now ();
	std::map<long, bool> seen;
	Array list = s ("fleets").arr ();
	Var raid = raid_fleet (s, now);
	if (!raid.empty ()) list.push_back (raid);
	for (auto &f : list)
	{
		Var o = Rules::planet_by_id (s, f ("origin_planet").i ()), t = Rules::planet_by_id (s, f ("target_planet").i ());
		std::string type = flagship (f ("ships"));
		if (o.empty () || t.empty () || type.empty ()) continue;
		long fid = f ("id").i ();
		seen[fid] = true;
		Color col = mission_color (f ("mission").s ());
		Color accent = Models::PLAYER_ACCENT;
		long owner = f.get ("owner", -1).i ();
		if (owner >= 0)
		{
			Var emp = Rivals::by_id (s, owner);
			col = !emp.empty () ? empire_color (emp) : UI::RED;
			accent = col;
		}
		else if (owner == PIRATE_OWNER)
		{
			col = UI::RED;
			accent = PIRATE_ACCENT;
		}
		bool hostile = owner != -1 && f ("phase").sref () == "out" && t.get ("colony_id", -1).i () >= 0;
		bool spy = f ("mission").sref () == "spy" && owner == -1;
		std::string key = type + ":" + std::to_string (col.to_rgb ()) + (spy ? ":s" : "") + (hostile ? ":h" : "");
		if (!fleets.count (fid) || fleets[fid].key != key)
		{
			free_fleet (fid);
			NodeRef ship = fleet_ship (type, accent);
			NodeRef line = spy ? spy_beam () : line_mesh (col.with_alpha (0.45f));
			NodeRef eta;
			if (hostile)
			{
				eta = label ("", 34, UI::RED.lightened (0.25f));
				eta->position.y = 1.6f;
				ship->add_child (eta);
			}
			root->add_child (ship);
			root->add_child (line);
			fleets[fid] = { key, ship, line, eta, spy };
		}
		FleetView &e = fleets[fid];
		auto ends = route_ends (o, t);
		Vec3 a = ends.first, b = ends.second;
		if (spy)
		{
			float pulse = 1.0f + std::sin (time * 4.0f + fid) * 0.25f;
			for (auto &beam : e.line->children)
			{
				set_line (*beam, a, b);
				beam->basis = beam->basis * Basis::from_scale (Vec3 (pulse, 1, pulse));
			}
		}
		else set_line (*e.line, a, b);
		Vec3 dir = (b - a) * (f ("phase").sref () == "out" ? 1.0f : -1.0f);
		Vec3 pos = a.lerp (b, fleet_progress (f, now)) + Vec3 (0, std::sin (time * 2.0f + fid) * 0.12f, 0);
		Basis basis;
		// nez des modèles vers -X : base qui regarde la direction, tournée d'un quart de tour
		if (dir.length () > 0.01f) basis = Basis::looking_at (dir.normalized ()) * Basis (Vec3 (0, 1, 0), -PI_F / 2);
		e.ship->set_transform (Transform (basis, pos));
		if (e.eta) e.eta->label->text = "⚠ " + Fmt::dur (f ("arrive_at").f () - now);
	}
	std::vector<long> gone;
	for (auto &p : fleets)
		if (!seen.count (p.first)) gone.push_back (p.first);
	for (long fid : gone) free_fleet (fid);
}

void GalaxyView3D::free_fleet (long fid)
{
	auto it = fleets.find (fid);
	if (it == fleets.end ()) return;
	it->second.ship->queue_free ();
	it->second.line->queue_free ();
	fleets.erase (it);
}

long GalaxyView3D::pick (Vec3 origin, Vec3 dir)
{
	long best = -1;
	double best_score = 1e300;
	for (auto &pp : planets)
	{
		const PlanetView &e = pp.second;
		if (!e.root->visible) continue;
		Vec3 c = e.root->global_transform ().origin;
		float r = e.radius;
		Vec3 oc = c - origin;
		float t = oc.dot (dir);
		if (t < 0) continue;
		float miss = std::sqrt (std::max (0.f, oc.length_squared () - t * t)) / std::max (r, 0.0001f);
		if (miss > PICK_FACTOR) continue;
		double score = miss <= 1.1f ? t : 1e6 + miss;
		if (score < best_score)
		{
			best_score = score;
			best = pp.first;
		}
	}
	return best;
}
