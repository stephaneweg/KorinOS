//
// home.cpp -- l'accueil : les sites, un site neuf d'apres un modele, un site qui est deja sur un serveur
//
#include "ui.h"
#include "net.h"
#include <map>
#include <string.h>
#include <time.h>

long g_home;
static int s_page;							// 0 le debut, 1 un site neuf
static Hots s_hots;
static Scroll s_scroll;
static std::vector<Starter> s_models;
static int s_model = 3, s_palette, s_w, s_h, s_x, s_y;
static std::map<Str, long> s_pics;
static long s_name, s_git, s_db;
static bool s_on;
struct Known1 { Str path, name; int files; long long size, time; };
static std::vector<Known1> s_sites;

static long picture (const Str &p)
{
	if (p.empty ()) return 0;
	auto k = s_pics.find (p);
	if (k != s_pics.end ()) return k->second;
	return s_pics[p] = ui_image_load ((long) p.c_str ());
}
static void sites_read ()
{
	s_sites.clear ();
	Strs v = recent_sites ();
	std::vector<Entry> e;
	walk (SITES_DIR, e, 4000);
	for (const Entry &x : e)					// ceux de HOME:/sites que l'on n'a pas encore ouverts
	{
		if (!x.dir || has (x.rel, "/")) continue;
		Str p = join (SITES_DIR, x.rel);
		bool seen = false;
		for (const Str &r : v) seen = seen || real_path (r) == real_path (p);
		if (!seen) v.push_back (p);
	}
	for (const Str &p : v)
	{
		if (s_sites.size () >= 24) break;
		Known1 k = { p, base_name (p), 0, 0, 0 };
		std::vector<Entry> f;
		walk (p, f, 3000);
		for (const Entry &x : f) if (!x.dir) { k.files++; k.size += x.size; k.time = std::max (k.time, x.time); }
		s_sites.push_back (k);
	}
}
void home_go (int page)
{
	s_page = page;
	s_scroll.pos = 0;
	if (page == 0) sites_read ();
	else if (s_models.empty ()) { s_models = starters (APPDIR "templates"); s_model = std::min (3, (int) s_models.size () - 1); }
	if (page == 1) { Str n = free_name (SITES_DIR, "mon-site"); ui_w_set_text (s_name, (long) n.c_str ()); s_palette = 0; }
	home_show (s_on);
	if (s_on && page == 1) { ui_w_focus (s_name); ui_textbox_select (s_name, 0, 1000); }
	redraw_all ();
}
static void create ()
{
	Str n = trim ((const char *) ui_w_get_text (s_name));
	const Starter &t = s_models[(size_t) s_model];
	new_site (n, t.id, s_palette < (int) t.palettes.size () ? t.palettes[(size_t) s_palette].id : Str (), ui_w_get_value (s_git) != 0, ui_w_get_value (s_db) != 0);
}
bool new_site (const Str &name, const Str &starter, const Str &palette, bool git, bool db)
{
	if (s_models.empty ()) s_models = starters (APPDIR "templates");
	Str n = site_name (name);
	if (n.empty ()) { tell ("Nouveau site", TR ("Donnez un nom au site.")); return false; }
	Str dir = join (SITES_DIR, n);
	if (exists (dir)) { tell ("Nouveau site", fmt (TR ("Un site « %s » existe déjà."), n.c_str ())); return false; }
	for (const Starter &t : s_models)
	{
		if (t.id != starter) continue;
		int p = 0;
		for (size_t i = 0; i < t.palettes.size (); i++) if (t.palettes[i].id == palette) p = (int) i;
		if (!make_site (t, p, dir, db)) { tell ("Nouveau site", TR ("Le site n'a pas pu être créé : vérifiez la place libre et les droits du dossier.")); return false; }
		if (git) { Repo r; r.root = dir; if (!r.create ()) tell ("Nouveau site", Str (TR ("Le site est créé, mais pas son dépôt git.")) + "\n\n" + (r.detail.empty () ? Str (TR ("git n'est pas installé.")) : r.detail)); }
		return open_site (dir);
	}
	tell ("Nouveau site", TR ("Ce modèle n'est pas installé."));
	return false;
}
static void swatches (int x, int y, const Palette &p, int side)
{
	for (size_t i = 0; i < p.colors.size () && i < 5; i++) ui_fill (x + (int) i * side, y, side, side, p.colors[i] & 0xFFFFFF);
	ui_frame (x - 1, y - 1, (int) std::min (p.colors.size (), (size_t) 5) * side + 2, side + 2, jet (TJ_LINE_STRONG));
}
static void start (int w, int h)
{
	int m = w < 900 ? 24 : 48, y = 40 - s_scroll.pos, W = std::min (w - 2 * m, 1200), x0 = std::max (m, (w - W) / 2);
	text ("WebStudio", x0, y + 24, jet (TJ_TEXT1), 30, F_BOLD ());
	text (TR ("Des sites web, de l'éditeur au serveur."), x0, y + 52, jet (TJ_TEXT2), 14);
	y += 84;
	struct { const char *t, *d, *gl; int id; } C[] = {
		{ "Nouveau site", "Une page vide ou un modèle complet, avec ses couleurs.", "glyph-tb-new", M_NEWSITE },
		{ "Ouvrir un dossier", "Un site que vous avez déjà sur ce PC ou sur une clé.", "glyph-tb-open", M_OPENDIR },
		{ "Depuis un serveur", "Récupérer un site par FTP, ou cloner un dépôt git.", "glyph-tb-import", M_SERVERSITE } };
	int cw = (W - 32) / 3, ch = 96;
	for (int i = 0; i < 3; i++)
	{
		int x = x0 + i * (cw + 16), id = C[i].id;
		bool hot = s_hots.hover (x, y, cw, ch);
		box (x, y, cw, ch, 10, hot ? jet (TJ_HOVER) : jet (TJ_RAISED), hot ? jet (TJ_ACCENT) : jet (TJ_LINE));
		glyph (C[i].gl, x + 18, y + 18, 28, accent ());
		text (TR (C[i].t), x + 60, y + 34, jet (TJ_TEXT1), 16, F_BOLD (), cw - 72);
		wrapped (TR (C[i].d), x + 60, y + 46, cw - 76, jet (TJ_TEXT2), 12);
		s_hots.add (x, y, cw, ch, [id] { command (id); });
	}
	if (g_remoteJob.busy ())						// un site qui arrive d'un serveur
	{
		y += ch + 16;
		box (x0, y, W, 52, 10, jet (TJ_RAISED), jet (TJ_LINE));
		int bw = s_hots.button (x0 + W - 16 - text_w (TR ("Arrêter"), 13) - 24, y + 11, TR ("Arrêter"), [] { g_remoteJob.stop = true; });
		const int span = 120, at = (int) (now () * 90) % (span + 40) - 40;	// (sa duree n'est pas connue : un trait qui passe)
		ui_rbox (x0 + 18, y + 23, span, 6, 3, jet (TJ_SUNKEN), jet (TJ_SUNKEN));
		int a = std::max (0, at), b = std::min (span, at + 40);
		if (b - a > 5) ui_rbox (x0 + 18 + a, y + 23, b - a, 6, 3, jet (TJ_ACCENT), jet (TJ_ACCENT));
		text (g_remoteJob.what (), x0 + span + 34, y + 31, jet (TJ_TEXT1), 13, 0, W - span - bw - 80);
		y -= ch - 52;
	}
	y += ch + 40;
	text (TR ("Mes sites"), x0, y, jet (TJ_TEXT1), 18, F_BOLD ());
	y += 18;
	if (s_sites.empty ()) { text (TR ("Aucun site pour l'instant : le premier se crée en deux clics."), x0, y + 24, jet (TJ_TEXT2), 13); y += 40; }
	for (const Known1 &k : s_sites)
	{
		const int R = 56;
		bool hot = s_hots.hover (x0, y, W, R);
		if (hot) ui_rbox (x0 - 8, y, W + 16, R, 8, jet (TJ_HOVER), jet (TJ_HOVER));
		else ui_fill (x0, y + R - 1, W, 1, jet (TJ_LINE));
		ui_rbox (x0 + 4, y + 10, 36, 36, 8, jet (TJ_ACCENT), jet (TJ_ACCENT));
		Str l = k.name.substr (0, 1);
		if (!l.empty () && l[0] >= 'a' && l[0] <= 'z') l[0] -= 32;
		if (!l.empty () && (l[0] & 0x80) == 0) text (l, x0 + 22 - text_w (l, 18, F_BOLD ()) / 2, y + 35, 0xFFFFFF & ui_ink (jet (TJ_ACCENT)), 18, F_BOLD ());
		time_t t = (time_t) (k.time > 1000000000000ll ? k.time / 1000000000 : k.time);
		struct tm b;
		char d[32] = "";
		if (k.time && gmtime_r (&t, &b)) strftime (d, sizeof d, "%d/%m/%Y", &b);
		Str r = fmt (TR ("%d fichiers, %s"), k.files, size_text (k.size).c_str ()) + (d[0] ? Str ("    ") + d : Str ());
		int rw = text_w (r, 12);
		text (k.name, x0 + 54, y + 25, jet (TJ_TEXT1), 14, F_BOLD (), W - rw - 80);
		text (k.path, x0 + 54, y + 43, jet (TJ_TEXT3), 12, 0, W - rw - 80);
		text (r, x0 + W - rw - 8, y + 33, jet (TJ_TEXT2), 12);
		Str p = k.path;
		s_hots.add (x0 - 8, y, W + 16, R, [p] { open_site (p); }, [p] {
			int r = popup (g_home, s_hots.mx, s_hots.my, { "Ouvrir", "Montrer dans Fichiers" });
			if (r == 0) open_site (p); else if (r == 1) ui_assoc_open ((long) real_path (p).c_str ());
		});
		y += R;
	}
	s_scroll.set (y + s_scroll.pos + 30, h);
}
enum { FOOT = 132 };
static void gallery (int w, int h)
{
	int H = h - FOOT, m = 24, cols = std::max (2, std::min (5, (w - 2 * m) / 250)), cw = (w - 2 * m - 16 * (cols - 1) - 8) / cols, ph = cw * 5 / 8, ch = ph + 62;
	ui_clip (0, 0, w, H);
	int y = 20 - s_scroll.pos;
	if (s_hots.hover (m - 6, y - 2, 30, 30)) ui_rbox (m - 6, y - 2, 30, 30, 7, jet (TJ_HOVER), jet (TJ_HOVER));
	ui_vp_line ((m + 13) * 16, (y + 7) * 16, (m + 6) * 16, (y + 13) * 16, 28, jet (TJ_TEXT1));
	ui_vp_line ((m + 6) * 16, (y + 13) * 16, (m + 13) * 16, (y + 20) * 16, 28, jet (TJ_TEXT1));
	s_hots.add (m - 6, y - 2, 30, 30, [] { home_go (0); });
	text (TR ("Nouveau site"), m + 36, y + 22, jet (TJ_TEXT1), 22, F_BOLD ());
	y += 48;
	for (size_t i = 0; i < s_models.size (); i++)
	{
		const Starter &t = s_models[i];
		int x = m + (int) (i % (size_t) cols) * (cw + 16), cy = y + (int) (i / (size_t) cols) * (ch + 16);
		if (cy > H || cy + ch < 0) continue;
		bool on = (int) i == s_model, hot = s_hots.hover (x, cy, cw, ch);
		if (on) ui_rbox (x - 2, cy - 2, cw + 4, ch + 4, 11, jet (TJ_ACCENT), jet (TJ_ACCENT));
		box (x, cy, cw, ch, 9, on ? ui_mix (jet (TJ_RAISED), jet (TJ_ACCENT), 22) : hot ? jet (TJ_HOVER) : jet (TJ_RAISED), on ? jet (TJ_ACCENT) : jet (TJ_LINE));
		if (long im = picture (t.picture)) ui_image_draw (im, x + 1, cy + 1, cw - 2, ph);
		else
		{
			ui_fill (x + 1, cy + 9, cw - 2, ph - 8, jet (TJ_SUNKEN));
			ui_rbox (x + 1, cy + 1, cw - 2, 20, 8, jet (TJ_SUNKEN), jet (TJ_SUNKEN));
			glyph (i == 0 ? "glyph-tb-new" : i == 1 ? "glyph-tb-code" : "glyph-tb-layout", x + cw / 2 - 22, cy + ph / 2 - 22, 44, jet (TJ_TEXT3));
		}
		ui_fill (x + 1, cy + ph, cw - 2, 1, jet (TJ_LINE));
		text (TR (t.name.c_str ()), x + 12, cy + ph + 21, jet (TJ_TEXT1), 13, F_BOLD (), cw - 24);
		ui_clip (0, 0, w, std::min (H, cy + ch - 4));
		wrapped (TR (t.about.c_str ()), x + 12, cy + ph + 28, cw - 22, jet (TJ_TEXT2), 11);
		ui_clip (0, 0, w, H);
		int k = (int) i;
		s_hots.add (x, cy, cw, std::max (0, std::min (ch, H - cy)), [k] { if (s_model == k) return; s_model = k; s_palette = 0; });
	}
	s_scroll.set (48 + 40 + (int) ((s_models.size () + (size_t) cols - 1) / (size_t) cols) * (ch + 16), H);
	ui_clip (0, 0, 0, 0);
	// en bas : le nom, les couleurs, ce que l'on ajoute
	ui_fill (0, H, w, FOOT, jet (TJ_FACE));
	ui_fill (0, H, w, 1, jet (TJ_LINE));
	text (TR ("Nom du site"), m, H + 33, jet (TJ_TEXT1), 13);
	const Starter &t = s_models[(size_t) s_model];
	int x = m + 400;
	if (w < 900) x = m + 330;
	if (!t.palettes.empty ())
	{
		text (TR ("Couleurs"), x, H + 33, jet (TJ_TEXT1), 13);
		x += text_w (TR ("Couleurs"), 13) + 14;
		for (size_t i = 0; i < t.palettes.size (); i++)
		{
			const Palette &p = t.palettes[i];
			int pw = (int) std::min (p.colors.size (), (size_t) 5) * 16 + 12;
			if (x + pw > w - 10) break;
			if ((int) i == s_palette) ui_rbox (x - 4, H + 16, pw, 28, 6, jet (TJ_ACCENT), jet (TJ_ACCENT));
			swatches (x + 2, H + 22, p, 16);
			int k = (int) i;
			s_hots.add (x - 4, H + 16, pw, 28, [k] { s_palette = k; }, nullptr, p.name);
			x += pw + 8;
		}
	}
	Str go = TR ("Créer le site");
	s_hots.button (w - m - text_w (go, 13) - 24, H + 90, go, create, 1);
}
static void paint (long, long w, long h)
{
	s_hots.clear ();
	ui_fill (0, 0, w, h, jet (TJ_SURFACE));
	if (s_page == 0) start ((int) w, (int) h);
	else gallery ((int) w, (int) h);
	s_scroll.paint ((int) w - 13, 2, 12, (int) h - 4 - (s_page ? FOOT : 0));
}
static long mouse (long v, long k, long x, long y, long i)
{
	if (s_scroll.mouse (k, (int) x, (int) y, (int) (i >> 8) & 0xFF)) { ui_view_dirty (v); return 0; }
	bool footer = s_page == 1 && s_h - y < FOOT;
	s_hots.mouse (v, k, x, y, i);
	if (k == 1 && (i & 0xFF) == 2 && s_page == 1 && !footer && s_hots.over > 0) later (create);
	return 0;
}
static long wheel (long, long n) { s_scroll.pos -= (int) n * 60; s_scroll.clamp (); ui_view_dirty (g_home); return 0; }
void home_init ()
{
	g_home = ui_view (0, 0, 10, 10, 0);
	ui_view_on (g_home, (long) paint, (long) mouse, 0, (long) wheel);
	s_name = ui_textbox (0, 0, 10, 30, 0);
	s_git = ui_checkbox (0, 0, 10, 26, (long) TR ("Avec un dépôt git"), 0);
	s_db = ui_checkbox (0, 0, 10, 26, (long) TR ("Avec une base de données"), 0);
	for (long w : { s_name, s_git, s_db }) ui_w_set_parent (w, g_home);
	home_go (0);
}
void home_show (bool on)
{
	s_on = on;
	ui_w_show (g_home, on);
	for (long w : { s_name, s_git, s_db }) ui_w_show (w, on && s_page == 1);
}
void home_place (int x, int y, int w, int h)
{
	s_w = w; s_h = h; s_x = x; s_y = y;
	view_place (g_home, x, y, w, h);
	int f = h - FOOT, nx = 24 + text_w (TR ("Nom du site"), 13) + 14;
	put_on (s_name, g_home, nx, f + 14, std::max (120, (w < 900 ? 340 : 400) - nx), 30);
	put_on (s_git, g_home, 20, f + 54, 200, 26);
	put_on (s_db, g_home, 230, f + 54, 260, 26);
}
bool home_event (long w, long code)
{
	if (w == s_name) { if (code == UN_ACTIVATE) later (create); return true; }
	return w == s_git || w == s_db;
}
void home_tick () { static bool was; bool b = g_remoteJob.busy (); if (s_on && s_page == 0 && (b || was)) ui_view_dirty (g_home); was = b; }

// ---- la palette d'un site fait d'apres un modele ------------------------------------------------------------------------------------------------------
static std::vector<Palette> s_pals;
static int s_pick;
static Hots s_palHots;
static void pal_paint (long, long w, long h)
{
	s_palHots.clear ();
	ui_fill (0, 0, w, h, jet (TJ_FACE));
	for (size_t i = 0; i < s_pals.size (); i++)
	{
		int y = (int) i * 44, k = (int) i;
		bool on = k == s_pick;
		if (on || s_palHots.hover (0, y, (int) w, 40)) { unsigned c = on ? ui_mix (jet (TJ_FACE), jet (TJ_ACCENT), 44) : jet (TJ_HOVER); ui_rbox (0, y, w, 40, 7, c, c); }
		swatches (12, y + 10, s_pals[i], 20);
		text (TR (s_pals[i].name.c_str ()), 130, y + 25, jet (TJ_TEXT1), 13, on ? F_BOLD () : 0);
		s_palHots.add (0, y, (int) w, 40, nullptr);
	}
}
static long pal_mouse (long v, long k, long, long y, long) { if (k == 1 && y / 44 < (long) s_pals.size ()) { s_pick = (int) y / 44; ui_view_dirty (v); } return 0; }
static long pal_key (long v, long hid, long, long)
{
	if (hid != KEY_UP && hid != KEY_DOWN) return -1;
	s_pick = std::max (0, std::min ((int) s_pals.size () - 1, s_pick + (hid == KEY_UP ? -1 : 1)));
	ui_view_dirty (v);
	return 0;
}
void palette_dialog ()
{
	Str id, cur;
	if (!palette_of (g.site.root, id, cur)) { tell ("Palette", TR ("Ce site n'a pas été fait d'après un modèle avec des palettes (css/palette.css).")); return; }
	if (s_models.empty ()) s_models = starters (APPDIR "templates");
	const Starter *t = 0;
	for (const Starter &m : s_models) if (m.id == id) t = &m;
	if (!t || t->palettes.empty ()) { tell ("Palette", TR ("Le modèle de ce site n'est pas installé.")); return; }
	s_pals = t->palettes;
	s_pick = 0;
	for (size_t i = 0; i < s_pals.size (); i++) if (s_pals[i].id == cur) s_pick = (int) i;
	int h = (int) s_pals.size () * 44;
	long d = ui_dialog_begin (420, h + 80, (long) TR ("Palette"));
	long v = ui_view (16, 14, 388, h, 0);
	ui_view_on (v, (long) pal_paint, (long) pal_mouse, (long) pal_key, 0);
	ui_w_focus (v);
	long e = ui_dialog_button (d, 0, (long) TR ("Appliquer"), 1, UB_DEFAULT, 406);
	ui_dialog_button (d, 1, (long) TR ("Annuler"), 0, 0, e);
	ui_dialog_cancel (d, 0);
	long r = ui_dialog_run (d, 0, 0);
	ui_dialog_end (d);
	redraw_all ();
	if (r != 1) return;
	if (!put_palette (*t, s_pick, g.site.root)) { tell ("Palette", TR ("css/palette.css n'a pas pu être écrit.")); return; }
	docs_look ();
	srv_reload ();
	status (Str (TR ("Palette :")) + " " + TR (s_pals[(size_t) s_pick].name.c_str ()));
}
