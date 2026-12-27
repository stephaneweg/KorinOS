// game.h -- Korinville : le jeu, indépendant du système. La plateforme (main.cpp sous Korin, tools/korinville/host.cpp sur
// le banc d'essai) lui donne un contexte GL, les entrées et l'heure, et joue les sons qu'il demande.
#pragma once
#include <string>
#include <vector>

namespace kv {

enum Key { K_BACK = 8, K_TAB = 9, K_ENTER = 13, K_ESC = 27, K_LEFT = 256, K_RIGHT, K_UP, K_DOWN, K_F1, K_F9, K_F11, K_DEL };

struct GameHost {
	std::string data;	// dossier des données (city.pak, font.bin) et des langues
	std::string saves;	// dossier des sauvegardes
	std::string lang;	// « fr », « en »… : lang/<langue>.txt
	const char *(*tr) (const char *) = nullptr;	// ou les traductions du système
	bool soft = false;	// rendu par le processeur : qualité basse
	bool flat = false;	// l'interface seule, sans la vue (essais sous un QEMU lent)
	bool modest = false;	// un GPU modeste (le Pi) : qualité moyenne au premier lancement
	int quality = -1;	// 0 à 3 : imposée pour cette fois (-1 : celle des réglages)
	double unixTime = 0;	// l'heure du monde au départ (0 ou avant 2024 : inconnue)
};

bool gameInit (const GameHost &h, std::string &err);
void gameMouse (float x, float y);			// en pixels de la vue
void gameButton (int b, bool down);			// 0 gauche, 1 droit
void gameWheel (float n);
void gameKey (int key, unsigned ch, bool down);
void gameFrame (int w, int h, double t, int fbo);	// t : secondes, monotone
void gameCaps (float px);				// la largeur, en pixels, des boutons de la fenêtre en haut à droite (0 : aucun)
void gameSave ();
bool gameQuit ();					// l'utilisateur a choisi Quitter
bool gameFullscreen (bool &on);				// il a demandé le plein écran : vrai une fois
struct GameMood { float night; float busy; int sound, music; bool title; float zoom; float sea; };
GameMood gameMood ();
std::vector<std::string> &gameSounds ();		// les effets demandés depuis la dernière image
int gameSelftest (std::string &report);			// -> nombre d'échecs

}
