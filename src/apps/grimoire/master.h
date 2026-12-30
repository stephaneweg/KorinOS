// master.h -- Grimoire : le maître du jeu. Un cerveau reçoit ce que disent les joueurs, raconte (le texte part phrase par
// phrase vers la voix) et agit par les outils. Quatre cerveaux : Mistral, Claude par
// son API, Claude Code (la CLI, avec le compte de l'utilisateur), et le conteur, sans réseau ni LLM.
#pragma once
#include <memory>
#include <string>
#include "world.h"
#include "voice.h"

namespace gr {

class Master
{
public:
	virtual ~Master () {}
	// un tour : ce qui vient d'arriver (la parole d'un joueur, une arrivée…). Le tour finit par done ().
	virtual void turn (World &w, const std::string &what) = 0;
	virtual void pump (World &w) = 0;	// à chaque image : applique ce que le cerveau a dit et demandé
	virtual bool busy () const = 0;
	virtual std::string error () = 0;	// une fois ; le même tour peut être rejoué par retry ()
	virtual bool retry () { return false; }
	virtual void cancel () {}
	virtual const char *name () const = 0;
	virtual std::string model () const { return ""; }	// le modèle qui a vraiment répondu, dès qu'on le sait
};
std::unique_ptr<Master> makeMaster (const Config &c, const World &w);
void emitSpeech (World &w, const std::string &who, const std::string &text, const std::string &emotion);	// une réplique, coupée en phrases

// les conversations, pour les essais : la requête que le cerveau enverrait
std::string claudeCli ();	// où est Claude Code (« » : pas installé)
std::string dumpJson (const Val &v);
extern bool traceTools;		// les outils appelés et leurs réponses, sur la sortie

}
