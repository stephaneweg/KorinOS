/* access - les règles accordées de /etc/access.ini (docs/etude/MULTI-UTILISATEUR.md §2.3 ; BASE-DE-DONNEES.md §8.3 ;
 * sudo access ...). vfs les lit (src/svc/vfs/homes.c) : un compte lit, ou lit et écrit, UN fichier du dossier personnel
 * d'un autre compte (et ses fichiers de travail de SQLite : -journal, -wal, -shm). Base l'écrit, élevée, quand une base
 * est publiée sur le web au compte d'un autre que son propriétaire.
 *
 *   access list
 *   access grant COMPTE r|rw FICHIER       (le même compte et le même fichier : le mode remplacé)
 *   access revoke COMPTE FICHIER
 *
 * Refusé ici comme vfs l'ignorerait : un compte inconnu, un chemin hors du dossier d'un autre compte, le dossier
 * entier, « . », « .. », « ~ ». */
#include "../useradd/usersfile.h"

#define AC_PATH "/etc/access.ini"
#define AC_MAX 8192
static char ac_buf[AC_MAX];
static u64 ac_len;
static const char HEADER[] =
	"# /etc/access.ini : des fichiers du dossier d'un compte accordes a un autre (vfs, homes.c) ;\n"
	"# ecrit par « sudo access grant|revoke » (Base, Publier cette base). Une regle par ligne :\n"
	"#   grant = <compte> <r|rw> <fichier>\n";

static void out(const char *s) { uf_out(s); }

static int sp(char c) { return c == ' ' || c == '\t' || c == '\r'; }

/* même règle que vfs (chemin_sur) : absolu sous /home, composants non vides, ni . ni .., sans ~ \ :, sans point ni
 * espace final, sans / final */
static int path_ok(const char *p)
{
	u64 n = (u64)str_len(p);
	if (n < 7 || n >= 256 || memcmp(p, "/home/", 6) || p[n - 1] == '/')
		return 0;
	const char *c = p + 1;
	while (*c) {
		const char *s = c;
		while (*c && *c != '/') {
			if (*c == '~' || *c == '\\' || *c == ':' || (u8)*c < 0x20)
				return 0;
			c++;
		}
		u64 k = (u64)(c - s);
		if (!k || (k == 1 && s[0] == '.') || (k == 2 && s[0] == '.' && s[1] == '.') || s[k - 1] == '.' || s[k - 1] == ' ')
			return 0;
		if (*c == '/')
			c++;
	}
	return 1;
}

static int lower_eq_n(const char *a, const char *b, u64 n)
{
	for (u64 i = 0; i < n; i++) {
		char x = a[i] >= 'A' && a[i] <= 'Z' ? a[i] + 32 : a[i], y = b[i] >= 'A' && b[i] <= 'Z' ? b[i] + 32 : b[i];
		if (x != y)
			return 0;
	}
	return 1;
}

/* le compte de users.ini dont le dossier contient p (le plus long) -> son nom dans owner, la longueur de son dossier */
static u64 owner_of(const char *p, char *owner)
{
	u64 best = 0;
	owner[0] = 0;
	for (u64 i = 0; i < uf_len;) {
		u64 l = i;
		while (i < uf_len && uf_buf[i] != '\n')
			i++;
		if (i < uf_len)
			i++;
		const char *s = uf_buf + l;
		while (*s == ' ' || *s == '\t')
			s++;
		if (*s != '[')
			continue;
		char name[32];
		u64 k = 0;
		s++;
		while (s[k] && s[k] != ']' && s[k] != '\n' && k < 31) {
			name[k] = s[k];
			k++;
		}
		name[k] = 0;
		char home[160], uid[16];
		if (!uf_get(name, "home", home, sizeof home) || !uf_get(name, "uid", uid, sizeof uid) || parse_dec(uid) == 0)
			continue;
		u64 n = (u64)str_len(home);
		if (home[0] != '/' || n < 2 || n <= best || !lower_eq_n(p, home, n) || (p[n] && p[n] != '/'))
			continue;
		best = n;
		str_cat(owner, name);
	}
	return best;
}

static void ac_load(void)
{
	ac_len = 0;
	ac_buf[0] = 0;
	long fd = sys_open(AC_PATH, O_READ);
	if (fd < 0)
		return;
	long n = sys_read(fd, ac_buf, AC_MAX - 1);
	sys_close(fd);
	if (n > 0)
		ac_len = (u64)n;
	ac_buf[ac_len] = 0;
}

/* la ligne [l, e) est-elle « grant = acc <mode> path » ? -> 1 */
static int is_rule(u64 l, u64 e, const char *acc, const char *path)
{
	const char *s = ac_buf + l, *end = ac_buf + e;
	while (s < end && sp(*s))
		s++;
	if (end - s < 5 || memcmp(s, "grant", 5))
		return 0;
	s += 5;
	while (s < end && (sp(*s) || *s == '='))
		s++;
	u64 a = (u64)str_len(acc);
	if ((u64)(end - s) <= a || memcmp(s, acc, a) || !sp(s[a]))
		return 0;
	s += a;
	while (s < end && sp(*s))
		s++;
	while (s < end && !sp(*s))
		s++;			/* (le mode) */
	while (s < end && sp(*s))
		s++;
	while (end > s && (sp(end[-1]) || end[-1] == '\n'))
		end--;
	u64 n = (u64)str_len(path);
	return (u64)(end - s) == n && lower_eq_n(s, path, n);
}

/* retire les règles de acc pour path -> combien */
static int ac_remove(const char *acc, const char *path)
{
	int k = 0;
	for (u64 i = 0; i < ac_len;) {
		u64 l = i;
		while (i < ac_len && ac_buf[i] != '\n')
			i++;
		if (i < ac_len)
			i++;
		if (is_rule(l, i, acc, path)) {
			memmove(ac_buf + l, ac_buf + i, ac_len - i + 1);
			ac_len -= i - l;
			i = l;
			k++;
		}
	}
	return k;
}

static long ac_save(void)
{
	long fd = sys_open(AC_PATH, O_WRITE | O_CREATE | O_TRUNC);
	if (fd < 0)
		return fd;
	long r = sys_write(fd, ac_buf, ac_len);
	sys_close(fd);
	return r < 0 ? r : 0;
}

static int usage(void)
{
	out("usage : access list\n"
	    "        access grant COMPTE r|rw FICHIER\n"
	    "        access revoke COMPTE FICHIER\n");
	return 1;
}

int main(int argc, char **argv)
{
	if (argc < 2)
		return usage();
	if (str_eq(argv[1], "list")) {
		ac_load();
		int any = 0;
		for (u64 i = 0; i < ac_len;) {
			u64 l = i;
			while (i < ac_len && ac_buf[i] != '\n')
				i++;
			if (i < ac_len)
				i++;
			const char *s = ac_buf + l;
			while (sp(*s))
				s++;
			if (!memcmp(s, "grant", 5)) {
				sys_write(1, ac_buf + l, i - l);
				any = 1;
			}
		}
		if (!any)
			out("(aucune regle)\n");
		return 0;
	}
	int grant = str_eq(argv[1], "grant");
	if (!(grant && argc == 5) && !(str_eq(argv[1], "revoke") && argc == 4))
		return usage();
	if (uf_need_root("access"))
		return 1;
	const char *acc = argv[2], *mode = grant ? argv[3] : "", *path = argv[grant ? 4 : 3];
	uf_load();
	u64 b, e;
	if (!uf_name_ok(acc) || !uf_section(acc, &b, &e)) {
		out("access : pas de compte ");
		out(acc);
		out("\n");
		return 1;
	}
	if (grant && !str_eq(mode, "r") && !str_eq(mode, "rw"))
		return usage();
	char owner[32];
	u64 hn = path_ok(path) ? owner_of(path, owner) : 0;
	if (!hn || (u64)str_len(path) <= hn || str_eq(owner, acc) || !memcmp(path, "/home/public", 12) || !memcmp(path, "/home/system", 12)) {
		out("access : le fichier doit etre dans le dossier d'un autre compte (un fichier, pas le dossier entier) : ");
		out(path);
		out("\n");
		return 1;
	}
	ac_load();
	int removed = ac_remove(acc, path);
	if (grant) {
		char line[400]; /* (str_cat copie en d et rend la fin, comme stpcpy) */
		str_cat(str_cat(str_cat(str_cat(str_cat(str_cat(str_cat(line, "grant = "), acc), " "), mode), " "), path), "\n");
		u64 n = (u64)str_len(line);
		if (!ac_len) {
			u64 h = (u64)str_len(HEADER);
			memcpy(ac_buf, HEADER, h);
			ac_len = h;
		}
		if (ac_buf[ac_len - 1] != '\n')
			ac_buf[ac_len++] = '\n';
		if (ac_len + n >= AC_MAX - 1) {
			out("access : /etc/access.ini est plein\n");
			return 1;
		}
		memcpy(ac_buf + ac_len, line, n + 1);
		ac_len += n;
	} else if (!removed) {
		out("access : pas de regle pour ce compte et ce fichier\n");
		return 0;
	}
	if (ac_save() < 0) {
		out("access : /etc/access.ini ne peut pas etre ecrit\n");
		return 1;
	}
	out(grant ? "Accorde : " : "Retire : ");
	out(acc);
	out(grant ? (str_eq(mode, "rw") ? " (lecture, ecriture) " : " (lecture) ") : " ");
	out(path);
	out("\n");
	return 0;
}
