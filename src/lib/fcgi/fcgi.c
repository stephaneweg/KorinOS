/*
 * fcgi.c -- le côté programme de FastCGI (fcgi.h) : lire les enregistrements (BEGIN_REQUEST, PARAMS, STDIN), écrire
 * la réponse en flux (STDOUT par morceaux, puis END_REQUEST). Une requête à la fois ; la connexion gardée
 * (FCGI_KEEP_CONN) pour la suivante. fd 0 : un socket connecté (webd de Korin : socketpair), ou qui écoute (la norme :
 * accept, une connexion après l'autre). C sur libposix ou une libc ordinaire (essais sur l'hôte).
 */
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include "fcgi.h"

enum { BEGIN = 1, ABORT = 2, END = 3, PARAMS = 4, STDIN_ = 5, STDOUT_ = 6, STDERR_ = 7, GET_VALUES = 9,
       GET_VALUES_RESULT = 10, UNKNOWN_TYPE = 11 };
#define RESPONDER	1
#define KEEP_CONN	1
#define OUT_MAX		8192

struct fcgi_req {
	int id;
	int keep;
	char **names, **values;
	int nparams, cap;
	char *body;
	size_t blen, bcap;
	int status;
	char *head;			/* les en-têtes de la réponse, avant le corps */
	size_t hlen, hcap;
	int head_sent, done, broken;
	char out[OUT_MAX];
	size_t olen;
};

static int s_fd = -1;			/* la connexion avec webd */
static int s_listen = -1;		/* 1 : fd 0 écoute (accept), 0 : fd 0 est la connexion */
static struct fcgi_req s_req;
static int s_have;

/* ---- lire, écrire ---- */
static int read_full (void *b, size_t n)
{
	char *p = b;
	while (n) {
		ssize_t r = read (s_fd, p, n);
		if (r < 0 && errno == EINTR)
			continue;
		if (r <= 0)
			return -1;
		p += r;
		n -= (size_t) r;
	}
	return 0;
}

static int write_full (const void *b, size_t n)
{
	const char *p = b;
	while (n) {
		ssize_t r = write (s_fd, p, n);
		if (r < 0 && errno == EINTR)
			continue;
		if (r <= 0)
			return -1;
		p += r;
		n -= (size_t) r;
	}
	return 0;
}

static int record (int type, int id, const void *b, size_t n)
{
	unsigned char h[8] = { 1, (unsigned char) type, (unsigned char) (id >> 8), (unsigned char) id,
			       (unsigned char) (n >> 8), (unsigned char) n, 0, 0 };
	if (write_full (h, 8) < 0)
		return -1;
	return n ? write_full (b, n) : 0;
}

/* -> 0 et l'enregistrement (son contenu dans *b, malloc), -1 : fin de la connexion */
static int read_record (int *type, int *id, unsigned char **b, size_t *n)
{
	unsigned char h[8];
	if (read_full (h, 8) < 0)
		return -1;
	*type = h[1];
	*id = h[2] << 8 | h[3];
	*n = (size_t) (h[4] << 8 | h[5]);
	size_t pad = h[6];
	*b = malloc (*n + pad + 1);
	if (!*b || read_full (*b, *n + pad) < 0) {
		free (*b);
		return -1;
	}
	(*b)[*n] = 0;
	return 0;
}

/* ---- la requête ---- */
static void req_clear (struct fcgi_req *r)
{
	for (int i = 0; i < r->nparams; i++) {
		free (r->names[i]);
		free (r->values[i]);
	}
	free (r->names);
	free (r->values);
	free (r->body);
	free (r->head);
	memset (r, 0, sizeof *r);
}

static int nv_len (const unsigned char **p, const unsigned char *e, size_t *len)
{
	if (*p >= e)
		return -1;
	if (**p < 128) {
		*len = *(*p)++;
		return 0;
	}
	if (*p + 4 > e)
		return -1;
	*len = (size_t) ((*p)[0] & 0x7F) << 24 | (size_t) (*p)[1] << 16 | (size_t) (*p)[2] << 8 | (*p)[3];
	*p += 4;
	return 0;
}

static void param_add (struct fcgi_req *r, const char *n, size_t nl, const char *v, size_t vl)
{
	if (r->nparams == r->cap) {
		r->cap = r->cap ? r->cap * 2 : 32;
		r->names = realloc (r->names, (size_t) r->cap * sizeof *r->names);
		r->values = realloc (r->values, (size_t) r->cap * sizeof *r->values);
	}
	r->names[r->nparams] = strndup (n, nl);
	r->values[r->nparams] = strndup (v, vl);
	r->nparams++;
}

/* les paires nom-valeur d'un flux PARAMS (déjà mis bout à bout) */
static void params_parse (struct fcgi_req *r, const unsigned char *p, size_t n)
{
	const unsigned char *e = p + n;
	while (p < e) {
		size_t nl, vl;
		if (nv_len (&p, e, &nl) < 0 || nv_len (&p, e, &vl) < 0 || p + nl + vl > e)
			return;
		param_add (r, (const char *) p, nl, (const char *) p + nl, vl);
		p += nl + vl;
	}
}

static void get_values_reply (const unsigned char *b, size_t n)
{
	unsigned char out[256];
	size_t o = 0;
	const unsigned char *p = b, *e = b + n;
	while (p < e) {
		size_t nl, vl;
		if (nv_len (&p, e, &nl) < 0 || nv_len (&p, e, &vl) < 0 || p + nl + vl > e)
			break;
		const char *v = NULL;
		if (nl == 14 && !memcmp (p, "FCGI_MAX_CONNS", 14))
			v = "1";
		else if (nl == 13 && !memcmp (p, "FCGI_MAX_REQS", 13))
			v = "1";
		else if (nl == 15 && !memcmp (p, "FCGI_MPXS_CONNS", 15))
			v = "0";
		if (v && nl < 100 && o + nl + 3 < sizeof out) {
			out[o++] = (unsigned char) nl;
			out[o++] = 1;
			memcpy (out + o, p, nl);
			o += nl;
			out[o++] = (unsigned char) *v;
		}
		p += nl + vl;
	}
	record (GET_VALUES_RESULT, 0, out, o);
}

static void end_request (int id, int app, int proto)
{
	unsigned char b[8] = { (unsigned char) (app >> 24), (unsigned char) (app >> 16), (unsigned char) (app >> 8),
			       (unsigned char) app, (unsigned char) proto, 0, 0, 0 };
	record (END, id, b, 8);
}

static int open_conn (void)
{
	if (s_listen < 0) {
		struct sockaddr_storage ss;
		socklen_t sl = sizeof ss;
		s_listen = getpeername (0, (struct sockaddr *) &ss, &sl) == 0 ? 0 : 1;
		if (!s_listen)
			s_fd = 0;
	}
	if (s_fd >= 0)
		return 0;
	if (!s_listen)
		return -1;			/* (la connexion de webd est fermée : fini) */
	for (;;) {
		int fd = accept (0, NULL, NULL);
		if (fd >= 0) {
			s_fd = fd;
			return 0;
		}
		if (errno != EINTR)
			return -1;
	}
}

static void close_conn (void)
{
	if (s_fd >= 0 && s_listen)
		close (s_fd);
	s_fd = -1;
}

int fcgi_accept (fcgi_req **out)
{
	if (s_have) {
		fcgi_finish (&s_req);
		int keep = s_req.keep && !s_req.broken;
		req_clear (&s_req);
		s_have = 0;
		if (!keep)
			close_conn ();
	}
	for (;;) {
		if (open_conn () < 0)
			return -1;
		struct fcgi_req *r = &s_req;
		unsigned char *pbuf = NULL;
		size_t plen = 0;
		int state = 0;			/* 0 : BEGIN attendu, 1 : PARAMS, 2 : STDIN */
		for (;;) {
			int type, id;
			unsigned char *b;
			size_t n;
			if (read_record (&type, &id, &b, &n) < 0) {
				free (pbuf);
				req_clear (r);
				close_conn ();
				break;
			}
			if (id == 0) {			/* (enregistrements de gestion) */
				if (type == GET_VALUES)
					get_values_reply (b, n);
				else {
					unsigned char u[8] = { (unsigned char) type };
					record (UNKNOWN_TYPE, 0, u, 8);
				}
				free (b);
				continue;
			}
			if (type == BEGIN && n >= 8) {
				int role = b[0] << 8 | b[1], flags = b[2];
				free (b);
				if (role != RESPONDER) {
					end_request (id, 0, 3);	/* FCGI_UNKNOWN_ROLE */
					continue;
				}
				req_clear (r);
				free (pbuf);
				pbuf = NULL;
				plen = 0;
				r->id = id;
				r->keep = (flags & KEEP_CONN) != 0;
				state = 1;
				r->status = 200;
				continue;
			}
			if (state == 0 || id != r->id) {	/* (une autre requête : pas de multiplexage) */
				if (type == BEGIN)
					end_request (id, 0, 1);	/* FCGI_CANT_MPX_CONN */
				free (b);
				continue;
			}
			if (type == ABORT) {
				free (b);
				end_request (id, 0, 0);
				state = 0;
				continue;
			}
			if (type == PARAMS) {
				if (n == 0) {
					params_parse (r, pbuf, plen);
					free (pbuf);
					pbuf = NULL;
					plen = 0;
					state = 2;
				} else {
					unsigned char *nb = realloc (pbuf, plen + n);
					if (nb) {
						memcpy (nb + plen, b, n);
						pbuf = nb;
						plen += n;
					}
				}
				free (b);
				continue;
			}
			if (type == STDIN_) {
				if (n == 0) {
					free (b);
					if (!r->body)
						r->body = calloc (1, 1);
					s_have = 1;
					*out = r;
					return 0;
				}
				if (r->blen + n + 1 > r->bcap) {
					r->bcap = (r->blen + n + 1) * 2;
					r->body = realloc (r->body, r->bcap);
				}
				memcpy (r->body + r->blen, b, n);
				r->blen += n;
				r->body[r->blen] = 0;
				free (b);
				continue;
			}
			free (b);
		}
	}
}

const char *fcgi_param (fcgi_req *r, const char *name)
{
	for (int i = 0; i < r->nparams; i++)
		if (!strcmp (r->names[i], name))
			return r->values[i];
	return NULL;
}

int fcgi_param_at (fcgi_req *r, int n, const char **name, const char **value)
{
	if (n < 0 || n >= r->nparams)
		return 0;
	*name = r->names[n];
	*value = r->values[n];
	return 1;
}

const char *fcgi_body (fcgi_req *r, size_t *len)
{
	if (len)
		*len = r->blen;
	return r->body ? r->body : "";
}

/* ---- la réponse ---- */
void fcgi_status (fcgi_req *r, int status)
{
	r->status = status;
}

static void head_add (fcgi_req *r, const char *s)
{
	size_t n = strlen (s);
	if (r->hlen + n + 1 > r->hcap) {
		r->hcap = (r->hlen + n + 1) * 2 + 256;
		r->head = realloc (r->head, r->hcap);
	}
	memcpy (r->head + r->hlen, s, n + 1);
	r->hlen += n;
}

void fcgi_header (fcgi_req *r, const char *name, const char *value)
{
	if (r->head_sent)
		return;
	head_add (r, name);
	head_add (r, ": ");
	head_add (r, value);
	head_add (r, "\r\n");
}

static int flush_out (fcgi_req *r)
{
	if (r->olen && !r->broken && record (STDOUT_, r->id, r->out, r->olen) < 0)
		r->broken = 1;
	r->olen = 0;
	return r->broken ? -1 : 0;
}

static int out_add (fcgi_req *r, const void *b, size_t n)
{
	const char *p = b;
	while (n) {
		size_t k = OUT_MAX - r->olen;
		if (k > n)
			k = n;
		memcpy (r->out + r->olen, p, k);
		r->olen += k;
		p += k;
		n -= k;
		if (r->olen == OUT_MAX && flush_out (r) < 0)
			return -1;
	}
	return 0;
}

static int send_head (fcgi_req *r)
{
	if (r->head_sent)
		return 0;
	r->head_sent = 1;
	char st[64];
	snprintf (st, sizeof st, "Status: %d\r\n", r->status);
	if (out_add (r, st, strlen (st)) < 0 || (r->hlen && out_add (r, r->head, r->hlen) < 0))
		return -1;
	if (!r->head || !strstr (r->head, "Content-Type:"))
		if (out_add (r, "Content-Type: text/html; charset=utf-8\r\n", 40) < 0)
			return -1;
	return out_add (r, "\r\n", 2);
}

int fcgi_write (fcgi_req *r, const void *b, size_t n)
{
	if (r->done || r->broken)
		return -1;
	if (send_head (r) < 0)
		return -1;
	return out_add (r, b, n);
}

int fcgi_puts (fcgi_req *r, const char *s)
{
	return fcgi_write (r, s, strlen (s));
}

int fcgi_printf (fcgi_req *r, const char *fmt, ...)
{
	char b[2048];
	va_list ap;
	va_start (ap, fmt);
	int n = vsnprintf (b, sizeof b, fmt, ap);
	va_end (ap);
	if (n < 0)
		return -1;
	if ((size_t) n < sizeof b)
		return fcgi_write (r, b, (size_t) n);
	char *big = malloc ((size_t) n + 1);
	if (!big)
		return -1;
	va_start (ap, fmt);
	vsnprintf (big, (size_t) n + 1, fmt, ap);
	va_end (ap);
	int k = fcgi_write (r, big, (size_t) n);
	free (big);
	return k;
}

int fcgi_html (fcgi_req *r, const char *s)
{
	const char *p = s;
	for (; *s; s++) {
		const char *e = *s == '<' ? "&lt;" : *s == '>' ? "&gt;" : *s == '&' ? "&amp;" : *s == '"' ? "&quot;" :
			*s == '\'' ? "&#39;" : NULL;
		if (!e)
			continue;
		if (s > p && fcgi_write (r, p, (size_t) (s - p)) < 0)
			return -1;
		if (fcgi_puts (r, e) < 0)
			return -1;
		p = s + 1;
	}
	return s > p ? fcgi_write (r, p, (size_t) (s - p)) : 0;
}

void fcgi_login (fcgi_req *r)
{
	fcgi_status (r, 401);
	fcgi_header (r, "X-Korin-Login", "required");
}

int fcgi_csrf_field (fcgi_req *r)
{
	const char *t = fcgi_param (r, "KORIN_CSRF");
	if (!t || !*t)
		return 0;
	fcgi_puts (r, "<input type=\"hidden\" name=\"korin_csrf\" value=\"");
	fcgi_html (r, t);
	return fcgi_puts (r, "\">");
}

void fcgi_log (fcgi_req *r, const char *fmt, ...)
{
	char b[1024];
	va_list ap;
	va_start (ap, fmt);
	int n = vsnprintf (b, sizeof b, fmt, ap);
	va_end (ap);
	if (n > (int) sizeof b - 1)
		n = (int) sizeof b - 1;
	if (n > 0 && !r->broken && record (STDERR_, r->id, b, (size_t) n) < 0)
		r->broken = 1;
}

int fcgi_finish (fcgi_req *r)
{
	if (r->done)
		return 0;
	if (!r->broken) {
		send_head (r);
		flush_out (r);
	}
	r->done = 1;
	if (r->broken)
		return -1;
	if (record (STDOUT_, r->id, NULL, 0) < 0) {
		r->broken = 1;
		return -1;
	}
	end_request (r->id, 0, 0);
	return 0;
}

/* ---- les formulaires ---- */
static int hexv (int c)
{
	return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

int fcgi_form_value (const char *q, const char *name, char *out, size_t n)
{
	if (!q || !n)
		return -1;
	size_t nl = strlen (name);
	const char *p = q;
	while (*p) {
		const char *amp = strchr (p, '&'), *end = amp ? amp : p + strlen (p);
		const char *eq = memchr (p, '=', (size_t) (end - p));
		const char *ke = eq ? eq : end;
		if ((size_t) (ke - p) == nl && !memcmp (p, name, nl)) {
			size_t o = 0;
			for (const char *v = eq ? eq + 1 : end; v < end && o + 1 < n; v++) {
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
		p = amp ? amp + 1 : end;
	}
	return -1;
}

int fcgi_query (fcgi_req *r, const char *name, char *out, size_t n)
{
	return fcgi_form_value (fcgi_param (r, "QUERY_STRING"), name, out, n);
}

int fcgi_form (fcgi_req *r, const char *name, char *out, size_t n)
{
	const char *ct = fcgi_param (r, "CONTENT_TYPE");
	if (!ct || strncmp (ct, "application/x-www-form-urlencoded", 33))
		return -1;
	return fcgi_form_value (r->body, name, out, n);
}
