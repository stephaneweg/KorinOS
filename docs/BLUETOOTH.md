# Bluetooth (PC) : btd, le service « bt », btperiph

Ce que Korin sait faire en Bluetooth au 22/12/2026 : **être un périphérique Bluetooth LE** (un serveur GATT qui
annonce, accepte une connexion, reçoit des écritures et envoie des notifications), pour une application à la
fois. C'est ce qu'il faut pour l'installation d'un Muse Gadget ([MUSEGADGET.md](MUSEGADGET.md), étude
[etude/MUSE-GADGET.md](etude/MUSE-GADGET.md)). Rien d'autre : pas de rôle central (pas de scan ni de connexion
vers un appareil), pas de Bluetooth classique (BR/EDR : audio, clavier, souris), pas d'appairage ni de liaison
au niveau du lien (SMP refusé : « Pairing Not Supported »), pas de chiffrement du lien.

## Ce qui est vérifié, ce qui ne l'est pas

| | |
|---|---|
| **Vérifié (WSL, ASan + UBSan)** | l'hôte (`tools/bt/test.sh`) : initialisation du contrôleur et ses variantes (adresse aléatoire, tampons partagés, refus, contrôleur muet), annonce, découverte GATT complète, MTU, écritures (simples, sans réponse, préparées), notifications et crédits ACL, refus SMP et L2CAP, LTK, reconnexion, 40 000 PDU au hasard ; le chargeur Intel contre un chargeur simulé (fragments, ordre, adresse de démarrage, .ddc, fichier absent, TLV, refus, délais) |
| **Vérifié (QEMU PC, 22/12/2026)** | btd avec le contrôleur simulé (lancé par init2), le service « bt », btperiph, l'installation du SDK et un téléphone simulé : 18 vérifications sur 18 ([MUSEGADGET.md](MUSEGADGET.md)) |
| **Jamais essayé** | le transport USB réel (aucun contrôleur Bluetooth sous QEMU), le chargement du micrologiciel de l'AX201, la radio, un vrai téléphone |

## Les morceaux

| Fichier | Rôle |
|---|---|
| `src/svc/btd/bthost.c` | l'hôte BLE, C portable sans libc : HCI (crédits de commandes et d'ACL, délai de 5 s), L2CAP (canaux fixes ATT 4, signalisation 5, SMP 6), serveur ATT/GATT, annonce héritée |
| `src/svc/btd/btintel.c` | la mise en route des contrôleurs Intel à chargeur (AX201, AX200, 9260, 9560) : micrologiciel `ibt-*.sfi` et `.ddc` |
| `src/svc/btd/btsim.c` | un contrôleur simulé avec un central : bancs d'essai et `btd sim` |
| `src/svc/btd/btd.c` | le pilote et service : transport USB (ou simulé), service « bt » |
| `src/svc/btd/bt.h` | les ops du service « bt » |
| `src/bin/btperiph` | le même en lignes de texte pour un programme (Python…) |
| `tools/bt/` | bancs d'essai de l'hôte et du chargeur (Linux, WSL) |

L'hôte a été écrit d'après la spécification (Core 5.x) plutôt que repris : NimBLE (Apache 2.0) n'est disponible ici
que dans la copie d'Espressif, liée à FreeRTOS (essai de construction du 21/12 : en-têtes de FreeRTOS, pools,
journal ; abandonné), BTstack n'est gratuit que pour un usage non commercial, et Bumble est en Python
(dépendances lourdes). Un périphérique seul tient en environ 1 200 lignes.

## btd

`/sys/svc/btd <périphérique> <interface>` est lancé par hwmanager pour toute interface USB de classe
`e0/01/01` (`etc/drivers.txt`). Il ne sert que l'interface 0 (commandes par le point de contrôle, requête de
classe 0x20 ; événements par le point d'interruption IN ; ACL par les points bulk) ; l'interface 1 (voix,
isochrone) le relance aussi, il sort aussitôt. Un second contrôleur trouve « bt » pris et sort.

- **Fils** : un fil attend les événements (`INTR_READ` d'usbd, réponse différée) et les pose dans un anneau,
  puis réveille le fil principal (`SVC_SIGNAL`) ; le fil principal sert le service, lit l'ACL sans attendre
  (`BULK_NB`, toutes les 2 ms tant qu'une connexion est ouverte) et fait tourner l'hôte (un seul fil y entre).
- **Limite d'usbd** : `BULK_NB` n'a qu'un détenteur à la fois dans tout le système. Avec une carte réseau USB
  (usbnet) branchée, btd ne reçoit plus d'ACL (`E_BUSY`) : les écritures du téléphone n'arrivent pas. Sur le
  ZBook (Ethernet et Wi-Fi en PCIe) la question ne se pose pas ; ailleurs, il faudra un second canal sans attente
  dans usbd.
- **Intel** : pour `8087:0025`, `0026` (AX201), `0029`, `0aaa`, btd lit la version (0xFC05). Micrologiciel déjà
  en marche (Windows l'a chargé et le PC a été **redémarré**, pas éteint) : rien à faire. Chargeur : il lit
  `/lib/firmware/intel/ibt-<variante>-<rév. matérielle>-<rév. micrologiciel>.sfi` (l'AX201 du ZBook :
  `ibt-19-*-*.sfi`, le nom exact s'écrit dans le journal de btd et dans `btperiph status`), l'envoie (Secure
  Send 0xFC09 par le bulk OUT), redémarre le contrôleur (0xFC01), puis envoie le `.ddc`. Les contrôleurs au
  format de version TLV (AX210, AX211) ne sont pas pris en charge.
- **Le micrologiciel n'est pas dans Korin** : il vient de linux-firmware (`intel/ibt-*`) ; sa licence de
  redistribution n'a pas été lue. Sans lui, `btperiph status` répond `nofw fw=/lib/firmware/intel/…` ; le
  redémarrage depuis Windows reste la voie sans fichier. `tools/bt/ibtfw.sh` (jamais lancé) le télécharge.
- `/sys/svc/btd sim` : le contrôleur simulé, pour les essais ; les ops `BT_OP_SIM` (le central) n'existent
  qu'alors.

## Le service « bt »

Ops dans `src/svc/btd/bt.h`. Un seul propriétaire (`BT_OP_CLAIM`, sinon `E_BUSY`) ; sa fin (`SVC_OP_END`) rend
tout : annonce arrêtée, connexion coupée, base GATT vidée. `BT_OP_STATUS` est ouvert à tous.

La base GATT commence par GAP (nom 0x2A00, apparence 0x2A01) et GATT (0x1801, sans « Service Changed » : la base ne
change pas pendant une connexion) ; l'application ajoute ses services (`BT_OP_SERVICE`) et caractéristiques
(`BT_OP_CHAR` : propriétés, capacité ; un CCCD suit une caractéristique notify/indicate). 64 attributs, 8 Kio de
valeurs. MTU ATT offerte : 517. Les CCCD repartent à zéro à chaque connexion (pas de liaison).

Les événements (`BT_OP_EVENT`, réponse différée, attente bornée à 60 s) : prêt, connexion, déconnexion, MTU,
écriture (poignée, avec ou sans réponse, valeur), abonnement, erreur, événements perdus (file de 64).

## btperiph

`btperiph` parle le service en lignes de texte (protocole en tête de `src/bin/btperiph/btperiph.c`) : une
commande par ligne sur l'entrée standard, `ok …` ou `err NOM CODE` en réponse, et des lignes `ev …` à tout
moment après `claim`. `btperiph status` répond seul et sort :

```
$ btperiph status
ok ready connected=0 mtu=23 sim=0 addr=… manufacturer=2 owner=0
```

`nofw` au lieu de `ready` : le micrologiciel manque (voir plus haut) ; `init` : la mise en route continue ;
`error` : le contrôleur ne répond pas (journal du noyau : lignes « btd »).

## Essayer sur le ZBook (à faire par le client)

**Publié le 22/12/2026** : le système `pc` 2026.11.159 porte btd, btperiph et la ligne `usb:e0/01/01` de
`drivers.txt` (publié par `pub.py --only` : ces trois fichiers seulement, sur le `pc` .158 ; essai QEMU de bout en
bout sur ce système publié : 18 sur 18), et le paquet `musegadget` 1.0.0. Sur le ZBook : `pkg update`, puis
`pkg add musegadget` (il tire `python` et `vibe`), et les étapes 4 à 7 ci-dessous.

Sans le dépôt (essai d'un arbre construit), les fichiers se posent à la main :

1. **Construire** sur le PC de développement (WSL) : `sh tools/pc/build.sh` et `sh tools/pc/sysroot.sh` (sans
   `KORIN_TEST`), puis `MUSE_SDK=<dépôt du SDK> sh tools/musegadget/build.sh` et
   `sh tools/musegadget/sysroot.sh <dossier>`.
2. **Copier** sur une clé USB : `build/pc/sysroot/sys/svc/btd`, `build/pc/sysroot/bin/btperiph`,
   `<dossier>/lib/musegadget/`, `<dossier>/bin/musegadget`.
3. **Sur le ZBook, sous Korin** : `sudo cp` de ces fichiers vers `/sys/svc/btd`, `/bin/btperiph`,
   `/lib/musegadget/`, `/bin/musegadget` ; `pkg add python vibe` (Python et `cryptography`, `cffi`,
   `websockets`) ; ajouter à `/etc/drivers.txt` la ligne `usb:e0/01/01 = /sys/svc/btd`.
4. **Redémarrer depuis Windows** (« Redémarrer », pas « Arrêter ») vers Korin : le micrologiciel chargé par
   Windows reste en place. Sinon, poser `ibt-19-*.sfi` et `.ddc` dans `/lib/firmware/intel/` (`tools/bt/ibtfw.sh`,
   jamais lancé ; licence non lue).
5. `btperiph status` doit dire `ready` et une adresse (`nofw` : le micrologiciel manque, son nom est donné).
6. `musegadget pair` ([MUSEGADGET.md](MUSEGADGET.md)) ; sur le téléphone, une app de scan BLE (nRF Connect…)
   doit voir `MuseGadgetXXXXXX` et ses deux caractéristiques ; puis l'app Muse.
7. En cas d'échec : le journal du noyau (lignes `btd :`, `btintel :`, `bthost :`), `btperiph status`.

**Après publication de `pc`** : `etc/drivers.txt` est un fichier `config` du paquet (docs/PAQUETS.md) : il est
remplacé s'il est resté tel que le paquet l'a posé ; modifié à la main, le nouveau arrive en
`/etc/drivers.txt.new` et la ligne `usb:e0/01/01` est à recopier.
