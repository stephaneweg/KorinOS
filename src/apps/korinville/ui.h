// ui.h -- Korinville : l'interface, dessinée en GL par-dessus la ville. Mode immédiat, en points : l'écran fait à peu
// près 720 points de haut quelle que soit sa taille. Les couleurs sont 0xRRGGBB, l'opacité à part.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string>
#include <vector>

namespace kv {

enum Font { TITLE = 0, BODY = 1 };
enum Align { LEFT = 0, CENTER = 1, RIGHT = 2 };

// la palette de l'interface
constexpr uint32_t C_INK = 0x23314f, C_SOFT = 0x6b7a99, C_CARD = 0xffffff, C_PANEL = 0xf3f6fc, C_LINE = 0xd9e1ef, C_BLUE = 0x2f86f0, C_GREEN = 0x3fb54a,
	C_ORANGE = 0xf59a1c, C_RED = 0xe5484d, C_PURPLE = 0x8458e0, C_GOLD = 0xffc62e, C_GREY = 0xa9b4c8, C_NIGHT = 0x1b2b4d, C_CREAM = 0xfff6df;

struct Ui {
	float w = 1280, h = 720, s = 1;		// l'écran en points, pixels par point
	float mx = -1, my = -1, wheel = 0;	// la souris, en points
	bool down = false, pressed = false, released = false;
	bool over = false;			// la souris est sur l'interface
	bool blocked = false;			// (ce qui est sous un panneau ne répond pas)
	float time = 0, dt = 0;
	std::string tip;			// bulle d'aide de l'image
	const char *click = nullptr;		// le son demandé par un bouton

	bool init (const uint8_t *font, size_t n, std::string &err);
	void begin (int pw, int ph, float t, float zoom, float pmx, float pmy);
	void end (int fbo);
	void flush ();
	void rescale (float z);	// change l'échelle au milieu d'une image (un grand panneau dans une petite fenêtre)

	void rect (float x, float y, float ww, float hh, float r, uint32_t c, float a = 1, uint32_t c2 = 0xffffffff);	// c2 : couleur du bas
	void fade (float x, float y, float ww, float hh, uint32_t c, float a0, float a1);		// un dégradé d'opacité, de haut en bas
	void shadow (float x, float y, float ww, float hh, float r, float blur, float a = 0.30f, float dy = 4);
	void border (float x, float y, float ww, float hh, float r, float t, uint32_t c, float a = 1);
	void pie (float cx, float cy, float rad, float frac, uint32_t c, float a = 1, float inner = 0);
	void line (float x0, float y0, float x1, float y1, float t, uint32_t c, float a = 1);
	float width (const std::string &t, float size, Font f = BODY) const;
	float text (float x, float y, float size, const std::string &t, uint32_t c = C_INK, Align al = LEFT, Font f = BODY, float a = 1, uint32_t oc = 0, float ow = 0);	// y : la ligne de base ; ow : contour en points
	float fit (float x, float y, float size, float maxw, const std::string &t, uint32_t c = C_INK, Align al = LEFT, Font f = BODY, float a = 1, uint32_t oc = 0, float ow = 0);	// (réduit pour tenir)
	float para (float x, float y, float ww, float size, const std::string &t, uint32_t c = C_SOFT, Align al = LEFT, bool draw = true, int maxLines = 99);	// -> hauteur
	void icon (const char *model, float cx, float cy, float size, int variant = 0, float a = 1, bool grey = false);
	void icon (int model, float cx, float cy, float size, int variant = 0, float a = 1, bool grey = false, float yaw = 0.6f, float zoom = 1);
	void bar (float x, float y, float ww, float hh, float frac, uint32_t c, uint32_t back = 0xd9e1ef);

	bool hot (float x, float y, float ww, float hh);	// la souris y est
	bool area (float x, float y, float ww, float hh);	// un clic y a commencé et fini
	bool button (float x, float y, float ww, float hh, const std::string &label, uint32_t col, bool on = true, const char *ico = nullptr, float size = 16);
	bool round (float cx, float cy, float rad, const char *ico, uint32_t col, const std::string &help, bool sel = false, int badge = 0);
	void panel (float x, float y, float ww, float hh);
	void clip (float x, float y, float ww, float hh);
	void unclip ();
	float scroll (int id, float x, float y, float ww, float hh, float content, bool horiz = false);	// -> décalage ; à appeler avant clip
	float pop (float t) const;				// une entrée qui rebondit : 0 -> 1

	void rawKeep (bool k) { over |= k; }
	size_t mark () const { return v.size (); }
	void turn (size_t from, float cx, float cy, int quarters);	// tourne ce qui est dessiné depuis mark (), autour d’un point (une table vue de quatre côtés)
private:
	struct V { float x, y, u, v, b[4]; uint32_t c, c2; float mode; };
	std::vector<V> v;
	float cx0 = 0, cy0 = 0, cx1 = 1e9f, cy1 = 1e9f;
	float px = -1, py = -1;			// où le clic a commencé
	bool dragged = false;
	struct Scr { int id; float pos, vel; };
	std::vector<Scr> scr;
	float lmx = 0, lmy = 0;
	void quad (float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, float b0, float b1, float b2, float b3, uint32_t c, uint32_t c2, float mode);
};

extern Ui U;

std::string fmt (const char *f, ...) __attribute__ ((format (printf, 1, 2)));
std::string num (int64_t n);		// 12 345, 1,2 M
std::string dur (double s);		// 45 s, 12 min, 3 h 20

}
