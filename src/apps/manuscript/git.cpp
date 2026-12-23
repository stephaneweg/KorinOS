//
// git.cpp -- git en process, ses messages, et la suite d'un envoi : commit, fusion, push (git.h)
//
#include "git.h"
#include <dirent.h>
#include <errno.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;
#ifndef GIT
#define GIT	"/bin/git"
#endif
#ifndef ASKPASS
#define ASKPASS	"/apps/manuscript.app/main"
#endif

namespace ms {

static bool has (const Str &s, const char *w) { return s.find (w) != Str::npos; }
static bool begins (const Str &s, const char *w) { return s.compare (0, strlen (w), w) == 0; }
static Str real (const Str &p)						// git ne connait pas « HOME: »
{
	if (!begins (p, "HOME:")) return p;
	const char *h = getenv ("HOME");
	Str r = p.substr (5);
	return Str (h && *h ? h : "/home") + (r.empty () || r[0] == '/' ? r : "/" + r);
}
Str git_url (const Str &typed)
{
	Str u = trim (typed);
	if (begins (u, "ssh://git@")) { u = "https://" + u.substr (10); }
	else if (begins (u, "git@"))					// git@github.com:qui/roman.git
	{
		u = u.substr (4);
		size_t c = u.find (':');
		if (c != Str::npos) u[c] = '/';
		u = "https://" + u;
	}
	else if (!u.empty () && !has (u, "://") && u[0] != '/' && !begins (u, "HOME:")) u = "https://" + u;
	for (const char *w : { "/-/tree/", "/tree/", "/-/blob/", "/blob/", "?", "#" }) { size_t k = u.find (w); if (begins (u, "http") && k != Str::npos) u.erase (k); }
	while (u.size () > 1 && u.back () == '/') u.pop_back ();
	return u;
}
Str git_name (const Str &url)
{
	Str n = url.substr (url.rfind ('/') == Str::npos ? 0 : url.rfind ('/') + 1);
	if (n.size () > 4 && n.compare (n.size () - 4, 4, ".git") == 0) n.erase (n.size () - 4);
	return n;
}
Str git_remote (const Str &dir)
{
	Str s, d = dir;
	for (int up = 0; up < 2; up++)					// (le roman, ou le depot qui le contient)
	{
		if (read_file (d + "/.git/config", s))
		{
			bool in = false;
			for (const Str &raw : split (s, '\n'))
			{
				Str l = trim (raw);
				if (!l.empty () && l[0] == '[') in = l == "[remote \"origin\"]";
				else if (in && begins (l, "url")) { size_t e = l.find ('='); if (e != Str::npos) return trim (l.substr (e + 1)); }
			}
			return "";
		}
		size_t k = d.rfind ('/');
		if (k == Str::npos) break;
		d = d.substr (0, k);
	}
	return "";
}
bool git_tracks (const Str &root, const Str &path) { Str s; return read_file (root + "/.git/index", s) && s.find (path) != Str::npos; }
bool remove_tree (const Str &dir)
{
	DIR *d = opendir (dir.c_str ());
	if (!d) return false;
	std::vector<Str> v;
	while (struct dirent *e = readdir (d)) { Str n = e->d_name; if (n != "." && n != "..") v.push_back (dir + "/" + n); }
	closedir (d);
	bool ok = true;
	for (const Str &p : v)
	{
		struct stat st;
		if (lstat (p.c_str (), &st) == 0 && S_ISDIR (st.st_mode)) ok = remove_tree (p) && ok;
		else { chmod (p.c_str (), 0644); ok = unlink (p.c_str ()) == 0 && ok; }	// (les objets de git sont en lecture seule)
	}
	return rmdir (dir.c_str ()) == 0 && ok;
}
int git_answer (const char *question)
{
	const char *v = getenv (question && strstr (question, "sername") ? "MANUSCRIPT_GIT_USER" : "MANUSCRIPT_GIT_PASS");
	if (!v || !*v) return 1;
	printf ("%s\n", v);
	return 0;
}

// ---- un process git -------------------------------------------------------------------------------------------------------------
int Git::run (const std::vector<Str> &args, Str *out)
{
	if (out) out->clear ();
	if (m_stop) return -1;
	std::vector<Str> a = { GIT };
	if (m_t.what != GT_CLONE) { a.push_back ("-C"); a.push_back (real (m_t.dir)); }
	a.insert (a.end (), args.begin (), args.end ());
	std::vector<char *> argv;
	for (Str &s : a) argv.push_back (&s[0]);
	argv.push_back (0);
	std::vector<Str> env;
	for (char **e = environ; *e; e++) if (!begins (*e, "GIT_") && !begins (*e, "MANUSCRIPT_")) env.push_back (*e);
	env.push_back ("GIT_TERMINAL_PROMPT=0");			// (pas de terminal : jamais de question sans reponse)
	env.push_back ("GIT_EDITOR=true");
	if (!m_t.pass.empty ()) { env.push_back ("GIT_ASKPASS=" ASKPASS); env.push_back ("MANUSCRIPT_GIT_USER=" + m_t.user); env.push_back ("MANUSCRIPT_GIT_PASS=" + m_t.pass); }
	std::vector<char *> envp;
	for (Str &s : env) envp.push_back (&s[0]);
	envp.push_back (0);
	int p[2];
	if (pipe (p) != 0) return -1;
	posix_spawn_file_actions_t fa;
	posix_spawn_file_actions_init (&fa);
	posix_spawn_file_actions_addopen (&fa, 0, "/dev/null", 0, 0);
	posix_spawn_file_actions_adddup2 (&fa, p[1], 1);
	posix_spawn_file_actions_adddup2 (&fa, p[1], 2);
	posix_spawn_file_actions_addclose (&fa, p[0]);
	if (p[1] > 2) posix_spawn_file_actions_addclose (&fa, p[1]);
	pid_t pid = 0;
	int r = posix_spawn (&pid, GIT, &fa, 0, argv.data (), envp.data ());
	posix_spawn_file_actions_destroy (&fa);
	close (p[1]);
	if (r != 0) { close (p[0]); if (out) *out = strerror (r); return -1; }
	m_pid = pid;
	char b[2048];
	for (;;)
	{
		ssize_t k = read (p[0], b, sizeof b);
		if (k < 0 && errno == EINTR) continue;
		if (k <= 0) break;
		if (out && out->size () < 200000) out->append (b, (size_t) k);
	}
	close (p[0]);
	int st = 0;
	while (waitpid (pid, &st, 0) < 0 && errno == EINTR) ;
	m_pid = 0;
	return m_stop ? -1 : WIFEXITED (st) ? WEXITSTATUS (st) : -1;
}
bool Git::fail (const Str &out)						// -> faux ; why et detail d'apres ce que git a dit
{
	Str l = fold (out);
	why = m_stop ? GW_CANCEL
		: has (l, "could not read username") || has (l, "could not read password") || has (l, "authentication failed") || has (l, "error: 401") || has (l, "error: 403") || has (l, "unable to get password") || has (l, "permission to ") ? GW_AUTH
		: has (l, "repository not found") || has (l, "error: 404") || has (l, "does not appear to be a git repository") || has (l, "does not exist") || (has (l, "repository '") && has (l, "not found")) ? GW_NOTFOUND
		: has (l, "could not resolve") || has (l, "failed to connect") || has (l, "timed out") || has (l, "couldn't connect") || has (l, "connection ") ? GW_NET
		: has (l, "[rejected]") || has (l, "[remote rejected]") ? GW_REFUSED : GW_OTHER;
	detail = trim (out);
	if (detail.size () > 600) detail = detail.substr (detail.size () - 600);
	while (!detail.empty () && ((unsigned char) detail[0] & 0xC0) == 0x80) detail.erase (0, 1);
	if (!m_t.pass.empty ()) for (size_t k; (k = detail.find (m_t.pass)) != Str::npos; ) detail.replace (k, m_t.pass.size (), "...");
	return false;
}

// ---- les fichiers d'origine --------------------------------------------------------------------------------------------------------
bool Git::put_files (const std::vector<Str> &who)
{
	Str o;
	std::vector<Str> add = { "add", "--" }, com = who, tail;
	for (auto &f : m_t.files)
	{
		Str p = m_t.root + "/" + f.first;
		if (!write_file (p, f.second)) { detail = f.first; why = GW_OTHER; for (auto &g : m_t.files) { run ({ "checkout", "--quiet", "--", ":(top,literal)" + g.first }); if (&g == &f) break; } return false; }
		tail.push_back (":(top,literal)" + f.first);
	}
	add.insert (add.end (), tail.begin (), tail.end ());
	for (const Str &x : { Str ("commit"), Str ("--quiet"), Str ("-m"), m_t.message.empty () ? Str ("Manuscrit") : m_t.message, Str ("--") }) com.push_back (x);
	com.insert (com.end (), tail.begin (), tail.end ());
	if (run (add, &o) != 0 || run (com, &o) != 0)
	{
		bool cut = m_stop;
		m_stop = false;
		std::vector<Str> un = { "reset", "--quiet", "--" };
		un.insert (un.end (), tail.begin (), tail.end ());
		run (un);
		for (auto &f : m_t.files) if (run ({ "checkout", "--quiet", "--", ":(top,literal)" + f.first }) != 0) unlink ((m_t.root + "/" + f.first).c_str ());
		m_stop = cut;
		return fail (o);
	}
	return true;
}
void Git::take_back ()							// les changements restent dans le roman : l'envoi suivant les refait
{
	bool cut = m_stop;
	m_stop = false;
	run ({ "reset", "--quiet", "--soft", "HEAD~1" });
	for (auto &f : m_t.files)
	{
		run ({ "reset", "--quiet", "--", ":(top,literal)" + f.first });
		if (run ({ "checkout", "--quiet", "--", ":(top,literal)" + f.first }) != 0) unlink ((m_t.root + "/" + f.first).c_str ());
	}
	m_stop = cut;
}

// ---- le travail ------------------------------------------------------------------------------------------------------------------
void Git::work ()
{
	Str o, branch, head;
	if (access (GIT, 0) != 0) { why = GW_NOGIT; return; }
	if (m_t.what == GT_CLONE)
	{
		if (run ({ "clone", "--quiet", "--", real (m_t.url), real (m_t.dir) }, &o) != 0) { fail (o); return; }
		changed = true;
		return;
	}
	// le depot : celui du dossier, sinon un neuf
	bool fresh = run ({ "rev-parse", "--show-toplevel" }, &o) != 0;
	if (fresh && run ({ "init", "--quiet", "-b", "main" }, &o) != 0) { fail (o); return; }
	if (run ({ "remote", "get-url", "origin" }, &o) != 0) { if (!m_t.url.empty () && run ({ "remote", "add", "origin", real (m_t.url) }, &o) != 0) { fail (o); return; } }
	else if (!m_t.url.empty () && trim (o) != real (m_t.url) && run ({ "remote", "set-url", "origin", real (m_t.url) }, &o) != 0) { fail (o); return; }
	if (run ({ "symbolic-ref", "--short", "HEAD" }, &branch) != 0) { fail (branch); return; }
	branch = trim (branch);
	std::vector<Str> who;						// un commit demande un nom : celui de l'auteur, si git n'en a pas
	if (run ({ "config", "user.name" }, &o) != 0) { who.push_back ("-c"); who.push_back ("user.name=" + (m_t.author.empty () ? Str ("Manuscrit") : m_t.author)); }
	if (run ({ "config", "user.email" }, &o) != 0) { who.push_back ("-c"); who.push_back ("user.email=manuscrit@localhost"); }
	auto as = [&] (std::vector<Str> v) { v.insert (v.begin (), who.begin (), who.end ()); return v; };
	// 1. ce qui a change dans le roman : un commit (removed/ reste ici)
	if (m_t.own && run ({ "add", "-A", "--", ".", ":(exclude)removed" }, &o) != 0) { fail (o); return; }
	int diff = !m_t.own ? 0 : run ({ "diff", "--cached", "--quiet", "--", "." }, &o);
	if (diff == 1)
	{
		if (run (as ({ "commit", "--quiet", "-m", m_t.message.empty () ? Str ("Manuscrit") : m_t.message, "--", "." }), &o) != 0) { fail (o); return; }
	}
	else if (diff != 0) { fail (o); return; }
	// 2. ce que le depot a de plus : une fusion
	if (run ({ "fetch", "--quiet", "origin" }, &o) != 0) { fail (o); return; }
	const Str there = "origin/" + branch;
	bool remote = run ({ "rev-parse", "--verify", "--quiet", "refs/remotes/" + there }, &o) == 0;
	if (remote && run ({ "merge-base", "--is-ancestor", there, "HEAD" }, &o) != 0)
	{
		if (run ({ "rev-parse", "HEAD" }, &head) != 0) { fail (head); return; }
		head = trim (head);
		if (run (as ({ "merge", "--quiet", "--no-edit", "--allow-unrelated-histories", there }), &o) != 0)
		{
			Str files;
			run ({ "diff", "--name-only", "--diff-filter=U" }, &files);
			bool cut = m_stop;
			m_stop = false;					// (defaire va jusqu'au bout)
			run ({ "merge", "--abort" });
			m_stop = cut;
			fail (o);
			if (!trim (files).empty ()) { why = GW_CONFLICT; detail = trim (files); }
			return;
		}
		Novel n;						// les deux cotes ont pu ajouter une scene au meme numero
		if (load_novel (m_t.dir, n)) { run ({ "reset", "--quiet", "--merge", head }); why = GW_CONFLICT; detail = "novel.md"; return; }
		changed = true;
	}
	// 3. l'envoi
	if (m_t.what != GT_SEND) return;
	if (!m_t.files.empty ())
	{
		if (changed) { why = GW_AGAIN; return; }		// (les fichiers viennent de changer : a refaire d'apres eux)
		if (!put_files (who)) return;
	}
	if (remote && run ({ "rev-parse", "HEAD", there }, &o) == 0) { std::vector<Str> v = split (trim (o), '\n'); if (v.size () == 2 && v[0] == v[1]) return; }
	if (run ({ "push", "--quiet", "-u", "origin", "HEAD:refs/heads/" + branch }, &o) != 0) { fail (o); if (!m_t.files.empty ()) take_back (); return; }
	sent = true;
}
void *Git::body (void *me) { Git *g = (Git *) me; g->work (); if (g->m_stop) g->why = GW_CANCEL; g->m_run = false; return 0; }
void Git::start (const GitTask &t)
{
	wait ();
	m_t = t;
	why = GW_OK; detail.clear (); changed = sent = false;
	m_stop = false;
	m_run = true;
	m_started = pthread_create (&m_th, 0, body, this) == 0;
	if (!m_started) { m_run = false; why = GW_OTHER; }
}
void Git::cancel () { m_stop = true; int p = m_pid; if (p > 0) kill (p, SIGTERM); }
void Git::wait () { if (m_started) pthread_join (m_th, 0); m_started = false; }
Git::~Git () { if (m_run) cancel (); wait (); }

} // namespace ms
