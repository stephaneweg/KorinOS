//
// test.cpp -- Mots de passe : le banc du fichier chiffré et du générateur, sur un PC (run.sh).
//
#include "../../../src/apps/passwords/vault.h"
#include <cstdio>
#include <cstring>
#include <map>
#include <unistd.h>
using namespace pw;

static int bad;
#define CHECK(c) do { if (!(c)) { printf ("ÉCHEC ligne %d : %s\n", __LINE__, #c); bad++; } } while (0)

int main (int, char **argv)
{
	std::string f = std::string (argv[1]) + "/a.kpw", b = std::string (argv[1]) + "/b.kpw", d;
	for (const char *e : { "", ".bak" }) { unlink ((f + e).c_str ()); unlink ((b + e).c_str ()); }
	u8 key[32], other[32];
	randomBytes (key, 32);
	randomBytes (other, 32);
	std::string good = "clé de secours", wrong = "autre";
	Vault v;
	CHECK (v.open (f, key, 0) == NO_FILE);
	CHECK (v.create (key));
	Entry e;
	e.title = "Banque"; e.user = "stéphane"; e.pass = "pässword-très-secret"; e.url = "https://banque.example"; e.notes = "deux\nlignes \"ici\""; e.cat = "Argent";
	std::string id = v.add (e);
	CHECK (v.save (f));
	CHECK (readFile (f, d) && d.find ("banque") == std::string::npos && d.find ("ssword") == std::string::npos && d.find ("Argent") == std::string::npos);

	// rouvert avec la bonne clé, et elle seule
	Vault w;
	CHECK (w.open (f, other, 0) == BAD_KEY && !w.isOpen);
	CHECK (w.open (f, 0, &good) == BAD_KEY);
	CHECK (w.open (f, key, 0) == OK && w.items.size () == 1 && w.items[0].pass == e.pass && w.items[0].notes == e.notes);

	// l'historique
	Entry n = *w.find (id);
	n.pass = "nouveau";
	w.change (n);
	CHECK (w.find (id)->old.size () == 1 && w.find (id)->old[0].pass == e.pass);
	n = *w.find (id);
	n.title = "Ma banque";
	w.change (n);
	CHECK (w.find (id)->old.size () == 1 && w.find (id)->title == "Ma banque");
	for (int i = 0; i < 20; i++) { n = *w.find (id); n.pass = "p" + std::to_string (i); w.change (n); }
	CHECK (w.find (id)->old.size () == 10 && w.find (id)->old[0].pass == "p18");

	// le mot de passe de secours, avec la clé du coffre puis sans elle
	CHECK (w.setPassword (good) && w.save (f));
	bool dev = false, pas = false;
	CHECK (Vault::peek (f, dev, pas) && dev && pas);
	CHECK (v.open (f, other, &wrong) == BAD_KEY);
	CHECK (v.open (f, other, &good) == OK && v.setDeviceKey (other) && v.save (f));
	CHECK (v.open (f, other, 0) == OK && v.open (f, key, 0) == BAD_KEY && v.open (f, 0, &good) == OK);

	// la sauvegarde : le mot de passe seul, un autre que celui du coffre
	std::string bp = "sauvegarde";
	CHECK (v.backup (b, bp) && Vault::peek (b, dev, pas) && !dev && pas);
	CHECK (w.open (b, other, &good) == BAD_KEY && w.open (b, 0, &bp) == OK && w.items.size () == 1);

	// fusion : ajouté, plus récent, plus vieux
	Entry x;
	x.title = "Nouveau";
	w.add (x);
	w.find (id)->title = "Plus récent";
	w.find (id)->changed += 100;
	int a, u;
	v.merge (w, a, u);
	CHECK (a == 1 && u == 1 && v.items.size () == 2 && v.find (id)->title == "Plus récent");
	v.merge (w, a, u);
	CHECK (a == 0 && u == 0);

	// un fichier abîmé, à n'importe quel octet, est refusé ; tronqué aussi
	CHECK (readFile (f, d));
	int seen = 0;
	for (size_t i = 0; i < d.size (); i += i < 200 ? 1 : 37)
	{
		if (i >= 93 && i < 178) continue;		// (l'enveloppe du mot de passe : essayée plus bas, elle est lente)
		std::string t = d;
		t[i] ^= 0x40;
		writeFile (b, t);
		Result r = w.open (b, other, 0);
		if (r == OK) { printf ("octet %zu accepté\n", i); seen++; }
	}
	CHECK (seen == 0);
	std::string t = d;
	t[100] ^= 1;
	writeFile (b, t);
	CHECK (w.open (b, other, 0) != OK && w.open (b, 0, &good) != OK);
	for (size_t k : { 0ul, 5ul, 100ul, 205ul, d.size () - 1 }) { writeFile (b, d.substr (0, k)); CHECK (w.open (b, other, 0) != OK); }
	// jamais enregistré si personne ne peut le rouvrir ; l'ancien reste en .bak
	CHECK (v.setPassword ("") && v.setDeviceKey (0) && !v.save (f));
	CHECK (w.open (f + ".bak", key, 0) == OK || w.open (f + ".bak", other, 0) == OK);
	// la corbeille
	CHECK (w.open (f, other, 0) == OK);
	w.items[0].deleted = 1000;
	w.purgeOld (1000 + 50, 100);
	CHECK (w.items.size () == 1);
	w.purgeOld (1000 + 101, 100);
	CHECK (w.items.empty ());

	// le générateur : longueur, sortes, caractères clairs, équité
	std::map<char, int> count;
	for (int i = 0; i < 4000; i++)
	{
		std::string p = generate (16, G_LOWER | G_UPPER | G_DIGITS | G_SYMBOLS | G_CLEAR);
		CHECK (p.size () == 16 && p.find_first_of ("lI1O0o") == std::string::npos && p.find_first_of ("23456789") != std::string::npos);
		for (char c : generate (10, G_DIGITS)) count[c]++;
	}
	for (auto &c : count) CHECK (c.second > 3700 && c.second < 4300);
	CHECK (count.size () == 10 && generate (2, 15).size () == 4);
	printf ("%s\n%s\n%s\n", generate (20, 15).c_str (), phrase (5, true).c_str (), phrase (5, false).c_str ());
	auto level = [] (const char *s) { double x = strengthBits (s); printf ("%-28s %5.1f bits, %d\n", s, x, strengthLevel (x)); return strengthLevel (x); };
	CHECK (level ("azerty123") == 0 && level ("Soleil2024!") <= 1 && level ("voyage42") == 0 && level ("aaaaaaaaaaaa") == 0 && level ("12345678901234") == 0);
	CHECK (level ("k7#Qm2zR") >= 1 && level ("x9$Lp2!vQz7&") >= 2);
	CHECK (strengthLevel (strengthBits (generate (20, 15))) == 4 && strengthLevel (phraseBits (5)) >= 2);
	CHECK (lower ("Éléphant ÇA") == "elephant ca");
	printf (bad ? "ÉCHEC\n" : "RÉUSSI\n");
	return bad != 0;
}
