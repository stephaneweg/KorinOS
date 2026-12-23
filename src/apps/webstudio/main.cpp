//
// main.cpp -- WebStudio 2 : des sites web, de l'editeur au serveur (docs/DESIGN-WEBSTUDIO.md)
//
// La fenetre : le ruban, le volet et ses quatre espaces (Site, Fichiers, Bases de donnees, Rapports), ce que l'on fait au
// milieu, la barre d'etat. Le moteur (base, code, site, sync, repo, data, report...) ne connait pas UIKit : son banc est
// tools/webstudio/check.sh. PC seulement : le serveur est webd.
//
#include "ui.h"
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

struct ui_vars ui;
App g;
rb::Ribbon g_rib;
static long s_status;
static Hots s_hots;
static Str s_message;
static double s_messageAt;
static bool s_redraw, s_quit;
static std::vector<std::function<void ()> > s_later;
static int s_tabRemote, s_tabSource, s_tabTable, s_tabQuery, s_tabReport;
static double secs () { struct timespec t; clock_gettime (CLOCK_MONOTONIC, &t); return (double) t.tv_sec + (double) t.tv_nsec / 1e9; }
void later (std::function<void ()> f) { s_later.push_back (f); }
void redraw_all () { s_redraw = true; }
void status (const Str &s) { s_message = s; s_messageAt = secs (); ui_view_dirty (s_status); }

static const char MENUS[] =
	"MFichier\nI1\tNouveau site...\nI2\tOuvrir un dossier...\tCtrl+O\nI3\tDepuis un serveur...\n-\nI4\tNouveau fichier...\tCtrl+N\nI5\tNouveau dossier...\nI13\tAjouter des fichiers...\n-\n"
	"I8\tEnregistrer\tCtrl+S\nI9\tTout enregistrer\tCtrl+Maj+S\n-\nI10\tFermer l'onglet\tCtrl+W\nI11\tFermer le site\nI12\tQuitter\n"
	"MÉdition\nI30\tAnnuler la frappe\tCtrl+Z\nI31\tRétablir\tCtrl+Y\n-\nI32\tCouper\tCtrl+X\nI33\tCopier\tCtrl+C\nI34\tColler\tCtrl+V\nI35\tTout sélectionner\tCtrl+A\n-\n"
	"I36\tChercher\tCtrl+F\nI37\tRemplacer\tCtrl+H\nI38\tChercher dans le site...\tCtrl+Maj+F\n-\nI39\tAller à la ligne...\tCtrl+G\nI40\tAller à un fichier...\tCtrl+P\n-\nI41\tCommenter\tCtrl+/\nI42\tMettre en forme\n"
	"MAffichage\nI66\tSite\tCtrl+1\nI67\tFichiers\tCtrl+2\nI68\tBases de données\tCtrl+3\nI69\tRapports\tCtrl+4\n-\nI60\tVolet\tCtrl+B\nI61\tPanneau du bas\tCtrl+J\nI62\tNuméros de ligne\n-\nI45\tTexte plus grand\nI46\tTexte plus petit\n"
	"MSite\nI80\tVoir dans Jet\tF5\nI81\tDémarrer le serveur\nI82\tArrêter le serveur\tMaj+F5\nI83\tRedémarrer le serveur\n-\nI84\tPublier...\nI103\tComparer avec le serveur\nI101\tRéglages de publication...\n-\nI105\tServir ce site sur ce PC...\nI85\tOuvrir un terminal ici\nI86\tPalette...\nI172\tNouveau rapport\n"
	"MAide\nI185\tÀ propos de WebStudio\n";

static void build_ribbon ()
{
	rb::Ribbon &r = g_rib;
	r.create (&ui, "WebStudio");
	r.qat (M_SAVE, "glyph-tb-save", "Enregistrer (Ctrl+S)");
	r.qat (M_UNDO, "glyph-tb-undo", "Annuler (Ctrl+Z)");
	r.qat (M_REDO, "glyph-tb-redo", "Rétablir (Ctrl+Y)");
	r.file_command ("Accueil", "glyph-place-home", M_VIEWHOME);
	r.file_command ("Nouveau site", "glyph-tb-new", M_NEWSITE);
	r.file_command ("Ouvrir un dossier", "glyph-tb-open", M_OPENDIR);
	r.file_command ("Depuis un serveur", "glyph-tb-import", M_SERVERSITE);
	r.file_sep ();
	r.file_command ("Tout enregistrer", "glyph-tb-save", M_SAVEALL);
	r.file_command ("Fermer le site", "glyph-tb-cross", M_CLOSESITE);
	r.on_layout = layout_all;

	r.tab ("Accueil");
	r.group ("Site", "glyph-tb-play");
	{
		rb::Item &i = r.large (M_VIEW, "glyph-tb-play", "Lancer", "Enregistre tout et montre la page dans Jet (F5)", rb::F_SPLIT | rb::F_ACCENT);
		r.menu (i, M_VIEW, "Voir cette page"); r.menu (i, M_VIEWHOME + 1000, "Voir l'accueil du site");
	}
	r.large (M_PUBLISH, "glyph-tb-export", "Publier", "Envoie au serveur distant ce qui a changé");
	r.small (M_START, "glyph-tb-play", "Démarrer", "Démarre le serveur du site");
	r.small (M_STOP, "glyph-tb-stop", "Arrêter", "Arrête le serveur du site (Maj+F5)");
	r.small (M_RESTART, "glyph-tb-restart", "Redémarrer", "Redémarre le serveur du site");
	r.group ("Fichiers", "glyph-tb-file");
	{
		rb::Item &i = r.large (M_NEWFILE, "glyph-tb-new", "Nouveau", "Un nouveau fichier (Ctrl+N)", rb::F_SPLIT);
		r.menu (i, M_NEWPAGE, "Page HTML..."); r.menu (i, M_NEWCSS, "Feuille de style..."); r.menu (i, M_NEWJS, "Script..."); r.menu (i, M_NEWFILE, "Autre fichier..."); r.sep (i); r.menu (i, M_NEWDIR, "Dossier..."); r.menu (i, M_NEWDB, "Base de données...");
	}
	r.small (M_GOFILE, "glyph-tb-open", "Aller à...", "Ouvre un fichier du site par son nom (Ctrl+P)");
	r.small (M_ADDFILES, "glyph-tb-import", "Ajouter...", "Copie des fichiers dans le site");
	r.small (M_SAVEALL, "glyph-tb-save", "Tout enregistrer", "Enregistre tous les fichiers (Ctrl+Maj+S)");
	r.group ("Presse-papiers", "glyph-tb-paste");
	r.large (M_PASTE, "glyph-tb-paste", "Coller", "Coller (Ctrl+V)");
	r.small (M_CUT, "glyph-tb-cut", "Couper", "Couper (Ctrl+X)");
	r.small (M_COPY, "glyph-tb-copy", "Copier", "Copier (Ctrl+C)");
	r.group ("Édition", "glyph-tb-find");
	r.small (M_FIND, "glyph-tb-find", "Chercher", "Chercher dans ce fichier (Ctrl+F)");
	r.small (M_REPLACE, "glyph-tb-replace", "Remplacer", "Remplacer dans ce fichier (Ctrl+H)");
	r.small (M_FINDSITE, "glyph-tb-globe", "Dans le site...", "Chercher et remplacer dans tous les fichiers (Ctrl+Maj+F)");
	r.small (M_GOTO, "glyph-tb-numbers", "Aller à la ligne...", "Ctrl+G");
	r.small (M_COMMENT, "glyph-tb-comment", "Commenter", "Met ou retire un commentaire (Ctrl+/)");
	r.small (M_FORMAT, "glyph-tb-indent", "Mettre en forme", "Refait le retrait des lignes (Maj+Alt+F)");
	r.group ("Affichage", "glyph-tb-eye");
	r.small (M_PANE, "glyph-tb-navpane", "Volet", "Le volet de gauche (Ctrl+B)", rb::F_TOGGLE);
	r.small (M_BOTTOM, "glyph-tb-footer", "Panneau du bas", "Journal, recherche, problèmes (Ctrl+J)", rb::F_TOGGLE);
	r.small (M_NUMBERS, "glyph-tb-numbers", "Numéros de ligne", 0, rb::F_TOGGLE);
	r.group ("Outils", "glyph-tb-terminal");
	r.large (M_TERMINAL, "glyph-tb-terminal", "Terminal", "Un terminal dans le dossier du site");
	r.large (M_PALETTE, "glyph-tb-theme", "Palette...", "Les couleurs du modèle de ce site");

	s_tabRemote = r.tab ("Distant");
	r.group ("Serveur", "glyph-tb-globe");
	r.large (M_REMOTESET, "glyph-gear", "Réglages...", "Où publier ce site");
	r.large (M_REMOTETEST, "glyph-tb-check", "Tester la connexion", "Se connecte, sans rien envoyer");
	r.large (M_PUBLICSITE, "glyph-tb-globe", "Ouvrir le site public", "Le site en ligne, dans Jet");
	r.group ("Échanger", "glyph-tb-export");
	r.large (M_PUBLISH, "glyph-tb-export", "Publier", "Envoie au serveur ce qui a changé", rb::F_ACCENT);
	r.large (M_PULLFILES, "glyph-tb-import", "Récupérer", "Prend ce qui a changé sur le serveur");
	r.large (M_COMPARE, "glyph-tb-find", "Comparer", "Ce qui diffère entre ce dossier et le serveur");
	r.group ("Ce PC", "glyph-tb-server");
	r.large (M_LOCALWEB, "glyph-tb-server", "Serveur web...", "Servir ce site depuis ce PC, même quand WebStudio est fermé");

	s_tabSource = r.tab ("Code source");
	r.group ("Dépôt", "glyph-tb-branch");
	r.large (M_SOURCE, "glyph-tb-branch", "Changements", "Ce qui a changé depuis le dernier commit");
	r.small (M_BRANCH, "glyph-tb-branch", "Branche...", "Passer à une autre branche");
	r.small (M_NEWBRANCH, "glyph-tb-new", "Nouvelle branche...");
	r.small (M_HISTORY, "glyph-tb-datetime", "Historique...", "Les derniers commits");
	r.group ("Changements", "glyph-tb-check");
	r.large (M_COMMIT, "glyph-tb-check", "Valider", "Un commit des fichiers cochés", rb::F_ACCENT);
	r.large (M_REVERT, "glyph-tb-undo", "Annuler les changements", "Rend au fichier choisi son texte du dernier commit");
	r.group ("Synchroniser", "glyph-tb-export");
	r.large (M_PUSH, "glyph-tb-export", "Pousser", "Envoie les commits au serveur");
	r.large (M_PULL, "glyph-tb-import", "Tirer", "Prend les commits du serveur");
	r.small (M_SOURCEREAD, "glyph-tb-restart", "Actualiser");

	s_tabTable = r.tab ("Table", true);
	r.group ("Affichage", "glyph-tb-table");
	r.large (M_DATA, "glyph-tb-table", "Données", "Les lignes de la table", rb::F_TOGGLE);
	r.large (M_STRUCT, "glyph-tb-design", "Structure", "Ses colonnes", rb::F_TOGGLE);
	r.group ("Lignes", "glyph-tb-plus");
	r.large (M_ADDROW, "glyph-tb-plus", "Nouvelle ligne");
	r.large (M_DROPROW, "glyph-tb-trash", "Supprimer", "Supprime la ligne choisie");
	r.small (M_SORT, "glyph-tb-sorter", "Trier", "Trie par la colonne choisie");
	r.small (M_FILTER, "glyph-tb-filter", "Filtrer...", "Seulement les lignes qui contiennent un texte");
	r.small (M_ADDCOL, "glyph-tb-addfield", "Nouvelle colonne...");
	r.group ("Base", "glyph-tb-database");
	r.large (M_NEWTABLE, "glyph-tb-table", "Nouvelle table...");
	r.large (M_NEWQUERY, "glyph-tb-query", "Nouvelle requête", "Du SQL sur cette base");
	r.small (M_CSVIN, "glyph-tb-import", "Importer un CSV...");
	r.small (M_CSVOUT, "glyph-tb-export", "Exporter en CSV...");
	r.small (M_INBASE, "glyph-tb-database", "Ouvrir dans Base", "Tables, formulaires, états : l'app Base");

	s_tabQuery = r.tab ("Requête", true);
	r.group ("Requête", "glyph-tb-query");
	r.large (M_RUNQUERY, "glyph-tb-play", "Exécuter", "Exécute la requête, ou le texte sélectionné (F5)", rb::F_ACCENT);
	r.large (M_NEWQUERY, "glyph-tb-new", "Nouvelle requête");
	r.large (M_SAVEQUERY, "glyph-tb-save", "Enregistrer...", "Garde la requête avec le site");
	r.group ("Résultat", "glyph-tb-table");
	r.large (M_TOPAGE, "glyph-tb-code", "Copier pour la page", "Le résultat, en tableau HTML, dans le presse-papiers");
	r.large (M_CSVOUT, "glyph-tb-export", "Exporter en CSV...");

	s_tabReport = r.tab ("Rapport", true);
	r.group ("Rapport", "glyph-tb-report");
	r.large (M_REPORT, "glyph-tb-report", "Nouveau rapport", "Lit toutes les pages du site et dit ce qui ne va pas", rb::F_ACCENT);
	r.large (M_REPORTWEB, "glyph-tb-globe", "Autre adresse...", "Le rapport d'un site en ligne");
	r.group ("Montrer", "glyph-tb-filter");
	r.small (M_RERR, "glyph-tb-stop", "Erreurs", 0, rb::F_TOGGLE);
	r.small (M_RWARN, "glyph-tb-comment", "Avertissements", 0, rb::F_TOGGLE);
	r.small (M_RNOTE, "glyph-tb-notes", "Conseils", 0, rb::F_TOGGLE);
	r.group ("Résultat", "glyph-tb-right");
	r.large (M_RGO, "glyph-tb-right", "Aller à la ligne", "Ouvre la page à l'endroit de la remarque");
	r.large (M_RCSV, "glyph-tb-export", "Exporter en CSV...");
}

// ---- la barre d'etat ---------------------------------------------------------------------------------------------------------------------------
static void status_paint (long, long w, long h)
{
	s_hots.clear ();
	ui_fill (0, 0, w, h, jet (TJ_FACE));
	ui_fill (0, 0, w, 1, jet (TJ_LINE));
	const unsigned c = jet (TJ_TEXT2);
	int x = 14, base = (int) h / 2 + 5, r = (int) w - 24;
	if (!g.site.open ()) { text (s_message.empty () ? Str (TR ("Prêt")) : s_message, x, base, c, 12, 0, (int) w - 40); return; }
	auto item = [&] (const Str &t, std::function<void ()> f, unsigned dot, const char *gl) {
		int tw = text_w (t, 12) + (dot ? 16 : 0) + (gl ? 20 : 0);
		if (x + tw > w - 40) return;
		if (f && s_hots.hover (x - 6, 2, tw + 12, (int) h - 3)) ui_rbox (x - 6, 3, tw + 12, h - 5, 5, jet (TJ_HOVER), jet (TJ_HOVER));
		if (f) s_hots.add (x - 6, 2, tw + 12, (int) h - 3, f);
		int tx = x;
		if (dot) { ui_vp_disc ((x + 5) * 16, h * 8, 66, dot - 1); tx += 16; }
		if (gl) { glyph (gl, x, (int) h / 2 - 7, 14, c); tx += 20; }
		text (t, tx, base, c, 12);
		x += tw + 22;
	};
	if (srv_port ()) item (fmt ("localhost:%d", srv_port ()), [] { command (M_VIEW); }, jet (TJ_SUCCESS) + 1, 0);
	else item (srv_on () ? TR ("Démarrage...") : TR ("Serveur arrêté"), [] { command (srv_on () ? M_STOP : M_START); }, jet (srv_on () ? TJ_WARNING : TJ_TEXT3) + 1, 0);
	Str b = branch_text ();
	if (!b.empty ()) item (b, [] { command (M_SOURCE); }, 0, "glyph-tb-branch");
	if (g_remoteJob.busy ()) item (g_remoteJob.what (), [] { command (M_REMOTE); }, 0, "glyph-tb-export");
	if (Doc *d = g.code ())
	{
		static const char *const L[] = { "Texte", "HTML", "CSS", "JavaScript", "JSON", "Markdown", "SQL", "INI", "PHP", "C" };
		Str e = ext_of (d->rel);
		for (char &k : e) if (k >= 'a' && k <= 'z') k -= 32;
		Str t = d->code.lang == L_HTML ? Str (L[1]) : d->code.lang == L_TEXT ? Str (TR (L[0])) : e;
		Str p = fmt (TR ("Li %d, col %d"), d->code.caret.line + 1, d->code.cells (d->code.caret.line, d->code.caret.col) + 1);
		int tw = text_w (t, 12), pw = text_w (p, 12);
		text (t, r - tw, base, c, 12);
		if (s_hots.hover (r - tw - 28 - pw, 2, pw + 12, (int) h - 3)) ui_rbox (r - tw - 28 - pw, 3, pw + 12, h - 5, 5, jet (TJ_HOVER), jet (TJ_HOVER));
		text (p, r - tw - 22 - pw, base, c, 12);
		s_hots.add (r - tw - 28 - pw, 2, pw + 12, (int) h - 3, [] { go_line (); });
		r -= tw + pw + 50;
	}
	if (!s_message.empty () && r - x > 40) text (s_message, x, base, jet (TJ_TEXT1), 12, 0, r - x);
}
static long status_mouse (long v, long k, long x, long y, long i) { s_hots.mouse (v, k, x, y, i); return 0; }

// ---- la place de chaque chose --------------------------------------------------------------------------------------------------------------------
static long s_image;							// une image ouverte, « Distant » : ce qui n'est pas du code
static void image_paint (long, long w, long h)
{
	ui_fill (0, 0, w, h, jet (TJ_SURFACE));
	Doc *d = g.doc ();
	if (!d || d->kind != DK_IMAGE) return;
	Str info = d->rel;
	if (d->iw) info += fmt ("   %d x %d", d->iw, d->ih);
	info += "   " + size_text (d->size);
	text (info, 16, 25, jet (TJ_TEXT2), 13, 0, (int) w - 32);
	if (!d->image) { text (TR ("Cette image ne peut pas être montrée."), 16, 60, jet (TJ_TEXT1), 13); return; }
	int W = (int) w - 48, H = (int) h - 72, iw = std::max (1, d->iw), ih = std::max (1, d->ih);
	double k = std::min (1.0, std::min ((double) W / iw, (double) H / ih));
	int a = std::max (1, (int) (iw * k)), b = std::max (1, (int) (ih * k)), x = 24 + (W - a) / 2, y = 48 + (H - b) / 2;
	unsigned c1 = jet (TJ_SURFACE), c2 = jet (TJ_SUNKEN);
	for (int j = 0; j < b; j += 10) for (int i = 0; i < a; i += 10) ui_fill (x + i, y + j, std::min (10, a - i), std::min (10, b - j), (i + j) / 10 & 1 ? c2 : c1);	// (le damier de la transparence)
	ui_image_draw (d->image, x, y, a, b);
	ui_frame (x - 1, y - 1, a + 2, b + 2, jet (TJ_LINE));
}
enum { STATUS_H = 28, TABS_H = 36 };
static int s_splitY = -1, s_splitX, s_splitW;					// le bord du panneau du bas, a tirer
void layout_all ()
{
	const int w = ui.w, h = ui.h;
	g_rib.place (w, h);
	int top = g_rib.height (), H = h - top - STATUS_H;
	bool site = g.screen == SC_SITE, files = site && g.space == SP_FILES;
	bool pane = site && g.pane;
	int pw = pane ? w < 900 ? 200 : 236 : 0, x = pw, W = w - pw;
	home_show (!site);
	ui_w_show (g_pane, pane);
	if (!site) home_place (0, top, w, H);
	view_place (g_pane, 0, top, std::max (pw, 1), H);
	view_place (s_status, 0, h - STATUS_H, w, STATUS_H);
	int bh = files && g.bottom ? std::max (90, std::min (g.bottomH, H - TABS_H - 120)) : 0;
	if (H - TABS_H - bh < 110) bh = 0;
	Doc *d = g.doc ();
	bool tabs = files && !g.docs.empty ();
	ui_w_show (g_tabs, tabs);
	int th = tabs ? TABS_H : 0, cy = top + th, ch = H - th - bh;
	view_place (g_tabs, x, top, W, TABS_H);
	editor_place (x, cy, W, ch);
	editor_show (files);
	view_place (s_image, x, cy, W, ch);
	ui_w_show (s_image, files && ((d && d->kind == DK_IMAGE) || !d));
	view_place (g_remoteView, x, cy, W, ch);
	ui_w_show (g_remoteView, files && d && d->kind == DK_REMOTE);
	source_place (x, cy, W, ch);
	source_show (files && d && d->kind == DK_SOURCE);
	if (site && g.space == SP_SITE) panel_place (x + 24, top + 60, W - 48, H - 84);
	else panel_place (x, h - STATUS_H - bh, W, std::max (bh, 34));
	panel_show (bh > 0);
	s_splitY = bh ? h - STATUS_H - bh : -1; s_splitX = x; s_splitW = W;
	view_place (g_siteView, x, top, W, H);
	ui_w_show (g_siteView, site && g.space == SP_SITE);
	data_place (x, top, W, H);
	data_show (site && g.space == SP_DATA);
	view_place (g_reportView, x, top, W, H);
	ui_w_show (g_reportView, site && g.space == SP_REPORT);
	redraw_all ();
}
static void redraw_now ()
{
	s_redraw = false;
	for (long v : { g_pane, g_tabs, g_edit, g_panel, g_home, g_siteView, g_dataView, g_reportView, g_remoteView, g_sourceView, s_status, s_image, g_rib.handle (), g_sql.view }) ui_view_dirty (v);
	ui_w_draw (0);
	ui_update_all ();
}
static long resized (long, long) { ui_fill (0, 0, ui.w, ui.h, jet (TJ_FACE)); layout_all (); return 0; }

void ribbon_state ()
{
	const bool s = g.screen == SC_SITE;
	Doc *c = g.code ();
	bool q = s && g.space == SP_DATA && data_kind () == 3, t = s && g.space == SP_DATA && data_kind () && !q;
	static const int SITE[] = { M_VIEW, M_PUBLISH, M_NEWFILE, M_GOFILE, M_ADDFILES, M_SAVEALL, M_FINDSITE, M_PANE, M_BOTTOM, M_NUMBERS, M_TERMINAL, M_PALETTE, M_REMOTESET, M_REMOTETEST, M_PUBLICSITE, M_PULLFILES, M_COMPARE, M_LOCALWEB,
		M_SOURCE, M_BRANCH, M_NEWBRANCH, M_HISTORY, M_COMMIT, M_REVERT, M_PUSH, M_PULL, M_SOURCEREAD, M_CLOSESITE };
	for (int i : SITE) g_rib.set_enabled (i, s);
	for (int i : { M_PASTE, M_CUT, M_COPY, M_UNDO, M_REDO, M_FIND, M_REPLACE, M_GOTO, M_COMMENT, M_FORMAT, M_SAVE }) g_rib.set_enabled (i, c || (q && (i == M_PASTE || i == M_CUT || i == M_COPY || i == M_UNDO || i == M_REDO || i == M_SAVE)));
	if (s)
	{
		g_rib.set_enabled (M_START, !srv_on ()); g_rib.set_enabled (M_STOP, srv_on ()); g_rib.set_enabled (M_RESTART, srv_on ());
		Str a, b;
		g_rib.set_enabled (M_PALETTE, palette_of (g.site.root, a, b));
		g_rib.set_enabled (M_PUBLICSITE, !g_sync.set.url.empty ());
		g_rib.set_enabled (M_REMOTETEST, g_sync.set.set () && !g_remoteJob.busy ()); g_rib.set_enabled (M_PULLFILES, g_sync.set.set () && !g_remoteJob.busy ()); g_rib.set_enabled (M_COMPARE, g_sync.set.set () && !g_remoteJob.busy ()); g_rib.set_enabled (M_PUBLISH, !g_remoteJob.busy ());
		for (int i : { M_BRANCH, M_NEWBRANCH, M_HISTORY, M_COMMIT, M_REVERT, M_PULL, M_PUSH }) g_rib.set_enabled (i, g_repo.repo);
	}
	else for (int i : { M_START, M_STOP, M_RESTART }) g_rib.set_enabled (i, false);
	g_rib.set_on (M_PANE, g.pane); g_rib.set_on (M_BOTTOM, g.bottom); g_rib.set_on (M_NUMBERS, g.numbers);
	g_rib.set_on (M_DATA, data_kind () == 1); g_rib.set_on (M_STRUCT, data_kind () == 2);
	g_rib.set_enabled (M_ADDROW, data_kind () == 1); g_rib.set_enabled (M_DROPROW, data_kind () == 1); g_rib.set_enabled (M_SORT, data_kind () == 1); g_rib.set_enabled (M_FILTER, data_kind () == 1);
	static int was = -1;
	int now = t ? 1 : q ? 2 : s && g.space == SP_REPORT ? 3 : 0;
	g_rib.show_tab (s_tabTable, t, now != was); g_rib.show_tab (s_tabQuery, q, now != was); g_rib.show_tab (s_tabReport, now == 3, now != was);
	was = now;
	Str title = s ? g.name + " : WebStudio" : Str ("WebStudio");
	g_rib.set_title (title.c_str ());
	ui_view_dirty (s_status);
}
void go_space (int k)
{
	if (g.screen != SC_SITE) return;
	g.space = k;
	if (k == SP_DATA) data_open ();
	if (k == SP_REPORT) report_open ();
	layout_all ();
	ribbon_state ();
	if (k == SP_FILES && g.code ()) ui_w_focus (g_code.view);
}

// ---- ouvrir, fermer un site ------------------------------------------------------------------------------------------------------------------------
static Ini s_ini;
Strs recent_sites () { Strs v; for (const Str &s : s_ini.all ("recent")) if (is_dir (s)) v.push_back (s); return v; }
static void settings_save ()
{
	Strs r = recent_sites ();
	Ini n;
	for (size_t i = 0; i < r.size () && i < 12; i++) n.v.push_back ({ "recent", r[i] });
	n.set ("size", num (g.size)); n.set ("numbers", g.numbers ? "1" : "0"); n.set ("panel", num (g.bottomH));
	n.set ("author", s_ini.get ("author"));
	s_ini = n;
	n.save (SETTINGS);
}
static void place_save ()						// ce qui etait ouvert, dans le site
{
	Ini n;
	for (auto &d : g.docs) if (d->kind == DK_CODE || d->kind == DK_IMAGE) n.v.push_back ({ "open", d->rel });
	Doc *d = g.doc ();
	if (d && !d->rel.empty ()) n.set ("current", d->rel);
	n.save (g.site.path (".webstudio/session.ini"));
}
bool open_site (const Str &dir)
{
	if (!is_dir (dir)) { tell ("WebStudio", Str (TR ("Ce dossier n'existe plus :")) + "\n" + dir); return false; }
	if (!close_site ()) return false;
	g.site = Site ();
	g.site.root = dir;
	while (g.site.root.size () > 1 && g.site.root.back () == '/') g.site.root.pop_back ();
	g.site.scan ();
	g.name = base_name (g.site.root);
	g.screen = SC_SITE;
	g.space = SP_FILES;
	g_sitePage = 0;
	Strs r = { g.site.root };
	for (const Str &s : recent_sites ()) if (s != g.site.root) r.push_back (s);
	Ini keep = s_ini;
	s_ini.v.clear ();
	for (const Str &s : r) s_ini.v.push_back ({ "recent", s });
	s_ini.set ("author", keep.get ("author"));
	settings_save ();
	pane_reset ();
	remote_open ();
	source_read ();
	report_open ();
	Ini s;
	s.load (g.site.path (".webstudio/session.ini"));
	for (const Str &f : s.all ("open")) if (g.site.file (f) && !is_database (f)) open_file (f);
	Str cur = s.get ("current");
	if (g.docs.empty ()) for (const char *p : { "index.html", "index.php", "index.htm", "public/index.html" }) if (g.site.file (p)) { cur = p; break; }
	if (!cur.empty () && g.site.file (cur)) open_file (cur);
	layout_all ();
	ribbon_state ();
	status (fmt (TR ("%d fichiers, %s"), g.site.count (), size_text (g.site.total ()).c_str ()));
	return true;
}
bool close_site ()
{
	if (!g.site.open ()) return true;
	Strs open;
	place_save ();
	Str root = g.site.root;
	if (!close_docs ()) return false;
	srv_stop ();
	remote_closed (); source_closed (); data_closed (); report_closed ();
	g_requests.clear ();
	g.site = Site ();
	g.docs.clear ();
	g.cur = -1;
	g.screen = SC_HOME;
	home_go (0);
	layout_all ();
	ribbon_state ();
	return true;
}

// ---- les commandes -----------------------------------------------------------------------------------------------------------------------------------
static void edit_command (int what)
{
	long f = ui_w_get_focus ();
	if (f == g_code.view) g_code.edit (what);
	else if (f == g_sql.view) g_sql.edit (what);
	else if (g.code ()) { ui_w_focus (g_code.view); g_code.edit (what); }
	else if (g_sql.code) { ui_w_focus (g_sql.view); g_sql.edit (what); }
}
void command (int id)
{
	const bool s = g.screen == SC_SITE;
	Doc *c = g.code ();
	switch (id)
	{
	case M_NEWSITE: if (close_site ()) { home_go (1); layout_all (); } return;
	case M_SERVERSITE: server_site_dialog (); return;
	case M_OPENDIR: { char p[1024] = ""; make_dirs (SITES_DIR); if (ui_folder_choose ((long) SITES_DIR, (long) p, sizeof p) == 1) open_site (p); redraw_all (); return; }
	case M_VIEWHOME: case M_CLOSESITE: close_site (); return;
	case M_QUIT: if (close_site ()) s_quit = true; return;
	case M_ABOUT: tell ("WebStudio", Str ("WebStudio 2.0\n\n") + TR ("Des sites web, de l'éditeur au serveur, dans Korin OS.")); return;
	}
	if (!s) return;
	switch (id)
	{
	case M_NEWFILE: ask_file ("", false); break;
	case M_NEWPAGE: ask_file ("page.html", false); break;
	case M_NEWCSS: ask_file ("style.css", false); break;
	case M_NEWJS: ask_file ("script.js", false); break;
	case M_NEWDIR: ask_file ("", true); break;
	case M_NEWDB: ask_file (".data/site.db", false); break;
	case M_ADDFILES: { char p[1024] = ""; ui_file_filter (0); if (ui_file_open ((long) "HOME:/", (long) p, sizeof p) == 1) add_files ({ p }, pane_dir ()); redraw_all (); break; }
	case M_RENAME: rename_file (pane_file ()); break;
	case M_DELETE: delete_file (pane_file ()); break;
	case M_SAVE:
		if (g.space == SP_DATA && data_kind () == 3) { data_command (M_SAVEQUERY); break; }
		if (c && save_doc (c)) { site_changed (); srv_reload (); status (Str (TR ("Enregistré :")) + " " + c->rel); tabs_dirty (); }
		break;
	case M_SAVEALL: save_all (); break;
	case M_CLOSETAB: if (g.space == SP_FILES) close_doc (g.cur); break;
	case M_UNDO: edit_command (UTE_UNDO); break;
	case M_REDO: edit_command (UTE_REDO); break;
	case M_CUT: edit_command (UTE_CUT); break;
	case M_COPY: edit_command (UTE_COPY); break;
	case M_PASTE: edit_command (UTE_PASTE); break;
	case M_ALL: edit_command (UTE_ALL); break;
	case M_FIND: find_show (true); break;
	case M_REPLACE: find_show (true, true); break;
	case M_FINDSITE: find_in_site (); break;
	case M_GOTO: go_line (); break;
	case M_GOFILE: go_file (); break;
	case M_COMMENT: if (c) { c->code.comment (); g_code.edited (); } break;
	case M_FORMAT: if (c) { c->code.format (); g_code.edited (); } break;
	case M_NEXTTAB: case M_PREVTAB: if (g.space != SP_FILES) go_space (SP_FILES); if (int n = (int) g.docs.size ()) show_doc ((g.cur + (id == M_NEXTTAB ? 1 : n - 1)) % n); break;
	case M_BIGGER: g.size = std::min (24, g.size + 1); g_code.reveal (); settings_save (); break;
	case M_SMALLER: g.size = std::max (10, g.size - 1); g_code.reveal (); settings_save (); break;
	case M_PANE: g.pane = !g.pane; layout_all (); break;
	case M_BOTTOM: g.bottom = !g.bottom; layout_all (); break;
	case M_NUMBERS: g.numbers = !g.numbers; g_code.dirty (); settings_save (); break;
	case M_SPSITE: case M_SPFILES: case M_SPDATA: case M_SPREPORT: go_space (id - M_SPSITE); break;
	case M_VIEW: if (g.space == SP_DATA && data_kind () == 3) data_command (M_RUNQUERY); else view_in_jet (); break;
	case M_VIEWHOME + 1000: view_in_jet (true); break;
	case M_START: srv_start (); break;
	case M_STOP: srv_stop (); break;
	case M_RESTART: srv_stop (); srv_start (); break;
	case M_TERMINAL: if (launch ({ TERMINAL }, real_path (g.site.root)) <= 0) status (TR ("Le terminal ne peut pas être lancé.")); break;
	case M_PALETTE: palette_dialog (); break;
	case M_PUBLISH: remote_publish (); break;
	case M_REMOTE: if (g_sync.set.set ()) open_page (DK_REMOTE, "Distant"); else remote_dialog (); break;
	case M_REMOTESET: remote_dialog (); break;
	case M_REMOTETEST: remote_test (); break;
	case M_PUBLICSITE: if (!g_sync.set.url.empty ()) open_url (g_sync.set.url); break;
	case M_COMPARE: case M_PULLFILES: remote_compare (true); break;
	case M_LOCALWEB: serve_dialog (); break;
	case M_REPORT: report_run (); break;
	case M_REPORTWEB: case M_RPRINT: case M_RCSV: case M_RGO: case M_RERR: case M_RWARN: case M_RNOTE: report_command (id); break;
	default:
		if (id >= M_SOURCE && id <= M_SOURCEREAD) source_command (id);
		else if (id >= M_DATA && id <= M_TOPAGE) data_command (id);
	}
	ribbon_state ();
}

static bool shortcut (int hid, int mods, int ch)
{
	bool ctrl = (mods & UI_MOD_CTRL) != 0, shift = (mods & UI_MOD_SHIFT) != 0, alt = (mods & UI_MOD_ALT) != 0;
	int id = 0;
	if (hid == KEY_TAB && ctrl) id = shift ? M_PREVTAB : M_NEXTTAB;
	else if (hid == 0x3E) id = shift ? M_STOP : M_VIEW;
	else if (ctrl && !alt && hid >= 0x1E && hid <= 0x21) id = M_SPSITE + hid - 0x1E;
	else if (ctrl && !alt && (ch == '/' || ch == ':' || hid == 0x54)) id = M_COMMENT;
	else if (ctrl && !alt && (hid == 0x2E || hid == 0x57)) id = M_BIGGER;
	else if (ctrl && !alt && (hid == 0x2D || hid == 0x56)) id = M_SMALLER;
	else if (alt && shift && !ctrl && (ch == 'f' || ch == 'F' || hid == 0x09)) id = M_FORMAT;
	else if (hid == 0x3C) { later ([] { find_next (false); }); return true; }	// F3
	else if (ctrl && (hid == KEY_ENTER || hid == KEY_ESC)) return true;		// (UIKit les lirait Ctrl+E)
	if (!id) return false;
	later ([id] { command (id); });
	return true;
}
static bool handle (long t)
{
	if (t == WEV_CLOSE) { later ([] { command (M_QUIT); }); return true; }
	if (t == WEV_MENU) { int id = (int) ui_ev_field (&ui, EV_CODE); later ([id] { command (id); }); return true; }
	if (t == WEV_DROP)
	{
		static char b[65536];
		long kind = 0, n = uikit_drop_get (b, sizeof b - 1, &kind);
		if (n > 0 && kind == UDT_FILES)
		{
			b[n] = 0;
			Strs f;
			for (const Str &x : split (b, '\n')) if (!trim (x).empty ()) f.push_back (trim (x));
			Str dir = g.site.open () ? pane_dir () : Str ();
			later ([f, dir] { if (g.site.open ()) add_files (f, dir); else if (!f.empty () && is_dir (f[0])) open_site (f[0]); });
		}
		return true;
	}
	// le bord du panneau du bas se tire
	static bool split = false;
	if (t == WEV_MOUSE)
	{
		int x = (int) ui_ev_field (&ui, EV_X), y = (int) ui_ev_field (&ui, EV_Y), k = (int) ui_ev_field (&ui, EV_KIND);
		if (split && k == 0) { g.bottomH = std::max (90, (int) ui.h - STATUS_H - y); layout_all (); return true; }
		if (split && k == 2) { split = false; settings_save (); return true; }
		if (k == 1 && s_splitY >= 0 && x >= s_splitX && x < s_splitX + s_splitW && y >= s_splitY - 3 && y <= s_splitY + 3) { split = true; return true; }
	}
	bool down = t == WEV_KEY && ui_ev_field (&ui, EV_KIND);
	int hid = down ? (int) ui_ev_field (&ui, EV_CODE) : 0, mods = down ? (int) ui_ev_field (&ui, EV_MODS) : 0, ch = down ? (int) ui_ev_field (&ui, EV_CHAR) : 0;
	if (down && g.screen == SC_SITE && ((hid == KEY_TAB && (mods & UI_MOD_CTRL)) || hid == 0x3E) && shortcut (hid, mods, ch)) return true;
	long code = 0, taken = 0, w = uikit_w_event (&code, &taken);
	if (t == WEV_THEME) { layout_all (); return true; }
	if (t == WEV_FOCUS && ui_ev_field (&ui, EV_KIND)) later ([] { docs_look (); ribbon_state (); });
	if (code)
	{
		int id = g_rib.event (w, code);
		if (id > 0) { later ([id] { command (id); }); return true; }
		if (home_event (w, code) || editor_event (w, code) || panel_event (w, code) || data_event (w, code) || source_event (w, code)) return true;
	}
	if (down && !taken && !editor_key (hid, mods) && !g_rib.key (hid, mods) && !shortcut (hid, mods, ch))
	{
		long id = ui_menu_key (0);
		if (id > 0) { int c = (int) id; later ([c] { command (c); }); }
	}
	else if (down && taken) ui_view_dirty (s_status);
	return true;
}

int main (int argc, char **argv)
{
	if (getenv ("WEBSTUDIO_GIT_PASS")) return git_answer (argc > 1 ? argv[1] : 0);	// (git demande le nom, le mot de passe)
	if (!uikit_open (&ui)) return 1;
	signal (SIGPIPE, SIG_IGN);
	ui_tr_load ((long) fmt (APPDIR "lang-%s.txt", (const char *) ui_lang ()).c_str ());
	s_ini.load (SETTINGS);
	g.size = std::max (10, std::min (24, atoi (s_ini.get ("size", "14").c_str ())));
	g.numbers = s_ini.get ("numbers", "1") != "0";
	g.bottomH = std::max (90, atoi (s_ini.get ("panel", "190").c_str ()));
	long scr[4] = { 1280, 800, 0, 0 };
	ui_screen ((long) scr);
	long w = std::min (scr[0] - 60, 1440l), h = std::min (scr[1] - scr[2] - scr[3] - 50, 900l);
	if (ui_window_ex (-1, -1, w, h, (long) "WebStudio", WF_RESIZABLE) <= 0) return 1;
	if (scr[0] <= 1280) ui_maximize ();
	ui_min_size (640, 420);
	ui_on_resize ((long) resized, 0);
	ui_menu ((long) MENUS);
	if (ui.h < 640) g.bottom = false;
	if (ui.w < 760) g.pane = false;
	build_ribbon ();
	s_status = ui_view (0, 0, 10, 10, 0); ui_view_on (s_status, (long) status_paint, (long) status_mouse, 0, 0);
	s_image = ui_view (0, 0, 10, 10, 0); ui_view_on (s_image, (long) image_paint, 0, 0, 0);
	home_init (); pane_init (); tabs_init (); editor_init (); panel_init (); site_init (); remote_init (); source_init (); data_init (); report_init ();
	layout_all ();
	ribbon_state ();
	redraw_now ();
	if (argc > 3 && !strcmp (argv[1], "--new")) new_site (argv[2], argv[3], argc > 4 ? argv[4] : "", false, false);	// webstudio --new NOM MODELE [PALETTE]
	else if (argc > 1)
	{
		Str p = argv[1];
		if (is_dir (p)) open_site (p);
		else if (exists (p) && open_site (dir_name (p))) open_file (base_name (p));
	}
	while (!s_quit)
	{
		long t = ui_event (60);
		if (t > 0) handle (t);
		else ui_w_idle ();
		std::vector<std::function<void ()> > now;
		now.swap (s_later);
		for (auto &f : now) { f (); s_redraw = true; }
		srv_poll ();
		docs_tick ();
		remote_tick ();
		source_tick ();
		report_tick ();
		data_tick ();
		home_tick ();
		g_code.tick ();
		g_sql.tick ();
		if (!s_message.empty () && secs () - s_messageAt > 8) { s_message.clear (); ui_view_dirty (s_status); }
		if (s_redraw) redraw_now ();
		ui_view_flush ();
	}
	return 0;
}
