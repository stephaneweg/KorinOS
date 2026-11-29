/* mmu.h - inclus par nvgpu.c après rmobj.h : la VRAM vue par la BAR0 (la fenêtre PRAMIN) et un espace d'adressage
 * du GPU dont nous écrivons nous-mêmes les tables de pages, comme nouveau sous GSP-RM (l'espace « externe » de
 * r535_mmu_vaspace_new, que RM ne fait que brancher). D'après nouveau (Linux, drivers/gpu/drm/nouveau/nvkm) :
 *	subdev/instmem/nv50.c   nv50_instobj_rd32_slow / _wr32_slow : la fenêtre 0x001700 -> 0x700000 (1 Mo)
 *	subdev/mmu/vmmgp100.c   le format « ver2 » : gp100_vmm_desc_12 (PD3 2 bits, PD2 9, PD1 9, PD0 8 en entrées
 *	                        doubles de 16 octets, PT 9 bits de pages de 4 Ko : 49 bits d'adresse), gp100_vmm_pde,
 *	                        gp100_vmm_pd0_pde (PD0 : 8 octets « grandes pages » puis 8 octets « petites pages »),
 *	                        gp100_vmm_valid / gp100_vmm_pgt_pte (les PTE), gp100_vmm_join
 *	subdev/mmu/vmmgv100.c   gv100_vmm_join (le bloc d'instance : PDB du canal et des 64 sous-contextes)
 *	subdev/mmu/vmmgf100.c   gf100_vmm_join_ (0x200 : PDB et ouverture, 0x208 : limite), gf100_vmm_aper
 *	subdev/mmu/vmmtu102.c   tu102_vmm_flush (l'invalidation du TLB : 0xb830a0 / a4 / b0)
 *	subdev/gsp/rm/r535/vmm.c r535_mmu_vaspace_new(external) : FERMI_VASPACE_A « externe », puis
 *	                        NV0080_CTRL_CMD_DMA_SET_PAGE_DIRECTORY sur l'appareil (r535_mmu_promote_vmm)
 * Les choix (pour un premier essai, le plus simple qui reste valide) : des pages de 4 Ko seulement (la table
 * « petites pages » de chaque entrée de PD0 ; la moitié « grandes pages » reste invalide), en VRAM comme en mémoire
 * du PC ; une seule fenêtre de 512 Mo d'adresses (une entrée de PD3, PD2 et PD1, une PD0, des PT à la demande). Les
 * tables en VRAM (comme nouveau : SET_PAGE_DIRECTORY avec APERTURE_VIDMEM, écrites par PRAMIN) ou, avec « ptsys »,
 * en mémoire du PC (APERTURE_SYSMEM_COH ; ce que fait aussi UVM de NVIDIA). La mémoire du PC est projetée
 * « cohérente » (ouverture 2, VOL) comme le tampon de commandes de nouveau (NOUVEAU_GEM_DOMAIN_COHERENT). */

/* ---- la VRAM par PRAMIN (nouveau : nv50_instobj_wr32_slow) : 0x001700 = (adresse & ~0xfffff) >> 16, puis
 * 0x700000 + (adresse & 0xfffff). La valeur d'avant est remise à la fin (pramin_restore). */
#define NV_PBUS_BAR0_WINDOW 0x001700
#define NV_PRAMIN 0x700000
static u64 pramin_cur = ~0ull;
static u32 pramin_saved;
static int pramin_used;

#ifndef PRAMIN_HOOK /* (le banc d'essai sur PC s'en sert pour suivre la fenêtre) */
#define PRAMIN_HOOK(base) ((void)0)
#endif

static volatile u32 *pramin_ptr(u64 addr)
{
	const u64 base = addr & 0xffffff00000ull;
	if (base != pramin_cur) {
		if (!pramin_used) {
			pramin_saved = rd(NV_PBUS_BAR0_WINDOW);
			pramin_used = 1;
			slog("   PRAMIN : fenêtre 0x001700 = %08x avant nous\n", pramin_saved);
		}
		wr(NV_PBUS_BAR0_WINDOW, (u32)(base >> 16));
		pramin_cur = base;
		PRAMIN_HOOK(base);
	}
	return (volatile u32 *)(mmio + NV_PRAMIN + (addr & 0xfffff));
}

static u32 vram_rd32(u64 addr)
{
	return *pramin_ptr(addr);
}

static void vram_wr32(u64 addr, u32 v)
{
	*pramin_ptr(addr) = v;
}

static void vram_wr64(u64 addr, u64 v)
{
	vram_wr32(addr, (u32)v);
	vram_wr32(addr + 4, (u32)(v >> 32));
}

static u64 vram_rd64(u64 addr)
{
	u32 lo = vram_rd32(addr);
	return lo | (u64)vram_rd32(addr + 4) << 32;
}

static void vram_fill(u64 addr, u32 len, u32 v)
{
	for (u32 o = 0; o < len; o += 4)
		vram_wr32(addr + o, v);
}

static void pramin_restore(void)
{
	if (pramin_used) {
		wr(NV_PBUS_BAR0_WINDOW, pramin_saved);
		pramin_cur = ~0ull;
		PRAMIN_HOOK(~0ull);
		slog("   PRAMIN : fenêtre remise à %08x\n", pramin_saved);
	}
}

/* ---- les ouvertures (gf100_vmm_aper, gp100_vmm_pde) */
enum { MEM_VRAM, MEM_SYS };

/* une zone de mémoire que voit le GPU : en VRAM (adresse dans la VRAM) ou en mémoire du PC (DMA, adresse de bus ;
 * cpu : sa projection non cachée) */
struct gbuf {
	const char *name;
	int where;
	u64 addr, size, va;
	u8 *cpu;
};

static int gbuf_sys(struct gbuf *b, const char *name, u64 size)
{
	struct gmem m;
	if (gmem_ctor(&m, size, name) < 0)
		return -1;
	b->name = name;
	b->where = MEM_SYS;
	b->addr = m.addr;
	b->size = size;
	b->cpu = m.data;
	b->va = 0;
	return 0;
}

static void gbuf_vram(struct gbuf *b, const char *name, u64 addr, u64 size)
{
	b->name = name;
	b->where = MEM_VRAM;
	b->addr = addr;
	b->size = size;
	b->cpu = 0;
	b->va = 0;
	slog("   VRAM %-12s %9lu octets à %010lx\n", name, (unsigned long)size, (unsigned long)addr);
}

/* ---- les tables de pages */
#define GP100_VA_BITS 49
#define VMM_WIN_SHIFT 29 /* une entrée de PD1 : 512 Mo, couverts par une PD0 */
#define VMM_PT_MAX 16
#define PTE_VALID (1ull << 0)
#define PTE_VOL (1ull << 3)
#define PTE_PRIV (1ull << 5)
#define PTE_RO (1ull << 6)
#define PDE_VOL (1ull << 3)
#define INST_VER2 (1ull << 10)	/* gp100_vmm_join : le format ver2 */
#define INST_BIG_64K (1ull << 11) /* et des grandes pages de 64 Ko */

struct vmm {
	int pt_where;	    /* MEM_VRAM (comme nouveau) ou MEM_SYS */
	u64 win;	    /* le début de la fenêtre de 512 Mo */
	struct gbuf pd[4];  /* PD3, PD2, PD1, PD0 */
	struct gbuf pt[VMM_PT_MAX];
	u32 pt_pde[VMM_PT_MAX]; /* l'entrée de PD0 de chaque PT */
	int npt;
	u64 pt_pool;	    /* la VRAM des tables : PD3, PD2, PD1, PD0 puis les PT, page par page */
	struct gmem sys;    /* ou leur mémoire DMA */
	u32 maps, ptes;
};

/* gp100_vmm_pde : l'entrée qui pointe sur une table (adresse >> 4 ; ouverture 1 VRAM, 2 mémoire du PC cohérente
 * avec VOL) */
static u64 vmm_pde(const struct gbuf *t)
{
	u64 d = t->addr >> 4;
	if (t->where == MEM_VRAM)
		d |= 1ull << 1;
	else
		d |= (2ull << 1) | PDE_VOL;
	return d;
}

/* gp100_vmm_valid + gp100_vmm_pgt_pte : une PTE de 4 Ko (VALID, ouverture 0 VRAM ou 2 cohérente, VOL pour la
 * mémoire du PC comme la valeur par défaut de nouveau, kind 0 : linéaire) */
static u64 vmm_pte(int where, u64 addr)
{
	u64 d = (addr >> 4) | PTE_VALID;
	if (where == MEM_SYS)
		d |= (2ull << 1) | PTE_VOL;
	return d;
}

static void vmm_wr64(const struct gbuf *t, u32 off, u64 v)
{
	if (t->where == MEM_VRAM)
		vram_wr64(t->addr + off, v);
	else {
		volatile u32 *p = (volatile u32 *)(t->cpu + off);
		p[0] = (u32)v;
		p[1] = (u32)(v >> 32);
	}
}

static u64 vmm_rd64(const struct gbuf *t, u32 off)
{
	if (t->where == MEM_VRAM)
		return vram_rd64(t->addr + off);
	volatile u32 *p = (volatile u32 *)(t->cpu + off);
	return p[0] | (u64)p[1] << 32;
}

static void vmm_zero(const struct gbuf *t)
{
	if (t->where == MEM_VRAM)
		vram_fill(t->addr, (u32)t->size, 0);
	else
		memset(t->cpu, 0, t->size);
}

static int vmm_table(struct vmm *v, struct gbuf *t, const char *name, int idx)
{
	if (v->pt_where == MEM_VRAM)
		gbuf_vram(t, name, v->pt_pool + (u64)idx * 0x1000, 0x1000);
	else {
		t->name = name;
		t->where = MEM_SYS;
		t->addr = v->sys.addr + (u64)idx * 0x1000;
		t->size = 0x1000;
		t->cpu = v->sys.data + (u64)idx * 0x1000;
		t->va = 0;
	}
	vmm_zero(t);
	return 0;
}

/* les quatre répertoires et leurs liens : PD3[i3] -> PD2, PD2[i2] -> PD1, PD1[i1] -> PD0 ; pool : la VRAM des
 * tables (VMM_PT_MAX + 4 pages, alignée sur 4 Ko) si where = MEM_VRAM */
static int vmm_init(struct vmm *v, int where, u64 win, u64 pool)
{
	memset(v, 0, sizeof *v);
	v->pt_where = where;
	v->win = win;
	if (win & ((1ull << VMM_WIN_SHIFT) - 1) || win >> GP100_VA_BITS) {
		slog("   tables : fenêtre %lx pas alignée sur 512 Mo ou hors des 49 bits\n", (unsigned long)win);
		return -1;
	}
	if (where == MEM_VRAM) {
		if (pool & 0xfff)
			return -1;
		v->pt_pool = pool;
	} else if (gmem_ctor(&v->sys, (VMM_PT_MAX + 4) * 0x1000ull, "tables") < 0)
		return -1;
	static const char *const nm[4] = {"PD3", "PD2", "PD1", "PD0"};
	for (int i = 0; i < 4; i++)
		if (vmm_table(v, &v->pd[i], nm[i], i) < 0)
			return -1;
	const u32 i3 = (u32)(win >> 47) & 3, i2 = (u32)(win >> 38) & 511, i1 = (u32)(win >> 29) & 511;
	vmm_wr64(&v->pd[0], i3 * 8, vmm_pde(&v->pd[1]));
	vmm_wr64(&v->pd[1], i2 * 8, vmm_pde(&v->pd[2]));
	vmm_wr64(&v->pd[2], i1 * 8, vmm_pde(&v->pd[3]));
	slog("   tables (%s) : PD3 %010lx [%u] -> PD2 %010lx [%u] -> PD1 %010lx [%u] -> PD0 %010lx ; fenêtre %013lx "
	     "+ 512 Mo\n", where == MEM_VRAM ? "en VRAM" : "en mémoire du PC", (unsigned long)v->pd[0].addr, i3,
	     (unsigned long)v->pd[1].addr, i2, (unsigned long)v->pd[2].addr, i1, (unsigned long)v->pd[3].addr,
	     (unsigned long)win);
	slog("   PDE : PD3[%u] = %016lx, PD2[%u] = %016lx, PD1[%u] = %016lx\n", i3, (unsigned long)vmm_pde(&v->pd[1]), i2,
	     (unsigned long)vmm_pde(&v->pd[2]), i1, (unsigned long)vmm_pde(&v->pd[3]));
	return 0;
}

/* la PT de l'entrée de PD0 pdei (2 Mo d'adresses), créée au besoin (gp100_vmm_pd0_pde : 8 octets à zéro, la table
 * des grandes pages absente, puis la PDE de la table des petites pages) */
static struct gbuf *vmm_pt(struct vmm *v, u32 pdei)
{
	for (int i = 0; i < v->npt; i++)
		if (v->pt_pde[i] == pdei)
			return &v->pt[i];
	if (v->npt >= VMM_PT_MAX) {
		slog("   tables : plus de %d PT, pas fait ici\n", VMM_PT_MAX);
		return 0;
	}
	struct gbuf *t = &v->pt[v->npt];
	static char names[VMM_PT_MAX][12];
	snprintf(names[v->npt], sizeof names[0], "PT %u", pdei);
	if (vmm_table(v, t, names[v->npt], 4 + v->npt) < 0)
		return 0;
	v->pt_pde[v->npt++] = pdei;
	vmm_wr64(&v->pd[3], pdei * 16, 0);
	vmm_wr64(&v->pd[3], pdei * 16 + 8, vmm_pde(t));
	slog("   PD0[%u] = %016lx %016lx (grandes pages : aucune ; petites : %s %010lx)\n", pdei, 0ul,
	     (unsigned long)vmm_pde(t), t->where == MEM_VRAM ? "VRAM" : "PC", (unsigned long)t->addr);
	return t;
}

/* projette b (pages de 4 Ko, contiguës) à l'adresse va du GPU */
static int vmm_map(struct vmm *v, struct gbuf *b, u64 va)
{
	if ((va | b->addr | b->size) & 0xfff || va < v->win || va + b->size > v->win + (1ull << VMM_WIN_SHIFT)) {
		slog("   projection de %s : %lx + %lx hors de la fenêtre ou pas en pages de 4 Ko\n", b->name,
		     (unsigned long)va, (unsigned long)b->size);
		return -1;
	}
	for (u64 o = 0; o < b->size; o += 0x1000) {
		const u64 a = va + o;
		struct gbuf *t = vmm_pt(v, (u32)(a >> 21) & 0xff);
		if (!t)
			return -1;
		vmm_wr64(t, (u32)((a >> 12) & 511) * 8, vmm_pte(b->where, b->addr + o));
		v->ptes++;
	}
	b->va = va;
	v->maps++;
	slog("   projeté : %-10s %s %010lx + %7lx -> GPU %013lx ; PTE %016lx..\n", b->name,
	     b->where == MEM_VRAM ? "VRAM" : "PC  ", (unsigned long)b->addr, (unsigned long)b->size, (unsigned long)va,
	     (unsigned long)vmm_pte(b->where, b->addr));
	return 0;
}

/* la traduction, en relisant les tables (pour le journal et pour vérifier ce qui a été écrit) -> l'entrée de PT,
 * 0 si absente */
static u64 vmm_walk(struct vmm *v, u64 va)
{
	u64 e = vmm_rd64(&v->pd[0], (u32)((va >> 47) & 3) * 8);
	if (!(e & 6))
		return 0;
	e = vmm_rd64(&v->pd[1], (u32)((va >> 38) & 511) * 8);
	if (!(e & 6))
		return 0;
	e = vmm_rd64(&v->pd[2], (u32)((va >> 29) & 511) * 8);
	if (!(e & 6))
		return 0;
	u32 pdei = (u32)(va >> 21) & 0xff;
	e = vmm_rd64(&v->pd[3], pdei * 16 + 8);
	if (!(e & 6))
		return 0;
	for (int i = 0; i < v->npt; i++)
		if (v->pt_pde[i] == pdei && v->pt[i].addr == (e >> 8) << 12)
			return vmm_rd64(&v->pt[i], (u32)((va >> 12) & 511) * 8);
	return 0;
}

/* relit chaque projection page par page : la PTE attendue doit y être */
static int vmm_check(struct vmm *v, const struct gbuf *b)
{
	u32 bad = 0;
	for (u64 o = 0; o < b->size; o += 0x1000)
		if (vmm_walk(v, b->va + o) != vmm_pte(b->where, b->addr + o))
			bad++;
	if (bad)
		slog("   relecture des tables : %u page(s) de %s mal projetées\n", bad, b->name);
	return bad ? -1 : 0;
}

/* NV0080_CTRL_DMA_SET_PAGE_DIRECTORY : l'ouverture du PD3 */
#define NV0080_CTRL_DMA_SET_PAGE_DIRECTORY_FLAGS_APERTURE_VIDMEM (0x00000000U)
#define NV0080_CTRL_DMA_SET_PAGE_DIRECTORY_FLAGS_APERTURE_SYSMEM_COH (0x00000001U)

static u32 vmm_pdb_aperture(const struct vmm *v)
{
	return v->pt_where == MEM_VRAM ? NV0080_CTRL_DMA_SET_PAGE_DIRECTORY_FLAGS_APERTURE_VIDMEM
				       : NV0080_CTRL_DMA_SET_PAGE_DIRECTORY_FLAGS_APERTURE_SYSMEM_COH;
}

/* tu102_vmm_flush(PAGE_ALL) : PDB (>> 8 ; bit 1 : PDB en mémoire du PC, dev_vm.h de NVIDIA, que nouveau ne met pas
 * puisque ses tables sont en VRAM), 0 en haut, puis 0x80000000 | 1 et l'attente du bit 31 (2 s) -> 0, -1 */
static int vmm_flush(const struct vmm *v)
{
	u32 pdb = (u32)(v->pd[0].addr >> 8) | (v->pt_where == MEM_SYS ? 1u << 1 : 0);
	wr(0xb830a0, pdb);
	wr(0xb830a4, 0x00000000);
	wr(0xb830b0, 0x80000001);
	long t0 = sys_time_ms();
	int i = 0;
	while (rd(0xb830b0) & 0x80000000) {
		if (sys_time_ms() - t0 > 2000) {
			slog("   TLB : invalidation pas finie après 2 s (0xb830b0 = %08x)\n", rd(0xb830b0));
			return -1;
		}
		sys_sleep(1);
		i++;
	}
	slog("   TLB : invalidé (PDB 0xb830a0 = %08x, PAGE_ALL) en %ld ms (%d attentes)\n", pdb, sys_time_ms() - t0, i);
	return 0;
}

/* gv100_vmm_join (gp100_vmm_join + gf100_vmm_join_) dans le bloc d'instance d'un canal (en VRAM, mis à zéro
 * avant) : 0x200 = PDB (ouverture, VOL pour la mémoire du PC, VER2, 64 Ko), 0x208 = limite - 1 ; 0x21c = 0 ; le
 * sous-contexte 0 avec la même PDB, les 63 autres invalides (1) ; le masque 0x298 = 1 */
static void vmm_join(const struct vmm *v, u64 inst)
{
	u64 base = INST_VER2 | INST_BIG_64K;
	if (v->pt_where == MEM_SYS)
		base |= 2ull | (1ull << 2);
	base |= v->pd[0].addr;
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
	slog("   bloc d'instance %010lx : 0x200 = %016lx (PDB), 0x208 = %016lx (limite), sous-contexte 0 = la même PDB\n",
	     (unsigned long)inst, (unsigned long)vram_rd64(inst + 0x200), (unsigned long)vram_rd64(inst + 0x208));
}

/* ---- l'espace d'adressage chez RM (r535_mmu_vaspace_new avec external = true, celui que nouveau fait pour ses
 * propres canaux : r535_mmu_promote_vmm ; r535_mmu_vaspace_del pour la fin). nvrm/vmm.h. */
#define FERMI_VASPACE_A (0x000090f1)
#define NV_VASPACE_ALLOCATION_INDEX_GPU_NEW 0x00
#define NV_VASPACE_ALLOCATION_FLAGS_IS_EXTERNALLY_OWNED (1u << 3)
#define NV0080_CTRL_CMD_DMA_SET_PAGE_DIRECTORY (0x801813U)
#define NV0080_CTRL_CMD_DMA_UNSET_PAGE_DIRECTORY (0x801814U)

typedef struct {
	NvU32 index;
	NvV32 flags;
	NV_DECLARE_ALIGNED(NvU64 vaSize, 8);
	NV_DECLARE_ALIGNED(NvU64 vaStartInternal, 8);
	NV_DECLARE_ALIGNED(NvU64 vaLimitInternal, 8);
	NvU32 bigPageSize;
	NV_DECLARE_ALIGNED(NvU64 vaBase, 8);
} NV_VASPACE_ALLOCATION_PARAMETERS;

typedef struct NV0080_CTRL_DMA_SET_PAGE_DIRECTORY_PARAMS {
	NV_DECLARE_ALIGNED(NvU64 physAddress, 8);
	NvU32 numEntries;
	NvU32 flags;
	NvHandle hVASpace;
	NvU32 chId;
	NvU32 subDeviceId;
	NvU32 pasid;
} NV0080_CTRL_DMA_SET_PAGE_DIRECTORY_PARAMS;

typedef struct NV0080_CTRL_DMA_UNSET_PAGE_DIRECTORY_PARAMS {
	NvHandle hVASpace;
	NvU32 subDeviceId;
} NV0080_CTRL_DMA_UNSET_PAGE_DIRECTORY_PARAMS;

NVRM_ASSERT(sizeof(NV_VASPACE_ALLOCATION_PARAMETERS) == 48);
NVRM_ASSERT(offsetof(NV_VASPACE_ALLOCATION_PARAMETERS, vaSize) == 8);
NVRM_ASSERT(offsetof(NV_VASPACE_ALLOCATION_PARAMETERS, bigPageSize) == 32);
NVRM_ASSERT(offsetof(NV_VASPACE_ALLOCATION_PARAMETERS, vaBase) == 40);
NVRM_ASSERT(sizeof(NV0080_CTRL_DMA_SET_PAGE_DIRECTORY_PARAMS) == 32);
NVRM_ASSERT(offsetof(NV0080_CTRL_DMA_SET_PAGE_DIRECTORY_PARAMS, numEntries) == 8);
NVRM_ASSERT(offsetof(NV0080_CTRL_DMA_SET_PAGE_DIRECTORY_PARAMS, hVASpace) == 16);
NVRM_ASSERT(offsetof(NV0080_CTRL_DMA_SET_PAGE_DIRECTORY_PARAMS, pasid) == 28);
NVRM_ASSERT(sizeof(NV0080_CTRL_DMA_UNSET_PAGE_DIRECTORY_PARAMS) == 8);

/* l'objet FERMI_VASPACE_A (index GPU_NEW, IS_EXTERNALLY_OWNED, le reste à zéro : tailles par défaut) sous
 * l'appareil, puis DMA_SET_PAGE_DIRECTORY sur l'appareil : le PD3 et ses 4 entrées (1 << 2 bits), son ouverture */
static int vaspace_new(struct vmm *v, struct rmdev *d, struct rmobj *vas, int *pd_set)
{
	NV_VASPACE_ALLOCATION_PARAMETERS a;
	memset(&a, 0, sizeof a);
	a.index = NV_VASPACE_ALLOCATION_INDEX_GPU_NEW;
	a.flags = NV_VASPACE_ALLOCATION_FLAGS_IS_EXTERNALLY_OWNED;
	if (rm_alloc(vas, d->client.handle, d->device.handle, NVKM_RM_VASPACE, FERMI_VASPACE_A, &a, sizeof a,
		     "espace d'adressage (FERMI_VASPACE_A, externe)") < 0)
		return -1;
	slog("   FERMI_VASPACE_A en retour : taille %lx, interne %lx .. %lx, grandes pages %#x, base %lx\n",
	     (unsigned long)a.vaSize, (unsigned long)a.vaStartInternal, (unsigned long)a.vaLimitInternal, a.bigPageSize,
	     (unsigned long)a.vaBase);
	NV0080_CTRL_DMA_SET_PAGE_DIRECTORY_PARAMS p;
	memset(&p, 0, sizeof p);
	p.physAddress = v->pd[0].addr;
	p.numEntries = 1u << 2;
	p.flags = vmm_pdb_aperture(v);
	p.hVASpace = vas->handle;
	if (rm_ctrl(d->client.handle, d->device.handle, NV0080_CTRL_CMD_DMA_SET_PAGE_DIRECTORY, &p, sizeof p,
		    "DMA_SET_PAGE_DIRECTORY") < 0)
		return -1;
	*pd_set = 1;
	return 0;
}

/* r535_mmu_vaspace_del : DMA_UNSET_PAGE_DIRECTORY (si posé), puis l'objet */
static int vaspace_del(struct rmdev *d, struct rmobj *vas, int *pd_set)
{
	int r = 0;
	if (*pd_set) {
		NV0080_CTRL_DMA_UNSET_PAGE_DIRECTORY_PARAMS p;
		memset(&p, 0, sizeof p);
		p.hVASpace = vas->handle;
		r |= rm_ctrl(d->client.handle, d->device.handle, NV0080_CTRL_CMD_DMA_UNSET_PAGE_DIRECTORY, &p, sizeof p,
			     "DMA_UNSET_PAGE_DIRECTORY");
		*pd_set = 0;
	}
	r |= rm_free(vas);
	return r ? -1 : 0;
}
