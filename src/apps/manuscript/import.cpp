//
// import.cpp -- les lignes des fichiers, leurs genres, le roman qui en sort (import.h)
//
#include "import.h"
#include <algorithm>
#include <dirent.h>
#include <string.h>
#include <strings.h>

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
void list_folder (const Str &dir, std::vector<Str> &paths)
{
	DIR *d = opendir (dir.c_str ());
	if (!d) return;
	std::vector<Str> v;
	while (struct dirent *e = readdir (d)) { Str n = e->d_name; if (n[0] != '.' && importable (n)) v.push_back (n); }
	closedir (d);
	std::sort (v.begin (), v.end (), natural_less);
	for (const Str &n : v) paths.push_back ((dir.back () == '/' ? dir : dir + "/") + n);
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
		f.name = base_of (p);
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
void guess_rules (Import &im)
{
	for (int &c : im.count) c = 0;
	int filesWithH1 = 0;
	bool firstIsTitle = false, textBeforeH2 = false;
	for (size_t f = 0; f < im.files.size (); f++)
	{
		int h1 = 0;
		bool sawH2 = false;
		for (const Line &l : im.files[f].lines)
		{
			im.count[l.kind]++;
			if (l.kind == LK_H1) h1++;
			if (l.kind == LK_H2) sawH2 = true;
			if (!f && h1 && !sawH2 && l.kind == LK_TEXT) textBeforeH2 = textBeforeH2 || trim (l.text).size () > 120;
		}
		if (h1) filesWithH1++;
		if (!f && h1 == 1) firstIsTitle = true;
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
	else if (h1 && h2 >= h1 && (h1 > 1 || filesWithH1 == 1)) { r[LK_H1] = RO_PART; r[LK_H2] = RO_CHAPTER; r[LK_H3] = RO_SCENE; }
	else if (!h1 && h2) { bool parts = h3 > h2; r[LK_H2] = parts ? RO_PART : RO_CHAPTER; r[LK_H3] = parts ? RO_CHAPTER : RO_SCENE; }
	else if (!h1 && !h2) r[LK_H3] = RO_CHAPTER;
	// des titres qui se nomment eux-memes (« ## Chapitre 3 », « ### Scène 2 ») disent leur rang
	static const char *const WORDS[3][3] = { { "partie ", "part ", "livre " }, { "chapitre ", "chapter ", "prologue" }, { "scene ", "tableau ", "sequence " } };
	int said[3] = { 0, 0, 0 };				// genre de ligne qui se dit partie, chapitre, scene
	for (int k = LK_H1; k <= LK_H4; k++)
		for (int ro = 0; ro < 3; ro++)
		{
			int n = 0;
			for (const Source &f : im.files) for (const Line &l : f.lines)
				if (l.kind == k) { Str t = fold (heading_text (l.text)) + " "; for (const char *w : WORDS[ro]) if (starts (t, w)) { n++; break; } }
			if (n * 2 > im.count[k]) said[ro] = k;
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
	r[LK_CHAPTER] = h1 + h2 + h3 ? RO_TEXT : RO_CHAPTER;
	r[LK_SEP] = RO_SCENE;
	r[LK_IMAGE] = RO_NOTE; r[LK_TABLE] = RO_TEXT; r[LK_HTML] = RO_SKIP; r[LK_HEAD] = RO_SKIP;
	im.links = 0;
	for (const Source &f : im.files) for (const Line &l : f.lines)
		if (l.kind == LK_TEXT) for (size_t k = l.text.find ("]("); k != Str::npos; k = l.text.find ("](", k + 2)) im.links++;
	if (r[LK_H1] == RO_TITLE)
		for (const Line &l : im.files[0].lines) if (l.kind == LK_H1) { im.title = heading_text (l.text); break; }
}
Str line_role_word (const Import &im, const Line &l)
{
	static const char *const W[RO_COUNT] = { "", "Titre", "Partie", "Chapitre", "Scène", "Laissé", "Note" };
	if (l.kind == LK_BLANK) return "";
	if (l.kind == LK_TEXT) return "";
	return W[im.rule[l.kind]];
}

// ---- le roman ---------------------------------------------------------------------------------------------------------------------
// une ligne de texte Markdown -> la notre : *italique*, **gras**, sans echappements ; les liens deviennent leur texte
static Str clean (const Str &s, bool md, Str &note)
{
	if (!md) { Str o; for (char c : s) { if (c == '*' || c == '\\') o += '\\'; o += c; } return trim (o); }
	Str o;
	for (size_t i = 0; i < s.size (); i++)
	{
		char c = s[i];
		if (c == '\\' && i + 1 < s.size () && ispunct ((unsigned char) s[i + 1]))
		{
			char d = s[++i];
			if (d == '*' || d == '\\') o += '\\';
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
	return trim (o);
}

Novel build_import (const Import &im)
{
	Novel n;
	n.title = im.title;
	Str para, body, note;
	Str sceneTitle;
	bool open = false;			// une scene a deja un titre ou du texte
	auto chapter = [&] () -> Chapter &
	{
		if (n.parts.empty ()) n.parts.push_back (Part ());
		if (n.parts.back ().chapters.empty ()) n.parts.back ().chapters.push_back (Chapter ());
		return n.parts.back ().chapters.back ();
	};
	auto flush = [&] () { if (!para.empty ()) { body += (body.empty () ? "" : "\n") + para; para.clear (); } };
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
			chapter ().scenes.push_back (s);
		}
		body.clear (); note.clear (); sceneTitle.clear (); open = false;
	};
	for (const Source &f : im.files)
	{
		bool md = ext_of (f.path) != "txt", any = false;
		// un fichier sans titre de chapitre en est un, au nom du fichier (sauf s'il est seul)
		for (const Line &l : f.lines) { int r = im.rule[l.kind]; if (r == RO_CHAPTER || r == RO_PART) any = true; }
		if (!any && im.files.size () > 1)
		{
			end_scene ();
			if (n.parts.empty ()) n.parts.push_back (Part ());
			Chapter c;
			c.title = f.name.substr (0, f.name.rfind ('.'));
			n.parts.back ().chapters.push_back (c);
		}
		bool hard = false;		// la ligne d'avant finissait par une coupe voulue
		for (const Line &l : f.lines)
		{
			int r = im.rule[l.kind];
			if (l.kind == LK_BLANK) { flush (); continue; }
			if (l.kind == LK_SEP && r == RO_SCENE) { end_scene (); continue; }
			if (r == RO_SKIP) { flush (); continue; }
			if (r == RO_NOTE) { flush (); Str t; clean (l.text, md, note); continue; }
			if (r == RO_TITLE) { flush (); continue; }
			if (r == RO_PART) { end_scene (); Part p; p.title = heading_text (l.text); n.parts.push_back (p); continue; }
			if (r == RO_CHAPTER)
			{
				end_scene ();
				if (n.parts.empty ()) n.parts.push_back (Part ());
				Chapter c;
				c.title = heading_text (l.text);
				n.parts.back ().chapters.push_back (c);
				continue;
			}
			if (r == RO_SCENE) { end_scene (); sceneTitle = heading_text (l.text); open = true; continue; }
			// du texte
			Str t = l.kind >= LK_H1 && l.kind <= LK_H4 ? "**" + heading_text (l.text) + "**" : clean (l.text, md, note);
			if (l.kind == LK_SEP) t = "\\*\\*\\*";
			if (t.empty ()) continue;
			if (starts (t, "> ")) t = t.substr (2);
			bool dialogue = starts (t, "\xE2\x80\x94") || starts (t, "\xE2\x80\x93") || starts (t, "- ") || starts (t, "\xC2\xAB");
			if (starts (t, "- ")) t = "\xE2\x80\x94 " + t.substr (2);
			else if (starts (t, "-- ")) { t = "\xE2\x80\x94 " + t.substr (3); dialogue = true; }
			if (!para.empty () && (f.lineIsParagraph || dialogue || hard || l.kind != LK_TEXT)) flush ();
			para += (para.empty () ? "" : " ") + t;
			hard = l.text.size () > 1 && ((l.text[l.text.size () - 1] == ' ' && l.text[l.text.size () - 2] == ' ') || l.text.back () == '\\');
			if (l.kind != LK_TEXT) flush ();
		}
		flush ();
		if (im.files.size () > 1) end_scene ();
	}
	end_scene ();
	chapter ();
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
