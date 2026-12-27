// hud.h -- l'interface du jeu (porté de scripts/ui/hud.gd) : ce que la scène principale lui demande.
#pragma once
#include <functional>
#include <string>
#include "core/common.h"
#include "view/input.h"

struct MainScene;

struct Hud
{
	MainScene *main = nullptr;
	virtual ~Hud () {}
	virtual void show_selection (const std::string &key) = 0;
	virtual void refresh_selection () = 0;
	virtual void on_placement_changed (const std::string &type) = 0;
	virtual void on_move_changed (long bid) = 0;
	virtual void on_colony_switched () = 0;
	virtual void toggle_menu () = 0;
	virtual void toggle_debug () = 0;
	virtual void refresh_menu () = 0;
	virtual void open_window (const std::string &name) = 0;
	virtual void close_windows () = 0;
	virtual void play_battle (const Var &battle) = 0;
	virtual void show_pillage_banner (const Var &battle, float duration) = 0;
	virtual void select_planet (long id) = 0;
	virtual void show_splash (bool hold, std::function<void ()> finished) = 0;	// écran d'accueil
	// l'interface prend l'événement (vrai) ou le laisse à la scène
	virtual bool input (const InputEvent &e) = 0;
	virtual bool hovered (Vec2 p) = 0;	// le pointeur est sur un élément de l'interface
	virtual void process (float delta) = 0;
	virtual void prepare (int w, int h) = 0;	// mise en page et rendus hors écran, avant le rendu principal
	virtual void draw (int w, int h) = 0;	// dessin de l'interface par-dessus la scène
	virtual bool text_focused () = 0;
};

Hud *make_hud (MainScene *main);
