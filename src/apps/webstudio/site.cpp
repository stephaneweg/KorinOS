//
// site.cpp -- les fichiers du site, ses classes, ses liens (site.h)
//
#include "site.h"
#include <algorithm>
#include <set>
#include <string.h>

namespace ws {

static void add (Strs &v, const Str &s) { if (!s.empty () && std::find (v.begin (), v.end (), s) == v.end ()) v.push_back (s); }
static void learn_css (const Str &css, int line, const Str &rel, Known &k)
{
	std::vector<Tok> t;
	int st = 0;
	for (const Str &l : split (css, '\n'))
	{
		st = lex_line (L_CSS, st, l, t);
		for (const Tok &x : t) if (x.k == T_SELECTOR)
			for (int i = x.at; i < x.at + x.len; )
			{
				char c = l[(size_t) i];
				int a = ++i;
				if (c != '.' && c != '#') continue;
				while (i < x.at + x.len && ident_char ((unsigned char) l[(size_t) i])) i++;
				Str n = l.substr ((size_t) a, (size_t) (i - a));
				add (c == '.' ? k.classes : k.ids, n);
				k.defs.insert ({ c + n, { rel, line } });
			}
		line++;
	}
}
void Site::learn (const Entry &e, Known &k)
{
	k = Known ();
	k.size = e.size; k.time = e.time;
	if (is_image (e.rel)) { image_size (path (e.rel), &k.w, &k.h); return; }
	if (e.size > 2 << 20) return;
	Str s;
	if (ext_of (e.rel) == "css") { if (read_all (path (e.rel), s)) learn_css (s, 0, e.rel, k); return; }
	if (!is_page (e.rel) || !read_all (path (e.rel), s)) return;
	std::vector<Tag> t;
	parse_tags (s, t);
	for (const Tag &x : t)
	{
		if (x.name == "style") { int l, c; line_col (s, x.textAt, &l, &c); learn_css (x.text, l, e.rel, k); }
		Str id = trim (x.val ("id"));
		add (k.ids, id);
		for (const Str &c : split (replaced (replaced (x.val ("class"), "\n", " "), "\t", " "), ' ')) if (c.find ('<') == Str::npos) add (k.classes, trim (c));
	}
}
bool Site::scan ()
{
	std::vector<Entry> now;
	walk (root, now);
	bool other = now.size () != files.size ();
	for (size_t i = 0; !other && i < now.size (); i++) other = now[i].rel != files[i].rel || now[i].dir != files[i].dir;
	files = now;
	if (other) { m_index.clear (); for (size_t i = 0; i < files.size (); i++) m_index[files[i].rel] = i; }
	for (const Entry &e : files)
	{
		if (e.dir) continue;
		Known &k = m_known[e.rel];
		if (k.time != e.time || k.size != e.size || !k.time) learn (e, k);
	}
	if (other) for (auto i = m_known.begin (); i != m_known.end (); ) { if (m_index.count (i->first)) ++i; else i = m_known.erase (i); }
	return other;
}
const Entry *Site::file (const Str &rel) const { auto k = m_index.find (rel); return k == m_index.end () ? 0 : &files[k->second]; }
Strs Site::classes () const { std::set<Str> s; for (auto &k : m_known) s.insert (k.second.classes.begin (), k.second.classes.end ()); return Strs (s.begin (), s.end ()); }
Strs Site::ids () const { std::set<Str> s; for (auto &k : m_known) s.insert (k.second.ids.begin (), k.second.ids.end ()); return Strs (s.begin (), s.end ()); }
bool Site::style_of (const Str &sel, Spot &out) const { for (auto &k : m_known) { auto d = k.second.defs.find (sel); if (d != k.second.defs.end ()) { out = d->second; return true; } } return false; }
Str Site::rel (const Str &p) const { return begins (p, (root + "/").c_str ()) ? p.substr (root.size () + 1) : p; }
long long Site::total () const { long long n = 0; for (const Entry &e : files) n += e.size; return n; }
int Site::count () const { int n = 0; for (const Entry &e : files) n += !e.dir; return n; }

// ---- les liens -----------------------------------------------------------------------------------------------------------------------
static Str tidy (const Str &p)				// « a/../b/./c » ; ce qui sort du site : « ../ » en tete
{
	Strs o;
	bool end = ends (p, "/") || ends (p, "/.") || ends (p, "/..");
	for (const Str &s : split (p, '/'))
	{
		if (s.empty () || s == ".") continue;
		if (s == ".." && !o.empty () && o.back () != "..") o.pop_back ();
		else o.push_back (s);
	}
	Str r;
	for (const Str &s : o) r += (r.empty () ? "" : "/") + s;
	return end && !r.empty () ? r + "/" : r;
}
Link follow (const Str &from, const Str &h0)
{
	Link l;
	Str h = trim (h0);
	if (h.empty ()) return l;
	if (has (h, "{{") || has (h, "<?") || has (h, "${") || h[0] == '@') { l.kind = LK_OTHER; return l; }
	size_t c = h.find (':'), s = h.find_first_of ("/?#");
	if (begins (h, "//") || begins (lower (h), "http:") || begins (lower (h), "https:")) { l.kind = LK_OUT; l.rel = h; return l; }
	if (c != Str::npos && (s == Str::npos || c < s)) { l.kind = LK_OTHER; return l; }
	size_t a = h.find ('#');
	if (a != Str::npos) { l.anchor = url_decode (h.substr (a + 1)); h.erase (a); }
	size_t q = h.find ('?');
	if (q != Str::npos) h.erase (q);
	if (h.empty ()) { l.kind = LK_ANCHOR; l.rel = from; return l; }
	h = url_decode (h);
	l.kind = LK_FILE;
	l.rel = h[0] == '/' ? tidy (h) : tidy (join (dir_name (from), h));
	return l;
}
Str target_of (const Site &s, const Link &l)
{
	if (l.kind != LK_FILE && l.kind != LK_ANCHOR) return "";
	Str r = l.rel;
	bool dir = r.empty () || r.back () == '/';
	if (dir && !r.empty ()) r.pop_back ();
	const Entry *e = s.file (r);
	if (e && !e->dir) return dir ? Str () : r;
	if (r.empty () || (e && e->dir)) for (const char *i : { "index.html", "index.htm", "index.php" }) if (s.file (join (r, i))) return join (r, i);
	return "";
}
Str link_to (const Str &from, const Str &rel)
{
	Strs a = split (dir_name (from), '/'), b = split (rel, '/');
	if (a.size () == 1 && a[0].empty ()) a.clear ();
	size_t k = 0;
	while (k < a.size () && k + 1 < b.size () && a[k] == b[k]) k++;
	Str o;
	for (size_t i = k; i < a.size (); i++) o += "../";
	for (size_t i = k; i < b.size (); i++) o += (i > k ? "/" : "") + b[i];
	return url_encode (o);
}

} // namespace ws
