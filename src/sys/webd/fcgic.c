/*
 * fcgic.c -- webd : le côté serveur de FastCGI (étude docs/etude/BASE-DE-DONNEES.md §7.2 ; docs/WEB.md
 * « Gestionnaires »). Un gestionnaire « fastcgi » a ses travailleurs (1 à 8, workers=), lancés à la demande et
 * gardés en vie : fork, le bout d'un socketpair en fd 0 (déjà connecté : la variante de Korin, src/lib/fcgi sait
 * aussi un socket qui écoute), setuid au compte du gestionnaire (user= ; sans lui, le premier compte d'uid 1000 et
 * plus, jamais l'uid 0 sans le dire), execve. Une requête à la fois par travailleur (FCGI_KEEP_CONN) : une requête
 * de plus attend qu'un travailleur se libère (503 au bout du délai). La réponse est relayée en flux : l'en-tête CGI
 * du programme (Status, Location, ses en-têtes), puis le corps par morceaux (chunked en HTTP/1.1, sauf si le
 * programme donne Content-Length). Un travailleur qui ne répond pas dans le délai (timeout=, 60 s) est tué (504) ;
 * un travailleur mort donne 502 et un autre est lancé à la requête suivante.
 */
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pwd.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "webd.h"

enum { BEGIN = 1, ABORT = 2, END = 3, PARAMS = 4, STDIN_ = 5, STDOUT_ = 6, STDERR_ = 7 };
#define REC_MAX		32768		/* (contenu d'un enregistrement envoyé : moins de 65535) */
#define HEAD_LIMIT	65536		/* l'en-tête CGI d'une réponse, au plus */

struct worker {
	pid_t pid;
	int fd;
	int alive, busy;
	long served;
};

struct pool {
	char key[720];			/* programme | compte | arguments */
	struct worker w[MAX_WORKERS];
	int stale;			/* (rechargement : ses travailleurs s'arrêtent quand ils se libèrent) */
	struct pool *next;
};

static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cv = PTHREAD_COND_INITIALIZER;
static struct pool *pools;

/* ---- les travailleurs ---- */
static void reap (void)
{
	while (waitpid (-1, NULL, WNOHANG) > 0)
		;
}

static void worker_kill (struct worker *w)
{
	if (w->alive) {
		kill (w->pid, SIGKILL);
		close (w->fd);
		waitpid (w->pid, NULL, WNOHANG);
	}
	w->alive = 0;
	w->fd = -1;
	w->pid = 0;
}

/* le compte du travailleur -> 0 et son uid, son dossier ; -1 (err) */
static int account (const struct handler *h, uid_t *uid, char *home, size_t hn, char *name, size_t nn, char *err,
	size_t en)
{
	struct passwd *pw = NULL;
	if (h->user[0]) {
		pw = getpwnam (h->user);
		if (!pw) {
			snprintf (err, en, "le compte « %s » (user=) n'existe pas", h->user);
			return -1;
		}
	} else {
		setpwent ();
		while ((pw = getpwent ()) && pw->pw_uid < 1000)
			;
		endpwent ();
		if (!pw) {
			snprintf (err, en, "aucun compte d'uid 1000 ou plus : dites user= sur la ligne handler");
			return -1;
		}
	}
	*uid = pw->pw_uid;
	snprintf (home, hn, "%s", pw->pw_dir ? pw->pw_dir : "/");
	snprintf (name, nn, "%s", pw->pw_name);
	return 0;
}

static int worker_start (struct worker *w, const struct handler *h, char *err, size_t en)
{
	uid_t uid;
	char home[256], name[64];
	if (account (h, &uid, home, sizeof home, name, sizeof name, err, en) < 0)
		return -1;
	if (access (h->target, X_OK) != 0) {
		snprintf (err, en, "le programme %s ne se lance pas (%s)", h->target, strerror (errno));
		return -1;
	}
	int sv[2];
	if (socketpair (AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sv) < 0) {
		snprintf (err, en, "socketpair : %s", strerror (errno));
		return -1;
	}
	char e_home[300], e_user[100], e_args[420], e_dir[300];
	snprintf (e_home, sizeof e_home, "HOME=%s", home);
	snprintf (e_user, sizeof e_user, "USER=%s", name);
	snprintf (e_args, sizeof e_args, "KORIN_HANDLER_ARGS=%s", h->args);
	snprintf (e_dir, sizeof e_dir, "%s", h->target);
	char *slash = strrchr (e_dir, '/');
	if (slash)
		*(slash == e_dir ? slash + 1 : slash) = 0;
	char *envp[] = { "PATH=/bin:/devtools/gcc/bin", e_home, e_user, e_args, NULL };
	char *argv[] = { (char *) h->target, NULL };
	reap ();
	pid_t p = fork ();
	if (p == 0) {
		dup2 (sv[1], 0);
		if (uid != getuid () && setuid (uid) != 0)
			_exit (126);
		if (chdir (e_dir) != 0)
			if (chdir ("/")) {}
		execve (h->target, argv, envp);
		_exit (127);
	}
	close (sv[1]);
	if (p < 0) {
		close (sv[0]);
		snprintf (err, en, "fork : %s", strerror (errno));
		return -1;
	}
	w->pid = p;
	w->fd = sv[0];
	w->alive = 1;
	w->served = 0;
	log_msg ("gestionnaire : %s lancé (pid %d, compte %s)", h->target, (int) p, name);
	return 0;
}

static struct pool *pool_of (const struct handler *h)
{
	char key[720];
	snprintf (key, sizeof key, "%s|%s|%s", h->target, h->user, h->args);
	for (struct pool *p = pools; p; p = p->next)
		if (!p->stale && !strcmp (p->key, key))
			return p;
	struct pool *p = calloc (1, sizeof *p);
	if (!p)
		return NULL;
	snprintf (p->key, sizeof p->key, "%s", key);
	for (int i = 0; i < MAX_WORKERS; i++)
		p->w[i].fd = -1;
	p->next = pools;
	pools = p;
	return p;
}

/* un travailleur libre (lancé s'il le faut) -> lui ; NULL : occupés jusqu'au délai, ou ne se lance pas (err) */
static struct worker *acquire (const struct handler *h, long deadline, char *err, size_t en)
{
	pthread_mutex_lock (&mu);
	struct pool *p = pool_of (h);
	struct worker *got = NULL;
	while (p && !got) {
		int alive = 0;
		struct worker *free_slot = NULL;
		for (int i = 0; i < h->workers; i++) {
			struct worker *w = &p->w[i];
			if (w->alive)
				alive++;
			if (w->alive && !w->busy) {
				got = w;
				break;
			}
			if (!w->alive && !w->busy && !free_slot)
				free_slot = w;
		}
		if (got)
			break;
		if (free_slot) {
			if (worker_start (free_slot, h, err, en) < 0)
				break;
			got = free_slot;
			break;
		}
		(void) alive;
		long left = deadline - now_ms ();
		if (left <= 0) {
			snprintf (err, en, "tous les travailleurs sont occupés");
			break;
		}
		struct timespec ts;
		clock_gettime (CLOCK_REALTIME, &ts);
		ts.tv_sec += left / 1000;
		ts.tv_nsec += (left % 1000) * 1000000L;
		if (ts.tv_nsec >= 1000000000L) {
			ts.tv_sec++;
			ts.tv_nsec -= 1000000000L;
		}
		pthread_cond_timedwait (&cv, &mu, &ts);
	}
	if (got)
		got->busy = 1;
	pthread_mutex_unlock (&mu);
	return got;
}

static void release (struct worker *w, int ok)
{
	pthread_mutex_lock (&mu);
	int stale = 0;
	for (struct pool *p = pools; p; p = p->next)
		if (w >= p->w && w < p->w + MAX_WORKERS)
			stale = p->stale;
	if (!ok || stale)
		worker_kill (w);
	else
		w->served++;
	w->busy = 0;
	pthread_cond_broadcast (&cv);
	pthread_mutex_unlock (&mu);
}

/* (le service s'arrête, ou se recharge) : les travailleurs libres arrêtés, les autres à leur fin */
void fcgi_shutdown (void)
{
	pthread_mutex_lock (&mu);
	for (struct pool *p = pools; p; p = p->next) {
		p->stale = 1;
		for (int i = 0; i < MAX_WORKERS; i++)
			if (!p->w[i].busy)
				worker_kill (&p->w[i]);
	}
	pthread_mutex_unlock (&mu);
	reap ();
}

/* ---- les enregistrements ---- */
static int write_all (int fd, const void *b, size_t n)
{
	const char *p = b;
	while (n) {
		ssize_t r = write (fd, p, n);
		if (r < 0 && errno == EINTR)
			continue;
		if (r <= 0)
			return -1;
		p += r;
		n -= (size_t) r;
	}
	return 0;
}

static int rec_send (int fd, int type, const void *b, size_t n)
{
	unsigned char h[8] = { 1, (unsigned char) type, 0, 1, (unsigned char) (n >> 8), (unsigned char) n, 0, 0 };
	if (write_all (fd, h, 8) < 0)
		return -1;
	return n ? write_all (fd, b, n) : 0;
}

/* un flux (PARAMS, STDIN) en enregistrements, puis l'enregistrement vide qui le finit */
static int stream_send (int fd, int type, const char *b, size_t n)
{
	while (n) {
		size_t k = n > REC_MAX ? REC_MAX : n;
		if (rec_send (fd, type, b, k) < 0)
			return -1;
		b += k;
		n -= k;
	}
	return rec_send (fd, type, NULL, 0);
}

/* n octets avant l'échéance -> 0, -1 (fermé), -2 (délai) */
static int read_until (int fd, void *b, size_t n, long deadline)
{
	char *p = b;
	while (n) {
		long left = deadline - now_ms ();
		if (left <= 0)
			return -2;
		struct pollfd pf = { fd, POLLIN, 0 };
		int pr = poll (&pf, 1, (int) (left > 1000 ? 1000 : left));
		if (pr < 0 && errno != EINTR)
			return -1;
		if (pr <= 0)
			continue;
		ssize_t r = read (fd, p, n);
		if (r < 0 && errno == EINTR)
			continue;
		if (r <= 0)
			return -1;
		p += r;
		n -= (size_t) r;
	}
	return 0;
}

/* ---- les paramètres ---- */
struct pbuf {
	char *b;
	size_t n, cap;
};

static void pb_len (struct pbuf *p, size_t v, unsigned char *o, int *k)
{
	(void) p;
	if (v < 128)
		o[(*k)++] = (unsigned char) v;
	else {
		o[(*k)++] = (unsigned char) (0x80 | (v >> 24));
		o[(*k)++] = (unsigned char) (v >> 16);
		o[(*k)++] = (unsigned char) (v >> 8);
		o[(*k)++] = (unsigned char) v;
	}
}

static void param (struct pbuf *p, const char *name, const char *value)
{
	if (!value)
		return;
	size_t nl = strlen (name), vl = strlen (value);
	unsigned char hd[8];
	int k = 0;
	pb_len (p, nl, hd, &k);
	pb_len (p, vl, hd, &k);
	size_t need = p->n + (size_t) k + nl + vl;
	if (need > p->cap) {
		p->cap = need * 2 + 1024;
		char *nb = realloc (p->b, p->cap);
		if (!nb)
			return;
		p->b = nb;
	}
	memcpy (p->b + p->n, hd, (size_t) k);
	memcpy (p->b + p->n + k, name, nl);
	memcpy (p->b + p->n + k + nl, value, vl);
	p->n = need;
}

static void params_make (struct pbuf *p, struct req *rq, const struct handler *h, const char *script, const char *pi)
{
	char num[32];
	param (p, "GATEWAY_INTERFACE", "CGI/1.1");
	param (p, "SERVER_SOFTWARE", WEBD_SERVER);
	param (p, "SERVER_PROTOCOL", rq->http10 ? "HTTP/1.0" : "HTTP/1.1");
	param (p, "REQUEST_METHOD", rq->method);
	param (p, "REQUEST_URI", rq->target);
	param (p, "SCRIPT_NAME", script);
	param (p, "PATH_INFO", pi);
	param (p, "SCRIPT_FILENAME", h->target);
	param (p, "QUERY_STRING", rq->query);
	param (p, "DOCUMENT_ROOT", rq->site->root);
	param (p, "SERVER_NAME", *rq->host ? rq->host : rq->site->name);
	snprintf (num, sizeof num, "%d", conn_port (rq));
	param (p, "SERVER_PORT", num);
	param (p, "REQUEST_SCHEME", conn_is_https (rq) ? "https" : "http");
	if (conn_is_https (rq))
		param (p, "HTTPS", "on");
	param (p, "REMOTE_ADDR", rq->addr);
	if (rq->body || rq->blen) {
		snprintf (num, sizeof num, "%zu", rq->blen);
		param (p, "CONTENT_LENGTH", num);
	}
	if (*rq->ctype)
		param (p, "CONTENT_TYPE", rq->ctype);
	/* les en-têtes : HTTP_NOM (pas Content-Type ni Content-Length, déjà dits ; pas Proxy : « httpoxy ») */
	const char *s = rq->hbuf;
	for (int i = 0; s && i < rq->nh; i++) {
		const char *v = s + strlen (s) + 1;
		if (strcasecmp (s, "Content-Type") && strcasecmp (s, "Content-Length") && strcasecmp (s, "Proxy")) {
			char nm[160] = "HTTP_";
			size_t k = 5;
			for (const char *c = s; *c && k + 1 < sizeof nm; c++)
				nm[k++] = *c == '-' ? '_' : (*c >= 'a' && *c <= 'z') ? (char) (*c - 32) : *c;
			nm[k] = 0;
			param (p, nm, v);
		}
		s = v + strlen (v) + 1;
	}
	/* ceux de Korin */
	if (rq->user[0]) {
		param (p, "REMOTE_USER", rq->user);
		param (p, "AUTH_TYPE", "Korin");
		snprintf (num, sizeof num, "%ld", rq->uid);
		param (p, "KORIN_UID", num);
		param (p, "KORIN_GROUPS", rq->groups);
		param (p, "KORIN_CSRF", rq->csrf);
	}
	param (p, "KORIN_LOGIN_URL", KORIN_PATH "login");
	param (p, "KORIN_HANDLER_ARGS", h->args);
	param (p, "KORIN_SITE", rq->site->name);
}

/* ---- la réponse ---- */
struct resp {
	struct req *rq;
	int head_sent, chunked, discard, failed;
	char *hdr;
	size_t hlen;
};

static int body_out (struct resp *o, const char *b, size_t n)
{
	struct req *rq = o->rq;
	if (o->discard || rq->head || !n)
		return 0;
	if (o->chunked) {
		char h[24];
		int k = snprintf (h, sizeof h, "%zx\r\n", n);
		if (send_raw (rq, h, (size_t) k) < 0 || send_raw (rq, b, n) < 0 || send_raw (rq, "\r\n", 2) < 0)
			return -1;
		rq->sent += (long long) n;
		return 0;
	}
	return send_body (rq, b, n);
}

/* l'en-tête CGI du programme (lignes « Nom: valeur ») -> la réponse commencée */
static int head_out (struct resp *o, char *hb)
{
	struct req *rq = o->rq;
	int status = 200;
	long long clen = -1;
	char ctype[256] = "", extra[4096] = "";
	size_t el = 0;
	int has_status = 0, location = 0, login = 0;
	for (char *line = hb; line && *line;) {
		char *e = strchr (line, '\n');
		if (e) {
			*e = 0;
			if (e > line && e[-1] == '\r')
				e[-1] = 0;
		}
		char *colon = strchr (line, ':');
		if (colon) {
			*colon = 0;
			char *v = colon + 1;
			while (*v == ' ' || *v == '\t')
				v++;
			if (!strcasecmp (line, "Status")) {
				status = atoi (v);
				has_status = 1;
			} else if (!strcasecmp (line, "Content-Type"))
				snprintf (ctype, sizeof ctype, "%s", v);
			else if (!strcasecmp (line, "Content-Length"))
				clen = strtoll (v, NULL, 10);
			else if (!strcasecmp (line, "X-Korin-Login"))
				login = !strcasecmp (v, "required");
			else if (!strcasecmp (line, "Connection") || !strcasecmp (line, "Transfer-Encoding") ||
				!strcasecmp (line, "Server") || !strcasecmp (line, "Date")) {
			} else {
				if (!strcasecmp (line, "Location"))
					location = 1;
				int k = snprintf (extra + el, sizeof extra - el, "%s: %s\r\n", line, v);
				if (k > 0 && el + (size_t) k < sizeof extra)
					el += (size_t) k;
			}
		}
		line = e ? e + 1 : NULL;
	}
	if (location && !has_status)
		status = 302;
	if (status < 100 || status > 599)
		status = 500;
	if (status == 401 && login && login_redirect (rq)) {
		o->head_sent = 1;
		o->discard = 1;
		return 0;
	}
	int nobody = status == 204 || status == 304 || (status >= 100 && status < 200);
	if (nobody)
		clen = -1, o->discard = 1;
	else if (clen < 0) {
		if (rq->http10)
			rq->keep = 0;
		else {
			o->chunked = 1;
			snprintf (extra + el, sizeof extra - el, "Transfer-Encoding: chunked\r\n");
		}
	}
	o->head_sent = 1;
	if (rq->head && o->chunked) {	/* (HEAD : l'en-tête seul ; pas de morceaux) */
		o->chunked = 0;
	}
	return send_head (rq, status, ctype[0] ? ctype : (nobody ? NULL : "text/html; charset=utf-8"), clen, extra);
}

/* une sortie du programme (STDOUT) : l'en-tête d'abord (tout ce qui précède la ligne vide), puis le corps */
static int stdout_in (struct resp *o, const char *b, size_t n)
{
	if (o->head_sent)
		return body_out (o, b, n);
	char *nb = realloc (o->hdr, o->hlen + n + 1);
	if (!nb)
		return -1;
	o->hdr = nb;
	memcpy (o->hdr + o->hlen, b, n);
	o->hlen += n;
	o->hdr[o->hlen] = 0;
	char *end = strstr (o->hdr, "\r\n\r\n");
	size_t skip = 4;
	char *end2 = strstr (o->hdr, "\n\n");
	if (end2 && (!end || end2 < end))
		end = end2, skip = 2;
	if (!end) {
		if (o->hlen > HEAD_LIMIT)
			return -2;
		return 0;
	}
	*end = 0;
	size_t rest = o->hlen - (size_t) (end - o->hdr) - skip;
	char *body = end + skip;
	if (head_out (o, o->hdr) < 0)
		return -1;
	return body_out (o, body, rest);
}

int fcgi_serve (struct req *rq, const struct handler *h, const char *script, const char *pi)
{
	long deadline = now_ms () + (long) h->timeout * 1000;
	char err[300] = "";
	struct pbuf pb = { 0 };
	params_make (&pb, rq, h, script, pi);
	struct worker *w = NULL;
	int tries = 0;
again:
	w = acquire (h, deadline, err, sizeof err);
	if (!w) {
		free (pb.b);
		log_msg ("gestionnaire %s : %s", h->prefix, err);
		rq->note = "gestionnaire indisponible";
		return send_error (rq, 503, "Le programme de cette page n'est pas disponible pour le moment.");
	}
	/* la requête : BEGIN (garder la connexion), PARAMS, STDIN */
	unsigned char begin[8] = { 0, 1, 1, 0, 0, 0, 0, 0 };
	if (rec_send (w->fd, BEGIN, begin, 8) < 0 || stream_send (w->fd, PARAMS, pb.b, pb.n) < 0 ||
		stream_send (w->fd, STDIN_, rq->body ? rq->body : "", rq->blen) < 0) {
		release (w, 0);		/* (mort pendant qu'il attendait : un autre, une fois) */
		if (tries++ == 0)
			goto again;
		free (pb.b);
		rq->note = "gestionnaire mort";
		return send_error (rq, 502, "Le programme de cette page s'est arrêté.");
	}
	free (pb.b);
	struct resp o = { rq, 0, 0, 0, 0, NULL, 0 };
	int ok = 0, why = 0;		/* why : -1 mort, -2 délai, -3 le client parti, -4 en-tête trop long */
	for (;;) {
		unsigned char hd[8];
		int r = read_until (w->fd, hd, 8, deadline);
		if (r < 0) {
			why = r;
			break;
		}
		size_t n = (size_t) (hd[4] << 8 | hd[5]), pad = hd[6];
		int type = hd[1], id = hd[2] << 8 | hd[3];
		char *b = malloc (n + pad + 1);
		if (!b || (r = read_until (w->fd, b, n + pad, deadline)) < 0) {
			free (b);
			why = b ? r : -1;
			break;
		}
		b[n] = 0;
		if (id != 1) {
			free (b);
			continue;
		}
		if (type == STDOUT_ && n) {
			int k = stdout_in (&o, b, n);
			if (k < 0) {
				free (b);
				why = k == -2 ? -4 : -3;
				break;
			}
		} else if (type == STDERR_ && n) {
			while (n && (b[n - 1] == '\n' || b[n - 1] == '\r'))
				b[--n] = 0;
			log_msg ("%s : %s", h->target, b);
		} else if (type == END) {
			free (b);
			ok = 1;
			break;
		}
		free (b);
	}
	if (ok && !o.head_sent) {		/* (rien après l'en-tête, ou un en-tête sans ligne vide) */
		if (o.hlen) {
			if (head_out (&o, o.hdr) < 0)
				why = -3, ok = 0;
		} else {
			rq->note = "gestionnaire muet";
			send_error (rq, 502, "Le programme de cette page n'a rien répondu.");
		}
	}
	if (ok && o.chunked && !rq->head && send_raw (rq, "0\r\n\r\n", 5) < 0)
		rq->keep = 0;
	free (o.hdr);
	release (w, ok);
	if (ok)
		return 0;
	if (why == -2)
		rq->note = "délai dépassé";
	else if (why == -3)
		rq->note = "client parti";
	else if (why == -4)
		rq->note = "en-tête de réponse trop long";
	else
		rq->note = "gestionnaire mort";
	if (!o.head_sent && why != -3)
		return send_error (rq, why == -2 ? 504 : 502, why == -2 ? "Le programme de cette page ne répond pas à temps." :
			"Le programme de cette page s'est arrêté.");
	rq->keep = 0;
	return -1;
}
