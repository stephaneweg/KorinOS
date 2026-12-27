// main_scene.cpp -- porté de scripts/main.gd (même ordre).
#include "app/main_scene.h"
#include "ui/splash.h"
#include <algorithm>
#include "audio/sfx.h"
#include "core/combat.h"
#include "core/game.h"
#include "core/rules.h"
#include "core/world_gen.h"
#include "ui/hud.h"
#include "view/base_effects.h"
#include "view/models.h"

MainScene *g_main = nullptr;

MainScene::MainScene () { g_main = this; }
MainScene::~MainScene () {}

void MainScene::ready ()
{
	// jeu de modèles de vaisseaux à comparer (shipset=cruisers)
	if (G.has_arg ("shipset")) Models::ship_set = G.arg ("shipset");
	scene = Node3D::make ("Main");
	setup_environment ();
	base_view = std::make_unique<BaseView> ();
	scene->add_child (base_view->root);
	effects = std::make_unique<BaseEffects> ();
	scene->add_child (effects->root);
	G.fleet_launched.connect ([this] (long c, Var s) { on_fleet_launched (c, s); });
	G.fleet_returned.connect ([this] (long c, Var s) { on_fleet_returned (c, s); });
	G.raid_happened.connect ([this] (long c, Var b) { on_raid_happened (c, b); });
	hud = make_hud (this);
	G.colony_changed.connect ([this] (long id) { on_colony_changed (id); });
	G.colony_switched.connect ([this] () { on_colony_switched (); });
	on_colony_switched ();
	apply_debug_args ();
	// écran d'accueil au lancement (une fois ; captures : seulement avec `splash=1`, ou `splash=hold` pour l'image
	// figée), puis animation d'arrivée du plateau (sautée pour les captures automatiques, sauf avec `intro=1`)
	bool captured = G.has_arg ("shot");
	bool intro = !captured || G.has_arg ("intro");
	if (hud && !SplashScreen::shown && (!captured || G.has_arg ("splash")))
		hud->show_splash (G.arg ("splash") == "hold", intro ? std::function<void ()> ([this] () { base_view->play_intro (); }) : nullptr);
	else if (intro) base_view->play_intro ();
}

void MainScene::setup_environment ()
{
	env = Environment ();
	env.sky = std::make_shared<Material> ();
	env.sky->shader = Shaders::load (res ("res://shaders/sky.gdshader"));
}

void MainScene::apply_debug_args ()
{
	std::string sc = G.arg ("scenario");
	if (sc == "demo") demo_scenario ();
	else if (sc == "multi") multi_scenario ();
	if (G.has_arg ("cam_dist"))
	{
		camera_rig.target_distance = camera_rig.distance = (float) atof (G.arg ("cam_dist").c_str ());
	}
	if (G.has_arg ("cam_yaw")) camera_rig.target_yaw = camera_rig.yaw = deg2rad ((float) atof (G.arg ("cam_yaw").c_str ()));
	if (G.has_arg ("select")) select_tile (G.arg ("select"));
	if (G.has_arg ("place")) start_placement (G.arg ("place"));
	if (hud && G.has_arg ("window"))
	{
		hud->open_window (G.arg ("window"));
		if (G.has_arg ("planet")) hud->select_planet (atol (G.arg ("planet").c_str ()));
	}
	if (G.has_arg ("skip")) G.debug_skip (atof (G.arg ("skip").c_str ()));
	if (G.has_arg ("raid_soon"))
	{
		G.debug_raid_soon ();
		double m = atof (G.arg ("raid_soon").c_str ());
		if (m > 1.0) G.state["raid"]["next_at"] = G.now () + m * 60.0;
	}
	if (hud && G.has_arg ("cinematic"))
	{
		if (G.arg ("cinematic") == "deathstar") hud->play_battle (G.debug_doom_battle ());
		else
		{
			Var att = Combat::fleet_stacks (G.state, D ({ { "fighter", 14 }, { "corvette", 4 }, { "cargo", 1 } }));
			Var def = Combat::pirate_stacks (3, WorldGen::pirate_garrison (3), 3);
			hud->play_battle (Combat::record (Combat::resolve (att, def), "player", "pirate", "Selion IV"));
		}
	}
	if (G.has_arg ("fx_launch")) on_fleet_launched (G.colony () ("id").i (), D ({ { "fighter", 6 }, { "cargo", 2 } }));
	if (G.has_arg ("fx_land")) on_fleet_returned (G.colony () ("id").i (), D ({ { "fighter", 5 }, { "corvette", 2 } }));
	if (G.has_arg ("fx_raid"))
	{
		Var col = G.colony ();
		Var pirates = Combat::pirate_stacks (3, D ({ { "fighter", 10 }, { "corvette", 3 } }), 0);
		Var defense = Combat::colony_defense_stacks (G.state, col);
		on_raid_happened (col ("id").i (), Combat::record (Combat::resolve (pirates, defense), "pirate", "player", col ("name").s ()));
	}
	if (hud && G.has_arg ("pillage"))
	{
		Var pc = G.colony ();
		Var raiders = Combat::pirate_stacks (4, D ({ { "fighter", 14 }, { "corvette", 4 } }), 0);
		Var guards = Combat::colony_defense_stacks (G.state, pc);
		Var sample = Combat::record (Combat::resolve (raiders, guards), "pirate", "player", pc ("name").s ());
		sample["colony_id"] = pc ("id").i ();
		sample["pillage"] = true;
		if (G.arg ("pillage") == "base") play_pillage (sample);
		else hud->play_battle (sample);
	}
}

// ================================================================ Mises en scène de la base

void MainScene::play_pillage (const Var &battle)
{
	long cid = battle.get ("colony_id", -1).i ();
	if (!base_view || Rules::colony_by_id (G.state, cid).empty ()) return;
	if (hud) hud->close_windows ();
	if (cid != G.colony () ("id").i ()) G.switch_colony (cid);
	cancel_placement ();
	clear_selection ();
	camera_rig.focus (Vec3 ());
	camera_rig.target_distance = 21.0f;
	camera_rig.target_pitch = deg2rad (-40.0f);
	TweenRef tw = Tweens::create ();
	tw->prop (&camera_rig.target_yaw, camera_rig.target_yaw + TAU_F * 0.3f, BaseEffects::RAID_DURATION);
	on_raid_happened (cid, battle);
	if (hud) hud->show_pillage_banner (battle, BaseEffects::RAID_DURATION);
}

Vec3 MainScene::pad_position ()
{
	Array yards = Rules::buildings_of (G.colony (), "shipyard");
	std::string key = !yards.empty () ? Hex::key (yards[0] ("q").ii (), yards[0] ("r").ii ()) : Hex::key (0, 0);
	return base_view->top_position (key) + Vec3 (0, BaseView::PLATE_H, 0);
}

void MainScene::on_fleet_launched (long colony_id, const Var &ships)
{
	if (base_view && colony_id == G.colony () ("id").i ()) effects->launch (ships, pad_position ());
}

void MainScene::on_fleet_returned (long colony_id, const Var &ships)
{
	if (base_view && colony_id == G.colony () ("id").i ()) effects->land (ships, pad_position ());
}

void MainScene::on_raid_happened (long colony_id, const Var &battle)
{
	if (!base_view || colony_id != G.colony () ("id").i ()) return;
	std::vector<Vec3> targets, turrets;
	for (auto &b : G.colony () ("buildings").values ())
	{
		Vec3 p = base_view->top_position (Hex::key (b ("q").ii (), b ("r").ii ()));
		(b ("type").sref () == "turret" ? turrets : targets).push_back (p);
	}
	effects->raid (battle, Vec3 (), targets, turrets);
}

// scenario=demo : colonie avancée avec recherche, chantier, flottes et combat
void MainScene::demo_scenario ()
{
	Var &s = G.state;
	Var c = G.colony ();
	G.debug_resources ();
	for (auto &b : c ("buildings").values ())
		if (b ("type").sref () == "hq") const_cast<Var &> (b)["level"] = 5;
	Array free;
	for (auto &t : c ("tiles").values ())
		if (t ("s").i () == 2 && t ("b").i () < 0 && (t ("t").sref () == "plain" || t ("t").sref () == "fertile")) free.push_back (t);
	std::vector<std::pair<const char *, int>> entries = { { "lab", 4 }, { "shipyard", 5 }, { "storage", 3 }, { "drone_bay", 2 } };
	for (auto &e : entries)
	{
		if (free.empty ()) break;
		Var tile = free.back ();
		free.pop_back ();
		WorldGen::add_building (s, c, e.first, tile ("q").ii (), tile ("r").ii (), e.second);
	}
	for (const char *id : { "energy_tech", "propulsion", "weapons", "armor", "scanning", "agronomy" }) s["research"][id] = 3;
	c["ships"] = D ({ { "probe", 3 }, { "fighter", 30 }, { "corvette", 6 }, { "cargo", 4 } });
	G.research ("astrophysics");
	G.build_ships ("fighter", 10);
	// deux chantiers avancés à 35 % et 70 % pour voir la construction progressive
	std::vector<std::pair<const char *, double>> sites = { { "habitat", 0.35 }, { "reactor", 0.7 } };
	for (auto &e : sites)
	{
		if (free.empty ()) break;
		Var site = free.back ();
		free.pop_back ();
		if (G.build (e.first, site ("q").ii (), site ("r").ii ()).empty ())
		{
			Var job = c ("jobs").at (-1);
			double shift = (job ("end").f () - job ("start").f ()) * e.second;
			job["start"] = job ("start").f () - shift;
			job["end"] = job ("end").f () - shift;
			focus_tile (Hex::key (site ("q").ii (), site ("r").ii ()));
		}
	}
	Var home = Rules::colony_planet (s, c);
	std::vector<Var> pirates;
	for (auto &p : s ("planets").arr ())
		if (p ("kind").sref () == "pirate") pirates.push_back (p);
	std::stable_sort (pirates.begin (), pirates.end (), [&] (const Var &x, const Var &y) { return Rules::planet_distance (home, x) < Rules::planet_distance (home, y); });
	if (pirates.size () >= 2)
	{
		G.send_fleet ("attack", pirates[0] ("id").i (), D ({ { "fighter", 14 }, { "cargo", 1 } }), D ());
		// arrivée quasi immédiate pour produire un vrai rapport de combat
		Var f = s ("fleets").at (-1);
		f["arrive_at"] = G.now () + 0.5;
		G.send_fleet ("spy", pirates[1] ("id").i (), D ({ { "probe", 1 } }), D ());
	}
	G.colony_changed.emit (c ("id").i ());
	G.global_changed.emit ();
}

// scenario=multi : bâtiments évolués sur plusieurs cases, dans des orientations variées
void MainScene::multi_scenario ()
{
	Var &s = G.state;
	Var c = G.colony ();
	G.debug_resources ();
	for (auto &tr : c ("tiles").values ())
	{
		Var t = tr;
		if (Hex::distance (V2i (t ("q").ii (), t ("r").ii ()), V2i (0, 0)) <= 4)
		{
			t["s"] = 2;
			const std::string &tt = t ("t").sref ();
			if (t ("b").i () < 0 && tt != "metal" && tt != "crystal" && tt != "water") t["t"] = "plain";
		}
	}
	for (auto &br : c ("buildings").values ())
	{
		Var b = br;
		if (b ("type").sref () == "hq")
		{
			b["level"] = 10;
			int hdir = Rules::find_footprint_dir (c, b ("q").ii (), b ("r").ii (), 3, b ("id").i (), 0);
			if (hdir >= 0) Rules::place_building (c, b, b ("q").ii (), b ("r").ii (), hdir, 3);
		}
	}
	struct E { const char *type; int level, q, r, dir; };
	for (E e : { E { "habitat", 10, 3, -1, 2 }, E { "farm", 12, -3, 1, 4 }, E { "storage", 6, 0, 3, 1 }, E { "shipyard", 6, 2, 2, 0 }, E { "lab", 6, -2, -1, 3 }, E { "solar", 8, 1, -3, 5 } })
	{
		Var tile = Rules::tile_at (c, e.q, e.r);
		if (tile.empty () || tile ("b").i () >= 0) continue;
		tile["t"] = "plain";
		Var nb = WorldGen::add_building (s, c, e.type, e.q, e.r, e.level);
		long size = Rules::footprint_size (e.type, e.level);
		int dir = Rules::find_footprint_dir (c, e.q, e.r, (int) size, nb ("id").i (), e.dir);
		if (dir >= 0) Rules::place_building (c, nb, e.q, e.r, dir, (int) size);
	}
	Var up_tile = Rules::tile_at (c, -1, 3);
	if (!up_tile.empty () && up_tile ("b").i () < 0)
	{
		up_tile["t"] = "plain";
		Var ub = WorldGen::add_building (s, c, "habitat", -1, 3, 4);
		G.upgrade (ub ("id").i ());
	}
	G.colony_changed.emit (c ("id").i ());
	G.global_changed.emit ();
}

std::string MainScene::pick (Vec2 screen)
{
	Vec3 o, d;
	camera_rig.camera.ray (screen.x, screen.y, view_w, view_h, o, d);
	return base_view->pick_ray (o, d);
}

void MainScene::process (float delta)
{
	frames++;
	camera_rig.view_w = view_w;
	camera_rig.view_h = view_h;
	camera_rig.text_focused = hud && hud->text_focused ();
	camera_rig.process (delta);
	Sfx::set_listener (camera_rig.camera.xf);
	if (!base_view) return;
	base_view->process (delta);
	Vec2 mouse = Input::mouse ();
	std::string key = over_ui ? "" : pick (mouse);
	base_view->set_hover (key);
	if (moving >= 0)
	{
		bool mvalid = false;
		int mdir = 0;
		if (!key.empty ())
		{
			const Var &mt = G.colony () ("tiles") (key.c_str ());
			mvalid = G.check_move (moving, mt ("q").ii (), mt ("r").ii ()).empty ();
			mdir = G.move_dir (moving, mt ("q").ii (), mt ("r").ii ());
		}
		base_view->update_ghost (key, mvalid, mdir);
	}
	else if (!placing.empty ())
	{
		bool valid = false;
		if (!key.empty ())
		{
			const Var &t = G.colony () ("tiles") (key.c_str ());
			valid = G.check_build (placing, t ("q").ii (), t ("r").ii ()).empty ();
		}
		base_view->update_ghost (key, valid);
	}
}

void MainScene::unhandled_input (const InputEvent &e)
{
	if (!base_view) return;
	if (camera_rig.handle_input (e)) return;
	if (e.type == InputEvent::MOUSE_BUTTON && e.button <= MB_MIDDLE)
	{
		if (e.pressed)
		{
			press = Press ();
			press.active = true;
			press.button = e.button;
			press.pos = e.pos;
			press.ground = camera_rig.ground_point (e.pos);
			if (e.button == MB_RIGHT && is_placing ())
			{
				cancel_placement ();
				press = Press ();
			}
		}
		else if (press.active && press.button == e.button)
		{
			if (!press.drag)
			{
				if (e.button == MB_LEFT) click (e.pos);
				else if (e.button == MB_RIGHT) clear_selection ();
			}
			press = Press ();
		}
	}
	else if (e.type == InputEvent::MOUSE_MOTION && press.active)
	{
		if (!press.drag && e.pos.distance_to (press.pos) > 8.0f) press.drag = true;
		if (press.drag)
		{
			// bouton du milieu : déplacer la vue ; clic droit : pivoter (le clic gauche ne sert qu'aux clics)
			if (press.button == MB_MIDDLE) camera_rig.drag_pan (press.ground, e.pos);
			else if (press.button == MB_RIGHT) camera_rig.orbit (e.relative);
		}
	}
	else if (e.type == InputEvent::KEY && e.pressed && !e.echo)
	{
		if (e.key == Key::ESC)
		{
			if (is_placing ()) cancel_placement ();
			else if (!selected_key.empty ()) clear_selection ();
			else if (hud) hud->toggle_menu ();
		}
		else if (e.key == Key::F12)
		{
			if (hud && G.dev_tools ()) hud->toggle_debug ();
		}
	}
}

void MainScene::click (Vec2 pos) { click_key (pick (pos)); }

// clic sur une case : construit si un placement est en cours, sinon sélectionne
void MainScene::click_key (const std::string &key)
{
	if (moving >= 0)
	{
		if (key.empty ()) return;
		const Var &mt = G.colony () ("tiles") (key.c_str ());
		if (G.move_building (moving, mt ("q").ii (), mt ("r").ii ()).empty ())
		{
			cancel_placement ();
			select_tile (key);
		}
		return;
	}
	if (!placing.empty ())
	{
		if (key.empty ()) return;
		const Var &t = G.colony () ("tiles") (key.c_str ());
		if (G.build (placing, t ("q").ii (), t ("r").ii ()).empty ())
		{
			if (!Input::shift ()) cancel_placement ();
			select_tile (key);
		}
		return;
	}
	if (key.empty ()) clear_selection ();
	else select_tile (key);
}

void MainScene::select_tile (const std::string &key)
{
	selected_key = key;
	base_view->set_selected (key);
	if (hud) hud->show_selection (key);
}

void MainScene::clear_selection ()
{
	selected_key = "";
	base_view->set_selected ("");
	if (hud) hud->show_selection ("");
}

void MainScene::start_placement (const std::string &type)
{
	clear_selection ();
	moving = -1;
	placing = type;
	base_view->set_ghost (type);
	if (hud) hud->on_placement_changed (type);
}

void MainScene::start_move (long bid)
{
	Var b = Rules::building (G.colony (), bid);
	if (b.empty ()) return;
	cancel_placement ();
	clear_selection ();
	moving = bid;
	base_view->set_ghost (b ("type").s (), b ("level").i (), b.get ("size", 1).i ());
	if (hud) hud->on_move_changed (bid);
}

void MainScene::cancel_placement ()
{
	placing = "";
	moving = -1;
	base_view->set_ghost ("");
	if (hud) hud->on_placement_changed ("");
}

void MainScene::focus_tile (const std::string &key) { camera_rig.focus (base_view->top_position (key)); }

void MainScene::on_colony_changed (long id)
{
	if (id == G.colony () ("id").i ())
	{
		base_view->refresh ();
		if (hud) hud->refresh_selection ();
	}
}

void MainScene::on_colony_switched ()
{
	Var c = G.colony ();
	cancel_placement ();
	effects->clear ();
	clear_selection ();
	base_view->show_colony (c);
	camera_rig.bounds = (float) (c ("radius").f () * Defs::HEX_SIZE * 1.5);
	camera_rig.focus (Vec3 (), true);
	if (hud) hud->on_colony_switched ();
}
