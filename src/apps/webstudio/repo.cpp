//
// repo.cpp -- lancer un programme, et git (repo.h)
//
#include "repo.h"
#include <algorithm>
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;
#ifndef GIT
#define GIT	"/bin/git"
#endif
#ifndef ASKPASS
#define ASKPASS	"/apps/webstudio.app/main"
#endif

namespace ws {

Str real_path (const Str &p)
{
	if (!begins (p, "HOME:")) return p;
	const char *h = getenv ("HOME");
	Str r = p.substr (5);
	return Str (h && *h ? h : "/home") + (r.empty () || r[0] == '/' ? r : "/" + r);
}
static pthread_mutex_t s_cwd = PTHREAD_MUTEX_INITIALIZER;			// (posix_spawn part du dossier courant : un seul lancement a la fois)
static int spawn (pid_t *pid, posix_spawn_file_actions_t *fa, const Strs &args, const Str &dir, const Strs &env)
{
	std::vector<char *> a, e;
	for (const Str &s : args) a.push_back ((char *) s.c_str ());
	a.push_back (0);
	Strs all;
	for (char **p = environ; *p; p++) if (!begins (*p, "GIT_") && !begins (*p, "WEBSTUDIO_")) all.push_back (*p);
	all.insert (all.end (), env.begin (), env.end ());
	for (const Str &s : all) e.push_back ((char *) s.c_str ());
	e.push_back (0);
	pthread_mutex_lock (&s_cwd);
	char was[600] = "";
	if (!dir.empty ()) { if (!getcwd (was, sizeof was)) was[0] = 0; if (chdir (real_path (dir).c_str ()) != 0) { pthread_mutex_unlock (&s_cwd); return errno; } }
	int r = posix_spawn (pid, a[0], fa, 0, a.data (), e.data ());
	if (was[0] && chdir (was) != 0) r = r ? r : 0;
	pthread_mutex_unlock (&s_cwd);
	return r;
}
int run (const Strs &args, const Str &dir, Str *out, const Strs &env, std::atomic<bool> *stop, bool errors)
{
	if (out) out->clear ();
	int p[2];
	if (pipe (p) != 0) return -1;
	posix_spawn_file_actions_t fa;
	posix_spawn_file_actions_init (&fa);
	posix_spawn_file_actions_addopen (&fa, 0, "/dev/null", 0, 0);
	if (!errors) posix_spawn_file_actions_addopen (&fa, 2, "/dev/null", 1, 0);
	posix_spawn_file_actions_adddup2 (&fa, p[1], 1);
	if (errors) posix_spawn_file_actions_adddup2 (&fa, p[1], 2);
	posix_spawn_file_actions_addclose (&fa, p[0]);
	if (p[1] > 2) posix_spawn_file_actions_addclose (&fa, p[1]);
	pid_t pid = 0;
	int r = spawn (&pid, &fa, args, dir, env);
	posix_spawn_file_actions_destroy (&fa);
	close (p[1]);
	if (r != 0) { close (p[0]); if (out) *out = args[0] + " : " + strerror (r); return -1; }
	char b[4096];
	bool cut = false;
	for (;;)
	{
		if (stop && *stop && !cut) { kill (pid, SIGTERM); cut = true; }
		struct pollfd q = { p[0], POLLIN, 0 };
		int k = poll (&q, 1, 100);
		if (k < 0 && errno != EINTR) break;
		if (k <= 0) continue;
		ssize_t n = read (p[0], b, sizeof b);
		if (n < 0 && errno == EINTR) continue;
		if (n <= 0) break;
		if (out && out->size () < 4000000) out->append (b, (size_t) n);
	}
	close (p[0]);
	int st = 0;
	while (waitpid (pid, &st, 0) < 0 && errno == EINTR) ;
	return cut ? -1 : WIFEXITED (st) ? WEXITSTATUS (st) : -1;
}
int launch (const Strs &args, const Str &dir) { pid_t pid = 0; return spawn (&pid, 0, args, dir, {}) == 0 ? (int) pid : -1; }

// ---- git -----------------------------------------------------------------------------------------------------------------------------------------
Str repo_url (const Str &typed)
{
	Str u = trim (typed);
	if (begins (u, "ssh://git@")) u = "https://" + u.substr (10);
	else if (begins (u, "git@")) { u = u.substr (4); size_t c = u.find (':'); if (c != Str::npos) u[c] = '/'; u = "https://" + u; }
	else if (!u.empty () && !has (u, "://") && u[0] != '/' && !begins (u, "HOME:")) u = "https://" + u;
	if (begins (u, "http")) for (const char *w : { "/-/tree/", "/tree/", "/-/blob/", "/blob/", "?", "#" }) { size_t k = u.find (w); if (k != Str::npos) u.erase (k); }
	while (u.size () > 1 && u.back () == '/') u.pop_back ();
	return u;
}
int git_answer (const char *q)
{
	const char *v = getenv (q && strstr (q, "sername") ? "WEBSTUDIO_GIT_USER" : "WEBSTUDIO_GIT_PASS");
	if (!v || !*v) return 1;
	printf ("%s\n", v);
	return 0;
}
int Repo::git_ (const Strs &args, Str *out, bool errors)
{
	Strs a = { GIT, "-c", "core.quotepath=off" }, env = { "GIT_TERMINAL_PROMPT=0", "GIT_EDITOR=true", "GIT_MERGE_AUTOEDIT=no" };
	if (!root.empty ()) { a.push_back ("-C"); a.push_back (real_path (root)); }
	a.insert (a.end (), args.begin (), args.end ());
	if (!pass.empty ()) { env.push_back ("GIT_ASKPASS=" ASKPASS); env.push_back ("WEBSTUDIO_GIT_USER=" + user); env.push_back ("WEBSTUDIO_GIT_PASS=" + pass); }
	return run (a, "", out, env, stop, errors);
}
bool Repo::fail (const Str &out)
{
	Str l = lower (out);
	why = stop && *stop ? GW_STOP
		: has (l, "could not read username") || has (l, "could not read password") || has (l, "authentication failed") || has (l, "error: 401") || has (l, "error: 403") || has (l, "unable to get password") || has (l, "permission to ") ? GW_AUTH
		: has (l, "repository not found") || has (l, "error: 404") || has (l, "does not appear to be a git repository") || has (l, "does not exist") || (has (l, "repository '") && has (l, "not found")) ? GW_NOTFOUND
		: has (l, "could not resolve") || has (l, "failed to connect") || has (l, "timed out") || has (l, "couldn't connect") || has (l, "connection ") ? GW_NET
		: has (l, "conflict") || has (l, "would be overwritten") ? GW_CONFLICT
		: has (l, "[rejected]") || has (l, "[remote rejected]") ? GW_REFUSED : GW_OTHER;
	detail = trim (out);
	if (detail.size () > 700) detail = detail.substr (detail.size () - 700);
	while (!detail.empty () && ((unsigned char) detail[0] & 0xC0) == 0x80) detail.erase (0, 1);
	if (!pass.empty ()) detail = replaced (detail, pass, "...");
	return false;
}
Strs Repo::who ()								// un commit demande un nom : un de remplacement si git n'en a pas
{
	Strs v;
	Str o;
	if (git_ ({ "config", "user.name" }, &o) != 0) { v.push_back ("-c"); v.push_back ("user.name=WebStudio"); }
	if (git_ ({ "config", "user.email" }, &o) != 0) { v.push_back ("-c"); v.push_back ("user.email=webstudio@localhost"); }
	return v;
}
bool Repo::read ()
{
	why = GW_OK; detail.clear ();
	repo = false; branch.clear (); url.clear (); ahead = behind = 0; tracked = false; changes.clear (); branches.clear ();
	git = access (GIT, 0) == 0;
	if (!git) { why = GW_NOGIT; return false; }
	Str o;
	if (git_ ({ "rev-parse", "--show-prefix" }, &o) != 0) return true;	// (pas de depot)
	repo = true;
	m_prefix = trim (o);
	if (git_ ({ "status", "--porcelain=v1", "-z", "--branch", "--untracked-files=all", "--", "." }, &o, false) != 0) return fail (o);
	Strs f = split (o, '\0');
	for (size_t i = 0; i < f.size (); i++)
	{
		const Str &l = f[i];
		if (l.size () < 4) continue;
		if (begins (l, "## "))
		{
			Str b = l.substr (3);
			for (const char *w : { "No commits yet on ", "Initial commit on " }) if (begins (b, w)) b.erase (0, strlen (w));
			size_t k = b.find ('[');
			if (k != Str::npos)
			{
				size_t a = b.find ("ahead ", k), c = b.find ("behind ", k);
				if (a != Str::npos) ahead = atoi (b.c_str () + a + 6);
				if (c != Str::npos) behind = atoi (b.c_str () + c + 7);
				if (b.find ("gone", k) == Str::npos) tracked = true;
				b.erase (k);
			}
			k = b.find ("...");
			if (k != Str::npos) { if (f[0].find ("[gone]") == Str::npos) tracked = true; b.erase (k); }
			branch = trim (b);
			continue;
		}
		Diff d;
		char x = l[0], y = l[1];
		Str p = l.substr (3);
		if (x == 'R' || x == 'C') { if (i + 1 < f.size ()) d.from = f[++i]; d.what = 'R'; }
		else d.what = x == 'U' || y == 'U' || (x == 'A' && y == 'A') || (x == 'D' && y == 'D') ? 'U' : x == '?' || x == 'A' ? 'A' : x == 'D' || y == 'D' ? 'D' : 'M';
		if (!begins (p, m_prefix.c_str ())) continue;
		d.rel = p.substr (m_prefix.size ());
		if (begins (d.from, m_prefix.c_str ())) d.from.erase (0, m_prefix.size ());
		changes.push_back (d);
	}
	if (git_ ({ "diff", "--numstat", "-z", "--no-renames", "HEAD", "--", "." }, &o, false) == 0)
		for (const Str &l : split (o, '\0'))
		{
			Strs c = split (l, '\t');
			if (c.size () < 3 || !begins (c[2], m_prefix.c_str ())) continue;
			Str rel = c[2].substr (m_prefix.size ());
			for (Diff &d : changes) if (d.rel == rel) { d.binary = c[0] == "-"; d.plus = atoi (c[0].c_str ()); d.minus = atoi (c[1].c_str ()); }
		}
	for (Diff &d : changes) if (d.what == 'A' && !d.plus && !d.binary)	// (un nouveau fichier : ses lignes)
	{
		Str s, p = join (root, d.rel);
		if (!is_text (d.rel) || file_size (p) > 1 << 20) d.binary = true;
		else if (read_all (p, s)) d.plus = (int) std::count (s.begin (), s.end (), '\n') + (!s.empty () && s.back () != '\n');
	}
	std::sort (changes.begin (), changes.end (), [] (const Diff &a, const Diff &b) { return a.rel < b.rel; });
	if (git_ ({ "remote", "get-url", "origin" }, &o, false) == 0) url = trim (o);
	if (git_ ({ "for-each-ref", "--format=%(refname:short)", "refs/heads", "refs/remotes/origin" }, &o, false) == 0)
		for (const Str &l : split (o, '\n'))
		{
			Str b = trim (l);
			if (begins (b, "origin/")) b.erase (0, 7);
			if (b.empty () || b == "HEAD" || b == "origin" || std::find (branches.begin (), branches.end (), b) != branches.end ()) continue;
			branches.push_back (b);
		}
	return true;
}
bool Repo::create ()
{
	Str o, p = root + "/.gitignore";
	if (git_ ({ "init", "--quiet", "-b", "main" }, &o) != 0) return fail (o);
	if (!exists (p)) write_all (p, "# ce que WebStudio garde pour lui (l'envoi, les rapports)\n.webstudio/\n");
	return true;
}
bool Repo::commit (const Strs &files, const Str &message)
{
	Str o;
	Strs add = { "add", "-A", "--" }, com = who ();
	for (const char *x : { "commit", "--quiet", "-m" }) com.push_back (x);
	com.push_back (message);
	com.push_back ("--");
	for (const Str &f : files) { add.push_back (":(literal)" + f); com.push_back (":(literal)" + f); }
	if (git_ (add, &o) != 0 || git_ (com, &o) != 0) return fail (o);
	return true;
}
bool Repo::push ()
{
	Str o;
	if (git_ ({ "symbolic-ref", "--short", "HEAD" }, &o) != 0) return fail (o);
	Str b = trim (o);
	return git_ ({ "push", "--quiet", "-u", "origin", "HEAD:refs/heads/" + b }, &o) == 0 || fail (o);
}
bool Repo::pull ()
{
	Str o;
	if (git_ ({ "symbolic-ref", "--short", "HEAD" }, &o) != 0) return fail (o);
	const Str there = "origin/" + trim (o);
	if (git_ ({ "fetch", "--quiet", "origin" }, &o) != 0) return fail (o);
	if (git_ ({ "rev-parse", "--verify", "--quiet", "refs/remotes/" + there }, &o) != 0) return true;	// (rien de ce cote)
	Strs a = who ();
	for (const Str &x : { Str ("merge"), Str ("--quiet"), Str ("--no-edit"), there }) a.push_back (x);
	if (git_ (a, &o) == 0) return true;
	Str files;
	git_ ({ "diff", "--name-only", "--diff-filter=U" }, &files, false);
	std::atomic<bool> *s = stop;
	stop = 0;								// (defaire va jusqu'au bout)
	Str x;
	git_ ({ "merge", "--abort" }, &x);
	stop = s;
	fail (o);
	if (!trim (files).empty ()) { why = GW_CONFLICT; detail = trim (files); }
	return false;
}
bool Repo::switch_to (const Str &name, bool fresh)
{
	Str o;
	if (fresh && git_ ({ "check-ref-format", "--branch", name }, &o) != 0) return fail (o);
	return git_ (fresh ? Strs { "checkout", "--quiet", "-b", name } : Strs { "checkout", "--quiet", name, "--" }, &o) == 0 || fail (o);
}
bool Repo::undo (const Diff &d)
{
	Str o;
	if (d.what == 'A') return true;
	if (d.what == 'R') { if (git_ ({ "reset", "--quiet", "--", ":(literal)" + d.rel, ":(literal)" + d.from }, &o) != 0) return fail (o); return git_ ({ "checkout", "--quiet", "HEAD", "--", ":(literal)" + d.from }, &o) == 0 || fail (o); }
	return git_ ({ "checkout", "--quiet", "HEAD", "--", ":(literal)" + d.rel }, &o) == 0 || fail (o);
}
bool Repo::connect (const Str &u)
{
	Str o;
	bool had = git_ ({ "remote", "get-url", "origin" }, &o) == 0;
	return git_ ({ "remote", had ? "set-url" : "add", "origin", real_path (u) }, &o) == 0 || fail (o);
}
bool Repo::clone (const Str &u, const Str &dir) { Str o; root.clear (); return git_ ({ "clone", "--quiet", "--", real_path (u), real_path (dir) }, &o) == 0 || fail (o); }
bool Repo::diff (const Diff &d, Str &out)
{
	if (d.what == 'A')							// (git ne le connait pas encore : tout est neuf)
	{
		Str s;
		out.clear ();
		if (d.binary || !read_all (join (root, d.rel), s)) return false;
		for (const Str &l : split (s, '\n')) out += "+" + l + "\n";
		return true;
	}
	return git_ ({ "diff", "--no-color", "--no-ext-diff", "HEAD", "--", ":(literal)" + d.rel }, &out, false) == 0 || fail (out);
}
bool Repo::before (const Str &rel, Str &out) { return git_ ({ "show", "HEAD:./" + rel }, &out, false) == 0; }
bool Repo::log (std::vector<Commit> &v, int most)
{
	Str o;
	v.clear ();
	if (git_ ({ "log", "-n", num (most), "--date=format:%Y-%m-%d %H:%M", "--format=%h%x09%ad%x09%an%x09%s", "--", "." }, &o, false) != 0) return fail (o);
	for (const Str &l : split (o, '\n'))
	{
		Strs f = split (l, '\t');
		if (f.size () < 4) continue;
		Commit c;
		c.id = f[0]; c.when = f[1]; c.who = f[2]; c.text = f[3];
		v.push_back (c);
	}
	return true;
}

} // namespace ws
