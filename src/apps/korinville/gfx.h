// gfx.h -- Korinville : le rendu, en OpenGL ES 3.0 (GlKit sous Korin, Mesa sur le banc d'essai Linux).
//
// Tous les modèles sont dans un seul tampon de sommets (data/city.pak, tools/korinville/pack.py) et dessinés par
// instances ; une palette par kit (tableau de textures) donne les couleurs. Une image : carte d'ombre, décor (terrain,
// routes et eau calculés dans les shaders d'après des textures d'une case par texel), modèles, particules, halo de la
// nuit, puis l'interface (ui.cpp).
#pragma once
#include <stddef.h>
#include <string>
#include <vector>
#include "vmath.h"

namespace kv {

constexpr int MAPW = 80, MAPH = 72;	// le monde, en cases ; la mer est à l'est
constexpr int FINE = 4;			// texels par case des textures de rivage, d'ombre de contact et de lumière

struct ModelInfo {
	char name[33];
	int first, count;		// indices
	v3 lo, hi;
	v4 piv[16];			// membres animés : pivot et mode (pack.py)
	int layer;
};

// une instance : a = position et angle ; b = échelle (x et z), échelle y, phase, variante de palette ; tint = teinte et force
struct Inst {
	float a[4], b[4];
	uint8_t tint[4];
};
inline Inst inst (v3 p, float ry = 0, float s = 1, float phase = 0, int variant = 0)
{
	return { { p.x, p.y, p.z, ry }, { s, s, phase, (float) variant }, { 0, 0, 0, 0 } };
}

struct View {			// la caméra (orthographique, ou en perspective avec fov) : ce qu'elle regarde, sa taille, son quart de tour
	v3 at { 32, 0, 32 };
	float half = 9;		// demi-hauteur visible, en cases
	float yaw = PI / 4;
	float pitch = 0.6155f;	// (35,26° : la vraie projection isométrique)
	int w = 1280, h = 720;
	float fov = 0;		// le champ vertical, en radians : une perspective où half est la demi-hauteur vue au point visé (0 : orthographique)
	float dist () const { return fov > 0 ? half / tanf (fov / 2) : 80; }	// de l'œil au point visé
};

struct Light {
	v3 sunDir { 0.45f, 0.8f, 0.35f }, sunCol { 1, 1, 1 }, sky { .6f, .7f, .9f }, ground { .4f, .4f, .35f };
	float night = 0;	// 0 plein jour, 1 nuit
	float time = 0;
	float glow = -1;	// les lampes et les néons (< 0 : comme night)
	float indoor = 0;	// ce que perd le soleil sous un toit qu'on ne dessine pas (alpha des lumières)
};

struct Particle { v3 p; float size, alpha; uint32_t col; int kind; };	// kind : 0 rond doux, 1 étoile, 2 confetti

struct Quality { int msaa = 4; int shadow = 2048; bool bloom = true; float scale = 1; };

// un clip d'animation (section KVA1 du fichier, tools/donjonsarl/rig.py) : le modèle dont piv[0].w vaut 100 prend sa pose
// à la ligne b[2] (fractionnaire) de la texture des clips
struct ClipInfo { char name[25]; int first, count; float fps; bool loop; };

struct Gfx {
	std::vector<ModelInfo> models;
	std::vector<ClipInfo> clips;
	int clip (const char *name) const;	// -1 : inconnu
	float clipRow (int c, float t) const;	// t en secondes depuis le début du clip
	Quality q;
	const char *err = "";

	bool init (const uint8_t *pak, size_t n, std::string &e);
	int model (const char *name) const;	// -1 : inconnu
	const char *renderer () const;
	void setQuality (const Quality &nq);

	// les textures de la carte (city.cpp les refait quand la ville change)
	void setCells (const uint8_t *rgba);			// MAPW x MAPH
	void setFine (const uint8_t *rgba);			// (MAPW*FINE) x (MAPH*FINE) : distance au rivage, contact, -, -
	void setLights (const uint8_t *rgba);			// idem : lumières de la nuit

	// une image
	void begin (const View &v, const Light &l);
	bool visible (v3 p, float r) const;
	static float landHeight (float x, float z);
	void add (int model, const Inst &i) { if (model >= 0 && (size_t) model < lists.size ()) lists[(size_t) model].push_back (i); }
	void ghost (int model, const Inst &i) { if (model >= 0) ghosts.push_back ({ model, i }); }
	void particle (const Particle &p) { parts.push_back (p); }
	void render (int targetFbo, int gridMode, v4 cursor, v4 cursorCol);
	v2 project (v3 p) const;		// -> pixels, y vers le bas
	v3 ground (float px, float py) const;	// pixel -> sol (y = 0)

	// vignettes : un modèle dans une case de l'atlas
	unsigned thumbTex = 0;
	int thumb (int model, int variant = 0, float yaw = 0.6f, float zoom = 1, bool big = false);	// -> case (0..223, ou 256 + k en double : 256 px), faite au besoin
	int thumbBudget = 6;

	int drawn = 0, tris = 0;
	m4 viewProj;
	View view;
	Light light;

private:
	struct Ghost { int model; Inst i; };
	std::vector<std::vector<Inst>> lists;
	std::vector<Ghost> ghosts;
	std::vector<Particle> parts;
	void drawLists (unsigned prog, bool shadow);
	void targets (int w, int h);
};

extern Gfx G;

// un autre jeu peut ajouter, avant init, des membres animés (dans VS_MODEL : d, n, m, t, i_b, i_tint) et des sols (dans
// FS_LAND : kind, vr, w, f, n1, n2, n3, c, spec) : src/apps/korinarcade/world.cpp
extern const char *gfxLimb, *gfxFloor, *gfxFloorFn;

unsigned makeProgram (const char *vs, const char *fs, std::string &err);

}
