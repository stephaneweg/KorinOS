//
// starter.h -- un site neuf : les modeles installes (paquet webstudio-templates), leurs palettes, et les trois de base.
//
#ifndef _webstudio_starter_h
#define _webstudio_starter_h

#include "base.h"

namespace ws {

struct Palette { Str id, name; std::vector<unsigned> colors; };
struct Starter { Str id, name, about, dir, picture; int order = 1000; std::vector<Palette> palettes; };	// dir vide : un modele de base ; picture : son image
std::vector<Starter> starters (const Str &installed);		// ceux de base d'abord
bool make_site (const Starter &t, int palette, const Str &dir, bool database);	// dir : un dossier neuf
bool put_palette (const Starter &t, int palette, const Str &dir);	// css/palette.css
bool palette_of (const Str &dir, Str &starter, Str &palette);	// d'ou vient css/palette.css de ce site
Str new_file_text (const Str &rel);				// ce qu'un fichier neuf contient
Str free_name (const Str &parent, const Str &wanted);		// « mon-site », puis « mon-site-2 »
Str site_name (const Str &typed);				// « Mon Café » -> « mon-cafe »

} // namespace ws

#endif
