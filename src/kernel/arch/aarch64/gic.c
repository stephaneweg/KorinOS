/* GIC-400 (GICv2) et minuterie générique d'ARM : comme gic.asm et timer.asm
 * du noyau asm du Pi. Toutes les lignes à la même priorité (pas
 * d'imbrication), les SPI en niveau vers le cœur 0, la minuterie physique
 * d'EL1 (CNTP, PPI 30) à 1000 Hz sur chaque cœur. */
#include <korin/arch.h>
#include <korin/proc.h>
#include <korin/sched.h>
#include <korin/spinlock.h>

#include "cpu.h"

#define GICD_CTLR 0x000
#define GICD_TYPER 0x004
#define GICD_ISENABLER 0x100
#define GICD_ICENABLER 0x180
#define GICD_ICPENDR 0x280
#define GICD_ICACTIVER 0x380
#define GICD_IPRIORITYR 0x400
#define GICD_ITARGETSR 0x800
#define GICD_ICFGR 0xC00
#define GICD_SGIR 0xF00
#define GICC_CTLR 0x000
#define GICC_PMR 0x004

#define PRIO 0xA0A0A0A0u
#define HZ 1000

static volatile uint8_t *gicd, *gicc;
static unsigned nirq;
static uint64_t timer_interval;

void gic_set_cpu_base(uint64_t gicc); /* (traps.c) */

static inline void w32(volatile uint8_t *b, unsigned off, uint32_t v)
{
	*(volatile uint32_t *)(b + off) = v;
}

static inline uint32_t r32(volatile uint8_t *b, unsigned off)
{
	return *(volatile uint32_t *)(b + off);
}

void gic_init_dist(uint64_t d, uint64_t c, unsigned lines)
{
	gicd = (volatile uint8_t *)d;
	gicc = (volatile uint8_t *)c;
	gic_set_cpu_base(c);
	w32(gicd, GICD_CTLR, 0);
	unsigned groups = (r32(gicd, GICD_TYPER) & 0x1F) + 1;
	nirq = groups * 32;
	if (lines && nirq > lines)
		nirq = lines;
	for (unsigned g = 1; g < groups; g++) {
		w32(gicd, GICD_ICENABLER + g * 4, 0xFFFFFFFF);
		w32(gicd, GICD_ICPENDR + g * 4, 0xFFFFFFFF);
		w32(gicd, GICD_ICACTIVER + g * 4, 0xFFFFFFFF);
		w32(gicd, GICD_ICFGR + g * 8, 0); /* SPI en niveau */
		w32(gicd, GICD_ICFGR + g * 8 + 4, 0);
	}
	for (unsigned i = 32; i < groups * 32; i += 4) {
		w32(gicd, GICD_IPRIORITYR + i, PRIO);
		w32(gicd, GICD_ITARGETSR + i, 0x01010101); /* cœur 0 */
	}
	w32(gicd, GICD_CTLR, 1);
}

void gic_init_cpu(void)
{
	w32(gicd, GICD_ICENABLER, 0xFFFF0000); /* PPI coupées */
	w32(gicd, GICD_ISENABLER, 0xFFFF);     /* SGI (entre cœurs) */
	w32(gicd, GICD_ICPENDR, 0xFFFFFFFF);
	w32(gicd, GICD_ICACTIVER, 0xFFFFFFFF);
	for (unsigned i = 0; i < 32; i += 4)
		w32(gicd, GICD_IPRIORITYR + i, PRIO);
	w32(gicc, GICC_PMR, 0xF0);
	w32(gicc, GICC_CTLR, 1);
}

void gic_enable(unsigned id, int on)
{
	if (id >= 1020)
		return;
	w32(gicd, (on ? GICD_ISENABLER : GICD_ICENABLER) + (id / 32) * 4, 1u << (id % 32));
}

void gic_send_sgi(unsigned cpu, unsigned sgi)
{
	__asm__ volatile("dsb ishst" ::: "memory");
	w32(gicd, GICD_SGIR, (1u << (16 + cpu)) | (sgi & 15));
}

unsigned gic_lines(void)
{
	return nirq;
}

/* ---- minuterie */

void timer_init_cpu(void)
{
	if (!timer_interval)
		timer_interval = SYSREG_READ(cntfrq_el0) / HZ;
	/* compteurs lisibles en EL0 (EL0PCTEN, EL0VCTEN) : pilotes en service, libposix */
	SYSREG_WRITE(cntkctl_el1, SYSREG_READ(cntkctl_el1) | 3);
	SYSREG_WRITE(cntp_cval_el0, SYSREG_READ(cntpct_el0) + timer_interval);
	SYSREG_WRITE(cntp_ctl_el0, 1); /* ENABLE, IMASK = 0 */
	isb();
	gic_enable(IRQ_TIMER, 1);
}

void timer_irq(void)
{
	/* échéance suivante : intervalle fixe (pas de dérive), sans retard qui s'accumule */
	uint64_t now = SYSREG_READ(cntpct_el0), cval = SYSREG_READ(cntp_cval_el0) + timer_interval;
	if (cval <= now)
		cval = now + timer_interval;
	SYSREG_WRITE(cntp_cval_el0, cval);
	isb();
	if (arch_cpu_id() == 0)
		random_mix(now);
	sched_tick();
}
