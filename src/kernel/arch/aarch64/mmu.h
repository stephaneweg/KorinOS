/* Tables du noyau d'AArch64 (mmu.c) */
#ifndef KORIN_AARCH64_MMU_H
#define KORIN_AARCH64_MMU_H

#include <stdint.h>

enum { MMU_NONE, MMU_NORMAL, MMU_NC, MMU_DEVICE };

struct mmu_range {
	uint64_t base, end;
	int attr;
};

/* les plages (la dernière qui couvre une adresse l'emporte : RAM d'abord, puis le reste) */
void mmu_init(const struct mmu_range *r, int n);
uint64_t mmu_empty_ttbr0(void);
uint64_t virt_to_phys(const void *v);
extern uint64_t smp_boot_ttbr1;

#endif
