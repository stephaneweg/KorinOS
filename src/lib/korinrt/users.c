/* users.c : les comptes de /etc/users.ini (docs/etude/MULTI-UTILISATEUR.md §2.1) pour init2 et Elegant,
 * qui lancent la session avec l'uid du compte. Le format :
 *
 *   [stephane]
 *   uid = 1000
 *   name = Stéphane
 *   home = /home/stephane
 *   groups = admin
 *
 * Le compte de la session, tant qu'il n'y a pas d'écran de connexion (étape 6) : « autologin = <nom> » de
 * /etc/system.ini, sinon le premier compte d'uid 1000 ou plus. Sans users.ini : -1 (rien ne change, tout
 * reste en uid 0 comme avant le multi-utilisateur). */
#include "korinrt.h"

#define USERS_MAX 4096

static char us_buf[USERS_MAX];

/* fichier -> son texte terminé par 0 dans us_buf, ou 0 */
static char *us_load(const char *path)
{
	long fd = sys_open(path, O_READ);
	if (fd < 0)
		return 0;
	long n = sys_read(fd, us_buf, USERS_MAX - 1);
	sys_close(fd);
	if (n <= 0)
		return 0;
	us_buf[n] = 0;
	return us_buf;
}

static int us_space(char c)
{
	return c == ' ' || c == '\t';
}

/* ligne suivante de *p (coupée en place, sans les espaces des bouts) ; 0 à la fin */
static char *us_line(char **p)
{
	char *s = *p;
	if (!*s)
		return 0;
	char *e = s;
	while (*e && *e != '\n' && *e != '\r')
		e++;
	*p = *e ? e + 1 : e;
	*e = 0;
	while (us_space(*s))
		s++;
	while (e > s && us_space(e[-1]))
		*--e = 0;
	return s;
}

/* « clé = valeur » : coupe en place ; 0 si ce n'en est pas une */
static char *us_kv(char *line, char **val)
{
	char *eq = line;
	while (*eq && *eq != '=')
		eq++;
	if (!*eq)
		return 0;
	char *v = eq + 1, *k = eq;
	*eq = 0;
	while (k > line && us_space(k[-1]))
		*--k = 0;
	while (us_space(*v))
		v++;
	*val = v;
	return line;
}

/* uid du compte « name », ou d'abord le premier d'uid >= 1000 (name = 0) ; -1 : aucun */
long user_uid(const char *name)
{
	char *p = us_load("/etc/users.ini");
	if (!p)
		return -1;
	char sec[64] = "";
	char *l;
	while ((l = us_line(&p))) {
		if (*l == '[') {
			long n = 0;
			for (l++; *l && *l != ']' && n < 63; l++)
				sec[n++] = *l;
			sec[n] = 0;
			continue;
		}
		char *v, *k = us_kv(l, &v);
		if (!k || !str_eq(k, "uid") || !sec[0])
			continue;
		long u = (long)parse_dec(v);
		if (name ? str_eq(sec, name) : u >= 1000)
			return u;
	}
	return -1;
}

static void us_copy(char *d, const char *s, long cap)
{
	long n = 0;
	while (s[n] && n < cap - 1) {
		d[n] = s[n];
		n++;
	}
	d[n] = 0;
}

/* le compte d'uid uid de users.ini : son nom (section) et son dossier (« home = ») -> 1, 0 : aucun */
static int user_info(long uid, char *name, long ncap, char *out, long cap)
{
	char *p = us_load("/etc/users.ini");
	if (out)
		out[0] = 0;
	if (name)
		name[0] = 0;
	if (!p || uid < 0)
		return 0;
	char home[160] = "", sec[64] = "";
	long cur = -2;
	char *l;
	for (;;) {
		l = us_line(&p);
		if (!l || *l == '[') { /* fin d'une section : la bonne ? */
			if (cur == uid && sec[0]) {
				if (out)
					us_copy(out, home, cap);
				if (name)
					us_copy(name, sec, ncap);
				return 1;
			}
			if (!l)
				return 0;
			cur = -2;
			home[0] = 0;
			long n = 0;
			for (l++; *l && *l != ']' && n < 63; l++)
				sec[n++] = *l;
			sec[n] = 0;
			continue;
		}
		char *v, *k = us_kv(l, &v);
		if (!k)
			continue;
		if (str_eq(k, "uid"))
			cur = (long)parse_dec(v);
		else if (str_eq(k, "home"))
			us_copy(home, v, sizeof home);
	}
}

/* le dossier personnel (« home = » de users.ini) du compte d'uid uid dans out (cap octets) -> 1, 0 : aucun */
int user_home(long uid, char *out, long cap)
{
	return user_info(uid, 0, 0, out, cap) && out[0] == '/';
}

/* le nom (la section de users.ini) du compte d'uid uid -> 1, 0 : aucun */
int user_name(long uid, char *out, long cap)
{
	return user_info(uid, out, cap, 0, 0);
}

/* spawn d'un programme de la session : avec l'uid du compte (SYS_SPAWN_AS d'AppKit, réservé à l'uid 0) ;
 * sans compte, sans uid dans le noyau (le Pi) ou appelant d'un autre uid : spawn ordinaire, l'uid du père */
long spawn_session(const char *path, const char *args)
{
	long uid = korin_sys0(SYS_GETUID) == 0 ? user_session_uid() : -1;
	if (uid > 0) {
		long r = ksys(SYS_SPAWN_AS, (long)path, (long)args, uid, 0, 0, 0);
		if (r != E_NOSYS)
			return r;
	}
	return ksys(SYS_SPAWN, (long)path, (long)args, 0, 0, 0, 0);
}

/* le prochain lancement de l'appelant (f_spawn_stdio, f_spawn...) se fera avec l'uid de la session :
 * pour un service d'uid 0 qui ouvre un shell à quelqu'un (telnetd, la console texte) */
void spawn_session_next(void)
{
	long uid = korin_sys0(SYS_GETUID) == 0 ? user_session_uid() : -1;
	if (uid > 0)
		ksys(SYS_SPAWN_AS, 0, 0, uid, 0, 0, 0);
}

/* uid du compte de la session : celui que l'écran de connexion a ouvert (/tmp/session.ini, « uid = N »),
 * sinon autologin de /etc/system.ini, sinon le premier compte ; -1 : aucun */
long user_session_uid(void)
{
	char name[64] = "";
	char *p = us_load("/tmp/session.ini");
	char *l;
	while (p && (l = us_line(&p))) {
		char *v, *k = us_kv(l, &v);
		if (k && str_eq(k, "uid")) {
			long u = (long)parse_dec(v);
			if (u > 0) /* (jamais l'uid 0 : la session est celle d'une personne) */
				return u;
			break;
		}
	}
	p = us_load("/etc/system.ini");
	while (p && (l = us_line(&p))) {
		char *v, *k = us_kv(l, &v);
		if (k && str_eq(k, "autologin")) {
			long n = 0;
			while (v[n] && n < 63) {
				name[n] = v[n];
				n++;
			}
			name[n] = 0;
		}
	}
	if (name[0]) {
		long u = user_uid(name);
		if (u >= 0)
			return u;
	}
	return user_uid(0);
}

/* ---- le repère secret (A5, E39) : trois mots tirés une fois au hasard, que la carte d'élévation et l'écran de
 * connexion montrent ; une app ne peut ni lire le fichier (vfs : uid 0 seulement, dans tous les modes) ni capturer
 * la couche sûre (Elegant : noircie dans les captures, 28/11/2026) : une fausse carte ne le connaît pas */
static const char *const sm_animals[64] = {
	"renard", "hibou", "loutre", "cerf", "lynx", "héron", "blaireau", "phoque",
	"colibri", "bison", "panda", "dauphin", "castor", "faucon", "tortue", "koala",
	"loup", "ours", "lapin", "écureuil", "hérisson", "cygne", "pélican", "flamant",
	"manchot", "morse", "baleine", "requin", "pieuvre", "méduse", "crabe", "homard",
	"zèbre", "girafe", "lion", "tigre", "léopard", "guépard", "éléphant", "rhinocéros",
	"hippopotame", "chameau", "lama", "kangourou", "wombat", "ornithorynque", "toucan", "perroquet",
	"corbeau", "pie", "moineau", "rouge-gorge", "cigogne", "grue", "aigle", "vautour",
	"salamandre", "grenouille", "lézard", "caméléon", "iguane", "scarabée", "papillon", "libellule",
};
static const char *const sm_colors[32] = {
	"bleu", "rouge", "vert", "doré", "violet", "orange", "argenté", "noir",
	"blanc", "rose", "turquoise", "brun", "gris", "jaune", "pourpre", "corail",
	"beige", "ocre", "cyan", "indigo", "olive", "kaki", "saumon", "lilas",
	"ivoire", "émeraude", "cuivré", "bordeaux", "lavande", "menthe", "ambre", "azur",
};
static const char *const sm_things[64] = {
	"lanterne", "boussole", "horloge", "ancre", "clé", "plume", "parapluie", "violon",
	"tambour", "trompette", "guitare", "piano", "théière", "bougie", "miroir", "échelle",
	"marteau", "ciseaux", "télescope", "loupe", "globe", "fusée", "voilier", "vélo",
	"train", "montgolfière", "cerf-volant", "château", "phare", "moulin", "pont", "cabane",
	"igloo", "volcan", "cascade", "glacier", "désert", "forêt", "île", "lune",
	"comète", "étoile", "nuage", "arc-en-ciel", "éclair", "flocon", "coquillage", "cristal",
	"diamant", "couronne", "sablier", "carte", "livre", "crayon", "pinceau", "tasse",
	"chapeau", "écharpe", "botte", "panier", "cerise", "ballon", "cadenas", "fanal",
};

/* un caractère du fichier <-> un rang : « a » à « p » sont les rangs 0 à 15 (le format d'avant, deux lettres) */
static const char sm_digits[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_";

static int sm_rank(char c, int n)
{
	for (int i = 0; i < n; i++)
		if (sm_digits[i] == c)
			return i;
	return -1;
}

/* le repère : un animal (64), une couleur (32) et un objet (64) : 17 bits (28/11/2026 ; avant : deux mots, 8 bits, et
 * une capture d'écran le lisait). Fichier : trois caractères de sm_digits. Un repère d'avant (deux lettres) garde ses
 * deux mots, que l'utilisateur connaît, et reçoit un objet au hasard, écrit à la première lecture par l'uid 0 (la
 * carte, l'écran de connexion). Pour en tirer un neuf : supprimer /etc/secure-mark (élevé). */
int secure_mark(const char **animal, const char **color, const char **thing)
{
	char b[16];
	long fd = sys_open("/etc/secure-mark", O_READ);
	long n = fd >= 0 ? sys_read(fd, b, sizeof b - 1) : -1;
	if (fd >= 0)
		sys_close(fd);
	int a = n >= 2 ? sm_rank(b[0], 64) : -1, c = n >= 2 ? sm_rank(b[1], 32) : -1;
	int t = n >= 3 ? sm_rank(b[2], 64) : -1;
	if (a < 0 || c < 0 || t < 0) {
		if (korin_sys0(SYS_GETUID) != 0)
			return 0;
		u8 r[3] = {0, 0, 0};
		if (korin_sys2(SYS_GETRANDOM, r, 3) != 3)
			return 0;
		if (a < 0 || c < 0) { /* (pas de repère, ou illisible : un neuf) */
			a = r[0] & 63;
			c = r[1] & 31;
		}
		t = r[2] & 63; /* (un repère d'avant : son objet) */
		b[0] = sm_digits[a];
		b[1] = sm_digits[c];
		b[2] = sm_digits[t];
		b[3] = '\n';
		fd = sys_open("/etc/secure-mark", O_WRITE | O_CREATE | O_TRUNC);
		if (fd < 0)
			return 0;
		sys_write(fd, b, 4);
		sys_close(fd);
	}
	*animal = sm_animals[a];
	*color = sm_colors[c];
	*thing = sm_things[t];
	return 1;
}
