// tutorial.cpp -- porté de scripts/ui/tutorial.gd (version PC) et de tutorial_marker.gd.
// « ARIA », l'IA de bord, guide les premières minutes pas à pas : vue, ressources, premières constructions,
// énergie, objectifs, exploration, colons, bâtiments, menus. Chaque étape met en évidence le contrôle à utiliser
// (cadre doré animé) ou la case visée (flèche 3D) et se valide d'elle-même quand le joueur a fait l'action.
// Ensuite, chaque fenêtre ouverte pour la première fois (et la première alerte de raid) affiche un conseil.
// État dans la partie : state.tutorial = {step, done, tips}. Essais : `tutorial=1` relance (`tutorial=<étape>` : va
// à l'étape), `tip=<conseil>` affiche un conseil.
#include "ui/tutorial.h"
#include "audio/sfx.h"
#include "core/game.h"
#include "core/rules.h"
#include "ui/battle_cinematic.h"
#include "ui/windows.h"

using namespace UI;

static const std::vector<std::string> STEPS = { "welcome", "view", "controls", "resources", "mine", "crystal", "energy", "quests", "explore", "colonists", "building", "menus" };
static const std::vector<std::string> TIPS = { "research", "shipyard", "galaxy", "empires", "reports", "energy", "raid" };
static const float CHECK_INTERVAL = 0.2f;

// ---------------------------------------------------------------- repère 3D (TutorialMarker)

// flèche dorée qui rebondit au-dessus d'une case, et anneau pulsant au sol ; visible à travers le décor
static NodeRef make_marker (float size)
{
	static MatRef mat, ring_mat;
	if (!mat)
	{
		StdMat m;
		m.unshaded = true;
		m.albedo = GOLD;
		m.no_depth_test = true;
		mat = m.make ();
		mat->render_priority = 12;
		m.transparent = true;
		m.albedo = GOLD.with_alpha (0.85f);
		ring_mat = m.make ();
		ring_mat->render_priority = 12;
	}
	NodeRef root = Node3D::make ("tutorial_marker");
	NodeRef arrow = Node3D::mesh_instance (Prim::cylinder (0.0f, 0.42f * size, 0.9f * size, 16), mat);
	arrow->rotation.x = PI_F;
	arrow->cast_shadow = false;
	root->add_child (arrow);
	NodeRef ring = Node3D::mesh_instance (Prim::torus (0.82f * size, 1.0f * size, 32, 6), ring_mat);
	ring->scale = Vec3 (1.0f, 0.25f, 1.0f);
	ring->cast_shadow = false;
	root->add_child (ring);
	auto t = std::make_shared<float> (0.0f);
	std::weak_ptr<Node3D> wa = arrow, wr = ring;
	root->process = [t, wa, wr, size] (Node3D &, float dt) {
		*t += dt;
		if (auto a = wa.lock ()) a->position.y = (1.9f + 0.35f * std::sin (*t * 5.0f)) * size;
		float pulse = 1.0f + 0.12f * std::sin (*t * 5.0f);
		if (auto r = wr.lock ()) r->scale = Vec3 (pulse, 0.25f, pulse);
	};
	return root;
}

// ---------------------------------------------------------------- cadre doré (Highlight)

// cadre doré pulsant autour d'un contrôle, avec une flèche qui le désigne
struct Highlight : Control
{
	std::weak_ptr<Control> target;
	float t = 0;
	StyleBox box;

	Highlight ()
	{
		mouse_filter = MOUSE_FILTER_IGNORE;
		top_level = true;
		box.draw_center = false;
		box.set_border_width_all (4);
		box.border = GOLD;
		box.set_corner_radius_all (12);
		box.shadow = GOLD.with_alpha (0.45f);
		box.shadow_size = 14;
		visible = false;
	}

	void update (float delta)
	{
		t += delta;
		auto tg = target.lock ();
		if (!tg || tg->freed || !tg->is_visible_in_tree ())
		{
			visible = false;
			return;
		}
		visible = true;
		Rect2 r = tg->global_rect ();
		float grow = 7.0f + 3.0f * std::sin (t * 5.0f);
		set_position (r.pos - Vec2 (grow, grow));
		set_size (r.size + Vec2 (grow, grow) * 2.0f);
	}

	void draw () override
	{
		Canvas::style_box (box, Rect2 (Vec2 (), size));
		// flèche au-dessus (ou au-dessous si le contrôle touche le haut de l'écran), qui rebondit
		float bounce = 8.0f + 6.0f * std::sin (t * 6.0f);
		float cx = size.x * 0.5f;
		std::vector<Vec2> pts;
		if (pos.y > 60.0f)
		{
			float y = -bounce;
			pts = { Vec2 (cx, y), Vec2 (cx - 16.0f, y - 22.0f), Vec2 (cx + 16.0f, y - 22.0f) };
		}
		else
		{
			float y = size.y + bounce;
			pts = { Vec2 (cx, y), Vec2 (cx - 16.0f, y + 22.0f), Vec2 (cx + 16.0f, y + 22.0f) };
		}
		Canvas::polygon (pts, GOLD);
		Canvas::polyline ({ pts[0], pts[1], pts[2], pts[0] }, Color (0.3f, 0.18f, 0.0f), 2.0f);
	}
};

// ---------------------------------------------------------------- le guide

struct Info
{
	std::string kind, id, title, text, next, progress;
	bool skip = true;
	std::weak_ptr<Control> target;
	std::vector<std::string> tiles;
	bool empty () const { return kind.empty (); }
};

struct Guide : TutorialGuide
{
	std::shared_ptr<PanelContainer> bubble;
	std::shared_ptr<VBoxContainer> content;
	std::shared_ptr<Highlight> highlight;
	std::string sig, tip, marker_sig;
	float clock = 0;
	int entered = -1;
	struct { float yaw = 0, pitch = 0, dist = 0; Vec3 target; bool set = false; } view_start;
	std::vector<NodeRef> markers;

	void ready ()
	{
		mouse_filter = MOUSE_FILTER_IGNORE;
		bubble = panel (Color (0.03f, 0.06f, 0.13f, 0.96f), GOLD, 14.0f, 14);
		bubble->custom_min.x = 400.0f;
		content = vbox (10);
		bubble->add_child (content);
		hud->place_guide (bubble);
		bubble->visible = false;
		highlight = mk<Highlight> ();
		add_child (highlight);
		if (G.has_arg ("tutorial"))
		{
			restart ();
			auto it = std::find (STEPS.begin (), STEPS.end (), G.arg ("tutorial"));
			if (it != STEPS.end ()) state ()["step"] = (int) (it - STEPS.begin ());
		}
		if (G.has_arg ("tip")) tip = G.arg ("tip");
	}

	void restart () override
	{
		G.state["tutorial"] = D ({ { "step", 0 }, { "done", false }, { "tips", A () } });
		tip = "";
		sig = "";
		entered = -1;
		clock = 0;
	}

	void process_guide (float delta) override
	{
		highlight->update (delta);
		clock -= delta;
		if (clock > 0) return;
		clock = CHECK_INTERVAL;
		update ();
	}

	Var &state ()
	{
		if (!G.state.has ("tutorial")) G.state["tutorial"] = D ({ { "step", 0 }, { "done", true }, { "tips", A ({ "*" }) } });
		return G.state["tutorial"];
	}

	// pas de guide pendant les captures automatiques (sauf demande) ni pendant une cinématique
	bool enabled ()
	{
		if (G.has_arg ("shot") && !(G.has_arg ("tutorial") || G.has_arg ("tip"))) return false;
		if (hud->cinematic && !hud->cinematic->freed) return false;
		return true;
	}

	// ------------------------------------------------------------ déroulé

	void update ()
	{
		if (!enabled ())
		{
			show (Info ());
			return;
		}
		Var &t = state ();
		if (tip.empty ()) tip = next_tip ();
		Info info;
		if (!tip.empty ()) info = tip_info (tip);
		else if (!t ("done").b ())
		{
			advance ();
			if (!t ("done").b ()) info = step_info (STEPS[t ("step").i ()]);
		}
		show (info);
	}

	// passe les étapes déjà accomplies (ou sans objet sur cette plateforme)
	void advance ()
	{
		Var &t = state ();
		while (t ("step").i () < (int64_t) STEPS.size ())
		{
			const std::string &id = STEPS[t ("step").i ()];
			if (t ("step").i () != entered) enter (id);
			if (applies (id) && !step_done (id)) return;
			t["step"] = (int) t ("step").i () + 1;
		}
		t["done"] = true;
		clear_targets ();
	}

	void enter (const std::string &id)
	{
		entered = (int) state () ("step").i ();
		if (id == "view")
		{
			CameraRig &rig = hud->main->camera_rig;
			view_start = { rig.target_yaw, rig.target_pitch, rig.target_distance, rig.target, true };
		}
	}

	static bool applies (const std::string &id) { return id != "controls"; }	// « controls » : casque AR seulement

	bool step_done (const std::string &id)
	{
		if (id == "view") return view_moved ();
		if (id == "mine") return has ("metal_mine");
		if (id == "crystal") return has ("crystal_mine");
		if (id == "energy") return has ("solar") || has ("wind") || has ("reactor");
		if (id == "quests") return G.state ("quests_claimed").size () > 0;
		if (id == "explore") return exploring () || G.state ("stats").get ("explored", 0).i () > 0;
		if (id == "colonists") return has ("habitat");
		if (id == "building") return hud->building_panel->visible;
		return false;
	}

	bool view_moved ()
	{
		if (!view_start.set) return false;
		CameraRig &rig = hud->main->camera_rig;
		return std::fabs (rig.target_yaw - view_start.yaw) > 0.35f || std::fabs (rig.target_pitch - view_start.pitch) > 0.2f
			|| std::fabs (rig.target_distance - view_start.dist) > 4.0f || rig.target.distance_to (view_start.target) > 3.0f;
	}

	static bool has (const std::string &type) { return !Rules::buildings_of (G.colony (), type).empty (); }

	static bool exploring ()
	{
		for (auto &j : G.colony () ("jobs").arr ())
			if (j ("kind").sref () == "explore") return true;
		return false;
	}

	void next_step ()
	{
		state ()["step"] = (int) state () ("step").i () + 1;
		clock = 0;
	}

	void skip_all ()
	{
		state ()["done"] = true;
		clock = 0;
	}

	void tip_seen ()
	{
		state ()["tips"].append (tip);
		tip = "";
		clock = 0;
	}

	void no_more_tips ()
	{
		state ()["tips"] = A ({ "*" });
		tip = "";
		clock = 0;
	}

	// conseil à montrer : première ouverture d'une fenêtre, première alerte de raid
	std::string next_tip ()
	{
		const Var &tips = state () ("tips");
		if (tips.has (Var ("*"))) return "";
		for (auto &id : TIPS)
		{
			if (tips.has (Var (id))) continue;
			if (id == "raid")
			{
				if (hud->status->raid_panel && hud->status->raid_panel->is_visible_in_tree ()) return id;
			}
			else if (GameWindow *w = hud->window (id))
			{
				if (w->visible) return id;
			}
		}
		return "";
	}

	// ------------------------------------------------------------ contenu des étapes

	static std::string short_name (const std::string &type) { return tr (Defs::BUILDINGS (type.c_str ()) ("short")); }

	static std::string category_name (const std::string &type)
	{
		for (auto &kv : Defs::CATEGORIES.dct ().items)
			if (kv.second ("items").has (Var (type))) return tr (kv.second ("name"));
		return "";
	}

	static std::string tap_text () { return tr ("Cliquez dessus."); }

	// étape de construction : choisir la carte, puis la poser sur la case indiquée
	void build_step (Info &info, const std::string &type, const std::string &choose_text, const std::string &place_text)
	{
		if (hud->main->placing == type)
		{
			info.text = place_text + " " + tap_text ();
			std::string key = best_tile (type);
			if (!key.empty ()) info.tiles = { key };
		}
		else
		{
			info.text = choose_text;
			info.target = hud->build_bar->tutorial_target (type);
		}
	}

	Info step_info (const std::string &id)
	{
		Info info;
		info.kind = "step";
		info.id = id;
		if (id == "welcome")
		{
			info.title = tr ("Bienvenue, commandant !");
			info.text = tr ("Je suis ARIA, l'intelligence de bord de votre colonie. En quelques minutes, je vous montre comment la faire grandir : suivez les repères dorés.");
			info.next = tr ("C'est parti");
		}
		else if (id == "view")
		{
			info.title = tr ("La vue");
			info.text = tr ("Regardez autour de vous : bouton du milieu enfoncé (ou ZQSD) pour vous déplacer, clic droit enfoncé pour pivoter, molette pour zoomer. Essayez !");
			info.target = hud->camera_panel;
			info.next = tr ("Suivant");
		}
		else if (id == "resources")
		{
			info.title = tr ("Vos ressources");
			info.text = tr ("Voici vos ressources : énergie, métal, cristal, hydrogène, biomasse et colons. Elles se produisent en temps réel, même quand le jeu est fermé.");
			info.target = hud->top_bar;
			info.next = tr ("Suivant");
		}
		else if (id == "mine")
		{
			info.title = tr ("Première construction");
			build_step (info, "metal_mine",
				fmt (tr ("Construisons une foreuse à métal : choisissez la carte « %s » dans la barre de construction."), { short_name ("metal_mine") }),
				tr ("Posez la foreuse sur un gisement de métal : la case indiquée par la flèche. Les mines ne se construisent que sur leur gisement."));
		}
		else if (id == "crystal")
		{
			info.title = tr ("Deux chantiers à la fois");
			build_step (info, "crystal_mine",
				fmt (tr ("Bravo ! Les travaux prennent du temps et occupent un constructeur, mais vous en avez deux. Lancez tout de suite un extracteur de cristal : carte « %s »."), { short_name ("crystal_mine") }),
				tr ("Posez l'extracteur sur un gisement de cristal, indiqué par la flèche."));
		}
		else if (id == "energy")
		{
			info.title = tr ("L'énergie");
			build_step (info, "solar",
				fmt (tr ("Vos mines consomment de l'énergie : sans elle, elles tournent au ralenti. Construisez une centrale solaire (onglet « %s », carte « %s »)."), { category_name ("solar"), short_name ("solar") }),
				tr ("Posez la centrale solaire sur une case libre de votre territoire, par exemple celle indiquée."));
		}
		else if (id == "quests")
		{
			info.title = tr ("Les objectifs");
			info.text = tr ("Les objectifs guident votre progression. Dès que l'un est rempli (✔), appuyez sur « Récupérer » pour toucher sa récompense.");
			info.target = hud->quests;
			info.next = tr ("Suivant");
		}
		else if (id == "explore")
		{
			info.title = tr ("Explorer");
			auto button = hud->tile_panel->explore_button;
			if (hud->tile_panel->visible && button && !button->freed && button->is_visible_in_tree ())
			{
				info.text = tr ("Lancez l'exploration : un drone sonde part révéler la case et ce qu'elle cache (gisements, ruines…).");
				info.target = button;
			}
			else
			{
				info.text = tr ("Agrandissez votre territoire en explorant : sélectionnez la case sous les nuages indiquée par la flèche.") + " " + tap_text ();
				std::string key = explore_tile ();
				if (!key.empty ()) info.tiles = { key };
			}
		}
		else if (id == "colonists")
		{
			info.title = tr ("Les colons");
			info.text = fmt (tr ("Les mines emploient des colons, logés dans les habitats et nourris par la biomasse des serres. Si la main d'œuvre manque, construisez un habitat (onglet « %s »)."), { category_name ("habitat") });
			info.target = hud->top_bar->chip_box ("colons");
			info.next = tr ("Suivant");
		}
		else if (id == "building")
		{
			info.title = tr ("Gérer un bâtiment");
			info.text = tr ("Sélectionnez un bâtiment, par exemple le centre de commandement indiqué par la flèche : vous pourrez l'améliorer, régler sa puissance, le déplacer ou le démonter.");
			Array hq = Rules::buildings_of (G.colony (), "hq");
			if (!hq.empty ()) info.tiles = { Hex::key (hq[0] ("q").ii (), hq[0] ("r").ii ()) };
			info.next = tr ("Suivant");
		}
		else if (id == "menus")
		{
			info.title = tr ("La suite de l'aventure");
			info.text = tr ("Ici : la galaxie (missions, espionnage, conquêtes), les empires rivaux, la recherche, le chantier spatial et les rapports. Je vous présenterai chaque fenêtre à sa première ouverture. Bonne conquête, commandant !");
			info.target = hud->side;
			info.next = tr ("Commencer l'aventure");
			info.skip = false;
		}
		std::vector<std::string> steps;
		for (auto &s : STEPS)
			if (applies (s)) steps.push_back (s);
		int at = (int) (std::find (steps.begin (), steps.end (), id) - steps.begin ());
		info.progress = fmt (tr ("Étape %d / %d"), { at + 1, (int) steps.size () });
		return info;
	}

	Info tip_info (const std::string &id)
	{
		Info info;
		info.kind = "tip";
		info.id = id;
		info.next = tr ("Compris");
		info.progress = tr ("Conseil");
		if (id == "research")
		{
			info.title = tr ("Le laboratoire");
			info.text = tr ("Une seule recherche à la fois pour tout l'empire. Les onglets classent les technologies ; beaucoup débloquent des bâtiments et des vaisseaux. Chaque niveau de laboratoire accélère les recherches.");
		}
		else if (id == "shipyard")
		{
			info.title = tr ("Le chantier spatial");
			info.text = tr ("Les vaisseaux se construisent par lots, dans une file d'attente. Commencez par des sondes espion et des chasseurs : les avant-postes pirates les plus proches sont faibles.");
		}
		else if (id == "galaxy")
		{
			info.title = tr ("La galaxie");
			info.text = tr ("Glissez pour tourner, molette pour zoomer, double-clic pour centrer. Cliquez sur une planète pour voir sa fiche et y envoyer une mission : espionner, attaquer, coloniser, transporter. Espionnez toujours avant d'attaquer !");
		}
		else if (id == "empires")
		{
			info.title = tr ("Les empires rivaux");
			info.text = tr ("D'autres empires grandissent en même temps que vous. Suivez le classement, proposez des alliances et méfiez-vous des conquérants.");
		}
		else if (id == "reports")
		{
			info.title = tr ("Les rapports");
			info.text = tr ("Combats, espionnages et événements arrivent ici. Les combats se revoient en cinématique.");
		}
		else if (id == "energy")
		{
			info.title = tr ("La gestion de l'énergie");
			info.text = tr ("Réglez la puissance de chaque installation pour équilibrer production et consommation : une énergie insuffisante ralentit les mines.");
		}
		else if (id == "raid")
		{
			info.title = tr ("Alerte pirate !");
			info.text = tr ("Des pirates approchent de votre colonie. Construisez des tourelles de défense et un générateur de bouclier, et gardez des vaisseaux à quai : un raid repoussé rapporte des victoires aux objectifs.");
			info.target = hud->status;
		}
		return info;
	}

	// ------------------------------------------------------------ cases visées

	// meilleure case libre du territoire pour construire `type` (gisement le plus riche, sinon la plus centrale)
	static std::string best_tile (const std::string &type)
	{
		Var c = G.colony ();
		const Var &terrain = Defs::BUILDINGS (type.c_str ()) ("terrain");
		std::string best;
		double best_score = -INFINITY;
		for (auto &kv : c ("tiles").dct ().items)
		{
			const Var &t = kv.second;
			if (t ("s").i () != 2 || t ("b").i () >= 0 || !terrain.has (t ("t")) || !Rules::job_on_tile (c, t ("q").ii (), t ("r").ii ()).empty ())
				continue;
			double score = t.get ("rich", 1.0).f () * 10.0 - Hex::distance (V2i (t ("q").ii (), t ("r").ii ()), V2i (0, 0));
			if (score > best_score)
			{
				best_score = score;
				best = kv.first.s ();
			}
		}
		return best;
	}

	// case explorable la plus proche du centre, sans travaux en cours
	static std::string explore_tile ()
	{
		Var c = G.colony ();
		std::string best;
		int best_d = 1 << 30;
		for (auto &kv : c ("tiles").dct ().items)
		{
			const Var &t = kv.second;
			int q = t ("q").ii (), r = t ("r").ii ();
			if (!Rules::is_explorable (c, q, r) || !Rules::job_on_tile (c, q, r).empty ()) continue;
			int d = Hex::distance (V2i (q, r), V2i (0, 0));
			if (d < best_d)
			{
				best_d = d;
				best = kv.first.s ();
			}
		}
		return best;
	}

	// ------------------------------------------------------------ affichage

	void show (const Info &info)
	{
		if (info.empty ())
		{
			if (bubble->visible) hud->update_guide (*bubble, false);
			clear_targets ();
			sig = "";
			return;
		}
		std::string s = info.kind + "|" + info.id + "|" + info.title + "|" + info.text + "|" + info.next + "|" + (info.skip ? "1" : "0") + "|" + info.progress + "|" + I18n::language;
		if (s != sig)
		{
			sig = s;
			render (info);
			Sfx::ui ("open");
		}
		hud->update_guide (*bubble, true);
		highlight->target = info.target;
		set_markers (info.tiles);
	}

	void render (const Info &info)
	{
		clear (*content);
		float width = 372.0f;
		auto head = hbox (10);
		auto avatar = panel (Color (0.05f, 0.2f, 0.3f), CYAN, 6.0f, 22);
		avatar->add_child (icon (info.kind == "tip" ? "star" : "info", 30));
		head->add_child (avatar);
		auto titles = vbox (0);
		titles->size_h = SIZE_EXPAND_FILL;
		titles->add_child (label (tr ("ARIA · IA de bord") + "   ·   " + info.progress, 12, CYAN, true));
		titles->add_child (title (info.title, 21, GOLD));
		head->add_child (titles);
		content->add_child (head);
		content->add_child (wrap (info.text, 15, TEXT, width));
		auto row = hbox (8);
		bool tip_kind = info.kind == "tip";
		if (info.skip)
		{
			auto skip = button (tip_kind ? tr ("Ne plus afficher les conseils") : tr ("Passer le didacticiel"), "ghost", 13);
			skip->on_pressed = [this, tip_kind] () { if (tip_kind) no_more_tips (); else skip_all (); };
			row->add_child (skip);
		}
		auto sp = spacer ();
		sp->size_h = SIZE_EXPAND_FILL;
		row->add_child (sp);
		if (!info.next.empty ())
		{
			auto next = button (info.next, "accent", 15);
			next->custom_min = Vec2 (130, 38);
			next->on_pressed = [this, tip_kind] () { if (tip_kind) tip_seen (); else next_step (); };
			row->add_child (next);
		}
		else row->add_child (label (tr ("À vous de jouer…"), 13, DIM));
		content->add_child (row);
	}

	void set_markers (const std::vector<std::string> &tiles)
	{
		std::string s;
		for (auto &k : tiles) s += k + ";";
		if (s == marker_sig) return;
		marker_sig = s;
		for (auto &m : markers) m->queue_free ();
		markers.clear ();
		BaseView *base = hud->main->base_view.get ();
		if (!base) return;
		for (auto &key : tiles)
		{
			if (!base->colony ("tiles").has (key.c_str ())) continue;
			NodeRef m = make_marker ((float) Defs::HEX_SIZE * 0.8f);
			base->root->add_child (m);
			m->position = base->top_position (key) + Vec3 (0.0f, 0.12f, 0.0f);
			markers.push_back (m);
		}
	}

	void clear_targets ()
	{
		highlight->target.reset ();
		set_markers ({});
	}
};

std::shared_ptr<TutorialGuide> make_tutorial (HudImpl *hud)
{
	auto g = mk<Guide> ();
	g->hud = hud;
	g->ready ();
	return g;
}
