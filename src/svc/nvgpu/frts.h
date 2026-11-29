/* frts.h - inclus par nvgpu.c (ses registres, sa copie du VBIOS, open_gpu) : l'étape 2a de
 * docs/etude/NVIDIA-T1200.md, « nvgpu frts ». Ligne à ligne d'après nouveau (Linux, drivers/gpu/drm/nouveau/nvkm) :
 *	subdev/gsp/tu102.c   tu102_gsp_oneinit (la disposition du haut de la VRAM), tu102_gsp_fwsec_load_bld
 *	subdev/gsp/fwsec.c   nvkm_gsp_fwsec_init / _v2 / _patch / _frts
 *	falcon/gm200.c       gm200_flcn_fw_load, gm200_flcn_fw_boot, gm200_flcn_disable / _enable, les PIO
 *	falcon/gp102.c       gp102_flcn_reset_eng
 * FWSEC est un micrologiciel « haute sécurité » signé par NVIDIA, dans le VBIOS de la carte : le falcon GSP ne le
 * lance que si sa signature est bonne ; il lit le VBIOS lui-même et pose la région protégée WPR2 avec, au-dessus,
 * FRTS (les tables de puissance). Nous ne faisons que le copier, le patcher (la commande et l'adresse de FRTS,
 * hors de la partie signée) et le charger. */

#define FLCN (FALCON_GSP)

static u32 frd(u32 r) { return rd(FLCN + r); }
static void fwr(u32 r, u32 v) { wr(FLCN + r, v); }
static void fmask(u32 r, u32 m, u32 v) { mask(FLCN + r, m, v); }

/* attendre (sans horloge fine : par pas de 1 ms) que (frd(r) & m) == v -> 0, ou -1 après ms millisecondes */
static int fwait(u32 r, u32 m, u32 v, int ms)
{
	for (int i = 0; i <= ms; i++) {
		if ((frd(r) & m) == v)
			return 0;
		sys_sleep(1);
	}
	return -1;
}

/* gp102_flcn_reset_eng + gm200_flcn_reset_wait_mem_scrubbing */
static int flcn_reset_eng(void)
{
	fmask(FLCN_ENGINE, 1, 1);
	sys_sleep(1); /* (nouveau : udelay(10)) */
	fmask(FLCN_ENGINE, 1, 0);
	if (fwait(FLCN_DMACTL, 0x6, 0, 20) < 0) {
		slog("falcon GSP : la mémoire ne finit pas son effacement (DMACTL %08x)\n", frd(FLCN_DMACTL));
		return -1;
	}
	return 0;
}

/* nvkm_falcon_reset : gm200_flcn_disable puis gm200_flcn_enable (sans select, sans reset_pmc : le GSP de Turing) */
static int flcn_reset(void)
{
	fmask(0x048, 0x3, 0);
	fwr(FLCN_IRQMCLR, 0xffffffff);
	if (flcn_reset_eng() < 0)
		return -1;
	if (flcn_reset_eng() < 0)
		return -1;
	fwr(0x084, rd(NV_PMC_BOOT_0));
	return 0;
}

/* les PIO de gm200 : IMEM par blocs de 256 octets étiquetés, DMEM en mots */
static void flcn_imem_wr(const u8 *img, u32 base, u32 len, u32 tag)
{
	fwr(0x180, (1u << 24) | base);
	for (u32 o = 0; o < len; o += 256) {
		fwr(0x188, tag++);
		for (u32 k = 0; k < 256 && o + k < len; k += 4)
			fwr(0x184, img[o + k] | img[o + k + 1] << 8 | img[o + k + 2] << 16 | (u32)img[o + k + 3] << 24);
	}
}

static void flcn_dmem_wr(const u8 *img, u32 base, u32 len)
{
	fwr(0x1c0, (1u << 24) | base);
	for (u32 k = 0; k < len; k += 4)
		fwr(0x1c4, img[k] | img[k + 1] << 8 | img[k + 2] << 16 | (u32)img[k + 3] << 24);
}

static void put32(u8 *p, u32 v)
{
	p[0] = (u8)v;
	p[1] = (u8)(v >> 8);
	p[2] = (u8)(v >> 16);
	p[3] = (u8)(v >> 24);
}

static u32 get32(const u8 *p)
{
	return p[0] | p[1] << 8 | p[2] << 16 | (u32)p[3] << 24;
}

/* le chargeur des falcons (acr/bl.bin de linux-firmware, nvidia/tu116 : le TU117 prend celui du TU116) :
 * nvfw_bin_hdr puis nvfw_bl_desc -> son code (boot), son adresse (start_tag << 8) */
static u8 bl_file[4096];
static const u8 *bl_code;
static u32 bl_size, bl_addr;

static int load_bl(void)
{
	long fd = sys_open(FW_BL, O_READ);
	if (fd < 0) {
		slog("chargeur des falcons %s illisible (%ld) : il vient avec pc (firmware/pc/nvidia)\n", FW_BL, fd);
		return -1;
	}
	long n = sys_read(fd, bl_file, sizeof bl_file);
	sys_close(fd);
	if (n < 24 || get32(bl_file) != 0x10de) {
		slog("%s : %ld octets, en-tête %08x : pas un binaire de NVIDIA\n", FW_BL, n, n >= 4 ? get32(bl_file) : 0);
		return -1;
	}
	u32 hdr_off = get32(bl_file + 12), data_off = get32(bl_file + 16);
	if (hdr_off + 24 > (u32)n) {
		slog("%s : en-tête hors du fichier\n", FW_BL);
		return -1;
	}
	u32 start_tag = get32(bl_file + hdr_off), code_off = get32(bl_file + hdr_off + 8),
	    code_size = get32(bl_file + hdr_off + 12);
	if (!code_size || code_size & 0xff || data_off + code_off + code_size > (u32)n) {
		slog("%s : code %x+%x hors du fichier ou pas en blocs de 256 octets\n", FW_BL, code_off, code_size);
		return -1;
	}
	bl_code = bl_file + data_off + code_off;
	bl_size = code_size;
	bl_addr = start_tag << 8;
	slog("chargeur des falcons : %s, %u octets de code, adresse %05x\n", FW_BL, bl_size, bl_addr);
	return 0;
}

/* la disposition du haut de la VRAM (tu102_gsp_oneinit) : l'espace de travail du VBIOS, puis FRTS (1 Mo) juste
 * dessous, aligné sur 128 Ko */
static u64 fb_size, ws_addr, frts_addr;

static int layout(void)
{
	u32 m = rd(NV_PFB_MEM_RANGE);
	u64 lmag = (m >> 4) & 0x3f, lsca = m & 0xf;
	fb_size = lmag << (lsca + 20);
	if (m & 0x40000000)
		fb_size = fb_size / 16 * 15;
	if (fb_size < (64ull << 20) || fb_size > (64ull << 30)) {
		slog("VRAM de %lu Mo (0x100ce0 = %08x) : invraisemblable, arrêt\n", (unsigned long)(fb_size >> 20), m);
		return -1;
	}
	/* tu102_gsp_vga_workspace_addr (le TU117 a un moteur d'affichage) */
	const u64 base = fb_size - 0x100000;
	u32 w = rd(NV_VGA_WORKSPACE);
	if (!(w & 0x8))
		ws_addr = base;
	else {
		u64 a = (u64)(w & 0xffffff00) << 8;
		ws_addr = a < base ? fb_size - 0x20000 : a;
	}
	frts_addr = (ws_addr & ~0x1ffffull) - 0x100000;
	slog("VRAM %lu Mo ; espace de travail du VBIOS à %lx (0x625f04 = %08x) ; FRTS : %lx .. %lx (1 Mo)\n",
	     (unsigned long)(fb_size >> 20), (unsigned long)ws_addr, w, (unsigned long)frts_addr,
	     (unsigned long)(frts_addr + 0x100000));
	return 0;
}

/* FWSEC (descripteur v2 du VBIOS, nvkm_gsp_fwsec_v2) : l'image (IMEM puis DMEM) copiée en mémoire DMA, patchée */
struct fwsec {
	u32 imem_phys, imem_load, imem_sec_base, imem_sec_size, dmem_off, dmem_phys, dmem_load, if_off;
	u8 *img;	/* la copie, en mémoire DMA (non cachée) */
	u64 phys;	/* son adresse physique, que le chargeur lit par DMA */
	u32 len;
};

static int fwsec_build(struct fwsec *f)
{
	if (!fwsec_desc) {
		slog("FWSEC (entrée 0x85) introuvable dans le VBIOS : arrêt\n");
		return -1;
	}
	u32 d = fwsec_desc, h = r32(d);
	u32 size = h >> 16, vers = (h >> 8) & 0xff;
	if (!(h & 1) || vers != 2) {
		slog("FWSEC : descripteur %08x : version %u (seule la 2 est faite ici, celle du ZBook)\n", h, vers);
		return -1;
	}
	f->if_off = r32(d + 0x10);
	f->imem_phys = r32(d + 0x14);
	f->imem_load = r32(d + 0x18);
	f->imem_sec_base = r32(d + 0x20);
	f->imem_sec_size = r32(d + 0x24);
	f->dmem_off = r32(d + 0x28);
	f->dmem_phys = r32(d + 0x2c);
	f->dmem_load = r32(d + 0x30);
	f->len = f->imem_load + f->dmem_load;
	slog("FWSEC v2 à %05x : IMEM %x octets (non sûr %x à %x, sûr %x à %x), DMEM %x octets à +%x, interface +%x\n", d,
	     f->imem_load, f->imem_load - f->imem_sec_size, f->imem_phys, f->imem_sec_size, f->imem_sec_base,
	     f->dmem_load, f->dmem_off, f->if_off);
	if (f->imem_sec_size > f->imem_load || f->dmem_off != f->imem_load || f->len > 0x40000 ||
	    d + size + f->len > PROM_SIZE || f->if_off + 4 > f->dmem_load) {
		slog("FWSEC : tailles incohérentes : arrêt\n");
		return -1;
	}
	u32 alloc = (f->len + 0xfff) & ~0xfffu;
	long ph = 0;
	long va = korin_sys2(SYS_DMA_ALLOC, alloc, &ph);
	if (va < 0) {
		slog("pas de mémoire DMA pour FWSEC (%ld)\n", va);
		return -1;
	}
	f->img = (u8 *)va;
	f->phys = (u64)ph;
	memset(f->img, 0, alloc);
	memcpy(f->img, rom + d + size, f->len);

	/* nvkm_gsp_fwsec_patch : l'en-tête de l'interface, l'application DMEMMAPPER (4), la commande FRTS (0x15) */
	u8 *dmem = f->img + f->dmem_off;
	u8 *hdr = dmem + f->if_off;
	u8 ver = hdr[0], hlen = hdr[1], elen = hdr[2], cnt = hdr[3];
	if (ver != 1 || elen < 8 || f->if_off + hlen + (u32)cnt * elen > f->dmem_load) {
		slog("FWSEC : interface version %u, en-tête %u, %u entrées de %u : inattendu, arrêt\n", ver, hlen, cnt, elen);
		return -1;
	}
	u32 dm = 0;
	for (u32 i = 0; i < cnt; i++) {
		u8 *app = hdr + hlen + i * elen;
		if (get32(app) == 4) {
			dm = get32(app + 4);
			break;
		}
	}
	if (!dm || dm + 0x40 > f->dmem_load || get32(dmem + dm) != 0x50414d44) {
		slog("FWSEC : DMEMMAPPER introuvable ou sans signature « DMAP » (+%x) : arrêt\n", dm);
		return -1;
	}
	u8 *map = dmem + dm;
	u32 cmd_in = get32(map + 0x08), cmd_in_size = get32(map + 0x0c);
	if (cmd_in_size < 44 || cmd_in + 44 > f->dmem_load) {
		slog("FWSEC : tampon de commande %x (+%x) trop petit ou hors de la DMEM : arrêt\n", cmd_in_size, cmd_in);
		return -1;
	}
	slog("FWSEC : DMEMMAPPER à +%x (version %u), commande initiale %x -> 0x15 (FRTS), tampon de commande +%x (%x)\n",
	     dm, map[4] | map[5] << 8, get32(map + 0x2c), cmd_in, cmd_in_size);
	put32(map + 0x2c, 0x15);
	u8 *c = dmem + cmd_in;
	memset(c, 0, 44);
	put32(c + 0, 1);	/* read_vbios : version 1, en-tête 24, adresse 0, taille 0, drapeaux 2 */
	put32(c + 4, 24);
	put32(c + 20, 2);
	put32(c + 24, 1);	/* frts_region : version 1, en-tête 20, adresse et taille en pages de 4 Ko, type 2 (FB) */
	put32(c + 28, 20);
	put32(c + 32, (u32)(frts_addr >> 12));
	put32(c + 36, 0x100000 >> 12);
	put32(c + 40, 2);
	slog("FWSEC : copié en mémoire DMA (%lx physique, %u octets), patché\n", (unsigned long)f->phys, f->len);
	return 0;
}

/* gm200_flcn_fw_load (sans instance) avec le chargeur, puis tu102_gsp_fwsec_load_bld, puis gm200_flcn_fw_boot */
static int fwsec_run(struct fwsec *f)
{
	u32 code_limit = (frd(FLCN_HWCFG) & 0x1ff) << 8;
	if (code_limit < bl_size + 0x1000) {
		slog("falcon GSP : IMEM de %x octets (HWCFG %08x) : trop petite\n", code_limit, frd(FLCN_HWCFG));
		return -1;
	}
	slog("falcon GSP : remise à zéro\n");
	if (flcn_reset() < 0)
		return -1;
	fmask(FLCN_FBIF_CTL, 0x80, 0x80);
	fwr(FLCN_DMACTL, 0);
	flcn_imem_wr(bl_code, code_limit - bl_size, bl_size, bl_addr >> 8);
	/* flcn_bl_dmem_desc_v2 (paquetée, 84 octets) : où le chargeur prend l'image par DMA (PHYS_SYS_NCOH = 4) */
	u8 desc[84];
	memset(desc, 0, sizeof desc);
	put32(desc + 32, 4);
	put32(desc + 36, (u32)f->phys);
	put32(desc + 40, (u32)(f->phys >> 32));
	put32(desc + 44, f->imem_phys);
	put32(desc + 48, f->imem_load - f->imem_sec_size);
	put32(desc + 52, f->imem_sec_base);
	put32(desc + 56, f->imem_sec_size);
	put32(desc + 60, 0);
	u64 data = f->phys + f->dmem_off;
	put32(desc + 64, (u32)data);
	put32(desc + 68, (u32)(data >> 32));
	put32(desc + 72, f->dmem_load);
	fmask(FLCN_FBIF_TRANSCFG + 4 * 4, 0x7, 0x5);
	flcn_dmem_wr(desc, 0, sizeof desc);
	slog("falcon GSP : chargeur en IMEM à %x, descripteur en DMEM ; lancement (boîte 0 = 0)\n", code_limit - bl_size);
	fwr(FLCN_MAILBOX0, 0);
	fwr(FLCN_BOOTVEC, bl_addr);
	fwr(FLCN_CPUCTL, 0x2);
	int t = fwait(FLCN_CPUCTL, 0x10, 0x10, 2000);
	u32 mb0 = frd(FLCN_MAILBOX0), mb1 = frd(FLCN_MAILBOX1);
	slog("falcon GSP : %s ; CPUCTL %08x, boîtes %08x %08x\n", t < 0 ? "PAS ARRÊTÉ après 2 s" : "arrêté",
	     frd(FLCN_CPUCTL), mb0, mb1);
	if (t < 0 || mb0 != 0)
		return -1;
	return 0;
}

static int frts(void)
{
	int o = open_gpu();
	if (o == 0 || o == -1)
		return o ? 1 : 0;
	int rc = 1;
	if (o < 0)
		goto out;
	u32 b0 = rd(NV_PMC_BOOT_0);
	if (((b0 >> 20) & 0x1f0) != 0x160) {
		slog("puce %03x : pas un Turing, arrêt (FWSEC-FRTS est fait ici pour Turing seulement)\n", (b0 >> 20) & 0x1ff);
		goto out;
	}
	u32 lo = rd(NV_WPR2_LO), hi = rd(NV_WPR2_HI);
	if (hi) {
		slog("WPR2 déjà en place (%08x .. %08x) : rien à faire ; pour recommencer, ÉTEINDRE le PC\n", lo, hi);
		rc = 0;
		goto out;
	}
	/* devinit/tu102.c, tu102_devinit_wait : le GPU a fini son propre démarrage (GFW_BOOT : 0x118128 bit 0, puis
	 * 0x118234 = 0xff), sinon nouveau n'y touche pas */
	int gfw = -1;
	for (int i = 0; i < 2050 && gfw < 0; i++) {
		if ((rd(0x118128) & 1) && (rd(0x118234) & 0xff) == 0xff)
			gfw = i;
		else
			sys_sleep(1);
	}
	slog("démarrage du GPU (GFW) : 0x118128 = %08x, 0x118234 = %08x : %s\n", rd(0x118128), rd(0x118234),
	     gfw < 0 ? "PAS FINI après 2 s" : "fini");
	if (gfw < 0)
		goto out;
	u32 cpuctl = frd(FLCN_CPUCTL), riscv = frd(FLCN_RISCV_ACTIVE);
	slog("falcon GSP : CPUCTL %08x, RISC-V %08x\n", cpuctl, riscv);
	if (!(cpuctl & 0x10) || (riscv & 1)) {
		slog("le falcon GSP n'est pas arrêté, ou tourne en RISC-V : un autre pilote l'a lancé ? arrêt\n");
		goto out;
	}
	/* le VBIOS (comme la sonde), FWSEC, le chargeur, la disposition */
	if (!read_prom()) {
		u32 shadow = cfg(CFG_ROM_SHADOW, 4);
		if (!want_rom) {
			slog("VBIOS : la fenêtre PROM ne rend rien ; relancer avec « nvgpu frts rom »\n");
			goto out;
		}
		pci_cfg_write(P.addr, CFG_ROM_SHADOW, 4, shadow & ~1u);
		int ok = read_prom();
		pci_cfg_write(P.addr, CFG_ROM_SHADOW, 4, shadow);
		if (!ok) {
			slog("VBIOS illisible : arrêt\n");
			goto out;
		}
	}
	u32 size = show_images();
	show_bit(size && size <= PROM_SIZE ? size : PROM_SIZE);
	if (layout() < 0 || load_bl() < 0)
		goto out;
	struct fwsec f;
	memset(&f, 0, sizeof f);
	if (fwsec_build(&f) < 0)
		goto out;
	/* le chargeur lit FWSEC en mémoire du PC : il faut la maîtrise du bus (commande PCI, bit 2), rendue à la fin */
	if (!(cfg(CFG_CMD, 2) & 0x4)) {
		slog("commande PCI %04x : maîtrise du bus mise pour l'essai\n", cfg(CFG_CMD, 2));
		pci_cfg_write(P.addr, CFG_CMD, 2, cfg(CFG_CMD, 2) | 0x6);
	}
	slog("--- écritures dans le GPU à partir d'ici ---\n");
	int r = fwsec_run(&f);
	u32 err = rd(NV_FWSEC_ERR);
	lo = rd(NV_WPR2_LO);
	hi = rd(NV_WPR2_HI);
	slog("FWSEC : erreur (0x001438) %08x -> %04x ; WPR2 %08x .. %08x\n", err, err >> 16, lo, hi);
	if (r == 0 && !(err >> 16) && hi) {
		slog("RÉUSSI : WPR2 posé par FWSEC-FRTS (%lx .. %lx). Étape suivante : booter sur SEC2. Pour revenir à "
		     "l'état d'avant : ÉTEINDRE le PC (pas redémarrer).\n", (unsigned long)((u64)(lo & ~0xfu) << 8),
		     (unsigned long)((u64)(hi & ~0xfu) << 8));
		rc = 0;
	} else
		slog("ÉCHEC de FWSEC-FRTS : envoyer ce journal ; ÉTEINDRE le PC avant un nouvel essai\n");
out:
	close_gpu(rc, "de FWSEC-FRTS");
	return rc;
}
