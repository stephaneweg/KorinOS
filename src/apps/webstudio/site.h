//
// site.h -- le site ouvert : ses fichiers, ses classes et ses identifiants, ou mene un lien ; les problemes d'un fichier et
// ce qu'on en dit ; ce que l'on peut ecrire a l'endroit du curseur. Sans UIKit.
//
#ifndef _webstudio_site_h
#define _webstudio_site_h

#include "lex.h"
#include "markup.h"
#include <map>

namespace ws {

struct Spot { Str rel; int line = 0; };
struct Known { long long size = 0, time = 0; int w = 0, h = 0; Strs classes, ids; std::map<Str, Spot> defs; };	// defs : « .classe », « #id » d'une feuille de style
class Site
{
public:
	Str root;
	std::vector<Entry> files;
	bool open () const { return !root.empty (); }
	bool scan ();					// relit ce qui a change ; vrai : la liste des fichiers a change
	const Entry *file (const Str &rel) const;
	const Known *known (const Str &rel) const { auto k = m_known.find (rel); return k == m_known.end () ? 0 : &k->second; }
	Strs classes () const, ids () const;
	bool style_of (const Str &sel, Spot &out) const;	// « .carte » -> sa regle
	Str path (const Str &rel) const { return join (root, rel); }
	Str rel (const Str &path) const;
	long long total () const;
	int count () const;
private:
	std::map<Str, Known> m_known;
	std::map<Str, size_t> m_index;
	void learn (const Entry &e, Known &k);
};

// ou mene un lien ecrit dans un fichier du site
enum { LK_EMPTY, LK_OUT, LK_OTHER, LK_ANCHOR, LK_FILE };	// ailleurs ; mailto:, tel:, data:... ; une ancre de cette page ; un fichier du site
struct Link { int kind = LK_EMPTY; Str rel, anchor; };
Link follow (const Str &from, const Str &href);
Str target_of (const Site &s, const Link &l);			// le fichier servi (index.html d'un dossier) ; vide : aucun
Str link_to (const Str &from, const Str &rel);			// ce que l'on ecrit dans « from » pour y aller

// ---- les problemes (check.cpp) ----------------------------------------------------------------------------------------------------
enum { CAT_LINKS, CAT_HTML, CAT_ACCESS, CAT_SEARCH, CAT_SPEED, CAT_SAFETY, CAT_COUNT };
enum { LV_ERROR, LV_WARN, LV_NOTE };
enum { FX_NONE, FX_CREATE, FX_ALT, FX_CLOSE, FX_LANG, FX_VIEWPORT, FX_DROP, FX_NOOPENER };
struct Rule { const char *id; int cat, level, fix; const char *text, *why, *how; };	// text : au plus deux %s
extern const Rule RULES[];
extern const int RULE_COUNT;
int rule (const char *id);
struct Problem { int rule = 0, line = 0, col = 0, len = 0; Str a, b; };		// b : aussi ce que la correction utilise
void check_file (const Site &s, const Str &rel, const Str &text, std::vector<Problem> &out, bool page = false);	// page : aussi ce que seul un rapport dit
const char *cat_name (int cat);

// ---- la completion (complete.cpp) -------------------------------------------------------------------------------------------------
enum { IT_TAG, IT_ATTR, IT_VALUE, IT_PROP, IT_WORD, IT_FUNC, IT_CLASS, IT_ID, IT_FILE, IT_IMAGE, IT_DIR, IT_COLOR, IT_SNIP };
struct Item { Str text, insert, info; int kind = IT_WORD, back = 0; unsigned color = 0; Str rel; bool again = false; };	// back : le curseur recule ; rel : l'image ; again : la suite s'ouvre toute seule
struct Offer { size_t from = 0; Str typed; std::vector<Item> items; };		// ce qui est tape depuis « from » est remplace
bool offer (const Site &s, const Str &rel, Lang lang, const Str &text, size_t caret, bool asked, Offer &out);	// asked : Ctrl+Espace
bool css_color (const Str &word, unsigned *c);					// #abc, rgb(...), un nom

} // namespace ws

#endif
