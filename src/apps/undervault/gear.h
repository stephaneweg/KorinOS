/*
 * gear.h -- l'equipement d'Undervault (docs/etude/UNDERVAULT.md §10) : la table des pieces (arme, armure,
 * talisman), leurs icones, le sac de 24 pieces, ce que porte chaque heros, le butin tire selon le niveau du lieu,
 * et l'ecran du sac (touche I). Inclus par main.c apres l'etat du groupe.
 *
 * Porter une piece ajoute ses bonus aux forces du heros (degats, defense, vie, mana, vitesse) ; l'enlever les
 * retire : le reste du jeu lit les forces du heros comme avant.
 */

enum { SL_WEAPON, SL_ARMOR, SL_CHARM, SL_N };
enum { GI_SWORD, GI_AXE, GI_DAGGER, GI_MACE, GI_STAFF, GI_PLATE, GI_LEATHER, GI_ROBE, GI_RING, GI_AMULET, GI_N };
#define HB	1			/* Brenna */
#define HC	2			/* Corvin */
#define HI	4			/* Ilse */
#define HO	8			/* Orsolo */
#define HALL	15

struct gdef { const char *name; int slot, who, lvl, icon, atk, def, hp, mp, spd; };
static const struct gdef gear[] = {
	/* les armes de Brenna */
	{ "Épée courte", SL_WEAPON, HB, 1, GI_SWORD, 2, 0, 0, 0, 0 },
	{ "Épée longue", SL_WEAPON, HB, 3, GI_SWORD, 4, 0, 0, 0, 0 },
	{ "Hache de guerre", SL_WEAPON, HB, 6, GI_AXE, 7, 0, 0, 0, -1 },
	{ "Épée bâtarde", SL_WEAPON, HB, 9, GI_SWORD, 10, 0, 0, 0, 0 },
	{ "Lame runique", SL_WEAPON, HB, 13, GI_SWORD, 14, 0, 0, 4, 0 },
	{ "Fendeuse de Kharn", SL_WEAPON, HB, 17, GI_AXE, 19, 0, 0, 0, -1 },
	{ "Épée du Veilleur", SL_WEAPON, HB, 21, GI_SWORD, 23, 2, 0, 0, 0 },
	{ "Croc-de-Braise", SL_WEAPON, HB, 26, GI_SWORD, 29, 0, 10, 0, 1 },
	/* de Corvin */
	{ "Dague", SL_WEAPON, HC, 1, GI_DAGGER, 1, 0, 0, 0, 2 },
	{ "Stylet", SL_WEAPON, HC, 3, GI_DAGGER, 3, 0, 0, 0, 3 },
	{ "Dagues jumelles", SL_WEAPON, HC, 6, GI_DAGGER, 5, 0, 0, 0, 4 },
	{ "Lames de l'ombre", SL_WEAPON, HC, 10, GI_DAGGER, 8, 0, 0, 0, 5 },
	{ "Crocs de vipère", SL_WEAPON, HC, 14, GI_DAGGER, 11, 0, 0, 0, 6 },
	{ "Lames du vent", SL_WEAPON, HC, 19, GI_DAGGER, 15, 0, 0, 0, 7 },
	{ "Murmure", SL_WEAPON, HC, 25, GI_DAGGER, 20, 0, 0, 0, 9 },
	/* d'Ilse (ses soins) */
	{ "Masse légère", SL_WEAPON, HI, 1, GI_MACE, 2, 0, 0, 0, 0 },
	{ "Masse bénie", SL_WEAPON, HI, 4, GI_MACE, 4, 0, 0, 3, 0 },
	{ "Sceptre d'argent", SL_WEAPON, HI, 8, GI_MACE, 7, 0, 0, 6, 0 },
	{ "Sceptre de l'aurore", SL_WEAPON, HI, 13, GI_MACE, 11, 0, 0, 10, 0 },
	{ "Crosse des Veilleurs", SL_WEAPON, HI, 19, GI_MACE, 16, 1, 0, 15, 0 },
	{ "Lumière d'Anselme", SL_WEAPON, HI, 25, GI_MACE, 22, 2, 0, 20, 0 },
	/* d'Orsolo (ses sorts) */
	{ "Bâton de frêne", SL_WEAPON, HO, 1, GI_STAFF, 2, 0, 0, 0, 0 },
	{ "Bâton de chêne", SL_WEAPON, HO, 4, GI_STAFF, 4, 0, 0, 4, 0 },
	{ "Baguette de braise", SL_WEAPON, HO, 8, GI_STAFF, 7, 0, 0, 8, 0 },
	{ "Bâton runique", SL_WEAPON, HO, 13, GI_STAFF, 11, 0, 0, 12, 0 },
	{ "Bâton de Zéphyr", SL_WEAPON, HO, 19, GI_STAFF, 16, 0, 0, 16, 1 },
	{ "Sceptre des astres", SL_WEAPON, HO, 25, GI_STAFF, 22, 0, 0, 22, 0 },
	/* les armures */
	{ "Cotte de cuir", SL_ARMOR, HB | HC, 1, GI_LEATHER, 0, 2, 0, 0, 0 },
	{ "Cotte de mailles", SL_ARMOR, HB, 4, GI_PLATE, 0, 5, 0, 0, 0 },
	{ "Cuirasse", SL_ARMOR, HB, 9, GI_PLATE, 0, 9, 0, 0, 0 },
	{ "Plates naines", SL_ARMOR, HB, 15, GI_PLATE, 0, 14, 10, 0, 0 },
	{ "Armure du Veilleur", SL_ARMOR, HB, 22, GI_PLATE, 0, 20, 20, 0, 0 },
	{ "Harnois de Braise", SL_ARMOR, HB, 27, GI_PLATE, 0, 26, 30, 0, 0 },
	{ "Pourpoint", SL_ARMOR, HC, 1, GI_LEATHER, 0, 2, 0, 0, 1 },
	{ "Cuir clouté", SL_ARMOR, HC, 5, GI_LEATHER, 0, 4, 0, 0, 1 },
	{ "Cuir d'ombre", SL_ARMOR, HC, 11, GI_LEATHER, 0, 8, 0, 0, 2 },
	{ "Manteau de nuit", SL_ARMOR, HC, 18, GI_LEATHER, 0, 12, 10, 0, 3 },
	{ "Peau de wyverne", SL_ARMOR, HC, 25, GI_LEATHER, 0, 17, 15, 0, 3 },
	{ "Robe de lin", SL_ARMOR, HI | HO, 1, GI_ROBE, 0, 1, 0, 3, 0 },
	{ "Robe brodée", SL_ARMOR, HI | HO, 5, GI_ROBE, 0, 3, 0, 6, 0 },
	{ "Robe de mage", SL_ARMOR, HI | HO, 10, GI_ROBE, 0, 5, 0, 12, 0 },
	{ "Robe étoilée", SL_ARMOR, HI | HO, 17, GI_ROBE, 0, 8, 5, 18, 0 },
	{ "Robe des astres", SL_ARMOR, HI | HO, 24, GI_ROBE, 0, 12, 10, 26, 0 },
	/* les talismans */
	{ "Anneau de cuivre", SL_CHARM, HALL, 2, GI_RING, 0, 0, 5, 0, 0 },
	{ "Amulette de jade", SL_CHARM, HALL, 4, GI_AMULET, 0, 0, 0, 6, 0 },
	{ "Anneau de force", SL_CHARM, HALL, 7, GI_RING, 2, 0, 0, 0, 0 },
	{ "Talisman de pierre", SL_CHARM, HALL, 9, GI_AMULET, 0, 3, 0, 0, 0 },
	{ "Anneau de vie", SL_CHARM, HALL, 12, GI_RING, 0, 0, 15, 0, 0 },
	{ "Amulette des sages", SL_CHARM, HALL, 14, GI_AMULET, 0, 0, 0, 14, 0 },
	{ "Anneau de vitesse", SL_CHARM, HALL, 16, GI_RING, 0, 0, 0, 0, 4 },
	{ "Cœur de golem", SL_CHARM, HALL, 20, GI_AMULET, 0, 6, 20, 0, 0 },
	{ "Œil de Braise", SL_CHARM, HALL, 24, GI_AMULET, 5, 0, 0, 10, 0 },
	{ "Larme d'étoile", SL_CHARM, HALL, 28, GI_RING, 4, 4, 20, 20, 0 },
};
#define NGEAR		((int) (sizeof gear / sizeof gear[0]))
#define BAGN		24

static int g_bag[BAGN];			/* une piece : son rang + 1 ; 0 : vide */
static int g_eq[4][SL_N];		/* ce que porte chaque heros (rang + 1) */
static gf_sprite_t *g_gicon[GI_N];

static int gear_tier (int d) { int l = gear[d].lvl; return l < 5 ? 0 : l < 10 ? 1 : l < 16 ? 2 : l < 22 ? 3 : 4; }
static const uint32_t tier_col[5] = { 0x00E8E0D0, 0x0090E070, 0x0070B0FF, 0x00D090FF, 0x00FFC040 };
static int gear_price (int d) { return 15 + gear[d].lvl * gear[d].lvl * 4; }

/* ---- les icones -------------------------------------------------------------------------------------------- */
static void gen_gear_icons (void)
{
	g_gicon[GI_SWORD] = g_wspr[WP_SWORD];
	g_gicon[GI_DAGGER] = g_wspr[WP_DAGGERS];
	g_gicon[GI_STAFF] = g_wspr[WP_STAFF];
	g_gicon[GI_MACE] = sp_begin (32, 32);
	sp_capsule (6, 28, 18, 14, 1.8f, 0x8A6A40, 0.3f);
	sp_ellipse (21, 10, 7, 7, 0xB8C0CC, 1.4f);
	for (int i = 0; i < 6; i++) sp_disc (21 + cosf ((float) i) * 7.5f, 10 + sinf ((float) i) * 7.5f, 1.6f, 0x9AA0AA, 0);
	sp_outline (0x101010);
	g_gicon[GI_AXE] = sp_begin (32, 32);
	sp_capsule (6, 28, 22, 6, 1.7f, 0x8A6A40, 0.3f);
	sp_ellipse (22, 9, 7, 6, 0xC0C8D2, 1.5f);
	sp_tri (22, 3, 30, 4, 26, 16, 0xC0C8D2);
	sp_outline (0x101010);
	g_gicon[GI_PLATE] = sp_begin (32, 32);
	sp_ellipse (16, 18, 11, 12, 0x9AA2AE, 1.4f);
	sp_ellipse (7, 9, 5, 4, 0x8A929E, 1.2f);
	sp_ellipse (25, 9, 5, 4, 0x8A929E, 1.2f);
	sp_capsule (16, 9, 16, 28, 0.8f, 0x6A7280, 0.3f);
	sp_outline (0x101214);
	g_gicon[GI_LEATHER] = sp_begin (32, 32);
	sp_ellipse (16, 18, 11, 12, 0x7A5432, 0.5f);
	sp_ellipse (7, 9, 5, 4, 0x6A4A2C, 0.4f);
	sp_ellipse (25, 9, 5, 4, 0x6A4A2C, 0.4f);
	for (int i = 0; i < 4; i++) sp_disc (12 + (i & 1) * 8.0f, 14 + (i >> 1) * 8.0f, 1, 0xC0C0C8, 0);
	sp_outline (0x140C06);
	g_gicon[GI_ROBE] = sp_begin (32, 32);
	sp_tri (16, 3, 4, 30, 28, 30, 0x5A3E90);
	sp_tri (16, 3, 12, 30, 20, 30, 0x7A5AB8);
	sp_capsule (12, 12, 20, 12, 1, 0xE0C060, 0.4f);
	sp_outline (0x10081A);
	g_gicon[GI_RING] = sp_begin (32, 32);
	sp_ellipse (16, 19, 9, 9, 0xE8B830, 1.5f);
	sp_hole (16, 19, 5.5f);
	sp_disc (16, 9, 3.4f, 0x60E0FF, 1);
	sp_outline (0x2A1A04);
	g_gicon[GI_AMULET] = sp_begin (32, 32);
	sp_capsule (6, 4, 16, 16, 0.7f, 0xC8A040, 0.4f);
	sp_capsule (26, 4, 16, 16, 0.7f, 0xC8A040, 0.4f);
	sp_ellipse (16, 21, 7, 8, 0xD8B040, 1.3f);
	sp_disc (16, 21, 3.5f, 0x40D080, 1);
	sp_outline (0x2A1A04);
}

/* ---- le sac ---------------------------------------------------------------------------------------------- */
static int bag_add (int d)
{
	for (int i = 0; i < BAGN; i++) if (!g_bag[i]) { g_bag[i] = d + 1; return 1; }
	return 0;
}
static int bag_count (void) { int n = 0; for (int i = 0; i < BAGN; i++) n += g_bag[i] != 0; return n; }

/* une piece au niveau l : parmi celles de l-4 a l+2 (au hasard), sinon la plus proche */
static int gear_roll (int l)
{
	int pick[NGEAR], n = 0, best = 0;
	for (int i = 0; i < NGEAR; i++)
	{
		if (gear[i].lvl >= l - 4 && gear[i].lvl <= l + 2) pick[n++] = i;
		if (abs (gear[i].lvl - l) < abs (gear[best].lvl - l)) best = i;
	}
	return n ? pick[gf_below ((unsigned long) n)] : best;
}

/* les forces d'une piece, ajoutees (k = 1) ou retirees (k = -1) au heros h */
static void gear_apply (int h, int d, int k)
{
	struct champ *c = &g_ch[h];
	const struct gdef *g = &gear[d];
	c->dmin += k * g->atk;
	c->dmax += k * g->atk;
	c->def += k * g->def;
	c->hpmax += k * g->hp;
	c->mpmax += k * g->mp;
	c->cdmax -= k * g->spd * 2;
	if (c->hp > c->hpmax) c->hp = c->hpmax;
	if (c->mp > c->mpmax) c->mp = c->mpmax;
	if (k > 0 && c->hp > 0) c->hp += g->hp;
	if (c->hp > c->hpmax) c->hp = c->hpmax;
}
static int cdmax_eff (const struct champ *c) { return c->cdmax < 12 ? 12 : c->cdmax; }

/* la piece du sac i sur le heros h (l'ancienne revient dans le sac) -> 1 si fait */
static int gear_equip (int i, int h)
{
	int d = g_bag[i] - 1;
	if (d < 0 || !(gear[d].who & (1 << h))) return 0;
	int s = gear[d].slot, old = g_eq[h][s] - 1;
	if (old >= 0) gear_apply (h, old, -1);
	g_bag[i] = old >= 0 ? old + 1 : 0;
	g_eq[h][s] = d + 1;
	gear_apply (h, d, 1);
	return 1;
}

/* le premier heros qui peut la porter (celui dont la piece portee est la plus faible) */
static int gear_best_hero (int d)
{
	int best = -1, bl = 1000;
	for (int h = 0; h < 4; h++)
		if (gear[d].who & (1 << h))
		{
			int o = g_eq[h][gear[d].slot] - 1, l = o >= 0 ? gear[o].lvl : 0;
			if (l < bl) { bl = l; best = h; }
		}
	return best;
}

/* ---- l'ecran du sac ------------------------------------------------------------------------------------- */
static int g_bagui, g_bagsel, g_bagtop, g_selling;
static gf_sprite_t *g_bagrows[BAGN], *g_bagdet[8], *g_bageq[4][SL_N + 1], *g_baghint, *g_bagtitle;
static int g_bagndet;

static void stat_text (char *b, size_t n, const struct gdef *g)
{
	int k = 0;
	b[0] = 0;
	if (g->atk) k += snprintf (b + k, n - (size_t) k, gf_tr (g->who == HI ? "soins +%d  " : "attaque +%d  "), g->atk);
	if (g->def) k += snprintf (b + k, n - (size_t) k, gf_tr ("défense +%d  "), g->def);
	if (g->hp) k += snprintf (b + k, n - (size_t) k, gf_tr ("vie +%d  "), g->hp);
	if (g->mp) k += snprintf (b + k, n - (size_t) k, gf_tr ("mana +%d  "), g->mp);
	if (g->spd) k += snprintf (b + k, n - (size_t) k, gf_tr ("vitesse %+d  "), g->spd);
}

static void bag_make (void)
{
	char b[200];
	static const char *const slot_name[SL_N] = { "arme", "armure", "talisman" };
	dyn_reset ();
	snprintf (b, sizeof b, gf_tr ("Sac (%d/%d)"), bag_count (), BAGN);
	g_bagtitle = dyn_text (b, 18, 1, 0x00FFF0D0, 0x00E0C890);
	for (int i = 0; i < BAGN; i++)
	{
		int d = g_bag[i] - 1;
		g_bagrows[i] = d >= 0 ? dyn_text (gear[d].name, 13, i == g_bagsel, tier_col[gear_tier (d)], ga_mix (tier_col[gear_tier (d)], 0, 60)) : 0;
	}
	g_bagndet = 0;
	int d = g_bag[g_bagsel] - 1;
	if (d >= 0)
	{
		const struct gdef *g = &gear[d];
		g_bagdet[g_bagndet++] = dyn_text (g->name, 15, 1, tier_col[gear_tier (d)], ga_mix (tier_col[gear_tier (d)], 0, 60));
		int k = snprintf (b, sizeof b, "%s, %s", gf_tr (slot_name[g->slot]), gf_tr ("pour"));
		for (int h = 0; h < 4; h++) if (g->who & (1 << h)) k += snprintf (b + k, sizeof b - (size_t) k, " %s", ch_name[h]);
		g_bagdet[g_bagndet++] = dyn_text (b, 11, 0, 0x00B8AC98, 0x00988C78);
		stat_text (b, sizeof b, g);
		g_bagdet[g_bagndet++] = dyn_text (b, 12, 0, 0x00F0E8D8, 0x00D8D0C0);
		for (int h = 0; h < 4 && g_bagndet < 7; h++)
		{
			if (!(g->who & (1 << h))) continue;
			int o = g_eq[h][g->slot] - 1;
			const struct gdef *e = o >= 0 ? &gear[o] : 0;
			int da = g->atk - (e ? e->atk : 0), dd = g->def - (e ? e->def : 0), dh = g->hp - (e ? e->hp : 0), dm = g->mp - (e ? e->mp : 0);
			int k = snprintf (b, sizeof b, "%s :", ch_name[h]);
			if (da) k += snprintf (b + k, sizeof b - (size_t) k, gf_tr (" att. %+d"), da);
			if (dd) k += snprintf (b + k, sizeof b - (size_t) k, gf_tr (" déf. %+d"), dd);
			if (dh) k += snprintf (b + k, sizeof b - (size_t) k, gf_tr (" vie %+d"), dh);
			if (dm) k += snprintf (b + k, sizeof b - (size_t) k, gf_tr (" mana %+d"), dm);
			if (!(da | dd | dh | dm)) snprintf (b + k, sizeof b - (size_t) k, " =");
			g_bagdet[g_bagndet++] = dyn_text (b, 11, 0, da + dd + dh + dm >= 0 ? 0x0090E070 : 0x00F08060, 0x00A0A090);
		}
		snprintf (b, sizeof b, gf_tr ("Valeur : %d or"), gear_price (d) / 3);
		g_bagdet[g_bagndet++] = dyn_text (b, 11, 0, 0x00E8C060, 0x00C8A040);
	}
	for (int h = 0; h < 4; h++)
	{
		g_bageq[h][0] = dyn_text (ch_name[h], 12, 1, 0x00FFF4E0, 0x00E0D0B0);
		for (int s = 0; s < SL_N; s++)
		{
			int e = g_eq[h][s] - 1;
			g_bageq[h][s + 1] = e >= 0 ? dyn_text (gear[e].name, 11, 0, tier_col[gear_tier (e)], ga_mix (tier_col[gear_tier (e)], 0, 60)) : 0;
		}
	}
	g_baghint = dyn_text (g_selling ? "Entrée : équiper   1-4 : sur ce héros   V : vendre   Suppr : jeter   I : fermer"
				      : "Entrée : équiper   1-4 : sur ce héros   Suppr : jeter   I : fermer", 11, 0, 0x00B0A898, 0x00908878);
}

static void bag_open (int selling)
{
	g_bagui = 1;
	g_selling = selling;
	if (g_bagsel < 0 || g_bagsel >= BAGN) g_bagsel = 0;
	bag_make ();
}

static void bag_move (int d)
{
	g_bagsel = (g_bagsel + d + BAGN) % BAGN;
	if (g_bagsel < g_bagtop) g_bagtop = g_bagsel;
	if (g_bagsel >= g_bagtop + 12) g_bagtop = g_bagsel - 11;
	bag_make ();
}

static void say (const char *s);
static void sfx_coin (void);
static void bag_equip (int h)
{
	int d = g_bag[g_bagsel] - 1;
	if (d < 0) return;
	if (h < 0) h = gear_best_hero (d);
	if (h < 0 || !gear_equip (g_bagsel, h)) { say ("Ce héros ne peut pas porter cette pièce."); return; }
	gs_note (440, 60, AKW_TRIANGLE, 60);
	bag_make ();
}
static void bag_sell (void)
{
	int d = g_bag[g_bagsel] - 1;
	if (d < 0 || !g_selling) return;
	g_gold += gear_price (d) / 3;
	g_bag[g_bagsel] = 0;
	sfx_coin ();
	bag_make ();
}
static void bag_drop (void)
{
	if (!g_bag[g_bagsel]) return;
	g_bag[g_bagsel] = 0;
	gs_note (120, 80, AKW_NOISE, 50);
	bag_make ();
}

static void draw_bag (void)
{
	blend_rect (VX, VY, VW, VH, 0x00140E0A, 236);
	ga_ablit (VX + 12, VY + 6, g_bagtitle);
	uint32_t acc = gf_tok[TJ_ACCENT / 4] & 0xFFFFFF;
	for (int r = 0; r < 12; r++)
	{
		int i = g_bagtop + r;
		long y = VY + 34 + r * 18;
		if (i == g_bagsel) ga_panel (VX + 8, y - 1, 232, 18, 6, ga_mix (acc, 0x00403020, 150), ga_mix (acc, 0x00201810, 170), 220, 0);
		else gf_rect (VX + 10, y + 16, 228, 1, 0x00302820);
		if (g_bag[i]) ga_ablit (VX + 16, y, g_bagrows[i]);
	}
	long x = VX + 250, y = VY + 34;
	for (int i = 0; i < g_bagndet; i++) { if (g_bagdet[i]) ga_ablit (x, y, g_bagdet[i]); y += i == 0 ? 20 : 15; }
	y = VY + 140;
	for (int h = 0; h < 4; h++)
	{
		long hx = x + (h & 1) * 96, hy = y + (h >> 1) * 64;
		ga_ablit (hx, hy, g_bageq[h][0]);
		for (int s = 0; s < SL_N; s++) if (g_bageq[h][s + 1]) ga_ablit (hx + 4, hy + 15 + s * 13, g_bageq[h][s + 1]);
	}
	ga_ablit (VX + 12, VY + VH - 20, g_baghint);
}
