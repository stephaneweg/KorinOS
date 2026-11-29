/* diskprobe : ce qu'il y a dans une image disque (29/11/2026) : sa table de partitions, lue exactement comme
 * src/svc/common/blkserv.c la lit (mêmes numéros : blk.<nom>p<n>, mêmes refus), et pour chaque partition (ou le
 * disque entier, sans table) le système de fichiers d'après son secteur de démarrage ou son superbloc : FAT12,
 * FAT16, FAT32 (mêmes règles que src/svc/fatfs/fat32.c), exFAT, ext2/3/4, NTFS, ISO 9660, UDF, vide.
 *
 * Partagé par l'app Images disque (src/apps/imgmount) et la commande imgmount (src/bin/imgmount) : le fichier .c
 * est inclus par chacun (pas de kit : rien d'autre ne s'en sert). Sans bibliothèque : memcmp, memcpy, memset seulement.
 * Le programme donne une fonction de lecture (secteurs de 512 octets de l'image). */
#ifndef KORIN_DISKPROBE_H
#define KORIN_DISKPROBE_H

#include <stdint.h>

#define DP_PARTS 16 /* comme blkserv : 16 partitions servies au plus */

enum {
	DP_FS_UNKNOWN = 0, /* rien de connu */
	DP_FS_EMPTY,       /* que des zéros au début : pas de système de fichiers */
	DP_FS_FAT12,
	DP_FS_FAT16,
	DP_FS_FAT32,
	DP_FS_EXFAT,
	DP_FS_EXT4,  /* ext4 (extents) : ext4fs */
	DP_FS_EXT23, /* ext2 ou ext3 (sans extents) */
	DP_FS_NTFS,
	DP_FS_ISO9660,
	DP_FS_UDF,
	DP_FS_FAT_SECTOR, /* un FAT à secteurs de plus de 512 octets (fatfs ne le lit pas) */
	DP_FS_SWAP,       /* une partition d'échange de Linux */
};

enum { DP_TABLE_NONE = 0, DP_TABLE_MBR, DP_TABLE_GPT };

struct dp_part {
	int num;             /* 0 : le disque entier (sans table) ; sinon le n de blk.<nom>p<n> */
	uint64_t first;      /* premier secteur */
	uint64_t count;      /* secteurs */
	unsigned type;       /* type MBR (0xEE pour une entrée GPT) */
	int gpt;             /* 1 : entrée GPT */
	int gpt_kind;        /* GPT : 1 EFI, 2 données de base (Windows), 3 Linux, 4 réservée Microsoft, 0 autre */
	char name[80];       /* GPT : son nom, en UTF-8 */
	int fs;              /* DP_FS_* */
	char label[64];      /* étiquette du système de fichiers, en UTF-8 ("" : aucune) */
	uint64_t fs_bytes;   /* taille vue par le système de fichiers (0 : inconnue) */
	char extra[48];      /* ce qu'il porte de plus : « Joliet, Rock Ridge », « + ISO 9660 » (un pont UDF)… ("" : rien) */
};

struct dp_disk {
	uint64_t sectors;    /* de l'image */
	int table;           /* DP_TABLE_* */
	int crc_ok;          /* GPT : en-tête et entrées justes */
	int n;               /* partitions dans p[] (sans table : 1, le disque entier) */
	struct dp_part p[DP_PARTS];
	char note[96];       /* ce que la lecture de la table a remarqué (comme le journal de blkserv), "" sinon */
};

/* secteur, nombre (au plus 8), destination -> 0, ou < 0 : illisible */
typedef long (*dp_read_fn)(void *ctx, uint64_t sector, unsigned n, void *buf);

/* l'image de sectors secteurs -> 0 (d rempli), < 0 : le secteur 0 est illisible. Une image hybride (une table de
 * partitions devant un ISO 9660 ou un UDF, comme les ISO d'installation) : son disque entier (num 0) en premier, puis
 * ses partitions */
long dp_probe(dp_read_fn rd, void *ctx, uint64_t sectors, struct dp_disk *d);

/* le système de fichiers qui commence au secteur first (count secteurs) -> DP_FS_*, label et fs_bytes de p */
int dp_detect(dp_read_fn rd, void *ctx, uint64_t first, uint64_t count, struct dp_part *p);

int dp_optical_fs(int fs);          /* ISO 9660 ou UDF (isofs, toujours en lecture seule) */
/* la partition i d'une image hybride qui ne fait que recouvrir le disque entier optique (p[0]) : pas à monter en plus */
int dp_redundant(const struct dp_disk *d, int i);
const char *dp_fs_name(int fs);    /* « FAT12 », « exFAT », « ext4 », « vide », « inconnu »… (en français) */
const char *dp_fs_service(int fs); /* le service de fichiers qui le monte (« fatfs », « ext4fs »), 0 : aucun */
const char *dp_type_name(const struct dp_part *p); /* le type de la partition : « FAT16 (0x06) », « EFI »… */

#endif
