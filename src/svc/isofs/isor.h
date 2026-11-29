/* isor : lecture des systèmes de fichiers des disques optiques (29/11/2026) : ISO 9660 (niveaux 1 à 3, fichiers en
 * plusieurs extents, au-delà de 4 Go), ses extensions Joliet (noms UTF-16) et Rock Ridge (noms POSIX, droits, dates,
 * dossiers déplacés), et UDF 1.02 à 2.60 (partition physique ou de métadonnées, allocations courtes, longues,
 * étendues, intégrées, suites d'allocation). Lecture seule.
 *
 * Sans bibliothèque (memcpy, memset, memcmp seulement : le fichier qui inclut celui-ci les déclare) et sans appel
 * système : le service isofs (src/svc/isofs/isofs.c) et le banc de l'hôte (src/svc/isofs/test) donnent la lecture
 * des secteurs de 512 octets du périphérique. Un appel à la fois (des nœuds de travail sont statiques). */
#ifndef KORIN_ISOR_H
#define KORIN_ISOR_H

#include <stdint.h>

#define ISOR_EXT_MAX 256 /* extents d'un fichier (UDF : 1 Go au plus chacun ; ISO : 4 Go) */
#define ISOR_NAME 256    /* un nom, en UTF-8, avec son 0 */

enum { ISOR_ISO = 1, ISOR_JOLIET, ISOR_RR, ISOR_UDF };

struct isor_ext {
	uint64_t pos;  /* premier octet sur le périphérique */
	uint64_t len;  /* octets */
	uint32_t zero; /* 1 : non enregistré, des zéros */
};

struct isor_node {
	uint64_t key;   /* son identité (position de son entrée, ou de son ICB) */
	uint64_t size;  /* octets */
	int64_t mtime;  /* secondes Unix, UTC (0 : inconnue) */
	uint32_t mode;  /* droits POSIX (Rock Ridge, UDF ; 0 : inconnus) */
	uint32_t dir;   /* 1 : un dossier */
	uint32_t nx;
	uint32_t part;  /* UDF : la partition de son ICB (celle de ses allocations courtes) */
	struct isor_ext x[ISOR_EXT_MAX];
};

/* secteur (512 octets), nombre (128 au plus), destination -> 0, ou < 0 : illisible */
typedef long (*isor_read_fn)(void *ctx, uint64_t sector, uint32_t n, void *buf);

#define ISOR_MAPS 4

struct isor {
	isor_read_fn rd;
	void *ctx;
	uint64_t sectors;  /* du périphérique */
	int kind;          /* ISOR_* : l'arbre lu */
	int has_iso, has_joliet, has_rr, has_udf; /* ce que le disque porte */
	uint32_t lbs;      /* taille d'un bloc logique (ISO : 2048) */
	uint64_t bytes;    /* taille du volume */
	char label[64];
	struct isor_node root;
	/* ISO 9660 */
	uint32_t susp_skip; /* Rock Ridge : octets sautés au début de chaque zone système (SP) */
	/* UDF */
	uint32_t nmaps;
	uint32_t map_kind[ISOR_MAPS];  /* 1 physique, 2 métadonnées */
	uint64_t map_start[ISOR_MAPS]; /* physique : premier bloc de la partition */
	struct isor_node meta;         /* le fichier des métadonnées (UDF 2.50 et plus) */
	uint32_t udf_rev;  /* UDF : la révision (0x0102, 0x0250...) */
	/* le dernier bloc de dossier lu (ISO 9660) */
	uint64_t dkey, doff;
	uint32_t dvalid;
	uint8_t dbuf[2048];
};

/* prefer : 0 le meilleur arbre (UDF, puis Rock Ridge, Joliet, ISO 9660), sinon ISOR_* -> 0, ou < 0 (-22 : pas un
 * disque optique reconnu, -5 : illisible) */
long isor_mount(struct isor *fs, isor_read_fn rd, void *ctx, uint64_t sectors, int prefer);
/* chemin relatif au volume (« a/b », vide : la racine) -> 0, -2 absent, -20 un composant n'est pas un dossier, -5 */
long isor_lookup(struct isor *fs, const char *path, struct isor_node *out);
/* l'entrée suivante du dossier dir à partir de *pos (0 au début) -> 1 (name, child), 0 à la fin, < 0 */
long isor_readdir(struct isor *fs, const struct isor_node *dir, uint64_t *pos, char *name, struct isor_node *child);
/* octets du fichier n à partir de off -> octets lus (bornés par la taille), < 0 */
long isor_read(struct isor *fs, const struct isor_node *n, uint64_t off, void *dst, uint64_t len);

#endif
