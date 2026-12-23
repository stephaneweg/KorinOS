//
// code.cpp -- un fichier dans l'editeur (code.h)
//
#include "code.h"
#include "markup.h"
#include <algorithm>
#include <string.h>

namespace ws {

static int seq (unsigned char c) { return c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4; }
static bool tail (char c) { return ((unsigned char) c & 0xC0) == 0x80; }

// ---- le texte --------------------------------------------------------------------------------------------------------------------
void Code::set (const Str &text)
{
	lines.clear ();
	m_crlf = text.find ("\r\n") != Str::npos;
	for (Str &l : split (text, '\n')) { if (!l.empty () && l.back () == '\r') l.pop_back (); lines.push_back (l); }
	caret = anchor = Pos ();
	m_edits.clear ();
	m_at = m_saved = 0;
	m_version++;
	m_open = false;
	m_goal = -1;
	m_states.assign (lines.size () + 1, 0);
	m_good = 0;
	m_tokLine = -1;
	// le retrait du fichier
	int tabs = 0, sp = 0, w = 0;
	for (const Str &l : lines)
	{
		if (l.empty ()) continue;
		if (l[0] == '\t') tabs++;
		else if (l[0] == ' ')
		{
			int k = 0;
			while (k < (int) l.size () && l[k] == ' ') k++;
			if (k >= 2 && k < (int) l.size () && l[k] != '*') { sp++; if (!w || k < w) w = k; }
		}
	}
	spaces = sp > tabs;
	unit = w == 2 || w == 3 || w == 8 ? w : 4;
}
Str Code::plain () const { Str o; for (size_t i = 0; i < lines.size (); i++) { if (i) o += '\n'; o += lines[i]; } return o; }
Str Code::text () const { return m_crlf ? replaced (plain (), "\n", "\r\n") : plain (); }
void Code::changed (int line)
{
	m_version++;
	m_states.resize (lines.size () + 1, 0);
	m_good = std::min (m_good, line);
	m_tokLine = -1;
}
int Code::state (int line)
{
	std::vector<Tok> t;
	for (; m_good < line; m_good++) m_states[(size_t) m_good + 1] = lex_line (lang, m_states[(size_t) m_good], lines[(size_t) m_good], t);
	return m_states[(size_t) line];
}
const std::vector<Tok> &Code::toks (int line)
{
	if (m_tokLine != line) { lex_line (lang, state (line), lines[(size_t) line], m_toks); m_tokLine = line; }
	return m_toks;
}
Lang Code::here () { return lang_in (lang, state (caret.line), lines[(size_t) caret.line], caret.col); }

// ---- des places --------------------------------------------------------------------------------------------------------------------
Pos Code::clamp (Pos p) const
{
	p.line = std::max (0, std::min (p.line, (int) lines.size () - 1));
	const Str &l = lines[(size_t) p.line];
	p.col = std::max (0, std::min (p.col, (int) l.size ()));
	while (p.col > 0 && p.col < (int) l.size () && tail (l[(size_t) p.col])) p.col--;
	return p;
}
void Code::go (Pos p, bool keep) { caret = clamp (p); if (!keep) anchor = caret; m_goal = -1; m_open = false; }
static int kind (unsigned char c) { return c == ' ' || c == '\t' ? 0 : ident_char (c) && c != '-' ? 1 : 2; }
void Code::left (bool word, bool keep)
{
	if (!keep && !word && selected ()) { go (from (), false); return; }
	Pos p = caret;
	if (!p.col) { if (p.line) { p.line--; p.col = (int) lines[(size_t) p.line].size (); } }
	else
	{
		const Str &l = lines[(size_t) p.line];
		if (word)
		{
			while (p.col && kind ((unsigned char) l[(size_t) p.col - 1]) == 0) p.col--;
			int k = p.col ? kind ((unsigned char) l[(size_t) p.col - 1]) : 0;
			while (p.col && kind ((unsigned char) l[(size_t) p.col - 1]) == k) p.col--;
		}
		else { p.col--; while (p.col && tail (l[(size_t) p.col])) p.col--; }
	}
	go (p, keep);
}
void Code::right (bool word, bool keep)
{
	if (!keep && !word && selected ()) { go (to (), false); return; }
	Pos p = caret;
	const Str &l = lines[(size_t) p.line];
	int n = (int) l.size ();
	if (p.col >= n) { if (p.line + 1 < (int) lines.size ()) { p.line++; p.col = 0; } }
	else if (word)
	{
		int k = kind ((unsigned char) l[(size_t) p.col]);
		while (p.col < n && kind ((unsigned char) l[(size_t) p.col]) == k) p.col++;
		while (p.col < n && kind ((unsigned char) l[(size_t) p.col]) == 0) p.col++;
	}
	else p.col += seq ((unsigned char) l[(size_t) p.col]);
	go (p, keep);
}
// une case par signe, deux pour les ideogrammes et les emojis
static int width (unsigned c) { return (c >= 0x300 && c < 0x370) || c == 0xFE0F || c == 0x200D ? 0 : (c >= 0x1100 && c < 0x1160) || (c >= 0x2E80 && c < 0xA4D0) || (c >= 0xAC00 && c < 0xD7A4) || (c >= 0xF900 && c < 0xFB00) || (c >= 0xFF00 && c < 0xFF61) || c >= 0x1F300 ? 2 : 1; }
static unsigned code_at (const Str &s, size_t i)
{
	unsigned char c = (unsigned char) s[i];
	int n = seq (c);
	if (n == 1 || i + (size_t) n > s.size ()) return c;
	unsigned v = c & (0xFFu >> (n + 1));
	for (int k = 1; k < n; k++) v = v << 6 | ((unsigned char) s[i + (size_t) k] & 63);
	return v;
}
int Code::cells (int line, int col) const
{
	const Str &l = lines[(size_t) line];
	int x = 0;
	for (int i = 0; i < col && i < (int) l.size (); i += seq ((unsigned char) l[(size_t) i])) x += l[(size_t) i] == '\t' ? tab - x % tab : width (code_at (l, (size_t) i));
	return x;
}
int Code::col_at (int line, int cell) const
{
	const Str &l = lines[(size_t) line];
	int x = 0, i = 0;
	while (i < (int) l.size ())
	{
		int w = l[(size_t) i] == '\t' ? tab - x % tab : width (code_at (l, (size_t) i));
		if (x + w > cell && (x + (w + 1) / 2 > cell || w == 1)) break;
		x += w;
		i += seq ((unsigned char) l[(size_t) i]);
	}
	return std::min (i, (int) l.size ());
}
void Code::vertical (int by, bool keep)
{
	int g = m_goal >= 0 ? m_goal : cells (caret.line, caret.col), l = caret.line + by;
	if (l < 0) { go ({ 0, 0 }, keep); return; }
	if (l >= (int) lines.size ()) { go ({ (int) lines.size () - 1, 1 << 30 }, keep); return; }
	go ({ l, col_at (l, g) }, keep);
	m_goal = g;
}
void Code::home (bool keep)
{
	int k = (int) indent_of (caret.line).size ();
	go ({ caret.line, caret.col == k ? 0 : k }, keep);
}
void Code::end (bool keep) { go ({ caret.line, 1 << 30 }, keep); }
void Code::word_at (Pos p)
{
	p = clamp (p);
	const Str &l = lines[(size_t) p.line];
	int a = p.col, b = p.col, n = (int) l.size ();
	if (a < n && !ident_char ((unsigned char) l[(size_t) a]) && a && ident_char ((unsigned char) l[(size_t) a - 1])) b = --a;
	int k = a < n ? (int) ident_char ((unsigned char) l[(size_t) a]) : 1;
	while (a && (int) ident_char ((unsigned char) l[(size_t) a - 1]) == k && (k || !blank (l[(size_t) a - 1]))) a--;
	while (b < n && (int) ident_char ((unsigned char) l[(size_t) b]) == k && (k || !blank (l[(size_t) b]))) b++;
	go ({ p.line, a }, false);
	go ({ p.line, b }, true);
}
Str Code::word_before (Pos *start) const
{
	const Str &l = lines[(size_t) caret.line];
	int a = caret.col;
	while (a && ident_char ((unsigned char) l[(size_t) a - 1])) a--;
	if (start) *start = { caret.line, a };
	return l.substr ((size_t) a, (size_t) (caret.col - a));
}
Str Code::slice (Pos a, Pos b) const
{
	if (a.line == b.line) return lines[(size_t) a.line].substr ((size_t) a.col, (size_t) (b.col - a.col));
	Str o = lines[(size_t) a.line].substr ((size_t) a.col);
	for (int i = a.line + 1; i < b.line; i++) o += "\n" + lines[(size_t) i];
	return o + "\n" + lines[(size_t) b.line].substr (0, (size_t) b.col);
}
size_t Code::offset (Pos p) const { size_t n = 0; for (int i = 0; i < p.line; i++) n += lines[(size_t) i].size () + 1; return n + (size_t) p.col; }
Pos Code::place (size_t o) const
{
	for (size_t i = 0; i < lines.size (); i++) { if (o <= lines[i].size ()) return { (int) i, (int) o }; o -= lines[i].size () + 1; }
	return { (int) lines.size () - 1, (int) lines.back ().size () };
}
Str Code::indent_of (int line) const { const Str &l = lines[(size_t) line]; size_t k = l.find_first_not_of (" \t"); return k == Str::npos ? l : l.substr (0, k); }

// ---- changer -----------------------------------------------------------------------------------------------------------------------
Pos Code::put (Pos a, Pos b, const Str &s)
{
	Str head = lines[(size_t) a.line].substr (0, (size_t) a.col), foot = lines[(size_t) b.line].substr ((size_t) b.col);
	Strs in = split (s, '\n');
	Pos e = { a.line + (int) in.size () - 1, (int) in.back ().size () + (in.size () == 1 ? a.col : 0) };
	in.front () = head + in.front ();
	in.back () += foot;
	auto at = lines.begin () + a.line;
	int was = b.line - a.line + 1, now = (int) in.size (), same = std::min (was, now);
	for (int i = 0; i < same; i++) at[i] = in[(size_t) i];
	if (was > now) lines.erase (at + now, at + was);
	else if (now > was) lines.insert (at + was, in.begin () + was, in.end ());
	changed (a.line);
	return e;
}
void Code::replace (Pos a, Pos b, const Str &s0, bool own)
{
	Str s = replaced (s0, "\r", "");
	a = clamp (a); b = clamp (b);
	if (b < a) std::swap (a, b);
	Edit e;
	e.at = a; e.end = b; e.was = slice (a, b); e.now = s; e.caret = caret; e.anchor = anchor;
	e.open = !own;
	if (e.was == s) return;
	if (m_edits.size () > m_at) { m_edits.resize (m_at); if (m_saved > m_at) m_saved = (size_t) -1; }
	e.after = put (a, b, s);
	caret = anchor = e.after;
	m_goal = -1;
	m_edits.push_back (e);
	m_at++;
	if (own) m_open = false;
}
void Code::insert (const Str &s) { replace (from (), to (), s); }
bool Code::undo ()
{
	if (!m_at) return false;
	for (;;)
	{
		const Edit &e = m_edits[--m_at];
		put (e.at, e.after, e.was);
		caret = e.caret; anchor = e.anchor;
		if (!e.open || !m_at) break;
	}
	m_open = false; m_goal = -1;
	return true;
}
bool Code::redo ()
{
	if (m_at >= m_edits.size ()) return false;
	do { const Edit &e = m_edits[m_at++]; caret = anchor = put (e.at, e.end, e.now); } while (m_at < m_edits.size () && m_edits[m_at].open);
	m_open = false; m_goal = -1;
	return true;
}
static char pair_of (char c) { return c == '(' ? ')' : c == '[' ? ']' : c == '{' ? '}' : c == '"' || c == '\'' || c == '`' ? c : 0; }
void Code::type (const Str &ch)
{
	const char c = ch[0];
	const bool one = ch.size () == 1;
	const Lang in = here ();
	// une selection dans une paire : l'entourer
	if (selected () && one && pair_of (c) && lang != L_TEXT && lang != L_MD)
	{
		Str s = selection ();
		Pos a = from ();
		replace (a, to (), c + s + pair_of (c));
		Pos z = clamp ({ caret.line, caret.col - 1 });
		go ({ a.line, a.col + 1 }, false);
		go (z, true);
		return;
	}
	const bool glue = m_open && !selected () && m_last == (blank (c) ? "s" : "w");
	const Str &l = lines[(size_t) caret.line];
	const char next = caret.col < (int) l.size () ? l[(size_t) caret.col] : 0;
	// « = » a deja mis les guillemets : celui que l'on tape par habitude ne compte pas
	if (one && (c == '"' || c == '\'') && m_last == "q" && m_open && next == '"') { m_last = ""; return; }
	// l'accolade du bloc qu'Entree vient d'ouvrir est deja sur la ligne suivante
	if (!selected () && one && c == '}' && lang != L_TEXT && lang != L_MD && trim (l).empty () && caret.line + 1 < (int) lines.size () && trim (lines[(size_t) caret.line + 1])[0] == '}')
	{
		int d = 0;
		for (const Str &x : lines) for (char q : x) d += q == '{' ? 1 : q == '}' ? -1 : 0;
		if (!d) { int k = caret.line; size_t e = lines[(size_t) k + 1].find ('}'); replace ({ k, 0 }, { k + 1, 0 }, ""); go ({ k, (int) e + 1 }, false); return; }
	}
	// le signe fermant est deja la : passer dessus
	if (!selected () && one && next == c && (strchr (")]}", c) || ((c == '"' || c == '\'') && lang != L_TEXT && lang != L_MD) || (c == '>' && lang == L_HTML && in == L_HTML))) { go ({ caret.line, caret.col + 1 }, false); return; }
	replace (from (), to (), ch, !glue);
	m_open = true;
	m_last = blank (c) ? "s" : "w";
	if (!one || lang == L_TEXT || lang == L_MD) return;
	const bool room = !next || blank (next) || strchr (")]}>,;</", next);
	const char before = caret.col > 1 ? lines[(size_t) caret.line][(size_t) caret.col - 2] : 0;
	Pos p = caret;
	if (lang == L_HTML && in == L_HTML)
	{
		bool inTag = (lex_line (lang, state (p.line), lines[(size_t) p.line].substr (0, (size_t) p.col - 1), m_toks) & 15) == 2;
		m_tokLine = -1;
		if (c == '=' && inTag && ident_char ((unsigned char) before) && room) { replace (p, p, "\"\"", false); caret = anchor = { p.line, p.col + 1 }; m_last = "q"; return; }
		if (c == '"' && inTag && room && before == '=') { replace (p, p, "\"", false); caret = anchor = p; return; }
		if (c == '>' && before != '/' && before != '-')
		{
			Str t = plain ();
			size_t o = offset (p);
			std::vector<Tag> v;
			parse_tags (t.substr (0, o), v);
			if (!v.empty () && v.back ().end == o && !v.back ().shut && !v.back ().self && !is_void (v.back ().name) && t.compare (o, 2 + v.back ().name.size (), "</" + v.back ().name) != 0)
			{ replace (p, p, "</" + v.back ().name + ">", false); caret = anchor = p; }
			return;
		}
		if (c == '/' && before == '<')
		{
			Strs st = open_tags (plain (), offset ({ p.line, p.col - 2 }));
			if (!st.empty ()) replace (p, p, st.back () + (next == '>' ? "" : ">"), false);
			return;
		}
		return;
	}
	if (pair_of (c) && room && !(c == '\'' && ident_char ((unsigned char) before)) && !((c == '"' || c == '\'' || c == '`') && before == c))
	{
		replace (p, p, Str (1, pair_of (c)), false);
		caret = anchor = p;
		return;
	}
	// l'accolade qui ferme un bloc revient sous son debut
	if (c == '}' && trim (lines[(size_t) p.line]) == "}")
	{
		int d = 0;
		for (int i = p.line - 1; i >= 0; i--)
		{
			for (size_t k = lines[(size_t) i].size (); k-- > 0; ) { char x = lines[(size_t) i][k]; if (x == '}') d++; else if (x == '{' && d-- == 0) { replace ({ p.line, 0 }, p, indent_of (i) + "}", false); return; } }
		}
	}
}
void Code::enter ()
{
	Pos p = from ();
	const Str l = lines[(size_t) p.line];
	Str in = indent_of (p.line);
	if ((int) in.size () > p.col) in.resize ((size_t) p.col);
	Str head = trim (l.substr (0, (size_t) p.col)), foot = trim (l.substr ((size_t) to ().col > l.size () ? l.size () : (size_t) to ().col));
	char a = head.empty () ? 0 : head.back (), b = foot.empty () ? 0 : foot[0];
	bool deeper = a == '{' || a == '(' || a == '[', split = deeper && b == (a == '{' ? '}' : a == '(' ? ')' : ']');
	if (lang == L_HTML && a == '>' && !selected () && here () == L_HTML)
	{
		std::vector<Tag> v;
		parse_tags (l.substr (0, (size_t) p.col), v);
		size_t e = l.find_last_not_of (" \t", (size_t) p.col - 1);
		if (!v.empty () && v.back ().end == e + 1 && !v.back ().shut && !v.back ().self && !is_void (v.back ().name) && v.back ().name != "html")
		{ deeper = true; split = begins (foot, ("</" + v.back ().name).c_str ()); }
	}
	replace (p, to (), "\n" + in + (deeper ? one_indent () : Str ()));
	if (split) { Pos c = caret; replace (c, c, "\n" + in, false); caret = anchor = c; }
}
void Code::erase (bool ahead, bool word)
{
	if (selected ()) { replace (from (), to (), ""); return; }
	Pos a = caret, b = caret;
	const Str &l = lines[(size_t) a.line];
	if (!ahead && !word && a.col > 0 && a.col < (int) l.size () && lang != L_TEXT && lang != L_MD && pair_of (l[(size_t) a.col - 1]) && pair_of (l[(size_t) a.col - 1]) == l[(size_t) a.col])
	{ replace ({ a.line, a.col - 1 }, { a.line, a.col + 1 }, ""); return; }
	const bool glue = m_open && m_last == "d";
	// dans le retrait fait d'espaces : un retrait d'un coup
	if (!ahead && !word && spaces && a.col >= unit && a.col <= (int) indent_of (a.line).size () && a.col % unit == 0) a.col -= unit;
	else
	{
		Pos c = caret, k = anchor;
		if (ahead) right (word, false); else left (word, false);
		(ahead ? b : a) = caret;
		caret = c; anchor = k;
	}
	if (a == b) return;
	replace (a, b, "", !glue);
	m_open = true;
	m_last = "d";
}
void Code::indent (int by)
{
	Pos a = from (), b = to (), c = caret, k = anchor;
	if (by > 0 && a.line == b.line) { insert (spaces ? Str ((size_t) (unit - cells (a.line, a.col) % unit), ' ') : Str ("\t")); return; }
	int last = b.line > a.line && !b.col ? b.line - 1 : b.line;
	bool first = true;
	for (int i = a.line; i <= last; i++)
	{
		int d = 0;
		if (by > 0) { if (lines[(size_t) i].empty ()) continue; d = (int) one_indent ().size (); replace ({ i, 0 }, { i, 0 }, one_indent (), first); }
		else
		{
			const Str &l = lines[(size_t) i];
			int n = 0;
			if (!l.empty () && l[0] == '\t') n = 1;
			else while (n < unit && n < (int) l.size () && l[(size_t) n] == ' ') n++;
			if (!n) continue;
			d = -n;
			replace ({ i, 0 }, { i, n }, "", first);
		}
		first = false;
		if (c.line == i) c.col = std::max (0, c.col + d);
		if (k.line == i && (k.col || by < 0)) k.col = std::max (0, k.col + d);
	}
	caret = clamp (c); anchor = clamp (k);
}
void Code::move_lines (int by)
{
	Pos a = from (), b = to ();
	int l0 = a.line, l1 = b.line > a.line && !b.col ? b.line - 1 : b.line;
	if ((by < 0 && !l0) || (by > 0 && l1 + 1 >= (int) lines.size ())) return;
	Pos c = caret, k = anchor;
	Str block = slice ({ l0, 0 }, { l1, (int) lines[(size_t) l1].size () });
	if (by < 0) replace ({ l0 - 1, 0 }, { l1, 1 << 30 }, block + "\n" + lines[(size_t) l0 - 1]);
	else replace ({ l0, 0 }, { l1 + 1, 1 << 30 }, lines[(size_t) l1 + 1] + "\n" + block);
	c.line += by; k.line += by;
	caret = clamp (c); anchor = clamp (k);
}
void Code::copy_lines ()
{
	int l0 = from ().line, l1 = to ().line;
	Pos c = caret, k = anchor;
	Str block = slice ({ l0, 0 }, { l1, (int) lines[(size_t) l1].size () });
	replace ({ l1, 1 << 30 }, { l1, 1 << 30 }, "\n" + block);
	c.line += l1 - l0 + 1; k.line += l1 - l0 + 1;
	caret = clamp (c); anchor = clamp (k);
}
void Code::drop_lines ()
{
	int l0 = from ().line, l1 = to ().line, col = caret.col;
	if (l1 + 1 < (int) lines.size ()) replace ({ l0, 0 }, { l1 + 1, 0 }, "");
	else if (l0) replace ({ l0 - 1, 1 << 30 }, { l1, 1 << 30 }, "");
	else replace ({ 0, 0 }, { l1, 1 << 30 }, "");
	go ({ l0, col }, false);
}
void Code::comment ()
{
	const Lang in = lang_in (lang, state (from ().line), lines[(size_t) from ().line], (int) indent_of (from ().line).size ());
	const char *line = in == L_JS || in == L_JSON ? "//" : in == L_SQL ? "--" : in == L_INI ? "#" : 0, *a = in == L_CSS ? "/*" : "<!--", *z = in == L_CSS ? "*/" : "-->";
	if (in == L_TEXT) return;
	int l0 = from ().line, l1 = to ().line;
	if (l1 > l0 && !to ().col) l1--;
	Pos c = caret, k = anchor;
	bool all = true, any = false;
	for (int i = l0; i <= l1; i++) { Str t = trim (lines[(size_t) i]); if (t.empty ()) continue; any = true; if (!begins (t, line ? line : a) || (!line && !ends (t, z))) all = false; }
	if (!any) return;
	Str o;
	size_t least = 1000;
	for (int i = l0; i <= l1; i++) if (!trim (lines[(size_t) i]).empty ()) least = std::min (least, indent_of (i).size ());
	for (int i = l0; i <= l1; i++)
	{
		Str l = lines[(size_t) i];
		if (!trim (l).empty ())
		{
			size_t n = all ? indent_of (i).size () : least;
			if (all)
			{
				size_t m = strlen (line ? line : a);
				if (l.size () > n + m && l[n + m] == ' ') m++;
				l.erase (n, m);
				if (!line) { size_t e = l.rfind (z); if (e != Str::npos) { l.erase (e, strlen (z)); while (!l.empty () && l.back () == ' ') l.pop_back (); } }
			}
			else { l.insert (n, Str (line ? line : a) + " "); if (!line) l += Str (" ") + z; }
		}
		o += (i > l0 ? "\n" : "") + l;
	}
	replace ({ l0, 0 }, { l1, 1 << 30 }, o);
	caret = clamp (c); anchor = clamp (k);
}
bool tag_shuts (const Str &open, const Str &next);
void Code::format ()
{
	if (lang != L_HTML && lang != L_CSS && lang != L_JS && lang != L_JSON) return;
	Str o;
	int depth = 0;						// accolades, dans le CSS et le JavaScript
	Strs tags;						// les balises ouvertes qui comptent
	int st = 0, base = 0;
	bool keep = false;					// <pre>, <textarea>, un commentaire : tel quel
	std::vector<Tok> t;
	for (size_t i = 0; i < lines.size (); i++)
	{
		const Str l = trim (lines[i]);
		const int mode = st & 15;
		const bool sub = lang != L_HTML || mode == 5 || mode == 6;	// (H_SCRIPT, H_STYLE)
		const bool com = lang == L_HTML ? mode == 1 || mode == 7 || (sub && (st >> 6 & 1)) || (mode == 5 && (st >> 6 & 3)) : lang == L_CSS ? st & 1 : st != 0;
		const bool tagGoesOn = lang == L_HTML && mode >= 2 && mode <= 4;
		int now = sub ? base + depth : (int) tags.size ();
		int next = lex_line (lang, st, lines[i], t);
		if (com || keep) o += lines[i];
		else if (!l.empty ())
		{
			if (sub && !(lang == L_HTML && begins (l, "</"))) { size_t k = 0; int up = 0; while (k < l.size () && strchr ("})]", l[k])) { up++; k++; } now = std::max (base, now - (up ? 1 : 0)); }
			else if (sub) now = (int) tags.size () - 1;
			else if (begins (l, "</")) now--;
			if (tagGoesOn) now++;
			for (int k = 0; k < now; k++) o += one_indent ();
			o += l;
		}
		if (i + 1 < lines.size ()) o += '\n';
		// ce que la ligne ouvre et ferme
		if (sub)
		{
			int d = 0;
			for (const Tok &x : t) if (x.k == T_PUNCT) for (int q = x.at; q < x.at + x.len; q++) { char c = lines[i][(size_t) q]; if (strchr ("{([", c)) d++; else if (strchr ("})]", c)) d--; }
			depth = std::max (0, depth + (d > 1 ? 1 : d < -1 ? -1 : d));
		}
		if (lang == L_HTML)
		{
			for (size_t q = 0; q + 1 < t.size () + 1; q++)
			{
				if (t[q].k != T_TAG) continue;
				Str n = lower (lines[i].substr ((size_t) t[q].at, (size_t) t[q].len));
				bool shut = t[q].at >= 2 && lines[i][(size_t) t[q].at - 1] == '/', self = false;
				for (size_t r = q + 1; r < t.size () && t[r].k != T_TAG; r++) if (t[r].k == T_PUNCT && lines[i].compare ((size_t) t[r].at, 2, "/>") == 0) { self = true; break; }
				if (n == "pre" || n == "textarea") keep = !shut;
				if (n == "html") continue;			// (le document commence a la marge, comme dans les modeles)
				if (shut) { for (size_t k = tags.size (); k-- > 0; ) if (tags[k] == n) { tags.resize (k); break; } }
				else if (!self && !is_void (n)) { while (!tags.empty () && tag_shuts (tags.back (), n)) tags.pop_back (); tags.push_back (n); }
			}
			int m = next & 15;
			if ((m == 5 || m == 6) && mode != m) { depth = 0; base = (int) tags.size (); }
		}
		st = next;
	}
	Pos c = caret;
	replace ({ 0, 0 }, { (int) lines.size () - 1, 1 << 30 }, o);
	go (c, false);
}

// ---- chercher ----------------------------------------------------------------------------------------------------------------------
static size_t find_in (const Str &l, const Str &w, size_t from, bool sc)
{
	if (sc) return l.find (w, from);
	Str a = lower (l), b = lower (w);
	return a.find (b, from);
}
int Code::find (const Str &w, bool sc, bool back, bool move)
{
	if (w.empty ()) return 0;
	const int n = (int) lines.size ();
	Pos s = back ? from () : to ();
	for (int k = 0; k <= n; k++)
	{
		int i = back ? ((s.line - k) % n + n) % n : (s.line + k) % n;
		const Str &l = lines[(size_t) i];
		size_t best = Str::npos;
		if (!back) { best = find_in (l, w, k ? 0 : (size_t) s.col, sc); if (k == n && best != Str::npos && (int) best >= s.col) best = Str::npos; }
		else for (size_t q = 0; (q = find_in (l, w, q, sc)) != Str::npos; q++) if (k || (int) (q + w.size ()) <= s.col) best = q;
		if (best == Str::npos) continue;
		if (move) { go ({ i, (int) best }, false); go ({ i, (int) (best + w.size ()) }, true); }
		return (back ? i > s.line || k == n : i < s.line || k == n) ? 2 : 1;
	}
	return 0;
}
int Code::count (const Str &w, bool sc) const
{
	int n = 0;
	if (!w.empty ()) for (const Str &l : lines) for (size_t q = 0; (q = find_in (l, w, q, sc)) != Str::npos; q += w.size ()) n++;
	return n;
}
int Code::replace_all (const Str &w, const Str &with, bool sc)
{
	int n = 0;
	if (w.empty ()) return 0;
	Pos c = caret;
	Str o;
	for (size_t i = 0; i < lines.size (); i++)
	{
		size_t a = 0;
		for (size_t q; (q = find_in (lines[i], w, a, sc)) != Str::npos; a = q + w.size ()) { o += lines[i].substr (a, q - a) + with; n++; }
		o += lines[i].substr (a) + (i + 1 < lines.size () ? "\n" : "");
	}
	if (n) { replace ({ 0, 0 }, { (int) lines.size () - 1, 1 << 30 }, o); go (c, false); }
	return n;
}

} // namespace ws
