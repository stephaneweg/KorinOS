/* Entrée du noyau AArch64 (GNU as, docs/etude/NOYAU-PI-C.md).
 *
 * Le firmware charge l'image à 0x80000 (physique), MMU coupée, en EL2 (Pi 4 :
 * après l'armstub ; Pi 5 : BL31) ou en EL1. Le noyau est lié à PHYS_MAP +
 * 0x80000 : jusqu'à l'activation de la MMU, seul le code relatif au PC
 * (adr, adrp) est permis.
 *
 * Tables de démarrage (early_l0, early_l1) : blocs de 1 Go, les mêmes pour
 * TTBR0 (identité, le temps du saut) et TTBR1 (moitié haute) :
 *   0 .. 3 Go        Normal WB (RAM, noyau, framebuffer ensuite remappé)
 *   3 .. 4 Go        Device (périphériques du Pi 4, GIC)
 *   64 .. 128 Go     Device (périphériques du Pi 5, RP1)
 * paging_init (arch/aarch64/mmu.c) refait ensuite les tables définitives. */

#define PHYS_MAP 0xFFFF000000000000

#define BLK_NORMAL ((1 << 0) | (1 << 2) | (3 << 8) | (1 << 10) | (1 << 54))
#define BLK_DEVICE_LO ((1 << 0) | (0 << 2) | (1 << 10))
/* UXN | PXN pour les périphériques */
#define BLK_DEVICE_HI 0x0060000000000000

/* TCR_EL1 : T0SZ = T1SZ = 16 (48 bits), WBWA, inner shareable, TG0 4 Ko,
 * TG1 4 Ko, AS (ASID 16 bits) ; IPS ajouté selon ID_AA64MMFR0_EL1 */
#define TCR_BASE (16 | (1 << 8) | (1 << 10) | (3 << 12) | (16 << 16) | (1 << 24) | (1 << 26) | (3 << 28) | (2 << 30))
#define TCR_AS (1 << 36)
#define MAIR_VALUE 0x44FF00
/* SCTLR_EL1 : RES1 (comme le noyau asm), M, C, I, UCT (CTR_EL0), UCI (DC/IC en EL0) */
#define SCTLR_MMU (0x30D00800 | 1 | (1 << 2) | (1 << 12) | (1 << 15) | (1 << 26))

	.section .text.boot, "ax"
	.global _start
_start:
	mov	x28, x0			/* DTB donné par le firmware */
	mrs	x0, mpidr_el1
	and	x0, x0, #0xFF
	cbz	x0, 1f
0:	wfe				/* les autres cœurs : retenus par le firmware */
	b	0b
1:	bl	drop_to_el1
	adrp	x0, boot_stack_top
	add	x0, x0, :lo12:boot_stack_top
	mov	sp, x0

	/* BSS à zéro (adresses physiques : relatives au PC) */
	adrp	x0, __bss_start
	add	x0, x0, :lo12:__bss_start
	adrp	x1, __bss_end
	add	x1, x1, :lo12:__bss_end
2:	cmp	x0, x1
	b.hs	3f
	str	xzr, [x0], #8
	b	2b
3:
	/* tables de démarrage */
	adrp	x0, early_l0
	adrp	x1, early_l1
	orr	x2, x1, #3
	str	x2, [x0]		/* L0[0] -> L1 (0 .. 512 Go) */
	mov	x3, #0			/* numéro du Go */
	ldr	x4, =BLK_NORMAL
	ldr	x5, =(BLK_DEVICE_LO | BLK_DEVICE_HI)
4:	lsl	x6, x3, #30
	cmp	x3, #3
	b.lo	5f			/* 0..2 : normal */
	b.eq	6f			/* 3 : périphériques */
	cmp	x3, #64
	b.lo	7f
	cmp	x3, #128
	b.hs	7f
6:	orr	x6, x6, x5
	b	8f
5:	orr	x6, x6, x4
	b	8f
7:	mov	x6, #0
8:	str	x6, [x1, x3, lsl #3]
	add	x3, x3, #1
	cmp	x3, #512
	b.lo	4b

	adrp	x0, early_l0
	adrp	x1, early_l0
	bl	mmu_on
	ldr	x0, =high_entry
	br	x0

high_entry:
	ldr	x0, =boot_stack_top
	mov	sp, x0
	ldr	x0, =vector_table
	msr	vbar_el1, x0
	isb
	mov	x0, x28
	bl	arch_boot		/* (arch/<carte>) ne revient pas */
9:	wfe
	b	9b

/* x0 = TTBR0, x1 = TTBR1 (physiques) : MMU activée ; x0..x3 changés */
	.global mmu_on
mmu_on:
	ldr	x2, =MAIR_VALUE
	msr	mair_el1, x2
	mrs	x2, id_aa64mmfr0_el1
	and	x2, x2, #7		/* PARange -> IPS */
	cmp	x2, #5
	b.ls	1f
	mov	x2, #5
1:	ldr	x3, =(TCR_BASE)
	orr	x3, x3, x2, lsl #32
	orr	x3, x3, #TCR_AS
	msr	tcr_el1, x3
	msr	ttbr0_el1, x0
	msr	ttbr1_el1, x1
	isb
	tlbi	vmalle1
	dsb	ish
	ic	iallu
	dsb	ish
	isb
	ldr	x2, =SCTLR_MMU
	msr	sctlr_el1, x2
	isb
	ret

/* EL2 -> EL1 (EL1h, interruptions masquées) ; rien si déjà en EL1. x0, x1 changés */
drop_to_el1:
	mrs	x0, CurrentEL
	ubfx	x0, x0, #2, #2
	cmp	x0, #2
	b.ne	1f
	mrs	x0, cnthctl_el2
	orr	x0, x0, #3		/* EL1PCTEN | EL1PCEN */
	msr	cnthctl_el2, x0
	msr	cntvoff_el2, xzr
	mov	x0, #(1 << 31)		/* HCR_EL2.RW : EL1 en AArch64 */
	msr	hcr_el2, x0
	mov	x0, #0x33FF		/* CPTR_EL2 : rien de piégé en EL2 */
	msr	cptr_el2, x0
	msr	hstr_el2, xzr
	mrs	x0, midr_el1
	msr	vpidr_el2, x0
	mrs	x0, mpidr_el1
	msr	vmpidr_el2, x0
	ldr	x0, =0x30D00800		/* SCTLR_EL1 : MMU coupée */
	msr	sctlr_el1, x0
	mov	x0, #0x3C5		/* EL1h, DAIF masqués */
	msr	spsr_el2, x0
	msr	elr_el2, x30
	eret
1:	ret

/* Autres cœurs (spin table, PSCI) : MMU coupée ; smp_boot_ttbr1 et
 * smp_boot_stack[] nettoyés jusqu'au point de cohérence par le cœur 0 */
	.global secondary_entry
secondary_entry:
	bl	drop_to_el1
	mrs	x19, mpidr_el1
	and	x19, x19, #0xFF
	adrp	x0, early_l0
	adrp	x1, smp_boot_ttbr1
	ldr	x1, [x1, :lo12:smp_boot_ttbr1]
	bl	mmu_on
	ldr	x0, =secondary_high
	br	x0
secondary_high:
	ldr	x0, =smp_boot_stack
	ldr	x0, [x0, x19, lsl #3]
	mov	sp, x0
	ldr	x0, =vector_table
	msr	vbar_el1, x0
	isb
	mov	x0, x19
	bl	smp_secondary_main	/* ne revient pas */
1:	wfe
	b	1b

	.ltorg

	.section .bss
	.balign 4096
	.global early_l0
early_l0:
	.skip 4096
early_l1:
	.skip 4096
	.balign 16
	.global boot_stack
boot_stack:
	.skip 65536
	.global boot_stack_top
boot_stack_top:
