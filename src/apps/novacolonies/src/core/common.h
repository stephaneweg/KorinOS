// common.h -- ce que le cœur du jeu partage : maths de GDScript, vecteurs, grille hexagonale (Hex), formatage
// (Fmt), traductions (I18n). Portés de scripts/core/hex.gd, fmt.gd, i18n.gd du jeu Godot.
#pragma once
#include <cmath>
#include <string>
#include <vector>
#include "core/var.h"
#include "core/defs_gen.h"

// ---------------------------------------------------------------- maths (noms de GDScript)
inline double maxf (double a, double b) { return a > b ? a : b; }
inline double minf (double a, double b) { return a < b ? a : b; }
inline long maxi (long a, long b) { return a > b ? a : b; }
inline long mini (long a, long b) { return a < b ? a : b; }
inline double clampf (double v, double a, double b) { return v < a ? a : v > b ? b : v; }
inline long clampi (long v, long a, long b) { return v < a ? a : v > b ? b : v; }
inline long posmod (long a, long b) { long m = a % b; return m < 0 ? m + b : m; }
inline double fposmod (double a, double b) { double m = std::fmod (a, b); return m < 0 ? m + b : m; }
inline double lerpf (double a, double b, double t) { return a + (b - a) * t; }
inline long ceili (double v) { return (long) std::ceil (v); }
inline long floori (double v) { return (long) std::floor (v); }
inline long roundi (double v) { return (long) std::round (v); }
inline double signf (double v) { return v > 0 ? 1.0 : v < 0 ? -1.0 : 0.0; }
inline double smoothstep (double a, double b, double x)
{
	if (a == b) return x < a ? 0.0 : 1.0;
	double t = clampf ((x - a) / (b - a), 0.0, 1.0);
	return t * t * (3.0 - 2.0 * t);
}
constexpr double INF_F = 1e300;

struct V2i
{
	int x = 0, y = 0;
	V2i () {}
	V2i (int a, int b) : x (a), y (b) {}
	V2i operator+ (V2i o) const { return { x + o.x, y + o.y }; }
	V2i operator- (V2i o) const { return { x - o.x, y - o.y }; }
	V2i operator* (int k) const { return { x * k, y * k }; }
	bool operator== (V2i o) const { return x == o.x && y == o.y; }
	bool operator!= (V2i o) const { return !(*this == o); }
	V2i &operator+= (V2i o) { x += o.x; y += o.y; return *this; }
	Var var () const { return A ({ x, y }); }
};

struct V2
{
	double x = 0, y = 0;
	V2 () {}
	V2 (double a, double b) : x (a), y (b) {}
	V2 operator+ (V2 o) const { return { x + o.x, y + o.y }; }
	V2 operator- (V2 o) const { return { x - o.x, y - o.y }; }
	V2 operator* (double k) const { return { x * k, y * k }; }
	double length () const { return std::sqrt (x * x + y * y); }
	double distance_to (V2 o) const { return (*this - o).length (); }
	V2 normalized () const { double l = length (); return l > 0 ? V2 (x / l, y / l) : V2 (); }
};

struct V3
{
	double x = 0, y = 0, z = 0;
	V3 () {}
	V3 (double a, double b, double c) : x (a), y (b), z (c) {}
};

// ---------------------------------------------------------------- traductions
namespace I18n {
extern std::string language;
std::string t (const std::string &text);
std::vector<std::string> available ();
std::string display_name (const std::string &code);
void set_language (const std::string &code, bool remember = true);
void load_saved ();
std::string thousands_separator ();
std::string decimal_separator ();
void set_locale_dir (const std::string &dir);	// dossier des .po
}
inline std::string tr (const std::string &s) { return I18n::t (s); }
inline std::string tr (const Var &s) { return I18n::t (s.s ()); }
inline std::string tr (const char *s) { return I18n::t (s); }

// ---------------------------------------------------------------- grille hexagonale
namespace Hex {
constexpr double SQRT3 = 1.7320508075688772;
extern const V2i DIRS[6];
std::string key (int q, int r);
V2i parse_key (const std::string &k);
int distance (V2i a, V2i b);
V3 to_world (int q, int r, double size = Defs::HEX_SIZE);
V2i from_world (V3 p, double size = Defs::HEX_SIZE);
V2i round_axial (double qf, double rf);
V3 corner (int i, double size = Defs::HEX_SIZE);
std::vector<V2i> ring (V2i center, int radius);
std::vector<V2i> spiral (V2i center, int radius);
}

// ---------------------------------------------------------------- formatage
namespace Fmt {
std::string num (double v);
std::string group (long n);
std::string rate (double v);
std::string dur (double seconds);
std::string cost (const Var &c);
std::string clock (double unix);
}

// chemins des ressources du jeu : « res://... » -> dossier du jeu (installé ou ~/projects/SpaceGame/game) ;
// les FBX CraftPix -> leurs glTF convertis (tools/convert_assets.sh)
std::string res (const std::string &path);
void set_res_roots (const std::string &game, const std::string &converted);
double unix_now ();	// Time.get_unix_time_from_system()
std::string user_dir ();	// user:// (dossier des sauvegardes)
std::string read_text (const std::string &path, bool *ok = nullptr);
bool write_text (const std::string &path, const std::string &text);
bool file_exists (const std::string &path);
