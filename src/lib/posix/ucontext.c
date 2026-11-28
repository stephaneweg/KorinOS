/*
 * ucontext.c -- getcontext, setcontext, makecontext et swapcontext (libposix, docs/POSIX.md) : changer
 * de pile dans un meme thread. Ajoutes le 28/11/2026 pour QEMU (docs/QEMU.md), dont les coroutines
 * (util/coroutine-ucontext.c) creent leur pile par makecontext et swapcontext, puis passent de l'une a
 * l'autre par sigsetjmp et siglongjmp.
 *
 * Le PC seulement (x86-64) : le contexte est celui de sys/ucontext.h (disposition de Linux x86-64).
 * On garde ce que l'ABI demande de garder a travers un appel (rbx, rbp, r12-r15, rsp, le mot de controle
 * du x87 et le MXCSR), plus rdi, rsi, rdx, rcx, r8, r9 (les arguments de makecontext) et le masque des
 * signaux (un appel au noyau, comme la glibc). Ni les registres SSE ni la pile x87 : ils ne survivent
 * pas a un appel. Le Pi (AArch64) ne les a pas encore : rien ne les demande.
 *
 * Copyright (c) 2026 Stéphane Wegener. MIT licence: Permission is hereby granted, free of
 * charge, to any person obtaining a copy of this software and associated documentation files
 * (the "Software"), to deal in the Software without restriction, including without limitation
 * the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
 * the Software, and to permit persons to whom the Software is furnished to do so, subject to the
 * following conditions: The above copyright notice and this permission notice shall be included
 * in all copies or substantial portions of the Software. THE SOFTWARE IS PROVIDED "AS IS",
 * WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED.
 */
#if defined(__x86_64__)
#include <stdarg.h>
#include <stddef.h>
#include <stdlib.h>
#include <signal.h>
#include <ucontext.h>

/* les decalages ecrits dans l'assembleur ci-dessous */
#define G(r)	(offsetof (ucontext_t, uc_mcontext.gregs) + 8 * (r))
_Static_assert (G (REG_R8) == 40 && G (REG_R9) == 48 && G (REG_R12) == 72 && G (REG_R13) == 80, "gregs");
_Static_assert (G (REG_R14) == 88 && G (REG_R15) == 96 && G (REG_RDI) == 104 && G (REG_RSI) == 112, "gregs");
_Static_assert (G (REG_RBP) == 120 && G (REG_RBX) == 128 && G (REG_RDX) == 136 && G (REG_RCX) == 152, "gregs");
_Static_assert (G (REG_RSP) == 160 && G (REG_RIP) == 168, "gregs");
_Static_assert (offsetof (ucontext_t, uc_mcontext.fpregs) == 224, "fpregs");
_Static_assert (offsetof (ucontext_t, __fpregs_mem) == 320, "__fpregs_mem");
_Static_assert (offsetof (struct _libc_fpstate, mxcsr) == 24, "mxcsr");

/* le masque : la partie en C, appelee par l'assembleur */
int __posix_uc_savemask (ucontext_t *u)
{
	sigprocmask (SIG_BLOCK, 0, &u->uc_sigmask);
	return 0;
}

void __posix_uc_setmask (const ucontext_t *u)
{
	sigprocmask (SIG_SETMASK, &u->uc_sigmask, 0);
}

void __posix_uc_swapmask (ucontext_t *o, const ucontext_t *u)
{
	sigprocmask (SIG_SETMASK, &u->uc_sigmask, &o->uc_sigmask);
}

/* Les registres du contexte en %rdi (getcontext, swapcontext) ; rip et rsp : ceux de l'appelant, au
 * retour de l'appel. __posix_uc_load : rdx = le contexte a reprendre ; rip est pousse sur sa pile, puis
 * ret y va (makecontext : la pile porte deja l'adresse de __posix_uc_trampoline, le retour de la
 * fonction). */
__asm__ (
	".text\n"
	".macro __posix_uc_store\n"
	"\tmovq %rbx, 128(%rdi)\n\tmovq %rbp, 120(%rdi)\n"
	"\tmovq %r12, 72(%rdi)\n\tmovq %r13, 80(%rdi)\n\tmovq %r14, 88(%rdi)\n\tmovq %r15, 96(%rdi)\n"
	"\tmovq %rdi, 104(%rdi)\n\tmovq %rsi, 112(%rdi)\n\tmovq %rdx, 136(%rdi)\n\tmovq %rcx, 152(%rdi)\n"
	"\tmovq %r8, 40(%rdi)\n\tmovq %r9, 48(%rdi)\n"
	"\tmovq (%rsp), %rcx\n\tmovq %rcx, 168(%rdi)\n"
	"\tleaq 8(%rsp), %rcx\n\tmovq %rcx, 160(%rdi)\n"
	"\tleaq 320(%rdi), %rcx\n\tmovq %rcx, 224(%rdi)\n"
	"\tfnstcw (%rcx)\n\tstmxcsr 24(%rcx)\n"
	".endm\n"

	".globl getcontext\n.type getcontext, @function\n"
	"getcontext:\n"
	"\t__posix_uc_store\n"
	"\tjmp __posix_uc_savemask\n"		/* (rend 0 a l'appelant) */
	".size getcontext, .-getcontext\n"

	".globl setcontext\n.type setcontext, @function\n"
	"setcontext:\n"
	"\tpushq %rdi\n"
	"\tcall __posix_uc_setmask\n"
	"\tpopq %rdx\n"
	"\tjmp __posix_uc_load\n"
	".size setcontext, .-setcontext\n"

	".globl swapcontext\n.type swapcontext, @function\n"
	"swapcontext:\n"
	"\t__posix_uc_store\n"
	"\tpushq %rsi\n"
	"\tcall __posix_uc_swapmask\n"
	"\tpopq %rdx\n"
	"\tjmp __posix_uc_load\n"
	".size swapcontext, .-swapcontext\n"

	".type __posix_uc_load, @function\n"
	"__posix_uc_load:\n"
	"\tfldcw 320(%rdx)\n\tldmxcsr 344(%rdx)\n"
	"\tmovq 160(%rdx), %rsp\n"
	"\tmovq 168(%rdx), %rcx\n\tpushq %rcx\n"
	"\tmovq 128(%rdx), %rbx\n\tmovq 120(%rdx), %rbp\n"
	"\tmovq 72(%rdx), %r12\n\tmovq 80(%rdx), %r13\n\tmovq 88(%rdx), %r14\n\tmovq 96(%rdx), %r15\n"
	"\tmovq 104(%rdx), %rdi\n\tmovq 112(%rdx), %rsi\n\tmovq 152(%rdx), %rcx\n"
	"\tmovq 40(%rdx), %r8\n\tmovq 48(%rdx), %r9\n"
	"\tmovq 136(%rdx), %rdx\n"
	"\txorl %eax, %eax\n"
	"\tret\n"
	".size __posix_uc_load, .-__posix_uc_load\n"

	/* la fonction de makecontext est revenue : rbx = uc_link (0 : le thread finit le programme) */
	".type __posix_uc_trampoline, @function\n"
	"__posix_uc_trampoline:\n"
	"\tmovq %rbx, %rdi\n"
	"\ttestq %rdi, %rdi\n"
	"\tjz 1f\n"
	"\tcall setcontext\n"
	"1:\txorl %edi, %edi\n"
	"\tcall exit\n"
	"\thlt\n"
	".size __posix_uc_trampoline, .-__posix_uc_trampoline\n");

extern void __posix_uc_trampoline (void);

/* La pile : du haut de uc_stack, les arguments au-dela du sixieme, puis l'adresse de retour (le
 * trampoline) ; a l'entree de la fonction, rsp + 8 est aligne sur 16, comme apres un call. */
void makecontext (ucontext_t *u, void (*fn) (void), int argc, ...)
{
	static const int regs[6] = { REG_RDI, REG_RSI, REG_RDX, REG_RCX, REG_R8, REG_R9 };
	greg_t *g = u->uc_mcontext.gregs;
	int nstack = argc > 6 ? argc - 6 : 0;
	unsigned long sp = (unsigned long) u->uc_stack.ss_sp + u->uc_stack.ss_size;
	sp -= 8UL * nstack;
	sp &= ~15UL;
	sp -= 8;
	unsigned long *st = (unsigned long *) sp;
	st[0] = (unsigned long) __posix_uc_trampoline;
	va_list ap;
	va_start (ap, argc);
	for (int i = 0; i < argc; i++)
	{
		long v = va_arg (ap, long);	/* (des int : la fonction n'en lit que les 32 bits du bas) */
		if (i < 6)
			g[regs[i]] = v;
		else
			st[1 + i - 6] = (unsigned long) v;
	}
	va_end (ap);
	g[REG_RIP] = (greg_t) fn;
	g[REG_RSP] = (greg_t) sp;
	g[REG_RBX] = (greg_t) u->uc_link;
}
#endif
