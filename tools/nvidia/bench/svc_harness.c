/* svc_harness.c (d'après copy_harness.c) : le service de l'étape 4 (svc.h) et son client d'essai (test.h) dans le même
 * process, contre le faux GSP-RM de copy_harness.c et un faux GPU à plusieurs canaux (fake_gpu2.h).
 * ./svch vbios.rom [mode]   (ROOT : la racine des micrologiciels) ; modes : 0 tout va bien (deux clients l'un après
 * l'autre, puis un client qui finit au milieu de ses lots), 20 RC sur le canal GR, 21 canal GR bloqué (délai),
 * 23 contexte doré refusé, 24 la copie physique ne fait rien (PRAMIN), 25 une faute de la MMU, 26 canal GR refusé.
 * (copy_harness.c, d'après gsp_harness.c) : nvgpu.c (probe, frts, gsp, copy) contre une fausse BAR0 (le vrai VBIOS) et un faux GSP-RM qui lit la
 * file de commandes (vérifie les sommes), écrit des messages (séquenceur, erreur, grands messages qui tournent,
 * INIT_DONE, réponses), et un faux SEC2 qui vérifie GspFwWprMeta et la table radix3 contre le fichier ELF.
 *   ./gsp_harness vbios.rom [frts|gsp] [faute]   (ROOT : la racine des micrologiciels) */
static void harness_pramin(unsigned long base);
#define PRAMIN_HOOK(base) harness_pramin(base)
static void wr_hook(unsigned int off, unsigned int v);
#define WR_HOOK(off, v) wr_hook(off, v)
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

#include "fake_gpu2.h"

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

/* ---- l'appel d'un client : le service tourne dans le même fil (svc_dispatch), une réponse différée attend en
 * faisant tourner le faux GPU et le tour du second fil (svc_step) */
static long fake_call(u64 *m)
{
	const int saved = cur_pid;
	MSG32(m, 44) = (u32)cur_pid;
	const long req = ++fake_req;
	cur_pid = SVC_PID;
	long r = svc_dispatch(req, m);
	if (r == NVG_DEFER) {
		const long t0 = fake_ms;
		while (reply_req != req) {
			fake_ms++;
			tick();
			svc_step();
			if (fake_ms - t0 > 60000) {
				CHECK(0, "pas de réponse différée en 60 s (op %lu)", (unsigned long)m[0]);
				break;
			}
		}
		memcpy(m, reply_msg, 48);
	} else if (r != 2)
		m[0] = (u64)r;
	cur_pid = saved;
	return 0;
}

static long call(u64 op, u64 a, u64 b, u64 c, u64 d, const void *data, u32 len, u64 *out)
{
	return tcall(op, a, b, c, d, data, len, out, 0, 0);
}

/* mode 25 : des commandes à une adresse que rien ne lie (la faute de la MMU arrive au client) ; mode 22 : un client
 * qui finit au milieu de ses lots */
static void mini_client(int die)
{
	u64 o[4];
	cur_pid = CLI_PID + 1 + die;
	tchan = korin_sys2(SYS_SVC_OPEN, "nvgpu", 0);
	struct nvg_info in;
	tcall(NVG_OP_INFO, 0, 0, 0, 0, 0, 0, 0, &in, sizeof in);
	CHECK(call(NVG_OP_DEV_CREATE, 0, 0, 0, 0, 0, 0, o) == 0, "mini : DEV_CREATE");
	const u64 dev = o[0];
	const long buf = korin_sys1(SYS_BUF_CREATE, 0x100000);
	korin_sys2(SYS_BUF_GRANT, buf, in.pid);
	u8 *cpu = (u8 *)korin_sys1(SYS_BUF_MAP, buf);
	CHECK(call(NVG_OP_CHUNK, (u64)buf, 0, 0, 0, 0, 0, o) == 0, "mini : CHUNK");
	CHECK(call(NVG_OP_VRAM_ALLOC, dev, 0x200000, 0, 0, 0, 0, o) == 0, "mini : VRAM_ALLOC");
	const u64 mem = o[0];
	struct nvg_bind b[2] = {{0x10000000, 0x100000, NVG_BIND_GART, (u32)buf, 0, 0, 0},
				{0x20000000, 0x200000, NVG_BIND_VRAM, (u32)mem, 0, 0, 0}};
	CHECK(call(NVG_OP_BIND, dev, 2, 0, 0, b, sizeof b, 0) == 0, "mini : BIND");
	CHECK(call(NVG_OP_CTX_CREATE, dev, NVG_ENGINE_ALL, (u64)buf, 0x80000, 0, 0, o) == 0, "mini : CTX_CREATE");
	const u64 ctx = o[0];
	volatile struct nvg_fence *f = (volatile struct nvg_fence *)(cpu + 0x80000);
	struct tpush t = {(u32 *)cpu, 0x10000000, 0, 0x1000, 0};
	tp_1(&t, 1, NVC46F_SET_OBJECT, TURING_COMPUTE_A);
	const u32 c0[4] = {0, die ? 0x10000100u : 0x77770000u, 0x11111111u, 1u << 28}; /* (25 : une adresse sans liaison) */
	tp_m(&t, 1, 0x1b00, 4, c0);
	struct nvg_exec e = tp_take(&t);
	CHECK(call(NVG_OP_EXEC, ctx, 1, 0, 0, &e, sizeof e, o) == 0, "mini : EXEC");
	const u64 v = o[0];
	if (die) {
		/* la fin du process, au milieu : l'avis du noyau (pid 0 en +44) */
		const int live0 = fbuf[buf].map_svc;
		static u64 m[64];
		memset(m, 0, sizeof m);
		m[0] = SVC_OP_END;
		m[1] = (u64)cur_pid;
		cur_pid = SVC_PID;
		CHECK(svc_dispatch(0, m) == 2, "avis de fin");
		CHECK(live0 && !fbuf[buf].map_svc, "le service a rendu le morceau du client fini");
		int left = 0;
		for (int i = 0; i < 96; i++)
			left += fch[i].live && fch[i].client == devs[dev & 0xffff].rm.client.handle;
		CHECK(!left && !devs[dev & 0xffff].used, "client fini : son canal et son appareil libérés");
		cur_pid = CLI_PID + 1 + die;
		korin_sys1(SYS_BUF_FREE, buf);
		printf("---- client fini au milieu : rendu\n");
	} else {
		long r = call(NVG_OP_WAIT, ctx, v, 2000, 0, 0, 0, o);
		CHECK(r == E_IO && (o[1] >> 16) && f->lost == o[1], "faute : WAIT rend E_IO et la raison (%ld, %#lx, %#x)", r,
		      (unsigned long)o[1], f->lost);
		CHECK(call(NVG_OP_EXEC, ctx, 1, 0, 0, &e, sizeof e, o) == E_IO, "faute : EXEC refusé sur un contexte perdu");
		CHECK(call(NVG_OP_CTX_DESTROY, ctx, 0, 0, 0, 0, 0, 0) == 0, "faute : CTX_DESTROY");
		CHECK(call(NVG_OP_VRAM_FREE, dev, mem, 0, 0, 0, 0, 0) == 0, "faute : VRAM_FREE");
		CHECK(call(NVG_OP_CHUNK_FREE, (u64)buf, 0, 0, 0, 0, 0, 0) == 0, "faute : CHUNK_FREE");
		CHECK(call(NVG_OP_DEV_DESTROY, dev, 0, 0, 0, 0, 0, 0) == 0, "faute : DEV_DESTROY");
		korin_sys1(SYS_BUF_FREE, buf);
		printf("---- faute de la MMU : rendue au client\n");
	}
	cur_pid = SVC_PID;
}

/* l'allocateur de plages et les tables, contre un modèle */
static void unit_tests(void)
{
	struct ralloc r;
	memset(&r, 0, sizeof r);
	ra_add(&r, 0x10000, 0x100000);
	u64 a[64], sz[64];
	u32 x = 1;
	int n = 0, bad = 0;
	for (int it = 0; it < 4000; it++) {
		x = x * 1103515245u + 12345u;
		if (n < 64 && (x >> 16) % 3) {
			sz[n] = ((x >> 8) % 16 + 1) * 0x1000;
			a[n] = ra_alloc(&r, sz[n], 1ull << ((x >> 4) % 6 + 12));
			if (a[n] == ~0ull)
				continue;
			for (int k = 0; k < n; k++)
				bad += a[n] < a[k] + sz[k] && a[k] < a[n] + sz[n];
			bad += a[n] < 0x10000 || a[n] + sz[n] > 0x110000;
			n++;
		} else if (n) {
			const int k = (int)((x >> 3) % (u32)n);
			ra_put(&r, a[k], sz[k]);
			a[k] = a[n - 1], sz[k] = sz[n - 1];
			n--;
		}
	}
	while (n--)
		ra_put(&r, a[n], sz[n]);
	CHECK(!bad && r.used == 0 && r.n == 1 && r.f[0].a == 0x10000 && r.f[0].s == 0x100000, "ra : %d recouvrements, %lu pris, %u étendues",
	      bad, (unsigned long)r.used, r.n);
	ra_fini(&r);
	printf("---- allocateur de plages : %d fautes\n", bad);
	/* les tables : des projections au hasard, relues par la fausse MMU et par la copie en RAM, contre un modèle */
	mmio = bar0;
	memset(&vram, 0, sizeof vram);
	ra_add(&vram, 0x1000000, 0x2000000);
	struct pgt g;
	CHECK(pgt_init(&g, "essai") == 0, "pgt_init");
	static u64 model[4096]; /* PTE attendue de la page k de [base, base + 16 Mo) */
	const u64 base = 0x7ffe000000ull; /* (à cheval sur des PD1 et des PD0) */
	memset(model, 0, sizeof model);
	int mbad = 0;
	for (int it = 0; it < 300; it++) {
		x = x * 1103515245u + 12345u;
		const u32 k = (x >> 8) % 4000, n = (x >> 20) % 64 + 1;
		if (k + n > 4096)
			continue;
		if ((x >> 4) & 1) {
			const u64 pa = 0x200000000ull + (u64)((x >> 12) % 256) * 0x10000;
			const u32 fl = (x >> 5) & 1 ? PGT_SYS : 0;
			CHECK(pgt_map(&g, base + (u64)k * 0x1000, pa, (u64)n * 0x1000, fl, 0) == 0, "pgt_map");
			for (u32 i = 0; i < n; i++)
				model[k + i] = pgt_pte(pa + i * 0x1000ull, fl, 0);
		} else {
			pgt_unmap(&g, base + (u64)k * 0x1000, (u64)n * 0x1000);
			for (u32 i = 0; i < n; i++)
				model[k + i] = 0;
		}
	}
	/* une plage physique retirée partout (une mémoire rendue) : projetée deux fois, plus ce que le hasard a mis */
	const u64 rp = 0x200000000ull + 40 * 0x10000;
	CHECK(pgt_map(&g, base + 100 * 0x1000ull, rp + 0x8000, 0x10000, 0, 0) == 0, "pgt_map");
	CHECK(pgt_map(&g, base + 3000 * 0x1000ull, rp, 0x4000, 0, 0) == 0, "pgt_map");
	for (u32 i = 0; i < 16; i++)
		model[100 + i] = pgt_pte(rp + 0x8000 + i * 0x1000ull, 0, 0);
	for (u32 i = 0; i < 4; i++)
		model[3000 + i] = pgt_pte(rp + i * 0x1000ull, 0, 0);
	u64 removed = pgt_unmap_phys(&g, rp, 0x40000, 0), expect = 0;
	for (int i = 0; i < 4096; i++) {
		int sys;
		const u64 a = pgt_pte_addr(model[i], &sys);
		if (model[i] && !sys && a >= rp && a < rp + 0x40000) {
			model[i] = 0;
			expect++;
		}
	}
	win_out();
	u64 nvalid = 0;
	for (int i = 0; i < 4096; i++) {
		u64 e = 0;
		const int w = walk_pdb(g.root.addr, base + (u64)i * 0x1000, &e);
		const u64 hw = w < 0 ? 0 : e;
		mbad += hw != model[i] || pgt_lookup(&g, base + (u64)i * 0x1000) != model[i];
		nvalid += model[i] != 0;
	}
	CHECK(!mbad && removed == expect && g.ptes == nvalid, "tables : %d écarts, %lu retirées (%lu attendues), %lu PTE (%lu)",
	      mbad, (unsigned long)removed, (unsigned long)expect, (unsigned long)g.ptes, (unsigned long)nvalid);
	pgt_fini(&g);
	CHECK(vram.used == 0, "tables rendues");
	ra_fini(&vram);
	mmio = 0;
	hw_win = ~0ul;
	printf("---- tables : %d écarts sur 4096 pages (%lu valides, %lu retirées par adresse physique), %u tables\n", mbad,
	       (unsigned long)nvalid, (unsigned long)removed, g.tables);
}

int main(int argc, char **argv)
{
	bar0 = calloc(1, 16 << 20);
	FILE *f = fopen(argv[1], "rb");
	if (!f || fread(bar0 + 0x300000, 1, 1 << 20, f) < 1024) return 2;
	fclose(f);
	fault_mode = argc > 2 ? atoi(argv[2]) : 0;
	fvram = calloc(1, FVRAM_SIZE);
	R(0) = 0x167000a1, R(0x100ce0) = 0x207, R(0x625f04) = 1;
	R(0x110100) = 0x10, R(0x110108) = 0x40420100, R(0x840100) = 0x10, R(0x840108) = 0x40420100;
	R(0x118128) = 1, R(0x118234) = 0xff, R(0x1180f8) = 0x04000000;
	R(0x1700) = 0x12345678, R(0x100c10) = 0x00abcdef;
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
	unit_tests();
	tee_max = 2u << 20;
	tee = malloc(tee_max);
	cur_pid = SVC_PID;
	int up = serve_up(fault_mode == 21 ? 3000 : 20000);
	printf("---- serve_up : %d\n", up);
	int test_rc = -1;
	if (up == 0) {
		CHECK(golden_done && gr_ready, "contexte doré fait");
		CHECK(fault_mode == 24 ? !vram_zero_hook : vram_zero_hook != 0, "remise à zéro par la copie (mode %d)", fault_mode);
		const u64 vram0 = vram.used;
		cur_pid = CLI_PID;
		test_rc = test_client();
		printf("---- client 1 : %d (%d bonnes, %d fausses)\n", test_rc, tgood, tbad);
		if (fault_mode == 0 || fault_mode == 24) {
			CHECK(test_rc == 0 && tbad == 0, "le client d'essai réussit");
			tgood = tbad = 0;
			cur_pid = CLI_PID + 10;
			test_rc = test_client();
			CHECK(test_rc == 0 && tbad == 0, "un second client réussit aussi (numéros, VRAM, réserves repris)");
			printf("---- client 2 : %d\n", test_rc);
			mini_client(1);
		} else if (fault_mode == 25)
			mini_client(0);
		else
			CHECK(test_rc == 1, "le client d'essai voit l'échec (mode %d)", fault_mode);
		cur_pid = SVC_PID;
		CHECK(vram.used == vram0, "VRAM du service après les clients : %lu (au départ %lu)", (unsigned long)vram.used,
		      (unsigned long)vram0);
		/* nvgpu stop : refusé sans droits, accepté par sudo */
		cur_pid = CLI_PID;
		tchan = 5;
		char t[NVG_DATA_MAX + 1] = {0};
		CHECK(tcall(NVG_OP_STATUS, 0, 0, 0, 0, 0, 0, 0, t, NVG_DATA_MAX) == 0, "STATUS");
		printf("---- état : %s", t);
		fake_admin = 0;
		CHECK(tcall(NVG_OP_STOP, 0, 0, 0, 0, 0, 0, 0, 0, 0) == E_PERM && !S.stop, "STOP refusé sans droits");
		fake_admin = 1;
		CHECK(tcall(NVG_OP_STOP, 0, 0, 0, 0, 0, 0, 0, 0, 0) == 0 && S.stop, "STOP accepté (sudo)");
		cur_pid = SVC_PID;
		S.thread_done = 1;
		serve_loop();
	}
	int rc = serve_down(up < 0 ? -2 : up);
	printf("---- serve_down : %d\n", rc);
	win_out();
	int live = 0;
	for (int i = 0; i < nfo; i++)
		if (fo[i].live && !fo[i].internal) {
			live++;
			printf("[FAUX RM] encore là : %08x:%08x classe %#x\n", fo[i].client, fo[i].handle, fo[i].cls);
		}
	CHECK(!live, "%d objet(s) pas libéré(s)", live);
	CHECK(gst == G_DOWN && !R(0x1fa828), "GSP-RM pas arrêté ou WPR2 en place");
	CHECK(hw_win == ~0ul && R(0x1700) == 0x12345678, "fenêtre PRAMIN pas remise (%08x)", R(0x1700));
	CHECK(R(0x100c10) == 0x00abcdef, "page de vidage pas remise (%08x)", R(0x100c10));
	CHECK(fbuf_live() == 0, "%d tampon(s) partagé(s) pas rendu(s)", fbuf_live());
	CHECK(vram.used == 0, "VRAM pas rendue : %lu octets", (unsigned long)vram.used);
	CHECK(fault_mode == 23 ? rc == 1 : rc == 0, "rc %d", rc);
	printf("[FAUX] RM : %d allocations, %d commandes, %d libérations ; GPU : %u sonnettes, %u entrées GPFIFO, %u "
	       "LAUNCH_DMA (%u remises à zéro physiques), %u sémaphores (%u du GR), %u mots I2M, %u TLB, %u traductions "
	       "(%u fautes)\n", rm_allocs, rm_ctrls, rm_frees, doorbells, gp_done, launches, phys_fills, sems, gr_sems,
	       i2m_words, tlb_flushes, walks, walk_faults);
	printf("---- %d vérifications, %d fautes ; tee %u octets\n", checks, faults, tee_len);
	return faults ? 1 : 0;
}
