//
// vault.cpp -- Mots de passe : les fiches, le chiffrement et le fichier (voir vault.h).
//
// Le fichier : « KORINPW1 » ; deux enveloppes de 85 octets (utilisée, sel 16, Kio, passes, IV 12, marque 16, clé 32) ;
// IV 12, marque 16, puis le contenu chiffré. L'en-tête est authentifié avec le contenu.
//
#include "vault.h"
#include <malloc.h>
#include <openssl/crypto.h>
#include <stdlib.h>
// (la mémoire de json.hpp a contenu des mots de passe : effacée avant d'être rendue)
static void wipe_free (void *p) { if (p) OPENSSL_cleanse (p, malloc_usable_size (p)); free (p); }
#define JSON_MALLOC malloc
#define JSON_FREE wipe_free
#include "../koton/ui/json.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <openssl/core_names.h>
#include <openssl/evp.h>
#include <openssl/kdf.h>
#include <openssl/params.h>
#include <openssl/rand.h>
#include <unistd.h>

namespace pw {

static const char MAGIC[] = "KORINPW1";
static const size_t SLOT = 85, HEAD = 8 + 2 * SLOT, OLD_KEPT = 10;

void wipe (std::string &s) { if (!s.empty ()) OPENSSL_cleanse (&s[0], s.size ()); s.clear (); }
bool randomBytes (void *p, size_t n) { return RAND_bytes ((unsigned char *) p, (int) n) == 1; }
u32 randomBelow (u32 n)
{
	if (n < 2) return 0;
	u32 v, limit = 0xFFFFFFFFu - 0xFFFFFFFFu % n;
	do if (!randomBytes (&v, 4)) abort (); while (v >= limit);	// (sans hasard, pas de mot de passe)
	return v % n;
}
std::string lower (const std::string &s)
{
	static const char *const plain = "aaaaaaaceeeeiiiidnooooo/ouuuuyts";
	std::string o;
	for (size_t i = 0; i < s.size (); i++)
	{
		u8 c = (u8) s[i];
		if (c == 0xC3 && i + 1 < s.size ()) { o += plain[(u8) s[++i] & 31]; continue; }
		o += (char) (c < 128 ? tolower (c) : c);
	}
	return o;
}

// ---- les fichiers ----------------------------------------------------------------------------------------------------------

bool readFile (const std::string &path, std::string &out)
{
	FILE *f = fopen (path.c_str (), "rb");
	if (!f) return false;
	out.clear ();
	char b[16384];
	size_t n;
	while ((n = fread (b, 1, sizeof b, f)) > 0) out.append (b, n);
	bool ok = !ferror (f);
	fclose (f);
	OPENSSL_cleanse (b, sizeof b);
	return ok;
}
bool writeFile (const std::string &path, const std::string &data)
{
	std::string t = path + ".new";
	FILE *f = fopen (t.c_str (), "wb");
	if (!f) return false;
	bool ok = fwrite (data.data (), 1, data.size (), f) == data.size ();
	ok = fflush (f) == 0 && ok;
	ok = fsync (fileno (f)) == 0 && ok;
	ok = fclose (f) == 0 && ok;
	if (ok) ok = rename (t.c_str (), path.c_str ()) == 0;
	if (!ok) unlink (t.c_str ());
	return ok;
}

// ---- le chiffrement --------------------------------------------------------------------------------------------------------

static bool gcm (bool enc, const u8 *key, const u8 *iv, const void *aad, size_t an, const void *in, size_t n, void *out, u8 *tag)
{
	EVP_CIPHER_CTX *c = EVP_CIPHER_CTX_new ();
	if (!c) return false;
	int l = 0, m = 0;
	bool ok = EVP_CipherInit_ex (c, EVP_aes_256_gcm (), 0, key, iv, enc) == 1
		&& (!an || EVP_CipherUpdate (c, 0, &l, (const u8 *) aad, (int) an) == 1)
		&& (!n || EVP_CipherUpdate (c, (u8 *) out, &m, (const u8 *) in, (int) n) == 1);
	if (ok && !enc) ok = EVP_CIPHER_CTX_ctrl (c, EVP_CTRL_GCM_SET_TAG, 16, tag) == 1;
	ok = ok && EVP_CipherFinal_ex (c, (u8 *) out + m, &l) == 1;
	if (ok && enc) ok = EVP_CIPHER_CTX_ctrl (c, EVP_CTRL_GCM_GET_TAG, 16, tag) == 1;
	EVP_CIPHER_CTX_free (c);
	return ok;
}
bool Vault::kdf (const std::string &password, const Slot &s, u8 out[32])
{
	EVP_KDF *k = EVP_KDF_fetch (0, "ARGON2ID", 0);
	EVP_KDF_CTX *c = k ? EVP_KDF_CTX_new (k) : 0;
	EVP_KDF_free (k);
	if (!c) return false;
	std::string p = "korin-passwords:" + password;
	u32 one = 1, iter = s.iter, mkib = s.mkib;
	OSSL_PARAM prm[] = {
		OSSL_PARAM_construct_octet_string (OSSL_KDF_PARAM_PASSWORD, &p[0], p.size ()),
		OSSL_PARAM_construct_octet_string (OSSL_KDF_PARAM_SALT, (void *) s.salt, 16),
		OSSL_PARAM_construct_uint32 (OSSL_KDF_PARAM_ITER, &iter),
		OSSL_PARAM_construct_uint32 (OSSL_KDF_PARAM_ARGON2_MEMCOST, &mkib),
		OSSL_PARAM_construct_uint32 (OSSL_KDF_PARAM_ARGON2_LANES, &one),
		OSSL_PARAM_construct_uint32 (OSSL_KDF_PARAM_THREADS, &one),
		OSSL_PARAM_construct_end () };
	bool ok = EVP_KDF_derive (c, out, 32, prm) == 1;
	EVP_KDF_CTX_free (c);
	wipe (p);
	return ok;
}
bool Vault::wrap (Slot &s, const u8 kek[32]) const
{
	s.used = randomBytes (s.iv, 12) && gcm (true, kek, s.iv, MAGIC, 8, m_key, 32, s.key, s.tag);
	return s.used;
}
bool Vault::setDeviceKey (const u8 *key)
{
	m_dev = Slot ();
	return !key || (randomBytes (m_dev.salt, 16) && wrap (m_dev, key));
}
bool Vault::setPassword (const std::string &password)
{
	if (password.empty ()) { m_pass = Slot (); return true; }
	Slot s;
	u8 kek[32];
	bool ok = randomBytes (s.salt, 16) && kdf (password, s, kek) && wrap (s, kek);
	OPENSSL_cleanse (kek, 32);
	if (ok) m_pass = s;
	return ok;
}

static void p32 (std::string &o, u32 v) { for (int i = 0; i < 4; i++) o += (char) (v >> 8 * i); }
static u32 g32 (const u8 *p) { return (u32) p[0] | (u32) p[1] << 8 | (u32) p[2] << 16 | (u32) p[3] << 24; }

std::string Vault::seal () const
{
	std::string o (MAGIC, 8);
	for (const Slot *s : { &m_dev, &m_pass })
	{
		if (!s->used) { o.append (SLOT, '\0'); continue; }
		o += '\1';
		o.append ((const char *) s->salt, 16);
		p32 (o, s->mkib);
		p32 (o, s->iter);
		o.append ((const char *) s->iv, 12);
		o.append ((const char *) s->tag, 16);
		o.append ((const char *) s->key, 32);
	}
	u8 iv[12], tag[16];
	std::string j = toJson (), c (j.size (), '\0');
	bool ok = !j.empty () && randomBytes (iv, 12) && gcm (true, m_key, iv, o.data (), o.size (), j.data (), j.size (), &c[0], tag);
	wipe (j);
	if (!ok) return "";
	o.append ((const char *) iv, 12);
	o.append ((const char *) tag, 16);
	return o + c;
}
static bool isVault (const std::string &d) { return d.size () >= HEAD + 28 && !memcmp (d.data (), MAGIC, 8); }
bool Vault::peek (const std::string &file, bool &device, bool &password)
{
	std::string d;
	if (!readFile (file, d) || !isVault (d)) return false;
	device = d[8] == 1;
	password = d[8 + SLOT] == 1;
	return true;
}
bool Vault::unseal (const std::string &d, const u8 *deviceKey, const std::string *password, Result &r)
{
	r = BAD_FILE;
	if (!isVault (d)) return false;
	Slot *slots[2] = { &m_dev, &m_pass };
	for (int i = 0; i < 2; i++)
	{
		const u8 *p = (const u8 *) d.data () + 8 + (size_t) i * SLOT;
		Slot &s = *slots[i];
		s.used = p[0] == 1;
		memcpy (s.salt, p + 1, 16);
		s.mkib = g32 (p + 17);
		s.iter = g32 (p + 21);
		memcpy (s.iv, p + 25, 12);
		memcpy (s.tag, p + 37, 16);
		memcpy (s.key, p + 53, 32);
	}
	bool ok = false;
	if (m_dev.used && deviceKey) ok = gcm (false, deviceKey, m_dev.iv, MAGIC, 8, m_dev.key, 32, m_key, m_dev.tag);
	// (un fichier trafiqué ne fait pas prendre toute la mémoire)
	if (!ok && m_pass.used && password && m_pass.mkib >= 8 && m_pass.mkib <= 1u << 20 && m_pass.iter >= 1 && m_pass.iter <= 20)
	{
		u8 kek[32];
		ok = kdf (*password, m_pass, kek) && gcm (false, kek, m_pass.iv, MAGIC, 8, m_pass.key, 32, m_key, m_pass.tag);
		OPENSSL_cleanse (kek, 32);
	}
	if (!ok) { r = BAD_KEY; return false; }
	const u8 *b = (const u8 *) d.data () + HEAD;
	u8 tag[16];
	memcpy (tag, b + 12, 16);
	std::string j (d.size () - HEAD - 28, '\0');
	ok = gcm (false, m_key, b, d.data (), HEAD, b + 28, j.size (), &j[0], tag) && fromJson (j);
	wipe (j);
	if (ok) r = OK;
	return ok;
}

// ---- ouvrir, ranger ----------------------------------------------------------------------------------------------------------

bool Vault::create (const u8 *deviceKey)
{
	close ();
	isOpen = randomBytes (m_key, 32) && setDeviceKey (deviceKey);
	return isOpen;
}
Result Vault::open (const std::string &file, const u8 *deviceKey, const std::string *password)
{
	close ();
	std::string d;
	if (access (file.c_str (), F_OK)) return NO_FILE;
	if (!readFile (file, d)) return FAILED;
	Result r;
	isOpen = unseal (d, deviceKey, password, r);
	if (!isOpen) close ();
	return r;
}
bool Vault::save (const std::string &file)
{
	if (!isOpen || (!m_dev.used && !m_pass.used)) return false;	// (personne ne pourrait le rouvrir)
	std::string d = seal (), before;
	if (d.empty ()) return false;
	if (readFile (file, before) && isVault (before)) writeFile (file + ".bak", before);
	return writeFile (file, d);
}
bool Vault::backup (const std::string &file, const std::string &password) const
{
	Vault b;
	if (!isOpen || password.empty () || !b.create (0) || !b.setPassword (password)) return false;
	b.items = items;
	b.prefs = prefs;
	std::string d = b.seal ();
	return !d.empty () && writeFile (file, d);
}
void Vault::close ()
{
	for (auto &e : items)
	{
		for (std::string *s : { &e.title, &e.user, &e.pass, &e.url, &e.notes, &e.cat }) wipe (*s);
		for (auto &o : e.old) wipe (o.pass);
	}
	items.clear ();
	OPENSSL_cleanse (m_key, 32);
	m_dev = m_pass = Slot ();
	isOpen = false;
}

std::string Vault::toJson () const
{
	json::Writer w (false);
	auto num = [&] (const char *k, u64 v) { w.key (k); w.integer ((long long) v); };
	auto str = [&] (const char *k, const std::string &v) { w.key (k); w.str (v.c_str ()); };
	auto yes = [&] (const char *k, bool v) { w.key (k); w.boolean (v); };
	w.beginObj ();
	num ("version", 1);
	w.key ("prefs");
	w.beginObj ();
	num ("lock", (u64) prefs.lockMinutes); num ("clip", (u64) prefs.clipSeconds); num ("length", (u64) prefs.genLength);
	num ("words", (u64) prefs.genWords); num ("kinds", (u64) prefs.genKinds); yes ("phrase", prefs.genPhrase);
	w.endObj ();
	w.key ("items");
	w.beginArr ();
	for (auto &e : items)
	{
		w.beginObj ();
		str ("id", e.id); str ("title", e.title); str ("user", e.user); str ("pass", e.pass); str ("url", e.url); str ("notes", e.notes); str ("cat", e.cat);
		yes ("fav", e.fav);
		num ("created", e.created); num ("changed", e.changed); num ("passAt", e.passAt); num ("deleted", e.deleted);
		w.key ("old");
		w.beginArr ();
		for (auto &o : e.old) { w.beginObj (); num ("at", o.at); str ("pass", o.pass); w.endObj (); }
		w.endArr ();
		w.endObj ();
	}
	w.endArr ();
	w.endObj ();
	return w.ok () ? std::string (w.data ()) : std::string ();
}
bool Vault::fromJson (const std::string &t)
{
	json::Doc d;
	if (!d.parse (t.data (), t.size ()) || !d.root ().isObj ()) return false;
	auto num = [] (const json::Value &o, const char *k) { double v = o[k].asDouble (0); return v > 0 ? (u64) v : 0; };
	const json::Value &p = d.root ()["prefs"];
	auto in = [&] (const char *k, int def, int lo, int hi) { return std::min (std::max (p[k].asInt (def), lo), hi); };
	prefs.lockMinutes = in ("lock", 5, 0, 120);
	prefs.clipSeconds = in ("clip", 30, 5, 300);
	prefs.genLength = in ("length", 20, 6, 64);
	prefs.genWords = in ("words", 5, 3, 10);
	prefs.genKinds = in ("kinds", 15, 1, 31);
	prefs.genPhrase = p["phrase"].asBool (false);
	for (const json::Value *i = d.root ()["items"].first (); i; i = i->next)
	{
		const json::Value &o = *i;
		Entry e;
		e.id = o["id"].asStr (); e.title = o["title"].asStr (); e.user = o["user"].asStr (); e.pass = o["pass"].asStr ();
		e.url = o["url"].asStr (); e.notes = o["notes"].asStr (); e.cat = o["cat"].asStr (); e.fav = o["fav"].asBool (false);
		e.created = num (o, "created"); e.changed = num (o, "changed"); e.passAt = num (o, "passAt"); e.deleted = num (o, "deleted");
		for (const json::Value *x = o["old"].first (); x; x = x->next) e.old.push_back (Old { num (*x, "at"), (*x)["pass"].asStr () });
		if (!e.id.empty ()) items.push_back (std::move (e));
	}
	return true;
}

// ---- les fiches ----------------------------------------------------------------------------------------------------------------

Entry *Vault::find (const std::string &id) { for (auto &e : items) if (e.id == id) return &e; return nullptr; }
std::string Vault::add (Entry e)
{
	u64 id;
	randomBytes (&id, 8);
	char t[20];
	snprintf (t, sizeof t, "%016llx", (unsigned long long) id);
	e.id = t;
	e.created = e.changed = e.passAt = (u64) time (nullptr);
	items.push_back (std::move (e));
	return t;
}
void Vault::change (const Entry &n)
{
	Entry *e = find (n.id);
	if (!e) return;
	u64 now = (u64) time (nullptr);
	std::vector<Old> old = e->old;
	u64 passAt = e->passAt;
	if (n.pass != e->pass)
	{
		if (!e->pass.empty ()) old.insert (old.begin (), Old { now, e->pass });
		if (old.size () > OLD_KEPT) old.resize (OLD_KEPT);
		passAt = now;
	}
	u64 created = e->created;
	*e = n;
	e->created = created;
	e->old = old;
	e->passAt = passAt;
	e->changed = now;
}
void Vault::purge (const std::string &id)
{
	for (auto i = items.begin (); i != items.end (); ++i) if (i->id == id) { wipe (i->pass); items.erase (i); return; }
}
void Vault::purgeOld (u64 now, u64 age)
{
	for (size_t i = items.size (); i-- > 0;) if (items[i].deleted && now > items[i].deleted + age) purge (std::string (items[i].id));
}
void Vault::merge (const Vault &from, int &added, int &updated)
{
	added = updated = 0;
	for (auto &e : from.items)
	{
		Entry *mine = find (e.id);
		if (!mine) { items.push_back (e); added++; }
		else if (e.changed > mine->changed) { *mine = e; updated++; }
	}
}
std::vector<std::string> Vault::categories () const
{
	std::vector<std::string> v;
	for (auto &e : items) if (!e.cat.empty () && !e.deleted && std::find (v.begin (), v.end (), e.cat) == v.end ()) v.push_back (e.cat);
	std::sort (v.begin (), v.end (), [] (const std::string &a, const std::string &b) { return lower (a) < lower (b); });
	return v;
}

}
