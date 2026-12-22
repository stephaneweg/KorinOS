/* bt.h - le service « bt » de btd (docs/BLUETOOTH.md) : un périphérique Bluetooth LE pour une application.
 *
 * Message de 512 octets (svclib.h) : +0 op, +8 a, +16 b, +24 c, +32 d, +40 longueur, +48 données (464).
 * Un seul propriétaire à la fois (BT_OP_CLAIM) ; STATUS est ouvert à tous ; les ops du simulateur (SIM)
 * n'existent qu'avec « btd sim ». La fin du propriétaire rend tout (annonce arrêtée, base vidée). */
#ifndef KORIN_BT_H
#define KORIN_BT_H

#define BT_OP_STATUS 1     /* -> 0 ; a état (BT_STATE_*), b connecté, c MTU ATT, d 1 : simulé ; données : texte */
#define BT_OP_CLAIM 2      /* -> 0, E_BUSY (un autre propriétaire) ; base GATT vidée, annonce arrêtée */
#define BT_OP_RELEASE 3    /* -> 0 */
#define BT_OP_SERVICE 4    /* données : UUID en texte -> poignée du service */
#define BT_OP_CHAR 5       /* a propriétés (BT_PROP_*), b capacité ; données : UUID -> poignée de la valeur */
#define BT_OP_NAME 6       /* données : nom GAP (64 octets au plus) */
#define BT_OP_VALUE 7      /* a poignée ; données : valeur (lecture) */
#define BT_OP_ADV 8        /* a octets d'annonce, b de réponse au scan, c intervalle ms ; données : les deux */
#define BT_OP_ADV_ON 9     /* a 1 : annonce, 0 : arrêt */
#define BT_OP_NOTIFY 10    /* a poignée ; données : valeur -> 0, E_AGAIN (file pleine), BT_E_NOTSUB, E_NOTCONN */
#define BT_OP_DISCONNECT 11
#define BT_OP_EVENT 12     /* a attente ms (60000 au plus) -> type d'événement, 0 : rien ; b, c ; données */
#define BT_OP_SIM 13       /* a sous-op (BT_SIM_*) ; simulateur seulement */

#define BT_STATE_OFF 0
#define BT_STATE_INIT 1
#define BT_STATE_READY 2
#define BT_STATE_ERROR 3
#define BT_STATE_NOFW 4 /* chargeur Intel sans micrologiciel : le nom attendu est dans le texte de STATUS */

/* événements (BT_OP_EVENT) */
#define BT_EV_READY 1      /* données : adresse (6 octets) ; b 1 : adresse aléatoire */
#define BT_EV_CONNECT 2    /* données : adresse du central ; b son type */
#define BT_EV_DISCONNECT 3 /* b raison HCI */
#define BT_EV_MTU 4        /* b MTU ATT */
#define BT_EV_WRITE 5      /* b poignée, c 1 : avec réponse ; données : la valeur */
#define BT_EV_MORE 0x100   /* (dans c d'un BT_EV_WRITE) la valeur continue à l'événement suivant : une valeur de plus
                            * de 464 octets (jusqu'à 512, la MTU du téléphone) vient en deux morceaux */
#define BT_EV_SUBSCRIBE 6  /* b poignée de la valeur, c CCCD */
#define BT_EV_ERROR 7      /* b code ; données : texte */
#define BT_EV_LOST 8       /* b événements perdus (le client ne lisait pas assez vite) */

/* sous-op du simulateur : le central joué par un essai */
#define BT_SIM_CONNECT 1     /* -> 0, -1 si pas d'annonce */
#define BT_SIM_DISCONNECT 2  /* b raison */
#define BT_SIM_SEND 3        /* b canal L2CAP ; données : PDU */
#define BT_SIM_RECV 4        /* -> octets (b canal), -1 : rien */
#define BT_SIM_ADV 5         /* -> 1 si l'annonce est en cours ; données : annonce puis réponse (b, c longueurs) */

#define BT_E_NOTSUB -13 /* le central ne s'est pas abonné */

#endif
