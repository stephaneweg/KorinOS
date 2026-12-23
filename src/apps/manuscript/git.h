//
// git.h -- le roman dans un depot git : le cloner, l'envoyer, le recuperer. Sans UIKit ; un travail a la fois, dans un fil.
//
// Le dossier du roman est le depot, ou un dossier du depot (« manuscript/ » a cote de fichiers importes) : tout se fait
// depuis lui, et seuls ses fichiers entrent dans les commits. Une fusion qui n'aboutit pas est defaite : le roman reste
// comme il etait, avec ses changements dans un commit.
//
#ifndef _manuscript_git_h
#define _manuscript_git_h

#include "novel.h"
#include <atomic>
#include <pthread.h>

namespace ms {

enum GitWhy { GW_OK, GW_NOGIT, GW_AUTH, GW_NOTFOUND, GW_NET, GW_CONFLICT, GW_REFUSED, GW_AGAIN, GW_CANCEL, GW_OTHER };
enum GitWhat { GT_CLONE, GT_SEND, GT_GET };
struct GitTask
{
	int what = GT_GET;
	Str url, dir;					// l'adresse ; le dossier (GT_CLONE : a creer)
	Str message, author;				// du commit ; author : si git n'a pas de nom regle
	bool own = true;				// GT_SEND, GT_GET : le dossier du roman entre dans le depot
	Str root;					// le depot, et les fichiers a y ecrire avant l'envoi (origin.h) : tous, ou aucun
	std::vector<std::pair<Str, Str> > files;	// (chemin dans le depot, contenu)
	Str user, pass;					// vides : ceux que git garde
};
class Git
{
public:
	~Git ();
	void start (const GitTask &t);
	bool busy () const { return m_run; }
	void cancel ();
	void wait ();
	// une fois fini :
	int why = GW_OK;				// GitWhy
	Str detail;					// ce que git a dit ; GW_CONFLICT : les fichiers
	bool changed = false;				// le dossier a recu des changements : relire le roman
	bool sent = false;				// quelque chose est parti
private:
	GitTask m_t;
	pthread_t m_th;
	bool m_started = false;
	std::atomic<bool> m_run { false }, m_stop { false };
	std::atomic<int> m_pid { 0 };
	static void *body (void *me);
	void work ();
	bool fail (const Str &out);
	bool put_files (const std::vector<Str> &who);	// leur commit
	void take_back ();				// l'envoi a echoue : le depot comme avant
	int run (const std::vector<Str> &args, Str *out = 0);	// git -C dir ... -> son code
};
Str git_url (const Str &typed);				// ce que l'on colle (page web, git@...) -> l'adresse https
bool git_tracks (const Str &root, const Str &path);	// ce fichier est deja dans le depot (lu dans .git/index)
Str git_name (const Str &url);				// le nom du depot
Str git_remote (const Str &dir);			// l'adresse du depot de ce dossier (lue dans .git/config) ; vide : aucun
bool remove_tree (const Str &dir);			// un clone abandonne
int git_answer (const char *question);			// l'app relancee par git (GIT_ASKPASS) : le nom ou le mot de passe

} // namespace ms

#endif
