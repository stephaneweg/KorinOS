//
// import.cpp -- les lignes des fichiers, leurs genres, le roman qui en sort (import.h)
//
#include "import.h"
#include "md.h"
#include <algorithm>
#include <dirent.h>
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <sys/stat.h>

namespace ms {

static Str ext_of (const Str &p)
{
	size_t d = p.rfind ('.'), s = p.rfind ('/');
	if (d == Str::npos || (s != Str::npos && d < s)) return "";
	Str e = p.substr (d + 1);
	for (char &c : e) if (c >= 'A' && c <= 'Z') c += 32;
	return e;
}
static Str base_of (const Str &p) { size_t s = p.rfind ('/'); return s == Str::npos ? p : p.substr (s + 1); }
bool importable (const Str &p) { Str e = ext_of (p); return e == "md" || e == "markdown" || e == "txt"; }

static bool digit (char c) { return c >= '0' && c <= '9'; }
static bool natural_less (const Str &a, const Str &b)
{
	Str x = fold (a), y = fold (b);
	size_t i = 0, j = 0;
	while (i < x.size () && j < y.size ())
	{
		if (digit (x[i]) && digit (y[j]))
		{
			while (i < x.size () && x[i] == '0') i++;
			while (j < y.size () && y[j] == '0') j++;
			size_t p = i, q = j;
			while (p < x.size () && digit (x[p])) p++;
			while (q < y.size () && digit (y[q])) q++;
			if (p - i != q - j) return p - i < q - j;
			int c = x.compare (i, p - i, y, j, q - j);
			if (c) return c < 0;
			i = p; j = q;
			continue;
		}
		if (x[i] != y[j]) return (unsigned char) x[i] < (unsigned char) y[j];
		i++; j++;
	}
	return x.size () - i < y.size () - j;
}
// ---- ce que disent les noms ------------------------------------------------------------------------------------------------------
static const char *const W_BOOK[] = { "tome", "livre", "book", "volume", "vol", 0 }, *const W_PART[] = { "partie", "part", 0 },
	*const W_CHAPTER[] = { "chapitre", "chapter", "chap", "ch", 0 };
static int number_of (const Str &w)					// 3, III, trois ; 0 : pas un nombre
{
	static const char *const N[] = { "un", "deux", "trois", "quatre", "cinq", "six", "sept", "huit", "neuf", "dix" }, *const E[] = { "one", "two", "three", "four", "five", "six", "seven", "eight", "nine", "ten" };
	if (w.empty ()) return 0;
	bool num = true, rom = true;
	for (char c : w) { if (!digit (c)) num = false; if (!strchr ("ivxl", c)) rom = false; }
	if (num) return atoi (w.c_str ());
	for (int i = 0; i < 10; i++) if (w == N[i] || w == E[i]) return i + 1;
	if (!rom) return 0;
	int v = 0, last = 0;
	for (size_t i = w.size (); i-- > 0; ) { int x = w[i] == 'i' ? 1 : w[i] == 'v' ? 5 : w[i] == 'x' ? 10 : 50; if (x < last) v -= x; else { v += x; last = x; } }
	return v;
}
// « Tome 2 : La breche », « tome-2-la-breche » -> 2, et ou commence « La breche » ; 0 : ce n'est pas dit
static int ranked (const Str &s, const char *const *words, size_t *rest = 0)
{
	std::vector<int> map;
	Str f = fold (s, &map);
	for (int i = 0; words[i]; i++)
	{
		size_t k = strlen (words[i]);
		if (f.compare (0, k, words[i]) != 0) continue;
		size_t a = k;
		while (a < f.size () && strchr (" -_.", f[a])) a++;
		if (a == k && !(a < f.size () && digit (f[a]))) continue;
		size_t e = a;
		if (e < f.size () && digit (f[e])) while (e < f.size () && digit (f[e])) e++;
		else while (e < f.size () && f[e] >= 'a' && f[e] <= 'z') e++;
		int n = number_of (f.substr (a, e - a));
		if (!n) continue;
		if (rest)
		{
			size_t b = (size_t) map[e];
			for (;;)
			{
				if (b < s.size () && strchr (" -_.:,", s[b])) b++;
				else if (s.compare (b, 3, "\xE2\x80\x94") == 0 || s.compare (b, 3, "\xE2\x80\x93") == 0) b += 3;
				else if (s.compare (b, 2, "\xC2\xA0") == 0) b += 2;
				else break;
			}
			*rest = b;
		}
		return n;
	}
	return 0;
}
static int any_rank (const Str &s, int *kind)
{
	const char *const *const W[] = { W_BOOK, W_PART, W_CHAPTER };
	for (*kind = 0; *kind < 3; ++*kind) if (int n = ranked (s, W[*kind])) return n;
	return 0;
}
static bool rank_less (const Str &a, const Str &b)			// « Livre IX » apres « Livre V », « Tome trois » apres « Tome deux »
{
	int x, y, n = any_rank (a, &x), m = any_rank (b, &y);
	return n && m && x == y && n != m ? n < m : natural_less (a, b);
}
static void walk (const Str &dir, std::vector<Str> &paths, int depth)
{
	DIR *d = opendir (dir.c_str ());
	if (!d) return;
	std::vector<std::pair<Str, bool> > v;				// (nom, dossier)
	const Str base = dir.back () == '/' ? dir : dir + "/";
	while (struct dirent *e = readdir (d))
	{
		Str n = e->d_name;
		if (n[0] == '.') continue;				// (.git, .obsidian...)
		struct stat st;
		if (stat ((base + n).c_str (), &st) != 0) continue;
		if (S_ISDIR (st.st_mode)) { if (depth < 8) v.push_back ({ n, true }); }
		else if (importable (n)) v.push_back ({ n, false });
	}
	closedir (d);
	std::sort (v.begin (), v.end (), [] (auto &a, auto &b) { return rank_less (a.first, b.first); });
	for (auto &x : v)
	{
		if (paths.size () >= 3000) return;
		if (x.second) walk (base + x.first, paths, depth + 1); else paths.push_back (base + x.first);
	}
}
void list_folder (const Str &dir, std::vector<Str> &paths) { walk (dir, paths, 0); }

// un nom de fichier ou de dossier -> un titre : « 03-la-crue.md » -> « La crue »
static Str pretty (const Str &file, bool ext)
{
	Str t = ext ? file.substr (0, file.rfind ('.')) : file;
	size_t a = 0;
	while (a < t.size () && digit (t[a])) a++;
	size_t b = a;
	while (b < t.size () && strchr (" -_.", t[b])) b++;
	if (a && b > a && b < t.size ()) t = t.substr (b);
	if (t.find (' ') == Str::npos)
	{
		for (char &c : t) if (c == '_' || c == '-') c = ' ';
		if (!t.empty () && t[0] >= 'a' && t[0] <= 'z') t[0] -= 32;
	}
	t = trim (t);
	return t.empty () ? file : t;
}
static bool one_of (const Str &w, std::initializer_list<const char *> l) { for (const char *x : l) if (w == x) return true; return false; }
static int guess_use (const Source &f)
{
	for (const Str &d : f.dirs)
	{
		Str w = fold (d);
		size_t a = 0;
		while (a < w.size () && (digit (w[a]) || strchr (" -_.", w[a]))) a++;
		w = w.substr (a);
		if (one_of (w, { "personnages", "personnage", "characters", "character", "people" })) return US_PERSON;
		if (one_of (w, { "lieux", "lieu", "places", "locations", "settings" })) return US_PLACE;
		if (one_of (w, { "notes", "note", "archive", "archives", "recherches", "research", "docs", "doc", "fiches", "templates", "removed", "corbeille", "trash", "node_modules" })) return US_SKIP;
	}
	Str w = fold (f.name.substr (0, f.name.rfind ('.')));
	return one_of (w, { "readme", "lisezmoi", "license", "licence", "changelog", "contributing", "agents", "claude", "todo", "notes", "synopsis", "sommaire", "summary", "index" }) ? US_SKIP : US_TEXT;
}

// ---- le genre d'une ligne -----------------------------------------------------------------------------------------------------
static bool is_sep (const Str &l)
{
	int marks = 0;
	char m = 0;
	for (char c : l)
	{
		if (c == ' ' || c == '\t') continue;
		if (c != '*' && c != '-' && c != '_' && c != '#' && c != '~') return false;
		if (m && c != m) return false;
		m = c; marks++;
	}
	return m == '#' ? marks == 1 : marks >= 3;
}
// « Chapitre 3 », « CHAPITRE IV : La cle », « Prologue » : seul sur sa ligne, court
static bool is_chapter_line (const Str &l)
{
	if (l.size () > 80) return false;
	Str f = fold (l);
	for (const char *w : { "prologue", "epilogue" }) if (f == w) return true;
	size_t k = f.compare (0, 9, "chapitre ") == 0 ? 9 : f.compare (0, 8, "chapter ") == 0 ? 8 : 0;
	if (!k) return false;
	size_t e = k;
	while (e < f.size () && f[e] != ' ' && f[e] != ':' && f[e] != '.' && f[e] != '-') e++;
	Str n = f.substr (k, e - k);
	if (n.empty ()) return false;
	bool num = true, rom = true;
	for (char c : n) { if (!digit (c)) num = false; if (!strchr ("ivxlc", c)) rom = false; }
	if (num || rom) return true;
	for (const char *w : { "un", "deux", "trois", "quatre", "cinq", "six", "sept", "huit", "neuf", "dix", "onze", "douze", "treize", "quatorze",
		"quinze", "seize", "dix-sept", "vingt", "premier", "one", "two", "three", "four", "five", "seven", "eight", "nine", "ten" })
		if (n == w) return true;
	return false;
}
static int kind_of (const Str &raw, bool md, bool afterBlank)
{
	Str l = trim (raw);
	if (l.empty ()) return LK_BLANK;
	if (is_sep (l)) return LK_SEP;
	if (md)
	{
		int h = 0;
		while (h < (int) l.size () && l[h] == '#') h++;
		if (h >= 1 && h <= 6 && h < (int) l.size () && (l[h] == ' ' || l[h] == '\t')) return h == 1 ? LK_H1 : h == 2 ? LK_H2 : h == 3 ? LK_H3 : LK_H4;
		if (l.compare (0, 2, "![") == 0) return LK_IMAGE;
		if (l[0] == '|' && l.find ('|', 1) != Str::npos) return LK_TABLE;
		if (l[0] == '<' && l.size () > 2 && l.back () == '>' && (l[1] == '/' || l[1] == '!' || ((l[1] | 32) >= 'a' && (l[1] | 32) <= 'z'))) return LK_HTML;
	}
	if (afterBlank && is_chapter_line (l)) return LK_CHAPTER;
	return LK_TEXT;
}
// Windows-1252 -> UTF-8 : un vieux .txt
static bool valid_utf8 (const Str &s)
{
	for (size_t i = 0; i < s.size (); )
	{
		unsigned char c = (unsigned char) s[i];
		int n = c < 0x80 ? 0 : c >= 0xC2 && c < 0xE0 ? 1 : c >= 0xE0 && c < 0xF0 ? 2 : c >= 0xF0 && c < 0xF5 ? 3 : -1;
		if (n < 0 || i + n >= s.size () + (n == 0)) return false;
		for (int k = 1; k <= n; k++) if (((unsigned char) s[i + k] & 0xC0) != 0x80) return false;
		i += n + 1;
	}
	return true;
}
static void add_utf8 (Str &o, unsigned u)
{
	if (u < 0x80) o += (char) u;
	else if (u < 0x800) { o += (char) (0xC0 | u >> 6); o += (char) (0x80 | (u & 63)); }
	else { o += (char) (0xE0 | u >> 12); o += (char) (0x80 | (u >> 6 & 63)); o += (char) (0x80 | (u & 63)); }
}
static Str to_utf8 (const Str &s)
{
	static const unsigned short W[32] = { 0x20AC, 0x20, 0x201A, 0x192, 0x201E, 0x2026, 0x2020, 0x2021, 0x2C6, 0x2030, 0x160, 0x2039, 0x152, 0x20, 0x17D, 0x20,
		0x20, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x2DC, 0x2122, 0x161, 0x203A, 0x153, 0x20, 0x17E, 0x178 };
	Str o;
	size_t a = 0;
	if (s.size () >= 2 && (((unsigned char) s[0] == 0xFF && (unsigned char) s[1] == 0xFE) || ((unsigned char) s[0] == 0xFE && (unsigned char) s[1] == 0xFF)))
	{
		bool le = (unsigned char) s[0] == 0xFF;			// UTF-16 (Bloc-notes)
		for (size_t i = 2; i + 1 < s.size (); i += 2)
		{
			unsigned u = le ? (unsigned char) s[i] | (unsigned char) s[i + 1] << 8 : (unsigned char) s[i] << 8 | (unsigned char) s[i + 1];
			if (u >= 0xD800 && u < 0xE000) { if (u < 0xDC00) add_utf8 (o, 0xFFFD); continue; }
			add_utf8 (o, u);
		}
		return o;
	}
	if (s.compare (0, 3, "\xEF\xBB\xBF") == 0) a = 3;
	Str t = s.substr (a);
	if (valid_utf8 (t)) return t;
	for (char ch : t) { unsigned c = (unsigned char) ch; add_utf8 (o, c >= 0x80 && c < 0xA0 ? W[c - 0x80] : c); }
	return o;
}

const char *read_import (const std::vector<Str> &paths, const Str &folder, Import &im)
{
	im = Import ();
	im.links = 0;
	size_t total = 0;
	for (const Str &p : paths)
	{
		if (!importable (p)) continue;
		Source f;
		Str raw;
		if (!read_file (p, raw)) return "Un des fichiers ne se lit pas.";
		total += raw.size ();
		if (total > 32u << 20) return "Ces fichiers sont trop gros (plus de 32 Mo) pour un roman.";
		Str s = to_utf8 (raw), t;
		if (s.find ('\0') != Str::npos) return "Un des fichiers n'est pas du texte.";
		for (size_t i = 0; i < s.size (); i++) { if (s[i] == '\r') { if (i + 1 >= s.size () || s[i + 1] != '\n') t += '\n'; } else t += s[i]; }
		f.path = p;
		f.crlf = s.find ("\r\n") != Str::npos;
		f.bom = raw.compare (0, 3, "\xEF\xBB\xBF") == 0;
		f.name = base_of (p);
		if (!folder.empty () && p.compare (0, folder.size (), folder) == 0)
		{
			std::vector<Str> v = split (p.substr (folder.size ()), '/');
			v.pop_back ();
			for (const Str &d : v) if (!d.empty ()) f.dirs.push_back (d);
		}
		f.use = guess_use (f);
		bool md = ext_of (p) != "txt", blank = true, head = false;
		std::vector<Str> ls = split (t, '\n');
		if (md && trim (ls[0]) == "---")			// (un en-tete YAML, s'il est ferme)
			for (size_t i = 1; i < ls.size () && i < 60; i++) if (trim (ls[i]) == "---") { head = true; break; }
		int texts = 0, longs = 0, full = 0, blanks = 0;
		for (size_t i = 0; i < ls.size (); i++)
		{
			Line l;
			l.text = ls[i];
			if (head) { l.kind = LK_HEAD; if (i && trim (ls[i]) == "---") head = false; }
			else l.kind = kind_of (ls[i], md, blank);
			blank = l.kind == LK_BLANK || (l.kind >= LK_H1 && l.kind <= LK_SEP);
			if (l.kind == LK_TEXT) { texts++; size_t n = l.text.size (); if (n > 110) longs++; if (n >= 50 && n <= 110) full++; }
			if (l.kind == LK_BLANK) blanks++;
			f.lines.push_back (l);
		}
		// des lignes coupees a la main vers 60-100 caracteres se recollent ; sinon chaque ligne est un paragraphe
		f.lineIsParagraph = longs > 0 || full * 2 < texts || !blanks;
		im.files.push_back (f);
	}
	if (im.files.empty ()) return "Aucun fichier .md ou .txt à importer.";
	bool some = false;
	for (const Source &f : im.files) some = some || f.use == US_TEXT;
	if (!some) for (Source &f : im.files) f.use = US_TEXT;		// (un README seul : c'est lui)
	im.title = folder.empty () ? im.files[0].name.substr (0, im.files[0].name.rfind ('.')) : base_of (folder);
	guess_rules (im);

	return 0;
}

static bool starts (const Str &l, const char *w) { return l.compare (0, strlen (w), w) == 0; }
static Str heading_text (const Str &raw)
{
	Str l = trim (raw);
	size_t a = 0;
	while (a < l.size () && l[a] == '#') a++;
	l = trim (l.substr (a));
	while (!l.empty () && l.back () == '#') l.pop_back ();
	l = trim (l);
	// un titre tout en gras ou en italique : sans ses marques
	while (l.size () > 2 && (l[0] == '*' || l[0] == '_') && l.back () == l[0]) l = trim (l.substr (1, l.size () - 2));
	return l;
}
static bool says_book (const Str &t) { return ranked (t, W_BOOK) > 0; }
void tally (Import &im)
{
	for (int &c : im.count) c = 0;
	im.links = 0;
	std::vector<Str> seen[MAX_DIRS];
	for (int &c : im.dirs) c = 0;
	for (const Source &f : im.files)
	{
		if (f.use != US_TEXT) continue;
		Str p;
		for (int i = 0; i < MAX_DIRS && i < (int) f.dirs.size (); i++)
		{
			p += "/" + f.dirs[i];
			if (std::find (seen[i].begin (), seen[i].end (), p) == seen[i].end ()) { seen[i].push_back (p); im.dirs[i]++; }
		}
		for (const Line &l : f.lines)
		{
			im.count[l.kind]++;
			if (l.kind == LK_TEXT) for (size_t k = l.text.find ("]("); k != Str::npos; k = l.text.find ("](", k + 2)) im.links++;
		}
	}
}
// ce qu'est chaque niveau de dossiers : ce que dit la plupart de leurs noms, sinon tome, puis partie, puis chapitre
static void guess_dirs (Import &im)
{
	int least = 0;							// 1 : un tome est deja dit plus haut, 2 : une partie
	for (int i = 0; i < MAX_DIRS; i++)
	{
		int all = 0, b = 0, p = 0, c = 0;
		im.dirRule[i] = RO_SKIP;
		for (const Source &f : im.files)
		{
			if (f.use != US_TEXT || (int) f.dirs.size () <= i) continue;
			all++;
			b += ranked (f.dirs[i], W_BOOK) > 0; p += ranked (f.dirs[i], W_PART) > 0; c += ranked (f.dirs[i], W_CHAPTER) > 0;
		}
		if (!all) continue;
		int ro = b * 2 > all ? RO_BOOK : p * 2 > all ? RO_PART : c * 2 > all ? RO_CHAPTER : 0;
		if (!ro && im.dirs[i] < 2) continue;			// (« chapitres/ », « src/ » : un seul dossier ne dit rien)
		if (!ro) ro = least == 0 ? RO_BOOK : least == 1 ? RO_PART : RO_CHAPTER;
		if ((ro == RO_BOOK && least > 0) || (ro == RO_PART && least > 1) || least > 2) continue;
		im.dirRule[i] = ro;
		least = ro == RO_BOOK ? 1 : ro == RO_PART ? 2 : 3;
	}
}
void guess_rules (Import &im)
{
	tally (im);
	guess_dirs (im);
	int filesWithH1 = 0, texts = 0, tomes = 0, most = 0;
	const Source *lead = 0;						// le premier fichier du roman
	for (const Source &f : im.files) if (f.use == US_TEXT) { if (!lead) lead = &f; texts++; tomes += says_book (f.name); }
	bool firstIsTitle = false, textBeforeH2 = false;
	for (const Source &f : im.files)
	{
		if (f.use != US_TEXT) continue;
		int h1 = 0;
		bool sawH2 = false, first = &f == lead;
		for (const Line &l : f.lines)
		{
			if (l.kind == LK_H1) h1++;
			if (l.kind == LK_H2) sawH2 = true;
			if (first && h1 && !sawH2 && l.kind == LK_TEXT) textBeforeH2 = textBeforeH2 || trim (l.text).size () > 120;
		}
		if (h1) filesWithH1++;
		most = std::max (most, h1);
		if (first && h1 == 1) firstIsTitle = true;
	}
	int *r = im.rule, h1 = im.count[LK_H1], h2 = im.count[LK_H2], h3 = im.count[LK_H3];
	r[LK_BLANK] = RO_SKIP; r[LK_TEXT] = RO_TEXT;
	r[LK_H1] = RO_CHAPTER; r[LK_H2] = RO_SCENE; r[LK_H3] = RO_TEXT; r[LK_H4] = RO_TEXT;
	if (h1 == 1 && firstIsTitle && h2 && !textBeforeH2)		// un seul # en tete : le titre du roman
	{
		r[LK_H1] = RO_TITLE;
		bool parts = h3 > h2;					// (des ## qui contiennent plusieurs ### chacun : des parties)
		r[LK_H2] = parts ? RO_PART : RO_CHAPTER;
		r[LK_H3] = parts ? RO_CHAPTER : RO_SCENE;
		if (parts) r[LK_H4] = RO_SCENE;
	}
	else if (texts > 1 && most == 1 && im.dirRule[0] != RO_SKIP) ;	// (des dossiers, un # par fichier : ses chapitres)
	else if (h1 && h2 >= h1 && (h1 > 1 || filesWithH1 == 1)) { r[LK_H1] = RO_PART; r[LK_H2] = RO_CHAPTER; r[LK_H3] = RO_SCENE; }
	else if (!h1 && h2) { bool parts = h3 > h2; r[LK_H2] = parts ? RO_PART : RO_CHAPTER; r[LK_H3] = parts ? RO_CHAPTER : RO_SCENE; }
	else if (!h1 && !h2) r[LK_H3] = RO_CHAPTER;
	// des titres qui se nomment eux-memes (« ## Chapitre 3 », « ### Scène 2 ») disent leur rang
	static const char *const WORDS[3][3] = { { "partie ", "part ", "partie " }, { "chapitre ", "chapter ", "prologue" }, { "scene ", "tableau ", "sequence " } };
	int said[4] = { 0, 0, 0, 0 };				// genre de ligne qui se dit partie, chapitre, scene, tome
	for (int k = LK_H1; k <= LK_H4; k++)
		for (int ro = 0; ro < 4; ro++)
		{
			int n = 0;
			for (const Source &f : im.files) if (f.use == US_TEXT) for (const Line &l : f.lines)
				if (l.kind == k)
				{
					Str h = heading_text (l.text), t = fold (h) + " ";
					if (ro == 3) n += says_book (h); else for (const char *w : WORDS[ro]) if (starts (t, w)) { n++; break; }
				}
			if (n * 2 > im.count[k] && (ro < 3 || im.count[k] > 1)) said[ro] = k;
		}
	if (said[1])
	{
		int c = said[1];
		r[c] = RO_CHAPTER;
		if (c > LK_H1 && r[c - 1] != RO_TITLE && im.count[c - 1]) r[c - 1] = im.count[c - 1] == 1 && c - 1 == LK_H1 && firstIsTitle ? RO_TITLE : RO_PART;
		if (c < LK_H4) r[c + 1] = RO_SCENE;
		for (int k = c + 2; k <= LK_H4; k++) r[k] = RO_TEXT;
	}
	if (said[0]) r[said[0]] = RO_PART;
	if (said[2]) r[said[2]] = RO_SCENE;
	if (said[3])						// des titres « Tome 1 » : ce qui suit descend d'un cran
	{
		int b = said[3];
		if (b > LK_H1 && im.count[b - 1] == 1) r[b - 1] = RO_TITLE;
		r[b] = RO_BOOK;
		if (!said[0] && !said[1] && b < LK_H4)
		{
			bool parts = b + 2 <= LK_H4 && im.count[b + 2] > im.count[b + 1] && im.count[b + 1] > im.count[b];
			r[b + 1] = parts ? RO_PART : RO_CHAPTER;
			if (b + 2 <= LK_H4) r[b + 2] = parts ? RO_CHAPTER : RO_SCENE;
			if (b + 3 <= LK_H4) r[b + 3] = parts ? RO_SCENE : RO_TEXT;
		}
	}
	im.fileRule = RO_CHAPTER;				// un fichier par tome : son seul #, s'il en a un, est le titre du tome
	if (texts > 1 && tomes * 2 > texts && im.dirRule[0] == RO_SKIP && !said[3])
	{
		if (most == 1 && filesWithH1 == texts && h2) { r[LK_H1] = RO_BOOK; if (!said[1]) { r[LK_H2] = RO_CHAPTER; r[LK_H3] = RO_SCENE; } }
		else im.fileRule = RO_BOOK;
	}
	r[LK_CHAPTER] = h1 + h2 + h3 ? RO_TEXT : RO_CHAPTER;
	r[LK_SEP] = RO_SCENE;
	r[LK_IMAGE] = RO_NOTE; r[LK_TABLE] = RO_TEXT; r[LK_HTML] = RO_SKIP; r[LK_HEAD] = RO_SKIP;
	auto first_of = [&] (const Source &f, int kind) { for (const Line &l : f.lines) if (l.kind == kind) { im.title = heading_text (l.text); return; } };
	for (int k = LK_H1; k <= LK_H4; k++) if (r[k] == RO_TITLE && lead) { first_of (*lead, k); return; }
	for (const Source &f : im.files) if (f.use == US_SKIP && f.dirs.empty () && fold (f.name).compare (0, 6, "readme") == 0) first_of (f, LK_H1);	// (le depot dit le titre)
}
Str line_role_word (const Import &im, const Line &l)
{
	static const char *const W[RO_COUNT] = { "", "Titre", "Partie", "Chapitre", "Scène", "Laissé", "Note", "Tome" };
	if (l.kind == LK_BLANK) return "";
	if (l.kind == LK_TEXT) return "";
	return W[im.rule[l.kind]];
}

// ---- le roman ---------------------------------------------------------------------------------------------------------------------
// une ligne de texte Markdown -> la notre : *italique*, **gras**, sans echappements ; les liens deviennent leur texte
static Str clean (const Str &s, bool md, Str &note, int form)
{
	if (!md) { Str o; for (char c : s) { if (c == '*' || c == '\\') o += '\\'; o += c; } return trim (o); }
	Str o, lead;
	if (!form)							// une puce, un numero gardent leur retrait
	{
		size_t k = 0;
		while (k < s.size () && (s[k] == ' ' || s[k] == '\t')) { lead += s[k] == '\t' ? "    " : " "; k++; }
		Shape l;
		parse_line (s, l);
		if (!is_list (l.kind)) lead.clear ();
	}
	const size_t first = std::min (s.find_first_not_of (" \t"), s.size ());
	for (size_t i = 0; i < s.size (); i++)
	{
		char c = s[i];
		if (c == '\\' && i + 1 < s.size () && ispunct ((unsigned char) s[i + 1]))
		{
			char d = s[++i];
			bool sign = !form && (d == '~' || (i == first + 1 && strchr ("#->+", d)) || (d == '.' && i > first + 1 && s.find_first_not_of ("0123456789", first) == i - 1));	// (en tete : du texte, pas une puce)
			if (d == '*' || d == '\\' || sign) o += '\\';
			o += d;
			continue;
		}
		if (c == '_')						// _italique_ -> *italique* ; pas dans un_mot
		{
			bool l = i == 0 || strchr (" \t(\"'-", s[i - 1]) || (unsigned char) s[i - 1] >= 0x80 || s[i - 1] == '_' || s[i - 1] == '*';
			bool r = i + 1 >= s.size () || strchr (" \t).,;:!?\"'-", s[i + 1]) || (unsigned char) s[i + 1] >= 0x80 || s[i + 1] == '_' || s[i + 1] == '*';
			o += l || r ? '*' : '_';
			continue;
		}
		if (c == '[' || (c == '!' && i + 1 < s.size () && s[i + 1] == '['))
		{
			size_t a = c == '!' ? i + 1 : i, m = s.find ("](", a), e = m == Str::npos ? m : s.find (')', m);
			if (e != Str::npos && s.find ('[', a + 1) > m)
			{
				Str t = s.substr (a + 1, m - a - 1);
				note += (note.empty () ? "" : "\n") + t + (t.empty () ? "" : " : ") + s.substr (m + 2, e - m - 2);
				if (c != '!') o += t;
				i = e;
				continue;
			}
		}
		if (c == '&')
		{
			static const struct { const char *n, *v; } E[] = { { "&nbsp;", "\xC2\xA0" }, { "&mdash;", "\xE2\x80\x94" }, { "&ndash;", "\xE2\x80\x93" }, { "&amp;", "&" },
				{ "&lt;", "<" }, { "&gt;", ">" }, { "&quot;", "\"" }, { "&laquo;", "\xC2\xAB" }, { "&raquo;", "\xC2\xBB" }, { "&hellip;", "\xE2\x80\xA6" } };
			bool hit = false;
			for (auto &x : E) if (s.compare (i, strlen (x.n), x.n) == 0) { o += x.v; i += strlen (x.n) - 1; hit = true; break; }
			if (hit) continue;
		}
		o += c;
	}
	o = trim (o);
	return o.empty () ? o : lead + o;
}

Str source_path (const Source &f)
{
	Str o;
	for (const Str &d : f.dirs) o += d + "/";
	return o + f.name;
}
Novel build_import (const Import &im, Trace *trace)
{
	Novel n;
	n.title = im.title;
	Str para, body, note;
	Str sceneTitle;
	bool open = false;			// une scene a deja un titre ou du texte
	const Source *in = 0;			// le fichier que l'on lit
	int pa = 0, pb = 0, no = 0, ln = 0;	// les lignes du paragraphe en cours ; le fichier, la ligne
	std::vector<Str> from;			// de quel fichier vient chaque chapitre
	if (trace) trace->assign (im.files.size (), {});
	auto piece = [&] (int kind, const Str &t, int a, int b) { if (trace) (*trace)[no].push_back ({ kind, a, b, t }); };
	int inChapter = -1;			// le niveau de dossiers qui est un chapitre (-1 : aucun)
	auto chapter = [&] () -> Chapter &
	{
		if (n.parts.empty ()) n.parts.push_back (Part ());
		if (n.parts.back ().chapters.empty ()) { n.parts.back ().chapters.push_back (Chapter ()); from.push_back (in ? source_path (*in) : Str ()); }
		return n.parts.back ().chapters.back ();
	};
	auto flush = [&] () { if (!para.empty ()) { piece (PK_PARA, para, pa, pb); body += (body.empty () ? "" : "\n") + para; para.clear (); } };
	auto end_scene = [&] ()
	{
		flush ();
		if (open || !body.empty () || !note.empty ())
		{
			Scene s;
			s.id = n.nextId++;
			s.title = sceneTitle;
			s.note = note;
			s.state = body.empty () ? ST_TODO : ST_DRAFT;
			s.text = text_of (body);
			if (in) s.source = source_path (*in);
			chapter ().scenes.push_back (s);
		}
		body.clear (); note.clear (); sceneTitle.clear (); open = false;
	};
	auto new_part = [&] (const Str &t) { end_scene (); Part p; p.title = t; n.parts.push_back (p); };
	auto new_book = [&] (const Str &t)
	{
		end_scene ();
		if (n.parts.size () && !n.parts[0].opens)		// ce qui precede le premier tome : un tome aussi, s'il y a du texte
		{
			bool some = false;
			for (const Part &p : n.parts) some = some || p.chapters.size ();
			if (some) n.parts[0].opens = true; else n.parts.clear ();
		}
		Part p;
		p.opens = true; p.book = t;
		n.parts.push_back (p);
	};
	auto new_chapter = [&] (const Str &t)
	{
		end_scene ();
		if (n.parts.empty ()) n.parts.push_back (Part ());
		Chapter c;
		c.title = t;
		n.parts.back ().chapters.push_back (c);
		from.push_back (in ? source_path (*in) : Str ());
	};
	for (const Source &f : im.files)
	{
		no = (int) (&f - &im.files[0]);
		bool md = ext_of (f.path) != "txt", any = false;
		if (f.use == US_SKIP) continue;
		if (f.use != US_TEXT)					// une fiche : son titre est le nom, le reste la description
		{
			Sheet s;
			Str none;
			s.name = pretty (f.name, true);
			for (const Line &l : f.lines)
			{
				if (l.kind == LK_H1 && s.text.empty ()) { s.name = heading_text (l.text); continue; }
				if (l.kind == LK_BLANK || l.kind == LK_HEAD || l.kind == LK_SEP) continue;
				Str t = l.kind >= LK_H1 && l.kind <= LK_H4 ? "**" + heading_text (l.text) + "**" : clean (l.text, md, none, 1);
				if (!t.empty ()) s.text += (s.text.empty () ? "" : "\n") + t;
			}
			(f.use == US_PERSON ? n.people : n.places).push_back (s);
			continue;
		}
		// les dossiers ou l'on entre : du premier niveau qui change
		int from = 0;
		if (in) while (from < (int) f.dirs.size () && from < (int) in->dirs.size () && f.dirs[from] == in->dirs[from]) from++;
		inChapter = -1;
		for (int i = 0; i < MAX_DIRS && i < (int) f.dirs.size (); i++)
		{
			if (im.dirRule[i] == RO_CHAPTER) inChapter = i;
			if (i < from || im.dirRule[i] == RO_SKIP) continue;
			Str t = pretty (f.dirs[i], false);
			end_scene ();
			in = &f;
			if (im.dirRule[i] == RO_BOOK) new_book (t); else if (im.dirRule[i] == RO_PART) new_part (t); else new_chapter (t);
		}
		end_scene ();
		in = &f;
		if (im.fileRule == RO_BOOK) new_book (pretty (f.name, true));
		// un fichier sans titre de chapitre en est un, au nom du fichier (sauf s'il est seul)
		for (const Line &l : f.lines) { int r = im.rule[l.kind]; if (r == RO_CHAPTER || r == RO_PART || r == RO_BOOK) any = true; }
		if (inChapter >= 0) { end_scene (); sceneTitle = pretty (f.name, true); open = true; }	// (dans un dossier-chapitre, un fichier est une scene)
		else if (!any && im.files.size () > 1 && im.fileRule != RO_BOOK) new_chapter (pretty (f.name, true));
		bool fresh = true;		// rien encore de ce fichier
		bool hard = false;		// la ligne d'avant finissait par une coupe voulue
		for (const Line &l : f.lines)
		{
			int r = im.rule[l.kind];
			ln = (int) (&l - &f.lines[0]);
			if (l.kind == LK_BLANK) { flush (); continue; }
			if (l.kind == LK_SEP && r == RO_SCENE) { end_scene (); piece (PK_SEP, "", ln, ln); continue; }
			if (r == RO_SKIP) { flush (); continue; }
			if (r == RO_NOTE) { flush (); Str t; clean (l.text, md, note, im.form); continue; }
			if (r == RO_TITLE) { flush (); continue; }
			if (r == RO_BOOK || r == RO_PART || r == RO_CHAPTER || r == RO_SCENE)
			{
				Str t = heading_text (l.text);
				bool first = fresh;
				fresh = false;
				// « # Tome 1 : ... » en tete du dossier du tome : son titre, pas un chapitre de plus
				if (n.parts.size () && n.parts.back ().opens && n.parts.back ().chapters.empty () && body.empty () && para.empty () && !open && says_book (t)) { piece (PK_BOOK, t, ln, ln); n.parts.back ().book = t; continue; }
				if (r == RO_BOOK) { new_book (t); piece (PK_BOOK, t, ln, ln); continue; }
				if (r == RO_PART) { new_part (t); piece (PK_PART, t, ln, ln); continue; }
				if (r == RO_CHAPTER && inChapter < 0) { new_chapter (t); piece (PK_CHAPTER, t, ln, ln); continue; }
				if (first && inChapter >= 0) { flush (); sceneTitle = t; piece (PK_SCENE, t, ln, ln); continue; }
				end_scene (); sceneTitle = t; open = true;
				piece (PK_SCENE, t, ln, ln);
				continue;
			}
			fresh = false;
			// du texte
			Str t = l.kind >= LK_H1 && l.kind <= LK_H4 ? (im.form ? "**" + heading_text (l.text) + "**" : "#### " + heading_text (l.text)) : clean (l.text, md, note, im.form);
			if (l.kind == LK_SEP) t = "\\*\\*\\*";
			if (t.empty ()) continue;
			if (im.form == 1) { if (starts (t, "> ")) t = t.substr (2); }
			else
			{
				Shape as;
				parse_line (t, as);			// une citation, une puce, un numero : gardes, chacun son paragraphe
				if (as.kind == BK_QUOTE && !para.empty () && starts (para, "> ")) t = t.substr ((size_t) as.start);
				else if (as.kind == BK_BULLET ? trim (t)[0] != '-' : as.kind == BK_QUOTE || as.kind == BK_NUMBER)
				{
					flush ();
					if (as.kind == BK_BULLET && !im.form) t[t.find_first_not_of (' ')] = '-';
				}
				else if (as.kind == BK_BULLET) t = trim (t);	// (« - Bonjour » : un dialogue)
			}
			bool item = !im.form && l.kind == LK_TEXT && strchr ("*+", trim (l.text)[0]) && starts (trim (t), "- ");	// (une puce, elle)
			bool dialogue = starts (t, "\xE2\x80\x94") || starts (t, "\xE2\x80\x93") || starts (t, "- ") || starts (t, "\xC2\xAB");
			if (item) ;
			else if (starts (t, "- ")) t = "\xE2\x80\x94 " + t.substr (2);
			else if (starts (t, "-- ")) { t = "\xE2\x80\x94 " + t.substr (3); dialogue = true; }
			if (!para.empty () && (f.lineIsParagraph || dialogue || hard || l.kind != LK_TEXT)) flush ();
			if (para.empty ()) pa = ln;
			pb = ln;
			para += (para.empty () ? "" : " ") + t;
			hard = l.text.size () > 1 && ((l.text[l.text.size () - 1] == ' ' && l.text[l.text.size () - 2] == ' ') || l.text.back () == '\\');
			if (l.kind != LK_TEXT) flush ();
		}
		flush ();
		if (im.files.size () > 1) end_scene ();
	}
	end_scene ();
	{
		size_t k = 0;						// (un chapitre sans texte : sa scene vide vient aussi du fichier)
		for (Part &p : n.parts) for (Chapter &c : p.chapters)
		{
			if (c.scenes.empty ()) { Scene s; s.id = n.nextId++; if (k < from.size ()) s.source = from[k]; c.scenes.push_back (s); }
			k++;
		}
	}
	chapter ();
	// « Tome 2 : La breche » en deuxieme : « La breche », l'app dit le rang ; un autre rang reste ecrit
	int rank = 0;
	for (Part &p : n.parts) if (p.opens) { size_t k = 0; rank++; if (ranked (p.book, W_BOOK, &k) == rank) { p.book = p.book.substr (k); if (!p.book.empty () && p.book[0] >= 'a' && p.book[0] <= 'z') p.book[0] -= 32; } }
	// un tome dont les chapitres sont tous dans des parties : pas de partie vide devant
	for (size_t i = 0; i + 1 < n.parts.size (); )
	{
		Part &p = n.parts[i];
		if (p.opens && p.title.empty () && p.chapters.empty () && !n.parts[i + 1].opens) { n.parts[i + 1].opens = true; n.parts[i + 1].book = p.book; n.parts.erase (n.parts.begin () + i); }
		else i++;
	}
	// une partie sans titre et vide, avant la premiere : rien
	if (n.parts.size () > 1 && n.parts[0].title.empty () && n.parts[0].chapters.empty ()) n.parts.erase (n.parts.begin ());
	// un chapitre sans scene en recoit une vide : on peut y ecrire
	for (Part &p : n.parts)
	{
		if (p.chapters.empty ()) p.chapters.push_back (Chapter ());
		for (Chapter &c : p.chapters) if (c.scenes.empty ()) { Scene s; s.id = n.nextId++; c.scenes.push_back (s); }
	}
	return n;
}

} // namespace ms
