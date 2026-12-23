//
// docs.cpp -- les fichiers ouverts : onglets, enregistrer, verifier ; creer, renommer, effacer ; ce qui a change ailleurs
//
#include "ui.h"
#include <algorithm>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

long g_tabs;
static double secs () { struct timespec t; clock_gettime (CLOCK_MONOTONIC, &t); return (double) t.tv_sec + (double) t.tv_nsec / 1e9; }
static Hots s_hots;
static int s_first;							// le premier onglet montre
static void shown_changed () { layout_all (); ribbon_state (); panel_problems (); pane_dirty (); }

int dirty_count () { int n = 0; for (auto &d : g.docs) n += d->kind == DK_CODE && d->code.dirty (); return n; }
void tabs_dirty () { ui_view_dirty (g_tabs); }
void check_doc (Doc *d)
{
	if (d->kind != DK_CODE) return;
	d->checked = d->code.version ();
	check_file (g.site, d->rel, d->code.plain (), d->problems);
	std::stable_sort (d->problems.begin (), d->problems.end (), [] (const Problem &a, const Problem &b) { return a.line != b.line ? a.line < b.line : a.col < b.col; });
}
void show_doc (int i)
{
	g.cur = g.docs.empty () ? -1 : std::max (0, std::min (i, (int) g.docs.size () - 1));
	if (g.cur >= 0 && g.cur < s_first) s_first = g.cur;
	Doc *d = g.doc ();
	shown_changed ();
	if (d && (d->kind == DK_CODE || d->kind == DK_DIFF)) { g_code.reveal (); ui_w_focus (g_code.view); }
}
static bool load (Doc *d)
{
	Str s, p = g.site.path (d->rel);
	if (!read_all (p, s)) return false;
	d->time = file_time (p); d->size = (long long) s.size (); d->gone = false;
	if (d->kind == DK_IMAGE)
	{
		if (d->image) ui_image_free (d->image);
		d->image = ui_image_load ((long) p.c_str ());
		image_size (p, &d->iw, &d->ih);
		return true;
	}
	Pos c = d->code.caret;
	d->code.lang = lang_of (d->rel);
	d->code.set (s);
	d->code.go (d->code.clamp (c), false);
	check_doc (d);
	return true;
}
Doc *open_file (const Str &rel, int line, int col, int len)
{
	int at = -1;
	for (size_t i = 0; i < g.docs.size (); i++) if ((g.docs[i]->kind == DK_CODE || g.docs[i]->kind == DK_IMAGE) && g.docs[i]->rel == rel) at = (int) i;
	const Str p = g.site.path (rel);
	if (at < 0)
	{
		if (!exists (p)) { status (Str (TR ("Ce fichier n'existe plus :")) + " " + rel); return 0; }
		if (is_database (rel)) { go_space (SP_DATA); for (const DataRow &r : data_rows ()) if (r.kind == 0 && r.base == rel) { data_pick (r); break; } return 0; }
		std::unique_ptr<Doc> d (new Doc);
		d->rel = rel;
		d->kind = is_image (rel) && ext_of (rel) != "svg" ? DK_IMAGE : DK_CODE;
		long long n = file_size (p);
		if (d->kind == DK_CODE && (n > 4 << 20 || !is_text (rel)))
		{
			Str s;
			if (n > 4 << 20 || !read_all (p, s) || s.find ('\0') != Str::npos) { if (ui_assoc_open ((long) real_path (p).c_str ()) <= 0) status (TR ("WebStudio n'ouvre pas ce genre de fichier.")); return 0; }
		}
		if (!load (d.get ())) { status (Str (TR ("Lecture impossible :")) + " " + rel); return 0; }
		at = g.cur >= 0 ? g.cur + 1 : (int) g.docs.size ();
		g.docs.insert (g.docs.begin () + at, std::move (d));
	}
	if (g.space != SP_FILES) go_space (SP_FILES);
	Doc *d = g.docs[(size_t) at].get ();
	show_doc (at);
	if (line >= 0 && d->kind == DK_CODE) { d->code.go (d->code.clamp ({ line, col }), false); if (len) d->code.go (d->code.clamp ({ line, col + len }), true); g_code.reveal (true); }
	pane_reveal (rel);
	return d;
}
Doc *open_page (int kind, const Str &title)
{
	if (g.space != SP_FILES) go_space (SP_FILES);
	for (size_t i = 0; i < g.docs.size (); i++) if (g.docs[i]->kind == kind) { show_doc ((int) i); return g.docs[i].get (); }
	std::unique_ptr<Doc> d (new Doc);
	d->kind = kind; d->title = title;
	int at = g.cur >= 0 ? g.cur + 1 : 0;
	g.docs.insert (g.docs.begin () + at, std::move (d));
	show_doc (at);
	return g.docs[(size_t) at].get ();
}
void open_diff (const Str &title, const Str &diff)
{
	int at = -1;
	for (size_t i = 0; i < g.docs.size (); i++) if (g.docs[i]->kind == DK_DIFF) at = (int) i;
	if (at < 0) { std::unique_ptr<Doc> d (new Doc); d->kind = DK_DIFF; at = g.cur >= 0 ? g.cur + 1 : 0; g.docs.insert (g.docs.begin () + at, std::move (d)); }
	Doc *d = g.docs[(size_t) at].get ();
	d->title = title; d->top = d->left = 0;
	d->code.lang = L_TEXT;
	d->code.set (diff);
	show_doc (at);
}
bool save_doc (Doc *d)
{
	if (d->kind != DK_CODE) return true;
	const Str p = g.site.path (d->rel);
	if (!d->gone && exists (p) && file_time (p) != d->time && !sure ("Enregistrer", fmt (TR ("« %s » a été changé par un autre programme. L'enregistrer remplacera ces changements."), d->rel.c_str ()))) return false;
	Str s = d->code.text ();
	if (!write_all (p, s)) { tell ("Enregistrer", fmt (TR ("« %s » n'a pas pu être enregistré : %s"), d->rel.c_str (), strerror (errno))); return false; }
	d->code.saved ();
	d->time = file_time (p); d->size = (long long) s.size (); d->gone = false;
	return true;
}
static void saved (const Str &what)
{
	site_changed ();
	srv_reload ();
	status (what);
	tabs_dirty ();
	ribbon_state ();
}
bool save_all ()
{
	int n = 0;
	for (auto &d : g.docs) if (d->kind == DK_CODE && d->code.dirty ()) { if (!save_doc (d.get ())) return false; n++; }
	if (n) saved (TR ("Tout est enregistré."));
	return true;
}
bool close_doc (int i)
{
	if (i < 0 || i >= (int) g.docs.size ()) return true;
	Doc *d = g.docs[(size_t) i].get ();
	if (d->kind == DK_CODE && d->code.dirty ())
	{
		long r = ui_message ((long) "WebStudio", (long) fmt (TR ("Enregistrer les changements de « %s » ?"), base_name (d->rel).c_str ()).c_str (), UM_YESNOCANCEL);
		redraw_all ();
		if (r == 0 || (r == 1 && !save_doc (d))) return false;
		if (r == 1) { site_changed (); srv_reload (); }
	}
	if (d->image) ui_image_free (d->image);
	g_code.attach (0, 0, 0, 0);
	g.docs.erase (g.docs.begin () + i);
	show_doc (g.cur > i ? g.cur - 1 : g.cur);
	return true;
}
bool close_docs () { while (!g.docs.empty ()) if (!close_doc ((int) g.docs.size () - 1)) return false; return true; }
void docs_tick ()
{
	double t = secs ();
	Doc *d = g.doc ();
	if (d && d->kind == DK_CODE && d->checked != d->code.version () && t - d->typed > 0.4)
	{
		check_doc (d);
		ui_view_dirty (g_code.view);
		panel_problems ();
	}
}
void docs_look ()
{
	if (!g.site.open ()) return;
	site_changed ();
	for (auto &x : g.docs)
	{
		Doc *d = x.get ();
		if (d->kind != DK_CODE && d->kind != DK_IMAGE) continue;
		const Str p = g.site.path (d->rel);
		if (!exists (p)) { d->gone = true; continue; }
		long long t = file_time (p);
		if (t == d->time) continue;
		if (d->kind == DK_IMAGE || !d->code.dirty ()) load (d);		// (modifie ici aussi : save_doc le demandera)
	}
	ui_view_dirty (g_code.view);
	tabs_dirty ();
	panel_problems ();
}

// ---- les fichiers du site ------------------------------------------------------------------------------------------------------------------------
void site_changed ()
{
	g.site.scan ();
	for (auto &d : g.docs) d->checked = -1;				// (un lien peut mener quelque part, maintenant)
	pane_dirty ();
	site_dirty ();
	if (g_repo.git) source_read ();
}
void create_file (const Str &rel, bool folder)
{
	const Str p = g.site.path (rel);
	if (!relative_ok (rel) || rel.empty ()) { status (TR ("Ce nom ne convient pas.")); return; }
	if (exists (p)) { if (folder) status (TR ("Ce dossier existe déjà.")); else open_file (rel); return; }
	bool ok = folder ? make_dirs (p) : is_database (rel) ? data_make (p) : write_all (p, new_file_text (rel));
	if (!ok) { tell ("WebStudio", fmt (TR ("« %s » n'a pas pu être créé : %s"), rel.c_str (), strerror (errno))); return; }
	site_changed ();
	srv_reload ();
	if (folder) pane_reveal (rel);
	else if (Doc *d = open_file (rel); d && is_page (rel)) { size_t k = d->code.plain ().find ("<body>\n"); if (k != Str::npos) { d->code.go (d->code.place (k + 7), false); g_code.reveal (); } }
}
void ask_file (const Str &proposed, bool folder)
{
	Str dir = begins (proposed, ".data/") ? Str () : pane_dir (), s = dir.empty () ? proposed : join (dir, proposed);
	if (!folder && !proposed.empty ()) { Str e = ext_of (proposed), b = s.substr (0, s.size () - e.size () - 1); for (int k = 2; exists (g.site.path (s)); k++) s = b + "-" + num (k) + "." + e; }
	if (!ask (folder ? "Nouveau dossier" : "Nouveau fichier", folder ? "Nom du dossier, depuis la racine du site :" : "Nom du fichier, depuis la racine du site :", s)) return;
	s = trim (s);
	while (begins (s, "/")) s.erase (0, 1);
	while (ends (s, "/")) s.pop_back ();
	if (!s.empty ()) create_file (s, folder);
}
void move_docs (const Str &from, const Str &to)
{
	for (auto &d : g.docs)
	{
		if (d->rel == from) d->rel = to;
		else if (begins (d->rel, (from + "/").c_str ())) d->rel = to + d->rel.substr (from.size ());
		else continue;
		d->code.lang = lang_of (d->rel);
		d->checked = -1;
	}
}
static Strs users_of (const Str &rel)						// les pages et les feuilles qui y menent
{
	Strs v;
	for (const Entry &e : g.site.files)
	{
		if (e.dir || e.size > 2 << 20 || e.rel == rel || (!is_page (e.rel) && ext_of (e.rel) != "css")) continue;
		Str s;
		if (!read_all (g.site.path (e.rel), s)) continue;
		bool hit = false;
		auto look = [&] (const Str &h) { Link l = follow (e.rel, h); if (l.kind == LK_FILE && (target_of (g.site, l) == rel || begins (l.rel, (rel + "/").c_str ()))) hit = true; };
		if (is_page (e.rel)) { std::vector<Tag> t; parse_tags (s, t); for (const Tag &x : t) for (const char *a : { "href", "src", "poster" }) if (x.get (a)) look (x.val (a)); }
		for (size_t k = 0; !hit && (k = s.find ("url(", k)) != Str::npos; k += 4) { size_t b = s.find (')', k); if (b == Str::npos) break; Str u = trim (s.substr (k + 4, b - k - 4)); if (u.size () > 1 && (u[0] == '"' || u[0] == '\'')) u = u.substr (1, u.size () - 2); look (u); }
		if (hit) v.push_back (e.rel);
	}
	return v;
}
void rename_file (const Str &rel)
{
	if (rel.empty ()) { status (TR ("Choisissez d'abord un fichier ou un dossier.")); return; }
	Str s = rel;
	if (!ask ("Renommer", "Nouveau nom, depuis la racine du site :", s) || trim (s) == rel) return;
	s = trim (s);
	while (begins (s, "/")) s.erase (0, 1);
	if (s.empty () || !relative_ok (s) || begins (s, (rel + "/").c_str ())) { status (TR ("Ce nom ne convient pas.")); return; }
	if (exists (g.site.path (s))) { tell ("Renommer", fmt (TR ("« %s » existe déjà."), s.c_str ())); return; }
	bool folder = is_dir (g.site.path (rel));
	Strs users = users_of (rel);
	if (!users.empty () && !save_all ()) return;
	make_dirs (dir_name (g.site.path (s)));
	if (rename (g.site.path (rel).c_str (), g.site.path (s).c_str ()) != 0) { tell ("Renommer", strerror (errno)); return; }
	move_docs (rel, s);
	site_changed ();
	if (!users.empty () && !folder)
	{
		Str l;
		for (size_t i = 0; i < users.size () && i < 8; i++) l += "\n    " + users[i];
		if (users.size () > 8) l += "\n    ...";
		if (ui_message ((long) TR ("Renommer"), (long) (replaced (fmt (TR ("%d fichier(s) mènent à « %s ». Corriger leurs liens ?"), (int) users.size (), rel.c_str ()), " ?", "\xC2\xA0?") + "\n" + l).c_str (), UM_YESNO) == 1)
			for (const Str &u : users)
			{
				Str t, o;
				if (!read_all (g.site.path (u), t)) continue;
				for (size_t i = 0; i < t.size (); )			// chaque adresse entre guillemets, ou dans url( )
				{
					char q = t[i];
					bool url = q == '(' && i >= 3 && t.compare (i - 3, 3, "url") == 0;
					o += q;
					i++;
					if (q != '"' && q != '\'' && !url) continue;
					size_t e = t.find (url ? ')' : q, i);
					if (e == Str::npos || e - i > 500 || (url && (t[i] == '"' || t[i] == '\''))) continue;
					Str h = t.substr (i, e - i), tail;
					size_t k = h.find_first_of ("?#");
					if (k != Str::npos) tail = h.substr (k);
					Link l2 = h.empty () || has (h, "\n") ? Link () : follow (u, h);
					if (l2.kind == LK_FILE && l2.rel == rel) o += (h[0] == '/' ? "/" + url_encode (s) : link_to (u, s)) + tail;
					else o += h;
					i = e;
				}
				if (o != t) write_all (g.site.path (u), o);
			}
		docs_look ();
	}
	pane_reveal (s);
	srv_reload ();
	shown_changed ();
	redraw_all ();
}
void delete_file (const Str &rel)
{
	if (rel.empty ()) { status (TR ("Choisissez d'abord un fichier ou un dossier.")); return; }
	const Str p = g.site.path (rel);
	bool folder = is_dir (p);
	if (!sure ("Supprimer", folder ? fmt (TR ("Supprimer le dossier « %s » et tout ce qu'il contient ?"), rel.c_str ()) : fmt (TR ("Supprimer « %s » ?"), rel.c_str ()))) return;
	if (!(folder ? remove_tree (p) : unlink (p.c_str ()) == 0)) tell ("Supprimer", strerror (errno));
	for (size_t i = g.docs.size (); i-- > 0; ) if (g.docs[i]->rel == rel || begins (g.docs[i]->rel, (rel + "/").c_str ())) { g.docs[i]->code.saved (); close_doc ((int) i); }
	data_open ();
	site_changed ();
	srv_reload ();
	redraw_all ();
}
static bool copy_in (const Str &from, const Str &to)
{
	if (!is_dir (from)) { Str s; return read_all (from, s) && write_all (to, s); }
	std::vector<Entry> e;
	walk (from, e);
	bool ok = make_dirs (to);
	for (const Entry &x : e) { Str s; ok = (x.dir ? make_dirs (join (to, x.rel)) : read_all (join (from, x.rel), s) && write_all (join (to, x.rel), s)) && ok; }
	return ok;
}
void add_files (const Strs &paths, const Str &dir)
{
	int n = 0;
	Str last;
	for (const Str &p : paths)
	{
		if (p.empty () || !exists (p)) continue;
		Str rel = join (dir, base_name (p)), to = g.site.path (rel);
		if (real_path (to) == real_path (p) || begins (real_path (to), (real_path (p) + "/").c_str ())) continue;
		if (exists (to) && !sure ("Ajouter", fmt (TR ("« %s » existe déjà dans le site. Le remplacer ?"), rel.c_str ()))) continue;
		if (!copy_in (p, to)) { tell ("Ajouter", fmt (TR ("« %s » n'a pas pu être copié : %s"), base_name (p).c_str (), strerror (errno))); continue; }
		n++;
		last = rel;
	}
	if (!n) return;
	docs_look ();
	srv_reload ();
	pane_reveal (last);
	status (fmt (TR ("Fichiers ajoutés : %d"), n));
}

// ---- les problemes ----------------------------------------------------------------------------------------------------------------------------------
Str rule_text (const Problem &p) { return fmt (TR (RULES[p.rule].text), p.a.c_str (), p.b.c_str ()); }
void fix_problem (Doc *d, const Problem &p)
{
	Code &c = d->code;
	const Str &l = c.lines[(size_t) std::min (p.line, (int) c.lines.size () - 1)];
	Pos at = c.clamp ({ p.line, p.col });
	size_t end;
	switch (RULES[p.rule].fix)
	{
	case FX_CREATE: create_file (p.b.empty () ? p.a : p.b); return;
	case FX_ALT:
	{
		Str t = d->code.plain ();
		size_t o = c.offset (at), e = t.find ('>', o);
		if (e == Str::npos) return;
		if (t[e - 1] == '/') e--;
		while (e > o && blank (t[e - 1])) e--;
		c.replace (c.place (e), c.place (e), " alt=\"\"");
		c.left (false, false);
		break;
	}
	case FX_CLOSE: { Pos e = c.place ((size_t) atoll (p.b.c_str ())); c.replace (e, e, "</" + p.a + ">"); break; }
	case FX_LANG: end = l.find ('>', (size_t) at.col); if (end != Str::npos) c.replace ({ p.line, (int) end }, { p.line, (int) end }, " lang=\"" + Str ((const char *) ui_lang ()) + "\""); break;
	case FX_VIEWPORT:
		for (int i = 0; i < (int) c.lines.size (); i++) if (has (lower (c.lines[(size_t) i]), "<head")) { int n = i + 1 < (int) c.lines.size () ? i + 1 : i; c.replace ({ n, 0 }, { n, 0 }, (n > i ? c.indent_of (n) : Str ()) + "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n"); break; }
		break;
	case FX_DROP: c.replace (at, c.clamp ({ p.line, p.col + p.len }), ""); break;
	case FX_NOOPENER: end = l.find ('>', (size_t) at.col); if (end != Str::npos) c.replace ({ p.line, (int) end }, { p.line, (int) end }, " rel=\"noopener\""); break;
	default: return;
	}
	g_code.edited ();
	check_doc (d);
	panel_problems ();
}

// ---- les onglets --------------------------------------------------------------------------------------------------------------------------------------
static void tabs_paint (long, long w, long h)
{
	s_hots.clear ();
	ui_fill (0, 0, w, h, jet (TJ_FACE));
	ui_fill (0, h - 1, w, 1, jet (TJ_LINE));
	int n = (int) g.docs.size ();
	std::vector<int> ws;
	Strs names;
	for (auto &d : g.docs)
	{
		Str t = d->kind == DK_CODE || d->kind == DK_IMAGE ? base_name (d->rel) : Str (TR (d->title.c_str ()));
		if (d->kind == DK_CODE || d->kind == DK_IMAGE) for (auto &o : g.docs) if (o != d && base_name (o->rel) == t && !dir_name (d->rel).empty ()) { t = base_name (dir_name (d->rel)) + "/" + t; break; }
		names.push_back (t);
		ws.push_back (std::min (240, text_w (t, 13) + 62));
	}
	s_first = std::max (0, std::min (s_first, n - 1));
	auto width = [&] (int a, int b) { int t = 0; for (int i = a; i <= b; i++) t += ws[(size_t) i] + 2; return t; };
	while (g.cur >= 0 && s_first < g.cur && width (s_first, g.cur) > (int) w - 60) s_first++;
	while (s_first > 0 && width (s_first - 1, n - 1) <= (int) w - 60) s_first--;
	int x = 6;
	for (int i = s_first; i < n; i++)
	{
		Doc *d = g.docs[(size_t) i].get ();
		int tw = ws[(size_t) i];
		if (x + 60 > w - 30) break;
		bool on = i == g.cur, hot = s_hots.hover (x, 4, tw, (int) h - 4);
		if (on) { box (x, 4, tw, (int) h, 7, jet (TJ_SURFACE), jet (TJ_LINE)); ui_fill (x + 1, h - 1, tw - 2, 1, jet (TJ_SURFACE)); }
		else if (hot) ui_rbox (x, 4, tw, h - 6, 7, jet (TJ_HOVER), jet (TJ_HOVER));
		const char *ic = d->kind == DK_IMAGE ? "glyph-tb-image" : d->kind == DK_REMOTE ? "glyph-tb-globe" : d->kind == DK_SOURCE || d->kind == DK_DIFF ? "glyph-tb-branch" : "glyph-tb-file";
		glyph (ic, x + 9, (int) h / 2 - 6, 16, on ? accent () : jet (TJ_TEXT3));
		s_hots.add (x, 0, tw, (int) h, [i] { show_doc (i); }, [i] { close_doc (i); }, d->gone ? Str (TR ("Ce fichier a été effacé ailleurs.")) : d->rel);
		text (names[(size_t) i], x + 30, (int) h / 2 + 6, jet (d->gone ? TJ_DANGER : on ? TJ_TEXT1 : TJ_TEXT2), 13, 0, tw - 56);
		int cx = x + tw - 22, cy = (int) h / 2 - 7;
		bool ch = s_hots.hover (cx, cy - 2, 18, 20);
		if (ch) ui_rbox (cx, cy - 1, 18, 18, 5, jet (TJ_LINE), jet (TJ_LINE));
		if (d->kind == DK_CODE && d->code.dirty () && !ch) ui_vp_disc ((cx + 9) * 16, (cy + 8) * 16, 60, jet (TJ_TEXT2));
		else if (on || hot || ch) glyph ("glyph-tb-cross", cx + 2, cy + 1, 14, jet (TJ_TEXT2));
		s_hots.add (cx, cy - 2, 18, 20, [i] { close_doc (i); });
		x += tw + 2;
	}
	if (x < w - 30) return;
	if (s_hots.hover ((int) w - 28, 4, 24, (int) h - 6)) ui_rbox (w - 28, 5, 24, h - 8, 6, jet (TJ_HOVER), jet (TJ_HOVER));
	chevron ((int) w - 16, (int) h / 2 + 1, true, jet (TJ_TEXT2));
	s_hots.add ((int) w - 28, 4, 24, (int) h - 6, [names, w, h] { int r = popup (g_tabs, (int) w - 260, (int) h, names); if (r >= 0) show_doc (r); });
}
static long tabs_mouse (long v, long k, long x, long y, long i) { s_hots.mouse (v, k, x, y, i); return 0; }
static long tabs_wheel (long, long n) { s_first = std::max (0, s_first - (n > 0 ? 1 : -1)); tabs_dirty (); return 0; }
void tabs_init () { g_tabs = ui_view (0, 0, 10, 10, 0); ui_view_on (g_tabs, (long) tabs_paint, (long) tabs_mouse, 0, (long) tabs_wheel); }
