/* Démarrage du noyau commun sur Raspberry Pi 4 / 5 (docs/etude/NOYAU-PI-C.md).
 * Ordre : UART, mailbox (mémoire ARM, framebuffer), tables du noyau (toute la
 * RAM, le VideoCore non caché, les périphériques), console, pages physiques,
 * GIC, minuterie, modules, autres cœurs, puis init (ou le moniteur dans un
 * build d'essai). Ce qui n'est pas propre à la carte est dans arch/aarch64. */
#include <korin/arch.h>
#include <korin/boot.h>
#include <korin/console.h>
#include <korin/errno.h>
#include <korin/hw.h>
#include <korin/initrd.h>
#include <korin/kheap.h>
#include <korin/lib.h>
#include <korin/mm.h>
#include <korin/pmm.h>
#include <korin/proc.h>
#include <korin/sched.h>
#include <korin/signal.h>
#include <korin/vm.h>
#include <korin/ws.h>

#include "../aarch64/cpu.h"
#include "../aarch64/fdt.h"
#include "../aarch64/mmu.h"
#include "board.h"

#ifndef SCREEN_W
#define SCREEN_W 1024
#endif
#ifndef SCREEN_H
#define SCREEN_H 768
#endif

#define REGIONS_MAX 32
#define CPUS 4

extern char __kernel_end[]; /* (kernel.ld) */
extern uint8_t boot_stack_top[];

static struct mem_region regions[REGIONS_MAX];
static int region_count;
static uint64_t ram_low_end; /* fin de la RAM ARM du 1er Go (mailbox) */
static uint64_t ram_top;     /* fin de la plus haute plage de RAM */
static struct fdt_range ram[8];
static int ram_n;
static uint64_t dtb_phys;
static uint32_t fw_rev, board_rev;
static int mem_from_rev; /* RAM d'après la révision de la carte (le DTB en annonçait moins) */
static struct {
	uint64_t phys;
	uint32_t w, h, pitch; /* pitch : octets par ligne */
} fb;

#ifdef KORIN_MONITOR
void monitor_run(void *arg);
#else
static void monitor_run(void *arg)
{
	(void)arg;
	kprintf("Pas de moniteur du noyau dans ce build (seulement les builds d'essai : KORIN_TEST=1).\n");
}
#endif

static inline void mmio_w(uint64_t phys, uint32_t v)
{
	*(volatile uint32_t *)arch_phys_to_virt(phys) = v;
}

static inline uint32_t mmio_r(uint64_t phys)
{
	return *(volatile uint32_t *)arch_phys_to_virt(phys);
}

/* ---- UART PL011 (la console série : QEMU, câble de débogage) */

static int uart_ok;

static void uart_init(void)
{
#ifndef BOARD_PI5
	/* GPIO 14 et 15 en ALT0 (TXD0, RXD0), sans tirage */
	uint32_t v = mmio_r(GPIO_BASE + 0x04);
	v = (v & 0xFFFC0FFF) | (4u << 12) | (4u << 15);
	mmio_w(GPIO_BASE + 0x04, v);
	mmio_w(GPIO_BASE + 0xE4, mmio_r(GPIO_BASE + 0xE4) & 0x0FFFFFFF);
#endif
	mmio_w(UART0_BASE + 0x30, 0);          /* CR : coupé */
	mmio_w(UART0_BASE + 0x44, 0x7FF);      /* ICR */
	mmio_w(UART0_BASE + 0x24, 26);         /* 115200 bauds à 48 MHz */
	mmio_w(UART0_BASE + 0x28, 3);
	mmio_w(UART0_BASE + 0x2C, (3 << 5) | (1 << 4)); /* 8 bits, FIFO */
	mmio_w(UART0_BASE + 0x30, 0x301);      /* UARTEN, TXE, RXE */
	uart_ok = 1;
}

void arch_debug_putc(char c)
{
	if (!uart_ok)
		return;
	if (c == '\n')
		arch_debug_putc('\r');
	for (int i = 0; i < 100000 && (mmio_r(UART0_BASE + 0x18) & (1 << 5)); i++)
		;
	mmio_w(UART0_BASE, (uint8_t)c);
}

int arch_getc(void)
{
	if (!uart_ok || (mmio_r(UART0_BASE + 0x18) & (1 << 4))) /* RXFE */
		return -1;
	int c = (int)(mmio_r(UART0_BASE) & 0xFF);
	if (c == '\r')
		c = '\n';
	else if (c == 0x7F)
		c = '\b';
	return c;
}

/* ---- mailbox du VideoCore (« property tags », canal 8) */

static spinlock_t mbox_lock = SPINLOCK_INIT;
static uint32_t mbox_buf[256] __attribute__((aligned(16)));

/* msg : message complet (+0 taille, +4 code) dans mbox_buf ; 1 si le firmware a répondu */
static int mbox_xfer(void)
{
	uint32_t size = mbox_buf[0];
	mbox_buf[1] = 0;
	dcache_clean_inval(mbox_buf, size);
	uint32_t addr = (uint32_t)virt_to_phys(mbox_buf) | 8 | GPU_BUS_ALIAS;
	uint64_t limit = arch_ticks_ms() + 10000;
	while (mmio_r(MBOX_BASE + 0x38) & 0x80000000u) /* plein */
		if (arch_ticks_ms() > limit)
			return 0;
	mmio_w(MBOX_BASE + 0x20, addr);
	for (;;) {
		while (mmio_r(MBOX_BASE + 0x18) & 0x40000000u) /* vide */
			if (arch_ticks_ms() > limit)
				return 0;
		if (mmio_r(MBOX_BASE) == addr)
			break;
	}
	dcache_clean_inval(mbox_buf, size);
	return mbox_buf[1] == 0x80000000u;
}

/* un tag : id, valeurs (n mots en entrée, réponse dans out) -> 1 si servi */
static int mbox_tag(uint32_t id, const uint32_t *in, unsigned nin, uint32_t *out, unsigned nout)
{
	unsigned n = nin > nout ? nin : nout;
	uint64_t f = spin_lock_irqsave(&mbox_lock);
	mbox_buf[0] = (6 + n) * 4;
	mbox_buf[2] = id;
	mbox_buf[3] = n * 4;
	mbox_buf[4] = 0;
	for (unsigned i = 0; i < n; i++)
		mbox_buf[5 + i] = i < nin ? in[i] : 0;
	mbox_buf[5 + n] = 0;
	int ok = mbox_xfer();
	for (unsigned i = 0; ok && i < nout; i++)
		out[i] = mbox_buf[5 + i];
	spin_unlock_irqrestore(&mbox_lock, f);
	return ok;
}

/* FW_CALL : un message « property tags » d'un service de /sys (1 Ko au plus) */
int64_t arch_fw_call(uint64_t msg)
{
	uint32_t size;
	if (copy_from_user(&size, msg, 4))
		return E_FAULT;
	if (size < 12 || size > 1024 || (size & 3))
		return E_INVAL;
	uint64_t f = spin_lock_irqsave(&mbox_lock);
	int bad = copy_from_user(mbox_buf, msg, size);
	int ok = !bad && mbox_xfer();
	uint32_t copy[256];
	memcpy(copy, mbox_buf, size);
	spin_unlock_irqrestore(&mbox_lock, f);
	if (bad || copy_to_user(msg, copy, size))
		return E_FAULT;
	return ok ? 0 : E_IO;
}

static uint32_t clock_rate(uint32_t id, uint32_t tag)
{
	uint32_t in[2] = {id, 0}, out[2] = {0, 0};
	return mbox_tag(tag, in, 2, out, 2) ? out[1] : 0;
}

static int fb_init(uint32_t w, uint32_t h)
{
	uint64_t f = spin_lock_irqsave(&mbox_lock);
	uint32_t *m = mbox_buf;
	unsigned i = 2;
	m[i++] = 0x00048003, m[i++] = 8, m[i++] = 0, m[i++] = w, m[i++] = h; /* taille physique */
	m[i++] = 0x00048004, m[i++] = 8, m[i++] = 0, m[i++] = w, m[i++] = h; /* taille virtuelle */
	m[i++] = 0x00048009, m[i++] = 8, m[i++] = 0, m[i++] = 0, m[i++] = 0; /* décalage */
	m[i++] = 0x00048005, m[i++] = 4, m[i++] = 0, m[i++] = 32;             /* 32 bits */
	m[i++] = 0x00048006, m[i++] = 4, m[i++] = 0, m[i++] = 0;              /* 0x00RRGGBB */
#ifdef BOARD_PI5
	m[i++] = 0x00048007, m[i++] = 4, m[i++] = 0, m[i++] = 2; /* alpha ignoré */
#endif
	unsigned alloc = i;
	m[i++] = 0x00040001, m[i++] = 8, m[i++] = 0, m[i++] = 4096, m[i++] = 0; /* allocation */
	unsigned pitch = i;
	m[i++] = 0x00040008, m[i++] = 4, m[i++] = 0, m[i++] = 0;
	m[i++] = 0;
	m[0] = i * 4;
	int ok = mbox_xfer();
	if (ok && m[alloc + 3]) {
		fb.phys = m[alloc + 3] & 0x3FFFFFFF; /* adresse du bus -> adresse ARM */
		fb.w = m[5];
		fb.h = m[6];
		fb.pitch = m[pitch + 3];
	} else {
		ok = 0;
	}
	spin_unlock_irqrestore(&mbox_lock, f);
	return ok;
}

static void console_on_fb(void)
{
	struct fb_info fi = {
		.base = arch_phys_to_virt(fb.phys),
		.width = fb.w,
		.height = fb.h,
		.pitch = fb.pitch / 4,
		.bgr = 1,
	};
	console_init(&fi);
}

/* WS_MODE (ws.asm) : le même message au firmware avec la nouvelle taille ; refusée : la précédente redemandée */
int64_t arch_fb_set_mode(uint32_t w, uint32_t h)
{
	uint32_t ow = fb.w, oh = fb.h;
	int ok = fb_init(w, h);
	if (!ok)
		fb_init(ow, oh);
	console_on_fb();
	return ok ? 0 : E_IO;
}

void arch_fb_info(struct fb_desc *d)
{
	d->phys = fb.phys;
	d->width = fb.w;
	d->height = fb.h;
	d->pitch_bytes = fb.pitch;
}

/* ---- mémoire */

static void add_region(uint64_t base, uint64_t end)
{
	base = ALIGN_UP(base, PAGE_SIZE);
	end = ALIGN_DOWN(end, PAGE_SIZE);
	if (end <= base)
		return;
	if (region_count >= REGIONS_MAX)
		return;
	regions[region_count].base = base;
	regions[region_count].size = end - base;
	region_count++;
}

/* [base, end) moins les plages occupées (noyau, modules, DTB, réservations) */
static void add_free(uint64_t base, uint64_t end, const uint64_t *rs, const uint64_t *re, int n, int skip)
{
	for (int i = skip; i < n; i++) {
		if (rs[i] >= re[i] || base >= re[i] || end <= rs[i])
			continue;
		add_free(base, rs[i], rs, re, n, i + 1);
		add_free(re[i], end, rs, re, n, i + 1);
		return;
	}
	add_region(base, end);
}

#define MOD_MAGIC 0x444F4D49504D5241ULL /* « ARMPIMOD » */
#define MOD_HDR 64

/* les modules de démarrage mis bout à bout à MOD_BASE par le firmware (modules.asm, svc/inc/module.inc) :
 * +0 « ARMPIMOD », +8 taille en-tête compris, +16 nom (48 octets), +64 contenu. load : chacun devient un
 * fichier nommé de l'initrd (un nom en « .tar » : l'archive initrd elle-même), et sa signature est effacée
 * (un redémarrage à chaud sans initramfs n'en trouve plus). Rend la fin du dernier. */
static uint64_t modules_scan(int load)
{
	uint64_t at = MOD_BASE;
	for (int k = 0; k < 16; k++) {
		uint8_t *h = arch_phys_to_virt(at);
		uint64_t magic, size;
		memcpy(&magic, h, 8);
		memcpy(&size, h + 8, 8);
		if (magic != MOD_MAGIC || size < MOD_HDR || size > (64ULL << 20))
			break;
		if (load) {
			char *name = (char *)h + 16;
			name[47] = 0;
			uint64_t l = strlen(name);
			if (l > 4 && !strcmp(name + l - 4, ".tar"))
				initrd_init(h + MOD_HDR, size - MOD_HDR);
			else
				initrd_add_file(name, h + MOD_HDR, size - MOD_HDR);
			kprintf("Module : %s (%lu Ko)\n", name, (size - MOD_HDR) >> 10);
		}
		at += size;
		/* (le suivant : juste après, ou à la page suivante) */
		memcpy(&magic, arch_phys_to_virt(at), 8);
		if (magic != MOD_MAGIC)
			at = ALIGN_UP(at, 4096);
		if (load)
			memset(h, 0, 8);
	}
	return at;
}

static void build_regions(void)
{
	uint64_t rs[16], re[16];
	int n = 0;
	rs[n] = 0, re[n] = (uint64_t)virt_to_phys(__kernel_end), n++; /* spin table, noyau, BSS */
	uint64_t me = modules_scan(0);
	rs[n] = MOD_BASE, re[n] = me, n++;
	uint32_t dsz = fdt_total_size(dtb_phys ? arch_phys_to_virt(dtb_phys) : 0);
	if (dsz)
		rs[n] = dtb_phys, re[n] = dtb_phys + dsz, n++;
	struct fdt_range rsv[8];
	int nr = 0;
	if (dsz) {
		ram_n = fdt_memory(arch_phys_to_virt(dtb_phys), ram, 8, rsv, 8, &nr);
		for (int i = 0; i < nr && n < 16; i++)
			rs[n] = rsv[i].base, re[n] = rsv[i].base + rsv[i].size, n++;
	}
	if (ram_n < 0)
		ram_n = 0;
	/* la révision de la carte annonce plus de RAM au-delà de 1 Go que le DTB (DTB absent, ou celui de QEMU
	 * raspi4b : un seul nœud de 960 Mo pour 2 Go) : la disposition du BCM2711 pour cette taille (memmap.asm) */
	uint32_t rev = 0;
	mbox_tag(0x00010002, 0, 0, &rev, 1); /* GET_BOARD_REVISION */
	board_rev = rev;
	if ((rev & (1u << 23)) && ((rev >> 12) & 15) == 3) {
		uint64_t total = 0x10000000ULL << ((rev >> 20) & 7), dtb_high = 0, rev_high = 0;
		for (int i = 0; i < ram_n; i++)
			if (ram[i].base + ram[i].size > MEM_LOW_LIMIT)
				dtb_high += ram[i].base + ram[i].size -
					    (ram[i].base > MEM_LOW_LIMIT ? ram[i].base : MEM_LOW_LIMIT);
		if (total > MEM_LOW_LIMIT)
			rev_high = (total < 0xFC000000ULL ? total : 0xFC000000ULL) - MEM_LOW_LIMIT +
				   (total > 0x100000000ULL ? total - 0x100000000ULL : 0);
		if (rev_high > dtb_high) {
			ram_n = 0;
			ram[ram_n++] = (struct fdt_range){0, MEM_LOW_LIMIT};
			ram[ram_n++] = (struct fdt_range){MEM_LOW_LIMIT,
							  (total < 0xFC000000ULL ? total : 0xFC000000ULL) - MEM_LOW_LIMIT};
			if (total > 0x100000000ULL)
				ram[ram_n++] = (struct fdt_range){0x100000000ULL, total - 0x100000000ULL};
			mem_from_rev = 1;
		}
	}
	/* sous 1 Go : la mailbox fait foi (elle exclut le VideoCore) ; au-delà : le DTB */
	add_free(0, ram_low_end, rs, re, n, 0);
	ram_top = ram_low_end;
	for (int i = 0; i < ram_n; i++) {
		uint64_t b = ram[i].base, e = ram[i].base + ram[i].size;
		if (b < MEM_LOW_LIMIT)
			b = MEM_LOW_LIMIT;
#ifndef BOARD_PI5
		/* BCM2711 : la fenêtre des périphériques cache la RAM de 0xFC000000 à 4 Go */
		if (b < 0x100000000ULL && e > 0xFC000000ULL) {
			add_free(b, 0xFC000000ULL, rs, re, n, 0);
			b = 0x100000000ULL;
		}
#endif
		if (e > b) {
			add_free(b, e, rs, re, n, 0);
			if (e > ram_top)
				ram_top = e;
		}
	}
}

int arch_phys_is_ram(uint64_t phys, uint64_t size)
{
	uint64_t end = phys + size;
	if (phys < MEM_LOW_LIMIT)
		return 1; /* le 1er Go : RAM ARM et VideoCore */
	for (int i = 0; i < ram_n; i++)
		if (phys < ram[i].base + ram[i].size && end > ram[i].base)
			return 1;
	return 0;
}

int arch_phys_is_fw_ram(uint64_t phys, uint64_t size)
{
	(void)phys, (void)size;
	return 0;
}

/* ---- divers de l'interface */

static const uint64_t dev_zones[][2] = {DEV_ZONES};

/* DEV_MAP : seulement les zones de la carte (board.h) */
int arch_dev_map_allowed(uint64_t phys, uint64_t size)
{
	for (unsigned i = 0; i < sizeof dev_zones / sizeof dev_zones[0]; i++)
		if (phys >= dev_zones[i][0] && phys + size <= dev_zones[i][1])
			return 1;
	return 0;
}

/* DMA_ALLOC : sous 1 Go (DMA 30 bits des périphériques du SoC, VideoCore), non cachée sauf DMA_CACHED */
uint64_t arch_dma_limit(void)
{
	return MEM_LOW_LIMIT;
}

int arch_dma_coherent(void)
{
	return 0;
}

void arch_dma_clean(void *va, uint64_t size)
{
	dcache_clean_inval(va, size);
}

int arch_irq_line_valid(unsigned line)
{
	return line >= 32 && line < IRQ_MAX;
}

int arch_irq_is_sd(unsigned line)
{
	return line == IRQ_SD;
}

void arch_irq_line_enable(unsigned line, int on)
{
	if (arch_irq_line_valid(line))
		gic_enable(line, on);
}

void board_irq_line_fired(unsigned intid)
{
	(void)intid;
}

unsigned board_irq_lines(void)
{
	return IRQ_MAX;
}

int64_t arch_irq_msi_alloc(unsigned count, int pid, uint64_t *out)
{
	(void)count, (void)pid, (void)out;
	return E_NOSYS;
}

int arch_irq_msi_owner(unsigned line)
{
	(void)line;
	return 0;
}

void arch_irq_msi_free(unsigned line)
{
	(void)line;
}

const void *arch_firmware_table(const char sig[4], unsigned idx, uint32_t *len)
{
	(void)sig, (void)idx, (void)len;
	return 0;
}

int64_t arch_io_port(unsigned port, unsigned op, uint32_t value)
{
	(void)port, (void)op, (void)value;
	return E_NOSYS;
}

int64_t arch_power_profile(int profile)
{
	(void)profile;
	return E_NOSYS;
}

uint32_t arch_cpu_mhz(unsigned cpu, uint32_t *max)
{
	(void)cpu;
	static uint32_t cur, top;
	if (!cur) {
		cur = clock_rate(3, 0x00030002) / 1000000; /* ARM : GET_CLOCK_RATE */
		top = clock_rate(3, 0x00030004) / 1000000; /* GET_MAX_CLOCK_RATE */
	}
	if (max)
		*max = top;
	return cur;
}

uint64_t arch_rtc_seconds(void)
{
	return 0; /* pas d'horloge sauvegardée : netd règle l'heure (CLOCK_SET) */
}

/* RNG200 (random.asm) : essayé une fois les options lues (BOOT_READY), sauf avec l'option no_rng200 (dans Onyx, un
 * accès figeait le bus ; sur le PocketTerm, il répond) et sous QEMU (pas émulé : firmware < 0x50000000) ; ensuite,
 * chaque appel prend un mot de sa FIFO s'il y en a un */
#define RNG_CTRL 0x00
#define RNG_SOFT_RESET 0x04
#define RBG_SOFT_RESET 0x08
#define RNG_INT_STATUS 0x18
#define RNG_FIFO_DATA 0x20
#define RNG_FIFO_COUNT 0x24

static volatile int rng200_ok;

static inline volatile uint32_t *rng_reg(unsigned off)
{
	return (volatile uint32_t *)(PHYS_MAP + RNG200_BASE + off);
}

static void rng200_thread(void *arg)
{
	(void)arg;
	boot_wait_ready(120000);
	if (kernel_option("no_rng200")) {
		kprintf("Aléa : gigue, interruptions, commutations ; RNG200 non essayé (option no_rng200)\n");
		return;
	}
	if (fw_rev < 0x50000000) {
		kprintf("Aléa : RNG200 absent (émulateur)\n");
		return;
	}
	kprintf("Aléa : essai du RNG200 (no_rng200 pour l'éviter)...\n");
	*rng_reg(RNG_CTRL) &= 0xFFFFE000; /* arrêt, remise à zéro, mise en route */
	*rng_reg(RNG_INT_STATUS) = 0xFFFFFFFF;
	*rng_reg(RNG_SOFT_RESET) = 1;
	*rng_reg(RBG_SOFT_RESET) = 1;
	*rng_reg(RNG_SOFT_RESET) = 0;
	*rng_reg(RBG_SOFT_RESET) = 0;
	*rng_reg(RNG_CTRL) = (*rng_reg(RNG_CTRL) & 0xFFFFE000) | 1;
	uint64_t end = arch_ticks_ms() + 200, words = 0;
	uint32_t last = 0;
	while (words < 64 && arch_ticks_ms() < end) {
		if (!(*rng_reg(RNG_FIFO_COUNT) & 0xFF)) {
			sched_sleep(1);
			continue;
		}
		last = *rng_reg(RNG_FIFO_DATA);
		random_mix(last);
		words++;
	}
	if (!words) {
		kprintf("Aléa : RNG200 muet (FIFO vide après 200 ms)\n");
		return;
	}
	rng200_ok = 1;
	kprintf("Aléa : RNG200 répond, %lu mots lus, dernier %x\n", words, last);
}

int arch_hw_random(uint64_t *v)
{
	if (!rng200_ok || !(*rng_reg(RNG_FIFO_COUNT) & 0xFF))
		return 0;
	*v = *rng_reg(RNG_FIFO_DATA);
	return 1;
}

__attribute__((unused)) static void psci(uint64_t fn)
{
	register uint64_t x0 __asm__("x0") = fn;
	__asm__ volatile("smc #0" : "+r"(x0)::"memory");
}

void arch_reboot(void)
{
	kprintf("Redémarrage\n");
#ifndef BOARD_PI5
	/* chien de garde du bloc PM : 10 tics, puis redémarrage complet */
	uint32_t rstc = mmio_r(PM_BASE + 0x1C);
	mmio_w(PM_BASE + 0x24, 0x5A000000u | 10);
	mmio_w(PM_BASE + 0x1C, 0x5A000000u | (rstc & ~0x30u) | 0x20);
#else
	psci(0x84000009); /* SYSTEM_RESET */
#endif
	arch_halt_forever();
}

void arch_power_off(void)
{
#ifdef BOARD_PI5
	psci(0x84000008); /* SYSTEM_OFF */
#endif
	console_color(CON_WARN);
	kprintf("\nVous pouvez éteindre le Raspberry Pi.\n");
	console_color(CON_NORMAL);
	arch_halt_forever();
}

void arch_print_info(void)
{
	uint32_t max = 0, cur = arch_cpu_mhz(0, &max);
	kprintf("  carte : %s, firmware %x, %u cœur(s), ARM %u MHz (max %u)\n", BOARD_NAME, fw_rev, arch_cpu_count(),
		cur, max);
	kprintf("  révision %x ; RAM : %lu Mo (%s ; 1er Go jusqu'à %lx), écran %ux%u à %lx\n", board_rev, ram_top >> 20,
		mem_from_rev ? "d'après la révision" : "DTB", ram_low_end, fb.w, fb.h, fb.phys);
}

/* l'hyperviseur n'existe que sur PC (arch/x86_64/nvmm) */
int64_t sys_hv(uint64_t op, uint64_t a, uint64_t b, uint64_t c)
{
	(void)op, (void)a, (void)b, (void)c;
	return E_NOSYS;
}

void nvmm_korin_proc_exit(int pid)
{
	(void)pid;
}

/* ---- autres cœurs */

uint64_t smp_boot_stack[CPUS];
void secondary_entry(void);
static volatile int secondary_up;

void smp_secondary_main(uint64_t idx)
{
	cpu_init((unsigned)idx);
	vm_activate(0);
	sched_init_cpu((unsigned)idx, smp_boot_stack[idx]);
	gic_init_cpu();
	timer_init_cpu();
	cpu_set_online((unsigned)idx);
	__atomic_store_n(&secondary_up, 1, __ATOMIC_RELEASE);
	for (;;) {
		sched_reap();
		arch_wait();
	}
}

static void smp_start(void)
{
	uint64_t entry = virt_to_phys(secondary_entry);
	for (unsigned c = 1; c < CPUS; c++) {
		void *stack = kmalloc(KSTACK_SIZE);
		if (!stack)
			continue;
		smp_boot_stack[c] = (uint64_t)stack + KSTACK_SIZE;
		dcache_clean(&smp_boot_stack[c], 8);
		secondary_up = 0;
#ifndef BOARD_PI5
		uint64_t *spin = arch_phys_to_virt(0xD8 + c * 8);
		*spin = entry;
		dcache_clean_inval(spin, 8);
		__asm__ volatile("sev" ::: "memory");
#else
		register uint64_t x0 __asm__("x0") = 0xC4000003; /* PSCI CPU_ON */
		register uint64_t x1 __asm__("x1") = c << 8;     /* MPIDR du cœur (Aff1 sur le Cortex-A76) */
		register uint64_t x2 __asm__("x2") = entry;
		register uint64_t x3 __asm__("x3") = 0;
		__asm__ volatile("smc #0" : "+r"(x0) : "r"(x1), "r"(x2), "r"(x3) : "memory");
#endif
		uint64_t limit = arch_ticks_ms() + 1000;
		while (!__atomic_load_n(&secondary_up, __ATOMIC_ACQUIRE) && arch_ticks_ms() < limit)
			arch_cpu_relax();
	}
}

/* ---- démarrage */

void arch_boot(uint64_t dtb)
{
	dtb_phys = dtb;
	cpu_init(0);
	uart_init();
	kprintf("\nKorin OS : noyau commun en C sur %s\n", BOARD_NAME);

	uint32_t out[2] = {0, 0};
	if (mbox_tag(0x00010005, 0, 0, out, 2)) /* GET_ARM_MEMORY */
		ram_low_end = ALIGN_DOWN((uint64_t)out[0] + out[1], 0x200000);
	if (!ram_low_end)
		ram_low_end = 0x3C000000;
	mbox_tag(0x00000001, 0, 0, &fw_rev, 1);
	if (!fb_init(SCREEN_W, SCREEN_H))
		kprintf("Framebuffer : echec\n");

	build_regions();

	/* tables définitives : RAM, VideoCore non caché (framebuffer), périphériques */
	struct mmu_range mr[24];
	int n = 0;
	mr[n++] = (struct mmu_range){0, ram_low_end, MMU_NORMAL};
	mr[n++] = (struct mmu_range){ram_low_end, MEM_LOW_LIMIT, MMU_NC};
	for (int i = 0; i < ram_n && n < 16; i++) {
		uint64_t b = ram[i].base, e = ram[i].base + ram[i].size;
		if (e > MEM_LOW_LIMIT)
			mr[n++] = (struct mmu_range){b < MEM_LOW_LIMIT ? MEM_LOW_LIMIT : b, e, MMU_NORMAL};
	}
	static const uint64_t dev[][2] = {DEVICE_RANGES};
	for (unsigned i = 0; i < sizeof dev / sizeof dev[0]; i++)
		mr[n++] = (struct mmu_range){dev[i][0], dev[i][1], MMU_DEVICE};
	mmu_init(mr, n);

	if (fb.phys) {
		console_on_fb();
	}
	console_color(CON_ACCENT);
	kprintf("Korin OS pour %s : noyau commun en C\n", BOARD_NAME);
	console_color(CON_DIM);
	kprintf("Firmware %x, écran %ux%u\n\n", fw_rev, fb.w, fb.h);
	console_color(CON_NORMAL);

	pmm_init(regions, region_count);
	modules_scan(1);
	kprintf("Mémoire : %lu Mo libres en %d régions (RAM jusqu'à %lu Mo)\n", pmm_free_pages() * PAGE_SIZE >> 20,
		region_count, ram_top >> 20);

	sched_init_cpu(0, (uint64_t)boot_stack_top);
	cpu_set_online(0);
	gic_init_dist(PHYS_MAP + GICD_BASE, PHYS_MAP + GICC_BASE, IRQ_MAX);
	gic_init_cpu();
	timer_init_cpu();
	arch_irq_enable();
	kprintf("Interruptions : GIC-400, minuterie générique à 1000 Hz (%lu Hz)\n", arch_counter_hz());

	const void *img;
	uint64_t size;
#ifdef KORIN_MONITOR
	int monitor = initrd_find("init", &img, &size) != 0;
#else
	int monitor = 0;
	if (initrd_find("init", &img, &size) != 0)
		monitor_run(0);
#endif

	random_init();
	smp_start();
	kprintf("Cœurs : %u en marche\n", arch_cpu_count());

	console_color(CON_OK);
	kprintf("\nNoyau prêt.\n");
	console_color(CON_NORMAL);

	struct thread *alarms = thread_create(&kernel_process, "alarmes", signal_alarm_thread, 0);
	if (alarms)
		thread_start(alarms);
	struct thread *rng = thread_create(&kernel_process, "rng200", rng200_thread, 0);
	if (rng)
		thread_start(rng);
	if (monitor) {
		struct thread *mon = thread_create(&kernel_process, "moniteur", monitor_run, 0);
		if (mon)
			thread_start(mon);
	}
	const char *first = monitor ? "hello" : "init";
	if (initrd_find(first, &img, &size) == 0) {
		int pid = proc_spawn(first, img, size);
		if (pid < 0)
			kprintf("%s : erreur %d\n", first, pid);
		else if (!monitor) /* (marqueur de tools/ci/boot_test.py) */
			kprintf("Init : services de démarrage (initramfs), pid %d\n", pid);
	}

	/* thread inactif : libère ce qui est fini, attend la prochaine interruption */
	for (;;) {
		sched_reap();
		arch_wait();
	}
}
