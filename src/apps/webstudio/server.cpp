//
// server.cpp -- le serveur du site (webd --dev), Jet a cote, et le serveur web de ce PC
//
#include "ui.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

std::vector<Request> g_requests;
static pid_t s_srv = -1, s_jet = -1;
static int s_in = -1, s_out = -1, s_port;
static Str s_buf, s_said;						// s_said : ce que webd a dit avant de partir

int srv_port () { return s_port; }
bool srv_on () { return s_srv > 0; }
static void changed () { ribbon_state (); site_dirty (); redraw_all (); }
static void drop ()
{
	if (s_in >= 0) close (s_in);
	if (s_out >= 0) close (s_out);
	s_in = s_out = -1;
	s_srv = -1;
	s_port = 0;
	s_buf.clear ();
}
void srv_stop ()
{
	if (s_srv <= 0) return;
	if (s_in >= 0 && write (s_in, "quit\n", 5) < 0) {}
	if (s_in >= 0) { close (s_in); s_in = -1; }
	int i = 0;
	for (; i < 20 && waitpid (s_srv, 0, WNOHANG) == 0; i++) usleep (50000);
	if (i == 20) { kill (s_srv, SIGTERM); waitpid (s_srv, 0, 0); }
	drop ();
	changed ();
}
bool srv_start ()
{
	if (s_srv > 0) return true;
	if (!g.site.open ()) return false;
	if (!exists (WEBD)) { tell ("WebStudio", TR ("Le serveur web de Korin n'est pas installé : installez le paquet « Serveur web » (webd) dans Logiciels.")); return false; }
	int in[2], out[2];
	if (pipe (in) != 0) return false;
	if (pipe (out) != 0) { close (in[0]); close (in[1]); return false; }
	posix_spawn_file_actions_t fa;
	posix_spawn_file_actions_init (&fa);
	posix_spawn_file_actions_adddup2 (&fa, in[0], 0);
	posix_spawn_file_actions_adddup2 (&fa, out[1], 1);
	posix_spawn_file_actions_adddup2 (&fa, out[1], 2);
	posix_spawn_file_actions_addclose (&fa, in[1]);
	posix_spawn_file_actions_addclose (&fa, out[0]);
	Str root = real_path (g.site.root);
	const char *argv[] = { WEBD, "--dev", root.c_str (), "--port", "8080", 0 };
	int r = posix_spawn (&s_srv, WEBD, &fa, 0, (char *const *) argv, environ);
	posix_spawn_file_actions_destroy (&fa);
	close (in[0]);
	close (out[1]);
	s_in = in[1]; s_out = out[0];
	s_port = 0;
	s_said.clear ();
	if (r != 0) { drop (); status (TR ("Le serveur n'a pas démarré.")); return false; }
	fcntl (s_out, F_SETFL, fcntl (s_out, F_GETFL) | O_NONBLOCK);
	changed ();
	return true;
}
void srv_reload () { if (s_in >= 0 && write (s_in, "reload\n", 7) < 0) {} }
static void line (const Str &l)
{
	if (begins (l, "# listen ")) { s_port = atoi (l.c_str () + 9); changed (); return; }
	Strs f = split (l, '\t');
	if (l.empty () || l[0] == '#' || f.size () < 6) { if (!trim (l).empty ()) s_said = l; return; }
	Request q;
	q.time = f[0]; q.method = f[1]; q.path = f[2]; q.code = atoi (f[3].c_str ()); q.bytes = atoll (f[4].c_str ()); q.ms = atoi (f[5].c_str ());
	if (f.size () > 6) q.note = f[6];
	if (g_requests.size () >= 1000) g_requests.erase (g_requests.begin (), g_requests.begin () + 200);
	g_requests.push_back (q);
	panel_log ();
	site_dirty ();
}
void srv_poll ()
{
	if (s_srv <= 0) return;
	char b[4096];
	for (ssize_t k; s_out >= 0 && (k = read (s_out, b, sizeof b)) > 0; ) s_buf.append (b, (size_t) k);
	for (size_t e; (e = s_buf.find ('\n')) != Str::npos; ) { Str l = s_buf.substr (0, e); s_buf.erase (0, e + 1); line (l); }
	if (waitpid (s_srv, 0, WNOHANG) == s_srv)			// (parti : une erreur)
	{
		Str why = s_said;
		drop ();
		status (why.empty () ? Str (TR ("Le serveur s'est arrêté.")) : Str (TR ("Le serveur s'est arrêté.")) + " " + why);
		changed ();
	}
}
bool srv_wait ()
{
	if (!srv_start ()) return false;
	for (int i = 0; i < 80 && !s_port && s_srv > 0; i++) { usleep (50000); srv_poll (); }
	if (!s_port) status (TR ("Le serveur ne répond pas encore : réessayez."));
	return s_port > 0;
}
Str srv_url (const Str &rel)
{
	Str p = rel;
	if (base_name (lower (p)) == "index.html") p.erase (p.size () - 10);
	return fmt ("http://localhost:%d/", s_port) + url_encode (p);
}
void open_url (const Str &url)
{
	if (!exists (JET)) { tell ("WebStudio", TR ("Jet n'est pas installé : le paquet « Jet » est dans Logiciels.")); return; }
	s_jet = launch ({ JET, url });
	status (s_jet > 0 ? url : Str (TR ("Jet ne peut pas être lancé.")));
}
void view_in_jet (bool home)
{
	if (!g.site.open ()) return;
	if (dirty_count ()) save_all ();
	if (!srv_wait ()) return;
	Doc *d = g.code ();
	static Str last;
	Str url = srv_url (!home && d && is_page (d->rel) ? d->rel : "");
	if (s_jet > 0 && waitpid (s_jet, 0, WNOHANG) == 0 && (url == last || (d && !is_page (d->rel) && !home))) { srv_reload (); status (TR ("La page est rechargée dans Jet.")); return; }
	last = url;
	open_url (url);
}

// ---- le serveur web de ce PC ---------------------------------------------------------------------------------------------------------------
std::vector<Served> served_sites ()
{
	std::vector<Served> v;
	Str s;
	if (!read_all (SITES_INI, s)) return v;
	for (const Str &raw : split (s, '\n'))
	{
		Str l = trim (raw);
		size_t e = l.find ('=');
		if (begins (l, "[site ")) { Served x; x.name = trim (l.substr (6, l.find (']') - 6)); v.push_back (x); continue; }
		if (v.empty () || e == Str::npos || l[0] == '#') continue;
		Str k = trim (l.substr (0, e)), a = trim (l.substr (e + 1));
		if (k == "root") v.back ().root = a;
		else if (k == "bind") v.back ().binds.push_back (a);
		else if (k == "enabled") v.back ().on = a != "0";
	}
	return v;
}
static bool webd (const Strs &args, Str &out)				// /etc/web est au systeme : la carte d'authd, puis l'uid revient
{
	uid_t was = getuid ();
	if (was != 0 && ui_elevate ((long) TR ("WebStudio veut changer les sites du serveur web de ce PC")) != 0) { out = TR ("Autorisation refusée."); return false; }
	Strs a = { WEBD };
	a.insert (a.end (), args.begin (), args.end ());
	int r = run (a, "", &out);
	if (was != 0 && setuid (was) != 0) {}
	return r == 0;
}
void serve_dialog ()
{
	if (!exists (WEBD)) { tell ("Ce PC", TR ("Le serveur web n'est pas installé (paquet webd).")); return; }
	Served here;
	for (const Served &s : served_sites ()) if (real_path (s.root) == real_path (g.site.root)) here = s;
	std::vector<Field> f (here.name.empty () ? 2 : 3);
	f[0].kind = 4; f[0].label = here.name.empty () ? "Le site sera servi par ce PC, même quand WebStudio est fermé, aux adresses que vous choisissez." : "Ce site est servi par ce PC, même quand WebStudio est fermé.";
	f[1].label = "Adresse"; f[1].value = here.binds.empty () ? Str ("http://*:80") : here.binds[0]; f[1].hint = "http://*:80, https://nom.exemple";
	if (f.size () > 2) { f[2].kind = 2; f[2].label = "En service"; f[2].on = here.on; }
	int away = 0;
	if (!form ("Servir ce site sur ce PC", f, here.name.empty () ? "Servir" : "Appliquer", 520, &away, here.name.empty () ? "" : "Ne plus le servir")) return;
	Str bind = trim (f[1].value), out;
	bool ok;
	if (away) ok = webd ({ "site", "remove", here.name }, out);
	else if (here.name.empty ())
	{
		Str name = g.name;
		for (int k = 2; ; k++) { bool used = false; for (const Served &s : served_sites ()) used = used || s.name == name; if (!used) break; name = g.name + "-" + num (k); }
		ok = webd ({ "site", "add", name, real_path (g.site.root), bind }, out);
	}
	else
	{
		ok = true;
		if (here.binds.empty () || bind != here.binds[0]) { ok = webd ({ "site", "bind", here.name, "add", bind }, out); if (ok && !here.binds.empty ()) ok = webd ({ "site", "bind", here.name, "remove", here.binds[0] }, out); }
		if (ok && f[2].on != here.on) ok = webd ({ "site", f[2].on ? "enable" : "disable", here.name }, out);
	}
	if (!ok) tell ("Ce PC", Str (TR ("Le serveur web n'a pas accepté :")) + "\n\n" + trim (out));
	else status (away ? TR ("Ce PC ne sert plus ce site.") : TR ("Le serveur web de ce PC sert ce site (Réglages › Serveur web)."));
	site_dirty ();
}
