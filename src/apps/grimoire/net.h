// net.h -- Grimoire : HTTP et HTTPS pour les services (LLM, voix, transcription), la réponse suivie à mesure. Une connexion
// reste ouverte entre deux requêtes : le premier son du MJ n'attend pas une poignée de main TLS de plus. Bloquant : à appeler
// d'un fil. Les en-têtes (les clés) ne vont ni au journal, ni à l'écran.
#pragma once
#include <functional>
#include <string>

struct ssl_st;
namespace gr {

class Http
{
public:
	~Http () { shut (); }
	volatile bool *cancel = nullptr;
	int timeoutMs = 45000;		// sans rien recevoir
	std::string err;
	// -> le code HTTP, 0 sans réponse (err dit pourquoi). data : le corps décodé, à mesure (seulement pour 2xx ; le corps
	// d'une erreur va dans err) ; il rend faux pour arrêter là.
	typedef std::function<bool (const char *, size_t)> Data;
	int post (const std::string &url, const std::string &headers, const std::string &type, const std::string &body, const Data &data);
	void shut ();
private:
	int sock = -1;
	ssl_st *ssl = nullptr;
	std::string peer;
	bool dial (bool tls, const std::string &host, int port);
	bool put (const char *p, size_t n);
	int get (char *b, int cap);	// > 0 octets, 0 rien encore, < 0 fermée
	bool stopped () const { return cancel && *cancel; }
};

// les lignes « data: » d'une réponse SSE
struct Sse {
	std::string line;
	std::function<void (const std::string &)> data;
	void feed (const char *p, size_t n)
	{
		for (size_t i = 0; i < n; i++) {
			if (p[i] != '\n') { line += p[i]; continue; }
			if (!line.empty () && line.back () == '\r') line.pop_back ();
			if (!line.compare (0, 5, "data:")) data (line.substr (line.size () > 5 && line[5] == ' ' ? 6 : 5));
			line.clear ();
		}
	}
};
unsigned nowMs ();

}
