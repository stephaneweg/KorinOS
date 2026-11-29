/* Hyperviseur du PC (src/kernel/arch/x86_64/nvmm, docs/etude/HYPERVISEUR.md) : ce que le reste du noyau en voit.
 * Éteint par défaut : le mot « hv » dans « cmdline = » de \korin\boot.cfg le permet. */
#ifndef KORIN_NVMM_H
#define KORIN_NVMM_H
#include <stdint.h>
struct process;
void nvmm_korin_boot(int enabled);               /* (pc_main) l'option hv */
void nvmm_korin_debug(int on);                   /* (pc_main) l'option hvdebug : sorties au journal */
int64_t sys_hv(uint64_t op, uint64_t args, uint64_t size); /* SYS_HV */
void nvmm_korin_proc_exit(struct process *p);    /* (proc_finished) ses machines partent */
#endif
