//
// core.cpp -- Korin EDK : la boucle du moteur, les serveurs, les fichiers, les recherches et les fonctions publiques (voir
// core.h et impl.h). Le protocole entre clients est dans peers.cpp, l'état du dehors dans api.cpp, les fichiers dans files.cpp.
//
#include "impl.h"
#include <arpa/inet.h>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdarg>
#include <dirent.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <random>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

namespace edk {

const char *(*translate) (const char *) = 0;

std::string fmt (const char *f, ...)
{
	char b[1200];
	va_list a;
	va_start (a, f);
	vsnprintf (b, sizeof b, f, a);
	va_end (a);
	return b;
}
u64 nowMs ()
{
	using namespace std::chrono;
	return (u64) duration_cast<milliseconds> (steady_clock::now ().time_since_epoch ()).count () + 1;
}
u64 epoch () { return (u64) time (0); }
u32 rnd ()
{
	static std::mt19937 g (std::random_device {} () ^ (u32) nowMs ());
	static std::mutex m;
	std::lock_guard<std::mutex> l (m);
	return g ();
}

void trace (const char *f, ...)			// KORINEDK_TRACE=1 : ce qui passe, sur stderr (essais sur un PC)
{
	static const char *on = getenv ("KORINEDK_TRACE");
	if (!on) return;
	char b[1200];
	va_list a;
	va_start (a, f);
	vsnprintf (b, sizeof b, f, a);
	va_end (a);
	fprintf (stderr, "%llu %s\n", (unsigned long long) (nowMs () % 1000000), b);
}

static sockaddr_in addrOf (u32 ip, u16 port)
{
	sockaddr_in a;
	memset (&a, 0, sizeof a);
	a.sin_family = AF_INET;
	a.sin_port = htons (port);
	a.sin_addr.s_addr = ip;
	return a;
}
static void nonBlocking (int fd) { fcntl (fd, F_SETFL, fcntl (fd, F_GETFL, 0) | O_NONBLOCK); }

// ---- le fil des fichiers --------------------------------------------------------------------------------------------------

void Engine::Impl::io (std::function<void ()> f, u64 bytes)
{
	ioBytes += bytes;
	{
		std::lock_guard<std::mutex> l (ioMu);
		if (bytes) ioQueue.push_back ([this, f, bytes] { f (); ioBytes -= bytes; });
		else ioQueue.push_back (std::move (f));
	}
	ioCv.notify_one ();
}

void Engine::Impl::ioLoop ()
{
	for (;;)
	{
		std::function<void ()> f;
		{
			std::unique_lock<std::mutex> l (ioMu);
			ioCv.wait (l, [this] { return quit || !ioQueue.empty (); });
			if (ioQueue.empty ()) break;		// (à l'arrêt, ce qui attend est d'abord écrit)
			f = std::move (ioQueue.front ());
			ioQueue.pop_front ();
		}
		f ();
	}
	for (auto &e : ioFiles) ::close (e.second.first);
	ioFiles.clear ();
}

int Engine::Impl::ioOpen (const std::string &path, bool create)
{
	static u64 turn;
	auto it = ioFiles.find (path);
	if (it != ioFiles.end ()) { it->second.second = ++turn; return it->second.first; }
	if (ioFiles.size () >= 8)
	{
		auto old = ioFiles.begin ();
		for (auto i = ioFiles.begin (); i != ioFiles.end (); ++i) if (i->second.second < old->second.second) old = i;
		::close (old->second.first);
		ioFiles.erase (old);
	}
	int fd = ::open (path.c_str (), O_RDWR | (create ? O_CREAT : 0), 0666);
	if (fd < 0 && !create) fd = ::open (path.c_str (), O_RDONLY);
	if (fd >= 0) ioFiles[path] = { fd, ++turn };
	return fd;
}

void Engine::Impl::ioClose (const std::string &path)
{
	auto it = ioFiles.find (path);
	if (it == ioFiles.end ()) return;
	::close (it->second.first);
	ioFiles.erase (it);
}

bool Engine::Impl::ioWrite (const std::string &path, u64 at, const u8 *p, size_t n)
{
	int fd = ioOpen (path, true);
	if (fd < 0 || lseek (fd, (off_t) at, SEEK_SET) < 0) return false;
	while (n)
	{
		ssize_t k = ::write (fd, p, n);
		if (k <= 0) return false;
		p += k;
		n -= (size_t) k;
	}
	return true;
}

bool Engine::Impl::ioRead (const std::string &path, u64 at, u8 *p, size_t n)
{
	int fd = ioOpen (path, false);
	if (fd < 0 || lseek (fd, (off_t) at, SEEK_SET) < 0) return false;
	while (n)
	{
		ssize_t k = ::read (fd, p, n);
		if (k <= 0) return false;
		p += k;
		n -= (size_t) k;
	}
	return true;
}

// ---- les fils de connexion : connect () attend, le moteur non ---------------------------------------------------------------

void Engine::Impl::dialLoop ()
{
	for (;;)
	{
		Dial d;
		{
			std::unique_lock<std::mutex> l (connMu);
			connCv.wait (l, [this] { return quit || !dials.empty (); });
			if (quit) return;
			d = dials.front ();
			dials.pop_front ();
		}
		int fd = ::socket (AF_INET, SOCK_STREAM, 0);
		if (fd >= 0)
		{
			timeval tv = { 12, 0 };
			setsockopt (fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
			sockaddr_in a = addrOf (d.ip, d.port);
			if (::connect (fd, (sockaddr *) &a, sizeof a) != 0) { ::close (fd); fd = -1; }
			else nonBlocking (fd);
		}
		post ([this, d, fd] {
			dialing--;
			if (d.peer) { dialed (d.peer, fd, d.ip, d.port); return; }
			if (srvState != 1 || srvIp != d.ip || srvPort != d.port || srv)
			{				// (on a changé d'avis entre-temps)
				if (fd >= 0) ::close (fd);
				return;
			}
			Server *s = findServer (d.ip, d.port);
			if (fd < 0 || !s) { serverGone (T ("ne répond pas")); return; }
			srv = newConn (fd, d.ip, d.port, false);
			srv->server = true;
			srvState = 2;
			Buf b;
			b.hash (user);
			b.w32 (0);
			b.w16 ((u32) prefs.tcpPort);
			b.w32 (4);
			tagStr (b, 0x01, prefs.nick);
			tagU32 (b, 0x11, 60);
			tagU32 (b, 0x20, 0x01 | 0x04 | 0x08 | 0x10 | 0x100);
			tagU32 (b, 0xFB, 0x40 << 17 | 1 << 10);
			sendPacket (srv, P_ED2K, S_LOGIN, b);
		});
	}
}

void Engine::Impl::task (std::function<void (std::shared_ptr<Impl>)> f)
{
	auto self = shared_from_this ();
	std::thread ([self, f] { f (self); }).detach ();
}

// ---- les connexions ---------------------------------------------------------------------------------------------------------

Conn *Engine::Impl::newConn (int fd, u32 ip, u16 port, bool incoming)
{
	auto c = std::make_unique<Conn> ();
	c->fd = fd;
	c->ip = ip;
	c->port = port;
	c->incoming = incoming;
	c->crypt = incoming ? Conn::UNKNOWN : Conn::CLEAR;
	c->born = c->last = now;
	trace ("connexion %d %s:%u%s", fd, ipText (ip).c_str (), port, incoming ? " entrante" : "");
	conns.push_back (std::move (c));
	return conns.back ().get ();
}

void Engine::Impl::kill (Conn *c, const char *why)
{
	if (!c || c->dead) return;
	c->dead = true;
	trace ("fin %d %s:%u %s%s crypt %d pair %d %s", c->fd, ipText (c->ip).c_str (), c->port, c->server ? "serveur" : "client", c->incoming ? " entrant" : "", (int) c->crypt, c->peer ? (int) c->peer->id : 0, why);
	if (c == srv) { srv = 0; serverGone (*why ? why : T ("connexion coupée")); }
	if (Peer *p = c->peer) { c->peer = 0; if (p->conn == c) { p->conn = 0; peerGone (*p, why); } }
}

void Engine::Impl::put (Conn *c, const u8 *p, size_t n)
{
	if (c->dead) return;
	if (c->crypt == Conn::OUT_NEG) { c->wait.insert (c->wait.end (), p, p + n); return; }
	size_t at = c->out.size ();
	c->out.insert (c->out.end (), p, p + n);
	if (c->crypt == Conn::ON) c->tx.crypt (&c->out[at], n);
}

void Engine::Impl::sendPacket (Conn *c, u8 proto, u8 op, const Buf &b, bool pack)
{
	if (!c || c->dead) return;
	std::vector<u8> z;
	if (pack && b.size () > 60) z = deflateAll (b.d.data (), b.size ());
	bool packed = !z.empty () && z.size () < b.size ();
	const std::vector<u8> &d = packed ? z : b.d;
	if (op != C_SENDINGPART || c->server) trace ("-> %d %02x/%02x %zu", c->fd, proto, op, b.size ());
	Buf h;
	h.w8 (packed ? (u8) P_PACKED : proto);
	h.w32 ((u32) d.size () + 1);
	h.w8 (op);
	h.bytes (d.data (), d.size ());
	put (c, h.d.data (), h.size ());
	st.overUp += h.size ();
}

void Engine::Impl::startCrypt (Conn *c, const Hash &h)
{
	Buf k;
	k.hash (h);
	k.w8 (34);
	u32 r = rnd ();
	k.w32 (r);
	c->tx.key (md5Of (k.d.data (), k.size ()));
	k.d[16] = 203;
	c->rx.key (md5Of (k.d.data (), k.size ()));
	Buf b;
	u8 mark;
	do mark = (u8) rnd (); while (mark == P_ED2K || mark == P_PACKED || mark == P_EMULE);
	b.w8 (mark);
	b.w32 (r);
	b.w32 (0x835E6FC4);
	b.w8 (0);
	b.w8 (0);
	u8 pad = (u8) (rnd () % 16);
	b.w8 (pad);
	for (int i = 0; i < pad; i++) b.w8 (rnd ());
	c->tx.crypt (&b.d[5], b.size () - 5);
	c->out.insert (c->out.end (), b.d.begin (), b.d.end ());
	c->crypt = Conn::OUT_NEG;
}

void Engine::Impl::feed (Conn *c, u8 *p, size_t n)
{
	if (c->crypt == Conn::CLEAR) { c->in.insert (c->in.end (), p, p + n); return; }
	if (c->crypt == Conn::ON) { c->rx.crypt (p, n); c->in.insert (c->in.end (), p, p + n); return; }
	if (c->crypt == Conn::UNKNOWN)
	{
		if (p[0] == P_ED2K || p[0] == P_PACKED || p[0] == P_EMULE) { c->crypt = Conn::CLEAR; c->in.insert (c->in.end (), p, p + n); return; }
		c->crypt = Conn::IN_KEY;
	}
	size_t at = c->neg.size ();
	c->neg.insert (c->neg.end (), p, p + n);
	if (c->crypt == Conn::IN_KEY)
	{
		if (c->neg.size () < 5) return;
		Buf k;
		k.hash (user);
		k.w8 (34);
		k.bytes (&c->neg[1], 4);
		c->rx.key (md5Of (k.d.data (), k.size ()));
		k.d[16] = 203;
		c->tx.key (md5Of (k.d.data (), k.size ()));
		c->neg.erase (c->neg.begin (), c->neg.begin () + 5);
		c->crypt = Conn::IN_NEG;
		at = 0;
	}
	if (at < c->neg.size ()) c->rx.crypt (&c->neg[at], c->neg.size () - at);
	bool inc = c->crypt == Conn::IN_NEG;
	size_t head = inc ? 7 : 6;			// magie, (méthodes acceptées,) méthode, bourrage
	if (c->neg.size () < head) return;
	Buf b (c->neg.data (), head);
	if (b.r32 () != 0x835E6FC4) { kill (c, "obfuscation"); return; }
	size_t total = head + c->neg[head - 1];
	if (c->neg.size () < total) return;
	c->in.insert (c->in.end (), c->neg.begin () + (long) total, c->neg.end ());
	c->neg.clear ();
	c->crypt = Conn::ON;
	if (inc)
	{
		Buf o;
		o.w32 (0x835E6FC4);
		o.w8 (0);
		u8 pad = (u8) (rnd () % 16);
		o.w8 (pad);
		for (int i = 0; i < pad; i++) o.w8 (rnd ());
		put (c, o.d.data (), o.size ());
	}
	else
	{
		std::vector<u8> w;
		w.swap (c->wait);
		if (!w.empty ()) put (c, w.data (), w.size ());
	}
}

void Engine::Impl::readConn (Conn *c)
{
	static std::vector<u8> b (65536);
	for (int turn = 0; turn < 4 && !c->dead; turn++)
	{
		ssize_t n = ::recv (c->fd, b.data (), b.size (), MSG_DONTWAIT);
		if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) return;
		if (n <= 0) { kill (c); return; }
		c->last = now;
		feed (c, b.data (), (size_t) n);
		if (!c->dead) parse (c);
		if ((size_t) n < b.size ()) return;
	}
}

void Engine::Impl::parse (Conn *c)
{
	while (!c->dead && c->in.size () - c->inAt >= 6)
	{
		const u8 *h = &c->in[c->inAt];
		u8 proto = h[0], op = h[5];
		u32 len = (u32) h[1] | (u32) h[2] << 8 | (u32) h[3] << 16 | (u32) h[4] << 24;
		if ((proto != P_ED2K && proto != P_PACKED && proto != P_EMULE) || !len || len > (4u << 20))
		{
			trace ("hors protocole : %02x %u %02x, %zu en attente", proto, len, op, c->in.size () - c->inAt);
			kill (c, c->crypt == Conn::ON ? "chiffre" : "protocole");
			return;
		}
		if (c->in.size () - c->inAt < (size_t) len + 5) break;
		Buf b (h + 6, len - 1);
		c->inAt += (size_t) len + 5;
		if (proto == P_PACKED)
		{
			std::vector<u8> z;
			if (!inflateAll (b.d.data (), b.size (), z, 8u << 20)) continue;
			b.d.swap (z);
			proto = c->server ? P_ED2K : P_EMULE;
		}
		if (op != C_SENDINGPART) trace ("<- %d %02x/%02x %zu", c->fd, proto, op, b.size ());
		if (c->server) serverPacket (c, proto, op, b);
		else peerPacket (c, proto, op, b);
	}
	if (c->inAt == c->in.size ()) { c->in.clear (); c->inAt = 0; }
	else if (c->inAt > 262144) { c->in.erase (c->in.begin (), c->in.begin () + (long) c->inAt); c->inAt = 0; }
}

void Engine::Impl::flushConn (Conn *c)
{						// (au plus 16 Kio par tour : sous Korin, un envoi plus gros que la place attendrait)
	size_t n = std::min<size_t> (c->pending (), 16384);
	if (!n) return;
	ssize_t k = ::send (c->fd, &c->out[c->outAt], n, MSG_DONTWAIT | MSG_NOSIGNAL);
	if (k < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) return;
	if (k <= 0) { kill (c); return; }
	c->outAt += (size_t) k;
	if (c->outAt == c->out.size ()) { c->out.clear (); c->outAt = 0; }
	else if (c->outAt > 65536) { c->out.erase (c->out.begin (), c->out.begin () + (long) c->outAt); c->outAt = 0; }
}

void Engine::Impl::acceptAll ()
{
	sockaddr_in a;
	socklen_t l = sizeof a;
	int fd = ::accept (listenFd, (sockaddr *) &a, &l);
	if (fd < 0) return;
	u32 ip = a.sin_addr.s_addr;
	if ((int) conns.size () >= prefs.maxConns + 8 || blocked (ip)) { ::close (fd); return; }
	nonBlocking (fd);
	newConn (fd, ip, ntohs (a.sin_port), true);
}

void Engine::Impl::sendUdp (u32 ip, u16 port, const u8 *p, size_t n)
{
	if (udpFd < 0 || !ip || !port) return;
	sockaddr_in a = addrOf (ip, port);
	::sendto (udpFd, p, n, MSG_DONTWAIT | MSG_NOSIGNAL, (sockaddr *) &a, sizeof a);
	st.overUp += n;
}
void Engine::Impl::sendUdp (u32 ip, u16 port, u8 proto, u8 op, const Buf &b)
{
	std::vector<u8> d { proto, op };
	d.insert (d.end (), b.d.begin (), b.d.end ());
	sendUdp (ip, port, d.data (), d.size ());
}

void Engine::Impl::udpAll ()
{
	static std::vector<u8> d (65536);
	for (int i = 0; i < 40; i++)
	{
		sockaddr_in a;
		socklen_t l = sizeof a;
		ssize_t n = ::recvfrom (udpFd, d.data (), d.size (), MSG_DONTWAIT, (sockaddr *) &a, &l);
		if (n <= 0) return;
		u32 ip = a.sin_addr.s_addr;
		u16 port = ntohs (a.sin_port);
		st.overDown += (u64) n;
		if (n < 2) continue;
		if (d[0] == P_ED2K && port > 4 && findServer (ip, (u16) (port - 4)))
		{
			Buf b (&d[2], (size_t) n - 2);
			serverUdp (ip, (u16) (port - 4), d[1], b);
			continue;
		}
		if (blocked (ip)) continue;
		if (d[0] == P_EMULE) { Buf b (&d[2], (size_t) n - 2); peerUdp (ip, port, d[1], b); continue; }
		if (d[0] == P_KAD || d[0] == P_KADZ) { kad.packet (ip, port, d.data (), (size_t) n); continue; }
		if (n > 8)
		{				// obfusqué : par un client (clé : notre empreinte, son adresse), sinon par un nœud Kad
			Buf k;
			k.hash (user);
			k.w32 (ip);
			k.w8 (91);
			k.bytes (&d[1], 2);
			Rc4 c;
			c.key (md5Of (k.d.data (), k.size ()), true);
			std::vector<u8> w (d.begin () + 3, d.begin () + n);
			c.crypt (w.data (), w.size ());
			Buf b (w.data (), w.size ());
			if (b.r32 () == 0x395F2EC1)
			{
				b.raw (b.r8 ());
				if (b.r8 () == P_EMULE && !b.bad) { u8 op = b.r8 (); Buf q (w.data () + b.pos, w.size () - b.pos); peerUdp (ip, port, op, q); }
				continue;
			}
			kad.packet (ip, port, d.data (), (size_t) n);
		}
	}
}

// ---- les ports ----------------------------------------------------------------------------------------------------------------

void Engine::Impl::openPorts ()
{
	if (boundTcp == prefs.tcpPort && boundUdp == prefs.udpPort) return;
	bool first = !boundTcp;
	if (listenFd >= 0) ::close (listenFd);
	if (udpFd >= 0) ::close (udpFd);
	boundTcp = prefs.tcpPort;
	boundUdp = prefs.udpPort;
	int one = 1;
	listenFd = ::socket (AF_INET, SOCK_STREAM, 0);
	setsockopt (listenFd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
	sockaddr_in a = addrOf (INADDR_ANY, (u16) boundTcp);
	if (listenFd >= 0 && (::bind (listenFd, (sockaddr *) &a, sizeof a) != 0 || ::listen (listenFd, 16) != 0)) { ::close (listenFd); listenFd = -1; }
	if (listenFd >= 0) nonBlocking (listenFd);
	else log (fmt (T ("Le port TCP %d est déjà pris : les autres clients ne pourront pas nous joindre."), boundTcp));
	udpFd = ::socket (AF_INET, SOCK_DGRAM, 0);
	a.sin_port = htons ((u16) boundUdp);
	if (udpFd >= 0 && ::bind (udpFd, (sockaddr *) &a, sizeof a) != 0) { ::close (udpFd); udpFd = -1; }
	if (udpFd >= 0) nonBlocking (udpFd);
	else log (fmt (T ("Le port UDP %d est déjà pris : pas de Kad."), boundUdp));
	kad.tcpPort = (u16) boundTcp;
	kad.udpPort = (u16) boundUdp;
	log (fmt (T ("À l'écoute : TCP %d, UDP %d."), boundTcp, boundUdp));
	if (!first && kad.running) { kad.stop (); kad.start (); }
	doMap ();
}

void Engine::Impl::doMap ()
{
	mapState = "";
	if (!prefs.upnp) return;
	int tcp = boundTcp, udp = boundUdp;
	mapState = T ("en cours");
	auto net = owner->localNet;
	task ([tcp, udp, net] (std::shared_ptr<Impl> s) {
		u32 ip = 0, gw = 0, pub = 0;
		std::string r;
		if (net && net (ip, gw) && gw) r = mapPorts (ip, gw, (u16) tcp, (u16) udp, pub, s->quit);
		if (s->quit) return;
		std::lock_guard<std::mutex> l (s->mu);
		s->localIp = ip;
		s->gateway = gw;
		if (pub && isGoodIp (pub, false)) s->publicIp = pub;
		s->mapState = r.empty () ? T ("échec") : r;
		s->log (r.empty () ? std::string (T ("La box n'a pas ouvert les ports d'elle-même (UPnP, NAT-PMP). S'ils sont fermés, on aura un Low ID."))
			: fmt (T ("Ports ouverts sur la box (%s)."), r.c_str ()));
	});
}

// ---- la boucle ------------------------------------------------------------------------------------------------------------------

void Engine::Impl::loop ()
{
	std::vector<pollfd> pf;
	std::vector<Conn *> who;
	now = lastSecond = lastRate = lastSample = lastSave = nowMs ();
	while (!quit)
	{
		for (int i = 0; i < 20 && waiters; i++) std::this_thread::sleep_for (std::chrono::milliseconds (1));
		pf.clear ();
		who.clear ();
		bool busy = false;
		{
			std::lock_guard<std::mutex> l (mu);
			now = nowMs ();
			openPorts ();
			std::deque<std::function<void ()>> q;
			{
				std::lock_guard<std::mutex> pl (postMu);
				q.swap (posted);
			}
			for (auto &f : q) f ();
			double dt = (double) (now - lastRate) / 1000;
			if (dt > 0)
			{
				lastRate = now;
				double d = prefs.maxDown * 1024., u = prefs.maxUp * 1024.;
				downTok = std::min (downTok + d * dt, d * .5 + 20000);
				upTok = std::min (upTok + u * dt, u * .5 + 10240);
			}
			pumpUploads ();
			kad.tick (now);
			if (now - lastSecond >= 1000) { second (); lastSecond = now; }
			for (auto i = conns.begin (); i != conns.end ();)
				if ((*i)->dead) { ::close ((*i)->fd); i = conns.erase (i); } else ++i;
			bool full = ioBytes > (32u << 20) || (prefs.maxDown && downTok <= 0);
			for (auto &c : conns)
			{
				short ev = 0;
				if (!(full && c->peer && c->peer->ds == DS_LOADING)) ev |= POLLIN;
				if (c->pending ()) ev |= POLLOUT;
				if (c->peer && (c->peer->ds == DS_LOADING || c->peer->us == US_ACTIVE)) busy = true;
				if (!ev) continue;
				pf.push_back ({ c->fd, ev, 0 });
				who.push_back (c.get ());
			}
			if (listenFd >= 0) { pf.push_back ({ listenFd, POLLIN, 0 }); who.push_back (0); }
			if (udpFd >= 0) { pf.push_back ({ udpFd, POLLIN, 0 }); who.push_back (0); }
		}
		int r = ::poll (pf.data (), (nfds_t) pf.size (), busy ? 10 : 40);
		if (r <= 0) { if (r < 0) std::this_thread::sleep_for (std::chrono::milliseconds (20)); continue; }
		std::lock_guard<std::mutex> l (mu);
		now = nowMs ();
		for (size_t i = 0; i < pf.size (); i++)
		{
			if (!pf[i].revents) continue;
			Conn *c = who[i];
			if (!c)
			{
				if (pf[i].fd == listenFd) acceptAll ();
				else if (pf[i].fd == udpFd) udpAll ();
				continue;
			}
			if (!c->dead && (pf[i].revents & POLLOUT)) flushConn (c);
			if (!c->dead && (pf[i].revents & (POLLIN | POLLHUP | POLLERR))) readConn (c);
		}
	}
	std::lock_guard<std::mutex> l (mu);
	for (auto &c : conns) ::close (c->fd);
	conns.clear ();
	srv = 0;
	if (listenFd >= 0) ::close (listenFd);
	if (udpFd >= 0) ::close (udpFd);
	listenFd = udpFd = -1;
}

void Engine::Impl::second ()
{
	double dt = (double) std::max<u64> (now - lastSecond, 1) / 1000;
	downRate.tick (dt);
	upRate.tick (dt);
	for (auto &f : files) f->down.tick (dt);
	for (auto &p : peers) { p.second->down.tick (dt); p.second->up.tick (dt); }
	st.now.seconds++;
	st.all.seconds++;
	for (Totals *t : { &st.now, &st.all })
	{
		t->peakDown = std::max (t->peakDown, downRate.v);
		t->peakUp = std::max (t->peakUp, upRate.v);
	}
	int active = 0;
	for (auto &p : peers) active += p.second->ds == DS_LOADING;
	st.peakConns = std::max (st.peakConns, (int) conns.size ());
	if (now - lastSample >= 3000)
	{
		lastSample = now;
		samples.push_back ({ (float) downRate.v, (float) upRate.v, (float) conns.size (), (float) active });
		if (samples.size () > 1200) samples.pop_front ();
	}
	for (auto &c : conns)
	{
		if (c->dead || c->server) continue;
		bool useful = c->peer && (c->peer->ds == DS_LOADING || c->peer->us == US_ACTIVE);
		if (now - c->last > (useful ? 100000u : 40000u) || (!c->peer && now - c->born > 20000)) kill (c.get (), "inactif");
	}
	serverSecond ();
	kadSecond ();
	fileSecond ();
	peersSecond ();
	uploadSecond ();
	searchSecond ();
	if (now - lastSave > 60000) { lastSave = now; saveAll (); }
}

void Engine::Impl::say (int which, const std::string &s)
{
	time_t t = time (0);
	tm g;
	localtime_r (&t, &g);
	logs[which] += fmt ("%02d:%02d:%02d  ", g.tm_hour, g.tm_min, g.tm_sec) + s + "\n";
	if (logs[which].size () > 60000) logs[which].erase (0, logs[which].find ('\n', 15000) + 1);
	logVersion[which]++;
	trace ("%s : %s", which ? "serveur" : "journal", s.c_str ());
}

bool Engine::Impl::blocked (u32 ip)
{
	if (!prefs.ipFilter || ranges.empty () || isLan (ip)) return false;
	u32 h = bswap (ip);
	auto i = std::upper_bound (ranges.begin (), ranges.end (), h, [] (u32 v, const IpRange &r) { return v < r.a; });
	if (i == ranges.begin () || (--i)->b < h) return false;
	filtered++;
	return true;
}

// ---- les serveurs ---------------------------------------------------------------------------------------------------------------------

Server *Engine::Impl::findServer (u32 ip, u16 port)
{
	for (auto &s : servers) if (s.ip == ip && s.port == port) return &s;
	return 0;
}

Server *Engine::Impl::addServer (const Server &s, bool announce)
{
	if (!s.port || (s.host.empty () && !isGoodIp (s.ip, true))) return 0;
	for (auto &o : servers) if (o.port == s.port && (s.ip ? o.ip == s.ip : o.host == s.host))
	{
		if (!s.name.empty () && o.name.empty ()) { o.name = s.name; serversDirty = true; }
		return 0;
	}
	if (servers.size () >= 2000) return 0;
	servers.push_back (s);
	serversDirty = true;
	if (announce) log (fmt (T ("Serveur ajouté : %s (%s:%u)"), s.title ().c_str (), s.host.empty () ? ipText (s.ip).c_str () : s.host.c_str (), s.port));
	return &servers.back ();
}

void Engine::Impl::dialServer (Server &s)
{
	if (srv) { Conn *c = srv; srv = 0; kill (c); }
	if (!s.ip && !s.host.empty ())
	{					// (un nom : d'abord son adresse)
		std::string h = s.host;
		u16 port = s.port;
		srvState = 1;
		srvIp = 0;
		srvPort = port;
		srvSince = now;
		task ([h, port] (std::shared_ptr<Impl> x) {
			addrinfo hint {}, *r = 0;
			hint.ai_family = AF_INET;
			hint.ai_socktype = SOCK_STREAM;
			u32 ip = 0;
			if (getaddrinfo (h.c_str (), 0, &hint, &r) == 0 && r) ip = ((sockaddr_in *) r->ai_addr)->sin_addr.s_addr;
			if (r) freeaddrinfo (r);
			x->post ([p = x.get (), h, port, ip] {
				for (auto &s : p->servers) if (s.host == h && s.port == port)
				{
					s.ip = ip;
					if (ip && p->srvState == 1 && !p->srvIp && p->srvPort == port) { p->dialServer (s); return; }
				}
				if (p->srvState == 1 && !p->srvIp) p->serverGone (T ("nom inconnu"));
			});
		});
		return;
	}
	srvIp = s.ip;
	srvPort = s.port;
	srvState = 1;
	srvSince = now;
	tried.push_back ({ s.ip, s.port });
	log (fmt (T ("Connexion à %s (%s:%u)…"), s.title ().c_str (), ipText (s.ip).c_str (), s.port));
	{
		std::lock_guard<std::mutex> l (connMu);
		dials.push_front ({ 0, s.ip, s.port });
		dialing++;
	}
	connCv.notify_one ();
}

void Engine::Impl::nextServer ()
{
	Server *best = 0;
	for (auto &s : servers)
	{
		if (std::find (tried.begin (), tried.end (), std::make_pair (s.ip, s.port)) != tried.end ()) continue;
		if (!s.ip && s.host.empty ()) continue;
		if (s.ip && blocked (s.ip)) continue;
		if (!best || s.prio > best->prio || (s.prio == best->prio && s.fails < best->fails)) best = &s;
	}
	if (best) { dialServer (*best); return; }
	srvState = 0;
	if (!servers.empty ()) log (T ("Aucun serveur ne répond pour l'instant : nouvel essai dans une minute."));
	else log (T ("La liste des serveurs est vide : importez un server.met."));
	tried.clear ();
	srvRetry = now + 60000;
}

void Engine::Impl::serverGone (const char *why)
{
	Server *s = findServer (srvIp, srvPort);
	bool was = srvState == 3;
	if (srvState && s)
	{
		if (!was && ++s->fails >= (u32) prefs.deadTries && prefs.removeDead && !s->fixed)
		{
			log (fmt (T ("Serveur retiré, il ne répond plus : %s"), s->title ().c_str ()));
			servers.erase (servers.begin () + (s - servers.data ()));
			s = 0;
		}
		else log (fmt (was ? T ("Déconnecté de %s : %s") : T ("%s : %s"), s->title ().c_str (), why));
		serversDirty = true;
	}
	if (srv) { Conn *c = srv; srv = 0; c->dead = true; }
	srvState = 0;
	myId = 0;
	offered.clear ();
	if (localTab) { if (SearchTab *t = findTab (localTab)) if (t->r.type == ST_LOCAL) t->r.running = false; localTab = 0; }
	if (!wanted) return;
	if (was && !prefs.reconnect) { wanted = false; return; }
	if (srvLast && !was) { wanted = false; srvLast = false; return; }
	srvRetry = now + (was ? 5000 : 200);
}

void Engine::Impl::serverPacket (Conn *c, u8, u8 op, Buf &b)
{
	Server *s = findServer (srvIp, srvPort);
	st.overDown += b.size () + 6;
	switch (op)
	{
	case S_IDCHANGE:
	{
		u32 id = b.r32 ();
		u32 flags = b.left () >= 4 ? b.r32 () : 0;
		if (!id) { kill (c, T ("identifiant refusé")); return; }
		if (b.left () >= 8) { b.r32 (); u32 rep = b.r32 (); if (isGoodIp (rep, false)) publicIp = rep; }
		myId = id;
		if (!isLowId (id) && isGoodIp (id, false)) publicIp = id;
		if (s) { s->tcpFlags = flags; s->fails = 0; }
		if (srvState == 3) break;		// (un simple changement d'identifiant)
		srvState = 3;
		srvSince = now;
		srvKeep = now;
		srvLast = false;
		tried.clear ();
		log (fmt (T ("Connecté à %s, %s."), s ? s->title ().c_str () : "", isLowId (id) ? "Low ID" : "High ID"));
		if (isLowId (id)) log (T ("Low ID : les autres ne peuvent pas nous joindre. Ouvrez les ports dans la box (Préférences, Connexion)."));
		offered.clear ();
		offerDirty = true;
		offerAt = now;
		srcQueue.clear ();
		for (auto &f : files) f->nextServer = now;
		nextSrcReq = now + 500;
		sendPacket (c, P_ED2K, S_GETSERVERLIST, Buf ());
		break;
	}
	case S_REJECT:
		say (1, T ("Le serveur a refusé une demande."));
		break;
	case S_MESSAGE:
	{
		std::string t = cleanText (b.rstr ());
		for (size_t i = 0; i < t.size ();)
		{
			size_t e = std::min (t.find ('\n', i), t.size ());
			std::string l = t.substr (i, e - i);
			i = e + 1;
			if (s && lower (l.substr (0, 14)) == "server version") s->version = l.substr (15 < l.size () ? 15 : l.size ());
			if (!l.empty ()) say (1, l);
		}
		break;
	}
	case S_STATUS:
		if (s) { s->users = b.r32 (); s->files = b.r32 (); serversDirty = true; }
		break;
	case S_IDENT:
	{
		b.rhash (); b.r32 (); b.r16 ();
		for (auto &t : readTags (b, b.r32 ())) if (s)
		{
			if (t.id == 1 && !t.s.empty ()) s->name = t.s;
			if (t.id == 0x0B) s->desc = t.s;
		}
		serversDirty = true;
		break;
	}
	case S_SERVERLIST:
		if (prefs.serversFromServer)
		{
			int n = 0;
			for (u32 k = b.r8 (); k && !b.bad; k--)
			{
				Server x;
				x.ip = b.r32 ();
				x.port = b.r16 ();
				if (!b.bad && isGoodIp (x.ip, false)) n += addServer (x) != 0;
			}
			if (n) log (fmt (T ("%d serveurs reçus du serveur."), n));
		}
		break;
	case S_FOUNDSOURCES: foundSources (b, false, SRC_SERVER, srvIp, srvPort); break;
	case S_FOUNDSOURCES_OBFU: foundSources (b, true, SRC_SERVER, srvIp, srvPort); break;
	case S_CALLBACKREQ:
	{					// un client en Low ID nous demande de l'appeler
		u32 ip = b.r32 ();
		u16 port = b.r16 ();
		if (b.bad || !usableIp (ip)) break;
		Peer *p = findPeer (ip, port);
		if (!p) { p = newPeer (); p->ip = p->userId = ip; p->port = port; }
		dial (*p);
		break;
	}
	case S_SEARCHRESULT:
	{
		SearchTab *t = findTab (localTab);
		if (!t) break;
		for (u32 n = b.r32 (); n && !b.bad; n--)
		{
			SearchHit h;
			if (readHit (b, h)) addHit (*t, h, h.name, std::max (1u, h.sources));
		}
		t->r.more = b.left () && b.r8 ();
		t->version++;
		if (t->r.type == ST_LOCAL) { t->r.running = false; t->r.progress = 1; }
		break;
	}
	}
}

void Engine::Impl::foundSources (Buf &b, bool obfu, int origin, u32 sip, u16 sport)
{
	PartFile *f = findFile (b.rhash ());
	for (u32 n = b.r8 (); n && !b.bad; n--)
	{
		u32 id = b.r32 ();
		u16 port = b.r16 ();
		u8 crypt = obfu ? b.r8 () : 0;
		Hash h {};
		bool has = crypt & 0x80;
		if (has) h = b.rhash ();
		if (!b.bad && f) addSource (*f, id, isLowId (id) ? 0 : id, port, sip, sport, has ? &h : 0, origin, crypt);
	}
}

void Engine::Impl::serverUdp (u32 ip, u16 port, u8 op, Buf &b)
{
	Server *s = findServer (ip, port);
	if (!s) return;
	switch (op)
	{
	case G_STATRES:
	{
		u32 ch = b.r32 (), users = b.r32 (), nf = b.r32 ();
		if (b.bad || ch != s->challenge) return;
		s->challenge = 0;
		s->ping = (u32) std::max<u64> (1, now - s->pinged);
		s->fails = 0;
		s->users = users;
		s->files = nf;
		if (b.left () >= 4) s->maxUsers = b.r32 ();
		if (b.left () >= 8) { s->soft = b.r32 (); s->hard = b.r32 (); }
		if (b.left () >= 4) s->udpFlags = b.r32 ();
		if (b.left () >= 4) s->lowIds = b.r32 ();
		serversDirty = true;
		if (now - s->descAsked > 4 * 3600000 || !s->descAsked)
		{
			s->descAsked = now;
			Buf q;
			q.w32 ((rnd () << 16) | 0xF0FF);
			sendUdp (ip, (u16) (port + 4), P_ED2K, G_DESCREQ, q);
		}
		break;
	}
	case G_DESCRES:
		if (b.left () >= 8 && b.d[0] == 0xFF && b.d[1] == 0xF0)
		{
			b.r32 ();
			for (auto &t : readTags (b, b.r32 ())) switch (t.id)
			{
			case 0x01: s->name = t.s; break;
			case 0x0B: s->desc = t.s; break;
			case 0x91: if (t.isStr ()) s->version = t.s; else if (t.n) s->version = fmt ("%u.%02u", (u32) t.n >> 16, (u32) t.n & 65535); break;
			case 0x93: s->auxPorts = t.s; break;
			}
		}
		else
		{
			std::string n = cleanText (b.rstr ()), d = cleanText (b.rstr ());
			if (!b.bad) { s->name = n; s->desc = d; }
		}
		serversDirty = true;
		break;
	case G_SEARCHRES:
	{
		SearchTab *t = findTab (localTab);
		if (!t || t->r.type != ST_GLOBAL) return;
		while (!b.bad && b.left () > 20)
		{
			SearchHit h;
			if (readHit (b, h)) addHit (*t, h, h.name, std::max (1u, h.sources));
			if (b.left () < 3 || b.r8 () != P_ED2K || b.r8 () != G_SEARCHRES) break;
		}
		t->version++;
		break;
	}
	case G_FOUNDSOURCES:
		while (!b.bad && b.left () > 16)
		{
			foundSources (b, false, SRC_GLOBAL, ip, port);
			if (b.left () < 3 || b.r8 () != P_ED2K || b.r8 () != G_FOUNDSOURCES) break;
		}
		break;
	}
}

void Engine::Impl::offerFiles ()
{
	if (!srv || srvState != 3) return;
	Server *s = current ();
	u32 flags = s ? s->tcpFlags : 0;
	Buf b;
	b.w32 (0);
	u32 n = 0;
	auto one = [&] (const Hash &h, const std::string &name, u64 size, bool complete) {
		if (n >= 200 || offered.count (h) || (size > 0xFFFFFFFFull && !(flags & 0x100))) return;
		offered.insert (h);
		n++;
		b.hash (h);
		if (flags & 1) { b.w32 (complete ? 0xFBFBFBFB : 0xFCFCFCFC); b.w16 (complete ? 0xFBFB : 0xFCFC); }
		else { b.w32 (isLowId (myId) ? 0 : myId); b.w16 (isLowId (myId) ? 0 : (u32) prefs.tcpPort); }
		const char *type = publishType (name);
		b.w32 (2 + (size > 0xFFFFFFFFull) + (*type != 0));
		tagStr (b, FT_NAME, name);
		tagU32 (b, FT_SIZE, (u32) size);
		if (size > 0xFFFFFFFFull) tagU32 (b, FT_SIZE_HI, (u32) (size >> 32));
		if (*type) tagStr (b, FT_TYPE, type);
	};
	for (auto &f : files)
	{
		bool any = false;
		for (u8 v : f->m.verified) any |= v != 0;
		if (any && f->running ()) one (f->m.hash, f->m.name, f->m.size, false);
	}
	for (int p = PR_VERYHIGH; p >= PR_VERYLOW; p--)
		for (auto &e : shared) if (e.second.prio () == p) { one (e.first, e.second.k.name, e.second.k.size, true); if (offered.count (e.first)) e.second.ed2k = true; }
	offerDirty = n >= 200;
	b.put32 (0, n);
	if (n || now - srvKeep > 25 * 60000)
	{
		srvKeep = now;
		sendPacket (srv, P_ED2K, S_OFFERFILES, b, flags & 1);
	}
}

void Engine::Impl::pingServer (Server &s)
{
	s.pinged = now;
	s.challenge = 0x55AA0000u | (rnd () & 0xFFFF);
	Buf b;
	b.w32 (s.challenge);
	sendUdp (s.ip, (u16) (s.port + 4), P_ED2K, G_STATREQ, b);
}

void Engine::Impl::askGlobalSources ()
{						// un serveur toutes les 1,5 s, chacun toutes les 25 minutes au plus
	std::vector<PartFile *> want;
	for (auto &f : files) if (f->running () && f->sources < prefs.maxSources) want.push_back (f.get ());
	if (want.empty () || servers.empty ()) return;
	std::sort (want.begin (), want.end (), [] (PartFile *a, PartFile *b) { return a->sources < b->sources; });
	for (size_t k = 0; k < servers.size (); k++)
	{
		Server &s = servers[globalAt++ % servers.size ()];
		if (!s.ip || (s.ip == srvIp && srvState == 3) || (s.srcAsked && now - s.srcAsked < 25 * 60000) || s.fails >= 10 || blocked (s.ip)) continue;
		s.srcAsked = now;
		Buf b;
		int n = 0;
		for (auto f : want)
		{
			if (n >= (s.udpFlags & 0x21 ? 15 : 1)) break;
			if (f->m.size > 0xFFFFFFFFull && !(s.udpFlags & 0x100 && s.udpFlags & 0x20)) continue;
			b.hash (f->m.hash);
			if (s.udpFlags & 0x20) { if (f->m.size > 0xFFFFFFFFull) { b.w32 (0); b.w64 (f->m.size); } else b.w32 ((u32) f->m.size); }
			n++;
		}
		if (n) sendUdp (s.ip, (u16) (s.port + 4), P_ED2K, s.udpFlags & 0x20 ? G_GETSOURCES2 : G_GETSOURCES, b);
		return;
	}
}

void Engine::Impl::serverSecond ()
{
	if (wanted && !srvState && now >= srvRetry) nextServer ();
	if (srvState == 1 && now - srvSince > 25000) serverGone (T ("ne répond pas"));
	if (srvState == 2 && srv && now - srv->born > 25000) kill (srv, T ("pas de réponse"));
	if (srvState == 3)
	{
		if (now >= offerAt && (offerDirty || now - srvKeep > 25 * 60000)) { offerAt = now + 60000; offerFiles (); }
		if (now >= nextSrcReq)
		{				// les sources d'un fichier, au serveur où l'on est (toutes les 20 min par fichier)
			PartFile *f = 0;
			for (auto &x : files) if (x->running () && x->sources < prefs.maxSources && now >= x->nextServer && (!f || x->nextServer < f->nextServer)) f = x.get ();
			if (f && srv)
			{
				Server *s = current ();
				bool big = f->m.size > 0xFFFFFFFFull;
				f->nextServer = now + 20 * 60000;
				nextSrcReq = now + 1500;
				if (!big || (s && s->tcpFlags & 0x100))
				{
					Buf b;
					b.hash (f->m.hash);
					if (big) { b.w32 (0); b.w64 (f->m.size); }
					else b.w32 ((u32) f->m.size);
					sendPacket (srv, P_ED2K, S_GETSOURCES, b);
				}
			}
		}
		if (now >= nextGlobal) { nextGlobal = now + 1500; askGlobalSources (); }
	}
	if (prefs.ed2k && now >= nextPing && !servers.empty () && udpFd >= 0)
	{					// l'état des serveurs : un toutes les 2 s, chacun toutes les 4 h (15 min s'il n'a pas répondu)
		nextPing = now + 2000;
		for (size_t k = 0; k < servers.size (); k++)
		{
			Server &s = servers[pingAt++ % servers.size ()];
			if (!s.ip || blocked (s.ip)) continue;
			if (s.pinged && now - s.pinged < (s.challenge ? 15 * 60000u : 4 * 3600000u)) continue;
			if (s.challenge && s.pinged) s.fails++;
			if (prefs.removeDead && !s.fixed && s.fails >= (u32) prefs.deadTries && !(s.ip == srvIp && srvState))
			{
				log (fmt (T ("Serveur retiré, il ne répond plus : %s"), s.title ().c_str ()));
				servers.erase (servers.begin () + (&s - servers.data ()));
				serversDirty = true;
				break;
			}
			pingServer (s);
			break;
		}
	}
}

// ---- Kad --------------------------------------------------------------------------------------------------------------------------------

void Engine::Impl::setupKad ()
{
	kad.user = user;
	kad.env.send = [this] (u32 ip, u16 port, const std::vector<u8> &d) { sendUdp (ip, port, d.data (), d.size ()); };
	kad.env.filtered = [this] (u32 ip) { return blocked (ip); };
	kad.env.onFile = [this] (int s, const KadFileHit &h) {
		auto it = kadTabs.find (s);
		SearchTab *t = it == kadTabs.end () ? 0 : findTab (it->second);
		if (!t) return;
		const SearchParams &p = t->r.params;	// (un nœud Kad ne filtre pas toujours)
		if ((p.minSize && h.size < p.minSize) || (p.maxSize && h.size > p.maxSize) || h.sources < p.avail) return;
		if (!p.ext.empty () && extensionOf (h.name) != lower (p.ext)) return;
		if (p.kind != K_ANY && kindOf (h.name) != p.kind) return;
		std::string n = lower (h.name);
		SearchHit x;
		x.hash = h.hash; x.name = h.name; x.size = h.size; x.sources = h.sources; x.rating = h.rating; x.type = h.type;
		addHit (*t, x, h.name, std::max (1u, h.sources));
		t->version++;
	};
	kad.env.onSource = [this] (const Hash &h, const KadSourceHit &s) {
		PartFile *f = findFile (h);
		if (!f || (s.type != 1 && s.type != 4)) return;	// (3, 5, 6 : derrière une box ; il faudrait un relais)
		if (addSource (*f, s.ip, s.ip, s.tcp, 0, 0, &s.user, SRC_KAD, s.crypt)) if (Peer *p = findPeer (s.ip, s.tcp)) { p->udpPort = p->udpPort ? p->udpPort : s.udp; p->kadPort = s.udp; }
	};
	kad.env.onNote = [this] (const Hash &h, const KadNote &n) {
		if (PartFile *f = findFile (h)) if (f->notes.size () < 100) f->notes.push_back ({ "Kad", n.name, n.comment, n.rating });
	};
	kad.env.onDone = [this] (int s) {
		auto it = kadTabs.find (s);
		if (it == kadTabs.end ()) return;
		if (SearchTab *t = findTab (it->second)) { t->r.running = false; t->r.progress = 1; t->version++; }
		kadTabs.erase (it);
	};
	kad.env.fwCheck = [this] (u32 ip, u16 tcp, const Hash &h, u8) {
		if (!usableIp (ip)) return;
		Peer *p = findPeer (ip, tcp);
		if (!p) { p = newPeer (); p->ip = p->userId = ip; p->port = tcp; if (!isZero (h)) { p->hash = h; p->hasHash = true; } }
		p->fwAck = true;
		dial (*p);
	};
	kad.env.onPublicIp = [this] (u32 ip) { if (isGoodIp (ip, false)) publicIp = ip; };
	kad.env.log = [this] (const std::string &s) { log (s); };
}

void Engine::Impl::kadSecond ()
{
	kad.lanOk = !prefs.filterLan;
	if (!kad.running || !kad.connected ()) return;
	if (kad.busy ()) return;
	for (auto &f : files) if (f->running () && now >= f->nextKad && f->sources < prefs.maxSources)
	{
		f->nextKad = now + (f->sources < 10 ? 30 : 60) * 60000;
		kad.searchSources (f->m.hash, f->m.size);
		return;
	}
	if (now < kadPubAt || kad.contactCount () < 10 || (kad.firewalled () && isLowId (myId ? myId : 0)))
		return;				// (derrière une box fermée, une source ne servirait à personne)
	kadPubAt = now + 4000;
	auto word = [&] (const std::string &name) {
		for (auto &w : Kad::words (name))
		{
			u64 &at = wordAt[w];
			if (at && now - at < 24ull * 3600000) continue;
			at = now;
			std::vector<KadPublish> v;
			for (auto &e : shared) if (v.size () < 150)
			{
				auto ws = Kad::words (e.second.k.name);
				if (std::find (ws.begin (), ws.end (), w) != ws.end ()) v.push_back ({ e.first, e.second.k.name, e.second.k.size, std::max (1u, e.second.complete) });
			}
			kad.publishWord (w, v);
			return true;
		}
		return false;
	};
	for (auto &e : shared)
	{
		SharedFile &s = e.second;
		if (!s.kadAt || now - s.kadAt > 5ull * 3600000)
		{
			s.kadAt = now;
			kad.publishSource (e.first, s.k.size, 1);
			return;
		}
		if ((s.k.rating || !s.k.comment.empty ()) && (!s.noteAt || now - s.noteAt > 24ull * 3600000))
		{
			s.noteAt = now;
			kad.publishNote (e.first, s.k.name, s.k.size, s.k.comment, s.k.rating);
			return;
		}
		if (word (s.k.name)) return;
	}
}

// ---- les recherches ------------------------------------------------------------------------------------------------------------------------

std::vector<u8> searchExpr (const SearchParams &p, const std::string &skip, bool kad)
{						// des paramètres en notation préfixée, réunis par des ET
	std::vector<Buf> v;
	std::string text = p.text;
	// « a OR b », « -mot », "une phrase" : comme la recherche booléenne d'eMule
	struct Tok { std::string s; bool minus; };
	std::vector<std::vector<Tok>> alts (1);
	for (size_t i = 0; i < text.size ();)
	{
		if (isspace ((u8) text[i])) { i++; continue; }
		bool minus = text[i] == '-' && i + 1 < text.size () && !isspace ((u8) text[i + 1]);
		if (minus) i++;
		std::string w;
		if (i < text.size () && text[i] == '"')
		{
			size_t e = std::min (text.find ('"', i + 1), text.size ());
			w = text.substr (i + 1, e - i - 1);
			i = e + 1;
		}
		else while (i < text.size () && !isspace ((u8) text[i])) w += text[i++];
		if (w == "OR" || w == "OU") { if (!alts.back ().empty ()) alts.emplace_back (); continue; }
		if (w == "AND" || w == "ET" || w.empty ()) continue;
		if (!minus && kad && alts.size () == 1 && lower (w) == skip) continue;
		alts.back ().push_back ({ w, minus });
	}
	if (alts.back ().empty () && alts.size () > 1) alts.pop_back ();
	auto str = [] (Buf &b, const std::string &s) { b.w8 (1); b.str (s); };
	auto group = [&] (const std::vector<Tok> &g) {
		Buf b;
		std::string plus;
		std::vector<std::string> quoted, minus;
		for (auto &t : g) if (t.minus) minus.push_back (t.s); else if (t.s.find (' ') != std::string::npos) quoted.push_back (t.s); else plus += (plus.empty () ? "" : " ") + t.s;
		std::vector<std::string> terms;
		if (!plus.empty ()) terms.push_back (plus);
		for (auto &q : quoted) terms.push_back (q);
		if (terms.empty ()) return Buf ();
		for (size_t i = 0; i < minus.size (); i++) { b.w8 (0); b.w8 (2); }
		for (size_t i = 0; i + 1 < terms.size (); i++) { b.w8 (0); b.w8 (0); }
		for (auto &t : terms) str (b, t);
		for (auto &m : minus) str (b, m);
		return b;
	};
	std::vector<Buf> gs;
	for (auto &g : alts) { Buf b = group (g); if (b.size ()) gs.push_back (b); }
	if (!gs.empty () && !(kad && alts.size () > 1))
	{
		Buf b;
		for (size_t i = 0; i + 1 < gs.size (); i++) { b.w8 (0); b.w8 (1); }
		for (auto &g : gs) b.bytes (g.d.data (), g.size ());
		v.push_back (b);
	}
	auto strTag = [&] (u8 id, const std::string &s) { Buf b; b.w8 (2); b.str (s); b.w16 (1); b.w8 (id); v.push_back (b); };
	auto numTag = [&] (u8 id, u8 op, u64 n) {
		Buf b;
		if (n > 0xFFFFFFFFull) { b.w8 (8); b.w64 (n); } else { b.w8 (3); b.w32 ((u32) n); }
		b.w8 (op);
		b.w16 (1);
		b.w8 (id);
		v.push_back (b);
	};
	if (p.kind != K_ANY && *kinds ()[p.kind].ed2k)
	{					// (archives et images disque sont publiées sous « Pro » par eMule)
		bool pro = p.kind == K_ARCHIVE || p.kind == K_DISC;
		strTag (FT_TYPE, pro ? "Pro" : kinds ()[p.kind].ed2k);
	}
	if (p.minSize) numTag (FT_SIZE, 1, p.minSize - 1);
	if (p.maxSize) numTag (FT_SIZE, 2, p.maxSize + 1);
	if (p.avail) numTag (FT_SOURCES, 1, p.avail - 1);
	if (!p.ext.empty ()) strTag (FT_FORMAT, p.ext[0] == '.' ? p.ext.substr (1) : p.ext);
	Buf o;
	for (size_t i = 0; i < v.size (); i++)
	{
		if (i + 1 < v.size ()) { o.w8 (0); o.w8 (0); }
		o.bytes (v[i].d.data (), v[i].size ());
	}
	return o.d;
}

SearchTab *Engine::Impl::findTab (int id)
{
	for (auto &t : tabs) if (t.r.id == id) return &t;
	return 0;
}

bool Engine::Impl::readHit (Buf &b, SearchHit &h)
{
	h.hash = b.rhash ();
	b.r32 ();
	b.r16 ();
	for (auto &t : readTags (b, b.r32 ())) switch (t.id)
	{
	case FT_NAME: h.name = t.s; break;
	case FT_SIZE: h.size |= t.n; break;
	case FT_SIZE_HI: h.size |= t.n << 32; break;
	case FT_TYPE: h.type = t.s; break;
	case FT_SOURCES: h.sources = (u32) t.n; break;
	case FT_COMPLETE: h.complete = (u32) t.n; break;
	case FT_RATING: h.rating = (int) (t.n & 15) / 3; break;
	case FT_LENGTH: h.length = (u32) t.n; break;
	case FT_BITRATE: h.bitrate = (u32) t.n; break;
	case FT_ARTIST: h.artist = t.s; break;
	case FT_ALBUM: h.album = t.s; break;
	case FT_CODEC: h.codec = t.s; break;
	}
	return !b.bad && !h.name.empty () && h.size && h.size <= MAX_FILE;
}

void Engine::Impl::addHit (SearchTab &t, SearchHit h, const std::string &name, u32 weight)
{
	const SearchParams &p = t.r.params;
	if ((p.kind == K_ARCHIVE || p.kind == K_DISC) && t.r.type != ST_CLIENT && kindOf (name) != p.kind) return;
	auto it = t.index.find (h.hash);
	if (it == t.index.end ())
	{
		if (t.hits.size () >= 5000) return;
		t.index[h.hash] = t.hits.size ();
		t.hits.push_back (h);
		t.votes.push_back ({ { name, weight } });
		t.hits.back ().names.push_back (name);
		t.r.count++;
		return;
	}
	SearchHit &o = t.hits[it->second];
	if (o.size != h.size) return;
	if (t.r.type == ST_GLOBAL) { o.sources += h.sources; o.complete += h.complete; }
	else { o.sources = std::max (o.sources, h.sources); o.complete = std::max (o.complete, h.complete); }
	if (h.rating) o.rating = o.rating ? (o.rating + h.rating + 1) / 2 : h.rating;
	if (!o.length) o.length = h.length;
	if (!o.bitrate) o.bitrate = h.bitrate;
	auto &votes = t.votes[it->second];
	if (votes.size () < 40 || votes.count (name)) votes[name] += weight;
	auto best = votes.begin ();			// le nom que donnent le plus de sources
	for (auto i = votes.begin (); i != votes.end (); ++i) if (i->second > best->second) best = i;
	o.name = best->first;
	o.names.clear ();
	for (auto &e : votes) o.names.push_back (e.first);
}

void Engine::Impl::searchSecond ()
{
	SearchTab *t = findTab (localTab);
	for (auto &x : tabs) if (x.r.running && x.r.type == ST_KAD) x.r.progress = std::min (.98, (double) (now - x.started) / 45000);
	if (!t || !t->r.running) return;
	if (t->r.type == ST_LOCAL && now - t->started > 60000) { t->r.running = false; return; }
	if (t->r.type != ST_GLOBAL || now < t->started + 1000) return;
	if (t->left.empty () || t->hits.size () >= 600) { if (now > t->nextServer + 3000) { t->r.running = false; t->r.progress = 1; } return; }
	auto k = t->left.back ();
	t->left.pop_back ();
	t->nextServer = now;
	t->r.progress = 1 - (double) t->left.size () / (double) std::max<size_t> (t->total, 1);
	Server *s = findServer (k.first, k.second);
	if (!s) return;
	Buf b;
	bool large = (s->udpFlags & 0x102) == 0x102;
	if (large) { b.w32 (1); tagInt (b, 0x0E, 1); }
	b.bytes (t->expr.data (), t->expr.size ());
	sendUdp (s->ip, (u16) (s->port + 4), P_ED2K, (u8) (large ? G_SEARCH3 : s->udpFlags & 2 ? G_SEARCH2 : G_SEARCH), b);
}

} // namespace edk
