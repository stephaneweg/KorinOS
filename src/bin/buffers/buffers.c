/* buffers - les tampons partagés du noyau (SYS_BUF_*, docs/ABI.md 0x01 à 0x05) : une table de tout le
 * système, d'où viennent les fenêtres, les transferts des fichiers et du réseau, le son et la mémoire du GPU.
 * Pleine, plus aucune application ne peut ouvrir de fenêtre, même s'il reste de la mémoire.
 *	buffers                 combien de process et de threads, qui a créé les tampons, qui s'en sert
 *	buffers hold N [S]      (essai) en prend N de 4 Ko, les garde S secondes (10), puis les rend
 *	buffers launch N PROG   (essai) lance N fois PROG, compte 15 s après ceux qui tournent encore
 *	buffers low             (essai) le numéro que reçoit un tampon BUF_LOW (< 128 : Jet le range sur 7 bits) */
#include "korinrt.h"

#define SCAN 8192	/* numéros regardés (le noyau refuse ceux qu'il n'a pas) */
#define OWNERS 256
#define BUF_LOW_FLAG (1L << 62)

static struct {
	long pid, n, bytes;
} own[OWNERS];
static int nown;
static short held[SCAN];

static long hold(long want, long secs)
{
	long n = 0, r = 0;
	while (n < want && n < SCAN) {
		r = korin_sys1(SYS_BUF_CREATE, 4096);
		if (r < 0)
			break;
		*(volatile u32 *)(0x6800000000ull + ((u64)r << 26)) = 0x4B4F0000u + (u32)n; /* (bien projeté) */
		held[n++] = (short)r;
	}
	printf("%ld tampons pris", n);
	if (n)
		printf(", numeros %d a %d", held[0], held[n - 1]);
	if (r < 0)
		printf(", puis refus (%ld)", r);
	printf("\n");
	out_flush();
	long bad = 0;
	for (long i = 0; i < n; i++)
		bad += *(volatile u32 *)(0x6800000000ull + ((u64)held[i] << 26)) != 0x4B4F0000u + (u32)i;
	sys_sleep(secs * 1000);
	for (long i = 0; i < n; i++)
		bad += korin_sys1(SYS_BUF_FREE, held[i]) != 0;
	printf("rendus, %ld erreur(s)\n", bad);
	return bad != 0;
}

static long launch(long want, const char *path)
{
	static long pid[SCAN];
	long n = 0, alive = 0;
	u8 e[64];
	while (n < want && n < SCAN) {
		long r = ksys(SYS_SPAWN, (long)path, (long)"", 0, 0, 0, 0);
		if (r <= 0) {
			printf("lancement %ld refuse (%ld)\n", n + 1, r);
			break;
		}
		pid[n++] = r;
	}
	sys_sleep(15000);
	for (long i = 0; i < n; i++)
		alive += korin_sys2(SYS_PROC_INFO, pid[i], e) == 0;
	printf("%ld lances, %ld tournent apres 15 s\n", n, alive);
	return alive != want;
}

int main(int argc, char **argv)
{
	if (argc >= 3 && !strcmp(argv[1], "hold"))
		return (int)hold(atoi(argv[2]), argc > 3 ? atoi(argv[3]) : 10);
	if (argc == 4 && !strcmp(argv[1], "launch"))
		return (int)launch(atoi(argv[2]), argv[3]);
	if (argc == 2 && !strcmp(argv[1], "low")) {
		long r = korin_sys1(SYS_BUF_CREATE, 4096 | BUF_LOW_FLAG);
		printf("%ld\n", r);
		return r < 0 || r > 126;
	}
	if (argc > 1) {
		err_msg("usage : buffers [hold <nombre> [secondes] | launch <nombre> <programme> | low]");
		return 2;
	}
	u8 e[64];
	long from = 0, procs = 0, threads = 0;
	while (korin_sys3(SYS_PROCLIST_FROM, e, 1, from) > 0) {
		procs++;
		threads += *(u64 *)(e + 8);
		from = *(u64 *)e & 0xFFFF;
	}
	long used = 0, bytes = 0, top = -1;
	for (long n = 0; n < SCAN; n++) {
		long b[4];
		if (korin_sys2(SYS_BUF_INFO, n, b) < 0)
			continue;
		used++;
		top = n;
		bytes += b[1];
		int i = 0;
		while (i < nown && own[i].pid != b[2])
			i++;
		if (i == OWNERS)
			continue;
		if (i == nown)
			own[nown++].pid = b[2];
		own[i].n++;
		own[i].bytes += b[1];
	}
	printf("%ld process, %ld threads\n%ld tampons partages, %ld Mo, plus grand numero %ld\n", procs, threads, used,
	       bytes >> 20, top);
	for (int k = 0; k < nown; k++) {
		int m = k;
		for (int i = k; i < nown; i++)
			if (own[i].n > own[m].n)
				m = i;
		long p = own[m].pid, n = own[m].n, s = own[m].bytes;
		own[m] = own[k];
		if (korin_sys2(SYS_PROC_INFO, p, e))
			strcpy((char *)e + 24, "(fini)");
		printf("  %4ld  %6ld Ko  pid %ld %s\n", n, s >> 10, p, (char *)e + 24);
	}
	return 0;
}
