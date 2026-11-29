/* Couche de compatibilité : ce que le cœur NVMM de NetBSD (nvmm_x86*.c, repris presque tels quels, licence
 * BSD-2) attend du noyau NetBSD, fourni par celui de Korin PC. Inclus par les en-têtes de remplacement de
 * include/sys, include/uvm, include/machine… Voir docs/etude/HYPERVISEUR.md.
 *
 * Différences de fond avec NetBSD :
 *  - kpreempt_disable coupe les interruptions du cœur (le noyau de Korin n'a pas de compteur de préemption) ;
 *    nvmm.c appelle vcpu_run interruptions coupées, et les retours au noyau se font à chaque sortie de l'invité
 *    (nvmm_return_needed : toute sortie sans raison rend la main à nvmm.c, qui rouvre les interruptions) ;
 *  - la mémoire de l'invité : tables NPT/EPT de nvmm.c, pages du process épinglées (pas d'uvm) ;
 *  - la FPU : le noyau de Korin ne s'en sert pas ; celle du thread est sauvée dans la zone de l'hôte du vCPU. */
#ifndef KORIN_NVMM_KORIN_H
#define KORIN_NVMM_KORIN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <korin/arch.h>
#include <korin/kheap.h>
#include <korin/lib.h>
#include <korin/pmm.h>
#include "../cpu.h"

#define _KERNEL 1

typedef uint64_t paddr_t;
typedef uint64_t vaddr_t;
typedef unsigned int u_int;
typedef unsigned long u_long;
typedef int pid_t;
typedef int64_t time_t;

/* ---- macros de <sys/cdefs.h> */
#define __KERNEL_RCSID(a, b)
#define __BIT(n) (((uint64_t)1) << (n))
#define __BITS(m, n) ((((uint64_t)-1) >> (63 - ((m) > (n) ? (m) : (n)))) & ~(__BIT((m) < (n) ? (m) : (n)) - 1))
#define __LOWEST_SET_BIT(mask) ((((mask) - 1) & (mask)) ^ (mask))
#define __SHIFTOUT(x, mask) (((x) & (mask)) / __LOWEST_SET_BIT(mask))
#define __SHIFTIN(x, mask) ((x) * __LOWEST_SET_BIT(mask))
#define __predict_true(x) __builtin_expect(!!(x), 1)
#define __predict_false(x) __builtin_expect(!!(x), 0)
#define __packed __attribute__((packed))
#define __aligned(n) __attribute__((aligned(n)))
#define __read_mostly
#define __cacheline_aligned __attribute__((aligned(64)))
#define __diagused __attribute__((unused))
#define __unused __attribute__((unused))
#define __arraycount(a) (sizeof(a) / sizeof((a)[0]))
#define __insn_barrier() __asm__ volatile("" ::: "memory")
#define CTASSERT(x) _Static_assert(x, #x)
#define __CTASSERT(x) CTASSERT(x)
#define PRIx64 "lx"
#define PRIu64 "lu"
#define PRIx32 "x"
#define KASSERT(x)                                                                    \
	do {                                                                          \
		if (__predict_false(!(x)))                                            \
			kpanic("nvmm : %s, %s:%d\n", #x, __FILE__, __LINE__);         \
	} while (0)
#define KASSERTMSG(x, ...) KASSERT(x)
#define printf kprintf
#define panic kpanic
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define roundup(x, y) ((((x) + ((y) - 1)) / (y)) * (y))
#define howmany(x, y) (((x) + ((y) - 1)) / (y))

/* ---- erreurs : positives comme sous NetBSD ; nvmm.c rend -e (mêmes valeurs que korin/errno.h) */
#define EPERM 1
#define ENOENT 2
#define ENOMEM 12
#define EFAULT 14
#define EBUSY 16
#define EEXIST 17
#define EINVAL 22
#define ENOSPC 28
#define ENOBUFS 105
#define ENOTSUP 95
#define EOPNOTSUPP 95

/* PROT_* de <sys/mman.h> (les mêmes valeurs que korin/mm.h) */
#ifndef PROT_READ
#define PROT_READ 1
#define PROT_WRITE 2
#define PROT_EXEC 4
#endif

/* ---- mémoire du noyau */
#define KM_SLEEP 0
#define KM_NOSLEEP 1
static inline void *kmem_alloc(size_t n, int f)
{
	(void)f;
	return kmalloc(n);
}
static inline void *kmem_zalloc(size_t n, int f)
{
	(void)f;
	return kzalloc(n);
}
static inline void kmem_free(void *p, size_t n)
{
	(void)n;
	kfree(p);
}
/* pages contiguës (VMCB, VMCS, cartes d'E/S et de MSR) : remplace uvm_pglistalloc + uvm_km_alloc */
int nvmm_korin_memalloc(paddr_t *pa, vaddr_t *va, size_t npages);
void nvmm_korin_memfree(paddr_t pa, vaddr_t va, size_t npages);
/* une page à zéro (zones de sauvegarde de l'hôte, VMXON) */
paddr_t nvmm_korin_page_zero(void);

/* ---- préemption : interruptions du cœur coupées, imbriquées */
void kpreempt_disable(void);
void kpreempt_enable(void);
bool kpreempt_disabled(void);

/* ---- verrous : tournants qui cèdent le cœur (aucun n'est pris dans une interruption) */
typedef struct {
	volatile uint32_t locked;
} kmutex_t;
#define MUTEX_DEFAULT 0
#define IPL_NONE 0
#define IPL_VM 1
#define IPL_HIGH 2
void mutex_init(kmutex_t *m, int type, int ipl);
void mutex_destroy(kmutex_t *m);
void mutex_enter(kmutex_t *m);
void mutex_exit(kmutex_t *m);
bool mutex_owned(kmutex_t *m);
#define mutex_spin_enter mutex_enter
#define mutex_spin_exit mutex_exit

/* ---- cœurs */
struct cpu_info {
	unsigned ci_index;
	uint32_t ci_max_ext_cpuid;
	/* (VMX : état de l'hôte) relus à chaque curcpu() par sgdt / sidt / str */
	uint16_t ci_tss_sel;
	uint64_t ci_tss;
	uint64_t ci_gdt;
	struct {
		uint64_t iv_idt;
	} ci_idtvec;
};
typedef unsigned CPU_INFO_ITERATOR;
struct cpu_info *nvmm_korin_cpuinfo(unsigned idx);
#define CPU_INFO_FOREACH(cii, ci) cii = 0, ci = nvmm_korin_cpuinfo(0); cii < arch_cpu_count(); cii++, ci = nvmm_korin_cpuinfo(cii)
#define MAXCPUS MAX_CPUS
extern uint32_t cpuid_level;
static inline unsigned uimin(unsigned a, unsigned b) { return a < b ? a : b; }
static inline unsigned uimax(unsigned a, unsigned b) { return a > b ? a : b; }

/* sélecteurs du noyau de Korin (gdt.c) */
#define GCODE_SEL 1
#define GDATA_SEL 2
#define SEL_KPL 0
#define GSEL(s, r) (((s) << 3) | (r))

/* ensembles de cœurs */
typedef struct {
	uint64_t bits[MAX_CPUS / 64];
} kcpuset_t;
extern kcpuset_t *kcpuset_running;
static inline void kcpuset_create(kcpuset_t **s, bool zero)
{
	(void)zero;
	*s = kzalloc(sizeof(kcpuset_t));
}
static inline void kcpuset_destroy(kcpuset_t *s) { kfree(s); }
static inline void kcpuset_copy(kcpuset_t *d, const kcpuset_t *s) { *d = *s; }
static inline void kcpuset_clear(kcpuset_t *s, unsigned c) { __atomic_and_fetch(&s->bits[c / 64], ~(1ULL << (c % 64)), __ATOMIC_SEQ_CST); }
static inline bool kcpuset_isset(const kcpuset_t *s, unsigned c) { return (s->bits[c / 64] >> (c % 64)) & 1; }

/* atomiques */
#define atomic_inc_64(p) __atomic_add_fetch((p), 1, __ATOMIC_SEQ_CST)
#define atomic_inc_uint(p) __atomic_add_fetch((p), 1, __ATOMIC_SEQ_CST)
#define atomic_dec_uint(p) __atomic_sub_fetch((p), 1, __ATOMIC_SEQ_CST)
#define atomic_load_relaxed(p) __atomic_load_n((p), __ATOMIC_RELAXED)
#define atomic_store_relaxed(p, v) __atomic_store_n((p), (v), __ATOMIC_RELAXED)

/* uvm et pmap : ce que les deux moteurs en gardent */
#define kernel_map 0
#define UVM_KMF_WIRED 1
#define UVM_KMF_ZERO 2
#define UVM_KMF_VAONLY 4
#define UVM_KMF_NOWAIT 8
#define UVM_PGA_ZERO 1
void *nvmm_korin_kalloc(size_t size); /* pages à zéro, alignées sur 4 Ko */
void nvmm_korin_kfree(void *p);
#define uvm_km_alloc(map, size, al, fl) ((vaddr_t)nvmm_korin_kalloc(size))
#define uvm_km_free(map, va, size, fl) nvmm_korin_kfree((void *)(va))
struct vm_page;
#define uvm_pagealloc(a, b, c, d) ((struct vm_page *)nvmm_korin_page_zero())
#define VM_PAGE_TO_PHYS(pg) ((paddr_t)(uintptr_t)(pg))
#define PHYS_TO_VM_PAGE(pa) (pa)
#define uvm_pagefree(pa) pmm_free(pa)
struct pmap;
#define pmap_kernel() ((struct pmap *)0)
/* tables de l'invité changées : les vCPU qui tournent ailleurs sortent (interruption entre cœurs) */
void nvmm_korin_kick_all(void);
/* GPA_MAP pose toutes les pages de l'invité d'un coup (AMD-V émulé, nvmm_x86_svm.c) */
extern bool nvmm_korin_prefault;
#define pmap_tlb_shootdown(pm, va, pte, why) nvmm_korin_kick_all()
#define pmap_ept_transform(pm) ((pm)->pm_ept = 1)
/* la version de NetBSD appelle nvmm_korin_xc_broadcast(fonction, (void *)true, 0) : retenue, et passée sur
 * chaque cœur à son premier passage (nvmm_korin_cpu_prepare) */
void nvmm_korin_xc_broadcast(void (*fn)(void *, void *), void *a1, void *a2);
#define xc_broadcast(fl, fn, a1, a2) (nvmm_korin_xc_broadcast((fn), (a1), (a2)), 0)
#define xc_wait(x) ((void)(x))
#define XC_HIGHPRI 0
struct cpu_info *nvmm_korin_curcpu(void);
#define curcpu() nvmm_korin_curcpu()
#define cpu_index(ci) ((ci)->ci_index)
#define cpu_number() ((int)arch_cpu_id())
extern unsigned int ncpu;

/* le cœur courant est prêt pour SVM/VMX (EFER.SVME + VM_HSAVE_PA, ou VMXON) : fait une fois par cœur, au
 * premier passage, interruptions coupées (remplace xc_broadcast de NetBSD) */
void nvmm_korin_cpu_prepare(void);

/* ce que NetBSD tire du processeur au démarrage (cpu_feature, cpu_vendor, x86_xsave_*) : rempli par
 * nvmm_korin_cpu_probe */
extern uint32_t cpu_feature[7];
extern int cpu_vendor;
extern uint64_t x86_xsave_features;
extern uint32_t x86_fpu_mxcsr_mask;
extern size_t x86_fpu_save_size;
void nvmm_korin_cpu_probe(void);

static inline void x86_cpuid2(uint32_t eax, uint32_t ecx, uint32_t *regs)
{
	uint32_t r[4];
	cpuid(eax, ecx, r);
	regs[0] = r[0], regs[1] = r[1], regs[2] = r[2], regs[3] = r[3];
}
#define x86_cpuid(a, r) x86_cpuid2((a), 0, (r))

static inline uint64_t rcr0(void)
{
	uint64_t v;
	__asm__ volatile("mov %%cr0, %0" : "=r"(v));
	return v;
}
static inline uint64_t rcr2(void) { return read_cr2(); }
static inline void lcr2(uint64_t v) { __asm__ volatile("mov %0, %%cr2" ::"r"(v)); }
static inline uint64_t rcr3(void) { return read_cr3(); }
static inline uint64_t rcr4(void)
{
	uint64_t v;
	__asm__ volatile("mov %%cr4, %0" : "=r"(v));
	return v;
}
static inline void lcr4(uint64_t v) { __asm__ volatile("mov %0, %%cr4" ::"r"(v) : "memory"); }
static inline uint64_t rdxcr(uint32_t n)
{
	uint32_t lo, hi;
	__asm__ volatile("xgetbv" : "=a"(lo), "=d"(hi) : "c"(n));
	return ((uint64_t)hi << 32) | lo;
}
static inline void wrxcr(uint32_t n, uint64_t v)
{
	__asm__ volatile("xsetbv" ::"c"(n), "a"((uint32_t)v), "d"((uint32_t)(v >> 32)));
}
#define DEF_DR(n)                                                                     \
	static inline uint64_t rdr##n(void)                                           \
	{                                                                             \
		uint64_t v;                                                           \
		__asm__ volatile("mov %%dr" #n ", %0" : "=r"(v));                     \
		return v;                                                             \
	}                                                                             \
	static inline void ldr##n(uint64_t v) { __asm__ volatile("mov %0, %%dr" #n ::"r"(v)); }
DEF_DR(0)
DEF_DR(1)
DEF_DR(2)
DEF_DR(3)
DEF_DR(6)
DEF_DR(7)
#undef DEF_DR

/* registres de débogage du thread : Korin ne s'en sert pas (pas de ptrace) ; on garde DR7 à 0 */
struct lwp;
#define curlwp ((struct lwp *)0)
static inline void x86_dbregs_save(struct lwp *l) { (void)l; }
static inline void x86_dbregs_restore(struct lwp *l)
{
	(void)l;
	ldr7(0);
}

/* FPU : celle du thread (vivante dans les registres pendant l'appel système) va dans une zone par cœur */
void fpu_kern_enter(void);
void fpu_kern_leave(void);
void nvmm_fpu_area_save(void *area, uint64_t xsave_features);
void nvmm_fpu_area_restore(const void *area, uint64_t xsave_features);
#define fpu_area_save(a, f, b) nvmm_fpu_area_save((a), (f))
#define fpu_area_restore(a, f, b) nvmm_fpu_area_restore((a), (f))

/* NMI arrivée pendant l'invité (VMX) : rejouée vers l'hôte */
static inline void x86_nmi(void) { __asm__ volatile("int $2"); }


static inline uint64_t cpu_counter(void) { return rdtsc(); }

static inline int ilog2(uint64_t v) { return v ? 63 - __builtin_clzll(v) : 0; }

/* descripteurs, PAT, RFLAGS, codes de faute (machine/segments.h, x86/pat.h, machine/psl.h, x86/pte.h) */
#define SDT_SYSLDT 2
#define SDT_SYS286BSY 3
#define SDT_SYS386TSS 9
#define SDT_SYS386BSY 11
#define SDT_MEMRWA 19
#define SDT_MEMERA 27
#define PAT_UC 0x0ULL
#define PAT_WC 0x1ULL
#define PAT_WT 0x4ULL
#define PAT_WP 0x5ULL
#define PAT_WB 0x6ULL
#define PAT_UCMINUS 0x7ULL
#define PATENTRY(n, type) ((uint64_t)(type) << ((n) * 8))
#define PSL_C 0x00000001
#define PSL_MBO 0x00000002
#define PSL_PF 0x00000004
#define PSL_AF 0x00000010
#define PSL_Z 0x00000040
#define PSL_N 0x00000080
#define PSL_T 0x00000100
#define PSL_I 0x00000200
#define PSL_D 0x00000400
#define PSL_V 0x00000800
#define PSL_IOPL 0x00003000
#define PSL_NT 0x00004000
#define PSL_RF 0x00010000
#define PSL_VM 0x00020000
#define PSL_AC 0x00040000
#define PSL_VIF 0x00080000
#define PSL_VIP 0x00100000
#define PSL_ID 0x00200000
#define PGEX_P 0x0001
#define PGEX_W 0x0002
#define PGEX_U 0x0004
#define PGEX_RSVD 0x0008
#define PGEX_I 0x0010
#define PGEX_X PGEX_I

/* la version 2 de l'ABI de NetBSD : vcpu->comm->stop */
#define nvmm_suspending false

/* noms de MSR : ceux de specialreg.h de NetBSD (mêmes valeurs que cpu.h) */
#undef MSR_APIC_BASE
#undef MSR_PAT
#undef MSR_EFER
#undef MSR_STAR
#undef MSR_LSTAR
#undef MSR_FMASK
#undef MSR_FS_BASE
#undef MSR_GS_BASE
#undef MSR_KERNEL_GS_BASE
#include <x86/specialreg.h>
#include <x86/cputypes.h>

#endif
