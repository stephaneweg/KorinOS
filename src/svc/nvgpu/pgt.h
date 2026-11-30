/* pgt.h - inclus par nvgpu.c après vram.h : un espace d'adressage complet du GPU (le format « ver2 » de Pascal à
 * Turing, 49 bits), tables en VRAM écrites par PRAMIN, créées à la demande. mmu.h (l'étape 3) n'en couvrait qu'une
 * fenêtre de 512 Mo ; le service en donne un à chaque appareil de client, et un au contexte doré (gr.h).
 * D'après nouveau (Linux, drivers/gpu/drm/nouveau/nvkm/subdev/mmu) :
 *	vmmgp100.c  gp100_vmm_desc_12 : PD3 (2 bits, entrées de 8 octets), PD2 (9), PD1 (9), PD0 (8 bits, entrées
 *	            doubles de 16 octets : grandes pages puis petites), PT (9 bits, pages de 4 Ko) ; chaque table d'une
 *	            page de 4 Ko alignée (desc.align 0x1000) ; gp100_vmm_pde, gp100_vmm_pd0_pde, gp100_vmm_pgt_pte et
 *	            gp100_vmm_valid (VALID 0, APERTURE 2:1, VOL 3, PRIV 5, RO 6, ADDRESS >> 4, KIND 63:56)
 *	vmmtu102.c  tu102_vmm_flush (0xb830a0 / a4 / b0)
 * Seules les petites pages (4 Ko) sont faites : la moitié « grandes pages » de chaque entrée de PD0 reste nulle
 * (comme mmu.h, vérifié sur le ZBook). Une copie en RAM de chaque PT (shadow) : relire une PTE ou retrouver
 * toutes celles d'une plage de mémoire (une mémoire rendue) sans passer par PRAMIN. */

#define PGT_LEVELS 5
static const u8 pgt_shift[PGT_LEVELS] = {47, 38, 29, 21, 12};
static const u16 pgt_count[PGT_LEVELS] = {4, 512, 512, 256, 512};
#define PGT_VA_END (1ull << GP100_VA_BITS)

struct ptn {
	u64 addr;	   /* la table, en VRAM (4 Ko) */
	struct ptn **kid;  /* les tables du niveau suivant (pas pour une PT) */
	u64 *pte;	   /* PT : la copie en RAM de ses 512 PTE */
	u32 used;	   /* PT : PTE valides */
};

struct pgt {
	struct ptn root;   /* PD3 */
	u32 tables;	   /* tables en VRAM */
	u64 ptes;	   /* PTE valides */
	const char *name;
};

/* les attributs d'une projection */
#define PGT_SYS 1   /* mémoire du PC (ouverture 2, cohérente, VOL), sinon VRAM */
#define PGT_PRIV 2  /* accès privilégié seulement (gf100_vmm_map_v0.priv : les tampons de contexte) */
#define PGT_RO 4

static u64 pgt_pte(u64 pa, u32 flags, u32 kind)
{
	u64 d = (pa >> 4) | PTE_VALID;
	if (flags & PGT_SYS)
		d |= (2ull << 1) | PTE_VOL;
	if (flags & PGT_PRIV)
		d |= PTE_PRIV;
	if (flags & PGT_RO)
		d |= PTE_RO;
	d |= (u64)(kind & 0xff) << 56;
	return d;
}

/* une PTE -> l'adresse de sa page, et si elle est en mémoire du PC */
static u64 pgt_pte_addr(u64 e, int *sys)
{
	*sys = ((e >> 1) & 3) != 0;
	return ((e >> 8) << 12) & 0x003ffffffffff000ull;
}

static int pgt_table_new(struct pgt *g, struct ptn *n, int lvl)
{
	const u64 a = vram_get(0x1000, 0x1000, 0);
	if (a == ~0ull)
		return -1;
	vram_fill(a, 0x1000, 0);
	n->addr = a;
	if (lvl < PGT_LEVELS - 1) {
		n->kid = calloc(pgt_count[lvl], sizeof *n->kid);
		if (!n->kid) {
			vram_put(a, 0x1000);
			return -1;
		}
	} else {
		n->pte = calloc(512, sizeof *n->pte);
		if (!n->pte) {
			vram_put(a, 0x1000);
			return -1;
		}
	}
	g->tables++;
	return 0;
}

static int pgt_init(struct pgt *g, const char *name)
{
	memset(g, 0, sizeof *g);
	g->name = name;
	return pgt_table_new(g, &g->root, 0);
}

static u32 pgt_index(int lvl, u64 va)
{
	return (u32)(va >> pgt_shift[lvl]) & (pgt_count[lvl] - 1);
}

/* gp100_vmm_pde (une table en VRAM : ouverture 1, sans VOL) */
static u64 pgt_pde(u64 table)
{
	return (table >> 4) | (1ull << 1);
}

/* la table du niveau want qui couvre va (0 : PD3 ... 4 : PT), créée au besoin avec ses parents -> 0 si absente
 * (create = 0) ou plus de VRAM */
static struct ptn *pgt_walk(struct pgt *g, u64 va, int want, int create)
{
	struct ptn *n = &g->root;
	for (int lvl = 0; lvl < want; lvl++) {
		const u32 i = pgt_index(lvl, va);
		if (!n->kid[i]) {
			if (!create)
				return 0;
			struct ptn *k = calloc(1, sizeof *k);
			if (!k || pgt_table_new(g, k, lvl + 1) < 0) {
				free(k);
				return 0;
			}
			n->kid[i] = k;
			if (lvl == 3) { /* gp100_vmm_pd0_pde : grandes pages absentes, puis les petites */
				vram_wr64(n->addr + i * 16, 0);
				vram_wr64(n->addr + i * 16 + 8, pgt_pde(k->addr));
			} else
				vram_wr64(n->addr + i * 8, pgt_pde(k->addr));
		}
		n = n->kid[i];
	}
	return n;
}

/* [va, va + size) -> [pa, pa + size) (contigu), pages de 4 Ko -> 0, -1 (plus de VRAM pour les tables : ce qui
 * est fait reste fait, à défaire par pgt_unmap) */
static int pgt_map(struct pgt *g, u64 va, u64 pa, u64 size, u32 flags, u32 kind)
{
	if ((va | pa | size) & 0xfff || va + size > PGT_VA_END || va + size < va)
		return -1;
	struct ptn *pt = 0;
	u64 pt_base = ~0ull;
	for (u64 o = 0; o < size; o += 0x1000) {
		const u64 a = va + o;
		if ((a & ~((1ull << 21) - 1)) != pt_base) {
			pt = pgt_walk(g, a, 4, 1);
			if (!pt)
				return -1;
			pt_base = a & ~((1ull << 21) - 1);
		}
		const u32 i = pgt_index(4, a);
		const u64 e = pgt_pte(pa + o, flags, kind);
		if (!(pt->pte[i] & PTE_VALID)) {
			pt->used++;
			g->ptes++;
		}
		pt->pte[i] = e;
		vram_wr64(pt->addr + i * 8, e);
	}
	return 0;
}

static void pgt_clear(struct pgt *g, struct ptn *pt, u32 i)
{
	if (!(pt->pte[i] & PTE_VALID))
		return;
	pt->pte[i] = 0;
	pt->used--;
	g->ptes--;
	vram_wr64(pt->addr + i * 8, 0);
}

/* [va, va + size) n'est plus projeté (les tables restent) */
static void pgt_unmap(struct pgt *g, u64 va, u64 size)
{
	for (u64 o = 0; o < size;) {
		const u64 a = va + o;
		struct ptn *pt = pgt_walk(g, a, 4, 0);
		const u64 next = (a | ((1ull << 21) - 1)) + 1;
		if (pt)
			for (u64 b = a; b < next && b < va + size; b += 0x1000)
				pgt_clear(g, pt, pgt_index(4, b));
		o = next - va;
	}
}

/* toutes les PTE qui mènent dans [pa, pa + size) (de la VRAM, ou de la mémoire du PC si sys) retirées -> leur nombre */
static u64 pgt_unmap_phys_n(struct pgt *g, struct ptn *n, int lvl, u64 pa, u64 size, int sys)
{
	u64 k = 0;
	if (lvl == PGT_LEVELS - 1) {
		if (!n->used)
			return 0;
		for (u32 i = 0; i < 512; i++) {
			int s;
			const u64 e = n->pte[i], a = pgt_pte_addr(e, &s);
			if ((e & PTE_VALID) && s == sys && a >= pa && a < pa + size) {
				pgt_clear(g, n, i);
				k++;
			}
		}
		return k;
	}
	for (u32 i = 0; i < pgt_count[lvl]; i++)
		if (n->kid[i])
			k += pgt_unmap_phys_n(g, n->kid[i], lvl + 1, pa, size, sys);
	return k;
}

static u64 pgt_unmap_phys(struct pgt *g, u64 pa, u64 size, int sys)
{
	return pgt_unmap_phys_n(g, &g->root, 0, pa, size, sys);
}

/* la PTE de va (relue dans la copie en RAM), 0 si absente */
__attribute__((unused)) static u64 pgt_lookup(struct pgt *g, u64 va)
{
	struct ptn *pt = pgt_walk(g, va, 4, 0);
	return pt ? pt->pte[pgt_index(4, va)] : 0;
}

static void pgt_free_n(struct pgt *g, struct ptn *n, int lvl)
{
	if (lvl < PGT_LEVELS - 1 && n->kid)
		for (u32 i = 0; i < pgt_count[lvl]; i++)
			if (n->kid[i]) {
				pgt_free_n(g, n->kid[i], lvl + 1);
				free(n->kid[i]);
			}
	free(n->kid);
	free(n->pte);
	if (n->addr) {
		vram_put(n->addr, 0x1000);
		g->tables--;
	}
	memset(n, 0, sizeof *n);
}

/* toutes les tables rendues (le GPU ne doit plus s'en servir : canaux libérés, PDB défait chez RM) */
static void pgt_fini(struct pgt *g)
{
	pgt_free_n(g, &g->root, 0);
	g->ptes = 0;
}

/* tu102_vmm_flush(PAGE_ALL) pour cet espace (comme vmm_flush de mmu.h, les tables en VRAM) -> 0, -1 */
static int pgt_flush(struct pgt *g)
{
	const u32 pdb = (u32)(g->root.addr >> 8);
	wr(0xb830a0, pdb);
	wr(0xb830a4, 0x00000000);
	wr(0xb830b0, 0x80000001);
	long t0 = sys_time_ms();
	while (rd(0xb830b0) & 0x80000000) {
		if (sys_time_ms() - t0 > 2000) {
			slog("   TLB (%s) : invalidation pas finie après 2 s (0xb830b0 = %08x)\n", g->name, rd(0xb830b0));
			return -1;
		}
		sys_sleep(1);
	}
	return 0;
}

/* gv100_vmm_join (comme vmm_join de mmu.h) : le bloc d'instance d'un canal (4 Ko de VRAM, mis à zéro avant) */
static void pgt_join(struct pgt *g, u64 inst)
{
	const u64 base = INST_VER2 | INST_BIG_64K | g->root.addr;
	vram_wr64(inst + 0x200, base);
	vram_wr64(inst + 0x208, (1ull << GP100_VA_BITS) - 1);
	vram_wr32(inst + 0x21c, 0);
	for (u32 i = 0; i < 64; i++) {
		vram_wr32(inst + 0x2a4 + i * 0x10, i ? 1 : (u32)(base >> 32));
		vram_wr32(inst + 0x2a0 + i * 0x10, i ? 1 : (u32)base);
		vram_wr32(inst + 0x2a8 + i * 0x10, 0);
	}
	vram_wr32(inst + 0x298, 1);
	vram_wr32(inst + 0x29c, 0);
}
