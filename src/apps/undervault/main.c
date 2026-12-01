/*
 * undervault -- Undervault, un jeu d'exploration de souterrains en vue subjective, dans l'esprit des « dungeon
 * crawlers » de la fin des annees 80 : un groupe de quatre (Brenna la guerriere et Corvin le voleur devant, Ilse la
 * pretresse et Orsolo le mage derriere) descend quatre niveaux pour eteindre la Braise que garde Vorgath. On avance
 * case par case et l'on tourne d'un quart de tour (le mouvement glisse d'une case a l'autre), en temps reel :
 * portes, cles, leviers, dalles a pression, murs secrets, fontaines, monstres qui chassent le groupe, sorts.
 *
 * Sur le cadre des jeux en C (gamefb.h, gamedraw.h, gamepause.h, gamesound.h) : image logique de 640 x 384, mise a
 * l'echelle. Tout est genere par le programme (art.h), rien n'est lu ; la vue est un lancer de rayons sur la grille
 * (render.h) ; les niveaux sont dans levels.h. Sauvegarde au debut de chaque niveau : HOME:/undervault/save.txt.
 * Essai sur le PC, sans Korin : tools/undervault/run.sh (images, et chaque niveau verifie).
 *
 * Clavier : Haut / Bas (ou Z, W / S) avancer, reculer ; Gauche / Droite tourner ; Q / D pas de cote ; Espace, E ou
 * A agir (ramasser, ouvrir, tirer un levier, boire) ; 1 a 4 l'action de chaque heros (B : les deux de devant, X
 * Ilse, Y Orsolo) ; H, J les potions ; M la carte ; R le repos ; P ou Echap la pause.
 * Manette : la croix avance et tourne, L et R pas de cote, A agir, B frapper, X soigner, Y la boule de feu,
 * Select la carte, Start la pause.
 */
#define GF_W		640
#define GF_H		384
#define GF_BAND_TOP	0x00121010
#define GF_BAND_BOT	0x00050404
#define GF_SMOOTH
#define GF_DOUBLE
#include "../../inc/gamepause.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

/* ---- la carte ------------------------------------------------------------------------------------------------- */
#define MW		32
#define MH		32
enum { K_FLOOR, K_WALL, K_DOOR, K_LOCK1, K_LOCK2, K_LOCK3, K_GATE, K_SECRET, K_STAIRS, K_PLATE };

static unsigned char g_k[MH][MW];		/* la nature de chaque case (K_*) */
static unsigned char g_wt[MH][MW];		/* le mur : 0 la pierre du monde, 1 l'autre */
static unsigned char g_dc[MH][MW];		/* le decor du mur (DC_*) */
static unsigned char g_seen[MH][MW];		/* vue (la carte) */
static unsigned char g_ori[MH][MW];		/* une porte : 0 son plan est y = cte (le passage va nord-sud), 1 x = cte */
static signed char g_trig[MH][MW];		/* levier ou dalle : son rang ; grille : son rang ; -1 */
static float g_open[MH][MW], g_otgt[MH][MW];	/* une porte : ouverte de 0 a 1, et ou elle va */
static int g_mw, g_mh, g_theme;

#include "levels.h"
#include "art.h"
#include "render.h"

/* ---- la mise en page ------------------------------------------------------------------------------------------ */
#define VX		8			/* la vue */
#define VY		8
#define VW		448
#define VH		288
#define RX		464			/* la colonne du groupe */
#define RW		168
#define CARD_H		66
#define CARD_S		70
#define MMX		464			/* la petite carte */
#define MMY		290
#define MMW		168
#define MMH		86
#define BY		304			/* la bande du bas : le sac, les fleches */
#define SLOT_X		8
#define SLOT_S		55
#define SLOT_W		50
#define SLOT_H		66
#define ARW_X		344
#define ARW_Y		306
#define PAD_BW		36
#define PAD_BH		32
#define BANK		(6u << 20)

/* ---- l'etat ---------------------------------------------------------------------------------------------------- */
enum { GS_TITLE, GS_PLAY, GS_DEAD, GS_WIN, GS_PAUSE };
static int g_state, g_prev;
static int g_level;
static unsigned long g_tick, g_time;		/* les images ; le temps de jeu (images) */
static int g_fade;				/* > 0 : le passage d'un niveau a l'autre (la descente) */
static int g_banner;				/* le nom du niveau, affiche a l'arrivee */
static int g_hurt;				/* le bord rouge : le groupe est touche */
static int g_rest;				/* le groupe dort */
static int g_map;				/* la carte en grand */
static int g_vdirty = 1;
static int g_kills, g_gems_total;
static int g_tsel;				/* le titre : l'entree choisie */
static int g_has_save, g_save_level;
static float g_tang;				/* le titre : la camera tourne */

/* le groupe */
static int g_px, g_py, g_dir;			/* la case et le regard (0 N, 1 E, 2 S, 3 O) */
static float g_ang;				/* l'angle (continu : les quarts de tour s'ajoutent) */
static float g_ax, g_ay, g_aang;		/* le mouvement en cours : d'ou il part */
static int g_anim, g_alen;			/* images restantes, longueur */
static int g_bump;				/* le groupe bute */
static const int dir_dx[4] = { 0, 1, 0, -1 }, dir_dy[4] = { -1, 0, 1, 0 };

struct champ { int hp, hpmax, mp, mpmax, cd, cdmax, dmin, dmax, flash, pop, popt, popc; };
static struct champ g_ch[4];
static const char *const ch_name[4] = { "Brenna", "Corvin", "Ilse", "Orsolo" };
static const char *const ch_role[4] = { "Guerrière", "Voleur", "Prêtresse", "Mage" };
static int g_xp, g_plev;
static int g_inv[IT_N];
static int g_weap;				/* les armes trouvees (bits WP_*) */

#define MANA_HEAL	8
#define MANA_FIRE	6

/* les monstres */
struct mtype { const char *name; int hp, dmin, dmax, move, atk, xp; float size; int ranged, pdmg; };
static const struct mtype mtypes[MO_N] = {
	{ "la gelée", 18, 2, 5, 54, 80, 6, 0.50f, 0, 0 },
	{ "le rat géant", 12, 2, 4, 28, 50, 4, 0.42f, 0, 0 },
	{ "le squelette", 34, 4, 8, 40, 72, 12, 0.92f, 0, 0 },
	{ "l'araignée", 26, 3, 7, 26, 56, 10, 0.62f, 0, 0 },
	{ "le spectre", 40, 4, 7, 42, 92, 18, 0.92f, 1, 8 },
	{ "le golem", 110, 9, 15, 62, 96, 45, 1.02f, 0, 0 },
	{ "Vorgath", 340, 10, 18, 46, 72, 200, 1.10f, 1, 14 },
};
struct mon { int t, x, y, fx, fy, mv, mvlen, hp, cd, think, flash, atk, dying, alive, aggro; };
#define MAXMON		48
static struct mon g_mon[MAXMON];
static int g_nmon;

/* les objets au sol */
struct item { int x, y, t, arg, alive; float ox, oy; };
#define MAXITEM		64
static struct item g_item[MAXITEM];
static int g_nitem;

/* les projectiles */
struct proj { float x, y; int dx, dy, owner, dmg, kind, alive, cx, cy; };
#define MAXPROJ		24
static struct proj g_proj[MAXPROJ];

/* la distance de chaque case au groupe (les monstres la descendent) */
static int g_dist[MH][MW];

/* les entrees */
#define IN_FWD		(1u << 0)
#define IN_BACK		(1u << 1)
#define IN_SL		(1u << 2)
#define IN_SR		(1u << 3)
#define IN_TL		(1u << 4)
#define IN_TR		(1u << 5)
#define IN_ACT		(1u << 6)
#define IN_MOVES	(IN_FWD | IN_BACK | IN_SL | IN_SR | IN_TL | IN_TR)
static unsigned g_latch;			/* les appuis, gardes jusqu'a ce qu'ils servent */
static unsigned char g_kact[256];		/* la touche tenue -> son entree (bit + 1) */

/* les textes */
enum { TX_TITLE, TX_SUB, TX_NEW, TX_CONT, TX_QUIT, TX_NEW_ON, TX_CONT_ON, TX_QUIT_ON, TX_HINT, TX_DEAD, TX_DEAD2, TX_WIN,
       TX_WIN2, TX_REST, TX_MAPT, TX_MAPH, TX_AGAIN, TX_N_ };
static const struct ga_txe s_tx[TX_N_] = {
	{ "UNDERVAULT", 54, 1, 0x00FFE8B8, 0x00E08A30 },
	{ "Quatre héros, quatre niveaux, une Braise à éteindre", 15, 0, 0x00E0D4C0, 0x00B0A490 },
	{ "Nouvelle partie", 18, 1, 0x00C8BCA8, 0x00A89C88 },
	{ "Continuer", 18, 1, 0x00C8BCA8, 0x00A89C88 },
	{ "Quitter", 18, 1, 0x00C8BCA8, 0x00A89C88 },
	{ "Nouvelle partie", 18, 1, 0x00FFFFFF, 0x00FFF0D0 },
	{ "Continuer", 18, 1, 0x00FFFFFF, 0x00FFF0D0 },
	{ "Quitter", 18, 1, 0x00FFFFFF, 0x00FFF0D0 },
	{ "Flèches : avancer, tourner   Q D : pas de côté   Espace : agir   1-4 : les héros   M : la carte", 12, 0, 0x00A8A090, 0x00888070 },
	{ "Le groupe a péri dans les profondeurs", 26, 1, 0x00FFB0A0, 0x00D04030 },
	{ "Espace ou clic : recommencer le niveau", 14, 0, 0x00E0D0C0, 0x00B0A090 },
	{ "La Braise est éteinte", 34, 1, 0x00FFF0C0, 0x00F0A040 },
	{ "Vorgath est vaincu : les souterrains retrouvent le silence.", 15, 0, 0x00E8E0D0, 0x00C0B8A8 },
	{ "Le groupe se repose…  (une touche pour se lever)", 14, 1, 0x00E0E8FF, 0x00A0B0D8 },
	{ "Carte", 18, 1, 0x00FFF0D0, 0x00E0C890 },
	{ "M ou clic : fermer", 12, 0, 0x00B0A898, 0x00908878 },
	{ "Espace ou clic : retour au titre", 14, 0, 0x00E0D0C0, 0x00B0A090 },
};
static gf_sprite_t *g_tx[TX_N_];
static gf_sprite_t *g_tname[NLEVELS], *g_tnameb[NLEVELS];
static gf_sprite_t *g_tch[4], *g_trole[4];
static gf_sprite_t *g_dig[10], *g_digs[10], *g_digr[10], *g_digg[10], *g_digb[10];
static gf_sprite_t *g_tkeys[6], *g_tlv, *g_tslash;
static gf_sprite_t *g_tstat[4];

/* les messages : chacun son tampon (ga_text y ecrit, hors de la reserve des sprites) */
#define NMSG		6
#define MSG_BYTES	(8 + GF_W * 24 * 4)
static char *g_msgbuf;
static gf_sprite_t *g_msg[NMSG];
static int g_msgt[NMSG], g_msghead;

static unsigned long rnd (unsigned long n) { return gf_below (n); }
static int rrange (int a, int b) { return a + (int) rnd ((unsigned long) (b - a + 1)); }

/* ---- les sons ------------------------------------------------------------------------------------------------- */
static void sfx_step (void) { gs_note (64 + (long) rnd (16), 45, AKW_NOISE, 34); }
static void sfx_bump (void) { gs_note (55, 90, AKW_SQUARE, 60); }
static void sfx_door (void) { gs_note (98, 260, AKW_SAW, 44); gs_later (140, 82, 220, AKW_SAW, 36); }
static void sfx_swing (void) { gs_note (1200, 35, AKW_NOISE, 40); }
static void sfx_hit (void) { gs_note (180, 60, AKW_NOISE, 110); gs_note (95, 90, AKW_SQUARE, 70); }
static void sfx_fire (void) { gs_note (330, 110, AKW_SAW, 70); gs_later (50, 220, 200, AKW_NOISE, 60); }
static void sfx_boom (void) { gs_note (58, 260, AKW_NOISE, 120); }
static void sfx_heal (void) { gs_note (660, 80, AKW_SINE, 80); gs_later (80, 880, 80, AKW_SINE, 80); gs_later (160, 1320, 160, AKW_SINE, 70); }
static void sfx_hurt (void) { gs_note (150, 120, AKW_SQUARE, 90); gs_later (60, 110, 120, AKW_SQUARE, 70); }
static void sfx_die (void) { gs_note (220, 90, AKW_SAW, 80); gs_later (90, 150, 140, AKW_SAW, 70); gs_later (200, 90, 260, AKW_SAW, 60); }
static void sfx_pick (void) { gs_note (880, 60, AKW_SINE, 70); gs_later (70, 1175, 90, AKW_SINE, 70); }
static void sfx_unlock (void) { gs_note (620, 30, AKW_SQUARE, 60); gs_later (80, 410, 40, AKW_SQUARE, 60); }
static void sfx_lever (void) { gs_note (180, 40, AKW_SQUARE, 70); gs_later (40, 90, 160, AKW_NOISE, 60); }
static void sfx_growl (void) { gs_note (80 + (long) rnd (30), 220, AKW_SAW, 46); }
static void sfx_levelup (void)
{
	static const struct gs_ent t[] = { { 0, 523, 110, AKW_SINE, 80 }, { 110, 659, 110, AKW_SINE, 80 }, { 220, 784, 110, AKW_SINE, 80 },
		{ 330, 1047, 260, AKW_SINE, 90 }, { 0, 0, 0, 0, 0 } };
	gs_seq (t);
}
static void sfx_stairs (void)
{
	static const struct gs_ent t[] = { { 0, 392, 140, AKW_TRIANGLE, 80 }, { 160, 330, 140, AKW_TRIANGLE, 80 },
		{ 320, 262, 140, AKW_TRIANGLE, 80 }, { 480, 196, 300, AKW_TRIANGLE, 80 }, { 0, 0, 0, 0, 0 } };
	gs_seq (t);
}

/* ---- les messages --------------------------------------------------------------------------------------------- */
static void msg_line (const char *s, int life)
{
	int i = g_msghead;
	g_msghead = (g_msghead + 1) % NMSG;
	char *save = ga_bp;
	ga_bp = g_msgbuf + (size_t) i * MSG_BYTES;
	ui_canvas_begin (gf_cv);
	g_msg[i] = ga_text (s, 14, (long) ui.font, 0x00F4ECDC, 0x00D8CCB4);
	ui_canvas_end ();
	ga_bp = save;
	g_msgt[i] = life;
}

/* un message, coupe en lignes qui tiennent dans la vue */
static void say_long (const char *s, int life)
{
	char line[256];
	s = gf_tr (s);
	while (*s)
	{
		int n = 0, cut = 0;
		while (s[n] && n < 250)
		{
			if (s[n] == ' ')
			{
				memcpy (line, s, (size_t) n);
				line[n] = 0;
				if (ui_text_width ((long) line, 14, (long) ui.font) > VW - 30) break;
				cut = n;
			}
			n++;
		}
		if (!s[n] || n >= 250)
		{
			memcpy (line, s, (size_t) n);
			line[n] = 0;
			if (ui_text_width ((long) line, 14, (long) ui.font) <= VW - 30 || !cut) { msg_line (line, life); return; }
		}
		if (!cut) cut = n;
		memcpy (line, s, (size_t) cut);
		line[cut] = 0;
		msg_line (line, life);
		s += cut;
		while (*s == ' ') s++;
	}
}
static void say (const char *s) { say_long (s, 330); }
static void sayf (const char *fmt, ...) __attribute__ ((format (printf, 1, 2)));
#include <stdarg.h>
static void sayf (const char *fmt, ...)
{
	char b[256];
	va_list ap;
	va_start (ap, fmt);
	vsnprintf (b, sizeof b, fmt, ap);
	va_end (ap);
	say (b);
}

/* ---- le niveau ------------------------------------------------------------------------------------------------ */
static int is_wall_ch (char c) { return c == '#' || c == 'T' || c == 'L' || c == 'F' || c == 'R' || c == '%' || c == ' ' || c == 'S'; }

static void compute_light (void)
{
	memset (g_light, 0, sizeof g_light);
	for (int ty = 0; ty < g_mh; ty++)
		for (int tx = 0; tx < g_mw; tx++)
		{
			if (g_dc[ty][tx] != DC_TORCH && g_dc[ty][tx] != DC_RUNE && g_dc[ty][tx] != DC_FOUNT) continue;
			float pow = g_dc[ty][tx] == DC_TORCH ? 1.0f : 0.35f;
			/* les cases ouvertes a moins de 6 pas, depuis les voisines du mur */
			static int q[MW * MH], d[MH][MW];
			for (int y = 0; y < MH; y++) for (int x = 0; x < MW; x++) d[y][x] = -1;
			int qh = 0, qt = 0;
			for (int k = 0; k < 4; k++)
			{
				int nx = tx + dir_dx[k], ny = ty + dir_dy[k];
				if (nx < 0 || ny < 0 || nx >= g_mw || ny >= g_mh || g_k[ny][nx] == K_WALL || g_k[ny][nx] == K_SECRET) continue;
				d[ny][nx] = 0;
				q[qt++] = ny * MW + nx;
			}
			while (qh < qt)
			{
				int c = q[qh++], cx = c % MW, cy = c / MW;
				float ex = (float) (cx - tx), ey = (float) (cy - ty), e2 = ex * ex + ey * ey;
				g_light[cy][cx] += pow * 0.95f / (1.0f + 0.32f * e2);
				if (d[cy][cx] >= 5) continue;
				for (int k = 0; k < 4; k++)
				{
					int nx = cx + dir_dx[k], ny = cy + dir_dy[k];
					if (nx < 0 || ny < 0 || nx >= g_mw || ny >= g_mh || d[ny][nx] >= 0) continue;
					if (g_k[ny][nx] == K_WALL || g_k[ny][nx] == K_SECRET) continue;
					d[ny][nx] = d[cy][cx] + 1;
					q[qt++] = ny * MW + nx;
				}
			}
		}
	/* les murs prennent la lumiere de leurs voisines : le lissage ne les assombrit pas */
	static float l2[MH][MW];
	memcpy (l2, g_light, sizeof l2);
	for (int y = 0; y < g_mh; y++)
		for (int x = 0; x < g_mw; x++)
		{
			if (g_k[y][x] != K_WALL && g_k[y][x] != K_SECRET) continue;
			float m = 0;
			for (int k = 0; k < 4; k++)
			{
				int nx = x + dir_dx[k], ny = y + dir_dy[k];
				if (nx >= 0 && ny >= 0 && nx < g_mw && ny < g_mh && l2[ny][nx] > m) m = l2[ny][nx];
			}
			g_light[y][x] = m;
		}
}

static void load_level (int n)
{
	const struct level *L = &levels[n];
	memset (g_k, K_WALL, sizeof g_k);
	memset (g_wt, 0, sizeof g_wt);
	memset (g_dc, 0, sizeof g_dc);
	memset (g_seen, 0, sizeof g_seen);
	memset (g_ori, 0, sizeof g_ori);
	memset (g_trig, -1, sizeof g_trig);
	memset (g_open, 0, sizeof g_open);
	memset (g_otgt, 0, sizeof g_otgt);
	memset (g_mon, 0, sizeof g_mon);
	memset (g_item, 0, sizeof g_item);
	memset (g_proj, 0, sizeof g_proj);
	g_nmon = g_nitem = 0;
	g_theme = L->theme;
	g_mh = 0;
	g_mw = 0;
	int ntrig = 0, ngate = 0, nnote = 0;
	for (int y = 0; L->rows[y] && y < MH; y++)
	{
		const char *r = L->rows[y];
		g_mh = y + 1;
		for (int x = 0; r[x] && x < MW; x++)
		{
			char c = r[x];
			if (x + 1 > g_mw) g_mw = x + 1;
			int k = K_FLOOR;
			if (is_wall_ch (c)) k = c == 'S' ? K_SECRET : K_WALL;
			else if (c == 'D') k = K_DOOR;
			else if (c == '1') k = K_LOCK1;
			else if (c == '2') k = K_LOCK2;
			else if (c == '3') k = K_LOCK3;
			else if (c == 'G') { k = K_GATE; g_trig[y][x] = (signed char) ngate++; }
			else if (c == '>') k = K_STAIRS;
			else if (c == '_') { k = K_PLATE; g_trig[y][x] = (signed char) ntrig++; }
			g_k[y][x] = (unsigned char) k;
			g_wt[y][x] = (unsigned char) (c == '%' || (k == K_WALL && hash3 (x, y, n + 11) % 9 == 0));
			if (c == 'T') g_dc[y][x] = DC_TORCH;
			if (c == 'L') { g_dc[y][x] = DC_LEVER_UP; g_trig[y][x] = (signed char) ntrig++; }
			if (c == 'F') g_dc[y][x] = DC_FOUNT;
			if (c == 'R') g_dc[y][x] = DC_RUNE;
			if (c == '<') { g_px = x; g_py = y; }
			const char *it = strchr ("hmkor$nw", c);
			if (c && it && g_nitem < MAXITEM)
			{
				static const int map[] = { IT_HEAL, IT_MANA, IT_KEY1, IT_KEY2, IT_KEY3, IT_GEM, IT_NOTE, IT_WEAPON };
				struct item *I = &g_item[g_nitem++];
				I->x = x; I->y = y; I->t = map[it - "hmkor$nw"]; I->alive = 1;
				I->arg = I->t == IT_NOTE ? nnote++ : I->t == IT_WEAPON ? L->weapon : 0;
				I->ox = (rnd01 (x, y, 5) - 0.5f) * 0.3f;
				I->oy = (rnd01 (x, y, 6) - 0.5f) * 0.3f;
			}
			if (c >= 'a' && c <= 'f' && g_nmon < MAXMON) { struct mon *m = &g_mon[g_nmon++]; m->t = c - 'a'; m->x = m->fx = x; m->y = m->fy = y; }
			if (c == 'z' && g_nmon < MAXMON) { struct mon *m = &g_mon[g_nmon++]; m->t = MO_BOSS; m->x = m->fx = x; m->y = m->fy = y; }
		}
	}
	for (int i = 0; i < g_nmon; i++)
	{
		struct mon *m = &g_mon[i];
		m->alive = 1;
		m->hp = mtypes[m->t].hp;
		m->think = 30 + (int) rnd (60);
	}
	/* le plan des portes : le passage va entre les deux murs */
	for (int y = 0; y < g_mh; y++)
		for (int x = 0; x < g_mw; x++)
			if (is_thin (g_k[y][x]))
				g_ori[y][x] = (unsigned char) !(is_solid_wall (x - 1, y) && is_solid_wall (x + 1, y));
	g_dir = L->dir;
	g_ang = (float) g_dir * 1.5707963f - 1.5707963f;
	g_anim = 0;
	g_bump = 0;
	compute_light ();
	g_vdirty = 1;
}

/* ---- la carte, vue du jeu ------------------------------------------------------------------------------------- */
static int door_passable (int x, int y) { return g_open[y][x] >= 0.95f; }
static int walkable (int x, int y)
{
	if (x < 0 || y < 0 || x >= g_mw || y >= g_mh) return 0;
	int k = g_k[y][x];
	if (k == K_FLOOR || k == K_STAIRS || k == K_PLATE) return 1;
	if (is_thin (k)) return door_passable (x, y);
	return 0;
}
static int blocks_sight (int x, int y)
{
	if (x < 0 || y < 0 || x >= g_mw || y >= g_mh) return 1;
	int k = g_k[y][x];
	if (k == K_WALL || k == K_SECRET) return 1;
	if (is_thin (k) && k != K_GATE) return g_open[y][x] < 0.5f;
	return 0;
}
static int mon_at (int x, int y)
{
	for (int i = 0; i < g_nmon; i++)
		if (g_mon[i].alive && !g_mon[i].dying && g_mon[i].x == x && g_mon[i].y == y) return i;
	return -1;
}

/* une ligne de vue entre deux cases (les cases traversees ne cachent pas) */
static int los (int x0, int y0, int x1, int y1)
{
	int n = abs (x1 - x0) > abs (y1 - y0) ? abs (x1 - x0) : abs (y1 - y0);
	for (int i = 1; i < n; i++)
	{
		float t = (float) i / (float) n;
		int x = (int) floorf ((float) x0 + 0.5f + (float) (x1 - x0) * t), y = (int) floorf ((float) y0 + 0.5f + (float) (y1 - y0) * t);
		if (blocks_sight (x, y)) return 0;
	}
	return 1;
}

static void compute_dist (void)
{
	static int q[MW * MH];
	for (int y = 0; y < MH; y++) for (int x = 0; x < MW; x++) g_dist[y][x] = 999;
	int qh = 0, qt = 0;
	g_dist[g_py][g_px] = 0;
	q[qt++] = g_py * MW + g_px;
	while (qh < qt)
	{
		int c = q[qh++], cx = c % MW, cy = c / MW;
		for (int k = 0; k < 4; k++)
		{
			int nx = cx + dir_dx[k], ny = cy + dir_dy[k];
			if (!walkable (nx, ny) || g_dist[ny][nx] != 999) continue;
			g_dist[ny][nx] = g_dist[cy][cx] + 1;
			q[qt++] = ny * MW + nx;
		}
	}
}

/* ---- le groupe ------------------------------------------------------------------------------------------------ */
static void party_new (void)
{
	static const struct champ base[4] = {
		{ 62, 62, 0, 0, 0, 52, 8, 13, 0, 0, 0, 0 },
		{ 46, 46, 0, 0, 0, 32, 5, 9, 0, 0, 0, 0 },
		{ 40, 40, 30, 30, 0, 80, 14, 22, 0, 0, 0, 0 },
		{ 34, 34, 36, 36, 0, 70, 13, 21, 0, 0, 0, 0 },
	};
	memcpy (g_ch, base, sizeof g_ch);
	g_xp = 0;
	g_plev = 1;
	memset (g_inv, 0, sizeof g_inv);
	g_inv[IT_HEAL] = 1;
	g_weap = 0;
	g_kills = 0;
	g_time = 0;
	g_gems_total = 0;
}
static int alive (int i) { return g_ch[i].hp > 0; }
static int party_alive (void) { return alive (0) || alive (1) || alive (2) || alive (3); }

static int xp_need (int lv) { return 20 * lv * lv; }

static void gain_xp (int n)
{
	g_xp += n;
	while (g_xp >= xp_need (g_plev))
	{
		g_plev++;
		static const int hp[4] = { 9, 7, 5, 4 }, mp[4] = { 0, 0, 5, 6 };
		for (int i = 0; i < 4; i++)
		{
			struct champ *c = &g_ch[i];
			c->hpmax += hp[i];
			c->mpmax += mp[i];
			c->dmin += 1;
			c->dmax += i >= 2 ? 3 : 2;
			if (alive (i)) { c->hp += c->hpmax / 2; if (c->hp > c->hpmax) c->hp = c->hpmax; }
			c->mp = c->mpmax;
		}
		sayf (gf_tr ("Le groupe passe au niveau %d : il se sent plus fort."), g_plev);
		sfx_levelup ();
	}
}

static void pop (int i, int v, int good)
{
	g_ch[i].pop = v;
	g_ch[i].popt = 50;
	g_ch[i].popc = good;
}

/* un heros est touche */
static void hurt_champ (int i, int dmg)
{
	struct champ *c = &g_ch[i];
	if (!alive (i)) return;
	c->hp -= dmg;
	c->flash = 14;
	pop (i, dmg, 0);
	g_hurt = 14;
	if (g_rest) { g_rest = 0; say ("Le groupe est attaqué pendant son sommeil !"); }
	if (c->hp <= 0)
	{
		c->hp = 0;
		sayf (gf_tr ("%s est à terre !"), ch_name[i]);
		sfx_die ();
		if (!party_alive ())
		{
			g_state = GS_DEAD;
			gp_bx = -1;
			g_fade = 0;
			g_tick = 0;
		}
	}
	else sfx_hurt ();
}

/* le groupe est frappe depuis la case (x, y) : devant, derriere ou sur un flanc */
static void party_hit_from (int x, int y, int dmg)
{
	int rx = x - g_px, ry = y - g_py;
	int fx = dir_dx[g_dir], fy = dir_dy[g_dir];
	int r[4], n;
	if (rx == fx && ry == fy) { r[0] = 0; r[1] = 1; r[2] = 2; r[3] = 3; }		/* devant : le premier rang */
	else if (rx == -fx && ry == -fy) { r[0] = 2; r[1] = 3; r[2] = 0; r[3] = 1; }	/* derriere */
	else if (rx == -fy && ry == fx) { r[0] = 1; r[1] = 3; r[2] = 0; r[3] = 2; }	/* a droite */
	else { r[0] = 0; r[1] = 2; r[2] = 1; r[3] = 3; }				/* a gauche */
	for (n = 0; n < 4; n += 2)
	{
		int a = alive (r[n]), b = alive (r[n + 1]);
		if (!a && !b) continue;
		int pick = a && b ? r[n + (int) rnd (2)] : a ? r[n] : r[n + 1];
		hurt_champ (pick, dmg);
		return;
	}
}

/* ---- les monstres --------------------------------------------------------------------------------------------- */
static void boss_dead (void);

static void mon_hurt (int i, int dmg)
{
	struct mon *m = &g_mon[i];
	if (!m->alive || m->dying) return;
	m->hp -= dmg;
	m->flash = 9;
	m->aggro = 1;
	if (m->hp <= 0)
	{
		m->dying = 40;
		g_kills++;
		sfx_die ();
		gain_xp (mtypes[m->t].xp);
		if (m->t == MO_BOSS) boss_dead ();
	}
	else sfx_hit ();
}

static void shoot (float x, float y, int dx, int dy, int owner, int dmg, int kind)
{
	for (int i = 0; i < MAXPROJ; i++)
		if (!g_proj[i].alive)
		{
			struct proj *p = &g_proj[i];
			p->x = x; p->y = y; p->dx = dx; p->dy = dy;
			p->owner = owner; p->dmg = dmg; p->kind = kind; p->alive = 1;
			p->cx = (int) floorf (x); p->cy = (int) floorf (y);
			return;
		}
}

/* le monstre peut-il tirer sur le groupe : alignes, rien entre eux */
static int clear_line (int x0, int y0, int x1, int y1)
{
	if (x0 != x1 && y0 != y1) return 0;
	int dx = x1 > x0 ? 1 : x1 < x0 ? -1 : 0, dy = y1 > y0 ? 1 : y1 < y0 ? -1 : 0;
	for (int x = x0 + dx, y = y0 + dy; x != x1 || y != y1; x += dx, y += dy)
		if (!walkable (x, y) || mon_at (x, y) >= 0) return 0;
	return 1;
}

static void mon_step (int i)
{
	struct mon *m = &g_mon[i];
	const struct mtype *T = &mtypes[m->t];
	if (m->dying) { if (--m->dying == 0) m->alive = 0; g_vdirty = 1; return; }
	if (m->mv > 0) { m->mv--; g_vdirty = 1; }
	if (m->flash > 0) { m->flash--; g_vdirty = 1; }
	if (m->atk > 0) { m->atk--; g_vdirty = 1; }
	if (m->cd > 0) m->cd--;
	if (m->think > 0) { m->think--; return; }
	m->think = 3 + (int) rnd (5);
	if (m->mv > 0) return;
	int d = g_dist[m->y][m->x];
	int man = abs (m->x - g_px) + abs (m->y - g_py);
	if (!m->aggro && ((d <= 6 && los (m->x, m->y, g_px, g_py)) || d <= 2))
	{
		m->aggro = 1;
		sfx_growl ();
	}
	if (m->aggro && d > 14 && man > 8) m->aggro = 0;
	if (g_fade) return;
	if (man == 1)
	{
		if (!m->cd)
		{
			m->atk = 16;
			m->cd = T->atk + (int) rnd ((unsigned long) T->atk / 3);
			party_hit_from (m->x, m->y, rrange (T->dmin, T->dmax));
		}
		return;
	}
	if (T->ranged && m->aggro && !m->cd && man >= 2 && man <= 6 && clear_line (m->x, m->y, g_px, g_py))
	{
		int dx = g_px > m->x ? 1 : g_px < m->x ? -1 : 0, dy = g_py > m->y ? 1 : g_py < m->y ? -1 : 0;
		shoot ((float) m->x + 0.5f + (float) dx * 0.45f, (float) m->y + 0.5f + (float) dy * 0.45f, dx, dy, 1, T->pdmg + (int) rnd (5), m->t == MO_BOSS ? 0 : 1);
		m->atk = 18;
		m->cd = T->atk + T->atk / 2;
		if (m->t == MO_BOSS) sfx_fire (); else gs_note (720, 160, AKW_SINE, 60);
		return;
	}
	int nx = -1, ny = -1;
	if (m->aggro && d < 999)
	{							/* vers le groupe : la case voisine la plus proche de lui */
		int best = d, k0 = (int) rnd (4);
		for (int kk = 0; kk < 4; kk++)
		{
			int k = (k0 + kk) & 3, x = m->x + dir_dx[k], y = m->y + dir_dy[k];
			if (x < 0 || y < 0 || x >= g_mw || y >= g_mh) continue;
			if (!walkable (x, y) || mon_at (x, y) >= 0 || (x == g_px && y == g_py)) continue;
			if (g_dist[y][x] < best) { best = g_dist[y][x]; nx = x; ny = y; }
		}
	}
	else if (!m->aggro && rnd (5) == 0)
	{							/* il erre */
		int k = (int) rnd (4), x = m->x + dir_dx[k], y = m->y + dir_dy[k];
		if (walkable (x, y) && mon_at (x, y) < 0 && !(x == g_px && y == g_py) && g_k[y][x] != K_STAIRS) { nx = x; ny = y; }
		m->think = T->move;
	}
	if (nx >= 0)
	{
		m->fx = m->x; m->fy = m->y;
		m->x = nx; m->y = ny;
		m->mvlen = m->mv = T->move < 24 ? T->move - 2 : 22;
		m->think = T->move;
	}
}

/* ---- les projectiles ------------------------------------------------------------------------------------------ */
static void proj_step (void)
{
	g_ndl = 0;
	for (int i = 0; i < MAXPROJ; i++)
	{
		struct proj *p = &g_proj[i];
		if (!p->alive) continue;
		g_vdirty = 1;
		if (p->alive > 1)					/* il eclate */
		{
			if (++p->alive > 20) p->alive = 0;
			else if (g_ndl < 8) { g_dl[g_ndl].x = p->x; g_dl[g_ndl].y = p->y; g_dl[g_ndl].k = 0.6f * (1 - (float) p->alive / 20.0f); g_dl[g_ndl].col = p->kind ? 0x60C0FF : 0xFF9030; g_ndl++; }
			continue;
		}
		p->x += (float) p->dx * 0.13f;
		p->y += (float) p->dy * 0.13f;
		if (g_ndl < 8) { g_dl[g_ndl].x = p->x; g_dl[g_ndl].y = p->y; g_dl[g_ndl].k = 0.22f; g_dl[g_ndl].col = p->kind ? 0x60C0FF : 0xFF9030; g_ndl++; }
		int cx = (int) floorf (p->x), cy = (int) floorf (p->y);
		int hit = 0;
		if (cx != p->cx || cy != p->cy)
		{
			p->cx = cx; p->cy = cy;
			int in = cx >= 0 && cy >= 0 && cx < g_mw && cy < g_mh;
			if (!walkable (cx, cy) && !(in && g_k[cy][cx] == K_GATE)) hit = 1;	/* (les boules passent les barreaux) */
		}
		{
			float fx = p->x - floorf (p->x), fy = p->y - floorf (p->y);
			int center = fx > 0.3f && fx < 0.7f && fy > 0.3f && fy < 0.7f;
			if (!hit && center && p->owner == 0)
			{
				int m = mon_at (cx, cy);
				if (m >= 0) { mon_hurt (m, p->dmg); hit = 1; }
			}
			if (!hit && center && p->owner == 1 && cx == g_px && cy == g_py)
			{
				party_hit_from (cx - p->dx, cy - p->dy, p->dmg);
				hit = 1;
			}
		}
		if (hit)
		{
			p->alive = 2;
			p->x -= (float) p->dx * 0.2f;
			p->y -= (float) p->dy * 0.2f;
			sfx_boom ();
		}
	}
}

/* ---- les actions ---------------------------------------------------------------------------------------------- */
static void begin_move (int nx, int ny, int turn)
{
	g_ax = (float) g_px + 0.5f;
	g_ay = (float) g_py + 0.5f;
	g_aang = g_ang;
	if (turn)
	{
		g_dir = (g_dir + turn + 4) & 3;
		g_ang += (float) turn * 1.5707963f;
		g_alen = g_anim = 10;
	}
	else
	{
		g_px = nx;
		g_py = ny;
		g_alen = g_anim = 12;
		sfx_step ();
	}
	g_vdirty = 1;
}

static void try_step (int k)
{
	int d = (g_dir + k) & 3, nx = g_px + dir_dx[d], ny = g_py + dir_dy[d];
	if (walkable (nx, ny) && mon_at (nx, ny) < 0) { begin_move (nx, ny, 0); return; }
	g_bump = 10;
	sfx_bump ();
	if (is_thin (g_k[ny][nx]) && g_open[ny][nx] < 0.95f && k == 0)
	{
		int kk = g_k[ny][nx];
		if (kk == K_GATE) say ("Une grille de fer barre le passage.");
		else if (kk != K_DOOR) say ("Cette porte est fermée à clé.");
	}
}

static const char *item_name (int t, int arg)
{
	static const char *const n[IT_N] = { "une potion de soin", "une potion de mana", "une clé de fer", "une clé d'or",
					     "une clé rouge", "une gemme", "une inscription", "une arme" };
	static const char *const w[WP_N] = { "l'Épée de l'aube", "le Bâton de braise", "les Dagues de vif-argent", "le Sceptre d'Ilse" };
	return t == IT_WEAPON ? w[arg] : n[t];
}

static void take_weapon (int w)
{
	g_weap |= 1 << w;
	switch (w)
	{
	case WP_SWORD: g_ch[0].dmin += 3; g_ch[0].dmax += 6; sayf (gf_tr ("%s prend l'Épée de l'aube : elle frappe plus fort."), ch_name[0]); break;
	case WP_STAFF: g_ch[3].dmin += 5; g_ch[3].dmax += 7; g_ch[3].mpmax += 8; sayf (gf_tr ("%s prend le Bâton de braise : ses boules de feu brûlent plus fort."), ch_name[3]); break;
	case WP_DAGGERS: g_ch[1].dmin += 2; g_ch[1].dmax += 4; g_ch[1].cdmax -= 7; sayf (gf_tr ("%s prend les Dagues de vif-argent : il frappe plus vite."), ch_name[1]); break;
	case WP_SCEPTER: g_ch[2].dmin += 8; g_ch[2].dmax += 10; g_ch[2].mpmax += 12; sayf (gf_tr ("%s prend son Sceptre : ses soins redoublent."), ch_name[2]); break;
	}
}

static int pick_up (void)
{
	int n = 0;
	for (int i = 0; i < g_nitem; i++)
	{
		struct item *I = &g_item[i];
		if (!I->alive || I->x != g_px || I->y != g_py) continue;
		I->alive = 0;
		n++;
		if (I->t == IT_NOTE) { say_long (levels[g_level].notes[I->arg] ? levels[g_level].notes[I->arg] : "…", 600); continue; }
		if (I->t == IT_WEAPON) { take_weapon (I->arg); sfx_levelup (); continue; }
		if (I->t == IT_GEM) g_gems_total++;
		g_inv[I->t]++;
		char b[160];
		snprintf (b, sizeof b, gf_tr ("Le groupe ramasse %s."), gf_tr (item_name (I->t, I->arg)));
		say (b);
		sfx_pick ();
	}
	g_vdirty = 1;
	return n;
}

static void gate_set (int idx, int open)
{
	for (int y = 0; y < g_mh; y++)
		for (int x = 0; x < g_mw; x++)
			if (g_k[y][x] == K_GATE && g_trig[y][x] == idx)
			{
				if (!open && (mon_at (x, y) >= 0 || (x == g_px && y == g_py))) continue;
				g_otgt[y][x] = open ? 1.0f : 0.0f;
			}
}

static void act (void)
{
	if (g_anim) { g_latch |= IN_ACT; return; }
	if (pick_up ()) return;
	int fx = g_px + dir_dx[g_dir], fy = g_py + dir_dy[g_dir];
	if (fx < 0 || fy < 0 || fx >= g_mw || fy >= g_mh) return;
	int k = g_k[fy][fx], dc = g_dc[fy][fx];
	if (k == K_WALL && (dc == DC_LEVER_UP || dc == DC_LEVER_DN))
	{
		int up = dc == DC_LEVER_UP;
		g_dc[fy][fx] = up ? DC_LEVER_DN : DC_LEVER_UP;
		gate_set (g_trig[fy][fx], up);
		sfx_lever ();
		say (up ? "Le levier s'abaisse dans un grincement. Une grille se lève au loin." : "Le levier remonte. Une grille retombe au loin.");
		g_vdirty = 1;
		return;
	}
	if (k == K_WALL && dc == DC_FOUNT)
	{
		for (int i = 0; i < 4; i++)
			if (alive (i))
			{
				g_ch[i].hp += g_ch[i].hpmax * 2 / 5;
				if (g_ch[i].hp > g_ch[i].hpmax) g_ch[i].hp = g_ch[i].hpmax;
				g_ch[i].mp += g_ch[i].mpmax * 2 / 5;
				if (g_ch[i].mp > g_ch[i].mpmax) g_ch[i].mp = g_ch[i].mpmax;
			}
		say ("Le groupe boit l'eau glacée de la fontaine : les forces reviennent.");
		sfx_heal ();
		return;
	}
	if (k == K_SECRET)
	{
		g_k[fy][fx] = K_FLOOR;
		g_dc[fy][fx] = 0;
		say ("Le mur fendu cède sous la poussée : un passage secret !");
		gs_note (70, 400, AKW_NOISE, 90);
		compute_light ();
		g_vdirty = 1;
		return;
	}
	if (k == K_DOOR)
	{
		if (g_otgt[fy][fx] > 0.5f)
		{
			if (mon_at (fx, fy) >= 0) { say ("Quelque chose bloque la porte."); return; }
			g_otgt[fy][fx] = 0;
		}
		else g_otgt[fy][fx] = 1;
		sfx_door ();
		return;
	}
	if (k == K_LOCK1 || k == K_LOCK2 || k == K_LOCK3)
	{
		int key = IT_KEY1 + (k - K_LOCK1);
		static const char *const lock[3] = { "de fer", "d'or", "rouge" };
		if (g_inv[key] > 0)
		{
			g_inv[key]--;
			g_k[fy][fx] = K_DOOR;
			g_otgt[fy][fx] = 1;
			sfx_unlock ();
			sfx_door ();
			char b[160];
			snprintf (b, sizeof b, gf_tr ("La clé %s tourne dans la serrure."), gf_tr (lock[k - K_LOCK1]));
			say (b);
		}
		else
		{
			char b[160];
			snprintf (b, sizeof b, gf_tr ("Cette porte est fermée à clé (une serrure %s)."), gf_tr (lock[k - K_LOCK1]));
			say (b);
			sfx_bump ();
		}
		return;
	}
	if (k == K_GATE) { say ("Une grille de fer. Un mécanisme doit la lever."); return; }
}

/* l'action du heros i : frapper, soigner, lancer une boule de feu */
static void hero_action (int i)
{
	struct champ *c = &g_ch[i];
	if (!alive (i) || c->cd > 0 || g_fade) return;
	if (g_rest) g_rest = 0;
	int fx = g_px + dir_dx[g_dir], fy = g_py + dir_dy[g_dir];
	if (i <= 1)
	{
		int m = mon_at (fx, fy);
		c->cd = c->cdmax;
		if (m < 0) { sfx_swing (); c->cd = c->cdmax / 2; return; }
		int dmg = rrange (c->dmin, c->dmax);
		if (rnd (10) == 0) dmg = dmg * 2;			/* un coup heureux */
		mon_hurt (m, dmg);
		ga_burst (VX + VW / 2 + (i ? 30 : -30), VY + VH / 2 + 10, 0x00E83020, 14, 3, 26, 3, 1);
		c->pop = dmg; c->popt = -40;				/* (le chiffre dans la vue) */
		return;
	}
	if (i == 2)
	{
		int best = -1;
		float bf = 1;
		for (int j = 0; j < 4; j++)
			if (alive (j) && (float) g_ch[j].hp / (float) g_ch[j].hpmax < bf) { bf = (float) g_ch[j].hp / (float) g_ch[j].hpmax; best = j; }
		if (best < 0) { say ("Personne n'a besoin de soins."); c->cd = 20; return; }
		if (c->mp < MANA_HEAL) { sayf (gf_tr ("%s n'a plus assez de mana."), ch_name[2]); c->cd = 20; return; }
		c->mp -= MANA_HEAL;
		int h = rrange (c->dmin, c->dmax);
		g_ch[best].hp += h;
		if (g_ch[best].hp > g_ch[best].hpmax) g_ch[best].hp = g_ch[best].hpmax;
		pop (best, h, 1);
		c->cd = c->cdmax;
		sfx_heal ();
		return;
	}
	if (c->mp < MANA_FIRE) { sayf (gf_tr ("%s n'a plus assez de mana."), ch_name[3]); c->cd = 20; return; }
	c->mp -= MANA_FIRE;
	c->cd = c->cdmax;
	shoot ((float) g_px + 0.5f + (float) dir_dx[g_dir] * 0.3f, (float) g_py + 0.5f + (float) dir_dy[g_dir] * 0.3f, dir_dx[g_dir], dir_dy[g_dir], 0, rrange (c->dmin, c->dmax), 0);
	sfx_fire ();
}

static void use_potion (int t)
{
	if (g_inv[t] <= 0) { say (t == IT_HEAL ? "Plus de potion de soin." : "Plus de potion de mana."); return; }
	if (t == IT_HEAL)
	{
		int best = -1;
		float bf = 1;
		for (int j = 0; j < 4; j++)
			if (alive (j) && (float) g_ch[j].hp / (float) g_ch[j].hpmax < bf) { bf = (float) g_ch[j].hp / (float) g_ch[j].hpmax; best = j; }
		if (best < 0) { say ("Personne n'a besoin de soins."); return; }
		g_inv[t]--;
		for (int j = 0; j < 4; j++)
			if (alive (j)) { int h = g_ch[j].hpmax * (j == best ? 3 : 1) / 5; g_ch[j].hp += h; if (g_ch[j].hp > g_ch[j].hpmax) g_ch[j].hp = g_ch[j].hpmax; pop (j, h, 1); }
		say ("Le groupe partage une potion de soin.");
	}
	else
	{
		g_inv[t]--;
		for (int j = 2; j < 4; j++) { g_ch[j].mp += g_ch[j].mpmax / 2; if (g_ch[j].mp > g_ch[j].mpmax) g_ch[j].mp = g_ch[j].mpmax; }
		say ("Ilse et Orsolo boivent une potion de mana.");
	}
	sfx_heal ();
}

static void toggle_rest (void)
{
	if (g_rest) { g_rest = 0; return; }
	for (int i = 0; i < g_nmon; i++)
		if (g_mon[i].alive && !g_mon[i].dying && (g_mon[i].aggro || g_dist[g_mon[i].y][g_mon[i].x] <= 4))
		{
			say ("Impossible de dormir : des ennemis rôdent tout près.");
			return;
		}
	g_rest = 1;
	g_vdirty = 1;
}

/* ---- la sauvegarde -------------------------------------------------------------------------------------------- */
#define SAVE_DIR	"HOME:/undervault"
#define SAVE_FILE	"HOME:/undervault/save.txt"

struct snap { int level, xp, plev, weap, kills, gems; unsigned long time; struct champ ch[4]; int inv[IT_N]; };
static struct snap g_snap;

static void snap_take (void)
{
	g_snap.level = g_level; g_snap.xp = g_xp; g_snap.plev = g_plev; g_snap.weap = g_weap;
	g_snap.kills = g_kills; g_snap.gems = g_gems_total; g_snap.time = g_time;
	memcpy (g_snap.ch, g_ch, sizeof g_ch);
	memcpy (g_snap.inv, g_inv, sizeof g_inv);
}
static void snap_restore (void)
{
	g_level = g_snap.level; g_xp = g_snap.xp; g_plev = g_snap.plev; g_weap = g_snap.weap;
	g_kills = g_snap.kills; g_gems_total = g_snap.gems; g_time = g_snap.time;
	memcpy (g_ch, g_snap.ch, sizeof g_ch);
	memcpy (g_inv, g_snap.inv, sizeof g_inv);
}

static void save_write (void)
{
	char b[1024];
	int n = snprintf (b, sizeof b, "undervault 1\nlevel %d\nxp %d %d\nweap %d\nstats %d %d %lu\ninv", g_snap.level, g_snap.xp, g_snap.plev,
			  g_snap.weap, g_snap.kills, g_snap.gems, g_snap.time);
	for (int i = 0; i < IT_N; i++) n += snprintf (b + n, sizeof b - (size_t) n, " %d", g_snap.inv[i]);
	for (int i = 0; i < 4; i++)
	{
		const struct champ *c = &g_snap.ch[i];
		n += snprintf (b + n, sizeof b - (size_t) n, "\nch %d %d %d %d %d %d %d", c->hp, c->hpmax, c->mp, c->mpmax, c->cdmax, c->dmin, c->dmax);
	}
	n += snprintf (b + n, sizeof b - (size_t) n, "\n");
	mkdir ("HOME:", 0755);
	mkdir (SAVE_DIR, 0755);
	int fd = open (SAVE_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (fd < 0) return;
	if (write (fd, b, (size_t) n) != n) { }
	close (fd);
}

static int save_read (void)
{
	char b[1024];
	int fd = open (SAVE_FILE, O_RDONLY);
	if (fd < 0) return 0;
	long n = read (fd, b, sizeof b - 1);
	close (fd);
	if (n <= 0) return 0;
	b[n] = 0;
	struct snap s;
	memset (&s, 0, sizeof s);
	char *p = b;
	if (strncmp (p, "undervault 1", 12)) return 0;
	int ch = 0;
	while ((p = strchr (p, '\n')) != 0)
	{
		p++;
		if (!strncmp (p, "level ", 6)) s.level = atoi (p + 6);
		else if (!strncmp (p, "xp ", 3)) sscanf (p + 3, "%d %d", &s.xp, &s.plev);
		else if (!strncmp (p, "weap ", 5)) s.weap = atoi (p + 5);
		else if (!strncmp (p, "stats ", 6)) sscanf (p + 6, "%d %d %lu", &s.kills, &s.gems, &s.time);
		else if (!strncmp (p, "inv", 3))
		{
			char *q = p + 3;
			for (int i = 0; i < IT_N; i++) s.inv[i] = (int) strtol (q, &q, 10);
		}
		else if (!strncmp (p, "ch ", 3) && ch < 4)
		{
			struct champ *c = &s.ch[ch++];
			sscanf (p + 3, "%d %d %d %d %d %d %d", &c->hp, &c->hpmax, &c->mp, &c->mpmax, &c->cdmax, &c->dmin, &c->dmax);
		}
	}
	if (ch != 4 || s.level < 0 || s.level >= NLEVELS || s.plev < 1) return 0;
	g_snap = s;
	return 1;
}

/* ---- les etats ------------------------------------------------------------------------------------------------ */
static void start_level (int n, int fresh)
{
	g_level = n;
	load_level (n);
	if (fresh)
	{						/* les heros tombes se relevent a l'arrivee */
		for (int i = 0; i < 4; i++)
			if (!alive (i)) { g_ch[i].hp = g_ch[i].hpmax / 3; sayf (gf_tr ("%s se relève, affaibli."), ch_name[i]); }
		snap_take ();
		save_write ();
		g_has_save = 1;
		g_save_level = n;
	}
	for (int i = 0; i < 4; i++) { g_ch[i].cd = 0; g_ch[i].flash = 0; g_ch[i].popt = 0; }
	g_state = GS_PLAY;
	gp_bx = VX + VW - 32;				/* (le bouton || : dans la vue ; pas sur le titre) */
	g_banner = 200;
	g_rest = 0;
	g_map = 0;
	g_hurt = 0;
	g_latch = 0;
	ga_parts_clear ();
	compute_dist ();
	gf_still = 0;
	g_vdirty = 1;
}

static void new_game (void)
{
	party_new ();
	for (int i = 0; i < NMSG; i++) g_msgt[i] = 0;
	start_level (0, 1);
	say ("Le groupe descend dans les souterrains d'Undervault. Quelque part en bas, la Braise attend.");
}

static void continue_game (void)
{
	if (!save_read ()) { new_game (); return; }
	snap_restore ();
	for (int i = 0; i < NMSG; i++) g_msgt[i] = 0;
	start_level (g_level, 0);
}

static void goto_title (void)
{
	g_state = GS_TITLE;
	g_has_save = save_read ();
	g_save_level = g_has_save ? g_snap.level : 0;
	g_tsel = g_has_save ? 1 : 0;
	gp_bx = -1;
	load_level (0);
	g_px = 8; g_py = 2;				/* (le titre : la grande salle du premier niveau) */
	for (int i = 0; i < g_nmon; i++) g_mon[i].alive = g_mon[i].t == MO_SLIME;
	ga_parts_clear ();
	gf_still = 0;
}

static void boss_dead (void)
{
	say ("Vorgath s'effondre dans un torrent de cendres. La Braise vacille… et s'éteint.");
	g_fade = -150;					/* (negatif : la victoire, apres un temps) */
}

static void arrive (void)
{
	int k = g_k[g_py][g_px];
	if (k == K_PLATE && g_trig[g_py][g_px] >= 0)
	{
		gate_set (g_trig[g_py][g_px], 1);
		g_trig[g_py][g_px] = -1;
		gs_note (120, 60, AKW_SQUARE, 70);
		gs_later (100, 80, 300, AKW_NOISE, 70);
		say ("La dalle s'enfonce avec un déclic sourd. Une grille se lève au loin.");
	}
	if (k == K_STAIRS && g_level + 1 < NLEVELS)
	{
		g_fade = 1;
		sfx_stairs ();
		return;
	}
	int n = 0;
	const char *one = 0;
	for (int i = 0; i < g_nitem; i++)
		if (g_item[i].alive && g_item[i].x == g_px && g_item[i].y == g_py) { n++; one = item_name (g_item[i].t, g_item[i].arg); }
	if (n == 1)
	{
		char b[160];
		snprintf (b, sizeof b, gf_tr ("Au sol : %s (Espace pour ramasser)."), gf_tr (one));
		say (b);
	}
	else if (n > 1) say ("Plusieurs objets au sol (Espace pour ramasser).");
}

/* ---- le pas du jeu (60 fois par seconde) ---------------------------------------------------------------------- */
static unsigned held_moves (void)
{
	unsigned h = 0;
	for (int c = 0; c < 256; c++)
		if (gf_held[c] && g_kact[c]) h |= 1u << (g_kact[c] - 1);
	if (gp_now & PAD_UP) h |= IN_FWD;
	if (gp_now & PAD_DOWN) h |= IN_BACK;
	if (gp_now & PAD_LEFT) h |= IN_TL;
	if (gp_now & PAD_RIGHT) h |= IN_TR;
	if (gp_now & PAD_L) h |= IN_SL;
	if (gp_now & PAD_R) h |= IN_SR;
	return h & IN_MOVES;
}

static void do_moves (unsigned m)
{
	if (m & IN_TL) begin_move (0, 0, -1);
	else if (m & IN_TR) begin_move (0, 0, 1);
	else if (m & IN_FWD) try_step (0);
	else if (m & IN_BACK) try_step (2);
	else if (m & IN_SL) try_step (3);
	else if (m & IN_SR) try_step (1);
}

static void step_title (void)
{
	g_tang += 0.0022f;
	g_flick = 0.94f + 0.06f * sinf ((float) g_tick * 0.21f) * sinf ((float) g_tick * 0.077f);
	if ((g_tick & 7) == 0) g_fframe = (int) rnd (NFLAME);
	for (int i = 0; i < g_nmon; i++)
		if (g_mon[i].alive)
		{
			struct mon *m = &g_mon[i];
			if (m->mv > 0) m->mv--;
			if (m->think > 0) { m->think--; continue; }
			int k = (int) rnd (4), x = m->x + dir_dx[k], y = m->y + dir_dy[k];
			if (walkable (x, y) && mon_at (x, y) < 0 && !(x == g_px && y == g_py)) { m->fx = m->x; m->fy = m->y; m->x = x; m->y = y; m->mvlen = m->mv = 30; }
			m->think = 90 + (int) rnd (120);
		}
}

static void step (void)
{
	g_tick++;
	for (int i = 0; i < NMSG; i++) if (g_msgt[i] > 0) g_msgt[i]--;
	ga_parts_step ();
	if (g_state == GS_TITLE) { step_title (); return; }
	if (g_state == GS_DEAD || g_state == GS_WIN) return;
	if (g_state != GS_PLAY) return;
	g_time++;
	/* la torche vacille ; les flammes des murs */
	if ((g_tick & 3) == 0)
	{
		g_flick = 0.93f + 0.07f * sinf ((float) g_tick * 0.23f) * sinf ((float) g_tick * 0.071f) + (float) rnd (100) * 0.0004f;
		g_vdirty = 1;
	}
	if ((g_tick & 7) == 0) g_fframe = (int) rnd (NFLAME);
	if (g_banner > 0) g_banner--;
	if (g_hurt > 0) g_hurt--;
	/* la descente : l'image s'assombrit, le niveau suivant, elle s'eclaircit */
	if (g_fade > 0)
	{
		g_fade++;
		if (g_fade == 45) { start_level (g_level + 1, 1); g_fade = 46; }
		if (g_fade >= 90) g_fade = 0;
		g_vdirty = 1;
		if (g_fade > 0 && g_fade < 46) return;
	}
	if (g_fade < 0)
	{
		if (++g_fade == 0)
		{
			g_state = GS_WIN;
			gp_bx = -1;
			g_tick = 0;
			unlink (SAVE_FILE);
			g_has_save = 0;
		}
	}
	compute_dist ();
	/* le mouvement du groupe */
	if (g_bump > 0) { g_bump--; g_vdirty = 1; }
	if (g_anim > 0)
	{
		g_anim--;
		g_vdirty = 1;
		if (g_anim == 0 && g_alen == 12) arrive ();
	}
	if (g_anim == 0 && !g_fade)
	{
		unsigned m = g_latch & IN_MOVES;
		if (!m) m = held_moves ();
		g_latch &= ~IN_MOVES;
		if (m && g_rest) g_rest = 0;
		if (m) do_moves (m);
		if (!g_anim && (g_latch & IN_ACT)) { g_latch &= ~IN_ACT; act (); }
	}
	/* les heros */
	for (int i = 0; i < 4; i++)
	{
		struct champ *c = &g_ch[i];
		if (c->cd > 0) c->cd--;
		if (c->flash > 0) c->flash--;
		if (c->popt > 0) c->popt--;
		if (c->popt < 0) c->popt++;
		if (!alive (i)) continue;
		int per = g_rest ? 5 : 100;
		if (g_tick % (unsigned long) per == (unsigned long) i && c->hp < c->hpmax) c->hp++;
		int mper = g_rest ? 4 : 70;
		if (c->mpmax && g_tick % (unsigned long) mper == (unsigned long) i && c->mp < c->mpmax) c->mp++;
	}
	/* les portes */
	for (int y = 0; y < g_mh; y++)
		for (int x = 0; x < g_mw; x++)
			if (g_open[y][x] != g_otgt[y][x])
			{
				float d = g_otgt[y][x] - g_open[y][x];
				g_open[y][x] += d > 0 ? fminf (d, 1.0f / 40) : fmaxf (d, -1.0f / 30);
				g_vdirty = 1;
			}
	/* les monstres ; un monstre qui s'eveille interrompt le repos */
	for (int i = 0; i < g_nmon; i++)
		if (g_mon[i].alive)
		{
			int was = g_mon[i].aggro;
			mon_step (i);
			if (g_rest && !was && g_mon[i].aggro) { g_rest = 0; say ("Un bruit tout proche : le groupe se réveille en sursaut !"); }
		}
	proj_step ();
}

/* ---- le dessin ------------------------------------------------------------------------------------------------ */
static uint32_t g_view[VW * VH];
static uint32_t g_bg[GF_W * GF_H];

/* x, y, l, h, couleur, opacite (0..256) dans gf_dst */
static void blend_rect (long x, long y, long w, long h, uint32_t c, uint32_t a)
{
	for (long j = y < 0 ? 0 : y; j < y + h && j < GF_H; j++)
		for (long i = x < 0 ? 0 : x; i < x + w && i < GF_W; i++)
			gf_dst[j * GF_W + i] = ga_mix (gf_dst[j * GF_W + i], c, a);
}

/* un triangle plein dans gf_dst */
static void fill_tri (float ax, float ay, float bx, float by, float cx, float cy, uint32_t col)
{
	int x0 = (int) fminf (ax, fminf (bx, cx)), x1 = (int) fmaxf (ax, fmaxf (bx, cx)) + 1;
	int y0 = (int) fminf (ay, fminf (by, cy)), y1 = (int) fmaxf (ay, fmaxf (by, cy)) + 1;
	for (int y = y0; y <= y1; y++)
		for (int x = x0; x <= x1; x++)
		{
			if (x < 0 || y < 0 || x >= GF_W || y >= GF_H) continue;
			float px = (float) x + 0.5f, py = (float) y + 0.5f;
			float d1 = (px - bx) * (ay - by) - (ax - bx) * (py - by);
			float d2 = (px - cx) * (by - cy) - (bx - cx) * (py - cy);
			float d3 = (px - ax) * (cy - ay) - (cx - ax) * (py - ay);
			if (!(((d1 < 0) || (d2 < 0) || (d3 < 0)) && ((d1 > 0) || (d2 > 0) || (d3 > 0))))
				gf_dst[y * GF_W + x] = col;
		}
}

/* un arc epais (une fleche qui tourne) */
static void arc (float cx, float cy, float r, float a0, float a1, float th, uint32_t col)
{
	for (float a = a0; a <= a1; a += 0.03f)
		gf_rect ((long) (cx + cosf (a) * r - th / 2), (long) (cy + sinf (a) * r - th / 2), (long) th, (long) th, col);
}

/* ce qui se voit dans la vue : les sprites du monde */
static void add_sprites (void)
{
	for (int i = 0; i < g_nitem; i++)
	{
		const struct item *I = &g_item[i];
		if (!I->alive) continue;
		const gf_sprite_t *s = I->t == IT_WEAPON ? g_wspr[I->arg] : g_ispr[I->t];
		bb_add ((float) I->x + 0.5f + I->ox, (float) I->y + 0.5f + I->oy, 0.2f, 0.0f, s, 0, 0);
	}
	for (int i = 0; i < g_nmon; i++)
	{
		const struct mon *m = &g_mon[i];
		if (!m->alive) continue;
		const struct mtype *T = &mtypes[m->t];
		float k = m->mvlen ? (float) m->mv / (float) m->mvlen : 0;
		float x = (float) m->x + ((float) m->fx - (float) m->x) * k + 0.5f, y = (float) m->y + ((float) m->fy - (float) m->y) * k + 0.5f;
		float size = T->size, z = 0;
		float bob = sinf ((float) (g_tick + (unsigned long) i * 37) * (m->t == MO_SPECTRE ? 0.06f : 0.11f));
		if (m->t == MO_SLIME) size *= 1 + 0.05f * bob;
		if (m->t == MO_SPECTRE) z = 0.08f + 0.04f * bob;
		if (m->atk > 8)						/* il frappe : il avance d'un rien vers le groupe */
		{
			float ax = (float) g_px + 0.5f - x, ay = (float) g_py + 0.5f - y;
			x += ax * 0.12f; y += ay * 0.12f;
		}
		int fl = (m->flash > 0 ? SF_FLASH : 0) | (m->dying ? SF_FADE : 0);
		bb_add (x, y, size, z, g_mspr[m->t][m->atk > 0 ? 1 : 0], fl, m->dying ? (float) m->dying / 40.0f : 1);
	}
	for (int i = 0; i < MAXPROJ; i++)
	{
		const struct proj *p = &g_proj[i];
		if (!p->alive) continue;
		float s = p->alive > 1 ? 0.2f + 0.012f * (float) p->alive : 0.16f;
		bb_add (p->x, p->y, s, 0.5f - s / 2, g_pspr[p->kind], SF_GLOW, 1);
	}
}

/* la camera du groupe : entre la case de depart et celle d'arrivee, un peu en arriere de son centre */
static void party_camera (float *cx, float *cy, float *ca, float *bob)
{
	float t = g_alen ? 1.0f - (float) g_anim / (float) g_alen : 1;
	t = t * t * (3 - 2 * t);
	float x = (float) g_px + 0.5f, y = (float) g_py + 0.5f, a = g_ang;
	if (g_anim)
	{
		if (g_alen == 12) { x = g_ax + (x - g_ax) * t; y = g_ay + (y - g_ay) * t; }
		else a = g_aang + (g_ang - g_aang) * t;
	}
	*bob = g_anim && g_alen == 12 ? sinf (t * 3.14159f) * 3.0f : 0;
	if (g_bump) { float k = (float) g_bump / 10.0f; x += cosf (a) * 0.06f * k * sinf ((float) g_bump * 1.2f); y += sinf (a) * 0.06f * k * sinf ((float) g_bump * 1.2f); }
	*cx = x - cosf (a) * 0.32f;
	*cy = y - sinf (a) * 0.32f;
	*ca = a;
}

static void draw_bar (long x, long y, long w, long h, int v, int max, uint32_t c1, uint32_t c2)
{
	gf_rect (x, y, w, h, 0x00140E0C);
	if (max <= 0) return;
	long f = (long) (w - 2) * (v < 0 ? 0 : v) / max;
	for (long j = 1; j < h - 1; j++)
		gf_rect (x + 1, y + j, f, 1, ga_mix (c1, c2, (uint32_t) (j * 256 / h)));
}

static void draw_cards (void)
{
	uint32_t acc = gf_tok[TJ_ACCENT / 4] & 0xFFFFFF;
	for (int i = 0; i < 4; i++)
	{
		const struct champ *c = &g_ch[i];
		long y = 8 + i * CARD_S, x = RX;
		uint32_t line = c->flash ? 0x00E04030 : 0x005A5048;
		ga_panel (x, y, RW, CARD_H, 8, alive (i) ? 0x00302A24 : 0x00221E1C, 0x00181412, 240, line);
		ga_ablit (x + 6, y + 13, alive (i) ? g_face[i] : g_face_dead);
		ga_ablit (x + 48, y + 2, g_tch[i]);
		ga_ablit (x + 48, y + 17, g_trole[i]);
		draw_bar (x + 52, y + 36, 74, 9, c->hp, c->hpmax, 0x00E85040, 0x00902018);
		ga_num ((unsigned long) c->hp, x + 52 + 37, y + 32, g_digs, 1 | 4);
		if (c->mpmax)
		{
			draw_bar (x + 52, y + 49, 74, 9, c->mp, c->mpmax, 0x005088F0, 0x002040A0);
			ga_num ((unsigned long) c->mp, x + 52 + 37, y + 45, g_digs, 1 | 4);
		}
		/* le bouton d'action, et son temps de recharge */
		long bx = x + 131, by = y + 7;
		int ready = alive (i) && c->cd == 0;
		ga_panel (bx, by, 31, 52, 6, ready ? 0x00403A30 : 0x00242020, 0x00201C18, 250, ready ? ga_mix (acc, 0x00806A50, 128) : 0x00403830);
		ga_ablit (bx + 3, by + 13, g_emb[i]);
		if (c->cd > 0 && c->cdmax > 0)
		{
			long h = 50L * c->cd / c->cdmax;
			gf_dst = gf_frame;
			blend_rect (bx + 1, by + 1, 29, h, 0, 150);
		}
		if (!alive (i)) blend_rect (bx + 1, by + 1, 29, 50, 0, 170);
		ga_num ((unsigned long) (i + 1), bx + 27, by + 37, g_digs, 2);
		if (c->popt > 0)
		{
			long py = y + 10 - (50 - c->popt) / 3;
			ga_num ((unsigned long) c->pop, x + 26, py, c->popc ? g_digg : g_digr, 1 | 4);
		}
	}
}

static void draw_inventory (void)
{
	static const int order[6] = { IT_HEAL, IT_MANA, IT_KEY1, IT_KEY2, IT_KEY3, IT_GEM };
	for (int i = 0; i < 6; i++)
	{
		long x = SLOT_X + i * SLOT_S, y = BY;
		int n = g_inv[order[i]];
		ga_panel (x, y, SLOT_W, SLOT_H, 8, 0x002C2622, 0x00181412, 236, n ? 0x00605448 : 0x00383028);
		if (n) ga_ablit (x + 9, y + 6, g_ispr[order[i]]);
		else ga_shadow (x + 9, y + 6, g_ispr[order[i]]);
		if (n) ga_num ((unsigned long) n, x + SLOT_W - 6, y + 40, g_dig, 2 | 4);
		ga_ablit_c (x + SLOT_W / 2, y + SLOT_H - 20, g_tkeys[i]);
	}
}

static void draw_pad (void)
{
	for (int r = 0; r < 2; r++)
		for (int c = 0; c < 3; c++)
		{
			long x = ARW_X + c * (PAD_BW + 2), y = ARW_Y + r * (PAD_BH + 4);
			ga_panel (x, y, PAD_BW, PAD_BH, 7, 0x00383028, 0x001E1A16, 240, 0x00605448);
			float cx = (float) x + PAD_BW / 2.0f, cy = (float) y + PAD_BH / 2.0f;
			uint32_t col = 0x00E8DCC8;
			gf_dst = gf_frame;
			if (r == 0 && c == 1) fill_tri (cx, cy - 9, cx - 8, cy + 6, cx + 8, cy + 6, col);
			if (r == 1 && c == 1) fill_tri (cx, cy + 9, cx - 8, cy - 6, cx + 8, cy - 6, col);
			if (r == 1 && c == 0) fill_tri (cx - 10, cy, cx + 5, cy - 8, cx + 5, cy + 8, col);
			if (r == 1 && c == 2) fill_tri (cx + 10, cy, cx - 5, cy - 8, cx - 5, cy + 8, col);
			if (r == 0 && c == 0) { arc (cx + 2, cy + 3, 7, 3.14159f, 4.71f + 0.9f, 3, col); fill_tri (cx - 11, cy + 1, cx - 1, cy + 1, cx - 5, cy + 8, col); }
			if (r == 0 && c == 2) { arc (cx - 2, cy + 3, 7, 3.9f, 6.2832f, 3, col); fill_tri (cx + 11, cy + 1, cx + 1, cy + 1, cx + 5, cy + 8, col); }
		}
}

static uint32_t cell_color (int x, int y)
{
	int k = g_k[y][x];
	if (k == K_WALL || k == K_SECRET) return g_dc[y][x] == DC_TORCH ? 0x00C08040 : g_dc[y][x] == DC_FOUNT ? 0x004A8AC8 :
		(g_dc[y][x] == DC_LEVER_UP || g_dc[y][x] == DC_LEVER_DN) ? 0x00C04030 : 0x00807870;
	if (k == K_STAIRS) return 0x00F0C850;
	if (k == K_GATE) return g_open[y][x] > 0.9f ? 0x00403C38 : 0x00788090;
	if (k == K_DOOR) return g_open[y][x] > 0.9f ? 0x00705030 : 0x00A87040;
	if (k == K_LOCK1 || k == K_LOCK2 || k == K_LOCK3) return key_col[k - K_LOCK1];
	if (k == K_PLATE) return 0x00585048;
	return 0x00403C38;
}

/* la carte : cellules de cs points, (ox, oy) le coin de la case (x0, y0) ; clip : le rectangle */
static void draw_map_cells (long ox, long oy, int cs, int x0, int y0, int nx, int ny)
{
	for (int j = 0; j < ny; j++)
		for (int i = 0; i < nx; i++)
		{
			int x = x0 + i, y = y0 + j;
			if (x < 0 || y < 0 || x >= g_mw || y >= g_mh || !g_seen[y][x]) continue;
			long px = ox + i * cs, py = oy + j * cs;
			gf_rect (px, py, cs - (g_k[y][x] == K_WALL ? 0 : 1), cs - (g_k[y][x] == K_WALL ? 0 : 1), cell_color (x, y));
		}
	for (int i = 0; i < g_nitem; i++)
	{
		const struct item *I = &g_item[i];
		int x = I->x - x0, y = I->y - y0;
		if (!I->alive || !g_seen[I->y][I->x] || x < 0 || y < 0 || x >= nx || y >= ny) continue;
		gf_rect (ox + x * cs + cs / 2 - 1, oy + y * cs + cs / 2 - 1, 3, 3, I->t == IT_NOTE ? 0x00E8D8A8 : 0x0060E0F0);
	}
	for (int i = 0; i < g_nmon; i++)
	{
		const struct mon *m = &g_mon[i];
		int x = m->x - x0, y = m->y - y0;
		if (!m->alive || m->dying || x < 0 || y < 0 || x >= nx || y >= ny) continue;
		if (!g_seen[m->y][m->x] || abs (m->x - g_px) + abs (m->y - g_py) > 5 || !los (g_px, g_py, m->x, m->y)) continue;
		gf_rect (ox + x * cs + cs / 2 - 2, oy + y * cs + cs / 2 - 2, 4, 4, 0x00F04030);
	}
	/* le groupe : une fleche */
	float cx = (float) (ox + (g_px - x0) * cs) + (float) cs / 2, cy = (float) (oy + (g_py - y0) * cs) + (float) cs / 2;
	float r = (float) cs * 0.55f + 1, fx = (float) dir_dx[g_dir], fy = (float) dir_dy[g_dir];
	fill_tri (cx + fx * r, cy + fy * r, cx - fx * r * 0.7f - fy * r * 0.7f, cy - fy * r * 0.7f + fx * r * 0.7f,
		  cx - fx * r * 0.7f + fy * r * 0.7f, cy - fy * r * 0.7f - fx * r * 0.7f, gf_tok[TJ_ACCENT / 4] | 0x00404040);
}

static void draw_minimap (void)
{
	ga_panel (MMX, MMY, MMW, MMH, 8, 0x00201C18, 0x00141210, 245, 0x005A5048);
	int cs = 8, nx = (MMW - 8) / cs, ny = (MMH - 8) / cs;
	draw_map_cells (MMX + 4 + ((MMW - 8) - nx * cs) / 2, MMY + 4 + ((MMH - 8) - ny * cs) / 2, cs, g_px - nx / 2, g_py - ny / 2, nx, ny);
	ga_ablit (MMX + MMW - 44, MMY + 2, g_tlv);
	ga_num ((unsigned long) g_plev, MMX + MMW - 10, MMY + 1, g_digs, 2 | 4);
}

static void draw_bigmap (void)
{
	blend_rect (VX, VY, VW, VH, 0x00100C0A, 225);
	int cs = (VW - 20) / g_mw;
	if ((VH - 50) / g_mh < cs) cs = (VH - 50) / g_mh;
	long ox = VX + (VW - cs * g_mw) / 2, oy = VY + 34 + (VH - 44 - cs * g_mh) / 2;
	draw_map_cells (ox, oy, cs, 0, 0, g_mw, g_mh);
	ga_ablit (VX + 12, VY + 8, g_tx[TX_MAPT]);
	ga_ablit (VX + 12 + (long) g_tx[TX_MAPT][0] + 6, VY + 8, g_tname[g_level]);
	ga_ablit (VX + VW - (long) g_tx[TX_MAPH][0] - 44, VY + 12, g_tx[TX_MAPH]);
}

static void draw_messages (void)
{
	long y = VY + VH - 26;
	int shown = 0;
	for (int k = 0; k < NMSG && shown < 4; k++)
	{
		int i = (g_msghead - 1 - k + 2 * NMSG) % NMSG;
		if (g_msgt[i] <= 0 || !g_msg[i]) continue;
		const gf_sprite_t *s = g_msg[i];
		blend_rect (VX, y - 1, VW, 22, 0, 130);
		ga_shadow (VX + 11, y + 2, s);
		ga_ablit (VX + 10, y + 1, s);
		y -= 22;
		shown++;
	}
}

/* une bordure rouge : le groupe est touche */
static void draw_hurt (void)
{
	uint32_t a = (uint32_t) g_hurt * 12;
	for (int b = 0; b < 10; b++)
	{
		uint32_t k = a * (uint32_t) (10 - b) / 10;
		blend_rect (VX + b, VY + b, VW - 2 * b, 1, 0x00C01010, k);
		blend_rect (VX + b, VY + VH - 1 - b, VW - 2 * b, 1, 0x00C01010, k);
		blend_rect (VX + b, VY + b, 1, VH - 2 * b, 0x00C01010, k);
		blend_rect (VX + VW - 1 - b, VY + b, 1, VH - 2 * b, 0x00C01010, k);
	}
}

static void darken (long x, long y, long w, long h, uint32_t k)	/* k : 0..256, ce qui reste */
{
	for (long j = y; j < y + h; j++)
	{
		uint32_t *r = gf_frame + j * GF_W;
		for (long i = x; i < x + w; i++)
		{
			uint32_t v = r[i];
			r[i] = ((((v & 0xFF00FF) * k) >> 8) & 0xFF00FF) | ((((v & 0xFF00) * k) >> 8) & 0xFF00);
		}
	}
}

static void draw_play (void)
{
	gf_dst = gf_frame;
	memcpy (gf_frame, g_bg, sizeof g_bg);
	if (g_vdirty)
	{
		float cx, cy, ca, bob;
		party_camera (&cx, &cy, &ca, &bob);
		render_view (g_view, VW, VH, VW, cx, cy, ca, bob);
		g_vdirty = 0;
	}
	for (int y = 0; y < VH; y++)
		memcpy (gf_frame + (VY + y) * GF_W + VX, g_view + y * VW, VW * 4);
	gf_dst = gf_frame;
	ga_parts_draw ();
	/* le coup porte : le chiffre monte au milieu de la vue */
	for (int i = 0; i < 2; i++)
		if (g_ch[i].popt < 0)
		{
			long t = -g_ch[i].popt;
			ga_num ((unsigned long) g_ch[i].pop, VX + VW / 2 + (i ? 40 : -40), VY + 70 + t, g_digb, 1 | 4);
		}
	if (g_rest)
	{
		darken (VX, VY, VW, VH, 110);
		ga_show (g_tx[TX_REST], VX + VW / 2, VY + VH / 2 - 10);
	}
	if (g_map) draw_bigmap ();
	draw_messages ();
	if (g_banner > 0 && !g_map)
	{
		const gf_sprite_t *s = g_tnameb[g_level];
		long y = VY + 24;
		if (g_banner > 30 || (g_banner & 2)) ga_show (s, VX + VW / 2, y);
	}
	if (g_hurt) draw_hurt ();
	draw_cards ();
	draw_inventory ();
	draw_pad ();
	draw_minimap ();
	if (g_fade > 0)
	{
		int f = g_fade < 46 ? g_fade * 256 / 45 : (90 - g_fade) * 256 / 44;
		darken (0, 0, GF_W, GF_H, (uint32_t) (256 - clampi (f, 0, 256)));
	}
}

static void draw_title (void)
{
	gf_dst = gf_frame;
	float a = g_tang;
	float cx = 9.0f + cosf (a * 0.7f) * 0.6f, cy = 3.0f + sinf (a * 0.9f) * 0.5f;
	g_ndl = 0;
	render_view (gf_frame, GF_W, GF_H, GF_W, cx, cy, a * 1.3f, 0);
	darken (0, 0, GF_W, GF_H, 150);
	ga_panel (GF_W / 2 - 220, 40, 440, 300, 22, 0x00201814, 0x000C0A08, 170, 0x00604C38);
	ga_show (g_tx[TX_TITLE], GF_W / 2, 58);
	ga_ablit_c (GF_W / 2, 128, g_tx[TX_SUB]);
	int n = 0;
	static const int ids[3] = { TX_NEW, TX_CONT, TX_QUIT };
	for (int i = 0; i < 3; i++)
	{
		if (i == 1 && !g_has_save) continue;
		long y = 170 + n * 46;
		int on = g_tsel == i;
		uint32_t acc = gf_tok[TJ_ACCENT / 4] & 0xFFFFFF;
		ga_panel (GF_W / 2 - 130, y, 260, 38, 19, on ? ga_mix (acc, 0x00D08040, 140) : 0x00302820, on ? ga_mix (acc, 0x00703010, 140) : 0x00201A14, 240, on ? 0x00FFE0B0 : 0x00504030);
		const gf_sprite_t *s = g_tx[ids[i] + (on ? 3 : 0)];
		if (i == 1)
		{
			long w = (long) s[0] + 8 + (long) g_tname[g_save_level][0];
			ga_ablit (GF_W / 2 - w / 2, y + 8, s);
			ga_ablit (GF_W / 2 - w / 2 + (long) s[0] + 8, y + 11, g_tname[g_save_level]);
		}
		else ga_show (s, GF_W / 2, y + 8);
		n++;
	}
	ga_ablit_c (GF_W / 2, GF_H - 30, g_tx[TX_HINT]);
	gf_dst = gf_frame;
	ga_parts_draw ();
}

static void draw_dead (void)
{
	draw_play ();
	uint32_t k = g_tick < 60 ? (uint32_t) (256 - g_tick * 2) : 136;
	darken (0, 0, GF_W, GF_H, k);
	blend_rect (0, GF_H / 2 - 60, GF_W, 120, 0x00200404, 160);
	ga_show (g_tx[TX_DEAD], GF_W / 2, GF_H / 2 - 40);
	if (g_tick > 60) ga_ablit_c (GF_W / 2, GF_H / 2 + 16, g_tx[TX_DEAD2]);
}

static void draw_win (void)
{
	draw_play ();
	darken (0, 0, GF_W, GF_H, 90);
	ga_panel (GF_W / 2 - 240, 60, 480, 270, 22, 0x00302418, 0x00140E0A, 236, 0x00A08050);
	ga_show (g_tx[TX_WIN], GF_W / 2, 80);
	ga_ablit_c (GF_W / 2, 140, g_tx[TX_WIN2]);
	unsigned long sec = g_time / 60;
	unsigned long v[4] = { sec / 60, (unsigned long) g_kills, (unsigned long) g_gems_total, (unsigned long) g_plev };
	for (int i = 0; i < 4; i++)
	{
		long y = 182 + i * 26;
		ga_ablit (GF_W / 2 - 150, y, g_tstat[i]);
		ga_num (v[i], GF_W / 2 + 150, y, g_dig, 2 | 4);
	}
	if (g_tick > 90) ga_ablit_c (GF_W / 2, 300, g_tx[TX_AGAIN]);
}

static void draw (void)
{
	if (g_state == GS_TITLE) draw_title ();
	else if (g_state == GS_DEAD) draw_dead ();
	else if (g_state == GS_WIN) draw_win ();
	else draw_play ();
}

/* le fond du tableau de bord : fait une fois */
static void make_bg (void)
{
	gf_dst = g_bg;
	for (int y = 0; y < GF_H; y++)
		for (int x = 0; x < GF_W; x++)
		{
			float n = vnoise ((float) x / 9, (float) y / 9, 1000, 3) * 0.6f + vnoise ((float) x / 3, (float) y / 3, 1000, 4) * 0.4f;
			g_bg[y * GF_W + x] = cmul (0x2A2420, 0.55f + 0.5f * n, 0);
		}
	ga_panel (VX - 4, VY - 4, VW + 8, VH + 8, 6, 0x00483E34, 0x00282018, 256, 0x00786858);
	ga_panel (VX - 1, VY - 1, VW + 2, VH + 2, 2, 0, 0, 256, 0x00140E0A);
	gf_dst = gf_frame;
}

/* ---- les evenements ------------------------------------------------------------------------------------------ */
enum { ID_NEW = 1, ID_MAP, ID_PAUSE, ID_SOUND, ID_QUIT };
static const char s_menus[] = "MPartie\nI1\tNouvelle partie\tCtrl+N\nI2\tCarte\tM\nI3\tPause\tP\nI4c\tSon\t\n-\nI5\tQuitter\n";

static long game_pause (void)
{
	if (g_state != GS_PLAY) return 0;
	g_prev = g_state;
	g_state = GS_PAUSE;
	gf_still = 1;
	gf_redraw = 1;
	return 1;
}

static void game_resume (void)
{
	if (g_state != GS_PAUSE) return;
	g_state = g_prev;
	gf_still = 0;
	gf_redraw = 1;
	g_latch = 0;
}

/* « Recommencer » du menu de pause : le niveau, depuis son debut */
static void game_new (void)
{
	if (g_state == GS_TITLE) return;
	snap_restore ();
	start_level (g_level, 0);
}

static void do_menu (long id)
{
	if (id == ID_QUIT) gf_quit = 1;
	else if (id == ID_NEW) { if (gp_on) gp_close (); new_game (); }
	else if (id == ID_MAP && g_state == GS_PLAY) g_map ^= 1;
	else if (id == ID_PAUSE) gp_open ();
	else if (id == ID_SOUND) ui_menu_state (ID_SOUND, gs_toggle () ? UMS_CHECKED : 0);
}

static void title_choose (void)
{
	if (g_tsel == 0) new_game ();
	else if (g_tsel == 1) continue_game ();
	else gf_quit = 1;
}

static void title_move (int d)
{
	do g_tsel = (g_tsel + d + 3) % 3;
	while (g_tsel == 1 && !g_has_save);
	gs_note (660, 30, AKW_SINE, 50);
}

static void any_key_screens (void)
{
	if (g_state == GS_DEAD && g_tick > 60) { snap_restore (); start_level (g_level, 0); say ("Le groupe reprend la descente."); }
	else if (g_state == GS_WIN && g_tick > 90) goto_title ();
}

#define K_RIGHT		0x4F
#define K_LEFT		0x50
#define K_DOWN		0x51
#define K_UP		0x52
#define K_ENTER		0x28
#define K_SPACE		0x2C
#define K_TAB		0x2B

static void key_down (uint32_t code, unsigned ch)
{
	if (g_state == GS_TITLE)
	{
		if (code == K_UP) title_move (-1);
		else if (code == K_DOWN) title_move (1);
		else if (code == K_ENTER || code == K_SPACE) title_choose ();
		return;
	}
	if (g_state == GS_DEAD || g_state == GS_WIN) { if (code == K_ENTER || code == K_SPACE) any_key_screens (); return; }
	if (g_state != GS_PLAY) return;
	if (g_rest && code != K_TAB) { g_rest = 0; return; }
	unsigned in = 0;
	if (code == K_UP || ch == 'z' || ch == 'w') in = IN_FWD;
	else if (code == K_DOWN || ch == 's') in = IN_BACK;
	else if (code == K_LEFT) in = IN_TL;
	else if (code == K_RIGHT) in = IN_TR;
	else if (ch == 'q') in = IN_SL;
	else if (ch == 'd') in = IN_SR;
	if (in)
	{
		if (g_map) g_map = 0;
		g_latch |= in;
		for (int b = 0; b < 8; b++) if (in == 1u << b) g_kact[code & 255] = (unsigned char) (b + 1);
		return;
	}
	if (code == K_SPACE || code == K_ENTER || ch == 'e') { act (); return; }
	if (code >= 0x1E && code <= 0x21) { hero_action ((int) code - 0x1E); return; }	/* 1..4 (par la place : AZERTY aussi) */
	if (code >= 0x59 && code <= 0x5C) { hero_action ((int) code - 0x59); return; }	/* le pave numerique */
	if (ch == 'h') use_potion (IT_HEAL);
	else if (ch == 'j') use_potion (IT_MANA);
	else if (ch == 'm' || code == K_TAB) g_map ^= 1;
	else if (ch == 'r') toggle_rest ();
	else if (ch == 'p') gp_open ();
}

static void on_pad (void)
{
	unsigned long n = gp_new;
	if (g_state == GS_TITLE)
	{
		if (n & PAD_UP) title_move (-1);
		if (n & PAD_DOWN) title_move (1);
		if (n & PAD_A) title_choose ();
		return;
	}
	if (g_state == GS_DEAD || g_state == GS_WIN) { if (n & (PAD_A | PAD_B)) any_key_screens (); return; }
	if (g_state != GS_PLAY) return;
	if (n && g_rest) { g_rest = 0; return; }
	if (n & PAD_UP) g_latch |= IN_FWD;
	if (n & PAD_DOWN) g_latch |= IN_BACK;
	if (n & PAD_LEFT) g_latch |= IN_TL;
	if (n & PAD_RIGHT) g_latch |= IN_TR;
	if (n & PAD_L) g_latch |= IN_SL;
	if (n & PAD_R) g_latch |= IN_SR;
	if (n & PAD_A) act ();
	if (n & PAD_B) { hero_action (0); hero_action (1); }
	if (n & PAD_X) hero_action (2);
	if (n & PAD_Y) hero_action (3);
	if (n & PAD_SELECT) g_map ^= 1;
}

static int in_rect (long x, long y, long rx, long ry, long rw, long rh) { return x >= rx && y >= ry && x < rx + rw && y < ry + rh; }

static void click (long x, long y)
{
	if (g_state == GS_TITLE)
	{
		int n = 0;
		for (int i = 0; i < 3; i++)
		{
			if (i == 1 && !g_has_save) continue;
			if (in_rect (x, y, GF_W / 2 - 130, 170 + n * 46, 260, 38)) { g_tsel = i; title_choose (); return; }
			n++;
		}
		return;
	}
	if (g_state == GS_DEAD || g_state == GS_WIN) { any_key_screens (); return; }
	if (g_state != GS_PLAY) return;
	if (g_rest) { g_rest = 0; return; }
	if (g_map && in_rect (x, y, VX, VY, VW, VH)) { g_map = 0; return; }
	for (int i = 0; i < 4; i++)
		if (in_rect (x, y, RX, 8 + i * CARD_S, RW, CARD_H)) { hero_action (i); return; }
	if (in_rect (x, y, SLOT_X, BY, SLOT_S, SLOT_H)) { use_potion (IT_HEAL); return; }
	if (in_rect (x, y, SLOT_X + SLOT_S, BY, SLOT_S, SLOT_H)) { use_potion (IT_MANA); return; }
	if (in_rect (x, y, MMX, MMY, MMW, MMH)) { g_map ^= 1; return; }
	for (int r = 0; r < 2; r++)
		for (int c = 0; c < 3; c++)
			if (in_rect (x, y, ARW_X + c * (PAD_BW + 2), ARW_Y + r * (PAD_BH + 4), PAD_BW, PAD_BH))
			{
				static const unsigned m[2][3] = { { IN_TL, IN_FWD, IN_TR }, { IN_SL, IN_BACK, IN_SR } };
				g_latch |= m[r][c];
				return;
			}
	if (in_rect (x, y, VX, VY, VW, VH)) act ();		/* la vue : agir sur ce qui est devant (ou a ses pieds) */
}

static void on_event (long t)
{
	if (gp_event (t)) return;
	if (t == WEV_PAD) on_pad ();
	else if (t == WEV_MENU) do_menu ((uint32_t) GF_EV (EV_CODE));
	else if (t == WEV_KEY)
	{
		if (!GF_EV (EV_KIND)) return;
		long id = ui_menu_key (0);
		if (id >= 0) { do_menu (id); return; }
		key_down ((uint32_t) GF_EV (EV_CODE), ((uint32_t) GF_EV (EV_CHAR) | 0x20) & 0xFF);
	}
	else if (t == WEV_MOUSE)
	{
		long mx, my;
		gf_mouse (&mx, &my);
		if (GF_EV (EV_KIND) != 1 || !(GF_EV (EV_CODE) & 1)) return;
		click (mx, my);
	}
}

/* ---- les textes ----------------------------------------------------------------------------------------------- */
static void gen_texts (void)
{
	ga_texts (s_tx, g_tx, TX_N_);
	for (int i = 0; i < NLEVELS; i++)
	{
		g_tname[i] = ga_text (levels[i].name, 14, (long) ui.font, 0x00E8D8B8, 0x00C0A880);
		g_tnameb[i] = ga_text (levels[i].name, 26, (long) ui.font_b, 0x00FFF4D8, 0x00E8B870);
	}
	for (int i = 0; i < 4; i++)
	{
		g_tch[i] = ga_text (ch_name[i], 14, (long) ui.font_b, 0x00FFF4E0, 0x00E0D0B0);
		g_trole[i] = ga_text (ch_role[i], 11, (long) ui.font, 0x00A89C88, 0x00908470);
	}
	static const char *const keys[6] = { "H", "J", "fer", "or", "rouge", "gemmes" };
	for (int i = 0; i < 6; i++) g_tkeys[i] = ga_text (keys[i], 11, (long) ui.font, 0x00A89C88, 0x00908470);
	static const char *const st[4] = { "Minutes de jeu", "Monstres vaincus", "Gemmes trouvées", "Niveau du groupe" };
	for (int i = 0; i < 4; i++) g_tstat[i] = ga_text (st[i], 16, (long) ui.font, 0x00E8DCC8, 0x00C8BCA8);
	g_tlv = ga_text ("niv.", 11, (long) ui.font, 0x00A89C88, 0x00908470);
	ga_digits (g_dig, 15, (long) ui.font_b, 0x00FFFFFF, 0x00E0D8C8);
	ga_digits (g_digs, 11, (long) ui.font_b, 0x00FFFFFF, 0x00E8E0D0);
	ga_digits (g_digr, 18, (long) ui.font_b, 0x00FF8070, 0x00E03020);
	ga_digits (g_digg, 18, (long) ui.font_b, 0x0090FF90, 0x0030C040);
	ga_digits (g_digb, 28, (long) ui.font_b, 0x00FFF0B0, 0x00F09030);
}

static int init_all (void)
{
	if (gf_open ("Undervault") < 0) return 0;
	ui_menu ((long) s_menus);
	ui_menu_state (ID_SOUND, UMS_CHECKED);
	gs_open ();
	g_msgbuf = (char *) malloc ((size_t) NMSG * MSG_BYTES);
	if (!g_msgbuf || !ga_init (BANK)) return 0;
	gen_art ();
	gp_init (game_pause, game_resume, game_new, VX + VW - 32, VY + 4, on_pad);
	ui_canvas_begin (gf_cv);
	gen_texts ();
	ui_canvas_end ();
	make_bg ();
	goto_title ();
	return 1;
}

#ifndef UNDERVAULT_NO_MAIN
int main (void)
{
	if (!init_all ()) return 0;
	gf_run (on_event, step, draw);
	gs_close ();
	return 0;
}
#endif
