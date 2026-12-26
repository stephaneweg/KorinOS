//
// peers.cpp -- Korin EDK : le protocole entre clients eD2k / eMule : se présenter, demander un fichier et ses blocs,
// recevoir et vérifier, échanger des sources, tenir la file d'attente et envoyer, parler aux amis.
//
#include "impl.h"
#include <cmath>
#include <unistd.h>

namespace edk {

static const u64 MIN = 60000;
static const u64 REASK = 29 * MIN;

static u32 xorshift () { static u32 x = 2463534242u; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return x; }

static void putStatus (Buf &b, const std::vector<u8> *v, u64 size)	// v nul : le fichier entier
{
	if (!v) { b.w16 (0); return; }
	u32 n = ed2kPartCount (size);
	b.w16 (n);
	for (u32 i = 0; i < n; i += 8)
	{
		u8 x = 0;
		for (u32 k = 0; k < 8 && i + k < n; k++) if (i + k < v->size () && (*v)[i + k]) x |= (u8) (1 << k);
		b.w8 (x);
	}
}

// ---- trouver, créer, quitter --------------------------------------------------------------------------------------------------

Peer *Engine::Impl::newPeer ()
{
	auto p = std::make_unique<Peer> ();
	p->id = nextPeer++;
	p->born = p->seen = now;
	Peer *r = p.get ();
	peers[r->id] = std::move (p);
	return r;
}

Peer *Engine::Impl::findPeer (u32 ip, u16 port)
{
	for (auto &e : peers) if (e.second->ip == ip && e.second->port == port && !e.second->lowId) return e.second.get ();
	return 0;
}

Friend *Engine::Impl::friendOf (const Peer &p)
{
	if (!p.hasHash) return 0;
	for (auto &f : friends) if (f.hash == p.hash) return &f;
	std::string at = ipText (p.ip);			// (ajouté par son adresse : sa vraie empreinte, au premier contact)
	for (auto &f : friends) if (f.ip == p.ip && f.port == p.port && f.hash == md4Of (at.data (), at.size ())) { f.hash = p.hash; return &f; }
	return 0;
}

bool Engine::Impl::addSource (PartFile &f, u32 userId, u32 ip, u16 port, u32 sip, u16 sport, const Hash *h, int origin, u8 crypt)
{
	if (!f.running () || !port || f.sources >= prefs.maxSources) return false;
	bool low = isLowId (userId);
	Peer *p = 0;
	if (low)
	{					// (seul le serveur où l'on est peut lui demander de nous appeler)
		if (!userId || srvState != 3 || isLowId (myId) || sip != srvIp || sport != srvPort || userId == myId) return false;
		for (auto &e : peers) if (e.second->lowId && e.second->userId == userId && e.second->srvIp == sip) { p = e.second.get (); break; }
	}
	else
	{
		if (!usableIp (ip)) return false;
		if (port == boundTcp && (ip == publicIp || (localIp && ip == localIp))) return false;
		p = findPeer (ip, port);
	}
	if (h && *h == user) return false;
	if (!p && h) for (auto &e : peers) if (e.second->hasHash && e.second->hash == *h) { p = e.second.get (); break; }
	if (p && (p->bad || p->file == &f)) return false;
	if (!p)
	{
		p = newPeer ();
		p->userId = userId;
		p->ip = low ? 0 : ip;
		p->port = port;
		p->lowId = low;
		p->srvIp = sip;
		p->srvPort = sport;
		if (h) { p->hash = *h; p->hasHash = true; }
		p->canCrypt = crypt & 1;
		p->wantCrypt = crypt & 2;
		p->needCrypt = crypt & 4;
	}
	if (p->file)
	{
		if (std::find (p->others.begin (), p->others.end (), f.id) == p->others.end ()) p->others.push_back (f.id);
		return true;
	}
	p->file = &f;
	p->ds = DS_IDLE;
	p->origin = origin;
	p->partsKnown = false;
	p->parts.clear ();
	p->fails = 0;
	p->nextAsk = now + xorshift () % 2000;
	f.sources++;
	return true;
}

void Engine::Impl::dropFile (Peer &p, PartFile &f)
{
	if (p.file != &f) return;
	if (p.ds == DS_LOADING && p.conn) sendPacket (p.conn, P_ED2K, C_CANCEL, Buf ());
	p.blocks.clear ();
	p.file = 0;
	p.ds = DS_IDLE;
	p.partsKnown = false;
	p.parts.clear ();
	p.comment = p.theirName = "";
	p.rating = p.rank = 0;
	p.lastSx = 0;
	swapFile (p);
}

void Engine::Impl::swapFile (Peer &p)
{						// un autre fichier qu'il a et que nous voulons
	for (size_t i = 0; i < p.others.size (); i++)
	{
		PartFile *f = findFile (p.others[i]);
		if (!f || !f->running ()) { p.others.erase (p.others.begin () + (long) i--); continue; }
		p.others.erase (p.others.begin () + (long) i);
		if (p.file) p.others.push_back (p.file->id);
		p.file = f;
		p.ds = DS_IDLE;
		p.partsKnown = false;
		p.parts.clear ();
		p.comment = p.theirName = "";
		p.rating = p.rank = 0;
		p.nextAsk = now + 1000;
		return;
	}
}

void Engine::Impl::leave (Peer &p, bool)
{
	p.others.clear ();
	if (p.file) dropFile (p, *p.file);
}

// ---- se joindre -----------------------------------------------------------------------------------------------------------------

bool Engine::Impl::dial (Peer &p)
{
	if (p.conn) return true;
	if (p.connecting) return true;
	if (p.lowId)
	{
		if (srvState != 3 || isLowId (myId) || p.srvIp != srvIp || !srv) return false;
		Buf b;
		b.w32 (p.userId);
		sendPacket (srv, P_ED2K, S_CALLBACK, b);
		return true;
	}
	if (!p.ip || !p.port || blocked (p.ip)) return false;
	p.connecting = true;
	p.connectAt = now;
	{
		std::lock_guard<std::mutex> l (connMu);
		dials.push_back ({ p.id, p.ip, p.port });
		dialing++;
	}
	connCv.notify_one ();
	return true;
}

void Engine::Impl::dialed (u64 id, int fd, u32 ip, u16 port)
{
	Peer *p = findPeer (id);
	if (!p || quit) { if (fd >= 0) ::close (fd); return; }
	p->connecting = false;
	if (p->conn) { if (fd >= 0) ::close (fd); return; }
	if (fd < 0)
	{
		p->fails++;
		p->fwAck = false;
		if (p->us == US_CONNECTING) p->us = US_NONE;
		if (p->wantShared) { if (SearchTab *t = findTab (p->wantShared)) t->r.running = false; p->wantShared = 0; }
		if (!p->say.empty ()) { chat (*p, T ("(ce client ne répond pas)"), false); p->say.clear (); }
		if (p->file)
		{
			p->ds = DS_UNREACHABLE;
			p->nextAsk = now + 10 * MIN * (u64) p->fails;
			if (p->fails >= 3) leave (*p, true);
		}
		return;
	}
	Conn *c = newConn (fd, ip, port, false);
	c->peer = p;
	p->conn = c;
	p->hello = false;
	p->seen = now;
	if (prefs.obfuscate && p->hasHash && p->canCrypt && !p->plainNext && !p->noCrypt) startCrypt (c, p->hash);
	sendHello (*p, false);
}

void Engine::Impl::peerGone (Peer &p, const char *why)
{
	if (!strcmp (why, "chiffre")) p.noCrypt = true;	// (aMule perd le fil de son chiffrement quand il envoie vite : en clair, alors)
	bool hello = p.hello;
	p.hello = false;
	p.blocks.clear ();
	if (!hello)
	{
		p.fails++;
		p.plainNext = !p.plainNext && p.canCrypt;
	}
	if (p.file)
	{
		if (p.ds == DS_LOADING) { p.ds = DS_IDLE; p.nextAsk = now + (p.noCrypt ? 2000 : 15000); }
		else if (p.ds == DS_CONNECTING || p.ds == DS_ASKING || p.ds == DS_HASHSET || p.ds == DS_CALLBACK)
		{
			if (hello) p.fails++;
			p.ds = DS_UNREACHABLE;
			p.nextAsk = now + (p.plainNext ? 2000 : p.fails < 2 ? 5000 : 5 * MIN * (u64) p.fails);
			if (p.fails >= 4) leave (p, true);
		}
	}
	if (p.us == US_ACTIVE || p.us == US_CONNECTING) stopUpload (p, false);
	if (p.wantShared) { if (SearchTab *t = findTab (p.wantShared)) t->r.running = false; p.wantShared = 0; }
}

// ---- les présentations -------------------------------------------------------------------------------------------------------------

void Engine::Impl::sendHello (Peer &p, bool answer)
{
	Buf b;
	if (!answer) b.w8 (16);
	b.hash (user);
	b.w32 (myId);
	b.w16 ((u32) prefs.tcpPort);
	b.w32 (7);
	tagStr (b, 0x01, prefs.nick);
	tagU32 (b, 0x11, 60);
	tagU32 (b, 0xF9, (kad.running ? (u32) prefs.udpPort << 16 : 0) | (u32) prefs.udpPort);
	tagU32 (b, 0xFB, 0x4Bu << 24 | 50 << 10);
	tagU32 (b, 0xFA, 1u << 28 | 4u << 24 | 1u << 20 | 3u << 12 | 2u << 8 | 1u << 4 | (prefs.seeShares ? 1u << 2 : 0));
	tagU32 (b, 0xFE, 1u << 10 | 1u << 4 | (prefs.obfuscate ? 1u << 7 | 1u << 8 : 0) | (kad.running ? 8u : 0));
	tagStr (b, 0x55, "Korin EDK");
	b.w32 (srvState == 3 ? srvIp : 0);
	b.w16 (srvState == 3 ? srvPort : 0);
	sendPacket (p.conn, P_ED2K, answer ? C_HELLOANSWER : C_HELLO, b);
}

static std::string softName (u32 ver, const std::string &mod, bool emule)
{
	u32 id = ver >> 24, maj = ver >> 17 & 127, min = ver >> 10 & 127, upd = ver >> 7 & 7;
	const char *n = id == 0 ? "eMule" : id == 1 ? "cDonkey" : id == 2 ? "xMule" : id == 3 ? "aMule" : id == 4 || id == 0x28 || id == 0x44 ? "Shareaza" :
		id == 5 ? "eMule Plus" : id == 0x0A || id == 0x34 || id == 0x98 ? "MLDonkey" : id == 0x14 ? "lphant" : id == 0x4B ? "Korin EDK" : "eMule (compatible)";
	if (!ver) return !mod.empty () ? mod : emule ? "eMule" : "eDonkey";
	if (id == 0x4B) return n;
	std::string s = id == 0 ? fmt ("%s %u.%u%c", n, maj, min, 'a' + (char) upd) : fmt ("%s %u.%u.%u", n, maj, min, upd);
	return mod.empty () || mod == s ? s : s + " [" + mod + "]";
}

bool Engine::Impl::readHello (Peer &p, Buf &b)
{
	p.hash = b.rhash ();
	p.hasHash = true;
	u32 id = b.r32 ();
	u16 port = b.r16 ();
	std::string mod;
	u32 ver = 0;
	for (auto &t : readTags (b, b.r32 ())) switch (t.id)
	{
	case 0x01: p.nick = t.s; break;
	case 0xF9: p.kadPort = (u16) (t.n >> 16); p.udpPort = (u16) t.n; break;
	case 0xFB: ver = (u32) t.n; p.emule = true; break;
	case 0xFA:
		p.emule = true;
		p.udpVer = t.n >> 24 & 15;
		p.comp = t.n >> 20 & 15;
		p.sx = t.n >> 12 & 15;
		p.extReq = t.n >> 8 & 15;
		p.comments = t.n >> 4 & 15;
		break;
	case 0xFE:
		p.emule = true;
		p.sx2 = t.n >> 10 & 1;
		p.large = t.n >> 4 & 1;
		p.kadVer = t.n & 15;
		p.canCrypt = t.n >> 7 & 1;
		p.wantCrypt = t.n >> 8 & 1;
		p.needCrypt = t.n >> 9 & 1;
		break;
	case 0x55: mod = t.s; break;
	}
	u32 sip = b.r32 ();
	u16 sport = b.r16 ();
	if (b.bad) return false;
	if (b.left () >= 4 && b.r32 () == 0x4B444C4D) mod = "MLDonkey";
	p.port = port;
	p.srvIp = sip;
	p.srvPort = sport;
	p.lowId = isLowId (id) && !(id == 0 && !sip && p.conn && !p.conn->incoming);
	if (id == 0 && !sip) p.lowId = false;		// (sans serveur : on suppose qu'il est joignable)
	p.ip = p.conn->ip;
	p.userId = p.lowId ? id : p.ip;
	p.soft = softName (ver, mod, p.emule);
	p.seen = now;
	if (p.nick.empty ()) p.nick = ipText (p.ip);
	if (Friend *f = friendOf (p)) { p.friend_ = true; f->seen = epoch (); f->ip = p.ip; f->port = p.port; }
	return true;
}

void Engine::Impl::sendInfo (Peer &p, bool answer)
{
	Buf b;
	b.w8 (0x50);
	b.w8 (1);
	b.w32 (7);
	tagU32 (b, 0x20, 1);
	tagU32 (b, 0x21, (u32) prefs.udpPort);
	tagU32 (b, 0x22, 4);
	tagU32 (b, 0x23, 3);
	tagU32 (b, 0x24, 1);
	tagU32 (b, 0x25, 2);
	tagU32 (b, 0x27, 0);
	sendPacket (p.conn, P_EMULE, answer ? M_INFOANSWER : M_INFO, b);
}

void Engine::Impl::readInfo (Peer &p, Buf &b)
{
	b.r8 ();
	b.r8 ();
	p.emule = true;
	for (auto &t : readTags (b, b.r32 ())) switch (t.id)
	{
	case 0x20: p.comp = (int) t.n; break;
	case 0x21: p.udpPort = (u16) t.n; break;
	case 0x22: p.udpVer = (int) t.n; break;
	case 0x23: p.sx = (int) t.n; break;
	case 0x24: p.comments = (int) t.n; break;
	case 0x25: p.extReq = (int) t.n; break;
	}
}

void Engine::Impl::ready (Peer &p)
{
	p.hello = true;
	p.fails = 0;
	p.plainNext = false;
	if (p.fwAck) { p.fwAck = false; sendPacket (p.conn, P_EMULE, M_KADFWACK, Buf ()); }
	if (kad.running && kad.contactCount () < 30 && p.kadPort && p.kadVer >= 2 && !p.lowId) kad.bootstrap (p.ip, p.kadPort);
	while (!p.say.empty ())
	{
		Buf b;
		b.str (p.say.front ());
		p.say.pop_front ();
		sendPacket (p.conn, P_ED2K, C_MESSAGE, b);
	}
	if (p.wantShared) sendPacket (p.conn, P_ED2K, C_ASKSHARED, Buf ());
	if (p.us == US_CONNECTING) startUpload (p);
	if (p.file && p.ds != DS_LOADING && (p.ds == DS_CONNECTING || p.ds == DS_CALLBACK || p.ds == DS_IDLE || p.ds == DS_UNREACHABLE || now >= p.nextAsk)) sendFileRequest (p);
}

// ---- demander -----------------------------------------------------------------------------------------------------------------------------

void Engine::Impl::askPeer (Peer &p)
{
	p.lastAsk = now;
	if (p.conn) { if (p.hello) sendFileRequest (p); else p.nextAsk = now + 5000; return; }
	if (p.ds == DS_QUEUED && p.udpPort && p.udpVer && !p.lowId && !p.udpTried && !p.needCrypt)
	{					// déjà dans sa file : un petit paquet UDP suffit
		Buf b;
		b.hash (p.file->m.hash);
		if (p.udpVer > 3) putStatus (b, &p.file->m.verified, p.file->m.size);
		if (p.udpVer > 2) b.w16 (0);
		sendUdp (p.ip, p.udpPort, P_EMULE, U_REASK, b);
		p.udpTried = true;
		p.nextAsk = now + 20000;
		return;
	}
	p.udpTried = false;
	if (!dial (p))
	{
		if (p.lowId) { p.ds = DS_LOWID; p.nextAsk = now + 15 * MIN; if (++p.fails > 6) leave (p, true); }
		else leave (p, true);
		return;
	}
	p.ds = p.lowId ? DS_CALLBACK : DS_CONNECTING;
	p.nextAsk = now + (p.lowId ? 60000 : 90000);
}

void Engine::Impl::sendFileRequest (Peer &p)
{
	PartFile &f = *p.file;
	if (f.m.size > 0xFFFFFFFFull && p.emule && !p.large) { dropFile (p, f); return; }
	p.ds = DS_ASKING;
	p.lastAsk = now;
	p.nextAsk = now + REASK + xorshift () % (4 * MIN);
	p.udpTried = false;
	Buf b;
	b.hash (f.m.hash);
	if (p.extReq > 0) putStatus (b, &f.m.verified, f.m.size);
	if (p.extReq > 1) b.w16 (0);
	sendPacket (p.conn, P_ED2K, C_REQFILENAME, b);
	Buf h;
	h.hash (f.m.hash);
	sendPacket (p.conn, P_ED2K, C_SETREQFILE, h);
	if (p.sx > 1 && f.sources < prefs.maxSources * 3 / 4 && (!p.lastSx || now - p.lastSx > 40 * MIN))
	{
		p.lastSx = now;
		Buf s;
		if (p.sx2) { s.w8 (4); s.w16 (0); }
		s.hash (f.m.hash);
		sendPacket (p.conn, P_EMULE, p.sx2 ? M_REQSOURCES2 : M_REQSOURCES, s);
	}
}

void Engine::Impl::writeStatus (Buf &b, PartFile *f) { putStatus (b, f ? &f->m.verified : 0, f ? f->m.size : 0); }

static bool readBits (Buf &b, u64 size, Bits &out)
{
	u32 n = b.r16 ();
	out.clear ();
	if (!n) return !b.bad;
	if (n != ed2kPartCount (size)) return false;
	for (u32 i = 0; i < n; i += 8)
	{
		u8 x = b.r8 ();
		for (u32 k = 0; k < 8 && i + k < n; k++) out.push_back (x >> k & 1);
	}
	return !b.bad;
}

bool Engine::Impl::needs (Peer &p, PartFile &f)
{
	for (u32 i = 0; i < f.parts (); i++)
		if (!f.partDone (i) && !f.partFull (i) && (p.parts.empty () || (i < p.parts.size () && p.parts[i]))) return true;
	return false;
}

void Engine::Impl::decide (Peer &p)
{
	PartFile &f = *p.file;
	if (!needs (p, f))
	{
		p.ds = DS_NONEEDED;
		p.nextAsk = now + 40 * MIN;
		if (!p.others.empty ()) { swapFile (p); if (p.file != &f && p.hello) sendFileRequest (p); }
		return;
	}
	Buf b;
	b.hash (f.m.hash);
	if (f.m.size >= PART_SIZE && f.m.parts.size () != ed2kPartCount (f.m.size))
	{
		p.ds = DS_HASHSET;
		sendPacket (p.conn, P_ED2K, C_HASHSETREQ, b);
		return;
	}
	p.ds = DS_QUEUED;
	p.rank = 0;
	p.queueFull = false;
	sendPacket (p.conn, P_ED2K, C_STARTUPLOAD, b);
}

// ---- les blocs ----------------------------------------------------------------------------------------------------------------------------

bool Engine::Impl::pickBlock (Peer &p, PartFile &f, u64 &a, u64 &b)
{
	Ranges asked;
	for (auto &e : peers) if (e.second->file == &f) for (auto &k : e.second->blocks) rangeAdd (asked, k.a, k.b);
	u32 last = f.parts () - 1;
	i64 best = INT64_MAX;
	for (u32 i = 0; i < f.parts (); i++)
	{
		if (f.partDone (i) || f.checking[i] || !(p.parts.empty () || (i < p.parts.size () && p.parts[i]))) continue;
		u64 pa = (u64) i * PART_SIZE, pb = partEnd (f.m.size, i), missing = 0;
		Ranges free;
		for (auto &g : f.m.gaps)
		{
			u64 x = std::max (g.first, pa), y = std::min (g.second, pb);
			if (x < y) { missing += y - x; rangeAdd (free, x, y); }
		}
		for (auto &k : asked) if (k.first < pb && k.second > pa) rangeCut (free, k.first, k.second);
		if (free.empty ()) continue;
		i64 s = (i64) (i < f.avail.size () ? std::min<u16> (f.avail[i], 200) : 0) * 16 + xorshift () % 16;
		if (missing < pb - pa) s -= 100000 - (i64) (missing * 1000 / (pb - pa));	// finir ce qui est commencé
		if (f.m.preview && (i == 0 || i == last)) s -= i ? 900000 : 1000000;
		if (s >= best) continue;
		best = s;
		a = free[0].first;
		b = std::min (free[0].second, pa + ((a - pa) / BLOCK_SIZE + 1) * BLOCK_SIZE);
	}
	if (best != INT64_MAX) return true;
	// la fin : tout est demandé ; on double un bloc qui traîne chez un client bien plus lent
	double slow = p.down.v / 4;
	bool found = false;
	for (auto &e : peers)
	{
		Peer &o = *e.second;
		if (o.file != &f || &o == &p) continue;
		if (o.down.v > slow && now - o.lastBlock < 15000) continue;
		for (auto &k : o.blocks)
		{
			u64 x = k.a + k.out;
			u32 i = (u32) (x / PART_SIZE);
			if (x >= k.b || f.partDone (i) || f.checking[i] || !(p.parts.empty () || p.parts[i])) continue;
			bool mine = false;
			for (auto &m : p.blocks) mine |= m.a < k.b && m.b > x;
			if (mine) continue;
			a = x;
			b = k.b;
			slow = o.down.v;
			found = true;
		}
	}
	return found;
}

void Engine::Impl::requestBlocks (Peer &p)
{
	PartFile &f = *p.file;
	size_t want = p.down.v > 1500000 ? 18 : p.down.v > 400000 ? 9 : p.down.v > 80000 ? 6 : 3;
	while (p.blocks.size () < want)
	{
		u64 a[3] = {}, b[3] = {};
		int n = 0;
		while (n < 3 && p.blocks.size () < want && pickBlock (p, f, a[n], b[n])) { p.blocks.emplace_back (a[n], b[n]); n++; }
		if (!n) break;
		bool big = false;
		for (int i = 0; i < n; i++) big |= b[i] > 0xFFFFFFFFull;
		Buf q;
		q.hash (f.m.hash);
		for (int i = 0; i < 3; i++) if (big) q.w64 (a[i]); else q.w32 ((u32) a[i]);
		for (int i = 0; i < 3; i++) if (big) q.w64 (b[i]); else q.w32 ((u32) b[i]);
		sendPacket (p.conn, big ? P_EMULE : P_ED2K, big ? M_REQUESTPARTS64 : C_REQUESTPARTS, q);
		if (n < 3) break;
	}
	if (!p.blocks.empty ()) return;
	// plus rien à lui demander pour l'instant
	sendPacket (p.conn, P_ED2K, C_CANCEL, Buf ());
	if (needs (p, f)) { p.ds = DS_IDLE; p.nextAsk = now + 2 * MIN; return; }
	p.ds = DS_NONEEDED;
	p.nextAsk = now + 40 * MIN;
	if (!p.others.empty ()) { swapFile (p); if (p.hello) sendFileRequest (p); }
}

void Engine::Impl::received (Peer &p, PartFile &f, u64 at, const u8 *d, size_t n)
{
	u64 end = at + n;
	p.got += n;
	p.down.add (n);
	f.down.add (n);
	downRate.add (n);
	downTok -= (double) n;
	st.now.down += n;
	st.all.down += n;
	f.m.transferred += n;
	f.m.lastRecv = epoch ();
	if (p.hasHash) { Credit &c = credit (p); c.down += n; c.last = epoch (); }
	Ranges todo;
	for (auto &g : f.m.gaps)
	{
		u64 a = std::max (g.first, at), b = std::min (g.second, end);
		if (a < b) todo.push_back ({ a, b });
	}
	for (auto &r : todo)
	{
		for (u32 i = (u32) (r.first / PART_SIZE); i <= (r.second - 1) / PART_SIZE; i++) f.from[i].insert (p.id);
		std::vector<u8> v (d + (r.first - at), d + (r.second - at));
		std::string path = f.path;
		u32 id = f.id;
		u64 a = r.first;
		size_t bytes = v.size ();
		io ([this, v = std::move (v), path, id, a] {
			if (ioWrite (path, a, v.data (), v.size ())) return;
			size_t n = v.size ();
			post ([this, id, a, n] {
				PartFile *f = findFile (id);
				if (!f || f->state == FS_ERROR) return;
				rangeAdd (f->m.gaps, a, a + n);
				setState (*f, FS_ERROR);
				f->error = f->m.size > 0xFFFFFFFFull ? T ("écriture impossible (disque plein, ou FAT32 : 4 Gio au plus)") : T ("écriture impossible (disque plein ?)");
				log (f->m.name + " : " + f->error);
			});
		}, bytes);
		rangeCut (f.m.gaps, r.first, r.second);
	}
	f.dirty = true;
	for (u32 i = (u32) (at / PART_SIZE); i < f.parts () && (u64) i * PART_SIZE < end; i++)
		if (!f.partDone (i) && f.partFull (i)) { f.ich.erase (i); verify (f, i, false); }
}

void Engine::Impl::blockData (Peer &p, u8 op, Buf &b)
{
	bool z = op == M_COMPRESSED || op == M_COMPRESSED64, big = op == M_COMPRESSED64 || op == M_SENDINGPART64;
	Hash h = b.rhash ();
	u64 at = big ? b.r64 () : b.r32 ();
	u64 end = z ? b.r32 () : big ? b.r64 () : b.r32 ();
	if (b.bad || !p.file || p.ds != DS_LOADING || h != p.file->m.hash) return;
	PartFile &f = *p.file;
	const u8 *d = b.d.data () + b.pos;
	size_t n = b.left ();
	p.lastBlock = now;
	auto k = p.blocks.begin ();
	while (k != p.blocks.end () && !(z ? k->a == at : at >= k->a && at < k->b)) ++k;
	if (k == p.blocks.end ()) return;
	bool done = false;
	if (!z)
	{
		if (end <= at || end - at != n || end > f.m.size) return;
		k->out = std::max (k->out, end - k->a);
		done = end >= k->b;
		received (p, f, at, d, n);
	}
	else
	{
		if (!k->z)
		{
			k->z = new z_stream ();
			if (inflateInit (k->z) != Z_OK) { delete k->z; k->z = 0; return; }
		}
		std::vector<u8> out (65536);
		k->z->next_in = (Bytef *) d;
		k->z->avail_in = (uInt) n;
		u64 from = k->a + k->out, made = 0, room = k->b - k->a;
		int r = Z_OK;
		std::vector<u8> all;
		do
		{
			k->z->next_out = out.data ();
			k->z->avail_out = (uInt) out.size ();
			r = inflate (k->z, Z_SYNC_FLUSH);
			size_t m = out.size () - k->z->avail_out;
			all.insert (all.end (), out.begin (), out.begin () + (long) m);
			made += m;
			if (!m && r != Z_STREAM_END) break;
		}
		while (r == Z_OK && k->out + made <= room);
		if ((r != Z_OK && r != Z_STREAM_END && r != Z_BUF_ERROR) || k->out + made > room) { p.blocks.erase (k); requestBlocks (p); return; }
		k->out += made;
		done = r == Z_STREAM_END || k->out >= room;
		if (made > n) { f.m.gained += made - n; st.gained += made - n; }
		if (made) received (p, f, from, all.data (), all.size ());
	}
	if (done && p.file == &f)
	{
		u32 part = (u32) (k->a / PART_SIZE);
		p.blocks.erase (k);
		if (f.ich.count (part) && part < f.checking.size () && !f.checking[part]) verify (f, part, true);
	}
	if (p.file == &f && p.ds == DS_LOADING && p.conn) requestBlocks (p);
}

// ---- l'échange de sources -------------------------------------------------------------------------------------------------------------------

void Engine::Impl::answerSources (Peer &p, PartFile *, const Hash &h, int version, bool two)
{
	if (p.lastSrcReq && now - p.lastSrcReq < 10 * MIN) return;
	p.lastSrcReq = now;
	version = std::max (1, std::min (version, 4));
	Buf b;
	if (two) b.w8 ((u32) version);
	b.hash (h);
	size_t at = b.size ();
	b.w16 (0);
	u32 n = 0;
	for (auto &e : peers)
	{
		Peer &o = *e.second;
		if (&o == &p || o.lowId || !o.ip || !o.port || n >= 200) continue;
		bool has = (o.file && o.file->m.hash == h && o.partsKnown && o.fails == 0) || (o.upFile && o.upHash == h && o.us != US_NONE);
		if (!has || (isLan (o.ip) && !isLan (p.ip))) continue;
		b.w32 (version >= 3 ? bswap (o.ip) : o.ip);
		b.w16 (o.port);
		b.w32 (o.srvIp);
		b.w16 (o.srvPort);
		if (version >= 2) b.hash (o.hash);
		if (version >= 4) b.w8 ((u32) (o.canCrypt | o.wantCrypt << 1 | o.needCrypt << 2));
		n++;
	}
	if (!n) return;
	b.put16 (at, n);
	sendPacket (p.conn, P_EMULE, two ? M_ANSSOURCES2 : M_ANSSOURCES, b, true);
}

void Engine::Impl::readSources (Peer &p, Buf &b, bool two)
{
	int v = two ? b.r8 () : p.sx;
	Hash h = b.rhash ();
	PartFile *f = findFile (h);
	u32 n = b.r16 ();
	if (!f || b.bad || !n) return;
	size_t each = b.left () / n;			// (la version annoncée n'est pas toujours la bonne : on compte)
	if (each != 12 && each != 28 && each != 29) return;
	if (!two) v = each == 12 ? 1 : each == 29 ? 4 : std::max (2, std::min (v, 3));
	int added = 0;
	for (u32 i = 0; i < n && !b.bad; i++)
	{
		u32 id = b.r32 ();
		u16 port = b.r16 ();
		u32 sip = b.r32 ();
		u16 sport = b.r16 ();
		Hash u {};
		if (each >= 28) u = b.rhash ();
		u8 crypt = each == 29 ? b.r8 () : 0;
		if (b.bad) break;
		if (v >= 3) id = isLowId (id) ? id : bswap (id);
		else if (isLowId (id)) continue;
		bool has = each >= 28 && !isZero (u);
		added += addSource (*f, id, isLowId (id) ? 0 : id, port, sip, sport, has ? &u : 0, SRC_EXCHANGE, crypt);
	}
	(void) added;
}

// ---- envoyer ----------------------------------------------------------------------------------------------------------------------------------

void Engine::Impl::sendDesc (Peer &p)
{
	auto i = shared.find (p.upHash);
	if (p.descSent || !p.conn || !p.comments || i == shared.end () || (!i->second.k.rating && i->second.k.comment.empty ())) return;
	p.descSent = true;
	Buf b;
	b.w8 ((u32) i->second.k.rating);
	b.w32 ((u32) i->second.k.comment.size ());
	b.bytes (i->second.k.comment.data (), i->second.k.comment.size ());
	sendPacket (p.conn, P_EMULE, M_FILEDESC, b);
}

bool Engine::Impl::uploadAsked (Peer &p, const Hash &h, Buf *ext)
{
	std::string path;
	u64 size;
	PartFile *pf;
	if (!sharePath (h, path, size, &pf) || (size > 0xFFFFFFFFull && !p.large))
	{
		Buf b;
		b.hash (h);
		sendPacket (p.conn, P_ED2K, C_NOFILE, b);
		return false;
	}
	if (!p.upFile || p.upHash != h) { p.descSent = false; p.upParts.clear (); }
	p.upFile = true;
	p.upHash = h;
	p.upLast = now;
	if (ext && p.extReq > 0 && ext->left () >= 2) { Bits bits; if (readBits (*ext, size, bits)) p.upParts = bits; }
	PartFile *mine = findFile (h);			// (il le demande : il en a peut-être aussi un bout)
	if (mine && !p.bad && mine->running () && size > PART_SIZE && p.file != mine)
	{
		if (!p.file) { p.file = mine; p.ds = DS_IDLE; p.origin = SRC_PASSIVE; p.partsKnown = false; p.nextAsk = now + 3000; }
		else if (std::find (p.others.begin (), p.others.end (), mine->id) == p.others.end ()) p.others.push_back (mine->id);
	}
	return true;
}

double Engine::Impl::ratio (Peer &p)
{
	if (!p.hasHash) return 1;
	Credit &c = credit (p);
	if (c.down < 1000000) return 1;
	double a = c.up ? (double) c.down * 2 / (double) c.up : 10, b = sqrt ((double) c.down / 1048576 + 2);
	return std::max (1., std::min (10., std::min (a, b)));
}

double Engine::Impl::score (Peer &p)
{
	if (p.us != US_QUEUED) return -1;
	if (p.lowId && !p.conn) return -1;		// (il faudra qu'il nous rappelle)
	Friend *f = friendOf (p);
	if (f && f->slot) return 1e12;
	static const double PR[] = { .2, .6, .7, .9, 1.8 };
	auto i = shared.find (p.upHash);
	int pr = i == shared.end () ? PR_NORMAL : i->second.prio ();
	return (double) (now - p.waitStart + 1000) / 1000 * ratio (p) * PR[pr];
}

int Engine::Impl::rankOf (Peer &p)
{
	double s = score (p);
	int r = 1;
	for (auto &e : peers) if (e.second.get () != &p && e.second->us == US_QUEUED && score (*e.second) > s) r++;
	return r;
}

void Engine::Impl::sendRank (Peer &p)
{
	if (!p.conn) return;
	int r = std::min (rankOf (p), 65535);
	Buf b;
	if (p.emule) { b.w16 ((u32) r); for (int i = 0; i < 10; i++) b.w8 (0); sendPacket (p.conn, P_EMULE, M_QUEUERANKING, b); }
	else { b.w32 ((u32) r); sendPacket (p.conn, P_ED2K, C_QUEUERANK, b); }
}

void Engine::Impl::enqueue (Peer &p)
{
	auto s = shared.find (p.upHash);
	if (s != shared.end ()) { s->second.reqs++; s->second.k.reqs++; knownDirty = true; }
	p.upLast = now;
	if (p.us == US_ACTIVE) { sendPacket (p.conn, P_ED2K, C_ACCEPTUPLOAD, Buf ()); return; }
	if (p.us == US_NONE)
	{
		int n = 0, same = 0;
		for (auto &e : peers) if (e.second->us == US_QUEUED) { n++; same += e.second->ip == p.ip && !isLan (p.ip); }
		if ((n >= prefs.queueSize || same >= 3) && !friendOf (p)) return;
		p.us = US_QUEUED;
		if (!p.waitStart) p.waitStart = now;
	}
	uploadSecond ();
	if (p.us == US_QUEUED) sendRank (p);
}

void Engine::Impl::startUpload (Peer &p)
{
	lastSlot = now;
	if (!p.conn || !p.hello)
	{
		p.us = US_CONNECTING;
		p.upStart = now;
		if (!dial (p)) p.us = US_NONE;
		return;
	}
	p.us = US_ACTIVE;
	p.upStart = p.upLast = now;
	p.upSent = 0;
	p.waitStart = 0;
	p.upReq.clear ();
	p.upDone.clear ();
	p.upBuf.clear ();
	auto s = shared.find (p.upHash);
	if (s != shared.end ()) { s->second.accepts++; s->second.k.accepts++; }
	sendPacket (p.conn, P_ED2K, C_ACCEPTUPLOAD, Buf ());
}

void Engine::Impl::stopUpload (Peer &p, bool requeue)
{
	if (p.us == US_NONE) return;
	bool active = p.us == US_ACTIVE;
	p.us = US_NONE;
	p.upReq.clear ();
	p.upDone.clear ();
	p.upBuf.clear ();
	p.upAt = 0;
	p.waitStart = 0;
	if (!requeue) return;
	if (active && p.conn) sendPacket (p.conn, P_ED2K, C_OUTOFPARTS, Buf ());
	p.us = US_QUEUED;
	p.waitStart = now;
	p.upLast = now;
	sendRank (p);
}

void Engine::Impl::pumpUploads ()
{
	for (auto &e : peers)
	{
		Peer &p = *e.second;
		if (p.us != US_ACTIVE || !p.conn || p.conn->dead) continue;
		while (p.upAt < p.upBuf.size () && p.conn->pending () < 65536 && (!prefs.maxUp || upTok > 0))
		{
			size_t n = std::min<size_t> (10240, p.upBuf.size () - p.upAt);
			bool big = p.upB > 0xFFFFFFFFull;
			Buf b;
			b.hash (p.upHash);
			if (p.upPacked)
			{
				if (big) b.w64 (p.upA); else b.w32 ((u32) p.upA);
				b.w32 ((u32) p.upBuf.size ());
			}
			else
			{
				u64 x = p.upA + p.upAt;
				if (big) { b.w64 (x); b.w64 (x + n); } else { b.w32 ((u32) x); b.w32 ((u32) (x + n)); }
			}
			b.bytes (&p.upBuf[p.upAt], n);
			u64 o = st.overUp;
			sendPacket (p.conn, big || p.upPacked ? P_EMULE : P_ED2K, p.upPacked ? big ? (u8) M_COMPRESSED64 : (u8) M_COMPRESSED : big ? (u8) M_SENDINGPART64 : (u8) C_SENDINGPART, b);
			st.overUp = o + b.size () + 6 - n;
			p.upAt += n;
			// (ce qui compte est la donnée utile : un bloc compressé vaut sa taille d'origine)
			u64 real = p.upPacked ? (p.upB - p.upA) * n / p.upBuf.size () : n;
			upTok -= (double) n;
			p.up.add (n);
			upRate.add (n);
			p.upSent += real;
			p.upLast = now;
			st.now.up += n;
			st.all.up += n;
			if (p.hasHash) { Credit &c = credit (p); c.up += real; c.last = epoch (); }
			auto s = shared.find (p.upHash);
			if (s != shared.end ()) { s->second.up += n; s->second.k.up += n; knownDirty = true; }
			else if (PartFile *f = findFile (p.upHash)) f->m.up += n;
		}
		if (p.upAt < p.upBuf.size () || p.upReading || p.upReq.empty ()) continue;
		auto r = p.upReq.front ();
		p.upReq.pop_front ();
		p.upDone.push_back (r);
		if (p.upDone.size () > 60) p.upDone.pop_front ();
		std::string path;
		u64 size;
		PartFile *pf;
		p.upBuf.clear ();
		p.upAt = 0;
		if (!sharePath (p.upHash, path, size, &pf) || r.second > size) { stopUpload (p, false); continue; }
		int kind = kindOf (pf ? pf->m.name : path);
		bool pack = p.comp && (kind == K_DOC || kind == K_PROGRAM || kind == K_DISC || kind == K_OTHER) && extensionOf (path) != "pdf";
		p.upReading = true;
		u64 id = p.id;
		Hash h = p.upHash;
		io ([this, path, r, pack, id, h] {
			std::vector<u8> d ((size_t) (r.second - r.first));
			bool ok = ioRead (path, r.first, d.data (), d.size ()), z = false;
			if (ok && pack)
			{
				auto c = deflateAll (d.data (), d.size (), 3);
				if (!c.empty () && c.size () < d.size () * 9 / 10) { d.swap (c); z = true; }
			}
			post ([this, id, h, r, ok, z, d = std::move (d)] () mutable {
				Peer *p = findPeer (id);
				if (!p) return;
				p->upReading = false;
				if (p->us != US_ACTIVE || p->upHash != h) return;
				if (!ok) { stopUpload (*p, false); return; }
				p->upBuf.swap (d);
				p->upAt = 0;
				p->upA = r.first;
				p->upB = r.second;
				p->upPacked = z;
			});
		});
	}
}

void Engine::Impl::uploadSecond ()
{
	int active = 0, waiting = 0;
	for (auto &e : peers)
	{
		Peer &p = *e.second;
		if (p.us == US_QUEUED && now - p.upLast > 60 * MIN) p.us = US_NONE, p.waitStart = 0;
		if (p.us == US_CONNECTING && now - p.upStart > 60000) p.us = US_NONE;
		active += p.us == US_ACTIVE || p.us == US_CONNECTING;
		waiting += p.us == US_QUEUED;
	}
	int slots = prefs.slots ? prefs.slots : prefs.maxUp ? std::max (2, std::min (prefs.maxUp / 8, 12)) : std::max (4, std::min (4 + (int) (upRate.v / 60000), 14));
	for (auto &e : peers)
	{
		Peer &p = *e.second;
		if (p.us != US_ACTIVE) continue;
		bool idle = p.upReq.empty () && !p.upReading && p.upAt >= p.upBuf.size ();
		if (idle && now - p.upLast > 60000) { stopUpload (p, false); active--; }
		else if (waiting && active >= slots && (p.upSent > PART_SIZE || now - p.upStart > 60 * MIN)) { stopUpload (p, true); active--; }
	}
	while (active < slots && waiting > 0 && (now - lastSlot >= 1000 || active < 2))
	{
		Peer *best = 0;
		double bs = -1;
		for (auto &e : peers)
		{
			double s = score (*e.second);
			if (s > bs) { bs = s; best = e.second.get (); }
		}
		if (!best || bs < 0) break;
		startUpload (*best);
		active++;
		waiting--;
	}
}

// ---- les paquets ----------------------------------------------------------------------------------------------------------------------------------

void Engine::Impl::peerPacket (Conn *c, u8 proto, u8 op, Buf &b)
{
	Peer *p = c->peer;
	if (op != C_SENDINGPART && op != M_COMPRESSED && op != M_COMPRESSED64 && op != M_SENDINGPART64) st.overDown += b.size () + 6;
	if (proto == P_ED2K && op == C_HELLO)
	{
		if (b.r8 () != 16) { kill (c, "hello"); return; }
		Buf peek = b;
		Hash h = peek.rhash ();
		u32 id = peek.r32 ();
		u16 port = peek.r16 ();
		if (peek.bad || h == user) { kill (c, "hello"); return; }
		if (!p)
		{				// qui est-ce ? par l'empreinte, par l'adresse, ou celui que le serveur a prévenu
			for (auto &e : peers)
			{
				Peer &o = *e.second;
				if ((o.hasHash && o.hash == h) || (!o.lowId && o.ip == c->ip && o.port == port) ||
					(o.lowId && isLowId (id) && o.userId == id && o.srvIp == srvIp && o.ds == DS_CALLBACK)) { p = &o; break; }
			}
			if (p && p->conn && p->conn != c)
			{
				if (p->hello && (p->ds == DS_LOADING || p->us == US_ACTIVE)) { kill (c, "double"); return; }
				Conn *old = p->conn;
				old->peer = 0;
				p->conn = 0;
				p->blocks.clear ();
				if (p->file && p->ds != DS_QUEUED) p->ds = DS_IDLE;	// (à redemander par la nouvelle connexion)
				kill (old, "double");
			}
			if (!p) p = newPeer ();
			c->peer = p;
			p->conn = c;
		}
		if (!readHello (*p, b)) { kill (c, "hello"); return; }
		sendHello (*p, true);
		if (!p->emule) sendInfo (*p, false);
		ready (*p);
		return;
	}
	if (!p) { kill (c, "sans hello"); return; }
	p->seen = now;
	if (proto == P_ED2K && op == C_HELLOANSWER)
	{
		if (p->hello) return;
		if (!readHello (*p, b) || p->hash == user) { kill (c, "hello"); return; }
		if (!p->emule) sendInfo (*p, false);
		ready (*p);
		return;
	}
	PartFile *f = p->file;
	if (proto == P_ED2K) switch (op)
	{
	case C_FILENAMEANS:
		if (f && b.rhash () == f->m.hash) p->theirName = cleanText (b.rstr ());
		break;
	case C_FILESTATUS:
		if (!f || b.rhash () != f->m.hash) break;
		if (!readBits (b, f->m.size, p->parts)) { dropFile (*p, *f); break; }
		p->partsKnown = true;
		if (p->ds != DS_LOADING) decide (*p);
		break;
	case C_NOFILE:
	{
		PartFile *x = findFile (b.rhash ());
		if (x && x == f) dropFile (*p, *x);
		else if (x) p->others.erase (std::remove (p->others.begin (), p->others.end (), x->id), p->others.end ());
		break;
	}
	case C_HASHSETANS:
	{
		Hash h = b.rhash ();
		u32 n = b.r16 ();
		if (!f || h != f->m.hash) break;
		std::vector<Hash> v;
		for (u32 i = 0; i < n && !b.bad; i++) v.push_back (b.rhash ());
		if (f->m.parts.size () != ed2kPartCount (f->m.size))
		{
			if (b.bad || v.size () != ed2kPartCount (f->m.size) || hashOfParts (v) != h) { dropFile (*p, *f); break; }
			f->m.parts = v;
			f->dirty = true;
			checkParts (*f);
			for (auto &e : peers) if (e.second->file == f && e.second->ds == DS_HASHSET && e.second.get () != p && e.second->hello) decide (*e.second);
		}
		if (p->file == f && p->ds == DS_HASHSET) decide (*p);
		break;
	}
	case C_ACCEPTUPLOAD:
		if (!f || !f->running () || (p->ds != DS_QUEUED && p->ds != DS_LOADING && p->ds != DS_ASKING)) { sendPacket (c, P_ED2K, C_CANCEL, Buf ()); break; }
		if (p->ds == DS_LOADING) break;
		if (!p->partsKnown) { sendFileRequest (*p); break; }
		p->ds = DS_LOADING;
		p->lastBlock = now;
		p->rank = 0;
		requestBlocks (*p);
		break;
	case C_OUTOFPARTS:
		if (p->ds == DS_LOADING) { p->ds = DS_QUEUED; p->blocks.clear (); p->nextAsk = now + REASK; }
		break;
	case C_QUEUERANK:
		p->rank = (int) b.r32 ();
		break;
	case C_SENDINGPART:
		blockData (*p, op, b);
		break;
	// ce qu'il nous demande
	case C_REQFILENAME:
	{
		Hash h = b.rhash ();
		if (b.bad || !uploadAsked (*p, h, &b)) break;
		PartFile *mine = findFile (h);
		auto s = shared.find (h);
		Buf o;
		o.hash (h);
		o.str (mine ? mine->m.name : s->second.k.name);
		sendPacket (c, P_ED2K, C_FILENAMEANS, o);
		sendDesc (*p);
		break;
	}
	case C_SETREQFILE:
	{
		Hash h = b.rhash ();
		if (b.bad || !uploadAsked (*p, h, 0)) break;
		Buf o;
		o.hash (h);
		writeStatus (o, shared.count (h) ? 0 : findFile (h));
		sendPacket (c, P_ED2K, C_FILESTATUS, o);
		break;
	}
	case C_HASHSETREQ:
	{
		Hash h = b.rhash ();
		auto v = hashesOf (h);
		if (b.bad || v.empty ()) break;
		Buf o;
		o.hash (h);
		o.w16 ((u32) v.size ());
		for (auto &x : v) o.hash (x);
		sendPacket (c, P_ED2K, C_HASHSETANS, o);
		break;
	}
	case C_STARTUPLOAD:
		if (b.left () >= 16 && !uploadAsked (*p, b.rhash (), 0)) break;
		if (p->upFile) enqueue (*p);
		break;
	case C_CANCEL:
	case C_ENDOFDOWNLOAD:
		if (p->us == US_ACTIVE) stopUpload (*p, false);
		break;
	case C_REQUESTPARTS:
	{					// (la même demande en 32 bits)
		Hash h = b.rhash ();
		u64 a[3], e[3];
		for (u64 &x : a) x = b.r32 ();
		for (u64 &x : e) x = b.r32 ();
		if (!b.bad && p->us == US_ACTIVE) { Buf q; q.hash (h); for (u64 x : a) q.w64 (x); for (u64 x : e) q.w64 (x); peerPacket (c, P_EMULE, M_REQUESTPARTS64, q); }
		break;
	}
	case C_MESSAGE:
	{
		std::string t = cleanText (b.rstr ());
		if (b.bad || t.empty () || (prefs.messagesFriendsOnly && !friendOf (*p))) break;
		chat (*p, t.substr (0, 2000), false);
		break;
	}
	case C_ASKSHARED:
	{
		bool ok = prefs.seeShares == 0 || (prefs.seeShares == 1 && friendOf (*p));
		Buf o;
		o.w32 (0);
		u32 n = 0;
		if (ok) for (auto &s : shared)
		{
			if (n >= 2000) break;
			n++;
			o.hash (s.first);
			o.w32 (0);
			o.w16 (0);
			bool big = s.second.k.size > 0xFFFFFFFFull;
			const char *type = publishType (s.second.k.name);
			o.w32 (2 + big + (*type != 0));
			tagStr (o, FT_NAME, s.second.k.name);
			tagU32 (o, FT_SIZE, (u32) s.second.k.size);
			if (big) tagU32 (o, FT_SIZE_HI, (u32) (s.second.k.size >> 32));
			if (*type) tagStr (o, FT_TYPE, type);
		}
		o.put32 (0, n);
		sendPacket (c, P_ED2K, C_ASKSHAREDANS, o);
		break;
	}
	case C_ASKSHAREDANS: sharedAnswer (*p, b); break;
	case C_ASKDIRS: sendPacket (c, P_ED2K, C_SHAREDDENIED, Buf ()); break;
	case C_SHAREDDENIED:
		if (SearchTab *t = findTab (p->wantShared)) t->r.running = false;
		p->wantShared = 0;
		break;
	}
	else switch (op)
	{
	case M_INFO: readInfo (*p, b); sendInfo (*p, true); break;
	case M_INFOANSWER: readInfo (*p, b); break;
	case M_QUEUERANKING: p->rank = b.r16 (); break;
	case M_COMPRESSED:
	case M_COMPRESSED64:
	case M_SENDINGPART64: blockData (*p, op, b); break;
	case M_REQUESTPARTS64:
	{
		Hash h = b.rhash ();
		u64 a[3], e[3], size;
		for (u64 &x : a) x = b.r64 ();
		for (u64 &x : e) x = b.r64 ();
		std::string path;
		PartFile *pf;
		if (b.bad || p->us != US_ACTIVE || !sharePath (h, path, size, &pf)) break;
		if (p->upHash != h) { p->upHash = h; p->upReq.clear (); }
		p->upLast = now;
		for (int i = 0; i < 3; i++)
		{
			std::pair<u64, u64> r { a[i], e[i] };
			if (r.second <= r.first || r.second > size || r.second - r.first > 3 * BLOCK_SIZE) continue;
			if (std::find (p->upReq.begin (), p->upReq.end (), r) != p->upReq.end () || std::find (p->upDone.begin (), p->upDone.end (), r) != p->upDone.end ()) continue;
			if (pf)
			{
				bool ok = true;
				for (u64 x = r.first / PART_SIZE; x <= (r.second - 1) / PART_SIZE; x++) ok &= pf->partDone ((u32) x);
				if (!ok) continue;
			}
			if (p->upReq.size () < 60) p->upReq.push_back (r);
		}
		break;
	}
	case M_REQSOURCES: answerSources (*p, 0, b.rhash (), p->sx, false); break;
	case M_REQSOURCES2: { int v = b.r8 (); b.r16 (); Hash h = b.rhash (); if (!b.bad) answerSources (*p, 0, h, v, true); break; }
	case M_ANSSOURCES: readSources (*p, b, false); break;
	case M_ANSSOURCES2: readSources (*p, b, true); break;
	case M_FILEDESC:
		p->rating = std::min<int> (b.r8 (), 5);
		p->comment = cleanText (b.raw (std::min<size_t> (b.r32 (), 1000)));
		break;
	case M_PUBLICIPREQ: { Buf o; o.w32 (c->ip); sendPacket (c, P_EMULE, M_PUBLICIPANS, o); break; }
	case M_PUBLICIPANS: { u32 ip = b.r32 (); if (isGoodIp (ip, false) && !publicIp) publicIp = ip; break; }
	case M_KADFWACK: kad.fwAck (c->ip); break;
	}
}

void Engine::Impl::peerUdp (u32 ip, u16 port, u8 op, Buf &b)
{
	Peer *p = 0;
	for (auto &e : peers) if (e.second->ip == ip && e.second->udpPort == port) { p = e.second.get (); break; }
	switch (op)
	{
	case U_REASK:
	{
		Hash h = b.rhash ();
		std::string path;
		u64 size;
		PartFile *pf;
		if (b.bad) return;
		if (!sharePath (h, path, size, &pf)) { sendUdp (ip, port, P_EMULE, U_NOFILE, Buf ()); return; }
		if (!p || p->us == US_NONE || p->upHash != h)
		{
			int n = 0;
			for (auto &e : peers) n += e.second->us == US_QUEUED;
			if (n >= prefs.queueSize) sendUdp (ip, port, P_EMULE, U_QUEUEFULL, Buf ());
			return;				// (inconnu : il reviendra par TCP)
		}
		p->upLast = now;
		if (p->udpVer > 3) { Bits bits; if (readBits (b, size, bits)) p->upParts = bits; }
		Buf o;
		if (p->udpVer > 3) writeStatus (o, pf);
		o.w16 (p->us == US_QUEUED ? (u32) std::min (rankOf (*p), 65535) : 0);
		sendUdp (ip, port, P_EMULE, U_REASKACK, o);
		break;
	}
	case U_REASKACK:
		if (!p || !p->file || !p->udpTried) return;
		p->udpTried = false;
		p->seen = now;
		p->fails = 0;
		p->nextAsk = now + REASK + xorshift () % (4 * MIN);
		if (p->udpVer > 3) { Bits bits; if (readBits (b, p->file->m.size, bits)) { p->parts = bits; p->partsKnown = true; } }
		p->rank = b.r16 ();
		if (!needs (*p, *p->file)) { p->ds = DS_NONEEDED; p->nextAsk = now + 40 * MIN; if (!p->others.empty ()) swapFile (*p); }
		break;
	case U_NOFILE:
		if (p && p->file && p->udpTried) { p->udpTried = false; dropFile (*p, *p->file); }
		break;
	case U_QUEUEFULL:
		if (p && p->udpTried) { p->udpTried = false; p->queueFull = true; p->rank = 0; p->nextAsk = now + 30 * MIN; }
		break;
	}
}

// ---- la vie des clients --------------------------------------------------------------------------------------------------------------------------------

void Engine::Impl::peersSecond ()
{
	std::vector<Peer *> due;
	for (auto &e : peers)
	{
		Peer &p = *e.second;
		if (p.connecting && now - p.connectAt > 90000) p.connecting = false;
		if (!p.file) continue;
		if (p.ds == DS_LOADING)
		{
			if (now - p.lastBlock > 60000)
			{				// il ne donne plus rien
				p.blocks.clear ();
				if (p.conn) sendPacket (p.conn, P_ED2K, C_CANCEL, Buf ());
				p.ds = DS_IDLE;
				p.nextAsk = now + 3 * MIN;
			}
			continue;
		}
		if (p.ds == DS_CALLBACK && now >= p.nextAsk) { p.ds = DS_LOWID; p.nextAsk = now + 15 * MIN; if (++p.fails > 3) leave (p, true); continue; }
		if (now >= p.nextAsk && !p.connecting) due.push_back (&p);
	}
	std::sort (due.begin (), due.end (), [] (Peer *a, Peer *b) {
		int x = a->file->prio (), y = b->file->prio ();
		return x != y ? x > y : a->nextAsk < b->nextAsk;
	});
	int budget = 6;
	for (Peer *p : due)
	{
		bool tcp = !p->conn;
		if (tcp && (budget <= 0 || dialing >= 6 || (int) conns.size () + dialing >= prefs.maxConns)) { if (p->ds != DS_QUEUED || p->udpTried) continue; }
		if (tcp) budget--;
		if (p->file) askPeer (*p);
	}
	// les clients dont il n'y a plus rien à faire
	for (auto i = peers.begin (); i != peers.end ();)
	{
		Peer &p = *i->second;
		bool keep = p.file || p.us != US_NONE || p.conn || p.connecting || !p.say.empty () || p.upReading || p.bad || now - p.seen < 3 * MIN;
		for (auto &c : chats) keep |= c.peer == p.id;
		if (keep) ++i;
		else i = peers.erase (i);
	}
	if (chats.size () > 50) chats.erase (chats.begin ());
}

void Engine::Impl::chat (Peer &p, const std::string &text, bool mine)
{
	ChatRow *r = 0;
	for (auto &c : chats) if (c.peer == p.id) r = &c;
	if (!r) { chats.push_back ({}); r = &chats.back (); r->peer = p.id; }
	r->name = p.nick.empty () ? ipText (p.ip) : p.nick;
	if (!mine) r->unread = true;
	r->lines.push_back ({ epoch (), mine, text });
	if (r->lines.size () > 400) r->lines.erase (r->lines.begin ());
}

void Engine::Impl::sharedAnswer (Peer &p, Buf &b)
{
	SearchTab *t = findTab (p.wantShared);
	p.wantShared = 0;
	if (!t) return;
	for (u32 n = b.r32 (); n && !b.bad; n--)
	{
		SearchHit h;
		if (readHit (b, h)) addHit (*t, h, h.name, 1);
	}
	t->r.running = false;
	t->r.progress = 1;
	t->version++;
	if (t->hits.empty ()) log (fmt (T ("%s ne montre pas ses fichiers."), p.nick.c_str ()));
}

} // namespace edk
