// windows_a.cpp -- GameWindow (game_window.gd), laboratoire (research_window.gd), chantier spatial (shipyard_window.gd).
#include "audio/sfx.h"
#include "core/game.h"
#include "core/rules.h"
#include "ui/windows.h"

using namespace UI;

GameWindow::GameWindow (const std::string &title_text, Vec2 min_size)
{
	custom_min = min_size;
	add_style ("panel", sb (BG, BORDER_LIGHT, 16, 2, 18));
	mouse_filter = MOUSE_FILTER_STOP;
	auto v = vbox (10);
	add_child (v);
	auto head = hbox (8);
	title_label = title (title_text, 26);
	title_label->size_h = SIZE_EXPAND_FILL;
	head->add_child (title_label);
	auto close = button ("✕", "ghost", 18);
	close->custom_min = Vec2 (42, 40);
	close->on_pressed = [this] () { close_window (); };
	head->add_child (close);
	v->add_child (head);
	v->add_child (mk<Separator> ());
	body = vbox (8);
	body->size_v = SIZE_EXPAND_FILL;
	v->add_child (body);
	visible = false;
}

void GameWindow::open ()
{
	visible = true;
	Sfx::ui ("open");
	refresh ();
	set_anchors_and_offsets_preset (PRESET_CENTER);
}

void GameWindow::close_window ()
{
	if (visible)
	{
		visible = false;
		Sfx::ui ("close");
		if (on_closed) on_closed ();
	}
}

static std::shared_ptr<ScrollContainer> scroll_box ()
{
	auto s = mk<ScrollContainer> ();
	s->horizontal_enabled = false;
	return s;
}

// ================================================================ Laboratoire

struct ResearchWindow : GameWindow
{
	std::shared_ptr<VBoxContainer> current, list;
	std::shared_ptr<HBoxContainer> tabs;
	int tab = 0;
	std::shared_ptr<ProgressBar> bar;
	std::shared_ptr<Label> time_label;
	std::string sig;

	ResearchWindow () : GameWindow (tr ("Laboratoire de recherche"), Vec2 (1210, 760))
	{
		current = vbox (6);
		body->add_child (current);
		body->add_child (mk<Separator> ());
		tabs = hbox (8);
		body->add_child (tabs);
		auto scroll = scroll_box ();
		scroll->custom_min.y = 540;
		scroll->size_v = SIZE_EXPAND_FILL;
		body->add_child (scroll);
		list = vbox (8);
		list->size_h = SIZE_EXPAND_FILL;
		scroll->add_child (list);
	}

	std::string signature ()
	{
		Var &s = G.state;
		Var c = G.colony ();
		Var parts = A ({ c ("id").i (), json_stringify (s ("research")), s ("research_job").get ("id", ""), Rules::research_lab_level (s) });
		for (auto &id : Defs::RESEARCH_ORDER.arr ()) parts.append (Rules::can_afford (c, Rules::research_cost (id.s (), Rules::research_level (s, id.s ()) + 1)));
		return json_stringify (parts);
	}

	void refresh () override
	{
		sig = signature ();
		Var &s = G.state;
		Var c = G.colony ();
		clear (*current);
		clear (*tabs);
		clear (*list);
		bar = nullptr;
		time_label = nullptr;
		long lab = Rules::research_lab_level (s);
		const Var &job = s ("research_job");
		if (!job.empty ())
		{
			auto h = hbox (10);
			h->add_child (icon ("research", 30));
			auto name_label = label (fmt (tr ("En cours : %s — niveau %d"), { tr (Defs::RESEARCH (job ("id")) ("name")), job ("level").i () }), 18, TEXT, true);
			name_label->size_h = SIZE_EXPAND_FILL;
			h->add_child (name_label);
			time_label = label ("", 18, GOLD, true);
			h->add_child (time_label);
			auto cancel = button (tr ("Annuler (remboursé)"), "danger", 14);
			cancel->on_pressed = [] () { G.cancel_research (); };
			h->add_child (cancel);
			current->add_child (h);
			bar = progress (12.0f, PURPLE);
			current->add_child (bar);
		}
		else if (lab < 1) current->add_child (label (tr ("Construisez un laboratoire (QG niveau 2) pour lancer des recherches."), 17, GOLD, true));
		else current->add_child (label (tr ("Aucune recherche en cours. Une seule recherche à la fois, partagée par toutes les colonies."), 16, DIM));
		if (lab > 0)
		{
			bool network = Rules::research_level (s, "research_network") > 0;
			current->add_child (label (fmt (tr ("%s : niveau %d, recherches %d %% plus rapides."), { network ? tr ("Laboratoires en réseau") : tr ("Meilleur laboratoire"), lab, 15 * lab }), 14, CYAN));
		}
		// onglets : recherches entamées / total, « • » sur l'onglet de la recherche en cours
		for (int i = 0; i < Defs::RESEARCH_CATEGORIES.size (); i++)
		{
			const Var &cat = Defs::RESEARCH_CATEGORIES.at (i);
			long done = 0;
			for (auto &id : cat ("items").arr ())
				if (Rules::research_level (s, id.s ()) > 0) done++;
			bool running = !job.empty () && cat ("items").has (job ("id"));
			auto t = icon_button (fmt ("%s  %d/%d%s", { tr (cat ("name")), done, cat ("items").size (), running ? "  •" : "" }), cat ("icon").s (), i == tab ? "selected" : "normal", 15, 42);
			t->size_h = SIZE_EXPAND_FILL;
			t->on_pressed = [this, i] () {
				tab = i;
				refresh ();
			};
			tabs->add_child (t);
		}
		auto grid = mk<GridContainer> ();
		grid->columns = 3;
		grid->add_const ("h_separation", 10);
		grid->add_const ("v_separation", 10);
		for (auto &id : Defs::RESEARCH_CATEGORIES.at (tab) ("items").arr ()) grid->add_child (card (id.s (), s, c));
		list->add_child (grid);
		tick ();
	}

	CtrlRef card (const std::string &id, const Var &s, const Var &c)
	{
		const Var &d = Defs::RESEARCH (id.c_str ());
		long lvl = Rules::research_level (s, id);
		long max_level = d ("max_level").i ();
		bool active = !s ("research_job").empty () && s ("research_job") ("id").sref () == id;
		bool unlocked = Rules::requirements_met (s, c, d ("requires"));
		Color border = active ? GOLD : (unlocked ? BORDER : Color (0.24f, 0.27f, 0.36f));
		auto p = panel (unlocked ? BG2 : Color (0.08f, 0.09f, 0.14f, 0.97f), border, 10.0f, 10);
		p->custom_min = Vec2 (378, 206);
		auto v = vbox (5);
		p->add_child (v);
		auto head = hbox (8);
		head->add_child (icon (unlocked ? "research" : "lock", 22));
		auto t = label (tr (d ("name")), 16, unlocked ? TEXT : DIM, true);
		t->size_h = SIZE_EXPAND_FILL;
		t->clip_text = true;
		t->tooltip = tr (d ("name"));
		head->add_child (t);
		head->add_child (label (fmt (tr ("Niv. %d / %d"), { lvl, max_level }), 14, lvl > 0 ? GOLD : DIM, true));
		v->add_child (head);
		v->add_child (wrap (tr (d ("effect")), 13, DIM, 350));
		if (!unlocked) v->add_child (req_lines (Rules::requirement_status (s, c, d ("requires")), true));
		CtrlRef filler = spacer ();
		filler->size_v = SIZE_EXPAND_FILL;
		v->add_child (filler);
		if (lvl >= max_level)
		{
			v->add_child (label (tr ("Niveau maximum atteint"), 15, GOLD, true));
			return p;
		}
		long next = lvl + 1;
		auto row = hbox (10);
		row->add_child (cost_row (Rules::research_cost (id, next), c, 14));
		row->add_child (info_row ("time", Fmt::dur (Rules::research_time (s, id, next)), 13, TEXT));
		v->add_child (row);
		auto b = button (active ? tr ("Recherche en cours…") : fmt (tr ("Rechercher le niveau %d"), { next }), "accent", 15);
		b->custom_min.y = 38;
		std::string err = G.check_research (id);
		if (!err.empty ())
		{
			b->disabled = true;
			if (!active) b->tooltip = err;
		}
		b->on_pressed = [id] () { G.research (id); };
		v->add_child (b);
		return p;
	}

	void tick () override
	{
		if (signature () != sig)
		{
			refresh ();
			return;
		}
		const Var &job = G.state ("research_job");
		if (!bar || job.empty ()) return;
		double now = G.now ();
		bar->value = (float) clampf ((now - job ("start").f ()) / maxf (0.001, job ("end").f () - job ("start").f ()) * 100.0, 0, 100);
		time_label->text = Fmt::dur (job ("end").f () - now);
	}
};

std::shared_ptr<GameWindow> make_research_window () { return mk<ResearchWindow> (); }

// ================================================================ Chantier spatial

static std::string drive_name (const std::string &drive)
{
	if (drive == "impulse") return tr ("impulsion");
	if (drive == "hyperspace") return tr ("hyperespace");
	return tr ("fusion");
}

struct ShipyardWindow : GameWindow
{
	std::shared_ptr<VBoxContainer> banner, rows, queue, fleet;
	std::map<std::string, long> counts;
	std::string sig, side_sig;
	std::shared_ptr<ProgressBar> queue_bar;
	std::shared_ptr<Label> queue_label;

	ShipyardWindow () : GameWindow (tr ("Chantier spatial"), Vec2 (1340, 770))
	{
		banner = vbox (4);
		body->add_child (banner);
		auto h = hbox (14);
		h->size_v = SIZE_EXPAND_FILL;
		body->add_child (h);
		auto scroll = scroll_box ();
		scroll->custom_min = Vec2 (930, 640);
		h->add_child (scroll);
		rows = vbox (8);
		rows->size_h = SIZE_EXPAND_FILL;
		scroll->add_child (rows);
		auto side = vbox (10);
		side->custom_min.x = 350;
		h->add_child (side);
		auto qp = panel (BG2, BORDER, 10.0f, 10);
		queue = vbox (6);
		qp->add_child (queue);
		side->add_child (qp);
		auto fp = panel (BG2, BORDER, 10.0f, 10);
		fleet = vbox (4);
		fp->add_child (fleet);
		side->add_child (fp);
		auto gb = icon_button (tr ("Carte galactique"), "galaxy", "normal", 15, 44);
		gb->on_pressed = [this] () { hud->open_window ("galaxy"); };
		side->add_child (gb);
	}

	std::string signature ()
	{
		Var &s = G.state;
		Var c = G.colony ();
		Var parts = A ({ c ("id").i (), Rules::level_of (c, "shipyard"), json_stringify (s ("research")), (long) (Thumbnails::get ("s:fighter") != 0) });
		for (auto &type : Defs::SHIP_ORDER.arr ()) parts.append (Rules::can_afford (c, Rules::ship_cost (type.s (), 1)));
		return json_stringify (parts);
	}

	std::string side_signature ()
	{
		Var c = G.colony ();
		Var parts = A ({ c ("id").i (), json_stringify (c ("ships")) });
		for (auto &item : c ("ship_queue").arr ()) parts.append (A ({ item ("id").i (), item ("remaining").i () }));
		return json_stringify (parts);
	}

	void refresh () override
	{
		sig = signature ();
		Var &s = G.state;
		Var c = G.colony ();
		clear (*banner);
		clear (*rows);
		long yard = Rules::level_of (c, "shipyard");
		if (yard < 1) banner->add_child (label (fmt (tr ("%s n'a pas de chantier spatial : construisez-en un (QG niveau 3) pour produire des vaisseaux."), { c ("name") }), 16, GOLD, true));
		else banner->add_child (label (fmt (tr ("%s  ·  chantier niveau %d : production %d %% plus rapide."), { c ("name"), yard, 20 * (yard - 1) }), 15, CYAN));
		for (auto &type : Defs::SHIP_ORDER.arr ()) rows->add_child (row (type.s (), s, c, yard));
		side_sig = "";
		tick ();
	}

	static std::string rapid_text (const Var &d)
	{
		std::vector<std::string> parts;
		for (auto &p : d ("rapid").dct ().items)
		{
			std::string k = p.first.s ();
			std::string target = k == "*" ? tr ("toutes les cibles") : k == "turret" ? tr ("les tourelles") : tr (Defs::SHIPS (k.c_str ()) ("name"));
			parts.push_back (fmt (tr ("×%s contre %s"), { Fmt::num (p.second.f ()), target }));
		}
		if (parts.empty ()) return "";
		return fmt (tr ("Tir rapide : %s"), { join (parts, ", ") });
	}

	CtrlRef row (const std::string &type, const Var &s, const Var &c, long yard)
	{
		const Var &d = Defs::SHIPS (type.c_str ());
		bool unlocked = yard >= 1 && Rules::requirements_met (s, c, d ("requires"));
		auto p = panel (unlocked ? BG2 : Color (0.08f, 0.09f, 0.14f, 0.97f), unlocked ? BORDER : Color (0.24f, 0.27f, 0.36f), 10.0f, 10);
		auto h = hbox (12);
		p->add_child (h);
		auto trc = mk<TextureRect> ();
		trc->custom_min = Vec2 (96, 96);
		trc->expand = true;
		trc->stretch = 1;
		trc->gl_tex = Thumbnails::get ("s:" + type);
		if (!unlocked) trc->self_modulate = Color (0.5f, 0.5f, 0.58f, 0.8f);
		h->add_child (trc);
		auto info = vbox (3);
		info->size_h = SIZE_EXPAND_FILL;
		auto head = hbox (8);
		head->add_child (label (tr (d ("name")), 18, unlocked ? TEXT : DIM, true));
		if (!unlocked) head->add_child (icon ("lock", 18));
		info->add_child (head);
		info->add_child (wrap (tr (d ("desc")), 13, DIM, 420));
		Var st = Rules::ship_stats (s, type);
		info->add_child (label (fmt (tr ("Attaque %s  ·  Bouclier %s  ·  Coque %s"), { Fmt::num (st ("atk").f ()), Fmt::num (st ("shield").f ()), Fmt::num (st ("hull").f ()) }), 13, TEXT));
		if (d ("speed").f () <= 0.0)
		{
			double e = d.get ("energy", 0.0).f () * (1.0 + 0.05 * Rules::research_level (s, "energy_tech"));
			info->add_child (label (fmt (tr ("Énergie +%s par satellite  ·  reste en orbite"), { Fmt::num (e) }), 13, TEXT));
		}
		else
			info->add_child (label (fmt (tr ("Vitesse %s (%s)  ·  Soute %s  ·  Carburant %s / 100 u"), {
				Fmt::num (Rules::ship_speed (s, type)), drive_name (d.get ("drive", "fusion").s ()), Fmt::num (d ("cargo").f ()), Fmt::num (d ("fuel").f ()) }), 13, TEXT));
		std::string rapid = rapid_text (d);
		if (!rapid.empty ()) info->add_child (wrap (rapid, 13, GOLD, 420));
		if (!unlocked) info->add_child (req_lines (Rules::requirement_status (s, c, d ("requires")), true));
		h->add_child (info);
		auto right = vbox (6);
		right->custom_min.x = 300;
		right->add_child (cost_row (Rules::ship_cost (type, 1), c, 14));
		right->add_child (info_row ("time", fmt (tr ("%s par vaisseau"), { Fmt::dur (Rules::ship_time (s, c, type)) }), 13, TEXT));
		if (unlocked)
		{
			auto ctl = hbox (6);
			auto sp = spin (999, (float) (counts.count (type) ? counts[type] : 1), 96);
			sp->min_value = 1;
			sp->set_value (std::max (1.0f, sp->value), false);
			sp->on_value_changed = [this, type] (float v) { counts[type] = (long) v; };
			ctl->add_child (sp);
			auto mx = button (tr ("Max"), "ghost", 13);
			mx->tooltip = tr ("Autant que les ressources le permettent");
			std::weak_ptr<SpinBox> wsp = sp;
			mx->on_pressed = [wsp, type] () {
				if (auto s2 = wsp.lock ()) s2->set_value ((float) std::clamp (G.max_ships_affordable (type), 1L, 999L));
			};
			ctl->add_child (mx);
			auto b = button (tr ("Construire"), "accent", 15);
			b->size_h = SIZE_EXPAND_FILL;
			b->on_pressed = [wsp, type] () {
				if (auto s2 = wsp.lock ()) G.build_ships (type, (long) s2->value);
			};
			ctl->add_child (b);
			right->add_child (ctl);
		}
		h->add_child (right);
		return p;
	}

	void rebuild_side ()
	{
		Var c = G.colony ();
		clear (*queue);
		clear (*fleet);
		queue_bar = nullptr;
		queue_label = nullptr;
		queue->add_child (section (tr ("File de production"), "hammer"));
		if (c ("ship_queue").empty ()) queue->add_child (label (tr ("Aucune production en cours."), 14, DIM));
		for (int i = 0; i < c ("ship_queue").size (); i++)
		{
			const Var &item = c ("ship_queue").at (i);
			auto h = hbox (6);
			auto l = label (fmt ("%s  ×%d", { tr (Defs::SHIPS (item ("type")) ("name")), item ("remaining").i () }), 15, i == 0 ? TEXT : DIM, i == 0);
			l->size_h = SIZE_EXPAND_FILL;
			h->add_child (l);
			if (item ("count").i () != item ("remaining").i ()) h->add_child (label (fmt (tr ("sur %d"), { item ("count").i () }), 13, DIM));
			queue->add_child (h);
			if (i == 0)
			{
				queue_bar = progress (10.0f, CYAN);
				queue->add_child (queue_bar);
				queue_label = label ("", 13, DIM);
				queue->add_child (queue_label);
			}
		}
		fleet->add_child (section (tr ("Flotte stationnée"), "rocket"));
		if (Rules::ships_total (c ("ships")) <= 0) fleet->add_child (label (fmt (tr ("Aucun vaisseau sur %s."), { c ("name") }), 14, DIM));
		for (auto &type : Defs::SHIP_ORDER.arr ())
		{
			long n = c ("ships").get (type, 0).i ();
			if (n <= 0) continue;
			auto row = hbox (6);
			auto name_label = label (tr (Defs::SHIPS (type) ("name")), 15, TEXT);
			name_label->size_h = SIZE_EXPAND_FILL;
			row->add_child (name_label);
			row->add_child (label (Fmt::num ((double) n), 15, GOLD, true));
			fleet->add_child (row);
		}
	}

	void tick () override
	{
		if (signature () != sig)
		{
			refresh ();
			return;
		}
		std::string ss = side_signature ();
		if (ss != side_sig)
		{
			side_sig = ss;
			rebuild_side ();
		}
		Var c = G.colony ();
		if (!queue_bar || c ("ship_queue").empty ()) return;
		double now = G.now ();
		const Var &item = c ("ship_queue").at (0);
		double left = item ("next_at").f () - now;
		queue_bar->value = (float) ((1.0 - clampf (left / maxf (0.001, item ("unit_time").f ()), 0, 1)) * 100.0);
		double total = maxf (0.0, left);
		for (int i = 0; i < c ("ship_queue").size (); i++)
		{
			const Var &it = c ("ship_queue").at (i);
			total += it ("unit_time").f () * (it ("remaining").i () - (i == 0 ? 1 : 0));
		}
		queue_label->text = fmt (tr ("Prochain : %s   ·   file terminée dans %s"), { Fmt::dur (left), Fmt::dur (total) });
	}
};

std::shared_ptr<GameWindow> make_shipyard_window () { return mk<ShipyardWindow> (); }
