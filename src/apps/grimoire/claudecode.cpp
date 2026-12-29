// claudecode.cpp -- Grimoire : le MJ joué par Claude Code, la CLI officielle, avec le compte Claude de l'utilisateur (pas de clé).
//
// Le jeu lance « claude -p » en arrière-plan et lui parle par ses tubes, une ligne JSON par message (stream-json). Il lui prête
// ses outils par MCP : un serveur de type « sdk », qui est ce programme même. La CLI demande tools/list et tools/call par des
// lignes control_request, le jeu répond par control_response ; ni port ouvert, ni programme d'aide. Aucun autre outil : ni
// fichiers, ni shell. (Le même chemin que le copilote de Koton, src/apps/koton/ui/copilot.h.)
//
// Le texte de Claude est dit phrase par phrase, à mesure. Quand il rend la parole, son tour finit ; ce que dit le joueur
// ouvre le suivant. Au bout de cinq minutes, une conversation neuve repart du condensé, comme pour les autres MJ : le process
// suivant est lancé d'avance, pendant que les joueurs réfléchissent.
//
// Tout se passe sur le fil du jeu, sans jamais attendre : les tubes sont lus à chaque image.
#include "talker.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern char **environ;

namespace gr {

std::string claudeCli ()	// CLAUDECODE_CLI, sinon /bin/claude, sinon le PATH ; « » : pas installé
{
	const char *e = getenv ("CLAUDECODE_CLI");
	if (e && *e) return access (e, F_OK) ? "" : e;
	if (!access ("/bin/claude", F_OK)) return "/bin/claude";
	std::string p = getenv ("PATH") ? getenv ("PATH") : "";
	for (size_t a = 0; a < p.size ();) {
		size_t b = std::min (p.size (), p.find (':', a));
		std::string f = p.substr (a, b - a) + "/claude";
		if (b > a && !access (f.c_str (), X_OK)) return f;
		a = b + 1;
	}
	return "";
}

// un process et ses trois tubes, sans jamais bloquer
struct Cli {
	pid_t pid = -1;
	int in = -1, out = -1, err = -1, status = 0;
	std::string wq, rq, tail;
	int left = 0;		// (images depuis qu'on l'a quitté)

	bool start (const std::string &cli, const std::vector<std::string> &args)
	{
		int p[3][2];
		for (int i = 0; i < 3; i++) if (pipe (p[i])) { while (i--) close (p[i][0]), close (p[i][1]); return false; }
		for (auto &q : p) for (int f : q) fcntl (f, F_SETFD, FD_CLOEXEC);
		// sans ce qui ferait croire à la CLI qu'un autre agent la lance ; et sans clé d'API quand elle a son propre compte
		const char *home = getenv ("HOME");
		bool login = home && !access ((std::string (home) + "/.claude/.credentials.json").c_str (), F_OK);
		std::vector<char *> av, ev;
		for (auto &a : args) av.push_back ((char *) a.c_str ());
		av.push_back (nullptr);
		for (char **e = environ; e && *e; e++) {
			bool skip = login && !strncmp (*e, "ANTHROPIC_API_KEY=", 18);
			for (const char *n : { "CLAUDECODE=", "CLAUDE_CODE_CHILD_SESSION=", "CLAUDE_CODE_ENTRYPOINT=", "CLAUDE_CODE_SSE_PORT=" }) skip |= !strncmp (*e, n, strlen (n));
			if (!skip) ev.push_back (*e);
		}
		// (les CLAUDE.md et la mémoire de l'utilisateur parlent de code, pas de dragons)
		ev.push_back ((char *) "CLAUDE_CODE_DISABLE_CLAUDE_MDS=1"), ev.push_back ((char *) "CLAUDE_CODE_DISABLE_AUTO_MEMORY=1"), ev.push_back (nullptr);
		signal (SIGPIPE, SIG_IGN);
		posix_spawn_file_actions_t fa;
		posix_spawn_file_actions_init (&fa);
		posix_spawn_file_actions_adddup2 (&fa, p[0][0], 0), posix_spawn_file_actions_adddup2 (&fa, p[1][1], 1), posix_spawn_file_actions_adddup2 (&fa, p[2][1], 2);
		int e = posix_spawn (&pid, cli.c_str (), &fa, nullptr, av.data (), ev.data ());
		posix_spawn_file_actions_destroy (&fa);
		close (p[0][0]), close (p[1][1]), close (p[2][1]);
		in = p[0][1], out = p[1][0], err = p[2][0];
		if (e) { pid = -1, closeAll (); return false; }
		for (int f : { in, out, err }) fcntl (f, F_SETFL, fcntl (f, F_GETFL, 0) | O_NONBLOCK);
		return true;
	}
	void line (const std::string &s) { if (in >= 0) wq += s + "\n", flush (); }
	void pump ()	// -> pid à -1 quand il est fini ; ses dernières lignes restent à lire
	{
		if (pid <= 0) return;
		flush (), drain (out, rq), drain (err, tail);
		if (tail.size () > 1000) tail.erase (0, tail.size () - 1000);
		pid_t r = waitpid (pid, &status, WNOHANG);
		if (r == pid || (r < 0 && errno == ECHILD)) drain (out, rq), drain (err, tail), pid = -1, closeAll ();
	}
	bool next (std::string &l)
	{
		size_t e = rq.find ('\n');
		if (e == std::string::npos) return false;
		l = rq.substr (0, e), rq.erase (0, e + 1);
		return true;
	}
	void leave () { if (in >= 0) close (in), in = -1; }	// (son entrée fermée, il finit de lui-même)
	void kill9 () { if (pid > 0) kill (pid, SIGKILL), waitpid (pid, nullptr, 0), pid = -1; closeAll (); }
	void closeAll () { for (int *f : { &in, &out, &err }) if (*f >= 0) close (*f), *f = -1; }
private:
	void flush ()
	{
		while (in >= 0 && !wq.empty ()) {
			ssize_t w = write (in, wq.data (), wq.size ());
			if (w > 0) wq.erase (0, (size_t) w);
			else { if (w < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) leave (), wq.clear (); return; }
		}
	}
	static void drain (int &fd, std::string &to)
	{
		char b[8192];
		while (fd >= 0) {
			ssize_t n = read (fd, b, sizeof b);
			if (n > 0) to.append (b, (size_t) n);
			else { if (!n || (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) close (fd), fd = -1; return; }
		}
	}
};

class ClaudeCode : public Talker
{
public:
	ClaudeCode (const World &w, const Config &c) : cfg (c), cli (claudeCli ())
	{
		tools = w.toolsJson ("mcp");
		// (la consigne passe par un fichier : trop longue pour une ligne de commande)
		static int n;
		sys = str ("/tmp/grimoire-mj-%d-%d.txt", (int) getpid (), ++n);
		std::string t = systemText (w) + CLAUDE_NOTE + "\nQuand attendre_joueur ou fin_de_tour a rendu la parole et que tu as déjà parlé, n'écris plus rien.";
		if (FILE *f = fopen (sys.c_str (), "wb")) fwrite (t.data (), 1, t.size (), f), fclose (f);
		launch ();
	}
	~ClaudeCode () override
	{
		drop ();
		for (auto &o : old) if (o.pid > 0) kill (o.pid, SIGTERM);
		for (int i = 0; i < 20 && !old.empty (); i++) usleep (10000), reap ();
		for (auto &o : old) o.kill9 ();
		unlink (sys.c_str ());
	}
	const char *name () const override { return "Claude Code"; }
	std::string model () const override { return served; }
	bool busy () const override { return active; }
	std::string error () override { std::string e; e.swap (fault); return e; }

	void turn (World &w, const std::string &what) override
	{
		if (active) return;
		turns.push_back ({ what, "", w.played });
		ask = prompt = what + cues (w, what), note.clear ();
		fresh (), done.clear (), active = true, again = false, last = time (nullptr);
	}
	bool retry () override	// (une conversation neuve, qui part de l'état du jeu : il dit ce qui a déjà été fait)
	{
		if (active || turns.empty ()) return false;
		drop (), launch ();
		note = done.empty () ? "" : "\n[Ce tour a été coupé. Ces outils ont déjà agi, ne les rappelle pas : " + done + ". Reprends à partir de là.]";
		if (std::string &t = turns.back ().said; !t.empty ()) note += "\n[Tu avais déjà dit : " + t + " Ne le redis pas, continue.]", t.clear ();
		ask = prompt, fresh (), active = true, again = true, last = time (nullptr);
		return true;
	}
	void pump (World &w) override
	{
		reap ();
		if (!ask.empty () && p.pid <= 0 && p.rq.empty () && !again) again = true, launch ();	// (il s'est arrêté entre deux tours)
		p.pump ();
		std::string l;
		while (p.next (l)) last = time (nullptr), line (w, l);
		if (!active) return;
		if (p.pid <= 0) {
			bool none = cli.empty () || (WIFEXITED (p.status) && WEXITSTATUS (p.status) == 127);
			return fail (none ? "Claude Code n'est pas installé (le paquet claude-code, dans Logiciels)" : why ("il s'est arrêté", p.tail));
		}
		if (time (nullptr) - last > 90) return fail ("pas de réponse depuis une minute et demie");
		if (!ask.empty () && ready && !running) {	// (la fin du tour d'avant est lue : au suivant)
			if (used && turns.size () > 1 && w.played - turns.front ().at > OLD) { launch (); return; }
			std::string t = ask + note;
			if (!used) {
				Turn now = turns.back ();
				turns.pop_back ();
				t = recap (w) + "\n\n[Maintenant]\n" + t;
				turns.push_back (now);
			}
			p.line ("{\"type\":\"user\",\"message\":{\"role\":\"user\",\"content\":[{\"type\":\"text\",\"text\":" + quote (t) + "}]}}");
			if (traceTools) printf ("  (demande de %d caractères%s)\n", (int) t.size (), used ? "" : ", conversation neuve"), asked = clock ();
			ask.clear (), used = running = true, end = whole = delta = false, open = 0;
		}
	}

private:
	static constexpr double OLD = 300;
	Config cfg;
	std::string cli, tools, sys, ask, prompt, note, done, fault, served;
	Cli p;
	std::vector<Cli> old;		// ceux qui finissent
	bool ready = false, used = false, running = false, active = false, again = false;	// prêt ; a déjà servi ; Claude travaille ; le jeu l'attend ; déjà relancé
	bool end = false, whole = false, delta = false;		// un outil a rendu la parole ; le message est complet ; du texte est venu
	int open = 0;	// les outils demandés et pas encore appelés
	time_t last = 0;
	World *at = nullptr;

	void speak (const std::string &t) override
	{
		if (!at || !active || speakable (t).empty ()) return;
		if (traceTools && !said) printf ("  (première phrase après %.1f s)\n", clock () - asked);
		narrate (*at, t);
	}
	static double clock () { timespec t; clock_gettime (CLOCK_MONOTONIC, &t); return (double) t.tv_sec + (double) t.tv_nsec / 1e9; }
	double asked = 0;
	void launch ()
	{
		drop ();
		ready = used = running = false, last = time (nullptr);
		if (cli.empty ()) return;
		std::vector<std::string> a { "claude", "-p", "--input-format", "stream-json", "--output-format", "stream-json", "--verbose", "--include-partial-messages",
			"--model", cfg.codeModel, "--effort", cfg.effort, "--tools", "", "--strict-mcp-config", "--mcp-config", "{\"mcpServers\":{\"jeu\":{\"type\":\"sdk\",\"name\":\"jeu\"}}}",
			// (le lanceur de Korin ajoute les serveurs du système et de la mémoire : un MJ n'a pas à voir l'écran ni les process)
			"--allowedTools", "mcp__jeu__*", "--disallowedTools", "mcp__korin,mcp__cortex", "--setting-sources", "", "--no-session-persistence", "--system-prompt-file", sys };
		if (p.start (cli, a)) p.line ("{\"type\":\"control_request\",\"request_id\":\"jeu\",\"request\":{\"subtype\":\"initialize\",\"sdkMcpServers\":[\"jeu\"]}}");
	}
	void drop () { if (p.pid > 0) p.leave (), old.push_back (p); p = Cli (); }
	void reap ()
	{
		for (size_t i = 0; i < old.size ();) {
			Cli &o = old[i];
			o.pump (), o.rq.clear ();
			if (o.pid > 0 && ++o.left == 200) kill (o.pid, SIGTERM);
			if (o.pid <= 0) old.erase (old.begin () + (long) i); else i++;
		}
	}
	void fail (const std::string &e) { buf.clear (), ask.clear (), drop (), fault = e, active = false, running = false; }
	static std::string why (const std::string &what, const std::string &more)
	{
		std::string f = fold (more), m = more.substr (more.size () > 300 ? more.size () - 300 : 0);
		for (const char *k : { "/login", "log in", "authenticat", "api key", "oauth" }) if (f.find (k) != std::string::npos) return "il n'est pas connecté à votre compte : tapez claude dans un terminal, une fois";
		if (f.find ("limit") != std::string::npos) return "la limite de votre abonnement est atteinte (" + m + ")";
		return what + (m.empty () ? "" : " : " + m);
	}
	void settle ()	// la parole est rendue : le jeu n'attend pas la dernière ligne de la CLI
	{
		if (active && end && said && whole && open <= 0) flush (), active = false;
	}
	void line (World &w, const std::string &l)
	{
		Json j;
		if (l.empty () || l[0] != '{' || !j.d.parse (l.data (), l.size ())) return;
		const Val &v = *j;
		std::string t = v["type"].asStr ();
		at = &w;
		if (t == "control_request") {
			std::string id = v["request_id"].asStr ();
			answer (id, !strcmp (v["request"]["subtype"].asStr (), "mcp_message") ? mcp (w, v["request"]["message"]) : "{}");
			settle ();
		} else if (t == "control_response") {
			const Val &r = v["response"];
			if (strcmp (r["request_id"].asStr (), "jeu")) return;
			if (!strcmp (r["subtype"].asStr (), "error")) fail (why ("il refuse les outils du jeu", r["error"].asStr ()));
			else ready = true;
		} else if (t == "stream_event") event (v["event"]);
		else if (t == "result") {
			bool bad = v["is_error"].asBool () || strcmp (v["subtype"].asStr ("success"), "success");
			std::string m = v["result"].asStr ();
			running = false;
			if (bad) for (const Val *e = v["errors"].first (); e; e = e->next) m += (m.empty () ? "" : " ; ") + std::string (e->isStr () ? e->asStr () : (*e)["message"].asStr ());
			if (active && ask.empty ()) {
				flush ();
				if (bad) fail (why ("il s'est interrompu", m.empty () ? p.tail : m));
				else {
					if (!said && !delta && !m.empty ()) narrate (w, m);
					if (!said) fault = "le maître du jeu n'a rien dit";
					active = false;
				}
			}
			if (!active && fault.empty () && turns.size () && w.played - turns.front ().at > OLD) launch ();	// (le suivant, d'avance)
		}
		at = nullptr;
	}
	void event (const Val &e)
	{
		std::string t = e["type"].asStr ();
		if (t == "message_start") {
			const Val &u = e["message"]["usage"];
			served = e["message"]["model"].asStr ();
			{ UsageLock l; long c = u["cache_read_input_tokens"].asInt (); usage.calls++, usage.cached += c, usage.in += u["input_tokens"].asInt () + u["cache_creation_input_tokens"].asInt () + c; }
			if (end && said) active = false;
			whole = false, open = 0;
		} else if (t == "content_block_start") open += !strcmp (e["content_block"]["type"].asStr (), "tool_use");
		else if (t == "content_block_delta" && !strcmp (e["delta"]["type"].asStr (), "text_delta")) { if (active) delta = true, text (e["delta"]["text"].asStr ()); }
		else if (t == "content_block_stop") { if (active) flush (); }
		else if (t == "message_delta") { UsageLock l; usage.out += e["usage"]["output_tokens"].asInt (); }
		else if (t == "message_stop") whole = true, settle ();
	}
	void answer (const std::string &id, const std::string &body) { p.line ("{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":" + quote (id) + ",\"response\":" + body + "}}"); }
	std::string mcp (World &w, const Val &m)	// le serveur MCP du jeu : une demande JSON-RPC, sa réponse
	{
		std::string k = m["method"].asStr (), r;
		if (m["id"].isNull ()) return "{\"mcp_response\":{}}";
		if (k == "initialize") r = "{\"protocolVersion\":" + quote (m["params"]["protocolVersion"].asStr ("2025-06-18")) + ",\"capabilities\":{\"tools\":{}},\"serverInfo\":{\"name\":\"jeu\",\"version\":\"1\"}}";
		else if (k == "tools/list") r = "{\"tools\":" + tools + "}";
		else if (k == "ping") r = "{}";
		else if (k == "tools/call") {
			std::string n = m["params"]["name"].asStr (), a = m["params"]["arguments"].isObj () ? dumpJson (m["params"]["arguments"]) : "{}", q;
			open--;
			if (!active) q = "{\"ok\":false,\"erreur\":\"ton tour est fini : n'écris plus rien, le joueur va parler\"}";
			else {
				flush ();
				q = tool (w, n, a), end |= w.endsTurn;
				if (q.compare (0, 11, "{\"ok\":false")) done += (done.empty () ? "" : ", ") + n + " " + a;
			}
			r = "{\"content\":[{\"type\":\"text\",\"text\":" + quote (q) + "}]" + (q.compare (0, 11, "{\"ok\":false") ? "" : ",\"isError\":true") + "}";
		} else return "{\"mcp_response\":{\"jsonrpc\":\"2.0\",\"id\":" + dumpJson (m["id"]) + ",\"error\":{\"code\":-32601,\"message\":\"méthode inconnue\"}}}";
		return "{\"mcp_response\":{\"jsonrpc\":\"2.0\",\"id\":" + dumpJson (m["id"]) + ",\"result\":" + r + "}}";
	}
};

std::unique_ptr<Master> makeClaudeCode (const World &w, const Config &c) { return std::make_unique<ClaudeCode> (w, c); }

}
