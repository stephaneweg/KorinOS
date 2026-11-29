/* probehost : src/lib/diskprobe sous Linux (29/11/2026), appelé par src/svc/fatfs/test/hosttest.py sur les images de
 * tools/imgmount/mkimages.py. « probehost IMAGE » : une ligne par partition : num premier secteurs système « étiquette »
 * octets, puis « table mbr|gpt|aucune ». */
#include <stdio.h>
#include <string.h>
#include "../diskprobe.c"

static long rd(void *ctx, uint64_t sector, unsigned n, void *buf)
{
	FILE *f = ctx;
	if (fseek(f, (long)(sector * 512), SEEK_SET))
		return -5;
	size_t got = fread(buf, 1, n * 512u, f);
	if (got < n * 512u)
		memset((char *)buf + got, 0, n * 512u - got);
	return got ? 0 : -5;
}

int main(int argc, char **argv)
{
	if (argc < 2)
		return 2;
	FILE *f = fopen(argv[1], "rb");
	if (!f)
		return 2;
	fseek(f, 0, SEEK_END);
	uint64_t sectors = (uint64_t)ftell(f) / 512;
	struct dp_disk d;
	if (dp_probe(rd, f, sectors, &d) < 0)
		return 1;
	for (int i = 0; i < d.n; i++)
		printf("%d %llu %llu %s \"%s\" %llu [%s]%s%s\n", d.p[i].num, (unsigned long long)d.p[i].first,
		       (unsigned long long)d.p[i].count, dp_fs_name(d.p[i].fs), d.p[i].label,
		       (unsigned long long)d.p[i].fs_bytes, dp_type_name(&d.p[i]), d.p[i].extra[0] ? " " : "", d.p[i].extra);
	printf("table %s%s%s\n", d.table == DP_TABLE_MBR ? "mbr" : d.table == DP_TABLE_GPT ? "gpt" : "aucune",
	       d.note[0] ? " : " : "", d.note);
	return 0;
}
