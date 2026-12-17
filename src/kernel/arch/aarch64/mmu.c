/* Tables du noyau (TTBR1) : toute la mémoire physique utile à PHYS_MAP, par
 * blocs de 1 Go quand un Go a partout les mêmes attributs, de 2 Mo sinon. La
 * carte donne les plages : RAM (normale, en cache), mémoire du VideoCore
 * (normale non cachée : framebuffer), périphériques (Device-nGnRnE). */
#include <korin/arch.h>
#include <korin/lib.h>
#include <korin/pmm.h>

#include "cpu.h"
#include "mmu.h"

#define L2_POOL 24
#define MAX_GB 512

static uint64_t l0[512] __attribute__((aligned(4096)));
static uint64_t l1[512] __attribute__((aligned(4096)));
static uint64_t l2_pool[L2_POOL][512] __attribute__((aligned(4096)));
static uint64_t empty_l0[512] __attribute__((aligned(4096)));
static int l2_used;

uint64_t smp_boot_ttbr1; /* (entry.S : les autres cœurs, MMU coupée) */

void *arch_phys_to_virt(uint64_t phys)
{
	return (void *)(phys + PHYS_MAP);
}

uint64_t virt_to_phys(const void *v)
{
	return (uint64_t)v - PHYS_MAP;
}

uint64_t mmu_empty_ttbr0(void)
{
	return virt_to_phys(empty_l0);
}

static uint64_t block_bits(int attr)
{
	switch (attr) {
	case MMU_NORMAL:
		return PTE_BLOCK | PTE_ATTR(MAIR_NORMAL) | PTE_SH_INNER | PTE_AF | PTE_UXN;
	case MMU_NC:
		return PTE_BLOCK | PTE_ATTR(MAIR_NC) | PTE_SH_INNER | PTE_AF | PTE_UXN | PTE_PXN;
	case MMU_DEVICE:
		return PTE_BLOCK | PTE_ATTR(MAIR_DEVICE) | PTE_AF | PTE_UXN | PTE_PXN;
	}
	return 0;
}

static int attr_at(const struct mmu_range *r, int n, uint64_t a)
{
	int attr = MMU_NONE;
	for (int i = 0; i < n; i++)
		if (a >= r[i].base && a < r[i].end)
			attr = r[i].attr; /* la dernière plage qui couvre l'adresse l'emporte */
	return attr;
}

void mmu_init(const struct mmu_range *r, int n)
{
	uint64_t top = 0;
	for (int i = 0; i < n; i++)
		if (r[i].end > top)
			top = r[i].end;
	unsigned gbs = (unsigned)((top + (1ULL << 30) - 1) >> 30);
	if (gbs > MAX_GB)
		gbs = MAX_GB;
	memset(l1, 0, sizeof l1);
	l2_used = 0;
	for (unsigned g = 0; g < gbs; g++) {
		uint64_t base = (uint64_t)g << 30;
		int first = attr_at(r, n, base), same = 1;
		for (unsigned k = 1; k < 512 && same; k++)
			same = attr_at(r, n, base + ((uint64_t)k << 21)) == first;
		if (same) {
			l1[g] = first == MMU_NONE ? 0 : base | block_bits(first);
			continue;
		}
		if (l2_used >= L2_POOL)
			kpanic("mmu : trop de tables de 2 Mo");
		uint64_t *l2 = l2_pool[l2_used++];
		for (unsigned k = 0; k < 512; k++) {
			uint64_t a = base + ((uint64_t)k << 21);
			int at = attr_at(r, n, a);
			l2[k] = at == MMU_NONE ? 0 : a | block_bits(at);
		}
		l1[g] = virt_to_phys(l2) | PTE_TABLE;
	}
	l0[0] = virt_to_phys(l1) | PTE_TABLE;
	smp_boot_ttbr1 = virt_to_phys(l0);
	dcache_clean(&smp_boot_ttbr1, sizeof smp_boot_ttbr1);
	dsb_sy();
	SYSREG_WRITE(ttbr1_el1, virt_to_phys(l0));
	SYSREG_WRITE(ttbr0_el1, virt_to_phys(empty_l0));
	isb();
	__asm__ volatile("tlbi vmalle1is; dsb ish; isb" ::: "memory");
}
