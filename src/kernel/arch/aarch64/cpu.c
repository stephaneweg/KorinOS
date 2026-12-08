/* Processeur AArch64 : cœurs (TPIDR_EL1), interruptions, threads (pile du
 * noyau, FP/SIMD paresseux, TPIDR_EL0), bascule, fork et exec, compteur
 * générique, caches. Commun à toute carte ARMv8-A. */
#include <stddef.h>
#include <korin/arch.h>
#include <korin/kheap.h>
#include <korin/lib.h>
#include <korin/sched.h>

#include "cpu.h"

static struct cpu cpus[MAX_CPUS_AARCH64];
static volatile unsigned online_count;

_Static_assert(offsetof(struct arch_thread, fpcr) == 12, "fp_save");
_Static_assert(offsetof(struct arch_thread, fpsr) == 16, "fp_save");
_Static_assert(offsetof(struct arch_thread, v) == 32, "fp_save");

void thread_trampoline(void);
void fork_trampoline(void);
void context_switch(uint64_t *save_sp, uint64_t new_sp);
__attribute__((noreturn)) void enter_frame(struct regs *r);

struct cpu *cpu_get(unsigned idx)
{
	return &cpus[idx];
}

void cpu_init(unsigned idx)
{
	struct cpu *c = &cpus[idx];
	c->index = idx;
	c->mpidr = SYSREG_READ(mpidr_el1);
	SYSREG_WRITE(tpidr_el1, (uint64_t)c);
	SYSREG_WRITE(cpacr_el1, CPACR_FP_TRAP_EL0); /* FP libre en EL1 (jamais utilisée), piégée en EL0 */
	SYSREG_WRITE(tpidr_el0, 0);
	isb();
}

void cpu_set_online(unsigned idx)
{
	cpus[idx].online = 1;
	__atomic_add_fetch(&online_count, 1, __ATOMIC_SEQ_CST);
}

unsigned arch_cpu_id(void)
{
	return ((struct cpu *)SYSREG_READ(tpidr_el1))->index;
}

unsigned arch_cpu_count(void)
{
	return online_count;
}

void arch_cpu_relax(void)
{
	__asm__ volatile("yield" ::: "memory");
}

void arch_cpu_kick(unsigned cpu)
{
	gic_send_sgi(cpu, SGI_KICK);
}

void arch_wait(void)
{
	__asm__ volatile("msr daifclr, #2; wfi" ::: "memory");
}

void arch_irq_enable(void)
{
	__asm__ volatile("msr daifclr, #2" ::: "memory");
}

void arch_irq_disable(void)
{
	__asm__ volatile("msr daifset, #2" ::: "memory");
}

uint64_t arch_irq_save(void)
{
	uint64_t f = SYSREG_READ(daif);
	__asm__ volatile("msr daifset, #2" ::: "memory");
	return f;
}

void arch_irq_restore(uint64_t f)
{
	if (!(f & (1 << 7)))
		__asm__ volatile("msr daifclr, #2" ::: "memory");
}

void arch_halt_forever(void)
{
	for (;;)
		__asm__ volatile("msr daifset, #0xF; wfi" ::: "memory");
}

int arch_elf_machine(void)
{
	return 183; /* EM_AARCH64 */
}

/* le compteur générique : temps et cycles */
uint64_t arch_counter_hz(void)
{
	return SYSREG_READ(cntfrq_el0);
}

uint64_t arch_cycles(void)
{
	return SYSREG_READ(cntpct_el0);
}

uint64_t arch_ticks_ms(void)
{
	static uint64_t div;
	if (!div)
		div = SYSREG_READ(cntfrq_el0) / 1000;
	return SYSREG_READ(cntpct_el0) / div;
}

/* ---- caches */

static uint64_t dline(void)
{
	return 4ULL << ((SYSREG_READ(ctr_el0) >> 16) & 15);
}

void dcache_clean_inval(const void *p, uint64_t len)
{
	uint64_t l = dline(), a = (uint64_t)p & ~(l - 1), end = (uint64_t)p + len;
	for (; a < end; a += l)
		__asm__ volatile("dc civac, %0" ::"r"(a) : "memory");
	dsb_sy();
}

void dcache_clean(const void *p, uint64_t len)
{
	uint64_t l = dline(), a = (uint64_t)p & ~(l - 1), end = (uint64_t)p + len;
	for (; a < end; a += l)
		__asm__ volatile("dc cvac, %0" ::"r"(a) : "memory");
	dsb_sy();
}

/* ---- threads */

void arch_set_tls(uint64_t v)
{
	struct thread *t = sched_current();
	if (t && t->arch_state)
		((struct arch_thread *)t->arch_state)->tpidr = v;
	SYSREG_WRITE(tpidr_el0, v);
}

uint64_t arch_get_tls(void)
{
	return SYSREG_READ(tpidr_el0);
}

int arch_thread_init(struct thread *t)
{
	struct arch_thread *a = kzalloc(sizeof *a);
	if (!a)
		return -1;
	t->arch_state = a;
	return 0;
}

void arch_thread_free(struct thread *t)
{
	kfree(t->arch_state);
	t->arch_state = 0;
}

void arch_thread_setup(struct thread *t, void (*fn)(void *), void *arg)
{
	uint64_t *sp = (uint64_t *)(t->kstack_top - 96);
	memset(sp, 0, 96);
	sp[0] = (uint64_t)fn;  /* x19 */
	sp[1] = (uint64_t)arg; /* x20 */
	sp[11] = (uint64_t)thread_trampoline; /* x30 */
	t->arch_sp = (uint64_t)sp;
}

/* le thread courant laisse le FP/SIMD dans son état (avant fork, signal) */
void fp_flush_current(void)
{
	struct thread *t = sched_current();
	struct arch_thread *a = t ? t->arch_state : 0;
	if (a && a->fp_used)
		fp_save(a);
}

/* fils de fork : il repart de la trame de l'appel du père, x0 = 0, avec le
 * même FP/SIMD et le même registre de thread */
void arch_fork_setup(struct thread *child, const void *parent_frame)
{
	struct regs *r = (struct regs *)(child->kstack_top - sizeof(struct regs));
	memcpy(r, parent_frame, sizeof *r);
	r->x[0] = 0;
	struct arch_thread *ca = child->arch_state, *pa = sched_current()->arch_state;
	fp_flush_current();
	if (pa) {
		ca->fp_used = pa->fp_used;
		ca->fpcr = pa->fpcr;
		ca->fpsr = pa->fpsr;
		memcpy(ca->v, pa->v, sizeof ca->v);
	}
	ca->tpidr = SYSREG_READ(tpidr_el0);
	uint64_t *sp = (uint64_t *)((uint64_t)r - 96);
	memset(sp, 0, 96);
	sp[0] = (uint64_t)r; /* x19 : la trame */
	sp[11] = (uint64_t)fork_trampoline;
	child->arch_sp = (uint64_t)sp;
}

/* exec : registres du programme neuf, FP/SIMD neuf (piégé au premier usage), TPIDR_EL0 = 0 */
void arch_exec_frame(void *frame, uint64_t entry, uint64_t sp, uint64_t arg)
{
	struct regs *r = frame;
	memset(r, 0, sizeof *r);
	r->elr = entry;
	r->sp = sp;
	r->x[0] = arg;
	r->spsr = SPSR_EL0T;
	struct arch_thread *a = sched_current()->arch_state;
	if (a)
		a->fp_used = 0;
	SYSREG_WRITE(cpacr_el1, CPACR_FP_TRAP_EL0);
	isb();
	arch_set_tls(0);
}

void arch_enter_user(uint64_t entry, uint64_t stack, uint64_t arg)
{
	arch_irq_disable();
	struct thread *t = sched_current();
	struct regs *r = (struct regs *)(t->kstack_top - sizeof(struct regs));
	memset(r, 0, sizeof *r);
	r->elr = entry;
	r->sp = stack;
	r->x[0] = arg;
	r->spsr = SPSR_EL0T;
	struct arch_thread *a = t->arch_state;
	SYSREG_WRITE(tpidr_el0, a ? a->tpidr : 0);
	SYSREG_WRITE(cpacr_el1, a && a->fp_used ? CPACR_FP_ON : CPACR_FP_TRAP_EL0);
	isb();
	enter_frame(r);
}

/* premier usage du FP/SIMD par un thread d'EL0 : registres à zéro (rien d'un
 * autre process), FP permis */
void fp_first_use(void)
{
	struct arch_thread *a = sched_current()->arch_state;
	SYSREG_WRITE(cpacr_el1, CPACR_FP_ON);
	isb();
	fp_zero();
	if (a)
		a->fp_used = 1;
}

void arch_context_switch(struct thread *prev, struct thread *next)
{
	/* le noyau n'utilise pas le FP/SIMD (-mgeneral-regs-only) : celui du
	 * thread qui part est sauvé s'il a servi, celui du suivant remis */
	struct arch_thread *pa = prev->arch_state, *na = next->arch_state;
	if (pa) {
		if (pa->fp_used)
			fp_save(pa);
		pa->tpidr = SYSREG_READ(tpidr_el0);
	}
	if (na) {
		if (na->fp_used)
			fp_restore(na);
		SYSREG_WRITE(tpidr_el0, na->tpidr);
		SYSREG_WRITE(cpacr_el1, na->fp_used ? CPACR_FP_ON : CPACR_FP_TRAP_EL0);
	} else {
		SYSREG_WRITE(cpacr_el1, CPACR_FP_TRAP_EL0);
	}
	isb();
	context_switch(&prev->arch_sp, next->arch_sp);
}

uint64_t arch_frame_sp(void *frame)
{
	return ((struct regs *)frame)->sp;
}

/* membarrier (signal.asm du Pi) : une SGI à chaque autre cœur qui fait tourner un thread de p ; il passe une
 * barrière et répond ; le retour d'interruption synchronise le cœur. Attente des réponses : 10 ms au plus (un
 * cœur qui a changé de process entre-temps a de toute façon passé une exception). */
#define MB_CPUS 64 /* (le Pi en a 4) */
static volatile uint64_t mb_ack[MB_CPUS];

void membarrier_ipi(void)
{
	__asm__ volatile("dmb ish" ::: "memory");
	unsigned c = arch_cpu_id();
	if (c < MB_CPUS)
		__atomic_add_fetch(&mb_ack[c], 1, __ATOMIC_RELEASE);
}

void arch_membarrier(struct process *p)
{
	unsigned me = arch_cpu_id(), n = arch_cpu_count();
	uint64_t seen[MB_CPUS], wait = 0;
	__asm__ volatile("dmb ish" ::: "memory");
	for (unsigned c = 0; c < n && c < MB_CPUS; c++)
		if (c != me && sched_cpu_runs(c, p)) {
			seen[c] = __atomic_load_n(&mb_ack[c], __ATOMIC_ACQUIRE);
			wait |= 1ULL << c;
			gic_send_sgi(c, SGI_MEMBARRIER);
		}
	uint64_t end = arch_ticks_ms() + 10;
	while (wait && arch_ticks_ms() <= end)
		for (unsigned c = 0; c < n && c < MB_CPUS; c++)
			if ((wait >> c & 1) && __atomic_load_n(&mb_ack[c], __ATOMIC_ACQUIRE) != seen[c])
				wait &= ~(1ULL << c);
	__asm__ volatile("dmb ish" ::: "memory");
}
