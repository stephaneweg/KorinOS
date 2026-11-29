/* Hyperviseur de Korin PC : la partie générique de NVMM, réécrite pour le noyau de Korin.
 *
 * Reprend l'interface et la logique de sys/dev/nvmm/nvmm.c de NetBSD (Maxime Villard, licence BSD-2, ci-dessous) :
 * mêmes opérations, mêmes structures (nvmm_ioctl.h), pour que la libnvmm et l'accélérateur « nvmm » de QEMU
 * marchent tels quels. Les moteurs nvmm_x86_svm.c (AMD-V) et nvmm_x86_vmx.c (VT-x) sont ceux de NetBSD, presque
 * sans retouche (nvmm_korin.h). Ce qui change, propre à Korin (docs/etude/HYPERVISEUR.md) :
 *
 *  - un seul appel système, SYS_HV (0x9A) : SYS_HV(op, arguments, taille) ; op = le numéro de l'ioctl de NetBSD
 *    (NVMM_IOC_*), plus HV_OP_VCPU_STOP et HV_OP_STATUS ;
 *  - éteint par défaut : seulement avec le mot « hv » dans « cmdline = » de \korin\boot.cfg (nvmm_korin_boot) ;
 *  - la page de communication d'un vCPU est dans le process (son adresse est donnée à VCPU_CREATE) : le noyau en
 *    garde une copie, recopiée depuis la page du process au début de chaque appel et vers elle à la fin (pas de
 *    page projetée chez le process : mm.c ne change pas) ; « stop » passe par HV_OP_VCPU_STOP ;
 *  - la mémoire de l'invité : GPA_MAP note [gpa, gpa + taille) -> hva ; à la première faute de l'invité sur une
 *    page, sa page chez le process est épinglée (mm_pin_page) et mise dans les tables NPT (SVM) ou EPT (VMX)
 *    tenues ici ; les pages retirées (GPA_UNMAP) restent épinglées jusqu'à la destruction de la machine (un vCPU
 *    peut encore les voir dans son TLB tant qu'il n'est pas sorti) ;
 *  - vcpu_run tourne interruptions coupées (kpreempt_disable) et rend la main ici à chaque sortie de l'invité :
 *    les interruptions de l'hôte passent, l'ordonnanceur peut changer de thread, et la boucle s'arrête si un
 *    signal attend le thread ;
 *  - les machines d'un process partent avec lui (nvmm_korin_proc_exit, appelé par proc_finished).
 *
 * Copyright (c) 2018-2020 Maxime Villard, m00nbsd.net
 * All rights reserved.
 *
 * This code is part of the NVMM hypervisor.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
 * OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
 * IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING,
 * BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
 * LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED
 * AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
 * OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

#include <sys/param.h>
#include <korin/errno.h>
#include <korin/mm.h>
#include <korin/vm.h>
#include <korin/proc.h>
#include <korin/sched.h>
#include <korin/nvmm.h>

#include <dev/nvmm/nvmm.h>
#include <dev/nvmm/nvmm_internal.h>
#include <dev/nvmm/nvmm_ioctl.h>

/* ---------------------------------------------------------------- état global */

static int hv_enabled;			/* option « hv » */
static int hv_state;			/* 0 : pas encore essayé, 1 : prêt, < 0 : erreur (pas de SVM/VMX…) */
static kmutex_t hv_lock;		/* init, table des machines */
static const struct nvmm_impl *nvmm_impl;
static struct nvmm_machine *machines[NVMM_MAX_MACHINES];

static int hv_debug; /* option « hvdebug » : les sorties rendues au process, au journal (300 au plus) */

void nvmm_korin_debug(int on)
{
	hv_debug = on ? 300 : 0;
}

void nvmm_korin_boot(int enabled)
{
	hv_enabled = enabled;
	if (enabled)
		kprintf("hv : hyperviseur permis (option hv)\n");
}

/* ---------------------------------------------------------------- compatibilité (nvmm_korin.h) */

uint32_t cpu_feature[7];
int cpu_vendor;
uint32_t cpuid_level;
uint64_t x86_xsave_features;
uint32_t x86_fpu_mxcsr_mask = 0xFFBF;
size_t x86_fpu_save_size;
unsigned int ncpu;
bool nvmm_korin_prefault;
static kcpuset_t running_set;
kcpuset_t *kcpuset_running = &running_set;

static struct cpu_info cpuinfo[MAX_CPUS];
static volatile uint8_t cpu_ready[MAX_CPUS];
static void (*cpu_enable_fn)(void *, void *);
static unsigned preempt_depth[MAX_CPUS];
static uint64_t preempt_flags[MAX_CPUS];
/* FPU du thread pendant que celle de l'invité est chargée : une zone par cœur (interruptions coupées) */
static uint8_t *host_fpu[MAX_CPUS];

struct cpu_info *nvmm_korin_cpuinfo(unsigned idx)
{
	return &cpuinfo[idx < MAX_CPUS ? idx : 0];
}

struct cpu_info *nvmm_korin_curcpu(void)
{
	unsigned id = arch_cpu_id();
	struct cpu_info *ci = &cpuinfo[id];
	struct __attribute__((packed)) {
		uint16_t limit;
		uint64_t base;
	} gdtr, idtr;
	uint16_t tr;
	__asm__ volatile("sgdt %0" : "=m"(gdtr));
	__asm__ volatile("sidt %0" : "=m"(idtr));
	__asm__ volatile("str %0" : "=r"(tr));
	ci->ci_index = id;
	ci->ci_gdt = gdtr.base;
	ci->ci_idtvec.iv_idt = idtr.base;
	ci->ci_tss_sel = tr;
	/* base du TSS : son descripteur de 16 octets dans la GDT */
	const uint8_t *d = (const uint8_t *)(gdtr.base + (tr & ~7));
	ci->ci_tss = (uint64_t)d[2] | (uint64_t)d[3] << 8 | (uint64_t)d[4] << 16 | (uint64_t)d[7] << 24 |
		     (uint64_t)(*(const uint32_t *)(d + 8)) << 32;
	return ci;
}

void nvmm_korin_cpu_probe(void)
{
	uint32_t r[4];
	cpuid(0, 0, r);
	cpuid_level = r[0];
	if (r[1] == 0x68747541 && r[3] == 0x69746e65 && r[2] == 0x444d4163) /* AuthenticAMD */
		cpu_vendor = CPUVENDOR_AMD;
	else if (r[1] == 0x756e6547 && r[3] == 0x49656e69 && r[2] == 0x6c65746e) /* GenuineIntel */
		cpu_vendor = CPUVENDOR_INTEL;
	else
		cpu_vendor = CPUVENDOR_UNKNOWN;
	cpuid(1, 0, r);
	cpu_feature[0] = r[3];
	cpu_feature[1] = r[2];
	cpuid(0x80000000, 0, r);
	uint32_t maxext = r[0];
	if (maxext >= 0x80000001) {
		cpuid(0x80000001, 0, r);
		cpu_feature[2] = r[3];
		cpu_feature[3] = r[2];
	}
	if (maxext >= 0x80000007) {
		cpuid(0x80000007, 0, r);
		cpu_feature[4] = r[3];
	}
	if (cpuid_level >= 7) {
		cpuid(7, 0, r);
		cpu_feature[5] = r[1];
		cpu_feature[6] = r[2];
	}
	ncpu = arch_cpu_count();
	for (unsigned i = 0; i < ncpu && i < MAX_CPUS; i++) {
		cpuinfo[i].ci_index = i;
		cpuinfo[i].ci_max_ext_cpuid = maxext;
		running_set.bits[i / 64] |= 1ULL << (i % 64);
	}
	/* ce que la FPU de l'hôte sauve (XCR0 de Korin : x87, SSE, AVX ; AVX-512 sur option) */
	uint64_t xcr0;
	uint32_t size;
	int opt;
	arch_fpu_info(&xcr0, &size, &opt);
	x86_xsave_features = xcr0;
	x86_fpu_save_size = size;
	/* MXCSR_MASK : FXSAVE de la FPU courante (octets 28 à 31), 0 veut dire 0xFFBF */
	static uint8_t fx[512] __attribute__((aligned(64)));
	__asm__ volatile("fxsave64 %0" : "=m"(fx));
	uint32_t m = *(uint32_t *)(fx + 28);
	x86_fpu_mxcsr_mask = m ? m : 0xFFBF;
}

void kpreempt_disable(void)
{
	uint64_t f = arch_irq_save();
	unsigned c = arch_cpu_id();
	if (preempt_depth[c]++ == 0)
		preempt_flags[c] = f;
}

void kpreempt_enable(void)
{
	unsigned c = arch_cpu_id();
	KASSERT(preempt_depth[c] > 0);
	if (--preempt_depth[c] == 0)
		arch_irq_restore(preempt_flags[c]);
}

bool kpreempt_disabled(void)
{
	return preempt_depth[arch_cpu_id()] > 0;
}

void mutex_init(kmutex_t *m, int type, int ipl)
{
	(void)type, (void)ipl;
	m->locked = 0;
}

void mutex_destroy(kmutex_t *m)
{
	(void)m;
}

void mutex_enter(kmutex_t *m)
{
	while (__atomic_exchange_n(&m->locked, 1, __ATOMIC_ACQUIRE))
		sched_yield();
}

void mutex_exit(kmutex_t *m)
{
	__atomic_store_n(&m->locked, 0, __ATOMIC_RELEASE);
}

bool mutex_owned(kmutex_t *m)
{
	return m->locked != 0;
}

/* les blocs de nvmm_korin_kalloc : taille retrouvée par une petite table (peu de blocs : un par vCPU) */
#define KALLOC_MAX 1024
static struct {
	void *va;
	uint64_t pages;
} kallocs[KALLOC_MAX];
static kmutex_t kalloc_lock;

/* pages à zéro, alignées sur 4 Ko (données des vCPU) */
void *nvmm_korin_kalloc(size_t size)
{
	uint64_t pages = (size + PAGE_SIZE - 1) / PAGE_SIZE;
	uint64_t pa = pmm_alloc_contig(pages);
	if (!pa)
		return 0;
	void *va = arch_phys_to_virt(pa);
	memset(va, 0, pages * PAGE_SIZE);
	mutex_enter(&kalloc_lock);
	for (int i = 0; i < KALLOC_MAX; i++)
		if (!kallocs[i].va) {
			kallocs[i].va = va;
			kallocs[i].pages = (size + PAGE_SIZE - 1) / PAGE_SIZE;
			mutex_exit(&kalloc_lock);
			return va;
		}
	mutex_exit(&kalloc_lock);
	kprintf("hv : table des blocs pleine\n");
	return va; /* jamais rendu */
}

void nvmm_korin_kfree(void *va)
{
	if (!va)
		return;
	mutex_enter(&kalloc_lock);
	for (int i = 0; i < KALLOC_MAX; i++)
		if (kallocs[i].va == va) {
			uint64_t pa = (uint64_t)va - (uint64_t)arch_phys_to_virt(0);
			for (uint64_t p = 0; p < kallocs[i].pages; p++)
				pmm_free(pa + p * PAGE_SIZE);
			kallocs[i].va = 0;
			break;
		}
	mutex_exit(&kalloc_lock);
}

int nvmm_korin_memalloc(paddr_t *pa, vaddr_t *va, size_t npages)
{
	uint64_t p = pmm_alloc_contig(npages);
	if (!p)
		return ENOMEM;
	void *v = arch_phys_to_virt(p);
	memset(v, 0, npages * PAGE_SIZE);
	*pa = p;
	*va = (vaddr_t)v;
	return 0;
}

void nvmm_korin_memfree(paddr_t pa, vaddr_t va, size_t npages)
{
	(void)va;
	for (size_t i = 0; i < npages; i++)
		pmm_free(pa + i * PAGE_SIZE);
}

paddr_t nvmm_korin_page_zero(void)
{
	uint64_t p = pmm_alloc();
	if (!p)
		kpanic("hv : plus de mémoire\n");
	memset(arch_phys_to_virt(p), 0, PAGE_SIZE);
	return p;
}

void nvmm_korin_xc_broadcast(void (*fn)(void *, void *), void *a1, void *a2)
{
	(void)a2;
	if (a1) { /* activer : à chaque cœur, au premier passage */
		cpu_enable_fn = fn;
		for (unsigned i = 0; i < MAX_CPUS; i++)
			cpu_ready[i] = 0;
	}
	/* désactiver (fini) : jamais sous Korin (le module n'est pas déchargé) */
}

void nvmm_korin_cpu_prepare(void)
{
	unsigned c = arch_cpu_id();
	KASSERT(kpreempt_disabled());
	if (!cpu_ready[c] && cpu_enable_fn) {
		cpu_enable_fn((void *)1, 0);
		cpu_ready[c] = 1;
	}
}

void nvmm_korin_kick_all(void)
{
	unsigned me = arch_cpu_id();
	uint64_t f = sched_lock_take();
	for (unsigned i = 0; i < arch_cpu_count(); i++)
		if (i != me)
			arch_cpu_kick(i);
	sched_lock_give(f);
}

void fpu_kern_enter(void)
{
	unsigned c = arch_cpu_id();
	KASSERT(kpreempt_disabled());
	KASSERT(host_fpu[c]); /* (hv_init) */
	fpu_save(host_fpu[c], 1);
}

void fpu_kern_leave(void)
{
	fpu_restore(host_fpu[arch_cpu_id()]);
}

void nvmm_fpu_area_save(void *area, uint64_t f)
{
	if (!f)
		__asm__ volatile("fxsave64 (%0)" ::"r"(area) : "memory");
	else
		__asm__ volatile("xsave64 (%0)" ::"r"(area), "a"((uint32_t)f), "d"((uint32_t)(f >> 32)) : "memory");
}

void nvmm_fpu_area_restore(const void *area, uint64_t f)
{
	if (!f)
		__asm__ volatile("fxrstor64 (%0)" ::"r"(area) : "memory");
	else
		__asm__ volatile("xrstor64 (%0)" ::"r"(area), "a"((uint32_t)f), "d"((uint32_t)(f >> 32)) : "memory");
}

/* ---------------------------------------------------------------- démarrage du moteur */

static int hv_init(void)
{
	mutex_enter(&hv_lock);
	if (hv_state == 0) {
		nvmm_korin_cpu_probe();
		if (nvmm_x86_svm.ident())
			nvmm_impl = &nvmm_x86_svm;
		else if (nvmm_x86_vmx.ident())
			nvmm_impl = &nvmm_x86_vmx;
		for (unsigned i = 0; nvmm_impl && i < ncpu; i++) {
			void *mem;
			host_fpu[i] = fpu_area_alloc(&mem); /* (fpu_kern_enter, interruptions coupées) */
			if (!host_fpu[i])
				nvmm_impl = 0;
		}
		if (nvmm_impl) {
			nvmm_impl->init();
			hv_state = 1;
			kprintf("hv : moteur %s, %u coeurs\n", nvmm_impl->name, ncpu);
		} else {
			hv_state = -1;
			kprintf("hv : ni SVM ni VMX utilisables\n");
		}
	}
	mutex_exit(&hv_lock);
	return hv_state > 0 ? 0 : E_NODEV;
}

/* ---------------------------------------------------------------- machines */

static struct nvmm_owner *owner_of(int pid)
{
	/* le propriétaire n'est comparé que par son pid : une adresse stable par pid suffit */
	return (struct nvmm_owner *)(uintptr_t)(0x1000 + (unsigned)pid);
}

static int machine_get(nvmm_machid_t id, struct nvmm_machine **ret, bool writer)
{
	if (id >= NVMM_MAX_MACHINES)
		return EINVAL;
	struct process *me = sched_current()->proc;
	for (;;) {
		mutex_enter(&hv_lock);
		struct nvmm_machine *m = machines[id];
		if (!m || !m->present) {
			mutex_exit(&hv_lock);
			return ENOENT;
		}
		if (m->owner != owner_of(me->pid) || m->proc != me) {
			mutex_exit(&hv_lock);
			return EPERM;
		}
		if (!writer || m->users == 0) {
			m->users += writer ? 1000000 : 1;
			mutex_exit(&hv_lock);
			*ret = m;
			return 0;
		}
		mutex_exit(&hv_lock);
		sched_yield(); /* un vCPU tourne encore : attendre qu'il sorte */
	}
}

static void machine_put(struct nvmm_machine *m, bool writer)
{
	mutex_enter(&hv_lock);
	m->users -= writer ? 1000000 : 1;
	mutex_exit(&hv_lock);
}

static int vcpu_get(struct nvmm_machine *mach, nvmm_cpuid_t cpuid, struct nvmm_cpu **ret)
{
	if (cpuid >= NVMM_MAX_VCPUS)
		return EINVAL;
	struct nvmm_cpu *vcpu = &mach->cpus[cpuid];
	mutex_enter(&vcpu->lock);
	if (!vcpu->present) {
		mutex_exit(&vcpu->lock);
		return ENOENT;
	}
	*ret = vcpu;
	return 0;
}

static void vcpu_put(struct nvmm_cpu *vcpu)
{
	mutex_exit(&vcpu->lock);
}

/* la page de communication : du process vers la copie du noyau (sans « stop », tenu par le noyau) */
static int comm_in(struct nvmm_cpu *vcpu)
{
	int stop = vcpu->comm->stop;
	if (copy_from_user(vcpu->comm, vcpu->comm_uva, sizeof(struct nvmm_comm_page)))
		return EFAULT;
	vcpu->comm->stop = stop;
	return 0;
}

static int comm_out(struct nvmm_cpu *vcpu)
{
	return copy_to_user(vcpu->comm_uva, vcpu->comm, sizeof(struct nvmm_comm_page)) ? EFAULT : 0;
}

/* ---------------------------------------------------------------- tables de l'invité (NPT / EPT) */

#define PTE_SW_PINNED (1ULL << 52)	/* la page est épinglée par nous (rendue à la destruction) */
#define PTE_ADDR 0x000FFFFFFFFFF000ULL
#define NPT_P 1ULL
#define NPT_W 2ULL
#define NPT_U 4ULL
#define NPT_NX (1ULL << 63)
#define EPT_R 1ULL
#define EPT_W 2ULL
#define EPT_X 4ULL
#define EPT_WB (6ULL << 3)

static int pte_present(struct nvmm_machine *m, uint64_t e)
{
	return m->vm->vm_map.pmap->pm_ept ? (e & (EPT_R | EPT_W | EPT_X)) != 0 : (e & NPT_P) != 0;
}

static uint64_t pte_table(struct nvmm_machine *m, uint64_t pa)
{
	return pa | (m->vm->vm_map.pmap->pm_ept ? (EPT_R | EPT_W | EPT_X) : (NPT_P | NPT_W | NPT_U));
}

static uint64_t pte_leaf(struct nvmm_machine *m, uint64_t pa, int prot)
{
	if (m->vm->vm_map.pmap->pm_ept)
		return pa | EPT_WB | ((prot & PROT_READ) ? EPT_R : 0) | ((prot & PROT_WRITE) ? EPT_W | EPT_R : 0) |
		       ((prot & PROT_EXEC) ? EPT_X | EPT_R : 0);
	return pa | NPT_P | NPT_U | ((prot & PROT_WRITE) ? NPT_W : 0) | ((prot & PROT_EXEC) ? 0 : NPT_NX);
}

/* l'entrée de dernier niveau de gpa ; alloc : les tables manquantes sont créées (0 si plus de mémoire) */
static uint64_t *npt_walk(struct nvmm_machine *m, gpaddr_t gpa, int alloc)
{
	uint64_t *t = arch_phys_to_virt(m->vm->vm_map.pmap->pm_pdirpa[0]);
	for (int level = 3; level > 0; level--) {
		unsigned i = (gpa >> (12 + 9 * level)) & 511;
		if (!pte_present(m, t[i])) {
			if (!alloc)
				return 0;
			uint64_t pa = pmm_alloc();
			if (!pa)
				return 0;
			memset(arch_phys_to_virt(pa), 0, PAGE_SIZE);
			m->npt_pages++;
			t[i] = pte_table(m, pa);
		}
		t = arch_phys_to_virt(t[i] & PTE_ADDR);
	}
	return &t[(gpa >> 12) & 511];
}

static void defer_page(struct nvmm_machine *m, paddr_t pa)
{
	if (m->ndeferred == m->cdeferred) {
		size_t n = m->cdeferred ? m->cdeferred * 2 : 256;
		paddr_t *d = kmalloc(n * sizeof(paddr_t));
		if (!d) {
			kprintf("hv : page perdue (plus de mémoire)\n");
			return;
		}
		if (m->deferred) {
			memcpy(d, m->deferred, m->ndeferred * sizeof(paddr_t));
			kfree(m->deferred);
		}
		m->deferred = d;
		m->cdeferred = n;
	}
	m->deferred[m->ndeferred++] = pa;
}

/* retire [gpa, gpa + size) des tables ; les pages épinglées attendent la destruction */
static void npt_unmap(struct nvmm_machine *m, gpaddr_t gpa, size_t size)
{
	int changed = 0;
	mutex_enter(&m->npt_lock);
	for (gpaddr_t a = gpa; a < gpa + size; a += PAGE_SIZE) {
		uint64_t *e = npt_walk(m, a, 0);
		if (!e || !pte_present(m, *e))
			continue;
		if (*e & PTE_SW_PINNED)
			defer_page(m, *e & PTE_ADDR);
		*e = 0;
		changed = 1;
	}
	mutex_exit(&m->npt_lock);
	if (changed && m->vm->vm_map.pmap->pm_tlb_flush)
		m->vm->vm_map.pmap->pm_tlb_flush(m->vm->vm_map.pmap);
}

static void npt_free_level(struct nvmm_machine *m, uint64_t pa, int level)
{
	uint64_t *t = arch_phys_to_virt(pa);
	for (int i = 0; i < 512; i++) {
		if (!pte_present(m, t[i]))
			continue;
		if (level > 0)
			npt_free_level(m, t[i] & PTE_ADDR, level - 1);
		else if (t[i] & PTE_SW_PINNED)
			pmm_free(t[i] & PTE_ADDR);
	}
	pmm_free(pa);
}

/* faute de l'invité sur gpa : la page du process mise dans les tables. 0, ou -1 : sortie MEMORY vers le
 * process (adresse sans mémoire : MMIO ; écriture dans une ROM) */
static int npt_fault(struct nvmm_machine *m, gpaddr_t gpa, int prot)
{
	gpa &= ~(PAGE_SIZE - 1);
	struct nvmm_gmapping *g = 0;
	for (int i = 0; i < NVMM_MAX_GMAPPINGS; i++)
		if (m->gmap[i].present && gpa >= m->gmap[i].gpa && gpa - m->gmap[i].gpa < m->gmap[i].size) {
			g = &m->gmap[i];
			break;
		}
	if (!g || (prot & ~g->prot))
		return -1;
	uint64_t hva = g->hva + (gpa - g->gpa);
	int gprot = g->prot;
	/* page privée et inscriptible chez le process (copie sur écriture cassée) : ce que QEMU y écrit ensuite
	 * (ROM rechargées) est vu par l'invité ; une région en lecture seule chez le process : telle quelle */
	struct process *p = sched_current()->proc;
	uint64_t pa = mm_pin_page(p, hva, 1);
	if (!pa)
		pa = mm_pin_page(p, hva, 0);
	if (!pa)
		return -1;
	mutex_enter(&m->npt_lock);
	uint64_t *e = npt_walk(m, gpa, 1);
	if (!e) {
		mutex_exit(&m->npt_lock);
		pmm_free(pa);
		return -1;
	}
	if (pte_present(m, *e)) /* un autre vCPU l'a mise entre-temps */
		pmm_free(pa);
	else {
		*e = pte_leaf(m, pa, gprot) | PTE_SW_PINNED;
		m->pinned++;
	}
	mutex_exit(&m->npt_lock);
	return 0;
}

/* ---------------------------------------------------------------- opérations */

static void machine_kill(struct nvmm_machine *mach)
{
	for (size_t j = 0; j < NVMM_MAX_VCPUS; j++) {
		struct nvmm_cpu *vcpu;
		if (vcpu_get(mach, j, &vcpu))
			continue;
		kpreempt_disable();
		nvmm_korin_cpu_prepare();
		nvmm_impl->vcpu_destroy(mach, vcpu);
		kpreempt_enable();
		vcpu->present = false;
		kfree(vcpu->comm);
		vcpu->comm = 0;
		vcpu_put(vcpu);
		atomic_dec_uint(&mach->ncpus);
	}
	nvmm_impl->machine_destroy(mach);
	npt_free_level(mach, mach->vm->vm_map.pmap->pm_pdirpa[0], 3);
	for (size_t i = 0; i < mach->ndeferred; i++)
		pmm_free(mach->deferred[i]);
	kfree(mach->deferred);
	kfree(mach->vm);
	mach->present = false;
}

static int op_capability(struct nvmm_ioc_capability *args)
{
	args->cap.version = NVMM_KERN_VERSION;
	args->cap.state_size = nvmm_impl->state_size;
	args->cap.max_machines = NVMM_MAX_MACHINES;
	args->cap.max_vcpus = NVMM_MAX_VCPUS;
	args->cap.max_ram = NVMM_MAX_RAM;
	nvmm_impl->capability(&args->cap);
	return 0;
}

static int op_machine_create(struct nvmm_ioc_machine_create *args)
{
	struct process *me = sched_current()->proc;
	struct nvmm_machine *mach = kzalloc(sizeof(*mach));
	struct vmspace *vm = kzalloc(sizeof(*vm));
	uint64_t root = pmm_alloc();
	if (!mach || !vm || !root) {
		kfree(mach), kfree(vm);
		if (root)
			pmm_free(root);
		return ENOMEM;
	}
	memset(arch_phys_to_virt(root), 0, PAGE_SIZE);
	vm->vm_map.pmap = &vm->pmap_store;
	vm->pmap_store.pm_pdirpa[0] = root;
	mach->vm = vm;
	mach->gpa_begin = 0;
	mach->gpa_end = NVMM_MAX_RAM;
	mach->owner = owner_of(me->pid);
	mach->proc = me;
	mach->time = (time_t)(arch_ticks_ms() / 1000);
	mutex_init(&mach->lock, MUTEX_DEFAULT, IPL_NONE);
	mutex_init(&mach->npt_lock, MUTEX_DEFAULT, IPL_NONE);
	for (size_t i = 0; i < NVMM_MAX_VCPUS; i++) {
		mach->cpus[i].cpuid = (nvmm_cpuid_t)i;
		mach->cpus[i].running_cpu = -1;
	}
	mutex_enter(&hv_lock);
	int id = -1;
	for (int i = 0; i < NVMM_MAX_MACHINES; i++)
		if (!machines[i]) {
			id = i;
			break;
		}
	if (id < 0) {
		mutex_exit(&hv_lock);
		pmm_free(root), kfree(vm), kfree(mach);
		return ENOBUFS;
	}
	mach->machid = (nvmm_machid_t)id;
	mach->present = true;
	machines[id] = mach;
	mutex_exit(&hv_lock);
	nvmm_impl->machine_create(mach);
	args->machid = mach->machid;
	return 0;
}

static void machine_release(struct nvmm_machine *mach)
{
	mutex_enter(&hv_lock);
	machines[mach->machid] = 0;
	mutex_exit(&hv_lock);
	kfree(mach);
}

static int op_machine_destroy(struct nvmm_ioc_machine_destroy *args)
{
	struct nvmm_machine *mach;
	int error = machine_get(args->machid, &mach, true);
	if (error)
		return error;
	machine_kill(mach);
	machine_put(mach, true);
	machine_release(mach);
	return 0;
}

static int op_machine_configure(struct nvmm_ioc_machine_configure *args)
{
	uint64_t op = NVMM_MACH_CONF_MD(args->op);
	if (op >= nvmm_impl->mach_conf_max || !nvmm_impl->mach_conf_sizes)
		return EINVAL;
	size_t sz = nvmm_impl->mach_conf_sizes[op];
	void *data = kmalloc(sz);
	if (!data)
		return ENOMEM;
	struct nvmm_machine *mach;
	int error = machine_get(args->machid, &mach, true);
	if (!error) {
		error = copy_from_user(data, (uint64_t)args->conf, sz) ? EFAULT : 0;
		if (!error)
			error = nvmm_impl->machine_configure(mach, op, data);
		machine_put(mach, true);
	}
	kfree(data);
	return error;
}

static int op_vcpu_create(struct nvmm_ioc_vcpu_create *args)
{
	struct nvmm_machine *mach;
	if ((args->comm_uva & (PAGE_SIZE - 1)) || user_check(args->comm_uva, PAGE_SIZE, 1))
		return EFAULT;
	int error = machine_get(args->machid, &mach, false);
	if (error)
		return error;
	if (args->cpuid >= NVMM_MAX_VCPUS) {
		machine_put(mach, false);
		return EINVAL;
	}
	struct nvmm_cpu *vcpu = &mach->cpus[args->cpuid];
	mutex_enter(&vcpu->lock);
	if (vcpu->present) {
		error = EBUSY;
		goto out;
	}
	vcpu->comm = kzalloc(PAGE_SIZE);
	if (!vcpu->comm) {
		error = ENOMEM;
		goto out;
	}
	vcpu->comm_uva = args->comm_uva;
	vcpu->hcpu_last = -1;
	vcpu->running_cpu = -1;
	kpreempt_disable();
	nvmm_korin_cpu_prepare();
	error = nvmm_impl->vcpu_create(mach, vcpu);
	kpreempt_enable();
	if (error) {
		kfree(vcpu->comm);
		vcpu->comm = 0;
		goto out;
	}
	vcpu->present = true;
	atomic_inc_uint(&mach->ncpus);
	error = comm_out(vcpu);
out:
	mutex_exit(&vcpu->lock);
	machine_put(mach, false);
	return error;
}

static int op_vcpu_destroy(struct nvmm_ioc_vcpu_destroy *args)
{
	struct nvmm_machine *mach;
	struct nvmm_cpu *vcpu;
	int error = machine_get(args->machid, &mach, false);
	if (error)
		return error;
	error = vcpu_get(mach, args->cpuid, &vcpu);
	if (!error) {
		kpreempt_disable();
		nvmm_korin_cpu_prepare();
		nvmm_impl->vcpu_destroy(mach, vcpu);
		kpreempt_enable();
		vcpu->present = false;
		kfree(vcpu->comm);
		vcpu->comm = 0;
		vcpu_put(vcpu);
		atomic_dec_uint(&mach->ncpus);
	}
	machine_put(mach, false);
	return error;
}

/* opérations sur un vCPU qui passent par sa page de communication */
enum { V_CONFIGURE, V_SETSTATE, V_GETSTATE, V_INJECT };

static int op_vcpu_simple(int what, nvmm_machid_t machid, nvmm_cpuid_t cpuid, uint64_t conf_op, uint64_t conf)
{
	struct nvmm_machine *mach;
	struct nvmm_cpu *vcpu;
	void *data = 0;
	size_t sz = 0;
	if (what == V_CONFIGURE) {
		uint64_t op = NVMM_VCPU_CONF_MD(conf_op);
		if (op >= nvmm_impl->vcpu_conf_max)
			return EINVAL;
		sz = nvmm_impl->vcpu_conf_sizes[op];
		data = kmalloc(sz ? sz : 1);
		if (!data)
			return ENOMEM;
		if (copy_from_user(data, conf, sz)) {
			kfree(data);
			return EFAULT;
		}
		conf_op = op;
	}
	int error = machine_get(machid, &mach, false);
	if (error) {
		kfree(data);
		return error;
	}
	error = vcpu_get(mach, cpuid, &vcpu);
	if (error)
		goto out;
	error = comm_in(vcpu);
	if (!error) {
		kpreempt_disable();
		nvmm_korin_cpu_prepare();
		switch (what) {
		case V_CONFIGURE:
			error = nvmm_impl->vcpu_configure(vcpu, conf_op, data);
			break;
		case V_SETSTATE:
			nvmm_impl->vcpu_setstate(vcpu);
			break;
		case V_GETSTATE:
			nvmm_impl->vcpu_getstate(vcpu);
			break;
		case V_INJECT:
			error = nvmm_impl->vcpu_inject(vcpu);
			break;
		}
		kpreempt_enable();
		int e2 = comm_out(vcpu);
		if (!error)
			error = e2;
	}
	vcpu_put(vcpu);
out:
	machine_put(mach, false);
	kfree(data);
	return error;
}

/* le thread doit revenir en mode utilisateur : signal à livrer, arrêt (SIGSTOP), fin demandée */
static int return_needed(void)
{
	struct thread *t = sched_current();
	struct process *p = t->proc;
	return t->kill_pending || p->stop_sig || ((t->sigpending | p->sigpending) & ~t->sigmask);
}

/* (hvdebug) une sortie rendue au process : raison, adresse, et l'état du vCPU (relu dans sa page) */
static void debug_exit(struct nvmm_cpu *vcpu, struct nvmm_vcpu_exit *exit)
{
	hv_debug--;
	struct nvmm_comm_page *c = vcpu->comm;
	uint64_t keep = c->state_wanted;
	kpreempt_disable();
	nvmm_korin_cpu_prepare();
	c->state_wanted = NVMM_X64_STATE_SEGS | NVMM_X64_STATE_GPRS | NVMM_X64_STATE_CRS;
	nvmm_impl->vcpu_getstate(vcpu);
	c->state_wanted = keep;
	kpreempt_enable();
	struct nvmm_x64_state *st = &c->state;
	kprintf("hv : vcpu %u sortie %lx rip %lx cs %x/%lx ss %lx rsp %lx cr0 %lx efer %lx", vcpu->cpuid,
		exit->reason, st->gprs[NVMM_X64_GPR_RIP], st->segs[NVMM_X64_SEG_CS].selector,
		st->segs[NVMM_X64_SEG_CS].base, st->segs[NVMM_X64_SEG_SS].base, st->gprs[NVMM_X64_GPR_RSP],
		st->crs[NVMM_X64_CR_CR0], st->msrs[NVMM_X64_MSR_EFER]);
	if (exit->reason == NVMM_VCPU_EXIT_MEMORY) {
		kprintf(" gpa %lx prot %d inst %u :", exit->u.mem.gpa, exit->u.mem.prot, exit->u.mem.inst_len);
		for (unsigned i = 0; i < exit->u.mem.inst_len && i < 15; i++)
			kprintf(" %x", exit->u.mem.inst_bytes[i]);
	} else if (exit->reason == NVMM_VCPU_EXIT_IO)
		kprintf(" port %x %s taille %u npc %lx", exit->u.io.port, exit->u.io.in ? "in" : "out",
			exit->u.io.operand_size, exit->u.io.npc);
	else if (exit->reason == NVMM_VCPU_EXIT_INVALID)
		kprintf(" code %lx", exit->u.inv.hwcode);
	kprintf("\n");
}

static int do_vcpu_run(struct nvmm_machine *mach, struct nvmm_cpu *vcpu, struct nvmm_vcpu_exit *exit)
{
	for (;;) {
		if (vcpu->comm->stop) {
			exit->reason = NVMM_VCPU_EXIT_STOPPED;
			return 0;
		}
		if (return_needed()) {
			exit->reason = NVMM_VCPU_EXIT_NONE;
			return 0;
		}
		kpreempt_disable();
		nvmm_korin_cpu_prepare();
		vcpu->running_cpu = (int)arch_cpu_id();
		int ret = nvmm_impl->vcpu_run(mach, vcpu, exit);
		vcpu->running_cpu = -1;
		kpreempt_enable(); /* les interruptions de l'hôte arrivées pendant l'invité passent ici */
		if (ret)
			return ret;
		if (exit->reason == NVMM_VCPU_EXIT_NONE)
			continue;
		if (exit->reason == NVMM_VCPU_EXIT_MEMORY && exit->u.mem.gpa < mach->gpa_end &&
		    npt_fault(mach, exit->u.mem.gpa, exit->u.mem.prot) == 0)
			continue;
		/* (hvdebug) les 30 premières sorties d'E/S, puis seulement les autres (MEMORY, INVALID…), sans les
		 * accès aux registres des périphériques au-dessus de 0xB0000000 (ECAM du q35, APIC, HPET…) */
		if (hv_debug > 0 && (exit->reason != NVMM_VCPU_EXIT_IO || hv_debug > 270) &&
		    (exit->reason != NVMM_VCPU_EXIT_MEMORY || exit->u.mem.gpa < 0xB0000000ULL))
			debug_exit(vcpu, exit);
		return 0;
	}
}

static int op_vcpu_run(struct nvmm_ioc_vcpu_run *args)
{
	struct nvmm_machine *mach;
	struct nvmm_cpu *vcpu;
	int error = machine_get(args->machid, &mach, false);
	if (error)
		return error;
	error = vcpu_get(mach, args->cpuid, &vcpu);
	if (error)
		goto out;
	error = comm_in(vcpu);
	if (!error) {
		error = do_vcpu_run(mach, vcpu, &args->exit);
		vcpu->comm->stop = 0;
		int e2 = comm_out(vcpu);
		if (!error)
			error = e2;
	}
	vcpu_put(vcpu);
out:
	machine_put(mach, false);
	return error;
}

static int op_vcpu_stop(struct hv_vcpu_stop *args)
{
	struct nvmm_machine *mach;
	int error = machine_get(args->machid, &mach, false);
	if (error)
		return error;
	if (args->cpuid >= NVMM_MAX_VCPUS || !mach->cpus[args->cpuid].present || !mach->cpus[args->cpuid].comm)
		error = ENOENT;
	else {
		/* sans le verrou du vCPU : c'est justement lui qui tourne */
		struct nvmm_cpu *vcpu = &mach->cpus[args->cpuid];
		__atomic_store_n(&vcpu->comm->stop, 1, __ATOMIC_SEQ_CST);
		int c = vcpu->running_cpu;
		if (c >= 0 && (unsigned)c != arch_cpu_id()) {
			uint64_t f = sched_lock_take();
			arch_cpu_kick((unsigned)c);
			sched_lock_give(f);
		}
	}
	machine_put(mach, false);
	return error;
}

static int hmapping_validate(struct nvmm_machine *mach, uintptr_t hva, size_t size)
{
	if ((hva % PAGE_SIZE) != 0 || (size % PAGE_SIZE) != 0 || hva == 0)
		return EINVAL;
	uintptr_t hva_end = hva + size;
	if (hva_end <= hva || hva_end > vm_user_top)
		return EINVAL;
	for (size_t i = 0; i < NVMM_MAX_HMAPPINGS; i++) {
		struct nvmm_hmapping *h = &mach->hmap[i];
		if (!h->present)
			continue;
		uintptr_t hmap_end = h->hva + h->size;
		if (hva >= h->hva && hva_end <= hmap_end)
			break;
		if (hva >= h->hva && hva < hmap_end)
			return EEXIST;
		if (hva_end > h->hva && hva_end <= hmap_end)
			return EEXIST;
		if (hva <= h->hva && hva_end >= hmap_end)
			return EEXIST;
	}
	return 0;
}

static int op_hva_map(struct nvmm_ioc_hva_map *args)
{
	struct nvmm_machine *mach;
	int error = machine_get(args->machid, &mach, true);
	if (error)
		return error;
	error = hmapping_validate(mach, args->hva, args->size);
	if (!error) {
		error = ENOBUFS;
		for (size_t i = 0; i < NVMM_MAX_HMAPPINGS; i++)
			if (!mach->hmap[i].present) {
				mach->hmap[i].present = true;
				mach->hmap[i].hva = args->hva;
				mach->hmap[i].size = args->size;
				error = 0;
				break;
			}
	}
	machine_put(mach, true);
	return error;
}

static int op_hva_unmap(struct nvmm_ioc_hva_unmap *args)
{
	struct nvmm_machine *mach;
	int error = machine_get(args->machid, &mach, true);
	if (error)
		return error;
	error = ENOENT;
	for (size_t i = 0; i < NVMM_MAX_HMAPPINGS; i++) {
		struct nvmm_hmapping *h = &mach->hmap[i];
		if (h->present && h->hva == args->hva && h->size == args->size) {
			/* les GPA qui y pointent sortent des tables */
			for (size_t j = 0; j < NVMM_MAX_GMAPPINGS; j++) {
				struct nvmm_gmapping *g = &mach->gmap[j];
				if (g->present && g->hva >= h->hva && g->hva < h->hva + h->size) {
					npt_unmap(mach, g->gpa, g->size);
					g->present = false;
				}
			}
			h->present = false;
			error = 0;
			break;
		}
	}
	machine_put(mach, true);
	return error;
}

/* GPA_UNMAP, et GPA_MAP sur une plage déjà donnée : les morceaux de [gpa, gpa + size) sortent de gmap */
static void gmap_cut(struct nvmm_machine *mach, gpaddr_t gpa, size_t size)
{
	gpaddr_t end = gpa + size;
	for (size_t j = 0; j < NVMM_MAX_GMAPPINGS; j++) {
		struct nvmm_gmapping *g = &mach->gmap[j];
		if (!g->present || g->gpa >= end || g->gpa + g->size <= gpa)
			continue;
		gpaddr_t gend = g->gpa + g->size;
		if (g->gpa < gpa && gend > end) { /* coupée en deux : la fin va dans une autre place */
			for (size_t k = 0; k < NVMM_MAX_GMAPPINGS; k++)
				if (!mach->gmap[k].present) {
					mach->gmap[k] = *g;
					mach->gmap[k].gpa = end;
					mach->gmap[k].hva = g->hva + (end - g->gpa);
					mach->gmap[k].size = gend - end;
					break;
				}
			g->size = gpa - g->gpa;
		} else if (g->gpa < gpa)
			g->size = gpa - g->gpa;
		else if (gend > end) {
			g->hva += end - g->gpa;
			g->size = gend - end;
			g->gpa = end;
		} else
			g->present = false;
	}
	npt_unmap(mach, gpa, size);
}

static int op_gpa_map(struct nvmm_ioc_gpa_map *args)
{
	if ((args->prot & ~(PROT_READ | PROT_WRITE | PROT_EXEC)) != 0)
		return EINVAL;
	gpaddr_t gpa = args->gpa, gpa_end = gpa + args->size;
	if (gpa_end <= gpa || (gpa % PAGE_SIZE) || (args->size % PAGE_SIZE) || (args->hva % PAGE_SIZE) || !args->hva)
		return EINVAL;
	struct nvmm_machine *mach;
	int error = machine_get(args->machid, &mach, false);
	if (error)
		return error;
	if (gpa < mach->gpa_begin || gpa_end > mach->gpa_end) {
		error = EINVAL;
		goto out;
	}
	/* la plage hva doit être dans une HVA_MAP */
	error = EINVAL;
	for (size_t i = 0; i < NVMM_MAX_HMAPPINGS; i++) {
		struct nvmm_hmapping *h = &mach->hmap[i];
		if (h->present && args->hva >= h->hva && args->hva + args->size <= h->hva + h->size) {
			error = 0;
			break;
		}
	}
	if (error)
		goto out;
	if (hv_debug > 0 && gpa < 0x100000)
		kprintf("hv : gpa_map %lx +%lx hva %lx prot %d\n", gpa, args->size, args->hva, args->prot);
	mutex_enter(&mach->lock);
	gmap_cut(mach, gpa, args->size);
	error = ENOBUFS;
	for (size_t j = 0; j < NVMM_MAX_GMAPPINGS; j++)
		if (!mach->gmap[j].present) {
			mach->gmap[j].present = true;
			mach->gmap[j].gpa = gpa;
			mach->gmap[j].size = args->size;
			mach->gmap[j].hva = args->hva;
			mach->gmap[j].prot = args->prot;
			error = 0;
			break;
		}
	mutex_exit(&mach->lock);
	/* (AMD-V émulé : nvmm_korin_prefault) toutes les pages tout de suite, au lieu de la première faute */
	if (!error && nvmm_korin_prefault)
		for (gpaddr_t a = gpa; a < gpa_end; a += PAGE_SIZE)
			npt_fault(mach, a, args->prot & (PROT_READ | PROT_WRITE | PROT_EXEC));
out:
	machine_put(mach, false);
	return error;
}

static int op_gpa_unmap(struct nvmm_ioc_gpa_unmap *args)
{
	gpaddr_t gpa = args->gpa, gpa_end = gpa + args->size;
	if (gpa_end <= gpa || (gpa % PAGE_SIZE) || (args->size % PAGE_SIZE))
		return EINVAL;
	struct nvmm_machine *mach;
	int error = machine_get(args->machid, &mach, false);
	if (error)
		return error;
	if (gpa < mach->gpa_begin || gpa_end > mach->gpa_end)
		error = EINVAL;
	else {
		if (hv_debug > 0 && gpa < 0x100000)
			kprintf("hv : gpa_unmap %lx +%lx\n", gpa, args->size);
		mutex_enter(&mach->lock);
		gmap_cut(mach, gpa, args->size);
		mutex_exit(&mach->lock);
	}
	machine_put(mach, false);
	return error;
}

static int op_ctl(struct nvmm_ioc_ctl *args)
{
	if (args->op != NVMM_CTL_MACH_INFO || args->size != sizeof(struct nvmm_ctl_mach_info))
		return EINVAL;
	struct nvmm_ctl_mach_info info;
	if (copy_from_user(&info, (uint64_t)args->data, sizeof info))
		return EFAULT;
	struct nvmm_machine *mach;
	int error = machine_get(info.machid, &mach, false);
	if (error)
		return error;
	info.nvcpus = mach->ncpus;
	info.nram = mach->pinned * PAGE_SIZE;
	info.pid = mach->proc->pid;
	info.time = mach->time;
	machine_put(mach, false);
	return copy_to_user((uint64_t)args->data, &info, sizeof info) ? EFAULT : 0;
}

/* ---------------------------------------------------------------- appel système */

static int status(void)
{
	if (!hv_enabled)
		return HV_STATUS_OFF;
	if (hv_init())
		return HV_STATUS_UNSUPPORTED;
	return nvmm_impl == &nvmm_x86_svm ? HV_STATUS_SVM : HV_STATUS_VMX;
}

int64_t sys_hv(uint64_t op, uint64_t uargs, uint64_t size)
{
	if (op == HV_OP_STATUS)
		return status();
	if (!hv_enabled)
		return E_NODEV;
	if (hv_init())
		return E_NODEV;
	union {
		struct nvmm_ioc_capability cap;
		struct nvmm_ioc_machine_create mc;
		struct nvmm_ioc_machine_destroy md;
		struct nvmm_ioc_machine_configure mcf;
		struct nvmm_ioc_vcpu_create vc;
		struct nvmm_ioc_vcpu_destroy vd;
		struct nvmm_ioc_vcpu_configure vcf;
		struct nvmm_ioc_vcpu_setstate vs;
		struct nvmm_ioc_vcpu_getstate vg;
		struct nvmm_ioc_vcpu_inject vi;
		struct nvmm_ioc_vcpu_run vr;
		struct nvmm_ioc_hva_map hm;
		struct nvmm_ioc_hva_unmap hu;
		struct nvmm_ioc_gpa_map gm;
		struct nvmm_ioc_gpa_unmap gu;
		struct nvmm_ioc_ctl ctl;
		struct hv_vcpu_stop stop;
	} a;
	static const uint16_t sizes[] = {
		[HV_OP_CAPABILITY] = sizeof(struct nvmm_ioc_capability),
		[HV_OP_MACHINE_CREATE] = sizeof(struct nvmm_ioc_machine_create),
		[HV_OP_MACHINE_DESTROY] = sizeof(struct nvmm_ioc_machine_destroy),
		[HV_OP_MACHINE_CONFIGURE] = sizeof(struct nvmm_ioc_machine_configure),
		[HV_OP_VCPU_CREATE] = sizeof(struct nvmm_ioc_vcpu_create),
		[HV_OP_VCPU_DESTROY] = sizeof(struct nvmm_ioc_vcpu_destroy),
		[HV_OP_VCPU_CONFIGURE] = sizeof(struct nvmm_ioc_vcpu_configure),
		[HV_OP_VCPU_SETSTATE] = sizeof(struct nvmm_ioc_vcpu_setstate),
		[HV_OP_VCPU_GETSTATE] = sizeof(struct nvmm_ioc_vcpu_getstate),
		[HV_OP_VCPU_INJECT] = sizeof(struct nvmm_ioc_vcpu_inject),
		[HV_OP_VCPU_RUN] = sizeof(struct nvmm_ioc_vcpu_run),
		[HV_OP_GPA_MAP] = sizeof(struct nvmm_ioc_gpa_map),
		[HV_OP_GPA_UNMAP] = sizeof(struct nvmm_ioc_gpa_unmap),
		[HV_OP_HVA_MAP] = sizeof(struct nvmm_ioc_hva_map),
		[HV_OP_HVA_UNMAP] = sizeof(struct nvmm_ioc_hva_unmap),
		[HV_OP_CTL] = sizeof(struct nvmm_ioc_ctl),
		[HV_OP_VCPU_STOP] = sizeof(struct hv_vcpu_stop),
	};
	if (op >= sizeof sizes / sizeof sizes[0] || !sizes[op])
		return E_INVAL;
	if (size != sizes[op])
		return E_INVAL;
	if (copy_from_user(&a, uargs, size))
		return E_FAULT;
	int error;
	switch (op) {
	case HV_OP_CAPABILITY: error = op_capability(&a.cap); break;
	case HV_OP_MACHINE_CREATE: error = op_machine_create(&a.mc); break;
	case HV_OP_MACHINE_DESTROY: error = op_machine_destroy(&a.md); break;
	case HV_OP_MACHINE_CONFIGURE: error = op_machine_configure(&a.mcf); break;
	case HV_OP_VCPU_CREATE: error = op_vcpu_create(&a.vc); break;
	case HV_OP_VCPU_DESTROY: error = op_vcpu_destroy(&a.vd); break;
	case HV_OP_VCPU_CONFIGURE:
		error = op_vcpu_simple(V_CONFIGURE, a.vcf.machid, a.vcf.cpuid, a.vcf.op, (uint64_t)a.vcf.conf);
		break;
	case HV_OP_VCPU_SETSTATE: error = op_vcpu_simple(V_SETSTATE, a.vs.machid, a.vs.cpuid, 0, 0); break;
	case HV_OP_VCPU_GETSTATE: error = op_vcpu_simple(V_GETSTATE, a.vg.machid, a.vg.cpuid, 0, 0); break;
	case HV_OP_VCPU_INJECT: error = op_vcpu_simple(V_INJECT, a.vi.machid, a.vi.cpuid, 0, 0); break;
	case HV_OP_VCPU_RUN: error = op_vcpu_run(&a.vr); break;
	case HV_OP_GPA_MAP: error = op_gpa_map(&a.gm); break;
	case HV_OP_GPA_UNMAP: error = op_gpa_unmap(&a.gu); break;
	case HV_OP_HVA_MAP: error = op_hva_map(&a.hm); break;
	case HV_OP_HVA_UNMAP: error = op_hva_unmap(&a.hu); break;
	case HV_OP_CTL: error = op_ctl(&a.ctl); break;
	case HV_OP_VCPU_STOP: error = op_vcpu_stop(&a.stop); break;
	default: error = EINVAL; break;
	}
	if (error)
		return -error;
	/* les sorties (identifiant de machine, capacités, sortie du vCPU) */
	if (op == HV_OP_CAPABILITY || op == HV_OP_MACHINE_CREATE || op == HV_OP_VCPU_RUN)
		if (copy_to_user(uargs, &a, size))
			return E_FAULT;
	return 0;
}

/* le process est fini (plus aucun thread) : ses machines partent avec lui */
void nvmm_korin_proc_exit(struct process *p)
{
	if (hv_state <= 0)
		return;
	for (int i = 0; i < NVMM_MAX_MACHINES; i++) {
		mutex_enter(&hv_lock);
		struct nvmm_machine *m = machines[i];
		int mine = m && m->present && m->proc == p;
		mutex_exit(&hv_lock);
		if (!mine)
			continue;
		machine_kill(m);
		machine_release(m);
	}
}
bool pmap_ept_has_ad;
