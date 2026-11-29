/*
 * korinimage.h -- Machines virtuelles : le disque d'une machine Korin OS fait depuis le système qui tourne.
 *
 * Le disque (un fichier qcow2, ou brut) : une table GPT (src/lib/gpt) et une seule partition « KORIN OS » (type
 * Basic data, FAT32, étiquette KORIN OS), comme la partition KORIN OS des images d'essai (tools/pc/mkkorindisk.py
 * --sysroot) :
 *   \EFI\BOOT\BOOTX64.EFI          le chargeur (chemin de secours : OVMF le lance de lui-même)
 *   \korin\kernel.elf, initrd.tar   le noyau et l'initrd du système qui tourne ; \korin\boot.cfg : sans menu
 *   /bin /sbin /sys /lib /res /etc   le système de base (etc : sans les secrets ni les comptes, voir plus bas)
 *   /apps/..., /devtools/..., ...    les logiciels cochés
 *   /home                            vide : la machine part propre
 *   /.exec                           l'index des fichiers exécutables hors des dossiers de règles
 * Une seule partition, parce que l'initrd monte / sur blk.boot (la partition du chargeur, init.txt) et que le
 * pilote NVMe n'écrit que la partition Basic data « KORIN OS » (nvme.txt : jamais une partition EFI).
 *
 * Le FAT32 est écrit directement (disposition de mkfs : 32 secteurs réservés, deux FAT, clusters comme Windows),
 * chaque fichier d'un seul tenant, dans l'ordre : l'écriture va d'un bout à l'autre du disque. En qcow2, seuls les
 * clusters non nuls prennent de la place : le fichier fait à peu près la taille du contenu.
 *
 * POSIX seul (les chemins sont pris sous une racine : « / » dans Korin, un arbre d'essai sur l'hôte :
 * tools/vmmanager/kimgtest.c).
 */
#ifndef KORINIMAGE_H
#define KORINIMAGE_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define KIMG_ITEMS_MAX 256

/* un ensemble que l'on peut cocher : une app, un outil de /devtools, un autre dossier de la racine */
struct kimg_item
{
	char rel[128];			/* chemin relatif à la racine (« apps/jet.app », « devtools/gcc ») */
	char label[96];			/* le nom montré (app.txt : name) */
	int kind;			/* 0 app, 1 outil de développement, 2 autre dossier */
	int checked;
	long long bytes;		/* sa taille (fichiers) */
	long files;
};

/* les fichiers de démarrage du système qui tourne */
struct kimg_boot
{
	char loader[256], kernel[256], initrd[256];
	char where[64];			/* « /boot », « / » : d'où ils viennent */
	int boot_taken;			/* /boot monté pour nous (à rendre : kimg_boot_release) */
};

/* ce que fait kimg_build ; les champs « progression » sont lus par un autre thread */
struct kimg_job
{
	/* entrée */
	char root[256];			/* la racine copiée (« / » ; un arbre d'essai) */
	char out[256];			/* le fichier du disque */
	int qcow2;			/* 1 : qcow2, 0 : brut */
	long long free_mb;		/* la place libre qui reste sur le disque de la machine */
	struct kimg_boot boot;
	const struct kimg_item *items;	/* les cochés vont sur le disque */
	int nitems;
	/* progression */
	volatile long long done, total;	/* octets copiés / à copier */
	volatile int stage;		/* 0 lecture de l'arbre, 1 table et FAT, 2 copie, 3 fin, 4 fini */
	volatile int cancel;		/* mis à 1 par l'appelant : kimg_build s'arrête et efface le fichier */
	char current[256];		/* le fichier en cours (pour l'affichage) */
	/* résultat */
	int result;			/* 0 ; -1 erreur (err), -2 annulé */
	char err[512];
	char skiplog[256];		/* (entrée, facultatif) les fichiers sautés y sont notés, un par ligne */
	long long disk_bytes;		/* la taille du disque de la machine */
	long files, dirs, skipped;	/* fichiers et dossiers écrits ; sautés (illisibles, plus de 4 Go) */
};

/* les fichiers de démarrage : /boot (monté à la demande, s'il le faut), sinon la racine du volume système ; pour
 * l'essai, une racine donnée -> 0 ; -1 : ils manquent (err dit lesquels) */
int kimg_find_boot (const char *root, struct kimg_boot *b, char *err, size_t cap);
void kimg_boot_release (struct kimg_boot *b);

/* les ensembles à cocher (apps, les outils de /devtools, autres dossiers), leur taille ; *base : la taille du système de base
 * (bin, sbin, sys, lib, res, etc) -> nombre d'ensembles */
int kimg_scan (const char *root, struct kimg_item *items, int max, long long *base_bytes);

/* la taille d'un dossier (fichiers) -> octets ; *files : leur nombre */
long long kimg_du (const char *path, long *files);

/* la place libre du volume qui porte path -> octets ; -1 inconnue */
long long kimg_free_bytes (const char *path);

/* fait le disque (long : à lancer dans un thread) -> job->result */
int kimg_build (struct kimg_job *job);

#ifdef __cplusplus
}
#endif

#endif
