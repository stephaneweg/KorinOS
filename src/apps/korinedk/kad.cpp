//
// kad.cpp -- Korin EDK : Kad (voir kad.h). La recherche est itérative : on demande aux contacts les plus proches de la
// cible des contacts encore plus proches ; quand plus rien ne se rapproche, l'action (chercher, publier) va à ceux qui
// ont répondu. Les paquets partent obfusqués (RC4) dès qu'on connaît la clé ou l'identifiant du nœud, comme eMule.
//
#include "kad.h"
#include <ctime>
#include <random>

namespace edk {

enum : u8 {
	K_BOOT_REQ = 0x01, K_BOOT_RES = 0x09, K_HELLO_REQ = 0x11, K_HELLO_RES = 0x19, K_REQ = 0x21, K_HELLO_ACK = 0x22, K_RES = 0x29,
	K_SEARCH_KEY = 0x33, K_SEARCH_SRC = 0x34, K_SEARCH_NOTES = 0x35, K_SEARCH_RES1 = 0x38, K_SEARCH_NOTES_RES1 = 0x3A,
	K_SEARCH_RES = 0x3B, K_PUB_KEY = 0x43, K_PUB_SRC = 0x44, K_PUB_NOTES = 0x45, K_PUB_RES = 0x4B, K_PUB_ACK = 0x4C,
	K_FW_REQ = 0x50, K_FW2_REQ = 0x53, K_FW_RES = 0x58, K_FW_ACK = 0x59, K_PING = 0x60, K_PONG = 0x61,
};
enum : u8 {
	KT_RATING = 0xF7, KT_BUDDY = 0xF8, KT_SRVPORT = 0xFA, KT_SRVIP = 0xFB, KT_UPORT = 0xFC, KT_PORT = 0xFD, KT_IP = 0xFE,
	KT_STYPE = 0xFF, KT_MISC = 0xF2, KT_CRYPT = 0xF3,
};
static const u32 SYNC_UDP = 0x395F2EC1;
static const u32 TOLERANCE = 16777216;			// (la distance au-delà de laquelle un nœud ne garde rien)
static const u8 KAD_VERSION = 8;

static u32 rnd32 ()
{
	static std::mt19937 g (std::random_device {} () ^ (u32) time (0));
	return g ();
}
static Hash rndHash ()
{
	Hash h;
	for (auto &b : h) b = (u8) rnd32 ();
	return h;
}
static Hash dist (const Hash &a, const Hash &b)
{
	Hash r;
	for (size_t i = 0; i < 16; i++) r[i] = a[i] ^ b[i];
	return r;
}
static u32 top32 (const Hash &h) { return (u32) h[0] << 24 | (u32) h[1] << 16 | (u32) h[2] << 8 | h[3]; }

void kadPut (Buf &b, const Hash &h)
{
	for (size_t i = 0; i < 16; i += 4) for (size_t k = 0; k < 4; k++) b.w8 (h[i + 3 - k]);
}
Hash kadGet (Buf &b)
{
	Hash w = b.rhash (), h;
	for (size_t i = 0; i < 16; i++) h[i] = w[(i & ~(size_t) 3) + 3 - (i & 3)];
	return h;
}

static const char KAD_SEP[] = " ()[]{}<>,._-!?:;\\/\"\t\n\r";
std::vector<std::string> Kad::words (const std::string &name)
{
	std::vector<std::string> out;
	std::string w, n = lower (name);
	for (size_t i = 0; i <= n.size (); i++)
	{
		if (i < n.size () && !strchr (KAD_SEP, n[i])) { w += n[i]; continue; }
		if (w.size () >= 3 && std::find (out.begin (), out.end (), w) == out.end ()) out.push_back (w);
		w.clear ();
	}
	// (l'extension n'est pas un mot clé : elle serait commune à trop de fichiers)
	std::string e = extensionOf (name);
	if (out.size () > 1 && e.size () == 3 && out.back () == e) out.pop_back ();
	return out;
}

// ---- la table des contacts -------------------------------------------------------------------------------------------
//
// Les zones : les 5 premiers bits de la distance pour les nœuds lointains (32 zones), puis la longueur du préfixe commun.

int Kad::zone (const Hash &h) const
{
	Hash d = dist (h, id);
	int p = 0;
	while (p < 128 && !(d[(size_t) p / 8] >> (7 - p % 8) & 1)) p++;
	return p < 5 ? d[0] >> 3 : 32 + p;
}

bool Kad::add (KadContact c, bool heard)
{
	if (c.id == id || isZero (c.id) || c.ver < 2 || !c.udp || !isGoodIp (c.ip, lanOk) || (c.udp == 53 && c.ver < 6)) return false;
	if (env.filtered && env.filtered (c.ip)) return false;
	auto it = m_contacts.find (c.id);
	if (it != m_contacts.end ())
	{
		KadContact &o = it->second;
		if (!heard) return true;
		if (o.ip != c.ip && o.key && o.key != c.key) return false;	// (un identifiant volé)
		o.ip = c.ip; o.udp = c.udp; o.tcp = c.tcp; o.ver = c.ver;
		if (c.key) o.key = c.key;
		o.verified |= c.verified;
		o.seen = m_now;
		o.fails = 0;
		return true;
	}
	int z = zone (c.id);
	if (m_buckets[z] >= 10)
	{					// (plein : on remplace un muet, jamais un contact qui répond)
		auto worst = m_contacts.end ();
		for (auto i = m_contacts.begin (); i != m_contacts.end (); ++i)
			if (zone (i->first) == z && i->second.fails && (worst == m_contacts.end () || i->second.fails > worst->second.fails)) worst = i;
		if (worst == m_contacts.end ()) return false;
		drop (worst->first);
	}
	if (heard) c.seen = m_now;
	c.asked = 0;
	m_contacts[c.id] = c;
	m_buckets[z]++;
	return true;
}

void Kad::drop (const Hash &h)
{
	Hash k = h;
	if (m_contacts.erase (k)) m_buckets[zone (k)]--;
}

std::vector<KadContact> Kad::closest (const Hash &target, size_t n) const
{
	std::vector<std::pair<Hash, const KadContact *>> v;
	for (auto &e : m_contacts) if (e.second.fails < 2) v.push_back ({ dist (e.first, target), &e.second });
	if (v.size () > n)
	{
		std::partial_sort (v.begin (), v.begin () + (long) n, v.end ());
		v.resize (n);
	}
	else std::sort (v.begin (), v.end ());
	std::vector<KadContact> out;
	for (auto &e : v) out.push_back (*e.second);
	return out;
}

std::vector<KadContact> Kad::contacts () const
{
	std::vector<KadContact> out;
	for (auto &e : m_contacts) out.push_back (e.second);
	return out;
}

u64 Kad::users () const
{
	// les nœuds les plus proches de nous disent la densité : 2^128 / distance du n-ième, fois n
	auto v = closest (id, 12);
	if (v.size () < 12) return 0;
	double d = (double) top32 (dist (v.back ().id, id)) + 1;
	return (u64) (4294967296.0 / d * 12);
}

int Kad::loadNodes (const std::vector<u8> &file)
{
	Buf b (file.data (), file.size ());
	u32 n = b.r32 (), ver = 0;
	if (n == 0)
	{
		ver = b.r32 ();
		if (ver < 1 || ver > 3) return -1;
		if (ver == 3 && b.r32 () == 1)
		{					// (une liste d'amorçage seule)
			n = b.r32 ();
			ver = 1;
		}
		else n = b.r32 ();
	}
	if (b.bad || (u64) n * 25 > b.left ()) return -1;
	int added = 0;
	std::vector<KadContact> seeds;
	for (u32 i = 0; i < n && !b.bad; i++)
	{
		KadContact c;
		c.id = kadGet (b);
		c.ip = bswap (b.r32 ());
		c.udp = b.r16 ();
		c.tcp = b.r16 ();
		c.ver = b.r8 ();
		if (ver >= 2)
		{
			c.key = b.r32 ();
			b.r32 ();
			c.verified = b.r8 () != 0;
		}
		if (b.bad) break;
		if (c.ver >= 2 && add (c, false)) added++;
		if (c.ver >= 2 && isGoodIp (c.ip, lanOk)) seeds.push_back (c);
	}
	std::shuffle (seeds.begin (), seeds.end (), std::mt19937 (rnd32 ()));
	for (size_t i = 0; i < seeds.size () && i < 30; i++) m_boot.push_back ({ seeds[i].ip, seeds[i].udp });
	return added;
}

std::vector<u8> Kad::saveNodes () const
{
	std::vector<const KadContact *> v;
	for (auto &e : m_contacts) if (e.second.seen || e.second.verified) v.push_back (&e.second);
	if (v.size () < 20) { v.clear (); for (auto &e : m_contacts) v.push_back (&e.second); }
	Buf b;
	b.w32 (0);
	b.w32 (2);
	b.w32 ((u32) v.size ());
	for (auto c : v)
	{
		kadPut (b, c->id);
		b.w32 (bswap (c->ip));
		b.w16 (c->udp);
		b.w16 (c->tcp);
		b.w8 (c->ver);
		b.w32 (c->key);
		b.w32 (0);
		b.w8 (c->verified);
	}
	return b.d;
}

// ---- les paquets ------------------------------------------------------------------------------------------------------

u32 Kad::verifyKey (u32 ip) const
{
	Buf b;
	b.w32 (bswap (ip));
	b.w32 (udpKey);
	Hash h = md5Of (b.d.data (), 8);
	Buf r (h.data (), 16);
	u32 v = r.r32 ();
	v ^= r.r32 ();
	v ^= r.r32 ();
	v ^= r.r32 ();
	return v % 0xFFFFFFFEu + 1;
}

void Kad::send (u8 op, const Buf &body, u32 ip, u16 port, const Hash *to, u32 key)
{
	std::vector<u8> p { P_KAD, op };
	if (body.size () > 200)
	{
		auto z = deflateAll (body.d.data (), body.size ());
		if (!z.empty () && z.size () + 4 < body.size ()) { p[0] = P_KADZ; p.insert (p.end (), z.begin (), z.end ()); }
		else p.insert (p.end (), body.d.begin (), body.d.end ());
	}
	else p.insert (p.end (), body.d.begin (), body.d.end ());
	sentPackets++;
	if (!key && (!to || isZero (*to))) { env.send (ip, port, p); return; }
	Buf k;
	bool byKey = !to || isZero (*to);
	if (byKey) k.w32 (key);
	else kadPut (k, *to);
	u16 salt = (u16) rnd32 ();
	k.w16 (salt);
	Rc4 c;
	c.key (md5Of (k.d.data (), k.size ()), true);
	u8 mark;
	do mark = (u8) ((rnd32 () & 0xFC) | (byKey ? 2 : 0));
	while (mark == P_EMULE || mark == P_KADZ || mark == P_KAD || mark == 0xA3 || mark == 0xB2 || mark == P_PACKED);
	Buf o;
	o.w32 (SYNC_UDP);
	o.w8 (0);
	o.w32 (key);
	o.w32 (verifyKey (ip));
	o.bytes (p.data (), p.size ());
	c.crypt (o.d.data (), o.size ());
	Buf out;
	out.w8 (mark);
	out.w16 (salt);
	out.bytes (o.d.data (), o.size ());
	env.send (ip, port, out.d);
}

void Kad::packet (u32 ip, u16 port, const u8 *p, size_t n)
{
	if (!running || n < 2) return;
	std::vector<u8> v (p, p + n);
	u32 recvKey = 0, senderKey = 0;
	if (v[0] != P_KAD && v[0] != P_KADZ)
	{
		if (n <= 16) return;
		bool okd = false;
		int first = (v[0] & 3) == 2 ? 1 : 0;
		for (int t = 0; t < 2 && !okd; t++)
		{
			Buf k;
			if ((t ^ first) == 0) kadPut (k, id);
			else k.w32 (verifyKey (ip));
			k.bytes (&v[1], 2);
			Rc4 c;
			c.key (md5Of (k.d.data (), k.size ()), true);
			std::vector<u8> w (v.begin () + 3, v.end ());
			c.crypt (w.data (), w.size ());
			Buf b (w.data (), w.size ());
			if (b.r32 () != SYNC_UDP) continue;
			b.r8 ();
			size_t pad = w[4];
			b.raw (pad);
			recvKey = b.r32 ();
			senderKey = b.r32 ();
			if (b.bad || b.left () < 2) return;
			v.assign (w.begin () + (long) b.pos, w.end ());
			okd = true;
		}
		if (!okd || (v[0] != P_KAD && v[0] != P_KADZ)) return;
	}
	if (env.filtered && env.filtered (ip)) return;
	auto &f = m_flood[ip];				// (60 paquets par minute et par adresse au plus ; plus sur le réseau local)
	if (m_now - f.first > 60000) f = { m_now, 0 };
	if (++f.second > (isLan (ip) ? 6000 : 60)) return;
	Buf b;
	if (v[0] == P_KADZ) { if (!inflateAll (&v[2], v.size () - 2, b.d, 1u << 20)) return; }
	else b.d.assign (v.begin () + 2, v.end ());
	recvPackets++;
	m_lastRecv = m_now;
	handle (v[1], b, ip, port, recvKey && recvKey == verifyKey (ip), senderKey);
}

void Kad::hello (u8 op, u32 ip, u16 port, const Hash *to, u32 key, bool ack)
{
	Buf b;
	kadPut (b, id);
	b.w16 (tcpPort);
	b.w8 (KAD_VERSION);
	b.w8 (1 + (ack ? 1 : 0));
	tagInt (b, KT_UPORT, udpPort);
	if (ack) tagInt (b, KT_MISC, 4);
	send (op, b, ip, port, to, key);
}

void Kad::bootstrap (u32 ip, u16 port)
{
	if (running && ip && port) send (K_BOOT_REQ, Buf (), ip, port, 0, 0);
}

void Kad::handle (u8 op, Buf &b, u32 ip, u16 port, bool validKey, u32 senderKey)
{
	auto readContacts = [&] (u32 n) {
		std::vector<KadContact> v;
		for (u32 i = 0; i < n; i++)
		{
			KadContact c;
			c.id = kadGet (b);
			c.ip = bswap (b.r32 ());
			c.udp = b.r16 ();
			c.tcp = b.r16 ();
			c.ver = b.r8 ();
			if (b.bad) break;
			v.push_back (c);
		}
		return v;
	};
	auto writeContacts = [&] (Buf &o, const std::vector<KadContact> &v) {
		for (auto &c : v)
		{
			kadPut (o, c.id);
			o.w32 (bswap (c.ip));
			o.w16 (c.udp);
			o.w16 (c.tcp);
			o.w8 (c.ver);
		}
	};
	auto tooFar = [&] (const Hash &target) { return top32 (dist (target, id)) > TOLERANCE && !isLan (ip); };
	switch (op)
	{
	case K_BOOT_REQ:
	{
		auto v = closest (rndHash (), 20);
		Buf o;
		kadPut (o, id);
		o.w16 (tcpPort);
		o.w8 (KAD_VERSION);
		o.w16 ((u32) v.size ());
		writeContacts (o, v);
		send (K_BOOT_RES, o, ip, port, 0, senderKey);
		break;
	}
	case K_BOOT_RES:
	{
		KadContact me;
		me.id = kadGet (b);
		me.ip = ip;
		me.udp = port;
		me.tcp = b.r16 ();
		me.ver = b.r8 ();
		me.key = senderKey;
		me.verified = validKey;
		u32 n = b.r16 ();
		if (b.bad) return;
		add (me, true);
		for (auto &c : readContacts (n)) add (c, false);
		m_nextLookup = std::min (m_nextLookup, m_now + 1000);
		break;
	}
	case K_HELLO_REQ:
	case K_HELLO_RES:
	{
		KadContact c;
		c.id = kadGet (b);
		c.ip = ip;
		c.udp = port;
		c.tcp = b.r16 ();
		c.ver = b.r8 ();
		c.key = senderKey;
		c.verified = validKey;
		u32 misc = 0;
		for (auto &t : readTags (b, b.r8 ()))
			if (t.id == KT_UPORT && t.n) c.udp = (u16) t.n;
			else if (t.id == KT_MISC) misc = (u32) t.n;
		if (b.bad || c.ver < 2) return;
		bool added = !(misc & 1) && add (c, true);
		if (op == K_HELLO_REQ) hello (K_HELLO_RES, ip, port, c.ver >= 6 ? &c.id : 0, senderKey, added && !validKey && c.ver >= 8);
		else if (misc & 4 && senderKey)
		{
			Buf o;
			kadPut (o, id);
			o.w8 (0);
			send (K_HELLO_ACK, o, ip, port, 0, senderKey);
		}
		if (m_fwAcks < 2 && m_fwAsked < 8 && !m_fwIps.count (ip) && c.ver >= 2)
		{					// (demande à ce nœud s'il peut joindre notre port TCP)
			m_fwAsked++;
			m_fwIps.insert (ip);
			Buf o;
			o.w16 (tcpPort);
			if (c.ver > 6) { kadPut (o, user); o.w8 (3); }
			send (c.ver > 6 ? K_FW2_REQ : K_FW_REQ, o, ip, port, 0, senderKey);
		}
		break;
	}
	case K_HELLO_ACK:
	{
		auto it = m_contacts.find (kadGet (b));
		if (validKey && it != m_contacts.end () && it->second.ip == ip) it->second.verified = true;
		break;
	}
	case K_REQ:
	{
		u32 type = b.r8 () & 31;
		Hash target = kadGet (b), me = kadGet (b);
		if (b.bad || !type || me != id) return;
		auto v = closest (target, type);
		Buf o;
		kadPut (o, target);
		o.w8 ((u32) v.size ());
		writeContacts (o, v);
		send (K_RES, o, ip, port, 0, senderKey);
		break;
	}
	case K_RES:
	{
		Hash target = kadGet (b);
		auto v = readContacts (b.r8 ());
		for (auto &e : m_contacts) if (e.second.ip == ip && e.second.udp == port)
		{
			e.second.seen = m_now;
			e.second.fails = 0;
			if (senderKey) e.second.key = senderKey;
			break;
		}
		for (auto &e : m_searches)
		{
			Search &s = e.second;
			if (s.target != target) continue;
			for (auto &k : s.cands) if (k.second.c.ip == ip && k.second.c.udp == port && k.second.state != 2)
			{
				k.second.state = 2;
				if (senderKey) k.second.c.key = senderKey;
			}
			for (auto &c : v)
			{
				if (c.id == id || c.ver < 2 || !isGoodIp (c.ip, lanOk) || (env.filtered && env.filtered (c.ip))) continue;
				bool same = false;		// (une adresse, un seul identifiant dans une recherche)
				for (auto &k : s.cands) if (k.second.c.ip == c.ip && k.second.c.udp == c.udp) { same = true; break; }
				if (same) continue;
				auto known = m_contacts.find (c.id);
				if (known != m_contacts.end ()) c.key = known->second.key;
				s.cands[dist (c.id, target)].c = c;
				s.lastNew = m_now;
			}
		}
		for (auto &c : v) add (c, false);
		break;
	}
	case K_SEARCH_RES:
		kadGet (b);				// (le nœud qui répond)
		results (b);
		break;
	case K_SEARCH_RES1:
	case K_SEARCH_NOTES_RES1:
		results (b);
		break;
	case K_SEARCH_KEY:
	{
		Hash target = kadGet (b);
		u32 from = b.r16 ();
		if (!b.bad) sendEntries (m_words, target, ip, port, senderKey, from & 0x7FFF, 0, from & 0x8000 ? &b : 0);
		break;
	}
	case K_SEARCH_SRC:
	{
		Hash target = kadGet (b);
		u32 from = b.r16 ();
		u64 size = b.r64 ();
		if (!b.bad) sendEntries (m_sources, target, ip, port, senderKey, from & 0x7FFF, size, 0);
		break;
	}
	case K_SEARCH_NOTES:
	{
		Hash target = kadGet (b);
		u64 size = b.r64 ();
		if (!b.bad) sendEntries (m_notes, target, ip, port, senderKey, 0, size, 0);
		break;
	}
	case K_PUB_KEY:
	case K_PUB_SRC:
	case K_PUB_NOTES:
	{
		Hash target = kadGet (b);
		if (tooFar (target)) return;
		u32 n = op == K_PUB_KEY ? b.r16 () : 1;
		for (u32 i = 0; i < n && i < 200 && !b.bad; i++)
		{
			Entry e;
			e.id = kadGet (b);
			e.ip = ip;
			e.udp = port;
			u32 k = b.r8 ();
			Buf o;
			bool isSource = false, hasUdp = false;
			for (auto &t : readTags (b, k))
			{
				if (t.id == FT_NAME && op != K_PUB_SRC) e.name = t.s;
				if (t.id == FT_SIZE) e.size = t.n;
				if (t.id == KT_STYPE)
				{
					if (isSource) continue;
					isSource = true;
					tagInt (o, KT_IP, bswap (ip));
					e.tagCount++;
				}
				if (t.id == KT_UPORT) hasUdp = true;
				if (!t.id) continue;
				if (t.isStr ()) tagStr (o, t.id, t.s);
				else if (t.isInt ()) tagInt (o, t.id, t.n);
				else continue;
				e.tagCount++;
			}
			if (b.bad) return;
			if (op == K_PUB_SRC && !hasUdp) { tagInt (o, KT_UPORT, port); e.tagCount++; }
			e.tags = o.d;
			if (op == K_PUB_KEY && !e.name.empty () && e.size)
			{
				e.until = m_now + 24ull * 3600000;
				storeEntry (m_words, 3000, 500, target, e);
			}
			else if (op == K_PUB_SRC && isSource)
			{
				e.until = m_now + 5ull * 3600000;
				storeEntry (m_sources, 3000, 200, target, e);
			}
			else if (op == K_PUB_NOTES)
			{
				e.until = m_now + 24ull * 3600000;
				storeEntry (m_notes, 500, 50, target, e);
			}
		}
		Buf o;
		kadPut (o, target);
		o.w8 ((u32) std::min<size_t> (100, (m_words.size () + m_sources.size ()) / 60));
		send (K_PUB_RES, o, ip, port, 0, senderKey);
		break;
	}
	case K_PUB_RES:
	{
		Hash target = kadGet (b);
		for (auto &e : m_searches) if (e.second.target == target && e.second.type >= STORE_FILE) e.second.hits++;
		b.r8 ();
		if (b.left () && b.r8 () & 1 && senderKey) send (K_PUB_ACK, Buf (), ip, port, 0, senderKey);
		break;
	}
	case K_FW_REQ:
	case K_FW2_REQ:
	{
		u16 tcp = b.r16 ();
		Hash u {};
		u8 opt = 0;
		if (op == K_FW2_REQ) { u = kadGet (b); opt = b.r8 (); }
		if (b.bad || !tcp) return;
		if (env.fwCheck) env.fwCheck (ip, tcp, u, opt);
		Buf o;
		o.w32 (bswap (ip));
		send (K_FW_RES, o, ip, port, 0, senderKey);
		break;
	}
	case K_FW_RES:
		if (m_fwIps.count (ip) && b.left () >= 4 && env.onPublicIp) env.onPublicIp (bswap (b.r32 ()));
		break;
	case K_FW_ACK:
		fwAck (ip);
		break;
	case K_PING:
	{
		Buf o;
		o.w16 (port);
		send (K_PONG, o, ip, port, 0, senderKey);
		break;
	}
	}
}

// ---- l'index que l'on garde pour les autres ----------------------------------------------------------------------------

void Kad::storeEntry (Index &ix, size_t maxTargets, size_t maxEach, const Hash &target, const Entry &e)
{
	auto it = ix.find (target);
	if (it == ix.end ())
	{
		if (ix.size () >= maxTargets) return;
		it = ix.emplace (target, std::map<Hash, Entry> ()).first;
	}
	if (it->second.size () >= maxEach && !it->second.count (e.id)) return;
	it->second[e.id] = e;
}

// une expression de recherche appliquée à un nom et une taille (les étiquettes inconnues sont acceptées)
static bool matches (Buf &b, const std::string &name, u64 size, int depth)
{
	if (depth > 24 || b.bad) { b.bad = true; return false; }
	switch (b.r8 ())
	{
	case 0:
	{
		u8 o = b.r8 ();
		bool l = matches (b, name, size, depth + 1), r = matches (b, name, size, depth + 1);
		return o == 0 ? l && r : o == 1 ? l || r : l && !r;
	}
	case 1:
	{
		for (auto &w : Kad::words (cleanText (b.rstr ()) + " ")) if (name.find (w) == std::string::npos) return false;
		return true;
	}
	case 2:
	{
		std::string v = lower (cleanText (b.rstr ())), t = b.rstr ();
		if (t.size () == 1 && (u8) t[0] == FT_TYPE) return lower (publishType (name)) == v;
		if (t.size () == 1 && (u8) t[0] == FT_FORMAT) return extensionOf (name) == v;
		return true;
	}
	case 3:
	case 8:
	{
		b.pos--;
		u64 v = b.r8 () == 3 ? b.r32 () : b.r64 ();
		u8 o = b.r8 ();
		std::string t = b.rstr ();
		if (t.size () != 1 || (u8) t[0] != FT_SIZE) return true;
		return o == 0 ? size == v : o == 1 ? size > v : o == 2 ? size < v : o == 3 ? size >= v : o == 4 ? size <= v : size != v;
	}
	}
	b.bad = true;
	return false;
}

void Kad::sendEntries (Index &ix, const Hash &target, u32 ip, u16 port, u32 key, u32 from, u64 size, Buf *expr)
{
	auto it = ix.find (target);
	if (it == ix.end ()) return;
	Buf o;
	u32 n = 0, sent = 0;
	auto flush = [&] {
		if (!n) return;
		o.put16 (32, n);
		send (K_SEARCH_RES, o, ip, port, 0, key);
		n = 0;
	};
	for (auto &e : it->second)
	{
		if (size && e.second.size && e.second.size != size) continue;
		if (expr)
		{
			Buf x = *expr;
			if (!matches (x, lower (e.second.name), e.second.size, 0) || x.bad) continue;
		}
		if (from) { from--; continue; }
		if (sent++ >= 300) break;
		if (!n) { o = Buf (); kadPut (o, id); kadPut (o, target); o.w16 (0); }
		kadPut (o, e.first);
		o.w8 ((u32) e.second.tagCount);
		o.bytes (e.second.tags.data (), e.second.tags.size ());
		if (++n == 50 || o.size () > 6000) flush ();
	}
	flush ();
}

// ---- les recherches ----------------------------------------------------------------------------------------------------

int Kad::begin (SType t, const Hash &target)
{
	if (!running) return 0;
	for (auto &e : m_searches) if (e.second.target == target && e.second.type == t) return 0;
	Search s;
	s.id = m_nextId++;
	s.type = t;
	s.target = target;
	s.born = s.lastNew = m_now;
	for (auto &c : closest (target, 50)) s.cands[dist (c.id, target)].c = c;
	if (s.cands.empty ()) return 0;
	int i = s.id;
	m_searches[i] = s;
	return i;
}

int Kad::searchWords (const std::string &word, const std::vector<u8> &expr)
{
	int i = begin (WORD, md4Of (word.data (), word.size ()));
	if (i) m_searches[i].expr = expr;
	return i;
}
void Kad::searchSources (const Hash &file, u64 size) { int i = begin (FILE_, file); if (i) m_searches[i].size = size; }
void Kad::searchNotes (const Hash &file, u64 size) { int i = begin (NOTES, file); if (i) m_searches[i].size = size; }
void Kad::publishSource (const Hash &file, u64 size, u32 complete)
{
	int i = begin (STORE_FILE, file);
	if (i) { m_searches[i].size = size; m_searches[i].complete = complete; }
}
void Kad::publishWord (const std::string &word, const std::vector<KadPublish> &files)
{
	int i = begin (STORE_WORD, md4Of (word.data (), word.size ()));
	if (i) m_searches[i].files = files;
}
void Kad::publishNote (const Hash &file, const std::string &name, u64 size, const std::string &comment, int rating)
{
	int i = begin (STORE_NOTE, file);
	if (!i) return;
	Search &s = m_searches[i];
	s.name = name; s.size = size; s.comment = comment; s.rating = rating;
}
void Kad::cancel (int search) { m_searches.erase (search); }

void Kad::act (Search &s, Cand &k)
{
	const KadContact &c = k.c;
	k.acted = true;
	s.acted++;
	Buf b;
	kadPut (b, s.target);
	switch (s.type)
	{
	case NODE: return;
	case WORD:
		b.w16 (s.expr.empty () ? 0 : 0x8000);
		b.bytes (s.expr.data (), s.expr.size ());
		sendTo (K_SEARCH_KEY, b, c);
		break;
	case FILE_:
		b.w16 (0);
		b.w64 (s.size);
		sendTo (K_SEARCH_SRC, b, c);
		break;
	case NOTES:
		b.w64 (s.size);
		sendTo (K_SEARCH_NOTES, b, c);
		break;
	case STORE_FILE:
		kadPut (b, user);
		b.w8 (5);
		tagInt (b, KT_STYPE, s.size > 0xFFFFFFFFu ? 4 : 1);
		tagInt (b, KT_PORT, tcpPort);
		tagInt (b, KT_UPORT, udpPort);
		tagInt (b, FT_SIZE, s.size);
		tagInt (b, KT_CRYPT, 3);
		sendTo (K_PUB_SRC, b, c);
		break;
	case STORE_WORD:
		for (size_t i = 0; i < s.files.size () && i < 150;)
		{
			Buf o = b;
			size_t at = o.size ();
			u32 n = 0;
			o.w16 (0);
			for (; i < s.files.size () && n < 50 && o.size () < 6000; i++, n++)
			{
				const KadPublish &f = s.files[i];
				const char *type = publishType (f.name);
				kadPut (o, f.hash);
				o.w8 (*type ? 4 : 3);
				tagStr (o, FT_NAME, f.name);
				tagInt (o, FT_SIZE, f.size);
				tagInt (o, FT_SOURCES, f.complete);
				if (*type) tagStr (o, FT_TYPE, type);
			}
			o.put16 (at, n);
			sendTo (K_PUB_KEY, o, c);
		}
		break;
	case STORE_NOTE:
		kadPut (b, id);
		b.w8 (2 + (s.rating > 0) + !s.comment.empty ());
		tagStr (b, FT_NAME, s.name);
		if (s.rating > 0) tagInt (b, KT_RATING, (u64) s.rating);
		if (!s.comment.empty ()) tagStr (b, FT_DESC, s.comment);
		tagInt (b, FT_SIZE, s.size);
		sendTo (K_PUB_NOTES, b, c);
		break;
	}
}

void Kad::step (Search &s)
{
	int pending = 0, seen = 0;
	bool open = false;
	// on regarde les 12 plus proches qui ne sont pas muets
	for (auto &e : s.cands)
	{
		Cand &k = e.second;
		if (k.state == 1 && m_now - k.at > 5000)
		{
			k.state = 3;
			auto it = m_contacts.find (k.c.id);
			if (it != m_contacts.end ()) it->second.fails++;
		}
		if (k.state == 3) continue;
		if (++seen > 12) break;
		if (k.state == 1) { pending++; open = true; continue; }
		if (k.state != 0) continue;
		open = true;
		if (pending >= 4) continue;
		Buf b;
		b.w8 (s.type == NODE ? 11 : s.type >= STORE_FILE ? 4 : 2);
		kadPut (b, s.target);
		kadPut (b, k.c.id);
		sendTo (K_REQ, b, k.c);
		k.state = 1;
		k.at = m_now;
		pending++;
	}
	// l'action : à ceux qui ont répondu, dès que rien ne se rapproche plus (ou au bout de 3 s sans nouveau)
	if (s.type != NODE && (!open || m_now - s.lastNew > 3000))
	{
		int budget = 3;
		for (auto &e : s.cands)
		{
			Cand &k = e.second;
			if (s.acted >= 12 || !budget) break;
			if (k.state != 2 || k.acted) continue;
			if (top32 (e.first) > TOLERANCE && !isLan (k.c.ip)) break;
			act (s, k);
			budget--;
		}
	}
}

void Kad::results (Buf &b)
{
	Hash target = kadGet (b);
	u32 n = b.r16 ();
	Search *s = 0;
	for (auto &e : m_searches) if (e.second.target == target && e.second.type < STORE_FILE && e.second.type != NODE) s = &e.second;
	if (!s) return;
	for (u32 i = 0; i < n && !b.bad; i++)
	{
		Hash who = kadGet (b);
		auto tags = readTags (b, b.r8 ());
		if (b.bad) break;
		s->hits++;
		if (s->type == WORD)
		{
			KadFileHit h;
			h.hash = who;
			for (auto &t : tags) switch (t.id)
			{
			case FT_NAME: h.name = t.s; break;
			case FT_SIZE: h.size = t.n; break;
			case FT_SOURCES: h.sources = (u32) t.n; break;
			case FT_TYPE: h.type = t.s; break;
			case FT_RATING: h.rating = (int) t.n; break;
			}
			if (!h.name.empty () && h.size && env.onFile) env.onFile (s->id, h);
		}
		else if (s->type == FILE_)
		{
			KadSourceHit h;
			h.user = who;
			for (auto &t : tags) switch (t.id)
			{
			case KT_STYPE: h.type = (int) t.n; break;
			case KT_IP: h.ip = bswap ((u32) t.n); break;
			case KT_PORT: h.tcp = (u16) t.n; break;
			case KT_UPORT: h.udp = (u16) t.n; break;
			case KT_SRVIP: h.buddyIp = (u32) t.n; break;
			case KT_SRVPORT: h.buddyPort = (u16) t.n; break;
			case KT_BUDDY: fromHex (t.s, h.buddy); break;
			case KT_CRYPT: h.crypt = (u8) t.n; break;
			}
			if (h.type && h.type != 2 && env.onSource) env.onSource (target, h);
		}
		else
		{
			KadNote h;
			for (auto &t : tags)
				if (t.id == FT_NAME) h.name = t.s;
				else if (t.id == FT_DESC) h.comment = t.s;
				else if (t.id == KT_RATING) h.rating = (int) t.n;
			if ((h.rating || !h.comment.empty ()) && env.onNote) env.onNote (target, h);
		}
	}
}

// ---- la vie du nœud ------------------------------------------------------------------------------------------------------

void Kad::start ()
{
	running = true;
	m_fwAcks = m_fwAsked = 0;
	m_fwIps.clear ();
	m_lastRecv = 0;
	m_nextHello = m_nextBoot = m_nextClean = 0;
	m_nextLookup = m_now + 5000;
}

void Kad::stop ()
{
	running = false;
	auto v = m_searches;
	m_searches.clear ();
	for (auto &e : v) if (env.onDone) env.onDone (e.first);
}

void Kad::tick (u64 now)
{
	m_now = now;
	if (!running) return;
	if (now >= m_nextBoot)
	{
		m_nextBoot = now + (connected () ? 10000 : 500);
		size_t alive = 0;
		for (auto &e : m_contacts) alive += e.second.seen != 0;
		if (alive < 40 && !m_boot.empty ())
		{
			bootstrap (m_boot.front ().first, m_boot.front ().second);
			m_boot.pop_front ();
		}
		else if (alive < 5 && !m_contacts.empty ())
		{
			auto v = closest (rndHash (), 1);
			if (!v.empty ()) bootstrap (v[0].ip, v[0].udp);
		}
	}
	if (now >= m_nextHello)
	{					// un salut à celui qu'on n'a pas entendu depuis le plus longtemps
		m_nextHello = now + 400;
		KadContact *o = 0;
		for (auto &e : m_contacts)
		{
			KadContact &c = e.second;
			u64 wait = !c.seen ? 20000 : c.fails ? 30000 : 40 * 60000;
			if (std::max (c.asked, c.seen) + wait > now && (c.asked || c.seen)) continue;
			if (!o || std::max (c.asked, c.seen) < std::max (o->asked, o->seen)) o = &c;
		}
		if (o)
		{
			if (o->fails >= 3) drop (o->id);
			else
			{
				if (o->asked && o->asked > o->seen) o->fails++;
				else if (!o->seen) o->fails = std::max (o->fails, 1);
				o->asked = now;
				Hash h = o->id;
				hello (K_HELLO_REQ, o->ip, o->udp, o->ver >= 6 ? &h : 0, o->key, false);
			}
		}
	}
	if (now >= m_nextLookup)
	{					// soi-même d'abord, puis une cible au hasard : la table se remplit
		static int turn;
		m_nextLookup = now + (m_contacts.size () < 200 ? 15000 : 10 * 60000);
		begin (NODE, turn++ % 3 ? rndHash () : id);
	}
	std::vector<int> done;
	for (auto &e : m_searches)
	{
		Search &s = e.second;
		u64 life = s.type == NODE ? 20000 : s.type >= STORE_FILE ? 60000 : 45000;
		if (now - s.born > life || (s.type == WORD && s.hits >= 600) || (s.acted >= 12 && now - s.born > 12000 && now - s.lastNew > 8000))
			done.push_back (e.first);
		else step (s);
	}
	for (int i : done) { m_searches.erase (i); if (env.onDone) env.onDone (i); }
	if (now >= m_nextClean)
	{
		m_nextClean = now + 60000;
		for (Index *ix : { &m_words, &m_sources, &m_notes })
			for (auto i = ix->begin (); i != ix->end ();)
			{
				for (auto k = i->second.begin (); k != i->second.end ();) if (k->second.until < now) k = i->second.erase (k); else ++k;
				if (i->second.empty ()) i = ix->erase (i); else ++i;
			}
		m_flood.clear ();
	}
}

} // namespace edk
