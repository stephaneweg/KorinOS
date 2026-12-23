//
// lex.cpp -- les couleurs du code (lex.h)
//
#include "lex.h"
#include <string.h>
#include <strings.h>

namespace ws {

const char *const JS_WORDS = "async await break case catch class const continue debugger default delete do else enum export extends false finally for from function get if implements import in instanceof interface let new null of private protected public readonly return set static super switch this throw true try type typeof undefined var void while with yield";
const char *const SQL_WORDS = "abort add all alter and as asc autoincrement before begin between by cascade case check collate column commit constraint create cross current_date current_time current_timestamp database default delete desc distinct drop each else end escape except exists explain foreign from full glob group having if ignore in index inner insert instead intersect into is isnull join key left like limit natural not notnull null of offset on or order outer plan pragma primary query references reindex rename replace restrict returning right rollback row savepoint select set table temp then to transaction trigger union unique update using vacuum values view virtual when where with without integer text real blob numeric";

bool in_words (const char *list, const Str &w)
{
	size_t n = w.size ();
	if (!n) return false;
	for (const char *p = list; *p; )
	{
		const char *q = p + strcspn (p, " ");
		if ((size_t) (q - p) == n && !memcmp (p, w.data (), n)) return true;
		p = *q ? q + 1 : q;
	}
	return false;
}
bool js_word (const Str &w) { return in_words (JS_WORDS, w); }

Lang lang_of (const Str &path)
{
	Str e = ext_of (path);
	auto is = [&] (const char *l) { return in_words (l, e); };
	if (is ("html htm xhtml php inc cshtml razor xml svg rss atom")) return L_HTML;
	if (e == "css") return L_CSS;
	if (is ("js mjs cjs ts jsx tsx cs")) return L_JS;
	if (is ("json jsonc map webmanifest")) return L_JSON;
	if (e == "sql") return L_SQL;
	if (e == "md") return L_MD;
	if (is ("ini toml yml yaml htaccess") || base_name (path) == "robots.txt") return L_INI;
	return L_TEXT;
}
const char *lang_name (Lang l)
{
	static const char *const N[] = { "Texte", "HTML", "CSS", "JavaScript", "JSON", "SQL", "Markdown", "Texte" };
	return N[l];
}

typedef std::vector<Tok> Toks;
static void put (Toks &o, int a, int b, int k)
{
	if (b <= a) return;
	if (!o.empty () && o.back ().k == k && o.back ().at + o.back ().len == a && k != T_PUNCT) { o.back ().len += b - a; return; }
	o.push_back ({ a, b - a, k });
}
static bool alpha (char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '$' || (unsigned char) c >= 0x80; }
static bool digit (char c) { return c >= '0' && c <= '9'; }

// ---- JavaScript, JSON ------------------------------------------------------------------------------------------------------------
enum { J_CODE, J_COMMENT, J_TEMPLATE };
static int lex_js (int st, const Str &s, int i, int n, Toks &o, bool json)
{
	bool value = true;						// ce qui vient peut etre une valeur : « / » ouvre une expression rationnelle
	while (i < n)
	{
		int a = i;
		if (st == J_COMMENT)
		{
			size_t e = s.find ("*/", (size_t) i);
			if (e == Str::npos || (int) e >= n) { put (o, i, n, T_COMMENT); return st; }
			i = (int) e + 2;
			put (o, a, i, T_COMMENT);
			st = J_CODE;
			continue;
		}
		if (st == J_TEMPLATE)
		{
			while (i < n && s[i] != '`') i += s[i] == '\\' ? 2 : 1;
			if (i >= n) { put (o, a, n, T_STRING); return st; }
			put (o, a, ++i, T_STRING);
			st = J_CODE;
			value = false;
			continue;
		}
		char c = s[i], d = i + 1 < n ? s[i + 1] : 0;
		if (c == '/' && d == '/') { put (o, i, n, T_COMMENT); return J_CODE; }
		if (c == '/' && d == '*') { i += 2; put (o, a, i, T_COMMENT); st = J_COMMENT; continue; }
		if (c == '`') { put (o, a, ++i, T_STRING); st = J_TEMPLATE; continue; }
		if (c == '"' || c == '\'')
		{
			for (i++; i < n && s[i] != c; ) i += s[i] == '\\' ? 2 : 1;
			i = i < n ? i + 1 : n;
			int k = i;
			while (json && k < n && blank (s[k])) k++;
			put (o, a, i, json && k < n && s[k] == ':' ? T_PROP : T_STRING);
			value = false;
			continue;
		}
		if (c == '/' && value && !json)
		{
			bool in = false, end = false;
			for (i++; i < n; i++)
			{
				if (s[i] == '\\') i++;
				else if (s[i] == '[') in = true;
				else if (s[i] == ']') in = false;
				else if (s[i] == '/' && !in) { end = true; break; }
			}
			if (end) { for (i++; i < n && alpha (s[i]); ) i++; put (o, a, i, T_ENTITY); value = false; continue; }
			i = a;
		}
		if (digit (c) || (c == '.' && digit (d)))
		{
			while (i < n && (alpha (s[i]) || digit (s[i]) || s[i] == '.')) i++;
			put (o, a, i, T_NUMBER);
			value = false;
			continue;
		}
		if (alpha (c))
		{
			while (i < n && (alpha (s[i]) || digit (s[i]))) i++;
			Str w = s.substr ((size_t) a, (size_t) (i - a));
			int k = i;
			while (k < n && s[k] == ' ') k++;
			bool dot = a > 0 && s[a - 1] == '.';
			if (!dot && (json ? w == "true" || w == "false" || w == "null" : js_word (w))) { put (o, a, i, T_KEYWORD); value = w != "this" && w != "super" && w != "true" && w != "false" && w != "null"; }
			else { put (o, a, i, k < n && s[k] == '(' ? T_FUNC : T_TEXT); value = false; }
			continue;
		}
		i++;
		if (blank (c)) { put (o, a, i, T_TEXT); continue; }
		put (o, a, i, T_PUNCT);
		value = c != ')' && c != ']' && c != '}';
	}
	return st;
}

// ---- CSS -------------------------------------------------------------------------------------------------------------------------
// l'etat : bit 0, un commentaire ; bit 1, la valeur d'une propriete continue ; au-dela, la profondeur d'accolades
static int css_nums (const Str &s, int i, int n) { while (i < n && (digit (s[i]) || s[i] == '.')) i++; while (i < n && (alpha (s[i]) || s[i] == '%')) i++; return i; }
static int lex_css (int st, const Str &s, int i, int n, Toks &o)
{
	int depth = st >> 2;
	bool com = st & 1, value = st & 2;
	while (i < n)
	{
		int a = i;
		if (com)
		{
			size_t e = s.find ("*/", (size_t) i);
			if (e == Str::npos || (int) e >= n) { put (o, i, n, T_COMMENT); break; }
			i = (int) e + 2;
			put (o, a, i, T_COMMENT);
			com = false;
			continue;
		}
		char c = s[i], d = i + 1 < n ? s[i + 1] : 0;
		if (c == '/' && d == '*') { i += 2; put (o, a, i, T_COMMENT); com = true; continue; }
		if (c == '"' || c == '\'')
		{
			for (i++; i < n && s[i] != c; ) i += s[i] == '\\' ? 2 : 1;
			i = i < n ? i + 1 : n;
			put (o, a, i, T_STRING);
			continue;
		}
		if (blank (c)) { put (o, a, ++i, T_TEXT); continue; }
		if (c == '{') { depth++; value = false; put (o, a, ++i, T_PUNCT); continue; }
		if (c == '}') { if (depth) depth--; value = false; put (o, a, ++i, T_PUNCT); continue; }
		if (c == ';') { value = false; put (o, a, ++i, T_PUNCT); continue; }
		if (c == '@') { for (i++; i < n && ident_char ((unsigned char) s[i]); ) i++; put (o, a, i, T_KEYWORD); value = false;
			// (la condition, jusqu'a l'accolade : comme une valeur)
			for (int k = i; k < n; k++) if (s[k] == '{' || s[k] == ';') { Toks t; int e = lex_css (2, s, i, k, t); (void) e; o.insert (o.end (), t.begin (), t.end ()); i = k; break; }
			continue; }
		if (value)
		{
			if (c == '#') { for (i++; i < n && ident_char ((unsigned char) s[i]); ) i++; put (o, a, i, T_NUMBER); continue; }
			if (digit (c) || ((c == '.' || c == '-' || c == '+') && (digit (d) || d == '.'))) { i = css_nums (s, i + 1, n); put (o, a, i, T_NUMBER); continue; }
			if (c == '!' ) { for (i++; i < n && (blank (s[i]) || ident_char ((unsigned char) s[i])); ) i++; put (o, a, i, T_KEYWORD); continue; }
			if (ident_char ((unsigned char) c))
			{
				while (i < n && ident_char ((unsigned char) s[i])) i++;
				bool f = i < n && s[i] == '(';
				if (f && s.compare ((size_t) a, 4, "url(") == 0 && i + 1 < n && s[i + 1] != '"' && s[i + 1] != '\'')
				{
					put (o, a, i, T_FUNC); put (o, i, i + 1, T_PUNCT); i++;
					int b = i;
					while (i < n && s[i] != ')') i++;
					put (o, b, i, T_STRING);
					continue;
				}
				put (o, a, i, f ? T_FUNC : s.compare ((size_t) a, 2, "--") == 0 ? T_PROP : T_TEXT);
				continue;
			}
			put (o, a, ++i, T_PUNCT);
			continue;
		}
		// un selecteur, ou une propriete ? dans un bloc : ce qui vient en premier, « { » ou « ; » « } » (ou la fin de la ligne)
		int k = i;
		bool sel = depth == 0;
		if (depth) for (; k < n; k++) { if (s[k] == '{') { sel = true; break; } if (s[k] == ';' || s[k] == '}') break; }
		if (depth && !sel && k >= n && !has (s.substr ((size_t) i, (size_t) (n - i)), ":") && strchr (".#&>*[:", c)) sel = true;
		if (!sel)
		{
			while (i < n && ident_char ((unsigned char) s[i])) i++;
			if (i > a) { put (o, a, i, T_PROP); continue; }
			i++;
			put (o, a, i, T_PUNCT);
			if (c == ':') value = true;
			continue;
		}
		if (ident_char ((unsigned char) c) || c == '.' || c == '#' || c == ':' || c == '*' || c == '&')
		{
			for (i++; i < n && (ident_char ((unsigned char) s[i]) || s[i] == '.' || s[i] == '#' || s[i] == ':'); ) i++;
			put (o, a, i, c == ':' ? T_KEYWORD : T_SELECTOR);
			continue;
		}
		put (o, a, ++i, T_PUNCT);
	}
	return (com ? 1 : 0) | (value ? 2 : 0) | (depth > 60 ? 60 : depth) << 2;
}

// ---- HTML ------------------------------------------------------------------------------------------------------------------------
// l'etat : bits 0-3, ou l'on est ; bits 4-5, ce que la balise ouvre (1 script, 2 style) ; au-dela, l'etat du CSS ou du JavaScript
enum { H_TEXT, H_COMMENT, H_TAG, H_DQ, H_SQ, H_SCRIPT, H_STYLE, H_PHP };
static int close_at (const Str &s, int i, const char *tag)		// « </script » : la ou il commence, ou -1
{
	size_t n = strlen (tag);
	for (size_t k = (size_t) i; (k = s.find ("</", k)) != Str::npos; k += 2) if (!strncasecmp (s.c_str () + k + 2, tag, n)) return (int) k;
	return -1;
}
static int lex_html (int st, const Str &s, Toks &o)
{
	int m = st & 15, raw = st >> 4 & 3, sub = st >> 6, n = (int) s.size (), i = 0;
	while (i < n)
	{
		int a = i;
		if (m == H_COMMENT)
		{
			size_t e = s.find ("-->", (size_t) i);
			if (e == Str::npos) { put (o, i, n, T_COMMENT); break; }
			i = (int) e + 3; put (o, a, i, T_COMMENT); m = H_TEXT;
			continue;
		}
		if (m == H_PHP)
		{
			size_t e = s.find ("?>", (size_t) i);
			int z = e == Str::npos ? n : (int) e;
			sub = lex_js (sub, s, i, z, o, false);
			i = z;
			if (z < n) { put (o, z, z + 2, T_META); i = z + 2; m = H_TEXT; sub = 0; }
			continue;
		}
		if (m == H_SCRIPT || m == H_STYLE)
		{
			int e = close_at (s, i, m == H_SCRIPT ? "script" : "style"), z = e < 0 ? n : e;
			sub = m == H_SCRIPT ? lex_js (sub, s, i, z, o, false) : lex_css (sub, s, i, z, o);
			i = z;
			if (e >= 0) { m = H_TEXT; sub = 0; }
			continue;
		}
		if (m == H_DQ || m == H_SQ)
		{
			size_t e = s.find (m == H_DQ ? '"' : '\'', (size_t) i);
			if (e == Str::npos) { put (o, i, n, T_STRING); break; }
			i = (int) e + 1; put (o, a, i, T_STRING); m = H_TAG;
			continue;
		}
		if (m == H_TAG)
		{
			char c = s[i];
			if (c == '>' || (c == '/' && i + 1 < n && s[i + 1] == '>'))
			{
				i += c == '>' ? 1 : 2;
				put (o, a, i, T_PUNCT);
				m = c == '>' && raw == 1 ? H_SCRIPT : c == '>' && raw == 2 ? H_STYLE : H_TEXT;
				raw = 0; sub = 0;
				continue;
			}
			if (c == '"') { put (o, i, i + 1, T_STRING); i++; m = H_DQ; continue; }
			if (c == '\'') { put (o, i, i + 1, T_STRING); i++; m = H_SQ; continue; }
			if (blank (c)) { put (o, a, ++i, T_TEXT); continue; }
			if (c == '=')
			{
				put (o, a, ++i, T_PUNCT);
				int b = i;
				while (i < n && !blank (s[i]) && s[i] != '>' && s[i] != '"' && s[i] != '\'') i++;
				put (o, b, i, T_STRING);
				continue;
			}
			while (i < n && !blank (s[i]) && s[i] != '=' && s[i] != '>' && s[i] != '/' && s[i] != '"' && s[i] != '\'') i++;
			if (i == a) { put (o, a, ++i, T_PUNCT); continue; }
			put (o, a, i, T_ATTR);
			continue;
		}
		// le texte
		if (s[i] == '<')
		{
			if (s.compare ((size_t) i, 4, "<!--") == 0) { m = H_COMMENT; put (o, i, i + 4, T_COMMENT); i += 4; continue; }
			if (s.compare ((size_t) i, 2, "<?") == 0)
			{
				bool xml = strncasecmp (s.c_str () + i, "<?xml", 5) == 0;
				size_t e = s.find_first_of (" \t", (size_t) i);
				if (xml) { size_t z = s.find ("?>", (size_t) i); i = z == Str::npos ? n : (int) z + 2; put (o, a, i, T_META); continue; }
				i = e == Str::npos ? n : (int) e; put (o, a, i, T_META); m = H_PHP; sub = 0;
				continue;
			}
			if (s.compare ((size_t) i, 2, "<!") == 0) { size_t z = s.find ('>', (size_t) i); i = z == Str::npos ? n : (int) z + 1; put (o, a, i, T_META); continue; }
			bool shut = i + 1 < n && s[i + 1] == '/';
			int b = i + (shut ? 2 : 1), e = b;
			while (e < n && (ident_char ((unsigned char) s[e]) || s[e] == ':')) e++;
			if (e > b)
			{
				put (o, i, b, T_PUNCT);
				put (o, b, e, T_TAG);
				Str name = lower (s.substr ((size_t) b, (size_t) (e - b)));
				raw = shut ? 0 : name == "script" ? 1 : name == "style" ? 2 : 0;
				i = e; m = H_TAG;
				continue;
			}
			put (o, a, ++i, T_TEXT);
			continue;
		}
		if (s[i] == '&')
		{
			int e = i + 1;
			while (e < n && e - i < 12 && (alpha (s[e]) || digit (s[e]) || s[e] == '#')) e++;
			if (e < n && s[e] == ';' && e > i + 1) { put (o, i, e + 1, T_ENTITY); i = e + 1; continue; }
			put (o, a, ++i, T_TEXT);
			continue;
		}
		while (i < n && s[i] != '<' && s[i] != '&') i++;
		put (o, a, i, T_TEXT);
	}
	return m | raw << 4 | sub << 6;
}

// ---- SQL, Markdown, reglages --------------------------------------------------------------------------------------------------------
static int lex_sql (int st, const Str &s, Toks &o)
{
	int n = (int) s.size (), i = 0;
	while (i < n)
	{
		int a = i;
		if (st) { size_t e = s.find ("*/", (size_t) i); if (e == Str::npos) { put (o, i, n, T_COMMENT); return 1; } i = (int) e + 2; put (o, a, i, T_COMMENT); st = 0; continue; }
		char c = s[i];
		if (c == '-' && i + 1 < n && s[i + 1] == '-') { put (o, i, n, T_COMMENT); return 0; }
		if (c == '/' && i + 1 < n && s[i + 1] == '*') { st = 1; continue; }
		if (c == '\'' || c == '"' || c == '`') { for (i++; i < n && s[i] != c; ) i++; i = i < n ? i + 1 : n; put (o, a, i, c == '\'' ? T_STRING : T_PROP); continue; }
		if (digit (c)) { while (i < n && (digit (s[i]) || s[i] == '.')) i++; put (o, a, i, T_NUMBER); continue; }
		if (alpha (c)) { while (i < n && (alpha (s[i]) || digit (s[i]))) i++; put (o, a, i, in_words (SQL_WORDS, lower (s.substr ((size_t) a, (size_t) (i - a)))) ? T_KEYWORD : i < n && s[i] == '(' ? T_FUNC : T_TEXT); continue; }
		put (o, a, ++i, blank (c) ? T_TEXT : T_PUNCT);
	}
	return st;
}
static int lex_md (int st, const Str &s, Toks &o)
{
	int n = (int) s.size ();
	if (begins (trim (s), "```")) { put (o, 0, n, T_META); return !st; }
	if (st) { put (o, 0, n, T_STRING); return st; }
	if (n && s[0] == '#') { put (o, 0, n, T_HEAD); return 0; }
	if (n && s[0] == '>') { put (o, 0, n, T_COMMENT); return 0; }
	int i = 0;
	while (i < n && blank (s[i])) i++;
	put (o, 0, i, T_TEXT);
	if (i + 1 < n && (s[i] == '-' || s[i] == '*') && s[i + 1] == ' ') { put (o, i, i + 1, T_PUNCT); i++; }
	while (i < n)
	{
		int a = i;
		if (s[i] == '`') { size_t e = s.find ('`', (size_t) i + 1); i = e == Str::npos ? n : (int) e + 1; put (o, a, i, T_STRING); continue; }
		if (s[i] == '[') { size_t e = s.find ("](", (size_t) i), z = e == Str::npos ? e : s.find (')', e); if (z != Str::npos) { put (o, i, (int) e + 1, T_ATTR); put (o, (int) e + 1, (int) z + 1, T_STRING); i = (int) z + 1; continue; } }
		if (s.compare ((size_t) i, 2, "**") == 0) { size_t e = s.find ("**", (size_t) i + 2); if (e != Str::npos) { i = (int) e + 2; put (o, a, i, T_HEAD); continue; } }
		put (o, a, ++i, T_TEXT);
	}
	return 0;
}
static void lex_ini (const Str &s, Toks &o)
{
	int n = (int) s.size (), i = 0;
	while (i < n && blank (s[i])) i++;
	if (i < n && (s[i] == '#' || s[i] == ';')) { put (o, 0, n, T_COMMENT); return; }
	if (i < n && s[i] == '[') { put (o, 0, n, T_HEAD); return; }
	size_t e = s.find_first_of ("=:");
	if (e == Str::npos) { put (o, 0, n, T_TEXT); return; }
	put (o, 0, (int) e, T_PROP); put (o, (int) e, (int) e + 1, T_PUNCT); put (o, (int) e + 1, n, T_STRING);
}

int lex_line (Lang l, int st, const Str &s, Toks &o)
{
	o.clear ();
	switch (l)
	{
	case L_HTML: return lex_html (st, s, o);
	case L_CSS: return lex_css (st, s, 0, (int) s.size (), o);
	case L_JS: return lex_js (st, s, 0, (int) s.size (), o, false);
	case L_JSON: return lex_js (st, s, 0, (int) s.size (), o, true);
	case L_SQL: return lex_sql (st, s, o);
	case L_MD: return lex_md (st, s, o);
	case L_INI: lex_ini (s, o); return 0;
	default: put (o, 0, (int) s.size (), T_TEXT); return 0;
	}
}
Lang lang_in (Lang l, int st, const Str &line, int col)
{
	if (l != L_HTML) return l;
	std::vector<Tok> t;
	int m = lex_html (st, line.substr (0, (size_t) col), t) & 15;
	return m == H_SCRIPT || m == H_PHP ? L_JS : m == H_STYLE ? L_CSS : L_HTML;
}

} // namespace ws
