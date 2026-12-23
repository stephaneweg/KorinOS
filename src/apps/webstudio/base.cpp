//
// base.cpp -- chaines, chemins, fichiers (base.h)
//
#include "base.h"
#include <algorithm>
#include <dirent.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

namespace ws {

Str lower (Str s) { for (char &c : s) if (c >= 'A' && c <= 'Z') c += 32; return s; }
Str trim (const Str &s)
{
	size_t a = 0, b = s.size ();
	while (a < b && blank (s[a])) a++;
	while (b > a && blank (s[b - 1])) b--;
	return s.substr (a, b - a);
}
bool begins (const Str &s, const char *w) { return s.compare (0, strlen (w), w) == 0; }
bool ends (const Str &s, const char *w) { size_t n = strlen (w); return s.size () >= n && s.compare (s.size () - n, n, w) == 0; }
bool has (const Str &s, const char *w) { return s.find (w) != Str::npos; }
bool same (const Str &a, const char *b) { return strcasecmp (a.c_str (), b) == 0; }
Strs split (const Str &s, char c)
{
	Strs v;
	size_t a = 0;
	for (;;)
	{
		size_t b = s.find (c, a);
		if (b == Str::npos) { v.push_back (s.substr (a)); return v; }
		v.push_back (s.substr (a, b - a));
		a = b + 1;
	}
}
Str replaced (Str s, const Str &from, const Str &to)
{
	if (from.empty ()) return s;
	for (size_t k = 0; (k = s.find (from, k)) != Str::npos; k += to.size ()) s.replace (k, from.size (), to);
	return s;
}
Str num (long long n) { return std::to_string (n); }
Str fmt (const char *f, ...)
{
	va_list a, b;
	va_start (a, f);
	va_copy (b, a);
	int n = vsnprintf (0, 0, f, a);
	va_end (a);
	Str s ((size_t) (n > 0 ? n : 0), 0);
	if (n > 0) vsnprintf (&s[0], (size_t) n + 1, f, b);
	va_end (b);
	return s;
}
Str size_text (long long n)
{
	if (n < 1024) return fmt ("%lld o", n);
	Str s = n < 1024 * 1024 ? (n < 10240 ? fmt ("%.1f Ko", n / 1024.0) : fmt ("%.0f Ko", n / 1024.0))
		: n < 1024LL * 1024 * 1024 ? fmt ("%.1f Mo", n / 1048576.0) : fmt ("%.2f Go", n / 1073741824.0);
	return replaced (s, ".", ",");
}
Str fold (const Str &s)
{
	// U+00C0..U+00FF et U+0100..U+017F : la lettre de base
	static const char L1[] = "aaaaaaaceeeeiiiidnooooo*ouuuuypsaaaaaaaceeeeiiiidnooooo/ouuuuypy";
	Str o;
	for (size_t i = 0; i < s.size (); i++)
	{
		unsigned char c = (unsigned char) s[i];
		if (c == 0xC3 && i + 1 < s.size ()) { unsigned d = (unsigned char) s[++i] & 0x3F; o += L1[d]; continue; }
		if (c == 0xC5 && i + 1 < s.size () && ((unsigned char) s[i + 1] == 0x92 || (unsigned char) s[i + 1] == 0x93)) { o += "oe"; i++; continue; }
		if (c == 0xE2 && i + 2 < s.size () && (unsigned char) s[i + 1] == 0x80 && ((unsigned char) s[i + 2] == 0x99)) { o += '\''; i += 2; continue; }
		o += c >= 'A' && c <= 'Z' ? (char) (c + 32) : (char) c;
	}
	return o;
}
bool ident_char (unsigned char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c >= 0x80; }

// ---- chemins -------------------------------------------------------------------------------------------------------------------
Str join (const Str &a, const Str &b)
{
	if (a.empty ()) return b;
	if (b.empty ()) return a;
	return a.back () == '/' ? a + b : a + "/" + b;
}
Str base_name (const Str &p) { size_t k = p.rfind ('/'); return k == Str::npos ? p : p.substr (k + 1); }
Str dir_name (const Str &p) { size_t k = p.rfind ('/'); return k == Str::npos ? Str () : p.substr (0, k); }
Str ext_of (const Str &p)
{
	Str b = base_name (p);
	size_t k = b.rfind ('.');
	return k == Str::npos ? Str () : lower (b.substr (k + 1));
}
Str url_encode (const Str &p)
{
	Str o;
	for (unsigned char c : p)
		if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || strchr ("-_.~/!$&'()*+,;=:@", c)) o += (char) c;
		else o += fmt ("%%%02X", c);
	return o;
}
static int hex (char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }
Str url_decode (const Str &p)
{
	Str o;
	for (size_t i = 0; i < p.size (); i++)
		if (p[i] == '%' && i + 2 < p.size () && hex (p[i + 1]) >= 0 && hex (p[i + 2]) >= 0) { o += (char) (hex (p[i + 1]) * 16 + hex (p[i + 2])); i += 2; }
		else o += p[i];
	return o;
}
bool relative_ok (const Str &p)
{
	if (p.empty () || p[0] == '/') return false;
	for (unsigned char c : p) if (c < 32 || strchr ("\\:*?\"<>|", c)) return false;
	for (const Str &s : split (p, '/')) if (s.empty () || s == "." || s == "..") return false;
	return true;
}

// ---- fichiers ------------------------------------------------------------------------------------------------------------------
bool exists (const Str &p) { struct stat st; return stat (p.c_str (), &st) == 0; }
bool is_dir (const Str &p) { struct stat st; return stat (p.c_str (), &st) == 0 && S_ISDIR (st.st_mode); }
long long file_size (const Str &p) { struct stat st; return stat (p.c_str (), &st) == 0 ? (long long) st.st_size : -1; }
long long file_time (const Str &p) { struct stat st; return stat (p.c_str (), &st) == 0 ? (long long) st.st_mtime : -1; }
bool read_all (const Str &p, Str &out)
{
	out.clear ();
	FILE *f = fopen (p.c_str (), "rb");
	if (!f) return false;
	char b[16384];
	for (size_t n; (n = fread (b, 1, sizeof b, f)) > 0; ) out.append (b, n);
	bool ok = !ferror (f);
	fclose (f);
	return ok;
}
bool make_dirs (const Str &p)
{
	for (size_t k = 1; k < p.size (); k++) if (p[k] == '/') mkdir (p.substr (0, k).c_str (), 0755);
	mkdir (p.c_str (), 0755);
	return is_dir (p);
}
bool write_all (const Str &p, const Str &data)
{
	Str d = dir_name (p), t = p + ".ws-new";
	if (!d.empty () && !is_dir (d) && !make_dirs (d)) return false;
	struct stat st;
	bool was = stat (p.c_str (), &st) == 0;
	FILE *f = fopen (t.c_str (), "wb");
	if (!f) return false;
	bool ok = fwrite (data.data (), 1, data.size (), f) == data.size ();
	ok = fflush (f) == 0 && ok;
	ok = fclose (f) == 0 && ok;
	if (ok && was) chmod (t.c_str (), st.st_mode & 0777);
	if (ok) ok = rename (t.c_str (), p.c_str ()) == 0;
	if (!ok) unlink (t.c_str ());
	return ok;
}
bool remove_tree (const Str &p)
{
	struct stat st;
	if (lstat (p.c_str (), &st) != 0) return false;
	if (!S_ISDIR (st.st_mode)) { chmod (p.c_str (), 0644); return unlink (p.c_str ()) == 0; }
	Strs v;
	if (DIR *d = opendir (p.c_str ()))
	{
		while (struct dirent *e = readdir (d)) { Str n = e->d_name; if (n != "." && n != "..") v.push_back (join (p, n)); }
		closedir (d);
	}
	bool ok = true;
	for (const Str &c : v) ok = remove_tree (c) && ok;
	return rmdir (p.c_str ()) == 0 && ok;
}
static bool among (const Str &e, const char *list)			// « html htm css »
{
	size_t n = e.size ();
	for (const char *p = list; n && *p; )
	{
		const char *q = p + strcspn (p, " ");
		if ((size_t) (q - p) == n && !strncmp (p, e.c_str (), n)) return true;
		p = *q ? q + 1 : q;
	}
	return false;
}
bool is_text (const Str &n)
{
	Str b = lower (base_name (n));
	return b == ".htaccess" || b == "robots.txt" || b == "license" || b == "readme" || b == ".gitignore" ||
		among (ext_of (n), "html htm xhtml css js mjs cjs json jsonc xml svg txt md php inc cs cshtml razor ts jsx tsx ini csv tsv map webmanifest sql yml yaml toml sh py rss atom htaccess log vtt");
}
bool is_page (const Str &n) { return among (ext_of (n), "html htm xhtml php cshtml razor"); }
bool is_image (const Str &n) { return among (ext_of (n), "png jpg jpeg gif webp svg avif bmp ico"); }
bool is_database (const Str &n) { return among (ext_of (n), "db sqlite sqlite3 db3"); }

static unsigned be16 (const unsigned char *p) { return (unsigned) p[0] << 8 | p[1]; }
static unsigned le16 (const unsigned char *p) { return (unsigned) p[1] << 8 | p[0]; }
static unsigned be32 (const unsigned char *p) { return be16 (p) << 16 | be16 (p + 2); }
static int svg_len (const Str &s, const char *key)
{
	size_t k = s.find (Str (" ") + key + "=");
	if (k == Str::npos) return 0;
	k += strlen (key) + 2;
	if (k >= s.size () || (s[k] != '"' && s[k] != '\'')) return 0;
	size_t e = s.find (s[k], k + 1);
	if (e == Str::npos || s.substr (k, e - k).find ('%') != Str::npos) return 0;
	return atoi (s.c_str () + k + 1);
}
bool image_size (const Str &path, int *w, int *h)
{
	*w = *h = 0;
	FILE *f = fopen (path.c_str (), "rb");
	if (!f) return false;
	std::vector<unsigned char> b (65536);
	size_t n = fread (b.data (), 1, b.size (), f);
	const unsigned char *p = b.data ();
	bool ok = false;
	if (n > 24 && !memcmp (p, "\x89PNG\r\n\x1a\n", 8)) { *w = (int) be32 (p + 16); *h = (int) be32 (p + 20); ok = true; }
	else if (n > 10 && !memcmp (p, "GIF8", 4)) { *w = (int) le16 (p + 6); *h = (int) le16 (p + 8); ok = true; }
	else if (n > 30 && !memcmp (p, "RIFF", 4) && !memcmp (p + 8, "WEBP", 4))
	{
		if (!memcmp (p + 12, "VP8X", 4)) { *w = 1 + (p[24] | p[25] << 8 | p[26] << 16); *h = 1 + (p[27] | p[28] << 8 | p[29] << 16); ok = true; }
		else if (!memcmp (p + 12, "VP8L", 4)) { unsigned v = p[21] | p[22] << 8 | p[23] << 16 | (unsigned) p[24] << 24; *w = 1 + (int) (v & 0x3FFF); *h = 1 + (int) (v >> 14 & 0x3FFF); ok = true; }
		else if (!memcmp (p + 12, "VP8 ", 4)) { *w = (int) (le16 (p + 26) & 0x3FFF); *h = (int) (le16 (p + 28) & 0x3FFF); ok = true; }
	}
	else if (n > 4 && p[0] == 0xFF && p[1] == 0xD8)
	{
		long at = 2;						// (de segment en segment : un profil ou une vignette peut etre long)
		for (int k = 0; k < 200 && !ok; k++)
		{
			unsigned char s[9];
			if (fseek (f, at, SEEK_SET) != 0 || fread (s, 1, 9, f) != 9 || s[0] != 0xFF) break;
			if (s[1] >= 0xC0 && s[1] <= 0xCF && s[1] != 0xC4 && s[1] != 0xC8 && s[1] != 0xCC) { *h = (int) be16 (s + 5); *w = (int) be16 (s + 7); ok = true; }
			else if (s[1] == 0xFF) at++;
			else at += 2 + (long) be16 (s + 2);
		}
	}
	else if (ext_of (path) == "svg")
	{
		Str s ((const char *) p, std::min (n, (size_t) 8192));
		size_t k = s.find ("<svg"), e = k == Str::npos ? k : s.find ('>', k);
		if (e != Str::npos)
		{
			s = s.substr (k, e - k);
			for (char &c : s) if (blank (c)) c = ' ';
			*w = svg_len (s, "width"); *h = svg_len (s, "height");
			size_t v = s.find ("viewBox=");
			double x, y, vw, vh;
			if ((!*w || !*h) && v != Str::npos && sscanf (replaced (s.substr (v + 9), ",", " ").c_str (), "%lf %lf %lf %lf", &x, &y, &vw, &vh) == 4) { *w = (int) vw; *h = (int) vh; }
			ok = *w > 0 && *h > 0;
		}
	}
	fclose (f);
	return ok;
}
static void walk_in (const Str &root, const Str &rel, std::vector<Entry> &out, size_t most, bool hidden, int depth)
{
	std::vector<Entry> v;
	if (DIR *d = opendir (join (root, rel).c_str ()))
	{
		while (struct dirent *e = readdir (d))
		{
			Str n = e->d_name;
			if (n == "." || n == ".." || ends (n, ".ws-new")) continue;
			if (n[0] == '.' && !hidden && n != ".htaccess" && n != ".well-known" && n != ".data") continue;
			if (n == ".git" || n == ".webstudio") continue;
			struct stat st;
			Entry x;
			x.rel = join (rel, n);
			if (stat (join (root, x.rel).c_str (), &st) != 0) continue;
			x.dir = S_ISDIR (st.st_mode);
			x.size = x.dir ? 0 : (long long) st.st_size;
			x.time = (long long) st.st_mtime;
			v.push_back (x);
		}
		closedir (d);
	}
	std::sort (v.begin (), v.end (), [] (const Entry &a, const Entry &b)
	{
		if (a.dir != b.dir) return a.dir;
		int c = strcasecmp (a.rel.c_str (), b.rel.c_str ());
		return c ? c < 0 : a.rel < b.rel;
	});
	for (const Entry &e : v)
	{
		if (out.size () >= most) return;
		out.push_back (e);
		if (e.dir && depth < 24 && base_name (e.rel) != "node_modules") walk_in (root, e.rel, out, most, hidden, depth + 1);
	}
}
void walk (const Str &root, std::vector<Entry> &out, size_t most, bool hidden) { out.clear (); walk_in (root, "", out, most, hidden, 0); }

// ---- cle = valeur --------------------------------------------------------------------------------------------------------------
bool Ini::load (const Str &path)
{
	v.clear ();
	Str s;
	if (!read_all (path, s)) return false;
	for (const Str &raw : split (s, '\n'))
	{
		Str l = trim (raw);
		size_t e = l.find ('=');
		if (l.empty () || l[0] == '#' || e == Str::npos) continue;
		v.push_back ({ trim (l.substr (0, e)), trim (l.substr (e + 1)) });
	}
	return true;
}
bool Ini::save (const Str &path, const char *head) const
{
	Str s = head;
	for (auto &p : v) s += p.first + " = " + replaced (p.second, "\n", " ") + "\n";
	return write_all (path, s);
}
Str Ini::get (const char *k, const char *other) const { for (auto &p : v) if (p.first == k) return p.second; return other; }
void Ini::set (const Str &k, const Str &val) { for (auto &p : v) if (p.first == k) { p.second = val; return; } v.push_back ({ k, val }); }
Strs Ini::all (const char *k) const { Strs r; for (auto &p : v) if (p.first == k) r.push_back (p.second); return r; }

// ---- SHA-256 -------------------------------------------------------------------------------------------------------------------
Str sha256 (const Str &data)
{
	static const uint32_t K[64] = {
		0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
		0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
		0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
		0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2 };
	uint32_t h[8] = { 0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19 };
	auto rot = [] (uint32_t x, int n) { return x >> n | x << (32 - n); };
	auto block = [&] (const unsigned char *p)
	{
		uint32_t w[64], a[8];
		for (int i = 0; i < 16; i++) w[i] = be32 (p + 4 * i);
		for (int i = 16; i < 64; i++) w[i] = w[i - 16] + (rot (w[i - 15], 7) ^ rot (w[i - 15], 18) ^ w[i - 15] >> 3) + w[i - 7] + (rot (w[i - 2], 17) ^ rot (w[i - 2], 19) ^ w[i - 2] >> 10);
		memcpy (a, h, sizeof a);
		for (int i = 0; i < 64; i++)
		{
			uint32_t t1 = a[7] + (rot (a[4], 6) ^ rot (a[4], 11) ^ rot (a[4], 25)) + ((a[4] & a[5]) ^ (~a[4] & a[6])) + K[i] + w[i];
			uint32_t t2 = (rot (a[0], 2) ^ rot (a[0], 13) ^ rot (a[0], 22)) + ((a[0] & a[1]) ^ (a[0] & a[2]) ^ (a[1] & a[2]));
			for (int k = 7; k > 0; k--) a[k] = a[k - 1];
			a[4] += t1;
			a[0] = t1 + t2;
		}
		for (int i = 0; i < 8; i++) h[i] += a[i];
	};
	size_t n = data.size (), full = n / 64 * 64;
	for (size_t i = 0; i < full; i += 64) block ((const unsigned char *) data.data () + i);
	unsigned char t[128] = { 0 };
	size_t r = n - full, m = r < 56 ? 64 : 128;
	memcpy (t, data.data () + full, r);
	t[r] = 0x80;
	uint64_t bits = (uint64_t) n * 8;
	for (int i = 0; i < 8; i++) t[m - 1 - i] = (unsigned char) (bits >> (8 * i));
	block (t);
	if (m == 128) block (t + 64);
	Str o;
	for (uint32_t x : h) o += fmt ("%08x", x);
	return o;
}

} // namespace ws
