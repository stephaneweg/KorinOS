/* Lecture minimale d'un arbre de périphériques aplati (DTB) : les plages des
 * nœuds « memory » et les réservations (/memreserve/), comme memmap.asm du
 * noyau asm du Pi. Toute carte ARM que démarre un firmware à DTB. */
#include <korin/arch.h>
#include <korin/lib.h>

#include "fdt.h"

#define FDT_MAGIC 0xD00DFEED
#define FDT_BEGIN_NODE 1
#define FDT_END_NODE 2
#define FDT_PROP 3
#define FDT_NOP 4
#define FDT_END 9

static uint32_t be32(const void *p)
{
	const uint8_t *b = p;
	return ((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) | ((uint32_t)b[2] << 8) | b[3];
}

static uint64_t cells(const uint8_t *p, unsigned n)
{
	uint64_t v = 0;
	for (unsigned i = 0; i < n; i++)
		v = (v << 32) | be32(p + i * 4);
	return v;
}

uint32_t fdt_total_size(const void *fdt)
{
	if (!fdt || be32(fdt) != FDT_MAGIC)
		return 0;
	return be32((const uint8_t *)fdt + 4);
}

int fdt_memory(const void *fdt, struct fdt_range *mem, int max_mem, struct fdt_range *rsv, int max_rsv,
	       int *n_rsv)
{
	const uint8_t *h = fdt;
	*n_rsv = 0;
	if (!fdt_total_size(fdt))
		return -1;
	const uint8_t *st = h + be32(h + 8), *strs = h + be32(h + 12);
	const uint8_t *rm = h + be32(h + 16);
	for (;; rm += 16) {
		uint64_t a = cells(rm, 2), s = cells(rm + 8, 2);
		if (!a && !s)
			break;
		if (*n_rsv < max_rsv) {
			rsv[*n_rsv].base = a;
			rsv[*n_rsv].size = s;
			(*n_rsv)++;
		}
	}
	unsigned acells = 2, scells = 1;
	int depth = 0, in_mem = 0, n = 0;
	const uint8_t *p = st;
	for (;;) {
		uint32_t tok = be32(p);
		p += 4;
		if (tok == FDT_BEGIN_NODE) {
			const char *name = (const char *)p;
			depth++;
			if (depth == 2)
				in_mem = !strncmp(name, "memory", 6) && (name[6] == 0 || name[6] == '@');
			p += ALIGN_UP(strlen(name) + 1, 4);
		} else if (tok == FDT_END_NODE) {
			if (depth == 2)
				in_mem = 0;
			depth--;
		} else if (tok == FDT_PROP) {
			uint32_t len = be32(p), nameoff = be32(p + 4);
			const uint8_t *v = p + 8;
			const char *pn = (const char *)strs + nameoff;
			if (depth == 1 && !strcmp(pn, "#address-cells"))
				acells = be32(v);
			else if (depth == 1 && !strcmp(pn, "#size-cells"))
				scells = be32(v);
			else if (in_mem && !strcmp(pn, "reg")) {
				unsigned step = (acells + scells) * 4;
				for (uint32_t o = 0; o + step <= len && n < max_mem; o += step) {
					mem[n].base = cells(v + o, acells);
					mem[n].size = cells(v + o + acells * 4, scells);
					n++;
				}
			}
			p += 8 + ALIGN_UP(len, 4);
		} else if (tok == FDT_NOP) {
			continue;
		} else {
			break;
		}
	}
	return n;
}
