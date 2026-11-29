/* reftest.c -- le compteur de références des pages physiques du PC (src/kernel/core/pmm.c, 16 bits) ne fait plus le
 * tour (28/11/2026). Un programme sans droits projette 4000 fois en privé la même page d'un memfd (une référence par
 * projection lue), puis fait 17 fork (4000 de plus chacun : 72 000 > 65 535), et ses fils finissent.
 *   avant : le compteur repartait à zéro, la page était rendue encore projetée (panique « pmm_free : page déjà libre »
 *           à la fin des fils ; avant elle, une page libre donnée à un autre : use-after-free physique)
 *   après : « fork 16 refusé (errno 12) », les fils finissent, la page se lit encore, pas de panique
 * Construire et lancer (le terminal de Korin, QEMU : tools/pc/qemu_nvme.py) :
 *   x86_64-onyx-elf-gcc -specs=build/pc/posix/lib/posix.specs -O2 -o reftest tools/pc/reftest.c */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/wait.h>
int main (void)
{
	int fd = memfd_create ("reft", 0);
	if (fd < 0 || ftruncate (fd, 4096)) { printf ("memfd : %d\n", errno); return 1; }
	static volatile char *p[4096]; int n = 0; volatile int sum = 0;
	for (; n < 4000; n++) {
		void *a = mmap (0, 4096, PROT_READ, MAP_PRIVATE, fd, 0);
		if (a == MAP_FAILED) break;
		p[n] = (volatile char *) a; sum += p[n][0];
	}
	printf ("reftest : %d projections\n", n); fflush (stdout);
	int pr[2]; pipe (pr);
	pid_t kids[32]; int k = 0;
	for (; k < 17; k++) {
		pid_t c = fork ();
		if (c < 0) { printf ("reftest : fork %d refusé (errno %d)\n", k + 1, errno); break; }
		if (c == 0) { char b; close (pr[1]); read (pr[0], &b, 1); _exit (0); }
		kids[k] = c;
	}
	printf ("reftest : %d fils, %d références de plus environ\n", k, n * (k + 1)); fflush (stdout);
	close (pr[1]);					/* les fils finissent */
	for (int i = 0; i < k; i++) waitpid (kids[i], 0, 0);
	sum += p[0][0];
	printf ("reftest : fils finis, la page se lit encore (%d) ; fin\n", sum); fflush (stdout);
	return 0;
}
