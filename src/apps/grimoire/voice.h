// voice.h -- Grimoire : la voix. Dire (synthèse, demandée d'avance et jouée dans l'ordre par la scène) et entendre (un
// enregistrement transcrit). Les deux services sont ceux de Mistral ; sans clé ou sans réseau, le jeu continue avec le texte.
#pragma once
#include <map>
#include <string>
#include <vector>
#include "net.h"

namespace gr {

struct Config {			// HOME:/grimoire/config.ini, et le coffre à secrets pour les clés quand il y en a un
	std::string brain = "auto";		// mistral, claude, claude-code, conteur (sans réseau), auto : le premier qui a sa clé
	std::string mistralKey, claudeKey;
	std::string mistralModel = "mistral-small-latest, voxtral-small-latest", claudeModel = "claude-opus-5-6", codeModel = "opus", effort = "low";
	std::string sttModel = "voxtral-mini-latest", ttsModel = "voxtral-mini-tts-3-1";
	std::string narrator;			// la voix du MJ (« » : celle du jeu)
	int mimic = 1;				// 1 : le MJ imite tous les personnages ; 2 : une femme fait les femmes et les enfants ; 0 : chacun sa voix
	std::string woman = "fr_marie";		// (sa voix)
	std::string mistralUrl = "https://api.mistral.ai", claudeUrl = "https://api.anthropic.com";
	bool voice = true; int volume = 9, music = 5, sound = 7;
	float view = 85;			// l'angle de la caméra, en degrés : 85 du dessus, en perspective ; sous 70, inclinée et sans perspective
	float fov = 38;				// (le champ de la perspective, en degrés)
	bool above () const { return view >= 70; }	// du dessus
	float margin = 0;			// la marge du projecteur, en points
	bool turned = true;			// les textes répétés de l'autre côté de la table
	// prix en dollars : par million de jetons, par minute écoutée, par millier de caractères dits (0 : inconnu)
	float priceIn = 0, priceOut = 0, priceCached = 0, priceStt = 0, priceTts = 0;
	void parse (const std::string &ini);
	std::string ini (bool keys) const;
	std::string provider () const;		// « mistral », « claude », « claude-code » ou « conteur »
};

struct Usage { long in = 0, out = 0, cached = 0, chars = 0, calls = 0; double heard = 0, spoken = 0; double cost (const Config &c) const; };
extern Usage usage;		// (sous usageLock)
struct UsageLock { UsageLock (); ~UsageLock (); };

std::vector<std::string> sentences (const std::string &text, size_t min = 24, size_t max = 220);	// le texte en répliques à dire
std::string speakable (const std::string &text);	// sans la mise en forme qu'un LLM laisse parfois

namespace speech {
void start (const Config &c);
void stop ();
int say (const std::string &text, const std::string &voice, const std::string &mimic = "", bool woman = false);	// demande la synthèse, -> un numéro (0 : pas de voix)
void play (int id);			// commence dès que le son arrive
enum State { WAITING, PLAYING, DONE, FAILED };
State state (int id);
float level ();				// 0 à 1 : la voix en ce moment (la bouche, l'écran)
void drop (int id);
void hush ();				// oublie tout (le micro s'ouvre, on quitte)
void mix (short *out, int frames, float volume);	// (fil du son) ajoute la voix à 44,1 kHz stéréo
std::string error ();			// la dernière erreur, une fois
}

namespace ear {
void start (const Config &c);
void stop ();
void hear (std::vector<short> &&mono16k);	// transcrit ; le son n'est pas gardé
bool busy ();
bool result (std::string &text, std::string &err);	// vrai une fois
std::vector<short> to16k (const std::vector<short> &stereo44k);
std::string wav (const std::vector<short> &mono16k);
}

}
