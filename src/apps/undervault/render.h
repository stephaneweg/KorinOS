/*
 * render.h -- la vue en perspective d'Undervault : un lancer de rayons par colonne sur la grille (DDA), murs
 * textures, sols et plafonds projetes rangee par rangee, portes et grilles minces au milieu de leur case (elles
 * montent dans le plafond en s'ouvrant : on voit dessous et, entre les barreaux, derriere), puis les sprites
 * (monstres, objets, projectiles), du plus loin au plus pres, contre une profondeur par point.
 *
 * La lumiere : la torche du groupe (decroit avec la distance, vacille), les torches des murs (une carte de lumiere
 * par case, lissee), les projectiles en vol (des lumieres ponctuelles). Les points lumineux (PX_LIT) ne sont ni
 * eclaires ni assombris.
 */

#define MAXVW		GF_W
#define MAXVH		GF_H
#define PLANE		0.70f			/* la demi-largeur du plan de la camera : le champ de vision (~70 degres) */
#define MAXHIT		6

static float g_depth[MAXVW * MAXVH];
static float g_light[MH][MW];			/* la lumiere des torches des murs, par case */

struct dlight { float x, y, k; uint32_t col; };
static struct dlight g_dl[8];
static int g_ndl;
static float g_flick = 1;			/* le vacillement de la torche du groupe */
/* le lieu : sa nature (AK_*), la lumiere du jour, la brume, les textures par defaut */
static int g_akind, g_awall, g_afloor, g_aceil;
static float g_ambient, g_fogk;
static uint32_t g_fogcol;
static int g_wofs;				/* l'eau ondule */
static int g_fframe;				/* l'image de flamme des torches */

struct view { float x, y, dx, dy, px, py, proj, hor; int W, H, stride; uint32_t *dst; };
static struct view V;

/* la lumiere des torches au point (x, y) du monde, lissee entre les centres des cases */
static inline float static_light (float x, float y)
{
	x -= 0.5f;
	y -= 0.5f;
	int x0 = (int) floorf (x), y0 = (int) floorf (y);
	float fx = x - (float) x0, fy = y - (float) y0;
	int x1 = x0 + 1, y1 = y0 + 1;
	x0 = clampi (x0, 0, MW - 1); x1 = clampi (x1, 0, MW - 1);
	y0 = clampi (y0, 0, MH - 1); y1 = clampi (y1, 0, MH - 1);
	float a = g_light[y0][x0] + (g_light[y0][x1] - g_light[y0][x0]) * fx;
	float b = g_light[y1][x0] + (g_light[y1][x1] - g_light[y1][x0]) * fx;
	return a + (b - a) * fy;
}

/* la torche du groupe, a la distance d */
static inline float party_light (float d)
{
	return g_flick * 1.25f / (1.0f + 0.30f * d + 0.16f * d * d);
}

/* point (x, y) du monde, distance -> les trois gains (8.8) d'un point de texture */
static inline void light_at (float wx, float wy, float d, float side, int *lr, int *lg, int *lb)
{
	float s = static_light (wx, wy) * side, r, g, b;
	if (g_akind == AK_OUT)
	{						/* le jour : une lumiere egale, a peine chaude */
		float p = g_ambient * side;
		r = p + s * 0.6f; g = p * 0.97f + s * 0.45f; b = p * 0.92f + s * 0.3f;
	}
	else
	{
		float p = party_light (d) * side;
		r = 0.035f + p * 1.0f + s * 1.05f; g = 0.035f + p * 0.84f + s * 0.80f; b = 0.045f + p * 0.62f + s * 0.52f;
	}
	for (int i = 0; i < g_ndl; i++)
	{
		float dx = wx - g_dl[i].x, dy = wy - g_dl[i].y, k = g_dl[i].k / (0.15f + dx * dx + dy * dy);
		uint32_t c = g_dl[i].col;
		r += k * (float) ((c >> 16) & 255) / 255.0f;
		g += k * (float) ((c >> 8) & 255) / 255.0f;
		b += k * (float) (c & 255) / 255.0f;
	}
	*lr = (int) (fminf (r, 1.6f) * 256);
	*lg = (int) (fminf (g, 1.6f) * 256);
	*lb = (int) (fminf (b, 1.6f) * 256);
}

/* la brume du dehors, a la distance d : 0..256 */
static inline uint32_t fog_k (float d)
{
	if (g_fogk <= 0) return 0;
	float f = 1.0f - expf (-g_fogk * d);
	return (uint32_t) (f * 256);
}

static inline uint32_t shade (uint32_t t, int lr, int lg, int lb)
{
	if ((t >> 24) == 0xFE)
		return t & 0xFFFFFF;
	uint32_t r = (((t >> 16) & 255) * (uint32_t) lr) >> 8, g = (((t >> 8) & 255) * (uint32_t) lg) >> 8, b = ((t & 255) * (uint32_t) lb) >> 8;
	return (r > 255 ? 255 : r) << 16 | (g > 255 ? 255 : g) << 8 | (b > 255 ? 255 : b);
}

/* ---- la carte, vue du rendu ----------------------------------------------------------------------------------- */
static inline int is_thin (int k) { return k == K_DOOR || k == K_LOCK1 || k == K_LOCK2 || k == K_LOCK3 || k == K_LOCK4 || k == K_GATE; }
static inline int is_solid_wall (int x, int y)
{
	if (x < 0 || y < 0 || x >= g_mw || y >= g_mh) return 1;
	int k = g_k[y][x];
	return k == K_WALL || k == K_SECRET;
}
static int door_tex (int k)
{
	return k == K_GATE ? TX_GATE : k == K_LOCK1 ? TX_DOOR1 : k == K_LOCK2 ? TX_DOOR2 : k == K_LOCK3 ? TX_DOOR3 : k == K_LOCK4 ? TX_DOOR4 : TX_DOOR;
}
static inline int wall_tex (int x, int y) { return g_wt[y][x]; }

/* ---- une colonne de mur ou de porte ------------------------------------------------------------------------- */
struct hit { float t, u, open; int tex, deco, side, mx, my, thin; float wx, wy; };

/* bas : la hauteur du bas de la tranche (0 : le sol ; une porte ouverte de o : o), opaque : la profondeur s'ecrit */
static void draw_slice (int x, const struct hit *h, int thin)
{
	float lineH = V.proj / h->t;
	float top = V.hor - lineH * 0.5f;				/* la hauteur 1 (le plafond) */
	float bot = V.hor + lineH * 0.5f;				/* la hauteur 0 (le sol) */
	float vis_bot = thin ? V.hor + lineH * (0.5f - h->open) : bot;	/* une porte levee de o : son bas a la hauteur o */
	int y0 = (int) ceilf (top - 0.5f), y1 = (int) ceilf (vis_bot - 0.5f);
	if (y0 < 0) y0 = 0;
	if (y1 > V.H) y1 = V.H;
	if (y0 >= y1) return;
	int tu = clampi ((int) (h->u * TS), 0, TM);
	const uint32_t *tex = tex_of (h->tex);
	const uint32_t *dec = h->deco ? deco_of (h->deco) : 0;
	const uint32_t *fl = h->deco == DC_TORCH ? g_flame[g_fframe] : 0;
	int lr, lg, lb;
	light_at (h->wx, h->wy, h->t, h->side ? 0.80f : 1.0f, &lr, &lg, &lb);
	uint32_t fk = fog_k (h->t);
	float step = (float) TS / lineH;
	/* la texture : la rangee 0 en haut de la tranche ; une porte levee montre son bas : decalee de o */
	float tv = ((float) y0 + 0.5f - top) * step + (thin ? h->open * TS : 0);
	uint32_t *d = V.dst + y0 * V.stride + x;
	float *z = g_depth + y0 * V.W + x;
	for (int y = y0; y < y1; y++, tv += step, d += V.stride, z += V.W)
	{
		int v = (int) tv;
		if (v < 0) v = 0;
		if (v > TM) v = TM;
		uint32_t t = tex[v * TS + tu];
		if (dec)
		{
			uint32_t e = dec[v * TS + tu];
			if (e) t = e;
			if (fl && fl[v * TS + tu]) t = fl[v * TS + tu];
		}
		if (!t) continue;					/* (entre les barreaux) */
		*d = fk ? ga_mix (shade (t, lr, lg, lb), g_fogcol, fk) : shade (t, lr, lg, lb);
		*z = h->t;
	}
}

/* la colonne x : rayon, murs, portes */
static void cast_column (int x, float *zcol)
{
	float cam = 2.0f * ((float) x + 0.5f) / (float) V.W - 1.0f;
	float rx = V.dx + V.px * cam, ry = V.dy + V.py * cam;
	int mx = (int) floorf (V.x), my = (int) floorf (V.y);
	float ddx = rx == 0 ? 1e30f : fabsf (1.0f / rx), ddy = ry == 0 ? 1e30f : fabsf (1.0f / ry);
	int sx, sy;
	float sdx, sdy;
	if (rx < 0) { sx = -1; sdx = (V.x - (float) mx) * ddx; } else { sx = 1; sdx = ((float) mx + 1.0f - V.x) * ddx; }
	if (ry < 0) { sy = -1; sdy = (V.y - (float) my) * ddy; } else { sy = 1; sdy = ((float) my + 1.0f - V.y) * ddy; }
	struct hit hits[MAXHIT];
	int nh = 0;
	float tin = 0;
	int side = 0, px = mx, py = my;
	struct hit wall;
	wall.t = 0;
	int layers = 0;
	for (int n = 0; n < 64; n++)
	{
		/* la case (mx, my), entree a tin : une porte mince ? */
		{
			int k = (mx >= 0 && my >= 0 && mx < g_mw && my < g_mh) ? g_k[my][mx] : K_WALL;
			if (is_thin (k) && g_open[my][mx] < 0.999f && nh < MAXHIT)
			{
				float tout = sdx < sdy ? sdx : sdy, tp;
				int horiz = g_ori[my][mx] == 0;			/* le plan y = my + 0.5 */
				if (horiz) tp = ry != 0 ? ((float) my + 0.5f - V.y) / ry : -1;
				else tp = rx != 0 ? ((float) mx + 0.5f - V.x) / rx : -1;
				if (tp >= tin && tp <= tout && tp > 0.02f)
				{
					struct hit *h = &hits[nh++];
					h->t = tp;
					h->wx = V.x + rx * tp;
					h->wy = V.y + ry * tp;
					h->u = horiz ? h->wx - (float) mx : h->wy - (float) my;
					if ((horiz && ry < 0) || (!horiz && rx > 0)) h->u = 1 - h->u;
					h->open = g_open[my][mx];
					h->tex = door_tex (k);
					h->deco = 0;
					h->side = !horiz;
					h->thin = 1;
					h->mx = mx; h->my = my;
					/* (la lumiere : du cote de la camera) */
					h->wx -= rx * 0.02f; h->wy -= ry * 0.02f;
					if (h->open <= 0.001f && k != K_GATE) break;	/* fermee et pleine : rien derriere */
				}
			}
		}
		px = mx; py = my;
		if (sdx < sdy) { tin = sdx; sdx += ddx; mx += sx; side = 0; }
		else { tin = sdy; sdy += ddy; my += sy; side = 1; }
		if (is_solid_wall (mx, my))
		{
			wall.t = tin;
			wall.wx = V.x + rx * tin;
			wall.wy = V.y + ry * tin;
			wall.u = side == 0 ? wall.wy - floorf (wall.wy) : wall.wx - floorf (wall.wx);
			if ((side == 0 && rx < 0) || (side == 1 && ry > 0)) wall.u = 1 - wall.u;
			if (mx >= 0 && my >= 0 && mx < g_mw && my < g_mh)
			{
				wall.tex = wall_tex (mx, my);
				wall.deco = g_dc[my][mx];
				if (g_k[my][mx] == K_SECRET) wall.deco = DC_CRACK;
			}
			else { wall.tex = g_awall; wall.deco = 0; }
			wall.side = side;
			wall.open = 0;
			wall.thin = 0;
			wall.wx = (float) px + 0.5f + (wall.wx - (float) px - 0.5f) * 0.96f;	/* (la lumiere : la case d'ou l'on voit) */
			wall.wy = (float) py + 0.5f + (wall.wy - (float) py - 0.5f) * 0.96f;
			wall.mx = mx; wall.my = my;
			if (g_holey[wall.tex] && layers < 3 && nh < MAXHIT && mx >= 0 && my >= 0 && mx < g_mw && my < g_mh)
			{					/* un mur a trous (arbres, creneaux) : on voit derriere */
				hits[nh++] = wall;
				layers++;
				g_seen[my][mx] = 1;
				wall.t = 0;
				continue;
			}
			break;
		}
		if (mx >= 0 && my >= 0 && mx < g_mw && my < g_mh) g_seen[my][mx] = 1;
	}
	if (nh && hits[nh - 1].thin && hits[nh - 1].open <= 0.001f && hits[nh - 1].tex != TX_GATE && (wall.t == 0 || hits[nh - 1].t < wall.t))
		wall.t = 0;						/* (une porte fermee cache le mur) */
	if (wall.t > 0)
	{
		if (wall.mx >= 0 && wall.my >= 0 && wall.mx < g_mw && wall.my < g_mh) g_seen[wall.my][wall.mx] = 1;
		draw_slice (x, &wall, 0);
	}
	for (int i = nh - 1; i >= 0; i--)				/* les portes, de la plus loin a la plus pres */
	{
		if (wall.t > 0 && hits[i].t > wall.t) continue;
		draw_slice (x, &hits[i], hits[i].thin);
		if (hits[i].mx >= 0) g_seen[hits[i].my][hits[i].mx] = 1;
	}
	*zcol = wall.t > 0 ? wall.t : 1e9f;
}

/* le sol et le plafond (ou le ciel), rangee par rangee */
static void cast_floor (void)
{
	float lx = V.dx - V.px, ly = V.dy - V.py, rx = V.dx + V.px, ry = V.dy + V.py;
	int hmax = (int) (V.H - V.hor) + 1;
	if ((int) V.hor + 1 > hmax) hmax = (int) V.hor + 1;
	int out = g_akind == AK_OUT;
	const uint32_t *ceil = tex_of (g_aceil);
	/* le ciel : la colonne de la bande pour chaque colonne de l'ecran (l'angle du rayon) */
	static int skycol[MAXVW];
	if (out)
	{
		float a0 = atan2f (V.dy, V.dx);
		for (int x = 0; x < V.W; x++)
		{
			float cam = 2.0f * ((float) x + 0.5f) / (float) V.W - 1.0f;
			float a = a0 + atanf (cam * PLANE);
			int c = (int) (a / 6.2831853f * SKY_W) % SKY_W;
			skycol[x] = c < 0 ? c + SKY_W : c;
		}
	}
	float cr = out ? 1.0f : 1.0f, cg = out ? 0.97f : 0.84f, cb = out ? 0.92f : 0.62f;
	float base = out ? 0 : 0.035f, baseb = out ? 0 : 0.045f;
	for (int p = 0; p <= hmax; p++)
	{
		int yf = (int) V.hor + p, yc = (int) V.hor - 1 - p;	/* (le centre de ces rangees : a p + 0.5 de l'horizon) */
		if (yf >= V.H && yc < 0) break;
		float dist = V.proj * 0.5f / ((float) p + 0.5f);
		float fx = V.x + dist * lx, fy = V.y + dist * ly;
		float stx = dist * (rx - lx) / (float) V.W, sty = dist * (ry - ly) / (float) V.W;
		fx += stx * 0.5f; fy += sty * 0.5f;
		float pl = out ? g_ambient : party_light (dist);
		float sk = out ? 0.6f : 1.05f;
		uint32_t fk = fog_k (dist);
		uint32_t *df = yf < V.H ? V.dst + yf * V.stride : 0, *dc = yc >= 0 ? V.dst + yc * V.stride : 0;
		float *zf = yf < V.H ? g_depth + yf * V.W : 0, *zc = yc >= 0 ? g_depth + yc * V.W : 0;
		if (out && dc)
		{					/* le ciel : la bande, sans lumiere ni brume */
			int r = (int) (((float) p + 0.5f) / V.hor * (float) SKY_H);
			if (r >= SKY_H) r = SKY_H - 1;
			const uint32_t *row = g_sky[r];
			for (int x = 0; x < V.W; x++) { dc[x] = row[skycol[x]] & 0xFFFFFF; zc[x] = 1e9f; }
			dc = 0;
		}
		if (!df && !dc) continue;
		/* la lumiere des torches : prise tous les 8 points, interpolee entre */
		for (int x0 = 0; x0 < V.W; x0 += 8)
		{
			int n = V.W - x0 < 8 ? V.W - x0 : 8;
			float ax = fx + stx * (float) x0, ay = fy + sty * (float) x0;
			float bx = ax + stx * (float) n, by = ay + sty * (float) n;
			float sa = static_light (ax, ay) * sk, sb = static_light (bx, by) * sk;
			float ra = 0, ga = 0, ba = 0, rb = 0, gb = 0, bb = 0;
			for (int i = 0; i < g_ndl; i++)
			{
				uint32_t c = g_dl[i].col;
				float qr = (float) ((c >> 16) & 255) / 255.0f, qg = (float) ((c >> 8) & 255) / 255.0f, qb = (float) (c & 255) / 255.0f;
				float d1 = (ax - g_dl[i].x) * (ax - g_dl[i].x) + (ay - g_dl[i].y) * (ay - g_dl[i].y);
				float d2 = (bx - g_dl[i].x) * (bx - g_dl[i].x) + (by - g_dl[i].y) * (by - g_dl[i].y);
				float k1 = g_dl[i].k / (0.15f + d1), k2 = g_dl[i].k / (0.15f + d2);
				ra += k1 * qr; ga += k1 * qg; ba += k1 * qb;
				rb += k2 * qr; gb += k2 * qg; bb += k2 * qb;
			}
			float r0 = fminf (base + pl * cr + sa + ra, 1.6f), r1 = fminf (base + pl * cr + sb + rb, 1.6f);
			float g0 = fminf (base + pl * cg + sa * 0.76f + ga, 1.6f), g1 = fminf (base + pl * cg + sb * 0.76f + gb, 1.6f);
			float b0 = fminf (baseb + pl * cb + sa * 0.5f + ba, 1.6f), b1 = fminf (baseb + pl * cb + sb * 0.5f + bb, 1.6f);
			int lr = (int) (r0 * 256), lg = (int) (g0 * 256), lb = (int) (b0 * 256);
			int dr = (int) ((r1 - r0) * 32), dg = (int) ((g1 - g0) * 32), db = (int) ((b1 - b0) * 32);
			for (int i = 0; i < n; i++, ax += stx, ay += sty)
			{
				int cx = (int) floorf (ax), cy = (int) floorf (ay);
				int tx = (int) ((ax - (float) cx) * TS) & TM, ty = (int) ((ay - (float) cy) * TS) & TM;
				int x = x0 + i;
				if (df)
				{
					int ft = g_afloor;
					if (cx >= 0 && cy >= 0 && cx < g_mw && cy < g_mh) ft = g_ft[cy][cx];
					if (ft == TX_WATER) tx = (tx + g_wofs) & TM;
					uint32_t c = shade (tex_of (ft)[ty * TS + tx], lr, lg, lb);
					df[x] = fk ? ga_mix (c, g_fogcol, fk) : c;
					zf[x] = 1e9f;
				}
				if (dc)
				{
					uint32_t t = ceil[ty * TS + tx];
					dc[x] = shade (t, (lr * 3) >> 2, (lg * 3) >> 2, (lb * 3) >> 2);
					zc[x] = 1e9f;
				}
				lr += dr; lg += dg; lb += db;
			}
		}
	}
}

/* ---- les sprites ---------------------------------------------------------------------------------------------- */
#define SF_GLOW		1			/* ajoute sa lumiere (projectile) */
#define SF_FLASH	2			/* blanchi (touche) */
#define SF_RED		4			/* rougi (il frappe) */
#define SF_FADE		8			/* s'efface (meurt) : un point sur deux */

struct bb { float x, y, size, z, d; const gf_sprite_t *s; int flags; float fade; };
static struct bb g_bb[96];
static int g_nbb;

static void bb_add (float x, float y, float size, float z, const gf_sprite_t *s, int flags, float fade)
{
	if (g_nbb >= (int) (sizeof g_bb / sizeof g_bb[0]) || !s) return;
	struct bb *b = &g_bb[g_nbb++];
	b->x = x; b->y = y; b->size = size; b->z = z; b->s = s; b->flags = flags; b->fade = fade;
	float rx = x - V.x, ry = y - V.y;
	b->d = rx * V.dx + ry * V.dy;
}

static int bb_cmp (const void *a, const void *b)
{
	float da = ((const struct bb *) a)->d, db = ((const struct bb *) b)->d;
	return da < db ? 1 : da > db ? -1 : 0;
}

static void draw_bb (const struct bb *b)
{
	float rx = b->x - V.x, ry = b->y - V.y;
	float inv = 1.0f / (V.px * V.dy - V.dx * V.py);
	float tx = inv * (V.dy * rx - V.dx * ry);
	float ty = inv * (-V.py * rx + V.px * ry);
	if (ty < 0.12f) return;
	float lineH = V.proj / ty;
	float sh = lineH * b->size, sw = sh * (float) b->s[0] / (float) b->s[1];
	float scx = (float) V.W * 0.5f * (1 + tx / ty);
	float bot = V.hor + lineH * (0.5f - b->z);
	float top = bot - sh, left = scx - sw * 0.5f;
	int x0 = (int) ceilf (left - 0.5f), x1 = (int) ceilf (left + sw - 0.5f);
	int y0 = (int) ceilf (top - 0.5f), y1 = (int) ceilf (bot - 0.5f);
	if (x1 <= 0 || x0 >= V.W || y1 <= 0 || y0 >= V.H) return;
	int lr, lg, lb;
	light_at (b->x, b->y, ty, 1, &lr, &lg, &lb);
	if (b->flags & SF_FLASH) { lr = lr * 2 + 300; lg = lg * 2 + 300; lb = lb * 2 + 300; }
	if (b->flags & SF_RED) { lr = lr + 120; lg = (lg * 3) >> 2; lb = (lb * 3) >> 2; }
	uint32_t fk = fog_k (ty);
	int sw_i = (int) b->s[0], sh_i = (int) b->s[1];
	const uint32_t *px = b->s + 2;
	float us = (float) sw_i / sw, vs = (float) sh_i / sh;
	int fade_k = (b->flags & SF_FADE) ? (int) (b->fade * 4) : 4;
	for (int x = x0 < 0 ? 0 : x0; x < x1 && x < V.W; x++)
	{
		int u = (int) (((float) x + 0.5f - left) * us);
		if (u < 0 || u >= sw_i) continue;
		float *z = g_depth + x;
		for (int y = y0 < 0 ? 0 : y0; y < y1 && y < V.H; y++)
		{
			if (z[y * V.W] <= ty) continue;
			int v = (int) (((float) y + 0.5f - top) * vs);
			if (v < 0 || v >= sh_i) continue;
			uint32_t t = px[v * sw_i + u];
			if (!t) continue;
			if (fade_k < 4 && (((x * 3 + y * 5) & 3) >= fade_k)) continue;
			uint32_t *d = V.dst + y * V.stride + x;
			if (b->flags & SF_GLOW)
				*d = gf_addsat (*d, t & 0xFFFFFF);
			else
				*d = fk ? ga_mix (shade (t, lr, lg, lb), g_fogcol, fk) : shade (t, lr, lg, lb);
		}
	}
}

/* ---- la vue entiere ------------------------------------------------------------------------------------------ */
static void add_sprites (void);			/* (main.c : les monstres, les objets, les projectiles) */

static void render_view (uint32_t *dst, int W, int H, int stride, float cx, float cy, float ang, float bob)
{
	V.dst = dst; V.W = W; V.H = H; V.stride = stride;
	V.x = cx; V.y = cy;
	V.dx = cosf (ang); V.dy = sinf (ang);
	V.px = -V.dy * PLANE; V.py = V.dx * PLANE;
	V.proj = (float) W * 0.5f / PLANE;
	V.hor = (float) H * 0.5f + bob;
	static float zcol[MAXVW];
	cast_floor ();
	for (int x = 0; x < W; x++)
		cast_column (x, &zcol[x]);
	g_nbb = 0;
	add_sprites ();
	qsort (g_bb, (size_t) g_nbb, sizeof g_bb[0], bb_cmp);
	for (int i = 0; i < g_nbb; i++)
		draw_bb (&g_bb[i]);
}
