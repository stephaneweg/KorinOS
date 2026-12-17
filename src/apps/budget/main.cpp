//
// budget/main.cpp -- Budget mensuel, le port de l'app Windows de l'utilisateur (C:\Projects\gestion\BudgetApp, C#
// WinForms) en C++ sur UIKit. Memes donnees (HOME:/budget/budget.json, le meme JSON que sous Windows), memes
// calculs (model.h), memes commandes ; l'ecran de 800 x 600 range le tout en trois onglets :
//
//   [Mois v] [+ Nouveau mois]  du [23/10/2026] au [23/11/2026]  [Modele...]
//   [ Reste a payer ][ Reste disponible ][ Par jour ][ Ecart vs prevision ]     les quatre indicateurs
//   ( Charges | Depenses courantes | Soldes et resume )                        Ctrl+1, Ctrl+2, Ctrl+3
//   1 : la grille des charges et ses totaux
//   2 : la grille des depenses courantes, les totaux par categorie, la moyenne par jour
//   3 : le suivi (soldes, jours couverts, Budget initial / Prevision / Reel)
//
// Tout s'enregistre seul (0,7 s apres la derniere modification, et a la fermeture) ; une copie par jour dans
// HOME:/budget/sauvegardes (les 60 dernieres).
//
#include <armpi/syscall.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include <algorithm>
#include "model.h"
#include "grid.h"
#define TR(s)	((const char *) ui_tr ((long) (s)))

static const char *const DIR_ = "HOME:/budget";
static const char *const FILE_ = "HOME:/budget/budget.json";
static const char *const BACKUPS = "HOME:/budget/sauvegardes";
static const char *const CONF_FILE = "HOME:/budget/budget.ini";
enum { SAVE_DELAY = 700, MIN_W = 640, MIN_H = 440 };

static inline long sys_call (long n, long a = 0)
{
	return armpi_syscall (n, a, 0, 0, 0, 0, 0);	// (Pi : svc 0 ; PC : syscall)
}
static unsigned ticks_ms () { return (unsigned) sys_call (0x19); }
static long local_seconds () { return sys_call (0x1B, 2); }			// SYS_CLOCK_GET : secondes locales

// ---- l'etat ------------------------------------------------------------------------------------------------
static BudgetData g_d;
static int g_cur = -1;				// le mois montre (index dans g_d.months), -1 : aucun
static int g_today;
static bool g_dirty;
static unsigned g_lastChange;
static int g_tab;				// 0 : charges, 1 : depenses courantes, 2 : soldes et resume
static std::vector<int> g_order;		// les mois du menu deroulant, par debut
static Month *cur () { return g_cur >= 0 && g_cur < (int) g_d.months.size () ? &g_d.months[(size_t) g_cur] : 0; }

static long g_ddMonth, g_bNew, g_lFrom, g_tStart, g_lTo, g_tEnd, g_bTpl, g_vHero, g_seg, g_lEmpty, g_lStatus, g_bCats;
static long g_lLinesTot, g_lBank, g_tBank, g_lMeal, g_tMeal, g_lCovered, g_nCovered, g_lToday, g_vSum;
static long g_lSpendTot, g_tSpendTot, g_lSpendAvg, g_tSpendAvg, g_lSpendNote, g_lReserves;	// sous les depenses : total general, moyenne
static int g_ww, g_wh;
static bool g_ddWide = true;		// le menu deroulant des mois montre aussi la periode

static void refresh ();
static void schedule_save ();
static void status (const char *s) { ui_w_set_text (g_lStatus, (long) s); }

// ---- les reglages : largeurs des colonnes ------------------------------------------------------------------
static std::vector<int> g_wLines, g_wSpend, g_wTpl;
static void conf_load ()
{
	FILE *f = fopen (CONF_FILE, "r");
	if (!f) return;
	char l[512];
	while (fgets (l, sizeof l, f))
	{
		std::vector<int> *v = !strncmp (l, "lines=", 6) ? &g_wLines : !strncmp (l, "spend=", 6) ? &g_wSpend : !strncmp (l, "model3=", 7) ? &g_wTpl : 0;
		if (!v) continue;
		v->clear ();
		for (char *p = strchr (l, '=') + 1; *p; ) { char *e; long n = strtol (p, &e, 10); if (e == p) break; v->push_back ((int) n); p = e; while (*p == ' ' || *p == ',') p++; }
	}
	fclose (f);
}
static void conf_save ()
{
	mkdir (DIR_, 0755);
	FILE *f = fopen (CONF_FILE, "w");
	if (!f) return;
	fprintf (f, "# Budget mensuel : largeurs des colonnes\n");
	const char *names[3] = { "lines", "spend", "model3" };	// model3 : avec Reserve, Tous les, Echeance
	std::vector<int> *vs[3] = { &g_wLines, &g_wSpend, &g_wTpl };
	for (int i = 0; i < 3; i++) { fprintf (f, "%s=", names[i]); for (size_t k = 0; k < vs[i]->size (); k++) fprintf (f, "%s%d", k ? "," : "", (*vs[i])[k]); fprintf (f, "\n"); }
	fclose (f);
}
static void apply_widths (Grid &g, const std::vector<int> &w) { for (size_t i = 0; i < g.cols.size () && i < w.size (); i++) if (w[i] >= 30 && w[i] <= 600) g.cols[i].w = w[i]; }
static void keep_widths (const Grid &g, std::vector<int> &w) { w.clear (); for (auto &c : g.cols) w.push_back (c.w); conf_save (); }

// ---- l'enregistrement (Storage.cs) -----------------------------------------------------------------------------
static bool line_empty (const Line &l) { return l.label.empty () && !has (l.income) && !has (l.expense) && !has (l.paid) && !l.done; }
static bool copy_file (const char *from, const char *to)
{
	int a = open (from, O_RDONLY);
	if (a < 0) return false;
	int b = open (to, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (b < 0) { close (a); return false; }
	static char buf[16384]; ssize_t n; bool ok = true;
	while ((n = read (a, buf, sizeof buf)) > 0) if (write (b, buf, (size_t) n) != n) { ok = false; break; }
	close (a); close (b);
	return ok;
}
static bool save_now ()
{
	g_dirty = false;
	BudgetData d = g_d;				// les lignes vides ne sont pas gardees (comme ReadLines)
	for (Month &m : d.months)
	{
		m.lines.erase (std::remove_if (m.lines.begin (), m.lines.end (), line_empty), m.lines.end ());
		m.spendings.erase (std::remove_if (m.spendings.begin (), m.spendings.end (), [] (const Spending &s) { return s.label.empty () && s.amounts.empty (); }), m.spendings.end ());
	}
	d.tpl.lines.erase (std::remove_if (d.tpl.lines.begin (), d.tpl.lines.end (), line_empty), d.tpl.lines.end ());
	mkdir (DIR_, 0755);
	struct stat st;
	if (stat (FILE_, &st) == 0)
	{
		// une copie de sauvegarde par jour, on garde les 60 dernieres
		mkdir (BACKUPS, 0755);
		int y, mo, dd; ymd_of (g_today, &y, &mo, &dd);
		char b[160]; snprintf (b, sizeof b, "%s/budget-%04d-%02d-%02d.json", BACKUPS, y, mo, dd);
		if (stat (b, &st) != 0) copy_file (FILE_, b);
		std::vector<std::string> olds;
		if (DIR *dir = opendir (BACKUPS))
		{
			while (struct dirent *e = readdir (dir))
			{
				size_t n = strlen (e->d_name);
				if (!strncasecmp (e->d_name, "budget-", 7) && n > 5 && !strcasecmp (e->d_name + n - 5, ".json")) olds.push_back (e->d_name);
			}
			closedir (dir);
		}
		std::sort (olds.begin (), olds.end (), [] (const std::string &a, const std::string &b) { return strcasecmp (a.c_str (), b.c_str ()) > 0; });
		for (size_t i = 60; i < olds.size (); i++) { std::string p = std::string (BACKUPS) + "/" + olds[i]; unlink (p.c_str ()); }
	}
	std::string j = budget_json (d);
	std::string tmp = std::string (FILE_) + ".tmp";
	int f = open (tmp.c_str (), O_WRONLY | O_CREAT | O_TRUNC, 0644);
	bool ok = f >= 0 && write (f, j.data (), j.size ()) == (ssize_t) j.size ();
	if (f >= 0) close (f);
	if (ok) ok = rename (tmp.c_str (), FILE_) == 0;
	char msg[200];
	if (ok)
	{
		long s = local_seconds () % 86400;
		snprintf (msg, sizeof msg, TR ("Enregistr\xC3\xA9 \xC3\xA0 %02ld:%02ld:%02ld \xE2\x80\x94 %s"), s / 3600, s / 60 % 60, s % 60, FILE_);
	}
	else snprintf (msg, sizeof msg, TR ("Erreur d'enregistrement : carte pleine ou prot\xC3\xA9g\xC3\xA9" "e (%s)"), FILE_);
	status (msg);
	return ok;
}
static void schedule_save () { g_dirty = true; g_lastChange = ticks_ms (); status (TR ("Modifications en cours\xE2\x80\xA6")); }

// ---- la grille des charges ---------------------------------------------------------------------------------
enum { LC_DONE, LC_DAY, LC_LABEL, LC_INCOME, LC_EXPENSE, LC_PAID, LC_REMAINING, LC_MEAL, LC_RESERVE };
static std::string money_cell (Money v) { return has (v) ? num2 (v) : ""; }
static void lines_changed () { refresh (); schedule_save (); }
static void add_payment ();
static void draw_reserve ();
static void set_done (bool done);
static void insert_line ();
static void delete_line ();
static void sort_spendings ();
static void insert_spending ();
static void delete_spending ();
// un menu au point (fenetre) : libelles separes par des 0, traduits ; -> rang choisi, -1 : aucun
static int popup (Grid *g, int wx, int wy, const char *labels)
{
	(void) g;
	static char t[1024];
	int k = 0, w = 0;
	for (const char *p = labels; *p; p += strlen (p) + 1)
	{
		const char *s = TR (p);
		int n = (int) strlen (s);
		if (k + n + 2 > (int) sizeof t) break;
		memcpy (t + k, s, (size_t) n + 1);
		k += n + 1;
		int tw = text_w (s) + 48; if (tw > w) w = tw;
	}
	t[k] = 0;
	return (int) ui_popup_local (wx, wy, (long) t, w < 200 ? 200 : w);
}
// une saisie d'une ligne sous un texte de plusieurs lignes (l'InputBox de l'app Windows) -> true : OK
static long g_askField;
static long ask_fn (long dlg, long w, long code) { if (w == g_askField && code == UN_ACTIVATE) ui_dialog_close (dlg, 1); return 0; }
static bool ask (const char *title, const char *text, char *buf, int cap)
{
	const int W = 470, c = ctl_h ();
	// la hauteur du texte : ses lignes, chacune coupee a la largeur (interligne 1,5 de ui_text_wrap)
	int lines = 0;
	for (const char *p = text; ; )
	{
		const char *e = strchr (p, '\n');
		std::string l = e ? std::string (p, (size_t) (e - p)) : std::string (p);
		int w = text_w (l.c_str (), 0, 14);
		lines += w / (W - 60) + 1;
		if (!e) break;
		p = e + 1;
	}
	int th = lines * 21;
	if (th > 320) th = 320;
	int H = 16 + th + 12 + c + 16 + c + 20;
	long dlg = ui_dialog_begin (W, H, (long) title);
	if (!dlg) return false;
	ui_label (20, 14, W - 40 - (FRAME_CAP_W > 60 ? 40 : 0), th + 4, (long) text, ULB_WRAP);
	g_askField = ui_textbox (20, 16 + th + 10, W - 40, c, 0);
	ui_w_set_text (g_askField, (long) buf);
	ui_textbox_select (g_askField, 0, (long) strlen (buf));
	int edge = ui_dialog_button (dlg, 0, (long) TR ("OK"), 1, UB_DEFAULT, W - 20);
	ui_dialog_button (dlg, 1, (long) TR ("Annuler"), 0, 0, edge);
	ui_dialog_cancel (dlg, 0);
	ui_w_focus (g_askField);
	long r = ui_dialog_run (dlg, (long) ask_fn, 0);
	if (r == 1) snprintf (buf, (size_t) cap, "%s", (const char *) ui_w_get_text (g_askField));
	ui_dialog_end (dlg);
	return r == 1;
}

struct LinesModel : GridModel
{
	std::vector<Line> *L () { Month *m = cur (); return m ? &m->lines : 0; }
	int rows () override { auto l = L (); return l ? (int) l->size () : 0; }
	// la ligne des sommes : revenus, depenses, deja paye, reste a payer
	bool has_footer () override { return L () != 0; }
	std::string footer (int c) override
	{
		auto l = L ();
		if (!l) return "";
		if (c == LC_LABEL) return TR ("Total");
		if (c < LC_INCOME || c > LC_REMAINING) return "";
		Money t = 0;
		for (auto &x : *l) t += c == LC_INCOME ? nz (x.income) : c == LC_EXPENSE ? nz (x.expense) : c == LC_PAID ? nz (x.paid) : x.remaining ();
		return num2 (t);
	}
	std::string text (int r, int c) override
	{
		const Line &l = (*L ())[(size_t) r];
		switch (c)
		{
		case LC_DAY: { if (!l.day) return ""; char b[8]; snprintf (b, sizeof b, "%d", l.day); return b; }
		case LC_LABEL: return l.label;
		case LC_INCOME: return money_cell (l.income);
		case LC_EXPENSE: return money_cell (l.expense);
		case LC_PAID: return money_cell (l.paid);
		case LC_REMAINING: return l.remaining () ? num2 (l.remaining ()) : "";
		}
		return "";
	}
	const char *set (int r, int c, const std::string &t) override
	{
		auto &l = *L ();
		Money v = NUL; int day = 0;
		std::string tt = trim (t);
		if (c == LC_DAY && !try_day (tt, &day)) return TR ("Jour invalide (1 \xC3\xA0 31) \xE2\x80\x94 \xC3\x89" "chap pour annuler");
		bool cumul = c == LC_PAID && !tt.empty () && tt[0] == '+' && r < (int) l.size () && has (l[(size_t) r].paid);
		if (c == LC_INCOME || c == LC_EXPENSE || c == LC_PAID)
			if (!try_amount (cumul ? tt.substr (1) : tt, &v)) return TR ("Montant invalide (ex. 12,50 ou 22*8 ou +75) \xE2\x80\x94 \xC3\x89" "chap pour annuler");
		if (r >= (int) l.size ())
		{
			if (tt.empty ()) return 0;
			l.push_back (Line ());
		}
		Line &x = l[(size_t) r];
		switch (c)
		{
		case LC_DAY: x.day = day; break;
		case LC_LABEL: x.label = tt; break;
		case LC_INCOME: x.income = null_if_zero (v); break;
		case LC_EXPENSE: x.expense = null_if_zero (v); break;
		case LC_PAID:
			x.paid = null_if_zero (cumul ? x.paid + nz (v) : v);
			// paiement qui couvre tout le montant -> coche
			if (x.planned () > 0 && nz (x.paid) >= x.planned ()) x.done = true;
			break;
		}
		lines_changed ();
		return 0;
	}
	bool checked (int r, int c) override { const Line &l = (*L ())[(size_t) r]; return c == LC_DONE ? l.done : c == LC_RESERVE ? l.reserve : l.meal; }
	void toggle (int r, int c) override
	{
		Line &l = (*L ())[(size_t) r];
		if (c == LC_DONE) l.done = !l.done; else if (c == LC_RESERVE) l.reserve = !l.reserve; else l.meal = !l.meal;
		lines_changed ();
	}
	void clear (int r, int c) override
	{
		Line &l = (*L ())[(size_t) r];
		switch (c)
		{
		case LC_DONE: l.done = false; break; case LC_MEAL: l.meal = false; break; case LC_RESERVE: l.reserve = false; break;
		case LC_DAY: l.day = 0; break; case LC_LABEL: l.label.clear (); break;
		case LC_INCOME: l.income = NUL; break; case LC_EXPENSE: l.expense = NUL; break; case LC_PAID: l.paid = NUL; break;
		default: return;
		}
		lines_changed ();
	}
	void style (int r, int c, CellStyle &s) override
	{
		const Line &l = (*L ())[(size_t) r];
		Money inc = nz (l.income), exp = nz (l.expense), paid = nz (l.paid), rem = l.remaining ();
		bool fullyDone = l.done || (inc + exp > 0 && rem == 0);
		bool partial = !l.done && paid > 0 && rem > 0;
		if (fullyDone) s.fg = C_DIM;
		if (c == LC_REMAINING) s.fg = inc > 0 ? C_GREEN : partial ? C_ORANGE : s.fg;
		if (c == LC_INCOME) s.fg = fullyDone ? C_DIM : C_GREEN;
		if (c == LC_LABEL && rem > 0 && exp > 0) s.bold = true;
	}
	void insert_row (int r) override { (void) r; insert_line (); }
	void delete_row (int r) override { (void) r; delete_line (); }
	void context (Grid *g, int r, int c, int wx, int wy) override
	{
		(void) r; (void) c;
		static const char items[] = "Enregistrer un paiement\xE2\x80\xA6\0Marquer comme pay\xC3\xA9 totalement\0Marquer comme non pay\xC3\xA9 (remettre \xC3\xA0 z\xC3\xA9ro)\0Puiser dans la r\xC3\xA9serve\xE2\x80\xA6\0-\0Ins\xC3\xA9rer une ligne au-dessus\0Supprimer la ligne\0";
		switch (popup (g, wx, wy, items))
		{
		case 0: add_payment (); break;
		case 1: set_done (true); break;
		case 2: set_done (false); break;
		case 3: draw_reserve (); break;
		case 5: insert_line (); break;
		case 6: delete_line (); break;
		}
	}
	void message (const char *s) override { if (s && *s) status (s); }
	void widths_changed () override;
	void focus_out (int dir) override { ui_w_focus (dir > 0 ? g_tBank : g_ddMonth); }
};

// ---- la grille des depenses courantes ----------------------------------------------------------------------
static int default_date ()
{
	Month *m = cur ();
	return m && (g_today < m->start || g_today > m->end) ? m->start : g_today;
}
// La premiere ligne des depenses courantes est calculee : les cheques repas utilises (prevus dans le budget du mois,
// moins ce qui n'est pas encore recu, moins le solde ch. repas du suivi), dans la premiere colonne (Courses). Jamais
// enregistree : compute () la compte deja dans les totaux (mealUsed). Les lignes du tableau sont donc decalees d'une.
static Summary g_s;			// les chiffres du mois montre
static int spend_off () { Month *m = cur (); return m && !m->categories.empty () ? 1 : 0; }
static void cmd_categories ();
static void cmd_reserves ();
// les colonnes apres les categories : Exceptionnelle, puis Reserve (la reserve qui paie la depense)
static int col_exc () { Month *m = cur (); return 2 + (m ? (int) m->categories.size () : 0); }
static int col_res () { return col_exc () + 1; }
// le nom d'une reserve connue (tel qu'ecrit sur sa charge), vide : aucune ne s'appelle ainsi
static std::string reserve_named (const std::string &t)
{
	for (auto &x : reserves_of (g_d)) if (same_name (x.name, t)) return x.name;
	return "";
}
struct SpendModel : GridModel
{
	std::vector<Spending> *S () { Month *m = cur (); return m ? &m->spendings : 0; }
	int rows () override { auto s = S (); return s ? (int) s->size () + spend_off () : 0; }
	bool locked (int r) override { return r < spend_off (); }
	bool checked (int r, int c) override { (void) c; return !locked (r) && (*S ())[(size_t) (r - spend_off ())].exc; }
	void toggle (int r, int c) override
	{
		(void) c;
		if (locked (r)) return;
		Spending &s = (*S ())[(size_t) (r - spend_off ())];
		s.exc = !s.exc;
		lines_changed ();
	}
	void style (int r, int c, CellStyle &s) override
	{
		if (locked (r)) { s.fg = C_DIM; return; }
		const Spending &x = (*S ())[(size_t) (r - spend_off ())];
		if (!x.reserve.empty () && c == col_res ()) { s.fg = C_ACCENT; s.bold = true; }
	}
	std::string text (int r, int c) override
	{
		if (locked (r))
		{
			bool known = has (cur ()->mealBalance);
			if (c == 1) return known ? TR ("Ch\xC3\xA8ques repas utilis\xC3\xA9s (auto)") : TR ("Ch\xC3\xA8ques repas utilis\xC3\xA9s (saisissez le solde ch. repas)");
			if (c == 2 && known) return money_cell (g_s.mealUsed);
			return "";
		}
		r -= spend_off ();
		const Spending &s = (*S ())[(size_t) r];
		if (c == 0) return s.date == NODATE ? "" : fmt_ddd_ddmm (s.date);
		if (c == 1) return s.label;
		if (c == col_res ()) return s.reserve;
		if (c >= col_exc ()) return "";	// la case « exceptionnelle »
		return money_cell (s.get (cur ()->categories[(size_t) (c - 2)]));
	}
	std::string edit_text (int r, int c) override
	{
		if (c == 0 && !locked (r)) { const Spending &s = (*S ())[(size_t) (r - spend_off ())]; return s.date == NODATE ? "" : fmt_ddmmyyyy (s.date); }
		return text (r, c);
	}
	const char *set (int r, int c, const std::string &t) override
	{
		auto &l = *S ();
		Month *m = cur ();
		std::string tt = trim (t);
		int date = NODATE; Money v = NUL;
		if (c == 0 && !try_date (tt, m, g_today, &date)) return TR ("Date invalide (ex. 7, 7/11 ou 07/11/2026) \xE2\x80\x94 \xC3\x89" "chap pour annuler");
		std::string res;
		if (c == col_res () && !tt.empty () && (res = reserve_named (tt)).empty ())
			return TR ("R\xC3\xA9serve inconnue : cochez \xC2\xAB R\xC3\xA9serve \xC2\xBB sur une charge (son libell\xC3\xA9 est le nom) \xE2\x80\x94 \xC3\x89" "chap pour annuler");
		if (c == col_exc ()) return 0;	// (la case : par toggle)
		if (c >= 2 && !try_amount (tt, &v)) return TR ("Montant invalide (ex. 12,50 ou 22*8) \xE2\x80\x94 \xC3\x89" "chap pour annuler");
		if (locked (r)) return 0;
		r -= spend_off ();
		if (r >= (int) l.size ())
		{
			if (tt.empty ()) return 0;
			Spending s; s.date = default_date ();
			l.push_back (s);
		}
		Spending &s = l[(size_t) r];
		if (c == 0) s.date = date;
		else if (c == 1) s.label = tt;
		else if (c == col_res ()) s.reserve = res;
		else s.set (m->categories[(size_t) (c - 2)], v);
		lines_changed ();
		return 0;
	}
	void clear (int r, int c) override
	{
		if (locked (r)) return;
		Spending &s = (*S ())[(size_t) (r - spend_off ())];
		if (c == 0) s.date = NODATE; else if (c == 1) s.label.clear (); else if (c == col_res ()) s.reserve.clear (); else if (c == col_exc ()) s.exc = false; else s.set (cur ()->categories[(size_t) (c - 2)], NUL);
		lines_changed ();
	}
	void complete (int c, std::vector<std::string> &out) override
	{
		if (c == col_res ()) { for (auto &x : reserves_of (g_d)) out.push_back (x.name); return; }
		if (c != 1) return;
		for (auto &m : g_d.months) for (auto &s : m.spendings) if (!s.label.empty ()) out.push_back (s.label);
	}
	// la liste deroulante de la colonne Reserve : chaque reserve avec ce qu'il y reste
	bool has_choices (int c) override { return c == col_res (); }
	void choices (int r, int c, std::vector<GChoice> &out) override
	{
		(void) c;
		std::string now = !locked (r) && r - spend_off () < (int) S ()->size () ? (*S ())[(size_t) (r - spend_off ())].reserve : std::string ();
		GChoice none; none.label = TR ("Aucune"); none.value = ""; none.on = now.empty ();
		out.push_back (none);
		std::vector<ReserveInfo> rs = reserves_of (g_d);
		if (rs.empty ()) return;
		GChoice h; h.label = TR ("R\xC3\xA9serves (ce qu'il reste)"); h.group = true; out.push_back (h);
		for (auto &x : rs)
		{
			GChoice k; k.label = x.name + "  \xE2\x80\x94  " + eur (x.left ()); k.value = x.name; k.on = same_name (x.name, now);
			out.push_back (k);
		}
	}
	void insert_row (int r) override { (void) r; insert_spending (); }
	void delete_row (int r) override { (void) r; delete_spending (); }
	void context (Grid *g, int r, int c, int wx, int wy) override
	{
		(void) r; (void) c;
		static const char items[] = "Ins\xC3\xA9rer une ligne au-dessus\0Supprimer la ligne\0-\0Trier par date\0Cat\xC3\xA9gories du mois\xE2\x80\xA6\0R\xC3\xA9serves\xE2\x80\xA6\0";
		switch (popup (g, wx, wy, items))
		{
		case 0: insert_spending (); break;
		case 1: delete_spending (); break;
		case 3: sort_spendings (); break;
		case 4: cmd_categories (); break;
		case 5: cmd_reserves (); break;
		}
	}
	void message (const char *s) override { if (s && *s) status (s); }
	void widths_changed () override;
	void focus_out (int dir) override { (void) dir; ui_w_focus (g_ddMonth); }
	// la ligne des sommes : chaque categorie (la premiere avec les ch. repas utilises), les exceptionnelles
	bool has_footer () override { return cur () != 0; }
	std::string footer (int c) override
	{
		Month *m = cur ();
		if (!m || !g_s.initial.name) return "";
		int nc = (int) m->categories.size ();
		if (c == 1) return TR ("Total");
		if (c >= 2 && c < 2 + nc && (size_t) (c - 2) < g_s.categoryTotals.size ()) return num2 (g_s.categoryTotals[(size_t) (c - 2)] + (c == 2 ? g_s.mealUsed : 0));
		if (c == 2 + nc && g_s.excCount > 0) return num2 (g_s.excTotal);
		if (c == 3 + nc && g_s.reserveCount > 0) return num2 (g_s.reserveNet);
		return "";
	}
	// sous les totaux, l'enveloppe de chaque categorie (s'il y en a) ; un total en vert dans son enveloppe, en rouge
	// au-dela
	int footer_rows () override { Month *m = cur (); return !m ? 0 : any_envelope (m->envelopes) ? 2 : 1; }
	std::string footer_at (int row, int c) override
	{
		if (row == 0) return footer (c);
		Month *m = cur ();
		if (!m) return "";
		if (c == 1) return TR ("Enveloppe");
		if (c < 2 || c >= 2 + (int) m->categories.size ()) return "";
		Money e = envelope_at (m->envelopes, (size_t) (c - 2));
		return has (e) ? num2 (e) : "";
	}
	void footer_style (int row, int c, CellStyle &s) override
	{
		Month *m = cur ();
		if (!m) return;
		if (row == 1) { s.fg = C_TEXT2; s.bold = false; return; }
		if (c < 2 || c >= 2 + (int) m->categories.size () || (size_t) (c - 2) >= g_s.categoryTotals.size ()) return;
		Money e = envelope_at (m->envelopes, (size_t) (c - 2));
		if (!has (e)) return;
		Money t = g_s.categoryTotals[(size_t) (c - 2)] + (c == 2 ? g_s.mealUsed : 0);
		s.fg = t <= e ? C_GREEN : C_RED;
	}
};

static LinesModel g_mLines;
static SpendModel g_mSpend;
static Grid g_gLines, g_gSpend;
static long tab_focus ();		// ce qui prend le focus dans l'onglet affiche
void LinesModel::widths_changed () { keep_widths (g_gLines, g_wLines); }
void SpendModel::widths_changed () { keep_widths (g_gSpend, g_wSpend); }

static void build_lines_cols ()
{
	g_gLines.cols = {
		{ "R\xC3\xA9gl\xC3\xA9", 48, CK_CHECK, false, false, 0 },
		{ "Jour", 42, CK_INT, false, false, 0 },
		{ "Libell\xC3\xA9", 140, CK_TEXT, false, true, 0 },
		{ "Revenu", 82, CK_MONEY, false, false, 0 },
		{ "D\xC3\xA9pense", 82, CK_MONEY, false, false, 0 },
		{ "D\xC3\xA9j\xC3\xA0 pay\xC3\xA9", 84, CK_MONEY, false, false, 0 },
		{ "Reste \xC3\xA0 payer", 98, CK_MONEY, true, false, 0 },
		{ "Ch. repas", 68, CK_CHECK, false, false, 0 },
		{ "R\xC3\xA9serve", 64, CK_CHECK, false, false, 0 },
	};
	apply_widths (g_gLines, g_wLines);
}
static void build_spend_cols ()
{
	Month *m = cur ();
	g_gSpend.cols = { { "Date", 88, CK_DATE, false, false, 0 }, { "Libell\xC3\xA9", 160, CK_TEXT, false, true, 0 } };
	if (m) for (auto &c : m->categories) g_gSpend.cols.push_back (GCol { c, 92, CK_MONEY, false, false, 0 });
	if (m) g_gSpend.cols.push_back (GCol { "Exceptionnelle", 104, CK_CHECK, false, false, 0 });
	if (m) g_gSpend.cols.push_back (GCol { "R\xC3\xA9serve", 110, CK_TEXT, false, false, 0 });
	apply_widths (g_gSpend, g_wSpend);
}

// ---- les commandes des lignes ----------------------------------------------------------------------------
static void add_payment ()
{
	Month *m = cur ();
	Grid &g = g_gLines;
	if (!m || g.curR >= (int) m->lines.size ()) return;
	Line &l = m->lines[(size_t) g.curR];
	Money planned = l.planned (), paid = nz (l.paid);
	char q[512], buf[64] = "";
	snprintf (q, sizeof q, TR ("%s\n\nPr\xC3\xA9vu : %s\nD\xC3\xA9j\xC3\xA0 pay\xC3\xA9 : %s\nReste : %s\n\nMontant pay\xC3\xA9 maintenant :"),
		l.label.c_str (), eur (planned).c_str (), eur (paid).c_str (), eur (planned - paid > 0 ? planned - paid : 0).c_str ());
	if (!ask (TR ("Enregistrer un paiement"), q, buf, sizeof buf)) return;
	Money v;
	if (trim (buf).empty ()) return;
	if (!try_amount (buf, &v) || !has (v)) { ui_message ((long) "Budget", (long) TR ("Montant invalide."), UM_OK); return; }
	l.paid = null_if_zero (paid + v);
	if (planned > 0 && paid + v >= planned) l.done = true;
	lines_changed ();
}
// Puiser dans la reserve : une charge (la facture d'eau, 240) payee en partie par sa reserve (160) ; la ligne
// « Eau (reserve) », un revenu a recevoir (le virement depuis l'epargne), juste sous elle : le reste (80) est la
// part du compte courant
static void draw_reserve ()
{
	Month *m = cur ();
	Grid &g = g_gLines;
	if (!m || g.curR >= (int) m->lines.size ()) { status (TR ("Choisissez d'abord la charge \xC3\xA0 payer.")); return; }
	int at = g.curR;
	Line l = m->lines[(size_t) at];
	if (nz (l.expense) <= 0 || l.reserve)
	{
		ui_message ((long) TR ("Puiser dans la r\xC3\xA9serve"), (long) TR ("Choisissez la charge \xC3\xA0 payer (la facture), pas un revenu ni une mise en r\xC3\xA9serve."), UM_OK);
		return;
	}
	std::vector<ReserveInfo> rs = reserves_of (g_d);
	if (rs.empty ())
	{
		ui_message ((long) TR ("Puiser dans la r\xC3\xA9serve"), (long) TR ("Aucune r\xC3\xA9serve : cochez \xC2\xAB R\xC3\xA9serve \xC2\xBB sur une charge mise de c\xC3\xB4t\xC3\xA9 chaque mois, ou donnez une p\xC3\xA9riode \xC3\xA0 la charge dans le Mod\xC3\xA8le."), UM_OK);
		return;
	}
	const ReserveInfo *res = 0;
	for (auto &x : rs) if (same_name (x.name, reserve_name (l.label))) res = &x;
	char q[800], buf[120];
	if (!res)
	{
		std::string list;
		for (auto &x : rs) list += "\n  " + x.name + " : " + eur (x.left ());
		snprintf (q, sizeof q, TR ("Dans quelle r\xC3\xA9serve puiser pour \xC2\xAB %s \xC2\xBB ?%s"), l.label.c_str (), list.c_str ());
		snprintf (buf, sizeof buf, "%s", rs[0].name.c_str ());
		if (!ask (TR ("Puiser dans la r\xC3\xA9serve"), q, buf, sizeof buf)) return;
		for (auto &x : rs) if (same_name (x.name, buf)) res = &x;
		if (!res) { ui_message ((long) TR ("Puiser dans la r\xC3\xA9serve"), (long) TR ("R\xC3\xA9serve inconnue."), UM_OK); return; }
	}
	// la ligne qui puise deja dans cette reserve ce mois-ci : remplacee (ce qu'elle a deja pris revient au disponible)
	int dr = -1;
	for (int i = 0; i < (int) m->lines.size (); i++)
	{
		const Line &x = m->lines[(size_t) i];
		if (x.reserve && nz (x.expense) == 0 && nz (x.income) > 0 && same_name (reserve_name (x.label), res->name)) dr = i;
	}
	Money avail = res->left () + (dr >= 0 ? -reserve_put (m->lines[(size_t) dr]) : 0);
	Money def = nz (l.expense) < avail ? nz (l.expense) : avail > 0 ? avail : 0;
	snprintf (q, sizeof q, TR ("%s : %s\nDans la r\xC3\xA9serve \xC2\xAB %s \xC2\xBB : %s\n\nMontant pris dans la r\xC3\xA9serve (le reste est pay\xC3\xA9 par le compte courant ; 0 : rien) :"),
		l.label.c_str (), eur (l.expense).c_str (), res->name.c_str (), eur (avail).c_str ());
	snprintf (buf, sizeof buf, "%s", num2 (def).c_str ());
	std::string name = res->name;
	if (!ask (TR ("Puiser dans la r\xC3\xA9serve"), q, buf, sizeof buf)) return;
	Money v = NUL;
	if (!try_amount (trim (buf), &v)) { ui_message ((long) "Budget", (long) TR ("Montant invalide."), UM_OK); return; }
	g.cancel_edit ();
	if (!has (v) || v <= 0) { if (dr >= 0) m->lines.erase (m->lines.begin () + dr); }
	else if (dr >= 0) m->lines[(size_t) dr].income = v;
	else
	{
		Line r;
		r.day = l.day; r.label = name + DRAW_SUFFIX; r.income = v; r.reserve = true;
		m->lines.insert (m->lines.begin () + at + 1, r);
	}
	char b[300];
	if (has (v) && v > 0) snprintf (b, sizeof b, TR ("%s : %s de la r\xC3\xA9serve, %s du compte courant (\xC2\xAB %s%s \xC2\xBB : \xC3\xA0 recevoir de l'\xC3\xA9pargne)"),
		l.label.c_str (), eur (v).c_str (), eur (nz (l.expense) - v).c_str (), name.c_str (), DRAW_SUFFIX);
	else snprintf (b, sizeof b, "%s", TR ("Rien n'est pris dans la r\xC3\xA9serve."));
	lines_changed ();
	status (b);
}
static void set_done (bool done)
{
	Month *m = cur ();
	if (!m || g_gLines.curR >= (int) m->lines.size ()) return;
	Line &l = m->lines[(size_t) g_gLines.curR];
	l.done = done;
	if (!done) l.paid = NUL;
	lines_changed ();
}
static void insert_line ()
{
	Month *m = cur ();
	if (!m) return;
	Grid &g = g_gLines;
	g.cancel_edit ();
	int at = g.curR < (int) m->lines.size () ? g.curR : (int) m->lines.size ();
	m->lines.insert (m->lines.begin () + at, Line ());
	g.curR = at; g.curC = LC_LABEL;
	g.ensure_visible ();
	g.begin_edit (false, 0);
	lines_changed ();
}
static void delete_line ()
{
	Month *m = cur ();
	Grid &g = g_gLines;
	if (!m || g.curR >= (int) m->lines.size ()) return;
	g.cancel_edit ();
	m->lines.erase (m->lines.begin () + g.curR);
	g.clamp ();
	lines_changed ();
}
static void insert_spending ()
{
	Month *m = cur ();
	if (!m) return;
	Grid &g = g_gSpend;
	g.cancel_edit ();
	int off = spend_off (), i = g.curR - off < 0 ? 0 : g.curR - off;
	int at = i < (int) m->spendings.size () ? i : (int) m->spendings.size ();
	Spending s; s.date = default_date ();
	m->spendings.insert (m->spendings.begin () + at, s);
	g.curR = at + off; g.curC = 1;
	g.ensure_visible ();
	g.begin_edit (false, 0);
	lines_changed ();
}
static void delete_spending ()
{
	Month *m = cur ();
	Grid &g = g_gSpend;
	int i = g.curR - spend_off ();
	if (!m || i < 0 || i >= (int) m->spendings.size ()) return;
	g.cancel_edit ();
	m->spendings.erase (m->spendings.begin () + i);
	g.clamp ();
	lines_changed ();
}
static void sort_spendings ()
{
	Month *m = cur ();
	if (!m) return;
	g_gSpend.cancel_edit ();
	std::stable_sort (m->spendings.begin (), m->spendings.end (), [] (const Spending &a, const Spending &b)
	{
		int x = a.date == NODATE ? 0x7FFFFFFF : a.date, y = b.date == NODATE ? 0x7FFFFFFF : b.date;
		return x < y;
	});
	lines_changed ();
}

// ---- les indicateurs et le suivi (vues dessinees) ---------------------------------------------------------------
static long hero_paint (long, long wl, long hl)
{
	int W = (int) wl, H = (int) hl;
	ui_fill (0, 0, W, H, C_BG);
	Month *m = cur ();
	struct Card { const char *cap; std::string val, sub; unsigned col; };
	Card cards[4] = {
		{ "Reste \xC3\xA0 payer ce mois", "\xE2\x80\x94", "", C_TEXT },
		{ "Reste disponible (r\xC3\xA9" "el)", "\xE2\x80\x94", "", C_TEXT },
		{ "Je peux d\xC3\xA9penser par jour", "\xE2\x80\x94", "", C_TEXT },
		{ "\xC3\x89" "cart / pr\xC3\xA9vision", "\xE2\x80\x94", "", C_DIM } };
	if (m)
	{
		const Summary &s = g_s;
		char b[160];
		cards[0].val = eur (s.unpaid);
		if (s.unpaidCount == 0) cards[0].sub = TR ("Tout est pay\xC3\xA9");
		else { snprintf (b, sizeof b, TR ("%d poste(s) pas encore r\xC3\xA9gl\xC3\xA9(s)"), s.unpaidCount); cards[0].sub = b; }
		double rest = s.hasReal ? s.real.rest : s.estimated.rest, perDay = s.hasReal ? s.real.perDay : s.estimated.perDay;
		cards[1].val = eurd (rest); cards[1].col = mof (rest) < 0 ? C_RED : C_TEXT;
		cards[1].sub = s.hasReal ? TR ("Banque + ch. repas \xE2\x88\x92 reste \xC3\xA0 payer") : TR ("Estimation \xE2\x80\x94 saisissez vos soldes");
		cards[2].val = eurd (perDay); cards[2].col = mof (perDay) < 0 ? C_RED : C_GREEN;
		int days = s.remaining - (s.hasReal ? m->coveredDays : 0); if (days < 1) days = 1;
		snprintf (b, sizeof b, TR ("pendant %d jour(s) \xE2\x80\x94 initial : %s/jour"), days, eurd (s.initial.perDay).c_str ()); cards[2].sub = b;
		if (s.hasGap)
		{
			cards[3].val = (mof (s.gap) >= 0 ? "+" : "") + eurd (s.gap);
			cards[3].col = mof (s.gap) >= 0 ? C_GREEN : C_RED;
			cards[3].sub = mof (s.gap) >= 0 ? TR ("En avance sur la pr\xC3\xA9vision") : TR ("En retard sur la pr\xC3\xA9vision");
			if (s.excCount > 0)
			{
				snprintf (b, sizeof b, TR ("Exc. %s \xC2\xB7 sans : %s%s"), eur (s.excTotal).c_str (), mof (s.gapNoExc) >= 0 ? "+" : "", eurd (s.gapNoExc).c_str ());
				cards[3].sub = b;
			}
		}
		else if (s.excCount > 0) { snprintf (b, sizeof b, TR ("Exc. %s \xE2\x80\x94 saisissez vos soldes"), eur (s.excTotal).c_str ()); cards[3].sub = b; }
		else cards[3].sub = TR ("Saisissez vos soldes pour comparer");
	}
	int gap = 8, cw = (W - 3 * gap) / 4;
	for (int i = 0; i < 4; i++)
	{
		int x = i * (cw + gap);
		rbox (x, 0, cw, H, 8, C_LINE);
		rbox (x + 1, 1, cw - 2, H - 2, 7, C_FIELD);
		ui_text_fit ((long) TR (cards[i].cap), x + 12, 19, C_DIM, 12, font_of (0), cw - 20);
		int vp = 22;
		while (vp > 14 && text_w (cards[i].val.c_str (), 1, vp) > cw - 20) vp--;
		ui_text ((long) cards[i].val.c_str (), x + 12, H / 2 + vp / 2 + 1, cards[i].col, vp, font_of (1), 0);
		ui_text_fit ((long) cards[i].sub.c_str (), x + 12, H - 7, C_DIM, 11, font_of (0), cw - 20);
	}
	return 0;
}
static long sum_paint (long, long wl, long hl)
{
	int W = (int) wl, H = (int) hl;
	ui_fill (0, 0, W, H, C_FIELD);
	Month *m = cur ();
	if (!m || !g_s.initial.name) return 0;		// (pas encore calcule)
	const char *heads[7] = { "", "Banque", "Ch. repas", "\xC3\x80 recevoir", "Factures restantes", "Reste global", "Par jour" };
	int rows = 4, rh = H / rows;
	int nameW = W * 19 / 100, fw = text_w (TR ("Factures restantes"), 1) + 14, cw = (W - nameW - fw) / 5;
	int cx[7]; cx[0] = nameW; for (int c = 1; c < 7; c++) cx[c] = cx[c - 1] + (c == 4 ? fw : cw);	// (bord droit de chaque colonne)
	unsigned head = mix (C_FIELD, C_TEXT, 16), grid = mix (C_FIELD, C_TEXT, 28);
	ui_fill (0, 0, W, rh, head);
	for (int c = 1; c < 7; c++)
	{
		const char *t = TR (heads[c]);
		int x = cx[c];
		ui_clip (cx[c - 1], 0, x - cx[c - 1], rh);
		text_at (x - 6 - text_w (t, 1), 0, rh, t, C_TEXT, 1);
		ui_clip (0, 0, 0, 0);
	}
	const SummaryRow *rs[3] = { &g_s.initial, &g_s.estimated, &g_s.real };
	for (int r = 0; r < 3; r++)
	{
		const SummaryRow &s = *rs[r];
		int y = (r + 1) * rh;
		if (r == 2) ui_fill (0, y, W, rh, mix (C_FIELD, C_ACCENT, 26));
		ui_fill (0, y, W, 1, grid);
		text_fit (8, y, nameW - 10, rh, TR (s.name), C_TEXT, 1);
		struct { bool h; double v; bool show; } v[6] = { { s.hBank, s.bank, true }, { s.hMeal, s.meal, true }, { s.hPending, s.pending, r != 0 }, { true, s.bills, true }, { s.hRest, s.rest, true }, { s.hPerDay, s.perDay, true } };
		for (int c = 0; c < 6; c++)
		{
			if (!v[c].show) continue;
			std::string t = v[c].h ? eurd (v[c].v) : "\xE2\x80\x94";
			unsigned col = C_TEXT;
			if (r == 2 && !g_s.hasReal && c < 2) { t = TR ("\xC3\xA0 saisir"); col = C_DIM; }
			bool bold = c >= 4;
			if (bold && v[c].h && mof (v[c].v) < 0) col = C_RED;
			int x = cx[c + 1];
			text_at (x - 6 - text_w (t.c_str (), bold), y, rh, t.c_str (), col, bold);
		}
	}
	rbox (0, 0, W, 1, 0, grid);
	return 0;
}

// ---- l'affichage d'un mois -----------------------------------------------------------------------------------
static std::string month_display (const Month &m) { return g_ddWide ? m.name + "   (" + fmt_ddmm (m.start) + " \xE2\x86\x92 " + fmt_ddmmyyyy (m.end) + ")" : m.name; }
static void fill_month_list ()
{
	g_order.clear ();
	for (int i = 0; i < (int) g_d.months.size (); i++) g_order.push_back (i);
	std::stable_sort (g_order.begin (), g_order.end (), [] (int a, int b) { return g_d.months[(size_t) a].start < g_d.months[(size_t) b].start; });
	ui_list_clear (g_ddMonth);
	int sel = -1;
	for (int k = 0; k < (int) g_order.size (); k++)
	{
		ui_list_add (g_ddMonth, (long) month_display (g_d.months[(size_t) g_order[(size_t) k]]).c_str (), g_order[(size_t) k]);
		if (g_order[(size_t) k] == g_cur) sel = k;
	}
	ui_w_set_value (g_ddMonth, sel);
	ui_w_draw (g_ddMonth);
}
static void lay_out ();
static void field_ok (long t) { ui_w_style (t, UTF_RIGHT); ui_w_draw (t); }
static void load_month (int i)
{
	g_gLines.cancel_edit (); g_gSpend.cancel_edit ();
	g_cur = i;
	g_gLines.reset (); g_gSpend.reset ();
	build_spend_cols ();
	Month *m = cur ();
	ui_w_set_text (g_tStart, (long) (m ? fmt_ddmmyyyy (m->start).c_str () : ""));
	ui_w_set_text (g_tEnd, (long) (m ? fmt_ddmmyyyy (m->end).c_str () : ""));
	ui_w_set_text (g_tBank, (long) (m && has (m->bank) ? num2 (m->bank).c_str () : ""));
	ui_w_set_text (g_tMeal, (long) (m && has (m->mealBalance) ? num2 (m->mealBalance).c_str () : ""));
	field_ok (g_tBank); field_ok (g_tMeal);
	ui_w_set_value (g_nCovered, m ? (m->coveredDays < 0 ? 0 : m->coveredDays > 31 ? 31 : m->coveredDays) : 0);
	ui_w_enable (g_tStart, m != 0); ui_w_enable (g_tEnd, m != 0);
	if (m) g_s = compute (*m, g_today);
	fill_month_list ();
	lay_out ();
	refresh ();
}
// tout ce qui se calcule : indicateurs, totaux, suivi
static void refresh ()
{
	Month *m = cur ();
	char b[400];
	if (m) g_s = compute (*m, g_today);
	if (m)
	{
		snprintf (b, sizeof b, TR ("Revenus : %s    Charges : %s    Solde apr\xC3\xA8s charges : %s    Reste \xC3\xA0 payer : %s"),
			eur (g_s.totalIncome).c_str (), eur (g_s.totalExpense).c_str (), eur (g_s.net).c_str (), eur (g_s.unpaid).c_str ());
		ui_w_set_text (g_lLinesTot, (long) b);
		if (g_today < m->start) snprintf (b, sizeof b, "%s", TR ("La p\xC3\xA9riode n'a pas encore commenc\xC3\xA9."));
		else if (g_today > m->end) snprintf (b, sizeof b, "%s", TR ("Cette p\xC3\xA9riode est termin\xC3\xA9" "e."));
		else snprintf (b, sizeof b, TR ("Aujourd'hui : %s %s \xE2\x80\x94 jour %d sur %d, %d jours restants"), TR (DAY_LONG[weekday (g_today)]), fmt_ddmm (g_today).c_str (), g_s.elapsed, g_s.totalDays, g_s.remaining);
		ui_w_set_text (g_lToday, (long) b);
		ui_w_set_text (g_tSpendTot, (long) eur (g_s.spendingTotal).c_str ());
		ui_w_set_text (g_tSpendAvg, (long) eurd (g_s.spendingPerDay).c_str ());
		int n = snprintf (b, sizeof b, TR ("sur %d jour(s)"), g_s.spendingDays);
		if (g_s.excCount > 0 && n > 0 && n < (int) sizeof b)
			snprintf (b + n, sizeof b - (size_t) n, TR (" \xE2\x80\x94 sans les exceptionnelles : %s / jour"), eurd (g_s.ordinaryPerDay).c_str ());
		ui_w_set_text (g_lSpendNote, (long) b);
		// ce qu'il reste dans chaque reserve
		std::string rv;
		for (auto &x : reserves_of (g_d)) rv += (rv.empty () ? "" : "   \xC2\xB7   ") + x.name + " : " + eur (x.left ());
		if (!rv.empty ()) rv = std::string (TR ("R\xC3\xA9serves \xE2\x80\x94 ")) + rv;
		ui_w_set_text (g_lReserves, (long) (rv.empty () ? " " : rv.c_str ()));
	}
	ui_view_dirty (g_vHero); ui_view_dirty (g_vSum);
	ui_view_dirty (g_gLines.view); ui_view_dirty (g_gSpend.view);
	ui_view_flush ();
}

// ---- les champs : soldes, periode ----------------------------------------------------------------------------
static bool check_balance (long t, Money *field)
{
	Month *m = cur ();
	if (!m) return true;
	Money v;
	if (!try_amount ((const char *) ui_w_get_text (t), &v))
	{
		ui_w_style (t, UTF_RIGHT | UTF_ERROR); ui_w_draw (t);
		status (TR ("Montant invalide (ex. 155,33 ou 200-44,67)"));
		return false;
	}
	field_ok (t);
	ui_w_set_text (t, (long) (has (v) ? num2 (v).c_str () : ""));
	if (v != *field) { *field = v; refresh (); schedule_save (); }
	return true;
}
static bool check_period (long t)
{
	Month *m = cur ();
	if (!m) return true;
	int d;
	if (!try_date ((const char *) ui_w_get_text (t), 0, g_today, &d) || d == NODATE)
	{
		ui_w_style (t, UTF_ERROR); ui_w_draw (t);
		status (TR ("Date invalide (ex. 23/10/2026)"));
		return false;
	}
	ui_w_style (t, 0);
	int &field = t == g_tStart ? m->start : m->end;
	if (d != field)
	{
		field = d;
		if (m->end <= m->start) m->end = add_months (m->start, 1);
		fill_month_list ();
		refresh (); schedule_save ();
	}
	ui_w_set_text (g_tStart, (long) fmt_ddmmyyyy (m->start).c_str ());
	ui_w_set_text (g_tEnd, (long) fmt_ddmmyyyy (m->end).c_str ());
	return true;
}
static bool check_field (long t)
{
	Month *m = cur ();
	if (!m) return true;
	if (t == g_tBank) return check_balance (t, &m->bank);
	if (t == g_tMeal) return check_balance (t, &m->mealBalance);
	if (t == g_tStart || t == g_tEnd) return check_period (t);
	return true;
}

// ---- les commandes des mois ---------------------------------------------------------------------------------
static int last_month ()
{
	int last = -1;
	for (int i = 0; i < (int) g_d.months.size (); i++) if (last < 0 || g_d.months[(size_t) i].start >= g_d.months[(size_t) last].start) last = i;
	return last;
}
static void cmd_new_month ()
{
	if (std::none_of (g_d.tpl.lines.begin (), g_d.tpl.lines.end (), [] (const Line &l) { return !l.skip; })
		&& ui_message ((long) TR ("Nouveau mois"), (long) TR ("Le mod\xC3\xA8le est vide (ou aucune ligne n'est coch\xC3\xA9" "e). Cr\xC3\xA9" "er quand m\xC3\xAAme un mois vide ?\n\n(Conseil : remplissez d'abord le \xC2\xAB Mod\xC3\xA8le \xC2\xBB)"), UM_YESNO) != 1)
		return;
	g_d.months.push_back (new_month (g_d, g_today));
	load_month ((int) g_d.months.size () - 1);
	schedule_save ();
}
static void cmd_delete_month ()
{
	Month *m = cur ();
	if (!m) return;
	char q[300];
	snprintf (q, sizeof q, TR ("Supprimer \xC2\xAB %s \xC2\xBB et toutes ses donn\xC3\xA9" "es ?\n\n(Une copie de sauvegarde du jour est conserv\xC3\xA9" "e dans le dossier des donn\xC3\xA9" "es.)"), m->name.c_str ());
	if (ui_message ((long) TR ("Supprimer le mois"), (long) q, UM_YESNO) != 1) return;
	g_d.months.erase (g_d.months.begin () + g_cur);
	load_month (last_month ());
	schedule_save ();
}
static void cmd_month_to_template ()
{
	Month *m = cur ();
	if (!m) return;
	if (ui_message ((long) TR ("Mod\xC3\xA8le"), (long) TR ("Remplacer le mod\xC3\xA8le par les postes et cat\xC3\xA9gories de ce mois ?\n\nLes mois suivants partiront de cette liste. Les montants pay\xC3\xA9s ne sont pas copi\xC3\xA9s."), UM_YESNO) != 1)
		return;
	// les charges periodiques du modele restent ce qu'elles sont (le mois n'en a qu'une part, ou la facture) ; les
	// lignes qui puisent dans une reserve ne sont pas recopiees
	std::vector<Line> old = g_d.tpl.lines;
	std::vector<bool> used (old.size (), false);
	g_d.tpl.lines.clear ();
	for (const Line &l : m->lines)
	{
		if (line_empty (l)) continue;
		if (l.reserve && nz (l.expense) == 0 && nz (l.income) > 0) continue;
		int k = -1;
		for (size_t i = 0; i < old.size (); i++) if (old[i].period > 1 && same_name (reserve_name (old[i].label), reserve_name (l.label))) k = (int) i;
		if (k >= 0) { if (!used[(size_t) k]) g_d.tpl.lines.push_back (old[(size_t) k]); used[(size_t) k] = true; continue; }
		Line c = l; c.done = false; c.paid = NUL; g_d.tpl.lines.push_back (c);
	}
	g_d.tpl.categories = m->categories;
	g_d.tpl.envelopes = m->envelopes;
	schedule_save ();
	status (TR ("Le mod\xC3\xA8le reprend ce mois."));
}
// ---- les categories et leurs enveloppes : un dialogue (du mois, et du modele) -------------------------------------
struct CatRow { std::string name; Money env = NUL; int from = -1; };	// from : rang d'origine (-1 : nouvelle)
enum { CC_NAME, CC_ENV };
static long g_catMsg, g_catUp, g_catDown, g_catDel;
struct CatModel : GridModel
{
	std::vector<CatRow> r;
	int rows () override { return (int) r.size (); }
	std::string text (int i, int c) override { const CatRow &x = r[(size_t) i]; return c == CC_NAME ? x.name : money_cell (x.env); }
	const char *set (int i, int c, const std::string &t) override
	{
		std::string tt = trim (t);
		Money v = NUL;
		if (c == CC_ENV && !try_amount (tt, &v)) return TR ("Montant invalide (ex. 400 ou 50*8) \xE2\x80\x94 \xC3\x89" "chap pour annuler");
		if (i >= (int) r.size ()) { if (tt.empty ()) return 0; r.push_back (CatRow ()); }
		CatRow &x = r[(size_t) i];
		if (c == CC_NAME) x.name = tt; else x.env = null_if_zero (v);
		return 0;
	}
	void insert_row (int i) override;
	void delete_row (int i) override { if (i >= 0 && i < (int) r.size ()) r.erase (r.begin () + i); }
	void move (Grid *g, int i, int d)
	{
		int j = i + d;
		if (i < 0 || j < 0 || i >= (int) r.size () || j >= (int) r.size ()) return;
		std::swap (r[(size_t) i], r[(size_t) j]);
		g->curR = j;
		g->ensure_visible ();
		g->dirty ();
	}
	void context (Grid *g, int i, int c, int wx, int wy) override
	{
		(void) c;
		static const char items[] = "Ins\xC3\xA9rer une ligne au-dessus\0Supprimer la ligne\0-\0Monter\0Descendre\0";
		switch (popup (g, wx, wy, items))
		{
		case 0: insert_row (i); break;
		case 1: delete_row (i); g->clamp (); g->dirty (); break;
		case 3: move (g, i, -1); break;
		case 4: move (g, i, 1); break;
		}
	}
	bool has_footer () override { return true; }
	std::string footer (int c) override
	{
		if (c == CC_NAME) return TR ("Total des enveloppes");
		Money t = 0;
		for (auto &x : r) t += nz (x.env);
		return num2 (t);
	}
	void message (const char *s) override { ui_w_set_text (g_catMsg, (long) (s && *s ? s : " ")); }
};
static CatModel g_mCat;
static Grid g_gCat;
void CatModel::insert_row (int i)
{
	g_gCat.cancel_edit ();
	int at = i < (int) r.size () ? i : (int) r.size ();
	r.insert (r.begin () + at, CatRow ());
	g_gCat.curR = at; g_gCat.curC = CC_NAME;
	g_gCat.ensure_visible ();
	g_gCat.begin_edit (false, 0);
}
static void drop_grid (Grid &g) { g.view = 0; for (int i = 0; i < g_ngrids; i++) if (g_grids[i] == &g) { g_grids[i] = g_grids[--g_ngrids]; break; } }
static long cat_fn (long dlg, long w, long code)
{
	(void) dlg;
	if (code == UN_ACTIVATE && (w == g_catUp || w == g_catDown || w == g_catDel))
	{
		Grid &g = g_gCat;
		g.commit ();
		int i = g.curR;
		if (w == g_catDel) { if (i < (int) g_mCat.r.size ()) { g_mCat.delete_row (i); g.clamp (); g.dirty (); } }
		else g_mCat.move (&g, i, w == g_catUp ? -1 : 1);
		ui_w_focus (g.view);
	}
	ui_view_flush ();
	return 0;
}
static long cat_tick (long) { ui_view_flush (); return 0; }
// -> true : cats et envs remplaces ; *from (si donne) : pour chaque categorie, son rang d'avant (-1 : nouvelle)
static bool edit_categories (const char *title, const char *hint, std::vector<std::string> &cats, std::vector<Money> &envs, std::vector<int> *from)
{
	g_mCat = CatModel ();
	for (size_t i = 0; i < cats.size (); i++) g_mCat.r.push_back (CatRow { cats[i], envelope_at (envs, i), (int) i });
	for (;;)
	{
		const int W = 500, H = 460, c = ctl_h ();
		long dlg = ui_dialog_begin (W, H, (long) title);
		if (!dlg) return false;
		int y = 12;
		int hh = (int) ui_text_wrap ((long) hint, 0, 0, W - 32 - FRAME_CAP_W, 0, (long) ui.font, 14, 1);
		ui_label (16, y, W - 32 - FRAME_CAP_W, hh + 4, (long) hint, ULB_WRAP | ULB_DIM);
		y += hh + 10;
		g_gCat = Grid ();
		g_gCat.cols = { { "Cat\xC3\xA9gorie", 220, CK_TEXT, false, true, 0 }, { "Enveloppe (max.)", 150, CK_MONEY, false, false, 0 } };
		grid_create (g_gCat, &g_mCat);
		int gh = H - y - (c + 8) - 22 - (c + 24);
		g_gCat.place (16, y, W - 32, gh);
		y += gh + 8;
		int x = 16;
		long *bs[3] = { &g_catUp, &g_catDown, &g_catDel };
		const char *bt[3] = { "Monter", "Descendre", "Supprimer la ligne" };
		for (int i = 0; i < 3; i++)
		{
			int bw = text_w (TR (bt[i]), 1) + 28;
			*bs[i] = ui_pushbutton (x, y, bw, c, (long) TR (bt[i]), 0);
			x += bw + 8;
		}
		y += c + 4;
		g_catMsg = ui_label (16, y, W - 32, 20, (long) " ", ULB_DIM);
		int edge = ui_dialog_button (dlg, 0, (long) TR ("OK"), 1, 0, W - 16);
		ui_dialog_button (dlg, 1, (long) TR ("Annuler"), 0, 0, edge);
		ui_dialog_cancel (dlg, 0);
		ui_dialog_timer (dlg, (long) cat_tick, 100);
		ui_w_focus (g_gCat.view);
		ui_view_dirty (g_gCat.view);
		long r = ui_dialog_run (dlg, (long) cat_fn, 0);
		if (r == 1) g_gCat.commit ();
		ui_dialog_end (dlg);
		drop_grid (g_gCat);
		if (r != 1) return false;
		std::vector<CatRow> ok;
		std::string dup;
		for (auto &x : g_mCat.r)
		{
			if (x.name.empty ()) continue;		// (sans nom : retiree)
			for (auto &o : ok) if (fold (o.name) == fold (x.name)) dup = x.name;
			ok.push_back (x);
		}
		char q[300];
		if (ok.empty ()) { ui_message ((long) title, (long) TR ("Gardez au moins une cat\xC3\xA9gorie."), UM_OK); continue; }
		if (!dup.empty ())
		{
			snprintf (q, sizeof q, TR ("La cat\xC3\xA9gorie \xC2\xAB %s \xC2\xBB appara\xC3\xAEt deux fois."), dup.c_str ());
			ui_message ((long) title, (long) q, UM_OK);
			continue;
		}
		cats.clear (); envs.clear ();
		if (from) from->clear ();
		for (auto &x : ok) { cats.push_back (x.name); envs.push_back (x.env); if (from) from->push_back (x.from); }
		return true;
	}
}
static void cmd_categories ()
{
	Month *m = cur ();
	if (!m) return;
	g_gSpend.cancel_edit ();
	std::vector<std::string> cats = m->categories;
	std::vector<Money> envs = m->envelopes;
	std::vector<int> from;
	char title[160]; snprintf (title, sizeof title, TR ("Cat\xC3\xA9gories \xE2\x80\x94 %s"), m->name.c_str ());
	if (!edit_categories (title, TR ("Les colonnes des d\xC3\xA9penses courantes de ce mois. L'enveloppe est le montant \xC3\xA0 ne pas d\xC3\xA9passer dans le mois "
		"(vide : aucune) ; le total de la colonne passe au rouge au-del\xC3\xA0.\n"
		"Renommer une cat\xC3\xA9gorie garde ses montants ; ceux d'une cat\xC3\xA9gorie supprim\xC3\xA9" "e vont dans la derni\xC3\xA8re. "
		"Inser ajoute une ligne, Ctrl+Suppr la retire."), cats, envs, &from)) return;
	remap_categories (*m, cats, envs, from);
	build_spend_cols ();
	g_gSpend.clamp ();
	lay_out ();
	refresh ();
	schedule_save ();
}
// ---- les reserves : un dialogue (ce qu'il reste dans chacune, le solde de depart) -----------------------------------
enum { RV_NAME, RV_START, RV_IN, RV_OUT, RV_LEFT };
static long g_rvMsg;
struct ResModel : GridModel
{
	std::vector<ReserveInfo> r;
	int rows () override { return (int) r.size (); }
	bool can_add () override { return false; }
	std::string text (int i, int c) override
	{
		const ReserveInfo &x = r[(size_t) i];
		switch (c)
		{
		case RV_NAME: return x.name;
		case RV_START: return x.start ? num2 (x.start) : "";
		case RV_IN: return num2 (x.in);
		case RV_OUT: return num2 (x.out);
		case RV_LEFT: return num2 (x.left ());
		}
		return "";
	}
	const char *set (int i, int c, const std::string &t) override
	{
		if (c != RV_START || i >= (int) r.size ()) return 0;
		Money v = NUL;
		if (!try_amount (trim (t), &v)) return TR ("Montant invalide (ex. 120 ou 3*80) \xE2\x80\x94 \xC3\x89" "chap pour annuler");
		r[(size_t) i].start = nz (v);
		return 0;
	}
	void style (int i, int c, CellStyle &s) override { if (c == RV_LEFT) { s.bold = true; s.fg = r[(size_t) i].left () < 0 ? C_RED : C_GREEN; } }
	bool has_footer () override { return !r.empty (); }
	std::string footer (int c) override
	{
		if (c == RV_NAME) return TR ("Total");
		Money t = 0;
		for (auto &x : r) t += c == RV_START ? x.start : c == RV_IN ? x.in : c == RV_OUT ? x.out : x.left ();
		return num2 (t);
	}
	void message (const char *s) override { ui_w_set_text (g_rvMsg, (long) (s && *s ? s : " ")); }
};
static ResModel g_mRes;
static Grid g_gRes;
static long res_fn (long, long, long) { ui_view_flush (); return 0; }
static void cmd_reserves ()
{
	g_gLines.cancel_edit (); g_gSpend.cancel_edit ();
	const int W = 640, H = 440, c = ctl_h ();
	long dlg = ui_dialog_begin (W, H, (long) TR ("R\xC3\xA9serves"));
	if (!dlg) return;
	int y = 12;
	const char *hint = TR ("Une r\xC3\xA9serve se cr\xC3\xA9" "e en cochant \xC2\xAB R\xC3\xA9serve \xC2\xBB sur une charge fixe (dans le mois ou le Mod\xC3\xA8le) : son libell\xC3\xA9 est le nom "
		"de la r\xC3\xA9serve (ex. Eau), et ce qui est pay\xC3\xA9 chaque mois y est mis de c\xC3\xB4t\xC3\xA9. Dans les d\xC3\xA9penses courantes, une ligne li\xC3\xA9" "e \xC3\xA0 "
		"la r\xC3\xA9serve (colonne \xC2\xAB R\xC3\xA9serve \xC2\xBB) y puise si son montant est n\xC3\xA9gatif (le virement depuis l'\xC3\xA9pargne, ex. \xE2\x88\x92" "240, "
		"qui annule la facture de 240 dans les totaux), y met de c\xC3\xB4t\xC3\xA9 s'il est positif.\n"
		"Solde de d\xC3\xA9part : ce qui \xC3\xA9tait d\xC3\xA9j\xC3\xA0 de c\xC3\xB4t\xC3\xA9 avant le premier mois.");
	int hh = (int) ui_text_wrap ((long) hint, 0, 0, W - 32 - FRAME_CAP_W, 0, (long) ui.font, 14, 1);
	ui_label (16, y, W - 32 - FRAME_CAP_W, hh + 4, (long) hint, ULB_WRAP | ULB_DIM);
	y += hh + 10;
	g_mRes = ResModel ();
	g_mRes.r = reserves_of (g_d);
	g_gRes = Grid ();
	g_gRes.cols = {
		{ "R\xC3\xA9serve", 140, CK_TEXT, true, true, 0 },
		{ "Solde de d\xC3\xA9part", 110, CK_MONEY, false, false, 0 },
		{ "Mis de c\xC3\xB4t\xC3\xA9", 100, CK_MONEY, true, false, 0 },
		{ "Utilis\xC3\xA9", 100, CK_MONEY, true, false, 0 },
		{ "Reste", 100, CK_MONEY, true, false, 0 } };
	grid_create (g_gRes, &g_mRes);
	int gh = H - y - 22 - (c + 24);
	g_gRes.place (16, y, W - 32, gh);
	g_gRes.curC = RV_START;
	g_rvMsg = ui_label (16, y + gh + 2, W - 32, 20, (long) (g_mRes.r.empty () ? TR ("Aucune r\xC3\xA9serve pour l'instant.") : " "), ULB_DIM);
	int edge = ui_dialog_button (dlg, 0, (long) TR ("OK"), 1, 0, W - 16);
	ui_dialog_button (dlg, 1, (long) TR ("Annuler"), 0, 0, edge);
	ui_dialog_cancel (dlg, 0);
	ui_dialog_timer (dlg, (long) cat_tick, 100);
	ui_w_focus (g_gRes.view);
	ui_view_dirty (g_gRes.view);
	long r = ui_dialog_run (dlg, (long) res_fn, 0);
	if (r == 1) g_gRes.commit ();
	ui_dialog_end (dlg);
	drop_grid (g_gRes);
	ui_w_focus (tab_focus ());
	if (r != 1) return;
	std::vector<std::pair<std::string, Money> > st;
	for (auto &x : g_mRes.r) if (x.start != 0) st.push_back (std::make_pair (x.name, x.start));
	if (st != g_d.reserveStart) { g_d.reserveStart = st; schedule_save (); }
	refresh ();
}
static void cmd_prev_next (int d)
{
	if (g_order.empty ()) return;
	int k = 0;
	for (int i = 0; i < (int) g_order.size (); i++) if (g_order[(size_t) i] == g_cur) k = i;
	k += d;
	if (k < 0 || k >= (int) g_order.size ()) return;
	load_month (g_order[(size_t) k]);
}

// ---- le modele (TemplateForm.cs) : un dialogue -------------------------------------------------------------------
enum { TC_USE, TC_DAY, TC_LABEL, TC_INCOME, TC_EXPENSE, TC_MEAL, TC_RESERVE, TC_PERIOD, TC_DUE };
static int month_key (int z) { int y, m, d; ymd_of (z, &y, &m, &d); return y * 12 + m - 1; }	// (Line::due)
// une echeance tapee : « 3/2027 », « 03/27 », « 3 » (le prochain mois de mars) -> annee * 12 + mois - 1
static bool try_due (const std::string &t, int *key)
{
	int m = 0, y = 0;
	if (t.empty ()) { *key = 0; return true; }
	int n = sscanf (t.c_str (), "%d/%d", &m, &y);
	if (n < 1 || m < 1 || m > 12) return false;
	int now = month_key (g_today);
	if (n == 1) { y = now / 12; if (y * 12 + m - 1 < now) y++; }
	else if (y < 100) y += 2000;
	if (y < 2000 || y > 2100) return false;
	*key = y * 12 + m - 1;
	return true;
}
static long g_tplTotals, g_tplTotals2, g_tplCatsBtn, g_tplCatsLbl;
static std::vector<std::string> g_tplCats;	// les categories et enveloppes du modele, en cours de modification
static std::vector<Money> g_tplEnvs;
static void tpl_totals ();
struct TplModel : GridModel
{
	std::vector<Line> lines;
	int rows () override { return (int) lines.size (); }
	std::string text (int r, int c) override
	{
		const Line &l = lines[(size_t) r];
		switch (c)
		{
		case TC_DAY: { if (!l.day) return ""; char b[8]; snprintf (b, sizeof b, "%d", l.day); return b; }
		case TC_LABEL: return l.label;
		case TC_INCOME: return money_cell (l.income);
		case TC_EXPENSE: return money_cell (l.expense);
		case TC_PERIOD: { if (l.period <= 1) return ""; char b[16]; snprintf (b, sizeof b, "%d", l.period); return b; }
		case TC_DUE: { if (l.period <= 1 || !l.due) return ""; char b[16]; snprintf (b, sizeof b, "%02d/%04d", l.due % 12 + 1, l.due / 12); return b; }
		}
		return "";
	}
	const char *set (int r, int c, const std::string &t) override
	{
		std::string tt = trim (t);
		Money v = NUL; int day = 0;
		int per = 0, due = 0;
		if (c == TC_PERIOD && !tt.empty () && (sscanf (tt.c_str (), "%d", &per) != 1 || per < 1 || per > 24))
			return TR ("Tous les combien de mois (2 \xC3\xA0 24 ; vide ou 1 : chaque mois) \xE2\x80\x94 \xC3\x89" "chap pour annuler");
		if (c == TC_DUE && !try_due (tt, &due)) return TR ("\xC3\x89" "ch\xC3\xA9" "ance invalide (ex. 3/2027 : la prochaine facture) \xE2\x80\x94 \xC3\x89" "chap pour annuler");
		if (c == TC_DAY && !try_day (tt, &day)) return TR ("Jour invalide (1 \xC3\xA0 31) \xE2\x80\x94 \xC3\x89" "chap pour annuler");
		if ((c == TC_INCOME || c == TC_EXPENSE) && !try_amount (tt, &v)) return TR ("Montant invalide (ex. 12,50 ou 22*8) \xE2\x80\x94 \xC3\x89" "chap pour annuler");
		if (r >= (int) lines.size ()) { if (tt.empty ()) return 0; lines.push_back (Line ()); }
		Line &l = lines[(size_t) r];
		if (c == TC_DAY) l.day = day; else if (c == TC_LABEL) l.label = tt; else if (c == TC_INCOME) l.income = null_if_zero (v); else if (c == TC_EXPENSE) l.expense = null_if_zero (v);
		else if (c == TC_PERIOD)
		{
			l.period = per > 1 ? per : 0;
			if (l.period && !l.due) l.due = month_key (g_today) + l.period;	// (a corriger : la prochaine facture)
		}
		else if (c == TC_DUE) l.due = due;
		tpl_totals ();
		return 0;
	}
	bool checked (int r, int c) override { const Line &l = lines[(size_t) r]; return c == TC_USE ? !l.skip : c == TC_RESERVE ? l.reserve : l.meal; }
	void toggle (int r, int c) override
	{
		Line &l = lines[(size_t) r];
		if (c == TC_USE) { l.skip = !l.skip; tpl_totals (); } else if (c == TC_RESERVE) l.reserve = !l.reserve; else l.meal = !l.meal;
	}
	void style (int r, int c, CellStyle &s) override { (void) c; if (lines[(size_t) r].skip) s.fg = C_DIM; }	// les lignes non utilisees en gris
	void clear (int r, int c) override
	{
		Line &l = lines[(size_t) r];
		if (c == TC_DAY) l.day = 0; else if (c == TC_LABEL) l.label.clear (); else if (c == TC_INCOME) l.income = NUL; else if (c == TC_EXPENSE) l.expense = NUL; else if (c == TC_USE) l.skip = true; else if (c == TC_RESERVE) l.reserve = false; else if (c == TC_PERIOD) { l.period = 0; l.due = 0; } else if (c == TC_DUE) l.due = 0; else l.meal = false;
		tpl_totals ();
	}
	void insert_row (int r) override;
	void delete_row (int r) override { if (r < (int) lines.size ()) { lines.erase (lines.begin () + r); tpl_totals (); } }
	void context (Grid *g, int r, int c, int wx, int wy) override
	{
		(void) c;
		static const char items[] = "Ins\xC3\xA9rer une ligne au-dessus\0Supprimer la ligne\0";
		int k = popup (g, wx, wy, items);
		if (k == 0) insert_row (r);
		else if (k == 1) { delete_row (r); g->clamp (); g->dirty (); }
	}
	void message (const char *s) override;
	void widths_changed () override;
};
static TplModel g_mTpl;
static Grid g_gTpl;
static long g_tplMsg;
static std::string g_tplCount;		// « 22 lignes utilisees sur 23 », sous les totaux quand le tableau n'a rien a dire
static bool g_tplMsgOn;
void TplModel::insert_row (int r)
{
	g_gTpl.cancel_edit ();
	int at = r < (int) lines.size () ? r : (int) lines.size ();
	lines.insert (lines.begin () + at, Line ());
	g_gTpl.curR = at; g_gTpl.curC = TC_LABEL;
	g_gTpl.ensure_visible ();
	g_gTpl.begin_edit (false, 0);
}
void TplModel::message (const char *s)
{
	g_tplMsgOn = s && *s;
	ui_w_set_text (g_tplMsg, (long) (g_tplMsgOn ? s : !g_tplCount.empty () ? g_tplCount.c_str () : " "));
}
void TplModel::widths_changed () { keep_widths (g_gTpl, g_wTpl); }
static void tpl_totals ()
{
	Money inc = 0, exp = 0;
	int all = 0, used = 0;
	for (auto &l : g_mTpl.lines)
	{
		if (l.label.empty () && !has (l.income) && !has (l.expense)) continue;	// (comme ReadLines)
		all++;
		if (l.skip) continue;
		used++; inc += nz (l.income); exp += monthly_expense (l);	// (une charge periodique : sa part du mois)
	}
	char b[400];
	snprintf (b, sizeof b, TR ("Revenus : %s    Charges : %s    Disponible pour les d\xC3\xA9penses : %s  (\xE2\x89\x88 %s / jour)"), eur (inc).c_str (), eur (exp).c_str (), eur (inc - exp).c_str (), eurd (mdbl (inc - exp) / 30).c_str ());
	if (text_w (b, 1) > 740) snprintf (b, sizeof b, TR ("Revenus : %s    Charges : %s    Disponible pour les d\xC3\xA9penses : %s"), eur (inc).c_str (), eur (exp).c_str (), eur (inc - exp).c_str ());
	// apres les depenses courantes : ce qui reste si chaque enveloppe est depensee
	Money env = envelopes_sum (g_tplEnvs), after = inc - exp - env;
	char b2[400];
	if (any_envelope (g_tplEnvs))
		snprintf (b2, sizeof b2, TR ("Enveloppes des d\xC3\xA9penses : %s    Disponible apr\xC3\xA8s d\xC3\xA9penses : %s  (\xE2\x89\x88 %s / jour)"), eur (env).c_str (), eur (after).c_str (), eurd (mdbl (after) / 30).c_str ());
	else snprintf (b2, sizeof b2, "%s", TR ("Disponible apr\xC3\xA8s d\xC3\xA9penses : donnez une enveloppe aux cat\xC3\xA9gories (Cat\xC3\xA9gories et enveloppes\xE2\x80\xA6)"));
	ui_w_set_text (g_tplTotals2, (long) b2);
	char cnt[120] = "";
	if (used < all) snprintf (cnt, sizeof cnt, TR ("%d lignes utilis\xC3\xA9" "es sur %d"), used, all);
	g_tplCount = cnt;
	if (g_tplMsg && !g_tplMsgOn) ui_w_set_text (g_tplMsg, (long) (*cnt ? cnt : " "));
	ui_w_set_text (g_tplTotals, (long) b);
}
static void tpl_cats_label () { ui_w_set_text (g_tplCatsLbl, (long) join_categories (g_tplCats).c_str ()); }
static long tpl_fn (long dlg, long w, long code)
{
	(void) dlg;
	if (w == g_tplCatsBtn && code == UN_ACTIVATE)
	{
		g_gTpl.commit ();
		if (edit_categories (TR ("Cat\xC3\xA9gories du mod\xC3\xA8le"), TR ("Les colonnes des d\xC3\xA9penses courantes des mois \xC3\xA0 venir. L'enveloppe est le montant "
			"\xC3\xA0 ne pas d\xC3\xA9passer dans le mois (vide : aucune). Inser ajoute une ligne, Ctrl+Suppr la retire."), g_tplCats, g_tplEnvs, 0))
		{
			tpl_cats_label ();
			tpl_totals ();
		}
		ui_w_focus (g_gTpl.view);
		ui_view_dirty (g_gTpl.view);
	}
	ui_view_flush ();
	return 0;
}
static long tpl_tick (long) { ui_view_flush (); return 0; }
static void cmd_template ()
{
	g_gLines.cancel_edit (); g_gSpend.cancel_edit ();
	const int W = 780, H = 500, c = ctl_h ();
	long dlg = ui_dialog_begin (W, H, (long) TR ("Mod\xC3\xA8le mensuel"));
	if (!dlg) return;
	int y = 12;
	{ const char *hint = TR ("Ce mod\xC3\xA8le est recopi\xC3\xA9 \xC3\xA0 chaque \xC2\xAB Nouveau mois \xC2\xBB. Le modifier ne change pas les mois d\xC3\xA9j\xC3\xA0 cr\xC3\xA9\xC3\xA9s ; chaque mois peut ensuite \xC3\xAAtre adapt\xC3\xA9 librement. D\xC3\xA9" "cochez \xC2\xAB Utiliser \xC2\xBB pour garder une ligne sans la recopier ; les totaux du bas suivent. Montants : un calcul est permis, ex. 22*8. "
		"Une charge p\xC3\xA9riodique (ex. Eau, 240 tous les 3 mois, \xC3\xA9" "ch\xC3\xA9" "ance 3/2027) : les autres mois, sa part (80) est mise en r\xC3\xA9serve ; le mois de l'\xC3\xA9" "ch\xC3\xA9" "ance, "
		"la facture enti\xC3\xA8re et \xC2\xAB Eau (r\xC3\xA9serve) \xC2\xBB, ce qui a \xC3\xA9t\xC3\xA9 mis de c\xC3\xB4t\xC3\xA9 (160), \xC3\xA0 recevoir de l'\xC3\xA9pargne."); int hh = (int) ui_text_wrap ((long) hint, 0, 0, W - 32 - FRAME_CAP_W, 0, (long) ui.font, 14, 1); ui_label (16, y, W - 32 - FRAME_CAP_W, hh + 4, (long) hint, ULB_WRAP | ULB_DIM); y += hh + 10; }
	int l1 = text_w (TR ("Le mois commence le jour :")) + 28, l2 = text_w (TR ("Cat\xC3\xA9gories et enveloppes\xE2\x80\xA6"), 1) + 28;
	ui_label (16, y, l1, c, (long) TR ("Le mois commence le jour :"), 0);
	long num = ui_numeric (16 + l1, y, 116, c, 1, 31, g_d.tpl.startDay < 1 ? 1 : g_d.tpl.startDay > 31 ? 31 : g_d.tpl.startDay);
	g_tplCats = g_d.tpl.categories;
	g_tplEnvs = g_d.tpl.envelopes;
	g_tplEnvs.resize (g_tplCats.size (), NUL);
	g_tplCatsBtn = ui_pushbutton (16 + l1 + 132, y, l2, c, (long) TR ("Cat\xC3\xA9gories et enveloppes\xE2\x80\xA6"), 0);
	g_tplCatsLbl = ui_label (16 + l1 + 132 + l2 + 10, y, W - 32 - (l1 + 132 + l2 + 10), c, (long) " ", ULB_DIM);
	tpl_cats_label ();
	y += c + 10;
	int gh = H - y - c - 92;
	g_mTpl.lines = g_d.tpl.lines;
	g_gTpl = Grid ();
	g_gTpl.cols = {
		{ "Utiliser", 62, CK_CHECK, false, false, 0 },
		{ "Jour", 44, CK_INT, false, false, 0 },
		{ "Libell\xC3\xA9", 160, CK_TEXT, false, true, 0 },
		{ "Revenu", 90, CK_MONEY, false, false, 0 },
		{ "D\xC3\xA9pense", 90, CK_MONEY, false, false, 0 },
		{ "Ch. repas", 66, CK_CHECK, false, false, 0 },
		{ "R\xC3\xA9serve", 62, CK_CHECK, false, false, 0 },
		{ "Tous les", 58, CK_INT, false, false, 0 },
		{ "\xC3\x89" "ch\xC3\xA9" "ance", 76, CK_TEXT, false, false, 0 } };
	apply_widths (g_gTpl, g_wTpl);
	grid_create (g_gTpl, &g_mTpl);
	g_gTpl.place (16, y, W - 32, gh);
	y += gh + 6;
	g_tplTotals = ui_label (16, y, W - 32, 22, (long) " ", ULB_BOLD);
	g_tplTotals2 = ui_label (16, y + 22, W - 32, 22, (long) " ", ULB_BOLD);
	g_tplMsg = ui_label (16, y + 44, W - 32, 20, (long) " ", ULB_DIM);
	g_tplMsgOn = false;
	tpl_totals ();
	int edge = ui_dialog_button (dlg, 0, (long) TR ("Enregistrer le mod\xC3\xA8le"), 1, 0, W - 16);
	ui_dialog_button (dlg, 1, (long) TR ("Annuler"), 0, 0, edge);
	ui_dialog_cancel (dlg, 0);
	ui_dialog_timer (dlg, (long) tpl_tick, 100);
	ui_w_focus (g_gTpl.view);
	ui_view_dirty (g_gTpl.view);
	long r = ui_dialog_run (dlg, (long) tpl_fn, 0);
	bool catsChanged = false;
	if (r == 1)
	{
		g_gTpl.commit ();
		g_d.tpl.startDay = (int) ui_w_get_value (num);
		std::vector<Money> oldEnvs = g_d.tpl.envelopes;
		oldEnvs.resize (g_d.tpl.categories.size (), NUL);
		catsChanged = !g_tplCats.empty () && (g_tplCats != g_d.tpl.categories || g_tplEnvs != oldEnvs);
		if (!g_tplCats.empty ()) { g_d.tpl.categories = g_tplCats; g_d.tpl.envelopes = g_tplEnvs; }
		g_d.tpl.lines.clear ();
		for (auto &l : g_mTpl.lines) if (!(l.label.empty () && !has (l.income) && !has (l.expense))) g_d.tpl.lines.push_back (l);
		schedule_save ();
	}
	ui_dialog_end (dlg);
	drop_grid (g_gTpl);
	ui_w_focus (tab_focus ());
	refresh ();
	// le modele ne change que les mois a venir : proposer les memes categories au mois affiche
	Month *m = cur ();
	std::vector<Money> curEnvs = m ? m->envelopes : std::vector<Money> ();
	if (m) curEnvs.resize (m->categories.size (), NUL);
	if (catsChanged && m && (m->categories != g_d.tpl.categories || curEnvs != g_d.tpl.envelopes))
	{
		char q[400];
		snprintf (q, sizeof q, TR ("Les cat\xC3\xA9gories ou les enveloppes du mod\xC3\xA8le ont chang\xC3\xA9.\n\nLes appliquer aussi \xC3\xA0 \xC2\xAB %s \xC2\xBB ?\n(Les montants suivent la position des colonnes.)"), m->name.c_str ());
		if (ui_message ((long) TR ("Cat\xC3\xA9gories"), (long) q, UM_YESNO) == 1)
		{
			g_gSpend.cancel_edit ();
			set_categories (*m, g_d.tpl.categories, g_d.tpl.envelopes);
			build_spend_cols ();
			g_gSpend.clamp ();
			lay_out ();
			refresh ();
			schedule_save ();
		}
	}
}

#include "bankui.h"			// la liaison bancaire (Enable Banking)

// ---- les menus ------------------------------------------------------------------------------------------------
enum { M_NEW = 1, M_DELMONTH, M_PREV, M_NEXT, M_TPL, M_TOTPL, M_CATS, M_PERIOD, M_FOLDER, M_QUIT,
       M_PAY, M_DONE, M_UNDONE, M_INSERT, M_DELETE, M_SORT, M_TAB1, M_TAB2, M_TAB3, M_BANK, M_GRID, M_SYNC, M_BANKSET, M_RES, M_DRAW };
static void build_menu ()
{
	static char t[2048];
	snprintf (t, sizeof t,
		"MFichier\n" "I%d\tDossier des donn\xC3\xA9" "es\n" "-\n" "I%d\tQuitter\n"
		"MMois\n" "I%d\tNouveau mois\tCtrl+N\n" "I%d\tSupprimer ce mois\n" "-\n" "I%d\tMois pr\xC3\xA9" "c\xC3\xA9" "dent (Ctrl+PgPr\xC3\xA9" "c)\n" "I%d\tMois suivant (Ctrl+PgSuiv)\n" "-\n"
		"I%d\tP\xC3\xA9riode du mois\n" "I%d\tCat\xC3\xA9gories\xE2\x80\xA6\n" "I%d\tR\xC3\xA9serves\xE2\x80\xA6\tCtrl+R\n" "-\n" "I%d\tMod\xC3\xA8le\xE2\x80\xA6\tCtrl+M\n" "I%d\tCopier ce mois dans le mod\xC3\xA8le\n"
		"MLignes\n" "I%d\tEnregistrer un paiement\xE2\x80\xA6\tCtrl+P\n" "I%d\tMarquer comme pay\xC3\xA9 totalement\tCtrl+D\n" "I%d\tMarquer comme non pay\xC3\xA9\tCtrl+U\n" "I%d\tPuiser dans la r\xC3\xA9serve\xE2\x80\xA6\n" "-\n"
		"I%d\tIns\xC3\xA9rer une ligne (Inser)\n" "I%d\tSupprimer la ligne (Ctrl+Suppr)\n" "-\n" "I%d\tTrier les d\xC3\xA9penses par date\n"
		"MPr\xC3\xA9sentation\n" "I%d\tCharges\tCtrl+1\n" "I%d\tD\xC3\xA9penses courantes\tCtrl+2\n" "I%d\tSoldes et r\xC3\xA9sum\xC3\xA9\tCtrl+3\n" "-\n" "I%d\tSoldes du suivi\tCtrl+B\n" "I%d\tRetour au tableau\tCtrl+G\n"
		"MBanque\n" "I%d\tSynchroniser la banque\tF5\n" "-\n" "I%d\tR\xC3\xA9glages de la banque\xE2\x80\xA6\n",
		M_FOLDER, M_QUIT, M_NEW, M_DELMONTH, M_PREV, M_NEXT, M_PERIOD, M_CATS, M_RES, M_TPL, M_TOTPL,
		M_PAY, M_DONE, M_UNDONE, M_DRAW, M_INSERT, M_DELETE, M_SORT, M_TAB1, M_TAB2, M_TAB3, M_BANK, M_GRID, M_SYNC, M_BANKSET);
	ui_menu ((long) t);
}
static long tab_focus () { return g_tab == 0 ? g_gLines.view : g_tab == 1 ? g_gSpend.view : g_tBank; }
static void set_tab (int t)
{
	g_gLines.cancel_edit (); g_gSpend.cancel_edit ();
	g_tab = t;
	ui_w_set_value (g_seg, t);
	lay_out ();
	ui_w_focus (tab_focus ());
	if (t == 2) ui_textbox_select (g_tBank, 0, ui_w_text_len (g_tBank));
	ui_fill (0, 0, ui.w, ui.h, C_BG);
	ui_w_draw (0);
	refresh ();
	ui_update_all ();
}
static bool command (int id)
{
	Grid &g = g_tab == 0 ? g_gLines : g_gSpend;
	switch (id)
	{
	case M_QUIT: return false;
	case M_FOLDER: mkdir (DIR_, 0755); ui_assoc_open ((long) DIR_); break;
	case M_NEW: cmd_new_month (); break;
	case M_DELMONTH: cmd_delete_month (); break;
	case M_PREV: cmd_prev_next (-1); break;
	case M_NEXT: cmd_prev_next (1); break;
	case M_PERIOD: ui_w_focus (g_tStart); ui_textbox_select (g_tStart, 0, ui_w_text_len (g_tStart)); ui_w_draw (g_tStart); break;
	case M_CATS: cmd_categories (); break;
	case M_RES: cmd_reserves (); break;
	case M_TPL: cmd_template (); break;
	case M_TOTPL: cmd_month_to_template (); break;
	case M_PAY: if (g_tab != 0) set_tab (0); add_payment (); break;
	case M_DONE: if (g_tab != 0) set_tab (0); set_done (true); break;
	case M_UNDONE: if (g_tab != 0) set_tab (0); set_done (false); break;
	case M_DRAW: if (g_tab != 0) set_tab (0); draw_reserve (); break;
	case M_INSERT: if (g_tab == 0) insert_line (); else if (g_tab == 1) insert_spending (); break;
	case M_DELETE: (void) g; if (g_tab == 0) delete_line (); else if (g_tab == 1) delete_spending (); break;
	case M_SORT: if (g_tab != 1) set_tab (1); sort_spendings (); break;
	case M_TAB1: set_tab (0); break;
	case M_TAB2: set_tab (1); break;
	case M_TAB3: set_tab (2); break;
	case M_BANK: if (g_tab != 2) set_tab (2); ui_w_focus (g_tBank); ui_textbox_select (g_tBank, 0, ui_w_text_len (g_tBank)); ui_w_draw (g_tBank); break;
	case M_GRID: if (g_tab == 2) set_tab (0); else { ui_w_focus (tab_focus ()); g.dirty (); } break;
	case M_SYNC: cmd_bank_sync (); break;
	case M_BANKSET: cmd_bank_settings (); break;
	}
	return true;
}

// ---- la fenetre -------------------------------------------------------------------------------------------------
static void lay_out ()
{
	int W = g_ww, H = g_wh, c = ctl_h (), m = 10;
	int y = 8, x = m;
	// la barre du haut, hors des boutons du cadre (FRAME_CAP_W) ; le menu deroulant prend ce qui reste
	int bNewW = text_w (TR ("+ Nouveau mois"), 1) + 28, bTplW = text_w (TR ("Mod\xC3\xA8le\xE2\x80\xA6"), 1) + 28, dateW = text_w ("00/00/0000") + 22;
	int fromW = text_w (TR ("du")) + 8, toW = text_w (TR ("au")) + 8, gap = 6;
	int avail = W - 2 * m - FRAME_CAP_W;
	int ddW = avail - (bNewW + fromW + dateW + toW + dateW + bTplW + 6 * gap);
	if (ddW > 320) ddW = 320;
	if (ddW < 150) ddW = 150;
	if (g_ddWide != (ddW >= 270)) { g_ddWide = ddW >= 270; fill_month_list (); }
	ui_w_move (g_ddMonth, x, y, ddW, c); x += ddW + gap;
	ui_w_move (g_bNew, x, y, bNewW, c); x += bNewW + gap;
	ui_w_move (g_lFrom, x, y, fromW, c); x += fromW;
	ui_w_move (g_tStart, x, y, dateW, c); x += dateW + gap;
	ui_w_move (g_lTo, x, y, toW, c); x += toW;
	ui_w_move (g_tEnd, x, y, dateW, c); x += dateW + gap;
	ui_w_move (g_bTpl, x, y, bTplW, c);
	ui_w_show (g_bTpl, x + bTplW <= W - m - FRAME_CAP_W + 4);
	y += c + 8;
	int heroH = 70;
	ui_w_move (g_vHero, m, y, W - 2 * m, heroH); y += heroH + 8;
	int segW = text_w (TR ("Charges"), 1) + text_w (TR ("D\xC3\xA9penses courantes"), 1) + text_w (TR ("Soldes et r\xC3\xA9sum\xC3\xA9"), 1) + 96;
	ui_w_move (g_seg, m, y, segW, c);
	bool tab2 = cur () != 0 && g_tab == 1, tab3 = cur () != 0 && g_tab == 2;
	int bCatsW = text_w (TR ("Cat\xC3\xA9gories du mois\xE2\x80\xA6")) + 28, bSyncW = text_w (TR ("Synchroniser la banque"), 1) + 28;
	ui_w_move (g_bCats, W - m - bCatsW, y, bCatsW, c);
	ui_w_show (g_bCats, tab2);
	ui_w_move (g_bSync, W - m - bSyncW, y, bSyncW, c);
	ui_w_show (g_bSync, tab3);
	ui_w_move (g_lToday, m + segW + 14, y, W - 2 * m - segW - 14 - (tab2 ? bCatsW + 8 : tab3 ? bSyncW + 8 : 0), c);
	y += c + 6;
	int stH = 20;
	ui_w_move (g_lStatus, m, H - stH - 2, W - 2 * m, stH);
	int bottom = H - stH - 4;
	bool any = cur () != 0;
	ui_w_show (g_lEmpty, !any);
	ui_w_move (g_lEmpty, m, y + 20, W - 2 * m, 120);
	// onglet 1 : charges, la grille sur toute la hauteur
	bool t1 = any && g_tab == 0, t2 = any && g_tab == 1, t3 = any && g_tab == 2;
	int totY = bottom - 22;
	g_gLines.place (m, y, W - 2 * m, totY - y - 2);
	ui_w_move (g_lLinesTot, m, totY + 2, W - 2 * m, 20);
	long w1[] = { g_gLines.view, g_lLinesTot };
	for (long w : w1) ui_w_show (w, t1);
	// onglet 3 : soldes et resume -- les soldes a saisir, puis Budget initial / Prevision / Reel
	int inY = y + 4;
	int sumH = bottom - (inY + c + 12);
	if (sumH > 4 * 34) sumH = 4 * 34;
	int ix = m;
	int lb = text_w (TR ("Solde banque :"), 1) + 8, lm = text_w (TR ("Ch. repas :"), 1) + 8, lc = text_w (TR ("Jours couverts :")) + 8;
	ui_w_move (g_lBank, ix, inY, lb, c); ix += lb;
	ui_w_move (g_tBank, ix, inY, 104, c); ix += 104 + 14;
	ui_w_move (g_lMeal, ix, inY, lm, c); ix += lm;
	ui_w_move (g_tMeal, ix, inY, 96, c); ix += 96 + 14;
	ui_w_move (g_lCovered, ix, inY, lc, c); ix += lc;
	ui_w_move (g_nCovered, ix, inY, 116, c);
	ui_w_move (g_vSum, m, inY + c + 12, W - 2 * m, sumH);
	ui_w_show (g_lToday, any);
	long w3[] = { g_lBank, g_tBank, g_lMeal, g_tMeal, g_lCovered, g_nCovered, g_vSum };
	for (long w : w3) ui_w_show (w, t3);
	// onglet 2 : depenses courantes
	// la grille (avec sa ligne des sommes), puis le total general et la moyenne par jour
	int sumY = bottom - 2 * c - 6;
	g_gSpend.place (m, y, W - 2 * m, sumY - 6 - y);
	int lw = text_w (TR ("Moyenne / jour :"), 1) + 10, tbw = 120;
	ui_w_move (g_lSpendTot, m, sumY, lw, c);
	ui_w_move (g_tSpendTot, m + lw, sumY, tbw, c);
	ui_w_move (g_lSpendAvg, m, sumY + c + 4, lw, c);
	ui_w_move (g_tSpendAvg, m + lw, sumY + c + 4, tbw, c);
	ui_w_move (g_lSpendNote, m + lw + tbw + 10, sumY + c + 4, W - 2 * m - lw - tbw - 10, c);
	ui_w_move (g_lReserves, m + lw + tbw + 10, sumY, W - 2 * m - lw - tbw - 10, c);
	long w2[] = { g_gSpend.view, g_lSpendTot, g_tSpendTot, g_lSpendAvg, g_tSpendAvg, g_lSpendNote, g_lReserves };
	for (long w : w2) ui_w_show (w, t2);
	ui_w_show (g_seg, any);
}
static void repaint ()
{
	ui_fill (0, 0, ui.w, ui.h, C_BG);
	lay_out ();
	ui_w_draw (0);
	refresh ();
	ui_update_all ();
}
static void on_resize (long w, long h) { g_ww = (int) w; g_wh = (int) h; repaint (); }

static long g_lastFocus;
static void control (long w, long code)
{
	if (w == g_bNew && code == UN_ACTIVATE) cmd_new_month ();
	else if (w == g_bTpl && code == UN_ACTIVATE) cmd_template ();
	else if (w == g_bCats && code == UN_ACTIVATE) cmd_categories ();
	else if (w == g_bSync && code == UN_ACTIVATE) cmd_bank_sync ();
	else if (w == g_ddMonth && code == UN_CHANGE)
	{
		long k = ui_w_get_value (g_ddMonth);
		if (k >= 0 && k < (long) g_order.size () && g_order[(size_t) k] != g_cur) load_month (g_order[(size_t) k]);
	}
	else if (w == g_seg && code == UN_CHANGE) set_tab ((int) ui_w_get_value (g_seg));
	else if (w == g_nCovered && code == UN_CHANGE)
	{
		Month *m = cur ();
		if (m) { m->coveredDays = (int) ui_w_get_value (g_nCovered); refresh (); schedule_save (); }
	}
	else if ((w == g_tBank || w == g_tMeal || w == g_tStart || w == g_tEnd) && code == UN_ACTIVATE)
	{
		if (check_field (w))
		{
			// Entree : au champ suivant, comme une saisie de formulaire
			if (w == g_tBank) { ui_w_focus (g_tMeal); ui_textbox_select (g_tMeal, 0, ui_w_text_len (g_tMeal)); }
			else if (w == g_tMeal) ui_w_focus (g_nCovered);
			else if (w == g_tStart) { ui_w_focus (g_tEnd); ui_textbox_select (g_tEnd, 0, ui_w_text_len (g_tEnd)); }
			else ui_w_focus (g_gLines.view);
			g_lastFocus = ui_w_get_focus ();
		}
	}
}

int main (int argc, char **argv)
{
	if (!uikit_open (&ui)) return 1;
	{ char lang[80]; snprintf (lang, sizeof lang, "/apps/budget.app/lang-%s.txt", (const char *) ui_lang ()); ui_tr_load ((long) lang); }
	s_jet = (const unsigned *) ui_tokens ();
	g_today = (int) (local_seconds () / 86400);
	const char *wantMonth = 0;
	// --today AAAA-MM-JJ (essais), --month "Novembre 2026" : le mois montre au depart
	for (int i = 1; i + 1 < argc; i++)
	{
		int y, mo, d;
		if (!strcmp (argv[i], "--today") && sscanf (argv[i + 1], "%d-%d-%d", &y, &mo, &d) == 3) g_today = day_number (y, mo, d);
		if (!strcmp (argv[i], "--month")) wantMonth = argv[i + 1];
		if (!strcmp (argv[i], "--bank-api")) g_bkApi = argv[i + 1];
	}
	for (int i = 1; i < argc; i++) if (!strcmp (argv[i], "--bank-follow")) g_bkFollow = true;	// (essais)
	// les donnees : un fichier illisible n'est jamais touche
	{
		std::string t;
		FILE *f = fopen (FILE_, "rb");
		if (f)
		{
			char b[8192]; size_t n;
			while ((n = fread (b, 1, sizeof b, f)) > 0) t.append (b, n);
			fclose (f);
			std::string err;
			if (!budget_parse (t.data (), t.size (), g_d, &err))
			{
				ui_window_ex (-1, -1, 420, 200, (long) "Budget mensuel", 0);
				char m[600];
				snprintf (m, sizeof m, TR ("Impossible de lire le fichier de donn\xC3\xA9" "es :\n%s\n\n%s\n\nLe fichier n'a pas \xC3\xA9t\xC3\xA9 modifi\xC3\xA9. Vous pouvez restaurer une copie depuis le dossier \xC2\xAB sauvegardes \xC2\xBB."), FILE_, err.c_str ());
				ui_message ((long) "Budget", (long) m, UM_OK);
				return 1;
			}
		}
	}
	conf_load ();
	bk_load ();
	long scr[4] = { 1024, 768, 0, 0 };
	ui_screen ((long) scr);
	int w = (int) scr[0] - 16, h = (int) (scr[1] - scr[2] - scr[3] - 16);
	if (w > 1100) w = 1100;
	if (h > 760) h = 760;
	if (ui_window_ex (-1, -1, w, h, (long) "Budget mensuel", WF_RESIZABLE) <= 0) return 1;
	ui_min_size (MIN_W, MIN_H);
	if (scr[0] <= 1024) ui_maximize ();			// (le PocketTerm : 800 x 600, toute la place)
	g_ww = (int) ui.w; g_wh = (int) ui.h;

	int c = ctl_h ();
	g_ddMonth = ui_dropdown (0, 0, 236, c, (long) "");
	g_bNew = ui_pushbutton (0, 0, 128, c, (long) TR ("+ Nouveau mois"), UB_DEFAULT);
	g_lFrom = ui_label (0, 0, 22, c, (long) TR ("du"), ULB_DIM);
	g_tStart = ui_textbox (0, 0, 96, c, 0);
	g_lTo = ui_label (0, 0, 20, c, (long) TR ("au"), ULB_DIM);
	g_tEnd = ui_textbox (0, 0, 96, c, 0);
	g_bTpl = ui_pushbutton (0, 0, 120, c, (long) TR ("Mod\xC3\xA8le\xE2\x80\xA6"), 0);
	g_bCats = ui_pushbutton (0, 0, 160, c, (long) TR ("Cat\xC3\xA9gories du mois\xE2\x80\xA6"), 0);
	g_bSync = ui_pushbutton (0, 0, 200, c, (long) TR ("Synchroniser la banque"), 0);
	ui_w_tip (g_bSync, (long) TR ("Le solde r\xC3\xA9" "el et les nouvelles op\xC3\xA9rations de la banque (F5)"));
	g_vHero = ui_view (0, 0, 10, 10, 0);
	ui_view_on (g_vHero, (long) hero_paint, 0, 0, 0);
	g_seg = ui_segmented (0, 0, 360, c, (long) TR ("Charges|D\xC3\xA9penses courantes|Soldes et r\xC3\xA9sum\xC3\xA9"));
	g_lEmpty = ui_label (0, 0, 10, 10, (long) TR ("Aucun mois pour l'instant.\n\nRemplissez d'abord le \xC2\xAB Mod\xC3\xA8le \xC2\xBB (revenus et charges r\xC3\xA9" "currents), puis \xC2\xAB + Nouveau mois \xC2\xBB (Ctrl+N)."), ULB_CENTER | ULB_WRAP | ULB_DIM);
	build_lines_cols ();
	grid_create (g_gLines, &g_mLines);
	g_lLinesTot = ui_label (0, 0, 10, 20, (long) " ", ULB_BOLD);
	g_lBank = ui_label (0, 0, 98, c, (long) TR ("Solde banque :"), ULB_BOLD);
	g_tBank = ui_textbox (0, 0, 100, c, UTF_RIGHT);
	g_lMeal = ui_label (0, 0, 72, c, (long) TR ("Ch. repas :"), ULB_BOLD);
	g_tMeal = ui_textbox (0, 0, 92, c, UTF_RIGHT);
	g_lCovered = ui_label (0, 0, 108, c, (long) TR ("Jours couverts :"), 0);
	g_nCovered = ui_numeric (0, 0, 84, c, 0, 31, 0);
	g_lToday = ui_label (0, 0, 10, c, (long) " ", ULB_DIM);
	g_vSum = ui_view (0, 0, 10, 10, 0);
	ui_view_on (g_vSum, (long) sum_paint, 0, 0, 0);
	grid_create (g_gSpend, &g_mSpend);
	g_lSpendTot = ui_label (0, 0, 10, c, (long) TR ("Total g\xC3\xA9n\xC3\xA9ral :"), ULB_BOLD);
	g_tSpendTot = ui_textbox (0, 0, 120, c, UTF_RIGHT | UTF_READONLY);
	g_lSpendAvg = ui_label (0, 0, 10, c, (long) TR ("Moyenne / jour :"), ULB_BOLD);
	g_tSpendAvg = ui_textbox (0, 0, 120, c, UTF_RIGHT | UTF_READONLY);
	g_lSpendNote = ui_label (0, 0, 10, c, (long) " ", ULB_DIM);
	g_lReserves = ui_label (0, 0, 10, c, (long) " ", ULB_BOLD);
	g_lStatus = ui_label (0, 0, 10, 20, (long) " ", ULB_DIM);
	ui_w_tip (g_tBank, (long) TR ("Ce que vous avez r\xC3\xA9" "ellement sur le compte aujourd'hui"));
	ui_w_tip (g_nCovered, (long) TR ("Jours d\xC3\xA9j\xC3\xA0 couverts par des courses faites \xC3\xA0 l'avance"));
	ui_on_resize ((long) on_resize, 0);
	build_menu ();

	// le mois de depart : le dernier, comme sous Windows (ou celui de --month)
	int start = last_month ();
	if (wantMonth) for (int i = 0; i < (int) g_d.months.size (); i++) if (!strncasecmp (g_d.months[(size_t) i].name.c_str (), wantMonth, strlen (wantMonth))) { start = i; break; }
	load_month (start);
	{ char b[200]; snprintf (b, sizeof b, TR ("Donn\xC3\xA9" "es : %s"), FILE_); status (b); }
	ui_w_focus (cur () ? g_gLines.view : g_bNew);
	repaint ();
	g_lastFocus = ui_w_get_focus ();

	bool run = true;
	while (run)
	{
		long t = ui_event (g_dirty ? 100 : 300);
		if (t == WEV_CLOSE) break;
		if (t == WEV_MENU) run = command ((int) ui_ev_field (&ui, EV_CODE));
		else if (t > 0)
		{
			bool press = t == WEV_KEY && ui_ev_field (&ui, EV_KIND) != 0;
			long code = 0, taken = 0;
			long w2 = uikit_w_event (&code, &taken);
			if (code) control (w2, code);
			if (press && !taken)
			{
				int hid = ui_ev_field (&ui, EV_CODE), mods = ui_ev_field (&ui, EV_MODS);
				long id = ui_menu_key (0);
				if (id >= 0) run = command ((int) id);
				else if (mods & UI_MOD_CTRL)
				{
					if (hid == K_PGUP) cmd_prev_next (-1);
					else if (hid == K_PGDN) cmd_prev_next (1);
					else if (hid == 0x1E) set_tab (0);		// (Ctrl+1, Ctrl+2 : au cas ou le menu ne les prend pas)
					else if (hid == 0x1F) set_tab (1);
					else if (hid == 0x20) set_tab (2);
				}
			}
			// un champ quitte : sa valeur relue (refusee : il garde le focus)
			long f = ui_w_get_focus ();
			if (f != g_lastFocus)
			{
				long was = g_lastFocus;
				g_lastFocus = f;
				if ((was == g_tBank || was == g_tMeal || was == g_tStart || was == g_tEnd) && !check_field (was)) { ui_w_focus (was); g_lastFocus = was; }
				ui_view_dirty (g_gLines.view); ui_view_dirty (g_gSpend.view);
			}
		}
		else ui_w_idle ();
		if (g_dirty && ticks_ms () - g_lastChange >= SAVE_DELAY) save_now ();
		ui_view_flush ();
	}
	g_gLines.commit (); g_gSpend.commit ();
	long f = ui_w_get_focus ();
	if (f == g_tBank || f == g_tMeal || f == g_tStart || f == g_tEnd) check_field (f);
	if (g_dirty) save_now ();
	return 0;
}
