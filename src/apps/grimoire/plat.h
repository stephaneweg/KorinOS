// plat.h -- Grimoire : ce que la plateforme prête au moteur (main.cpp sous Korin, tools/grimoire/host.cpp sur le banc).
#pragma once
#include <string>
#include <vector>

namespace gr {

struct Platform {
	std::vector<std::string> games, mods;	// --game, et les --mod empilés dessus
	bool (*micOpen) () = nullptr;
	int (*micRead) (short *, int) = nullptr;	// (tampon, trames) -> trames lues, s16 stéréo 44,1 kHz, sans attendre
	void (*micClose) () = nullptr;
	bool (*focused) () = nullptr;
	bool (*keys) (std::string &) = nullptr;		// les clés d'API du coffre à secrets (« nom = valeur » par ligne)
	bool (*lost) () = nullptr;			// le GPU est perdu
};
extern Platform plat;

}
