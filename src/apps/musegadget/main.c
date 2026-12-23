/*
 * musegadget/main.c -- MuseGadget, la fenêtre du gadget Muse (docs/MUSEGADGET.md, « L'app »).
 *
 * La façade de `musegadget ui` (korin_ui.py), lancé ici avec deux tubes : ses commandes en lignes JSON sur son
 * entrée, ses événements en lignes JSON sur sa sortie (lue sans attendre depuis la boucle). Le programme Python tient
 * tout ce qui touche à la Muse : la clé du SDK (jamais renvoyée ici), l'appairage, le service qui relie le PC à la
 * Muse (`musegadget run`), la conversation, l'avatar, la voix. Fermer la fenêtre ferme son entrée : il s'arrête, et
 * arrête le service qu'il avait lancé.
 *
 * À gauche, l'écran rond du gadget : l'avatar de la Muse (le JPEG que rend korin_service.py, découpé en disque), ou,
 * tant qu'il n'y en a pas, un visage neutre dessiné ici ; autour, un anneau qui dit l'état (couleurs du thème) :
 * gris arrêté, orange qui tourne en connexion, accent relié, rouge en erreur ; il bat quand la Muse parle, s'épaissit
 * avec le micro quand elle écoute, trois points y tournent quand elle réfléchit. Dessous : son nom, ce qu'elle fait,
 * Parler / Raccrocher, et l'avertissement (la Muse lance des commandes sur ce PC). À droite, deux volets :
 * Conversation (des bulles, le champ et Envoyer) et Installation (la clé, l'appairage, le service, le journal).
 *
 *   MUSEGADGET_BRIDGE=script.py : ce script à la place de `musegadget ui` (essais : tools/musegadget/fake_bridge.py)
 */
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <uikit.h>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_NO_SIMD
#define STBI_NO_THREAD_LOCALS
#define STBI_MAX_DIMENSIONS 16384
#include "../media/stb_image.h"

#define TR(s)	((const char *) ui_tr ((long) (s)))

extern char **environ;
static struct ui_vars ui;
static const unsigned char *s_jet;
static unsigned jet (int off) { return *(const unsigned *) (s_jet + off) & 0xFFFFFF; }
static unsigned mix (unsigned a, unsigned b, int n) { return (unsigned) ui_mix (a, b, n); }
static long f_ui (void) { return (long) ui.font; }
static long f_ui_b (void) { return (long) ui.font_b; }

static double now (void)
{
	struct timespec t;
	clock_gettime (CLOCK_MONOTONIC, &t);
	return t.tv_sec + t.tv_nsec / 1e9;
}

/* ---- la mise en page ---------------------------------------------------------------------------------------------- */

#define CV	320			/* l'écran rond : un canevas de CV x CV */
#define LW	360			/* la colonne de gauche */
static int g_ww, g_wh, PX, CTL, PAD = 14;
static int g_tab;			/* 0 : Conversation, 1 : Installation */

enum { M_CHAT = 1, M_SETUP, M_START, M_STOP, M_AVATAR, M_QUIT };

static long w_cv, w_face, w_talk, w_notice, w_tabs;
static long w_chat, w_input, w_send;
static long w_lkey, w_key, w_bkey, w_keystate, w_ble, w_help, w_pair, w_cancel, w_unpair, w_pairstate, w_start, w_stop,
	w_llog, w_log;

/* ---- l'état, tel que le programme d'aide le dit ------------------------------------------------------------------- */

enum { S_STOPPED, S_STARTING, S_CONNECTING, S_CONNECTED, S_ERROR };
enum { V_IDLE, V_CONNECTING, V_LISTENING, V_THINKING, V_SPEAKING, V_ERROR };
static int g_state = S_STOPPED, g_voice = V_IDLE, g_paired, g_pairing;
static char g_name[80] = "Muse", g_detail[200], g_activity[140], g_ble[64], g_node[64], g_version[32];
static char g_token[16] = "none";
static float g_level;			/* le micro, 0..1 (en écoute) */
static double g_streamed;		/* la dernière fois que la réponse de la Muse a avancé */
static int g_bridge_dead;

/* ---- le journal --------------------------------------------------------------------------------------------------- */

#define LOG_MAX 32768
static char logbuf[LOG_MAX + 8];
static long log_len;

static void log_add (const char *s)
{
	long n = (long) strlen (s);
	if (n > LOG_MAX / 4) n = LOG_MAX / 4;
	if (log_len + n + 1 >= LOG_MAX)
	{
		long keep = LOG_MAX / 2, cut = log_len - keep;
		while (cut < log_len && logbuf[cut] != '\n') cut++;
		if (cut < log_len) cut++;
		memmove (logbuf, logbuf + cut, (size_t) (log_len - cut));
		log_len -= cut;
	}
	memcpy (logbuf + log_len, s, (size_t) n);
	log_len += n;
	logbuf[log_len++] = '\n';
	logbuf[log_len] = 0;
	ui_w_set_text (w_log, (long) logbuf);
	ui_textarea_goto (w_log, log_len);
}

/* ---- JSON : les objets plats du programme d'aide ------------------------------------------------------------------ */

typedef struct { const char *k; const char *v; int str; } jkv;

static char *utf8_put (char *o, unsigned c)
{
	if (c < 0x80) *o++ = (char) c;
	else if (c < 0x800) { *o++ = (char) (0xC0 | c >> 6); *o++ = (char) (0x80 | (c & 63)); }
	else if (c < 0x10000) { *o++ = (char) (0xE0 | c >> 12); *o++ = (char) (0x80 | (c >> 6 & 63)); *o++ = (char) (0x80 | (c & 63)); }
	else { *o++ = (char) (0xF0 | c >> 18); *o++ = (char) (0x80 | (c >> 12 & 63)); *o++ = (char) (0x80 | (c >> 6 & 63)); *o++ = (char) (0x80 | (c & 63)); }
	return o;
}

static int hex4 (const char *p, unsigned *v)
{
	*v = 0;
	for (int i = 0; i < 4; i++)
	{
		int c = p[i], d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
		if (d < 0) return 0;
		*v = *v << 4 | (unsigned) d;
	}
	return 1;
}

/* *pp sur le guillemet ouvrant : la chaîne décodée sur place (elle ne s'allonge jamais) ; *pp après le fermant */
static char *jstring (char **pp)
{
	char *r = *pp + 1, *o = *pp, *start = o;
	for (;;)
	{
		char c = *r++;
		if (!c) return NULL;
		if (c == '"') break;
		if (c != '\\') { *o++ = c; continue; }
		c = *r++;
		switch (c)
		{
		case 'n': *o++ = '\n'; break;
		case 't': *o++ = '\t'; break;
		case 'r': *o++ = '\r'; break;
		case 'b': *o++ = '\b'; break;
		case 'f': *o++ = '\f'; break;
		case 'u':
		{
			unsigned u, lo;
			if (!hex4 (r, &u)) return NULL;
			r += 4;
			if (u >= 0xD800 && u < 0xDC00 && r[0] == '\\' && r[1] == 'u' && hex4 (r + 2, &lo) && lo >= 0xDC00 && lo < 0xE000)
			{
				u = 0x10000 + ((u - 0xD800) << 10) + (lo - 0xDC00);
				r += 6;
			}
			else if (u >= 0xD800 && u < 0xE000) u = 0xFFFD;
			o = utf8_put (o, u);
			break;
		}
		case 0: return NULL;
		default: *o++ = c;	/* " \ / */
		}
	}
	*o = 0;
	*pp = r;
	return start;
}

static char *skip_ws (char *p) { while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++; return p; }

/* un objet plat (chaînes, nombres, true, false, null) -> nombre de clés, -1 : autre chose */
static int json_parse (char *s, jkv *kv, int max)
{
	char *p = skip_ws (s);
	if (*p++ != '{') return -1;
	int n = 0;
	p = skip_ws (p);
	if (*p == '}') return 0;
	for (;;)
	{
		if (*p != '"') return -1;
		char *k = jstring (&p);
		if (!k) return -1;
		p = skip_ws (p);
		if (*p++ != ':') return -1;
		p = skip_ws (p);
		char *v;
		int str = 0;
		char end;
		if (*p == '"')
		{
			v = jstring (&p);
			if (!v) return -1;
			str = 1;
			p = skip_ws (p);
			end = *p;
		}
		else if (*p == '{' || *p == '[') return -1;
		else
		{
			v = p;
			while (*p && *p != ',' && *p != '}' && *p != ' ') p++;
			char *e = p;
			p = skip_ws (p);
			end = *p;
			*e = 0;
		}
		if (n < max) { kv[n].k = k; kv[n].v = v; kv[n].str = str; n++; }
		if (end == '}') return n;
		if (end != ',') return -1;
		p = skip_ws (p + 1);
	}
}

static const char *jget (const jkv *kv, int n, const char *k)
{
	for (int i = 0; i < n; i++)
		if (!strcmp (kv[i].k, k))
			return kv[i].str || strcmp (kv[i].v, "null") ? kv[i].v : NULL;
	return NULL;
}

static int jtrue (const jkv *kv, int n, const char *k)
{
	const char *v = jget (kv, n, k);
	return v && !strcmp (v, "true");
}

/* une chaîne JSON (guillemets compris) au bout de o ; -> la fin */
static char *jput (char *o, const char *s)
{
	*o++ = '"';
	for (const unsigned char *p = (const unsigned char *) s; *p; p++)
	{
		if (*p == '"' || *p == '\\') { *o++ = '\\'; *o++ = (char) *p; }
		else if (*p == '\n') { *o++ = '\\'; *o++ = 'n'; }
		else if (*p < 0x20) o += sprintf (o, "\\u%04x", *p);
		else *o++ = (char) *p;
	}
	*o++ = '"';
	return o;
}

/* ---- le programme d'aide : musegadget ui -------------------------------------------------------------------------- */

static pid_t g_pid;
static int g_in = -1, g_out = -1;
static char inbuf[262144];
static size_t in_len;

static int bridge_start (void)
{
	int ti[2], to[2];
	if (pipe (ti) || pipe (to)) return 0;
	posix_spawn_file_actions_t fa;
	posix_spawn_file_actions_init (&fa);
	posix_spawn_file_actions_adddup2 (&fa, ti[0], 0);
	posix_spawn_file_actions_adddup2 (&fa, to[1], 1);
	posix_spawn_file_actions_adddup2 (&fa, to[1], 2);
	posix_spawn_file_actions_addclose (&fa, ti[0]);
	posix_spawn_file_actions_addclose (&fa, ti[1]);
	posix_spawn_file_actions_addclose (&fa, to[0]);
	posix_spawn_file_actions_addclose (&fa, to[1]);
	const char *alt = getenv ("MUSEGADGET_BRIDGE");
	char *argv[6] = { "/bin/python3", "-I", (char *) (alt && *alt ? alt : "/bin/musegadget"), alt && *alt ? NULL : "ui", NULL };
	int e = posix_spawn (&g_pid, argv[0], &fa, NULL, argv, environ);
	posix_spawn_file_actions_destroy (&fa);
	close (ti[0]);
	close (to[1]);
	if (e)
	{
		close (ti[1]);
		close (to[0]);
		g_pid = 0;
		return 0;
	}
	g_in = ti[1];
	g_out = to[0];
	fcntl (g_out, F_SETFL, fcntl (g_out, F_GETFL) | O_NONBLOCK);
	return 1;
}

static void bridge_write (const char *s, size_t n)
{
	while (g_in >= 0 && n)
	{
		ssize_t k = write (g_in, s, n);
		if (k < 0 && errno == EINTR) continue;
		if (k <= 0) { close (g_in); g_in = -1; return; }
		s += k;
		n -= (size_t) k;
	}
}

/* {"cmd": cmd[, key: val]} */
static void cmd (const char *name, const char *key, const char *val)
{
	size_t n = 64 + strlen (name) + (key ? strlen (key) + 6 * strlen (val) : 0);
	char *b = malloc (n), *o = b;
	if (!b) return;
	o += sprintf (o, "{\"cmd\":");
	o = jput (o, name);
	if (key) { *o++ = ','; o = jput (o, key); *o++ = ':'; o = jput (o, val); }
	*o++ = '}';
	*o++ = '\n';
	bridge_write (b, (size_t) (o - b));
	free (b);
}

/* ---- la conversation ---------------------------------------------------------------------------------------------- */

typedef struct { int muse, done, h, hw; char id[80]; char *text; } bubble;
#define MAX_BUBBLES 300
static bubble bubbles[MAX_BUBBLES];
static int nb, g_scroll, g_total, g_stick = 1;

static bubble *bubble_add (int muse, const char *id, const char *text)
{
	if (nb == MAX_BUBBLES)
	{
		free (bubbles[0].text);
		memmove (bubbles, bubbles + 1, sizeof (bubble) * (MAX_BUBBLES - 1));
		nb--;
	}
	bubble *b = &bubbles[nb++];
	memset (b, 0, sizeof *b);
	b->muse = muse;
	snprintf (b->id, sizeof b->id, "%s", id ? id : "");
	b->text = strdup (text ? text : "");
	return b;
}

static void bubble_set (bubble *b, const char *text, int done)
{
	free (b->text);
	b->text = strdup (text);
	b->done = done;
	b->hw = 0;
}

static int BP (void) { return 9; }

/* une bulle : sa largeur de texte pour la largeur de vue width */
static int bubble_tw (bubble *b, int width)
{
	int maxw = width * 3 / 4 - 2 * BP ();
	if (maxw < 60) maxw = 60;
	const char *t = *b->text ? b->text : "…";
	if (!strchr (t, '\n'))
	{
		int w = (int) ui_text_width ((long) t, PX, f_ui ());
		if (w < maxw) return w + 2;
	}
	return maxw;
}

static int bubble_h (bubble *b, int width)
{
	if (b->hw != width)
	{
		const char *t = *b->text ? b->text : "…";
		b->h = (int) ui_text_wrap ((long) t, 0, 0, bubble_tw (b, width), 0, f_ui (), PX, 1) + 2 * BP ();
		if (b->h < PX + 2 * BP ()) b->h = PX + 2 * BP ();
		b->hw = width;
	}
	return b->h;
}

static void chat_relayout (int width, int height)
{
	int y = PAD;
	for (int i = 0; i < nb; i++) y += bubble_h (&bubbles[i], width) + 8;
	g_total = y + PAD;
	int most = g_total > height ? g_total - height : 0;
	if (g_stick || g_scroll > most) g_scroll = most;
	if (g_scroll < 0) g_scroll = 0;
	g_stick = g_scroll >= most;
}

static long chat_paint (long v, long wl, long hl)
{
	(void) v;
	int width = (int) wl, height = (int) hl;
	unsigned bg = jet (TJ_SURFACE);
	ui_fill (0, 0, width, height, bg);
	chat_relayout (width, height);
	if (!nb)
	{
		const char *t = TR ("Écrivez à votre Muse, ou appuyez sur Parler.");
		int tw = (int) ui_text_width ((long) t, PX, f_ui ());
		ui_text ((long) t, (width - tw) / 2 > PAD ? (width - tw) / 2 : PAD, height / 2, jet (TJ_TEXT3), PX, f_ui (), width - 2 * PAD);
	}
	int y = PAD - g_scroll;
	for (int i = 0; i < nb; i++)
	{
		bubble *b = &bubbles[i];
		int h = bubble_h (b, width), tw = bubble_tw (b, width), bw = tw + 2 * BP ();
		if (y + h >= 0 && y < height)
		{
			int x = b->muse ? PAD : width - PAD - bw;
			unsigned fill = b->muse ? jet (TJ_SUNKEN) : jet (TJ_ACCENT), ink = b->muse ? jet (TJ_TEXT1) : jet (TJ_ACCENT_INK);
			ui_rbox (x, y, bw, h, 10, fill, fill);
			ui_text_wrap ((long) (*b->text ? b->text : "…"), x + BP (), y + BP (), tw, ink, f_ui (), PX, 0);
		}
		y += h + 8;
	}
	if (g_total > height && height > 20)
	{
		int th = height * height / g_total;
		if (th < 24) th = 24;
		int ty = (int) ((long) (height - th) * g_scroll / (g_total - height));
		ui_rbox (width - 6, ty + 2, 4, th - 4, 2, jet (TJ_LINE), jet (TJ_LINE));
	}
	ui_frame (0, 0, width, height, jet (TJ_LINE));
	return 0;
}

static long chat_wheel (long v, long n)
{
	(void) v;
	g_stick = 0;
	g_scroll -= (int) n * 48;
	ui_view_dirty (w_chat);
	return 0;
}

static void chat_changed (void) { g_stick = 1; ui_view_dirty (w_chat); }

static void do_send (void)
{
	const char *t = (const char *) ui_w_get_text (w_input);
	if (!t || !*t) return;
	if (g_state != S_CONNECTED)
	{
		log_add (TR ("Message non envoyé : la Muse n'est pas reliée."));
		return;
	}
	char *copy = strdup (t);
	bubble_add (0, "", copy);
	cmd ("send", "text", copy);
	free (copy);
	ui_w_set_text (w_input, (long) "");
	ui_w_draw (w_input);
	chat_changed ();
}

/* ---- l'écran rond ------------------------------------------------------------------------------------------------- */

#define R_BEZEL	158.0f
#define R_AV	134.0f
static float *g_dist, *g_ang;		/* distance au centre, angle (0 en haut, sens horaire, 0..1) */
static unsigned *g_av;			/* l'avatar : AVD x AVD pixels */
static unsigned char *g_avalpha;	/* sa couverture (le disque, bord adouci) */
#define AVD ((int) (2 * R_AV) + 2)
static int g_has_avatar, g_screen_dirty = 1;
static double g_t0;

static float clamp01 (float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }

static unsigned lerp (unsigned a, unsigned b, float t)
{
	if (t <= 0) return a;
	if (t >= 1) return b;
	int n = (int) (t * 256);
	return mix (a, b, n);
}

static void screen_tables (void)
{
	g_dist = malloc (sizeof (float) * CV * CV);
	g_ang = malloc (sizeof (float) * CV * CV);
	for (int y = 0; y < CV; y++)
		for (int x = 0; x < CV; x++)
		{
			float dx = x + 0.5f - CV / 2.0f, dy = y + 0.5f - CV / 2.0f;
			g_dist[y * CV + x] = sqrtf (dx * dx + dy * dy);
			float a = atan2f (dx, -dy) / (2 * (float) M_PI);
			g_ang[y * CV + x] = a < 0 ? a + 1 : a;
		}
}

/* l'avatar : le JPEG (ou PNG) du chemin, recadré au carré, réduit (moyenne des pixels) et découpé en disque */
static void avatar_load (const char *path)
{
	FILE *f = fopen (path, "rb");
	if (!f) { log_add (TR ("Avatar illisible.")); return; }
	fseek (f, 0, SEEK_END);
	long n = ftell (f);
	fseek (f, 0, SEEK_SET);
	unsigned char *data = n > 0 && n < 8 * 1024 * 1024 ? malloc ((size_t) n) : NULL;
	if (!data || fread (data, 1, (size_t) n, f) != (size_t) n) { fclose (f); free (data); return; }
	fclose (f);
	int w, h, comp;
	unsigned char *px = stbi_load_from_memory (data, (int) n, &w, &h, &comp, 4);
	free (data);
	if (!px) { log_add (TR ("Avatar : format non reconnu.")); return; }
	int side = w < h ? w : h, ox = (w - side) / 2, oy = (h - side) / 3;	/* (un peu plus haut : le visage) */
	if (!g_av) { g_av = malloc (sizeof (unsigned) * AVD * AVD); g_avalpha = malloc ((size_t) AVD * AVD); }
	for (int y = 0; y < AVD; y++)
		for (int x = 0; x < AVD; x++)
		{
			int x0 = ox + x * side / AVD, x1 = ox + (x + 1) * side / AVD, y0 = oy + y * side / AVD, y1 = oy + (y + 1) * side / AVD;
			if (x1 <= x0) x1 = x0 + 1;
			if (y1 <= y0) y1 = y0 + 1;
			unsigned r = 0, g = 0, b = 0, k = 0;
			for (int yy = y0; yy < y1 && yy < h; yy++)
				for (int xx = x0; xx < x1 && xx < w; xx++)
				{
					const unsigned char *p = px + ((size_t) yy * w + xx) * 4;
					r += p[0];
					g += p[1];
					b += p[2];
					k++;
				}
			if (!k) k = 1;
			g_av[y * AVD + x] = (r / k) << 16 | (g / k) << 8 | (b / k);
			float dx = x + 0.5f - AVD / 2.0f, dy = y + 0.5f - AVD / 2.0f;
			g_avalpha[y * AVD + x] = (unsigned char) (255 * clamp01 (R_AV - sqrtf (dx * dx + dy * dy) + 0.5f));
		}
	stbi_image_free (px);
	g_has_avatar = 1;
	g_screen_dirty = 1;
}

static int speaking (void) { return g_voice == V_SPEAKING || now () - g_streamed < 0.8; }
static int thinking (void) { return g_voice == V_THINKING || (*g_activity && !speaking ()); }

static int animating (void)
{
	return g_state == S_STARTING || g_state == S_CONNECTING || g_voice != V_IDLE || speaking () || thinking ()
		|| (!g_has_avatar && g_state == S_CONNECTED);
}

/* le visage neutre (sans avatar) : un pixel (x, y) du disque */
static unsigned face_px (int x, int y, float t, unsigned base)
{
	const int c = CV / 2;
	float fx = x + 0.5f - c, fy = y + 0.5f - c;
	unsigned col = lerp (base, mix (base, 0, 90), (fy + R_AV) / (2 * R_AV));
	unsigned eye = 0xFFFFFF, ink = mix (base, 0, 200);
	int blink = fmodf (t, 4.2f) < 0.14f && g_state == S_CONNECTED;
	for (int s = -1; s <= 1; s += 2)
	{
		float ex = fx - s * 44, ey = fy + 22;
		float ry = blink ? 3.0f : 22.0f;
		float e = (ex * ex) / (18.0f * 18.0f) + (ey * ey) / (ry * ry);
		if (e < 1.08f)
		{
			col = lerp (col, eye, clamp01 ((1.08f - e) * 6));
			float px = ex - 2, py = ey - 3;
			if (!blink && px * px + py * py < 81) col = lerp (col, ink, clamp01 ((81 - (px * px + py * py)) / 18));
		}
	}
	if (speaking ())
	{
		float open = 6 + 14 * fabsf (sinf (t * 11)) * (0.6f + 0.4f * fabsf (sinf (t * 3.7f)));
		float mx = fx / 32.0f, my = (fy - 52) / open;
		float e = mx * mx + my * my;
		if (e < 1.05f) col = lerp (col, ink, clamp01 ((1.05f - e) * 8));
	}
	else
	{
		float d = sqrtf (fx * fx + (fy - 6) * (fy - 6));
		if (fy > 30 && fabsf (d - 52) < 3.5f) col = lerp (col, ink, clamp01 (3.5f - fabsf (d - 52)));
	}
	return col;
}

static void screen_draw (void)
{
	long cw = 0, ch = 0;
	uint32_t *dst = uikit_canvas_pixels (w_cv, &cw, &ch);
	if (!dst || cw < CV || ch < CV || !g_dist) return;
	float t = (float) (now () - g_t0);
	unsigned bg = jet (TJ_FACE), bezel = mix (jet (TJ_DARK), 0, 40), accent = jet (TJ_ACCENT);
	unsigned ring = g_state == S_CONNECTED ? accent : g_state == S_ERROR ? jet (TJ_DANGER)
		: g_state == S_STOPPED ? jet (TJ_LINE) : jet (TJ_WARNING);
	if (g_voice == V_LISTENING) ring = jet (TJ_SUCCESS);
	float thick = 5;
	if (speaking ()) thick = 5 + 5 * fabsf (sinf (t * 7));
	else if (g_voice == V_LISTENING) thick = 5 + 10 * g_level;
	float rin = R_AV + 4, rout = rin + thick;
	int spin = g_state == S_STARTING || g_state == S_CONNECTING || g_voice == V_CONNECTING;
	float head = fmodf (t * 0.8f, 1.0f);
	for (int y = 0; y < CV; y++)
	{
		uint32_t *row = dst + (long) y * cw;
		for (int x = 0; x < CV; x++)
		{
			int i = y * CV + x;
			float d = g_dist[i];
			if (d > R_BEZEL + 1) { row[x] = bg; continue; }
			unsigned c = lerp (bg, bezel, clamp01 (R_BEZEL - d + 0.5f));
			if (d > rin - 1 && d < rout + 1)
			{
				float cov = clamp01 (rout - d + 0.5f) * clamp01 (d - rin + 0.5f);
				unsigned rc = ring;
				if (spin)
				{
					float a = head - g_ang[i];
					if (a < 0) a += 1;
					rc = lerp (ring, bezel, a < 0.5f ? a * 1.4f : 0.7f);
				}
				c = lerp (c, rc, cov);
			}
			if (d < R_AV + 1)
			{
				unsigned in;
				float cov;
				if (g_has_avatar)
				{
					int ax = x - (CV - AVD) / 2, ay = y - (CV - AVD) / 2;
					if (ax < 0 || ay < 0 || ax >= AVD || ay >= AVD) { row[x] = c; continue; }
					in = g_av[ay * AVD + ax];
					cov = g_avalpha[ay * AVD + ax] / 255.0f;
				}
				else
				{
					in = face_px (x, y, t, g_state == S_STOPPED || g_state == S_ERROR ? mix (accent, jet (TJ_LINE), 180) : accent);
					cov = clamp01 (R_AV - d + 0.5f);
				}
				c = lerp (c, in, cov);
			}
			row[x] = c;
		}
	}
	if (thinking ())
	{
		float rr = (rin + rout) / 2;
		for (int k = 0; k < 3; k++)
		{
			float a = (t * 0.45f + k * 0.06f) * 2 * (float) M_PI;
			float cx = CV / 2.0f + rr * sinf (a), cy = CV / 2.0f - rr * cosf (a), r = 5.5f - k;
			for (int y = (int) (cy - r - 1); y <= (int) (cy + r + 1); y++)
				for (int x = (int) (cx - r - 1); x <= (int) (cx + r + 1); x++)
				{
					if (x < 0 || y < 0 || x >= CV || y >= CV) continue;
					float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
					float cov = clamp01 (r - sqrtf (dx * dx + dy * dy) + 0.5f);
					dst[(long) y * cw + x] = lerp (dst[(long) y * cw + x], 0xFFFFFF, cov);
				}
		}
	}
	ui_w_draw (w_cv);
	g_screen_dirty = 0;
}

/* ---- sous l'écran : le nom et ce que fait la Muse ----------------------------------------------------------------- */

static const char *status_text (unsigned *dot)
{
	static char t[240];
	*dot = jet (TJ_LINE);
	switch (g_voice)
	{
	case V_CONNECTING: *dot = jet (TJ_WARNING); return TR ("Appel en cours…");
	case V_LISTENING: *dot = jet (TJ_SUCCESS); return TR ("Je vous écoute…");
	case V_THINKING: *dot = jet (TJ_ACCENT); return TR ("Elle réfléchit…");
	case V_SPEAKING: *dot = jet (TJ_ACCENT); return TR ("Elle parle…");
	}
	switch (g_state)
	{
	case S_STARTING: *dot = jet (TJ_WARNING); return TR ("Démarrage du service…");
	case S_CONNECTING: *dot = jet (TJ_WARNING); return TR ("Connexion à la Muse…");
	case S_ERROR:
		*dot = jet (TJ_DANGER);
		snprintf (t, sizeof t, "%s%s%s", TR ("Erreur"), *g_detail ? " : " : "", g_detail);
		return t;
	case S_CONNECTED:
		*dot = jet (TJ_SUCCESS);
		if (*g_activity) { snprintf (t, sizeof t, "%s", g_activity); return t; }
		return speaking () ? TR ("Elle répond…") : TR ("Reliée");
	}
	if (g_bridge_dead) { *dot = jet (TJ_DANGER); return TR ("Le programme d'aide s'est arrêté (voir le journal)."); }
	return g_paired ? TR ("Pas reliée") : TR ("Pas encore appairée : volet Installation");
}

static long face_paint (long v, long wl, long hl)
{
	(void) v;
	int width = (int) wl;
	ui_fill (0, 0, width, (int) hl, jet (TJ_FACE));
	int big = PX + 7;
	int nw = (int) ui_text_width ((long) g_name, big, f_ui_b ());
	ui_text ((long) g_name, (width - nw) / 2 > 0 ? (width - nw) / 2 : 0, big + 2, jet (TJ_TEXT1), big, f_ui_b (), width);
	unsigned dot;
	const char *s = status_text (&dot);
	int sw = (int) ui_text_width ((long) s, PX, f_ui ());
	if (sw > width - 40) sw = width - 40;
	int x = (width - sw - 14) / 2, y = big + 10 + PX;
	ui_rbox (x, y - PX + 2, 8, 8, 4, dot, dot);
	ui_text_fit ((long) s, x + 14, y, jet (TJ_TEXT2), PX, f_ui (), width - x - 14);
	return 0;
}

/* ---- les onglets de droite ---------------------------------------------------------------------------------------- */

static const char *tab_name (int i) { return i ? TR ("Installation") : TR ("Conversation"); }

static long tabs_paint (long v, long wl, long hl)
{
	(void) v;
	int h = (int) hl;
	ui_fill (0, 0, (int) wl, h, jet (TJ_FACE));
	ui_fill (0, h - 1, (int) wl, 1, jet (TJ_LINE));
	int x = 0;
	for (int i = 0; i < 2; i++)
	{
		const char *t = tab_name (i);
		int w = (int) ui_text_width ((long) t, PX + 1, f_ui_b ()) + 28;
		ui_text ((long) t, x + 14, h / 2 + PX / 2, i == g_tab ? jet (TJ_TEXT1) : jet (TJ_TEXT3), PX + 1, i == g_tab ? f_ui_b () : f_ui (), 0);
		if (i == g_tab) ui_fill (x + 10, h - 3, w - 20, 3, jet (TJ_ACCENT));
		x += w;
	}
	return 0;
}

static void lay_out (void);
static void repaint (void);

static void set_tab (int t)
{
	g_tab = t;
	repaint ();
}

static long tabs_mouse (long v, long kind, long x, long y, long info)
{
	(void) v; (void) y; (void) info;
	if (kind != 2) return 0;
	int w0 = (int) ui_text_width ((long) tab_name (0), PX + 1, f_ui_b ()) + 28;
	int w1 = (int) ui_text_width ((long) tab_name (1), PX + 1, f_ui_b ()) + 28;
	if (x < w0) set_tab (0);
	else if (x < w0 + w1) set_tab (1);
	return 0;
}

/* ---- l'installation : textes selon l'état ------------------------------------------------------------------------- */

static void setup_texts (void)
{
	const char *ks = !strcmp (g_token, "set") ? TR ("Clé enregistrée (elle n'est jamais affichée).")
		: !strcmp (g_token, "invalid") ? TR ("La clé enregistrée n'est pas valable : collez-la de nouveau.")
		: TR ("Aucune clé : créez-la sur gadgets.muse.ai, puis collez-la ici.");
	ui_w_set_text (w_keystate, (long) ks);
	char b[400];
	snprintf (b, sizeof b, TR ("Nom Bluetooth : %s · nœud : %s · MuseGadget %s"), *g_ble ? g_ble : "?", *g_node ? g_node : "?",
		*g_version ? g_version : "?");
	ui_w_set_text (w_ble, (long) b);
	ui_w_enable (w_pair, !g_pairing && !strcmp (g_token, "set"));
	ui_w_enable (w_cancel, g_pairing);
	ui_w_enable (w_unpair, g_paired && !g_pairing);
	ui_w_enable (w_start, g_paired && (g_state == S_STOPPED || g_state == S_ERROR));
	ui_w_enable (w_stop, g_state != S_STOPPED && g_state != S_ERROR);
}

static void talk_button (void)
{
	const char *t;
	int on = 1;
	if (g_voice != V_IDLE && g_voice != V_ERROR) t = TR ("Raccrocher");
	else if (g_state == S_CONNECTED) t = TR ("Parler");
	else if (g_state == S_STARTING || g_state == S_CONNECTING) { t = TR ("Connexion…"); on = 0; }
	else if (g_paired) t = TR ("Relier à la Muse");
	else t = TR ("Appairer…");
	ui_w_set_text (w_talk, (long) t);
	ui_w_enable (w_talk, on);
	ui_w_draw (w_talk);
}

static void do_talk (void)
{
	if (g_voice != V_IDLE && g_voice != V_ERROR) cmd ("talk_stop", NULL, NULL);
	else if (g_state == S_CONNECTED) cmd ("talk_start", NULL, NULL);
	else if (g_paired) cmd ("start", NULL, NULL);
	else set_tab (1);
}

/* ---- les événements du programme d'aide --------------------------------------------------------------------------- */

static void face_changed (void)
{
	ui_view_dirty (w_face);
	talk_button ();
	setup_texts ();
	ui_w_draw (0);
	g_screen_dirty = 1;
}

static int state_of (const char *s)
{
	return !s ? g_state : !strcmp (s, "starting") ? S_STARTING : !strcmp (s, "connecting") ? S_CONNECTING
		: !strcmp (s, "connected") ? S_CONNECTED : !strcmp (s, "error") ? S_ERROR : S_STOPPED;
}

static void on_event (char *line)
{
	jkv kv[16];
	int n = json_parse (line, kv, 16);
	const char *ev = n > 0 ? jget (kv, n, "ev") : NULL;
	if (!ev)
	{
		if (*line) log_add (line);	/* (une ligne qui n'est pas un événement : Python l'a écrite) */
		return;
	}
	if (!strcmp (ev, "info"))
	{
		const char *v;
		if ((v = jget (kv, n, "ble_name"))) snprintf (g_ble, sizeof g_ble, "%s", v);
		if ((v = jget (kv, n, "node_id"))) snprintf (g_node, sizeof g_node, "%s", v);
		if ((v = jget (kv, n, "version"))) snprintf (g_version, sizeof g_version, "%s", v);
		if ((v = jget (kv, n, "token"))) snprintf (g_token, sizeof g_token, "%s", v);
		int was = g_paired;
		g_paired = jtrue (kv, n, "paired");
		static int first = 1;
		if (first && (!g_paired || strcmp (g_token, "set"))) { first = 0; g_tab = 1; repaint (); }
		first = 0;
		if (g_paired != was) talk_button ();
		face_changed ();
	}
	else if (!strcmp (ev, "service"))
	{
		int st = state_of (jget (kv, n, "state"));
		const char *name = jget (kv, n, "muse_name"), *detail = jget (kv, n, "detail");
		if (name && *name) snprintf (g_name, sizeof g_name, "%s", name);
		snprintf (g_detail, sizeof g_detail, "%s", detail ? detail : "");
		if (st != S_CONNECTED) { g_activity[0] = 0; if (g_voice != V_IDLE) g_voice = V_IDLE; }
		if (st != g_state)
		{
			static const char *const names[] = { "arrêté", "démarrage", "connexion", "relié", "erreur" };
			char b[300];
			snprintf (b, sizeof b, "%s %s%s%s", TR ("Service :"), TR (names[st]), *g_detail ? " — " : "", g_detail);
			log_add (b);
		}
		g_state = st;
		face_changed ();
	}
	else if (!strcmp (ev, "pair"))
	{
		const char *st = jget (kv, n, "state");
		char b[400];
		b[0] = 0;
		if (st && !strcmp (st, "open"))
		{
			g_pairing = 1;
			snprintf (b, sizeof b, TR ("Bluetooth ouvert (10 minutes) : dans l'app Muse du téléphone, ajoutez un gadget et choisissez %s."), g_ble);
		}
		else if (st)
		{
			g_pairing = 0;
			snprintf (b, sizeof b, "%s", !strcmp (st, "done") ? TR ("Appairage réussi.")
				: !strcmp (st, "cancelled") ? TR ("Appairage annulé.") : TR ("L'appairage n'a pas abouti (voir le journal)."));
		}
		ui_w_set_text (w_pairstate, (long) b);
		log_add (b);
		face_changed ();
	}
	else if (!strcmp (ev, "msg"))
	{
		const char *role = jget (kv, n, "role"), *id = jget (kv, n, "id"), *text = jget (kv, n, "text");
		if (!role || !text) return;
		int muse = !strcmp (role, "muse"), done = jtrue (kv, n, "done");
		bubble *b = NULL;
		for (int i = nb - 1; i >= 0 && !b; i--)
			if (bubbles[i].muse == muse && id && *id && !strcmp (bubbles[i].id, id)) b = &bubbles[i];
		if (!b && !muse)	/* (le message envoyé d'ici, revenu avec son id) */
			for (int i = nb - 1; i >= 0 && !b; i--)
				if (!bubbles[i].muse && !bubbles[i].id[0] && !strcmp (bubbles[i].text, text))
				{
					b = &bubbles[i];
					snprintf (b->id, sizeof b->id, "%s", id ? id : "");
				}
		if (!b) b = bubble_add (muse, id, text);
		else if (strcmp (b->text, text) || b->done != done) bubble_set (b, text, done);
		if (muse && !done) g_streamed = now ();
		chat_changed ();
		ui_view_dirty (w_face);
	}
	else if (!strcmp (ev, "status"))
	{
		const char *t = jget (kv, n, "text"), *c = jget (kv, n, "code");
		snprintf (g_activity, sizeof g_activity, "%s", t && *t ? t : c && *c ? c : "");
		ui_view_dirty (w_face);
	}
	else if (!strcmp (ev, "avatar"))
	{
		const char *path = jget (kv, n, "path"), *name = jget (kv, n, "name"), *err = jget (kv, n, "error");
		if (name && *name) snprintf (g_name, sizeof g_name, "%s", name);
		if (path) avatar_load (path);
		else if (err) { char b[300]; snprintf (b, sizeof b, "%s %s", TR ("Avatar :"), err); log_add (b); }
		ui_view_dirty (w_face);
	}
	else if (!strcmp (ev, "voice"))
	{
		const char *st = jget (kv, n, "state"), *lv = jget (kv, n, "level"), *d = jget (kv, n, "detail");
		int v = !st ? g_voice : !strcmp (st, "connecting") ? V_CONNECTING : !strcmp (st, "listening") ? V_LISTENING
			: !strcmp (st, "thinking") ? V_THINKING : !strcmp (st, "speaking") ? V_SPEAKING
			: !strcmp (st, "error") ? V_ERROR : V_IDLE;
		if (lv) g_level = clamp01 ((float) atof (lv));
		if (v == V_ERROR) { char b[300]; snprintf (b, sizeof b, "%s %s", TR ("Voix :"), d ? d : ""); log_add (b); v = V_IDLE; }
		if (v != g_voice) { g_voice = v; face_changed (); }
	}
	else if (!strcmp (ev, "log") || !strcmp (ev, "error"))
	{
		const char *t = jget (kv, n, "text");
		if (t) log_add (t);
	}
}

static void bridge_poll (void)
{
	if (g_out < 0) return;
	for (int k = 0; k < 32; k++)
	{
		if (in_len >= sizeof inbuf - 1) in_len = 0;	/* (une ligne démesurée : jetée) */
		ssize_t r = read (g_out, inbuf + in_len, sizeof inbuf - 1 - in_len);
		if (r < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) return;
		if (r <= 0)
		{
			close (g_out);
			g_out = -1;
			int st = 0;
			if (g_pid) waitpid (g_pid, &st, 0);
			g_pid = 0;
			g_bridge_dead = 1;
			g_state = S_ERROR;
			snprintf (g_detail, sizeof g_detail, "%s", TR ("le programme d'aide s'est arrêté"));
			log_add (TR ("Le programme d'aide (musegadget ui) s'est arrêté : rouvrez la fenêtre."));
			face_changed ();
			return;
		}
		in_len += (size_t) r;
		inbuf[in_len] = 0;
		char *p = inbuf, *nl;
		while ((nl = memchr (p, '\n', in_len - (size_t) (p - inbuf))))
		{
			*nl = 0;
			on_event (p);
			p = nl + 1;
		}
		in_len -= (size_t) (p - inbuf);
		memmove (inbuf, p, in_len);
	}
}

static void bridge_close (void)
{
	if (g_in >= 0) { close (g_in); g_in = -1; }
	for (int i = 0; i < 100 && g_pid; i++)	/* (8 s : il arrête le service et l'appel) */
	{
		int st;
		if (waitpid (g_pid, &st, WNOHANG) == g_pid) { g_pid = 0; break; }
		char junk[4096];
		if (g_out >= 0) while (read (g_out, junk, sizeof junk) > 0) {}
		usleep (80000);
	}
	if (g_pid) { kill (g_pid, SIGKILL); waitpid (g_pid, NULL, 0); }
}

/* ---- la fenêtre --------------------------------------------------------------------------------------------------- */

static long *const setup_list[] = { &w_lkey, &w_key, &w_bkey, &w_keystate, &w_ble, &w_help, &w_pair, &w_cancel, &w_unpair,
	&w_pairstate, &w_start, &w_stop, &w_llog, &w_log };
#define NSETUP ((int) (sizeof setup_list / sizeof setup_list[0]))

static void lay_out (void)
{
	int w = g_ww, h = g_wh;
	/* à gauche : l'écran, le nom, Parler, l'avertissement */
	int y = PAD;
	ui_w_move (w_cv, (LW - CV) / 2, y, CV, CV);
	y += CV + 6;
	int fh = 2 * PX + 26;
	ui_w_move (w_face, 0, y, LW, fh);
	y += fh + 6;
	int bw = (int) ui_text_width ((long) TR ("Relier à la Muse"), PX, f_ui ()) + 40;
	ui_w_move (w_talk, (LW - bw) / 2, y, bw, CTL);
	y += CTL + 12;
	ui_w_move (w_notice, PAD + 6, y, LW - 2 * PAD - 12, h - y - PAD > 40 ? h - y - PAD : 40);
	/* à droite : les onglets, puis le volet */
	int x = LW, rw = w - LW - PAD;
	int th = CTL + 10;
	ui_w_move (w_tabs, x, PAD / 2, rw - FRAME_CAP_W, th);
	int py = PAD / 2 + th + 10;
	int chat = g_tab == 0;
	ui_w_show (w_chat, chat);
	ui_w_show (w_input, chat);
	ui_w_show (w_send, chat);
	for (int i = 0; i < NSETUP; i++) ui_w_show (*setup_list[i], !chat);
	int sw = (int) ui_text_width ((long) TR ("Envoyer"), PX, f_ui ()) + 32;
	ui_w_move (w_chat, x, py, rw, h - py - PAD - CTL - 10);
	ui_w_move (w_input, x, h - PAD - CTL, rw - sw - 8, CTL);
	ui_w_move (w_send, x + rw - sw, h - PAD - CTL, sw, CTL);
	/* l'installation */
	int lh = PX + 8, ew = (int) ui_text_width ((long) TR ("Enregistrer"), PX, f_ui ()) + 32;
	y = py;
	ui_w_move (w_lkey, x, y, rw, lh);
	y += lh + 2;
	ui_w_move (w_key, x, y, rw - ew - 8, CTL);
	ui_w_move (w_bkey, x + rw - ew, y, ew, CTL);
	y += CTL + 4;
	ui_w_move (w_keystate, x, y, rw, lh);
	y += lh + 12;
	ui_w_move (w_ble, x, y, rw, lh);
	y += lh + 2;
	ui_w_move (w_help, x, y, rw, 3 * lh);
	y += 3 * lh + 4;
	int b1 = (int) ui_text_width ((long) TR ("Appairer"), PX, f_ui ()) + 32, b2 = (int) ui_text_width ((long) TR ("Annuler"), PX, f_ui ()) + 32;
	int b3 = (int) ui_text_width ((long) TR ("Oublier l'appairage"), PX, f_ui ()) + 32;
	ui_w_move (w_pair, x, y, b1, CTL);
	ui_w_move (w_cancel, x + b1 + 8, y, b2, CTL);
	ui_w_move (w_unpair, x + rw - b3, y, b3, CTL);
	y += CTL + 4;
	ui_w_move (w_pairstate, x, y, rw, 2 * lh);
	y += 2 * lh + 8;
	int b4 = (int) ui_text_width ((long) TR ("Démarrer le service"), PX, f_ui ()) + 32, b5 = (int) ui_text_width ((long) TR ("Arrêter"), PX, f_ui ()) + 32;
	ui_w_move (w_start, x, y, b4, CTL);
	ui_w_move (w_stop, x + b4 + 8, y, b5, CTL);
	y += CTL + 12;
	ui_w_move (w_llog, x, y, rw, lh);
	y += lh + 2;
	ui_w_move (w_log, x, y, rw, h - y - PAD > 60 ? h - y - PAD : 60);
	ui_view_dirty (w_chat);
	ui_view_dirty (w_face);
	ui_view_dirty (w_tabs);
}

static void repaint (void)
{
	lay_out ();
	ui_fill (0, 0, g_ww, g_wh, jet (TJ_FACE));
	ui_fill (LW - 1, PAD, 1, g_wh - 2 * PAD, jet (TJ_LINE));
	setup_texts ();
	talk_button ();
	g_screen_dirty = 1;
	screen_draw ();
	ui_w_draw (0);
	ui_view_flush ();
	ui_update_all ();
}

static void on_resize (long w, long h)
{
	g_ww = (int) w;
	g_wh = (int) h;
	for (int i = 0; i < nb; i++) bubbles[i].hw = 0;
	repaint ();
}

static void build_menu (void)
{
	static char t[600];
	snprintf (t, sizeof t, "MMuse\nI%d\t%s\nI%d\t%s\n-\nI%d\t%s\nI%d\t%s\nI%d\t%s\n-\nI%d\t%s\tCtrl+Q\n", M_CHAT, TR ("Conversation"),
		M_SETUP, TR ("Installation"), M_START, TR ("Démarrer le service"), M_STOP, TR ("Arrêter le service"),
		M_AVATAR, TR ("Recharger l'avatar"), M_QUIT, TR ("Quitter"));
	ui_menu ((long) t);
}

static int command (long id)
{
	switch (id)
	{
	case M_CHAT: set_tab (0); break;
	case M_SETUP: set_tab (1); break;
	case M_START: cmd ("start", NULL, NULL); break;
	case M_STOP: cmd ("stop", NULL, NULL); break;
	case M_AVATAR: cmd ("avatar", NULL, NULL); break;
	case M_QUIT: return 0;
	}
	return 1;
}

static void control (long w, long code)
{
	if (code != UN_ACTIVATE) return;
	if (w == w_send || w == w_input) do_send ();
	else if (w == w_talk) do_talk ();
	else if (w == w_bkey || w == w_key)
	{
		const char *k = (const char *) ui_w_get_text (w_key);
		char *copy = strdup (k ? k : "");
		cmd ("token", "token", copy);
		memset (copy, 0, strlen (copy));
		free (copy);
		ui_w_set_text (w_key, (long) "");
		ui_w_draw (w_key);
	}
	else if (w == w_pair)
	{
		bridge_write ("{\"cmd\":\"pair\",\"force\":true}\n", 30);
		g_pairing = 1;
		ui_w_set_text (w_pairstate, (long) TR ("Ouverture du Bluetooth…"));
		face_changed ();
	}
	else if (w == w_cancel) cmd ("cancel_pair", NULL, NULL);
	else if (w == w_unpair)
	{
		if (ui_message ((long) TR ("Oublier l'appairage"), (long) TR ("Le PC ne sera plus relié à la Muse : il faudra l'appairer de nouveau depuis l'app Muse. Continuer ?"), UM_YESNO) == 1)
			cmd ("unpair", NULL, NULL);
	}
	else if (w == w_start) cmd ("start", NULL, NULL);
	else if (w == w_stop) cmd ("stop", NULL, NULL);
}

int main (void)
{
	signal (SIGPIPE, SIG_IGN);
	if (!uikit_open (&ui)) return 1;
	s_jet = (const unsigned char *) ui_tokens ();
	PX = (int) ui_metric (UMT_PX);
	if (PX < 11) PX = 13;
	CTL = (int) ui_metric (UMT_CTL);
	if (CTL < 26) CTL = 26;
	long scr[4] = { 1024, 768, 0, 0 };
	ui_screen ((long) scr);
	int w = 900 < scr[0] - 40 ? 900 : (int) scr[0] - 40, h = 640;
	if (h > scr[1] - scr[2] - scr[3] - 16) h = (int) (scr[1] - scr[2] - scr[3] - 16);
	if (ui_window_ex (-1, -1, w, h, (long) "MuseGadget", WF_RESIZABLE) <= 0) return 1;
	ui_min_size (720, 560);
	g_ww = (int) ui.w;
	g_wh = (int) ui.h;
	g_t0 = now ();
	screen_tables ();

	w_cv = ui_canvas (0, 0, CV, CV);
	w_face = ui_view (0, 0, 10, 10, 0);
	ui_view_on (w_face, (long) face_paint, 0, 0, 0);
	w_talk = ui_pushbutton (0, 0, 120, CTL, (long) TR ("Parler"), UB_DEFAULT);
	w_notice = ui_label (0, 0, 10, 10, (long) TR ("Tant qu'elle est reliée, la Muse peut lancer des commandes et des apps sur ce PC, "
		"avec les droits de votre compte. Fermer cette fenêtre la déconnecte."), ULB_DIM | ULB_WRAP);
	w_tabs = ui_view (0, 0, 10, 10, 0);
	ui_view_on (w_tabs, (long) tabs_paint, (long) tabs_mouse, 0, 0);
	w_chat = ui_view (0, 0, 10, 10, 0);
	ui_view_on (w_chat, (long) chat_paint, 0, 0, (long) chat_wheel);
	w_input = ui_textbox (0, 0, 10, CTL, 0);
	ui_textbox_hint (w_input, (long) TR ("Un message pour la Muse"));
	w_send = ui_pushbutton (0, 0, 80, CTL, (long) TR ("Envoyer"), 0);
	w_lkey = ui_label (0, 0, 10, 20, (long) TR ("Clé du SDK Muse (mgst_…)"), ULB_BOLD);
	w_key = ui_textbox (0, 0, 10, CTL, UTF_PASSWORD);
	ui_textbox_hint (w_key, (long) TR ("collez la clé de gadgets.muse.ai"));
	w_bkey = ui_pushbutton (0, 0, 80, CTL, (long) TR ("Enregistrer"), 0);
	w_keystate = ui_label (0, 0, 10, 20, (long) "", ULB_DIM);
	w_ble = ui_label (0, 0, 10, 20, (long) "", 0);
	w_help = ui_label (0, 0, 10, 40, (long) TR ("Appairer ouvre le Bluetooth : dans l'app Muse du téléphone, ajoutez un gadget, "
		"choisissez ce nom, confirmez, puis prenez « réseau actuel » pour le Wi-Fi. Le PC doit déjà être en ligne."), ULB_DIM | ULB_WRAP);
	w_pair = ui_pushbutton (0, 0, 80, CTL, (long) TR ("Appairer"), UB_DEFAULT);
	w_cancel = ui_pushbutton (0, 0, 80, CTL, (long) TR ("Annuler"), 0);
	w_unpair = ui_pushbutton (0, 0, 80, CTL, (long) TR ("Oublier l'appairage"), UB_GHOST);
	w_pairstate = ui_label (0, 0, 10, 20, (long) "", ULB_WRAP);
	w_start = ui_pushbutton (0, 0, 80, CTL, (long) TR ("Démarrer le service"), 0);
	w_stop = ui_pushbutton (0, 0, 80, CTL, (long) TR ("Arrêter"), 0);
	w_llog = ui_label (0, 0, 10, 20, (long) TR ("Journal"), ULB_BOLD);
	w_log = ui_textarea (0, 0, 10, 10, UTF_READONLY | UTF_MONO | UTA_VSCROLL);
	ui_on_resize ((long) on_resize, 0);
	build_menu ();
	repaint ();
	ui_w_focus (w_input);

	if (!bridge_start ())
	{
		g_bridge_dead = 1;
		g_state = S_ERROR;
		log_add (TR ("Impossible de lancer musegadget ui (/bin/python3, /bin/musegadget : paquet musegadget)."));
		face_changed ();
	}
	double last_frame = 0;
	int run = 1;
	while (run)
	{
		long t = ui_event (animating () ? 30 : 200);
		bridge_poll ();
		if (t == WEV_CLOSE) break;
		if (t == WEV_MENU) run = command (ui_ev_field (&ui, EV_CODE));
		else if (t == WEV_THEME) { s_jet = (const unsigned char *) ui_tokens (); repaint (); }
		else if (t > 0)
		{
			int press = t == WEV_KEY && ui_ev_field (&ui, EV_KIND) != 0;
			long code = 0, taken = 0;
			long w2 = uikit_w_event (&code, &taken);
			if (code) control (w2, code);
			if (press && !taken)
			{
				long id = ui_menu_key (0);
				if (id >= 0) run = command (id);
			}
		}
		else ui_w_idle ();
		double tn = now ();
		if (g_screen_dirty || (animating () && tn - last_frame >= 0.04) || (!g_has_avatar && tn - last_frame >= 0.2))
		{
			last_frame = tn;
			screen_draw ();
			if (speaking () || thinking ()) ui_view_dirty (w_face);
		}
		ui_view_flush ();
	}
	bridge_close ();
	return 0;
}
