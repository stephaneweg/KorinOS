//
// ftp.h -- le serveur ou l'on publie, par FTP : connexion (TLS explicite, comme le demandent les hebergeurs), listes,
// envois, retraits. Tout est en mode passif ; IPv4.
//
#ifndef _webstudio_ftp_h
#define _webstudio_ftp_h

#include "net.h"

namespace ws {

enum { FE_OK, FE_NET, FE_TLS_NONE, FE_LOGIN, FE_DIR, FE_REFUSED };	// voir net : why ; le serveur n'a pas TLS ; nom ou mot de passe ; pas de tel dossier ; refus, detail
struct Remote
{
	Str host, user, pass, dir, pin;			// dir : le dossier du site sur le serveur ; pin : l'empreinte acceptee
	int port = 21;
	bool tls = true;
};
struct Far { Str name; bool dir = false; long long size = 0, time = 0; };	// time : 0 si le serveur ne le dit pas a la seconde
class Ftp
{
public:
	std::atomic<bool> *stop = 0;
	int why = FE_OK;				// FE_*
	Str detail;					// ce qu'a dit le serveur
	const Conn &net () const { return m_c; }

	bool open (const Remote &r);
	void close ();
	bool list (const Str &rel, std::vector<Far> &out);	// un dossier du site ; absent : vide, et vrai
	bool get (const Str &rel, Str &out);
	bool put (const Str &rel, const Str &data);		// par un fichier voisin, renomme : le site n'a jamais un fichier a moitie
	bool make_dir (const Str &rel);				// et ceux au-dessus
	bool drop (const Str &rel);
	bool drop_dir (const Str &rel);				// seulement s'il est vide
	bool stat (const Str &rel, long long *size, long long *time);
private:
	Remote m_r;
	Conn m_c;
	Str m_home;
	bool m_mlst = false, m_epsv = true;
	Strs m_made;
	int ask (const Str &cmd);				// -> le code ; 0 : la connexion est perdue
	bool data (Conn &d, const Str &cmd);			// ouvre le canal, lance la commande
	int reply ();
	bool refuse (int code);
	Str at (const Str &rel) const;
};

} // namespace ws

#endif
