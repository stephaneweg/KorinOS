// shader.h -- les shaders de Godot (.gdshader, shader_type spatial ou sky) traduits en GLSL ES 3.0 au chargement :
// les fichiers du jeu sont lus tels quels. Les StandardMaterial3D du jeu deviennent aussi des gdshaders (std_shader).
// Le fragment reçoit les mêmes variables que dans Godot (ALBEDO, ALPHA, ROUGHNESS, METALLIC, SPECULAR, EMISSION, RIM,
// NORMAL et VIEW en espace vue, UV, COLOR, TIME...), puis l'éclairage commun s'applique (sauf unshaded).
#pragma once
#include <GLES3/gl3.h>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "gfx/math3d.h"
#include "gfx/texture.h"

struct UValue
{
	enum T : unsigned char { NONE, F, V2, V3, V4, I, B, TEX, M3 } t = NONE;
	float f[9] = { 0 };
	int i = 0;
	TexRef tex;
	UValue () {}
	UValue (float v) : t (F) { f[0] = v; }
	UValue (double v) : t (F) { f[0] = (float) v; }
	UValue (int v) : t (I), i (v) {}
	UValue (bool v) : t (B), i (v) {}
	UValue (Vec2 v) : t (V2) { f[0] = v.x; f[1] = v.y; }
	UValue (Vec3 v) : t (V3) { f[0] = v.x; f[1] = v.y; f[2] = v.z; }
	UValue (Vec4 v) : t (V4) { f[0] = v.x; f[1] = v.y; f[2] = v.z; f[3] = v.w; }
	UValue (TexRef tx) : t (TEX), tex (std::move (tx)) {}
};

struct UniformDecl
{
	std::string name, type;
	bool color = false;		// source_color : la valeur donnée est en sRGB, le shader la reçoit en linéaire
	bool sampler = false;
	bool filter_linear = true, mipmap = false, repeat = true, nearest = false;
	int def_tex = 0;		// 0 blanc, 1 noir
	UValue def;
};

struct GdShader
{
	enum Blend { MIX, ADD, SUB, MUL, PREMUL };
	enum Cull { BACK, FRONT, NONE };
	enum Depth { OPAQUE, ALWAYS, NEVER };
	std::string name;
	bool sky = false;
	bool unshaded = false, shadows_disabled = false, specular_disabled = false, depth_test_disabled = false;
	bool writes_alpha = false, uses_discard = false, uses_screen = false;
	Blend blend = MIX;
	Cull cull = BACK;
	Depth depth = OPAQUE;
	std::vector<UniformDecl> uniforms;
	GLuint prog = 0, depth_prog = 0;
	std::map<std::string, GLint> loc, depth_loc;
	bool ok = false;
	bool transparent () const { return writes_alpha || blend != MIX || depth == NEVER || depth_test_disabled; }	// sans test de profondeur : après les opaques, comme Godot
	GLint uloc (const std::string &n, bool depth_pass);
	const UniformDecl *decl (const std::string &n) const;
};
using ShaderRef = std::shared_ptr<GdShader>;

namespace Shaders {
ShaderRef load (const std::string &path);		// un .gdshader (mis en cache)
ShaderRef compile (const std::string &code, const std::string &name);	// un texte de shader Godot (mis en cache par texte)
std::string last_error ();
}

// Matériau : un shader et ses paramètres (comme ShaderMaterial), et une passe suivante (next_pass).
struct Material
{
	ShaderRef shader;
	std::map<std::string, UValue> params;
	int render_priority = 0;
	std::shared_ptr<Material> next_pass;
	bool no_shadow = false;	// cast_shadow = OFF
	std::shared_ptr<struct StdMat> std_src;	// le StandardMaterial3D d'origine (apply_construction)
	void set (const std::string &n, UValue v) { params[n] = std::move (v); }
	void set_color (const std::string &n, Color c, bool with_alpha);	// couleur sRGB de Godot
	float getf (const std::string &n, float def = 0) const;
	bool transparent () const { return shader && shader->transparent (); }
};
using MatRef = std::shared_ptr<Material>;

// StandardMaterial3D du jeu
struct StdMat
{
	Color albedo = Color (1, 1, 1, 1);
	TexRef albedo_tex;
	bool vertex_color = false, vertex_color_srgb = false;
	float roughness = 1.0f, metallic = 0.0f, specular = 0.5f;
	bool emission_on = false;
	Color emission = Color (0, 0, 0);
	float emission_energy = 1.0f;
	bool rim_on = false;
	float rim = 1.0f, rim_tint = 0.5f;
	bool unshaded = false, transparent = false, cull_disabled = false, no_depth_test = false;
	bool alpha_scissor = false;
	float alpha_scissor_threshold = 0.5f;
	Vec2 uv_scale = Vec2 (1, 1), uv_offset;
	bool billboard = false;
	MatRef make () const;
};
MatRef std_material (const StdMat &m);
