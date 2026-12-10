/* Espaces d'adresses AArch64 : tables à 4 niveaux (granule 4 Ko, 48 bits)
 * dans TTBR0 avec un ASID par process ; le noyau est dans TTBR1 (mmu.c).
 * Même logique que arch/x86_64/vm.c (référence des appels de core/mm.c), avec
 * le format des entrées d'ARMv8 et des invalidations diffusées (TLBI …IS) :
 * pas d'interruption entre cœurs pour les TLB. */
#include <korin/arch.h>
#include <korin/kheap.h>
#include <korin/lib.h>
#include <korin/mm.h>
#include <korin/pmm.h>
#include <korin/spinlock.h>
#include <korin/vm.h>

#include "cpu.h"

const uint64_t vm_user_top = 0x0001000000000000ULL; /* 48 bits */

struct vm_space {
	uint64_t l0; /* physique */
	uint64_t tables;
	uint16_t asid;
};

#define ASIDS 65536
static uint64_t asid_map[ASIDS / 64];
static unsigned asid_next = 1;
static spinlock_t asid_lock = SPINLOCK_INIT;

uint64_t mmu_empty_ttbr0(void); /* (mmu.c) table vide : threads du noyau */

static uint16_t asid_alloc(void)
{
	uint64_t f = spin_lock_irqsave(&asid_lock);
	for (unsigned n = 0; n < ASIDS; n++) {
		unsigned a = (asid_next + n) % ASIDS;
		if (a == 0)
			continue;
		if (!(asid_map[a / 64] & (1ULL << (a % 64)))) {
			asid_map[a / 64] |= 1ULL << (a % 64);
			asid_next = a + 1;
			spin_unlock_irqrestore(&asid_lock, f);
			return (uint16_t)a;
		}
	}
	spin_unlock_irqrestore(&asid_lock, f);
	return 0;
}

static void asid_free(uint16_t a)
{
	uint64_t f = spin_lock_irqsave(&asid_lock);
	asid_map[a / 64] &= ~(1ULL << (a % 64));
	spin_unlock_irqrestore(&asid_lock, f);
}

static uint64_t *table(uint64_t e)
{
	return arch_phys_to_virt(e & PTE_ADDR_MASK);
}

static uint64_t new_table(struct vm_space *vm)
{
	uint64_t p = pmm_alloc();
	if (p) {
		memset(arch_phys_to_virt(p), 0, PAGE_SIZE);
		if (vm)
			vm->tables++;
	}
	return p;
}

struct vm_space *vm_create(void)
{
	struct vm_space *vm = kzalloc(sizeof *vm);
	if (!vm)
		return 0;
	vm->asid = asid_alloc();
	vm->l0 = vm->asid ? new_table(vm) : 0;
	if (!vm->l0) {
		if (vm->asid)
			asid_free(vm->asid);
		kfree(vm);
		return 0;
	}
	return vm;
}

static uint64_t *next_level(struct vm_space *vm, uint64_t *t, int idx, int create)
{
	if (!(t[idx] & PTE_VALID)) {
		if (!create)
			return 0;
		uint64_t p = new_table(vm);
		if (!p)
			return 0;
		dsb_ish();
		t[idx] = p | PTE_TABLE;
	}
	return table(t[idx]);
}

static uint64_t *walk(struct vm_space *vm, uint64_t va, int create)
{
	uint64_t *t = table(vm->l0);
	t = next_level(vm, t, (va >> 39) & 511, create);
	if (t)
		t = next_level(vm, t, (va >> 30) & 511, create);
	if (t)
		t = next_level(vm, t, (va >> 21) & 511, create);
	return t ? &t[(va >> 12) & 511] : 0;
}

/* la traduction de va oubliée par tous les cœurs (diffusé) */
static void flush_page(struct vm_space *vm, uint64_t va)
{
	uint64_t arg = ((uint64_t)vm->asid << 48) | ((va >> 12) & 0xFFFFFFFFFFFULL);
	__asm__ volatile("dsb ishst; tlbi vale1is, %0; dsb ish; isb" ::"r"(arg) : "memory");
}

/* une page qui devient exécutable : ses données écrites par le noyau (chargement,
 * copie) atteignent le point d'unification, les caches d'instructions les voient */
static void sync_icache(uint64_t phys)
{
	uint8_t *p = arch_phys_to_virt(phys & PTE_ADDR_MASK);
	uint64_t l = 4ULL << ((SYSREG_READ(ctr_el0) >> 16) & 15);
	for (uint64_t o = 0; o < PAGE_SIZE; o += l)
		__asm__ volatile("dc cvau, %0" ::"r"(p + o) : "memory");
	__asm__ volatile("dsb ish; ic ialluis; dsb ish; isb" ::: "memory");
}

static uint64_t pte_bits(int flags)
{
	uint64_t e = PTE_PAGE | PTE_AF | PTE_NG | PTE_AP_EL0 | PTE_PXN;
	if (flags & VM_NOCACHE)
		e |= PTE_ATTR(MAIR_DEVICE);
	else if (flags & VM_WC)
		e |= PTE_ATTR(MAIR_NC) | PTE_SH_INNER;
	else
		e |= PTE_ATTR(MAIR_NORMAL) | PTE_SH_INNER;
	if (!(flags & VM_W))
		e |= PTE_AP_RO;
	if (!(flags & VM_X) || (flags & VM_NOCACHE))
		e |= PTE_UXN;
	if (flags & VM_SHARED)
		e |= PTE_SW_SHARED;
	if (flags & VM_COW)
		e |= PTE_SW_COW | PTE_AP_RO;
	return e;
}

static int pte_flags(uint64_t e)
{
	if (!(e & PTE_VALID))
		return 0;
	int f = VM_PRESENT;
	if (!(e & PTE_AP_RO))
		f |= VM_W;
	if (!(e & PTE_UXN))
		f |= VM_X;
	if (e & PTE_SW_SHARED)
		f |= VM_SHARED;
	if (((e >> 2) & 7) == MAIR_DEVICE)
		f |= VM_NOCACHE;
	if (e & PTE_SW_COW)
		f |= VM_COW;
	return f;
}

static int set_pte(struct vm_space *vm, uint64_t va, uint64_t phys, int flags, int replace)
{
	if (va >= vm_user_top)
		return -22;
	uint64_t *pte = walk(vm, va, 1);
	if (!pte)
		return -12;
	int was = (*pte & PTE_VALID) != 0;
	if (!replace && was && (*pte & PTE_ADDR_MASK) != (phys & PTE_ADDR_MASK)) {
		static int told;
		if (told < 16) {
			told++;
			kprintf("vm : page %lx deja presente : remplacement refuse\n", va);
		}
		return -17; /* E_EXIST (comme x86_64/vm.c) */
	}
	uint64_t e = (phys & PTE_ADDR_MASK) | pte_bits(flags);
	if (!(e & PTE_UXN))
		sync_icache(phys);
	if (was) { /* rupture avant création (ARMv8) */
		*pte = 0;
		flush_page(vm, va);
	}
	*pte = e;
	dsb_ish();
	isb();
	return 0;
}

int vm_map_page(struct vm_space *vm, uint64_t va, uint64_t phys, int flags)
{
	return set_pte(vm, va, phys, flags, 0);
}

int vm_map_page_replace(struct vm_space *vm, uint64_t va, uint64_t phys, int flags)
{
	return set_pte(vm, va, phys, flags, 1);
}

static uint64_t unmap_page(struct vm_space *vm, uint64_t va, int *flags, int flush)
{
	if (va >= vm_user_top)
		return 0;
	uint64_t *pte = walk(vm, va, 0);
	if (!pte || !(*pte & PTE_VALID)) {
		if (flags)
			*flags = 0;
		return 0;
	}
	uint64_t e = *pte;
	*pte = 0;
	if (flush)
		flush_page(vm, va);
	if (flags)
		*flags = pte_flags(e);
	return e & PTE_ADDR_MASK;
}

uint64_t vm_unmap_page(struct vm_space *vm, uint64_t va, int *flags)
{
	return unmap_page(vm, va, flags, 1);
}

/* sans tlbi par page : l'appelant fait vm_tlb_shootdown (tlbi aside1is) avant de rendre les pages ;
 * sous QEMU, chaque tlbi diffusé arrête tous les cœurs (une vue de 64 pages rendue par vfs : 64
 * arrêts au lieu d'un) */
uint64_t vm_unmap_page_deferred(struct vm_space *vm, uint64_t va, int *flags)
{
	return unmap_page(vm, va, flags, 0);
}

int vm_protect_page(struct vm_space *vm, uint64_t va, int flags)
{
	uint64_t *pte = walk(vm, va, 0);
	if (!pte || !(*pte & PTE_VALID))
		return 0;
	uint64_t old = *pte;
	uint64_t keep = old & (PTE_ADDR_MASK | PTE_SW_SHARED | PTE_SW_COW | (7ULL << 2) | PTE_SH_INNER);
	uint64_t e = keep | (pte_bits(flags) & ~(PTE_SW_SHARED | (7ULL << 2) | PTE_SH_INNER));
	if (e & PTE_SW_COW)
		e |= PTE_AP_RO; /* reste en copie : l'écriture copiera */
	if (((old >> 2) & 7) == MAIR_DEVICE)
		e |= PTE_UXN;
	if ((old & PTE_UXN) && !(e & PTE_UXN))
		sync_icache(old);
	*pte = e;
	flush_page(vm, va);
	return 1;
}

int vm_page_flags(struct vm_space *vm, uint64_t va)
{
	if (va >= vm_user_top)
		return 0;
	uint64_t *pte = walk(vm, va, 0);
	return pte ? pte_flags(*pte) : 0;
}

uint64_t vm_translate(struct vm_space *vm, uint64_t va)
{
	if (va >= vm_user_top)
		return 0;
	uint64_t *pte = walk(vm, va, 0);
	if (!pte || !(*pte & PTE_VALID))
		return 0;
	return (*pte & PTE_ADDR_MASK) | (va & 0xFFF);
}

static void free_level(uint64_t e, int level)
{
	uint64_t *t = table(e);
	for (int i = 0; i < 512; i++) {
		if (!(t[i] & PTE_VALID))
			continue;
		if (level > 1)
			free_level(t[i], level - 1);
		else if (!(t[i] & PTE_SW_SHARED))
			pmm_free(t[i] & PTE_ADDR_MASK);
	}
	pmm_free(e & PTE_ADDR_MASK);
}

static uint64_t ttbr0_of(struct vm_space *vm)
{
	return vm ? vm->l0 | ((uint64_t)vm->asid << 48) : mmu_empty_ttbr0();
}

void vm_destroy(struct vm_space *vm)
{
	if (!vm)
		return;
	if (SYSREG_READ(ttbr0_el1) == ttbr0_of(vm)) {
		SYSREG_WRITE(ttbr0_el1, mmu_empty_ttbr0());
		isb();
	}
	uint64_t *t = table(vm->l0);
	for (int i = 0; i < 512; i++)
		if (t[i] & PTE_VALID)
			free_level(t[i], 3);
	pmm_free(vm->l0);
	__asm__ volatile("dsb ishst; tlbi aside1is, %0; dsb ish; isb" ::"r"((uint64_t)vm->asid << 48) : "memory");
	asid_free(vm->asid);
	kfree(vm);
}

void vm_activate(struct vm_space *vm)
{
	uint64_t want = ttbr0_of(vm);
	if (SYSREG_READ(ttbr0_el1) != want) {
		SYSREG_WRITE(ttbr0_el1, want);
		isb();
	}
}

void vm_tlb_poll(void)
{
}

void vm_tlb_shootdown(struct vm_space *vm)
{
	__asm__ volatile("dsb ishst; tlbi aside1is, %0; dsb ish; isb" ::"r"((uint64_t)vm->asid << 48) : "memory");
}

int vm_fork(struct vm_space *parent, struct vm_space *child)
{
	for (uint64_t va = vm_next_candidate(parent, 0, vm_user_top); va < vm_user_top;
	     va = vm_next_candidate(parent, va + PAGE_SIZE, vm_user_top)) {
		if (va >= IMG_WIN_BASE && va < IMG_WIN_END) { /* fenêtre d'image : au chargeur seul */
			va = IMG_WIN_END - PAGE_SIZE;
			continue;
		}
		uint64_t *pte = walk(parent, va, 0);
		if (!pte || !(*pte & PTE_VALID))
			continue;
		uint64_t *cpte = walk(child, va, 1);
		if (!cpte)
			return -12;
		if (!(*pte & PTE_SW_SHARED)) {
			if (!pmm_ref(*pte & PTE_ADDR_MASK))
				return -12;
			/* (pas d'invalidation par page : mm_fork en diffuse une pour tout l'espace du père, sous son verrou,
			 * avant que le fils tourne ; une par page en faisait des milliers par fork de bash) */
			if (!(*pte & PTE_AP_RO) || (*pte & PTE_SW_COW))
				*pte |= PTE_AP_RO | PTE_SW_COW;
		}
		*cpte = *pte;
	}
	dsb_ish();
	return 0;
}

int vm_cow_break_keep(struct vm_space *vm, uint64_t va, uint64_t *old_out);

int vm_cow_break(struct vm_space *vm, uint64_t va)
{
	uint64_t old = 0;
	int r = vm_cow_break_keep(vm, va, &old);
	if (old)
		pmm_free(old);
	return r;
}

int vm_cow_break_keep(struct vm_space *vm, uint64_t va, uint64_t *old_out)
{
	*old_out = 0;
	uint64_t *pte = walk(vm, va, 0);
	if (!pte || !(*pte & PTE_VALID) || !(*pte & PTE_SW_COW))
		return -1;
	uint64_t old = *pte & PTE_ADDR_MASK;
	if (pmm_extra_refs(old) == 0) { /* dernier détenteur : inscriptible sur place */
		*pte = (*pte & ~(PTE_SW_COW | PTE_AP_RO));
		flush_page(vm, va);
		return 0;
	}
	uint64_t n = pmm_alloc_user();
	if (!n)
		return -1;
	memcpy(arch_phys_to_virt(n), arch_phys_to_virt(old), PAGE_SIZE);
	uint64_t e = (*pte & ~(PTE_ADDR_MASK | PTE_SW_COW | PTE_AP_RO)) | n;
	if (!(e & PTE_UXN))
		sync_icache(n);
	*pte = 0;
	flush_page(vm, va);
	*pte = e;
	dsb_ish();
	*old_out = old;
	return 1;
}

uint64_t vm_table_pages(struct vm_space *vm)
{
	return vm->tables;
}

uint64_t vm_next_candidate(struct vm_space *vm, uint64_t va, uint64_t end)
{
	while (va < end) {
		uint64_t *t = table(vm->l0);
		if (!(t[(va >> 39) & 511] & PTE_VALID)) {
			va = (va | ((1ULL << 39) - 1)) + 1;
			continue;
		}
		t = table(t[(va >> 39) & 511]);
		if (!(t[(va >> 30) & 511] & PTE_VALID)) {
			va = (va | ((1ULL << 30) - 1)) + 1;
			continue;
		}
		t = table(t[(va >> 30) & 511]);
		if (!(t[(va >> 21) & 511] & PTE_VALID)) {
			va = (va | ((1ULL << 21) - 1)) + 1;
			continue;
		}
		return va;
	}
	return end;
}
