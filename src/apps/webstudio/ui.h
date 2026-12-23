//
// ui.h -- ce que les ecrans de WebStudio partagent
//
#ifndef _webstudio_ui_h
#define _webstudio_ui_h

#include "code.h"
#include "data.h"
#include "repo.h"
#include "report.h"
#include "site.h"
#include "starter.h"
#include "sync.h"
#include "../../lib/ribbon/ribbon.h"
#include <memory>
#include <uikit.h>

using namespace ws;

#define TR(s)		((const char *) ui_tr ((long) (s)))
#define APPDIR		"/apps/webstudio.app/"
#define WEBD		"/bin/webd"
#define JET		"/apps/jet.app/main"
#define TERMINAL	"/apps/terminal.app/main"
#define BASEAPP		"/apps/base.app/main"
#define SETTINGS	"HOME:/webstudio.ini"
#define SITES_DIR	"HOME:/sites"
#define SITES_INI	"/etc/web/sites.ini"

extern struct ui_vars ui;

// ---- dessiner (draw.cpp) ---------------------------------------------------------------------------------------------------------------
unsigned jet (int tj);
unsigned accent ();					// l'accent pour du texte : lisible aussi sur un theme sombre
unsigned tone (int tj);					// TJ_DANGER, TJ_WARNING, TJ_SUCCESS pour du texte
inline long F_UI () { return (long) ui.font; }
inline long F_BOLD () { return (long) ui.font_b; }
inline long F_MONO () { return (long) ui.font_m; }
int text_w (const Str &s, int px = 13, long font = 0);
int text (const Str &s, int x, int base, unsigned c, int px = 13, long font = 0, int max = 0);	// max : coupe par « ... » ; -> sa largeur
int wrapped (const Str &s, int x, int y, int w, unsigned c, int px = 13, bool measure = false);	// -> sa hauteur
void glyph (const char *name, int x, int y, int side, unsigned c);
void box (int x, int y, int w, int h, int r, unsigned fill, unsigned edge);
void chevron (int x, int y, bool open, unsigned c);

struct Hot { int x, y, w, h; std::function<void ()> run; std::function<void ()> menu; Str tip; };
struct Hots						// des zones cliquables d'une vue dessinee a la main
{
	std::vector<Hot> v;
	int over = -1, mx = -1, my = -1;
	void clear () { v.clear (); }
	void add (int x, int y, int w, int h, std::function<void ()> run, std::function<void ()> menu = nullptr, const Str &tip = "") { v.push_back ({ x, y, w, h, run, menu, tip }); }
	bool hover (int x, int y, int w, int h) const { return mx >= x && mx < x + w && my >= y && my < y + h; }
	void mouse (long view, long kind, long x, long y, long info);
	int button (int x, int y, const Str &label, std::function<void ()> run, int kind = 0, const char *glyph = 0, bool off = false);	// kind 1 : le principal, 2 : sans cadre ; -> sa largeur
	int link (int x, int base, const Str &label, std::function<void ()> run, int px = 13);
};
struct Scroll						// une barre de defilement, en pixels ou en lignes
{
	int pos = 0, total = 0, page = 1;
	int x = 0, y = 0, w = 10, h = 0;
	bool drag = false;
	int grab = 0;
	void set (int total_, int page_) { total = total_; page = std::max (page_, 1); clamp (); }
	void clamp () { pos = std::max (0, std::min (pos, total - page)); }
	bool shown () const { return total > page; }
	void paint (int x, int y, int w, int h, bool across = false);
	bool mouse (long kind, int mx, int my, int buttons, bool across = false);	// vrai : pour elle
	void show (int a, int len) { if (a < pos) pos = a; else if (a + len > pos + page) pos = a + len - page; clamp (); }
};
void later (std::function<void ()> f);			// dialogues et menus : apres l'evenement, hors des fonctions des vues
int popup (long view, int x, int y, const Strs &items);	// « - » : un trait ; un '!' en tete : grise ; -1 : abandon
void view_place (long view, int x, int y, int w, int h);
void put_on (long widget, long view, int x, int y, int w, int h);	// un widget, a cet endroit de la vue
void view_xy (long view, int *x, int *y);		// ou elle a ete posee
void tell (const Str &title, const Str &message);
bool sure (const Str &title, const Str &question);
bool ask (const Str &title, const Str &question, Str &s);
struct Field { Str label, value, hint; int kind = 0; Str items; bool on = false; long w = 0; };	// kind 0 texte, 1 mot de passe, 2 case, 3 liste (items « a|b », value : le rang), 4 un texte d'explication
bool form (const Str &title, std::vector<Field> &f, const Str &ok, int width = 520, int *second = 0, const Str &other = "");	// other : un deuxieme bouton ; *second : 1 s'il a ete pris

// ---- l'app --------------------------------------------------------------------------------------------------------------------------------
enum { SC_HOME, SC_SITE };
enum { SP_SITE, SP_FILES, SP_DATA, SP_REPORT };
enum { DK_CODE, DK_IMAGE, DK_DIFF, DK_REMOTE, DK_SOURCE };	// un fichier, une image, des differences, « Distant », « Code source »
struct Doc
{
	int kind = DK_CODE;
	Str rel, title;
	Code code;
	int top = 0, left = 0;				// ce que l'on en voit
	long long time = 0, size = 0;			// du fichier, tel qu'il a ete lu
	bool gone = false;				// efface ailleurs
	std::vector<Problem> problems;
	int checked = -1;				// la version verifiee
	double typed = 0;
	long image = 0;
	int iw = 0, ih = 0;
};
struct App
{
	int screen = SC_HOME, space = SP_FILES;
	Site site;
	Str name;
	std::vector<std::unique_ptr<Doc> > docs;
	int cur = -1;
	bool pane = true, bottom = true, numbers = true;
	int bottomTab = 0, bottomH = 190;
	int size = 14;					// la taille du code
	Doc *doc () { return cur >= 0 && cur < (int) docs.size () ? docs[(size_t) cur].get () : 0; }
	Doc *code () { Doc *d = doc (); return screen == SC_SITE && space == SP_FILES && d && d->kind == DK_CODE ? d : 0; }
};
extern App g;
extern rb::Ribbon g_rib;

// main.cpp
enum { M_NEWSITE = 1, M_OPENDIR, M_SERVERSITE, M_NEWFILE, M_NEWDIR, M_RENAME, M_DELETE, M_SAVE, M_SAVEALL, M_CLOSETAB, M_CLOSESITE, M_QUIT, M_ADDFILES, M_NEWPAGE, M_NEWCSS, M_NEWJS, M_TEMPLATES, M_REVEAL,
	M_UNDO = 30, M_REDO, M_CUT, M_COPY, M_PASTE, M_ALL, M_FIND, M_REPLACE, M_FINDSITE, M_GOTO, M_GOFILE, M_COMMENT, M_FORMAT, M_NEXTTAB, M_PREVTAB, M_BIGGER, M_SMALLER,
	M_PANE = 60, M_BOTTOM, M_NUMBERS, M_LOG, M_HITS, M_PROBLEMS, M_SPSITE, M_SPFILES, M_SPDATA, M_SPREPORT,
	M_VIEW = 80, M_START, M_STOP, M_RESTART, M_PUBLISH, M_TERMINAL, M_PALETTE, M_VIEWHOME,
	M_REMOTE = 100, M_REMOTESET, M_REMOTETEST, M_PUBLICSITE, M_COMPARE, M_PULLFILES, M_LOCALWEB,
	M_SOURCE = 120, M_BRANCH, M_NEWBRANCH, M_HISTORY, M_COMMIT, M_REVERT, M_PUSH, M_PULL, M_SOURCEREAD,
	M_DATA = 140, M_STRUCT, M_ADDROW, M_DROPROW, M_SORT, M_FILTER, M_NEWQUERY, M_CSVIN, M_CSVOUT, M_INBASE, M_NEWDB, M_NEWTABLE, M_ADDCOL,
	M_RUNQUERY = 160, M_SAVEQUERY, M_TOPAGE, M_REPORT, M_REPORTWEB, M_RPRINT, M_RCSV, M_RGO, M_RERR, M_RWARN, M_RNOTE, M_HELP, M_ABOUT };
void command (int id);
void go_space (int space);
void layout_all ();
void redraw_all ();
void status (const Str &s);				// un message dans la barre d'etat
bool open_site (const Str &dir);
bool close_site ();					// faux : l'utilisateur a renonce
void site_changed ();					// des fichiers ont change : relire
Strs recent_sites ();
void ribbon_state ();
extern long g_pane, g_tabs, g_edit, g_panel, g_home, g_siteView, g_dataView, g_reportView, g_remoteView, g_sourceView;

// home.cpp : l'accueil
void home_init ();
void home_show (bool on);
void home_place (int x, int y, int w, int h);
void home_go (int page);				// 0 debut, 1 nouveau site, 2 depuis un serveur
bool home_event (long w, long code);
void home_tick ();
bool new_site (const Str &name, const Str &starter, const Str &palette, bool git, bool database);
void palette_dialog ();

// server.cpp : webd --dev, Jet, le serveur web de ce PC
struct Request { Str time, method, path, note; int code = 0, ms = 0; long long bytes = 0; };
extern std::vector<Request> g_requests;
int srv_port ();					// 0 : pas (encore) la
bool srv_on ();
bool srv_start ();
void srv_stop ();
void srv_reload ();
void srv_poll ();
bool srv_wait ();					// lance au besoin, et attend son port
Str srv_url (const Str &rel = "");
void view_in_jet (bool home = false);
void open_url (const Str &url);
struct Served { Str name, root; Strs binds; bool on = true; };
std::vector<Served> served_sites ();			// /etc/web/sites.ini
void serve_dialog ();					// ce site, sur le serveur web de ce PC

// pane.cpp : le volet
void pane_init ();
void pane_dirty ();
void pane_reveal (const Str &rel);
void pane_reset ();
Str pane_file ();					// le fichier ou le dossier choisi ; vide : aucun
Str pane_dir ();					// ou creer

// docs.cpp : les fichiers ouverts
Doc *open_file (const Str &rel, int line = -1, int col = 0, int len = 0);
Doc *open_page (int kind, const Str &title);		// « Distant », « Code source »
void show_doc (int i);
bool save_doc (Doc *d);
bool save_all ();
bool close_doc (int i);					// faux : renonce
bool close_docs ();
void docs_tick ();
void docs_look ();					// des fichiers changes par un autre programme ?
void check_doc (Doc *d);
void create_file (const Str &rel, bool folder = false);
void ask_file (const Str &proposed, bool folder);
void rename_file (const Str &rel);
void delete_file (const Str &rel);
void move_docs (const Str &from, const Str &to);
void add_files (const Strs &paths, const Str &dir);
void fix_problem (Doc *d, const Problem &p);
Str rule_text (const Problem &p);
void open_diff (const Str &title, const Str &diff);
void tabs_init ();
void tabs_dirty ();
int dirty_count ();

// editor.cpp : le code
struct CodeView
{
	long view = 0;
	Code *code = 0;
	Doc *doc = 0;					// ses problemes, son nom ; 0 : une requete
	int *top = 0, *left = 0;
	bool diff = false;				// lecture seule, une couleur par ligne
	std::function<void ()> changed;
	std::function<bool (long, long)> key;		// avant l'editeur : vrai : prise
	Scroll v, h;
	int W = 0, H = 0;
	double cw = 8;
	int rh = 20, gutter = 40;
	bool drag = false, on = true;
	double blink = 0;
	// la completion
	Offer offer;
	bool open = false;
	int pick = 0, first = 0;
	void init ();
	void attach (Code *c, Doc *d, int *top, int *left);
	void paint (int w, int h);
	long mouse (long kind, long x, long y, long info);
	long press (long hid, long ch, long mods);
	long wheel (long n);
	void reveal (bool middle = false);
	void dirty () { ui_view_dirty (view); }
	void suggest (bool asked);
	void accept ();
	void edited (bool typed = false);
	void edit (int what);				// UTE_*
	void tick ();
	Pos at_point (int x, int y);
private:
	void metrics ();
	void paint_line (int line, int y);
	void paint_offer ();
	int m_caretX = 0, m_caretY = 0, m_ox = 0, m_oy = 0, m_ow = 0, m_oh = 0, m_tip = -1;
};
extern CodeView g_code, g_sql;
void editor_init ();
void editor_place (int x, int y, int w, int h);
void editor_show (bool on);
void find_show (bool on, bool replace = false);
bool find_shown ();
bool editor_event (long w, long code);
bool editor_key (int hid, int mods);
void find_next (bool back);
void go_line ();
void go_file ();					// Ctrl+P
void code_menu (int x, int y);
unsigned code_color (int tk);

// panel.cpp : le journal, la recherche, les problemes
void panel_init ();
void panel_place (int x, int y, int w, int h);
void panel_show (bool on);
void panel_tab (int tab);
void panel_log ();					// une requete de plus
void panel_problems ();
bool panel_event (long w, long code);
void find_in_site ();
void missing_file (const Str &path);			// un 404 : le creer ?

// siteview.cpp, remote.cpp, source.cpp, dataview.cpp, reportview.cpp
extern int g_sitePage;					// 0 vue d'ensemble, 1 journal, 2 ce PC, 3 publication
void site_init ();
void site_dirty ();
extern Sync g_sync;
extern Job g_remoteJob;
void remote_init ();
void remote_open ();					// le site vient d'etre ouvert
void remote_dialog ();
void remote_test ();
void remote_compare (bool then = false);		// then : montre l'onglet
void remote_publish ();
void remote_tick ();
void remote_dirty ();
void server_site_dialog ();				// un site depuis un serveur
void remote_closed ();
extern Repo g_repo;
void source_init ();
void source_read ();
void source_tick ();
void source_dirty ();
void source_command (int id);
void source_closed ();
bool source_event (long w, long code);
void source_place (int x, int y, int w, int h);
void source_show (bool on);
Str branch_text ();					// pour la barre d'etat
void data_init ();
void data_open ();					// les bases du site
void data_place (int x, int y, int w, int h);
void data_show (bool on);
void data_command (int id);
bool data_event (long w, long code);
void data_tick ();
void data_closed ();
int data_kind ();					// 0 rien, 1 une table, 2 sa structure, 3 une requete
struct DataRow { int kind; Str base, name; long long rows; int depth; bool on; };	// kind 0 une base, 1 une table, 2 une vue, 3 un titre, 4 une requete
std::vector<DataRow> data_rows ();
void data_pick (const DataRow &r);
void data_menu (const DataRow &r, int x, int y);
bool data_make (const Str &path);			// une base neuve
void report_init ();
void report_open ();
void report_run (const Str &url = "");
void report_command (int id);
void report_tick ();
void report_dirty ();
void report_closed ();
std::vector<Report> &report_list ();
int report_current ();
void report_pick (int i);
void report_menu (int i, int x, int y);
extern int g_reportCat;					// CAT_* ; -1 : toutes

#endif
