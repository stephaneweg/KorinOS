// base_view.h -- vue 3D d'une colonie (porté de scripts/view/base_view.gd) : cases hexagonales, décor, bâtiments,
// chantiers, brouillard translucide et nuages, frontière du territoire, survol, sélection, fantôme de placement,
// animation d'arrivée.
#pragma once
#include <functional>
#include <map>
#include "core/common.h"
#include "gfx/renderer.h"
#include "view/cloud_veil.h"

struct TileView
{
	NodeRef node, ground, content;
	std::string sig;
	float frontier = -1.0f;
};

struct BaseView
{
	static int outer_rings;
	static constexpr float MODEL_SCALE = 0.95f;
	static constexpr float PLATE_H = 0.1f;
	static constexpr float INTRO_WAVE = 0.07f;
	static constexpr float INTRO_DEPTH = 3.0f;

	NodeRef root;			// le nœud BaseView
	Var colony;
	std::map<std::string, TileView> tiles;
	std::vector<std::string> tile_order;	// (ordre des clés de colony.tiles)
	std::string hover_key, selected_key;
	std::function<void ()> on_intro_finished;

	BaseView ();
	static float elevation (const Var &t);
	Vec3 top_position (const std::string &key) const;
	std::string pick_ray (Vec3 from, Vec3 dir) const;
	void show_colony (const Var &c);
	void refresh ();
	void play_intro ();
	void set_hover (const std::string &key);
	void set_selected (const std::string &key);
	void set_ghost (const std::string &type, long level = 1, long size = 1);
	void update_ghost (const std::string &key, bool valid, int dir = 0);
	void process (float delta);

private:
	NodeRef world, border, select, hover_label, ghost, outer;
	MeshRef hex_mesh, plate_mesh;
	MatRef tile_mat, fog_mat;
	CloudVeil veil;
	std::string ghost_type;
	bool ghost_valid = true;
	struct Construction { std::vector<MatRef> mats; float bottom, top; };
	std::map<std::string, Construction> constructions;
	float time = 0;
	TweenRef intro_tween;
	std::string signature (const std::string &key) const;
	void make_tile (const std::string &key);
	void update_tile (const std::string &key);
	void register_anims (const NodeRef &root);
	void update_frontier ();
	void rebuild_border ();
	void build_outer ();
	void start_construction (const std::string &key, const NodeRef &model);
	void update_constructions ();
	void reveal_surroundings ();
};

void set_iparam (Node3D &n, const std::string &name, UValue v);
