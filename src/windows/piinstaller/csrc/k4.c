/* k4.c : le pont entre l'installateur (Rust) et la bibliothèque ext4 de Korin (src/lib/ext4 : mkext4, ext4r, ext4w),
 * la même que le service ext4fs et l'installateur du PC. Les blocs passent par deux fonctions de Rust
 * (k4_cb_read, k4_cb_write) : le cache et le disque (ou l'image) sont de leur côté. */
#include <stdint.h>
#include <string.h>
#include "../../../lib/ext4/mkext4.h"
#include "../../../lib/ext4/ext4r.h"
#include "../../../lib/ext4/ext4w.h"

/* dans Rust : lire un bloc de 4096 octets -> 0 ; écrire count blocs -> 0 */
extern long k4_cb_read(void *ctx, uint64_t block, uint8_t *dst);
extern long k4_cb_write(void *ctx, uint64_t block, uint64_t count, const uint8_t *src);

static struct ext4r fs;
static uint8_t rbuf[EXT4_BLOCK];

static long wr_many(void *ctx, uint64_t block, uint64_t count, const void *buf)
{
	return k4_cb_write(ctx, block, count, buf);
}

static long wr_one(void *ctx, uint64_t block, const void *buf)
{
	return k4_cb_write(ctx, block, 1, buf);
}

/* le bloc block à la taille courante du volume (fs.bs : 1024 le temps de lire le superbloc, puis 4096) */
static const uint8_t *rd(void *ctx, uint64_t block)
{
	uint64_t off = block * (fs.bs ? fs.bs : EXT4_BLOCK);
	if (k4_cb_read(ctx, off / EXT4_BLOCK, rbuf))
		return 0;
	return rbuf + off % EXT4_BLOCK;
}

/* formater le volume (bytes octets) -> 0 ou une erreur (négative) */
long k4_format(void *ctx, uint64_t bytes, const char *label, const uint8_t *uuid, const uint32_t *seed, uint32_t now)
{
	struct mkext4_opts o;
	struct mkext4_info info;
	memset(&o, 0, sizeof o);
	o.bytes = bytes;
	o.label = label;
	memcpy(o.uuid, uuid, 16);
	memcpy(o.hash_seed, seed, 16);
	o.now = now;
	return mkext4(&o, wr_many, ctx, &info);
}

/* ouvrir le volume formaté, en écriture -> 0 */
long k4_open(void *ctx, uint32_t now)
{
	long r = ext4r_mount(&fs, rd, ctx);
	if (r)
		return r;
	ext4w_time(now);
	return ext4w_init(&fs, wr_one);
}

/* un dossier (son parent doit exister) ; déjà là : 0 */
long k4_mkdir(const char *path)
{
	struct ext4r_inode in;
	long r = ext4w_create(path, 1, &in);
	if (r == -17) {
		r = ext4r_lookup(&fs, path, &in);
		if (!r && !EXT4R_ISDIR(in.mode))
			return -20;
	}
	return r;
}

/* un fichier (créé, ou remis à zéro s'il existe) et ses octets -> 0 */
long k4_file(const char *path, const uint8_t *data, uint64_t n)
{
	struct ext4r_inode in;
	long r = ext4w_create(path, 0, &in);
	if (r == -17) {
		if ((r = ext4r_lookup(&fs, path, &in)))
			return r;
		if (EXT4R_ISDIR(in.mode))
			return -21;
		if ((r = ext4w_truncate(&in, 0)))
			return r;
	} else if (r)
		return r;
	uint64_t done = 0;
	while (done < n) {
		uint64_t k = n - done > (4u << 20) ? (4u << 20) : n - done;
		long w = ext4w_write(&in, done, data + done, k);
		if (w < 0)
			return w;
		done += k;
	}
	return 0;
}

/* lire un fichier entier (vérification) : sa taille dans *size ; data peut être 0 (la taille seule) -> 0 */
long k4_read(const char *path, uint8_t *data, uint64_t cap, uint64_t *size)
{
	struct ext4r_inode in;
	long r = ext4r_lookup(&fs, path, &in);
	if (r)
		return r;
	*size = in.size;
	if (!data)
		return 0;
	long n = ext4r_read(&fs, &in, 0, data, in.size < cap ? in.size : cap);
	return n < 0 ? n : 0;
}

/* le superbloc à jour et « propre » */
long k4_sync(void)
{
	return ext4w_sync();
}

uint64_t k4_free_blocks(void)
{
	return fs.free_blocks;
}
