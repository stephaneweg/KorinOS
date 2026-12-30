// gfx.cpp -- Korinville : le rendu (voir gfx.h).
#include "gfx.h"
#include <GLES3/gl3.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <map>

namespace kv {

Gfx G;
const char *gfxLimb, *gfxFloor, *gfxFloorFn;

// --- shaders ----------------------------------------------------------------------------------------------------------

static const char *HEAD = "#version 300 es\nprecision highp float;\nprecision highp int;\nprecision highp sampler2DShadow;\nprecision mediump sampler2DArray;\n";

// l'éclairage, commun au terrain et aux modèles : soleil avec ombre, ciel, sol, lumières de la ville la nuit
static const char *LIT = R"(
uniform vec3 u_sunDir, u_sunCol, u_sky, u_ground;
uniform float u_night, u_time, u_glow, u_indoor;
uniform mat4 u_shadowMat;
uniform vec4 u_shadowOn;	// x : texel, y : force
uniform vec2 u_map;
uniform highp sampler2DShadow u_shadow;
uniform sampler2D u_lights, u_noise;
float shadowAt (vec3 p, float ndl)
{
	if (u_shadowOn.y <= 0.0) return 1.0;
	vec4 q = u_shadowMat * vec4 (p, 1.0);
	vec3 c = q.xyz * 0.5 + 0.5;
	if (c.x < 0.0 || c.y < 0.0 || c.x > 1.0 || c.y > 1.0 || c.z > 1.0) return 1.0;
	c.z -= 0.0006 + 0.0012 * (1.0 - ndl);
	float t = u_shadowOn.x, s = 0.0;
	s += texture (u_shadow, c + vec3 (-t, -t, 0.0) * 0.9);
	s += texture (u_shadow, c + vec3 (t, -t, 0.0) * 0.9);
	s += texture (u_shadow, c + vec3 (-t, t, 0.0) * 0.9);
	s += texture (u_shadow, c + vec3 (t, t, 0.0) * 0.9);
	s += texture (u_shadow, c + vec3 (0.0, -1.7 * t, 0.0));
	s += texture (u_shadow, c + vec3 (0.0, 1.7 * t, 0.0));
	s += texture (u_shadow, c + vec3 (-1.7 * t, 0.0, 0.0));
	s += texture (u_shadow, c + vec3 (1.7 * t, 0.0, 0.0));
	return mix (1.0, s * 0.125, u_shadowOn.y);
}
float clouds (vec2 p)
{
	float n = texture (u_noise, p * 0.011 + vec2 (u_time * 0.0011, u_time * 0.0006)).r;
	return 1.0 - 0.28 * smoothstep (0.55, 0.78, n) * (1.0 - u_night);
}
vec3 shade (vec3 alb, vec3 p, vec3 n, float ao, float spec)
{
	float d = dot (n, u_sunDir), ndl = max (d, 0.0);
	float s = ndl > 0.0 ? shadowAt (p, ndl) : 0.0;
	s *= clouds (p.xz);
	vec3 amb = mix (u_ground, u_sky, n.y * 0.5 + 0.5) * mix (0.35, 1.0, ao);
	vec3 l = u_sunCol * (ndl * s) + amb;
	vec4 lt = texture (u_lights, p.xz / u_map);
	vec3 lamp = lt.rgb;
	l *= 1.0 - u_indoor * lt.a;
	l += lamp * lamp * (u_glow * 2.6 * exp (-max (p.y, 0.0) * 0.9)) * (0.55 + 0.45 * n.y * n.y);
	vec3 c = alb * l;
	if (spec > 0.0) {
		vec3 h = normalize (u_sunDir + vec3 (0.577, 0.577, 0.577));
		c += u_sunCol * (pow (max (dot (n, h), 0.0), 40.0) * spec * s);
	}
	return c;
}
vec3 tone (vec3 c)
{
	c = max (c, 0.0);
	float m = max (c.r, max (c.g, c.b));
	if (m > 0.78) { float k = 0.78 + 0.22 * (1.0 - exp (-(m - 0.78) / 0.30)); vec3 q = c * (k / m); c = mix (q, vec3 (k), 0.25 * (1.0 - exp (-(m - 0.78)))); }
	return sqrt (c);
}
)";

static const char *VS_MODEL = R"(
layout (location = 0) in vec3 a_pos;
layout (location = 1) in uvec2 a_limb;
layout (location = 2) in vec4 a_nrm;
layout (location = 3) in uvec4 a_pal;
layout (location = 4) in vec4 i_a;
layout (location = 5) in vec4 i_b;
layout (location = 6) in vec4 i_tint;
uniform mat4 u_vp;
uniform vec4 u_piv[16];
uniform float u_scale, u_tm;
uniform sampler2DArray u_pal;
//SKIN
out vec3 v_p, v_n, v_col;
out vec3 v_e;	// émission, occlusion, graine
flat out vec4 v_tint;
mat2 r2 (float a) { float c = cos (a), s = sin (a); return mat2 (c, s, -s, c); }
void main ()
{
	vec3 p = a_pos * u_scale, n = a_nrm.xyz;
	int l = int (a_limb.x);
	//SKINNED
	if (l > 0) {
		vec4 q = u_piv[l];
		int m = int (q.w + 0.5);
		float t = u_tm + i_b.z * 6.2832;
		vec3 d = p - q.xyz;
		if (m == 1) { mat2 r = r2 (t * 0.8); d.xz = r * d.xz; n.xz = r * n.xz; }		// tourne à plat (enseigne, manège)
		else if (m == 2) { mat2 r = r2 (t * 1.5); d.xy = r * d.xy; n.xy = r * n.xy; }		// des pales face à z
		else if (m == 3) { mat2 r = r2 (sin (t * 9.0) * 0.75); d.yz = r * d.yz; n.yz = r * n.yz; }	// jambe, un pas
		else if (m == 4) { mat2 r = r2 (-sin (t * 9.0) * 0.75); d.yz = r * d.yz; n.yz = r * n.yz; }
		else if (m == 5) { float s = sin (t * 1.7 + i_a.x + i_a.z) * 0.035 + sin (t * 0.6 + i_a.z) * 0.02; d.x += s * d.y; d.z += s * 0.6 * d.y; }	// le vent
		else if (m == 6) { mat2 r = r2 (t * 0.25); d.xy = r * d.xy; n.xy = r * n.xy; }		// la grande roue
		else if (m == 7) { vec2 o = q.xy - u_piv[1].xy; d.xy += r2 (t * 0.25) * o - o; }	// ses nacelles, droites
		else if (m == 8) { d.y += sin (t * 2.0) * 0.04; }
		else if (m == 9) { float s = sin (t * 5.0 + p.x * 14.0) * 0.045; d.z += s * smoothstep (0.0, 0.25, abs (d.x)); }	// un drapeau
		//LIMB
		p = q.xyz + d;
	}
	p *= vec3 (i_b.x, i_b.y, i_b.x);
	n = normalize (n / vec3 (i_b.x, max (i_b.y, 0.05), i_b.x));
	mat2 r = r2 (-i_a.w);
	p.xz = r * p.xz; n.xz = r * n.xz;
	p += i_a.xyz;
	v_p = p; v_n = n;
	vec4 c = texelFetch (u_pal, ivec3 (int (a_pal.x), int (a_pal.y), int (a_pal.z) + (a_pal.w > 0u ? int (i_b.w + 0.5) : 0)), 0);
	v_col = c.rgb * c.rgb;
	v_e = vec3 (c.a, float (a_limb.y) / 255.0, i_b.z);
	v_tint = i_tint;
	gl_Position = u_vp * vec4 (p, 1.0);
}
)";
static const char *FS_MODEL = R"(
in vec3 v_p, v_n, v_col;
in vec3 v_e;
flat in vec4 v_tint;
uniform float u_alpha;
out vec4 o;
void main ()
{
	vec3 n = normalize (v_n);
	vec3 alb = mix (v_col, v_tint.rgb * v_tint.rgb, v_tint.a);
	bool glass = v_e.x > 0.4 && v_e.x < 0.6;
	vec3 c = shade (alb, v_p, n, v_e.y, glass ? 0.7 : 0.05);
	if (v_e.x > 0.4 && u_glow > 0.01) {
		if (glass) {
			vec3 k = floor (v_p * vec3 (2.6, 3.1, 2.6) + n * 0.31 + 0.13);
			float h = fract (sin (dot (k, vec3 (12.99, 78.23, 37.72)) + v_e.z * 9.0) * 43758.5453);
			float on = step (0.42, h) * smoothstep (h * 0.5, h * 0.5 + 0.35, u_night);
			c += mix (vec3 (1.25, 0.78, 0.30), vec3 (0.75, 0.95, 1.2), step (0.88, h)) * (on * (0.55 + 0.5 * h));
		} else c += v_col * (1.7 * u_glow);
	}
	o = vec4 (tone (c), u_alpha);
}
)";
static const char *SKIN = "uniform highp sampler2D u_anim;\n", *SKINNED = R"(
	if (u_piv[0].w > 50.0) {	// un corps articulé : la matrice de ce sommet, entre deux images du clip
		int r = int (max (i_b.z, 0.0)), r1 = min (r + 1, textureSize (u_anim, 0).y - 1), x = l * 3;
		float k = fract (i_b.z);
		vec4 q = vec4 (p, u_piv[0].x);
		vec4 A = mix (texelFetch (u_anim, ivec2 (x, r), 0), texelFetch (u_anim, ivec2 (x, r1), 0), k);
		vec4 B = mix (texelFetch (u_anim, ivec2 (x + 1, r), 0), texelFetch (u_anim, ivec2 (x + 1, r1), 0), k);
		vec4 C = mix (texelFetch (u_anim, ivec2 (x + 2, r), 0), texelFetch (u_anim, ivec2 (x + 2, r1), 0), k);
		p = vec3 (dot (A, q), dot (B, q), dot (C, q));
		n = vec3 (dot (A.xyz, n), dot (B.xyz, n), dot (C.xyz, n));
		l = 0;
	}
)";
static const char *FS_DEPTH = "void main () {}\n";
static const char *VS_DEPTH_TAIL = nullptr;	// (le même vertex shader : les membres animés font une ombre juste)

static const char *VS_LAND = R"(
layout (location = 0) in vec3 a_pos;
uniform mat4 u_vp;
out vec3 v_p;
void main () { v_p = a_pos; gl_Position = u_vp * vec4 (a_pos, 1.0); }
)";
static const char *FS_LAND = R"(
in vec3 v_p;
uniform sampler2D u_cells, u_fine;
uniform vec4 u_cur, u_curCol;	// cases visées : x0 z0 x1 z1
uniform int u_grid;
uniform float u_px;		// une case, en pixels
out vec4 o;
//FLOORFN
float bx (vec2 p, vec2 c, vec2 h) { vec2 d = abs (p - c) - h; return length (max (d, 0.0)) + min (max (d.x, d.y), 0.0); }
float ln (float d, float w) { float a = 0.75 / u_px; return 1.0 - smoothstep (w - a, w + a, abs (d)); }
float st (float d) { float a = 0.75 / u_px; return smoothstep (-a, a, d); }
void main ()
{
	vec2 w = v_p.xz, ic = floor (w), f = w - ic;
	bool inside = w.x >= 0.0 && w.y >= 0.0 && w.x < u_map.x && w.y < u_map.y;
	vec4 cell = inside ? texelFetch (u_cells, ivec2 (ic), 0) : vec4 (0.0);
	vec4 fine = texture (u_fine, clamp (w / u_map, 0.001, 0.999));
	int kind = !inside && ic.x == 2.0 ? 5 : int (cell.r * 255.0 + 0.5), mask = int (cell.g * 255.0 + 0.5), vr = int (cell.b * 255.0 + 0.5), fl = int (cell.a * 255.0 + 0.5);
	float n1 = texture (u_noise, w * 0.045).r, n2 = texture (u_noise, w * 0.31 + 0.37).r, n3 = texture (u_noise, w * 1.7).r;
	vec3 nrm = vec3 (0.0, 1.0, 0.0);
	float spec = 0.0;
	// l'herbe : trois verts, des touffes
	vec3 g = mix (vec3 (0.215, 0.420, 0.110), vec3 (0.330, 0.545, 0.150), smoothstep (0.30, 0.70, n1));
	g = mix (g, vec3 (0.430, 0.610, 0.180), smoothstep (0.52, 0.86, n2) * 0.45);
	g *= 0.90 + 0.20 * n3;
	bool locked = (fl & 1) != 0 || !inside;
	if (locked) g = mix (g, vec3 (0.155, 0.330, 0.130), 0.45);
	vec3 c = g;
	float sh = (fine.r - 0.5) * 8.0;	// cases jusqu'au rivage, > 0 sur la terre
	float sandy = 1.0 - smoothstep (0.75, 1.15, sh + (n2 - 0.5) * 0.7);
	vec3 sand = mix (vec3 (0.80, 0.63, 0.38), vec3 (0.90, 0.75, 0.50), n2) * (0.93 + 0.14 * n3);
	sand *= mix (0.62, 1.0, smoothstep (0.05, 0.42, sh));	// (mouillé)
	c = mix (c, sand, sandy);
	if (kind == 1) {	// une route : asphalte, trottoirs, marques ; mask : bits E S O N, puis 16.. passage piéton par côté
		bool e = (mask & 1) != 0, s = (mask & 2) != 0, ow = (mask & 4) != 0, nn = (mask & 8) != 0;
		int arms = int (e) + int (s) + int (ow) + int (nn);
		const float H = 0.335;
		float d; float along = 0.0, off = 9.0;
		bool corner = arms == 2 && e != ow;
		vec2 cp = vec2 (e ? 1.0 : 0.0, s ? 1.0 : 0.0);
		if (corner) {
			float r = length (f - cp);
			d = abs (r - 0.5) - H; off = r - 0.5;
			along = atan (abs (f.y - cp.y), abs (f.x - cp.x)) / 1.5708;
		} else {
			d = arms == 1 || arms == 0 ? length (f - 0.5) - H : bx (f, vec2 (0.5), vec2 (H));
			if (e) d = min (d, bx (f, vec2 (1.0, 0.5), vec2 (0.5, H)));
			if (ow) d = min (d, bx (f, vec2 (0.0, 0.5), vec2 (0.5, H)));
			if (s) d = min (d, bx (f, vec2 (0.5, 1.0), vec2 (H, 0.5)));
			if (nn) d = min (d, bx (f, vec2 (0.5, 0.0), vec2 (H, 0.5)));
			// les angles rentrants arrondis
			vec2 q = abs (f - 0.5) - H;
			bool qx = f.x > 0.5 ? e : ow, qy = f.y > 0.5 ? s : nn;
			if (qx && qy && q.x > 0.0 && q.y > 0.0) { const float R = 0.10; vec2 k = vec2 (R) - q; if (k.x > 0.0 && k.y > 0.0) d = R - length (k); }
			if (arms <= 2) { bool hz = e || ow; off = hz ? f.y - 0.5 : f.x - 0.5; along = hz ? f.x : f.y; if (arms == 1 && ((e && f.x < 0.5) || (ow && f.x > 0.5) || (s && f.y < 0.5) || (nn && f.y > 0.5))) off = 9.0; }
		}
		vec3 asph = vec3 (0.092, 0.098, 0.125) * (0.90 + 0.22 * n3) * (0.93 + 0.14 * n1);
		asph = mix (asph, asph * 0.80, smoothstep (0.10, 0.0, abs (abs (off) - 0.17)) * 0.5);	// (les roues)
		float mk = 0.0;
		int cw = mask >> 4;
		bool cross_ = false;
		if (cw != 0) {
			float a = 9.0, b = 0.0;
			if ((cw & 1) != 0 && f.x > 0.60) a = f.x - 0.80, b = f.y;
			if ((cw & 4) != 0 && f.x < 0.40) a = f.x - 0.20, b = f.y;
			if ((cw & 2) != 0 && f.y > 0.60) a = f.y - 0.80, b = f.x;
			if ((cw & 8) != 0 && f.y < 0.40) a = f.y - 0.20, b = f.x;
			if (a < 5.0) { cross_ = true; float sx = abs (fract ((b - 0.5) * 7.4 + 0.5) - 0.5) / 7.4; mk = ln (sx, 0.033) * ln (a, 0.085); }
		}
		if (!cross_ && off < 5.0) mk = ln (off, 0.013) * ln (abs (fract (along * 2.0 + 0.5) - 0.5) / 2.0, 0.145);
		asph = mix (asph, vec3 (0.86, 0.86, 0.80), mk * 0.88);
		asph *= mix (1.0, 0.58, smoothstep (-0.055, 0.0, d));	// (l'ombre de la bordure)
		// le trottoir : des dalles, une bordure claire
		vec2 tl = abs (fract (w * 4.0) - 0.5);
		vec3 side = vec3 (0.56, 0.55, 0.56) * (0.92 + 0.13 * n3) * (1.0 - 0.17 * smoothstep (0.465, 0.49, max (tl.x, tl.y)));
		side = mix (side, vec3 (0.80, 0.79, 0.77), ln (d - 0.022, 0.018));
		c = mix (asph, side, st (d));
		// le trottoir s'arrête au bord de l'herbe
		spec = 0.03;
	} else if (kind == 2) {	// dallage
		vec2 q = w * 2.0; vec2 tl = abs (fract (q) - 0.5);
		float k = hash_ (floor (q));
		c = mix (vec3 (0.60, 0.565, 0.53), vec3 (0.68, 0.635, 0.58), k) * (0.94 + 0.12 * n3);
		c *= 1.0 - 0.20 * smoothstep (0.455, 0.485, max (tl.x, tl.y));
	} else if (kind == 3) {	// un champ
		float r = 0.5 + 0.5 * cos (w.x * 6.2832 * 3.0);
		c = mix (vec3 (0.165, 0.085, 0.045), vec3 (0.345, 0.190, 0.105), r) * (0.82 + 0.36 * n3);
		nrm = normalize (vec3 (sin (w.x * 6.2832 * 3.0) * 0.45, 1.0, 0.0));
	} else if (kind == 4) {	// terre battue
		c = mix (vec3 (0.50, 0.345, 0.205), vec3 (0.60, 0.43, 0.27), n2) * (0.90 + 0.2 * n3);
	} else if (kind == 5) {	// ballast
		c = mix (vec3 (0.30, 0.285, 0.29), vec3 (0.43, 0.41, 0.40), n3);
		c = mix (g, c, 1.0 - smoothstep (0.36, 0.48, abs (f.x - 0.5) + (n2 - 0.5) * 0.16));
	} else if (kind == 6) {	// pelouse tondue
		float k = step (0.5, fract ((w.x + w.y) * 0.75));
		c = mix (vec3 (0.255, 0.500, 0.135), vec3 (0.320, 0.575, 0.170), k) * (0.92 + 0.16 * n3);
	} else if (kind == 7) {	// bitume (industrie, parking)
		c = vec3 (0.27, 0.275, 0.31) * (0.88 + 0.24 * n3);
		vec2 tl = abs (fract (w) - 0.5); c *= 1.0 - 0.12 * smoothstep (0.475, 0.49, max (tl.x, tl.y));
	} else if (kind == 8) {	// planches (port)
		float k = abs (fract (w.x * 5.0) - 0.5); c = mix (vec3 (0.47, 0.29, 0.165), vec3 (0.60, 0.39, 0.23), hash_ (vec2 (floor (w.x * 5.0), floor (w.y * 0.7 + 0.3 * floor (w.x * 5.0)))));
		c *= (1.0 - 0.45 * smoothstep (0.42, 0.47, k)) * (0.9 + 0.2 * n3);
	}
	//FLOOR
	// bord d'un lot : une fine bordure (vr : bits E S O N)
	if (vr != 0 && kind != 1) {
		float b = 9.0;
		if ((vr & 1) != 0) b = min (b, 1.0 - f.x);
		if ((vr & 2) != 0) b = min (b, 1.0 - f.y);
		if ((vr & 4) != 0) b = min (b, f.x);
		if ((vr & 8) != 0) b = min (b, f.y);
		if (b < 0.09) c = mix (c, kind == 3 ? vec3 (0.47, 0.30, 0.17) : vec3 (0.70, 0.67, 0.61), 1.0 - st (b - 0.045));
	}
	float ao = 1.0 - 0.62 * fine.g;
	c *= mix (1.0, 0.72, fine.g);
	c = shade (c, v_p, nrm, ao, spec);
	if (v_p.y < -0.25) c *= mix (vec3 (1.0), vec3 (0.45, 0.80, 0.95), clamp (-v_p.y * 1.2, 0.0, 1.0));
	// les zones à vendre : un voile, un pointillé à leur bord
	if ((fl & 2) != 0) {
		float b = 9.0;
		if ((fl & 16) != 0) b = min (b, 1.0 - f.x);
		if ((fl & 32) != 0) b = min (b, 1.0 - f.y);
		if ((fl & 64) != 0) b = min (b, f.x);
		if ((fl & 128) != 0) b = min (b, f.y);
		float a = fract ((w.x + w.y) * 1.6 - u_time * 0.35);
		c = mix (c, vec3 (1.0, 0.86, 0.35), (1.0 - st (b - 0.05)) * step (0.45, a) * 0.85);
		if ((fl & 4) != 0) c = mix (c, vec3 (1.0, 0.85, 0.30), 0.22 + 0.05 * sin (u_time * 4.0));
	}
	if (u_grid > 0 && inside && (fl & 1) == 0 && sh > 0.0) {
		vec2 q = 0.5 - abs (f - 0.5);
		c = mix (c, vec3 (1.0), (1.0 - st (min (q.x, q.y) - 0.012)) * 0.22);
	}
	if (u_curCol.a > 0.0 && w.x >= u_cur.x && w.y >= u_cur.y && w.x < u_cur.z && w.y < u_cur.w) {
		float b = min (min (w.x - u_cur.x, u_cur.z - w.x), min (w.y - u_cur.y, u_cur.w - w.y));
		c = mix (c, u_curCol.rgb, max (0.42, 1.0 - st (b - 0.06)) * u_curCol.a);
	}
	// au loin, la brume
	float far = max (max (-w.x, w.x - u_map.x), max (-w.y, w.y - u_map.y));
	c = mix (c, u_sky * 0.95, smoothstep (6.0, 26.0, far) * 0.85);
	o = vec4 (tone (c), 1.0);
}
)";
static const char *HASH = "float hash_ (vec2 p) { return fract (sin (dot (p, vec2 (127.1, 311.7))) * 43758.5453); }\n";
static const char *FS_WATER = R"(
in vec3 v_p;
uniform sampler2D u_fine;
out vec4 o;
void main ()
{
	vec2 w = v_p.xz;
	float sh = -(texture (u_fine, clamp (w / u_map, 0.001, 0.999)).r - 0.5) * 8.0;	// cases depuis le rivage
	float t = u_time;
	vec2 a = texture (u_noise, w * 0.09 + vec2 (t * 0.012, t * 0.007)).rg, b = texture (u_noise, w * 0.21 - vec2 (t * 0.016, -t * 0.011)).rg;
	vec2 dn = (a + b - 1.0);
	vec3 n = normalize (vec3 (dn.x * 0.55, 1.0, dn.y * 0.55));
	float deep = smoothstep (0.0, 3.6, sh);
	vec3 c = mix (vec3 (0.215, 0.640, 0.640), vec3 (0.030, 0.235, 0.430), deep);
	c = mix (c, vec3 (0.10, 0.44, 0.60), smoothstep (0.50, 0.66, a.x) * 0.45);
	c = shade (c, vec3 (w.x, 0.0, w.y), n, 1.0, 0.0);
	vec3 h = normalize (u_sunDir + vec3 (0.577, 0.577, 0.577));
	float sp = pow (max (dot (normalize (vec3 (dn.x * 1.5, 1.0, dn.y * 1.5)), h), 0.0), 90.0);
	c += u_sunCol * sp * 0.55;
	c += u_sky * 0.10;
	// l'écume : des vagues qui vont vers la plage
	float wv = sin (sh * 5.2 + t * 1.15 + (a.y - 0.5) * 7.0);
	float foam = smoothstep (0.80, 0.98, wv) * (1.0 - smoothstep (0.35, 1.6, sh)) * smoothstep (0.35, 0.62, b.y + 0.12);
	foam = max (foam, 1.0 - smoothstep (0.03, 0.14, sh + (b.x - 0.5) * 0.10));
	c = mix (c, (u_sunCol + u_sky) * 0.72, foam * 0.85);
	float al = mix (0.55, 0.97, smoothstep (0.0, 1.6, sh));
	al = max (al, foam);
	float far = max (max (-w.x, w.x - u_map.x), max (-w.y, w.y - u_map.y));
	c = mix (c, u_sky * 0.95, smoothstep (6.0, 26.0, far) * 0.85);
	o = vec4 (tone (c), al * step (-0.25, sh));
}
)";
static const char *VS_PART = R"(
layout (location = 0) in vec3 a_pos;
layout (location = 1) in vec4 a_uv;
layout (location = 2) in vec4 a_col;
uniform mat4 u_vp;
uniform vec3 u_right, u_up;
out vec4 v_uv, v_col;
void main ()
{
	v_uv = a_uv; v_col = a_col;
	gl_Position = u_vp * vec4 (a_pos + (u_right * a_uv.x + u_up * a_uv.y) * a_uv.z, 1.0);
}
)";
static const char *FS_PART = R"(
in vec4 v_uv, v_col;
out vec4 o;
void main ()
{
	float a;
	if (v_uv.w < 0.5) { float r = dot (v_uv.xy, v_uv.xy); a = 1.0 - smoothstep (0.1, 1.0, r); }
	else if (v_uv.w < 1.5) { vec2 q = abs (v_uv.xy); a = clamp (0.09 / (q.x * q.y * 6.0 + 0.09) - dot (q, q), 0.0, 1.0); }
	else a = step (abs (v_uv.x), 0.8) * step (abs (v_uv.y), 0.5);
	o = vec4 (v_col.rgb, v_col.a * a);
}
)";
static const char *VS_QUAD = "out vec2 v_uv;\nvoid main () { vec2 p = vec2 (float ((gl_VertexID & 1) << 2), float ((gl_VertexID & 2) << 1)) - 1.0; v_uv = p * 0.5 + 0.5; gl_Position = vec4 (p, 0.0, 1.0); }\n";
static const char *FS_BRIGHT = R"(
in vec2 v_uv; uniform sampler2D u_t; uniform vec2 u_d; out vec4 o;
void main ()
{
	vec3 c = (texture (u_t, v_uv + u_d * vec2 (-1.0, -1.0)).rgb + texture (u_t, v_uv + u_d * vec2 (1.0, -1.0)).rgb + texture (u_t, v_uv + u_d * vec2 (-1.0, 1.0)).rgb + texture (u_t, v_uv + u_d).rgb) * 0.25;
	c *= c; float m = max (c.r, max (c.g, c.b));
	o = vec4 (c * smoothstep (0.45, 0.95, m), 1.0);
}
)";
static const char *FS_BLUR = R"(
in vec2 v_uv; uniform sampler2D u_t; uniform vec2 u_d; out vec4 o;
void main ()
{
	vec3 c = texture (u_t, v_uv).rgb * 0.227;
	c += (texture (u_t, v_uv + u_d * 1.385).rgb + texture (u_t, v_uv - u_d * 1.385).rgb) * 0.316;
	c += (texture (u_t, v_uv + u_d * 3.231).rgb + texture (u_t, v_uv - u_d * 3.231).rgb) * 0.0703;
	o = vec4 (c, 1.0);
}
)";
static const char *FS_FINAL = R"(
in vec2 v_uv; uniform sampler2D u_t, u_b; uniform vec4 u_k; out vec4 o;
void main ()
{
	vec3 c = texture (u_t, v_uv).rgb;
	if (u_k.x > 0.0) { vec3 b = texture (u_b, v_uv).rgb; c = sqrt (c * c + b * u_k.x); }
	vec2 q = v_uv - 0.5; float v = dot (q, q);
	c *= 1.0 - v * u_k.y;
	float l = dot (c, vec3 (0.299, 0.587, 0.114));
	c = mix (vec3 (l), c, u_k.z);
	o = vec4 (c, 1.0);
}
)";

// --- état GL ----------------------------------------------------------------------------------------------------------

struct Prog {
	GLuint id = 0;
	std::map<std::string, GLint> loc;
	GLint u (const char *n)
	{
		auto it = loc.find (n);
		if (it != loc.end ()) return it->second;
		return loc[n] = glGetUniformLocation (id, n);
	}
};
static Prog pModel, pDepth, pLand, pWater, pPart, pBright, pBlur, pFinal;
static GLuint vaoModel, vaoLand, vaoWater, vaoPart, vaoNone, vboModel, iboModel, vboInst, vboPart, iboLand;
static bool g_skin;
static GLuint texAnim, texPal, texCells, texFine, texLights, texNoise, texShadow, fboShadow;
static GLuint fboMs, rbCol, rbDepth, fboRes, texRes, fboB[2], texB[2], fboThumb, texThumbMs, rbThumb, fboThumbOut;
static int tw, th, tms, landCount, shadowSize;
static float modelScale = 1;
static int nLayers;
struct Thumb { int slot; uint32_t used; };
static std::map<uint32_t, Thumb> thumbs;
static uint32_t thumbTick;
static std::string rname;

static GLuint shader (GLenum t, const std::string &src, std::string &err)
{
	GLuint s = glCreateShader (t);
	const char *p = src.c_str ();
	glShaderSource (s, 1, &p, nullptr);
	glCompileShader (s);
	GLint ok = 0;
	glGetShaderiv (s, GL_COMPILE_STATUS, &ok);
	if (!ok) {
		char log[2048] = "";
		glGetShaderInfoLog (s, sizeof log, nullptr, log);
		err = log;
		return 0;
	}
	return s;
}
unsigned makeProgram (const char *vs_, const char *fs, std::string &err)
{
	std::string f (fs), vs (vs_);
	auto put = [] (std::string &s, const char *mark, const char *code) { size_t p = s.find (mark); if (p != std::string::npos) s.replace (p, strlen (mark), code ? code : ""); };
	if (g_skin) put (vs, "//SKIN\n", SKIN), put (vs, "//SKINNED\n", SKINNED);
	put (vs, "//LIMB\n", gfxLimb), put (f, "//FLOORFN\n", gfxFloorFn), put (f, "//FLOOR\n", gfxFloor);
	bool lit = f.find ("shade (") != std::string::npos;
	GLuint a = shader (GL_VERTEX_SHADER, std::string (HEAD) + vs, err), b = a ? shader (GL_FRAGMENT_SHADER, std::string (HEAD) + HASH + (lit ? LIT : "") + f, err) : 0;
	if (!a || !b) return 0;
	GLuint p = glCreateProgram ();
	glAttachShader (p, a), glAttachShader (p, b);
	glLinkProgram (p);
	GLint ok = 0;
	glGetProgramiv (p, GL_LINK_STATUS, &ok);
	if (!ok) {
		char log[2048] = "";
		glGetProgramInfoLog (p, sizeof log, nullptr, log);
		err = log;
		return 0;
	}
	glDeleteShader (a), glDeleteShader (b);
	return p;
}

static GLuint tex2D (int w, int h, GLint ifmt, GLenum fmt, GLenum type, const void *px, GLint filt, GLint wrap)
{
	GLuint t;
	glGenTextures (1, &t);
	glBindTexture (GL_TEXTURE_2D, t);
	glTexImage2D (GL_TEXTURE_2D, 0, ifmt, w, h, 0, fmt, type, px);
	glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filt);
	glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filt);
	glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
	glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
	return t;
}

// un bruit lisse qui se répète : quatre octaves
static void makeNoise ()
{
	const int N = 256;
	std::vector<uint8_t> px (N * N * 2);
	auto val = [&] (float x, float y, int per, uint32_t sd) {
		int xi = (int) floorf (x), yi = (int) floorf (y);
		float fx = x - xi, fy = y - yi;
		fx = fx * fx * (3 - 2 * fx), fy = fy * fy * (3 - 2 * fy);
		auto h = [&] (int a, int b) { return hashf (((a % per) + per) % per, ((b % per) + per) % per, sd); };
		return lerp (lerp (h (xi, yi), h (xi + 1, yi), fx), lerp (h (xi, yi + 1), h (xi + 1, yi + 1), fx), fy);
	};
	for (int y = 0; y < N; y++)
		for (int x = 0; x < N; x++)
			for (int c = 0; c < 2; c++) {
				float s = 0, a = 0.5f, sum = 0;
				for (int o = 0, per = 8; o < 4; o++, per *= 2, a *= 0.55f) s += a * val ((float) x * per / N, (float) y * per / N, per, (uint32_t) (o + c * 17 + 3)), sum += a;
				s = clampf ((s / sum - 0.5f) * 1.7f + 0.5f, 0, 1);
				px[(size_t) (y * N + x) * 2 + c] = (uint8_t) (s * 255);
			}
	texNoise = tex2D (N, N, GL_RG8, GL_RG, GL_UNSIGNED_BYTE, px.data (), GL_LINEAR, GL_REPEAT);
	glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
	glGenerateMipmap (GL_TEXTURE_2D);
}

// hauteur du terrain : la distance au rivage en creuse le fond ; collines autour de la carte
static std::vector<uint8_t> g_fine;
static float shoreAt (float x, float z)
{
	float fx = clampf (x * FINE - 0.5f, 0, MAPW * FINE - 1.001f), fz = clampf (z * FINE - 0.5f, 0, MAPH * FINE - 1.001f);
	int xi = (int) fx, zi = (int) fz;
	auto s = [&] (int a, int b) { return g_fine[(size_t) (b * MAPW * FINE + a) * 4] / 255.0f; };
	float u = fx - xi, v = fz - zi;
	return (lerp (lerp (s (xi, zi), s (xi + 1, zi), u), lerp (s (xi, zi + 1), s (xi + 1, zi + 1), u), v) - 0.5f) * 8;
}
float Gfx::landHeight (float x, float z)
{
	float sh = shoreAt (x, z), y = sh < 0.45f ? (sh - 0.45f) * 0.42f : 0;
	float out = fmaxf (fmaxf (-x, 0), fmaxf (-z, z - MAPH));
	if (out > 0 && x < MAPW - 12) {
		float h = 0.5f + 0.5f * sinf (x * 0.23f + 1.3f * sinf (z * 0.17f)) * cosf (z * 0.21f + sinf (x * 0.11f));
		y += smooth (0.5f, 9, out) * (1.2f + 3.2f * h) * smooth (0, 3, sh) * smooth (1.2f, 5, fabsf (x - 2.5f));	// (la voie ferrée passe dans un vallon)
	}
	return y;
}
static void buildLand ()
{
	const int B = 30;	// marge autour de la carte
	int nx = (MAPW + 2 * B) * 2 + 1, nz = (MAPH + 2 * B) * 2 + 1;
	std::vector<float> v;
	v.reserve ((size_t) nx * nz * 3);
	for (int j = 0; j < nz; j++)
		for (int i = 0; i < nx; i++) {
			float x = i * 0.5f - B, z = j * 0.5f - B;
			v.push_back (x), v.push_back (G.landHeight (x, z)), v.push_back (z);
		}
	std::vector<uint32_t> ix;
	// par bandes de 8 : la vue n'en montre qu'une partie, le découpage de la carte graphique suffit
	for (int j = 0; j + 1 < nz; j++)
		for (int i = 0; i + 1 < nx; i++) {
			uint32_t a = (uint32_t) (j * nx + i), b = a + 1, c = a + (uint32_t) nx, d = c + 1;
			ix.insert (ix.end (), { a, c, b, b, c, d });
		}
	landCount = (int) ix.size ();
	if (!vaoLand) glGenVertexArrays (1, &vaoLand), glGenBuffers (1, &iboLand);
	static GLuint vb;
	if (!vb) glGenBuffers (1, &vb);
	glBindVertexArray (vaoLand);
	glBindBuffer (GL_ARRAY_BUFFER, vb);
	glBufferData (GL_ARRAY_BUFFER, (GLsizeiptr) (v.size () * 4), v.data (), GL_STATIC_DRAW);
	glBindBuffer (GL_ELEMENT_ARRAY_BUFFER, iboLand);
	glBufferData (GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr) (ix.size () * 4), ix.data (), GL_STATIC_DRAW);
	glEnableVertexAttribArray (0);
	glVertexAttribPointer (0, 3, GL_FLOAT, GL_FALSE, 12, nullptr);
	if (!vaoWater) {
		glGenVertexArrays (1, &vaoWater);
		GLuint wb;
		glGenBuffers (1, &wb);
		glBindVertexArray (vaoWater);
		glBindBuffer (GL_ARRAY_BUFFER, wb);
		const float Y = -0.16f, x0 = 0, x1 = MAPW + B, z0 = -B, z1 = MAPH + B;
		float q[] = { x0, Y, z0, x0, Y, z1, x1, Y, z0, x1, Y, z1 };
		glBufferData (GL_ARRAY_BUFFER, sizeof q, q, GL_STATIC_DRAW);
		glEnableVertexAttribArray (0);
		glVertexAttribPointer (0, 3, GL_FLOAT, GL_FALSE, 12, nullptr);
	}
	glBindVertexArray (0);
}

// --- le fichier des modèles -------------------------------------------------------------------------------------------

struct Rd { const uint8_t *p, *e; uint32_t u () { uint32_t v = 0; if (p + 4 <= e) memcpy (&v, p, 4), p += 4; return v; } float f () { float v = 0; if (p + 4 <= e) memcpy (&v, p, 4), p += 4; return v; } };

bool Gfx::init (const uint8_t *pak, size_t n, std::string &e)
{
	Rd r { pak, pak + n };
	if (n < 32 || memcmp (pak, "KVP1", 4)) { e = "city.pak"; return false; }
	r.p += 4;
	int nm = (int) r.u (), nv = (int) r.u (), ni = (int) r.u ();
	nLayers = (int) r.u ();
	modelScale = r.f ();
	if (r.p + (size_t) nm * (32 + 8 + 24 + 256 + 4) + (size_t) nLayers * 16 * 256 * 4 + (size_t) nv * 16 + (size_t) ni * 4 > r.e) { e = "city.pak (court)"; return false; }
	for (int i = 0; i < nm; i++) {
		ModelInfo m;
		memcpy (m.name, r.p, 32), m.name[32] = 0, r.p += 32;
		m.first = (int) r.u (), m.count = (int) r.u ();
		m.lo.x = r.f (), m.lo.y = r.f (), m.lo.z = r.f (), m.hi.x = r.f (), m.hi.y = r.f (), m.hi.z = r.f ();
		for (auto &q : m.piv) q.x = r.f (), q.y = r.f (), q.z = r.f (), q.w = r.f ();
		m.layer = (int) r.u ();
		models.push_back (m);
	}
	lists.resize (models.size ());
	const uint8_t *pal = r.p, *vtx = pal + (size_t) nLayers * 16 * 256 * 4, *idx = vtx + (size_t) nv * 16;
	r.p = idx + (size_t) ni * 4;
	int aw = 0, ah = 0;
	if (r.p + 16 <= r.e && !memcmp (r.p, "KVA1", 4)) {
		r.p += 4, aw = (int) r.u (), ah = (int) r.u ();
		int nc = (int) r.u ();
		if (r.p + (size_t) nc * 40 + (size_t) aw * (size_t) ah * 8 > r.e) { e = "city.pak (clips)"; return false; }
		for (int i = 0; i < nc; i++) { ClipInfo c; memcpy (c.name, r.p, 24), c.name[24] = 0, r.p += 24, c.first = (int) r.u (), c.count = (int) r.u (), c.fps = r.f (), c.loop = r.u () != 0; clips.push_back (c); }
		g_skin = true;
	}

	struct { Prog *p; const char *vs, *fs, *n; } ps[] = { { &pModel, VS_MODEL, FS_MODEL, "model" }, { &pDepth, VS_MODEL, FS_DEPTH, "depth" }, { &pLand, VS_LAND, FS_LAND, "land" },
		{ &pWater, VS_LAND, FS_WATER, "water" }, { &pPart, VS_PART, FS_PART, "part" }, { &pBright, VS_QUAD, FS_BRIGHT, "bright" }, { &pBlur, VS_QUAD, FS_BLUR, "blur" }, { &pFinal, VS_QUAD, FS_FINAL, "final" } };
	(void) VS_DEPTH_TAIL;
	for (auto &q : ps) {
		std::string er;
		q.p->id = makeProgram (q.vs, q.fs, er);
		if (!q.p->id) { e = std::string (q.n) + " : " + er; return false; }
	}
	rname = (const char *) glGetString (GL_RENDERER);

	glPixelStorei (GL_UNPACK_ALIGNMENT, 1);
	if (g_skin) texAnim = tex2D (aw, ah, GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, r.p, GL_NEAREST, GL_CLAMP_TO_EDGE);
	glGenTextures (1, &texPal);
	glBindTexture (GL_TEXTURE_2D_ARRAY, texPal);
	glTexImage3D (GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, 16, 256, nLayers, 0, GL_RGBA, GL_UNSIGNED_BYTE, pal);
	glTexParameteri (GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri (GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	makeNoise ();
	texCells = tex2D (MAPW, MAPH, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, nullptr, GL_NEAREST, GL_CLAMP_TO_EDGE);
	texFine = tex2D (MAPW * FINE, MAPH * FINE, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, nullptr, GL_LINEAR, GL_CLAMP_TO_EDGE);
	texLights = tex2D (MAPW * FINE, MAPH * FINE, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, nullptr, GL_LINEAR, GL_CLAMP_TO_EDGE);

	glGenVertexArrays (1, &vaoModel), glGenVertexArrays (1, &vaoPart), glGenVertexArrays (1, &vaoNone);
	glGenBuffers (1, &vboModel), glGenBuffers (1, &iboModel), glGenBuffers (1, &vboInst), glGenBuffers (1, &vboPart);
	glBindVertexArray (vaoModel);
	glBindBuffer (GL_ARRAY_BUFFER, vboModel);
	glBufferData (GL_ARRAY_BUFFER, (GLsizeiptr) nv * 16, vtx, GL_STATIC_DRAW);
	glVertexAttribPointer (0, 3, GL_SHORT, GL_TRUE, 16, (void *) 0);
	glVertexAttribIPointer (1, 2, GL_UNSIGNED_BYTE, 16, (void *) 6);
	glVertexAttribPointer (2, 4, GL_BYTE, GL_TRUE, 16, (void *) 8);
	glVertexAttribIPointer (3, 4, GL_UNSIGNED_BYTE, 16, (void *) 12);
	for (GLuint i = 0; i < 7; i++) glEnableVertexAttribArray (i);
	for (GLuint i = 4; i < 7; i++) glVertexAttribDivisor (i, 1);
	glBindBuffer (GL_ELEMENT_ARRAY_BUFFER, iboModel);
	glBufferData (GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr) ni * 4, idx, GL_STATIC_DRAW);
	glBindVertexArray (vaoPart);
	glBindBuffer (GL_ARRAY_BUFFER, vboPart);
	glEnableVertexAttribArray (0), glEnableVertexAttribArray (1), glEnableVertexAttribArray (2);
	glVertexAttribPointer (0, 3, GL_FLOAT, GL_FALSE, 32, (void *) 0);
	glVertexAttribPointer (1, 4, GL_FLOAT, GL_FALSE, 32, (void *) 12);
	glVertexAttribPointer (2, 4, GL_UNSIGNED_BYTE, GL_TRUE, 32, (void *) 28);
	glBindVertexArray (0);

	// l'atlas des vignettes : 16 x 16 cases de 128
	thumbTex = tex2D (2048, 2048, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, nullptr, GL_LINEAR, GL_CLAMP_TO_EDGE);
	glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 3), glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
	glGenerateMipmap (GL_TEXTURE_2D);
	glGenFramebuffers (1, &fboThumbOut);
	glBindFramebuffer (GL_FRAMEBUFFER, fboThumbOut);
	glFramebufferTexture2D (GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, thumbTex, 0);
	glClearColor (0, 0, 0, 0), glClear (GL_COLOR_BUFFER_BIT);
	texThumbMs = tex2D (512, 512, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, nullptr, GL_LINEAR, GL_CLAMP_TO_EDGE);
	glGenRenderbuffers (1, &rbThumb);
	glBindRenderbuffer (GL_RENDERBUFFER, rbThumb);
	glRenderbufferStorage (GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, 512, 512);
	glGenFramebuffers (1, &fboThumb);
	glBindFramebuffer (GL_FRAMEBUFFER, fboThumb);
	glFramebufferTexture2D (GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texThumbMs, 0);
	glFramebufferRenderbuffer (GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, rbThumb);
	setQuality (q);
	return glGetError () == GL_NO_ERROR || true;
}

int Gfx::clip (const char *name) const
{
	for (size_t i = 0; i < clips.size (); i++) if (!strcmp (clips[i].name, name)) return (int) i;
	return -1;
}
float Gfx::clipRow (int c, float t) const
{
	if (c < 0 || (size_t) c >= clips.size ()) return 0;
	const ClipInfo &k = clips[(size_t) c];
	float f = std::max (0.0f, t) * k.fps, n = (float) k.count - 1;
	f = k.loop ? fmodf (f, n) : std::min (f, n - .001f);
	return (float) k.first + std::max (0.0f, f);
}

const char *Gfx::renderer () const { return rname.c_str (); }

int Gfx::model (const char *name) const
{
	for (size_t i = 0; i < models.size (); i++) if (!strcmp (models[i].name, name)) return (int) i;
	return -1;
}

void Gfx::setQuality (const Quality &nq)
{
	q = nq;
	tw = th = 0;	// (les cibles seront refaites)
	if (shadowSize != q.shadow) {
		shadowSize = q.shadow;
		if (texShadow) glDeleteTextures (1, &texShadow), texShadow = 0;
		int s = q.shadow > 0 ? q.shadow : 16;
		texShadow = tex2D (s, s, GL_DEPTH_COMPONENT24, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr, GL_LINEAR, GL_CLAMP_TO_EDGE);
		glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
		glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
		if (!fboShadow) glGenFramebuffers (1, &fboShadow);
		glBindFramebuffer (GL_FRAMEBUFFER, fboShadow);
		glFramebufferTexture2D (GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, texShadow, 0);
		GLenum none = GL_NONE;
		glDrawBuffers (1, &none);
		glReadBuffer (GL_NONE);
	}
}

void Gfx::targets (int w, int h)
{
	if (tw == w && th == h && tms == q.msaa) return;
	tw = w, th = h, tms = q.msaa;
	if (fboMs) glDeleteFramebuffers (1, &fboMs), glDeleteRenderbuffers (1, &rbCol), glDeleteRenderbuffers (1, &rbDepth);
	if (fboRes) glDeleteFramebuffers (1, &fboRes), glDeleteTextures (1, &texRes), glDeleteFramebuffers (2, fboB), glDeleteTextures (2, texB);
	GLint mx = 0;
	glGetIntegerv (GL_MAX_SAMPLES, &mx);
	int s = std::min (q.msaa, (int) mx);
	glGenFramebuffers (1, &fboMs), glGenRenderbuffers (1, &rbCol), glGenRenderbuffers (1, &rbDepth);
	glBindFramebuffer (GL_FRAMEBUFFER, fboMs);
	glBindRenderbuffer (GL_RENDERBUFFER, rbCol);
	glRenderbufferStorageMultisample (GL_RENDERBUFFER, s, GL_RGBA8, w, h);
	glFramebufferRenderbuffer (GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, rbCol);
	glBindRenderbuffer (GL_RENDERBUFFER, rbDepth);
	glRenderbufferStorageMultisample (GL_RENDERBUFFER, s, GL_DEPTH_COMPONENT24, w, h);
	glFramebufferRenderbuffer (GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, rbDepth);
	auto target = [] (GLuint &f, GLuint &t, int a, int b) {
		t = tex2D (a, b, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, nullptr, GL_LINEAR, GL_CLAMP_TO_EDGE);
		glGenFramebuffers (1, &f);
		glBindFramebuffer (GL_FRAMEBUFFER, f);
		glFramebufferTexture2D (GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0);
	};
	target (fboRes, texRes, w, h);
	for (int i = 0; i < 2; i++) target (fboB[i], texB[i], std::max (1, w / 4), std::max (1, h / 4));
}

void Gfx::setCells (const uint8_t *px)
{
	glPixelStorei (GL_UNPACK_ALIGNMENT, 1);
	glBindTexture (GL_TEXTURE_2D, texCells);
	glTexSubImage2D (GL_TEXTURE_2D, 0, 0, 0, MAPW, MAPH, GL_RGBA, GL_UNSIGNED_BYTE, px);
}
void Gfx::setFine (const uint8_t *px)
{
	glPixelStorei (GL_UNPACK_ALIGNMENT, 1);
	glBindTexture (GL_TEXTURE_2D, texFine);
	glTexSubImage2D (GL_TEXTURE_2D, 0, 0, 0, MAPW * FINE, MAPH * FINE, GL_RGBA, GL_UNSIGNED_BYTE, px);
	bool same = !g_fine.empty ();
	for (size_t i = 0; same && i < g_fine.size (); i += 4) same = g_fine[i] == px[i];
	if (!same) g_fine.assign (px, px + MAPW * FINE * MAPH * FINE * 4), buildLand ();
}
void Gfx::setLights (const uint8_t *px)
{
	glPixelStorei (GL_UNPACK_ALIGNMENT, 1);
	glBindTexture (GL_TEXTURE_2D, texLights);
	glTexSubImage2D (GL_TEXTURE_2D, 0, 0, 0, MAPW * FINE, MAPH * FINE, GL_RGBA, GL_UNSIGNED_BYTE, px);
}

// --- une image --------------------------------------------------------------------------------------------------------

static v3 g_right, g_up, g_fwd;
static m4 g_shadow;

static m4 viewMatrix (const View &v, v3 &r, v3 &u, v3 &f)
{
	v3 d { cosf (v.pitch) * sinf (v.yaw), sinf (v.pitch), cosf (v.pitch) * cosf (v.yaw) };
	f = d * -1, r = norm (cross (f, { 0, 1, 0 })), u = cross (r, f);
	float asp = (float) v.w / (float) v.h;
	if (float D = v.dist (); v.fov > 0) return perspective (v.half * asp / D, v.half / D, D * .15f, D + 40) * lookAt (v.at + d * D, v.at, { 0, 1, 0 });
	return ortho (-v.half * asp, v.half * asp, -v.half, v.half, 0.1f, 160) * lookAt (v.at + d * 80, v.at, { 0, 1, 0 });
}

void Gfx::begin (const View &v, const Light &l)
{
	view = v, light = l, thumbTick++;
	for (auto &a : lists) a.clear ();
	ghosts.clear (), parts.clear ();
	viewProj = viewMatrix (v, g_right, g_up, g_fwd);
}

bool Gfx::visible (v3 p, float r) const
{
	v3 d = p - view.at;
	float asp = (float) view.w / (float) view.h, x = dot (d, g_right), y = dot (d, g_up);
	if (float D = view.dist (); view.fov > 0) { float k = std::max (.2f, 1 + dot (d, g_fwd) / D); return fabsf (x) < view.half * asp * k + r + 1.5f && fabsf (y) < view.half * k + r + 1.5f; }
	return fabsf (x) < view.half * asp + r + 1.5f && y < view.half + r + 1.5f && y > -view.half - r - 5.5f;	// (ce qui est haut dépasse par le bas)
}

v2 Gfx::project (v3 p) const
{
	v3 q = xform (viewProj, p);
	if (view.fov > 0) q = q * (1 / std::max (.01f, viewProj.m[3] * p.x + viewProj.m[7] * p.y + viewProj.m[11] * p.z + viewProj.m[15]));
	return { (q.x * 0.5f + 0.5f) * view.w, (0.5f - q.y * 0.5f) * view.h };
}
v3 Gfx::ground (float px, float py) const
{
	float asp = (float) view.w / (float) view.h;
	float x = (px / view.w * 2 - 1) * view.half * asp, y = (1 - py / view.h * 2) * view.half;
	v3 o = view.at + g_right * x + g_up * y;
	if (view.fov > 0) { v3 eye = view.at - g_fwd * view.dist (), l = o - eye; return eye - l * (eye.y / l.y); }
	return o - g_fwd * (o.y / g_fwd.y);
}

static void bindTex (int unit, GLenum target, GLuint t) { glActiveTexture ((GLenum) (GL_TEXTURE0 + unit)), glBindTexture (target, t); }

static void litUniforms (Prog &p, const Light &l, bool shadow)
{
	glUniform3fv (p.u ("u_sunDir"), 1, &l.sunDir.x);
	glUniform3fv (p.u ("u_sunCol"), 1, &l.sunCol.x);
	glUniform3fv (p.u ("u_sky"), 1, &l.sky.x);
	glUniform3fv (p.u ("u_ground"), 1, &l.ground.x);
	glUniform1f (p.u ("u_night"), l.night), glUniform1f (p.u ("u_glow"), l.glow < 0 ? l.night : l.glow), glUniform1f (p.u ("u_indoor"), l.indoor);
	glUniform1f (p.u ("u_time"), l.time);
	glUniform2f (p.u ("u_map"), MAPW, MAPH);
	glUniformMatrix4fv (p.u ("u_shadowMat"), 1, GL_FALSE, g_shadow.m);
	glUniform4f (p.u ("u_shadowOn"), shadowSize > 0 ? 1.0f / shadowSize : 0, shadow && shadowSize > 0 ? 1.0f : 0.0f, 0, 0);
	glUniform1i (p.u ("u_shadow"), 1), glUniform1i (p.u ("u_lights"), 2), glUniform1i (p.u ("u_noise"), 3);
	bindTex (1, GL_TEXTURE_2D, texShadow), bindTex (2, GL_TEXTURE_2D, texLights), bindTex (3, GL_TEXTURE_2D, texNoise);
}

static void instPointers (size_t off)
{
	glVertexAttribPointer (4, 4, GL_FLOAT, GL_FALSE, sizeof (Inst), (void *) off);
	glVertexAttribPointer (5, 4, GL_FLOAT, GL_FALSE, sizeof (Inst), (void *) (off + 16));
	glVertexAttribPointer (6, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof (Inst), (void *) (off + 32));
}

void Gfx::drawLists (unsigned prog, bool shadow)
{
	Prog &p = prog == pModel.id ? pModel : pDepth;
	glBindVertexArray (vaoModel);
	glBindBuffer (GL_ARRAY_BUFFER, vboInst);
	size_t off = 0;
	for (size_t i = 0; i < lists.size (); i++) {
		size_t n = lists[i].size ();
		if (!n) continue;
		instPointers (off);
		off += n * sizeof (Inst);
		glUniform4fv (p.u ("u_piv"), 16, &models[i].piv[0].x);
		glDrawElementsInstanced (GL_TRIANGLES, models[i].count, GL_UNSIGNED_INT, (void *) ((size_t) models[i].first * 4), (GLsizei) n);
		if (!shadow) drawn += (int) n, tris += (int) n * models[i].count / 3;
	}
}

void Gfx::render (int target, int grid, v4 cur, v4 curCol)
{
	drawn = tris = 0;
	int w = std::max (16, (int) (view.w * q.scale)), h = std::max (16, (int) (view.h * q.scale));
	targets (w, h);
	// les instances de l'image, à la suite
	static std::vector<Inst> all;
	all.clear ();
	for (auto &l : lists) all.insert (all.end (), l.begin (), l.end ());
	size_t gh = all.size ();
	for (auto &g : ghosts) all.push_back (g.i);
	glBindBuffer (GL_ARRAY_BUFFER, vboInst);
	glBufferData (GL_ARRAY_BUFFER, (GLsizeiptr) (std::max<size_t> (all.size (), 1) * sizeof (Inst)), all.data (), GL_STREAM_DRAW);
	bindTex (0, GL_TEXTURE_2D_ARRAY, texPal);
	if (g_skin) bindTex (7, GL_TEXTURE_2D, texAnim);
	glEnable (GL_DEPTH_TEST), glDepthFunc (GL_LEQUAL), glDepthMask (GL_TRUE), glDisable (GL_BLEND);
	glDisable (GL_SCISSOR_TEST);
	glEnable (GL_CULL_FACE), glCullFace (GL_BACK);

	if (shadowSize > 0) {
		// la lumière cadre ce que l'écran montre du sol (jusqu'à 6 cases de haut), calé sur la grille des texels
		float asp = (float) view.w / (float) view.h, rx = view.half * asp, rz = view.half / sinf (view.pitch);
		if (view.fov > 0) for (int s = 0; s < 4; s++) { v3 c = ground (s & 1 ? (float) view.w : 0, s & 2 ? (float) view.h : 0) - view.at; rx = std::max (rx, fabsf (dot (c, g_right))), rz = std::max (rz, sqrtf (std::max (0.0f, dot (c, c) - dot (c, g_right) * dot (c, g_right)))); }
		float rad = sqrtf (rx * rx + rz * rz) + 2;
		m4 lv = lookAt (view.at + light.sunDir * 70, view.at, fabsf (light.sunDir.y) > 0.98f ? v3 { 1, 0, 0 } : v3 { 0, 1, 0 });
		v3 r { lv.m[0], lv.m[4], lv.m[8] }, u { lv.m[1], lv.m[5], lv.m[9] };
		// l'étendue exacte des quatre coins de la vue
		v3 gr = g_right, gf = norm ({ -g_fwd.x, 0, -g_fwd.z });
		float ex = 0, ey0 = 0, ey1 = 0;
		for (int s = 0; s < 4; s++) {
			v3 c = gr * (s & 1 ? rx : -rx) + gf * (s & 2 ? rz + 1 : -rz - 4);
			ex = std::max (ex, fabsf (dot (c, r))), ey0 = std::min (ey0, dot (c, u)), ey1 = std::max (ey1, dot (c + v3 { 0, 6, 0 }, u));
		}
		ex = std::min (ex + 0.5f, rad + 5), ey0 -= 0.5f, ey1 += 0.5f;
		float tx = 2 * ex / shadowSize, ty = (ey1 - ey0) / shadowSize;
		float cx = dot (view.at, r), cy = dot (view.at, u), dx = floorf (cx / tx) * tx - cx, dy = floorf (cy / ty) * ty - cy;
		g_shadow = ortho (-ex + dx, ex + dx, ey0 + dy, ey1 + dy, 1, 140) * lv;
		glBindFramebuffer (GL_FRAMEBUFFER, fboShadow);
		glViewport (0, 0, shadowSize, shadowSize);
		glClear (GL_DEPTH_BUFFER_BIT);
		glEnable (GL_POLYGON_OFFSET_FILL), glPolygonOffset (1.5f, 2);
		glDisable (GL_CULL_FACE);
		glUseProgram (pDepth.id);
		glUniformMatrix4fv (pDepth.u ("u_vp"), 1, GL_FALSE, g_shadow.m);
		glUniform1f (pDepth.u ("u_scale"), modelScale), glUniform1f (pDepth.u ("u_tm"), light.time);
		glUniform1i (pDepth.u ("u_pal"), 0), glUniform1i (pDepth.u ("u_anim"), 7);
		drawLists (pDepth.id, true);
		glDisable (GL_POLYGON_OFFSET_FILL);
		glEnable (GL_CULL_FACE);
	}

	glBindFramebuffer (GL_FRAMEBUFFER, fboMs);
	glViewport (0, 0, w, h);
	glClearColor (sqrtf (light.sky.x), sqrtf (light.sky.y), sqrtf (light.sky.z), 1);
	glClear (GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

	glUseProgram (pModel.id);
	litUniforms (pModel, light, true);
	glUniformMatrix4fv (pModel.u ("u_vp"), 1, GL_FALSE, viewProj.m);
	glUniform1f (pModel.u ("u_scale"), modelScale), glUniform1f (pModel.u ("u_tm"), light.time);
	glUniform1i (pModel.u ("u_pal"), 0), glUniform1i (pModel.u ("u_anim"), 7);
	glUniform1f (pModel.u ("u_alpha"), 1);
	drawLists (pModel.id, false);

	glUseProgram (pLand.id);
	litUniforms (pLand, light, true);
	glUniformMatrix4fv (pLand.u ("u_vp"), 1, GL_FALSE, viewProj.m);
	bindTex (4, GL_TEXTURE_2D, texCells), bindTex (5, GL_TEXTURE_2D, texFine);
	glUniform1i (pLand.u ("u_cells"), 4), glUniform1i (pLand.u ("u_fine"), 5);
	glUniform4fv (pLand.u ("u_cur"), 1, &cur.x), glUniform4fv (pLand.u ("u_curCol"), 1, &curCol.x);
	glUniform1i (pLand.u ("u_grid"), grid);
	glUniform1f (pLand.u ("u_px"), h / (2 * view.half));
	if (landCount) glBindVertexArray (vaoLand), glDrawElements (GL_TRIANGLES, landCount, GL_UNSIGNED_INT, nullptr);

	glEnable (GL_BLEND), glBlendFunc (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	if (landCount) {
		glUseProgram (pWater.id);
		litUniforms (pWater, light, true);
		glUniformMatrix4fv (pWater.u ("u_vp"), 1, GL_FALSE, viewProj.m);
		glUniform1i (pWater.u ("u_fine"), 5);
		glDepthMask (GL_FALSE);
		glBindVertexArray (vaoWater);
		glDrawArrays (GL_TRIANGLE_STRIP, 0, 4);
		glDepthMask (GL_TRUE);
	}
	if (!ghosts.empty ()) {
		glUseProgram (pModel.id);
		glUniform1f (pModel.u ("u_alpha"), 0.72f);
		glBindVertexArray (vaoModel);
		glBindBuffer (GL_ARRAY_BUFFER, vboInst);
		for (size_t i = 0; i < ghosts.size (); i++) {
			auto &m = models[(size_t) ghosts[i].model];
			instPointers ((gh + i) * sizeof (Inst));
			glUniform4fv (pModel.u ("u_piv"), 16, &m.piv[0].x);
			// d'abord la profondeur seule : on ne voit pas les murs du fond à travers ceux de devant
			glColorMask (GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
			glDrawElementsInstanced (GL_TRIANGLES, m.count, GL_UNSIGNED_INT, (void *) ((size_t) m.first * 4), 1);
			glColorMask (GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
			glDrawElementsInstanced (GL_TRIANGLES, m.count, GL_UNSIGNED_INT, (void *) ((size_t) m.first * 4), 1);
		}
	}
	if (!parts.empty ()) {
		struct PV { float p[3], uv[4]; uint32_t c; };
		static std::vector<PV> pv;
		pv.clear ();
		static const float Q[6][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, -1 }, { 1, 1 }, { -1, 1 } };
		for (auto &a : parts) {
			uint32_t c = (a.col & 0xffffff) | (uint32_t) (clampf (a.alpha, 0, 1) * 255) << 24;	// 0xAABBGGRR
			for (auto &k : Q) pv.push_back ({ { a.p.x, a.p.y, a.p.z }, { k[0], k[1], a.size, (float) a.kind }, c });
		}
		glUseProgram (pPart.id);
		glUniformMatrix4fv (pPart.u ("u_vp"), 1, GL_FALSE, viewProj.m);
		glUniform3fv (pPart.u ("u_right"), 1, &g_right.x), glUniform3fv (pPart.u ("u_up"), 1, &g_up.x);
		glDepthMask (GL_FALSE);
		glDisable (GL_CULL_FACE);
		glBindVertexArray (vaoPart);
		glBindBuffer (GL_ARRAY_BUFFER, vboPart);
		glBufferData (GL_ARRAY_BUFFER, (GLsizeiptr) (pv.size () * sizeof (PV)), pv.data (), GL_STREAM_DRAW);
		glDrawArrays (GL_TRIANGLES, 0, (GLsizei) pv.size ());
		glDepthMask (GL_TRUE);
	}
	glDisable (GL_BLEND), glDisable (GL_DEPTH_TEST), glDisable (GL_CULL_FACE);

	glBindFramebuffer (GL_READ_FRAMEBUFFER, fboMs), glBindFramebuffer (GL_DRAW_FRAMEBUFFER, fboRes);
	glBlitFramebuffer (0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
	glBindVertexArray (vaoNone);
	float glow = light.glow < 0 ? light.night : light.glow;
	bool bl = q.bloom && glow > 0.02f;
	if (bl) {
		int bw = std::max (1, w / 4), bh = std::max (1, h / 4);
		glViewport (0, 0, bw, bh);
		glBindFramebuffer (GL_FRAMEBUFFER, fboB[0]);
		glUseProgram (pBright.id);
		bindTex (0, GL_TEXTURE_2D, texRes);
		glUniform1i (pBright.u ("u_t"), 0), glUniform2f (pBright.u ("u_d"), 1.0f / w, 1.0f / h);
		glDrawArrays (GL_TRIANGLES, 0, 3);
		glUseProgram (pBlur.id);
		glUniform1i (pBlur.u ("u_t"), 0);
		for (int k = 0; k < 4; k++) {
			glBindFramebuffer (GL_FRAMEBUFFER, fboB[(k + 1) & 1]);
			bindTex (0, GL_TEXTURE_2D, texB[k & 1]);
			float s = k < 2 ? 1.0f : 2.1f;
			glUniform2f (pBlur.u ("u_d"), k & 1 ? 0 : s / bw, k & 1 ? s / bh : 0);
			glDrawArrays (GL_TRIANGLES, 0, 3);
		}
	}
	glBindFramebuffer (GL_FRAMEBUFFER, (GLuint) target);
	glViewport (0, 0, view.w, view.h);
	glUseProgram (pFinal.id);
	bindTex (1, GL_TEXTURE_2D, texB[0]), bindTex (0, GL_TEXTURE_2D, texRes);
	glUniform1i (pFinal.u ("u_t"), 0), glUniform1i (pFinal.u ("u_b"), 1);
	glUniform4f (pFinal.u ("u_k"), bl ? 0.9f * glow : 0, 0.34f, 1.10f, 0);
	glDrawArrays (GL_TRIANGLES, 0, 3);
	glBindVertexArray (0);
}

int Gfx::thumb (int mi, int variant, float yaw, float zoom, bool big)
{
	static int nSmall, nBig;
	if (mi < 0) return -1;
	if (big && nBig >= 8 && !thumbs.count (((uint32_t) mi * 32 + (uint32_t) variant) | 1u << 30)) big = false;
	uint32_t key = ((uint32_t) mi * 32 + (uint32_t) variant) | (big ? 1u << 30 : 0);
	auto it = thumbs.find (key);
	if (it != thumbs.end ()) { it->second.used = thumbTick; return it->second.slot; }
	if (thumbBudget <= 0) return -1;
	int slot;
	if (!big && nSmall >= 224) {	// l'atlas est plein : la vignette la plus ancienne cède sa case (jamais une de cette image)
		auto old = thumbs.end ();
		for (auto q = thumbs.begin (); q != thumbs.end (); ++q) if (q->second.slot < 256 && q->second.used + 2 < thumbTick && (old == thumbs.end () || q->second.used < old->second.used)) old = q;
		if (old == thumbs.end ()) return -1;
		slot = old->second.slot, thumbs.erase (old);
	} else slot = big ? 256 + nBig++ : nSmall++;
	thumbBudget--;
	thumbs[key] = { slot, thumbTick };
	GLint old = 0, vp[4];
	glGetIntegerv (GL_FRAMEBUFFER_BINDING, &old), glGetIntegerv (GL_VIEWPORT, vp);
	GLboolean sc = glIsEnabled (GL_SCISSOR_TEST);
	const ModelInfo &m = models[(size_t) mi];
	View v;
	v.w = v.h = 512, v.yaw = yaw, v.pitch = 0.5f;
	v.at = (m.lo + m.hi) * 0.5f;
	v3 r, u, f;
	viewMatrix (v, r, u, f);
	float ex = 0, y0 = 1e9f, y1 = -1e9f;
	for (int c = 0; c < 8; c++) {
		v3 p { c & 1 ? m.hi.x : m.lo.x, c & 2 ? m.hi.y : m.lo.y, c & 4 ? m.hi.z : m.lo.z };
		ex = std::max (ex, fabsf (dot (p - v.at, r))), y0 = std::min (y0, dot (p - v.at, u)), y1 = std::max (y1, dot (p - v.at, u));
	}
	v.at = v.at + u * ((y0 + y1) * 0.5f);
	v.half = std::max (ex, (y1 - y0) * 0.5f) * 1.03f / zoom;
	m4 vm = viewMatrix (v, r, u, f);
	glBindFramebuffer (GL_FRAMEBUFFER, fboThumb);
	glDisable (GL_SCISSOR_TEST), glDisable (GL_BLEND);
	glViewport (0, 0, 512, 512);
	glClearColor (0, 0, 0, 0), glClear (GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	glEnable (GL_DEPTH_TEST), glDepthMask (GL_TRUE);
	Inst i = inst ({ 0, 0, 0 }, 0, 1, 0, variant);
	glBindVertexArray (vaoModel);
	glBindBuffer (GL_ARRAY_BUFFER, vboInst);
	glBufferData (GL_ARRAY_BUFFER, sizeof i, &i, GL_STREAM_DRAW);
	Light l;
	l.sunDir = norm (r * -0.55f + v3 { 0, 0.85f, 0 } - f * 0.55f), l.sunCol = { 1.05f, 1.0f, 0.93f }, l.sky = { .52f, .56f, .66f }, l.ground = { .40f, .38f, .40f };
	glUseProgram (pModel.id);
	bindTex (0, GL_TEXTURE_2D_ARRAY, texPal);
	if (g_skin) bindTex (7, GL_TEXTURE_2D, texAnim);
	litUniforms (pModel, l, false);
	glUniformMatrix4fv (pModel.u ("u_vp"), 1, GL_FALSE, vm.m);
	glUniform1f (pModel.u ("u_scale"), modelScale), glUniform1f (pModel.u ("u_tm"), 0);
	glUniform1i (pModel.u ("u_pal"), 0), glUniform1i (pModel.u ("u_anim"), 7), glUniform1f (pModel.u ("u_alpha"), 1);
	glUniform4fv (pModel.u ("u_piv"), 16, &m.piv[0].x);
	instPointers (0);
	glDrawElementsInstanced (GL_TRIANGLES, m.count, GL_UNSIGNED_INT, (void *) ((size_t) m.first * 4), 1);
	glDisable (GL_DEPTH_TEST);
	// 512 -> 128 par la moyenne : les mipmaps, puis une copie
	glBindFramebuffer (GL_READ_FRAMEBUFFER, fboThumb);
	bindTex (0, GL_TEXTURE_2D, texThumbMs);
	glGenerateMipmap (GL_TEXTURE_2D);
	static GLuint fb2;
	if (!fb2) glGenFramebuffers (1, &fb2);
	glBindFramebuffer (GL_READ_FRAMEBUFFER, fb2);
	glFramebufferTexture2D (GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texThumbMs, big ? 1 : 2);
	glBindFramebuffer (GL_DRAW_FRAMEBUFFER, fboThumbOut);
	int x = big ? (slot - 256) * 256 : slot % 16 * 128, y = big ? 1792 : slot / 16 * 128, sz = big ? 256 : 128;
	glBlitFramebuffer (0, 0, sz, sz, x, y, x + sz, y + sz, GL_COLOR_BUFFER_BIT, GL_NEAREST);
	bindTex (0, GL_TEXTURE_2D, thumbTex);
	glGenerateMipmap (GL_TEXTURE_2D);
	glBindVertexArray (0);
	glBindFramebuffer (GL_FRAMEBUFFER, (GLuint) old);
	glViewport (vp[0], vp[1], vp[2], vp[3]);
	if (sc) glEnable (GL_SCISSOR_TEST);
	return slot;
}

}
