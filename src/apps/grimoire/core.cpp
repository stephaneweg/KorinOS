// core.cpp -- Grimoire : fichiers d'un jeu, dés, expressions (core.h).
#include "core.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <algorithm>

namespace gr {

Dice D;

bool slurp (const std::string &path, std::string &out)
{
	struct stat st;
	if (stat (path.c_str (), &st) || S_ISDIR (st.st_mode)) return false;
	FILE *f = fopen (path.c_str (), "rb");
	if (!f) return false;
	out.clear ();
	char b[16384];
	for (size_t n; (n = fread (b, 1, sizeof b, f)) > 0;) out.append (b, n);
	bool ok = !ferror (f);
	fclose (f);
	return ok;
}
// (à côté, puis renommé : une coupure ne laisse pas une sauvegarde tronquée)
bool spit (const std::string &path, const std::string &data)
{
	std::string t = path + ".new";
	FILE *f = fopen (t.c_str (), "wb");
	if (!f) return false;
	bool ok = fwrite (data.data (), 1, data.size (), f) == data.size ();
	ok = fclose (f) == 0 && ok;
	if (!ok) { remove (t.c_str ()); return false; }
	if (rename (t.c_str (), path.c_str ()) == 0) return true;
	remove (path.c_str ());	// (FAT : renommer sur un fichier existant peut être refusé)
	return rename (t.c_str (), path.c_str ()) == 0;
}

bool Files::add (const std::string &path, std::string &err)
{
	struct stat st;
	Layer l;
	l.path = path;
	if (stat (path.c_str (), &st)) { err = "jeu introuvable : " + path; return false; }
	if (S_ISDIR (st.st_mode)) { l.dir = true, layers.push_back (l); return true; }
	// GRIM1, le nombre de fichiers, puis pour chacun : son nom (64 octets), sa place, sa taille
	FILE *f = fopen (path.c_str (), "rb");
	char h[12]; uint32_t n = 0;
	bool ok = f && fread (h, 1, 12, f) == 12 && !memcmp (h, "GRIM1\0\0\0", 8);
	if (ok) memcpy (&n, h + 8, 4), ok = n < 65536;
	for (uint32_t i = 0; ok && i < n; i++) {
		char e[72]; Ent t;
		if (!(ok = fread (e, 1, 72, f) == 72)) break;
		memcpy (&t.off, e + 64, 4), memcpy (&t.size, e + 68, 4), e[63] = 0;
		ok = (uint64_t) t.off + t.size <= (uint64_t) st.st_size;
		l.toc[e] = t;
	}
	if (f) fclose (f);
	if (!ok) { err = "ce n'est pas un jeu de Grimoire, ou il est abîmé : " + path; return false; }
	layers.push_back (l);
	return true;
}

bool Files::read (const std::string &name, std::string &out) const
{
	if (name.empty () || name[0] == '/' || name.find ("..") != std::string::npos) return false;	// (un jeu ne lit que chez lui)
	for (size_t i = layers.size (); i--;) {
		const Layer &l = layers[i];
		if (l.dir) { if (slurp (l.path + "/" + name, out)) return true; continue; }
		auto t = l.toc.find (name);
		if (t == l.toc.end ()) continue;
		FILE *f = fopen (l.path.c_str (), "rb");
		if (!f) return false;
		out.resize (t->second.size);
		bool ok = !fseek (f, (long) t->second.off, SEEK_SET) && fread (&out[0], 1, out.size (), f) == out.size ();
		fclose (f);
		return ok;
	}
	return false;
}

bool Files::json (const std::string &name, Json &j, std::string &err) const
{
	std::string t;
	if (!read (name, t)) { err = "fichier absent du jeu : " + name; return false; }
	if (j.d.parse (t.data (), t.size (), json::TOLERANT)) return true;
	err = str ("%s, ligne %d, colonne %d : %s", name.c_str (), j.d.errLine (), j.d.errCol (), j.d.error ());
	return false;
}

uint32_t Dice::next ()	// PCG32
{
	uint64_t o = s;
	s = o * 6364136223846793005ull + 1442695040888963407ull;
	uint32_t x = (uint32_t) (((o >> 18) ^ o) >> 27), r = (uint32_t) (o >> 59);
	return x >> r | x << ((32 - r) & 31);
}

// --- les expressions --------------------------------------------------------------------------------------------------

namespace {
struct Ev {
	const char *p;
	const Vars &vars;
	int adv, mult;
	Roll r;
	int depth = 0;

	void ws () { while (*p == ' ' || *p == '\t' || *p == '\n') p++; }
	bool op (const char *o) { ws (); size_t n = strlen (o); if (strncmp (p, o, n)) return false; p += n; return true; }
	bool word (const char *o) { ws (); size_t n = strlen (o); if (strncmp (p, o, n) || isalnum ((unsigned char) p[n]) || p[n] == '_') return false; p += n; return true; }
	double fail (const std::string &m) { if (r.err.empty ()) r.err = m; while (*p) p++; return 0; }

	double throwDice (int n, int faces)
	{
		if (n < 0 || n > 100 || faces < 2 || faces > 1000) return fail ("dés impossibles");
		double t = 0;
		bool lead = r.dice.empty ();
		if (!(lead && faces == 20 && n == 1)) n *= mult;
		for (int i = 0; i < n; i++) {
			int v = D.roll (faces);
			if (lead && i == 0 && adv) {	// deux dés, on garde le meilleur ou le pire
				int w = D.roll (faces);
				bool keepV = adv > 0 ? v >= w : v <= w;
				r.dice.push_back ({ faces, keepV ? w : v, true });
				if (!keepV) v = w;
			}
			if (lead && i == 0) r.first = v;
			r.dice.push_back ({ faces, v });
			t += v;
		}
		return t;
	}
	double atom ()
	{
		ws ();
		if (++depth > 64) return fail ("expression trop profonde");
		struct Out { int &d; ~Out () { d--; } } out { depth };
		if (op ("(")) { double v = orE (); if (!op (")")) return fail ("parenthèse non fermée"); return v; }
		if (op ("-")) return -atom ();
		if (word ("not")) return atom () == 0;
		if (isdigit ((unsigned char) *p) || (*p == 'd' && isdigit ((unsigned char) p[1]))) {
			double v = 1;
			if (*p != 'd') { char *e; v = strtod (p, &e); p = e; }
			if (*p == 'd' && isdigit ((unsigned char) p[1])) { char *e; long f = strtol (p + 1, &e, 10); p = e; return throwDice ((int) v, (int) f); }
			return v;
		}
		if (isalpha ((unsigned char) *p) || *p == '_') {
			const char *b = p;
			while (isalnum ((unsigned char) *p) || *p == '_' || *p == '.') p++;
			std::string n (b, p);
			ws ();
			if (*p == '(') {
				p++;
				std::vector<double> a;
				if (!op (")")) { do a.push_back (orE ()); while (op (",")); if (!op (")")) return fail ("parenthèse non fermée"); }
				if (n == "floor" && a.size () == 1) return floor (a[0]);
				if (n == "ceil" && a.size () == 1) return ceil (a[0]);
				if (n == "abs" && a.size () == 1) return fabs (a[0]);
				if (n == "min" && a.size () == 2) return std::min (a[0], a[1]);
				if (n == "max" && a.size () == 2) return std::max (a[0], a[1]);
				return fail ("fonction inconnue : " + n);
			}
			return vars ? vars (n) : 0;
		}
		return fail (std::string ("illisible : ") + (*p ? p : "(fin)"));
	}
	double mul () { double v = atom (); for (;;) { if (op ("*")) v *= atom (); else if (op ("/")) { double d = atom (); v = d ? v / d : 0; } else if (op ("%")) { double d = atom (); v = d ? fmod (v, d) : 0; } else return v; } }
	double sum () { double v = mul (); for (;;) { if (op ("+")) v += mul (); else if (op ("-")) v -= mul (); else return v; } }
	double cmp ()
	{
		double v = sum ();
		if (op (">=")) return v >= sum ();
		if (op ("<=")) return v <= sum ();
		if (op ("==")) return v == sum ();
		if (op ("!=")) return v != sum ();
		if (op (">")) return v > sum ();
		if (op ("<")) return v < sum ();
		return v;
	}
	double andE () { double v = cmp (); while (word ("and")) { double w = cmp (); v = v != 0 && w != 0; } return v; }
	double orE () { double v = andE (); while (word ("or")) { double w = andE (); v = v != 0 || w != 0; } return v; }
};
}

Roll eval (const std::string &e, const Vars &vars, int adv, int mult)
{
	Ev v { e.c_str (), vars, adv, std::max (1, mult), {}, 0 };
	v.r.total = v.orE ();
	v.ws ();
	if (*v.p) v.fail (std::string ("reste : ") + v.p);
	return v.r;
}

// --- le texte ---------------------------------------------------------------------------------------------------------

std::string str (const char *f, ...)
{
	va_list a, b;
	va_start (a, f), va_copy (b, a);
	int n = vsnprintf (nullptr, 0, f, a);
	std::string s ((size_t) std::max (0, n), 0);
	vsnprintf (&s[0], s.size () + 1, f, b);
	va_end (a), va_end (b);
	return s;
}
std::string replaceAll (std::string s, const std::string &a, const std::string &b)
{
	for (size_t p = 0; (p = s.find (a, p)) != std::string::npos; p += b.size ()) s.replace (p, a.size (), b);
	return s;
}
std::string fold (const std::string &s)
{
	static const char *const T[][2] = { { "à", "a" }, { "â", "a" }, { "ä", "a" }, { "é", "e" }, { "è", "e" }, { "ê", "e" }, { "ë", "e" }, { "î", "i" }, { "ï", "i" }, { "ô", "o" }, { "ö", "o" }, { "ù", "u" }, { "û", "u" }, { "ü", "u" }, { "ç", "c" }, { "œ", "oe" }, { "æ", "ae" },
		{ "À", "a" }, { "Â", "a" }, { "É", "e" }, { "È", "e" }, { "Ê", "e" }, { "Î", "i" }, { "Ô", "o" }, { "Û", "u" }, { "Ç", "c" }, { "Œ", "oe" }, { "’", "'" } };
	std::string o;
	for (size_t i = 0; i < s.size ();) {
		unsigned char c = (unsigned char) s[i];
		if (c < 0x80) { o += (char) tolower (c), i++; continue; }
		bool hit = false;
		for (auto &t : T) if (!s.compare (i, strlen (t[0]), t[0])) { o += t[1], i += strlen (t[0]), hit = true; break; }
		if (!hit) o += s[i++];
	}
	return o;
}
bool same (const std::string &a, const std::string &b)
{
	auto k = [] (const std::string &s) { std::string f = fold (s), o; for (char c : f) o += c == ' ' || c == '-' || c == '\'' ? '_' : c; return o; };
	return k (a) == k (b);
}
std::string quote (const std::string &s)
{
	std::string o = "\"";
	for (unsigned char c : s) {
		if (c == '"' || c == '\\') o += '\\', o += (char) c;
		else if (c == '\n') o += "\\n";
		else if (c == '\t') o += "\\t";
		else if (c < 0x20) o += str ("\\u%04x", c);
		else o += (char) c;
	}
	return o + "\"";
}

}
