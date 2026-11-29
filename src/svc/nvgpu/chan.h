/* chan.h - inclus par nvgpu.c après mmu.h : un canal GPFIFO de Turing sur un moteur de copie, créé chez GSP-RM comme
 * nouveau le fait pour les siens, et ce qu'il faut pour lui envoyer du travail. D'après nouveau (Linux,
 * drivers/gpu/drm/nouveau) :
 *	nvkm/subdev/gsp/rm/r535/fifo.c  r535_fifo_runl_ctor (FIFO_GET_DEVICE_INFO_TABLE et
 *	                                CE_GET_FAULT_METHOD_BUFFER_SIZE sur le sous-appareil interne de GSP-RM),
 *	                                r535_chan_alloc (NV_CHANNEL_ALLOC_PARAMS), r535_chan_ramfc_write (BIND puis
 *	                                GPFIFO_SCHEDULE), r535_fifo_xlat_rm_engine_type
 *	nvkm/subdev/gsp/rm/r535/ce.c    r535_ce_alloc (NVC0B5_ALLOCATION_PARAMETERS)
 *	nvkm/engine/fifo/chan.c         nvkm_chan_new_ (bloc d'instance de 4 Ko à zéro, join, USERD à zéro)
 *	nvkm/engine/fifo/gf100.c, gv100.c, tu102.c   gf100_chan_inst (0x1000), gv100_chan_userd (0x200),
 *	                                gf100_chan_userd_clear, tu102_chan_doorbell_handle ((runlist << 16) | canal)
 *	nvkm/subdev/vfn/tu102.c, nvif/userc361.c     la sonnette : BAR0 0xb80000 + 0x30000 + 0x90
 *	nouveau_chan.c                  nouveau_channel_ctor (tampon de commandes de 0x10000 octets suivi de 0x2000
 *	                                d'entrées GPFIFO, USERD d'une page en VRAM, canal privilégié, runq 0) ;
 *	                                nvif_fifo_runlist_ce (une liste de copie sans moteur graphique)
 *	nvif/chan506f.c, chanc36f.c     les entrées GPFIFO, GP_PUT (USERD + 0x8c), relecture, sonnette
 *	include/nvif/push906f.h         les en-têtes de méthodes ; sous-canal 0 : l'hôte, 4 : la copie
 * Les structures : r535/nvrm/fifo.h, ce.h (535.113.01) ; GET_WORK_SUBMIT_TOKEN : ctrlc36f.h de NVIDIA (nouveau ne
 * le demande pas, il calcule le jeton : les deux sont faits et comparés). */

/* ---- nvrm/fifo.h */
#define NV2080_CTRL_FIFO_GET_DEVICE_INFO_TABLE_MAX_ENTRIES 32
#define NV2080_CTRL_FIFO_GET_DEVICE_INFO_TABLE_ENGINE_DATA_TYPES 16
#define NV2080_CTRL_FIFO_GET_DEVICE_INFO_TABLE_ENGINE_MAX_PBDMA 2
#define NV2080_CTRL_FIFO_GET_DEVICE_INFO_TABLE_ENGINE_MAX_NAME_LEN 16
#define NV2080_CTRL_CMD_FIFO_GET_DEVICE_INFO_TABLE (0x20801112)
#define NV2080_CTRL_CMD_CE_GET_FAULT_METHOD_BUFFER_SIZE (0x20802a08)

typedef struct NV2080_CTRL_FIFO_DEVICE_ENTRY {
	NvU32 engineData[NV2080_CTRL_FIFO_GET_DEVICE_INFO_TABLE_ENGINE_DATA_TYPES];
	NvU32 pbdmaIds[NV2080_CTRL_FIFO_GET_DEVICE_INFO_TABLE_ENGINE_MAX_PBDMA];
	NvU32 pbdmaFaultIds[NV2080_CTRL_FIFO_GET_DEVICE_INFO_TABLE_ENGINE_MAX_PBDMA];
	NvU32 numPbdmas;
	char engineName[NV2080_CTRL_FIFO_GET_DEVICE_INFO_TABLE_ENGINE_MAX_NAME_LEN];
} NV2080_CTRL_FIFO_DEVICE_ENTRY;

typedef struct NV2080_CTRL_FIFO_GET_DEVICE_INFO_TABLE_PARAMS {
	NvU32 baseIndex;
	NvU32 numEntries;
	NvBool bMore;
	NV2080_CTRL_FIFO_DEVICE_ENTRY entries[NV2080_CTRL_FIFO_GET_DEVICE_INFO_TABLE_MAX_ENTRIES];
} NV2080_CTRL_FIFO_GET_DEVICE_INFO_TABLE_PARAMS;

enum { /* ENGINE_INFO_TYPE */
	ENGINE_INFO_TYPE_ENG_DESC = 0,
	ENGINE_INFO_TYPE_FIFO_TAG,
	ENGINE_INFO_TYPE_RM_ENGINE_TYPE,
	ENGINE_INFO_TYPE_RUNLIST,
	ENGINE_INFO_TYPE_MMU_FAULT_ID,
	ENGINE_INFO_TYPE_RC_MASK,
	ENGINE_INFO_TYPE_RESET,
	ENGINE_INFO_TYPE_INTR,
	ENGINE_INFO_TYPE_MC,
	ENGINE_INFO_TYPE_DEV_TYPE_ENUM,
	ENGINE_INFO_TYPE_INSTANCE_ID,
	ENGINE_INFO_TYPE_RUNLIST_PRI_BASE,
	ENGINE_INFO_TYPE_IS_HOST_DRIVEN_ENGINE,
	ENGINE_INFO_TYPE_RUNLIST_ENGINE_ID,
	ENGINE_INFO_TYPE_CHRAM_PRI_BASE,
	ENGINE_INFO_TYPE_KERNEL_RM_MAX,
};

typedef struct NV2080_CTRL_CE_GET_FAULT_METHOD_BUFFER_SIZE_PARAMS {
	NvU32 size;
} NV2080_CTRL_CE_GET_FAULT_METHOD_BUFFER_SIZE_PARAMS;

#define NV_MAX_SUBDEVICES 8
#define CC_CHAN_ALLOC_IV_SIZE_DWORD 3U
#define CC_CHAN_ALLOC_NONCE_SIZE_DWORD 8U

typedef struct NV_MEMORY_DESC_PARAMS {
	NV_DECLARE_ALIGNED(NvU64 base, 8);
	NV_DECLARE_ALIGNED(NvU64 size, 8);
	NvU32 addressSpace;
	NvU32 cacheAttrib;
} NV_MEMORY_DESC_PARAMS;

typedef struct NV_CHANNEL_ALLOC_PARAMS {
	NvHandle hObjectError;
	NvHandle hObjectBuffer;
	NV_DECLARE_ALIGNED(NvU64 gpFifoOffset, 8);
	NvU32 gpFifoEntries;
	NvU32 flags;
	NvHandle hContextShare;
	NvHandle hVASpace;
	NvHandle hUserdMemory[NV_MAX_SUBDEVICES];
	NV_DECLARE_ALIGNED(NvU64 userdOffset[NV_MAX_SUBDEVICES], 8);
	NvU32 engineType;
	NvU32 cid;
	NvU32 subDeviceId;
	NvHandle hObjectEccError;
	NV_DECLARE_ALIGNED(NV_MEMORY_DESC_PARAMS instanceMem, 8);
	NV_DECLARE_ALIGNED(NV_MEMORY_DESC_PARAMS userdMem, 8);
	NV_DECLARE_ALIGNED(NV_MEMORY_DESC_PARAMS ramfcMem, 8);
	NV_DECLARE_ALIGNED(NV_MEMORY_DESC_PARAMS mthdbufMem, 8);
	NvHandle hPhysChannelGroup;
	NvU32 internalFlags;
	NV_DECLARE_ALIGNED(NV_MEMORY_DESC_PARAMS errorNotifierMem, 8);
	NV_DECLARE_ALIGNED(NV_MEMORY_DESC_PARAMS eccErrorNotifierMem, 8);
	NvU32 ProcessID;
	NvU32 SubProcessID;
	NvU32 encryptIv[CC_CHAN_ALLOC_IV_SIZE_DWORD];
	NvU32 decryptIv[CC_CHAN_ALLOC_IV_SIZE_DWORD];
	NvU32 hmacNonce[CC_CHAN_ALLOC_NONCE_SIZE_DWORD];
} NV_CHANNEL_ALLOC_PARAMS;

/* les champs de NVOS04_FLAGS que r535_chan_alloc met à autre chose que 0 */
#define NVOS04_FLAGS_GROUP_CHANNEL_RUNQUEUE(v) ((u32)(v) << 4)	   /* 4:4 */
#define NVOS04_FLAGS_PRIVILEGED_CHANNEL_TRUE (1u << 5)		   /* 5:5 */
#define NVOS04_FLAGS_CHANNEL_USERD_INDEX_VALUE(v) ((u32)(v) << 8)  /* 10:8 */
#define NVOS04_FLAGS_CHANNEL_USERD_INDEX_PAGE_VALUE(v) ((u32)(v) << 12) /* 20:12 */
#define NVOS04_FLAGS_CHANNEL_USERD_INDEX_PAGE_FIXED_TRUE (1u << 21) /* 21:21 */
#define NV_KERNELCHANNEL_ALLOC_INTERNALFLAGS_PRIVILEGE_ADMIN 0x1	   /* 1:0 */
#define NV_KERNELCHANNEL_ALLOC_INTERNALFLAGS_ERROR_NOTIFIER_TYPE_NONE (1u << 2) /* 3:2 = 1 */
#define NV_KERNELCHANNEL_ALLOC_INTERNALFLAGS_ECC_ERROR_NOTIFIER_TYPE_NONE (1u << 4) /* 5:4 = 1 */
#define ADDR_SYSMEM 1 /* NV_MEMORY_DESC_PARAMS.addressSpace (mem_desc.h de NVIDIA) */
#define ADDR_FBMEM 2
#define NV_MEMORY_UNCACHED 0 /* .cacheAttrib (nvos.h) */
#define NV_MEMORY_CACHED 1

#define NVA06F_CTRL_CMD_BIND (0xa06f0104)
#define NVA06F_CTRL_CMD_GPFIFO_SCHEDULE (0xa06f0103)
#define NVC36F_CTRL_CMD_GPFIFO_GET_WORK_SUBMIT_TOKEN (0xc36f0108)

typedef struct NVA06F_CTRL_BIND_PARAMS {
	NvU32 engineType;
} NVA06F_CTRL_BIND_PARAMS;

typedef struct NVA06F_CTRL_GPFIFO_SCHEDULE_PARAMS {
	NvBool bEnable;
	NvBool bSkipSubmit;
} NVA06F_CTRL_GPFIFO_SCHEDULE_PARAMS;

typedef struct NVC36F_CTRL_CMD_GPFIFO_GET_WORK_SUBMIT_TOKEN_PARAMS {
	NvU32 workSubmitToken;
} NVC36F_CTRL_CMD_GPFIFO_GET_WORK_SUBMIT_TOKEN_PARAMS;

/* ce.h, engine.h */
typedef struct NVC0B5_ALLOCATION_PARAMETERS {
	NvU32 version;
	NvU32 engineType;
} NVC0B5_ALLOCATION_PARAMETERS;

#define RM_ENGINE_TYPE_GR0 0x01
#define RM_ENGINE_TYPE_COPY0 0x09
#define RM_ENGINE_TYPE_COPY9 0x12
#define RM_ENGINE_TYPE_SW 0x2c
#define NV2080_ENGINE_TYPE_GR0 0x01
#define NV2080_ENGINE_TYPE_COPY0 0x09

/* les classes (rm/tu1xx.c) */
#define TURING_CHANNEL_GPFIFO_A 0x0000c46f
#define TURING_DMA_COPY_A 0x0000c5b5

NVRM_ASSERT(sizeof(NV2080_CTRL_FIFO_DEVICE_ENTRY) == 100);
NVRM_ASSERT(offsetof(NV2080_CTRL_FIFO_DEVICE_ENTRY, pbdmaIds) == 64);
NVRM_ASSERT(offsetof(NV2080_CTRL_FIFO_DEVICE_ENTRY, numPbdmas) == 80);
NVRM_ASSERT(offsetof(NV2080_CTRL_FIFO_DEVICE_ENTRY, engineName) == 84);
NVRM_ASSERT(sizeof(NV2080_CTRL_FIFO_GET_DEVICE_INFO_TABLE_PARAMS) == 3212);
NVRM_ASSERT(offsetof(NV2080_CTRL_FIFO_GET_DEVICE_INFO_TABLE_PARAMS, entries) == 12);
NVRM_ASSERT(ENGINE_INFO_TYPE_RUNLIST == 3);
NVRM_ASSERT(ENGINE_INFO_TYPE_INSTANCE_ID == 10);
NVRM_ASSERT(ENGINE_INFO_TYPE_KERNEL_RM_MAX == 15);
NVRM_ASSERT(sizeof(NV2080_CTRL_CE_GET_FAULT_METHOD_BUFFER_SIZE_PARAMS) == 4);
NVRM_ASSERT(sizeof(NV_MEMORY_DESC_PARAMS) == 24);
NVRM_ASSERT(sizeof(NV_CHANNEL_ALLOC_PARAMS) == 360);
NVRM_ASSERT(offsetof(NV_CHANNEL_ALLOC_PARAMS, gpFifoOffset) == 8);
NVRM_ASSERT(offsetof(NV_CHANNEL_ALLOC_PARAMS, flags) == 20);
NVRM_ASSERT(offsetof(NV_CHANNEL_ALLOC_PARAMS, hVASpace) == 28);
NVRM_ASSERT(offsetof(NV_CHANNEL_ALLOC_PARAMS, userdOffset) == 64);
NVRM_ASSERT(offsetof(NV_CHANNEL_ALLOC_PARAMS, engineType) == 128);
NVRM_ASSERT(offsetof(NV_CHANNEL_ALLOC_PARAMS, instanceMem) == 144);
NVRM_ASSERT(offsetof(NV_CHANNEL_ALLOC_PARAMS, userdMem) == 168);
NVRM_ASSERT(offsetof(NV_CHANNEL_ALLOC_PARAMS, ramfcMem) == 192);
NVRM_ASSERT(offsetof(NV_CHANNEL_ALLOC_PARAMS, mthdbufMem) == 216);
NVRM_ASSERT(offsetof(NV_CHANNEL_ALLOC_PARAMS, hPhysChannelGroup) == 240);
NVRM_ASSERT(offsetof(NV_CHANNEL_ALLOC_PARAMS, internalFlags) == 244);
NVRM_ASSERT(offsetof(NV_CHANNEL_ALLOC_PARAMS, errorNotifierMem) == 248);
NVRM_ASSERT(offsetof(NV_CHANNEL_ALLOC_PARAMS, ProcessID) == 296);
NVRM_ASSERT(offsetof(NV_CHANNEL_ALLOC_PARAMS, hmacNonce) == 328);
NVRM_ASSERT(sizeof(NVA06F_CTRL_BIND_PARAMS) == 4);
NVRM_ASSERT(sizeof(NVA06F_CTRL_GPFIFO_SCHEDULE_PARAMS) == 2);
NVRM_ASSERT(sizeof(NVC0B5_ALLOCATION_PARAMETERS) == 8);
NVRM_ASSERT(sizeof(NVC36F_CTRL_CMD_GPFIFO_GET_WORK_SUBMIT_TOKEN_PARAMS) == 4);

/* ---- les moteurs (r535_fifo_runl_ctor) */
struct engine {
	char name[NV2080_CTRL_FIFO_GET_DEVICE_INFO_TABLE_ENGINE_MAX_NAME_LEN + 1];
	u32 rm_type, runlist, inst, fifo_tag, mmu_fault_id, pbdma, npbdma, desc;
};

static struct engine engines[NV2080_CTRL_FIFO_GET_DEVICE_INFO_TABLE_MAX_ENTRIES];
static u32 nengines;

static const char *rm_engine_name(u32 t)
{
	static char b[16];
	if (t >= RM_ENGINE_TYPE_GR0 && t < RM_ENGINE_TYPE_COPY0)
		snprintf(b, sizeof b, "GR%u", t - RM_ENGINE_TYPE_GR0);
	else if (t >= RM_ENGINE_TYPE_COPY0 && t <= RM_ENGINE_TYPE_COPY9)
		snprintf(b, sizeof b, "COPY%u", t - RM_ENGINE_TYPE_COPY0);
	else if (t >= 0x1d && t <= 0x24)
		snprintf(b, sizeof b, "NVDEC%u", t - 0x1d);
	else if (t >= 0x25 && t <= 0x27)
		snprintf(b, sizeof b, "NVENC%u", t - 0x25);
	else if (t >= 0x35 && t <= 0x3c)
		snprintf(b, sizeof b, "NVJPEG%u", t - 0x35);
	else
		switch (t) {
		case RM_ENGINE_TYPE_SW: return "SW";
		case 0x30: return "SEC2";
		case 0x3d: return "OFA";
		default: snprintf(b, sizeof b, "%#x", t);
		}
	return b;
}

/* NV2080_CTRL_CMD_FIFO_GET_DEVICE_INFO_TABLE sur le sous-appareil interne (gsp->internal.device.subdevice : les
 * poignées de GET_GSP_STATIC_INFO), une seule demande (baseIndex 0) comme nouveau -> 0, -1 */
static int engines_get(void)
{
	NV2080_CTRL_FIFO_GET_DEVICE_INFO_TABLE_PARAMS *p = calloc(1, sizeof *p);
	if (!p)
		return -1;
	int r = rm_ctrl(SI.hclient, SI.hsubdevice, NV2080_CTRL_CMD_FIFO_GET_DEVICE_INFO_TABLE, p, sizeof *p,
			"FIFO_GET_DEVICE_INFO_TABLE");
	if (r < 0) {
		free(p);
		return -1;
	}
	u32 n = umin(p->numEntries, NV2080_CTRL_FIFO_GET_DEVICE_INFO_TABLE_MAX_ENTRIES);
	slog("   %u moteur(s)%s :\n", p->numEntries, p->bMore ? " (et d'autres : bMore, pas lus, comme nouveau)" : "");
	nengines = 0;
	for (u32 i = 0; i < n; i++) {
		const NV2080_CTRL_FIFO_DEVICE_ENTRY *e = &p->entries[i];
		struct engine *g = &engines[nengines++];
		memset(g, 0, sizeof *g);
		for (u32 k = 0; k < sizeof e->engineName && e->engineName[k]; k++)
			g->name[k] = e->engineName[k] >= 32 && e->engineName[k] < 127 ? e->engineName[k] : '?';
		g->rm_type = e->engineData[ENGINE_INFO_TYPE_RM_ENGINE_TYPE];
		g->runlist = e->engineData[ENGINE_INFO_TYPE_RUNLIST];
		g->inst = e->engineData[ENGINE_INFO_TYPE_INSTANCE_ID];
		g->fifo_tag = e->engineData[ENGINE_INFO_TYPE_FIFO_TAG];
		g->mmu_fault_id = e->engineData[ENGINE_INFO_TYPE_MMU_FAULT_ID];
		g->desc = e->engineData[ENGINE_INFO_TYPE_ENG_DESC];
		g->npbdma = e->numPbdmas;
		g->pbdma = e->numPbdmas ? e->pbdmaIds[0] : ~0u;
		slog("   moteur %2u : « %s » RM %-7s liste %2u, instance %u, étiquette %2u, faute MMU %3u, desc %08x, "
		     "PBDMA %u (%u : %u %u), reset %u, intr %u, hôte %u\n", i, g->name, rm_engine_name(g->rm_type),
		     g->runlist, g->inst, g->fifo_tag, g->mmu_fault_id, g->desc, g->pbdma, e->numPbdmas, e->pbdmaIds[0],
		     e->pbdmaIds[1], e->engineData[ENGINE_INFO_TYPE_RESET], e->engineData[ENGINE_INFO_TYPE_INTR],
		     e->engineData[ENGINE_INFO_TYPE_IS_HOST_DRIVEN_ENGINE]);
	}
	free(p);
	return nengines ? 0 : -1;
}

/* nvif_fifo_runlist_ce : les listes qui ont un moteur de copie, sans celles du moteur graphique s'il en reste
 * (nouveau_accel_ce_init) ; la plus petite (__ffs64) ; son premier moteur de copie (r535_chan_ramfc_write : le
 * premier moteur de la liste) -> l'indice dans engines, -1 */
static int engines_pick_ce(void)
{
	u64 gr = 0, ce = 0;
	for (u32 i = 0; i < nengines; i++) {
		const struct engine *g = &engines[i];
		if (g->runlist >= 64)
			continue;
		if (g->rm_type == RM_ENGINE_TYPE_GR0)
			gr |= 1ull << g->runlist;
		if (g->rm_type >= RM_ENGINE_TYPE_COPY0 && g->rm_type <= RM_ENGINE_TYPE_COPY9)
			ce |= 1ull << g->runlist;
	}
	u64 m = ce & ~gr;
	if (!m)
		m = ce;
	slog("   listes : graphiques %#lx, copie %#lx -> copie sans graphique %#lx\n", (unsigned long)gr,
	     (unsigned long)ce, (unsigned long)(ce & ~gr));
	if (!m)
		return -1;
	u32 rl = (u32)__builtin_ctzll(m);
	for (u32 i = 0; i < nengines; i++)
		if (engines[i].runlist == rl)
			return engines[i].rm_type >= RM_ENGINE_TYPE_COPY0 && engines[i].rm_type <= RM_ENGINE_TYPE_COPY9
				       ? (int)i
				       : -1;
	return -1;
}

/* ---- le canal */
#define CHAN_PUSH_SIZE 0x10000	/* nouveau_channel_ctor : plength */
#define CHAN_GPFIFO_SIZE 0x2000 /* ilength : 1024 entrées */
#define CHAN_INST_SIZE 0x1000	/* gf100_chan_inst */
#define CHAN_USERD_SIZE 0x200	/* gv100_chan_userd */
#define CHAN_USERD_PAGE 0x1000	/* nouveau : une page de VRAM pour l'USERD */
#define CHAN_PUSH_HOST 0	/* PUSH906F_SUBC_NVC36F */
#define CHAN_PUSH_CE 4		/* PUSH906F_SUBC_NVA0B5 */
#define USERD_PUT 0x40
#define USERD_GET 0x44
#define USERD_REF 0x48
#define USERD_PUT_HI 0x4c
#define USERD_TOP_GET 0x58
#define USERD_TOP_GET_HI 0x5c
#define USERD_GET_HI 0x60
#define USERD_GP_GET 0x88
#define USERD_GP_PUT 0x8c
#define TU102_USERMODE 0xbb0000 /* 0xb80000 (fonction virtuelle) + 0x30000 */
#define USERMODE_DOORBELL 0x90

struct chan {
	u32 chid, runlist, eng_type, ce_inst, pbdma, fifo_tag;
	u32 mthdbuf_size;
	struct rmobj obj, ce;
	u32 token, token_rm;
	struct gbuf push; /* le tampon de commandes (0x10000) puis les entrées GPFIFO (0x2000), en mémoire du PC */
	struct gbuf inst, userd; /* en VRAM */
	struct gbuf mthdbuf;	 /* en mémoire du PC */
	u32 *pb;		 /* push.cpu */
	u32 pb_cur, pb_bgn;	 /* en mots */
	u32 gp_put, gp_max, gp_sent;
};

/* nvkm_chan_new_ : le bloc d'instance à zéro puis join ; USERD : sa page à zéro (gf100_chan_userd_clear n'en met que
 * certains mots ; la page entière ici) */
static void chan_mem_init(struct chan *c, const struct vmm *v)
{
	vram_fill(c->inst.addr, CHAN_INST_SIZE, 0);
	vmm_join(v, c->inst.addr);
	vram_fill(c->userd.addr, CHAN_USERD_PAGE, 0);
	slog("   USERD %010lx : à zéro (GP_GET %u, GP_PUT %u)\n", (unsigned long)c->userd.addr,
	     vram_rd32(c->userd.addr + USERD_GP_GET), vram_rd32(c->userd.addr + USERD_GP_PUT));
}

/* r535_chan_alloc (priv = true, runq = 0, comme le canal de copie de nouveau) sous l'appareil de l'espace
 * d'adressage, puis r535_chan_ramfc_write : BIND (le type du moteur) et GPFIFO_SCHEDULE (bEnable) */
static int chan_alloc(struct chan *c, struct rmdev *d, const struct rmobj *vas)
{
	NV_CHANNEL_ALLOC_PARAMS *a = calloc(1, sizeof *a);
	if (!a)
		return -1;
	const u32 userd_p = c->chid / 8, userd_i = c->chid % 8; /* CHID_PER_USERD */
	a->gpFifoOffset = c->push.va + CHAN_PUSH_SIZE;
	a->gpFifoEntries = CHAN_GPFIFO_SIZE / 8;
	a->flags = NVOS04_FLAGS_GROUP_CHANNEL_RUNQUEUE(0) | NVOS04_FLAGS_PRIVILEGED_CHANNEL_TRUE |
		   NVOS04_FLAGS_CHANNEL_USERD_INDEX_VALUE(userd_i) | NVOS04_FLAGS_CHANNEL_USERD_INDEX_PAGE_VALUE(userd_p) |
		   NVOS04_FLAGS_CHANNEL_USERD_INDEX_PAGE_FIXED_TRUE;
	a->hVASpace = vas->handle;
	a->engineType = c->eng_type;
	a->instanceMem.base = c->inst.addr;
	a->instanceMem.size = CHAN_INST_SIZE;
	a->instanceMem.addressSpace = ADDR_FBMEM;
	a->instanceMem.cacheAttrib = NV_MEMORY_CACHED;
	a->userdMem.base = c->userd.addr;
	a->userdMem.size = CHAN_USERD_SIZE;
	a->userdMem.addressSpace = ADDR_FBMEM;
	a->userdMem.cacheAttrib = NV_MEMORY_CACHED;
	a->ramfcMem.base = c->inst.addr;
	a->ramfcMem.size = 0x200;
	a->ramfcMem.addressSpace = ADDR_FBMEM;
	a->ramfcMem.cacheAttrib = NV_MEMORY_CACHED;
	a->mthdbufMem.base = c->mthdbuf.addr;
	a->mthdbufMem.size = c->mthdbuf_size;
	a->mthdbufMem.addressSpace = ADDR_SYSMEM;
	a->mthdbufMem.cacheAttrib = NV_MEMORY_UNCACHED;
	a->internalFlags = NV_KERNELCHANNEL_ALLOC_INTERNALFLAGS_PRIVILEGE_ADMIN |
			   NV_KERNELCHANNEL_ALLOC_INTERNALFLAGS_ERROR_NOTIFIER_TYPE_NONE |
			   NV_KERNELCHANNEL_ALLOC_INTERNALFLAGS_ECC_ERROR_NOTIFIER_TYPE_NONE;
	slog("   canal %u : GPFIFO GPU %lx (%u entrées), drapeaux %08x, moteur %#x, instance %lx, USERD %lx, RAMFC %lx, "
	     "méthodes %lx (%u octets), interne %#x\n", c->chid, (unsigned long)a->gpFifoOffset, a->gpFifoEntries,
	     a->flags, a->engineType, (unsigned long)a->instanceMem.base, (unsigned long)a->userdMem.base,
	     (unsigned long)a->ramfcMem.base, (unsigned long)a->mthdbufMem.base, (u32)a->mthdbufMem.size,
	     a->internalFlags);
	int r = rm_alloc(&c->obj, d->client.handle, d->device.handle, NVKM_RM_CHAN(c->chid), TURING_CHANNEL_GPFIFO_A, a,
			 sizeof *a, "canal (TURING_CHANNEL_GPFIFO_A)");
	free(a);
	return r;
}

static int chan_bind_schedule(struct chan *c)
{
	NVA06F_CTRL_BIND_PARAMS b = {c->eng_type};
	if (rm_ctrl(c->obj.hclient, c->obj.handle, NVA06F_CTRL_CMD_BIND, &b, sizeof b, "NVA06F BIND") < 0)
		return -1;
	NVA06F_CTRL_GPFIFO_SCHEDULE_PARAMS s = {1, 0};
	return rm_ctrl(c->obj.hclient, c->obj.handle, NVA06F_CTRL_CMD_GPFIFO_SCHEDULE, &s, sizeof s,
		       "NVA06F GPFIFO_SCHEDULE");
}

/* le jeton de la sonnette : tu102_chan_doorbell_handle ((liste << 16) | canal), et celui que RM donne */
static void chan_token(struct chan *c)
{
	c->token = (c->runlist << 16) | c->chid;
	NVC36F_CTRL_CMD_GPFIFO_GET_WORK_SUBMIT_TOKEN_PARAMS t = {~0u};
	c->token_rm = ~0u;
	if (rm_ctrl(c->obj.hclient, c->obj.handle, NVC36F_CTRL_CMD_GPFIFO_GET_WORK_SUBMIT_TOKEN, &t, sizeof t,
		    "NVC36F GET_WORK_SUBMIT_TOKEN") == 0)
		c->token_rm = t.workSubmitToken;
	slog("   jeton : nouveau (liste %u << 16 | canal %u) %08x ; RM %08x%s\n", c->runlist, c->chid, c->token,
	     c->token_rm, c->token_rm == ~0u ? " (pas eu : celui de nouveau sert)"
		      : c->token_rm == c->token ? " (les mêmes)" : " (DIFFÉRENTS : celui de RM sert)");
	if (c->token_rm != ~0u)
		c->token = c->token_rm;
}

/* r535_ce_alloc : version 1, NV2080_ENGINE_TYPE_COPY0 + instance */
static int chan_ce_alloc(struct chan *c)
{
	NVC0B5_ALLOCATION_PARAMETERS a = {1, NV2080_ENGINE_TYPE_COPY0 + c->ce_inst};
	return rm_alloc(&c->ce, c->obj.hclient, c->obj.handle, TURING_DMA_COPY_A, TURING_DMA_COPY_A, &a, sizeof a,
			"copie (TURING_DMA_COPY_A)");
}

/* ---- le tampon de commandes (push906f.h : PUSH_HDR avec SEC_OP INC_METHOD) */
static int pb_room(struct chan *c, u32 n)
{
	if (c->pb_cur + n > CHAN_PUSH_SIZE / 4) {
		slog("   tampon de commandes plein (%u mots, %u de plus)\n", c->pb_cur, n);
		return -1;
	}
	return 0;
}

/* une méthode et ses n données, en adresses croissantes */
static int pb_mthd(struct chan *c, u32 subc, u32 mthd, u32 n, const u32 *data)
{
	if (n == 0 || n > 0x1fff || mthd & 3 || mthd > 0x3ffc || subc > 7 || pb_room(c, 1 + n) < 0)
		return -1;
	c->pb[c->pb_cur++] = (1u << 29) | (n << 16) | (subc << 13) | (mthd >> 2);
	for (u32 i = 0; i < n; i++)
		c->pb[c->pb_cur++] = data[i];
	return 0;
}

static int pb_1(struct chan *c, u32 subc, u32 mthd, u32 v)
{
	return pb_mthd(c, subc, mthd, 1, &v);
}

/* nvif_chan506f_gpfifo_push + nvif_chanc36f_gpfifo_kick : l'entrée GPFIFO du morceau [pb_bgn, pb_cur) (adresse,
 * longueur en mots << 10), GP_PUT dans l'USERD, relecture (l'écriture PRAMIN arrivée en VRAM), la sonnette */
static int chan_kick(struct chan *c)
{
	u32 n = c->pb_cur - c->pb_bgn;
	if (!n)
		return 0;
	if (((c->gp_put + 1) & c->gp_max) == (vram_rd32(c->userd.addr + USERD_GP_GET) & c->gp_max)) {
		slog("   GPFIFO pleine\n");
		return -1;
	}
	const u64 addr = c->push.va + (u64)c->pb_bgn * 4;
	volatile u32 *gp = (volatile u32 *)(c->push.cpu + CHAN_PUSH_SIZE + c->gp_put * 8);
	gp[0] = (u32)addr;
	gp[1] = (u32)(addr >> 32) | (n << 10);
	const u32 e = c->gp_put;
	c->gp_put = (c->gp_put + 1) & c->gp_max;
	c->pb_bgn = c->pb_cur;
	__sync_synchronize();
	vram_wr32(c->userd.addr + USERD_GP_PUT, c->gp_put);
	u32 back = vram_rd32(c->userd.addr + USERD_GP_PUT);
	__sync_synchronize();
	/* la sonnette ne marche que si 0xb65000 bit 31 est mis (tu102_fifo_init_pbdmas, sans GSP) ; sous GSP-RM, RM
	 * devrait l'avoir fait : on le note, et on le met s'il manque (une fois) */
	if (!c->gp_sent) {
		u32 db = rd(0xb65000);
		slog("   sonnette : 0xb65000 = %08x%s\n", db, db & 0x80000000u ? "" : " : bit 31 absent, mis (comme nouveau sans GSP)");
		if (!(db & 0x80000000u))
			mask(0xb65000, 0x80000000u, 0x80000000u);
	}
	wr(TU102_USERMODE + USERMODE_DOORBELL, c->token);
	c->gp_sent++;
	slog("   GPFIFO[%u] = %08x %08x (GPU %lx, %u mots) ; GP_PUT <- %u (relu %u) ; sonnette 0x%06x <- %08x\n", e,
	     gp[0], gp[1], (unsigned long)addr, n, c->gp_put, back, TU102_USERMODE + USERMODE_DOORBELL, c->token);
	return 0;
}

/* l'état du canal, pour le journal (une attente trop longue) : l'USERD (par PRAMIN), la RAM des canaux
 * (0x800000 + canal * 8), la liste (0x002284 + liste * 8), le moteur (0x002640 + étiquette * 8), le PBDMA
 * (0x040000 + n * 0x2000) et les fautes de la MMU */
static void chan_dump(const struct chan *c, const char *when)
{
	const u64 u = c->userd.addr;
	slog("   %s : USERD : GP_GET %u, GP_PUT %u, Get %08x:%08x, Put %08x:%08x, TopLevelGet %08x:%08x, Ref %08x\n",
	     when, vram_rd32(u + USERD_GP_GET), vram_rd32(u + USERD_GP_PUT), vram_rd32(u + USERD_GET_HI),
	     vram_rd32(u + USERD_GET), vram_rd32(u + USERD_PUT_HI), vram_rd32(u + USERD_PUT),
	     vram_rd32(u + USERD_TOP_GET_HI), vram_rd32(u + USERD_TOP_GET), vram_rd32(u + USERD_REF));
	slog("   %s : canal %u : CCSR %08x %08x ; liste %u : %08x %08x ; moteur (étiquette %u) : %08x %08x\n", when,
	     c->chid, rd(0x800000 + c->chid * 8), rd(0x800004 + c->chid * 8), c->runlist, rd(0x002280 + c->runlist * 8),
	     rd(0x002284 + c->runlist * 8), c->fifo_tag, rd(0x002640 + c->fifo_tag * 8), rd(0x002644 + c->fifo_tag * 8));
	if (c->pbdma < 32) {
		const u32 b = 0x040000 + c->pbdma * 0x2000;
		char line[200];
		for (u32 o = 0x040; o < 0x0c0; o += 0x20) {
			int n = snprintf(line, sizeof line, "   %s : PBDMA %u +%03x :", when, c->pbdma, o);
			for (u32 k = 0; k < 0x20; k += 4)
				n += snprintf(line + n, sizeof line - n, " %08x", rd(b + o + k));
			slog("%s\n", line);
		}
		slog("   %s : PBDMA %u : canal (+120) %08x, intr (+148) %08x, intr_en (+14c) %08x, +150 %08x, +154 %08x\n",
		     when, c->pbdma, rd(b + 0x120), rd(b + 0x148), rd(b + 0x14c), rd(b + 0x150), rd(b + 0x154));
	}
	show_mmu_fault_regs(when);
}

/* r535_chan_ramfc_clear (l'objet du canal) après l'objet de copie (nvkm_rm_engine_obj_dtor) */
static int chan_free(struct chan *c)
{
	int r = 0;
	r |= rm_free(&c->ce);
	r |= rm_free(&c->obj);
	return r ? -1 : 0;
}
