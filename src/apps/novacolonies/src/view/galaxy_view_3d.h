// galaxy_view_3d.h -- la galaxie en 3D (porté de scripts/view/galaxy_view_3d.gd, version PC) : planètes low-poly à
// leur position de carte (hauteur visuelle tirée de la graine), anneaux d'appartenance, noms, marqueur de la colonie,
// route vers la sélection, flottes en vol (vaisseau représentatif, rayon d'espionnage, compte à rebours hostile).
#pragma once
#include <map>
#include "core/common.h"
#include "gfx/scene.h"

struct GalaxyView3D
{
	static float unit;
	static constexpr float HEIGHT = 10.0f, FLEET_SHIP_LENGTH = 3.2f, ROUTE_LIFT = 0.9f, ROUTE_CLEARANCE = 1.9f;
	static constexpr float FLEET_SHIP_TRANSPARENCY = 0.45f, PICK_FACTOR = 2.2f;
	static constexpr long PIRATE_OWNER = -2;
	NodeRef root;
	long selected_id = -1, hover_id = -1;
	int star_count = 320;
	float planet_scale = 1.0f;

	static Color mission_color (const std::string &mission);
	static Vec3 extent ();
	static Vec3 planet_position (const Var &p);
	static float planet_radius (const Var &p);
	static std::string flagship (const Var &ships);
	static Var raid_fleet (const Var &s, double now);
	static float fleet_progress (const Var &f, double now);

	GalaxyView3D ();
	void process (float delta);
	long pick (Vec3 origin, Vec3 dir);	// -1 : aucune

private:
	struct PlanetView { NodeRef root, body, ring, sel, hover, marker, sub; float radius; };
	struct FleetView { std::string key; NodeRef ship, line, eta; bool spy; };
	std::map<long, PlanetView> planets;
	std::map<long, FleetView> fleets;
	NodeRef route;
	float time = 0, label_clock = 0;
	long origin_id = -1;
	std::map<std::string, MatRef> mats;
	void add_planet (const Var &p);
	NodeRef make_stars ();
	NodeRef torus (float inner, float outer);
	NodeRef label (const std::string &text, int font_size, Color col);
	MatRef mat (Color col);
	MatRef glow_mat (Color col);
	NodeRef line_mesh (Color col, float radius = 0.05f);
	static void set_line (Node3D &mi, Vec3 a, Vec3 b);
	Color ring_color (const Var &p);
	void refresh_labels ();
	void update_route ();
	NodeRef fleet_ship (const std::string &type, Color accent);
	NodeRef spy_beam ();
	std::pair<Vec3, Vec3> route_ends (const Var &o, const Var &t);
	void update_fleets ();
	void free_fleet (long fid);
};
