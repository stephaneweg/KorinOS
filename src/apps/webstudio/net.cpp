//
// net.cpp -- TCP, TLS (OpenSSL), HTTP (net.h)
//
#include "net.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <openssl/err.h>
#include <openssl/ssl.h>
#include <openssl/x509_vfy.h>
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

namespace ws {

double now () { struct timespec t; clock_gettime (CLOCK_MONOTONIC, &t); return (double) t.tv_sec + (double) t.tv_nsec / 1e9; }

int keep_session (SSL *s, SSL_SESSION *ses)				// (TLS 1.3 donne sa session apres coup : les canaux de donnees la reprennent)
{
	Conn *c = (Conn *) SSL_get_app_data (s);
	if (!c) return 0;
	if (c->m_session) SSL_SESSION_free (c->m_session);
	c->m_session = ses;
	return 1;
}
static SSL_CTX *context ()
{
	static SSL_CTX *c = [] {
		SSL_CTX *x = SSL_CTX_new (TLS_client_method ());
		if (!x) return x;
		SSL_CTX_set_min_proto_version (x, TLS1_2_VERSION);
		SSL_CTX_set_default_verify_paths (x);
		SSL_CTX_set_session_cache_mode (x, SSL_SESS_CACHE_CLIENT | SSL_SESS_CACHE_NO_INTERNAL);
		SSL_CTX_sess_set_new_cb (x, keep_session);
		SSL_CTX_set_options (x, SSL_OP_IGNORE_UNEXPECTED_EOF);
		return x;
	} ();
	return c;
}
bool Conn::wait (bool write, double until)
{
	for (;;)
	{
		if (stop && *stop) return fail (NE_STOP);
		if (now () > until) return fail (NE_TIME);
		struct pollfd p = { m_fd, (short) (write ? POLLOUT : POLLIN), 0 };
		int r = poll (&p, 1, 50);
		if (r > 0) return true;
		if (r < 0 && errno != EINTR) return fail (NE_LOST, strerror (errno));
	}
}
bool Conn::open (const Str &h, int port)
{
	close ();
	error = NE_OK; detail.clear (); host = h;
	struct addrinfo hints, *res = 0;
	memset (&hints, 0, sizeof hints);
	hints.ai_family = AF_INET;
	hints.ai_socktype = SOCK_STREAM;
	if (getaddrinfo (h.c_str (), num (port).c_str (), &hints, &res) != 0 || !res) return fail (NE_HOST, h);
	if (stop && *stop) { freeaddrinfo (res); return fail (NE_STOP); }
	m_fd = socket (res->ai_family, res->ai_socktype, res->ai_protocol);
	int r = m_fd < 0 ? -1 : connect (m_fd, res->ai_addr, res->ai_addrlen), e = errno;
	freeaddrinfo (res);
	if (r != 0) { close (); return fail (NE_CONNECT, h + ":" + num (port) + " (" + strerror (e) + ")"); }
	fcntl (m_fd, F_SETFL, fcntl (m_fd, F_GETFL, 0) | O_NONBLOCK);
	return true;
}
Str Conn::peer () const
{
	struct sockaddr_in a;
	socklen_t n = sizeof a;
	char b[32];
	if (m_fd < 0 || getpeername (m_fd, (struct sockaddr *) &a, &n) != 0 || !inet_ntop (AF_INET, &a.sin_addr, b, sizeof b)) return "";
	return b;
}
bool Conn::tls (const Str &name, const Str &pin, Conn *same)
{
	SSL_CTX *ctx = context ();
	m_ssl = ctx ? SSL_new (ctx) : 0;
	if (!m_ssl) return fail (NE_TLS);
	SSL_set_app_data (m_ssl, this);
	SSL_set_fd (m_ssl, m_fd);
	struct in_addr ip;
	if (inet_pton (AF_INET, name.c_str (), &ip) != 1) { SSL_set_tlsext_host_name (m_ssl, name.c_str ()); SSL_set1_host (m_ssl, name.c_str ()); }
	else X509_VERIFY_PARAM_set1_ip_asc (SSL_get0_param (m_ssl), name.c_str ());
	SSL_set_verify (m_ssl, SSL_VERIFY_NONE, 0);				// (juge apres la poignee de main : l'empreinte est connue)
	if (same && same->m_session)						// (une copie : une coupure de ce canal ne doit pas gater la session de l'autre)
	{
		SSL_SESSION *t = SSL_SESSION_dup (same->m_session);
		if (t) { SSL_set_session (m_ssl, t); SSL_SESSION_free (t); }
	}
	const double until = now () + timeout / 1000.0;
	for (;;)
	{
		ERR_clear_error ();
		int r = SSL_connect (m_ssl);
		if (r == 1) break;
		int e = SSL_get_error (m_ssl, r);
		if (e == SSL_ERROR_WANT_READ || e == SSL_ERROR_WANT_WRITE) { if (!wait (e == SSL_ERROR_WANT_WRITE, until)) return false; continue; }
		char b[200] = "";
		unsigned long q = ERR_get_error ();
		if (q) ERR_error_string_n (q, b, sizeof b);
		return fail (NE_TLS, b);
	}
	X509 *x = SSL_get1_peer_certificate (m_ssl);
	unsigned char md[32];
	unsigned n = 0;
	print.clear ();
	if (x && X509_digest (x, EVP_sha256 (), md, &n)) for (unsigned i = 0; i < n; i++) print += fmt ("%02x", md[i]);
	if (x) X509_free (x);
	long v = SSL_get_verify_result (m_ssl);
	if (!pin.empty () && print == pin) return true;
	if (print.empty () || (v != X509_V_OK && !(same && same->print == print))) return fail (NE_CERT, v != X509_V_OK ? X509_verify_cert_error_string (v) : "");
	return true;
}
int Conn::recv (char *b, int cap)
{
	if (!m_buf.empty ()) { int n = std::min (cap, (int) m_buf.size ()); memcpy (b, m_buf.data (), (size_t) n); m_buf.erase (0, (size_t) n); return n; }
	const double until = now () + timeout / 1000.0;
	for (;;)
	{
		if (m_fd < 0) { fail (NE_LOST); return -1; }
		bool w = false;
		if (m_ssl)
		{
			ERR_clear_error ();
			int r = SSL_read (m_ssl, b, cap);
			if (r > 0) return r;
			int e = SSL_get_error (m_ssl, r);
			if (e == SSL_ERROR_ZERO_RETURN) return 0;
			if (e == SSL_ERROR_WANT_WRITE) w = true;
			else if (e != SSL_ERROR_WANT_READ) { fail (NE_LOST); return -1; }
		}
		else
		{
			ssize_t r = ::recv (m_fd, b, (size_t) cap, 0);
			if (r >= 0) return (int) r;
			if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) { fail (NE_LOST, strerror (errno)); return -1; }
		}
		if (!wait (w, until)) return -1;
	}
}
bool Conn::send (const char *p, size_t n)
{
	double until = now () + timeout / 1000.0;
	while (n)
	{
		if (stop && *stop) return fail (NE_STOP);
		if (m_fd < 0) return fail (NE_LOST);
		int k = (int) std::min (n, (size_t) 32768);
		bool w = true;
		ssize_t r;
		if (m_ssl)
		{
			ERR_clear_error ();
			r = SSL_write (m_ssl, p, k);
			if (r <= 0) { int e = SSL_get_error (m_ssl, (int) r); if (e == SSL_ERROR_WANT_READ) w = false; else if (e != SSL_ERROR_WANT_WRITE) return fail (NE_LOST); r = 0; }
		}
		else
		{
			r = ::send (m_fd, p, (size_t) k, MSG_NOSIGNAL);
			if (r < 0) { if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) return fail (NE_LOST, strerror (errno)); r = 0; }
		}
		if (r > 0) { p += r; n -= (size_t) r; until = now () + timeout / 1000.0; }
		else if (!wait (w, until)) return false;
	}
	return true;
}
bool Conn::line (Str &out)
{
	out.clear ();
	for (;;)
	{
		size_t k = m_buf.find ('\n');
		if (k != Str::npos) { out = m_buf.substr (0, k); m_buf.erase (0, k + 1); if (!out.empty () && out.back () == '\r') out.pop_back (); return true; }
		if (m_buf.size () > 65536) return fail (NE_PROTO);
		Str was;
		was.swap (m_buf);
		char b[4096];
		int n = recv (b, sizeof b);
		m_buf = was;
		if (n <= 0) return n < 0 ? false : fail (NE_LOST);
		m_buf.append (b, (size_t) n);
	}
}
bool Conn::rest (Str &out, size_t most)
{
	char b[16384];
	for (int n; (n = recv (b, sizeof b)) != 0; ) { if (n < 0) return false; if (out.size () < most) out.append (b, std::min ((size_t) n, most - out.size ())); }
	return true;
}
void Conn::finish ()
{
	if (m_ssl) { SSL_shutdown (m_ssl); shutdown (m_fd, SHUT_WR); }
	else if (m_fd >= 0) shutdown (m_fd, SHUT_WR);
	char b[256];
	int was = timeout, e = error;
	Str d = detail;
	timeout = 3000;
	while (m_fd >= 0 && recv (b, sizeof b) > 0) ;
	timeout = was; error = e; detail = d;
	close ();
}
void Conn::close ()
{
	if (m_ssl) { SSL_set_app_data (m_ssl, 0); SSL_free (m_ssl); m_ssl = 0; }
	if (m_session) { SSL_SESSION_free (m_session); m_session = 0; }
	if (m_fd >= 0) ::close (m_fd);
	m_fd = -1;
	m_buf.clear ();
}

// ---- HTTP ------------------------------------------------------------------------------------------------------------------------------
bool Url::parse (const Str &u0)
{
	Str u = trim (u0), l = lower (u);
	https = begins (l, "https://");
	if (!https && !begins (l, "http://")) { if (has (u, "://") || u.empty ()) return false; u = "http://" + u; }
	u.erase (0, https ? 8 : 7);
	port = https ? 443 : 80;
	size_t s = u.find_first_of ("/?#");
	host = u.substr (0, s);
	path = s == Str::npos ? Str ("/") : u.substr (s);
	if (path[0] != '/') path = "/" + path;
	size_t f = path.find ('#');
	if (f != Str::npos) path.erase (f);
	size_t at = host.rfind ('@');
	if (at != Str::npos) host.erase (0, at + 1);
	size_t c = host.find (':');
	if (c != Str::npos) { port = atoi (host.c_str () + c + 1); host.erase (c); }
	Str p;
	for (unsigned char c2 : path) if (c2 <= 32 || c2 >= 127 || c2 == '"' || c2 == '<' || c2 == '>') p += fmt ("%%%02X", c2); else p += (char) c2;
	path = p;
	return !host.empty () && port > 0 && port < 65536;
}
Str Url::text () const { return Str (https ? "https://" : "http://") + host + (port == (https ? 443 : 80) ? Str () : ":" + num (port)) + path; }
Str Reply::head (const char *n) const { for (auto &h : heads) if (h.first == n) return h.second; return ""; }

static bool one (const Url &u, std::atomic<bool> *stop, bool headOnly, size_t most, Reply &r)
{
	Conn c;
	c.stop = stop;
	auto bad = [&] { r.status = 0; r.error = c.error ? c.error : (int) NE_PROTO; r.detail = c.detail; return false; };
	if (!c.open (u.host, u.port) || (u.https && !c.tls (u.host, ""))) return bad ();
	Str q = Str (headOnly ? "HEAD " : "GET ") + u.path + " HTTP/1.1\r\nHost: " + u.host + (u.port == (u.https ? 443 : 80) ? Str () : ":" + num (u.port)) + "\r\nUser-Agent: WebStudio\r\nAccept: */*\r\nConnection: close\r\n\r\n";
	Str l;
	if (!c.send (q) || !c.line (l) || !begins (l, "HTTP/")) return bad ();
	size_t s = l.find (' ');
	r.status = s == Str::npos ? 0 : atoi (l.c_str () + s);
	r.heads.clear ();
	while (c.line (l) && !l.empty ()) { size_t k = l.find (':'); if (k != Str::npos) r.heads.push_back ({ lower (trim (l.substr (0, k))), trim (l.substr (k + 1)) }); }
	if (c.error || r.status < 100) return bad ();
	r.body.clear ();
	Str len = r.head ("content-length");
	r.size = len.empty () ? 0 : atoll (len.c_str ());
	if (headOnly || r.status == 204 || r.status == 304) return true;
	long long got = 0;
	char b[16384];
	auto take = [&] (long long want) { while (want > 0) { int n = c.recv (b, (int) std::min (want, (long long) sizeof b)); if (n <= 0) return false; if (r.body.size () < most) r.body.append (b, (size_t) n); want -= n; got += n; } return true; };
	if (has (lower (r.head ("transfer-encoding")), "chunked"))
	{
		for (;;) { if (!c.line (l)) return bad (); long long n = strtoll (l.c_str (), 0, 16); if (n <= 0) break; if (!take (n) || !c.line (l)) return bad (); }
	}
	else if (!len.empty ()) { if (!take (r.size)) return bad (); }
	else { if (!c.rest (r.body, most)) return bad (); got = (long long) r.body.size (); }
	r.size = got;
	return true;
}
Reply http_get (const Str &url, std::atomic<bool> *stop, bool headOnly, size_t most)
{
	Reply r;
	Url u;
	r.url = url;
	if (!u.parse (url)) { r.error = NE_HOST; return r; }
	double t = now ();
	for (int k = 0; k < 6; k++)
	{
		r.url = u.text ();
		if (!one (u, stop, headOnly, most, r)) break;
		Str to = r.head ("location");
		if (r.status < 300 || r.status > 399 || to.empty ()) break;
		Url n = u;
		if (has (to, "://")) { if (!n.parse (to)) break; }
		else if (begins (to, "//")) { if (!n.parse ((u.https ? "https:" : "http:") + to)) break; }
		else { Str p = to[0] == '/' ? to : dir_name (u.path.substr (0, u.path.find ('?'))) + "/" + to; Url x; if (!x.parse ("http://a" + p)) break; n.path = x.path; }
		u = n;
	}
	r.ms = (int) ((now () - t) * 1000);
	return r;
}

} // namespace ws
