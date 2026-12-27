// galaxy_window.cpp -- carte galactique (porté de scripts/ui/galaxy_window.gd) et sa vue 3D (galaxy_viewport.gd) :
// glisser pour tourner, molette pour zoomer, bouton du milieu pour déplacer, clic pour choisir, double-clic pour centrer.
#include "core/game.h"
#include "core/rivals.h"
#include "core/rules.h"
#include "ui/windows.h"
#include "view/galaxy_view_3d.h"

using namespace UI;

static Color empire_color (const Var &e) { return Color (e ("color").at (0).f (), e ("color").at (1).f (), e ("color").at (2).f ()); }

// ================================================================ GalaxyViewport

struct GalaxyViewport : Control
{
	std::function<void (long)> planet_clicked;
	long selected_id = -1;
	std::unique_ptr<GalaxyView3D> view;
	NodeRef scene;
	Environment env;
	Camera cam;
	RenderTarget rt;
	Vec3 target;
	float yaw = 0, pitch = -40, dist = 78;
	std::string drag;
	Vec2 press_pos;
	bool moved = false;
	TweenRef tween;
	std::shared_ptr<HBoxContainer> legend;

	GalaxyViewport ()
	{
		clip_contents = true;
		mouse_filter = MOUSE_FILTER_STOP;
		scene = Node3D::make ("galaxy");
		env.sky = std::make_shared<Material> ();
		env.sky->shader = Shaders::load (res ("res://shaders/sky.gdshader"));
		env.ambient = Color (0.5f, 0.55f, 0.75f);
		env.ambient_energy = 0.8f;
		env.glow_intensity = 0.7f;
		env.exposure = 1.0f;
		env.saturation = 1.0f;
		env.contrast = 1.0f;
		env.sun_rot_deg = Vec3 (-40, -50, 0);
		env.sun_energy = 1.3f;
		env.sun_color = Color (1.0f, 0.95f, 0.88f);
		env.fill_rot_deg = Vec3 (-20, 130, 0);
		env.fill_energy = 0.5f;
		env.fill_color = Color (0.55f, 0.65f, 1.0f);
		env.shadows = false;
		view = std::make_unique<GalaxyView3D> ();
		view->selected_id = selected_id;
		scene->add_child (view->root);
		cam.fov = 45;
		cam.zfar = 800;
		// vue de départ centrée sur la colonie affichée
		Var home = Rules::colony_planet (G.state, G.colony ());
		if (!home.empty ())
		{
			target = GalaxyView3D::planet_position (home);
			target.y = 0;
		}
		auto hint = label (tr ("Glisser : tourner  ·  Molette : zoom  ·  Bouton du milieu : déplacer  ·  Double-clic : centrer"), 13, DIM);
		hint->add_const ("outline_size", 4);
		hint->add_color ("font_outline_color", Color (0, 0, 0, 0.9f));
		add_child (hint);
		hint->offset[0] = hint->offset[2] = 14;
		hint->offset[1] = hint->offset[3] = 10;
		legend = hbox (16);
		legend->mouse_filter = MOUSE_FILTER_IGNORE;
		std::pair<Color, std::string> items[] = { { GREEN.lightened (0.2f), tr ("Vos colonies") }, { RED, tr ("Pirates") }, { Color (0.6f, 0.64f, 0.72f), tr ("Planètes libres") },
			{ CYAN, tr ("Colonie affichée") }, { GOLD, tr ("Sélection") } };
		for (auto &e : items)
		{
			auto l = label ("●  " + e.second, 13, e.first, true);
			l->add_const ("outline_size", 4);
			l->add_color ("font_outline_color", Color (0, 0, 0, 0.9f));
			legend->add_child (l);
		}
		add_child (legend);
		legend->set_anchors_preset (PRESET_BOTTOM_LEFT);
		legend->grow_v = GROW_BEGIN;
		legend->offset[0] = legend->offset[2] = 14;
		legend->offset[1] = legend->offset[3] = -10;
		process = [this] (Control &, float dt) {
			view->selected_id = selected_id;
			if (is_visible_in_tree ())
			{
				view->process (dt);
				scene_update (*scene, dt, 0);
			}
		};
	}

	void update_camera ()
	{
		Vec3 dir = (Basis (Vec3 (0, 1, 0), deg2rad (yaw)) * Basis (Vec3 (1, 0, 0), deg2rad (pitch))).xform (Vec3 (0, 0, 1));
		cam.xf = Transform::looking_at (target + dir * dist, target);
	}

	void prerender () override
	{
		int w = std::max (8, (int) std::lround (size.x * UI::ui_scale ())), h = std::max (8, (int) std::lround (size.y * UI::ui_scale ()));
		rt.ensure (w, h, false, false);
		update_camera ();
		static float t = 0;
		t += 0.016f;
		std::vector<ProjectedLabel> labels;
		Renderer::render (*scene, cam, env, rt, t, &labels);
		glBindFramebuffer (GL_FRAMEBUFFER, rt.fbo);
		Canvas::begin (w, h, 1.0f);
		Canvas::end ();
		// les noms des planètes dessinés dans l'image de la vue (comme les Label3D du SubViewport)
		extern void draw_labels_into (const std::vector<ProjectedLabel> &, int, int);
		draw_labels_into (labels, w, h);
	}

	void draw () override { Canvas::texture_id (rt.color, Rect2 (Vec2 (), size), Color (1, 1, 1, 1), true); }

	long pick_at (Vec2 global)
	{
		Vec2 lp = to_local (global) * UI::ui_scale ();
		Vec3 o, d;
		cam.ray (lp.x, lp.y, rt.w, rt.h, o, d);
		return view->pick (o, d);
	}

	void focus (long id)
	{
		Var p = Rules::planet_by_id (G.state, id);
		if (p.empty ()) return;
		if (tween) tween->kill ();
		Vec3 from = target, to = GalaxyView3D::planet_position (p);
		float d0 = dist, d1 = std::min (std::max (dist, 12.0f), 32.0f);
		tween = Tweens::create ();
		tween->method ([this, from, to, d0, d1] (float v) {
			target = from.lerp (to, v);
			dist = lerpff (d0, d1, v);
		}, 0, 1, 0.6f, Ease::IN_OUT_SINE);
	}

	bool gui_input (const InputEvent &e) override
	{
		if (e.type == InputEvent::MOUSE_BUTTON)
		{
			if (e.button == MB_WHEEL_UP || e.button == MB_WHEEL_DOWN)
			{
				if (e.pressed)
				{
					if (tween) tween->kill ();
					dist = clampff (dist * (e.button == MB_WHEEL_UP ? 0.88f : 1.14f), 12.0f, 220.0f);
				}
			}
			else if (e.button == MB_LEFT || e.button == MB_RIGHT)
			{
				if (e.pressed)
				{
					drag = "rotate";
					press_pos = e.pos;
					moved = false;
					if (e.double_click && e.button == MB_LEFT)
					{
						long id = pick_at (e.pos);
						if (id >= 0) focus (id);
					}
				}
				else
				{
					if (e.button == MB_LEFT && !moved)
					{
						long id = pick_at (e.pos);
						if (id >= 0)
						{
							selected_id = id;
							if (planet_clicked) planet_clicked (id);
						}
					}
					drag = "";
				}
			}
			else if (e.button == MB_MIDDLE)
			{
				drag = e.pressed ? "pan" : "";
				press_pos = e.pos;
			}
			return true;
		}
		if (e.type == InputEvent::MOUSE_MOTION)
		{
			if (drag == "rotate")
			{
				if ((e.pos - press_pos).length () > 4) moved = true;
				if (moved)
				{
					if (tween) tween->kill ();
					yaw -= e.relative.x * 0.3f;
					pitch = clampff (pitch - e.relative.y * 0.25f, -85.0f, -10.0f);
				}
			}
			else if (drag == "pan")
			{
				if (tween) tween->kill ();
				Basis b (Vec3 (0, 1, 0), deg2rad (yaw));
				target += b.xform (Vec3 (-e.relative.x, 0, -e.relative.y)) * dist * 0.0016f;
				Vec3 ext = GalaxyView3D::extent ();
				target = Vec3 (clampff (target.x, -ext.x, ext.x), clampff (target.y, -ext.y, ext.y), clampff (target.z, -ext.z, ext.z));
			}
			long hover = pick_at (e.pos);
			view->hover_id = hover;
			return true;
		}
		return false;
	}
};

// les Label3D de la vue de la galaxie, dans sa propre image
void draw_labels_into (const std::vector<ProjectedLabel> &labels, int w, int h)
{
	Canvas::begin (w, h, 1.0f);
	for (auto &pl : labels)
	{
		Label3D &l = *pl.label;
		int fs = std::clamp ((int) std::lround (l.font_size * l.pixel_size * pl.scale), 6, 200);
		FontRef f = l.bold ? font_bold : font;
		float tw = Fonts::text_width (f, fs, l.text);
		Vec2 at (std::round (pl.screen.x - tw / 2), std::round (pl.screen.y));
		int outline = (int) std::lround (l.outline_size * fs / (float) std::max (1, l.font_size));
		Canvas::text (f, fs, at, l.text, l.modulate, outline, l.outline);
	}
	Canvas::end ();
}

// ================================================================ GalaxyWindow

struct GalaxyWindow : GameWindow
{
	std::shared_ptr<GalaxyViewport> map;
	std::shared_ptr<VBoxContainer> info, form, fleets_box;
	long target_id = -1;
	std::string mission;
	std::map<std::string, long> ships, cargo;
	std::string info_sig, form_sig, fleets_sig;
	std::shared_ptr<Label> preview, error;
	std::shared_ptr<Button> send;
	std::vector<std::pair<std::weak_ptr<Label>, long>> fleet_labels;

	GalaxyWindow () : GameWindow (tr ("Carte galactique"), Vec2 (1490, 830))
	{
		auto h = hbox (12);
		h->size_v = SIZE_EXPAND_FILL;
		body->add_child (h);
		map = mk<GalaxyViewport> ();
		map->custom_min = Vec2 (1000, 700);
		map->planet_clicked = [this] (long id) {
			target_id = id;
			tick ();
		};
		h->add_child (map);
		auto scroll = mk<ScrollContainer> ();
		scroll->custom_min = Vec2 (430, 700);
		h->add_child (scroll);
		auto col = vbox (10);
		col->size_h = SIZE_EXPAND_FILL;
		scroll->add_child (col);
		info = vbox (5);
		col->add_child (info);
		col->add_child (mk<Separator> ());
		form = vbox (6);
		col->add_child (form);
		col->add_child (mk<Separator> ());
		fleets_box = vbox (6);
		col->add_child (fleets_box);
	}

	void refresh () override
	{
		map->selected_id = target_id;
		info_sig = form_sig = fleets_sig = "";
		tick ();
	}

	void select_planet (long id)
	{
		target_id = id;
		map->selected_id = id;
		tick ();
	}

	void tick () override
	{
		std::string sig = info_signature ();
		if (sig != info_sig)
		{
			info_sig = sig;
			rebuild_info ();
		}
		sig = form_signature ();
		if (sig != form_sig)
		{
			form_sig = sig;
			rebuild_form ();
		}
		else update_preview ();
		sig = fleets_signature ();
		if (sig != fleets_sig)
		{
			fleets_sig = sig;
			rebuild_fleets ();
		}
		update_fleet_times ();
	}

	static bool defenseless (const Var &p)
	{
		return p ("kind").sref () == "pirate" && p ("garrison").empty () && p ("turrets").i () == 0 && p ("regen_at").f () > G.now ();
	}

	std::string info_signature ()
	{
		Var p = Rules::planet_by_id (G.state, target_id);
		if (p.empty ()) return fmt ("none %d", { G.state ("colonies").size () });
		long regen_min = (long) ((p ("regen_at").f () - G.now ()) / 60.0);
		return json_stringify (A ({ target_id, G.colony () ("id").i (), p ("kind"), p ("colony_id").i (), p ("spy").get ("time", 0.0), json_stringify (p ("garrison")),
			p ("turrets").i (), regen_min, Rules::debris_total (p) }));
	}

	void rebuild_info ()
	{
		clear (*info);
		Var &s = G.state;
		Var p = Rules::planet_by_id (s, target_id);
		if (p.empty ())
		{
			info->add_child (title (tr ("Galaxie"), 22));
			info->add_child (wrap (tr ("Cliquez sur une planète pour afficher ses informations et y envoyer une flotte."), 15, DIM, 390));
			info->add_child (label (fmt (tr ("Colonies : %d / %d (Astrophysique)"), { s ("colonies").size (), Rules::max_colonies (s) }), 14, TEXT));
			return;
		}
		Var c = G.colony ();
		double now = G.now ();
		info->add_child (title (p ("name").s (), 24));
		bool mine = p ("colony_id").i () >= 0;
		if (mine) info->add_child (label (tr ("Votre colonie") + (p ("colony_id").i () == c ("id").i () ? tr ("  (affichée)") : std::string ()), 16, GREEN.lightened (0.35f), true));
		else if (p ("kind").sref () == "empire" && !Rivals::of_planet (s, p).empty ())
		{
			Var emp = Rivals::of_planet (s, p);
			bool home = Rivals::is_home (s, p);
			info->add_child (label (fmt ("%s  ·  %s", { tr (emp ("name")), tr (Defs::PERSONALITIES (emp ("personality")) ("name")) }), 16, empire_color (emp), true));
			info->add_child (label ((home ? tr ("Monde natal (imprenable)") : tr ("Colonie")) + fmt (tr ("  ·  opinion %d%s"), { (long) emp ("relation").f (), emp ("allied").b () ? tr ("  ·  ALLIÉ") : std::string () }), 14, TEXT));
			if (!home && p ("regen_at").f () > now) info->add_child (label (fmt (tr ("Sans défense : conquérable encore %s"), { Fmt::dur (p ("regen_at").f () - now) }), 14, GOLD, true));
			auto dip = icon_button (tr ("Diplomatie"), "star", "normal", 14, 38);
			dip->on_pressed = [this] () { hud->open_window ("empires"); };
			info->add_child (dip);
		}
		else if (p ("kind").sref () == "pirate")
		{
			info->add_child (label (fmt (tr ("Avant-poste pirate  ·  niveau %d"), { p ("level").i () }), 16, RED, true));
			if (defenseless (p))
			{
				info->add_child (label (tr ("Sans défense : colonisable !"), 15, GOLD, true));
				info->add_child (label (fmt (tr ("Les pirates reviennent dans %s"), { Fmt::dur (p ("regen_at").f () - now) }), 13, DIM));
			}
		}
		else info->add_child (label (tr ("Planète libre  ·  colonisable"), 16, GOLD, true));
		info->add_child (label (fmt (tr ("Biome %s  ·  taille %d"), { tr (Defs::BIOMES (p ("biome")) ("name")), p ("size").i () }), 14, TEXT));
		Var origin = Rules::colony_planet (s, c);
		if (!origin.empty () && origin ("id").i () != p ("id").i ())
			info->add_child (label (fmt (tr ("Distance depuis %s : %s u"), { c ("name"), Fmt::num (Rules::planet_distance (origin, p)) }), 14, TEXT));
		if (Rules::debris_total (p) > 0)
		{
			auto dh = hbox (6);
			dh->add_child (label (tr ("Champ de débris :"), 14, GOLD, true));
			dh->add_child (cost_row (p ("debris"), Var (), 13));
			info->add_child (dh);
		}
		if (!mine && !p ("spy").empty ()) info->add_child (spy_box (p, now));
		else if (p ("kind").sref () == "pirate") info->add_child (wrap (tr ("Garnison inconnue : envoyez une sonde espion."), 13, DIM, 390));
		if (mine && p ("colony_id").i () != c ("id").i ())
		{
			auto go = icon_button (tr ("Gérer cette colonie"), "galaxy", "accent", 15, 42);
			long cid = p ("colony_id").i ();
			go->on_pressed = [this, cid] () {
				G.switch_colony (cid);
				close_window ();
			};
			info->add_child (go);
		}
	}

	CtrlRef spy_box (const Var &p, double now)
	{
		auto box = panel (Color (0.05f, 0.08f, 0.14f, 0.95f), CYAN.darkened (0.3f), 8.0f, 8);
		auto v = vbox (3);
		box->add_child (v);
		const Var &spy = p ("spy");
		v->add_child (label (fmt (tr ("Dernier rapport (il y a %s)"), { Fmt::dur (now - spy ("time").f ()) }), 14, CYAN, true));
		const Var &g = spy ("garrison");
		if (g.empty ()) v->add_child (label (tr ("Garnison : aucune"), 13, TEXT));
		for (auto &kv : g.dct ().items) v->add_child (label (fmt (tr ("%s : %d"), { tr (Defs::SHIPS (kv.first) ("name")), kv.second.i () }), 13, TEXT));
		v->add_child (label (fmt (tr ("Tourelles : %d"), { spy.get ("turrets", 0).i () }), 13, TEXT));
		const Var &loot = spy ("loot");
		if (!loot.empty ())
		{
			auto h = hbox (6);
			h->add_child (label (tr ("Butin :"), 13, DIM));
			h->add_child (cost_row (loot, Var (), 13));
			v->add_child (h);
		}
		return box;
	}

	std::vector<std::string> missions_for (const Var &p)
	{
		if (p.empty () || p ("id").i () == G.colony () ("planet_id").i ()) return {};
		std::vector<std::string> out = { "spy", "colonize" };
		if (p ("colony_id").i () >= 0) out = { "transport", "deploy" };
		else if (p ("kind").sref () == "pirate") out = { "attack", "spy", "colonize" };
		else if (p ("kind").sref () == "empire")
		{
			Var e = Rivals::of_planet (G.state, p);
			out = e.get ("allied", false).b () ? std::vector<std::string> { "spy" } : std::vector<std::string> { "attack", "spy", "colonize" };
		}
		if (Rules::debris_total (p) > 0) out.push_back ("recycle");
		return out;
	}

	std::string form_signature ()
	{
		Var p = Rules::planet_by_id (G.state, target_id);
		auto missions = missions_for (p);
		if (std::find (missions.begin (), missions.end (), mission) == missions.end ()) mission = missions.empty () ? "" : missions[0];
		Var c = G.colony ();
		return std::to_string (target_id) + mission + std::to_string (c ("id").i ()) + json_stringify (c ("ships")) + join (missions, ",");
	}

	Var clean (const std::map<std::string, long> &d)
	{
		Var out = D ();
		for (auto &kv : d)
			if (kv.second > 0) out[Var (kv.first)] = kv.second;
		return out;
	}

	void rebuild_form ()
	{
		clear (*form);
		preview = error = nullptr;
		send = nullptr;
		Var c = G.colony ();
		Var p = Rules::planet_by_id (G.state, target_id);
		if (p.empty ()) return;
		auto missions = missions_for (p);
		if (missions.empty ())
		{
			form->add_child (wrap (tr ("C'est la planète de la colonie affichée : choisissez une autre destination."), 14, DIM, 390));
			return;
		}
		form->add_child (section (fmt (tr ("Envoyer une flotte depuis %s"), { c ("name") }), "rocket", 16));
		auto mrow = hbox (6);
		for (auto &m : missions)
		{
			auto b = button (tr (Defs::MISSIONS (m.c_str ()) ("name")), m == mission ? "selected" : "normal", 14);
			b->custom_min = Vec2 (missions.size () <= 3 ? 122.0f : 94.0f, 36);
			b->on_pressed = [this, m] () {
				mission = m;
				tick ();
			};
			mrow->add_child (b);
		}
		form->add_child (mrow);
		form->add_child (wrap (tr (Defs::MISSIONS (mission.c_str ()) ("desc")), 13, DIM, 390));
		if (Rules::ships_total (c ("ships")) <= 0)
		{
			form->add_child (wrap (fmt (tr ("Aucun vaisseau stationné sur %s. Construisez-en au chantier spatial."), { c ("name") }), 14, GOLD, 390));
			return;
		}
		form->add_child (label (tr ("Vaisseaux"), 15, ACCENT, true));
		for (auto &tv : Defs::SHIP_ORDER.arr ())
		{
			std::string type = tv.s ();
			long avail = c ("ships").get (type, 0).i ();
			if (avail <= 0 || Defs::SHIPS (type.c_str ()) ("speed").f () <= 0)
			{
				ships.erase (type);
				continue;
			}
			auto row = hbox (6);
			auto l = label (tr (Defs::SHIPS (type.c_str ()) ("name")), 14, TEXT);
			l->size_h = SIZE_EXPAND_FILL;
			row->add_child (l);
			row->add_child (label (fmt (tr ("dispo %d"), { avail }), 13, DIM));
			auto sp = spin ((float) avail, (float) (ships.count (type) ? ships[type] : 0), 90);
			ships[type] = (long) sp->value;
			sp->on_value_changed = [this, type] (float v) {
				ships[type] = (long) v;
				update_preview ();
			};
			row->add_child (sp);
			auto all_btn = button (tr ("Tout"), "ghost", 12);
			std::weak_ptr<SpinBox> wsp = sp;
			all_btn->on_pressed = [wsp, avail] () {
				if (auto s2 = wsp.lock ()) s2->set_value ((float) avail);
			};
			row->add_child (all_btn);
			form->add_child (row);
		}
		if (mission == "transport" || mission == "colonize" || mission == "deploy")
		{
			form->add_child (label (tr ("Cargaison"), 15, ACCENT, true));
			for (auto &rv : Defs::RES.arr ())
			{
				std::string r = rv.s ();
				auto row = hbox (6);
				row->add_child (icon (r, 20));
				auto l = label (tr (Defs::RES_INFO (r.c_str ()) ("name")), 14, TEXT);
				l->size_h = SIZE_EXPAND_FILL;
				row->add_child (l);
				auto sp = spin ((float) std::floor (c ("resources").get (r, 0.0).f ()), (float) (cargo.count (r) ? cargo[r] : 0), 110);
				sp->arrow_step = 100;
				cargo[r] = (long) sp->value;
				sp->on_value_changed = [this, r] (float v) {
					cargo[r] = (long) v;
					update_preview ();
				};
				row->add_child (sp);
				auto mx = button (tr ("Max"), "ghost", 12);
				mx->tooltip = tr ("Remplir la soute restante");
				std::weak_ptr<SpinBox> wsp = sp;
				mx->on_pressed = [this, wsp, r] () {
					auto s2 = wsp.lock ();
					if (!s2) return;
					Var pv = G.fleet_preview (target_id, clean (ships));
					double used = 0;
					for (auto &kv : cargo)
						if (kv.first != r) used += kv.second;
					double room = pv.get ("capacity", 0.0).f () - used;
					if (r == "hydrogen") room = std::min (room, (double) s2->max_value - pv.get ("fuel", 0.0).f ());
					s2->set_value ((float) clampf (room, 0, s2->max_value));
				};
				row->add_child (mx);
				form->add_child (row);
			}
		}
		else cargo.clear ();
		auto box = panel (Color (0.05f, 0.07f, 0.12f, 0.95f), BORDER, 8.0f, 8);
		auto v = vbox (4);
		box->add_child (v);
		preview = wrap ("", 14, TEXT, 380);
		v->add_child (preview);
		error = wrap ("", 13, RED, 380);
		v->add_child (error);
		form->add_child (box);
		send = button (tr ("Envoyer la flotte"), "green", 17);
		send->custom_min.y = 46;
		send->on_pressed = [this] () {
			if (G.send_fleet (mission, target_id, clean (ships), clean (cargo)).empty ())
			{
				ships.clear ();
				cargo.clear ();
				form_sig = "";
				tick ();
			}
		};
		form->add_child (send);
		update_preview ();
	}

	void update_preview ()
	{
		if (!preview) return;
		Var sh = clean (ships), cg = clean (cargo);
		Var pv = G.fleet_preview (target_id, sh);
		if (pv.empty ()) return;
		double used = 0;
		for (auto &kv : cg.dct ().items) used += kv.second.f ();
		if (sh.empty ()) preview->text = fmt (tr ("Distance %s u  ·  sélectionnez des vaisseaux."), { Fmt::num (pv ("distance").f ()) });
		else preview->text = fmt (tr ("Distance %s u  ·  trajet aller %s\nCarburant : %s hydrogène\nSoute : %s / %s"), {
			Fmt::num (pv ("distance").f ()), Fmt::dur (pv ("duration").f ()), Fmt::num (pv ("fuel").f ()), Fmt::num (used), Fmt::num (pv ("capacity").f ()) });
		std::string err = G.check_fleet (mission, target_id, sh, cg);
		error->text = err;
		error->visible = !err.empty ();
		send->disabled = !err.empty ();
	}

	std::string fleets_signature ()
	{
		Var parts = A ();
		for (auto &f : G.state ("fleets").arr ()) parts.append (A ({ f ("id").i (), f ("phase") }));
		return json_stringify (parts);
	}

	void rebuild_fleets ()
	{
		clear (*fleets_box);
		fleet_labels.clear ();
		Var &s = G.state;
		fleets_box->add_child (section (fmt (tr ("Flottes en vol (%d)"), { s ("fleets").size () }), "rocket", 16));
		if (s ("fleets").empty ())
		{
			fleets_box->add_child (label (tr ("Aucune flotte en vol."), 14, DIM));
			return;
		}
		for (auto &f : s ("fleets").arr ())
		{
			Var target = Rules::planet_by_id (s, f ("target_planet").i ());
			Var hostile = Rivals::by_id (s, f.get ("owner", -1).i ());
			std::string origin_name = Rules::colony_by_id (s, f ("origin_colony").i ()).get ("name", "?").s ();
			Color border = GalaxyView3D::mission_color (f ("mission").s ());
			std::string ttl = tr (Defs::MISSIONS (f ("mission")) ("name")) + " → " + target.get ("name", "?").s ();
			if (!hostile.empty ())
			{
				border = empire_color (hostile);
				origin_name = tr (hostile ("name"));
				ttl = fmt (tr ("HOSTILE : %s → %s"), { tr (hostile ("name")), target.get ("name", "?") });
			}
			auto p = panel (BG2, border, 8.0f, 8);
			auto v = vbox (3);
			p->add_child (v);
			auto head = hbox (6);
			auto t = label (ttl, 15, hostile.empty () ? TEXT : RED, true);
			t->size_h = SIZE_EXPAND_FILL;
			head->add_child (t);
			if (f ("phase").sref () == "out" && hostile.empty ())
			{
				auto recall = button (tr ("Rappeler"), "danger", 12);
				long fid = f ("id").i ();
				recall->on_pressed = [fid] () { G.recall_fleet (fid); };
				head->add_child (recall);
			}
			v->add_child (head);
			std::vector<std::string> sh;
			for (auto &kv : f ("ships").dct ().items) sh.push_back (fmt ("%d %s", { kv.second.i (), tr (Defs::SHIPS (kv.first) ("name")) }));
			v->add_child (wrap (fmt (tr ("Depuis %s  ·  %s"), { origin_name, join (sh, ", ") }), 12, DIM, 370));
			if (!f ("cargo").empty () && f ("phase").sref () == "back") v->add_child (wrap (fmt (tr ("Cargaison : %s"), { Fmt::cost (f ("cargo")) }), 12, GOLD, 370));
			auto tl = label ("", 13, GOLD);
			v->add_child (tl);
			fleet_labels.push_back ({ tl, f ("id").i () });
			fleets_box->add_child (p);
		}
	}

	void update_fleet_times ()
	{
		double now = G.now ();
		for (auto &e : fleet_labels)
		{
			auto lbl = e.first.lock ();
			if (!lbl) continue;
			for (auto &f : G.state ("fleets").arr ())
			{
				if (f ("id").i () != e.second) continue;
				if (f ("phase").sref () == "out") lbl->text = fmt (tr ("Arrivée dans %s"), { Fmt::dur (f ("arrive_at").f () - now) });
				else lbl->text = fmt (tr ("Retour dans %s"), { Fmt::dur (f ("return_at").f () - now) });
			}
		}
	}
};

std::shared_ptr<GameWindow> make_galaxy_window () { return mk<GalaxyWindow> (); }

void galaxy_select_planet (GameWindow *w, long id)
{
	if (auto g = dynamic_cast<GalaxyWindow *> (w)) g->select_planet (id);
}
