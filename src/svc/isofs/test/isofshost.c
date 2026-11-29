/* isofshost : le service isofs (isofs.c, ses opérations FS_*) sous Linux, sur un périphérique bloc simulé dont les secteurs
 * font 512 ou 2048 octets (BLK_INFO c), comme un futur lecteur de CD (29/11/2026) ; appelé par hosttest.py.
 *   isofshost IMAGE TAILLE_SECTEUR dump DOSSIER    tout l'arbre par op_ouvrir, op_lire_rep, op_lire_t
 *   isofshost IMAGE TAILLE_SECTEUR ro              chaque écriture rend E_ROFS (-30)
 * Les appels système de Korin simulés comme src/svc/fatfs/test/fathost.c. */
#define _GNU_SOURCE
#define main isofs_main
#include "../isofs.c"
#undef main

#include <stdio.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
int open(const char *path, int flags, ...);
void *malloc(size_t n);
void free(void *p);
long atol(const char *s);

u64 fathost_bufs; /* (BUF_VA_BASE : -DBUF_VA_BASE=..., comme fathost) */
const char *krt_line;
char *str_cat(char *d, const char *s)
{
	while ((*d = *s++))
		d++;
	return d;
}
long str_len(const char *s) { return (long)strlen(s); }
void *ak_malloc(u64 n) { return malloc(n); }
long ak_puts(const char *s) { return fputs(s, stderr); }

static int img_fd;
static u64 dev_ss, dev_n, next_buf;

static long blk_call(struct msg *m)
{
	switch (m->op) {
	case BLK_INFO:
		m->a = 1;
		m->b = (i64)dev_n;
		m->c = (i64)dev_ss;
		m->d = 99;
		return 0;
	case BLK_ATTACH:
		return 0;
	case BLK_READ: {
		u64 sec = (u64)m->a, n = (u64)m->b;
		if (sec + n > dev_n)
			return E_IO;
		ssize_t r = pread(img_fd, (void *)m->c, n * dev_ss, (off_t)(sec * dev_ss));
		if (r < 0)
			return E_IO;
		if ((u64)r < n * dev_ss)
			memset((u8 *)m->c + r, 0, n * dev_ss - (u64)r);
		return 0;
	}
	default:
		return E_INVAL;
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
	case SYS_BUF_CREATE: {
		u64 num = next_buf++;
		return num < 4 && (u64)a <= BUF_SLOT ? (long)num : E_NOMEM;
	}
	case SYS_PROC_INFO:
		return -3;
	case SYS_PROC_RIGHTS:
		return 0;
	default:
		return -38;
	}
}

#define PID 1
static struct msg M __attribute__((aligned(16)));
static void msgset(long op, long a, long b, long c, const char *data)
{
	memset(&M, 0, sizeof M);
	M.op = op;
	M.a = a;
	M.b = b;
	M.c = c;
	M.pid = PID;
	if (data) {
		u64 l = strlen(data) + 1;
		memcpy(M.data, data, l);
		M.len = (u32)l;
	}
}

static u8 *mybuf;
static int rc;

static void dump(const char *rel, const char *host)
{
	msgset(FS_OPEN, O_READ, 0, 0, rel);
	if (op_ouvrir(&M) < 0) {
		fprintf(stderr, "ouvrir %s\n", rel);
		rc = 1;
		return;
	}
	long num = M.b;
	for (long rank = 0;; rank++) {
		msgset(FS_READDIR, num, rank, 0, 0);
		long r = op_lire_rep(&M);
		if (r <= 0)
			break;
		char name[256], p[2048], h[4096];
		memcpy(name, M.data, 256);
		u64 *t = (u64 *)(M.data + 256);
		u64 attr = t[1];
		snprintf(p, sizeof p, "%s%s%s", rel, *rel ? "/" : "", name);
		snprintf(h, sizeof h, "%s/%s", host, name);
		if (attr & ATTR_DIR) {
			mkdir(h, 0755);
			dump(p, h);
			continue;
		}
		msgset(FS_OPEN, O_READ, 0, 0, p);
		if (op_ouvrir(&M) < 0) {
			rc = 1;
			continue;
		}
		long f = M.b;
		FILE *o = fopen(h, "wb");
		for (;;) {
			msgset(FS_READ_BUF, f, FS_POS_CUR, FS_BUFFER_SIZE, 0);
			long k = op_lire_t(&M);
			if (k <= 0) {
				if (k < 0)
					rc = 1;
				break;
			}
			fwrite(mybuf, 1, (size_t)k, o);
		}
		fclose(o);
		msgset(FS_CLOSE, f, 0, 0, 0);
		op_fermer(&M);
	}
	msgset(FS_CLOSE, num, 0, 0, 0);
	op_fermer(&M);
}

int main(int argc, char **argv)
{
	if (argc < 4)
		return 2;
	img_fd = open(argv[1], 0);
	dev_ss = (u64)atol(argv[2]);
	dev_n = (u64)lseek(img_fd, 0, SEEK_END) / dev_ss;
	void *zone = mmap(0, 4 * BUF_SLOT, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
	fathost_bufs = (u64)zone;
	/* le début de main() d'isofs : le périphérique, sa taille de secteur, le tampon, le volume */
	canal_blk = 1;
	blk_request(BLK_INFO, 0, 0, 0);
	ss = msg_blk.c;
	if (ss != 2048 && ss != 4096)
		ss = 512;
	secteurs = (u64)msg_blk.b * (ss >> 9);
	long num = korin_sys1(SYS_BUF_CREATE, PARTAGE);
	cache = (u8 *)(BUF_VA_BASE + (u64)num * BUF_SLOT);
	if (isor_mount(&fs, rd, 0, secteurs, 0)) {
		fprintf(stderr, "pas monté\n");
		return 3;
	}
	msgset(FS_BUFFER, 0, 0, 0, 0);
	op_tampon(&M);
	mybuf = (u8 *)(BUF_VA_BASE + (u64)M.a * BUF_SLOT);
	if (!strcmp(argv[3], "dump") && argc > 4) {
		dump("", argv[4]);
		return rc;
	}
	if (!strcmp(argv[3], "ro")) { /* toutes les écritures : E_ROFS */
		long r[6];
		msgset(FS_OPEN, O_WRITE | O_CREATE, 0, 0, "nouveau.txt");
		r[0] = op_ouvrir(&M);
		msgset(FS_MKDIR, 0, 0, 0, "d");
		r[1] = op_ro(&M);
		long okc = 0;
		for (int i = 0; ops[i].op; i++)
			if (ops[i].fn == op_ro)
				okc++;
		printf("open-ecriture %ld mkdir %ld ops-ro %ld info-type %s\n", r[0], r[1], okc,
		       (msgset(FS_INFO, 0, 0, 0, 0), op_info(&M), M.d == FS_T_UDF ? "udf" : M.d == FS_T_ISO9660 ? "iso9660" : "?"));
		return r[0] == E_ROFS && r[1] == E_ROFS && okc == 6 ? 0 : 1;
	}
	return 2;
}
