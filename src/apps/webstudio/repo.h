//
// repo.h -- les autres programmes que WebStudio lance, et git : l'etat du depot du site, valider, pousser, tirer, les
// branches. Sans UIKit ; les commandes de git se font dans un fil (job.h).
//
#ifndef _webstudio_repo_h
#define _webstudio_repo_h

#include "job.h"

namespace ws {

Str real_path (const Str &p);				// HOME:/... -> le vrai chemin, pour un autre programme
int run (const Strs &args, const Str &dir = "", Str *out = 0, const Strs &env = {}, std::atomic<bool> *stop = 0, bool errors = true);	// -> son code ; -1 : pas lance ; errors : son erreur va aussi dans out
int launch (const Strs &args, const Str &dir = "");	// -> son pid ; -1

enum { GW_OK, GW_NOGIT, GW_AUTH, GW_NOTFOUND, GW_NET, GW_CONFLICT, GW_REFUSED, GW_STOP, GW_OTHER };
struct Diff { Str rel, from; char what = 'M'; int plus = 0, minus = 0; bool binary = false; };	// M modifie, A nouveau, D supprime, R renomme (from), U en conflit
struct Commit { Str id, when, who, text; };
class Repo
{
public:
	Str root;					// le dossier du site ; le depot peut etre plus haut
	// lu par read () :
	bool git = false, repo = false;			// git est la ; le site est dans un depot
	Str branch, url;				// l'adresse de « origin » ; vide : aucune
	bool tracked = false;				// la branche a sa pareille sur le serveur
	int ahead = 0, behind = 0;
	std::vector<Diff> changes;
	Strs branches;
	// la derniere commande :
	int why = GW_OK;
	Str detail;
	Str user, pass;					// pour cette fois ; vides : ceux que git garde
	std::atomic<bool> *stop = 0;

	bool read ();
	bool create ();					// un depot neuf, sa branche main, et un .gitignore
	bool commit (const Strs &files, const Str &message);
	bool push ();
	bool pull ();					// une fusion qui n'aboutit pas est defaite
	bool switch_to (const Str &name, bool fresh);
	bool undo (const Diff &d);			// ce fichier comme au dernier commit (un nouveau reste, il n'y a rien a lui rendre)
	bool connect (const Str &url);
	bool clone (const Str &url, const Str &dir);
	bool diff (const Diff &d, Str &out);
	bool before (const Str &rel, Str &out);		// son texte au dernier commit
	bool log (std::vector<Commit> &out, int most = 60);
private:
	Str m_prefix;					// le site dans le depot : « site/ »
	int git_ (const Strs &args, Str *out = 0, bool errors = true);
	bool fail (const Str &out);
	Strs who ();
};
Str repo_url (const Str &typed);			// ce que l'on colle -> une adresse https
int git_answer (const char *question);			// l'app relancee par git (GIT_ASKPASS)

} // namespace ws

#endif
