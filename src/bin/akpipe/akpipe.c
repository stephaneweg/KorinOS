/* akpipe - le son d'AudioKit par un tube, pour un programme qui ne peut pas appeler les kits (Python : la voix de
 * MuseGadget, src/apps/musegadget/korin_audio.py) :
 *
 *	akpipe rec FRÉQUENCE [SOURCE]   capture -> PCM s16 mono à FRÉQUENCE sur la sortie standard ; SOURCE comme
 *	                                ak_rec_open : 0 le micro (par défaut), 1 la boucle de la sortie principale
 *	                                (essais sans micro : QEMU), 0x100 + n, 0x200 + n
 *	akpipe play FRÉQUENCE           PCM s16 mono à FRÉQUENCE sur l'entrée standard -> la sortie principale
 *
 * La capture d'AudioKit est en s16 stéréo 44,1 kHz : les deux voies sont moyennées, puis réduites à FRÉQUENCE par
 * moyenne de chaque fenêtre de l'entrée (assez pour la parole). La lecture laisse AudioKit convertir ; son avance
 * est courte (ak_latency 8 Ko) pour qu'un arrêt de la lecture s'entende vite. Fin : l'entrée standard fermée (play,
 * après la fin du son) ou une écriture refusée sur la sortie standard (rec : le lecteur est parti).
 * Erreurs : « akpipe : … » sur la sortie d'erreur, code 1 ; 2 : mauvais arguments. */
#include "korinrt.h"
#include "audiokit_import.h"

typedef int16_t i16;

#define IN_RATE 44100
#define BUF 16384

static u8 in[BUF] __attribute__((aligned(16)));
static i16 out[BUF / 2] __attribute__((aligned(16)));

static NORETURN void fail(const char *what, long e)
{
	err_puts("akpipe : ");
	err_puts(what);
	if (e) {
		char t[24];
		long n = 0;
		u64 v = (u64)(e < 0 ? -e : e);
		do {
			t[n++] = (char)('0' + v % 10);
			v /= 10;
		} while (v);
		err_puts(e < 0 ? " (erreur -" : " (erreur ");
		while (n)
			sys_write(2, &t[--n], 1);
		err_puts(")");
	}
	err_puts("\n");
	_exit(1);
}

static NORETURN void usage(void)
{
	err_puts("akpipe rec FRÉQUENCE [SOURCE] | akpipe play FRÉQUENCE\n");
	_exit(2);
}

static long number(const char *s)
{
	long v = 0;
	int hex = s[0] == '0' && (s[1] == 'x' || s[1] == 'X');
	if (hex)
		s += 2;
	if (!*s)
		return -1;
	for (; *s; s++) {
		int d = *s >= '0' && *s <= '9' ? *s - '0'
		        : hex && (*s | 32) >= 'a' && (*s | 32) <= 'f' ? (*s | 32) - 'a' + 10 : -1;
		if (d < 0)
			return -1;
		v = v * (hex ? 16 : 10) + d;
		if (v > 0x7FFFFFFF)
			return -1;
	}
	return v;
}

static int write_all(const void *p, u64 n)
{
	const u8 *b = p;
	while (n) {
		long w = sys_write(1, b, n);
		if (w <= 0)
			return -1;
		b += w;
		n -= (u64)w;
	}
	return 0;
}

static NORETURN void rec(long rate, long source)
{
	long r = ak_rec_open(source);
	if (r < 0)
		fail(source ? "pas de capture de cette source" : "pas de micro", r);
	i64 acc = 0;
	long count = 0, pos = 0;
	for (;;) {
		long n = ak_rec_read(r, (long)in, BUF);
		if (n <= 0) {
			sys_sleep(5);
			continue;
		}
		long k = 0;
		const i16 *s = (const i16 *)in;
		for (long i = 0; i < n / 4; i++) {
			acc += ((i64)s[2 * i] + s[2 * i + 1]) / 2;
			count++;
			pos += rate;
			if (pos >= IN_RATE) { /* une trame de sortie : la moyenne de sa fenêtre */
				pos -= IN_RATE;
				out[k++] = (i16)(acc / count);
				acc = 0;
				count = 0;
			}
		}
		if (k && write_all(out, (u64)k * 2) < 0) {
			ak_rec_close(r);
			_exit(0);
		}
	}
}

static NORETURN void play(long rate)
{
	long s = ak_open(rate, 1, 16, 0);
	if (s < 0)
		fail("pas de flux son", s);
	ak_latency(s, 8192);
	long odd = -1; /* un octet resté seul entre deux lectures */
	for (;;) {
		u8 *p = in;
		if (odd >= 0)
			*p++ = (u8)odd;
		long n = sys_read(0, p, BUF - 1);
		if (n <= 0)
			break;
		n += p - in;
		odd = n & 1 ? in[n - 1] : -1;
		if (n >= 2)
			ak_write_all(s, (long)in, n & ~1L);
	}
	ak_drain(s);
	ak_close(s);
	_exit(0);
}

int main(int argc, char **argv)
{
	if (argc < 3)
		usage();
	long rate = number(argv[2]);
	if (rate < 8000 || rate > 48000)
		usage();
	if (str_eq(argv[1], "rec")) {
		long source = argc > 3 ? number(argv[3]) : 0;
		if (source < 0)
			usage();
		rec(rate, source);
	}
	if (str_eq(argv[1], "play"))
		play(rate);
	usage();
}
