// ui.cpp -- Korinville : l'interface en GL (voir ui.h).
#include "ui.h"
#include "gfx.h"
#include "data.h"
#include <GLES3/gl3.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <map>

namespace kv {

Ui U;

static const char *VS = R"(
layout (location = 0) in vec4 a_p;
layout (location = 1) in vec4 a_b;
layout (location = 2) in vec4 a_c;
layout (location = 3) in vec4 a_c2;
layout (location = 4) in float a_m;
uniform vec2 u_scr;
out vec2 v_uv;
out vec4 v_b, v_c, v_c2;
flat out int v_m;
void main ()
{
	v_uv = a_p.zw; v_b = a_b; v_c = a_c; v_c2 = a_c2; v_m = int (a_m + 0.5);
	gl_Position = vec4 (a_p.x / u_scr.x * 2.0 - 1.0, 1.0 - a_p.y / u_scr.y * 2.0, 0.0, 1.0);
}
)";
// 0 rectangle arrondi (b : demi-tailles, rayon, flou) ; 1 texte (b.x : contour, b.y : netteté) ; 2 vignette ; 3 secteur ; 4 contour
static const char *FS = R"(
in vec2 v_uv;
in vec4 v_b, v_c, v_c2;
flat in int v_m;
uniform sampler2D u_font, u_thumb;
out vec4 o;
void main ()
{
	vec4 c = v_c;
	if (v_m == 1) {
		float d = (texture (u_font, v_uv).r - 0.502) * v_b.y;
		float a = clamp (d + 0.5, 0.0, 1.0), q = clamp (d + v_b.x + 0.5, 0.0, 1.0);
		if (v_b.x > 0.0) { float t = q * v_c2.a; o = vec4 (mix (v_c2.rgb, c.rgb, a) * t, t); o *= c.a; }
		else o = vec4 (c.rgb, 1.0) * (c.a * a);
		return;
	}
	if (v_m == 2) {
		vec4 t = texture (u_thumb, v_uv);
		if (v_b.x > 0.5) { float l = dot (t.rgb, vec3 (0.3, 0.6, 0.1)); t.rgb = vec3 (l) * 0.55 + 0.30 * t.a; }
		o = t * c.a;
		return;
	}
	if (v_m == 3) {		// b : rayon, fraction, rayon intérieur
		float r = length (v_uv), g = atan (v_uv.x, -v_uv.y) / 6.28318;
		if (g < 0.0) g += 1.0;
		float a = clamp (v_b.x - r + 0.5, 0.0, 1.0) * clamp (r - v_b.z + 0.5, 0.0, 1.0);
		float w = 1.0 / max (r * 6.283, 1.0);
		a *= v_b.y >= 1.0 ? 1.0 : clamp ((v_b.y - g) / w + 0.5, 0.0, 1.0);
		o = vec4 (c.rgb, 1.0) * (c.a * a);
		return;
	}
	vec2 q = abs (v_uv) - v_b.xy + v_b.z;
	float d = length (max (q, 0.0)) + min (max (q.x, q.y), 0.0) - v_b.z;
	if (v_m == 4) { float a = clamp (0.5 - d, 0.0, 1.0) * clamp (d + v_b.w + 0.5, 0.0, 1.0); o = vec4 (c.rgb, 1.0) * (c.a * a); return; }
	float a = v_b.w > 1.0 ? pow (1.0 - smoothstep (-v_b.w, v_b.w, d), 1.5) : clamp (0.5 - d, 0.0, 1.0);
	c = mix (c, v_c2, clamp (v_uv.y / v_b.y * 0.5 + 0.5, 0.0, 1.0));
	o = vec4 (c.rgb, 1.0) * (c.a * a);
}
)";

struct Glyph { uint16_t x, y, w, h; float ox, oy, adv; bool has = false; };
static Glyph gl_[2][0x180];
static std::map<uint32_t, Glyph> far_[2];
static GLuint prog, vao, vbo, texFont;
static float FS_ = 40, SPR = 5, AWf, AHf, asc_[2];

static const Glyph *glyph (int f, uint32_t c)
{
	if (c < 0x180) { if (gl_[f][c].has) return &gl_[f][c]; }
	else { auto i = far_[f].find (c); if (i != far_[f].end ()) return &i->second; }
	return gl_[f]['?'].has ? &gl_[f]['?'] : nullptr;
}

static uint32_t utf8 (const char *&p, const char *e)
{
	uint8_t c = (uint8_t) *p++;
	if (c < 0x80) return c;
	int n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
	uint32_t r = c & (0x3F >> n);
	while (n-- && p < e) r = r << 6 | ((uint8_t) *p++ & 0x3F);
	return r;
}

bool Ui::init (const uint8_t *d, size_t n, std::string &err)
{
	if (n < 40 || memcmp (d, "KVF1", 4)) { err = "font.bin"; return false; }
	uint32_t h[5]; memcpy (h, d + 4, 20);
	float m[4]; memcpy (m, d + 24, 16);
	asc_[0] = m[0], asc_[1] = m[2], FS_ = (float) h[3], SPR = (float) h[4], AWf = (float) h[0], AHf = (float) h[1];
	struct R { uint32_t f, c; uint16_t x, y, w, h; float ox, oy, adv; };
	static_assert (sizeof (R) == 28);
	size_t at = 40;
	if (n < at + (size_t) h[2] * sizeof (R) + (size_t) h[0] * h[1]) { err = "font.bin"; return false; }
	for (uint32_t i = 0; i < h[2]; i++, at += sizeof (R)) {
		R r; memcpy (&r, d + at, sizeof r);
		Glyph g { r.x, r.y, r.w, r.h, r.ox, r.oy, r.adv, true };
		if (r.f > 1) continue;
		if (r.c < 0x180) gl_[r.f][r.c] = g; else far_[r.f][r.c] = g;
	}
	glPixelStorei (GL_UNPACK_ALIGNMENT, 1);
	glGenTextures (1, &texFont), glBindTexture (GL_TEXTURE_2D, texFont);
	glTexImage2D (GL_TEXTURE_2D, 0, GL_R8, (GLsizei) h[0], (GLsizei) h[1], 0, GL_RED, GL_UNSIGNED_BYTE, d + at);
	glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR), glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE), glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	prog = makeProgram (VS, FS, err);
	if (!prog) return false;
	glGenVertexArrays (1, &vao), glGenBuffers (1, &vbo);
	glBindVertexArray (vao), glBindBuffer (GL_ARRAY_BUFFER, vbo);
	for (GLuint i = 0; i < 5; i++) glEnableVertexAttribArray (i);
	glVertexAttribPointer (0, 4, GL_FLOAT, GL_FALSE, sizeof (V), (void *) 0);
	glVertexAttribPointer (1, 4, GL_FLOAT, GL_FALSE, sizeof (V), (void *) 16);
	glVertexAttribPointer (2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof (V), (void *) 32);
	glVertexAttribPointer (3, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof (V), (void *) 36);
	glVertexAttribPointer (4, 1, GL_FLOAT, GL_FALSE, sizeof (V), (void *) 40);
	glBindVertexArray (0);
	return true;
}

static int scrW, scrH;

void Ui::begin (int pw, int ph, float t, float zoom, float pmx, float pmy)
{
	scrW = pw, scrH = ph;
	s = std::max (0.4f, std::min ((float) ph / 720.0f, (float) pw / 1120.0f) * zoom);
	w = pw / s, h = ph / s;
	mx = pmx / s, my = pmy / s;	// (avant l'appui, qui retient sa place)
	dt = clampf (t - time, 0, 0.1f), time = t;
	over = false, blocked = false, tip.clear ();
	cx0 = cy0 = 0, cx1 = w, cy1 = h;
	if (pressed) px = mx, py = my, dragged = false;
	if (down && hypotf (mx - px, my - py) > 9) dragged = true;
	v.clear ();
}

void Ui::flush ()
{
	if (v.empty ()) return;
	glUseProgram (prog);
	glUniform2f (glGetUniformLocation (prog, "u_scr"), (float) scrW, (float) scrH);
	glUniform1i (glGetUniformLocation (prog, "u_font"), 0), glUniform1i (glGetUniformLocation (prog, "u_thumb"), 1);
	glActiveTexture (GL_TEXTURE1), glBindTexture (GL_TEXTURE_2D, G.thumbTex);
	glActiveTexture (GL_TEXTURE0), glBindTexture (GL_TEXTURE_2D, texFont);
	glEnable (GL_BLEND), glBlendFunc (GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
	glDisable (GL_DEPTH_TEST), glDisable (GL_CULL_FACE);
	bool c = cx0 > 0 || cy0 > 0 || cx1 < w || cy1 < h;
	if (c) {
		glEnable (GL_SCISSOR_TEST);
		int x0 = (int) floorf (cx0 * s), x1 = (int) ceilf (cx1 * s), y0 = (int) floorf (cy0 * s), y1 = (int) ceilf (cy1 * s);
		glScissor (x0, scrH - y1, std::max (0, x1 - x0), std::max (0, y1 - y0));
	} else glDisable (GL_SCISSOR_TEST);
	glBindVertexArray (vao), glBindBuffer (GL_ARRAY_BUFFER, vbo);
	glBufferData (GL_ARRAY_BUFFER, (GLsizeiptr) (v.size () * sizeof (V)), v.data (), GL_STREAM_DRAW);
	glDrawArrays (GL_TRIANGLES, 0, (GLsizei) v.size ());
	glBindVertexArray (0);
	glDisable (GL_SCISSOR_TEST), glDisable (GL_BLEND);
	v.clear ();
}

void Ui::end (int fbo)
{
	glBindFramebuffer (GL_FRAMEBUFFER, (GLuint) fbo);
	glViewport (0, 0, scrW, scrH);
	if (!tip.empty ()) {
		float tw = 0; int lines = 1;
		size_t a = 0;
		std::vector<std::string> ls;
		while (true) { size_t e = tip.find ('\n', a); ls.push_back (tip.substr (a, e - a)); if (e == std::string::npos) break; a = e + 1; lines++; }
		for (auto &l : ls) tw = std::max (tw, width (l, 14));
		float x = clampf (mx - tw / 2 - 12, 6, w - tw - 30), y = my - 30 - lines * 19.0f;
		if (y < 6) y = my + 26;
		shadow (x, y, tw + 24, lines * 19.0f + 14, 9, 10);
		rect (x, y, tw + 24, lines * 19.0f + 14, 9, C_NIGHT, 0.95f);
		for (size_t i = 0; i < ls.size (); i++) text (x + 12, y + 22 + (float) i * 19, 14, ls[i], i ? 0xb9c8e8 : 0xffffff);
	}
	flush ();
	pressed = released = false, wheel = 0;
	lmx = mx, lmy = my;
}

static uint32_t col (uint32_t c, float a) { return (c >> 16 & 255) | (c & 0xff00) | (c & 255) << 16 | (uint32_t) (clampf (a, 0, 1) * 255 + 0.5f) << 24; }

void Ui::quad (float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, float b0, float b1, float b2, float b3, uint32_t c, uint32_t c2, float mode)
{
	V a { x0, y0, u0, v0, { b0, b1, b2, b3 }, c, c2, mode }, b = a, d = a, e = a;
	b.x = x1, b.u = u1, d.x = x1, d.y = y1, d.u = u1, d.v = v1, e.y = y1, e.v = v1;
	v.push_back (a), v.push_back (b), v.push_back (d), v.push_back (a), v.push_back (d), v.push_back (e);
}

void Ui::turn (size_t from, float cx, float cy, int q)
{
	cx *= s, cy *= s;
	for (size_t i = from; i < v.size (); i++) for (int k = 0; k < (q & 3); k++) { float dx = v[i].x - cx, dy = v[i].y - cy; v[i].x = cx - dy, v[i].y = cy + dx; }
}

void Ui::rect (float x, float y, float ww, float hh, float r, uint32_t c, float a, uint32_t c2)
{
	float hw = ww * s / 2, h2 = hh * s / 2, cx = x * s + hw, cy = y * s + h2, m = 1;
	if (hw <= 0 || h2 <= 0) return;
	quad (cx - hw - m, cy - h2 - m, cx + hw + m, cy + h2 + m, -hw - m, -h2 - m, hw + m, h2 + m, hw, h2, std::min (r * s, std::min (hw, h2)), 0, col (c, a), col (c2 == 0xffffffff ? c : c2, a), 0);
}
void Ui::fade (float x, float y, float ww, float hh, uint32_t c, float a0, float a1)
{
	float hw = ww * s / 2, h2 = hh * s / 2;
	quad (x * s, y * s, (x + ww) * s, (y + hh) * s, -hw, -h2, hw, h2, hw + 2, h2 + 2, 0, 0, col (c, a0), col (c, a1), 0);
}
void Ui::shadow (float x, float y, float ww, float hh, float r, float blur, float a, float dy)
{
	float hw = ww * s / 2, h2 = hh * s / 2, cx = x * s + hw, cy = (y + dy) * s + h2, m = blur * s;
	quad (cx - hw - m, cy - h2 - m, cx + hw + m, cy + h2 + m, -hw - m, -h2 - m, hw + m, h2 + m, hw, h2, std::min (r * s, std::min (hw, h2)), std::max (m, 1.5f), col (0x0b1838, a), col (0x0b1838, a), 0);
}
void Ui::border (float x, float y, float ww, float hh, float r, float t, uint32_t c, float a)
{
	float hw = ww * s / 2, h2 = hh * s / 2, cx = x * s + hw, cy = y * s + h2, m = 1;
	quad (cx - hw - m, cy - h2 - m, cx + hw + m, cy + h2 + m, -hw - m, -h2 - m, hw + m, h2 + m, hw, h2, std::min (r * s, std::min (hw, h2)), std::max (1.0f, t * s), col (c, a), col (c, a), 4);
}
void Ui::pie (float cx, float cy, float rad, float frac, uint32_t c, float a, float inner)
{
	float r = rad * s + 1;
	quad (cx * s - r, cy * s - r, cx * s + r, cy * s + r, -r, -r, r, r, rad * s, frac, inner * s, 0, col (c, a), 0, 3);
}
void Ui::line (float x0, float y0, float x1, float y1, float t, uint32_t c, float a)
{
	x0 *= s, y0 *= s, x1 *= s, y1 *= s;
	float dx = x1 - x0, dy = y1 - y0, l = hypotf (dx, dy), hw = l / 2 + t * s / 2, h2 = std::max (0.6f, t * s / 2), m = 1;
	if (l < 1e-3f) return;
	dx /= l, dy /= l;
	float cx = (x0 + x1) / 2, cy = (y0 + y1) / 2;
	auto P = [&] (float u, float q) { v.push_back ({ cx + dx * u - dy * q, cy + dy * u + dx * q, u, q, { hw, h2, h2, 0 }, col (c, a), col (c, a), 0 }); };
	float a1 = hw + m, b1 = h2 + m;
	P (-a1, -b1), P (a1, -b1), P (a1, b1), P (-a1, -b1), P (a1, b1), P (-a1, b1);
}

float Ui::width (const std::string &t, float size, Font f) const
{
	const char *p = t.data (), *e = p + t.size ();
	float x = 0;
	while (p < e) if (const Glyph *g = glyph (f, utf8 (p, e))) x += g->adv;
	return x * size / FS_;
}

float Ui::text (float x, float y, float size, const std::string &t, uint32_t c, Align al, Font f, float a, uint32_t oc, float ow)
{
	float tw = width (t, size, f);
	if (al == CENTER) x -= tw / 2; else if (al == RIGHT) x -= tw;
	float k = size * s / FS_, X = roundf (x * s * 4) / 4, Y = roundf (y * s);
	const char *p = t.data (), *e = p + t.size ();
	float sharp = SPR * 2 * k;		// pixels par unité de la texture (127/255 = SPR texels)
	float o = std::min (ow * s, SPR * k * 0.92f);
	while (p < e) {
		const Glyph *g = glyph (f, utf8 (p, e));
		if (!g) continue;
		if (g->w) quad (X + g->ox * k, Y + g->oy * k, X + (g->ox + g->w) * k, Y + (g->oy + g->h) * k, g->x / AWf, g->y / AHf, (g->x + g->w) / AWf, (g->y + g->h) / AHf, o, sharp, 0, 0, col (c, a), col (oc, 1), 1);
		X += g->adv * k;
	}
	return tw;
}
float Ui::fit (float x, float y, float size, float maxw, const std::string &t, uint32_t c, Align al, Font f, float a, uint32_t oc, float ow)
{
	float tw = width (t, size, f);
	if (tw > maxw) { float n = size * maxw / tw; y -= (size - n) * 0.35f, size = n; }
	return text (x, y, size, t, c, al, f, a, oc, ow);
}
float Ui::para (float x, float y, float ww, float size, const std::string &t, uint32_t c, Align al, bool draw, int maxLines)
{
	float lh = size * 1.32f, Y = y;
	size_t i = 0;
	int n = 0;
	while (i < t.size () && n < maxLines) {
		size_t cut = i, k = i; bool nl = false;
		while (k <= t.size ()) {
			size_t e = k;
			auto glued = [&] { return (e + 1 < t.size () && strchr (":;!?", t[e + 1])) || !t.compare (e + 1, 2, "»") || (e >= 2 && !t.compare (e - 2, 2, "«")); };	// (jamais de « : » en début de ligne)
			while (e < t.size () && t[e] != '\n' && (t[e] != ' ' || glued ())) e++;
			if (width (t.substr (i, e - i), size) > ww && cut > i) break;
			cut = e;
			if (e >= t.size () || t[e] == '\n') { nl = true; break; }
			k = e + 1;
		}
		std::string l = t.substr (i, cut - i);
		if (n == maxLines - 1 && cut < t.size ()) l += "…";
		if (draw) text (al == CENTER ? x + ww / 2 : x, Y + size, size, l, c, al);
		Y += lh, n++;
		i = cut + 1;
		(void) nl;
	}
	return Y - y;
}

void Ui::icon (const char *m, float cx, float cy, float size, int variant, float a, bool grey) { static std::map<std::string, int> ids; auto it = ids.find (m); if (it == ids.end ()) it = ids.emplace (m, G.model (m)).first; icon (it->second, cx, cy, size, variant, a, grey); }
void Ui::icon (int m, float cx, float cy, float size, int variant, float a, bool grey, float yaw, float zoom)
{
	int k = G.thumb (m, variant, yaw, zoom, size * s > 135 && yaw != 0.6f);
	if (k < 0) return;
	float x = k >= 256 ? (k - 256) * 2.0f : (float) (k % 16), y = k >= 256 ? 14.0f : (float) (k / 16), n = k >= 256 ? 2 : 1, hs = size * s / 2, e = 0.5f / 2048;
	quad (cx * s - hs, cy * s - hs, cx * s + hs, cy * s + hs, x / 16 + e, (y + n) / 16 - e, (x + n) / 16 - e, y / 16 + e, grey, 0, 0, 0, col (0xffffff, a), 0, 2);
}

void Ui::bar (float x, float y, float ww, float hh, float fr, uint32_t c, uint32_t back)
{
	rect (x, y, ww, hh, hh / 2, back);
	fr = clampf (fr, 0, 1);
	if (fr > 0.004f) {
		float q = std::max (hh, ww * fr);
		rect (x, y, q, hh, hh / 2, c);
		rect (x + hh * .3f, y + hh * 0.16f, std::max (0.0f, q - hh * .6f), hh * 0.24f, hh * .12f, 0xffffff, 0.35f);
	}
}

bool Ui::hot (float x, float y, float ww, float hh)
{
	if (blocked || mx < cx0 || my < cy0 || mx >= cx1 || my >= cy1) return false;
	if (mx < x || my < y || mx >= x + ww || my >= y + hh) return false;
	over = true;
	return true;
}
bool Ui::area (float x, float y, float ww, float hh)
{
	bool o = hot (x, y, ww, hh);
	return o && released && !dragged && px >= x && py >= y && px < x + ww && py < y + hh;
}

static uint32_t shade (uint32_t c, float k)	// plus sombre (< 1) ou plus clair (> 1)
{
	auto f = [&] (int sh) { float q = (float) (c >> sh & 255); q = k <= 1 ? q * k : q + (255 - q) * (k - 1); return (uint32_t) q << sh; };
	return f (16) | f (8) | f (0);
}

bool Ui::button (float x, float y, float ww, float hh, const std::string &label, uint32_t c, bool on, const char *ico, float size)
{
	bool o = hot (x, y, ww, hh), dn = o && down && !dragged, r = area (x, y, ww, hh);
	if (!on) c = C_GREY;
	float rad = std::min (hh * 0.34f, 14.0f), dy = dn ? 2.0f : 0;
	rect (x, y + 3, ww, hh, rad, shade (c, 0.66f));
	rect (x, y + dy, ww, hh, rad, shade (c, o && on ? 1.24f : 1.12f), 1, shade (c, o && on ? 1.06f : 0.95f));
	rect (x + rad * .5f, y + dy + 2, ww - rad, hh * 0.30f, rad * 0.5f, 0xffffff, 0.16f);
	float iw = ico ? hh * 0.86f : 0, tw = std::min (width (label, size, TITLE), ww - iw - 12), x0 = x + (ww - tw - iw) / 2;
	if (ico) icon (ico, label.empty () ? x + ww / 2 : x0 + iw / 2 - 2, y + dy + hh / 2, hh * 0.86f, 0, 1, !on);
	if (!label.empty ()) fit (x0 + iw, y + dy + hh / 2 + size * 0.36f, size, ww - iw - 12, label, 0xffffff, LEFT, TITLE, 1, shade (c, 0.55f), 1.2f);
	if (r) click = on ? "click" : "no";
	return r && on;
}

bool Ui::round (float cx, float cy, float rad, const char *ico, uint32_t c, const std::string &help, bool sel, int badge)
{
	bool o = hot (cx - rad, cy - rad, rad * 2, rad * 2), dn = o && down && !dragged, r = area (cx - rad, cy - rad, rad * 2, rad * 2);
	float dy = dn ? 2.0f : 0, z = o ? 1.06f : 1;
	shadow (cx - rad, cy - rad, rad * 2, rad * 2, rad, 7, 0.32f, 4);
	pie (cx, cy + 2.5f, rad * z, 1, shade (c, 0.62f));
	pie (cx, cy + dy, rad * z, 1, sel ? C_GOLD : 0xffffff);
	rect (cx - rad * z * 0.86f, cy + dy - rad * z * 0.86f, rad * z * 1.72f, rad * z * 1.72f, rad, shade (c, 1.25f), 1, shade (c, 0.92f));
	icon (ico, cx, cy + dy, rad * 1.42f * z);
	if (badge) {
		float bx = cx + rad * 0.72f, by = cy - rad * 0.72f;
		pie (bx, by, 10.5f, 1, 0xffffff), pie (bx, by, 9, 1, C_RED);
		text (bx, by + 4.6f, 13, badge < 0 ? "!" : badge > 9 ? "9+" : fmt ("%d", badge), 0xffffff, CENTER, TITLE);
	}
	if (o && !help.empty ()) tip = help;
	if (r) click = "click";
	return r;
}

void Ui::panel (float x, float y, float ww, float hh)
{
	shadow (x, y, ww, hh, 22, 26, 0.42f, 10);
	rect (x - 3, y - 3, ww + 6, hh + 6, 24, 0xffffff);
	rect (x, y, ww, hh, 21, 0xf7f9fe, 1, 0xe9eff9);
	hot (x - 3, y - 3, ww + 6, hh + 6);
}

void Ui::rescale (float z) { flush (); s *= z; for (float *q : { &w, &h, &mx, &my, &px, &py }) *q /= z; cx0 = cy0 = 0, cx1 = w, cy1 = h; }
void Ui::clip (float x, float y, float ww, float hh) { flush (); cx0 = std::max (0.0f, x), cy0 = std::max (0.0f, y), cx1 = std::min (w, x + ww), cy1 = std::min (h, y + hh); }
void Ui::unclip () { flush (); cx0 = cy0 = 0, cx1 = w, cy1 = h; }

float Ui::scroll (int id, float x, float y, float ww, float hh, float content, bool horiz)
{
	Scr *q = nullptr;
	for (auto &a : scr) if (a.id == id) q = &a;
	if (!q) scr.push_back ({ id, 0, 0 }), q = &scr.back ();
	float mxs = std::max (0.0f, content - (horiz ? ww : hh));
	bool o = hot (x, y, ww, hh);
	if (o && wheel != 0) q->vel -= wheel * 620;
	bool drag = down && !blocked && px >= x && py >= y && px < x + ww && py < y + hh;
	if (drag) { if (dragged) { float d = horiz ? lmx - mx : lmy - my; q->pos += d; if (dt > 0) q->vel = lerp (q->vel, d / dt, 0.4f); } else q->vel = 0; }
	else q->pos += q->vel * dt, q->vel *= expf (-dt * 7);
	if (q->pos < 0) q->pos = 0, q->vel = 0;
	if (q->pos > mxs) q->pos = mxs, q->vel = 0;
	if (mxs > 0) {
		float f = (horiz ? ww : hh), L = std::max (30.0f, f * f / content), p = (f - L) * q->pos / mxs;
		if (horiz) rect (x + p, y + hh + 3, L, 5, 2.5f, C_GREY, 0.8f); else rect (x + ww + 3, y + p, 5, L, 2.5f, C_GREY, 0.8f);
	}
	return q->pos;
}

float Ui::pop (float t) const
{
	t = clampf (t / 0.34f, 0, 1);
	float u = t - 1;
	return 1 + 2.4f * u * u * u + 1.4f * u * u;
}

std::string fmt (const char *f, ...)
{
	char t[512];
	va_list a;
	va_start (a, f), vsnprintf (t, sizeof t, f, a), va_end (a);
	return t;
}
std::string num (int64_t n)
{
	bool neg = n < 0;
	if (neg) n = -n;
	std::string r;
	const char *dot = tr ("virgule");	// le séparateur décimal : « , » ou « . »
	if (n >= 10000000) { double m = (double) n / 1e6; r = fmt (m < 100 ? "%.1f M" : "%.0f M", m); size_t p = r.find ('.'); if (p != std::string::npos) r.replace (p, 1, *dot == '.' ? "." : ","); }
	else {
		r = fmt ("%lld", (long long) n);
		for (int i = (int) r.size () - 3; i > 0; i -= 3) r.insert ((size_t) i, *dot == '.' ? "," : "\xC2\xA0");
	}
	return neg ? "-" + r : r;
}
std::string dur (double s)
{
	int64_t n = (int64_t) ceil (s);
	if (n < 60) return fmt ("%d s", (int) std::max<int64_t> (n, 0));
	if (n < 3600) return n % 60 && n < 600 ? fmt ("%d min %02d", (int) (n / 60), (int) (n % 60)) : fmt ("%d min", (int) ((n + 59) / 60));
	if (n < 86400) return n % 3600 >= 60 ? fmt ("%d h %02d", (int) (n / 3600), (int) (n % 3600 / 60)) : fmt ("%d h", (int) (n / 3600));
	return fmt ("%d j %d h", (int) (n / 86400), (int) (n % 86400 / 3600));
}

}
