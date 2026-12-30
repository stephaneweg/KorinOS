// core.h -- Grimoire : ce dont tout le moteur se sert. Un jeu (ses fichiers, empilables comme des .wad), les expressions
// des règles (« 1d20 + mod + prof ») et les dés. Rien ici ne connaît Korin, GL ni un jeu précis.
#pragma once
#include <stdint.h>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "ui/json.hpp"

namespace gr {

typedef json::Value Val;
struct Json { json::Doc d; const Val &operator* () const { return d.root (); } const Val *operator-> () const { return &d.root (); } };

// Un jeu : un dossier, ou un fichier .grim (tools/grimoire/mkgame.py). On en empile plusieurs : le dernier ajouté passe
// devant, fichier par fichier (un « mod » ne contient que ce qu'il remplace).
class Files
{
public:
	bool add (const std::string &path, std::string &err);
	bool read (const std::string &name, std::string &out) const;
	bool json (const std::string &name, Json &j, std::string &err) const;	// (commentaires et virgules finales admis)
	bool empty () const { return layers.empty (); }
private:
	struct Ent { uint32_t off, size; };
	struct Layer { std::string path; bool dir = false; std::map<std::string, Ent> toc; };
	std::vector<Layer> layers;
};
bool slurp (const std::string &path, std::string &out);
bool spit (const std::string &path, const std::string &data);

// les dés : tirés par le moteur, jamais par le LLM ; ce qui est sorti est gardé pour l'écran et le journal
struct Die { int faces, value; bool dropped = false; };
struct Dice {
	uint64_t s = 0x853c49e6748fea9bull;
	void seed (uint64_t v) { s = v | 1; next (); }
	uint32_t next ();
	int roll (int faces) { return faces < 1 ? 0 : 1 + (int) (next () % (uint32_t) faces); }	// (biais < 1e-7)
};
extern Dice D;

struct Roll {
	double total = 0;
	std::vector<Die> dice;
	int first = 0;		// la valeur gardée du premier dé : le 20 et le 1 naturels
	std::string err;
};
// nombres, noms (vars), + - * / %, comparaisons, and or not, NdM, min max floor ceil abs. adv : > 0 avantage, < 0
// désavantage, sur le premier dé. mult : nombre de dés multiplié (un coup critique).
typedef std::function<double (const std::string &)> Vars;
Roll eval (const std::string &expr, const Vars &vars, int adv = 0, int mult = 1);

std::string str (const char *f, ...) __attribute__ ((format (printf, 1, 2)));
std::string fold (const std::string &s);	// minuscules, sans accents : pour comparer ce que dit un LLM
bool same (const std::string &a, const std::string &b);
std::string replaceAll (std::string s, const std::string &a, const std::string &b);
std::string quote (const std::string &s);	// une chaîne JSON, guillemets compris
}
