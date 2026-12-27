// canvas.cpp -- voir canvas.h.
#include "ui/canvas.h"
#include <GLES3/gl3.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_MULTIPLE_MASTERS_H
#include FT_STROKER_H
#include FT_GLYPH_H
#include FT_ADVANCES_H

Rect2 Rect2::intersection (const Rect2 &o) const
{
	float x0 = std::max (pos.x, o.pos.x), y0 = std::max (pos.y, o.pos.y);
	float x1 = std::min (end ().x, o.end ().x), y1 = std::min (end ().y, o.end ().y);
	return Rect2 (x0, y0, std::max (0.f, x1 - x0), std::max (0.f, y1 - y0));
}

float StyleBox::content_margin (int side) const
{
	if (margin[side] >= 0) return margin[side];
	return empty || line ? 0 : bw[side];
}

StyleRef make_sb (Color bg, Color border, float radius, float bw, float margin)
{
	auto s = std::make_shared<StyleBox> ();
	s->bg = bg;
	s->border = border;
	s->set_border_width_all (bw);
	s->set_corner_radius_all (radius);
	s->set_content_margin_all (margin);
	return s;
}

// ---------------------------------------------------------------- polices

struct Glyph
{
	int page = -1;
	int x = 0, y = 0, w = 0, h = 0;	// dans la page
	int left = 0, top = 0;		// décalage du bitmap (pixels)
	float advance = 0;
	bool ok = false;
};

struct Font
{
	FT_Face face = nullptr;
	std::string path;
	int weight = 0;
	std::map<uint64_t, Glyph> glyphs;	// (taille << 40 | contour << 32 | caractère)
	std::map<int, float> kern_cache;
};

namespace {
FT_Library s_ft;
std::vector<FontRef> s_fallbacks;
std::map<std::string, FontRef> s_fonts;
struct Page
{
	GLuint tex = 0;
	int shelf_x = 0, shelf_y = 0, shelf_h = 0;
};
std::vector<Page> s_pages;
const int PAGE = 2048;
FT_Stroker s_stroker;
}

static void set_size (Font &f, int px)
{
	FT_Set_Pixel_Sizes (f.face, 0, (FT_UInt) std::max (1, px));
}

FontRef Fonts::load (const std::string &path, int weight)
{
	std::string key = path + "#" + std::to_string (weight);
	auto it = s_fonts.find (key);
	if (it != s_fonts.end ()) return it->second;
	if (!s_ft) FT_Init_FreeType (&s_ft);
	auto f = std::make_shared<Font> ();
	f->path = path;
	f->weight = weight;
	if (FT_New_Face (s_ft, path.c_str (), 0, &f->face))
	{
		fprintf (stderr, "police introuvable : %s\n", path.c_str ());
		f->face = nullptr;
	}
	else if (weight > 0)
	{
		FT_MM_Var *mm = nullptr;
		if (FT_Get_MM_Var (f->face, &mm) == 0 && mm)
		{
			std::vector<FT_Fixed> coords (mm->num_axis);
			for (FT_UInt a = 0; a < mm->num_axis; a++)
			{
				coords[a] = mm->axis[a].def;
				if (mm->axis[a].tag == FT_MAKE_TAG ('w', 'g', 'h', 't')) coords[a] = (FT_Fixed) weight << 16;
			}
			FT_Set_Var_Design_Coordinates (f->face, mm->num_axis, coords.data ());
			FT_Done_MM_Var (s_ft, mm);
		}
	}
	s_fonts[key] = f;
	return f;
}

void Fonts::add_fallback (const std::string &path)
{
	FontRef f = load (path);
	if (f->face) s_fallbacks.push_back (f);
}

static bool atlas_put (int w, int h, int &page, int &x, int &y)
{
	if (w > PAGE || h > PAGE) return false;
	for (int pass = 0; pass < 2; pass++)
	{
		if (s_pages.empty () || pass == 1)
		{
			Page p;
			glGenTextures (1, &p.tex);
			glBindTexture (GL_TEXTURE_2D, p.tex);
			std::vector<unsigned char> zero ((size_t) PAGE * PAGE, 0);
			glPixelStorei (GL_UNPACK_ALIGNMENT, 1);
			glTexImage2D (GL_TEXTURE_2D, 0, GL_R8, PAGE, PAGE, 0, GL_RED, GL_UNSIGNED_BYTE, zero.data ());
			glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
			glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
			glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
			glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
			s_pages.push_back (p);
		}
		Page &p = s_pages.back ();
		if (p.shelf_x + w + 1 > PAGE)
		{
			p.shelf_x = 0;
			p.shelf_y += p.shelf_h + 1;
			p.shelf_h = 0;
		}
		if (p.shelf_y + h + 1 > PAGE) continue;
		x = p.shelf_x;
		y = p.shelf_y;
		p.shelf_x += w + 1;
		p.shelf_h = std::max (p.shelf_h, h);
		page = (int) s_pages.size () - 1;
		return true;
	}
	return false;
}

static Font *face_for (Font *f, unsigned cp)
{
	if (f->face && FT_Get_Char_Index (f->face, cp)) return f;
	for (auto &fb : s_fallbacks)
		if (FT_Get_Char_Index (fb->face, cp)) return fb.get ();
	return f;
}

static const Glyph &glyph (Font *f, int px, int outline, unsigned cp)
{
	uint64_t key = (uint64_t) px << 40 | (uint64_t) (outline & 255) << 32 | cp;
	auto it = f->glyphs.find (key);
	if (it != f->glyphs.end ()) return it->second;
	Glyph &g = f->glyphs[key];
	Font *ff = face_for (f, cp);
	if (!ff->face) return g;
	set_size (*ff, px);
	FT_UInt gi = FT_Get_Char_Index (ff->face, cp);
	if (FT_Load_Glyph (ff->face, gi, FT_LOAD_DEFAULT | FT_LOAD_NO_BITMAP)) return g;
	g.advance = ff->face->glyph->advance.x / 64.0f;
	FT_Glyph gl;
	if (FT_Get_Glyph (ff->face->glyph, &gl)) return g;
	if (outline > 0)
	{
		if (!s_stroker) FT_Stroker_New (s_ft, &s_stroker);
		FT_Stroker_Set (s_stroker, (FT_Fixed) (outline * 64 / 2), FT_STROKER_LINECAP_ROUND, FT_STROKER_LINEJOIN_ROUND, 0);
		FT_Glyph_StrokeBorder (&gl, s_stroker, 0, 1);
	}
	if (FT_Glyph_To_Bitmap (&gl, FT_RENDER_MODE_NORMAL, nullptr, 1) == 0)
	{
		FT_BitmapGlyph bg = (FT_BitmapGlyph) gl;
		g.w = (int) bg->bitmap.width;
		g.h = (int) bg->bitmap.rows;
		g.left = bg->left;
		g.top = bg->top;
		if (g.w > 0 && g.h > 0 && atlas_put (g.w, g.h, g.page, g.x, g.y))
		{
			std::vector<unsigned char> buf ((size_t) g.w * g.h);
			for (int r = 0; r < g.h; r++) memcpy (&buf[(size_t) r * g.w], bg->bitmap.buffer + (size_t) r * bg->bitmap.pitch, g.w);
			glBindTexture (GL_TEXTURE_2D, s_pages[g.page].tex);
			glPixelStorei (GL_UNPACK_ALIGNMENT, 1);
			glTexSubImage2D (GL_TEXTURE_2D, 0, g.x, g.y, g.w, g.h, GL_RED, GL_UNSIGNED_BYTE, buf.data ());
		}
	}
	FT_Done_Glyph (gl);
	g.ok = true;
	return g;
}

static unsigned utf8_next (const std::string &s, size_t &i)
{
	unsigned char c = (unsigned char) s[i++];
	if (c < 0x80) return c;
	int n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
	unsigned cp = c & (0x3F >> n);
	for (int k = 0; k < n && i < s.size (); k++) cp = cp << 6 | ((unsigned char) s[i++] & 0x3F);
	return cp;
}

static float kerning (Font *f, unsigned a, unsigned b)
{
	if (!f->face || !FT_HAS_KERNING (f->face)) return 0;
	FT_Vector k;
	FT_Get_Kerning (f->face, FT_Get_Char_Index (f->face, a), FT_Get_Char_Index (f->face, b), FT_KERNING_DEFAULT, &k);
	return k.x / 64.0f;
}

float Fonts::text_width (const FontRef &f, int size, const std::string &text)
{
	if (!f) return 0;
	// avances en unités de dessin (sans rendre de bitmap), mises à la taille logique
	float w = 0;
	unsigned prev = 0;
	for (size_t i = 0; i < text.size ();)
	{
		unsigned cp = utf8_next (text, i);
		if (cp == '\n') continue;
		Font *ff = face_for (f.get (), cp);
		if (!ff->face) continue;
		FT_UInt gi = FT_Get_Char_Index (ff->face, cp);
		FT_Fixed adv = 0;
		FT_Get_Advance (ff->face, gi, FT_LOAD_NO_SCALE, &adv);
		w += (float) adv * size / ff->face->units_per_EM;
		if (prev && ff == f.get () && FT_HAS_KERNING (ff->face))
		{
			FT_Vector k;
			FT_Get_Kerning (ff->face, FT_Get_Char_Index (ff->face, prev), gi, FT_KERNING_UNSCALED, &k);
			w += (float) k.x * size / ff->face->units_per_EM;
		}
		prev = cp;
	}
	return w;
}

float Fonts::ascent (const FontRef &f, int size)
{
	if (!f || !f->face) return size * 0.8f;
	set_size (*f, size * 4);
	return f->face->size->metrics.ascender / 64.0f / 4.0f;
}

float Fonts::descent (const FontRef &f, int size)
{
	if (!f || !f->face) return size * 0.2f;
	set_size (*f, size * 4);
	return -f->face->size->metrics.descender / 64.0f / 4.0f;
}

float Fonts::line_height (const FontRef &f, int size) { return ascent (f, size) + descent (f, size); }

// ---------------------------------------------------------------- lots de triangles

namespace Canvas {
struct V
{
	float x, y, u, v;
	unsigned char r, g, b, a;
};

struct Xf
{
	float a = 1, b = 0, c = 0, d = 1, tx = 0, ty = 0;	// x' = a x + c y + tx ; y' = b x + d y + ty
	Vec2 apply (Vec2 p) const { return Vec2 (a * p.x + c * p.y + tx, b * p.x + d * p.y + ty); }
	Xf operator* (const Xf &o) const
	{
		Xf r;
		r.a = a * o.a + c * o.b;
		r.b = b * o.a + d * o.b;
		r.c = a * o.c + c * o.d;
		r.d = b * o.c + d * o.d;
		r.tx = a * o.tx + c * o.ty + tx;
		r.ty = b * o.tx + d * o.ty + ty;
		return r;
	}
	float scale () const { return std::sqrt (std::fabs (a * d - b * c)); }
};

static GLuint s_prog, s_vao, s_vbo;
static GLint s_u_mode, s_u_tex, s_u_fb;
static std::vector<V> s_v;
static GLuint s_cur_tex;
static int s_cur_mode;
static int s_fb_w, s_fb_h;
static float s_scale = 1;
static std::vector<Xf> s_xf;
static std::vector<Rect2> s_clip;	// en pixels de la cible
static std::vector<Color> s_mod;

static const char *VS = R"(#version 300 es
precision highp float;
layout(location = 0) in vec2 a_pos;
layout(location = 1) in vec2 a_uv;
layout(location = 2) in vec4 a_col;
uniform vec2 u_fb;
out vec2 v_uv;
out vec4 v_col;
void main ()
{
	v_uv = a_uv;
	v_col = a_col;
	gl_Position = vec4 (a_pos.x / u_fb.x * 2.0 - 1.0, 1.0 - a_pos.y / u_fb.y * 2.0, 0.0, 1.0);
}
)";
static const char *FS = R"(#version 300 es
precision highp float;
uniform sampler2D u_tex;
uniform int u_mode;
in vec2 v_uv;
in vec4 v_col;
out vec4 o;
void main ()
{
	vec4 t = texture (u_tex, v_uv);
	if (u_mode == 1) o = vec4 (v_col.rgb, v_col.a * t.r);
	else o = v_col * t;
}
)";

void init ()
{
	auto stage = [] (GLenum t, const char *src) {
		GLuint s = glCreateShader (t);
		glShaderSource (s, 1, &src, nullptr);
		glCompileShader (s);
		GLint ok;
		glGetShaderiv (s, GL_COMPILE_STATUS, &ok);
		if (!ok)
		{
			char log[1024];
			glGetShaderInfoLog (s, sizeof log, nullptr, log);
			fprintf (stderr, "canvas : %s\n", log);
		}
		return s;
	};
	s_prog = glCreateProgram ();
	glAttachShader (s_prog, stage (GL_VERTEX_SHADER, VS));
	glAttachShader (s_prog, stage (GL_FRAGMENT_SHADER, FS));
	glLinkProgram (s_prog);
	s_u_mode = glGetUniformLocation (s_prog, "u_mode");
	s_u_tex = glGetUniformLocation (s_prog, "u_tex");
	s_u_fb = glGetUniformLocation (s_prog, "u_fb");
	glGenVertexArrays (1, &s_vao);
	glGenBuffers (1, &s_vbo);
	glBindVertexArray (s_vao);
	glBindBuffer (GL_ARRAY_BUFFER, s_vbo);
	glEnableVertexAttribArray (0);
	glVertexAttribPointer (0, 2, GL_FLOAT, GL_FALSE, sizeof (V), (void *) 0);
	glEnableVertexAttribArray (1);
	glVertexAttribPointer (1, 2, GL_FLOAT, GL_FALSE, sizeof (V), (void *) 8);
	glEnableVertexAttribArray (2);
	glVertexAttribPointer (2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof (V), (void *) 16);
	glBindVertexArray (0);
}

static void flush ()
{
	if (s_v.empty ()) return;
	glUseProgram (s_prog);
	glUniform2f (s_u_fb, (float) s_fb_w, (float) s_fb_h);
	glUniform1i (s_u_mode, s_cur_mode);
	glActiveTexture (GL_TEXTURE0);
	glBindTexture (GL_TEXTURE_2D, s_cur_tex ? s_cur_tex : Tex::white ()->id);
	glBindSampler (0, 0);
	glUniform1i (s_u_tex, 0);
	glBindVertexArray (s_vao);
	glBindBuffer (GL_ARRAY_BUFFER, s_vbo);
	glBufferData (GL_ARRAY_BUFFER, s_v.size () * sizeof (V), s_v.data (), GL_STREAM_DRAW);
	glDrawArrays (GL_TRIANGLES, 0, (GLsizei) s_v.size ());
	glBindVertexArray (0);
	s_v.clear ();
}

static void use (GLuint tex, int mode)
{
	if (tex != s_cur_tex || mode != s_cur_mode)
	{
		flush ();
		s_cur_tex = tex;
		s_cur_mode = mode;
	}
}

static void apply_clip ()
{
	flush ();
	if (s_clip.empty ())
	{
		glDisable (GL_SCISSOR_TEST);
		return;
	}
	const Rect2 &r = s_clip.back ();
	glEnable (GL_SCISSOR_TEST);
	int x = (int) std::floor (r.pos.x), y = (int) std::floor (r.pos.y);
	int w = (int) std::ceil (r.end ().x) - x, h = (int) std::ceil (r.end ().y) - y;
	glScissor (x, s_fb_h - y - h, std::max (0, w), std::max (0, h));
}

void begin (int fb_w, int fb_h, float scale)
{
	s_fb_w = fb_w;
	s_fb_h = fb_h;
	s_scale = scale;
	s_xf.clear ();
	Xf base;
	base.a = base.d = scale;
	s_xf.push_back (base);
	s_clip.clear ();
	s_mod.assign (1, Color (1, 1, 1, 1));
	s_cur_tex = 0;
	s_cur_mode = 0;
	glViewport (0, 0, fb_w, fb_h);
	glDisable (GL_DEPTH_TEST);
	glDisable (GL_CULL_FACE);
	glEnable (GL_BLEND);
	glBlendFuncSeparate (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
	glBlendEquation (GL_FUNC_ADD);
	glDisable (GL_SCISSOR_TEST);
}

void end ()
{
	flush ();
	glDisable (GL_SCISSOR_TEST);
}

float scale () { return s_xf.back ().scale (); }

void push_transform (Vec2 offset, float sx, float sy, float rotation, Vec2 pivot)
{
	// translation, puis (autour du pivot) rotation et échelle, comme un Control
	Xf t;
	float c = std::cos (rotation), s = std::sin (rotation);
	t.a = c * sx;
	t.b = s * sx;
	t.c = -s * sy;
	t.d = c * sy;
	Vec2 pv (t.a * pivot.x + t.c * pivot.y, t.b * pivot.x + t.d * pivot.y);
	t.tx = offset.x + pivot.x - pv.x;
	t.ty = offset.y + pivot.y - pv.y;
	s_xf.push_back (s_xf.back () * t);
}

void pop_transform ()
{
	if (s_xf.size () > 1) s_xf.pop_back ();
}

void push_clip (const Rect2 &r)
{
	const Xf &x = s_xf.back ();
	Vec2 a = x.apply (r.pos), b = x.apply (r.end ());
	Rect2 px (Vec2 (std::min (a.x, b.x), std::min (a.y, b.y)), Vec2 (std::fabs (b.x - a.x), std::fabs (b.y - a.y)));
	if (!s_clip.empty ()) px = px.intersection (s_clip.back ());
	s_clip.push_back (px);
	apply_clip ();
}

void pop_clip ()
{
	if (!s_clip.empty ()) s_clip.pop_back ();
	apply_clip ();
}

void push_modulate (Color c) { s_mod.push_back (s_mod.back () * c); }
void pop_modulate ()
{
	if (s_mod.size () > 1) s_mod.pop_back ();
}

static V vert (Vec2 p, Vec2 uv, Color c)
{
	Color m = c * s_mod.back ();
	auto b8 = [] (float f) { return (unsigned char) std::lround (clampff (f, 0, 1) * 255); };
	Vec2 q = s_xf.back ().apply (p);
	return V { q.x, q.y, uv.x, uv.y, b8 (m.r), b8 (m.g), b8 (m.b), b8 (m.a) };
}

// sommets déjà en pixels de la cible
static V vert_px (Vec2 q, Vec2 uv, Color c)
{
	Color m = c * s_mod.back ();
	auto b8 = [] (float f) { return (unsigned char) std::lround (clampff (f, 0, 1) * 255); };
	return V { q.x, q.y, uv.x, uv.y, b8 (m.r), b8 (m.g), b8 (m.b), b8 (m.a) };
}

static void tri_px (Vec2 a, Vec2 b, Vec2 c, Color ca, Color cb, Color cc)
{
	s_v.push_back (vert_px (a, Vec2 (), ca));
	s_v.push_back (vert_px (b, Vec2 (), cb));
	s_v.push_back (vert_px (c, Vec2 (), cc));
}

void rect (const Rect2 &r, Color c)
{
	if (c.a <= 0) return;
	use (0, 0);
	V a = vert (r.pos, Vec2 (), c), b = vert (Vec2 (r.end ().x, r.pos.y), Vec2 (), c), cc = vert (r.end (), Vec2 (), c), d = vert (Vec2 (r.pos.x, r.end ().y), Vec2 (), c);
	s_v.insert (s_v.end (), { a, b, cc, a, cc, d });
}

void rect_outline (const Rect2 &r, Color c, float w)
{
	rect (Rect2 (r.pos, Vec2 (r.size.x, w)), c);
	rect (Rect2 (Vec2 (r.pos.x, r.end ().y - w), Vec2 (r.size.x, w)), c);
	rect (Rect2 (Vec2 (r.pos.x, r.pos.y + w), Vec2 (w, r.size.y - 2 * w)), c);
	rect (Rect2 (Vec2 (r.end ().x - w, r.pos.y + w), Vec2 (w, r.size.y - 2 * w)), c);
}

// triangulation d'un polygone simple (oreilles), en pixels
static float area2 (const std::vector<Vec2> &p)
{
	float a = 0;
	for (size_t i = 0, j = p.size () - 1; i < p.size (); j = i++) a += p[j].x * p[i].y - p[i].x * p[j].y;
	return a;
}

static bool in_tri (Vec2 p, Vec2 a, Vec2 b, Vec2 c)
{
	auto cr = [] (Vec2 o, Vec2 u, Vec2 v) { return (u.x - o.x) * (v.y - o.y) - (u.y - o.y) * (v.x - o.x); };
	float d1 = cr (a, b, p), d2 = cr (b, c, p), d3 = cr (c, a, p);
	bool neg = d1 < 0 || d2 < 0 || d3 < 0, pos = d1 > 0 || d2 > 0 || d3 > 0;
	return !(neg && pos);
}

static std::vector<int> triangulate (const std::vector<Vec2> &p)
{
	std::vector<int> out, idx (p.size ());
	for (size_t i = 0; i < p.size (); i++) idx[i] = (int) i;
	bool ccw = area2 (p) > 0;
	int guard = 0;
	while (idx.size () > 3 && guard++ < 10000)
	{
		bool cut = false;
		for (size_t i = 0; i < idx.size (); i++)
		{
			int a = idx[(i + idx.size () - 1) % idx.size ()], b = idx[i], c = idx[(i + 1) % idx.size ()];
			float cr = (p[b].x - p[a].x) * (p[c].y - p[a].y) - (p[b].y - p[a].y) * (p[c].x - p[a].x);
			if ((cr > 0) != ccw || std::fabs (cr) < 1e-9f) continue;
			bool inside = false;
			for (int k : idx)
				if (k != a && k != b && k != c && in_tri (p[k], p[a], p[b], p[c])) { inside = true; break; }
			if (inside) continue;
			out.insert (out.end (), { a, b, c });
			idx.erase (idx.begin () + i);
			cut = true;
			break;
		}
		if (!cut) break;
	}
	if (idx.size () == 3) out.insert (out.end (), { idx[0], idx[1], idx[2] });
	else if (idx.size () > 3)
		for (size_t i = 1; i + 1 < idx.size (); i++) out.insert (out.end (), { idx[0], idx[i], idx[i + 1] });
	return out;
}

// liseré lissé : une bande de 1 pixel qui passe de c à transparent autour du contour
static void fringe (const std::vector<Vec2> &px, Color c)
{
	size_t n = px.size ();
	if (n < 3) return;
	bool ccw = area2 (px) > 0;
	Color c0 = c.with_alpha (0);
	std::vector<Vec2> out (n);
	for (size_t i = 0; i < n; i++)
	{
		Vec2 p0 = px[(i + n - 1) % n], p1 = px[i], p2 = px[(i + 1) % n];
		Vec2 e0 = (p1 - p0).normalized (), e1 = (p2 - p1).normalized ();
		Vec2 n0 = ccw ? Vec2 (e0.y, -e0.x) : Vec2 (-e0.y, e0.x), n1 = ccw ? Vec2 (e1.y, -e1.x) : Vec2 (-e1.y, e1.x);
		Vec2 m = (n0 + n1).normalized ();
		float d = std::max (0.25f, m.x * n1.x + m.y * n1.y);
		out[i] = p1 + m * (std::min (0.75f / d, 3.0f));
	}
	for (size_t i = 0; i < n; i++)
	{
		size_t j = (i + 1) % n;
		tri_px (px[i], px[j], out[j], c, c, c0);
		tri_px (px[i], out[j], out[i], c, c0, c0);
	}
}

void polygon (const std::vector<Vec2> &pts, Color c, bool aa)
{
	if (pts.size () < 3 || c.a <= 0) return;
	use (0, 0);
	std::vector<Vec2> px;
	px.reserve (pts.size ());
	for (auto &p : pts) px.push_back (s_xf.back ().apply (p));
	for (int i : triangulate (px)) s_v.push_back (vert_px (px[i], Vec2 (), c));
	if (aa) fringe (px, c);
}

void polygon_colors (const std::vector<Vec2> &pts, const std::vector<Color> &cols)
{
	if (pts.size () < 3) return;
	use (0, 0);
	std::vector<Vec2> px;
	for (auto &p : pts) px.push_back (s_xf.back ().apply (p));
	for (int i : triangulate (px)) s_v.push_back (vert_px (px[i], Vec2 (), cols[std::min ((size_t) i, cols.size () - 1)]));
}

void polyline (const std::vector<Vec2> &pts, Color c, float width, bool closed, bool aa)
{
	if (pts.size () < 2 || c.a <= 0) return;
	use (0, 0);
	float w = std::max (1.0f, width * scale ()) * 0.5f;
	std::vector<Vec2> px;
	for (auto &p : pts) px.push_back (s_xf.back ().apply (p));
	if (closed) px.push_back (px[0]);
	Color c0 = c.with_alpha (0);
	for (size_t i = 0; i + 1 < px.size (); i++)
	{
		Vec2 a = px[i], b = px[i + 1];
		Vec2 d = (b - a).normalized ();
		if (d.length () == 0) continue;
		Vec2 n (-d.y, d.x);
		// prolongé de la demi-épaisseur aux jonctions pour fermer les angles
		Vec2 ea = i > 0 || closed ? a - d * (w * 0.5f) : a, eb = i + 2 < px.size () || closed ? b + d * (w * 0.5f) : b;
		Vec2 a0 = ea + n * w, a1 = ea - n * w, b0 = eb + n * w, b1 = eb - n * w;
		tri_px (a0, b0, b1, c, c, c);
		tri_px (a0, b1, a1, c, c, c);
		if (aa)
		{
			Vec2 f = n * 1.0f;
			tri_px (a0, b0, b0 + f, c, c, c0);
			tri_px (a0, b0 + f, a0 + f, c, c0, c0);
			tri_px (a1, b1, b1 - f, c, c, c0);
			tri_px (a1, b1 - f, a1 - f, c, c0, c0);
		}
	}
}

void line (Vec2 a, Vec2 b, Color c, float width) { polyline ({ a, b }, c, width, false, true); }

void circle (Vec2 center, float radius, Color c)
{
	int n = std::clamp ((int) (radius * scale () * 0.8f), 12, 64);
	std::vector<Vec2> pts;
	for (int i = 0; i < n; i++)
	{
		float a = TAU_F * i / n;
		pts.push_back (center + Vec2 (std::cos (a), std::sin (a)) * radius);
	}
	polygon (pts, c, true);
}

void arc (Vec2 center, float radius, float a0, float a1, int points, Color c, float width)
{
	std::vector<Vec2> pts;
	points = std::max (2, points);
	for (int i = 0; i < points; i++)
	{
		float a = a0 + (a1 - a0) * i / (points - 1);
		pts.push_back (center + Vec2 (std::cos (a), std::sin (a)) * radius);
	}
	polyline (pts, c, width, false, true);
}

// contour d'un rectangle à coins arrondis (rayons par coin), dans le sens horaire à l'écran
// seg_from : rayons dont on prend le découpage des coins (même nombre de points que ce contour-là)
static std::vector<Vec2> rounded (const Rect2 &r, const float rad[4], float sc, const float *seg_from = nullptr)
{
	std::vector<Vec2> out;
	float mx = std::min (r.size.x, r.size.y) * 0.5f;
	const Vec2 corners[4] = { r.pos, Vec2 (r.end ().x, r.pos.y), r.end (), Vec2 (r.pos.x, r.end ().y) };
	const float start[4] = { PI_F, PI_F * 1.5f, 0, PI_F * 0.5f };
	const Vec2 dir[4] = { Vec2 (1, 1), Vec2 (-1, 1), Vec2 (-1, -1), Vec2 (1, -1) };
	for (int k = 0; k < 4; k++)
	{
		float rr = std::max (0.f, std::min (rad[k], mx));
		float rs = seg_from ? std::max (0.f, seg_from[k]) : rr;
		if (rs <= 0.01f)
		{
			out.push_back (corners[k]);
			continue;
		}
		int seg = std::clamp ((int) (rs * sc * 0.6f), 3, 16);
		if (rr <= 0.01f)
		{
			for (int i = 0; i <= seg; i++) out.push_back (corners[k]);
			continue;
		}
		Vec2 c = corners[k] + Vec2 (dir[k].x * rr, dir[k].y * rr);
		for (int i = 0; i <= seg; i++)
		{
			float a = start[k] + (PI_F * 0.5f) * i / seg;
			out.push_back (c + Vec2 (std::cos (a), std::sin (a)) * rr);
		}
	}
	return out;
}

// bande entre deux contours de même nombre de points
static void band (const std::vector<Vec2> &outer, const std::vector<Vec2> &inner, Color c, Color ci)
{
	std::vector<Vec2> po, pi;
	for (auto &p : outer) po.push_back (s_xf.back ().apply (p));
	for (auto &p : inner) pi.push_back (s_xf.back ().apply (p));
	size_t n = std::min (po.size (), pi.size ());
	for (size_t i = 0; i < n; i++)
	{
		size_t j = (i + 1) % n;
		tri_px (po[i], po[j], pi[j], c, c, ci);
		tri_px (po[i], pi[j], pi[i], c, ci, ci);
	}
}

void style_box (const StyleBox &sb, const Rect2 &r0)
{
	if (sb.empty) return;
	if (sb.line)
	{
		if (sb.vertical) rect (Rect2 (r0.pos.x + r0.size.x * 0.5f - sb.thickness * 0.5f, r0.pos.y, sb.thickness, r0.size.y), sb.border);
		else rect (Rect2 (r0.pos.x, r0.pos.y + r0.size.y * 0.5f - sb.thickness * 0.5f, r0.size.x, sb.thickness), sb.border);
		return;
	}
	Rect2 r (r0.pos - Vec2 (sb.expand[0], sb.expand[1]), r0.size + Vec2 (sb.expand[0] + sb.expand[2], sb.expand[1] + sb.expand[3]));
	float sc = scale ();
	use (0, 0);
	if (sb.shadow_size > 0 && sb.shadow.a > 0)
	{
		// ombre floue : quelques couches qui s'élargissent
		int layers = 6;
		for (int i = layers; i >= 1; i--)
		{
			float g = sb.shadow_size * i / layers;
			float rad[4];
			for (int k = 0; k < 4; k++) rad[k] = sb.radius[k] + g;
			Rect2 sr (r.pos + sb.shadow_offset - Vec2 (g, g), r.size + Vec2 (2 * g, 2 * g));
			Color sc_col = sb.shadow.with_alpha (sb.shadow.a / layers * 0.9f);
			if (sb.draw_center) polygon (rounded (sr, rad, sc), sc_col, false);
			else band (rounded (sr, rad, sc, rad), rounded (r, sb.radius, sc, rad), sc_col, sc_col);	// sans fond : l'ombre autour seulement
		}
	}
	bool has_border = sb.bw[0] > 0 || sb.bw[1] > 0 || sb.bw[2] > 0 || sb.bw[3] > 0;
	std::vector<Vec2> outer = rounded (r, sb.radius, sc, sb.radius);
	Rect2 inner_r (r.pos + Vec2 (sb.bw[0], sb.bw[1]), r.size - Vec2 (sb.bw[0] + sb.bw[2], sb.bw[1] + sb.bw[3]));
	float irad[4];
	for (int k = 0; k < 4; k++) irad[k] = std::max (0.f, sb.radius[k] - std::max (sb.bw[k], sb.bw[(k + 1) % 4]));
	std::vector<Vec2> inner = rounded (inner_r, irad, sc, sb.radius);
	if (!has_border)
	{
		if (sb.draw_center) polygon (outer, sb.bg, sb.aa);
		return;
	}
	if (sb.draw_center && sb.bg.a > 0) polygon (inner, sb.bg, false);
	// la bordure : bande entre les deux contours (mêmes nombres de points : mêmes segments par coin)
	if (outer.size () == inner.size () && sb.border.a > 0)
	{
		std::vector<Vec2> po, pi;
		for (auto &p : outer) po.push_back (s_xf.back ().apply (p));
		for (auto &p : inner) pi.push_back (s_xf.back ().apply (p));
		size_t n = po.size ();
		for (size_t i = 0; i < n; i++)
		{
			size_t j = (i + 1) % n;
			tri_px (po[i], po[j], pi[j], sb.border, sb.border, sb.border);
			tri_px (po[i], pi[j], pi[i], sb.border, sb.border, sb.border);
		}
		if (sb.aa) fringe (po, sb.border);
	}
	else if (sb.border.a > 0)
	{
		polygon (outer, sb.border, sb.aa);
		if (sb.draw_center) polygon (inner, sb.bg, false);
	}
}

void texture (const TexRef &t, const Rect2 &dst, Color m, Rect2 src, bool flip_y)
{
	if (!t) return;
	texture_id (t->id, dst, m, flip_y);
	(void) src;
}

void texture_id (unsigned id, const Rect2 &dst, Color m, bool flip_y)
{
	use (id, 0);
	float v0 = flip_y ? 1.f : 0.f, v1 = flip_y ? 0.f : 1.f;
	V a = vert (dst.pos, Vec2 (0, v0), m), b = vert (Vec2 (dst.end ().x, dst.pos.y), Vec2 (1, v0), m);
	V c = vert (dst.end (), Vec2 (1, v1), m), d = vert (Vec2 (dst.pos.x, dst.end ().y), Vec2 (0, v1), m);
	s_v.insert (s_v.end (), { a, b, c, a, c, d });
}

static float draw_run (Font *f, int px, int outline_px, Vec2 origin_px, const std::string &s, Color c, float sc)
{
	float x = origin_px.x;
	unsigned prev = 0;
	for (size_t i = 0; i < s.size ();)
	{
		unsigned cp = utf8_next (s, i);
		if (cp == '\n') continue;
		if (prev) x += kerning (f, prev, cp) * 1.0f;
		const Glyph &g = glyph (f, px, outline_px, cp);
		if (g.page >= 0 && g.w > 0)
		{
			use (s_pages[g.page].tex, 1);
			float x0 = std::round (x) + g.left, y0 = std::round (origin_px.y) - g.top;
			float u0 = (float) g.x / PAGE, v0 = (float) g.y / PAGE, u1 = (float) (g.x + g.w) / PAGE, v1 = (float) (g.y + g.h) / PAGE;
			V a = vert_px (Vec2 (x0, y0), Vec2 (u0, v0), c), b = vert_px (Vec2 (x0 + g.w, y0), Vec2 (u1, v0), c);
			V cc = vert_px (Vec2 (x0 + g.w, y0 + g.h), Vec2 (u1, v1), c), d = vert_px (Vec2 (x0, y0 + g.h), Vec2 (u0, v1), c);
			s_v.insert (s_v.end (), { a, b, cc, a, cc, d });
		}
		// (l'avance est celle du caractère sans contour)
		const Glyph &plain = outline_px ? glyph (f, px, 0, cp) : g;
		x += plain.advance;
		prev = cp;
	}
	return (x - origin_px.x) / sc;
}

float text (const FontRef &f, int size, Vec2 pos, const std::string &s, Color c, int outline_size, Color outline)
{
	if (!f || s.empty ()) return 0;
	float sc = scale ();
	int px = std::max (1, (int) std::lround (size * sc));
	Vec2 o = s_xf.back ().apply (pos);
	if (outline_size > 0 && outline.a > 0)
	{
		int opx = std::max (1, (int) std::lround (outline_size * sc));
		draw_run (f.get (), px, opx, o, s, outline.with_alpha (outline.a * c.a), sc);
	}
	return draw_run (f.get (), px, 0, o, s, c, sc);
}
}
