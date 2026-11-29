/* copy.h - inclus par nvgpu.c en dernier : « nvgpu copy », l'étape 3 de docs/etude/NVIDIA-T1200.md. GSP-RM démarré
 * (gsp_boot, comme « gsp »), un canal sur un moteur de copie comme nouveau en crée sous GSP-RM (rmobj.h, mmu.h,
 * chan.h), puis une copie A (mémoire du PC) -> B (VRAM) -> C (mémoire du PC) de 1 Mo par TURING_DMA_COPY_A
 * (nouveau_boa0b5.c : nve0_bo_move_copy, des lignes de 4 Ko), un sémaphore de la copie et un de l'hôte
 * (gv100_fence.c : SEM_EXECUTE RELEASE avec WFI, puis MEM_OP SYS_MEMBAR), la comparaison octet pour octet, une mesure
 * du débit (64 copies de 1 Mo dans chaque sens, entre deux sémaphores horodatés par le GPU), puis tout est libéré
 * dans l'ordre inverse et GSP-RM arrêté (gsp_shutdown). Journal : /home/public/nvgpu-copy.log.
 *
 * Comme nouveau pour ses propres canaux : l'espace d'adressage est « externe » (r535_mmu_promote_vmm :
 * IS_EXTERNALLY_OWNED puis DMA_SET_PAGE_DIRECTORY) ; VASPACE_COPY_SERVER_RESERVED_PDES ne sert à nouveau que pour
 * l'espace de son contexte graphique « doré » (r535_gr_oneinit), pas ici. La page de vidage (0x100c10) est posée
 * comme gf100_fb_sysmem_flush_page_init, puis remise à sa valeur d'avant (notre mémoire est rendue à la fin).
 *
 * Ce qui n'est pas fait comme nouveau, et pourquoi :
 *  - le contexte graphique « doré » (r535_gr_oneinit, que nouveau fait avant son premier canal, quel qu'il soit) :
 *    un canal de copie n'a pas de contexte graphique (nouveau le fait d'abord sans doute pour que son canal doré ait
 *    le numéro 0 : rsvd_chids) ; à essayer en premier si RM refuse le canal ;
 *  - le jeton de la sonnette est aussi demandé à RM (GET_WORK_SUBMIT_TOKEN) et comparé au calcul de nouveau ;
 *  - pas d'interruption « non bloquante » (NON_STALL_INTERRUPT, que nouveau met après son sémaphore) : nous
 *    lisons le sémaphore, sans interruption ;
 *  - B est relu par PRAMIN, pas par la BAR1 (sa table de pages est à RM : nouveau la remplit par la BAR2). */

#define COPY_LOG_FILE "/home/public/nvgpu-copy.log"
#define COPY_SIZE (1u << 20)
#define COPY_VA_WIN 0x0000001000000000ull /* 64 Go : la fenêtre de 512 Mo de nos adresses */
#define COPY_BW_N 64
#define COPY_VRAM_SIZE 0x200000ull	  /* ce que nous prenons en VRAM : tables, instance, USERD, B */
#define COPY_VRAM_PT 0x000000		  /* (décalages dans cette zone) */
#define COPY_VRAM_INST 0x020000
#define COPY_VRAM_USERD 0x021000
#define COPY_VRAM_B 0x100000
#define NV_PFB_NISO_FLUSH_SYSMEM_ADDR 0x100c10 /* gf100_fb_sysmem_flush_page_init */

/* les méthodes (clc46f.h, clc5b5.h de NVIDIA) */
#define NVC46F_SET_OBJECT 0x0000
#define NVC46F_MEM_OP_A 0x0028
#define NVC46F_SEM_ADDR_LO 0x005c
#define NVC46F_SEM_EXECUTE 0x006c
#define NVC46F_SEM_EXECUTE_RELEASE 0x00000001
#define NVC46F_SEM_EXECUTE_RELEASE_WFI_EN (1u << 20)
#define NVC46F_SEM_EXECUTE_RELEASE_TIMESTAMP_EN (1u << 25)
#define NVC46F_MEM_OP_D_OPERATION_MEMBAR (5u << 27)
#define NVC5B5_SET_SEMAPHORE_A 0x0240
#define NVC5B5_LAUNCH_DMA 0x0300
#define NVC5B5_OFFSET_IN_UPPER 0x0400
#define NVC5B5_LAUNCH_DMA_NON_PIPELINED 0x2
#define NVC5B5_LAUNCH_DMA_FLUSH_ENABLE (1u << 2)
#define NVC5B5_LAUNCH_DMA_SEMAPHORE_ONE_WORD (1u << 3)
#define NVC5B5_LAUNCH_DMA_SRC_PITCH (1u << 7)
#define NVC5B5_LAUNCH_DMA_DST_PITCH (1u << 8)
#define NVC5B5_LAUNCH_DMA_MULTI_LINE (1u << 9)

/* les sémaphores, dans une page de la mémoire du PC */
#define SEM_CE 0x00	  /* celui de la copie B -> C */
#define SEM_HOST 0x10	  /* celui de l'hôte, après (16 octets : valeur, 0, heure du GPU) */
#define SEM_BW0 0x20	  /* le débit : avant, entre, après */
#define SEM_BW1 0x30
#define SEM_BW2 0x40
#define PAY_CE 0xc0de0001u
#define PAY_HOST 0xc0de0002u
#define PAY_BW0 0xc0de0003u
#define PAY_BW1 0xc0de0004u
#define PAY_BW2 0xc0de0005u

static struct {
	int pt_sys;
	u32 chid, flush_before;
	int flush_set;
	struct rmdev dev;
	struct rmobj vas;
	int pd_set;
	struct vmm vmm;
	struct chan ch;
	struct gbuf a, b, c, sem, flush;
	u64 vram;
	int mem_ok;
} K;

/* nve0_bo_move_copy : OFFSET_IN/OUT, PITCH_IN/OUT 4 Ko, LINE_LENGTH_IN 4 Ko, LINE_COUNT, puis LAUNCH_DMA
 * (NON_PIPELINED, FLUSH_ENABLE, PITCH, MULTI_LINE, VIRTUAL) ; avec sem, le sémaphore d'un mot de la copie */
static int pb_copy(struct chan *c, u64 src, u64 dst, u32 size, u64 sem, u32 payload)
{
	const u32 d[8] = {(u32)(src >> 32), (u32)src, (u32)(dst >> 32), (u32)dst, 0x1000, 0x1000, 0x1000, size >> 12};
	u32 launch = NVC5B5_LAUNCH_DMA_NON_PIPELINED | NVC5B5_LAUNCH_DMA_FLUSH_ENABLE | NVC5B5_LAUNCH_DMA_SRC_PITCH |
		     NVC5B5_LAUNCH_DMA_DST_PITCH | NVC5B5_LAUNCH_DMA_MULTI_LINE;
	if (pb_mthd(c, CHAN_PUSH_CE, NVC5B5_OFFSET_IN_UPPER, 8, d) < 0)
		return -1;
	if (sem) {
		const u32 s[3] = {(u32)(sem >> 32), (u32)sem, payload};
		if (pb_mthd(c, CHAN_PUSH_CE, NVC5B5_SET_SEMAPHORE_A, 3, s) < 0)
			return -1;
		launch |= NVC5B5_LAUNCH_DMA_SEMAPHORE_ONE_WORD;
	}
	return pb_1(c, CHAN_PUSH_CE, NVC5B5_LAUNCH_DMA, launch);
}

/* gv100_fence_emit32 : le sémaphore de l'hôte (RELEASE, WFI, 32 bits ; ici avec l'heure du GPU), puis MEM_OP
 * SYS_MEMBAR */
static int pb_host_sem(struct chan *c, u64 sem, u32 payload)
{
	const u32 s[3] = {(u32)sem, (u32)(sem >> 32), payload};
	const u32 m[4] = {0, 0, 0 /* SYS_MEMBAR */, NVC46F_MEM_OP_D_OPERATION_MEMBAR};
	if (pb_mthd(c, CHAN_PUSH_HOST, NVC46F_SEM_ADDR_LO, 3, s) < 0 ||
	    pb_1(c, CHAN_PUSH_HOST, NVC46F_SEM_EXECUTE,
		 NVC46F_SEM_EXECUTE_RELEASE | NVC46F_SEM_EXECUTE_RELEASE_WFI_EN | NVC46F_SEM_EXECUTE_RELEASE_TIMESTAMP_EN) < 0)
		return -1;
	return pb_mthd(c, CHAN_PUSH_HOST, NVC46F_MEM_OP_A, 4, m);
}

static u32 sem_rd(u32 off)
{
	return *(volatile u32 *)(K.sem.cpu + off);
}

static u64 sem_ts(u32 off)
{
	return sem_rd(off + 8) | (u64)sem_rd(off + 12) << 32;
}

/* l'heure du GPU (nv04_timer_read : 0x009410 haut, 0x009400 bas), en ns */
static u64 gpu_ns(void)
{
	u32 hi, lo;
	do {
		hi = rd(0x009410);
		lo = rd(0x009400);
	} while (hi != rd(0x009410));
	return (u64)hi << 32 | lo;
}

/* attendre que les sémaphores (off, val) soient écrits, ms millisecondes au plus ; les messages de GSP-RM traités
 * en route ; au bout, l'état du canal -> 0, -1 (pas écrits à temps), -2 (GSP-RM signale le canal en erreur) */
static int sem_wait(const u32 *off, const u32 *val, int n, int ms, const char *what)
{
	long t0 = sys_time_ms(), last = t0;
	u32 rc0 = ev_rc, mmu0 = ev_mmu;
	int r = -1;
	for (;;) {
		int done = 1;
		for (int i = 0; i < n; i++)
			if (sem_rd(off[i]) != val[i])
				done = 0;
		if (done) {
			slog("   %s : fait en %ld ms ; GP_GET %u\n", what, sys_time_ms() - t0,
			     vram_rd32(K.ch.userd.addr + USERD_GP_GET));
			return 0;
		}
		gsp_poll_events();
		long now = sys_time_ms();
		if (ev_rc != rc0 || ev_mmu != mmu0) {
			slog("   %s : GSP-RM signale une erreur du canal (RC %u, faute MMU %u) après %ld ms\n", what,
			     ev_rc - rc0, ev_mmu - mmu0, now - t0);
			r = -2;
			break;
		}
		if (now - t0 >= ms) {
			slog("   %s : pas fait après %d ms\n", what, ms);
			break;
		}
		if (now - last >= 500) {
			last = now;
			char line[160];
			int k = snprintf(line, sizeof line, "   %s : attente, %ld ms : GP_GET %u, GP_PUT %u ; sémaphores", what,
					 now - t0, vram_rd32(K.ch.userd.addr + USERD_GP_GET),
					 vram_rd32(K.ch.userd.addr + USERD_GP_PUT));
			for (int i = 0; i < n && k < (int)sizeof line; i++)
				k += snprintf(line + k, sizeof line - k, " +%02x = %08x", off[i], sem_rd(off[i]));
			slog("%s\n", line);
		}
		sys_sleep(1);
	}
	for (int i = 0; i < n; i++)
		slog("   sémaphore +%02x : %08x (attendu %08x)\n", off[i], sem_rd(off[i]), val[i]);
	hexdump("sem", K.sem.cpu, 0x50, 0);
	chan_dump(&K.ch, "à l'attente");
	gsp_poll_events();
	return r;
}

/* C (et B, relue par PRAMIN) contre A -> le nombre d'octets (de mots pour B) différents */
static u32 cmp_report(const char *what, const u8 *x, const u8 *ref, u32 len)
{
	u32 bad = 0, first = ~0u;
	for (u32 i = 0; i < len; i++)
		if (x[i] != ref[i]) {
			if (first == ~0u)
				first = i;
			bad++;
		}
	if (!bad)
		slog("   %s == A : %u octets identiques\n", what, len);
	else {
		slog("   %s != A : %u octet(s) différent(s), le premier à +%x (%02x au lieu de %02x)\n", what, bad, first,
		     x[first], ref[first]);
		hexdump(what, x + (first & ~0xfu), 32, first & ~0xfu);
		hexdump("A", ref + (first & ~0xfu), 32, first & ~0xfu);
	}
	return bad;
}

static u32 check_b(void)
{
	static u8 bb[COPY_SIZE];
	long t0 = sys_time_ms();
	for (u32 o = 0; o < COPY_SIZE; o += 4) {
		u32 v = vram_rd32(K.b.addr + o);
		memcpy(bb + o, &v, 4);
	}
	slog("   B relue par PRAMIN en %ld ms\n", sys_time_ms() - t0);
	return cmp_report("B (VRAM)", bb, K.a.cpu, COPY_SIZE);
}

/* la VRAM que nous prenons : au début de la première région que nouveau garderait (r535_gsp_get_static_info_fb :
 * ni réservée ni protégée, avec compression et ISO : son tas), arrondi à 1 Mo -> 0, -1 */
static int copy_vram_pick(void)
{
	for (u32 i = 0; i < SI.nregions; i++) {
		const u64 base = SI.reg[i].base, end = SI.reg[i].limit + 1;
		if (SI.reg[i].reserved || SI.reg[i].protected_ || !SI.reg[i].compressed || !SI.reg[i].iso)
			continue;
		const u64 v = GALIGN(base, 0x100000);
		if (v + COPY_VRAM_SIZE > end)
			continue;
		K.vram = v;
		slog("   région FB %u (%010lx .. %010lx, le tas de nouveau) : nous prenons %010lx .. %010lx\n", i,
		     (unsigned long)base, (unsigned long)(end - 1), (unsigned long)v,
		     (unsigned long)(v + COPY_VRAM_SIZE - 1));
		return 0;
	}
	return -1;
}

/* étapes 14 et suivantes : tout ce qui vient après gsp_boot -> 0 si la copie est vérifiée */
static int copy_run(long *bw_ab, long *bw_bc)
{
	struct chan *c = &K.ch;

	step("moteurs : FIFO_GET_DEVICE_INFO_TABLE (sous-appareil interne de GSP-RM), choix d'un moteur de copie");
	if (engines_get() < 0)
		return fail("pas de table des moteurs");
	{
		int i = engines_pick_ce();
		if (i < 0)
			return fail("aucune liste avec un moteur de copie");
		const struct engine *g = &engines[i];
		c->runlist = g->runlist;
		c->eng_type = g->rm_type; /* (r535_fifo_xlat_rm_engine_type : COPYn -> NV2080_ENGINE_TYPE_COPYn, même nombre) */
		c->ce_inst = g->rm_type - RM_ENGINE_TYPE_COPY0;
		c->pbdma = g->pbdma;
		c->fifo_tag = g->fifo_tag;
		c->chid = K.chid; /* (0 par défaut : nouveau, r535 : rsvd_chids = 0 ; son premier canal) */
		slog("   choisi : moteur %d « %s » (COPY%u), liste %u, PBDMA %u ; canal %u\n", i, g->name, c->ce_inst,
		     c->runlist, c->pbdma, c->chid);
	}

	step("CE_GET_FAULT_METHOD_BUFFER_SIZE (le tampon des méthodes en faute d'un canal)");
	{
		NV2080_CTRL_CE_GET_FAULT_METHOD_BUFFER_SIZE_PARAMS p = {0};
		if (rm_ctrl(SI.hclient, SI.hsubdevice, NV2080_CTRL_CMD_CE_GET_FAULT_METHOD_BUFFER_SIZE, &p, sizeof p,
			    "CE_GET_FAULT_METHOD_BUFFER_SIZE") < 0)
			return fail("CE_GET_FAULT_METHOD_BUFFER_SIZE");
		c->mthdbuf_size = p.size;
		slog("   tampon des méthodes : %u octets\n", p.size);
		if (!p.size || p.size > (1u << 20))
			return fail("taille du tampon des méthodes invraisemblable");
	}

	step("mémoire : VRAM (dans le tas de nouveau), mémoire du PC (A, C, commandes, sémaphores, méthodes, vidage)");
	if (copy_vram_pick() < 0)
		return fail("pas de région de VRAM utilisable assez grande");
	if (gbuf_sys(&K.a, "A", COPY_SIZE) < 0 || gbuf_sys(&K.c, "C", COPY_SIZE) < 0 ||
	    gbuf_sys(&c->push, "commandes", CHAN_PUSH_SIZE + CHAN_GPFIFO_SIZE) < 0 ||
	    gbuf_sys(&K.sem, "sémaphores", 0x1000) < 0 ||
	    gbuf_sys(&c->mthdbuf, "méthodes", GALIGN(c->mthdbuf_size, 0x1000)) < 0 ||
	    gbuf_sys(&K.flush, "vidage", 0x1000) < 0)
		return fail("mémoire DMA");
	gbuf_vram(&K.b, "B", K.vram + COPY_VRAM_B, COPY_SIZE);
	gbuf_vram(&c->inst, "instance", K.vram + COPY_VRAM_INST, CHAN_INST_SIZE);
	gbuf_vram(&c->userd, "USERD", K.vram + COPY_VRAM_USERD, CHAN_USERD_PAGE);
	c->pb = (u32 *)c->push.cpu;
	c->gp_max = CHAN_GPFIFO_SIZE / 8 - 1;
	K.mem_ok = 1;
	{
		/* A : un motif qui change à chaque octet ; C : 0xcc ; B : 0x5a par PRAMIN (pour voir ce que la copie écrit) */
		u32 x = 0x12345678;
		for (u32 i = 0; i < COPY_SIZE; i++) {
			x = x * 1664525u + 1013904223u;
			K.a.cpu[i] = (u8)(x >> 24);
		}
		memset(K.c.cpu, 0xcc, COPY_SIZE);
		memset(K.sem.cpu, 0, 0x1000);
		long t0 = sys_time_ms();
		vram_fill(K.b.addr, COPY_SIZE, 0x5a5a5a5a);
		slog("   A : motif (premiers octets %02x %02x %02x %02x) ; C : 0xcc ; B : 0x5a (PRAMIN, %ld ms ; relu %08x)\n",
		     K.a.cpu[0], K.a.cpu[1], K.a.cpu[2], K.a.cpu[3], sys_time_ms() - t0, vram_rd32(K.b.addr + 0x1234));
	}
	/* gf100_fb_sysmem_flush_page_init : la page où le GPU vide ses écritures vers la mémoire du PC */
	{
		u32 before = rd(NV_PFB_NISO_FLUSH_SYSMEM_ADDR);
		K.flush_before = before;
		K.flush_set = 1;
		wr(NV_PFB_NISO_FLUSH_SYSMEM_ADDR, (u32)(K.flush.addr >> 8));
		slog("   page de vidage (0x100c10) : %08x avant, %08x écrit, %08x relu\n", before, (u32)(K.flush.addr >> 8),
		     rd(NV_PFB_NISO_FLUSH_SYSMEM_ADDR));
	}

	step("tables de pages GP100 (ver2, 5 niveaux, 49 bits, pages de 4 Ko) et projections");
	if (vmm_init(&K.vmm, K.pt_sys ? MEM_SYS : MEM_VRAM, COPY_VA_WIN, K.vram + COPY_VRAM_PT) < 0)
		return fail("tables de pages");
	if (vmm_map(&K.vmm, &c->push, COPY_VA_WIN + 0x000000) < 0 || vmm_map(&K.vmm, &K.sem, COPY_VA_WIN + 0x020000) < 0 ||
	    vmm_map(&K.vmm, &K.a, COPY_VA_WIN + 0x100000) < 0 || vmm_map(&K.vmm, &K.b, COPY_VA_WIN + 0x200000) < 0 ||
	    vmm_map(&K.vmm, &K.c, COPY_VA_WIN + 0x300000) < 0)
		return fail("projection");
	if (vmm_check(&K.vmm, &c->push) < 0 || vmm_check(&K.vmm, &K.sem) < 0 || vmm_check(&K.vmm, &K.a) < 0 ||
	    vmm_check(&K.vmm, &K.b) < 0 || vmm_check(&K.vmm, &K.c) < 0)
		return fail("les tables relues ne disent pas ce qui a été écrit");
	slog("   %u projections, %u PTE, %d PT ; relues : conformes\n", K.vmm.maps, K.vmm.ptes, K.vmm.npt);

	step("objets RM : client, appareil, sous-appareil (nvkm_gsp_client_device_ctor, celui de l'espace d'adressage)");
	if (rm_client_device_ctor(&K.dev, 1) < 0)
		return fail("client, appareil ou sous-appareil refusé");

	step("espace d'adressage : FERMI_VASPACE_A externe, DMA_SET_PAGE_DIRECTORY (notre PD3) ; TLB invalidé");
	if (vaspace_new(&K.vmm, &K.dev, &K.vas, &K.pd_set) < 0)
		return fail("espace d'adressage refusé");
	if (vmm_flush(&K.vmm) < 0)
		return fail("invalidation du TLB");

	step("canal TURING_CHANNEL_GPFIFO_A : bloc d'instance et USERD en VRAM, paramètres de r535_chan_alloc");
	chan_mem_init(c, &K.vmm);
	if (chan_alloc(c, &K.dev, &K.vas) < 0)
		return fail("canal refusé par RM");
	gsp_poll_events();

	step("canal : BIND, GPFIFO_SCHEDULE, jeton de la sonnette");
	if (chan_bind_schedule(c) < 0)
		return fail("BIND ou GPFIFO_SCHEDULE refusé");
	chan_token(c);
	slog("   bloc d'instance après RM : 0x200 = %016lx, 0x208 = %016lx ; USERD : GP_GET %u, GP_PUT %u\n",
	     (unsigned long)vram_rd64(c->inst.addr + 0x200), (unsigned long)vram_rd64(c->inst.addr + 0x208),
	     vram_rd32(c->userd.addr + USERD_GP_GET), vram_rd32(c->userd.addr + USERD_GP_PUT));
	chan_dump(c, "canal prêt");

	step("objet de copie TURING_DMA_COPY_A sur le canal");
	if (chan_ce_alloc(c) < 0)
		return fail("objet de copie refusé");
	gsp_poll_events();

	step("commandes : A -> B (VRAM) -> C, sémaphore de la copie, sémaphore de l'hôte ; GPFIFO, GP_PUT, sonnette");
	if (pb_1(c, CHAN_PUSH_CE, NVC46F_SET_OBJECT, TURING_DMA_COPY_A) < 0 ||
	    pb_copy(c, K.a.va, K.b.va, COPY_SIZE, 0, 0) < 0 ||
	    pb_copy(c, K.b.va, K.c.va, COPY_SIZE, K.sem.va + SEM_CE, PAY_CE) < 0 ||
	    pb_host_sem(c, K.sem.va + SEM_HOST, PAY_HOST) < 0)
		return fail("tampon de commandes");
	slog("   %u mots de commandes :\n", c->pb_cur);
	hexdump("pb", (const u8 *)c->pb, c->pb_cur * 4, 0);
	{
		u64 g0 = gpu_ns();
		long t0 = sys_time_ms();
		if (chan_kick(c) < 0)
			return fail("envoi");
		const u32 off[2] = {SEM_CE, SEM_HOST}, val[2] = {PAY_CE, PAY_HOST};
		int w = sem_wait(off, val, 2, 2000, "copie A -> B -> C");
		if (w < 0)
			return fail(w == -2 ? "le canal est en erreur (RC_TRIGGERED ou faute de la MMU : voir plus haut)"
					    : "la copie ne finit pas (sémaphores pas écrits en 2 s)");
		u64 g1 = gpu_ns();
		slog("   en %ld ms (heure du GPU : %lu µs depuis la sonnette ; sémaphore de l'hôte à %lu ns)\n",
		     sys_time_ms() - t0, (unsigned long)((g1 - g0) / 1000), (unsigned long)sem_ts(SEM_HOST));
		hexdump("sem", K.sem.cpu, 0x20, 0);
	}

	step("vérification : C == A octet pour octet, B (relue en VRAM par PRAMIN) == A");
	{
		u32 bc = cmp_report("C", K.c.cpu, K.a.cpu, COPY_SIZE);
		u32 bb = check_b();
		if (bc || bb)
			return fail(bc ? "C diffère de A" : "B diffère de A (mais C est juste ?)");
	}

	step("débit : 64 copies de 1 Mo A -> B, puis 64 B -> C, entre des sémaphores horodatés par le GPU");
	{
		memset(K.c.cpu, 0xcc, COPY_SIZE);
		if (pb_host_sem(c, K.sem.va + SEM_BW0, PAY_BW0) < 0)
			return fail("tampon de commandes");
		for (int i = 0; i < COPY_BW_N; i++)
			if (pb_copy(c, K.a.va, K.b.va, COPY_SIZE, 0, 0) < 0)
				return fail("tampon de commandes");
		if (pb_host_sem(c, K.sem.va + SEM_BW1, PAY_BW1) < 0)
			return fail("tampon de commandes");
		for (int i = 0; i < COPY_BW_N; i++)
			if (pb_copy(c, K.b.va, K.c.va, COPY_SIZE, 0, 0) < 0)
				return fail("tampon de commandes");
		if (pb_host_sem(c, K.sem.va + SEM_BW2, PAY_BW2) < 0)
			return fail("tampon de commandes");
		long t0 = sys_time_ms();
		if (chan_kick(c) < 0)
			return fail("envoi");
		const u32 off[1] = {SEM_BW2}, val[1] = {PAY_BW2};
		int w = sem_wait(off, val, 1, 5000, "débit");
		if (w < 0)
			return fail(w == -2 ? "le canal est en erreur pendant le débit (voir plus haut)"
					    : "les copies du débit ne finissent pas (5 s)");
		long ms = sys_time_ms() - t0;
		u64 t_ab = sem_ts(SEM_BW1) - sem_ts(SEM_BW0), t_bc = sem_ts(SEM_BW2) - sem_ts(SEM_BW1);
		hexdump("sem", K.sem.cpu + SEM_BW0, 0x30, SEM_BW0);
		const u64 bytes = (u64)COPY_BW_N * COPY_SIZE;
		if (sem_rd(SEM_BW0) == PAY_BW0 && sem_rd(SEM_BW1) == PAY_BW1 && t_ab && t_bc && t_ab < 10000000000ull &&
		    t_bc < 10000000000ull) {
			*bw_ab = (long)(bytes * 1000 / t_ab);  /* octets/ns * 1000 = Mo/s (10^6) */
			*bw_bc = (long)(bytes * 1000 / t_bc);
			slog("   heure du GPU : A -> B (PC -> VRAM) %lu µs, %ld Mo/s ; B -> C (VRAM -> PC) %lu µs, %ld Mo/s ; "
			     "%ld ms vus du processeur pour les 128 Mo\n", (unsigned long)(t_ab / 1000), *bw_ab,
			     (unsigned long)(t_bc / 1000), *bw_bc, ms);
		} else {
			*bw_ab = *bw_bc = ms ? (long)(2 * bytes / 1000 / (u64)ms) : 0;
			slog("   heures du GPU inutilisables (%lx %lx %lx) : %ld ms vus du processeur pour 128 Mo, ~%ld Mo/s\n",
			     (unsigned long)sem_ts(SEM_BW0), (unsigned long)sem_ts(SEM_BW1), (unsigned long)sem_ts(SEM_BW2),
			     ms, *bw_ab);
		}
		if (cmp_report("C (après le débit)", K.c.cpu, K.a.cpu, COPY_SIZE))
			return fail("C diffère de A après les copies du débit");
	}
	return 0;
}

/* la fin, dans l'ordre inverse, même après un échec : l'objet de copie, le canal, l'espace d'adressage
 * (UNSET_PAGE_DIRECTORY puis FREE), le sous-appareil, l'appareil, le client ; la fenêtre PRAMIN -> 0, -1 */
static int copy_teardown(void)
{
	int any = K.ch.ce.live || K.ch.obj.live || K.vas.live || K.dev.subdevice.live || K.dev.device.live ||
		  K.dev.client.live;
	if (!any && !pramin_used && !K.flush_set)
		return 0;
	step("libération des objets de RM, dans l'ordre inverse (copie, canal, espace d'adressage, appareil, client)");
	int r = 0;
	if (K.ch.obj.live && K.mem_ok)
		chan_dump(&K.ch, "avant la libération");
	r |= chan_free(&K.ch);
	r |= vaspace_del(&K.dev, &K.vas, &K.pd_set);
	r |= rm_client_device_dtor(&K.dev);
	gsp_poll_events();
	pramin_restore();
	if (K.flush_set) {
		/* notre page de vidage est rendue à la fin du process : la valeur d'avant est remise (nouveau garde la
		 * sienne jusqu'au déchargement du pilote) */
		wr(NV_PFB_NISO_FLUSH_SYSMEM_ADDR, K.flush_before);
		K.flush_set = 0;
		slog("   page de vidage (0x100c10) remise à %08x\n", rd(NV_PFB_NISO_FLUSH_SYSMEM_ADDR));
	}
	if (r)
		fail("une libération refusée par RM");
	else
		slog("   tout est libéré\n");
	return r ? -1 : 0;
}

static int copy(void)
{
	int o = open_gpu();
	if (o == 0 || o == -1)
		return o ? 1 : 0;
	int rc = 1, shut_ok = 0, copied = 0;
	long t_start = sys_time_ms(), bw_ab = 0, bw_bc = 0;
	if (o < 0)
		goto out;
	slog("nvgpu copy : tables de pages %s, canal %u\n", K.pt_sys ? "en mémoire du PC (ptsys)" : "en VRAM (comme nouveau)",
	     K.chid);
	if (gsp_boot() == 0 && copy_run(&bw_ab, &bw_bc) == 0)
		copied = 1;
	if (gs_running)
		copy_teardown();
	if (gfail[0])
		gsp_fail_dump();
	shut_ok = gsp_shutdown();
	if (ev_rc || ev_mmu || ev_xid)
		slog("événements de GSP-RM : %u RC_TRIGGERED, %u MMU_FAULT_QUEUED, %u OS_ERROR_LOG (Xid)\n", ev_rc, ev_mmu,
		     ev_xid);
	if (copied && shut_ok && !gfail[0]) {
		slog("RÉUSSI : copie vérifiée (A -> B en VRAM -> C, 1 Mo, octet pour octet ; B relue par PRAMIN) par le "
		     "moteur COPY%u (liste %u, canal %u) ; débit %ld Mo/s vers la VRAM, %ld Mo/s depuis ; GSP-RM arrêté "
		     "proprement (WPR2 levé) ; %ld ms en tout\n", K.ch.ce_inst, K.ch.runlist, K.ch.chid, bw_ab, bw_bc,
		     sys_time_ms() - t_start);
		rc = 0;
	} else
		slog("ÉCHEC à l'étape %s%s%s\n", gfail[0] ? gfail : gstage,
		     copied ? " (la copie, elle, était vérifiée)" : "",
		     gs_running ? " (GSP-RM avait démarré : GSP_INIT_DONE reçu)" : "");
	wpr2_reminder();
	if (tee)
		save_file(COPY_LOG_FILE, tee, tee_len);
out:
	close_gpu(rc, "de la copie");
	return rc;
}
