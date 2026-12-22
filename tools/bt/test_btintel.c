/* test_btintel.c - banc d'essai du chargeur Intel (src/svc/btd/btintel.c) contre un chargeur simulé.
 *
 * Le chargeur simulé suit ce que l'étude décrit (docs/etude/MUSE-GADGET.md §4.3) ; ce qu'il suppose et que
 * seul le vrai AX201 dira : le moment de l'événement 0xFF/0x06 (ici : après le fragment qui contient la
 * commande 0xFC0E), et que les Command Complete du chargeur passent par le même chemin que les autres. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "btintel.h"

static int fails, checks;
#define CHECK(c)                                                                     \
	do {                                                                         \
		checks++;                                                            \
		if (!(c)) {                                                          \
			fails++;                                                     \
			fprintf(stderr, "ÉCHEC %s:%d : %s\n", __FILE__, __LINE__, #c); \
		}                                                                    \
	} while (0)

/* -- le contrôleur simulé -- */
static struct {
	int mode; /* 0x06 chargeur, 0x23 micrologiciel */
	int tlv, limited_cce, refuse_frag, no_result, no_boot, silent;
	uint8_t q[64][260];
	int qn[64], qh, qc;
	/* ce qui a été reçu */
	uint8_t got[1 << 20];
	long got_len;
	int types[8]; /* fragments reçus par type */
	int bad, ctrl_fc09, bulk_other, max_frag;
	int last_type;
	uint32_t reset_addr;
	int resets, ddc;
} D;

static uint8_t FWBUF[16384];
static uint8_t *FW = FWBUF; /* (BT_REAL_FW : le vrai fichier) */
static long FW_LEN;
static uint8_t DDC[64];
static long DDC_LEN;
static int have_fw = 1, have_ddc = 1;
static char last_load[64];

static void ev(const uint8_t *e, int n)
{
	if (D.qc == 64)
		return;
	int i = (D.qh + D.qc) % 64;
	memcpy(D.q[i], e, (size_t)n);
	D.qn[i] = n;
	D.qc++;
}

static void cc(uint16_t op, const uint8_t *r, int n)
{
	uint8_t e[260] = {0x0E, (uint8_t)(3 + n), 1, (uint8_t)op, (uint8_t)(op >> 8)};
	memcpy(e + 5, r, (size_t)n);
	ev(e, 5 + n);
}

static int io_cmd(void *c, const uint8_t *p, int n, int bulk)
{
	(void)c;
	if (n < 3 || p[2] + 3 != n) {
		D.bad++;
		return -1;
	}
	uint16_t op = (uint16_t)(p[0] | p[1] << 8);
	const uint8_t *q = p + 3;
	int k = p[2];
	if (op == 0xFC09 && !bulk)
		D.ctrl_fc09++;
	if (op != 0xFC09 && bulk)
		D.bulk_other++;
	if (D.silent)
		return 0;
	uint8_t r[32] = {0};
	switch (op) {
	case 0xFC05:
		if (D.tlv) {
			uint8_t t[8] = {0, 0x10, 4, 0x37, 0, 0, 0};
			cc(op, t, 8);
			return 0;
		}
		r[1] = 0x37, r[2] = 0x13, r[3] = 0, r[4] = (uint8_t)D.mode, r[5] = 4;
		if (D.mode == 0x23)
			r[6] = 0x60, r[7] = 0x20, r[8] = 0x17; /* ce que dit le fichier */
		cc(op, r, 10);
		return 0;
	case 0xFC0D:
		r[4] = 0x10; /* dev_revid */
		memcpy(r + 12, "\x11\x22\x33\x44\x55\x66", 6);
		r[21] = (uint8_t)D.limited_cce;
		cc(op, r, 23);
		return 0;
	case 0xFC09: {
		if (D.mode != 0x06 || k < 2) {
			D.bad++;
			return 0;
		}
		int t = q[0];
		if (t > 7) {
			D.bad++;
			return 0;
		}
		D.types[t]++;
		if (k - 1 > D.max_frag)
			D.max_frag = k - 1;
		if (t == 0x01 && (k - 1) % 4) /* un groupe de commandes non aligné */
			D.bad++;
		/* ordre attendu : CSS (0), clé (3), signature (2), puis la charge (1) */
		static const int next[8] = {3, 1, 1, 2, 0, 0, 0, 0};
		if (D.last_type >= 0 && t != D.last_type && t != next[D.last_type])
			D.bad++;
		D.last_type = t;
		memcpy(D.got + D.got_len, q + 1, (size_t)(k - 1));
		D.got_len += k - 1;
		r[0] = (uint8_t)(D.refuse_frag && D.types[1] == 3 && t == 1 ? 0x12 : 0);
		cc(op, r, 1);
		/* fin : quand le groupe contenait la commande 0xFC0E (supposition du banc) */
		if (t == 1 && !D.no_result) {
			for (int i = 1; i + 3 <= k; i++)
				if (q[i] == 0x0E && q[i + 1] == 0xFC) {
					uint8_t e[7] = {0xFF, 5, 0x06, 0, 0x09, 0xFC, 0};
					ev(e, 7);
					break;
				}
		}
		return 0;
	}
	case 0xFC01:
		D.resets++;
		D.reset_addr = (uint32_t)(q[4] | q[5] << 8 | q[6] << 16 | (uint32_t)q[7] << 24);
		if (k != 8 || q[0] != 0 || q[1] != 1 || q[2] != 0 || q[3] != 1)
			D.bad++;
		if (!D.no_boot) {
			D.mode = 0x23;
			uint8_t e[8] = {0xFF, 6, 0x02, 0, 0, 0, 0, 0};
			ev(e, 8);
		}
		return 0; /* pas de Command Complete */
	case 0xFC8B:
		D.ddc++;
		r[0] = 0;
		cc(op, r, 1);
		return 0;
	default:
		D.bad++;
		return 0;
	}
}

static int io_event(void *c, uint8_t *b, int cap, int ms)
{
	(void)c;
	(void)ms;
	if (!D.qc)
		return 0;
	int n = D.qn[D.qh];
	if (n > cap)
		return -1;
	memcpy(b, D.q[D.qh], (size_t)n);
	D.qh = (D.qh + 1) % 64;
	D.qc--;
	return n;
}

static int io_load(void *c, const char *name, const uint8_t **d, long *n)
{
	(void)c;
	snprintf(last_load, sizeof(last_load), "%s", name);
	if (strstr(name, ".sfi") && have_fw && !strcmp(name, "ibt-19-0-4.sfi")) {
		*d = FW;
		*n = FW_LEN;
		return 0;
	}
	if (strstr(name, ".ddc") && have_ddc) {
		*d = DDC;
		*n = DDC_LEN;
		return 0;
	}
	return -2;
}

static void io_log(void *c, const char *m)
{
	(void)c;
	if (getenv("BT_VERBOSE"))
		printf("  %s\n", m);
}

static const struct btintel_io IO = {0, io_cmd, io_event, io_load, 0, io_log};

/* un .sfi synthétique : en-tête RSA (644), puis des commandes HCI groupées par 4 octets */
static void make_fw(int with_boot)
{
	long n = 0;
	for (int i = 0; i < 644; i++)
		FW[n++] = (uint8_t)(i * 13);
	srand(7);
	for (int g = 0; g < 40; g++) {
		/* une commande « d'écriture mémoire » de longueur variable, puis du remplissage */
		int plen = 20 + rand() % 200;
		FW[n++] = 0x8E, FW[n++] = 0xFC, FW[n++] = (uint8_t)plen;
		for (int i = 0; i < plen; i++)
			FW[n++] = (uint8_t)rand();
		long grp = 3 + plen;
		while (grp % 4) { /* NOP de remplissage : opcode, longueur, octets */
			int pad = (int)(4 - (grp + 3) % 4) % 4;
			FW[n++] = 0x00, FW[n++] = 0x00, FW[n++] = (uint8_t)pad;
			for (int i = 0; i < pad; i++)
				FW[n++] = 0;
			grp += 3 + pad;
		}
	}
	if (with_boot) { /* Write Boot Params : adresse, version 0x60-0x20.0x17 */
		uint8_t c[] = {0x0E, 0xFC, 9, 0x00, 0x08, 0x02, 0x00, 0x60, 0x20, 0x17, 0, 0};
		memcpy(FW + n, c, sizeof(c));
		n += sizeof(c); /* 12 : aligné */
	}
	FW_LEN = n;
	/* .ddc : deux enregistrements (longueur, identifiant 16 bits, valeur) */
	uint8_t d[] = {4, 0x01, 0x00, 0xAA, 0xBB, 3, 0x02, 0x00, 0xCC};
	memcpy(DDC, d, sizeof(d));
	DDC_LEN = sizeof(d);
}

static void reset_dev(int mode)
{
	memset(&D, 0, sizeof(D));
	D.mode = mode;
	D.last_type = -1;
	have_fw = have_ddc = 1;
}

int main(void)
{
	struct btintel_info info;
	int r;

	CHECK(btintel_known(0x8087, 0x0026));
	CHECK(!btintel_known(0x8087, 0x0032));
	CHECK(!btintel_known(0x0A12, 0x0001));

	/* démarrage à froid : chargeur, chargement complet */
	make_fw(1);
	reset_dev(0x06);
	r = btintel_setup(&IO, &info);
	CHECK(r == 0);
	CHECK(info.loaded == 1);
	CHECK(!strcmp(info.fw_name, "ibt-19-0-4.sfi"));
	CHECK(D.bad == 0 && D.ctrl_fc09 == 0 && D.bulk_other == 0);
	CHECK(D.types[0] == 1 && D.types[3] == 2 && D.types[2] == 2); /* 128 ; 256 = 252 + 4 ; idem */
	CHECK(D.max_frag <= 252);
	CHECK(D.got_len == FW_LEN - 4); /* tout, sauf les 4 octets entre la clé et la signature */
	CHECK(!memcmp(D.got, FW, 384));
	CHECK(!memcmp(D.got + 384, FW + 388, (size_t)(FW_LEN - 388)));
	CHECK(D.resets == 1 && D.reset_addr == 0x00020800);
	CHECK(info.boot_addr == 0x00020800);
	CHECK(info.fw_build_num == 0x60 && info.fw_build_ww == 0x20 && info.fw_build_yy == 0x17);
	CHECK(D.ddc == 2 && info.ddc_records == 2 && info.ddc_failed == 0);
	CHECK(info.after.fw_variant == 0x23);
	CHECK(!memcmp(info.otp_bdaddr, "\x11\x22\x33\x44\x55\x66", 6));

	/* redémarrage à chaud : déjà en marche */
	reset_dev(0x23);
	r = btintel_setup(&IO, &info);
	CHECK(r == 0 && info.loaded == 0 && D.types[1] == 0 && D.resets == 0);

	/* fichier absent : le nom attendu est rendu */
	reset_dev(0x06);
	have_fw = 0;
	r = btintel_setup(&IO, &info);
	CHECK(r == -2);
	CHECK(!strcmp(info.fw_name, "ibt-19-0-4.sfi"));
	CHECK(D.types[0] == 0);

	/* pas de .ddc : sans gravité */
	reset_dev(0x06);
	have_ddc = 0;
	r = btintel_setup(&IO, &info);
	CHECK(r == 0 && info.ddc_records == 0);

	/* format TLV (AX210…) : refusé proprement */
	reset_dev(0x06);
	D.tlv = 1;
	CHECK(btintel_setup(&IO, &info) == -95);

	/* chargeur sans accusé par fragment */
	reset_dev(0x06);
	D.limited_cce = 1;
	CHECK(btintel_setup(&IO, &info) == -95);

	/* fragment refusé */
	reset_dev(0x06);
	D.refuse_frag = 1;
	CHECK(btintel_setup(&IO, &info) == -13);

	/* pas de fin de chargement, pas de démarrage, pas de réponse */
	reset_dev(0x06);
	D.no_result = 1;
	CHECK(btintel_setup(&IO, &info) == -110);
	reset_dev(0x06);
	D.no_boot = 1;
	CHECK(btintel_setup(&IO, &info) == -110);
	reset_dev(0x06);
	D.silent = 1;
	CHECK(btintel_setup(&IO, &info) == -110);

	/* fichier sans Write Boot Params, ou tronqué */
	make_fw(0);
	reset_dev(0x06);
	CHECK(btintel_setup(&IO, &info) == -74);
	make_fw(1);
	FW_LEN -= 5;
	reset_dev(0x06);
	CHECK(btintel_setup(&IO, &info) == -74);
	FW_LEN = 100;
	reset_dev(0x06);
	CHECK(btintel_setup(&IO, &info) == -74);

	/* BT_REAL_FW=chemin : le vrai ibt-19-0-4.sfi de linux-firmware (firmware/pc/intel), envoyé tel quel au chargeur
	 * simulé : son en-tête, ses fragments, son Write Boot Params (l'adresse de démarrage) ; sans .ddc */
	const char *real = getenv("BT_REAL_FW");
	if (real && *real) {
		FILE *f = fopen(real, "rb");
		CHECK(f != 0);
		if (f) {
			static uint8_t big[1 << 20];
			long n = (long)fread(big, 1, sizeof(big), f);
			fclose(f);
			FW = big;
			FW_LEN = n;
			reset_dev(0x06);
			have_ddc = 0;
			r = btintel_setup(&IO, &info);
			CHECK(r == 0);
			CHECK(info.loaded == 1);
			CHECK(D.bad == 0 && D.ctrl_fc09 == 0 && D.bulk_other == 0);
			CHECK(D.max_frag <= 252);
			CHECK(D.got_len == FW_LEN - 4);
			CHECK(!memcmp(D.got, FW, 384) && !memcmp(D.got + 384, FW + 388, (size_t)(FW_LEN - 388)));
			CHECK(D.resets == 1 && D.reset_addr == info.boot_addr && info.boot_addr != 0);
			printf("btintel : %s, %ld octets, adresse de démarrage 0x%08x, %d fragments (CSS %d, clé %d, "
			       "signature %d, données %d)\n", real, n, (unsigned)info.boot_addr,
			       D.types[0] + D.types[1] + D.types[2] + D.types[3], D.types[0], D.types[3], D.types[2], D.types[1]);
			FW = FWBUF;
		}
	}

	printf("btintel : %d vérifications, %d échecs\n", checks, fails);
	return fails ? 1 : 0;
}
