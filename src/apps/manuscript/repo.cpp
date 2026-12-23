//
// repo.cpp -- le depot git du roman : importer depuis une adresse, envoyer, recuperer (le travail : git.cpp)
//
#include "ui.h"
#include <time.h>

static Git s_git;
static const char *why ()
{
	switch (s_git.why)
	{
	case GW_NOGIT: return "Git n'est pas installé : ajoutez le paquet Git depuis Paquets.";
	case GW_AUTH: return "Le dépôt refuse ce compte ou ce mot de passe.";
	case GW_NOTFOUND: return "Aucun dépôt à cette adresse, ou il est privé.";
	case GW_NET: return "Le serveur ne répond pas : vérifiez le réseau et l'adresse.";
	case GW_REFUSED: return "Le dépôt a refusé l'envoi. Rien n'est perdu : tout est enregistré ici.";
	case GW_CONFLICT: return "Le même passage a changé ici et dans le dépôt. Rien n'est perdu : votre version est enregistrée ici, l'autre reste dans le dépôt.";
	}
	return "Git n'a pas pu finir.";
}
static long s_box[2];							// les champs du dialogue ouvert
static long enter (long d, long w, long note)				// Entree dans un champ : l'autre s'il est vide, sinon le bouton par defaut
{
	if (note != UN_ACTIVATE || (w != s_box[0] && w != s_box[1])) return 0;
	long other = s_box[w == s_box[0]];
	if (*(const char *) ui_w_get_text (other)) ui_dialog_close (d, 1); else ui_w_focus (other);
	return 0;
}
static bool ask_account (GitTask &t)
{
	long d = ui_dialog_begin (480, 250, (long) TR ("Compte du dépôt"));
	ui_text_wrap ((long) TR ("Ce dépôt demande un compte. Sur GitHub, GitLab et les autres, le mot de passe est un jeton d'accès, à créer dans les réglages du compte."), 20, 44, 440, jet (TJ_TEXT2), F_UI (), 13, 0);
	ui_label (20, 116, 110, 20, (long) TR ("Nom"), 0);
	long a = ui_textbox (130, 110, 330, 30, 0);
	ui_w_set_text (a, (long) t.user.c_str ());
	ui_label (20, 156, 110, 20, (long) TR ("Jeton"), 0);
	long b = ui_textbox (130, 150, 330, 30, 1);			// (UTF_PASSWORD)
	long e = ui_dialog_button (d, 0, (long) TR ("Continuer"), 1, UB_DEFAULT, 480 - 14);
	ui_dialog_button (d, 1, (long) TR ("Annuler"), 0, 0, e);
	ui_dialog_cancel (d, 0);
	s_box[0] = a; s_box[1] = b;
	ui_w_focus (t.user.empty () ? a : b);
	long r = ui_dialog_run (d, (long) enter, 0);
	t.user = trim ((const char *) ui_w_get_text (a));
	t.pass = trim ((const char *) ui_w_get_text (b));
	ui_dialog_end (d);
	return r == 1 && !t.pass.empty ();
}
static long tick (long d) { if (!s_git.busy ()) ui_dialog_close (d, 1); return 0; }
static bool work (GitTask &t, const char *doing)			// l'attente, le compte s'il en faut un, et ce qui n'a pas marche
{
	static Str site, user, pass;					// le compte donne, jusqu'a la fermeture : git n'a pas toujours ou le garder
	size_t k = t.url.find ("://");
	const Str here = k == Str::npos ? t.url : t.url.substr (0, t.url.find ('/', k + 3));
	if (here == site) { t.user = user; t.pass = pass; }
	for (bool asked = false;;)
	{
		s_git.start (t);
		long d = ui_dialog_begin (420, 130, (long) TR ("Dépôt git"));
		ui_label (20, 48, 380, 20, (long) TR (doing), 0);
		ui_dialog_button (d, 0, (long) TR ("Annuler"), 0, 0, 420 - 14);
		ui_dialog_cancel (d, 0);
		ui_dialog_timer (d, (long) tick, 100);
		if (ui_dialog_run (d, 0, 0) != 1 && s_git.busy ()) s_git.cancel ();
		ui_dialog_end (d);
		s_git.wait ();
		if (s_git.why == GW_OK) { if (asked) { site = here; user = t.user; pass = t.pass; } return true; }
		if (s_git.why == GW_CANCEL || s_git.why == GW_AGAIN) return false;
		if (s_git.why == GW_AUTH && !asked) { t.pass.clear (); if (!ask_account (t)) return false; asked = true; continue; }
		Str m = TR (why ());
		if (s_git.why != GW_NOGIT && s_git.why != GW_NET && !s_git.detail.empty ()) m += "\n\n" + s_git.detail;
		ui_message ((long) TR ("Dépôt git"), (long) m.c_str (), UM_OK);
		return false;
	}
}
void import_git ()
{
	Str u;
	if (!ask ("Importer depuis un dépôt git", "Adresse du dépôt (https://...) :", u) || git_url (u).empty ()) return;
	GitTask t;
	t.what = GT_CLONE;
	t.url = git_url (u);
	t.dir = free_dir (git_name (t.url));
	make_dirs (HOMEDIR);
	if (!work (t, "Copie du dépôt...")) { remove_tree (t.dir); return; }
	Str own = novel_in (t.dir);
	if (!own.empty ()) { open_novel (own); return; }		// (un roman que Manuscrit y avait envoye)
	std::vector<Str> v;
	list_folder (t.dir, v);
	if (!start_import (v, t.dir, t.dir)) remove_tree (t.dir);
}
// ---- le roman vient des fichiers d'un depot : publier leur rend ce qui a change (origin.h) ----------------------------------------------------
static Str today ()
{
	time_t now = time (0);
	struct tm *l = localtime (&now);
	return fmt (TR ("Écriture du %02d/%02d/%d"), l->tm_mday, l->tm_mon + 1, l->tm_year + 1900);
}
static Str said (const Taken &t)
{
	Str o;
	auto add = [&] (int n, const char *w) { if (n) o += (o.empty () ? "" : "\n") + fmt (TR (w), n); };
	add (t.changed, "Scènes changées par le dépôt : %d.");
	add (t.added, "Scènes ajoutées par le dépôt : %d.");
	add (t.removed, "Scènes retirées par le dépôt : %d.");
	add (t.both, "Passages changés des deux côtés : %d. Votre version reste, celle du dépôt est en remarque dans la scène.");
	return o;
}
static bool take (GitTask &t, const Str &root, Taken &sum, bool &moved)	// ce que le depot a de neuf -> le roman
{
	Import before, after;
	if (!read_origin (root, g.novel, before)) return false;
	t.what = GT_GET;
	t.files.clear ();
	if (!work (t, "Récupération des changements...")) return false;
	if (!s_git.changed) return true;
	moved = true;
	if (t.own) { Str at = g.store.dir; int scene = g.scene; size_t caret = g.page.md_at (g.page.caret); if (!open_novel (at, scene, caret)) return false; }
	if (!read_origin (root, g.novel, after)) return false;
	mark ();
	Taken k = take_files (g.novel, before, after, TR ("Dans le dépôt :"));
	sum.changed += k.changed; sum.added += k.added; sum.removed += k.removed; sum.both += k.both;
	if (k.changed + k.added + k.removed + k.both) { refresh (); return save_now (); }
	return true;
}
static bool publish_dialog (const Str &root)				// faux : ce depot n'a pas les fichiers du roman
{
	Import im;
	if (!save_now ()) return true;
	if (!read_origin (root, g.novel, im)) return false;
	bool linked = false;
	for (int id : scene_ids (g.novel)) linked = linked || !scene_at (g.novel, id)->source.empty ();
	if (!linked)							// importe par une version d'avant
	{
		Novel n = g.novel;
		if (!link_sources (n, im)) return false;
		mark ();
		g.novel = n;
		refresh ();
		if (!save_now () || !read_origin (root, g.novel, im)) return true;
	}
	Novel n = g.novel;
	int loose = 0;
	std::vector<FileChange> v = to_files (n, im, &loose);
	const bool tracked = git_tracks (root, "manuscript/novel.md");
	const int W = 600, H = 452;
	long d = ui_dialog_begin (W, H, (long) TR ("Publier sur git"));
	Str was = git_remote (g.store.dir);
	ui_label (20, 50, 90, 20, (long) TR ("Adresse"), 0);
	long a = ui_textbox (110, 44, W - 130, 30, 0);
	ui_w_set_text (a, (long) was.c_str ());
	ui_label (20, 88, 90, 20, (long) TR ("Message"), 0);
	long b = ui_textbox (110, 82, W - 130, 30, 0);
	ui_w_set_text (b, (long) today ().c_str ());
	Str head = v.empty () ? Str (TR ("Vos fichiers du dépôt disent déjà la même chose que le roman.")) : fmt (TR (v.size () > 1 ? "%d fichiers du dépôt vont changer. Le reste de leur texte ne bouge pas." : "%d fichier du dépôt va changer. Le reste de son texte ne bouge pas."), (int) v.size ());
	ui_label (20, 122, W - 40, 20, (long) head.c_str (), 0);
	long l = ui_list (20, 146, W - 40, 150, UL_HEADER | UL_NOSORT);
	ui_list_column (l, (long) TR ("Fichier"), W - 40 - 170, 0);
	ui_list_column (l, (long) TR ("Changements"), 140, 0);
	for (const FileChange &c : v) ui_list_add (l, (long) (c.path + "\t" + (c.fresh ? Str (TR ("Nouveau")) : fmt (TR (c.paras > 1 ? "%d passages" : "%d passage"), c.paras))).c_str (), 0);
	long k = ui_checkbox (20, 306, W - 40, 24, (long) TR ("Envoyer aussi les résumés, remarques et fiches (dossier « manuscript »)"), tracked);
	ui_w_enable (k, !tracked);
	Str note = TR ("Ce que d'autres ont changé dans le dépôt est pris d'abord dans le roman.");
	if (loose) note += " " + fmt (TR ("Scènes sans fichier dans le dépôt : %d ; elles restent dans Manuscrit."), loose);
	ui_text_wrap ((long) note.c_str (), 20, 342, W - 40, jet (TJ_TEXT2), F_UI (), 13, 0);
	long e = ui_dialog_button (d, 0, (long) TR ("Publier"), 1, UB_DEFAULT, W - 14);
	e = ui_dialog_button (d, 1, (long) TR ("Récupérer"), 2, 0, e);
	ui_dialog_button (d, 2, (long) TR ("Annuler"), 0, 0, e);
	ui_dialog_cancel (d, 0);
	s_box[0] = a; s_box[1] = b;
	ui_w_focus (b);
	long r = ui_dialog_run (d, (long) enter, 0);
	GitTask t;
	t.url = git_url ((const char *) ui_w_get_text (a));
	t.message = trim ((const char *) ui_w_get_text (b));
	t.own = tracked || ui_w_get_value (k);
	ui_dialog_end (d);
	if (r != 1 && r != 2) return true;
	if (t.url.empty ()) { ui_message ((long) TR ("Dépôt git"), (long) TR ("Il faut l'adresse du dépôt."), UM_OK); return true; }
	t.dir = g.store.dir;
	t.root = root;
	t.author = g.novel.author;
	Taken sum;
	bool moved = false, done = false;
	int files = 0;
	for (int turn = 0; turn < 4 && !done; turn++)			// (quelqu'un a pu publier entre les deux : on reprend)
	{
		if (!take (t, root, sum, moved)) return true;
		if (r == 2) break;
		Import now;
		if (!read_origin (root, g.novel, now)) return true;
		std::vector<FileChange> w = to_files (g.novel, now);
		touch ();						// (une scene neuve sait maintenant son fichier)
		if (!save_now ()) return true;
		t.what = GT_SEND;
		for (const FileChange &c : w) t.files.push_back ({ c.path, c.data });
		files = (int) w.size ();
		done = work (t, "Publication des chapitres...");
		if (!done && s_git.why != GW_AGAIN) return true;
		if (!done) continue;
		for (const FileChange &c : w) if (c.fresh) { g.hist.clear (); break; }	// (annuler oublierait le fichier neuf)
	}
	Str m = r == 2 ? (moved ? "" : TR ("Tout est déjà à jour.")) : !done ? TR ("Le dépôt change sans arrêt : réessayez dans un moment.") : files ? fmt (TR (files > 1 ? "C'est publié : %d fichiers." : "C'est publié : %d fichier."), files) : Str (TR (s_git.sent ? "C'est publié." : "Tout est déjà à jour."));
	Str s = said (sum);
	if (m.empty () && s.empty ()) m = TR ("Le dépôt a changé, mais pas le texte du roman.");
	ui_message ((long) TR ("Publier sur git"), (long) (m + (m.empty () || s.empty () ? "" : "\n\n") + s).c_str (), UM_OK);
	return true;
}
void git_dialog ()
{
	const Str root = origin_root (g.store.dir);
	if (!root.empty () && publish_dialog (root)) return;
	Str was = git_remote (g.store.dir);
	Str msg = today ();
	const int W = 560;
	long d = ui_dialog_begin (W, 262, (long) TR ("Publier sur git"));
	ui_label (20, 52, 90, 20, (long) TR ("Adresse"), 0);
	long a = ui_textbox (110, 46, W - 130, 30, 0);
	ui_textbox_hint (a, (long) "https://github.com/...");
	ui_w_set_text (a, (long) was.c_str ());
	ui_label (20, 92, 90, 20, (long) TR ("Message"), 0);
	long b = ui_textbox (110, 86, W - 130, 30, 0);
	ui_w_set_text (b, (long) msg.c_str ());
	const Str &dir = g.store.dir;
	bool inside = dir.size () > 11 && dir.compare (dir.size () - 11, 11, "/manuscript") == 0 && !was.empty ();
	ui_text_wrap ((long) TR (inside ? "Le roman va dans le dossier « manuscript » du dépôt, après avoir pris ce qui y a changé. Ses fichiers d'origine n'ont pas été reconnus : ils ne sont pas modifiés."
		: "Publier enregistre le roman dans le dépôt, après avoir pris ce qui y a changé. Créez d'abord un dépôt vide sur votre serveur, et collez son adresse."), 20, 130, W - 40, jet (TJ_TEXT2), F_UI (), 13, 0);
	long e = ui_dialog_button (d, 0, (long) TR ("Publier"), 1, UB_DEFAULT, W - 14);
	e = ui_dialog_button (d, 1, (long) TR ("Récupérer"), 2, 0, e);
	ui_dialog_button (d, 2, (long) TR ("Annuler"), 0, 0, e);
	ui_dialog_cancel (d, 0);
	s_box[0] = a; s_box[1] = b;
	ui_w_focus (was.empty () ? a : b);
	long r = ui_dialog_run (d, (long) enter, 0);
	GitTask t;
	t.url = git_url ((const char *) ui_w_get_text (a));
	t.message = trim ((const char *) ui_w_get_text (b));
	ui_dialog_end (d);
	if (r != 1 && r != 2) return;
	if (t.url.empty ()) { ui_message ((long) TR ("Dépôt git"), (long) TR ("Il faut l'adresse du dépôt."), UM_OK); return; }
	if (!save_now ()) return;					// (l'en-tete dit que le dossier refuse l'ecriture)
	t.what = r == 1 ? GT_SEND : GT_GET;
	t.dir = g.store.dir;
	t.author = g.novel.author;
	bool ok = work (t, r == 1 ? "Envoi du roman..." : "Récupération des changements...");
	bool changed = s_git.changed, sent = s_git.sent;
	if (changed) { Str at = g.store.dir; int scene = g.scene; size_t caret = g.page.md_at (g.page.caret); open_novel (at, scene, caret); }
	if (!ok) return;
	ui_message ((long) TR ("Dépôt git"), (long) TR (sent ? (changed ? "Le roman est envoyé, avec les changements pris dans le dépôt." : "Le roman est envoyé.") : changed ? "Les changements du dépôt sont dans le roman." : "Tout est déjà à jour."), UM_OK);
}
