/* Pilotes en espace utilisateur (core/hw.c) : registres et interruptions
 * (docs/ABI.md, 0x40). Sur PC, une ligne 0..IRQ_MSI_BASE-1 est un GSI de
 * l'IOAPIC ; les lignes IRQ_MSI_BASE.. sont des vecteurs MSI/MSI-X donnés par
 * IRQ_MSI (un vecteur d'un APIC local, docs/etude/PC-PILOTES.md). Sur le Pi,
 * une ligne est un INTID du GIC (jusqu'à 512 sur le Pi 5) ; pas de MSI. */
#ifndef KORIN_HW_H
#define KORIN_HW_H

#include <stdint.h>

struct process;

#if defined(__aarch64__)
#define IRQ_MSI_BASE 0x200
#else
#define IRQ_MSI_BASE 0x100
#endif
#define IRQ_MSI_LINES 128
#define IRQ_MSI_MAX 32 /* vecteurs par appel d'IRQ_MSI */
#define IRQ_LINES (IRQ_MSI_BASE + IRQ_MSI_LINES)

int64_t sys_dev_map(uint64_t phys, uint64_t size);
int64_t sys_irq_bind(uint64_t line, int64_t chan, uint64_t bits);
int64_t sys_irq_ack(uint64_t line);
int64_t sys_irq_wait(uint64_t line, uint64_t ms);
int64_t sys_irq_unbind(uint64_t line);
int64_t sys_irq_msi(uint64_t count, uint64_t out);
int64_t sys_acpi_table(uint64_t sig, uint64_t idx, uint64_t buf, uint64_t max);
int64_t sys_io_port(uint64_t port, uint64_t op, uint64_t value);
/* POWER : POWER_OFF (1) extinction, POWER_REBOOT (2) redémarrage ; ne revient pas ;
 * POWER_PROFILE (3) : profil d'énergie des cœurs (arg 0..2, -1 : lire) */
int64_t sys_power(uint64_t op, int64_t arg);
/* FW_CALL (Pi) : un message « property tags » au micrologiciel (la boîte aux lettres du VideoCore) */
int64_t sys_fw_call(uint64_t msg);
void hw_proc_exit(struct process *p);
/* appelé par l'architecture quand une ligne se lève (ligne déjà masquée) */
void hw_irq_fired(unsigned line);

/* fournis par l'architecture */
int arch_irq_line_valid(unsigned line);
/* la ligne du lecteur de carte SD (option no_sd_dma : son attente par IRQ_BIND est refusée) ; 0 sans */
int arch_irq_is_sd(unsigned line);
void arch_irq_line_enable(unsigned line, int on); /* démasque / masque */
int arch_phys_is_ram(uint64_t phys, uint64_t size);
/* mémoire du micrologiciel (PC : ACPI récupérable, ACPI NVS de la carte de l'UEFI) qui couvre toute la
 * plage : 1, la plage se mappe en cache (DEV_MAP, pour acpid) ; 0 sinon */
int arch_phys_is_fw_ram(uint64_t phys, uint64_t size);
/* POWER_PROFILE : profil d'énergie des cœurs (0 performance, 1 équilibré, 2 économie ; < 0 : lire) ->
 * profil en cours, E_NOSYS si la machine n'en a pas */
int64_t arch_power_profile(int profile);
/* MSI : count lignes consécutives pour le process pid ; out reçoit, par
 * ligne, l'adresse et la donnée à écrire dans le périphérique ; rend la
 * première ligne, < 0 si refusé (E_NOSYS : pas de MSI sur cette machine) */
int64_t arch_irq_msi_alloc(unsigned count, int pid, uint64_t *out);
int arch_irq_msi_owner(unsigned line); /* pid, 0 si libre */
void arch_irq_msi_free(unsigned line);
/* table du micrologiciel (ACPI sur PC) : adresse et longueur, 0 si absente */
const void *arch_firmware_table(const char sig[4], unsigned idx, uint32_t *len);
/* IO_PORT : un port d'E/S permis à un pilote (op 0 / 1 : lire / écrire un octet, 2 / 3 : 16 bits,
 * 4 / 5 : 32 bits) ; E_PERM si le port n'est pas permis par l'architecture, E_BUSY s'il est
 * tenu par le noyau, E_NOSYS sans ports d'E/S */
int64_t arch_io_port(unsigned port, unsigned op, uint32_t value);
/* DEV_MAP : 1 si [phys, phys + size[ est permis (Pi : seulement les zones de périphériques de la carte ;
 * PC : tout ce qui n'est pas de la RAM) */
int arch_dev_map_allowed(uint64_t phys, uint64_t size);
/* DMA_ALLOC : les pages sont prises sous arch_dma_limit() (0 : n'importe où ; Pi : 1 Go, DMA 30 bits et
 * VideoCore). arch_dma_coherent() : 1 si le DMA voit les caches (PC : pages en cache, DMA_CACHED sans
 * effet) ; 0 (Pi) : pages non cachées sauf DMA_CACHED, et arch_dma_clean sort des caches les pages neuves
 * (mises à zéro par la vue cachée du noyau) */
uint64_t arch_dma_limit(void);
int arch_dma_coherent(void);
void arch_dma_clean(void *va, uint64_t size);
/* FW_CALL : message à l'adresse msg du programme (taille en tête, 12 à 1024 octets, multiple de 4) ->
 * 0, E_IO si le micrologiciel refuse ; E_NOSYS sans micrologiciel de ce genre (PC) */
int64_t arch_fw_call(uint64_t msg);

#endif
