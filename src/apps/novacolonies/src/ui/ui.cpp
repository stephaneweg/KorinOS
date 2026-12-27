// ui.cpp -- porté de scripts/ui/ui.gd et res_icon.gd.
#include "ui/ui.h"
#include <algorithm>

namespace UI {
const Color BG (0.07f, 0.085f, 0.15f, 0.95f), BG2 (0.11f, 0.14f, 0.24f, 0.97f), BG_BTN (0.15f, 0.2f, 0.34f);
const Color BORDER (0.32f, 0.41f, 0.62f), BORDER_LIGHT (0.55f, 0.66f, 0.92f), TEXT (0.94f, 0.96f, 1.0f), DIM (0.63f, 0.69f, 0.82f);
const Color ACCENT (1.0f, 0.55f, 0.12f), GREEN (0.38f, 0.74f, 0.16f), RED (1.0f, 0.38f, 0.32f), GOLD (1.0f, 0.8f, 0.28f);
const Color CYAN (0.38f, 0.85f, 1.0f), PURPLE (0.72f, 0.52f, 1.0f);
FontRef font, font_bold, font_title;
static float s_scale = 1;
static Vec2 s_size (1600, 900);
static int s_fb_w, s_fb_h;

StyleRef sb (Color bg, Color border, float radius, float bw, float margin) { return make_sb (bg, border, radius, bw, margin); }

void init ()
{
	Canvas::init ();
	// polices du jeu (SIL OFL 1.1) : Nunito pour l'interface (police variable, graisses 650 et 850), Lilita One
	// pour les titres ; DejaVu et Noto pour les symboles qui leur manquent (comme les polices de secours de Godot)
	font = Fonts::load (res ("res://assets/fonts/Nunito-Variable.ttf"), 650);
	font_bold = Fonts::load (res ("res://assets/fonts/Nunito-Variable.ttf"), 850);
	font_title = Fonts::load (res ("res://assets/fonts/LilitaOne-Regular.ttf"));
	for (const char *fb : { "/res/fonts/DejaVuSans-Bold.ttf", "/res/fonts/NotoSansSymbols2-Regular.ttf", "/res/fonts/NotoSansSymbols-Regular.ttf",
		"/res/fonts/NotoSansMath-Regular.ttf", "/res/fonts/NotoEmoji-Regular.ttf" })
		Fonts::add_fallback (fb);
	Theme &t = g_theme;
	t.font = font;
	t.font_bold = font_bold;
	t.font_title = font_title;
	t.font_size = 16;
	t.styles["PanelContainer/panel"] = sb (BG, BORDER, 12, 2);
	t.styles["Panel/panel"] = sb (BG, BORDER, 12, 2);
	t.styles["Button/normal"] = sb (BG_BTN, Color (0.3f, 0.4f, 0.62f), 8, 2, 8);
	t.styles["Button/hover"] = sb (BG_BTN.lightened (0.12f), BORDER_LIGHT, 8, 2, 8);
	t.styles["Button/pressed"] = sb (BG_BTN.darkened (0.2f), BORDER_LIGHT, 8, 2, 8);
	t.styles["Button/disabled"] = sb (Color (0.12f, 0.13f, 0.18f), Color (0.22f, 0.24f, 0.3f), 8, 2, 8);
	for (const char *c : { "font_color", "font_hover_color", "font_pressed_color", "font_focus_color" }) t.colors[std::string ("Button/") + c] = TEXT;
	t.colors["Button/font_disabled_color"] = Color (0.5f, 0.54f, 0.62f);
	for (const char *c : { "OptionButton" })
	{
		for (const char *k : { "normal", "hover", "pressed", "disabled" }) t.styles[std::string (c) + "/" + k] = t.styles[std::string ("Button/") + k];
		t.colors[std::string (c) + "/font_color"] = TEXT;
	}
	t.colors["Label/font_color"] = TEXT;
	t.colors["Label/font_outline_color"] = Color (0.01f, 0.02f, 0.06f);
	t.styles["ProgressBar/background"] = sb (Color (0.03f, 0.04f, 0.08f), Color (0.2f, 0.25f, 0.4f), 6, 1, 0);
	t.styles["ProgressBar/fill"] = sb (CYAN, CYAN, 6, 0, 0);
	t.styles["TooltipPanel/panel"] = sb (BG2, BORDER_LIGHT, 8, 1, 8);
	t.colors["TooltipLabel/font_color"] = TEXT;
	t.styles["LineEdit/normal"] = sb (Color (0.04f, 0.05f, 0.1f), BORDER, 6, 1, 6);
	t.styles["LineEdit/focus"] = sb (Color (0.04f, 0.05f, 0.1f), CYAN, 6, 1, 6);
	t.colors["LineEdit/font_color"] = TEXT;
	t.styles["PopupMenu/panel"] = sb (BG2, BORDER_LIGHT, 8, 2, 6);
	t.styles["PopupMenu/hover"] = sb (BG_BTN.lightened (0.15f), BG_BTN.lightened (0.15f), 6, 0, 4);
	t.colors["PopupMenu/font_color"] = TEXT;
	t.colors["PopupMenu/font_hover_color"] = GOLD;
	t.styles["VScrollBar/scroll"] = sb (Color (0, 0, 0, 0.25f), Color (0, 0, 0, 0), 4, 0, 4);
	t.styles["VScrollBar/grabber"] = sb (BORDER, BORDER, 4, 0, 4);
	t.styles["VScrollBar/grabber_hover"] = sb (BORDER_LIGHT, BORDER_LIGHT, 4, 0, 4);
	t.styles["VScrollBar/grabber_pressed"] = sb (CYAN, CYAN, 4, 0, 4);
	auto line = std::make_shared<StyleBox> ();
	line->line = true;
	line->border = BORDER.with_alpha (0.6f);
	line->thickness = 1;
	t.styles["HSeparator/separator"] = line;
	auto vline = std::make_shared<StyleBox> (*line);
	vline->vertical = true;
	t.styles["VSeparator/separator"] = vline;
}

void begin_frame (int fb_w, int fb_h)
{
	s_fb_w = fb_w;
	s_fb_h = fb_h;
	// stretch « canvas_items », aspect « expand » : la plus petite des deux échelles
	s_scale = std::min (fb_w / 1600.0f, fb_h / 900.0f);
	s_size = Vec2 (fb_w / s_scale, fb_h / s_scale);
	UIRoot::set_size (s_size);
}

void end_frame () {}

float ui_scale () { return s_scale; }
Vec2 ui_size () { return s_size; }
Vec2 to_ui (Vec2 px) { return px / s_scale; }
Vec2 to_px (Vec2 u) { return u * s_scale; }

void draw_labels (const std::vector<ProjectedLabel> &labels)
{
	Canvas::begin (s_fb_w, s_fb_h, 1.0f);	// (en pixels de la vue 3D)
	for (auto &pl : labels)
	{
		Label3D &l = *pl.label;
		// taille à l'écran : pixel_size × font_size en unités monde, ramenée en pixels par la distance
		float px = l.fixed_size ? (float) l.font_size * s_scale : (float) l.font_size * l.pixel_size * pl.scale;
		int fs = std::clamp ((int) std::lround (px), 6, 400);
		FontRef f = l.bold ? font_bold : font;
		float w = Fonts::text_width (f, fs, l.text);
		Vec2 at (std::round (pl.screen.x - w / 2), std::round (pl.screen.y + Fonts::ascent (f, fs) / 2 - Fonts::descent (f, fs) / 2));
		int outline = (int) std::lround (l.outline_size * fs / (float) std::max (1, l.font_size));
		Canvas::text (f, fs, at, l.text, l.modulate, outline, l.outline);
	}
	Canvas::end ();
}

std::shared_ptr<Label> label (const std::string &text, int size, Color color, bool bold)
{
	auto l = mk<Label> ();
	l->text = text;
	l->add_font_size ("font_size", size);
	l->add_color ("font_color", color);
	if (bold) l->add_font ("font", font_bold);
	l->mouse_filter = MOUSE_FILTER_IGNORE;
	return l;
}

std::shared_ptr<Label> title (const std::string &text, int size, Color color)
{
	auto l = label (text, size, color, true);
	l->add_font ("font", font_title);
	l->add_const ("outline_size", 6);
	return l;
}

std::shared_ptr<Label> wrap (const std::string &text, int size, Color color, float width)
{
	auto l = label (text, size, color);
	l->autowrap = true;
	l->custom_min.x = width;
	return l;
}

void style_button (Button &b, const std::string &kind, float margin_left)
{
	Color base = BG_BTN, border (0.3f, 0.4f, 0.62f);
	if (kind == "accent") { base = Color (0.92f, 0.45f, 0.08f); border = Color (1.0f, 0.74f, 0.38f); }
	else if (kind == "green") { base = Color (0.3f, 0.6f, 0.12f); border = Color (0.62f, 0.92f, 0.36f); }
	else if (kind == "danger") { base = Color (0.55f, 0.15f, 0.13f); border = Color (0.95f, 0.42f, 0.36f); }
	else if (kind == "ghost") { base = Color (0.1f, 0.13f, 0.22f); border = Color (0.25f, 0.32f, 0.5f); }
	else if (kind == "selected") { base = Color (0.85f, 0.42f, 0.08f); border = GOLD; }
	std::pair<const char *, StyleRef> states[4] = {
		{ "normal", sb (base, border, 8, 2, 8) },
		{ "hover", sb (base.lightened (0.14f), border.lightened (0.2f), 8, 2, 8) },
		{ "pressed", sb (base.darkened (0.2f), border, 8, 2, 8) },
		{ "disabled", sb (Color (0.12f, 0.13f, 0.18f), Color (0.24f, 0.26f, 0.32f), 8, 2, 8) },
	};
	for (auto &s : states)
	{
		s.second->margin[0] = margin_left;
		b.add_style (s.first, s.second);
	}
}

std::shared_ptr<Button> button (const std::string &text, const std::string &kind, int size)
{
	auto b = mk<Button> ();
	b->text = text;
	b->add_font_size ("font_size", size);
	b->add_font ("font", font_bold);
	b->cursor = 1;
	style_button (*b, kind);
	return b;
}

std::shared_ptr<Button> icon_button (const std::string &text, const std::string &icon_kind, const std::string &kind, int size, float height)
{
	auto b = button (text, kind, size);
	b->alignment = ALIGN_BEGIN;
	b->custom_min.y = height;
	style_button (*b, kind, 44.0f);
	CtrlRef ic = icon (icon_kind, 24);
	ic->pos = Vec2 (12, (height - 24.0f) * 0.5f);
	ic->offset[0] = 12;
	ic->offset[1] = (height - 24.0f) * 0.5f;
	ic->offset[2] = 36;
	ic->offset[3] = ic->offset[1] + 24;
	b->add_child (ic);
	return b;
}

CtrlRef icon (const std::string &kind, float size) { return mk<ResIcon> (kind, size); }

std::shared_ptr<HBoxContainer> hbox (int sep)
{
	auto h = mk<HBoxContainer> ();
	h->add_const ("separation", sep);
	h->mouse_filter = MOUSE_FILTER_PASS;
	return h;
}

std::shared_ptr<VBoxContainer> vbox (int sep)
{
	auto v = mk<VBoxContainer> ();
	v->add_const ("separation", sep);
	v->mouse_filter = MOUSE_FILTER_PASS;
	return v;
}

std::shared_ptr<PanelContainer> panel (Color bg, Color border, float margin, float radius)
{
	auto p = mk<PanelContainer> ();
	p->add_style ("panel", sb (bg, border, radius, 2, margin));
	return p;
}

std::shared_ptr<ProgressBar> progress (float height, Color color)
{
	auto pb = mk<ProgressBar> ();
	pb->show_percentage = false;
	pb->custom_min.y = height;
	pb->add_style ("fill", sb (color, color, 6, 0, 0));
	pb->mouse_filter = MOUSE_FILTER_IGNORE;
	return pb;
}

std::shared_ptr<HBoxContainer> cost_row (const Var &cost, const Var &colony, int size)
{
	auto h = hbox (10);
	bool any = false;
	for (auto &res : Defs::RES.arr ())
	{
		double amount = cost.get (res, 0.0).f ();
		if (amount <= 0.0) continue;
		any = true;
		auto item = hbox (3);
		item->add_child (icon (res.s (), (float) size + 3));
		bool enough = colony.empty () || colony ("resources").get (res, 0.0).f () + 0.001 >= amount;
		item->add_child (label (Fmt::num (amount), size, enough ? TEXT : RED, true));
		h->add_child (item);
	}
	if (!any) h->add_child (label (tr ("Gratuit"), size, DIM));
	return h;
}

std::shared_ptr<HBoxContainer> info_row (const std::string &icon_kind, const std::string &text, int size, Color color)
{
	auto h = hbox (6);
	h->add_child (icon (icon_kind, (float) size + 4));
	h->add_child (label (text, size, color));
	return h;
}

std::shared_ptr<VBoxContainer> req_lines (const Var &reqs, bool only_missing)
{
	auto v = vbox (2);
	for (auto &r : reqs.arr ())
	{
		if (only_missing && r ("ok").b ()) continue;
		v->add_child (label ((r ("ok").b () ? "✔ " : "✖ ") + r ("text").s (), 13, r ("ok").b () ? GREEN.lightened (0.3f) : RED));
	}
	return v;
}

std::shared_ptr<HBoxContainer> section (const std::string &text, const std::string &icon_kind, int size)
{
	auto h = hbox (6);
	h->add_child (icon (icon_kind, (float) size + 5));
	h->add_child (label (text, size, ACCENT, true));
	return h;
}

std::shared_ptr<SpinBox> spin (float max_value, float value, float width)
{
	auto sp = mk<SpinBox> ();
	sp->min_value = 0;
	sp->max_value = std::max (0.0f, max_value);
	sp->step = 1;
	sp->rounded = true;
	sp->set_value (std::clamp (value, 0.0f, sp->max_value), false);
	sp->custom_min.x = width;
	sp->edit->select_all_on_focus = true;
	return sp;
}

void clear (Control &node) { node.clear_children (); }

CtrlRef spacer (float w, float h)
{
	auto c = mk<Control> ();
	c->custom_min = Vec2 (w, h);
	c->mouse_filter = MOUSE_FILTER_IGNORE;
	return c;
}

Color kind_color (const std::string &k)
{
	if (k == "error") return RED;
	if (k == "build" || k == "ship") return CYAN;
	if (k == "research") return PURPLE;
	if (k == "combat" || k == "raid") return ACCENT;
	if (k == "fleet" || k == "quest" || k == "colony") return GOLD;
	if (k == "explore") return GREEN.lightened (0.2f);
	if (k == "empire") return PURPLE;
	if (k == "watch") return CYAN;
	return DIM;
}

std::string kind_icon (const std::string &k)
{
	if (k == "error") return "warning";
	if (k == "build") return "hammer";
	if (k == "ship" || k == "fleet") return "rocket";
	if (k == "research") return "research";
	if (k == "combat" || k == "raid") return "attack";
	if (k == "quest") return "star";
	if (k == "explore") return "drone";
	if (k == "colony" || k == "empire") return "galaxy";
	if (k == "watch") return "explore";
	return "info";
}

Color var_color (const Var &v)
{
	if (!v.is_arr () || v.size () < 3) return Color (1, 1, 1, 1);
	return Color (v.at (0).f (), v.at (1).f (), v.at (2).f (), v.size () > 3 ? v.at (3).f () : 1.0f);
}
}

// ---------------------------------------------------------------- ResIcon

ResIcon::ResIcon (const std::string &k, float s) : kind (k)
{
	cls = "ResIcon";
	custom_min = Vec2 (s, s);
	size = Vec2 (s, s);
	mouse_filter = MOUSE_FILTER_IGNORE;
	size_h = SIZE_SHRINK_CENTER;
	size_v = SIZE_SHRINK_CENTER;
}

void ResIcon::draw ()
{
	Vec2 sz = size;
	auto P = [&] (std::initializer_list<std::pair<float, float>> pts) {
		std::vector<Vec2> out;
		for (auto &p : pts) out.push_back (Vec2 (p.first * sz.x, p.second * sz.y));
		return out;
	};
	auto poly = [&] (const std::vector<Vec2> &pv, Color c, bool outline = true) {
		Canvas::polygon (pv, c);
		if (outline) Canvas::polyline (pv, Color (0, 0, 0, 0.45f), std::max (1.0f, sz.x / 18.0f), true);
	};
	auto circle = [&] (float cx, float cy, float r, Color c) { Canvas::circle (Vec2 (cx * sz.x, cy * sz.y), r * sz.x, c); };
	auto ring = [&] (float cx, float cy, float r, Color c, float w) { Canvas::arc (Vec2 (cx * sz.x, cy * sz.y), r * sz.x, 0, TAU_F, 32, c, w * sz.x); };
	auto line = [&] (float ax, float ay, float bx, float by, Color c, float w) { Canvas::line (Vec2 (ax * sz.x, ay * sz.y), Vec2 (bx * sz.x, by * sz.y), c, w * sz.x); };
	auto rc = [] (const char *r) { return UI::var_color (Defs::RES_INFO (r) ("color")); };
	const std::string &k = kind;
	if (k == "metal")
	{
		Color g = rc ("metal");
		for (auto off : { std::pair<float, float> (0.3f, -0.26f), std::pair<float, float> (0.0f, 0.0f) })
		{
			float ox = off.first, oy = off.second;
			poly (P ({ { 0.05f + ox, 0.62f + oy }, { 0.6f + ox, 0.62f + oy }, { 0.6f + ox, 0.88f + oy }, { 0.05f + ox, 0.88f + oy } }), g.darkened (0.25f));
			poly (P ({ { 0.17f + ox, 0.46f + oy }, { 0.7f + ox, 0.46f + oy }, { 0.6f + ox, 0.62f + oy }, { 0.05f + ox, 0.62f + oy } }), g.lightened (0.25f));
			poly (P ({ { 0.6f + ox, 0.62f + oy }, { 0.7f + ox, 0.46f + oy }, { 0.7f + ox, 0.72f + oy }, { 0.6f + ox, 0.88f + oy } }), g.darkened (0.45f));
		}
	}
	else if (k == "crystal")
	{
		Color c = rc ("crystal");
		poly (P ({ { 0.28f, 0.14f }, { 0.72f, 0.14f }, { 0.92f, 0.38f }, { 0.08f, 0.38f } }), c.lightened (0.45f));
		poly (P ({ { 0.08f, 0.38f }, { 0.92f, 0.38f }, { 0.5f, 0.94f } }), c);
		line (0.5f, 0.94f, 0.32f, 0.38f, c.darkened (0.3f), 0.04f);
		line (0.5f, 0.94f, 0.68f, 0.38f, c.darkened (0.3f), 0.04f);
	}
	else if (k == "hydrogen")
	{
		Color c = rc ("hydrogen");
		poly (P ({ { 0.24f, 0.3f }, { 0.76f, 0.3f }, { 0.8f, 0.4f }, { 0.8f, 0.86f }, { 0.72f, 0.94f }, { 0.28f, 0.94f }, { 0.2f, 0.86f }, { 0.2f, 0.4f } }), c);
		poly (P ({ { 0.36f, 0.1f }, { 0.64f, 0.1f }, { 0.64f, 0.3f }, { 0.36f, 0.3f } }), c.darkened (0.35f));
		poly (P ({ { 0.2f, 0.52f }, { 0.8f, 0.52f }, { 0.8f, 0.66f }, { 0.2f, 0.66f } }), c.lightened (0.4f), false);
	}
	else if (k == "biomass")
	{
		Color c = rc ("biomass");
		std::vector<Vec2> pts;
		for (int i = 0; i < 16; i++)
		{
			float t = TAU_F * i / 16.0f;
			Vec2 v (std::cos (t) * 0.42f, std::sin (t) * 0.22f);
			float a = -PI_F / 4.0f;
			Vec2 r (v.x * std::cos (a) - v.y * std::sin (a), v.x * std::sin (a) + v.y * std::cos (a));
			pts.push_back (Vec2 ((0.5f + r.x) * sz.x, (0.5f + r.y) * sz.y));
		}
		poly (pts, c);
		line (0.22f, 0.78f, 0.78f, 0.22f, c.darkened (0.4f), 0.05f);
	}
	else if (k == "energy") poly (P ({ { 0.6f, 0.04f }, { 0.16f, 0.56f }, { 0.44f, 0.56f }, { 0.34f, 0.96f }, { 0.84f, 0.4f }, { 0.56f, 0.4f }, { 0.7f, 0.04f } }), rc ("energy"));
	else if (k == "colons")
	{
		Color c (0.92f, 0.93f, 0.98f);
		circle (0.5f, 0.3f, 0.17f, c);
		poly (P ({ { 0.16f, 0.92f }, { 0.2f, 0.68f }, { 0.34f, 0.54f }, { 0.66f, 0.54f }, { 0.8f, 0.68f }, { 0.84f, 0.92f } }), c);
	}
	else if (k == "time")
	{
		ring (0.5f, 0.52f, 0.38f, UI::TEXT, 0.09f);
		line (0.5f, 0.52f, 0.5f, 0.28f, UI::TEXT, 0.08f);
		line (0.5f, 0.52f, 0.68f, 0.6f, UI::TEXT, 0.08f);
	}
	else if (k == "hammer" || k == "build")
	{
		poly (P ({ { 0.42f, 0.44f }, { 0.54f, 0.44f }, { 0.54f, 0.95f }, { 0.42f, 0.95f } }), Color (0.75f, 0.55f, 0.35f));
		poly (P ({ { 0.18f, 0.14f }, { 0.8f, 0.14f }, { 0.86f, 0.26f }, { 0.8f, 0.44f }, { 0.18f, 0.44f } }), Color (0.78f, 0.82f, 0.9f));
	}
	else if (k == "drone")
	{
		Color c (1.0f, 0.82f, 0.3f);
		for (auto p : { std::pair<float, float> (0.2f, 0.22f), { 0.8f, 0.22f }, { 0.2f, 0.78f }, { 0.8f, 0.78f } })
		{
			line (p.first, p.second, 0.5f, 0.5f, Color (0.7f, 0.72f, 0.8f), 0.07f);
			ring (p.first, p.second, 0.14f, c, 0.06f);
		}
		circle (0.5f, 0.5f, 0.18f, c);
	}
	else if (k == "lock")
	{
		ring (0.5f, 0.42f, 0.2f, Color (0.8f, 0.82f, 0.9f), 0.08f);
		poly (P ({ { 0.22f, 0.45f }, { 0.78f, 0.45f }, { 0.78f, 0.92f }, { 0.22f, 0.92f } }), Color (0.95f, 0.75f, 0.3f));
	}
	else if (k == "up") poly (P ({ { 0.5f, 0.06f }, { 0.92f, 0.5f }, { 0.66f, 0.5f }, { 0.66f, 0.94f }, { 0.34f, 0.94f }, { 0.34f, 0.5f }, { 0.08f, 0.5f } }), UI::GREEN.lightened (0.3f));
	else if (k == "repair")
	{
		line (0.22f, 0.8f, 0.62f, 0.4f, Color (0.8f, 0.84f, 0.92f), 0.14f);
		ring (0.68f, 0.32f, 0.18f, Color (0.8f, 0.84f, 0.92f), 0.1f);
	}
	else if (k == "demolish")
	{
		line (0.2f, 0.2f, 0.8f, 0.8f, UI::RED, 0.14f);
		line (0.8f, 0.2f, 0.2f, 0.8f, UI::RED, 0.14f);
	}
	else if (k == "info")
	{
		circle (0.5f, 0.5f, 0.44f, UI::CYAN.darkened (0.2f));
		poly (P ({ { 0.43f, 0.42f }, { 0.57f, 0.42f }, { 0.57f, 0.8f }, { 0.43f, 0.8f } }), UI::TEXT, false);
		circle (0.5f, 0.27f, 0.08f, UI::TEXT);
	}
	else if (k == "warning")
	{
		poly (P ({ { 0.5f, 0.06f }, { 0.95f, 0.9f }, { 0.05f, 0.9f } }), UI::GOLD);
		poly (P ({ { 0.45f, 0.32f }, { 0.55f, 0.32f }, { 0.53f, 0.64f }, { 0.47f, 0.64f } }), Color (0.1f, 0.1f, 0.1f), false);
		circle (0.5f, 0.76f, 0.055f, Color (0.1f, 0.1f, 0.1f));
	}
	else if (k == "attack")
	{
		line (0.15f, 0.85f, 0.85f, 0.15f, Color (0.85f, 0.88f, 0.95f), 0.1f);
		line (0.15f, 0.15f, 0.85f, 0.85f, Color (0.85f, 0.88f, 0.95f), 0.1f);
		line (0.28f, 0.62f, 0.38f, 0.72f, UI::ACCENT, 0.16f);
		line (0.72f, 0.62f, 0.62f, 0.72f, UI::ACCENT, 0.16f);
	}
	else if (k == "shield") poly (P ({ { 0.5f, 0.06f }, { 0.88f, 0.2f }, { 0.82f, 0.62f }, { 0.5f, 0.94f }, { 0.18f, 0.62f }, { 0.12f, 0.2f } }), UI::CYAN.darkened (0.15f));
	else if (k == "rocket")
	{
		poly (P ({ { 0.5f, 0.04f }, { 0.68f, 0.3f }, { 0.68f, 0.72f }, { 0.32f, 0.72f }, { 0.32f, 0.3f } }), Color (0.9f, 0.92f, 0.98f));
		poly (P ({ { 0.32f, 0.5f }, { 0.14f, 0.8f }, { 0.32f, 0.72f } }), UI::ACCENT);
		poly (P ({ { 0.68f, 0.5f }, { 0.86f, 0.8f }, { 0.68f, 0.72f } }), UI::ACCENT);
		poly (P ({ { 0.4f, 0.72f }, { 0.6f, 0.72f }, { 0.5f, 0.96f } }), UI::GOLD);
		circle (0.5f, 0.36f, 0.08f, UI::CYAN);
	}
	else if (k == "star")
	{
		std::vector<Vec2> pts;
		for (int i = 0; i < 10; i++)
		{
			float r = i % 2 == 0 ? 0.46f : 0.2f;
			float t = -PI_F / 2 + TAU_F * i / 10.0f;
			pts.push_back (Vec2 ((0.5f + std::cos (t) * r) * sz.x, (0.54f + std::sin (t) * r) * sz.y));
		}
		poly (pts, UI::GOLD);
	}
	else if (k == "report")
	{
		poly (P ({ { 0.08f, 0.22f }, { 0.92f, 0.22f }, { 0.92f, 0.8f }, { 0.08f, 0.8f } }), Color (0.9f, 0.92f, 0.98f));
		line (0.1f, 0.25f, 0.5f, 0.56f, Color (0.4f, 0.45f, 0.6f), 0.07f);
		line (0.9f, 0.25f, 0.5f, 0.56f, Color (0.4f, 0.45f, 0.6f), 0.07f);
	}
	else if (k == "galaxy")
	{
		circle (0.5f, 0.5f, 0.26f, UI::ACCENT);
		Canvas::arc (sz * 0.5f, sz.x * 0.44f, -0.4f, PI_F - 0.1f, 24, UI::GOLD, sz.x * 0.07f);
	}
	else if (k == "research")
	{
		poly (P ({ { 0.38f, 0.06f }, { 0.62f, 0.06f }, { 0.6f, 0.38f }, { 0.9f, 0.9f }, { 0.1f, 0.9f }, { 0.4f, 0.38f } }), Color (0.85f, 0.9f, 1.0f));
		poly (P ({ { 0.26f, 0.62f }, { 0.74f, 0.62f }, { 0.9f, 0.9f }, { 0.1f, 0.9f } }), UI::PURPLE);
	}
	else if (k == "menu")
	{
		for (float y : { 0.25f, 0.5f, 0.75f }) line (0.15f, y, 0.85f, y, UI::TEXT, 0.1f);
	}
	else if (k == "explore")
	{
		ring (0.44f, 0.44f, 0.28f, UI::TEXT, 0.1f);
		line (0.64f, 0.64f, 0.9f, 0.9f, UI::TEXT, 0.13f);
	}
	else if (k == "terraform")
	{
		poly (P ({ { 0.5f, 0.95f }, { 0.14f, 0.5f }, { 0.5f, 0.05f }, { 0.86f, 0.5f } }), UI::GREEN);
		line (0.5f, 0.9f, 0.5f, 0.2f, UI::GREEN.darkened (0.4f), 0.06f);
	}
	else circle (0.5f, 0.5f, 0.4f, UI::DIM);
}
