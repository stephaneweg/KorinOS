//
// origin.cpp -- le roman <-> les fichiers de son depot (origin.h)
//
#include "origin.h"
#include "md.h"
#include <algorithm>
#include <stdlib.h>
#include <string.h>

namespace ms {

static bool starts (const Str &l, const char *w) { return l.compare (0, strlen (w), w) == 0; }

static std::vector<Str> paras (const Str &t) { std::vector<Str> v; for (const Str &x : split (t, '\n')) if (!trim (x).empty ()) v.push_back (x); return v; }
typedef std::vector<size_t> Marks;					// ses paragraphes, en empreintes triees
static Marks marks (const Str &t) { Marks v; for (const Str &x : paras (t)) v.push_back (std::hash<Str> () (x)); std::sort (v.begin (), v.end ()); return v; }
static int shared (const Marks &a, const Marks &b)
{
	int n = 0;
	for (size_t i = 0, j = 0; i < a.size () && j < b.size (); ) { if (a[i] == b[j]) { n++; i++; j++; } else if (a[i] < b[j]) i++; else j++; }
	return n;
}
static std::map<Str, std::vector<int> > by_source (const Novel &n)
{
	std::map<Str, std::vector<int> > m;
	for (int id : scene_ids (n)) { const Scene *s = scene_at (n, id); if (!s->source.empty ()) m[s->source].push_back (id); }
	return m;
}

// ---- les regles, les fichiers ------------------------------------------------------------------------------------------------
Str pack_rules (const Import &im)
{
	Str o;
	for (int r : im.rule) o += std::to_string (r) + " ";
	for (int r : im.dirRule) o += std::to_string (r) + " ";
	return o + std::to_string (im.fileRule);
}
static bool unpack_rules (const Str &s, Import &im)
{
	std::vector<Str> v = split (s, ' ');
	if (v.size () != (size_t) LK_COUNT + MAX_DIRS + 1) return false;
	size_t k = 0;
	auto next = [&] { int r = atoi (v[k++].c_str ()); return r < 0 || r >= RO_COUNT ? (int) RO_TEXT : r; };
	for (int &r : im.rule) r = next ();
	for (int &r : im.dirRule) r = next ();
	im.fileRule = next ();
	return true;
}
Str origin_root (const Str &dir)
{
	static const char OWN[] = "/manuscript";
	const size_t n = sizeof OWN - 1;
	Str s;
	if (dir.size () <= n || dir.compare (dir.size () - n, n, OWN) != 0) return "";
	Str r = dir.substr (0, dir.size () - n);
	return read_file (r + "/.git/HEAD", s) ? r : Str ();
}
bool read_origin (const Str &root, const Novel &n, Import &im)
{
	std::vector<Str> all, v;
	const Str own = root + "/manuscript/";
	list_folder (root, all);
	for (const Str &p : all) if (p.compare (0, own.size (), own) != 0) v.push_back (p);
	if (v.empty () || read_import (v, root, im)) return false;
	std::map<Str, bool> used;
	for (const Part &p : n.parts) for (const Chapter &c : p.chapters) for (const Scene &s : c.scenes) if (!s.source.empty ()) used[s.source] = true;
	if (used.empty ()) return true;					// (pas encore relie : ce que l'app devine)
	unpack_rules (n.rules, im);
	for (Source &f : im.files) if (used.count (source_path (f))) f.use = US_TEXT;
	// une ligne, un paragraphe ? l'import l'a devine a la forme du fichier, qui a pu changer : le roman, lui, le sait
	std::map<Str, Marks> mine;
	for (auto &kv : by_source (n)) { Marks &v = mine[kv.first]; for (int id : kv.second) { Marks m = marks (*scene_at (n, id)->text); v.insert (v.end (), m.begin (), m.end ()); } std::sort (v.begin (), v.end ()); }
	std::vector<bool> guess;
	std::map<Str, int> fit[2];
	for (const Source &f : im.files) guess.push_back (f.lineIsParagraph);
	for (int k = 0; k < 2; k++)
	{
		for (Source &f : im.files) f.lineIsParagraph = k;
		Novel b = build_import (im);
		for (auto &kv : by_source (b)) { Marks v; for (int id : kv.second) { Marks m = marks (*scene_at (b, id)->text); v.insert (v.end (), m.begin (), m.end ()); } std::sort (v.begin (), v.end ()); fit[k][kv.first] = shared (v, mine[kv.first]); }
	}
	for (size_t i = 0; i < im.files.size (); i++) { Str p = source_path (im.files[i]); int a = fit[0][p], b = fit[1][p]; im.files[i].lineIsParagraph = a == b ? (bool) guess[i] : b > a; }
	return true;
}

// ---- les scenes d'un fichier --------------------------------------------------------------------------------------------------
struct Tok { int kind; Str text; int scene, a, b; };			// a, b : ses lignes ; a < 0 : rien d'ecrit (le titre vient du nom du fichier)
static std::vector<Tok> tokens (const Novel &n, const std::vector<int> &ids)
{
	std::vector<Tok> v;
	Where was;
	for (int id : ids)
	{
		Where w = find_scene (n, id);
		const Part &p = n.parts[w.part];
		const Scene &s = p.chapters[w.chapter].scenes[w.scene];
		if (w.part != was.part || w.chapter != was.chapter)
		{
			if (w.scene == 0)
			{
				if (w.chapter == 0 && p.opens) v.push_back ({ PK_BOOK, p.book, id, -1, -1 });
				if (w.chapter == 0 && !p.title.empty ()) v.push_back ({ PK_PART, p.title, id, -1, -1 });
				v.push_back ({ PK_CHAPTER, p.chapters[w.chapter].title, id, -1, -1 });
			}
			if (!s.title.empty ()) v.push_back ({ PK_SCENE, s.title, id, -1, -1 });
		}
		else if (!s.title.empty ()) v.push_back ({ PK_SCENE, s.title, id, -1, -1 });
		else v.push_back ({ PK_SEP, "", id, -1, -1 });
		was = w;
		for (const Str &x : split (*s.text, '\n')) if (!trim (x).empty ()) v.push_back ({ PK_PARA, x, id, -1, -1 });
	}
	return v;
}
static bool place (std::vector<Tok> &t, const std::vector<Piece> &p)	// les lignes de chaque morceau
{
	size_t k = 0;
	for (Tok &x : t)
	{
		if (x.kind == PK_PARA)
		{
			while (k < p.size () && p[k].kind != PK_PARA) k++;
			if (k >= p.size () || p[k].text != x.text) return false;
			x.a = p[k].a; x.b = p[k].b; k++;
			continue;
		}
		for (size_t j = k; j < p.size () && p[j].kind != PK_PARA; j++) if (p[j].kind == x.kind) { x.a = p[j].a; x.b = p[j].b; k = j + 1; break; }
	}
	while (k < p.size ()) if (p[k++].kind == PK_PARA) return false;
	return true;
}
static std::vector<Str> keys (const std::vector<Tok> &t)
{
	std::vector<Str> v;
	for (const Tok &x : t)
	{
		Shape l;
		if (x.kind == PK_PARA) parse_line (x.text, l);
		v.push_back ((char) ('0' + x.kind) + (is_list (l.kind) ? write_line (l.kind, (l.indent + 2) / 4, l.num, l.s, l.st) : l.kind == BK_RULE ? Str ("\\*\\*\\*") : x.text));	// (« * » ou « - », deux ou quatre espaces : la meme puce)
	}
	return v;
}
static bool listed (const Str &p) { Shape l; parse_line (p, l); return is_list (l.kind); }
static bool alone (const Str &line)					// l'import en fait un paragraphe meme sans ligne vide devant
{
	Str l = trim (line);
	for (const char *w : { "- ", "-- ", "* ", "+ ", "#", "\xE2\x80\x94", "\xE2\x80\x93", "\xC2\xAB" }) if (starts (l, w)) return true;
	Shape s;
	parse_line (l, s);
	return s.kind == BK_NUMBER;
}

// ---- relier un ancien import ---------------------------------------------------------------------------------------------------
// chaque scene de x -> celle de y qui lui ressemble, dans l'ordre
static Match pair_scenes (const std::vector<const Scene *> &x, const std::vector<const Scene *> &y)
{
	const size_t n = x.size (), m = y.size ();
	std::vector<std::vector<long> > sc (n, std::vector<long> (m)), t (n + 1, std::vector<long> (m + 1, 0));
	std::vector<Marks> mx, my;
	for (const Scene *s : x) mx.push_back (marks (*s->text));
	for (const Scene *s : y) my.push_back (marks (*s->text));
	for (size_t i = 0; i < n; i++) for (size_t j = 0; j < m; j++)
		sc[i][j] = 1 + 10L * (mx[i].empty () && my[j].empty () ? 1 : shared (mx[i], my[j])) + (!x[i]->title.empty () && x[i]->title == y[j]->title ? 5 : 0);
	for (size_t i = n; i-- > 0; ) for (size_t j = m; j-- > 0; ) t[i][j] = std::max ({ t[i + 1][j], t[i][j + 1], t[i + 1][j + 1] + sc[i][j] });
	Match r (n, -1);
	for (size_t i = 0, j = 0; i < n && j < m; )
	{
		if (t[i][j] == t[i + 1][j + 1] + sc[i][j]) r[i++] = (int) j++;
		else if (t[i][j] == t[i + 1][j]) i++; else j++;
	}
	return r;
}
static std::vector<const Scene *> scenes_of (const Novel &n, const std::vector<int> &ids) { std::vector<const Scene *> v; for (int id : ids) v.push_back (scene_at (n, id)); return v; }
struct Clash { Str mine, theirs; };
static Str merge3 (const Str &base, const Str &mine, const Str &theirs, std::vector<Clash> *clash)
{
	if (mine == base || mine == theirs) return theirs;
	if (theirs == base) return mine;
	std::vector<Str> b = paras (base), m = paras (mine), t = paras (theirs), o;
	Match bm = align (b, m), bt = align (b, t);
	auto cut = [] (const std::vector<Str> &v, int a, int z) { return std::vector<Str> (v.begin () + a, v.begin () + z); };
	auto one = [] (const std::vector<Str> &v) { Str s; for (const Str &x : v) s += (s.empty () ? "" : "\n") + x; return s; };
	int ib = 0, im = 0, it = 0;
	for (int k = 0; k <= (int) b.size (); k++)
	{
		bool end = k == (int) b.size ();
		if (!end && (bm[k] < 0 || bt[k] < 0)) continue;
		int zm = end ? (int) m.size () : bm[k], zt = end ? (int) t.size () : bt[k];
		std::vector<Str> x = cut (b, ib, k), y = cut (m, im, zm), z = cut (t, it, zt);
		if (y == x) o.insert (o.end (), z.begin (), z.end ());
		else
		{
			o.insert (o.end (), y.begin (), y.end ());
			if (z != x && z != y && clash) clash->push_back ({ one (y), one (z) });
		}
		if (!end) o.push_back (b[k]);
		ib = k + 1; im = zm + 1; it = zt + 1;
	}
	return one (o);
}
int link_sources (Novel &n, const Import &src)
{
	std::vector<int> ids = scene_ids (n);
	for (int id : ids) if (!scene_at (n, id)->source.empty ()) return 0;
	Import im = src;
	im.form = 0;
	Novel now = build_import (im);
	std::vector<int> nid = scene_ids (now);
	Novel old[2];
	for (int k = 0; k < 2; k++) { im.form = k + 1; old[k] = build_import (im); if (scene_ids (old[k]).size () != nid.size ()) return 0; }
	// par paragraphe : a quelles scenes des fichiers il appartient
	std::map<Str, std::vector<int> > where;
	for (int k = 0; k < 2; k++)
	{
		std::vector<int> o = scene_ids (old[k]);
		for (size_t i = 0; i < o.size (); i++) for (const Str &x : paras (*scene_at (old[k], o[i])->text)) { auto &v = where[x]; if (v.empty () || v.back () != (int) i) v.push_back ((int) i); }
	}
	std::vector<bool> taken (nid.size (), false);
	int linked = 0;
	for (size_t i = 0; i < ids.size (); i++)
	{
		Scene *s = scene_at (n, ids[i]);
		std::map<int, int> score;
		for (const Str &x : paras (*s->text)) { auto it = where.find (x); if (it != where.end () && it->second.size () <= 3) for (int k : it->second) score[k] += 2; }
		int best = -1, top = 0;
		for (auto &kv : score) if (!taken[kv.first] && kv.second > top) { best = kv.first; top = kv.second; }
		if (best < 0 && ids.size () == nid.size () && !taken[i] && scene_at (now, nid[i])->title == s->title && (s->text->empty () || scene_at (now, nid[i])->text->empty () || shared (marks (*s->text), marks (*scene_at (old[1], scene_ids (old[1])[i])->text)) > 0)) best = (int) i;	// (vide des deux cotes, ou ecrite depuis)
		if (best < 0) continue;
		taken[best] = true;
		linked++;
		const Scene *t = scene_at (now, nid[best]);
		s->source = t->source;
		// ce que l'import ecrit autrement aujourd'hui (listes, citations, intertitres) : pris, sans toucher aux passages changes
		const Scene *a = scene_at (old[0], scene_ids (old[0])[best]), *b = scene_at (old[1], scene_ids (old[1])[best]);
		if (shared (marks (*s->text), marks (*b->text)) > shared (marks (*s->text), marks (*a->text))) a = b;
		s->text = text_of (merge3 (*a->text, *s->text, *t->text, 0));
	}
	n.rules = pack_rules (src);
	return linked;
}

// ---- le roman -> les fichiers ----------------------------------------------------------------------------------------------------
struct Style { bool md, dash, tight; int wrap; const int *rule; };
static int head_level (const int *rule, int role)			// « ## » ; 0 : aucun titre ne dit cela
{
	for (int k = LK_H1; k <= LK_H4; k++) if (rule[k] == role) return k - LK_H1 + 1;
	return 0;
}
static Str para_text (const Str &p, const Style &st, const std::vector<std::pair<Str, Str> > &links)
{
	Shape l;
	parse_line (p, l);
	if (!st.md) return l.kind == BK_BULLET ? "* " + l.s : l.kind == BK_NUMBER ? std::to_string (l.num) + ". " + l.s : l.kind == BK_RULE ? Str ("\\*\\*\\*") : l.s;
	if (l.kind == BK_RULE) return "\\*\\*\\*";
	Str o = p;
	if (l.kind == BK_BULLET) { size_t k = o.find_first_not_of (' '); if (k != Str::npos && o[k] == '-') o[k] = '*'; }	// (« - » y est un tiret de dialogue)
	if (l.kind == BK_HEAD)
	{
		int h = st.rule[LK_H4] == RO_TEXT ? 4 : head_level (st.rule, RO_TEXT);
		o = h ? Str ((size_t) h, '#') + " " + o.substr ((size_t) l.start) : "**" + l.s + "**";
	}
	if (st.dash && starts (o, "\xE2\x80\x94 ")) o = "- " + o.substr (4);
	// un « _ » du texte n'est pas une marque ; les liens que l'import avait retires reviennent
	Str e;
	for (size_t i = 0; i < o.size (); i++) { if (o[i] == '_' && (!i || o[i - 1] != '\\')) e += '\\'; e += o[i]; }
	for (auto &x : links)
	{
		if (x.first.empty ()) { e += " " + x.second; continue; }	// (une image)
		size_t k = e.find (x.first);
		if (k != Str::npos && e.find (x.first, k + 1) == Str::npos) e.replace (k, x.first.size (), x.second);
	}
	return e;
}
static std::vector<Str> wrap (const Str &s, int width)
{
	if (width <= 0) return { s };
	std::vector<Str> v;
	Str l;
	int n = 0;
	const size_t lead = std::min (s.find_first_not_of (' '), s.size ());
	auto chars = [] (const Str &x) { int k = 0; for (char c : x) k += ((unsigned char) c & 0xC0) != 0x80; return k; };
	for (const Str &w : split (s.substr (lead), ' '))
	{
		int k = chars (w);
		bool sign = w.empty () || strchr ("-*+>#|<", w[0]) || (w[0] >= '0' && w[0] <= '9') || starts (w, "\xE2\x80") || starts (w, "\xC2\xAB");	// (en tete de ligne, il voudrait dire autre chose)
		if (!l.empty () && n + 1 + k > width && !sign && l.back () != '\\' && l.back () != ' ') { v.push_back (l); l = w; n = k; }
		else { if (!l.empty () || n) { l += ' '; n++; } l += w; n += k; }
	}
	v.push_back (l);
	v[0] = Str (lead, ' ') + v[0];
	return v;
}
static void find_links (const Source &f, int a, int b, std::vector<std::pair<Str, Str> > &v)
{
	for (int i = a; i <= b; i++)
	{
		const Str &s = f.lines[i].text;
		for (size_t k = s.find ('['); k != Str::npos; k = s.find ('[', k + 1))
		{
			size_t m = s.find ("](", k), e = m == Str::npos ? m : s.find (')', m);
			if (e == Str::npos || s.find ('[', k + 1) < m) continue;
			bool image = k && s[k - 1] == '!';
			v.push_back ({ image ? Str () : s.substr (k + 1, m - k - 1), s.substr (image ? k - 1 : k, e - k + 1 + image) });
		}
	}
}
static Marks words (const Str &t) { Marks v; for (const Str &x : split (t, ' ')) if (x.size () > 3) v.push_back (std::hash<Str> () (x)); std::sort (v.begin (), v.end ()); return v; }
// pour chaque morceau neuf, la ligne de l'ancien qu'il remplace (celui qui a le plus de ses mots, dans l'ordre), -1 : aucun
static std::vector<int> replaced (const std::vector<Tok> &was, size_t i, size_t i1, const std::vector<Tok> &now, size_t j, size_t j1)
{
	const size_t n = i1 - i, m = j1 - j;
	std::vector<int> r (m, -1);
	if (!n || !m || n * m > 40000) return r;
	std::vector<Marks> a, b;
	for (size_t k = i; k < i1; k++) a.push_back (words (was[k].text));
	for (size_t k = j; k < j1; k++) b.push_back (words (now[k].text));
	std::vector<std::vector<int> > t (n + 1, std::vector<int> (m + 1, 0));
	auto sc = [&] (size_t x, size_t y) { return was[i + x].kind != now[j + y].kind || was[i + x].a < 0 ? 0 : 1 + 4 * shared (a[x], b[y]); };
	for (size_t x = n; x-- > 0; ) for (size_t y = m; y-- > 0; ) t[x][y] = std::max ({ t[x + 1][y], t[x][y + 1], t[x + 1][y + 1] + sc (x, y) });
	for (size_t x = 0, y = 0; x < n && y < m; )
	{
		if (sc (x, y) && t[x][y] == t[x + 1][y + 1] + sc (x, y)) { r[y] = was[i + x].a; x++; y++; }
		else if (t[x][y] == t[x + 1][y]) x++; else y++;
	}
	return r;
}
static bool blank (const Source &f, int i) { return trim (f.lines[i].text).empty (); }
static Str join_lines (const Source &f, std::vector<Str> &v)
{
	Str o = f.bom ? "\xEF\xBB\xBF" : "";
	for (size_t i = 0; i < v.size (); i++) { if (i) o += f.crlf ? "\r\n" : "\n"; o += v[i]; }
	return o;
}
static Str rewrite (const Source &f, const Import &im, const std::vector<Tok> &was, const std::vector<Tok> &now, int *count)
{
	// les habitudes du fichier
	Style st = { f.name.size () < 4 || fold (f.name.substr (f.name.size () - 4)) != ".txt", false, false, 0, im.rule };
	int talkClose = 0, talkApart = 0;
	bool lastTalk = false;
	int dashes = 0, longs = 0, close = 0, apart = 0, width = 0, last = -1;
	for (const Tok &x : was)
	{
		if (x.a < 0) continue;
		if (x.kind == PK_PARA)
		{
			Str l = trim (f.lines[x.a].text);
			if (starts (x.text, "\xE2\x80\x94 ")) { if (starts (l, "- ")) dashes++; else longs++; }
			if (x.b > x.a) for (int i = x.a; i <= x.b; i++) { int k = 0; for (char c : f.lines[i].text) k += ((unsigned char) c & 0xC0) != 0x80; width = std::max (width, k); }
			if (last >= 0) { if (x.a == last + 1) close++; else apart++; if (lastTalk && starts (x.text, "\xE2\x80\x94")) { if (x.a == last + 1) talkClose++; else talkApart++; } }
			lastTalk = starts (x.text, "\xE2\x80\x94");
			last = x.b;
		}
		else last = -1;
	}
	st.dash = dashes > longs;
	st.tight = f.lineIsParagraph && close > apart;
	st.wrap = f.lineIsParagraph ? 0 : std::min (width, 100);

	std::vector<Str> out;
	size_t L = 0;							// la prochaine ligne du fichier
	auto free = [&] (const Str &l) { return f.lineIsParagraph || alone (l); };
	auto gap = [&] { if (!st.tight && out.size () && !trim (out.back ()).empty ()) out.push_back (""); };
	Match m = align (keys (was), keys (now));
	size_t j = 0;
	for (size_t i = 0; i <= was.size (); )
	{
		// ce qui n'est pas commun, jusqu'au prochain morceau commun
		size_t i1 = i;
		while (i1 < was.size () && m[i1] < 0) i1++;
		size_t j1 = i1 < was.size () ? (size_t) m[i1] : now.size ();
		if (i1 > i || j1 > j)
		{
			std::vector<bool> paired (i1 - i, false);
			std::vector<std::pair<Str, Str> > links;
			int first = -1, end = -1;
			for (size_t k = i; k < i1; k++) if (was[k].a >= 0) { if (first < 0) first = was[k].a; end = was[k].b; if (was[k].kind == PK_PARA) find_links (f, was[k].a, was[k].b, links); }
			if (first >= 0) while ((int) L < first) out.push_back (f.lines[L++].text);
			const bool near = first > 0 && !blank (f, first - 1);	// (colle au precedent : il le reste)
			std::vector<std::pair<int, Str> > kept;					// (une image, une balise entre deux paragraphes : elle reste)
			if (first >= 0)
			{
				std::vector<bool> gone (f.lines.size (), false);
				for (size_t k = i; k < i1; k++) for (int q = was[k].a; q >= 0 && q <= was[k].b; q++) gone[q] = true;
				for (int q = first; q <= end; q++) if (!gone[q] && !blank (f, q)) kept.push_back ({ q, f.lines[q].text });
				L = (size_t) end + 1;
			}
			bool wrote = false, list = j > 0 && now[j - 1].kind == PK_PARA && listed (now[j - 1].text), talk = j > 0 && now[j - 1].kind == PK_PARA && starts (now[j - 1].text, "\xE2\x80\x94");
			const std::vector<int> old = replaced (was, i, i1, now, j, j1);
			size_t nk = 0;
			for (size_t k = j; k < j1; k++)
			{
				const Tok &x = now[k];
				for (; old[k - j] >= 0 && nk < kept.size () && kept[nk].first < old[k - j]; nk++) { gap (); out.push_back (kept[nk].second); wrote = true; list = talk = false; }
				std::vector<Str> ls;
				bool isList = false, isTalk = x.kind == PK_PARA && starts (x.text, "\xE2\x80\x94");
				if (x.kind == PK_PARA)
				{
					ls = wrap (para_text (x.text, st, links), st.wrap);
					isList = listed (x.text);
				}
				else
				{
					int old = -1;
					for (size_t q = i; q < i1 && old < 0; q++) if (!paired[q - i] && was[q].kind == x.kind) { paired[q - i] = true; old = (int) q; }
					if (old >= 0 && was[old].a < 0) continue;	// (le nom du fichier ou du dossier le disait)
					static const int ROLE[] = { 0, 0, RO_SCENE, RO_CHAPTER, RO_PART, RO_BOOK };
					Str t = x.text;
					for (char &c : t) if (c == '\n') c = ' ';
					Str h;
					if (old >= 0 && x.kind != PK_SEP) { const Str &s = f.lines[was[old].a].text; size_t q = s.find_first_not_of (" \t"); while (q != Str::npos && q < s.size () && s[q] == '#') { h += '#'; q++; } }
					else if (x.kind != PK_SEP) h = Str ((size_t) head_level (im.rule, ROLE[x.kind]), '#');
					if (x.kind == PK_SEP) ls = { "***" };
					else if (h.empty () && x.kind == PK_SCENE) { if (k > j || i) ls = { "***" }; else continue; }	// (ce fichier n'a pas de titres de scene)
					else if (h.empty () && old < 0 && x.kind != PK_CHAPTER) continue;
					else ls = { h.empty () ? t : h + " " + t };
				}
				(*count)++;
				if (!(list && isList) && !(talk && isTalk && talkClose > talkApart) && !(near && !wrote && x.kind == PK_PARA && free (ls[0]))) gap ();
				list = isList; talk = isTalk;
				out.insert (out.end (), ls.begin (), ls.end ());
				wrote = true;
			}
			if (!wrote) for (size_t k = i; k < i1; k++) if (was[k].a >= 0) (*count)++;
			for (; nk < kept.size (); nk++) { gap (); out.push_back (kept[nk].second); wrote = true; }
			// une ligne vide, et une seule, avant la suite
			if (L < f.lines.size ())
			{
				if (!blank (f, (int) L)) { if (wrote && (first < 0 || !free (f.lines[L].text))) gap (); }
				else if (out.empty () || trim (out.back ()).empty ()) while (L < f.lines.size () && blank (f, (int) L)) L++;
			}
		}
		if (i1 >= was.size ()) break;
		if (was[i1].a >= 0) while ((int) L <= was[i1].b) out.push_back (f.lines[L++].text);
		i = i1 + 1; j = j1 + 1;
	}
	while (L < f.lines.size ()) out.push_back (f.lines[L++].text);
	while (out.size () > 1 && out.back ().empty () && out[out.size () - 2].empty ()) out.pop_back ();
	if (out.empty () || !out.back ().empty ()) out.push_back ("");
	return join_lines (f, out);
}
// une scene neuve va dans le fichier de sa voisine ; un chapitre neuf, dans un fichier a lui si chaque chapitre a le sien
static void settle (Novel &n, const Import &im, std::map<Str, Str> &fresh)
{
	std::map<Str, int> chaps;					// combien de chapitres par fichier
	for (Part &p : n.parts) for (Chapter &c : p.chapters)
	{
		Str near;
		for (Scene &s : c.scenes) if (!s.source.empty ()) { near = s.source; break; }
		if (near.empty ()) continue;
		chaps[near]++;
		for (Scene &s : c.scenes) { if (s.source.empty ()) s.source = near; near = s.source; }
	}
	if (chaps.empty ()) return;
	Str before;
	for (Part &p : n.parts) for (Chapter &c : p.chapters)
	{
		if (c.scenes.empty ()) continue;
		if (!c.scenes[0].source.empty ()) { before = c.scenes.back ().source; continue; }
		if (before.empty ()) continue;				// (avant le premier fichier : rien ne dit ou)
		if (chaps[before] > 1) { for (Scene &s : c.scenes) s.source = before; continue; }
		// « 03-la-crue.md » -> « 03b-la-cle.md » : juste apres lui dans l'ordre des noms
		size_t sl = before.rfind ('/'), dot = before.rfind ('.');
		Str dir = sl == Str::npos ? Str () : before.substr (0, sl + 1), stem = before.substr (dir.size (), dot - dir.size ()), ext = before.substr (dot);
		size_t e = stem.size ();
		while (e && !(stem[e - 1] >= '0' && stem[e - 1] <= '9')) e--;
		Str g = slug (c.title), base = e ? stem.substr (0, e) : stem + "_", name;
		auto used = [&] (const Str &x) { for (const Source &f : im.files) if (source_path (f) == x) return true; return fresh.count (x) > 0; };
		for (char q = e ? 'b' : '2'; ; q++)
		{
			name = dir + base + q;
			if (used (name + (g.empty () ? "" : "-" + g) + ext) && q != 'z') continue;
			bool head = false;				// (« 03b- » deja pris par un autre titre : la lettre suivante)
			for (const Source &f : im.files) head = head || starts (source_path (f), (name + "-").c_str ()) || source_path (f) == name + ext;
			for (auto &kv : fresh) head = head || starts (kv.first, (name + "-").c_str ()) || kv.first == name + ext;
			if (!head || q == 'z') break;
		}
		name += (g.empty () ? "" : "-" + g) + ext;
		int h = head_level (im.rule, RO_CHAPTER);
		fresh[name] = h ? Str ((size_t) h, '#') + " " + c.title + "\n" : "";
		for (Scene &s : c.scenes) s.source = name;
		before = name;
	}
}
std::vector<FileChange> to_files (Novel &n, const Import &im, int *loose)
{
	std::vector<FileChange> out;
	std::map<Str, Str> fresh;
	settle (n, im, fresh);
	std::map<Str, std::vector<int> > src = by_source (n);
	if (loose) { *loose = (int) scene_ids (n).size (); for (auto &kv : src) *loose -= (int) kv.second.size (); }
	Trace tr;
	Novel old = build_import (im, &tr);
	std::map<Str, std::vector<int> > was = by_source (old);
	for (size_t i = 0; i < im.files.size (); i++)
	{
		const Source &f = im.files[i];
		Str p = source_path (f);
		if (f.use != US_TEXT || !src.count (p)) continue;
		std::vector<Tok> a = tokens (old, was[p]), b = tokens (n, src[p]);
		if (keys (a) == keys (b)) continue;
		if (!place (a, tr[i])) { if (loose) *loose += (int) src[p].size (); continue; }	// (jamais vu : mieux vaut ne pas y toucher)
		FileChange c = { p, "", 0, false };
		c.data = rewrite (f, im, a, b, &c.paras);
		if (c.paras) out.push_back (c);
	}
	for (auto &kv : fresh)
	{
		FileChange c = { kv.first, kv.second, 0, true };
		Style st = { true, false, false, 0, im.rule };
		bool first = true;
		for (int id : src[kv.first])
		{
			const Scene *s = scene_at (n, id);
			int h = head_level (im.rule, RO_SCENE);
			if (!s->title.empty () && h) c.data += "\n" + Str ((size_t) h, '#') + " " + s->title + "\n";
			else if (!first) c.data += "\n***\n";
			first = false;
			for (const Str &x : paras (*s->text)) { c.data += "\n" + para_text (x, st, {}) + "\n"; c.paras++; }
		}
		out.push_back (c);
	}
	if (loose) for (auto &kv : src)					// (un fichier que le depot n'a plus)
	{
		bool here = fresh.count (kv.first) > 0;
		for (const Source &f : im.files) here = here || source_path (f) == kv.first;
		if (!here) *loose += (int) kv.second.size ();
	}
	return out;
}

// ---- les fichiers -> le roman -----------------------------------------------------------------------------------------------------
Taken take_files (Novel &n, const Import &before, const Import &now, const char *remark)
{
	Taken r;
	Import after = now;
	for (Source &f : after.files) for (const Source &x : before.files) if (source_path (x) == source_path (f)) f.lineIsParagraph = x.lineIsParagraph;
	Novel a = build_import (before), b = build_import (after);
	std::map<Str, std::vector<int> > sa = by_source (a), sb = by_source (b), sn = by_source (n);
	std::vector<int> order = scene_ids (b);
	std::map<int, int> home;					// une scene de b -> la scene du roman
	std::map<Str, bool> had;
	for (const Source &f : before.files) had[source_path (f)] = true;
	std::vector<int> drop;
	for (auto &kv : sb)						// 1. ce qui existe des deux cotes
	{
		if (!sn.count (kv.first)) continue;
		std::vector<const Scene *> xa = scenes_of (a, sa[kv.first]), xb = scenes_of (b, kv.second), xn = scenes_of (n, sn[kv.first]);
		Match an = pair_scenes (xa, xn), ab = pair_scenes (xa, xb);
		for (size_t i = 0; i < xa.size (); i++)
		{
			Scene *s = an[i] < 0 ? 0 : scene_at (n, xn[an[i]]->id);
			if (ab[i] < 0) { if (s && *s->text == *xa[i]->text) drop.push_back (s->id); continue; }
			const Scene *t = xb[ab[i]];
			home[t->id] = s ? s->id : -1;				// (retiree du roman : elle le reste)
			if (!s) continue;
			bool ch = false;
			if (t->title != xa[i]->title && s->title == xa[i]->title) { s->title = t->title; ch = true; }
			std::vector<Clash> cl;
			Str m = merge3 (*xa[i]->text, *s->text, *t->text, &cl);
			if (m != *s->text) { s->text = text_of (m); ch = true; if (s->state == ST_TODO) s->state = ST_DRAFT; }
			for (const Clash &c : cl) { r.both++; s->remarks.push_back ({ c.mine.substr (0, c.mine.find ('\n')), Str (remark) + (c.theirs.empty () ? Str (" -") : " " + plain_text (c.theirs)) }); ch = true; }
			r.changed += ch;
			Where wa = find_scene (a, xa[i]->id), wb = find_scene (b, t->id), wn = find_scene (n, s->id);
			const Str &ta = a.parts[wa.part].chapters[wa.chapter].title, &tb = b.parts[wb.part].chapters[wb.chapter].title;
			Str &tn = n.parts[wn.part].chapters[wn.chapter].title;
			if (ta != tb && tn == ta) { tn = tb; if (!ch) r.changed++; }
		}
	}
	int prev = 0;							// 2. ce que le depot a de plus, a sa place
	std::map<std::pair<int, int>, int> chap;			// un chapitre de b -> une scene du roman qui est dedans
	for (int id : order) { auto it = home.find (id); Where w = find_scene (b, id); if (it != home.end () && it->second > 0) chap[{ w.part, w.chapter }] = it->second; }
	for (int id : order)
	{
		auto it = home.find (id);
		if (it != home.end ()) { if (it->second > 0) prev = it->second; continue; }
		const Scene *t = scene_at (b, id);
		if (had.count (t->source) && !sn.count (t->source)) continue;	// (un fichier que le roman n'a jamais pris)
		Where w = find_scene (b, id), at = find_scene (n, prev);
		Scene s = *t;
		s.id = 0;
		int no;
		auto in = chap.find ({ w.part, w.chapter });
		if (in == chap.end ())					// un chapitre neuf
		{
			const Part &p = b.parts[w.part];
			no = add_chapter (n, at.ok () ? at.part : 0, at.ok () ? at.chapter + 1 : 0, p.chapters[w.chapter].title);
			if (w.chapter == 0 && p.opens && w.part) { Where c; chapter_at (n, no, &c); start_book (n, c.part, c.chapter, p.book); }
			prev = add_scene (n, no, 0, s);
		}
		else
		{
			Where c = find_scene (n, prev), d = find_scene (n, in->second);
			bool same = c.part == d.part && c.chapter == d.chapter;
			prev = add_scene (n, chapter_number (n, d.part, d.chapter), same ? c.scene + 1 : 0, s);
		}
		chap[{ w.part, w.chapter }] = prev;
		r.added++;
	}
	for (int id : drop) if (scene_ids (n).size () > 1 && remove_scene (n, id)) r.removed++;	// 3. ce qu'il n'a plus
	if (drop.size ()) for (Part &p : n.parts)			// (un chapitre reste sans scene s'en va avec elle)
		for (size_t c = p.chapters.size (); c-- > 0; ) if (p.chapters[c].scenes.empty () && p.chapters.size () > 1) p.chapters.erase (p.chapters.begin () + (long) c);
	return r;
}

} // namespace ms
