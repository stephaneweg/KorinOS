//
// net.h -- une connexion (TCP, puis TLS si on le demande), et une petite requete HTTP. Dans un fil : `stop` l'arrete.
//
#ifndef _webstudio_net_h
#define _webstudio_net_h

#include "base.h"
#include <atomic>

struct ssl_st;
struct ssl_session_st;

namespace ws {

enum { NE_OK, NE_HOST, NE_CONNECT, NE_TLS, NE_CERT, NE_LOST, NE_TIME, NE_STOP, NE_PROTO };	// l'hote inconnu, pas de reponse, TLS refuse, certificat inconnu, coupee, trop long, arretee, reponse incomprise
double now ();
struct Conn
{
	Str host, detail;				// detail : ce que dit l'erreur ; NE_CERT : la raison
	Str print;					// l'empreinte SHA-256 du certificat du serveur
	int error = NE_OK, timeout = 20000;
	std::atomic<bool> *stop = 0;

	~Conn () { close (); }
	bool open (const Str &host, int port);
	bool tls (const Str &name, const Str &pin, Conn *same = 0);	// pin : une empreinte acceptee ; same : reprend sa session TLS
	bool is_open () const { return m_fd >= 0; }
	bool secure () const { return m_ssl != 0; }
	int recv (char *b, int cap);			// octets ; 0 : fini ; -1 : erreur
	bool send (const char *p, size_t n);
	bool send (const Str &s) { return send (s.data (), s.size ()); }
	bool line (Str &out);				// sans la fin de ligne
	bool rest (Str &out, size_t most);		// jusqu'a la fermeture
	void finish ();					// plus rien a envoyer : le dit, et attend que l'autre ferme
	void close ();
	Str peer () const;				// son adresse
private:
	int m_fd = -1;
	ssl_st *m_ssl = 0;
	ssl_session_st *m_session = 0;
	Str m_buf;
	bool fail (int e, const Str &d = "") { if (error == NE_OK || e == NE_STOP) { error = e; detail = d; } return false; }
	bool wait (bool write, double until);
	friend int keep_session (ssl_st *, ssl_session_st *);
};

struct Url { bool https = false; Str host, path; int port = 80; bool parse (const Str &u); Str text () const; };
struct Reply
{
	int status = 0, error = NE_OK, ms = 0;		// status 0 : error dit pourquoi
	Str detail, url, body;				// url : ou l'on est arrive
	std::vector<std::pair<Str, Str> > heads;	// noms en minuscules
	long long size = 0;
	Str head (const char *name) const;
};
Reply http_get (const Str &url, std::atomic<bool> *stop = 0, bool headOnly = false, size_t most = 8 << 20);

} // namespace ws

#endif
