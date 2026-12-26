//
// vault.h -- Mots de passe : les fiches et leur fichier chiffré, sans interface (docs/MOTS-DE-PASSE.md).
//
// Le contenu (JSON) est chiffré par une clé tirée au hasard, la clé des données (AES-256-GCM). Cette clé est rangée dans
// l'en-tête du fichier, enveloppée une ou deux fois :
//   - par une clé gardée dans le coffre de Korin (keyvault), que lui seul rend, à cette app seule ;
//   - par le mot de passe de secours (Argon2id), s'il y en a un.
// Une sauvegarde est le même fichier, sans la première enveloppe : le mot de passe de secours l'ouvre sur toute machine.
//
#pragma once
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace pw {

typedef uint8_t u8;
typedef uint32_t u32;
typedef uint64_t u64;

void wipe (std::string &s);				// efface le contenu, puis la chaîne
bool randomBytes (void *p, size_t n);
u32 randomBelow (u32 n);				// 0..n-1, sans biais
std::string lower (const std::string &s);		// minuscules et sans accents (Latin-1), pour chercher
bool writeFile (const std::string &path, const std::string &data);	// à côté, puis renommé
bool readFile (const std::string &path, std::string &out);

struct Old { u64 at; std::string pass; };
struct Entry
{
	std::string id, title, user, pass, url, notes, cat;
	bool fav = false;
	u64 created = 0, changed = 0, passAt = 0, deleted = 0;	// secondes ; deleted : dans la corbeille depuis
	std::vector<Old> old;					// les mots de passe d'avant, le plus récent d'abord
};
struct Prefs { int lockMinutes = 5, clipSeconds = 30, genLength = 20, genWords = 5, genKinds = 15; bool genPhrase = false; };

enum Result { OK, NO_FILE, BAD_FILE, BAD_KEY, FAILED };	// BAD_KEY : aucune enveloppe ne s'ouvre avec cette clé

struct Vault
{
	std::vector<Entry> items;
	Prefs prefs;
	bool isOpen = false;

	~Vault () { close (); }
	bool create (const u8 *deviceKey);			// un coffre vide, en mémoire ; deviceKey : 32 octets ou 0
	Result open (const std::string &file, const u8 *deviceKey, const std::string *password);
	bool save (const std::string &file);			// l'ancien fichier reste en .bak
	bool backup (const std::string &file, const std::string &password) const;
	void close ();						// tout est effacé de la mémoire

	bool setDeviceKey (const u8 *key);			// (enveloppe refaite ; 0 : retirée)
	bool setPassword (const std::string &password);		// "" : retiré
	bool hasPassword () const { return m_pass.used; }
	bool hasDeviceKey () const { return m_dev.used; }
	static bool peek (const std::string &file, bool &device, bool &password);	// quelles enveloppes a ce fichier

	Entry *find (const std::string &id);
	std::string add (Entry e);				// -> son id
	void change (const Entry &e);				// l'ancien mot de passe passe dans l'historique
	void purge (const std::string &id);
	void purgeOld (u64 now, u64 age);			// la corbeille : ce qui y est depuis age secondes
	void merge (const Vault &from, int &added, int &updated);	// la fiche changée le plus tard gagne
	std::vector<std::string> categories () const;

private:
	struct Slot { bool used = false; u8 salt[16], iv[12], tag[16], key[32]; u32 mkib = 65536, iter = 3; };
	u8 m_key[32];
	Slot m_dev, m_pass;
	std::string seal () const;
	bool unseal (const std::string &data, const u8 *deviceKey, const std::string *password, Result &r);
	bool wrap (Slot &s, const u8 kek[32]) const;
	static bool kdf (const std::string &password, const Slot &s, u8 out[32]);
	std::string toJson () const;
	bool fromJson (const std::string &j);
};

// ---- le générateur et la solidité ------------------------------------------------------------------------------------------

enum { G_LOWER = 1, G_UPPER = 2, G_DIGITS = 4, G_SYMBOLS = 8, G_CLEAR = 16 };	// G_CLEAR : sans l I 1 O 0 o
std::string generate (int length, int kinds);		// au moins un caractère de chaque sorte
std::string phrase (int words, bool french);		// « Cerise-voyage-42-… » : 11 bits par mot
double generatedBits (int length, int kinds);
double phraseBits (int words);
double strengthBits (const std::string &password);	// une estimation prudente d'un mot de passe tapé
int strengthLevel (double bits);			// 0 très faible, 1 faible, 2 moyen, 3 bon, 4 excellent

}
