//
// base.h -- chaines, chemins, fichiers : ce que tout le moteur de WebStudio partage. Sans UIKit (banc :
// tools/webstudio/check.sh).
//
#ifndef _webstudio_base_h
#define _webstudio_base_h

#include <functional>
#include <string>
#include <vector>

namespace ws {

typedef std::string Str;
typedef std::vector<Str> Strs;

// chaines
Str lower (Str s);					// ASCII
Str trim (const Str &s);
bool begins (const Str &s, const char *w);
bool ends (const Str &s, const char *w);
bool has (const Str &s, const char *w);
bool same (const Str &a, const char *b);		// sans la casse
Strs split (const Str &s, char c);
Str replaced (Str s, const Str &from, const Str &to);
Str num (long long n);
Str fmt (const char *f, ...) __attribute__ ((format (printf, 1, 2)));
Str size_text (long long n);				// 12,4 Ko
Str fold (const Str &s);				// minuscules, sans accents latins (recherches)
bool ident_char (unsigned char c);			// lettres, chiffres, - _ et au-dela d'ASCII
inline bool blank (char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f'; }

// chemins (« / » partout ; un chemin relatif au site n'a pas de « / » en tete)
Str join (const Str &a, const Str &b);
Str base_name (const Str &p);
Str dir_name (const Str &p);				// "" : pas de dossier
Str ext_of (const Str &p);				// minuscules, sans le point
Str url_encode (const Str &p);				// un chemin : « / » reste
Str url_decode (const Str &p);
bool relative_ok (const Str &p);			// reste dans le dossier : pas de « .. », de « : », de « \ », ni de « / » en tete

// fichiers
bool exists (const Str &p);
bool is_dir (const Str &p);
long long file_size (const Str &p);			// -1 : absent
long long file_time (const Str &p);
bool read_all (const Str &p, Str &out);
bool write_all (const Str &p, const Str &data);		// cree les dossiers ; par un fichier voisin puis rename : jamais a moitie
bool make_dirs (const Str &p);
bool remove_tree (const Str &p);
bool is_text (const Str &name);				// ce que l'editeur ouvre
bool is_page (const Str &name);				// html, htm, php...
bool is_image (const Str &name);
bool is_database (const Str &name);
bool image_size (const Str &path, int *w, int *h);	// PNG, JPEG, GIF, WebP, SVG : lu dans l'en-tete
struct Entry { Str rel; bool dir = false; long long size = 0, time = 0; };
void walk (const Str &root, std::vector<Entry> &out, size_t most = 20000, bool hidden = false);	// trie : dossiers d'abord, puis noms

// un petit fichier « cle = valeur »
struct Ini
{
	std::vector<std::pair<Str, Str> > v;
	bool load (const Str &path);
	bool save (const Str &path, const char *head = "") const;
	Str get (const char *k, const char *other = "") const;
	void set (const Str &k, const Str &val);
	Strs all (const char *k) const;
};

// SHA-256 (les fichiers deja publies : sync.h)
Str sha256 (const Str &data);				// 64 chiffres hexadecimaux

} // namespace ws

#endif
