/* isohost : src/svc/isofs/isor.c sous Linux (29/11/2026), pour src/svc/isofs/test/hosttest.py.
 *   isohost IMAGE [-p iso|joliet|rr|udf] [-o SECTEUR] info           l'arbre lu, l'étiquette, la taille, ce que l'image porte
 *   isohost IMAGE [...] dump DOSSIER                                  tout l'arbre recopié dans DOSSIER (dates comprises) ;
 *                                                                     sur la sortie : une ligne par entrée (d|f taille chemin)
 *   isohost IMAGE [...] cat CHEMIN                                    un fichier sur la sortie (par morceaux de 1 Mo)
 *   isohost IMAGE [...] stat CHEMIN                                   d|f taille mtime mode */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>
#include "../isor.c"

static int fd;
static uint64_t off0;

static long rd(void *ctx, uint64_t sector, uint32_t n, void *buf)
{
	(void)ctx;
	ssize_t r = pread(fd, buf, (size_t)n * 512, (off_t)((sector + off0) * 512));
	if (r < 0)
		return -5;
	if ((size_t)r < (size_t)n * 512)
		memset((char *)buf + r, 0, (size_t)n * 512 - (size_t)r);
	return 0;
}

static struct isor fs;
static char buf[1 << 20];

static int dump(const struct isor_node *dir, const char *host, const char *rel)
{
	uint64_t pos = 0;
	char name[ISOR_NAME];
	struct isor_node *c = malloc(sizeof *c);
	int rc = 0;
	for (;;) {
		long r = isor_readdir(&fs, dir, &pos, name, c);
		if (r < 0) {
			fprintf(stderr, "readdir %s : %ld\n", rel, r);
			rc = 1;
			break;
		}
		if (!r)
			break;
		char hp[4096], rp[4096];
		snprintf(hp, sizeof hp, "%s/%s", host, name);
		snprintf(rp, sizeof rp, "%s%s%s", rel, *rel ? "/" : "", name);
		printf("%c %llu %s\n", c->dir ? 'd' : 'f', (unsigned long long)c->size, rp);
		if (c->dir) {
			mkdir(hp, 0755);
			struct isor_node *cc = malloc(sizeof *cc);
			memcpy(cc, c, sizeof *cc);
			rc |= dump(cc, hp, rp);
			free(cc);
		} else {
			int o = open(hp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
			if (o < 0) {
				rc = 1;
				continue;
			}
			for (uint64_t at = 0; at < c->size;) {
				long n = isor_read(&fs, c, at, buf, sizeof buf);
				if (n <= 0) {
					fprintf(stderr, "read %s : %ld\n", rp, n);
					rc = 1;
					break;
				}
				if (write(o, buf, (size_t)n) != n)
					rc = 1;
				at += (uint64_t)n;
			}
			close(o);
		}
		if (c->mtime) {
			struct timeval tv[2] = {{(time_t)c->mtime, 0}, {(time_t)c->mtime, 0}};
			utimes(hp, tv);
		}
	}
	free(c);
	return rc;
}

int main(int argc, char **argv)
{
	if (argc < 3)
		return 2;
	fd = open(argv[1], O_RDONLY);
	if (fd < 0)
		return 2;
	int prefer = 0, i = 2;
	for (; i < argc && argv[i][0] == '-'; i += 2) {
		if (!strcmp(argv[i], "-p"))
			prefer = !strcmp(argv[i + 1], "iso") ? ISOR_ISO : !strcmp(argv[i + 1], "joliet") ? ISOR_JOLIET
				 : !strcmp(argv[i + 1], "rr") ? ISOR_RR : ISOR_UDF;
		else if (!strcmp(argv[i], "-o"))
			off0 = strtoull(argv[i + 1], 0, 0);
	}
	uint64_t sectors = (uint64_t)lseek(fd, 0, SEEK_END) / 512 - off0;
	long r = isor_mount(&fs, rd, 0, sectors, prefer);
	if (r) {
		fprintf(stderr, "isohost : pas monté (%ld)\n", r);
		return 3;
	}
	static const char *const kinds[] = {"?", "iso", "joliet", "rr", "udf"};
	const char *cmd = argv[i];
	if (!strcmp(cmd, "info")) {
		printf("arbre %s etiquette \"%s\" octets %llu lbs %u iso %d joliet %d rr %d udf %d rev %x\n", kinds[fs.kind],
		       fs.label, (unsigned long long)fs.bytes, fs.lbs, fs.has_iso, fs.has_joliet, fs.has_rr, fs.has_udf,
		       fs.udf_rev);
		return 0;
	}
	if (!strcmp(cmd, "dump") && i + 1 < argc) {
		struct isor_node *root = malloc(sizeof *root);
		memcpy(root, &fs.root, sizeof *root);
		int rc = dump(root, argv[i + 1], "");
		free(root);
		fflush(stdout);
		return rc;
	}
	static struct isor_node n;
	if ((!strcmp(cmd, "cat") || !strcmp(cmd, "stat")) && i + 1 < argc) {
		r = isor_lookup(&fs, argv[i + 1], &n);
		if (r) {
			fprintf(stderr, "isohost : %s : %ld\n", argv[i + 1], r);
			return 1;
		}
		if (cmd[0] == 's') {
			printf("%c %llu %lld %o %u\n", n.dir ? 'd' : 'f', (unsigned long long)n.size, (long long)n.mtime, n.mode,
			       n.nx);
			return 0;
		}
		for (uint64_t at = 0; at < n.size;) {
			long k = isor_read(&fs, &n, at, buf, sizeof buf);
			if (k <= 0)
				return 1;
			fwrite(buf, 1, (size_t)k, stdout);
			at += (uint64_t)k;
		}
		return 0;
	}
	return 2;
}
