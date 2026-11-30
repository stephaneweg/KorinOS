/* fake_gpu2.h : inclus par svc_harness.c. Comme fake_gpu.h (étape 3), pour plusieurs clients RM, espaces
 * d'adressage et canaux : une fausse VRAM derrière PRAMIN, un faux RM (objets, commandes, libérations ; chaque
 * paramètre vérifié contre r535 : fifo.c, gr.c, vmm.c, ce.c), une fausse MMU (format ver2, décodé d'après
 * dev_mmu.h, pas repris du pilote), un faux hôte qui suit chaque canal sur sa sonnette, un faux moteur de copie
 * (adresses virtuelles et physiques, constante de REMAP), un faux moteur graphique (sémaphores de TURING_COMPUTE_A
 * et TURING_A, données en ligne de KEPLER_INLINE_TO_MEMORY_B), et le contrôle du contexte doré (r535_gr_oneinit :
 * l'ordre, l'espace non externe et COPY_SERVER_RESERVED_PDES, chaque entrée de PROMOTE_CTX relue dans les tables). */

#define FVRAM_SIZE (128ul << 20)
static u8 *fvram;
static unsigned long hw_win = ~0ul;

static void win_out(void)
{
	if (hw_win != ~0ul)
		memcpy(fvram + hw_win, bar0 + 0x700000, 1 << 20);
}

static void win_in(void)
{
	if (hw_win != ~0ul)
		memcpy(bar0 + 0x700000, fvram + hw_win, 1 << 20);
}

static void harness_pramin(unsigned long base)
{
	win_out();
	if (base == ~0ul) {
		hw_win = ~0ul;
		return;
	}
	CHECK(R(0x1700) == (u32)(base >> 16), "0x1700 = %08x pour la fenêtre %lx", R(0x1700), base);
	CHECK(base + (1 << 20) <= FVRAM_SIZE, "fenêtre PRAMIN %lx hors de la fausse VRAM", base);
	if (base + (1 << 20) > FVRAM_SIZE) {
		hw_win = ~0ul;
		return;
	}
	hw_win = base;
	win_in();
}

static u32 fv32(u64 a) { u32 v; memcpy(&v, fvram + a, 4); return v; }
static u64 fv64(u64 a) { u64 v; memcpy(&v, fvram + a, 8); return v; }
static void fw32(u64 a, u32 v) { memcpy(fvram + a, &v, 4); }
static void fw64(u64 a, u64 v) { memcpy(fvram + a, &v, 8); }

/* la mémoire derrière une ouverture de PTE : 0 VRAM, 2 et 3 la mémoire du PC */
static u8 *gpu_mem(int aper, u64 addr, u64 len)
{
	if (aper == 0)
		return addr + len <= FVRAM_SIZE ? fvram + addr : 0;
	if (aper == 2 || aper == 3)
		return p2v(addr, len);
	return 0;
}

/* ---- le faux RM */
struct fobj {
	u32 client, handle, parent, cls;
	int live, internal;
};
static struct fobj fo[2048];
static int nfo, rm_allocs, rm_ctrls, rm_frees;

static struct fobj *fo_find(u32 c, u32 h)
{
	for (int i = 0; i < nfo; i++)
		if (fo[i].client == c && fo[i].handle == h && fo[i].live)
			return &fo[i];
	return 0;
}

static void fo_internal(void)
{
	if (nfo)
		return;
	fo[nfo++] = (struct fobj){0xc2000005, 0xc2000005, 0xc2000005, 0, 1, 1};
	fo[nfo++] = (struct fobj){0xc2000005, 0xabcd0080, 0xc2000005, 0x80, 1, 1};
	fo[nfo++] = (struct fobj){0xc2000005, 0xabcd2080, 0xabcd0080, 0x2080, 1, 1};
}

struct fvas {
	int live, external, set, unset, rsvd;
	u32 client, handle;
	u64 pdb;
	u32 aper;
	u64 pd1;
};
#define RM_PD1_MARK ((0xf7bc0000ull >> 4) | 2)
static struct fvas fva[64];

struct fchan {
	int live, scheduled, bound, priv, golden, promoted, rung;
	u32 client, handle, chid, eng, entries, gp_get, token;
	struct fvas *vas;
	u64 inst, userd, gpfifo_va, mthdbuf;
	u32 subc[8];
	u32 ce_reg[0x800 / 4], gr_reg[0x2000 / 4], host_reg[0x100 / 4];
	u64 i2m_dst;
	u32 i2m_left;
	u32 execd; /* entrées GPFIFO exécutées */
	u64 cb_va[16];
	int ncb, dying; /* dying : un de ses objets déjà libéré (le canal finit) */
};
static struct fchan fch[96];
static int golden_seen, golden_done, golden_promoted;
static u64 golden_phys[16]; /* l'adresse de chaque tampon du doré, par bufferId */

#define FAKE_MTHDBUF 0x2000
#define FAKE_GR_RUNLIST 0
#define FAKE_CE_RUNLIST 8

static void rm_reply(u32 fn, const void *data, u32 len)
{
	queue_post(fn, data, len);
}

static struct fvas *fvas_find(u32 client, u32 handle)
{
	for (int i = 0; i < 64; i++)
		if (fva[i].live && fva[i].client == client && fva[i].handle == handle)
			return &fva[i];
	return 0;
}

static struct fchan *fch_find(u32 client, u32 handle)
{
	for (int i = 0; i < 96; i++)
		if (fch[i].live && fch[i].client == client && fch[i].handle == handle)
			return &fch[i];
	return 0;
}

/* la PDB d'un bloc d'instance (dev_ram.h) contre l'espace */
static void check_inst(u64 inst, const struct fvas *v)
{
	const u64 b = fv64(inst + 0x200);
	const u32 target = b & 3, vol = (b >> 2) & 1, ver2 = (b >> 10) & 1, big = (b >> 11) & 1;
	const u64 addr = b & ~0xfffull;
	CHECK(ver2 && big && target == 0 && !vol, "instance %lx : ver2 / 64 Ko / VRAM (%016lx)", (unsigned long)inst,
	      (unsigned long)b);
	CHECK(addr == v->pdb, "instance : PDB %lx, SET_PAGE_DIRECTORY %lx", (unsigned long)addr, (unsigned long)v->pdb);
	CHECK(fv64(inst + 0x208) == 0x1ffffffffffffull, "instance : limite");
	CHECK(fv32(inst + 0x2a0) == (u32)b && fv32(inst + 0x2a4) == (u32)(b >> 32), "sous-contexte 0");
	int bad = 0;
	for (int i = 1; i < 64; i++)
		if (fv32(inst + 0x2a0 + i * 16) != 1 || fv32(inst + 0x2a4 + i * 16) != 1 || fv32(inst + 0x2a8 + i * 16))
			bad++;
	CHECK(!bad && fv32(inst + 0x298) == 1 && fv32(inst + 0x29c) == 0 && fv32(inst + 0x21c) == 0,
	      "sous-contextes 1..63 / masque");
	CHECK(fv32(inst + 0x000) == 0 && fv32(inst + 0x100) == 0 && fv32(inst + 0xffc) == 0, "instance pas à zéro");
}

/* ---- la fausse MMU */
static u32 walks, walk_faults;

/* la PTE de va dans l'espace dont la PD3 est à pdb (en VRAM) -> 0, -1 ; *pte : la PTE */
static int walk_pdb(u64 pdb, u64 va, u64 *pte)
{
	walks++;
	u64 t = pdb;
	int ap = 0;
	static const int sh[4] = {47, 38, 29, 21};
	static const u32 msk[4] = {3, 511, 511, 255};
	for (int l = 0; l < 4; l++) {
		const u32 idx = (u32)(va >> sh[l]) & msk[l];
		u8 *m = gpu_mem(ap, t + idx * (l == 3 ? 16 : 8), l == 3 ? 16 : 8);
		if (!m)
			return -1;
		u64 e;
		memcpy(&e, m + (l == 3 ? 8 : 0), 8);
		if (l == 3) {
			u64 bigp;
			memcpy(&bigp, m, 8);
			CHECK(!((bigp >> 1) & 3), "PD0[%u] : table de grandes pages inattendue", idx);
		}
		const int pap = (int)(e >> 1) & 3;
		if (!pap || (e & 1) || (e & 0xf0)) {
			if (pap)
				CHECK(0, "PDE niveau %d : bits inattendus %016lx", l, (unsigned long)e);
			return -1;
		}
		CHECK(pap == 1, "PDE niveau %d hors de la VRAM (les tables du service sont en VRAM)", l);
		ap = 0;
		t = ((e >> 8) << 12) & 0x003fffffffffffffull;
	}
	u8 *m = gpu_mem(0, t + ((va >> 12) & 511) * 8, 8);
	if (!m)
		return -1;
	memcpy(pte, m, 8);
	return *pte & 1 ? 0 : -1;
}

/* accès du GPU depuis un canal (pas privilégié : une PTE PRIV y fait une faute ; RO : faute en écriture) */
static int vcopy(struct fchan *c, u64 va, u8 *buf, u32 len, int write)
{
	const u64 pdb = c->vas->pdb;
	while (len) {
		u64 e;
		if (walk_pdb(pdb, va, &e) < 0) {
			walk_faults++;
			printf("[FAUX GPU] faute MMU (canal %u) à %lx (%s)\n", c->chid, (unsigned long)va,
			       write ? "écriture" : "lecture");
			return -1;
		}
		if ((e >> 5) & 1) {
			walk_faults++;
			printf("[FAUX GPU] faute MMU (canal %u) à %lx : page privilégiée\n", c->chid, (unsigned long)va);
			return -1;
		}
		if (write && ((e >> 6) & 1)) {
			walk_faults++;
			printf("[FAUX GPU] faute MMU (canal %u) à %lx : écriture en lecture seule\n", c->chid, (unsigned long)va);
			return -1;
		}
		const int aper = (int)(e >> 1) & 3;
		CHECK(aper != 1, "PTE : ouverture pair");
		if (aper)
			CHECK((e >> 3) & 1, "PTE de la mémoire du PC sans VOL");
		CHECK(!aper || !(e >> 56), "PTE de la mémoire du PC avec une sorte");
		const u64 pa = (((e >> 8) << 12) & 0x003fffffffffffffull) | (va & 0xfff);
		u32 n = 0x1000 - (u32)(va & 0xfff);
		if (n > len)
			n = len;
		u8 *m = gpu_mem(aper, pa, n);
		if (!m) {
			printf("[FAUX GPU] %lx -> %d:%lx hors mémoire\n", (unsigned long)va, aper, (unsigned long)pa);
			walk_faults++;
			return -1;
		}
		if (write)
			memcpy(m, buf, n);
		else
			memcpy(buf, m, n);
		va += n, buf += n, len -= n;
	}
	return 0;
}

/* ---- les tampons de contexte que le faux RM annonce (INTERNAL_STATIC_KGR_GET_CONTEXT_BUFFERS_INFO, moteur 0) */
static const u32 fake_ctxsz[0x19] = {[0x00] = 0x29000, [0x0a] = 0x6000, [0x0d] = 0x80000, [0x10] = 0x8000,
				     [0x11] = 0x40000, [0x13] = 0x1a0000, [0x14] = 0x10000, [0x17] = 0x10000,
				     [0x18] = 0x3000};
/* ce que r535_gr_get_ctxbuf_info en fait, recalculé ici : par bufferId, la taille, l'alignement des adresses, ... */
static const struct { u32 eid, id; int global, init, ro; } fake_map[] = {
	{0x00, 0, 0, 1, 0}, {0x10, 2, 0, 1, 0}, {0x11, 3, 1, 0, 0}, {0x0d, 4, 1, 0, 0},
	{0x13, 5, 1, 0, 0}, {0x14, 6, 1, 0, 0}, {0x17, 9, 1, 1, 0}, {0x18, 10, 1, 1, 1}, {0x18, 11, 1, 1, 1}};

static int fake_buf(u32 id, u32 *size, u32 *align, int *global, int *init, int *ro)
{
	for (u32 i = 0; i < sizeof fake_map / sizeof fake_map[0]; i++)
		if (fake_map[i].id == id) {
			u32 s = fake_ctxsz[fake_map[i].eid];
			if (id == 0)
				s = ((s + 0xfff) & ~0xfffu) + 64 * 0x1000;
			u32 page = s >= 1u << 21 ? 21 : s >= 1u << 16 ? 16 : 12, al = page;
			if (id == 5) {
				al = 0;
				while ((1u << al) < s)
					al++;
			}
			*size = s, *align = al, *global = fake_map[i].global, *init = fake_map[i].init, *ro = fake_map[i].ro;
			return 0;
		}
	return -1;
}

/* une entrée de PROMOTE_CTX relue dans les tables du canal */
static void check_promote(struct fchan *ch, const NV2080_CTRL_GPU_PROMOTE_CTX_BUFFER_ENTRY *e, int golden, u32 *seen)
{
	u32 size, align;
	int global, init, ro;
	CHECK(fake_buf(e->bufferId, &size, &align, &global, &init, &ro) == 0, "PROMOTE : tampon %u inconnu", e->bufferId);
	if (fake_buf(e->bufferId, &size, &align, &global, &init, &ro) < 0)
		return;
	*seen |= 1u << e->bufferId;
	const int alloc = golden || !global;
	CHECK(e->bInitialize == (init && alloc), "PROMOTE %u : bInitialize %u", e->bufferId, e->bInitialize);
	CHECK(e->bNonmapped == (golden && e->bufferId == 10), "PROMOTE %u : bNonmapped %u", e->bufferId, e->bNonmapped);
	CHECK(golden || e->bufferId != 11, "PROMOTE : UNRESTRICTED_PRIV_ACCESS_MAP pour un canal ordinaire");
	if (e->bInitialize)
		CHECK(e->size == size && e->physAttr == 4 && e->gpuPhysAddr && !(e->gpuPhysAddr & ((1ull << (size >= 1u << 21 ? 21 : size >= 1u << 16 ? 16 : 12)) - 1)),
		      "PROMOTE %u : taille %#lx (%#x), attribut %u, adresse %lx", e->bufferId, (unsigned long)e->size, size,
		      e->physAttr, (unsigned long)e->gpuPhysAddr);
	else
		CHECK(!e->size && !e->physAttr && !e->gpuPhysAddr, "PROMOTE %u : adresse physique sans init", e->bufferId);
	if (e->bNonmapped) {
		CHECK(!e->gpuVirtAddr, "PROMOTE %u : adresse virtuelle d'un tampon pas projeté", e->bufferId);
		if (golden)
			golden_phys[e->bufferId] = e->gpuPhysAddr;
		return;
	}
	CHECK(e->gpuVirtAddr && !(e->gpuVirtAddr & ((1ull << align) - 1)), "PROMOTE %u : adresse %lx pas alignée sur 2^%u",
	      e->bufferId, (unsigned long)e->gpuVirtAddr, align);
	if (golden)
		CHECK(e->gpuVirtAddr + size <= 0x100000000ull || e->gpuVirtAddr >= 0x120000000ull,
		      "PROMOTE %u : dans la plage de RM", e->bufferId);
	u64 first = ~0ull;
	int bad = 0;
	for (u64 o = 0; o < size; o += 0x1000) {
		u64 pte;
		if (walk_pdb(ch->vas->pdb, e->gpuVirtAddr + o, &pte) < 0) {
			bad++;
			break;
		}
		const u64 pa = ((pte >> 8) << 12) & 0x003fffffffffffffull;
		if (first == ~0ull)
			first = pa;
		if (pa != first + o || ((pte >> 1) & 3) || !((pte >> 5) & 1) || ((pte >> 6) & 1) != (u64)ro || (pte >> 56))
			bad++;
	}
	CHECK(!bad, "PROMOTE %u : %lx + %#x mal projeté (PRIV, RO %d, contigu, en VRAM)", e->bufferId,
	      (unsigned long)e->gpuVirtAddr, size, ro);
	if (e->bInitialize) {
		CHECK(first == e->gpuPhysAddr, "PROMOTE %u : projeté sur %lx, annoncé %lx", e->bufferId, (unsigned long)first,
		      (unsigned long)e->gpuPhysAddr);
		int nz = 0;
		for (u64 o = 0; o < size; o += 4)
			nz += fv32(first + o) != 0;
		CHECK(!nz, "PROMOTE %u : tampon pas à zéro (%d mots)", e->bufferId, nz);
	}
	if (ch->ncb < 16)
		ch->cb_va[ch->ncb++] = e->gpuVirtAddr;
	if (golden)
		golden_phys[e->bufferId] = first;
	else if (global)
		CHECK(first == golden_phys[e->bufferId], "PROMOTE %u : un global qui n'est pas celui du doré (%lx / %lx)",
		      e->bufferId, (unsigned long)first, (unsigned long)golden_phys[e->bufferId]);
}

static void rm_fake_alloc(struct nvfw_gsp_rpc *rpc)
{
	fo_internal();
	rm_allocs++;
	rpc_gsp_rm_alloc_v03_00 *a = (void *)rpc->data;
	const u32 psz = a->paramsSize;
	CHECK(rpc->length == 32 + sizeof(*a) + psz, "RM_ALLOC : longueur %u pour %u octets", rpc->length, psz);
	CHECK(a->status == 0 && a->flags == 0, "RM_ALLOC : statut/drapeaux");
	u32 status = 0;
	struct fobj *par = a->hClass == NV01_ROOT ? 0 : fo_find(a->hClient, a->hParent);
	switch (a->hClass) {
	case NV01_ROOT: {
		NV0000_ALLOC_PARAMETERS *p = (void *)a->params;
		CHECK(a->hClient == a->hParent && a->hParent == a->hObject && (a->hObject >> 16) == 0xc1d0, "NV01_ROOT : poignées");
		CHECK(psz == 108 && p->hClient == a->hObject && p->processID == ~0u && !p->processName[0], "NV01_ROOT : params");
		break;
	}
	case NV01_DEVICE_0: {
		NV0080_ALLOC_PARAMETERS *p = (void *)a->params;
		CHECK(par && par->cls == NV01_ROOT, "appareil : parent");
		CHECK(psz == 56 && p->hClientShare == a->hClient && !p->deviceId && !p->flags && !p->vaSpaceSize, "appareil : params");
		break;
	}
	case NV20_SUBDEVICE_0:
		CHECK(par && par->cls == NV01_DEVICE_0, "sous-appareil : parent");
		CHECK(psz == 4 && !*(u32 *)a->params, "sous-appareil : params");
		break;
	case FERMI_VASPACE_A: {
		NV_VASPACE_ALLOCATION_PARAMETERS *p = (void *)a->params;
		CHECK(par && par->cls == NV01_DEVICE_0, "vaspace : parent");
		CHECK(psz == 48 && p->index == 0 && (p->flags == 8 || p->flags == 0) && !p->vaSize && !p->vaBase && !p->bigPageSize,
		      "vaspace : params (index %u, drapeaux %#x)", p->index, p->flags);
		CHECK(!fvas_find(a->hClient, a->hObject), "vaspace : deux fois");
		for (int i = 0; i < 64; i++)
			if (!fva[i].live) {
				fva[i] = (struct fvas){1, p->flags == 8, 0, 0, 0, a->hClient, a->hObject, 0, 0, 0};
				break;
			}
		if (!p->flags)
			CHECK(!golden_seen, "un espace non externe hors du contexte doré");
		break;
	}
	case TURING_CHANNEL_GPFIFO_A: {
		NV_CHANNEL_ALLOC_PARAMS *p = (void *)a->params;
		CHECK(par && par->cls == NV01_DEVICE_0, "canal : parent");
		CHECK(psz == 360, "canal : taille %u", psz);
		const u32 chid = a->hObject & 0xffff;
		CHECK(a->hObject == (0xf1f00000 | chid) && chid < 2048, "canal : poignée");
		const int priv = (p->flags >> 5) & 1;
		const u32 flags = (priv ? 0x200020u : 0x200000u) | (chid % 8) << 8 | (chid / 8) << 12;
		CHECK(p->flags == flags, "canal : drapeaux %08x au lieu de %08x", p->flags, flags);
		CHECK(p->internalFlags == (priv ? 0x15u : 0x14u), "canal : internalFlags %#x (priv %d)", p->internalFlags, priv);
		struct fvas *v = fvas_find(a->hClient, p->hVASpace);
		CHECK(v && fo_find(a->hClient, p->hVASpace), "canal : hVASpace");
		if (!v) {
			status = 0x1f;
			break;
		}
		CHECK(v->external ? v->set : v->rsvd, "canal : espace sans PDB (SET_PAGE_DIRECTORY ou COPY_SERVER_RESERVED_PDES)");
		const int golden = !v->external;
		CHECK(p->engineType == 1 || (p->engineType >= 9 && p->engineType <= 0x12), "canal : moteur %#x", p->engineType);
		CHECK(golden ? (p->engineType == 1 && priv && p->gpFifoOffset == 0 && p->gpFifoEntries == 512 &&
				p->userdMem.base == p->instanceMem.base + 0x1000)
			     : p->gpFifoEntries == 1024 && p->gpFifoOffset >= (1ull << 39) && p->gpFifoOffset < (1ull << 40),
		      "canal : GPFIFO %lx / %u (doré %d)", (unsigned long)p->gpFifoOffset, p->gpFifoEntries, golden);
		CHECK(p->instanceMem.size == 0x1000 && p->instanceMem.addressSpace == 2 && p->instanceMem.cacheAttrib == 1 &&
		      !(p->instanceMem.base & 0xfff) && p->instanceMem.base + 0x1000 <= FVRAM_SIZE, "canal : instanceMem");
		CHECK(p->userdMem.size == 0x200 && p->userdMem.addressSpace == 2 && p->userdMem.cacheAttrib == 1 &&
		      !(p->userdMem.base & 0x1ff), "canal : userdMem");
		CHECK(p->ramfcMem.base == p->instanceMem.base && p->ramfcMem.size == 0x200 && p->ramfcMem.addressSpace == 2 &&
		      p->ramfcMem.cacheAttrib == 1, "canal : ramfcMem");
		CHECK(p->mthdbufMem.size == FAKE_MTHDBUF && p->mthdbufMem.addressSpace == 1 && !p->mthdbufMem.cacheAttrib &&
		      p2v(p->mthdbufMem.base, FAKE_MTHDBUF), "canal : mthdbufMem");
		const u8 *z = (const u8 *)p;
		int nz = 0;
		for (u32 o = offsetof(NV_CHANNEL_ALLOC_PARAMS, errorNotifierMem); o < sizeof *p; o++)
			nz += z[o] != 0;
		nz += p->hObjectError || p->hObjectBuffer || p->hContextShare || p->hUserdMemory[0] || p->userdOffset[0] ||
		      p->cid || p->subDeviceId || p->hObjectEccError || p->hPhysChannelGroup;
		CHECK(!nz, "canal : %d champs non nuls inattendus", nz);
		for (int i = 0; i < 96; i++)
			CHECK(!fch[i].live || fch[i].chid != chid, "canal : numéro %u déjà pris", chid);
		win_out();
		if (golden) {
			int nzi = 0;
			for (u32 o = 0; o < 0x12000; o += 4)
				nzi += fv32(p->instanceMem.base + o) != 0;
			CHECK(!nzi, "canal doré : instance pas à zéro (0x12000 octets)");
			CHECK(!golden_seen, "deux canaux dorés");
			golden_seen = 1;
			/* RM écrit la PDB de l'espace non externe (levels[0]) dans l'instance */
			const u64 pdb = v->pdb | (1ull << 10) | (1ull << 11);
			fw64(p->instanceMem.base + 0x200, pdb);
			fw64(p->instanceMem.base + 0x208, 0x1ffffffffffffull);
			win_in();
		} else {
			check_inst(p->instanceMem.base, v);
			int uz = 0;
			for (u32 o = 0; o < 0x200; o += 4)
				uz += fv32(p->userdMem.base + o) != 0;
			CHECK(!uz, "USERD pas à zéro");
			CHECK(golden_done, "un canal avant le contexte doré");
		}
		struct fchan *c = 0;
		for (int i = 0; i < 96 && !c; i++)
			if (!fch[i].live)
				c = &fch[i];
		memset(c, 0, sizeof *c);
		c->live = 1, c->priv = priv, c->golden = golden, c->client = a->hClient, c->handle = a->hObject, c->chid = chid;
		c->eng = p->engineType, c->vas = v, c->inst = p->instanceMem.base, c->userd = p->userdMem.base;
		c->gpfifo_va = p->gpFifoOffset, c->entries = p->gpFifoEntries, c->mthdbuf = p->mthdbufMem.base;
		c->token = ((p->engineType == 1 ? FAKE_GR_RUNLIST : FAKE_CE_RUNLIST + (p->engineType - 0xb)) << 16) | chid;
		if (fault_mode == 26 && !golden && p->engineType == 1) {
			status = 0x1f;
			c->live = 0;
		}
		break;
	}
	case TURING_DMA_COPY_A: {
		NVC0B5_ALLOCATION_PARAMETERS *p = (void *)a->params;
		struct fchan *c = fch_find(a->hClient, a->hParent);
		CHECK(par && par->cls == TURING_CHANNEL_GPFIFO_A && c, "copie : parent");
		CHECK(c && c->bound && c->scheduled, "copie : canal pas lié ou pas ordonnancé");
		/* sur un canal GR : la copie de la liste graphique (CE0) ; sinon celle du canal */
		CHECK(c && psz == 8 && p->version == 1 && p->engineType == (c->eng == 1 ? 9u : c->eng),
		      "copie : params (%u, %#x) pour le canal du moteur %#x", p->version, p->engineType, c ? c->eng : 0);
		CHECK((a->hObject & 0xffff) == 0xc5b5, "copie : poignée %08x", a->hObject);
		break;
	}
	case TURING_A: case TURING_COMPUTE_A: case FERMI_TWOD_A: case KEPLER_INLINE_TO_MEMORY_B: {
		struct fchan *c = fch_find(a->hClient, a->hParent);
		CHECK(par && par->cls == TURING_CHANNEL_GPFIFO_A && c && c->eng == 1, "GR %#x : pas sous un canal GR", a->hClass);
		CHECK(psz == 0, "GR %#x : %u octets de paramètres", a->hClass, psz);
		if (c && c->golden) {
			CHECK(a->hClass == TURING_A && a->hObject == NVKM_RM_THREED && golden_promoted, "doré : l'objet 3D");
			if (fault_mode == 23)
				status = 0x22;
			else
				golden_done = 1;
		} else {
			CHECK(golden_done, "objet GR avant le contexte doré");
			CHECK(c && c->promoted, "objet GR sur un canal sans PROMOTE_CTX");
			CHECK(c && c->bound && c->scheduled, "objet GR : canal pas lié ou pas ordonnancé");
		}
		break;
	}
	default:
		CHECK(0, "classe inattendue %#x", a->hClass);
		status = 0x22;
	}
	if (!status) {
		CHECK(!fo_find(a->hClient, a->hObject), "poignée %08x déjà prise", a->hObject);
		fo[nfo++] = (struct fobj){a->hClient, a->hObject, a->hParent, a->hClass, 1, 0};
		CHECK(nfo < 2048, "trop d'objets");
	}
	a->status = status;
	rm_reply(NV_VGPU_MSG_FUNCTION_GSP_RM_ALLOC, rpc->data, rpc->length - 32);
}

/* la table des moteurs du ZBook (le journal du 29/11) */
static void fake_devinfo(NV2080_CTRL_FIFO_GET_DEVICE_INFO_TABLE_PARAMS *p)
{
	static const struct { const char *n; u32 t, rl, inst, tag, pb; } e[] = {
		{"GRAPHICS", 0x01, 0, 0, 0, 0}, {"CE0", 0x09, 0, 0, 11, 0}, {"CE1", 0x0a, 0, 1, 12, 1},
		{"CE2", 0x0b, 8, 2, 8, 9},      {"CE3", 0x0c, 9, 3, 9, 10}, {"CE4", 0x0d, 10, 4, 10, 11},
		{"NVDEC0", 0x1d, 1, 0, 1, 2},   {"SEC2", 0x30, 3, 0, 3, 4}, {"NVENC0", 0x25, 2, 0, 2, 3},
		{"SOFTWARE", 0x2c, 3, 0, ~0u, 4}};
	memset(p, 0, sizeof *p);
	p->numEntries = sizeof e / sizeof e[0];
	for (u32 i = 0; i < p->numEntries; i++) {
		NV2080_CTRL_FIFO_DEVICE_ENTRY *x = &p->entries[i];
		strcpy(x->engineName, e[i].n);
		x->engineData[ENGINE_INFO_TYPE_RM_ENGINE_TYPE] = e[i].t;
		x->engineData[ENGINE_INFO_TYPE_RUNLIST] = e[i].rl;
		x->engineData[ENGINE_INFO_TYPE_INSTANCE_ID] = e[i].inst;
		x->engineData[ENGINE_INFO_TYPE_FIFO_TAG] = e[i].tag;
		x->engineData[ENGINE_INFO_TYPE_ENG_DESC] = 0x1000 + i;
		x->numPbdmas = 1, x->pbdmaIds[0] = e[i].pb;
	}
}

static void rm_fake_ctrl(struct nvfw_gsp_rpc *rpc)
{
	fo_internal();
	rm_ctrls++;
	rpc_gsp_rm_control_v03_00 *c = (void *)rpc->data;
	const u32 psz = c->paramsSize;
	CHECK(rpc->length == 32 + sizeof(*c) + psz, "RM_CONTROL : longueur");
	struct fobj *o = fo_find(c->hClient, c->hObject);
	CHECK(o != 0, "RM_CONTROL %#x : objet %08x:%08x inconnu", c->cmd, c->hClient, c->hObject);
	u32 status = 0;
	const int internal = c->hClient == 0xc2000005 && c->hObject == 0xabcd2080;
	switch (c->cmd) {
	case NV2080_CTRL_CMD_FIFO_GET_DEVICE_INFO_TABLE:
		CHECK(internal && psz == sizeof(NV2080_CTRL_FIFO_GET_DEVICE_INFO_TABLE_PARAMS), "table des moteurs");
		fake_devinfo((void *)c->params);
		break;
	case NV2080_CTRL_CMD_CE_GET_FAULT_METHOD_BUFFER_SIZE:
		CHECK(internal && psz == 4, "méthodes : objet/taille");
		*(u32 *)c->params = FAKE_MTHDBUF;
		break;
	case NV2080_CTRL_CMD_INTERNAL_STATIC_KGR_GET_CONTEXT_BUFFERS_INFO: {
		CHECK(internal && psz == 1600, "tampons de contexte : objet/taille %u", psz);
		CHECK(golden_seen && !golden_promoted, "tampons de contexte : après le canal doré, avant PROMOTE");
		NV2080_CTRL_INTERNAL_STATIC_GR_GET_CONTEXT_BUFFERS_INFO_PARAMS *p = (void *)c->params;
		for (int i = 0; i < 0x19; i++)
			p->engineContextBuffersInfo[0].engine[i].size = fake_ctxsz[i], p->engineContextBuffersInfo[0].engine[i].alignment = 0x1000;
		break;
	}
	case NV90F1_CTRL_CMD_VASPACE_COPY_SERVER_RESERVED_PDES: {
		NV90F1_CTRL_VASPACE_COPY_SERVER_RESERVED_PDES_PARAMS *p = (void *)c->params;
		struct fvas *v = fvas_find(c->hClient, c->hObject);
		CHECK(v && !v->external && psz == 184, "COPY_SERVER_RESERVED_PDES : un espace non externe");
		if (!v)
			break;
		win_out();
		CHECK(!p->hSubDevice && !p->subDeviceId && p->pageSize == 1ull << 29 && p->virtAddrLo == 0x100000000ull &&
		      p->virtAddrHi == 0x11fffffffull && p->numLevelsToCopy == 3, "COPY_SERVER_RESERVED_PDES : plage");
		static const u8 sh[3] = {47, 38, 29};
		static const u64 sz[3] = {32, 4096, 4096};
		u64 t = p->levels[0].physAddress;
		for (int i = 0; i < 3; i++) {
			CHECK(p->levels[i].physAddress == t && p->levels[i].size == sz[i] && p->levels[i].aperture == 1 &&
			      p->levels[i].pageShift == sh[i], "COPY_SERVER_RESERVED_PDES : niveau %d (%lx, attendu %lx)", i,
			      (unsigned long)p->levels[i].physAddress, (unsigned long)t);
			if (i < 2) { /* l'entrée 0 du niveau mène au suivant (la plage de RM est sous l'index 0) */
				const u64 e = fv64(t);
				CHECK(((e >> 1) & 3) == 1, "COPY_SERVER_RESERVED_PDES : niveau %d sans table à l'index 0", i);
				t = ((e >> 8) << 12);
			}
		}
		CHECK(fv64(p->levels[2].physAddress + 8 * 8) == 0, "PD1[8] (la plage de RM) déjà écrit par le pilote");
		/* RM met sa PDE pour sa plage (vers une table à lui) : le pilote ne doit pas l'écraser */
		fw64(p->levels[2].physAddress + 8 * 8, RM_PD1_MARK);
		v->pd1 = p->levels[2].physAddress;
		v->rsvd = 1;
		v->pdb = p->levels[0].physAddress;
		win_in();
		break;
	}
	case NV2080_CTRL_CMD_GPU_PROMOTE_CTX: {
		NV2080_CTRL_GPU_PROMOTE_CTX_PARAMS *p = (void *)c->params;
		CHECK(o && o->cls == NV20_SUBDEVICE_0 && psz == 560, "PROMOTE_CTX : pas un sous-appareil");
		CHECK(p->engineType == 1 && p->hChanClient == c->hClient && !p->hClient && !p->ChID && !p->hVirtMemory &&
		      !p->virtAddress && !p->size, "PROMOTE_CTX : en-tête");
		struct fchan *ch = fch_find(p->hChanClient, p->hObject);
		CHECK(ch && ch->eng == 1, "PROMOTE_CTX : pas un canal GR du client");
		if (!ch)
			break;
		win_out();
		u32 seen = 0;
		CHECK(p->entryCount == (ch->golden ? 9u : 8u), "PROMOTE_CTX : %u entrées", p->entryCount);
		for (u32 i = 0; i < p->entryCount && i < 16; i++)
			check_promote(ch, &p->promoteEntry[i], ch->golden, &seen);
		CHECK(seen == (ch->golden ? 0xe7du : 0x67du), "PROMOTE_CTX : tampons %#x", seen);
		if (ch->golden) {
			CHECK(!golden_promoted, "PROMOTE du doré deux fois");
			golden_promoted = 1;
		} else
			CHECK(!ch->promoted, "PROMOTE deux fois");
		ch->promoted = 1;
		break;
	}
	case NV0080_CTRL_CMD_DMA_SET_PAGE_DIRECTORY: {
		NV0080_CTRL_DMA_SET_PAGE_DIRECTORY_PARAMS *p = (void *)c->params;
		struct fvas *v = fvas_find(c->hClient, p->hVASpace);
		CHECK(o && o->cls == NV01_DEVICE_0 && psz == 32 && v && v->external, "SET_PAGE_DIRECTORY : objet/taille");
		CHECK(p->numEntries == 4 && !p->chId && !p->subDeviceId && !p->pasid && p->flags == 0 && !(p->physAddress & 0xfff),
		      "SET_PAGE_DIRECTORY : params");
		if (v)
			v->pdb = p->physAddress, v->aper = p->flags, v->set = 1;
		break;
	}
	case NV0080_CTRL_CMD_DMA_UNSET_PAGE_DIRECTORY: {
		NV0080_CTRL_DMA_UNSET_PAGE_DIRECTORY_PARAMS *p = (void *)c->params;
		struct fvas *v = fvas_find(c->hClient, p->hVASpace);
		CHECK(o && o->cls == NV01_DEVICE_0 && psz == 8 && v && v->set && v->external, "UNSET");
		for (int i = 0; i < 96; i++)
			CHECK(!fch[i].live || fch[i].vas != v, "UNSET_PAGE_DIRECTORY avant la libération d'un canal");
		if (v)
			v->unset = 1;
		break;
	}
	case NVA06F_CTRL_CMD_BIND: {
		struct fchan *ch = fch_find(c->hClient, c->hObject);
		CHECK(ch && !ch->golden && psz == 4 && *(u32 *)c->params == ch->eng, "BIND");
		if (ch)
			ch->bound = 1;
		break;
	}
	case NVA06F_CTRL_CMD_GPFIFO_SCHEDULE: {
		struct fchan *ch = fch_find(c->hClient, c->hObject);
		CHECK(ch && psz == 2 && c->params[0] == 1 && c->params[1] == 0 && ch->bound, "SCHEDULE");
		if (ch)
			ch->scheduled = 1;
		break;
	}
	case NVC36F_CTRL_CMD_GPFIFO_GET_WORK_SUBMIT_TOKEN: {
		struct fchan *ch = fch_find(c->hClient, c->hObject);
		CHECK(ch && psz == 4, "TOKEN");
		if (ch)
			*(u32 *)c->params = ch->token;
		break;
	}
	default:
		CHECK(0, "commande inattendue %#x", c->cmd);
		status = 0x56;
	}
	c->status = status;
	rm_reply(NV_VGPU_MSG_FUNCTION_GSP_RM_CONTROL, rpc->data, rpc->length - 32);
}

static void rm_fake_free(struct nvfw_gsp_rpc *rpc)
{
	rm_frees++;
	rpc_free_v03_00 *f = (void *)rpc->data;
	CHECK(rpc->length == 32 + sizeof(*f), "FREE : longueur");
	CHECK(f->params.hObjectParent == 0 && f->params.status == 0, "FREE : params");
	struct fobj *o = fo_find(f->params.hRoot, f->params.hObjectOld);
	CHECK(o && !o->internal, "FREE : objet %08x:%08x inconnu ou interne", f->params.hRoot, f->params.hObjectOld);
	if (o) {
		int kids = 0;
		for (int i = 0; i < nfo; i++)
			if (fo[i].live && &fo[i] != o && fo[i].client == o->client &&
			    (fo[i].parent == o->handle || (o->cls == NV01_ROOT && fo[i].client == o->handle)))
				kids++;
		CHECK(!kids, "FREE de %08x (classe %#x) avec %d enfant(s) encore là (nouveau libère dans l'ordre inverse)",
		      o->handle, o->cls, kids);
		{
			struct fchan *pc = fch_find(o->client, o->parent);
			if (pc)
				pc->dying = 1;
		}
		if (o->cls == FERMI_VASPACE_A) {
			struct fvas *v = fvas_find(o->client, o->handle);
			CHECK(v && (!v->external || v->unset), "vaspace externe libéré sans UNSET_PAGE_DIRECTORY");
			if (v)
				v->live = 0;
		}
		if (o->cls == TURING_CHANNEL_GPFIFO_A) {
			struct fchan *ch = fch_find(o->client, o->handle);
			if (ch) {
				win_out();
				if (ch->golden)
					CHECK(fv64(ch->vas->pd1 + 8 * 8) == RM_PD1_MARK, "doré : la PDE de RM (PD1[8]) écrasée");
				/* r535_gr_ctor : les tampons de contexte projetés jusqu'à la libération du canal */
				for (int k = 0; k < ch->ncb; k++) {
					u64 pte;
					CHECK(walk_pdb(ch->vas->pdb, ch->cb_va[k], &pte) == 0,
					      "canal %u libéré : son tampon de contexte %lx n'est plus projeté (RM le veut jusqu'au bout)",
					      ch->chid, (unsigned long)ch->cb_va[k]);
				}
				ch->live = 0;
			}
		}
		o->live = 0;
	}
	rm_reply(NV_VGPU_MSG_FUNCTION_FREE, rpc->data, sizeof(*f));
}

/* ---- le faux hôte, la copie, le GR */
static u64 gpu_clock = 1000000000ull;
static u32 doorbells, tlb_flushes, launches, sems, gp_done, gr_sems, i2m_words, phys_fills;
static u32 db_queue[256], ndb;

static void wr_hook(u32 off, u32 v)
{
	if (off == 0xbb0090 && ndb < 256)
		db_queue[ndb++] = v;
}

static int sem_write(struct fchan *c, u64 va, const void *d, u32 n)
{
	sems++;
	if (vcopy(c, va, (u8 *)d, n, 1) < 0)
		return -1;
	return 0;
}

static int ce_launch(struct fchan *c, u32 d)
{
	launches++;
	const u32 *r = c->ce_reg;
	const int remap = (d >> 10) & 1, src_phys = (d >> 12) & 1, dst_phys = (d >> 13) & 1;
	CHECK((d & 3) == 2 && (d >> 2 & 1) && (d >> 7 & 1) && (d >> 8 & 1) && !(d >> 5 & 3) && !src_phys,
	      "LAUNCH_DMA %08x inattendu", d);
	CHECK(!dst_phys || c->priv, "copie en adresses physiques depuis un canal pas privilégié");
	const u64 in = (u64)r[0x400 / 4] << 32 | r[0x404 / 4], out = (u64)r[0x408 / 4] << 32 | r[0x40c / 4];
	const u32 pin = r[0x410 / 4], pout = r[0x414 / 4], ll = r[0x418 / 4], lc = (d >> 9 & 1) ? r[0x41c / 4] : 1;
	static u8 line[1 << 20];
	if (remap) {
		CHECK(r[0x708 / 4] == 0x00034444u, "REMAP_COMPONENTS %08x", r[0x708 / 4]);
		const u32 k = r[0x700 / 4], bytes = ll * 4;
		CHECK(bytes <= sizeof line, "ligne trop longue");
		for (u32 i = 0; i < bytes; i += 4)
			memcpy(line + i, &k, 4);
		for (u32 l = 0; l < lc; l++) {
			if (dst_phys) {
				CHECK(r[0x264 / 4] == 0, "SET_DST_PHYS_MODE %08x", r[0x264 / 4]);
				const u64 a = out + (u64)l * pout;
				if (fault_mode == 24)
					continue; /* (la copie physique ne fait rien : le service doit s'en apercevoir) */
				CHECK(a + bytes <= FVRAM_SIZE, "remise à zéro hors de la fausse VRAM");
				if (a + bytes <= FVRAM_SIZE)
					memcpy(fvram + a, line, bytes);
				phys_fills++;
			} else if (vcopy(c, out + (u64)l * pout, line, bytes, 1) < 0)
				return -1;
		}
	} else {
		CHECK(!dst_phys && ll <= sizeof line, "copie : ligne / physique");
		for (u32 l = 0; l < lc; l++)
			if (vcopy(c, in + (u64)l * pin, line, ll, 0) < 0 || vcopy(c, out + (u64)l * pout, line, ll, 1) < 0)
				return -1;
		gpu_clock += (u64)ll * lc / 10;
	}
	const u32 st = d >> 3 & 3;
	if (st == 1) {
		const u32 pay = r[0x248 / 4];
		if (sem_write(c, (u64)(r[0x240 / 4] & 0x1ffff) << 32 | r[0x244 / 4], &pay, 4) < 0)
			return -1;
	}
	return 0;
}

static int gr_mthd(struct fchan *c, u32 cls, u32 m, u32 d)
{
	CHECK(golden_done && c->promoted, "méthode GR sans contexte doré ou sans PROMOTE");
	if (m >= 0x2000) {
		CHECK(0, "méthode GR %#x", m);
		return -1;
	}
	c->gr_reg[m / 4] = d;
	if (cls == KEPLER_INLINE_TO_MEMORY_B) {
		if (m == 0x1b0) {
			CHECK(d == 0x11, "I2M LAUNCH_DMA %08x", d);
			CHECK(c->gr_reg[0x184 / 4] == 1, "I2M : une ligne");
			c->i2m_dst = (u64)c->gr_reg[0x188 / 4] << 32 | c->gr_reg[0x18c / 4];
			c->i2m_left = c->gr_reg[0x180 / 4];
		} else if (m == 0x1b4) {
			CHECK(c->i2m_left >= 4, "I2M : données en trop");
			if (c->i2m_left < 4)
				return 0;
			i2m_words++;
			if (vcopy(c, c->i2m_dst, (u8 *)&d, 4, 1) < 0)
				return -1;
			c->i2m_dst += 4;
			c->i2m_left -= 4;
		} else
			CHECK(m >= 0x180 && m <= 0x1ac, "I2M : méthode %#x", m);
		return 0;
	}
	if (cls == TURING_COMPUTE_A || cls == TURING_A) {
		if (m == 0x1b0c) {
			const u32 want = cls == TURING_A ? 0x1000f010u : 0x10000000u;
			CHECK(d == want, "SET_REPORT_SEMAPHORE_D %08x (classe %#x)", d, cls);
			const u64 a = (u64)(c->gr_reg[0x1b00 / 4] & 0xff) << 32 | c->gr_reg[0x1b04 / 4];
			gr_sems++;
			return sem_write(c, a, &c->gr_reg[0x1b08 / 4], 4);
		}
		CHECK(m >= 0x1b00 && m < 0x1b0c, "méthode %#x de la classe %#x inattendue", m, cls);
		return 0;
	}
	CHECK(0, "méthode %#x pour la classe %#x", m, cls);
	return 0;
}

static int obj_on_chan(const struct fchan *c, u32 cls)
{
	for (int i = 0; i < nfo; i++)
		if (fo[i].live && fo[i].client == c->client && fo[i].parent == c->handle && fo[i].cls == cls)
			return 1;
	return 0;
}

static int mthd(struct fchan *c, u32 subc, u32 m, u32 d)
{
	if (m == 0) {
		if (!obj_on_chan(c, d & 0xffff) && c->dying) {
			printf("[FAUX GPU] canal %u : SET_OBJECT %x d'un objet libéré (le canal finit) : erreur du canal\n",
			       c->chid, d);
			return -1;
		}
		CHECK(obj_on_chan(c, d & 0xffff), "SET_OBJECT %u <- %x : pas d'objet de cette classe sur le canal", subc, d);
		c->subc[subc] = d & 0xffff;
		return 0;
	}
	if (m < 0x100) {
		c->host_reg[m / 4] = d;
		switch (m) {
		case 0x5c: case 0x60: case 0x64: case 0x68: case 0x28: case 0x2c: case 0x30:
			return 0;
		case 0x34:
			CHECK(d >> 27 == 5 && c->host_reg[0x30 / 4] == 0, "MEM_OP : pas SYS_MEMBAR");
			return 0;
		case 0x6c: {
			const u32 *h = c->host_reg;
			const int b64 = (d >> 24) & 1, ts = (d >> 25) & 1;
			CHECK((d & 7) == 1 && (d >> 20 & 1) && !(b64 && ts), "SEM_EXECUTE %08x", d);
			CHECK(!(h[0x5c / 4] & 3) && h[0x60 / 4] <= 0xff, "SEM_ADDR");
			const u64 a = (u64)h[0x60 / 4] << 32 | h[0x5c / 4];
			u8 b[16] = {0};
			memcpy(b, &h[0x64 / 4], 4);
			if (b64)
				memcpy(b + 4, &h[0x68 / 4], 4);
			if (ts)
				memcpy(b + 8, &gpu_clock, 8);
			return sem_write(c, a, b, ts ? 16 : b64 ? 8 : 4);
		}
		default:
			CHECK(0, "méthode de l'hôte inattendue %#x", m);
		}
		return 0;
	}
	const u32 cls = c->subc[subc];
	if (cls == TURING_DMA_COPY_A) {
		CHECK(m < 0x800, "méthode de copie %#x", m);
		if (m >= 0x800)
			return 0;
		c->ce_reg[m / 4] = d;
		return m == 0x300 ? ce_launch(c, d) : 0;
	}
	if (cls)
		return gr_mthd(c, cls, m, d);
	CHECK(0, "sous-canal %u sans classe (méthode %#x)", subc, m);
	return 0;
}

static void host_run(struct fchan *c)
{
	const u32 put = fv32(c->userd + 0x8c);
	CHECK(put < c->entries, "GP_PUT %u", put);
	while (c->gp_get != put) {
		u32 e[2];
		if (vcopy(c, c->gpfifo_va + c->gp_get * 8, (u8 *)e, 8, 0) < 0)
			goto mmu;
		const u64 addr = (e[0] & ~3u) | (u64)(e[1] & 0xff) << 32;
		const u32 len = (e[1] >> 10) & 0x1fffff;
		if (getenv("TRACE"))
			printf("[FAUX GPU] canal %u GPFIFO[%u] (va %lx) = %08x %08x\n", c->chid, c->gp_get,
			       (unsigned long)(c->gpfifo_va + c->gp_get * 8), e[0], e[1]);
		CHECK(!(e[0] & 3) && !(e[1] >> 9 & 1) && !(e[1] & 0x300), "GPFIFO[%u] %08x %08x", c->gp_get, e[0], e[1]);
		u32 *pb = malloc(len * 4 + 4);
		if (vcopy(c, addr, (u8 *)pb, len * 4, 0) < 0) {
			free(pb);
			goto mmu;
		}
		for (u32 i = 0; i < len;) {
			const u32 h = pb[i++], op = h >> 29, n = (h >> 16) & 0x1fff, sc = (h >> 13) & 7, m = (h & 0xfff) << 2;
			CHECK((op == 1 || op == 5) && n && i + n <= len, "en-tête %08x à %u", h, i - 1);
			if ((op != 1 && op != 5) || i + n > len)
				break;
			for (u32 k = 0; k < n; k++)
				if (mthd(c, sc, op == 5 ? (k ? m + 4 : m) : m + k * 4, pb[i++]) < 0) {
					free(pb);
					goto mmu;
				}
		}
		free(pb);
		c->gp_get = (c->gp_get + 1) % c->entries;
		fw32(c->userd + 0x88, c->gp_get);
		gp_done++;
		c->execd++;
	}
	return;
mmu: /* une faute : RM la signale, puis le canal en erreur */
	printf("[FAUX GPU] canal %u en faute\n", c->chid);
	queue_post(NV_VGPU_MSG_EVENT_MMU_FAULT_QUEUED, "", 0);
	rpc_rc_triggered_v17_02 rc = {c->eng, c->chid, 31, 0, 0};
	queue_post(NV_VGPU_MSG_EVENT_RC_TRIGGERED, &rc, sizeof rc);
	c->scheduled = 0;
}

static void gpu_tick(void)
{
	u32 t = R(0xb830b0);
	if (t & 0x80000000) {
		tlb_flushes++;
		int ok = 0;
		for (int i = 0; i < 64; i++)
			ok |= fva[i].live && R(0xb830a0) == (u32)(fva[i].pdb >> 8);
		CHECK(ok && R(0xb830a4) == 0 && t == 0x80000001, "invalidation du TLB : %08x %08x %08x", R(0xb830a0),
		      R(0xb830a4), t);
		R(0xb830b0) = t & ~0x80000000u;
	}
	gpu_clock += 1000000; /* (1 ms par tour) */
	R(0x9400) = (u32)gpu_clock, R(0x9410) = (u32)(gpu_clock >> 32);
	for (u32 k = 0; k < ndb; k++) {
		doorbells++;
		struct fchan *c = 0;
		for (int i = 0; i < 96 && !c; i++)
			if (fch[i].live && fch[i].token == db_queue[k])
				c = &fch[i];
		CHECK(c && c->scheduled && !c->golden, "sonnette %08x : pas de canal ordonnancé", db_queue[k]);
		if (c)
			c->rung = 1;
	}
	ndb = 0;
	R(0xbb0090) = 0;
	win_out();
	for (int i = 0; i < 96; i++) {
		struct fchan *c = &fch[i];
		if (!c->live || !c->rung || !c->scheduled)
			continue;
		c->rung = 0;
		CHECK(R(0x100c10) && p2v((u64)R(0x100c10) << 8, 4096), "page de vidage %08x", R(0x100c10));
		if (c->eng == 1 && fault_mode == 20) { /* une erreur du canal GR */
			rpc_rc_triggered_v17_02 rc = {1, c->chid, 13, 0, 0};
			queue_post(NV_VGPU_MSG_EVENT_RC_TRIGGERED, &rc, sizeof rc);
			c->scheduled = 0;
			continue;
		}
		if (c->eng == 1 && fault_mode == 21)
			continue; /* (un canal GR bloqué) */
		host_run(c);
	}
	win_in();
}
