/*
 * qmp.c -- Machines virtuelles : le client QMP (qmp.h). Une ligne par message ; la bienvenue de QEMU
 * ({"QMP": {...}}), puis qmp_capabilities, puis des commandes ; QEMU envoie aussi des événements
 * ({"event": "STOP", ...}) à tout moment, entre deux réponses.
 */
#include "qmp.h"

#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>

static long now_ms (void)
{
	struct timespec t;
	clock_gettime (CLOCK_MONOTONIC, &t);
	return (long) t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

void qmp_init (struct qmp *q)
{
	q->fd = -1;
	q->len = 0;
	q->seq = 0;
	q->on_reply = 0;
	q->reply_data = 0;
}

void qmp_close (struct qmp *q)
{
	if (q->fd >= 0)
		close (q->fd);
	q->fd = -1;
	q->len = 0;
}

/* ---- JSON, juste ce qu'il faut ---------------------------------------------------------------------------------- */

static const char *find_key (const char *j, const char *key)
{
	size_t k = strlen (key);
	for (const char *p = j; (p = strchr (p, '"')); p++)
	{
		if (!strncmp (p + 1, key, k) && p[1 + k] == '"')
		{
			const char *v = p + 2 + k;
			while (*v == ' ' || *v == '\t')
				v++;
			if (*v == ':')
			{
				v++;
				while (*v == ' ' || *v == '\t')
					v++;
				return v;
			}
		}
		/* (sauter le reste de cette chaîne) */
		for (p++; *p && *p != '"'; p++)
			if (*p == '\\' && p[1])
				p++;
		if (!*p)
			break;
	}
	return 0;
}

int qmp_json_str (const char *j, const char *key, char *out, size_t cap)
{
	const char *v = find_key (j, key);
	if (!v || *v != '"' || !cap)
		return 0;
	size_t n = 0;
	for (v++; *v && *v != '"'; v++)
	{
		char ch = *v;
		if (ch == '\\' && v[1])
		{
			v++;
			if (*v == 'r')			/* (les \r\n de HMP : la fin de ligne suffit) */
				continue;
			if (*v == 'u' && v[1] && v[2] && v[3] && v[4])
			{
				unsigned cp = (unsigned) strtoul ((char[5]) { v[1], v[2], v[3], v[4], 0 }, 0, 16);
				v += 4;
				ch = cp < 0x80 ? (char) cp : '?';
			}
			else
				ch = *v == 'n' ? '\n' : *v == 't' ? '\t' : *v;
		}
		if (n + 1 < cap)
			out[n++] = ch;
	}
	out[n] = 0;
	return 1;
}

int qmp_json_num (const char *j, const char *key, long long *out)
{
	const char *v = find_key (j, key);
	if (!v || !((*v >= '0' && *v <= '9') || *v == '-'))
		return 0;
	*out = strtoll (v, 0, 10);
	return 1;
}

int qmp_reply_id (const char *j, char *out, size_t cap)
{
	const char *last = 0;
	for (const char *p = j; (p = strstr (p, "\"id\"")); p += 4)
		last = p;
	if (!last)
		return 0;
	return qmp_json_str (last, "id", out, cap);
}

const char *qmp_disk_entry (const char *json, char *seg, size_t cap)
{
	const char *p = json;
	while ((p = strstr (p, "\"device\": \"")))
	{
		const char *name = p + 11, *next = strstr (p + 11, "\"device\": \"");
		size_t n = next ? (size_t) (next - p) : strlen (p);
		/* (pas les lecteurs de DVD « ide1-cd0 », « ide2-cd0 », ni les disquettes « floppy0 », ni les micrologiciels) */
		const char *q = strchr (name, '"');
		int cd = q && q - name >= 4 && !strncmp (q - 4, "-cd", 3);
		if (!cd && strncmp (name, "floppy", 6) && strncmp (name, "pflash", 6))
		{
			if (n >= cap)
				n = cap - 1;
			memcpy (seg, p, n);
			seg[n] = 0;
			return seg;
		}
		if (!next)
			break;
		p = next;
	}
	return 0;
}

void qmp_json_drop (char *j, const char *key)
{
	char pat[64];
	snprintf (pat, sizeof pat, "\"%s\": {", key);
	char *a = strstr (j, pat);
	if (!a)
		return;
	char *p = a + strlen (pat) - 1;
	int depth = 0, str = 0;
	for (; *p; p++)
	{
		if (str)
		{
			if (*p == '\\' && p[1]) p++;
			else if (*p == '"') str = 0;
			continue;
		}
		if (*p == '"') str = 1;
		else if (*p == '{') depth++;
		else if (*p == '}' && --depth == 0) { p++; break; }
	}
	if (*p == ',') p++;
	if (*p == ' ') p++;
	memmove (a, p, strlen (p) + 1);
}

int qmp_json_bool (const char *j, const char *key)
{
	const char *v = find_key (j, key);
	if (!v)
		return -1;
	return !strncmp (v, "true", 4) ? 1 : !strncmp (v, "false", 5) ? 0 : -1;
}

int qmp_json_quote (const char *s, char *out, size_t cap)
{
	size_t n = 0;
	if (cap < 3)
		return 0;
	out[n++] = '"';
	for (; *s && n + 3 < cap; s++)
	{
		unsigned char ch = (unsigned char) *s;
		if (ch == '"' || ch == '\\')
		{
			out[n++] = '\\';
			out[n++] = (char) ch;
		}
		else if (ch < 32)
		{
			if (n + 7 >= cap)
				break;
			n += (size_t) snprintf (out + n, cap - n, "\\u%04x", ch);
		}
		else
			out[n++] = (char) ch;
	}
	out[n++] = '"';
	out[n] = 0;
	return (int) n;
}

/* ---- les lignes ------------------------------------------------------------------------------------------------- */

/* lit ce qui est arrivé, en attendant au plus ms (0 : sans attendre) -> octets lus ; 0 : rien ; -1 : fermée */
static int fill (struct qmp *q, int ms)
{
	if (q->fd < 0)
		return -1;
	struct pollfd p = { q->fd, POLLIN, 0 };
	int r = poll (&p, 1, ms);
	if (r < 0)
		return errno == EINTR ? 0 : -1;
	if (r == 0)
		return 0;
	if (!(p.revents & (POLLIN | POLLHUP | POLLERR)))
		return 0;
	if (q->len >= (int) sizeof q->buf - 1)	/* (une ligne plus longue que le tampon : jetée) */
		q->len = 0;
	ssize_t n = recv (q->fd, q->buf + q->len, sizeof q->buf - 1 - (size_t) q->len, 0);
	if (n <= 0)
	{
		if (n < 0 && (errno == EINTR || errno == EAGAIN))
			return 0;
		return -1;
	}
	q->len += (int) n;
	q->buf[q->len] = 0;
	return (int) n;
}

/* la prochaine ligne complète du tampon, dans line -> 1 ; 0 : pas encore */
static int take_line (struct qmp *q, char *line, size_t cap)
{
	char *nl = memchr (q->buf, '\n', (size_t) q->len);
	if (!nl)
		return 0;
	size_t l = (size_t) (nl - q->buf);
	size_t c = l < cap - 1 ? l : cap - 1;
	memcpy (line, q->buf, c);
	while (c && (line[c - 1] == '\r'))
		c--;
	line[c] = 0;
	memmove (q->buf, nl + 1, (size_t) q->len - l - 1);
	q->len -= (int) (l + 1);
	q->buf[q->len] = 0;
	return 1;
}

static int is_event (const char *line, qmp_event_fn fn, void *data)
{
	if (strncmp (line, "{\"timestamp\"", 13) && !strstr (line, "\"event\": \""))	/* (une réponse peut citer « event ») */
		return 0;
	if (strstr (line, "\"return\"") || strstr (line, "\"error\""))
		return 0;
	char name[48];
	if (!qmp_json_str (line, "event", name, sizeof name))
		return 0;
	if (fn)
		fn (name, line, data);
	return 1;
}

/* une réponse d'un qmp_send (son id n'est pas « mine ») : à on_reply -> 1 */
static int is_other_reply (struct qmp *q, const char *line, const char *mine)
{
	char id[32];
	if (!(strstr (line, "\"return\"") || strstr (line, "\"error\"")) || !qmp_reply_id (line, id, sizeof id))
		return 0;
	if (mine && !strcmp (id, mine))
		return 0;
	if (q->on_reply)
		q->on_reply (id, line, q->reply_data);
	return 1;
}

/* attend une ligne qui n'est pas un événement (ceux-là vont à fn) -> 1 ; -1 : perdue ou trop tard */
static int wait_reply (struct qmp *q, char *line, size_t cap, int timeout_ms, qmp_event_fn fn, void *data)
{
	long end = now_ms () + timeout_ms;
	for (;;)
	{
		while (take_line (q, line, cap))
		{
			if (!line[0] || is_event (line, fn, data))
				continue;
			return 1;
		}
		long left = end - now_ms ();
		if (left <= 0)
			return -1;
		if (fill (q, (int) (left > 100 ? 100 : left)) < 0)
			return -1;
	}
}

static int send_all (struct qmp *q, const char *s, size_t n)
{
	while (n)
	{
		ssize_t k = send (q->fd, s, n, 0);
		if (k < 0 && errno == EINTR)
			continue;
		if (k <= 0)
			return -1;
		s += k;
		n -= (size_t) k;
	}
	return 0;
}

/* ---- la connexion ----------------------------------------------------------------------------------------------- */

int qmp_open (struct qmp *q, int port, int timeout_ms)
{
	qmp_close (q);
	int fd = socket (AF_INET, SOCK_STREAM, 0);
	if (fd < 0)
		return -1;
	struct sockaddr_in a;
	memset (&a, 0, sizeof a);
	a.sin_family = AF_INET;
	a.sin_port = htons ((unsigned short) port);
	a.sin_addr.s_addr = htonl (INADDR_LOOPBACK);
	if (connect (fd, (struct sockaddr *) &a, sizeof a) != 0)
	{
		close (fd);
		return -1;
	}
	q->fd = fd;
	q->len = 0;
	static char line[4096];
	/* la bienvenue {"QMP": ...}, puis le mode commande */
	if (wait_reply (q, line, sizeof line, timeout_ms, 0, 0) < 0 || !strstr (line, "\"QMP\""))
	{
		qmp_close (q);
		return -1;
	}
	char rep[256];
	if (qmp_exec (q, "qmp_capabilities", 0, rep, sizeof rep, timeout_ms, 0, 0) != 0)
	{
		qmp_close (q);
		return -1;
	}
	return 0;
}

int qmp_exec (struct qmp *q, const char *cmd, const char *args, char *reply, size_t cap, int timeout_ms,
	      qmp_event_fn fn, void *data)
{
	if (q->fd < 0)
		return -1;
	char mine[16];
	snprintf (mine, sizeof mine, "s%u", ++q->seq);
	if (qmp_send (q, cmd, args, mine) < 0)
		return -1;
	static char line[65536];
	for (;;)
	{
		int w = wait_reply (q, line, sizeof line, timeout_ms, fn, data);
		if (w > 0 && is_other_reply (q, line, mine))
			continue;
		if (w < 0)
		{
			/* quit : QEMU ferme sans toujours répondre ; c'est une réussite */
			int quit = !strcmp (cmd, "quit");
			qmp_close (q);
			if (quit)
			{
				if (reply && cap)
					reply[0] = 0;
				return 0;
			}
			return -1;
		}
		if (strstr (line, "\"return\""))
		{
			if (reply && cap)
				snprintf (reply, cap, "%s", line);
			return 0;
		}
		if (strstr (line, "\"error\""))
		{
			if (reply && cap && !qmp_json_str (line, "desc", reply, cap))
				snprintf (reply, cap, "%s", line);
			return 1;
		}
		/* (autre chose : une nouvelle bienvenue ? on attend encore) */
	}
}

int qmp_send (struct qmp *q, const char *cmd, const char *args, const char *id)
{
	if (q->fd < 0)
		return -1;
	char msg[2048];
	int n;
	if (args && *args)
		n = snprintf (msg, sizeof msg, "{\"execute\": \"%s\", \"arguments\": %s, \"id\": \"%s\"}\r\n", cmd, args, id);
	else
		n = snprintf (msg, sizeof msg, "{\"execute\": \"%s\", \"id\": \"%s\"}\r\n", cmd, id);
	if (n < 0 || (size_t) n >= sizeof msg || send_all (q, msg, (size_t) n) < 0)
	{
		qmp_close (q);
		return -1;
	}
	return 0;
}

int qmp_pump (struct qmp *q, qmp_event_fn fn, void *data)
{
	if (q->fd < 0)
		return -1;
	int events = 0, closed = 0;
	for (int i = 0; i < 16; i++)
	{
		int r = fill (q, 0);
		if (r < 0)
		{
			closed = 1;
			break;
		}
		if (r == 0)
			break;
	}
	static char line[65536];
	while (take_line (q, line, sizeof line))
	{
		if (is_event (line, fn, data))
			events++;
		else
			is_other_reply (q, line, 0);
	}
	if (closed)
	{
		qmp_close (q);
		return -1;
	}
	return events;
}
