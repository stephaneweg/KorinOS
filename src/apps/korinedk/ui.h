//
// ui.h -- Korin EDK : ce que les pages de l'interface partagent (docs/etude/KORINEDK.md). Une page est une série de
// widgets de la fenêtre, montrés et cachés ensemble ; ses listes sont virtuelles : la page garde ses lignes, une copie
// prise au moteur une fois par seconde.
//
#pragma once
#include "core.h"
#include <uikit.h>

#define TR(s) ((const char *) ui_tr ((long) (s)))

extern struct ui_vars ui;
extern edk::Engine g_engine;

unsigned jet (int tj);
std::string fmt (const char *f, ...) __attribute__ ((format (printf, 1, 2)));
std::string sizeOf (double bytes);			// « 12,3 Mo »
std::string speedOf (double bytes);			// « 12,3 Ko/s », vide à zéro
std::string comma (double v, int digits);		// « 0,25 »
std::string percentOf (double part);			// « 38,3 % »
std::string timeOf (double seconds);			// « 2 h 05 »
std::string whenOf (edk::u64 epoch);			// « 26/12 20:14 », « jamais »
std::string countOf (edk::u64 n);			// « 12 345 »
const char *prioName (int prio, bool aut = false);
const char *ratingName (int rating);
std::string clean (const std::string &s);		// (sans tabulation ni retour : une cellule)
void say (const std::string &s);			// une ligne dans la barre d'état
bool confirm (const char *title, const std::string &text);
bool ask (const char *title, const char *question, std::string &value);
void copyText (const std::string &s);
int segmentsWidth (long w);				// la largeur naturelle d'un contrôle segmenté
void dialogTitle (const char *title);
// un menu contextuel au dernier clic ; "-" : un trait, un libellé qui commence par \1 est grisé -> rang (-1)
int popup (const std::vector<std::string> &items, int width = 260);

struct Key						// ce par quoi une ligne se trie
{
	double n = 0;
	std::string s;
	Key (double v) : n (v) {}
	Key (const std::string &v) : s (v) { for (char &c : s) c = (char) tolower ((unsigned char) c); }
	bool operator< (const Key &o) const { return n != o.n ? n < o.n : s < o.s; }
};

struct Column { const char *title; int width; bool right = false; };
struct List
{
	long w = 0;
	int rows = 0;
	std::function<std::string (int row, int col)> text;
	std::function<bool (int row, int col, int x, int y, int w, int h, bool selected)> cell;	// vrai : dessinée
	std::function<edk::u64 (int row)> id;		// ce qui désigne une ligne d'une copie à l'autre
	edk::u64 selected = 0;
	int columns = 0;

	void create (const std::vector<Column> &cols, int flags = 0);
	void update (int n);				// n lignes, la même choisie qu'avant
	int row () { long r = ui_w_get_value (w); return r >= 0 && r < rows ? (int) r : -1; }
	void picked () { int r = row (); selected = r >= 0 && id ? id (r) : 0; }
	int sorted (bool &desc);			// -1 : par l'ordre du moteur
};
template <class T, class F> void sortRows (List &l, std::vector<T> &v, F key)	// key (ligne, colonne) -> Key
{
	bool desc;
	int c = l.sorted (desc);
	if (c < 0) return;
	std::stable_sort (v.begin (), v.end (), [&] (const T &a, const T &b) { return desc ? key (b, c) < key (a, c) : key (a, c) < key (b, c); });
}

struct Page
{
	int x = 0, y = 0, w = 0, h = 0;
	bool active = false;
	std::map<long, bool> shown;			// ses widgets, et s'ils se montrent quand elle est devant
	virtual ~Page () {}
	virtual void build () = 0;
	virtual void layout () = 0;
	virtual void refresh () = 0;			// une fois par seconde, et quand elle vient devant
	virtual void event (long widget, long code) = 0;
	virtual void command (int) {}
	virtual void tick () {}				// à chaque tour de boucle
	virtual bool drop (const std::string &) { return false; }
	virtual void leave () {}

	long add (long widget) { shown[widget] = true; ui_w_show (widget, 0); return widget; }
	void vis (long widget, bool on) { shown[widget] = on; ui_w_show (widget, active && on); }
	void show (bool on)
	{
		if (!on && active) leave ();
		active = on;
		for (auto &s : shown) ui_w_show (s.first, on && s.second);
	}
};

enum { P_NETWORK, P_SEARCH, P_TRANSFER, P_SHARED, P_MESSAGES, P_STATS, P_PLAYER, P_COUNT };
Page *makeNetwork (), *makeSearch (), *makeTransfer (), *makeShared (), *makeMessages (), *makeStats (), *makePlayer ();
extern Page *g_pages[P_COUNT];
void showPage (int p);

// ce qu'une page demande à une autre
void playFile (const std::string &path, const std::string &name);	// le lecteur (aperçu d'un fichier en cours aussi)
bool playable (const std::string &name);
void openChat (edk::u64 peer);
void startSearch (const edk::SearchParams &p);
bool preferences (int section = 0);			// vrai : enregistrées
bool firstRun (const std::string &dir);			// le premier départ : pseudo, dossier, listes
bool openInput (const std::string &what);		// un lien ed2k, un server.met, un nodes.dat… donné à l'app
int chooseCategory ();					// -> 0…, -1 : abandon

// une barre de parties, comme celles d'aMule : reçu, disponible (selon le nombre de sources), introuvable, en cours
void partsBar (const edk::FileRow &f, int x, int y, int w, int h);
void haveBar (const edk::Bits &have, int x, int y, int w, int h, bool selected = false);

// les entrées de la barre de menus
enum
{
	C_CONNECT = 1, C_DISCONNECT, C_LINK, C_MET, C_PREFS, C_OPEN_INCOMING, C_RESCAN,
	C_NETWORK = 20, C_SEARCH, C_TRANSFER, C_SHARED, C_MESSAGES, C_STATS, C_PLAYER,
	C_PAUSE = 40, C_RESUME, C_STOP, C_DROP, C_PRIO, C_OPEN, C_PREVIEW, C_DETAILS, C_RENAME, C_SOURCES, C_CAT, C_COPY, C_CLEAR, C_COMMENTS, C_NOTES
};
