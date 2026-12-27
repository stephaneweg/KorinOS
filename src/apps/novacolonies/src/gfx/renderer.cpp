// renderer.cpp -- voir renderer.h.
#include "gfx/renderer.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>

#ifndef GL_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_TEXTURE_MAX_ANISOTROPY_EXT 0x84FE
#endif

Mat4 Camera::proj (float aspect) const
{
	if (ortho) return Mat4::ortho (-size * 0.5f * aspect, size * 0.5f * aspect, -size * 0.5f, size * 0.5f, znear, zfar);
	return Mat4::perspective (fov, aspect, znear, zfar);
}

void Camera::ray (float px, float py, int w, int h, Vec3 &origin, Vec3 &dir) const
{
	float nx = (px + 0.5f) / w * 2 - 1, ny = 1 - (py + 0.5f) / h * 2;
	Mat4 inv = (proj ((float) w / h) * view ()).inverse ();
	Vec4 a = inv * Vec4 (nx, ny, -1, 1), b = inv * Vec4 (nx, ny, 1, 1);
	Vec3 pa = a.xyz () / a.w, pb = b.xyz () / b.w;
	origin = ortho ? pa : xf.origin;
	dir = (pb - pa).normalized ();
}

bool Camera::project (Vec3 world, int w, int h, Vec2 &out) const
{
	Vec4 c = proj ((float) w / h) * (view () * Vec4 (world, 1));
	if (c.w <= 0.0001f) return false;
	out = Vec2 ((c.x / c.w * 0.5f + 0.5f) * w, (1 - (c.y / c.w * 0.5f + 0.5f)) * h);
	return true;
}

void RenderTarget::ensure (int nw, int nh, bool nhdr, bool with_depth)
{
	if (fbo && nw == w && nh == h && nhdr == hdr) return;
	release ();
	w = nw;
	h = nh;
	hdr = nhdr;
	glGenFramebuffers (1, &fbo);
	glBindFramebuffer (GL_FRAMEBUFFER, fbo);
	glGenTextures (1, &color);
	glBindTexture (GL_TEXTURE_2D, color);
	if (hdr) glTexImage2D (GL_TEXTURE_2D, 0, GL_RGBA16F, w, h, 0, GL_RGBA, GL_HALF_FLOAT, nullptr);
	else glTexImage2D (GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
	glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glFramebufferTexture2D (GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0);
	if (with_depth)
	{
		glGenRenderbuffers (1, &depth);
		glBindRenderbuffer (GL_RENDERBUFFER, depth);
		glRenderbufferStorage (GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, w, h);
		glFramebufferRenderbuffer (GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);
	}
	GLenum st = glCheckFramebufferStatus (GL_FRAMEBUFFER);
	if (st != GL_FRAMEBUFFER_COMPLETE) fprintf (stderr, "rendu : cible %dx%d incomplète (%x)\n", w, h, st);
}

void RenderTarget::release ()
{
	if (fbo) glDeleteFramebuffers (1, &fbo);
	if (color) glDeleteTextures (1, &color);
	if (depth) glDeleteRenderbuffers (1, &depth);
	fbo = color = depth = 0;
}

namespace Renderer {

static GLuint s_shadow_fbo, s_shadow_tex;
static const int SHADOW_SIZE = 2048;
struct Targets { RenderTarget hdr, bloom[5], bloom_tmp[5]; };
static std::map<long, Targets> s_targets;	// une série de cibles par taille (vue principale, galaxie, vignettes...)
static GLuint s_post_prog, s_bright_prog, s_blur_prog, s_blit_prog, s_clear_sky_prog;
static std::map<int, GLuint> s_samplers;
static std::string s_gpu;
static long s_frame = 0;

const char *gpu_name () { return s_gpu.c_str (); }

static GLuint build (const char *vs, const char *fs, const char *name)
{
	auto stage = [&] (GLenum t, const char *src) {
		GLuint s = glCreateShader (t);
		glShaderSource (s, 1, &src, nullptr);
		glCompileShader (s);
		GLint ok;
		glGetShaderiv (s, GL_COMPILE_STATUS, &ok);
		if (!ok)
		{
			char log[2048];
			glGetShaderInfoLog (s, sizeof log, nullptr, log);
			fprintf (stderr, "rendu : shader %s : %s\n", name, log);
		}
		return s;
	};
	GLuint p = glCreateProgram ();
	GLuint v = stage (GL_VERTEX_SHADER, vs), f = stage (GL_FRAGMENT_SHADER, fs);
	glAttachShader (p, v);
	glAttachShader (p, f);
	glLinkProgram (p);
	glDeleteShader (v);
	glDeleteShader (f);
	return p;
}

static const char *QUAD_VS = R"(#version 300 es
precision highp float;
layout(location = 0) in vec3 a_pos;
out vec2 v_uv;
void main () { v_uv = a_pos.xy * 0.5 + 0.5; gl_Position = vec4 (a_pos.xy, 0.0, 1.0); }
)";

static const char *BRIGHT_FS = R"(#version 300 es
precision highp float;
uniform sampler2D u_tex;
uniform float u_threshold;
in vec2 v_uv;
out vec4 o;
void main ()
{
	vec3 c = texture (u_tex, v_uv).rgb;
	float l = max (c.r, max (c.g, c.b));
	o = vec4 (c * max (l - u_threshold, 0.0) / max (l, 1e-4), 1.0);
}
)";

static const char *BLUR_FS = R"(#version 300 es
precision highp float;
uniform sampler2D u_tex;
uniform vec2 u_dir;
in vec2 v_uv;
out vec4 o;
void main ()
{
	const float w[5] = float[5] (0.227027, 0.1945946, 0.1216216, 0.054054, 0.016216);
	vec3 c = texture (u_tex, v_uv).rgb * w[0];
	for (int i = 1; i < 5; i++)
	{
		c += texture (u_tex, v_uv + u_dir * float (i)).rgb * w[i];
		c += texture (u_tex, v_uv - u_dir * float (i)).rgb * w[i];
	}
	o = vec4 (c, 1.0);
}
)";

// tonemap Filmic de Godot, lueur, saturation et contraste, puis sRGB
static const char *POST_FS = R"(#version 300 es
precision highp float;
uniform sampler2D u_tex;
uniform sampler2D u_b0;
uniform sampler2D u_b1;
uniform sampler2D u_b2;
uniform sampler2D u_b3;
uniform float u_exposure, u_glow, u_sat, u_contrast, u_keep_alpha;
in vec2 v_uv;
out vec4 o;
vec3 filmic (vec3 c, float white)
{
	const float eb = 2.0;
	const float A = 0.22 * eb * eb, B = 0.30 * eb, C = 0.10, D = 0.20, E = 0.01, F = 0.30;
	vec3 t = ((c * (A * c + C * B) + D * E) / (c * (A * c + B) + D * F)) - E / F;
	float w = ((white * (A * white + C * B) + D * E) / (white * (A * white + B) + D * F)) - E / F;
	return t / w;
}
vec3 to_srgb (vec3 c)
{
	c = clamp (c, 0.0, 1.0);
	return mix (c * 12.92, 1.055 * pow (c, vec3 (1.0 / 2.4)) - 0.055, step (0.0031308, c));
}
void main ()
{
	vec4 src = texture (u_tex, v_uv);
	vec3 c = src.rgb;
	vec3 glow = texture (u_b0, v_uv).rgb * 0.4 + texture (u_b1, v_uv).rgb * 0.8 + texture (u_b2, v_uv).rgb * 0.9 + texture (u_b3, v_uv).rgb * 0.6;
	glow *= u_glow;
	c = filmic (max (c * u_exposure, 0.0), 1.0);
	// lueur en « lumière douce » (Godot : GLOW_BLEND_MODE_SOFTLIGHT), sur l'image déjà ramenée à 0..1
	vec3 g = clamp (glow, 0.0, 1.0);
	c = max (vec3 (0.0), c + (2.0 * g - 1.0) * c * (1.0 - c) * step (0.0, -1.0) ) + g * (1.0 - c) * 0.9;
	vec3 s = to_srgb (c);
	s = mix (vec3 (0.5), s, u_contrast);
	float l = dot (s, vec3 (0.299, 0.587, 0.114));
	s = mix (vec3 (l), s, u_sat);
	o = vec4 (clamp (s, 0.0, 1.0), u_keep_alpha > 0.5 ? src.a : 1.0);
}
)";

static const char *BLIT_FS = R"(#version 300 es
precision highp float;
uniform sampler2D u_tex;
uniform float u_alpha;
in vec2 v_uv;
out vec4 o;
void main () { vec4 c = texture (u_tex, v_uv); o = vec4 (c.rgb, c.a * u_alpha); }
)";

bool init ()
{
	const char *r = (const char *) glGetString (GL_RENDERER);
	s_gpu = r ? r : "?";
	glGenTextures (1, &s_shadow_tex);
	glBindTexture (GL_TEXTURE_2D, s_shadow_tex);
	glTexImage2D (GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, SHADOW_SIZE, SHADOW_SIZE, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
	glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
	glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
	glGenFramebuffers (1, &s_shadow_fbo);
	glBindFramebuffer (GL_FRAMEBUFFER, s_shadow_fbo);
	glFramebufferTexture2D (GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, s_shadow_tex, 0);
	GLenum none = GL_NONE;
	glDrawBuffers (1, &none);
	glReadBuffer (GL_NONE);
	if (glCheckFramebufferStatus (GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) fprintf (stderr, "rendu : pas de carte d'ombre\n");
	glBindFramebuffer (GL_FRAMEBUFFER, 0);
	s_bright_prog = build (QUAD_VS, BRIGHT_FS, "lueur");
	s_blur_prog = build (QUAD_VS, BLUR_FS, "flou");
	s_post_prog = build (QUAD_VS, POST_FS, "tonemap");
	s_blit_prog = build (QUAD_VS, BLIT_FS, "copie");
	return s_post_prog != 0;
}

// échantillonneur selon les indications du gdshader (filtre, répétition, mipmaps)
static GLuint sampler_for (const UniformDecl *d)
{
	int key = d ? ((d->filter_linear ? 1 : 0) | (d->mipmap ? 2 : 0) | (d->repeat ? 4 : 0)) : 7;
	auto it = s_samplers.find (key);
	if (it != s_samplers.end ()) return it->second;
	GLuint s;
	glGenSamplers (1, &s);
	bool lin = key & 1, mip = key & 2, rep = key & 4;
	glSamplerParameteri (s, GL_TEXTURE_MIN_FILTER, lin ? (mip ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR) : (mip ? GL_NEAREST_MIPMAP_NEAREST : GL_NEAREST));
	glSamplerParameteri (s, GL_TEXTURE_MAG_FILTER, lin ? GL_LINEAR : GL_NEAREST);
	glSamplerParameteri (s, GL_TEXTURE_WRAP_S, rep ? GL_REPEAT : GL_CLAMP_TO_EDGE);
	glSamplerParameteri (s, GL_TEXTURE_WRAP_T, rep ? GL_REPEAT : GL_CLAMP_TO_EDGE);
	if (mip) glSamplerParameterf (s, GL_TEXTURE_MAX_ANISOTROPY_EXT, 4.0f);
	s_samplers[key] = s;
	return s;
}

struct Item
{
	Node3D *node;
	Mesh *mesh;
	const Surface *surf;
	Material *mat;
	Transform xf;
	float dist;
	Vec4 color_mul = Vec4 (1, 1, 1, 1);
	float alpha_mul = 1;
	bool transparent;
	int priority;
};

struct Frame
{
	Mat4 view, proj, inv_view;
	Vec3 cam_pos;
	float time;
	int w, h;
	Vec3 sun_dir_view, sun_col, fill_dir_view, fill_col, ambient;
	Mat4 shadow_mat;	// vue -> espace d'ombre
	bool shadow_on;
	int omni_n = 0;
	Vec4 omni_pos[8], omni_col[8];
};

static void set_mat4 (GLint l, const Mat4 &m) { if (l >= 0) glUniformMatrix4fv (l, 1, GL_FALSE, m.m); }

static void upload_value (GLint l, const UniformDecl *d, const UValue &v, int &unit)
{
	if (l < 0) return;
	float f[4] = { v.f[0], v.f[1], v.f[2], v.f[3] };
	if (d && d->color)
		for (int i = 0; i < 3; i++) f[i] = srgb_to_linear (f[i]);
	switch (v.t)
	{
	case UValue::F: glUniform1f (l, f[0]); break;
	case UValue::V2: glUniform2f (l, f[0], f[1]); break;
	case UValue::V3: glUniform3f (l, f[0], f[1], f[2]); break;
	case UValue::V4: glUniform4f (l, f[0], f[1], f[2], f[3]); break;
	case UValue::I:
	case UValue::B: glUniform1i (l, v.i); break;
	case UValue::TEX:
		glActiveTexture (GL_TEXTURE0 + unit);
		glBindTexture (GL_TEXTURE_2D, v.tex ? v.tex->id : Tex::white ()->id);
		glBindSampler (unit, sampler_for (d));
		glUniform1i (l, unit);
		unit++;
		break;
	default: break;
	}
}

// les paramètres du matériau (et leurs valeurs par défaut)
static void bind_material (GdShader &sh, Material &m, bool depth_pass, const Node3D *node)
{
	int unit = 0;
	for (auto &d : sh.uniforms)
	{
		GLint l = sh.uloc (d.name, depth_pass);
		if (l < 0) continue;
		const UValue *v = nullptr;
		if (node)
			for (auto &ip : node->instance_params)
				if (ip.first == d.name) v = &ip.second;
		if (!v)
		{
			auto it = m.params.find (d.name);
			if (it != m.params.end ()) v = &it->second;
		}
		if (d.sampler)
		{
			UValue tv = v && v->t == UValue::TEX ? *v : UValue (d.def_tex == 1 ? Tex::black () : Tex::white ());
			upload_value (l, &d, tv, unit);
		}
		else upload_value (l, &d, v ? *v : d.def, unit);
	}
}

static void bind_frame (GdShader &sh, const Frame &f, bool depth_pass)
{
	set_mat4 (sh.uloc ("VIEW_MATRIX", depth_pass), f.view);
	set_mat4 (sh.uloc ("INV_VIEW_MATRIX", depth_pass), f.inv_view);
	set_mat4 (sh.uloc ("PROJECTION_MATRIX", depth_pass), f.proj);
	GLint l;
	if ((l = sh.uloc ("TIME", depth_pass)) >= 0) glUniform1f (l, f.time);
	if ((l = sh.uloc ("VIEWPORT_SIZE", depth_pass)) >= 0) glUniform2f (l, (float) f.w, (float) f.h);
	if ((l = sh.uloc ("CAMERA_POSITION_WORLD", depth_pass)) >= 0) glUniform3f (l, f.cam_pos.x, f.cam_pos.y, f.cam_pos.z);
	if (depth_pass) return;
	if ((l = sh.uloc ("nc_sun_dir", false)) >= 0) glUniform3f (l, f.sun_dir_view.x, f.sun_dir_view.y, f.sun_dir_view.z);
	if ((l = sh.uloc ("nc_sun_color", false)) >= 0) glUniform3f (l, f.sun_col.x, f.sun_col.y, f.sun_col.z);
	if ((l = sh.uloc ("nc_fill_dir", false)) >= 0) glUniform3f (l, f.fill_dir_view.x, f.fill_dir_view.y, f.fill_dir_view.z);
	if ((l = sh.uloc ("nc_fill_color", false)) >= 0) glUniform3f (l, f.fill_col.x, f.fill_col.y, f.fill_col.z);
	if ((l = sh.uloc ("nc_ambient", false)) >= 0) glUniform3f (l, f.ambient.x, f.ambient.y, f.ambient.z);
	set_mat4 (sh.uloc ("nc_shadow_mat", false), f.shadow_mat);
	if ((l = sh.uloc ("nc_shadow_on", false)) >= 0) glUniform1f (l, f.shadow_on && !sh.shadows_disabled ? 1.f : 0.f);
	if ((l = sh.uloc ("nc_shadow_map", false)) >= 0)
	{
		glActiveTexture (GL_TEXTURE15);
		glBindTexture (GL_TEXTURE_2D, s_shadow_tex);
		glBindSampler (15, 0);
		glUniform1i (l, 15);
	}
	if ((l = sh.uloc ("nc_omni_count", false)) >= 0) glUniform1i (l, f.omni_n);
	if (f.omni_n > 0)
	{
		if ((l = sh.uloc ("nc_omni_pos", false)) >= 0) glUniform4fv (l, f.omni_n, &f.omni_pos[0].x);
		if ((l = sh.uloc ("nc_omni_color", false)) >= 0) glUniform4fv (l, f.omni_n, &f.omni_col[0].x);
	}
}

static void apply_state (GdShader &sh, bool transparent, bool depth_pass)
{
	if (sh.cull == GdShader::NONE) glDisable (GL_CULL_FACE);
	else
	{
		glEnable (GL_CULL_FACE);
		glCullFace (sh.cull == GdShader::FRONT ? GL_FRONT : GL_BACK);
	}
	if (sh.depth_test_disabled && !depth_pass) glDisable (GL_DEPTH_TEST);
	else glEnable (GL_DEPTH_TEST);
	if (depth_pass)
	{
		glDepthMask (GL_TRUE);
		glDisable (GL_BLEND);
		return;
	}
	bool write = sh.depth == GdShader::ALWAYS || (!transparent && sh.depth != GdShader::NEVER);
	glDepthMask (write ? GL_TRUE : GL_FALSE);
	if (!transparent)
	{
		glDisable (GL_BLEND);
		return;
	}
	glEnable (GL_BLEND);
	switch (sh.blend)
	{
	case GdShader::ADD: glBlendFuncSeparate (GL_SRC_ALPHA, GL_ONE, GL_ZERO, GL_ONE); break;
	case GdShader::SUB:
		glBlendEquation (GL_FUNC_REVERSE_SUBTRACT);
		glBlendFuncSeparate (GL_SRC_ALPHA, GL_ONE, GL_ZERO, GL_ONE);
		break;
	case GdShader::MUL: glBlendFuncSeparate (GL_DST_COLOR, GL_ZERO, GL_ZERO, GL_ONE); break;
	case GdShader::PREMUL: glBlendFuncSeparate (GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA); break;
	default: glBlendFuncSeparate (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA); break;
	}
	if (sh.blend != GdShader::SUB) glBlendEquation (GL_FUNC_ADD);
}

static void collect (Node3D &n, const Transform &parent, std::vector<Item> &items, Frame &f, std::vector<ProjectedLabel> *labels,
	const Camera &cam, int mask, float parent_alpha)
{
	if (!n.visible || n.freed) return;
	n.global = parent * n.local ();
	float alpha = parent_alpha;
	if (n.light && f.omni_n < 8)
	{
		Vec4 vp = f.view * Vec4 (n.global.origin, 1);
		Vec3 c = n.light_color.linear () * n.light_energy;
		f.omni_pos[f.omni_n] = Vec4 (vp.x, vp.y, vp.z, n.omni_range);
		f.omni_col[f.omni_n] = Vec4 (c.x, c.y, c.z, 1);
		f.omni_n++;
	}
	if (n.label && labels && !n.label->text.empty ())
	{
		Vec2 s;
		if (cam.project (n.global.origin, f.w, f.h, s))
		{
			Vec4 vp = f.view * Vec4 (n.global.origin, 1);
			// pixels par unité monde à cette profondeur (pour les Label3D à taille réelle)
			float ppu = cam.ortho ? f.h / cam.size : f.proj.m[5] * f.h * 0.5f / std::max (0.01f, -vp.z);
			Vec2 off = n.label->fixed_size ? n.label->offset : n.label->offset * (n.label->pixel_size * ppu);
			labels->push_back ({ n.label.get (), Vec2 (s.x + off.x, s.y - off.y), -vp.z, ppu });
		}
	}
	auto add_mesh = [&] (Mesh *mesh, const Transform &xf, Vec4 color_mul, Material *fallback = nullptr) {
		for (auto &s : mesh->surfaces)
		{
			if (s.count == 0) continue;
			Material *m = n.material_override ? n.material_override.get () : nullptr;
			if (!m && fallback) m = fallback;	// matériau des particules (prioritaire sur celui du maillage)
			size_t si = &s - mesh->surfaces.data ();
			if (!m && si < n.surface_override.size () && n.surface_override[si]) m = n.surface_override[si].get ();
			if (!m) m = s.material.get ();
			if (!m || !m->shader || !m->shader->ok) continue;
			Material *overlay = n.material_overlay ? n.material_overlay.get () : nullptr;
			for (Material *pass = m; pass; pass = pass->next_pass ? pass->next_pass.get () : (pass != overlay ? overlay : nullptr))
			{
				if (!pass->shader || !pass->shader->ok) continue;
				Item it;
				it.node = &n;
				it.mesh = mesh;
				it.surf = &s;
				it.mat = pass;
				it.xf = xf;
				Vec4 vp = f.view * Vec4 (xf.origin, 1);
				it.dist = -vp.z;
				it.color_mul = color_mul;
				it.alpha_mul = 1.0f - n.transparency;
				it.alpha_mul *= alpha;
				it.transparent = pass->transparent () || it.alpha_mul < 0.999f;
				it.priority = pass->render_priority;
				items.push_back (it);
			}
		}
	};
	if ((n.layer & mask) && n.mesh) add_mesh (n.mesh.get (), n.global, Vec4 (1, 1, 1, 1));
	if ((n.layer & mask) && n.particles && n.particles->mesh)
	{
		Particles &p = *n.particles;
		for (auto &q : p.parts)
		{
			if (q.age < 0) continue;
			float u = q.age / std::max (q.life, 1e-4f);
			Color c = p.color;
			if (!p.ramp.empty ())
			{
				float x = u * (p.ramp.size () - 1);
				int i = std::min ((int) x, (int) p.ramp.size () - 1);
				int j = std::min (i + 1, (int) p.ramp.size () - 1);
				c = c * p.ramp[i].lerp (p.ramp[j], x - i);
			}
			float sc = q.scale;
			if (!p.scale_curve.empty ())
			{
				float x = u * (p.scale_curve.size () - 1);
				int i = std::min ((int) x, (int) p.scale_curve.size () - 1);
				int j = std::min (i + 1, (int) p.scale_curve.size () - 1);
				sc *= lerpff (p.scale_curve[i], p.scale_curve[j], x - i);
			}
			Transform xf;
			if (p.local_coords) xf = n.global * Transform (Basis::from_scale (Vec3 (sc, sc, sc)), q.pos);
			else xf = Transform (Basis::from_scale (Vec3 (sc, sc, sc)), q.pos);
			Vec3 cl (srgb_to_linear (c.r), srgb_to_linear (c.g), srgb_to_linear (c.b));
			add_mesh (p.mesh.get (), xf, Vec4 (cl.x, cl.y, cl.z, c.a), p.material.get ());
		}
	}
	for (auto &c : n.children) collect (*c, n.global, items, f, labels, cam, mask, alpha);
}

static void draw_item (const Item &it, const Frame &f, bool depth_pass, GdShader *&last, long &frame_bound)
{
	GdShader &sh = *it.mat->shader;
	GLuint prog = depth_pass ? sh.depth_prog : sh.prog;
	if (!prog) return;
	if (last != &sh)
	{
		glUseProgram (prog);
		last = &sh;
		bind_frame (sh, f, depth_pass);
	}
	(void) frame_bound;
	apply_state (sh, it.transparent, depth_pass);
	bind_material (sh, *it.mat, depth_pass, it.node);
	Mat4 model = Mat4::from (it.xf);
	set_mat4 (sh.uloc ("MODEL_MATRIX", depth_pass), model);
	GLint l;
	if ((l = sh.uloc ("nc_normal_matrix", depth_pass)) >= 0)
	{
		Mat4 mv = f.view * model;
		Basis b (Vec3 (mv.m[0], mv.m[1], mv.m[2]), Vec3 (mv.m[4], mv.m[5], mv.m[6]), Vec3 (mv.m[8], mv.m[9], mv.m[10]));
		Basis nm = b.inverse ().transposed ();
		float m9[9] = { nm.c[0].x, nm.c[0].y, nm.c[0].z, nm.c[1].x, nm.c[1].y, nm.c[1].z, nm.c[2].x, nm.c[2].y, nm.c[2].z };
		glUniformMatrix3fv (l, 1, GL_FALSE, m9);
	}
	if ((l = sh.uloc ("nc_color_mul", depth_pass)) >= 0) glUniform4f (l, it.color_mul.x, it.color_mul.y, it.color_mul.z, it.color_mul.w);
	if ((l = sh.uloc ("nc_alpha_mul", depth_pass)) >= 0) glUniform1f (l, it.alpha_mul);
	glBindVertexArray (it.mesh->vao);
	glDrawElements (GL_TRIANGLES, it.surf->count, GL_UNSIGNED_INT, (void *) (uintptr_t) (it.surf->first * 4));
}

static void quad_pass (GLuint prog)
{
	glUseProgram (prog);
	glBindVertexArray (Prim::screen_quad ()->vao);
	glDrawElements (GL_TRIANGLES, 6, GL_UNSIGNED_INT, nullptr);
}

void render (Node3D &root, const Camera &cam, const Environment &env, RenderTarget &out, float time, std::vector<ProjectedLabel> *labels, int layer_mask)
{
	s_frame++;
	int w = out.w, h = out.h;
	if (w < 2 || h < 2) return;
	Targets &tg = s_targets[(long) w << 16 | h];
	RenderTarget &s_hdr = tg.hdr;
	RenderTarget *s_bloom = tg.bloom, *s_bloom_tmp = tg.bloom_tmp;
	s_hdr.ensure (w, h, true, true);
	Frame f;
	f.view = cam.view ();
	f.proj = cam.proj ((float) w / h);
	f.inv_view = Mat4::from (cam.xf);
	f.cam_pos = cam.xf.origin;
	f.time = time;
	f.w = w;
	f.h = h;
	// soleil et appoint : la lumière vient de +Z de leur base (elle éclaire vers -Z)
	Basis sun_b = Basis::from_euler (Vec3 (deg2rad (env.sun_rot_deg.x), deg2rad (env.sun_rot_deg.y), deg2rad (env.sun_rot_deg.z)));
	Basis fill_b = Basis::from_euler (Vec3 (deg2rad (env.fill_rot_deg.x), deg2rad (env.fill_rot_deg.y), deg2rad (env.fill_rot_deg.z)));
	Vec3 sun_to = sun_b.c[2].normalized (), fill_to = fill_b.c[2].normalized ();
	f.sun_dir_view = (f.view * Vec4 (sun_to, 0)).xyz ().normalized ();
	f.fill_dir_view = (f.view * Vec4 (fill_to, 0)).xyz ().normalized ();
	f.sun_col = env.sun_color.linear () * env.sun_energy;
	f.fill_col = env.fill_color.linear () * env.fill_energy;
	f.ambient = env.ambient.linear () * env.ambient_energy;
	std::vector<Item> items;
	items.reserve (4096);
	collect (root, Transform (), items, f, labels, cam, layer_mask, 1.0f);

	glFrontFace (GL_CW);	// (Godot : faces avant dans le sens horaire)
	// ---- ombre du soleil
	f.shadow_on = env.shadows;
	if (env.shadows)
	{
		Vec3 fwd = -cam.xf.basis.c[2].normalized ();
		Vec3 center = cam.xf.origin + fwd * 20.0f;
		if (fwd.y < -0.05f)
		{
			float t = -cam.xf.origin.y / fwd.y;
			if (t > 0 && t < env.shadow_distance) center = cam.xf.origin + fwd * t;
		}
		float dist_cam = (center - cam.xf.origin).length ();
		float radius = std::min (env.shadow_distance * 0.5f, std::max (18.0f, dist_cam * 0.9f));
		Transform lxf = Transform::looking_at (center + sun_to * 60.0f, center, std::fabs (sun_to.y) > 0.99f ? Vec3 (0, 0, 1) : Vec3 (0, 1, 0));
		Mat4 lview = Mat4::from (lxf.affine_inverse ());
		Mat4 lproj = Mat4::ortho (-radius, radius, -radius, radius, 0.5f, 140.0f);
		Frame sf = f;
		sf.view = lview;
		sf.proj = lproj;
		glBindFramebuffer (GL_FRAMEBUFFER, s_shadow_fbo);
		glViewport (0, 0, SHADOW_SIZE, SHADOW_SIZE);
		glDepthMask (GL_TRUE);
		glClear (GL_DEPTH_BUFFER_BIT);
		glEnable (GL_POLYGON_OFFSET_FILL);
		glPolygonOffset (1.5f, 3.0f);
		GdShader *last = nullptr;
		long fb = 0;
		for (auto &it : items)
			if (!it.transparent && it.node->cast_shadow && !it.mat->no_shadow && !it.mat->shader->unshaded)
			{
				Item ci = it;
				draw_item (ci, sf, true, last, fb);
			}
		glDisable (GL_POLYGON_OFFSET_FILL);
		// vue -> monde -> lumière -> découpe
		f.shadow_mat = lproj * lview * f.inv_view;
	}
	// ---- passe principale (HDR)
	glBindFramebuffer (GL_FRAMEBUFFER, s_hdr.fbo);
	glViewport (0, 0, w, h);
	glDepthMask (GL_TRUE);
	Vec3 bg = env.background.linear ();
	glClearColor (bg.x, bg.y, bg.z, env.transparent_bg ? 0.f : 1.f);
	glClear (GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	if (env.sky && env.sky->shader && env.sky->shader->ok && !env.transparent_bg)
	{
		GdShader &sh = *env.sky->shader;
		glDisable (GL_DEPTH_TEST);
		glDepthMask (GL_FALSE);
		glDisable (GL_BLEND);
		glDisable (GL_CULL_FACE);
		glUseProgram (sh.prog);
		Mat4 inv = (f.proj * f.view).inverse ();
		set_mat4 (sh.uloc ("nc_inv_viewproj", false), inv);
		GLint l;
		if ((l = sh.uloc ("CAMERA_POSITION_WORLD", false)) >= 0) glUniform3f (l, f.cam_pos.x, f.cam_pos.y, f.cam_pos.z);
		if ((l = sh.uloc ("TIME", false)) >= 0) glUniform1f (l, time);
		if ((l = sh.uloc ("VIEWPORT_SIZE", false)) >= 0) glUniform2f (l, (float) w, (float) h);
		bind_material (sh, *env.sky, false, nullptr);
		glBindVertexArray (Prim::screen_quad ()->vao);
		glDrawElements (GL_TRIANGLES, 6, GL_UNSIGNED_INT, nullptr);
	}
	std::vector<const Item *> opaque, trans;
	for (auto &it : items) (it.transparent ? trans : opaque).push_back (&it);
	std::stable_sort (opaque.begin (), opaque.end (), [] (const Item *a, const Item *b) { return a->mat->shader.get () < b->mat->shader.get (); });
	std::stable_sort (trans.begin (), trans.end (), [] (const Item *a, const Item *b) {
		if (a->priority != b->priority) return a->priority < b->priority;
		return a->dist > b->dist;
	});
	GdShader *last = nullptr;
	long fb = 0;
	for (auto *it : opaque) draw_item (*it, f, false, last, fb);
	for (auto *it : trans) draw_item (*it, f, false, last, fb);
	glDepthMask (GL_TRUE);
	glDisable (GL_BLEND);
	glDisable (GL_DEPTH_TEST);
	glDisable (GL_CULL_FACE);
	glBindVertexArray (0);
	for (int i = 0; i < 16; i++) glBindSampler (i, 0);
	// ---- lueur : partie lumineuse, réduite et floutée sur 4 niveaux
	int bw = std::max (1, w / 2), bh = std::max (1, h / 2);
	GLuint src = s_hdr.color;
	if (env.glow)
	{
		for (int lv = 0; lv < 4; lv++)
		{
			s_bloom[lv].ensure (bw, bh, true, false);
			s_bloom_tmp[lv].ensure (bw, bh, true, false);
			glBindFramebuffer (GL_FRAMEBUFFER, s_bloom[lv].fbo);
			glViewport (0, 0, bw, bh);
			glActiveTexture (GL_TEXTURE0);
			glBindTexture (GL_TEXTURE_2D, src);
			if (lv == 0)
			{
				glUseProgram (s_bright_prog);
				glUniform1i (glGetUniformLocation (s_bright_prog, "u_tex"), 0);
				glUniform1f (glGetUniformLocation (s_bright_prog, "u_threshold"), 1.0f);
				quad_pass (s_bright_prog);
			}
			else
			{
				glUseProgram (s_blit_prog);
				glUniform1i (glGetUniformLocation (s_blit_prog, "u_tex"), 0);
				glUniform1f (glGetUniformLocation (s_blit_prog, "u_alpha"), 1.0f);
				quad_pass (s_blit_prog);
			}
			for (int pass = 0; pass < 2; pass++)
			{
				glBindFramebuffer (GL_FRAMEBUFFER, pass == 0 ? s_bloom_tmp[lv].fbo : s_bloom[lv].fbo);
				glBindTexture (GL_TEXTURE_2D, pass == 0 ? s_bloom[lv].color : s_bloom_tmp[lv].color);
				glUseProgram (s_blur_prog);
				glUniform1i (glGetUniformLocation (s_blur_prog, "u_tex"), 0);
				glUniform2f (glGetUniformLocation (s_blur_prog, "u_dir"), pass == 0 ? 1.5f / bw : 0, pass == 0 ? 0 : 1.5f / bh);
				quad_pass (s_blur_prog);
			}
			src = s_bloom[lv].color;
			bw = std::max (1, bw / 2);
			bh = std::max (1, bh / 2);
		}
	}
	// ---- tonemap vers la cible finie
	glBindFramebuffer (GL_FRAMEBUFFER, out.fbo);
	glViewport (0, 0, w, h);
	glUseProgram (s_post_prog);
	glActiveTexture (GL_TEXTURE0);
	glBindTexture (GL_TEXTURE_2D, s_hdr.color);
	glUniform1i (glGetUniformLocation (s_post_prog, "u_tex"), 0);
	const char *bn[4] = { "u_b0", "u_b1", "u_b2", "u_b3" };
	for (int i = 0; i < 4; i++)
	{
		glActiveTexture (GL_TEXTURE1 + i);
		glBindTexture (GL_TEXTURE_2D, env.glow ? s_bloom[i].color : Tex::black ()->id);
		glUniform1i (glGetUniformLocation (s_post_prog, bn[i]), 1 + i);
	}
	glUniform1f (glGetUniformLocation (s_post_prog, "u_exposure"), env.exposure);
	glUniform1f (glGetUniformLocation (s_post_prog, "u_glow"), env.glow ? env.glow_intensity : 0.f);
	glUniform1f (glGetUniformLocation (s_post_prog, "u_sat"), env.saturation);
	glUniform1f (glGetUniformLocation (s_post_prog, "u_contrast"), env.contrast);
	glUniform1f (glGetUniformLocation (s_post_prog, "u_keep_alpha"), env.transparent_bg ? 1.f : 0.f);
	quad_pass (s_post_prog);
	glActiveTexture (GL_TEXTURE0);
}

void blit (GLuint tex, int x, int y, int w, int h, int fb_w, int fb_h, float alpha)
{
	glViewport (x, fb_h - y - h, w, h);
	glEnable (GL_BLEND);
	glBlendFunc (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	glUseProgram (s_blit_prog);
	glActiveTexture (GL_TEXTURE0);
	glBindTexture (GL_TEXTURE_2D, tex);
	glUniform1i (glGetUniformLocation (s_blit_prog, "u_tex"), 0);
	glUniform1f (glGetUniformLocation (s_blit_prog, "u_alpha"), alpha);
	quad_pass (s_blit_prog);
	glViewport (0, 0, fb_w, fb_h);
}
}
