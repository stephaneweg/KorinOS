//
// novel.cpp -- le modele du roman, son dossier (novel.h)
//
#include "md.h"
#include <algorithm>
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

namespace ms {

static const char *const STATES[ST_COUNT] = { "todo", "draft", "done" };
const char *state_key (int st) { return STATES[st >= 0 && st < ST_COUNT ? st : 0]; }
int state_of (const Str &k)
{
	for (int i = 0; i < ST_COUNT; i++) if (k == STATES[i]) return i;
	return -1;
}

// ---- parcours -------------------------------------------------------------------------------------------------------------
Where find_scene (const Novel &n, int id)
{
	Where w;
	for (size_t p = 0; p < n.parts.size (); p++)
		for (size_t c = 0; c < n.parts[p].chapters.size (); c++)
			for (size_t s = 0; s < n.parts[p].chapters[c].scenes.size (); s++)
				if (n.parts[p].chapters[c].scenes[s].id == id) { w.part = (int) p; w.chapter = (int) c; w.scene = (int) s; return w; }
	return w;
}
Scene *scene_at (Novel &n, int id)
{
	Where w = find_scene (n, id);
	return w.ok () ? &n.parts[w.part].chapters[w.chapter].scenes[w.scene] : 0;
}
const Scene *scene_at (const Novel &n, int id) { return scene_at (const_cast<Novel &> (n), id); }
std::vector<int> scene_ids (const Novel &n)
{
	std::vector<int> v;
	for (const Part &p : n.parts) for (const Chapter &c : p.chapters) for (const Scene &s : c.scenes) v.push_back (s.id);
	return v;
}
int chapter_count (const Novel &n) { int k = 0; for (const Part &p : n.parts) k += (int) p.chapters.size (); return k; }
Chapter *chapter_at (Novel &n, int number, Where *w)
{
	int k = 0;
	for (size_t p = 0; p < n.parts.size (); p++)
		for (size_t c = 0; c < n.parts[p].chapters.size (); c++)
			if (++k == number) { if (w) { w->part = (int) p; w->chapter = (int) c; } return &n.parts[p].chapters[c]; }
	return 0;
}
int chapter_number (const Novel &n, int part, int chapter)
{
	int k = 0;
	for (int p = 0; p < part && p < (int) n.parts.size (); p++) k += (int) n.parts[p].chapters.size ();
	return k + chapter + 1;
}
static size_t place (int at, size_t n) { return at < 0 || (size_t) at > n ? n : (size_t) at; }
int add_scene (Novel &n, int number, int at, const Scene &src)
{
	Chapter *c = chapter_at (n, number);
	if (!c) return 0;
	Scene s = src;
	s.id = n.nextId++;
	c->scenes.insert (c->scenes.begin () + place (at, c->scenes.size ()), s);
	return s.id;
}
bool move_scene (Novel &n, int id, int number, int at)
{
	Where w = find_scene (n, id);
	Chapter *to = chapter_at (n, number);
	if (!w.ok () || !to) return false;
	std::vector<Scene> &from = n.parts[w.part].chapters[w.chapter].scenes;
	Scene s = from[w.scene];
	from.erase (from.begin () + w.scene);
	to->scenes.insert (to->scenes.begin () + place (at, to->scenes.size ()), s);
	return true;
}
bool move_chapter (Novel &n, int number, int part, int at)
{
	Where w;
	if (!chapter_at (n, number, &w) || part < 0 || part >= (int) n.parts.size ()) return false;
	std::vector<Chapter> &from = n.parts[w.part].chapters, &to = n.parts[part].chapters;
	Chapter c = from[w.chapter];
	from.erase (from.begin () + w.chapter);
	to.insert (to.begin () + place (at, to.size ()), c);
	return true;
}
bool has_books (const Novel &n) { return n.parts.size () && n.parts[0].opens; }
int book_first (const Novel &n, int p) { while (p > 0 && !n.parts[p].opens) p--; return p; }
int book_end (const Novel &n, int p) { for (p++; p < (int) n.parts.size () && !n.parts[p].opens; ) p++; return p; }
int book_number (const Novel &n, int p) { int k = 0; for (int i = 0; i <= p && i < (int) n.parts.size (); i++) k += n.parts[i].opens; return k; }
int chapter_shown (const Novel &n, int p, int c)
{
	for (int i = book_first (n, p); i < p; i++) c += (int) n.parts[i].chapters.size ();
	return c + 1;
}
bool part_shown (const Novel &n, int p) { return !n.parts[p].title.empty () || book_end (n, p) - book_first (n, p) > 1; }
void start_book (Novel &n, int p, int c, const Str &title)
{
	if (p < 0 || p >= (int) n.parts.size ()) return;
	if (c > 0 && c < (int) n.parts[p].chapters.size ())		// au milieu d'une partie : elle se coupe
	{
		Part q;
		std::vector<Chapter> &v = n.parts[p].chapters;
		q.chapters.assign (v.begin () + c, v.end ());
		v.erase (v.begin () + c, v.end ());
		n.parts.insert (n.parts.begin () + ++p, q);
	}
	n.parts[0].opens = true;					// (ce qui precede devient le premier tome)
	n.parts[p].opens = true;
	n.parts[p].book = title;
}
bool join_book (Novel &n, int p)
{
	p = book_first (n, p);
	if (p <= 0) return false;
	n.parts[p].opens = false;
	n.parts[p].book.clear ();
	int a = book_first (n, p), e = book_end (n, p);
	bool titles = false;						// des parties sans titre ne sont plus separees par rien : une seule
	for (int i = a; i < e; i++) titles = titles || !n.parts[i].title.empty ();
	if (!titles) for (; e > a + 1; e--)
	{
		std::vector<Chapter> &v = n.parts[a].chapters, &w = n.parts[a + 1].chapters;
		v.insert (v.end (), w.begin (), w.end ());
		n.parts.erase (n.parts.begin () + a + 1);
	}
	if (book_end (n, 0) == (int) n.parts.size () && n.parts[0].book.empty ()) n.parts[0].opens = false;
	return true;
}
bool move_book (Novel &n, int p, int by)
{
	int a = book_first (n, p), e = book_end (n, p), z = by < 0 ? a - 1 : e;
	if (!has_books (n) || z < 0 || z >= (int) n.parts.size ()) return false;
	if (by < 0) { int b = book_first (n, z); std::rotate (n.parts.begin () + b, n.parts.begin () + a, n.parts.begin () + e); }
	else std::rotate (n.parts.begin () + a, n.parts.begin () + e, n.parts.begin () + book_end (n, z));
	return true;
}
bool remove_scene (Novel &n, int id)
{
	Where w = find_scene (n, id);
	if (!w.ok ()) return false;
	std::vector<Scene> &v = n.parts[w.part].chapters[w.chapter].scenes;
	v.erase (v.begin () + w.scene);
	return true;
}
int add_chapter (Novel &n, int part, int at, const Str &title)
{
	if (n.parts.empty ()) n.parts.push_back (Part ());
	if (part < 0 || part >= (int) n.parts.size ()) part = (int) n.parts.size () - 1;
	std::vector<Chapter> &v = n.parts[part].chapters;
	size_t k = place (at, v.size ());
	Chapter c;
	c.title = title;
	v.insert (v.begin () + k, c);
	return chapter_number (n, part, (int) k);
}
Sheet *sheet_named (std::vector<Sheet> &v, const Str &name)
{
	Str f = fold (trim (name));
	for (Sheet &s : v) if (fold (s.name) == f) return &s;
	return 0;
}

Str scene_label (const Scene &s)
{
	if (!s.title.empty ()) return s.title;
	Str o;
	Shape l;
	parse_line (s.text->substr (0, std::min (s.text->find ('\n'), (size_t) 200)), l);
	o = l.s;
	while (!o.empty () && s.text->size () > 200 && ((unsigned char) o.back () & 0x80)) o.pop_back ();
	if (o.size () <= 40) return o;
	size_t k = o.rfind (' ', 36);
	if (k == Str::npos) { k = 36; while (k && ((unsigned char) o[k] & 0xC0) == 0x80) k--; }
	return o.substr (0, k) + "\xE2\x80\xA6";
}
// Un mot : une suite de lettres ou de chiffres ; « l'eau » en compte deux, « -- » aucun
int count_words (const Str &s)
{
	int n = 0;
	bool in = false;
	for (size_t i = 0; i < s.size (); )
	{
		unsigned char c = (unsigned char) s[i];
		size_t e = utf8_next (s, i);
		bool w;
		if (c < 0x80) w = (c >= '0' && c <= '9') || ((c | 32) >= 'a' && (c | 32) <= 'z');
		else if (c == 0xE2 || c == 0xC2 || c == 0xEF) w = false;		// ponctuation, espaces insecables, guillemets
		else w = true;
		if (w && !in) n++;
		in = w;
		i = e;
	}
	return n;
}
int scene_words (const Scene &s)
{
	// le compte suit le texte partage : le meme texte n'est compte qu'une fois
	static std::map<const Str *, std::pair<std::weak_ptr<const Str>, int> > memo;
	auto it = memo.find (s.text.get ());
	if (it != memo.end () && it->second.first.lock () == s.text) return it->second.second;
	if (memo.size () > 4000)
	{
		for (auto k = memo.begin (); k != memo.end (); ) if (k->second.first.expired ()) k = memo.erase (k); else ++k;
	}
	int n = count_words (plain_text (*s.text));
	memo[s.text.get ()] = std::make_pair (std::weak_ptr<const Str> (s.text), n);
	return n;
}
int novel_words (const Novel &n)
{
	int k = 0;
	for (const Part &p : n.parts) for (const Chapter &c : p.chapters) for (const Scene &s : c.scenes) k += scene_words (s);
	return k;
}
int pages_of (int words) { return (words + 249) / 250; }

// ---- texte ------------------------------------------------------------------------------------------------------------------
size_t utf8_next (const Str &s, size_t i)
{
	if (i >= s.size ()) return s.size ();
	i++;
	while (i < s.size () && ((unsigned char) s[i] & 0xC0) == 0x80) i++;
	return i;
}
size_t utf8_prev (const Str &s, size_t i)
{
	if (!i) return 0;
	i--;
	while (i && ((unsigned char) s[i] & 0xC0) == 0x80) i--;
	return i;
}
Str trim (const Str &s)
{
	size_t a = 0, b = s.size ();
	while (a < b && (unsigned char) s[a] <= ' ') a++;
	while (b > a && (unsigned char) s[b - 1] <= ' ') b--;
	return s.substr (a, b - a);
}
std::vector<Str> split (const Str &s, char c)
{
	std::vector<Str> v;
	size_t a = 0;
	for (;;)
	{
		size_t b = s.find (c, a);
		if (b == Str::npos) { v.push_back (s.substr (a)); return v; }
		v.push_back (s.substr (a, b - a));
		a = b + 1;
	}
}
// U+00C0..U+00FF sans accent ; '?' : une lettre a part (0xD7, 0xF7 : les signes)
static const char LATIN[] = "aaaaaaaceeeeiiiidnooooo?ouuuuypsaaaaaaaceeeeiiiidnooooo?ouuuuypy";
Str fold (const Str &s, std::vector<int> *map)
{
	Str o;
	o.reserve (s.size ());
	for (size_t i = 0; i < s.size (); )
	{
		unsigned char c = (unsigned char) s[i];
		size_t e = utf8_next (s, i);
		char add[4] = { 0 };
		if (c < 0x80) add[0] = c >= 'A' && c <= 'Z' ? (char) (c + 32) : (char) c;
		else if (c == 0xC3 && e == i + 2 && LATIN[(unsigned char) s[i + 1] & 0x3F] != '?') add[0] = LATIN[(unsigned char) s[i + 1] & 0x3F];
		else if (c == 0xC5 && e == i + 2 && ((unsigned char) s[i + 1] == 0x92 || (unsigned char) s[i + 1] == 0x93)) { add[0] = 'o'; add[1] = 'e'; }
		else if (c == 0xC2 && e == i + 2 && (unsigned char) s[i + 1] == 0xA0) add[0] = ' ';
		else if (e == i + 3 && c == 0xE2 && (unsigned char) s[i + 1] == 0x80)
		{
			unsigned char d = (unsigned char) s[i + 2];
			if (d == 0x98 || d == 0x99) add[0] = '\'';
			else if (d == 0xAF) add[0] = ' ';
		}
		if (add[0]) for (int k = 0; add[k]; k++) { o += add[k]; if (map) map->push_back ((int) i); }
		else for (size_t k = i; k < e; k++) { o += s[k]; if (map) map->push_back ((int) i); }
		i = e;
	}
	if (map) map->push_back ((int) s.size ());
	return o;
}
Str slug (const Str &s)
{
	Str f = fold (s), o;
	for (char c : f)
	{
		if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) o += c;
		else if (!o.empty () && o.back () != '-') o += '-';
		if (o.size () >= 40) break;
	}
	while (!o.empty () && o.back () == '-') o.pop_back ();
	return o;
}
std::vector<Hit> search (const Novel &n, const Str &what, size_t max)
{
	std::vector<Hit> v;
	Str w = fold (trim (what));
	if (w.empty ()) return v;
	for (const Part &p : n.parts) for (const Chapter &c : p.chapters) for (const Scene &s : c.scenes)
	{
		// dans le texte tel qu'on le voit : « le **grand** fleuve » se trouve par « grand fleuve »
		Str t;
		std::vector<int> from, to, map;
		int base = 0;
		for (const Str &x : split (*s.text, '\n'))
		{
			Shape l;
			parse_line (x, l);
			if (base) { t += '\n'; from.push_back (base - 1); to.push_back (base); }
			t += l.s;
			for (size_t i = 0; i < l.s.size (); i++) { from.push_back (base + l.a[i]); to.push_back (base + l.b[i]); }
			base += (int) x.size () + 1;
		}
		Str f = fold (t, &map);
		for (size_t at = f.find (w); at != Str::npos; at = f.find (w, at + w.size ()))
		{
			size_t a = (size_t) map[at], b = (size_t) map[at + w.size ()];
			if (b <= a) b = utf8_next (t, a);
			a = (size_t) from[a]; b = (size_t) to[b - 1];
			v.push_back ({ s.id, a, b - a });
			if (v.size () >= max) return v;
		}
	}
	return v;
}

// ---- la plus longue suite commune --------------------------------------------------------------------------------------------------
static void align_in (const std::vector<Str> &a, int a0, int a1, const std::vector<Str> &b, int b0, int b1, Match &m)
{
	while (a0 < a1 && b0 < b1 && a[a0] == b[b0]) m[a0++] = b0++;
	while (a0 < a1 && b0 < b1 && a[a1 - 1] == b[b1 - 1]) m[--a1] = --b1;
	const int n = a1 - a0, k = b1 - b0;
	if (!n || !k) return;
	if ((long) n * k <= 2000000)
	{
		std::vector<int> t ((size_t) (n + 1) * (k + 1), 0);
		auto at = [&] (int i, int j) -> int & { return t[(size_t) i * (k + 1) + j]; };
		for (int i = n - 1; i >= 0; i--) for (int j = k - 1; j >= 0; j--) at (i, j) = a[a0 + i] == b[b0 + j] ? at (i + 1, j + 1) + 1 : std::max (at (i + 1, j), at (i, j + 1));
		for (int i = 0, j = 0; i < n && j < k; )
		{
			if (a[a0 + i] == b[b0 + j]) { m[a0 + i] = b0 + j; i++; j++; }
			else if (at (i + 1, j) >= at (i, j + 1)) i++; else j++;
		}
		return;
	}
	// trop grand : s'appuyer sur ce qui n'est qu'une fois de chaque cote, dans l'ordre, et recommencer entre
	std::map<Str, std::pair<int, int> > ua, ub;			// (combien, ou)
	for (int i = a0; i < a1; i++) { auto &x = ua[a[i]]; x.first++; x.second = i; }
	for (int j = b0; j < b1; j++) { auto &x = ub[b[j]]; x.first++; x.second = j; }
	std::vector<std::pair<int, int> > p;
	for (int i = a0; i < a1; i++) { auto it = ub.find (a[i]); if (ua[a[i]].first == 1 && it != ub.end () && it->second.first == 1) p.push_back ({ i, it->second.second }); }
	std::vector<int> tail, prev (p.size (), -1);
	for (int i = 0; i < (int) p.size (); i++)
	{
		auto it = std::lower_bound (tail.begin (), tail.end (), i, [&] (int x, int y) { return p[x].second < p[y].second; });
		if (it != tail.begin ()) prev[i] = *(it - 1);
		if (it == tail.end ()) tail.push_back (i); else *it = i;
	}
	if (tail.empty ()) return;
	std::vector<int> line;
	for (int i = tail.back (); i >= 0; i = prev[i]) line.push_back (i);
	std::reverse (line.begin (), line.end ());
	for (int i : line) { align_in (a, a0, p[i].first, b, b0, p[i].second, m); m[p[i].first] = p[i].second; a0 = p[i].first + 1; b0 = p[i].second + 1; }
	align_in (a, a0, a1, b, b0, b1, m);
}
Match align (const std::vector<Str> &a, const std::vector<Str> &b)
{
	Match m (a.size (), -1);
	align_in (a, 0, (int) a.size (), b, 0, (int) b.size (), m);
	return m;
}

// ---- fichiers -----------------------------------------------------------------------------------------------------------------
bool read_file (const Str &path, Str &out)
{
	FILE *f = fopen (path.c_str (), "rb");
	if (!f) return false;
	out.clear ();
	char b[16384];
	size_t k;
	while ((k = fread (b, 1, sizeof b, f)) > 0) { out.append (b, k); if (out.size () > 64u << 20) break; }
	bool ok = !ferror (f);
	fclose (f);
	return ok;
}
bool write_file (const Str &path, const Str &data, bool fresh)
{
	struct stat st;						// un fichier neuf s'ecrit a sa place : rien a perdre, et le plan ne le cite pas encore
	if (fresh && stat (path.c_str (), &st) == 0) fresh = false;
	Str tmp = fresh ? path : path + ".new";
	FILE *f = fopen (tmp.c_str (), "wb");
	if (!f) return false;
	bool ok = fwrite (data.data (), 1, data.size (), f) == data.size ();
	if (fflush (f)) ok = false;
	if (fclose (f)) ok = false;
	if (!ok) { remove (tmp.c_str ()); return false; }
	if (fresh) return true;
	if (rename (tmp.c_str (), path.c_str ()) == 0) return true;
	// (un systeme de fichiers qui ne remplace pas : l'ancien garde un autre nom tant que le nouveau n'est pas en place)
	Str old = path + ".old";
	remove (old.c_str ());
	if (rename (path.c_str (), old.c_str ()) != 0) { remove (tmp.c_str ()); return false; }
	if (rename (tmp.c_str (), path.c_str ()) != 0) { rename (old.c_str (), path.c_str ()); return false; }
	remove (old.c_str ());
	return true;
}
bool make_dirs (const Str &path)
{
	struct stat st;
	for (size_t i = 1; i <= path.size (); i++)
	{
		if (i < path.size () && path[i] != '/') continue;
		Str p = path.substr (0, i);
		if (p.back () == ':' || p.back () == '/') continue;		// « HOME: »
		if (stat (p.c_str (), &st) == 0) continue;
		if (mkdir (p.c_str (), 0755) != 0 && errno != EEXIST) return false;
	}
	return stat (path.c_str (), &st) == 0;
}

// ---- l'en-tete « cle: valeur », une ligne chacune (retour a la ligne ecrit \n) -----------------------------------------------------
static Str esc (const Str &s)
{
	Str o;
	for (char c : s) { if (c == '\\') o += "\\\\"; else if (c == '\n') o += "\\n"; else if (c != '\r') o += c; }
	return o;
}
static Str unesc (const Str &s)
{
	Str o;
	for (size_t i = 0; i < s.size (); i++)
	{
		if (s[i] == '\\' && i + 1 < s.size ()) { i++; o += s[i] == 'n' ? '\n' : s[i]; }
		else o += s[i];
	}
	return o;
}
static void put (Str &o, const char *key, const Str &v) { if (!v.empty ()) o += Str (key) + ": " + esc (v) + "\n"; }
// l'en-tete lu -> ses paires, et le reste dans body
typedef std::vector<std::pair<Str, Str> > Head;
static void read_head (const Str &src, Head &head, Str &body)
{
	Str s;
	s.reserve (src.size ());
	for (char c : src) if (c != '\r') s += c;
	if (s.compare (0, 3, "\xEF\xBB\xBF") == 0) s.erase (0, 3);
	body = s;
	if (s.compare (0, 4, "---\n") != 0) return;
	size_t at = 4;
	Head h;
	for (;;)
	{
		size_t e = s.find ('\n', at);
		if (e == Str::npos) e = s.size ();
		Str l = s.substr (at, e - at);
		if (trim (l) == "---") { head = h; body = e < s.size () ? s.substr (e + 1) : ""; return; }
		if (e >= s.size ()) return;				// (jamais ferme : ce n'etait pas un en-tete)
		size_t c = l.find (':');
		if (c != Str::npos) h.push_back ({ trim (l.substr (0, c)), unesc (trim (l.substr (c + 1))) });
		else if (!trim (l).empty ()) h.push_back ({ "", l });
		at = e + 1;
	}
}
static void keep (Str &extra, const std::pair<Str, Str> &kv) { extra += kv.first.empty () ? kv.second + "\n" : kv.first + ": " + esc (kv.second) + "\n"; }
static const char SEP[] = " => ";				// « passage => remarque », « Yeux => Verts »
static void cut (const Str &v, Str &a, Str &b)
{
	if (v.compare (0, 3, SEP + 1) == 0) { a.clear (); b = v.substr (3); return; }	// (rien avant : l'espace du debut est tombe)
	size_t k = v.find (SEP);
	if (k == Str::npos) { a.clear (); b = v; return; }
	a = v.substr (0, k); b = v.substr (k + sizeof SEP - 1);
}
// le texte sur le disque (une ligne vide entre les paragraphes) <-> en memoire
static Str to_disk (const Str &t)
{
	Str o;
	for (const Str &l : split (t, '\n')) { o += l; o += "\n\n"; }
	while (o.size () > 1 && o[o.size () - 1] == '\n' && o[o.size () - 2] == '\n') o.pop_back ();
	return o == "\n" ? Str () : o;
}
static Str from_disk (const Str &t)
{
	Str o;
	size_t a = 0;
	while (a < t.size () && t[a] == '\n') a++;
	size_t e = t.size ();
	while (e > a && t[e - 1] == '\n') e--;
	int nl = 0;
	for (size_t i = a; i < e; i++)
	{
		if (t[i] == '\n') { nl++; continue; }
		if (nl) { o.append (nl == 1 ? 1 : (size_t) nl / 2, '\n'); nl = 0; }	// (une seule : ecrit a la main)
		o += t[i];
	}
	return o;
}

static Str scene_file (const Scene &s)
{
	Str o = "---\n";
	put (o, "title", s.title);
	put (o, "state", state_key (s.state));
	put (o, "summary", s.summary);
	Str p;
	for (const Str &x : s.people) p += (p.empty () ? "" : ", ") + x;
	put (o, "people", p);
	put (o, "place", s.place);
	put (o, "when", s.when);
	put (o, "note", s.note);
	put (o, "source", s.source);
	for (const Remark &r : s.remarks) put (o, "remark", r.quote + SEP + r.text);
	return o + s.extra + "---\n\n" + to_disk (*s.text);
}
static void parse_scene (const Str &src, Scene &s)
{
	Head h;
	Str body;
	read_head (src, h, body);
	for (auto &kv : h)
	{
		const Str &k = kv.first, &v = kv.second;
		if (k == "title") s.title = v;
		else if (k == "state") { int st = state_of (v); if (st >= 0) s.state = st; }
		else if (k == "summary") s.summary = v;
		else if (k == "people") { for (const Str &x : split (v, ',')) if (!trim (x).empty ()) s.people.push_back (trim (x)); }
		else if (k == "place") s.place = v;
		else if (k == "when") s.when = v;
		else if (k == "note") s.note = v;
		else if (k == "source") s.source = v;
		else if (k == "remark") { Remark r; cut (v, r.quote, r.text); s.remarks.push_back (r); }
		else keep (s.extra, kv);
	}
	s.text = text_of (from_disk (body));
}
static Str sheet_file (const Sheet &s)
{
	Str o = "---\n";
	put (o, "name", s.name);
	put (o, "role", s.role);
	for (const Detail &d : s.details) put (o, "detail", d.key + SEP + d.value);
	return o + s.extra + "---\n\n" + to_disk (s.text);
}
static void parse_sheet (const Str &src, Sheet &s)
{
	Head h;
	Str body;
	read_head (src, h, body);
	for (auto &kv : h)
	{
		if (kv.first == "name") s.name = kv.second;
		else if (kv.first == "role") s.role = kv.second;
		else if (kv.first == "detail") { Detail d; cut (kv.second, d.key, d.value); s.details.push_back (d); }
		else keep (s.extra, kv);
	}
	s.text = from_disk (body);
}
static void read_sheets (const Str &dir, std::vector<Sheet> &v)
{
	DIR *d = opendir (dir.c_str ());
	if (!d) return;
	std::vector<Str> names;
	while (struct dirent *e = readdir (d))
	{
		Str n = e->d_name;
		if (n.size () > 3 && n[0] != '.' && n.compare (n.size () - 3, 3, ".md") == 0) names.push_back (n);
	}
	closedir (d);
	std::sort (names.begin (), names.end ());
	for (const Str &n : names)
	{
		Str src;
		if (!read_file (dir + "/" + n, src)) continue;
		Sheet s;
		s.file = n;
		parse_sheet (src, s);
		if (s.name.empty ()) s.name = n.substr (0, n.size () - 3);
		v.push_back (s);
	}
}

const char *load_novel (const Str &dir, Novel &out)
{
	Str src, body;
	if (!read_file (dir + "/novel.md", src)) return "Ce dossier n'a pas de fichier novel.md.";
	Novel n;
	Head h;
	read_head (src, h, body);
	for (auto &kv : h)
	{
		if (kv.first == "title") n.title = kv.second;
		else if (kv.first == "author") n.author = kv.second;
		else if (kv.first == "next") n.nextId = std::max (1, atoi (kv.second.c_str ()));
		else if (kv.first == "import") n.rules = kv.second;
		else keep (n.extra, kv);
	}
	const char *bad = 0;
	std::map<int, bool> seen;
	int top = 1;
	Part next;						// (le tome annonce, pour la partie qui vient)
	auto add = [&] (const Str &title) { next.title = title; n.parts.push_back (next); next = Part (); };
	for (const Str &raw : split (body, '\n'))
	{
		Str l = trim (raw);
		if (l.compare (0, 7, "**Book:") == 0 && l.size () >= 9 && l.compare (l.size () - 2, 2, "**") == 0)
		{
			if (next.opens) add ("");
			next.opens = true;
			next.book = trim (l.substr (7, l.size () - 9));
		}
		else if (l.compare (0, 3, "## ") == 0)
		{
			if (n.parts.empty () || next.opens) add ("");
			Chapter c;
			c.title = trim (l.substr (3));
			n.parts.back ().chapters.push_back (c);
		}
		else if (l == "##") { if (n.parts.empty () || next.opens) add (""); n.parts.back ().chapters.push_back (Chapter ()); }
		else if (l == "#" || l.compare (0, 2, "# ") == 0) add (trim (l.substr (1)));
		else if (l.compare (0, 3, "- [") == 0)
		{
			size_t k = l.rfind ("](");
			if (k == Str::npos || l.back () != ')') continue;
			Str file = l.substr (k + 2, l.size () - k - 3), txt;
			size_t sl = file.rfind ('/');
			int id = atoi (file.c_str () + (sl == Str::npos ? 0 : sl + 1));
			if (id <= 0 || seen[id] || file.find ("..") != Str::npos || file[0] == '/' || file.find (':') != Str::npos) { bad = "Le plan (novel.md) cite un fichier de scène que l'app ne comprend pas."; continue; }
			seen[id] = true;
			Scene s;
			s.id = id;
			s.title = l.substr (3, k - 3);
			// une scene illisible arrete l'ouverture : l'enregistrer ensuite effacerait son texte
			if (!read_file (dir + "/" + file, txt)) return "Une scène citée par le plan (novel.md) manque ou ne se lit pas.";
			s.title.clear ();
			parse_scene (txt, s);
			top = std::max (top, id + 1);
			if (n.parts.empty () || next.opens) add ("");
			if (n.parts.back ().chapters.empty ()) n.parts.back ().chapters.push_back (Chapter ());
			n.parts.back ().chapters.back ().scenes.push_back (s);
		}
	}
	if (bad) return bad;
	if (next.opens) add ("");
	for (const Part &p : n.parts) if (p.opens) { n.parts[0].opens = true; break; }
	n.nextId = std::max (n.nextId, top);
	read_sheets (dir + "/characters", n.people);
	read_sheets (dir + "/places", n.places);
	out = n;
	return 0;
}

// ---- l'enregistrement --------------------------------------------------------------------------------------------------------------
static Str scene_name (const Scene &s)
{
	char b[80];
	Str g = slug (s.title);
	snprintf (b, sizeof b, "scenes/%04d%s%s.md", s.id, g.empty () ? "" : "-", g.c_str ());
	return b;
}
void Store::files (const Novel &n, std::map<Str, Str> &out)
{
	Str o = "---\n";
	put (o, "title", n.title);
	put (o, "author", n.author);
	put (o, "next", std::to_string (n.nextId));
	put (o, "import", n.rules);
	o += n.extra + "---\n";
	for (const Part &p : n.parts)
	{
		if (p.opens) o += "\n**Book: " + p.book + "**\n";
		if (n.parts.size () > 1 || !p.title.empty ()) o += "\n# " + p.title + "\n";
		for (const Chapter &c : p.chapters)
		{
			o += "\n## " + c.title + "\n\n";
			for (const Scene &s : c.scenes)
			{
				Str &f = m_names[s.id];		// (son nom reste le meme : renommer une scene ne deplace pas son fichier)
				if (f.empty ()) f = scene_name (s);
				Str t = s.title;
				for (char &ch : t) if (ch == '\n' || ch == '\r') ch = ' ';
				o += "- [" + t + "](" + f + ")\n";
				out[f] = scene_file (s);
			}
		}
	}
	out["novel.md"] = o;
	for (int k = 0; k < 2; k++)
	{
		std::map<Str, bool> used;
		const std::vector<Sheet> &v = k ? n.places : n.people;
		for (const Sheet &s : v)
		{
			Str base = s.file.empty () ? slug (s.name) : s.file.substr (0, s.file.size () - 3), f = base.empty () ? Str ("sheet") : base;
			for (int i = 2; used[f]; i++) f = base + "-" + std::to_string (i);
			used[f] = true;
			out[(k ? "places/" : "characters/") + f + ".md"] = sheet_file (s);
		}
	}
}
void Store::opened (const Str &d, const Novel &n)
{
	dir = d;
	m_disk.clear ();
	m_names.clear ();
	Str src;
	if (!read_file (d + "/novel.md", src)) return;			// (un roman neuf)
	for (const Str &l : split (src, '\n'))
	{
		size_t k = l.rfind ("](scenes/");
		if (k == Str::npos) continue;
		size_t e = l.rfind (')');
		int id = atoi (l.c_str () + k + 9);
		if (id > 0 && e != Str::npos && e > k) m_names[id] = l.substr (k + 2, e - k - 2);
	}
	std::map<Str, Str> f;
	files (n, f);
	for (auto &kv : f) { Str s; if (read_file (d + "/" + kv.first, s)) m_disk[kv.first] = s; }
}
bool Store::save (const Novel &n, int most)
{
	more = false;
	if (dir.empty ()) return false;
	std::map<Str, Str> f;
	files (n, f);
	bool ok = true, scenes = true;
	if (m_disk.empty ()) ok = make_dirs (dir) && make_dirs (dir + "/scenes") && make_dirs (dir + "/characters") && make_dirs (dir + "/places");
	if (!ok) return false;
	int wrote = 0;
	for (auto &kv : f)
	{
		if (kv.first == "novel.md") continue;			// (le plan en dernier : il ne cite que des scenes deja ecrites)
		auto it = m_disk.find (kv.first);
		if (it != m_disk.end () && it->second == kv.second) continue;
		if (most && wrote++ >= most) { more = true; return ok; }
		Str now;						// change ailleurs depuis (un editeur) : cette version-la est gardee
		if (it != m_disk.end () && read_file (dir + "/" + kv.first, now) && now != it->second && make_dirs (dir + "/removed"))
			write_file (dir + "/removed/other-" + kv.first.substr (kv.first.find ('/') + 1), now);
		if (write_file (dir + "/" + kv.first, kv.second, it == m_disk.end ())) m_disk[kv.first] = kv.second;
		else { ok = false; if (kv.first.compare (0, 7, "scenes/") == 0) scenes = false; }
	}
	if (scenes)
	{
		const Str &plan = f["novel.md"];
		if (m_disk["novel.md"] != plan) { if (write_file (dir + "/novel.md", plan)) m_disk["novel.md"] = plan; else ok = false; }
	}
	if (!ok) return false;
	// ce que le roman n'a plus : range dans removed/, jamais efface (une annulation, ou un remords)
	for (auto it = m_disk.begin (); it != m_disk.end (); )
	{
		if (f.count (it->first)) { ++it; continue; }
		Str base = it->first.substr (it->first.find ('/') + 1);
		if (make_dirs (dir + "/removed")) { Str to = dir + "/removed/" + base; remove (to.c_str ()); rename ((dir + "/" + it->first).c_str (), to.c_str ()); }
		it = m_disk.erase (it);
	}
	return true;
}
Str export_markdown (const Novel &n)
{
	Str o = "# " + n.title + "\n";
	if (!n.author.empty ()) o += "\n" + n.author + "\n";
	bool books = has_books (n), parts = false;
	for (size_t i = 0; i < n.parts.size (); i++) parts = parts || part_shown (n, (int) i);
	const Str sub = books ? "#" : "";				// (un cran de plus sous les tomes)
	int book = 0;
	for (const Part &p : n.parts)
	{
		if (p.opens) { book++; o += "\n## " + (p.book.empty () ? "Tome " + std::to_string (book) : p.book) + "\n"; }
		if (parts) o += "\n" + sub + "## " + p.title + "\n";
		for (const Chapter &c : p.chapters)
		{
			o += "\n" + sub + (parts ? "### " : "## ") + c.title + "\n";
			bool first = true;
			for (const Scene &s : c.scenes)
			{
				if (trim (*s.text).empty ()) continue;
				o += (first ? "\n" : "\n***\n\n") + to_disk (*s.text);
				first = false;
			}
		}
	}
	return o;
}

// ---- annulation ------------------------------------------------------------------------------------------------------------------
void History::mark (const Novel &n, Spot s)
{
	m_undo.push_back ({ n, s });
	if (m_undo.size () > 400) m_undo.erase (m_undo.begin ());
	m_redo.clear ();
}
bool History::undo (Novel &n, Spot &s)
{
	if (m_undo.empty ()) return false;
	Step k = m_undo.back ();
	m_undo.pop_back ();
	m_redo.push_back ({ n, s });
	int next = std::max (n.nextId, k.n.nextId);			// (un numero deja donne ne sert plus)
	n = k.n; s = k.s; n.nextId = next;
	return true;
}
bool History::redo (Novel &n, Spot &s)
{
	if (m_redo.empty ()) return false;
	Step k = m_redo.back ();
	m_redo.pop_back ();
	m_undo.push_back ({ n, s });
	int next = std::max (n.nextId, k.n.nextId);
	n = k.n; s = k.s; n.nextId = next;
	return true;
}

} // namespace ms
