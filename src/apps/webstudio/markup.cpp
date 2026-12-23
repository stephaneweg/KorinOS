//
// markup.cpp -- lire une page (markup.h)
//
#include "markup.h"
#include "lex.h"
#include <algorithm>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

namespace ws {

const Attr *Tag::get (const char *n) const { for (const Attr &a : attrs) if (a.name == n) return &a; return 0; }
bool is_void (const Str &t) { return in_words ("area base br col embed hr img input link meta param source track wbr", t); }
static bool raw_text (const Str &t) { return t == "script" || t == "style" || t == "textarea" || t == "title"; }

static size_t find_close (const Str &s, size_t from, const Str &name)
{
	for (size_t k = from; (k = s.find ("</", k)) != Str::npos; k += 2)
		if (!strncasecmp (s.c_str () + k + 2, name.c_str (), name.size ()) && (k + 2 + name.size () >= s.size () || !ident_char ((unsigned char) s[k + 2 + name.size ()]))) return k;
	return Str::npos;
}
void parse_tags (const Str &s, std::vector<Tag> &out)
{
	out.clear ();
	const size_t n = s.size ();
	size_t i = 0;
	while (i < n)
	{
		size_t a = s.find ('<', i);
		if (a == Str::npos || a + 1 >= n) return;
		if (s.compare (a, 4, "<!--") == 0) { size_t e = s.find ("-->", a + 4); i = e == Str::npos ? n : e + 3; continue; }
		if (s[a + 1] == '?') { size_t e = s.find ("?>", a + 2); i = e == Str::npos ? n : e + 2; continue; }
		if (s[a + 1] == '!') { size_t e = s.find ('>', a); i = e == Str::npos ? n : e + 1; continue; }
		Tag t;
		t.at = a;
		size_t p = a + 1;
		if (s[p] == '/') { t.shut = true; p++; }
		size_t b = p;
		while (p < n && (ident_char ((unsigned char) s[p]) || s[p] == ':')) p++;
		if (p == b || (s[b] >= '0' && s[b] <= '9')) { i = a + 1; continue; }
		t.name = lower (s.substr (b, p - b));
		bool done = false;
		while (p < n && !done)
		{
			if (blank (s[p])) { p++; continue; }
			if (s[p] == '>') { p++; done = true; break; }
			if (s[p] == '/') { if (p + 1 < n && s[p + 1] == '>') { t.self = true; p += 2; done = true; break; } p++; continue; }
			if (s[p] == '<') { if (p + 1 < n && s[p + 1] == '?') { size_t e = s.find ("?>", p); p = e == Str::npos ? n : e + 2; continue; } break; }	// (balise jamais refermee : la suivante commence)
			Attr at;
			at.at = p;
			while (p < n && !blank (s[p]) && !strchr ("=></\"'", s[p])) p++;
			if (p == at.at) { p++; continue; }
			at.name = lower (s.substr (at.at, p - at.at));
			size_t q = p;
			while (q < n && blank (s[q])) q++;
			if (q < n && s[q] == '=')
			{
				p = q + 1;
				while (p < n && blank (s[p])) p++;
				at.has = true;
				if (p < n && (s[p] == '"' || s[p] == '\''))
				{
					size_t e = s.find (s[p], p + 1);
					if (e == Str::npos) e = n;
					at.vat = p + 1; at.vlen = e - p - 1;
					p = e < n ? e + 1 : n;
				}
				else { at.vat = p; while (p < n && !blank (s[p]) && s[p] != '>') p++; at.vlen = p - at.vat; }
				at.value = entities (s.substr (at.vat, at.vlen));
			}
			t.attrs.push_back (at);
		}
		t.end = p;
		if (!t.shut && !t.self && raw_text (t.name))
		{
			size_t e = find_close (s, p, t.name);
			t.textAt = p;
			t.text = s.substr (p, (e == Str::npos ? n : e) - p);
			p = e == Str::npos ? n : e;
		}
		out.push_back (t);
		i = p;
	}
}
// ce qu'un <x> ferme tout seul
static bool shuts (const Str &open, const Str &next)
{
	if (open == "li") return next == "li";
	if (open == "p") return in_words ("address article aside blockquote details div dl fieldset figcaption figure footer form h1 h2 h3 h4 h5 h6 header hr main menu nav ol p pre section table ul", next);
	if (open == "dt" || open == "dd") return next == "dt" || next == "dd";
	if (open == "option") return next == "option" || next == "optgroup";
	if (open == "tr") return in_words ("tr tbody tfoot thead", next);
	if (open == "td" || open == "th") return in_words ("td th tr tbody tfoot thead", next);
	if (open == "thead" || open == "tbody") return in_words ("tbody tfoot", next);
	if (open == "head") return next == "body";
	return false;
}
Strs open_tags (const Str &html, size_t upto)
{
	std::vector<Tag> t;
	parse_tags (html.substr (0, upto), t);
	Strs st;
	for (const Tag &x : t)
	{
		if (x.shut)
		{
			for (size_t k = st.size (); k-- > 0; ) if (st[k] == x.name) { st.resize (k); break; }
			continue;
		}
		if (x.self || is_void (x.name) || (x.end >= upto && (upto == 0 || html[upto - 1] != '>'))) continue;
		while (!st.empty () && shuts (st.back (), x.name)) st.pop_back ();
		st.push_back (x.name);
	}
	return st;
}
bool tag_shuts (const Str &open, const Str &next) { return shuts (open, next); }

Str entities (const Str &s)
{
	if (s.find ('&') == Str::npos) return s;
	static const struct { const char *n, *v; } T[] = { { "amp", "&" }, { "lt", "<" }, { "gt", ">" }, { "quot", "\"" }, { "apos", "'" }, { "nbsp", "\xC2\xA0" },
		{ "eacute", "\xC3\xA9" }, { "egrave", "\xC3\xA8" }, { "ecirc", "\xC3\xAA" }, { "agrave", "\xC3\xA0" }, { "acirc", "\xC3\xA2" }, { "ccedil", "\xC3\xA7" },
		{ "ocirc", "\xC3\xB4" }, { "ugrave", "\xC3\xB9" }, { "ucirc", "\xC3\xBB" }, { "icirc", "\xC3\xAE" }, { "euml", "\xC3\xAB" }, { "iuml", "\xC3\xAF" }, { "Eacute", "\xC3\x89" },
		{ "copy", "\xC2\xA9" }, { "euro", "\xE2\x82\xAC" }, { "hellip", "\xE2\x80\xA6" }, { "mdash", "\xE2\x80\x94" }, { "ndash", "\xE2\x80\x93" }, { "laquo", "\xC2\xAB" }, { "raquo", "\xC2\xBB" }, { "rsquo", "\xE2\x80\x99" } };
	Str o;
	for (size_t i = 0; i < s.size (); i++)
	{
		size_t e = s[i] == '&' ? s.find (';', i) : Str::npos;
		if (e == Str::npos || e - i > 10 || e == i + 1) { o += s[i]; continue; }
		Str n = s.substr (i + 1, e - i - 1);
		const char *v = 0;
		for (auto &x : T) if (n == x.n) v = x.v;
		if (v) o += v;
		else if (n[0] == '#')
		{
			unsigned long c = n.size () > 1 && (n[1] == 'x' || n[1] == 'X') ? strtoul (n.c_str () + 2, 0, 16) : strtoul (n.c_str () + 1, 0, 10);
			if (!c || c > 0x10FFFF) { o += s[i]; continue; }
			if (c < 0x80) o += (char) c;
			else if (c < 0x800) { o += (char) (0xC0 | c >> 6); o += (char) (0x80 | (c & 63)); }
			else if (c < 0x10000) { o += (char) (0xE0 | c >> 12); o += (char) (0x80 | (c >> 6 & 63)); o += (char) (0x80 | (c & 63)); }
			else { o += (char) (0xF0 | c >> 18); o += (char) (0x80 | (c >> 12 & 63)); o += (char) (0x80 | (c >> 6 & 63)); o += (char) (0x80 | (c & 63)); }
		}
		else { o += s[i]; continue; }
		i = e;
	}
	return o;
}
Str text_only (const Str &s, size_t a, size_t b)
{
	Str o;
	bool gap = false;
	b = std::min (b, s.size ());
	for (size_t i = a; i < b; i++)
	{
		if (s[i] == '<')
		{
			size_t e = s.compare (i, 4, "<!--") == 0 ? s.find ("-->", i) : s.find ('>', i);
			if (e == Str::npos || e >= b) break;
			i = s[e] == '-' ? e + 2 : e;
			gap = true;
			continue;
		}
		if (blank (s[i])) { gap = true; continue; }
		if (gap && !o.empty ()) o += ' ';
		gap = false;
		o += s[i];
	}
	return entities (o);
}
Lines::Lines (const Str &s) { starts.push_back (0); for (size_t i = 0; i < s.size (); i++) if (s[i] == '\n') starts.push_back (i + 1); }
void Lines::find (size_t at, int *line, int *col) const
{
	size_t k = (size_t) (std::upper_bound (starts.begin (), starts.end (), at) - starts.begin ()) - 1;
	*line = (int) k;
	*col = (int) (at - starts[k]);
}
void line_col (const Str &s, size_t at, int *line, int *col) { Lines (s).find (at, line, col); }

} // namespace ws
