/* access.c : les règles d'accès par chemin (docs/etude/MULTI-UTILISATEUR.md §2.3, étape 3). FAT32 et exFAT
 * ne gardent pas de propriétaire : les règles dépendent du chemin (externe) et de l'uid de l'appelant.
 *
 *   uid 0 (system)                         tout
 *   /tmp, /media/..., /net/...             tout le monde (propriétaire du montage : plus tard)
 *   /tmp/<uid>                             ce compte seulement (TMPDIR de libposix, E27)
 *   le dossier personnel du compte          lui (lecture, écriture)
 *   /home/public                           tout le monde
 *   le dossier personnel d'un autre compte  rien (question 3 de l'étude : 0700 proposé)
 *   /etc/shadow.ini, wifi.txt, wifi.bak, remote.txt, smbd.ini, smbfs.ini, /etc/web/certs, /var/log/auth.log
 *                                          uid 0 seulement (même en lecture)
 *   /var/keyvault, /etc/keyvault           le coffre à secrets (docs/KEYVAULT.md) : uid 0 seulement, et refusé
 *                                          même en mode « log » (rien ne les lit, le coffre seul)
 *   le reste (/bin, /apps, /sys, /etc, /var, /lib, /res, /devtools...)   lecture pour tous, écriture uid 0
 *
 * Mode (« access = » de /etc/system.ini, homes.c) : « log » (le défaut de l'étape 3) note les refus au
 * journal et laisse faire ; « enforce » refuse (E_ACCES) ; « off » ne regarde rien. */
#include "vfs.h"

#define E_ACCES -13
#define NOTES 32 /* refus déjà notés (le journal ne répète pas le même) */

static const char *const secrets[] = {"/etc/shadow.ini", "/etc/wifi.txt", "/etc/wifi.bak", "/etc/remote.txt",
				      "/etc/smbd.ini", "/etc/smbfs.ini", "/etc/web/certs",
				      "/etc/shadow.new", /* (shadow.ini en cours d'écriture par authd, puis renommé : N13) */
				      "/var/log/auth.log", "/var/log/auth.log.1", /* (le journal d'audit, E56) */ 0};
/* refusés aux autres que l'uid 0 quel que soit le mode (sauf « off ») : les fichiers du coffre */
static const char *const toujours[] = {"/var/keyvault", "/etc/keyvault", "/etc/shadow.ini",
				       "/etc/secure-mark", /* (le repère de la carte d'élévation : A5) */ 0};
/* en écriture, aux autres que l'uid 0, quel que soit le mode (sauf « off ») : les marques de session de /tmp,
 * écrites par login, Elegant et init2 (uid 0) ; lues par tous. /tmp/session.ini dit sous quel compte vont la
 * console, telnet et startup.txt : un compte qui l'écrivait y mettait l'uid 0 ou celui d'un autre (A1, E29) */
static const char *const marques[] = {"/tmp/session.ini", "/tmp/login.halt", "/tmp/login.manual",
				      /* et les comptes : qui est qui, qui peut s'élever (useradd, usermod, userdel par sudo,
				       * Réglages élevé, osinstall : tous en uid 0) ; en mode journal, un compte se donnait
				       * l'uid 0 dans users.ini, ou effaçait shadow.ini (plus de mot de passe nulle part) */
				      "/etc/users.ini", "/etc/elevate.ini",
				      /* les règles accordées (un fichier du dossier d'un compte, à un autre : homes.c) */
				      "/etc/access.ini",
				      /* ce qui décide de ce qui tourne en uid 0 ou avec les droits : le démarrage (init2,
				       * pcid, hwmanager), les services, la session, l'accès à distance, les programmes du
				       * système et les clés des paquets ; leurs écrivains sont pkg, osinstall et Réglages
				       * élevé (A1, S5, chaînes C1 et C2 sans attendre « enforce ») */
				      "/etc/init.txt", "/etc/services.txt", "/etc/services.off", "/etc/services.manual",
				      "/etc/services.deps", "/etc/preload.txt", "/etc/drivers.txt", "/etc/exec.txt",
				      "/etc/paths.txt", "/etc/session", "/etc/remote.txt", "/etc/pkg", "/etc/interpreters.ini",
				      "/sys", "/sbin", "/bin", "/lib", "/korin", "/EFI",
				      /* les paquets : ce qui est étagé (/var/pkg/stage) est installé par init2 en uid 0 au
				       * démarrage ; la base dit ce qui est installé (K1) */
				      "/var/pkg",
				      /* les apps du système : écrites par pkg (uid 0) ; celles de l'utilisateur vont dans
				       * HOME:/apps, leurs données dans HOME:/.settings/<app> (décision du 25/11/2026) ; y
				       * compris celles à qui Elegant montre les fenêtres des autres (G4) */
				      "/apps",
				      /* Jet : un script injecté dans toutes les pages, la console ; les autorités de https
				       * (une autorité ajoutée lisait tout le trafic chiffré) (J4) */
				      "/etc/web-probe.js", "/etc/web-console", "/etc/ca-bundle",
				      /* les réglages de la machine : écrits par init2 (INIT_OP_SETTING) et acpid (ACPID_OP_SET)
				       * pour le compte de la session, ou par Réglages élevé (décision du 25/11/2026) ;
				       * options.txt porte aussi les options du noyau (monitor, no_preload...) */
				      "/etc/options.txt", "/etc/system.ini", "/etc/power.ini",
				      /* (second audit, N1, 26/11/2026) les montages : lus par vfs en uid 0 au démarrage, un
				       * compte y montait un volume à lui sur /etc (users.ini, services.txt à lui) ; écrits par
				       * Fichiers élevé, osinstall et le premier démarrage */
				      "/etc/mounts.txt",
				      /* le shell de tous (lu par bash, root compris), ce que Claude Code sait de la machine */
				      "/etc/bash.bashrc", "/etc/claude-code",
				      /* /res : les compétences des agents (consignes suivies avec leurs outils), le module
				       * Widevine (chargé par cdmhost), les polices ; écrits par pkg et cdmupdate élevé */
				      "/res",
				      /* les journaux des services (auditd, webd : uid 0) */
				      "/var/log", 0};

/* le chemin commence-t-il par le dossier d (« /home » couvre « /home » et « /home/a », pas « /homex ») ?
 * Sans la casse : FAT32 et exFAT trouvent « /ETC/SHADOW.INI » comme « /etc/shadow.ini » (E24, F1) */
static int sous(const char *p, const char *d)
{
	u64 n = strlen(d);
	if (n == 1 && d[0] == '/')
		return 1;
	return nom_egal_n(p, d, n) && (p[n] == 0 || p[n] == '/');
}

/* le chemin externe tel que les règles le lisent : chaque composant sans ses points ni ses espaces de
 * fin (FAT et Windows les ignorent : « shadow.ini. ») ; un composant avec « ~ » sous /etc ou /var (un
 * nom court 8.3 de FAT, « SHADOW~1.INI ») devient « ~ », que seules les règles de l'uid 0 laissent passer */
static void normaliser(const char *p, char *o)
{
	char *d = o;
	while (*p) {
		if (*p == '/') {
			*d++ = *p++;
			continue;
		}
		char *c = d;
		int tilde = 0;
		while (*p && *p != '/') {
			tilde |= *p == '~';
			*d++ = *p++;
		}
		while (d > c && (d[-1] == '.' || d[-1] == ' '))
			d--;
		if (tilde) {
			d = c;
			*d++ = '~';
		}
	}
	*d = 0;
}

static int court_protege(const char *p)
{
	if (!(sous(p, "/etc") || sous(p, "/var")))
		return 0;
	for (; *p; p++)
		if (p[0] == '~' && (p[1] == 0 || p[1] == '/') && p[-1] == '/')
			return 1;
	return 0;
}

/* « /tmp/<nombre>[/...] » -> le nombre (l'uid du compte dont c'est le dossier temporaire) ; -1 sinon */
static long tmp_uid(const char *p)
{
	if (!sous(p, "/tmp") || p[4] != '/')
		return -1;
	const char *c = p + 5;
	long n = 0;
	int k = 0;
	while (*c >= '0' && *c <= '9' && k < 10) {
		n = n * 10 + (*c++ - '0');
		k++;
	}
	return k && (*c == 0 || *c == '/') ? n : -1;
}

/* Le bac à sable d'un compte (uid | UID_BAC : les process web de Jet, qui y entrent seuls avant de lire une page ;
 * étape 2 de docs/etude/DURCISSEMENT-N3-N5.md) : lecture de /res (polices, ICU, module Widevine), /lib (kits),
 * /apps/jet.app et /etc (hors secrets) ; lecture et écriture de /tmp/<son uid>, des données du module Widevine du
 * compte (HOME/.jet/widevine/storage : cdmhost, lancé par le process web) et de son cache de shaders
 * (HOME/.cache/mesa-bac) ; rien d'autre (ni les fichiers du compte,
 * ni /tmp, /media, /net, /home/public). Toujours appliqué, même en mode journal ou « off ». */
#define UID_BAC 0x40000000
static int deja_note(long uid, const char *p, int ecrire);
static int permis_bac(long uid, const char *p, int ecrire)
{
	long t = tmp_uid(p);
	if (t >= 0)
		return t == uid;
	const char *home = home_compte(uid & ~(long)UID_BAC);
	if (home) {
		/* ses dossiers dans celui du compte : les données de Widevine (cdmhost) et son propre cache de shaders de Mesa
		 * (pas celui des autres programmes GL du compte, qu'un process web exploité empoisonnerait ; Jet le désigne par
		 * MESA_SHADER_CACHE_DIR) */
		static const char *const siens[] = {"/.jet/widevine/storage", "/.cache/mesa-bac", 0};
		char d[PATH_MAX];
		u64 n = strlen(home);
		for (int i = 0; siens[i]; i++)
			if (n + strlen(siens[i]) < sizeof d) {
				memcpy(d, home, n);
				memcpy(d + n, siens[i], strlen(siens[i]) + 1);
				if (sous(p, d))
					return 1;
			}
	}
	if (ecrire)
		return 0;
	return sous(p, "/res") || sous(p, "/lib") || sous(p, "/apps/jet.app") || sous(p, "/etc");
}

/* V_EXEC d'un bac à sable : seulement ce que Jet lance lui-même (cdmhost, /apps/jet.app/libexec) -> 0 ou E_ACCES */
long acces_exec_bac(long pid, const char *interne)
{
	long uid = pid_uid(pid);
	if (uid <= 0 || !(uid & UID_BAC))
		return 0;
	char brut[PATH_MAX], ext[PATH_MAX];
	chemin_externe(interne, brut);
	normaliser(brut, ext);
	if (sous(ext, "/apps/jet.app"))
		return 0;
	if (!deja_note(uid, ext, 2)) {
		ak_puts("vfs : bac a sable : lancement refuse : ");
		ak_puts(ext);
		ak_puts("\n");
	}
	return E_ACCES;
}

/* uid, chemin externe, écriture ? -> 1 permis */
static int permis(long uid, const char *p, int ecrire)
{
	if (uid == 0)
		return 1;
	for (int i = 0; secrets[i]; i++)
		if (sous(p, secrets[i]))
			return 0;
	for (int i = 0; toujours[i]; i++)
		if (sous(p, toujours[i]))
			return 0;
	for (int i = 0; ecrire && marques[i]; i++)
		if (sous(p, marques[i]))
			return 0;
	if (court_protege(p))
		return 0; /* un nom court 8.3 sous /etc ou /var : peut-être un secret */
	if (uid & UID_BAC)
		return permis_bac(uid, p, ecrire);
	{
		long t = tmp_uid(p); /* (le dossier temporaire d'un compte : à lui seul, même en lecture ; un autre ne
				      * peut pas le créer d'avance ni y poser un fichier qu'il ouvrirait : D11) */
		if (t >= 0)
			return t == uid;
	}
	if (sous(p, "/tmp") || sous(p, "/media") || sous(p, "/net") || sous(p, "/home/public"))
		return 1;
	if (sous(p, "/home/system"))
		return 0; /* (le compte system : à l'uid 0) */
	/* le dossier d'un autre compte d'abord : un compte dont le dossier est /home (images de
	 * développement) ne passe pas par-dessus ceux des autres */
	if (sous(p, "/home") && home_autre(p, uid))
		return acces_accorde(p, uid, ecrire); /* (sauf un fichier accordé par /etc/access.ini : homes.c) */
	const char *mine = home_compte(uid); /* (un uid sans compte n'a pas de dossier à lui) */
	if (mine && sous(p, mine))
		return 1;
	return !ecrire;
}

/* le propriétaire d'un chemin (même découpage que permis) pour V_STATX : bits 32-55 = uid + 1, bits
 * 56-57 = genre (0 : système, lecture pour tous ; 1 : privé, dossier d'un compte ; 2 : public) ; libposix en
 * fait st_uid et st_mode. 0 : rien à dire (règles désactivées). */
u64 acces_bits(const char *interne)
{
	if (acces_mode() == ACCESS_OFF)
		return 0;
	char e[PATH_MAX], p[PATH_MAX];
	chemin_externe(interne, e);
	normaliser(e, p);
	long owner = 0;
	u64 kind = 0;
	if (tmp_uid(p) >= 0) {
		owner = tmp_uid(p);
		kind = 1;
	} else if (sous(p, "/tmp") || sous(p, "/media") || sous(p, "/net") || sous(p, "/home/public")) {
		owner = session_uid_de(); /* (pas de propriétaire : celui de la session) */
		kind = 2;
	} else if (sous(p, "/home")) {
		owner = home_proprio(p);
		kind = owner > 0 ? 1 : 0;
	}
	if (owner < 0)
		owner = 0;
	return ((u64)(owner + 1) << 32) | (kind << 56);
}

static u32 notes[NOTES];
static int note_next;

/* une seule ligne au journal par (uid, chemin, sens) récent */
static int deja_note(long uid, const char *p, int ecrire)
{
	u32 h = 2166136261u ^ (u32)uid ^ (u32)(ecrire << 31);
	for (; *p; p++)
		h = (h ^ (u8)*p) * 16777619u;
	for (int i = 0; i < NOTES; i++)
		if (notes[i] == h)
			return 1;
	notes[note_next] = h;
	note_next = (note_next + 1) % NOTES;
	return 0;
}

static void dec(long v, char *o)
{
	char t[24];
	int n = 0;
	if (v < 0) {
		*o++ = '-';
		v = -v;
	}
	do
		t[n++] = (char)('0' + v % 10);
	while ((v /= 10) && n < 23);
	while (n)
		*o++ = t[--n];
	*o = 0;
}

/* V_EXEC sous /sbin : l'uid 0 seulement (sudo) ; un refus est noté (« sudo <commande> »), E_ACCES en
 * mode enforce */
long acces_sbin(long pid, const char *interne)
{
	const char *s = sp_sbin;
	const char *p = interne;
	while (*s && (*p | 0x20) == (*s | 0x20))
		p++, s++;
	if (*s || !*p)
		return 0;
	int mode = acces_mode();
	if (mode == ACCESS_OFF || pid_uid(pid) == 0)
		return 0;
	char ext[PATH_MAX];
	chemin_externe(interne, ext);
	if (!deja_note(pid_uid(pid), ext, 2)) {
		ak_puts(mode == ACCESS_ENFORCE ? "vfs : commande systeme refusee (sudo " :
						 "vfs : commande systeme sans sudo (journal seulement) : sudo ");
		ak_puts(p);
		ak_puts(mode == ACCESS_ENFORCE ? ")\n" : "\n");
	}
	return mode == ACCESS_ENFORCE ? E_ACCES : 0;
}

/* pid, chemin interne résolu, écriture ? -> 0, ou E_ACCES (mode enforce) ; un refus est noté */
/* les listes qui valent dans tous les modes (même « off » : /etc/system.ini, que Réglages écrit sans élévation,
 * ne doit pas pouvoir tout ouvrir) : le coffre, shadow.ini, et en écriture les marques et fichiers du système */
static int critique(const char *p, int ecrire)
{
	if (tmp_uid(p) >= 0)
		return 1; /* (/tmp/<uid> : nouveau, rien n'y comptait sur l'accès des autres) */
	for (int i = 0; toujours[i]; i++)
		if (sous(p, toujours[i]))
			return 1;
	for (int i = 0; ecrire && marques[i]; i++)
		if (sous(p, marques[i]))
			return 1;
	return court_protege(p);
}

/* V_RENAME, en plus des deux acces_verifier : renommer un dossier qui contient une entrée des listes (/etc, /var,
 * /tmp, /etc/keyvault...) emportait ce qu'elles protègent sous un autre nom, où plus rien ne le protégeait
 * (« rename /etc /e », puis /e/shadow.ini) ; de même vers un tel nom. Refusé aux autres que l'uid 0 dans tous
 * les modes (sauf off) -> 0 ou E_ACCES */
static int ancetre_de(const char *p, const char *const *liste)
{
	for (int i = 0; liste[i]; i++)
		if (sous(liste[i], p))
			return 1;
	return 0;
}

long acces_renommer(long pid, const char *src, const char *dst)
{
	if (acces_mode() == ACCESS_OFF || pid_uid(pid) == 0)
		return 0;
	const char *ch[2] = {src, dst};
	for (int k = 0; k < 2; k++) {
		char brut[PATH_MAX], ext[PATH_MAX];
		chemin_externe(ch[k], brut);
		normaliser(brut, ext);
		if (ancetre_de(ext, toujours) || ancetre_de(ext, marques) || ancetre_de(ext, secrets)) {
			ak_puts("vfs : renommage refuse (contient un chemin protege) : ");
			ak_puts(ext);
			ak_puts("\n");
			return E_ACCES;
		}
	}
	return 0;
}

#ifdef __x86_64__
/* E54 (B3) : sur le PC, /boot est la partition système EFI, partagée avec Windows. On n'y écrit (même en uid 0 : pkg,
 * osinstall) que ce qui est à Korin : \korin, \EFI\Korin, et \EFI\BOOT\BOOTX64.EFI (le chargeur que le firmware
 * lance ; pkg le remplace par .new puis renommage) ; le chargeur de Windows et le reste ne bougent pas */
static int esp_permis(const char *p)
{
	if (!sous(p, "/boot"))
		return 1;
	if (sous(p, "/boot/korin") || sous(p, "/boot/EFI/Korin"))
		return 1;
	if (nom_egal_n(p, "/boot/EFI", 10) || nom_egal_n(p, "/boot/EFI/BOOT", 15)) /* (les dossiers, sur une ESP neuve) */
		return 1;
	return nom_egal_n(p, "/boot/EFI/BOOT/BOOTX64.EFI", 26); /* (et « .new » derrière) */
}
#endif

long acces_verifier(long pid, const char *interne, int ecrire)
{
	int mode = acces_mode();
	long uid = pid_uid(pid);
	char brut[PATH_MAX], ext[PATH_MAX];
#ifdef __x86_64__
	if (ecrire) {
		chemin_externe(interne, brut);
		normaliser(brut, ext);
		if (!esp_permis(ext)) {
			if (!deja_note(uid, ext, 1)) {
				ak_puts("vfs : ecriture refusee sur la partition EFI (hors de \\korin et \\EFI\\Korin) : ");
				ak_puts(ext);
				ak_puts("\n");
			}
			return E_PERM;
		}
	}
#endif
	if (uid == 0)
		return 0;
	chemin_externe(interne, brut);
	normaliser(brut, ext);
	if (mode == ACCESS_OFF && !critique(ext, ecrire) && !(uid & UID_BAC))
		return 0;
	if (permis(uid, ext, ecrire))
		return 0;
	if (uid & UID_BAC)
		mode = ACCESS_ENFORCE; /* (un bac à sable : toujours refusé) */
	for (int i = 0; toujours[i]; i++)
		if (sous(ext, toujours[i]))
			mode = ACCESS_ENFORCE; /* (le coffre : refusé même en mode journal) */
	for (int i = 0; ecrire && marques[i]; i++)
		if (sous(ext, marques[i]))
			mode = ACCESS_ENFORCE; /* (les marques de session aussi) */
	if (court_protege(ext) || tmp_uid(ext) >= 0)
		mode = ACCESS_ENFORCE; /* (un nom court 8.3 sous /etc ou /var : peut-être shadow.ini ; /tmp/<uid>) */
	if (!deja_note(uid, ext, ecrire)) {
		char n[24], nom[64];
		u64 info[8] = {0};
		nom[0] = 0;
		if (korin_sys2(SYS_PROC_INFO, pid, info) == 0) {
			memcpy(nom, &info[3], 32);
			nom[32] = 0;
		}
		ak_puts(mode == ACCESS_ENFORCE ? "vfs : acces refuse : uid " : "vfs : acces refuse (journal seulement) : uid ");
		dec(uid, n);
		ak_puts(n);
		ak_puts(", ");
		ak_puts(nom[0] ? nom : "?");
		ak_puts(" (");
		dec(pid, n);
		ak_puts(n);
		ak_puts(ecrire ? ") ecrit " : ") lit ");
		ak_puts(ext);
		ak_puts("\n");
	}
	return mode == ACCESS_ENFORCE ? E_ACCES : 0;
}
