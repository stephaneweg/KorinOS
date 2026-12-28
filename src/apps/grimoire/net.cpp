// net.cpp -- Grimoire : HTTP/1.1 sur les sockets, TLS par OpenSSL (net.h). Le transport vient de PocketQI (http.h).
#include "net.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <openssl/err.h>
#include <openssl/ssl.h>
#include <openssl/x509_vfy.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
#include <algorithm>

namespace gr {

unsigned nowMs () { struct timespec t; clock_gettime (CLOCK_MONOTONIC, &t); return (unsigned) (t.tv_sec * 1000 + t.tv_nsec / 1000000); }

static SSL_CTX *g_ctx;
static void tlsInit ()
{
#ifdef SIGPIPE
	signal (SIGPIPE, SIG_IGN);	// (une connexion gardée que le service a fermée)
#endif
	if ((g_ctx = SSL_CTX_new (TLS_client_method ()))) SSL_CTX_set_min_proto_version (g_ctx, TLS1_2_VERSION), SSL_CTX_set_default_verify_paths (g_ctx);
}
static void pause (int sock, short what) { struct pollfd p = { sock, what, 0 }; poll (&p, 1, 40); }

void Http::shut ()
{
	if (ssl) SSL_shutdown (ssl), SSL_free (ssl), ssl = nullptr;
	if (sock >= 0) close (sock);
	sock = -1, peer.clear ();
}

bool Http::dial (bool tls, const std::string &host, int port)
{
	static pthread_once_t once = PTHREAD_ONCE_INIT;
	pthread_once (&once, tlsInit);
	shut ();
	struct addrinfo h, *res = nullptr;
	memset (&h, 0, sizeof h);
	h.ai_family = AF_INET, h.ai_socktype = SOCK_STREAM;
	if (getaddrinfo (host.c_str (), std::to_string (port).c_str (), &h, &res) || !res) { err = "hôte inconnu : " + host; return false; }
	sock = socket (res->ai_family, res->ai_socktype, res->ai_protocol);
	bool ok = sock >= 0 && connect (sock, res->ai_addr, res->ai_addrlen) == 0;
	freeaddrinfo (res);
	if (!ok) { shut (); err = "pas de connexion à " + host; return false; }
	fcntl (sock, F_SETFL, fcntl (sock, F_GETFL, 0) | O_NONBLOCK);
	if (!tls) return true;
	if (!g_ctx || !(ssl = SSL_new (g_ctx))) { shut (); err = "TLS indisponible"; return false; }
	SSL_set_fd (ssl, sock);
	struct in_addr ip;
	if (inet_pton (AF_INET, host.c_str (), &ip) != 1) SSL_set_tlsext_host_name (ssl, host.c_str ()), SSL_set1_host (ssl, host.c_str ());
	else X509_VERIFY_PARAM_set1_ip_asc (SSL_get0_param (ssl), host.c_str ());
	SSL_set_verify (ssl, SSL_VERIFY_PEER, nullptr);
	for (unsigned t0 = nowMs ();;) {
		if (stopped ()) { shut (); err = "abandon"; return false; }
		ERR_clear_error ();
		int r = SSL_connect (ssl);
		if (r == 1) return true;
		int e = SSL_get_error (ssl, r);
		if (e == SSL_ERROR_WANT_READ) pause (sock, POLLIN);
		else if (e == SSL_ERROR_WANT_WRITE) pause (sock, POLLOUT);
		else { long v = SSL_get_verify_result (ssl); err = v != X509_V_OK ? std::string ("certificat refusé (") + X509_verify_cert_error_string (v) + ")" : "connexion sûre impossible avec " + host; shut (); return false; }
		if ((int) (nowMs () - t0) > timeoutMs) { shut (); err = host + " ne répond pas"; return false; }
	}
}

bool Http::put (const char *p, size_t n)
{
	for (unsigned t0 = nowMs (); n;) {
		if (stopped ()) return false;
		int r;
		if (ssl) {
			ERR_clear_error ();
			if ((r = SSL_write (ssl, p, (int) std::min (n, (size_t) 65536))) <= 0) {
				int e = SSL_get_error (ssl, r);
				if (e != SSL_ERROR_WANT_READ && e != SSL_ERROR_WANT_WRITE) return false;
				pause (sock, e == SSL_ERROR_WANT_READ ? POLLIN : POLLOUT);
			}
		} else if ((r = (int) send (sock, p, n, 0)) < 0) {
			if (errno != EAGAIN && errno != EWOULDBLOCK) return false;
			pause (sock, POLLOUT);
		}
		if (r > 0) p += r, n -= (size_t) r, t0 = nowMs ();
		else if ((int) (nowMs () - t0) > timeoutMs) return false;
	}
	return true;
}

int Http::get (char *b, int cap)
{
	short want = POLLIN;
	if (ssl) {
		ERR_clear_error ();
		int r = SSL_read (ssl, b, cap);
		if (r > 0) return r;
		int e = SSL_get_error (ssl, r);
		if (e == SSL_ERROR_WANT_WRITE) want = POLLOUT;
		else if (e != SSL_ERROR_WANT_READ) return -1;
	} else {
		int r = (int) recv (sock, b, (size_t) cap, MSG_DONTWAIT);
		if (r > 0) return r;
		if (r == 0 || (errno != EAGAIN && errno != EWOULDBLOCK)) return -1;
	}
	pause (sock, want);
	return 0;
}

int Http::post (const std::string &url, const std::string &headers, const std::string &type, const std::string &body, const Data &data)
{
	err.clear ();
	bool tls = !url.compare (0, 8, "https://");
	if (!tls && url.compare (0, 7, "http://")) { err = "adresse invalide"; return 0; }
	size_t p = tls ? 8 : 7, sl = url.find ('/', p);
	std::string hp = url.substr (p, sl == std::string::npos ? sl : sl - p), path = sl == std::string::npos ? "/" : url.substr (sl), host = hp;
	int port = tls ? 443 : 80;
	size_t co = hp.rfind (':');
	if (co != std::string::npos) port = atoi (hp.c_str () + co + 1), host = hp.substr (0, co);
	std::string req = "POST " + path + " HTTP/1.1\r\nHost: " + hp + "\r\nUser-Agent: Grimoire/1.0\r\nContent-Type: " + type + "\r\nContent-Length: " + std::to_string (body.size ()) + "\r\n" + headers + "\r\n";
	int code = 0;
	for (int go = 0; go < 2; go++) {
		bool reused = sock >= 0 && peer == url.substr (0, p) + hp;
		if (!reused) { if (!dial (tls, host, port)) break; peer = url.substr (0, p) + hp; }
		std::string head, size, bad;
		bool inBody = false, chunked = false, keep = true, any = false, done = false, stop = false;
		long len = -1, left = -1; int skip = 0;
		auto give = [&] (const char *q, size_t n) { if (!n) return; if (code / 100 == 2) { if (data && !data (q, n)) stop = true; } else if (bad.size () < 4000) bad.append (q, n); };
		if (put (req.data (), req.size ()) && put (body.data (), body.size ())) for (unsigned t0 = nowMs (); !done && !stop;) {
			char b[8192];
			if (stopped ()) { err = "abandon"; break; }
			int n = get (b, sizeof b);
			if (n < 0) { done = inBody && !chunked && len < 0; if (!done && any) err = "réponse coupée"; keep = false; break; }
			if (!n) { if ((int) (nowMs () - t0) > timeoutMs) { err = host + " ne répond pas"; any = true; break; } continue; }
			t0 = nowMs (), any = true;
			int i = 0;
			while (i < n && !inBody) {	// les en-têtes
				head += b[i++];
				if (head.size () > 65536) { stop = true; break; }
				if (head.size () < 4 || head.compare (head.size () - 4, 4, "\r\n\r\n")) continue;
				for (auto &c : head) c = (char) tolower ((unsigned char) c);
				code = atoi (head.c_str () + std::min (head.size (), head.find (' ')));
				if (code == 100) { head.clear (); continue; }
				inBody = true, chunked = head.find ("transfer-encoding: chunked") != std::string::npos, keep = head.find ("connection: close") == std::string::npos;
				size_t cl = head.find ("content-length:");
				if (cl != std::string::npos && !chunked) len = atol (head.c_str () + cl + 15);
				done = !chunked && len == 0;
			}
			if (!chunked) { if (inBody && i < n) { size_t k = (size_t) (n - i); if (len >= 0) k = std::min (k, (size_t) len), len -= (long) k; give (b + i, k); done = len == 0; } continue; }
			while (i < n && !done) {
				if (skip) { skip--, i++; continue; }
				if (left < 0) { char c = b[i++]; if (c == '\n') { left = strtol (size.c_str (), nullptr, 16), size.clear (); if (left <= 0) done = true; } else if (c != '\r') size += c; continue; }
				size_t k = std::min ((size_t) (n - i), (size_t) left);
				give (b + i, k), i += (int) k, left -= (long) k;
				if (!left) left = -1, skip = 2;
			}
		}
		// (une réponse en morceaux finit par une ligne vide, déjà là ou presque : la connexion ne resservirait que si on la lit)
		if (done && chunked && keep) { char c[2]; int k = 0; for (unsigned t0 = nowMs (); k < 2 && nowMs () - t0 < 300;) { int r = get (c, 2 - k); if (r < 0) { keep = false; break; } k += r; } keep = keep && k == 2; }
		if (!done || !keep) shut ();
		if (!any && err.empty ()) { if (reused) continue; err = "le service a fermé la connexion"; break; }	// (une connexion trop vieille : une neuve)
		if (code && code / 100 != 2) err = bad;
		break;
	}
	std::fill (req.begin (), req.end (), 0);
	return err.empty () || code / 100 != 2 ? code : 0;
}

}
