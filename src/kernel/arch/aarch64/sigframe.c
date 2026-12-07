/* Trame d'un gestionnaire de signal sur AArch64 : celle du noyau asm du Pi
 * (signal.asm, SGF_* de src/inc/syscalls.inc), comme Linux arm64 :
 *   +0    siginfo (128 o) : +0 signo, +8 code, +16 adresse
 *   +128  ucontext : +16 ss_sp, +24 ss_flags, +32 ss_size, +40 masque,
 *         +176 fault_address, +184 x0..x30, +432 sp, +440 pc, +448 pstate,
 *         +464 fpsimd_context (magie, taille, fpsr, fpcr, v0..v31), si le
 *         thread a touché au FP/SIMD
 * Le gestionnaire reçoit x0 = signal, x1 = siginfo, x2 = ucontext, x30 = le
 * retour donné à SIG_ACTION (il fait SIG_RETURN avec sp = la trame). */
#include <korin/arch.h>
#include <korin/kheap.h>
#include <korin/lib.h>
#include <korin/mm.h>
#include <korin/sched.h>
#include <korin/signal.h>
#include <korin/vm.h>

#include "cpu.h"

#define SGF_UC 128
#define UCX_SS_SP 16
#define UCX_SS_FLAGS 24
#define UCX_SS_SIZE 32
#define UCX_SIGMASK 40
#define UCX_FAULT 176
#define UCX_REGS 184
#define UCX_SP 432
#define UCX_PC 440
#define UCX_PSTATE 448
#define UCX_FP 464
#define FPSIMD_MAGIC 0x46508001U
#define FPSIMD_SIZE 528
#define UCX_SIZE (UCX_FP + 1024)
#define SGF_SIZE (SGF_UC + UCX_SIZE)

void fp_flush_current(void); /* (cpu.c) */

int arch_signal_frame(void *frame, int sig, int code, uint64_t addr, uint64_t handler, uint64_t restorer,
		      uint64_t old_mask, uint64_t stack_top)
{
	struct regs *r = frame;
	struct thread *t = sched_current();
	struct arch_thread *a = t->arch_state;
	uint64_t sp = ((stack_top ? stack_top : r->sp) - SGF_SIZE) & ~15ULL;
	uint8_t *b = kzalloc(SGF_SIZE);
	if (!b)
		return -1;
	*(int32_t *)b = sig;
	*(int32_t *)(b + 8) = code;
	*(uint64_t *)(b + 16) = addr;
	uint8_t *uc = b + SGF_UC;
	*(uint64_t *)(uc + UCX_SS_SP) = t->alt_sp;
	*(uint64_t *)(uc + UCX_SS_SIZE) = t->alt_size;
	*(int32_t *)(uc + UCX_SS_FLAGS) = t->alt_size ? 0 : 2; /* SS_DISABLE */
	*(uint64_t *)(uc + UCX_SIGMASK) = old_mask;
	*(uint64_t *)(uc + UCX_FAULT) = addr;
	memcpy(uc + UCX_REGS, r->x, 31 * 8);
	*(uint64_t *)(uc + UCX_SP) = r->sp;
	*(uint64_t *)(uc + UCX_PC) = r->elr;
	*(uint64_t *)(uc + UCX_PSTATE) = r->spsr;
	if (a && a->fp_used) {
		fp_flush_current();
		uint8_t *f = uc + UCX_FP;
		*(uint32_t *)f = FPSIMD_MAGIC;
		*(uint32_t *)(f + 4) = FPSIMD_SIZE;
		*(uint32_t *)(f + 8) = a->fpsr;
		*(uint32_t *)(f + 12) = a->fpcr;
		memcpy(f + 16, a->v, 512);
	}
	int bad = copy_to_user(sp, b, SGF_SIZE);
	kfree(b);
	if (bad)
		return -1;
	r->x[0] = (uint64_t)sig;
	r->x[1] = sp;
	r->x[2] = sp + SGF_UC;
	r->x[30] = restorer;
	r->sp = sp;
	r->elr = handler;
	return 0;
}

int arch_signal_return(void *frame, uint64_t *mask)
{
	struct regs *r = frame;
	uint64_t base = r->sp;
	if (base & 15)
		return -1;
	uint8_t *uc = kmalloc(UCX_SIZE);
	if (!uc)
		return -1;
	if (copy_from_user(uc, base + SGF_UC, UCX_SIZE)) {
		kfree(uc);
		return -1;
	}
	uint64_t pc = *(uint64_t *)(uc + UCX_PC), sp = *(uint64_t *)(uc + UCX_SP);
	if (!user_addr_ok(pc) || !user_addr_ok(sp)) {
		kfree(uc);
		return -1;
	}
	memcpy(r->x, uc + UCX_REGS, 31 * 8);
	r->sp = sp;
	r->elr = pc;
	r->spsr = *(uint64_t *)(uc + UCX_PSTATE) & 0xF0000000ULL; /* NZCV seulement : EL0t, IRQ permises */
	*mask = *(uint64_t *)(uc + UCX_SIGMASK);
	struct arch_thread *a = sched_current()->arch_state;
	uint8_t *f = uc + UCX_FP;
	if (a && a->fp_used && *(uint32_t *)f == FPSIMD_MAGIC) {
		a->fpsr = *(uint32_t *)(f + 8);
		a->fpcr = *(uint32_t *)(f + 12);
		memcpy(a->v, f + 16, 512);
		fp_restore(a);
	}
	kfree(uc);
	return 0;
}

int arch_signal_frame_syscall(void *frame, uint32_t nr)
{
	struct regs *r = frame;
	return copy_to_user(r->x[1] + 24, &nr, 4) ? -1 : 0; /* (x1 = siginfo) */
}
