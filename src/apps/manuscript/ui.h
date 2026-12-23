//
// ui.h -- ce que les ecrans de Manuscrit partagent
//
#ifndef _manuscript_ui_h
#define _manuscript_ui_h

#include "claude.h"
#include "git.h"
#include "import.h"
#include "novel.h"
#include "origin.h"
#include "page.h"
#include "tools.h"
#include <functional>
#include <stdio.h>
#include <string.h>
#include <uikit.h>

using namespace ms;

#define TR(s)	((const char *) ui_tr ((long) (s)))
#define APPDIR	"/apps/manuscript.app/"
#define HOMEDIR	"HOME:/documents/manuscript"

extern struct ui_vars ui;
unsigned jet (int tj);
unsigned accent ();					// l'accent pour du texte : lisible aussi sur un theme sombre
inline long F_UI () { return (long) ui.font; }
inline long F_BOLD () { return (long) ui.font_b; }
long serif (int style = 0);				// PS_ITALIC | PS_BOLD
double now_s ();
Str fmt (const char *f, ...) __attribute__ ((format (printf, 1, 2)));
Str number (int n);					// 47 471

// des zones cliquables d'une vue dessinee a la main
struct Hot { int x, y, w, h; std::function<void ()> run; std::function<void ()> menu; };
struct Hots
{
	std::vector<Hot> v;
	int over = -1;
	void add (int x, int y, int w, int h, std::function<void ()> run, std::function<void ()> menu = nullptr) { v.push_back ({ x, y, w, h, run, menu }); }
	bool hover (int x, int y, int w, int h) const;	// la souris est sur cette zone (au dernier passage)
	long mouse (long view, long kind, long x, long y, long info);
	int mx = -1, my = -1;
};
void later (std::function<void ()> f);			// dialogues et menus : apres l'evenement, hors des fonctions des vues
int popup (long view, int x, int y, const std::vector<Str> &items);	// « - » : un trait ; un '!' en tete : grise ; -1 : abandon
void view_place (long view, int x, int y, int w, int h);
void pill (int x, int y, int w, int h, const char *label, bool on, bool hot);	// un bouton dessine

enum Screen { SC_HOME, SC_WRITE, SC_IMPORT };
enum Side { SD_NONE, SD_SCENE, SD_COPILOT };
struct App
{
	int screen = SC_HOME, side = SD_SCENE;
	bool plan = true, focus = false;
	bool cards = false;				// le plan en fiches a la place de la page
	bool reading = false;				// le mode lecture a la place de la page
	int otherSide = SD_NONE;			// le volet de droite de l'autre vue
	// le roman ouvert
	Novel novel;
	Store store;
	History hist;
	int scene = 0;
	Page page;
	double dirty = 0;				// heure du premier changement non enregistre (0 : rien)
	bool failed = false;				// le dernier enregistrement a echoue
	int base = 0, day = 0;				// mots au debut de la journee
	std::vector<Ref> touched;			// ce que le copilote vient de changer
	// le copilote
	std::vector<Ref> refs;				// joints au prochain message
	Tools tools;
	copilot::Session talk { tools };
	std::vector<Interview> interviews;		// du roman ouvert (interview.h)
	int iv = -1;					// celui en cours
	int size = 19;					// taille du texte
};
extern App g;

// main.cpp
void go_screen (int screen);
void layout_all ();
void redraw_all ();
void command (int id);
bool open_novel (const Str &dir, int scene = 0, size_t at = 0);
void close_novel ();
void create_novel (Novel &n, Str dir = "");		// un roman neuf, dans son dossier (vide : au nom du titre), puis ouvert
Str free_dir (const Str &title);			// un dossier de roman qui n'existe pas encore
void open_scene (int id, size_t at = 0, size_t len = 0);
void touch ();						// le roman a change : a enregistrer, a redessiner
void mark ();						// une etape d'annulation, avant un changement
bool save_now (int most = 0);
void undo ();
void refresh ();					// le roman a change sous l'ecran (annulation, copilote)

// write.cpp : la page et le plan
void write_init ();
void write_place (int x, int y, int w, int h, int planW);
void write_show (bool on);
void page_sync ();					// la scene ouverte -> la page
void page_dirty ();
void page_reveal ();
void page_focus ();
bool page_blink ();					// a chaque tour
void page_edit (int what);				// UTE_*
enum { PF_BOLD, PF_ITALIC, PF_STRIKE, PF_TEXT, PF_HEAD, PF_QUOTE, PF_BULLET, PF_NUMBER, PF_LESS, PF_MORE, PF_CLEAR, PF_COUNT };	// (l'ordre des commandes M_FORMAT)
void page_format (int what);
void page_font ();
void plan_dirty ();
void state_dot (int x, int y, int state, unsigned c, unsigned bg);	// vide, a moitie, plein
void draw_row (const Page &pg, const Para &p, size_t k, int x, int y, bool justify);	// une ligne d'un paragraphe, avec sa puce ou son trait
void page_metrics (Page &pg, int width);
bool ask (const char *title, const char *question, Str &s);
extern long g_pageView, g_planView;
void scene_menu (int id, long view, int x, int y);		// x, y : dans la fenetre
void scene_delete (int id);
void chapter_menu (int k, int x, int y);
void part_menu (int p, int x, int y);
void new_scene (int after);
void new_chapter (int after);
void new_part ();
void new_book ();
void book_menu (int p, int x, int y);			// p : la premiere partie du tome
Str book_label (const Novel &n, int part);		// « Tome 2 : La Breche »
Str chapter_label (const Novel &n, const Where &w);	// « Tome 2, chapitre 3, La crue »

// cards.cpp : le plan en fiches
void cards_init ();
void cards_place (int x, int y, int w, int h);
void cards_reveal ();					// la fiche de la scene ouverte
void cards_dirty ();
void cards_tick ();
void cards_new ();					// un autre roman : tout montrer, depuis le debut
bool cards_moving ();
void show_cards (bool on);				// (main.cpp)
extern long g_cardsView;

// read.cpp : le mode lecture
void read_init ();
void read_place (int x, int y, int w, int h);
void read_dirty ();
void read_again ();					// la taille du texte a change
void read_open (int scene, size_t at);			// s'ouvre, ou va la
void read_turn (int by);
void read_contents ();					// le sommaire, montre ou cache
bool read_contents_on ();
void read_line (Str &left, Str &right);			// ce qu'en dit la barre du bas
void show_read (bool on);				// (main.cpp)
extern long g_readView;

// side.cpp : la scene, le copilote
void side_init ();
void side_place (int x, int y, int w, int h);
void side_sync ();
void side_dirty ();
bool side_event (long w, long code);
bool side_key ();					// Entree dans la question
void side_tick ();
void add_ref (const Ref &r, bool ask = true);		// joint au prochain message
void ref_selection ();
void add_remark ();
void copilot_focus ();
void side_menu ();					// le menu de l'entretien, dans le volet
void talk_send (const Str &shown, const Str &prompt, const std::vector<Str> &tags);
void new_talk ();					// une nouvelle conversation
extern long g_sideView;

// asking.cpp : l'entretien
void asking_open ();					// le roman vient de s'ouvrir
void asking_pause ();
void asking_menu (int x, int y);			// x, y : dans la fenetre
Str asking_prompt (const Str &answer, const Str &message);	// ce qui part vraiment
void asking_asked (const Str &q, const std::vector<Str> &choices);
void asking_turn_end ();
int asking_rows (int y, int w, bool measure, Hots &H);
int asking_band (int y, int w, bool measure, Hots &H);
int asking_start (int y, int w, int wx, int wy, Hots &H);

// home.cpp : mes romans, l'import
void home_init ();
void home_place (int x, int y, int w, int h);
void home_reload ();
void home_show (bool on);
void import_show (bool on);
bool home_event (long w, long code);
bool start_import (const std::vector<Str> &paths, const Str &folder, const Str &clone = "");	// clone : le depot qu'on vient de copier (le roman ira dedans)
void drop_import ();					// l'import abandonne
Str novel_in (const Str &dir);				// le roman de ce dossier : lui, ou son « manuscript/ » ; vide : aucun

// repo.cpp : le depot git
void import_git ();
void git_dialog ();
void remember (const Str &dir, int scene, size_t at, int day, int base);
void recall (const Str &dir, int *scene, size_t *at, int *day, int *base);
void draw_edge (const Novel &n, int current, int x, int y, int w, int h, Hots *hots);	// la tranche

#endif
