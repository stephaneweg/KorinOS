//
// generate.cpp -- Mots de passe : le générateur (caractères ou phrase de mots) et l'estimation de la solidité.
// Le hasard vient d'OpenSSL (SYS_GETRANDOM sous Korin), sans biais (randomBelow).
//
#include "vault.h"
#include <cmath>
#include <cstring>

namespace pw {

static const char *const WORDS_FR[2048] = {
#include "words_fr.inc"
};
static const char *const WORDS_EN[2048] = {
#include "words_en.inc"
};

static std::string alphabet (int kind, bool clear)
{
	std::string a = kind == G_LOWER ? "abcdefghijklmnopqrstuvwxyz" : kind == G_UPPER ? "ABCDEFGHIJKLMNOPQRSTUVWXYZ" : kind == G_DIGITS ? "0123456789" : "!#$%&*+-=?@_.:;/";
	if (!clear) return a;
	std::string o;
	for (char c : a) if (!strchr ("lI1O0o", c)) o += c;
	return o;
}
static int sorts (int kinds, std::string set[4])
{
	int n = 0;
	for (int k : { G_LOWER, G_UPPER, G_DIGITS, G_SYMBOLS }) if (kinds & k) set[n++] = alphabet (k, kinds & G_CLEAR);
	if (!n) set[n++] = alphabet (G_LOWER, kinds & G_CLEAR);
	return n;
}
std::string generate (int length, int kinds)
{
	std::string set[4], all, o;
	int n = sorts (kinds, set);
	for (int i = 0; i < n; i++) all += set[i];
	if (length < n) length = n;
	// tiré entier, et recommencé tant qu'une sorte manque : toutes les suites permises restent aussi probables
	for (;;)
	{
		wipe (o);
		for (int i = 0; i < length; i++) o += all[randomBelow ((u32) all.size ())];
		bool ok = true;
		for (int i = 0; i < n; i++) ok = ok && o.find_first_of (set[i]) != std::string::npos;
		if (ok) return o;
	}
}
double generatedBits (int length, int kinds)
{
	std::string set[4];
	size_t c = 0;
	for (int i = sorts (kinds, set); i-- > 0;) c += set[i].size ();
	return length * std::log2 ((double) c);
}
std::string phrase (int words, bool french)
{
	std::string o;
	for (int i = 0; i < words; i++)
	{
		std::string w = (french ? WORDS_FR : WORDS_EN)[randomBelow (2048)];
		if (!i) w[0] = (char) (w[0] - 32);
		o += (i ? "-" : "") + w;
	}
	return o + "-" + std::to_string (10 + randomBelow (90));	// (beaucoup de sites veulent un chiffre)
}
double phraseBits (int words) { return words * 11 + std::log2 (90); }

double strengthBits (const std::string &p)
{
	if (p.empty ()) return 0;
	bool lo = false, up = false, di = false, sy = false, hi = false;
	double n = 0;
	for (size_t i = 0; i < p.size (); i++)
	{
		u8 c = (u8) p[i];
		if ((c & 0xC0) == 0x80) continue;		// (la suite d'un caractère UTF-8)
		if (c >= 128) hi = true; else if (islower (c)) lo = true; else if (isupper (c)) up = true; else if (isdigit (c)) di = true; else sy = true;
		// un caractère répété, ou qui suit le précédent (abc, 321), n'apporte presque rien
		int d = i ? (int) c - (int) (u8) p[i - 1] : 99;
		n += d == 0 || d == 1 || d == -1 ? .25 : 1;
	}
	double set = 26 * lo + 26 * up + 10 * di + 20 * sy + 40 * hi;
	double bits = n * std::log2 (set < 2 ? 2 : set);
	// des mots des listes, ou des mots de passe célèbres : comptés comme un seul choix
	std::string l = lower (p);
	static const char *const common[] = { "password", "motdepasse", "azerty", "qwerty", "123456", "admin", "soleil", "doudou", "bonjour", "iloveyou", "letmein",
		"welcome", "dragon", "monkey", "loulou", "chocolat", "marseille", "secret", "master", "football" };
	for (const char *w : common) if (l.find (w) != std::string::npos) bits -= std::max (0., strlen (w) * std::log2 (set) * .9 - 5);
	bool letters = true;
	size_t e = l.size ();
	while (e && !isalpha ((u8) l[e - 1])) e--;
	for (size_t i = 0; i < e; i++) letters = letters && isalpha ((u8) l[i]);
	if (letters && e >= 3)
	{						// (un seul mot, suivi de chiffres ou de signes)
		std::string w = l.substr (0, e);
		for (int i = 0; i < 2048; i++)
			if (w == WORDS_FR[i] || w == WORDS_EN[i]) { bits = std::min (bits, 13 + (double) (l.size () - e) * 4); break; }
	}
	return bits < 1 ? 1 : bits;
}
int strengthLevel (double b) { return b < 30 ? 0 : b < 45 ? 1 : b < 60 ? 2 : b < 80 ? 3 : 4; }

}
