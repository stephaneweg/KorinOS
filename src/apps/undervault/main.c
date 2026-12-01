/*
 * undervault -- Undervault, un jeu d'aventure en vue subjective, dans l'esprit des « dungeon crawlers » de la fin
 * des annees 80 : un groupe de quatre (Brenna la guerriere et Corvin le voleur devant, Ilse la pretresse et Orsolo
 * le mage derriere) part de Valcendre, un bourg au pied du chateau de Hautebraise, traverse la foret et la grotte,
 * entre dans le chateau et descend dans les souterrains d'Undervault eteindre la Braise que garde Vorgath
 * (docs/etude/UNDERVAULT.md). On avance case par case et l'on tourne d'un quart de tour (le mouvement glisse d'une
 * case a l'autre), en temps reel : portes, cles, leviers, dalles, murs secrets, fontaines, habitants qui parlent,
 * quetes, boutique, auberge, forge, monstres qui chassent le groupe, sorts.
 *
 * Sur le cadre des jeux en C (gamefb.h, gamedraw.h, gamepause.h, gamesound.h) : image logique de 640 x 384, mise a
 * l'echelle. Tout est genere par le programme (art.h, art_world.h), rien n'est lu ; la vue est un lancer de rayons
 * sur la grille (render.h), dehors sous un ciel ; les lieux sont dans world.h, l'histoire dans story.h. Sauvegarde
 * du monde a chaque changement de lieu et a l'auberge : HOME:/undervault/save.txt. Essai sur le PC, sans Korin :
 * tools/undervault/run.sh (images, et chaque lieu verifie).
 *
 * Clavier : Haut / Bas (ou Z, W / S) avancer, reculer ; Gauche / Droite tourner ; Q / D pas de cote ; Espace, E ou
 * A agir (parler, ramasser, ouvrir, tirer un levier, boire, lire) ; 1 a 4 l'action de chaque heros (B : les deux de
 * devant, X Ilse, Y Orsolo) ; H, J les potions ; M la carte ; L le journal ; R le repos ; P ou Echap la pause.
 * Dans un dialogue : Espace la suite, 1 a 4 les choix. Manette : la croix avance et tourne, L et R pas de cote,
 * A agir, B frapper, X soigner, Y la boule de feu, Select la carte, Start la pause.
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
#include <stdarg.h>

/* ---- la carte ------------------------------------------------------------------------------------------------- */
#define MW		32
#define MH		34
enum { K_FLOOR, K_WALL, K_DOOR, K_LOCK1, K_LOCK2, K_LOCK3, K_LOCK4, K_GATE, K_SECRET, K_STAIRS, K_PLATE, K_WATER };

static unsigned char g_k[MH][MW];		/* la nature de chaque case (K_*) */
static unsigned char g_wt[MH][MW];		/* la texture du mur (TX_*) */
static unsigned char g_ft[MH][MW];		/* la texture du sol (TX_*) */
static unsigned char g_dc[MH][MW];		/* le decor du mur (DC_*) */
static unsigned char g_seen[MH][MW];		/* vue (la carte) */
static unsigned char g_ori[MH][MW];		/* une porte : 0 son plan est y = cte (le passage va nord-sud), 1 x = cte */
static unsigned char g_exit[MH][MW];		/* un passage : son rang + 1 dans la table du lieu */
static signed char g_trig[MH][MW];		/* levier ou dalle : son rang ; grille : son rang ; -1 */
static float g_open[MH][MW], g_otgt[MH][MW];	/* une porte : ouverte de 0 a 1, et ou elle va */
static int g_mw, g_mh, g_theme;

#include "art.h"
#include "art_world.h"
#include "world.h"
#include "story.h"
#include "render.h"

/* ---- l'Abime : un etage fait par le programme (docs/etude/UNDERVAULT.md §12) ----------------------------- */
static struct area g_abyss;
static char g_abrow[32][33];
static char g_abname[64];
static int g_abyss_floor = 1, g_abyss_max;
static unsigned long g_abseed = 1;
static inline const struct area *AREA (int n) { return n == A_ABYSS ? &g_abyss : &areas[n]; }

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
#define BANK		(8u << 20)

/* ---- l'etat ---------------------------------------------------------------------------------------------------- */
enum { GS_TITLE, GS_PLAY, GS_DEAD, GS_WIN, GS_PAUSE };
static int g_state, g_prev;
static int g_area = -1;				/* le lieu ou est le groupe */
static unsigned long g_tick, g_time;		/* les images ; le temps de jeu (images) */
static int g_fade;				/* > 0 : le passage d'un lieu a l'autre ; < 0 : le temps avant l'epilogue */
static int g_next_area, g_next_ch;		/* ou mene le passage en cours */
static int g_banner;				/* le nom du lieu, affiche a l'arrivee */
static int g_hurt;				/* le bord rouge : le groupe est touche */
static int g_rest;				/* le groupe dort */
static int g_map, g_journal;			/* la carte, le journal en grand */
static int g_vdirty = 1;
static int g_kills, g_gems_total;
static int g_tsel;				/* le titre : l'entree choisie */
static int g_has_save, g_save_area;
static float g_tang;				/* le titre : la camera tourne */
static unsigned char g_flag[NFLAGS];
static int g_gold;

/* le groupe */
static int g_px, g_py, g_dir;			/* la case et le regard (0 N, 1 E, 2 S, 3 O) */
static float g_ang;				/* l'angle (continu : les quarts de tour s'ajoutent) */
static float g_ax, g_ay, g_aang;		/* le mouvement en cours : d'ou il part */
static int g_anim, g_alen;			/* images restantes, longueur */
static int g_bump;				/* le groupe bute */
static const int dir_dx[4] = { 0, 1, 0, -1 }, dir_dy[4] = { -1, 0, 1, 0 };

struct champ { int hp, hpmax, mp, mpmax, cd, cdmax, dmin, dmax, flash, pop, popt, popc, def; };
static struct champ g_ch[4];
static const char *const ch_name[4] = { "Brenna", "Corvin", "Ilse", "Orsolo" };
static const char *const ch_role[4] = { "Guerrière", "Voleur", "Prêtresse", "Mage" };
static int g_xp, g_plev;
static int g_inv[IT_ALL];
static int g_weap;				/* les armes trouvees (bits WP_*) */

#define MANA_HEAL	8
#define MANA_FIRE	6
#define MANA_PRAYER	16
#define MANA_SHIELD	20
#define MANA_FROST	7
#define MANA_RAIN	18

/* les competences : la choisie de chaque heros ; le niveau qui ouvre chacune ; les effets en cours (images) */
static int g_ab[4];
static const int ab_lv[3] = { 1, 4, 8 };
static const char *const ab_name[4][3] = {
	{ "Frappe", "Coup puissant", "Cri de guerre" }, { "Dagues", "Lame empoisonnée", "Couteaux lancés" },
	{ "Soin", "Prière", "Bouclier sacré" }, { "Boule de feu", "Trait de givre", "Pluie de feu" } };
static int g_warcry, g_shield;

/* le niveau de chaque lieu (les monstres s'y renforcent, le butin suit) et de chaque espece */
static const int area_lvl[] = { 1, 1, 2, 3, 3, 4, 5, 6, 7, 8, 8, 9, 10, 11, 12, 13, 14, 14, 16, 16, 18, 19, 21 };
static const int mon_lvl[] = { 1, 1, 2, 2, 4, 5, 7, 1, 2, 3, 3, 7, 9, 9, 9, 15, 17, 11, 21 };

/* les monstres */
struct mtype { const char *name; int hp, dmin, dmax, move, atk, xp; float size, z; int ranged, pdmg, pkind; };
static const struct mtype mtypes[MO_ALL] = {
	{ "la gelée", 18, 2, 5, 54, 80, 6, 0.50f, 0, 0, 0, 0 },
	{ "le rat géant", 12, 2, 4, 28, 50, 4, 0.42f, 0, 0, 0, 0 },
	{ "le squelette", 34, 4, 8, 40, 72, 12, 0.92f, 0, 0, 0, 0 },
	{ "l'araignée", 26, 3, 7, 26, 56, 10, 0.62f, 0, 0, 0, 0 },
	{ "le spectre", 40, 4, 7, 42, 92, 18, 0.92f, 0.08f, 1, 8, 1 },
	{ "le golem", 110, 9, 15, 62, 96, 45, 1.02f, 0, 0, 0, 0 },
	{ "Vorgath", 340, 10, 18, 46, 72, 200, 1.10f, 0, 1, 14, 0 },
	{ "le loup", 22, 3, 7, 22, 50, 8, 0.56f, 0, 0, 0, 0 },
	{ "la chauve-souris", 10, 2, 4, 18, 40, 4, 0.34f, 0.42f, 0, 0, 0 },
	{ "le garde", 52, 5, 10, 40, 70, 20, 0.96f, 0, 0, 0, 0 },
	{ "l'araignée géante", 46, 5, 9, 26, 55, 18, 0.82f, 0, 0, 0, 0 },
	{ "le brigand", 40, 5, 10, 30, 60, 20, 0.92f, 0, 0, 0, 0 },
	{ "le noyé", 55, 6, 11, 44, 75, 26, 0.92f, 0, 0, 0, 0 },
	{ "le feu follet", 30, 4, 8, 24, 80, 24, 0.40f, 0.35f, 1, 10, 1 },
	{ "la reine des rats", 160, 8, 14, 30, 55, 120, 0.70f, 0, 0, 0, 0 },
	{ "la salamandre", 70, 9, 15, 30, 70, 40, 0.62f, 0, 1, 14, 0 },
	{ "le chevalier cendré", 110, 12, 20, 38, 70, 60, 1.00f, 0, 0, 0, 0 },
	{ "Ysmé la Noyée", 600, 12, 20, 40, 70, 500, 1.00f, 0.04f, 1, 18, 1 },
	{ "Aschar, le Roi Cendré", 850, 11, 18, 40, 72, 2000, 1.15f, 0, 1, 15, 0 },
};
static int g_killc[MO_ALL];			/* les monstres vaincus, par espece (les primes) */
struct mon { int t, x, y, fx, fy, mv, mvlen, hp, cd, think, flash, atk, dying, alive, aggro, pw, poison, slow, pdmg; };
#define MAXMON		48
static struct mon g_mon[MAXMON];
static int g_nmon;

/* les objets au sol */
struct item { int x, y, t, arg, alive; float ox, oy; };
#define MAXITEM		64
static struct item g_item[MAXITEM];
static int g_nitem;

/* le decor pose au sol, les habitants */
struct scen { int x, y, t, arg; };
#define MAXSCEN		64
static struct scen g_scn[MAXSCEN];
static int g_nscn;
struct npc { int x, y, def; };
#define MAXNPC		8
static struct npc g_npc[MAXNPC];
static int g_nnpc;

/* les projectiles */
struct proj { float x, y; int dx, dy, owner, dmg, kind, alive, cx, cy; };
#define MAXPROJ		24
static struct proj g_proj[MAXPROJ];

/* la distance de chaque case au groupe (les monstres la descendent) */
static int g_dist[MH][MW];

/* l'etat de chaque lieu, garde quand on le quitte */
struct astate
{
	int saved;
	unsigned char k[MH][MW], dc[MH][MW], seen[MH][MW], open[MH][MW];
	signed char trig[MH][MW];
	unsigned char item[MAXITEM], mon[MAXMON], scn[MAXSCEN];
};
static struct astate g_ast[NAREAS];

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

/* les textes fixes */
enum { TX_TITLE, TX_SUB, TX_NEW, TX_CONT, TX_QUIT, TX_NEW_ON, TX_CONT_ON, TX_QUIT_ON, TX_HINT, TX_DEAD, TX_DEAD2, TX_WIN,
       TX_WIN2, TX_REST, TX_MAPT, TX_MAPH, TX_AGAIN, TX_JOUR, TX_NEXT, TX_GOLD, TX_N_ };
static const struct ga_txe s_tx[TX_N_] = {
	{ "UNDERVAULT", 54, 1, 0x00FFE8B8, 0x00E08A30 },
	{ "La Braise de Valcendre", 17, 0, 0x00E0D4C0, 0x00B0A490 },
	{ "Nouvelle partie", 18, 1, 0x00C8BCA8, 0x00A89C88 },
	{ "Continuer", 18, 1, 0x00C8BCA8, 0x00A89C88 },
	{ "Quitter", 18, 1, 0x00C8BCA8, 0x00A89C88 },
	{ "Nouvelle partie", 18, 1, 0x00FFFFFF, 0x00FFF0D0 },
	{ "Continuer", 18, 1, 0x00FFFFFF, 0x00FFF0D0 },
	{ "Quitter", 18, 1, 0x00FFFFFF, 0x00FFF0D0 },
	{ "Flèches : avancer, tourner   Q D : pas de côté   Espace : agir   1-4 : les héros   M : carte   L : journal", 12, 0, 0x00A8A090, 0x00888070 },
	{ "Le groupe a péri", 28, 1, 0x00FFB0A0, 0x00D04030 },
	{ "Espace ou clic : reprendre à la dernière sauvegarde", 14, 0, 0x00E0D0C0, 0x00B0A090 },
	{ "La Braise est éteinte", 34, 1, 0x00FFF0C0, 0x00F0A040 },
	{ "Il pleut sur Valcendre : la terre reverdira.", 15, 0, 0x00E8E0D0, 0x00C0B8A8 },
	{ "Le groupe se repose…  (une touche pour se lever)", 14, 1, 0x00E0E8FF, 0x00A0B0D8 },
	{ "Carte", 18, 1, 0x00FFF0D0, 0x00E0C890 },
	{ "M ou clic : fermer", 12, 0, 0x00B0A898, 0x00908878 },
	{ "Espace ou clic : retour au titre", 14, 0, 0x00E0D0C0, 0x00B0A090 },
	{ "Journal", 18, 1, 0x00FFF0D0, 0x00E0C890 },
	{ "Espace : suite", 11, 0, 0x00B0A898, 0x00908878 },
	{ "or", 11, 0, 0x00A89C88, 0x00908470 },
};
static gf_sprite_t *g_tx[TX_N_];
static gf_sprite_t *g_tname[NAREAS], *g_tnameb[NAREAS];
static gf_sprite_t *g_tch[4], *g_trole[4], *g_tfolk[N_N];
static gf_sprite_t *g_dig[10], *g_digs[10], *g_digr[10], *g_digg[10], *g_digb[10];
static gf_sprite_t *g_tkeys[6], *g_tlv;
static gf_sprite_t *g_tstat[4];

/* les messages : chacun son tampon (ga_text y ecrit, hors de la reserve des sprites) */
#define NMSG		6
#define MSG_BYTES	(8 + GF_W * 24 * 4)
static char *g_msgbuf;
static gf_sprite_t *g_msg[NMSG];
static int g_msgt[NMSG], g_msghead;

/* les textes d'un ecran (dialogue, journal, boutique) : une reserve videe a chaque ecran */
#define DYN_BYTES	(2u << 20)
static char *g_dyn, *g_dynp;

static unsigned long rnd (unsigned long n) { return gf_below (n); }
static int rrange (int a, int b) { return a + (int) rnd ((unsigned long) (b - a + 1)); }
static int flag (int f) { return f == -1 ? 1 : f == F_NEVER ? 0 : g_flag[f]; }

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
static void sfx_coin (void) { gs_note (1320, 50, AKW_SQUARE, 50); gs_later (60, 1760, 80, AKW_SQUARE, 50); }
static void sfx_unlock (void) { gs_note (620, 30, AKW_SQUARE, 60); gs_later (80, 410, 40, AKW_SQUARE, 60); }
static void sfx_lever (void) { gs_note (180, 40, AKW_SQUARE, 70); gs_later (40, 90, 160, AKW_NOISE, 60); }
static void sfx_growl (void) { gs_note (80 + (long) rnd (30), 220, AKW_SAW, 46); }
static void sfx_talk (void) { gs_note (520, 40, AKW_TRIANGLE, 50); gs_later (50, 600, 40, AKW_TRIANGLE, 40); }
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

/* ---- les textes vivants ---------------------------------------------------------------------------------------- */
static gf_sprite_t *text_into (char *buf, const char *s, int px, int bold, uint32_t c1, uint32_t c2)
{
	char *save = ga_bp;
	ga_bp = buf;
	ui_canvas_begin (gf_cv);
	gf_sprite_t *t = ga_text (s, (unsigned long) px, bold ? (long) ui.font_b : (long) ui.font, c1, c2);
	ui_canvas_end ();
	ga_bp = save;
	return t;
}

static void dyn_reset (void) { g_dynp = g_dyn; }
static gf_sprite_t *dyn_text (const char *s, int px, int bold, uint32_t c1, uint32_t c2)
{
	unsigned long need = 8 + (unsigned long) (ui_text_width ((long) s, px, bold ? (long) ui.font_b : (long) ui.font) + 4) * (unsigned long) (px + px / 4 + 4) * 4;
	if (g_dynp + need + 64 > g_dyn + DYN_BYTES) return 0;
	gf_sprite_t *t = text_into (g_dynp, s, px, bold, c1, c2);
	g_dynp += (need + 15) & ~15ul;
	return t;
}

/* un texte coupe en lignes d'au plus w points -> le nombre de lignes */
static int wrap (const char *s, int w, int px, char out[][200], int max)
{
	int n = 0;
	char line[256];
	while (*s && n < max)
	{
		int len = 0, cut = 0;
		while (s[len] && s[len] != '|' && len < 190)
		{
			if (s[len] == ' ')
			{
				memcpy (line, s, (size_t) len);
				line[len] = 0;
				if (ui_text_width ((long) line, px, (long) ui.font) > w) break;
				cut = len;
			}
			len++;
		}
		if (!s[len] || s[len] == '|' || len >= 190)
		{
			memcpy (line, s, (size_t) len);
			line[len] = 0;
			if (ui_text_width ((long) line, px, (long) ui.font) <= w || !cut) cut = len;
		}
		if (!cut) cut = len;
		memcpy (out[n], s, (size_t) cut);
		out[n][cut] = 0;
		n++;
		s += cut;
		while (*s == ' ') s++;
		if (*s == '|') break;					/* (une page : on s'arrete a son bout) */
	}
	return n;
}

static void msg_line (const char *s, int life)
{
	int i = g_msghead;
	g_msghead = (g_msghead + 1) % NMSG;
	g_msg[i] = text_into (g_msgbuf + (size_t) i * MSG_BYTES, s, 14, 0, 0x00F4ECDC, 0x00D8CCB4);
	g_msgt[i] = life;
}

static void say_long (const char *s, int life)
{
	char lines[8][200];
	s = gf_tr (s);
	int n = wrap (s, VW - 30, 14, lines, 8);
	for (int i = 0; i < n; i++) msg_line (lines[i], life);
}
static void say (const char *s) { say_long (s, 330); }
static void sayf (const char *fmt, ...) __attribute__ ((format (printf, 1, 2)));
static void sayf (const char *fmt, ...)
{
	char b[256];
	va_list ap;
	va_start (ap, fmt);
	vsnprintf (b, sizeof b, fmt, ap);
	va_end (ap);
	say (b);
}

static void blend_rect (long x, long y, long w, long h, uint32_t c, uint32_t a);
#include "gear.h"

/* ---- le lieu --------------------------------------------------------------------------------------------------- */
static int area_exit (const struct area *A, char c)
{
	for (int i = 0; i < 6; i++) if (A->exits[i].ch && A->exits[i].ch == c) return i;
	return -1;
}
static int area_npc (const struct area *A, char c)
{
	for (int i = 0; i < 8; i++) if (A->npcs[i].ch && A->npcs[i].ch == c) return i;
	return -1;
}
static int is_dungeon_wall (int t) { return t >= TX_WALL && t < TX_DOOR; }
static int area_level (void);
static int is_boss (int t) { return t == MO_BOSS || t == MO_YSME || t == MO_ASCHAR || t == MO_RATQUEEN; }

/* les forces d'un monstre suivent le niveau du lieu : ses degats (pw, en %) et sa vie ; les boss ont de la reserve */
static void mon_power (struct mon *m)
{
	int l = area_level () - 1;
	m->pw = 100 + (is_boss (m->t) ? 10 : 16) * l;
	m->hp = mtypes[m->t].hp * 2 * (100 + 30 * l) / 100;
	if (is_boss (m->t)) m->hp = m->hp * 13 / 10;
}
/* l'experience d'un monstre vaincu : elle croit moins vite que ses forces */
static int mon_xp (const struct mon *m) { return mtypes[m->t].xp * (100 + 8 * (area_level () - 1)) / 100; }

static int area_level (void)
{
	if (g_area == A_ABYSS) return 2 + g_abyss_floor;
	return g_area >= 0 && g_area < (int) (sizeof area_lvl / sizeof area_lvl[0]) ? area_lvl[g_area] : 1;
}

static void compute_light (void)
{
	memset (g_light, 0, sizeof g_light);
	/* les sources : les torches, les runes et les fontaines des murs, les fenetres ; les cristaux au sol */
	struct { int x, y; float pow; int wall; } src[96];
	int ns = 0;
	for (int y = 0; y < g_mh; y++)
		for (int x = 0; x < g_mw; x++)
		{
			int d = g_dc[y][x];
			float pw = d == DC_TORCH ? 1.0f : d == DC_RUNE || d == DC_FOUNT ? 0.35f : d == DC_WINDOW ? 0.3f : 0;
			if (pw > 0 && ns < 96) { src[ns].x = x; src[ns].y = y; src[ns].pow = pw; src[ns].wall = 1; ns++; }
		}
	for (int i = 0; i < g_nscn && ns < 96; i++)
		if (g_scn[i].t == SC_CRYSTAL) { src[ns].x = g_scn[i].x; src[ns].y = g_scn[i].y; src[ns].pow = 0.8f; src[ns].wall = 0; ns++; }
	static int q[MW * MH], d[MH][MW];
	for (int s = 0; s < ns; s++)
	{
		int tx = src[s].x, ty = src[s].y;
		for (int y = 0; y < MH; y++) for (int x = 0; x < MW; x++) d[y][x] = -1;
		int qh = 0, qt = 0;
		if (src[s].wall)
			for (int k = 0; k < 4; k++)
			{
				int nx = tx + dir_dx[k], ny = ty + dir_dy[k];
				if (nx < 0 || ny < 0 || nx >= g_mw || ny >= g_mh || g_k[ny][nx] == K_WALL || g_k[ny][nx] == K_SECRET) continue;
				d[ny][nx] = 0;
				q[qt++] = ny * MW + nx;
			}
		else { d[ty][tx] = 0; q[qt++] = ty * MW + tx; }
		while (qh < qt)
		{
			int c = q[qh++], cx = c % MW, cy = c / MW;
			float ex = (float) (cx - tx), ey = (float) (cy - ty), e2 = ex * ex + ey * ey;
			g_light[cy][cx] += src[s].pow * 0.95f / (1.0f + 0.32f * e2);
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

/* le lieu n, tel qu'au premier jour */
static void abyss_gen (int fl);
static void load_area (int n)
{
	if (n == A_ABYSS) abyss_gen (g_abyss_floor);
	const struct area *A = AREA (n);
	memset (g_k, K_WALL, sizeof g_k);
	memset (g_wt, 0, sizeof g_wt);
	memset (g_ft, 0, sizeof g_ft);
	memset (g_dc, 0, sizeof g_dc);
	memset (g_seen, 0, sizeof g_seen);
	memset (g_ori, 0, sizeof g_ori);
	memset (g_exit, 0, sizeof g_exit);
	memset (g_trig, -1, sizeof g_trig);
	memset (g_open, 0, sizeof g_open);
	memset (g_otgt, 0, sizeof g_otgt);
	memset (g_mon, 0, sizeof g_mon);
	memset (g_item, 0, sizeof g_item);
	memset (g_proj, 0, sizeof g_proj);
	memset (g_scn, 0, sizeof g_scn);
	memset (g_npc, 0, sizeof g_npc);
	g_nmon = g_nitem = g_nscn = g_nnpc = 0;
	g_area = n;
	g_theme = A->theme;
	g_akind = A->kind;
	g_awall = A->wall;
	g_afloor = A->floor;
	g_aceil = A->ceil;
	g_ambient = A->ambient;
	g_fogk = A->fogk;
	g_fogcol = A->fog;
	if (A->kind == AK_OUT) gen_sky (&A->sky);
	g_mh = 0;
	g_mw = 0;
	int ntrig = 0, ngate = 0, nnote = 0, nsign = 0, nchest = 0;
	int out = A->kind == AK_OUT;
	for (int y = 0; A->rows[y] && y < MH; y++)
	{
		const char *r = A->rows[y];
		g_mh = y + 1;
		for (int x = 0; r[x] && x < MW; x++)
		{
			char c = r[x];
			if (x + 1 > g_mw) g_mw = x + 1;
			int k = K_FLOOR, wt = A->wall, ft = A->floor;
			int ex = area_exit (A, c);
			if (ex >= 0)
			{						/* un passage */
				g_exit[y][x] = (unsigned char) (ex + 1);
				if (c == '<' || c == '>') { k = K_STAIRS; ft = TX_STAIRS; }
				else ft = c == '{' ? TX_PLANKS : out ? TX_DIRT : A->floor;
				g_k[y][x] = (unsigned char) k;
				g_ft[y][x] = (unsigned char) ft;
				g_wt[y][x] = (unsigned char) wt;
				continue;
			}
			switch (c)
			{
			case '#': k = K_WALL; if (is_dungeon_wall (wt) && hash3 (x, y, n + 11) % 9 == 0) wt |= 1; break;
			case '%': k = K_WALL; if (is_dungeon_wall (wt)) wt |= 1; break;
			case 'T': k = K_WALL; g_dc[y][x] = DC_TORCH; break;
			case 'L': k = K_WALL; g_dc[y][x] = DC_LEVER_UP; g_trig[y][x] = (signed char) ntrig++; break;
			case 'F': k = K_WALL; g_dc[y][x] = DC_FOUNT; break;
			case 'R': k = K_WALL; g_dc[y][x] = DC_RUNE; break;
			case 'S': k = K_SECRET; break;
			case 'H': k = K_WALL; wt = TX_HOUSE; break;
			case 'E': k = K_WALL; wt = TX_HOUSE; g_dc[y][x] = DC_HDOOR; break;
			case 'N': k = K_WALL; wt = TX_HOUSE; g_dc[y][x] = DC_WINDOW; break;
			case 'M': k = K_WALL; wt = TX_RAMPART; break;
			case 'Y': k = K_WALL; wt = TX_TREES; break;
			case 'K': k = K_WALL; wt = TX_ROCK; break;
			case 'P': k = K_WALL; wt = TX_PALISADE; break;
			case ',': ft = out ? A->floor : TX_GRASS; break;
			case ':': ft = TX_DIRT; break;
			case ';': ft = TX_COBBLE; break;
			case '~': k = K_WATER; ft = A->theme == 3 && out ? TX_LAVA : TX_WATER; break;
			case '=': ft = TX_PLANKS; break;
			case '_': k = K_PLATE; ft = TX_PLATE; g_trig[y][x] = (signed char) ntrig++; break;
			case 'D': k = K_DOOR; break;
			case '1': k = K_LOCK1; break;
			case '2': k = K_LOCK2; break;
			case '3': k = K_LOCK3; break;
			case '4': k = K_LOCK4; break;
			case 'G': k = K_GATE; g_trig[y][x] = (signed char) ngate++; break;
			}
			g_k[y][x] = (unsigned char) k;
			g_wt[y][x] = (unsigned char) wt;
			g_ft[y][x] = (unsigned char) ft;
			const char *sc = strchr ("tuqOxyXQCBUZ", c);
			if (c && sc && g_nscn < MAXSCEN)
			{
				static const int map[] = { SC_TREE, SC_BUSH, SC_ROCK, SC_WELL, SC_BARREL, SC_SIGN, SC_ANVIL, SC_STONE, SC_CRYSTAL, SC_CHEST, SC_STALL, SC_STATUE };
				struct scen *S = &g_scn[g_nscn++];
				S->x = x; S->y = y; S->t = map[sc - "tuqOxyXQCBUZ"];
				S->arg = S->t == SC_SIGN ? nsign++ : S->t == SC_CHEST ? nchest++ : 0;
			}
			const char *it = strchr ("hmkor$nwv*+j", c);
			if (c && it && g_nitem < MAXITEM)
			{
				static const int map[] = { IT_HEAL, IT_MANA, IT_KEY1, IT_KEY2, IT_KEY3, IT_GEM, IT_NOTE, IT_WEAPON, IT_HERB, IT_GOLD, IT_ORE, IT_POSTERN };
				struct item *I = &g_item[g_nitem++];
				I->x = x; I->y = y; I->t = map[it - "hmkor$nwv*+j"]; I->alive = 1;
				I->arg = I->t == IT_NOTE ? nnote++ : I->t == IT_WEAPON ? A->weapon : I->t == IT_GOLD ? 15 + (int) (hash3 (x, y, 9) % 20) : 0;
				I->ox = (rnd01 (x, y, 5) - 0.5f) * 0.3f;
				I->oy = (rnd01 (x, y, 6) - 0.5f) * 0.3f;
			}
			static const char mchars[] = "abcdefzgilp!?VJsWIA";
			const char *mo = strchr (mchars, c);
			if (c && mo && g_nmon < MAXMON)
			{
				static const int map[] = { MO_SLIME, MO_RAT, MO_SKEL, MO_SPIDER, MO_SPECTRE, MO_GOLEM, MO_BOSS, MO_WOLF, MO_BAT, MO_GUARD, MO_BIGSPIDER,
							   MO_BRIGAND, MO_DROWNED, MO_WISP, MO_RATQUEEN, MO_SALAMANDER, MO_ASHKNIGHT, MO_YSME, MO_ASCHAR };
				struct mon *m = &g_mon[g_nmon++];
				m->t = map[mo - mchars]; m->x = m->fx = x; m->y = m->fy = y;
			}
			int np = area_npc (A, c);
			if (np >= 0 && g_nnpc < MAXNPC) { g_npc[g_nnpc].x = x; g_npc[g_nnpc].y = y; g_npc[g_nnpc].def = np; g_nnpc++; }
		}
	}
	for (int i = 0; i < g_nmon; i++)
	{
		struct mon *m = &g_mon[i];
		m->alive = 1;
		mon_power (m);
		m->think = 30 + (int) rnd (60);
	}
	/* le plan des portes : le passage va entre les deux murs */
	for (int y = 0; y < g_mh; y++)
		for (int x = 0; x < g_mw; x++)
			if (is_thin (g_k[y][x]))
				g_ori[y][x] = (unsigned char) !(is_solid_wall (x - 1, y) && is_solid_wall (x + 1, y));
	g_anim = 0;
	g_bump = 0;
	g_vdirty = 1;
}

/* ---- l'Abime : un etage fait d'apres son numero et la graine de la partie (le meme a chaque visite) ---------- */
#define AB_W		32
#define AB_H		30
static void ab_put (int x, int y, char c) { if (x > 0 && y > 0 && x < AB_W - 1 && y < AB_H - 1) g_abrow[y][x] = c; }
static char ab_at (int x, int y) { return x >= 0 && y >= 0 && x < AB_W && y < AB_H ? g_abrow[y][x] : '#'; }

/* une case du sol libre, loin (au moins d) de (fx, fy) -> 1 si trouvee */
static int ab_free (int *px, int *py, int fx, int fy, int d)
{
	for (int t = 0; t < 400; t++)
	{
		int x = 1 + (int) gf_below (AB_W - 2), y = 1 + (int) gf_below (AB_H - 2);
		if (g_abrow[y][x] != '.' || abs (x - fx) + abs (y - fy) < d) continue;
		*px = x; *py = y;
		return 1;
	}
	return 0;
}

/* une case au milieu d'une salle (ses quatre voisines ouvertes) : un coffre n'y bouche aucun passage */
static int ab_room (int *px, int *py, int fx, int fy, int d)
{
	for (int t = 0; t < 600; t++)
	{
		int x, y;
		if (!ab_free (&x, &y, fx, fy, d)) return 0;
		int ok = 1;
		for (int k = 0; k < 8 && ok; k++)
		{
			static const int ox[8] = { -1, 0, 1, -1, 1, -1, 0, 1 }, oy[8] = { -1, -1, -1, 0, 0, 1, 1, 1 };
			char c = ab_at (x + ox[k], y + oy[k]);
			if (c == '#' || c == 'T' || c == 'D' || c == 'B' || c == '<' || c == '>') ok = 0;
		}
		if (ok) { *px = x; *py = y; return 1; }
	}
	return 0;
}

static void abyss_gen (int fl)
{
	unsigned long save = gf_rng;
	gf_rng = (g_abseed ^ ((unsigned long) fl * 0x9E3779B97F4A7C15ul)) | 1;
	for (int i = 0; i < 8; i++) gf_rand ();
	for (int y = 0; y < AB_H; y++) { memset (g_abrow[y], '#', AB_W); g_abrow[y][AB_W] = 0; }
	/* les salles, sans chevauchement */
	struct { int x, y, w, h; } r[14];
	int nr = 0;
	for (int t = 0; t < 300 && nr < 12; t++)
	{
		int w = 3 + (int) gf_below (6), h = 3 + (int) gf_below (4);
		int x = 1 + (int) gf_below ((unsigned long) (AB_W - w - 2)), y = 1 + (int) gf_below ((unsigned long) (AB_H - h - 2));
		int ok = 1;
		for (int i = 0; i < nr && ok; i++)
			if (x <= r[i].x + r[i].w + 1 && r[i].x <= x + w + 1 && y <= r[i].y + r[i].h + 1 && r[i].y <= y + h + 1) ok = 0;
		if (!ok) continue;
		r[nr].x = x; r[nr].y = y; r[nr].w = w; r[nr].h = h; nr++;
		for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) g_abrow[j][i] = '.';
	}
	/* les couloirs : chaque salle a la precedente, et quelques boucles */
	for (int k = 1; k < nr + 3; k++)
	{
		int a = k < nr ? k - 1 : (int) gf_below ((unsigned long) nr), b = k < nr ? k : (int) gf_below ((unsigned long) nr);
		int x0 = r[a].x + r[a].w / 2, y0 = r[a].y + r[a].h / 2, x1 = r[b].x + r[b].w / 2, y1 = r[b].y + r[b].h / 2;
		int hf = (int) gf_below (2);
		for (int pass = 0; pass < 2; pass++)
		{
			if ((pass == 0) == hf) { for (int x = x0; x != x1; x += x1 > x0 ? 1 : -1) if (g_abrow[y0][x] == '#') g_abrow[y0][x] = '.'; x0 = x1; }
			else { for (int y = y0; y != y1; y += y1 > y0 ? 1 : -1) if (g_abrow[y][x0] == '#') g_abrow[y][x0] = '.'; y0 = y1; }
		}
	}
	/* des portes la ou un couloir passe entre deux murs ; des torches */
	for (int y = 1; y < AB_H - 1; y++)
		for (int x = 1; x < AB_W - 1; x++)
		{
			if (g_abrow[y][x] == '.')
			{
				int h = ab_at (x - 1, y) == '#' && ab_at (x + 1, y) == '#' && ab_at (x, y - 1) == '.' && ab_at (x, y + 1) == '.';
				int v = ab_at (x, y - 1) == '#' && ab_at (x, y + 1) == '#' && ab_at (x - 1, y) == '.' && ab_at (x + 1, y) == '.';
				if ((h || v) && gf_below (100) < 14) g_abrow[y][x] = 'D';
			}
			else if (g_abrow[y][x] == '#' && gf_below (100) < 4
				 && (ab_at (x - 1, y) == '.' || ab_at (x + 1, y) == '.' || ab_at (x, y - 1) == '.' || ab_at (x, y + 1) == '.'))
				g_abrow[y][x] = 'T';
		}
	/* les escaliers : en haut dans la premiere salle, en bas dans la plus lointaine */
	int ux = r[0].x + r[0].w / 2, uy = r[0].y + r[0].h / 2, dx = ux, dy = uy, far = -1;
	for (int i = 1; i < nr; i++)
	{
		int cx = r[i].x + r[i].w / 2, cy = r[i].y + r[i].h / 2, d = abs (cx - ux) + abs (cy - uy);
		if (d > far) { far = d; dx = cx; dy = cy; }
	}
	g_abrow[uy][ux] = '<';
	g_abrow[dy][dx] = '>';
	/* les ennemis, selon la profondeur */
	static const char *const pools[] = { "abdi", "cdgei", "eflp!", "?Vsfl", "WsV?fp" };
	const char *pool = pools[fl < 5 ? 0 : fl < 10 ? 1 : fl < 15 ? 2 : fl < 20 ? 3 : 4];
	int nm = 6 + fl / 2;
	if (nm > 18) nm = 18;
	int x, y;
	for (int i = 0; i < nm; i++)
		if (ab_free (&x, &y, ux, uy, 5)) g_abrow[y][x] = pool[gf_below (strlen (pool))];
	for (int i = 0; i < 3; i++) if (ab_free (&x, &y, ux, uy, 2)) g_abrow[y][x] = "hm$*"[gf_below (4)];
	int nch = 1 + (int) gf_below (2);
	for (int i = 0; i < nch; i++) if (ab_room (&x, &y, ux, uy, 3)) g_abrow[y][x] = 'B';
	/* tous les cinq etages : un gardien pres de l'escalier, et son coffre */
	int guard = fl % 5 == 0;
	if (guard)
	{
		static const char gch[] = "fzJWIA";
		for (int k = 0; k < 4; k++)
			if (ab_at (dx + dir_dx[k], dy + dir_dy[k]) == '.') { g_abrow[dy + dir_dy[k]][dx + dir_dx[k]] = gch[(fl / 5 - 1) % 6]; break; }
		if (ab_room (&x, &y, dx, dy, 0)) g_abrow[y][x] = 'B';
	}
	gf_rng = save;
	/* le lieu */
	int th = ((fl - 1) / 5) % 4;
	snprintf (g_abname, sizeof g_abname, "%s", "L'Abîme");
	memset (&g_abyss, 0, sizeof g_abyss);
	g_abyss.name = g_abname;
	g_abyss.kind = AK_IN;
	g_abyss.theme = th;
	g_abyss.weapon = -1;
	g_abyss.wall = TX_WALL + th * 2;
	g_abyss.floor = TX_FLOOR + th;
	g_abyss.ceil = TX_CEIL + th;
	g_abyss.exits[0].ch = '<'; g_abyss.exits[0].to = A_ABYSS; g_abyss.exits[0].to_ch = '>'; g_abyss.exits[0].need = -1;
	g_abyss.exits[1].ch = '>'; g_abyss.exits[1].to = A_ABYSS; g_abyss.exits[1].to_ch = '<'; g_abyss.exits[1].need = -1;
	for (int i = 0; i < 4; i++) { g_abyss.chests[i].item = IT_GEAR; g_abyss.chests[i].n = 1; g_abyss.chests[i].gold = 20 + fl * 12; }
	if (guard) { g_abyss.chests[nch].n = 2; g_abyss.chests[nch].gold = 100 + fl * 40; }
	for (int y2 = 0; y2 < AB_H; y2++) g_abyss.rows[y2] = g_abrow[y2];
	g_abyss.rows[AB_H] = 0;
	if (fl > g_abyss_max) g_abyss_max = fl;
}

/* l'etat du lieu courant, garde ; puis remis */
static void area_store (void)
{
	if (g_area < 0 || g_area == A_ABYSS) return;	/* (un etage de l'Abime n'est pas garde) */
	struct astate *S = &g_ast[g_area];
	S->saved = 1;
	memcpy (S->k, g_k, sizeof S->k);
	memcpy (S->dc, g_dc, sizeof S->dc);
	memcpy (S->seen, g_seen, sizeof S->seen);
	memcpy (S->trig, g_trig, sizeof S->trig);
	for (int y = 0; y < MH; y++) for (int x = 0; x < MW; x++) S->open[y][x] = g_otgt[y][x] > 0.5f;
	for (int i = 0; i < MAXITEM; i++) S->item[i] = (unsigned char) g_item[i].alive;
	for (int i = 0; i < MAXMON; i++) S->mon[i] = (unsigned char) (g_mon[i].alive && !g_mon[i].dying);
	for (int i = 0; i < MAXSCEN; i++) S->scn[i] = (unsigned char) g_scn[i].t;
}

static void area_apply (int n)
{
	struct astate *S = &g_ast[n];
	if (!S->saved || n == A_ABYSS) return;
	memcpy (g_k, S->k, sizeof g_k);
	memcpy (g_dc, S->dc, sizeof g_dc);
	memcpy (g_seen, S->seen, sizeof g_seen);
	memcpy (g_trig, S->trig, sizeof g_trig);
	for (int y = 0; y < MH; y++) for (int x = 0; x < MW; x++) g_open[y][x] = g_otgt[y][x] = S->open[y][x] ? 1.0f : 0.0f;
	for (int i = 0; i < g_nitem; i++) g_item[i].alive = S->item[i];
	if (!AREA (n)->respawn)
		for (int i = 0; i < g_nmon; i++) g_mon[i].alive = S->mon[i];
	for (int i = 0; i < g_nscn; i++) g_scn[i].t = S->scn[i];
	compute_light ();
}

/* ---- la carte, vue du jeu ------------------------------------------------------------------------------------- */
static int npc_visible (int i)
{
	const struct npcdef *d = &AREA (g_area)->npcs[g_npc[i].def];
	return flag (d->show) && !(d->hide >= 0 && g_flag[d->hide]);
}
static int npc_at (int x, int y)
{
	for (int i = 0; i < g_nnpc; i++) if (g_npc[i].x == x && g_npc[i].y == y && npc_visible (i)) return i;
	return -1;
}
static int scn_at (int x, int y)
{
	for (int i = 0; i < g_nscn; i++) if (g_scn[i].x == x && g_scn[i].y == y) return i;
	return -1;
}
static int door_passable (int x, int y) { return g_open[y][x] >= 0.95f; }
static int exit_open (int x, int y)
{
	if (!g_exit[y][x]) return 1;
	return flag (AREA (g_area)->exits[g_exit[y][x] - 1].need);
}
/* la case (x, y) laisse-t-elle passer ? (le decor, les habitants, les passages fermes : non) */
static int walkable (int x, int y)
{
	if (x < 0 || y < 0 || x >= g_mw || y >= g_mh) return 0;
	int k = g_k[y][x];
	if (k == K_FLOOR || k == K_STAIRS || k == K_PLATE)
	{
		int s = scn_at (x, y);
		if (s >= 0 && scdefs[g_scn[s].t].block) return 0;
		if (npc_at (x, y) >= 0) return 0;
		return exit_open (x, y);
	}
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
	memset (g_flag, 0, sizeof g_flag);
	memset (g_ast, 0, sizeof g_ast);
	g_inv[IT_HEAL] = 1;
	g_gold = 20;
	g_weap = 0;
	g_kills = 0;
	g_time = 0;
	g_gems_total = 0;
	g_area = -1;
	memset (g_bag, 0, sizeof g_bag);
	memset (g_eq, 0, sizeof g_eq);
	memset (g_ab, 0, sizeof g_ab);
	memset (g_killc, 0, sizeof g_killc);
	g_warcry = g_shield = 0;
	g_abyss_floor = 1;
	g_abyss_max = 0;
	g_abseed = gf_rand () | 1;
	static const char *const start[] = { "Épée courte", "Dague", "Masse légère", "Bâton de frêne", "Cotte de cuir", "Pourpoint", "Robe de lin", "Robe de lin" };
	for (int k = 0; k < 8; k++)
		for (int d = 0; d < NGEAR; d++)
			if (!strcmp (gear[d].name, start[k])) { g_bag[0] = d + 1; gear_equip (0, k < 4 ? k : k - 4); break; }
	g_bag[0] = 0;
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
		for (int h = 0; h < 4; h++)
			for (int k = 1; k < 3; k++)
				if (g_plev == ab_lv[k])
				{
					char b[160];
					snprintf (b, sizeof b, gf_tr ("%s apprend : %s (Maj + %d pour la choisir)."), ch_name[h], gf_tr (ab_name[h][k]), h + 1);
					say (b);
				}
		sfx_levelup ();
	}
}

static void pop (int i, int v, int good)
{
	g_ch[i].pop = v;
	g_ch[i].popt = 50;
	g_ch[i].popc = good;
}

static void hurt_champ (int i, int dmg)
{
	struct champ *c = &g_ch[i];
	if (!alive (i)) return;
	dmg = (dmg * 24 + 23) / (24 + (c->def > 0 ? c->def : 0));
	if (g_shield > 0) dmg = (dmg + 1) / 2;
	if (dmg < 1) dmg = 1;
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
	int r[4];
	if (rx == fx && ry == fy) { r[0] = 0; r[1] = 1; r[2] = 2; r[3] = 3; }		/* devant : le premier rang */
	else if (rx == -fx && ry == -fy) { r[0] = 2; r[1] = 3; r[2] = 0; r[3] = 1; }	/* derriere */
	else if (rx == -fy && ry == fx) { r[0] = 1; r[1] = 3; r[2] = 0; r[3] = 2; }	/* a droite */
	else { r[0] = 0; r[1] = 2; r[2] = 1; r[3] = 3; }				/* a gauche */
	for (int n = 0; n < 4; n += 2)
	{
		int a = alive (r[n]), b = alive (r[n + 1]);
		if (!a && !b) continue;
		int pick = a && b ? r[n + (int) rnd (2)] : a ? r[n] : r[n + 1];
		hurt_champ (pick, dmg);
		return;
	}
}

/* ---- les monstres --------------------------------------------------------------------------------------------- */
static void boss_dead (int t);

static void drop_item (int x, int y, int t, int arg)
{
	for (int i = 0; i < MAXITEM; i++)
		if (i >= g_nitem || !g_item[i].alive)
		{
			if (i >= g_nitem) { if (g_nitem >= MAXITEM) return; g_nitem++; }
			struct item *I = &g_item[i];
			I->x = x; I->y = y; I->t = t; I->arg = arg; I->alive = 1;
			I->ox = (rnd01 (x, y, (int) g_tick) - 0.5f) * 0.3f;
			I->oy = (rnd01 (y, x, (int) g_tick) - 0.5f) * 0.3f;
			return;
		}
}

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
		g_killc[m->t]++;
		sfx_die ();
		gain_xp (mon_xp (m));
		int boss = is_boss (m->t);
		if (boss && g_area != A_ABYSS) boss_dead (m->t);
		if (boss) drop_item (m->x, m->y, IT_GEAR, gear_roll (area_level () + 6));
		else if (rnd (100) < 35) drop_item (m->x, m->y, IT_GOLD, (4 + (int) rnd ((unsigned long) mtypes[m->t].xp / 2 + 4)) * m->pw / 100);
		if (m->t == MO_BOSS || m->t == MO_GOLEM) drop_item (m->x, m->y, IT_GEAR, gear_roll (area_level () + 4));
		else if (rnd (100) < 7 + mtypes[m->t].xp / 4) drop_item (m->x, m->y, IT_GEAR, gear_roll (area_level ()));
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

static int clear_line (int x0, int y0, int x1, int y1)
{
	if (x0 != x1 && y0 != y1) return 0;
	int dx = x1 > x0 ? 1 : x1 < x0 ? -1 : 0, dy = y1 > y0 ? 1 : y1 < y0 ? -1 : 0;
	for (int x = x0 + dx, y = y0 + dy; x != x1 || y != y1; x += dx, y += dy)
		if (!walkable (x, y) || mon_at (x, y) >= 0) return 0;
	return 1;
}

/* un monstre peut-il entrer la ? (pas sur les passages ni l'eau) */
static int mon_can (int x, int y)
{
	return walkable (x, y) && mon_at (x, y) < 0 && !(x == g_px && y == g_py) && !g_exit[y][x] && g_k[y][x] != K_STAIRS;
}

static void mon_step (int i)
{
	struct mon *m = &g_mon[i];
	const struct mtype *T = &mtypes[m->t];
	if (m->dying) { if (--m->dying == 0) m->alive = 0; g_vdirty = 1; return; }
	if (m->mv > 0) { m->mv--; g_vdirty = 1; }
	if (m->flash > 0) { m->flash--; g_vdirty = 1; }
	if (m->atk > 0) { m->atk--; g_vdirty = 1; }
	if (m->t == MO_BAT) g_vdirty = 1;
	if (m->cd > 0) m->cd--;
	if (m->poison > 0)
	{						/* le poison : un peu de vie toutes les demi-secondes */
		m->poison--;
		if (m->poison % 30 == 0) { m->hp -= m->pdmg; m->flash = 4; if (m->hp <= 0) { m->hp = 1; mon_hurt (i, 1); return; } }
	}
	if (m->slow > 0) { m->slow--; if (m->slow & 1) return; }	/* (ralenti : un pas sur deux) */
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
			party_hit_from (m->x, m->y, rrange (T->dmin, T->dmax) * m->pw / 100);
		}
		return;
	}
	if (T->ranged && m->aggro && !m->cd && man >= 2 && man <= 6 && clear_line (m->x, m->y, g_px, g_py))
	{
		int dx = g_px > m->x ? 1 : g_px < m->x ? -1 : 0, dy = g_py > m->y ? 1 : g_py < m->y ? -1 : 0;
		shoot ((float) m->x + 0.5f + (float) dx * 0.45f, (float) m->y + 0.5f + (float) dy * 0.45f, dx, dy, 1, (T->pdmg + (int) rnd (5)) * m->pw / 100, T->pkind);
		m->atk = 18;
		m->cd = T->atk + T->atk / 2;
		if (T->pkind == 0) sfx_fire (); else gs_note (720, 160, AKW_SINE, 60);
		return;
	}
	int nx = -1, ny = -1;
	if (m->aggro && d < 999)
	{							/* vers le groupe : la case voisine la plus proche de lui */
		int best = d, k0 = (int) rnd (4);
		for (int kk = 0; kk < 4; kk++)
		{
			int k = (k0 + kk) & 3, x = m->x + dir_dx[k], y = m->y + dir_dy[k];
			if (!mon_can (x, y)) continue;
			if (g_dist[y][x] < best) { best = g_dist[y][x]; nx = x; ny = y; }
		}
	}
	else if (!m->aggro && rnd (5) == 0)
	{							/* il erre */
		int k = (int) rnd (4), x = m->x + dir_dx[k], y = m->y + dir_dy[k];
		if (mon_can (x, y)) { nx = x; ny = y; }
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
		float sp = p->kind == 2 ? 0.2f : 0.13f;
		p->x += (float) p->dx * sp;
		p->y += (float) p->dy * sp;
		if (g_ndl < 8 && p->kind < 2) { g_dl[g_ndl].x = p->x; g_dl[g_ndl].y = p->y; g_dl[g_ndl].k = 0.22f; g_dl[g_ndl].col = p->kind ? 0x60C0FF : 0xFF9030; g_ndl++; }
		int cx = (int) floorf (p->x), cy = (int) floorf (p->y);
		int hit = 0;
		if (cx != p->cx || cy != p->cy)
		{
			p->cx = cx; p->cy = cy;
			int in = cx >= 0 && cy >= 0 && cx < g_mw && cy < g_mh;
			int k = in ? g_k[cy][cx] : K_WALL;
			int passes = k == K_GATE || k == K_WATER || ((k == K_FLOOR || k == K_PLATE || k == K_STAIRS) && npc_at (cx, cy) < 0);
			if (in && (k == K_FLOOR || k == K_PLATE || k == K_STAIRS))
			{
				int s = scn_at (cx, cy);
				if (s >= 0 && scdefs[g_scn[s].t].block) passes = 0;
			}
			if (!(passes || (is_thin (k) && door_passable (cx, cy)))) hit = 1;
		}
		{
			float fx = p->x - floorf (p->x), fy = p->y - floorf (p->y);
			int center = fx > 0.3f && fx < 0.7f && fy > 0.3f && fy < 0.7f;
			if (!hit && center && p->owner == 0)
			{
				int m = mon_at (cx, cy);
				if (m >= 0) { if (p->kind == 1) g_mon[m].slow = 360; mon_hurt (m, p->dmg); hit = 1; }
			}
			if (!hit && center && p->owner == 1 && cx == g_px && cy == g_py)
			{
				party_hit_from (cx - p->dx, cy - p->dy, p->dmg);
				hit = 1;
			}
		}
		if (hit)
		{
			p->alive = p->kind == 2 ? 0 : 2;
			p->x -= (float) p->dx * 0.2f;
			p->y -= (float) p->dy * 0.2f;
			sfx_boom ();
		}
	}
}

/* ---- les dialogues, la boutique, l'auberge -------------------------------------------------------------------- */
#define DLG_LINES	4
#define MAXSCREEN	16
#define MAXCHOICE	10
enum { CH_BUY, CH_SELL_GEMS, CH_SLEEP, CH_BYE, CH_GEAR, CH_SELL, CH_ABYSS };
struct dialog
{
	int on, who;				/* who : N_* ; -1 : un panneau, une inscription (pas de portrait) */
	int nscreen, screen, act;
	gf_sprite_t *lines[MAXSCREEN][DLG_LINES];
	int nl[MAXSCREEN];
	gf_sprite_t *name;
	int nch, ch_kind[MAXCHOICE], ch_arg[MAXCHOICE];
	gf_sprite_t *ch_text[MAXCHOICE];
	int menu;				/* 1 : les choix sont a l'ecran */
	char *mark;				/* (la reserve des textes, avant les choix : refaits a chaque achat) */
};
static struct dialog D;

static const char *item_name (int t, int arg);
static void take_weapon (int w);
static void save_write (void);

/* un texte, en ecrans de quatre lignes */
static void dlg_text (const char *text)
{
	text = gf_tr (text);
	while (*text && D.nscreen < MAXSCREEN)
	{
		char lines[12][200];
		int n = wrap (text, VW - 90, 14, lines, 12);
		for (int i = 0; i < n && D.nscreen < MAXSCREEN; i += DLG_LINES)
		{
			int k = 0;
			for (; k < DLG_LINES && i + k < n; k++)
				D.lines[D.nscreen][k] = dyn_text (lines[i + k], 14, 0, 0x00F4ECDC, 0x00DCD0B8);
			D.nl[D.nscreen++] = k;
		}
		const char *bar = strchr (text, '|');
		if (!bar) break;
		text = bar + 1;
		while (*text == ' ') text++;
	}
}

static void dlg_open (int who, const char *name)
{
	memset (&D, 0, sizeof D);
	dyn_reset ();
	D.on = 1;
	D.who = who;
	if (name) D.name = dyn_text (name, 14, 1, 0x00FFE8B8, 0x00E0B870);
	g_latch = 0;
	g_vdirty = 1;
}

static void dlg_choices (void)
{
	char b[160];
	D.nch = 0;
	if (!D.mark) D.mark = g_dynp;
	g_dynp = D.mark;
	if (D.act == ACT_SHOP)
	{
		for (int i = 0; i < (int) (sizeof wares / sizeof wares[0]); i++)
		{
			snprintf (b, sizeof b, gf_tr ("%d. Acheter %s : %d or"), D.nch + 1, gf_tr (item_name (wares[i].item, 0)), wares[i].price);
			D.ch_kind[D.nch] = CH_BUY; D.ch_arg[D.nch] = i;
			D.ch_text[D.nch++] = dyn_text (b, 14, 0, 0x00FFF0C8, 0x00E8D0A0);
		}
		/* les pieces de ce marchand : celles de son rang de niveaux, cinq au plus */
		for (int k = 0; k < NSHOPS; k++)
			if (shops[k].who == D.who)
				for (int d = 0; d < NGEAR && D.nch < MAXCHOICE - 3; d++)
					if (gear[d].lvl >= shops[k].lmin && gear[d].lvl <= shops[k].lmax && (gear[d].slot != SL_WEAPON || shops[k].weapons))
					{
						snprintf (b, sizeof b, gf_tr ("%d. %s : %d or"), D.nch + 1, gf_tr (gear[d].name), gear_price (d));
						D.ch_kind[D.nch] = CH_GEAR; D.ch_arg[D.nch] = d;
						D.ch_text[D.nch++] = dyn_text (b, 14, 0, tier_col[gear_tier (d)], ga_mix (tier_col[gear_tier (d)], 0, 50));
					}
		snprintf (b, sizeof b, gf_tr ("%d. Vendre (le sac, et %d gemmes : %d or pièce)"), D.nch + 1, g_inv[IT_GEM], GEM_PRICE);
		D.ch_kind[D.nch] = CH_SELL;
		D.ch_text[D.nch++] = dyn_text (b, 14, 0, 0x00FFF0C8, 0x00E8D0A0);
	}
	if (D.act == ACT_ABYSS)
	{						/* l'etage 1, puis chaque palier atteint (tous les 5 etages) */
		for (int f = 1; f <= g_abyss_max && D.nch < MAXCHOICE - 1; f = f == 1 ? 5 : f + 5)
		{
			snprintf (b, sizeof b, gf_tr ("%d. Descendre à l'étage %d"), D.nch + 1, f);
			D.ch_kind[D.nch] = CH_ABYSS; D.ch_arg[D.nch] = f;
			D.ch_text[D.nch++] = dyn_text (b, 14, 0, 0x00FFF0C8, 0x00E8D0A0);
		}
		if (!D.nch)
		{
			snprintf (b, sizeof b, gf_tr ("%d. Descendre à l'étage %d"), 1, 1);
			D.ch_kind[D.nch] = CH_ABYSS; D.ch_arg[D.nch] = 1;
			D.ch_text[D.nch++] = dyn_text (b, 14, 0, 0x00FFF0C8, 0x00E8D0A0);
		}
	}
	if (D.act == ACT_INN)
	{
		snprintf (b, sizeof b, gf_tr ("%d. Une nuit, des soins : %d or"), D.nch + 1, inn_price (D.who));
		D.ch_kind[D.nch] = CH_SLEEP;
		D.ch_text[D.nch++] = dyn_text (b, 14, 0, 0x00FFF0C8, 0x00E8D0A0);
	}
	snprintf (b, sizeof b, gf_tr ("%d. Au revoir"), D.nch + 1);
	D.ch_kind[D.nch] = CH_BYE;
	D.ch_text[D.nch++] = dyn_text (b, 14, 0, 0x00FFF0C8, 0x00E8D0A0);
	D.menu = 1;
}

/* les effets d'une replique */
static void apply_say (const struct say *s)
{
	if (s->set >= 0) g_flag[s->set] = 1;
	if (s->take >= 0) g_inv[s->take] -= s->tn;
	if (s->give >= 0) { g_inv[s->give] += s->gn; sfx_pick (); }
	if (s->gold) { g_gold += s->gold; sfx_coin (); }
	if (s->xp) gain_xp (s->xp);
	if (s->act == ACT_FORGE) take_weapon (WP_DAWN);
	if (s->act == ACT_GIFT)
	{
		int d = gear_roll (area_level () + 3);
		char b[160];
		snprintf (b, sizeof b, gf_tr (bag_add (d) ? "Le groupe reçoit : %s (I : le sac)." : "Le sac est plein : %s reste au sol (I : le sac)."), gf_tr (gear[d].name));
		say (b);
		if (bag_count () == BAGN && !g_bag[BAGN - 1]) { }
	}
	if (s->act == ACT_BLESS)
		for (int i = 2; i < 4; i++) { g_ch[i].mpmax += 10; g_ch[i].mp = g_ch[i].mpmax; }
}

static void talk (int n)
{
	int who = AREA (g_area)->npcs[g_npc[n].def].who;
	for (int i = 0; i < NSAYS; i++)
	{
		const struct say *s = &says[i];
		if (s->who != who) continue;
		if (s->need >= 0 && !g_flag[s->need]) continue;
		if (s->nneed >= 0 && g_flag[s->nneed]) continue;
		if (s->item >= 0 && g_inv[s->item] < s->n) continue;
		if (s->kn && g_killc[s->kmon] < s->kn) continue;
		if (s->depth && g_abyss_max < s->depth) continue;
		dlg_open (who, folks[who].name);
		dlg_text (s->text);
		D.act = s->act;
		apply_say (s);
		sfx_talk ();
		return;
	}
}

static void dlg_choose (int c)
{
	if (!D.menu || c < 0 || c >= D.nch) return;
	switch (D.ch_kind[c])
	{
	case CH_BUY:
	{
		const struct ware *w = &wares[D.ch_arg[c]];
		if (g_gold < w->price) { say ("Pas assez d'or."); sfx_bump (); return; }
		g_gold -= w->price;
		g_inv[w->item]++;
		sfx_coin ();
		char b[160];
		snprintf (b, sizeof b, gf_tr ("Le groupe achète %s."), gf_tr (item_name (w->item, 0)));
		say (b);
		dlg_choices ();
		return;
	}
	case CH_GEAR:
	{
		int d = D.ch_arg[c];
		char b[160];
		if (g_gold < gear_price (d)) { say ("Pas assez d'or."); sfx_bump (); return; }
		if (!bag_add (d)) { say ("Le sac est plein."); sfx_bump (); return; }
		g_gold -= gear_price (d);
		sfx_coin ();
		snprintf (b, sizeof b, gf_tr ("Le groupe achète %s (I : le sac)."), gf_tr (gear[d].name));
		say (b);
		dlg_choices ();
		return;
	}
	case CH_SELL:
		if (g_inv[IT_GEM])
		{
			sayf (gf_tr ("Le marchand prend %d gemmes contre %d pièces d'or."), g_inv[IT_GEM], g_inv[IT_GEM] * GEM_PRICE);
			g_gold += g_inv[IT_GEM] * GEM_PRICE;
			g_inv[IT_GEM] = 0;
			sfx_coin ();
		}
		D.on = 0;
		bag_open (1);
		return;
	case CH_SELL_GEMS:
		if (!g_inv[IT_GEM]) { say ("Le groupe n'a pas de gemme à vendre."); return; }
		sayf (gf_tr ("Pim prend %d gemmes contre %d pièces d'or."), g_inv[IT_GEM], g_inv[IT_GEM] * GEM_PRICE);
		g_gold += g_inv[IT_GEM] * GEM_PRICE;
		g_inv[IT_GEM] = 0;
		sfx_coin ();
		dlg_choices ();
		return;
	case CH_ABYSS:
		D.on = 0;
		g_abyss_floor = D.ch_arg[c];
		g_next_area = A_ABYSS;
		g_next_ch = '<';
		g_fade = 1;
		sfx_stairs ();
		return;
	case CH_SLEEP:
		if (g_gold < inn_price (D.who)) { say ("Pas assez d'or."); sfx_bump (); return; }
		g_gold -= inn_price (D.who);
		for (int i = 0; i < 4; i++) { g_ch[i].hp = g_ch[i].hpmax; g_ch[i].mp = g_ch[i].mpmax; }
		say ("Une bonne nuit au Sanglier : le groupe repart frais et dispos. (Partie sauvegardée.)");
		sfx_heal ();
		D.on = 0;
		save_write ();
		return;
	case CH_BYE:
		D.on = 0;
		return;
	}
}

static void dlg_next (void)
{
	if (D.menu) return;
	if (D.screen + 1 < D.nscreen) { D.screen++; sfx_talk (); return; }
	if (D.act == ACT_SHOP || D.act == ACT_INN || D.act == ACT_ABYSS) { dlg_choices (); return; }
	D.on = 0;
	if (D.act == ACT_END)
	{						/* (la partie reste : l'Abime est toujours ouvert) */
		save_write ();
		g_state = GS_WIN;
		gp_bx = -1;
		g_tick = 0;
	}
	g_vdirty = 1;
}

/* une inscription, un panneau : un dialogue sans portrait */
static void read_text (const char *s)
{
	dlg_open (-1, 0);
	dlg_text (s);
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
	if (nx < 0 || ny < 0 || nx >= g_mw || ny >= g_mh) return;
	if (g_exit[ny][nx] && !exit_open (nx, ny))
	{
		const char *m = AREA (g_area)->exits[g_exit[ny][nx] - 1].msg;
		if (m) say (m);
		return;
	}
	if (is_thin (g_k[ny][nx]) && g_open[ny][nx] < 0.95f && k == 0)
	{
		int kk = g_k[ny][nx];
		if (kk == K_GATE) say ("Une grille de fer barre le passage.");
		else if (kk != K_DOOR) say ("Cette porte est fermée à clé.");
	}
	if (g_k[ny][nx] == K_WATER && k == 0) say ("L'eau est trop profonde et trop vive pour passer à gué.");
}

static const char *item_name (int t, int arg)
{
	static const char *const n[IT_ALL] = { "une potion de soin", "une potion de mana", "une clé de fer", "une clé d'or",
					       "une clé rouge", "une gemme", "une inscription", "une arme", "de l'or", "une herbe de lune",
					       "du minerai d'étoile", "la clé de la poterne", "la lettre de Maud", "une pièce d'équipement",
					       "l'anneau de Rhéa", "le filet de Loïc", "le calice des Veilleurs" };
	static const char *const w[WP_N] = { "l'Épée de l'aube", "le Bâton de braise", "les Dagues de vif-argent", "le Sceptre d'Ilse", "la Lame de l'aube" };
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
	case WP_DAWN: g_ch[0].dmin += 7; g_ch[0].dmax += 12; sayf (gf_tr ("%s prend la Lame de l'aube : sa lumière fait reculer les ombres."), ch_name[0]); break;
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
		if (I->t == IT_NOTE)
		{
			const char *t = AREA (g_area)->notes[I->arg];
			read_text (t ? t : "…");
			continue;
		}
		if (I->t == IT_WEAPON) { take_weapon (I->arg); sfx_levelup (); continue; }
		if (I->t == IT_GOLD) { g_gold += I->arg; sayf (gf_tr ("Le groupe ramasse %d pièces d'or."), I->arg); sfx_coin (); continue; }
		if (I->t == IT_GEAR)
		{
			char b[160];
			if (!bag_add (I->arg)) { I->alive = 1; n--; snprintf (b, sizeof b, gf_tr ("Le sac est plein : %s reste au sol (I : le sac)."), gf_tr (gear[I->arg].name)); say (b); continue; }
			snprintf (b, sizeof b, gf_tr ("Le groupe trouve : %s (I : le sac)."), gf_tr (gear[I->arg].name));
			say (b);
			sfx_pick ();
			continue;
		}
		if (I->t == IT_GEM) g_gems_total++;
		g_inv[I->t]++;
		char b[160];
		snprintf (b, sizeof b, gf_tr ("Le groupe ramasse %s."), gf_tr (item_name (I->t, I->arg)));
		say (b);
		if (I->t == IT_HERB) sayf (gf_tr ("Herbes de lune : %d sur 3."), g_inv[IT_HERB]);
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

static void drink (void)
{
	for (int i = 0; i < 4; i++)
		if (alive (i))
		{
			g_ch[i].hp += g_ch[i].hpmax * 2 / 5;
			if (g_ch[i].hp > g_ch[i].hpmax) g_ch[i].hp = g_ch[i].hpmax;
			g_ch[i].mp += g_ch[i].mpmax * 2 / 5;
			if (g_ch[i].mp > g_ch[i].mpmax) g_ch[i].mp = g_ch[i].mpmax;
		}
	say ("Le groupe boit une eau glacée : les forces reviennent.");
	sfx_heal ();
}

static void act (void)
{
	if (D.on) { if (D.menu) return; dlg_next (); return; }
	if (g_anim) { g_latch |= IN_ACT; return; }
	if (pick_up ()) return;
	int fx = g_px + dir_dx[g_dir], fy = g_py + dir_dy[g_dir];
	if (fx < 0 || fy < 0 || fx >= g_mw || fy >= g_mh) return;
	int np = npc_at (fx, fy);
	if (np >= 0) { talk (np); return; }
	int sc = scn_at (fx, fy);
	if (sc >= 0)
	{
		struct scen *S = &g_scn[sc];
		switch (S->t)
		{
		case SC_WELL: drink (); return;
		case SC_SIGN: { const char *t = AREA (g_area)->signs[S->arg]; read_text (t ? t : "…"); return; }
		case SC_CHEST:
		{
			const struct chestdef *C = &AREA (g_area)->chests[S->arg];
			S->t = SC_CHEST_OPEN;
			gs_note (300, 120, AKW_SAW, 50);
			if (C->gold) { g_gold += C->gold; sayf (gf_tr ("Le coffre contient %d pièces d'or."), C->gold); sfx_coin (); }
			if (C->item == IT_GEAR)
			{
				for (int k = 0; k < C->n; k++)
				{
					int d = gear_roll (area_level () + 1 + k);
					char b[160];
					snprintf (b, sizeof b, gf_tr (bag_add (d) ? "Le groupe trouve : %s (I : le sac)." : "Le sac est plein : %s reste au sol (I : le sac)."), gf_tr (gear[d].name));
					say (b);
				}
			}
			else if (C->n)
			{
				g_inv[C->item] += C->n;
				char b[160];
				snprintf (b, sizeof b, gf_tr ("Et %d × %s."), C->n, gf_tr (item_name (C->item, 0)));
				say (b);
			}
			g_vdirty = 1;
			return;
		}
		case SC_CHEST_OPEN: say ("Le coffre est vide."); return;
		case SC_ANVIL: say ("Une enclume encore tiède. Hilde n'est jamais loin."); return;
		case SC_STALL: say ("L'étal de Pim : fioles, herbes et babioles."); return;
		case SC_STONE: say ("Une pierre levée, couverte de runes qui luisent faiblement."); return;
		case SC_STATUE: say ("La statue d'un ancien seigneur de Hautebraise, l'épée levée."); return;
		}
	}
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
	if (k == K_WALL && dc == DC_FOUNT) { drink (); return; }
	if (k == K_WALL && dc == DC_HDOOR) { say ("Une maison du bourg. Les volets sont tirés : on parle aux gens dehors."); return; }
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
	if (k == K_LOCK1 || k == K_LOCK2 || k == K_LOCK3 || k == K_LOCK4)
	{
		int key = k == K_LOCK4 ? IT_POSTERN : IT_KEY1 + (k - K_LOCK1);
		static const char *const lock[4] = { "de fer", "d'or", "rouge", "de la poterne" };
		char b[160];
		if (g_inv[key] > 0)
		{
			g_inv[key]--;
			g_k[fy][fx] = K_DOOR;
			g_otgt[fy][fx] = 1;
			if (k == K_LOCK4) g_flag[F_POSTERN] = 1;
			sfx_unlock ();
			sfx_door ();
			snprintf (b, sizeof b, gf_tr ("La clé %s tourne dans la serrure."), gf_tr (lock[k - K_LOCK1]));
		}
		else
		{
			snprintf (b, sizeof b, gf_tr ("Cette porte est fermée à clé (une serrure %s)."), gf_tr (lock[k - K_LOCK1]));
			sfx_bump ();
		}
		say (b);
		return;
	}
	if (k == K_GATE) { say ("Une grille de fer. Un mécanisme doit la lever."); return; }
}

/* le plus blesse des heros debout (-1 : personne) */
static int most_hurt (void)
{
	int best = -1;
	float bf = 1;
	for (int j = 0; j < 4; j++)
		if (alive (j) && (float) g_ch[j].hp / (float) g_ch[j].hpmax < bf) { bf = (float) g_ch[j].hp / (float) g_ch[j].hpmax; best = j; }
	return best;
}

static int spend (int i, int mp)
{
	if (g_ch[i].mp >= mp) { g_ch[i].mp -= mp; return 1; }
	sayf (gf_tr ("%s n'a plus assez de mana."), ch_name[i]);
	g_ch[i].cd = 20;
	return 0;
}

/* la competence choisie de i -> passer a la suivante qui est ouverte */
static void ability_cycle (int i)
{
	int k = g_ab[i];
	do k = (k + 1) % 3;
	while (k && g_plev < ab_lv[k]);
	if (k == g_ab[i]) return;
	g_ab[i] = k;
	sayf ("%s : %s", ch_name[i], gf_tr (ab_name[i][k]));
	gs_note (500, 40, AKW_TRIANGLE, 50);
}

/* l'action du heros i : sa competence choisie */
static void hero_action (int i)
{
	struct champ *c = &g_ch[i];
	if (!alive (i) || c->cd > 0 || g_fade || D.on) return;
	if (g_rest) g_rest = 0;
	int fx = g_px + dir_dx[g_dir], fy = g_py + dir_dy[g_dir], ab = g_ab[i];
	int cd = cdmax_eff (c);
	float sx = (float) g_px + 0.5f + (float) dir_dx[g_dir] * 0.3f, sy = (float) g_py + 0.5f + (float) dir_dy[g_dir] * 0.3f;
	int boost = g_warcry > 0 ? 130 : 100;
	if (i <= 1 && !(i == 1 && ab == 2) && !(i == 0 && ab == 2))
	{						/* les coups au contact */
		int m = mon_at (fx, fy);
		c->cd = ab == 1 && i == 0 ? cd * 9 / 5 : cd;
		if (m < 0) { sfx_swing (); c->cd = cd / 2; return; }
		int dmg = rrange (c->dmin, c->dmax) * boost / 100;
		if (rnd (10) == 0) dmg = dmg * 2;			/* un coup heureux */
		if (i == 0 && ab == 1) dmg = dmg * 22 / 10;		/* coup puissant */
		if (i == 0 && (g_weap & (1 << WP_DAWN)) && g_mon[m].t == MO_BOSS) dmg = dmg * 3 / 2;	/* la Lame de l'aube */
		if (i == 1 && ab == 1) { g_mon[m].poison = 300; g_mon[m].pdmg = c->dmax / 2 + 1; }	/* la lame empoisonnee */
		mon_hurt (m, dmg);
		ga_burst (VX + VW / 2 + (i ? 30 : -30), VY + VH / 2 + 10, i == 1 && ab == 1 ? 0x0040E050 : 0x00E83020, 14, 3, 26, 3, 1);
		c->pop = dmg; c->popt = -40;				/* (le chiffre dans la vue) */
		return;
	}
	if (i == 0)
	{						/* le cri de guerre */
		g_warcry = 900;
		c->cd = 1800;
		say ("Brenna pousse un cri de guerre : le groupe frappe plus fort !");
		gs_note (180, 300, AKW_SAW, 90);
		gs_later (120, 240, 300, AKW_SAW, 80);
		return;
	}
	if (i == 1)
	{						/* les couteaux lances */
		c->cd = cd * 3 / 2;
		shoot (sx, sy, dir_dx[g_dir], dir_dy[g_dir], 0, rrange (c->dmin, c->dmax) * boost / 100, 2);
		sfx_swing ();
		return;
	}
	if (i == 2)
	{
		if (ab == 2)
		{					/* le bouclier sacre */
			if (!spend (2, MANA_SHIELD)) return;
			g_shield = 900;
			c->cd = 1800;
			say ("Un bouclier de lumière entoure le groupe.");
			sfx_heal ();
			return;
		}
		int best = most_hurt ();
		if (best < 0) { say ("Personne n'a besoin de soins."); c->cd = 20; return; }
		if (!spend (2, ab ? MANA_PRAYER : MANA_HEAL)) return;
		int h = rrange (c->dmin, c->dmax);
		for (int j = 0; j < 4; j++)
		{
			if (!alive (j) || (!ab && j != best)) continue;
			int v = ab ? h * 6 / 10 : h;
			g_ch[j].hp += v;
			if (g_ch[j].hp > g_ch[j].hpmax) g_ch[j].hp = g_ch[j].hpmax;
			pop (j, v, 1);
		}
		c->cd = ab ? cd * 3 / 2 : cd;
		sfx_heal ();
		return;
	}
	if (ab == 2)
	{						/* la pluie de feu : chaque ennemi en vue, a 4 cases */
		if (!spend (3, MANA_RAIN)) return;
		int n = 0;
		for (int m = 0; m < g_nmon; m++)
		{
			struct mon *M = &g_mon[m];
			if (!M->alive || M->dying || abs (M->x - g_px) + abs (M->y - g_py) > 4 || !los (g_px, g_py, M->x, M->y)) continue;
			mon_hurt (m, rrange (c->dmin, c->dmax) * 8 / 10 * boost / 100);
			n++;
		}
		c->cd = cd * 2;
		ga_burst (VX + VW / 2, VY + 40, 0x00FF9020, 60, 5, 40, 3, 2);
		sfx_boom ();
		if (!n) say ("La pluie de feu ne trouve aucun ennemi.");
		return;
	}
	if (!spend (3, ab ? MANA_FROST : MANA_FIRE)) return;
	c->cd = cd;
	shoot (sx, sy, dir_dx[g_dir], dir_dy[g_dir], 0, rrange (c->dmin, c->dmax) * (ab ? 7 : 10) / 10 * boost / 100, ab ? 1 : 0);
	if (ab) gs_note (900, 160, AKW_SINE, 70); else sfx_fire ();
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

/* ---- la sauvegarde du monde ----------------------------------------------------------------------------------- */
#define SAVE_DIR	"HOME:/undervault"
#define SAVE_FILE	"HOME:/undervault/save.txt"

static char *g_sbuf;				/* (le texte de la sauvegarde) */
#define SBUF		(512u << 10)

static int hexv (char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'z' ? c - 'a' + 10 : -1; }
static char hexc (int v) { return (char) (v < 10 ? '0' + v : 'a' + v - 10); }

static void save_write (void)
{
	area_store ();
	char *b = g_sbuf, *e = g_sbuf + SBUF - 256;
	b += snprintf (b, (size_t) (e - b), "undervault 2\narea %d %d %d %d\nparty %d %d %d %d %d %d %lu\nflags ", g_area, g_px, g_py, g_dir,
		       g_xp, g_plev, g_gold, g_weap, g_kills, g_gems_total, g_time);
	for (int i = 0; i < NFLAGS; i++) *b++ = (char) ('0' + g_flag[i]);
	b += snprintf (b, (size_t) (e - b), "\ninv");
	for (int i = 0; i < IT_ALL; i++) b += snprintf (b, (size_t) (e - b), " %d", g_inv[i]);
	for (int i = 0; i < 4; i++)
	{
		const struct champ *c = &g_ch[i];
		b += snprintf (b, (size_t) (e - b), "\nch %d %d %d %d %d %d %d %d", c->hp, c->hpmax, c->mp, c->mpmax, c->cdmax, c->dmin, c->dmax, c->def);
	}
	b += snprintf (b, (size_t) (e - b), "\nbag");
	for (int i = 0; i < BAGN; i++) b += snprintf (b, (size_t) (e - b), " %d", g_bag[i]);
	b += snprintf (b, (size_t) (e - b), "\neq");
	for (int h = 0; h < 4; h++) for (int k = 0; k < SL_N; k++) b += snprintf (b, (size_t) (e - b), " %d", g_eq[h][k]);
	b += snprintf (b, (size_t) (e - b), "\nab %d %d %d %d", g_ab[0], g_ab[1], g_ab[2], g_ab[3]);
	b += snprintf (b, (size_t) (e - b), "\nabyss %d %d %lu\nkills", g_abyss_floor, g_abyss_max, g_abseed);
	for (int i = 0; i < MO_ALL; i++) b += snprintf (b, (size_t) (e - b), " %d", g_killc[i]);
	for (int a = 0; a < NAREAS && b < e - 16384; a++)
	{
		const struct astate *S = &g_ast[a];
		if (!S->saved) continue;
		b += snprintf (b, (size_t) (e - b), "\nA %d", a);
		static const char tags[5] = { 'k', 'd', 's', 'o', 't' };
		for (int t = 0; t < 5; t++)
		{
			b += snprintf (b, (size_t) (e - b), "\n%c ", tags[t]);
			for (int y = 0; y < MH; y++)
				for (int x = 0; x < MW; x++)
				{
					int v = t == 0 ? S->k[y][x] : t == 1 ? S->dc[y][x] : t == 2 ? S->seen[y][x] : t == 3 ? S->open[y][x] : S->trig[y][x] + 1;
					*b++ = hexc (v & 31);
				}
		}
		b += snprintf (b, (size_t) (e - b), "\ni ");
		for (int i = 0; i < MAXITEM; i++) *b++ = (char) ('0' + S->item[i]);
		b += snprintf (b, (size_t) (e - b), "\nm ");
		for (int i = 0; i < MAXMON; i++) *b++ = (char) ('0' + S->mon[i]);
		b += snprintf (b, (size_t) (e - b), "\nc ");
		for (int i = 0; i < MAXSCEN; i++) *b++ = hexc (S->scn[i] & 31);
	}
	*b++ = '\n';
	mkdir ("HOME:", 0755);
	mkdir (SAVE_DIR, 0755);
	int fd = open (SAVE_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (fd < 0) return;
	if (write (fd, g_sbuf, (size_t) (b - g_sbuf)) != b - g_sbuf) { }
	close (fd);
	g_has_save = 1;
	g_save_area = g_area;
}

/* -> 1 : lue (le groupe, les drapeaux, les lieux) ; only_peek : seulement le lieu (le titre) */
static int save_read (int only_peek)
{
	int fd = open (SAVE_FILE, O_RDONLY);
	if (fd < 0) return 0;
	long n = 0, r;
	while (n < (long) SBUF - 1 && (r = read (fd, g_sbuf + n, SBUF - 1 - (size_t) n)) > 0) n += r;	/* (d'un bloc : chaque read est un aller-retour) */
	close (fd);
	if (n <= 0) return 0;
	g_sbuf[n] = 0;
	char *p = g_sbuf;
	int area = -1, px = 0, py = 0, dir = 0;
	if (!strncmp (p, "undervault 1", 12))
	{						/* (la version 1 : un niveau d'Undervault ; l'histoire est menee jusqu'au chateau) */
		char *l = strstr (p, "\nlevel ");
		if (!l) return 0;
		int lv = atoi (l + 7);
		if (lv < 0 || lv > 3) return 0;
		if (only_peek) { g_save_area = A_UV1 + lv; return 1; }
		party_new ();
		for (int f = 0; f <= F_POSTERN; f++) g_flag[f] = 1;
		l = strstr (p, "\nxp ");
		if (l) sscanf (l + 4, "%d %d", &g_xp, &g_plev);
		l = strstr (p, "\nweap ");
		if (l) g_weap = atoi (l + 6);
		l = strstr (p, "\ninv");
		if (l) { char *q = l + 4; for (int i = 0; i < IT_N; i++) g_inv[i] = (int) strtol (q, &q, 10); }
		int ch = 0;
		for (l = strstr (p, "\nch "); l && ch < 4; l = strstr (l + 1, "\nch "))
		{
			struct champ *c = &g_ch[ch++];
			sscanf (l + 4, "%d %d %d %d %d %d %d", &c->hp, &c->hpmax, &c->mp, &c->mpmax, &c->cdmax, &c->dmin, &c->dmax);
		}
		g_save_area = A_UV1 + lv;
		memset (g_eq, 0, sizeof g_eq);
		g_area = -100 - lv;				/* (enter_game le lit : l'escalier du haut de ce niveau) */
		return ch == 4;
	}
	if (strncmp (p, "undervault 2", 12)) return 0;
	char *l = strstr (p, "\narea ");
	if (!l || sscanf (l + 6, "%d %d %d %d", &area, &px, &py, &dir) != 4 || area < 0 || area >= NAREAS) return 0;
	g_save_area = area;
	if (only_peek) return 1;
	party_new ();
	l = strstr (p, "\nparty ");
	if (l) sscanf (l + 7, "%d %d %d %d %d %d %lu", &g_xp, &g_plev, &g_gold, &g_weap, &g_kills, &g_gems_total, &g_time);
	l = strstr (p, "\nflags ");
	if (l) for (int i = 0; i < NFLAGS && (l[7 + i] == '0' || l[7 + i] == '1'); i++) g_flag[i] = (unsigned char) (l[7 + i] - '0');
	l = strstr (p, "\ninv");
	if (l) { char *q = l + 4; for (int i = 0; i < IT_ALL; i++) g_inv[i] = (int) strtol (q, &q, 10); }
	int ch = 0;
	for (l = strstr (p, "\nch "); l && ch < 4; l = strstr (l + 1, "\nch "))
	{
		struct champ *c = &g_ch[ch++];
		c->def = 0;
		sscanf (l + 4, "%d %d %d %d %d %d %d %d", &c->hp, &c->hpmax, &c->mp, &c->mpmax, &c->cdmax, &c->dmin, &c->dmax, &c->def);
	}
	memset (g_bag, 0, sizeof g_bag);
	l = strstr (p, "\nbag");
	if (l) { char *q = l + 4; for (int i = 0; i < BAGN; i++) { int v = (int) strtol (q, &q, 10); g_bag[i] = v > 0 && v <= NGEAR ? v : 0; } }
	memset (g_eq, 0, sizeof g_eq);			/* (les forces des pieces sont deja dans celles des heros) */
	l = strstr (p, "\neq");
	if (l)
	{
		char *q = l + 3;
		for (int h = 0; h < 4; h++) for (int k = 0; k < SL_N; k++) { int v = (int) strtol (q, &q, 10); g_eq[h][k] = v > 0 && v <= NGEAR ? v : 0; }
	}
	l = strstr (p, "\nab ");
	if (l) sscanf (l + 4, "%d %d %d %d", &g_ab[0], &g_ab[1], &g_ab[2], &g_ab[3]);
	for (int h = 0; h < 4; h++) if (g_ab[h] < 0 || g_ab[h] > 2) g_ab[h] = 0;
	l = strstr (p, "\nabyss ");
	if (l) sscanf (l + 7, "%d %d %lu", &g_abyss_floor, &g_abyss_max, &g_abseed);
	if (g_abyss_floor < 1) g_abyss_floor = 1;
	l = strstr (p, "\nkills");
	if (l) { char *q = l + 6; for (int i = 0; i < MO_ALL; i++) g_killc[i] = (int) strtol (q, &q, 10); }
	for (l = strstr (p, "\nA "); l; l = strstr (l + 1, "\nA "))
	{
		int a = atoi (l + 3);
		if (a < 0 || a >= NAREAS) continue;
		struct astate *S = &g_ast[a];
		S->saved = 1;
		char *q = l + 3;
		for (int t = 0; t < 8; t++)
		{
			q = strchr (q, '\n');
			if (!q) break;
			q++;
			char tag = q[0];
			const char *v = q + 2;
			if (tag && strchr ("kdsot", tag))
				for (int y = 0; y < MH; y++)
					for (int x = 0; x < MW; x++)
					{
						int h = hexv (*v);
						if (h < 0) h = 0; else v++;
						if (tag == 'k') S->k[y][x] = (unsigned char) h;
						else if (tag == 'd') S->dc[y][x] = (unsigned char) h;
						else if (tag == 's') S->seen[y][x] = (unsigned char) h;
						else if (tag == 'o') S->open[y][x] = (unsigned char) h;
						else S->trig[y][x] = (signed char) (h - 1);
					}
			else if (tag == 'i') for (int i = 0; i < MAXITEM && v[i] >= '0' && v[i] <= '1'; i++) S->item[i] = (unsigned char) (v[i] - '0');
			else if (tag == 'm') for (int i = 0; i < MAXMON && v[i] >= '0' && v[i] <= '1'; i++) S->mon[i] = (unsigned char) (v[i] - '0');
			else if (tag == 'c') for (int i = 0; i < MAXSCEN && hexv (v[i]) >= 0; i++) S->scn[i] = (unsigned char) hexv (v[i]);
		}
	}
	g_area = -1;
	g_px = px; g_py = py; g_dir = dir & 3;
	g_save_area = area;
	return ch == 4;
}

/* ---- les lieux, les passages ---------------------------------------------------------------------------------- */
/* entrer dans le lieu n : par son passage ch (le groupe a cote, le dos au passage), ou a la case (x, y) (ch = 0) */
static void enter_area (int n, int ch, int x, int y, int dir)
{
	area_store ();
	load_area (n);
	area_apply (n);
	compute_light ();
	if (ch)
	{
		for (int cy = 0; cy < g_mh; cy++)
			for (int cx = 0; cx < g_mw; cx++)
				if (g_exit[cy][cx] && AREA (n)->exits[g_exit[cy][cx] - 1].ch == ch)
				{
					x = cx; y = cy; dir = 0;
					for (int k = 0; k < 4; k++)
						if (walkable (cx + dir_dx[k], cy + dir_dy[k])) { x = cx + dir_dx[k]; y = cy + dir_dy[k]; dir = k; break; }
				}
	}
	g_px = x; g_py = y; g_dir = dir;
	g_ang = (float) g_dir * 1.5707963f - 1.5707963f;
	for (int i = 0; i < 4; i++) { g_ch[i].cd = 0; g_ch[i].flash = 0; g_ch[i].popt = 0; }
	g_state = GS_PLAY;
	gp_bx = VX + VW - 32;
	g_banner = 200;
	g_rest = 0;
	g_map = 0;
	g_journal = 0;
	g_hurt = 0;
	g_latch = 0;
	D.on = 0;
	ga_parts_clear ();
	compute_dist ();
	gf_still = 0;
	g_vdirty = 1;
}

static void use_exit (int x, int y)
{
	const struct exitdef *E = &AREA (g_area)->exits[g_exit[y][x] - 1];
	g_next_area = E->to;
	g_next_ch = E->to_ch;
	if (g_area == A_ABYSS)
	{						/* l'etage suivant, le precedent, ou Fort-Gael */
		if (E->ch == '>') { g_abyss_floor++; g_next_area = A_ABYSS; g_next_ch = '<'; }
		else if (g_abyss_floor > 1) { g_abyss_floor--; g_next_area = A_ABYSS; g_next_ch = '>'; }
		else { g_next_area = A_FORT; g_next_ch = '{'; }
	}
	else if (E->to == A_ABYSS) g_abyss_floor = 1;
	g_fade = 1;
	if (g_k[y][x] == K_STAIRS) sfx_stairs ();
	else sfx_step ();
}

static void new_game (void)
{
	party_new ();
	for (int i = 0; i < NMSG; i++) g_msgt[i] = 0;
	enter_area (START_AREA, START_EXIT, 0, 0, 0);
	save_write ();
	say ("Le groupe arrive à Valcendre par la route du sud. Maud, l'Ancienne, l'attend sur la place.");
}

static void continue_game (void)
{
	if (!save_read (0)) { new_game (); return; }
	for (int i = 0; i < NMSG; i++) g_msgt[i] = 0;
	if (g_area <= -100) { int lv = -100 - g_area; g_area = -1; enter_area (A_UV1 + lv, '<', 0, 0, 0); return; }
	int x = g_px, y = g_py, d = g_dir;
	enter_area (g_save_area, 0, x, y, d);
	say ("Le groupe reprend sa route.");
}

static void goto_title (void)
{
	g_state = GS_TITLE;
	g_has_save = save_read (1);
	g_tsel = g_has_save ? 1 : 0;
	gp_bx = -1;
	g_area = -1;
	load_area (A_VILLAGE);
	compute_light ();
	g_px = 14; g_py = 9;				/* (le titre : la place du bourg) */
	for (int i = 0; i < g_nmon; i++) g_mon[i].alive = 0;
	ga_parts_clear ();
	D.on = 0;
	gf_still = 0;
}

static void boss_dead (int t)
{
	if (t == MO_RATQUEEN) { g_flag[F_RATQUEEN] = 1; say ("La reine des rats s'effondre dans un dernier couinement. Son nid doit cacher quelque chose."); return; }
	if (t == MO_YSME)
	{
		g_flag[F_YSME] = 1;
		say ("Ysmé se dissout en une eau noire. La deuxième Braise siffle… et s'éteint. Retournez voir Rhéa, à Fort-Gaël.");
		return;
	}
	if (t == MO_ASCHAR)
	{
		g_flag[F_ASCHAR] = 1;
		say ("Aschar hurle, et la Couronne de Cendre se brise. La dernière Braise s'éteint dans un souffle froid.");
		g_fade = -150;				/* (le retour au bourg, apres un temps) */
		return;
	}
	g_flag[F_BOSS] = 1;
	say ("Vorgath s'effondre dans un torrent de cendres. La Braise vacille… et s'éteint.");
	g_fade = -150;					/* (negatif : le retour au bourg, apres un temps) */
}

static void arrive (void)
{
	if (g_exit[g_py][g_px]) { use_exit (g_px, g_py); return; }
	int k = g_k[g_py][g_px];
	if (k == K_PLATE && g_trig[g_py][g_px] >= 0)
	{
		gate_set (g_trig[g_py][g_px], 1);
		g_trig[g_py][g_px] = -1;
		gs_note (120, 60, AKW_SQUARE, 70);
		gs_later (100, 80, 300, AKW_NOISE, 70);
		say ("La dalle s'enfonce avec un déclic sourd. Une grille se lève au loin.");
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
	g_flick = 1;
	if ((g_tick & 7) == 0) g_fframe = (int) rnd (NFLAME);
	if ((g_tick & 3) == 0) g_wofs = (g_wofs + 1) & TM;
}

static void step (void)
{
	g_tick++;
	for (int i = 0; i < NMSG; i++) if (g_msgt[i] > 0) g_msgt[i]--;
	ga_parts_step ();
	if (g_state == GS_TITLE) { step_title (); return; }
	if (g_state == GS_DEAD || g_state == GS_WIN) return;
	if (g_state != GS_PLAY) return;
	/* la torche vacille ; les flammes des murs ; l'eau */
	if ((g_tick & 3) == 0)
	{
		g_flick = 0.93f + 0.07f * sinf ((float) g_tick * 0.23f) * sinf ((float) g_tick * 0.071f) + (float) rnd (100) * 0.0004f;
		if (g_akind != AK_OUT) g_vdirty = 1;
		g_wofs = (g_wofs + 1) & TM;
	}
	if ((g_tick & 7) == 0) { g_fframe = (int) rnd (NFLAME); g_vdirty = 1; }
	if (g_banner > 0) g_banner--;
	if (g_hurt > 0) g_hurt--;
	/* un passage : l'image s'assombrit, l'autre lieu, elle s'eclaircit */
	if (g_fade > 0)
	{
		g_fade++;
		if (g_fade == 45)
		{
			enter_area (g_next_area, g_next_ch, 0, 0, 0);
			for (int i = 0; i < 4; i++)		/* (les heros tombes se relevent en changeant de lieu) */
				if (!alive (i)) { g_ch[i].hp = g_ch[i].hpmax / 3; sayf (gf_tr ("%s se relève, affaibli."), ch_name[i]); }
			save_write ();
			g_fade = 46;
		}
		if (g_fade >= 90) g_fade = 0;
		g_vdirty = 1;
		if (g_fade > 0 && g_fade < 46) return;
	}
	if (g_fade < 0 && ++g_fade == 0)
	{						/* Vorgath vaincu : une lumiere ramene le groupe au bourg */
		g_next_area = A_VILLAGE;
		g_next_ch = 'v';
		g_fade = 1;
		say ("Une lumière blanche emporte le groupe hors des souterrains… Valcendre ! Maud vous attend.");
	}
	if (D.on || g_bagui) return;			/* (un dialogue, le sac : le monde attend) */
	g_time++;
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
	if (g_warcry > 0) g_warcry--;
	if (g_shield > 0) g_shield--;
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

static void blend_rect (long x, long y, long w, long h, uint32_t c, uint32_t a)
{
	for (long j = y < 0 ? 0 : y; j < y + h && j < GF_H; j++)
		for (long i = x < 0 ? 0 : x; i < x + w && i < GF_W; i++)
			gf_dst[j * GF_W + i] = ga_mix (gf_dst[j * GF_W + i], c, a);
}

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

static void arc (float cx, float cy, float r, float a0, float a1, float th, uint32_t col)
{
	for (float a = a0; a <= a1; a += 0.03f)
		gf_rect ((long) (cx + cosf (a) * r - th / 2), (long) (cy + sinf (a) * r - th / 2), (long) th, (long) th, col);
}

/* ce qui se voit dans la vue : les sprites du monde */
static void add_sprites (void)
{
	for (int i = 0; i < g_nscn; i++)
	{
		const struct scen *S = &g_scn[i];
		float s = scdefs[S->t].size;
		bb_add ((float) S->x + 0.5f, (float) S->y + 0.5f, s, 0, g_sspr[S->t], 0, 0);
	}
	for (int i = 0; i < g_nnpc; i++)
		if (npc_visible (i))
		{
			int who = AREA (g_area)->npcs[g_npc[i].def].who;
			bb_add ((float) g_npc[i].x + 0.5f, (float) g_npc[i].y + 0.5f, who == N_TOBIN ? 0.88f : 0.9f, 0, g_nspr[who], 0, 0);
		}
	for (int i = 0; i < g_nitem; i++)
	{
		const struct item *I = &g_item[i];
		if (!I->alive) continue;
		const gf_sprite_t *s = I->t == IT_WEAPON ? g_wspr[I->arg] : I->t == IT_GOLD ? g_sspr[SC_GOLD] : I->t == IT_GEAR ? g_gicon[gear[I->arg].icon] : item_sprite (I->t);
		bb_add ((float) I->x + 0.5f + I->ox, (float) I->y + 0.5f + I->oy, 0.2f, 0.0f, s, 0, 0);
	}
	for (int i = 0; i < g_nmon; i++)
	{
		const struct mon *m = &g_mon[i];
		if (!m->alive) continue;
		const struct mtype *T = &mtypes[m->t];
		float k = m->mvlen ? (float) m->mv / (float) m->mvlen : 0;
		float x = (float) m->x + ((float) m->fx - (float) m->x) * k + 0.5f, y = (float) m->y + ((float) m->fy - (float) m->y) * k + 0.5f;
		float size = T->size, z = T->z;
		float bob = sinf ((float) (g_tick + (unsigned long) i * 37) * (m->t == MO_SPECTRE ? 0.06f : m->t == MO_BAT ? 0.25f : 0.11f));
		if (m->t == MO_SLIME) size *= 1 + 0.05f * bob;
		if (m->t == MO_SPECTRE) z += 0.04f * bob;
		if (m->t == MO_BAT) z += 0.06f * bob;
		if (m->atk > 8)
		{
			float ax = (float) g_px + 0.5f - x, ay = (float) g_py + 0.5f - y;
			x += ax * 0.12f; y += ay * 0.12f;
		}
		int fl = (m->flash > 0 ? SF_FLASH : 0) | (m->dying ? SF_FADE : 0);
		int fr = m->atk > 0 ? 1 : 0;
		if (m->t == MO_BAT) fr = (g_tick / 6 + (unsigned long) i) & 1;	/* (ses ailes battent) */
		bb_add (x, y, size, z, mon_sprite (m->t, fr), fl, m->dying ? (float) m->dying / 40.0f : 1);
	}
	for (int i = 0; i < MAXPROJ; i++)
	{
		const struct proj *p = &g_proj[i];
		if (!p->alive) continue;
		float s = p->alive > 1 ? 0.2f + 0.012f * (float) p->alive : 0.16f;
		bb_add (p->x, p->y, s, 0.5f - s / 2, g_pspr[p->kind], p->kind == 2 ? 0 : SF_GLOW, 1);
	}
}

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
		long bx = x + 131, by = y + 7;
		int ready = alive (i) && c->cd == 0;
		ga_panel (bx, by, 31, 52, 6, ready ? 0x00403A30 : 0x00242020, 0x00201C18, 250, ready ? ga_mix (acc, 0x00806A50, 128) : 0x00403830);
		ga_ablit (bx + 3, by + 13, g_abemb[i][g_ab[i]]);
		gf_dst = gf_frame;
		if (c->cd > 0) { long h = 50L * c->cd / (c->cd > cdmax_eff (c) ? c->cd : cdmax_eff (c)); blend_rect (bx + 1, by + 1, 29, h, 0, 150); }
		if (!alive (i)) blend_rect (bx + 1, by + 1, 29, 50, 0, 170);
		ga_num ((unsigned long) (i + 1), bx + 27, by + 37, g_digs, 2);
		if (c->popt > 0)
		{
			long py = y + 10 - (50 - c->popt) / 3;
			ga_num ((unsigned long) c->pop, x + 26, py, c->popc ? g_digg : g_digr, 1 | 4);
		}
	}
}

/* le sac : soin, mana, cles, or, puis deux objets de quete */
static void draw_inventory (void)
{
	int extra[2] = { -1, -1 }, ne = 0;
	static const int q[] = { IT_HERB, IT_ORE, IT_POSTERN, IT_LETTER, IT_RING, IT_NET, IT_RELIC, IT_GEM };
	for (int i = 0; i < 8 && ne < 2; i++) if (g_inv[q[i]] > 0) extra[ne++] = q[i];
	for (int i = 0; i < 6; i++)
	{
		long x = SLOT_X + i * SLOT_S, y = BY;
		int t = i == 0 ? IT_HEAL : i == 1 ? IT_MANA : i == 2 ? -2 : i == 3 ? IT_GOLD : extra[i - 4];
		int n = t >= 0 ? (t == IT_GOLD ? g_gold : g_inv[t]) : t == -2 ? g_inv[IT_KEY1] + g_inv[IT_KEY2] + g_inv[IT_KEY3] : 0;
		ga_panel (x, y, SLOT_W, SLOT_H, 8, 0x002C2622, 0x00181412, 236, n ? 0x00605448 : 0x00383028);
		if (t == -2)
		{					/* les cles : chacune decalee */
			int k = 0;
			for (int j = 0; j < 3; j++) if (g_inv[IT_KEY1 + j]) { ga_ablit (x + 9, y + 2 + k * 9, g_ispr[IT_KEY1 + j]); k++; }
			if (!k) ga_shadow (x + 9, y + 6, g_ispr[IT_KEY1]);
		}
		else if (t >= 0)
		{
			const gf_sprite_t *s = item_sprite (t);
			if (n) ga_ablit (x + 9, y + 6, s); else ga_shadow (x + 9, y + 6, s);
		}
		if (n && t == IT_GOLD) ga_num ((unsigned long) n, x + SLOT_W / 2, y + 30, g_dig, 1 | 4);
		else if (n && t != -2) ga_num ((unsigned long) n, x + SLOT_W - 6, y + 40, g_dig, 2 | 4);
		const gf_sprite_t *lab = i < 2 ? g_tkeys[i] : i == 2 ? g_tkeys[2] : i == 3 ? g_tx[TX_GOLD] : 0;
		if (lab) ga_ablit_c (x + SLOT_W / 2, y + SLOT_H - 18, lab);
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
	if (g_exit[y][x]) return 0x00F0C850;
	if (k == K_WALL || k == K_SECRET)
	{
		int d = g_dc[y][x], t = g_wt[y][x];
		if (d == DC_TORCH) return 0x00C08040;
		if (d == DC_FOUNT) return 0x004A8AC8;
		if (d == DC_LEVER_UP || d == DC_LEVER_DN) return 0x00C04030;
		if (d == DC_HDOOR) return 0x00A87040;
		if (t == TX_TREES) return 0x002E5A26;
		if (t == TX_HOUSE) return 0x00B0A080;
		return 0x00807870;
	}
	if (k == K_WATER) return 0x002A5A80;
	if (k == K_GATE) return g_open[y][x] > 0.9f ? 0x00403C38 : 0x00788090;
	if (k == K_DOOR) return g_open[y][x] > 0.9f ? 0x00705030 : 0x00A87040;
	if (k == K_LOCK1 || k == K_LOCK2 || k == K_LOCK3) return key_col[k - K_LOCK1];
	if (k == K_LOCK4) return 0x005A5E66;
	if (k == K_PLATE) return 0x00585048;
	int s = scn_at (x, y);
	if (s >= 0 && scdefs[g_scn[s].t].block) return g_scn[s].t == SC_TREE ? 0x002E5A26 : 0x00686058;
	return g_akind == AK_OUT ? 0x003E4A34 : 0x00403C38;
}

static void draw_map_cells (long ox, long oy, int cs, int x0, int y0, int nx, int ny)
{
	for (int j = 0; j < ny; j++)
		for (int i = 0; i < nx; i++)
		{
			int x = x0 + i, y = y0 + j;
			if (x < 0 || y < 0 || x >= g_mw || y >= g_mh || !g_seen[y][x]) continue;
			long px = ox + i * cs, py = oy + j * cs;
			int full = g_k[y][x] == K_WALL;
			gf_rect (px, py, cs - !full, cs - !full, cell_color (x, y));
		}
	for (int i = 0; i < g_nitem; i++)
	{
		const struct item *I = &g_item[i];
		int x = I->x - x0, y = I->y - y0;
		if (!I->alive || !g_seen[I->y][I->x] || x < 0 || y < 0 || x >= nx || y >= ny) continue;
		gf_rect (ox + x * cs + cs / 2 - 1, oy + y * cs + cs / 2 - 1, 3, 3, I->t == IT_NOTE ? 0x00E8D8A8 : 0x0060E0F0);
	}
	for (int i = 0; i < g_nnpc; i++)
	{
		int x = g_npc[i].x - x0, y = g_npc[i].y - y0;
		if (!npc_visible (i) || !g_seen[g_npc[i].y][g_npc[i].x] || x < 0 || y < 0 || x >= nx || y >= ny) continue;
		gf_rect (ox + x * cs + cs / 2 - 2, oy + y * cs + cs / 2 - 2, 4, 4, 0x0060F070);
	}
	for (int i = 0; i < g_nmon; i++)
	{
		const struct mon *m = &g_mon[i];
		int x = m->x - x0, y = m->y - y0;
		if (!m->alive || m->dying || x < 0 || y < 0 || x >= nx || y >= ny) continue;
		if (!g_seen[m->y][m->x] || abs (m->x - g_px) + abs (m->y - g_py) > 5 || !los (g_px, g_py, m->x, m->y)) continue;
		gf_rect (ox + x * cs + cs / 2 - 2, oy + y * cs + cs / 2 - 2, 4, 4, 0x00F04030);
	}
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
	ga_ablit (VX + 12 + (long) g_tx[TX_MAPT][0] + 6, VY + 11, g_tname[g_area]);
	ga_ablit (VX + VW - (long) g_tx[TX_MAPH][0] - 44, VY + 12, g_tx[TX_MAPH]);
}

/* le journal : fait a son ouverture (une reserve de textes), dessine a chaque image */
#define JMAX		64
static gf_sprite_t *g_jl[JMAX];
static int g_jdone[JMAX], g_jn;
static void journal_make (void)
{
	dyn_reset ();
	g_jn = 0;
	for (int i = 0; i < NQUESTS; i++)
	{
		const struct quest *Q = &quests[i];
		if (!g_flag[Q->start]) continue;
		int done = g_flag[Q->done];
		g_jdone[g_jn] = done;
		g_jl[g_jn++] = dyn_text (Q->name, 14, 1, done ? 0x0090C890 : 0x00FFF0C8, done ? 0x0070A870 : 0x00E8C890);
		if (!done)
		{
			char lines[3][200];
			int nl = wrap (gf_tr (Q->todo), VW - 60, 12, lines, 3);
			for (int k = 0; k < nl && g_jn < JMAX - 1; k++) { g_jdone[g_jn] = 2; g_jl[g_jn++] = dyn_text (lines[k], 12, 0, 0x00D8CCB8, 0x00B8AC98); }
		}
	}
	if (!g_jn) { g_jdone[0] = 2; g_jl[g_jn++] = dyn_text ("Aucune quête pour l'instant. Parlez aux gens du bourg.", 12, 0, 0x00D8CCB8, 0x00B8AC98); }
	char b[120];
	if (g_abyss_max)
	{
		snprintf (b, sizeof b, gf_tr ("L'Abîme : jusqu'à l'étage %d"), g_abyss_max);
		g_jdone[g_jn] = 2;
		g_jl[g_jn++] = dyn_text (b, 12, 0, 0x00C0A0FF, 0x009080D0);
	}
	snprintf (b, sizeof b, gf_tr ("Or : %d   Expérience : %d (niveau %d, prochain à %d)"), g_gold, g_xp, g_plev, xp_need (g_plev));
	g_jdone[g_jn] = 2;
	g_jl[g_jn++] = dyn_text (b, 12, 0, 0x00E8C060, 0x00C8A040);
}
static void draw_journal (void)
{
	blend_rect (VX, VY, VW, VH, 0x00140E0A, 232);
	ga_ablit (VX + 12, VY + 8, g_tx[TX_JOUR]);
	ga_ablit (VX + VW - (long) g_tx[TX_MAPH][0] - 44, VY + 12, g_tx[TX_MAPH]);
	long y = VY + 40;
	for (int i = 0; i < g_jn && g_jl[i]; i++)
	{
		long x = VX + 16 + (g_jdone[i] == 2 ? 18 : 0);
		if (g_jdone[i] == 1) gf_rect (VX + 16, y + 9, 10, 2, 0x0090C890);
		else if (g_jdone[i] == 0) gf_rect (VX + 18, y + 6, 6, 6, 0x00E8C060);
		ga_ablit (x + (g_jdone[i] == 2 ? 0 : 16), y, g_jl[i]);
		y += g_jdone[i] == 2 ? 16 : 20;
		if (i + 1 == g_jn - 1) y = VY + VH - 26;		/* (la derniere ligne : l'or, en bas) */
	}
}

/* la boite de dialogue, en bas de la vue */
static void draw_dialog (void)
{
	long h = D.menu ? 30 + D.nch * 19 : 110, x = VX + 8, y = VY + VH - h - 8, w = VW - 16;
	if (D.menu && D.nch <= 2) { h = 110; y = VY + VH - h - 8; }
	ga_panel (x + 3, y + 5, (unsigned long) w, (unsigned long) h, 12, 0, 0, 120, 0);
	ga_panel (x, y, (unsigned long) w, (unsigned long) h, 12, 0x00302820, 0x00181210, 246, 0x00A08050);
	long tx = x + 14;
	if (D.who >= 0)
	{
		ga_ablit (x + 10, y + 10, g_nface[D.who]);
		tx = x + 60;
	}
	if (D.name) ga_ablit (tx, y + 6, D.name);
	long ty = y + (D.name ? 26 : 12);
	if (D.menu)
	{
		for (int i = 0; i < D.nch; i++)
			if (D.ch_text[i]) ga_ablit (tx, ty + i * 19, D.ch_text[i]);
		return;
	}
	for (int i = 0; i < D.nl[D.screen]; i++)
		if (D.lines[D.screen][i]) ga_ablit (tx, ty + i * 18, D.lines[D.screen][i]);
	if ((g_tick / 30) & 1) ga_ablit (x + w - (long) g_tx[TX_NEXT][0] - 10, y + h - 18, g_tx[TX_NEXT]);
}

static void draw_messages (void)
{
	long y = VY + VH - 26;
	int shown = 0;
	if (D.on || g_bagui) return;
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
	else if (g_journal) draw_journal ();
	draw_messages ();
	if (D.on) draw_dialog ();
	if (g_banner > 0 && !g_map && !g_journal && g_area >= 0)
	{
		const gf_sprite_t *s = g_tnameb[g_area];
		if (g_banner > 30 || (g_banner & 2))
		{
			ga_show (s, VX + VW / 2, VY + 24);
			if (g_area == A_ABYSS) ga_num ((unsigned long) g_abyss_floor, VX + VW / 2, VY + 58, g_digb, 1 | 4);
		}
	}
	if (g_hurt) draw_hurt ();
	if (g_bagui) draw_bag ();
	{						/* les effets en cours : en haut a gauche de la vue */
		long ex = VX + 6;
		if (g_warcry > 0 && (g_warcry > 120 || (g_tick & 8))) { ga_ablit (ex, VY + 6, g_abemb[0][2]); ex += 30; }
		if (g_shield > 0 && (g_shield > 120 || (g_tick & 8))) ga_ablit (ex, VY + 6, g_abemb[2][2]);
	}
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
	float cx = 14.5f + cosf (a * 0.7f) * 0.5f, cy = 7.5f + sinf (a * 0.9f) * 0.3f;
	g_ndl = 0;
	render_view (gf_frame, GF_W, GF_H, GF_W, cx, cy, a * 1.3f, 0);
	darken (0, 0, GF_W, GF_H, 170);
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
			const gf_sprite_t *nm = g_tname[g_save_area];
			long w = (long) s[0] + 8 + (long) nm[0];
			ga_ablit (GF_W / 2 - w / 2, y + 8, s);
			ga_ablit (GF_W / 2 - w / 2 + (long) s[0] + 8, y + 11, nm);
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
	unsigned long v[4] = { sec / 60, (unsigned long) g_kills, (unsigned long) g_gold, (unsigned long) g_plev };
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
enum { ID_NEW = 1, ID_MAP, ID_JOURNAL, ID_PAUSE, ID_SOUND, ID_QUIT };
static const char s_menus[] = "MPartie\nI1\tNouvelle partie\tCtrl+N\nI2\tCarte\tM\nI3\tJournal\tL\nI4\tPause\tP\nI5c\tSon\t\n-\nI6\tQuitter\n";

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

/* « Recommencer » du menu de pause : la derniere sauvegarde */
static void game_new (void)
{
	if (g_state == GS_TITLE) return;
	continue_game ();
}

static void toggle_journal (void)
{
	g_journal ^= 1;
	g_map = 0;
	if (g_journal) journal_make ();
}

static void do_menu (long id)
{
	if (id == ID_QUIT) gf_quit = 1;
	else if (id == ID_NEW) { if (gp_on) gp_close (); new_game (); }
	else if (id == ID_MAP && g_state == GS_PLAY) { g_map ^= 1; g_journal = 0; }
	else if (id == ID_JOURNAL && g_state == GS_PLAY) toggle_journal ();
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
	if (g_state == GS_DEAD && g_tick > 60) continue_game ();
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
	if (g_bagui)
	{						/* le sac */
		if (code == K_UP) bag_move (-1);
		else if (code == K_DOWN) bag_move (1);
		else if (code == K_ENTER || code == K_SPACE) bag_equip (-1);
		else if (code >= 0x1E && code <= 0x21) bag_equip ((int) code - 0x1E);
		else if (ch == 'v') bag_sell ();
		else if (code == 0x4C) bag_drop ();
		else if (ch == 'i' || code == K_TAB) g_bagui = 0;
		return;
	}
	if (D.on)
	{						/* un dialogue : la suite, un choix */
		if (D.menu && code >= 0x1E && code <= 0x26) dlg_choose ((int) code - 0x1E);
		else if (D.menu && code >= 0x59 && code <= 0x61) dlg_choose ((int) code - 0x59);
		else if (code == K_SPACE || code == K_ENTER || ch == 'e') dlg_next ();
		return;
	}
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
		g_map = g_journal = 0;
		g_latch |= in;
		for (int b = 0; b < 8; b++) if (in == 1u << b) g_kact[code & 255] = (unsigned char) (b + 1);
		return;
	}
	if (code == K_SPACE || code == K_ENTER || ch == 'e') { act (); return; }
	int shift = (GF_EV (EV_MODS) & UI_MOD_SHIFT) || gf_held[0xE1] || gf_held[0xE5];
	if (code >= 0x1E && code <= 0x21) { if (shift) ability_cycle ((int) code - 0x1E); else hero_action ((int) code - 0x1E); return; }	/* 1..4 (par la place : AZERTY aussi) */
	if (code >= 0x59 && code <= 0x5C) { if (shift) ability_cycle ((int) code - 0x59); else hero_action ((int) code - 0x59); return; }	/* le pave numerique */
	if (ch == 'h') use_potion (IT_HEAL);
	else if (ch == 'j') use_potion (IT_MANA);
	else if (ch == 'm' || code == K_TAB) { g_map ^= 1; g_journal = 0; }
	else if (ch == 'l') toggle_journal ();
	else if (ch == 'i') { g_map = g_journal = 0; bag_open (0); }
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
	if (g_bagui)
	{
		if (n & PAD_UP) bag_move (-1);
		if (n & PAD_DOWN) bag_move (1);
		if (n & PAD_A) bag_equip (-1);
		if (n & PAD_Y) bag_sell ();
		if (n & PAD_B) g_bagui = 0;
		return;
	}
	if (D.on)
	{
		if (D.menu)
		{
			if (n & PAD_A) dlg_choose (0);
			if (n & PAD_X) dlg_choose (1);
			if (n & PAD_Y) dlg_choose (2);
			if (n & PAD_B) dlg_choose (D.nch - 1);
		}
		else if (n & (PAD_A | PAD_B)) dlg_next ();
		return;
	}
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
	if (n & PAD_SELECT) { g_map ^= 1; g_journal = 0; }
	if (n & PAD_L2) { ability_cycle (0); ability_cycle (1); }
	if (n & PAD_R2) { ability_cycle (2); ability_cycle (3); }
	if (n & PAD_R3) bag_open (0);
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
	if (D.on)
	{
		if (D.menu)
		{
			long h = 30 + D.nch * 19, by = VY + VH - h - 8;
			if (D.nch <= 2) by = VY + VH - 118;
			long ty = by + (D.name ? 26 : 12);
			for (int i = 0; i < D.nch; i++) if (in_rect (x, y, VX + 8, ty + i * 19 - 2, VW - 16, 19)) { dlg_choose (i); return; }
		}
		else dlg_next ();
		return;
	}
	if (g_bagui)
	{
		for (int r = 0; r < 12; r++)
			if (in_rect (x, y, VX + 8, VY + 33 + r * 18, 232, 18))
			{
				if (g_bagtop + r == g_bagsel) bag_equip (-1);
				else { g_bagsel = g_bagtop + r; bag_make (); }
				return;
			}
		if (!in_rect (x, y, VX, VY, VW, VH)) g_bagui = 0;
		return;
	}
	if (g_rest) { g_rest = 0; return; }
	if ((g_map || g_journal) && in_rect (x, y, VX, VY, VW, VH)) { g_map = g_journal = 0; return; }
	for (int i = 0; i < 4; i++)
		if (in_rect (x, y, RX, 8 + i * CARD_S, RW, CARD_H)) { hero_action (i); return; }
	if (in_rect (x, y, SLOT_X, BY, SLOT_S, SLOT_H)) { use_potion (IT_HEAL); return; }
	if (in_rect (x, y, SLOT_X + SLOT_S, BY, SLOT_S, SLOT_H)) { use_potion (IT_MANA); return; }
	if (in_rect (x, y, SLOT_X + 3 * SLOT_S, BY, SLOT_S, SLOT_H)) { bag_open (0); return; }
	if (in_rect (x, y, SLOT_X + 4 * SLOT_S, BY, 2 * SLOT_S, SLOT_H)) { toggle_journal (); return; }
	if (in_rect (x, y, MMX, MMY, MMW, MMH)) { g_map ^= 1; g_journal = 0; return; }
	for (int r = 0; r < 2; r++)
		for (int c = 0; c < 3; c++)
			if (in_rect (x, y, ARW_X + c * (PAD_BW + 2), ARW_Y + r * (PAD_BH + 4), PAD_BW, PAD_BH))
			{
				static const unsigned m[2][3] = { { IN_TL, IN_FWD, IN_TR }, { IN_SL, IN_BACK, IN_SR } };
				g_latch |= m[r][c];
				return;
			}
	if (in_rect (x, y, VX, VY, VW, VH)) act ();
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
		if (GF_EV (EV_KIND) != 1) return;
		if (GF_EV (EV_CODE) & 2)
		{					/* le clic droit sur une fiche : la competence suivante */
			for (int i = 0; i < 4; i++) if (g_state == GS_PLAY && in_rect (mx, my, RX, 8 + i * CARD_S, RW, CARD_H)) ability_cycle (i);
			return;
		}
		if (!(GF_EV (EV_CODE) & 1)) return;
		click (mx, my);
	}
}

/* ---- les textes ----------------------------------------------------------------------------------------------- */
static void gen_texts (void)
{
	ga_texts (s_tx, g_tx, TX_N_);
	for (int i = 0; i < NAREAS; i++)
	{
		g_tname[i] = ga_text (AREA (i)->name, 14, (long) ui.font, 0x00E8D8B8, 0x00C0A880);
		g_tnameb[i] = ga_text (AREA (i)->name, 26, (long) ui.font_b, 0x00FFF4D8, 0x00E8B870);
	}
	for (int i = 0; i < 4; i++)
	{
		g_tch[i] = ga_text (ch_name[i], 14, (long) ui.font_b, 0x00FFF4E0, 0x00E0D0B0);
		g_trole[i] = ga_text (ch_role[i], 11, (long) ui.font, 0x00A89C88, 0x00908470);
	}
	static const char *const keys[3] = { "H", "J", "clés" };
	for (int i = 0; i < 3; i++) g_tkeys[i] = ga_text (keys[i], 11, (long) ui.font, 0x00A89C88, 0x00908470);
	static const char *const st[4] = { "Minutes de jeu", "Monstres vaincus", "Pièces d'or", "Niveau du groupe" };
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
	g_dyn = (char *) malloc (DYN_BYTES);
	g_sbuf = (char *) malloc (SBUF);
	if (!g_msgbuf || !g_dyn || !g_sbuf || !ga_init (BANK)) return 0;
	g_dynp = g_dyn;
	gen_art ();
	gen_world_art ();
	g_abyss.name = "L'Abîme";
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
