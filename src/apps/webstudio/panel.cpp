//
// panel.cpp -- sous le code : le journal du serveur, la recherche dans le site, les problemes des fichiers ouverts
//
#include "ui.h"
#include <algorithm>

long g_panel;
static long s_log, s_hits, s_probs;
static Hots s_hots;
static bool s_on;
struct Found { Str rel; int line, col, len; };
static std::vector<Found> s_found;
struct Issue { Str rel; Problem p; };
static std::vector<Issue> s_issues;
static size_t s_shown;							// les requetes deja dans la liste
static Str s_what;
static bool s_logPage;							// le journal est montre par l'espace Site

static bool selected (Issue &o) { long i = ui_w_get_value (s_probs); if (i < 0 || i >= (long) s_issues.size ()) return false; o = s_issues[(size_t) i]; return true; }
static Request *request () { static Request r; long n = ui_w_get_value (s_log); size_t drop = g_requests.size () - (size_t) ui_list_count (s_log); if (n < 0 || drop + (size_t) n >= g_requests.size ()) return 0; r = g_requests[drop + (size_t) n]; return &r; }
static void paint (long, long w, long h)
{
	s_hots.clear ();
	ui_fill (0, 0, w, h, jet (TJ_FACE));
	ui_fill (0, 0, w, 1, jet (TJ_LINE));
	Str t[3] = { TR ("Journal"), TR ("Recherche"), TR ("Problèmes") };
	if (!s_issues.empty ()) t[2] += " (" + num ((long long) s_issues.size ()) + ")";
	int x = 10;
	for (int i = 0; i < 3; i++)
	{
		int tw = text_w (t[i], 13, F_BOLD ()) + 16;
		bool on = g.bottomTab == i, hot = s_hots.hover (x, 0, tw, (int) h);
		text (t[i], x + 8, 21, jet (on || hot ? TJ_TEXT1 : TJ_TEXT2), 13, on ? F_BOLD () : 0);
		if (on) ui_fill (x + 8, h - 3, tw - 16, 3, jet (TJ_ACCENT));
		s_hots.add (x, 0, tw, (int) h, [i] { panel_tab (i); });
		x += tw + 4;
	}
	int r = (int) w - 34;
	if (s_hots.hover (r, 2, 26, 26)) ui_rbox (r, 2, 26, 26, 6, jet (TJ_HOVER), jet (TJ_HOVER));
	glyph ("glyph-tb-cross", r + 6, 8, 14, jet (TJ_TEXT2));
	s_hots.add (r, 2, 26, 26, [] { command (M_BOTTOM); });
	auto button = [&] (const char *l, std::function<void ()> f) { int bw = text_w (TR (l), 13) + 24; r -= bw + 8; s_hots.button (r, 1, TR (l), f, 2); };
	Issue o;
	if (g.bottomTab == 0) { Request *q = request (); button ("Effacer", [] { g_requests.clear (); s_shown = 0; ui_list_clear (s_log); ui_w_draw (s_log); }); if (q && q->code == 404) { Str p = q->path; button ("Créer le fichier", [p] { missing_file (p); }); } }
	else if (g.bottomTab == 1) button ("Chercher...", [] { command (M_FINDSITE); });
	else if (selected (o) && RULES[o.p.rule].fix) button (RULES[o.p.rule].fix == FX_CREATE ? "Créer le fichier" : "Corriger", [o] { if (Doc *d = open_file (o.rel)) { Problem p = o.p; fix_problem (d, p); } });
}
static long mouse (long v, long k, long x, long y, long i) { s_hots.mouse (v, k, x, y, i); return 0; }
static void row (const Request &q)
{
	if (ui_list_count (s_log) >= 1000) ui_list_remove (s_log, 0);
	Str l = q.time + "\t" + q.method + "\t" + q.path + "\t" + num (q.code) + "\t" + size_text (q.bytes) + "\t" + num (q.ms) + " ms\t" + q.note;
	ui_list_add (s_log, (long) l.c_str (), q.code);
}
void panel_log ()
{
	if (g_requests.empty ()) return;
	bool end = ui_w_get_value (s_log) < 0 || ui_w_get_value (s_log) == ui_list_count (s_log) - 1;
	row (g_requests.back ());
	if (end) ui_w_set_value (s_log, ui_list_count (s_log) - 1);
	if (s_logPage || (s_on && g.bottomTab == 0)) ui_w_draw (s_log);
}
void panel_init ()
{
	g_panel = ui_view (0, 0, 10, 10, 0);
	ui_view_on (g_panel, (long) paint, (long) mouse, 0, 0);
	s_log = ui_list (0, 0, 10, 10, UL_HEADER | UL_NOSORT);
	static const struct { const char *t; int w; long f; } L[] = { { "Heure", 80, 0 }, { "Méthode", 76, 0 }, { "Chemin", 320, 0 }, { "Code", 56, 0 }, { "Taille", 90, ULC_RIGHT }, { "Durée", 76, ULC_RIGHT }, { "Remarque", 240, 0 } };
	for (auto &c : L) ui_list_column (s_log, (long) TR (c.t), c.w, c.f);
	s_hits = ui_list (0, 0, 10, 10, UL_HEADER | UL_NOSORT);
	ui_list_column (s_hits, (long) TR ("Fichier"), 230, 0); ui_list_column (s_hits, (long) TR ("Ligne"), 60, ULC_RIGHT); ui_list_column (s_hits, (long) TR ("Texte"), 700, 0);
	s_probs = ui_list (0, 0, 10, 10, UL_HEADER | UL_NOSORT);
	ui_list_column (s_probs, (long) TR ("Problème"), 480, 0); ui_list_column (s_probs, (long) TR ("Fichier"), 220, 0); ui_list_column (s_probs, (long) TR ("Ligne"), 60, ULC_RIGHT); ui_list_column (s_probs, (long) TR ("Gravité"), 130, 0);
}
void panel_place (int x, int y, int w, int h)
{
	s_logPage = g.space == SP_SITE;
	if (s_logPage) { ui_w_move (s_log, x, y, w, h); return; }		// (la page « Journal du serveur » : la meme liste)
	view_place (g_panel, x, y, w, 32);
	for (long l : { s_log, s_hits, s_probs }) ui_w_move (l, x, y + 32, w, std::max (1, h - 32));
}
void panel_show (bool on)
{
	s_on = on;
	ui_w_show (g_panel, on);
	ui_w_show (s_log, (on && g.bottomTab == 0) || (g.screen == SC_SITE && g.space == SP_SITE && g_sitePage == 1));
	ui_w_show (s_hits, on && g.bottomTab == 1);
	ui_w_show (s_probs, on && g.bottomTab == 2);
}
void panel_tab (int t)
{
	g.bottomTab = t;
	g.bottom = true;
	layout_all ();
}
void panel_problems ()
{
	std::vector<Issue> v;
	for (auto &d : g.docs) if (d->kind == DK_CODE) for (const Problem &p : d->problems) if (RULES[p.rule].level != LV_NOTE) v.push_back ({ d->rel, p });
	std::stable_sort (v.begin (), v.end (), [] (const Issue &a, const Issue &b) { return RULES[a.p.rule].level < RULES[b.p.rule].level; });
	bool same = v.size () == s_issues.size ();
	for (size_t i = 0; same && i < v.size (); i++) same = v[i].rel == s_issues[i].rel && v[i].p.rule == s_issues[i].p.rule && v[i].p.line == s_issues[i].p.line && v[i].p.a == s_issues[i].p.a;
	bool fresh = !same;
	s_issues = v;
	if (!fresh) return;
	ui_list_clear (s_probs);
	for (size_t i = 0; i < v.size (); i++) ui_list_add (s_probs, (long) (rule_text (v[i].p) + "\t" + v[i].rel + "\t" + num (v[i].p.line + 1) + "\t" + TR (RULES[v[i].p.rule].level == LV_ERROR ? "Erreur" : "Avertissement")).c_str (), (long) i);
	if (s_on && g.bottomTab == 2) ui_w_draw (s_probs);
	ui_view_dirty (g_panel);
}
void missing_file (const Str &path)
{
	Str rel = url_decode (path.substr (0, path.find ('?')));
	while (begins (rel, "/")) rel.erase (0, 1);
	if (rel.empty () || rel.back () == '/') rel += "index.html";
	if (!relative_ok (rel) || rel[0] == '.') return;
	if (exists (g.site.path (rel))) { open_file (rel); return; }
	if (sure ("Créer le fichier", fmt (TR ("Créer « %s » dans le site ?"), rel.c_str ()))) create_file (rel);
}
void find_in_site ()
{
	Doc *d = g.code ();
	Str s = d && d->code.selected () && !has (d->code.selection (), "\n") ? d->code.selection () : s_what;
	std::vector<Field> f (3);
	f[0].label = "Chercher"; f[0].value = s;
	f[1].label = "Remplacer par"; f[1].hint = "Vide : chercher seulement";
	f[2].kind = 2; f[2].label = "Majuscules et minuscules comptent";
	int repl = 0;
	if (!form ("Chercher dans le site", f, "Chercher", 520, &repl, "Remplacer partout") || f[0].value.empty ()) return;
	s_what = f[0].value;
	bool exact = f[2].on;
	if (repl)
	{
		if (!save_all ()) return;
		if (!sure ("Remplacer partout", fmt (TR ("Remplacer « %s » par « %s » dans tous les fichiers du site ? Cela ne s'annule pas."), s_what.c_str (), f[1].value.c_str ()))) return;
	}
	s_found.clear ();
	ui_list_clear (s_hits);
	Str key = exact ? s_what : fold (s_what);
	int files = 0, done = 0;
	for (const Entry &e : g.site.files)
	{
		if (e.dir || !is_text (e.rel) || e.size > 4 << 20 || begins (e.rel, "node_modules/")) continue;
		Str t;
		Doc *open = 0;
		for (auto &o : g.docs) if (o->kind == DK_CODE && o->rel == e.rel) open = o.get ();
		if (open) t = open->code.plain (); else if (!read_all (g.site.path (e.rel), t)) continue;
		if (repl)
		{
			Code c;
			c.lang = lang_of (e.rel);
			c.set (t);
			int n = c.replace_all (s_what, f[1].value, exact);
			if (n && write_all (g.site.path (e.rel), c.text ())) { files++; done += n; }
			continue;
		}
		Strs L = split (t, '\n');
		bool any = false;
		for (size_t i = 0; i < L.size () && s_found.size () < 2000; i++)
		{
			Str l = exact ? L[i] : fold (L[i]);				// (fold garde les longueurs ? non : la colonne se cherche dans la ligne)
			if (l.find (key) == Str::npos) continue;
			any = true;
			size_t c = exact ? l.find (key) : lower (L[i]).find (lower (s_what));
			s_found.push_back ({ e.rel, (int) i, c == Str::npos ? 0 : (int) c, c == Str::npos ? 0 : (int) s_what.size () });
			Str show = trim (replaced (L[i], "\t", " "));
			if (show.size () > 300) show.resize (300);
			ui_list_add (s_hits, (long) (e.rel + "\t" + num ((long long) i + 1) + "\t" + show).c_str (), 0);
		}
		files += any;
	}
	if (repl) { docs_look (); srv_reload (); status (fmt (TR ("Remplacements : %d, dans %d fichier(s)."), done, files)); return; }
	if (g.space != SP_FILES) go_space (SP_FILES);
	panel_tab (1);
	status (fmt (TR ("« %s » : %d ligne(s) dans %d fichier(s)."), s_what.c_str (), (int) s_found.size (), files));
}
bool panel_event (long w, long code)
{
	if (w == s_log) { ui_view_dirty (g_panel); Request *q = request (); if (code == UN_ACTIVATE && q) { if (q->code == 404) { Str p = q->path; later ([p] { missing_file (p); }); } else { Link l; l.kind = LK_FILE; l.rel = url_decode (q->path.substr (1, q->path.find ('?') == Str::npos ? Str::npos : q->path.find ('?') - 1)); Str t = target_of (g.site, l); if (!t.empty ()) later ([t] { open_file (t); }); } } return true; }
	long i = ui_w_get_value (w);
	if (w == s_hits) { if (code == UN_ACTIVATE && i >= 0 && i < (long) s_found.size ()) { Found f = s_found[(size_t) i]; later ([f] { open_file (f.rel, f.line, f.col, f.len); }); } return true; }
	if (w == s_probs)
	{
		ui_view_dirty (g_panel);
		Issue o;
		if (code == UN_ACTIVATE && selected (o)) later ([o] { open_file (o.rel, o.p.line, o.p.col, o.p.len); });
		return true;
	}
	return false;
}
