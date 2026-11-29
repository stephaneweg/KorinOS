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
 * lignes au Terminal (sysfront). Pour le PC seulement (svc.conf : arch = x86_64). */
#include "korinrt.h"
#include "pci.h"
#include "sysfront.h"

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

/* les images de la ROM (en-tête 55AA, structure « PCIR » ; NVIDIA : « NPDE » pour les tailles étendues) -> octets
 * utiles */
static u32 show_images(void)
{
	u32 o = 0, end = 0;
	for (int n = 0; n < 16 && o + 0x20 < PROM_SIZE; n++) {
		if (r16(o) != 0xAA55) {
			slog("image %d à %05x : pas d'en-tête 55AA (%04x) : fin\n", n, o, r16(o));
			break;
		}
		u32 pcir = o + r16(o + 0x18);
		if (pcir + 0x18 >= PROM_SIZE || r32(pcir) != 0x52494350) { /* « PCIR » */
			slog("image %d à %05x : pas de PCIR : fin\n", n, o);
			break;
		}
		u32 len = r16(pcir + 0x10) * 512u;
		u8 type = rom[pcir + 0x14], ind = rom[pcir + 0x15];
		u32 npde = pcir + ((r16(pcir + 0x0a) + 0x0f) & ~0x0fu);
		if (npde + 0x10 < PROM_SIZE && r32(npde) == 0x4544504e) { /* « NPDE » : taille et dernière image */
			len = r16(npde + 0x08) * 512u;
			ind = rom[npde + 0x0a];
		}
		slog("image %d à %05x : %u Ko, type %02x (%s), appareil %04x:%04x%s\n", n, o, len >> 10, type,
		     type == 0 ? "x86 / VBIOS" : type == 3 ? "EFI" : type == 0x70 ? "NVIDIA (falcons ?)" :
		     type == 0xe0 ? "NVIDIA (FWSEC ?)" : "?", r16(pcir + 4), r16(pcir + 6),
		     ind & 0x80 ? ", dernière" : "");
		if (!len)
			break;
		o += len;
		end = o;
		if (ind & 0x80)
			break;
	}
	return end;
}

/* au-delà de la « dernière » image : les images de données de NVIDIA (type 0xe0, Turing : les micro-programmes
 * des falcons, dont FWSEC), cherchées tous les 512 octets -> la position de la première (0 : aucune) ; *top : la fin
 * de la dernière vue */
static u32 imaged_addr, image0_size;

static void show_data_images(u32 from, u32 *top)
{
	for (u32 o = (from + 511) & ~511u; o + 0x40 < PROM_SIZE; o += 512) {
		if (r16(o) != 0xAA55)
			continue;
		u32 pcir = o + r16(o + 0x18);
		if (pcir + 0x18 >= PROM_SIZE || r32(pcir) != 0x52494350)
			continue;
		u32 len = r16(pcir + 0x10) * 512u;
		u32 npde = pcir + ((r16(pcir + 0x0a) + 0x0f) & ~0x0fu);
		if (npde + 0x10 < PROM_SIZE && r32(npde) == 0x4544504e)
			len = r16(npde + 0x08) * 512u;
		u8 type = rom[pcir + 0x14];
		slog("image au-delà de la dernière à %05x : %u Ko, type %02x%s\n", o, len >> 10, type,
		     type == 0xe0 ? " (données NVIDIA : falcons, FWSEC)" : "");
		if (type == 0xe0 && !imaged_addr)
			imaged_addr = o;
		if (o + len > *top)
			*top = o + len;
		if (len)
			o += len - 512;
	}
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
		if (type == 0x85)
			slog("entrée %02x (FWSEC pour nouveau) : descripteur à %05x (%05x dans la copie), en-tête %08x %08x\n",
			     type, data, at, at + 8 < PROM_SIZE ? r32(at) : 0, at + 8 < PROM_SIZE ? r32(at + 4) : 0);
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
	image0_size = r16(r16(0x18) + 0x10) * 512u; /* (la taille de l'image 0, PCIR) */
	u32 size = show_images();
	if (!size || size > PROM_SIZE)
		size = PROM_SIZE;
	u32 top = size;
	show_data_images(size, &top);
	if (!imaged_addr)
		slog("pas d'image de données NVIDIA (0xe0) au-delà de la dernière : FWSEC introuvable par ce chemin\n");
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

static int probe(void)
{
	int f = find();
	if (f <= 0)
		return f < 0 ? 1 : 0;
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
		return 1;
	}
	P = c;
	int rc = 0;
	if (!P.bar[0] || (P.bar_flags[0] & PCI_BAR_IO)) {
		slog("ANOMALIE : pas de BAR0 en mémoire\n");
		rc = 1;
	} else {
		long va = korin_sys2(SYS_DEV_MAP, P.bar[0], BAR0_SIZE);
		if (va < 0) {
			slog("ANOMALIE : BAR0 (%lx, 16 Mo) non projetée (%ld)\n", (unsigned long)P.bar[0], va);
			rc = 1;
		} else {
			mmio = (volatile u8 *)va;
			if (rd(NV_PMC_BOOT_0) == 0xFFFFFFFF) {
				slog("ANOMALIE : BAR0 ne répond pas (que des 1) : GPU éteint derrière son pont ?\n");
				rc = 1;
			} else {
				show_chip();
				show_vbios();
			}
		}
	}
	u16 now = (u16)cfg(CFG_CMD, 2);
	if (now != cmd_before)
		pci_cfg_write(P.addr, CFG_CMD, 2, cmd_before);
	pci_release(P.addr);
	slog("%s rendu ; commande PCI %04x ; fin de la sonde%s\n", where, cfg(CFG_CMD, 2), rc ? " (avec anomalie)" : "");
	return rc;
}

int main(int argc, char **argv)
{
	slog_name("nvgpu");
	int want_probe = 0;
	for (int i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "probe"))
			want_probe = 1;
		else if (!strcmp(argv[i], "rom"))
			want_rom = 1;
		else if (!strcmp(argv[i], "-v"))
			verbose = 1;
	}
	if (!want_probe) {
		slog("sudo nvgpu probe [rom] [-v]   la sonde de la NVIDIA, en lecture seule (docs/etude/NVIDIA-T1200.md)\n");
		return 1;
	}
	if (!sysfront_rights()) /* (depuis /bin : lancé par init2, ses lignes recopiées ici) */
		return sysfront_run("/sys/svc/nvgpu", argc, argv, 0);
	return probe();
}
