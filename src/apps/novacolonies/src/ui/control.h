// control.h -- un petit équivalent des Control de Godot, pour porter l'interface du jeu presque ligne à ligne :
// mise en page par ancres et décalages ou par conteneurs (tailles minimales, drapeaux de taille, rapport
// d'étirement), thème (StyleBoxFlat, polices, couleurs) et surcharges par contrôle, entrées (survol, appui, capture,
// propagation aux parents, filtre souris), infobulles. Coordonnées logiques (voir canvas.h).
#pragma once
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "ui/canvas.h"
#include "view/input.h"

struct Control;
using CtrlRef = std::shared_ptr<Control>;

enum { SIZE_SHRINK_BEGIN = 0, SIZE_FILL = 1, SIZE_EXPAND = 2, SIZE_EXPAND_FILL = 3, SIZE_SHRINK_CENTER = 4, SIZE_SHRINK_END = 8 };
enum { MOUSE_FILTER_STOP = 0, MOUSE_FILTER_PASS = 1, MOUSE_FILTER_IGNORE = 2 };
enum { ALIGN_BEGIN = 0, ALIGN_CENTER = 1, ALIGN_END = 2, ALIGN_FILL = 3 };	// HORIZONTAL_ALIGNMENT_* / VERTICAL_*
enum { GROW_BEGIN = 0, GROW_END = 1, GROW_BOTH = 2 };
enum Preset {
	PRESET_TOP_LEFT, PRESET_TOP_RIGHT, PRESET_BOTTOM_LEFT, PRESET_BOTTOM_RIGHT, PRESET_CENTER_LEFT, PRESET_CENTER_TOP,
	PRESET_CENTER_RIGHT, PRESET_CENTER_BOTTOM, PRESET_CENTER, PRESET_LEFT_WIDE, PRESET_TOP_WIDE, PRESET_RIGHT_WIDE,
	PRESET_BOTTOM_WIDE, PRESET_VCENTER_WIDE, PRESET_HCENTER_WIDE, PRESET_FULL_RECT
};

// le thème du jeu (ui.gd : UI.theme ()) et ses clés
struct Theme
{
	FontRef font, font_bold, font_title;
	int font_size = 16;
	std::map<std::string, StyleRef> styles;	// « Classe/nom »
	std::map<std::string, Color> colors;	// « Classe/nom »
	std::map<std::string, int> consts;	// « Classe/nom »
	StyleRef style (const std::string &cls, const std::string &name) const;
	Color color (const std::string &cls, const std::string &name, Color def) const;
	int constant (const std::string &cls, const std::string &name, int def) const;
};
extern Theme g_theme;

struct Control : std::enable_shared_from_this<Control>
{
	std::string name;
	const char *cls = "Control";	// classe du thème
	Control *parent = nullptr;
	std::vector<CtrlRef> children;
	bool freed = false;

	// mise en page
	float anchor[4] = { 0, 0, 0, 0 };	// gauche, haut, droite, bas
	float offset[4] = { 0, 0, 0, 0 };
	int grow_h = GROW_END, grow_v = GROW_END;
	Vec2 custom_min;
	int size_h = SIZE_FILL, size_v = SIZE_FILL;
	float stretch_ratio = 1;
	Vec2 pos, size;			// résultat (repère du parent)
	Vec2 scale = Vec2 (1, 1), pivot;
	float rotation = 0;
	bool visible = true;
	bool clip_contents = false;
	bool top_level = false;		// positionné dans le repère de la racine
	Color modulate = Color (1, 1, 1, 1), self_modulate = Color (1, 1, 1, 1);
	int mouse_filter = MOUSE_FILTER_STOP;
	std::string tooltip;
	int cursor = 0;			// 1 : main (CURSOR_POINTING_HAND)

	// surcharges du thème
	std::map<std::string, StyleRef> style_over;
	std::map<std::string, Color> color_over;
	std::map<std::string, int> const_over;
	std::map<std::string, int> font_size_over;
	std::map<std::string, FontRef> font_over;

	// signaux
	std::function<void (const InputEvent &)> on_gui_input;
	std::function<void ()> on_mouse_entered, on_mouse_exited, on_resized, on_visibility_changed;
	std::function<void (Control &)> custom_draw;		// _draw ()
	std::function<void (Control &, float)> process;		// _process ()
	bool hovered = false;
	bool pressed_inside = false;

	virtual ~Control () {}
	// taille minimale : custom_minimum_size et celle du contenu
	Vec2 get_combined_minimum_size ();
	virtual Vec2 content_min () { return Vec2 (); }
	virtual void fit_children ();		// place les enfants (non conteneur : ancres)
	virtual void draw () {}			// avant les enfants
	virtual void draw_after () {}		// après les enfants
	virtual bool gui_input (const InputEvent &e);	// vrai : pris
	virtual bool has_point (Vec2 local) const { return local.x >= 0 && local.y >= 0 && local.x < size.x && local.y < size.y; }
	virtual bool is_container () const { return false; }
	virtual void prerender () {}		// rendu hors écran avant le dessin de l'interface (vues 3D)

	StyleRef style (const std::string &n) const;
	Color color (const std::string &n, Color def = Color (1, 1, 1, 1)) const;
	int constant (const std::string &n, int def) const;
	int font_size (const std::string &n = "font_size") const;
	FontRef font (const std::string &n = "font") const;
	void add_style (const std::string &n, StyleRef s) { style_over[n] = std::move (s); }
	void add_color (const std::string &n, Color c) { color_over[n] = c; }
	void add_const (const std::string &n, int v) { const_over[n] = v; }
	void add_font_size (const std::string &n, int v) { font_size_over[n] = v; }
	void add_font (const std::string &n, FontRef f) { font_over[n] = std::move (f); }

	void add_child (const CtrlRef &c);
	void move_child (const CtrlRef &c, int index);
	void remove_child (Control *c);
	void clear_children ();
	void queue_free () { freed = true; visible = false; }
	CtrlRef ref () { return shared_from_this (); }
	bool is_visible_in_tree () const;
	void show () { set_visible (true); }
	void hide () { set_visible (false); }
	void set_visible (bool v);
	Vec2 global_position () const;
	Rect2 global_rect () const { return Rect2 (global_position (), size); }
	Vec2 to_local (Vec2 global) const { return global - global_position (); }
	void set_position (Vec2 p);
	void set_size (Vec2 s);
	void set_global_position (Vec2 p);
	void set_anchors_preset (Preset p, bool keep_offsets = true);
	void set_anchors_and_offsets_preset (Preset p, float margin = 0);
	void set_offsets_preset (Preset p, float margin = 0);
	void accept_event ();
	void queue_redraw () {}
	void grab_focus ();
	bool has_focus () const;
	Control *find_by_name (const std::string &n);
};

template <typename T, typename... Args> std::shared_ptr<T> mk (Args &&... a) { return std::make_shared<T> (std::forward<Args> (a)...); }

// ---------------------------------------------------------------- conteneurs

struct Container : Control
{
	Container () { cls = "Container"; mouse_filter = MOUSE_FILTER_PASS; }
	bool is_container () const override { return true; }
	void fit_child (Control &c, const Rect2 &r);	// place un enfant dans r selon ses drapeaux de taille
};

struct BoxContainer : Container
{
	bool vertical = false;
	int alignment = ALIGN_BEGIN;
	Vec2 content_min () override;
	void fit_children () override;
};
struct VBoxContainer : BoxContainer { VBoxContainer () { vertical = true; cls = "VBoxContainer"; } };
struct HBoxContainer : BoxContainer { HBoxContainer () { vertical = false; cls = "HBoxContainer"; } };

struct MarginContainer : Container
{
	MarginContainer () { cls = "MarginContainer"; }
	Vec2 content_min () override;
	void fit_children () override;
};

struct CenterContainer : Container
{
	CenterContainer () { cls = "CenterContainer"; }
	Vec2 content_min () override;
	void fit_children () override;
};

struct PanelContainer : Container
{
	PanelContainer () { cls = "PanelContainer"; mouse_filter = MOUSE_FILTER_STOP; }
	Vec2 content_min () override;
	void fit_children () override;
	void draw () override;
};

struct GridContainer : Container
{
	int columns = 1;
	GridContainer () { cls = "GridContainer"; }
	Vec2 content_min () override;
	void fit_children () override;
};

struct ScrollContainer : Container
{
	float scroll_v = 0, scroll_h = 0;
	bool horizontal_enabled = false;
	bool vscroll_visible = false;
	bool dragging_bar = false;
	float drag_start = 0, drag_scroll = 0;
	ScrollContainer () { cls = "ScrollContainer"; mouse_filter = MOUSE_FILTER_PASS; clip_contents = true; }
	Vec2 content_min () override;
	void fit_children () override;
	void draw_after () override;
	bool gui_input (const InputEvent &e) override;
	float max_scroll () const;
	void ensure_visible (Control *c);
};

// ---------------------------------------------------------------- widgets

struct Panel : Control
{
	Panel () { cls = "Panel"; }
	void draw () override;
};

struct ColorRect : Control
{
	Color color = Color (1, 1, 1, 1);
	ColorRect () { cls = "ColorRect"; }
	void draw () override;
};

struct Label : Control
{
	std::string text;
	int h_align = ALIGN_BEGIN, v_align = ALIGN_BEGIN;
	bool autowrap = false;
	bool clip_text = false;
	int max_lines = -1;
	float visible_ratio = 1.0f;
	Label () { cls = "Label"; mouse_filter = MOUSE_FILTER_IGNORE; size_v = SIZE_SHRINK_CENTER; size_h = SIZE_FILL; }
	Vec2 content_min () override;
	void draw () override;
	std::vector<std::string> lines (float width);
	void set_text (const std::string &t) { text = t; }
};

struct TextureRect : Control
{
	TexRef texture;
	unsigned gl_tex = 0;		// texture GL directe (rendu hors écran : origine en bas, dessinée retournée en y)
	bool expand = false;		// EXPAND_IGNORE_SIZE
	int stretch = 0;		// 0 STRETCH_SCALE, 1 KEEP_ASPECT_CENTERED, 2 KEEP_ASPECT_COVERED
	TextureRect () { cls = "TextureRect"; mouse_filter = MOUSE_FILTER_PASS; }
	Vec2 content_min () override;
	void draw () override;
};

struct Button : Control
{
	std::string text;
	TexRef icon;
	int alignment = ALIGN_CENTER;
	bool disabled = false;
	bool toggle_mode = false;
	bool button_pressed = false;	// état d'un bouton à bascule
	bool flat = false;
	bool held = false;		// appuyé (souris tenue dessus)
	bool clip_text = false;
	bool autowrap = false;
	std::function<void ()> on_pressed;
	std::function<void (bool)> on_toggled;
	std::function<void ()> on_button_down, on_button_up;
	Button () { cls = "Button"; size_v = SIZE_FILL; }
	Vec2 content_min () override;
	void draw () override;
	bool gui_input (const InputEvent &e) override;
	std::string state () const;		// normal, hover, pressed, disabled
	void set_disabled (bool d) { disabled = d; }
};

struct ProgressBar : Control
{
	float min_value = 0, max_value = 100, value = 0;
	bool show_percentage = true;
	ProgressBar () { cls = "ProgressBar"; mouse_filter = MOUSE_FILTER_STOP; }
	Vec2 content_min () override;
	void draw () override;
	void set_value (float v) { value = std::max (min_value, std::min (max_value, v)); }
};

struct HSlider : Control
{
	float min_value = 0, max_value = 100, step = 1, value = 0;
	bool dragging = false;
	std::function<void (float)> on_value_changed;
	std::function<void (bool)> on_drag_ended;
	HSlider () { cls = "HSlider"; }
	Vec2 content_min () override { return Vec2 (16, 16); }
	void draw () override;
	bool gui_input (const InputEvent &e) override;
	void set_value (float v, bool emit = true);
};

struct LineEdit : Control
{
	std::string text, placeholder;
	bool editable = true;
	bool select_all_on_focus = false;
	int max_length = 0;
	size_t caret = 0;
	bool all_selected = false;
	int h_align = ALIGN_BEGIN;
	std::function<void (const std::string &)> on_text_changed, on_text_submitted;
	std::function<void ()> on_focus_exited;
	LineEdit () { cls = "LineEdit"; cursor = 2; }
	Vec2 content_min () override;
	void draw () override;
	bool gui_input (const InputEvent &e) override;
};

struct SpinBox : Control
{
	float min_value = 0, max_value = 100, step = 1, value = 0;
	float arrow_step = 0;		// custom_arrow_step (0 : step)
	bool rounded = true;
	std::string prefix, suffix;
	std::shared_ptr<LineEdit> edit;
	std::function<void (float)> on_value_changed;
	SpinBox ();
	Vec2 content_min () override;
	void fit_children () override;
	void draw_after () override;
	bool gui_input (const InputEvent &e) override;
	void set_value (float v, bool emit = true);
	void sync_text ();
};

struct OptionButton : Button
{
	std::vector<std::string> items;
	std::vector<int> ids;
	int selected = -1;
	std::function<void (int)> on_item_selected;
	OptionButton ();
	void add_item (const std::string &t, int id = -1) { items.push_back (t); ids.push_back (id < 0 ? (int) ids.size () : id); if (selected < 0) select (0); }
	void select (int i) { selected = i; if (i >= 0 && i < (int) items.size ()) text = items[i]; }
	Vec2 content_min () override;
	void draw () override;
};

struct Separator : Control
{
	bool vertical = false;
	Separator (bool v = false) : vertical (v) { cls = v ? "VSeparator" : "HSeparator"; mouse_filter = MOUSE_FILTER_IGNORE; }
	Vec2 content_min () override;
	void draw () override;
};

// ---------------------------------------------------------------- la racine de l'interface

namespace UIRoot {
Control &root ();				// plein écran (taille logique)
void set_size (Vec2 logical);
void layout ();					// tailles et positions de tout l'arbre
void draw ();
void prerender ();				// prerender () des contrôles visibles
bool input (const InputEvent &e);		// vrai : pris par l'interface (pas pour la scène 3D)
bool hovered (Vec2 logical);			// gui_get_hovered_control () != null
void process (float delta);
Control *focus ();
void set_focus (Control *c);
void popup_menu (Control *owner, Rect2 at, const std::vector<std::string> &items, std::function<void (int)> chosen);
float scale ();					// pixels par unité logique
}
