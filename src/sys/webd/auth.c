/*
 * auth.c -- webd : la connexion de Korin (étude docs/etude/BASE-DE-DONNEES.md §8 ; docs/WEB.md « Connexion »).
 *
 *   GET  /_korin/login?next=/chemin   la page de connexion (le modèle /etc/web/login.html, sinon celle de webd ;
 *                                     français, ou anglais si le navigateur le demande) ; un jeton propre à la page
 *                                     (cookie korin_login, champ caché) contre une connexion forcée d'ailleurs
 *   POST /_korin/login                nom, mot de passe -> authd (AUTH_WEB : le coffre n'est pas ouvert, les échecs
 *                                     comptés par compte et par adresse) ; accepté : une session, le cookie
 *                                     korin_session (HttpOnly, SameSite=Lax, Secure en https), 303 vers next (un
 *                                     chemin du site seulement)
 *   POST /_korin/logout               la session effacée (avec son jeton CSRF)
 *   GET  /_korin/whoami               le compte en JSON (null : personne)
 *
 * Les sessions sont en mémoire : 256 bits tirés au hasard, 30 minutes sans activité, 12 heures au plus, perdues au
 * redémarrage de webd. Une requête qui modifie (POST, PUT, DELETE, PATCH) d'une session porte son jeton CSRF (champ
 * korin_csrf ou en-tête X-Korin-CSRF), vérifié avant le gestionnaire, et son Origin doit être l'hôte du site.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <openssl/rand.h>
#include "webd.h"

#define MAX_SESSIONS	512
#define IDLE_S		(30 * 60)
#define LIFE_S		(12 * 3600)

struct session {
	char id[65];
	char user[32];
	long uid;
	char groups[128];
	char csrf[65];
	time_t created, last;
};

static struct session sessions[MAX_SESSIONS];
static pthread_mutex_t smu = PTHREAD_MUTEX_INITIALIZER;

void random_hex (char *out, int bytes)
{
	unsigned char r[64];
	if (bytes > 64)
		bytes = 64;
	if (RAND_bytes (r, bytes) != 1) {	/* (ne devrait pas arriver : l'heure et l'adresse, faute de mieux) */
		for (int i = 0; i < bytes; i++)
			r[i] = (unsigned char) (rand () ^ (int) now_ms () >> (i % 8));
	}
	for (int i = 0; i < bytes; i++)
		sprintf (out + 2 * i, "%02x", r[i]);
	out[2 * bytes] = 0;
}

static int same (const char *a, const char *b)		/* (temps constant pour des chaînes de même longueur) */
{
	size_t n = strlen (a);
	if (n != strlen (b) || !n)
		return 0;
	unsigned char d = 0;
	for (size_t i = 0; i < n; i++)
		d |= (unsigned char) (a[i] ^ b[i]);
	return d == 0;
}

/* la valeur d'un cookie -> sa longueur, -1 : absent */
static int cookie_value (const char *cookies, const char *name, char *out, size_t n)
{
	size_t nl = strlen (name);
	for (const char *p = cookies; p && *p;) {
		while (*p == ' ' || *p == ';')
			p++;
		const char *e = strchr (p, ';');
		size_t len = e ? (size_t) (e - p) : strlen (p);
		if (len > nl && p[nl] == '=' && !strncmp (p, name, nl)) {
			size_t vl = len - nl - 1;
			if (vl >= n)
				vl = n - 1;
			memcpy (out, p + nl + 1, vl);
			out[vl] = 0;
			return (int) vl;
		}
		p = e ? e + 1 : NULL;
	}
	return -1;
}

static int hexv (int c)
{
	return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

/* une valeur de « a=1&b=2 », décodée -> sa longueur, -1 : absente */
static int form_value (const char *q, const char *name, char *out, size_t n)
{
	size_t nl = strlen (name);
	for (const char *p = q; p && *p;) {
		const char *amp = strchr (p, '&'), *end = amp ? amp : p + strlen (p);
		const char *eq = memchr (p, '=', (size_t) (end - p));
		if (eq && (size_t) (eq - p) == nl && !memcmp (p, name, nl)) {
			size_t o = 0;
			for (const char *v = eq + 1; v < end && o + 1 < n; v++) {
				if (*v == '+')
					out[o++] = ' ';
				else if (*v == '%' && v + 2 < end && hexv (v[1]) >= 0 && hexv (v[2]) >= 0) {
					out[o++] = (char) (hexv (v[1]) << 4 | hexv (v[2]));
					v += 2;
				} else
					out[o++] = *v;
			}
			out[o] = 0;
			return (int) o;
		}
		p = amp ? amp + 1 : NULL;
	}
	return -1;
}

static void url_encode (const char *in, char *out, size_t n)
{
	size_t o = 0;
	for (; *in && o + 4 < n; in++) {
		unsigned char c = (unsigned char) *in;
		if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || strchr ("-_.~/", c))
			out[o++] = (char) c;
		else
			o += (size_t) snprintf (out + o, n - o, "%%%02X", c);
	}
	out[o] = 0;
}

/* un chemin de ce site (pas « //autre.site », pas de « \ » ni de fin de ligne) ; sinon « / » */
static void safe_next (const char *in, char *out, size_t n)
{
	int ok = in && in[0] == '/' && in[1] != '/' && in[1] != '\\';
	for (const char *p = in; ok && *p; p++)
		if (*p == '\\' || *p == '\r' || *p == '\n' || (unsigned char) *p < 0x20)
			ok = 0;
	snprintf (out, n, "%s", ok ? in : "/");
}

/* ---- les sessions ---- */
void session_lookup (struct req *rq)
{
	char id[80];
	rq->user[0] = 0;
	if (cookie_value (rq->cookie, "korin_session", id, sizeof id) != 64)
		return;
	time_t now = time (NULL);
	pthread_mutex_lock (&smu);
	for (int i = 0; i < MAX_SESSIONS; i++) {
		struct session *s = &sessions[i];
		if (!s->id[0])
			continue;
		if (now - s->last > IDLE_S || now - s->created > LIFE_S) {
			memset (s, 0, sizeof *s);
			continue;
		}
		if (same (s->id, id)) {
			s->last = now;
			snprintf (rq->user, sizeof rq->user, "%s", s->user);
			rq->uid = s->uid;
			snprintf (rq->groups, sizeof rq->groups, "%s", s->groups);
			snprintf (rq->csrf, sizeof rq->csrf, "%s", s->csrf);
		}
	}
	pthread_mutex_unlock (&smu);
}

static void session_new (const char *user, long uid, const char *groups, char *id)
{
	time_t now = time (NULL);
	pthread_mutex_lock (&smu);
	int k = -1, old = 0;
	for (int i = 0; i < MAX_SESSIONS && k < 0; i++)
		if (!sessions[i].id[0] || now - sessions[i].last > IDLE_S || now - sessions[i].created > LIFE_S)
			k = i;
	if (k < 0) {			/* (pleine : la moins récente) */
		for (int i = 1; i < MAX_SESSIONS; i++)
			if (sessions[i].last < sessions[old].last)
				old = i;
		k = old;
	}
	struct session *s = &sessions[k];
	memset (s, 0, sizeof *s);
	random_hex (s->id, 32);
	random_hex (s->csrf, 32);
	snprintf (s->user, sizeof s->user, "%s", user);
	s->uid = uid;
	snprintf (s->groups, sizeof s->groups, "%s", groups);
	s->created = s->last = now;
	snprintf (id, 65, "%s", s->id);
	pthread_mutex_unlock (&smu);
}

static void session_end (const char *id)
{
	pthread_mutex_lock (&smu);
	for (int i = 0; i < MAX_SESSIONS; i++)
		if (sessions[i].id[0] && same (sessions[i].id, id))
			memset (&sessions[i], 0, sizeof sessions[i]);
	pthread_mutex_unlock (&smu);
}

/* ---- le jeton CSRF ---- */
static int token_in_multipart (const char *body, size_t len, char *out, size_t n)
{
	const char *k = "name=\"korin_csrf\"";
	const char *p = body, *e = body + len;
	while (p < e) {
		const char *f = memchr (p, 'n', (size_t) (e - p));
		if (!f)
			return -1;
		if ((size_t) (e - f) > strlen (k) && !memcmp (f, k, strlen (k))) {
			const char *v = NULL;
			for (const char *q = f; q + 3 < e; q++)
				if (!memcmp (q, "\r\n\r\n", 4)) {
					v = q + 4;
					break;
				}
			if (!v)
				return -1;
			size_t o = 0;
			while (v < e && *v != '\r' && o + 1 < n)
				out[o++] = *v++;
			out[o] = 0;
			return (int) o;
		}
		p = f + 1;
	}
	return -1;
}

int csrf_ok (struct req *rq)
{
	if (!rq->user[0])
		return 1;			/* (sans session : rien à voler) */
	if (rq->origin[0] && strcmp (rq->origin, "null")) {
		const char *h = strstr (rq->origin, "://");
		char oh[256];
		snprintf (oh, sizeof oh, "%s", h ? h + 3 : rq->origin);
		for (char *p = oh; *p; p++) {
			if (*p == ':' || *p == '/') {
				*p = 0;
				break;
			}
			if (*p >= 'A' && *p <= 'Z')
				*p += 32;
		}
		if (strcmp (oh, rq->host))
			return 0;
	}
	char t[100] = "";
	if (rq->csrf_hdr[0])
		snprintf (t, sizeof t, "%s", rq->csrf_hdr);
	else if (rq->body && !strncasecmp (rq->ctype, "application/x-www-form-urlencoded", 33))
		form_value (rq->body, "korin_csrf", t, sizeof t);
	else if (rq->body && !strncasecmp (rq->ctype, "multipart/form-data", 19))
		token_in_multipart (rq->body, rq->blen, t, sizeof t);
	return same (t, rq->csrf);
}

/* ---- les pages ---- */
int is_browser (struct req *rq)
{
	return !(strstr (rq->accept, "application/json") && !strstr (rq->accept, "text/html"));
}

int login_redirect (struct req *rq)
{
	if (!is_browser (rq))
		return 0;
	char nx[2400], loc[2600];
	url_encode (rq->target, nx, sizeof nx);
	snprintf (loc, sizeof loc, "Location: " KORIN_PATH "login?next=%s\r\nCache-Control: no-store\r\n", nx);
	rq->note = "connexion demandée";
	send_head (rq, 303, NULL, 0, loc);
	return 1;
}

static int english (struct req *rq)
{
	return !strncasecmp (rq->lang, "en", 2);
}

static void esc (const char *in, char *out, size_t n)
{
	html_escape (in, out, n);
}

static const char login_default[] =
	"<!doctype html><html lang=\"{{lang}}\"><meta charset=\"utf-8\">"
	"<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\"><title>{{title}}</title>"
	"<style>body{margin:0;font-family:system-ui,sans-serif;background:#eef1f5;color:#1d2330}"
	"@media(prefers-color-scheme:dark){body{background:#15181e;color:#e6e9ef}.c{background:#1f232b!important;"
	"border-color:#2c313b!important}input{background:#15181e;color:#e6e9ef;border-color:#3a404c!important}}"
	".c{max-width:22em;margin:12vh auto;background:#fff;border:1px solid #d8dde5;border-radius:12px;padding:2em}"
	"h1{font-size:1.3em;margin:0 0 .3em}p.s{opacity:.7;margin:0 0 1.5em}label{display:block;font-size:.9em;"
	"margin:1em 0 .3em}input{width:100%;box-sizing:border-box;padding:.6em;border:1px solid #c5ccd6;border-radius:8px;"
	"font-size:1em}button{margin-top:1.5em;width:100%;padding:.7em;border:0;border-radius:8px;background:#2563d9;"
	"color:#fff;font-size:1em}.e{color:#c62828;margin-top:1em}.w{background:#fff4d6;color:#6b4b00;padding:.7em;"
	"border-radius:8px;font-size:.9em;margin-bottom:1em}</style>"
	"<body><div class=\"c\"><h1>{{title}}</h1><p class=\"s\">{{site}}</p>{{warning}}"
	"<form method=\"post\" action=\"/_korin/login\"><input type=\"hidden\" name=\"token\" value=\"{{token}}\">"
	"<input type=\"hidden\" name=\"next\" value=\"{{next}}\"><label for=\"u\">{{l_user}}</label>"
	"<input id=\"u\" name=\"user\" autocomplete=\"username\" autofocus required>"
	"<label for=\"p\">{{l_pass}}</label><input id=\"p\" name=\"password\" type=\"password\" "
	"autocomplete=\"current-password\"><button>{{l_go}}</button>{{error}}</form></div></body></html>\n";

/* le modèle avec ses {{champs}} remplacés -> malloc */
static char *fill (const char *tpl, const char *const *kv)
{
	size_t cap = strlen (tpl) + 4096, o = 0;
	char *out = malloc (cap);
	if (!out)
		return NULL;
	for (const char *p = tpl; *p;) {
		if (p[0] == '{' && p[1] == '{') {
			const char *e = strstr (p + 2, "}}");
			if (e) {
				const char *v = NULL;
				for (int i = 0; kv[i]; i += 2)
					if (strlen (kv[i]) == (size_t) (e - p - 2) && !strncmp (kv[i], p + 2, (size_t) (e - p - 2)))
						v = kv[i + 1];
				if (v) {
					size_t vl = strlen (v);
					if (o + vl + 1 > cap) {
						cap = (o + vl + 1) * 2;
						char *nb = realloc (out, cap);
						if (!nb) {
							free (out);
							return NULL;
						}
						out = nb;
					}
					memcpy (out + o, v, vl);
					o += vl;
					p = e + 2;
					continue;
				}
			}
		}
		if (o + 2 > cap) {
			cap *= 2;
			char *nb = realloc (out, cap);
			if (!nb) {
				free (out);
				return NULL;
			}
			out = nb;
		}
		out[o++] = *p++;
	}
	out[o] = 0;
	return out;
}

static int login_page (struct req *rq, int status, const char *next, const char *error)
{
	int en = english (rq);
	char token[65], e_next[2400], e_site[200], e_err[600] = "", warn[1200] = "", cookie[300];
	random_hex (token, 32);
	esc (next, e_next, sizeof e_next);
	esc (rq->site->name, e_site, sizeof e_site);
	if (error && *error) {
		char t[400];
		esc (error, t, sizeof t);
		snprintf (e_err, sizeof e_err, "<p class=\"e\">%s</p>", t);
	}
	int local = !strcmp (rq->host, "localhost") || !strncmp (rq->host, "127.", 4);
	if (!conn_is_https (rq) && !local) {
		char link[700] = "";
		for (int i = 0; i < rq->site->nbinds; i++)
			if (rq->site->binds[i].scheme == SCHEME_HTTPS) {
				char nx[2400];
				url_encode (next, nx, sizeof nx);
				if (rq->site->binds[i].port == 443)
					snprintf (link, sizeof link, " <a href=\"https://%s/_korin/login?next=%.300s\">%s</a>", rq->host, nx,
						en ? "Use https" : "Passer en https");
				else
					snprintf (link, sizeof link, " <a href=\"https://%s:%d/_korin/login?next=%.300s\">%s</a>", rq->host,
						rq->site->binds[i].port, nx, en ? "Use https" : "Passer en https");
				break;
			}
		snprintf (warn, sizeof warn, "<p class=\"w\">%s%s</p>", en ?
			"This page is not encrypted: your password crosses the network in clear text." :
			"Cette page n'est pas chiffrée : le mot de passe passe en clair sur le réseau.", link);
	}
	const char *kv[] = {
		"lang", en ? "en" : "fr",
		"title", en ? "Sign in" : "Connexion",
		"site", e_site,
		"warning", warn,
		"token", token,
		"next", e_next,
		"l_user", en ? "User name" : "Nom du compte",
		"l_pass", en ? "Password" : "Mot de passe",
		"l_go", en ? "Sign in" : "Se connecter",
		"error", e_err,
		NULL,
	};
	char *tpl = NULL;
	FILE *f = fopen (LOGIN_FILE, "r");
	if (f) {
		tpl = calloc (1, 65537);
		if (tpl && fread (tpl, 1, 65536, f) == 0) {
			free (tpl);
			tpl = NULL;
		}
		fclose (f);
	}
	char *page = fill (tpl ? tpl : login_default, kv);
	free (tpl);
	if (!page)
		return send_error (rq, 503, "Mémoire insuffisante.");
	snprintf (cookie, sizeof cookie, "Set-Cookie: korin_login=%s; Path=/_korin/; HttpOnly; SameSite=Strict%s\r\n"
		"Cache-Control: no-store\r\nX-Frame-Options: DENY\r\n", token, conn_is_https (rq) ? "; Secure" : "");
	size_t n = strlen (page);
	int r = send_head (rq, status, "text/html; charset=utf-8", (long long) n, cookie);
	if (r == 0)
		r = send_body (rq, page, n);
	free (page);
	return r;
}

static int do_login (struct req *rq)
{
	int en = english (rq);
	char user[64] = "", pw[256] = "", token[100] = "", next[2048] = "", nx[2048], ck[100] = "";
	const char *b = rq->body ? rq->body : "";
	form_value (b, "user", user, sizeof user);
	form_value (b, "password", pw, sizeof pw);
	form_value (b, "token", token, sizeof token);
	form_value (b, "next", next, sizeof next);
	safe_next (next, nx, sizeof nx);
	cookie_value (rq->cookie, "korin_login", ck, sizeof ck);
	if (!same (token, ck)) {
		memset (pw, 0, sizeof pw);
		rq->note = "jeton de la page de connexion refusé";
		return login_page (rq, 403, nx, en ? "This page has expired: please sign in again." :
			"La page a expiré : connectez-vous à nouveau.");
	}
	long uid = -1;
	char groups[128] = "";
	int r = user[0] && pw[0] ? web_auth (user, pw, rq->addr, &uid, groups, sizeof groups) : -1;
	memset (pw, 0, sizeof pw);
	if (r != 0) {
		log_msg ("connexion web refusée : %s (%s)", user, rq->addr);
		rq->note = "connexion refusée";
		return login_page (rq, 401, nx, en ? "Wrong user name or password (or too many attempts: wait a moment)." :
			"Nom ou mot de passe incorrect (ou trop d'essais : patientez un moment).");
	}
	char id[65], extra[3000];
	session_new (user, uid, groups, id);
	log_msg ("connexion web : %s (uid %ld, %s)", user, uid, rq->addr);
	snprintf (extra, sizeof extra, "Location: %s\r\nSet-Cookie: korin_session=%s; Path=/; HttpOnly; SameSite=Lax%s\r\n"
		"Set-Cookie: korin_login=; Path=/_korin/; Max-Age=0\r\nCache-Control: no-store\r\n", nx, id,
		conn_is_https (rq) ? "; Secure" : "");
	rq->note = "connecté";
	return send_head (rq, 303, NULL, 0, extra);
}

static int whoami (struct req *rq)
{
	char b[600];
	int n;
	if (rq->user[0]) {
		char gl[300] = "";
		size_t o = 0;
		char gcopy[128];
		snprintf (gcopy, sizeof gcopy, "%s", rq->groups);
		for (char *s = NULL, *g = strtok_r (gcopy, ", ", &s); g; g = strtok_r (NULL, ", ", &s))
			o += (size_t) snprintf (gl + o, sizeof gl - o, "%s\"%s\"", o ? "," : "", g);
		n = snprintf (b, sizeof b, "{\"user\":\"%s\",\"uid\":%ld,\"groups\":[%s],\"csrf\":\"%s\"}\n", rq->user, rq->uid,
			gl, rq->csrf);
	} else
		n = snprintf (b, sizeof b, "{\"user\":null}\n");
	if (send_head (rq, 200, "application/json", n, "Cache-Control: no-store\r\n") < 0)
		return -1;
	return send_body (rq, b, (size_t) n);
}

int korin_serve (struct req *rq)
{
	const char *what = rq->path + sizeof KORIN_PATH - 1;
	int get = !strcmp (rq->method, "GET") || rq->head, post = !strcmp (rq->method, "POST");
	if (!strcmp (what, "login")) {
		if (post)
			return do_login (rq);
		if (get) {
			char next[2048] = "", nx[2048];
			form_value (rq->query, "next", next, sizeof next);
			safe_next (next, nx, sizeof nx);
			return login_page (rq, 200, nx, NULL);
		}
	} else if (!strcmp (what, "logout")) {
		if (post) {
			char next[2048] = "", nx[2048], id[80] = "";
			if (!csrf_ok (rq)) {
				rq->note = "jeton CSRF refusé";
				return send_error (rq, 403, "Cette requête ne porte pas le jeton de la session.");
			}
			if (rq->body)
				form_value (rq->body, "next", next, sizeof next);
			safe_next (next, nx, sizeof nx);
			if (cookie_value (rq->cookie, "korin_session", id, sizeof id) == 64)
				session_end (id);
			if (rq->user[0])
				log_msg ("déconnexion web : %s", rq->user);
			char extra[2400];
			snprintf (extra, sizeof extra, "Location: %s\r\nSet-Cookie: korin_session=; Path=/; HttpOnly; SameSite=Lax; "
				"Max-Age=0\r\nCache-Control: no-store\r\n", nx);
			return send_head (rq, 303, NULL, 0, extra);
		}
	} else if (!strcmp (what, "whoami")) {
		if (get)
			return whoami (rq);
	} else
		return send_error (rq, 404, "Cette adresse de Korin n'existe pas.");
	return send_error (rq, 405, "Méthode non permise ici.");
}
