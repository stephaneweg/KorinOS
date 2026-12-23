//
// siteview.cpp -- l'espace « Site » : une vue d'ensemble, le journal du serveur, ce PC, la publication
//
#include "ui.h"

long g_siteView;
int g_sitePage;
static Hots s_hots;
static Scroll s_scroll;
void site_dirty () { ui_view_dirty (g_siteView); }

static int row (int x, int y, int w, const char *label, const Str &v, std::function<void ()> f = nullptr)	// « nom : valeur » ; -> le y suivant
{
	text (TR (label), x, y + 18, jet (TJ_TEXT2), 13, 0, 170);
	if (f) s_hots.link (x + 180, y + 18, v, f);
	else text (v, x + 180, y + 18, jet (TJ_TEXT1), 13, 0, w - 180);
	ui_fill (x, y + 29, w, 1, jet (TJ_LINE));
	return y + 30;
}
static int head (int x, int y, const char *t, const char *sub)
{
	text (TR (t), x, y + 20, jet (TJ_TEXT1), 22, F_BOLD ());
	if (sub) text (TR (sub), x, y + 44, jet (TJ_TEXT2), 13);
	return y + (sub ? 64 : 40);
}
static void overview (int x, int y, int w)
{
	text (g.name, x, y + 22, jet (TJ_TEXT1), 26, F_BOLD (), w);
	s_hots.link (x, y + 48, g.site.root, [] { ui_assoc_open ((long) real_path (g.site.root).c_str ()); });
	y += 70;
	int bx = x;
	bx += s_hots.button (bx, y, TR ("Voir dans Jet"), [] { command (M_VIEWHOME + 1000); }, 1, "glyph-tb-play") + 8;
	bx += s_hots.button (bx, y, TR ("Publier"), [] { command (M_PUBLISH); }, 0, "glyph-tb-export") + 8;
	bx += s_hots.button (bx, y, TR ("Nouveau rapport"), [] { command (M_REPORT); }, 0, "glyph-tb-report") + 8;
	s_hots.button (bx, y, TR ("Terminal"), [] { command (M_TERMINAL); }, 0, "glyph-tb-terminal");
	y += 50;
	int pages = 0, images = 0, bases = 0;
	long long im = 0;
	for (const Entry &e : g.site.files) { if (e.dir) continue; pages += is_page (e.rel); if (is_image (e.rel)) { images++; im += e.size; } bases += is_database (e.rel); }
	y = row (x, y, w, "Serveur local", srv_port () ? srv_url () : Str (TR (srv_on () ? "Démarrage..." : "Arrêté")), srv_port () ? std::function<void ()> ([] { command (M_VIEWHOME + 1000); }) : nullptr);
	y = row (x, y, w, "Contenu", fmt (TR ("%d pages, %d images (%s), %d fichiers (%s)"), pages, images, size_text (im).c_str (), g.site.count (), size_text (g.site.total ()).c_str ()));
	if (bases) y = row (x, y, w, "Bases de données", num (bases), [] { go_space (SP_DATA); });
	y = row (x, y, w, "Publication", g_sync.set.set () ? g_sync.set.r.host + (g_sync.set.url.empty () ? Str () : "  " + g_sync.set.url) : Str (TR ("Pas encore réglée")), [] { command (M_REMOTESET); });
	Str b = branch_text ();
	y = row (x, y, w, "Code source", b.empty () ? Str (TR ("Pas de dépôt git")) : b, [] { command (M_SOURCE); });
	std::vector<Report> &L = report_list ();
	y = row (x, y, w, "Dernier rapport", L.empty () ? Str (TR ("Aucun")) : fmt (TR ("%s : %d erreurs, %d avertissements"), L[0].when.substr (0, 16).c_str (), L[0].count (LV_ERROR), L[0].count (LV_WARN)), [] { go_space (SP_REPORT); });
	s_scroll.total = y + s_scroll.pos + 24;
}
static void this_pc (int x, int y, int w)
{
	y = head (x, y, "Sur ce PC", "Le serveur web de Korin peut servir ce site en permanence, pour les autres appareils du réseau.");
	Served here;
	bool found = false;
	for (const Served &s : served_sites ()) if (real_path (s.root) == real_path (g.site.root)) { here = s; found = true; }
	if (!found) { text (TR ("Ce site n'est pas servi par ce PC."), x, y + 18, jet (TJ_TEXT1), 13); y += 36; }
	else
	{
		y = row (x, y, w, "Nom", here.name);
		for (const Str &b : here.binds) y = row (x, y, w, "Adresse", b);
		y = row (x, y, w, "État", TR (here.on ? "En service" : "Arrêté"));
		y += 12;
	}
	s_hots.button (x, y, TR (found ? "Changer..." : "Servir ce site..."), [] { serve_dialog (); }, found ? 0 : 1);
	y += 48;
	if (exists ("/apps/settings.app"))
	{
		y += wrapped (TR ("Les certificats HTTPS et les autres sites du serveur se règlent dans Réglages › Serveur web."), x, y, w, jet (TJ_TEXT2), 13) + 10;
		s_hots.link (x, y + 14, TR ("Ouvrir Réglages"), [] { ui_assoc_open ((long) "/apps/settings.app"); });
		y += 30;
	}
	s_scroll.total = y + s_scroll.pos + 24;
}
static void publish (int x, int y, int w)
{
	y = head (x, y, "Publication", "Le serveur où vos visiteurs trouvent ce site.");
	const Settings &s = g_sync.set;
	if (!s.set ()) { text (TR ("Aucun serveur pour l'instant. Il faut l'adresse FTP, le nom et le mot de passe donnés par votre hébergeur."), x, y + 18, jet (TJ_TEXT1), 13, 0, w); s_hots.button (x, y + 36, TR ("Régler la publication..."), [] { remote_dialog (); }, 1); return; }
	y = row (x, y, w, "Serveur", s.r.host + (s.r.port == 21 ? Str () : ":" + num (s.r.port)));
	y = row (x, y, w, "Nom", s.r.user);
	y = row (x, y, w, "Dossier", s.r.dir.empty () ? Str ("/") : s.r.dir);
	y = row (x, y, w, "Connexion", TR (s.r.tls ? "Chiffrée (TLS)" : "En clair : le mot de passe circule sans protection"));
	if (!s.url.empty ()) y = row (x, y, w, "Site public", s.url, [] { command (M_PUBLICSITE); });
	Str k;
	for (const Str &p : s.skip) k += (k.empty () ? "" : ", ") + p;
	y = row (x, y, w, "Jamais envoyés", k);
	y += 16;
	int bx = x;
	bx += s_hots.button (bx, y, TR ("Publier"), [] { command (M_PUBLISH); }, 1, "glyph-tb-export") + 8;
	bx += s_hots.button (bx, y, TR ("Comparer"), [] { command (M_COMPARE); }) + 8;
	s_hots.button (bx, y, TR ("Réglages..."), [] { command (M_REMOTESET); });
	s_scroll.total = y + s_scroll.pos + 60;
}
static void paint (long, long w, long h)
{
	s_hots.clear ();
	ui_fill (0, 0, w, h, jet (TJ_SURFACE));
	if (!g.site.open ()) return;
	int x = 28, W = std::min ((int) w - 56, 860);
	if (g_sitePage == 1)
	{
		text (TR ("Journal du serveur"), x - 4, 38, jet (TJ_TEXT1), 22, F_BOLD ());
		Str t = TR (srv_on () ? "Arrêter" : "Démarrer");
		s_hots.button ((int) w - 24 - text_w (t, 13) - 24, 18, t, [] { command (srv_on () ? M_STOP : M_START); });
		return;
	}
	s_scroll.total = 0;
	int y = 24 - s_scroll.pos;
	if (g_sitePage == 0) overview (x, y, W);
	else if (g_sitePage == 2) this_pc (x, y, W);
	else publish (x, y, W);
	s_scroll.set (s_scroll.total, (int) h);
	s_scroll.paint ((int) w - 13, 2, 12, (int) h - 4);
}
static long mouse (long v, long k, long x, long y, long i) { if (s_scroll.mouse (k, (int) x, (int) y, (int) (i >> 8) & 0xFF)) site_dirty (); else s_hots.mouse (v, k, x, y, i); return 0; }
static long wheel (long, long n) { s_scroll.pos -= (int) n * 40; s_scroll.clamp (); site_dirty (); return 0; }
void site_init () { g_siteView = ui_view (0, 0, 10, 10, 0); ui_view_on (g_siteView, (long) paint, (long) mouse, 0, (long) wheel); }
