// hud_parts.h -- les panneaux du HUD (portés de scripts/ui/*.gd) et la classe Hud complète.
#pragma once
#include <map>
#include "app/main_scene.h"
#include "ui/hud.h"
#include "ui/ui.h"

struct HudImpl;

// petites aides de mise en page (position et taille d'un enfant hors conteneur, comme .position / .size de Godot)
void place_at (Control &c, float x, float y, float w = -1, float h = -1);

struct TopBar : PanelContainer
{
	struct Chip { std::shared_ptr<Label> amount, rate; std::shared_ptr<HBoxContainer> box; };
	std::map<std::string, Chip> chips;
	std::function<void ()> energy_pressed;
	void build ();
	CtrlRef chip_box (const std::string &kind) { return chips.count (kind) ? chips[kind].box : nullptr; }
	void update ();
};

struct StatusPanel : VBoxContainer
{
	HudImpl *hud = nullptr;
	std::shared_ptr<Label> research_label, raid_label, work_label;
	std::shared_ptr<ProgressBar> research_bar;
	std::shared_ptr<PanelContainer> raid_panel;
	void build ();
	void update ();
};

struct SideMenu : VBoxContainer
{
	HudImpl *hud = nullptr;
	std::shared_ptr<OptionButton> colony_select;
	std::shared_ptr<Label> badge;
	void build ();
	void refresh_colonies ();
	void update ();
};

struct QuestPanel : PanelContainer
{
	std::shared_ptr<VBoxContainer> list;
	std::shared_ptr<Button> toggle;
	std::string sig;
	void build ();
	void update ();
	static std::string progress_text (const Var &q);
};

struct Toasts : VBoxContainer
{
	static constexpr int MAX_TOASTS = 5;
	void push (const std::string &text, const std::string &kind = "info");
};

struct WorldOverlay : Control
{
	HudImpl *hud = nullptr;
	StyleRef bg, fill;
	WorldOverlay ();
	void draw () override;
	void bar (Vec2 center, float frac, const std::string &text, Color col);
};

struct BuildBar : PanelContainer
{
	HudImpl *hud = nullptr;
	Vec2 card_size = Vec2 (122, 122);
	std::map<std::string, std::shared_ptr<Button>> tabs;
	std::shared_ptr<HBoxContainer> cards_box;
	std::string category = "production";
	struct Card { std::shared_ptr<Button> button; std::shared_ptr<TextureRect> thumb; std::shared_ptr<Label> count; CtrlRef lock; };
	std::map<std::string, Card> cards;
	std::vector<std::string> card_order;
	std::string placing_shown = "?";
	void build ();
	void set_category (const std::string &cat);
	CtrlRef make_card (const std::string &type);
	void on_thumbs ();
	void update ();
	CtrlRef tutorial_target (const std::string &type);
	void on_card (const std::string &type);
};

struct TilePanel : PanelContainer
{
	HudImpl *hud = nullptr;
	std::string key;
	std::shared_ptr<VBoxContainer> v;
	std::shared_ptr<ProgressBar> job_bar;
	std::shared_ptr<Label> job_label;
	std::string sig;
	std::shared_ptr<Button> explore_button;
	void build ();
	void show_for (const std::string &k);
	std::string signature (const Var &c, const Var &t);
	void refresh ();
	void tick ();
};

struct BuildingPanel : PanelContainer
{
	HudImpl *hud = nullptr;
	std::string key;
	std::shared_ptr<VBoxContainer> v;
	std::shared_ptr<ProgressBar> job_bar;
	std::shared_ptr<Label> job_label;
	std::string sig;
	bool show_deps = false;
	void build ();
	void show_for (const std::string &k);
	Var building (const Var &c);
	void refresh ();
	CtrlRef deps_box (const std::string &type, const Var &c);
	void tick ();
};

// vignettes des bâtiments et vaisseaux (rendues une fois)
namespace Thumbnails {
void render_pending (int budget);	// rend quelques vignettes par image
unsigned get (const std::string &key);	// texture GL (0 : pas encore)
extern std::function<void ()> updated;
}

struct GameWindow;
struct BattleCinematic;
struct TutorialGuide;

struct HudImpl : Hud
{
	std::shared_ptr<Control> root;
	std::shared_ptr<WorldOverlay> overlay;
	std::shared_ptr<TopBar> top_bar;
	std::shared_ptr<QuestPanel> quests;
	std::shared_ptr<StatusPanel> status;
	std::shared_ptr<SideMenu> side;
	std::shared_ptr<TilePanel> tile_panel;
	std::shared_ptr<BuildingPanel> building_panel;
	std::shared_ptr<BuildBar> build_bar;
	std::shared_ptr<Toasts> toasts;
	std::shared_ptr<ColorRect> dim;
	std::shared_ptr<PanelContainer> hint;
	std::shared_ptr<Label> hint_label;
	CtrlRef camera_panel;
	std::map<std::string, std::shared_ptr<GameWindow>> windows;
	std::vector<std::string> window_order;
	std::shared_ptr<BattleCinematic> cinematic;
	std::shared_ptr<TutorialGuide> tutorial;
	std::shared_ptr<struct SplashScreen> splash;
	std::shared_ptr<PanelContainer> pillage_banner;
	int pillage_serial = 0;
	double slow_t = 0;
	int colony_count = 0;
	Control *windows_root = nullptr;

	void ready ();
	void build_layout ();
	void build_windows ();
	void place (const CtrlRef &c, Preset preset, Vec2 pos, int grow_h = GROW_END, int grow_v = GROW_END, Control *parent = nullptr);
	void anchor (Control &c, Preset preset, Vec2 pos, int grow_h = GROW_END, int grow_v = GROW_END);
	void add_window (const std::string &id, std::shared_ptr<GameWindow> w);
	CtrlRef camera_controls ();
	void place_guide (const CtrlRef &bubble);
	void update_guide (Control &bubble, bool shown);
	void on_tick ();
	void on_global_changed ();
	std::pair<std::string, std::string> selection_keys (const std::string &key);
	bool any_window_open ();
	void show_welcome (const Var &summary);
	void on_window_closed ();
	void end_pillage ();
	GameWindow *window (const std::string &id) { auto it = windows.find (id); return it == windows.end () ? nullptr : it->second.get (); }

	// Hud
	void show_selection (const std::string &key) override;
	void refresh_selection () override;
	void on_placement_changed (const std::string &type) override;
	void on_move_changed (long bid) override;
	void on_colony_switched () override;
	void toggle_menu () override;
	void toggle_debug () override;
	void refresh_menu () override;
	void open_window (const std::string &id) override;
	void close_windows () override;
	void play_battle (const Var &battle) override;
	void show_pillage_banner (const Var &battle, float duration) override;
	void select_planet (long id) override;
	void show_splash (bool hold, std::function<void ()> finished) override;
	bool input (const InputEvent &e) override;
	bool hovered (Vec2 p) override;
	void process (float delta) override;
	void prepare (int w, int h) override;
	void draw (int w, int h) override;
	bool text_focused () override;
};

extern HudImpl *g_hud;
