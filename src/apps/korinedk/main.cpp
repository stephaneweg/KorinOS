//
// Korin EDK -- un client eD2k et Kad, avec les pages d'eMule et d'aMule : réseaux, recherches, transferts, fichiers
// partagés, messages, statistiques. Le moteur (core.h) tourne dans ses fils ; ici, la fenêtre, la barre du haut, la barre
// d'état et les menus. Le détail : docs/etude/KORINEDK.md.
//
//   korinedk [lien ed2k | server.met | nodes.dat | …]   une app déjà ouverte reçoit la demande et vient devant
//
#include "ui.h"
#include "../pocketqi/http.h"
#include <netkit_abi.h>
#include <stdarg.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
using namespace edk;

struct ui_vars ui;
Engine g_engine;
Page *g_pages[P_COUNT];
static int s_page = P_TRANSFER;
static long s_bar, s_status;
static const unsigned *s_jet;
static std::string s_say, s_dir;
static u64 s_sayAt;
static Status s_st;
static Stats s_stats;
static int s_hot = -1;
static const int BAR_H = 66, STATUS_H = 26;

// ---- les aides -------------------------------------------------------------------------------------------------------

unsigned jet (int tj) { return s_jet[tj / 4] & 0xFFFFFF; }

std::string fmt (const char *f, ...)
{
	char b[2048];
	va_list a;
	va_start (a, f);
	vsnprintf (b, sizeof b, f, a);
	va_end (a);
	return b;
}
std::string comma (double v, int digits)
{
	std::string s = fmt ("%.*f", digits, v);
	if (!strcmp ((const char *) ui_lang (), "fr")) for (char &c : s) if (c == '.') c = ',';
	return s;
}
std::string sizeOf (double b)
{
	static const char *const units[] = { "o", "Ko", "Mo", "Go", "To" };
	int u = 0;
	while (b >= 1000 && u < 4) { b /= 1024; u++; }
	return comma (b, u == 0 || b >= 100 ? 0 : b >= 10 ? 1 : 2) + " " + TR (units[u]);
}
std::string percentOf (double p) { return comma (p * 100, p >= 1 ? 0 : 1) + " %"; }
std::string speedOf (double b) { return b < 1 ? "" : sizeOf (b) + "/s"; }
std::string timeOf (double s)
{
	if (s < 0 || s > 86400.0 * 365) return "∞";
	long t = (long) s;
	if (t < 60) return fmt (TR ("%ld s"), t);
	if (t < 3600) return fmt (TR ("%ld min %02ld"), t / 60, t % 60);
	if (t < 86400) return fmt (TR ("%ld h %02ld"), t / 3600, t / 60 % 60);
	return fmt (TR ("%ld j %ld h"), t / 86400, t / 3600 % 24);
}
std::string whenOf (u64 e)
{
	if (!e) return TR ("jamais");
	time_t t = (time_t) e;
	struct tm m;
	localtime_r (&t, &m);
	return fmt ("%02d/%02d %02d:%02d", m.tm_mday, m.tm_mon + 1, m.tm_hour, m.tm_min);
}
std::string countOf (u64 n)
{
	std::string s = std::to_string (n);
	for (int i = (int) s.size () - 3; i > 0; i -= 3) s.insert ((size_t) i, " ");
	return s;
}
const char *prioName (int p, bool aut)
{
	static const char *const names[] = { "Très basse", "Basse", "Normale", "Haute", "Très haute", "Auto" };
	static const char *const autos[] = { "Auto (très basse)", "Auto (basse)", "Auto (normale)", "Auto (haute)", "Auto (très haute)", "Auto" };
	return p < 0 || p > 5 ? "" : TR ((aut ? autos : names)[p]);
}
const char *ratingName (int r)
{
	static const char *const names[] = { "Pas de note", "Faux", "Mauvais", "Passable", "Bon", "Excellent" };
	return TR (names[r < 0 || r > 5 ? 0 : r]);
}
std::string clean (const std::string &s)
{
	std::string o = s;
	for (char &c : o) if ((unsigned char) c < 32) c = ' ';
	return o;
}
void say (const std::string &s) { s_say = clean (s); s_sayAt = nowMs (); ui_view_dirty (s_status); }
bool confirm (const char *title, const std::string &text) { return ui_message ((long) title, (long) text.c_str (), UM_YESNO) == 1; }
bool ask (const char *title, const char *question, std::string &v)
{
	static char b[4096];
	snprintf (b, sizeof b, "%s", v.c_str ());
	if (ui_ask ((long) title, (long) question, (long) b, sizeof b) != 1) return false;
	v = b;
	return true;
}
void copyText (const std::string &s) { ui_clip_set ((long) s.c_str (), -1); say (TR ("Copié.")); }
int segmentsWidth (long w)
{
	int t = 8;
	for (long i = 0; i < ui_list_count (w); i++) t += 24 + (int) ui_text_width (ui_list_get (w, i), 14, ui_font_get (UFN_BOLD));
	return t;
}
void dialogTitle (const char *title) { ui_label (16, 12, ui.w - 70, 24, (long) title, ULB_BOLD); }
int popup (const std::vector<std::string> &items, int width)
{
	std::string t;
	for (auto &i : items) { t += i; t += '\0'; }
	t += '\0';
	return (int) ui_popup_local (ui_ev_field (&ui, EV_X), ui_ev_field (&ui, EV_Y), (long) t.c_str (), width);
}
int chooseCategory ()
{
	Prefs p = g_engine.prefs ();
	std::vector<std::string> v { TR ("Sans catégorie") };
	for (auto &c : p.cats) v.push_back (c.name);
	return popup (v, 220);
}

// ---- les listes ------------------------------------------------------------------------------------------------------

static std::map<long, List *> s_lists;
static long list_text (long w, long row)
{
	static std::string line;
	List *l = s_lists[w];
	line.clear ();
	if (row >= 0 && row < l->rows)
		for (int c = 0; c < l->columns; c++) { if (c) line += '\t'; line += clean (l->text ((int) row, c)); }
	return (long) line.c_str ();
}
static long list_cell (long w, long row, long col, long x, long y, long cw, long ch, long sel)
{
	List *l = s_lists[w];
	return row >= 0 && row < l->rows && l->cell && l->cell ((int) row, (int) col, (int) x, (int) y, (int) cw, (int) ch, sel);
}
void List::create (const std::vector<Column> &cols, int flags)
{
	w = ui_list (0, 0, 10, 10, UL_HEADER | UL_STRIPES | UL_USERSORT | UL_HSCROLL | flags);
	for (auto &c : cols) ui_list_column (w, (long) TR (c.title), c.width, c.right ? ULC_RIGHT : 0);
	columns = (int) cols.size ();
	s_lists[w] = this;
	ui_list_virtual (w, 0, (long) list_text);
	ui_list_cell (w, (long) list_cell);
}
void List::update (int n)
{
	rows = n;
	int at = -1;
	if (selected && id) for (int i = 0; i < n && at < 0; i++) if (id (i) == selected) at = i;
	if (at < 0) selected = 0;
	if (ui_w_get_value (w) != at) ui_w_set_value (w, -1);
	ui_list_virtual (w, n, (long) list_text);
	if (at >= 0 && ui_w_get_value (w) != at) ui_w_set_value (w, at);
}
int List::sorted (bool &desc)
{
	long d = 0, c = uikit_list_sorted (w, &d);
	desc = d != 0;
	return (int) c;
}

// ---- les barres de parties ---------------------------------------------------------------------------------------------

void partsBar (const FileRow &f, int x, int y, int w, int h)
{
	if (w < 4 || !f.size) return;
	unsigned have = ui_mix (jet (TJ_TEXT2), jet (TJ_SURFACE), 40), none = jet (TJ_DANGER);
	if (f.state == FS_DONE || f.state == FS_COMPLETING) { ui_fill (x, y, w, h, jet (TJ_SUCCESS)); return; }
	ui_fill (x, y, w, h, have);
	auto px = [&] (u64 at) { return (int) (at * (u64) w / f.size); };
	for (auto &g : f.gaps)
		for (u64 a = g.first; a < g.second;)
		{
			u64 part = a / PART_SIZE, b = std::min (g.second, (part + 1) * PART_SIZE);
			int n = part < f.avail.size () ? f.avail[(size_t) part] : 0;
			int xa = px (a), xb = std::max (px (b), xa + 1);
			ui_fill (x + xa, y, std::min (xb, w) - xa, h, n ? (unsigned) ui_mix (jet (TJ_ACCENT_LIGHT), jet (TJ_ACCENT_DARK), std::min (n, 10) * 25) : none);
			a = b;
		}
	for (auto &g : f.asked) { int xa = px (g.first), xb = std::max (px (g.second), xa + 1); ui_fill (x + xa, y, xb - xa, h, jet (TJ_WARNING)); }
	ui_fill (x, y, w, 3, jet (TJ_SUNKEN));
	ui_fill (x, y, px (f.done), 3, jet (TJ_SUCCESS));
}
void haveBar (const Bits &b, int x, int y, int w, int h, bool sel)
{
	unsigned back = sel ? ui_mix (jet (TJ_ACCENT), jet (TJ_ACCENT_INK), 70) : jet (TJ_SUNKEN), ink = jet (sel ? TJ_ACCENT_INK : TJ_ACCENT);
	ui_fill (x, y, w, h, back);
	size_t n = b.size ();
	for (size_t i = 0; i < n; i++)
	{
		int xa = (int) (i * (size_t) w / n), xb = std::max ((int) ((i + 1) * (size_t) w / n), xa + 1);
		if (b[i]) ui_fill (x + xa, y, xb - xa, h, ink);
	}
}

// ---- la barre du haut et la barre d'état -------------------------------------------------------------------------------

struct Button { const char *glyph, *label; int page; };
static const Button BUTTONS[] = {
	{ "glyph-tb-network", "Connecter", -1 }, { "glyph-tb-globe", "Réseaux", P_NETWORK }, { "glyph-tb-find", "Recherches", P_SEARCH },
	{ "glyph-tb-import", "Transferts", P_TRANSFER }, { "glyph-place-public", "Partage", P_SHARED }, { "glyph-tb-people", "Messages", P_MESSAGES },
	{ "glyph-tb-chart", "Statistiques", P_STATS }, { "glyph-tb-play", "Lecteur", P_PLAYER }, { "glyph-gear", "Préférences", -2 } };
static const int NBUTTONS = (int) (sizeof BUTTONS / sizeof *BUTTONS);
static int button_w (long w) { return (int) std::min (88L, (w - FRAME_CAP_W - 8) / NBUTTONS); }
static bool s_unread;

static void bar_paint (long, long w, long h)
{
	ui_fill (0, 0, w, h, jet (TJ_FACE));
	ui_fill (0, h - 1, w, 1, jet (TJ_LINE));
	int bw = button_w (w);
	bool on = s_st.wanted || s_st.connected || s_st.kadOn;
	for (int i = 0; i < NBUTTONS; i++)
	{
		const Button &b = BUTTONS[i];
		int x = 6 + i * bw;
		bool cur = b.page >= 0 && b.page == s_page;
		if (cur) ui_rbox (x + 1, 5, bw - 2, h - 11, 7, ui_mix (jet (TJ_FACE), jet (TJ_ACCENT), 46), ui_mix (jet (TJ_FACE), jet (TJ_ACCENT), 46));
		else if (s_hot == i) ui_rbox (x + 1, 5, bw - 2, h - 11, 7, jet (TJ_HOVER), jet (TJ_HOVER));
		unsigned ink = i == 0 ? (s_st.connected || s_st.kadConnected ? jet (TJ_SUCCESS) : on ? jet (TJ_WARNING) : jet (TJ_TEXT2)) : cur ? jet (TJ_ACCENT) : jet (TJ_TEXT2);
		ui_glyph ((long) b.glyph, x + bw / 2 - 12, 11, 24, ink);
		if (b.page == P_MESSAGES && s_unread) ui_vp_disc ((x + bw / 2 + 13) * 16, 14 * 16, 4 * 16, jet (TJ_DANGER));
		const char *t = i ? TR (b.label) : on ? TR ("Déconnecter") : TR (b.label);
		long font = ui_font_get (cur ? UFN_BOLD : UFN_SANS), tw = ui_text_width ((long) t, 12, font);
		if (tw > bw - 4) tw = bw - 4;
		ui_text_fit ((long) t, x + (bw - tw) / 2, 51, cur ? jet (TJ_TEXT1) : jet (TJ_TEXT2), 12, font, bw - 4);
	}
}
static void toggle_connection ()
{
	if (s_st.wanted || s_st.connected || s_st.kadOn) { g_engine.disconnect (); say (TR ("Déconnecté.")); }
	else g_engine.connect ();
	s_st = g_engine.status ();
	ui_view_dirty (s_bar);
}
static long bar_mouse (long v, long kind, long x, long y, long)
{
	int bw = button_w (ui.w), i = x >= 6 && y < BAR_H ? (int) (x - 6) / bw : -1;
	if (kind == 3 || i >= NBUTTONS) i = -1;
	if (i != s_hot) { s_hot = i; ui_view_dirty (v); }
	static int down = -1;
	if (kind == 1) down = i;
	if (kind == 2 && i >= 0 && i == down)
	{
		down = -1;
		if (BUTTONS[i].page >= 0) showPage (BUTTONS[i].page);
		else return i == 0 ? UN_CHANGE : UN_ACTIVATE;
	}
	return 0;
}

static void status_paint (long, long w, long h)
{
	ui_fill (0, 0, w, h, jet (TJ_FACE));
	ui_fill (0, 0, w, 1, jet (TJ_LINE));
	long font = ui_font_get (UFN_SANS);
	int base = 18, x = (int) w - 10;
	auto right = [&] (const std::string &t, unsigned ink, const char *glyph, unsigned gink) {
		x -= (int) ui_text_width ((long) t.c_str (), 12, font);
		ui_text ((long) t.c_str (), x, base, ink, 12, font, 0);
		x -= 20;
		if (glyph) ui_glyph ((long) glyph, x, 6, 15, gink);
		x -= 12;
		ui_fill (x + 4, 6, 1, h - 11, jet (TJ_LINE));
		x -= 6;
	};
	unsigned ok = jet (TJ_SUCCESS), mid = jet (TJ_WARNING), off = jet (TJ_TEXT3);
	right (s_st.kadConnected ? s_st.kadFirewalled ? TR ("Kad : derrière un pare-feu") : TR ("Kad : connecté") : s_st.kadOn ? TR ("Kad : connexion…") : TR ("Kad : arrêté"), jet (TJ_TEXT2),
		"glyph-tb-network", s_st.kadConnected ? s_st.kadFirewalled ? mid : ok : s_st.kadOn ? mid : off);
	right (s_st.connected ? s_st.server + (s_st.lowId ? " (Low ID)" : " (High ID)") : s_st.connecting ? TR ("eD2k : connexion…") : TR ("eD2k : non connecté"), jet (TJ_TEXT2),
		"glyph-tb-server", s_st.connected ? s_st.lowId ? mid : ok : s_st.connecting ? mid : off);
	right (sizeOf (s_stats.up) + "/s", jet (TJ_TEXT1), "glyph-tb-up", jet (TJ_ACCENT));
	right (sizeOf (s_stats.down) + "/s", jet (TJ_TEXT1), "glyph-tb-down", jet (TJ_SUCCESS));
	if (s_stats.udpUsers || s_st.kadUsers) right (countOf (s_stats.udpUsers + s_st.kadUsers), jet (TJ_TEXT2), "glyph-tb-people", off);
	if (x > 60) ui_text_fit ((long) s_say.c_str (), 10, base, jet (TJ_TEXT2), 12, font, x - 20);
}

// ---- la fenêtre --------------------------------------------------------------------------------------------------------

static void on_resize (long w, long h)
{
	ui_fill (0, 0, w, h, jet (TJ_FACE));
	ui_w_move (s_bar, 0, 0, w, BAR_H);
	ui_w_move (s_status, 0, h - STATUS_H, w, STATUS_H);
	Page *p = g_pages[s_page];
	p->x = 10;
	p->y = BAR_H + 8;
	p->w = (int) w - 20;
	p->h = (int) h - BAR_H - STATUS_H - 16;
	p->layout ();
	ui_w_draw (0);
	ui_view_dirty (s_bar);
	ui_view_dirty (s_status);
	ui_update_all ();
}
void showPage (int p)
{
	if (p == s_page && g_pages[p]->active) return;
	g_pages[s_page]->show (false);
	s_page = p;
	g_pages[p]->show (true);
	on_resize (ui.w, ui.h);
	g_pages[p]->refresh ();
	ui_view_dirty (s_bar);
}

static bool ends (const std::string &s, const char *e) { size_t n = strlen (e); return s.size () >= n && lower (s.substr (s.size () - n)) == e; }
bool openInput (const std::string &what)
{
	std::string s = what;
	while (!s.empty () && (unsigned char) s.back () <= ' ') s.pop_back ();
	if (s.empty ()) return false;
	if (lower (s.substr (0, 5)) == "ed2k:" || s.find ('|') != std::string::npos)
	{
		int cat = 0;
		std::string msg;
		bool ok = g_engine.addLink (s, cat, msg);
		say (msg);
		return ok;
	}
	std::vector<u8> b;
	if (!readFile (s, b)) { say (fmt (TR ("Illisible : %s"), s.c_str ())); return false; }
	std::string name = s.substr (s.rfind ('/') + 1);
	int n = -1;
	const char *done = "";
	if (ends (name, ".part.met")) n = -1;
	else if (ends (name, ".met")) { n = g_engine.importServerMet (b); done = TR ("%d serveurs ajoutés, depuis %s."); }
	else if (lower (name).find ("nodes") == 0) { n = g_engine.importNodes (b); done = TR ("%d contacts Kad ajoutés, depuis %s."); }
	else if (lower (name).find ("filter") != std::string::npos || ends (name, ".p2p")) { n = g_engine.importFilter (b); done = TR ("Filtre d'adresses : %d plages, depuis %s."); }
	else if (ends (name, ".txt") || ends (name, ".ed2k"))
	{					// (une liste de liens, un par ligne)
		n = 0;
		std::string t (b.begin (), b.end ()), msg;
		for (size_t p = 0; p < t.size ();)
		{
			size_t e = t.find_first_of ("\r\n", p);
			if (e == std::string::npos) e = t.size ();
			std::string l = t.substr (p, e - p);
			if (lower (l.substr (0, 5)) == "ed2k:" && g_engine.addLink (l, 0, msg)) n++;
			p = e + 1;
		}
		done = TR ("%d liens ajoutés, depuis %s.");
	}
	if (n < 0) { ui_message ((long) "Korin EDK", (long) fmt (TR ("« %s » n'est ni une liste de serveurs (.met), ni un nodes.dat, ni un filtre d'adresses, ni une liste de liens ed2k."), name.c_str ()).c_str (), UM_OK); return false; }
	say (fmt (done, n, name.c_str ()));
	g_pages[s_page]->refresh ();
	return true;
}

static void command (int id)
{
	switch (id)
	{
	case C_CONNECT: g_engine.connect (); break;
	case C_DISCONNECT: g_engine.disconnect (); break;
	case C_LINK:
	{
		std::string l;
		static char b[4096];
		long n = ui_clip_get ((long) b, sizeof b - 1);
		if (n > 5) { b[n] = 0; if (!strncmp (b, "ed2k:", 5)) l = b; }
		if (ask (TR ("Ajouter un lien ed2k"), TR ("Le lien (fichier, serveur ou liste de serveurs) :"), l)) openInput (l);
		break;
	}
	case C_MET:
	{
		char p[1024] = "";
		ui_file_filter ((long) TR ("Listes eD2k et Kad|*.met;*.dat;*.p2p;*.zip;*.gz;*.txt;*.ed2k|Tous|*"));
		if (ui_file_open ((long) "HOME:/downloads", (long) p, sizeof p) == 1) openInput (p);
		ui_file_filter (0);
		break;
	}
	case C_PREFS: if (preferences ()) say (TR ("Préférences enregistrées.")); on_resize (ui.w, ui.h); break;
	case C_OPEN_INCOMING: ui_assoc_open ((long) g_engine.prefs ().incoming.c_str ()); break;
	case C_RESCAN: g_engine.rescan (); say (TR ("Relecture des dossiers partagés…")); break;
	default:
		if (id >= C_NETWORK && id < C_NETWORK + (int) P_COUNT) showPage (id - C_NETWORK);
		else if (id >= C_PAUSE)
		{
			if (s_page != P_TRANSFER) showPage (P_TRANSFER);
			g_pages[P_TRANSFER]->command (id);
		}
	}
	g_pages[s_page]->refresh ();
}

static const char MENU[] =
	"MFichier\nI3\tAjouter un lien ed2k…\tCtrl+L\nI4\tImporter une liste (server.met, nodes.dat, ipfilter)…\tCtrl+O\n-\nI6\tOuvrir le dossier des fichiers reçus\nI7\tRelire les dossiers partagés\tF5\n-\nI5\tPréférences…\tCtrl+,\n"
	"MRéseau\nI1\tConnecter\nI2\tDéconnecter\n"
	"MTransferts\nI41\tReprendre\nI40\tPause\nI42\tArrêter\nI43\tAnnuler…\n-\nI44\tPriorité…\nI50\tCatégorie…\nI48\tRenommer…\nI49\tChercher des sources\n-\nI45\tOuvrir\nI46\tAperçu\nI47\tDétails\nI53\tCommentaires\nI51\tCopier le lien ed2k\n-\nI52\tRetirer les terminés\n"
	"MAffichage\nI20\tRéseaux\tCtrl+1\nI21\tRecherches\tCtrl+2\nI22\tTransferts\tCtrl+3\nI23\tPartage\tCtrl+4\nI24\tMessages\tCtrl+5\nI25\tStatistiques\tCtrl+6\nI26\tLecteur\tCtrl+7\n";

static bool keep_head (void *ctx, const std::string &all)
{
	std::string &h = *(std::string *) ctx;
	size_t e = h.empty () ? all.find ("\r\n\r\n") : std::string::npos;
	if (e != std::string::npos) h = all.substr (0, e);
	return true;
}

// l'adresse -> le corps (server.met, nodes.dat, ipfilter.zip) ; suit les redirections
static bool http_get (const std::string &from, std::string &body, std::string &err)
{
	std::string url = from;
	for (int hop = 0; hop < 5; hop++)
	{
		std::string head;
		static volatile int never = 0;
		int code = pq::http_request (true, url, "", "", body, err, &never, 60000, keep_head, &head);
		if (code == 200) return true;
		size_t p = code >= 300 && code < 400 ? lower (head).find ("\nlocation:") : std::string::npos;
		if (p == std::string::npos) { if (code) err = fmt ("HTTP %d", code); return false; }
		size_t e = head.find_first_of ("\r\n", p + 10);
		std::string loc = head.substr (p + 10, e == std::string::npos ? e : e - p - 10);
		while (!loc.empty () && loc[0] == ' ') loc.erase (0, 1);
		if (loc[0] == '/') { size_t s = url.find ('/', url.find ("//") + 2); loc = url.substr (0, s) + loc; }
		url = loc;
	}
	err = TR ("trop de redirections");
	return false;
}

// une autre fenêtre de l'app est ouverte ? on lui passe la demande (un fichier qu'elle lit), et elle vient devant
static bool hand_over (int argc, char **argv)
{
	std::string run = s_dir + "/running", open = s_dir + "/open.txt", t;
	struct stat st;
	if (stat (run.c_str (), &st)) return false;
	for (int i = 1; i < argc; i++) t += std::string (argv[i]) + "\n";
	if (t.empty ()) t = "\n";
	if (!writeFile (open, t.data (), t.size ())) return false;
	for (int i = 0; i < 40; i++) { usleep (100000); if (stat (open.c_str (), &st)) return true; }
	unlink (open.c_str ());			// (personne : l'app s'était arrêtée sans prévenir)
	return false;
}
// (dans un fil à part : le disque peut faire attendre longtemps, par exemple quand un gros fichier s'y agrandit)
static std::mutex s_openMu;
static std::string s_opened;
static void watch_open ()
{
	std::string open = s_dir + "/open.txt";
	for (;; std::this_thread::sleep_for (std::chrono::milliseconds (700)))
	{
		std::vector<u8> b;
		struct stat st;
		if (stat (open.c_str (), &st) || !readFile (open, b)) continue;
		unlink (open.c_str ());
		std::lock_guard<std::mutex> l (s_openMu);
		s_opened += std::string (b.begin (), b.end ());
	}
}
static void poll_open ()
{
	std::string t;
	{
		std::lock_guard<std::mutex> l (s_openMu);
		t.swap (s_opened);
	}
	if (t.empty ()) return;
	ui_raise (ui.win);
	for (size_t p = 0; p < t.size ();)
	{
		size_t e = t.find ('\n', p);
		if (e == std::string::npos) e = t.size ();
		if (e > p) openInput (t.substr (p, e - p));
		p = e + 1;
	}
}

static void on_drop (const std::string &files)
{
	for (size_t p = 0; p < files.size ();)
	{
		size_t e = files.find ('\n', p);
		if (e == std::string::npos) e = files.size ();
		if (e > p && !g_pages[s_page]->drop (files.substr (p, e - p))) openInput (files.substr (p, e - p));
		p = e + 1;
	}
}

static void every_second ()
{
	s_st = g_engine.status ();
	s_stats = g_engine.stats ();
	s_unread = false;
	for (auto &c : g_engine.chats ()) s_unread |= c.unread;
	static u32 finished = 0;
	if (g_engine.finished != finished) { finished = g_engine.finished; say (fmt (TR ("Terminé : %s"), g_engine.lastFinished ().c_str ())); }
	static u64 version = 0;
	u64 v = version;
	std::string log = g_engine.log (0, v);
	if (v != version)
	{					// (la dernière ligne du journal, sauf si l'interface vient de dire quelque chose)
		version = v;
		while (!log.empty () && log.back () == '\n') log.pop_back ();
		size_t p = log.rfind ('\n');
		if (nowMs () - s_sayAt > 4000) s_say = clean (log.substr (p == std::string::npos ? 0 : p + 1));
	}
	ui_view_dirty (s_bar);
	ui_view_dirty (s_status);
	g_pages[s_page]->refresh ();
	poll_open ();
}

int main (int argc, char **argv)
{
	const char *home = getenv ("HOME");
	s_dir = std::string (home && *home ? home : "/home") + "/korinedk";
	if (hand_over (argc, argv)) return 0;
	if (!uikit_open (&ui)) return 1;
	netkit_kit_open ();
	s_jet = (const unsigned *) ui_tokens ();
	if (strcmp ((const char *) ui_lang (), "fr")) ui_tr_load ((long) "/apps/korinedk.app/lang/en.txt");	// (le paquet a le sien)
	edk::translate = [] (const char *s) { return TR (s); };
	long scr[4] = { 0, 0, 0, 0 }, w = 1060, h = 700;
	if (ui_screen ((long) scr) >= 0 && scr[0] > 0) { w = std::min (w, scr[0] - 40); h = std::min (h, scr[1] - scr[2] - scr[3] - 60); }
	if (ui_window_ex (-1, -1, w, h, (long) "Korin EDK", WF_RESIZABLE) <= 0) return 1;
	ui_min_size (820, 520);
	ui_on_resize ((long) on_resize, 0);
	ui_menu ((long) MENU);
	s_bar = ui_view (0, 0, 10, 10, 0);
	ui_view_on (s_bar, (long) bar_paint, (long) bar_mouse, 0, 0);
	s_status = ui_view (0, 0, 10, 10, 0);
	ui_view_on (s_status, (long) status_paint, 0, 0, 0);
	Page *(*const make[P_COUNT]) () = { makeNetwork, makeSearch, makeTransfer, makeShared, makeMessages, makeStats, makePlayer };
	for (int i = 0; i < P_COUNT; i++) { g_pages[i] = make[i] (); g_pages[i]->build (); }
	g_pages[s_page]->show (true);
	on_resize (ui.w, ui.h);
	ui_view_flush ();

	g_engine.fetch = http_get;
	g_engine.localNet = [] (u32 &ip, u32 &gw) {
		unsigned char ni[64] = { 0 };
		net_info ((long) ni);
		memcpy (&ip, ni + NI_IP, 4);
		memcpy (&gw, ni + NI_GW, 4);
		return ip != 0;
	};
	struct stat st;
	bool lists = stat ((s_dir + "/settings.ini").c_str (), &st) && firstRun (s_dir);
	if (!g_engine.start (s_dir)) { ui_message ((long) "Korin EDK", (long) TR ("Le dossier de l'app ne peut pas être créé."), UM_OK); return 1; }
	writeFile (s_dir + "/running", "1\n", 2);
	std::thread (watch_open).detach ();
	if (lists)
	{
		Prefs p = g_engine.prefs ();
		g_engine.downloadList (0, p.serverUrl);
		g_engine.downloadList (1, p.nodesUrl);
	}
	for (int i = 1; i < argc; i++) openInput (argv[i]);

	u64 last = 0;
	for (;;)
	{
		long t = ui_event (g_pages[P_PLAYER]->active ? 10 : 100);
		if (t == WEV_CLOSE)
		{
			int n = 0;
			for (auto &f : g_engine.files ()) n += f.active > 0 || f.state == FS_COMPLETING;
			if (!n || confirm (TR ("Quitter Korin EDK"), fmt (TR ("%d téléchargement(s) en cours : ils s'arrêtent, et reprendront au prochain lancement. Quitter ?"), n))) break;
			continue;
		}
		if (t == WEV_THEME) { s_jet = (const unsigned *) ui_tokens (); on_resize (ui.w, ui.h); }
		if (t == WEV_MENU) command (ui_ev_field (&ui, EV_CODE));
		else if (t > 0)
		{
			bool press = t == WEV_KEY && ui_ev_field (&ui, EV_KIND) != 0;
			long code = 0, taken = 0, wd = uikit_w_event (&code, &taken);
			if (wd == s_bar && code == UN_CHANGE) toggle_connection ();
			else if (wd == s_bar && code == UN_ACTIVATE) command (C_PREFS);
			else if (wd && code && s_lists.count (wd))
			{
				s_lists[wd]->picked ();
				g_pages[s_page]->event (wd, code);
			}
			else if (wd && code && code != UN_DROP) g_pages[s_page]->event (wd, code);
			if (t == WEV_DROP && code != UN_CHANGE)
			{
				static char b[1024];
				long kind = 0, n = uikit_drop_get (b, sizeof b - 1, &kind);
				if (n > 0) { b[n] = 0; on_drop (b); }
			}
			if (press && !taken)
			{
				long id = ui_menu_key (0);
				if (id >= 0) command ((int) id);
			}
		}
		else ui_w_idle ();
		g_pages[s_page]->tick ();
		if (nowMs () - last >= 1000) { last = nowMs (); every_second (); }
		ui_view_flush ();
	}
	unlink ((s_dir + "/running").c_str ());
	g_pages[s_page]->leave ();
	say (TR ("Fermeture…"));
	ui_view_flush ();
	g_engine.stop ();
	_exit (0);				// (des fils peuvent encore attendre un connect)
}
