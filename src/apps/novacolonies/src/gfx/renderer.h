// renderer.h -- le rendu 3D (OpenGL ES 3) : ombre du soleil, ciel, opaques, transparents triés, lueur, tonemap.
// L'environnement reprend celui de main.gd (ciel de sky.gdshader, ambiance couleur, soleil + appoint, Filmic,
// glow, saturation et contraste).
#pragma once
#include <GLES3/gl3.h>
#include <string>
#include <vector>
#include "gfx/scene.h"

struct Camera
{
	Transform xf;			// global (regarde vers -Z)
	float fov = 75.0f;		// vertical, degrés (Camera3D.fov)
	float znear = 0.05f, zfar = 4000.0f;
	bool ortho = false;
	float size = 10.0f;
	Mat4 view () const { return Mat4::from (xf.affine_inverse ()); }
	Mat4 proj (float aspect) const;
	// rayon partant de l'écran (pixels de la vue de w × h)
	void ray (float px, float py, int w, int h, Vec3 &origin, Vec3 &dir) const;
	bool project (Vec3 world, int w, int h, Vec2 &out) const;	// faux : derrière la caméra
};

struct Environment
{
	MatRef sky;			// matériau d'un shader de type sky (nul : fond uni)
	Color background = Color (0, 0, 0);
	Color ambient = Color (0.62f, 0.66f, 0.82f);
	float ambient_energy = 0.6f;
	Vec3 sun_rot_deg = Vec3 (-52, -38, 0);	// DirectionalLight3D.rotation_degrees
	Color sun_color = Color (1.0f, 0.95f, 0.86f);
	float sun_energy = 1.3f;
	bool shadows = true;
	float shadow_distance = 80.0f;
	Vec3 fill_rot_deg = Vec3 (-35, 140, 0);
	Color fill_color = Color (0.6f, 0.7f, 1.0f);
	float fill_energy = 0.3f;
	float exposure = 1.05f;
	bool glow = true;
	float glow_intensity = 0.55f;
	float saturation = 1.15f, contrast = 1.05f;
	bool transparent_bg = false;	// cible avec alpha (cinématique AR, vignettes)
};

struct RenderTarget
{
	GLuint fbo = 0, color = 0, depth = 0;
	int w = 0, h = 0;
	bool hdr = false;
	void ensure (int w, int h, bool hdr, bool with_depth = true);
	void release ();
};

// un texte 3D projeté (Label3D), dessiné par l'interface après le rendu
struct ProjectedLabel
{
	Label3D *label;
	Vec2 screen;
	float depth;
	float scale;
};

namespace Renderer {
bool init ();
// rend la scène dans out (texture couleur sRGB 8 bits finie, prête à dessiner) ; labels : les Label3D visibles
void render (Node3D &root, const Camera &cam, const Environment &env, RenderTarget &out, float time,
	std::vector<ProjectedLabel> *labels = nullptr, int layer_mask = 0x7fffffff);
// recopie une texture couleur dans le cadre courant (rectangle de pixels, origine en haut à gauche)
void blit (GLuint tex, int x, int y, int w, int h, int fb_w, int fb_h, float alpha = 1.0f);
const char *gpu_name ();
}
