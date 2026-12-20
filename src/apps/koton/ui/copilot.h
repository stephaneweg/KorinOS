//
// ui/copilot.h -- the copilot: a chat with Claude on the right of the window (it takes the browser's place), Claude
// being the Claude Code CLI with the user's own login (package claude-code), the one /bin/llm runs for "claude-code".
//
// One CLI process per conversation, kept running: `claude -p --input-format stream-json --output-format stream-json`.
// Its tools are Koton's (ui/copilot_tools.h) and nothing else (--tools "": no files, no shell), served IN this process
// as an "sdk" MCP server: the CLI asks for them by control_request lines on its stdout ("mcp_message": initialize,
// tools/list, tools/call) and Koton answers with control_response lines on its stdin -- the pipes, no socket, no helper.
// The pipes are read at each tick of the window: the tools run on the UI's thread, between two frames.
//
// One message, one undo step (copilotBeginTurn / copilotEndTurn). The conversation is the song's: New, Open and an AI
// composition start another one. "AI instruction..." (the arrangement's menus) sends the copilot a precise reference of
// the place clicked (copilotTargetPrompt). Files can be joined to a message: images, PDF, text, .kson / .sq, MIDI.
//
#ifndef _koton_copilot_h
#define _koton_copilot_h

#include "ui/copilot_tools.h"
#include "ui/dialogs.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

namespace kui {

// ---- the system prompt ----------------------------------------------------------------------------------------------------------
static const char *const COPILOT_SYSTEM =
	"Tu es le copilote de Koton, le studio de composition de KorinOS. L'utilisateur te parle depuis un panneau de chat a cote de "
	"son morceau ; tu agis sur le morceau ouvert avec les outils mcp__koton__* comme une personne qui utiliserait le logiciel : "
	"pistes (instrument, batterie, accords), blocs (riffs, accords, accompagnements, lignes melodiques, batterie, polyrythmes, "
	"generateurs), plugins et leurs parametres, effets, automation, tonalite, mesure, tempo, marqueurs, transport.\n\n"
	"Le modele de Koton :\n"
	"- Le morceau a des pistes ; la derniere est la piste d'accords (silencieuse) : elle donne l'harmonie que suivent les "
	"accompagnements (ChordArticulation), les lignes melodiques, les anneaux et la basse. Change l'harmonie avec set_chords / "
	"set_chord / add_cadence / chain_progression, pas en ecrivant des notes.\n"
	"- Une piste est une suite de blocs (items) ; chaque bloc a un type (PlayRiff, Pattern, DrumKit, ChordArticulation, "
	"MelodicLine, PolyDrum, MelodicPoly, PolyChord, Cadence, KotonGenerator) et des champs (get_module, update_module). "
	"Un riff (PlayRiff) joue des notes explicites (set_notes).\n"
	"- Positions : mesures et temps numerotes a partir de 1 (temps = noires ; en 6/8, 3 temps par mesure). Les notes d'un "
	"bloc partent de son debut, en temps. Hauteurs en MIDI (60 = do central). Pistes et blocs par leur index.\n"
	"- Les noms et index des styles, qualites d'accords, motifs de batterie, contours... viennent de list_catalog : ne devine "
	"pas. describe_module_type donne les champs d'un type de bloc et leurs valeurs par defaut ; list_plugins les plugins.\n\n"
	"Methode : commence par get_overview (puis get_track / get_module / get_chords si besoin). Fais les changements demandes, "
	"pas d'autres. Verifie au besoin avec get_notes. Chacun de tes messages est une seule etape d'annulation pour l'utilisateur "
	"(Ctrl+Z). Ne lance la lecture (transport) que si on te le demande.\n\n"
	"Fichiers joints : l'utilisateur peut joindre des references (images de partitions ou de grilles, PDF, MIDI decrit en "
	"texte, morceaux .kson/.sq, texte). Inspire-t'en ou reproduis-les quand il le demande, avec les outils.\n"
	"Instruction ciblee : un message qui commence par [Instruction ciblee] vient du menu « Instruction IA... » ; il decrit "
	"precisement l'endroit vise (piste, bloc, mesure, section, accord en vigueur). Agis a cet endroit-la.\n\n"
	"Reponds en francais, brievement : ce que tu as fait, en une ou deux phrases, ou ta question si la demande est ambigue. "
	"Pas de Markdown lourd.";

// ---- the CLI process: its pipes, without blocking ----------------------------------------------------------------------------------
class ClaudeProc
{
public:
	ClaudeProc () : m_pid (-1), m_in (-1), m_out (-1), m_err (-1), m_woff (0), m_roff (0), m_status (0) { m_errTail[0] = 0; }
	~ClaudeProc () { stop (); }
	bool running () const { return m_pid > 0; }
	const char *errTail () const { return m_errTail; }
	void clearErrTail () { m_errTail[0] = 0; }
	int exitStatus () const { return m_status; }

	// claude: CLAUDECODE_CLI, else /bin/claude, else the PATH (as /bin/llm finds it)
	bool start (const char *model, char *why, int cap)
	{
		stop ();
		const char *cli = getenv ("CLAUDECODE_CLI");
		if (!cli || !cli[0]) cli = access ("/bin/claude", F_OK) == 0 ? "/bin/claude" : "claude";
		static const char *const mcp = "{\"mcpServers\":{\"koton\":{\"type\":\"sdk\",\"name\":\"koton\"}}}";
		const char *argv[40]; int ac = 0;
		argv[ac++] = "claude"; argv[ac++] = "-p";
		argv[ac++] = "--input-format"; argv[ac++] = "stream-json";
		argv[ac++] = "--output-format"; argv[ac++] = "stream-json";
		argv[ac++] = "--verbose"; argv[ac++] = "--include-partial-messages";
		if (model && model[0]) { argv[ac++] = "--model"; argv[ac++] = model; }
		argv[ac++] = "--tools"; argv[ac++] = "";
		argv[ac++] = "--strict-mcp-config"; argv[ac++] = "--mcp-config"; argv[ac++] = mcp;
		argv[ac++] = "--allowedTools"; argv[ac++] = "mcp__koton__*";
		argv[ac++] = "--setting-sources"; argv[ac++] = "";
		argv[ac++] = "--no-session-persistence";
		argv[ac++] = "--system-prompt"; argv[ac++] = COPILOT_SYSTEM;
		argv[ac] = 0;
		// the environment without what makes the CLI think it is run by another agent; an API key left out when
		// Claude Code has its own login (a stale key would win over it: "Invalid API key")
		bool login = false;
		const char *home = getenv ("HOME");
		if (home && home[0]) { char c[512]; snprintf (c, sizeof c, "%s/.claude/.credentials.json", home); login = access (c, F_OK) == 0; }
		static char *envp[4096]; int en = 0;
		for (char **e = environ; *e && en < 4090; e++)
		{
			if (!strncmp (*e, "CLAUDECODE=", 11) || !strncmp (*e, "CLAUDE_CODE_CHILD_SESSION=", 26) || !strncmp (*e, "CLAUDE_CODE_ENTRYPOINT=", 23)
				|| !strncmp (*e, "CLAUDE_CODE_SSE_PORT=", 21)) continue;
			if (login && !strncmp (*e, "ANTHROPIC_API_KEY=", 18)) continue;
			envp[en++] = *e;
		}
		envp[en] = 0;
		signal (SIGPIPE, SIG_IGN);		// (a CLI that ended: write says EPIPE, Koton lives on)
		int in[2], o[2], er[2];
		if (pipe (in)) { snprintf (why, cap, "%s", TR ("cannot make the pipes")); return false; }
		if (pipe (o)) { close (in[0]); close (in[1]); snprintf (why, cap, "%s", TR ("cannot make the pipes")); return false; }
		if (pipe (er)) { close (in[0]); close (in[1]); close (o[0]); close (o[1]); snprintf (why, cap, "%s", TR ("cannot make the pipes")); return false; }
		posix_spawn_file_actions_t fa;
		posix_spawn_file_actions_init (&fa);
		posix_spawn_file_actions_adddup2 (&fa, in[0], 0);
		posix_spawn_file_actions_adddup2 (&fa, o[1], 1);
		posix_spawn_file_actions_adddup2 (&fa, er[1], 2);
		posix_spawn_file_actions_addclose (&fa, in[1]); posix_spawn_file_actions_addclose (&fa, o[0]); posix_spawn_file_actions_addclose (&fa, er[0]);
		pid_t pid = 0;
		int e = (strchr (cli, '/') ? posix_spawn : posix_spawnp) (&pid, cli, &fa, 0, (char *const *) argv, envp);
		posix_spawn_file_actions_destroy (&fa);
		close (in[0]); close (o[1]); close (er[1]);
		if (e) { close (in[1]); close (o[0]); close (er[0]); snprintf (why, cap, "%s", TR ("Claude Code (claude) cannot be started: is the claude-code package installed?")); return false; }
		fcntl (in[1], F_SETFL, fcntl (in[1], F_GETFL, 0) | O_NONBLOCK);
		fcntl (o[0], F_SETFL, fcntl (o[0], F_GETFL, 0) | O_NONBLOCK);
		fcntl (er[0], F_SETFL, fcntl (er[0], F_GETFL, 0) | O_NONBLOCK);
		fcntl (in[1], F_SETFD, FD_CLOEXEC); fcntl (o[0], F_SETFD, FD_CLOEXEC); fcntl (er[0], F_SETFD, FD_CLOEXEC);
		m_pid = pid; m_in = in[1]; m_out = o[0]; m_err = er[0];
		m_wq.clear (); m_woff = 0; m_rbuf.clear (); m_roff = 0; m_errTail[0] = 0; m_status = 0;
		return true;
	}
	// a line queued for its stdin (written as it takes it: a big image does not block the window)
	void writeLine (const char *s, unsigned long n)
	{
		if (m_in < 0) return;
		for (unsigned long i = 0; i < n; i++) m_wq.push (s[i]);
		m_wq.push ('\n');
		flush ();
	}
	// the pipes served: -> false when the process has ended (its last lines still to read)
	bool pump ()
	{
		if (m_pid <= 0) return false;
		flush ();
		drain (m_out, true);
		drain (m_err, false);
		int st = 0;
		pid_t r = waitpid (m_pid, &st, WNOHANG);
		if (r == m_pid || (r < 0 && errno == ECHILD))
		{
			m_status = r == m_pid ? st : 0;
			drain (m_out, true); drain (m_err, false);
			m_pid = -1;
			closeAll ();
			return false;
		}
		return true;
	}
	// the next whole line read, false: none yet
	bool nextLine (Vec<char> &line)
	{
		for (int i = m_roff; i < m_rbuf.size (); i++)
			if (m_rbuf[i] == '\n')
			{
				line.clear ();
				for (int k = m_roff; k < i; k++) line.push (m_rbuf[k]);
				line.push (0);
				m_roff = i + 1;
				if (m_roff > 65536 && m_roff * 2 > m_rbuf.size ())		// (the read part dropped now and then)
				{
					Vec<char> rest; for (int k = m_roff; k < m_rbuf.size (); k++) rest.push (m_rbuf[k]);
					m_rbuf = move (rest); m_roff = 0;
				}
				return true;
			}
		return false;
	}
	void stop ()
	{
		if (m_pid > 0)
		{
			closeIn ();				// (its stdin closed: the CLI ends by itself)
			for (int i = 0; i < 20 && waitpid (m_pid, 0, WNOHANG) == 0; i++) usleep (10000);
			if (kill (m_pid, 0) == 0) { kill (m_pid, SIGTERM); for (int i = 0; i < 50 && waitpid (m_pid, 0, WNOHANG) == 0; i++) usleep (10000); }
			if (kill (m_pid, 0) == 0) { kill (m_pid, SIGKILL); waitpid (m_pid, 0, 0); }
			m_pid = -1;
		}
		closeAll ();
	}
private:
	pid_t m_pid; int m_in, m_out, m_err;
	Vec<char> m_wq; int m_woff;
	Vec<char> m_rbuf; int m_roff;
	char m_errTail[1024];
	int m_status;
	void flush ()
	{
		while (m_in >= 0 && m_woff < m_wq.size ())
		{
			ssize_t w = write (m_in, m_wq.data () + m_woff, (size_t) (m_wq.size () - m_woff));
			if (w > 0) { m_woff += (int) w; continue; }
			if (w < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) break;
			closeIn (); break;			// (EPIPE: it has ended; pump says so)
		}
		if (m_woff >= m_wq.size ()) { m_wq.clear (); m_woff = 0; }
	}
	void drain (int &fd, bool lines)
	{
		char buf[8192];
		for (;;)
		{
			if (fd < 0) return;
			ssize_t n = read (fd, buf, sizeof buf);
			if (n > 0)
			{
				if (lines) for (int i = 0; i < (int) n; i++) m_rbuf.push (buf[i]);
				else
				{
					// the end of stderr kept (what it says when it stops)
					int have = (int) strlen (m_errTail), add = (int) n, cap = (int) sizeof m_errTail - 1;
					if (add >= cap) { memcpy (m_errTail, buf + n - cap, cap); m_errTail[cap] = 0; }
					else { int keep = imin (have, cap - add); memmove (m_errTail, m_errTail + have - keep, keep); memcpy (m_errTail + keep, buf, add); m_errTail[keep + add] = 0; }
				}
				continue;
			}
			if (n == 0 || (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) { close (fd); fd = -1; }
			return;
		}
	}
	void closeIn () { if (m_in >= 0) { close (m_in); m_in = -1; } m_wq.clear (); m_woff = 0; }
	void closeAll () { closeIn (); if (m_out >= 0) { close (m_out); m_out = -1; } if (m_err >= 0) { close (m_err); m_err = -1; } }
};

// ---- files joined to a message ------------------------------------------------------------------------------------------------------
static const char *fileExt (const char *p) { const char *d = strrchr (p, '.'), *s = strrchr (p, '/'); return d && (!s || d > s) ? d + 1 : ""; }
static const char *fileBase (const char *p) { const char *s = strrchr (p, '/'); return s ? s + 1 : p; }
static bool extIn (const char *e, const char *const *list) { for (; *list; list++) if (!strcasecmp (e, *list)) return true; return false; }
static const char *const s_imgExt[] = { "png", "jpg", "jpeg", "gif", "webp", 0 };
static const char *const s_textExt[] = { "txt", "md", "json", "csv", "kson", "sq", "xml", "musicxml", "abc", "ly", "mml", "log", 0 };
static const char *const s_midiExt[] = { "mid", "midi", 0 };
static inline bool copilotFileOk (const char *p)
{
	const char *e = fileExt (p);
	return extIn (e, s_imgExt) || extIn (e, s_textExt) || extIn (e, s_midiExt) || !strcasecmp (e, "pdf");
}
static const char *const COPILOT_FILE_FILTER = "Images, PDF, MIDI, songs, text|*.png;*.jpg;*.jpeg;*.gif;*.webp;*.pdf;*.mid;*.midi;*.kson;*.sq;*.txt;*.md;*.json;*.csv;*.xml;*.musicxml;*.abc";

// a Standard MIDI File in words: its tempo, meter and, per track, its notes "bar:beat midi length velocity"
static bool describeMidi (const unsigned char *b, unsigned n, Vec<char> &out)
{
	auto put = [&] (const char *s) { while (*s) out.push (*s++); };
	char t[256];
	if (n < 14 || memcmp (b, "MThd", 4)) return false;
	unsigned hl = (b[4] << 24) | (b[5] << 16) | (b[6] << 8) | b[7];
	int ntr = (b[10] << 8) | b[11], div = (b[12] << 8) | b[13];
	if (div <= 0 || (div & 0x8000)) return false;		// (SMPTE time: not read)
	unsigned p = 8 + hl;
	int num = 4, den = 4; double bpm = 120; int total = 0;
	snprintf (t, sizeof t, "MIDI : %d piste(s), %d ticks par noire.\n", ntr, div); put (t);
	struct On { int key, ch, vel; unsigned long at; };
	for (int tr = 0; tr < ntr && p + 8 <= n; tr++)
	{
		if (memcmp (b + p, "MTrk", 4)) break;
		unsigned len = (b[p + 4] << 24) | (b[p + 5] << 16) | (b[p + 6] << 8) | b[p + 7];
		unsigned q = p + 8, end = imin ((int) (p + 8 + len), (int) n);
		p = end;
		unsigned long tick = 0; int run = 0;
		Vec<On> on; char name[64] = ""; int chUsed = -1, prog = -1, count = 0;
		Vec<char> notes;
		while (q < end)
		{
			unsigned long dt = 0; int k = 0;
			while (q < end && k < 4) { int c = b[q++]; dt = (dt << 7) | (c & 0x7F); k++; if (!(c & 0x80)) break; }
			tick += dt;
			if (q >= end) break;
			int st = b[q];
			if (st & 0x80) q++; else st = run;
			if (st == 0xFF)
			{
				if (q + 1 > end) break;
				int ty = b[q++]; unsigned long ml = 0; k = 0;
				while (q < end && k < 4) { int c = b[q++]; ml = (ml << 7) | (c & 0x7F); k++; if (!(c & 0x80)) break; }
				if (q + ml > end) break;
				if (ty == 0x03 && !name[0]) { int l = imin ((int) ml, 63); memcpy (name, b + q, l); name[l] = 0; }
				if (ty == 0x51 && ml >= 3 && tick == 0) { unsigned us = (b[q] << 16) | (b[q + 1] << 8) | b[q + 2]; if (us) bpm = 60000000.0 / us; }
				if (ty == 0x58 && ml >= 2 && tick == 0) { num = imax (1, b[q]); den = 1 << imin (5, b[q + 1]); }
				q += ml;
				continue;
			}
			if (st == 0xF0 || st == 0xF7)
			{
				unsigned long ml = 0; k = 0;
				while (q < end && k < 4) { int c = b[q++]; ml = (ml << 7) | (c & 0x7F); k++; if (!(c & 0x80)) break; }
				q += ml; continue;
			}
			run = st;
			int hi = st & 0xF0, ch = st & 15;
			int d1 = q < end ? b[q] : 0, d2 = (hi != 0xC0 && hi != 0xD0 && q + 1 < end) ? b[q + 1] : 0;
			q += (hi == 0xC0 || hi == 0xD0) ? 1 : 2;
			if (hi == 0xC0 && prog < 0) prog = d1;
			if (hi == 0x90 && d2 > 0) { On o = { d1, ch, d2, tick }; on.push (o); chUsed = ch; }
			else if (hi == 0x80 || (hi == 0x90 && d2 == 0))
			{
				for (int i = 0; i < on.size (); i++)
					if (on[i].key == d1 && on[i].ch == ch)
					{
						double beat = (double) on[i].at / div * 4.0 / den * den / 4.0;		// quarters
						double bb = num * 4.0 / den;
						int bar = (int) (beat / bb);
						double inBar = beat - bar * bb;
						double dur = (double) (tick - on[i].at) / div;
						if (total < 4000)
						{
							snprintf (t, sizeof t, "%d:%.2f %d %.2f %d; ", bar + 1, inBar + 1, d1, dur, on[i].vel);
							for (const char *s = t; *s; s++) notes.push (*s);
						}
						count++; total++;
						on.removeAt (i);
						break;
					}
			}
		}
		if (!count) continue;
		snprintf (t, sizeof t, "\nPiste %d%s%s%s, canal %d%s, %d notes (mesure:temps midi duree-en-noires velocite) :\n", tr + 1, name[0] ? " « " : "", name, name[0] ? " »" : "",
			chUsed + 1, chUsed == 9 ? " (batterie)" : "", count);
		put (t);
		if (prog >= 0) { snprintf (t, sizeof t, "programme GM %d (%s)\n", prog, g_names.gm[prog & 127]); put (t); }
		for (int i = 0; i < notes.size (); i++) out.push (notes[i]);
		put ("\n");
	}
	snprintf (t, sizeof t, "\nTempo %.1f BPM, mesure %d/%d.%s\n", bpm, num, den, total > 4000 ? " (notes coupees apres 4000)" : ""); put (t);
	out.push (0);
	return true;
}

// one joined file as a content block (image, document, text) -> false with why
static bool writeAttachment (json::Writer &w, const char *path, char *why, int cap)
{
	const char *e = fileExt (path), *name = fileBase (path);
	unsigned got = 0;
	char *buf = readFile (path, &got);
	if (!buf) { snprintf (why, cap, TR ("cannot read %s"), name); return false; }
	char head[400];
	if (extIn (e, s_imgExt) || !strcasecmp (e, "pdf"))
	{
		bool pdf = !strcasecmp (e, "pdf");
		if (got > (pdf ? 20u : 5u) * 1024 * 1024) { free (buf); snprintf (why, cap, TR ("%s is too big"), name); return false; }
		Str b64; b64encode (buf, (int) got, b64);
		free (buf);
		const char *mt = pdf ? "application/pdf" : !strcasecmp (e, "png") ? "image/png" : !strcasecmp (e, "gif") ? "image/gif" : !strcasecmp (e, "webp") ? "image/webp" : "image/jpeg";
		w.beginObj (); w.key ("type"); w.str (pdf ? "document" : "image");
		w.key ("source"); w.beginObj (); w.key ("type"); w.str ("base64"); w.key ("media_type"); w.str (mt); w.key ("data"); w.str (b64.c ()); w.endObj ();
		w.endObj ();
		snprintf (head, sizeof head, "[Fichier joint : %s]", name);
		w.beginObj (); w.key ("type"); w.str ("text"); w.key ("text"); w.str (head); w.endObj ();
		return true;
	}
	Vec<char> text;
	if (extIn (e, s_midiExt))
	{
		if (!describeMidi ((const unsigned char *) buf, got, text)) { free (buf); snprintf (why, cap, TR ("%s is not a MIDI file Koton reads"), name); return false; }
		free (buf);
	}
	else
	{
		unsigned n = got;
		const unsigned lim = 120000;
		if (n > lim) { n = lim; while (n > 0 && ((unsigned char) buf[n] & 0xC0) == 0x80) n--; }
		for (unsigned i = 0; i < n; i++) text.push (buf[i] ? buf[i] : ' ');
		if (n < got) { const char *cut = "\n[... coupe]"; while (*cut) text.push (*cut++); }
		text.push (0);
		free (buf);
	}
	w.beginObj (); w.key ("type"); w.str ("text");
	Vec<char> all;
	snprintf (head, sizeof head, "[Fichier joint : %s%s]\n", name, extIn (e, s_midiExt) ? " (MIDI decrit en texte)" : !strcasecmp (e, "kson") || !strcasecmp (e, "sq") ? " (morceau Koton, JSON)" : "");
	for (const char *s = head; *s; s++) all.push (*s);
	for (int i = 0; i < text.size () && text[i]; i++) all.push (text[i]);
	all.push (0);
	w.key ("text"); w.str (all.data ());
	w.endObj ();
	return true;
}

// ---- the conversation ---------------------------------------------------------------------------------------------------------------
enum { CM_USER, CM_AI, CM_TOOL, CM_INFO, CM_ERROR };
struct ChatMsg
{
	int role; Str text;
	Vec<Str> lines; int wrapW, wrapLen;			// (its lines, made again when its text or the width change)
	ChatMsg () : role (CM_INFO), wrapW (-1), wrapLen (-1) {}
};

class CopilotSession
{
public:
	Vec<ChatMsg> msgs;
	unsigned rev;				// bumped at each change (the panel redraws)
	bool busy;				// a message is being answered
	char model[24];
	void (*onEdited) ();			// a tool changed the song (the views follow)
	void (*onTurnEnd) (int edits);

	CopilotSession () : rev (1), busy (false), onEdited (0), onTurnEnd (0), m_ready (false), m_sawDelta (false), m_aiOpen (false),
		m_interruptAt (0) { snprintf (model, sizeof model, "sonnet"); }
	~CopilotSession () { m_proc.stop (); }

	// a new conversation (New, Open...): the CLI ended, the chat emptied
	void reset ()
	{
		if (busy) copilotEndTurn ();
		m_proc.stop ();
		msgs.clear ();
		busy = false; m_ready = false; m_pending.clear ();
		rev++;
	}
	// a message: `shown` in the chat, `prompt` to Claude (the same, or a targeted instruction's reference), the files joined
	bool send (const char *shown, const char *prompt, const Vec<Str> &files)
	{
		if (busy) return false;
		if (!m_proc.running ())
		{
			char why[200];
			if (!m_proc.start (model, why, sizeof why)) { add (CM_USER, shown); add (CM_ERROR, why); return false; }
			m_ready = false;
			if (msgs.size ()) add (CM_INFO, TR ("(a new Claude session: it does not remember what was said before)"));
			// the SDK handshake: Koton's MCP server is in this process
			const char *init = "{\"type\":\"control_request\",\"request_id\":\"koton-init\",\"request\":{\"subtype\":\"initialize\",\"sdkMcpServers\":[\"koton\"]}}";
			m_proc.writeLine (init, strlen (init));
		}
		json::Writer w (false);
		w.beginObj ();
		w.key ("type"); w.str ("user");
		w.key ("message"); w.beginObj ();
		w.key ("role"); w.str ("user");
		w.key ("content"); w.beginArr ();
		w.beginObj (); w.key ("type"); w.str ("text"); w.key ("text"); w.str (prompt); w.endObj ();
		for (int i = 0; i < files.size (); i++)
		{
			char why[300];
			if (!writeAttachment (w, files[i].c (), why, sizeof why)) { add (CM_USER, shown); add (CM_ERROR, why); return false; }
		}
		w.endArr ();
		w.endObj ();
		w.endObj ();
		if (!w.ok ()) { add (CM_ERROR, TR ("out of memory")); return false; }
		add (CM_USER, shown);
		for (int i = 0; i < files.size (); i++) { char b[300]; snprintf (b, sizeof b, "%s %s", TR ("Joined:"), fileBase (files[i].c ())); add (CM_INFO, b); }
		if (m_ready) m_proc.writeLine (w.data (), w.size ());
		else m_pending.push (Str (w.data ()));
		busy = true; m_sawDelta = false; m_aiOpen = false; m_interruptAt = 0;
		copilotBeginTurn ();
		rev++;
		return true;
	}
	// Stop: the CLI asked to stop this turn (killed if it does not within 4 s)
	void interrupt ()
	{
		if (!busy || !m_proc.running ()) return;
		const char *s = "{\"type\":\"control_request\",\"request_id\":\"koton-stop\",\"request\":{\"subtype\":\"interrupt\"}}";
		m_proc.writeLine (s, strlen (s));
		m_interruptAt = ticks ();
	}
	// each tick of the window: the pipes read, the CLI's requests answered
	void tick ()
	{
		if (!m_proc.running () && !busy) return;
		bool alive = m_proc.pump ();
		Vec<char> line;
		int n = 0;
		while (m_proc.nextLine (line) && n < 200) { onLine (line.data ()); n++; }
		if (!alive && m_proc.running () == false && busy)
		{
			char m[1400];
			const char *tail = m_proc.errTail ();
			bool missing = WIFEXITED (m_proc.exitStatus ()) && WEXITSTATUS (m_proc.exitStatus ()) == 127;
			if (missing) snprintf (m, sizeof m, "%s", TR ("Claude Code (claude) is not installed: install the claude-code package, then sign in once in a terminal (claude)."));
			else snprintf (m, sizeof m, "%s%s%s", TR ("Claude Code stopped."), tail[0] ? "\n" : "", lastLines (tail));
			add (CM_ERROR, m);
			endTurn ();
		}
		if (busy && m_interruptAt && ticks () - m_interruptAt > 400)
		{
			m_proc.stop ();
			add (CM_INFO, TR ("Stopped."));
			endTurn ();
		}
	}
private:
	ClaudeProc m_proc;
	bool m_ready, m_sawDelta, m_aiOpen;
	unsigned m_interruptAt;
	Vec<Str> m_pending;

	void add (int role, const char *text) { ChatMsg &m = msgs.add (); m.role = role; m.text = text; m_aiOpen = false; rev++; }
	void appendAi (const char *s)
	{
		if (!m_aiOpen || !msgs.size () || msgs.back ().role != CM_AI) { ChatMsg &m = msgs.add (); m.role = CM_AI; m_aiOpen = true; }
		msgs.back ().text.append (s);
		rev++;
	}
	void endTurn ()
	{
		int edits = s_turnEdits;
		copilotEndTurn ();
		busy = false; m_interruptAt = 0; m_aiOpen = false;
		rev++;
		if (onTurnEnd) onTurnEnd (edits);
	}
	static const char *lastLines (const char *s)
	{
		int n = (int) strlen (s), lines = 0;
		while (n > 0 && (s[n - 1] == '\n' || s[n - 1] == '\r')) n--;
		for (int i = n - 1; i >= 0; i--) if (s[i] == '\n' && ++lines == 4) return s + i + 1;
		return s;
	}
	void reply (const char *requestId, const char *responseJson)
	{
		json::Writer w (false);
		w.beginObj (); w.key ("type"); w.str ("control_response");
		w.key ("response"); w.beginObj (); w.key ("subtype"); w.str ("success"); w.key ("request_id"); w.str (requestId);
		w.key ("response"); w.raw (responseJson);
		w.endObj (); w.endObj ();
		m_proc.writeLine (w.data (), w.size ());
	}
	// an MCP message to Koton's server -> its answer (a JSON-RPC response, {} for a notification)
	void mcp (const char *requestId, const json::Value &msg)
	{
		const char *method = msg["method"].asStr ("");
		json::Writer w (false);
		w.beginObj ();
		w.key ("mcp_response");
		if (!msg.has ("id")) { w.beginObj (); w.endObj (); w.endObj (); reply (requestId, w.data ()); return; }
		w.beginObj ();
		w.key ("jsonrpc"); w.str ("2.0");
		w.key ("id"); w.value (msg["id"]);
		if (!strcmp (method, "initialize"))
		{
			w.key ("result"); w.beginObj ();
			w.key ("protocolVersion"); w.str (msg["params"]["protocolVersion"].asStr ("2025-06-18"));
			w.key ("capabilities"); w.beginObj (); w.key ("tools"); w.beginObj (); w.endObj (); w.endObj ();
			w.key ("serverInfo"); w.beginObj (); w.key ("name"); w.str ("koton"); w.key ("version"); w.str ("1"); w.endObj ();
			w.endObj ();
		}
		else if (!strcmp (method, "tools/list")) { w.key ("result"); copilotToolList (w); }
		else if (!strcmp (method, "tools/call"))
		{
			const char *name = msg["params"]["name"].asStr ("");
			Str text; bool err = false, edited = false;
			copilotCall (name, msg["params"]["arguments"], text, &err, &edited);
			// its chip in the chat
			char chip[200]; snprintf (chip, sizeof chip, "%s %s", err ? "\xE2\x9C\x97" : "\xE2\x9C\x93", name);
			ChatMsg &c = msgs.add (); c.role = CM_TOOL; c.text = chip;
			if (err) { c.text.append (": "); c.text.append (text.c ()); }
			m_aiOpen = false; rev++;
			if (edited && onEdited) onEdited ();
			w.key ("result"); w.beginObj ();
			w.key ("content"); w.beginArr (); w.beginObj (); w.key ("type"); w.str ("text"); w.key ("text"); w.str (text.c ()); w.endObj (); w.endArr ();
			if (err) { w.key ("isError"); w.boolean (true); }
			w.endObj ();
		}
		else if (!strcmp (method, "ping")) { w.key ("result"); w.beginObj (); w.endObj (); }
		else { w.key ("error"); w.beginObj (); w.key ("code"); w.num (-32601); w.key ("message"); w.str ("method not found"); w.endObj (); }
		w.endObj ();
		w.endObj ();
		reply (requestId, w.data ());
	}
	void onLine (const char *s)
	{
		while (*s == ' ' || *s == '\r') s++;
		if (*s != '{') return;
		json::Doc d;
		if (!d.parse (s)) return;
		const json::Value &r = d.root ();
		const char *type = r["type"].asStr ("");
		if (!strcmp (type, "control_request"))
		{
			const char *id = r["request_id"].asStr ("");
			const json::Value &req = r["request"];
			if (!strcmp (req["subtype"].asStr (""), "mcp_message")) mcp (id, req["message"]);
			else reply (id, "{}");
			return;
		}
		if (!strcmp (type, "control_response"))
		{
			const json::Value &resp = r["response"];
			if (!strcmp (resp["request_id"].asStr (""), "koton-init"))
			{
				if (!strcmp (resp["subtype"].asStr (""), "error")) { add (CM_ERROR, resp["error"].asStr (TR ("Claude Code refused Koton's tools."))); }
				m_ready = true;
				for (int i = 0; i < m_pending.size (); i++) m_proc.writeLine (m_pending[i].c (), m_pending[i].len ());
				m_pending.clear ();
			}
			return;
		}
		if (!strcmp (type, "stream_event"))
		{
			const json::Value &ev = r["event"];
			if (!strcmp (ev["type"].asStr (""), "content_block_delta") && !strcmp (ev["delta"]["type"].asStr (""), "text_delta"))
			{ m_sawDelta = true; appendAi (ev["delta"]["text"].asStr ("")); }
			else if (!strcmp (ev["type"].asStr (""), "content_block_start")) m_aiOpen = false;
			return;
		}
		if (!strcmp (type, "assistant"))
		{
			if (m_sawDelta) return;					// (its text came by the deltas)
			for (const json::Value *b = r["message"]["content"].first (); b; b = b->next)
				if (!strcmp ((*b)["type"].asStr (""), "text")) { m_aiOpen = false; appendAi ((*b)["text"].asStr ("")); }
			return;
		}
		if (!strcmp (type, "system"))
		{
			if (!strcmp (r["subtype"].asStr (""), "init"))
				for (const json::Value *m = r["mcp_servers"].first (); m; m = m->next)
					if (!strcmp ((*m)["name"].asStr (""), "koton") && strcmp ((*m)["status"].asStr ("connected"), "connected"))
					{ char b[200]; snprintf (b, sizeof b, TR ("Koton's tools are not reachable (%s)."), (*m)["status"].asStr ("")); add (CM_ERROR, b); }
			return;
		}
		if (!strcmp (type, "result"))
		{
			if (r["is_error"].asBool (false) || strcmp (r["subtype"].asStr ("success"), "success"))
			{
				const char *t = r["result"].asStr ("");
				if (m_interruptAt) add (CM_INFO, TR ("Stopped."));
				else
				{
					// the cause: its text, else its errors[] ("error_during_execution" has no text), its terminal_reason, and
					// what the CLI wrote on its stderr (still running: the tail is not shown otherwise)
					char b[1600];
					int o = snprintf (b, sizeof b, "%s %s", TR ("Claude Code:"), t[0] ? t : r["subtype"].asStr ("error"));
					if (!t[0])
					{
						bool first = true;
						for (const json::Value *e = r["errors"].first (); e && o < (int) sizeof b - 8; e = e->next)
						{
							const char *es = e->asStr ("");
							if (!es[0]) es = (*e)["message"].asStr ("");
							if (!es[0]) continue;
							o += snprintf (b + o, sizeof b - o, "%s%s", first ? "\n" : " ; ", es);
							first = false;
						}
					}
					const char *why = r["terminal_reason"].asStr ("");
					if (why[0] && o < (int) sizeof b - 8) o += snprintf (b + o, sizeof b - o, " (%s)", why);
					const char *tail = m_proc.errTail ();
					if (tail[0] && o < (int) sizeof b - 8) o += snprintf (b + o, sizeof b - o, "\n%s", lastLines (tail));
					m_proc.clearErrTail ();				// (not shown again with the next error)
					if (strstr (b, "API key") || strstr (b, "/login") || strstr (b, "authenticat") || strstr (b, "OAuth")) snprintf (b + strlen (b), sizeof b - strlen (b), "\n%s", TR ("Sign in once in a terminal: claude"));
					add (CM_ERROR, b);
				}
			}
			endTurn ();
		}
	}
};

// ---- "AI instruction...": a place of the arrangement in words -------------------------------------------------------------------------
static void tpPut (Vec<char> &o, const char *fmt, ...) __attribute__ ((format (printf, 2, 3)));
static void tpPut (Vec<char> &o, const char *fmt, ...)
{
	char b[1024]; va_list a; va_start (a, fmt); vsnprintf (b, sizeof b, fmt, a); va_end (a);
	for (const char *s = b; *s; s++) o.push (*s);
}
static void tpPos (char *b, int cap, double beat)
{
	int bb = barBeatsOf (g_doc.p), bar = ifloor (beat / bb + 1e-9);
	snprintf (b, cap, "mesure %d, temps %.4g (temps absolu %.4g)", bar + 1, beat - bar * bb + 1, beat);
}
static int sectionAt (double beat)
{
	const Project &p = g_doc.p; int at = -1;
	for (int i = 0; i < p.markers.size (); i++) if (p.markers[i].beat <= beat + 1e-6 && (at < 0 || p.markers[i].beat >= p.markers[at].beat)) at = i;
	return at;
}
static double sectionEnd (int m)
{
	const Project &p = g_doc.p; double e = dmax (p.totalBeats (), p.markers[m].beat);
	for (int i = 0; i < p.markers.size (); i++) if (p.markers[i].beat > p.markers[m].beat + 1e-6 && p.markers[i].beat < e) e = p.markers[i].beat;
	return e;
}
static void tpChords (Vec<char> &o, double from, double len)
{
	Vec<ChordSeg> s = segments (g_doc.p, from, len);
	if (!s.size ()) { tpPut (o, "aucun\n"); return; }
	for (int i = 0; i < s.size () && i < 32; i++)
	{
		char c[40], pos[120]; chordLabel (s[i].root, s[i].quality, g_doc.p.key, c, sizeof c); tpPos (pos, sizeof pos, s[i].start);
		tpPut (o, "%s%s (%s, %.4g temps)", i ? " ; " : "", c, pos, s[i].len);
	}
	tpPut (o, "\n");
}
static void tpTrack (Vec<char> &o, int t)
{
	const Track &tr = g_doc.p.tracks[t];
	tpPut (o, "Piste : index %d « %s », type %s, son : %s, %d bloc(s)\n", t, tr.name.c (), trackTypeName (tr.type), instrumentName (tr), tr.items.size ());
}
static void tpBlock (Vec<char> &o, int t, int i, const char *what)
{
	const Project &p = g_doc.p;
	const Module *m = p.tracks[t].items[i].module;
	char lab[80] = "", pos[120];
	if (m) moduleLabel (p, *m, lab, sizeof lab);
	double s = g_doc.itemStart (t, i), len = g_doc.itemLen (t, i);
	tpPos (pos, sizeof pos, s);
	tpPut (o, "%s : piste %d, bloc index %d, type %s « %s » (id %s), debut %s, longueur %.4g temps\n", what, t, i, m ? m->typeName () : "vide", lab, m ? m->id.c () : "", pos, len);
}
static void copilotTargetPrompt (const AiTarget &a, const char *instruction, Str &prompt, Str &label)
{
	const Project &p = g_doc.p;
	Vec<char> o;
	char pos[120], lab[200];
	int bb = barBeatsOf (p);
	switch (a.kind)
	{
	case AIT_BLOCK:
	{
		const Module *m = p.tracks[a.track].items[a.item].module;
		char ml[80] = ""; if (m) moduleLabel (p, *m, ml, sizeof ml);
		int bar = ifloor (a.beat / bb + 1e-9) + 1;
		snprintf (lab, sizeof lab, "%s « %s », %s %d (%s)", TR ("block"), ml, TR ("bar"), bar, p.tracks[a.track].name.c ());
		tpPut (o, "[Instruction ciblee - un bloc, a une mesure precise]\n");
		tpTrack (o, a.track);
		tpBlock (o, a.track, a.item, "Bloc vise");
		tpPos (pos, sizeof pos, a.beat);
		tpPut (o, "Endroit clique dans le bloc : %s, soit %.4g temps apres le debut du bloc\n", pos, a.beat - g_doc.itemStart (a.track, a.item));
		if (a.item > 0) tpBlock (o, a.track, a.item - 1, "Bloc precedent");
		if (a.item + 1 < p.tracks[a.track].items.size ()) tpBlock (o, a.track, a.item + 1, "Bloc suivant");
		if (m && m->kind == M_PLAYRIFF)
		{
			int users = 0; const char *rid = ((const PlayRiffModule *) m)->riffId.c ();
			for (int u = 0; u < p.tracks.size (); u++) for (int k = 0; k < p.tracks[u].items.size (); k++)
			{ const Module *x = p.tracks[u].items[k].module; if (x && x->kind == M_PLAYRIFF && ((const PlayRiffModule *) x)->riffId == rid) users++; }
			if (users > 1) tpPut (o, "Attention : ce riff est partage par %d blocs (set_notes lui donne sa propre copie, sauf all_copies).\n", users);
		}
		tpPut (o, "Accord en vigueur a cet endroit : "); tpChords (o, a.beat, 0.01);
		tpPut (o, "Accords sous le bloc : "); tpChords (o, g_doc.itemStart (a.track, a.item), g_doc.itemLen (a.track, a.item));
	} break;
	case AIT_TRACK:
		snprintf (lab, sizeof lab, "%s « %s »", TR ("track"), p.tracks[a.track].name.c ());
		tpPut (o, "[Instruction ciblee - une piste]\n");
		tpTrack (o, a.track);
		if (a.beat >= 0)
		{
			tpPos (pos, sizeof pos, a.beat);
			tpPut (o, "Endroit clique (vide, sans bloc) : %s\n", pos);
			int prev = -1, next = -1;
			for (int i = 0; i < p.tracks[a.track].items.size (); i++) { double s = g_doc.itemStart (a.track, i); if (s <= a.beat) prev = i; else if (next < 0) next = i; }
			if (prev >= 0) tpBlock (o, a.track, prev, "Bloc avant cet endroit");
			if (next >= 0) tpBlock (o, a.track, next, "Bloc apres cet endroit");
			tpPut (o, "Accord en vigueur a cet endroit : "); tpChords (o, a.beat, 0.01);
		}
		break;
	case AIT_BAR:
	{
		int bar = ifloor (a.beat / bb + 1e-9);
		double from = bar * (double) bb;
		snprintf (lab, sizeof lab, "%s %d", TR ("bar"), bar + 1);
		tpPut (o, "[Instruction ciblee - une mesure, toutes pistes]\n");
		tpPut (o, "Mesure %d : du temps absolu %.4g a %.4g (%d temps par mesure, %d/%d)\n", bar + 1, from, from + bb, bb, p.timeSigNum, p.timeSigDen);
		tpPut (o, "Accords de la mesure : "); tpChords (o, from, bb);
		for (int t = 0; t < p.tracks.size (); t++)
			for (int i = 0; i < p.tracks[t].items.size (); i++)
			{
				double s = g_doc.itemStart (t, i), e = s + g_doc.itemLen (t, i);
				if (s < from + bb - 1e-6 && e > from + 1e-6) tpBlock (o, t, i, "Bloc qui joue dans cette mesure");
			}
	} break;
	case AIT_SECTION:
	{
		const Marker &mk = p.markers[a.marker];
		double e = sectionEnd (a.marker);
		snprintf (lab, sizeof lab, "%s « %s »", TR ("section"), mk.name.c ());
		tpPut (o, "[Instruction ciblee - une section]\n");
		char p2[120]; tpPos (pos, sizeof pos, mk.beat); tpPos (p2, sizeof p2, e);
		tpPut (o, "Section « %s » (marqueur index %d) : de %s jusqu'a %s (exclu), %.4g mesures\n", mk.name.c (), a.marker, pos, p2, (e - mk.beat) / bb);
		tpPut (o, "Accords de la section : "); tpChords (o, mk.beat, e - mk.beat);
		for (int t = 0; t < p.tracks.size (); t++)
			for (int i = 0; i < p.tracks[t].items.size (); i++)
			{
				double s = g_doc.itemStart (t, i), ie = s + g_doc.itemLen (t, i);
				if (s < e - 1e-6 && ie > mk.beat + 1e-6) tpBlock (o, t, i, "Bloc dans la section");
			}
	} break;
	}
	if (a.kind != AIT_SECTION)
	{
		int s = sectionAt (a.beat >= 0 ? a.beat : 0);
		if (s >= 0 && a.beat >= 0) tpPut (o, "Section : « %s »\n", p.markers[s].name.c ());
	}
	char keyN[80]; keyName (p.key, keyN, sizeof keyN);
	tpPut (o, "Morceau : %s, %d/%d, %.4g BPM\n\n", keyN, p.timeSigNum, p.timeSigDen, p.mainBpm ());
	tpPut (o, "Instruction : ");
	for (const char *s = instruction; *s; s++) o.push (*s);
	o.push (0);
	prompt = o.data ();
	label = lab;
}

// the dialog: what to do there
class AiInstructionDialog : public KDialog
{
public:
	long text;
	Str instruction;
	AiInstructionDialog (const char *target) : KDialog (560, 300, "AI instruction")
	{
		char b[300]; snprintf (b, sizeof b, "%s %s", TR ("For:"), target);
		lab (16, top0 (), width - 32, b);
		lab (16, top0 () + 26, width - 32, TR ("What should the copilot do here?"));
		int y = top0 () + 54, h = height - y - 52;
		text = addCtl (ui_textarea (16, y, width - 32, h, UTA_VSCROLL), 0, 16, y, width - 32, h, -1);
		ui_w_focus (text);
	}
	void onButton (int tag) override
	{
		if (tag == 1)
		{
			const char *t = (const char *) ui_w_get_text (text);
			instruction = t ? t : "";
			const char *s = instruction.c (); while (*s == ' ' || *s == '\n') s++;
			if (!*s) return;			// (nothing asked: the dialog stays)
			close (1);
		}
		else if (tag == 2) close (0);
	}
	bool onKey (long k) override { if (k == 27) { close (0); return true; } return false; }	// (Enter: a new line)
};

// ---- the panel --------------------------------------------------------------------------------------------------------------------------
class CopilotPanel : public View
{
public:
	enum { W = 380, HEAD_H = 40, INPUT_H = 46, CHIP_H = 24, T_SEND = 1, T_NEW, T_CLOSE, T_ATTACH, T_INPUT, T_MODEL };
	CopilotSession session;
	Vec<Str> files;				// joined to the next message
	void (*onClose) ();
	char lastDir[256];

	CopilotPanel (int l, int t, int h) : View (l, t, W, h), onClose (0), m_scrollUp (0), m_rev (0), m_contentH (0), m_busyShown (false), m_hotChip (-1)
	{
		anchor = ANCHOR_TOP | ANCHOR_BOTTOM | ANCHOR_RIGHT;
		snprintf (lastDir, sizeof lastDir, "HOME:/");
		static const char *const models[4] = { "sonnet", "opus", "haiku", "fable" };
		m_model = addCtl (ui_dropdown (110, 8, 96, 24, (long) joinLabels (models, 4)), T_MODEL, 110, 8, 96, 24, UN_CHANGE);
		ui_w_tip (m_model, (long) TR ("The Claude model (a new conversation)"));
		m_new = addCtl (ui_pushbutton (W - 116, 7, 64, 26, (long) TR ("New"), 0), T_NEW, W - 116, 7, 64, 26, UN_ACTIVATE);
		ui_w_tip (m_new, (long) TR ("A new conversation"));
		m_close = addCtl (ui_pushbutton (W - 46, 7, 34, 26, (long) "x", 0), T_CLOSE, W - 46, 7, 34, 26, UN_ACTIVATE);
		ui_w_tip (m_close, (long) TR ("Hide the copilot"));
		int y = h - INPUT_H + 8;
		m_attach = addCtl (ui_pushbutton (10, y, 30, 28, (long) "+", 0), T_ATTACH, 10, y, 30, 28, UN_ACTIVATE);
		ui_w_tip (m_attach, (long) TR ("Join files (images, PDF, MIDI, songs, text)"));
		m_input = addCtl (ui_textbox (46, y, W - 46 - 84, 28, 0), T_INPUT, 46, y, W - 46 - 84, 28, UN_ACTIVATE);
		ui_w_set_range (m_input, 0, 4000, 0, 0);
		ui_textbox_hint (m_input, (long) TR ("Ask the copilot... (Enter)"));
		m_send = addCtl (ui_pushbutton (W - 76, y, 66, 28, (long) TR ("Send"), 0), T_SEND, W - 76, y, 66, 28, UN_ACTIVATE);
		ctlAnchor (m_attach, ANCHOR_LEFT | ANCHOR_BOTTOM); ctlAnchor (m_input, ANCHOR_LEFT | ANCHOR_BOTTOM); ctlAnchor (m_send, ANCHOR_LEFT | ANCHOR_BOTTOM);
	}
	unsigned bgColor () override { return SIDE; }
	void setModel (const char *m)
	{
		static const char *const models[4] = { "sonnet", "opus", "haiku", "fable" };
		int k = 0; for (int i = 0; i < 4; i++) if (!strcmp (models[i], m)) k = i;
		ui_w_set_value (m_model, k);
		snprintf (session.model, sizeof session.model, "%s", models[k]);
	}
	void focusInput () { ui_w_focus (m_input); }
	// a message sent (the input's, or an AI instruction's)
	bool submit (const char *shown, const char *prompt)
	{
		if (session.busy) return false;
		bool ok = session.send (shown, prompt, files);
		files.clear ();
		m_scrollUp = 0;
		invalidate (true);
		return ok;
	}
	void newConversation () { session.reset (); files.clear (); m_scrollUp = 0; invalidate (true); }
	void tick ()
	{
		session.tick ();
		bool busy = session.busy;
		if (session.rev != m_rev || busy != m_busyShown || busy)
		{
			if (busy != m_busyShown) ui_w_set_text (m_send, (long) TR (busy ? "Stop" : "Send"));
			m_busyShown = busy;
			static unsigned lastAnim;
			if (session.rev != m_rev || !busy || ticks () - lastAnim >= 30) { lastAnim = ticks (); m_rev = session.rev; invalidate (true); }
		}
	}
	void onControl (long w, int tag, int code) override
	{
		(void) w;
		if (tag == T_MODEL && code == UN_CHANGE)
		{
			static const char *const models[4] = { "sonnet", "opus", "haiku", "fable" };
			int k = iclamp ((int) ui_w_get_value (m_model), 0, 3);
			if (strcmp (session.model, models[k])) { snprintf (session.model, sizeof session.model, "%s", models[k]); if (onModel) onModel (session.model); newConversation (); }
			return;
		}
		if (code != UN_ACTIVATE) return;
		switch (tag)
		{
		case T_SEND: if (session.busy) { session.interrupt (); return; } /* fall through */
		case T_INPUT:
		{
			if (session.busy) return;
			const char *t = (const char *) ui_w_get_text (m_input);
			Str msg = t ? t : "";
			const char *s = msg.c (); while (*s == ' ') s++;
			if (!*s) return;
			ui_w_set_text (m_input, (long) "");
			submit (msg.c (), msg.c ());
			focusInput ();
		} return;
		case T_NEW: newConversation (); focusInput (); return;
		case T_CLOSE: if (onClose) onClose (); return;
		case T_ATTACH: pickFiles (); return;
		}
	}
	void (*onModel) (const char *model) = 0;
	void pickFiles ()
	{
		char p[256];
		if (!fileOpen (p, sizeof p, lastDir, COPILOT_FILE_FILTER)) return;
		addFile (p);
	}
	bool addFile (const char *p)
	{
		if (!copilotFileOk (p)) { char m[300]; snprintf (m, sizeof m, TR ("The copilot does not read %s files."), fileExt (p)); message ("Koton", m, UM_OK); return false; }
		for (int i = 0; i < files.size (); i++) if (files[i] == p) return true;
		files.push (Str (p));
		const char *sl = strrchr (p, '/');
		if (sl && sl - p < (int) sizeof lastDir) { snprintf (lastDir, sizeof lastDir, "%.*s", (int) (sl - p), p); }
		invalidate (true);
		return true;
	}

	// ---- drawing ----
	int chipsTop () const { return height - INPUT_H - (files.size () ? CHIP_H + 4 : 0); }
	void onDraw () override
	{
		clearView (SIDE);
		vline (0, 0, height, LINE);
		textL (14, 0, HEAD_H, TR ("COPILOT"), ACC, 2);
		hline (0, width, HEAD_H, LINE);
		int top = HEAD_H + 1, bottom = chipsTop () - 2;
		int cw = width - 28;
		// the messages, laid out from the top; the view at the bottom unless scrolled up
		int lh = th () + 3;
		int total = 8;
		for (int i = 0; i < session.msgs.size (); i++) total += msgHeight (session.msgs[i], cw, lh) + 8;
		if (session.busy) total += lh + 4;
		if (!session.msgs.size ()) total = 0;
		m_contentH = total;
		int viewH = bottom - top;
		m_scrollUp = iclamp (m_scrollUp, 0, imax (0, total - viewH));
		int y = top + imin (0, viewH - total) + m_scrollUp + 8;
		ui_clip (0, top, width, bottom - top);
		if (!session.msgs.size ())
		{
			int yy = top + 16;
			yy += wrapText (14, yy, cw, TR ("Ask Claude to change the song: tracks, blocks, chords, drums, plugins, mix, tempo, key... Each answer is one undo step (Ctrl+Z)."), DIM, lh);
			yy += 10;
			wrapText (14, yy, cw, TR ("Right-click a track, a block, the ruler or a section: \"AI instruction...\" points the copilot at that place."), FAINT, lh);
		}
		for (int i = 0; i < session.msgs.size (); i++)
		{
			ChatMsg &m = session.msgs[i];
			int h = msgHeight (m, cw, lh);
			if (y + h >= top && y < bottom) drawMsg (m, y, cw, lh);
			y += h + 8;
		}
		if (session.busy)
		{
			static const char *const dots[4] = { ".", "..", "...", "" };
			char b[64]; snprintf (b, sizeof b, "%s %s", TR ("Claude is working"), dots[(ticks () / 30) % 4]);
			textL (14, y, lh, b, FAINT, 1);
		}
		ui_clip (0, 0, 0, 0);
		// the files joined to the next message
		if (files.size ())
		{
			int cx = 10, cy = chipsTop () + 2;
			for (int i = 0; i < files.size (); i++)
			{
				const char *nm = fileBase (files[i].c ());
				int wdt = imin (tw (nm) + 30, width - 20);
				if (cx + wdt > width - 10 && cx > 10) break;
				box (cx, cy, wdt, CHIP_H - 2, 6, i == m_hotChip ? PANEL2 : FIELD);
				textFit (cx + 8, cy, wdt - 28, CHIP_H - 2, nm, TEXT);
				textL (cx + wdt - 16, cy, CHIP_H - 2, "x", DIM, 2);
				m_chipX[i < 16 ? i : 15] = cx; m_chipW[i < 16 ? i : 15] = wdt;
				cx += wdt + 6;
			}
		}
		hline (0, width, height - INPUT_H, LINE);
	}
	bool onMouse (int mx, int my, int bl, int br, int bm, int wheel) override
	{
		(void) br; (void) bm;
		if (wheel) { m_scrollUp = imax (0, m_scrollUp + wheel * 48); invalidate (true); return true; }
		int hot = -1;
		if (files.size () && my >= chipsTop () && my < chipsTop () + CHIP_H)
			for (int i = 0; i < files.size () && i < 16; i++) if (mx >= m_chipX[i] && mx < m_chipX[i] + m_chipW[i]) hot = i;
		if (hot != m_hotChip) { m_hotChip = hot; invalidate (true); }
		if (m_b.edge (bl, 0) == -1 && hot >= 0) { files.removeAt (hot); m_hotChip = -1; invalidate (true); }
		return true;
	}
private:
	long m_model, m_new, m_close, m_attach, m_input, m_send;
	int m_scrollUp; unsigned m_rev; int m_contentH; bool m_busyShown;
	int m_hotChip, m_chipX[16], m_chipW[16];
	Buttons m_b;

	static int styleOf (int role) { return role == CM_INFO ? 1 : 0; }
	// a message's lines for a width (cut at spaces; "**" dropped)
	void wrap (ChatMsg &m, int w)
	{
		if (m.wrapW == w && m.wrapLen == m.text.len ()) return;
		m.lines.clear (); m.wrapW = w; m.wrapLen = m.text.len ();
		int st = styleOf (m.role);
		const char *s = m.text.c ();
		Vec<char> clean;
		for (const char *p = s; *p; p++) { if (p[0] == '*' && p[1] == '*') { p++; continue; } clean.push (*p); }
		clean.push (0);
		const char *p = clean.data ();
		while (*p)
		{
			char line[512]; int n = 0, lastSpace = -1; const char *q = p;
			while (*q && *q != '\n' && n < 500)
			{
				line[n] = *q; line[n + 1] = 0;
				if (*q == ' ') lastSpace = n;
				if (n > 0 && tw (line, st) > w)
				{
					if (lastSpace > 0) { n = lastSpace; q = p + lastSpace + 1; }
					else while (n > 0 && ((unsigned char) line[n] & 0xC0) == 0x80) { n--; q--; }	// (a whole UTF-8 character)
					break;
				}
				n++; q++;
			}
			line[n] = 0;
			m.lines.push (Str (line));
			p = q;
			if (*p == '\n') p++;
		}
		if (!m.lines.size ()) m.lines.push (Str (""));
	}
	int msgHeight (ChatMsg &m, int cw, int lh)
	{
		int w = m.role == CM_USER ? cw - 40 : m.role == CM_TOOL ? cw - 12 : cw;
		wrap (m, w);
		return m.lines.size () * lh + (m.role == CM_USER || m.role == CM_ERROR ? 10 : 0);
	}
	void drawMsg (ChatMsg &m, int y, int cw, int lh)
	{
		switch (m.role)
		{
		case CM_USER:
		{
			int wmax = 0; for (int k = 0; k < m.lines.size (); k++) wmax = imax (wmax, tw (m.lines[k].c ()));
			int bw = wmax + 20, x = 14 + cw - bw;
			box (x, y, bw, m.lines.size () * lh + 10, 8, PANEL2);
			for (int k = 0; k < m.lines.size (); k++) textL (x + 10, y + 5 + k * lh, lh, m.lines[k].c (), TEXT);
		} break;
		case CM_AI: for (int k = 0; k < m.lines.size (); k++) textL (14, y + k * lh, lh, m.lines[k].c (), TEXT); break;
		case CM_TOOL: for (int k = 0; k < m.lines.size (); k++) textL (26, y + k * lh, lh, m.lines[k].c (), m.text.c ()[0] == '\xE2' && m.text.c ()[2] == '\x97' ? N_DANGER : FAINT); break;
		case CM_INFO: for (int k = 0; k < m.lines.size (); k++) textL (14, y + k * lh, lh, m.lines[k].c (), DIM, 1); break;
		case CM_ERROR:
			box (8, y, cw + 12, m.lines.size () * lh + 10, 6, mixc (SIDE, N_DANGER, 40));
			for (int k = 0; k < m.lines.size (); k++) textL (14, y + 5 + k * lh, lh, m.lines[k].c (), TEXT);
			break;
		}
	}
};

} // namespace kui

#endif
