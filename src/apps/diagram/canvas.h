//
// canvas.h -- Diagram's canvases (the engine's dg::Canvas, src/lib/diagram/render.h): the view (UIKit: polygons and
// segments in 1/16 px, ui_vp_poly and ui_vp_line; texts by ui_text, measured by ui_text_width at the page's size), and
// PDF (Letters' writer: paths by path_ex, texts as glyphs of the embedded DejaVu, as Folio's export).
//
#ifndef _diagram_canvas_h
#define _diagram_canvas_h

#include <uikit.h>
#include "../../lib/diagram/editor.h"
#include "../../lib/diagram/layout.h"
#include "../letters/pdfwrite.h"
#include <pdfprint.h>

namespace dga {

static struct ui_vars ui;
enum { J_FACE, J_SURFACE, J_CREUX, J_ELEVE, J_ELEVE_BAS, J_LIGNE, J_LIGNE_FORTE, J_TEXTE1, J_TEXTE2, J_TEXTE3,
       J_ACCENT, J_ACCENT_CLAIR, J_ACCENT_FONCE, J_ACCENT_VIF, J_DANGER, J_SUCCES, J_ALERTE };
static const unsigned *s_jet;
static inline unsigned jet (int j) { return s_jet[j] & 0xFFFFFF; }
static bool dark () { return s_jet && (s_jet[TJ_DARK / 4] & 1) != 0; }
#define TR(s)	((const char *) ui_tr ((long) (s)))
template <class T> static inline T wmin (T a, T b) { return a < b ? a : b; }
template <class T> static inline T wmax (T a, T b) { return a > b ? a : b; }

static int lum255 (unsigned c) { return (int) (((c >> 16 & 255) * 299 + (c >> 8 & 255) * 587 + (c & 255) * 114) / 1000); }
// The document's colour c as the theme shows it (DESIGN-DIAGRAMMES.md §9): Givre's as it is; on Onyx Noir's dark page,
// a light fill becomes a deep tint of itself, a dark line or text a light one; the paper's white, the page's surface.
static unsigned theme_color (unsigned c, bool fill)
{
	if (c == dg::NONE || !dark ()) return c;
	if (c == 0xFFFFFF) return fill ? jet (J_SURFACE) : 0xE8EBEF;
	if (fill) return lum255 (c) > 150 ? ui_mix (c, 0x15181D, 205) : c;
	if (c == dg::ACCENT) return jet (J_ACCENT);
	return lum255 (c) < 150 ? ui_mix (c, 0xFFFFFF, 140) : c;
}

// ---- the view's canvas -----------------------------------------------------------------------------------------------
struct UiCanvas : dg::Canvas
{
	float zoom, ox, oy;			// a page point (x, y) is at ((x - ox) * zoom, (y - oy) * zoom) of the view
	bool themed;				// (false: the paper's colours, a thumbnail of the library on its face)
	std::vector<int> pts;
	int vx (float x) const { return (int) lroundf ((x - ox) * zoom * 16); }
	int vy (float y) const { return (int) lroundf ((y - oy) * zoom * 16); }
	void fill (const dg::Path &p, unsigned rgb) override
	{
		if (rgb == dg::NONE) return;
		std::vector<std::vector<dg::Pt>> lines;
		dg::flatten (p, lines, 0.5f / zoom);
		for (const auto &l : lines)
		{
			if (l.size () < 3) continue;
			pts.clear ();
			for (const dg::Pt &q : l) { pts.push_back (vx (q.x)); pts.push_back (vy (q.y)); }
			ui_vp_poly ((long) pts.data (), (long) l.size (), rgb);
		}
	}
	void stroke (const dg::Path &p, unsigned rgb, float w, int dash, bool round) override
	{
		if (rgb == dg::NONE || w <= 0) return;
		std::vector<std::vector<dg::Pt>> lines, ds;
		dg::flatten (p, lines, 0.5f / zoom);
		int th = wmax (12, (int) lroundf (w * zoom * 16));
		for (const auto &l : lines)
		{
			dg::dashes (l, dash, w, ds);
			for (const auto &d : ds)
				for (size_t k = 1; k < d.size (); k++)
				{
					ui_vp_line (vx (d[k - 1].x), vy (d[k - 1].y), vx (d[k].x), vy (d[k].y), th, rgb);
					if (round && k + 1 < d.size () && th > 20) ui_vp_disc (vx (d[k].x), vy (d[k].y), th / 2, rgb);	// (a joint: no notch)
				}
		}
	}
	static long face (bool bold, bool italic) { return ui_font_get (bold ? (italic ? UFN_BOLDITALIC : UFN_BOLD) : italic ? UFN_ITALIC : UFN_SANS); }
	void text (float x, float base, const std::string &s, float size, bool bold, bool italic, unsigned rgb, int anchor, float) override
	{
		int px = (int) lroundf (size * zoom);
		if (px < 4) return;
		long f = face (bold, italic);
		int w = (int) ui_text_width ((long) s.c_str (), px, f);
		int x0 = (int) lroundf ((x - ox) * zoom) - (anchor == dg::AL_CENTER ? w / 2 : anchor == dg::AL_RIGHT ? w : 0);
		ui_text ((long) s.c_str (), x0, (int) lroundf ((base - oy) * zoom), rgb, px, f, 0);
	}
	float text_width (const std::string &s, float size, bool bold) override
	{
		int px = wmax (4, (int) lroundf (size));			// (at the page's size: the lines are cut alike at every zoom)
		return (float) ui_text_width ((long) s.c_str (), px, face (bold, false)) * size / (float) px;
	}
	unsigned color (unsigned c, bool fill) override { return themed ? theme_color (c, fill) : c; }
};

// ---- the PDF's (and the printer's) canvas ----------------------------------------------------------------------------
enum { FACES = 4 };
static const char *const PDF_FACE[FACES] = { "DejaVuSans", "DejaVuSans-Bold", "DejaVuSans-Oblique", "DejaVuSans-BoldOblique" };
static struct { char *data; int len; const unsigned char *cmap; bool tried; } s_ttf[FACES];
static inline unsigned be16 (const unsigned char *p) { return (unsigned) p[0] << 8 | p[1]; }
static inline unsigned be32 (const unsigned char *p) { return (unsigned) p[0] << 24 | (unsigned) p[1] << 16 | (unsigned) p[2] << 8 | p[3]; }
static char *read_file (const char *path, int *n)
{
	FILE *f = fopen (path, "rb");
	if (!f) return 0;
	fseek (f, 0, SEEK_END); long sz = ftell (f); fseek (f, 0, SEEK_SET);
	char *b = new char[(size_t) sz + 1];
	*n = (int) fread (b, 1, (size_t) sz, f); b[*n] = 0;
	fclose (f);
	return b;
}
static bool ttf_load (int face)
{
	if (s_ttf[face].tried) return s_ttf[face].cmap != 0;
	s_ttf[face].tried = true;
	char path[96];
#if defined(__x86_64__)
	snprintf (path, sizeof path, "/res/fonts/%s.ttf", PDF_FACE[face]);
#else
	snprintf (path, sizeof path, "/fonts/%s.ttf", PDF_FACE[face]);
#endif
	s_ttf[face].data = read_file (path, &s_ttf[face].len);
	const unsigned char *b = (const unsigned char *) s_ttf[face].data;
	int len = s_ttf[face].len;
	if (!b || len < 12) return false;
	for (int i = 0, n = (int) be16 (b + 4); i < n && 12 + i * 16 + 16 <= len; i++)
	{
		const unsigned char *e = b + 12 + i * 16;
		if (memcmp (e, "cmap", 4)) continue;
		unsigned off = be32 (e + 8);
		if (off + 4 > (unsigned) len) return false;
		for (int j = 0, k = (int) be16 (b + off + 2); j < k && off + 4 + j * 8 + 8 <= (unsigned) len; j++)
		{
			const unsigned char *r = b + off + 4 + j * 8;
			unsigned so = off + be32 (r + 4);
			if (so + 14 > (unsigned) len) continue;
			if (be16 (b + so) == 4 && ((be16 (r) == 3 && be16 (r + 2) == 1) || be16 (r) == 0)) { s_ttf[face].cmap = b + so; return true; }
		}
	}
	return false;
}
static unsigned ttf_gid (const unsigned char *m, unsigned cp)
{
	if (cp > 0xFFFF) return 0;
	int seg = (int) be16 (m + 6) / 2;
	const unsigned char *ends = m + 14, *starts = ends + seg * 2 + 2, *deltas = starts + seg * 2, *ranges = deltas + seg * 2;
	for (int i = 0; i < seg; i++)
	{
		if (cp > be16 (ends + i * 2)) continue;
		unsigned st = be16 (starts + i * 2);
		if (cp < st) return 0;
		unsigned ro = be16 (ranges + i * 2);
		if (!ro) return (cp + be16 (deltas + i * 2)) & 0xFFFF;
		unsigned g = be16 (ranges + i * 2 + ro + (cp - st) * 2);
		return g ? (g + be16 (deltas + i * 2)) & 0xFFFF : 0;
	}
	return 0;
}
static int utf8_next_cp (const std::string &s, size_t &i)
{
	unsigned c = (unsigned char) s[i++];
	if (c < 0x80) return (int) c;
	int n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
	c &= 0x3F >> n;
	while (n-- > 0 && i < s.size ()) c = c << 6 | ((unsigned char) s[i++] & 0x3F);
	return (int) c;
}
struct PdfCanvas : UiCanvas
{
	pdfw::Writer *w;
	float k, mx, my;			// points per page px, the sheet's margins (points)
	int fid[FACES];
	PdfCanvas (pdfw::Writer *wr, float scale, float marginX, float marginY) : w (wr), k (scale), mx (marginX), my (marginY)
	{
		zoom = 1; ox = oy = 0; themed = false;
		for (int i = 0; i < FACES; i++) fid[i] = -2;
	}
	float X (float x) const { return x * k + mx; }
	float Y (float y) const { return y * k + my; }
	void path_out (const dg::Path &p, std::vector<float> &xy) const { xy.clear (); for (const dg::Pt &q : p.pt) { xy.push_back (X (q.x)); xy.push_back (Y (q.y)); } }
	void fill (const dg::Path &p, unsigned rgb) override
	{
		if (rgb == dg::NONE || p.pt.size () < 2) return;
		std::vector<float> xy; path_out (p, xy);
		w->path_ex (xy.data (), p.verb.data (), (int) p.pt.size (), rgb, 0, 0, 0, false);
	}
	void stroke (const dg::Path &p, unsigned rgb, float lw, int dash, bool round) override
	{
		if (rgb == dg::NONE || lw <= 0 || p.pt.size () < 2) return;
		std::vector<float> xy; path_out (p, xy);
		float d[2] = { dash == dg::DASH_DASHED ? 4 * lw * k : lw * k, dash == dg::DASH_DASHED ? 2.5f * lw * k : 2 * lw * k };
		w->path_ex (xy.data (), p.verb.data (), (int) p.pt.size (), rgb, lw * k, dash ? d : 0, dash ? 2 : 0, round);
	}
	void text (float x, float base, const std::string &s, float size, bool bold, bool italic, unsigned rgb, int anchor, float width) override
	{
		int face = (bold ? 1 : 0) + (italic ? 2 : 0);
		if (fid[face] == -2) fid[face] = ttf_load (face) ? w->add_font ((const unsigned char *) s_ttf[face].data, (unsigned) s_ttf[face].len) : -1;
		if (fid[face] < 0) return;
		long uf = UiCanvas::face (bold, italic);
		int px = wmax (4, (int) lroundf (size));
		float sc = size / (float) px;
		float x0 = x - (anchor == dg::AL_CENTER ? width / 2 : anchor == dg::AL_RIGHT ? width : 0);
		for (size_t i = 0; i < s.size (); )
		{
			size_t at = i;
			unsigned cp = (unsigned) utf8_next_cp (s, i);
			float dx = at ? (float) ui_text_prefix ((long) s.c_str (), (long) at, px, uf) * sc : 0;
			if (cp != ' ') w->glyph (fid[face], size * k, X (x0 + dx), Y (base), ttf_gid (s_ttf[face].cmap, cp), cp, rgb);
		}
	}
};

} // namespace dga

#endif
