/* pager.h -- la pagination à la demande des gros segments d'un exécutable de Linux (pager.c ;
   docs/etude/LINUX-PAGER.md). LINUX_PAGER=1 : les segments de plus de 1 Mo sont réservés sans droits et lus par
   morceaux à la première faute, au lieu d'être lus en entier au chargement. */
#ifndef LX_PAGER_H
#define LX_PAGER_H

#include <stddef.h>
#include <stdint.h>

/* le pager demandé (LINUX_PAGER=1) */
int lx_pager_choose (const char *path, long long size);	/* (une fois, pour l'exécutable) */
int lx_pager_wanted (void);
/* une plage [lo, lo + len) (alignée sur la page), lue depuis path à partir de foff (filesz octets au plus),
   droits prot une fois chargée ; exec : le code (cache d'instructions à jour à chaque morceau). -> 0, -1 si refusée */
int lx_pager_add (void *lo, size_t len, const char *path, uint64_t foff, uint64_t filesz, int prot, int exec);
/* un octet dans une plage du pager */
int lx_pager_owns (const void *p);
/* une faute à l'adresse p : 1 servie (l'instruction est refaite), 0 pas la sienne (au gestionnaire du programme) */
int lx_pager_fault (void *p);
/* mprotect du programme : les droits retenus pour les pages du pager (appliqués aux morceaux chargés), le reste
   de [a, a + n) passé à mprotect ; -> 0 ou -1 (errno) */
int lx_pager_protect (void *a, size_t n, int prot);
/* MADV_DONTNEED sur [a, a + n) (pages déjà rendues) : les morceaux entièrement couverts redeviennent absents, les
   autres pages chargées sont relues ; -> 1 si une plage du pager était touchée */
int lx_pager_dropped (void *a, size_t n);
/* un appel système rendu EFAULT : charge les tampons de ses arguments qui tombent dans le pager ; -> 1 s'il faut
   refaire l'appel */
int lx_pager_efault (long nr, long a, long b, long c, long d, long e, long f);
/* syscall2.c : le gestionnaire de SIGSEGV et SIGBUS du pager posé (avant celui du programme) */
void lx_pager_signals (void);

#endif
