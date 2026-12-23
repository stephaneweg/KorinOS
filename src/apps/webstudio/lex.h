//
// lex.h -- les couleurs du code, ligne par ligne : HTML (avec le CSS et le JavaScript qu'il contient), CSS, JavaScript,
// JSON, SQL, Markdown. Une ligne se lit d'apres l'etat laisse par la precedente ; rien d'autre n'est garde.
//
#ifndef _webstudio_lex_h
#define _webstudio_lex_h

#include "base.h"

namespace ws {

enum Lang { L_TEXT, L_HTML, L_CSS, L_JS, L_JSON, L_SQL, L_MD, L_INI };
enum Tk { T_TEXT, T_TAG, T_ATTR, T_STRING, T_COMMENT, T_PUNCT, T_ENTITY, T_KEYWORD, T_NUMBER, T_PROP, T_SELECTOR, T_FUNC, T_META, T_HEAD, T_COUNT };
struct Tok { int at, len; int k; };

Lang lang_of (const Str &path);
const char *lang_name (Lang l);
int lex_line (Lang l, int state, const Str &s, std::vector<Tok> &out);		// -> l'etat pour la ligne suivante
Lang lang_in (Lang l, int state, const Str &line, int col);			// ce que l'on ecrit a cet endroit : le CSS d'un <style>...
bool js_word (const Str &w);
extern const char *const JS_WORDS, *const SQL_WORDS;				// separes par des espaces
bool in_words (const char *list, const Str &w);					// au signe pres

} // namespace ws

#endif
