/*
 * qmp.h -- Machines virtuelles : un petit client QMP (le protocole de commande de QEMU, en JSON, une ligne par
 * message) sur TCP 127.0.0.1 : Korin n'a pas de socket AF_UNIX nommé. POSIX seul : il s'essaie aussi sur l'hôte
 * contre un vrai QEMU (tools/vmmanager/hosttest.sh).
 *
 *   struct qmp q; qmp_init (&q);
 *   qmp_open (&q, 47000, 2000);                       connexion, bienvenue, qmp_capabilities
 *   qmp_exec (&q, "stop", 0, rep, sizeof rep, 2000, on_event, data);
 *   qmp_pump (&q, on_event, data);                    les événements arrivés (sans attendre)
 *   qmp_close (&q);
 */
#ifndef QMP_H
#define QMP_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

struct qmp
{
	int fd;				/* -1 : pas connecté */
	int len;			/* octets en attente dans buf */
	char buf[16384];
};

/* un événement de QEMU : son nom (« SHUTDOWN », « STOP », « RESUME », « POWERDOWN »...) et sa ligne JSON */
typedef void (*qmp_event_fn) (const char *name, const char *json, void *data);

void qmp_init (struct qmp *q);
/* -> 0 : prêt (mode commande) ; -1 : refusé, pas de réponse, ou pas QMP */
int qmp_open (struct qmp *q, int port, int timeout_ms);
void qmp_close (struct qmp *q);
static inline int qmp_ready (const struct qmp *q) { return q->fd >= 0; }
/* une commande : {"execute": cmd[, "arguments": args]} ; args est un objet JSON déjà écrit, ou 0. Les événements lus
 * en attendant la réponse vont à fn. -> 0 : « return » (reply : la ligne) ; 1 : « error » (reply : sa « desc ») ;
 * -1 : la connexion est perdue ou rien n'est venu à temps (elle est fermée) */
int qmp_exec (struct qmp *q, const char *cmd, const char *args, char *reply, size_t cap, int timeout_ms,
	      qmp_event_fn fn, void *data);
/* les messages arrivés, sans attendre -> nombre d'événements ; -1 : connexion fermée (par QEMU qui s'arrête) */
int qmp_pump (struct qmp *q, qmp_event_fn fn, void *data);

/* la valeur texte de "key" dans une ligne JSON (la première rencontrée, à toute profondeur) -> 1 trouvée */
int qmp_json_str (const char *json, const char *key, char *out, size_t cap);
/* la valeur vraie / fausse de "key" -> 1 vrai, 0 faux, -1 absente */
int qmp_json_bool (const char *json, const char *key);
/* un texte en chaîne JSON, guillemets compris -> octets */
int qmp_json_quote (const char *s, char *out, size_t cap);

#ifdef __cplusplus
}
#endif

#endif
