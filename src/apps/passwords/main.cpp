//
// Mots de passe -- les identifiants et mots de passe du compte, chiffrés par une clé que garde le coffre de Korin (keyvault).
// Le fichier et son chiffrement : vault.h ; le coffre et les enregistrements : guard.cpp ; ici, la fenêtre : les catégories,
// la liste, la fiche, et l'écran verrouillé. docs/MOTS-DE-PASSE.md.
//
//   passwords [sauvegarde.kpw]
//   passwords --fill		(Elegant, Ctrl+Alt+P) la petite fenêtre qui remplit : fill.cpp
//
#include "app.h"
#include "../../lib/keyvault/clipsecret.h"
#include <algorithm>
#include <map>
#include <stdarg.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
using namespace pw;

struct ui_vars ui;
Vault g_vault;

enum { BAR = 50, FOOT = 26, SIDE = 184, DAY = 86400, TRASH_DAYS = 30 };
enum { V_ALL, V_STAR, V_CHECK, V_TRASH, V_CAT };		// ce que montre la liste ; V_CAT + n : une catégorie
enum { C_NEW = 1, C_BACKUP, C_RESTORE, C_LOCK, C_PREFS, C_RESCUE, C_EDIT = 20, C_DUP, C_TRASH, C_STAR, C_HISTORY, C_COPYPASS, C_COPYUSER, C_COPYURL, C_OPENURL, C_EMPTY,
	C_GENERATE = 40, C_FIND, C_ALL, C_CHECK, C_UNTRASH, C_FILL };

static const unsigned *s_jet;
static bool s_open, s_reveal, s_hasPassword;
static u64 s_input, s_sayAt, s_revealAt;
static std::string s_say, s_id, s_file, s_note;			// s_id : la fiche choisie
static int s_view, s_clicked;
static long s_bar, s_new, s_edit, s_gen, s_lockb, s_find, s_side, s_list, s_card, s_foot, s_gate, s_pw, s_go;
static std::vector<int> s_rows;					// les fiches de la liste (rangs dans g_vault.items)
static std::vector<std::string> s_cats;
static std::map<std::string, int> s_uses;			// combien de fiches ont ce mot de passe

// ---- les aides ----------------------------------------------------------------------------------------------------------------------------

static u64 nowMs () { struct timespec t; clock_gettime (CLOCK_MONOTONIC, &t); return (u64) t.tv_sec * 1000 + (u64) t.tv_nsec / 1000000; }
unsigned jet (int tj) { return s_jet[tj / 4] & 0xFFFFFF; }
std::string fmt (const char *f, ...)
{
	char b[1024];
	va_list a;
	va_start (a, f);
	vsnprintf (b, sizeof b, f, a);
	va_end (a);
	return b;
}
void say (const std::string &s) { s_say = s; s_sayAt = nowMs (); if (g_main) ui_view_dirty (s_foot); }
void touch () { s_input = nowMs (); }
bool idle () { return s_open && g_vault.prefs.lockMinutes && nowMs () - s_input > (u64) g_vault.prefs.lockMinutes * 60000; }
void saveVault () { guardSave (g_vault); }
const char *strengthName (int l)
{
	static const char *const n[] = { "Très faible", "Faible", "Moyen", "Bon", "Excellent" };
	return TR (n[l]);
}
unsigned strengthInk (int l) { return jet (l < 2 ? TJ_DANGER : l == 2 ? TJ_WARNING : TJ_SUCCESS); }
void strengthBar (int x, int y, int w, double bits)
{
	int l = strengthLevel (bits), sw = (w - 16) / 5;
	for (int i = 0; i < 5; i++) { unsigned c = bits > 0 && i <= l ? strengthInk (l) : jet (TJ_SUNKEN); ui_rbox (x + i * (sw + 4), y, sw, 6, 3, c, c); }
	if (bits > 0) ui_text ((long) fmt (TR ("%s (environ %d bits)"), strengthName (l), (int) bits).c_str (), x, y + 22, jet (TJ_TEXT2), 12, ui_font_get (UFN_SANS), 0);
}
static std::string dateOf (u64 e)
{
	time_t t = (time_t) e;
	struct tm m;
	localtime_r (&t, &m);
	return fmt (TR ("%02d/%02d/%04d"), m.tm_mday, m.tm_mon + 1, m.tm_year + 1900);
}

// la copie d'un secret ; un clipd d'avant n'a pas CLIP_SECRET : une copie ordinaire, retirée de l'historique après le délai
static long s_plainId;
static u64 s_plainUntil, s_copyUntil;
static std::string s_copyWhat;
static void plain_drop ()
{
	if (!s_plainId) return;
	unsigned long m[64] = { 6, (unsigned long) s_plainId };	// CLIP_DELETE
	long c = KV_SYSCALL (KV_SVC_OPEN, "clipboard", 1000);
	if (c >= 0) KV_SYSCALL (KV_SVC_CALL, c, m);
	s_plainId = 0;
}
void secretCopy (const std::string &s, const char *what)
{
	if (s.empty ()) return;
	int sec = g_vault.prefs.clipSeconds;
	plain_drop ();
	if (clip_secret (s.data (), (long) s.size (), sec) < 0)
	{
		s_plainId = ui_clip_put ((long) "text", (long) s.data (), (long) s.size (), 0);
		s_plainUntil = nowMs () + (u64) sec * 1000;
	}
	s_copyWhat = what;
	s_copyUntil = nowMs () + (u64) sec * 1000;
	ui_view_dirty (s_foot);
}

// ---- ce que montrent les listes -----------------------------------------------------------------------------------------------------------------

static Entry *current () { return s_id.empty () ? nullptr : g_vault.find (s_id); }
static bool to_check (const Entry &e)
{
	return !e.deleted && !e.pass.empty () && (strengthLevel (strengthBits (e.pass)) < 2 || s_uses[e.pass] > 1);
}
static bool in_view (const Entry &e, int v)
{
	if (v == V_TRASH) return e.deleted;
	if (e.deleted) return false;
	return v == V_ALL || (v == V_STAR && e.fav) || (v == V_CHECK && to_check (e)) || (v >= V_CAT && v - V_CAT < (int) s_cats.size () && e.cat == s_cats[(size_t) (v - V_CAT)]);
}
static void fill_side ()
{
	std::string cat = s_view >= V_CAT && s_view - V_CAT < (int) s_cats.size () ? s_cats[(size_t) (s_view - V_CAT)] : "";
	s_cats = g_vault.categories ();
	if (s_view >= V_CAT)
	{						// (la même catégorie qu'avant, ou tout si elle a disparu)
		auto i = std::find (s_cats.begin (), s_cats.end (), cat);
		s_view = i == s_cats.end () ? (int) V_ALL : V_CAT + (int) (i - s_cats.begin ());
	}
	for (auto &u : s_uses) wipe (const_cast<std::string &> (u.first));
	s_uses.clear ();
	for (auto &e : g_vault.items) if (!e.deleted && !e.pass.empty ()) s_uses[e.pass]++;
	ui_list_clear (s_side);
	for (int v = 0; v < V_CAT + (int) s_cats.size (); v++)
	{
		int n = 0;
		for (auto &e : g_vault.items) n += in_view (e, v);
		const char *names[] = { TR ("Toutes les fiches"), TR ("Favoris"), TR ("À revoir"), TR ("Corbeille") };
		std::string name = v < V_CAT ? names[v] : s_cats[(size_t) (v - V_CAT)];
		for (char &c : name) if (c == '\t') c = ' ';
		ui_list_add (s_side, (long) (name + "\t" + (n ? std::to_string (n) : "")).c_str (), 0);
	}
	ui_w_set_value (s_side, s_view);
	ui_w_draw (s_side);
}
static void fill_list ()
{
	std::vector<std::string> words;
	std::string q = lower ((const char *) ui_w_get_text (s_find)), w;
	for (char c : q + " ") if (c == ' ') { if (!w.empty ()) words.push_back (w); w.clear (); } else w += c;
	s_rows.clear ();
	for (size_t i = 0; i < g_vault.items.size (); i++)
	{
		Entry &e = g_vault.items[i];
		if (!in_view (e, words.empty () || s_view == V_TRASH ? s_view : (int) V_ALL)) continue;	// (une recherche regarde partout)
		std::string all = words.empty () ? "" : lower (e.title + "\n" + e.user + "\n" + e.url + "\n" + e.cat + "\n" + e.notes);
		bool ok = true;
		for (auto &x : words) ok = ok && all.find (x) != std::string::npos;
		wipe (all);
		if (ok) s_rows.push_back ((int) i);
	}
	std::sort (s_rows.begin (), s_rows.end (), [] (int a, int b) {
		std::string x = lower (g_vault.items[(size_t) a].title), y = lower (g_vault.items[(size_t) b].title);
		return x != y ? x < y : a < b;
	});
	ui_list_clear (s_list);
	int at = -1;
	for (size_t r = 0; r < s_rows.size (); r++)
	{
		Entry &e = g_vault.items[(size_t) s_rows[r]];
		std::string line = (e.fav ? "★ " : "") + e.title + "\t" + e.user;
		int tabs = 0;
		for (char &c : line) if ((unsigned char) c < 32 && (c != '\t' || tabs++)) c = ' ';
		ui_list_add (s_list, (long) line.c_str (), 0);
		if (e.id == s_id) at = (int) r;
	}
	if (at < 0 && !s_rows.empty ()) { at = 0; s_id = g_vault.items[(size_t) s_rows[0]].id; s_reveal = false; }
	if (s_rows.empty ()) s_id.clear ();
	ui_w_set_value (s_list, at);
	ui_w_draw (s_list);
	ui_view_dirty (s_card);
}
static void refresh () { fill_side (); fill_list (); ui_w_enable (s_edit, current () != nullptr); }
static void changed () { saveVault (); refresh (); }

// ---- la fiche ------------------------------------------------------------------------------------------------------------------------------------

struct Hot { int x, y, w, h, cmd; };
static std::vector<Hot> s_hots;
static int s_hot = -1;
static int s_scroll, s_cardH;

static void hot_button (int x, int y, const char *glyph, int cmd, unsigned ink)
{
	int i = (int) s_hots.size ();
	if (s_hot == i) ui_rbox (x, y, 30, 30, 7, jet (TJ_HOVER), jet (TJ_HOVER));
	ui_glyph ((long) glyph, x + 6, y + 6, 18, ink);
	s_hots.push_back ({ x, y, 30, 30, cmd });
}
static int hot_width (const char *t) { return (int) ui_text_width ((long) t, 13, ui_font_get (UFN_BOLD)) + 24; }
static int hot_text (int x, int y, const char *t, int cmd)
{
	int i = (int) s_hots.size (), w = hot_width (t);
	unsigned c = jet (s_hot == i ? TJ_HOVER : TJ_SUNKEN);
	ui_rbox (x, y, w, 30, 7, c, c);
	ui_text ((long) t, x + 12, y + 20, jet (TJ_TEXT1), 13, ui_font_get (UFN_BOLD), 0);
	s_hots.push_back ({ x, y, w, 30, cmd });
	return w + 8;
}
static void card_paint (long, long wl, long hl)
{
	int w = (int) wl, h = (int) hl, x = 22;
	long sans = ui_font_get (UFN_SANS), bold = ui_font_get (UFN_BOLD);
	ui_fill (0, 0, w, h, jet (TJ_SURFACE));
	ui_fill (0, 0, 1, h, jet (TJ_LINE));
	s_hots.clear ();
	Entry *e = current ();
	if (!e)
	{
		bool none = g_vault.items.empty ();
		ui_glyph ((long) "glyph-lock", w / 2 - 24, h / 2 - 70, 48, jet (TJ_TEXT3));
		const char *t = none ? TR ("Pas encore de fiche") : TR ("Aucune fiche ici");
		ui_text ((long) t, (w - ui_text_width ((long) t, 16, bold)) / 2, h / 2 + 8, jet (TJ_TEXT2), 16, bold, 0);
		if (none) hot_text (w / 2 - 70, h / 2 + 26, TR ("Nouvelle fiche"), C_NEW);
		return;
	}
	int y = 20 - s_scroll, right = w - 20;
	unsigned acc = jet (TJ_ACCENT);
	ui_rbox (x, y, 46, 46, 12, ui_mix (acc, 0xFFFFFF, 30), acc);
	std::string first;
	for (size_t i = 0; i < e->title.size () && (first.empty () || ((unsigned char) e->title[i] & 0xC0) == 0x80); i++) first += e->title[i];
	if (first.size () == 1) first[0] = (char) toupper (first[0]);
	ui_text ((long) first.c_str (), x + (46 - ui_text_width ((long) first.c_str (), 22, bold)) / 2, y + 31, jet (TJ_ACCENT_INK), 22, bold, 0);
	ui_text_fit ((long) e->title.c_str (), x + 60, y + 21, jet (TJ_TEXT1), 18, bold, right - x - 60 - 36);
	ui_text_fit ((long) (e->deleted ? fmt (TR ("Dans la corbeille depuis le %s"), dateOf (e->deleted).c_str ()) : e->cat.empty () ? TR ("Sans catégorie") : e->cat).c_str (),
		x + 60, y + 41, jet (e->deleted ? TJ_WARNING : TJ_TEXT2), 13, sans, right - x - 60 - 36);
	if (!e->deleted) hot_button (right - 30, y + 6, "glyph-tb-star", C_STAR, jet (e->fav ? TJ_WARNING : TJ_TEXT3));
	y += 66;
	auto row = [&] (const char *label, const std::string &v, bool mono, std::initializer_list<std::pair<const char *, int>> buttons) {
		int bx = right;
		ui_fill (x, y, right - x, 1, jet (TJ_LINE));
		ui_text ((long) label, x, y + 20, jet (TJ_TEXT2), 12, sans, 0);
		for (auto b = std::rbegin (buttons); b != std::rend (buttons); ++b) { bx -= 32; hot_button (bx, y + 12, b->first, b->second, jet (TJ_TEXT2)); }
		ui_text_fit ((long) v.c_str (), x, y + 42, jet (TJ_TEXT1), 15, mono ? ui_font_get (UFN_MONO) : sans, bx - x - 8);
		y += 54;
	};
	if (!e->user.empty ()) row (TR ("Identifiant"), e->user, false, { { "glyph-tb-copy", C_COPYUSER } });
	if (!e->pass.empty ())
	{
		row (TR ("Mot de passe"), s_reveal ? e->pass : "••••••••••••", s_reveal, { { "glyph-tb-eye", -1 }, { "glyph-tb-copy", C_COPYPASS } });
		strengthBar (x, y + 2, std::min (right - x, 300), strengthBits (e->pass));
		y += 34;
		int uses = s_uses[e->pass];
		if (!e->deleted && uses > 1)
			y += (int) ui_text_wrap ((long) fmt (TR ("Ce mot de passe sert dans %d fiches : un site piraté ouvrirait les autres."), uses).c_str (), x, y, right - x, jet (TJ_DANGER), sans, 13, 0) + 8;
	}
	if (!e->url.empty ()) row (TR ("Site ou adresse"), e->url, false, { { "glyph-tb-globe", C_OPENURL }, { "glyph-tb-copy", C_COPYURL } });
	if (!e->notes.empty ())
	{
		ui_fill (x, y, right - x, 1, jet (TJ_LINE));
		ui_text ((long) TR ("Notes"), x, y + 20, jet (TJ_TEXT2), 12, sans, 0);
		y += 28 + (int) ui_text_wrap ((long) e->notes.c_str (), x, y + 28, right - x, jet (TJ_TEXT1), sans, 14, 0) + 12;
	}
	ui_fill (x, y, right - x, 1, jet (TJ_LINE));
	y += 8;
	y += (int) ui_text_wrap ((long) fmt (TR ("Créée le %s, modifiée le %s ; mot de passe du %s."), dateOf (e->created).c_str (), dateOf (e->changed).c_str (), dateOf (e->passAt).c_str ()).c_str (),
		x, y, right - x, jet (TJ_TEXT2), sans, 12, 0) + 12;
	int bx = x;
	if (e->deleted) { bx += hot_text (bx, y, TR ("Remettre"), C_UNTRASH); hot_text (bx, y, TR ("Effacer pour toujours"), C_TRASH); }
	else
	{
		bx += hot_text (bx, y, TR ("Modifier"), C_EDIT);
		if (!e->old.empty ()) bx += hot_text (bx, y, TR ("Anciens mots de passe"), C_HISTORY);
		if (bx + hot_width (TR ("Mettre à la corbeille")) > right) { bx = x; y += 38; }
		hot_text (bx, y, TR ("Mettre à la corbeille"), C_TRASH);
	}
	s_cardH = y + 50 + s_scroll;
}
static void command (int id);
static long card_mouse (long v, long kind, long x, long y, long)
{
	int at = -1;
	if (kind != 3) for (size_t i = 0; i < s_hots.size (); i++) { Hot &t = s_hots[i]; if (x >= t.x && x < t.x + t.w && y >= t.y && y < t.y + t.h) at = (int) i; }
	if (at != s_hot) { s_hot = at; ui_view_dirty (v); }
	static int down = -1;
	if (kind == 1) down = at;
	if (kind == 2 && at >= 0 && at == down) { s_clicked = s_hots[(size_t) at].cmd; return UN_ACTIVATE; }	// (fait par la boucle : command peut ouvrir un dialogue)
	return 0;
}
static long card_wheel (long v, long d)
{
	int most = std::max (0, s_cardH - (int) (ui.h - BAR - FOOT)), n = std::min (most, std::max (0, s_scroll - (int) d * 40));
	if (n != s_scroll) { s_scroll = n; ui_view_dirty (v); }
	return 0;
}

static void bar_paint (long, long w, long h) { ui_fill (0, 0, w, h, jet (TJ_FACE)); ui_fill (0, h - 1, w, 1, jet (TJ_LINE)); }
static void foot_paint (long, long w, long h)
{
	ui_fill (0, 0, w, h, jet (TJ_FACE));
	ui_fill (0, 0, w, 1, jet (TJ_LINE));
	u64 now = nowMs ();
	std::string t = s_say;
	if (s_copyUntil > now)
	{
		int left = (int) ((s_copyUntil - now + 999) / 1000), full = g_vault.prefs.clipSeconds;
		t = fmt (TR ("%s copié, sans passer par l'historique : effacé dans %d s."), s_copyWhat.c_str (), left);
		ui_fill (0, 0, w * left / std::max (1, full), 2, jet (TJ_ACCENT));
	}
	ui_text_fit ((long) t.c_str (), 12, 18, jet (TJ_TEXT2), 12, ui_font_get (UFN_SANS), w - 24);
}

// ---- l'écran verrouillé -----------------------------------------------------------------------------------------------------------------------------

static void gate_paint (long, long w, long h)
{
	long sans = ui_font_get (UFN_SANS), bold = ui_font_get (UFN_BOLD);
	ui_fill (0, 0, w, h, jet (TJ_FACE));
	int cx = (int) w / 2, y = (int) h / 2 - 150;
	unsigned acc = jet (TJ_ACCENT);
	ui_rbox (cx - 36, y, 72, 72, 20, ui_mix (acc, 0xFFFFFF, 30), acc);
	ui_glyph ((long) "glyph-lock", cx - 18, y + 18, 36, jet (TJ_ACCENT_INK));
	const char *t = TR ("Mots de passe");
	ui_text ((long) t, cx - ui_text_width ((long) t, 22, bold) / 2, y + 106, jet (TJ_TEXT1), 22, bold, 0);
	std::string s = !s_note.empty () ? s_note : !s_hasPassword ? TR ("Ce compte n'a pas de mot de passe : seule la clé de cette machine protège vos fiches.")
		: vaultExists () ? TR ("Entrez le mot de passe de votre session.")
		: TR ("Vos fiches seront chiffrées par une clé que garde le coffre de Korin. Entrez le mot de passe de votre session pour commencer.");
	int tw = (int) std::min (w - 40, 440L);
	int one = (int) ui_text_width ((long) s.c_str (), 14, sans);
	ui_text_wrap ((long) s.c_str (), one < tw ? cx - one / 2 : cx - tw / 2, y + 122, tw, jet (s_note.empty () ? TJ_TEXT2 : TJ_DANGER), sans, 14, 0);
}
static void on_resize (long w, long h)
{
	ui_fill (0, 0, w, h, jet (TJ_FACE));
	for (long x : { s_bar, s_new, s_edit, s_gen, s_lockb, s_find, s_side, s_list, s_card, s_foot }) ui_w_show (x, s_open);
	for (long x : { s_gate, s_go }) ui_w_show (x, !s_open);
	ui_w_show (s_pw, !s_open && s_hasPassword);
	int y = (int) h / 2 + 34, cx = (int) w / 2;
	ui_w_move (s_gate, 0, 0, w, h);
	ui_w_move (s_pw, cx - 160, y, 320, 34);
	ui_w_move (s_go, cx - 80, s_hasPassword ? y + 48 : y, 160, 36);
	int card = (int) std::max (300L, std::min (460L, (w - SIDE) * 52 / 100)), body = (int) h - BAR - FOOT, bx = 10;
	ui_w_move (s_bar, 0, 0, w, BAR);
	for (long b : { s_new, s_edit, s_gen, s_lockb })
	{
		int bw = (int) ui_text_width (ui_w_get_text (b), 14, ui_font_get (UFN_BOLD)) + 28;
		ui_w_move (b, bx, 9, bw, 32);
		bx += bw + 8;
	}
	int fw = (int) std::min (300L, w - bx - 14 - FRAME_CAP_W);
	ui_w_move (s_find, w - fw - 6 - FRAME_CAP_W, 9, fw, 32);
	ui_w_move (s_side, 0, BAR, SIDE, body);
	ui_w_move (s_list, SIDE, BAR, w - SIDE - card, body);
	ui_w_move (s_card, w - card, BAR, card, body);
	ui_w_move (s_foot, 0, h - FOOT, w, FOOT);
	for (long v : { s_bar, s_card, s_foot, s_gate }) ui_view_dirty (v);	// (une vue non marquée garde son ancien dessin)
	ui_w_draw (0);
	ui_update_all ();
}
static void lock (const char *why)
{
	if (s_open) guardFlush ();
	s_open = s_reveal = false;
	g_vault.close ();
	for (auto &u : s_uses) wipe (const_cast<std::string &> (u.first));
	s_uses.clear ();
	s_cats.clear ();
	s_rows.clear ();
	s_id.clear ();
	s_view = V_ALL;
	s_note.clear ();
	s_say = why;
	s_hasPassword = accountHasPassword ();
	if (!g_main) return;
	ui_window_use (g_main);
	ui_list_clear (s_list);
	ui_list_clear (s_side);
	ui_w_set_text (s_find, (long) "");
	on_resize (ui.w, ui.h);
	ui_w_focus (s_hasPassword ? s_pw : s_go);
}
static void opened (bool isNew)
{
	s_open = true;
	s_note.clear ();
	s_say.clear ();
	touch ();
	size_t n = g_vault.items.size ();
	s_hasPassword = accountHasPassword ();
	g_vault.purgeOld ((u64) time (nullptr), (u64) TRASH_DAYS * DAY);
	if (g_vault.items.size () != n) saveVault ();
	if (!g_main) return;			// (la petite fenêtre seule)
	ui_window_use (g_main);
	refresh ();
	on_resize (ui.w, ui.h);
	ui_w_focus (s_find);
	if (isNew && ui_message ((long) TR ("Mots de passe"), (long) TR ("Choisir un mot de passe de secours ? Sans lui, si le mot de passe de la session est remis à zéro un jour, le coffre de Korin est vidé et vos fiches ne peuvent plus être ouvertes."), UM_YESNO) == 1)
		chooseRescue ();
}
static void after_unlock (Unlock u);
static void open_gate ()
{
	std::string p = s_hasPassword ? (const char *) ui_w_get_text (s_pw) : "";
	if (s_hasPassword && p.empty ()) return;
	ui_w_set_text (s_pw, (long) "");
	Unlock u = unlockVault (p);
	wipe (p);
	after_unlock (u);
}
static void after_unlock (Unlock u)
{
	if (u == U_OK || u == U_NEW) { opened (u == U_NEW); return; }
	if (u == U_LOST_RESCUE)
	{
		std::string r, why = TR ("Le coffre de Korin n'a plus la clé de vos fiches (il a sans doute été vidé). Donnez votre mot de passe de secours : il les rouvre et remet la clé.");
		while (askPassword (TR ("Mot de passe de secours"), why, r, false))
		{
			bool ok = rescueVault (r);
			wipe (r);
			if (ok) { opened (false); return; }
			why = TR ("Ce n'est pas le mot de passe de secours.");
		}
		s_note = TR ("Il faut le mot de passe de secours pour rouvrir vos fiches.");
	}
	else if (u == U_LOST)
	{
		s_note = TR ("Le coffre de Korin n'a plus la clé de vos fiches, et il n'y a pas de mot de passe de secours : elles ne peuvent plus être ouvertes.");
		if (ui_message ((long) TR ("Mots de passe"), (long) TR ("Le coffre de Korin n'a plus la clé de vos fiches, et il n'y a pas de mot de passe de secours : elles ne peuvent plus être ouvertes. Repartir d'un coffre vide ? L'ancien fichier est gardé à côté ; une sauvegarde pourra être restaurée."), UM_YESNO) == 1
			&& startOver ()) { opened (true); return; }
	}
	else s_note = u == U_WRONG ? TR ("Ce n'est pas le mot de passe de la session.") : u == U_WAIT ? TR ("Trop d'essais : attendez un peu avant de recommencer.")
		: u == U_NO_KEYVAULT ? TR ("Le coffre de Korin (service keyvault) ne répond pas.") : u == U_CANCELLED ? TR ("Demande annulée.")
		: TR ("Le fichier des fiches ne peut pas être lu ou écrit.");
	on_resize (ui.w, ui.h);
	ui_w_focus (s_hasPassword ? s_pw : s_go);
}

// ---- les commandes -----------------------------------------------------------------------------------------------------------------------------------

static void open_url (const std::string &u)
{
	std::string t = u.find ("://") == std::string::npos ? "https://" + u : u;
	if (t.compare (0, 7, "http://") && t.compare (0, 8, "https://")) { say (TR ("Ce n'est pas une adresse web.")); return; }	// (ni fichier, ni programme)
	if (!fork ())
	{
		execl ("/apps/jet.app/main", "/apps/jet.app/main", t.c_str (), (char *) 0);
		_exit (127);
	}
}
static void restore_file ()
{
	if (!s_open || s_file.empty ()) return;
	std::string f;
	f.swap (s_file);
	if (restoreDialog (f)) refresh ();
}
static void command (int id)
{
	if (!s_open) return;
	Entry *e = current ();
	switch (id)
	{
	case C_NEW:
	{
		Entry n;
		if (s_view >= V_CAT) n.cat = s_cats[(size_t) (s_view - V_CAT)];
		if (!editEntry (n, true)) break;
		s_id = g_vault.add (n);
		wipe (n.pass);
		if (s_view != V_ALL && (s_view < V_CAT || n.cat != s_cats[(size_t) (s_view - V_CAT)])) s_view = V_ALL;
		ui_w_set_text (s_find, (long) "");
		changed ();
		say (TR ("Fiche enregistrée."));
		break;
	}
	case C_EDIT:
		if (e && !e->deleted) { Entry n = *e; if (editEntry (n, false)) { g_vault.change (n); changed (); say (TR ("Fiche enregistrée.")); } wipe (n.pass); }
		break;
	case C_DUP: if (e && !e->deleted) { Entry n = *e; n.title += std::string (" ") + TR ("(copie)"); n.old.clear (); s_id = g_vault.add (n); wipe (n.pass); changed (); } break;
	case C_TRASH:
		if (!e) break;
		if (!e->deleted) { e->deleted = e->changed = (u64) time (nullptr); s_id.clear (); changed (); say (fmt (TR ("Fiche mise à la corbeille : elle y reste %d jours."), (int) TRASH_DAYS)); }
		else if (ui_message ((long) TR ("Effacer pour toujours"), (long) fmt (TR ("Effacer « %s » pour toujours, avec ses anciens mots de passe ?"), e->title.c_str ()).c_str (), UM_YESNO) == 1)
			{ g_vault.purge (std::string (s_id)); s_id.clear (); changed (); }
		break;
	case C_UNTRASH: if (e && e->deleted) { e->deleted = 0; e->changed = (u64) time (nullptr); changed (); } break;
	case C_EMPTY:
	{
		std::vector<std::string> ids;
		for (auto &x : g_vault.items) if (x.deleted) ids.push_back (x.id);
		if (ids.empty () || ui_message ((long) TR ("Vider la corbeille"), (long) fmt (TR ("Effacer pour toujours les %d fiches de la corbeille ?"), (int) ids.size ()).c_str (), UM_YESNO) != 1) break;
		for (auto &x : ids) g_vault.purge (x);
		changed ();
		break;
	}
	case C_STAR: if (e) { e->fav = !e->fav; e->changed = (u64) time (nullptr); changed (); } break;
	case C_HISTORY: if (e && !e->old.empty ()) historyDialog (*e); break;
	case C_COPYPASS: if (e) secretCopy (e->pass, TR ("Mot de passe")); break;
	case C_COPYUSER: if (e && !e->user.empty ()) { ui_clip_set ((long) e->user.c_str (), -1); s_copyUntil = 0; say (TR ("Identifiant copié.")); } break;
	case C_COPYURL: if (e && !e->url.empty ()) { ui_clip_set ((long) e->url.c_str (), -1); s_copyUntil = 0; say (TR ("Adresse copiée.")); } break;
	case C_OPENURL: if (e && !e->url.empty ()) open_url (e->url); break;
	case -1: s_reveal = !s_reveal; s_revealAt = nowMs (); ui_view_dirty (s_card); break;
	case C_GENERATE: generatorDialog (nullptr); break;
	case C_FILL: fillShow (); break;
	case C_FIND: ui_w_focus (s_find); break;
	case C_ALL: case C_CHECK: s_view = id == C_ALL ? V_ALL : V_CHECK; ui_w_set_text (s_find, (long) ""); refresh (); break;
	case C_BACKUP: backupDialog (); break;
	case C_RESTORE: if (restoreDialog ("")) refresh (); break;
	case C_PREFS: if (preferencesDialog ()) say (TR ("Préférences enregistrées.")); break;
	case C_RESCUE: chooseRescue (); break;
	case C_LOCK: lock (""); break;
	}
}
static const char MENU[] =
	"MFichier\nI1\tNouvelle fiche…\tCtrl+N\n-\nI2\tSauvegarder…\tCtrl+S\nI3\tRestaurer une sauvegarde…\tCtrl+O\n-\nI6\tMot de passe de secours…\nI5\tPréférences…\n-\nI4\tVerrouiller\tCtrl+L\n"
	"MFiche\nI25\tCopier le mot de passe\tCtrl+P\nI26\tCopier l'identifiant\tCtrl+B\nI28\tOuvrir le site\tCtrl+U\n-\nI20\tModifier…\tCtrl+E\nI21\tDupliquer\nI23\tFavori\tCtrl+D\nI24\tAnciens mots de passe…\n-\nI22\tMettre à la corbeille\nI29\tVider la corbeille…\n"
	"MOutils\nI40\tGénérateur…\tCtrl+G\nI45\tRemplir un champ…\tCtrl+Alt+P\nI41\tRechercher\tCtrl+F\nI42\tToutes les fiches\nI43\tMots de passe à revoir\n";

static void context ()
{
	Entry *e = current ();
	if (!e) return;
	static const int del[] = { C_UNTRASH, C_TRASH }, use[] = { C_COPYPASS, C_COPYUSER, C_OPENURL, 0, C_EDIT, C_DUP, C_STAR, 0, C_TRASH };
	std::string t;
	auto add = [&] (const char *s) { t += s; t += '\0'; };
	if (e->deleted) { add (TR ("Remettre")); add (TR ("Effacer pour toujours")); }
	else for (const char *s : { TR ("Copier le mot de passe"), TR ("Copier l'identifiant"), TR ("Ouvrir le site"), "-", TR ("Modifier…"), TR ("Dupliquer"), TR ("Favori"), "-", TR ("Mettre à la corbeille") }) add (s);
	t += '\0';
	long r = ui_popup_local (ui_ev_field (&ui, EV_X), ui_ev_field (&ui, EV_Y), (long) t.c_str (), 240);
	if (r >= 0) command (e->deleted ? del[r] : use[r]);
}

// ---- les fenêtres : celle de l'app, et la petite qui remplit (fill.cpp) --------------------------------------------------------------------

long g_main;
bool vaultOpen () { return s_open; }

static void open_main ()
{
	long scr[4] = { 0, 0, 0, 0 }, w = 1000, h = 620;
	if (ui_screen ((long) scr) >= 0 && scr[0] > 0) { w = std::min (w, scr[0] - 40); h = std::min (h, scr[1] - scr[2] - scr[3] - 60); }
	g_main = ui_window_ex (-1, -1, w, h, (long) TR ("Mots de passe"), WF_RESIZABLE);
	if (g_main <= 0) _exit (1);
	ui_min_size (780, 460);
	ui_on_resize ((long) on_resize, 0);
	ui_menu ((long) MENU);
	auto view = [] (void (*paint) (long, long, long), long mouse, long wheel) {
		long v = ui_view (0, 0, 10, 10, 0);
		ui_view_on (v, (long) paint, mouse, 0, wheel);
		return v;
	};
	s_gate = view (gate_paint, 0, 0);
	s_bar = view (bar_paint, 0, 0);
	s_foot = view (foot_paint, 0, 0);
	s_card = view (card_paint, (long) card_mouse, (long) card_wheel);
	s_side = ui_list (0, 0, 10, 10, UL_NOSORT);
	ui_list_column (s_side, (long) "", SIDE - 50, 0);
	ui_list_column (s_side, (long) "", 40, ULC_RIGHT);
	s_list = ui_list (0, 0, 10, 10, UL_HEADER | UL_STRIPES | UL_NOSORT);
	ui_list_column (s_list, (long) TR ("Titre"), 190, 0);
	ui_list_column (s_list, (long) TR ("Identifiant"), 400, 0);
	auto button = [] (const char *t, long style) { return ui_pushbutton (0, 0, 10, 10, (long) t, style); };
	s_new = button (TR ("Nouvelle fiche"), UB_DEFAULT);
	s_edit = button (TR ("Modifier"), 0);
	s_gen = button (TR ("Générateur"), 0);
	s_lockb = button (TR ("Verrouiller"), 0);
	s_find = ui_textbox (0, 0, 10, 10, 0);
	ui_textbox_hint (s_find, (long) TR ("Rechercher"));
	s_pw = ui_textbox (0, 0, 10, 10, UTF_PASSWORD);
	ui_textbox_hint (s_pw, (long) TR ("Mot de passe de la session"));
	s_go = button (TR ("Ouvrir"), UB_DEFAULT);
	s_hasPassword = accountHasPassword ();
	if (s_open) refresh ();
	on_resize (ui.w, ui.h);
	ui_w_focus (s_open ? s_find : s_hasPassword ? s_pw : s_go);
}
void showMain ()
{
	if (!g_main) { open_main (); return; }
	ui_window_use (g_main);
	ui_raise (g_main);
}
void vaultOpened (Unlock u)
{
	if (u == U_OK) { opened (false); return; }
	showMain ();				// (premier usage, clé perdue... : la même suite qu'à l'écran verrouillé)
	after_unlock (u);
}
static void request (const std::string &r)
{
	if (r == "fill") { fillShow (); return; }
	showMain ();
	if (r.size () > 5) s_file = r.substr (5);	// « show\n<sauvegarde> »
	restore_file ();
}

int main (int argc, char **argv)
{
	const char *home = getenv ("HOME");
	std::string dir = std::string (home && *home ? home : "/home") + "/passwords", what = "show";
	if (argc > 1) what = !strcmp (argv[1], "--fill") ? "fill" : std::string ("show\n") + argv[1];
	guardStart (dir);
	if (handOver (what)) return 0;
	if (!uikit_open (&ui)) return 1;
	s_jet = (const unsigned *) ui_tokens ();
	s_hasPassword = accountHasPassword ();
	request (what);
	ui_view_flush ();

	for (u64 last = 0;;)
	{
		if (!g_main && !g_fill && (!s_open || idle ())) break;	// (après avoir rempli, l'app reste ouverte, sans fenêtre, jusqu'au verrouillage)
		long t = ui_event (200), at = t > 0 ? ui_ev_field (&ui, EV_WIN) : 0;
		if (t == WEV_CLOSE) { if (g_fill && at == g_fill) { fillHide (); continue; } break; }
		if (t == WEV_THEME)
		{
			s_jet = (const unsigned *) ui_tokens ();
			fillTheme ();
			if (g_main) { ui_window_use (g_main); on_resize (ui.w, ui.h); }
		}
		if (t == WEV_KEY || t == WEV_MOUSE || t == WEV_WHEEL || t == WEV_MENU) touch ();
		if (g_fill && (at == g_fill || t <= 0))
		{
			ui_window_use (g_fill);
			fillEvent (t);
			if (t <= 0 && g_fill) ui_w_idle ();
			if (g_fill) ui_view_flush ();
			if (g_main) ui_window_use (g_main);
			if (t > 0) t = 0;
		}
		if (!g_main) ;
		else if (t == WEV_MENU) command ((int) ui_ev_field (&ui, EV_CODE));
		else if (t > 0)
		{
			bool press = t == WEV_KEY && ui_ev_field (&ui, EV_KIND) != 0;
			long code = 0, taken = 0, wd = uikit_w_event (&code, &taken);
			if (!s_open)
			{
				if ((wd == s_go || wd == s_pw) && code == UN_ACTIVATE) open_gate ();
				restore_file ();
			}
			else if (wd == s_side && code == UN_CHANGE) { s_view = (int) std::max (0L, ui_w_get_value (s_side)); ui_w_set_text (s_find, (long) ""); ui_w_draw (s_find); s_scroll = 0; fill_list (); ui_w_enable (s_edit, current () != nullptr); }
			else if (wd == s_find && code == UN_CHANGE) { s_scroll = 0; fill_list (); }
			else if (wd == s_list && code)
			{
				long r = ui_w_get_value (s_list);
				if (r >= 0 && r < (long) s_rows.size ())
				{
					std::string id = g_vault.items[(size_t) s_rows[(size_t) r]].id;
					if (id != s_id) { s_id = id; s_reveal = false; s_scroll = 0; }
					ui_view_dirty (s_card);
					if (code == UN_ACTIVATE) command (C_EDIT);
					if (code == UN_CONTEXT) context ();
				}
			}
			else if (wd == s_card && code == UN_ACTIVATE) command (s_clicked);
			else if (code == UN_ACTIVATE) command (wd == s_new ? C_NEW : wd == s_edit ? C_EDIT : wd == s_gen ? C_GENERATE : wd == s_lockb ? C_LOCK : 0);
			if (press && !taken)
			{
				long id = ui_menu_key (0);
				if (id >= 0) command ((int) id);
			}
		}
		else ui_w_idle ();
		std::string ask = takeRequest ();
		if (!ask.empty ()) request (ask);
		if (fillFailed ()) { showMain (); ui_message ((long) TR ("Remplir un champ"), (long) TR ("La fenêtre à remplir ne répond plus, ou s'est fermée : le champ n'est peut-être rempli qu'en partie."), UM_OK); }
		u64 now = nowMs ();
		if (idle ()) lock (TR ("Verrouillé après un moment sans activité."));
		if (sessionLocked () && s_open && s_hasPassword) lock ("");
		if (s_reveal && now - s_revealAt > 30000) { s_reveal = false; if (g_main) ui_view_dirty (s_card); }
		if (s_plainId && now > s_plainUntil) plain_drop ();
		if (g_main && now - last >= 500)
		{
			last = now;
			if (s_copyUntil && now > s_copyUntil) { s_copyUntil = 0; say (TR ("Le mot de passe copié est effacé.")); }
			if (s_copyUntil || (!s_say.empty () && now - s_sayAt > 8000)) { if (now - s_sayAt > 8000) s_say.clear (); ui_view_dirty (s_foot); }
			if (guardFailed ()) ui_message ((long) TR ("Mots de passe"), (long) TR ("Vos changements n'ont pas pu être écrits sur le disque. Faites de la place, puis modifiez une fiche pour recommencer."), UM_OK);
		}
		if (g_main) { ui_window_use (g_main); ui_view_flush (); }
	}
	guardFlush ();
	plain_drop ();
	g_vault.close ();
	unlink ((dir + "/running").c_str ());
	_exit (0);
}
