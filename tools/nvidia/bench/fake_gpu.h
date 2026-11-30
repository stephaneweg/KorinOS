/* fake_gpu.h : inclus par copy_harness.c. Une fausse VRAM derrière la fenêtre PRAMIN, un faux RM (objets, commandes,
 * libérations, avec leurs vérifications contre r535), une fausse MMU qui lit les tables au format ver2 de NVIDIA
 * (décodage écrit ici d'après dev_mmu.h / dev_ram.h, pas repris du pilote), un faux hôte qui lit la GPFIFO et le
 * tampon de commandes et un faux moteur de copie qui exécute LAUNCH_DMA et les sémaphores. */

#define FVRAM_SIZE (64ul << 20)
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

/* la mémoire derrière une ouverture : 0 VRAM, 2 et 3 la mémoire du PC */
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
static struct fobj fo[64];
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

static struct {
	u64 pdb;
	u32 aper, client, handle;
	int set, unset;
} fvas;

static struct {
	int live, scheduled, bound;
	u32 client, handle, chid, eng, entries, gp_get, token;
	u64 inst, userd, gpfifo_va, mthdbuf;
} fch;

static struct {
	int live;
	u32 handle, eng;
} fce;

#define FAKE_MTHDBUF 0x2400
#define FAKE_RUNLIST 2
#define FAKE_CE_INST 2

static void rm_reply(u32 fn, const void *data, u32 len)
{
	queue_post(fn, data, len);
}

/* la PDB d'un bloc d'instance (dev_ram.h : NV_RAMIN_PAGE_DIR_BASE_TARGET 1:0, VOL 2, USE_VER2_PT_FORMAT 10,
 * BIG_PAGE_SIZE 11, LO 31:12, HI 63:32) */
static void check_inst(u64 inst)
{
	const u64 b = fv64(inst + 0x200);
	const u32 target = b & 3, vol = (b >> 2) & 1, ver2 = (b >> 10) & 1, big = (b >> 11) & 1;
	const u64 addr = b & ~0xfffull;
	printf("[FAUX RM]   instance %lx : PDB %016lx -> cible %u, VOL %u, ver2 %u, 64 Ko %u, %lx ; limite %016lx\n",
	       (unsigned long)inst, (unsigned long)b, target, vol, ver2, big, (unsigned long)addr,
	       (unsigned long)fv64(inst + 0x208));
	CHECK(ver2 && big, "instance : ver2 / 64 Ko");
	CHECK(addr == fvas.pdb, "instance : PDB %lx, SET_PAGE_DIRECTORY %lx", (unsigned long)addr, (unsigned long)fvas.pdb);
	CHECK(fvas.aper == 0 ? (target == 0 && !vol) : (target == 2 && vol), "instance : cible %u VOL %u pour l'ouverture %u",
	      target, vol, fvas.aper);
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

static void rm_fake_alloc(struct nvfw_gsp_rpc *rpc)
{
	fo_internal();
	rm_allocs++;
	rpc_gsp_rm_alloc_v03_00 *a = (void *)rpc->data;
	const u32 psz = a->paramsSize;
	CHECK(rpc->length == 32 + sizeof(*a) + psz, "RM_ALLOC : longueur %u pour %u octets", rpc->length, psz);
	CHECK(a->status == 0 && a->flags == 0, "RM_ALLOC : statut/drapeaux");
	printf("[FAUX RM] ALLOC client %08x parent %08x objet %08x classe %#x (%u octets)\n", a->hClient, a->hParent,
	       a->hObject, a->hClass, psz);
	u32 status = 0;
	struct fobj *par = a->hClass == NV01_ROOT ? 0 : fo_find(a->hClient, a->hParent);
	switch (a->hClass) {
	case NV01_ROOT: {
		NV0000_ALLOC_PARAMETERS *p = (void *)a->params;
		CHECK(a->hClient == a->hParent && a->hParent == a->hObject, "NV01_ROOT : poignées");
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
		CHECK(psz == 48 && p->index == 0 && p->flags == 8 && !p->vaSize && !p->vaBase && !p->bigPageSize,
		      "vaspace : params (index %u, drapeaux %#x)", p->index, p->flags);
		fvas.client = a->hClient, fvas.handle = a->hObject;
		break;
	}
	case TURING_CHANNEL_GPFIFO_A: {
		NV_CHANNEL_ALLOC_PARAMS *p = (void *)a->params;
		CHECK(par && par->cls == NV01_DEVICE_0, "canal : parent");
		CHECK(psz == 360, "canal : taille %u", psz);
		const u32 chid = a->hObject & 0xffff;
		CHECK(a->hObject == (0xf1f00000 | chid), "canal : poignée");
		const u32 flags = 0x200020 | (chid % 8) << 8 | (chid / 8) << 12; /* check3.c (r535_chan_alloc, nvhw/drf.h) */
		CHECK(p->flags == flags, "canal : drapeaux %08x au lieu de %08x", p->flags, flags);
		CHECK(p->internalFlags == 0x15, "canal : internalFlags %#x", p->internalFlags);
		CHECK(fvas.set && p->hVASpace == fvas.handle && fo_find(a->hClient, p->hVASpace), "canal : hVASpace");
		CHECK(p->gpFifoEntries == 1024, "canal : entrées");
		CHECK(p->engineType == 0x9 + FAKE_CE_INST, "canal : moteur %#x", p->engineType);
		CHECK(p->instanceMem.size == 0x1000 && p->instanceMem.addressSpace == 2 && p->instanceMem.cacheAttrib == 1 &&
		      !(p->instanceMem.base & 0xfff) && p->instanceMem.base + 0x1000 <= FVRAM_SIZE, "canal : instanceMem");
		CHECK(p->userdMem.size == 0x200 && p->userdMem.addressSpace == 2 && p->userdMem.cacheAttrib == 1 &&
		      !(p->userdMem.base & 0x1ff), "canal : userdMem");
		CHECK(p->ramfcMem.base == p->instanceMem.base && p->ramfcMem.size == 0x200 && p->ramfcMem.addressSpace == 2 &&
		      p->ramfcMem.cacheAttrib == 1, "canal : ramfcMem");
		CHECK(p->mthdbufMem.size == FAKE_MTHDBUF && p->mthdbufMem.addressSpace == 1 && !p->mthdbufMem.cacheAttrib &&
		      p2v(p->mthdbufMem.base, 0x3000), "canal : mthdbufMem");
		const u8 *z = (const u8 *)p;
		int nz = 0;
		for (u32 o = offsetof(NV_CHANNEL_ALLOC_PARAMS, errorNotifierMem); o < sizeof *p; o++)
			nz += z[o] != 0;
		nz += p->hObjectError || p->hObjectBuffer || p->hContextShare || p->hUserdMemory[0] || p->userdOffset[0] ||
		      p->cid || p->subDeviceId || p->hObjectEccError || p->hPhysChannelGroup;
		CHECK(!nz, "canal : %d champs non nuls inattendus", nz);
		win_out();
		check_inst(p->instanceMem.base);
		int uz = 0;
		for (u32 o = 0; o < 0x200; o += 4)
			uz += fv32(p->userdMem.base + o) != 0;
		CHECK(!uz, "USERD pas à zéro");
		fch.client = a->hClient, fch.handle = a->hObject, fch.chid = chid, fch.eng = p->engineType;
		fch.inst = p->instanceMem.base, fch.userd = p->userdMem.base, fch.gpfifo_va = p->gpFifoOffset;
		fch.entries = p->gpFifoEntries, fch.mthdbuf = p->mthdbufMem.base, fch.gp_get = 0;
		fch.token = (FAKE_RUNLIST << 16) | chid;
		if (fault_mode == 11)
			status = 0x1f;
		else
			fch.live = 1;
		break;
	}
	case TURING_DMA_COPY_A: {
		NVC0B5_ALLOCATION_PARAMETERS *p = (void *)a->params;
		CHECK(par && par->cls == TURING_CHANNEL_GPFIFO_A && fch.live, "copie : parent");
		CHECK(fch.bound && fch.scheduled, "copie : canal pas lié ou pas ordonnancé");
		CHECK(psz == 8 && p->version == 1 && p->engineType == 0x9 + FAKE_CE_INST, "copie : params (%u, %#x)",
		      p->version, p->engineType);
		fce.live = 1, fce.handle = a->hObject, fce.eng = p->engineType;
		break;
	}
	default:
		CHECK(0, "classe inattendue %#x", a->hClass);
		status = 0x22;
	}
	if (!status) {
		CHECK(!fo_find(a->hClient, a->hObject), "poignée %08x déjà prise", a->hObject);
		fo[nfo++] = (struct fobj){a->hClient, a->hObject, a->hParent, a->hClass, 1, 0};
	}
	a->status = status;
	rm_reply(NV_VGPU_MSG_FUNCTION_GSP_RM_ALLOC, rpc->data, rpc->length - 32);
}

/* une fausse table des moteurs (à la façon du TU117) : GR0 et deux GRCE sur la liste 0, COPY2 et COPY3 sur la 2,
 * COPY4 sur la 3, NVDEC, NVENC, SEC2, SW */
static void fake_devinfo(NV2080_CTRL_FIFO_GET_DEVICE_INFO_TABLE_PARAMS *p)
{
	static const struct { const char *n; u32 t, rl, inst, tag, pb; } e[] = {
		{"GRAPHICS", 0x01, 0, 0, 0, 0}, {"CE0", 0x09, 0, 0, 1, 0}, {"CE1", 0x0a, 0, 1, 2, 0},
		{"CE2", 0x0b, 2, 2, 3, 2},      {"CE3", 0x0c, 2, 3, 4, 2}, {"CE4", 0x0d, 3, 4, 5, 3},
		{"NVDEC0", 0x1d, 4, 0, 6, 4},   {"NVENC0", 0x25, 5, 0, 7, 5}, {"SEC2", 0x30, 6, 0, 8, 6},
		{"SW", 0x2c, 0, 0, 31, 0}};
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
	printf("[FAUX RM] CONTROL client %08x objet %08x commande %#x (%u octets)\n", c->hClient, c->hObject, c->cmd, psz);
	CHECK(o != 0, "RM_CONTROL : objet %08x:%08x inconnu", c->hClient, c->hObject);
	u32 status = 0;
	switch (c->cmd) {
	case NV2080_CTRL_CMD_FIFO_GET_DEVICE_INFO_TABLE:
		CHECK(c->hClient == 0xc2000005 && c->hObject == 0xabcd2080, "table des moteurs : pas le sous-appareil interne");
		CHECK(psz == sizeof(NV2080_CTRL_FIFO_GET_DEVICE_INFO_TABLE_PARAMS), "table des moteurs : taille");
		fake_devinfo((void *)c->params);
		break;
	case NV2080_CTRL_CMD_CE_GET_FAULT_METHOD_BUFFER_SIZE:
		CHECK(c->hClient == 0xc2000005 && c->hObject == 0xabcd2080 && psz == 4, "méthodes : objet/taille");
		*(u32 *)c->params = FAKE_MTHDBUF;
		break;
	case NV0080_CTRL_CMD_DMA_SET_PAGE_DIRECTORY: {
		NV0080_CTRL_DMA_SET_PAGE_DIRECTORY_PARAMS *p = (void *)c->params;
		CHECK(o && o->cls == NV01_DEVICE_0 && psz == 32, "SET_PAGE_DIRECTORY : objet/taille");
		CHECK(p->hVASpace == fvas.handle && c->hClient == fvas.client && p->numEntries == 4 && !p->chId &&
		      !p->subDeviceId && !p->pasid && (p->flags == 0 || p->flags == 1) && !(p->physAddress & 0xfff),
		      "SET_PAGE_DIRECTORY : params");
		fvas.pdb = p->physAddress, fvas.aper = p->flags, fvas.set = 1;
		printf("[FAUX RM]   PDB %lx, ouverture %u\n", (unsigned long)p->physAddress, p->flags);
		break;
	}
	case NV0080_CTRL_CMD_DMA_UNSET_PAGE_DIRECTORY: {
		NV0080_CTRL_DMA_UNSET_PAGE_DIRECTORY_PARAMS *p = (void *)c->params;
		CHECK(o && o->cls == NV01_DEVICE_0 && psz == 8 && p->hVASpace == fvas.handle && fvas.set, "UNSET");
		CHECK(!fch.live, "UNSET_PAGE_DIRECTORY avant la libération du canal");
		fvas.unset = 1;
		break;
	}
	case NVA06F_CTRL_CMD_BIND:
		CHECK(o && o->cls == TURING_CHANNEL_GPFIFO_A && psz == 4 && *(u32 *)c->params == fch.eng, "BIND");
		fch.bound = 1;
		break;
	case NVA06F_CTRL_CMD_GPFIFO_SCHEDULE:
		CHECK(o && o->cls == TURING_CHANNEL_GPFIFO_A && psz == 2 && c->params[0] == 1 && c->params[1] == 0, "SCHEDULE");
		CHECK(fch.bound, "SCHEDULE avant BIND");
		fch.scheduled = 1;
		break;
	case NVC36F_CTRL_CMD_GPFIFO_GET_WORK_SUBMIT_TOKEN:
		CHECK(o && o->cls == TURING_CHANNEL_GPFIFO_A && psz == 4, "TOKEN");
		*(u32 *)c->params = fch.token;
		break;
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
	printf("[FAUX RM] FREE client %08x objet %08x\n", f->params.hRoot, f->params.hObjectOld);
	CHECK(o && !o->internal, "FREE : objet inconnu ou interne");
	if (o) {
		int kids = 0;
		for (int i = 0; i < nfo; i++)
			if (fo[i].live && &fo[i] != o && fo[i].client == o->client &&
			    (fo[i].parent == o->handle || (o->cls == NV01_ROOT && fo[i].client == o->handle)))
				kids++;
		CHECK(!kids, "FREE de %08x (classe %#x) avec %d enfant(s) encore là (nouveau libère dans l'ordre inverse)",
		      o->handle, o->cls, kids);
		if (o->cls == FERMI_VASPACE_A)
			CHECK(fvas.unset, "vaspace libéré sans UNSET_PAGE_DIRECTORY");
		if (o->cls == TURING_CHANNEL_GPFIFO_A) {
			CHECK(!fce.live, "canal libéré avant l'objet de copie");
			fch.live = 0;
		}
		if (o->cls == TURING_DMA_COPY_A)
			fce.live = 0;
		o->live = 0;
	}
	rm_reply(NV_VGPU_MSG_FUNCTION_FREE, rpc->data, sizeof(*f));
}

/* ---- la fausse MMU (le format ver2 de NVIDIA) */
static u32 walks, walk_faults;

static int walk(u64 va, int *aper, u64 *pa)
{
	walks++;
	const u64 b = fv64(fch.inst + 0x200);
	int ap = b & 3 ? (int)(b & 3) : 0;
	u64 t = b & 0x000ffffffffff000ull;
	static const int sh[4] = {47, 38, 29, 21};
	static const u32 msk[4] = {3, 511, 511, 255};
	for (int l = 0; l < 4; l++) {
		const u32 idx = (u32)(va >> sh[l]) & msk[l];
		u8 *m = gpu_mem(ap, t + idx * (l == 3 ? 16 : 8), l == 3 ? 16 : 8);
		if (!m) {
			walk_faults++;
			return -1;
		}
		u64 e;
		memcpy(&e, m + (l == 3 ? 8 : 0), 8); /* PD0 : la moitié des petites pages */
		if (l == 3) {
			u64 big;
			memcpy(&big, m, 8);
			if ((big >> 1) & 3)
				CHECK(0, "PD0[%u] : table de grandes pages inattendue", idx);
		}
		/* NV_MMU_VER2_PDE : IS_PTE 0, APERTURE 2:1, VOL 3, ADDRESS 53:8 */
		const int pap = (int)(e >> 1) & 3;
		if (!pap || (e & 1) || (e & 0xf0)) {
			if (!pap)
				walk_faults++;
			else
				CHECK(0, "PDE niveau %d : bits inattendus %016lx", l, (unsigned long)e);
			return -1;
		}
		if (pap != 1 && !((e >> 3) & 1))
			CHECK(0, "PDE niveau %d vers la mémoire du PC sans VOL", l);
		ap = pap == 1 ? 0 : pap; /* (PDE : 1 = VRAM ; PTE et PDB : 0 = VRAM) */
		t = ((e >> 8) << 12) & 0x003fffffffffffffull;
	}
	u8 *m = gpu_mem(ap, t + ((va >> 12) & 511) * 8, 8);
	if (!m) {
		walk_faults++;
		return -1;
	}
	u64 e;
	memcpy(&e, m, 8);
	/* NV_MMU_VER2_PTE : VALID 0, APERTURE 2:1, VOL 3, ENCRYPTED 4, PRIV 5, RO 6, ATOMIC_DISABLE 7, ADDRESS 53:8,
	 * KIND 63:56 */
	if (!(e & 1)) {
		walk_faults++;
		return -1;
	}
	CHECK(!(e >> 56) && !(e & 0x70), "PTE %016lx : kind/priv/ro/chiffré", (unsigned long)e);
	*aper = (int)(e >> 1) & 3;
	CHECK(*aper != 1, "PTE : ouverture pair");
	if (*aper)
		CHECK((e >> 3) & 1, "PTE de la mémoire du PC sans VOL");
	*pa = (((e >> 8) << 12) & 0x003fffffffffffffull) | (va & 0xfff);
	return 0;
}

static int vcopy(u64 va, u8 *buf, u32 len, int write)
{
	while (len) {
		int ap;
		u64 pa;
		if (walk(va, &ap, &pa) < 0) {
			printf("[FAUX GPU] faute MMU à %lx (%s)\n", (unsigned long)va, write ? "écriture" : "lecture");
			return -1;
		}
		u32 n = 0x1000 - (u32)(va & 0xfff);
		if (n > len)
			n = len;
		u8 *m = gpu_mem(ap, pa, n);
		if (!m) {
			printf("[FAUX GPU] %lx -> %d:%lx hors mémoire\n", (unsigned long)va, ap, (unsigned long)pa);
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

/* ---- le faux hôte et le faux moteur de copie */
static u32 subc_class[8], ce_reg[0x800 / 4], host_reg[0x100 / 4];
static u64 gpu_clock = 1000000000ull;
static u32 doorbells, tlb_flushes, launches, sems, gp_done;
static int mmu_err;

static void sem_write(u64 va, u32 payload, int ts)
{
	u8 b[16] = {0};
	memcpy(b, &payload, 4);
	memcpy(b + 8, &gpu_clock, 8);
	if (vcopy(va, b, ts ? 16 : 4, 1) < 0)
		mmu_err = 1;
	sems++;
	printf("[FAUX GPU]   sémaphore %lx <- %08x%s\n", (unsigned long)va, payload, ts ? " (+ heure)" : "");
}

static void ce_launch(u32 d)
{
	launches++;
	CHECK((d & 3) == 2 && (d >> 2 & 1) && !(d >> 5 & 3) && (d >> 7 & 1) && (d >> 8 & 1) && (d >> 9 & 1) &&
	      !(d >> 10 & 1) && !(d >> 12 & 3) && !(d >> 19 & 1) && !(d >> 20 & 3) && !(d >> 25 & 1),
	      "LAUNCH_DMA %08x inattendu", d);
	const u64 in = (u64)ce_reg[0x400 / 4] << 32 | ce_reg[0x404 / 4], out = (u64)ce_reg[0x408 / 4] << 32 | ce_reg[0x40c / 4];
	const u32 pin = ce_reg[0x410 / 4], pout = ce_reg[0x414 / 4], ll = ce_reg[0x418 / 4], lc = ce_reg[0x41c / 4];
	if (launches <= 3)
		printf("[FAUX GPU]   copie %lx -> %lx : %u lignes de %u (pas %u / %u)\n", (unsigned long)in,
		       (unsigned long)out, lc, ll, pin, pout);
	static u8 line[1 << 20];
	CHECK(ll <= sizeof line, "ligne trop longue");
	for (u32 l = 0; l < lc && !mmu_err; l++) {
		if (vcopy(in + (u64)l * pin, line, ll, 0) < 0 || vcopy(out + (u64)l * pout, line, ll, 1) < 0)
			mmu_err = 1;
	}
	if (fault_mode == 13 && launches == 2) { /* un octet faux dans C */
		u8 x;
		vcopy(out + 0x777, &x, 1, 0);
		x ^= 0x40;
		vcopy(out + 0x777, &x, 1, 1);
	}
	gpu_clock += (u64)ll * lc / 10; /* ~10 Go/s */
	const u32 st = d >> 3 & 3;
	if (st == 1 || st == 2)
		sem_write((u64)(ce_reg[0x240 / 4] & 0x1ffff) << 32 | ce_reg[0x244 / 4], ce_reg[0x248 / 4], st == 2);
}

static void mthd(u32 subc, u32 m, u32 d)
{
	if (m == 0) {
		subc_class[subc] = d & 0xffff;
		CHECK(subc == 4 && d == TURING_DMA_COPY_A, "SET_OBJECT %u <- %x", subc, d);
		return;
	}
	if (subc == 0) {
		CHECK(m < 0x100, "méthode de l'hôte %#x", m);
		host_reg[m / 4] = d;
		switch (m) {
		case 0x5c: case 0x60: case 0x64: case 0x68: case 0x28: case 0x2c: case 0x30:
			break;
		case 0x34:
			CHECK(d >> 27 == 5 && host_reg[0x30 / 4] == 0, "MEM_OP : pas SYS_MEMBAR");
			break;
		case 0x6c: {
			CHECK((d & 7) == 1 && (d >> 20 & 1) && !(d >> 24 & 1), "SEM_EXECUTE %08x", d);
			CHECK(!(host_reg[0x5c / 4] & 3) && host_reg[0x60 / 4] <= 0xff, "SEM_ADDR");
			sem_write((u64)host_reg[0x60 / 4] << 32 | host_reg[0x5c / 4], host_reg[0x64 / 4], d >> 25 & 1);
			break;
		}
		default:
			CHECK(0, "méthode de l'hôte inattendue %#x", m);
		}
		return;
	}
	CHECK(subc == 4 && subc_class[4] == TURING_DMA_COPY_A, "sous-canal %u sans classe", subc);
	CHECK(m < 0x800, "méthode de copie %#x", m);
	if (m >= 0x800)
		return;
	ce_reg[m / 4] = d;
	if (m == 0x300)
		ce_launch(d);
}

static void host_run(void)
{
	const u32 put = fv32(fch.userd + 0x8c);
	CHECK(put < fch.entries, "GP_PUT %u", put);
	while (fch.gp_get != put && !mmu_err) {
		u32 e[2];
		if (vcopy(fch.gpfifo_va + fch.gp_get * 8, (u8 *)e, 8, 0) < 0) {
			mmu_err = 1;
			break;
		}
		const u64 addr = (e[0] & ~3u) | (u64)(e[1] & 0xff) << 32;
		const u32 len = (e[1] >> 10) & 0x1fffff;
		CHECK(!(e[0] & 3) && !(e[1] >> 9 & 1) && !(e[1] >> 31), "GPFIFO[%u] %08x %08x", fch.gp_get, e[0], e[1]);
		printf("[FAUX GPU] GPFIFO[%u] : %lx, %u mots\n", fch.gp_get, (unsigned long)addr, len);
		u32 *pb = malloc(len * 4 + 4);
		if (vcopy(addr, (u8 *)pb, len * 4, 0) < 0) {
			mmu_err = 1;
			free(pb);
			break;
		}
		for (u32 i = 0; i < len && !mmu_err;) {
			const u32 h = pb[i++], op = h >> 29, n = (h >> 16) & 0x1fff, sc = (h >> 13) & 7, m = (h & 0xfff) << 2;
			CHECK(op == 1 && n && i + n <= len, "en-tête %08x à %u", h, i - 1);
			if (op != 1 || i + n > len)
				break;
			for (u32 k = 0; k < n; k++)
				mthd(sc, m + k * 4, pb[i++]);
		}
		free(pb);
		fch.gp_get = (fch.gp_get + 1) % fch.entries;
		fw32(fch.userd + 0x88, fch.gp_get);
		gp_done++;
	}
}

static void gpu_tick(void)
{
	u32 t = R(0xb830b0);
	if (t & 0x80000000) {
		tlb_flushes++;
		const u32 want = (u32)(fvas.pdb >> 8) | (fvas.aper ? 2 : 0);
		CHECK(fvas.set && R(0xb830a0) == want && R(0xb830a4) == 0 && t == 0x80000001,
		      "invalidation du TLB : %08x %08x %08x (attendu PDB %08x)", R(0xb830a0), R(0xb830a4), t, want);
		R(0xb830b0) = t & ~0x80000000u;
	}
	R(0x9400) = (u32)gpu_clock, R(0x9410) = (u32)(gpu_clock >> 32);
	u32 db = R(0xbb0090);
	if (!db)
		return;
	R(0xbb0090) = 0;
	doorbells++;
	printf("[FAUX GPU] sonnette %08x\n", db);
	CHECK(fch.live && fch.scheduled && fce.live && db == fch.token, "sonnette %08x (jeton %08x, canal %d)", db, fch.token,
	      fch.live);
	CHECK(R(0x100c10) && p2v((u64)R(0x100c10) << 8, 4096), "page de vidage %08x à la sonnette", R(0x100c10));
	if (fault_mode == 10)
		return;
	if (fault_mode == 12) {
		rpc_rc_triggered_v17_02 rc = {0x9 + FAKE_CE_INST, fch.chid, 31, 0, 0};
		queue_post(NV_VGPU_MSG_EVENT_MMU_FAULT_QUEUED, "", 0);
		rpc_os_error_log_v17_00 e;
		memset(&e, 0, sizeof e);
		e.exceptType = 31, e.runlistId = FAKE_RUNLIST, e.chid = fch.chid;
		strcpy(e.errString, "MMU Fault: ENGINE CE2 HUBCLIENT_CE1 faulted @ 0x10_00100000. Fault is of type FAULT_PDE");
		queue_post(NV_VGPU_MSG_EVENT_OS_ERROR_LOG, &e, sizeof e);
		queue_post(NV_VGPU_MSG_EVENT_RC_TRIGGERED, &rc, sizeof rc);
		R(0xb83080) = 0x00100000, R(0xb83084) = 0x10, R(0xb83088) = 0x00021003, R(0xb83090) = 0x80000302;
		return;
	}
	win_out();
	host_run();
	win_in();
}

static void copy_final_checks(int r)
{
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
	printf("[FAUX] RM : %d allocations, %d commandes, %d libérations ; GPU : %u sonnettes, %u entrées GPFIFO, %u "
	       "LAUNCH_DMA, %u sémaphores, %u TLB, %u traductions (%u fautes)\n", rm_allocs, rm_ctrls, rm_frees, doorbells,
	       gp_done, launches, sems, tlb_flushes, walks, walk_faults);
	if (fault_mode >= 10) {
		CHECK(r == 1, "rc %d après une faute", r);
		return;
	}
	CHECK(r == 0, "rc %d", r);
	CHECK(doorbells == 2 && gp_done == 2 && launches == 2 + 2 * COPY_BW_N && sems == 5 && tlb_flushes == 1 && !walk_faults,
	      "compteurs");
	CHECK(fch.gp_get == 2 && fv32(fch.userd + 0x88) == 2, "GP_GET");
	CHECK(R(0x100c10) == 0, "page de vidage pas remise (%08x)", R(0x100c10));
	CHECK(!memcmp(fvram + K.b.addr, K.a.cpu, COPY_SIZE), "B (fausse VRAM) != A");
	CHECK(!memcmp(K.c.cpu, K.a.cpu, COPY_SIZE), "C != A");
}
