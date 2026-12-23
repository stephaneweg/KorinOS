//
// md.cpp -- lire et ecrire une ligne de Markdown (md.h)
//
#include "md.h"
#include <ctype.h>

namespace ms {

void even_spaces (const Str &s, Str &st)
{
	for (size_t i = 0; i < s.size (); )
	{
		if (s[i] != ' ') { i++; continue; }
		size_t e = i;
		while (e < s.size () && s[e] == ' ') e++;
		char c = i && e < s.size () ? (char) (st[i - 1] & st[e]) : 0;
		for (; i < e; i++) st[i] = c;
	}
}
static bool is_rule (const Str &s, size_t p)
{
	char c = p < s.size () ? s[p] : 0;
	if (c != '*' && c != '-' && c != '_') return false;
	int n = 0;
	for (; p < s.size (); p++) if (s[p] == c) n++; else if (s[p] != ' ') return false;
	return n >= 3;
}
void parse_line (const Str &src, Shape &l)
{
	l = Shape ();
	const size_t n = src.size ();
	size_t p = 0, i;
	while (p < n && (src[p] == ' ' || src[p] == '\t')) { l.indent += src[p] == '\t' ? 4 : 1; p++; }
	auto gap = [&] (size_t k) { return k >= n || src[k] == ' '; };
	auto take = [&] (int kind, size_t k) { l.kind = kind; l.start = (int) (k < n ? k + 1 : k); };	// (une seule espace apres le signe)
	if (is_rule (src, p)) { l.kind = BK_RULE; l.start = (int) n; return; }
	if (p < n && src[p] == '#')
	{
		for (i = p; i < n && src[i] == '#'; i++) ;
		if (i - p <= 6 && i < n && src[i] == ' ') { take (BK_HEAD, i); l.num = (int) (i - p); }
	}
	else if (p < n && src[p] == '>')
	{
		l.kind = BK_QUOTE;
		for (i = p; i < n && src[i] == '>'; ) { l.depth++; i++; if (i < n && src[i] == ' ') i++; }
		l.start = (int) i;
	}
	else if (p < n && (src[p] == '-' || src[p] == '*' || src[p] == '+') && gap (p + 1)) take (BK_BULLET, p + 1);
	else
	{
		for (i = p; i < n && isdigit ((unsigned char) src[i]); i++) ;
		if (i > p && i - p <= 3 && i < n && (src[i] == '.' || src[i] == ')') && gap (i + 1)) { take (BK_NUMBER, i + 1); l.num = atoi (src.c_str () + p); }
	}

	// le texte : des marques possibles, qui n'en sont que par deux
	struct Mark { size_t at; int n, bit; size_t text; bool used; };
	std::vector<Mark> m;
	size_t plainLen = 0;
	for (i = (size_t) l.start; i < n; )
	{
		if (src[i] == '\\' && i + 1 < n && ispunct ((unsigned char) src[i + 1])) { i += 2; plainLen++; continue; }
		bool two = i + 1 < n && src[i + 1] == src[i];
		if (src[i] == '*') { m.push_back ({ i, two ? 2 : 1, two ? PS_BOLD : PS_ITALIC, plainLen, false }); i += two ? 2 : 1; continue; }
		if (src[i] == '~' && two) { m.push_back ({ i, 2, PS_STRIKE, plainLen, false }); i += 2; continue; }
		i++; plainLen++;
	}
	int open[8] = { -1, -1, -1, -1, -1, -1, -1, -1 };
	for (size_t k = 0; k < m.size (); k++)
	{
		int &o = open[m[k].bit];
		size_t e = m[k].at + (size_t) m[k].n;
		if (o < 0) { if (e < n && src[e] != ' ') o = (int) k; }
		else if (m[(size_t) o].text != m[k].text) { m[(size_t) o].used = m[k].used = true; o = -1; }
		else o = -1;							// (rien entre les deux : ce sont des etoiles)
	}
	int now = 0;
	size_t k = 0;
	auto put = [&] (size_t c, size_t a, size_t b) { l.s += src[c]; l.st += (char) now; l.a.push_back ((int) a); l.b.push_back ((int) b); };
	for (i = (size_t) l.start; i < n; )
	{
		if (k < m.size () && m[k].at == i)
		{
			if (m[k].used) now ^= m[k].bit; else for (int j = 0; j < m[k].n; j++) put (i + (size_t) j, i + (size_t) j, i + (size_t) j + 1);
			i += (size_t) m[k++].n;
			continue;
		}
		if (src[i] == '\\' && i + 1 < n && ispunct ((unsigned char) src[i + 1])) { put (i + 1, i, i + 2); i += 2; continue; }
		put (i, i, i + 1);
		i++;
	}
	even_spaces (l.s, l.st);
}

Str write_line (int kind, int depth, int num, const Str &s, const Str &st)
{
	if (kind == BK_RULE) return "***";
	Str head = kind == BK_HEAD ? Str ((size_t) (num < 1 || num > 6 ? (int) HEAD_LEVEL : num), '#') + " " : Str (), o;
	if (kind == BK_QUOTE) { head = Str ((size_t) (depth < 1 ? 1 : depth), '>') + " "; }
	if (is_list (kind)) head = Str ((size_t) depth * 4, ' ') + (kind == BK_BULLET ? Str ("-") : std::to_string (num < 1 ? 1 : num) + ".") + " ";
	int now = 0;
	for (size_t i = 0; i <= s.size (); i++)
	{
		int to = i < s.size () ? st[i] & 7 : 0, d = now ^ to;
		if (d & PS_STRIKE & now) o += "~~";
		if (d & PS_BOLD) o += "**";
		if (d & PS_ITALIC) o += "*";
		if (d & PS_STRIKE & to) o += "~~";
		now = to;
		if (i == s.size ()) break;
		if (s[i] == '*' || s[i] == '\\' || s[i] == '~') o += '\\';
		o += s[i];
	}
	// un texte qui aurait l'air d'une puce, d'un titre... : son premier signe est garde tel quel
	Shape l;
	parse_line (head + o, l);
	if (l.kind != kind || (kind == BK_QUOTE && l.depth != (depth < 1 ? 1 : depth)))
	{
		size_t k = 0;
		while (k < o.size () && (o[k] == ' ' || o[k] == '\t' || isdigit ((unsigned char) o[k]))) k++;
		if (k < o.size ()) o.insert (k, "\\");
	}
	return head + o;
}
Str plain_text (const Str &md)
{
	Str o;
	bool more = false;
	for (const Str &x : split (md, '\n')) { Shape l; parse_line (x, l); if (more) o += '\n'; o += l.s; more = true; }
	return o;
}
Str bare (const Str &q)
{
	Str o;
	for (char c : q) if (c != '*' && c != '\\' && c != '~') o += c;
	return o;
}
bool find_bare (const Str &md, const Str &quote, size_t *at, size_t *len)
{
	size_t k = md.find (quote);
	if (quote.empty ()) return false;
	if (k != Str::npos) { *at = k; *len = quote.size (); return true; }
	Str t, q = bare (quote);
	std::vector<size_t> a, b;
	size_t base = 0;
	for (const Str &x : split (md, '\n'))
	{
		Shape l;
		parse_line (x, l);
		if (base) { t += '\n'; a.push_back (base - 1); b.push_back (base); }
		for (size_t i = 0; i < l.s.size (); i++) if (l.s[i] != '*' && l.s[i] != '\\' && l.s[i] != '~') { t += l.s[i]; a.push_back (base + (size_t) l.a[i]); b.push_back (base + (size_t) l.b[i]); }
		base += x.size () + 1;
	}
	k = q.empty () ? Str::npos : t.find (q);
	if (k == Str::npos) return false;
	*at = a[k];
	*len = b[k + q.size () - 1] - a[k];
	return true;
}

} // namespace ms
