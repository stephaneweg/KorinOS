/* homes.c : le dossier personnel de chaque uid, pour « HOME:/ » (docs/etude/MULTI-UTILISATEUR.md §2.4,
 * étape 3). vfs lit /etc/users.ini (« home = » de chaque compte, relu au plus toutes les 5 s) ; l'uid de
 * l'appelant vient du noyau (pid_uid). L'uid 0 (system : services, init2, Elegant) et un uid sans compte
 * prennent le dossier du compte de la session (autologin de /etc/system.ini, sinon le premier compte d'uid
 * 1000 ou plus) : un service garde ainsi le HOME: qu'il avait. Sans users.ini : « /home », comme avant. */
#include "vfs.h"

#define HOMES_MAX 16
#define HOME_LEN 128
#define RELOAD_MS 5000

static struct {
	long uid;
	char name[32];
	char home[HOME_LEN];
} homes[HOMES_MAX];
static int nhomes;
static long session_uid = -1;
static int mode_acces = ACCESS_ENFORCE; /* (E74, 28/11/2026 : refus par défaut ; « access = log » : journal seul) */
static u64 loaded_ms;
static int loaded;
static char hbuf[4096];

static int sp(char c)
{
	return c == ' ' || c == '\t' || c == '\r';
}

/* ligne suivante de *p, coupée en place, sans les espaces des bouts ; 0 à la fin */
static char *ligne(char **p)
{
	char *s = *p;
	if (!*s)
		return 0;
	char *e = s;
	while (*e && *e != '\n')
		e++;
	*p = *e ? e + 1 : e;
	*e = 0;
	while (sp(*s))
		s++;
	while (e > s && sp(e[-1]))
		*--e = 0;
	return s;
}

/* « clé = valeur » -> la clé (coupée en place), *val ; 0 sinon */
static char *cle(char *l, char **val)
{
	char *eq = l;
	while (*eq && *eq != '=')
		eq++;
	if (!*eq)
		return 0;
	char *v = eq + 1, *k = eq;
	*eq = 0;
	while (k > l && sp(k[-1]))
		*--k = 0;
	while (sp(*v))
		v++;
	*val = v;
	return l;
}

static void copie(char *d, u64 cap, const char *s)
{
	u64 n = strlen(s);
	if (n >= cap)
		n = cap - 1;
	memcpy(d, s, n);
	d[n] = 0;
}

static long dec(const char *s)
{
	long n = 0;
	while (*s >= '0' && *s <= '9')
		n = n * 10 + (*s++ - '0');
	return n;
}

/* ---- /etc/access.ini : des règles accordées (docs/etude/MULTI-UTILISATEUR.md §2.3 ; BASE-DE-DONNEES §8.3) ----
 *
 *   grant = <compte> <r|rw> <fichier>
 *
 * Un compte lit (r), ou lit et écrit (rw), UN fichier du dossier personnel d'un autre compte, et ses fichiers de travail
 * de SQLite (<fichier>-journal, -wal, -shm) : la base qu'un module web (baseweb) ouvre au compte d'un autre que son
 * publieur. Seul l'uid 0 écrit ce fichier (marques d'access.c) ; la commande /sbin/access l'écrit. Une règle n'élargit
 * que le refus « dossier d'un autre compte » : jamais /etc, /sys, /var, /tmp/<uid>, ni le bac à sable. Une ligne qui ne
 * se lit pas, ou dont le fichier n'est pas à l'intérieur du dossier d'un vrai compte, est ignorée (et notée) ; un fichier
 * trop long : aucune règle. */
#define GRANTS_MAX 32
static void a_jour(void);
#define GRANT_LEN 256
static struct {
	long uid;
	int rw;
	char path[GRANT_LEN];
} grants[GRANTS_MAX];
static int ngrants;
static char gbuf[8192];
static u64 grants_crc; /* (le contenu lu : une ligne ignorée n'est notée qu'une fois, pas toutes les 5 s) */

/* le compte dont le dossier contient p, le plus long (sans recharger : appelé pendant charger) */
static long proprio_de(const char *p, u64 *hn)
{
	long best = 0;
	u64 bn = 0;
	for (int i = 0; i < nhomes; i++) {
		const char *h = homes[i].home;
		u64 n = strlen(h);
		if (homes[i].uid <= 0 || h[0] != '/' || n < 2 || n <= bn)
			continue;
		if (nom_egal_n(p, h, n) && (p[n] == 0 || p[n] == '/')) {
			best = homes[i].uid;
			bn = n;
		}
	}
	if (hn)
		*hn = bn;
	return best;
}

/* un chemin de règle : absolu, sous /home, chaque composant non vide, ni « . » ni « .. », sans « ~ », « \ », « : », ni
 * point ou espace final (ce que normaliser d'access.c enlèverait), sans « / » final -> 1 */
static int chemin_sur(const char *p)
{
	if (!(nom_egal_n(p, "/home/", 6)) || strlen(p) >= GRANT_LEN)
		return 0;
	const char *c = p + 1;
	while (*c) {
		const char *s = c;
		while (*c && *c != '/') {
			if (*c == '~' || *c == '\\' || *c == ':' || (u8)*c < 0x20)
				return 0;
			c++;
		}
		u64 n = (u64)(c - s);
		if (!n || (n == 1 && s[0] == '.') || (n == 2 && s[0] == '.' && s[1] == '.') || s[n - 1] == '.' || s[n - 1] == ' ')
			return 0;
		if (*c == '/')
			c++;
		else
			break;
	}
	return p[strlen(p) - 1] != '/';
}

static void regle_ignoree(const char *l, const char *why, int noter)
{
	if (!noter)
		return;
	ak_puts("vfs : /etc/access.ini : regle ignoree (");
	ak_puts(why);
	ak_puts(") : ");
	ak_puts(l);
	ak_puts("\n");
}

static void charger_regles(struct volume *root)
{
	ngrants = 0;
	long n = vol_lire(root, "etc/access.ini", gbuf, sizeof gbuf - 1);
	if (n <= 0)
		return;
	u64 crc = 1469598103934665603ull;
	for (long i = 0; i < n; i++)
		crc = (crc ^ (u8)gbuf[i]) * 1099511628211ull;
	int noter = crc != grants_crc;
	grants_crc = crc;
	if (n >= (long)sizeof gbuf - 1) {
		if (noter)
			ak_puts("vfs : /etc/access.ini trop long : aucune regle\n");
		return;
	}
	gbuf[n] = 0;
	char *p = gbuf, *l;
	while ((l = ligne(&p))) {
		if (!*l || *l == '#' || *l == ';' || *l == '[')
			continue;
		char *v, *k = cle(l, &v);
		if (!k || strcmp(k, "grant")) {
			regle_ignoree(l, "pas « grant = »", noter);
			continue;
		}
		/* compte, mode, puis le chemin (le reste : il peut avoir des espaces) */
		char *acc = v;
		while (*v && !sp(*v))
			v++;
		if (!*v) {
			regle_ignoree(acc, "incomplete", noter);
			continue;
		}
		*v++ = 0;
		while (sp(*v))
			v++;
		char *mode = v;
		while (*v && !sp(*v))
			v++;
		if (!*v) {
			regle_ignoree(acc, "incomplete", noter);
			continue;
		}
		*v++ = 0;
		while (sp(*v))
			v++;
		char *path = v;
		long uid = -1;
		for (int i = 0; i < nhomes; i++)
			if (!strcmp(homes[i].name, acc))
				uid = homes[i].uid;
		int rw = !strcmp(mode, "rw") ? 1 : !strcmp(mode, "r") ? 0 : -1;
		u64 hn = 0;
		long owner = chemin_sur(path) ? proprio_de(path, &hn) : 0;
		const char *why = uid <= 0 ? "compte inconnu" : rw < 0 ? "mode : r ou rw" : !chemin_sur(path) ? "chemin"
				: owner <= 0 ? "pas dans le dossier d'un compte" : owner == uid ? "son propre dossier"
				: strlen(path) <= hn ? "le dossier entier" : nom_egal_n(path, "/home/public", 12) || nom_egal_n(path, "/home/system", 12) ? "chemin" : 0;
		if (why) {
			regle_ignoree(path, why, noter);
			continue;
		}
		if (ngrants >= GRANTS_MAX) {
			regle_ignoree(path, "trop de regles", noter);
			continue;
		}
		grants[ngrants].uid = uid;
		grants[ngrants].rw = rw;
		copie(grants[ngrants].path, GRANT_LEN, path);
		ngrants++;
	}
}

static void charger(void)
{
	struct volume *root = volume_de("root", 0);
	nhomes = 0;
	session_uid = -1;
	ngrants = 0;
	if (!root)
		return;
	long n = vol_lire(root, "etc/users.ini", hbuf, sizeof hbuf - 1);
	if (n > 0) {
		hbuf[n] = 0;
		char *p = hbuf, *l;
		int cur = -1;
		while ((l = ligne(&p))) {
			if (*l == '[') {
				cur = nhomes < HOMES_MAX ? nhomes++ : -1;
				if (cur >= 0) {
					char *e = l + 1;
					while (*e && *e != ']')
						e++;
					*e = 0;
					homes[cur].uid = -1;
					homes[cur].home[0] = 0;
					copie(homes[cur].name, sizeof homes[cur].name, l + 1);
				}
				continue;
			}
			char *v, *k = cle(l, &v);
			if (!k || cur < 0)
				continue;
			if (!strcmp(k, "uid"))
				homes[cur].uid = dec(v);
			else if (!strcmp(k, "home"))
				copie(homes[cur].home, HOME_LEN, v);
		}
	}
	char autologin[32] = "";
	mode_acces = ACCESS_ENFORCE; /* (E74 : sans clé access, les refus sont appliqués) */
	n = vol_lire(root, "etc/system.ini", hbuf, sizeof hbuf - 1);
	if (n > 0) {
		hbuf[n] = 0;
		char *p = hbuf, *l;
		while ((l = ligne(&p))) {
			char *v, *k = cle(l, &v);
			if (k && !strcmp(k, "autologin"))
				copie(autologin, sizeof autologin, v);
			else if (k && !strcmp(k, "access"))
				mode_acces = !strcmp(v, "log") ? ACCESS_LOG : !strcmp(v, "off") ? ACCESS_OFF : ACCESS_ENFORCE;
		}
	}
	for (int i = 0; i < nhomes && session_uid < 0; i++)
		if (autologin[0] && !strcmp(homes[i].name, autologin))
			session_uid = homes[i].uid;
	for (int i = 0; i < nhomes && session_uid < 0; i++)
		if (homes[i].uid >= 1000)
			session_uid = homes[i].uid;
	charger_regles(root); /* (après les comptes : leurs noms et leurs dossiers) */
}

/* une règle d'access.ini permet-elle à uid ce chemin externe (normalisé), dans le dossier d'un autre compte ? Le
 * fichier lui-même, ou ses fichiers de travail de SQLite -> 1 */
int acces_accorde(const char *p, long uid, int ecrire)
{
	a_jour();
	static const char *const suf[] = {"", "-journal", "-wal", "-shm", 0};
	u64 lp = strlen(p);
	for (int i = 0; i < ngrants; i++) {
		if (grants[i].uid != uid || (ecrire && !grants[i].rw))
			continue;
		u64 n = strlen(grants[i].path);
		if (lp < n || !nom_egal_n(p, grants[i].path, n))
			continue;
		for (int k = 0; suf[k]; k++)
			if (lp == n + strlen(suf[k]) && nom_egal_n(p + n, suf[k], strlen(suf[k]) + 1))
				return 1;
	}
	return 0;
}

/* a et b égaux sur n octets, sans la casse ASCII (FAT32, exFAT) */
int nom_egal_n(const char *a, const char *b, u64 n)
{
	for (u64 i = 0; i < n; i++) {
		char x = a[i] >= 'A' && a[i] <= 'Z' ? a[i] + 32 : a[i];
		char y = b[i] >= 'A' && b[i] <= 'Z' ? b[i] + 32 : b[i];
		if (x != y)
			return 0;
		if (!x)
			return 1;
	}
	return 1;
}

static const char *home_de(long uid)
{
	for (int i = 0; i < nhomes; i++)
		if (homes[i].uid == uid && homes[i].home[0] == '/')
			return homes[i].home;
	return 0;
}

static void a_jour(void)
{
	u64 now = korin_sys0(SYS_TIME_MS);
	if (!loaded || now - loaded_ms > RELOAD_MS) {
		charger();
		loaded = 1;
		loaded_ms = now;
	}
}

/* « access = » de /etc/system.ini : ACCESS_ENFORCE (défaut depuis E74), ACCESS_LOG, ACCESS_OFF */
int acces_mode(void)
{
	a_jour();
	return mode_acces;
}

/* le chemin externe est-il dans le dossier personnel d'un autre compte que uid ? */
int home_autre(const char *p, long uid)
{
	a_jour();
	for (int i = 0; i < nhomes; i++) {
		const char *h = homes[i].home;
		u64 n = strlen(h);
		if (homes[i].uid == uid || homes[i].uid <= 0 || h[0] != '/' || n < 2)
			continue; /* (system, et un « / » qui couvrirait tout) */
		if (nom_egal_n(p, h, n) && (p[n] == 0 || p[n] == '/'))
			return 1;
	}
	return 0;
}

/* le compte dont le dossier personnel contient p (le plus long), 0 : aucun */
long home_proprio(const char *p)
{
	a_jour();
	long best = 0;
	u64 bn = 0;
	for (int i = 0; i < nhomes; i++) {
		const char *h = homes[i].home;
		u64 n = strlen(h);
		if (homes[i].uid <= 0 || h[0] != '/' || n < 2 || n <= bn)
			continue;
		if (nom_egal_n(p, h, n) && (p[n] == 0 || p[n] == '/')) {
			best = homes[i].uid;
			bn = n;
		}
	}
	return best;
}

/* l'uid du compte de la session (autologin, sinon le premier), 0 : aucun */
long session_uid_de(void)
{
	a_jour();
	return session_uid > 0 ? session_uid : 0;
}

/* uid -> le dossier de son compte (règles d'accès), 0 : pas de compte (ni l'uid 0, ni un uid inconnu) */
const char *home_compte(long uid)
{
	a_jour();
	return uid > 0 ? home_de(uid) : 0;
}

/* uid -> son dossier personnel, chemin externe (« /home », « /home/stephane ») */
const char *home_externe(long uid)
{
	a_jour();
	const char *h = uid > 0 ? home_de(uid) : 0;
	if (!h && session_uid >= 0)
		h = home_de(session_uid);
	return h ? h : "/home";
}
