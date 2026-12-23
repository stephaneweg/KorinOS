//
// markup.h -- lire une page : ses balises, leurs attributs, ce qui n'est pas ferme, ce qui manque. Sans UIKit.
//
#ifndef _webstudio_markup_h
#define _webstudio_markup_h

#include "base.h"

namespace ws {

struct Attr { Str name, value; size_t at = 0, vat = 0, vlen = 0; bool has = false; };	// at : le nom ; vat, vlen : la valeur, sans ses guillemets
struct Tag
{
	Str name;					// minuscules (telle quelle dans un svg : « viewBox » n'est qu'un attribut)
	size_t at = 0, end = 0;				// de « < » a apres « > »
	bool shut = false, self = false;		// </a> ; <a/>
	std::vector<Attr> attrs;
	Str text;					// script, style, title, textarea : ce qu'il y a dedans
	size_t textAt = 0;
	const Attr *get (const char *name) const;
	Str val (const char *name) const { const Attr *a = get (name); return a ? a->value : Str (); }
};
void parse_tags (const Str &html, std::vector<Tag> &out);
bool is_void (const Str &tag);				// br, img, input...
Strs open_tags (const Str &html, size_t upto);		// ce qui est ouvert a cet endroit, de l'exterieur a l'interieur
Str text_only (const Str &html, size_t a, size_t b);	// le texte, sans les balises, blancs ramenes a un
Str entities (const Str &s);				// &amp; &eacute; &#233; -> le texte
void line_col (const Str &s, size_t at, int *line, int *col);
struct Lines						// la meme chose, pour beaucoup de places du meme texte
{
	std::vector<size_t> starts;
	Lines (const Str &s);
	void find (size_t at, int *line, int *col) const;
};

} // namespace ws

#endif
