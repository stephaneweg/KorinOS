/*	$NetBSD: nvmm_internal.h,v 1.22 2026/02/08 10:28:04 nia Exp $	*/

/*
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

#ifndef _NVMM_INTERNAL_H_
#define _NVMM_INTERNAL_H_

#include <sys/types.h>
#include <dev/nvmm/nvmm.h>

/* Korin : les tables NPT (SVM) ou EPT (VMX) de l'invité, tenues par nvmm.c ; « pmap » et « vmspace » gardent les
 * noms de NetBSD pour que nvmm_x86_svm.c et nvmm_x86_vmx.c restent presque tels quels */
struct pmap {
	paddr_t pm_pdirpa[1];	/* racine des tables (NCR3, EPTP) */
	void *pm_data;		/* la machine */
	void (*pm_tlb_flush)(struct pmap *);
	int pm_ept;		/* format EPT (VMX) plutôt que NPT (SVM) */
};
struct vm_map {
	struct pmap *pmap;
};
struct vmspace {
	struct vm_map vm_map;
	struct pmap pmap_store;
};

#define NVMM_MAX_MACHINES	128
#define NVMM_MAX_VCPUS		256
#define NVMM_MAX_HMAPPINGS	32
#define NVMM_MAX_GMAPPINGS	128
#define NVMM_MAX_RAM		(128ULL * (1 << 30))

struct nvmm_owner {
	pid_t pid;
};

struct nvmm_cpu {
	/* Shared. */
	bool present;
	nvmm_cpuid_t cpuid;
	kmutex_t lock;

	/* Comm page : celle du noyau ; recopiée depuis et vers celle du process à chaque appel. */
	struct nvmm_comm_page *comm;
	uint64_t comm_uva;	/* la page du process (VCPU_CREATE) */

	/* Last host CPU on which the VCPU ran. */
	int hcpu_last;
	volatile int running_cpu;	/* cœur où il tourne, -1 */

	/* Implementation-specific. */
	void *cpudata;
};

struct nvmm_hmapping {
	bool present;
	uintptr_t hva;
	size_t size;
};

/* GPA_MAP : [gpa, gpa + size) -> hva (pages du process épinglées à la première faute de l'invité) */
struct nvmm_gmapping {
	bool present;
	gpaddr_t gpa;
	size_t size;
	uintptr_t hva;
	int prot;
};

struct nvmm_machine {
	bool present;
	nvmm_machid_t machid;
	time_t time;
	struct nvmm_owner *owner;
	kmutex_t lock;
	volatile int users;	/* appels en cours sur la machine (vCPU qui tournent…) */
	struct process *proc;	/* le process qui l'a créée : ses pages font la mémoire de l'invité */

	/* Kernel */
	struct vmspace *vm;
	gpaddr_t gpa_begin;
	gpaddr_t gpa_end;
	kmutex_t npt_lock;	/* tables de l'invité */
	uint64_t npt_pages;	/* pages des tables */
	uint64_t pinned;	/* pages du process épinglées */
	paddr_t *deferred;	/* pages retirées des tables, rendues à la destruction */
	size_t ndeferred, cdeferred;

	/* Host Mappings */
	struct nvmm_hmapping hmap[NVMM_MAX_HMAPPINGS];
	struct nvmm_gmapping gmap[NVMM_MAX_GMAPPINGS];

	/* CPU */
	volatile unsigned int ncpus;
	struct nvmm_cpu cpus[NVMM_MAX_VCPUS];

	/* Implementation-specific */
	void *machdata;
};

struct nvmm_impl {
	const char *name;
	bool (*ident)(void);
	void (*init)(void);
	void (*fini)(void);
	void (*capability)(struct nvmm_capability *);
	void (*suspend_interrupt)(void);
	void (*suspend)(void);
	void (*resume)(void);

	size_t mach_conf_max;
	const size_t *mach_conf_sizes;

	size_t vcpu_conf_max;
	const size_t *vcpu_conf_sizes;

	size_t state_size;

	void (*machine_create)(struct nvmm_machine *);
	void (*machine_destroy)(struct nvmm_machine *);
	int (*machine_configure)(struct nvmm_machine *, uint64_t, void *);
	void (*machine_suspend)(struct nvmm_machine *);
	void (*machine_resume)(struct nvmm_machine *);

	int (*vcpu_create)(struct nvmm_machine *, struct nvmm_cpu *);
	void (*vcpu_destroy)(struct nvmm_machine *, struct nvmm_cpu *);
	int (*vcpu_configure)(struct nvmm_cpu *, uint64_t, void *);
	void (*vcpu_setstate)(struct nvmm_cpu *);
	void (*vcpu_getstate)(struct nvmm_cpu *);
	int (*vcpu_inject)(struct nvmm_cpu *);
	int (*vcpu_run)(struct nvmm_machine *, struct nvmm_cpu *,
	    struct nvmm_vcpu_exit *);
	void (*vcpu_suspend)(struct nvmm_machine *, struct nvmm_cpu *);
	void (*vcpu_resume)(struct nvmm_machine *, struct nvmm_cpu *);
};

#if defined(__x86_64__)
extern const struct nvmm_impl nvmm_x86_svm;
extern const struct nvmm_impl nvmm_x86_vmx;
#endif


/* Korin : vcpu_run tourne interruptions coupées ; toute sortie sans raison rend la main à nvmm.c, qui rouvre
 * les interruptions (l'ordonnanceur, les signaux) puis relance l'invité */
static inline bool
nvmm_return_needed(struct nvmm_cpu *vcpu, struct nvmm_vcpu_exit *exit)
{
	if (__predict_false(vcpu->comm->stop)) {
		exit->reason = NVMM_VCPU_EXIT_STOPPED;
		return true;
	}
	return exit->reason == NVMM_VCPU_EXIT_NONE;
}

#endif /* _NVMM_INTERNAL_H_ */
