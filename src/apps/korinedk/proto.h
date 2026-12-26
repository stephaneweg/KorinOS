//
// proto.h -- Korin EDK : les briques du protocole eD2k / eMule (docs/etude/KORINEDK.md) : tampon little-endian,
// étiquettes (tags), numéros des messages, MD5 et RC4 de l'obfuscation, adresses, liens ed2k://, genres de fichiers.
// Mise en œuvre à soi ; seuls les numéros et les formats échangés sont ceux du réseau.
//
// Une adresse IPv4 se garde ici comme eD2k l'écrit : a.b.c.d = a | b << 8 | c << 16 | d << 24 (sur une machine
// little-endian, c'est s_addr) ; Kad l'écrit dans l'autre sens (bswap).
//
#pragma once
#include "md4.h"
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <zlib.h>

namespace edk {

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int64_t i64;

constexpr u64 PART_SIZE = 9728000;		// une partie (9,28 Mio) : l'unité de l'empreinte et de la vérification
constexpr u32 BLOCK_SIZE = 184320;		// un bloc (180 Kio) : l'unité demandée à un client
constexpr u64 MAX_FILE = 0x4000000000ull;	// 256 Gio
constexpr u32 LOWID_LIMIT = 16777216;

enum : u8 { P_ED2K = 0xE3, P_PACKED = 0xD4, P_EMULE = 0xC5, P_KAD = 0xE4, P_KADZ = 0xE5 };

// client -> serveur, serveur -> client (TCP)
enum : u8 {
	S_LOGIN = 0x01, S_REJECT = 0x05, S_GETSERVERLIST = 0x14, S_OFFERFILES = 0x15, S_SEARCH = 0x16, S_GETSOURCES = 0x19,
	S_CALLBACK = 0x1C, S_MORERESULTS = 0x21, S_SERVERLIST = 0x32, S_SEARCHRESULT = 0x33, S_STATUS = 0x34,
	S_CALLBACKREQ = 0x35, S_CALLBACKFAIL = 0x36, S_MESSAGE = 0x38, S_IDCHANGE = 0x40, S_IDENT = 0x41,
	S_FOUNDSOURCES = 0x42, S_FOUNDSOURCES_OBFU = 0x44,
	// (UDP, port TCP + 4)
	G_SEARCH3 = 0x90, G_SEARCH2 = 0x92, G_GETSOURCES2 = 0x94, G_STATREQ = 0x96, G_STATRES = 0x97, G_SEARCH = 0x98,
	G_SEARCHRES = 0x99, G_GETSOURCES = 0x9A, G_FOUNDSOURCES = 0x9B, G_DESCREQ = 0xA2, G_DESCRES = 0xA3,
};
// client <-> client (TCP), protocole eD2k puis eMule
enum : u8 {
	C_HELLO = 0x01, C_SENDINGPART = 0x46, C_REQUESTPARTS = 0x47, C_NOFILE = 0x48, C_ENDOFDOWNLOAD = 0x49, C_ASKSHARED = 0x4A,
	C_ASKSHAREDANS = 0x4B, C_HELLOANSWER = 0x4C, C_CHANGEID = 0x4D, C_MESSAGE = 0x4E, C_SETREQFILE = 0x4F, C_FILESTATUS = 0x50,
	C_HASHSETREQ = 0x51, C_HASHSETANS = 0x52, C_STARTUPLOAD = 0x54, C_ACCEPTUPLOAD = 0x55, C_CANCEL = 0x56,
	C_OUTOFPARTS = 0x57, C_REQFILENAME = 0x58, C_FILENAMEANS = 0x59, C_QUEUERANK = 0x5C, C_ASKDIRS = 0x5D, C_SHAREDDENIED = 0x61,
	M_INFO = 0x01, M_INFOANSWER = 0x02, M_COMPRESSED = 0x40, M_QUEUERANKING = 0x60, M_FILEDESC = 0x61, M_REQSOURCES = 0x81,
	M_ANSSOURCES = 0x82, M_REQSOURCES2 = 0x83, M_ANSSOURCES2 = 0x84, M_MULTIPACKET = 0x92, M_MULTIPACKETANS = 0x93,
	M_PUBLICIPREQ = 0x97, M_PUBLICIPANS = 0x98, M_COMPRESSED64 = 0xA1, M_SENDINGPART64 = 0xA2, M_REQUESTPARTS64 = 0xA3,
	M_MULTIPACKET_EXT = 0xA4, M_FWCHECKUDP = 0xA7, M_KADFWACK = 0xA8, M_AICHFILEHASHREQ = 0x9E, M_AICHFILEHASHANS = 0x9D,
	// (UDP entre clients)
	U_REASK = 0x90, U_REASKACK = 0x91, U_NOFILE = 0x92, U_QUEUEFULL = 0x93, U_DIRECTCALLBACK = 0x95,
};
// étiquettes des fichiers
enum : u8 {
	FT_NAME = 0x01, FT_SIZE = 0x02, FT_TYPE = 0x03, FT_FORMAT = 0x04, FT_DESC = 0x0B, FT_SOURCES = 0x15, FT_COMPLETE = 0x30,
	FT_SIZE_HI = 0x3A, FT_RATING = 0xF7, FT_ARTIST = 0xD0, FT_ALBUM = 0xD1, FT_TITLE = 0xD2, FT_LENGTH = 0xD3, FT_BITRATE = 0xD4,
	FT_CODEC = 0xD5,
};

// ---- le texte -------------------------------------------------------------------------------------------------------

inline bool isUtf8 (const std::string &s)
{
	for (size_t i = 0; i < s.size ();)
	{
		u8 c = (u8) s[i];
		int n = c < 0x80 ? 0 : c >= 0xC2 && c < 0xE0 ? 1 : c >= 0xE0 && c < 0xF0 ? 2 : c >= 0xF0 && c < 0xF5 ? 3 : -1;
		if (n < 0 || i + (size_t) n >= s.size () + (n == 0)) return false;
		for (int k = 1; k <= n; k++) if (((u8) s[i + (size_t) k] & 0xC0) != 0x80) return false;
		i += (size_t) n + 1;
	}
	return true;
}
// un texte reçu : UTF-8, sinon latin-1 (les vieux clients) ; les caractères de contrôle deviennent des espaces
inline std::string cleanText (std::string s)
{
	size_t z = s.find ('\0');
	if (z != std::string::npos) s.resize (z);
	if (!isUtf8 (s))
	{
		std::string o;
		for (char ch : s)
		{
			u8 c = (u8) ch;
			if (c < 0x80) o += ch;
			else { o += (char) (0xC0 | c >> 6); o += (char) (0x80 | (c & 63)); }
		}
		s = o;
	}
	for (char &c : s) if ((u8) c < 32 && c != '\n') c = ' ';
	return s;
}
inline std::string lower (std::string s)
{
	for (size_t i = 0; i < s.size (); i++)
	{
		u8 c = (u8) s[i];
		if (c < 0x80) s[i] = (char) tolower (c);
		else if (c == 0xC3 && i + 1 < s.size ())
		{					// (À à Þ : le latin-1 en UTF-8)
			u8 d = (u8) s[i + 1];
			if (d >= 0x80 && d <= 0x9E && d != 0x97) s[i + 1] = (char) (d + 0x20);
			i++;
		}
	}
	return s;
}

// ---- le tampon -------------------------------------------------------------------------------------------------------

struct Buf
{
	std::vector<u8> d;
	size_t pos = 0;
	bool bad = false;				// une lecture a dépassé la fin

	Buf () {}
	Buf (const u8 *p, size_t n) : d (p, p + n) {}
	size_t size () const { return d.size (); }
	size_t left () const { return pos < d.size () ? d.size () - pos : 0; }
	bool ok (size_t n) const { return !bad && n <= left (); }

	void w8 (u32 v) { d.push_back ((u8) v); }
	void w16 (u32 v) { w8 (v); w8 (v >> 8); }
	void w32 (u32 v) { w16 (v); w16 (v >> 16); }
	void w64 (u64 v) { w32 ((u32) v); w32 ((u32) (v >> 32)); }
	void bytes (const void *p, size_t n) { const u8 *b = (const u8 *) p; d.insert (d.end (), b, b + n); }
	void hash (const Hash &h) { bytes (h.data (), 16); }
	void str (const std::string &s) { size_t n = std::min<size_t> (s.size (), 65535); w16 ((u32) n); bytes (s.data (), n); }
	void put16 (size_t at, u32 v) { d[at] = (u8) v; d[at + 1] = (u8) (v >> 8); }
	void put32 (size_t at, u32 v) { put16 (at, v); put16 (at + 2, v >> 16); }

	bool take (void *p, size_t n)
	{
		if (!ok (n)) { bad = true; memset (p, 0, n); return false; }
		if (n) memcpy (p, &d[pos], n);
		pos += n;
		return true;
	}
	u8 r8 () { u8 b = 0; take (&b, 1); return b; }
	u16 r16 () { u8 b[2]; take (b, 2); return (u16) (b[0] | b[1] << 8); }
	u32 r32 () { u8 b[4]; take (b, 4); return (u32) b[0] | (u32) b[1] << 8 | (u32) b[2] << 16 | (u32) b[3] << 24; }
	u64 r64 () { u64 a = r32 (); return a | (u64) r32 () << 32; }
	Hash rhash () { Hash h {}; take (h.data (), 16); return h; }
	std::string raw (size_t n)
	{
		if (!ok (n)) { bad = true; return ""; }
		std::string s (n ? (const char *) &d[pos] : "", n);
		pos += n;
		return s;
	}
	std::string rstr () { return raw (r16 ()); }
	std::string rstr32 () { return raw (r32 ()); }
};

// ---- les étiquettes --------------------------------------------------------------------------------------------------

struct Tag
{
	u8 id = 0;					// 0 : nom en toutes lettres
	std::string name;
	u8 type = 0;					// 2 texte, 3 u32, 4 réel, 8 u16, 9 u8, 11 u64, 1 empreinte, 10 octets
	std::string s;
	u64 n = 0;
	bool isStr () const { return type == 2; }
	bool isInt () const { return type == 3 || type == 8 || type == 9 || type == 11; }
};

// (ancien style, lu par tous les clients et tous les serveurs : type, longueur 1, numéro, valeur)
inline void tagStr (Buf &b, u8 id, const std::string &v) { b.w8 (2); b.w16 (1); b.w8 (id); b.str (v); }
inline void tagU32 (Buf &b, u8 id, u32 v) { b.w8 (3); b.w16 (1); b.w8 (id); b.w32 (v); }
inline void tagInt (Buf &b, u8 id, u64 v)	// (la plus petite taille : Kad)
{
	b.w8 (v < 0x100 ? 9 : v < 0x10000 ? 8 : v <= 0xFFFFFFFFu ? 3 : 11);
	b.w16 (1);
	b.w8 (id);
	if (v < 0x100) b.w8 ((u32) v);
	else if (v < 0x10000) b.w16 ((u32) v);
	else if (v <= 0xFFFFFFFFu) b.w32 ((u32) v);
	else b.w64 (v);
}

inline bool readTag (Buf &b, Tag &t)
{
	t = Tag ();
	u8 type = b.r8 ();
	if (type & 0x80) t.id = b.r8 ();
	else
	{
		std::string n = b.rstr ();
		if (n.size () == 1) t.id = (u8) n[0];
		else t.name = n;
	}
	type &= 0x7F;
	t.type = type;
	if (type >= 0x11 && type <= 0x20) { t.s = b.raw ((size_t) type - 0x10); t.type = 2; }
	else switch (type)
	{
	case 1: t.s = b.raw (16); break;
	case 2: t.s = b.rstr (); break;
	case 3: t.n = b.r32 (); break;
	case 4: { u32 v = b.r32 (); float f; memcpy (&f, &v, 4); t.n = f > 0 ? (u64) f : 0; break; }
	case 5: t.n = b.r8 (); break;
	case 6: b.raw ((size_t) b.r16 () / 8 + 1); break;
	case 7: t.s = b.rstr32 (); break;
	case 8: t.n = b.r16 (); break;
	case 9: t.n = b.r8 (); break;
	case 10: t.s = b.raw (b.r8 ()); break;
	case 11: t.n = b.r64 (); break;
	default: b.bad = true;
	}
	if (t.type == 2) t.s = cleanText (t.s);
	if (type == 10 && t.s.size () == 8) { memcpy (&t.n, t.s.data (), 8); t.type = 11; }	// (la taille en 8 octets, Kad)
	return !b.bad;
}
inline std::vector<Tag> readTags (Buf &b, u32 count)
{
	std::vector<Tag> out;
	for (u32 i = 0; i < count && i < 4096; i++)
	{
		Tag t;
		if (!readTag (b, t)) break;
		out.push_back (t);
	}
	return out;
}

// ---- zlib ------------------------------------------------------------------------------------------------------------

inline bool inflateAll (const u8 *p, size_t n, std::vector<u8> &out, size_t limit = 64u << 20, int windowBits = 15)
{
	z_stream z {};
	if (inflateInit2 (&z, windowBits) != Z_OK) return false;
	z.next_in = (Bytef *) p;
	z.avail_in = (uInt) n;
	out.clear ();
	int r = Z_OK;
	while (r == Z_OK && out.size () < limit)
	{
		size_t at = out.size ();
		out.resize (at + 65536);
		z.next_out = &out[at];
		z.avail_out = 65536;
		r = inflate (&z, Z_NO_FLUSH);
		out.resize (at + 65536 - z.avail_out);
		if (r == Z_OK && z.avail_in == 0 && z.avail_out) break;
	}
	inflateEnd (&z);
	return r == Z_STREAM_END;
}
inline std::vector<u8> deflateAll (const u8 *p, size_t n, int level = 6)
{
	uLongf m = compressBound ((uLong) n);
	std::vector<u8> out (m);
	if (compress2 (out.data (), &m, p, (uLong) n, level) != Z_OK) m = 0;
	out.resize (m);
	return out;
}

// ---- MD5 (RFC 1321) et RC4 : l'obfuscation des connexions ------------------------------------------------------------

inline Hash md5Of (const void *data, size_t n)
{
	static const u8 R[64] = { 7,12,17,22,7,12,17,22,7,12,17,22,7,12,17,22, 5,9,14,20,5,9,14,20,5,9,14,20,5,9,14,20,
		4,11,16,23,4,11,16,23,4,11,16,23,4,11,16,23, 6,10,15,21,6,10,15,21,6,10,15,21,6,10,15,21 };
	static const u32 K[64] = {
		0xd76aa478,0xe8c7b756,0x242070db,0xc1bdceee,0xf57c0faf,0x4787c62a,0xa8304613,0xfd469501,0x698098d8,0x8b44f7af,
		0xffff5bb1,0x895cd7be,0x6b901122,0xfd987193,0xa679438e,0x49b40821,0xf61e2562,0xc040b340,0x265e5a51,0xe9b6c7aa,
		0xd62f105d,0x02441453,0xd8a1e681,0xe7d3fbc8,0x21e1cde6,0xc33707d6,0xf4d50d87,0x455a14ed,0xa9e3e905,0xfcefa3f8,
		0x676f02d9,0x8d2a4c8a,0xfffa3942,0x8771f681,0x6d9d6122,0xfde5380c,0xa4beea44,0x4bdecfa9,0xf6bb4b60,0xbebfbc70,
		0x289b7ec6,0xeaa127fa,0xd4ef3085,0x04881d05,0xd9d4d039,0xe6db99e5,0x1fa27cf8,0xc4ac5665,0xf4292244,0x432aff97,
		0xab9423a7,0xfc93a039,0x655b59c3,0x8f0ccc92,0xffeff47d,0x85845dd1,0x6fa87e4f,0xfe2ce6e0,0xa3014314,0x4e0811a1,
		0xf7537e82,0xbd3af235,0x2ad7d2bb,0xeb86d391 };
	std::vector<u8> m ((const u8 *) data, (const u8 *) data + n);
	m.push_back (0x80);
	while (m.size () % 64 != 56) m.push_back (0);
	for (int i = 0; i < 8; i++) m.push_back ((u8) ((u64) n * 8 >> (8 * i)));
	u32 h[4] = { 0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476 };
	for (size_t o = 0; o < m.size (); o += 64)
	{
		u32 w[16], a = h[0], b = h[1], c = h[2], d = h[3];
		memcpy (w, &m[o], 64);
		for (u32 i = 0; i < 64; i++)
		{
			u32 f, g;
			if (i < 16) { f = (b & c) | (~b & d); g = i; }
			else if (i < 32) { f = (d & b) | (~d & c); g = (5 * i + 1) & 15; }
			else if (i < 48) { f = b ^ c ^ d; g = (3 * i + 5) & 15; }
			else { f = c ^ (b | ~d); g = (7 * i) & 15; }
			f += a + K[i] + w[g];
			a = d; d = c; c = b;
			b += f << R[i] | f >> (32 - R[i]);
		}
		h[0] += a; h[1] += b; h[2] += c; h[3] += d;
	}
	Hash r;
	memcpy (r.data (), h, 16);
	return r;
}

struct Rc4
{
	u8 s[256], x = 0, y = 0;
	void key (const Hash &k, bool skipDiscard = false)	// (TCP : les 1024 premiers octets du flot sont jetés)
	{
		x = y = 0;
		for (int i = 0; i < 256; i++) s[i] = (u8) i;
		u8 j = 0;
		for (int i = 0; i < 256; i++) { j = (u8) (j + s[i] + k[(size_t) i & 15]); std::swap (s[i], s[j]); }
		if (!skipDiscard) for (int i = 0; i < 1024; i++) next ();
	}
	u8 next ()
	{
		x++;
		y = (u8) (y + s[x]);
		std::swap (s[x], s[y]);
		return s[(u8) (s[x] + s[y])];
	}
	void crypt (u8 *p, size_t n) { while (n--) *p++ ^= next (); }
};

// ---- adresses --------------------------------------------------------------------------------------------------------

inline u32 bswap (u32 v) { return __builtin_bswap32 (v); }
inline std::string ipText (u32 ip)
{
	char b[24];
	snprintf (b, sizeof b, "%u.%u.%u.%u", ip & 255, ip >> 8 & 255, ip >> 16 & 255, ip >> 24);
	return b;
}
inline bool ipParse (const std::string &s, u32 &ip)
{
	unsigned a, b, c, d;
	char x;
	if (sscanf (s.c_str (), "%u.%u.%u.%u%c", &a, &b, &c, &d, &x) != 4 || (a | b | c | d) > 255) return false;
	ip = a | b << 8 | c << 16 | d << 24;
	return true;
}
inline bool isLowId (u32 id) { return id < LOWID_LIMIT; }
inline bool isLan (u32 ip)
{
	u32 a = ip & 255, b = ip >> 8 & 255;
	return a == 10 || a == 127 || (a == 192 && b == 168) || (a == 172 && b >= 16 && b < 32) || (a == 169 && b == 254);
}
inline bool isGoodIp (u32 ip, bool lanOk)
{
	u32 a = ip & 255;
	return ip && a && a < 224 && (lanOk || !isLan (ip));
}

// ---- les genres de fichiers (comme aMule) ----------------------------------------------------------------------------

struct Kind { const char *label, *ed2k; };		// label : traduit par l'interface ; ed2k : la valeur de FT_TYPE
enum { K_ANY, K_AUDIO, K_VIDEO, K_IMAGE, K_DOC, K_ARCHIVE, K_PROGRAM, K_DISC, K_OTHER, K_COUNT };
inline const Kind *kinds ()
{
	static const Kind k[K_COUNT] = { { "Tous", "" }, { "Audio", "Audio" }, { "Vidéo", "Video" }, { "Images", "Image" },
		{ "Documents", "Doc" }, { "Archives", "Arc" }, { "Programmes", "Pro" }, { "Images disque", "Iso" }, { "Autres", "" } };
	return k;
}
inline std::string extensionOf (const std::string &name)
{
	size_t p = name.rfind ('.');
	if (p == std::string::npos || p + 1 >= name.size () || name.size () - p > 9) return "";
	return lower (name.substr (p + 1));
}
inline int kindOf (const std::string &name)
{
	static const struct { int kind; const char *exts; } T[] = {
		{ K_AUDIO, " mp3 ogg oga flac wav m4a aac opus wma ape mpc mid midi aif aiff ac3 dts amr mod xm s3m it " },
		{ K_VIDEO, " avi mkv mp4 webm mpg mpeg mov wmv flv m4v ts vob ogv ogm divx 3gp asf rm rmvb m2ts " },
		{ K_IMAGE, " jpg jpeg png gif bmp webp svg tif tiff ico ppm pgm psd tga xcf " },
		{ K_DOC, " pdf epub txt doc docx odt rtf djvu chm mobi azw3 tex md xls xlsx ppt pptx odp ods cbr cbz html htm nfo srt " },
		{ K_ARCHIVE, " zip rar 7z gz tar bz2 xz cab z tgz ace arj lz4 zst lzh " },
		{ K_PROGRAM, " exe msi deb rpm apk appimage com bat sh run pkg jar " },
		{ K_DISC, " iso img nrg cue mdf mds toast dmg bin vmdk vdi qcow2 ccd " },
	};
	std::string e = " " + extensionOf (name) + " ";
	if (e.size () > 2) for (auto &t : T) if (strstr (t.exts, e.c_str ())) return t.kind;
	return K_OTHER;
}
// (à la publication, archives et images disque sont de type « Pro », comme eMule)
inline const char *publishType (const std::string &name)
{
	int k = kindOf (name);
	return k == K_ARCHIVE || k == K_DISC ? "Pro" : kinds ()[k].ed2k;
}

// ---- les liens ed2k:// ------------------------------------------------------------------------------------------------

struct Link
{
	enum Type { None, File, Server, ServerMet, NodesDat } type = None;
	std::string name, host, url;			// host : l'adresse ou le nom d'un serveur
	u64 size = 0;
	u16 port = 0;
	Hash hash {};
	std::vector<Hash> parts;			// |p=…| : les empreintes des parties
	std::vector<std::pair<u32, u16>> sources;	// |sources,ip:port,…|
};

inline std::string urlDecode (const std::string &s)
{
	std::string o;
	for (size_t i = 0; i < s.size (); i++)
	{
		if (s[i] == '%' && i + 2 < s.size () && isxdigit ((u8) s[i + 1]) && isxdigit ((u8) s[i + 2]))
		{
			o += (char) strtol (s.substr (i + 1, 2).c_str (), 0, 16);
			i += 2;
		}
		else o += s[i];
	}
	return o;
}
inline std::string urlEncode (const std::string &s)	// (ce qui gênerait un lien ed2k)
{
	static const char hex[] = "0123456789ABCDEF";
	std::string o;
	for (unsigned char c : s)
		if (c <= 32 || c == '|' || c == '%' || c == '"' || c == '<' || c == '>') { o += '%'; o += hex[c >> 4]; o += hex[c & 15]; }
		else o += (char) c;
	return o;
}

inline bool parseLink (std::string t, Link &out)
{
	out = Link ();
	while (!t.empty () && isspace ((u8) t.back ())) t.pop_back ();
	while (!t.empty () && isspace ((u8) t[0])) t.erase (0, 1);
	if (lower (t.substr (0, 7)) != "ed2k://") return false;
	t.erase (0, 7);
	if (t.find ('|') == std::string::npos) t = urlDecode (t);	// (des navigateurs écrivent %7C)
	std::vector<std::string> p;
	for (size_t i = 0; i <= t.size ();)
	{
		size_t b = t.find ('|', i);
		if (b == std::string::npos) b = t.size ();
		p.push_back (t.substr (i, b - i));
		i = b + 1;
	}
	if (!p.empty () && p[0].empty ()) p.erase (p.begin ());
	if (p.empty ()) return false;
	std::string kind = lower (p[0]);
	if (kind == "file" && p.size () >= 4)
	{
		out.name = cleanText (urlDecode (p[1]));
		out.size = strtoull (p[2].c_str (), 0, 10);
		if (out.name.empty () || !out.size || out.size > MAX_FILE || !fromHex (p[3], out.hash)) return false;
		for (size_t i = 4; i < p.size (); i++)
		{
			if (p[i].compare (0, 2, "p=") == 0)
			{
				std::string h = p[i].substr (2);
				for (size_t k = 0; k + 32 <= h.size (); k += 33)
				{
					Hash x;
					if (!fromHex (h.substr (k, 32), x)) { out.parts.clear (); break; }
					out.parts.push_back (x);
				}
			}
			if (p[i].compare (0, 8, "sources,") == 0)
			{
				std::string l = p[i].substr (8);
				for (size_t k = 0; k < l.size ();)
				{
					size_t c = l.find (',', k);
					if (c == std::string::npos) c = l.size ();
					std::string one = l.substr (k, c - k);
					size_t col = one.find (':');
					u32 ip;
					if (col != std::string::npos && ipParse (one.substr (0, col), ip))
						out.sources.push_back ({ ip, (u16) atoi (one.c_str () + col + 1) });
					k = c + 1;
				}
			}
		}
		out.type = Link::File;
		return true;
	}
	if (kind == "server" && p.size () >= 3)
	{
		out.host = p[1];
		out.port = (u16) atoi (p[2].c_str ());
		out.type = Link::Server;
		return out.port && !out.host.empty ();
	}
	if ((kind == "serverlist" || kind == "nodeslist") && p.size () >= 2)
	{
		out.url = urlDecode (p[1]);
		out.type = kind == "serverlist" ? Link::ServerMet : Link::NodesDat;
		return !out.url.empty ();
	}
	return false;
}
inline std::string fileLink (const std::string &name, u64 size, const Hash &h, const std::vector<Hash> *parts = 0)
{
	std::string s = "ed2k://|file|" + urlEncode (name) + "|" + std::to_string (size) + "|" + toHex (h) + "|";
	if (parts && !parts->empty ())
	{
		s += "p=";
		for (size_t i = 0; i < parts->size (); i++) s += (i ? ":" : "") + toHex ((*parts)[i]);
		s += "|";
	}
	return s + "/";
}

// ---- le découpage -----------------------------------------------------------------------------------------------------

inline u32 partCount (u64 size) { return (u32) ((size + PART_SIZE - 1) / PART_SIZE); }	// les parties qui ont des octets
inline u32 ed2kPartCount (u64 size) { return (u32) (size / PART_SIZE + 1); }		// (l'état échangé, l'empreinte)
inline u64 partEnd (u64 size, u32 p) { return std::min<u64> (size, (u64) (p + 1) * PART_SIZE); }
// l'empreinte d'un fichier : la MD4 de sa seule partie, ou la MD4 des MD4 de ses parties (une partie vide de plus quand
// la taille est un multiple exact de 9 728 000)
inline Hash hashOfParts (const std::vector<Hash> &parts)
{
	if (parts.size () == 1) return parts[0];
	Md4 m;
	for (auto &h : parts) m.update (h.data (), 16);
	return m.finish ();
}
inline bool isZero (const Hash &h) { for (u8 b : h) if (b) return false; return true; }

} // namespace edk
