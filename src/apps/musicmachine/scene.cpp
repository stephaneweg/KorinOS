//
// scene.cpp -- la vue Fils (scene.h) : le temps avance de gauche a droite, la hauteur suit les notes ; chaque voix est un
// point qui laisse sa trace et pulse a chaque note. A droite de la ligne du present, les notes a venir.
//
#include "scene.h"
#include <algorithm>
#include <math.h>

namespace mm {

const uint32_t VOICE_COLOR[NCOLORS] = { 0xFF7A59, 0xFFD166, 0x7FD8FF, 0xF7A8D8, 0xC8F07A, 0xFBF3E4, 0xFFA94D, 0x9FB8FF, 0x5FE0B7,
	0xFF9D9D, 0xD9C2FF, 0xE8D9A0 };

// ---- le dessin ---------------------------------------------------------------------------------------------------------
static inline float clamp01 (float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static inline void blend (uint32_t &d, uint32_t c, float a)
{
	unsigned k = (unsigned) (a * 256 + 0.5f), i = 256 - k;		// (a : 0..1)
	unsigned rb = ((d & 0xFF00FF) * i + (c & 0xFF00FF) * k) >> 8 & 0xFF00FF;
	unsigned g = ((d & 0xFF00) * i + (c & 0xFF00) * k) >> 8 & 0xFF00;
	d = rb | g;
}
// un disque, ou un anneau si width > 0
static void disc (const Pixels &px, float cx, float cy, float r, uint32_t c, float a, float width = 0)
{
	if (a <= 0.004f || r <= 0) return;
	float out = r + (width > 0 ? width / 2 : 0) + 1;
	int y0 = std::max (0, (int) floorf (cy - out)), y1 = std::min (px.h - 1, (int) ceilf (cy + out));
	int x0 = std::max (0, (int) floorf (cx - out)), x1 = std::min (px.w - 1, (int) ceilf (cx + out));
	float in = width > 0 ? std::max (0.0f, r - width / 2 - 1) : 0;
	for (int y = y0; y <= y1; y++)
	{
		uint32_t *row = px.p + (long) y * px.stride;
		float dy = y + 0.5f - cy;
		for (int x = x0; x <= x1; x++)
		{
			float dx = x + 0.5f - cx, d2 = dx * dx + dy * dy;
			if (d2 >= out * out) continue;
			if (d2 < in * in)			// (l'interieur vide de l'anneau : saute d'un coup)
			{
				if (dx < 0) x = std::max (x, (int) (cx + sqrtf (in * in - dy * dy)) - 1);
				continue;
			}
			float d = sqrtf (d2), k = width > 0 ? width / 2 - fabsf (d - r) + 0.5f : r - d + 0.5f;
			k = clamp01 (k);
			if (k > 0) blend (row[x], c, a * k);
		}
	}
}
static void vline (const Pixels &px, float x, int y0, float a, uint32_t c)
{
	int i = (int) floorf (x - 0.5f);
	float f = x - 0.5f - i;
	for (int k = 0; k < 2; k++)
	{
		float w = a * (k ? f : 1 - f);
		if (i + k < 0 || i + k >= px.w || w <= 0.004f) continue;
		for (int y = std::max (0, y0); y < px.h; y++) blend (px.p[(long) y * px.stride + i + k], c, w);
	}
}

// ---- le mouvement ------------------------------------------------------------------------------------------------------
static inline float ease (double u) { float v = clamp01 ((float) u); return v * v * (3 - 2 * v); }
struct Where { float key, seen, hit; };		// hauteur ; presence 0..1 ; choc de l'attaque 0..1, qui s'eteint

// ou est le point d'un fil a l'instant t, la derniere note commencee etant la i-eme : il tient sa note, puis glisse vers
// la suivante juste avant elle ; un long silence l'efface
static Where where (const Line &l, int i, double t)
{
	Where w = { 0, 0, 0 };
	if (i < 0) return w;
	const Note &n = l[i];
	w.key = (float) n.key;
	w.seen = 1;
	if (i + 1 < (int) l.size ())
	{
		const Note &q = l[i + 1];
		double g = std::min (0.16, (q.on - n.on) * 0.6);
		if (q.on - n.off < 0.6) w.key += (q.key - n.key) * (g > 0 ? ease ((t - q.on + g) / g) : 0);
		else w.seen = 1 - ease ((t - n.off) / 0.4);
	}
	else w.seen = 1 - ease ((t - n.off) / 0.8);
	w.hit = (float) exp (-(t - n.on) * 7) * (0.45f + 0.55f * n.vel / 127);
	return w;
}

// la percussion : 0 grosse caisse, 1 caisses et toms, 2 cymbales et le reste
static int drum_row (int key)
{
	if (key == 35 || key == 36) return 0;
	if (key == 42 || key == 44 || key == 46 || key == 49 || (key >= 51 && key <= 59)) return 2;
	return 1;
}

void render (const Pixels &px, const Song &s, double t)
{
	const int W = px.w, H = px.h;
	for (int y = 0; y < H; y++) std::fill_n (px.p + (long) y * px.stride, W, (uint32_t) C_BACK);
	if (W < 16 || H < 16) return;
	const float top = std::min (90.0f, H * 0.2f), pps = std::max (70.0f, W / 9.0f), now = W * 0.55f;
	const float U = std::max (4.0f, std::min (W, H) / 90.0f);			// l'unite des epaisseurs
	const float floorH = 36 + (s.drums.empty () ? 0 : U * 6), span = H - floorH - top - 24;
	const double back = now / pps + 0.5, fwd = (W - now) / pps + 0.5;
	auto X = [&] (double at) { return now + (float) (at - t) * pps; };
	auto Y = [&] (float key) { return H - floorH - (key - s.low) / (s.high - s.low) * span; };

	// les temps : un trait chacun, le present s'allume a chaque battement
	int bi = beat_at (s.beats, t);
	float beat = bi < 0 ? 0 : (float) exp (-(t - s.beats[bi]) * 5);
	for (int i = std::max (0, beat_at (s.beats, t - back)); i < (int) s.beats.size () && s.beats[i] < t + fwd; i++)
		vline (px, X (s.beats[i]), (int) top, i == bi ? 0.07f + 0.25f * beat : 0.06f, C_INK);

	// la percussion, trois lignes en bas
	for (int i = std::max (0, note_at (s.drums, t - back)); i < (int) s.drums.size () && s.drums[i].on < t + fwd; i++)
	{
		static const float SIZE[3] = { 0.75f, 0.55f, 0.34f }, FLASH[3] = { 2.3f, 1.6f, 1.05f };
		const Note &n = s.drums[i];
		int k = drum_row (n.key);
		float old = (float) (t - n.on), y = H - U * (2 + 2.4f * k), force = 0.4f + 0.6f * n.vel / 127;
		disc (px, X (n.on), y, U * SIZE[k], C_INK, old < 0 ? 0.14f : 0.12f + 0.25f * std::max (0.0f, 1 - old / (float) back));
		if (old >= 0 && old < 0.5f) { float h = expf (-old * 8); disc (px, now, y, U * FLASH[k] * (0.4f + 0.6f * h), C_INK, h * force); }
	}

	// les notes : a venir, petites ; jouees, sur la trace ; a l'attaque, un anneau qui s'ouvre
	for (size_t v = 0; v < s.voices.size (); v++)
	{
		const std::vector<Note> &N = s.voices[v].notes;
		uint32_t c = VOICE_COLOR[v % NCOLORS];
		for (int i = std::max (0, note_at (N, t - back)); i < (int) N.size () && N[i].on < t + fwd; i++)
		{
			float old = (float) (t - N[i].on), y = Y ((float) N[i].key);
			if (old < 0) disc (px, X (N[i].on), y, U * 0.45f, c, 0.35f * std::max (0.0f, 1 + old / (float) fwd));
			else disc (px, X (N[i].on), y, U * 0.75f, c, std::max (0.0f, 0.9f - old / (float) back));
			if (old >= 0 && old < 0.7f)
				disc (px, now, y, U * (1.6f + 9 * sqrtf (old)), c, 0.7f * (1 - old / 0.7f) * (0.5f + 0.5f * N[i].vel / 127), std::max (1.5f, U * 0.28f));
		}
	}

	// les fils : une colonne de pixels a la fois, l'epaisseur corrigee de la pente
	for (size_t v = 0; v < s.voices.size (); v++)
	{
		uint32_t c = VOICE_COLOR[v % NCOLORS];
		float k0 = s.voices[v].lines.size () > 1 ? 0.7f : 1;			// (plusieurs fils : plus fins)
		for (const Line &l : s.voices[v].lines)
		{
			int i = note_at (l, t);
			const int here = i;
			auto at = [&] (double q) { while (i >= 0 && l[i].on > q) i--; return where (l, i, q); };
			Where right = at (t);
			for (int x = std::min (W - 1, (int) now); x >= 0; x--)
			{
				double q = t + (x - now) / pps;				// (le bord gauche de la colonne)
				Where left = at (q);
				Where r = right;
				right = left;
				if (left.seen < 0.05f || r.seen < 0.05f) { if (i < 0) break; continue; }
				float yl = Y (left.key), yr = Y (r.key), y = (yl + yr) / 2, slope = sqrtf (1 + (yr - yl) * (yr - yl));
				float age = clamp01 ((float) ((t - q) / back)), a = powf (1 - age, 1.5f) * 0.85f * left.seen;
				float half = k0 * U * (0.35f + 0.65f * (1 - age)) / 2;
				if (a <= 0.004f) continue;
				// (une pente raide ne depasse pas ses deux bouts de plus que l'epaisseur du trait : pas de pointe au virage)
				float hi = std::min (yl, yr) - half, lo = std::max (yl, yr) + half;
				int y0 = std::max (0, (int) floorf (hi)), y1 = std::min (H - 1, (int) floorf (lo));
				for (int yy = y0; yy <= y1; yy++)
				{
					float cov = clamp01 (half - fabsf (yy + 0.5f - y) / slope + 0.5f);
					cov = std::min (cov, std::min (clamp01 (yy + 1 - hi), clamp01 (lo - yy)));
					if (cov > 0) blend (px.p[(long) yy * px.stride + x], c, a * cov);
				}
			}
			// le point
			Where w = where (l, here, t);
			if (w.seen < 0.01f) continue;
			float y = Y (w.key), r = k0 * U * (1.5f + 1.7f * w.hit + 0.35f * beat);
			disc (px, now, y, r * 2.4f, c, 0.16f * w.seen);
			disc (px, now, y, r, c, w.seen);
			disc (px, now, y, r * 0.45f, 0xFFFFFF, w.seen * (0.35f + 0.6f * w.hit));
		}
	}
}

} // namespace mm
