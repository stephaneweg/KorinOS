/*
 * kimgtest.c -- l'essai sur l'hôte du disque d'une machine Korin OS (src/apps/vmmanager/korinimage.c) : depuis un
 * arbre système (build/pc/sysroot ou une copie) et les fichiers de démarrage de build/pc/esp, le disque qcow2 ou
 * brut, que tools/vmmanager/hosttest.sh inspecte (qemu-img check, sgdisk, fsck.fat, mtools) et peut démarrer.
 *
 *   kimgtest ARBRE ESP SORTIE [raw] [MO_LIBRES]
 */
#include "korinimage.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main (int argc, char **argv)
{
	if (argc < 4)
	{
		fprintf (stderr, "kimgtest ARBRE ESP SORTIE [raw] [MO_LIBRES]\n");
		return 2;
	}
	static struct kimg_item items[KIMG_ITEMS_MAX];
	long long base = 0;
	int n = kimg_scan (argv[1], items, KIMG_ITEMS_MAX, &base);
	printf ("système de base : %lld Mo ; %d ensembles :\n", base >> 20, n);
	for (int i = 0; i < n; i++)
		printf ("  [%c] %-28s %-30s %6lld Mo, %ld fichiers\n", items[i].checked ? 'x' : ' ', items[i].label, items[i].rel,
			items[i].bytes >> 20, items[i].files);
	static struct kimg_job j;
	snprintf (j.root, sizeof j.root, "%s", argv[1]);
	snprintf (j.out, sizeof j.out, "%s", argv[3]);
	j.qcow2 = !(argc > 4 && !strcmp (argv[4], "raw"));
	j.free_mb = argc > 5 ? atoll (argv[5]) : 256;
	snprintf (j.boot.loader, sizeof j.boot.loader, "%s/EFI/BOOT/BOOTX64.EFI", argv[2]);
	snprintf (j.boot.kernel, sizeof j.boot.kernel, "%s/korin/kernel.elf", argv[2]);
	snprintf (j.boot.initrd, sizeof j.boot.initrd, "%s/korin/initrd.tar", argv[2]);
	j.items = items;
	j.nitems = n;
	int r = kimg_build (&j);
	printf ("kimg_build : %d %s ; disque %lld Mo, %ld fichiers, %ld dossiers, %ld sautés, %lld Mo copiés\n", r, j.err,
		j.disk_bytes >> 20, j.files, j.dirs, j.skipped, j.done >> 20);
	return r != 0;
}
