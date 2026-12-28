// windows_b.cpp -- rapports, menu, bienvenue, outils de test, énergie, empires, crédits
// (portés de reports_window.gd, menu_window.gd, welcome_window.gd, debug_window.gd, energy_window.gd,
// empires_window.gd, credits_window.gd).
#include "app/app.h"
#include "audio/sfx.h"
#include "core/game.h"
#include "core/rivals.h"
#include "core/rules.h"
#include "core/save_io.h"
#include "ui/tutorial.h"
#include "ui/windows.h"

using namespace UI;

static std::shared_ptr<ScrollContainer> scroll_box ()
{
	auto s = mk<ScrollContainer> ();
	s->horizontal_enabled = false;
	return s;
}

static Color empire_color (const Var &e) { return Color (e ("color").at (0).f (), e ("color").at (1).f (), e ("color").at (2).f ()); }

// ================================================================ Rapports

struct ReportsWindow : GameWindow
{
	std::shared_ptr<VBoxContainer> list, detail;
	long selected = -1;
	std::string sig;

	ReportsWindow () : GameWindow (tr ("Rapports"), Vec2 (1120, 720))
	{
		auto top = hbox (8);
		auto info = label (fmt (tr ("Les %d derniers rapports sont conservés."), { Defs::MAX_REPORTS }), 14, DIM);
		info->size_h = SIZE_EXPAND_FILL;
		top->add_child (info);
		auto all_read = button (tr ("Tout marquer comme lu"), "ghost", 14);
		all_read->on_pressed = [this] () {
			G.mark_reports_read ();
			refresh ();
		};
		top->add_child (all_read);
		body->add_child (top);
		auto h = hbox (12);
		h->size_v = SIZE_EXPAND_FILL;
		body->add_child (h);
		auto ls = scroll_box ();
		ls->custom_min = Vec2 (430, 590);
		h->add_child (ls);
		list = vbox (4);
		list->size_h = SIZE_EXPAND_FILL;
		ls->add_child (list);
		auto dp = panel (BG2, BORDER, 14.0f, 10);
		dp->size_h = SIZE_EXPAND_FILL;
		dp->custom_min.y = 590;
		h->add_child (dp);
		auto ds = scroll_box ();
		dp->add_child (ds);
		detail = vbox (4);
		detail->size_h = SIZE_EXPAND_FILL;
		ds->add_child (detail);
	}

	Var find (long id)
	{
		for (auto &r : G.state ("reports").arr ())
			if (r ("id").i () == id) return r;
		return D ();
	}

	std::string signature ()
	{
		Var parts = A ({ selected });
		for (auto &r : G.state ("reports").arr ()) parts.append (A ({ r ("id").i (), r ("read") }));
		return json_stringify (parts);
	}

	static bool leads (const std::string &text, std::initializer_list<std::string> models)
	{
		for (auto &m : models)
		{
			std::string lead = m.substr (0, m.find ('%'));
			if (!lead.empty () && starts_with (text, lead)) return true;
		}
		return false;
	}

	void refresh () override
	{
		Var reports = G.state ("reports");
		if (find (selected).empty () && reports.size () > 0)
		{
			selected = reports.at (0) ("id").i ();
			reports[0]["read"] = true;
		}
		sig = signature ();
		clear (*list);
		clear (*detail);
		if (reports.empty ())
		{
			list->add_child (label (tr ("Aucun rapport pour l'instant."), 15, DIM));
			detail->add_child (wrap (tr ("Les rapports de combat, d'espionnage, de raids et de colonisation apparaîtront ici."), 15, DIM, 560));
			return;
		}
		double now = G.now ();
		for (auto &r : reports.arr ())
		{
			long id = r ("id").i ();
			auto b = icon_button (r ("title").s (), kind_icon (r ("kind").s ()), id == selected ? "selected" : "normal", 14, 46);
			b->clip_text = true;
			b->custom_min.x = 410;
			b->tooltip = fmt (tr ("%s\nil y a %s"), { r ("title"), Fmt::dur (now - r ("time").f ()) });
			if (!r ("read").b ())
			{
				b->add_color ("font_color", GOLD);
				b->add_color ("font_hover_color", GOLD);
			}
			b->on_pressed = [this, id] () {
				selected = id;
				Var rr = find (id);
				if (!rr.empty ()) rr["read"] = true;
				refresh ();
			};
			list->add_child (b);
		}
		Var sel = find (selected);
		auto head = hbox (10);
		head->add_child (icon (kind_icon (sel ("kind").s ()), 30));
		auto t = title (sel ("title").s (), 21, kind_color (sel ("kind").s ()).lightened (0.2f));
		t->autowrap = true;
		t->custom_min.x = 540;
		head->add_child (t);
		detail->add_child (head);
		detail->add_child (label (fmt (tr ("Il y a %s"), { Fmt::dur (now - sel ("time").f ()) }), 13, DIM));
		if (sel.has ("battle"))
		{
			auto play = icon_button (tr ("Voir la cinématique du combat"), "rocket", "accent", 16, 46);
			Var battle = sel ("battle");
			play->on_pressed = [this, battle] () { hud->play_battle (battle); };
			detail->add_child (play);
		}
		detail->add_child (mk<Separator> ());
		for (auto &line : sel ("lines").arr ())
		{
			std::string text = line.s ();
			if (text.empty ())
			{
				detail->add_child (spacer (0, 8));
				continue;
			}
			Color col = TEXT;
			bool bold = false;
			if (starts_with (text, "VICTOIRE") || starts_with (text, "RAID REPOUSSÉ") || leads (text, { tr ("VICTOIRE ! Butin : %s"), tr ("RAID REPOUSSÉ ! Épaves récupérées : %s") }))
			{
				col = GREEN.lightened (0.35f);
				bold = true;
			}
			else if (starts_with (text, "DÉFAITE") || starts_with (text, "Les pirates ont pillé") || starts_with (text, "Bâtiment endommagé")
				|| leads (text, { tr ("DÉFAITE. Votre flotte a été détruite."), tr ("Les pirates ont pillé : %s"), tr ("Bâtiment endommagé : %s") }))
			{
				col = RED;
				bold = true;
			}
			else if (starts_with (text, "MATCH NUL") || leads (text, { tr ("MATCH NUL. Vos survivants rentrent à la base.") }))
			{
				col = GOLD;
				bold = true;
			}
			else if (ends_with (text, ":"))
			{
				col = ACCENT;
				bold = true;
			}
			auto l = wrap (text, 15, col, 560);
			if (bold) l->add_font ("font", font_bold);
			detail->add_child (l);
		}
	}

	void tick () override
	{
		if (signature () != sig) refresh ();
	}
};

std::shared_ptr<GameWindow> make_reports_window () { return mk<ReportsWindow> (); }

// ================================================================ Menu

struct MenuWindow : GameWindow
{
	std::shared_ptr<Button> raids, music, sounds, display, reset;
	int confirm = 0;

	static std::vector<std::string> help_lines ()
	{
		std::vector<std::string> lines = {
			tr ("Clic gauche : sélectionner une case ou placer un bâtiment"),
			tr ("Bouton du milieu enfoncé : déplacer la vue  ·  ZQSD / flèches aussi"),
			tr ("Clic droit enfoncé : pivoter et incliner la vue"),
			tr ("Molette : zoomer vers le curseur"),
			tr ("A / E : pivoter  ·  R / F : incliner  ·  Origine : recentrer"),
			tr ("Maj + clic : placer plusieurs bâtiments du même type"),
			tr ("Clic droit / Échap : annuler le placement ou la sélection"),
		};
		if (App::fullscreen_available ()) lines.push_back (tr ("F11 : plein écran / fenêtré"));
		if (G.dev_tools ()) lines.push_back (tr ("F12 : outils de test (avancer le temps, ressources…)"));
		return lines;
	}

	static std::shared_ptr<Button> half_button (HBoxContainer &row)
	{
		auto b = button ("", "normal", 16);
		b->custom_min.y = 44;
		b->size_h = SIZE_EXPAND_FILL;
		row.add_child (b);
		return b;
	}

	MenuWindow () : GameWindow (tr ("Menu"), Vec2 (620, 0))
	{
		auto resume = icon_button (tr ("Reprendre"), "rocket", "accent", 18, 50);
		resume->on_pressed = [this] () { close_window (); };
		body->add_child (resume);
		auto save = icon_button (tr ("Sauvegarder"), "report", "normal", 16, 44);
		save->on_pressed = [] () {
			G.save ();
			G.notify.emit (tr ("Partie sauvegardée."), "info");
		};
		body->add_child (save);
		raids = icon_button ("", "attack", "normal", 16, 44);
		raids->tooltip = tr ("Attaques pirates périodiques sur vos colonies (dès QG niveau 3).");
		raids->on_pressed = [this] () {
			G.set_raids (!G.state ("settings").get ("raids", true).b ());
			update_texts ();
		};
		body->add_child (raids);
		auto audio_row = hbox (8);
		music = half_button (*audio_row);
		music->on_pressed = [this] () { on_audio ("music"); };
		sounds = half_button (*audio_row);
		sounds->on_pressed = [this] () { on_audio ("sounds"); };
		body->add_child (audio_row);
		auto lang_row = hbox (6);
		auto lang_label = label (tr ("Langue"), 16, TEXT, true);
		lang_label->custom_min.x = 110;
		lang_row->add_child (lang_label);
		for (auto &code : I18n::available ())
		{
			auto b = button (I18n::display_name (code), code == I18n::language ? "selected" : "normal", 15);
			b->custom_min.y = 40;
			b->size_h = SIZE_EXPAND_FILL;
			b->on_pressed = [code] () {
				if (code == I18n::language) return;
				I18n::set_language (code);
				G.save ();
				App::request_reload ();
			};
			lang_row->add_child (b);
		}
		body->add_child (lang_row);
		auto guide = icon_button (tr ("Revoir le didacticiel"), "info", "normal", 16, 44);
		guide->on_pressed = [this] () {
			close_window ();
			hud->tutorial->restart ();
		};
		body->add_child (guide);
		auto extra_row = hbox (8);
		if (App::fullscreen_available ())
		{
			display = half_button (*extra_row);
			display->on_pressed = [this] () {
				App::toggle_fullscreen ();
				update_texts ();
			};
		}
		auto credits = icon_button (tr ("Crédits"), "star", "normal", 16, 44);
		credits->size_h = SIZE_EXPAND_FILL;
		credits->on_pressed = [this] () {
			close_window ();
			hud->open_window ("credits");
		};
		extra_row->add_child (credits);
		body->add_child (extra_row);
		reset = icon_button ("", "warning", "danger", 16, 44);
		reset->on_pressed = [this] () {
			confirm++;
			if (confirm >= 3)
			{
				confirm = 0;
				close_window ();
				G.reset_game ();
				G.notify.emit (tr ("Nouvelle partie commencée."), "colony");
				return;
			}
			update_texts ();
		};
		body->add_child (reset);
		auto quit = icon_button (tr ("Sauvegarder et quitter"), "demolish", "normal", 16, 44);
		quit->on_pressed = [] () {
			G.save ();
			App::request_quit ();
		};
		body->add_child (quit);
		body->add_child (mk<Separator> ());
		body->add_child (section (tr ("Contrôles"), "info"));
		for (auto &line : help_lines ()) body->add_child (label (line, 14, TEXT));
	}

	void on_audio (const std::string &key)
	{
		G.state["settings"][Var (key)] = !G.state ("settings").get (key, true).b ();
		Sfx::apply_settings ();
		update_texts ();
	}

	void refresh () override
	{
		confirm = 0;
		update_texts ();
	}

	void update_texts ()
	{
		const Var &st = G.state ("settings");
		raids->text = st.get ("raids", true).b () ? tr ("Raids pirates : activés") : tr ("Raids pirates : désactivés");
		music->text = st.get ("music", true).b () ? tr ("Musique : activée") : tr ("Musique : coupée");
		sounds->text = st.get ("sounds", true).b () ? tr ("Sons : activés") : tr ("Sons : coupés");
		if (display) display->text = App::is_fullscreen () ? tr ("Affichage : plein écran") : tr ("Affichage : fenêtré");
		if (confirm == 0) reset->text = tr ("Nouvelle partie…");
		else if (confirm == 1) reset->text = tr ("Effacer la partie en cours ? (cliquer pour confirmer)");
		else reset->text = tr ("Dernière confirmation : TOUT effacer");
	}
};

std::shared_ptr<GameWindow> make_menu_window () { return mk<MenuWindow> (); }

// ================================================================ Bienvenue

struct WelcomeWindow : GameWindow
{
	static constexpr int MAX_EVENTS = 10;
	Var summary = D ();
	WelcomeWindow () : GameWindow (tr ("Bon retour, Commandant !"), Vec2 (760, 0)) {}

	void refresh () override
	{
		clear (*body);
		body->add_child (label (fmt (tr ("Absence : %s. Vos colonies ont continué de tourner."), { Fmt::dur (summary.get ("away", 0.0).f ()) }), 17, GOLD, true));
		for (auto &g : summary ("gains").arr ())
		{
			auto p = panel (BG2, BORDER, 8.0f, 10);
			auto h = hbox (14);
			p->add_child (h);
			auto n = label (g ("name").s (), 16, TEXT, true);
			n->custom_min.x = 170;
			n->clip_text = true;
			h->add_child (n);
			for (auto &res : Defs::RES.arr ())
			{
				double amount = g ("delta").get (res, 0.0).f ();
				auto item = hbox (4);
				item->custom_min.x = 118;
				item->add_child (icon (res.s (), 20));
				Color col = amount >= 0.5 ? GREEN.lightened (0.35f) : amount <= -0.5 ? RED : DIM;
				item->add_child (label (std::string (amount >= 0.0 ? "+" : "") + Fmt::num (amount), 15, col, true));
				h->add_child (item);
			}
			body->add_child (p);
		}
		const Var &events = summary ("log");
		body->add_child (section (fmt (tr ("Événements pendant votre absence (%d)"), { events.size () }), "report"));
		if (events.empty ()) body->add_child (label (tr ("Rien de notable ne s'est produit."), 14, DIM));
		for (int i = 0; i < std::min (MAX_EVENTS, events.size ()); i++)
		{
			const Var &e = events.at (i);
			auto row = hbox (8);
			row->add_child (icon (kind_icon (e ("kind").s ()), 18));
			row->add_child (wrap (e ("text").s (), 14, kind_color (e ("kind").s ()).lightened (0.25f), 650));
			body->add_child (row);
		}
		if (events.size () > MAX_EVENTS) body->add_child (label (fmt (tr ("… et %d autres événements (voir les rapports)."), { events.size () - MAX_EVENTS }), 14, DIM));
		auto ok = button (tr ("Continuer"), "accent", 18);
		ok->custom_min.y = 48;
		ok->on_pressed = [this] () { close_window (); };
		body->add_child (ok);
	}
};

std::shared_ptr<GameWindow> make_welcome_window () { return mk<WelcomeWindow> (); }
void welcome_set_summary (GameWindow *w, const Var &summary)
{
	if (auto ww = dynamic_cast<WelcomeWindow *> (w)) ww->summary = summary;
}

// ================================================================ Outils de test

struct DebugWindow : GameWindow
{
	std::shared_ptr<Label> info;
	DebugWindow () : GameWindow (tr ("Outils de test (F12)"), Vec2 (560, 0))
	{
		body->add_child (section (tr ("Simuler une absence"), "time"));
		body->add_child (wrap (tr ("Avance l'horloge du jeu puis affiche le résumé de retour, comme au lancement."), 14, DIM, 500));
		auto row = hbox (6);
		std::vector<std::pair<std::string, double>> skips = { { tr ("+10 min"), 600.0 }, { tr ("+1 h"), 3600.0 }, { tr ("+8 h"), 28800.0 }, { tr ("+24 h"), 86400.0 } };
		for (auto &e : skips)
		{
			auto b = button (e.first, "normal", 15);
			b->custom_min = Vec2 (118, 42);
			double s = e.second;
			b->on_pressed = [s] () { G.debug_skip (s); };
			row->add_child (b);
		}
		body->add_child (row);
		body->add_child (mk<Separator> ());
		struct E { std::string text, ic; std::function<void ()> f; };
		for (E e : { E { tr ("Ressources : +50k métal/cristal, +20k hydrogène/biomasse"), "metal", [] () { G.debug_resources (); } },
			E { tr ("Terminer tous les travaux en cours"), "hammer", [] () { G.debug_finish_all (); } },
			E { tr ("Raid pirate dans 15 s"), "attack", [] () { G.debug_raid_soon (); } } })
		{
			auto b = icon_button (e.text, e.ic, "normal", 15, 44);
			b->on_pressed = e.f;
			body->add_child (b);
		}
		auto doom = icon_button (tr ("Attaque funeste (Étoile de la mort et super-laser)"), "star", "danger", 15, 44);
		doom->tooltip = tr ("Cinématique d'essai sur l'avant-poste pirate le plus proche : la partie n'est pas modifiée.");
		doom->on_pressed = [this] () {
			close_window ();
			hud->play_battle (G.debug_doom_battle ());
		};
		body->add_child (doom);
		body->add_child (mk<Separator> ());
		info = label ("", 13, DIM);
		body->add_child (info);
	}
	void refresh () override { tick (); }
	void tick () override
	{
		info->text = fmt (tr ("Graine %d  ·  horloge avancée de %s  ·  %s"), { G.state ("seed").i (), Fmt::dur (G.state ("clock_offset").f ()), SaveIO::path });
	}
};

std::shared_ptr<GameWindow> make_debug_window () { return mk<DebugWindow> (); }

// ================================================================ Énergie

struct EnergyWindow : GameWindow
{
	std::shared_ptr<VBoxContainer> summary_box, list;
	std::string sig;
	struct Row { std::shared_ptr<HSlider> slider; std::shared_ptr<Label> pct, effect; };
	std::map<long, Row> rows;

	EnergyWindow () : GameWindow (tr ("Gestion de l'énergie"), Vec2 (860, 660))
	{
		summary_box = vbox (4);
		body->add_child (summary_box);
		auto presets = hbox (8);
		presets->add_child (label (tr ("Toutes les installations :"), 14, DIM));
		for (int p : { 100, 50, 0 })
		{
			auto b = button (fmt ("%d %%", { p }), "ghost", 13);
			b->custom_min = Vec2 (70, 30);
			b->on_pressed = [this, p] () {
				for (auto &bb : adjustable (G.colony ())) G.set_power (bb ("id").i (), p);
				refresh ();
			};
			presets->add_child (b);
		}
		body->add_child (presets);
		body->add_child (mk<Separator> ());
		auto scroll = scroll_box ();
		scroll->custom_min.y = 460;
		scroll->size_v = SIZE_EXPAND_FILL;
		body->add_child (scroll);
		list = vbox (6);
		list->size_h = SIZE_EXPAND_FILL;
		scroll->add_child (list);
	}

	static Array adjustable (const Var &c)
	{
		Array out;
		for (auto &type : Defs::BUILDING_ORDER.arr ())
		{
			const Var &d = Defs::BUILDINGS (type);
			if (!(d.has ("prod") || d.has ("consume") || d.has ("energy") || d.has ("energy_flat") || d.has ("colons") || d.has ("workers"))) continue;
			for (auto &b : Rules::buildings_of (c, type.s ()))
				if (b ("level").i () > 0) out.push_back (b);
		}
		return out;
	}

	std::string signature ()
	{
		Var c = G.colony ();
		Var parts = A ({ c ("id").i (), (long) (Thumbnails::get ("b:hq") != 0) });
		for (auto &b : adjustable (c)) parts.append (A ({ b ("id").i (), b ("level").i (), b.get ("damaged", false) }));
		return json_stringify (parts);
	}

	void refresh () override
	{
		sig = signature ();
		clear (*list);
		rows.clear ();
		for (auto &b : adjustable (G.colony ())) list->add_child (row (b));
		if (rows.empty ()) list->add_child (label (tr ("Aucune installation réglable pour l'instant."), 15, DIM));
		tick ();
	}

	CtrlRef row (const Var &b)
	{
		const Var &d = Defs::BUILDINGS (b ("type"));
		long bid = b ("id").i ();
		auto p = panel (BG2, BORDER, 8.0f, 10);
		auto h = hbox (10);
		p->add_child (h);
		auto trc = mk<TextureRect> ();
		trc->custom_min = Vec2 (44, 44);
		trc->expand = true;
		trc->stretch = 1;
		trc->gl_tex = Thumbnails::get ("b:" + b ("type").s ());
		h->add_child (trc);
		auto info = vbox (0);
		info->custom_min.x = 250;
		info->add_child (label (fmt (tr ("%s  niv. %d"), { tr (d ("name")), b ("level").i () }), 15, TEXT, true));
		auto effect = label ("", 13, DIM);
		info->add_child (effect);
		h->add_child (info);
		auto slider = mk<HSlider> ();
		slider->min_value = 0;
		slider->max_value = 100;
		slider->step = 10;
		slider->value = (float) b.get ("power", 100).i ();
		slider->size_h = SIZE_EXPAND_FILL;
		slider->size_v = SIZE_SHRINK_CENTER;
		h->add_child (slider);
		auto pct = label ("", 15, GOLD, true);
		pct->custom_min.x = 56;
		h->add_child (pct);
		slider->on_value_changed = [this, bid] (float v) {
			Sfx::ui ("tick");
			G.set_power (bid, (long) v);
			tick ();
		};
		rows[bid] = { slider, pct, effect };
		return p;
	}

	void tick () override
	{
		if (signature () != sig)
		{
			refresh ();
			return;
		}
		Var c = G.colony ();
		Var r = G.rates ();
		clear (*summary_box);
		long eff = std::lround (r ("energy_factor").f () * 100.0);
		auto head = hbox (10);
		head->add_child (icon ("energy", 26));
		head->add_child (label (fmt (tr ("Produite %s  ·  Consommée %s"), { Fmt::num (r ("energy_prod").f ()), Fmt::num (r ("energy_use").f ()) }), 17, TEXT, true));
		head->add_child (label (fmt (tr ("Efficacité %d %%"), { eff }), 17, eff >= 100 ? GREEN.lightened (0.3f) : RED, true));
		summary_box->add_child (head);
		summary_box->add_child (label (fmt (tr ("Colons : %s employés / %s logés  ·  main d'œuvre %d %%"), { Fmt::num (r ("workers").f ()), Fmt::num (r ("colons").f ()), std::lround (r ("worker_factor").f () * 100.0) }), 14, DIM));
		long sats = c ("ships").get ("solar_satellite", 0).i ();
		if (sats > 0) summary_box->add_child (label (fmt (tr ("Satellites solaires en orbite : %d  ·  +%s énergie"), { sats, Fmt::num (Rules::satellite_energy (G.state, c)) }), 14, CYAN));
		summary_box->add_child (wrap (tr ("En cas de déficit, toutes les installations tournent au prorata de l'énergie disponible. Réduisez les installations secondaires pour garder les prioritaires à 100 %."), 13, DIM, 800));
		double bonus = 1.0 + 0.05 * Rules::research_level (G.state, "energy_tech");
		for (auto &b : adjustable (c))
		{
			long bid = b ("id").i ();
			if (!rows.count (bid)) continue;
			Row &row = rows[bid];
			const Var &d = Defs::BUILDINGS (b ("type"));
			double pw = b.get ("power", 100).f () / 100.0;
			double e = Rules::energy_at (d, b ("level").i ()) * pw;
			std::vector<std::string> parts;
			if (e > 0.0) parts.push_back (fmt (tr ("+%s énergie"), { Fmt::num (e * bonus) }));
			else if (e < 0.0) parts.push_back (fmt (tr ("−%s énergie"), { Fmt::num (-e) }));
			if (d.has ("workers")) parts.push_back (fmt (tr ("%s colons requis"), { Fmt::num (Rules::workers_at (d, b ("level").i ()) * pw) }));
			row.effect->text = join (parts, "  ·  ");
			row.pct->text = fmt ("%d %%", { b.get ("power", 100).i () });
		}
	}
};

std::shared_ptr<GameWindow> make_energy_window () { return mk<EnergyWindow> (); }

// ================================================================ Empires

struct EmpiresWindow : GameWindow
{
	std::shared_ptr<VBoxContainer> ranking, cards, news;
	std::string sig;

	EmpiresWindow () : GameWindow (tr ("Empires de la galaxie"), Vec2 (1260, 760))
	{
		auto h = hbox (14);
		h->size_v = SIZE_EXPAND_FILL;
		body->add_child (h);
		auto left = vbox (8);
		left->custom_min.x = 330;
		h->add_child (left);
		left->add_child (section (tr ("Classement"), "star"));
		ranking = vbox (4);
		left->add_child (ranking);
		left->add_child (mk<Separator> ());
		left->add_child (section (tr ("Actualité galactique"), "report"));
		auto ns = scroll_box ();
		ns->custom_min.y = 300;
		ns->size_v = SIZE_EXPAND_FILL;
		left->add_child (ns);
		news = vbox (6);
		news->size_h = SIZE_EXPAND_FILL;
		ns->add_child (news);
		auto scroll = scroll_box ();
		scroll->custom_min = Vec2 (860, 660);
		h->add_child (scroll);
		cards = vbox (10);
		cards->size_h = SIZE_EXPAND_FILL;
		scroll->add_child (cards);
	}

	std::string signature ()
	{
		Var &s = G.state;
		Var parts = A ({ s ("news").size (), (long) Rules::player_power (s) });
		if (!s ("news").empty ()) parts.append (s ("news").at (0) ("time"));
		for (auto &e : s ("empires").arr ())
			parts.append (A ({ e ("id").i (), e ("planets").size (), (long) e ("relation").f (), e ("allied"), e ("grudge").i (), (long) Rivals::power (e), e ("alliance_cd").f () > G.now () }));
		return json_stringify (parts);
	}

	void refresh () override
	{
		sig = signature ();
		clear (*ranking);
		clear (*cards);
		clear (*news);
		Var &s = G.state;
		double now = G.now ();
		int rank = 1;
		for (auto &row : Rivals::ranking (s).arr ())
		{
			auto h = hbox (8);
			auto num = label (fmt ("%d.", { rank }), 15, DIM, true);
			num->custom_min.x = 26;
			h->add_child (num);
			Color col = GREEN.lightened (0.3f);
			if (row ("empire_id").i () >= 0) col = empire_color (Rivals::by_id (s, row ("empire_id").i ()));
			auto n = label (row ("name").s (), 15, col, true);
			n->size_h = SIZE_EXPAND_FILL;
			n->clip_text = true;
			h->add_child (n);
			h->add_child (label (fmt (tr ("%d pl."), { row ("planets").i () }), 13, DIM));
			h->add_child (label (Fmt::num (row ("power").f ()), 15, TEXT, true));
			ranking->add_child (h);
			rank++;
		}
		for (auto &e : s ("empires").arr ()) cards->add_child (card (e, now));
		if (s ("news").empty ()) news->add_child (label (tr ("Rien à signaler pour l'instant."), 14, DIM));
		for (auto &item : s ("news").arr ()) news->add_child (wrap (fmt (tr ("Il y a %s — %s"), { Fmt::dur (now - item ("time").f ()), item ("text") }), 13, TEXT, 300));
	}

	static std::string receptivity (const Var &e)
	{
		double score = Rivals::alliance_score (G.state, e);
		if (score >= Defs::ALLIANCE_THRESHOLD) return tr ("Ils semblent disposés à s'allier.");
		if (score >= Defs::ALLIANCE_THRESHOLD - 25.0) return tr ("Ils hésitent.");
		return tr ("Ils se méfient de vous.");
	}

	CtrlRef card (const Var &e, double now)
	{
		Color col = empire_color (e);
		const Var &d = Defs::PERSONALITIES (e ("personality"));
		auto p = panel (BG2, col, 12.0f, 12);
		auto v = vbox (5);
		p->add_child (v);
		auto head = hbox (10);
		auto t = title (tr (e ("name")), 21, col);
		t->size_h = SIZE_EXPAND_FILL;
		head->add_child (t);
		head->add_child (label (tr (d ("name")), 16, GOLD, true));
		v->add_child (head);
		v->add_child (wrap (tr (d ("desc")), 13, DIM, 800));
		Var home = Rules::planet_by_id (G.state, e ("planets").at (0).i ());
		v->add_child (label (fmt (tr ("Monde natal : %s  ·  %d planète(s)  ·  puissance %s"), { home.get ("name", "?"), e ("planets").size (), Fmt::num (Rivals::power (e)) }), 14, TEXT));
		long rel = (long) e ("relation").f ();
		std::string mood = tr ("Amical");
		Color rel_col = GREEN.lightened (0.3f);
		if (rel < -30) { mood = tr ("Hostile"); rel_col = RED; }
		else if (rel < 0) { mood = tr ("Méfiant"); rel_col = ACCENT; }
		else if (rel < 30) { mood = tr ("Neutre"); rel_col = GOLD; }
		auto rrow = hbox (8);
		rrow->add_child (label (tr ("Opinion envers vous :"), 14, DIM));
		auto bar = progress (10.0f, rel_col);
		bar->custom_min.x = 220;
		bar->size_v = SIZE_SHRINK_CENTER;
		bar->value = (rel + 100) / 2.0f;
		rrow->add_child (bar);
		rrow->add_child (label (fmt ("%s (%s%d)", { mood, rel > 0 ? "+" : "", rel }), 14, rel_col, true));
		v->add_child (rrow);
		auto drow = hbox (10);
		long eid = e ("id").i ();
		if (e ("allied").b ())
		{
			drow->add_child (label (tr ("ALLIÉ"), 17, GREEN.lightened (0.3f), true));
			auto brk = button (tr ("Rompre l'alliance"), "danger", 14);
			brk->tooltip = tr ("Opinion −50 chez cet empire et −10 chez tous les défenseurs.");
			brk->on_pressed = [eid] () { G.break_alliance (eid); };
			drow->add_child (brk);
		}
		else
		{
			std::string err = Rivals::check_proposal (e, now);
			auto prop = button (tr ("Proposer une alliance"), "green", 14);
			prop->disabled = !err.empty ();
			prop->tooltip = !err.empty () ? err : tr ("Réponse selon leur politique, leur opinion de vous, votre puissance et votre style de jeu.");
			prop->on_pressed = [eid] () { G.propose_alliance (eid); };
			drow->add_child (prop);
			drow->add_child (label (!err.empty () ? err : receptivity (e), 14, DIM));
		}
		v->add_child (drow);
		if (e ("grudge").i () > 0) v->add_child (label (fmt (tr ("Vous les avez attaqués %d fois : ils ne l'oublient pas."), { e ("grudge").i () }), 13, RED));
		return p;
	}

	void tick () override
	{
		if (signature () != sig) refresh ();
	}
};

std::shared_ptr<GameWindow> make_empires_window () { return mk<EmpiresWindow> (); }

// ================================================================ Crédits

struct CreditsWindow : GameWindow
{
	std::shared_ptr<VBoxContainer> content;
	CreditsWindow () : GameWindow (tr ("Crédits"), Vec2 (720, 0))
	{
		auto scroll = scroll_box ();
		scroll->custom_min = Vec2 (700, 560);
		body->add_child (scroll);
		content = vbox (6);
		content->size_h = SIZE_EXPAND_FILL;
		scroll->add_child (content);
	}

	void line (const std::string &t, const std::string &details = "")
	{
		content->add_child (label (t, 15, TEXT, true));
		if (!details.empty ()) content->add_child (label (details, 13, DIM));
	}

	void text (const std::string &t, Color color, int size = 13)
	{
		auto l = label (t, size, color);
		l->autowrap = true;
		l->custom_min.x = 680;
		content->add_child (l);
	}

	void refresh () override
	{
		if (!content->children.empty ()) return;
		auto game_title = title ("NOVA COLONIES", 34, CYAN);
		game_title->h_align = ALIGN_CENTER;
		content->add_child (game_title);
		auto version = label (fmt (tr ("Version %s"), { "0.9.0" }), 14, DIM);
		version->h_align = ALIGN_CENTER;
		content->add_child (version);
		content->add_child (section (tr ("Moteur"), "info"));
		line ("Korin OS — C++, OpenGL ES 3 (GlKit, Mesa), UIKit, AudioKit");
		text ("Port natif du jeu, sans moteur de jeu. Composants tiers : FreeType (FreeType License), libpng et zlib (licences libpng et zlib), FastNoiseLite (MIT, Jordan Peck), Mesa (MIT).", TEXT, 12);
		struct A3 { const char *title, *author, *license; };
		struct Sec { const char *key; std::vector<A3> items; };
		std::vector<Sec> secs = {
			{ "models", { { "KayKit : Space Base Bits (+ Extra)", "Kay Lousberg — www.kaylousberg.com", "CC0 1.0" }, { "Spaceships — Corvettes, Frigates, Destroyers, Light Cruisers", "CraftPix.net", "craftpix.net/file-licenses" }, { "Spaceship Blocks Collection", "", "" } } },
			{ "sounds", { { "Sci-Fi Sounds", "Kenney — www.kenney.nl", "CC0 1.0" }, { "Interface Sounds", "Kenney — www.kenney.nl", "CC0 1.0" } } },
			{ "fonts", { { "Lilita One", "Juan Montoreano", "SIL Open Font License 1.1" }, { "Nunito", "The Nunito Project Authors", "SIL Open Font License 1.1" } } },
		};
		for (auto &sec : secs)
		{
			std::string key = sec.key;
			std::string heading = key == "models" ? tr ("Modèles 3D") : key == "fonts" ? tr ("Polices") : tr ("Sons");
			content->add_child (section (heading, "star"));
			for (auto &it : sec.items)
			{
				std::string author = it.author, lic = it.license, details = author;
				if (!lic.empty ()) details += (author.empty () ? "" : "  ·  ") + fmt (tr ("Licence : %s"), { lic });
				line (it.title, details);
			}
		}
		content->add_child (section (tr ("Musique"), "star"));
		line (tr ("Musiques d'ambiance composées pour le jeu"));
	}
};

std::shared_ptr<GameWindow> make_credits_window () { return mk<CreditsWindow> (); }
