// var.h -- une valeur dynamique à la façon du Variant de Godot : nul, booléen, entier, réel, texte, tableau,
// dictionnaire. Tableaux et dictionnaires sont partagés par référence (comme dans GDScript) : copier un Var copie la
// référence, duplicate() fait une copie. Les dictionnaires gardent l'ordre d'insertion (comme Godot), ce qui rend
// les parcours et les sauvegardes déterministes. Sert à l'état du jeu (sauvegarde JSON) et aux données de Defs.
#pragma once
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

struct Var;
using Array = std::vector<Var>;
struct Dict;

struct Var
{
	enum Type : uint8_t { NIL, BOOL, INT, FLOAT, STR, ARR, DICT };
	Type t = NIL;
	int64_t i_ = 0;
	double f_ = 0.0;
	std::shared_ptr<std::string> s_;
	std::shared_ptr<Array> a_;
	std::shared_ptr<Dict> d_;

	Var () {}
	Var (bool b) : t (BOOL), i_ (b) {}
	Var (int v) : t (INT), i_ (v) {}
	Var (long v) : t (INT), i_ (v) {}
	Var (long long v) : t (INT), i_ (v) {}
	Var (unsigned v) : t (INT), i_ (v) {}
	Var (double v) : t (FLOAT), f_ (v) {}
	Var (float v) : t (FLOAT), f_ (v) {}
	Var (const char *s) : t (STR), s_ (std::make_shared<std::string> (s)) {}
	Var (const std::string &s) : t (STR), s_ (std::make_shared<std::string> (s)) {}
	Var (std::string &&s) : t (STR), s_ (std::make_shared<std::string> (std::move (s))) {}

	static Var array (std::initializer_list<Var> l = {});
	static Var array_of (Array &&a);
	static Var dict ();
	static Var dict (std::initializer_list<std::pair<const char *, Var>> l);

	bool is_nil () const { return t == NIL; }
	bool is_num () const { return t == INT || t == FLOAT || t == BOOL; }
	bool is_str () const { return t == STR; }
	bool is_arr () const { return t == ARR; }
	bool is_dict () const { return t == DICT; }

	// conversions (comme float(), int(), str(), bool() de GDScript)
	double f () const;
	int64_t i () const;
	int ii () const { return (int) i (); }
	std::string s () const;		// str()
	const std::string &sref () const;	// le texte (vide si ce n'en est pas un)
	bool b () const;		// vrai au sens de GDScript

	// conteneurs
	int size () const;
	bool empty () const { return size () == 0; }
	Var &operator[] (const Var &k);		// dictionnaire : crée la clé si besoin ; tableau : indice
	Var &operator[] (const char *k) { return (*this)[Var (k)]; }
	Var &operator[] (int idx);
	const Var &at (const Var &k) const;	// lecture sans créer (nul si absent)
	const Var &at (int idx) const;
	const Var &at (const char *k) const;			// sans construire de Var pour la clé
	const Var &operator() (const char *k) const & { return at (k); }	// lecture courte : c("id").i ()
	const Var &operator() (const Var &k) const & { return at (k); }
	Var operator() (const char *k) && { return at (k); }			// (sur un temporaire : une copie)
	Var operator() (const Var &k) && { return at (k); }
	Var get (const char *k, const Var &def = Var ()) const { const Var &v = at_or_null (k); return v.is_nil () && !has (k) ? def : v; }
	bool has (const char *k) const;
	const Var &at_or_null (const char *k) const { return at (k); }
	Var get (const Var &k, const Var &def = Var ()) const;
	bool has (const Var &k) const;		// dictionnaire : la clé ; tableau : la valeur (« in »)
	bool erase (const Var &k);		// dictionnaire : la clé ; tableau : la première valeur égale
	bool erase_ref (const Var &v);		// tableau : retire cet élément même (même dictionnaire)
	void append (const Var &v);
	void push_front (const Var &v);
	Var pop_back ();
	Var pop_front ();
	void remove_at (int idx);
	void insert (int idx, const Var &v);
	void clear ();
	int find (const Var &v) const;
	Array keys () const;
	Array values () const;
	Array &arr () &;			// le tableau (le crée si nul)
	const Array &arr () const &;
	Array arr () &&;			// sur un temporaire : une copie (le temporaire meurt avant une boucle for)
	Dict &dct () &;
	const Dict &dct () const &;
	Dict dct () &&;
	Var duplicate (bool deep = false) const;
	void merge (const Var &other, bool overwrite = false);

	bool operator== (const Var &o) const;
	bool operator!= (const Var &o) const { return !(*this == o); }
	bool operator< (const Var &o) const;
	bool same_ref (const Var &o) const;

	// arithmétique (pour d[k] += x)
	Var &operator+= (double v);
	Var &operator-= (double v);
	Var &operator+= (int v);
	Var &operator+= (const Var &v);
};

Var operator+ (const Var &a, const Var &b);

struct Dict
{
	std::vector<std::pair<Var, Var>> items;
	std::unordered_map<std::string, int> index;	// clé encodée -> rang dans items
	static std::string key_of (const Var &k);
	int find (const Var &k) const;
	Var &slot (const Var &k);
	bool erase (const Var &k);
	void rebuild ();
};

// construction courte : D({{"a", 1}, {"b", "x"}}), A({1, 2, 3})
inline Var D (std::initializer_list<std::pair<const char *, Var>> l) { return Var::dict (l); }
inline Var D () { return Var::dict (); }
inline Var A (std::initializer_list<Var> l = {}) { return Var::array (l); }

// JSON (comme JSON.stringify / JSON.parse_string de Godot ; les entiers restent entiers)
std::string json_stringify (const Var &v, const std::string &indent = "");
Var json_parse (const std::string &text, bool *ok = nullptr);

// formatage « texte % [valeurs] » de GDScript : %s %d %f %.2f %02d %5.1f %x %% ...
std::string fmt (const std::string &f, std::initializer_list<Var> args);
std::string fmt_arr (const std::string &f, const Array &args);

// petites fonctions de GDScript
std::string join (const Array &parts, const std::string &sep);
std::string join (const std::vector<std::string> &parts, const std::string &sep);
std::vector<std::string> split (const std::string &s, const std::string &sep);
std::string replace_all (std::string s, const std::string &from, const std::string &to);
std::string to_upper (const std::string &s);
std::string strip (const std::string &s);
bool starts_with (const std::string &s, const std::string &p);
bool ends_with (const std::string &s, const std::string &p);
int utf8_len (const std::string &s);
std::string utf8_substr (const std::string &s, int from, int len = -1);
