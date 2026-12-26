//
// dialogs.cpp -- Mots de passe : la fiche, le générateur, les préférences, l'historique, le mot de passe de secours, la
// sauvegarde. Un dialogue laissé seul se ferme quand le délai du verrouillage passe.
//
#include "app.h"
#include <algorithm>
#include <cstring>
#include <ctime>
using namespace pw;

enum { D_IDLE = -9, W = 520 };
static long s_strength;					// la vue de la solidité du dialogue, et ce qu'elle montre
static double s_bits;

static std::string text (long w) { return (const char *) ui_w_get_text (w); }
void dialogTitle (const char *title) { ui_label (20, 14, 440, 24, (long) title, ULB_BOLD); }
static long idle_tick (long d) { if (idle ()) ui_dialog_close (d, D_IDLE); return 0; }
static void strength_paint (long, long w, long h)
{
	ui_fill (0, 0, w, h, jet (TJ_FACE));
	strengthBar (0, 4, (int) w, s_bits);
}
static long strength_view (int x, int y, int w)
{
	s_strength = ui_view (x, y, w, 32, 0);
	ui_view_on (s_strength, (long) strength_paint, 0, 0, 0);
	return s_strength;
}
static void show_strength (double bits) { s_bits = bits; ui_view_dirty (s_strength); ui_view_flush (); }

// ---- un mot de passe demandé, ou choisi en deux fois ------------------------------------------------------------------------------------

static long s_p1, s_p2, s_note;
static long ask_event (long d, long w, long code)
{
	touch ();
	if (w == s_p1 && code == UN_ACTIVATE && s_p2) ui_w_focus (s_p2);	// (Entrée dans un champ)
	else if ((w == s_p1 || w == s_p2) && code == UN_ACTIVATE) ui_dialog_close (d, 1);
	if (w == s_p1 && code == UN_CHANGE && s_p2) show_strength (strengthBits (text (s_p1)));
	return 0;
}
bool askPassword (const char *title, const std::string &what, std::string &out, bool twice)
{
	for (const char *error = "";;)
	{
		int h = twice ? 330 : 230, y = 48;
		long d = ui_dialog_begin (460, h, (long) title);
		dialogTitle (title);
		ui_label (20, y, 420, twice ? 78 : 66, (long) what.c_str (), ULB_WRAP | ULB_DIM);
		y += twice ? 84 : 72;
		s_p1 = ui_textbox (20, y, 420, 32, UTF_PASSWORD);
		s_p2 = 0;
		if (twice)
		{
			ui_textbox_hint (s_p1, (long) TR ("Le mot de passe"));
			s_p2 = ui_textbox (20, y + 40, 420, 32, UTF_PASSWORD);
			ui_textbox_hint (s_p2, (long) TR ("Le même, une seconde fois"));
			strength_view (20, y + 78, 420);
			s_bits = 0;
			y += 74;
		}
		s_note = ui_label (20, y + 38, 420, 20, (long) error, 0);
		long x = ui_dialog_button (d, 0, (long) TR ("Continuer"), 1, UB_DEFAULT, 460 - 14);
		ui_dialog_button (d, 1, (long) TR ("Annuler"), 0, 0, x);
		ui_dialog_cancel (d, 0);
		ui_dialog_timer (d, (long) idle_tick, 1000);
		ui_w_focus (s_p1);
		long r = ui_dialog_run (d, (long) ask_event, 0);
		std::string a = text (s_p1), b = s_p2 ? text (s_p2) : a;
		ui_w_set_text (s_p1, (long) "");
		if (s_p2) ui_w_set_text (s_p2, (long) "");
		ui_dialog_end (d);
		if (r != 1) { wipe (a); wipe (b); return false; }
		if (a.empty ()) { error = TR ("Le mot de passe est vide."); continue; }
		bool same = a == b;
		wipe (b);
		if (!same) { wipe (a); error = TR ("Les deux mots de passe sont différents."); continue; }
		if (twice && a.size () < 8) { wipe (a); error = TR ("Trop court : 8 caractères au moins."); continue; }
		out = a;
		wipe (a);
		return true;
	}
}

// ---- le générateur ----------------------------------------------------------------------------------------------------------------------------

static long s_mode, s_len, s_kind[5], s_words, s_out, s_again, s_copy, s_l1, s_l2;
static const char *const KINDS[] = { "Minuscules (a-z)", "Majuscules (A-Z)", "Chiffres (0-9)", "Signes (!#$%…)", "Sans caractères qui se ressemblent (l I 1 O 0)" };

static void generate_now ()
{
	Prefs &p = g_vault.prefs;
	p.genPhrase = ui_w_get_value (s_mode) == 1;
	p.genLength = (int) ui_w_get_value (s_len);
	p.genWords = (int) ui_w_get_value (s_words);
	p.genKinds = 0;
	for (int i = 0; i < 5; i++) if (ui_w_get_value (s_kind[i])) p.genKinds |= 1 << i;
	std::string o = p.genPhrase ? phrase (p.genWords, !strcmp ((const char *) ui_lang (), "fr")) : generate (p.genLength, p.genKinds);
	ui_w_set_text (s_out, (long) o.c_str ());
	show_strength (p.genPhrase ? phraseBits (p.genWords) : generatedBits (p.genLength, p.genKinds));
	wipe (o);
}
static void generator_mode ()
{
	bool ph = ui_w_get_value (s_mode) == 1;
	for (long w : { s_len, s_l1, s_kind[0], s_kind[1], s_kind[2], s_kind[3], s_kind[4] }) ui_w_show (w, !ph);
	for (long w : { s_words, s_l2 }) ui_w_show (w, ph);
	ui_fill (4, 186, W - 8, 160, jet (TJ_FACE));	// (ce que l'autre mode avait dessiné)
	ui_w_draw (0);
	ui_update_all ();
}
static long generator_event (long, long w, long code)
{
	touch ();
	if (w == s_mode && code == UN_CHANGE) { generator_mode (); generate_now (); }
	else if (w == s_copy && code == UN_ACTIVATE) { std::string o = text (s_out); secretCopy (o, TR ("Mot de passe")); wipe (o); }
	else if (w == s_again && code == UN_ACTIVATE) generate_now ();
	else if (w != s_out && code == UN_CHANGE)
	{
		bool one = false;
		for (int i = 0; i < 4; i++) one = one || ui_w_get_value (s_kind[i]);
		if (!one) ui_w_set_value (s_kind[0], 1);
		generate_now ();
	}
	return 0;
}
bool generatorDialog (std::string *use)
{
	Prefs &p = g_vault.prefs, before = p;
	long d = ui_dialog_begin (W, 410, (long) TR ("Générateur"));
	dialogTitle (TR ("Générateur de mots de passe"));
	s_out = ui_textbox (20, 50, W - 40, 34, UTF_MONO | UTF_READONLY);
	strength_view (20, 90, W - 40);
	s_mode = ui_segmented (20, 140, 260, 0, (long) TR ("Caractères|Phrase de mots"));
	ui_w_set_value (s_mode, p.genPhrase);
	s_l1 = ui_label (20, 196, 200, 22, (long) TR ("Longueur"), 0);
	s_len = ui_numeric (230, 190, 120, 30, 6, 64, p.genLength);
	for (int i = 0; i < 5; i++)
	{
		int y = i < 4 ? 230 + i / 2 * 32 : 294;
		s_kind[i] = ui_checkbox (i < 4 ? 20 + i % 2 * 240 : 20, y, i < 4 ? 230 : W - 40, 26, (long) TR (KINDS[i]), p.genKinds >> i & 1);
	}
	s_l2 = ui_label (20, 196, 200, 22, (long) TR ("Nombre de mots"), 0);
	s_words = ui_numeric (230, 190, 120, 30, 3, 10, p.genWords);
	s_again = ui_pushbutton (W - 20 - 150, 138, 150, 32, (long) TR ("Un autre"), 0);
	s_copy = ui_pushbutton (20, 410 - 44, 110, 32, (long) TR ("Copier"), 0);
	long x = W - 14;
	if (use) x = ui_dialog_button (d, 0, (long) TR ("Utiliser"), 1, UB_DEFAULT, x);
	ui_dialog_button (d, 1, (long) (use ? TR ("Annuler") : TR ("Fermer")), 0, use ? 0 : UB_DEFAULT, x);
	ui_dialog_cancel (d, 0);
	ui_dialog_timer (d, (long) idle_tick, 1000);
	generator_mode ();
	generate_now ();
	long r = ui_dialog_run (d, (long) generator_event, 0);
	if (r == 1 && use) *use = text (s_out);
	ui_w_set_text (s_out, (long) "");
	ui_dialog_end (d);
	if (memcmp (&before, &p, sizeof p)) saveVault ();	// (les réglages du générateur sont retenus)
	return r == 1;
}

// ---- une fiche ----------------------------------------------------------------------------------------------------------------------------------

static long s_title, s_cat, s_user, s_pass, s_url, s_notes, s_eye, s_gen;
static bool s_seen;
static void rate () { std::string p = text (s_pass); show_strength (strengthBits (p)); wipe (p); }
static long entry_event (long d, long w, long code)
{
	touch ();
	if (w == s_eye && code == UN_ACTIVATE)
	{
		s_seen = !s_seen;
		ui_w_style (s_pass, s_seen ? UTF_MONO : UTF_PASSWORD);
		ui_w_set_text (s_eye, (long) (s_seen ? TR ("Cacher") : TR ("Voir")));
		ui_w_draw (s_pass);
	}
	if (w == s_gen && code == UN_ACTIVATE)
	{
		std::string p;
		if (generatorDialog (&p)) { ui_w_set_text (s_pass, (long) p.c_str ()); rate (); ui_w_draw (s_pass); }
		wipe (p);
		if (idle ()) ui_dialog_close (d, D_IDLE);
	}
	if (w == s_pass && code == UN_CHANGE) rate ();
	if ((w == s_title || w == s_user || w == s_pass || w == s_url) && code == UN_ACTIVATE) ui_dialog_close (d, 1);
	return 0;
}
bool editEntry (Entry &e, bool isNew)
{
	std::string cats;
	for (auto &c : g_vault.categories ()) { std::string t = c; for (char &x : t) if (x == '|') x = '/'; cats += (cats.empty () ? "" : "|") + t; }
	const int H = 500, X = 150, FW = W - X - 20;
	long d = ui_dialog_begin (W, H, (long) (isNew ? TR ("Nouvelle fiche") : TR ("Modifier la fiche")));
	dialogTitle (isNew ? TR ("Nouvelle fiche") : TR ("Modifier la fiche"));
	int y = 52;
	auto label = [&] (const char *t) { ui_label (20, y + 7, X - 28, 22, (long) t, ULB_DIM); };
	label (TR ("Titre"));
	s_title = ui_textbox (X, y, FW, 32, 0); y += 42;
	label (TR ("Identifiant"));
	s_user = ui_textbox (X, y, FW, 32, 0); y += 42;
	label (TR ("Mot de passe"));
	s_seen = isNew && e.pass.empty ();
	s_pass = ui_textbox (X, y, FW - 182, 32, s_seen ? UTF_MONO : UTF_PASSWORD);
	s_eye = ui_pushbutton (X + FW - 174, y, 74, 32, (long) (s_seen ? TR ("Cacher") : TR ("Voir")), 0);
	s_gen = ui_pushbutton (X + FW - 94, y, 94, 32, (long) TR ("Générer…"), 0); y += 36;
	strength_view (X, y, FW); y += 42;
	label (TR ("Site ou adresse"));
	s_url = ui_textbox (X, y, FW, 32, 0); y += 42;
	label (TR ("Catégorie"));
	s_cat = ui_combobox (X, y, FW, 32, (long) cats.c_str ()); y += 42;
	label (TR ("Notes"));
	s_notes = ui_textarea (X, y, FW, H - y - 64, UTA_VSCROLL | UTA_FORMTAB);
	ui_w_set_text (s_title, (long) e.title.c_str ());
	ui_w_set_text (s_user, (long) e.user.c_str ());
	ui_w_set_text (s_pass, (long) e.pass.c_str ());
	ui_w_set_text (s_url, (long) e.url.c_str ());
	ui_w_set_text (s_cat, (long) e.cat.c_str ());
	ui_w_set_text (s_notes, (long) e.notes.c_str ());
	s_bits = strengthBits (e.pass);
	long x = ui_dialog_button (d, 0, (long) TR ("Enregistrer"), 1, UB_DEFAULT, W - 14);
	ui_dialog_button (d, 1, (long) TR ("Annuler"), 0, 0, x);
	ui_dialog_cancel (d, 0);
	ui_dialog_timer (d, (long) idle_tick, 1000);
	ui_w_focus (s_title);
	long r = ui_dialog_run (d, (long) entry_event, 0);
	Entry n = e;
	n.title = text (s_title); n.user = text (s_user); n.pass = text (s_pass); n.url = text (s_url); n.cat = text (s_cat); n.notes = text (s_notes);
	ui_w_set_text (s_pass, (long) "");
	ui_dialog_end (d);
	bool changed = n.title != e.title || n.user != e.user || n.pass != e.pass || n.url != e.url || n.cat != e.cat || n.notes != e.notes;
	if (r != 1 && !(r == D_IDLE && changed)) return false;	// (laissé seul : ce qui a été tapé est gardé, l'historique a l'ancien)
	if (!changed && !isNew) return false;
	if (n.title.empty ()) n.title = !n.url.empty () ? n.url : !n.user.empty () ? n.user : TR ("Sans titre");
	e = n;
	return true;
}

// ---- l'historique ---------------------------------------------------------------------------------------------------------------------------------

static const Entry *s_entry;
static long s_hist, s_hshow, s_hcopy;
static bool s_plain;
static void history_fill ()
{
	long at = ui_w_get_value (s_hist);
	ui_list_clear (s_hist);
	for (auto &o : s_entry->old)
	{
		time_t t = (time_t) o.at;
		struct tm m;
		localtime_r (&t, &m);
		std::string line = fmt ("%02d/%02d/%04d %02d:%02d\t", m.tm_mday, m.tm_mon + 1, m.tm_year + 1900, m.tm_hour, m.tm_min) + (s_plain ? o.pass : "••••••••••");
		ui_list_add (s_hist, (long) line.c_str (), 0);
		wipe (line);
	}
	ui_w_set_value (s_hist, std::max (0L, at));
	ui_w_draw (s_hist);
}
static long history_event (long, long w, long code)
{
	touch ();
	long at = ui_w_get_value (s_hist);
	if (w == s_hshow && code == UN_CHANGE) { s_plain = ui_w_get_value (s_hshow); history_fill (); }
	if (w == s_hcopy && code == UN_ACTIVATE && at >= 0 && at < (long) s_entry->old.size ()) secretCopy (s_entry->old[(size_t) at].pass, TR ("Ancien mot de passe"));
	return 0;
}
void historyDialog (const Entry &e)
{
	s_entry = &e;
	s_plain = false;
	long d = ui_dialog_begin (W, 340, (long) TR ("Anciens mots de passe"));
	dialogTitle (TR ("Anciens mots de passe"));
	s_hist = ui_list (20, 50, W - 40, 200, UL_HEADER | UL_STRIPES | UL_NOSORT);
	ui_list_column (s_hist, (long) TR ("Remplacé le"), 170, 0);
	ui_list_column (s_hist, (long) TR ("Mot de passe"), 280, 0);
	s_hshow = ui_checkbox (20, 258, 260, 26, (long) TR ("Montrer les mots de passe"), 0);
	s_hcopy = ui_pushbutton (20, 340 - 44, 110, 32, (long) TR ("Copier"), 0);
	history_fill ();
	ui_dialog_button (d, 0, (long) TR ("Fermer"), 0, UB_DEFAULT, W - 14);
	ui_dialog_cancel (d, 0);
	ui_dialog_timer (d, (long) idle_tick, 1000);
	ui_dialog_run (d, (long) history_event, 0);
	ui_list_clear (s_hist);
	ui_dialog_end (d);
}

// ---- le secours, la sauvegarde -------------------------------------------------------------------------------------------------------------------------

bool chooseRescue ()
{
	std::string p;
	bool ok = false;
	if (g_vault.hasPassword () && ui_message ((long) TR ("Mot de passe de secours"),
		(long) TR ("Il y en a déjà un. Le remplacer par un autre ? (« Non » : il reste comme il est.)"), UM_YESNO) != 1) return false;
	if (!askPassword (TR ("Mot de passe de secours"), TR ("Il rouvre vos fiches si le coffre de Korin est vidé, par exemple quand le mot de passe de la session est remis à zéro. Notez-le sur papier, en lieu sûr : personne ne peut le retrouver."), p, true)) return false;
	runSlow (TR ("Calcul de la clé…"), [&] { ok = g_vault.setPassword (p); });
	wipe (p);
	if (ok) { saveVault (); say (TR ("Mot de passe de secours enregistré.")); }
	return ok;
}
void backupDialog ()
{
	std::string p;
	if (!askPassword (TR ("Sauvegarder"), TR ("La sauvegarde est un fichier chiffré par le mot de passe que vous choisissez ici : il faudra le redonner pour la restaurer, sur cette machine ou une autre."), p, true)) return;
	char f[1024] = "", name[64];
	time_t t = time (nullptr);
	struct tm m;
	localtime_r (&t, &m);
	snprintf (name, sizeof name, "passwords-%04d-%02d-%02d.kpw", m.tm_year + 1900, m.tm_mon + 1, m.tm_mday);
	ui_file_filter ((long) TR ("Sauvegardes de mots de passe|*.kpw"));
	if (ui_file_save ((long) "HOME:/", (long) name, (long) f, sizeof f) == 1)
	{
		bool ok = false;
		size_t n = 0;
		runSlow (TR ("Sauvegarde…"), [&] {
			ok = std::string (f) != vaultPath () && g_vault.backup (f, p);
			Vault back;			// (relue aussitôt : une sauvegarde qui ne s'ouvre pas n'en est pas une)
			ok = ok && back.open (f, 0, &p) == OK && back.items.size () == g_vault.items.size ();
			n = back.items.size ();
		});
		if (ok) say (fmt (TR ("Sauvegarde faite et vérifiée : %d fiches."), (int) n));
		else ui_message ((long) TR ("Sauvegarder"), (long) TR ("La sauvegarde n'a pas pu être écrite."), UM_OK);
	}
	wipe (p);
}
bool restoreDialog (const std::string &file)
{
	char f[1024];
	snprintf (f, sizeof f, "%s", file.c_str ());
	if (!*f)
	{
		ui_file_filter ((long) TR ("Sauvegardes de mots de passe|*.kpw"));
		if (ui_file_open ((long) "HOME:/", (long) f, sizeof f) != 1) return false;
	}
	for (std::string note = TR ("Le mot de passe de cette sauvegarde. Ses fiches s'ajoutent aux vôtres ; pour une fiche des deux côtés, la plus récente gagne.");;)
	{
		std::string p;
		if (!askPassword (TR ("Restaurer une sauvegarde"), note, p, false)) return false;
		Vault from;
		Result r = FAILED;
		runSlow (TR ("Ouverture…"), [&] { r = from.open (f, 0, &p); });
		wipe (p);
		if (r == BAD_KEY) { note = TR ("Ce n'est pas le mot de passe de cette sauvegarde."); continue; }
		if (r != OK) { ui_message ((long) TR ("Restaurer une sauvegarde"), (long) TR ("Ce fichier n'est pas une sauvegarde de mots de passe, ou il est abîmé."), UM_OK); return false; }
		int added, updated;
		g_vault.merge (from, added, updated);
		saveVault ();
		say (fmt (TR ("Restauré : %d fiches ajoutées, %d mises à jour."), added, updated));
		return true;
	}
}

// ---- les préférences ---------------------------------------------------------------------------------------------------------------------------------------

static const int LOCKS[] = { 1, 2, 5, 10, 15, 30, 0 }, CLIPS[] = { 10, 20, 30, 60, 120 };
static long s_rescue;
static bool s_wantRescue;
static long prefs_event (long d, long w, long code)
{
	touch ();
	if (w == s_rescue && code == UN_ACTIVATE) { s_wantRescue = true; ui_dialog_close (d, 1); }
	return 0;
}
bool preferencesDialog ()
{
	Prefs &p = g_vault.prefs;
	long d = ui_dialog_begin (W, 290, (long) TR ("Préférences"));
	dialogTitle (TR ("Préférences"));
	ui_label (20, 60, 300, 22, (long) TR ("Verrouiller sans activité après"), 0);
	long lock = ui_dropdown (W - 20 - 160, 54, 160, 32, (long) TR ("1 minute|2 minutes|5 minutes|10 minutes|15 minutes|30 minutes|Jamais"));
	ui_label (20, 102, 300, 22, (long) TR ("Effacer un mot de passe copié après"), 0);
	long clip = ui_dropdown (W - 20 - 160, 96, 160, 32, (long) TR ("10 secondes|20 secondes|30 secondes|1 minute|2 minutes"));
	for (int i = 0; i < 7; i++) if (LOCKS[i] == p.lockMinutes) ui_w_set_value (lock, i);
	for (int i = 0; i < 5; i++) if (CLIPS[i] == p.clipSeconds) ui_w_set_value (clip, i);
	ui_label (20, 152, 300, 22, (long) TR ("Mot de passe de secours"), 0);
	s_rescue = ui_pushbutton (W - 20 - 160, 146, 160, 32, (long) (g_vault.hasPassword () ? TR ("Changer…") : TR ("Choisir…")), 0);
	ui_label (20, 184, W - 40, 44, (long) (g_vault.hasPassword () ? TR ("Il y en a un : il rouvre vos fiches si le coffre de Korin est vidé.")
		: TR ("Aucun : si le coffre de Korin est vidé, vos fiches ne pourront plus être ouvertes.")), ULB_DIM | ULB_WRAP);
	long x = ui_dialog_button (d, 0, (long) TR ("Enregistrer"), 1, UB_DEFAULT, W - 14);
	ui_dialog_button (d, 1, (long) TR ("Annuler"), 0, 0, x);
	ui_dialog_cancel (d, 0);
	ui_dialog_timer (d, (long) idle_tick, 1000);
	s_wantRescue = false;
	long r = ui_dialog_run (d, (long) prefs_event, 0);
	if (r == 1)
	{
		p.lockMinutes = LOCKS[std::min (6L, std::max (0L, ui_w_get_value (lock)))];
		p.clipSeconds = CLIPS[std::min (4L, std::max (0L, ui_w_get_value (clip)))];
	}
	ui_dialog_end (d);
	if (r != 1) return false;
	saveVault ();
	if (s_wantRescue) chooseRescue ();
	return true;
}
