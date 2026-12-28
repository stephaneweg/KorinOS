// canvas.h -- le dessin 2D de l'interface (l'équivalent de CanvasItem de Godot) : rectangles, polygones, traits,
// arcs, StyleBoxFlat (coins arrondis, bordure, ombre), textures et texte FreeType (contour compris), découpe et
// transformations. Coordonnées logiques (1600 × 900 mis à l'échelle de la fenêtre, comme stretch canvas_items).
#pragma once
#include <memory>
#include <string>
#include <vector>
#include "gfx/math3d.h"
#include "gfx/texture.h"

struct Rect2
{
	Vec2 pos, size;
	Rect2 () {}
	Rect2 (float x, float y, float w, float h) : pos (x, y), size (w, h) {}
	Rect2 (Vec2 p, Vec2 s) : pos (p), size (s) {}
	Vec2 end () const { return pos + size; }
	bool has_point (Vec2 p) const { return p.x >= pos.x && p.y >= pos.y && p.x < pos.x + size.x && p.y < pos.y + size.y; }
	Rect2 grow (float m) const { return Rect2 (pos - Vec2 (m, m), size + Vec2 (2 * m, 2 * m)); }
	Rect2 intersection (const Rect2 &o) const;
	Vec2 center () const { return pos + size * 0.5f; }
};

struct StyleBox
{
	bool empty = false;		// StyleBoxEmpty
	bool line = false;		// StyleBoxLine
	bool vertical = false;
	float thickness = 1;
	Color bg = Color (0.6f, 0.6f, 0.6f, 1);
	Color border = Color (0.8f, 0.8f, 0.8f, 1);
	float bw[4] = { 0, 0, 0, 0 };	// gauche, haut, droite, bas
	float radius[4] = { 0, 0, 0, 0 };	// haut gauche, haut droit, bas droit, bas gauche
	float margin[4] = { -1, -1, -1, -1 };	// marges du contenu (gauche, haut, droite, bas)
	float expand[4] = { 0, 0, 0, 0 };
	Color shadow = Color (0, 0, 0, 0.6f);
	float shadow_size = 0;
	Vec2 shadow_offset;
	bool draw_center = true;
	bool aa = true;
	void set_border_width_all (float w) { for (float &b : bw) b = w; }
	void set_corner_radius_all (float r) { for (float &c : radius) c = r; }
	void set_content_margin_all (float m) { for (float &c : margin) c = m; }
	float content_margin (int side) const;	// marge effective (bordure si non donnée)
	Vec2 minimum_size () const { return Vec2 (content_margin (0) + content_margin (2), content_margin (1) + content_margin (3)); }
};
using StyleRef = std::shared_ptr<StyleBox>;
StyleRef make_sb (Color bg, Color border, float radius, float bw, float margin);

struct Font;
using FontRef = std::shared_ptr<Font>;

namespace Fonts {
FontRef load (const std::string &path, int weight = 0);	// weight : axe « wght » d'une police variable (0 : défaut)
void add_fallback (const std::string &path);
float text_width (const FontRef &f, int size, const std::string &text);
float ascent (const FontRef &f, int size);
float descent (const FontRef &f, int size);
float line_height (const FontRef &f, int size);
}

namespace Canvas {
void init ();
void begin (int fb_w, int fb_h, float scale);	// scale : pixels par unité logique
void end ();					// envoie ce qui reste
float scale ();
void push_transform (Vec2 offset, float sx = 1, float sy = 1, float rotation = 0, Vec2 pivot = Vec2 ());
void pop_transform ();
void push_clip (const Rect2 &r);		// en coordonnées locales courantes
void pop_clip ();
void push_modulate (Color c);
void pop_modulate ();
void rect (const Rect2 &r, Color c);
void rect_outline (const Rect2 &r, Color c, float width = 1);
void polygon (const std::vector<Vec2> &pts, Color c, bool aa = true);
void polygon_colors (const std::vector<Vec2> &pts, const std::vector<Color> &cols);
void polyline (const std::vector<Vec2> &pts, Color c, float width = 1, bool closed = false, bool aa = true);
void line (Vec2 a, Vec2 b, Color c, float width = 1);
void circle (Vec2 center, float radius, Color c);
void arc (Vec2 center, float radius, float a0, float a1, int points, Color c, float width = 1);
void style_box (const StyleBox &sb, const Rect2 &r);
void texture (const TexRef &t, const Rect2 &dst, Color modulate = Color (1, 1, 1, 1), Rect2 src = Rect2 (0, 0, 1, 1), bool flip_y = false);
void texture_id (unsigned gl_tex, const Rect2 &dst, Color modulate = Color (1, 1, 1, 1), bool flip_y = false);
// texte (y : ligne de base) ; rend la largeur
float text (const FontRef &f, int size, Vec2 pos, const std::string &s, Color c, int outline_size = 0, Color outline = Color (0, 0, 0, 1));
}
