/* nvgpu - la NVIDIA du PC (T1200 Laptop, Turing TU117), étape 1 de docs/etude/NVIDIA-T1200.md : une SONDE
 * lancée à la main seulement (ni hwmanager, ni drivers.txt), en LECTURE SEULE :
 *
 *	sudo nvgpu probe     (au Terminal ; un compte ne fait pas lancer un service de /sys/svc : E33)
 *	nvgpu probe          la fonction PCI (identité, BAR, énergie, lien PCIe), l'identité de la puce (PMC_BOOT_0),
 *	                     la VRAM vue du GPU, l'état de WPR2, des falcons GSP, SEC2 et PMU, la table des moteurs ;
 *	                     le VBIOS lu par la fenêtre PROM de la BAR0 : ses images (x86, EFI, NVIDIA), la table BIT et
 *	                     ses entrées (celle de FWSEC, l'étape 2), copié dans /home/public/nvgpu-vbios.rom
 *	nvgpu probe rom      la même, mais si la fenêtre PROM ne rend rien, coupe le reflet de la ROM (bit 0 de la
 *	                     configuration 0x50, comme nouveau) le temps de la lire, puis le remet : la SEULE écriture
 *	  -v                 chaque registre lu au journal
 *
 * Ce qu'elle écrit : rien dans le GPU ; le registre de commande PCI (pris par pcid, rendu tel qu'il était) ; avec
 * « rom », le bit 0 de la configuration 0x50 (remis tel qu'il était). Si le GPU n'est pas en D0 (alimenté), elle
 * s'arrête sans rien toucher. Lancée depuis /bin (sans droits), elle se fait lancer par init2 et recopie ses
 * lignes au Terminal (sysfront). Pour le PC seulement (svc.conf : arch = x86_64).
 *
 * Étape 2a, la première qui ÉCRIT dans le GPU :
 *	sudo nvgpu frts      FWSEC-FRTS, comme nouveau (gsp/tu102.c, gsp/fwsec.c, falcon/gm200.c) : la disposition du
 *	                     haut de la VRAM (FRTS : 1 Mo sous l'espace de travail du VBIOS), FWSEC pris dans le VBIOS
 *	                     (entrée 0x85 de la table des falcons, descripteur v2) et patché (commande 0x15 et la région
 *	                     FRTS), chargé sur le falcon GSP par son chargeur (/lib/firmware/nvidia/tu116/acr/bl.bin, qui
 *	                     lit l'image par DMA en mémoire du PC), lancé ; puis l'erreur de FWSEC (0x001438) et WPR2
 *	                     (0x1fa824/828). Le micrologiciel est signé par NVIDIA : il fait le travail, nous le chargeons.
 *	                     Refuse si WPR2 est déjà en place, si le falcon GSP n'est pas arrêté ou est en RISC-V. WPR2
 *	                     reste en place jusqu'à l'extinction : après l'essai, ÉTEINDRE le PC (pas redémarrer).
 *
 * Étape 2b, GSP-RM (gsp.h), d'un GPU tout juste allumé (WPR2 pas en place : sinon refusé) :
 *	sudo nvgpu gsp       comme nouveau (gsp/tu102.c, rm/r535/gsp.c et rpc.c) avec le micrologiciel 535.113.01 de
 *	                     linux-firmware (/lib/firmware/nvidia/tu116/gsp/ : gsp, bootloader, booter_load,
 *	                     booter_unload) : FWSEC-FRTS, puis booter_load sur SEC2, qui lance GSP-RM sur le RISC-V du
 *	                     GSP ; les deux RPC d'avant le démarrage (système, registre), le séquenceur, GSP_INIT_DONE,
 *	                     GET_GSP_STATIC_INFO ; puis l'arrêt : UNLOADING_GUEST_DRIVER, remise à zéro du GSP,
 *	                     FWSEC-SB, booter_unload (WPR2 levé). Chaque étape numérotée au journal, copié aussi dans
 *	                     /home/public/nvgpu-gsp.log (et, en cas d'échec, les journaux de libos à côté). Si WPR2 reste
 *	                     en place à la fin : ÉTEINDRE le PC (pas redémarrer).
 *
 * Étape 3, le premier travail du GPU (copy.h, avec rmobj.h, mmu.h, chan.h) :
 *	sudo nvgpu copy      GSP-RM démarré comme « gsp », puis, comme nouveau en client de GSP-RM (rm/r535 : alloc.c,
 *	                     ctrl.c, client.c, device.c, vmm.c, fifo.c, ce.c) : la table des moteurs, un client, son
 *	                     appareil et son sous-appareil, un espace d'adressage « externe » (FERMI_VASPACE_A) dont nous
 *	                     écrivons les tables de pages (GP100, pages de 4 Ko ; en VRAM par PRAMIN, ou « ptsys » : en
 *	                     mémoire du PC), un canal TURING_CHANNEL_GPFIFO_A sur un moteur de copie (bloc d'instance et
 *	                     USERD en VRAM), l'objet TURING_DMA_COPY_A ; une copie A -> B (VRAM) -> C de 1 Mo vérifiée
 *	                     octet pour octet, le débit ; puis tout est libéré et GSP-RM arrêté comme « gsp ». Journal :
 *	                     /home/public/nvgpu-copy.log. « chid=N » : un autre numéro de canal (0 par défaut).
 *
 * Étape 4, le service (svc.h, avec vram.h, pgt.h, gr.h ; protocole : nvgpu_proto.h) :
 *	sudo nvgpu start     GSP-RM démarré une fois (comme « gsp »), le contexte doré du moteur graphique (gr.h,
 *	                     r535_gr_oneinit), un canal de copie à lui (la VRAM remise à zéro), puis le service
 *	                     « nvgpu » : pour chaque client, des appareils (espace d'adressage du GPU, tables tenues
 *	                     ici), de la VRAM, des liaisons, des contextes (canal de copie, ou canal GR avec copie, 2D,
 *	                     3D, M2MF et calcul), des lots et leurs barrières ; jusqu'à « sudo nvgpu stop ». Journal :
 *	                     /home/public/nvgpu-service.log. « hang=ms » : un lot plus long perd son contexte (20 s).
 *	                     « serve » : la même chose, pour hwmanager (la ligne de drivers.txt est en commentaire).
 *	nvgpu test           un client d'essai, depuis n'importe quel compte (test.h) ; /home/public/nvgpu-test.log
 *	nvgpu status         l'état du service ; « sudo nvgpu stop » : l'arrêt propre (tout rendu, GSP-RM arrêté).
 * Tant que le service tourne, probe, frts, gsp et copy refusent (ils prennent le GPU eux-mêmes ; pcid aussi le
 * refuserait), et le service refuse de démarrer si l'une d'elles tient le GPU. */
#include "korinrt.h"
#include "pci.h"
#include "sysfront.h"
#include "caller.h"
#include "nvgpu_proto.h"

#define BAR0_SIZE (16ul << 20)
#define PROM_OFF 0x300000u
#define PROM_SIZE (1u << 20)

/* ---- registres (Turing, d'après nouveau : drivers/gpu/drm/nouveau/nvkm) */
#define NV_PMC_BOOT_0 0x000000
#define NV_PMC_ENABLE 0x000200
#define NV_PMC_BOOT_42 0x000a00
#define NV_PBUS_PCI_MIRROR 0x088000 /* la configuration PCI, en reflet dans la BAR0 */
#define NV_PFB_MEM_RANGE 0x100ce0   /* la VRAM (gp100_ram : lower_mag, lower_scale, ECC) */
#define NV_WPR2_LO 0x1fa824
#define NV_WPR2_HI 0x1fa828
#define NV_PTOP_DEVICE_INFO 0x022700 /* 64 mots : la table des moteurs */
#define FALCON_GSP 0x110000
#define FALCON_SEC2 0x840000
#define FALCON_PMU 0x10a000
#define FLCN_MAILBOX0 0x040
#define FLCN_MAILBOX1 0x044
#define FLCN_OS 0x080
#define FLCN_CPUCTL 0x100
#define FLCN_HWCFG 0x108
#define FLCN_HWCFG2 0x0f4

/* étape 2a (FWSEC-FRTS) */
#define NV_FWSEC_ERR 0x001438	/* 0x001400 + 0xe * 4 : l'erreur de FRTS dans les 16 bits du haut */
#define NV_VGA_WORKSPACE 0x625f04 /* l'espace de travail du VBIOS (affichage), bit 3 : valide */
#define FLCN_IRQMCLR 0x014
#define FLCN_DMACTL 0x10c
#define FLCN_BOOTVEC 0x104
#define FLCN_RISCV_ACTIVE 0x1240 /* addr2 (0x1000) + 0x240, bit 0 : le cœur RISC-V tourne (tu102_flcn_riscv_active) */
#define FLCN_ENGINE 0x3c0
#define FLCN_FBIF_CTL 0x624
#define FLCN_FBIF_TRANSCFG 0x600
#define FW_BL "/lib/firmware/nvidia/tu116/acr/bl.bin"

/* le journal : slog, et pour « gsp » aussi une copie en mémoire (tee), écrite à la fin dans un fichier */
static char *tee;
static u32 tee_len, tee_max;

/* les commandes qui parlent au service (test, status, stop) tournent dans le Terminal : au bureau, leurs lignes vont
 * aussi à la sortie standard (vslog ne l'écrit que dans un tube), comme intelgpu */
static int front_stdout;

static void nvlog(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void nvlog(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	if (tee && tee_len + 1 < tee_max) {
		va_list aq;
		va_copy(aq, ap);
		int n = vsnprintf(tee + tee_len, tee_max - tee_len, fmt, aq);
		va_end(aq);
		if (n > 0)
			tee_len += (u32)n < tee_max - tee_len - 1 ? (u32)n : tee_max - tee_len - 1;
	}
	if (front_stdout) {
		char b[480];
		va_list aq;
		va_copy(aq, ap);
		int n = snprintf(b, sizeof b, "nvgpu : ");
		n += vsnprintf(b + n, sizeof b - n, fmt, aq);
		va_end(aq);
		sys_write(1, b, (u64)(n < (int)sizeof b ? n : (int)sizeof b - 1));
	}
	vslog(fmt, ap);
	va_end(ap);
}
#define slog nvlog

#define CFG_CMD 0x04
#define CFG_ROM 0x30
#define CFG_ROM_SHADOW 0x50

static struct pci_info P;
static char where[16];
static volatile u8 *mmio;
static int verbose, want_rom;
static u16 cmd_before;

static u32 rd(u32 off)
{
	u32 v = *(volatile u32 *)(mmio + off);
	if (verbose)
		slog("lit %06x -> %08x\n", off, v);
	return v;
}

#ifndef WR_HOOK /* (le banc d'essai sur PC s'en sert pour voir chaque coup de sonnette) */
#define WR_HOOK(off, v) ((void)0)
#endif

static void wr(u32 off, u32 v)
{
	if (verbose)
		slog("écrit %06x <- %08x\n", off, v);
	*(volatile u32 *)(mmio + off) = v;
	WR_HOOK(off, v);
}

static void mask(u32 off, u32 m, u32 v)
{
	wr(off, (rd(off) & ~m) | v);
}

static u32 cfg(unsigned off, unsigned size)
{
	return (u32)pci_cfg_read(P.addr, off, size);
}

static const char *gen_name(u32 boot0)
{
	switch ((boot0 >> 20) & 0x1f0) { /* (l'architecture : 0x167 = TU117 est un Turing) */
	case 0x160: return "Turing (TU10x/TU11x)";
	case 0x170: return "Ampere (GA10x)";
	case 0x190: return "Ada (AD10x)";
	case 0x140: return "Volta";
	case 0x130: return "Pascal";
	default: return "?";
	}
}

/* la fonction NVIDIA : un contrôleur d'affichage (0x0300) ou 3D (0x0302), vendeur 10de */
static int find(void)
{
	long r = pci_open(3000);
	if (r < 0) {
		slog("service pci absent (%ld) : pcid ne tourne pas ?\n", r);
		return -1;
	}
	long from = 0;
	struct pci_info f;
	int found = 0;
	while (pci_find_class(0x030000, 0xFF0000, &from, &f) == 0) {
		char a[16];
		pci_format_addr(f.addr, a);
		if (f.vendor != 0x10DE) {
			slog("affichage %04x:%04x à %s : pas NVIDIA, laissé\n", f.vendor, f.device, a);
			continue;
		}
		if (found)
			continue;
		P = f;
		memcpy(where, a, sizeof a);
		found = 1;
	}
	if (!found)
		slog("pas de GPU NVIDIA (aucune fonction d'affichage 10de) : éteint (D3cold) ou caché par le BIOS ?\n");
	return found;
}

static void show_pci(void)
{
	slog("%s : %04x:%04x rév. %02x, classe %02x%02x%02x, sous-système %04x:%04x, %s\n", where, P.vendor, P.device,
	     P.rev, P.cls, P.sub, P.prog, P.svid, P.ssid, P.device == 0x1FBC ? "T1200 Laptop (TU117GLM)" : "?");
	for (int i = 0; i < 6; i++) {
		if (!P.bar[i] && !P.bar_size[i])
			continue;
		slog("BAR%d : %lx, %lu Ko%s%s%s\n", i, (unsigned long)P.bar[i], (unsigned long)(P.bar_size[i] >> 10),
		     P.bar_flags[i] & PCI_BAR_IO ? ", E/S" : "", P.bar_flags[i] & PCI_BAR_64 ? ", 64 bits" : "",
		     P.bar_flags[i] & PCI_BAR_PREFETCH ? ", préchargeable" : "");
	}
	slog("ROM d'extension (0x30) : %08x ; commande %04x, état %04x\n", cfg(CFG_ROM, 4), cfg(CFG_CMD, 2),
	     cfg(0x06, 2));
	slog("MSI %s (%u vecteurs, %s), MSI-X %s (%u entrées)\n", P.cap_msi ? "oui" : "non", P.msi_max,
	     P.msi_64 ? "64 bits" : "32 bits", P.cap_msix ? "oui" : "non", P.msix_count);
	if (P.cap_pcie) {
		u32 lcap = cfg(P.cap_pcie + 0x0c, 4), lsta = cfg(P.cap_pcie + 0x12, 2);
		slog("PCIe : lien %u.%u GT/s x%u (possible : génération %u x%u)\n",
		     (lsta & 15) == 1 ? 2 : (lsta & 15) == 2 ? 5 : (lsta & 15) == 3 ? 8 : (lsta & 15) == 4 ? 16 : 0,
		     (lsta & 15) == 1 ? 5 : 0, (lsta >> 4) & 0x3f, lcap & 15, (lcap >> 4) & 0x3f);
	}
}

/* -> l'état d'énergie (0 à 3), -1 sans capacité */
static int power_state(void)
{
	if (!P.cap_pm)
		return -1;
	return (int)(cfg(P.cap_pm + 4, 2) & 3);
}

static void show_chip(void)
{
	u32 b0 = rd(NV_PMC_BOOT_0), b42 = rd(NV_PMC_BOOT_42), en = rd(NV_PMC_ENABLE);
	slog("PMC_BOOT_0 %08x : puce %03x (%s), révision %02x ; BOOT_42 %08x ; PMC_ENABLE %08x\n", b0,
	     (b0 >> 20) & 0x1ff, gen_name(b0), b0 & 0xff, b42, en);
	u32 m = rd(NV_PFB_MEM_RANGE);
	u64 lmag = (m >> 4) & 0x3f, lsca = m & 0xf, size = lmag << (lsca + 20);
	if (m & 0x40000000)
		size = size / 16 * 15;
	slog("VRAM (0x100ce0 = %08x) : %lu Mo%s\n", m, (unsigned long)(size >> 20), m & 0x40000000 ? " (ECC)" : "");
	u32 lo = rd(NV_WPR2_LO), hi = rd(NV_WPR2_HI);
	slog("WPR2 : %08x .. %08x (%s)\n", lo, hi, hi ? "déjà en place" : "pas encore : FWSEC-FRTS à faire, étape 2");
	slog("démarrage du GPU (GFW) : 0x118128 = %08x, 0x118234 = %08x (fini : bit 0 et ff)\n", rd(0x118128),
	     rd(0x118234));
	static const struct { const char *name; u32 base; } fl[] = {
		{"GSP", FALCON_GSP}, {"SEC2", FALCON_SEC2}, {"PMU", FALCON_PMU}};
	for (int i = 0; i < 3; i++) {
		u32 b = fl[i].base;
		slog("falcon %-4s (%06x) : CPUCTL %08x HWCFG %08x HWCFG2 %08x OS %08x boîtes %08x %08x\n", fl[i].name, b,
		     rd(b + FLCN_CPUCTL), rd(b + FLCN_HWCFG), rd(b + FLCN_HWCFG2), rd(b + FLCN_OS), rd(b + FLCN_MAILBOX0),
		     rd(b + FLCN_MAILBOX1));
	}
	char line[400];
	int n = 0, k = 0;
	for (int i = 0; i < 64; i++) {
		u32 v = rd(NV_PTOP_DEVICE_INFO + i * 4);
		if (!v)
			continue;
		n += snprintf(line + n, sizeof line - n, " %02d:%08x", i, v);
		if (++k % 6 == 0) {
			slog("moteurs (PTOP) :%s\n", line);
			n = 0;
		}
	}
	if (n)
		slog("moteurs (PTOP) :%s\n", line);
}

/* ---- le VBIOS */
static u8 rom[PROM_SIZE];

static int read_prom(void)
{
	for (u32 i = 0; i < PROM_SIZE; i += 4) {
		u32 v = *(volatile u32 *)(mmio + PROM_OFF + i);
		rom[i] = (u8)v;
		rom[i + 1] = (u8)(v >> 8);
		rom[i + 2] = (u8)(v >> 16);
		rom[i + 3] = (u8)(v >> 24);
	}
	return rom[0] == 0x55 && rom[1] == 0xAA;
}

static u16 r16(u32 o)
{
	return (u16)(rom[o] | rom[o + 1] << 8);
}
static u32 r32(u32 o)
{
	return rom[o] | rom[o + 1] << 8 | rom[o + 2] << 16 | (u32)rom[o + 3] << 24;
}

/* une image à o (nouveau, pcir.c) : en-tête 55AA, 77BB ou « VN » (les images de NVIDIA), structure « PCIR », « RGIS »
 * ou « NPDS » -> sa position, 0 sinon */
static u32 pcir_at(u32 o)
{
	if (o + 0x1a >= PROM_SIZE)
		return 0;
	u16 sig = r16(o);
	if (sig != 0xAA55 && sig != 0xBB77 && sig != 0x4E56)
		return 0;
	u32 p = o + r16(o + 0x18);
	if (p + 0x18 >= PROM_SIZE)
		return 0;
	u32 t = r32(p);
	return t == 0x52494350 || t == 0x53494752 || t == 0x5344504e ? p : 0;
}

/* taille et « dernière » d'une image (nouveau, image.c, npde.c : la structure NPDE suit le PCIR, alignée sur 16 octets
 * de l'adresse absolue ; une image de type 0x70 est toujours la dernière) */
static u32 image_len(u32 pcir, int *last)
{
	u32 len = r16(pcir + 0x10) * 512u;
	*last = rom[pcir + 0x15] & 0x80;
	if (rom[pcir + 0x14] == 0x70) {
		*last = 1;
		return len;
	}
	u32 npde = (pcir + r16(pcir + 0x0a) + 0x0f) & ~0x0fu;
	if (npde + 0x10 < PROM_SIZE && r32(npde) == 0x4544504e) {
		len = r16(npde + 0x08) * 512u;
		*last = rom[npde + 0x0a] & 0x80;
	}
	return len;
}

/* les images de la ROM (en-tête 55AA, structure « PCIR » ; NVIDIA : « NPDE » pour les tailles étendues) -> octets
 * utiles */
static u32 imaged_addr, image0_size;
static u32 fwsec_desc;	/* la position du descripteur de FWSEC dans la copie (0 : pas trouvé) */

static u32 show_images(void)
{
	u32 o = 0, end = 0;
	for (int n = 0; n < 16 && o + 0x20 < PROM_SIZE; n++) {
		u32 pcir = pcir_at(o);
		if (!pcir) {
			slog("image %d à %05x : pas d'en-tête reconnu (%04x) : fin\n", n, o, r16(o));
			break;
		}
		int last;
		u32 len = image_len(pcir, &last);
		u8 type = rom[pcir + 0x14];
		slog("image %d à %05x : %u Ko, type %02x (%s), signature %04x%s\n", n, o, len >> 10, type,
		     type == 0 ? "x86 / VBIOS" : type == 3 ? "EFI" : type == 0x70 ? "IFR de NVIDIA" :
		     type == 0xe0 ? "données de NVIDIA (falcons, FWSEC)" : "?", r16(o), last ? ", dernière" : "");
		if (n == 0)
			image0_size = len;
		if (type == 0xe0 && !imaged_addr)
			imaged_addr = o;
		if (!len)
			break;
		o += len;
		end = o;
		if (last)
			break;
	}
	return end;
}

/* une adresse du VBIOS -> sa position dans la copie (nouveau, nvbios_addr : au-delà de l'image 0, dans l'image de
 * données) */
static u32 vb_addr(u32 a)
{
	if (a >= image0_size && imaged_addr)
		return a - image0_size + imaged_addr;
	return a;
}

/* la table des micro-programmes des falcons (BIT « p », version 2 : son adresse en +0) : ses entrées (type,
 * position du descripteur) ; nouveau (fwsec.c) y prend FWSEC */
static void show_falcon_table(u32 bitp)
{
	u32 t = vb_addr(r32(bitp));
	if (t + 4 >= PROM_SIZE) {
		slog("table des falcons : %05x hors de la copie\n", t);
		return;
	}
	u8 ver = rom[t], hdr = rom[t + 1], len = rom[t + 2], cnt = rom[t + 3];
	slog("table des falcons (BIT p -> %05x, dans la copie %05x) : version %u, en-tête %u, %u entrées de %u octets\n",
	     r32(bitp), t, ver, hdr, cnt, len);
	char line[400];
	int n = 0;
	for (u32 i = 0; i < cnt && i < 32; i++) {
		u32 e = t + hdr + i * len;
		if (e + 6 > PROM_SIZE)
			break;
		u8 type = rom[e];
		u32 data = r32(e + 2), at = vb_addr(data);
		n += snprintf(line + n, sizeof line - n, " %02x->%05x", type, at);
		if (type == 0x85 && at + 16 < PROM_SIZE) {
			u32 h = r32(at);
			if (!fwsec_desc)
				fwsec_desc = at;
			slog("FWSEC (entrée 85) : descripteur à %05x (%05x dans la copie), version %u, en-tête %u octets, "
			     "image %u octets\n", data, at, (h >> 8) & 0xff, h >> 16, r32(at + 4));
		}
		if (n > 300) {
			slog("falcons :%s\n", line);
			n = 0;
		}
	}
	if (n)
		slog("falcons :%s\n", line);
}

/* la table BIT (« \xffBIT ») : ses entrées (identifiant, version, taille, position) ; « p » (PMU / falcons, dont
 * FWSEC sur Turing) et « I » (init) servent à l'étape 2 */
static void show_bit(u32 size)
{
	u32 bit = 0;
	for (u32 i = 0; i + 6 < size; i++)
		if (rom[i] == 0xff && rom[i + 1] == 0xb8 && rom[i + 2] == 'B' && rom[i + 3] == 'I' && rom[i + 4] == 'T') {
			bit = i;
			break;
		}
	if (!bit) {
		slog("table BIT introuvable dans les %u Ko lus\n", size >> 10);
		return;
	}
	u8 hlen = rom[bit + 8], elen = rom[bit + 9], cnt = rom[bit + 10];
	u32 bitp = 0;
	slog("table BIT à %05x : version %04x, %u entrées de %u octets\n", bit, r16(bit + 6), cnt, elen);
	char line[400];
	int n = 0;
	for (u32 e = 0; e < cnt; e++) {
		u32 p = bit + hlen + e * elen;
		if (p + 6 > size)
			break;
		u8 id = rom[p], ver = rom[p + 1];
		if (!id)
			continue;
		n += snprintf(line + n, sizeof line - n, " %c(v%u,%u@%04x)", id >= 32 && id < 127 ? id : '?', ver,
			      r16(p + 2), r16(p + 4));
		if (id == 'p' && ver == 2 && r16(p + 2) >= 4)
			bitp = r16(p + 4);
		if (n > 300) {
			slog("BIT :%s\n", line);
			n = 0;
		}
	}
	if (n)
		slog("BIT :%s\n", line);
	if (bitp)
		show_falcon_table(bitp);
}

static void save_rom(u32 size)
{
	const char *path = "/home/public/nvgpu-vbios.rom";
	long fd = sys_open(path, O_WRITE | O_CREATE | O_TRUNC);
	if (fd < 0) {
		slog("copie du VBIOS : %s impossible (%ld)\n", path, fd);
		return;
	}
	long w = sys_write(fd, rom, size);
	sys_close(fd);
	slog("VBIOS copié : %s (%ld octets) ; à envoyer avec ce journal (l'étape 2 y lit FWSEC)\n", path, w);
}

static void show_vbios(void)
{
	int ok = read_prom();
	u32 shadow = 0;
	int toggled = 0;
	if (!ok && want_rom) {
		shadow = cfg(CFG_ROM_SHADOW, 4);
		slog("PROM vide (%02x %02x) : reflet de la ROM coupé le temps de la lire (config 0x50 : %08x)\n", rom[0],
		     rom[1], shadow);
		pci_cfg_write(P.addr, CFG_ROM_SHADOW, 4, shadow & ~1u);
		toggled = 1;
		ok = read_prom();
	}
	if (toggled) {
		pci_cfg_write(P.addr, CFG_ROM_SHADOW, 4, shadow);
		slog("config 0x50 remise : %08x\n", cfg(CFG_ROM_SHADOW, 4));
	}
	if (!ok) {
		slog("VBIOS : la fenêtre PROM (BAR0 + 0x300000) ne rend pas d'en-tête 55AA (%02x %02x)%s\n", rom[0], rom[1],
		     want_rom ? "" : " ; relancer avec « nvgpu probe rom »");
		return;
	}
	u32 size = show_images();
	if (!size || size > PROM_SIZE)
		size = PROM_SIZE;
	u32 top = size;
	if (!imaged_addr)
		slog("pas d'image de données NVIDIA (0xe0) : FWSEC introuvable\n");
	show_bit(top);
	/* la copie : toute la fenêtre jusqu'à sa dernière page non vide (FF ou 00), pas seulement les images */
	u32 last = PROM_SIZE;
	while (last > top) {
		int empty = 1;
		for (u32 i = last - 4096; i < last && empty; i++)
			empty = rom[i] == 0xff || rom[i] == 0;
		if (!empty)
			break;
		last -= 4096;
	}
	save_rom(last > top ? last : top);
}

/* trouver, vérifier l'énergie, prendre la fonction et projeter la BAR0 -> 1 prêt, 0 rien à faire, -1 anomalie */
static int open_gpu(void)
{
	int f = find();
	if (f <= 0)
		return f < 0 ? -1 : 0;
	show_pci();
	int ps = power_state();
	slog("énergie : D%d%s\n", ps, ps < 0 ? " (pas de capacité PM)" : "");
	if (ps > 0) {
		slog("le GPU n'est pas en D0 : la sonde s'arrête sans rien toucher (l'allumage par ACPI viendra ensuite)\n");
		return 0;
	}
	cmd_before = (u16)cfg(CFG_CMD, 2);
	struct pci_info c;
	long r = pci_claim(P.addr, &c);
	if (r < 0) {
		slog("%s refusé par pcid (%ld) : un autre pilote le tient ?\n", where, r);
		return -1;
	}
	P = c;
	if (!P.bar[0] || (P.bar_flags[0] & PCI_BAR_IO)) {
		slog("ANOMALIE : pas de BAR0 en mémoire\n");
		return -2;
	}
	long va = korin_sys2(SYS_DEV_MAP, P.bar[0], BAR0_SIZE);
	if (va < 0) {
		slog("ANOMALIE : BAR0 (%lx, 16 Mo) non projetée (%ld)\n", (unsigned long)P.bar[0], va);
		return -2;
	}
	mmio = (volatile u8 *)va;
	if (rd(NV_PMC_BOOT_0) == 0xFFFFFFFF) {
		slog("ANOMALIE : BAR0 ne répond pas (que des 1) : GPU éteint derrière son pont ?\n");
		return -2;
	}
	return 1;
}

static void close_gpu(int rc, const char *what)
{
	u16 now = (u16)cfg(CFG_CMD, 2);
	if (now != cmd_before)
		pci_cfg_write(P.addr, CFG_CMD, 2, cmd_before);
	pci_release(P.addr);
	slog("%s rendu ; commande PCI %04x ; fin %s%s\n", where, cfg(CFG_CMD, 2), what, rc ? " (avec anomalie)" : "");
}

static int probe(void)
{
	int o = open_gpu();
	if (o == 0 || o == -1)
		return o ? 1 : 0;
	if (o > 0) {
		show_chip();
		show_vbios();
	}
	close_gpu(o < 0, "de la sonde");
	return o < 0;
}

#include "frts.h"
#include "gsp.h"
#include "rmobj.h"
#include "mmu.h"
#include "chan.h"
#include "copy.h"
#include "vram.h"
#include "pgt.h"
#include "gr.h"
#include "svc.h"
#include "test.h"

/* le service tient le GPU : les commandes qui le prennent elles-mêmes refusent (pcid refuserait aussi la fonction) */
static int service_running(void)
{
	if (korin_sys2(SYS_SVC_OPEN, NVG_SVC_NAME, 0) < 0)
		return 0;
	slog("le service nvgpu tient le GPU : « sudo nvgpu stop » d'abord (probe, frts, gsp et copy le prennent "
	     "eux-mêmes)\n");
	return 1;
}

static void usage(void)
{
	slog("sudo nvgpu probe [rom] [-v]   la sonde de la NVIDIA, en lecture seule (docs/etude/NVIDIA-T1200.md)\n");
	slog("sudo nvgpu frts [rom] [-v]    étape 2a : FWSEC-FRTS (écrit dans le GPU ; ensuite, ÉTEINDRE le PC)\n");
	slog("sudo nvgpu gsp [rom] [-v]     étape 2b : démarrer GSP-RM puis l'arrêter (d'un GPU tout juste allumé ; "
	     "si WPR2 reste en place, ÉTEINDRE le PC)\n");
	slog("sudo nvgpu copy [ptsys] [chid=N] [rom] [-v]   étape 3 : GSP-RM, un canal sur un moteur de copie, A -> B "
	     "(VRAM) -> C vérifié, débit, puis l'arrêt ; ptsys : les tables de pages en mémoire du PC (sinon en VRAM, "
	     "comme nouveau) ; chid : le numéro du canal (0) ; journal dans " COPY_LOG_FILE " (si WPR2 reste en place, "
	     "ÉTEINDRE le PC)\n");
	slog("sudo nvgpu start [hang=ms] [-v]   étape 4 : le service (GSP-RM démarré une fois, contexte doré, canaux à "
	     "la demande, protocole nvgpu_proto.h) ; hang : un lot plus long perd son contexte (20000) ; journal dans "
	     NVG_LOG_FILE "\n");
	slog("nvgpu test                    un client d'essai du service (copie, canal GR avec calcul, 3D, M2MF), "
	     "depuis n'importe quel compte ; journal dans " TEST_LOG_FILE "\n");
	slog("nvgpu status | sudo nvgpu stop   l'état du service ; son arrêt propre (tout rendu, GSP-RM arrêté, WPR2 "
	     "levé)\n");
}

int main(int argc, char **argv)
{
	slog_name("nvgpu");
	int want_probe = 0, want_frts = 0, want_gsp = 0, want_copy = 0, want_serve = 0, want_test = 0, want_status = 0,
	    want_stop = 0;
	long hang_ms = 20000;
	for (int i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "probe"))
			want_probe = 1;
		else if (!strcmp(argv[i], "frts"))
			want_frts = 1;
		else if (!strcmp(argv[i], "gsp"))
			want_gsp = 1;
		else if (!strcmp(argv[i], "copy"))
			want_copy = 1;
		else if (!strcmp(argv[i], "start") || !strcmp(argv[i], "serve"))
			want_serve = 1;
		else if (!strcmp(argv[i], "test"))
			want_test = 1;
		else if (!strcmp(argv[i], "status"))
			want_status = 1;
		else if (!strcmp(argv[i], "stop"))
			want_stop = 1;
		else if (!strncmp(argv[i], "hang=", 5))
			hang_ms = atoi(argv[i] + 5);
		else if (!strcmp(argv[i], "ptsys"))
			K.pt_sys = 1;
		else if (!strncmp(argv[i], "chid=", 5))
			K.chid = (u32)atoi(argv[i] + 5);
		else if (!strcmp(argv[i], "rom"))
			want_rom = 1;
		else if (!strcmp(argv[i], "-v"))
			verbose = 1;
	}
	if (!sysfront_rights() || want_test || want_status || want_stop) { /* (au Terminal) */
		long fl = korin_sys0(SYS_PROC_FLAGS);
		front_stdout = !(fl >= 0 && (fl & 2)) && korin_sys1(SYS_WS_SIGNAL, 0) != -19;
	}
	if (want_probe + want_frts + want_gsp + want_copy + want_serve + want_test + want_status + want_stop != 1) {
		usage();
		return 1;
	}
	if (want_test || want_status || want_stop) { /* (un client du service : sans droits) */
		if (want_test) {
			tee_max = 256u << 10;
			tee = malloc(tee_max);
			if (!tee)
				tee_max = 0;
			return test_client();
		}
		return svc_front(want_stop);
	}
	if (!want_serve && service_running())
		return 1;
	if (!sysfront_rights()) /* (depuis /bin : lancé par init2, ses lignes recopiées ici ; le service : jusqu'à PRÊT) */
		return sysfront_run("/sys/svc/nvgpu", argc, argv, want_serve ? "PRÊT" : 0);
	if (want_serve) {
		tee_max = 2u << 20;
		tee = malloc(tee_max);
		if (!tee)
			tee_max = 0;
		return serve(hang_ms);
	}
	if (want_gsp || want_copy) {
		tee_max = want_copy ? 1u << 20 : 512u << 10;
		tee = malloc(tee_max);
		if (!tee)
			tee_max = 0;
		return want_copy ? copy() : gsp();
	}
	return want_frts ? frts() : probe();
}
