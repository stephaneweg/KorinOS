/* Allocateur de pages physiques (4 Ko) par bitmap. */
#ifndef KORIN_PMM_H
#define KORIN_PMM_H

#include <stdint.h>

#define PAGE_SIZE 4096ULL

struct mem_region {
	uint64_t base;
	uint64_t size;
};

/* regions : mémoire libre, déjà privée de ce que le noyau occupe */
void pmm_init(const struct mem_region *regions, int count);
uint64_t pmm_alloc(void);          /* adresse physique, 0 si plus rien */
/* une page de programme (données, tas, copie sur écriture) : au-dessus de la limite du DMA d'abord (arch_dma_limit,
 * le Pi : 1 Go), pour garder la mémoire basse au GPU et au DMA ; jamais donnée à un pilote pour du DMA */
uint64_t pmm_alloc_user(void);
uint64_t pmm_alloc_contig(uint64_t pages); /* pages contiguës, 0 si aucune place */
uint64_t pmm_alloc_contig_below(uint64_t pages, uint64_t limit); /* sous l'adresse physique limit (0 : partout) */
void pmm_free(uint64_t phys);      /* un détenteur de moins ; libre au dernier */
/* un détenteur de plus (fork, copie sur écriture, épinglage) -> 1 ; 0 : refusé, le compteur (16 bits) est plein :
 * l'appelant échoue (E_NOMEM) au lieu de le faire repartir à zéro (la page rendue encore projetée : 28/11/2026, comme
 * pmm_ref du Pi, pmm.asm) */
int pmm_ref(uint64_t phys);
unsigned pmm_extra_refs(uint64_t phys);
/* (kheap) pages du tas : marquées, et rendues seulement par kfree (vérifié par pmm_free, pmm_ref) */
void pmm_heap_mark(uint64_t phys, uint64_t pages, int on);
uint64_t pmm_free_pages(void);
uint64_t pmm_total_pages(void);

#endif
