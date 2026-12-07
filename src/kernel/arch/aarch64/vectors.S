/* Vecteurs d'exception EL1, bascule des threads, copie rattrapée vers la
 * mémoire des process, FP/SIMD (GNU as). La trame est celle du noyau asm du
 * Pi (struct regs de cpu.h : x0..x30, sp_el0, elr, spsr ; 272 octets).
 *
 * Une exception venue d'EL0 pose sa trame en haut de la pile du noyau du
 * thread (SP_EL1 vaut alors kstack_top : on n'est en EL0 que pile du noyau
 * vide), comme le faisait THREAD_BLOCK - FRAME_SIZE du noyau asm. */

#define FRAME 272

.macro SAVE_FRAME
	sub	sp, sp, #FRAME
	stp	x0, x1, [sp, #16 * 0]
	stp	x2, x3, [sp, #16 * 1]
	stp	x4, x5, [sp, #16 * 2]
	stp	x6, x7, [sp, #16 * 3]
	stp	x8, x9, [sp, #16 * 4]
	stp	x10, x11, [sp, #16 * 5]
	stp	x12, x13, [sp, #16 * 6]
	stp	x14, x15, [sp, #16 * 7]
	stp	x16, x17, [sp, #16 * 8]
	stp	x18, x19, [sp, #16 * 9]
	stp	x20, x21, [sp, #16 * 10]
	stp	x22, x23, [sp, #16 * 11]
	stp	x24, x25, [sp, #16 * 12]
	stp	x26, x27, [sp, #16 * 13]
	stp	x28, x29, [sp, #16 * 14]
	mrs	x21, sp_el0
	stp	x30, x21, [sp, #240]
	mrs	x21, elr_el1
	mrs	x22, spsr_el1
	stp	x21, x22, [sp, #256]
.endm

.macro VEC target
	.balign 128
	b	\target
.endm

.macro BAD n
	.balign 128
	SAVE_FRAME
	mov	x0, sp
	mov	x1, #\n
	b	bad_exception
.endm

	.text
	.balign 2048
	.global vector_table
vector_table:
	BAD 0
	BAD 1
	BAD 2
	BAD 3
	VEC el1_sync
	VEC el1_irq
	BAD 6
	BAD 7
	VEC el0_sync
	VEC el0_irq
	BAD 10
	BAD 11
	BAD 12
	BAD 13
	BAD 14
	BAD 15

el1_sync:
	SAVE_FRAME
	mov	x0, sp
	bl	el1_sync_c
	b	exc_restore

el1_irq:
	SAVE_FRAME
	mov	x0, sp
	bl	irq_c
	b	exc_restore

el0_sync:
	SAVE_FRAME
	mov	x0, sp
	bl	el0_sync_c		/* (permet les interruptions pendant un appel) */
	msr	daifset, #2
	b	exc_restore

el0_irq:
	SAVE_FRAME
	mov	x0, sp
	bl	irq_c
	msr	daifset, #2
	b	exc_restore

bad_exception:
	bl	bad_exception_c		/* ne revient pas */
1:	wfe
	b	1b

/* sp = trame : la restaure et revient de l'exception */
	.global exc_restore
exc_restore:
	ldp	x21, x22, [sp, #256]
	msr	elr_el1, x21
	msr	spsr_el1, x22
	ldp	x30, x21, [sp, #240]
	msr	sp_el0, x21
	ldp	x28, x29, [sp, #16 * 14]
	ldp	x26, x27, [sp, #16 * 13]
	ldp	x24, x25, [sp, #16 * 12]
	ldp	x22, x23, [sp, #16 * 11]
	ldp	x20, x21, [sp, #16 * 10]
	ldp	x18, x19, [sp, #16 * 9]
	ldp	x16, x17, [sp, #16 * 8]
	ldp	x14, x15, [sp, #16 * 7]
	ldp	x12, x13, [sp, #16 * 6]
	ldp	x10, x11, [sp, #16 * 5]
	ldp	x8, x9, [sp, #16 * 4]
	ldp	x6, x7, [sp, #16 * 3]
	ldp	x4, x5, [sp, #16 * 2]
	ldp	x2, x3, [sp, #16 * 1]
	ldp	x0, x1, [sp, #16 * 0]
	add	sp, sp, #FRAME
	eret

/* enter_frame(struct regs *r) : r est en haut de la pile du noyau du thread ;
 * passe en EL0 par elle (arch_enter_user, ne revient pas) */
	.global enter_frame
enter_frame:
	msr	daifset, #2
	mov	sp, x0
	b	exc_restore

/* context_switch(uint64_t *save_sp, uint64_t new_sp) : registres préservés
 * par l'appelé (x19..x30) sur la pile, sp sauvé */
	.global context_switch
context_switch:
	stp	x19, x20, [sp, #-96]!
	stp	x21, x22, [sp, #16]
	stp	x23, x24, [sp, #32]
	stp	x25, x26, [sp, #48]
	stp	x27, x28, [sp, #64]
	stp	x29, x30, [sp, #80]
	mov	x9, sp
	str	x9, [x0]
	mov	sp, x1
	ldp	x21, x22, [sp, #16]
	ldp	x23, x24, [sp, #32]
	ldp	x25, x26, [sp, #48]
	ldp	x27, x28, [sp, #64]
	ldp	x29, x30, [sp, #80]
	ldp	x19, x20, [sp], #96
	ret

/* premier passage d'un thread neuf : x19 = fonction, x20 = argument */
	.global thread_trampoline
thread_trampoline:
	mov	x0, x19
	mov	x1, x20
	bl	sched_thread_start	/* ne revient pas */
1:	wfe
	b	1b

/* fils de fork : x19 = sa trame (en haut de sa pile du noyau) */
	.global fork_trampoline
fork_trampoline:
	mov	x0, x19
	bl	sched_fork_start	/* interruptions coupées jusqu'à eret */
	mov	sp, x19
	b	exc_restore

/* arch_copy_user(dst, src, len) -> 0, ou E_FAULT (-14) si une page manque
 * (traps.c : une faute entre user_copy_start et user_copy_end reprend à
 * user_copy_fault) */
	.global arch_copy_user, user_copy_start, user_copy_end, user_copy_fault
arch_copy_user:
user_copy_start:
1:	cmp	x2, #16
	b.lo	2f
	ldp	x3, x4, [x1], #16
	stp	x3, x4, [x0], #16
	sub	x2, x2, #16
	b	1b
2:	cbz	x2, 3f
	ldrb	w3, [x1], #1
	strb	w3, [x0], #1
	sub	x2, x2, #1
	b	2b
user_copy_end:
3:	mov	x0, #0
	ret
user_copy_fault:
	mov	x0, #-14
	ret

/* FP/SIMD d'un thread (struct arch_thread : fpcr +12, fpsr +16, v[] +32) */
	.global fp_save, fp_restore, fp_zero
fp_save:
	add	x1, x0, #32
	stp	q0, q1, [x1, #32 * 0]
	stp	q2, q3, [x1, #32 * 1]
	stp	q4, q5, [x1, #32 * 2]
	stp	q6, q7, [x1, #32 * 3]
	stp	q8, q9, [x1, #32 * 4]
	stp	q10, q11, [x1, #32 * 5]
	stp	q12, q13, [x1, #32 * 6]
	stp	q14, q15, [x1, #32 * 7]
	stp	q16, q17, [x1, #32 * 8]
	stp	q18, q19, [x1, #32 * 9]
	stp	q20, q21, [x1, #32 * 10]
	stp	q22, q23, [x1, #32 * 11]
	stp	q24, q25, [x1, #32 * 12]
	stp	q26, q27, [x1, #32 * 13]
	stp	q28, q29, [x1, #32 * 14]
	stp	q30, q31, [x1, #32 * 15]
	mrs	x2, fpcr
	str	w2, [x0, #12]
	mrs	x2, fpsr
	str	w2, [x0, #16]
	ret
fp_restore:
	add	x1, x0, #32
	ldp	q0, q1, [x1, #32 * 0]
	ldp	q2, q3, [x1, #32 * 1]
	ldp	q4, q5, [x1, #32 * 2]
	ldp	q6, q7, [x1, #32 * 3]
	ldp	q8, q9, [x1, #32 * 4]
	ldp	q10, q11, [x1, #32 * 5]
	ldp	q12, q13, [x1, #32 * 6]
	ldp	q14, q15, [x1, #32 * 7]
	ldp	q16, q17, [x1, #32 * 8]
	ldp	q18, q19, [x1, #32 * 9]
	ldp	q20, q21, [x1, #32 * 10]
	ldp	q22, q23, [x1, #32 * 11]
	ldp	q24, q25, [x1, #32 * 12]
	ldp	q26, q27, [x1, #32 * 13]
	ldp	q28, q29, [x1, #32 * 14]
	ldp	q30, q31, [x1, #32 * 15]
	ldr	w2, [x0, #12]
	msr	fpcr, x2
	ldr	w2, [x0, #16]
	msr	fpsr, x2
	ret
fp_zero:
	movi	v0.16b, #0
	movi	v1.16b, #0
	movi	v2.16b, #0
	movi	v3.16b, #0
	movi	v4.16b, #0
	movi	v5.16b, #0
	movi	v6.16b, #0
	movi	v7.16b, #0
	movi	v8.16b, #0
	movi	v9.16b, #0
	movi	v10.16b, #0
	movi	v11.16b, #0
	movi	v12.16b, #0
	movi	v13.16b, #0
	movi	v14.16b, #0
	movi	v15.16b, #0
	movi	v16.16b, #0
	movi	v17.16b, #0
	movi	v18.16b, #0
	movi	v19.16b, #0
	movi	v20.16b, #0
	movi	v21.16b, #0
	movi	v22.16b, #0
	movi	v23.16b, #0
	movi	v24.16b, #0
	movi	v25.16b, #0
	movi	v26.16b, #0
	movi	v27.16b, #0
	movi	v28.16b, #0
	movi	v29.16b, #0
	movi	v30.16b, #0
	movi	v31.16b, #0
	msr	fpcr, xzr
	msr	fpsr, xzr
	ret
