//
// publish.h -- Base on the web (docs/DESIGN-BASE-DE-DONNEES.md, screen j ; study §10): « Publier sur le web… » of a form
// or a report (exposed or not, to whom, what may be done: korin_web, web.h ; written in the base, nothing asked), and
// « Publier cette base… » once by base: a site of webd (or a new one), the addresses' prefix, the account that reads
// the base (the user's), then the line « handler = PREFIXE fastcgi /apps/base.app/web/baseweb db=… user=… » written by
// « webd site handler » with elevation (/etc/web is the system's). baseweb (web/baseweb.cpp) serves what is exposed.
//
#ifndef _base_publish_h
#define _base_publish_h

#include <pwd.h>
#include <spawn.h>
#include <sys/wait.h>
#include "ui.h"
#include "web.h"

extern char **environ;

namespace bu {

static const char *BASEWEB = "/apps/base.app/web/baseweb";

static std::string me_name ()
{
	struct passwd *pw = getpwuid (getuid ());
	return pw && pw->pw_name ? pw->pw_name : "user";
}
// the base's path as webd's worker reads it: absolute (the dialogs give vfs's aliases, HOME:/… : webd is uid 0, for
// whom HOME: is another folder ; study §7.1)
static std::string abs_path (const std::string &p)
{
	auto starts = [&] (const char *a) { return !strncasecmp (p.c_str (), a, strlen (a)); };
	const char *h = getenv ("HOME");
	std::string home = h && *h == '/' ? h : "/home";
	while (home.size () > 1 && home.back () == '/') home.pop_back ();
	if (starts ("HOME:/")) return home + "/" + p.substr (6);
	if (starts ("PUBLIC:/")) return "/home/public/" + p.substr (8);
	if (starts ("APPS:/")) return "/apps/" + p.substr (6);
	return p;
}
// a path in a handler's line: no space (the line is cut at the spaces) -> %20, % -> %25
static std::string pct (const std::string &s)
{
	std::string o;
	for (unsigned char c : s) { if (c == ' ' || c == '%' || c < 0x20) { char b[4]; snprintf (b, sizeof b, "%%%02X", c); o += b; } else o += (char) c; }
	return o;
}
static std::string url_part (const std::string &s)
{
	std::string o;
	for (unsigned char c : s)
	{
		if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') o += (char) c;
		else { char b[4]; snprintf (b, sizeof b, "%%%02X", c); o += b; }
	}
	return o;
}

// ---- the sites of webd (/etc/web/sites.ini, read only here) ---------------------------------------------------------------
struct WSite { std::string name, root; std::vector<std::string> binds; std::vector<std::string> handlers; };
static std::vector<WSite> web_sites ()
{
	std::vector<WSite> v;
	FILE *f = fopen ("/etc/web/sites.ini", "r");
	if (!f) return v;
	char line[1200];
	while (fgets (line, sizeof line, f))
	{
		std::string l = line;
		while (!l.empty () && (l.back () == '\n' || l.back () == '\r' || l.back () == ' ')) l.pop_back ();
		size_t a = l.find_first_not_of (" \t");
		if (a == std::string::npos) continue;
		l = l.substr (a);
		if (l.compare (0, 6, "[site ") == 0 && l.back () == ']') { WSite s; s.name = l.substr (6, l.size () - 7); v.push_back (s); continue; }
		if (v.empty ()) continue;
		size_t eq = l.find ('=');
		if (eq == std::string::npos) continue;
		std::string k = l.substr (0, eq), val = l.substr (eq + 1);
		while (!k.empty () && k.back () == ' ') k.pop_back ();
		size_t b = val.find_first_not_of (" \t"); val = b == std::string::npos ? "" : val.substr (b);
		if (k == "root") v.back ().root = val;
		else if (k == "bind") v.back ().binds.push_back (val);
		else if (k == "handler") v.back ().handlers.push_back (val);
	}
	fclose (f);
	return v;
}
// where this base is published: the site's first address, the prefix ("" : not published)
static std::string published_url (const std::string &dbPath)
{
	std::string want = "db=" + pct (abs_path (dbPath));
	for (const WSite &s : web_sites ())
		for (const std::string &h : s.handlers)
		{
			if (h.find (BASEWEB) == std::string::npos) continue;
			bool mine = false;
			for (size_t p = 0; p < h.size ();) { size_t e = h.find (' ', p); std::string t = h.substr (p, e == std::string::npos ? std::string::npos : e - p); if (t == want) mine = true; if (e == std::string::npos) break; p = e + 1; }
			if (!mine) continue;
			std::string prefix = h.substr (0, h.find (' '));
			if (prefix == "/") prefix.clear ();
			std::string b = s.binds.empty () ? "http://*:80" : s.binds[0];
			size_t star = b.find ("://*");
			if (star != std::string::npos) b.replace (star + 3, 1, "localhost");
			return b + prefix;
		}
	return "";
}

// ---- « Publier sur le web… » of a form or a report ------------------------------------------------------------------------------
static void web_dialog (const char *kind, const std::string &name)
{
	bool form = !strcmp (kind, "form");
	WebPub w;
	bool had = web_get (g_db, kind, name, w);
	std::string me = me_name ();
	if (!had) { w.audience = AU_USERS; w.principals = me; w.mode = MD_READ; }
	// (who: me alone, every account, these accounts and groups, anyone)
	int who = w.audience == AU_ANYONE ? 3 : w.audience == AU_ACCOUNTS ? 1 : (w.principals == me ? 0 : 2);
	long d = ui_dialog_begin (540, form ? 470 : 470, (long) TR ("Publier sur le web"));
	dlg_title ((std::string (TR (form ? "Le formulaire " : "L'\xC3\xA9tat ")) + name + TR (" sur le web")).c_str (), 500);
	memset (s_dlgFields, 0, sizeof s_dlgFields);
	int y = 56;
	long ex = ui_checkbox (20, y, 500, 28, (long) TR (form ? "Exposer ce formulaire" : "Exposer cet \xC3\xA9tat"), w.expose);
	y += 40;
	std::string url = published_url (g_db.path);
	std::string addr = url.empty () ? std::string (TR ("La base n'est pas encore publi\xC3\xA9" "e : Fichier \xE2\x80\xBA Publier cette base sur le web\xE2\x80\xA6"))
		: std::string (TR ("Adresse : ")) + url + (form ? "/Forms/" : "/Reports/") + url_part (name);
	ui_label (20, y, 500, 40, (long) addr.c_str (), ULB_DIM | ULB_WRAP);
	y += 46;
	if (name.find_first_of (":\\") != std::string::npos || name[0] == '.')
	{
		ui_label (20, y, 500, 20, (long) TR ("Ce nom ne passe pas dans une adresse (\xC2\xAB : \xC2\xBB, \xC2\xAB \\ \xC2\xBB, un point au d\xC3\xA9" "but) : renommez-le."), ULB_DIM);
		y += 26;
	}
	ui_label (20, y, 500, 20, (long) TR ("Qui peut l'ouvrir"), ULB_DIM);
	std::string items = std::string (TR ("Moi seulement (")) + me + ")|" + TR ("Tout compte Korin de cette machine|Ces comptes et ces groupes|Tout visiteur, sans connexion");
	long wb = ui_dropdown (20, y + 22, 500, 32, (long) items.c_str ());
	ui_w_set_value (wb, who);
	y += 62;
	ui_label (20, y, 500, 20, (long) TR ("Comptes et @groupes (s\xC3\xA9par\xC3\xA9s par des virgules : anne, @compta)"), ULB_DIM);
	long pb = ui_textbox (20, y + 22, 500, 32, 0);
	ui_w_set_text (pb, (long) (who == 2 ? w.principals : std::string ()).c_str ());
	s_dlgFields[0] = pb;
	y += 66;
	long mb = 0, pdf = 0, csv = 0;
	if (form)
	{
		ui_label (20, y, 500, 20, (long) TR ("Ce qu'ils peuvent faire"), ULB_DIM);
		mb = ui_dropdown (20, y + 22, 500, 32, (long) TR ("Lire|Ajouter seulement (un formulaire de contact : aucun enregistrement n'est montré)|Lire, ajouter et modifier|Lire, ajouter, modifier et supprimer"));
		ui_w_set_value (mb, w.mode);
		y += 66;
	}
	else
	{
		pdf = ui_checkbox (20, y, 240, 28, (long) TR ("Le PDF de l'\xC3\xA9tat"), w.pdf);
		csv = ui_checkbox (270, y, 250, 28, (long) TR ("Ses lignes en CSV"), w.csv);
		y += 44;
	}
	long e = ui_dialog_button (d, 0, (long) TR ("Enregistrer"), 1, UB_DEFAULT, 520);
	ui_dialog_button (d, 1, (long) TR ("Annuler"), 0, 0, e);
	ui_dialog_cancel (d, 0);
	long r = ui_dialog_run (d, (long) dlg_fn, 0);
	WebPub n = w;
	n.expose = ui_w_get_value (ex) != 0;
	int k = (int) ui_w_get_value (wb);
	std::string pr = (const char *) ui_w_get_text (pb);
	if (mb) n.mode = (int) ui_w_get_value (mb);
	if (pdf) { n.pdf = ui_w_get_value (pdf) != 0; n.csv = ui_w_get_value (csv) != 0; }
	ui_dialog_end (d);
	if (r != 1) return;
	n.audience = k == 3 ? AU_ANYONE : k == 1 ? AU_ACCOUNTS : AU_USERS;
	n.principals = k == 0 ? me : k == 2 ? pr : std::string ();
	if (k == 2 && pr.empty ()) { say (TR ("Publier sur le web"), TR ("Dites les comptes ou les @groupes qui peuvent l'ouvrir.")); return; }
	if (n.expose && k == 3 && (!form || n.mode >= MD_EDIT) &&
	    ui_message ((long) TR ("Publier sur le web"), (long) TR (form ? "Tout visiteur, sans connexion, pourra modifier ces donn\xC3\xA9" "es. Continuer ?" : "Tout visiteur, sans connexion, pourra lire cet \xC3\xA9tat. Continuer ?"), UM_YESNO) != 1)
		return;
	if (!web_set (g_db, kind, name, n)) say ("Base", g_db.error);
}

// ---- « Publier cette base… » ----------------------------------------------------------------------------------------------------
static int run_prog (const char *path, const std::vector<std::string> &args)
{
	std::vector<char *> av;
	av.push_back ((char *) path);
	for (const std::string &a : args) av.push_back ((char *) a.c_str ());
	av.push_back (0);
	pid_t pid;
	if (posix_spawn (&pid, path, 0, 0, av.data (), environ) != 0) return -1;
	int st = 0;
	waitpid (pid, &st, 0);
	return WIFEXITED (st) ? WEXITSTATUS (st) : -1;
}
static int run_webd (const std::vector<std::string> &args) { return run_prog ("/bin/webd", args); }
// the account that read this base on the web (the handlers' « user= » for this db), "" : none
static std::string published_user (const std::string &dbPath)
{
	std::string want = "db=" + pct (abs_path (dbPath));
	for (const WSite &s : web_sites ())
		for (const std::string &h : s.handlers)
		{
			if (h.find (BASEWEB) == std::string::npos || h.find (want + " ") == std::string::npos) continue;
			size_t u = h.find (" user=");
			if (u != std::string::npos) return h.substr (u + 6, h.find (' ', u + 6) - u - 6);
		}
	return "";
}
// an account's name as users.ini has them (useradd): a lowercase letter, then lowercase, digits, - and _
static bool account_ok (const std::string &a)
{
	if (a.empty () || a.size () > 31 || !(a[0] >= 'a' && a[0] <= 'z')) return false;
	for (char c : a) if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_')) return false;
	return true;
}
static void publish_base (const std::string &docs)
{
	if (!g_db.c) return;
	if (access ("/bin/webd", X_OK) != 0) { say (TR ("Publier cette base"), TR ("Le serveur web (le paquet webd) n'est pas install\xC3\xA9 : Logiciels.")); return; }
	std::vector<WSite> sites = web_sites ();
	std::string me = me_name ();
	std::string items;
	for (const WSite &s : sites) { std::string t = s.name + " (" + (s.binds.empty () ? std::string ("?") : s.binds[0]) + ")"; for (char &c : t) if (c == '|') c = '/'; items += t + "|"; }
	items += TR ("Nouveau site \xC2\xAB base \xC2\xBB (http://*:8080)");
	std::string was = published_user (g_db.path);		// (published already: by which account)
	long d = ui_dialog_begin (540, 470, (long) TR ("Publier cette base"));
	dlg_title (TR ("Publier cette base sur le web"), 500);
	memset (s_dlgFields, 0, sizeof s_dlgFields);
	ui_label (20, 56, 500, 20, (long) TR ("Site du serveur web"), ULB_DIM);
	long sb = ui_dropdown (20, 78, 500, 32, (long) items.c_str ());
	ui_label (20, 122, 500, 20, (long) TR ("Pr\xC3\xA9" "fixe des adresses (\xC2\xAB / \xC2\xBB pour une base seule sur le site)"), ULB_DIM);
	long pb = ui_textbox (20, 144, 500, 32, 0);
	ui_w_set_text (pb, (long) "/");
	s_dlgFields[0] = pb;
	ui_label (20, 188, 500, 20, (long) TR ("Compte qui lit la base sur le serveur"), ULB_DIM);
	long ab = ui_textbox (20, 210, 500, 32, 0);
	ui_w_set_text (ab, (long) (was.empty () ? me : was).c_str ());
	s_dlgFields[1] = ab;
	std::string acc = std::string (TR ("Votre compte (")) + me + TR (") par d\xC3\xA9" "faut ; un autre compte re\xC3\xA7oit le droit de lire et d'\xC3\xA9" "crire ce fichier-ci seulement (/etc/access.ini). "
		"Seuls les formulaires et les \xC3\xA9tats coch\xC3\xA9s \xC2\xAB Exposer \xC2\xBB r\xC3\xA9pondent, \xC3\xA0 ceux que vous avez choisis.");
	ui_label (20, 250, 500, 76, (long) acc.c_str (), ULB_DIM | ULB_WRAP);
	ui_label (20, 330, 500, 60, (long) TR ("Le mot de passe est demand\xC3\xA9 : la configuration du serveur appartient au syst\xC3\xA8me. Sur une liaison http, la connexion passe en clair (pr\xC3\xA9" "f\xC3\xA9rez https)."), ULB_DIM | ULB_WRAP);
	long e = ui_dialog_button (d, 0, (long) TR ("Publier"), 1, UB_DEFAULT, 520);
	ui_dialog_button (d, 1, (long) TR ("Annuler"), 0, 0, e);
	ui_dialog_cancel (d, 0);
	long r = ui_dialog_run (d, (long) dlg_fn, 0);
	long si = ui_w_get_value (sb);
	std::string prefix = (const char *) ui_w_get_text (pb);
	std::string user = (const char *) ui_w_get_text (ab);
	ui_dialog_end (d);
	if (r != 1) return;
	while (!user.empty () && user.back () == ' ') user.pop_back ();
	while (!user.empty () && user[0] == ' ') user.erase (0, 1);
	if (user.empty ()) user = me;
	if (!account_ok (user) || !getpwnam (user.c_str ())) { say (TR ("Publier cette base"), (std::string (TR ("Pas de compte \xC2\xAB ")) + user + TR (" \xC2\xBB sur cette machine.")).c_str ()); return; }
	std::string dbAbs = abs_path (g_db.path);
	// (another account: the rule of vfs, unless the base is in the public folder, open to every account)
	bool grant = user != me && dbAbs.compare (0, 13, "/home/public/") != 0;
	if (grant && access ("/sbin/access", F_OK) != 0) { say (TR ("Publier cette base"), TR ("Ce syst\xC3\xA8me ne sait pas encore accorder un fichier \xC3\xA0 un autre compte (/sbin/access) : publiez avec votre compte.")); return; }
	if (grant)
	{
		std::string q = std::string (TR ("Le compte \xC2\xAB ")) + user + TR (" \xC2\xBB pourra lire et modifier ce fichier :\n") + dbAbs + TR ("\n\n(et lui seul de votre dossier). Continuer ?");
		if (ui_message ((long) TR ("Publier cette base"), (long) q.c_str (), UM_YESNO) != 1) return;
	}
	while (prefix.size () > 1 && prefix.back () == '/') prefix.pop_back ();
	if (prefix.empty () || prefix[0] != '/' || prefix.find_first_of (" \t%?#") != std::string::npos) { say (TR ("Publier cette base"), TR ("Le pr\xC3\xA9" "fixe commence par \xC2\xAB / \xC2\xBB, sans espace (/ ou /compta).")); return; }
	bool fresh = si < 0 || si >= (long) sites.size ();
	std::string site = fresh ? std::string ("base") : sites[(size_t) si].name;
	if (!fresh)			// (the prefix already serving another base: replaced only when asked)
		for (const std::string &h : sites[(size_t) si].handlers)
			if (h.substr (0, h.find (' ')) == prefix && h.find ("db=" + pct (abs_path (g_db.path))) == std::string::npos &&
			    ui_message ((long) TR ("Publier cette base"), (long) (std::string (TR ("Ce pr\xC3\xA9" "fixe sert d\xC3\xA9j\xC3\xA0 : ")) + h + TR ("\n\nLe remplacer par cette base ?")).c_str (), UM_YESNO) != 1)
				return;
	std::string root = docs + "/site";
	if (fresh) mkdir (root.c_str (), 0755);		// (the site's folder: before the elevation, the user's)
	unsigned me_uid = (unsigned) getuid ();
	long el = me_uid ? ui_elevate ((long) TR ("Base veut publier cette base sur le serveur web.")) : 0;
	if (el != 0)
	{
		char m[200];
		snprintf (m, sizeof m, TR ("L'autorisation n'est pas donn\xC3\xA9" "e (%ld) : rien n'est publi\xC3\xA9."), el);
		say (TR ("Publier cette base"), m);
		return;
	}
	int bad = 0, badGrant = 0;
	if (grant) badGrant = bad = run_prog ("/sbin/access", { "grant", user, "rw", dbAbs });
	if (!bad && fresh) bad = run_webd ({ "site", "add", site, root, "http://*:8080" });
	std::vector<std::string> h = { "site", "handler", site, "add", prefix, "fastcgi", BASEWEB, "db=" + pct (dbAbs), "user=" + user };
	if (!bad) bad = run_webd (h);
	// (the account that read it before, another than this one and than me: its rule withdrawn)
	if (!bad && !was.empty () && was != user && was != me && access ("/sbin/access", F_OK) == 0) run_prog ("/sbin/access", { "revoke", was, dbAbs });
	if (me_uid) setuid (me_uid);			// (back to the user's account at once)
	if (badGrant) { say (TR ("Publier cette base"), TR ("Le droit sur ce fichier n'a pas pu \xC3\xAAtre accord\xC3\xA9 (access grant) : rien n'est publi\xC3\xA9.")); return; }
	if (bad) { say (TR ("Publier cette base"), TR ("Le serveur web n'a pas accept\xC3\xA9 la publication (webd site handler).")); return; }
	std::string url = published_url (g_db.path);
	std::string m = std::string (TR ("La base est publi\xC3\xA9" "e : ")) + url + "/\n\n" +
		TR ("Cochez \xC2\xAB Exposer \xC2\xBB sur chaque formulaire et chaque \xC3\xA9tat \xC3\xA0 montrer (clic droit dans le volet \xE2\x80\xBA Publier sur le web\xE2\x80\xA6). "
		    "Si le serveur web n'est pas en marche : R\xC3\xA9glages \xE2\x80\xBA Serveur web \xE2\x80\xBA D\xC3\xA9marrer.");
	say (TR ("Publier cette base"), m);
}

} // namespace bu
#endif
