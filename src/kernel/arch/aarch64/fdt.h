/* Lecture minimale d'un DTB (fdt.c) */
#ifndef KORIN_AARCH64_FDT_H
#define KORIN_AARCH64_FDT_H

#include <stdint.h>

struct fdt_range {
	uint64_t base, size;
};

/* taille du DTB, 0 s'il n'est pas valide */
uint32_t fdt_total_size(const void *fdt);
/* plages des nœuds memory (-> nombre, -1 sans DTB) et réservations */
int fdt_memory(const void *fdt, struct fdt_range *mem, int max_mem, struct fdt_range *rsv, int max_rsv,
	       int *n_rsv);

#endif
