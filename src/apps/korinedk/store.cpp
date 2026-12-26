//
// store.cpp -- Korin EDK : les fichiers du client : server.met (celui d'eMule), filtres d'adresses, réglages, état des
// téléchargements et des fichiers connus (texte), et l'arithmétique des plages d'octets.
//
#include "core.h"
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

namespace edk {

bool readFile (const std::string &path, std::vector<u8> &out)
{
	out.clear ();
	FILE *f = fopen (path.c_str (), "rb");
	if (!f) return false;
	std::vector<u8> b (65536);
	size_t n;
	while ((n = fread (b.data (), 1, b.size (), f)) > 0) out.insert (out.end (), b.begin (), b.begin () + (long) n);
	fclose (f);
	return true;
}

bool writeFile (const std::string &path, const void *p, size_t n)
{
	std::string t = path + ".new";
	FILE *f = fopen (t.c_str (), "wb");
	if (!f) return false;
	bool ok = fwrite (p, 1, n, f) == n;
	ok = fclose (f) == 0 && ok;
	if (!ok) { remove (t.c_str ()); return false; }
	if (::rename (t.c_str (), path.c_str ()) == 0) return true;
	remove (path.c_str ());				// (un volume qui ne remplace pas)
	return ::rename (t.c_str (), path.c_str ()) == 0;
}

void makeDirs (const std::string &dir)
{
	for (size_t i = 1; i <= dir.size (); i++)
		if (i == dir.size () || dir[i] == '/') mkdir (dir.substr (0, i).c_str (), 0777);
}

bool fileInfo (const std::string &path, u64 &size, u64 &mtime, bool &dir)
{
	struct stat s;
	if (stat (path.c_str (), &s) != 0) return false;
	size = (u64) s.st_size;
	mtime = (u64) s.st_mtime;
	dir = S_ISDIR (s.st_mode);
	return true;
}

std::string safeName (std::string n)
{
	for (char &c : n) if ((u8) c < 32 || strchr ("/\\:*?\"<>|", c)) c = '_';
	while (!n.empty () && (n.back () == '.' || n.back () == ' ')) n.pop_back ();
	while (!n.empty () && n[0] == ' ') n.erase (0, 1);
	if (n.size () > 180)
	{					// (l'extension reste ; on ne coupe pas un caractère UTF-8)
		std::string e = extensionOf (n);
		size_t k = 170;
		while (k && ((u8) n[k] & 0xC0) == 0x80) k--;
		n = n.substr (0, k) + (e.empty () ? "" : "." + e);
	}
	return n.empty () ? "fichier" : n;
}

std::vector<u8> unpackList (const std::vector<u8> &d)
{
	std::vector<u8> out;
	if (d.size () > 18 && d[0] == 0x1F && d[1] == 0x8B)
		return inflateAll (d.data (), d.size (), out, 128u << 20, 31) ? out : d;
	if (d.size () > 30 && d[0] == 'P' && d[1] == 'K' && d[2] == 3 && d[3] == 4)
	{
		Buf b (d.data (), d.size ());
		b.pos = 8;
		u32 method = b.r16 ();
		b.pos = 18;
		u32 packed = b.r32 ();
		b.r32 ();
		u32 nameLen = b.r16 (), extra = b.r16 ();
		b.pos += (size_t) nameLen + extra;
		if (b.pos >= d.size ()) return d;
		size_t left = packed && packed <= b.left () ? packed : b.left ();
		if (method == 0) return std::vector<u8> (d.begin () + (long) b.pos, d.begin () + (long) (b.pos + left));
		if (inflateAll (&d[b.pos], left, out, 128u << 20, -15)) return out;
	}
	return d;
}

// ---- server.met --------------------------------------------------------------------------------------------------------

bool parseServerMet (const std::vector<u8> &raw, std::vector<Server> &out)
{
	std::vector<u8> d = unpackList (raw);
	out.clear ();
	Buf b (d.data (), d.size ());
	u8 v = b.r8 ();
	u32 n = b.r32 ();
	if (b.bad || (v != 0x0E && v != 0xE0 && v != 0x0F) || n > 20000) return false;
	for (u32 i = 0; i < n && !b.bad; i++)
	{
		Server s;
		s.ip = b.r32 ();
		s.port = b.r16 ();
		u32 k = b.r32 ();
		if (b.bad || k > 1000) break;
		auto tags = readTags (b, k);
		if (tags.size () < k) break;
		for (auto &t : tags)
		{
			switch (t.id)
			{
			case 0x01: s.name = t.s; break;
			case 0x0B: s.desc = t.s; break;
			case 0x0C: s.ping = (u32) t.n; break;
			case 0x0D: s.fails = (u32) t.n; break;
			case 0x0E: s.prio = t.n == 1 ? PR_HIGH : t.n == 2 ? PR_LOW : PR_NORMAL; break;
			case 0x85: s.host = t.s; break;
			case 0x87: s.maxUsers = (u32) t.n; break;
			case 0x88: s.soft = (u32) t.n; break;
			case 0x89: s.hard = (u32) t.n; break;
			case 0x91: if (t.isStr ()) s.version = t.s; break;
			case 0x92: s.udpFlags = (u32) t.n; break;
			case 0x93: s.auxPorts = t.s; break;
			case 0x94: s.lowIds = (u32) t.n; break;
			case 0:
				if (t.name == "users") s.users = (u32) t.n;
				if (t.name == "files") s.files = (u32) t.n;
				if (t.name == "korin.static") s.fixed = t.n != 0;
			}
		}
		if (s.port && (s.ip || !s.host.empty ())) out.push_back (s);
	}
	return !out.empty () || n == 0;
}

std::vector<u8> buildServerMet (const std::vector<Server> &v)
{
	Buf b;
	b.w8 (0xE0);
	b.w32 ((u32) v.size ());
	for (auto &s : v)
	{
		b.w32 (s.ip);
		b.w16 (s.port);
		Buf t;
		u32 n = 0;
		auto str = [&] (u8 id, const std::string &x) { if (!x.empty ()) { tagStr (t, id, x); n++; } };
		auto num = [&] (u8 id, u32 x) { if (x) { tagU32 (t, id, x); n++; } };
		auto named = [&] (const char *name, u32 x) { if (x) { t.w8 (3); t.str (name); t.w32 (x); n++; } };
		str (0x01, s.name);
		str (0x0B, s.desc);
		str (0x85, s.host);
		str (0x91, s.version);
		str (0x93, s.auxPorts);
		num (0x0C, s.ping);
		num (0x0D, s.fails);
		num (0x0E, s.prio == PR_HIGH ? 1 : s.prio == PR_LOW ? 2 : 0);
		num (0x87, s.maxUsers);
		num (0x88, s.soft);
		num (0x89, s.hard);
		num (0x92, s.udpFlags);
		num (0x94, s.lowIds);
		named ("users", s.users);
		named ("files", s.files);
		named ("korin.static", s.fixed);
		b.w32 (n);
		b.bytes (t.d.data (), t.size ());
	}
	return b.d;
}

// ---- les filtres d'adresses : ipfilter.dat (« a - b , niveau , nom ») et .p2p (« nom:a-b ») -----------------------------

std::vector<IpRange> parseFilter (const std::vector<u8> &raw)
{
	std::vector<u8> d = unpackList (raw);
	std::vector<IpRange> v;
	auto addr = [] (const char *&p, const char *e, u32 &out) {
		u32 r = 0;
		for (int i = 0; i < 4; i++)
		{
			if (p >= e || !isdigit ((u8) *p)) return false;
			u32 n = 0;
			while (p < e && isdigit ((u8) *p)) n = n * 10 + (u32) (*p++ - '0');
			if (n > 255) return false;
			r = r << 8 | n;
			if (i < 3) { if (p >= e || *p != '.') return false; p++; }
		}
		out = r;
		return true;
	};
	const char *p = (const char *) d.data (), *end = p + d.size ();
	while (p < end)
	{
		const char *e = (const char *) memchr (p, '\n', (size_t) (end - p));
		if (!e) e = end;
		const char *q = p;
		p = e + 1;
		while (q < e && *q == ' ') q++;
		if (q >= e || *q == '#') continue;
		if (!isdigit ((u8) *q))
		{				// (.p2p : après le dernier « : »)
			const char *c = e;
			while (c > q && c[-1] != ':') c--;
			q = c;
		}
		IpRange r;
		if (!addr (q, e, r.a)) continue;
		while (q < e && (*q == ' ' || *q == '-')) q++;
		if (!addr (q, e, r.b) || r.b < r.a) continue;
		while (q < e && (*q == ' ' || *q == ',')) q++;
		if (q < e && isdigit ((u8) *q) && atoi (std::string (q, std::min<size_t> (6, (size_t) (e - q))).c_str ()) >= 127) continue;
		v.push_back (r);
	}
	std::sort (v.begin (), v.end (), [] (const IpRange &x, const IpRange &y) { return x.a < y.a; });
	std::vector<IpRange> out;
	for (auto &r : v)
		if (!out.empty () && r.a <= out.back ().b) out.back ().b = std::max (out.back ().b, r.b);
		else out.push_back (r);
	return out;
}

// ---- les plages d'octets ------------------------------------------------------------------------------------------------

void rangeCut (Ranges &r, u64 a, u64 b)
{
	Ranges o;
	for (auto &x : r)
	{
		if (x.second <= a || x.first >= b) { o.push_back (x); continue; }
		if (x.first < a) o.push_back ({ x.first, a });
		if (x.second > b) o.push_back ({ b, x.second });
	}
	r.swap (o);
}
void rangeAdd (Ranges &r, u64 a, u64 b)
{
	if (a >= b) return;
	Ranges o;
	bool in = false;
	for (auto &x : r)
	{
		if (x.second < a) o.push_back (x);
		else if (x.first > b)
		{
			if (!in) { o.push_back ({ a, b }); in = true; }
			o.push_back (x);
		}
		else { a = std::min (a, x.first); b = std::max (b, x.second); }
	}
	if (!in) o.push_back ({ a, b });
	r.swap (o);
}
u64 rangeSum (const Ranges &r)
{
	u64 n = 0;
	for (auto &x : r) n += x.second - x.first;
	return n;
}

// ---- le texte « clé=valeur » ----------------------------------------------------------------------------------------------

static std::string oneLine (std::string s) { for (char &c : s) if (c == '\n' || c == '\r' || c == '\t') c = ' '; return s; }

std::string iniGet (const std::string &t, const char *key)
{
	std::string k = std::string (key) + "=";
	for (size_t i = 0; i < t.size ();)
	{
		size_t e = t.find ('\n', i);
		if (e == std::string::npos) e = t.size ();
		if (t.compare (i, k.size (), k) == 0)
		{
			std::string v = t.substr (i + k.size (), e - i - k.size ());
			if (!v.empty () && v.back () == '\r') v.pop_back ();
			return v;
		}
		i = e + 1;
	}
	return "";
}
static u64 num (const std::string &t, const char *key) { return strtoull (iniGet (t, key).c_str (), 0, 10); }

std::string joinHashes (const std::vector<Hash> &v)
{
	std::string s;
	for (auto &h : v) s += (s.empty () ? "" : ",") + toHex (h);
	return s;
}
std::vector<Hash> splitHashes (const std::string &s)
{
	std::vector<Hash> v;
	for (size_t i = 0; i + 32 <= s.size (); i += 33)
	{
		Hash h;
		if (!fromHex (s.substr (i, 32), h)) break;
		v.push_back (h);
	}
	return v;
}

// ---- l'état d'un téléchargement ---------------------------------------------------------------------------------------------

std::string partMetaText (const PartMeta &m)
{
	std::string s = "KORINEDK-MET-2\nname=" + oneLine (m.name) + "\nhash=" + toHex (m.hash);
	auto n = [&] (const char *k, u64 v) { s += "\n" + std::string (k) + "=" + std::to_string (v); };
	n ("size", m.size);
	n ("state", (u64) m.state);
	n ("prio", (u64) m.prio);
	n ("cat", (u64) m.cat);
	n ("preview", m.preview);
	n ("added", m.added);
	n ("transferred", m.transferred);
	n ("uploaded", m.up);
	n ("lastrecv", m.lastRecv);
	n ("lastcomplete", m.lastComplete);
	n ("corrupt", m.corrupt);
	n ("gained", m.gained);
	s += "\ngaps=";
	for (size_t i = 0; i < m.gaps.size (); i++) s += (i ? "," : "") + std::to_string (m.gaps[i].first) + "-" + std::to_string (m.gaps[i].second);
	s += "\nverified=";
	for (u8 v : m.verified) s += v ? '1' : '0';
	s += "\nhashset=" + joinHashes (m.parts) + "\nsources=";
	for (size_t i = 0; i < m.sources.size (); i++) s += (i ? "," : "") + ipText (m.sources[i].first) + ":" + std::to_string (m.sources[i].second);
	return s + "\n";
}

bool parsePartMeta (const std::string &t, PartMeta &m)
{
	m = PartMeta ();
	bool v1 = t.compare (0, 14, "KORINEDK-MET-1") == 0;
	if (!v1 && t.compare (0, 14, "KORINEDK-MET-2") != 0) return false;
	m.name = iniGet (t, "name");
	m.size = num (t, "size");
	if (!m.size || m.size > MAX_FILE || !fromHex (iniGet (t, "hash"), m.hash)) return false;
	m.parts = splitHashes (iniGet (t, "hashset"));
	std::string s = iniGet (t, "sources");
	for (size_t i = 0; i < s.size ();)
	{
		size_t e = s.find (',', i);
		if (e == std::string::npos) e = s.size ();
		std::string one = s.substr (i, e - i);
		size_t c = one.find (':');
		u32 ip;
		if (c != std::string::npos && ipParse (one.substr (0, c), ip)) m.sources.push_back ({ ip, (u16) atoi (one.c_str () + c + 1) });
		i = e + 1;
	}
	if (v1)
	{					// le prototype : un caractère par bloc de 180 Kio
		std::string b = iniGet (t, "blocks");
		for (size_t i = 0; i < (m.size + BLOCK_SIZE - 1) / BLOCK_SIZE; i++)
			if (i >= b.size () || b[i] != '1') rangeAdd (m.gaps, i * BLOCK_SIZE, std::min<u64> (m.size, (i + 1) * (u64) BLOCK_SIZE));
		m.state = FS_PAUSED;
		return true;
	}
	m.state = (int) num (t, "state");
	if (m.state < FS_WAITING || m.state > FS_ERROR || m.state == FS_RUNNING || m.state == FS_COMPLETING || m.state == FS_ERROR) m.state = FS_WAITING;
	m.prio = (int) std::min<u64> (num (t, "prio"), PR_AUTO);
	m.cat = (int) num (t, "cat");
	m.preview = num (t, "preview") != 0;
	m.added = num (t, "added");
	m.transferred = num (t, "transferred");
	m.up = num (t, "uploaded");
	m.lastRecv = num (t, "lastrecv");
	m.lastComplete = num (t, "lastcomplete");
	m.corrupt = num (t, "corrupt");
	m.gained = num (t, "gained");
	s = iniGet (t, "gaps");
	for (const char *p = s.c_str (); *p;)
	{
		char *e;
		u64 a = strtoull (p, &e, 10);
		if (*e != '-') break;
		u64 b = strtoull (e + 1, &e, 10);
		rangeAdd (m.gaps, std::min (a, m.size), std::min (b, m.size));
		p = *e == ',' ? e + 1 : e;
		if (*e && *e != ',') break;
	}
	for (char c : iniGet (t, "verified")) m.verified.push_back (c == '1');
	return true;
}

// ---- les fichiers connus : une ligne chacun, champs séparés par des tabulations --------------------------------------------

std::string knownText (const std::vector<KnownFile> &v)
{
	std::string s = "KORINEDK-KNOWN-1\n";
	for (auto &k : v)
		s += toHex (k.hash) + "\t" + std::to_string (k.size) + "\t" + std::to_string (k.mtime) + "\t" + std::to_string (k.prio) + "\t" +
			std::to_string (k.up) + "\t" + std::to_string (k.reqs) + "\t" + std::to_string (k.accepts) + "\t" + std::to_string (k.rating) + "\t" +
			oneLine (k.path) + "\t" + oneLine (k.comment) + "\t" + joinHashes (k.parts) + "\n";
	return s;
}
std::vector<KnownFile> parseKnown (const std::string &t)
{
	std::vector<KnownFile> v;
	size_t i = t.find ('\n');
	if (t.compare (0, 16, "KORINEDK-KNOWN-1") != 0 || i == std::string::npos) return v;
	for (i++; i < t.size ();)
	{
		size_t e = t.find ('\n', i);
		if (e == std::string::npos) e = t.size ();
		std::vector<std::string> f;
		for (size_t k = i; k <= e;)
		{
			size_t q = std::min (t.find ('\t', k), e);
			f.push_back (t.substr (k, q - k));
			k = q + 1;
		}
		i = e + 1;
		KnownFile k;
		if (f.size () < 11 || !fromHex (f[0], k.hash)) continue;
		k.size = strtoull (f[1].c_str (), 0, 10);
		k.mtime = strtoull (f[2].c_str (), 0, 10);
		k.prio = std::max (0, std::min (atoi (f[3].c_str ()), (int) PR_AUTO));
		k.up = strtoull (f[4].c_str (), 0, 10);
		k.reqs = (u32) atoi (f[5].c_str ());
		k.accepts = (u32) atoi (f[6].c_str ());
		k.rating = atoi (f[7].c_str ());
		k.path = f[8];
		k.comment = f[9];
		k.parts = splitHashes (f[10]);
		k.name = k.path.substr (k.path.rfind ('/') + 1);
		if (!k.path.empty () && !k.parts.empty ()) v.push_back (k);
	}
	return v;
}

// ---- les réglages ------------------------------------------------------------------------------------------------------------

struct Field { const char *key; int Prefs::*i; bool Prefs::*b; std::string Prefs::*s; };
static const Field FIELDS[] = {
	{ "nick", 0, 0, &Prefs::nick }, { "tcp", &Prefs::tcpPort, 0, 0 }, { "udp", &Prefs::udpPort, 0, 0 },
	{ "maxdown", &Prefs::maxDown, 0, 0 }, { "maxup", &Prefs::maxUp, 0, 0 }, { "maxconns", &Prefs::maxConns, 0, 0 },
	{ "maxsources", &Prefs::maxSources, 0, 0 }, { "slots", &Prefs::slots, 0, 0 }, { "queue", &Prefs::queueSize, 0, 0 },
	{ "incoming", 0, 0, &Prefs::incoming }, { "temp", 0, 0, &Prefs::temp },
	{ "ed2k", 0, &Prefs::ed2k, 0 }, { "kad", 0, &Prefs::kad, 0 }, { "autoconnect", 0, &Prefs::autoConnect, 0 },
	{ "reconnect", 0, &Prefs::reconnect, 0 }, { "upnp", 0, &Prefs::upnp, 0 },
	{ "serversfromserver", 0, &Prefs::serversFromServer, 0 }, { "removedead", 0, &Prefs::removeDead, 0 },
	{ "updateservers", 0, &Prefs::updateServers, 0 }, { "deadtries", &Prefs::deadTries, 0, 0 },
	{ "filterlan", 0, &Prefs::filterLan, 0 }, { "ipfilter", 0, &Prefs::ipFilter, 0 }, { "obfuscate", 0, &Prefs::obfuscate, 0 },
	{ "addpaused", 0, &Prefs::addPaused, 0 }, { "previewfirst", 0, &Prefs::previewFirst, 0 },
	{ "nextpaused", 0, &Prefs::nextPaused, 0 }, { "autoclear", 0, &Prefs::autoClear, 0 }, { "seeshares", &Prefs::seeShares, 0, 0 },
	{ "messagesfriends", 0, &Prefs::messagesFriendsOnly, 0 }, { "serverurl", 0, 0, &Prefs::serverUrl },
	{ "nodesurl", 0, 0, &Prefs::nodesUrl }, { "filterurl", 0, 0, &Prefs::filterUrl },
};

std::string prefsText (const Prefs &p)
{
	std::string s = "# Korin EDK : les réglages\n";
	for (auto &f : FIELDS)
		s += std::string (f.key) + "=" + (f.i ? std::to_string (p.*f.i) : f.b ? (p.*f.b ? "1" : "0") : oneLine (p.*f.s)) + "\n";
	for (auto &d : p.shared) s += "share=" + oneLine (d) + "\n";
	for (auto &c : p.cats) s += "category=" + oneLine (c.name) + "\t" + oneLine (c.folder) + "\t" + std::to_string (c.color) + "\n";
	return s;
}

void parsePrefs (const std::string &t, Prefs &p)
{
	for (size_t i = 0; i < t.size ();)
	{
		size_t e = t.find ('\n', i);
		if (e == std::string::npos) e = t.size ();
		std::string l = t.substr (i, e - i);
		i = e + 1;
		size_t q = l.find ('=');
		if (q == std::string::npos || l[0] == '#') continue;
		std::string k = l.substr (0, q), v = l.substr (q + 1);
		for (auto &f : FIELDS) if (k == f.key)
		{
			if (f.i) p.*f.i = atoi (v.c_str ());
			else if (f.b) p.*f.b = v == "1";
			else p.*f.s = v;
		}
		if (k == "share" && !v.empty ()) p.shared.push_back (v);
		if (k == "category")
		{
			Category c;
			size_t a = v.find ('\t'), b = a == std::string::npos ? a : v.find ('\t', a + 1);
			c.name = v.substr (0, a);
			if (b != std::string::npos) { c.folder = v.substr (a + 1, b - a - 1); c.color = (u32) strtoul (v.c_str () + b + 1, 0, 10); }
			if (!c.name.empty ()) p.cats.push_back (c);
		}
	}
	auto lim = [] (int &v, int a, int b) { v = std::max (a, std::min (b, v)); };
	lim (p.tcpPort, 1, 65535);
	lim (p.udpPort, 1, 65535);
	lim (p.maxDown, 0, 1000000);
	lim (p.maxUp, 0, 1000000);
	lim (p.maxConns, 5, 50);
	lim (p.maxSources, 10, 2000);
	lim (p.slots, 0, 30);
	lim (p.queueSize, 10, 5000);
	lim (p.deadTries, 1, 50);
	lim (p.seeShares, 0, 2);
}

} // namespace edk
