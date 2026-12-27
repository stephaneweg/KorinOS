// windows.h -- les fenêtres modales du jeu (portées de scripts/ui/*_window.gd) sur la base GameWindow
// (game_window.gd : titre, bouton fermer, zone de contenu « body »).
#pragma once
#include "ui/hud_parts.h"

struct GameWindow : PanelContainer
{
	HudImpl *hud = nullptr;
	std::shared_ptr<VBoxContainer> body;
	std::shared_ptr<Label> title_label;
	std::function<void ()> on_closed;
	GameWindow (const std::string &title_text, Vec2 min_size);
	virtual void open ();
	void close_window ();
	virtual void refresh () {}	// reconstruit le contenu
	virtual void tick () {}		// mise à jour légère (~4 fois par seconde)
};

std::shared_ptr<GameWindow> make_research_window ();
std::shared_ptr<GameWindow> make_shipyard_window ();
std::shared_ptr<GameWindow> make_galaxy_window ();
std::shared_ptr<GameWindow> make_reports_window ();
std::shared_ptr<GameWindow> make_menu_window ();
std::shared_ptr<GameWindow> make_welcome_window ();
std::shared_ptr<GameWindow> make_debug_window ();
std::shared_ptr<GameWindow> make_energy_window ();
std::shared_ptr<GameWindow> make_empires_window ();
std::shared_ptr<GameWindow> make_credits_window ();
void welcome_set_summary (GameWindow *w, const Var &summary);
void galaxy_select_planet (GameWindow *w, long id);
