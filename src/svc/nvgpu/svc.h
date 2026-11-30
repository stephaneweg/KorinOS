/* svc.h - inclus par nvgpu.c après gr.h : le service « nvgpu » (étape 4 de docs/etude/NVIDIA-T1200.md), protocole
 * dans nvgpu_proto.h. Lancé à la main (sudo nvgpu start ; jamais par hwmanager tant que la ligne de drivers.txt
 * reste en commentaire), il démarre GSP-RM une fois (gsp_boot, comme « gsp »), fait le contexte doré du moteur
 * graphique (gr.h, r535_gr_oneinit), prend un canal de copie à lui (la remise à zéro de la VRAM), s'inscrit, puis
 * sert jusqu'à « sudo nvgpu stop » : tout ce qu'ont les clients est libéré, puis GSP-RM est arrêté (gsp_shutdown,
 * WPR2 levé).
 *
 * Comme nouveau en client de GSP-RM (rm/r535) pour chaque objet ; ce que nouveau fait pour un process qui ouvre
 * /dev/dri (nouveau_abi16, nouveau_exec, nvif) est fait ici pour un client :
 *	appareil   un client RM, son appareil et son sous-appareil (nvkm_gsp_client_device_ctor), FERMI_VASPACE_A
 *	           externe et DMA_SET_PAGE_DIRECTORY (r535_mmu_promote_vmm) sur nos tables (pgt.h)
 *	contexte   un canal (nvkm_chan_new_ : instance de 4 Ko à zéro, join, USERD dans un tableau de 2048 x 0x200
 *	           octets comme fifo->userd, à zéro ; r535_chan_alloc avec priv = false comme les canaux d'abi16,
 *	           r535_chan_ramfc_write : BIND puis GPFIFO_SCHEDULE, le premier moteur de la liste) ; puis les objets
 *	           (nouveau_ws_context_create : copie, 2D, 3D, M2MF, calcul ; nvkm_rm_engine_obj_new : la copie par
 *	           r535_ce_alloc, les autres sans paramètres), r535_gr_chan_new (PROMOTE_CTX) avant le premier objet
 *	           graphique ; à la fin, les objets, le canal, puis ses tampons de contexte (r535_gr_ctor : RM les veut
 *	           projetés jusqu'à la libération du canal)
 *	lots       nouveau_exec_job_run : les entrées GPFIFO du client (nvif_chan506f_gpfifo_push, NO_PREFETCH au bit
 *	           31), puis une barrière (gv100_fence_emit32 en 64 bits : SEM_ADDR, SEM_PAYLOAD, SEM_EXECUTE RELEASE
 *	           avec WFI, MEM_OP SYS_MEMBAR) dans une entrée à nous, GP_PUT, la sonnette
 *	erreurs    RC_TRIGGERED (r535_fifo_rc_triggered -> nvkm_chan_error) : le contexte de ce canal est perdu ;
 *	           un lot sans fin (nouveau_exec_job_timeout -> nouveau_channel_kill) : le canal est libéré chez RM.
 * Deux fils, un verrou (S.lock) pour tout l'état, comme intelgpu : le principal prend les requêtes ; le second
 * lit les événements de GSP-RM, les barrières, répond aux attentes, rend la VRAM en attente, garde le journal. */

#ifndef SVF_ENDS
#define SVF_ENDS 1
#endif
#ifndef SVC_OP_END
#define SVC_OP_END 0xFFFF
#endif
#ifndef SVC_OP_SIGNAL
#define SVC_OP_SIGNAL 0xFFFD
#endif
#define E_SRCH -3
#define E_BUSY -16
#define E_TIMEDOUT -110
#define NVG_DEFER 1 /* (handle) réponse donnée plus tard */
#define MSG32(m, off) (*(u32 *)((u8 *)(m) + (off)))

#define NVG_LOG_FILE "/home/public/nvgpu-service.log"
#define CLIENT_MAX 32
#define CHUNK_MAX 64
#define DEV_MAX 32
#define DEV_PER_CLIENT 8
#define CTX_MAX 64
#define CTX_PER_DEV 16
#define MEM_MAX 4096
#define DEFER_MAX 128
#define QUAR_MAX 512
#define CHID_MAX 2048
#define SVC_VA_BASE NVG_VA_END	     /* les adresses du service, dans chaque appareil (sous 2^40) */
#define SVC_VA_SIZE (64ull << 30)
#define RING_GPFIFO 0x0000	     /* le bloc d'un canal : GPFIFO (1024 entrées)... */
#define RING_FENCE 0x2000	     /* ... puis 1024 barrières de 64 octets, une par entrée */
#define RING_SIZE 0x12000
#define RING_ENTRIES 1024
#define FENCE_WORDS 12
#define SVC_PUSH_SIZE 0x4000	     /* les commandes du canal de copie du service */

/* les méthodes de l'hôte, en plus de celles de copy.h (clc46f.h) */
#define NVC46F_SEM_EXECUTE_PAYLOAD_SIZE_64BIT (1u << 24)
#define NVC5B5_SET_DST_PHYS_MODE 0x0264
#define NVC5B5_OFFSET_OUT_UPPER 0x0408
#define NVC5B5_SET_REMAP_CONST_A 0x0700
#define NVC5B5_SET_REMAP_COMPONENTS 0x0708
#define NVC5B5_LAUNCH_DMA_REMAP_ENABLE (1u << 10)
#define NVC5B5_LAUNCH_DMA_DST_TYPE_PHYSICAL (1u << 13)
#define REMAP_COMPONENTS_CONST_A_FOUR 0x00034444u /* DST_X..W CONST_A, COMPONENT_SIZE_FOUR, 1 source, 1 destination */

/* ---- l'état */
struct chunk {
	long buf;
	u64 phys, bytes;
	u8 *va;
};

struct client {
	int pid;
	struct chunk ch[CHUNK_MAX];
	int nch;
};

struct dev {
	int used;
	u16 gen;
	int owner; /* pid (0 : le service lui-même) */
	u32 rmid;
	struct rmdev rm;
	struct rmobj vas;
	int pd_set;
	struct pgt pgt;
	struct ralloc sva; /* ses adresses du service */
	int nctx;
};

struct mem {
	int used;
	u16 gen;
	int owner, dev;
	u64 addr, size;
};

enum { CTX_CE = 1, CTX_GR = 2 };

struct ctx {
	int used;
	u16 gen;
	int owner, dev, kind, priv;
	u32 engines;
	u32 chid, runlist, eng_type, pbdma, token;
	u64 inst, userd;
	struct gmem ring, mthd;
	u64 ring_va, fence_page_va, fence_va;
	volatile struct nvg_fence *fence; /* la barrière, vue d'ici */
	long fence_buf;			  /* le morceau qui la porte (-1 : le service) */
	struct rmobj chan, obj[5];
	u32 obj_cls[5];
	int nobj;
	struct grctx gr;
	int killed; /* le canal libéré chez RM (perdu par délai, ou fin) */
	u32 lost;   /* NVG_LOST_* << 16 | détail */
	u64 submitted, completed;
	u32 gp_put, gp_done;
	int more; /* des entrées données sans barrière (NVG_EXEC_MORE) */
	struct {
		u64 value;
		u32 gp_end;
	} rec[RING_ENTRIES];
	u32 rec_head, rec_tail;
	long t_progress;
	u64 execs;
};

struct defer {
	int used, kind; /* 1 : NVG_OP_WAIT ; 2 : NVG_OP_CTX_DESTROY */
	long req;
	int pid, ctx;
	u16 gen;
	u64 value;
	long deadline;
};

struct quar {
	int used, dev;
	u64 addr, size;
	int n;
	struct {
		int ctx;
		u16 gen;
		u64 value;
	} w[CTX_PER_DEV];
};

static struct client clients[CLIENT_MAX];
static struct dev devs[DEV_MAX];
static struct ctx *ctxs[CTX_MAX];
static struct mem mems[MEM_MAX];
static struct defer defers[DEFER_MAX];
static struct quar quars[QUAR_MAX];

static struct {
	u32 lock;
	volatile int stop, thread_done;
	int dead;
	long chan;
	int gr_eng, ce_eng;
	u32 grce_inst;
	u32 mthdbuf_size;
	u64 userd_base;
	struct gmem flush;
	u32 flush_before;
	int flush_set;
	u32 next_rmid;
	u8 chids[CHID_MAX / 8];
	long hang_ms;
	u64 execs, lost;
	long t_start, t_saved;
	u32 tee_boot, tee_saved;
	int svc_dev, svc_ctx;
	struct gmem svc_fence, svc_push;
	u64 svc_push_va;
} S;

static u8 eng_stack[64 * 1024] __attribute__((aligned(16)));
static void chan_dump_ctx(const struct ctx *c);

/* ---- les numéros */
static int chid_get(void)
{
	for (u32 i = 0; i < CHID_MAX; i++)
		if (!(S.chids[i / 8] & (1u << (i % 8)))) {
			S.chids[i / 8] |= (u8)(1u << (i % 8));
			return (int)i;
		}
	return -1;
}

static void chid_put(u32 i)
{
	if (i < CHID_MAX)
		S.chids[i / 8] &= (u8)~(1u << (i % 8));
}

/* un client RM : les numéros (NVKM_RM_CLIENT(id)) ne sont pas repris tant qu'un appareil les tient */
static u32 rmid_get(void)
{
	for (;;) {
		u32 id = S.next_rmid++ & 0xffff;
		if (!id || id == 0xffff)
			continue;
		int busy = 0;
		for (int i = 0; i < DEV_MAX; i++)
			busy |= devs[i].used && devs[i].rmid == id;
		if (!busy)
			return id;
	}
}

static u32 handle_of(int idx, u16 gen)
{
	return (u32)gen << 16 | (u32)idx;
}

static struct client *client_of(int pid, int create)
{
	struct client *fr = 0;
	for (int i = 0; i < CLIENT_MAX; i++) {
		if (clients[i].pid == pid)
			return &clients[i];
		if (!clients[i].pid && !fr)
			fr = &clients[i];
	}
	if (!create || !fr)
		return 0;
	memset(fr, 0, sizeof *fr);
	fr->pid = pid;
	return fr;
}

static struct chunk *chunk_of(struct client *cl, long buf)
{
	for (int i = 0; cl && i < cl->nch; i++)
		if (cl->ch[i].buf == buf)
			return &cl->ch[i];
	return 0;
}

static struct dev *dev_get(u64 h, int pid, int *idx)
{
	const u32 i = (u32)h & 0xffff, g = (u32)(h >> 16) & 0xffff;
	if (h >> 32 || i >= DEV_MAX || !devs[i].used || devs[i].gen != g || devs[i].owner != pid)
		return 0;
	if (idx)
		*idx = (int)i;
	return &devs[i];
}

static struct ctx *ctx_get(u64 h, int pid)
{
	const u32 i = (u32)h & 0xffff, g = (u32)(h >> 16) & 0xffff;
	if (h >> 32 || i >= CTX_MAX || !ctxs[i] || !ctxs[i]->used || ctxs[i]->gen != g || ctxs[i]->owner != pid)
		return 0;
	return ctxs[i];
}

static struct mem *mem_get(u64 h, int pid, int dev)
{
	const u32 i = (u32)h & 0xffff, g = (u32)(h >> 16) & 0xffff;
	if (h >> 32 || i >= MEM_MAX || !mems[i].used || mems[i].gen != g || mems[i].owner != pid || mems[i].dev != dev)
		return 0;
	return &mems[i];
}

static u64 vram_used_by(int pid)
{
	u64 n = 0;
	for (int i = 0; i < MEM_MAX; i++)
		if (mems[i].used && mems[i].owner == pid)
			n += mems[i].size;
	return n;
}

/* ---- les appareils */

/* un appareil : client RM, appareil, sous-appareil, FERMI_VASPACE_A externe sur nos tables -> son numéro, -1 */
static int dev_new(int owner)
{
	int di = -1;
	for (int i = 0; i < DEV_MAX && di < 0; i++)
		if (!devs[i].used)
			di = i;
	if (di < 0)
		return -1;
	struct dev *d = &devs[di];
	const u16 gen = (u16)(d->gen + 1 ? d->gen + 1 : 1);
	memset(d, 0, sizeof *d);
	d->gen = gen;
	d->used = 1;
	d->owner = owner;
	d->rmid = rmid_get();
	if (pgt_init(&d->pgt, owner ? "appareil" : "service") < 0 || ra_add(&d->sva, SVC_VA_BASE, SVC_VA_SIZE) < 0)
		goto fail;
	if (rm_client_device_ctor(&d->rm, d->rmid) < 0)
		goto fail;
	{
		NV_VASPACE_ALLOCATION_PARAMETERS a;
		memset(&a, 0, sizeof a);
		a.index = NV_VASPACE_ALLOCATION_INDEX_GPU_NEW;
		a.flags = NV_VASPACE_ALLOCATION_FLAGS_IS_EXTERNALLY_OWNED;
		if (rm_alloc(&d->vas, d->rm.client.handle, d->rm.device.handle, NVKM_RM_VASPACE, FERMI_VASPACE_A, &a,
			     sizeof a, "espace d'adressage (FERMI_VASPACE_A, externe)") < 0)
			goto fail;
		NV0080_CTRL_DMA_SET_PAGE_DIRECTORY_PARAMS p;
		memset(&p, 0, sizeof p);
		p.physAddress = d->pgt.root.addr;
		p.numEntries = 1u << 2;
		p.flags = NV0080_CTRL_DMA_SET_PAGE_DIRECTORY_FLAGS_APERTURE_VIDMEM;
		p.hVASpace = d->vas.handle;
		if (rm_ctrl(d->rm.client.handle, d->rm.device.handle, NV0080_CTRL_CMD_DMA_SET_PAGE_DIRECTORY, &p, sizeof p,
			    "DMA_SET_PAGE_DIRECTORY") < 0)
			goto fail;
		d->pd_set = 1;
	}
	return di;
fail:
	vaspace_del(&d->rm, &d->vas, &d->pd_set);
	rm_client_device_dtor(&d->rm);
	pgt_fini(&d->pgt);
	ra_fini(&d->sva);
	d->used = 0;
	return -1;
}

static void quar_release_dev(int di);

/* (sans contexte) r535_mmu_vaspace_del, l'appareil et le client RM, sa VRAM, ses tables */
static void dev_free(int di)
{
	struct dev *d = &devs[di];
	if (!d->used)
		return;
	for (int i = 0; i < MEM_MAX; i++)
		if (mems[i].used && mems[i].dev == di) {
			vram_put(mems[i].addr, mems[i].size);
			mems[i].used = 0;
		}
	quar_release_dev(di);
	vaspace_del(&d->rm, &d->vas, &d->pd_set);
	rm_client_device_dtor(&d->rm);
	pgt_fini(&d->pgt);
	ra_fini(&d->sva);
	d->used = 0;
}

/* ---- la VRAM rendue en attente de la fin des lots déjà donnés */
static int quar_done(const struct quar *q)
{
	for (int k = 0; k < q->n; k++) {
		const struct ctx *c = q->w[k].ctx >= 0 ? ctxs[q->w[k].ctx] : 0;
		if (c && c->used && c->gen == q->w[k].gen && !c->lost && c->completed < q->w[k].value)
			return 0;
	}
	return 1;
}

static void quar_run(void)
{
	for (int i = 0; i < QUAR_MAX; i++)
		if (quars[i].used && quar_done(&quars[i])) {
			vram_put(quars[i].addr, quars[i].size);
			quars[i].used = 0;
		}
}

static void quar_release_dev(int di)
{
	for (int i = 0; i < QUAR_MAX; i++)
		if (quars[i].used && quars[i].dev == di) {
			vram_put(quars[i].addr, quars[i].size);
			quars[i].used = 0;
		}
}

/* la VRAM d'une mémoire rendue : tout de suite si aucun contexte de l'appareil n'a de lot en cours, sinon après */
static void vram_release(int di, u64 addr, u64 size)
{
	struct quar q;
	memset(&q, 0, sizeof q);
	q.used = 1;
	q.dev = di;
	q.addr = addr;
	q.size = size;
	for (int i = 0; i < CTX_MAX; i++) {
		const struct ctx *c = ctxs[i];
		if (c && c->used && c->dev == di && !c->lost && c->submitted > c->completed && q.n < CTX_PER_DEV) {
			q.w[q.n].ctx = i;
			q.w[q.n].gen = c->gen;
			q.w[q.n].value = c->submitted;
			q.n++;
		}
	}
	if (quar_done(&q)) {
		vram_put(addr, size);
		return;
	}
	for (int i = 0; i < QUAR_MAX; i++)
		if (!quars[i].used) {
			quars[i] = q;
			return;
		}
	slog("   VRAM : plus de place pour attendre la fin des lots : %lu Ko gardés jusqu'à la fin du service\n",
	     (unsigned long)(size >> 10));
}

/* ---- les contextes (canaux) */
static const char *engines_name(u32 e)
{
	static char b[48];
	int n = 0;
	b[0] = 0;
	static const char *const nm[5] = {"copie", "2D", "3D", "M2MF", "calcul"};
	for (int i = 0; i < 5; i++)
		if (e & (1u << i))
			n += snprintf(b + n, sizeof b - n, "%s%s", n ? "+" : "", nm[i]);
	return b;
}

static void ctx_lose(struct ctx *c, u32 why)
{
	if (c->lost)
		return;
	c->lost = why;
	S.lost++;
	c->fence->lost = why;
	slog("contexte du canal %u (client %d, %s) PERDU : %s (%#x) ; %lu lots donnés, %lu finis\n", c->chid, c->owner,
	     engines_name(c->engines),
	     why >> 16 == NVG_LOST_RC ? "erreur du canal (RC_TRIGGERED)" : why >> 16 == NVG_LOST_MMU ? "faute de la MMU"
	     : why >> 16 == NVG_LOST_TIMEOUT ? "lot sans fin" : "arrêt du service", why, (unsigned long)c->submitted,
	     (unsigned long)c->completed);
}

/* les objets puis le canal, chez RM (RM arrête le canal : le GPU ne touche plus à sa mémoire) */
static void ctx_kill(struct ctx *c)
{
	if (c->killed)
		return;
	for (int i = c->nobj - 1; i >= 0; i--)
		rm_free(&c->obj[i]);
	rm_free(&c->chan);
	c->killed = 1;
}

/* r535_chan_ramfc_clear puis r535_gr_chan_dtor : tout est rendu */
static void ctx_free(int ci)
{
	struct ctx *c = ctxs[ci];
	if (!c || !c->used)
		return;
	struct dev *d = &devs[c->dev];
	ctx_kill(c);
	gr_ctx_free(&d->pgt, &d->sva, &c->gr, 0);
	if (c->ring_va) {
		pgt_unmap(&d->pgt, c->ring_va, RING_SIZE);
		ra_put(&d->sva, c->ring_va, RING_SIZE);
	}
	if (c->fence_page_va) {
		pgt_unmap(&d->pgt, c->fence_page_va, 0x1000);
		ra_put(&d->sva, c->fence_page_va, 0x1000);
	}
	pgt_flush(&d->pgt);
	if (c->inst && c->inst != ~0ull)
		vram_put(c->inst, CHAN_INST_SIZE);
	dma_put(&c->ring);
	dma_put(&c->mthd);
	chid_put(c->chid);
	d->nctx--;
	c->used = 0;
	quar_run();
}

/* r535_ce_alloc (version 1, NV2080_ENGINE_TYPE_COPY0 + instance) */
static int ctx_obj_ce(struct ctx *c, struct dev *d, u32 inst)
{
	NVC0B5_ALLOCATION_PARAMETERS a = {1, NV2080_ENGINE_TYPE_COPY0 + inst};
	struct rmobj *o = &c->obj[c->nobj];
	if (rm_alloc(o, d->rm.client.handle, c->chan.handle, (0xb000u | c->chid) << 16 | (TURING_DMA_COPY_A & 0xffff),
		     TURING_DMA_COPY_A, &a, sizeof a, "copie (TURING_DMA_COPY_A)") < 0)
		return -1;
	c->obj_cls[c->nobj++] = TURING_DMA_COPY_A;
	return 0;
}

/* nvkm_rm_engine_obj_new pour le GR : nvkm_gsp_rm_alloc(chan, handle, classe, 0) */
static int ctx_obj_gr(struct ctx *c, struct dev *d, u32 cls, const char *name)
{
	struct rmobj *o = &c->obj[c->nobj];
	if (rm_alloc(o, d->rm.client.handle, c->chan.handle, (0xb000u | c->chid) << 16 | (cls & 0xffff), cls, 0, 0,
		     name) < 0)
		return -1;
	c->obj_cls[c->nobj++] = cls;
	return 0;
}

/* un contexte : fence_phys / fence_cpu : la page de la barrière (adresse de bus) et la barrière vue d'ici -> son
 * numéro, < 0 : E_* */
static long ctx_new(int di, int owner, u32 eng, int priv, u64 fence_phys, volatile struct nvg_fence *fence_cpu,
		    u32 fence_off, long fence_buf)
{
	struct dev *d = &devs[di];
	int ci = -1;
	for (int i = 0; i < CTX_MAX && ci < 0; i++)
		if (!ctxs[i] || !ctxs[i]->used)
			ci = i;
	if (ci < 0 || d->nctx >= CTX_PER_DEV)
		return E_NOMEM;
	if (!ctxs[ci] && !(ctxs[ci] = calloc(1, sizeof(struct ctx))))
		return E_NOMEM;
	struct ctx *c = ctxs[ci];
	const u16 gen = (u16)(c->gen + 1 ? c->gen + 1 : 1);
	memset(c, 0, sizeof *c);
	c->gen = gen;
	c->owner = owner;
	c->dev = di;
	c->priv = priv;
	c->engines = eng;
	c->fence_buf = fence_buf;
	c->fence = fence_cpu;
	c->killed = 1; /* (rien chez RM encore) */
	const int gr = eng != NVG_ENGINE_COPY;
	const struct engine *g = &engines[gr ? S.gr_eng : S.ce_eng];
	c->kind = gr ? CTX_GR : CTX_CE;
	c->runlist = g->runlist;
	c->pbdma = g->pbdma;
	c->eng_type = gr ? NV2080_ENGINE_TYPE_GR0 : g->rm_type; /* (r535_fifo_xlat_rm_engine_type : COPYn -> COPYn) */
	const int chid = chid_get();
	if (chid < 0)
		return E_NOMEM;
	c->chid = (u32)chid;
	c->used = 1;
	d->nctx++;
	long err = E_NOMEM;
	if (dma_get(&c->ring, RING_SIZE, "GPFIFO") < 0 || dma_get(&c->mthd, S.mthdbuf_size, "méthodes") < 0)
		goto fail;
	c->ring_va = ra_alloc(&d->sva, RING_SIZE, 0x1000);
	c->fence_page_va = ra_alloc(&d->sva, 0x1000, 0x1000);
	if (c->ring_va == ~0ull || c->fence_page_va == ~0ull) {
		c->ring_va = c->ring_va == ~0ull ? 0 : c->ring_va;
		c->fence_page_va = c->fence_page_va == ~0ull ? 0 : c->fence_page_va;
		goto fail;
	}
	c->fence_va = c->fence_page_va + (fence_off & 0xfff);
	if (pgt_map(&d->pgt, c->ring_va, c->ring.addr, RING_SIZE, PGT_SYS | PGT_RO, 0) < 0 ||
	    pgt_map(&d->pgt, c->fence_page_va, fence_phys, 0x1000, PGT_SYS, 0) < 0 || pgt_flush(&d->pgt) < 0)
		goto fail;
	c->inst = vram_get(CHAN_INST_SIZE, 0x1000, 0);
	if (c->inst == ~0ull)
		goto fail;
	/* nvkm_chan_new_ : l'instance à zéro puis join ; l'USERD du canal à zéro (gf100_chan_userd_clear) */
	vram_fill(c->inst, CHAN_INST_SIZE, 0);
	pgt_join(&d->pgt, c->inst);
	c->userd = S.userd_base + (u64)c->chid * CHAN_USERD_SIZE;
	vram_fill(c->userd, CHAN_USERD_SIZE, 0);
	c->fence->value = 0;
	c->fence->lost = 0;
	err = E_IO;
	if (gr_chan_alloc(&c->chan, &d->rm, &d->vas, NVKM_RM_CHAN(c->chid), c->chid, priv, c->eng_type, c->inst,
			  c->userd, &c->mthd, c->ring_va + RING_GPFIFO, RING_ENTRIES * 8,
			  gr ? "canal GR (TURING_CHANNEL_GPFIFO_A)" : "canal de copie (TURING_CHANNEL_GPFIFO_A)") < 0)
		goto fail;
	c->killed = 0;
	{
		NVA06F_CTRL_BIND_PARAMS b = {c->eng_type};
		NVA06F_CTRL_GPFIFO_SCHEDULE_PARAMS s = {1, 0};
		if (rm_ctrl(c->chan.hclient, c->chan.handle, NVA06F_CTRL_CMD_BIND, &b, sizeof b, "NVA06F BIND") < 0 ||
		    rm_ctrl(c->chan.hclient, c->chan.handle, NVA06F_CTRL_CMD_GPFIFO_SCHEDULE, &s, sizeof s,
			    "NVA06F GPFIFO_SCHEDULE") < 0)
			goto fail;
		/* tu102_chan_doorbell_handle, et celui de RM s'il le donne (étape 3 : les mêmes) */
		c->token = (c->runlist << 16) | c->chid;
		NVC36F_CTRL_CMD_GPFIFO_GET_WORK_SUBMIT_TOKEN_PARAMS t = {~0u};
		if (rm_ctrl(c->chan.hclient, c->chan.handle, NVC36F_CTRL_CMD_GPFIFO_GET_WORK_SUBMIT_TOKEN, &t, sizeof t,
			    "NVC36F GET_WORK_SUBMIT_TOKEN") == 0 && t.workSubmitToken != ~0u) {
			if (t.workSubmitToken != c->token)
				slog("   canal %u : jeton de RM %08x, celui de nouveau %08x : celui de RM sert\n", c->chid,
				     t.workSubmitToken, c->token);
			c->token = t.workSubmitToken;
		}
	}
	/* les objets, dans l'ordre de nouveau_ws_context_create */
	if (!gr) {
		if (ctx_obj_ce(c, d, g->rm_type - RM_ENGINE_TYPE_COPY0) < 0)
			goto fail;
	} else {
		if ((eng & NVG_ENGINE_COPY) && ctx_obj_ce(c, d, S.grce_inst) < 0)
			goto fail;
		if (eng & (NVG_ENGINE_2D | NVG_ENGINE_3D | NVG_ENGINE_M2MF | NVG_ENGINE_COMPUTE)) {
			if (!gr_ready) {
				slog("   pas de contexte doré : pas d'objet graphique\n");
				goto fail;
			}
			if (gr_promote(0, &d->pgt, &d->sva, &d->rm, &c->chan, &c->gr) < 0)
				goto fail;
		}
		if ((eng & NVG_ENGINE_2D) && ctx_obj_gr(c, d, FERMI_TWOD_A, "2D (FERMI_TWOD_A)") < 0)
			goto fail;
		if ((eng & NVG_ENGINE_3D) && ctx_obj_gr(c, d, TURING_A, "3D (TURING_A)") < 0)
			goto fail;
		if ((eng & NVG_ENGINE_M2MF) &&
		    ctx_obj_gr(c, d, KEPLER_INLINE_TO_MEMORY_B, "M2MF (KEPLER_INLINE_TO_MEMORY_B)") < 0)
			goto fail;
		if ((eng & NVG_ENGINE_COMPUTE) && ctx_obj_gr(c, d, TURING_COMPUTE_A, "calcul (TURING_COMPUTE_A)") < 0)
			goto fail;
	}
	gsp_poll_events();
	c->gp_put = c->gp_done = 0;
	c->t_progress = sys_time_ms();
	slog("contexte %s (canal %u, liste %u, %s) pour le client %d\n", engines_name(eng), c->chid, c->runlist,
	     gr ? "GR" : "copie", owner);
	return ci;
fail:
	slog("   contexte %s : refusé (voir plus haut)\n", engines_name(eng));
	gsp_poll_events();
	ctx_free(ci);
	return err;
}

static u32 ctx_gp_free(const struct ctx *c)
{
	return RING_ENTRIES - 1 - ((c->gp_put - c->gp_done) & (RING_ENTRIES - 1));
}

/* la barrière relue : les lots finis libèrent leurs entrées ; un lot sans fin perd le contexte */
static void ctx_update(struct ctx *c, long now)
{
	if (!c->used)
		return;
	const u64 v = c->fence->value;
	if (v > c->completed && v <= c->submitted) {
		c->completed = v;
		c->t_progress = now;
	}
	while (c->rec_tail != c->rec_head && c->rec[c->rec_tail % RING_ENTRIES].value <= c->completed) {
		c->gp_done = c->rec[c->rec_tail % RING_ENTRIES].gp_end;
		c->rec_tail++;
	}
	if (!c->lost && c->submitted > c->completed && S.hang_ms > 0 && now - c->t_progress > S.hang_ms) {
		ctx_lose(c, NVG_LOST_TIMEOUT << 16 | (u32)((now - c->t_progress) / 1000));
		chan_dump_ctx(c);
		ctx_kill(c); /* (nouveau_channel_kill) */
	}
}

static void ctx_gp_entry(struct ctx *c, u64 va, u32 bytes, int no_prefetch)
{
	volatile u32 *gp = (volatile u32 *)(c->ring.data + RING_GPFIFO + c->gp_put * 8);
	gp[0] = (u32)va;
	gp[1] = (u32)(va >> 32) | (bytes >> 2) << 10 | (no_prefetch ? 1u << 31 : 0);
	c->gp_put = (c->gp_put + 1) & (RING_ENTRIES - 1);
}

/* nvif_chanc36f_gpfifo_kick : GP_PUT dans l'USERD (relu : l'écriture PRAMIN arrivée), la sonnette */
static void ctx_kick(struct ctx *c)
{
	__sync_synchronize();
	vram_wr32(c->userd + USERD_GP_PUT, c->gp_put);
	(void)vram_rd32(c->userd + USERD_GP_PUT);
	__sync_synchronize();
	wr(TU102_USERMODE + USERMODE_DOORBELL, c->token);
}

/* les entrées e[0..n) (vérifiées), puis sans more la barrière et la sonnette -> 0 (*value : la valeur de la
 * barrière), E_AGAIN, E_IO */
static long ctx_submit(struct ctx *c, const struct nvg_exec *e, u32 n, int more, u64 *value)
{
	*value = 0;
	if (c->lost || c->killed)
		return E_IO;
	ctx_update(c, sys_time_ms());
	if (ctx_gp_free(c) < n + (more ? 0 : 1))
		return E_AGAIN;
	if (c->submitted == c->completed)
		c->t_progress = sys_time_ms(); /* (le délai court depuis le premier lot en cours) */
	for (u32 i = 0; i < n; i++)
		ctx_gp_entry(c, e[i].va, e[i].bytes, e[i].flags & NVG_PUSH_NO_PREFETCH);
	c->execs += n;
	S.execs += n;
	if (more) {
		c->more = 1;
		return 0;
	}
	c->more = 0;
	/* gv100_fence_emit32, en 64 bits */
	const u64 v = c->submitted + 1;
	const u32 slot = c->gp_put;
	u32 *p = (u32 *)(c->ring.data + RING_FENCE + slot * 64);
	p[0] = (1u << 29) | (4u << 16) | (CHAN_PUSH_HOST << 13) | (NVC46F_SEM_ADDR_LO >> 2);
	p[1] = (u32)c->fence_va;
	p[2] = (u32)(c->fence_va >> 32);
	p[3] = (u32)v;
	p[4] = (u32)(v >> 32);
	p[5] = (1u << 29) | (1u << 16) | (CHAN_PUSH_HOST << 13) | (NVC46F_SEM_EXECUTE >> 2);
	p[6] = NVC46F_SEM_EXECUTE_RELEASE | NVC46F_SEM_EXECUTE_RELEASE_WFI_EN | NVC46F_SEM_EXECUTE_PAYLOAD_SIZE_64BIT;
	p[7] = (1u << 29) | (4u << 16) | (CHAN_PUSH_HOST << 13) | (NVC46F_MEM_OP_A >> 2);
	p[8] = 0;
	p[9] = 0;
	p[10] = 0; /* SYS_MEMBAR */
	p[11] = NVC46F_MEM_OP_D_OPERATION_MEMBAR;
	ctx_gp_entry(c, c->ring_va + RING_FENCE + slot * 64, FENCE_WORDS * 4, 0);
	c->submitted = v;
	c->rec[c->rec_head % RING_ENTRIES].value = v;
	c->rec[c->rec_head % RING_ENTRIES].gp_end = c->gp_put;
	c->rec_head++;
	ctx_kick(c);
	*value = v;
	return 0;
}

/* l'état d'un canal au journal (comme chan_dump de chan.h) */
static void chan_dump_ctx(const struct ctx *c)
{
	const u64 u = c->userd;
	slog("   canal %u : USERD GP_GET %u, GP_PUT %u ; CCSR %08x %08x ; barrière %lu / %lu\n", c->chid,
	     vram_rd32(u + USERD_GP_GET), vram_rd32(u + USERD_GP_PUT), rd(0x800000 + c->chid * 8),
	     rd(0x800004 + c->chid * 8), (unsigned long)c->completed, (unsigned long)c->submitted);
	if (c->pbdma < 32) {
		const u32 b = 0x040000 + c->pbdma * 0x2000;
		slog("   canal %u : PBDMA %u : +040 %08x %08x %08x %08x, canal (+120) %08x, intr (+148) %08x\n", c->chid,
		     c->pbdma, rd(b + 0x40), rd(b + 0x44), rd(b + 0x48), rd(b + 0x4c), rd(b + 0x120), rd(b + 0x148));
	}
	show_mmu_fault_regs("canal");
}

/* ---- les événements de GSP-RM (appelés au milieu d'un RPC : noter seulement) */
static void svc_rc(const rpc_rc_triggered_v17_02 *m)
{
	for (int i = 0; i < CTX_MAX; i++)
		if (ctxs[i] && ctxs[i]->used && !ctxs[i]->killed && ctxs[i]->chid == m->chid)
			ctx_lose(ctxs[i], NVG_LOST_RC << 16 | (m->exceptType & 0xffff));
}

static void svc_mmu(void)
{
	/* tu102_fault_info_fault : l'instance du canal en faute (0xb83088 / 8c), si les registres la donnent */
	const u32 i0 = rd(0xb83088), ihi = rd(0xb8308c);
	const u64 inst = (u64)ihi << 32 | (i0 & ~0xfffu);
	for (int i = 0; inst && i < CTX_MAX; i++)
		if (ctxs[i] && ctxs[i]->used && !ctxs[i]->killed && ctxs[i]->inst == inst)
			ctx_lose(ctxs[i], NVG_LOST_MMU << 16 | ((rd(0xb83090) >> 0) & 0x1f));
}

/* ---- le canal de copie du service : la VRAM remise à zéro (TURING_DMA_COPY_A en adresses physiques, la
 * constante de REMAP comme nvk_upload_queue_fill) */
static int svc_zero(u64 addr, u64 size)
{
	if (S.svc_ctx < 0 || !ctxs[S.svc_ctx] || !ctxs[S.svc_ctx]->used)
		return -1;
	struct ctx *c = ctxs[S.svc_ctx];
	u32 *pb = (u32 *)S.svc_push.data;
	const u32 max = SVC_PUSH_SIZE / 4;
	u32 k = 0;
	pb[k++] = (1u << 29) | (1u << 16) | (CHAN_PUSH_CE << 13) | (NVC46F_SET_OBJECT >> 2);
	pb[k++] = TURING_DMA_COPY_A;
	pb[k++] = (1u << 29) | (1u << 16) | (CHAN_PUSH_CE << 13) | (NVC5B5_SET_DST_PHYS_MODE >> 2);
	pb[k++] = 0; /* LOCAL_FB */
	while (size) {
		if (k + 13 > max)
			return -1;
		const u64 maxd = 1u << 17;
		u64 w, h;
		if (size > maxd) {
			w = maxd;
			h = size / w < maxd ? size / w : maxd;
		} else {
			w = size;
			h = 1;
		}
		pb[k++] = (1u << 29) | (6u << 16) | (CHAN_PUSH_CE << 13) | (NVC5B5_OFFSET_OUT_UPPER >> 2);
		pb[k++] = (u32)(addr >> 32);
		pb[k++] = (u32)addr;
		pb[k++] = (u32)w; /* PITCH_IN */
		pb[k++] = (u32)w; /* PITCH_OUT */
		pb[k++] = (u32)(w / 4); /* LINE_LENGTH_IN : des composantes de 4 octets */
		pb[k++] = (u32)h;
		pb[k++] = (1u << 29) | (1u << 16) | (CHAN_PUSH_CE << 13) | (NVC5B5_SET_REMAP_CONST_A >> 2);
		pb[k++] = 0;
		pb[k++] = (1u << 29) | (1u << 16) | (CHAN_PUSH_CE << 13) | (NVC5B5_SET_REMAP_COMPONENTS >> 2);
		pb[k++] = REMAP_COMPONENTS_CONST_A_FOUR;
		pb[k++] = (1u << 29) | (1u << 16) | (CHAN_PUSH_CE << 13) | (NVC5B5_LAUNCH_DMA >> 2);
		pb[k++] = NVC5B5_LAUNCH_DMA_NON_PIPELINED | NVC5B5_LAUNCH_DMA_FLUSH_ENABLE | NVC5B5_LAUNCH_DMA_SRC_PITCH |
			  NVC5B5_LAUNCH_DMA_DST_PITCH | (h > 1 ? NVC5B5_LAUNCH_DMA_MULTI_LINE : 0) |
			  NVC5B5_LAUNCH_DMA_REMAP_ENABLE | NVC5B5_LAUNCH_DMA_DST_TYPE_PHYSICAL;
		addr += w * h;
		size -= w * h;
	}
	const struct nvg_exec e = {S.svc_push_va, k * 4, 0};
	u64 v;
	if (ctx_submit(c, &e, 1, 0, &v) < 0)
		return -1;
	long t0 = sys_time_ms();
	for (;;) {
		ctx_update(c, sys_time_ms());
		if (c->completed >= v)
			return 0;
		gsp_poll_events();
		if (c->lost || sys_time_ms() - t0 > 5000) {
			slog("   remise à zéro par le moteur de copie : pas finie (%ld ms) ; PRAMIN désormais\n",
			     sys_time_ms() - t0);
			chan_dump_ctx(c);
			vram_zero_hook = 0;
			return -1;
		}
		sys_sleep(1);
	}
}

/* ---- les attentes */
static int defer_add(int kind, long req, int pid, int ci, u64 value, long ms)
{
	for (int i = 0; i < DEFER_MAX; i++)
		if (!defers[i].used) {
			defers[i] = (struct defer){1, kind, req, pid, ci, ctxs[ci]->gen, value, sys_time_ms() + ms};
			return 0;
		}
	return -1;
}

static void reply(long req, long res, u64 a, u64 b, u64 c)
{
	static u64 m[64];
	memset(m, 0, 48);
	m[0] = (u64)res;
	m[1] = a;
	m[2] = b;
	m[3] = c;
	korin_sys2(SYS_SVC_REPLY, req, m);
}

static void defers_run(long now)
{
	for (int i = 0; i < DEFER_MAX; i++) {
		struct defer *d = &defers[i];
		if (!d->used)
			continue;
		struct ctx *c = ctxs[d->ctx];
		const int gone = !c || !c->used || c->gen != d->gen;
		if (d->kind == 1) {
			if (gone)
				reply(d->req, E_IO, 0, 0, 0);
			else if (c->completed >= d->value)
				reply(d->req, 0, 0, 0, 0);
			else if (c->lost)
				reply(d->req, E_IO, 0, c->lost, 0);
			else if (now > d->deadline)
				reply(d->req, E_TIMEDOUT, 0, 0, 0);
			else
				continue;
		} else {
			if (!gone && !c->lost && c->completed < c->submitted && now <= d->deadline)
				continue;
			if (!gone)
				ctx_free(d->ctx);
			reply(d->req, 0, 0, 0, 0);
		}
		d->used = 0;
	}
}

/* ---- un client fini (ou l'arrêt) : ses canaux libérés chez RM, puis tout ce qu'il a */
static void client_drop(struct client *cl)
{
	int nc = 0, nd = 0, nm = 0;
	for (int i = 0; i < DEFER_MAX; i++)
		if (defers[i].used && defers[i].pid == cl->pid) {
			reply(defers[i].req, E_IO, 0, 0, 0);
			defers[i].used = 0;
		}
	for (int i = 0; i < CTX_MAX; i++)
		if (ctxs[i] && ctxs[i]->used && ctxs[i]->owner == cl->pid) {
			ctx_free(i);
			nc++;
		}
	for (int i = 0; i < MEM_MAX; i++)
		nm += mems[i].used && mems[i].owner == cl->pid;
	for (int i = 0; i < DEV_MAX; i++)
		if (devs[i].used && devs[i].owner == cl->pid) {
			dev_free(i);
			nd++;
		}
	for (int k = 0; k < cl->nch; k++)
		korin_sys1(SYS_BUF_FREE, cl->ch[k].buf);
	slog("client %d fini : %d contexte(s), %d appareil(s), %d mémoire(s) de VRAM, %d morceau(x) rendus\n", cl->pid, nc,
	     nd, nm, cl->nch);
	memset(cl, 0, sizeof *cl);
}

/* ---- le journal du service (/home/public/nvgpu-service.log), récrit de temps en temps */
static void svc_log_save(int force)
{
	if (!tee)
		return;
	const long now = sys_time_ms();
	if (!force && (tee_len == S.tee_saved || now - S.t_saved < 5000))
		return;
	/* plein : le démarrage gardé, puis le dernier quart */
	if (tee_len > tee_max - 4096) {
		const u32 keep = tee_max / 4, from = tee_len - keep;
		const char mark[] = "... (journal coupé) ...\n";
		if (S.tee_boot + sizeof mark + keep < tee_max) {
			memmove(tee + S.tee_boot + sizeof mark - 1, tee + from, keep);
			memcpy(tee + S.tee_boot, mark, sizeof mark - 1);
			tee_len = S.tee_boot + (u32)sizeof mark - 1 + keep;
		}
	}
	save_file(NVG_LOG_FILE, tee, tee_len);
	S.tee_saved = tee_len;
	S.t_saved = now;
}

/* ---- le tour du second fil */
static int svc_busy(void)
{
	for (int i = 0; i < DEFER_MAX; i++)
		if (defers[i].used)
			return 1;
	for (int i = 0; i < CTX_MAX; i++)
		if (ctxs[i] && ctxs[i]->used && ctxs[i]->submitted > ctxs[i]->completed && !ctxs[i]->lost)
			return 1;
	return 0;
}

static void svc_step(void)
{
	if (S.dead)
		return;
	gsp_poll_events();
	const long now = sys_time_ms();
	for (int i = 0; i < CTX_MAX; i++)
		if (ctxs[i] && ctxs[i]->used)
			ctx_update(ctxs[i], now);
	quar_run();
	defers_run(now);
	svc_log_save(0);
}

static void engine_thread(long arg)
{
	(void)arg;
	for (;;) {
		mtx_lock(&S.lock);
		svc_step();
		const int busy = svc_busy(), stop = S.stop;
		mtx_unlock(&S.lock);
		if (stop)
			break;
		sys_sleep(busy ? 1 : 10);
	}
	S.thread_done = 1;
	korin_sys1(SYS_THREAD_EXIT, 0);
}

/* ---- l'état, en texte (nvgpu status) ; le détail au journal */
static void svc_status(char *t, u32 max)
{
	int ncl = 0, nd = 0, ngr = 0, nce = 0, nlost = 0;
	for (int i = 0; i < CLIENT_MAX; i++)
		ncl += clients[i].pid != 0;
	for (int i = 0; i < DEV_MAX; i++)
		nd += devs[i].used && devs[i].owner;
	for (int i = 0; i < CTX_MAX; i++)
		if (ctxs[i] && ctxs[i]->used && ctxs[i]->owner) {
			ngr += ctxs[i]->kind == CTX_GR;
			nce += ctxs[i]->kind == CTX_CE;
			nlost += ctxs[i]->lost != 0;
			slog("   canal %u : client %d, %s, %lu lots, barrière %lu / %lu%s\n", ctxs[i]->chid, ctxs[i]->owner,
			     engines_name(ctxs[i]->engines), (unsigned long)ctxs[i]->execs, (unsigned long)ctxs[i]->completed,
			     (unsigned long)ctxs[i]->submitted, ctxs[i]->lost ? ", PERDU" : "");
		}
	snprintf(t, max,
		 "nvgpu : %s, depuis %ld s ; %d client(s), %d appareil(s), contextes : %d GR, %d copie, %d perdu(s) ; "
		 "VRAM %lu / %lu Mo ; %lu lots ; zéro : %lu Mo par la copie, %lu Mo par PRAMIN ; GSP-RM : %u RC, %u "
		 "fautes MMU, %u Xid\n", S.dead ? "GPU PERDU" : "prêt", (sys_time_ms() - S.t_start) / 1000, ncl, nd, ngr,
		 nce, nlost, (unsigned long)(vram.used >> 20), (unsigned long)(vram.total >> 20), (unsigned long)S.execs,
		 (unsigned long)(vram_zeroed_ce >> 20), (unsigned long)(vram_zeroed_pramin >> 20), ev_rc, ev_mmu, ev_xid);
}

/* ---- les requêtes */
static long svc_handle(long req, u64 *m)
{
	const int pid = (int)MSG32(m, 44);
	const u64 op = m[0], a = m[1], b = m[2], c = m[3], dd = m[4];
	u8 *data = (u8 *)m + NVG_MSG_DATA;
	if (S.dead && op != NVG_OP_STATUS && op != NVG_OP_STOP && op != NVG_OP_INFO)
		return E_IO;
	struct client *cl = client_of(pid, 1);
	if (!cl)
		return E_NOMEM;
	MSG32(m, 40) = 0;
	switch (op) {
	case NVG_OP_INFO: {
		struct nvg_info *in = (struct nvg_info *)data;
		memset(in, 0, sizeof *in);
		in->version = NVG_VERSION;
		in->state = S.dead ? 0 : 1;
		in->pid = (u32)korin_sys0(SYS_GETPID);
		in->pci_addr = P.addr;
		in->vendor = P.vendor;
		in->device = P.device;
		in->revision = P.rev;
		in->boot0 = rd(NV_PMC_BOOT_0);
		in->chipset = (in->boot0 >> 20) & 0x1ff;
		in->sm = 75;
		in->gpc_count = SI.gpcs;
		in->tpc_count = SI.tpcs;
		in->mp_per_tpc = 2;
		in->max_warps_per_mp = SI.max_warps;
		in->cls_copy = TURING_DMA_COPY_A;
		in->cls_2d = FERMI_TWOD_A;
		in->cls_3d = TURING_A;
		in->cls_m2mf = KEPLER_INLINE_TO_MEMORY_B;
		in->cls_compute = TURING_COMPUTE_A;
		in->cls_gpfifo = TURING_CHANNEL_GPFIFO_A;
		in->bind_align = 0x1000;
		in->l2_kb = SI.l2_kb;
		in->fb_bus_width = SI.bus_width;
		in->vram_size = vram.total;
		in->vram_total = SI.fb_length;
		in->bar_size = 0;
		in->va_start = NVG_VA_START;
		in->va_end = NVG_VA_END;
		memcpy(in->name, SI.name, sizeof in->name);
		MSG32(m, 40) = sizeof *in;
		return 0;
	}
	case NVG_OP_VRAM_USED:
		m[1] = vram.used;
		m[2] = vram.total;
		m[3] = vram_used_by(pid);
		return 0;
	case NVG_OP_TIMESTAMP:
		m[1] = gpu_ns();
		return 0;
	case NVG_OP_STATUS:
		svc_status((char *)data, NVG_DATA_MAX);
		MSG32(m, 40) = (u32)strlen((char *)data);
		return 0;
	case NVG_OP_STOP:
		if (!caller_admin(pid, req))
			return E_PERM;
		slog("arrêt demandé par le process %d\n", pid);
		S.stop = 1;
		return 0;
	case NVG_OP_DEV_CREATE: {
		int n = 0;
		for (int i = 0; i < DEV_MAX; i++)
			n += devs[i].used && devs[i].owner == pid;
		if (n >= DEV_PER_CLIENT)
			return E_NOMEM;
		const int di = dev_new(pid);
		if (di < 0)
			return E_NOMEM;
		m[1] = handle_of(di, devs[di].gen);
		slog("appareil %#lx pour le client %d (client RM %08x)\n", (unsigned long)m[1], pid,
		     devs[di].rm.client.handle);
		return 0;
	}
	case NVG_OP_DEV_DESTROY: {
		int di;
		struct dev *d = dev_get(a, pid, &di);
		if (!d)
			return E_INVAL;
		if (d->nctx)
			return E_BUSY;
		dev_free(di);
		return 0;
	}
	case NVG_OP_CHUNK: {
		u64 bi[4];
		if (cl->nch == CHUNK_MAX || chunk_of(cl, (long)a))
			return cl->nch == CHUNK_MAX ? E_NOMEM : E_EXIST;
		if (korin_sys2(SYS_BUF_INFO, a, bi) < 0 || (int)bi[2] != pid || !bi[0] || (bi[0] & 0xfff))
			return E_PERM;
		const long va = korin_sys1(SYS_BUF_MAP, a);
		if (va < 0)
			return va;
		struct chunk *k = &cl->ch[cl->nch++];
		k->buf = (long)a;
		k->phys = bi[0];
		k->bytes = bi[1];
		k->va = (u8 *)va;
		m[2] = k->bytes;
		return 0;
	}
	case NVG_OP_CHUNK_FREE: {
		struct chunk *k = chunk_of(cl, (long)a);
		if (!k)
			return E_INVAL;
		for (int i = 0; i < CTX_MAX; i++)
			if (ctxs[i] && ctxs[i]->used && ctxs[i]->owner == pid &&
			    (ctxs[i]->fence_buf == k->buf || (ctxs[i]->submitted > ctxs[i]->completed && !ctxs[i]->lost)))
				return E_BUSY;
		for (int i = 0; i < DEV_MAX; i++)
			if (devs[i].used && devs[i].owner == pid && pgt_unmap_phys(&devs[i].pgt, k->phys, k->bytes, 1))
				pgt_flush(&devs[i].pgt);
		korin_sys1(SYS_BUF_FREE, k->buf);
		*k = cl->ch[--cl->nch];
		return 0;
	}
	case NVG_OP_VRAM_ALLOC: {
		int di;
		if (!dev_get(a, pid, &di))
			return E_INVAL;
		u64 align = c ? c : 0x1000;
		if (!b || b > vram.total || (align & (align - 1)) || align > (1ull << 30))
			return E_INVAL;
		int mi = -1;
		for (int i = 0; i < MEM_MAX && mi < 0; i++)
			if (!mems[i].used)
				mi = i;
		if (mi < 0)
			return E_NOMEM;
		const u64 size = GALIGN(b, 0x1000), addr = vram_get(size, align, 1);
		if (addr == ~0ull)
			return E_NOMEM;
		struct mem *x = &mems[mi];
		const u16 gen = (u16)(x->gen + 1 ? x->gen + 1 : 1);
		*x = (struct mem){1, gen, pid, di, addr, size};
		m[1] = handle_of(mi, gen);
		m[2] = size;
		return 0;
	}
	case NVG_OP_VRAM_FREE: {
		int di;
		struct dev *d = dev_get(a, pid, &di);
		struct mem *x = d ? mem_get(b, pid, di) : 0;
		if (!x)
			return E_INVAL;
		if (pgt_unmap_phys(&d->pgt, x->addr, x->size, 0))
			pgt_flush(&d->pgt);
		vram_release(di, x->addr, x->size);
		x->used = 0;
		return 0;
	}
	case NVG_OP_BIND: {
		int di;
		struct dev *d = dev_get(a, pid, &di);
		if (!d || b == 0 || b > NVG_BIND_MAX)
			return E_INVAL;
		struct nvg_bind e[NVG_BIND_MAX];
		memcpy(e, data, b * sizeof e[0]);
		u64 pa[NVG_BIND_MAX];
		u32 fl[NVG_BIND_MAX];
		for (u64 i = 0; i < b; i++) {
			const u64 va = e[i].va, n = e[i].bytes;
			if (!n || (va | n | e[i].offset) & 0xfff || va < NVG_VA_START || va > NVG_VA_END ||
			    n > NVG_VA_END - va || (e[i].flags & ~NVG_BIND_RO) || e[i].pte_kind > 0xff)
				return E_INVAL;
			fl[i] = e[i].flags & NVG_BIND_RO ? PGT_RO : 0;
			if (e[i].op == NVG_BIND_VRAM) {
				struct mem *x = mem_get(e[i].handle, pid, di);
				if (!x || e[i].offset > x->size || n > x->size - e[i].offset)
					return E_INVAL;
				pa[i] = x->addr + e[i].offset;
			} else if (e[i].op == NVG_BIND_GART) {
				struct chunk *k = chunk_of(cl, (long)e[i].handle);
				if (!k || e[i].offset > k->bytes || n > k->bytes - e[i].offset || e[i].pte_kind)
					return E_INVAL;
				pa[i] = k->phys + e[i].offset;
				fl[i] |= PGT_SYS;
			} else if (e[i].op != NVG_UNBIND)
				return E_INVAL;
		}
		long r = 0;
		for (u64 i = 0; i < b && !r; i++) {
			if (e[i].op == NVG_UNBIND)
				pgt_unmap(&d->pgt, e[i].va, e[i].bytes);
			else if (pgt_map(&d->pgt, e[i].va, pa[i], e[i].bytes, fl[i], e[i].pte_kind) < 0)
				r = E_NOMEM;
		}
		if (pgt_flush(&d->pgt) < 0 && !r)
			r = E_IO;
		return r;
	}
	case NVG_OP_CTX_CREATE: {
		int di;
		if (!dev_get(a, pid, &di))
			return E_INVAL;
		const u32 eng = (u32)b;
		struct chunk *k = chunk_of(cl, (long)c);
		if (!eng || (eng & ~NVG_ENGINE_ALL) || b >> 32 || !k || (dd & 15) || dd + 16 > k->bytes)
			return E_INVAL;
		const long ci = ctx_new(di, pid, eng, 0, k->phys + (dd & ~0xfffull),
				       (volatile struct nvg_fence *)(k->va + dd), (u32)dd, k->buf);
		if (ci < 0)
			return ci;
		m[1] = handle_of((int)ci, ctxs[ci]->gen);
		m[2] = eng;
		m[3] = ctxs[ci]->chid;
		return 0;
	}
	case NVG_OP_CTX_DESTROY: {
		struct ctx *x = ctx_get(a, pid);
		if (!x)
			return E_INVAL;
		const int ci = (int)(a & 0xffff);
		if (x->lost || x->completed >= x->submitted) {
			ctx_free(ci);
			return 0;
		}
		if (defer_add(2, req, pid, ci, 0, 5000) < 0)
			return E_NOMEM;
		return NVG_DEFER;
	}
	case NVG_OP_EXEC: {
		struct ctx *x = ctx_get(a, pid);
		if (!x || b == 0 || b > NVG_EXEC_MAX || (c & ~(u64)NVG_EXEC_MORE))
			return E_INVAL;
		struct nvg_exec e[NVG_EXEC_MAX];
		memcpy(e, data, b * sizeof e[0]);
		for (u64 i = 0; i < b; i++)
			if (!e[i].bytes || (e[i].bytes & 3) || (e[i].va & 3) || e[i].bytes / 4 > 0x1fffff ||
			    e[i].va < NVG_VA_START || e[i].va >= NVG_VA_END || e[i].bytes > NVG_VA_END - e[i].va ||
			    (e[i].flags & ~NVG_PUSH_NO_PREFETCH))
				return E_INVAL;
		u64 v;
		const long r = ctx_submit(x, e, (u32)b, (int)(c & NVG_EXEC_MORE), &v);
		m[1] = v;
		return r;
	}
	case NVG_OP_WAIT: {
		struct ctx *x = ctx_get(a, pid);
		if (!x)
			return E_INVAL;
		ctx_update(x, sys_time_ms());
		if (x->completed >= b)
			return 0;
		if (x->lost) {
			m[2] = x->lost;
			return E_IO;
		}
		if (b > x->submitted)
			return E_INVAL; /* (jamais atteinte) */
		long ms = (long)(c > 20000 ? 20000 : c);
		if (ms <= 0)
			return E_TIMEDOUT;
		if (defer_add(1, req, pid, (int)(a & 0xffff), b, ms) < 0)
			return E_NOMEM;
		return NVG_DEFER;
	}
	case NVG_OP_CTX_STATUS: {
		struct ctx *x = ctx_get(a, pid);
		if (!x)
			return E_INVAL;
		ctx_update(x, sys_time_ms());
		m[1] = x->completed;
		m[2] = x->submitted;
		m[3] = x->lost;
		return 0;
	}
	}
	return E_INVAL;
}

/* une requête prise (SVC_NEXT), verrou pris -> la réponse, NVG_DEFER (plus tard), ou 2 : pas de réponse (un avis) */
static long svc_dispatch(long req, u64 *m)
{
	if (m[0] >= 0xFFF0) {
		if (svc_from_kernel(m) && m[0] == SVC_OP_END) {
			struct client *cl = client_of((int)m[1], 0);
			if (cl)
				client_drop(cl);
		}
		return 2;
	}
	if (svc_from_kernel(m))
		return 2;
	return svc_handle(req, m);
}

/* ---- le démarrage et l'arrêt */

/* le moteur graphique, le moteur de copie, le GRCE de la liste graphique (rm/tu1xx.c : la copie d'un canal GR est
 * le premier moteur de copie de sa liste) -> 0, -1 */
static int svc_engines(void)
{
	S.gr_eng = S.ce_eng = -1;
	if (engines_get() < 0)
		return -1;
	for (u32 i = 0; i < nengines && S.gr_eng < 0; i++)
		if (engines[i].rm_type == RM_ENGINE_TYPE_GR0)
			S.gr_eng = (int)i;
	S.ce_eng = engines_pick_ce();
	if (S.gr_eng < 0 || S.ce_eng < 0)
		return -1;
	S.grce_inst = ~0u;
	for (u32 i = 0; i < nengines && S.grce_inst == ~0u; i++)
		if (engines[i].runlist == engines[S.gr_eng].runlist && engines[i].rm_type >= RM_ENGINE_TYPE_COPY0 &&
		    engines[i].rm_type <= RM_ENGINE_TYPE_COPY9)
			S.grce_inst = engines[i].rm_type - RM_ENGINE_TYPE_COPY0;
	slog("   GR : liste %u, PBDMA %u ; copie du GR : COPY%u ; copie seule : « %s » (liste %u)\n",
	     engines[S.gr_eng].runlist, engines[S.gr_eng].pbdma, S.grce_inst, engines[S.ce_eng].name,
	     engines[S.ce_eng].runlist);
	return S.grce_inst == ~0u ? -1 : 0;
}

/* le canal de copie du service (privilégié, sur la liste de copie) : la VRAM remise à zéro -> 0, -1 (PRAMIN servira) */
static int svc_copy_channel(void)
{
	S.svc_dev = dev_new(0);
	if (S.svc_dev < 0)
		return -1;
	struct dev *d = &devs[S.svc_dev];
	if (dma_get(&S.svc_fence, 0x1000, "barrière du service") < 0 || dma_get(&S.svc_push, SVC_PUSH_SIZE, "commandes du service") < 0)
		return -1;
	S.svc_push_va = ra_alloc(&d->sva, SVC_PUSH_SIZE, 0x1000);
	if (S.svc_push_va == ~0ull || pgt_map(&d->pgt, S.svc_push_va, S.svc_push.addr, SVC_PUSH_SIZE, PGT_SYS | PGT_RO, 0) < 0)
		return -1;
	const long ci = ctx_new(S.svc_dev, 0, NVG_ENGINE_COPY, 1, S.svc_fence.addr,
				(volatile struct nvg_fence *)S.svc_fence.data, 0, -1);
	if (ci < 0)
		return -1;
	S.svc_ctx = (int)ci;
	/* un essai : 1 Mo de VRAM remis à zéro par le moteur, relu par PRAMIN */
	const u64 t = vram_get(0x100000, 0x10000, 0);
	if (t == ~0ull)
		return -1;
	vram_fill(t, 0x1000, 0x5a5a5a5a);
	vram_wr32(t + 0xffffc, 0x5a5a5a5a);
	long t0 = sys_time_ms();
	int r = svc_zero(t, 0x100000);
	u32 v0 = vram_rd32(t), v1 = vram_rd32(t + 0xffc), v2 = vram_rd32(t + 0xffffc);
	vram_put(t, 0x100000);
	if (r < 0 || v0 || v1 || v2) {
		slog("   remise à zéro par le moteur de copie : %s (%08x %08x %08x) : PRAMIN servira\n",
		     r < 0 ? "pas faite" : "FAUSSE", v0, v1, v2);
		return -1;
	}
	slog("   remise à zéro par le moteur de copie (adresses physiques) : 1 Mo en %ld ms, relue à zéro\n",
	     sys_time_ms() - t0);
	vram_zero_hook = svc_zero;
	return 0;
}

/* tout rendre, dans l'ordre inverse ; GSP-RM reste démarré (gsp_shutdown ensuite) */
static void svc_fini(void)
{
	for (int i = 0; i < DEFER_MAX; i++)
		if (defers[i].used) {
			reply(defers[i].req, E_IO, 0, 0, 0);
			defers[i].used = 0;
		}
	for (int i = 0; i < CTX_MAX; i++)
		if (ctxs[i] && ctxs[i]->used && ctxs[i]->owner)
			ctx_lose(ctxs[i], NVG_LOST_STOP << 16);
	for (int i = 0; i < CLIENT_MAX; i++)
		if (clients[i].pid)
			client_drop(&clients[i]);
	vram_zero_hook = 0;
	for (int i = 0; i < CTX_MAX; i++)
		if (ctxs[i] && ctxs[i]->used)
			ctx_free(i);
	for (int i = 0; i < DEV_MAX; i++)
		dev_free(i);
	for (int i = 0; i < QUAR_MAX; i++)
		if (quars[i].used) {
			vram_put(quars[i].addr, quars[i].size);
			quars[i].used = 0;
		}
	gr_dtor();
	if (S.userd_base) {
		vram_put(S.userd_base, CHID_MAX * CHAN_USERD_SIZE);
		S.userd_base = 0;
	}
	if (S.flush_set) {
		wr(NV_PFB_NISO_FLUSH_SYSMEM_ADDR, S.flush_before);
		S.flush_set = 0;
	}
	gsp_poll_events();
	pramin_restore();
	u32 nchid = 0;
	for (u32 i = 0; i < CHID_MAX; i++)
		nchid += (S.chids[i / 8] >> (i % 8)) & 1;
	slog("   tout est rendu : VRAM prise %lu Ko (0 attendu), %u numéro(s) de canal pris (0 attendu)\n",
	     (unsigned long)(vram.used >> 10), nchid);
}

/* après gsp_boot : les moteurs, la VRAM, le doré, la copie du service -> 0, -1 (fail() dit l'étape) */
static int svc_boot(void)
{
	step("service : moteurs (FIFO_GET_DEVICE_INFO_TABLE), tampon des méthodes, tas de VRAM, tableau des USERD");
	if (svc_engines() < 0)
		return fail("pas de moteur graphique, de moteur de copie, ou de copie sur la liste graphique");
	{
		NV2080_CTRL_CE_GET_FAULT_METHOD_BUFFER_SIZE_PARAMS p = {0};
		if (rm_ctrl(SI.hclient, SI.hsubdevice, NV2080_CTRL_CMD_CE_GET_FAULT_METHOD_BUFFER_SIZE, &p, sizeof p,
			    "CE_GET_FAULT_METHOD_BUFFER_SIZE") < 0 || !p.size || p.size > (1u << 20))
			return fail("CE_GET_FAULT_METHOD_BUFFER_SIZE");
		S.mthdbuf_size = (u32)GALIGN(p.size, 0x1000);
	}
	if (vram_init() < 0)
		return fail("pas de tas de VRAM dans les régions de GSP-RM");
	S.userd_base = vram_get(CHID_MAX * CHAN_USERD_SIZE, 0x1000, 1);
	if (S.userd_base == ~0ull) {
		S.userd_base = 0;
		return fail("VRAM des USERD");
	}
	/* gf100_fb_sysmem_flush_page_init : la page où le GPU vide ses écritures vers la mémoire du PC */
	if (dma_get(&S.flush, 0x1000, "vidage") < 0)
		return fail("mémoire DMA");
	S.flush_before = rd(NV_PFB_NISO_FLUSH_SYSMEM_ADDR);
	S.flush_set = 1;
	wr(NV_PFB_NISO_FLUSH_SYSMEM_ADDR, (u32)(S.flush.addr >> 8));

	step("service : contexte doré du moteur graphique (r535_gr_oneinit)");
	if (gr_oneinit(rmid_get(), S.mthdbuf_size, chid_get, chid_put) < 0)
		return fail("contexte doré refusé : pas de canal graphique (voir plus haut)");

	step("service : son canal de copie (remise à zéro de la VRAM)");
	if (svc_copy_channel() < 0)
		slog("   pas de canal de copie du service : la VRAM sera remise à zéro par PRAMIN (lent)\n");
	return 0;
}

/* sudo nvgpu start (et « serve », pour hwmanager) : serve_up, serve_loop, serve_down (le banc d'essai sur PC les
 * appelle un à un) */
static int serve_up(long hang_ms)
{
	memset(&S, 0, sizeof S);
	S.svc_dev = S.svc_ctx = -1;
	S.next_rmid = 1;
	S.hang_ms = hang_ms;
	S.t_start = sys_time_ms();
	int o = open_gpu();
	if (o == 0 || o == -1)
		return -1;
	if (o < 0)
		return -2;
	slog("nvgpu : le service démarre (GSP-RM, contexte doré, canal de copie), journal dans " NVG_LOG_FILE "\n");
	if (gsp_boot() < 0 || svc_boot() < 0)
		return 1;
	S.chan = korin_sys2(SYS_SVC_REGISTER, NVG_SVC_NAME, SVF_ENDS);
	if (S.chan < 0)
		return fail("service « nvgpu » refusé (déjà inscrit ?)"), 1;
	ev_rc_hook = svc_rc;
	ev_mmu_hook = svc_mmu;
	if (!verbose)
		rpc_quiet = 1;
	if (korin_sys3(SYS_THREAD_CREATE, engine_thread, eng_stack + sizeof eng_stack, 0) < 0)
		return fail("fil du service refusé"), 1;
	slog("PRÊT : service « nvgpu » sur « %s » (%u GPC, %u TPC, VRAM %lu Mo dans le tas) ; contexte doré fait ; "
	     "zéro de la VRAM par %s ; nvgpu test pour l'essayer, sudo nvgpu stop pour l'arrêter\n", SI.name, SI.gpcs,
	     SI.tpcs, (unsigned long)(vram.total >> 20), vram_zero_hook ? "le moteur de copie" : "PRAMIN");
	S.tee_boot = tee_len;
	svc_log_save(1);
	return 0;
}

static void serve_loop(void)
{
	static u64 m[64];
	while (!S.stop) {
		const long req = korin_sys3(SYS_SVC_NEXT, S.chan, m, 1000);
		if (req <= 0)
			continue;
		mtx_lock(&S.lock);
		const long r = svc_dispatch(req, m);
		mtx_unlock(&S.lock);
		if (r == NVG_DEFER || r == 2)
			continue;
		m[0] = (u64)r;
		korin_sys2(SYS_SVC_REPLY, req, m);
	}
	for (int i = 0; i < 3000 && !S.thread_done; i++)
		sys_sleep(1);
	mtx_lock(&S.lock); /* (gardé jusqu'à la fin du process) */
}

/* rc : 0 après serve_loop, 1 si le démarrage a échoué ; -2 : GPU ouvert sans BAR0 utilisable */
static int serve_down(int rc)
{
	if (rc != -2) {
		if (gs_running) {
			step("arrêt du service : clients, contextes, appareils, contexte doré, USERD");
			svc_fini();
		}
		if (gfail[0])
			gsp_fail_dump();
		rpc_quiet = 0;
		if (!gsp_shutdown() && gs_booter_tried)
			rc = 1;
		if (rc == 0 && !gfail[0])
			slog("ARRÊTÉ proprement : %lu lots en %ld s, %lu contexte(s) perdu(s) ; GSP-RM arrêté (WPR2 levé)\n",
			     (unsigned long)S.execs, (sys_time_ms() - S.t_start) / 1000, (unsigned long)S.lost);
		else
			slog("ÉCHEC du service à l'étape %s%s\n", gfail[0] ? gfail : gstage,
			     gs_running ? " (GSP-RM avait démarré)" : "");
		wpr2_reminder();
		svc_log_save(1);
	}
	rc = rc ? 1 : 0;
	close_gpu(rc, "du service");
	return rc;
}

static int serve(long hang_ms)
{
	if (korin_sys2(SYS_SVC_OPEN, NVG_SVC_NAME, 0) >= 0) {
		slog("le service tourne déjà (nvgpu status)\n");
		return 0;
	}
	int r = serve_up(hang_ms);
	if (r == -1)
		return 1;
	if (r == 0)
		serve_loop();
	return serve_down(r);
}
