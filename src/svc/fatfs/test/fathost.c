/* fathost : fatfs sous Linux, sans Korin (29/11/2026). Les opérations du service (op_ouvrir, op_ecrire...)
 * appelées directement sur une image disque de l'hôte ; les appels système de Korin sont simulés
 * (korin_sys6 : le périphérique bloc est le fichier image, ou une fenêtre de celui-ci).
 *
 *   python3 -I src/svc/fatfs/test/hosttest.py      (construit fathost, fabrique les images par mkfs.fat et
 *                                                     mtools, déroule les essais, vérifie par fsck.fat et mtools)
 *
 *   fathost IMAGE [-o SECTEUR] [-n SECTEURS] [-r] COMMANDE... (chaque commande : son mot puis ses arguments)
 *     info                     type, taille, libre, étiquette
 *     ls DOSSIER               une ligne par entrée : d|f taille nom
 *     cat FICHIER              le contenu sur la sortie
 *     put FICHIER_HÔTE CHEMIN  écrit (créé ou tronqué) par blocs de 64 Ko (FS_WRITE_BUF)
 *     putsmall FICHIER_HÔTE CHEMIN   pareil par messages de 464 octets (FS_WRITE)
 *     append FICHIER_HÔTE CHEMIN     ajoute à la fin (O_APPEND)
 *     get CHEMIN FICHIER_HÔTE  lit (FS_READ_BUF)
 *     mkdir CHEMIN | rm CHEMIN | mv ANCIEN NOUVEAU | stat CHEMIN
 *     fill N DOSSIER           N fichiers vides « f<n>.txt » (remplir une racine fixe)
 * Code de sortie : 0, ou 1 à la première commande qui échoue (son code d'erreur sur la sortie d'erreur). */
#define _GNU_SOURCE
#define main fatfs_main
#include "../fatfs.c"
#undef main

#include <pthread.h>
#include <stdio.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

/* (pas de <fcntl.h> : ses O_TRUNC, O_APPEND... ne sont pas ceux de Korin, que fatfs.c a déjà pris) */
int open(const char *path, int flags, ...);
/* (pas de <stdlib.h> : son getenv n'est pas celui de korinrt.h) */
int posix_memalign(void **p, size_t align, size_t n);
unsigned long long strtoull(const char *s, char **end, int base);
long atol(const char *s);
void free(void *p);
#define HOST_O_RDONLY 0
#define HOST_O_RDWR 2

/* ---- les tampons partagés (SYS_BUF_CREATE) : 4 places de BUF_SLOT octets réservées au départ ; hosttest.py
 * compile avec -DBUF_VA_BASE=fathost_bufs (src/svc/common/fssvc.h le prend alors) */
u64 fathost_bufs;

/* ---- ce que fatfs attend du runtime (korinrt) */
const char *krt_line;
char *str_cat(char *d, const char *s) /* (comme AppKit : copié à d, la fin rendue) */
{
	while ((*d = *s++))
		d++;
	return d;
}
long str_len(const char *s) { return (long)strlen(s); }
void *ak_malloc(u64 n) { return malloc(n); }
long ak_puts(const char *s) { return fputs(s, stderr); }

/* ---- le périphérique bloc : l'image */
static int img_fd = -1;
static u64 img_off, img_sectors;
static int img_ro;
static u64 next_buf;

static long blk_call(struct msg *m)
{
	switch (m->op) {
	case BLK_INFO:
		m->a = img_ro;
		m->b = (i64)img_sectors;
		m->c = 512;
		m->d = 99;
		return 0;
	case BLK_ATTACH:
		return 0;
	case BLK_READ:
	case BLK_WRITE: {
		u64 sec = (u64)m->a, n = (u64)m->b;
		if (sec + n > img_sectors)
			return E_IO;
		if (m->op == BLK_WRITE && img_ro)
			return E_PERM;
		ssize_t r = m->op == BLK_READ ? pread(img_fd, (void *)m->c, n << 9, (off_t)((img_off + sec) << 9))
					      : pwrite(img_fd, (void *)m->c, n << 9, (off_t)((img_off + sec) << 9));
		return r == (ssize_t)(n << 9) ? 0 : E_IO;
	}
	default:
		return E_INVAL; /* (BLK_READ_D : le client lit par son tampon) */
	}
}

long korin_sys6(long n, long a, long b, long c, long d, long e, long f)
{
	(void)c, (void)d, (void)e, (void)f;
	switch (n) {
	case SYS_SVC_OPEN:
		return 1;
	case SYS_SVC_CALL:
		return a == 1 ? blk_call((struct msg *)b) : E_INVAL;
	case SYS_BUF_CREATE: { /* (les tampons : dans la zone réservée par main, BUF_VA_BASE = fathost_bufs) */
		u64 num = next_buf++;
		return num < 4 && (u64)a <= BUF_SLOT ? (long)num : E_NOMEM;
	}
	case SYS_BUF_GRANT:
	case SYS_BUF_FREE:
	case SYS_FUTEX_WAIT:
	case SYS_FUTEX_WAKE:
	case SYS_VM_ADVISE:
		return 0;
	case SYS_VM_STATS: { /* (le cache de données : 256 Mo libres) */
		u64 *st = (u64 *)b;
		memset(st, 0, 64);
		st[VS_FREE_LOW / 8] = 65536;
		return 0;
	}
	case SYS_VM_MAP: {
		void *p = mmap(0, (size_t)b, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
		return p == MAP_FAILED ? E_NOMEM : (long)p;
	}
	case SYS_CLOCK_GET:
		return a == 1 ? 0 : (long)time(0); /* (décalage 0 : l'heure locale est l'UTC) */
	case SYS_PROC_INFO:
		return -3;
	case SYS_PROC_RIGHTS:
		return 0;
	case SYS_PROC_UID:
		return 0; /* (l'essai : l'uid 0) */
	case SYS_SVC_REQ_INFO:
		return -38; /* (l'uid par le pid) */
	default:
		fprintf(stderr, "fathost : appel système 0x%lx non simulé\n", n);
		return -38;
	}
}

/* ---- les opérations, comme traiter() : un lecteur ou un écrivain */
#define PID 1
static struct msg M __attribute__((aligned(16)));

static long call(long (*fn)(struct msg *), int write)
{
	struct msg save = M;
	if (write)
		writer_begin();
	else
		reader_begin();
	long r = fn(&M);
	if (r == E_RETRY_W) { /* (une fermeture qui écrit : refaite en écrivain) */
		op_end();
		M = save;
		writer_begin();
		r = fn(&M);
	}
	if (tc->mode == MODE_W)
		fat_fsinfo_flush(&volume);
	op_end();
	return r;
}

static void msg(long op, long a, long b, long c, const char *data, u64 n)
{
	memset(&M, 0, sizeof M);
	M.op = op;
	M.a = a;
	M.b = b;
	M.c = c;
	M.pid = PID;
	if (data) {
		memcpy(M.data, data, n);
		M.len = (u32)n;
	}
}

static void path(long op, const char *p)
{
	while (*p == '/')
		p++;
	msg(op, 0, 0, 0, p, strlen(p) + 1);
}

static long fopen_(const char *p, long flags, u64 *size, u64 *attr)
{
	while (*p == '/')
		p++;
	msg(FS_OPEN, flags, 0, 0, p, strlen(p) + 1);
	long r = call(op_ouvrir, (flags & (O_WRITE | O_CREATE | O_TRUNC | O_APPEND)) != 0);
	if (r < 0)
		return r;
	if (size)
		*size = (u64)M.d;
	if (attr)
		*attr = (u64)M.c;
	return M.b;
}

static long fclose_(long num)
{
	msg(FS_CLOSE, num, 0, 0, 0, 0);
	return call(op_fermer, 0);
}

static u8 *mybuf;

static long cmd_put(const char *host, const char *p, int small, int append)
{
	FILE *in = fopen(host, "rb");
	if (!in)
		return E_NOENT;
	long num = fopen_(p, O_WRITE | O_CREATE | (append ? O_APPEND : O_TRUNC), 0, 0);
	if (num < 0) {
		fclose(in);
		return num;
	}
	u64 pos = 0;
	long r = 0;
	for (;;) {
		size_t want = small ? FS_DATA_MAX : FS_BUFFER_SIZE;
		u8 tmp[FS_BUFFER_SIZE];
		size_t got = fread(tmp, 1, want, in);
		if (!got)
			break;
		if (small) {
			msg(FS_WRITE, num, FS_POS_CUR, (long)got, (const char *)tmp, got);
			r = call(op_ecrire, 1);
		} else {
			memcpy(mybuf, tmp, got);
			msg(FS_WRITE_BUF, num, FS_POS_CUR, (long)got, 0, 0);
			r = call(op_ecrire_t, 1);
		}
		if (r < 0)
			break;
		if ((size_t)r != got) {
			r = E_NOSPC;
			break;
		}
		pos += got;
		r = 0;
	}
	fclose(in);
	long c = fclose_(num);
	return r < 0 ? r : c;
}

static long cmd_get(const char *p, FILE *out)
{
	u64 size;
	long num = fopen_(p, O_READ, &size, 0);
	if (num < 0)
		return num;
	long r = 0;
	for (;;) {
		msg(FS_READ_BUF, num, FS_POS_CUR, FS_BUFFER_SIZE, 0, 0);
		r = call(op_lire_t, 0);
		if (r <= 0)
			break;
		fwrite(mybuf, 1, (size_t)r, out);
	}
	long c = fclose_(num);
	return r < 0 ? r : c;
}

static long cmd_ls(const char *p)
{
	long num = fopen_(p, O_READ, 0, 0);
	if (num < 0)
		return num;
	for (long rank = 0;; rank++) {
		msg(FS_READDIR, num, rank, 0, 0, 0);
		long r = call(op_lire_rep, 0);
		if (r < 0)
			return r;
		if (!r)
			break;
		u64 *t = (u64 *)(M.data + 256);
		printf("%c %llu %s\n", t[1] & ATTR_DIR ? 'd' : 'f', (unsigned long long)t[0], (char *)M.data);
	}
	return fclose_(num);
}

static long cmd_info(void)
{
	msg(FS_INFO, 0, 0, 0, 0, 0);
	long r = call(op_info, 0);
	if (r < 0)
		return r;
	static const char *const t[] = {"?", "FAT32", "exFAT", "RAM", "net", "ext4", "FAT16", "FAT12"};
	printf("type %s total %lld libre %lld cluster %lld etiquette \"%s\"\n", M.d >= 0 && M.d <= 7 ? t[M.d] : "?",
	       (long long)M.a, (long long)M.b, (long long)M.c, (char *)M.data);
	return 0;
}

static long cmd_fill(long n, const char *dir)
{
	for (long i = 0; i < n; i++) {
		char p[300];
		snprintf(p, sizeof p, "%s/f%ld.txt", dir, i);
		long num = fopen_(p, O_WRITE | O_CREATE, 0, 0);
		if (num < 0) {
			printf("fill : %ld créés, puis %ld\n", i, num);
			return num;
		}
		long c = fclose_(num);
		if (c < 0)
			return c;
	}
	printf("fill : %ld créés\n", n);
	return 0;
}

static int g_argc;
static char **g_argv;
static int g_rc;

static void *run(void *arg)
{
	(void)arg;
	tc->idx = 0;
	tc->mode = MODE_W;
	canal_blk = 1;
	struct msg *mb = &tc->msg_blk;
	blk_request(BLK_INFO, 0, 0, 0);
	cc_disk = mb->b;
	if (mb->a)
		lecture_seule = 1;
	long num = korin_sys1(SYS_BUF_CREATE, PARTAGE);
	cache = (u8 *)(BUF_VA_BASE + (u64)num * BUF_SLOT);
	cc_init();
	if (!vol_monter(&volume, 0)) {
		fprintf(stderr, "fathost : pas de système de fichiers reconnu\n");
		g_rc = 2;
		return 0;
	}
	tc->mode = 0;
	msg(FS_BUFFER, 0, 0, 0, 0, 0); /* notre tampon (FS_READ_BUF, FS_WRITE_BUF) */
	if (call(op_tampon, 0) < 0) {
		g_rc = 2;
		return 0;
	}
	mybuf = (u8 *)(BUF_VA_BASE + (u64)M.a * BUF_SLOT);
	char **a = g_argv;
	int n = g_argc;
	for (int i = 0; i < n;) {
		const char *c = a[i++];
		long r = 0;
#define NEED(k)                                                                                                        \
	if (i + (k) > n) {                                                                                             \
		fprintf(stderr, "fathost : %s : arguments manquants\n", c);                                            \
		g_rc = 2;                                                                                              \
		return 0;                                                                                              \
	}
		if (!strcmp(c, "info")) {
			r = cmd_info();
		} else if (!strcmp(c, "ls")) {
			NEED(1);
			r = cmd_ls(a[i++]);
		} else if (!strcmp(c, "cat")) {
			NEED(1);
			r = cmd_get(a[i++], stdout);
			fflush(stdout);
		} else if (!strcmp(c, "get")) {
			NEED(2);
			FILE *o = fopen(a[i + 1], "wb");
			r = o ? cmd_get(a[i], o) : E_IO;
			if (o)
				fclose(o);
			i += 2;
		} else if (!strcmp(c, "put") || !strcmp(c, "putsmall") || !strcmp(c, "append")) {
			NEED(2);
			r = cmd_put(a[i], a[i + 1], c[3] == 's', c[0] == 'a');
			i += 2;
		} else if (!strcmp(c, "mkdir")) {
			NEED(1);
			path(FS_MKDIR, a[i++]);
			r = call(op_mkdir, 1);
		} else if (!strcmp(c, "rm")) {
			NEED(1);
			path(FS_UNLINK, a[i++]);
			r = call(op_unlink, 1);
		} else if (!strcmp(c, "stat")) {
			NEED(1);
			path(FS_STAT, a[i++]);
			r = call(op_stat, 0);
			if (!r)
				printf("taille %lld attributs 0x%llx\n", (long long)M.b, (unsigned long long)M.c);
		} else if (!strcmp(c, "mv")) {
			NEED(2);
			const char *x = a[i], *y = a[i + 1];
			while (*x == '/')
				x++;
			while (*y == '/')
				y++;
			char d[464];
			u64 lx = strlen(x) + 1, ly = strlen(y) + 1;
			memcpy(d, x, lx);
			memcpy(d + lx, y, ly);
			msg(FS_RENAME, 0, 0, 0, d, lx + ly);
			r = call(op_rename, 1);
			i += 2;
		} else if (!strcmp(c, "fill")) {
			NEED(2);
			r = cmd_fill(atol(a[i]), a[i + 1]);
			i += 2;
		} else {
			fprintf(stderr, "fathost : commande inconnue : %s\n", c);
			g_rc = 2;
			return 0;
		}
		if (r < 0) {
			fprintf(stderr, "fathost : %s : erreur %ld\n", c, r);
			g_rc = 1;
			return 0;
		}
	}
	msg(FS_SYNC, 0, 0, 0, 0, 0);
	call(op_sync, 1);
	return 0;
}

int main(int argc, char **argv)
{
	if (argc < 2) {
		fprintf(stderr, "usage : fathost IMAGE [-o SECTEUR] [-n SECTEURS] [-r] COMMANDE...\n");
		return 2;
	}
	int i = 2;
	long nsec = -1;
	for (; i < argc && argv[i][0] == '-'; i++) {
		if (!strcmp(argv[i], "-o") && i + 1 < argc)
			img_off = strtoull(argv[++i], 0, 0);
		else if (!strcmp(argv[i], "-n") && i + 1 < argc)
			nsec = strtol(argv[++i], 0, 0);
		else if (!strcmp(argv[i], "-r"))
			img_ro = 1;
		else
			break;
	}
	img_fd = open(argv[1], img_ro ? HOST_O_RDONLY : HOST_O_RDWR);
	if (img_fd < 0) {
		perror(argv[1]);
		return 2;
	}
	void *zone = mmap(0, 4 * BUF_SLOT, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
	if (zone == MAP_FAILED)
		return 2;
	fathost_bufs = (u64)zone;
	off_t sz = lseek(img_fd, 0, SEEK_END);
	img_sectors = nsec >= 0 ? (u64)nsec : (u64)sz / 512 - img_off;
	g_argc = argc - i;
	g_argv = argv + i;
	/* tout fatfs tourne sur une pile alignée de FT_STACK octets, son contexte (tc) au pied */
	void *st;
	if (posix_memalign(&st, FT_STACK, FT_STACK))
		return 2;
	memset(st, 0, FT_STACK);
	pthread_attr_t at;
	pthread_attr_init(&at);
	pthread_attr_setstack(&at, st, FT_STACK);
	pthread_t t;
	if (pthread_create(&t, &at, run, 0))
		return 2;
	pthread_join(t, 0);
	close(img_fd);
	free(st);
	return g_rc;
}
