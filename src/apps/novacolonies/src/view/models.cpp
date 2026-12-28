// models.cpp -- porté de scripts/view/models.gd (même ordre).
#include "view/models.h"
#include <map>
#include "core/rules.h"
#include "data/models_k.h"
#include "gfx/models.h"
#include "view/tile_mesh.h"

namespace Models {
std::string ship_set = "mix";
const Color PLAYER_ACCENT (0.25f, 0.65f, 1.0f);
const Vec3 DEATH_STAR_DISH (-1.28f, 0.8f, 0.0f);
static const float MODEL_SCALE = 0.95f;	// BaseView.MODEL_SCALE
static std::map<std::string, MatRef> s_mats;
static std::map<std::string, MeshRef> s_meshes;

static std::string kay_path (const std::string &name) { return res ("res://assets/kaykit/" + name + ".gltf"); }

// ================================================================ Chargement

NodeRef kaykit (const std::string &name)
{
	NodeRef node = Models3D::gltf (kay_path (name));
	for (const char *fan_name : { "windturbine_tall_fan", "windturbine_low_fan" })
		if (auto fan = node->find (fan_name))
		{
			fan->meta_spin_axis = Vec3 (0, 0, 1);
			fan->meta_spin = 4.0f;
		}
	if (name == "dome")
	{
		// le verre d'origine est quasi invisible : verre teinté avec reflet sur les bords, sans ombre portée
		node->each ([] (Node3D &n) {
			if (n.mesh)
			{
				n.material_override = mat ("glass");
				n.cast_shadow = false;
			}
		});
	}
	if (auto sprinkler = node->find ("sprinkler"))
	{
		sprinkler->meta_spin_axis = Vec3 (0, 1, 0);
		sprinkler->meta_spin = 1.5f;
	}
	return node;
}

NodeRef part (const std::string &name)
{
	auto mi = Node3D::mesh_instance (Models3D::obj (res ("res://assets/ships/Spacestation_" + name + ".obj")));
	mi->name = name;
	if (ends_with (name, "Rotating"))
	{
		mi->meta_spin_axis = Vec3 (0, 1, 0);
		mi->meta_spin = 1.2f;
	}
	return mi;
}

NodeRef add (const NodeRef &parent, const std::string &name, Vec3 pos, float rot_y, float s)
{
	NodeRef n = kaykit (name);
	n->position = pos;
	n->rotation.y = rot_y;
	n->scale = Vec3 (s, s, s);
	parent->add_child (n);
	return n;
}

static NodeRef entry_node (const std::string &name)
{
	if (starts_with (name, "ship:")) return part (name.substr (5));
	if (starts_with (name, "fx:")) return fx (name.substr (3));
	return kaykit (name);
}

// décalage d'une case de l'emprise (0, 1, 2) ou d'une liaison ("01", "02", "12") et sa rotation
static std::pair<Vec3, float> cell_offset (const Var &anchor)
{
	V3 a = Hex::to_world (1, 0), b = Hex::to_world (0, 1);
	Vec3 c1 = Vec3 ((float) a.x, (float) a.y, (float) a.z) / MODEL_SCALE;
	Vec3 c2 = Vec3 ((float) b.x, (float) b.y, (float) b.z) / MODEL_SCALE;
	std::string s = anchor.s ();
	if (s == "1") return { c1, 0.f };
	if (s == "2") return { c2, 0.f };
	if (s == "01") return { c1 * 0.5f, 0.f };
	if (s == "02") return { c2 * 0.5f, -60.f };
	if (s == "12") return { (c1 + c2) * 0.5f, -120.f };
	return { Vec3 (), 0.f };
}

static void build_entries (const NodeRef &root, const Var &entries)
{
	for (auto &e : entries.arr ())
	{
		NodeRef n = entry_node (e.at (0).s ());
		auto cell = cell_offset (e.size () > 6 ? e.at (6) : Var (0));
		n->position = cell.first + Vec3 (e.at (1).f (), e.at (2).f (), e.at (3).f ());
		n->rotation.y = deg2rad (e.at (4).f () + cell.second);
		float s = e.at (5).f ();
		n->scale = Vec3 (s, s, s);
		root->add_child (n);
	}
}

int look_index (const std::string &type, long level, long size)
{
	if (level <= 0 || !ModelsK::LOOKS.has (type.c_str ())) return -1;
	int idx = 0;
	const Var &looks = ModelsK::LOOKS (type.c_str ());
	for (int i = 0; i < looks.size (); i++)
		if (level >= looks.at (i).at (0).i () && Rules::footprint_size (type, looks.at (i).at (0).i ()) <= size) idx = i;
	return idx;
}

int look_size (const std::string &type, long level, long size)
{
	int i = look_index (type, level, size);
	return i < 0 ? 1 : (int) Rules::footprint_size (type, ModelsK::LOOKS (type.c_str ()).at (i).at (0).i ());
}

NodeRef building (const std::string &type, long level, long size)
{
	NodeRef root = Node3D::make (type);
	if (level <= 0)
	{
		build_entries (root, ModelsK::LOOKS ("scaffold").at (0).at (1));
		return root;
	}
	const Var &looks = ModelsK::LOOKS.has (type.c_str ()) ? ModelsK::LOOKS (type.c_str ()) : ModelsK::LOOKS ("scaffold");
	build_entries (root, looks.at (std::max (0, look_index (type, level, size))).at (1));
	return root;
}

bool has_craftpix (const std::string &type) { return ModelsK::CRAFTPIX.has (type.c_str ()); }

NodeRef ship (const std::string &type, Color accent)
{
	if (type == "deathstar") return death_star ();
	if (has_craftpix (type)) return craftpix_ship (type, accent);
	NodeRef root = Node3D::make (type);
	for (auto &e : ModelsK::SHIP_BLUEPRINTS (type.c_str ()).arr ())
	{
		NodeRef mi = part (e.at (0).s ());
		mi->position = Vec3 (e.at (1).f (), e.at (2).f (), e.at (3).f ());
		mi->rotation = Vec3 (deg2rad (e.at (4).f ()), deg2rad (e.at (5).f ()), deg2rad (e.at (6).f ()));
		float s = e.at (7).f ();
		mi->scale = Vec3 (s, s, s);
		root->add_child (mi);
	}
	return root;
}

NodeRef craftpix_ship (const std::string &type, Color accent)
{
	const Var &entry = ship_set == "cruisers" && ModelsK::CRAFTPIX_CRUISERS.has (type.c_str ()) ? ModelsK::CRAFTPIX_CRUISERS (type.c_str ()) : ModelsK::CRAFTPIX (type.c_str ());
	NodeRef model = Models3D::gltf (res (ModelsK::CRAFTPIX_DIR + entry.at (0).s ()));
	AABB box = model->visual_aabb ();
	float s = entry.at (1).f () / std::max (box.size.x, 0.001f);
	model->set_transform (Transform (Basis::from_scale (Vec3 (s, s, s)), -box.center () * s) * model->local ());
	MatRef material = craftpix_material (accent);
	model->each ([&] (Node3D &n) {
		if (n.mesh) n.material_override = material;
	});
	NodeRef root = Node3D::make (type);
	root->add_child (model);
	return root;
}

MatRef craftpix_material (Color accent)
{
	char key[48];
	snprintf (key, sizeof key, "craftpix:%06x", accent.to_rgb ());
	auto it = s_mats.find (key);
	if (it != s_mats.end ()) return it->second;
	auto m = std::make_shared<Material> ();
	m->shader = Shaders::load (res ("res://shaders/ship_palette.gdshader"));
	m->set ("palette", Tex::load (res (ModelsK::CRAFTPIX_PALETTE), true, true));
	m->set_color ("accent", accent, false);
	s_mats[key] = m;
	return m;
}

static Basis basis_up_to (Vec3 n) { return Basis (Quat::between (Vec3 (0, 1, 0), n.normalized ())); }

NodeRef death_star ()
{
	NodeRef root = Node3D::make ("deathstar");
	root->add_child (Node3D::mesh_instance (Prim::sphere (1.6f, 3.2f, 24, 12), mat ("deathstar")));
	auto trench = Node3D::mesh_instance (Prim::torus (1.52f, 1.66f, 48, 6), mat ("deathstar_dark"));
	trench->scale = Vec3 (1.0f, 0.4f, 1.0f);
	root->add_child (trench);
	Vec3 normal = DEATH_STAR_DISH.normalized ();
	Basis tilt = basis_up_to (normal);
	auto dish = Node3D::mesh_instance (Prim::sphere (0.6f, 1.2f), mat ("deathstar_dark"));
	dish->set_transform (Transform (tilt * Basis::from_scale (Vec3 (1.0f, 0.22f, 1.0f)), normal * 1.47f));
	root->add_child (dish);
	auto lens = Node3D::mesh_instance (Prim::sphere (0.12f, 0.24f), mat ("deathstar_laser"));
	lens->position = DEATH_STAR_DISH;
	root->add_child (lens);
	// tourelles réparties sur l'hémisphère nord, antennes aux pôles
	for (int i = 0; i < 5; i++)
	{
		float a = TAU_F * i / 5.0f + 0.9f;
		Vec3 n = Vec3 (std::cos (a) * 0.62f, 0.78f, std::sin (a) * 0.62f).normalized ();
		NodeRef gun = part ("Weapon_Cannon");
		gun->set_transform (Transform (basis_up_to (n) * Basis::from_scale (Vec3 (0.26f, 0.26f, 0.26f)), n * 1.5f));
		root->add_child (gun);
	}
	NodeRef top = part ("Miscellaneous_Dish");
	top->set_transform (Transform (Basis::from_scale (Vec3 (0.5f, 0.5f, 0.5f)), Vec3 (0, 1.55f, 0)));
	root->add_child (top);
	NodeRef bottom = part ("Miscellaneous_Dish");
	bottom->set_transform (Transform (Basis (Vec3 (1, 0, 0), PI_F) * Basis::from_scale (Vec3 (0.5f, 0.5f, 0.5f)), Vec3 (0, -1.55f, 0)));
	root->add_child (bottom);
	return root;
}

// ================================================================ Effets & décor

NodeRef fx (const std::string &name)
{
	if (name == "crystals") return Node3D::mesh_instance (crystal_mesh (3), mat ("crystal"));
	if (name == "core")
	{
		NodeRef root = Node3D::make ("core");
		auto mi = Node3D::mesh_instance (Prim::sphere (0.32f, 0.64f), mat ("core"));
		mi->meta_bob = true;
		root->add_child (mi);
		root->add_child (Node3D::omni (Color (0.4f, 0.9f, 1.0f), 1.5f, 2.5f));
		return root;
	}
	if (name == "labcore")
	{
		auto mi = Node3D::mesh_instance (Prim::sphere (0.22f, 0.44f), mat ("labcore"));
		mi->meta_bob = true;
		return mi;
	}
	if (name == "shield")
	{
		auto mi = Node3D::mesh_instance (Prim::sphere (1.2f, 1.2f, 64, 32, true), mat ("shield"));
		mi->cast_shadow = false;
		return mi;
	}
	return Node3D::make ();
}

MeshRef crystal_mesh (int variant)
{
	std::string key = "crystal_" + std::to_string (variant);
	auto it = s_meshes.find (key);
	if (it != s_meshes.end ()) return it->second;
	MeshRef m = TileMesh::crystal_cluster (1000 + variant * 77);
	s_meshes[key] = m;
	return m;
}

void set_alt (const NodeRef &node)
{
	node->each ([] (Node3D &n) {
		if (n.mesh) n.material_override = mat ("alt");
	});
}

void decorate (const NodeRef &parent, const Var &tile, const std::string &biome)
{
	GdRng rng ((uint64_t) (tile ("v").i () * 7919 + tile ("q").i () * 131 + tile ("r").i () * 17));
	bool alt = biome != "desert";
	const std::string &t = tile ("t").sref ();
	// (les arguments de Godot sont évalués de gauche à droite : mêmes tirages, dans le même ordre)
	auto R = [&] (double a, double b) { return (float) rng.randf_range (a, b); };
	if (t == "rock")
	{
		float x = R (-0.2, 0.2), z = R (-0.2, 0.2);
		float ry = (float) (rng.randf () * TAU_F);
		float s = R (0.7, 0.9);
		NodeRef r1 = add (parent, "rocks_B", Vec3 (x, 0, z), ry, s);
		float a = (float) (rng.randf () * TAU_F);
		float ry2 = (float) (rng.randf () * TAU_F);
		NodeRef r2 = add (parent, "rock_B", Vec3 (0.55f, 0, -0.45f).rotated (Vec3 (0, 1, 0), a), ry2, 0.8f);
		if (alt)
		{
			set_alt (r1);
			set_alt (r2);
		}
	}
	else if (t == "metal")
	{
		NodeRef r = add (parent, "rocks_A", Vec3 (-0.1f, 0, 0.1f), (float) (rng.randf () * TAU_F), 0.95f);
		if (alt) set_alt (r);
		for (int i = 0; i < 6; i++)
		{
			float rad = R (0.12, 0.22);
			auto mi = Node3D::mesh_instance (Prim::sphere (rad, rad * 1.6f, 6, 3), mat ("gold"));
			float x = R (-0.6, 0.6), z = R (-0.6, 0.6);
			mi->position = Vec3 (x, rad * 0.5f, z);
			parent->add_child (mi);
		}
	}
	else if (t == "crystal")
	{
		auto mi = Node3D::mesh_instance (crystal_mesh ((int) (tile ("v").i () % 4)), mat ("crystal"));
		mi->rotation.y = (float) (rng.randf () * TAU_F);
		parent->add_child (mi);
		NodeRef r = add (parent, "rock_A", Vec3 (0.6f, 0, 0.4f), (float) (rng.randf () * TAU_F), 0.9f);
		if (alt) set_alt (r);
	}
	else if (t == "ruins")
	{
		NodeRef s = add (parent, "structure_low", Vec3 (0.1f, -0.3f, 0), (float) (rng.randf () * TAU_F), 0.8f);
		s->rotation.z = 0.25f;
		NodeRef g = add (parent, "basemodule_garage", Vec3 (-0.35f, -0.55f, 0.3f), (float) (rng.randf () * TAU_F), 0.5f);
		g->rotation.x = 0.3f;
		NodeRef r = add (parent, "rock_B", Vec3 (0.6f, 0, 0.5f), (float) (rng.randf () * TAU_F), 0.7f);
		if (alt) set_alt (r);
		add (parent, "cargo_B", Vec3 (-0.6f, 0, -0.5f), (float) (rng.randf () * TAU_F), 0.8f);
	}
	else if (t == "fertile")
	{
		long n = rng.randi_range (2, 4);
		for (long i = 0; i < n; i++)
		{
			NodeRef tr = tree (rng);
			float x = R (-0.7, 0.7), z = R (-0.6, 0.6);
			tr->position = Vec3 (x, 0, z);
			parent->add_child (tr);
		}
	}
	else if (t == "plain")
	{
		if (rng.randf () < 0.3)
		{
			float x = R (-0.6, 0.6), z = R (-0.6, 0.6);
			float ry = (float) (rng.randf () * TAU_F);
			float s = R (0.5, 0.9);
			NodeRef r = add (parent, "rock_A", Vec3 (x, 0, z), ry, s);
			if (alt) set_alt (r);
		}
		if (biome == "lush" && rng.randf () < 0.35)
		{
			NodeRef tr = tree (rng);
			float x = R (-0.6, 0.6), z = R (-0.6, 0.6);
			tr->position = Vec3 (x, 0, z);
			parent->add_child (tr);
		}
	}
}

NodeRef tree (GdRng &rng)
{
	NodeRef root = Node3D::make ("tree");
	float s = (float) rng.randf_range (0.7, 1.2);
	root->scale = Vec3 (s, s, s);
	auto trunk = Node3D::mesh_instance (Prim::cylinder (0.035f, 0.06f, 0.3f, 6), mat ("trunk"));
	trunk->position.y = 0.15f;
	root->add_child (trunk);
	std::string leaf = rng.randf () < 0.5 ? "leaf" : "leaf2";
	if (rng.randf () < 0.5)
	{
		for (int k = 0; k < 2; k++)
		{
			auto cone = Node3D::mesh_instance (Prim::cylinder (0.0f, 0.28f - k * 0.08f, 0.45f - k * 0.08f, 7), mat (leaf));
			cone->position.y = 0.45f + k * 0.25f;
			root->add_child (cone);
		}
	}
	else
	{
		for (int k = 0; k < 3; k++)
		{
			float rad = 0.2f - k * 0.03f;
			auto blob = Node3D::mesh_instance (Prim::sphere (rad, rad * 2.0f, 7, 4), mat (leaf));
			float x = (float) rng.randf_range (-0.08, 0.08), z = (float) rng.randf_range (-0.08, 0.08);
			blob->position = Vec3 (x, 0.42f + k * 0.14f, z);
			root->add_child (blob);
		}
	}
	return root;
}

NodeRef drone ()
{
	NodeRef root = Node3D::make ("drone");
	NodeRef lander = kaykit ("lander_A");
	lander->scale = Vec3 (0.4f, 0.4f, 0.4f);
	root->add_child (lander);
	NodeRef light = Node3D::omni (Color (1.0f, 0.75f, 0.3f), 2.0f, 2.5f);
	light->position.y = -0.2f;
	root->add_child (light);
	root->meta_bob = true;
	return root;
}

NodeRef work_site ()
{
	NodeRef root = Node3D::make ("work_site");
	add (root, "spacetruck", Vec3 (0.85f, 0.05f, 0.65f), deg2rad (40), 0.9f);
	add (root, "cargo_A_packed", Vec3 (-0.85f, 0, 0.6f), 0.3f, 0.7f);
	return root;
}

NodeRef smoke ()
{
	NodeRef n = Node3D::make ("smoke");
	n->particles = std::make_unique<Particles> ();
	Particles &p = *n->particles;
	p.amount = 12;
	p.lifetime = 2.2f;
	p.mesh = Prim::sphere (0.16f, 0.32f, 6, 3);
	p.material = mat ("smoke");
	p.direction = Vec3 (0, 1, 0);
	p.spread = 20.0f;
	p.vel_min = 0.3f;
	p.vel_max = 0.7f;
	p.gravity = Vec3 (0.1f, 0.25f, 0);
	p.scale_min = 0.6f;
	p.scale_max = 1.6f;
	p.ramp = { Color (0.15f, 0.15f, 0.15f, 0.8f), Color (0.45f, 0.45f, 0.45f, 0.0f) };
	p.local_coords = false;
	n->position.y = 1.2f;
	return n;
}

void apply_ghost (const NodeRef &node, bool valid)
{
	MatRef m = mat (valid ? "ghost_ok" : "ghost_bad");
	node->each ([&] (Node3D &n) {
		if (n.mesh)
		{
			n.material_override = m;
			n.cast_shadow = false;
		}
	});
}

// Version « chantier » d'un bâtiment : partie bâtie opaque (matériaux recopiés dans construction_solid) coupée à la
// hauteur monde cut_y, hologramme translucide au-dessus. Rend les matériaux dont il faut animer cut_y.
std::vector<MatRef> apply_construction (const NodeRef &node)
{
	auto ghost = std::make_shared<Material> ();
	ghost->shader = Shaders::load (res ("res://shaders/construction_ghost.gdshader"));
	std::vector<MatRef> out = { ghost };
	std::map<Material *, MatRef> solids;
	node->each ([&] (Node3D &n) {
		if (n.light) n.visible = false;
		if (!n.mesh) return;
		n.surface_override.assign (n.mesh->surfaces.size (), nullptr);
		for (size_t i = 0; i < n.mesh->surfaces.size (); i++)
		{
			MatRef src = n.material_override ? n.material_override : n.mesh->surfaces[i].material;
			Material *key = src.get ();
			if (!solids.count (key))
			{
				MatRef made;
				// verre, bouclier, shaders maison : seulement l'hologramme jusqu'à la fin du chantier
				if (!src || !src->std_src || src->std_src->transparent || src->std_src->unshaded) made = ghost;
				else
				{
					const StdMat &b = *src->std_src;
					auto m = std::make_shared<Material> ();
					m->shader = Shaders::load (res ("res://shaders/construction_solid.gdshader"));
					m->set_color ("albedo", b.albedo, true);
					if (b.albedo_tex) m->set ("albedo_tex", b.albedo_tex);
					m->set ("roughness", b.roughness);
					m->set ("metallic", b.metallic);
					m->set ("uv1_scale", Vec3 (b.uv_scale.x, b.uv_scale.y, 1));
					m->set ("uv1_offset", Vec3 (b.uv_offset.x, b.uv_offset.y, 0));
					m->set ("use_vertex_color", b.vertex_color);
					if (b.emission_on)
					{
						m->set_color ("emission", b.emission, false);
						m->set ("emission_energy", b.emission_energy);
					}
					m->next_pass = ghost;
					made = m;
					out.push_back (m);
				}
				solids[key] = made;
			}
			n.surface_override[i] = solids[key];
		}
		n.material_override = nullptr;
	});
	return out;
}

AABB visual_aabb (const NodeRef &node) { return node->visual_aabb (); }

// ================================================================ Matériaux

static MatRef std_mat (Color c, float rough = 0.7f, float metal = 0.0f)
{
	StdMat m;
	m.albedo = c;
	m.roughness = rough;
	m.metallic = metal;
	return m.make ();
}

MatRef mat (const std::string &key)
{
	auto it = s_mats.find (key);
	if (it != s_mats.end ()) return it->second;
	MatRef m;
	StdMat s;
	if (key == "deathstar") m = std_mat (Color (0.56f, 0.58f, 0.63f), 0.8f, 0.25f);
	else if (key == "deathstar_dark") m = std_mat (Color (0.2f, 0.21f, 0.25f), 0.9f, 0.2f);
	else if (key == "deathstar_laser")
	{
		s.albedo = Color (0.4f, 1.0f, 0.5f);
		s.roughness = 0.7f;
		s.emission_on = true;
		s.emission = Color (0.3f, 1.0f, 0.4f);
		s.emission_energy = 3.0f;
		m = s.make ();
	}
	else if (key == "plate")
	{
		s.albedo = Color (0.2f, 0.22f, 0.27f);
		s.roughness = 0.5f;
		s.metallic = 0.35f;
		s.cull_disabled = true;
		m = s.make ();
	}
	else if (key == "border")
	{
		s.albedo = Color (0.35f, 0.9f, 1.0f);
		s.roughness = 0.5f;
		s.emission_on = true;
		s.emission = Color (0.3f, 0.85f, 1.0f);
		s.emission_energy = 1.8f;
		s.cull_disabled = true;
		m = s.make ();
	}
	else if (key == "select")
	{
		s.unshaded = true;
		s.cull_disabled = true;
		s.albedo = Color (1.4f, 0.95f, 0.3f);
		m = s.make ();
	}
	else if (key == "ghost_ok" || key == "ghost_bad")
	{
		s.albedo = key == "ghost_ok" ? Color (0.35f, 1.0f, 0.5f, 0.5f) : Color (1.0f, 0.3f, 0.25f, 0.5f);
		s.roughness = 0.7f;
		s.transparent = true;
		s.unshaded = true;
		m = s.make ();
		m->no_shadow = true;
	}
	else if (key == "crystal")
	{
		s.albedo = Color (0.4f, 0.88f, 1.0f);
		s.roughness = 0.15f;
		s.emission_on = true;
		s.emission = Color (0.15f, 0.65f, 1.0f);
		s.emission_energy = 1.2f;
		s.rim_on = true;
		s.rim = 0.6f;
		m = s.make ();
	}
	else if (key == "labcore")
	{
		s.albedo = Color (0.8f, 0.6f, 1.0f);
		s.roughness = 0.2f;
		s.emission_on = true;
		s.emission = Color (0.7f, 0.4f, 1.0f);
		s.emission_energy = 2.5f;
		m = s.make ();
	}
	else if (key == "gold") m = std_mat (Color (1.0f, 0.76f, 0.28f), 0.3f, 0.85f);
	else if (key == "leaf") m = std_mat (Color (0.34f, 0.66f, 0.26f), 0.85f);
	else if (key == "leaf2") m = std_mat (Color (0.2f, 0.5f, 0.26f), 0.85f);
	else if (key == "trunk") m = std_mat (Color (0.42f, 0.28f, 0.18f), 0.9f);
	else if (key == "core")
	{
		s.albedo = Color (0.5f, 0.95f, 1.0f);
		s.roughness = 0.2f;
		s.emission_on = true;
		s.emission = Color (0.3f, 0.9f, 1.0f);
		s.emission_energy = 4.0f;
		m = s.make ();
	}
	else if (key == "shield")
	{
		m = std::make_shared<Material> ();
		m->shader = Shaders::compile ("shader_type spatial;\nrender_mode unshaded, cull_disabled, blend_mix, depth_draw_never, shadows_disabled;\nvoid fragment() {\n\tfloat f = pow(1.0 - abs(dot(NORMAL, VIEW)), 3.0);\n\tfloat bands = 0.5 + 0.5 * sin(UV.y * 60.0 - TIME * 3.0);\n\tALBEDO = vec3(0.35, 0.8, 1.0);\n\tALPHA = clamp(f * 0.55 + bands * 0.05, 0.0, 0.6);\n}\n", "shield");
	}
	else if (key == "glass")
	{
		// verre des dômes : légère teinte bleutée, reflet renforcé sur les bords (Fresnel), éclairé
		m = std::make_shared<Material> ();
		m->shader = Shaders::compile ("shader_type spatial;\nrender_mode blend_mix, depth_draw_never, cull_back;\nuniform vec3 tint : source_color = vec3(0.72, 0.9, 1.0);\nvoid fragment() {\n\tfloat f = pow(1.0 - clamp(dot(NORMAL, VIEW), 0.0, 1.0), 2.5);\n\tALBEDO = tint;\n\tROUGHNESS = 0.05;\n\tSPECULAR = 0.9;\n\tALPHA = clamp(0.12 + f * 0.55, 0.0, 0.75);\n\tEMISSION = tint * f * 0.25;\n}\n", "glass");
	}
	else if (key == "smoke")
	{
		s.albedo = Color (0.3f, 0.3f, 0.3f, 0.7f);
		s.roughness = 1.0f;
		s.transparent = true;
		s.vertex_color = true;
		m = s.make ();
	}
	else if (key == "alt")
	{
		s.albedo_tex = Tex::load (res ("res://assets/kaykit/spacebits_texture_alt.png"), true, true);
		s.roughness = 0.9f;
		m = s.make ();
	}
	else m = std_mat (Color (1, 0, 1));
	s_mats[key] = m;
	return m;
}
}
