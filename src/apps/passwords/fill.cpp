//
// fill.cpp -- Mots de passe : la petite fenêtre qui remplit. Ctrl+Alt+P dans n'importe quel programme : Elegant retient sa
// fenêtre et nous lance ; la fiche choisie est tapée dedans par Elegant (WS_OP_FILL, src/sys/elegant/fill.c), sans passer
// par le presse-papiers.
//
#include "app.h"
#include "../../lib/keyvault/keyvault.h"
#include <algorithm>
#include <atomic>
#include <string.h>
#include <thread>
#include <unistd.h>
using namespace pw;

enum { W = 480, H = 440, OP_FILL = 43, WS_CALL = 0x51, F_READ = 0, F_TYPE, F_RAISE, F_END };
enum { K_ENTER = 0x28, K_ESC = 0x29, K_DOWN = 0x51, K_UP = 0x52, K_PADENTER = 0x58 };

long g_fill;
static bool s_wasOpen;
static long s_head, s_find, s_list, s_both, s_user, s_pass, s_pw, s_go, s_hint;
static std::string s_title, s_prog, s_note;
static std::vector<std::string> s_ids;
static std::atomic<bool> s_failed;

static long ws_fill (long what, const std::string &data, unsigned long *m)
{
	memset (m, 0, 512);
	m[0] = OP_FILL;
	m[1] = (unsigned long) what;
	*(unsigned *) ((char *) m + 40) = (unsigned) data.size ();
	memcpy ((char *) m + 48, data.data (), data.size ());
	return KV_SYSCALL (WS_CALL, m, 0);
}
static bool read_target ()
{
	unsigned long m[64];
	if (ws_fill (F_READ, "", m) < 0 || (long) m[1] == getpid ()) return false;
	char *d = (char *) m + 48;
	d[119] = d[247] = 0;
	s_title = d;
	s_prog = d + 120;
	size_t a = s_prog.rfind (".app/");			// « /apps/jet.app/main » : jet ; sinon le nom du fichier
	if (a != std::string::npos) s_prog.erase (a);
	a = s_prog.rfind ('/');
	if (a != std::string::npos) s_prog.erase (0, a + 1);
	return true;
}

// tape t (dans un fil : le programme visé lit à son rythme), puis oublie la fenêtre
static void type_in (std::string t)
{
	unsigned long m[64];
	ws_fill (F_RAISE, "", m);
	usleep (200000);					// (elle reprend le clavier, et la touche Entrée est relâchée)
	bool ok = true;
	for (size_t i = 0; ok && i < t.size ();)
	{
		size_t n = std::min<size_t> (12, t.size () - i);
		while (i + n < t.size () && ((unsigned char) t[i + n] & 0xC0) == 0x80) n--;	// (caractères entiers)
		long r = -11;
		std::string part = t.substr (i, n);
		for (int k = 0; r == -11 && k < 250; k++) { r = ws_fill (F_TYPE, part, m); if (r == -11) usleep (20000); }
		wipe (part);
		ok = r >= 0;
		bool tab = t.find ('\t', i) < i + n;
		i += n;
		if (tab) usleep (60000);			// (le champ suivant prend le clavier)
	}
	ws_fill (F_END, "", m);
	explicit_bzero (m, sizeof m);
	wipe (t);
	if (!ok) s_failed = true;
}
bool fillFailed () { return s_failed.exchange (false); }

static Entry *chosen ()
{
	long r = ui_w_get_value (s_list);
	return r >= 0 && r < (long) s_ids.size () ? g_vault.find (s_ids[(size_t) r]) : nullptr;
}
// la fiche a-t-elle l'air d'être celle de cette fenêtre ? (son titre, ou le nom du site, dans le titre de la fenêtre)
static bool fits (const Entry &e, const std::string &window)
{
	std::string t = lower (e.title), u = lower (e.url);
	if (t.size () > 2 && window.find (t) != std::string::npos) return true;
	size_t a = u.find ("://");
	if (a != std::string::npos) u.erase (0, a + 3);
	u = u.substr (0, u.find_first_of ("/:?#"));
	a = u.rfind ('.');
	if (a == std::string::npos) return false;
	u.erase (a);
	a = u.rfind ('.');
	if (a != std::string::npos) u.erase (0, a + 1);
	return u.size () > 2 && window.find (u) != std::string::npos;
}
static void fill_list ()
{
	std::string q = lower ((const char *) ui_w_get_text (s_find)), win = lower (s_title);
	struct Row { int rank; std::string key; const Entry *e; };
	std::vector<Row> rows;
	for (auto &e : g_vault.items)
	{
		if (e.deleted || (e.user.empty () && e.pass.empty ())) continue;
		std::string all = lower (e.title + "\n" + e.user + "\n" + e.url + "\n" + e.cat);
		bool ok = true;
		for (size_t i = 0; ok && i < q.size ();)
		{
			size_t n = std::min (q.find (' ', i), q.size ());
			ok = n == i || all.find (q.substr (i, n - i)) != std::string::npos;
			i = n + 1;
		}
		if (ok) rows.push_back ({ fits (e, win) ? 0 : e.fav ? 1 : 2, lower (e.title), &e });
	}
	std::sort (rows.begin (), rows.end (), [] (const Row &a, const Row &b) { return a.rank != b.rank ? a.rank < b.rank : a.key != b.key ? a.key < b.key : a.e->id < b.e->id; });
	s_ids.clear ();
	ui_list_clear (s_list);
	for (auto &r : rows)
	{
		std::string line = (r.e->fav ? "★ " : "") + r.e->title + "\t" + r.e->user;
		int tabs = 0;
		for (char &c : line) if ((unsigned char) c < 32 && (c != '\t' || tabs++)) c = ' ';
		ui_list_add (s_list, (long) line.c_str (), 0);
		s_ids.push_back (r.e->id);
	}
	ui_w_set_value (s_list, rows.empty () ? -1 : 0);
	ui_w_draw (s_list);
}

static void head_paint (long, long w, long h)
{
	long bold = ui_font_get (UFN_BOLD), sans = ui_font_get (UFN_SANS);
	ui_fill (0, 0, w, h, jet (TJ_FACE));
	unsigned acc = jet (TJ_ACCENT);
	ui_rbox (16, 14, 36, 36, 10, ui_mix (acc, 0xFFFFFF, 30), acc);
	ui_glyph ((long) "glyph-lock", 25, 23, 18, jet (TJ_ACCENT_INK));
	std::string t = s_prog.empty () ? s_title : s_title.empty () ? s_prog : s_title + " (" + s_prog + ")";
	ui_text ((long) TR ("Remplir dans"), 64, 28, jet (TJ_TEXT2), 12, sans, 0);
	ui_text_fit ((long) t.c_str (), 64, 47, jet (TJ_TEXT1), 15, bold, w - 64 - 16 - FRAME_CAP_W);
}
static void hint_paint (long, long w, long h)
{
	ui_fill (0, 0, w, h, jet (TJ_FACE));
	std::string t = !s_note.empty () ? s_note : vaultOpen () ? TR ("Entrée : le mot de passe. Maj+Entrée : l'identifiant. Ctrl+Entrée : l'identifiant, Tab, puis le mot de passe.") : TR ("Entrez le mot de passe de votre session.");
	ui_text_wrap ((long) t.c_str (), 0, 0, w, jet (s_note.empty () ? TJ_TEXT2 : TJ_DANGER), ui_font_get (UFN_SANS), 12, 0);
}
static void layout (long w, long h)
{
	bool open = s_wasOpen = vaultOpen (), pw = accountHasPassword ();
	ui_fill (0, 0, w, h, jet (TJ_FACE));
	for (long x : { s_find, s_list, s_both, s_user, s_pass }) ui_w_show (x, open);
	ui_w_show (s_go, !open);
	ui_w_show (s_pw, !open && pw);
	ui_w_move (s_head, 0, 0, w, 62);
	ui_w_move (s_find, 16, 68, w - 32, 32);
	ui_w_move (s_list, 16, 108, w - 32, h - 108 - 100);
	ui_w_move (s_hint, 16, open ? h - 90 : 78, w - 32, 36);
	ui_w_move (s_pw, 16, 122, w - 32, 34);
	ui_w_move (s_go, w - 16 - 120, 168, 120, 34);
	long x = w - 16;
	for (long b : { s_pass, s_user, s_both })
	{
		long bw = ui_text_width (ui_w_get_text (b), 14, ui_font_get (UFN_BOLD)) + 24;
		x -= bw;
		ui_w_move (b, x, h - 46, bw, 32);
		x -= 8;
	}
	for (long v : { s_head, s_hint }) ui_view_dirty (v);
	ui_w_draw (0);
	ui_update_all ();
	ui_w_focus (open ? s_find : pw ? s_pw : s_go);
}
void fillTheme () { if (g_fill) { ui_window_use (g_fill); layout (ui.w, ui.h); } }

void fillShow ()
{
	s_note.clear ();
	bool target = read_target ();
	if (g_fill) { ui_window_use (g_fill); if (target && vaultOpen ()) fill_list (); layout (ui.w, ui.h); ui_raise (g_fill); return; }
	if (!target)
	{
		showMain ();
		ui_message ((long) TR ("Remplir un champ"), (long) TR ("Placez-vous d'abord dans le champ à remplir, dans n'importe quel programme, puis faites Ctrl+Alt+P : la fiche choisie y sera tapée, sans passer par le presse-papiers."), UM_OK);
		return;
	}
	g_fill = ui_window_ex (-1, -1, W, H, (long) TR ("Remplir un champ"), 0);
	if (g_fill <= 0) { g_fill = 0; return; }
	s_head = ui_view (0, 0, 10, 10, 0);
	ui_view_on (s_head, (long) head_paint, 0, 0, 0);
	s_hint = ui_view (0, 0, 10, 10, 0);
	ui_view_on (s_hint, (long) hint_paint, 0, 0, 0);
	s_find = ui_textbox (0, 0, 10, 10, 0);
	ui_textbox_hint (s_find, (long) TR ("Rechercher"));
	s_list = ui_list (0, 0, 10, 10, UL_STRIPES | UL_NOSORT);
	ui_list_column (s_list, (long) TR ("Titre"), 200, 0);
	ui_list_column (s_list, (long) TR ("Identifiant"), 220, 0);
	s_both = ui_pushbutton (0, 0, 10, 10, (long) TR ("Les deux"), 0);
	s_user = ui_pushbutton (0, 0, 10, 10, (long) TR ("Identifiant"), 0);
	s_pass = ui_pushbutton (0, 0, 10, 10, (long) TR ("Mot de passe"), UB_DEFAULT);
	s_pw = ui_textbox (0, 0, 10, 10, UTF_PASSWORD);
	ui_textbox_hint (s_pw, (long) TR ("Mot de passe de la session"));
	s_go = ui_pushbutton (0, 0, 10, 10, (long) TR ("Ouvrir"), UB_DEFAULT);
	if (vaultOpen ()) fill_list ();
	layout (ui.w, ui.h);
}
static void close_window ()
{
	if (!g_fill) return;
	ui_window_use (g_fill);
	ui_w_set_text (s_pw, (long) "");
	ui_list_clear (s_list);
	s_ids.clear ();
	ui_window_close (g_fill);
	g_fill = 0;
	if (g_main) ui_window_use (g_main);
}
void fillHide ()
{
	unsigned long m[64];
	if (g_fill) ws_fill (F_RAISE, "", m);			// (on revient où l'on était)
	close_window ();
	ws_fill (F_END, "", m);
}

enum { PASS = 1, USER, BOTH };
static void fill (int what)
{
	Entry *e = chosen ();
	if (!e) return;
	std::string t = what == PASS ? e->pass : what == USER ? e->user : e->user + "\t" + e->pass;
	if ((what != USER && e->pass.empty ()) || (what != PASS && e->user.empty ()))
	{
		s_note = e->pass.empty () && what != USER ? TR ("Cette fiche n'a pas de mot de passe.") : TR ("Cette fiche n'a pas d'identifiant.");
		ui_view_dirty (s_hint);
		wipe (t);
		return;
	}
	close_window ();
	std::thread (type_in, t).detach ();
	wipe (t);
}
static void unlock ()
{
	std::string p = accountHasPassword () ? (const char *) ui_w_get_text (s_pw) : "";
	if (p.empty () && accountHasPassword ()) return;
	ui_w_set_text (s_pw, (long) "");
	Unlock u = unlockVault (p);
	wipe (p);
	if (u == U_OK)
	{
		vaultOpened (u);
		ui_window_use (g_fill);
		s_note.clear ();
		fill_list ();
	}
	else if (u == U_WRONG) s_note = TR ("Ce n'est pas le mot de passe de la session.");
	else if (u == U_WAIT) s_note = TR ("Trop d'essais : attendez un peu avant de recommencer.");
	else if (u == U_CANCELLED) s_note = TR ("Demande annulée.");
	else if (u == U_NO_KEYVAULT) s_note = TR ("Le coffre de Korin (service keyvault) ne répond pas.");
	else { fillHide (); vaultOpened (u); return; }		// (premier usage, clé perdue : c'est l'affaire de l'app)
	layout (ui.w, ui.h);
}

void fillEvent (long t)
{
	if (s_wasOpen != vaultOpen ()) { ui_window_use (g_fill); if (vaultOpen ()) fill_list (); layout (ui.w, ui.h); }
	if (t <= 0) return;
	if (t == WEV_KEY && ui_ev_field (&ui, EV_KIND))
	{
		long k = ui_ev_field (&ui, EV_CODE), mods = ui_ev_field (&ui, EV_MODS);
		if (k == K_ESC) { fillHide (); return; }
		if (s_wasOpen && (k == K_UP || k == K_DOWN) && !s_ids.empty ())
		{
			long r = ui_w_get_value (s_list) + (k == K_DOWN ? 1 : -1);
			ui_w_set_value (s_list, std::max (0L, std::min ((long) s_ids.size () - 1, r)));
			ui_w_draw (s_list);
			return;
		}
		if (s_wasOpen && (k == K_ENTER || k == K_PADENTER)) { fill (mods & 0x11 ? BOTH : mods & 0x22 ? USER : PASS); return; }
	}
	long code = 0, taken = 0, wd = uikit_w_event (&code, &taken);
	if (!code) return;
	if (wd == s_find && code == UN_CHANGE) { s_note.clear (); ui_view_dirty (s_hint); fill_list (); }
	else if ((wd == s_go || wd == s_pw) && code == UN_ACTIVATE) unlock ();
	else if (code == UN_ACTIVATE) fill (wd == s_user ? USER : wd == s_both ? BOTH : PASS);
}
