//
// test2.cpp -- le reseau, l'envoi par FTP, les rapports (check.sh ; ftpd.py et http.server de Python en face)
//
#include "report.h"
#include "sync.h"
#include "test.h"
#include <signal.h>
#include <fcntl.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <utime.h>

static pid_t serve (const std::vector<Str> &a, int port)
{
	pid_t p = fork ();
	if (!p)
	{
		std::vector<char *> v;
		for (const Str &s : a) v.push_back ((char *) s.c_str ());
		v.push_back (0);
		int z = open ("/dev/null", 1); dup2 (z, 1); dup2 (z, 2);
		execvp (v[0], v.data ());
		_exit (1);
	}
	for (int i = 0; i < 100; i++) { Conn c; if (c.open ("127.0.0.1", port)) return p; usleep (50000); }
	return p;
}
static void stop (pid_t p) { kill (p, SIGTERM); waitpid (p, 0, 0); }
static Str kinds (const Sync &s) { static const char *const K[] = { "new", "changed", "gone", "far-new", "far-changed", "far-gone", "both" }; Str o; for (const Change &c : s.changes) o += (o.empty () ? "" : " ") + c.rel + ":" + K[c.kind]; return o; }
static void old (const Str &p, int by) { struct utimbuf t; t.actime = t.modtime = time (0) - by; utime (p.c_str (), &t); }
static void ftp (const Str &opt, int port)
{
	const Str near = g_work + "/near" + num (port), far = g_work + "/" + num (port) + "/far", www = far + "/www";
	auto put = [] (const Str &p, const Str &s, int age = 0) { CHECK (write_all (p, s)); if (age) old (p, age); };
	auto text = [] (const Str &p) { Str s; return read_all (p, s) ? s : Str ("(absent)"); };
	make_dirs (www);
	std::vector<Str> a = { "python3", "-I", g_root + "/tools/webstudio/ftpd.py", far, "--port", num (port) };
	for (const Str &x : split (opt, ' ')) if (!x.empty ()) a.push_back (x);
	pid_t srv = serve (a, port);
	Job j;
	Sync s;
	s.root = near;
	s.set.r.host = "127.0.0.1"; s.set.r.port = port; s.set.r.user = "korin"; s.set.r.pass = "faux"; s.set.r.dir = "/www"; s.set.r.tls = !has (opt, "plain"); s.set.skip = Settings::usual (); s.set.skip.push_back ("brouillons/");
	put (near + "/index.html", "<p>un</p>"); put (near + "/css/style.css", "a{}"); put (near + "/img/a/\xC3\xA9t\xC3\xA9 1.txt", Str (300000, 'x')); put (near + "/.data/site.db", "x"); put (near + "/brouillons/x.html", "x"); put (near + "/.git/config", "x");
	if (s.set.r.tls)
	{
		CHECK (!s.test (j) && s.error == FE_NET && s.netError == NE_CERT && s.print.size () == 64);
		s.set.r.pin = Str (64, '0'); CHECK (!s.test (j) && s.netError == NE_CERT);
		s.set.r.pin = s.print;
	}
	CHECK (!s.test (j) && s.error == FE_LOGIN);
	s.set.r.pass = "secret"; s.set.r.dir = "/rien"; CHECK (!s.test (j) && s.error == FE_DIR);
	s.set.r.dir = "/www"; CHECK (s.test (j) && s.error == FE_OK);
	CHECK (s.set.save (near)); Settings q; CHECK (q.load (near) && q.r.pin == s.set.r.pin && q.r.pass.empty () && q.skip.size () == s.set.skip.size () && q.r.port == port && q.r.tls == s.set.r.tls); CHECK (!has (text (near + "/.webstudio/remote.ini"), "secret"));
	// le premier envoi
	put (www + "/vieux.html", "vieux", 500); put (www + "/index.html", "<p>du serveur</p>", 500);
	s.compare (j);
	CHECK (!s.error); SAME (kinds (s), "css/style.css:new img/a/\xC3\xA9t\xC3\xA9 1.txt:new index.html:both vieux.html:far-new");
	CHECK (s.changes[2].act == DO_NOTHING && s.changes[3].act == DO_NOTHING);
	s.apply (j);
	CHECK (!s.error && s.sent == 2); SAME (kinds (s), "index.html:both vieux.html:far-new"); SAME (text (www + "/index.html"), "<p>du serveur</p>"); CHECK (text (www + "/img/a/\xC3\xA9t\xC3\xA9 1.txt").size () == 300000);
	Str t; CHECK (s.look (j, "index.html", t) && t == "<p>du serveur</p>");
	s.changes[0].act = DO_SEND; s.changes[1].act = DO_TAKE; s.apply (j);
	CHECK (!s.error && s.sent == 1 && s.taken == 1 && s.changes.empty ()); SAME (text (www + "/index.html"), "<p>un</p>"); SAME (text (near + "/vieux.html"), "vieux");
	s.compare (j); SAME (kinds (s), "");
	// chacun de son cote
	put (near + "/index.html", "<p>deux</p>", 100); put (near + "/css/neuf.css", "b{}"); unlink ((near + "/vieux.html").c_str ()); unlink ((www + "/css/style.css").c_str ()); put (www + "/img/a/\xC3\xA9t\xC3\xA9 1.txt", "court"); old (near + "/index.html", 77);
	s.compare (j); SAME (kinds (s), "css/neuf.css:new css/style.css:far-gone img/a/\xC3\xA9t\xC3\xA9 1.txt:far-changed index.html:changed vieux.html:gone");
	put (www + "/index.html", "<p>trois !</p>"); s.compare (j); CHECK (s.changes[3].kind == CH_BOTH);
	s.changes[1].act = DO_DROP_HERE; s.changes[2].act = DO_TAKE; s.changes[3].act = DO_TAKE; s.changes[4].act = DO_DROP_FAR; s.apply (j);
	CHECK (!s.error && s.dropped == 2 && s.taken == 2 && s.sent == 1); SAME (text (near + "/index.html"), "<p>trois !</p>"); SAME (text (www + "/vieux.html"), "(absent)"); SAME (text (near + "/css/style.css"), "(absent)");
	std::vector<Entry> kept; walk (near + "/.webstudio/kept", kept); int files = 0; for (const Entry &e : kept) files += !e.dir; CHECK (files == 3);
	s.compare (j); SAME (kinds (s), "");
	// un dossier vide s'en va avec son dernier fichier ; la date seule ne fait pas un changement
	unlink ((near + "/img/a/\xC3\xA9t\xC3\xA9 1.txt").c_str ()); rmdir ((near + "/img/a").c_str ()); rmdir ((near + "/img").c_str ()); old (near + "/index.html", 5);
	s.compare (j); SAME (kinds (s), "img/a/\xC3\xA9t\xC3\xA9 1.txt:gone"); s.changes[0].act = DO_DROP_FAR; s.apply (j); CHECK (!is_dir (www + "/img") && is_dir (www));
	// un autre dossier sur le serveur : on repart de rien ; depuis un serveur
	Sync p; p.root = near + "-pull"; p.set = s.set; make_dirs (p.root); p.pull (j); CHECK (!p.error && p.taken == 2); SAME (text (p.root + "/index.html"), "<p>trois !</p>");
	stop (srv);
	s.compare (j); CHECK (s.error == FE_NET && s.netError == NE_CONNECT);
}
static Str rules (const Report &r) { Str o; for (const Finding &f : r.found) o += (o.empty () ? "" : " ") + f.page + ":" + RULES[f.rule].id; return o; }
static void reports ()
{
	Site s;
	s.root = g_work + "/rep";
	auto page = [] (const Str &t, const Str &b) { return "<!DOCTYPE html>\n<html lang=\"fr\"><head><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"x\"><meta name=\"description\" content=\"d\"><title>" + t + "</title></head><body><h1>" + t + "</h1>" + b + "</body></html>\n"; };
	write_all (s.root + "/index.html", page ("A", "<a href=\"b.html\">b</a> <a href=\"non.html\">n</a> <a href=\"sous/\">s</a>")); write_all (s.root + "/b.html", page ("A", "<img src=\"x.png\" alt=\"\" width=\"1\" height=\"1\">")); write_all (s.root + "/sous/index.html", page ("C", "<a href=\"../b.html#z\">b</a><a href=\"../b.html\">b</a>"));
	write_all (s.root + "/base.db", "x"); write_all (s.root + "/a.css", "a { colr: red }");
	s.scan ();
	pid_t srv = serve ({ "python3", "-I", "-m", "http.server", "8977", "--bind", "127.0.0.1", "-d", s.root }, 8977);
	Reply r = http_get ("http://127.0.0.1:8977/sous"); CHECK (r.status == 200 && has (r.body, "C</h1>") && has (r.url, "/sous/")); CHECK (http_get ("http://127.0.0.1:8977/rien").status == 404); CHECK (http_get ("http://127.0.0.1:1/").error == NE_CONNECT);
	Job j; Report a, b;
	read_site (s, "http://127.0.0.1:8977/", j, a);
	SAME (rules (a), "base.db:database sous/index.html:anchor b.html:resource index.html:link index.html:title-twice a.css:css-prop");
	CHECK (a.pages == 3 && a.count (LV_ERROR) == 3);
	read_web ("127.0.0.1:8977", j, b); SAME (rules (b), "/b.html:title-twice /:link /b.html:resource"); CHECK (b.pages == 3);
	CHECK (save_report (s.root, a)); a.when = "2020-01-01 00:00:00"; CHECK (save_report (s.root, a));
	std::vector<Report> v = old_reports (s.root); CHECK (v.size () == 2 && v[1].when == a.when && v[0].count (LV_ERROR) == 3 && rules (v[0]) == rules (a));
	stop (srv);
	Url u; CHECK (u.parse ("https://a.b:81/c d?e#f") && u.https && u.port == 81 && u.text () == "https://a.b:81/c%20d?e"); CHECK (!u.parse ("ftp://a/"));
}
void more ()
{
	signal (SIGPIPE, SIG_IGN);
	setvbuf (stdout, 0, _IOLBF, 0);
	pid_t p[3];							// chacun sur son port, en meme temps
	static const char *const O[] = { "--strict", "--plain --old", "" };
	for (int i = 0; i < 3; i++) if (!(p[i] = fork ())) { g_ok = g_bad = 0; ftp (O[i], 21210 + i); fflush (stdout); _exit (g_bad ? 100 + (g_bad < 100 ? g_bad : 99) : g_ok); }
	reports ();
	for (int i = 0; i < 3; i++) { int st = 0; waitpid (p[i], &st, 0); if (!WIFEXITED (st) || WEXITSTATUS (st) >= 100 || !WEXITSTATUS (st)) { printf ("ftp %s : %x\n", O[i], st); g_bad++; } else g_ok += WEXITSTATUS (st); }
}
