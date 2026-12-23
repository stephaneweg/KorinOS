//
// sync.h -- le site et sa copie sur le serveur distant : ce qui a change de chaque cote depuis le dernier envoi, publier,
// recuperer. Rien n'est ecrase ni efface sans que le plan le dise ; ce qui est remplace ici est garde dans .webstudio/kept.
//
#ifndef _webstudio_sync_h
#define _webstudio_sync_h

#include "ftp.h"
#include "job.h"
#include <map>

namespace ws {

struct Settings						// .webstudio/remote.ini, sans le mot de passe
{
	Remote r;
	Str url;					// l'adresse publique du site
	Strs skip;					// ce que l'on n'envoie pas : « *.psd », « brouillons/ »
	bool set () const { return !r.host.empty (); }
	bool load (const Str &root);
	bool save (const Str &root) const;
	Str key () const { return "webstudio/" + r.user + "@" + r.host + ":" + num (r.port); }	// son nom dans le coffre
	static Strs usual ();
};
bool skipped (const Strs &skip, const Str &rel, bool dir);

enum { CH_NEW, CH_CHANGED, CH_GONE, CH_FAR_NEW, CH_FAR_CHANGED, CH_FAR_GONE, CH_BOTH };	// ici : nouveau, modifie, efface ; la-bas : pareil ; modifie des deux cotes
enum { DO_NOTHING, DO_SEND, DO_TAKE, DO_DROP_FAR, DO_DROP_HERE };
struct Change { Str rel; int kind = CH_NEW, act = DO_NOTHING; long long size = 0, farSize = 0, time = 0, farTime = 0; };
class Sync
{
public:
	Str root;
	Settings set;
	std::vector<Change> changes;
	Str when;					// de la derniere comparaison
	int error = FE_OK, netError = NE_OK;		// FE_*, NE_*
	Str detail, print;				// print : l'empreinte d'un certificat a accepter
	int sent = 0, taken = 0, dropped = 0;

	void compare (Job &j);				// dans le fil
	void apply (Job &j);				// fait ce que disent les `act`, puis les retire de la liste
	bool look (Job &j, const Str &rel, Str &far);	// le fichier du serveur, pour le voir a cote
	void pull (Job &j);				// « Depuis un serveur » : tout prendre dans un dossier neuf
	bool test (Job &j);
	pthread_mutex_t &lock () { return m_mx; }	// `changes`, pendant qu'un fil travaille
private:
	pthread_mutex_t m_mx = PTHREAD_MUTEX_INITIALIZER;
	struct Base { Str hash; long long size = 0, time = 0, farSize = 0, farTime = 0; };
	std::map<Str, Base> m_base;
	void load_base ();
	bool save_base ();
	bool begin (Job &j, Ftp &f);
	bool end (Ftp &f, bool ok);
	bool far_files (Job &j, Ftp &f, std::map<Str, Far> &out);
	void keep (const Str &rel);
};

} // namespace ws

#endif
