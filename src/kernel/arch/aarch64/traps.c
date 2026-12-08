/* Exceptions d'AArch64 (vectors.S) : appels système (svc 0, x8 = numéro,
 * x0..x5, résultat dans x0, comme le noyau asm du Pi), fautes de page
 * (régions paresseuses, copie sur écriture : core/mm.c), premier usage du
 * FP/SIMD, fautes d'un process (signal ou fin), interruptions (GIC). */
#include <korin/arch.h>
#include <korin/console.h>
#include <korin/lib.h>
#include <korin/mm.h>
#include <korin/proc.h>
#include <korin/sched.h>
#include <korin/signal.h>
#include <korin/syscall.h>
#include <korin/vm.h>

#include "cpu.h"

#define EC_UNKNOWN 0x00
#define EC_FP 0x07
#define EC_SVC64 0x15
#define EC_SYS64 0x18
#define EC_IABT_EL0 0x20
#define EC_IABT_EL1 0x21
#define EC_PC_ALIGN 0x22
#define EC_DABT_EL0 0x24
#define EC_DABT_EL1 0x25
#define EC_SP_ALIGN 0x26
#define EC_FP_EXC 0x2C
#define EC_BRK 0x3C

extern char user_copy_start[], user_copy_end[], user_copy_fault[]; /* (vectors.S) */
void fp_first_use(void);                                            /* (cpu.c) */

static int is_user_frame(const struct regs *r)
{
	return (r->spsr & 0xF) == 0; /* EL0t */
}

/* faute de traduction, d'accès ou de droits (pas d'alignement, de parité…) */
static int resolvable_fault(uint64_t esr)
{
	unsigned fsc = esr & 0x3F;
	return (fsc >= 0x04 && fsc <= 0x07) || (fsc >= 0x08 && fsc <= 0x0B) || (fsc >= 0x0C && fsc <= 0x0F);
}

static void dump(const struct regs *r, uint64_t esr, uint64_t far)
{
	kprintf("  ESR %lx  ELR %016lx  FAR %016lx  SPSR %lx  SP_EL0 %016lx\n", esr, r->elr, far, r->spsr, r->sp);
	for (int i = 0; i < 30; i += 3)
		kprintf("  x%-2d %016lx  x%-2d %016lx  x%-2d %016lx\n", i, r->x[i], i + 1, r->x[i + 1], i + 2,
			r->x[i + 2]);
	kprintf("  x30 %016lx\n", r->x[30]);
}

__attribute__((noreturn)) void bad_exception_c(struct regs *r, uint64_t n)
{
	console_color(CON_ERROR);
	kprintf("\nException inattendue (vecteur %lu)\n", n);
	console_color(CON_NORMAL);
	dump(r, SYSREG_READ(esr_el1), SYSREG_READ(far_el1));
	arch_halt_forever();
}

void el1_sync_c(struct regs *r)
{
	uint64_t esr = SYSREG_READ(esr_el1), far = SYSREG_READ(far_el1);
	unsigned ec = (unsigned)(esr >> 26);
	struct thread *t = sched_current();
	/* le noyau touche la mémoire d'un process (copy_*_user, ou une page pas encore amenée) */
	if (ec == EC_DABT_EL1 && far < vm_user_top && resolvable_fault(esr) && t && t->proc && t->proc->vm) {
		int write = (esr >> 6) & 1;
		int irq_on = !(r->spsr & (1 << 7)); /* (l'état d'interruption de l'appel interrompu) */
		if (t->proc->mm) {
			if (irq_on)
				arch_irq_enable();
			int ok = mm_fault(t->proc, far, write, 0) == 0;
			arch_irq_disable();
			if (ok)
				return;
		}
		if (r->elr >= (uint64_t)user_copy_start && r->elr < (uint64_t)user_copy_end) {
			r->elr = (uint64_t)user_copy_fault; /* E_FAULT à l'appelant */
			return;
		}
		kprintf("\nprocess %d (%s) arrêté : adresse %lx inaccessible pendant un appel (pc %lx)\n",
			t->proc->pid, t->proc->name, far, r->elr);
		if (irq_on)
			arch_irq_enable();
		proc_exit(-SIGSEGV);
	}
	console_color(CON_ERROR);
	kprintf("\nException du noyau, classe %x\n", ec);
	console_color(CON_NORMAL);
	dump(r, esr, far);
	arch_halt_forever();
}

static void syscall(struct regs *r)
{
	struct thread *t = sched_current();
	t->uregs = r;
	t->frame_replaced = 0;
	/* capture de syscall (SYS_SYSCALL_CAPTURE) : l'instruction svc est 4 octets avant elr */
	if (signal_capture(r, r->elr - 4, r->x[8]))
		return;
	uint64_t a[6] = {r->x[0], r->x[1], r->x[2], r->x[3], r->x[4], r->x[5]};
	int64_t ret = syscall_dispatch(r->x[8], a);
	if (!t->frame_replaced)
		r->x[0] = (uint64_t)ret;
}

static void user_fault(struct regs *r, uint64_t esr, uint64_t far, unsigned ec)
{
	struct thread *t = sched_current();
	int sig = SIGSEGV, code = 0;
	uint64_t addr = far;
	switch (ec) {
	case EC_IABT_EL0:
	case EC_DABT_EL0: {
		unsigned fsc = esr & 0x3F;
		code = (fsc >= 0x0C && fsc <= 0x0F) ? 2 : 1; /* SEGV_ACCERR, SEGV_MAPERR */
		if (fsc == 0x21) {                          /* alignement */
			sig = SIGBUS;
			code = 1;
		}
		break;
	}
	case EC_PC_ALIGN:
	case EC_SP_ALIGN:
		sig = SIGBUS;
		code = 1; /* BUS_ADRALN */
		break;
	case EC_FP_EXC:
		sig = SIGFPE;
		addr = r->elr;
		break;
	case EC_BRK:
		sig = SIGTRAP;
		addr = r->elr;
		break;
	default:
		sig = SIGILL;
		code = 1; /* ILL_ILLOPC */
		addr = r->elr;
		break;
	}
	if (signal_fault(r, sig, code, addr))
		return;
	console_color(CON_WARN);
	kprintf("\n[pid %d] %s : faute, process tué. ESR=%lx ELR=%lx FAR=%lx\n", t->proc->pid, t->proc->name, esr,
		r->elr, far);
	console_color(CON_NORMAL);
	proc_exit(-sig);
}

void el0_sync_c(struct regs *r)
{
	uint64_t esr = SYSREG_READ(esr_el1), far = SYSREG_READ(far_el1);
	unsigned ec = (unsigned)(esr >> 26);
	arch_irq_enable(); /* appel préemptible */
	switch (ec) {
	case EC_SVC64:
		syscall(r);
		break;
	case EC_FP:
		fp_first_use();
		break;
	case EC_IABT_EL0:
	case EC_DABT_EL0: {
		struct thread *t = sched_current();
		/* (une maintenance de cache, CM, compte comme une lecture) */
		int write = ec == EC_DABT_EL0 && ((esr >> 6) & 1) && !((esr >> 8) & 1);
		if (resolvable_fault(esr) && far < vm_user_top && t->proc->mm &&
		    mm_fault(t->proc, far, write, ec == EC_IABT_EL0) == 0)
			break;
		user_fault(r, esr, far, ec);
		break;
	}
	default:
		user_fault(r, esr, far, ec);
		break;
	}
	signal_user_return(r); /* mort différée, arrêt, signaux */
}

static uint64_t gicc_base;

void gic_set_cpu_base(uint64_t gicc)
{
	gicc_base = gicc;
}

void hw_irq_fired(unsigned line);

void irq_c(struct regs *r)
{
	volatile uint32_t *gicc = (volatile uint32_t *)gicc_base;
	for (;;) {
		uint32_t iar = gicc[0x0C / 4];
		uint32_t id = iar & 0x3FF;
		if (id >= 1020)
			break;
		if (id == IRQ_TIMER) {
			timer_irq();
		} else if (id < 16) {
			if (id == SGI_MEMBARRIER)
				membarrier_ipi();
			/* SGI_KICK : passer par l'ordonnanceur (sched_irq_exit) */
		} else {
			gic_enable(id, 0); /* masquée jusqu'à IRQ_ACK du pilote */
			board_irq_line_fired(id);
			hw_irq_fired(id);
		}
		gicc[0x10 / 4] = iar; /* EOI */
	}
	sched_irq_exit();
	if (is_user_frame(r))
		signal_user_return(r); /* mort différée, arrêt, signaux : au retour en EL0 */
}
