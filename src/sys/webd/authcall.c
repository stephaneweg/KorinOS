/*
 * authcall.c -- webd : vérifier un nom et un mot de passe par authd (AUTH_WEB, src/svc/authd/authd.c) : le coffre
 * du compte n'est pas ouvert (une connexion web n'est pas une session sur la machine), les échecs sont comptés par
 * compte et par adresse du client (un inconnu qui se trompe ne ferme pas le compte à tout le web). webd tourne en
 * uid 0, seul permis. Les essais sur l'hôte remplacent ce fichier.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <armpi/syscall.h>
#include "webd.h"

#define SYS_SVC_OPEN	0x31
#define SYS_SVC_CALL	0x32
#define AUTH_WEB	14		/* (le canal est gardé : ouvert à la première connexion, rouvert s'il casse) */
#define E_ACCES_	(-13)
#define MSG_SIZE	512
#define MSG_DATA	48

static pthread_mutex_t amu = PTHREAD_MUTEX_INITIALIZER;
static long chan = -1;

int web_auth (const char *name, const char *pw, const char *addr, long *uid, char *groups, size_t gn)
{
	static unsigned char m[MSG_SIZE] __attribute__ ((aligned (16)));
	size_t nl = strlen (name), pl = strlen (pw), al = strlen (addr);
	if (nl + pl + al + 3 > MSG_SIZE - MSG_DATA)
		return -1;
	pthread_mutex_lock (&amu);
	if (chan < 0)
		chan = armpi_syscall (SYS_SVC_OPEN, (long) "auth", 2000, 0, 0, 0, 0);
	if (chan < 0) {
		pthread_mutex_unlock (&amu);
		log_msg ("connexion web : authd ne répond pas");
		return -1;
	}
	memset (m, 0, sizeof m);
	*(uint64_t *) m = AUTH_WEB;
	size_t k = MSG_DATA;
	memcpy (m + k, name, nl + 1);
	k += nl + 1;
	memcpy (m + k, pw, pl + 1);
	k += pl + 1;
	memcpy (m + k, addr, al + 1);
	k += al + 1;
	*(uint32_t *) (m + 40) = (uint32_t) (k - MSG_DATA);
	long r = armpi_syscall (SYS_SVC_CALL, chan, (long) m, 0, 0, 0, 0);
	if (r == 0) {
		*uid = (long) *(uint64_t *) (m + 8);
		m[MSG_SIZE - 1] = 0;
		snprintf (groups, gn, "%s", (const char *) m + MSG_DATA);
	} else if (r != E_ACCES_)
		chan = -1;			/* (authd relancé ? le canal rouvert la prochaine fois) */
	memset (m, 0, sizeof m);
	pthread_mutex_unlock (&amu);
	return r == 0 ? 0 : -1;
}
