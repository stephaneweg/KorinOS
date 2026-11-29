/*
 * qmp.h -- Machines virtuelles : un petit client QMP (le protocole de commande de QEMU, en JSON, une ligne par
 * message) sur TCP 127.0.0.1 : Korin n'a pas de socket AF_UNIX nommé. POSIX seul : il s'essaie aussi sur l'hôte
 * contre un vrai QEMU (tools/vmmanager/hosttest.sh).
 *
 *   struct qmp q; qmp_init (&q);
 *   qmp_open (&q, 47000, 2000);                       connexion, bienvenue, qmp_capabilities
 *   qmp_exec (&q, "stop", 0, rep, sizeof rep, 2000, on_event, data);
 *   qmp_pump (&q, on_event, data);                    les événements arrivés (sans attendre)
 *   qmp_send (&q, "query-blockstats", 0, "bs");       une demande sans attendre : sa réponse, « id » « bs »,
 *                                                     va à q.on_reply pendant qmp_pump (ou pendant un qmp_exec)
 *   qmp_close (&q);
 */
#ifndef QMP_H
#define QMP_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* un événement de QEMU : son nom (« SHUTDOWN », « STOP », « RESUME », « POWERDOWN »...) et sa ligne JSON */
typedef void (*qmp_event_fn) (const char *name, const char *json, void *data);
/* la réponse d'une demande de qmp_send : son id, sa ligne JSON (« return » ou « error ») */
typedef void (*qmp_reply_fn) (const char *id, const char *json, void *data);

struct qmp
{
	int fd;				/* -1 : pas connecté */
	int len;			/* octets en attente dans buf */
	unsigned seq;			/* (les id des qmp_exec : « s1 », « s2 »...) */
	qmp_reply_fn on_reply;		/* les réponses des qmp_send (0 : jetées) */
	void *reply_data;
	char buf[65536];
};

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
/* une demande sans attendre sa réponse (id : 15 caractères au plus, ni « " » ni « \ ») -> 0 ; -1 : connexion perdue */
int qmp_send (struct qmp *q, const char *cmd, const char *args, const char *id);

/* la valeur texte de "key" dans une ligne JSON (la première rencontrée, à toute profondeur) -> 1 trouvée */
int qmp_json_str (const char *json, const char *key, char *out, size_t cap);
/* la valeur entière de "key" (la première rencontrée) -> 1 trouvée */
int qmp_json_num (const char *json, const char *key, long long *out);
/* l'id d'une réponse (le dernier "id" de la ligne : QEMU le met à la fin) -> 1 trouvé */
int qmp_reply_id (const char *json, char *out, size_t cap);
/* dans la réponse de query-block ou de query-blockstats : l'entrée du disque (la première dont "device" n'est ni un
 * DVD « ide?-cd? », ni une disquette « floppy* », ni un micrologiciel « pflash* »), copiée dans seg -> seg ; 0 : aucune */
const char *qmp_disk_entry (const char *json, char *seg, size_t cap);
/* l'objet de "key" retiré de la ligne (query-blockstats : « parent », dont les compteurs précèdent ceux du disque) */
void qmp_json_drop (char *json, const char *key);
/* la valeur vraie / fausse de "key" -> 1 vrai, 0 faux, -1 absente */
int qmp_json_bool (const char *json, const char *key);
/* un texte en chaîne JSON, guillemets compris -> octets */
int qmp_json_quote (const char *s, char *out, size_t cap);

#ifdef __cplusplus
}
#endif

#endif
