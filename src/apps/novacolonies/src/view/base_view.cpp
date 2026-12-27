// base_view.cpp -- porté de scripts/view/base_view.gd (même ordre).
#include "view/base_view.h"
#include <algorithm>
#include "audio/sfx.h"
#include "core/game.h"
#include "core/gd_random.h"
#include "core/rules.h"
#include "view/models.h"
#include "view/tile_mesh.h"

int BaseView::outer_rings = 7;

void set_iparam (Node3D &n, const std::string &name, UValue v)
{
	for (auto &p : n.instance_params)
		if (p.first == name)
		{
			p.second = v;
			return;
		}
	n.instance_params.push_back ({ name, v });
}

static Vec3 to_vec (V3 v) { return Vec3 ((float) v.x, (float) v.y, (float) v.z); }
static Vec3 hex_world (long q, long r) { return to_vec (Hex::to_world ((int) q, (int) r)); }

BaseView::BaseView ()
{
	root = Node3D::make ("BaseView");
	hex_mesh = TileMesh::hex_prism ((float) Defs::HEX_SIZE * 0.985f, 2.5f, 0.08f);
	plate_mesh = TileMesh::hex_prism ((float) Defs::HEX_SIZE * 0.86f, 0.3f, 0.05f);
	tile_mat = std::make_shared<Material> ();
	tile_mat->shader = Shaders::load (res ("res://shaders/tile.gdshader"));
	tile_mat->set ("hex_radius", (float) Defs::HEX_SIZE);
	fog_mat = std::make_shared<Material> ();
	fog_mat->shader = Shaders::load (res ("res://shaders/fog_tile.gdshader"));
	fog_mat->set ("hex_radius", (float) Defs::HEX_SIZE);

	select = Node3D::mesh_instance (TileMesh::hex_ring ((float) Defs::HEX_SIZE * 0.8f, (float) Defs::HEX_SIZE * 0.97f), Models::mat ("select"));
	select->cast_shadow = false;
	select->visible = false;
	root->add_child (select);

	hover_label = Node3D::make ("hover");
	hover_label->label = std::make_unique<Label3D> ();
	hover_label->label->text = "?";
	hover_label->label->font_size = 160;
	hover_label->label->pixel_size = 0.006f;
	hover_label->label->outline_size = 28;
	hover_label->label->modulate = Color (1.0f, 0.82f, 0.3f);
	hover_label->label->outline = Color (0.35f, 0.18f, 0.0f);
	hover_label->label->fixed_size = false;
	hover_label->visible = false;
	root->add_child (hover_label);

	border = Node3D::make ("border");
	border->material_override = Models::mat ("border");
	border->cast_shadow = false;
	root->add_child (border);
}

float BaseView::elevation (const Var &t)
{
	if (t.empty () || t ("s").i () == 0) return -0.06f;
	const std::string &tt = t ("t").sref ();
	if (tt == "water") return -0.16f;
	if (tt == "rock") return 0.1f;
	if (tt == "metal" || tt == "crystal") return 0.04f;
	return 0.0f;
}

Vec3 BaseView::top_position (const std::string &key) const
{
	const Var &t = colony ("tiles") (key.c_str ());
	Vec3 p = hex_world (t ("q").i (), t ("r").i ());
	p.y = elevation (t);
	if (t ("b").i () >= 0) p.y += PLATE_H;
	return p;
}

std::string BaseView::pick_ray (Vec3 from, Vec3 dir) const
{
	Transform inv = root->global_transform ().affine_inverse ();
	from = inv.xform (from);
	dir = inv.basis.xform (dir);
	if (colony.empty () || std::fabs (dir.y) < 0.0001f) return "";
	float t = -from.y / dir.y;
	if (t < 0) return "";
	Vec3 p = from + dir * t;
	V2i h = Hex::from_world (V3 (p.x, p.y, p.z));
	std::string key = Hex::key (h.x, h.y);
	return colony ("tiles").has (key.c_str ()) ? key : "";
}

// ================================================================ Construction de la scène

void BaseView::show_colony (const Var &c)
{
	colony = c;
	if (world) world->queue_free ();
	world = Node3D::make ("world");
	root->add_child (world);
	tiles.clear ();
	tile_order.clear ();
	constructions.clear ();
	hover_key = "";
	selected_key = "";
	select->visible = false;
	hover_label->visible = false;
	veil = CloudVeil ();
	veil.setup (c, outer_rings);
	world->add_child (veil.node);
	build_outer ();
	for (auto &p : c ("tiles").dct ().items) make_tile (p.first.s ());
	update_frontier ();
	rebuild_border ();
	veil.update (colony, tiles);
	if (!ghost_type.empty ()) set_ghost (ghost_type);
}

void BaseView::refresh ()
{
	if (colony.empty ()) return;
	for (auto &p : colony ("tiles").dct ().items)
	{
		std::string key = p.first.s ();
		auto it = tiles.find (key);
		if (it == tiles.end ()) make_tile (key);
		else if (it->second.sig != signature (key)) update_tile (key);
	}
	update_frontier ();
	rebuild_border ();
	veil.update (colony, tiles);
	set_selected (selected_key);
}

std::string BaseView::signature (const std::string &key) const
{
	const Var &t = colony ("tiles") (key.c_str ());
	std::string s = fmt ("%s|%d|%d", { t ("t"), t ("s").i (), t ("b").i () });
	if (t ("b").i () >= 0)
	{
		Var b = Rules::building (colony, t ("b").i ());
		if (!b.empty ())
		{
			long size = b.get ("size", 1).i ();
			s += fmt ("|%s|%d|%s|%d,%d,%d,%d|%s", { b ("type"), (long) Models::look_index (b ("type").s (), b ("level").i (), size), b.get ("damaged", false).s (),
				b ("q").i (), b ("r").i (), b.get ("dir", 0).i (), size, Rules::job_for_building (colony, b ("id").i ()).get ("kind", "").s () });
		}
	}
	Var j = Rules::job_on_tile (colony, t ("q").ii (), t ("r").ii ());
	if (!j.empty ()) s += "|" + j ("kind").s ();
	return s;
}

void BaseView::make_tile (const std::string &key)
{
	const Var &t = colony ("tiles") (key.c_str ());
	NodeRef node = Node3D::make (key);
	node->position = hex_world (t ("q").i (), t ("r").i ());
	world->add_child (node);
	NodeRef g = Node3D::mesh_instance (hex_mesh);
	node->add_child (g);
	TileView tv;
	tv.node = node;
	tv.ground = g;
	tiles[key] = tv;
	tile_order.push_back (key);
	update_tile (key);
}

static Color pal_color (const Var &pal, const std::string &k)
{
	const Var &c = pal.has (k.c_str ()) ? pal (k.c_str ()) : pal ("plain");
	return Color (c.at (0).f (), c.at (1).f (), c.at (2).f (), c.at (3).f ());
}

void BaseView::update_tile (const std::string &key)
{
	TileView &e = tiles[key];
	const Var &t = colony ("tiles") (key.c_str ());
	e.sig = signature (key);
	long s = t ("s").i ();
	float elev = elevation (t);
	Node3D &g = *e.ground;
	g.position.y = elev;
	const Var &pal = Defs::BIOMES (colony ("biome"));
	float vary = 0.94f + (float) (t ("v").i () % 13) / 13.0f * 0.12f;
	g.material_override = s == 0 ? fog_mat : tile_mat;
	set_iparam (g, "highlight", key == hover_key ? 1.0f : 0.0f);
	set_iparam (g, "frontier", std::max (e.frontier, 0.0f));
	if (s == 0)
	{
		Color oc = pal_color (pal, "outer");
		g.cast_shadow = false;
		set_iparam (g, "tint", Vec3 (oc.r * vary, oc.g * vary, oc.b * vary));
		set_iparam (g, "fog", 1.0f);
		set_iparam (g, "water", 0.0f);
		set_iparam (g, "emission", 0.0f);
	}
	else
	{
		Color col = pal_color (pal, t ("t").s ());
		g.cast_shadow = true;
		set_iparam (g, "tint", Vec3 (col.r * vary, col.g * vary, col.b * vary));
		set_iparam (g, "fog", s == 1 ? 0.3f : 0.0f);
		bool is_water = t ("t").sref () == "water";
		set_iparam (g, "water", is_water ? 1.0f : 0.0f);
		set_iparam (g, "emission", is_water ? pal ("water_emission").f () : 0.0f);
	}
	if (e.content) e.content->queue_free ();
	constructions.erase (key);
	NodeRef content = Node3D::make ("content");
	content->position.y = elev;
	e.node->add_child (content);
	e.content = content;

	Var job = Rules::job_on_tile (colony, t ("q").ii (), t ("r").ii ());
	Var b = t ("b").i () < 0 ? D () : Rules::building (colony, t ("b").i ());
	if (!b.empty ())
	{
		auto plate = Node3D::mesh_instance (plate_mesh, Models::mat ("plate"));
		plate->position.y = PLATE_H;
		content->add_child (plate);
		long size = b.get ("size", 1).i ();
		auto cells = Rules::building_cells (b);
		int cell = -1;
		for (size_t i = 0; i < cells.size (); i++)
			if (cells[i] == V2i (t ("q").ii (), t ("r").ii ())) cell = (int) i;
		std::string type = b ("type").s ();
		if (cell == 0)
		{
			// case d'ancrage : le modèle complet, qui s'étend sur les autres cases de l'emprise
			bool under_construction = !job.empty () && job ("kind").sref () == "build";
			NodeRef model = Models::building (type, under_construction ? 1 : b ("level").i (), size);
			model->position.y = PLATE_H;
			// orientation : la case 1 de l'emprise est la voisine Hex::DIRS[dir] (angle de 60° × dir)
			model->rotation.y = deg2rad (-60.0f * b.get ("dir", 0).f ());
			model->scale = Vec3 (MODEL_SCALE, MODEL_SCALE, MODEL_SCALE);
			content->add_child (model);
			if (under_construction) start_construction (key, model);
			else register_anims (model);
			if (b.get ("damaged", false).b ()) content->add_child (Models::smoke ());
			if (!job.empty () && job ("kind").sref () != "build")
			{
				NodeRef site = Models::work_site ();
				site->position.y = PLATE_H;
				content->add_child (site);
			}
		}
		else if (cell > 0 && cell >= Models::look_size (type, b ("level").i (), size))
		{
			// case réservée pour le palier suivant pendant l'amélioration : échafaudage en attendant
			NodeRef scaffold = Models::building ("scaffold", 0);
			scaffold->position.y = PLATE_H;
			scaffold->scale = Vec3 (MODEL_SCALE, MODEL_SCALE, MODEL_SCALE);
			content->add_child (scaffold);
		}
	}
	else if (s > 0)
	{
		Models::decorate (content, t, colony ("biome").s ());
		if (!job.empty () && (job ("kind").sref () == "clear" || job ("kind").sref () == "terraform")) content->add_child (Models::work_site ());
	}
	if (!job.empty () && job ("kind").sref () == "explore")
	{
		NodeRef d = Models::drone ();
		d->position.y = 1.5f;
		content->add_child (d);
		register_anims (d);
	}
}

void BaseView::register_anims (const NodeRef &r)
{
	r->each ([] (Node3D &n) {
		if (n.meta_spin != 0)
		{
			n.spin_axis = n.meta_spin_axis;
			n.spin_speed = n.meta_spin;
		}
		if (n.meta_bob) n.bob = true;
	});
}

void BaseView::update_frontier ()
{
	for (auto &key : tile_order)
	{
		const Var &t = colony ("tiles") (key.c_str ());
		float f = 0;
		if (t ("s").i () < 2 && Rules::is_explorable (colony, t ("q").ii (), t ("r").ii ()) && Rules::job_on_tile (colony, t ("q").ii (), t ("r").ii ()).empty ()) f = 1.0f;
		TileView &tv = tiles[key];
		if (tv.frontier != f)
		{
			tv.frontier = f;
			set_iparam (*tv.ground, "frontier", f);
		}
	}
}

void BaseView::rebuild_border ()
{
	MeshBuilder st;
	st.begin ();
	int count = 0;
	float hs = (float) Defs::HEX_SIZE;
	for (auto &p : colony ("tiles").dct ().items)
	{
		const Var &t = p.second;
		if (t ("s").i () != 2) continue;
		Vec3 c = hex_world (t ("q").i (), t ("r").i ());
		for (int i = 0; i < 6; i++)
		{
			V2i d = Hex::DIRS[i];
			Var n = Rules::tile_at (colony, t ("q").ii () + d.x, t ("r").ii () + d.y);
			if (!n.empty () && n ("s").i () == 2) continue;
			float y = std::max (elevation (t), elevation (n)) + 0.035f;
			Vec3 up (0, y, 0);
			Vec3 a = c + TileMesh::corner (i, hs) * 0.985f + up, b = c + TileMesh::corner ((i + 1) % 6, hs) * 0.985f + up;
			Vec3 ai = c + TileMesh::corner (i, hs) * 0.9f + up, bi = c + TileMesh::corner ((i + 1) % 6, hs) * 0.9f + up;
			st.cur_n = Vec3 (0, 1, 0);
			for (Vec3 v : { a, b, bi, a, bi, ai }) st.idx.push_back (st.add (v));
			count++;
		}
	}
	border->mesh = count > 0 ? st.build () : nullptr;
}

void BaseView::build_outer ()
{
	MeshBuilder st;
	st.begin ();
	const Var &pal = Defs::BIOMES (colony ("biome"));
	long radius = colony ("radius").i ();
	GdRng rng ((uint64_t) (colony ("id").i () * 977 + 3));
	Color oc = pal_color (pal, "outer");
	for (long k = radius + 1; k < radius + outer_rings + 1; k++)
	{
		float fade = (float) (k - radius) / outer_rings;
		for (auto h : Hex::ring ({ 0, 0 }, (int) k))
		{
			Vec3 p = hex_world (h.x, h.y);
			float a = clampff (1.0f - fade * 1.05f, 0, 1) * (float) rng.randf_range (0.6, 1.0);
			TileMesh::emit_prism (st, p + Vec3 (0, -0.1f - fade * 0.3f, 0), (float) Defs::HEX_SIZE * 0.985f, 2.0f, 0.08f, Color (oc.r, oc.g, oc.b, a));
		}
	}
	outer = Node3D::mesh_instance (st.build (), fog_mat);
	set_iparam (*outer, "tint", Vec3 (1, 1, 1));
	set_iparam (*outer, "fog", 1.0f);
	set_iparam (*outer, "water", 0.0f);
	set_iparam (*outer, "emission", 0.0f);
	set_iparam (*outer, "highlight", 0.0f);
	set_iparam (*outer, "frontier", 0.0f);
	outer->cast_shadow = false;
	world->add_child (outer);
}

// ================================================================ Animation d'arrivée

void BaseView::play_intro ()
{
	if (intro_tween) intro_tween->kill ();
	if (colony.empty ())
	{
		if (on_intro_finished) on_intro_finished ();
		return;
	}
	GdRng rng ((uint64_t) (colony ("id").i () * 31 + 5));
	TweenRef tw = Tweens::create (root);
	intro_tween = tw;
	float tiles_end = 0, last = 0;
	// (toutes les étapes en parallèle : chacune a son retard)
	for (auto &key : tile_order)
	{
		TileView &e = tiles[key];
		const Var &t = colony ("tiles") (key.c_str ());
		float delay = Hex::distance (V2i (t ("q").ii (), t ("r").ii ()), V2i (0, 0)) * INTRO_WAVE + (float) rng.randf () * 0.08f;
		std::weak_ptr<Node3D> wn = e.node;
		Vec3 rest = e.node->position;
		e.node->position = rest + Vec3 (0, -INTRO_DEPTH, 0);
		e.node->scale = Vec3 (0.35f, 0.35f, 0.35f);
		tw->method ([wn, rest] (float v) {
			if (auto n = wn.lock ()) n->position = rest + Vec3 (0, -INTRO_DEPTH * (1 - v), 0);
		}, 0, 1, 0.55f, 4).delay (delay).parallel ();
		tw->method ([wn] (float v) {
			if (auto n = wn.lock ())
			{
				float s = 0.35f + 0.65f * v;
				n->scale = Vec3 (s, s, s);
			}
		}, 0, 1, 0.45f, 4).delay (delay).parallel ();
		if (rng.randf () < 0.18) tw->callback ([] () { Sfx::ui ("pop", 0.0f, 0.25f); }).delay (delay + 0.3f).parallel ();
		tiles_end = std::max (tiles_end, delay + 0.55f);
		if (e.content && !e.content->children.empty ())
		{
			std::weak_ptr<Node3D> wc = e.content;
			e.content->scale = Vec3 (0.001f, 0.001f, 0.001f);
			float cdelay = delay + 0.5f + (float) rng.randf () * 0.2f;
			tw->method ([wc] (float v) {
				if (auto n = wc.lock ())
				{
					float s = std::max (0.001f, v);
					n->scale = Vec3 (s, s, s);
				}
			}, 0, 1, 0.5f, 4).delay (cdelay).parallel ();
			if (t ("b").i () >= 0) tw->callback ([] () { Sfx::ui ("pop", 3.0f, 0.15f); }).delay (cdelay + 0.25f).parallel ();
			last = std::max (last, cdelay + 0.5f);
		}
	}
	for (auto &n : { outer, veil.node, border })
		if (n) n->visible = false;
	tw->callback ([this] () { reveal_surroundings (); }).delay (tiles_end * 0.8f).parallel ();
	tw->callback ([this] () {
		if (on_intro_finished) on_intro_finished ();
	}).delay (std::max (last, tiles_end));
}

void BaseView::reveal_surroundings ()
{
	for (auto &n : { outer, veil.node, border })
		if (n) n->visible = true;
}

// ================================================================ Interaction

void BaseView::set_hover (const std::string &key)
{
	if (key == hover_key) return;
	if (!hover_key.empty () && tiles.count (hover_key)) set_iparam (*tiles[hover_key].ground, "highlight", 0.0f);
	hover_key = key;
	hover_label->visible = false;
	if (key.empty () || !tiles.count (key)) return;
	set_iparam (*tiles[key].ground, "highlight", 1.0f);
	const Var &t = colony ("tiles") (key.c_str ());
	if (t ("s").i () < 2 && tiles[key].frontier > 0.5f)
	{
		hover_label->visible = true;
		hover_label->position = top_position (key) + Vec3 (0, 1.4f, 0);
	}
}

void BaseView::set_selected (const std::string &key)
{
	selected_key = key;
	if (key.empty () || !tiles.count (key))
	{
		select->visible = false;
		return;
	}
	select->visible = true;
	select->position = top_position (key) + Vec3 (0, 0.03f, 0);
}

void BaseView::set_ghost (const std::string &type, long level, long size)
{
	if (ghost)
	{
		ghost->queue_free ();
		ghost = nullptr;
	}
	ghost_type = type;
	if (type.empty ()) return;
	ghost = Models::building (type, level, size);
	ghost->scale = Vec3 (MODEL_SCALE, MODEL_SCALE, MODEL_SCALE);
	ghost_valid = true;
	Models::apply_ghost (ghost, true);
	ghost->visible = false;
	root->add_child (ghost);
}

void BaseView::update_ghost (const std::string &key, bool valid, int dir)
{
	if (!ghost) return;
	ghost->visible = !key.empty ();
	if (key.empty ()) return;
	ghost->position = top_position (key) + Vec3 (0, PLATE_H, 0);
	ghost->rotation.y = deg2rad (-60.0f * dir);
	if (valid != ghost_valid)
	{
		ghost_valid = valid;
		Models::apply_ghost (ghost, valid);
	}
}

void BaseView::process (float delta)
{
	time += delta;
	if (select->visible)
	{
		float s = 1.0f + 0.035f * std::sin (time * 5.0f);
		select->scale = Vec3 (s, 1.0f, s);
	}
	update_constructions ();
}

// ================================================================ Chantiers

void BaseView::start_construction (const std::string &key, const NodeRef &model)
{
	AABB box = Models::visual_aabb (model).transformed (model->global_transform ());
	constructions[key] = { Models::apply_construction (model), box.pos.y, box.end ().y };
}

// monte la hauteur de coupe de chaque chantier selon l'avancement de son travail
void BaseView::update_constructions ()
{
	if (constructions.empty ()) return;
	double now = G.now ();
	for (auto &p : constructions)
	{
		const Var &t = colony ("tiles") (p.first.c_str ());
		Var job = Rules::job_on_tile (colony, t ("q").ii (), t ("r").ii ());
		float frac = 1.0f;
		if (!job.empty ()) frac = (float) clampf ((now - job ("start").f ()) / maxf (0.001, job ("end").f () - job ("start").f ()), 0.0, 1.0);
		float cut = lerpff (p.second.bottom - 0.02f, p.second.top + 0.02f, frac);
		for (auto &m : p.second.mats) m->set ("cut_y", cut);
	}
}
