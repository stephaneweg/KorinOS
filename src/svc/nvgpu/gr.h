/* gr.h - inclus par nvgpu.c après pgt.h : le moteur graphique (GR) sous GSP-RM, ligne à ligne d'après nouveau
 * (Linux, drivers/gpu/drm/nouveau/nvkm/subdev/gsp/rm/r535/gr.c, vmm.c, fifo.c ; rm/gr.c, rm/engine.c, rm/tu1xx.c) :
 *	r535_gr_get_ctxbuf_info / _get_ctxbufs_and_zcull_info : la table des tampons de contexte (tailles de RM)
 *	r535_gr_oneinit   le contexte « doré » : un espace d'adressage NON externe (r535_mmu_vaspace_new(external =
 *	                  false) : VASPACE_COPY_SERVER_RESERVED_PDES, la plage de 512 Mo à 4 Go réservée à RM), un canal
 *	                  GR (chid 0, privilégié, ni BIND ni SCHEDULE), PROMOTE_CTX de tous les tampons, puis l'objet 3D
 *	                  (TURING_A) qui déclenche chez RM la construction du contexte doré ; tout est rendu ensuite,
 *	                  RM garde le contexte ; les tampons « globaux » restent à nous (ctxbuf_mem) jusqu'à la fin
 *	r535_gr_promote_ctx  pour chaque canal GR : MAIN et PATCH à lui, les globaux partagés, projetés dans son espace
 *	                  (accès privilégié, lecture seule pour les cartes d'accès), puis NV2080_CTRL_CMD_GPU_PROMOTE_CTX
 *	r535_gr_ctor (fifo.c)  les tampons restent projetés jusqu'à la libération du canal
 * Le TU117 : les classes de tu1xx_gpu (i2m KEPLER_INLINE_TO_MEMORY_B, 2D FERMI_TWOD_A, 3D TURING_A, calcul
 * TURING_COMPUTE_A). Les structures : r535/nvrm/gr.h, fifo.h, vmm.h (535.113.01), tailles vérifiées plus bas.
 *
 * Écart avec nouveau, un seul : le tampon des méthodes en faute du canal doré. nouveau y passe l'adresse de VRAM
 * inst + 0x2000 avec l'ouverture « mémoire du PC » (addressSpace 1, comme pour tout canal) ; le canal doré ne
 * tourne jamais et ce tampon ne sert pas, mais une adresse de VRAM lue comme une adresse du PC pourrait viser
 * n'importe quelle page : ici, une vraie page DMA de la mémoire du PC (comme pour les autres canaux). */

#define NV2080_CTRL_CMD_INTERNAL_STATIC_KGR_GET_CONTEXT_BUFFERS_INFO (0x20800a32)
#define NV2080_CTRL_INTERNAL_GR_MAX_ENGINES 8
#define NV2080_CTRL_INTERNAL_ENGINE_CONTEXT_PROPERTIES_ENGINE_ID_COUNT 0x19

typedef struct NV2080_CTRL_INTERNAL_ENGINE_CONTEXT_BUFFER_INFO {
	NvU32 size;
	NvU32 alignment;
} NV2080_CTRL_INTERNAL_ENGINE_CONTEXT_BUFFER_INFO;

typedef struct NV2080_CTRL_INTERNAL_STATIC_GR_CONTEXT_BUFFERS_INFO {
	NV2080_CTRL_INTERNAL_ENGINE_CONTEXT_BUFFER_INFO engine[NV2080_CTRL_INTERNAL_ENGINE_CONTEXT_PROPERTIES_ENGINE_ID_COUNT];
} NV2080_CTRL_INTERNAL_STATIC_GR_CONTEXT_BUFFERS_INFO;

typedef struct NV2080_CTRL_INTERNAL_STATIC_GR_GET_CONTEXT_BUFFERS_INFO_PARAMS {
	NV2080_CTRL_INTERNAL_STATIC_GR_CONTEXT_BUFFERS_INFO engineContextBuffersInfo[NV2080_CTRL_INTERNAL_GR_MAX_ENGINES];
} NV2080_CTRL_INTERNAL_STATIC_GR_GET_CONTEXT_BUFFERS_INFO_PARAMS;

/* NV0080_CTRL_FIFO_GET_ENGINE_CONTEXT_PROPERTIES_ENGINE_ID_* (ceux de la table de r535_gr_get_ctxbuf_info) */
#define CTXPROP_GRAPHICS 0x00
#define CTXPROP_GRAPHICS_PAGEPOOL 0x0d
#define CTXPROP_GRAPHICS_PATCH 0x10
#define CTXPROP_GRAPHICS_BUNDLE_CB 0x11
#define CTXPROP_GRAPHICS_ATTRIBUTE_CB 0x13
#define CTXPROP_GRAPHICS_RTV_CB_GLOBAL 0x14
#define CTXPROP_GRAPHICS_FECS_EVENT 0x17
#define CTXPROP_GRAPHICS_PRIV_ACCESS_MAP 0x18

/* NV2080_CTRL_GPU_PROMOTE_CTX_BUFFER_ID_* */
#define PROMOTE_MAIN 0u
#define PROMOTE_PATCH 2u
#define PROMOTE_BUFFER_BUNDLE_CB 3u
#define PROMOTE_PAGEPOOL 4u
#define PROMOTE_ATTRIBUTE_CB 5u
#define PROMOTE_RTV_CB_GLOBAL 6u
#define PROMOTE_FECS_EVENT 9u
#define PROMOTE_PRIV_ACCESS_MAP 10u
#define PROMOTE_UNRESTRICTED_PRIV_ACCESS_MAP 11u

#define NV2080_CTRL_GPU_PROMOTE_CONTEXT_MAX_ENTRIES 16U
#define NV2080_CTRL_CMD_GPU_PROMOTE_CTX (0x2080012bU)

typedef struct NV2080_CTRL_GPU_PROMOTE_CTX_BUFFER_ENTRY {
	NV_DECLARE_ALIGNED(NvU64 gpuPhysAddr, 8);
	NV_DECLARE_ALIGNED(NvU64 gpuVirtAddr, 8);
	NV_DECLARE_ALIGNED(NvU64 size, 8);
	NvU32 physAttr;
	NvU16 bufferId;
	NvU8 bInitialize;
	NvU8 bNonmapped;
} NV2080_CTRL_GPU_PROMOTE_CTX_BUFFER_ENTRY;

typedef struct NV2080_CTRL_GPU_PROMOTE_CTX_PARAMS {
	NvU32 engineType;
	NvHandle hClient;
	NvU32 ChID;
	NvHandle hChanClient;
	NvHandle hObject;
	NvHandle hVirtMemory;
	NV_DECLARE_ALIGNED(NvU64 virtAddress, 8);
	NV_DECLARE_ALIGNED(NvU64 size, 8);
	NvU32 entryCount;
	NV_DECLARE_ALIGNED(NV2080_CTRL_GPU_PROMOTE_CTX_BUFFER_ENTRY promoteEntry[NV2080_CTRL_GPU_PROMOTE_CONTEXT_MAX_ENTRIES], 8);
} NV2080_CTRL_GPU_PROMOTE_CTX_PARAMS;

/* nvrm/vmm.h : l'espace NON externe du contexte doré */
#define SPLIT_VAS_SERVER_RM_MANAGED_VA_START 0x100000000ULL /* 4 Go */
#define SPLIT_VAS_SERVER_RM_MANAGED_VA_SIZE 0x20000000ULL  /* 512 Mo */
#define GMMU_FMT_MAX_LEVELS 6U
#define NV90F1_CTRL_CMD_VASPACE_COPY_SERVER_RESERVED_PDES (0x90f10106U)

typedef struct NV90F1_CTRL_VASPACE_COPY_SERVER_RESERVED_PDES_PARAMS {
	NvHandle hSubDevice;
	NvU32 subDeviceId;
	NV_DECLARE_ALIGNED(NvU64 pageSize, 8);
	NV_DECLARE_ALIGNED(NvU64 virtAddrLo, 8);
	NV_DECLARE_ALIGNED(NvU64 virtAddrHi, 8);
	NvU32 numLevelsToCopy;
	struct {
		NV_DECLARE_ALIGNED(NvU64 physAddress, 8);
		NV_DECLARE_ALIGNED(NvU64 size, 8);
		NvU32 aperture;
		NvU8 pageShift;
	} levels[GMMU_FMT_MAX_LEVELS];
} NV90F1_CTRL_VASPACE_COPY_SERVER_RESERVED_PDES_PARAMS;

NVRM_ASSERT(sizeof(NV2080_CTRL_INTERNAL_ENGINE_CONTEXT_BUFFER_INFO) == 8);
NVRM_ASSERT(sizeof(NV2080_CTRL_INTERNAL_STATIC_GR_GET_CONTEXT_BUFFERS_INFO_PARAMS) == 1600);
NVRM_ASSERT(sizeof(NV2080_CTRL_GPU_PROMOTE_CTX_BUFFER_ENTRY) == 32);
NVRM_ASSERT(offsetof(NV2080_CTRL_GPU_PROMOTE_CTX_BUFFER_ENTRY, physAttr) == 24);
NVRM_ASSERT(offsetof(NV2080_CTRL_GPU_PROMOTE_CTX_BUFFER_ENTRY, bufferId) == 28);
NVRM_ASSERT(offsetof(NV2080_CTRL_GPU_PROMOTE_CTX_BUFFER_ENTRY, bNonmapped) == 31);
NVRM_ASSERT(sizeof(NV2080_CTRL_GPU_PROMOTE_CTX_PARAMS) == 560);
NVRM_ASSERT(offsetof(NV2080_CTRL_GPU_PROMOTE_CTX_PARAMS, virtAddress) == 24);
NVRM_ASSERT(offsetof(NV2080_CTRL_GPU_PROMOTE_CTX_PARAMS, entryCount) == 40);
NVRM_ASSERT(offsetof(NV2080_CTRL_GPU_PROMOTE_CTX_PARAMS, promoteEntry) == 48);
NVRM_ASSERT(sizeof(NV90F1_CTRL_VASPACE_COPY_SERVER_RESERVED_PDES_PARAMS) == 184);
NVRM_ASSERT(offsetof(NV90F1_CTRL_VASPACE_COPY_SERVER_RESERVED_PDES_PARAMS, numLevelsToCopy) == 32);
NVRM_ASSERT(offsetof(NV90F1_CTRL_VASPACE_COPY_SERVER_RESERVED_PDES_PARAMS, levels) == 40);

/* les classes (rm/tu1xx.c) et la poignée de l'objet 3D du contexte doré (rm/handles.h) */
#define KEPLER_INLINE_TO_MEMORY_B 0x0000a140
#define FERMI_TWOD_A 0x0000902d
#define TURING_A 0x0000c597
#define TURING_COMPUTE_A 0x0000c5c0
#define NVKM_RM_THREED 0x97000000

/* ---- la table des tampons (r535_gr_get_ctxbuf_info) */
#define GR_MAX_CTXBUFS 9 /* R515_GR_MAX_CTXBUFS */

static struct {
	u16 id;
	u32 size;
	u8 page, align;
	u8 global, init, ro;
} grbuf[GR_MAX_CTXBUFS];
static int ngrbuf;
static u64 grbuf_mem[GR_MAX_CTXBUFS]; /* ctxbuf_mem : ceux du contexte doré (les globaux servent ensuite à tous) */
static int gr_ready;

static const char *promote_name(u32 id)
{
	switch (id) {
	case PROMOTE_MAIN: return "MAIN";
	case PROMOTE_PATCH: return "PATCH";
	case PROMOTE_BUFFER_BUNDLE_CB: return "BUNDLE_CB";
	case PROMOTE_PAGEPOOL: return "PAGEPOOL";
	case PROMOTE_ATTRIBUTE_CB: return "ATTRIBUTE_CB";
	case PROMOTE_RTV_CB_GLOBAL: return "RTV_CB_GLOBAL";
	case PROMOTE_FECS_EVENT: return "FECS_EVENT";
	case PROMOTE_PRIV_ACCESS_MAP: return "PRIV_ACCESS_MAP";
	case PROMOTE_UNRESTRICTED_PRIV_ACCESS_MAP: return "UNRESTRICTED_PRIV_ACCESS_MAP";
	default: return "?";
	}
}

/* la taille de la mémoire d'un tampon (nvkm_instobj_new -> nvkm_ram_get : arrondie à sa page) */
static u64 grbuf_bytes(int i)
{
	return GALIGN(grbuf[i].size, 1ull << grbuf[i].page);
}

/* order_base_2 */
static u8 log2_up(u64 v)
{
	u8 b = 0;
	while ((1ull << b) < v && b < 63)
		b++;
	return b;
}

static void gr_get_ctxbuf_info(u32 i, const NV2080_CTRL_INTERNAL_ENGINE_CONTEXT_BUFFER_INFO *info)
{
	static const struct {
		u32 id0, id1;
		u8 global, init, ro;
	} map[] = {
		/*                                                   global init ro */
		{CTXPROP_GRAPHICS, PROMOTE_MAIN, 0, 1, 0},
		{CTXPROP_GRAPHICS_PATCH, PROMOTE_PATCH, 0, 1, 0},
		{CTXPROP_GRAPHICS_BUNDLE_CB, PROMOTE_BUFFER_BUNDLE_CB, 1, 0, 0},
		{CTXPROP_GRAPHICS_PAGEPOOL, PROMOTE_PAGEPOOL, 1, 0, 0},
		{CTXPROP_GRAPHICS_ATTRIBUTE_CB, PROMOTE_ATTRIBUTE_CB, 1, 0, 0},
		{CTXPROP_GRAPHICS_RTV_CB_GLOBAL, PROMOTE_RTV_CB_GLOBAL, 1, 0, 0},
		{CTXPROP_GRAPHICS_FECS_EVENT, PROMOTE_FECS_EVENT, 1, 1, 0},
		{CTXPROP_GRAPHICS_PRIV_ACCESS_MAP, PROMOTE_PRIV_ACCESS_MAP, 1, 1, 1},
	};
	u32 size = info->size;
	u32 id;
	for (id = 0; id < sizeof map / sizeof map[0]; id++)
		if (map[id].id0 == i)
			break;
	if (size || id < sizeof map / sizeof map[0])
		slog("   tampon de contexte %02x : %#010x octets (alignement %#x)%s\n", i, size, info->alignment,
		     id < sizeof map / sizeof map[0] ? " *" : "");
	if (id >= sizeof map / sizeof map[0])
		return;
	if (map[id].id1 == PROMOTE_MAIN)
		size = (u32)GALIGN(size, 0x1000) + 64 * 0x1000; /* les en-têtes des sous-contextes */
	u8 page = size >= 1u << 21 ? 21 : size >= 1u << 16 ? 16 : 12;
	u8 align = map[id].id1 == PROMOTE_ATTRIBUTE_CB ? log2_up(size) : page;
	if (ngrbuf == GR_MAX_CTXBUFS) {
		slog("   ANOMALIE : plus de %d tampons de contexte\n", GR_MAX_CTXBUFS);
		return;
	}
	grbuf[ngrbuf].id = (u16)map[id].id1;
	grbuf[ngrbuf].size = size;
	grbuf[ngrbuf].page = page;
	grbuf[ngrbuf].align = align;
	grbuf[ngrbuf].global = map[id].global;
	grbuf[ngrbuf].init = map[id].init;
	grbuf[ngrbuf].ro = map[id].ro;
	ngrbuf++;
	if (map[id].id1 == PROMOTE_PRIV_ACCESS_MAP) {
		if (ngrbuf == GR_MAX_CTXBUFS) {
			slog("   ANOMALIE : plus de %d tampons de contexte\n", GR_MAX_CTXBUFS);
			return;
		}
		grbuf[ngrbuf] = grbuf[ngrbuf - 1];
		grbuf[ngrbuf].id = PROMOTE_UNRESTRICTED_PRIV_ACCESS_MAP;
		ngrbuf++;
	}
}

/* r535_gr_get_ctxbufs_and_zcull_info : sur le sous-appareil interne, le moteur 0 */
static int gr_get_ctxbufs(void)
{
	NV2080_CTRL_INTERNAL_STATIC_GR_GET_CONTEXT_BUFFERS_INFO_PARAMS *p = calloc(1, sizeof *p);
	if (!p)
		return -1;
	int r = rm_ctrl(SI.hclient, SI.hsubdevice, NV2080_CTRL_CMD_INTERNAL_STATIC_KGR_GET_CONTEXT_BUFFERS_INFO, p,
			sizeof *p, "INTERNAL_STATIC_KGR_GET_CONTEXT_BUFFERS_INFO");
	if (r == 0) {
		ngrbuf = 0;
		for (u32 i = 0; i < NV2080_CTRL_INTERNAL_ENGINE_CONTEXT_PROPERTIES_ENGINE_ID_COUNT; i++)
			gr_get_ctxbuf_info(i, &p->engineContextBuffersInfo[0].engine[i]);
		for (int i = 0; i < ngrbuf; i++)
			slog("   tampon %d : %-28s %#010x octets, pages 2^%u, alignement des adresses 2^%u, global %u, "
			     "init %u, lecture seule %u\n", i, promote_name(grbuf[i].id), grbuf[i].size, grbuf[i].page,
			     grbuf[i].align, grbuf[i].global, grbuf[i].init, grbuf[i].ro);
	}
	free(p);
	return r < 0 || !ngrbuf ? -1 : 0;
}

/* les tampons d'un canal GR (struct r535_gr_chan : mem et vma) */
struct grctx {
	u64 mem[GR_MAX_CTXBUFS], va[GR_MAX_CTXBUFS];
	u8 own[GR_MAX_CTXBUFS], mapped[GR_MAX_CTXBUFS];
};

/* r535_gr_promote_ctx : g, va : l'espace du canal et l'allocateur de ses adresses ; d : l'appareil RM (la commande va
 * à son sous-appareil) ; chan : le canal -> 0, -1 (ce qui a été pris reste dans c, à rendre par gr_ctx_free) */
static int gr_promote(int golden, struct pgt *g, struct ralloc *va, struct rmdev *d, const struct rmobj *chan,
		      struct grctx *c)
{
	NV2080_CTRL_GPU_PROMOTE_CTX_PARAMS *p = calloc(1, sizeof *p);
	if (!p)
		return -1;
	p->engineType = 1;
	p->hChanClient = d->client.handle;
	p->hObject = chan->handle;
	int rc = -1;
	for (int i = 0; i < ngrbuf; i++) {
		NV2080_CTRL_GPU_PROMOTE_CTX_BUFFER_ENTRY *e = &p->promoteEntry[p->entryCount];
		const int alloc = golden || !grbuf[i].global;
		e->bufferId = grbuf[i].id;
		e->bInitialize = grbuf[i].init && alloc;
		if (alloc) {
			const u64 a = vram_get(grbuf_bytes(i), 1ull << grbuf[i].page, grbuf[i].init);
			if (a == ~0ull)
				goto out;
			c->mem[i] = a;
			c->own[i] = 1;
			if (golden)
				grbuf_mem[i] = a;
			if (grbuf[i].id == PROMOTE_PRIV_ACCESS_MAP)
				e->bNonmapped = 1;
		} else {
			if (grbuf[i].id == PROMOTE_UNRESTRICTED_PRIV_ACCESS_MAP)
				continue;
			c->mem[i] = grbuf_mem[i];
		}
		if (!e->bNonmapped) {
			const u64 size = grbuf_bytes(i);
			const u64 v = ra_alloc(va, size, 1ull << grbuf[i].align);
			if (v == ~0ull) {
				slog("   tampon %s : pas d'adresse du GPU\n", promote_name(grbuf[i].id));
				goto out;
			}
			c->va[i] = v;
			if (pgt_map(g, v, c->mem[i], size, PGT_PRIV | (grbuf[i].ro ? PGT_RO : 0), 0) < 0) {
				c->mapped[i] = 1; /* (en partie : défait par gr_ctx_free) */
				goto out;
			}
			c->mapped[i] = 1;
			e->gpuVirtAddr = v;
		}
		if (e->bInitialize) {
			e->gpuPhysAddr = c->mem[i];
			e->size = grbuf[i].size;
			e->physAttr = 4;
		}
		if (!rpc_quiet || verbose)
			slog("   promote %02u %-28s pa %010lx/%x taille %#lx va %013lx init %u nm %u\n", e->bufferId,
			     promote_name(e->bufferId), (unsigned long)e->gpuPhysAddr, e->physAttr, (unsigned long)e->size,
			     (unsigned long)e->gpuVirtAddr, e->bInitialize, e->bNonmapped);
		p->entryCount++;
	}
	if (pgt_flush(g) < 0)
		goto out;
	rc = rm_ctrl(d->client.handle, d->subdevice.handle, NV2080_CTRL_CMD_GPU_PROMOTE_CTX, p, sizeof *p,
		     "GPU_PROMOTE_CTX");
out:
	free(p);
	return rc;
}

/* r535_gr_chan_dtor : (après la libération du canal chez RM) les projections retirées, la mémoire à lui rendue */
static void gr_ctx_free(struct pgt *g, struct ralloc *va, struct grctx *c, int keep_golden)
{
	for (int i = 0; i < ngrbuf; i++) {
		const u64 size = grbuf_bytes(i);
		if (c->mapped[i]) {
			pgt_unmap(g, c->va[i], size);
			ra_put(va, c->va[i], size);
		}
		if (c->own[i] && !keep_golden)
			vram_put(c->mem[i], size);
	}
	memset(c, 0, sizeof *c);
}

/* r535_chan_alloc (le canal doré : GR0, privilégié ; ceux des clients : priv = false comme abi16 ; BIND et SCHEDULE
 * après, sauf pour le doré) */
static int gr_chan_alloc(struct rmobj *o, struct rmdev *d, const struct rmobj *vas, u32 handle, u32 chid, int priv,
			 u32 eng_type, u64 inst, u64 userd, const struct gmem *mthd, u64 gpfifo_va, u32 gpfifo_len,
			 const char *name)
{
	NV_CHANNEL_ALLOC_PARAMS *a = calloc(1, sizeof *a);
	if (!a)
		return -1;
	const u32 userd_p = chid / 8, userd_i = chid % 8;
	a->gpFifoOffset = gpfifo_va;
	a->gpFifoEntries = gpfifo_len / 8;
	a->flags = NVOS04_FLAGS_GROUP_CHANNEL_RUNQUEUE(0) | (priv ? NVOS04_FLAGS_PRIVILEGED_CHANNEL_TRUE : 0) |
		   NVOS04_FLAGS_CHANNEL_USERD_INDEX_VALUE(userd_i) | NVOS04_FLAGS_CHANNEL_USERD_INDEX_PAGE_VALUE(userd_p) |
		   NVOS04_FLAGS_CHANNEL_USERD_INDEX_PAGE_FIXED_TRUE;
	a->hVASpace = vas->handle;
	a->engineType = eng_type;
	a->instanceMem.base = inst;
	a->instanceMem.size = CHAN_INST_SIZE;
	a->instanceMem.addressSpace = ADDR_FBMEM;
	a->instanceMem.cacheAttrib = NV_MEMORY_CACHED;
	a->userdMem.base = userd;
	a->userdMem.size = CHAN_USERD_SIZE;
	a->userdMem.addressSpace = ADDR_FBMEM;
	a->userdMem.cacheAttrib = NV_MEMORY_CACHED;
	a->ramfcMem.base = inst;
	a->ramfcMem.size = 0x200;
	a->ramfcMem.addressSpace = ADDR_FBMEM;
	a->ramfcMem.cacheAttrib = NV_MEMORY_CACHED;
	a->mthdbufMem.base = mthd->addr;
	a->mthdbufMem.size = mthd->size;
	a->mthdbufMem.addressSpace = ADDR_SYSMEM;
	a->mthdbufMem.cacheAttrib = NV_MEMORY_UNCACHED;
	a->internalFlags = (priv ? NV_KERNELCHANNEL_ALLOC_INTERNALFLAGS_PRIVILEGE_ADMIN : 0) |
			   NV_KERNELCHANNEL_ALLOC_INTERNALFLAGS_ERROR_NOTIFIER_TYPE_NONE |
			   NV_KERNELCHANNEL_ALLOC_INTERNALFLAGS_ECC_ERROR_NOTIFIER_TYPE_NONE;
	int r = rm_alloc(o, d->client.handle, d->device.handle, handle, TURING_CHANNEL_GPFIFO_A, a, sizeof *a, name);
	free(a);
	return r;
}

/* ---- r535_gr_oneinit : le contexte doré, une fois, avant tout autre canal */
static u32 gr_golden_chid; /* (le canal 0, rendu à la fin) */

static int gr_oneinit(u32 rm_client_id, u32 mthdbuf_size, int (*chid_get)(void), void (*chid_put)(u32))
{
	struct {
		u64 inst;
		struct pgt vmm;
		struct ralloc va;
		struct rmdev dev;
		struct rmobj vas, chan, threed;
		struct gmem mthd;
		struct grctx ctx;
		int chid;
	} G;
	memset(&G, 0, sizeof G);
	G.chid = -1;
	int ret = -1;
	slog("   contexte doré (r535_gr_oneinit) : canal GR, espace d'adressage non externe, PROMOTE_CTX, objet 3D\n");
	G.inst = vram_get(0x12000, 0x1000, 1);
	if (G.inst == ~0ull || pgt_init(&G.vmm, "doré") < 0)
		goto done;
	/* nvkm_vmm_new(device, 0x1000, 0, ...) : les adresses à partir de 4 Ko, hors de la plage de RM */
	if (ra_add(&G.va, 0x1000, SPLIT_VAS_SERVER_RM_MANAGED_VA_START - 0x1000) < 0 ||
	    ra_add(&G.va, SPLIT_VAS_SERVER_RM_MANAGED_VA_START + SPLIT_VAS_SERVER_RM_MANAGED_VA_SIZE,
		   (1ull << 40) - SPLIT_VAS_SERVER_RM_MANAGED_VA_START - SPLIT_VAS_SERVER_RM_MANAGED_VA_SIZE) < 0)
		goto done;

	/* r535_mmu_vaspace_new(golden.vmm, NVKM_RM_VASPACE, false) */
	if (rm_client_device_ctor(&G.dev, rm_client_id) < 0)
		goto done;
	{
		NV_VASPACE_ALLOCATION_PARAMETERS a;
		memset(&a, 0, sizeof a);
		a.index = NV_VASPACE_ALLOCATION_INDEX_GPU_NEW;
		if (rm_alloc(&G.vas, G.dev.client.handle, G.dev.device.handle, NVKM_RM_VASPACE, FERMI_VASPACE_A, &a,
			     sizeof a, "espace d'adressage doré (FERMI_VASPACE_A)") < 0)
			goto done;
	}
	{
		/* nvkm_vmm_get_locked(vmm, true, ..., 29, 32, 512 Mo) : la plage de RM, ses tables PD3, PD2, PD1 là ;
		 * l'entrée de PD1 qui la couvre est à RM */
		struct ptn *pd1 = pgt_walk(&G.vmm, SPLIT_VAS_SERVER_RM_MANAGED_VA_START, 2, 1);
		if (!pd1)
			goto done;
		NV90F1_CTRL_VASPACE_COPY_SERVER_RESERVED_PDES_PARAMS c;
		memset(&c, 0, sizeof c);
		c.pageSize = 1ull << 29;
		c.virtAddrLo = SPLIT_VAS_SERVER_RM_MANAGED_VA_START;
		c.virtAddrHi = SPLIT_VAS_SERVER_RM_MANAGED_VA_START + SPLIT_VAS_SERVER_RM_MANAGED_VA_SIZE - 1;
		c.numLevelsToCopy = 3;
		const struct ptn *lv[3] = {&G.vmm.root, G.vmm.root.kid[0], pd1};
		static const u8 sh[3] = {47, 38, 29};
		static const u64 sz[3] = {4 * 8, 512 * 8, 512 * 8};
		for (int i = 0; i < 3; i++) {
			c.levels[i].physAddress = lv[i]->addr;
			c.levels[i].size = sz[i];
			c.levels[i].aperture = 1;
			c.levels[i].pageShift = sh[i];
		}
		if (rm_ctrl(G.dev.client.handle, G.vas.handle, NV90F1_CTRL_CMD_VASPACE_COPY_SERVER_RESERVED_PDES, &c,
			    sizeof c, "VASPACE_COPY_SERVER_RESERVED_PDES") < 0)
			goto done;
	}

	/* rm->api->fifo->chan.alloc(..., NVKM_RM_CHAN(0), 1, 0, true, rsvd_chids, inst, inst + 0x1000, ...,
	 * 0, 0x1000) */
	G.chid = chid_get();
	if (G.chid < 0 || dma_get(&G.mthd, mthdbuf_size, "méthodes (doré)") < 0)
		goto done;
	gr_golden_chid = (u32)G.chid;
	if (gr_chan_alloc(&G.chan, &G.dev, &G.vas, NVKM_RM_CHAN((u32)G.chid), (u32)G.chid, 1, NV2080_ENGINE_TYPE_GR0,
			  G.inst, G.inst + 0x1000,
			  &G.mthd, 0, 0x1000, "canal doré (TURING_CHANNEL_GPFIFO_A, GR0)") < 0)
		goto done;
	gsp_poll_events();

	if (gr_get_ctxbufs() < 0)
		goto done;
	if (gr_promote(1, &G.vmm, &G.va, &G.dev, &G.chan, &G.ctx) < 0)
		goto done;
	if (rm_alloc(&G.threed, G.dev.client.handle, G.chan.handle, NVKM_RM_THREED, TURING_A, 0, 0,
		     "3D du contexte doré (TURING_A)") < 0)
		goto done;
	rm_free(&G.threed);
	ret = 0;
	gr_ready = 1;
	slog("   contexte doré fait : %d tampons, les globaux gardés (%lu Ko de VRAM)\n", ngrbuf,
	     (unsigned long)(vram.used >> 10));
done:
	gsp_poll_events();
	rm_free(&G.threed);
	rm_free(&G.chan);
	/* r535_mmu_vaspace_del (pas externe : pas d'UNSET_PAGE_DIRECTORY), puis les adresses, les tables, l'instance */
	rm_free(&G.vas);
	rm_client_device_dtor(&G.dev);
	gr_ctx_free(&G.vmm, &G.va, &G.ctx, 1);
	if (ret < 0)
		for (int i = 0; i < ngrbuf; i++)
			if (grbuf_mem[i]) {
				vram_put(grbuf_mem[i], grbuf_bytes(i));
				grbuf_mem[i] = 0;
			}
	pgt_fini(&G.vmm);
	ra_fini(&G.va);
	vram_put(G.inst, 0x12000);
	dma_put(&G.mthd);
	if (G.chid >= 0)
		chid_put((u32)G.chid);
	return ret;
}

/* r535_gr_dtor : les tampons du contexte doré */
static void gr_dtor(void)
{
	for (int i = 0; i < ngrbuf; i++)
		if (grbuf_mem[i]) {
			vram_put(grbuf_mem[i], grbuf_bytes(i));
			grbuf_mem[i] = 0;
		}
	ngrbuf = 0;
	gr_ready = 0;
}
