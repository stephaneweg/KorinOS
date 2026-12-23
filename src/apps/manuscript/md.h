//
// md.h -- une ligne de Markdown <-> un paragraphe mis en forme. Sans UIKit (banc : tools/manuscript/check.sh).
//
// Au debut : « #### » intertitre, « > » citation, « - » puce, « 1. » numero (quatre espaces par niveau), « *** » un trait.
// Dans le texte : *italique*, **gras**, ~~barre~~ ; « \ » devant un signe le garde tel quel. Le reste est du texte.
//
#ifndef _manuscript_md_h
#define _manuscript_md_h

#include "novel.h"

namespace ms {

enum { PS_ITALIC = 1, PS_BOLD = 2, PS_STRIKE = 4, PS_HEAD = 8 };	// PS_HEAD : dans un intertitre (la page seulement)
enum BlockKind { BK_TEXT, BK_HEAD, BK_QUOTE, BK_BULLET, BK_NUMBER, BK_RULE };
enum { HEAD_LEVEL = 4, MAX_DEPTH = 5 };				// un intertitre neuf : ####, sous les titres de scene
inline bool is_list (int kind) { return kind == BK_BULLET || kind == BK_NUMBER; }

struct Shape
{
	int kind = BK_TEXT, depth = 0;		// BK_QUOTE : combien de « > »
	int indent = 0;				// listes : les espaces devant
	int num = 0;				// BK_NUMBER : son numero ; BK_HEAD : combien de #
	Str s, st;				// le texte sans les marques ; un octet de style par octet
	std::vector<int> a, b;			// chaque octet du texte dans la source : [a, b[
	int start = 0;				// ou commence le texte dans la source
};
void parse_line (const Str &src, Shape &l);
Str write_line (int kind, int depth, int num, const Str &s, const Str &st);
void even_spaces (const Str &s, Str &st);	// une espace n'a que le style de ses deux voisins (« ** mot** » ne serait pas du gras)
Str plain_text (const Str &md);			// le texte seul, un paragraphe par ligne
Str bare (const Str &quote);			// un passage cite, sans ses signes
bool find_bare (const Str &md, const Str &quote, size_t *at, size_t *len);	// ou il est, meme si sa mise en forme a change

} // namespace ms

#endif
