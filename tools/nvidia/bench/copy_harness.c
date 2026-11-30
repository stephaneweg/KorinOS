/* copy_harness.c (d'après gsp_harness.c) : nvgpu.c (probe, frts, gsp, copy) contre une fausse BAR0 (le vrai VBIOS) et un faux GSP-RM qui lit la
 * file de commandes (vérifie les sommes), écrit des messages (séquenceur, erreur, grands messages qui tournent,
 * INIT_DONE, réponses), et un faux SEC2 qui vérifie GspFwWprMeta et la table radix3 contre le fichier ELF.
 *   ./gsp_harness vbios.rom [frts|gsp] [faute]   (ROOT : la racine des micrologiciels) */
static void harness_pramin(unsigned long base);
#define PRAMIN_HOOK(base) harness_pramin(base)
#define main nvgpu_main
#include "nvgpu.c"
#undef main

#include "fake_kern.h"
static int quiet_dump;
#define R(o) (*(volatile u32 *)(bar0 + (o)))

#undef slog
void vslog(const char *f, va_list a) { printf("nvgpu : "); vprintf(f, a); }
void slog(const char *f, ...) { va_list a; va_start(a, f); vslog(f, a); va_end(a); }

long sys_open(const char *p, long fl)
{
	char q[512];
	snprintf(q, sizeof q, "%s%s", getenv("ROOT") ? getenv("ROOT") : "", p);
	FILE *f = fopen(q, (fl & O_WRITE) ? "wb" : "rb");
	return f ? (long)(intptr_t)f : -2;
}
long sys_read(long fd, void *b, u64 n) { return (long)fread(b, 1, n, (FILE *)(intptr_t)fd); }
long sys_write(long fd, const void *b, u64 n) { return (long)fwrite(b, 1, n, (FILE *)(intptr_t)fd); }
long sys_close(long fd) { fclose((FILE *)(intptr_t)fd); return 0; }
long sys_seek(long fd, long pos, long wh)
{
	FILE *f = (FILE *)(intptr_t)fd;
	if (fseek(f, pos, wh == 2 ? SEEK_END : wh == 1 ? SEEK_CUR : SEEK_SET))
		return -1;
	return ftell(f);
}
long sys_time_ms(void) { return fake_ms; }

long pci_open(long t) { (void)t; return 0; }
long pci_find_class(u32 c, u32 m, long *from, struct pci_info *f)
{
	(void)c, (void)m;
	if (*from) return -1;
	*from = 1;
	memset(f, 0, sizeof *f);
	f->vendor = 0x10de, f->device = 0x1fbc, f->cls = 3, f->addr = 0x0100, f->cap_pm = 0x60;
	f->bar[0] = 0xb2000000, f->bar_size[0] = 16 << 20;
	f->bar[1] = 0x6000000000ull, f->bar_size[1] = 256 << 20, f->bar_flags[1] = PCI_BAR_64 | PCI_BAR_PREFETCH;
	f->bar[3] = 0x6010000000ull, f->bar_size[3] = 32 << 20, f->bar_flags[3] = PCI_BAR_64 | PCI_BAR_PREFETCH;
	return 0;
}
void pci_format_addr(u32 a, char *s) { (void)a; strcpy(s, "0000:01:00.0"); }
long pci_claim(u32 a, struct pci_info *c) { (void)a; long z = 0; pci_find_class(0, 0, &z, c); return 0; }
long pci_release(u32 a) { (void)a; return 0; }
static u32 pcicmd = 0x2;
u64 pci_cfg_read(u32 a, unsigned o, unsigned s) { (void)a, (void)s; return o == 4 ? pcicmd : 0; }
long pci_cfg_write(u32 a, unsigned o, unsigned s, u32 v) { (void)a, (void)s; if (o == 4) pcicmd = v; printf("[cfg %x <- %x]\n", o, v); return 0; }

/* ---- le faux GSP-RM */
enum { G_OFF, G_BOOTED, G_RUN, G_DOWN };
static int gst, resume_pending, fault_mode;
static u8 *fq_cmdq, *fq_msgq;
static u32 fq_cnt = 63, fq_seq;

static msgqTxHeader *mtx(void) { return (msgqTxHeader *)fq_msgq; }
static volatile u32 *cmdq_rd_by_gsp(void) { return (volatile u32 *)(fq_msgq + 32); }
static volatile u32 *msgq_rd_by_drv(void) { return (volatile u32 *)(fq_cmdq + 32); }

struct pend { u32 fn, len, result; u8 *data; int cont_total; };
static struct pend pq[4096];
static int pq_n, pq_i;

static void queue_post(u32 fn, const void *data, u32 len)
{
	if (pq_n >= 4096) { printf("[FAUX GSP] trop de messages\n"); exit(9); }
	pq[pq_n].fn = fn, pq[pq_n].len = len, pq[pq_n].data = malloc(len ? len : 1), pq[pq_n].result = 0;
	memcpy(pq[pq_n].data, data, len);
	pq_n++;
}

/* un élément dans la file de messages, page par page (il tourne au besoin) -> 0 s'il n'y a pas la place */
static int post_now(const struct pend *p)
{
	u32 rpclen = 32 + p->len, size = (48 + rpclen + 0xfff) & ~0xfffu, pages = size / 4096;
	u32 w = mtx()->writePtr, r = *msgq_rd_by_drv();
	u32 used = (w + fq_cnt - r) % fq_cnt;
	if (used + pages > fq_cnt - 1)
		return 0;
	u8 *t = calloc(1, size);
	struct r535_gsp_msg *m = (void *)t;
	struct nvfw_gsp_rpc *rpc = (void *)m->data;
	m->sequence = fq_seq++, m->elem_count = pages;
	rpc->header_version = 0x03000000, rpc->signature = ('C' << 24) | ('P' << 16) | ('R' << 8) | 'V';
	rpc->length = rpclen, rpc->function = p->fn, rpc->rpc_result = p->result;
	memcpy(rpc->data, p->data, p->len);
	u64 cs = 0;
	for (u32 i = 0; i < size / 8; i++) cs ^= ((u64 *)t)[i];
	m->checksum = (u32)(cs >> 32) ^ (u32)cs;
	for (u32 pg = 0; pg < pages; pg++)
		memcpy(fq_msgq + 0x1000 + ((w + pg) % fq_cnt) * 0x1000, t + pg * 0x1000, 0x1000);
	free(t);
	__sync_synchronize();
	mtx()->writePtr = (w + pages) % fq_cnt;
	if (w + pages > fq_cnt)
		printf("[FAUX GSP] message fn %#x de %u pages posé à %u : il tourne\n", p->fn, pages, w);
	return 1;
}

static void flush_posts(void)
{
	while (pq_i < pq_n && post_now(&pq[pq_i]))
		pq_i++;
}

static void reply_static_info(void)
{
	GspStaticConfigInfo s;
	memset(&s, 0, sizeof s);
	s.gpcInfo.gpcMask = 0x3;
	s.tpcInfo[0].tpcMask = 0xf, s.tpcInfo[1].tpcMask = 0xf;
	s.zcullInfo[0].zcullMask = 1, s.zcullInfo[1].zcullMask = 1;
	strcpy((char *)s.gpuNameString, "NVIDIA T1200 Laptop GPU (faux)");
	strcpy((char *)s.gpuShortNameString, "TU117");
	/* les régions du vrai journal (ZBook, T1200) */
	static const struct { u64 b, l, r; u32 perf; u8 c, i; } rg[5] = {
		{0x0000000000, 0x0000f7ffff, 0xf80000, 0, 0, 0}, {0x0000f80000, 0x00f4c6ffff, 0, 4, 1, 1},
		{0x00f4c70000, 0x00f7bbffff, 0x2f50000, 4, 1, 1}, {0x00f7bc0000, 0x00f7bfffff, 0x40000, 0, 0, 0},
		{0x00f7c00000, 0x00ffffffff, 0x8400000, 0, 0, 0}};
	s.fbRegionInfoParams.numFBRegions = 5;
	for (int i = 0; i < 5; i++) {
		s.fbRegionInfoParams.fbRegion[i].base = rg[i].b, s.fbRegionInfoParams.fbRegion[i].limit = rg[i].l;
		s.fbRegionInfoParams.fbRegion[i].reserved = rg[i].r, s.fbRegionInfoParams.fbRegion[i].performance = rg[i].perf;
		s.fbRegionInfoParams.fbRegion[i].supportCompressed = rg[i].c, s.fbRegionInfoParams.fbRegion[i].supportISO = rg[i].i;
	}
	s.hInternalClient = 0xc2000005, s.hInternalDevice = 0xabcd0080, s.hInternalSubdevice = 0xabcd2080;
	s.bar1PdeBase = 0xf8800000, s.bar2PdeBase = 0xf8a00000, s.fb_length = 4ull << 30, s.fb_bus_width = 128;
	s.l2_cache_size = 1 << 20, s.bIsMobile = 1, s.bVbiosValid = 1, s.vbiosSubVendor = 0x103c, s.vbiosSubDevice = 0x8736;
	queue_post(NV_VGPU_MSG_FUNCTION_GET_GSP_STATIC_INFO, &s, sizeof s);
}

#include "fake_gpu.h"
static long fake_call(u64 *m) { (void)m; return E_NOENT; }

static void handle_cmd(u8 *e, u32 pages)
{
	struct r535_gsp_msg *m = (void *)e;
	struct nvfw_gsp_rpc *rpc = (void *)m->data;
	u64 cs = 0;
	for (u32 i = 0; i < pages * 4096 / 8; i++) cs ^= ((u64 *)e)[i];
	CHECK(((u32)(cs >> 32) ^ (u32)cs) == 0, "somme de contrôle fausse (fn %u)", rpc->function);
	CHECK(rpc->header_version == 0x03000000 && rpc->signature == 0x43505256, "en-tête de RPC");
	CHECK(pages == (48 + ((rpc->length + 7) & ~7u) + 0xfff) / 0x1000, "elem_count %u pour longueur %u", pages,
	      rpc->length);
	CHECK(m->pad == 0, "pad");
	printf("[FAUX GSP] cmdq : fn %u (%s), longueur %u, séquence RPC %u, élément %u, %u page(s), somme OK\n",
	       rpc->function, fn_name(rpc->function), rpc->length, rpc->sequence, m->sequence, pages);
	switch (rpc->function) {
	case NV_VGPU_MSG_FUNCTION_GSP_SET_SYSTEM_INFO: {
		GspSystemInfo *si = (void *)rpc->data;
		CHECK(rpc->length == 32 + sizeof *si, "taille de GspSystemInfo");
		CHECK(rpc->sequence == 0, "NOSEQ");
		printf("[FAUX GSP]   système : BAR0 %lx FB %lx inst %lx bdf %lx maxUserVa %lx reflet %x/%x ACPI %u\n",
		       (unsigned long)si->gpuPhysAddr, (unsigned long)si->gpuPhysFbAddr, (unsigned long)si->gpuPhysInstAddr,
		       (unsigned long)si->nvDomainBusDeviceFunc, (unsigned long)si->maxUserVa, si->pciConfigMirrorBase,
		       si->pciConfigMirrorSize, si->acpiMethodData.bValid);
		CHECK(si->gpuPhysAddr == 0xb2000000 && si->gpuPhysFbAddr == 0x6000000000ull &&
		      si->gpuPhysInstAddr == 0x6010000000ull && si->nvDomainBusDeviceFunc == 0x100, "BARs/bdf");
		break;
	}
	case NV_VGPU_MSG_FUNCTION_SET_REGISTRY: {
		PACKED_REGISTRY_TABLE *t = (void *)rpc->data;
		CHECK(t->size == rpc->length - 32, "taille du registre %u / %u", t->size, rpc->length - 32);
		for (u32 i = 0; i < t->numEntries; i++)
			printf("[FAUX GSP]   registre %u : type %u, « %s » = %u (longueur %u)\n", i, t->entries[i].type,
			       (char *)t + t->entries[i].nameOffset, t->entries[i].data, t->entries[i].length);
		CHECK(t->numEntries == 3 && t->size == 117, "registre : %u entrées, %u octets", t->numEntries, t->size);
		break;
	}
	case NV_VGPU_MSG_FUNCTION_GET_GSP_STATIC_INFO:
		CHECK(rpc->length == 32 + sizeof(GspStaticConfigInfo), "taille de la demande");
		if (fault_mode != 2)
			reply_static_info();
		break;
	case NV_VGPU_MSG_FUNCTION_UNLOADING_GUEST_DRIVER: {
		rpc_unloading_guest_driver_v1F_07 *u = (void *)rpc->data;
		printf("[FAUX GSP]   déchargement : transition %u, gc6 %u, niveau %u\n", u->bInPMTransition, u->bGc6Entering,
		       u->newLevel);
		queue_post(NV_VGPU_MSG_FUNCTION_UNLOADING_GUEST_DRIVER, u, sizeof *u);
		R(0x110040) = 0x80000000;
		gst = G_DOWN;
		break;
	}
	case NV_VGPU_MSG_FUNCTION_GSP_RM_ALLOC:
		rm_fake_alloc(rpc);
		break;
	case NV_VGPU_MSG_FUNCTION_GSP_RM_CONTROL:
		rm_fake_ctrl(rpc);
		break;
	case NV_VGPU_MSG_FUNCTION_FREE:
		rm_fake_free(rpc);
		break;
	default:
		CHECK(0, "commande inattendue %u", rpc->function);
	}
}

static void gsp_rx(void)
{
	u32 w = *(volatile u32 *)(fq_cmdq + 16), r = *cmdq_rd_by_gsp();
	while (r != w) {
		u32 pages = ((struct r535_gsp_msg *)(fq_cmdq + 0x1000 + r * 0x1000))->elem_count;
		CHECK(pages >= 1 && pages <= 16, "elem_count %u", pages);
		if (pages < 1 || pages > 16)
			return;
		u8 *t = malloc(pages * 4096);
		for (u32 pg = 0; pg < pages; pg++)
			memcpy(t + pg * 4096, fq_cmdq + 0x1000 + ((r + pg) % fq_cnt) * 0x1000, 4096);
		handle_cmd(t, pages);
		free(t);
		r = (r + pages) % fq_cnt;
	}
	*cmdq_rd_by_gsp() = r;
}

/* booter_load : GspFwWprMeta, la table radix3 et l'image contre le fichier ELF */
static u8 *elf_img;
static u64 elf_img_len;
static void sec2_load(u64 meta_pa)
{
	GspFwWprMeta *m = (void *)p2v(meta_pa, sizeof *m);
	CHECK(m != 0, "WprMeta %lx introuvable", (unsigned long)meta_pa);
	if (!m) return;
	CHECK(m->magic == GSP_FW_WPR_META_MAGIC && m->revision == 1, "magie/révision");
	u64 *l0 = (void *)p2v(m->sysmemAddrOfRadix3Elf, 4096);
	CHECK(l0 != 0, "radix3 niveau 0");
	u64 *l1 = (void *)p2v(l0[0], 4096);
	CHECK(l1 != 0, "radix3 niveau 1");
	u32 pages = (u32)((m->sizeOfRadix3Elf + 4095) / 4096), bad = 0;
	for (u32 i = 0; i < pages; i++) {
		u64 *l2 = (void *)p2v(l1[i / 512], 4096);
		u8 *pg = l2 ? p2v(l2[i % 512], 4096) : 0;
		u32 n = (u32)(i == pages - 1 ? m->sizeOfRadix3Elf - (u64)i * 4096 : 4096);
		if (!pg || memcmp(pg, elf_img + (u64)i * 4096, n))
			bad++;
	}
	CHECK(m->sizeOfRadix3Elf == elf_img_len, "taille de l'ELF %lu / %lu", (unsigned long)m->sizeOfRadix3Elf,
	      (unsigned long)elf_img_len);
	CHECK(bad == 0, "%u pages de l'image fausses par radix3", bad);
	printf("[FAUX SEC2] booter_load : WprMeta OK, radix3 -> %u pages identiques au fichier ; chargeur %lx+%lx "
	       "(code %lx données %lx manifeste %lx), signature %lx+%lx\n", pages, (unsigned long)m->sysmemAddrOfBootloader,
	       (unsigned long)m->sizeOfBootloader, (unsigned long)m->bootloaderCodeOffset,
	       (unsigned long)m->bootloaderDataOffset, (unsigned long)m->bootloaderManifestOffset,
	       (unsigned long)m->sysmemAddrOfSignature, (unsigned long)m->sizeOfSignature);
	CHECK(p2v(m->sysmemAddrOfBootloader, m->sizeOfBootloader) && p2v(m->sysmemAddrOfSignature, m->sizeOfSignature),
	      "chargeur/signature hors DMA");
	CHECK(m->gspFwWprStart < m->gspFwHeapOffset && m->gspFwHeapOffset < m->gspFwOffset &&
	      m->gspFwOffset < m->bootBinOffset && m->bootBinOffset < m->frtsOffset && m->frtsOffset < m->gspFwWprEnd &&
	      m->gspFwWprEnd <= m->vgaWorkspaceOffset && m->nonWprHeapOffset + m->nonWprHeapSize == m->gspFwWprStart,
	      "disposition de WprMeta");
	m->verified = 0xa0a0a0a0a0a0a0a0ull;
	m->bootCount = 1;
}

/* GSP-RM démarre : libos (boîtes du GSP) -> RMARGS -> les files */
static void rm_start(void)
{
	u64 libos = R(0x110040) | (u64)R(0x110044) << 32;
	LibosMemoryRegionInitArgument *a = (void *)p2v(libos, 4096);
	CHECK(a != 0, "libos %lx", (unsigned long)libos);
	if (!a) return;
	const char *nm[4] = {"LOGINIT", "LOGINTR", "LOGRM", "RMARGS"};
	for (int i = 0; i < 4; i++) {
		u64 id = 0;
		for (const char *p = nm[i]; *p; p++) id = id << 8 | (u8)*p;
		CHECK(a[i].id8 == id && a[i].kind == 1 && a[i].loc == 1 && p2v(a[i].pa, a[i].size), "libos[%d]", i);
		if (i < 3) {
			u64 *ptes = (void *)p2v(a[i].pa, a[i].size);
			CHECK(ptes[0] == 0 && ptes[1] == a[i].pa && ptes[16] == a[i].pa + 15 * 4096, "ptes de %s", nm[i]);
		}
	}
	GSP_ARGUMENTS_CACHED *ra = (void *)p2v(a[3].pa, sizeof *ra);
	u64 shm = ra->messageQueueInitArguments.sharedMemPhysAddr;
	u8 *s = p2v(shm, 0x1000 + 0x80000);
	CHECK(s != 0 && ra->messageQueueInitArguments.pageTableEntryCount == 129 &&
	      ra->messageQueueInitArguments.cmdQueueOffset == 0x1000 &&
	      ra->messageQueueInitArguments.statQueueOffset == 0x41000, "RMARGS");
	u64 *ptes = (void *)s;
	CHECK(ptes[0] == shm && ptes[128] == shm + 128 * 4096, "ptes des files");
	fq_cmdq = s + ra->messageQueueInitArguments.cmdQueueOffset;
	fq_msgq = s + ra->messageQueueInitArguments.statQueueOffset;
	msgqTxHeader *c = (void *)fq_cmdq;
	CHECK(c->size == 0x40000 && c->msgSize == 0x1000 && c->msgCount == 63 && c->entryOff == 0x1000 && c->flags == 1 &&
	      c->rxHdrOff == 32, "en-tête de cmdq");
	memset(fq_msgq, 0, 0x1000); /* (GSP-RM écrit l'en-tête de sa file) */
	*mtx() = (msgqTxHeader){0, 0x40000, 0x1000, 63, 0, 1, 32, 0x1000};
	printf("[FAUX GSP] démarre : libos %lx, files %lx ; cmdq écriture %u\n", (unsigned long)libos,
	       (unsigned long)shm, *(u32 *)(fq_cmdq + 16));
	gsp_rx();
	/* le script : séquenceur, erreur, journal de libos, de grands messages (la file tourne), INIT_DONE */
	u32 sq[64], k = 0;
	sq[k++] = 8; /* bufferSizeDWord */
	sq[k++] = 0; /* cmdIndex, plus bas */
	for (int i = 0; i < 8; i++) sq[k++] = 0;
	u32 b = k;
	sq[k++] = GSP_SEQ_BUF_OPCODE_REG_WRITE, sq[k++] = 0x001700, sq[k++] = 0x12345678;
	sq[k++] = GSP_SEQ_BUF_OPCODE_REG_MODIFY, sq[k++] = 0x001704, sq[k++] = 0x0000ff00, sq[k++] = 0x00001200;
	sq[k++] = GSP_SEQ_BUF_OPCODE_REG_POLL, sq[k++] = 0x001700, sq[k++] = 0xffffffff, sq[k++] = 0x12345678,
	sq[k++] = 1000, sq[k++] = 0;
	sq[k++] = GSP_SEQ_BUF_OPCODE_DELAY_US, sq[k++] = 50;
	sq[k++] = GSP_SEQ_BUF_OPCODE_REG_STORE, sq[k++] = 0x001700, sq[k++] = 3;
	sq[k++] = GSP_SEQ_BUF_OPCODE_CORE_RESUME;
	sq[1] = k - b;
	queue_post(NV_VGPU_MSG_EVENT_GSP_RUN_CPU_SEQUENCER, sq, k * 4);
	resume_pending = 1;
	rpc_os_error_log_v17_00 e;
	memset(&e, 0, sizeof e);
	e.exceptType = 79, e.runlistId = 2, e.chid = 7;
	strcpy(e.errString, "faux Xid pour l'essai");
	queue_post(NV_VGPU_MSG_EVENT_OS_ERROR_LOG, &e, sizeof e);
	u32 lp[4] = {(u32)NV_GSP_MSG_EVENT_UCODE_LIBOS_CLASS_PMU << 8, 8, 0x11111111, 0x22222222};
	queue_post(NV_VGPU_MSG_EVENT_UCODE_LIBOS_PRINT, lp, sizeof lp);
	static u8 big[7 * 4096];
	for (u32 i = 0; i < sizeof big; i++) big[i] = (u8)(i * 7);
	for (int i = 0; i < 9; i++)
		queue_post(0x100f /* PERF_BRIDGELESS_INFO_UPDATE */, big, 7 * 4096 - 80);
	if (fault_mode != 1)
		queue_post(NV_VGPU_MSG_EVENT_GSP_INIT_DONE, "", 0);
}

static void tick(void)
{
	if (R(0x110100) == 2) { /* FWSEC sur le GSP */
		if (!R(0x1fa828)) {
			R(0x1fa824) = 0x00ffe000, R(0x1fa828) = 0x00fff000, R(0x001438) = 0;
			printf("[FAUX GSP] FWSEC-FRTS : WPR2 posé\n");
		} else {
			R(0x001454) = 0;
			printf("[FAUX GSP] FWSEC-SB\n");
		}
		R(0x110040) = 0, R(0x110100) = 0x10;
	}
	if (R(0x840100) == 2) { /* SEC2 */
		if (gst == G_RUN && resume_pending) {
			resume_pending = 0;
			R(0x111240) = 1;
			printf("[FAUX SEC2] reprise (CORE_RESUME) ; libos dans les boîtes du GSP : %08x %08x\n", R(0x110040),
			       R(0x110044));
		} else if (R(0x840040) == 0xff && R(0x840044) == 0xff) {
			CHECK(gst == G_DOWN || fault_mode, "booter_unload avant le déchargement");
			R(0x1fa824) = 0, R(0x1fa828) = 0;
			printf("[FAUX SEC2] booter_unload : WPR2 levé\n");
		} else {
			sec2_load(R(0x840040) | (u64)R(0x840044) << 32);
			R(0x111240) = 1;
			gst = G_BOOTED;
		}
		R(0x840040) = 0, R(0x840100) = 0x10;
	}
	if (gst == G_BOOTED && (R(0x111240) & 1)) {
		gst = G_RUN;
		rm_start();
	}
	if ((gst == G_RUN || gst == G_DOWN) && fq_cmdq) {
		gsp_rx();
		gpu_tick();
		flush_posts();
	}
}

long sys_sleep(long ms)
{
	fake_ms += ms ? ms : 1;
	tick();
	return 0;
}

/* ---- après coup : la réception d'un message qui tourne, puis d'un grand message en deux éléments
 * (CONTINUATION_RECORD) qui tourne aussi, appelée directement */
static void test_wrap(void)
{
	printf("---- essai direct : messages qui tournent et suite (CONTINUATION_RECORD)\n");
	*msgq.rptr = 58, mtx()->writePtr = 58;
	pq_n = pq_i = 0;
	static u8 pat[0x30000];
	for (u32 i = 0; i < sizeof pat; i++) pat[i] = (u8)(i * 13 + (i >> 8));
	/* 1 : 6 pages, de 58 à 63 -> 0 */
	u32 len1 = 6 * 4096 - 80 - 100;
	struct pend p1 = {0x100f, len1, 0, pat, 0};
	post_now(&p1);
	struct pend p0 = {0x1234, 0, 0, pat, 0};
	(void)p0;
	struct nvfw_gsp_rpc *rep = 0;
	int r = msg_recv(0x100f, 32 + len1, &rep, 1000);
	CHECK(r == 0 && rep && rep->length == 32 + len1 && !memcmp(rep->data, pat, len1), "message qui tourne");
	free(rep);
	/* 2 : 16 pages (le maximum) puis une suite de 6 pages, qui tourne */
	u32 max_rpc = GSP_MSG_MAX_SIZE - 48, d1 = max_rpc - 32, d2 = 5 * 4096;
	struct pend a = {0x100f, d1, 0, pat, 0}, c = {NV_VGPU_MSG_FUNCTION_CONTINUATION_RECORD, d2, 0, pat + d1, 0};
	printf("[essai] lecture %u écriture %u ; grand message %u + %u octets\n", *msgq.rptr, mtx()->writePtr, d1, d2);
	*msgq.rptr = 45, mtx()->writePtr = 45;
	post_now(&a);
	post_now(&c);
	rep = 0;
	r = msg_recv(0x100f, 32 + d1 + d2, &rep, 1000);
	CHECK(r == 0 && rep && rep->length == 32 + d1 + d2 && !memcmp(rep->data, pat, d1 + d2),
	      "grand message en deux éléments (r %d)", r);
	if (rep && memcmp(rep->data, pat, d1 + d2)) {
		u32 i = 0;
		while (rep->data[i] == pat[i]) i++;
		printf("[essai] première différence à %u\n", i);
	}
	free(rep);
	CHECK(*msgq.rptr == mtx()->writePtr, "tout lu (%u / %u)", *msgq.rptr, mtx()->writePtr);
}

int main(int argc, char **argv)
{
	bar0 = calloc(1, 16 << 20);
	FILE *f = fopen(argv[1], "rb");
	if (!f || fread(bar0 + 0x300000, 1, 1 << 20, f) < 1024) return 2;
	fclose(f);
	const char *cmd = argc > 2 ? argv[2] : "gsp";
	fault_mode = argc > 3 ? atoi(argv[3]) : 0;
	fvram = calloc(1, FVRAM_SIZE);
	R(0) = 0x167000a1, R(0x100ce0) = 0x207, R(0x625f04) = 1;
	R(0x110100) = 0x10, R(0x110108) = 0x40420100, R(0x840100) = 0x10, R(0x840108) = 0x40420100;
	R(0x118128) = 1, R(0x118234) = 0xff, R(0x1180f8) = 0x04000000;
	if (fault_mode == 3) R(0x1fa824) = 0xffe000, R(0x1fa828) = 0xfff000;
	/* l'image ELF, pour vérifier la table radix3 */
	char q[512];
	snprintf(q, sizeof q, "%s%s", getenv("ROOT"), FW_GSP);
	FILE *g = fopen(q, "rb");
	if (g) {
		fseek(g, 0x40, SEEK_SET);
		elf_img_len = 0x16a3350;
		elf_img = malloc(elf_img_len);
		if (fread(elf_img, 1, elf_img_len, g) != elf_img_len) return 3;
		fclose(g);
	}
	char *av[8] = {"nvgpu", (char *)cmd, 0};
	int ac = 2;
	for (int i = 4; i < argc && ac < 7; i++)
		av[ac++] = argv[i];
	av[ac] = 0;
	int r = nvgpu_main(ac, av);
	printf("---- rc %d\n", r);
	if (!strcmp(cmd, "gsp")) {
		printf("registres du séquenceur : 0x1700 = %08x, 0x1704 = %08x\n", R(0x1700), R(0x1704));
		CHECK(R(0x1700) == 0x12345678 && R(0x1704) == 0x1200, "séquenceur");
		CHECK(fw_frts.img && get32(fw_frts.img + fw_frts.dmem_off + 0x360 + 0x2c) == 0x15, "FRTS init_cmd");
		CHECK(fw_sb.img && get32(fw_sb.img + fw_sb.dmem_off + 0x360 + 0x2c) == 0x19, "SB init_cmd");
		if (fw_sb.img) {
			printf("FWSEC-SB : commande :");
			for (int i = 0; i < 11; i++) printf(" %08x", get32(fw_sb.img + fw_sb.dmem_off + 0x3b0 + 4 * i));
			printf("\nFWSEC-FRTS : commande :");
			for (int i = 0; i < 11; i++) printf(" %08x", get32(fw_frts.img + fw_frts.dmem_off + 0x3b0 + 4 * i));
			printf("\n");
		}
		if (bt_load.img) printf("booter_load : signature à +%x : %08x %08x %08x %08x\n", bt_load.sig_base_img,
		       get32(bt_load.img + bt_load.sig_base_img), get32(bt_load.img + bt_load.sig_base_img + 4),
		       get32(bt_load.img + bt_load.sig_base_img + 8), get32(bt_load.img + bt_load.sig_base_img + 12));
		if (fq_msgq && !fault_mode)
			test_wrap();
	}
	if (!strcmp(cmd, "copy"))
		copy_final_checks(r);
	(void)quiet_dump;
	printf("---- %d vérifications, %d fautes ; tee %u octets\n", checks, faults, tee_len);
	return faults ? 1 : 0;
}
