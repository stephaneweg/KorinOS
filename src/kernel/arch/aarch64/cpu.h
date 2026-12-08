/* Processeur ARMv8-A (AArch64) : trame d'exception, structure du cœur,
 * registres système. Commun à toute carte ARM (arch/pi, docs/etude/NOYAU-PI-C.md). */
#ifndef KORIN_AARCH64_CPU_H
#define KORIN_AARCH64_CPU_H

#include <stdint.h>

/* Trame d'exception : la même que le noyau asm du Pi (vectors.asm, FR_*), 272 octets */
struct regs {
	uint64_t x[31]; /* +0 .. +240 */
	uint64_t sp;    /* +248 : SP_EL0 */
	uint64_t elr;   /* +256 */
	uint64_t spsr;  /* +264 */
};
_Static_assert(sizeof(struct regs) == 272, "trame d'exception");

/* la moitié haute : toute la mémoire physique à PHYS_MAP (le noyau y est lié) */
#define PHYS_MAP 0xFFFF000000000000ULL

/* MAIR_EL1 : 0 Device-nGnRnE, 1 Normal WB, 2 Normal non cachée (comme inc/mmu.inc) */
#define MAIR_DEVICE 0
#define MAIR_NORMAL 1
#define MAIR_NC 2
#define MAIR_VALUE (0x00ULL | (0xFFULL << 8) | (0x44ULL << 16))

#define PTE_VALID 1ULL
#define PTE_TABLE 3ULL
#define PTE_PAGE 3ULL
#define PTE_BLOCK 1ULL
#define PTE_ATTR(i) ((uint64_t)(i) << 2)
#define PTE_AP_EL0 (1ULL << 6) /* EL0 a accès */
#define PTE_AP_RO (1ULL << 7)  /* lecture seule */
#define PTE_SH_INNER (3ULL << 8)
#define PTE_AF (1ULL << 10)
#define PTE_NG (1ULL << 11)
#define PTE_PXN (1ULL << 53)
#define PTE_UXN (1ULL << 54)
#define PTE_SW_SHARED (1ULL << 55) /* (logiciel) page qui n'est pas au process */
#define PTE_SW_COW (1ULL << 56)    /* (logiciel) copie sur écriture */
#define PTE_SW_NOREAD (1ULL << 57) /* (logiciel) PROT_NONE : présente, sans accès d'EL0 */
#define PTE_ADDR_MASK 0x0000FFFFFFFFF000ULL

#define CPACR_FP_TRAP_EL0 (1ULL << 20) /* FPEN = 01 : EL1 libre, EL0 piégé */
#define CPACR_FP_ON (3ULL << 20)

#define SPSR_EL0T 0ULL
#define SPSR_EL1H 5ULL

#define MAX_CPUS_AARCH64 8

/* un cœur (TPIDR_EL1) */
struct cpu {
	unsigned index;
	volatile int online;
	uint64_t mpidr;
	uint64_t boot_stack_top; /* pile de démarrage (thread inactif) */
};

struct cpu *cpu_get(unsigned idx);
void cpu_init(unsigned idx);
void cpu_set_online(unsigned idx);

/* état d'un thread : registre de thread d'EL0, FP/SIMD (gardé seulement s'il a servi) */
struct arch_thread {
	uint64_t tpidr;
	int fp_used;
	uint32_t fpcr, fpsr;
	uint32_t pad;
	__uint128_t v[32] __attribute__((aligned(16)));
};

/* (switch.S) */
void fp_save(struct arch_thread *a);
void fp_restore(const struct arch_thread *a);
void fp_zero(void);

#define SYSREG_READ(name)                                                  \
	({                                                                 \
		uint64_t _v;                                               \
		__asm__ volatile("mrs %0, " #name : "=r"(_v)::"memory"); \
		_v;                                                        \
	})
#define SYSREG_WRITE(name, v) __asm__ volatile("msr " #name ", %0" ::"r"((uint64_t)(v)) : "memory")

static inline void isb(void)
{
	__asm__ volatile("isb" ::: "memory");
}
static inline void dsb_ish(void)
{
	__asm__ volatile("dsb ish" ::: "memory");
}
static inline void dsb_sy(void)
{
	__asm__ volatile("dsb sy" ::: "memory");
}

/* caches : nettoyage (+ invalidation) d'une plage, jusqu'au point de cohérence */
void dcache_clean_inval(const void *p, uint64_t len);
void dcache_clean(const void *p, uint64_t len);

/* entrées d'exception (traps.c), minuterie et GIC (timer.c, gic.c) */
void traps_init(void);
void gic_init_dist(uint64_t gicd, uint64_t gicc, unsigned lines);
void gic_init_cpu(void);
void gic_enable(unsigned intid, int on);
void gic_send_sgi(unsigned cpu, unsigned sgi);
void timer_init_cpu(void);
void timer_irq(void);
#define IRQ_TIMER 30 /* CNTPNSIRQ */
#define SGI_KICK 0
#define SGI_MEMBARRIER 1
void membarrier_ipi(void); /* (cpu.c, depuis irq_c) */

/* fournis par la carte (arch/pi) */
void board_irq_line_fired(unsigned intid);
unsigned board_irq_lines(void);

#endif
