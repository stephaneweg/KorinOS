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
		if (s_git.why == GW_CANCEL) return false;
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
void git_dialog ()
{
	Str was = git_remote (g.store.dir);
	time_t now = time (0);
	struct tm *l = localtime (&now);
	Str msg = fmt (TR ("Écriture du %02d/%02d/%d"), l->tm_mday, l->tm_mon + 1, l->tm_year + 1900);
	const int W = 560;
	long d = ui_dialog_begin (W, 262, (long) TR ("Dépôt git du roman"));
	ui_label (20, 52, 90, 20, (long) TR ("Adresse"), 0);
	long a = ui_textbox (110, 46, W - 130, 30, 0);
	ui_textbox_hint (a, (long) "https://github.com/...");
	ui_w_set_text (a, (long) was.c_str ());
	ui_label (20, 92, 90, 20, (long) TR ("Message"), 0);
	long b = ui_textbox (110, 86, W - 130, 30, 0);
	ui_w_set_text (b, (long) msg.c_str ());
	const Str &dir = g.store.dir;
	bool inside = dir.size () > 11 && dir.compare (dir.size () - 11, 11, "/manuscript") == 0 && !was.empty ();
	ui_text_wrap ((long) TR (inside ? "Envoyer enregistre le roman dans le dossier « manuscript » du dépôt, après avoir pris ce qui y a changé. Vos fichiers d'origine n'y sont pas modifiés."
		: "Envoyer enregistre le roman dans le dépôt, après avoir pris ce qui y a changé. Créez d'abord un dépôt vide sur votre serveur, et collez son adresse."), 20, 130, W - 40, jet (TJ_TEXT2), F_UI (), 13, 0);
	long e = ui_dialog_button (d, 0, (long) TR ("Envoyer"), 1, UB_DEFAULT, W - 14);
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
