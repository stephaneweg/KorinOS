/*
 * musesetup/main.c -- MuseGadget, l'assistant qui appaire ce PC à la Muse sans commande (docs/MUSEGADGET.md,
 * « L'assistant »). Quatre étapes :
 *   1. Bienvenue : ce qu'il faut (le Bluetooth du PC, Internet, l'app Muse sur le téléphone) et ce que la Muse pourra
 *      faire sur ce PC (des commandes, avec les droits du compte) ;
 *   2. La clé du SDK (mgst_…, gadgets.muse.ai) : facultative, écrite en 0600 dans le dossier d'état
 *      (~/.musegadget/sdk_token), jamais affichée ni passée en argument ;
 *   3. L'appairage : `musegadget pair` lancé ici (deux tubes), sa sortie lue sans attendre ; ses lignes font avancer
 *      une liste d'étapes (annonce Bluetooth, téléphone connecté, confirmation dans l'app, Wi-Fi et compte, terminé)
 *      et vont au journal (une clé mgst_ y serait masquée) ;
 *   4. Terminé : relier le PC à la Muse à chaque ouverture de session (la ligne de /etc/startup.d/musegadget.txt
 *      écrite dans session.auto du compte, comme Réglages > Démarrage le fait, docs/DEMARRAGE.md), et la démarrer
 *      tout de suite (relancée si elle tournait déjà) ; ouvrir Muse Chat.
 * (musesetup.app, pas musegadget.app : son process s'appellerait « musegadget », comme le service.)
 */
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <armpi/syscall.h>
#include <armpi/userconf.h>
#include <uikit.h>

#define TR(s)	((const char *) ui_tr ((long) (s)))

extern char **environ;
static struct ui_vars ui;
static const unsigned char *s_jet;
static unsigned jet (int off) { return *(const unsigned *) (s_jet + off) & 0xFFFFFF; }
static long f_ui (void) { return (long) ui.font; }
static long f_ui_b (void) { return (long) ui.font_b; }

static double now (void)
{
	struct timespec t;
	clock_gettime (CLOCK_MONOTONIC, &t);
	return t.tv_sec + t.tv_nsec / 1e9;
}

#define SERVICE_LINE	"/bin/musegadget run"	/* la ligne de /etc/startup.d/musegadget.txt */
#define SYS_PROCLIST_FROM 0x1F

/* ---- le dossier d'état et la clé --------------------------------------------------------------------------------- */

static char g_state_dir[256];

static void state_dir_init (void)
{
	const char *d = getenv ("MUSEGADGET_STATE_DIR"), *h = getenv ("HOME");
	if (d && *d)
		snprintf (g_state_dir, sizeof g_state_dir, "%s", d);
	else
		snprintf (g_state_dir, sizeof g_state_dir, "%s/.musegadget", h && *h ? h : "/home");
}

static int state_file_size (const char *name)
{
	char p[320];
	struct stat st;
	snprintf (p, sizeof p, "%s/%s", g_state_dir, name);
	return stat (p, &st) == 0 ? (int) st.st_size : -1;
}

static int paired (void) { return state_file_size ("pairing.json") > 0; }
static int has_key (void) { return state_file_size ("sdk_token") > 0; }

/* une clé que gadgets.muse.ai a pu donner (comme _SDK_TOKEN de config.py du SDK) */
static int key_valid (const char *k)
{
	if (strlen (k) != 48 || strncmp (k, "mgst_", 5))
		return 0;
	for (int i = 5; i < 47; i++)
	{
		char c = k[i];
		if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-'))
			return 0;
	}
	return k[47] && strchr ("AEIMQUYcgkosw048", k[47]) != 0;
}

static int key_write (const char *k)
{
	char p[320];
	mkdir (g_state_dir, 0700);
	snprintf (p, sizeof p, "%s/sdk_token", g_state_dir);
	int fd = open (p, O_WRONLY | O_CREAT | O_TRUNC, 0600);
	if (fd < 0)
		return 0;
	fchmod (fd, 0600);
	size_t n = strlen (k);
	int ok = write (fd, k, n) == (ssize_t) n && write (fd, "\n", 1) == 1;
	close (fd);
	return ok;
}

/* ---- le démarrage avec la session (session.auto, session.off, session.manual : docs/DEMARRAGE.md) ---------------- */

static int blank (char c) { return c == ' ' || c == '\t' || c == '\r'; }

/* buf (le fichier entier), line -> 1 si une de ses lignes, sans les blancs autour, est line */
static int list_has_line (const char *buf, const char *line)
{
	size_t n = strlen (line);
	for (const char *p = buf; *p;)
	{
		const char *e = p;
		while (*e && *e != '\n')
			e++;
		const char *b = p, *f = e;
		while (b < f && blank (*b))
			b++;
		while (f > b && blank (f[-1]))
			f--;
		if ((size_t) (f - b) == n && !memcmp (b, line, n))
			return 1;
		p = *e ? e + 1 : e;
	}
	return 0;
}

static long file_read (const char *path, char *buf, long cap)
{
	buf[0] = 0;
	int fd = open (path, O_RDONLY);
	if (fd < 0)
		return 0;
	long n = read (fd, buf, (size_t) cap - 1);
	close (fd);
	if (n < 0)
		n = 0;
	buf[n] = 0;
	return n;
}

/* la liste personnelle name (« session.auto ») : line ajoutée (on) ou retirée -> 1, 0 en erreur */
static int list_set (const char *name, const char *line, int on)
{
	static char in[8192], out[8192 + 256];
	char rp[256], wp[256];
	korin_conf_path (name, rp, sizeof rp, 0);
	file_read (rp, in, sizeof in);
	if (strncmp (rp, "/etc/", 5) && list_has_line (in, line) == on)
		return 1;
	char *o = out;
	for (const char *p = in; *p;)
	{
		const char *e = p;
		while (*e && *e != '\n')
			e++;
		const char *next = *e ? e + 1 : e;
		char one[256];
		size_t l = (size_t) (e - p) < sizeof one - 1 ? (size_t) (e - p) : sizeof one - 1;
		memcpy (one, p, l);
		one[l] = 0;
		if (!list_has_line (one, line))
		{
			memcpy (o, p, (size_t) (next - p));
			o += next - p;
		}
		p = next;
	}
	if (on)
	{
		if (o == out)
			o += sprintf (o, "# Type de demarrage (Reglages > Demarrage, docs/DEMARRAGE.md) : une ligne du fichier de demarrage par entree\n");
		else if (o[-1] != '\n')
			*o++ = '\n';
		o += sprintf (o, "%s\n", line);
	}
	*o = 0;
	korin_conf_path (name, wp, sizeof wp, 1);
	int fd = open (wp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (fd < 0)
		return 0;
	size_t n = (size_t) (o - out);
	int ok = write (fd, out, n) == (ssize_t) n;
	close (fd);
	return ok;
}

static int autostart_on (void)
{
	static char buf[8192];
	char p[256];
	file_read (korin_conf_path ("session.auto", p, sizeof p, 0), buf, sizeof buf);
	if (!list_has_line (buf, SERVICE_LINE))
		return 0;
	file_read (korin_conf_path ("session.off", p, sizeof p, 0), buf, sizeof buf);
	if (list_has_line (buf, SERVICE_LINE))
		return 0;
	file_read (korin_conf_path ("session.manual", p, sizeof p, 0), buf, sizeof buf);
	return !list_has_line (buf, SERVICE_LINE);
}

static int autostart_set (int on)
{
	int ok = list_set ("session.auto", SERVICE_LINE, on);
	if (on)		/* (Automatique : ni désactivé ni manuel) */
		ok = list_set ("session.off", SERVICE_LINE, 0) && list_set ("session.manual", SERVICE_LINE, 0) && ok;
	return ok;
}

/* ---- le service : tourne-t-il, l'arrêter, le lancer -------------------------------------------------------------- */

/* les pid des process « musegadget » (un script garde son nom de process), hors pid skip -> leur nombre */
static int service_pids (long *out, int max, long skip)
{
	enum { PF_N = 16 };
	long list[PF_N * 8];		/* 64 octets par process : pid, …, nom (+24, 32 octets) */
	long from = 0;
	int k = 0;
	for (;;)
	{
		long n = armpi_syscall (SYS_PROCLIST_FROM, (long) list, PF_N, from, 0, 0, 0);
		if (n <= 0)
			break;
		for (long i = 0; i < n; i++)
		{
			const long *e = list + i * 8;
			from = e[0] & 0xFFFF;
			char name[33];
			memcpy (name, (const char *) (e + 3), 32);
			name[32] = 0;
			if (!strcmp (name, "musegadget") && e[0] != skip && e[0] != (long) getpid () && k < max)
				out[k++] = e[0];
		}
		if (n < PF_N)
			break;
	}
	return k;
}

static long g_pair_pid;			/* (l'appairage en cours est aussi un « musegadget ») */

static int service_running (void)
{
	long p[8];
	return service_pids (p, 8, g_pair_pid) > 0;
}

static void service_stop (void)
{
	long p[8];
	int n = service_pids (p, 8, g_pair_pid);
	for (int i = 0; i < n; i++)
		kill ((pid_t) p[i], SIGTERM);
	for (int t = 0; t < 30 && service_pids (p, 8, g_pair_pid); t++)
		usleep (100000);
}

static int spawn_detached (const char *path, const char *arg)
{
	char *argv[3] = { (char *) path, (char *) arg, NULL };
	pid_t pid;
	return posix_spawn (&pid, path, NULL, NULL, argv, environ) == 0;
}

/* ---- la fenêtre -------------------------------------------------------------------------------------------------- */

enum { P_WELCOME, P_KEY, P_PAIR, P_DONE, P_COUNT };
static int g_page;
static int W = 640, H = 540, PAD = 24, PX, CTL;

static long w_intro, w_already, w_warn, w_skip;
static long w_keyl, w_key, w_keystate, w_keyhelp;
static long w_ble, w_steps, w_pairbtn, w_pairstate, w_log;
static long w_done, w_auto, w_now, w_notice, w_chat;
static long w_prev, w_next;

/* l'appairage */
enum { ST_OPEN, ST_CONNECTED, ST_CONFIRMED, ST_ACCOUNT, ST_COMPLETE, ST_N };
static int g_reached = -1;		/* la dernière étape atteinte */
static int g_pairing, g_pair_ok, g_pair_failed;
static int g_pair_out = -1;
static char g_ble_name[64];
static char g_fail[240];
static char g_last[240];		/* la dernière ligne lue (la raison d'un échec inconnu) */
static char g_hint[240];

#define LOG_MAX 24576
static char logbuf[LOG_MAX + 8];
static long log_len;

static void log_add (const char *s)
{
	char line[400];
	snprintf (line, sizeof line, "%s", s);
	for (char *m = strstr (line, "mgst_"); m; m = strstr (m + 5, "mgst_"))	/* (une clé : masquée) */
		for (char *c = m + 5; *c && *c != ' ' && *c != '"' && *c != '\''; c++)
			*c = '*';
	long n = (long) strlen (line);
	if (log_len + n + 1 >= LOG_MAX)
	{
		long cut = log_len - LOG_MAX / 2;
		while (cut < log_len && logbuf[cut] != '\n')
			cut++;
		if (cut < log_len)
			cut++;
		memmove (logbuf, logbuf + cut, (size_t) (log_len - cut));
		log_len -= cut;
	}
	memcpy (logbuf + log_len, line, (size_t) n);
	log_len += n;
	logbuf[log_len++] = '\n';
	logbuf[log_len] = 0;
	ui_w_set_text (w_log, (long) logbuf);
	ui_textarea_goto (w_log, log_len);
	ui_w_draw (w_log);
}

static const char *step_text (int i)
{
	switch (i)
	{
	case ST_OPEN: return TR ("Le PC s'annonce en Bluetooth");
	case ST_CONNECTED: return TR ("Le téléphone est connecté");
	case ST_CONFIRMED: return TR ("Appairage confirmé dans l'app Muse");
	case ST_ACCOUNT: return TR ("Wi-Fi et compte reçus");
	default: return TR ("Ce PC est appairé à la Muse");
	}
}

static long steps_paint (long v, long wl, long hl)
{
	(void) v;
	int w = (int) wl, h = (int) hl, row = h / ST_N;
	ui_fill (0, 0, w, h, jet (TJ_FACE));
	int pulse = (int) (now () * 2) & 1;
	for (int i = 0; i < ST_N; i++)
	{
		int y = i * row, cy = y + row / 2;
		int done = i <= g_reached, cur = g_pairing && i == g_reached + 1;
		unsigned c = done ? jet (TJ_SUCCESS) : cur ? jet (TJ_ACCENT) : jet (TJ_LINE);
		if (cur && pulse)
			ui_rbox (2, cy - 7, 14, 14, 7, jet (TJ_FACE), c);
		else
			ui_rbox (2, cy - 7, 14, 14, 7, done || cur ? c : jet (TJ_FACE), c);
		ui_text ((long) step_text (i), 28, cy + PX / 2 - 1, done ? jet (TJ_TEXT1) : cur ? jet (TJ_TEXT1) : jet (TJ_TEXT3),
			 PX, done || cur ? f_ui_b () : f_ui (), w - 30);
	}
	return 0;
}

static void reach (int s)
{
	if (s > g_reached)
	{
		g_reached = s;
		ui_view_dirty (w_steps);
	}
}

/* ---- les textes selon l'état ------------------------------------------------------------------------------------- */

static void texts (void)
{
	char b[600];
	ui_w_set_text (w_already, (long) (paired () ? TR ("Ce PC est déjà appairé à une Muse. Vous pouvez l'appairer de nouveau "
		"(Suivant), ou seulement choisir s'il se relie à la Muse au démarrage.") : ""));
	ui_w_set_text (w_keystate, (long) (has_key () ? TR ("Une clé est déjà enregistrée (elle n'est jamais affichée) : laissez "
		"le champ vide pour la garder.") : TR ("Aucune clé enregistrée. Sans clé, l'appairage marche encore, mais la Muse "
		"prévient que les gadgets sans clé cesseront de l'être.")));
	if (*g_ble_name)
		snprintf (b, sizeof b, TR ("Sur le téléphone, ouvrez l'app Muse, ajoutez un gadget et choisissez « %s ». Confirmez "
			"l'appairage, puis, pour le Wi-Fi, choisissez « réseau actuel »."), g_ble_name);
	else
		snprintf (b, sizeof b, "%s", TR ("Lancez l'appairage : le PC s'annonce en Bluetooth pendant 10 minutes. Sur le "
			"téléphone, ouvrez l'app Muse, ajoutez un gadget et choisissez le nom MuseGadget… affiché ici. Confirmez, "
			"puis, pour le Wi-Fi, choisissez « réseau actuel »."));
	ui_w_set_text (w_ble, (long) b);
	const char *ps = g_pair_ok ? TR ("C'est fait : ce PC est appairé à votre Muse. Suivant.")
		: g_pair_failed ? g_fail
		: g_pairing ? (*g_hint ? g_hint : TR ("Appairage en cours…"))
		: "";
	ui_w_set_text (w_pairstate, (long) ps);
	ui_w_set_text (w_pairbtn, (long) (g_pairing ? TR ("Annuler") : g_pair_failed ? TR ("Réessayer")
		: paired () ? TR ("Appairer de nouveau") : TR ("Lancer l'appairage")));
	ui_w_enable (w_pairbtn, !g_pair_ok);
	int run = service_running ();
	snprintf (b, sizeof b, "%s", run ? TR ("Démarrer maintenant (elle tourne déjà : elle sera relancée)") : TR ("Démarrer maintenant"));
	ui_w_set_text (w_now, (long) b);
	ui_w_enable (w_prev, g_page > P_WELCOME && !g_pairing);
	ui_w_enable (w_next, g_page != P_PAIR || g_pair_ok);
	ui_w_set_text (w_next, (long) (g_page == P_DONE ? TR ("Terminer") : TR ("Suivant")));
}

static long *const page_widgets[P_COUNT][6] = {
	{ &w_intro, &w_already, &w_warn, &w_skip, 0 },
	{ &w_keyl, &w_key, &w_keystate, &w_keyhelp, 0 },
	{ &w_ble, &w_steps, &w_pairbtn, &w_pairstate, &w_log, 0 },
	{ &w_done, &w_auto, &w_now, &w_notice, &w_chat, 0 },
};

static const char *page_title (int p)
{
	switch (p)
	{
	case P_WELCOME: return TR ("Appairer ce PC à la Muse");
	case P_KEY: return TR ("La clé du SDK Muse");
	case P_PAIR: return TR ("L'appairage");
	default: return TR ("C'est prêt");
	}
}

static int TOP (void) { return PAD + 2 * PX + 44; }

static void lay_out (void)
{
	int x = PAD, rw = W - 2 * PAD, y = TOP (), lh = PX + 8;
	for (int p = 0; p < P_COUNT; p++)
		for (int i = 0; page_widgets[p][i]; i++)
			ui_w_show (*page_widgets[p][i], p == g_page);
	if (!paired ())
		ui_w_show (w_skip, 0);
	switch (g_page)
	{
	case P_WELCOME:
		ui_w_move (w_intro, x, y, rw, 5 * lh);
		y += 5 * lh + 8;
		ui_w_move (w_warn, x, y, rw, 3 * lh);
		y += 3 * lh + 12;
		ui_w_move (w_already, x, y, rw, 2 * lh);
		y += 2 * lh + 8;
		ui_w_move (w_skip, x, y, (int) ui_text_width ((long) TR ("Régler seulement le démarrage"), PX, f_ui ()) + 32, CTL);
		break;
	case P_KEY:
		ui_w_move (w_keyhelp, x, y, rw, 3 * lh);
		y += 3 * lh + 10;
		ui_w_move (w_keyl, x, y, rw, lh);
		y += lh + 2;
		ui_w_move (w_key, x, y, rw, CTL);
		y += CTL + 8;
		ui_w_move (w_keystate, x, y, rw, 3 * lh);
		break;
	case P_PAIR:
		ui_w_move (w_ble, x, y, rw, 3 * lh);
		y += 3 * lh + 8;
		ui_w_move (w_steps, x, y, rw - 190, ST_N * (PX + 12));
		ui_w_move (w_pairbtn, x + rw - 180, y, 180, CTL);
		y += ST_N * (PX + 12) + 6;
		ui_w_move (w_pairstate, x, y, rw, 2 * lh);
		y += 2 * lh + 4;
		ui_w_move (w_log, x, y, rw, H - y - PAD - CTL - 16 > 50 ? H - y - PAD - CTL - 16 : 50);
		break;
	case P_DONE:
		ui_w_move (w_done, x, y, rw, 2 * lh);
		y += 2 * lh + 10;
		ui_w_move (w_auto, x, y, rw, CTL);
		y += CTL + 4;
		ui_w_move (w_now, x, y, rw, CTL);
		y += CTL + 12;
		ui_w_move (w_notice, x, y, rw, 4 * lh);
		y += 4 * lh + 10;
		ui_w_move (w_chat, x, y, (int) ui_text_width ((long) TR ("Ouvrir Muse Chat"), PX, f_ui ()) + 32, CTL);
		break;
	}
	int bw = (int) ui_text_width ((long) TR ("Précédent"), PX, f_ui ()) + 36;
	ui_w_move (w_prev, PAD, H - PAD - CTL, bw, CTL);
	ui_w_move (w_next, W - PAD - bw, H - PAD - CTL, bw, CTL);
}

static void repaint (void)
{
	texts ();
	lay_out ();
	ui_fill (0, 0, W, H, jet (TJ_FACE));
	int big = PX + 7;
	ui_text ((long) page_title (g_page), PAD, PAD + big, jet (TJ_TEXT1), big, f_ui_b (), W - 2 * PAD);
	char s[80];
	snprintf (s, sizeof s, TR ("Étape %d sur %d"), g_page + 1, P_COUNT);
	ui_text ((long) s, PAD, PAD + big + PX + 10, jet (TJ_TEXT3), PX, f_ui (), W - 2 * PAD);
	ui_fill (PAD, TOP () - 12, W - 2 * PAD, 1, jet (TJ_LINE));
	ui_fill (PAD, H - PAD - CTL - 12, W - 2 * PAD, 1, jet (TJ_LINE));
	ui_w_draw (0);
	ui_view_dirty (w_steps);
	ui_view_flush ();
	ui_update_all ();
}

static void go (int p)
{
	g_page = p;
	if (p == P_KEY)
		ui_w_focus (w_key);
	if (p == P_DONE)
	{
		ui_w_set_value (w_auto, autostart_on ());
		ui_w_set_value (w_now, !service_running () || g_pair_ok);
	}
	repaint ();
}

/* ---- musegadget pair --------------------------------------------------------------------------------------------- */

static char inbuf[16384];
static size_t in_len;

static void pair_line (char *s)
{
	size_t n = strlen (s);
	while (n && (s[n - 1] == '\r' || s[n - 1] == ' '))
		s[--n] = 0;
	if (!n)
		return;
	log_add (s);
	snprintf (g_last, sizeof g_last, "%s", s);
	const char *m;
	if (strstr (s, "Setup open for"))
		reach (ST_OPEN);
	if ((m = strstr (s, "and choose ")) || (m = strstr (s, "annonce sous le nom ")))
	{
		const char *nm = strstr (s, "and choose ") ? strstr (s, "and choose ") + 11 : strstr (s, "annonce sous le nom ") + 20;
		size_t k = 0;
		while (nm[k] && nm[k] != ' ' && nm[k] != '.' && k < sizeof g_ble_name - 1)
			k++;
		memcpy (g_ble_name, nm, k);
		g_ble_name[k] = 0;
		reach (ST_OPEN);
		*g_hint = 0;
	}
	if (strstr (s, " connecté") && !strstr (s, "déconnecté"))
	{
		reach (ST_CONNECTED);
		snprintf (g_hint, sizeof g_hint, "%s", TR ("Téléphone connecté : confirmez l'appairage dans l'app Muse."));
	}
	if (strstr (s, "déconnecté") && g_reached < ST_COMPLETE)
		snprintf (g_hint, sizeof g_hint, "%s", TR ("Le téléphone s'est déconnecté. L'appairage reste ouvert : recommencez "
			"depuis l'app Muse."));
	if (strstr (s, "pairing confirmed"))
	{
		reach (ST_CONFIRMED);
		snprintf (g_hint, sizeof g_hint, "%s", TR ("Confirmé. Dans l'app, choisissez « réseau actuel » pour le Wi-Fi."));
	}
	if (strstr (s, "wifi_scan_result"))
		snprintf (g_hint, sizeof g_hint, "%s", TR ("Dans l'app, choisissez « réseau actuel » pour le Wi-Fi."));
	if (strstr (s, "provision") || strstr (s, "auth_ok"))
	{
		reach (ST_ACCOUNT);
		snprintf (g_hint, sizeof g_hint, "%s", TR ("Wi-Fi et compte reçus : le PC s'inscrit auprès de la Muse…"));
	}
	if (strstr (s, "setup complete") || !strcmp (s, "Paired."))
		reach (ST_COMPLETE);
	if (strstr (s, "Already paired"))
		snprintf (g_fail, sizeof g_fail, "%s", TR ("Ce PC est déjà appairé."));
	else if (strstr (s, "Can't pair"))
		snprintf (g_fail, sizeof g_fail, "%s", TR ("La Muse refuse la clé du SDK : revenez à l'étape précédente et collez-la de nouveau."));
	else if (strstr (s, "Setup window closed"))
		snprintf (g_fail, sizeof g_fail, "%s", TR ("L'appairage s'est fermé sans aboutir (10 minutes). Réessayez."));
	else if (strstr (s, "provisioning failed"))
		snprintf (g_fail, sizeof g_fail, "%s", TR ("L'inscription auprès de la Muse a échoué (Internet ?). Réessayez."));
	else if (strstr (s, "btdev s'est arrêté"))
		snprintf (g_fail, sizeof g_fail, "%s", TR ("Le Bluetooth s'est arrêté."));
}

static void pair_start (void)
{
	int to[2];
	if (pipe (to))
		return;
	posix_spawn_file_actions_t fa;
	posix_spawn_file_actions_init (&fa);
	posix_spawn_file_actions_addopen (&fa, 0, "/dev/null", O_RDONLY, 0);
	posix_spawn_file_actions_adddup2 (&fa, to[1], 1);
	posix_spawn_file_actions_adddup2 (&fa, to[1], 2);
	posix_spawn_file_actions_addclose (&fa, to[0]);
	posix_spawn_file_actions_addclose (&fa, to[1]);
	char *argv[7] = { "/bin/python3", "-I", "-u", "/bin/musegadget", "pair", paired () ? "--force" : NULL, NULL };
	pid_t pid;
	int e = posix_spawn (&pid, argv[0], &fa, NULL, argv, environ);
	posix_spawn_file_actions_destroy (&fa);
	close (to[1]);
	if (e)
	{
		close (to[0]);
		g_pair_failed = 1;
		snprintf (g_fail, sizeof g_fail, "%s", TR ("Impossible de lancer musegadget (paquet musegadget, /bin/python3)."));
		return;
	}
	g_pair_pid = pid;
	g_pair_out = to[0];
	fcntl (g_pair_out, F_SETFL, fcntl (g_pair_out, F_GETFL) | O_NONBLOCK);
	g_pairing = 1;
	g_pair_ok = g_pair_failed = 0;
	g_reached = -1;
	*g_fail = *g_hint = *g_last = 0;
	in_len = 0;
	log_add (TR ("— musegadget pair —"));
}

static void pair_finished (int code)
{
	g_pairing = 0;
	g_pair_pid = 0;
	if (code == 0 && paired ())
	{
		g_pair_ok = 1;
		reach (ST_COMPLETE);
	}
	else
	{
		g_pair_failed = 1;
		if (!*g_fail)
			snprintf (g_fail, sizeof g_fail, "%s%s%s", TR ("L'appairage n'a pas abouti"), *g_last ? " : " : ".", g_last);
	}
	repaint ();
}

static void pair_poll (void)
{
	if (g_pair_out < 0)
		return;
	int changed = 0;
	for (int k = 0; k < 16; k++)
	{
		if (in_len >= sizeof inbuf - 1)
			in_len = 0;
		ssize_t r = read (g_pair_out, inbuf + in_len, sizeof inbuf - 1 - in_len);
		if (r < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR))
			break;
		if (r <= 0)
		{
			close (g_pair_out);
			g_pair_out = -1;
			int st = 0;
			waitpid ((pid_t) g_pair_pid, &st, 0);
			pair_finished (WIFEXITED (st) ? WEXITSTATUS (st) : -1);
			return;
		}
		in_len += (size_t) r;
		inbuf[in_len] = 0;
		char *p = inbuf, *nl;
		while ((nl = memchr (p, '\n', in_len - (size_t) (p - inbuf))))
		{
			*nl = 0;
			pair_line (p);
			p = nl + 1;
			changed = 1;
		}
		in_len -= (size_t) (p - inbuf);
		memmove (inbuf, p, in_len);
	}
	if (changed)
		repaint ();
}

static void pair_cancel (void)
{
	if (!g_pair_pid)
		return;
	kill ((pid_t) g_pair_pid, SIGINT);	/* (le SDK ferme l'annonce Bluetooth) */
	for (int i = 0; i < 40; i++)
	{
		int st;
		if (waitpid ((pid_t) g_pair_pid, &st, WNOHANG) == g_pair_pid)
		{
			g_pair_pid = 0;
			break;
		}
		usleep (100000);
	}
	if (g_pair_pid)
	{
		kill ((pid_t) g_pair_pid, SIGKILL);
		waitpid ((pid_t) g_pair_pid, NULL, 0);
	}
	if (g_pair_out >= 0)
	{
		close (g_pair_out);
		g_pair_out = -1;
	}
	g_pair_pid = 0;
	g_pairing = 0;
	g_pair_failed = 1;
	snprintf (g_fail, sizeof g_fail, "%s", TR ("Appairage annulé."));
	log_add (TR ("— annulé —"));
}

/* ---- les actions ------------------------------------------------------------------------------------------------- */

static int key_page_next (void)
{
	const char *k = (const char *) ui_w_get_text (w_key);
	char key[128];
	snprintf (key, sizeof key, "%s", k ? k : "");
	char *b = key, *e = key + strlen (key);
	while (*b == ' ' || *b == '\t')
		b++;
	while (e > b && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\n' || e[-1] == '\r'))
		*--e = 0;
	int ok = 1;
	if (*b)
	{
		if (!key_valid (b))
		{
			ui_message ((long) TR ("La clé du SDK"), (long) TR ("Ce n'est pas une clé de gadgets.muse.ai (mgst_ suivi de 43 "
				"caractères). Copiez-la de nouveau."), 0);
			ok = 0;
		}
		else if (!key_write (b))
		{
			ui_message ((long) TR ("La clé du SDK"), (long) TR ("Impossible d'écrire la clé dans le dossier ~/.musegadget."), 0);
			ok = 0;
		}
	}
	memset (key, 0, sizeof key);
	if (ok)
		ui_w_set_text (w_key, (long) "");
	return ok;
}

static int finish (void)
{
	int on = (int) ui_w_get_value (w_auto), start = (int) ui_w_get_value (w_now);
	if (!autostart_set (on))
	{
		ui_message ((long) TR ("MuseGadget"), (long) TR ("Impossible d'enregistrer le démarrage (HOME:/etc/session.auto)."), 0);
		return 0;
	}
	if (start)
	{
		if (!paired ())
		{
			ui_message ((long) TR ("MuseGadget"), (long) TR ("Ce PC n'est pas encore appairé : rien à démarrer."), 0);
			return 1;
		}
		service_stop ();
		if (!spawn_detached ("/bin/musegadget", "run"))
			ui_message ((long) TR ("MuseGadget"), (long) TR ("Impossible de lancer musegadget run."), 0);
	}
	return 1;
}

/* -> 0 : fermer */
static int control (long w, long code)
{
	if (w == w_auto || w == w_now)
		return 1;
	if (code != UN_ACTIVATE)
		return 1;
	if (w == w_prev && g_page > P_WELCOME && !g_pairing)
		go (g_page - 1);
	else if (w == w_skip)
		go (P_DONE);
	else if (w == w_next || (w == w_key && g_page == P_KEY))
	{
		if (g_page == P_KEY && !key_page_next ())
			return 1;
		if (g_page == P_PAIR && !g_pair_ok)
			return 1;
		if (g_page == P_DONE)
			return !finish ();
		go (g_page + 1);
	}
	else if (w == w_pairbtn)
	{
		if (g_pairing)
			pair_cancel ();
		else
			pair_start ();
		repaint ();
	}
	else if (w == w_chat)
		spawn_detached ("/apps/musechat.app/main", NULL);
	return 1;
}

int main (void)
{
	signal (SIGPIPE, SIG_IGN);
	if (!uikit_open (&ui))
		return 1;
	{
		char lang[80];
		snprintf (lang, sizeof lang, "/apps/musesetup.app/lang-%s.txt", (const char *) ui_lang ());
		ui_tr_load ((long) lang);
	}
	s_jet = (const unsigned char *) ui_tokens ();
	PX = (int) ui_metric (UMT_PX);
	if (PX < 11)
		PX = 13;
	CTL = (int) ui_metric (UMT_CTL);
	if (CTL < 26)
		CTL = 26;
	W = 560 + 6 * PX;
	H = 420 + 9 * PX;
	state_dir_init ();
	if (ui_window_ex (-1, -1, W, H, (long) "MuseGadget", 0) <= 0)
		return 1;
	W = (int) ui.w;
	H = (int) ui.h;

	w_intro = ui_label (0, 0, 10, 10, (long) TR ("Cet assistant fait de ce PC un gadget de votre Muse, sans commande à taper. "
		"Il faut : le Bluetooth du PC (paquet bluetooth), une connexion à Internet, et l'app Muse sur votre téléphone, "
		"près du PC. Une clé du SDK (gadgets.muse.ai) est conseillée. L'appairage prend une à deux minutes."), ULB_WRAP);
	w_warn = ui_label (0, 0, 10, 10, (long) TR ("Une fois relié, la Muse peut lancer des commandes et des apps sur ce PC, avec "
		"les droits de votre compte. Gardez une copie de vos fichiers importants."), ULB_WRAP | ULB_DIM);
	w_already = ui_label (0, 0, 10, 10, (long) "", ULB_WRAP | ULB_BOLD);
	w_skip = ui_pushbutton (0, 0, 80, CTL, (long) TR ("Régler seulement le démarrage"), 0);
	w_keyhelp = ui_label (0, 0, 10, 10, (long) TR ("Sur gadgets.muse.ai, créez une clé pour ce gadget et collez-la ci-dessous. "
		"Elle reste sur ce PC, dans votre dossier ~/.musegadget, lisible par vous seul. Facultatif : Suivant sans rien "
		"coller."), ULB_WRAP);
	w_keyl = ui_label (0, 0, 10, 20, (long) TR ("Clé du SDK (mgst_…)"), ULB_BOLD);
	w_key = ui_textbox (0, 0, 10, CTL, UTF_PASSWORD);
	ui_textbox_hint (w_key, (long) TR ("collez la clé de gadgets.muse.ai"));
	w_keystate = ui_label (0, 0, 10, 10, (long) "", ULB_WRAP | ULB_DIM);
	w_ble = ui_label (0, 0, 10, 10, (long) "", ULB_WRAP);
	w_steps = ui_view (0, 0, 10, 10, 0);
	ui_view_on (w_steps, (long) steps_paint, 0, 0, 0);
	w_pairbtn = ui_pushbutton (0, 0, 80, CTL, (long) TR ("Lancer l'appairage"), UB_DEFAULT);
	w_pairstate = ui_label (0, 0, 10, 10, (long) "", ULB_WRAP | ULB_BOLD);
	w_log = ui_textarea (0, 0, 10, 10, UTF_READONLY | UTF_MONO | UTA_VSCROLL);
	w_done = ui_label (0, 0, 10, 10, (long) TR ("Ce PC est appairé à votre Muse. Pour qu'elle puisse s'en servir, le service "
		"MuseGadget doit tourner."), ULB_WRAP);
	w_auto = ui_checkbox (0, 0, 0, 0, (long) TR ("Relier ce PC à la Muse à chaque ouverture de session"), 0);
	w_now = ui_checkbox (0, 0, 0, 0, (long) TR ("Démarrer maintenant"), 1);
	w_notice = ui_label (0, 0, 10, 10, (long) TR ("Vous pourrez changer ce choix dans Réglages › Démarrage (MuseGadget : "
		"Automatique, Manuel ou Désactivé), et l'y arrêter à tout moment. Tant qu'il tourne, la Muse peut lancer des "
		"commandes sur ce PC avec les droits de votre compte."), ULB_WRAP | ULB_DIM);
	w_chat = ui_pushbutton (0, 0, 80, CTL, (long) TR ("Ouvrir Muse Chat"), 0);
	w_prev = ui_pushbutton (0, 0, 80, CTL, (long) TR ("Précédent"), 0);
	w_next = ui_pushbutton (0, 0, 80, CTL, (long) TR ("Suivant"), UB_DEFAULT);
	go (P_WELCOME);

	int run = 1;
	double last = 0;
	while (run)
	{
		long t = ui_event (g_pairing ? 100 : 400);
		pair_poll ();
		if (t == WEV_CLOSE)
			break;
		if (t == WEV_THEME)
		{
			s_jet = (const unsigned char *) ui_tokens ();
			repaint ();
		}
		else if (t > 0)
		{
			long code = 0, taken = 0;
			long w = uikit_w_event (&code, &taken);
			if (code)
				run = control (w, code);
		}
		else
			ui_w_idle ();
		if (g_pairing && now () - last > 0.5)	/* (l'étape en cours clignote) */
		{
			last = now ();
			ui_view_dirty (w_steps);
		}
		ui_view_flush ();
	}
	if (g_pairing)
		pair_cancel ();
	return 0;
}
