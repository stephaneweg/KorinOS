/*
 * host.c -- Undervault sur l'hote (Linux), sans Korin : le meme main.c, UIKit et AudioKit en bouchons
 * (tools/relics/mkstubs.py), le texte par FreeType et les polices de Korin. Sert a (tools/undervault/run.sh) :
 *
 *   host check                       chaque lieu charge : tailles, portes, passages (ou ils menent), cases
 *                                    atteignables (portes, grilles et murs secrets comptes ouverts)
 *   host shot n out.ppm [script]     une image du lieu n (n = -1 : le titre) apres un script d'entrees :
 *                                    U avancer, D reculer, L R tourner, Q E pas de cote, A agir, a b c d les heros,
 *                                    W attendre ; un nombre apres : autant de fois (« U3 L A ») ; chaque entree
 *                                    laisse passer 16 images (W : une)
 *   UV_AT=x,y,dir                    le groupe pose la ; UV_STATE=map|rest|dead|win|pause|journal : l'ecran a voir
 *   host balance                     la courbe d'experience le long de l'histoire, et des duels (l'espece la plus forte de
 *                                    chaque lieu, les boss) avec un groupe au niveau prevu et equipe en consequence
 *   UV_FLAGS=0110...                 les drapeaux de l'histoire (story.h) ; UV_TALK=1 : parler a qui est devant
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
			case '1': case '2': case '3': case '4': dlg_choose (c - '1'); break;
			case 'W': steps (1); continue;
			}
			steps (16);
		}
	}
}

/* chaque lieu : ses passages menent-ils quelque part, tout s'y atteint-il (portes, grilles, murs secrets ouverts) ? */
static int check_all (void)
{
	int ok = 1;
	memset (g_flag, 1, sizeof g_flag);			/* (tous les passages ouverts) */
	for (int n = 0; n < NAREAS + 29; n++)
	{
		g_area = -1;
		if (n >= A_ABYSS) g_abyss_floor = n - A_ABYSS + 1;	/* (l'Abime : les etages 1 a 30) */
		load_area (n >= A_ABYSS ? A_ABYSS : n);
		if (n >= A_ABYSS) g_area = A_ABYSS;
		const struct area *A = AREA (n >= A_ABYSS ? A_ABYSS : n);
		int bad = 0;
		for (int y = 0; y < g_mh; y++)
			if ((int) strlen (A->rows[y]) != g_mw) { printf ("  rangee %d : %d cases au lieu de %d\n", y, (int) strlen (A->rows[y]), g_mw); bad = 1; }
		for (int y = 0; y < g_mh; y++)
			for (int x = 0; x < g_mw; x++)
				if (is_thin (g_k[y][x]))
				{
					int h = is_solid_wall (x - 1, y) && is_solid_wall (x + 1, y), v = is_solid_wall (x, y - 1) && is_solid_wall (x, y + 1);
					if (h == v) { printf ("  porte (%d,%d) : ni entre deux murs, ni l'autre\n", x, y); bad = 1; }
				}
		/* les passages : la case d'arrivee existe de l'autre cote */
		for (int e = 0; e < 6 && A->exits[e].ch; e++)
		{
			const struct exitdef *E = &A->exits[e];
			const struct area *B = AREA (E->to);
			int found = 0;
			for (int y = 0; B->rows[y]; y++) if (strchr (B->rows[y], E->to_ch)) found = 1;
			int here = 0;
			for (int y = 0; A->rows[y]; y++) if (strchr (A->rows[y], E->ch)) here = 1;
			if (E->to == A_ABYSS) found = 1;		/* (l'Abime est fait a l'entree) */
			if (!found || !here) { printf ("  passage '%c' -> %s '%c' : %s\n", E->ch, B->name, E->to_ch, here ? "absent de l'autre cote" : "absent ici"); bad = 1; }
		}
		/* tout est-il atteignable depuis le premier passage ? (portes et grilles ouvertes, murs secrets pousses) */
		for (int y = 0; y < g_mh; y++)
			for (int x = 0; x < g_mw; x++)
			{
				if (is_thin (g_k[y][x])) g_open[y][x] = g_otgt[y][x] = 1;
				if (g_k[y][x] == K_SECRET) g_k[y][x] = K_FLOOR;
				if (g_k[y][x] >= K_LOCK1 && g_k[y][x] <= K_LOCK4) g_k[y][x] = K_DOOR;
			}
		static unsigned char seen[MH][MW];
		memset (seen, 0, sizeof seen);
		int sx = -1, sy = -1;
		for (int y = 0; y < g_mh && sx < 0; y++) for (int x = 0; x < g_mw; x++) if (g_exit[y][x]) { sx = x; sy = y; break; }
		int q[MW * MH], qh = 0, qt = 0;
		seen[sy][sx] = 1; q[qt++] = sy * MW + sx;
		while (qh < qt)
		{
			int c = q[qh++], cx = c % MW, cy = c / MW;
			for (int k = 0; k < 4; k++)
			{
				int nx = cx + dir_dx[k], ny = cy + dir_dy[k];
				if (nx < 0 || ny < 0 || nx >= g_mw || ny >= g_mh || seen[ny][nx]) continue;
				int kk = g_k[ny][nx];
				if (kk == K_WALL || kk == K_WATER) continue;
				int s = scn_at (nx, ny);
				seen[ny][nx] = 1;
				if (s >= 0 && scdefs[g_scn[s].t].block) continue;	/* (on le voit, on n'y passe pas) */
				if (npc_at (nx, ny) >= 0) continue;
				q[qt++] = ny * MW + nx;
			}
		}
		for (int i = 0; i < g_nitem; i++) if (!seen[g_item[i].y][g_item[i].x]) { printf ("  objet %d en (%d,%d) hors d'atteinte\n", g_item[i].t, g_item[i].x, g_item[i].y); bad = 1; }
		for (int i = 0; i < g_nnpc; i++) if (!seen[g_npc[i].y][g_npc[i].x]) { printf ("  habitant en (%d,%d) hors d'atteinte\n", g_npc[i].x, g_npc[i].y); bad = 1; }
		for (int i = 0; i < g_nscn; i++) if (!seen[g_scn[i].y][g_scn[i].x]) { printf ("  decor %d en (%d,%d) hors d'atteinte\n", g_scn[i].t, g_scn[i].x, g_scn[i].y); bad = 1; }
		for (int y = 0; y < g_mh; y++) for (int x = 0; x < g_mw; x++) if (g_exit[y][x] && !seen[y][x]) { printf ("  passage (%d,%d) hors d'atteinte\n", x, y); bad = 1; }
		int ntrig = 0, ngate = 0;
		for (int y = 0; y < g_mh; y++) for (int x = 0; x < g_mw; x++) { if (g_k[y][x] == K_GATE) ngate++; if (g_k[y][x] == K_PLATE || g_dc[y][x] == DC_LEVER_UP) ntrig++; }
		if (ntrig < ngate) { printf ("  %d grilles, %d declencheurs\n", ngate, ntrig); bad = 1; }
		printf ("%d %s : %d x %d, %d monstres, %d objets, %d decors, %d habitants%s\n", n, A->name, g_mw, g_mh, g_nmon, g_nitem, g_nscn, g_nnpc, bad ? "  ERREUR" : "");
		ok &= !bad;
	}
	return ok;
}


/* ---- le parcours de l'histoire : chaque quete, par les vraies fonctions du jeu ---------------------------- */
static int story_fail;
static void expect (int ok, const char *what) { printf ("  %-60s %s\n", what, ok ? "ok" : "ECHEC"); if (!ok) story_fail = 1; }

/* le groupe devant (x, y) : sur une case voisine libre, tourne vers elle */
static int face (int x, int y)
{
	for (int k = 0; k < 4; k++)
	{
		int px = x - dir_dx[k], py = y - dir_dy[k];
		if (walkable (px, py)) { g_px = px; g_py = py; g_dir = k; compute_dist (); return 1; }
	}
	return 0;
}
static void finish_dialog (void) { for (int i = 0; i < 40 && D.on; i++) { if (D.menu) dlg_choose (D.nch - 1); else dlg_next (); } }
static int talk_to (int who)
{
	for (int i = 0; i < g_nnpc; i++)
		if (npc_visible (i) && AREA (g_area)->npcs[g_npc[i].def].who == who && face (g_npc[i].x, g_npc[i].y)) { act (); finish_dialog (); return 1; }
	return 0;
}
static int take_all (int t)
{
	int n = 0;
	for (int i = 0; i < g_nitem; i++)
		if (g_item[i].alive && g_item[i].t == t) { g_px = g_item[i].x; g_py = g_item[i].y; pick_up (); finish_dialog (); n++; }
	return n;
}
static void go (int area, int ch) { enter_area (area, ch, 0, 0, 0); }
static int open_chest (void)
{
	for (int i = 0; i < g_nscn; i++) if (g_scn[i].t == SC_CHEST && face (g_scn[i].x, g_scn[i].y)) { act (); return 1; }
	return 0;
}
static int kill_type (int t)
{
	for (int i = 0; i < g_nmon; i++) if (g_mon[i].alive && !g_mon[i].dying && g_mon[i].t == t) { mon_hurt (i, 999999); return 1; }
	return 0;
}
static void settle (void) { for (int i = 0; i < 400 && (g_fade || D.on); i++) { if (D.on) finish_dialog (); step (); } }
static int open_lock (int k)
{
	for (int y = 0; y < g_mh; y++) for (int x = 0; x < g_mw; x++) if (g_k[y][x] == k && face (x, y)) { act (); return g_k[y][x] == K_DOOR; }
	return 0;
}

static int story (void)
{
	new_game ();
	expect (g_area == A_VILLAGE, "depart au bourg");
	expect (!exit_open (27, 6), "le chemin de l'est est bouche");
	expect (talk_to (N_MAUD) && g_flag[F_TALKED_MAUD] && g_inv[IT_HEAL] == 3, "Maud : la quete du chasseur, deux potions");
	go (A_FOREST, ')');
	expect (talk_to (N_EDRIC) && g_flag[F_FOUND_EDRIC], "Edric trouve dans la foret");
	expect (take_all (IT_HERB) == 3 && g_inv[IT_HERB] == 3, "trois herbes de lune ramassees");
	int gold = g_gold;
	expect (talk_to (N_EDRIC) && g_flag[F_HEALED] && g_inv[IT_HERB] == 0 && g_gold == gold + 40, "Edric soigne : le chemin s'ouvre, 40 or");
	{ int mp = g_ch[3].mpmax, lv = g_plev; expect (talk_to (N_WENNA) && g_flag[F_BLESSED] && g_ch[3].mpmax >= mp + 10 + (g_plev - lv) * 6, "Wenna : la benediction (+10 mana)"); }
	go (A_VILLAGE, '(');
	expect (exit_open (27, 6), "le chemin de l'est est ouvert");
	expect (talk_to (N_EDRIC), "Edric est rentre au bourg");
	expect (talk_to (N_MAUD) && g_flag[F_LETTER] && g_inv[IT_LETTER] == 1, "Maud : la lettre pour Aldo");
	expect (talk_to (N_ALDO) && g_flag[F_GATE] && g_inv[IT_LETTER] == 0, "Aldo : le portail du nord ouvert");
	expect (talk_to (N_HILDE) && g_flag[F_ORE_ASKED], "Hilde : la quete du minerai");
	g_gold = 100;
	{ int h = g_inv[IT_HEAL]; enter_area (A_VILLAGE, 0, 23, 6, 0); act (); dlg_next (); dlg_choose (0); expect (g_inv[IT_HEAL] == h + 1 && g_gold == 80, "Pim : une potion achetee"); finish_dialog (); }
	{ for (int i = 0; i < 4; i++) g_ch[i].hp = 1; enter_area (A_VILLAGE, 0, 5, 12, 0); act (); dlg_next (); dlg_choose (0); expect (g_ch[0].hp == g_ch[0].hpmax && g_gold == 70, "Berthe : une nuit, tout le monde soigne"); finish_dialog (); }
	go (A_CAVE, '(');
	expect (take_all (IT_ORE) == 1 && take_all (IT_POSTERN) == 1, "la grotte : le minerai et la cle de la poterne");
	go (A_VILLAGE, ')');
	expect (talk_to (N_HILDE) && g_flag[F_BLADE] && (g_weap & (1 << WP_DAWN)), "Hilde : la Lame de l'aube");
	go (A_COURT, 'v');
	expect (open_lock (K_LOCK4) && g_flag[F_POSTERN], "la poterne s'ouvre");
	go (A_CAVE, '^');
	expect (g_area == A_CAVE, "la trappe de la cour mene a la grotte");
	go (A_KEEP, 'v');
	go (A_UV4, '<');
	for (int i = 0; i < g_nmon; i++) if (g_mon[i].t == MO_BOSS) { mon_hurt (i, 9999); break; }
	expect (g_flag[F_BOSS], "Vorgath vaincu");
	for (int i = 0; i < 400 && g_area != A_VILLAGE; i++) step ();
	expect (g_area == A_VILLAGE, "le retour au bourg");
	expect (talk_to (N_MAUD) && g_flag[F_ACT2] && g_state == GS_PLAY, "Maud : la fin de l'acte I, Aschar nomme, l'acte II");
	/* ---- acte II ---- */
	expect (exit_open (3, 0), "le sentier du col s'ouvre");
	go (A_COL, '(');
	expect (talk_to (N_GORM) && g_flag[F_GORM_ASKED], "Gorm : les herbes de l'ermite");
	{ int b = bag_count (); expect (take_all (IT_HERB) == 3 && talk_to (N_GORM) && g_flag[F_GORM_DONE] && bag_count () == b + 1, "Gorm : herbes rendues, une piece offerte"); }
	g_killc[MO_BRIGAND] = 0;
	for (int k = 0; k < 5; k++) kill_type (MO_BRIGAND);
	expect (g_killc[MO_BRIGAND] == 5, "cinq brigands vaincus au col");
	go (A_FORT, 'v');
	expect (!exit_open (0, 6) && talk_to (N_RHEA) && g_flag[F_RHEA] && exit_open (0, 6), "Rhea : le marais, la porte de l'ouest s'ouvre");
	expect (talk_to (N_RHEA) && g_flag[F_RING_ASKED], "Rhea : l'anneau de sa mere");
	expect (talk_to (N_BASTIEN) && g_flag[F_GUILD], "Bastien : la guilde, la trappe de l'Abime");
	expect (talk_to (N_BASTIEN) && g_flag[F_B1_ASKED], "Bastien : la prime des brigands");
	{ int gold = g_gold; expect (talk_to (N_BASTIEN) && g_flag[F_B1_DONE] && g_gold == gold + 150, "Bastien : la prime payee (150 or)"); }
	/* l'Abime : par le menu de Bastien */
	for (int t = 0; t < 6 && !D.menu; t++)
	{						/* (ses primes d'abord, puis le menu de l'Abime) */
		for (int i = 0; i < g_nnpc; i++)
			if (AREA (g_area)->npcs[g_npc[i].def].who == N_BASTIEN && face (g_npc[i].x, g_npc[i].y)) { act (); break; }
		while (D.on && !D.menu) dlg_next ();
	}
	{
		int m = D.nch && D.ch_kind[0] == CH_ABYSS;
		dlg_choose (0);
		for (int i = 0; i < 200 && g_area != A_ABYSS; i++) step ();
		expect (m && g_area == A_ABYSS && g_abyss_floor == 1 && g_abyss_max >= 1, "Bastien : la descente dans l'Abime, etage 1");
	}
	{
		int x = -1, y = -1;
		for (int cy = 0; cy < g_mh; cy++) for (int cx = 0; cx < g_mw; cx++) if (g_k[cy][cx] == K_STAIRS && AREA (g_area)->exits[g_exit[cy][cx] - 1].ch == '>') { x = cx; y = cy; }
		g_px = x; g_py = y; use_exit (x, y);
		for (int i = 0; i < 200 && g_abyss_floor != 2; i++) step ();
		settle ();
		expect (g_area == A_ABYSS && g_abyss_floor == 2 && g_abyss_max == 2, "l'escalier : l'etage 2");
		for (int cy = 0; cy < g_mh; cy++) for (int cx = 0; cx < g_mw; cx++) if (g_k[cy][cx] == K_STAIRS && AREA (g_area)->exits[g_exit[cy][cx] - 1].ch == '<') { x = cx; y = cy; }
		g_px = x; g_py = y; use_exit (x, y); settle ();
		expect (g_area == A_ABYSS && g_abyss_floor == 1, "remonter : l'etage 1");
		for (int cy = 0; cy < g_mh; cy++) for (int cx = 0; cx < g_mw; cx++) if (g_k[cy][cx] == K_STAIRS && AREA (g_area)->exits[g_exit[cy][cx] - 1].ch == '<') { x = cx; y = cy; }
		g_px = x; g_py = y; use_exit (x, y); settle ();
		expect (g_area == A_FORT, "remonter de l'etage 1 : Fort-Gael");
	}
	g_abyss_max = 10;
	{ int b = bag_count (); expect (talk_to (N_BASTIEN) && g_flag[F_D10] && bag_count () == b + 1, "Bastien : l'etage 10, une piece offerte"); }
	go (A_SEWERS, '^');
	expect (kill_type (MO_RATQUEEN) && g_flag[F_RATQUEEN] && open_chest () && g_inv[IT_RING] == 1, "les egouts : la reine des rats, l'anneau");
	go (A_FORT, '}');
	expect (talk_to (N_RHEA) && g_flag[F_RING_DONE] && !g_inv[IT_RING], "Rhea : l'anneau rendu");
	go (A_MARSH, ')');
	expect (talk_to (N_LOIC) && g_flag[F_NET_ASKED] && open_chest () && g_inv[IT_NET] == 1 && talk_to (N_LOIC) && g_flag[F_NET_DONE], "Loic : le filet retrouve");
	go (A_TOWER1, 'v');
	go (A_TOWER2, '<');
	expect (kill_type (MO_YSME) && g_flag[F_YSME], "Ysme la Noyee vaincue");
	go (A_FORT, 'v');
	expect (!exit_open (29, 6) && talk_to (N_RHEA) && g_flag[F_KHARN_ASK] && exit_open (29, 6), "Rhea : la porte de l'est s'ouvre");
	go (A_MINES1, '(');
	expect (talk_to (N_HOB) && g_flag[F_SON_ASKED], "Hob : son fils perdu");
	go (A_MINES2, '<');
	expect (talk_to (N_PIP) && g_flag[F_SON_DONE], "Pip retrouve");
	go (A_MINES1, '>');
	expect (talk_to (N_HOB) && g_flag[F_SON_REWARD], "Hob : la recompense");
	go (A_FORGE, '(');
	expect (talk_to (N_PIP), "Pip est rentre a la Forge");
	expect (talk_to (N_BARIK) && g_flag[F_ACT3], "Barik : la troisieme Braise, l'acte III");
	/* ---- acte III ---- */
	go (A_FORT, 'v');
	expect (exit_open (14, 0), "la porte du nord s'ouvre");
	go (A_MONTS, '(');
	expect (!exit_open (24, 0), "la porte de la citadelle est scellee");
	go (A_MONASTERY, '(');
	expect (talk_to (N_SEVERINE) && g_flag[F_SEVERINE], "Severine : le sceau des Veilleurs");
	expect (talk_to (N_SEVERINE) && g_flag[F_RELIC_ASKED], "Severine : le calice");
	go (A_MONTS, ')');
	expect (exit_open (24, 0), "le sceau ouvre la citadelle");
	go (A_CIT1, 'v');
	go (A_CIT2, '<');
	expect (open_chest () && g_inv[IT_RELIC] == 1, "le calice dans les salles de cendre");
	go (A_MONASTERY, '(');
	expect (talk_to (N_SEVERINE) && g_flag[F_RELIC_DONE], "Severine : le calice rendu");
	go (A_THRONE, '<');
	expect (kill_type (MO_ASCHAR) && g_flag[F_ASCHAR], "Aschar vaincu");
	for (int i = 0; i < 400 && g_area != A_VILLAGE; i++) step ();
	expect (g_area == A_VILLAGE, "le retour au bourg");
	talk_to (N_MAUD);
	expect (g_state == GS_WIN && g_flag[F_END], "Maud : l'epilogue, la fin");
	{
		int done = 0;
		for (int i = 0; i < NQUESTS; i++) if (g_flag[quests[i].done]) done++;
		printf ("  quetes finies : %d sur %d\n", done, NQUESTS);
	}
	/* la sauvegarde : ecrite, relue */
	party_new ();
	g_flag[F_HEALED] = 1;
	go (A_FOREST, ')');
	g_item[0].alive = 0;
	save_write ();
	party_new ();
	expect (save_read (0) && g_flag[F_HEALED] && g_save_area == A_FOREST && g_ast[A_FOREST].saved && !g_ast[A_FOREST].item[0], "la sauvegarde relue (drapeaux, lieu, objets pris)");
	printf (story_fail ? "histoire : ECHEC\n" : "histoire : tout se tient\n");
	return !story_fail;
}

/* ---- l'equilibre : la courbe d'experience le long de l'histoire, et des duels ---------------------------------- */
static const int story_order[] = { A_VILLAGE, A_FOREST, A_CAVE, A_COURT, A_KEEP, A_UV1, A_UV2, A_UV3, A_UV4, A_COL, A_FORT,
				   A_SEWERS, A_MARSH, A_TOWER1, A_TOWER2, A_MINES1, A_MINES2, A_FORGE, A_MONTS, A_MONASTERY,
				   A_CIT1, A_CIT2, A_THRONE };
#define NORDER	((int) (sizeof story_order / sizeof story_order[0]))

static int lvl_of (long xp) { int l = 1; while (xp >= 20L * l * l) l++; return l; }

/* le groupe au niveau l, equipe des meilleures pieces jusqu'au niveau gl */
static void party_at (int l, int gl)
{
	party_new ();
	g_xp = 0;
	if (l > 1) gain_xp (20 * (l - 1) * (l - 1));
	for (int h = 0; h < 4; h++)
		for (int s = 0; s < SL_N; s++)
		{
			int best = -1;
			for (int d = 0; d < NGEAR; d++)
				if (gear[d].slot == s && (gear[d].who & (1 << h)) && gear[d].lvl <= gl && (best < 0 || gear[d].lvl > gear[best].lvl)) best = d;
			if (best < 0) continue;
			memset (g_bag, 0, sizeof g_bag);
			g_bag[0] = best + 1;
			gear_equip (0, h);
		}
	memset (g_bag, 0, sizeof g_bag);
	for (int i = 0; i < 4; i++) { g_ch[i].hp = g_ch[i].hpmax; g_ch[i].mp = g_ch[i].mpmax; g_ab[i] = 0; }
	g_weap = 0;
	g_inv[IT_HEAL] = 3;					/* (ce qu'un groupe prudent emporte) */
	g_inv[IT_MANA] = 2;
}

/* un duel : le monstre t devant le groupe, dans le lieu a -> secondes, part de vie perdue (%), 1 si le groupe tombe */
static void duel (int a, int t, double *secs, int *lost, int *dead)
{
	g_area = -1;
	g_fade = 0;
	enter_area (a, a == A_VILLAGE ? 'v' : AREA (a)->exits[0].ch, 0, 0, 0);
	g_banner = 0;
	for (int i = 0; i < NMSG; i++) g_msgt[i] = 0;
	/* une case libre avec une case libre devant (vers l'est) */
	int px = -1, py = -1;
	for (int y = 1; y < g_mh - 1 && px < 0; y++)
		for (int x = 1; x < g_mw - 2; x++)
			if (walkable (x, y) && walkable (x + 1, y) && !g_exit[y][x] && !g_exit[y][x + 1]) { px = x; py = y; break; }
	g_px = px; g_py = py; g_dir = 1; g_ang = 0;
	g_nmon = 1;
	memset (g_mon, 0, sizeof g_mon);
	struct mon *m = &g_mon[0];
	m->t = t; m->x = m->fx = px + 1; m->y = m->fy = py; m->alive = 1; m->aggro = 1;
	mon_power (m);
	int hp0 = 0, hpm = 0;
	for (int i = 0; i < 4; i++) { hp0 += g_ch[i].hp; hpm += g_ch[i].hpmax; }
	int f = 0;
	for (; f < 60 * 180 && m->alive && !m->dying && g_state == GS_PLAY; f++)
	{
		/* un joueur sense : bouclier et cri de guerre quand ils sont prets, priere quand le groupe souffre,
		   soin pour le plus blesse, une potion sous le quart de la vie */
		int tot = 0, totm = 0;
		for (int i = 0; i < 4; i++) { tot += g_ch[i].hp; totm += g_ch[i].hpmax; }
		int b = most_hurt ();
		if (b >= 0 && g_ch[b].hp * 4 < g_ch[b].hpmax && g_inv[IT_HEAL] > 0) use_potion (IT_HEAL);
		if (g_ch[3].mp < MANA_FIRE && g_inv[IT_MANA] > 0) use_potion (IT_MANA);
		for (int i = 0; i < 4; i++)
		{
			if (!alive (i) || g_ch[i].cd) continue;
			if (i == 0) g_ab[0] = g_plev >= 8 && !g_warcry ? 2 : 0;
			if (i == 2)
			{
				if (g_plev >= 8 && !g_shield && g_ch[2].mp >= MANA_SHIELD) { g_ab[2] = 2; hero_action (2); }
				else if (g_plev >= 4 && tot * 10 < totm * 6 && g_ch[2].mp >= MANA_PRAYER) { g_ab[2] = 1; hero_action (2); }
				else if (b >= 0 && g_ch[b].hp * 2 < g_ch[b].hpmax) { g_ab[2] = 0; hero_action (2); }
				continue;
			}
			hero_action (i);
		}
		step ();
		D.on = 0;
	}
	int hp1 = 0;
	for (int i = 0; i < 4; i++) hp1 += g_ch[i].hp;
	*secs = f / 60.0;
	*lost = hpm ? (hp0 - hp1) * 100 / hpm : 0;
	*dead = g_state == GS_DEAD || (m->alive && !m->dying);
	g_state = GS_PLAY;
}

static int balance (void)
{
	long xp = 0;
	printf ("%-30s %5s %6s %6s   %s\n", "lieu", "niv.", "groupe", "ecart", "duels (le plus fort, les boss) : secondes, vie perdue");
	for (int k = 0; k < NORDER; k++)
	{
		int a = story_order[k];
		int arrive = lvl_of (xp);
		g_area = -1;
		load_area (a);
		g_area = a;
		/* les duels : l'espece la plus forte du lieu, et chaque boss */
		int seen[MO_ALL] = { 0 }, strongest = -1, best = 0;
		for (int i = 0; i < g_nmon; i++)
		{
			int t = g_mon[i].t, boss = t == MO_BOSS || t == MO_YSME || t == MO_ASCHAR || t == MO_RATQUEEN;
			xp += mon_xp (&g_mon[i]);
			int pw = mtypes[t].hp * g_mon[i].pw / 100 * (mtypes[t].dmin + mtypes[t].dmax);
			if (!boss && pw > best) { best = pw; strongest = t; }
			if (boss) seen[t] = 1;
		}
		/* (les monstres seulement : les quetes en donnent en plus, a des moments qu'on ne sait pas ici) */
		char line[400];
		int alv = area_level ();
		int len = snprintf (line, sizeof line, "%-30.30s %5d %6d %+6d  ", AREA (a)->name, alv, arrive, arrive - alv);
		for (int t = 0; t < MO_ALL; t++)
		{
			if (t != strongest && !seen[t]) continue;
			double s; int lost, dead;
			party_at (arrive, alv);
			duel (a, t, &s, &lost, &dead);
			len += snprintf (line + len, sizeof line - (size_t) len, " %s %.0fs %d%%%s;", mtypes[t].name, s, lost, dead ? " PERDU" : "");
			if (seen[t] && arrive < alv)
			{				/* (un boss : aussi avec un groupe du niveau du lieu, les quetes aidant) */
				party_at (alv, alv);
				duel (a, t, &s, &lost, &dead);
				len += snprintf (line + len, sizeof line - (size_t) len, " (niv. %d : %.0fs %d%%%s);", alv, s, lost, dead ? " PERDU" : "");
			}
		}
		printf ("%s\n", line);
	}
	/* l'Abime : un niveau de groupe plausible (le dernier de l'histoire) */
	for (int fl = 5; fl <= 30; fl += 5)
	{
		g_abyss_floor = fl;
		g_area = -1;
		load_area (A_ABYSS);
		g_area = A_ABYSS;
		int lvl = lvl_of (xp) + fl / 5;
		char line[300];
		int len = snprintf (line, sizeof line, "L'Abime, etage %-15d %5d %6d %+6d  ", fl, area_level (), lvl, lvl - area_level ());
		for (int i = 0; i < g_nmon; i++)
		{
			int t = g_mon[i].t;
			if (!(t == MO_GOLEM || t == MO_BOSS || t == MO_RATQUEEN || t == MO_ASHKNIGHT || t == MO_YSME || t == MO_ASCHAR)) continue;
			if (abs (g_mon[i].x - 0) < 0) continue;
			double s; int lost, dead;
			party_at (lvl, area_level ());
			g_abyss_floor = fl;
			duel (A_ABYSS, t, &s, &lost, &dead);
			len += snprintf (line + len, sizeof line - (size_t) len, " %s %.0fs %d%%%s;", mtypes[t].name, s, lost, dead ? " PERDU" : "");
			break;
		}
		printf ("%s\n", line);
	}
	return 0;
}

int main (int argc, char **argv)
{
	init_all ();
	if (argc >= 2 && !strcmp (argv[1], "check")) return check_all () ? 0 : 1;
	if (argc >= 2 && !strcmp (argv[1], "story")) return story () ? 0 : 1;
	if (argc >= 2 && !strcmp (argv[1], "balance")) return balance ();
	if (argc >= 4 && !strcmp (argv[1], "shot"))
	{
		int n = atoi (argv[2]);
		if (n >= 0)
		{
			party_new ();
			const char *fl = getenv ("UV_FLAGS");
			for (int i = 0; fl && fl[i] && i < NFLAGS; i++) g_flag[i] = fl[i] == '1';
			int ch = n == A_VILLAGE ? 'v' : n == A_ABYSS ? '<' : AREA (n)->exits[0].ch;
			enter_area (n, ch, 0, 0, 0);
			if (getenv ("UV_AT"))
			{
				int x = g_px, y = g_py, d = g_dir;
				sscanf (getenv ("UV_AT"), "%d,%d,%d", &x, &y, &d);
				g_px = x; g_py = y; g_dir = d & 3;
				g_ang = (float) g_dir * 1.5707963f - 1.5707963f;
			}
			g_banner = 0;
			steps (2);
		}
		else steps (60);
		if (argc >= 5) run_script (argv[4]);
		const char *st = getenv ("UV_STATE");
		if (st)
		{
			if (!strcmp (st, "map")) g_map = 1;
			else if (!strcmp (st, "journal")) toggle_journal ();
			else if (!strcmp (st, "rest")) g_rest = 1;
			else if (!strcmp (st, "dead")) { g_state = GS_DEAD; g_tick = 100; }
			else if (!strcmp (st, "win")) { g_state = GS_WIN; g_tick = 100; g_time = 60 * 60 * 23; }
			else if (!strcmp (st, "pause")) gp_open ();
			else if (!strcmp (st, "bag")) { for (int i = 0; i < 9; i++) bag_add (gear_roll (1 + i * 3)); bag_open (0); g_bagsel = 2; bag_make (); }
		}
		g_vdirty = 1;
		draw ();
		gp_draw ();
		write_ppm (argv[3]);
		printf ("groupe : %s (%d,%d) regard %d, etat %d, or %d\n", g_area >= 0 ? AREA (g_area)->name : "-", g_px, g_py, g_dir, g_state, g_gold);
		return 0;
	}
	fprintf (stderr, "host check | host shot n out.ppm [script]\n");
	return 2;
}
