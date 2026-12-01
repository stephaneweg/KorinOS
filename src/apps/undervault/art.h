/*
 * art.h -- tout ce qu'Undervault montre est fait ici, au demarrage, sans rien lire : les textures des murs, des
 * sols, des plafonds, des portes et des grilles (64 x 64, bruit periodique : elles se repetent sans couture), les
 * decors poses sur les murs (torche et sa flamme, levier, fontaine, runes, fissure), les monstres (deux images
 * chacun : au repos, a l'attaque), les objets, les projectiles et les portraits du groupe.
 *
 * Un point : 0x00RRGGBB, l'octet haut dit sa nature : 0 transparent, 0xFF opaque, 0xFE lumineux (ni ombre ni
 * brouillard : une flamme, des yeux qui brillent). Les sprites du jeu (monstres, objets) ont la forme de ceux de
 * gamedraw.h (largeur, hauteur, points) : ga_ablit les pose aussi dans le tableau de bord.
 */

#define TS		64
#define TM		63
#define PX_LIT		0xFE000000u		/* un point lumineux */
#define PX_OPQ		0xFF000000u

enum { TX_WALL = 0, TX_DOOR = 8, TX_DOOR1, TX_DOOR2, TX_DOOR3, TX_GATE, TX_FLOOR, TX_CEIL = TX_FLOOR + 4,
       TX_STAIRS = TX_CEIL + 4, TX_PLATE, TX_N };
enum { DC_NONE, DC_TORCH, DC_LEVER_UP, DC_LEVER_DN, DC_FOUNT, DC_RUNE, DC_CRACK, DC_N };
#define NFLAME		4
enum { WP_SWORD, WP_STAFF, WP_DAGGERS, WP_SCEPTER, WP_DAWN, WP_N };	/* les armes a trouver ; la Lame de l'aube : la forge */

static uint32_t g_tex[TX_N][TS * TS];
static uint32_t g_deco[DC_N][TS * TS];
static uint32_t g_flame[NFLAME][TS * TS];

/* ---- bruit, couleurs ------------------------------------------------------------------------------------------ */
static inline uint32_t hash3 (int x, int y, int s)
{
	uint32_t h = (uint32_t) x * 374761393u + (uint32_t) y * 668265263u + (uint32_t) s * 2246822519u;
	h = (h ^ (h >> 13)) * 1274126177u;
	return h ^ (h >> 16);
}
static inline float rnd01 (int x, int y, int s) { return (float) (hash3 (x, y, s) & 0xFFFF) / 65535.0f; }

/* bruit de valeur periodique : x, y en cases du reseau, la periode en cases */
static float vnoise (float x, float y, int per, int s)
{
	int x0 = (int) floorf (x), y0 = (int) floorf (y);
	float fx = x - (float) x0, fy = y - (float) y0;
	fx = fx * fx * (3 - 2 * fx);
	fy = fy * fy * (3 - 2 * fy);
	int ax = ((x0 % per) + per) % per, ay = ((y0 % per) + per) % per;
	int bx = (ax + 1) % per, by = (ay + 1) % per;
	float a = rnd01 (ax, ay, s), b = rnd01 (bx, ay, s), c = rnd01 (ax, by, s), d = rnd01 (bx, by, s);
	return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
}

/* x, y dans la texture (0..64) -> 0..1, periodique sur 64 */
static float tfbm (float x, float y, int s)
{
	return (vnoise (x / 16, y / 16, 4, s) * 0.5f + vnoise (x / 8, y / 8, 8, s + 1) * 0.25f
		+ vnoise (x / 4, y / 4, 16, s + 2) * 0.125f + vnoise (x / 2, y / 2, 32, s + 3) * 0.0625f) / 0.9375f;
}

static inline int clampi (int v, int a, int b) { return v < a ? a : v > b ? b : v; }
static inline uint32_t rgbf (float r, float g, float b)
{
	return PX_OPQ | (uint32_t) clampi ((int) r, 0, 255) << 16 | (uint32_t) clampi ((int) g, 0, 255) << 8 | (uint32_t) clampi ((int) b, 0, 255);
}
/* couleur 0xRRGGBB fois k (garde l'octet haut donne) */
static inline uint32_t cmul (uint32_t c, float k, uint32_t hi)
{
	return hi | ((uint32_t) clampi ((int) ((float) ((c >> 16) & 255) * k), 0, 255) << 16)
		| ((uint32_t) clampi ((int) ((float) ((c >> 8) & 255) * k), 0, 255) << 8)
		| (uint32_t) clampi ((int) ((float) (c & 255) * k), 0, 255);
}
static inline uint32_t cmix (uint32_t a, uint32_t b, float k)
{
	float ik = 1 - k;
	return PX_OPQ | (uint32_t) clampi ((int) (((a >> 16) & 255) * ik + ((b >> 16) & 255) * k), 0, 255) << 16
		| (uint32_t) clampi ((int) (((a >> 8) & 255) * ik + ((b >> 8) & 255) * k), 0, 255) << 8
		| (uint32_t) clampi ((int) ((a & 255) * ik + (b & 255) * k), 0, 255);
}

/* ---- les murs -------------------------------------------------------------------------------------------------- */
struct theme { uint32_t stone, stone2, mortar, floor, floor2, ceil, accent; };
static const struct theme themes[4] = {
	{ 0x7A7670, 0x6A6E74, 0x2A2826, 0x5C5852, 0x4A4844, 0x3A3836, 0x9AB0C8 },	/* pierre grise */
	{ 0xA8987A, 0x948466, 0x3A3024, 0x6E6250, 0x5A503E, 0x463C30, 0xE8D8B0 },	/* ossuaire */
	{ 0x6E7666, 0x5E6A5A, 0x262C22, 0x4E5848, 0x3E4638, 0x30382C, 0x8CC878 },	/* mousse */
	{ 0x6A3E36, 0x58342E, 0x1E1210, 0x4A302A, 0x3A2420, 0x2C1C18, 0xFF7A30 },	/* basalte */
};

/* des briques : rangees de 16 points, briques de 32 (decalees d'une rangee a l'autre) ; alt : l'autre pierre */
static void gen_wall (uint32_t *t, int th, int alt)
{
	const struct theme *T = &themes[th];
	int seed = th * 17 + alt * 5 + 3;
	int bh = alt ? 21 : 16, bw = alt ? 22 : 32;
	for (int y = 0; y < TS; y++)
		for (int x = 0; x < TS; x++)
		{
			int row = y / bh, ly = y % bh;
			if (alt && row == 3) { row = 2; ly = y - 2 * bh; }	/* (3 rangees de 21 et une de 22 : 64) */
			int off = (row & 1) * (bw / 2);
			int bx = (x + off) % TS, id = bx / bw, lx = bx % bw;
			if (alt && id == 2) { id = 2; lx = bx - 2 * bw; }	/* (22 + 22 + 20) */
			int bwid = alt && id == 2 ? 20 : bw;
			float n = tfbm ((float) x, (float) y, seed);
			float tone = 0.78f + 0.36f * rnd01 (id + row * 7, row, seed);
			uint32_t base = rnd01 (id, row * 3 + 1, seed) < 0.35f ? T->stone2 : T->stone;
			float k = tone * (0.72f + 0.5f * n);
			int mort = lx < 2 || ly < 2;
			if (mort)
			{
				t[y * TS + x] = cmul (T->mortar, 0.8f + 0.5f * n, PX_OPQ);
				continue;
			}
			if (lx < 4 || ly < 4) k *= 1.16f;			/* l'arete eclairee, l'ombre */
			if (lx >= bwid - 2 || ly >= bh - 2) k *= 0.74f;
			float pit = vnoise ((float) x / 3, (float) y / 3, 64 / 3 + 1, seed + 9);
			if (pit > 0.82f) k *= 0.7f;				/* des trous dans la pierre */
			uint32_t c = cmul (base, k, PX_OPQ);
			if (th == 2)						/* la mousse, plus dense en bas */
			{
				float m = tfbm ((float) x * 1.0f, (float) y, seed + 40) + (float) y / 120.0f - (alt ? 0.38f : 0.5f);
				if (m > 0.32f) c = cmix (c, cmul (0x4E7A30, 0.7f + n * 0.6f, PX_OPQ), clampi ((int) ((m - 0.32f) * 600), 0, 100) / 100.0f);
			}
			if (th == 1 && alt && ((lx - bwid / 2) * (lx - bwid / 2) + (ly - bh / 2) * (ly - bh / 2) * 2) < 18)
				c = cmul (0x1A140E, 1, PX_OPQ);			/* les orbites des cranes de l'ossuaire */
			t[y * TS + x] = c;
		}
	if (th == 3)							/* le basalte : des veines de lave, lumineuses */
		for (int y = 0; y < TS; y++)
			for (int x = 0; x < TS; x++)
			{
				float v = fabsf (vnoise ((float) x / 16, (float) y / 16, 4, seed + 77) - 0.5f);
				uint32_t o = t[y * TS + x];
				if (v < (alt ? 0.03f : 0.018f) && ((o >> 16) & 255) > 40)	/* (pas dans les joints) */
					t[y * TS + x] = PX_LIT | (v < 0.008f ? 0xFFB050 : 0xC84414);
			}
	if (th == 1 && alt)						/* des cranes : une machoire sous les orbites */
		for (int y = 0; y < TS; y++)
			for (int x = 0; x < TS; x++)
				if ((y % 21) > 13 && (y % 21) < 17 && (((x + ((y / 21) & 1) * 11) % 22) % 3) == 1
				    && ((x + ((y / 21) & 1) * 11) % 22) > 6 && ((x + ((y / 21) & 1) * 11) % 22) < 16)
					t[y * TS + x] = cmul (0x2A2018, 1, PX_OPQ);
}

/* une porte de planches, ferree ; lock : 0 aucune serrure, sinon sa couleur */
static void gen_door (uint32_t *t, uint32_t lock)
{
	for (int y = 0; y < TS; y++)
		for (int x = 0; x < TS; x++)
		{
			int p = x / 8, lx = x % 8;
			float g = tfbm ((float) x * 4, (float) y * 0.5f, 31 + p);
			float k = 0.62f + 0.45f * g + 0.12f * rnd01 (p, 0, 5);
			if (lx == 0) k *= 0.45f;
			else if (lx == 1) k *= 1.15f;
			uint32_t c = cmul (0x7A5232, k, PX_OPQ);
			int band = (y >= 9 && y < 15) || (y >= 49 && y < 55);
			if (band)
			{
				float b = (y == 9 || y == 49) ? 1.3f : (y == 14 || y == 54) ? 0.55f : 0.9f;
				c = cmul (0x5A5E66, b * (0.8f + 0.3f * g), PX_OPQ);
				if ((x % 8) == 4 && (y == 11 || y == 51 || y == 12 || y == 52)) c = cmul (0xB0B6C0, 1, PX_OPQ);
			}
			if (x < 3 || x > 60 || y < 2) c = cmul (0x3A2A1C, 0.9f + 0.2f * g, PX_OPQ);	/* le cadre */
			t[y * TS + x] = c;
		}
	if (lock)							/* la serrure : une plaque et son trou */
		for (int y = 24; y < 42; y++)
			for (int x = 40; x < 54; x++)
			{
				float e = (x == 40 || y == 24) ? 1.35f : (x == 53 || y == 41) ? 0.55f : 1.0f;
				uint32_t c = cmul (lock, e * (0.85f + 0.25f * rnd01 (x, y, 8)), PX_OPQ);
				int kx = x - 47, ky = y - 31;
				if (kx * kx + ky * ky < 5 || (kx >= -1 && kx <= 0 && ky > 0 && ky < 6)) c = PX_OPQ | 0x080604;
				t[y * TS + x] = c;
			}
}

/* une grille de fer : barreaux ; le reste est transparent */
static void gen_gate (uint32_t *t)
{
	for (int y = 0; y < TS; y++)
		for (int x = 0; x < TS; x++)
		{
			int bx = (x + 3) % 10, hb = (y >= 14 && y < 18) || (y >= 44 && y < 48);
			uint32_t c = 0;
			if (bx < 4)
				c = cmul (0x4A4E56, bx == 1 ? 1.5f : bx == 3 ? 0.6f : 1.0f, PX_OPQ);
			if (hb)
				c = cmul (0x50545C, (y == 14 || y == 44) ? 1.4f : (y == 17 || y == 47) ? 0.6f : 1.0f, PX_OPQ);
			if (y >= 60 && bx < 4)					/* les pointes */
				c = cmul (0x6A6E76, 1.2f, PX_OPQ);
			t[y * TS + x] = c;
		}
}

/* des dalles de 32, fendues */
static void gen_floor (uint32_t *t, int th, int plate)
{
	const struct theme *T = &themes[th];
	int seed = 100 + th * 13;
	for (int y = 0; y < TS; y++)
		for (int x = 0; x < TS; x++)
		{
			int id = (x / 32) + (y / 32) * 2, lx = x % 32, ly = y % 32;
			float n = tfbm ((float) x, (float) y, seed);
			float k = (0.7f + 0.5f * n) * (0.85f + 0.3f * rnd01 (id, 1, seed));
			uint32_t base = rnd01 (id, 2, seed) < 0.4f ? T->floor2 : T->floor;
			if (lx < 1 || ly < 1) { t[y * TS + x] = cmul (T->mortar, 0.9f, PX_OPQ); continue; }
			if (lx < 3 || ly < 3) k *= 1.12f;
			if (lx > 29 || ly > 29) k *= 0.78f;
			float cr = fabsf (vnoise ((float) x / 5, (float) y / 5, 64 / 5 + 1, seed + 3) - 0.5f);
			if (cr < 0.018f) k *= 0.55f;
			uint32_t c = cmul (base, k, PX_OPQ);
			if (th == 2 && tfbm ((float) x, (float) y, seed + 50) > 0.62f) c = cmix (c, 0xFF3E5A28, 0.55f);
			t[y * TS + x] = c;
		}
	if (plate)							/* la dalle a pression : un carre releve */
		for (int y = 14; y < 50; y++)
			for (int x = 14; x < 50; x++)
			{
				float e = (x < 17 || y < 17) ? 1.3f : (x > 46 || y > 46) ? 0.6f : 0.95f;
				t[y * TS + x] = cmul (0x6A6660, e * (0.85f + 0.25f * tfbm ((float) x, (float) y, 7)), PX_OPQ);
			}
}

static void gen_ceil (uint32_t *t, int th)
{
	const struct theme *T = &themes[th];
	for (int y = 0; y < TS; y++)
		for (int x = 0; x < TS; x++)
		{
			float n = tfbm ((float) x, (float) y, 200 + th);
			float r = vnoise ((float) x / 4, (float) y / 4, 16, 211 + th);
			float k = 0.55f + 0.7f * n * (0.7f + 0.3f * r);
			if (y < 4 || y > 59) k *= 0.6f;			/* les poutres de pierre */
			t[y * TS + x] = cmul (T->ceil, k, PX_OPQ);
		}
}

/* l'escalier vu d'en haut : des marches qui s'enfoncent dans le noir */
static void gen_stairs (uint32_t *t, int th)
{
	const struct theme *T = &themes[th];
	for (int y = 0; y < TS; y++)
		for (int x = 0; x < TS; x++)
		{
			int step = y / 9, ly = y % 9;
			float depth = (float) (7 - step) / 7.0f;		/* le haut de l'image : le fond */
			float k = (0.25f + 0.85f * depth * depth) * (0.8f + 0.35f * tfbm ((float) x, (float) y, 300));
			if (ly < 2) k *= 1.35f;					/* le nez de la marche */
			if (ly > 6) k *= 0.5f;
			if (x < 4 || x > 59) k = 0.3f + 0.3f * tfbm ((float) x, (float) y, 301);
			t[y * TS + x] = cmul (T->floor, k, PX_OPQ);
		}
}

/* ---- les decors des murs -------------------------------------------------------------------------------------- */
static void put (uint32_t *t, int x, int y, uint32_t c) { if (x >= 0 && y >= 0 && x < TS && y < TS) t[y * TS + x] = c; }
static void box (uint32_t *t, int x0, int y0, int x1, int y1, uint32_t c, int bevel)
{
	for (int y = y0; y <= y1; y++)
		for (int x = x0; x <= x1; x++)
		{
			float k = 1;
			if (bevel && (x == x0 || y == y0)) k = 1.35f;
			if (bevel && (x == x1 || y == y1)) k = 0.6f;
			put (t, x, y, cmul (c, k, c & 0xFF000000));
		}
}

static void gen_decos (void)
{
	memset (g_deco, 0, sizeof g_deco);
	/* la torche : un support de fer, un manche */
	uint32_t *t = g_deco[DC_TORCH];
	box (t, 29, 22, 34, 40, PX_OPQ | 0x6A4A2A, 1);
	box (t, 26, 38, 37, 41, PX_OPQ | 0x4A4E56, 1);
	box (t, 30, 41, 33, 50, PX_OPQ | 0x4A4E56, 1);
	box (t, 24, 50, 39, 53, PX_OPQ | 0x3A3E46, 1);
	box (t, 28, 20, 35, 23, PX_OPQ | 0x2A2018, 0);
	/* sa flamme, quatre images */
	for (int f = 0; f < NFLAME; f++)
		for (int y = 0; y < 24; y++)
			for (int x = 18; x < 46; x++)
			{
				float fy = (float) (y - 4) / 18.0f;		/* 0 en haut, 1 en bas */
				float wob = sinf ((float) y * 0.5f + (float) f * 1.7f) * 1.6f * (1 - fy);
				float half = 7.0f * sqrtf (fy > 0 ? fy : 0) * (1.1f - 0.3f * fy);
				float dx = fabsf ((float) x - 31.5f - wob);
				if (fy < 0 || dx > half) continue;
				float core = 1 - dx / (half + 0.01f);
				float heat = core * (0.4f + 0.6f * fy) + 0.15f * rnd01 (x, y, f + 70);
				uint32_t c = heat > 0.72f ? 0xFFF4C0 : heat > 0.5f ? 0xFFC040 : heat > 0.3f ? 0xF07818 : 0xB03410;
				g_flame[f][(y) * TS + x] = PX_LIT | c;
			}
	/* le levier, haut et bas */
	for (int s = 0; s < 2; s++)
	{
		t = g_deco[s ? DC_LEVER_DN : DC_LEVER_UP];
		box (t, 24, 26, 39, 45, PX_OPQ | 0x5A5E66, 1);
		box (t, 28, 30, 35, 41, PX_OPQ | 0x2A2C30, 0);
		for (int i = 0; i < 18; i++)
		{
			int y = s ? 36 + i : 36 - i, x = 31 + (s ? i / 6 : -i / 6);
			box (t, x, y, x + 2, y, PX_OPQ | 0x8A6A40, 0);
			put (t, x, y, PX_OPQ | 0xB08A58);
		}
		int ky = s ? 54 : 17, kx = s ? 34 : 28;
		for (int y = -4; y <= 4; y++)
			for (int x = -4; x <= 4; x++)
				if (x * x + y * y <= 16)
					put (t, kx + x, ky + y, cmul (0xC02820, 1.25f - 0.08f * (float) (x + y + 4), PX_OPQ));
	}
	/* la fontaine : un masque de pierre, son filet d'eau, la vasque */
	t = g_deco[DC_FOUNT];
	for (int y = 8; y < 34; y++)
		for (int x = 18; x < 46; x++)
		{
			float dx = ((float) x - 31.5f) / 13.0f, dy = ((float) y - 20.0f) / 12.5f;
			if (dx * dx + dy * dy > 1) continue;
			float nz = sqrtf (1 - dx * dx - dy * dy);
			float l = 0.45f + 0.65f * (-0.5f * dx - 0.6f * dy + 0.6f * nz);
			uint32_t c = cmul (0x9A9488, l, PX_OPQ);
			if ((x - 26) * (x - 26) + (y - 17) * (y - 17) < 6 || (x - 37) * (x - 37) + (y - 17) * (y - 17) < 6) c = PX_OPQ | 0x141210;
			if ((x - 31.5f) * (x - 31.5f) / 16 + (y - 27) * (y - 27) / 4.0f < 1) c = PX_OPQ | 0x0E0C0A;
			put (t, x, y, c);
		}
	for (int y = 27; y < 52; y++)
		for (int x = 30; x < 34; x++)
			put (t, x, y, PX_OPQ | (((x + y) & 3) == 0 ? 0xC8E8FF : 0x5A9ADA));
	for (int y = 48; y < 60; y++)
		for (int x = 12; x < 52; x++)
		{
			float dx = ((float) x - 31.5f) / 20.0f, dy = (float) (y - 48) / 12.0f;
			if (dx * dx + dy * dy > 1) continue;
			uint32_t c = cmul (0x8A8478, y == 48 ? 1.4f : 0.6f + 0.5f * (1 - dy), PX_OPQ);
			if (y < 51 && dx * dx < 0.8f) c = PX_OPQ | 0x4A8AC8;
			put (t, x, y, c);
		}
	/* des runes gravees, qui luisent */
	t = g_deco[DC_RUNE];
	for (int r = 0; r < 4; r++)
	{
		int ox = 10 + r * 12, oy = 22;
		for (int s = 0; s < 4; s++)
		{
			int x0 = ox + (int) (rnd01 (r, s, 1) * 8), y0 = oy + (int) (rnd01 (r, s, 2) * 16);
			int x1 = ox + (int) (rnd01 (r, s, 3) * 8), y1 = oy + (int) (rnd01 (r, s, 4) * 16);
			for (int i = 0; i <= 12; i++)
				put (t, x0 + (x1 - x0) * i / 12, y0 + (y1 - y0) * i / 12, PX_LIT | 0x60C8E0);
		}
	}
	/* une fissure : le mur secret */
	t = g_deco[DC_CRACK];
	{
		float x = 30, y = 6;
		for (int i = 0; i < 60; i++)
		{
			put (t, (int) x, (int) y, PX_OPQ | 0x16120E);
			put (t, (int) x + 1, (int) y, PX_OPQ | 0x2A241E);
			x += (rnd01 (i, 0, 44) - 0.5f) * 2.2f;
			y += 0.9f;
		}
	}
}

static void gen_textures (void)
{
	for (int th = 0; th < 4; th++)
	{
		gen_wall (g_tex[TX_WALL + th * 2], th, 0);
		gen_wall (g_tex[TX_WALL + th * 2 + 1], th, 1);
		gen_floor (g_tex[TX_FLOOR + th], th, 0);
		gen_ceil (g_tex[TX_CEIL + th], th);
	}
	gen_door (g_tex[TX_DOOR], 0);
	gen_door (g_tex[TX_DOOR1], 0x8A9098);
	gen_door (g_tex[TX_DOOR2], 0xE8B830);
	gen_door (g_tex[TX_DOOR3], 0xC8302A);
	gen_gate (g_tex[TX_GATE]);
	gen_stairs (g_tex[TX_STAIRS], 0);
	gen_floor (g_tex[TX_PLATE], 0, 1);
	gen_decos ();
}

/* ---- le peintre des sprites : des volumes eclaires (ellipses, capsules), puis un liseré --------------------- */
static gf_sprite_t *sp_cur;
static int sp_w, sp_h;
static uint32_t *sp_px;

static gf_sprite_t *sp_begin (int w, int h)
{
	sp_cur = ga_new ((unsigned long) w, (unsigned long) h);
	sp_w = w;
	sp_h = h;
	sp_px = sp_cur + 2;
	return sp_cur;
}

/* la lumiere vient d'en haut a gauche, devant */
static uint32_t sp_light (uint32_t col, float nx, float ny, float nz, float gloss)
{
	float l = -0.45f * nx - 0.6f * ny + 0.66f * nz;
	if (l < 0) l = 0;
	float k = 0.34f + 0.82f * l;
	float hz = -0.45f * nx - 0.6f * ny + 1.66f * nz, hn = sqrtf (0.2025f + 0.36f + 1.66f * 1.66f);
	float sp = hz / hn;
	sp = sp > 0 ? sp : 0;
	sp = sp * sp; sp = sp * sp; sp = sp * sp; sp = sp * sp;	/* (puissance 16) */
	sp *= gloss * 200;
	return rgbf (((col >> 16) & 255) * k + sp, ((col >> 8) & 255) * k + sp, (col & 255) * k + sp);
}

static void sp_ellipse (float cx, float cy, float rx, float ry, uint32_t col, float gloss)
{
	for (int y = (int) (cy - ry) - 1; y <= (int) (cy + ry) + 1; y++)
		for (int x = (int) (cx - rx) - 1; x <= (int) (cx + rx) + 1; x++)
		{
			if (x < 0 || y < 0 || x >= sp_w || y >= sp_h) continue;
			float nx = ((float) x + 0.5f - cx) / rx, ny = ((float) y + 0.5f - cy) / ry, d = nx * nx + ny * ny;
			if (d > 1) continue;
			sp_px[y * sp_w + x] = sp_light (col, nx, ny, sqrtf (1 - d), gloss);
		}
}

/* un segment epais, arrondi */
static void sp_capsule (float x0, float y0, float x1, float y1, float r, uint32_t col, float gloss)
{
	float minx = fminf (x0, x1) - r - 1, maxx = fmaxf (x0, x1) + r + 1, miny = fminf (y0, y1) - r - 1, maxy = fmaxf (y0, y1) + r + 1;
	float vx = x1 - x0, vy = y1 - y0, vv = vx * vx + vy * vy;
	for (int y = (int) miny; y <= (int) maxy; y++)
		for (int x = (int) minx; x <= (int) maxx; x++)
		{
			if (x < 0 || y < 0 || x >= sp_w || y >= sp_h) continue;
			float px = (float) x + 0.5f, py = (float) y + 0.5f;
			float t = vv > 0 ? ((px - x0) * vx + (py - y0) * vy) / vv : 0;
			t = t < 0 ? 0 : t > 1 ? 1 : t;
			float dx = (px - (x0 + vx * t)) / r, dy = (py - (y0 + vy * t)) / r, d = dx * dx + dy * dy;
			if (d > 1) continue;
			sp_px[y * sp_w + x] = sp_light (col, dx, dy, sqrtf (1 - d), gloss);
		}
}

/* un disque uni (lit : lumineux) */
static void sp_disc (float cx, float cy, float r, uint32_t col, int lit)
{
	for (int y = (int) (cy - r) - 1; y <= (int) (cy + r) + 1; y++)
		for (int x = (int) (cx - r) - 1; x <= (int) (cx + r) + 1; x++)
		{
			if (x < 0 || y < 0 || x >= sp_w || y >= sp_h) continue;
			float dx = (float) x + 0.5f - cx, dy = (float) y + 0.5f - cy;
			if (dx * dx + dy * dy <= r * r)
				sp_px[y * sp_w + x] = (lit ? PX_LIT : PX_OPQ) | (col & 0xFFFFFF);
		}
}

static void sp_hole (float cx, float cy, float r)
{
	for (int y = (int) (cy - r) - 1; y <= (int) (cy + r) + 1; y++)
		for (int x = (int) (cx - r) - 1; x <= (int) (cx + r) + 1; x++)
			if (x >= 0 && y >= 0 && x < sp_w && y < sp_h && ((float) x + 0.5f - cx) * ((float) x + 0.5f - cx) + ((float) y + 0.5f - cy) * ((float) y + 0.5f - cy) <= r * r)
				sp_px[y * sp_w + x] = 0;
}

/* un triangle uni */
static void sp_tri (float ax, float ay, float bx, float by, float cx, float cy, uint32_t col)
{
	for (int y = 0; y < sp_h; y++)
		for (int x = 0; x < sp_w; x++)
		{
			float px = (float) x + 0.5f, py = (float) y + 0.5f;
			float d1 = (px - bx) * (ay - by) - (ax - bx) * (py - by);
			float d2 = (px - cx) * (by - cy) - (bx - cx) * (py - cy);
			float d3 = (px - ax) * (cy - ay) - (cx - ax) * (py - ay);
			int neg = d1 < 0 || d2 < 0 || d3 < 0, pos = d1 > 0 || d2 > 0 || d3 > 0;
			if (!(neg && pos))
				sp_px[y * sp_w + x] = (col & 0xFF000000 ? col : PX_OPQ | col);
		}
}

/* un liseré sombre autour de ce qui est peint : la forme se lit de loin */
static void sp_outline (uint32_t col)
{
	static uint32_t tmp[128 * 128];
	memcpy (tmp, sp_px, (size_t) (sp_w * sp_h) * 4);
	for (int y = 0; y < sp_h; y++)
		for (int x = 0; x < sp_w; x++)
		{
			if (tmp[y * sp_w + x]) continue;
			int n = (x > 0 && tmp[y * sp_w + x - 1]) || (x < sp_w - 1 && tmp[y * sp_w + x + 1])
				|| (y > 0 && tmp[(y - 1) * sp_w + x]) || (y < sp_h - 1 && tmp[(y + 1) * sp_w + x]);
			if (n) sp_px[y * sp_w + x] = PX_OPQ | col;
		}
}

/* un voile : un point sur deux s'efface (le spectre) a partir de la ligne y0 */
static void sp_dither (int y0, int y1)
{
	for (int y = y0; y < sp_h; y++)
		for (int x = 0; x < sp_w; x++)
			if (((x + y) & 1) || (y > y1 && ((x ^ y) & 2)))
				sp_px[y * sp_w + x] = 0;
}

/* ---- les monstres : 64 x 64, les pieds en bas ---------------------------------------------------------------- */
enum { MO_SLIME, MO_RAT, MO_SKEL, MO_SPIDER, MO_SPECTRE, MO_GOLEM, MO_BOSS, MO_N };
static gf_sprite_t *g_mspr[MO_N][2];

static void gen_slime (int f)
{
	float ry = f ? 22 : 17, rx = f ? 20 : 25, cy = 63 - ry;
	sp_ellipse (32, cy, rx, ry, 0x3FAF4A, 1.2f);
	sp_ellipse (25, cy - ry * 0.2f, 4, 3, 0x7FE08A, 0.5f);
	sp_ellipse (40, cy + ry * 0.35f, 3, 2.5f, 0x7FE08A, 0.5f);
	float ey = cy - ry * 0.25f;
	sp_disc (25, ey, 4, 0xF0FFF0, 0);
	sp_disc (39, ey, 4, 0xF0FFF0, 0);
	sp_disc (26, ey + 1, 2, 0x101810, 0);
	sp_disc (38, ey + 1, 2, 0x101810, 0);
	if (f) sp_ellipse (32, cy + ry * 0.35f, 7, 5, 0x0C2A10, 0);
	sp_outline (0x0E2410);
}

static void gen_rat (int f)
{
	sp_capsule (46, 60, 58, 44, 1.6f, 0xC08888, 0.2f);
	sp_capsule (58, 44, 60, 34, 1.4f, 0xC08888, 0.2f);
	sp_ellipse (32, 50, 18, 13, 0x7A5A3E, 0.3f);
	float hy = f ? 40 : 36;
	sp_ellipse (21, hy - 10, 6, 6, 0x9A6E5A, 0.2f);
	sp_ellipse (43, hy - 10, 6, 6, 0x9A6E5A, 0.2f);
	sp_ellipse (21, hy - 10, 3, 3.5f, 0xD89A9A, 0.2f);
	sp_ellipse (43, hy - 10, 3, 3.5f, 0xD89A9A, 0.2f);
	sp_ellipse (32, hy, 12, 10, 0x86664A, 0.3f);
	sp_ellipse (32, hy + 6, 6, 5, 0xA88468, 0.3f);
	sp_disc (32, hy + 3, 2.2f, 0xE08A9A, 0);
	sp_disc (27, hy - 3, 2.1f, 0xFF3020, 1);
	sp_disc (37, hy - 3, 2.1f, 0xFF3020, 1);
	if (f)
	{
		sp_ellipse (32, hy + 10, 4, 3, 0x200808, 0);
		sp_disc (30.5f, hy + 8, 1, 0xFFFFF0, 0);
		sp_disc (33.5f, hy + 8, 1, 0xFFFFF0, 0);
	}
	sp_ellipse (24, 61, 4, 2.5f, 0xC09090, 0.2f);
	sp_ellipse (40, 61, 4, 2.5f, 0xC09090, 0.2f);
	sp_outline (0x1E140C);
}

static void gen_skel (int f)
{
	uint32_t bone = 0xE6DCC4;
	sp_capsule (28, 46, 26, 62, 2, bone, 0.4f);
	sp_capsule (36, 46, 38, 62, 2, bone, 0.4f);
	sp_ellipse (32, 46, 8, 3.2f, bone, 0.4f);
	sp_capsule (32, 26, 32, 45, 1.6f, bone, 0.4f);
	for (int i = 0; i < 4; i++)
		sp_capsule (24 + i, 27 + i * 4.0f, 40 - i, 27 + i * 4.0f, 1.3f, bone, 0.4f);
	sp_capsule (20, 24, 44, 24, 2.2f, bone, 0.4f);
	sp_capsule (20, 24, 16, 35, 1.7f, bone, 0.4f);
	sp_capsule (16, 35, 19, 45, 1.5f, bone, 0.4f);
	if (!f)
	{
		sp_capsule (44, 24, 48, 35, 1.7f, bone, 0.4f);
		sp_capsule (48, 35, 47, 44, 1.5f, bone, 0.4f);
		sp_capsule (47, 44, 55, 18, 1.6f, 0xB8C0CC, 1.2f);
		sp_capsule (43, 41, 51, 46, 1.4f, 0x8A6A30, 0.4f);
	}
	else
	{
		sp_capsule (44, 24, 51, 15, 1.7f, bone, 0.4f);
		sp_capsule (51, 15, 50, 6, 1.5f, bone, 0.4f);
		sp_capsule (50, 6, 26, 2, 1.6f, 0xB8C0CC, 1.2f);
		sp_capsule (47, 2, 53, 9, 1.4f, 0x8A6A30, 0.4f);
	}
	sp_ellipse (32, 13, 8, 9, bone, 0.5f);
	sp_ellipse (32, 21, 5, 3, bone, 0.4f);
	sp_ellipse (28.5f, 12, 2.6f, 3, 0x1A1410, 0);
	sp_ellipse (35.5f, 12, 2.6f, 3, 0x1A1410, 0);
	sp_disc (28.5f, 12.5f, 1.2f, 0xFF4030, 1);
	sp_disc (35.5f, 12.5f, 1.2f, 0xFF4030, 1);
	sp_disc (32, 17, 1, 0x2A2018, 0);
	if (f) sp_ellipse (32, 22, 3, 1.6f, 0x1A1410, 0);
	sp_outline (0x2A2418);
}

static void gen_spider (int f)
{
	uint32_t leg = 0x2E2636;
	for (int s = -1; s <= 1; s += 2)
		for (int i = 0; i < 4; i++)
		{
			float bx = 32 + s * 6, by = 44 + i * 2;
			float kx = 32 + s * (14 + i * 5), ky = 28 + i * 3;
			float fx = 32 + s * (18 + i * 6), fy = 62;
			if (f && i == 0) { kx = 32 + s * 12; ky = 18; fx = 32 + s * 8; fy = 8; }
			sp_capsule (bx, by, kx, ky, 2, leg, 0.6f);
			sp_capsule (kx, ky, fx, fy, 1.6f, leg, 0.6f);
		}
	sp_ellipse (32, 34, 15, 13, 0x3B2A4A, 0.9f);
	sp_ellipse (32, 30, 4, 6, 0x9A2020, 0.4f);
	sp_ellipse (32, 48, 9, 7.5f, 0x2E2438, 0.8f);
	sp_disc (28.5f, 47, 2.1f, 0xFF2A20, 1);
	sp_disc (35.5f, 47, 2.1f, 0xFF2A20, 1);
	sp_disc (30.5f, 44, 1.3f, 0xFF6A40, 1);
	sp_disc (33.5f, 44, 1.3f, 0xFF6A40, 1);
	sp_capsule (29, 53, 30, f ? 60 : 57, 1.2f, 0xD8D0C0, 0.6f);
	sp_capsule (35, 53, 34, f ? 60 : 57, 1.2f, 0xD8D0C0, 0.6f);
	sp_outline (0x0C080E);
}

static void gen_spectre (int f)
{
	uint32_t robe = 0x9AB6D0;
	sp_ellipse (32, 34, 14, 15, robe, 0.3f);
	sp_ellipse (32, 50, 11, 13, robe, 0.3f);
	for (int i = 0; i < 5; i++)
		sp_ellipse (22 + i * 5.0f, 60, 3, 4, robe, 0.2f);
	if (!f)
	{
		sp_capsule (21, 30, 14, 42, 3, robe, 0.3f);
		sp_capsule (43, 30, 50, 42, 3, robe, 0.3f);
	}
	else
	{
		sp_capsule (21, 30, 8, 22, 3, robe, 0.3f);
		sp_capsule (43, 30, 56, 22, 3, robe, 0.3f);
		for (int i = 0; i < 3; i++)
		{
			sp_capsule (8, 22, 3 + i * 2.0f, 16, 0.8f, 0xD8E8F8, 0.3f);
			sp_capsule (56, 22, 61 - i * 2.0f, 16, 0.8f, 0xD8E8F8, 0.3f);
		}
	}
	sp_ellipse (32, 18, 11, 12, 0x7C98B4, 0.3f);
	sp_ellipse (32, 20, 7, 8, 0x0E141C, 0);
	sp_disc (29, 19, 1.8f, 0x80F8FF, 1);
	sp_disc (35, 19, 1.8f, 0x80F8FF, 1);
	sp_dither (44, 54);
}

static void gen_golem (int f)
{
	uint32_t st = 0x8A7E6E;
	sp_ellipse (24, 56, 8, 8, st, 0.3f);
	sp_ellipse (40, 56, 8, 8, st, 0.3f);
	sp_ellipse (32, 36, 17, 15, st, 0.35f);
	sp_ellipse (14, 26, 9, 9, 0x7A6E60, 0.3f);
	sp_ellipse (50, 26, 9, 9, 0x7A6E60, 0.3f);
	sp_ellipse (11, 40, 6, 9, st, 0.3f);
	sp_ellipse (11, 52, 7, 6, 0x6E6254, 0.3f);
	if (!f)
	{
		sp_ellipse (53, 40, 6, 9, st, 0.3f);
		sp_ellipse (53, 52, 7, 6, 0x6E6254, 0.3f);
	}
	else
	{
		sp_ellipse (55, 15, 6, 9, st, 0.3f);
		sp_ellipse (55, 5, 7, 5.5f, 0x6E6254, 0.3f);
	}
	sp_ellipse (32, 16, 8, 6.5f, 0x7A6E60, 0.3f);
	sp_disc (29, 16, 1.6f, 0xFFA030, 1);
	sp_disc (35, 16, 1.6f, 0xFFA030, 1);
	sp_disc (32, 35, 3.2f, 0xFF8020, 1);
	for (int i = 0; i < 9; i++)
	{
		sp_disc (26 + i * 0.7f, 28 + i * 1.6f, 0.7f, 0xE06010, 1);
		sp_disc (39 - i * 0.6f, 40 + i * 1.1f, 0.7f, 0xE06010, 1);
	}
	sp_outline (0x241E18);
}

static void gen_boss (int f)
{
	uint32_t skin = 0x8A2420, horn = 0xD8C8A0;
	sp_capsule (26, 46, 22, 62, 4, 0x5A1814, 0.4f);
	sp_capsule (38, 46, 42, 62, 4, 0x5A1814, 0.4f);
	sp_ellipse (32, 38, 15, 14, skin, 0.5f);
	sp_ellipse (32, 30, 9, 6, 0xA83A2A, 0.5f);
	if (!f)
	{
		sp_capsule (18, 28, 10, 44, 3.5f, skin, 0.4f);
		sp_capsule (46, 28, 54, 44, 3.5f, skin, 0.4f);
		sp_capsule (10, 44, 8, 50, 1.4f, horn, 0.6f);
		sp_capsule (54, 44, 56, 50, 1.4f, horn, 0.6f);
	}
	else
	{
		sp_capsule (18, 28, 10, 12, 3.5f, skin, 0.4f);
		sp_capsule (46, 28, 54, 12, 3.5f, skin, 0.4f);
		for (int y = 0; y < 14; y++)
			for (int x = 0; x < 14; x++)
			{
				float d = sqrtf ((float) ((x - 7) * (x - 7) + (y - 7) * (y - 7)));
				if (d < 6.5f) sp_px[(y + 2) * sp_w + x + 25] = PX_LIT | (d < 3 ? 0xFFF0A0 : d < 5 ? 0xFFA020 : 0xE04010);
			}
	}
	sp_ellipse (32, 16, 9, 10, skin, 0.5f);
	sp_capsule (25, 10, 18, 2, 2, horn, 0.8f);
	sp_capsule (39, 10, 46, 2, 2, horn, 0.8f);
	sp_disc (28.5f, 15, 1.8f, 0xFFE040, 1);
	sp_disc (35.5f, 15, 1.8f, 0xFFE040, 1);
	sp_ellipse (32, 21, 4, 1.8f, 0x200404, 0);
	sp_disc (32, 21, 1.2f, 0xFF8020, 1);
	sp_outline (0x180606);
}

/* ---- les objets : 32 x 32 ------------------------------------------------------------------------------------- */
enum { IT_HEAL, IT_MANA, IT_KEY1, IT_KEY2, IT_KEY3, IT_GEM, IT_NOTE, IT_WEAPON, IT_N };
static gf_sprite_t *g_ispr[IT_N];
static gf_sprite_t *g_wspr[WP_N];
static const uint32_t key_col[3] = { 0x8A9098, 0xE8B830, 0xC8302A };

static void gen_potion (uint32_t c)
{
	sp_ellipse (16, 21, 9, 9, c, 1.4f);
	sp_capsule (16, 8, 16, 13, 3, cmul (c, 1.3f, 0) & 0xFFFFFF, 1);
	sp_ellipse (16, 6.5f, 3.2f, 2.4f, 0x8A6A40, 0.3f);
	sp_ellipse (12, 18, 2, 3, 0xFFFFFF, 0);
	sp_outline (0x100808);
}

static void gen_key (uint32_t c)
{
	sp_ellipse (9, 16, 6.5f, 6.5f, c, 1.2f);
	sp_hole (9, 16, 3);
	sp_capsule (14, 16, 28, 16, 1.7f, c, 1.2f);
	sp_capsule (23, 17, 23, 22, 1.4f, c, 1);
	sp_capsule (27, 17, 27, 21, 1.4f, c, 1);
	sp_outline (0x100C08);
}

static void gen_items (void)
{
	g_ispr[IT_HEAL] = sp_begin (32, 32); gen_potion (0xD02838);
	g_ispr[IT_MANA] = sp_begin (32, 32); gen_potion (0x3458D8);
	for (int k = 0; k < 3; k++) { g_ispr[IT_KEY1 + k] = sp_begin (32, 32); gen_key (key_col[k]); }
	g_ispr[IT_GEM] = sp_begin (32, 32);
	sp_tri (16, 4, 4, 14, 28, 14, 0x90F0F8);
	sp_tri (4, 14, 16, 28, 16, 14, 0x30A8C0);
	sp_tri (28, 14, 16, 28, 16, 14, 0x1A7890);
	sp_tri (10, 9, 16, 14, 22, 9, 0xD8FFFF);
	sp_disc (12, 10, 1.2f, 0xFFFFFF, 1);
	sp_outline (0x081820);
	g_ispr[IT_NOTE] = sp_begin (32, 32);
	sp_capsule (6, 17, 26, 17, 6, 0xE8D8A8, 0.3f);
	sp_ellipse (5, 17, 3, 7, 0xC8B488, 0.3f);
	sp_ellipse (27, 17, 3, 7, 0xC8B488, 0.3f);
	for (int i = 0; i < 3; i++) sp_capsule (10, 14 + i * 3.0f, 21, 14 + i * 3.0f, 0.5f, 0x6A5A40, 0);
	sp_disc (16, 23, 2.6f, 0xB02020, 0);
	sp_outline (0x2A2010);
	/* les armes : epee, baton, dagues, sceptre */
	g_wspr[WP_SWORD] = sp_begin (32, 32);
	sp_capsule (9, 23, 26, 4, 1.9f, 0xC8D0DC, 1.5f);
	sp_capsule (5, 19, 13, 27, 1.6f, 0xD8A830, 1);
	sp_capsule (8, 24, 4, 28, 1.5f, 0x6A4424, 0.3f);
	sp_disc (3.5f, 28.5f, 2, 0xD8A830, 0);
	sp_outline (0x101010);
	g_wspr[WP_STAFF] = sp_begin (32, 32);
	sp_capsule (6, 28, 22, 8, 1.6f, 0x8A5A2A, 0.4f);
	sp_disc (24, 6, 4.2f, 0xFFB030, 1);
	sp_disc (24, 6, 2.2f, 0xFFF0B0, 1);
	sp_outline (0x140C04);
	g_wspr[WP_DAGGERS] = sp_begin (32, 32);
	sp_capsule (6, 24, 18, 8, 1.4f, 0xD8E0F0, 1.6f);
	sp_capsule (26, 24, 14, 8, 1.4f, 0xD8E0F0, 1.6f);
	sp_capsule (4, 26, 8, 22, 1.4f, 0x3A3A48, 0.4f);
	sp_capsule (28, 26, 24, 22, 1.4f, 0x3A3A48, 0.4f);
	sp_outline (0x101018);
	g_wspr[WP_SCEPTER] = sp_begin (32, 32);
	sp_capsule (8, 28, 20, 10, 1.6f, 0xE8D8A0, 1.2f);
	sp_ellipse (22, 7, 5, 5, 0xF8E080, 1.4f);
	sp_disc (22, 7, 2, 0xFFFFE0, 1);
	sp_outline (0x201808);
	g_wspr[WP_DAWN] = sp_begin (32, 32);
	sp_capsule (8, 24, 27, 3, 2.2f, 0xF0F4FF, 1.8f);
	for (int i = 0; i < 6; i++) sp_disc (12 + i * 3.0f, 20 - i * 3.4f, 0.8f, 0xFFE8A0, 1);
	sp_capsule (4, 19, 13, 28, 1.7f, 0xE8C040, 1.2f);
	sp_capsule (7, 25, 3, 29, 1.5f, 0x3A2A50, 0.3f);
	sp_outline (0x101018);
	g_ispr[IT_WEAPON] = g_wspr[WP_SWORD];
}

/* les projectiles : une boule de feu, un trait de givre */
static gf_sprite_t *g_pspr[3];		/* la boule de feu, le trait de givre, le couteau */
static void gen_projectiles (void)
{
	for (int k = 0; k < 2; k++)
	{
		g_pspr[k] = sp_begin (32, 32);
		for (int y = 0; y < 32; y++)
			for (int x = 0; x < 32; x++)
			{
				float dx = (float) x - 15.5f, dy = (float) y - 15.5f, d = sqrtf (dx * dx + dy * dy) / 15.0f;
				d += (rnd01 (x, y, 90 + k) - 0.5f) * 0.18f;
				if (d > 1) continue;
				uint32_t c = k == 0 ? (d < 0.3f ? 0xFFF8D0 : d < 0.55f ? 0xFFC040 : d < 0.8f ? 0xF06010 : 0xA02008)
						    : (d < 0.3f ? 0xF0FFFF : d < 0.55f ? 0x90E8FF : d < 0.8f ? 0x3890E0 : 0x1840A0);
				sp_px[y * 32 + x] = PX_LIT | c;
			}
	}
}

/* ---- le groupe : portraits (40 x 40) et embleme de chaque metier (26 x 26) ---------------------------------- */
static gf_sprite_t *g_face[4], *g_emb[4], *g_face_dead;

static void gen_face (int who)
{
	static const uint32_t skin[4] = { 0xE8B090, 0xC8946E, 0xF0C8B0, 0xD8A888 };
	static const uint32_t hair[4] = { 0xB83A18, 0x2A2A22, 0xF0F0F0, 0x9A9AA0 };
	static const uint32_t cloth[4] = { 0x8A8E98, 0x2E5A3A, 0xE8E4D8, 0x5A3488 };
	sp_ellipse (20, 40, 17, 9, cloth[who], 0.5f);
	if (who == 0)
	{
		sp_capsule (8, 14, 6, 34, 3, hair[0], 0.4f);
		sp_capsule (32, 14, 34, 34, 3, hair[0], 0.4f);
	}
	if (who == 1) sp_ellipse (20, 18, 15, 16, cloth[1], 0.4f);
	if (who == 2) sp_ellipse (20, 18, 15, 16, hair[2], 0.3f);
	sp_ellipse (20, 19, 10, 12, skin[who], 0.4f);
	if (who == 0) sp_ellipse (20, 9, 11, 5, hair[0], 0.4f);
	if (who == 1) sp_ellipse (20, 8, 11, 4, cloth[1], 0.3f);
	if (who == 2) sp_ellipse (20, 8, 11, 4, hair[2], 0.3f);
	if (who == 3)
	{
		sp_ellipse (20, 29, 8, 7, hair[3], 0.3f);
		sp_tri (8, 10, 32, 10, 22, -6, cloth[3]);
		sp_ellipse (20, 10, 14, 3, cmul (cloth[3], 0.8f, 0) & 0xFFFFFF, 0.3f);
	}
	sp_disc (16, 19, 1.5f, 0x1A1410, 0);
	sp_disc (24, 19, 1.5f, 0x1A1410, 0);
	sp_capsule (17, 26, 23, 26, 0.6f, cmul (skin[who], 0.6f, 0) & 0xFFFFFF, 0);
	sp_outline (0x101010);
}

static void gen_knife (void)
{
	g_pspr[2] = sp_begin (32, 32);
	sp_capsule (6, 16, 22, 16, 1.6f, 0xD8E0F0, 1.8f);
	sp_tri (22, 13, 22, 19, 29, 16, 0xE8F0FF);
	sp_capsule (3, 16, 7, 16, 2, 0x3A3A48, 0.3f);
	sp_outline (0x101018);
}

static void gen_party_art (void)
{
	for (int i = 0; i < 4; i++) { g_face[i] = sp_begin (40, 40); gen_face (i); }
	g_face_dead = sp_begin (40, 40);
	sp_ellipse (20, 18, 10, 12, 0xC8C0B0, 0.4f);
	sp_ellipse (16, 17, 2.6f, 3, 0x1A1410, 0);
	sp_ellipse (24, 17, 2.6f, 3, 0x1A1410, 0);
	sp_ellipse (20, 27, 5, 3, 0xC8C0B0, 0.3f);
	sp_outline (0x101010);
	/* les emblemes : epee, dagues, soleil, flamme */
	g_emb[0] = sp_begin (26, 26);
	sp_capsule (6, 20, 21, 5, 1.8f, 0xD8E0E8, 1.4f);
	sp_capsule (4, 16, 10, 22, 1.4f, 0xD8A830, 1);
	g_emb[1] = sp_begin (26, 26);
	sp_capsule (5, 20, 15, 6, 1.4f, 0xD8E0E8, 1.4f);
	sp_capsule (21, 20, 11, 6, 1.4f, 0xD8E0E8, 1.4f);
	g_emb[2] = sp_begin (26, 26);
	for (int i = 0; i < 8; i++)
	{
		float a = (float) i * 0.785398f;
		sp_capsule (13, 13, 13 + cosf (a) * 11, 13 + sinf (a) * 11, 1.1f, 0xFFE070, 0.4f);
	}
	sp_disc (13, 13, 5.5f, 0xFFF0B0, 1);
	g_emb[3] = sp_begin (26, 26);
	for (int y = 0; y < 26; y++)
		for (int x = 0; x < 26; x++)
		{
			float fy = (float) (y - 2) / 22.0f, half = 9 * sqrtf (fy > 0 ? fy : 0) * (1.1f - 0.4f * fy);
			float dx = fabsf ((float) x - 12.5f);
			if (fy < 0 || fy > 1 || dx > half) continue;
			float core = 1 - dx / (half + 0.01f);
			sp_px[y * 26 + x] = PX_LIT | (core * fy > 0.45f ? 0xFFF0B0 : core > 0.4f ? 0xFFB030 : 0xE05010);
		}
}

static void gen_monsters (void)
{
	static void (*const gen[MO_N]) (int) = { gen_slime, gen_rat, gen_skel, gen_spider, gen_spectre, gen_golem, gen_boss };
	for (int m = 0; m < MO_N; m++)
		for (int f = 0; f < 2; f++)
		{
			g_mspr[m][f] = sp_begin (64, 64);
			gen[m] (f);
		}
}

static void gen_art (void)
{
	gen_textures ();
	gen_monsters ();
	gen_items ();
	gen_projectiles ();
	gen_knife ();
	gen_party_art ();
}
