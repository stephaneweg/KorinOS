//
// test3.cpp -- git, les modeles, les bases (check.sh)
//
#include "data.h"
#include "repo.h"
#include "site.h"
#include "starter.h"
#include "test.h"
#include <stdlib.h>
#include <unistd.h>

static Str list (const Repo &r) { Str o; for (const Diff &d : r.changes) o += (o.empty () ? "" : " ") + Str (1, d.what) + ":" + d.rel + "+" + num (d.plus) + "-" + num (d.minus); return o; }
static void repo ()
{
	setenv ("HOME", g_work.c_str (), 1);
	setenv ("GIT_CONFIG_NOSYSTEM", "1", 1);
	char tmp[] = "/tmp/webstudio-git-XXXXXX";			// (hors du depot de Korin : le site n'est encore dans aucun)
	CHECK (mkdtemp (tmp));
	const Str a = Str (tmp) + "/site", far = Str (tmp) + "/far.git", b = Str (tmp) + "/other";
	Str o, s;
	run ({ "/usr/bin/git", "init", "--quiet", "--bare", "-b", "main", far });
	Repo r;
	r.root = a;
	write_all (a + "/index.html", "un\ndeux\n"); write_all (a + "/caf\xC3\xA9 1.txt", "x\n");
	CHECK (r.read () && r.git && !r.repo); CHECK (r.create () && r.read () && r.repo); SAME (r.branch, "main"); SAME (list (r), "A:.gitignore+2-0 A:caf\xC3\xA9 1.txt+1-0 A:index.html+2-0");
	CHECK (r.commit ({ "index.html", ".gitignore" }, "Premier « \xC3\xA9t\xC3\xA9 »")); CHECK (r.read ()); SAME (list (r), "A:caf\xC3\xA9 1.txt+1-0"); CHECK (r.commit ({ "caf\xC3\xA9 1.txt" }, "deux"));
	std::vector<Commit> l; CHECK (r.log (l) && l.size () == 2 && l[1].text == "Premier « \xC3\xA9t\xC3\xA9 »");
	CHECK (r.connect (far) && r.push () && r.read () && r.tracked && r.url == far && !r.ahead);
	write_all (a + "/index.html", "un\ntrois\nquatre\n"); unlink ((a + "/caf\xC3\xA9 1.txt").c_str ()); write_all (a + "/.webstudio/x", "x");
	CHECK (r.read ()); SAME (list (r), "D:caf\xC3\xA9 1.txt+0-1 M:index.html+2-1"); CHECK (r.diff (r.changes[1], s) && has (s, "+trois")); CHECK (r.before ("index.html", s) && s == "un\ndeux\n");
	CHECK (r.undo (r.changes[0]) && r.read () && exists (a + "/caf\xC3\xA9 1.txt")); CHECK (r.commit ({ "index.html" }, "trois") && r.read () && r.ahead == 1);
	// quelqu'un d'autre
	Repo q; CHECK (q.clone (far, b)); q.root = b; write_all (b + "/index.html", "un\nAUTRE\n"); write_all (b + "/neuf.css", "a{}\n"); CHECK (q.read () && q.commit ({ "index.html", "neuf.css" }, "autre") && q.push ());
	CHECK (!r.push () && r.why == GW_REFUSED); CHECK (!r.pull () && r.why == GW_CONFLICT); SAME (r.detail, "index.html"); CHECK (r.read () && r.changes.empty () && r.behind == 1);
	write_all (a + "/index.html", "un\nAUTRE\n"); CHECK (r.commit ({ "index.html" }, "comme l'autre") && r.pull () && r.push () && exists (a + "/neuf.css") && r.read () && !r.ahead && !r.behind);
	CHECK (r.switch_to ("essai", true) && r.read () && r.branch == "essai" && r.branches.size () == 2 && !r.tracked); CHECK (!r.switch_to ("pas bon", true)); CHECK (r.switch_to ("main", false));
	CHECK (r.connect (g_work + "/rien.git") && !r.push () && r.why == GW_NOTFOUND);
	// le site dans un dossier d'un depot plus grand
	Repo sub; write_all (b + "/site/a.html", "a\n"); write_all (b + "/dehors.txt", "x"); sub.root = b + "/site"; CHECK (sub.read () && sub.repo); SAME (list (sub), "A:a.html+1-0"); CHECK (sub.commit ({ "a.html" }, "s") && sub.read () && sub.changes.empty ()); CHECK (sub.before ("a.html", s) && s == "a\n");
	SAME (repo_url ("git@github.com:qui/site.git"), "https://github.com/qui/site.git"); SAME (repo_url ("github.com/qui/site/tree/main/x"), "https://github.com/qui/site");
	std::atomic<bool> stop { true }; CHECK (run ({ "/bin/sleep", "5" }, "", 0, {}, &stop) == -1);
	remove_tree (tmp);
}
static void sites ()
{
	std::vector<Starter> v = starters (g_root + "/src/apps/webstudio/data/templates");
	CHECK (v.size () == 15 && v[0].id == "empty");
	Site s;
	for (size_t i = 0; i < v.size (); i++)
	{
		const Str d = g_work + "/sites/" + v[i].id;
		CHECK (make_site (v[i], 1, d, i == 1)); CHECK (exists (d + "/index.html") && !exists (d + "/template.ini") && !exists (d + "/palettes"));
		if (!v[i].dir.empty ()) { Str a, b; CHECK (v[i].palettes.size () > 1 && v[i].palettes[0].colors.size () > 1 && palette_of (d, a, b) && a == v[i].id && b == v[i].palettes[1].id); }
		s = Site (); s.root = d; s.scan ();
		for (const Entry &e : s.files) if (is_page (e.rel)) { Str t; read_all (s.path (e.rel), t); CHECK (!has (t, "{{SITE}}")); std::vector<Problem> p; check_file (s, e.rel, t, p); for (const Problem &x : p) if (RULES[x.rule].level == LV_ERROR) { printf ("  %s/%s : %s %s\n", v[i].id.c_str (), e.rel.c_str (), RULES[x.rule].id, x.a.c_str ()); g_bad++; } }
	}
	CHECK (is_dir (g_work + "/sites/page/.data")); SAME (site_name (" Mon Caf\xC3\xA9 !"), "mon-cafe"); SAME (site_name (".."), ""); SAME (free_name (g_work + "/sites", "page"), "page-2");
}
static Str text (const Grid &g) { Str o; for (auto &r : g.rows) { for (size_t i = 0; i < r.size (); i++) o += (i ? "," : "") + (r[i].null ? Str ("NULL") : r[i].v); o += ";"; } return o; }
static void data ()
{
	const Str p = g_work + "/.data/site.db";
	make_dirs (g_work + "/.data");
	Base b; Grid g; long long n = 0;
	CHECK (!b.open (p) && !b.error.empty ()); CHECK (b.open (p, true));
	CHECK (b.query ("create table t (id integer primary key, nom text not null, prix real); insert into t (nom, prix) values ('a;b', 1.5), ('c''d', null); -- fin ; \n select nom, prix from t; insert into t (nom) values ('e')", g, &n)); SAME (text (g), "a;b,1.5;c'd,NULL;"); CHECK (n == 3);
	CHECK (b.query ("create trigger x after insert on t begin update t set prix = case when prix is null then 0 else prix end where id = new.id; end; insert into t (nom) values ('f')", g, &n)); CHECK (!b.query ("select * from rien", g, &n) && has (b.error, "rien"));
	CHECK (b.page ("t", "nom", true, "", 0, 10, g) && g.total == 4 && g.ids.size () == 4); SAME (text (g), "4,f,0.0;3,e,NULL;2,c'd,NULL;1,a;b,1.5;"); CHECK (b.page ("t", "", false, "c'", 0, 10, g) && g.total == 1); CHECK (b.page ("t", "", false, "%", 0, 10, g) && !g.total); CHECK (b.page ("t", "", false, "", 2, 1, g) && g.rows.size () == 1 && g.total == 4 && g.ids[0] == 3);
	Cell c; c.v = "12,5"; CHECK (b.set ("t", 3, "prix", c)); c.v = "12.5"; CHECK (b.set ("t", 3, "prix", c) && b.query ("select prix, typeof(prix) from t where id = 3", g, &n)); SAME (text (g), "12.5,real;"); c.null = true; CHECK (!b.set ("t", 3, "nom", c) && has (b.error, "NOT NULL"));
	c.null = false; c.v = "neuf"; long long id = 0; CHECK (b.add ("t", { { "nom", c } }, &id) && id == 5); CHECK (!b.add ("t", {})); CHECK (b.drop_rows ("t", { 1, 5 }) && b.page ("t", "", false, "", 0, 9, g) && g.total == 3);
	std::vector<Column> k = b.columns ("t"); CHECK (k.size () == 3 && k[0].key == 1 && k[1].must && k[2].type == "REAL"); CHECK (b.exec ("create view v as select nom from t") && b.page ("v", "", false, "", 0, 9, g) && g.ids.empty () && g.total == 3); CHECK (b.tables ().size () == 2 && b.tables ()[1].view);
	CHECK (b.import_csv ("\xEF\xBB\xBFVille;Code;Pop;\"Taux; %\"\r\n\"Li\xC3\xA8ge\";04000;195000;1.5\r\nDinant;;13000;\r\n", "villes", &n) && n == 2); CHECK (b.page ("villes", "", false, "", 0, 9, g)); SAME (text (g), "Li\xC3\xA8ge,04000,195000,1.5;Dinant,NULL,13000,NULL;"); k = b.columns ("villes"); CHECK (k[1].type == "TEXT" && k[2].type == "INTEGER" && k[3].type == "REAL" && k[3].name == "Taux; %");
	CHECK (b.import_csv ("nom,autre\nz,1\n", "t", &n) && n == 1); CHECK (!b.import_csv ("nom,autre\ny,1\n,2\n", "t", &n) && has (b.error, "line 3")); CHECK (b.page ("t", "", false, "", 0, 9, g) && g.total == 4);
	Str csv; CHECK (b.export_csv ("select * from villes", csv)); CHECK (has (csv, "\"Taux; %\"") && has (csv, "Dinant,,13000,\r\n"));
	SAME (html_table (g).substr (0, 41), "<table>\n\t<thead>\n\t\t<tr><th scope=\"col\">id"); CHECK (csv_read ("a,\"b\nc\"\n\n").size () == 1); b.close ();
	write_all (g_work + "/faux.db", Str (4096, 'x')); CHECK (!b.open (g_work + "/faux.db") && !b.is_open ());
}
void yet_more () { repo (); sites (); data (); }
