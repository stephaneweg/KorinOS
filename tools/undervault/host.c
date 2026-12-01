/*
 * host.c -- Undervault sur l'hote (Linux), sans Korin : le meme main.c, UIKit et AudioKit en bouchons
 * (tools/relics/mkstubs.py), le texte par FreeType et les polices de Korin. Sert a (tools/undervault/run.sh) :
 *
 *   host check                       chaque niveau charge : taille, portes, leviers et grilles, monstres et objets
 *   host shot n out.ppm [script]     une image du niveau n (n = -1 : le titre) apres un script d'entrees :
 *                                    U avancer, D reculer, L R tourner, Q E pas de cote, A agir, a b c d les heros,
 *                                    W attendre ; un nombre apres : autant de fois (« U3 L A ») ; chaque entree
 *                                    laisse passer 16 images (W : une)
 *   UV_AT=x,y,dir                    le groupe pose la ; UV_STATE=map|rest|dead|win|pause : l'ecran a voir
 */
#define UNDERVAULT_NO_MAIN
#include "../../src/apps/undervault/main.c"
#include <time.h>

/* ---- les bouchons qui comptent (comme tools/relics/host.c) -------------------------------------------------- */
static uint32_t *h_canvas, *h_surf, *h_target;
static long h_cw, h_ch;

int uikit_kit_open (void) { return 1; }
int audiokit_kit_open (void) { return 0; }
long ui_init (long v) { memset ((void *) v, 0, sizeof (struct ui_vars)); return 1; }
long ui_screen (long p) { long *s = (long *) p; s[0] = 1280; s[1] = 768; return 0; }
long ui_window_ex (long x, long y, long w, long h, long t, long f)
{
	(void) x; (void) y; (void) t; (void) f;
	ui.w = w; ui.h = h; ui.win = 1;
	ui.surf = (uint32_t *) calloc ((size_t) (w * h), 4);
	return 1;
}
long ui_canvas (long x, long y, long w, long h) { (void) x; (void) y; h_cw = w; h_ch = h; h_canvas = (uint32_t *) calloc ((size_t) (w * h), 4); return 7; }
long ui_canvas_pixels (long cv) { (void) cv; return (long) h_canvas; }
long ui_canvas_begin (long cv) { (void) cv; h_target = h_canvas; return 0; }
long ui_canvas_end (void) { h_target = 0; return 0; }
long ui_surface (long x, long y, long w, long h, long f) { (void) x; (void) y; (void) f; h_surf = (uint32_t *) calloc ((size_t) (w * h), 4); return 9; }
long ui_surface_pixels (long sf) { (void) sf; uikit__ret[1] = ui.w * 4; uikit__ret[2] = ui.w; uikit__ret[3] = ui.h; return (long) h_surf; }
long ui_tokens (void) { static unsigned t[64]; t[TJ_ACCENT / 4] = 0x3C8CE4; return (long) t; }
long ui_tr (long s) { return s; }
/* le texte : FreeType et les polices de Korin (Inter, comme UIKit), pour des images fideles */
#include <ft2build.h>
#include FT_FREETYPE_H
static FT_Library h_ft;
static FT_Face h_face[2];
static FT_Face face_of (long f)
{
	if (!h_ft)
	{
		const char *dir = getenv ("UV_FONTS") ? getenv ("UV_FONTS") : "sdcard/fonts";
		char p[512];
		FT_Init_FreeType (&h_ft);
		snprintf (p, sizeof p, "%s/Inter-Regular.ttf", dir);
		if (FT_New_Face (h_ft, p, 0, &h_face[0])) fprintf (stderr, "police absente : %s\n", p);
		snprintf (p, sizeof p, "%s/Inter-SemiBold.ttf", dir);
		if (FT_New_Face (h_ft, p, 0, &h_face[1])) h_face[1] = h_face[0];
	}
	return h_face[f == (long) ui.font_b ? 1 : 0];
}
static unsigned utf8_next (const unsigned char **ps)
{
	const unsigned char *p = *ps;
	unsigned c = *p++;
	if (c >= 0xF0) { c = (c & 7) << 18 | (p[0] & 63u) << 12 | (p[1] & 63u) << 6 | (p[2] & 63u); p += 3; }
	else if (c >= 0xE0) { c = (c & 15) << 12 | (p[0] & 63u) << 6 | (p[1] & 63u); p += 2; }
	else if (c >= 0xC0) { c = (c & 31) << 6 | (p[0] & 63u); p += 1; }
	*ps = p;
	return c;
}
/* texte -> sa largeur ; draw : dessine dans la cible, la base a (x, base) */
static long h_text (const char *s, long x, long base, long c, long px, long f, int draw)
{
	FT_Face face = face_of (f);
	if (!face) return 0;
	FT_Set_Pixel_Sizes (face, 0, (FT_UInt) px);
	long pen = 0;
	for (const unsigned char *p = (const unsigned char *) s; *p; )
	{
		unsigned ch = utf8_next (&p);
		if (FT_Load_Char (face, ch, draw ? FT_LOAD_RENDER : FT_LOAD_DEFAULT)) continue;
		FT_GlyphSlot g = face->glyph;
		if (draw && h_target)
		{
			FT_Bitmap *bm = &g->bitmap;
			long gx = x + pen + g->bitmap_left, gy = base - g->bitmap_top;
			for (unsigned r = 0; r < bm->rows; r++)
				for (unsigned q = 0; q < bm->width; q++)
				{
					long X = gx + q, Y = gy + r;
					unsigned a = bm->buffer[r * bm->pitch + q];
					if (!a || X < 0 || Y < 0 || X >= h_cw || Y >= h_ch) continue;
					uint32_t *d = h_target + Y * h_cw + X;
					*d = ga_mix (*d, (uint32_t) c, a + (a >> 7));
				}
		}
		pen += g->advance.x >> 6;
	}
	return pen;
}
long ui_text_width (long s, long px, long f) { return h_text ((const char *) s, 0, 0, 0, px, f, 0); }
long ui_fill (long x, long y, long w, long h, long c)
{
	if (!h_target) return 0;
	for (long j = y; j < y + h; j++)
		for (long i = x; i < x + w; i++)
			if (i >= 0 && j >= 0 && i < h_cw && j < h_ch) h_target[j * h_cw + i] = (uint32_t) c;
	return 0;
}
long ui_text (long s, long x, long base, long c, long px, long f, long fl)
{
	(void) fl;
	h_text ((const char *) s, x, base, c, px, f, 1);
	return 0;
}


/* ---- l'image -------------------------------------------------------------------------------------------- */
static void write_ppm (const char *path)
{
	FILE *f = fopen (path, "wb");
	if (!f) { perror (path); return; }
	fprintf (f, "P6\n%d %d\n255\n", GF_W, GF_H);
	for (int i = 0; i < GF_W * GF_H; i++)
	{
		uint32_t v = gf_frame[i];
		unsigned char b[3] = { (unsigned char) (v >> 16), (unsigned char) (v >> 8), (unsigned char) v };
		fwrite (b, 1, 3, f);
	}
	fclose (f);
}

static void steps (int n) { for (int i = 0; i < n; i++) step (); }

static void run_script (const char *s)
{
	while (*s)
	{
		while (*s == ' ') s++;
		char c = *s++;
		if (!c) break;
		int n = 0;
		while (*s >= '0' && *s <= '9') n = n * 10 + (*s++ - '0');
		if (!n) n = 1;
		for (int i = 0; i < n; i++)
		{
			switch (c)
			{
			case 'U': g_latch |= IN_FWD; break;
			case 'D': g_latch |= IN_BACK; break;
			case 'L': g_latch |= IN_TL; break;
			case 'R': g_latch |= IN_TR; break;
			case 'Q': g_latch |= IN_SL; break;
			case 'E': g_latch |= IN_SR; break;
			case 'A': act (); break;
			case 'a': case 'b': case 'c': case 'd': hero_action (c - 'a'); break;
			case 'W': steps (1); continue;
			}
			steps (16);
		}
	}
}

static int check_all (void)
{
	int ok = 1;
	for (int n = 0; n < NLEVELS; n++)
	{
		load_level (n);
		int ntrig = 0, ngate = 0, bad = 0;
		for (int y = 0; y < g_mh; y++)
			for (int x = 0; x < g_mw; x++)
			{
				if (g_k[y][x] == K_GATE) ngate++;
				if (g_k[y][x] == K_PLATE || g_dc[y][x] == DC_LEVER_UP) ntrig++;
				if (is_thin (g_k[y][x]))
				{
					int h = is_solid_wall (x - 1, y) && is_solid_wall (x + 1, y), v = is_solid_wall (x, y - 1) && is_solid_wall (x, y + 1);
					if (h == v) { printf ("  porte (%d,%d) : ni entre deux murs, ni l'autre\n", x, y); bad = 1; }
				}
			}
		for (int y = 0; y < g_mh; y++)
			if ((int) strlen (levels[n].rows[y]) != g_mw) { printf ("  rangee %d : %d cases au lieu de %d\n", y, (int) strlen (levels[n].rows[y]), g_mw); bad = 1; }
		int notes = 0;
		for (int i = 0; i < g_nitem; i++) if (g_item[i].t == IT_NOTE) { if (!levels[n].notes[g_item[i].arg]) { printf ("  inscription %d sans texte\n", g_item[i].arg); bad = 1; } notes++; }
		printf ("%d %s : %d x %d, %d monstres, %d objets (%d inscriptions), %d declencheurs, %d grilles%s\n", n + 1, levels[n].name, g_mw, g_mh,
			g_nmon, g_nitem, notes, ntrig, ngate, bad ? "  ERREUR" : "");
		ok &= !bad && ntrig >= ngate;
	}
	return ok;
}

int main (int argc, char **argv)
{
	init_all ();
	if (argc >= 2 && !strcmp (argv[1], "check")) return check_all () ? 0 : 1;
	if (argc >= 4 && !strcmp (argv[1], "shot"))
	{
		int n = atoi (argv[2]);
		if (n >= 0)
		{
			party_new ();
			start_level (n, 0);
			if (getenv ("UV_AT"))
			{
				int x = g_px, y = g_py, d = g_dir;
				sscanf (getenv ("UV_AT"), "%d,%d,%d", &x, &y, &d);
				g_px = x; g_py = y; g_dir = d & 3;
				g_ang = (float) g_dir * 1.5707963f - 1.5707963f;
			}
			steps (2);
		}
		else steps (60);
		if (argc >= 5) run_script (argv[4]);
		const char *st = getenv ("UV_STATE");
		if (st)
		{
			if (!strcmp (st, "map")) g_map = 1;
			else if (!strcmp (st, "rest")) g_rest = 1;
			else if (!strcmp (st, "dead")) { g_state = GS_DEAD; g_tick = 100; }
			else if (!strcmp (st, "win")) { g_state = GS_WIN; g_tick = 100; g_time = 60 * 60 * 23; }
			else if (!strcmp (st, "pause")) gp_open ();
		}
		g_vdirty = 1;
		draw ();
		gp_draw ();
		write_ppm (argv[3]);
		printf ("groupe (%d,%d) regard %d, etat %d\n", g_px, g_py, g_dir, g_state);
		return 0;
	}
	fprintf (stderr, "host check | host shot n out.ppm [script]\n");
	return 2;
}
