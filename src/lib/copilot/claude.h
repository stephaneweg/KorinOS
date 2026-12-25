//
// claude.h -- un copilote dans une app : une conversation avec Claude Code (le paquet claude-code, le compte de
// l'utilisateur), qui n'a pour outils que ceux que l'app lui donne. D'apres le copilote de Koton (src/apps/koton/ui/copilot.h).
//
// Un volet tout fait : panel.h.
//
// Un process par conversation : claude -p --input-format stream-json --output-format stream-json, sans aucun outil a lui
// (--tools "" : ni fichiers, ni shell). Les outils de l'app sont un serveur MCP « sdk » servi ICI : Claude Code les demande
// par des lignes control_request sur sa sortie, l'app repond sur son entree. Pas de socket, pas de second programme.
// tick () lit les tubes sans bloquer : les outils tournent dans le fil de la fenetre, entre deux images.
//
// Sans UIKit. A compiler avec l'app (tools/pc/apps.sh, tools/office/build.sh), avec -Isrc/lib/copilot et -Isrc/apps/koton (ui/json.hpp).
//
#ifndef _copilot_claude_h
#define _copilot_claude_h

#include "ui/json.hpp"
#include <string>
#include <sys/types.h>
#include <vector>

namespace copilot {

struct File { std::string name, mime, data; };	// joint a un message : image/png, image/jpeg, image/gif, image/webp ou application/pdf ; data en base64
std::string base64 (const void *p, size_t n);

struct Host						// ce que l'app donne
{
	std::string image;				// un PNG en base64 pose par call () : il part avec la reponse de l'outil
	virtual ~Host () {}
	virtual const char *name () = 0;		// le nom de son serveur : [a-z]+ ; les outils sont mcp__<name>__*
	virtual std::string system () = 0;		// les consignes
	virtual void list (json::Writer &w) = 0;	// le tableau JSON des outils : [{name, description, inputSchema}...]
	virtual bool call (const std::string &tool, const json::Value &args, std::string &text) = 0;	// faux : text dit l'erreur
	virtual void turn (bool begins) = 0;		// un message commence, finit (une seule etape d'annulation)
	virtual const char *tr (const char *s) { return s; }
};

enum Role { USER, AI, TOOL, INFO, ERROR };
struct Msg { int role; std::string text; std::vector<std::string> refs; };	// refs : les etiquettes jointes au message

class Session
{
public:
	std::vector<Msg> msgs;
	unsigned rev = 1;				// change avec msgs
	bool busy = false;
	std::string model = "sonnet";
	bool recalled = false;			// l'app a rappele elle-meme ce qui precede dans le message qui part

	explicit Session (Host &h) : m_host (h) {}
	~Session () { stop (); }
	void reset ();					// une nouvelle conversation
	bool send (const std::string &shown, const std::string &prompt, const std::vector<std::string> &refs, const std::vector<File> &files = {});
	void interrupt ();
	bool alive () const { return m_pid > 0; }	// faux : le prochain message ouvre une session qui ne se souvient de rien
	void tick ();
private:
	Host &m_host;
	pid_t m_pid = -1;
	int m_in = -1, m_out = -1, m_err = -1, m_status = 0;
	std::string m_wq, m_rb, m_tail;
	std::vector<std::string> m_pending;
	bool m_ready = false, m_delta = false, m_open = false;
	double m_stopAt = 0;

	bool start (std::string &why);
	void stop ();
	void close_all ();
	void line (const std::string &s);
	void flush ();
	void drain (int &fd, std::string &to);
	void add (int role, const std::string &t);
	void ai (const char *t);
	void end ();
	void on_line (const char *s);
	void reply (const char *id, const char *json);
	void mcp (const char *id, const json::Value &m);
};

} // namespace copilot

#endif
