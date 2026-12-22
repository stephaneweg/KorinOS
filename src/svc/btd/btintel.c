/* btintel.c - mise en route d'un contrôleur Bluetooth Intel à chargeur (voir btintel.h). */
#include "btintel.h"

#define CPY(d, s, n) __builtin_memcpy((d), (s), (unsigned long)(n))

#define OP_INTEL_RESET 0xFC01
#define OP_INTEL_VERSION 0xFC05
#define OP_SECURE_SEND 0xFC09
#define OP_BOOT_PARAMS 0xFC0D
#define OP_WRITE_BOOT_PARAMS 0xFC0E /* dans le fichier .sfi */
#define OP_WRITE_DDC 0xFC8B

#define CSS_LEN 128
#define PKEY_LEN 256
#define SIG_LEN 256
#define SIG_OFF (CSS_LEN + PKEY_LEN + 4) /* 388 : 4 octets (exposant) entre la clé et la signature */
#define RSA_HEADER (SIG_OFF + SIG_LEN) /* 644 : la charge commence ici */
#define FRAG_MAX 252

#define T_CMD 1000      /* réponse à une commande */
#define T_DOWNLOAD 5000 /* fin du chargement (0xFF/0x06) */
#define T_BOOT 5000     /* démarrage du micrologiciel (0xFF/0x02) */

struct st {
	const struct btintel_io *io;
	struct btintel_info *info;
	int sent_result, booted; /* événements fournisseur vus */
	int result_status;
	uint8_t ev[260];
};

static uint16_t get16(const uint8_t *p)
{
	return (uint16_t)(p[0] | p[1] << 8);
}

static void say(struct st *s, const char *m)
{
	if (s->io->log)
		s->io->log(s->io->ctx, m);
}

/* nombre décimal à la fin de d -> fin */
static char *dec(char *d, unsigned v)
{
	char t[12];
	int n = 0;
	do
		t[n++] = (char)('0' + v % 10);
	while (v /= 10);
	while (n)
		*d++ = t[--n];
	*d = 0;
	return d;
}

static char *str(char *d, const char *s)
{
	while (*s)
		*d++ = *s++;
	*d = 0;
	return d;
}

static void sayv(struct st *s, const char *what, unsigned a, unsigned b, unsigned c)
{
	char m[96], *p = str(m, what);
	p = dec(p, a);
	p = str(p, "-");
	p = dec(p, b);
	p = str(p, ".");
	dec(p, c);
	say(s, m);
}

/* événement fournisseur : on note le résultat du chargement et le démarrage */
static void vendor(struct st *s, const uint8_t *e, int n)
{
	if (n < 3)
		return;
	if (e[2] == 0x06 && n >= 3 + 4) { /* Secure Send Result : résultat, opcode, statut */
		s->sent_result = 1;
		s->result_status = e[3] | e[6];
	} else if (e[2] == 0x02) { /* Bootup */
		s->booted = 1;
	}
}

/* envoie une commande et attend son Command Complete -> longueur des paramètres de retour (statut
 * compris, en s->ev + 5), ou < 0 */
static int command(struct st *s, uint16_t op, const uint8_t *p, int n, int bulk, int want_cc)
{
	uint8_t b[3 + 255];
	b[0] = (uint8_t)op;
	b[1] = (uint8_t)(op >> 8);
	b[2] = (uint8_t)n;
	if (n)
		CPY(b + 3, p, n);
	if (s->io->cmd(s->io->ctx, b, 3 + n, bulk) < 0)
		return BTI_EIO;
	if (!want_cc)
		return 0;
	for (int tries = 0; tries < 64; tries++) {
		int k = s->io->event(s->io->ctx, s->ev, sizeof(s->ev), T_CMD);
		if (k < 0)
			return BTI_EIO;
		if (!k)
			return BTI_ETIMEDOUT;
		if (k < 2 || s->ev[1] + 2 > k)
			continue;
		if (s->ev[0] == 0xFF) {
			vendor(s, s->ev, k);
			continue;
		}
		if (s->ev[0] == 0x0E && k >= 6 && get16(s->ev + 3) == op)
			return k - 5;
		if (s->ev[0] == 0x0F && k >= 6 && get16(s->ev + 4) == op && s->ev[2])
			return BTI_EREFUSED;
	}
	return BTI_ETIMEDOUT;
}

static int read_version(struct st *s, struct btintel_version *v)
{
	uint8_t p = 0xFF;
	int k = command(s, OP_INTEL_VERSION, &p, 1, 0, 1);
	if (k < 0)
		return k;
	const uint8_t *r = s->ev + 5;
	if (k < 10 || r[1] != 0x37) /* pas le format « legacy » (TLV : AX210 et suivants) */
		return BTI_EUNSUPP;
	v->status = r[0];
	v->hw_platform = r[1];
	v->hw_variant = r[2];
	v->hw_revision = r[3];
	v->fw_variant = r[4];
	v->fw_revision = r[5];
	v->fw_build_num = r[6];
	v->fw_build_ww = r[7];
	v->fw_build_yy = r[8];
	v->fw_patch_num = r[9];
	return v->status ? BTI_EREFUSED : BTI_OK;
}

/* Secure Send : data en fragments de FRAG_MAX octets au plus, chacun précédé de son type */
static int secure_send(struct st *s, uint8_t type, const uint8_t *data, long n)
{
	uint8_t b[1 + FRAG_MAX];
	while (n > 0) {
		int k = n > FRAG_MAX ? FRAG_MAX : (int)n;
		b[0] = type;
		CPY(b + 1, data, k);
		int r = command(s, OP_SECURE_SEND, b, 1 + k, 1, 1);
		if (r < 0)
			return r;
		if (s->ev[5]) /* statut */
			return BTI_EREFUSED;
		data += k;
		n -= k;
	}
	return BTI_OK;
}

static int download(struct st *s, const uint8_t *fw, long len)
{
	if (len < RSA_HEADER + 3)
		return BTI_EBADFW;
	int r;
	if ((r = secure_send(s, 0x00, fw, CSS_LEN)) < 0 || (r = secure_send(s, 0x03, fw + CSS_LEN, PKEY_LEN)) < 0 ||
	    (r = secure_send(s, 0x02, fw + SIG_OFF, SIG_LEN)) < 0) {
		say(s, "btintel : en-tête du micrologiciel refusé");
		return r;
	}
	/* la charge : des commandes HCI à la suite ; envoyées par groupes dont la longueur est un multiple de
	 * 4 (le fichier contient des commandes de remplissage pour cela) */
	const uint8_t *p = fw + RSA_HEADER, *end = fw + len;
	long frag = 0;
	int seen_boot = 0;
	while (p + frag < end) {
		const uint8_t *c = p + frag;
		if (end - c < 3 || end - c < 3 + c[2])
			return BTI_EBADFW;
		if (get16(c) == OP_WRITE_BOOT_PARAMS && c[2] >= 7) {
			const uint8_t *q = c + 3;
			s->info->boot_addr = (uint32_t)(q[0] | q[1] << 8 | q[2] << 16 | (uint32_t)q[3] << 24);
			s->info->fw_build_num = q[4];
			s->info->fw_build_ww = q[5];
			s->info->fw_build_yy = q[6];
			seen_boot = 1;
		}
		frag += 3 + c[2];
		if (!(frag % 4)) {
			if ((r = secure_send(s, 0x01, p, frag)) < 0) {
				say(s, "btintel : micrologiciel refusé en cours d'envoi");
				return r;
			}
			p += frag;
			frag = 0;
		}
	}
	if (frag) /* reste non aligné : fichier mal formé */
		return BTI_EBADFW;
	if (!seen_boot)
		return BTI_EBADFW;
	return BTI_OK;
}

/* attend un événement fournisseur (*flag) */
static int wait_vendor(struct st *s, int *flag, int ms)
{
	for (int waited = 0; !*flag && waited < ms; waited += 100) {
		int k = s->io->event(s->io->ctx, s->ev, sizeof(s->ev), 100);
		if (k < 0)
			return BTI_EIO;
		if (k >= 2 && s->ev[0] == 0xFF && s->ev[1] + 2 <= k)
			vendor(s, s->ev, k);
	}
	return *flag ? BTI_OK : BTI_ETIMEDOUT;
}

static void ddc(struct st *s, const char *name)
{
	const uint8_t *d;
	long n;
	if (s->io->load(s->io->ctx, name, &d, &n) < 0) {
		say(s, "btintel : pas de fichier .ddc (réglages par défaut)");
		return;
	}
	long off = 0;
	while (off < n) {
		int k = d[off] + 1; /* longueur, identifiant (2), valeur */
		if (k < 3 || off + k > n)
			break;
		int r = command(s, OP_WRITE_DDC, d + off, k, 0, 1);
		s->info->ddc_records++;
		if (r < 0 || s->ev[5]) {
			s->info->ddc_failed++;
			if (r == BTI_ETIMEDOUT || r == BTI_EIO)
				break;
		}
		off += k;
	}
	if (s->io->unload)
		s->io->unload(s->io->ctx, d, n);
}

int btintel_known(uint16_t vid, uint16_t pid)
{
	if (vid != 0x8087)
		return 0;
	switch (pid) {
	case 0x0025: /* ThP (9260, 9560) */
	case 0x0026: /* HrP (AX201) */
	case 0x0029: /* CcP (AX200) */
	case 0x0AAA: /* JfP (9460, 9560 intégrés) */
		return 1;
	default:
		return 0;
	}
}

int btintel_setup(const struct btintel_io *io, struct btintel_info *info)
{
	struct st s;
	__builtin_memset(&s, 0, sizeof(s));
	__builtin_memset(info, 0, sizeof(*info));
	s.io = io;
	s.info = info;
	struct btintel_version *v = &info->before;
	int r = read_version(&s, v);
	if (r < 0) {
		say(&s, r == BTI_EUNSUPP ? "btintel : version au format TLV (non pris en charge)"
					 : "btintel : pas de réponse à la lecture de version");
		return r;
	}
	sayv(&s, "btintel : micrologiciel en place ", v->fw_build_num, v->fw_build_ww, v->fw_build_yy);
	switch (v->hw_variant) {
	case 0x11: /* JfP */
	case 0x12: /* ThP */
	case 0x13: /* HrP */
	case 0x14: /* CcP */
		break;
	default:
		say(&s, "btintel : variante matérielle non prise en charge");
		return BTI_EUNSUPP;
	}
	/* le nom du fichier : ibt-<variante>-<révision matérielle>-<révision du micrologiciel> */
	char *p = str(info->fw_name, "ibt-");
	p = dec(p, v->hw_variant);
	p = str(p, "-");
	p = dec(p, v->hw_revision);
	p = str(p, "-");
	p = dec(p, v->fw_revision);
	char *ext = p;
	if (v->fw_variant == 0x23) { /* déjà en marche (redémarrage à chaud) : on le garde */
		str(ext, ".sfi");
		say(&s, "btintel : micrologiciel déjà en marche, rien à charger");
		info->after = *v;
		return BTI_OK;
	}
	if (v->fw_variant != 0x06) {
		say(&s, "btintel : état du contrôleur inconnu (ni chargeur ni micrologiciel)");
		return BTI_EUNSUPP;
	}
	/* chargeur : paramètres de démarrage */
	r = command(&s, OP_BOOT_PARAMS, 0, 0, 0, 1);
	if (r < 0)
		return r;
	const uint8_t *bp = s.ev + 5;
	if (r < 23 || bp[0])
		return r < 23 ? BTI_EUNSUPP : BTI_EREFUSED;
	CPY(info->otp_bdaddr, bp + 12, 6);
	if (bp[21]) { /* limited_cce : le chargeur n'accuse pas chaque fragment */
		say(&s, "btintel : chargeur sans accusé par fragment (non pris en charge)");
		return BTI_EUNSUPP;
	}
	str(ext, ".sfi");
	const uint8_t *fw;
	long len;
	if (io->load(io->ctx, info->fw_name, &fw, &len) < 0) {
		char m[96];
		str(str(str(m, "btintel : micrologiciel absent : /lib/firmware/intel/"), info->fw_name), "");
		say(&s, m);
		return BTI_ENOFW;
	}
	r = download(&s, fw, len);
	if (io->unload)
		io->unload(io->ctx, fw, len);
	if (r < 0)
		return r;
	r = wait_vendor(&s, &s.sent_result, T_DOWNLOAD);
	if (r < 0) {
		say(&s, "btintel : pas de fin de chargement");
		return r;
	}
	if (s.result_status) {
		say(&s, "btintel : le contrôleur a refusé le micrologiciel");
		return BTI_EREFUSED;
	}
	/* démarrage à l'adresse du fichier ; pas de Command Complete */
	uint8_t rp[8] = {0x00, 0x01, 0x00, 0x01, (uint8_t)info->boot_addr, (uint8_t)(info->boot_addr >> 8),
			 (uint8_t)(info->boot_addr >> 16), (uint8_t)(info->boot_addr >> 24)};
	s.booted = 0;
	if (command(&s, OP_INTEL_RESET, rp, 8, 0, 0) < 0)
		return BTI_EIO;
	r = wait_vendor(&s, &s.booted, T_BOOT);
	if (r < 0) {
		say(&s, "btintel : le micrologiciel n'a pas démarré");
		return r;
	}
	info->loaded = 1;
	sayv(&s, "btintel : micrologiciel chargé ", info->fw_build_num, info->fw_build_ww, info->fw_build_yy);
	str(ext, ".ddc");
	ddc(&s, info->fw_name);
	str(ext, ".sfi");
	r = read_version(&s, &info->after);
	if (r < 0)
		return r;
	if (info->after.fw_variant != 0x23) {
		say(&s, "btintel : toujours en mode chargeur après le démarrage");
		return BTI_EUNSUPP;
	}
	return BTI_OK;
}
