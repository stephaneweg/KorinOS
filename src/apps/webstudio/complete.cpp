//
// complete.cpp -- ce que l'on peut ecrire a l'endroit du curseur : balises, attributs, valeurs, fichiers et classes du site,
// proprietes CSS, ce qui suit un point en JavaScript (site.h)
//
#include "site.h"
#include "words.h"
#include <algorithm>
#include <set>
#include <string.h>

namespace ws {

static bool hex6 (const Str &s, unsigned *c)
{
	Str h = s.substr (1);
	if (h.empty () || h.find_first_not_of ("0123456789abcdefABCDEF") != Str::npos) return false;
	if (h.size () == 3 || h.size () == 4) { Str e; for (int i = 0; i < 3; i++) { e += h[(size_t) i]; e += h[(size_t) i]; } h = e; }
	else if (h.size () != 6 && h.size () != 8) return false;
	*c = (unsigned) strtoul (h.substr (0, 6).c_str (), 0, 16);
	return true;
}
bool css_color (const Str &w0, unsigned *c)
{
	Str w = lower (trim (w0));
	if (w.empty ()) return false;
	if (w[0] == '#') return hex6 (w, c);
	if (begins (w, "rgb"))
	{
		size_t p = w.find ('(');
		if (p == Str::npos) return false;
		Str a = replaced (replaced (w.substr (p + 1), ",", " "), "/", " ");
		float r, g, b;
		if (has (a, "%") || sscanf (a.c_str (), "%f %f %f", &r, &g, &b) != 3) return false;
		auto q = [] (float x) { return (unsigned) (x < 0 ? 0 : x > 255 ? 255 : x + .5f); };
		*c = q (r) << 16 | q (g) << 8 | q (b);
		return true;
	}
	if (begins (w, "hsl"))
	{
		size_t p = w.find ('(');
		if (p == Str::npos) return false;
		Str a = replaced (replaced (replaced (replaced (w.substr (p + 1), ",", " "), "%", " "), "/", " "), "deg", " ");
		float h, s, l;
		if (sscanf (a.c_str (), "%f %f %f", &h, &s, &l) != 3) return false;
		s /= 100; l /= 100;
		while (h < 0) h += 360;
		auto f = [&] (float n) { float k = n + h / 30; while (k >= 12) k -= 12; float m = s * std::min (l, 1 - l), t = std::max (-1.f, std::min (std::min (k - 3, 9 - k), 1.f)); float v = l - m * t; return (unsigned) (std::max (0.f, std::min (1.f, v)) * 255 + .5f); };
		*c = f (0) << 16 | f (8) << 8 | f (4);
		return true;
	}
	for (const ColorWord &x : COLORS) if (w == x.name) { *c = x.c; return true; }
	return false;
}

struct Make
{
	Offer &o;
	Str low;
	void add (const Str &text, const Str &insert, const Str &info, int kind, int back = 0)
	{
		if (o.items.size () >= 400) return;
		Item i;
		i.text = text; i.insert = insert; i.info = info; i.kind = kind; i.back = back;
		o.items.push_back (i);
	}
	bool like (const Str &w) const						// au debut, au debut d'un de ses mots, ou dedans a partir de trois lettres
	{
		if (low.empty ()) return true;
		Str l = lower (w);
		for (size_t k = 0; (k = l.find (low, k)) != Str::npos; k++) if (!k || low.size () > 2 || strchr ("-_/.: ", l[k - 1])) return true;
		return false;
	}
};
static void words (Make &m, const char *list, int kind, const char *info = "")
{
	for (const Str &w : split (list, ' '))
	{
		if (w.empty () || !m.like (w)) continue;
		bool f = ends (w, "()");
		m.add (w, w, info, f ? IT_FUNC : kind, f ? 1 : 0);
	}
}
// les mieux d'abord : ceux qui commencent par ce qui est tape
static void rank (Make &m, bool sort)
{
	Str l = m.low;
	auto key = [&] (const Item &i) { Str t = lower (i.text); return t == l ? 0 : begins (t, l.c_str ()) ? 1 : 2; };
	std::stable_sort (m.o.items.begin (), m.o.items.end (), [&] (const Item &a, const Item &b) { int x = key (a), y = key (b); return x != y ? x < y : sort && lower (a.text) < lower (b.text); });
}

// un chemin commence : les fichiers et les dossiers de ce niveau
static bool paths (const Site &site, const Str &rel, const Str &typed, size_t start, const char *want, Make &m)
{
	if (begins (typed, "http") || begins (typed, "//") || begins (typed, "#") || begins (typed, "mailto") || begins (typed, "data:")) return false;
	size_t s = typed.rfind ('/');
	Str head = s == Str::npos ? Str () : typed.substr (0, s + 1), foot = s == Str::npos ? typed : typed.substr (s + 1);
	Link l = follow (rel, head.empty () ? Str ("./") : head);
	Str dir = l.rel;
	while (!dir.empty () && dir.back () == '/') dir.pop_back ();
	if (head == "/") dir = "";
	if (head.empty ()) dir = dir_name (rel);
	if (begins (dir, "..")) return false;
	m.o.from = start + head.size ();
	m.o.typed = foot;
	m.low = lower (foot);
	if (!dir.empty () && head.empty () && Str ("..").find (foot) == 0) { m.add ("../", "../", "", IT_DIR); m.o.items.back ().again = true; }
	auto ok = [&] (const Str &r)
	{
		if (!strcmp (want, "image")) return is_image (r);
		if (!strcmp (want, "css") || !strcmp (want, "js")) return ext_of (r) == want || (*want == 'j' && ext_of (r) == "mjs");
		if (!strcmp (want, "page")) return true;
		return true;
	};
	for (const Entry &e : site.files)
	{
		if (dir_name (e.rel) != dir || base_name (e.rel)[0] == '.' || e.rel == rel) continue;
		Str n = base_name (e.rel);
		if (!m.like (n)) continue;
		if (e.dir)
		{
			bool any = false;
			for (const Entry &x : site.files) if (!x.dir && begins (x.rel, (e.rel + "/").c_str ()) && ok (x.rel)) { any = true; break; }
			if (!any) continue;
			m.add (n + "/", url_encode (n) + "/", "", IT_DIR);
			m.o.items.back ().again = true;
			continue;
		}
		if (!ok (e.rel)) continue;
		Str info = size_text (e.size);
		if (is_image (n)) if (const Known *k = site.known (e.rel)) if (k->w) info = fmt ("%d × %d, ", k->w, k->h) + info;
		m.add (n, url_encode (n), info, is_image (n) ? IT_IMAGE : IT_FILE);
		if (is_image (n)) m.o.items.back ().rel = e.rel;
	}
	// rien a ce niveau, ou un nom commence : les fichiers d'ailleurs qui conviennent
	if (head.empty ())
		for (const Entry &e : site.files)
		{
			if (e.dir || dir_name (e.rel) == dir || !ok (e.rel) || begins (e.rel, ".") || (!strcmp (want, "page") && !is_page (e.rel)) || (foot.empty () && *want != 'i') || !m.like (base_name (e.rel)) || m.o.items.size () > 60) continue;
			Str to = link_to (rel, e.rel), info = size_text (e.size);
			if (is_image (e.rel)) if (const Known *k = site.known (e.rel)) if (k->w) info = fmt ("%d × %d, ", k->w, k->h) + info;
			m.add (url_decode (to), to, info, is_image (e.rel) ? IT_IMAGE : IT_FILE);
			if (is_image (e.rel)) m.o.items.back ().rel = e.rel;
		}
	rank (m, false);
	return !m.o.items.empty ();
}

// ---- le CSS --------------------------------------------------------------------------------------------------------------------------
static bool offer_css (const Site &site, const Str &rel, const Str &s, size_t from, size_t caret, bool bare, bool asked, Make &m)
{
	// ou est-on : le dernier signe qui compte, hors des commentaires et des chaines
	int depth = bare ? 1 : 0;
	size_t st = from, colon = Str::npos;
	char quote = 0;
	size_t qat = 0, par = Str::npos;
	for (size_t i = from; i < caret; i++)
	{
		char c = s[i];
		if (quote) { if (c == '\\') i++; else if (c == quote || c == '\n') quote = 0; continue; }
		if (c == '/' && i + 1 < caret && s[i + 1] == '*') { size_t e = s.find ("*/", i + 2); if (e == Str::npos || e + 2 > caret) return false; i = e + 1; continue; }
		if (c == '"' || c == '\'') { quote = c; qat = i; continue; }
		if (c == '(') par = i;
		else if (c == ')') par = Str::npos;
		if (c == '{') { depth++; st = i + 1; colon = Str::npos; }
		else if (c == '}') { if (depth) depth--; st = i + 1; colon = Str::npos; }
		else if (c == ';') { st = i + 1; colon = Str::npos; }
		else if (c == ':' && colon == Str::npos && depth) colon = i;
	}
	if (par != Str::npos && par >= from + 3 && s.compare (par - 3, 3, "url") == 0)
	{
		size_t a = quote ? qat + 1 : par + 1;
		return paths (site, rel, s.substr (a, caret - a), a, "any", m);
	}
	if (quote) return false;
	size_t w = caret;
	while (w > st && (ident_char ((unsigned char) s[w - 1]))) w--;
	char before = w > from ? s[w - 1] : 0;
	m.o.from = w;
	m.o.typed = s.substr (w, caret - w);
	m.low = lower (m.o.typed);
	Str stmt = trim (s.substr (st, w - st));
	if (before == '@' || (!stmt.empty () && stmt == "@")) { words (m, AT_RULES, IT_WORD); rank (m, true); return !m.o.items.empty (); }
	if (!stmt.empty () && stmt[0] == '@') return false;
	// un selecteur : hors d'un bloc, ou en tete d'une ligne avec . # &
	bool sel = !depth || (colon == Str::npos && (before == '.' || before == '#' || before == '&' || (!stmt.empty () && strchr (".#&>*[:", stmt[0]))));
	if (colon != Str::npos)							// « a:hover { » dans un bloc imbrique : a l'usage, une propriete connue avant les deux points
	{
		Str p = lower (trim (s.substr (st, colon - st)));
		if (before == ':' && w == colon + 1 && (p.empty () || has (p, "&") || has (p, "."))) sel = true;
	}
	if (sel)
	{
		if (before == '.') { for (const Str &c : site.classes ()) if (m.like (c)) m.add (c, c, "", IT_CLASS); }
		else if (before == '#') { for (const Str &c : site.ids ()) if (m.like (c)) m.add (c, c, "", IT_ID); }
		else if (before == ':') words (m, PSEUDO, IT_WORD);
		else if (asked || m.o.typed.size () > 0) { for (const TagWord &t : TAGS) if (m.like (t.name)) m.add (t.name, t.name, t.what, IT_TAG); if (m.o.typed.empty ()) for (const Str &c : site.classes ()) m.add ("." + c, "." + c, "", IT_CLASS); }
		rank (m, true);
		return !m.o.items.empty ();
	}
	if (colon == Str::npos)
	{
		if (m.o.typed.empty () && !asked) return false;
		size_t e = caret;
		while (e < s.size () && (s[e] == ' ' || s[e] == '\t')) e++;
		bool done = e < s.size () && s[e] == ':';
		for (const PropWord &p : PROPS) if (m.like (p.name)) { m.add (p.name, Str (p.name) + (done ? "" : ": ;"), "", IT_PROP, done ? 0 : 1); m.o.items.back ().again = !done; }
		rank (m, true);
		return !m.o.items.empty ();
	}
	Str p = lower (trim (s.substr (st, colon - st)));
	if (before == '#') return false;
	bool color = has (p, "color") || in_words ("background border border-top border-right border-bottom border-left outline fill stroke box-shadow text-shadow border-block border-inline", p);
	if (begins (m.low, "--") || (par != Str::npos && par >= from + 3 && s.compare (par - 3, 3, "var") == 0))
	{
		std::set<Str> v;							// les variables du site
		for (const Entry &x : site.files)
		{
			Str t;
			if (x.rel == rel) t = s; else if (ext_of (x.rel) != "css" || x.size > 1 << 20 || !read_all (site.path (x.rel), t)) continue;
			for (size_t k = 0; (k = t.find ("--", k)) != Str::npos; )
			{
				size_t e = k + 2;
				while (e < t.size () && ident_char ((unsigned char) t[e])) e++;
				size_t q = e;
				while (q < t.size () && blank (t[q])) q++;
				Str n = t.substr (k, e - k);
				if (e > k + 2 && q < t.size () && t[q] == ':' && m.like (n) && v.insert (n).second)
				{
					size_t z = t.find_first_of (";}\n", q);
					Str val = trim (t.substr (q + 1, (z == Str::npos ? t.size () : z) - q - 1));
					m.add (n, n, val, IT_PROP);
					css_color (val, &m.o.items.back ().color) ? (void) (m.o.items.back ().kind = IT_COLOR) : (void) 0;
				}
				k = e;
			}
		}
		rank (m, true);
		return !m.o.items.empty ();
	}
	for (const PropWord &x : PROPS) if (p == x.name) words (m, x.values, IT_VALUE);
	words (m, CSS_WIDE, IT_VALUE);
	if (color && (!m.low.empty () || asked))
	{
		words (m, COLOR_FUNCS, IT_VALUE);
		for (const ColorWord &x : COLORS) if (m.like (x.name)) { m.add (x.name, x.name, "", IT_COLOR); m.o.items.back ().color = x.c; }
	}
	rank (m, false);
	return !m.o.items.empty ();
}

// ---- le JavaScript ---------------------------------------------------------------------------------------------------------------------
static bool offer_js (const Site &site, const Str &rel, const Str &s, size_t from, size_t caret, bool asked, Make &m)
{
	size_t ls = s.rfind ('\n', caret ? caret - 1 : 0);
	ls = ls == Str::npos || ls < from ? from : ls + 1;
	std::vector<Tok> t;
	Str line = s.substr (ls, caret - ls);
	lex_line (L_JS, 0, line, t);
	if (!t.empty () && t.back ().k == T_COMMENT) return false;
	if (!t.empty () && t.back ().k == T_STRING && (t.back ().len < 2 || line.back () != line[(size_t) t.back ().at]))
	{
		size_t a = (size_t) t.back ().at + 1;				// dans une chaine : un id, une classe, un selecteur
		Str head = trim (line.substr (0, a - 1)), in = line.substr (a);
		m.o.from = ls + a; m.o.typed = in; m.low = lower (in);
		if (ends (head, "getElementById(")) { for (const Str &c : site.ids ()) if (m.like (c)) m.add (c, c, "", IT_ID); }
		else if (ends (head, "getElementsByClassName(") || ends (head, "classList.add(") || ends (head, "classList.remove(") || ends (head, "classList.toggle(") || ends (head, "classList.contains(")) { for (const Str &c : site.classes ()) if (m.like (c)) m.add (c, c, "", IT_CLASS); }
		else if (has (head, "querySelector") || ends (head, "closest(") || ends (head, "matches("))
		{
			size_t k = in.find_last_of (".# ");
			if (k == Str::npos || in[k] == ' ') return false;
			m.o.from += k + 1; m.o.typed = in.substr (k + 1); m.low = lower (m.o.typed);
			for (const Str &c : in[k] == '.' ? site.classes () : site.ids ()) if (m.like (c)) m.add (c, c, "", in[k] == '.' ? IT_CLASS : IT_ID);
		}
		else if (ends (head, "fetch(") || ends (head, "import(") || ends (head, "from") || ends (head, "import")) return paths (site, rel, in, ls + a, "any", m);
		rank (m, true);
		return !m.o.items.empty ();
	}
	size_t w = caret;
	while (w > ls && ident_char ((unsigned char) s[w - 1]) && s[w - 1] != '-') w--;
	m.o.from = w; m.o.typed = s.substr (w, caret - w); m.low = lower (m.o.typed);
	if (w > from && s[w - 1] == '.')
	{
		size_t b = w - 1;
		while (b > from && ident_char ((unsigned char) s[b - 1]) && s[b - 1] != '-') b--;
		Str who = s.substr (b, w - 1 - b);
		if (!who.empty () && who[0] >= '0' && who[0] <= '9') return false;
		bool found = false;
		for (const ValueWord &v : MEMBERS) if (*v.key && who == v.key) { words (m, v.values, IT_WORD); found = true; }
		if (!found) words (m, MEMBERS[sizeof MEMBERS / sizeof MEMBERS[0] - 1].values, IT_WORD);
		rank (m, true);
		return !m.o.items.empty ();
	}
	if (m.o.typed.size () < 2 && !asked) return false;
	if (!m.o.typed.empty () && m.o.typed[0] >= '0' && m.o.typed[0] <= '9') return false;
	std::set<Str> seen;							// les mots du fichier
	for (size_t i = from; i < s.size () && seen.size () < 2000; )
	{
		if (!ident_char ((unsigned char) s[i]) || s[i] == '-') { i++; continue; }
		size_t a = i;
		while (i < s.size () && ident_char ((unsigned char) s[i]) && s[i] != '-') i++;
		if (a == w || i - a < 3 || (s[a] >= '0' && s[a] <= '9')) continue;
		Str n = s.substr (a, i - a);
		if (m.like (n) && !js_word (n) && seen.insert (n).second) m.add (n, n, "", IT_WORD);
	}
	words (m, JS_GLOBALS, IT_WORD);
	words (m, JS_WORDS, IT_VALUE);
	std::set<Str> once;
	m.o.items.erase (std::remove_if (m.o.items.begin (), m.o.items.end (), [&] (const Item &i) { return !once.insert (replaced (i.text, "()", "")).second; }), m.o.items.end ());
	rank (m, true);
	return !m.o.items.empty ();
}

// ---- le HTML -----------------------------------------------------------------------------------------------------------------------------
static const struct { const char *name, *text, *what; int back; } SNIPS[] = {
	{ "html5", "<!DOCTYPE html>\n<html lang=\"fr\">\n<head>\n\t<meta charset=\"utf-8\">\n\t<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n\t<title></title>\n</head>\n<body>\n\n</body>\n</html>\n", "Une page entière", 35 },
	{ "link:css", "<link rel=\"stylesheet\" href=\"\">", "Une feuille de style", 2 }, { "script:src", "<script src=\"\" defer></script>", "Un script du site", 18 },
	{ "table", "<table>\n\t<thead>\n\t\t<tr><th></th></tr>\n\t</thead>\n\t<tbody>\n\t\t<tr><td></td></tr>\n\t</tbody>\n</table>", "Un tableau", 72 },
	{ "form", "<form action=\"\" method=\"post\">\n\t<label for=\"\"></label>\n\t<input id=\"\" name=\"\" type=\"text\">\n\t<button type=\"submit\"></button>\n</form>", "Un formulaire", 121 },
};
static bool offer_html (const Site &site, const Str &rel, const Str &s, size_t caret, bool asked, Make &m)
{
	// la balise ou l'on est
	size_t lt = Str::npos;
	char quote = 0;
	size_t qat = 0;
	for (size_t i = 0; i < caret; i++)
	{
		if (lt == Str::npos)
		{
			if (s[i] != '<') continue;
			if (s.compare (i, 4, "<!--") == 0) { size_t e = s.find ("-->", i); if (e == Str::npos || e + 3 > caret) return false; i = e + 2; continue; }
			char d = i + 1 < s.size () ? s[i + 1] : 0;
			if (i + 1 == caret || d == '/' || (d >= 'a' && d <= 'z') || (d >= 'A' && d <= 'Z')) lt = i;
			continue;
		}
		if (quote) { if (s[i] == quote) quote = 0; }
		else if (s[i] == '"' || s[i] == '\'') { quote = s[i]; qat = i; }
		else if (s[i] == '>') lt = Str::npos;
		else if (s[i] == '<') lt = i;
	}
	if (lt == Str::npos)
	{
		size_t w = caret;							// dans le texte : une entite, ou un modele tout pret a la demande
		while (w && ident_char ((unsigned char) s[w - 1])) w--;
		if (w && s[w - 1] == '&')
		{
			m.o.from = w; m.o.typed = s.substr (w, caret - w); m.low = lower (m.o.typed);
			for (const char *e : { "nbsp", "amp", "lt", "gt", "quot", "copy", "euro", "hellip", "mdash", "ndash", "laquo", "raquo", "rsquo", "times", "middot", "bull", "rarr", "larr" }) if (m.like (e)) m.add (Str (e) + ";", Str (e) + ";", entities (Str ("&") + e + ";") == Str ("&") + e + ";" ? "" : entities (Str ("&") + e + ";"), IT_WORD);
			return !m.o.items.empty ();
		}
		if (!asked) return false;
		m.o.from = w; m.o.typed = s.substr (w, caret - w); m.low = lower (m.o.typed);
		for (auto &x : SNIPS) if (m.like (x.name)) m.add (x.name, x.text, x.what, IT_SNIP, x.back);
		for (const TagWord &t : TAGS) if (m.like (t.name)) m.add (Str ("<") + t.name + ">", is_void (t.name) ? Str ("<") + t.name + ">" : Str ("<") + t.name + "></" + t.name + ">", t.what, IT_TAG, is_void (t.name) ? 0 : (int) strlen (t.name) + 3);
		return !m.o.items.empty ();
	}
	size_t n = lt + 1;
	bool shut = n < s.size () && s[n] == '/';
	if (shut && caret > lt + 1) n++;
	size_t e = n;
	while (e < caret && (ident_char ((unsigned char) s[e]) || s[e] == ':')) e++;
	Str tag = lower (s.substr (n, e - n));
	if (e == caret)
	{
		m.o.from = n; m.o.typed = tag; m.low = tag;
		if (shut)
		{
			Strs st = open_tags (s, lt);
			for (size_t k = st.size (); k-- > 0; ) if (m.like (st[k])) m.add ("/" + st[k], st[k] + (caret < s.size () && s[caret] == '>' ? "" : ">"), "", IT_TAG);
			return !m.o.items.empty ();
		}
		for (const TagWord &t : TAGS) if (m.like (t.name)) m.add (t.name, t.name, t.what, IT_TAG);
		rank (m, true);
		return !m.o.items.empty ();
	}
	if (shut) return false;
	if (quote)
	{
		size_t q = qat;								// le nom de l'attribut
		while (q > lt && blank (s[q - 1])) q--;
		if (q > lt && s[q - 1] == '=') q--;
		while (q > lt && blank (s[q - 1])) q--;
		size_t a = q;
		while (a > lt && !blank (s[a - 1]) && s[a - 1] != '"' && s[a - 1] != '\'') a--;
		Str name = lower (s.substr (a, q - a)), in = s.substr (qat + 1, caret - qat - 1);
		if (name == "style") return offer_css (site, rel, s, qat + 1, caret, true, asked, m);
		if (name == "class" || name == "for" || name == "id" || name == "aria-labelledby" || name == "aria-describedby" || name == "popovertarget" || name == "list")
		{
			size_t w = in.find_last_of (" \t\n");
			w = w == Str::npos ? 0 : w + 1;
			m.o.from = qat + 1 + w; m.o.typed = in.substr (w); m.low = lower (m.o.typed);
			if (name == "id") return false;
			if (name == "class") { for (const Str &c : site.classes ()) if (m.like (c)) { Spot sp; m.add (c, c, site.style_of ("." + c, sp) ? sp.rel : Str (), IT_CLASS); } }
			else { std::vector<Tag> t; parse_tags (s, t); for (const Tag &x : t) { Str id = x.val ("id"); if (!id.empty () && m.like (id)) m.add (id, id, "<" + x.name + ">", IT_ID); } }
			rank (m, true);
			return !m.o.items.empty ();
		}
		if (name == "href" || name == "src" || name == "action" || name == "poster" || name == "data" || name == "srcset" || name == "cite")
		{
			size_t w = 0;
			if (name == "srcset") { w = in.find_last_of (", "); w = w == Str::npos ? 0 : w + 1; }
			if (!in.empty () && in[0] == '#')
			{
				std::vector<Tag> t;
				parse_tags (s, t);
				m.o.from = qat + 2; m.o.typed = in.substr (1); m.low = lower (m.o.typed);
				for (const Tag &x : t) { Str id = x.val ("id"); if (!id.empty () && m.like (id)) m.add ("#" + id, id, "<" + x.name + ">", IT_ID); }
				return !m.o.items.empty ();
			}
			const char *want = tag == "img" || name == "poster" || (tag == "source" && name == "srcset") ? "image" : tag == "script" ? "js" : tag == "link" ? (has (s.substr (lt, qat - lt), "icon") ? "image" : "css") : tag == "a" || tag == "form" || tag == "iframe" ? "page" : "any";
			return paths (site, rel, in.substr (w), qat + 1 + w, want, m);
		}
		size_t w = in.rfind (' ');
		w = w == Str::npos ? 0 : w + 1;
		m.o.from = qat + 1 + w; m.o.typed = in.substr (w); m.low = lower (m.o.typed);
		for (const ValueWord &v : ATTR_VALUES) if (name == v.key || tag + "." + name == v.key) words (m, v.values, IT_VALUE);
		if (tag == "meta" && name == "content" && has (lower (s.substr (lt, qat - lt)), "viewport") && in.empty ()) m.add ("width=device-width, initial-scale=1", "width=device-width, initial-scale=1", "", IT_VALUE);
		rank (m, false);
		return !m.o.items.empty ();
	}
	// un nom d'attribut
	size_t w = caret;
	while (w > e && !blank (s[w - 1]) && s[w - 1] != '"' && s[w - 1] != '\'') w--;
	if (w <= e || (w && !blank (s[w - 1]))) return false;
	if (s.substr (w, caret - w).find_first_of ("=/<") != Str::npos) return false;
	m.o.from = w; m.o.typed = s.substr (w, caret - w); m.low = lower (m.o.typed);
	if (m.o.typed.empty () && !asked) return false;
	std::vector<Tag> now;
	size_t z = s.find ('>', caret);
	parse_tags (s.substr (lt, (z == Str::npos ? s.size () : z + 1) - lt), now);
	auto attrs = [&] (const char *list, const char *info)
	{
		for (const Str &a : split (list, ' '))
		{
			if (a.empty () || !m.like (a) || (!now.empty () && now[0].get (a.c_str ()) && now[0].get (a.c_str ())->at + lt != w)) continue;
			bool bare = in_words (BARE_ATTRS, a), data = a == "data-";
			m.add (a, bare || data ? a : a + "=\"\"", info, IT_ATTR, bare || data ? 0 : 1);
			m.o.items.back ().again = !bare && !data;
		}
	};
	for (const TagWord &t : TAGS) if (tag == t.name) attrs (t.attrs, ("<" + tag + ">").c_str ());
	attrs (GLOBAL_ATTRS, "");
	rank (m, false);
	return !m.o.items.empty ();
}

bool offer (const Site &site, const Str &rel, Lang lang, const Str &s, size_t caret, bool asked, Offer &o)
{
	o = Offer ();
	caret = std::min (caret, s.size ());
	Make m = { o, "" };
	bool ok = false;
	if (lang == L_CSS) ok = offer_css (site, rel, s, 0, caret, false, asked, m);
	else if (lang == L_JS) ok = offer_js (site, rel, s, 0, caret, asked, m);
	else if (lang == L_SQL)
	{
		size_t w = caret;
		while (w && ident_char ((unsigned char) s[w - 1])) w--;
		o.from = w; o.typed = s.substr (w, caret - w); m.low = lower (o.typed);
		if (o.typed.size () < 2 && !asked) return false;
		for (const Str &k : split (SQL_WORDS, ' ')) if (begins (k, m.low.c_str ())) { Str u = k; for (char &c : u) if (c >= 'a' && c <= 'z') c -= 32; m.add (u, u, "", IT_WORD); }
		ok = !o.items.empty ();
	}
	else if (lang == L_HTML && is_page (rel))
	{
		std::vector<Tag> t;							// dans un <style>, un <script> ?
		parse_tags (s, t);
		int in = 0;
		size_t a = 0;
		for (const Tag &x : t) if ((x.name == "style" || x.name == "script") && !x.shut && caret >= x.textAt && x.textAt && s[x.end - 1] == '>' && caret <= x.textAt + x.text.size ()) { in = x.name == "style" ? 1 : 2; a = x.textAt; }
		ok = in == 1 ? offer_css (site, rel, s.substr (0, caret), a, caret, false, asked, m) : in == 2 ? offer_js (site, rel, s, a, caret, asked, m) : offer_html (site, rel, s, caret, asked, m);
	}
	// ce qui est tape est deja tout ce que l'on propose
	if (ok && o.items.size () == 1 && o.items[0].insert == o.typed) return false;
	return ok;
}

} // namespace ws
