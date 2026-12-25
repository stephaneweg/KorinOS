//
// claude.cpp -- la conversation avec Claude Code (claude.h)
//
#include "claude.h"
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

namespace copilot {

static double now ()
{
	struct timespec t;
	clock_gettime (CLOCK_MONOTONIC, &t);
	return (double) t.tv_sec + (double) t.tv_nsec / 1e9;
}
std::string base64 (const void *p, size_t n)
{
	static const char T[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	const unsigned char *b = (const unsigned char *) p;
	std::string o;
	o.reserve ((n + 2) / 3 * 4);
	for (size_t i = 0; i < n; i += 3)
	{
		unsigned v = (unsigned) b[i] << 16 | (i + 1 < n ? (unsigned) b[i + 1] << 8 : 0) | (i + 2 < n ? b[i + 2] : 0);
		o += T[v >> 18]; o += T[v >> 12 & 63];
		o += i + 1 < n ? T[v >> 6 & 63] : '='; o += i + 2 < n ? T[v & 63] : '=';
	}
	return o;
}
static void source (json::Writer &w, const char *kind, const std::string &mime, const std::string &data)	// un bloc image ou document
{
	w.beginObj (); w.key ("type"); w.str (kind); w.key ("source");
	w.beginObj (); w.key ("type"); w.str ("base64"); w.key ("media_type"); w.str (mime.c_str ()); w.key ("data"); w.str (data.c_str ()); w.endObj ();
	w.endObj ();
}
static bool is (const json::Value &v, const char *s) { return !strcmp (v.asStr (""), s); }

// ---- le process ------------------------------------------------------------------------------------------------------------
bool Session::start (std::string &why)
{
	stop ();
	const char *cli = getenv ("CLAUDECODE_CLI");
	if (!cli || !cli[0]) cli = access ("/bin/claude", F_OK) == 0 ? "/bin/claude" : "claude";
	std::string n = m_host.name (), sys = m_host.system ();
	std::string mcp = "{\"mcpServers\":{\"" + n + "\":{\"type\":\"sdk\",\"name\":\"" + n + "\"}}}", allow = "mcp__" + n + "__*";
	const char *argv[] = { "claude", "-p", "--input-format", "stream-json", "--output-format", "stream-json", "--verbose", "--include-partial-messages",
		"--model", model.c_str (), "--tools", "", "--strict-mcp-config", "--mcp-config", mcp.c_str (), "--allowedTools", allow.c_str (),
		"--setting-sources", "", "--no-session-persistence", "--system-prompt", sys.c_str (), 0 };
	// l'environnement, sans ce qui ferait croire a Claude Code qu'un autre agent le lance ; une cle d'API est laissee de
	// cote quand il a sa propre connexion (une vieille cle passerait avant elle)
	bool login = false;
	const char *home = getenv ("HOME");
	if (home && home[0]) login = access ((std::string (home) + "/.claude/.credentials.json").c_str (), F_OK) == 0;
	std::vector<char *> env;
	for (char **e = environ; *e; e++)
	{
		bool skip = login && !strncmp (*e, "ANTHROPIC_API_KEY=", 18);
		for (const char *k : { "CLAUDECODE=", "CLAUDE_CODE_CHILD_SESSION=", "CLAUDE_CODE_ENTRYPOINT=", "CLAUDE_CODE_SSE_PORT=" })
			if (!strncmp (*e, k, strlen (k))) skip = true;
		if (!skip) env.push_back (*e);
	}
	env.push_back (0);
	signal (SIGPIPE, SIG_IGN);
	int in[2] = { -1, -1 }, out[2] = { -1, -1 }, er[2] = { -1, -1 };
	if (pipe (in) || pipe (out) || pipe (er))
	{
		for (int fd : { in[0], in[1], out[0], out[1], er[0], er[1] }) if (fd >= 0) close (fd);
		why = m_host.tr ("Les tubes vers Claude Code ne s'ouvrent pas.");
		return false;
	}
	posix_spawn_file_actions_t fa;
	posix_spawn_file_actions_init (&fa);
	posix_spawn_file_actions_adddup2 (&fa, in[0], 0);
	posix_spawn_file_actions_adddup2 (&fa, out[1], 1);
	posix_spawn_file_actions_adddup2 (&fa, er[1], 2);
	for (int fd : { in[0], in[1], out[0], out[1], er[0], er[1] }) if (fd > 2) posix_spawn_file_actions_addclose (&fa, fd);
	pid_t pid = 0;
	int e = (strchr (cli, '/') ? posix_spawn : posix_spawnp) (&pid, cli, &fa, 0, (char *const *) argv, env.data ());
	posix_spawn_file_actions_destroy (&fa);
	close (in[0]); close (out[1]); close (er[1]);
	if (e)
	{
		close (in[1]); close (out[0]); close (er[0]);
		why = m_host.tr ("Claude Code ne démarre pas : installez le paquet claude-code, puis connectez-vous une fois dans un terminal (claude).");
		return false;
	}
	for (int fd : { in[1], out[0], er[0] }) { fcntl (fd, F_SETFL, fcntl (fd, F_GETFL, 0) | O_NONBLOCK); fcntl (fd, F_SETFD, FD_CLOEXEC); }
	m_pid = pid; m_in = in[1]; m_out = out[0]; m_err = er[0];
	m_wq.clear (); m_rb.clear (); m_tail.clear (); m_status = 0; m_ready = false;
	return true;
}
void Session::close_all ()
{
	for (int *fd : { &m_in, &m_out, &m_err }) if (*fd >= 0) { close (*fd); *fd = -1; }
	m_wq.clear ();
}
void Session::stop ()
{
	if (m_pid > 0)
	{
		if (m_in >= 0) { close (m_in); m_in = -1; }		// (son entree fermee, il finit de lui-meme)
		bool gone = false;
		for (int i = 0; i < 70 && !gone; i++)
		{
			if (i == 20) kill (m_pid, SIGTERM);
			gone = waitpid (m_pid, 0, WNOHANG) != 0;
			if (!gone) usleep (10000);
		}
		if (!gone) { kill (m_pid, SIGKILL); waitpid (m_pid, 0, 0); }
		m_pid = -1;
	}
	close_all ();
}
void Session::flush ()
{
	size_t k = 0;
	while (m_in >= 0 && k < m_wq.size ())
	{
		ssize_t w = write (m_in, m_wq.data () + k, m_wq.size () - k);
		if (w > 0) { k += (size_t) w; continue; }
		if (w < 0 && errno == EINTR) continue;
		if (w < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) break;
		close (m_in); m_in = -1;				// (fini : tick le dira)
		m_wq.clear ();
		return;
	}
	m_wq.erase (0, k);
}
void Session::line (const std::string &s) { if (m_in >= 0) { m_wq += s; m_wq += '\n'; flush (); } }
void Session::drain (int &fd, std::string &to)
{
	char b[8192];
	while (fd >= 0)
	{
		ssize_t n = read (fd, b, sizeof b);
		if (n > 0) { to.append (b, (size_t) n); continue; }
		if (n < 0 && errno == EINTR) continue;
		if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) return;
		close (fd); fd = -1;
	}
}

// ---- la conversation ---------------------------------------------------------------------------------------------------------
void Session::add (int role, const std::string &t) { msgs.push_back ({ role, t, {} }); m_open = false; rev++; }
void Session::ai (const char *t)
{
	if (!m_open || msgs.empty () || msgs.back ().role != AI) { msgs.push_back ({ AI, "", {} }); m_open = true; }
	msgs.back ().text += t;
	rev++;
}
void Session::end ()
{
	busy = false; m_stopAt = 0; m_open = false;
	rev++;
	m_host.turn (false);
}
void Session::reset ()
{
	stop ();
	if (busy) end ();
	msgs.clear ();
	m_pending.clear ();
	m_ready = false;
	rev++;
}
bool Session::send (const std::string &shown, const std::string &prompt, const std::vector<std::string> &refs, const std::vector<File> &files)
{
	if (busy) return false;
	msgs.push_back ({ USER, shown, refs });
	m_open = false;
	rev++;
	if (m_pid <= 0)
	{
		std::string why;
		if (!start (why)) { add (ERROR, why); return false; }
		if (msgs.size () > 1 && !recalled) add (INFO, m_host.tr ("(nouvelle session de Claude : elle ne se souvient pas de ce qui précède)"));
		line (std::string ("{\"type\":\"control_request\",\"request_id\":\"init\",\"request\":{\"subtype\":\"initialize\",\"sdkMcpServers\":[\"") + m_host.name () + "\"]}}");
	}
	json::Writer w (false);
	w.beginObj (); w.key ("type"); w.str ("user"); w.key ("message");
	w.beginObj (); w.key ("role"); w.str ("user"); w.key ("content"); w.beginArr ();
	for (const File &f : files) source (w, f.mime == "application/pdf" ? "document" : "image", f.mime, f.data);
	w.beginObj (); w.key ("type"); w.str ("text"); w.key ("text"); w.str (prompt.c_str ()); w.endObj ();
	w.endArr (); w.endObj (); w.endObj ();
	if (m_ready) line (w.data ());
	else m_pending.push_back (w.data ());
	busy = true; m_delta = false; m_stopAt = 0; recalled = false;
	m_host.turn (true);
	return true;
}
void Session::interrupt ()
{
	if (!busy || m_pid <= 0 || m_stopAt) return;
	line ("{\"type\":\"control_request\",\"request_id\":\"stop\",\"request\":{\"subtype\":\"interrupt\"}}");
	m_stopAt = now ();
}
static std::string last_lines (std::string s)
{
	while (!s.empty () && (s.back () == '\n' || s.back () == '\r')) s.pop_back ();
	size_t at = s.size ();
	for (int k = 0; k < 4 && at != std::string::npos && at; k++) at = s.rfind ('\n', at - 1);
	return at == std::string::npos || !at ? s : s.substr (at + 1);
}
void Session::tick ()
{
	if (m_pid <= 0) return;
	flush ();
	drain (m_out, m_rb);
	drain (m_err, m_tail);
	if (m_tail.size () > 2000) m_tail.erase (0, m_tail.size () - 1500);
	int st = 0;
	pid_t r = waitpid (m_pid, &st, WNOHANG);
	bool gone = r == m_pid || (r < 0 && errno == ECHILD);
	if (gone) { m_status = r == m_pid ? st : 0; drain (m_out, m_rb); drain (m_err, m_tail); m_pid = -1; close_all (); }
	size_t a = 0, e;
	while ((e = m_rb.find ('\n', a)) != std::string::npos)
	{
		std::string l = m_rb.substr (a, e - a);
		a = e + 1;
		on_line (l.c_str ());
		if (a > m_rb.size ()) return;				// (la conversation a ete remise a zero par un outil)
	}
	m_rb.erase (0, a);
	if (gone)
	{
		m_ready = false; m_pending.clear ();
		if (!busy) return;
		if (WIFEXITED (m_status) && WEXITSTATUS (m_status) == 127)
			add (ERROR, m_host.tr ("Claude Code n'est pas installé : installez le paquet claude-code, puis connectez-vous une fois dans un terminal (claude)."));
		else
		{
			std::string t = last_lines (m_tail);
			add (ERROR, std::string (m_host.tr ("Claude Code s'est arrêté.")) + (t.empty () ? "" : "\n") + t);
		}
		end ();
	}
	else if (busy && m_stopAt && now () - m_stopAt > 4)
	{
		stop ();
		add (INFO, m_host.tr ("Arrêté."));
		end ();
	}
}

// ---- les lignes de Claude Code -----------------------------------------------------------------------------------------------------
void Session::reply (const char *id, const char *js)
{
	json::Writer w (false);
	w.beginObj (); w.key ("type"); w.str ("control_response"); w.key ("response");
	w.beginObj (); w.key ("subtype"); w.str ("success"); w.key ("request_id"); w.str (id); w.key ("response"); w.raw (js);
	w.endObj (); w.endObj ();
	line (w.data ());
}
void Session::mcp (const char *id, const json::Value &m)
{
	const char *method = m["method"].asStr ("");
	json::Writer w (false);
	w.beginObj (); w.key ("mcp_response"); w.beginObj ();
	if (m.has ("id"))
	{
		w.key ("jsonrpc"); w.str ("2.0"); w.key ("id"); w.value (m["id"]);
		if (!strcmp (method, "initialize"))
		{
			w.key ("result"); w.beginObj ();
			w.key ("protocolVersion"); w.str (m["params"]["protocolVersion"].asStr ("2025-06-18"));
			w.key ("capabilities"); w.beginObj (); w.key ("tools"); w.beginObj (); w.endObj (); w.endObj ();
			w.key ("serverInfo"); w.beginObj (); w.key ("name"); w.str (m_host.name ()); w.key ("version"); w.str ("1"); w.endObj ();
			w.endObj ();
		}
		else if (!strcmp (method, "tools/list")) { w.key ("result"); w.beginObj (); w.key ("tools"); m_host.list (w); w.endObj (); }
		else if (!strcmp (method, "tools/call"))
		{
			std::string tool = m["params"]["name"].asStr (""), text;
			m_host.image.clear ();
			bool ok = m_host.call (tool, m["params"]["arguments"], text);
			add (TOOL, std::string (ok ? "+" : "!") + tool + (ok ? "" : " : " + text));
			w.key ("result"); w.beginObj ();
			w.key ("content"); w.beginArr ();
			if (!m_host.image.empty ()) { w.beginObj (); w.key ("type"); w.str ("image"); w.key ("data"); w.str (m_host.image.c_str ()); w.key ("mimeType"); w.str ("image/png"); w.endObj (); m_host.image.clear (); }
			w.beginObj (); w.key ("type"); w.str ("text"); w.key ("text"); w.str (text.c_str ()); w.endObj (); w.endArr ();
			if (!ok) { w.key ("isError"); w.boolean (true); }
			w.endObj ();
		}
		else if (!strcmp (method, "ping")) { w.key ("result"); w.beginObj (); w.endObj (); }
		else { w.key ("error"); w.beginObj (); w.key ("code"); w.num (-32601); w.key ("message"); w.str ("method not found"); w.endObj (); }
	}
	w.endObj (); w.endObj ();
	reply (id, w.data ());
}
void Session::on_line (const char *s)
{
	while (*s == ' ' || *s == '\r') s++;
	json::Doc d;
	if (*s != '{' || !d.parse (s)) return;
	const json::Value &r = d.root (), &type = r["type"];
	if (is (type, "control_request"))
	{
		if (is (r["request"]["subtype"], "mcp_message")) mcp (r["request_id"].asStr (""), r["request"]["message"]);
		else reply (r["request_id"].asStr (""), "{}");
	}
	else if (is (type, "control_response"))
	{
		if (!is (r["response"]["request_id"], "init")) return;
		if (is (r["response"]["subtype"], "error")) add (ERROR, r["response"]["error"].asStr (m_host.tr ("Claude Code refuse les outils de l'app.")));
		m_ready = true;
		for (const std::string &p : m_pending) line (p);
		m_pending.clear ();
	}
	else if (is (type, "stream_event"))
	{
		const json::Value &ev = r["event"];
		if (is (ev["type"], "content_block_delta") && is (ev["delta"]["type"], "text_delta")) { m_delta = true; ai (ev["delta"]["text"].asStr ("")); }
		else if (is (ev["type"], "content_block_start")) m_open = false;
	}
	else if (is (type, "assistant"))
	{
		if (m_delta) return;						// (son texte est venu par morceaux)
		for (const json::Value *b = r["message"]["content"].first (); b; b = b->next)
			if (is ((*b)["type"], "text")) { m_open = false; ai ((*b)["text"].asStr ("")); }
	}
	else if (is (type, "result"))
	{
		if (!busy) return;
		if (r["is_error"].asBool (false) || strcmp (r["subtype"].asStr ("success"), "success"))
		{
			if (m_stopAt) add (INFO, m_host.tr ("Arrêté."));
			else
			{
				std::string t = r["result"].asStr ("");
				if (t.empty ())
				{
					t = r["subtype"].asStr ("error");
					for (const json::Value *e = r["errors"].first (); e; e = e->next) { std::string x = e->asStr (""); if (x.empty ()) x = (*e)["message"].asStr (""); if (!x.empty ()) t += "\n" + x; }
					std::string l = last_lines (m_tail);
					if (!l.empty ()) t += "\n" + l;
				}
				m_tail.clear ();
				for (const char *k : { "API key", "/login", "uthenticat", "OAuth" })
					if (t.find (k) != std::string::npos) { t += std::string ("\n") + m_host.tr ("Connectez-vous une fois dans un terminal : claude"); break; }
				add (ERROR, "Claude Code : " + t);
			}
		}
		end ();
	}
}

} // namespace copilot
