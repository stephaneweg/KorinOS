/* pathtest.c : resoudre (path.c) essayé sous Linux : les alias et les points de montage, dont un volume monté dans
 * le dossier du compte (HOME:/GDrive/perso, 23/12/2026). Construit et lancé par run.sh. */
#include "../path.c"

int printf(const char *f, ...);

/* le runtime de Korin (korinrt), pas celui de l'hôte : ses fonctions, cachées, sont à définir ici */
u64 strlen(const char *s) { u64 n = 0; while (s[n]) n++; return n; }
void *memcpy(void *d, const void *s, u64 n) { for (u64 i = 0; i < n; i++) ((u8 *)d)[i] = ((const u8 *)s)[i]; return d; }
char *str_cat(char *d, const char *s) { while ((*d = *s++)) d++; return d; }

static const char *foyer = "/home/a";
const char *home_externe(long uid) { return uid == 1001 ? "/home/b" : foyer; }
int nom_egal_n(const char *a, const char *b, u64 n) /* (comme homes.c) */
{
	for (; n; n--, a++, b++) {
		char x = *a >= 'A' && *a <= 'Z' ? *a + 32 : *a, y = *b >= 'A' && *b <= 'Z' ? *b + 32 : *b;
		if (x != y)
			return 0;
	}
	return 1;
}
long pid_uid(long pid) { return pid; } /* (ici, pid = uid) */
static struct pr fiche = {.pid = 1000};
struct pr *pid_find(long pid) { return pid == 1000 ? &fiche : 0; }

static int fails;
static void essai(long pid, const char *p, long r, const char *attendu)
{
	char out[PATH_MAX] = "";
	long k = resoudre(pid, p, out);
	int ok = k == r && (r || !strcmp(out, attendu));
	fails += !ok;
	printf("%s %s -> %ld %s\n", ok ? "ok    " : "ECHEC ", p, k, out);
}

int main(int argc, char **argv)
{
	point_ajouter("/", "/root");
	point_ajouter("/tmp", "/ram0");
	point_ajouter("/home/a/GDrive/perso", "/perso");
	essai(1000, "/home/a/GDrive/perso", 0, "/perso");
	essai(1000, "/home/a/GDrive/perso/Photos", 0, "/perso/Photos");
	essai(1000, "HOME:/GDrive/perso", 0, "/perso");
	essai(1000, "home:/GDrive/perso/Photos", 0, "/perso/Photos");
	/* une autre casse que le point de montage */
	essai(1000, "/home/a/gdrive/perso", 0, "/perso");
	essai(1000, "HOME:/gdrive/PERSO/Photos", 0, "/perso/Photos");
	essai(1000, "/home/a/gdrive/drives.ini", 0, "/root/home/a/gdrive/drives.ini");
	essai(1000, "/home/a/gdrive/personnel", 0, "/root/home/a/gdrive/personnel");
	essai(1000, "/TMP/Fichier.TXT", 0, "/ram0/Fichier.TXT");
	essai(1001, "HOME:/GDrive/perso", 0, "/root/home/b/GDrive/perso"); /* (un autre compte : pas ce Drive) */
	essai(1000, "HOME:/GDrive/personnel", 0, "/root/home/a/GDrive/personnel");
	essai(1000, "HOME:/GDrive", 0, "/root/home/a/GDrive");
	essai(1000, "HOME:/", 0, "/root/home/a");
	essai(1000, "HOME:", 0, "/root/home/a");
	essai(1000, "HOME:/../b/x", 0, "/root/home/b/x");
	essai(1000, "HOME:/../../tmp/x", 0, "/ram0/x");
	essai(1000, "PUBLIC:/x", 0, "/root/home/public/x");
	essai(1000, "SD0:/x", E_NOENT, 0);
	/* le dossier courant, vu de l'intérieur du Drive */
	strcpy(fiche.dir, "/perso/Photos");
	essai(1000, "..", 0, "/perso");
	essai(1000, "../..", 0, "/root/home/a/GDrive");
	/* et depuis le dossier du compte */
	strcpy(fiche.dir, "/root/home/a");
	essai(1000, "GDrive/perso", 0, "/perso");
	foyer = "/home"; /* sans comptes */
	essai(1000, "HOME:/a/GDrive/perso", 0, "/perso");
	foyer = "HOME:/x"; /* users.ini mal écrit : une erreur, pas une boucle */
	essai(1000, "HOME:/a", E_NOENT, 0);
	foyer = "/home";
	char l[PATH_MAX + 8] = "HOME:/";
	for (int i = 6; i < PATH_MAX + 7; i++)
		l[i] = 'x';
	essai(1000, l, E_INVAL, 0);
	printf("%d échec(s)\n", fails);
	return fails != 0;
}
