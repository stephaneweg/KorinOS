// splash.h -- écran d'accueil du jeu (porté de scripts/ui/splash_screen.gd) et logo vectoriel (nova_logo.gd).
#pragma once
#include <functional>
#include "ui/ui.h"

struct SplashScreen : Control
{
	static bool shown;	// déjà montré pendant ce lancement
	bool leaving = false;
	virtual void leave () {}
};
// hold : image figée (capture de l'image de démarrage) ; finished : appelé quand l'écran commence à s'effacer
std::shared_ptr<SplashScreen> make_splash (bool hold, std::function<void ()> finished);
