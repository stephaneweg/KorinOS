// main_scene.h -- la scène principale (porté de scripts/main.gd) : environnement, caméra, vue de la base, effets,
// HUD, entrées, sélection et placement.
#pragma once
#include <memory>
#include "gfx/renderer.h"
#include "view/base_view.h"
#include "view/camera_rig.h"

struct Hud;
struct BaseEffects;

struct MainScene
{
	NodeRef scene;		// racine 3D
	Environment env;
	CameraRig camera_rig;
	std::unique_ptr<BaseView> base_view;
	std::unique_ptr<BaseEffects> effects;
	Hud *hud = nullptr;
	std::string placing;
	long moving = -1;
	std::string selected_key;
	struct Press { int button = 0; Vec2 pos; Vec3 ground; bool drag = false; bool active = false; } press;
	int frames = 0;
	int view_w = 1280, view_h = 720;
	bool over_ui = false;	// le pointeur est sur l'interface (mis par le HUD)

	MainScene ();
	~MainScene ();
	void ready ();
	void setup_environment ();
	void apply_debug_args ();
	void demo_scenario ();
	void multi_scenario ();
	void process (float delta);
	void unhandled_input (const InputEvent &e);
	void click (Vec2 pos);
	void click_key (const std::string &key);
	std::string pick (Vec2 screen);
	void select_tile (const std::string &key);
	void clear_selection ();
	void start_placement (const std::string &type);
	void start_move (long bid);
	bool is_placing () const { return !placing.empty () || moving >= 0; }
	void cancel_placement ();
	void focus_tile (const std::string &key);
	void on_colony_changed (long id);
	void on_colony_switched ();
	void play_pillage (const Var &battle);
	Vec3 pad_position ();
	void on_fleet_launched (long colony_id, const Var &ships);
	void on_fleet_returned (long colony_id, const Var &ships);
	void on_raid_happened (long colony_id, const Var &battle);
};

extern MainScene *g_main;
