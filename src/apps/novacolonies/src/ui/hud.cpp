// hud.cpp -- porté de scripts/ui/hud.gd et des panneaux du HUD (top_bar, status_panel, side_menu, quest_panel,
// toasts, world_overlay, build_bar, tile_panel, building_panel, thumbnails).
#include <algorithm>
#include "audio/sfx.h"
#include "core/game.h"
#include "core/rivals.h"
#include "core/rules.h"
#include "ui/battle_cinematic.h"
#include "ui/tutorial.h"
#include "ui/splash.h"
#include "ui/windows.h"
#include "view/base_effects.h"
#include "view/models.h"

HudImpl *g_hud = nullptr;
using namespace UI;

void place_at (Control &c, float x, float y, float w, float h)
{
	c.anchor[0] = c.anchor[1] = c.anchor[2] = c.anchor[3] = 0;
	Vec2 ms = c.get_combined_minimum_size ();
	if (w < 0) w = std::max (ms.x, c.size.x);
	if (h < 0) h = std::max (ms.y, c.size.y);
	c.offset[0] = x;
	c.offset[1] = y;
	c.offset[2] = x + w;
	c.offset[3] = y + h;
	c.pos = Vec2 (x, y);
	c.size = Vec2 (w, h);
}

static Color rate_color (bool good) { return good ? GREEN.lightened (0.35f) : RED; }

// ================================================================ TopBar

void TopBar::build ()
{
	add_style ("panel", sb (BG, BORDER, 14, 2, 8));
	auto h = hbox (6);
	add_child (h);
	bool first = true;
	for (const char *kind : { "energy", "metal", "crystal", "hydrogen", "biomass", "colons" })
	{
		if (!first) h->add_child (mk<Separator> (true));
		first = false;
		auto box = hbox (8);
		std::string k = kind;
		box->custom_min.x = (k == "energy" || k == "colons") ? 132.0f : 112.0f;
		box->mouse_filter = MOUSE_FILTER_STOP;
		box->add_child (icon (k, 30));
		auto v = mk<VBoxContainer> ();
		v->add_const ("separation", -3);
		v->mouse_filter = MOUSE_FILTER_IGNORE;
		auto amount = label ("0", 19, TEXT, true);
		amount->add_const ("outline_size", 4);
		auto rate = label ("", 12, DIM);
		v->add_child (amount);
		v->add_child (rate);
		box->add_child (v);
		chips[k] = { amount, rate, box };
		h->add_child (box);
	}
	chips["energy"].box->cursor = 1;
	chips["energy"].box->on_gui_input = [this] (const InputEvent &e) {
		if (e.type == InputEvent::MOUSE_BUTTON && e.pressed && e.button == MB_LEFT)
		{
			if (energy_pressed) energy_pressed ();
			chips["energy"].box->accept_event ();
		}
	};
	update ();
}

void TopBar::update ()
{
	Var c = G.colony ();
	if (c.empty ()) return;
	Var r = G.rates ();
	double cap = r ("cap").f ();
	for (auto &res : Defs::RES.arr ())
	{
		Chip &ch = chips[res.s ()];
		double amt = c ("resources").get (res, 0.0).f ();
		double net = r ("net") (res).f ();
		bool full = amt >= cap - 0.5;
		ch.amount->text = Fmt::num (amt);
		ch.amount->add_color ("font_color", full ? GOLD : TEXT);
		ch.rate->text = full && net > 0.0 ? tr ("PLEIN") : Fmt::rate (net);
		ch.rate->add_color ("font_color", full ? GOLD : rate_color (net >= 0.0));
		ch.box->tooltip = fmt (tr ("%s : %s / %s\nProduction : %s\nConsommation : %s"), { tr (Defs::RES_INFO (res) ("name")), Fmt::num (amt), Fmt::num (cap),
			Fmt::rate (r ("gross") (res).f ()), Fmt::rate (-r ("cons") (res).f ()) });
	}
	Chip &e = chips["energy"];
	double eprod = r ("energy_prod").f (), euse = r ("energy_use").f ();
	e.amount->text = Fmt::num (euse) + " / " + Fmt::num (eprod);
	e.amount->add_color ("font_color", euse > eprod + 0.01 ? RED : TEXT);
	long eff = std::lround (r ("energy_factor").f () * 100.0);
	e.rate->text = fmt (tr ("Efficacité %d %%"), { eff });
	e.rate->add_color ("font_color", rate_color (eff >= 100));
	e.box->tooltip = tr ("Énergie utilisée / produite.\nEn cas de déficit, les mines produisent moins.");
	Chip &p = chips["colons"];
	p.amount->text = Fmt::num (r ("workers").f ()) + " / " + Fmt::num (r ("colons").f ());
	long wf = std::lround (r ("worker_factor").f () * 100.0);
	if (r ("famine").b ())
	{
		p.rate->text = tr ("FAMINE !");
		p.rate->add_color ("font_color", RED);
	}
	else
	{
		p.rate->text = fmt (tr ("Main d'œuvre %d %%"), { wf });
		p.rate->add_color ("font_color", rate_color (wf >= 100));
	}
	p.box->tooltip = tr ("Colons employés / logés.\nConstruisez des habitats si la main d'œuvre manque.\nLes colons consomment de la biomasse.");
}

// ================================================================ StatusPanel

void StatusPanel::build ()
{
	add_const ("separation", 6);
	mouse_filter = MOUSE_FILTER_IGNORE;
	auto rp = panel (BG, BORDER, 10.0f);
	rp->custom_min.x = 440;
	rp->cursor = 1;
	rp->tooltip = tr ("Ouvrir le laboratoire");
	rp->on_gui_input = [this, rp] (const InputEvent &e) {
		if (e.type == InputEvent::MOUSE_BUTTON && e.pressed && e.button == MB_LEFT)
		{
			hud->open_window ("research");
			rp->accept_event ();
		}
	};
	auto v = vbox (5);
	v->mouse_filter = MOUSE_FILTER_IGNORE;
	rp->add_child (v);
	auto h = hbox (8);
	h->mouse_filter = MOUSE_FILTER_IGNORE;
	h->add_child (icon ("research", 22));
	research_label = label ("", 15, TEXT, true);
	research_label->size_h = SIZE_EXPAND_FILL;
	h->add_child (research_label);
	v->add_child (h);
	research_bar = progress (8.0f, CYAN);
	v->add_child (research_bar);
	add_child (rp);
	raid_panel = panel (Color (0.32f, 0.05f, 0.05f, 0.95f), RED, 8.0f);
	auto rh = hbox (8);
	rh->add_child (icon ("warning", 22));
	raid_label = label ("", 15, TEXT, true);
	rh->add_child (raid_label);
	raid_panel->add_child (rh);
	raid_panel->visible = false;
	add_child (raid_panel);
	work_label = label ("", 13, DIM);
	work_label->h_align = ALIGN_END;
	work_label->add_const ("outline_size", 4);
	add_child (work_label);
	update ();
}

void StatusPanel::update ()
{
	Var &s = G.state;
	double now = G.now ();
	if (s ("research_job").empty ())
	{
		research_label->text = tr ("RECHERCHE  —  aucune en cours");
		research_bar->value = 0;
	}
	else
	{
		const Var &j = s ("research_job");
		research_label->text = fmt (tr ("RECHERCHE  %s niv. %d  (%s)"), { tr (Defs::RESEARCH (j ("id")) ("name")), j ("level").i (), Fmt::dur (j ("end").f () - now) });
		research_bar->value = (float) clampf ((now - j ("start").f ()) / maxf (0.001, j ("end").f () - j ("start").f ()) * 100.0, 0.0, 100.0);
	}
	double raid_at = s ("raid") ("next_at").f ();
	double raid_in = raid_at - now;
	raid_panel->visible = raid_at > 0.0 && raid_in < Rules::raid_alert_seconds (s);
	if (raid_panel->visible)
	{
		Var target = Rules::colony_by_id (s, s ("raid") ("colony_id").i ());
		raid_label->text = fmt (tr ("Raid pirate sur %s dans %s !"), { target.get ("name", "?"), Fmt::dur (raid_in) });
	}
	// flotte d'empire en approche : prioritaire sur l'alerte de raid
	for (auto &f : s ("fleets").arr ())
	{
		if (f.get ("owner", -1).i () < 0 || f ("phase").sref () != "out") continue;
		Var emp = Rivals::by_id (s, f ("owner").i ());
		Var dest = Rules::planet_by_id (s, f ("target_planet").i ());
		raid_panel->visible = true;
		raid_label->text = fmt (tr ("Flotte de %s en approche de %s : %s !"), { tr (emp.get ("name", "?")), dest.get ("name", "?"), Fmt::dur (f ("arrive_at").f () - now) });
		break;
	}
	Var c = G.colony ();
	long mine = 0;
	for (auto &f : s ("fleets").arr ())
		if (f.get ("owner", -1).i () < 0) mine++;
	std::string saved = tr ("Sauvegarde auto");
	if (G.last_save_time >= 0) saved = fmt (tr ("Sauvegarde auto : il y a %s"), { Fmt::dur (mono_now () - G.last_save_time) });
	work_label->text = fmt (tr ("Constructeurs %d/%d   ·   Drones %d/%d   ·   Flottes en vol %d   ·   %s"), {
		Rules::busy_builders (c), Rules::builder_slots (s), Rules::busy_drones (c), Rules::drone_slots (c), mine, saved });
}

// ================================================================ SideMenu

void SideMenu::build ()
{
	add_const ("separation", 6);
	mouse_filter = MOUSE_FILTER_IGNORE;
	auto row = hbox (6);
	row->mouse_filter = MOUSE_FILTER_IGNORE;
	row->alignment = ALIGN_END;
	add_child (row);
	struct E { const char *id, *text, *ic; };
	for (E e : { E { "galaxy", "Galaxie", "galaxy" }, E { "empires", "Empires", "star" }, E { "research", "Recherche", "research" }, E { "shipyard", "Chantier", "rocket" },
		E { "reports", "Rapports", "report" }, E { "menu", "Menu", "menu" } })
	{
		auto b = button ("", "normal", 12);
		b->custom_min = Vec2 (86, 58);
		b->tooltip = tr (e.text);
		std::string id = e.id;
		b->on_pressed = [this, id] () { hud->open_window (id); };
		CtrlRef ic = icon (e.ic, 26);
		place_at (*ic, 30, 6, 26, 26);
		b->add_child (ic);
		auto l = label (tr (e.text), 12, TEXT, true);
		l->h_align = ALIGN_CENTER;
		place_at (*l, 0, 36, 86, 18);
		b->add_child (l);
		if (id == "reports")
		{
			badge = label ("", 12, Color (1, 1, 1), true);
			badge->h_align = ALIGN_CENTER;
			badge->add_style ("normal", sb (RED, RED, 9, 0, 2));
			badge->custom_min = Vec2 (22, 18);
			place_at (*badge, 60, 2);
			b->add_child (badge);
		}
		row->add_child (b);
	}
	auto crow = hbox (6);
	crow->alignment = ALIGN_END;
	crow->mouse_filter = MOUSE_FILTER_IGNORE;
	auto cl = label (tr ("Colonie :"), 14, DIM, true);
	cl->add_const ("outline_size", 4);
	crow->add_child (cl);
	colony_select = mk<OptionButton> ();
	colony_select->custom_min = Vec2 (230, 38);
	colony_select->tooltip = tr ("Changer de colonie");
	colony_select->add_font ("font", font_bold);
	style_button (*colony_select, "accent");
	colony_select->on_item_selected = [this] (int idx) { G.switch_colony (colony_select->ids[idx]); };
	crow->add_child (colony_select);
	add_child (crow);
	refresh_colonies ();
}

void SideMenu::refresh_colonies ()
{
	colony_select->items.clear ();
	colony_select->ids.clear ();
	colony_select->selected = -1;
	for (auto &c : G.state ("colonies").arr ())
	{
		colony_select->items.push_back (c ("name").s ());
		colony_select->ids.push_back (c ("id").ii ());
	}
	long cur = G.colony () ("id").i ();
	for (size_t i = 0; i < colony_select->ids.size (); i++)
		if (colony_select->ids[i] == cur) colony_select->select ((int) i);
}

void SideMenu::update ()
{
	long n = G.unread_reports ();
	badge->visible = n > 0;
	badge->text = std::to_string (n);
}

// ================================================================ QuestPanel

void QuestPanel::build ()
{
	add_style ("panel", sb (BG, BORDER, 12, 2, 10));
	custom_min.x = 320;
	auto v = vbox (6);
	add_child (v);
	auto head = hbox (6);
	head->add_child (icon ("star", 22));
	auto t = title (tr ("Objectifs"), 18);
	t->size_h = SIZE_EXPAND_FILL;
	head->add_child (t);
	toggle = button ("–", "ghost", 14);
	toggle->custom_min = Vec2 (32, 26);
	toggle->on_pressed = [this] () {
		list->visible = !list->visible;
		toggle->text = list->visible ? "–" : "+";
	};
	head->add_child (toggle);
	v->add_child (head);
	list = vbox (8);
	v->add_child (list);
	update ();
}

std::string QuestPanel::progress_text (const Var &q)
{
	auto p = G.quest_progress (q);
	const std::string &type = q ("cond") ("type").sref ();
	if (type == "rank") return fmt (tr ("Rang actuel : %d"), { p.first });
	if (type == "building" || type == "research") return fmt (tr ("Niveau %d / %d"), { std::min (p.first, p.second), p.second });
	return Fmt::num ((double) std::min (p.first, p.second)) + " / " + Fmt::num ((double) p.second);
}

void QuestPanel::update ()
{
	Array quests = G.active_quests (3);
	std::string s;
	for (auto &q : quests) s += q ("id").s () + (G.quest_done (q) ? "1" : "0") + progress_text (q);
	if (s == sig) return;
	sig = s;
	clear (*list);
	if (quests.empty ())
	{
		list->add_child (label (tr ("Tous les objectifs sont accomplis !"), 14, GOLD));
		return;
	}
	for (auto &q : quests)
	{
		bool done = G.quest_done (q);
		auto row = vbox (2);
		auto h = hbox (6);
		h->add_child (label (done ? "✔" : "•", 16, done ? GREEN.lightened (0.3f) : DIM, true));
		auto l = label (tr (q ("text")), 14, done ? GREEN.lightened (0.45f) : TEXT);
		l->autowrap = true;
		l->size_h = SIZE_EXPAND_FILL;
		l->custom_min.x = 170;
		h->add_child (l);
		if (done)
		{
			auto b = button (tr ("Récupérer"), "green", 13);
			std::string qid = q ("id").s ();
			b->on_pressed = [qid] () { G.claim_quest (qid); };
			h->add_child (b);
		}
		row->add_child (h);
		auto reward = hbox (4);
		reward->add_child (spacer (18));
		reward->add_child (cost_row (q ("reward"), Var (), 12));
		row->add_child (reward);
		// avancement affiché seulement s'il y a plusieurs étapes (ou pour le classement)
		if (!done && (G.quest_progress (q).second > 1 || q ("cond") ("type").sref () == "rank"))
		{
			auto pr = hbox (4);
			pr->add_child (spacer (18));
			pr->add_child (label (progress_text (q), 12, CYAN));
			row->add_child (pr);
		}
		list->add_child (row);
	}
}

// ================================================================ Toasts

void Toasts::push (const std::string &text, const std::string &kind)
{
	Color col = kind_color (kind);
	auto p = panel (BG2.with_alpha (0.95f), col, 8.0f, 10);
	p->mouse_filter = MOUSE_FILTER_IGNORE;
	auto h = hbox (8);
	h->mouse_filter = MOUSE_FILTER_IGNORE;
	h->add_child (icon (kind_icon (kind), 20));
	h->add_child (label (text, 15, TEXT));
	p->add_child (h);
	p->size_h = SIZE_SHRINK_CENTER;
	add_child (p);
	p->modulate.a = 0;
	std::weak_ptr<PanelContainer> wp = p;
	TweenRef tw = Tweens::create ();
	tw->method ([wp] (float v) { if (auto q = wp.lock ()) q->modulate.a = v; }, 0, 1, 0.2f);
	tw->interval (kind == "error" ? 4.5f : 3.5f);
	tw->method ([wp] (float v) { if (auto q = wp.lock ()) q->modulate.a = v; }, 1, 0, 0.5f);
	tw->callback ([wp] () { if (auto q = wp.lock ()) q->queue_free (); });
	while ((int) children.size () > MAX_TOASTS)
	{
		CtrlRef old = children[0];
		remove_child (old.get ());
		old->freed = true;
	}
}

// ================================================================ WorldOverlay

WorldOverlay::WorldOverlay ()
{
	mouse_filter = MOUSE_FILTER_IGNORE;
	bg = sb (Color (0.03f, 0.04f, 0.09f, 0.88f), Color (0.45f, 0.55f, 0.8f), 6, 1, 0);
	fill = sb (GOLD, GOLD, 5, 0, 0);
}

static Color job_color (const std::string &kind)
{
	if (kind == "explore") return GREEN.lightened (0.2f);
	if (kind == "demolish") return RED;
	if (kind == "repair") return CYAN;
	if (kind == "clear" || kind == "terraform") return Color (0.75f, 0.9f, 0.35f);
	return GOLD;
}

void WorldOverlay::bar (Vec2 center, float frac, const std::string &text, Color col)
{
	float w = 96, h = 12;
	Rect2 r (center - Vec2 (w * 0.5f, h * 0.5f), Vec2 (w, h));
	Canvas::style_box (*bg, r.grow (2));
	if (w * frac >= 10)
	{
		fill->bg = col;
		fill->border = col;
		Canvas::style_box (*fill, Rect2 (r.pos, Vec2 (w * frac, h)));
	}
	FontRef f = font_bold;
	float tw = Fonts::text_width (f, 14, text);
	Vec2 p (r.pos.x - 30 + (w + 60 - tw) / 2, r.pos.y - 5);
	Canvas::text (f, 14, p, text, Color (1, 1, 1), 5, Color (0, 0, 0, 0.85f));
}

void WorldOverlay::draw ()
{
	MainScene *m = hud->main;
	if (!m || !m->base_view) return;
	BaseView &bv = *m->base_view;
	if (bv.colony.empty ()) return;
	const Camera &cam = m->camera_rig.camera;
	const Var &c = bv.colony;
	double now = G.now ();
	auto project = [&] (Vec3 p, Vec2 &out) {
		Vec2 px;
		if (!cam.project (p, m->view_w, m->view_h, px)) return false;
		out = UI::to_ui (px);
		return true;
	};
	for (auto &j : c ("jobs").arr ())
	{
		std::string key = Hex::key (j ("q").ii (), j ("r").ii ());
		if (!bv.tiles.count (key)) continue;
		Vec3 p = bv.top_position (key) + Vec3 (0, 2.4f, 0);
		Vec2 sp;
		if (!project (p, sp)) continue;
		float frac = (float) clampf ((now - j ("start").f ()) / maxf (0.001, j ("end").f () - j ("start").f ()), 0, 1);
		bar (sp, frac, Fmt::dur (j ("end").f () - now), job_color (j ("kind").s ()));
	}
	if (c ("ship_queue").size () > 0)
	{
		Array yards = Rules::buildings_of (c, "shipyard");
		if (!yards.empty ())
		{
			const Var &y = yards[0];
			const Var &item = c ("ship_queue").at (0);
			Vec3 p = bv.top_position (Hex::key (y ("q").ii (), y ("r").ii ())) + Vec3 (0, 3.0f, 0);
			Vec2 sp;
			if (project (p, sp))
			{
				float frac = 1.0f - (float) clampf ((item ("next_at").f () - now) / maxf (0.001, item ("unit_time").f ()), 0, 1);
				bar (sp, frac, tr (Defs::SHIPS (item ("type")) ("name")) + fmt (" ×%d", { item ("remaining").i () }), CYAN);
			}
		}
	}
}

// ================================================================ BuildBar

void BuildBar::build ()
{
	add_style ("panel", sb (BG, BORDER_LIGHT, 16, 2, 10));
	auto v = vbox (8);
	add_child (v);
	auto tb = hbox (6);
	tb->alignment = ALIGN_CENTER;
	for (auto &cat : Defs::CATEGORIES.keys ())
	{
		std::string c = cat.s ();
		auto b = button (tr (Defs::CATEGORIES (cat) ("name")), "ghost", 14);
		b->custom_min = Vec2 (120, 30);
		b->on_pressed = [this, c] () { set_category (c); };
		tb->add_child (b);
		tabs[c] = b;
	}
	cards_box = hbox (8);
	cards_box->alignment = ALIGN_CENTER;
	v->add_child (tb);
	v->add_child (cards_box);
	set_category (category);
}

void BuildBar::set_category (const std::string &cat)
{
	category = cat;
	for (auto &t : tabs) style_button (*t.second, t.first == cat ? "selected" : "ghost");
	clear (*cards_box);
	cards.clear ();
	card_order.clear ();
	for (auto &type : Defs::CATEGORIES (cat.c_str ()) ("items").arr ()) cards_box->add_child (make_card (type.s ()));
	placing_shown = "?";
	update ();
}

CtrlRef BuildBar::make_card (const std::string &type)
{
	const Var &d = Defs::BUILDINGS (type.c_str ());
	auto b = mk<Button> ();
	b->custom_min = card_size;
	b->cursor = 1;
	style_button (*b, "normal");
	b->on_pressed = [this, type] () { on_card (type); };
	auto trc = mk<TextureRect> ();
	trc->expand = true;
	trc->stretch = 1;
	trc->mouse_filter = MOUSE_FILTER_IGNORE;
	place_at (*trc, card_size.x * 0.14f, 4, card_size.x * 0.72f, card_size.y - 46);
	trc->gl_tex = Thumbnails::get ("b:" + type);
	b->add_child (trc);
	auto name_label = label (tr (d ("short")), 14, TEXT, true);
	name_label->add_const ("outline_size", 5);
	name_label->h_align = ALIGN_CENTER;
	place_at (*name_label, 0, card_size.y - 42, card_size.x, 20);
	b->add_child (name_label);
	auto count = label ("", 11, DIM);
	count->h_align = ALIGN_CENTER;
	place_at (*count, 0, card_size.y - 22, card_size.x, 16);
	b->add_child (count);
	CtrlRef lock = icon ("lock", 22);
	place_at (*lock, card_size.x - 30, 6, 22, 22);
	b->add_child (lock);
	cards[type] = { b, trc, count, lock };
	card_order.push_back (type);
	return b;
}

void BuildBar::on_thumbs ()
{
	for (auto &c : cards) c.second.thumb->gl_tex = Thumbnails::get ("b:" + c.first);
}

void BuildBar::update ()
{
	Var c = G.colony ();
	Var &s = G.state;
	std::string placing = hud->main->placing;
	for (auto &type : card_order)
	{
		Card &e = cards[type];
		const Var &d = Defs::BUILDINGS (type.c_str ());
		Var reqs = Rules::requirement_status (s, c, d ("requires"));
		bool req_ok = Rules::requirements_met (s, c, d ("requires"));
		long n = (long) Rules::buildings_of (c, type).size ();
		long mx = Rules::max_count (c, type);
		Var cost = Rules::building_cost (type, 1);
		bool afford = Rules::can_afford (c, cost);
		e.lock->visible = !req_ok;
		if (!req_ok) e.count->text = tr ("Verrouillé");
		else if (mx >= 90) e.count->text = n > 1 ? fmt (tr ("%d construits"), { n }) : fmt (tr ("%d construit"), { n });
		else e.count->text = fmt ("%d / %d", { n, mx });
		bool ok = req_ok && n < mx && afford;
		e.thumb->self_modulate = ok ? Color (1, 1, 1) : Color (0.55f, 0.55f, 0.62f, 0.85f);
		e.count->add_color ("font_color", ok ? DIM : RED.lightened (0.25f));
		std::vector<std::string> terrain;
		for (auto &t : d ("terrain").arr ()) terrain.push_back (tr (Defs::TERRAIN (t) ("name")));
		std::string tip = fmt (tr ("%s\n%s\n\nCoût : %s\nDurée : %s\nTerrain : %s"), { tr (d ("name")), tr (d ("desc")), Fmt::cost (cost), Fmt::dur (Rules::building_time (s, type, 1)), join (terrain, ", ") });
		for (auto &r : reqs.arr ())
			if (!r ("ok").b ()) tip += "\n" + fmt (tr ("Requis : %s"), { r ("text") });
		e.button->tooltip = tip;
		if (!e.thumb->gl_tex) e.thumb->gl_tex = Thumbnails::get ("b:" + type);
	}
	if (placing != placing_shown)
	{
		placing_shown = placing;
		for (auto &type : card_order) style_button (*cards[type].button, placing == type ? "selected" : "normal");
	}
}

CtrlRef BuildBar::tutorial_target (const std::string &type)
{
	for (auto &cat : Defs::CATEGORIES.keys ())
		if (Defs::CATEGORIES (cat) ("items").has (Var (type)))
		{
			if (cat.s () != category) return tabs[cat.s ()];
			return cards.count (type) ? CtrlRef (cards[type].button) : nullptr;
		}
	return nullptr;
}

void BuildBar::on_card (const std::string &type)
{
	Var c = G.colony ();
	const Var &d = Defs::BUILDINGS (type.c_str ());
	if (hud->main->placing == type)
	{
		hud->main->cancel_placement ();
		return;
	}
	std::vector<std::string> missing;
	for (auto &r : Rules::requirement_status (G.state, c, d ("requires")).arr ())
		if (!r ("ok").b ()) missing.push_back (r ("text").s ());
	if (!missing.empty ())
	{
		G.notify.emit (fmt (tr ("%s verrouillé : %s requis"), { tr (d ("name")), join (missing, ", ") }), "error");
		return;
	}
	if ((long) Rules::buildings_of (c, type).size () >= Rules::max_count (c, type))
	{
		G.notify.emit (fmt (tr ("Limite de %s atteinte : améliorez le QG."), { tr (d ("name")) }), "error");
		return;
	}
	hud->main->start_placement (type);
}

// ================================================================ TilePanel

static CtrlRef section_row (const std::string &text, const std::string &ic)
{
	auto h = hbox (6);
	h->add_child (icon (ic, 22));
	h->add_child (label (text, 17, ACCENT, true));
	return h;
}

static CtrlRef cost_line (const Var &cost, const Var &c)
{
	auto h = hbox (8);
	h->add_child (label (tr ("Coût :"), 14, DIM));
	h->add_child (cost_row (cost, c, 15));
	return h;
}

void TilePanel::build ()
{
	add_style ("panel", sb (BG, BORDER_LIGHT, 14, 2, 14));
	custom_min.x = 350;
	v = vbox (8);
	add_child (v);
	visible = false;
}

void TilePanel::show_for (const std::string &k)
{
	key = k;
	visible = !k.empty ();
	sig = "";
	refresh ();
}

std::string TilePanel::signature (const Var &c, const Var &t)
{
	int q = t ("q").ii (), r = t ("r").ii ();
	Var job = Rules::job_on_tile (c, q, r);
	Var parts = A ({ t ("t"), t ("s").i (), t ("b").i (), job.get ("id", -1), Rules::busy_builders (c), Rules::busy_drones (c), Rules::drone_slots (c) });
	parts.append (Rules::can_afford (c, Rules::explore_cost (q, r)));
	parts.append (Rules::can_afford (c, Rules::clear_cost (t)));
	parts.append (Rules::can_afford (c, Rules::terraform_cost (t)));
	parts.append (Rules::is_explorable (c, q, r));
	return json_stringify (parts);
}

void TilePanel::refresh ()
{
	if (key.empty ()) return;
	Var c = G.colony ();
	if (!c ("tiles").has (key.c_str ()))
	{
		visible = false;
		return;
	}
	Var t = c ("tiles") (key.c_str ());
	std::string s2 = signature (c, t);
	if (s2 == sig)
	{
		tick ();
		return;
	}
	sig = s2;
	clear (*v);
	job_bar = nullptr;
	explore_button = nullptr;
	int q = t ("q").ii (), r = t ("r").ii ();
	long s = t ("s").i ();
	bool known = s > 0;
	std::string tt = t ("t").s ();
	std::string title_text = known ? tr (Defs::TERRAIN (tt.c_str ()) ("name")) : tr ("Zone inconnue");
	if (known && tt == "water") title_text = tr (Defs::BIOMES (c ("biome")) ("water_name"));
	auto head = hbox (8);
	head->add_child (icon (known ? "info" : "explore", 28));
	head->add_child (title (title_text, 22));
	v->add_child (head);
	std::string desc = known ? tr (Defs::TERRAIN (tt.c_str ()) ("desc")) : tr ("Zone couverte de nuages. Envoyez un drone sonde pour l'explorer et l'ajouter à votre territoire.");
	v->add_child (wrap (desc, 14, DIM, 320));
	if (s == 2) v->add_child (label (tr ("Territoire de la colonie"), 14, GREEN.lightened (0.35f), true));
	else if (s == 1) v->add_child (label (tr ("Zone repérée, hors territoire"), 14, GOLD, true));
	else v->add_child (label (tr ("Non explorée"), 14, DIM, true));
	if (known && (tt == "metal" || tt == "crystal" || tt == "water"))
		v->add_child (label (fmt (tr ("Richesse du gisement : ×%s"), { replace_all (t ("rich").s (), ".", I18n::decimal_separator ()) }), 15, CYAN, true));
	v->add_child (mk<Separator> ());
	Var job = Rules::job_on_tile (c, q, r);
	if (!job.empty ())
	{
		std::string jk = job ("kind").s ();
		std::string name = jk == "explore" ? tr ("Exploration en cours") : jk == "clear" ? tr ("Déblaiement en cours") : jk == "terraform" ? tr ("Terraformation en cours") : tr ("Travaux en cours");
		v->add_child (label (name, 17, GOLD, true));
		job_bar = progress (14.0f, GOLD);
		v->add_child (job_bar);
		job_label = label ("", 14);
		v->add_child (job_label);
		long jid = job ("id").i ();
		auto cancel = button (tr ("Annuler (remboursé)"), "danger", 14);
		cancel->on_pressed = [jid] () { G.cancel_job (jid); };
		v->add_child (cancel);
		tick ();
		return;
	}
	if (s < 2)
	{
		if (Rules::is_explorable (c, q, r))
		{
			v->add_child (section_row (tr ("Exploration"), "drone"));
			long fr = Rules::drone_slots (c) - Rules::busy_drones (c);
			v->add_child (info_row ("drone", fmt (tr ("Drones sondes disponibles : %d / %d"), { fr, Rules::drone_slots (c) }), 14, TEXT));
			v->add_child (cost_line (Rules::explore_cost (q, r), c));
			v->add_child (info_row ("time", fmt (tr ("Durée : %s"), { Fmt::dur (Rules::explore_time (G.state, q, r)) }), 14, TEXT));
			auto b = button (tr ("Lancer l'exploration"), "green", 18);
			b->custom_min.y = 50;
			explore_button = b;
			b->on_pressed = [q, r] () { G.explore (q, r); };
			std::string err = G.check_explore (q, r);
			if (!err.empty ())
			{
				b->disabled = true;
				v->add_child (wrap (err, 13, RED, 320));
			}
			v->add_child (b);
		}
		else v->add_child (wrap (tr ("Trop éloignée : explorez d'abord les cases voisines de votre territoire."), 14, DIM, 320));
		return;
	}
	if (t ("b").i () >= 0) return;
	if (tt == "rock" || tt == "ruins")
	{
		v->add_child (section_row (tr ("Déblayer"), "hammer"));
		v->add_child (cost_line (Rules::clear_cost (t), c));
		v->add_child (info_row ("time", fmt (tr ("Durée : %s"), { Fmt::dur (Rules::clear_time (G.state, t)) }), 14, TEXT));
		auto b = button (tr ("Déblayer la zone"), "accent", 16);
		b->on_pressed = [q, r] () { G.clear_tile (q, r); };
		b->disabled = !G.check_clear (q, r).empty ();
		b->tooltip = G.check_clear (q, r);
		v->add_child (b);
	}
	if (tt == "rock" || tt == "plain")
	{
		v->add_child (section_row (tr ("Terraformer"), "terraform"));
		if (Rules::research_level (G.state, "terraforming") < 1) v->add_child (wrap (tr ("Nécessite la recherche Terraformation (laboratoire)."), 13, DIM, 320));
		else
		{
			v->add_child (cost_line (Rules::terraform_cost (t), c));
			v->add_child (info_row ("time", fmt (tr ("Durée : %s"), { Fmt::dur (Rules::terraform_time (G.state, t)) }), 14, TEXT));
			auto b = button (tt == "rock" ? tr ("Rocher → Sol fertile") : tr ("Plaine → Sol fertile"), "green", 16);
			b->on_pressed = [q, r] () { G.terraform (q, r); };
			b->disabled = !G.check_terraform (q, r).empty ();
			b->tooltip = G.check_terraform (q, r);
			v->add_child (b);
		}
	}
	std::vector<std::string> options;
	for (auto &type : Defs::BUILDING_ORDER.arr ())
	{
		const Var &d = Defs::BUILDINGS (type);
		if (d.get ("buildable", true).b () && d ("terrain").has (Var (tt))) options.push_back (type.s ());
	}
	if (options.empty ()) return;
	v->add_child (section_row (tr ("Construire ici"), "build"));
	auto grid = mk<GridContainer> ();
	grid->columns = 2;
	grid->add_const ("h_separation", 6);
	grid->add_const ("v_separation", 6);
	for (auto &type : options)
	{
		const Var &d = Defs::BUILDINGS (type.c_str ());
		auto bb = button (tr (d ("name")), "normal", 13);
		bb->custom_min = Vec2 (157, 36);
		bb->clip_text = true;
		std::string err = G.check_build (type, q, r);
		bb->tooltip = fmt (tr ("%s\nCoût : %s\nDurée : %s%s"), { tr (d ("name")), Fmt::cost (Rules::building_cost (type, 1)), Fmt::dur (Rules::building_time (G.state, type, 1)), err.empty () ? std::string () : "\n" + err });
		if (!err.empty ()) bb->modulate = Color (1, 1, 1, 0.55f);
		bb->on_pressed = [type, q, r] () { G.build (type, q, r); };
		grid->add_child (bb);
	}
	v->add_child (grid);
}

void TilePanel::tick ()
{
	if (!job_bar || key.empty ()) return;
	Var c = G.colony ();
	if (!c ("tiles").has (key.c_str ())) return;
	const Var &t = c ("tiles") (key.c_str ());
	Var job = Rules::job_on_tile (c, t ("q").ii (), t ("r").ii ());
	if (job.empty ()) return;
	double now = G.now ();
	job_bar->value = (float) clampf ((now - job ("start").f ()) / maxf (0.001, job ("end").f () - job ("start").f ()) * 100.0, 0, 100);
	job_label->text = fmt (tr ("Temps restant : %s"), { Fmt::dur (job ("end").f () - now) });
}

// ================================================================ BuildingPanel

void BuildingPanel::build ()
{
	add_style ("panel", sb (BG, BORDER_LIGHT, 14, 2, 14));
	custom_min.x = 360;
	v = vbox (7);
	add_child (v);
	visible = false;
}

void BuildingPanel::show_for (const std::string &k)
{
	key = k;
	visible = !k.empty ();
	sig = "";
	refresh ();
}

Var BuildingPanel::building (const Var &c)
{
	if (key.empty () || !c ("tiles").has (key.c_str ())) return D ();
	const Var &t = c ("tiles") (key.c_str ());
	if (t ("b").i () < 0) return D ();
	return Rules::building (c, t ("b").i ());
}

void BuildingPanel::refresh ()
{
	Var c = G.colony ();
	Var b = building (c);
	if (b.empty ())
	{
		visible = false;
		return;
	}
	long lvl = b ("level").i ();
	std::string type = b ("type").s ();
	Var job = Rules::job_for_building (c, b ("id").i ());
	std::string s2 = json_stringify (A ({ type, lvl, b.get ("damaged", false), job.get ("id", -1), Rules::hq_level (c), Rules::busy_builders (c),
		Rules::can_afford (c, Rules::building_cost (type, lvl + 1)), Rules::can_afford (c, G.repair_cost (b)), show_deps, json_stringify (G.state ("research")),
		(long) (Thumbnails::get ("b:" + type) != 0) }));
	if (s2 == sig)
	{
		tick ();
		return;
	}
	sig = s2;
	clear (*v);
	job_bar = nullptr;
	const Var &d = Defs::BUILDINGS (type.c_str ());
	Var &s = G.state;
	Var tile = c ("tiles") (key.c_str ());
	long bid = b ("id").i ();
	auto head = hbox (10);
	auto trc = mk<TextureRect> ();
	trc->custom_min = Vec2 (72, 72);
	trc->expand = true;
	trc->stretch = 1;
	trc->gl_tex = Thumbnails::get ("b:" + type);
	head->add_child (trc);
	auto hv = vbox (0);
	hv->add_child (title (to_upper (tr (d ("name"))), 19));
	long allowed = Rules::allowed_level (c, type);
	hv->add_child (label (fmt (tr ("Niveau %d  ·  max %d%s"), { lvl, std::min (allowed, d ("max_level").i ()), allowed < d ("max_level").i () ? tr (" (QG)") : std::string () }), 15, GOLD, true));
	head->add_child (hv);
	v->add_child (head);
	if (b.get ("damaged", false).b ())
	{
		auto dp = panel (Color (0.35f, 0.06f, 0.05f, 0.9f), RED, 6.0f, 8);
		dp->add_child (label (tr ("ENDOMMAGÉ : efficacité réduite de 50 %"), 14, TEXT, true));
		v->add_child (dp);
	}
	v->add_child (wrap (tr (d ("desc")), 13, DIM, 330));
	if (lvl > 0)
	{
		// effets actuels, suivis en vert de la valeur au niveau suivant quand l'amélioration est possible
		bool can_up = job.empty () && lvl < d ("max_level").i ();
		Var now_lines = Rules::effect_lines (s, type, lvl, tile);
		Var next_lines = can_up ? Rules::effect_lines (s, type, lvl + 1, tile) : A ();
		for (int i = 0; i < now_lines.size (); i++)
		{
			std::string line = now_lines.at (i).s ();
			auto row = hbox (6);
			row->add_child (label (line, 14, TEXT));
			v->add_child (row);
			if (i >= next_lines.size () || next_lines.at (i).s () == line) continue;
			std::string nxt = next_lines.at (i).s ();
			size_t cut = nxt.find (": ");
			if (cut == std::string::npos)
			{
				v->add_child (label ("  → " + nxt, 13, GREEN.lightened (0.35f)));
				continue;
			}
			std::string val = nxt.substr (cut + 2);
			auto words = split (line, " ");
			std::string unit = words.back ();
			if (ends_with (val, " " + unit)) val = val.substr (0, val.size () - unit.size () - 1);
			row->add_child (label ("→ " + val, 14, GREEN.lightened (0.35f), true));
		}
	}
	if (lvl > 0 && (d.has ("prod") || d.has ("consume") || d.has ("energy") || d.has ("energy_flat") || d.has ("colons") || d.has ("workers")))
	{
		auto prow = hbox (8);
		prow->add_child (icon ("energy", 20));
		prow->add_child (label (tr ("Puissance"), 14, TEXT, true));
		auto slider = mk<HSlider> ();
		slider->min_value = 0;
		slider->max_value = 100;
		slider->step = 10;
		slider->value = (float) b.get ("power", 100).i ();
		slider->size_h = SIZE_EXPAND_FILL;
		slider->size_v = SIZE_SHRINK_CENTER;
		slider->tooltip = tr ("Réduire la puissance diminue la production, l'énergie consommée et les colons requis.");
		auto pct = label (fmt ("%d %%", { (long) slider->value }), 14, GOLD, true);
		pct->custom_min.x = 50;
		std::weak_ptr<Label> wpct = pct;
		slider->on_value_changed = [wpct, bid] (float val) {
			if (auto p = wpct.lock ()) p->text = fmt ("%d %%", { (long) val });
			Sfx::ui ("tick");
			G.set_power (bid, (long) val);
		};
		prow->add_child (slider);
		prow->add_child (pct);
		v->add_child (prow);
	}
	v->add_child (mk<Separator> ());
	if (!job.empty ())
	{
		std::string jk = job ("kind").s ();
		std::string name = jk == "build" ? tr ("Construction en cours") : jk == "upgrade" ? fmt (tr ("Amélioration vers le niveau %d"), { job ("level").i () })
			: jk == "demolish" ? tr ("Démontage en cours") : jk == "repair" ? tr ("Réparation en cours") : jk == "move" ? tr ("Déplacement en cours") : tr ("Travaux");
		v->add_child (label (name, 16, GOLD, true));
		job_bar = progress (14.0f, GOLD);
		v->add_child (job_bar);
		job_label = label ("", 14);
		v->add_child (job_label);
		long jid = job ("id").i ();
		auto cancel = button (tr ("Annuler (remboursé)"), "danger", 14);
		cancel->on_pressed = [jid] () { G.cancel_job (jid); };
		v->add_child (cancel);
		tick ();
	}
	else
	{
		if (lvl < d ("max_level").i ())
		{
			long next = lvl + 1;
			auto up_title = hbox (6);
			up_title->add_child (icon ("up", 20));
			up_title->add_child (label (fmt (tr ("Amélioration au niveau %d"), { next }), 16, ACCENT, true));
			v->add_child (up_title);
			Var cost = Rules::building_cost (type, next);
			auto row = hbox (8);
			row->add_child (cost_row (cost, c, 15));
			row->add_child (info_row ("time", Fmt::dur (Rules::building_time (s, type, next)), 14, TEXT));
			v->add_child (row);
			long next_size = Rules::footprint_size (type, next);
			if (next_size > b.get ("size", 1).i ())
				v->add_child (wrap (fmt (tr ("Au niveau %d, le bâtiment s'agrandit sur %d cases voisines."), { next, next_size }), 13, GOLD, 330));
			auto up = button (tr ("Améliorer"), "accent", 18);
			up->custom_min.y = 46;
			up->on_pressed = [bid] () { G.upgrade (bid); };
			std::string err = G.check_upgrade (bid);
			if (!err.empty ())
			{
				up->disabled = true;
				v->add_child (wrap (err, 13, RED, 330));
			}
			v->add_child (up);
		}
		else v->add_child (label (tr ("Niveau maximum atteint"), 15, GOLD, true));
		if (b.get ("damaged", false).b ())
		{
			Var rc = G.repair_cost (b);
			auto rrow = hbox (8);
			auto rb = icon_button (tr ("Réparer"), "repair", "green", 15, 40);
			rb->on_pressed = [bid] () { G.repair (bid); };
			rrow->add_child (rb);
			rrow->add_child (cost_row (rc, c, 14));
			v->add_child (rrow);
		}
		HudImpl *h = hud;
		if (type == "lab")
		{
			auto ob = icon_button (tr ("Ouvrir la recherche"), "research", "normal", 15, 40);
			ob->on_pressed = [h] () { h->open_window ("research"); };
			v->add_child (ob);
		}
		else if (type == "shipyard")
		{
			auto ob = icon_button (tr ("Ouvrir le chantier"), "rocket", "normal", 15, 40);
			ob->on_pressed = [h] () { h->open_window ("shipyard"); };
			v->add_child (ob);
		}
		else if (type == "hq")
		{
			auto ob = icon_button (tr ("Carte galactique"), "galaxy", "normal", 15, 40);
			ob->on_pressed = [h] () { h->open_window ("galaxy"); };
			v->add_child (ob);
		}
		auto actions = hbox (6);
		auto deps = icon_button (tr ("Dépendances"), "info", "normal", 14, 38);
		deps->size_h = SIZE_EXPAND_FILL;
		deps->on_pressed = [this] () {
			show_deps = !show_deps;
			refresh ();
		};
		actions->add_child (deps);
		auto mv = button (tr ("Déplacer"), "normal", 14);
		mv->custom_min.y = 38;
		mv->tooltip = fmt (tr ("Déplacer le bâtiment vers une autre case : %s, %s."), { Fmt::cost (G.move_cost (bid)), Fmt::dur (G.move_time (bid)) });
		mv->on_pressed = [h, bid] () { h->main->start_move (bid); };
		actions->add_child (mv);
		if (type != "hq")
		{
			auto dm = icon_button (tr ("Démonter"), "demolish", "danger", 14, 38);
			dm->tooltip = tr ("Démonte le bâtiment et rembourse 50 % du dernier niveau.");
			dm->on_pressed = [bid] () { G.demolish (bid); };
			actions->add_child (dm);
		}
		v->add_child (actions);
	}
	if (show_deps) v->add_child (deps_box (type, c));
}

CtrlRef BuildingPanel::deps_box (const std::string &type, const Var &c)
{
	auto p = panel (BG2, BORDER, 8.0f, 8);
	auto vv = vbox (3);
	p->add_child (vv);
	Var reqs = Rules::requirement_status (G.state, c, Defs::BUILDINGS (type.c_str ()) ("requires"));
	vv->add_child (label (tr ("Prérequis"), 14, ACCENT, true));
	if (reqs.empty ()) vv->add_child (label (tr ("Aucun"), 13, DIM));
	else vv->add_child (req_lines (reqs));
	std::vector<std::string> unlocks;
	for (auto &other : Defs::BUILDING_ORDER.arr ())
	{
		const Var &req = Defs::BUILDINGS (other) ("requires");
		if (type == "hq" && req.has ("hq") && req ("hq").i () > 1) unlocks.push_back (fmt (tr ("%s (QG %d)"), { tr (Defs::BUILDINGS (other) ("name")), req ("hq").i () }));
	}
	if (type == "lab")
		for (auto &cat : Defs::RESEARCH_CATEGORIES.arr ()) unlocks.push_back (fmt (tr ("%s : %d technologies"), { tr (cat ("name")), cat ("items").size () }));
	if (type == "shipyard")
	{
		std::map<long, std::vector<std::string>> by_level;
		for (auto &id : Defs::SHIP_ORDER.arr ()) by_level[Defs::SHIPS (id) ("requires").get ("shipyard", 1).i ()].push_back (tr (Defs::SHIPS (id) ("name")));
		for (auto &p2 : by_level) unlocks.push_back (fmt (tr ("Chantier %d : %s"), { p2.first, join (p2.second, ", ") }));
	}
	if (type == "drone_bay") unlocks.push_back (tr ("+1 drone sonde par niveau"));
	vv->add_child (label (tr ("Débloque"), 14, ACCENT, true));
	if (unlocks.empty ()) vv->add_child (label ("—", 13, DIM));
	for (auto &u : unlocks) vv->add_child (wrap ("• " + u, 13, TEXT, 320));
	return p;
}

void BuildingPanel::tick ()
{
	if (!job_bar) return;
	Var c = G.colony ();
	Var b = building (c);
	if (b.empty ()) return;
	Var job = Rules::job_for_building (c, b ("id").i ());
	if (job.empty ()) return;
	double now = G.now ();
	job_bar->value = (float) clampf ((now - job ("start").f ()) / maxf (0.001, job ("end").f () - job ("start").f ()) * 100.0, 0, 100);
	job_label->text = fmt (tr ("Temps restant : %s"), { Fmt::dur (job ("end").f () - now) });
}

// ================================================================ Thumbnails

namespace Thumbnails {
std::function<void ()> updated;
static std::map<std::string, std::unique_ptr<RenderTarget>> s_tex;
static std::vector<std::pair<std::string, std::function<NodeRef ()>>> s_queue;
static bool s_started;

unsigned get (const std::string &key)
{
	auto it = s_tex.find (key);
	return it == s_tex.end () ? 0 : it->second->color;
}

void render_pending (int budget)
{
	if (!s_started)
	{
		s_started = true;
		for (auto &type : Defs::BUILDING_ORDER.arr ())
		{
			std::string t = type.s ();
			s_queue.push_back ({ "b:" + t, [t] () { return Models::building (t, 1); } });
		}
		for (auto &type : Defs::SHIP_ORDER.arr ())
		{
			std::string t = type.s ();
			s_queue.push_back ({ "s:" + t, [t] () { return Models::ship (t); } });
		}
	}
	bool any = false;
	while (budget-- > 0 && !s_queue.empty ())
	{
		auto item = s_queue.front ();
		s_queue.erase (s_queue.begin ());
		NodeRef node = item.second ();
		NodeRef root = Node3D::make ("thumb");
		root->add_child (node);
		AABB box = node->visual_aabb ().transformed (node->local ());
		Vec3 center = box.center ();
		float radius = std::max (0.5f, box.size.length () * 0.5f);
		Vec3 dir = Vec3 (0.85f, 0.7f, 1.1f).normalized ();
		Camera cam;
		cam.fov = 30.0f;
		cam.xf = Transform::looking_at (center + dir * (radius / std::tan (deg2rad (15.0f)) * 1.02f), center);
		Environment env;
		env.transparent_bg = true;
		env.ambient = Color (0.75f, 0.78f, 0.9f);
		env.ambient_energy = 0.8f;
		env.sun_rot_deg = Vec3 (-45, -35, 0);
		env.sun_energy = 1.4f;
		env.sun_color = Color (1, 1, 1);
		env.fill_energy = 0;
		env.glow = false;
		env.saturation = 1;
		env.contrast = 1;
		env.exposure = 1;
		env.shadows = false;
		auto rt = std::make_unique<RenderTarget> ();
		rt->ensure (160, 160, false, false);
		scene_update (*root, 0, 0);
		Renderer::render (*root, cam, env, *rt, 0);
		s_tex[item.first] = std::move (rt);
		any = true;
	}
	if (any && updated) updated ();
}
}

// ================================================================ Hud

Hud *make_hud (MainScene *m)
{
	auto h = new HudImpl ();
	h->main = m;
	g_hud = h;
	h->ready ();
	return h;
}

void HudImpl::ready ()
{
	build_layout ();
	build_windows ();
	top_bar->energy_pressed = [this] () { open_window ("energy"); };
	tutorial = make_tutorial (this);
	root->add_child (tutorial);
	G.tick.connect ([this] () { on_tick (); });
	G.notify.connect ([this] (std::string text, std::string kind) {
		toasts->push (text, kind);
		Sfx::on_notify (kind);
	});
	G.global_changed.connect ([this] () { on_global_changed (); });
	G.offline_report.connect ([this] (Var s) { show_welcome (s); });
	colony_count = G.state ("colonies").size ();
	if (!G.pending_summary.empty ())
	{
		show_welcome (G.pending_summary);
		G.pending_summary = D ();
	}
	Thumbnails::updated = [this] () {
		build_bar->on_thumbs ();
		building_panel->sig = "";
	};
}

void HudImpl::anchor (Control &c, Preset preset, Vec2 pos, int grow_h, int grow_v)
{
	c.set_anchors_preset (preset);
	c.grow_h = grow_h;
	c.grow_v = grow_v;
	c.offset[0] = c.offset[2] = pos.x;
	c.offset[1] = c.offset[3] = pos.y;
}

void HudImpl::place (const CtrlRef &c, Preset preset, Vec2 pos, int grow_h, int grow_v, Control *parent)
{
	(parent ? parent : root.get ())->add_child (c);
	anchor (*c, preset, pos, grow_h, grow_v);
}

void HudImpl::build_layout ()
{
	root = mk<Control> ();
	root->name = "hud";
	root->mouse_filter = MOUSE_FILTER_IGNORE;
	UIRoot::root ().add_child (root);
	root->set_anchors_and_offsets_preset (PRESET_FULL_RECT);
	overlay = mk<WorldOverlay> ();
	overlay->hud = this;
	root->add_child (overlay);
	overlay->set_anchors_and_offsets_preset (PRESET_FULL_RECT);
	top_bar = mk<TopBar> ();
	top_bar->build ();
	place (top_bar, PRESET_TOP_LEFT, Vec2 (12, 10));
	quests = mk<QuestPanel> ();
	quests->build ();
	place (quests, PRESET_TOP_LEFT, Vec2 (12, 84));
	auto top_right = vbox (8);
	top_right->mouse_filter = MOUSE_FILTER_IGNORE;
	status = mk<StatusPanel> ();
	status->hud = this;
	status->build ();
	top_right->add_child (status);
	side = mk<SideMenu> ();
	side->hud = this;
	side->build ();
	top_right->add_child (side);
	place (top_right, PRESET_TOP_RIGHT, Vec2 (-12, 10), GROW_BEGIN);
	tile_panel = mk<TilePanel> ();
	tile_panel->hud = this;
	tile_panel->build ();
	place (tile_panel, PRESET_BOTTOM_LEFT, Vec2 (12, -12), GROW_END, GROW_BEGIN);
	building_panel = mk<BuildingPanel> ();
	building_panel->hud = this;
	building_panel->build ();
	// au-dessus des commandes caméra, sous le menu latéral
	place (building_panel, PRESET_BOTTOM_RIGHT, Vec2 (-12, -64), GROW_BEGIN, GROW_BEGIN);
	build_bar = mk<BuildBar> ();
	build_bar->hud = this;
	build_bar->build ();
	place (build_bar, PRESET_CENTER_BOTTOM, Vec2 (0, -8), GROW_BOTH, GROW_BEGIN);
	toasts = mk<Toasts> ();
	toasts->alignment = ALIGN_END;
	toasts->add_const ("separation", 4);
	toasts->mouse_filter = MOUSE_FILTER_IGNORE;
	toasts->custom_min.x = 600;
	place (toasts, PRESET_CENTER_BOTTOM, Vec2 (0, -250), GROW_BOTH, GROW_BEGIN);
	camera_panel = camera_controls ();
	place (camera_panel, PRESET_BOTTOM_RIGHT, Vec2 (-12, -8), GROW_BEGIN, GROW_BEGIN);
	hint = panel (BG.with_alpha (0.9f), GOLD, 8.0f, 10);
	hint->mouse_filter = MOUSE_FILTER_IGNORE;
	hint_label = label ("", 15, TEXT, true);
	hint->add_child (hint_label);
	hint->visible = false;
	place (hint, PRESET_CENTER_BOTTOM, Vec2 (0, -198), GROW_BOTH, GROW_BEGIN);
	windows_root = root.get ();
}

void HudImpl::build_windows ()
{
	dim = mk<ColorRect> ();
	dim->color = Color (0.0f, 0.01f, 0.04f, 0.55f);
	dim->mouse_filter = MOUSE_FILTER_STOP;
	dim->visible = false;
	dim->on_gui_input = [this] (const InputEvent &e) {
		// clic à côté d'une fenêtre : la ferme (pas la molette)
		if (e.type == InputEvent::MOUSE_BUTTON && e.pressed && (e.button == MB_LEFT || e.button == MB_RIGHT))
		{
			close_windows ();
			dim->accept_event ();
		}
	};
	windows_root->add_child (dim);
	dim->set_anchors_and_offsets_preset (PRESET_FULL_RECT);
	add_window ("research", make_research_window ());
	add_window ("shipyard", make_shipyard_window ());
	add_window ("galaxy", make_galaxy_window ());
	add_window ("reports", make_reports_window ());
	add_window ("menu", make_menu_window ());
	add_window ("welcome", make_welcome_window ());
	add_window ("debug", make_debug_window ());
	add_window ("energy", make_energy_window ());
	add_window ("empires", make_empires_window ());
	add_window ("credits", make_credits_window ());
}

void HudImpl::place_guide (const CtrlRef &bubble) { place (bubble, PRESET_TOP_LEFT, Vec2 (344, 84)); }

void HudImpl::update_guide (Control &bubble, bool shown)
{
	bubble.visible = shown;
	if (any_window_open ()) anchor (bubble, PRESET_BOTTOM_LEFT, Vec2 (12, -12), GROW_END, GROW_BEGIN);
	else anchor (bubble, PRESET_TOP_LEFT, Vec2 (344, 84));
}

void HudImpl::add_window (const std::string &id, std::shared_ptr<GameWindow> w)
{
	w->hud = this;
	w->grow_h = GROW_BOTH;
	w->grow_v = GROW_BOTH;
	w->on_closed = [this] () { on_window_closed (); };
	windows_root->add_child (w);
	windows[id] = w;
	window_order.push_back (id);
}

CtrlRef HudImpl::camera_controls ()
{
	auto p = panel (BG, BORDER, 6.0f, 10);
	auto h = hbox (4);
	p->add_child (h);
	CameraRig *rig = &main->camera_rig;
	struct E { const char *glyph, *tip; std::function<void ()> f; };
	std::vector<E> entries = {
		{ "↺", "Pivoter à gauche (A)", [rig] () { rig->rotate_step (-1); } },
		{ "↻", "Pivoter à droite (E)", [rig] () { rig->rotate_step (1); } },
		{ "▲", "Vue plus plongeante (R)", [rig] () { rig->tilt (-1); } },
		{ "▼", "Vue plus rasante (F)", [rig] () { rig->tilt (1); } },
		{ "+", "Zoomer (molette)", [rig] () { rig->zoom (0.8f); } },
		{ "−", "Dézoomer (molette)", [rig] () { rig->zoom (1.25f); } },
		{ "⌂", "Recentrer la vue (Origine)", [rig] () { rig->focus (Vec3 (), false); } },
	};
	for (auto &e : entries)
	{
		auto b = button (e.glyph, "normal", 18);
		b->custom_min = Vec2 (40, 36);
		b->tooltip = tr (e.tip);
		b->on_pressed = e.f;
		h->add_child (b);
	}
	return p;
}

// ================================================================ Mises à jour

void HudImpl::on_tick ()
{
	top_bar->update ();
	status->update ();
	side->update ();
	if (tile_panel->visible) tile_panel->refresh ();
	if (building_panel->visible) building_panel->refresh ();
	quests->visible = !tile_panel->visible;
	for (auto &id : window_order)
		if (windows[id]->visible) windows[id]->tick ();
	double t = mono_now ();
	if (t - slow_t >= 1.0)
	{
		slow_t = t;
		build_bar->update ();
		quests->update ();
	}
}

void HudImpl::on_global_changed ()
{
	if (G.state ("colonies").size () != colony_count)
	{
		colony_count = G.state ("colonies").size ();
		side->refresh_colonies ();
	}
}

std::pair<std::string, std::string> HudImpl::selection_keys (const std::string &key)
{
	Var c = G.colony ();
	if (key.empty () || !c ("tiles").has (key.c_str ())) return { "", "" };
	if (c ("tiles") (key.c_str ()) ("b").i () >= 0) return { "", key };
	return { key, "" };
}

void HudImpl::show_selection (const std::string &key)
{
	auto k = selection_keys (key);
	tile_panel->show_for (k.first);
	building_panel->show_for (k.second);
	quests->visible = !tile_panel->visible;
}

void HudImpl::refresh_selection ()
{
	auto k = selection_keys (main->selected_key);
	if (tile_panel->key != k.first) tile_panel->show_for (k.first);
	else tile_panel->refresh ();
	if (building_panel->key != k.second) building_panel->show_for (k.second);
	else building_panel->refresh ();
	quests->visible = !tile_panel->visible;
}

void HudImpl::on_placement_changed (const std::string &type)
{
	build_bar->update ();
	hint->visible = !type.empty ();
	if (!type.empty ())
		hint_label->text = fmt (tr ("Placement : %s   ·   clic gauche pour construire   ·   Maj pour en placer plusieurs   ·   clic droit / Échap pour annuler"), { tr (Defs::BUILDINGS (type.c_str ()) ("name")) });
}

void HudImpl::on_move_changed (long bid)
{
	build_bar->update ();
	hint->visible = bid >= 0;
	if (bid >= 0)
	{
		Var b = Rules::building (G.colony (), bid);
		hint_label->text = fmt (tr ("Déplacement : %s   ·   clic gauche sur la nouvelle case   ·   clic droit / Échap pour annuler"), { tr (Defs::BUILDINGS (b ("type")) ("name")) });
	}
}

void HudImpl::on_colony_switched ()
{
	colony_count = G.state ("colonies").size ();
	if (!side) return;
	side->refresh_colonies ();
	top_bar->update ();
	build_bar->update ();
	quests->update ();
}

// ================================================================ Fenêtres

void HudImpl::open_window (const std::string &id)
{
	if (!windows.count (id)) return;
	close_windows ();
	if (main->is_placing ()) main->cancel_placement ();
	dim->visible = true;
	windows[id]->open ();
}

void HudImpl::close_windows ()
{
	for (auto &id : window_order) windows[id]->close_window ();
	dim->visible = false;
}

bool HudImpl::any_window_open ()
{
	for (auto &id : window_order)
		if (windows[id]->visible) return true;
	return false;
}

void HudImpl::toggle_menu ()
{
	if (any_window_open ()) close_windows ();
	else open_window ("menu");
}

void HudImpl::refresh_menu ()
{
	if (windows.count ("menu") && windows["menu"]->visible) windows["menu"]->refresh ();
}

void HudImpl::toggle_debug ()
{
	if (!G.dev_tools ()) return;
	if (windows["debug"]->visible) close_windows ();
	else open_window ("debug");
}

void HudImpl::show_welcome (const Var &summary)
{
	if (summary.empty ()) return;
	welcome_set_summary (windows["welcome"].get (), summary);
	open_window ("welcome");
}

void HudImpl::on_window_closed () { dim->visible = any_window_open (); }

void HudImpl::select_planet (long id) { galaxy_select_planet (windows["galaxy"].get (), id); }

// ================================================================ Cinématique de combat

void HudImpl::play_battle (const Var &battle)
{
	if (battle.empty ()) return;
	if (cinematic) cinematic->close ();
	cinematic = make_cinematic (battle);
	cinematic->on_pillage = [this] (Var b) { main->play_pillage (b); };
	root->add_child (cinematic);
}

void HudImpl::show_pillage_banner (const Var &battle, float duration)
{
	if (pillage_banner) pillage_banner->queue_free ();
	Var names = battle.get ("names", D ());
	std::string who_text = tr ("Les pirates tirent sur vos installations et emportent vos ressources.");
	if (names.has ("att")) who_text = fmt (tr ("Les forces de %s tirent sur vos installations et emportent vos ressources."), { tr (names ("att") ("name")) });
	pillage_banner = panel (Color (0.3f, 0.04f, 0.04f, 0.92f), RED, 12.0f, 12);
	auto v = vbox (4);
	pillage_banner->add_child (v);
	auto t = title (fmt (tr ("PILLAGE DE %s"), { to_upper (battle.get ("place", "?").s ()) }), 26, TEXT);
	t->h_align = ALIGN_CENTER;
	v->add_child (t);
	auto sub = label (who_text, 15, GOLD, true);
	sub->h_align = ALIGN_CENTER;
	v->add_child (sub);
	auto stop = button (tr ("Terminer"), "normal", 14);
	stop->on_pressed = [this] () { end_pillage (); };
	v->add_child (stop);
	place (pillage_banner, PRESET_CENTER_TOP, Vec2 (0, 90), GROW_BOTH);
	int serial = ++pillage_serial;
	TweenRef tw = Tweens::create ();
	tw->interval (duration);
	tw->callback ([this, serial] () {
		if (serial == pillage_serial) end_pillage ();
	});
}

void HudImpl::end_pillage ()
{
	if (pillage_banner) pillage_banner->queue_free ();
	pillage_banner = nullptr;
	main->effects->clear ();
}

// ================================================================ Entrées, image

bool HudImpl::input (const InputEvent &e0)
{
	InputEvent e = e0;
	// écran d'accueil : une touche ou un clic passe à la suite
	if (splash && !splash->freed)
	{
		if ((e.type == InputEvent::KEY && e.pressed && !e.echo) || (e.type == InputEvent::MOUSE_BUTTON && e.pressed)) splash->leave ();
		if (!splash->leaving) return true;
	}
	if (e.type != InputEvent::KEY && e.type != InputEvent::TEXT) e.pos = UI::to_ui (e.pos), e.relative = UI::to_ui (e.relative);
	if (e.type == InputEvent::KEY && e.pressed && !e.echo && e.key == Key::ESC && !(UIRoot::focus ()))
	{
		if (cinematic && !cinematic->freed)
		{
			cinematic->close ();
			return true;
		}
		if (any_window_open ())
		{
			close_windows ();
			return true;
		}
	}
	if (cinematic && !cinematic->freed && cinematic->input (e)) return true;
	return UIRoot::input (e);
}

bool HudImpl::hovered (Vec2 p) { return UIRoot::hovered (UI::to_ui (p)); }

void HudImpl::show_splash (bool hold, std::function<void ()> finished)
{
	splash = make_splash (hold, std::move (finished));
	root->add_child (splash);
	splash->set_anchors_and_offsets_preset (PRESET_FULL_RECT);
}

void HudImpl::process (float delta)
{
	if (cinematic && cinematic->freed) cinematic = nullptr;
	if (splash && splash->freed) splash = nullptr;
	Sfx::set_flat (cinematic != nullptr);
	UIRoot::process (delta);
	if (tutorial) tutorial->process_guide (delta);
	Thumbnails::render_pending (2);
}

void HudImpl::prepare (int w, int h)
{
	UIRoot::layout ();
	UIRoot::prerender ();
	if (cinematic && !cinematic->freed) cinematic->render_scene (w, h);
}

void HudImpl::draw (int w, int h)
{
	Canvas::begin (w, h, UI::ui_scale ());
	UIRoot::draw ();
	Canvas::end ();
}

bool HudImpl::text_focused () { return dynamic_cast<LineEdit *> (UIRoot::focus ()) != nullptr; }
