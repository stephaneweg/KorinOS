/*
 * art_world.h -- ce qu'il faut a Undervault hors des souterrains, fait au demarrage comme art.h : les murs et
 * les sols du dehors (colombages, remparts creneles, murs d'arbres, roche de la grotte, palissade ; herbe, terre,
 * paves, eau, planches), le ciel en bande panoramique, le decor pose au sol (arbres, puits, tonneaux, cristaux,
 * coffres...), les habitants (corps et portrait) et les ennemis du dehors (loup, chauve-souris, garde, araignee
 * geante). Les murs « a trous » (arbres, creneaux, palissade) laissent voir le ciel et ce qui est derriere.
 */

enum { TX_HOUSE = TX_N, TX_RAMPART, TX_TREES, TX_ROCK, TX_PALISADE, TX_DOOR4,
       TX_GRASS, TX_DIRT, TX_COBBLE, TX_WATER, TX_PLANKS, TX_CAVEFLOOR, TX_CAVECEIL, TX_FOREST, TX_LAVA, TX_ALL };
static uint32_t g_tex2[TX_ALL - TX_N][TS * TS];
static unsigned char g_holey[TX_ALL];		/* 1 : des points transparents (le rayon continue derriere) */

static inline const uint32_t *tex_of (int t) { return t < TX_N ? g_tex[t] : g_tex2[t - TX_N]; }

enum { DC_HDOOR = DC_N, DC_WINDOW, DC_ALL };
static uint32_t g_deco2[DC_ALL - DC_N][TS * TS];
static inline const uint32_t *deco_of (int d) { return d < DC_N ? g_deco[d] : g_deco2[d - DC_N]; }

/* ---- les murs du dehors ----------------------------------------------------------------------------------- */
static void gen_house (uint32_t *t)
{
	for (int y = 0; y < TS; y++)
		for (int x = 0; x < TS; x++)
		{
			float n = tfbm ((float) x, (float) y, 401);
			uint32_t c = cmul (0xE0D2B0, 0.78f + 0.3f * n, PX_OPQ);	/* le torchis */
			int beam = x < 4 || x > 59 || y < 4 || (y >= 30 && y < 35) || y > 59;
			int d1 = abs ((x - 4) - (y - 35) * 26 / 25) < 3 && y >= 35 && x < 32;	/* une jambe de force */
			int d2 = abs ((59 - x) - (y - 4) * 26 / 26) < 3 && y < 30 && x > 32;
			if (beam || d1 || d2)
			{
				float g = tfbm ((float) x * 3, (float) y * 0.7f, 402);
				c = cmul (0x5A3820, 0.75f + 0.45f * g, PX_OPQ);
				if ((x == 4 || y == 4 || y == 35) && beam) c = cmul (c, 1.25f, PX_OPQ);
			}
			t[y * TS + x] = c;
		}
}

/* un rempart : de grosses pierres de taille, des creneaux en haut (le ciel entre eux) */
static void gen_rampart (uint32_t *t)
{
	for (int y = 0; y < TS; y++)
		for (int x = 0; x < TS; x++)
		{
			if (y < 9 && ((x + 4) % 16) < 7) { t[y * TS + x] = 0; continue; }	/* les creneaux */
			int row = y / 14, ly = y % 14, off = (row & 1) * 12, lx = (x + off) % 24;
			float n = tfbm ((float) x, (float) y, 411);
			float k = (0.75f + 0.4f * n) * (0.85f + 0.3f * rnd01 ((x + off) / 24, row, 412));
			if (lx < 1 || ly < 1) k = 0.45f;
			else if (lx < 3 || ly < 3) k *= 1.15f;
			else if (lx > 21 || ly > 11) k *= 0.8f;
			t[y * TS + x] = cmul (0xA8A090, k, PX_OPQ);
		}
}

/* un mur d'arbres : des troncs, du feuillage dense ; le haut decoupe sur le ciel */
static void gen_trees (uint32_t *t)
{
	for (int y = 0; y < TS; y++)
		for (int x = 0; x < TS; x++)
		{
			float top = 6 + 14 * vnoise ((float) x / 6, 0.5f, 64 / 6 + 1, 420);	/* le bord du feuillage */
			float f = tfbm ((float) x * 1.5f, (float) y * 1.5f, 421);
			if ((float) y < top - 4 * f) { t[y * TS + x] = 0; continue; }
			int trunk = (x % 21) > 7 && (x % 21) < 12 && y > 40;
			uint32_t c;
			if (trunk) c = cmul (0x4A3424, 0.7f + 0.5f * tfbm ((float) x * 4, (float) y, 422), PX_OPQ);
			else
			{
				float leaf = vnoise ((float) x / 3, (float) y / 3, 64 / 3 + 1, 423);
				float k = 0.55f + 0.6f * f * (0.6f + 0.6f * leaf);
				if (y > 44) k *= 0.6f + 0.4f * (float) (64 - y) / 20.0f;	/* le sous-bois, sombre */
				c = cmul (leaf > 0.6f ? 0x4A7A30 : 0x2E5A22, k, PX_OPQ);
				if (f > 0.62f && leaf > 0.55f && y > top + 4 && y < 40) c = 0;	/* un jour entre les feuilles */
			}
			t[y * TS + x] = c;
		}
}

static void gen_rock (uint32_t *t, uint32_t base, int s)
{
	for (int y = 0; y < TS; y++)
		for (int x = 0; x < TS; x++)
		{
			float n = tfbm ((float) x, (float) y, s);
			float r = vnoise ((float) x / 10, (float) y / 5, 64 / 10 + 1, s + 1);
			float k = 0.5f + 0.7f * n * (0.7f + 0.5f * r);
			float cr = fabsf (vnoise ((float) x / 7, (float) y / 9, 64 / 7 + 1, s + 2) - 0.5f);
			if (cr < 0.03f) k *= 0.45f;
			t[y * TS + x] = cmul (base, k, PX_OPQ);
		}
}

static void gen_palisade (uint32_t *t)
{
	for (int y = 0; y < TS; y++)
		for (int x = 0; x < TS; x++)
		{
			int lx = x % 11, log = x / 11;
			float tip = 4 + (float) abs (lx - 5) * 1.6f + rnd01 (log, 0, 431) * 4;
			if ((float) y < tip || lx == 10) { t[y * TS + x] = 0; continue; }
			float g = tfbm ((float) x * 3, (float) y * 0.6f, 432);
			float k = (0.6f + 0.45f * g) * (lx < 3 ? 1.2f : lx > 7 ? 0.7f : 1.0f);
			if (y > 20 && y < 24) k *= 0.55f;			/* la corde */
			t[y * TS + x] = cmul (0x7A5A38, k, PX_OPQ);
		}
}

/* ---- les sols du dehors ---------------------------------------------------------------------------------- */
static void gen_grass (uint32_t *t, uint32_t base, int s)
{
	for (int y = 0; y < TS; y++)
		for (int x = 0; x < TS; x++)
		{
			float n = tfbm ((float) x, (float) y, s);
			float b = rnd01 (x, y, s + 1);
			float k = 0.6f + 0.55f * n + (b > 0.85f ? 0.25f : b < 0.1f ? -0.2f : 0);
			uint32_t c = cmul (base, k, PX_OPQ);
			if (rnd01 (x / 2, y / 2, s + 2) > 0.985f) c = PX_OPQ | (rnd01 (x, y, s + 3) > 0.5f ? 0xE8E070 : 0xE0E0F0);	/* fleurs */
			t[y * TS + x] = c;
		}
}

static void gen_dirt (uint32_t *t)
{
	for (int y = 0; y < TS; y++)
		for (int x = 0; x < TS; x++)
		{
			float n = tfbm ((float) x, (float) y, 441);
			float p = rnd01 (x, y, 442);
			t[y * TS + x] = cmul (0x8A6A48, 0.65f + 0.5f * n + (p > 0.92f ? 0.3f : 0), PX_OPQ);
		}
}

/* des paves : une grille de 16 a centres tires au hasard, chaque point au pave le plus proche */
static void gen_cobble (uint32_t *t)
{
	float cx[16], cy[16];
	for (int i = 0; i < 16; i++)
	{
		cx[i] = (float) (i % 4) * 16 + 4 + rnd01 (i, 0, 451) * 8;
		cy[i] = (float) (i / 4) * 16 + 4 + rnd01 (i, 1, 451) * 8;
	}
	for (int y = 0; y < TS; y++)
		for (int x = 0; x < TS; x++)
		{
			float d1 = 1e9f, d2 = 1e9f;
			int best = 0;
			for (int i = 0; i < 16; i++)
				for (int oy = -1; oy <= 1; oy++)
					for (int ox = -1; ox <= 1; ox++)
					{
						float dx = (float) x - cx[i] - (float) ox * 64, dy = (float) y - cy[i] - (float) oy * 64, d = dx * dx + dy * dy;
						if (d < d1) { d2 = d1; d1 = d; best = i; }
						else if (d < d2) d2 = d;
					}
			float edge = sqrtf (d2) - sqrtf (d1);
			float n = tfbm ((float) x, (float) y, 452);
			float k = edge < 1.5f ? 0.35f : (0.7f + 0.35f * n) * (0.8f + 0.35f * rnd01 (best, 2, 451)) * (edge < 3 ? 0.85f : 1.0f);
			t[y * TS + x] = cmul (0x8C8880, k, PX_OPQ);
		}
}

static void gen_water (uint32_t *t)
{
	for (int y = 0; y < TS; y++)
		for (int x = 0; x < TS; x++)
		{
			float w = sinf ((float) x * 0.196f + 2 * sinf ((float) y * 0.098f)) * 0.5f + 0.5f;
			float n = tfbm ((float) x, (float) y, 461);
			uint32_t c = cmul (0x2A5A80, 0.7f + 0.3f * n + 0.25f * w, PX_OPQ);
			if (w > 0.93f && n > 0.5f) c = PX_OPQ | 0xA8D0F0;
			t[y * TS + x] = c;
		}
}

static void gen_planks (uint32_t *t)
{
	for (int y = 0; y < TS; y++)
		for (int x = 0; x < TS; x++)
		{
			int p = y / 8, ly = y % 8;
			float g = tfbm ((float) x * 0.5f, (float) y * 4, 471 + p);
			float k = (0.62f + 0.45f * g) * (0.85f + 0.3f * rnd01 (p, 0, 472));
			if (ly == 0) k *= 0.45f;
			if (((x + p * 23) % 64) == 0) k *= 0.5f;
			t[y * TS + x] = cmul (0x8A6440, k, PX_OPQ);
		}
}

static void gen_wdecos (void)
{
	/* une porte peinte sur le mur d'une maison */
	uint32_t *t = g_deco2[DC_HDOOR - DC_N];
	memset (t, 0, TS * TS * 4);
	for (int y = 18; y < 64; y++)
		for (int x = 18; x < 46; x++)
		{
			int fr = x < 21 || x > 42 || y < 21;
			float g = tfbm ((float) x * 4, (float) y * 0.5f, 481 + x / 6);
			uint32_t c = fr ? cmul (0x3A2818, 0.9f, PX_OPQ) : cmul (0x7A4E2C, (0.65f + 0.4f * g) * ((x - 21) % 6 == 0 ? 0.6f : 1.0f), PX_OPQ);
			if (!fr && (y == 30 || y == 52)) c = cmul (0x404448, 1, PX_OPQ);
			if (x == 37 && y == 42) c = PX_OPQ | 0xD8B040;
			put (t, x, y, c);
		}
	/* une fenetre aux volets, eclairee */
	t = g_deco2[DC_WINDOW - DC_N];
	memset (t, 0, TS * TS * 4);
	for (int y = 12; y < 30; y++)
		for (int x = 22; x < 42; x++)
		{
			int fr = x < 24 || x > 39 || y < 14 || y > 27 || x == 31 || x == 32 || y == 20;
			put (t, x, y, fr ? (PX_OPQ | 0x3A2818) : (PX_LIT | (((x + y) & 3) ? 0xF0B050 : 0xFFD080)));
		}
	for (int y = 12; y < 30; y++)
	{
		for (int x = 14; x < 21; x++) put (t, x, y, cmul (0x4A6A40, (x == 14 || y == 12) ? 1.2f : 0.85f, PX_OPQ));
		for (int x = 43; x < 50; x++) put (t, x, y, cmul (0x4A6A40, (x == 49 || y == 29) ? 0.7f : 0.9f, PX_OPQ));
	}
}

static void gen_world_textures (void)
{
	gen_house (g_tex2[TX_HOUSE - TX_N]);
	gen_rampart (g_tex2[TX_RAMPART - TX_N]);
	gen_trees (g_tex2[TX_TREES - TX_N]);
	gen_rock (g_tex2[TX_ROCK - TX_N], 0x6A5E52, 490);
	gen_palisade (g_tex2[TX_PALISADE - TX_N]);
	gen_door (g_tex2[TX_DOOR4 - TX_N], 0x2A2A30);
	gen_grass (g_tex2[TX_GRASS - TX_N], 0x5A8A3A, 500);
	gen_grass (g_tex2[TX_FOREST - TX_N], 0x3E6A2E, 505);
	gen_dirt (g_tex2[TX_DIRT - TX_N]);
	gen_cobble (g_tex2[TX_COBBLE - TX_N]);
	gen_water (g_tex2[TX_WATER - TX_N]);
	{						/* la lave : lumineuse, des croutes sombres */
		uint32_t *t = g_tex2[TX_LAVA - TX_N];
		for (int y = 0; y < TS; y++)
			for (int x = 0; x < TS; x++)
			{
				float n = tfbm ((float) x, (float) y, 470), w = sinf ((float) x * 0.196f + 2 * sinf ((float) y * 0.147f)) * 0.5f + 0.5f;
				t[y * TS + x] = n > 0.62f ? cmul (0x3A1A10, 0.7f + n * 0.4f, PX_OPQ) : PX_LIT | (w > 0.7f ? 0xFFD060 : n > 0.45f ? 0xE85010 : 0xFF8020);
			}
	}
	gen_planks (g_tex2[TX_PLANKS - TX_N]);
	gen_rock (g_tex2[TX_CAVEFLOOR - TX_N], 0x5A5048, 510);
	gen_rock (g_tex2[TX_CAVECEIL - TX_N], 0x3A342E, 520);
	g_holey[TX_GATE] = 1;
	g_holey[TX_RAMPART] = g_holey[TX_TREES] = g_holey[TX_PALISADE] = 1;
	gen_wdecos ();
}

/* ---- le ciel : une bande de SKY_W colonnes (un tour complet) et SKY_H rangees (de l'horizon au zenith) ---- */
#define SKY_W		1024
#define SKY_H		128
static uint32_t g_sky[SKY_H][SKY_W];
struct skydef { uint32_t zen, hor, cloud, hills; };

static void gen_sky (const struct skydef *s)
{
	for (int r = 0; r < SKY_H; r++)
	{
		float e = (float) r / (float) (SKY_H - 1);		/* 0 l'horizon, 1 le zenith */
		uint32_t base = cmix (s->hor, s->zen, sqrtf (e));
		for (int c = 0; c < SKY_W; c++)
		{
			float u = (float) c / (float) SKY_W * 32;
			float cl = vnoise (u, e * 6, 32, 601) * 0.6f + vnoise (u * 2.3f, e * 13, 74, 602) * 0.4f;
			cl -= 0.45f + e * 0.35f;
			uint32_t px = base;
			if (cl > 0) px = cmix (base, s->cloud, fminf (cl * 3.0f, 0.85f));
			/* les collines : une ligne de crete, de deux bruits */
			float ridge = 0.05f + 0.10f * vnoise ((float) c / 64, 0.3f, SKY_W / 64, 603) + 0.04f * vnoise ((float) c / 17, 0.7f, SKY_W / 17 + 1, 604);
			if (e < ridge) px = cmix (s->hills, s->hor, e / ridge * 0.35f);
			g_sky[r][c] = px | PX_OPQ;
		}
	}
}

/* ---- le decor pose au sol ---------------------------------------------------------------------------------- */
enum { SC_TREE, SC_BUSH, SC_ROCK, SC_WELL, SC_BARREL, SC_SIGN, SC_ANVIL, SC_STONE, SC_CRYSTAL, SC_CHEST, SC_CHEST_OPEN,
       SC_STALL, SC_STATUE, SC_GOLD, SC_HERB, SC_N };
static gf_sprite_t *g_sspr[SC_N];
struct scdef { float size; int block; };
static const struct scdef scdefs[SC_N] = {
	{ 1.55f, 1 }, { 0.42f, 0 }, { 0.42f, 1 }, { 0.62f, 1 }, { 0.48f, 1 }, { 0.62f, 1 }, { 0.36f, 1 }, { 1.05f, 1 },
	{ 0.62f, 1 }, { 0.36f, 1 }, { 0.36f, 1 }, { 0.8f, 1 }, { 1.0f, 1 }, { 0.18f, 0 }, { 0.24f, 0 },
};

static void gen_scenery (void)
{
	/* un arbre : 64 x 96, tronc et trois masses de feuillage */
	g_sspr[SC_TREE] = sp_begin (64, 96);
	sp_capsule (32, 92, 32, 50, 5, 0x5A4030, 0.3f);
	sp_capsule (32, 70, 22, 56, 2.2f, 0x5A4030, 0.3f);
	sp_ellipse (32, 46, 26, 20, 0x2E5A26, 0.25f);
	sp_ellipse (22, 34, 17, 15, 0x3A6A2C, 0.25f);
	sp_ellipse (42, 30, 18, 16, 0x386A2E, 0.25f);
	sp_ellipse (32, 18, 16, 14, 0x4A7A34, 0.3f);
	for (int i = 0; i < 40; i++)
		sp_disc (8 + rnd01 (i, 0, 701) * 48, 6 + rnd01 (i, 1, 701) * 52, 1.5f + rnd01 (i, 2, 701) * 2, rnd01 (i, 3, 701) > 0.5f ? 0x5A8A3C : 0x24481E, 0);
	sp_outline (0x142410);
	g_sspr[SC_BUSH] = sp_begin (64, 64);
	sp_ellipse (20, 50, 16, 13, 0x3A6A2C, 0.3f);
	sp_ellipse (42, 48, 18, 15, 0x2E5A26, 0.3f);
	sp_ellipse (31, 38, 15, 13, 0x4A7A34, 0.3f);
	for (int i = 0; i < 8; i++) sp_disc (14 + rnd01 (i, 0, 702) * 36, 34 + rnd01 (i, 1, 702) * 22, 1.6f, 0xD03040, 0);
	sp_outline (0x142410);
	g_sspr[SC_ROCK] = sp_begin (64, 64);
	sp_ellipse (32, 46, 28, 18, 0x8A847A, 0.4f);
	sp_ellipse (22, 40, 14, 12, 0x9A948A, 0.4f);
	sp_outline (0x2A2824);
	g_sspr[SC_WELL] = sp_begin (64, 64);
	sp_capsule (10, 30, 10, 60, 2.2f, 0x5A3E28, 0.3f);
	sp_capsule (54, 30, 54, 60, 2.2f, 0x5A3E28, 0.3f);
	sp_tri (4, 30, 60, 30, 32, 6, 0x7A3A28);
	sp_capsule (10, 40, 54, 40, 1.2f, 0x6A4A30, 0.3f);
	sp_capsule (32, 40, 32, 50, 0.6f, 0x8A8070, 0);
	sp_ellipse (32, 54, 24, 9, 0x8A8478, 0.4f);
	sp_ellipse (32, 50, 20, 4, 0x1A2A3A, 0);
	sp_outline (0x201810);
	g_sspr[SC_BARREL] = sp_begin (64, 64);
	sp_ellipse (22, 46, 13, 17, 0x8A5A30, 0.5f);
	sp_ellipse (44, 48, 13, 15, 0x7A5028, 0.5f);
	for (int i = 0; i < 2; i++) { sp_capsule (10, 38 + i * 16.0f, 34, 38 + i * 16.0f, 1, 0x4A4E56, 0.6f); sp_capsule (32, 42 + i * 14.0f, 56, 42 + i * 14.0f, 1, 0x4A4E56, 0.6f); }
	sp_outline (0x201408);
	g_sspr[SC_SIGN] = sp_begin (64, 64);
	sp_capsule (32, 62, 32, 20, 2.2f, 0x6A4A30, 0.3f);
	sp_capsule (12, 22, 52, 22, 7, 0x9A7448, 0.3f);
	for (int i = 0; i < 3; i++) sp_capsule (18, 19 + i * 3.0f, 46 - i * 6.0f, 19 + i * 3.0f, 0.5f, 0x3A2818, 0);
	sp_outline (0x201408);
	g_sspr[SC_ANVIL] = sp_begin (64, 64);
	sp_capsule (24, 58, 40, 58, 5, 0x5A4030, 0.3f);
	sp_capsule (28, 52, 36, 46, 4, 0x3A3E46, 0.8f);
	sp_capsule (12, 40, 52, 40, 5, 0x4A4E56, 1.2f);
	sp_tri (4, 37, 12, 35, 12, 45, 0x4A4E56);
	sp_outline (0x101214);
	g_sspr[SC_STONE] = sp_begin (64, 64);
	sp_capsule (32, 60, 32, 12, 12, 0x8A8A86, 0.3f);
	for (int i = 0; i < 4; i++) sp_disc (26 + i * 4.0f, 24 + i * 7.0f, 1.3f, 0x60C8E0, 1);
	sp_outline (0x242422);
	g_sspr[SC_CRYSTAL] = sp_begin (64, 64);
	for (int i = 0; i < 4; i++)
	{
		float x = 18 + i * 9.0f, h = 30 + rnd01 (i, 0, 711) * 22;
		sp_tri (x - 5, 62, x + 5, 62, x + (rnd01 (i, 1, 711) - 0.5f) * 8, 62 - h, PX_LIT | (i & 1 ? 0x70D8FF : 0x40A0F0));
		sp_tri (x, 62, x + 5, 62, x + (rnd01 (i, 1, 711) - 0.5f) * 8, 62 - h, PX_LIT | 0xB0F0FF);
	}
	sp_ellipse (32, 60, 22, 4, 0x4A4440, 0.2f);
	g_sspr[SC_CHEST] = sp_begin (64, 64);
	sp_capsule (14, 40, 50, 40, 9, 0x7A4E2C, 0.4f);
	for (int y = 40; y < 62; y++) for (int x = 6; x < 58; x++) sp_px[y * 64 + x] = cmul (0x6A4426, (x == 6 || y == 40) ? 1.25f : (x == 57 || y == 61) ? 0.6f : 0.95f + 0.1f * rnd01 (x, y, 712), PX_OPQ);
	for (int x = 6; x < 58; x++) { sp_px[44 * 64 + x] = PX_OPQ | 0x4A4E56; sp_px[45 * 64 + x] = PX_OPQ | 0x3A3E46; }
	sp_disc (32, 46, 3, 0xD8B040, 0);
	sp_outline (0x1A1008);
	g_sspr[SC_CHEST_OPEN] = sp_begin (64, 64);
	for (int y = 40; y < 62; y++) for (int x = 6; x < 58; x++) sp_px[y * 64 + x] = cmul (0x6A4426, (x == 6 || y == 40) ? 1.25f : (x == 57 || y == 61) ? 0.6f : 0.95f, PX_OPQ);
	for (int y = 24; y < 40; y++) for (int x = 8; x < 56; x++) sp_px[y * 64 + x] = cmul (0x5A3820, y < 27 ? 1.2f : 0.85f, PX_OPQ);
	for (int x = 10; x < 54; x++) sp_px[41 * 64 + x] = PX_OPQ | 0x140C06;
	sp_outline (0x1A1008);
	g_sspr[SC_STALL] = sp_begin (64, 64);
	sp_capsule (8, 62, 8, 14, 1.8f, 0x5A3E28, 0.3f);
	sp_capsule (56, 62, 56, 14, 1.8f, 0x5A3E28, 0.3f);
	for (int i = 0; i < 6; i++) sp_tri (2 + i * 10.0f, 8, 12 + i * 10.0f, 8, 7 + i * 10.0f, 20, i & 1 ? 0xE8E0D0 : 0xC03030);
	for (int y = 4; y < 10; y++) for (int x = 2; x < 62; x++) sp_px[y * 64 + x] = PX_OPQ | (((x / 10) & 1) ? 0xE8E0D0 : 0xC03030);
	for (int y = 40; y < 50; y++) for (int x = 6; x < 58; x++) sp_px[y * 64 + x] = cmul (0x8A6440, y == 40 ? 1.3f : 0.9f, PX_OPQ);
	sp_ellipse (18, 36, 4, 5, 0xD02838, 1.2f);
	sp_ellipse (30, 36, 4, 5, 0x3458D8, 1.2f);
	sp_ellipse (44, 37, 6, 4, 0xE0C080, 0.4f);
	sp_outline (0x201408);
	g_sspr[SC_STATUE] = sp_begin (64, 64);
	sp_capsule (20, 62, 44, 62, 4, 0x7A7670, 0.3f);
	sp_capsule (26, 56, 26, 30, 4, 0x9A968E, 0.3f);
	sp_capsule (38, 56, 38, 30, 4, 0x9A968E, 0.3f);
	sp_ellipse (32, 28, 11, 12, 0x9A968E, 0.35f);
	sp_ellipse (32, 12, 6, 7, 0x9A968E, 0.35f);
	sp_capsule (42, 22, 50, 2, 1.6f, 0x8A867E, 0.6f);
	sp_outline (0x2A2824);
	g_sspr[SC_GOLD] = sp_begin (32, 32);
	for (int i = 0; i < 9; i++) sp_ellipse (8 + rnd01 (i, 0, 721) * 16, 18 + rnd01 (i, 1, 721) * 8, 4, 2.5f, 0xF0C030, 1.2f);
	sp_outline (0x3A2808);
	g_sspr[SC_HERB] = sp_begin (32, 32);
	for (int i = 0; i < 5; i++) sp_capsule (16, 30, 8 + i * 4.0f, 10 + (i & 1) * 4.0f, 1.2f, 0x6AA850, 0.3f);
	sp_disc (8, 10, 2.4f, 0xD0E8FF, 1);
	sp_disc (16, 8, 2.4f, 0xD0E8FF, 1);
	sp_disc (24, 10, 2.4f, 0xD0E8FF, 1);
	sp_outline (0x142010);
}

/* ---- les habitants : un corps (64 x 64) et un portrait (40 x 40) ---------------------------------------------- */
struct folk { const char *name; uint32_t skin, hair, cloth, cloth2; int hat, beard, long_hair; };
enum { N_MAUD, N_PIM, N_BERTHE, N_HILDE, N_ALDO, N_TOBIN, N_EDRIC, N_WENNA,
       N_GORM, N_RHEA, N_ANSELME, N_MIRA, N_ZEPHYR, N_OLLO, N_BASTIEN, N_CITIZEN, N_LOIC, N_BARIK, N_DAGNA, N_HOB, N_PIP,
       N_SEVERINE, N_TIBURCE, N_ODON, N_N };
static const struct folk folks[N_N] = {
	{ "Maud, l'Ancienne", 0xE0B8A0, 0xE8E8E8, 0x5A4A7A, 0x3A2E54, 0, 0, 1 },
	{ "Pim le colporteur", 0xE8B090, 0x8A5A30, 0xB08030, 0x6A4A20, 1, 0, 0 },
	{ "Berthe, l'aubergiste", 0xF0C0A0, 0xC07A30, 0xC85A40, 0xF0E8D8, 0, 0, 1 },
	{ "Hilde la forgeronne", 0xD8A080, 0x302420, 0x5A4A3E, 0x2A2420, 0, 0, 0 },
	{ "Le sergent Aldo", 0xD8A888, 0x5A4030, 0x6A7480, 0x9A2020, 2, 1, 0 },
	{ "Tobin", 0xF0C8A8, 0xD8A040, 0x4A7AB0, 0x3A5A80, 0, 0, 0 },
	{ "Edric le chasseur", 0xC8946E, 0x4A3020, 0x4A6A38, 0x6A4A30, 3, 1, 0 },
	{ "Wenna la druidesse", 0xE8C8B0, 0x9AC080, 0xE0E8D0, 0x6A8A50, 0, 0, 1 },
	{ "Gorm l'ermite", 0xC89070, 0xC8C8C8, 0x6A5A48, 0x4A3E30, 4, 1, 0 },
	{ "La capitaine Rhéa", 0xE8B898, 0x2A1E18, 0x3A5A9A, 0xC8C8D0, 2, 0, 1 },
	{ "Frère Anselme", 0xE8C0A0, 0x8A6A4A, 0xE8E0D0, 0xC8A040, 4, 0, 0 },
	{ "Mira l'armurière", 0xD8A080, 0xA03020, 0x6A6E78, 0x3A3A40, 0, 0, 1 },
	{ "Zéphyr le marchand", 0xC8946E, 0x1A1A2A, 0x2A7A8A, 0xE0C060, 1, 1, 0 },
	{ "Ollo le tavernier", 0xF0C0A0, 0xA06A3A, 0xB04A30, 0xE8E0D0, 0, 1, 0 },
	{ "Bastien de la guilde", 0xE0B090, 0x3A2A20, 0x5A3A6A, 0xC0A060, 3, 0, 0 },
	{ "Une passante", 0xF0C8A8, 0x6A4028, 0x8A9A5A, 0xD8C8A0, 0, 0, 1 },
	{ "Loïc le pêcheur", 0xC8946E, 0xB8B0A0, 0x3A5A6A, 0x8A7A5A, 1, 1, 0 },
	{ "Barik, roi de Kharn", 0xD8A080, 0xC87030, 0x8A2A2A, 0xE0C040, 5, 1, 1 },
	{ "Dagna la forgeronne", 0xD09070, 0x302420, 0x5A4A3E, 0x8A5A30, 0, 1, 1 },
	{ "Hob le mineur", 0xC88A68, 0x6A4A30, 0x6A5A40, 0x4A3A2A, 2, 1, 0 },
	{ "Pip", 0xE8B090, 0xC07A30, 0x6A7A9A, 0x4A5A7A, 0, 0, 0 },
	{ "L'abbesse Sévérine", 0xF0D0B8, 0xE8E8E8, 0x2A2A3A, 0xE8E8F0, 4, 0, 0 },
	{ "Frère Tiburce", 0xE8B898, 0x5A4030, 0x6A4A2A, 0x3A2A1A, 4, 0, 0 },
	{ "Frère Odon", 0xD8A888, 0xA8A8A8, 0x6A4A2A, 0x3A2A1A, 4, 1, 0 },
};
static gf_sprite_t *g_nspr[N_N], *g_nface[N_N];

static void gen_folk_body (const struct folk *f, int kid)
{
	float k = kid ? 0.75f : 1.0f, base = 63;
	float hy = base - 52 * k;				/* le centre de la tete */
	sp_capsule (27, base - 14 * k, 27, base - 1, 2.6f * k, 0x3A2E26, 0.3f);
	sp_capsule (37, base - 14 * k, 37, base - 1, 2.6f * k, 0x3A2E26, 0.3f);
	sp_ellipse (32, base - 24 * k, 12 * k, 17 * k, f->cloth, 0.4f);
	sp_ellipse (32, base - 21 * k, 5 * k, 12 * k, f->cloth2, 0.3f);
	sp_capsule (21, base - 36 * k, 17, base - 18 * k, 3 * k, f->cloth, 0.3f);
	sp_capsule (43, base - 36 * k, 47, base - 18 * k, 3 * k, f->cloth, 0.3f);
	sp_disc (17, base - 17 * k, 2.6f * k, f->skin, 0);
	sp_disc (47, base - 17 * k, 2.6f * k, f->skin, 0);
	if (f->long_hair) sp_ellipse (32, hy + 4 * k, 10 * k, 11 * k, f->hair, 0.3f);
	sp_ellipse (32, hy, 8 * k, 9 * k, f->skin, 0.4f);
	sp_ellipse (32, hy - 6 * k, 8.5f * k, 4.5f * k, f->hair, 0.3f);
	if (f->beard) sp_ellipse (32, hy + 6 * k, 6 * k, 4 * k, f->hair, 0.3f);
	if (f->hat == 1) { sp_ellipse (32, hy - 8 * k, 13 * k, 3 * k, 0x6A4A20, 0.3f); sp_ellipse (32, hy - 12 * k, 7 * k, 5 * k, 0x6A4A20, 0.3f); }
	if (f->hat == 2) sp_ellipse (32, hy - 7 * k, 9.5f * k, 6 * k, 0x9AA0A8, 1.2f);
	if (f->hat == 3) sp_tri (22, hy - 6 * k, 42, hy - 6 * k, 34, hy - 18 * k, 0x3A5A2A);
	if (f->hat == 4) { sp_ellipse (32, hy - 2 * k, 11 * k, 12 * k, f->cloth, 0.3f); sp_ellipse (32, hy + 1 * k, 7 * k, 8 * k, f->skin, 0.4f); }
	if (f->hat == 5) for (int i = 0; i < 4; i++) sp_tri (24 + i * 4.5f, hy - 7 * k, 28 + i * 4.5f, hy - 7 * k, 26 + i * 4.5f, hy - 15 * k, 0xF0C030);
	sp_disc (29, hy, 1.1f * k, 0x1A1410, 0);
	sp_disc (35, hy, 1.1f * k, 0x1A1410, 0);
	sp_outline (0x141010);
}

static void gen_folk_face (const struct folk *f)
{
	sp_ellipse (20, 40, 17, 9, f->cloth, 0.5f);
	if (f->long_hair) sp_ellipse (20, 22, 14, 16, f->hair, 0.3f);
	sp_ellipse (20, 19, 10, 12, f->skin, 0.4f);
	sp_ellipse (20, 9, 11, 5, f->hair, 0.3f);
	if (f->beard) sp_ellipse (20, 28, 8, 5, f->hair, 0.3f);
	if (f->hat == 1) { sp_ellipse (20, 7, 17, 3, 0x6A4A20, 0.3f); sp_ellipse (20, 3, 10, 5, 0x6A4A20, 0.3f); }
	if (f->hat == 2) sp_ellipse (20, 6, 12, 7, 0x9AA0A8, 1.2f);
	if (f->hat == 3) sp_tri (8, 9, 32, 9, 24, -6, 0x3A5A2A);
	if (f->hat == 4) { sp_ellipse (20, 18, 14, 16, f->cloth, 0.3f); sp_ellipse (20, 20, 9, 11, f->skin, 0.4f); }
	if (f->hat == 5) for (int i = 0; i < 4; i++) sp_tri (11 + i * 5.0f, 8, 16 + i * 5.0f, 8, 13.5f + i * 5.0f, -1, 0xF0C030);
	sp_disc (16, 19, 1.5f, 0x1A1410, 0);
	sp_disc (24, 19, 1.5f, 0x1A1410, 0);
	sp_capsule (17, 26, 23, 26, 0.6f, cmul (f->skin, 0.6f, 0) & 0xFFFFFF, 0);
	sp_outline (0x101010);
}

static void gen_folks (void)
{
	for (int i = 0; i < N_N; i++)
	{
		g_nspr[i] = sp_begin (64, 64);
		gen_folk_body (&folks[i], i == N_TOBIN || i == N_PIP || i == N_BARIK || i == N_DAGNA || i == N_HOB);
		g_nface[i] = sp_begin (40, 40);
		gen_folk_face (&folks[i]);
	}
}

/* ---- les ennemis du dehors ------------------------------------------------------------------------------------ */
static void gen_wolf (int f)
{
	uint32_t fur = 0x6A6A70, dk = 0x4A4A50;
	sp_capsule (24, 50, 22, 62, 3, dk, 0.3f);
	sp_capsule (40, 50, 42, 62, 3, dk, 0.3f);
	sp_ellipse (32, 46, 17, 12, fur, 0.4f);
	sp_capsule (52, 46, 60, 30, 3, fur, 0.3f);
	float hy = f ? 40 : 34;
	sp_tri (20, hy - 6, 26, hy - 8, 22, hy - 20, dk);
	sp_tri (44, hy - 6, 38, hy - 8, 42, hy - 20, dk);
	sp_ellipse (32, hy, 12, 10, fur, 0.4f);
	sp_ellipse (32, hy + 6, 6, 5, 0x9A9AA0, 0.4f);
	sp_disc (32, hy + 3, 1.8f, 0x101010, 0);
	sp_disc (27, hy - 3, 2, 0xFFD020, 1);
	sp_disc (37, hy - 3, 2, 0xFFD020, 1);
	if (f) { sp_ellipse (32, hy + 10, 5, 3, 0x300808, 0); sp_disc (29.5f, hy + 9, 1, 0xFFFFF0, 0); sp_disc (34.5f, hy + 9, 1, 0xFFFFF0, 0); }
	sp_outline (0x141418);
}

static void gen_bat (int f)
{
	float wy = f ? 14 : 26;
	sp_tri (32, 30, 2, wy, 14, 40, 0x3A2E36);
	sp_tri (32, 30, 62, wy, 50, 40, 0x3A2E36);
	sp_tri (14, 40, 2, wy, 8, 34, 0x2A2026);
	sp_tri (50, 40, 62, wy, 56, 34, 0x2A2026);
	sp_ellipse (32, 34, 7, 9, 0x4A3A44, 0.4f);
	sp_tri (26, 28, 30, 26, 27, 18, 0x4A3A44);
	sp_tri (38, 28, 34, 26, 37, 18, 0x4A3A44);
	sp_disc (29.5f, 32, 1.3f, 0xFF3030, 1);
	sp_disc (34.5f, 32, 1.3f, 0xFF3030, 1);
	sp_outline (0x100C10);
}

static void gen_guard (int f)
{
	gen_skel (f);
	sp_ellipse (32, 9, 9.5f, 6, 0x7A8088, 1.4f);			/* le heaume */
	sp_capsule (32, 4, 32, 0, 1.2f, 0xC02020, 0.3f);
	sp_ellipse (14, 38, 8, 11, 0x7A2020, 0.6f);			/* l'ecu */
	sp_capsule (14, 30, 14, 46, 1, 0xD8B040, 0.6f);
	sp_capsule (7, 38, 21, 38, 1, 0xD8B040, 0.6f);
	sp_ellipse (32, 31, 10, 8, 0x6A7078, 1.0f);			/* le plastron */
	sp_outline (0x1A1A1E);
}

static void gen_bigspider (int f)
{
	gen_spider (f);
	for (int i = 0; i < 64 * 64; i++)				/* (une autre robe : tachetee de jaune) */
	{
		uint32_t v = sp_px[i];
		if ((v >> 24) == 0xFF && ((v >> 16) & 255) < 80 && (v & 255) > ((v >> 8) & 255) && rnd01 (i % 64 / 3, i / 64 / 3, 731) > 0.8f)
			sp_px[i] = PX_OPQ | 0xC0A030;
	}
}

static void gen_brigand (int f)
{
	struct folk b = { 0, 0xC8946E, 0x2A1E18, 0x6A3A2A, 0x3A2A1A, 4, 1, 0 };
	gen_folk_body (&b, 0);
	if (!f) sp_capsule (47, 46, 54, 28, 2.4f, 0x5A3E28, 0.3f);
	else { sp_capsule (47, 46, 50, 22, 1.6f, 0xC8D0DC, 1.2f); sp_capsule (43, 24, 56, 24, 1.2f, 0xC8A040, 0.6f); }
	sp_capsule (24, 20, 40, 20, 2, 0x2A1A14, 0.2f);		/* le masque */
	sp_disc (29, 19, 1.1f, 0xE8E0D0, 0);
	sp_disc (35, 19, 1.1f, 0xE8E0D0, 0);
	sp_outline (0x140C08);
}

static void gen_drowned (int f)
{
	uint32_t sk = 0x7A9A80, rag = 0x4A5A48;
	sp_capsule (27, 48, 26, 62, 3, sk, 0.3f);
	sp_capsule (37, 48, 38, 62, 3, sk, 0.3f);
	sp_ellipse (32, 38, 12, 15, rag, 0.3f);
	float ay = f ? 22 : 34;
	sp_capsule (21, 28, 12, ay, 2.6f, sk, 0.3f);
	sp_capsule (43, 28, 52, ay, 2.6f, sk, 0.3f);
	sp_ellipse (32, 16, 8, 9, sk, 0.4f);
	sp_capsule (25, 10, 22, 30, 1.2f, 0x2A4A2A, 0);			/* les algues */
	sp_capsule (39, 10, 42, 32, 1.2f, 0x2A4A2A, 0);
	sp_disc (29, 16, 1.6f, 0xD0FFD0, 1);
	sp_disc (35, 16, 1.6f, 0xD0FFD0, 1);
	sp_ellipse (32, 22, 3, f ? 2.4f : 1.2f, 0x101810, 0);
	sp_outline (0x101A10);
}

static void gen_wisp (int f)
{
	for (int y = 0; y < 64; y++)
		for (int x = 0; x < 64; x++)
		{
			float dx = (float) x - 32, dy = (float) y - 30 - (f ? 3 : 0), d = sqrtf (dx * dx + dy * dy * 1.2f) / 15.0f;
			d += (rnd01 (x, y, 760 + f) - 0.5f) * 0.25f;
			if (d < 1) sp_px[y * 64 + x] = PX_LIT | (d < 0.35f ? 0xF0FFFF : d < 0.65f ? 0x90F0E0 : 0x30A0A0);
			float t = (float) (y - 40) / 22.0f;			/* la trainee */
			if (t > 0 && t < 1 && fabsf (dx + sinf ((float) y * 0.3f) * 4) < 4 * (1 - t) && rnd01 (x, y, 770) > 0.4f) sp_px[y * 64 + x] = PX_LIT | 0x40B0B0;
		}
}

static void gen_ratqueen (int f)
{
	gen_rat (f);
	float hy = f ? 40 : 36;
	for (int i = 0; i < 4; i++) sp_tri (23 + i * 5.0f, hy - 10, 27 + i * 5.0f, hy - 10, 25 + i * 5.0f, hy - 19, 0xF0C030);
	sp_capsule (23, hy - 10, 42, hy - 10, 1.2f, 0xE0B020, 0.8f);
	for (int i = 0; i < 64 * 64; i++)				/* (une robe plus sombre) */
		if ((sp_px[i] >> 24) == 0xFF && ((sp_px[i] >> 16) & 255) == 0x7A) sp_px[i] = PX_OPQ | 0x4A3A30;
}

static void gen_salamander (int f)
{
	uint32_t sk = 0xD86A20;
	sp_capsule (32, 60, 50, 50, 3, sk, 0.4f);				/* la queue */
	sp_ellipse (32, 48, 15, 10, sk, 0.6f);
	sp_capsule (20, 50, 14, 60, 2.6f, sk, 0.4f);
	sp_capsule (44, 50, 50, 60, 2.6f, sk, 0.4f);
	float hy = f ? 32 : 36;
	sp_ellipse (32, hy, 11, 8, 0xE87A30, 0.7f);
	sp_disc (27, hy - 2, 1.8f, 0xFFF080, 1);
	sp_disc (37, hy - 2, 1.8f, 0xFFF080, 1);
	if (f) sp_ellipse (32, hy + 5, 5, 3, 0xFFC040, 0), sp_disc (32, hy + 5, 2, 0xFFF0B0, 1);
	for (int i = 0; i < 7; i++) sp_disc (22 + rnd01 (i, 0, 780) * 20, 42 + rnd01 (i, 1, 780) * 12, 1.4f, 0xFFD040, 1);
	sp_outline (0x2A1004);
}

static void gen_ashknight (int f)
{
	uint32_t ar = 0x3A3438;
	sp_capsule (27, 46, 25, 62, 4, ar, 1.0f);
	sp_capsule (37, 46, 39, 62, 4, ar, 1.0f);
	sp_ellipse (32, 34, 14, 15, ar, 1.2f);
	sp_ellipse (18, 24, 7, 6, 0x4A4448, 1.2f);
	sp_ellipse (46, 24, 7, 6, 0x4A4448, 1.2f);
	sp_capsule (17, 28, 15, 44, 3.2f, ar, 1.0f);
	if (!f) { sp_capsule (47, 28, 50, 44, 3.2f, ar, 1.0f); sp_capsule (50, 44, 52, 6, 2.2f, 0x5A5A60, 1.6f); }
	else { sp_capsule (47, 28, 50, 12, 3.2f, ar, 1.0f); sp_capsule (50, 12, 18, 2, 2.2f, 0x5A5A60, 1.6f); }
	sp_ellipse (32, 13, 8, 9, 0x2A2428, 1.2f);
	sp_capsule (27, 13, 37, 13, 0.9f, 0xFF5020, 0);
	for (int i = 0; i < 6; i++) sp_disc (24 + rnd01 (i, 0, 790) * 16, 26 + rnd01 (i, 1, 790) * 18, 0.9f, 0xE04010, 1);
	sp_outline (0x0C0A0C);
}

static void gen_ysme (int f)
{
	uint32_t robe = 0x2A6A6A;
	sp_ellipse (32, 46, 14, 18, robe, 0.4f);
	sp_ellipse (32, 30, 10, 10, robe, 0.4f);
	for (int i = 0; i < 5; i++) sp_ellipse (22 + i * 5.0f, 60, 3, 4, robe, 0.3f);
	if (!f) { sp_capsule (22, 30, 14, 44, 2.4f, 0x8AB0A8, 0.3f); sp_capsule (42, 30, 50, 44, 2.4f, 0x8AB0A8, 0.3f); }
	else
	{
		sp_capsule (22, 30, 10, 16, 2.4f, 0x8AB0A8, 0.3f);
		sp_capsule (42, 30, 54, 16, 2.4f, 0x8AB0A8, 0.3f);
		sp_disc (10, 14, 4, 0x90E8FF, 1);
		sp_disc (54, 14, 4, 0x90E8FF, 1);
	}
	sp_ellipse (32, 18, 11, 14, 0x1A3A3A, 0.3f);			/* les cheveux */
	sp_ellipse (32, 17, 7, 8, 0xB8D0C8, 0.4f);
	sp_disc (29, 16, 1.5f, 0x40F0FF, 1);
	sp_disc (35, 16, 1.5f, 0x40F0FF, 1);
	sp_capsule (25, 8, 39, 8, 1, 0xC0E0E0, 1);
	sp_outline (0x081414);
	sp_dither (50, 58);
}

static void gen_aschar (int f)
{
	uint32_t robe = 0x2A1814, skin = 0x5A3A30;
	sp_ellipse (32, 44, 17, 20, robe, 0.5f);
	sp_ellipse (32, 28, 13, 10, 0x3A2018, 0.5f);
	if (!f) { sp_capsule (19, 28, 10, 46, 3.4f, robe, 0.4f); sp_capsule (45, 28, 54, 46, 3.4f, robe, 0.4f); }
	else
	{
		sp_capsule (19, 28, 8, 12, 3.4f, robe, 0.4f);
		sp_capsule (45, 28, 56, 12, 3.4f, robe, 0.4f);
		for (int y = 0; y < 14; y++)
			for (int x = 0; x < 14; x++)
			{
				float d = sqrtf ((float) ((x - 7) * (x - 7) + (y - 7) * (y - 7)));
				if (d < 6.5f) sp_px[(y + 1) * sp_w + x + 25] = PX_LIT | (d < 3 ? 0xFFF8D0 : d < 5 ? 0xFFA020 : 0xC03010);
			}
	}
	sp_ellipse (32, 15, 8, 9, skin, 0.5f);
	for (int i = 0; i < 5; i++)						/* la couronne de flammes */
		sp_tri (22 + i * 5.0f, 8, 27 + i * 5.0f, 8, 24.5f + i * 5.0f, (float) (i & 1 ? -1 : 2), PX_LIT | (i & 1 ? 0xFFD040 : 0xFF6010));
	sp_disc (28.5f, 15, 1.8f, 0xFFF080, 1);
	sp_disc (35.5f, 15, 1.8f, 0xFFF080, 1);
	for (int i = 0; i < 10; i++) sp_disc (20 + rnd01 (i, 0, 800) * 24, 30 + rnd01 (i, 1, 800) * 28, 0.9f, 0xFF5010, 1);
	sp_outline (0x100604);
}

enum { MO_WOLF = MO_N, MO_BAT, MO_GUARD, MO_BIGSPIDER, MO_BRIGAND, MO_DROWNED, MO_WISP, MO_RATQUEEN, MO_SALAMANDER,
       MO_ASHKNIGHT, MO_YSME, MO_ASCHAR, MO_ALL };
static gf_sprite_t *g_mspr2[MO_ALL - MO_N][2];
static inline const gf_sprite_t *mon_sprite (int t, int f) { return t < MO_N ? g_mspr[t][f] : g_mspr2[t - MO_N][f]; }

static void gen_world_monsters (void)
{
	static void (*const gen[]) (int) = { gen_wolf, gen_bat, gen_guard, gen_bigspider, gen_brigand, gen_drowned, gen_wisp, gen_ratqueen,
					    gen_salamander, gen_ashknight, gen_ysme, gen_aschar };
	for (int m = 0; m < MO_ALL - MO_N; m++)
		for (int f = 0; f < 2; f++)
		{
			g_mspr2[m][f] = sp_begin (64, 64);
			gen[m] (f);
		}
}

/* ---- les objets du monde : or, herbes, minerai, cle de la poterne, lettre --------------------------------- */
enum { IT_GOLD = IT_N, IT_HERB, IT_ORE, IT_POSTERN, IT_LETTER, IT_GEAR, IT_RING, IT_NET, IT_RELIC, IT_ALL };
static gf_sprite_t *g_ispr2[IT_ALL - IT_N];
static inline const gf_sprite_t *item_sprite (int t) { return t < IT_N ? g_ispr[t] : g_ispr2[t - IT_N]; }

static void gen_world_items (void)
{
	g_ispr2[IT_GOLD - IT_N] = sp_begin (32, 32);
	for (int i = 0; i < 7; i++) sp_ellipse (8 + rnd01 (i, 0, 741) * 16, 14 + rnd01 (i, 1, 741) * 10, 5, 3, 0xF0C030, 1.3f);
	sp_outline (0x3A2808);
	g_ispr2[IT_HERB - IT_N] = g_sspr[SC_HERB];
	g_ispr2[IT_ORE - IT_N] = sp_begin (32, 32);
	sp_ellipse (16, 18, 11, 9, 0x4A4E5A, 0.6f);
	for (int i = 0; i < 6; i++) sp_disc (9 + rnd01 (i, 0, 742) * 14, 12 + rnd01 (i, 1, 742) * 12, 1.4f, 0xC0E8FF, 1);
	sp_outline (0x101218);
	g_ispr2[IT_POSTERN - IT_N] = sp_begin (32, 32);
	gen_key (0x4A4E5A);
	g_ispr2[IT_RING - IT_N] = sp_begin (32, 32);
	sp_ellipse (16, 19, 9, 9, 0xF0F0F8, 1.6f);
	sp_hole (16, 19, 5.5f);
	sp_disc (16, 9, 3.6f, 0xE03050, 1);
	sp_outline (0x101018);
	g_ispr2[IT_NET - IT_N] = sp_begin (32, 32);
	for (int i = 0; i < 5; i++) { sp_capsule (4 + i * 6.0f, 6, 6 + i * 5.0f, 28, 0.6f, 0xC8B890, 0); sp_capsule (4, 6 + i * 5.5f, 28, 8 + i * 5.0f, 0.6f, 0xC8B890, 0); }
	sp_disc (6, 26, 2, 0xD0D0E0, 0);
	sp_disc (26, 26, 2, 0xD0D0E0, 0);
	sp_outline (0x2A2010);
	g_ispr2[IT_RELIC - IT_N] = sp_begin (32, 32);
	sp_ellipse (16, 10, 8, 5, 0xE8C040, 1.5f);
	sp_capsule (16, 12, 16, 24, 1.6f, 0xE8C040, 1.2f);
	sp_ellipse (16, 27, 7, 2.5f, 0xE8C040, 1.2f);
	sp_disc (16, 9, 2, 0xFFFFF0, 1);
	sp_outline (0x2A1A04);
	g_ispr2[IT_LETTER - IT_N] = sp_begin (32, 32);
	for (int y = 8; y < 24; y++) for (int x = 4; x < 28; x++) sp_px[y * 32 + x] = cmul (0xE8DCC0, (x == 4 || y == 8) ? 1.1f : 0.95f, PX_OPQ);
	for (int i = 0; i < 12; i++) { sp_px[(8 + i * 8 / 12) * 32 + 4 + i] = PX_OPQ | 0x9A8A6A; sp_px[(8 + i * 8 / 12) * 32 + 27 - i] = PX_OPQ | 0x9A8A6A; }
	sp_disc (16, 17, 3, 0xB02020, 0);
	sp_outline (0x2A2010);
}

/* ---- les emblemes des competences : [heros][rang] (le rang 0 : l'embleme du metier, art.h) -------------- */
static gf_sprite_t *g_abemb[4][3];
static void gen_ability_art (void)
{
	for (int h = 0; h < 4; h++) g_abemb[h][0] = g_emb[h];
	g_abemb[0][1] = sp_begin (26, 26);			/* coup puissant : l'epee et des eclats */
	sp_capsule (5, 21, 21, 5, 2.4f, 0xF0F4FF, 1.6f);
	for (int i = 0; i < 5; i++) sp_disc (18 + cosf ((float) i * 1.25f) * 6, 8 + sinf ((float) i * 1.25f) * 6, 1.3f, 0xFFD040, 1);
	g_abemb[0][2] = sp_begin (26, 26);			/* cri de guerre : un cor */
	sp_capsule (4, 18, 18, 8, 3, 0xD8B070, 0.8f);
	sp_ellipse (20, 7, 4, 5, 0xE8C080, 0.8f);
	for (int i = 0; i < 3; i++) sp_capsule (19 + i * 2.0f, 15 + i * 3.0f, 24, 13 + i * 4.0f, 0.6f, 0xFFE0A0, 0);
	g_abemb[1][1] = sp_begin (26, 26);			/* lame empoisonnee */
	sp_capsule (5, 21, 18, 8, 1.6f, 0xD8E0F0, 1.4f);
	sp_ellipse (20, 18, 3.5f, 4.5f, 0x40E050, 1.2f);
	sp_disc (20, 12, 1.6f, 0x40E050, 1);
	g_abemb[1][2] = sp_begin (26, 26);			/* couteaux lances */
	for (int i = 0; i < 3; i++) sp_capsule (4, 7 + i * 6.0f, 20, 7 + i * 6.0f, 1.2f, 0xD8E0F0, 1.4f);
	g_abemb[2][1] = sp_begin (26, 26);			/* priere : un soleil sur tout le groupe */
	sp_disc (13, 9, 6, 0xFFF0B0, 1);
	for (int i = 0; i < 4; i++) sp_disc (4 + i * 6.0f, 21, 2.5f, 0x90FF90, 1);
	g_abemb[2][2] = sp_begin (26, 26);			/* bouclier sacre */
	sp_ellipse (13, 11, 9, 8, 0xC8D0E0, 1.4f);
	sp_tri (4, 11, 22, 11, 13, 24, 0xC8D0E0);
	sp_capsule (13, 6, 13, 19, 1.2f, 0xFFD040, 0.5f);
	sp_capsule (8, 11, 18, 11, 1.2f, 0xFFD040, 0.5f);
	g_abemb[3][1] = sp_begin (26, 26);			/* trait de givre : un flocon */
	for (int i = 0; i < 3; i++) { float a = (float) i * 1.047f; sp_capsule (13 - cosf (a) * 10, 13 - sinf (a) * 10, 13 + cosf (a) * 10, 13 + sinf (a) * 10, 1.2f, 0xA0E8FF, 0.6f); }
	sp_disc (13, 13, 2.5f, 0xE0F8FF, 1);
	g_abemb[3][2] = sp_begin (26, 26);			/* pluie de feu */
	for (int i = 0; i < 3; i++) { sp_disc (6 + i * 7.0f, 8 + (i & 1) * 9.0f, 3.5f, 0xFF9020, 1); sp_disc (6 + i * 7.0f, 8 + (i & 1) * 9.0f, 1.8f, 0xFFF0A0, 1); }
}

static void gen_world_art (void)
{
	gen_world_textures ();
	gen_scenery ();
	gen_folks ();
	gen_world_monsters ();
	gen_world_items ();
	gen_ability_art ();
}
