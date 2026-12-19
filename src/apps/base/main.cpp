//
// main.cpp -- Base, the database of the office suite (docs/DESIGN-BASE-DE-DONNEES.md ; technical study
// docs/etude/BASE-DE-DONNEES.md): a base is an SQLite file (.base.db) in HOME:/documents/base, opened by DBKit.
// Step 2 (01/12): the tables. The start (a blank base, the Contacts and Ventes models, the recent ones), the
// navigation pane (tables and views), the objects' tabs, the datasheet (grid.h), the table designer in the manner of
// LightSwitch (designer.h), the base's schema (read only), CSV import and export. Step 3: the queries (query.h,
// qdesigner.h). Step 4: the forms (src/lib/dbforms, form.h, fdesigner.h). Step 7: the reports (src/lib/dbforms/dbreports.h,
// reportrun.h, report.h: the preview, PDF, printing ; rdesigner.h: the band designer). The web: step 6.
//
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <string>
#include <vector>
#include "grid.h"
#include "designer.h"
#include "qdesigner.h"
#include "fdesigner.h"
#include "rdesigner.h"
#include "publish.h"
#include "../../lib/ribbon/ribbon.h"
#include <archivekit_abi.h>
#include <documentkit_abi.h>

using namespace bu;

static const char *APP = "base";
static const int NAV_W = 272, PROP_W = 340, TABS_H = 34, STATUS_H = 28, CAP_W = 112;

static std::string home_dir () { const char *h = getenv ("HOME"); return std::string (h && *h ? h : "/home"); }
static std::string docs_dir () { return home_dir () + "/documents/base"; }
static void make_dirs (const std::string &p) { for (size_t i = 1; i <= p.size (); i++) if (i == p.size () || p[i] == '/') mkdir (p.substr (0, i).c_str (), 0755); }
static bool file_exists (const std::string &p) { struct stat st; return stat (p.c_str (), &st) == 0; }
static std::string read_text (const std::string &p)
{
	std::string s;
	FILE *f = fopen (p.c_str (), "rb");
	if (!f) return s;
	char b[4096]; size_t k;
	while ((k = fread (b, 1, sizeof b, f)) > 0) s.append (b, k);
	fclose (f);
	return s;
}
static void write_text (const std::string &p, const std::string &s) { FILE *f = fopen (p.c_str (), "wb"); if (f) { fwrite (s.data (), 1, s.size (), f); fclose (f); } }
static std::string base_name (const std::string &p)
{
	size_t s = p.find_last_of ('/');
	std::string b = s == std::string::npos ? p : p.substr (s + 1);
	static const char *EXT[] = { ".base.db", ".sqlite3", ".sqlite", ".db" };
	for (const char *e : EXT) { size_t n = strlen (e); if (b.size () > n && b.compare (b.size () - n, n, e) == 0) { b.resize (b.size () - n); break; } }
	return b;
}

// ---- the objects open in tabs -----------------------------------------------------------------------------------------
enum { O_TABLE, O_VIEW, O_SCHEMA, O_QUERY, O_FORM, O_REPORT };
struct Obj { int type; std::string name; bool design; int qview = QV_RESULTS; };	// (qview: a query's Création, SQL or Résultats)
static std::vector<Obj> g_objs;
static int g_cur = -1;
static Grid g_grid;
static Designer g_des;
static QDesigner g_qd;
static FormRun g_fr;
static FDesigner g_fd;
static RPreview g_rp;
static RDesigner g_rd;
static bool is_report () { return g_cur >= 0 && g_objs[g_cur].type == O_REPORT && !g_objs[g_cur].design; }
static bool is_rdesign () { return g_cur >= 0 && g_objs[g_cur].type == O_REPORT && g_objs[g_cur].design; }
static bool is_query () { return g_cur >= 0 && g_objs[g_cur].type == O_QUERY; }
static bool is_form () { return g_cur >= 0 && g_objs[g_cur].type == O_FORM && !g_objs[g_cur].design; }
static bool is_fdesign () { return g_cur >= 0 && g_objs[g_cur].type == O_FORM && g_objs[g_cur].design; }
static bool is_tdesign () { return g_cur >= 0 && g_objs[g_cur].type == O_TABLE && g_objs[g_cur].design; }
// leaving the current object: its unsaved changes (a table's design, a query) asked about first ; a form's record written
static bool leave_ok ()
{
	if (g_cur < 0) return true;
	if (is_form () && !g_fr.save ())
	{
		if (ui_message ((long) "Base", (long) TR ("L'enregistrement n'est pas \xC3\xA9" "crit (une valeur est refus\xC3\xA9" "e). Quitter sans l'enregistrer ?"), UM_YESNO) != 1) return false;
		g_fr.dirty = false; g_fr.error.clear ();
		return true;
	}
	if (is_fdesign () && g_fd.dirty)
		return ui_message ((long) "Base", (long) TR ("Quitter le concepteur sans enregistrer le formulaire ?"), UM_YESNO) == 1;
	if (is_rdesign () && g_rd.dirty)
		return ui_message ((long) "Base", (long) TR ("Quitter le concepteur sans enregistrer l'\xC3\xA9tat ?"), UM_YESNO) == 1;
	if (is_tdesign () && g_des.dirty)
		return ui_message ((long) "Base", (long) TR ("Quitter la cr\xC3\xA9" "ation sans enregistrer les changements ?"), UM_YESNO) == 1;
	if (g_objs[g_cur].type == O_QUERY) { g_qd.take_sql (); if (g_qd.dirty) return ui_message ((long) "Base", (long) TR ("Quitter la requ\xC3\xAAte sans enregistrer les changements ?"), UM_YESNO) == 1; }
	return true;
}

// ---- widgets ----------------------------------------------------------------------------------------------------------
static long g_nav, g_tabs, g_status, g_home, g_schema, g_saved;
static rb::Ribbon g_rib;		// (Access's ribbon: src/lib/ribbon)
static int T_TDESIGN, T_QUERY, T_FDESIGN, T_RDESIGN;	// (its contextual tabs)
static bool g_navShown = true;
static std::vector<std::pair<std::string, std::string>> g_list;	// (the pane's objects)
static int g_navSel = -1;
static void layout ();
static void refresh ();

// ---- recent bases -----------------------------------------------------------------------------------------------------
static std::vector<std::string> recents ()
{
	std::vector<std::string> v;
	std::string s = read_text (docs_dir () + "/.recent");
	for (size_t a = 0; a < s.size ();) { size_t e = s.find ('\n', a); if (e == std::string::npos) e = s.size (); std::string l = s.substr (a, e - a); if (!l.empty () && file_exists (l)) v.push_back (l); a = e + 1; }
	return v;
}
static void add_recent (const std::string &p)
{
	make_dirs (docs_dir ());
	g_rib.recent_add (p.c_str ());		// (the same file: the Backstage's list, the start page's)
}

// ---- opening a base ----------------------------------------------------------------------------------------------------
// (the base closes, or another opens: nothing of it kept ; the report's prepared statements before db_close frees them)
static void close_objects ()
{
	g_grid.cancel (); g_objs.clear (); g_cur = -1; g_grid.table.clear (); g_grid.cols.clear ();
	g_rp.reset (); g_rd.orig.clear (); g_fr.orig.clear (); g_fd.orig.clear (); g_qd.orig.clear ();
}
static bool open_base (const std::string &path, bool create)
{
	close_objects ();
	if (!g_db.open (path, create)) { say ("Base", std::string (TR ("Cette base ne s'ouvre pas : ")) + g_db.error); return false; }
	// a file made elsewhere: Base asks before adding its own tables (study, question 3) — they come at the first save
	add_recent (path);
	g_list = g_db.objects ();
	g_navSel = -1;
	return true;
}

// ---- the models of the start (Contacts, Ventes) -------------------------------------------------------------------------
static bm::Field F (const char *n, int k, bool req = false, const char *fk = 0, int od = 0)
{
	bm::Field f; f.name = n; f.kind = k; f.required = req;
	if (fk) f.fkTable = fk;
	f.onDelete = od;
	return f;
}
static bool make_model (int which)
{
	std::vector<bm::Table> ts;
	auto T = [&ts] (const char *n, std::vector<bm::Field> fs) { bm::Table t; t.name = n; t.fields = fs; ts.push_back (t); };
	const char *seed = "";
	if (which == 1)
	{
		T ("Contacts", { F ("N\xC2\xB0", bm::K_AUTO), F ("Nom", bm::K_TEXT, true), F ("Pr\xC3\xA9nom", bm::K_TEXT), F ("Soci\xC3\xA9t\xC3\xA9", bm::K_TEXT), F ("Courriel", bm::K_TEXT),
			F ("T\xC3\xA9l\xC3\xA9phone", bm::K_TEXT), F ("Ville", bm::K_TEXT), F ("Notes", bm::K_MEMO) });
		T ("Suivi", { F ("N\xC2\xB0", bm::K_AUTO), F ("Contact", bm::K_LINK, true, "Contacts", 1), F ("Date", bm::K_DATE, true), F ("Objet", bm::K_TEXT) });
		seed = "INSERT INTO \"Contacts\" (\"Nom\", \"Pr\xC3\xA9nom\", \"Soci\xC3\xA9t\xC3\xA9\", \"Ville\") VALUES ('Dubois', 'Anne', 'Atelier Dubois', 'Li\xC3\xA8ge'), ('Lambert', 'Marc', NULL, 'Namur');";
	}
	else if (which == 2)
	{
		T ("Clients", { F ("N\xC2\xB0", bm::K_AUTO), F ("Nom", bm::K_TEXT, true), F ("Soci\xC3\xA9t\xC3\xA9", bm::K_TEXT), F ("Ville", bm::K_TEXT), F ("Courriel", bm::K_TEXT), F ("Actif", bm::K_BOOL) });
		T ("Produits", { F ("N\xC2\xB0", bm::K_AUTO), F ("Nom", bm::K_TEXT, true), F ("Prix", bm::K_MONEY, true), F ("Stock", bm::K_INT) });
		T ("Commandes", { F ("N\xC2\xB0", bm::K_AUTO), F ("Client", bm::K_LINK, true, "Clients", 0), F ("Date", bm::K_DATE, true), F ("Pay\xC3\xA9" "e", bm::K_BOOL) });
		T ("Lignes de commande", { F ("N\xC2\xB0", bm::K_AUTO), F ("Commande", bm::K_LINK, true, "Commandes", 1), F ("Produit", bm::K_LINK, true, "Produits", 0), F ("Quantit\xC3\xA9", bm::K_INT, true) });
		ts[1].fields[2].check = "\"Prix\" >= 0"; ts[1].fields[2].msg = "Le prix ne peut pas \xC3\xAAtre n\xC3\xA9gatif.";
		seed = "INSERT INTO \"Clients\" (\"Nom\", \"Soci\xC3\xA9t\xC3\xA9\", \"Ville\", \"Actif\") VALUES ('Dubois', 'Atelier Dubois', 'Li\xC3\xA8ge', 1), ('Martin', 'Caf\xC3\xA9 du Pont', 'Li\xC3\xA8ge', 1), ('Lambert', NULL, 'Namur', 0);"
		       "INSERT INTO \"Produits\" (\"Nom\", \"Prix\", \"Stock\") VALUES ('Lampe Orbe', 8900, 12), ('Suspension Lin', 14500, 4), ('Applique Arc', 6250, 20);"
		       "INSERT INTO \"Commandes\" (\"Client\", \"Date\", \"Pay\xC3\xA9" "e\") VALUES (1, '2026-11-14', 1), (2, '2026-11-28', 0);"
		       "INSERT INTO \"Lignes de commande\" (\"Commande\", \"Produit\", \"Quantit\xC3\xA9\") VALUES (1, 1, 2), (1, 3, 1), (2, 2, 1);";
	}
	for (bm::Table &t : ts) { std::string e = bm::apply (g_db, t); if (!e.empty ()) { say ("Base", e); return false; } }
	if (*seed) g_db.exec (seed);
	g_list = g_db.objects ();
	// (and a form, as LightSwitch's models of screens: the first table's record with its children below)
	if (which)
	{
		const char *fname = which == 1 ? "Fiche contact" : "Fiche client";
		bm::Table t;
		if (g_db.read_table (ts[0].name, t))
			g_db.save_object ("form", TR (fname), bf::to_json (quick_form (TR (fname), t, g_db.relations (ts[0].name), which == 1 ? bf::V_SPLIT : bf::V_SINGLE)), "");
	}
	// Ventes: an order with what is calculated from it (§6.4), and a query of the orders not paid yet (a form can show it)
	if (which == 2)
	{
		bm::Table t;
		if (g_db.read_table ("Commandes", t))
		{
			bf::Form f = quick_form (TR ("Commande"), t, g_db.relations ("Commandes"), bf::V_SINGLE);
			bf::Node g; g.kind = bf::N_COLS;
			bf::Node a; a.kind = bf::N_FIELD; a.field = "=Somme([Lignes de commande].[Quantit\xC3\xA9])"; a.caption = TR ("Articles"); a.locked = true;
			bf::Node d = a; d.field = "=Format([Date];\"jjjj j mmmm aaaa\")"; d.caption = TR ("Le");
			g.items = { a, d };
			f.root.items.insert (f.root.items.begin () + 1, g);
			g_db.save_object ("form", TR ("Commande"), bf::to_json (f), "");
		}
		bq::Query q;
		q.name = TR ("Commandes \xC3\xA0 encaisser"); q.mode = bq::M_SQL;
		q.sql = "SELECT c.\"N\xC2\xB0\", k.\"Nom\" AS \"Client\", c.\"Date\", (SELECT sum(l.\"Quantit\xC3\xA9\" * p.\"Prix\") FROM \"Lignes de commande\" l JOIN \"Produits\" p ON p.\"N\xC2\xB0\" = l.\"Produit\""
			" WHERE l.\"Commande\" = c.\"N\xC2\xB0\") / 100.0 AS \"Montant\" FROM \"Commandes\" c JOIN \"Clients\" k ON k.\"N\xC2\xB0\" = c.\"Client\" WHERE NOT c.\"Pay\xC3\xA9" "e\" ORDER BY c.\"Date\"";
		g_db.save_object ("query", q.name, bq::to_json (q), "");
		// the lines sold (a query), and a report of them by client (step 7: groups, amounts, totals, pages)
		bq::Query l;
		l.name = TR ("Lignes vendues"); l.mode = bq::M_SQL;
		l.sql = "SELECT k.\"Nom\" AS \"Client\", c.\"Date\", p.\"Nom\" AS \"Produit\", l.\"Quantit\xC3\xA9\", p.\"Prix\" FROM \"Lignes de commande\" l"
			" JOIN \"Commandes\" c ON c.\"N\xC2\xB0\" = l.\"Commande\" JOIN \"Clients\" k ON k.\"N\xC2\xB0\" = c.\"Client\" JOIN \"Produits\" p ON p.\"N\xC2\xB0\" = l.\"Produit\"";
		g_db.save_object ("query", l.name, bq::to_json (l), "");
		bf::Report r;
		r.name = TR ("Ventes par client"); r.source = l.name; r.sourceQuery = true;
		float W = r.bodyW ();
		r.rhead.h = 40;
		r.rhead.ctls = { r_label (r.name, 0, 0, 340, 26, 18, true), r_text ("=Format(Date();\"jj/mm/aaaa\")", 340, 6, W - 340, 16, 9, false, bf::RA_RIGHT) };
		r.phead.h = 22;
		r.phead.ctls = { r_label ("Date", 0, 2, 70, 14, 9, true), r_label (TR ("Produit"), 80, 2, 170, 14, 9, true),
				 r_label (TR ("Quantit\xC3\xA9"), 255, 2, 55, 14, 9, true, bf::RA_RIGHT), r_label (TR ("Prix"), 320, 2, 80, 14, 9, true, bf::RA_RIGHT),
				 r_label (TR ("Montant"), 410, 2, W - 410, 14, 9, true, bf::RA_RIGHT), r_line (0, 19, W, 1) };
		bf::RGroup g; g.field = "Client";
		g.head.h = 24; g.head.ctls = { r_text ("Client", 0, 5, 300, 16, 12, true) };
		g.foot.h = 26; g.foot.ctls = { r_line (300, 2, W - 300), r_text ("=\"Total \" & [Client]", 0, 6, 300, 14, 9, true),
					      r_text ("=Somme([Quantit\xC3\xA9]*[Prix])", 410, 6, W - 410, 14, 9, true, bf::RA_RIGHT) };
		r.groups.push_back (g);
		bf::RSort so; so.field = "Date"; r.sorts.push_back (so);
		r.detail.h = 16;
		r.detail.ctls = { r_text ("Date", 0, 1, 70, 14, 9, false), r_text ("Produit", 80, 1, 170, 14, 9, false),
				  r_text ("Quantit\xC3\xA9", 255, 1, 55, 14, 9, false, bf::RA_RIGHT), r_text ("Prix", 320, 1, 80, 14, 9, false, bf::RA_RIGHT),
				  r_text ("=[Quantit\xC3\xA9]*[Prix]", 410, 1, W - 410, 14, 9, false, bf::RA_RIGHT) };
		r.pfoot.h = 20;
		r.pfoot.ctls = { r_text ("=\"Page \" & [Page] & \" sur \" & [Pages]", 0, 4, W, 14, 8, false, bf::RA_CENTER) };
		r.rfoot.h = 30;
		r.rfoot.ctls = { r_line (0, 4, W, 1), r_label (TR ("Total g\xC3\xA9n\xC3\xA9ral"), 0, 10, 300, 16, 10, true),
				 r_text ("=Somme([Quantit\xC3\xA9]*[Prix])", 340, 10, W - 340, 16, 10, true, bf::RA_RIGHT) };
		g_db.save_object ("report", r.name, bf::to_json (r), "");
	}
	return true;
}
static void new_base (int model)
{
	static const char *NAMES[3] = { "Ma base", "Contacts", "Ventes" };
	char b[160]; snprintf (b, sizeof b, "%s", TR (NAMES[model]));
	if (ui_ask ((long) TR ("Nouvelle base"), (long) TR ("Nom de la base :"), (long) b, sizeof b) != 1 || !b[0]) return;
	make_dirs (docs_dir ());
	std::string p = docs_dir () + "/" + b + ".base.db";
	if (file_exists (p)) { say ("Base", TR ("Une base de ce nom existe d\xC3\xA9j\xC3\xA0.")); return; }
	if (!open_base (p, true)) return;
	g_db.ensure_meta ();
	if (model) make_model (model);
	refresh ();
}
static void open_dialog ()
{
	char b[512] = "";
	make_dirs (docs_dir ());
	ui_file_filter ((long) "*.db;*.sqlite;*.sqlite3");
	long r = ui_file_open ((long) "HOME:/documents/base", (long) b, sizeof b);
	ui_file_filter (0);
	if (r == 1 && b[0] && open_base (b, false)) refresh ();
}

// ---- the start ---------------------------------------------------------------------------------------------------------
struct Hit { int x, y, w, h, what; std::string path; };
static std::vector<Hit> g_homeHits;
static void home_paint (long, long w, long h)
{
	g_homeHits.clear ();
	ui_fill (0, 0, w, h, jet (J_FACE));
	int lw = 300;
	ui_fill (0, 0, lw, h, jet (J_CREUX));
	ui_fill (lw - 1, 0, 1, h, jet (J_LIGNE));
	text ("Base", 24, 46, jet (J_TEXTE1), 22, true);
	auto button = [&] (int y, const char *t, bool pri, int what)
	{
		ui_rbox (24, y, lw - 48, 38, 8, pri ? jet (J_ACCENT) : jet (J_LIGNE_FORTE), pri ? jet (J_ACCENT) : jet (J_LIGNE_FORTE));
		if (!pri) ui_rbox (25, y + 1, lw - 50, 36, 7, jet (J_ELEVE), jet (J_ELEVE));
		std::string s = TR (t);
		text (s, 24 + (lw - 48 - text_w (s)) / 2, y + 25, pri ? 0xFFFFFF : jet (J_TEXTE1));
		g_homeHits.push_back ({ 24, y, lw - 48, 38, what, "" });
	};
	button (80, "+  Base vide", true, 0);
	button (128, "Ouvrir\xE2\x80\xA6", false, 10);
	text (TR ("EMPLACEMENT"), 24, 200, jet (J_TEXTE2), 11, true);
	text ("HOME:/documents/base", 24, 224, jet (J_TEXTE1), 13);
	int x0 = lw + 40;
	text (TR ("Commencer une base"), x0, 52, jet (J_TEXTE1), 20, true);
	text (TR ("Un mod\xC3\xA8le donne les tables et leurs relations ; tout se change ensuite."), x0, 78, jet (J_TEXTE2), 13);
	static const char *M[3][2] = { { "Base vide", "Commencer par une table" }, { "Contacts", "Personnes, soci\xC3\xA9t\xC3\xA9s, suivi" }, { "Ventes", "Clients, produits, commandes" } };
	for (int i = 0; i < 3; i++)
	{
		int x = x0 + i * 236, y = 100;
		ui_rbox (x - 1, y - 1, 222, 142, 10, jet (J_LIGNE), jet (J_LIGNE));
		ui_rbox (x, y, 220, 140, 9, jet (J_SURFACE), jet (J_SURFACE));
		ui_fill (x, y + 8, 220, 82, jet (J_CREUX));
		text (i == 0 ? "+" : "\xE2\x96\xA6", x + 98, y + 60, i == 0 ? jet (J_TEXTE3) : accent_text (), 26);
		text (TR (M[i][0]), x + 12, y + 110, jet (J_TEXTE1), 14, true);
		text (TR (M[i][1]), x + 12, y + 129, jet (J_TEXTE2), 12, false, 200);
		g_homeHits.push_back ({ x, y, 220, 140, i, "" });
	}
	text (TR ("R\xC3\xA9" "cents"), x0, 290, jet (J_TEXTE1), 16, true);
	std::vector<std::string> rc = recents ();
	if (rc.empty ()) text (TR ("Aucune base ouverte pour l'instant."), x0, 320, jet (J_TEXTE3), 13);
	for (size_t i = 0; i < rc.size (); i++)
	{
		int y = 304 + (int) i * 50, ww = wmin ((int) w - x0 - 40, 700);
		ui_fill (x0, y, ww, 49, jet (J_SURFACE));
		ui_fill (x0, y + 49, ww, 1, jet (J_LIGNE));
		text ("\xE2\x9B\x81", x0 + 14, y + 31, accent_text (), 18);
		text (base_name (rc[i]), x0 + 46, y + 22, jet (J_TEXTE1), 14, true, ww - 60);
		text (rc[i], x0 + 46, y + 40, jet (J_TEXTE2), 12, false, ww - 60);
		g_homeHits.push_back ({ x0, y, ww, 49, 20, rc[i] });
	}
}
static int g_homeAct = -1;			// (a click on the start: done by the main loop, which may open a dialog)
static std::string g_homePath;
static long home_mouse (long, long kind, long mx, long my, long)
{
	if (kind != 1) return 0;
	for (const Hit &h : g_homeHits)
		if (mx >= h.x && mx < h.x + h.w && my >= h.y && my < h.y + h.h) { g_homeAct = h.what; g_homePath = h.path; return 0; }
	return 0;
}
static void home_act ()
{
	int what = g_homeAct; g_homeAct = -1;
	if (what >= 0 && what <= 2) new_base (what);
	else if (what == 10) open_dialog ();
	else if (what == 20 && open_base (g_homePath, false)) refresh ();
}

// ---- the navigation pane -----------------------------------------------------------------------------------------------
struct NavRow { int type; std::string name; };	// type: -1 a heading, O_TABLE, O_VIEW
static int g_navH;				// (the pane's height: its foot opens the schema)
static std::vector<NavRow> g_navRows;
static void nav_rows ()
{
	g_navRows.clear ();
	int nt = 0, nv = 0;
	for (auto &o : g_list) (o.second == "view" ? nv : nt)++;
	g_navRows.push_back ({ -1, std::string (TR ("TABLES")) + "  " + std::to_string (nt) });
	for (auto &o : g_list) if (o.second != "view") g_navRows.push_back ({ O_TABLE, o.first });
	g_navRows.push_back ({ -1, std::string (TR ("VUES")) + "  " + std::to_string (nv) });
	for (auto &o : g_list) if (o.second == "view") g_navRows.push_back ({ O_VIEW, o.first });
	std::vector<std::string> qs = g_db.c ? g_db.named_objects ("query") : std::vector<std::string> ();
	g_navRows.push_back ({ -1, std::string (TR ("REQU\xC3\x8ATES")) + "  " + std::to_string (qs.size ()) });
	for (auto &q : qs) g_navRows.push_back ({ O_QUERY, q });
	std::vector<std::string> fs = g_db.c ? g_db.named_objects ("form") : std::vector<std::string> ();
	g_navRows.push_back ({ -1, std::string (TR ("FORMULAIRES")) + "  " + std::to_string (fs.size ()) });
	for (auto &f : fs) g_navRows.push_back ({ O_FORM, f });
	std::vector<std::string> rs = g_db.c ? g_db.named_objects ("report") : std::vector<std::string> ();
	g_navRows.push_back ({ -1, std::string (TR ("\xC3\x89TATS")) + "  " + std::to_string (rs.size ()) });
	for (auto &r : rs) g_navRows.push_back ({ O_REPORT, r });
}
static const char *obj_icon (int type)
{
	return type == O_VIEW ? "\xE2\x97\x89" : type == O_QUERY ? "\xE2\x89\xA1" : type == O_FORM ? "\xE2\x96\xA4" : type == O_REPORT ? "\xE2\x96\xA3" : type == O_SCHEMA ? "\xE2\x8A\x9E" : "\xE2\x96\xA6";
}
static unsigned obj_color (int type)
{
	return type == O_VIEW ? ui_mix (jet (J_SUCCES), jet (J_ACCENT), 110) : type == O_QUERY ? jet (J_ALERTE) : type == O_FORM ? ui_mix (jet (J_ACCENT), jet (J_DANGER), 128)
		: type == O_REPORT ? jet (J_SUCCES) : accent_text ();
}
static void nav_paint (long, long w, long h)
{
	ui_fill (0, 0, w, h, jet (J_CREUX));
	ui_fill (w - 1, 0, 1, h, jet (J_LIGNE));
	g_navH = (int) h;
	nav_rows ();
	int y = 10;
	std::string curName = g_cur >= 0 ? g_objs[g_cur].name : "";
	for (size_t i = 0; i < g_navRows.size (); i++)
	{
		const NavRow &r = g_navRows[i];
		if (r.type == -1) { y += 6; text (r.name, 14, y + 18, jet (J_TEXTE2), 11, true); y += 28; continue; }
		if (r.type == -2) { text (r.name, 20, y + 16, jet (J_TEXTE3), 12); y += 26; continue; }
		bool on = r.name == curName && g_cur >= 0 && g_objs[g_cur].type == r.type;
		if (on) ui_rbox (6, y, w - 13, 30, 7, jet (J_ACCENT_CLAIR), jet (J_ACCENT_CLAIR));
		text (obj_icon (r.type), 20, y + 20, obj_color (r.type), 14);
		text (r.name, 44, y + 20, on ? accent_text () : jet (J_TEXTE1), 14, false, w - 56);
		y += 30;
	}
	ui_fill (0, h - 40, w, 1, jet (J_LIGNE));
	text (TR ("\xE2\x8A\x9E  Sch\xC3\xA9ma de la base"), 14, h - 14, accent_text (), 13);
}
static void open_object (int type, const std::string &name, bool design);
static void show_current ();
static long nav_mouse (long, long kind, long mx, long my, long info)
{
	(void) mx;
	if (kind != 1) return 0;
	if (my >= g_navH - 40) { open_object (O_SCHEMA, "", false); return 0; }	// (le pied : le schéma de la base)
	int clicks = (int) (info & 255), buttons = (int) (info >> 8 & 255);
	int y = 10;
	for (const NavRow &r : g_navRows)
	{
		int rh = r.type == -1 ? 34 : r.type == -2 ? 26 : 30;
		if (r.type == -1) y += 6;
		if (my >= y && my < y + rh && r.type >= 0)
		{
			if (buttons & 2)
			{
				std::string items = std::string (TR ("Ouvrir")) + '\0' + TR ("Cr\xC3\xA9" "ation") + '\0' + "-" + '\0'
					+ (r.type == O_QUERY ? TR ("Supprimer la requ\xC3\xAAte") : r.type == O_VIEW ? TR ("Supprimer la vue") : r.type == O_FORM ? TR ("Supprimer le formulaire")
					   : r.type == O_REPORT ? TR ("Supprimer l'\xC3\xA9tat") : TR ("Supprimer la table")) + '\0';
				if (r.type == O_FORM || r.type == O_REPORT) items += std::string ("-") + '\0' + TR ("Publier sur le web\xE2\x80\xA6") + '\0';
				items += '\0';
				long k = ui_popup_local (mx, my + g_rib.height (), (long) items.data (), 240);
				if (k == 0) open_object (r.type, r.name, false);
				else if (k == 5 && (r.type == O_FORM || r.type == O_REPORT)) web_dialog (r.type == O_FORM ? "form" : "report", r.name);
				else if (k == 1 && (r.type == O_TABLE || r.type == O_QUERY || r.type == O_FORM || r.type == O_REPORT)) open_object (r.type, r.name, true);
				else if (k == 3 && (r.type == O_QUERY || r.type == O_VIEW || r.type == O_FORM || r.type == O_REPORT))
				{
					std::string q = std::string (r.type == O_QUERY ? TR ("Supprimer la requ\xC3\xAAte ") : r.type == O_FORM ? TR ("Supprimer le formulaire ")
						: r.type == O_REPORT ? TR ("Supprimer l'\xC3\xA9tat ") : TR ("Supprimer la vue ")) + r.name + " ?";
					if (ui_message ((long) "Base", (long) q.c_str (), UM_YESNO) == 1)
					{
						for (size_t i = 0; i < g_objs.size (); i++) if (g_objs[i].name == r.name && g_objs[i].type == r.type) { g_objs.erase (g_objs.begin () + (long) i); break; }
						g_cur = g_objs.empty () ? -1 : 0;
						if (r.type == O_QUERY) g_db.drop_object ("query", r.name);
						else if (r.type == O_FORM) { g_db.drop_object ("form", r.name); web_rename (g_db, "form", r.name, ""); if (g_fr.orig == r.name) { g_fr.destroy (); g_fr.orig.clear (); } }
						else if (r.type == O_REPORT) { g_db.drop_object ("report", r.name); web_rename (g_db, "report", r.name, ""); if (g_rp.orig == r.name) g_rp.orig.clear (); if (g_rd.orig == r.name) g_rd.orig.clear (); }
						else if (!g_db.exec ("DROP VIEW " + bm::qi (r.name))) say ("Base", g_db.error);
						if (r.type == O_QUERY && g_qd.orig == r.name) g_qd.orig.clear ();
						show_current ();
					}
				}
				else if (k == 3 && r.type == O_TABLE)
				{
					std::string q = std::string (TR ("Supprimer la table ")) + r.name + TR (" et toutes ses donn\xC3\xA9" "es ? Cela ne peut pas \xC3\xAAtre annul\xC3\xA9.");
					if (ui_message ((long) "Base", (long) q.c_str (), UM_YESNO) == 1)
					{
						for (size_t i = 0; i < g_objs.size (); i++) if (g_objs[i].name == r.name) { g_objs.erase (g_objs.begin () + (long) i); break; }
						g_cur = g_objs.empty () ? -1 : 0;
						std::string e = bm::drop_table (g_db, r.name);
						if (!e.empty ()) say ("Base", e);
						g_list = g_db.objects ();
						refresh ();
					}
				}
				return 0;
			}
			open_object (r.type, r.name, false);
			(void) clicks;
			return 0;
		}
		y += r.type == -1 ? 28 : rh;
	}
	return 0;
}

// ---- the schema (read only) -----------------------------------------------------------------------------------------------
struct SBox { int x, y, w, h; std::string name; std::vector<std::string> fields; };
static std::vector<SBox> g_sboxes;
static void schema_paint (long, long w, long h)
{
	ui_fill (0, 0, w, h, desk ());
	for (int x = 0; x < w; x += 24) ui_fill (x, 0, 1, h, ui_mix (desk (), jet (J_LIGNE), 80));
	for (int y = 0; y < h; y += 24) ui_fill (0, y, w, 1, ui_mix (desk (), jet (J_LIGNE), 80));
	g_sboxes.clear ();
	int cols = wmax (1, (int) (w - 40) / 260), i = 0, rowTop = 30, rowH = 0;
	for (auto &o : g_list)
	{
		if (o.second != "table") continue;
		bm::Table t;
		g_db.read_table (o.first, t);
		SBox b; b.name = o.first; b.w = 210;
		for (const bm::Field &f : t.fields) b.fields.push_back (f.name);
		b.h = 30 + (int) wmin ((size_t) 9, b.fields.size ()) * 22 + 8;
		if (i % cols == 0 && i) { rowTop += rowH + 50; rowH = 0; }
		b.x = 30 + (i % cols) * 260; b.y = rowTop;
		rowH = wmax (rowH, b.h);
		g_sboxes.push_back (b);
		i++;
	}
	// the links: from a link field to its table's top
	for (const SBox &b : g_sboxes)
		for (const bm::Rel &r : g_db.relations (b.name))
		{
			if (!r.parent) continue;
			for (const SBox &p : g_sboxes) if (p.name == r.table)
			{
				int fi = 0; for (size_t k = 0; k < b.fields.size (); k++) if (b.fields[k] == r.field) fi = (int) k;
				int y1 = b.y + 30 + wmin (fi, 8) * 22 + 11, x1 = b.x + b.w, x2 = p.x + 20, y2 = p.y;
				if (p.x + p.w < b.x) { x1 = b.x; }
				unsigned c = jet (J_TEXTE2);
				int mx = x1 < x2 ? x1 + 16 : x1 - 16;
				ui_fill (wmin (x1, mx), y1, abs (mx - x1) + 1, 2, c);
				int ty = y2 - 14;
				ui_fill (mx, wmin (y1, ty), 2, abs (ty - y1) + 1, c);
				ui_fill (wmin (mx, x2), ty, abs (x2 - mx) + 2, 2, c);
				ui_fill (x2, ty, 2, y2 - ty, c);
				text ("\xE2\x88\x9E", x1 + (x1 < x2 ? 2 : -14), y1 - 3, jet (J_TEXTE1), 12, true);
				text ("1", x2 + 5, y2 - 3, jet (J_TEXTE1), 12, true);
			}
		}
	for (const SBox &b : g_sboxes)
	{
		ui_rbox (b.x - 1, b.y - 1, b.w + 2, b.h + 2, 8, jet (J_LIGNE_FORTE), jet (J_LIGNE_FORTE));
		ui_rbox (b.x, b.y, b.w, b.h, 7, jet (J_SURFACE), jet (J_SURFACE));
		ui_fill (b.x, b.y + 4, b.w, 26, jet (J_FACE));
		text (b.name, b.x + 10, b.y + 22, jet (J_TEXTE1), 13, true, b.w - 20);
		for (size_t k = 0; k < b.fields.size () && k < 9; k++)
			text (k == 8 && b.fields.size () > 9 ? std::string ("\xE2\x80\xA6") : b.fields[k], b.x + 12, b.y + 48 + (int) k * 22, jet (J_TEXTE1), 13, false, b.w - 24);
	}
	text (TR ("Le sch\xC3\xA9ma de la base, en lecture : un double-clic sur une table l'ouvre dans son concepteur."), 30, h - 14, jet (J_TEXTE2), 12);
}
static long schema_mouse (long, long kind, long mx, long my, long info)
{
	if (kind != 1 || (info & 255) < 2) return 0;
	for (const SBox &b : g_sboxes) if (mx >= b.x && mx < b.x + b.w && my >= b.y && my < b.y + b.h) { open_object (O_TABLE, b.name, true); return 0; }
	return 0;
}

// ---- the objects' tabs, the status bar ------------------------------------------------------------------------------------
struct TabHit { int x, w, xclose; };
static std::vector<TabHit> g_tabHits;
static void tabs_paint (long, long w, long h)
{
	ui_fill (0, 0, w, h, jet (J_FACE));
	ui_fill (0, h - 1, w, 1, jet (J_LIGNE));
	g_tabHits.clear ();
	int x = 8;
	for (size_t i = 0; i < g_objs.size (); i++)
	{
		const Obj &o = g_objs[i];
		std::string t = o.type == O_SCHEMA ? std::string (TR ("Sch\xC3\xA9ma")) : o.name + (o.design ? std::string (" (") + TR ("cr\xC3\xA9" "ation") + ")" : "");
		int tw = wmin (240, text_w (t, 13) + 56);
		bool on = (int) i == g_cur;
		if (on) { ui_rbox (x, 4, tw, h - 3, 7, jet (J_LIGNE), jet (J_LIGNE)); ui_rbox (x + 1, 5, tw - 2, h - 3, 6, jet (J_SURFACE), jet (J_SURFACE)); }
		text (obj_icon (o.type), x + 10, 23, obj_color (o.type), 13);
		text (t, x + 30, 23, on ? jet (J_TEXTE1) : jet (J_TEXTE2), 13, false, tw - 52);
		text ("\xC3\x97", x + tw - 18, 23, jet (J_TEXTE3), 13);
		g_tabHits.push_back ({ x, tw, x + tw - 22 });
		x += tw + 2;
	}
}
static void show_current ();
static long tabs_mouse (long, long kind, long mx, long, long)
{
	if (kind != 1) return 0;
	for (size_t i = 0; i < g_tabHits.size (); i++)
	{
		const TabHit &t = g_tabHits[i];
		if (mx < t.x || mx >= t.x + t.w) continue;
		if (mx >= t.xclose)
		{
			if ((int) i == g_cur && !leave_ok ()) return 0;
			if ((int) i == g_cur && g_objs[i].type == O_QUERY) g_qd.dirty = false;
			if ((int) i == g_cur && g_objs[i].design) { if (g_objs[i].type == O_FORM) g_fd.dirty = false; else if (g_objs[i].type == O_REPORT) g_rd.dirty = false; else g_des.dirty = false; }
			g_grid.cancel ();
			if (g_objs[i].type == O_REPORT && !g_objs[i].design && g_objs[i].name == g_rp.orig) g_rp.orig.clear ();	// (opened again: its data read again)
			g_objs.erase (g_objs.begin () + (long) i);
			if (g_cur >= (int) g_objs.size ()) g_cur = (int) g_objs.size () - 1;
		}
		else
		{
			if ((int) i != g_cur && !leave_ok ()) return 0;
			g_cur = (int) i;
		}
		show_current ();
		return 0;
	}
	return 0;
}
static void status_paint (long, long w, long h)
{
	ui_fill (0, 0, w, h, jet (J_FACE));
	ui_fill (0, 0, w, 1, jet (J_LIGNE));
	std::string left, right;
	if (is_form ())
	{
		left = g_fr.status ();
		right = std::string (TR ("Formulaire ")) + g_fr.form.name + " \xC2\xB7 " + TR ("\xC3\x89" "chap : annuler la saisie \xC2\xB7 Maj+Entr\xC3\xA9" "e : enregistrer");
		text (left, 12, 19, g_fr.error.empty () ? jet (J_TEXTE2) : jet (J_DANGER), 12, false, (int) w / 2);
		text (right, (int) w - 12 - text_w (right, 12), 19, jet (J_TEXTE2), 12);
		return;
	}
	if (is_query () && g_objs[g_cur].qview != QV_RESULTS)
	{
		static const char *MODES[] = { "grille", "simple", "SQL" };
		left = std::string (TR ("Requ\xC3\xAAte ")) + g_qd.q.name + " \xC2\xB7 " + TR (MODES[g_qd.q.mode]) + (g_qd.dirty ? std::string (" \xC2\xB7 ") + TR ("modifi\xC3\xA9" "e, pas enregistr\xC3\xA9" "e") : "");
		right = TR ("Ctrl+S : enregistrer \xC2\xB7 Ex\xC3\xA9" "cuter : les r\xC3\xA9sultats");
	}
	else if (g_cur >= 0 && !g_objs[g_cur].design && g_objs[g_cur].type != O_SCHEMA && g_objs[g_cur].type != O_REPORT)
	{
		left = g_grid.record_text ();
		right = std::string (g_objs[g_cur].type == O_VIEW ? TR ("Vue en lecture seule : ") : g_objs[g_cur].type == O_QUERY ? TR ("R\xC3\xA9sultats de la requ\xC3\xAAte : ") : TR ("Table : ")) + g_grid.table;
	}
	else if (is_report ())
	{
		left = g_rp.status ();
		right = TR ("Pages : Pg.Pr\xC3\xA9" "c. et Pg.Suiv. \xC2\xB7 Cr\xC3\xA9" "ation : le concepteur");
	}
	else if (is_rdesign ())
	{
		left = g_rd.status ();
		right = TR ("Double-clic : propri\xC3\xA9t\xC3\xA9s \xC2\xB7 fl\xC3\xA8" "ches : d\xC3\xA9placer d'1 mm \xC2\xB7 Ctrl+S : enregistrer");
	}
	else if (is_fdesign ())
	{
		left = std::string (TR ("Formulaire ")) + g_fd.f.name + " \xC2\xB7 " + TR ("source : ") + g_fd.f.source + (g_fd.dirty ? std::string (" \xC2\xB7 ") + TR ("modifi\xC3\xA9, pas enregistr\xC3\xA9") : "");
		right = TR ("Double-clic : propri\xC3\xA9t\xC3\xA9s \xC2\xB7 Ctrl+\xE2\x96\xB2\xE2\x96\xBC : d\xC3\xA9placer \xC2\xB7 Ctrl+S : enregistrer");
	}
	else if (g_cur >= 0 && g_objs[g_cur].design)
	{
		left = std::string (TR ("Table ")) + g_des.t.name + " \xC2\xB7 " + std::to_string (g_des.t.fields.size ()) + TR (" champs") + (g_des.dirty ? std::string (" \xC2\xB7 ") + TR ("modifi\xC3\xA9" "e, pas enregistr\xC3\xA9" "e") : "");
		right = TR ("<Ajouter un champ> : un champ \xC2\xB7 Suppr : le retirer \xC2\xB7 Ctrl+S : enregistrer");
	}
	text (left, 12, 19, jet (J_TEXTE2), 12, false, (int) w / 2);
	if (!g_grid.error.empty () && g_cur >= 0 && !g_objs[g_cur].design) text (g_grid.error, 12 + text_w (left, 12) + 20, 19, jet (J_DANGER), 12, true, (int) w / 2);
	text (right, (int) w - 12 - text_w (right, 12), 19, jet (J_TEXTE2), 12);
}

// ---- showing an object -----------------------------------------------------------------------------------------------------
static void run_query ();
static void open_object (int type, const std::string &name, bool design)
{
	bool same = g_cur >= 0 && g_objs[g_cur].type == type && g_objs[g_cur].name == name;
	if (!same && !leave_ok ()) return;
	if (same && g_objs[g_cur].design != design && !leave_ok ()) return;	// (a form in use to its design: its record written first)
	if (!g_grid.commit ()) return;
	if (type == O_FORM && !design && g_fr.orig == name && g_fr.paramsMissing) g_fr.orig.clear ();	// (its parameters asked again)
	if (type == O_REPORT && !design && g_rp.orig == name && (g_rp.paramsMissing || !same)) g_rp.orig.clear ();	// (from elsewhere: laid out again)
	int at = -1;
	for (size_t i = 0; i < g_objs.size (); i++) if (g_objs[i].type == type && g_objs[i].name == name) at = (int) i;
	if (at < 0) { g_objs.push_back ({ type, name, design }); at = (int) g_objs.size () - 1; }
	g_objs[at].design = design && (type == O_TABLE || type == O_FORM || type == O_REPORT);
	g_cur = at;
	if (type == O_QUERY)
	{
		if (g_qd.orig != name || !same) { g_qd.open (name); }
		g_objs[at].qview = design ? QV_DESIGN : QV_RESULTS;
		if (!design) { show_current (); run_query (); return; }
	}
	show_current ();
}
static void show_current ()
{
	g_grid.cancel ();
	if (g_cur >= 0)
	{
		Obj &o = g_objs[g_cur];
		if (o.type == O_SCHEMA) {}
		else if (o.type == O_QUERY) { if (g_qd.orig != o.name && g_qd.q.name != o.name) g_qd.open (o.name); if (o.qview == QV_SQL) g_qd.refresh_sql (); }
		else if (o.type == O_FORM && !o.design) { if (g_fr.orig != o.name) g_fr.open (o.name); }
		else if (o.type == O_FORM) { if (g_fd.orig != o.name) g_fd.open (o.name); }
		else if (o.type == O_REPORT && !o.design) { if (g_rp.orig != o.name) g_rp.open (o.name); }
		else if (o.type == O_REPORT) { if (g_rd.orig != o.name) g_rd.open (o.name); }
		else if (o.design) { if (g_des.t.orig != o.name || g_des.t.name != o.name) g_des.open (o.name); }
		else g_grid.open (o.name, o.type == O_VIEW);
	}
	layout ();
}

// ---- running a query: its parameters asked, then its results (or, for an action, how many lines first) -----------------
static bool ask_params_once (const bq::Built &b, std::vector<std::string> &vals);
// The values of the parameters, each checked against its kind (a date that does not read: the dialog again).
static bool ask_params (const bq::Built &b, std::vector<std::string> &vals)
{
	vals.assign (b.params.size (), "");
	if (b.params.empty ()) return true;
	for (;;)
	{
		if (!ask_params_once (b, vals)) return false;
		std::string bad;
		db_stmt *s;
		if (db_prepare (g_db.c, "SELECT ?1", &s) != DB_OK) return true;
		for (size_t i = 0; i < vals.size () && bad.empty (); i++)
		{
			std::string e;
			db_reset (s);
			if (!bm::bind_typed (s, 1, b.pkinds[i], vals[i], e)) bad = b.params[i] + " : " + TR (e.c_str ());
		}
		db_finalize (s);
		if (bad.empty ()) return true;
		say (TR ("Param\xC3\xA8tres de la requ\xC3\xAAte"), bad);
	}
}
static bool ask_params_once (const bq::Built &b, std::vector<std::string> &vals)
{
	int n = wmin ((int) b.params.size (), 6);
	long d = ui_dialog_begin (460, 110 + n * 62, (long) TR ("Param\xC3\xA8tres de la requ\xC3\xAAte"));
	dlg_title (TR ("Param\xC3\xA8tres de la requ\xC3\xAAte"));
	long box[6] = { 0 };
	memset (s_dlgFields, 0, sizeof s_dlgFields);
	for (int i = 0; i < n; i++)
	{
		std::string lab = b.params[(size_t) i];
		int k = b.pkinds[(size_t) i];
		if (k == bm::K_DATE || k == bm::K_DATETIME) lab += TR ("  (jj/mm/aaaa)");
		else if (k == bm::K_MONEY) lab += TR ("  (en euros)");
		else if (k == bm::K_BOOL) lab += TR ("  (oui ou non)");
		ui_label (20, 52 + i * 62, 420, 20, (long) lab.c_str (), ULB_DIM);
		box[i] = ui_textbox (20, 74 + i * 62, 420, 32, 0);
		ui_w_set_text (box[i], (long) vals[(size_t) i].c_str ());
		s_dlgFields[i] = box[i];
	}
	long e = ui_dialog_button (d, 0, (long) TR ("Ex\xC3\xA9" "cuter"), 1, UB_DEFAULT, 440);
	ui_dialog_button (d, 1, (long) TR ("Annuler"), 0, 0, e);
	ui_dialog_cancel (d, 0);
	ui_w_focus (box[0]);
	long r = ui_dialog_run (d, (long) dlg_fn, 0);
	for (int i = 0; i < n; i++) vals[(size_t) i] = (const char *) ui_w_get_text (box[i]);
	ui_dialog_end (d);
	return r == 1;
}
static void run_query ()
{
	if (!is_query ()) return;
	g_qd.take_sql ();
	bq::Built b = bq::build (g_db, g_qd.q);
	if (!b.error.empty ()) { say (TR ("La requ\xC3\xAAte ne s'ex\xC3\xA9" "cute pas"), b.error); return; }
	std::vector<std::string> vals;
	if (!ask_params (b, vals)) return;
	if (g_qd.q.kind != bq::Q_SELECT)
	{
		db_stmt *s; long long n = -1;
		if (db_prepare (g_db.c, b.count.c_str (), &s) == DB_OK)
		{
			for (size_t i = 0; i < vals.size (); i++) { std::string e; bm::bind_typed (s, (int) i + 1, b.pkinds[i], vals[i], e); }
			if (db_step (s) == DB_ROW) n = db_col_int (s, 0);
			db_finalize (s);
		}
		char m[200];
		snprintf (m, sizeof m, g_qd.q.kind == bq::Q_DELETE ? TR ("%lld lignes vont \xC3\xAAtre supprim\xC3\xA9" "es. Cela ne peut pas \xC3\xAAtre annul\xC3\xA9. Continuer ?")
			  : TR ("%lld lignes vont \xC3\xAAtre modifi\xC3\xA9" "es. Continuer ?"), n);
		if (n <= 0) { say ("Base", TR ("Aucune ligne ne correspond aux crit\xC3\xA8res.")); return; }
		if (ui_message ((long) "Base", (long) m, UM_YESNO) != 1) return;
		db_begin (g_db.c, DB_IMMEDIATE);
		int r = db_prepare (g_db.c, b.sql.c_str (), &s);
		if (r == DB_OK)
		{
			for (size_t i = 0; i < vals.size (); i++) { std::string e; bm::bind_typed (s, (int) i + 1, b.pkinds[i], vals[i], e); }
			r = db_step (s);
			db_finalize (s);
		}
		if (r == DB_DONE) { db_commit (g_db.c); snprintf (m, sizeof m, TR ("%lld lignes trait\xC3\xA9" "es."), (long long) db_changes (g_db.c)); say ("Base", m); }
		else { std::string e = db_error (g_db.c), mm = g_db.message_for (e); db_rollback (g_db.c); say (TR ("La requ\xC3\xAAte n'a rien chang\xC3\xA9"), mm.empty () ? e : mm); }
		return;
	}
	g_grid.open_sql (g_qd.q.name, b.sql, b.names, b.kinds, vals, b.pkinds);
	g_objs[g_cur].qview = QV_RESULTS;
	layout ();
}
static void save_query ()
{
	if (!is_query ()) return;
	g_qd.take_sql ();
	std::string name = g_qd.q.name;
	if (g_qd.orig.empty () || g_qd.orig != name)
		for (const std::string &o : g_db.named_objects ("query"))
			if (!strcasecmp (o.c_str (), name.c_str ())) { say ("Base", TR ("Une requ\xC3\xAAte porte d\xC3\xA9j\xC3\xA0 ce nom.")); return; }
	if (!g_db.save_object ("query", name, bq::to_json (g_qd.q), g_qd.orig)) { say ("Base", g_db.error); return; }
	g_qd.orig = name; g_qd.dirty = false;
	g_objs[g_cur].name = name;
	layout ();
}
static void query_as_view ()
{
	if (!is_query ()) return;
	bq::Built b = bq::build (g_db, g_qd.q);
	if (!b.error.empty ()) { say ("Base", b.error); return; }
	if (!b.params.empty ()) { say ("Base", TR ("Une vue ne peut pas avoir de param\xC3\xA8tres : ils sont demand\xC3\xA9s \xC3\xA0 l'ex\xC3\xA9" "cution, pas par une vue.")); return; }
	char nm[128]; snprintf (nm, sizeof nm, "v_%s", g_qd.q.name.c_str ());
	for (char *p = nm; *p; p++) if (*p == ' ') *p = '_';
	if (ui_ask ((long) TR ("Enregistrer comme vue"), (long) TR ("Nom de la vue (les autres outils la voient sous ce nom) :"), (long) nm, sizeof nm) != 1 || !nm[0]) return;
	bool exists = false;
	for (auto &o : g_db.objects ()) if (!strcasecmp (o.first.c_str (), nm)) { if (o.second != "view") { say ("Base", TR ("Une table porte d\xC3\xA9j\xC3\xA0 ce nom.")); return; } exists = true; }
	if (exists && ui_message ((long) "Base", (long) TR ("Cette vue existe d\xC3\xA9j\xC3\xA0 : la remplacer ?"), UM_YESNO) != 1) return;
	if ((exists && !g_db.exec (std::string ("DROP VIEW ") + bm::qi (nm))) || !g_db.exec ("CREATE VIEW " + bm::qi (nm) + " AS " + b.sql)) { say ("Base", g_db.error); return; }
	g_list = g_db.objects ();
	say ("Base", std::string (TR ("La vue ")) + nm + TR (" est enregistr\xC3\xA9" "e dans la base."));
	layout ();
}
static void on_q_view (int v) { if (!is_query ()) return; g_objs[g_cur].qview = v; if (v == QV_RESULTS) run_query (); else { if (v == QV_SQL) g_qd.refresh_sql (); layout (); } }
static void new_query ()
{
	if (!g_db.c) return;
	char b[128];
	snprintf (b, sizeof b, "%s", TR ("Nouvelle requ\xC3\xAAte"));
	if (ui_ask ((long) TR ("Nouvelle requ\xC3\xAAte"), (long) TR ("Nom de la requ\xC3\xAAte :"), (long) b, sizeof b) != 1 || !b[0]) return;
	bool taken = false;
	for (const std::string &o : g_db.named_objects ("query")) if (!strcasecmp (o.c_str (), b)) taken = true;
	for (const Obj &o : g_objs) if (o.type == O_QUERY && !strcasecmp (o.name.c_str (), b)) taken = true;	// (one not saved yet)
	if (taken) { say ("Base", TR ("Une requ\xC3\xAAte porte d\xC3\xA9j\xC3\xA0 ce nom.")); return; }
	std::string items = std::string (TR ("Grille (plusieurs tables, jointures, totaux)")) + '\0' + TR ("Simple (une table : filtre, tri, param\xC3\xA8tres)") + '\0' + TR ("SQL") + '\0' + '\0';
	long k = ui_popup_local (NAV_W + 40, g_rib.height () + 40, (long) items.data (), 360);
	if (k < 0) return;
	if (!leave_ok ()) return;
	g_objs.push_back ({ O_QUERY, b, false, QV_DESIGN });
	g_cur = (int) g_objs.size () - 1;
	g_qd.open_new (b, k == 0 ? bq::M_GRID : k == 1 ? bq::M_SIMPLE : bq::M_SQL);
	layout ();
}
// ---- forms (step 4): a new one from a model of LightSwitch, « Formulaire rapide », saving, what their buttons ask --------
static bool form_name_taken (const std::string &b)
{
	for (const std::string &o : g_db.named_objects ("form")) if (!strcasecmp (o.c_str (), b.c_str ())) return true;
	for (const Obj &o : g_objs) if (o.type == O_FORM && !strcasecmp (o.name.c_str (), b.c_str ())) return true;
	return false;
}
static std::string free_form_name (const std::string &base)
{
	std::string n = base;
	for (int i = 2; form_name_taken (n); i++) n = base + " " + std::to_string (i);
	return n;
}
// quick: a form on the chosen table at once (written, opened) ; otherwise a dialog: its name, its table, its model
static void new_form (bool quick)
{
	if (!g_db.c) return;
	// the sources: the tables, then the select queries (a form on a query: read only)
	std::vector<std::string> tables;
	std::vector<bool> isQuery;
	for (auto &o : g_list) if (o.second == "table") { tables.push_back (o.first); isQuery.push_back (false); }
	if (tables.empty ()) { say ("Base", TR ("Il faut d'abord une table : un formulaire montre ses enregistrements.")); return; }
	for (const std::string &q : g_db.named_objects ("query"))
	{
		bq::Query qq;
		if (bq::from_json (g_db.object_def ("query", q), qq) && qq.kind == bq::Q_SELECT) { tables.push_back (q); isQuery.push_back (true); }
	}
	std::string chosen = g_cur >= 0 && (g_objs[g_cur].type == O_TABLE || g_objs[g_cur].type == O_QUERY) ? g_objs[g_cur].name : g_cur >= 0 && g_objs[g_cur].type == O_FORM ? (is_form () ? g_fr.form.source : g_fd.f.source) : tables[0];
	bool chosenQ = g_cur >= 0 && (g_objs[g_cur].type == O_QUERY || (g_objs[g_cur].type == O_FORM && (is_form () ? g_fr.form.sourceQuery : g_fd.f.sourceQuery)));
	{
		bool found = false;
		for (size_t i = 0; i < tables.size (); i++) if (tables[i] == chosen && isQuery[i] == chosenQ) found = true;
		if (!found) { chosen = tables[0]; chosenQ = false; }
	}
	int view = bf::V_SINGLE;
	std::string name;
	if (quick) name = free_form_name (std::string (TR ("Fiche ")) + chosen);
	else
	{
		long d = ui_dialog_begin (480, 320, (long) TR ("Nouveau formulaire"));
		dlg_title (TR ("Nouveau formulaire"));
		memset (s_dlgFields, 0, sizeof s_dlgFields);
		ui_label (20, 56, 440, 20, (long) TR ("Nom"), ULB_DIM);
		long nb = ui_textbox (20, 78, 440, 32, 0);
		ui_w_set_text (nb, (long) free_form_name (std::string (TR ("Fiche ")) + chosen).c_str ());
		s_dlgFields[0] = nb;
		ui_label (20, 122, 440, 20, (long) TR ("Table ou requ\xC3\xAAte"), ULB_DIM);
		std::string items; int at = 0;
		for (size_t i = 0; i < tables.size (); i++)
		{
			std::string t = isQuery[i] ? std::string (TR ("Requ\xC3\xAAte : ")) + tables[i] : tables[i];
			for (char &c : t) if (c == '|') c = '/';
			items += (i ? "|" : "") + t;
			if (tables[i] == chosen && isQuery[i] == chosenQ) at = (int) i;
		}
		long tb = ui_dropdown (20, 144, 440, 32, (long) items.c_str ());
		ui_w_set_value (tb, at);
		ui_label (20, 188, 440, 20, (long) TR ("Mod\xC3\xA8le"), ULB_DIM);
		long mb = ui_dropdown (20, 210, 440, 32, (long) TR ("Fiche (un enregistrement, ses tables li\xC3\xA9" "es)|Grille modifiable|Liste et d\xC3\xA9tails"));
		long e = ui_dialog_button (d, 0, (long) TR ("Cr\xC3\xA9" "er"), 1, UB_DEFAULT, 460);
		ui_dialog_button (d, 1, (long) TR ("Annuler"), 0, 0, e);
		ui_dialog_cancel (d, 0);
		ui_w_focus (nb);
		long r = ui_dialog_run (d, (long) dlg_fn, 0);
		name = (const char *) ui_w_get_text (nb);
		long ti = ui_w_get_value (tb), mi = ui_w_get_value (mb);
		ui_dialog_end (d);
		if (r != 1 || name.empty ()) return;
		std::string proposed = free_form_name (std::string (TR ("Fiche ")) + chosen);
		if (ti >= 0 && ti < (long) tables.size ()) { chosen = tables[(size_t) ti]; chosenQ = isQuery[(size_t) ti]; }
		if (name == proposed) name = free_form_name (std::string (TR ("Fiche ")) + chosen);	// (the name proposed: the source chosen)
		if (form_name_taken (name)) { say ("Base", TR ("Un formulaire porte d\xC3\xA9j\xC3\xA0 ce nom.")); return; }
		view = mi == 1 ? bf::V_DATASHEET : mi == 2 ? bf::V_SPLIT : bf::V_SINGLE;
	}
	if (!leave_ok ()) return;
	bf::Form probe; probe.source = chosen; probe.sourceQuery = chosenQ;
	FSource src = form_source (probe);
	if (!src.problem.empty ()) { say ("Base", src.problem); return; }
	bf::Form f = quick_form (name, src.t, chosenQ ? std::vector<bm::Rel> () : g_db.relations (chosen), view);
	f.sourceQuery = chosenQ;
	if (quick)
	{
		if (!g_db.save_object ("form", name, bf::to_json (f), "")) { say ("Base", g_db.error); return; }
		g_objs.push_back ({ O_FORM, name, false });
		g_cur = (int) g_objs.size () - 1;
		g_fr.orig.clear ();
		show_current ();
		return;
	}
	g_objs.push_back ({ O_FORM, name, true });		// (in the designer, not saved yet)
	g_cur = (int) g_objs.size () - 1;
	g_fd.open_new (f);
	layout ();
}
static void save_form ()
{
	if (!is_fdesign ()) return;
	if (g_fd.orig != g_fd.f.name)
		for (const std::string &o : g_db.named_objects ("form"))
			if (!strcasecmp (o.c_str (), g_fd.f.name.c_str ())) { say ("Base", TR ("Un formulaire porte d\xC3\xA9j\xC3\xA0 ce nom.")); return; }
	if (!g_db.save_object ("form", g_fd.f.name, bf::to_json (g_fd.f), g_fd.orig)) { say ("Base", g_db.error); return; }
	if (!g_fd.orig.empty () && g_fd.orig != g_fd.f.name) web_rename (g_db, "form", g_fd.orig, g_fd.f.name);	// (what is exposed follows the name)
	g_fd.orig = g_fd.f.name; g_fd.dirty = false;
	if (g_fr.orig == g_fd.f.name) g_fr.orig.clear ();	// (the form in use: read again)
	layout ();
}
// the designer's « Formulaire »: saved, then in use
static void form_run ()
{
	if (!is_fdesign ()) return;
	if (g_fd.dirty) { save_form (); if (g_fd.dirty) return; }
	g_objs[g_cur].design = false;
	g_fr.orig.clear ();
	show_current ();
}
// ---- reports (step 7): a new one (empty, or a list: « État rapide »), saving, the designer to the preview -----------------
static bool report_name_taken (const std::string &b)
{
	for (const std::string &o : g_db.named_objects ("report")) if (!strcasecmp (o.c_str (), b.c_str ())) return true;
	for (const Obj &o : g_objs) if (o.type == O_REPORT && !strcasecmp (o.name.c_str (), b.c_str ())) return true;
	return false;
}
static void new_report (bool quick)
{
	if (!g_db.c) return;
	std::vector<std::string> srcs;
	std::vector<bool> isQ;
	for (auto &o : g_list) if (o.second == "table" || o.second == "view") { srcs.push_back (o.first); isQ.push_back (false); }
	for (const std::string &q : g_db.named_objects ("query"))
	{
		bq::Query qq;
		if (bq::from_json (g_db.object_def ("query", q), qq) && qq.kind == bq::Q_SELECT) { srcs.push_back (q); isQ.push_back (true); }
	}
	if (srcs.empty ()) { say ("Base", TR ("Il faut d'abord une table ou une requ\xC3\xAAte : un \xC3\xA9tat montre ses enregistrements.")); return; }
	size_t at = 0;
	if (g_cur >= 0)
		for (size_t i = 0; i < srcs.size (); i++)
			if (srcs[i] == g_objs[g_cur].name && isQ[i] == (g_objs[g_cur].type == O_QUERY)) at = i;
	std::string base = std::string (TR ("\xC3\x89tat ")) + srcs[at], name = base;
	for (int i = 2; report_name_taken (name); i++) name = base + " " + std::to_string (i);
	int model = 0;
	if (!quick)
	{
		long d = ui_dialog_begin (480, 320, (long) TR ("Nouvel \xC3\xA9tat"));
		dlg_title (TR ("Nouvel \xC3\xA9tat"));
		memset (s_dlgFields, 0, sizeof s_dlgFields);
		ui_label (20, 56, 440, 20, (long) TR ("Nom"), ULB_DIM);
		long nb = ui_textbox (20, 78, 440, 32, 0);
		ui_w_set_text (nb, (long) name.c_str ());
		s_dlgFields[0] = nb;
		ui_label (20, 122, 440, 20, (long) TR ("Table ou requ\xC3\xAAte"), ULB_DIM);
		std::string items;
		for (size_t i = 0; i < srcs.size (); i++) { std::string t = isQ[i] ? std::string (TR ("Requ\xC3\xAAte : ")) + srcs[i] : srcs[i]; for (char &c : t) if (c == '|') c = '/'; items += (i ? "|" : "") + t; }
		long tb = ui_dropdown (20, 144, 440, 32, (long) items.c_str ());
		ui_w_set_value (tb, (long) at);
		ui_label (20, 188, 440, 20, (long) TR ("Mod\xC3\xA8le"), ULB_DIM);
		long mb = ui_dropdown (20, 210, 440, 32, (long) TR ("Liste (ses champs en colonnes, les totaux)|Vide"));
		long e = ui_dialog_button (d, 0, (long) TR ("Cr\xC3\xA9" "er"), 1, UB_DEFAULT, 460);
		ui_dialog_button (d, 1, (long) TR ("Annuler"), 0, 0, e);
		ui_dialog_cancel (d, 0);
		ui_w_focus (nb);
		long r = ui_dialog_run (d, (long) dlg_fn, 0);
		std::string typed = (const char *) ui_w_get_text (nb);
		long ti = ui_w_get_value (tb);
		model = (int) ui_w_get_value (mb);
		ui_dialog_end (d);
		if (r != 1 || typed.empty ()) return;
		if (ti >= 0 && ti < (long) srcs.size () && (size_t) ti != at)
		{
			if (typed == name) { base = std::string (TR ("\xC3\x89tat ")) + srcs[(size_t) ti]; typed = base; for (int i = 2; report_name_taken (typed); i++) typed = base + " " + std::to_string (i); }
			at = (size_t) ti;
		}
		name = typed;
		if (report_name_taken (name)) { say ("Base", TR ("Un \xC3\xA9tat porte d\xC3\xA9j\xC3\xA0 ce nom.")); return; }
	}
	if (!leave_ok ()) return;
	FSource src = data_source (g_db, srcs[at], isQ[at]);
	if (!src.problem.empty ()) { say ("Base", src.problem); return; }
	bf::Report r;
	if (model == 0) r = quick_report (name, srcs[at], isQ[at], src.t);
	else { r.name = name; r.source = srcs[at]; r.sourceQuery = isQ[at]; r.detail.h = 20; r.phead.h = 20; r.pfoot.h = 20; }
	if (quick)
	{
		if (!g_db.save_object ("report", name, bf::to_json (r), "")) { say ("Base", g_db.error); return; }
		g_objs.push_back ({ O_REPORT, name, false });
		g_cur = (int) g_objs.size () - 1;
		g_rp.orig.clear ();
		show_current ();
		return;
	}
	g_objs.push_back ({ O_REPORT, name, true });		// (in the designer, not saved yet)
	g_cur = (int) g_objs.size () - 1;
	g_rd.open_new (r);
	layout ();
}
static void save_report ()
{
	if (!is_rdesign ()) return;
	if (g_rd.orig != g_rd.r.name)
		for (const std::string &o : g_db.named_objects ("report"))
			if (!strcasecmp (o.c_str (), g_rd.r.name.c_str ())) { say ("Base", TR ("Un \xC3\xA9tat porte d\xC3\xA9j\xC3\xA0 ce nom.")); return; }
	if (!g_db.save_object ("report", g_rd.r.name, bf::to_json (g_rd.r), g_rd.orig)) { say ("Base", g_db.error); return; }
	if (!g_rd.orig.empty () && g_rd.orig != g_rd.r.name) web_rename (g_db, "report", g_rd.orig, g_rd.r.name);
	g_rd.orig = g_rd.r.name; g_rd.dirty = false;
	if (g_rp.orig == g_rd.r.name) g_rp.orig.clear ();	// (the preview: laid out again)
	layout ();
}
// the designer's « Aperçu »: saved, then the preview
static void report_run ()
{
	if (!is_rdesign ()) return;
	if (g_rd.dirty) { save_report (); if (g_rd.dirty) return; }
	g_objs[g_cur].design = false;
	g_rp.orig.clear ();
	show_current ();
}
static void on_form_state () { ui_view_dirty (g_status); ui_view_dirty (g_tabs); }
static void on_form_action (const bf::Action &a)
{
	switch (a.kind)
	{
	case bf::A_OPEN_FORM:
		if (!form_name_taken (a.arg)) { say ("Base", std::string (TR ("Ce formulaire n'existe pas : ")) + a.arg); return; }
		open_object (O_FORM, a.arg, false);
		break;
	case bf::A_RUN_QUERY: open_object (O_QUERY, a.arg, false); break;
	case bf::A_CLOSE:
		if (g_cur >= 0) { g_objs.erase (g_objs.begin () + g_cur); g_fr.orig.clear (); if (g_cur >= (int) g_objs.size ()) g_cur = (int) g_objs.size () - 1; show_current (); }
		break;
	}
}
static void on_fgrid_moved (Grid *g) { if (is_form () && g_fr.list && g == g_fr.list.get ()) g_fr.list_moved (); ui_view_dirty (g_status); }
static void on_grid_changed () { ui_view_dirty (g_status); }
static void on_des_open (const std::string &t) { open_object (O_TABLE, t, true); }
static void on_des_saved (const std::string &t)
{
	g_list = g_db.objects ();
	for (Obj &o : g_objs) if (o.design && o.type == O_TABLE && o.name != g_des.t.name && o.name == g_des.t.orig) o.name = t;
	if (is_tdesign ()) g_objs[g_cur].name = g_des.t.name;
	refresh ();
}
static void new_table ()
{
	if (!g_db.c) return;
	char b[128];
	snprintf (b, sizeof b, "%s", TR ("Nouvelle table"));
	if (ui_ask ((long) TR ("Nouvelle table"), (long) TR ("Nom de la table :"), (long) b, sizeof b) != 1 || !b[0]) return;
	for (auto &o : g_list) if (!strcasecmp (o.first.c_str (), b)) { say ("Base", TR ("Une table ou une vue porte d\xC3\xA9j\xC3\xA0 ce nom.")); return; }
	g_objs.push_back ({ O_TABLE, b, true });
	g_cur = (int) g_objs.size () - 1;
	g_des.open_new (b);
	layout ();
}

// ---- CSV ---------------------------------------------------------------------------------------------------------------------
static std::vector<std::vector<std::string>> csv_parse (const std::string &s, char sep)
{
	std::vector<std::vector<std::string>> rows;
	std::vector<std::string> row; std::string f;
	bool q = false;
	size_t i = 0;
	if (s.size () >= 3 && (unsigned char) s[0] == 0xEF && (unsigned char) s[1] == 0xBB && (unsigned char) s[2] == 0xBF) i = 3;
	for (; i < s.size (); i++)
	{
		char c = s[i];
		if (q) { if (c == '"') { if (i + 1 < s.size () && s[i + 1] == '"') { f += '"'; i++; } else q = false; } else f += c; continue; }
		if (c == '"') q = true;
		else if (c == sep) { row.push_back (f); f.clear (); }
		else if (c == '\n' || c == '\r') { if (c == '\r' && i + 1 < s.size () && s[i + 1] == '\n') i++; row.push_back (f); f.clear (); if (!(row.size () == 1 && row[0].empty ())) rows.push_back (row); row.clear (); }
		else f += c;
	}
	if (!f.empty () || !row.empty ()) { row.push_back (f); rows.push_back (row); }
	return rows;
}
static int guess_kind (const std::vector<std::vector<std::string>> &rows, size_t col, size_t from)
{
	bool in = true, re = true, da = true, any = false;
	for (size_t r = from; r < rows.size (); r++)
	{
		if (col >= rows[r].size () || rows[r][col].empty ()) continue;
		any = true;
		const std::string &v = rows[r][col];
		char *e; strtoll (v.c_str (), &e, 10); if (*e) in = false;
		std::string w = v; for (char &c : w) if (c == ',') c = '.';
		strtod (w.c_str (), &e); if (*e) re = false;
		int d, m, y; char tail; if (sscanf (v.c_str (), "%d/%d/%d%c", &d, &m, &y, &tail) != 3) da = false;
	}
	if (!any) return bm::K_TEXT;
	return in ? bm::K_INT : re ? bm::K_REAL : da ? bm::K_DATE : bm::K_TEXT;
}
// ---- XLSX: the first sheet's cells as text (ArchiveKit: the ZIP; DocumentKit: the XML) ----------------------------------
static std::string zip_text (long ar, const std::string &name)
{
	long i = ar_find (ar, (long) name.c_str ());
	if (i < 0) return "";
	long t = ar_load (ar, i);
	if (t <= 0) return "";
	std::string s ((const char *) ar_data (t), (size_t) ar_bytes (t));
	ar_free (t);
	return s;
}
static std::string xml_attr (long X, const char *name)
{
	char b[512];
	long n = dk_xml_attr (X, (long) name, (long) b, sizeof b);
	return n < 0 ? std::string () : std::string (b, (size_t) wmin (n, (long) sizeof b - 1));
}
static std::string xml_text (long X)
{
	long n = dk_xml_text (X, 0, 0);
	if (n <= 0) return "";
	std::string s ((size_t) n + 1, '\0');
	dk_xml_text (X, (long) &s[0], n + 1);
	s.resize ((size_t) n);
	return s;
}
static bool xlsx_rows (const char *path, std::vector<std::vector<std::string>> &rows, std::string &sheetName)
{
	long ar = ar_open ((long) path);
	if (ar <= 0) return false;
	// the shared strings (a rich text's runs joined; its phonetic runs left out)
	std::vector<std::string> shared;
	{
		std::string d = zip_text (ar, "xl/sharedStrings.xml");
		long X = d.empty () ? 0 : dk_xml_open ((long) d.data (), (long) d.size ());
		std::string cur; bool inT = false, inSi = false; int skip = 0;
		while (X && dk_xml_next (X) != DKX_EOF)
		{
			long ev = dk_xml_event (X);
			if (ev == DKX_START) { if (dk_xml_is (X, (long) "si")) { inSi = true; cur.clear (); } else if (dk_xml_is (X, (long) "rPh")) skip++; else if (dk_xml_is (X, (long) "t") && !dk_xml_empty (X)) inT = true; }
			else if (ev == DKX_END) { if (dk_xml_is (X, (long) "si")) { shared.push_back (cur); inSi = false; } else if (dk_xml_is (X, (long) "rPh")) skip--; else if (dk_xml_is (X, (long) "t")) inT = false; }
			else if (ev == DKX_TEXT && inT && inSi && !skip) cur += xml_text (X);
		}
		if (X) dk_xml_close (X);
	}
	// the first sheet: workbook.xml's first <sheet>, through its relation
	std::string sheetPath = "xl/worksheets/sheet1.xml";
	{
		std::string wb = zip_text (ar, "xl/workbook.xml"), rid;
		long X = wb.empty () ? 0 : dk_xml_open ((long) wb.data (), (long) wb.size ());
		while (X && dk_xml_next (X) != DKX_EOF)
			if (dk_xml_event (X) == DKX_START && dk_xml_is (X, (long) "sheet")) { sheetName = xml_attr (X, "name"); rid = xml_attr (X, "r:id"); break; }
		if (X) dk_xml_close (X);
		std::string rels = zip_text (ar, "xl/_rels/workbook.xml.rels");
		X = rels.empty () || rid.empty () ? 0 : dk_xml_open ((long) rels.data (), (long) rels.size ());
		while (X && dk_xml_next (X) != DKX_EOF)
			if (dk_xml_event (X) == DKX_START && dk_xml_is (X, (long) "Relationship") && xml_attr (X, "Id") == rid)
			{
				std::string tg = xml_attr (X, "Target");
				sheetPath = tg.compare (0, 1, "/") == 0 ? tg.substr (1) : "xl/" + tg;
				break;
			}
		if (X) dk_xml_close (X);
	}
	std::string d = zip_text (ar, sheetPath);
	ar_close (ar);
	if (d.empty ()) return false;
	long X = dk_xml_open ((long) d.data (), (long) d.size ());
	std::string ref, type, val; bool inV = false, inC = false, inIs = false;
	while (dk_xml_next (X) != DKX_EOF)
	{
		long ev = dk_xml_event (X);
		if (ev == DKX_START)
		{
			if (dk_xml_is (X, (long) "c")) { ref = xml_attr (X, "r"); type = xml_attr (X, "t"); val.clear (); inC = true; if (dk_xml_empty (X)) inC = false; }
			else if (inC && dk_xml_is (X, (long) "v")) inV = true;
			else if (inC && dk_xml_is (X, (long) "is")) inIs = true;
			else if (inIs && dk_xml_is (X, (long) "t")) inV = true;
		}
		else if (ev == DKX_TEXT && inV) val += xml_text (X);
		else if (ev == DKX_END)
		{
			if (dk_xml_is (X, (long) "v") || (inIs && dk_xml_is (X, (long) "t"))) inV = false;
			else if (dk_xml_is (X, (long) "is")) inIs = false;
			else if (dk_xml_is (X, (long) "c") && inC)
			{
				inC = false;
				size_t col = 0, k = 0;
				while (k < ref.size () && ref[k] >= 'A' && ref[k] <= 'Z') col = col * 26 + (size_t) (ref[k++] - 'A' + 1);
				size_t row = (size_t) atoi (ref.c_str () + k);
				if (!col || !row || row > 1000000 || col > 16384) continue;
				std::string v = val;
				if (type == "s") { size_t si = (size_t) atol (val.c_str ()); v = si < shared.size () ? shared[si] : ""; }
				else if (type == "b") v = val == "1" ? "1" : "0";
				else if (type == "e") v = "";
				else if (type.empty () || type == "n") { for (char &ch : v) if (ch == '.') ch = ','; }	// (a number: the decimal comma, as the CSV's)
				if (rows.size () < row) rows.resize (row);
				if (rows[row - 1].size () < col) rows[row - 1].resize (col);
				rows[row - 1][col - 1] = v;
			}
		}
	}
	dk_xml_close (X);
	while (!rows.empty () && rows.back ().empty ()) rows.pop_back ();
	return !rows.empty ();
}

static void import_file ()
{
	if (!g_db.c) return;
	char b[512] = "";
	ui_file_filter ((long) "*.csv;*.txt;*.xlsx");
	long r = ui_file_open ((long) "HOME:/", (long) b, sizeof b);
	ui_file_filter (0);
	if (r != 1 || !b[0]) return;
	std::string path = b, sheet;
	std::vector<std::vector<std::string>> rows;
	bool xlsx = path.size () > 5 && !strcasecmp (path.c_str () + path.size () - 5, ".xlsx");
	char sep = ';';
	if (xlsx)
	{
		if (!xlsx_rows (b, rows, sheet)) { say ("Base", TR ("Ce classeur ne se lit pas (ou sa premi\xC3\xA8re feuille est vide).")); return; }
	}
	else
	{
		std::string data = read_text (b);
		if (data.empty ()) { say ("Base", TR ("Ce fichier est vide ou ne se lit pas.")); return; }
		size_t nl = data.find ('\n'); std::string first = data.substr (0, nl);
		int sc = 0, cm = 0, tb = 0; for (char c : first) { sc += c == ';'; cm += c == ','; tb += c == '\t'; }
		sep = tb > sc && tb > cm ? '\t' : sc >= cm ? ';' : ',';
		rows = csv_parse (data, sep);
	}
	if (rows.empty ()) return;
	std::string name = base_name (b);
	size_t dot = name.find_last_of ('.'); if (dot != std::string::npos) name.resize (dot);
	// the dialog: the table's name, the first line
	const char *dtitle = xlsx ? TR ("Importer un classeur Excel") : TR ("Importer un fichier CSV");
	long d = ui_dialog_begin (560, 300, (long) dtitle);
	dlg_title (dtitle);
	size_t widest = 0; for (auto &rw : rows) widest = wmax (widest, rw.size ());
	char info[200];
	if (xlsx) snprintf (info, sizeof info, TR ("Feuille \xC2\xAB %s \xC2\xBB : %d lignes, %d colonnes"), sheet.c_str (), (int) rows.size (), (int) widest);
	else snprintf (info, sizeof info, TR ("%d lignes, %d colonnes, s\xC3\xA9parateur \xC2\xAB %s \xC2\xBB"), (int) rows.size (), (int) widest, sep == '\t' ? "tab" : sep == ';' ? ";" : ",");
	ui_label (20, 52, 520, 20, (long) info, ULB_DIM);
	ui_label (20, 84, 520, 20, (long) TR ("Nouvelle table"), ULB_DIM);
	long tn = ui_textbox (20, 106, 520, 32, 0);
	ui_w_set_text (tn, (long) name.c_str ());
	long hd = ui_checkbox (20, 152, 520, 24, (long) TR ("Premi\xC3\xA8re ligne : noms des colonnes"), 1);
	ui_w_set_value (hd, 1);
	ui_label (20, 186, 520, 40, (long) TR ("Les types sont devin\xC3\xA9s colonne par colonne (nombre, date jj/mm/aaaa, texte) ; ils se changent ensuite dans le concepteur."), ULB_DIM);
	long e = ui_dialog_button (d, 0, (long) TR ("Importer"), 1, UB_DEFAULT, 540);
	ui_dialog_button (d, 1, (long) TR ("Annuler"), 0, 0, e);
	ui_dialog_cancel (d, 0);
	memset (s_dlgFields, 0, sizeof s_dlgFields); s_dlgFields[0] = tn;
	long ok = ui_dialog_run (d, (long) dlg_fn, 0);
	std::string tname = (const char *) ui_w_get_text (tn);
	bool header = ui_w_get_value (hd) != 0;
	ui_dialog_end (d);
	if (ok != 1 || tname.empty ()) return;
	for (auto &o : g_list) if (!strcasecmp (o.first.c_str (), tname.c_str ())) { say ("Base", TR ("Une table ou une vue porte d\xC3\xA9j\xC3\xA0 ce nom.")); return; }
	size_t ncol = 0; for (auto &rw : rows) ncol = wmax (ncol, rw.size ());
	bm::Table t; t.name = tname;
	t.fields.push_back (F ("N\xC2\xB0", bm::K_AUTO));
	for (size_t c = 0; c < ncol; c++)
	{
		std::string n = header && c < rows[0].size () && !rows[0][c].empty () ? rows[0][c] : std::string (TR ("Colonne ")) + std::to_string (c + 1);
		for (const bm::Field &f : t.fields) if (!strcasecmp (f.name.c_str (), n.c_str ())) n += " " + std::to_string (c + 1);
		t.fields.push_back (F (n.c_str (), guess_kind (rows, c, header ? 1 : 0)));
	}
	std::string err = bm::apply (g_db, t);
	if (!err.empty ()) { say ("Base", err); return; }
	std::string sql = "INSERT INTO " + bm::qi (tname) + " (";
	for (size_t c = 1; c < t.fields.size (); c++) sql += (c > 1 ? ", " : "") + bm::qi (t.fields[c].name);
	sql += ") VALUES (";
	for (size_t c = 1; c < t.fields.size (); c++) sql += (c > 1 ? ", ?" : "?") + std::to_string (c);
	sql += ")";
	db_stmt *s;
	int bad = 0, good = 0;
	std::string firstErr;
	db_begin (g_db.c, DB_IMMEDIATE);
	if (db_prepare (g_db.c, sql.c_str (), &s) == DB_OK)
	{
		for (size_t r2 = header ? 1 : 0; r2 < rows.size (); r2++)
		{
			bool okRow = true; std::string why;
			for (size_t c = 0; c < ncol; c++)
				if (!bm::bind_typed (s, (int) c + 1, t.fields[c + 1].kind, c < rows[r2].size () ? rows[r2][c] : "", why)) okRow = false;
			if (okRow && db_step (s) == DB_DONE) good++;
			else { bad++; if (firstErr.empty ()) firstErr = why.empty () ? db_error (g_db.c) : why; }
			db_reset (s); db_clear (s);
		}
		db_finalize (s);
	}
	db_commit (g_db.c);
	g_list = g_db.objects ();
	char m[400];
	if (bad) snprintf (m, sizeof m, TR ("%d lignes import\xC3\xA9" "es dans %s, %d refus\xC3\xA9" "es (premi\xC3\xA8re raison : %s)."), good, tname.c_str (), bad, firstErr.c_str ());
	else snprintf (m, sizeof m, TR ("%d lignes import\xC3\xA9" "es dans %s."), good, tname.c_str ());
	say (TR ("Importer un fichier CSV"), m);
	open_object (O_TABLE, tname, false);
	refresh ();
}
static void export_csv ()
{
	if (g_cur < 0 || g_objs[g_cur].type == O_SCHEMA) { say ("Base", TR ("Ouvrez d'abord une table ou une vue.")); return; }
	std::string name = g_objs[g_cur].name;
	char b[512] = "";
	if (ui_file_save ((long) "HOME:/documents", (long) (name + ".csv").c_str (), (long) b, sizeof b) != 1 || !b[0]) return;
	db_stmt *s;
	if (db_prepare (g_db.c, ("SELECT * FROM " + bm::qi (name)).c_str (), &s) != DB_OK) { say ("Base", db_error (g_db.c)); return; }
	auto q = [] (const std::string &v) { if (v.find_first_of (";\"\n\r") == std::string::npos) return v; std::string o = "\""; for (char c : v) { if (c == '"') o += '"'; o += c; } return o + "\""; };
	std::string out;
	for (int i = 0; i < db_cols (s); i++) out += (i ? ";" : "") + q (db_col_name (s, i));
	out += "\r\n";
	int n = 0;
	while (db_step (s) == DB_ROW)
	{
		for (int i = 0; i < db_cols (s); i++) { const char *t = db_col_text (s, i); out += (i ? ";" : "") + q (t ? t : ""); }
		out += "\r\n"; n++;
	}
	db_finalize (s);
	write_text (b, out);
	char m[200]; snprintf (m, sizeof m, TR ("%d lignes export\xC3\xA9" "es."), n);
	say (TR ("Exporter en CSV"), m);
}

// ---- the menus and the ribbon --------------------------------------------------------------------------------------------
enum { M_NEW = 1, M_OPEN, M_CLOSE, M_IMPORT, M_EXPORT, M_PUBLISH,
       M_SHEET = 10, M_DESIGN, M_NEWREC, M_DELREC, M_SORTUP, M_SORTDOWN, M_NOSORT,
       M_NEWTABLE = 20, M_ADDFIELD, M_DELFIELD, M_RELATION, M_SAVETABLE, M_SCHEMA, M_NEWQUERY, M_RUNQUERY, M_NEWFORM, M_QUICKFORM,
       M_NEWREPORT = 40, M_QUICKREPORT,
       M_NAV = 30, M_ABOUT = 99 };
static const char MENUS[] =
	"M*\n" "I99\t\xC3\x80 propos de Base\n"
	"MFichier\n" "I1\tNouvelle base\xE2\x80\xA6\tCtrl+N\n" "I2\tOuvrir\xE2\x80\xA6\tCtrl+O\n" "I3\tFermer la base\n" "-\n" "I4\tImporter (CSV, Excel)\xE2\x80\xA6\n" "I5\tExporter en CSV\xE2\x80\xA6\n" "-\n" "I6\tPublier cette base sur le web\xE2\x80\xA6\n"
	"MDonn\xC3\xA9" "es\n" "I10\tFeuille de donn\xC3\xA9" "es\n" "I11\tCr\xC3\xA9" "ation\n" "-\n" "I12\tNouvel enregistrement\n" "I13\tSupprimer l'enregistrement\n" "-\n"
	"I14\tTrier par ordre croissant\n" "I15\tTrier par ordre d\xC3\xA9" "croissant\n" "I16\tSans tri\n"
	"MCr\xC3\xA9" "ation\n" "I20\tNouvelle table\xE2\x80\xA6\n" "I21\tAjouter un champ\xE2\x80\xA6\n" "I22\tRetirer le champ\n" "I23\tNouvelle relation\xE2\x80\xA6\n" "-\n" "I24\tEnregistrer\tCtrl+S\n" "-\n" "I26\tNouvelle requ\xC3\xAAte\xE2\x80\xA6\n" "I27\tEx\xC3\xA9" "cuter la requ\xC3\xAAte\tF5\n" "-\n" "I28\tNouveau formulaire\xE2\x80\xA6\n" "I29\tFormulaire rapide\n" "-\n" "I40\tNouvel \xC3\xA9tat\xE2\x80\xA6\n" "I41\t\xC3\x89tat rapide\n" "-\n" "I25\tSch\xC3\xA9ma de la base\n"
	"MAffichage\n" "I30\tVolet de navigation\tF11\n";

// The ids of the ribbon alone.
enum { M_QVDESIGN = 50, M_QVSQL, M_MODEL1, M_MODEL2, M_HOME };

static void file_info ()
{
	if (!g_db.c) { g_rib.set_info (TR ("Aucune base ouverte")); return; }
	int n[5] = {};
	for (const auto &o : g_list) if (o.first.compare (0, 6, "korin_") != 0) n[o.second == "view" ? 1 : 0]++;
	n[2] = (int) g_db.named_objects ("query").size (); n[3] = (int) g_db.named_objects ("form").size (); n[4] = (int) g_db.named_objects ("report").size ();
	struct stat st; long long size = stat (g_db.path.c_str (), &st) == 0 ? (long long) st.st_size : 0;
	char t[900];
	snprintf (t, sizeof t, "%s\n%s\t%s\n%s\t%lld Ko\n%s\t%d\n%s\t%d\n%s\t%d\n%s\t%d",
		  base_name (g_db.path).c_str (), TR ("Emplacement"), g_db.path.c_str (), TR ("Taille"), (size + 1023) / 1024,
		  TR ("Tables"), n[0], TR ("Requ\xC3\xAAtes"), n[1] + n[2], TR ("Formulaires"), n[3], TR ("\xC3\x89tats"), n[4]);
	g_rib.set_info (t);
}
// Access's ribbon: Fichier (the Backstage), Accueil, Créer, Données externes, Outils de base de données, and the
// contextual tabs of a table's design, a query, a form's or a report's design.
static void build_ribbon ()
{
	using namespace rb;
	Ribbon &r = g_rib;
	r.create (&ui, "Base");
	static std::string recentPath = docs_dir () + "/.recent";
	r.recent_file (recentPath.c_str ());
	r.on_layout = layout;
	r.on_file = file_info;
	r.qat (M_SAVETABLE, "glyph-tb-save", "Enregistrer (Ctrl+S)");
	r.qat (M_NAV, "glyph-tb-navpane", "Volet de navigation (F11)");
	// Fichier: the Backstage
	r.file_page ("Nouveau", "glyph-tb-new", "Nouveau");
	r.file_card (M_NEW, "glyph-tb-new", "Base de donn\xC3\xA9" "es vide", "Un fichier SQLite, sans table");
	r.file_card (M_MODEL1, "glyph-tb-people", "Contacts", "Personnes, soci\xC3\xA9t\xC3\xA9s, un formulaire et un \xC3\xA9tat");
	r.file_card (M_MODEL2, "glyph-tb-report", "Ventes", "Clients, produits, commandes et leurs lignes");
	r.file_recent ("Ouvrir", "glyph-tb-open", "Ouvrir");
	r.file_card (M_OPEN, "glyph-tb-open", "Parcourir", "Une base de vos dossiers : .base.db, .sqlite, .db");
	r.file_info ("Informations", "glyph-tb-info", "Informations");
	r.file_sep ();
	r.file_command ("Enregistrer", "glyph-tb-save", M_SAVETABLE);
	r.file_command ("Fermer", "glyph-tb-cross", M_CLOSE);
	r.file_page ("Exporter", "glyph-tb-export", "Exporter");
	r.file_card (M_EXPORT, "glyph-tb-export", "Fichier texte (CSV)", "La table ou la requ\xC3\xAAte choisie, pour un tableur");
	r.file_card (M_PUBLISH, "glyph-tb-globe", "Publier sur le web", "Les formulaires et les \xC3\xA9tats, sur le serveur web de Korin");
	r.file_sep ();
	r.file_command ("\xC3\x80 propos", "glyph-tb-info", M_ABOUT);

	// Accueil
	r.tab ("Accueil");
	r.group ("Affichages", "glyph-tb-grid");
	Item &v = r.large (M_SHEET, "glyph-tb-grid", "Affichage", "Le mode Feuille de donn\xC3\xA9" "es ou le mode Cr\xC3\xA9" "ation", F_SPLIT);
	r.menu (v, M_SHEET, "Mode Feuille de donn\xC3\xA9" "es"); r.menu (v, M_DESIGN, "Mode Cr\xC3\xA9" "ation"); r.menu (v, M_QVSQL, "Mode SQL");
	r.group ("Trier et filtrer", "glyph-tb-sortaz");
	r.small (M_SORTUP, "glyph-tb-sortaz", "Croissant", "Trier par ordre croissant la colonne du curseur");
	r.small (M_SORTDOWN, "glyph-tb-sortza", "D\xC3\xA9" "croissant", "Trier par ordre d\xC3\xA9" "croissant");
	r.small (M_NOSORT, "glyph-tb-eraser", "Supprimer le tri", "L'ordre de la table");
	r.group ("Enregistrements", "glyph-tb-table");
	r.small (M_NEWREC, "glyph-tb-plus", "Nouveau", "Un nouvel enregistrement");
	r.small (M_SAVETABLE, "glyph-tb-save", "Enregistrer", "Enregistrer (Ctrl+S)");
	r.small (M_DELREC, "glyph-tb-trash", "Supprimer", "Supprimer l'enregistrement");

	// Créer
	r.tab ("Cr\xC3\xA9" "er");
	r.group ("Tables", "glyph-tb-table");
	r.large (M_NEWTABLE, "glyph-tb-table", "Table", "Une nouvelle table, en mode Cr\xC3\xA9" "ation");
	r.group ("Requ\xC3\xAAtes", "glyph-tb-query");
	r.large (M_NEWQUERY, "glyph-tb-query", "Cr\xC3\xA9" "ation de requ\xC3\xAAte", "Une requ\xC3\xAAte : grille, simple ou SQL");
	r.group ("Formulaires", "glyph-tb-form");
	r.large (M_QUICKFORM, "glyph-tb-form", "Formulaire", "Un formulaire en un clic depuis la table choisie");
	r.large (M_NEWFORM, "glyph-tb-form", "Cr\xC3\xA9" "ation de formulaire", "Un formulaire vide, en mode Cr\xC3\xA9" "ation");
	r.group ("\xC3\x89tats", "glyph-tb-report");
	r.large (M_QUICKREPORT, "glyph-tb-report", "\xC3\x89tat", "Un \xC3\xA9tat en liste en un clic depuis la table ou la requ\xC3\xAAte choisie");
	r.large (M_NEWREPORT, "glyph-tb-report", "Cr\xC3\xA9" "ation d'\xC3\xA9tat", "Un \xC3\xA9tat vide, en mode Cr\xC3\xA9" "ation");

	// Données externes
	r.tab ("Donn\xC3\xA9" "es externes");
	r.group ("Importer et lier", "glyph-tb-import");
	r.large (M_IMPORT, "glyph-tb-import", "Nouvelle source de donn\xC3\xA9" "es", "Importer un fichier CSV ou un classeur Excel");
	r.group ("Exporter", "glyph-tb-export");
	r.large (M_EXPORT, "glyph-tb-export", "Fichier texte", "La table ou la requ\xC3\xAAte choisie en CSV");
	r.group ("Web", "glyph-tb-globe");
	r.large (M_PUBLISH, "glyph-tb-globe", "Publier sur le web", "Les formulaires et les \xC3\xA9tats expos\xC3\xA9s, sur le serveur web de Korin");

	// Outils de base de données
	r.tab ("Outils de base de donn\xC3\xA9" "es");
	r.group ("Relations", "glyph-tb-relation");
	r.large (M_SCHEMA, "glyph-tb-relation", "Relations", "Le sch\xC3\xA9ma de la base : ses tables et leurs relations");
	r.group ("Afficher/Masquer", "glyph-tb-navpane");
	r.large (M_NAV, "glyph-tb-navpane", "Volet de navigation", "Le volet des objets de la base (F11)", F_TOGGLE);

	// the contextual tabs
	T_TDESIGN = r.tab ("Cr\xC3\xA9" "ation de table", true);
	r.group ("Affichages", "glyph-tb-grid");
	r.large (M_SHEET, "glyph-tb-grid", "Affichage", "Le mode Feuille de donn\xC3\xA9" "es");
	r.group ("Outils", "glyph-tb-key");
	r.large (M_ADDFIELD, "glyph-tb-addfield|glyph-tb-addfield-a", "Ins\xC3\xA9rer un champ", "Ajouter un champ \xC3\xA0 la table");
	r.small (M_DELFIELD, "glyph-tb-delcells", "Supprimer le champ", "Retirer le champ choisi");
	r.small (M_RELATION, "glyph-tb-relation", "Nouvelle relation", "Une relation de ce champ vers une autre table");
	r.small (M_SAVETABLE, "glyph-tb-save", "Enregistrer", "Enregistrer la table (Ctrl+S)");
	T_QUERY = r.tab ("Requ\xC3\xAAte", true);
	r.group ("R\xC3\xA9sultats", "glyph-tb-play");
	Item &qv = r.large (M_QVDESIGN, "glyph-tb-design", "Affichage", "La grille, le SQL ou les r\xC3\xA9sultats", F_MENU);
	r.menu (qv, M_QVDESIGN, "Mode Cr\xC3\xA9" "ation"); r.menu (qv, M_QVSQL, "Mode SQL"); r.menu (qv, M_RUNQUERY, "Mode Feuille de donn\xC3\xA9" "es");
	r.large (M_RUNQUERY, "glyph-tb-play", "Ex\xC3\xA9" "cuter", "Les r\xC3\xA9sultats de la requ\xC3\xAAte (F5)", F_ACCENT);
	r.group ("Enregistrer", "glyph-tb-save");
	r.large (M_SAVETABLE, "glyph-tb-save", "Enregistrer", "Enregistrer la requ\xC3\xAAte (Ctrl+S)");
	T_FDESIGN = r.tab ("Cr\xC3\xA9" "ation de formulaire", true);
	r.group ("Affichages", "glyph-tb-form");
	r.large (M_SHEET, "glyph-tb-form", "Mode Formulaire", "Le formulaire, avec ses donn\xC3\xA9" "es");
	r.group ("Enregistrer", "glyph-tb-save");
	r.large (M_SAVETABLE, "glyph-tb-save", "Enregistrer", "Enregistrer le formulaire (Ctrl+S)");
	T_RDESIGN = r.tab ("Cr\xC3\xA9" "ation d'\xC3\xA9tat", true);
	r.group ("Affichages", "glyph-tb-report");
	r.large (M_SHEET, "glyph-tb-report", "Aper\xC3\xA7u", "L'\xC3\xA9tat, avec ses donn\xC3\xA9" "es");
	r.group ("Enregistrer", "glyph-tb-save");
	r.large (M_SAVETABLE, "glyph-tb-save", "Enregistrer", "Enregistrer l'\xC3\xA9tat (Ctrl+S)");
}
// What the ribbon shows: the commands a closed base cannot do in grey, the contextual tabs, the views.
static void ribbon_state (bool open, bool isSheet, bool isDesign)
{
	rb::Ribbon &r = g_rib;
	static const int NEED[] = { M_CLOSE, M_IMPORT, M_EXPORT, M_PUBLISH, M_SHEET, M_DESIGN, M_NEWREC, M_DELREC, M_SORTUP, M_SORTDOWN, M_NOSORT,
				    M_NEWTABLE, M_SCHEMA, M_NEWQUERY, M_QUICKFORM, M_NEWFORM, M_QUICKREPORT, M_NEWREPORT, M_SAVETABLE, M_NAV };
	for (int id : NEED) r.set_enabled (id, open);
	if (open)
	{
		bool sheet = isSheet && !is_query ();
		r.set_enabled (M_SORTUP, sheet); r.set_enabled (M_SORTDOWN, sheet); r.set_enabled (M_NOSORT, sheet);
		r.set_enabled (M_NEWREC, sheet || is_form ()); r.set_enabled (M_DELREC, sheet || is_form ());
		r.set_enabled (M_SHEET, g_cur >= 0 && g_objs[g_cur].type != O_SCHEMA);
		r.set_enabled (M_SAVETABLE, g_cur >= 0 && (g_objs[g_cur].design || is_query () || is_form ()));
	}
	r.set_on (M_SHEET, isSheet || is_form () || is_report ()); r.set_on (M_DESIGN, isDesign);
	r.set_on (M_NAV, open && g_navShown);
	r.show_tab (T_TDESIGN, open && is_tdesign (), true);
	r.show_tab (T_QUERY, open && is_query (), true);
	r.show_tab (T_FDESIGN, open && is_fdesign (), true);
	r.show_tab (T_RDESIGN, open && is_rdesign (), true);
	r.set_title (open ? (base_name (g_db.path) + TR (" : Base de donn\xC3\xA9" "es - Base")).c_str () : "Base");
}

static void refresh ()
{
	g_list = g_db.c ? g_db.objects () : std::vector<std::pair<std::string, std::string>> ();
	layout ();
}
static void layout ()
{
	int w = (int) ui.w, h = (int) ui.h;
	ui_fill (0, 0, w, h, jet (J_FACE));
	bool open = g_db.c != 0;
	bool isDesign = open && is_tdesign (), isFDesign = open && is_fdesign (), isForm = open && is_form ();
	bool isReport = open && is_report (), isRDesign = open && is_rdesign ();
	bool isSchema = open && g_cur >= 0 && g_objs[g_cur].type == O_SCHEMA;
	bool isQuery = open && is_query ();
	bool isSheet = open && g_cur >= 0 && !isDesign && !isSchema && !isFDesign && !isForm && !isReport && !isRDesign && (!isQuery || g_objs[g_cur].qview == QV_RESULTS);
	ribbon_state (open, isSheet, isDesign || isFDesign || isRDesign || (isQuery && g_objs[g_cur].qview == QV_DESIGN));
	g_rib.place (w, h);
	int top = g_rib.height ();
	ui_w_show (g_home, !open);
	if (!open)
	{
		ui_w_move (g_home, 0, top, w, h - top);
		long hide[] = { g_nav, g_tabs, g_status, g_grid.view, g_des.view, g_schema };
		for (long x : hide) ui_w_show (x, 0);
		g_des.show (false);
		g_qd.show (-1);
		g_fr.show (false); g_fd.show (false);
		g_rp.show (false); g_rd.show (false);
		ui_view_dirty (g_home);
	}
	else
	{
		int x = 0;
		ui_w_show (g_nav, g_navShown);
		if (g_navShown) { ui_w_move (g_nav, 0, top, NAV_W, h - top); x = NAV_W; }
		ui_w_move (g_tabs, x, top, w - x, TABS_H);
		ui_w_show (g_tabs, 1);
		int ct = top + TABS_H, ch = h - ct - STATUS_H, cw = w - x;
		ui_w_move (g_status, x, h - STATUS_H, cw, STATUS_H);
		ui_w_show (g_status, 1);
		ui_w_show (g_grid.view, isSheet || (g_cur < 0));
		ui_w_show (g_des.view, isDesign);
		ui_w_show (g_schema, isSchema);
		if (isDesign)
		{
			ui_w_move (g_des.view, x, ct, cw - PROP_W, ch);
			g_des.vx = x; g_des.vy = ct;
			ui_fill (x + cw - PROP_W, ct, PROP_W, ch, jet (J_FACE));
			ui_fill (x + cw - PROP_W, ct, 1, ch, jet (J_LIGNE));
			g_des.show (true);
			g_des.place (x + cw - PROP_W, ct, PROP_W, ch);
		}
		else g_des.show (false);
		int gt = ct, gh = ch;
		if (isQuery)
		{
			g_qd.show (g_objs[g_cur].qview);
			g_qd.place (x, ct, cw, ch);
			gt = ct + Q_STRIP; gh = ch - Q_STRIP;		// (the results under the query's strip)
		}
		else g_qd.show (-1);
		if (isForm) { g_fr.show (true); g_fr.place (x, ct, cw, ch); } else g_fr.show (false);
		if (isFDesign) { g_fd.show (true); g_fd.place (x, ct, cw, ch); } else g_fd.show (false);
		if (isReport) { g_rp.show (true); g_rp.place (x, ct, cw, ch); } else g_rp.show (false);
		if (isRDesign) { g_rd.show (true); g_rd.place (x, ct, cw, ch); } else g_rd.show (false);
		ui_w_move (g_grid.view, x, gt, cw, gh); g_grid.vx = x; g_grid.vy = gt;
		ui_w_move (g_schema, x, ct, cw, ch);
		long dv[] = { g_nav, g_tabs, g_status, g_grid.view, g_des.view, g_schema, g_qd.view, g_fr.view, g_fd.view, g_rp.view, g_rd.view };
		for (long v : dv) ui_view_dirty (v);
	}
	ui_w_draw (0);
	ui_view_flush ();
	ui_update_all ();
}
static void on_resize (long, long) { layout (); }

static void command (long id)
{
	bool open = g_db.c != 0;
	bool isDesign = is_tdesign (), isSheet = g_cur >= 0 && !g_objs[g_cur].design && g_objs[g_cur].type != O_SCHEMA && g_objs[g_cur].type != O_FORM;
	switch (id)
	{
	case M_NEW: new_base (0); break;
	case M_OPEN: open_dialog (); break;
	case M_CLOSE:
		if (!leave_ok ()) return;
		g_grid.commit (); close_objects (); g_db.close (); layout (); break;
	case M_IMPORT: if (open) import_file (); break;
	case M_EXPORT: if (open) export_csv (); break;
	case M_PUBLISH: if (open) publish_base (docs_dir ()); break;
	case M_SHEET: if (g_cur >= 0 && g_objs[g_cur].type != O_SCHEMA) { if (is_fdesign ()) form_run (); else if (is_rdesign ()) report_run (); else open_object (g_objs[g_cur].type, g_objs[g_cur].name, false); } break;
	case M_DESIGN:
		if (g_cur >= 0 && (g_objs[g_cur].type == O_TABLE || g_objs[g_cur].type == O_FORM || g_objs[g_cur].type == O_REPORT)) open_object (g_objs[g_cur].type, g_objs[g_cur].name, true);
		else if (is_query ()) on_q_view (QV_DESIGN);
		break;
	case M_NEWQUERY: new_query (); break;
	case M_NEWFORM: new_form (false); break;
	case M_QUICKFORM: new_form (true); break;
	case M_NEWREPORT: new_report (false); break;
	case M_QUICKREPORT: new_report (true); break;
	case M_RUNQUERY: if (is_query ()) on_q_view (QV_RESULTS); break;
	case M_NEWREC: if (is_form ()) g_fr.widget (g_fr.bNew, UN_ACTIVATE); else if (isSheet && !g_grid.readonly) { g_grid.commit (); g_grid.go (g_grid.n, 1); } break;
	case M_DELREC:
		if (is_form ()) { g_fr.widget (g_fr.bDel, UN_ACTIVATE); break; }
		if (isSheet && g_grid.cur < g_grid.n && ui_message ((long) "Base", (long) TR ("Supprimer cet enregistrement ? Cela ne peut pas \xC3\xAAtre annul\xC3\xA9."), UM_YESNO) == 1)
			if (!g_grid.delete_record ()) say ("Base", g_grid.error);
		break;
	case M_SORTUP: if (isSheet) g_grid.sort (g_grid.ccol, false); break;
	case M_SORTDOWN: if (isSheet) g_grid.sort (g_grid.ccol, true); break;
	case M_NOSORT: if (isSheet) g_grid.sort (-1, false); break;
	case M_NEWTABLE: new_table (); break;
	case M_ADDFIELD: if (isDesign) g_des.ask_field (); break;
	case M_DELFIELD: if (isDesign) g_des.delete_field (); break;
	case M_RELATION: if (isDesign) g_des.relation_dialog (); break;
	case M_SAVETABLE: if (isDesign) g_des.save (); else if (is_query ()) save_query (); else if (is_fdesign ()) save_form (); else if (is_rdesign ()) save_report (); else if (is_form ()) g_fr.save (); break;
	case M_SCHEMA: if (open) open_object (O_SCHEMA, "", false); break;
	case M_NAV: g_navShown = !g_navShown; layout (); break;
	case M_ABOUT: say ("Base", TR ("Base, les bases de donn\xC3\xA9" "es de Korin OS : des fichiers SQLite, des tables et leurs relations, des vues, des requ\xC3\xAAtes, des formulaires et des \xC3\xA9tats.")); break;
	}
	ui_view_dirty (g_status);
	ui_view_dirty (g_tabs);
	ui_view_dirty (g_nav);
}
static void on_widget (long w, long code)
{
	if (w == g_grid.edit && code == UN_ACTIVATE)
	{
		if (g_grid.commit ()) { g_grid.go (g_grid.cur + 1, g_grid.ccol); g_grid.skipEnterAt = ui_ticks (); }	// (la même Entrée ne rouvre pas la saisie)
		ui_view_dirty (g_status);
		return;
	}
	if ((code == UN_CHANGE || code == UN_ACTIVATE) && g_des.changed (w)) { ui_view_dirty (g_status); return; }
	if (is_form () && g_fr.widget (w, code)) { ui_view_dirty (g_status); return; }
	if (is_fdesign () && g_fd.widget (w, code)) { ui_view_dirty (g_status); ui_view_dirty (g_tabs); return; }
	if (is_report () && g_rp.widget (w, code)) { ui_view_dirty (g_status); return; }
	if (is_rdesign () && g_rd.widget (w, code)) { ui_view_dirty (g_status); ui_view_dirty (g_tabs); return; }
	if (is_query () && g_qd.widget (w, code)) { ui_view_dirty (g_status); ui_view_dirty (g_tabs); ui_view_dirty (g_nav); return; }
	if (code == UN_ACTIVATE && w == g_des.b_save) command (M_SAVETABLE);
}
// A command of the ribbon: the menus' ids, and its own.
static void ribbon_command (int id)
{
	switch (id)
	{
	case rb::RB_RECENT:
		if (!leave_ok ()) return;
		g_grid.commit ();
		if (open_base (g_rib.recent_pick (), false)) refresh (); else layout ();
		return;
	case rb::RB_BACK: return;
	case M_MODEL1: new_base (1); return;
	case M_MODEL2: new_base (2); return;
	case M_QVDESIGN: on_q_view (QV_DESIGN); return;
	case M_QVSQL: if (is_query ()) on_q_view (QV_SQL); return;
	}
	command (id);
}

static void g_paint (long, long w, long h) { g_grid.paint (w, h); }
static long g_mouse (long, long k, long x, long y, long i) { long r = g_grid.mouse (k, x, y, i); ui_view_dirty (g_status); return r; }
static long g_key (long, long hid, long ch, long m) { long r = g_grid.key (hid, ch, m); ui_view_dirty (g_status); return r; }
static long g_wheel (long, long n) { return g_grid.wheel (n); }
static void d_paint (long, long w, long h) { g_des.paint (w, h); }
static long d_mouse (long, long k, long x, long y, long i) { long r = g_des.mouse (k, x, y, i); ui_view_dirty (g_status); return r; }
static long d_key (long, long hid, long ch, long m) { long r = g_des.key (hid, ch, m); ui_view_dirty (g_status); return r; }
static void q_paint (long, long w, long h) { g_qd.paint (w, h); }
static long q_mouse (long, long k, long x, long y, long i) { long r = g_qd.mouse (k, x, y, i); ui_view_dirty (g_status); return r; }
static long q_key (long, long hid, long ch, long m) { return g_qd.key (hid, ch, m); }
static void fr_paint (long, long w, long h) { g_fr.paint (w, h); }
static long fr_wheel (long, long n) { return g_fr.wheel (n); }
static void fd_paint (long, long w, long h) { g_fd.paint (w, h); }
static long fd_mouse (long, long k, long x, long y, long i) { long r = g_fd.mouse (k, x, y, i); ui_view_dirty (g_status); ui_view_dirty (g_tabs); return r; }
static long fd_key (long, long hid, long ch, long m) { long r = g_fd.key (hid, ch, m); ui_view_dirty (g_status); return r; }

static void rp_paint (long, long w, long h) { g_rp.paint (w, h); }
static long rp_mouse (long, long k, long, long, long) { if (k == 1) ui_w_focus (g_rp.view); return 0; }
static long rp_key (long, long hid, long ch, long m) { long r = g_rp.key (hid, ch, m); ui_view_dirty (g_status); return r; }
static long rp_wheel (long, long n) { return g_rp.wheel (n); }
static void rd_paint (long, long w, long h) { g_rd.paint (w, h); }
static long rd_mouse (long, long k, long x, long y, long i) { long r = g_rd.mouse (k, x, y, i); if (k == 1 || k == 2) { ui_view_dirty (g_status); ui_view_dirty (g_tabs); } return r; }
static long rd_key (long, long hid, long ch, long m) { long r = g_rd.key (hid, ch, m); ui_view_dirty (g_status); return r; }
static long rd_wheel (long, long n) { return g_rd.wheel (n); }

static void build_window ()
{
	ui_menu ((long) MENUS);
	g_saved = 0;
	build_ribbon ();
	g_home = ui_view (0, 0, 10, 10, 0); ui_view_on (g_home, (long) home_paint, (long) home_mouse, 0, 0);
	g_nav = ui_view (0, 0, 10, 10, 0); ui_view_on (g_nav, (long) nav_paint, (long) nav_mouse, 0, 0);
	g_tabs = ui_view (0, 0, 10, 10, 0); ui_view_on (g_tabs, (long) tabs_paint, (long) tabs_mouse, 0, 0);
	g_status = ui_view (0, 0, 10, 10, 0); ui_view_on (g_status, (long) status_paint, 0, 0, 0);
	g_schema = ui_view (0, 0, 10, 10, 0); ui_view_on (g_schema, (long) schema_paint, (long) schema_mouse, 0, 0);
	g_grid.view = ui_view (0, 0, 10, 10, UVW_FOCUS); ui_view_on (g_grid.view, (long) g_paint, (long) g_mouse, (long) g_key, (long) g_wheel);
	g_grid.edit = ui_textbox (0, 0, 10, 28, 0); ui_w_show (g_grid.edit, 0);
	g_grid.on_changed = on_grid_changed;
	g_des.view = ui_view (0, 0, 10, 10, UVW_FOCUS); ui_view_on (g_des.view, (long) d_paint, (long) d_mouse, (long) d_key, 0);
	g_des.build ();
	g_des.on_open = on_des_open; g_des.on_saved = on_des_saved;
	g_qd.view = ui_view (0, 0, 10, 10, UVW_FOCUS); ui_view_on (g_qd.view, (long) q_paint, (long) q_mouse, (long) q_key, 0);
	g_qd.build ();
	g_qd.on_view = on_q_view; g_qd.on_run = run_query; g_qd.on_save = save_query; g_qd.on_as_view = query_as_view;
	g_fr.view = ui_view (-2000, -2000, 10, 10, 0); ui_view_on (g_fr.view, (long) fr_paint, 0, 0, (long) fr_wheel); ui_w_show (g_fr.view, 0);
	g_fr.build_strip ();
	g_fr.on_action = on_form_action; g_fr.on_state = on_form_state; g_fr.ask_params = ask_params;
	s_fgridChanged = [] () { if (is_form ()) { g_fr.recalc (); g_fr.needRepaint = true; } };
	s_fgridMoved = on_fgrid_moved;
	g_fd.view = ui_view (-2000, -2000, 10, 10, UVW_FOCUS); ui_view_on (g_fd.view, (long) fd_paint, (long) fd_mouse, (long) fd_key, 0); ui_w_show (g_fd.view, 0);
	g_fd.build ();
	g_fd.on_save = save_form; g_fd.on_run = form_run;
	g_rp.view = ui_view (-2000, -2000, 10, 10, UVW_FOCUS); ui_view_on (g_rp.view, (long) rp_paint, (long) rp_mouse, (long) rp_key, (long) rp_wheel); ui_w_show (g_rp.view, 0);
	g_rp.build ();
	g_rp.ask_params = ask_params;
	g_rd.view = ui_view (-2000, -2000, 10, 10, UVW_FOCUS); ui_view_on (g_rd.view, (long) rd_paint, (long) rd_mouse, (long) rd_key, (long) rd_wheel); ui_w_show (g_rd.view, 0);
	g_rd.build ();
	g_rd.on_save = save_report; g_rd.on_run = report_run;
}

// The base written by another connection (baseweb, a form on the web ; §9.3): every 2 s, PRAGMA data_version ; when it
// changed, the form or the table's datasheet shown is read again (not while a value is being typed)
static void outside_changes ()
{
	static long long version = -1, last = 0;
	static const void *conn = 0;
	if (!g_db.c) { version = -1; return; }
	struct timespec ts;
	clock_gettime (CLOCK_MONOTONIC, &ts);
	long long ms = (long long) ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
	if (ms - last < 2000) return;
	last = ms;
	long long v = -1;
	db_stmt *s;
	if (db_prepare (g_db.c, "PRAGMA data_version", &s) == DB_OK) { if (db_step (s) == DB_ROW) v = db_col_int (s, 0); db_finalize (s); }
	if (v < 0) return;
	bool changed = version >= 0 && conn == (const void *) g_db.c && v != version;
	version = v; conn = (const void *) g_db.c;
	if (!changed) return;
	if (is_form ()) { if (g_fr.outside_change ()) ui_view_dirty (g_status); }
	else if (g_cur >= 0 && g_objs[g_cur].type == O_TABLE && !g_objs[g_cur].design && !g_grid.editing) { g_grid.reload (); ui_view_dirty (g_status); }
}

int main (int argc, char **argv)
{
	if (!uikit_open (&ui) || !archivekit_kit_open () || !documentkit_kit_open ()) return 1;
	char dict[96];
	snprintf (dict, sizeof dict, "/apps/%s.app/lang-%s.txt", APP, (const char *) ui_lang ());
	ui_tr_load ((long) dict);
	s_jet = (const unsigned *) ui_tokens ();
	long scr[4] = { 1024, 768, 0, 0 };
	ui_screen ((long) scr);
	int sw = (int) scr[0], sh = (int) (scr[1] - scr[2] - scr[3]);
	int w = sw <= 1280 ? sw - 40 : wmin (sw - 120, 1600), h = sw <= 1280 ? sh - 40 : wmin (sh - 80, 1000);
	if (ui_window_ex (-1, -1, w, h, (long) "Base", WF_RESIZABLE) <= 0) return 1;
	if (sw <= 1280) ui_maximize ();
	ui_min_size (760, 480);
	ui_on_resize ((long) on_resize, 0);
	build_window ();
	if (argc > 1 && argv[1][0]) open_base (argv[1], false);
	layout ();
	for (;;)
	{
		long t = ui_event (50);
		if (t == WEV_CLOSE)
		{
			if (!leave_ok ()) continue;
			break;
		}
		if (t == WEV_MENU) command (ui_ev_field (&ui, EV_CODE));
		else if (t > 0)
		{
			long code = 0, taken = 0;
			long wid = uikit_w_event (&code, &taken);
			if (code) { int id = g_rib.event (wid, code); if (id > 0) ribbon_command (id); else on_widget (wid, code); }
			if (t == WEV_KEY && ui_ev_field (&ui, EV_KIND))
			{
				int hid = ui_ev_field (&ui, EV_CODE), mods = ui_ev_field (&ui, EV_MODS);
				if (is_form () && g_fr.key (hid, mods)) ui_view_dirty (g_status);
				else if (g_grid.editing && hid == KEY_ESC) { g_grid.cancel (); ui_view_dirty (g_status); }
				else if (is_query () && g_qd.edCol >= 0 && hid == KEY_ESC) g_qd.cancel ();
				else if (is_query () && hid == 0x3E) command (M_RUNQUERY);				// (F5)
				else if ((mods & UI_MOD_CTRL) && hid == 0x16 && is_query ()) command (M_SAVETABLE);	// (Ctrl+S)
				else if (g_grid.editing && hid == KEY_TAB) { if (g_grid.commit ()) g_grid.key (KEY_TAB, 0, mods); }
				else if (hid == 0x44) command (M_NAV);						// (F11)
				else if ((mods & UI_MOD_CTRL) && hid == 0x16 && g_cur >= 0 && (g_objs[g_cur].design || is_form ())) command (M_SAVETABLE);	// (Ctrl+S)
				else if (!taken && !g_rib.key (hid, mods)) { long id = ui_menu_key (0); if (id >= 0) command (id); }
			}
		}
		if (g_homeAct >= 0) home_act ();
		outside_changes ();
		if (is_form () && g_fr.needRepaint) g_fr.repaint ();		// (the page and its widgets: before the views alone)
		ui_view_flush ();
	}
	g_grid.commit ();
	if (is_form ()) g_fr.save ();
	g_rp.reset ();
	g_db.close ();
	return 0;
}
