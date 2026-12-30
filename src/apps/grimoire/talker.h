// talker.h -- Grimoire : ce que les MJ joués par un LLM ont en commun, quel que soit le chemin (une API, ou Claude Code).
#pragma once
#include <deque>
#include "master.h"

namespace gr {

struct Turn { std::string user, said; double at; };		// pour repartir après un condensé

class Talker : public Master
{
protected:
	std::deque<Turn> turns;
	bool said = false;		// à ce tour : quelque chose a été dit
	int calls = 0, talks = 0;	// et combien d'outils, de répliques
	std::string buf;

	void fresh () { calls = talks = 0, said = false; }
	std::string cues (World &w, const std::string &what);	// les rappels du moteur, collés à ce qui vient d'arriver
	std::string recap (World &w);				// l'état, le condensé, les derniers échanges
	std::string tool (World &w, const std::string &name, const std::string &args);	// (dans les limites d'un tour ; w.endsTurn)
	void narrate (World &w, const std::string &t);
	void text (const std::string &d);			// le texte qui arrive : dit dès qu'une phrase est complète
	void flush () { std::string b; b.swap (buf); speak (b); }
	virtual void speak (const std::string &t) = 0;
};

std::string systemText (const World &w);
std::unique_ptr<Master> makeClaudeCode (const World &w, const Config &c);

// Claude ne rend pas le texte écrit entre deux outils : le récit d'avant un outil doit passer par parler
inline const char *const CLAUDE_NOTE = "\n\nPRÉCISION : le texte que tu écris avant un appel d'outil n'est pas entendu. Appelle d'abord les outils, puis raconte dans ta réponse finale ; elle rend la parole aux joueurs. Pour raconter quelque chose avant un outil, utilise parler avec le personnage « narrateur ». N'appelle attendre_joueur que si tout ton récit est déjà passé par parler.";

}
