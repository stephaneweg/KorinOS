# Bluetooth (PC) : le paquet bluetooth, btd, le service « bt », btdev

Le paquet **`bluetooth`** (PC, depuis le 22/12/2026) porte tout : `/sys/svc/btd`, `/bin/btdev`, sa ligne de pilote
`/etc/drivers.d/bluetooth.txt` et le micrologiciel de l'AX201 (`/lib/firmware/intel/ibt-19-0-4.sfi`, avec
`LICENCE.ibt-firmware` et `SOURCE.txt`). Il demande `pc >= 2026.11.160` : le `hwmanager` qui lit
`/etc/drivers.d`. Le système `pc` n'a plus rien de Bluetooth (`btperiph`, l'ancien nom de `btdev`, et la ligne de
`drivers.txt` étaient dans `pc` 2026.11.159).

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
| **Vérifié (QEMU PC, 22/12/2026)** | btd avec le contrôleur simulé (lancé par init2), le service « bt », btdev, l'installation du SDK et un téléphone simulé : 18 vérifications sur 18 ([MUSEGADGET.md](MUSEGADGET.md)) |
| **Vérifié (QEMU PC, mise à jour)** | `tools/bt/update_test.py` (22/12/2026) : un PC en `pc` 2026.11.159 avec `musegadget` 1.0.0, un dépôt local des paquets publiés ensuite (mêmes empreintes), `pkg update -a`, redémarrages : `pc` .160, `bluetooth` 1.0.0, `musegadget` 1.0.1 ; btd gardé, btdev et le micrologiciel posés, btperiph et la ligne de `drivers.txt` retirés, hwmanager lit `drivers.d`. `btdev status` y répond « pas de service bt » : QEMU n'a pas de contrôleur, l'essai montre le passage des paquets, pas btd sur un AX201 |
| **Vérifié (WSL, micrologiciel réel)** | `BT_REAL_FW=…/ibt-19-0-4.sfi` dans `tools/bt/test_btintel.c` : le vrai fichier contre le chargeur simulé (3 238 fragments, adresse de démarrage 0x00024800) |
| **Corrigé le 23/12/2026** | une écriture de plus de 464 octets (l'app Muse écrit des morceaux à sa MTU, jusqu'à 512) était coupée entre btd et btdev : la commande d'installation (`provision_v2`, ≈ 1,4 Ko) arrivait abîmée (« invalid command JSON »). btd la passe désormais en deux événements (`BT_EV_MORE`, `bt.h`) et btdev les recolle (paquet `bluetooth` 1.0.1, publié le 23/12/2026 ; sur le ZBook : `sudo pkg update bluetooth`, redémarrer) ; `phone_sim.py` envoie une commande de 1 400 octets en morceaux de 512 (écritures longues) : reçue sous QEMU |
| **Jamais essayé** | le transport USB réel (aucun contrôleur Bluetooth sous QEMU), le chargement du micrologiciel de l'AX201, la radio, un vrai téléphone |

## Les morceaux

| Fichier | Rôle |
|---|---|
| `src/svc/btd/bthost.c` | l'hôte BLE, C portable sans libc : HCI (crédits de commandes et d'ACL, délai de 5 s), L2CAP (canaux fixes ATT 4, signalisation 5, SMP 6), serveur ATT/GATT, annonce héritée |
| `src/svc/btd/btintel.c` | la mise en route des contrôleurs Intel à chargeur (AX201, AX200, 9260, 9560) : micrologiciel `ibt-*.sfi` et `.ddc` |
| `src/svc/btd/btsim.c` | un contrôleur simulé avec un central : bancs d'essai et `btd sim` |
| `src/svc/btd/btd.c` | le pilote et service : transport USB (ou simulé), service « bt » |
| `src/svc/btd/bt.h` | les ops du service « bt » |
| `src/bin/btdev` | le même en lignes de texte pour un programme (Python…) |
| `tools/bt/` | bancs d'essai de l'hôte et du chargeur (Linux, WSL) |

L'hôte a été écrit d'après la spécification (Core 5.x) plutôt que repris : NimBLE (Apache 2.0) n'est disponible ici
que dans la copie d'Espressif, liée à FreeRTOS (essai de construction du 21/12 : en-têtes de FreeRTOS, pools,
journal ; abandonné), BTstack n'est gratuit que pour un usage non commercial, et Bumble est en Python
(dépendances lourdes). Un périphérique seul tient en environ 1 200 lignes.

## btd

`/sys/svc/btd <périphérique> <interface>` est lancé par hwmanager pour toute interface USB de classe
`e0/01/01` (`etc/drivers.d/bluetooth.txt` : hwmanager lit les `.txt` de `/etc/drivers.d` après `drivers.txt`, une
ligne de pilote par paquet, sans toucher au `drivers.txt` du système). Il ne sert que l'interface 0 (commandes par le point de contrôle, requête de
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
  `ibt-19-*-*.sfi`, le nom exact s'écrit dans le journal de btd et dans `btdev status`), l'envoie (Secure
  Send 0xFC09 par le bulk OUT), redémarre le contrôleur (0xFC01), puis envoie le `.ddc`. Les contrôleurs au
  format de version TLV (AX210, AX211) ne sont pas pris en charge.
- **Le micrologiciel** : `ibt-19-0-4.sfi` (celui de l'AX201 du ZBook, 801 412 octets) vient de linux-firmware
  (copie de GitLab, `tools/bt/ibtfw.sh`), non modifié, dans `firmware/pc/intel/` puis dans le paquet bluetooth.
  Licence `LICENCE.ibt-firmware` (Intel) : redistribution en binaire sans modification, avec l'avis de copyright et
  l'avertissement, sans rétro-ingénierie. Pas de `.ddc` (réglages facultatifs). Un autre contrôleur Intel demande un
  autre fichier : `btdev status` répond alors `nofw fw=/lib/firmware/intel/…` avec le nom à poser
  (`sh tools/bt/ibtfw.sh <nom>`). Essayé contre le chargeur simulé (`BT_REAL_FW=… sh tools/bt/test.sh` : 3 238
  fragments, adresse de démarrage 0x00024800 lue dans le fichier) ; **jamais sur l'AX201**.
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

## btdev

`btdev` parle le service en lignes de texte (protocole en tête de `src/bin/btdev/btdev.c`) : une
commande par ligne sur l'entrée standard, `ok …` ou `err NOM CODE` en réponse, et des lignes `ev …` à tout
moment après `claim`. `btdev status` répond seul et sort :

```
$ btdev status
ok ready connected=0 mtu=23 sim=0 addr=… manufacturer=2 owner=0
```

`nofw` au lieu de `ready` : le micrologiciel manque (voir plus haut) ; `init` : la mise en route continue ;
`error` : le contrôleur ne répond pas (journal du noyau : lignes « btd »).

## Essayer sur le ZBook (à faire par le client)

Publiés le 22/12/2026 : `pc` 2026.11.160 (sans Bluetooth, avec le hwmanager qui lit `/etc/drivers.d`),
`bluetooth` 1.0.0 et `musegadget` 1.0.1 (qui demande `bluetooth`). Sur le ZBook, sous Korin, avec le réseau :

```
sudo pkg add bluetooth
sudo pkg update -a
sudo reboot
```

`pkg add bluetooth` étage d'abord `pc` 2026.11.160 (son besoin), puis installe `bluetooth` ; `pkg update -a` met
à jour le reste (`musegadget` 1.0.1 s'il est installé). Au redémarrage, init2 commite `pc` (`btperiph` et la
ligne de `drivers.txt` retirés, `btd` gardé : il appartient désormais à `bluetooth`) puis **redémarre une
seconde fois tout seul** (« le système de démarrage a changé ») ; le nouveau hwmanager lit alors
`/etc/drivers.d/bluetooth.txt`. Sans `pkg add bluetooth`, `pkg update -a` ne l'installe que si `musegadget` est
là (son besoin) : `pc` .160 seul retirerait btd. Ensuite :

1. `btdev status` : `ok ready … addr=…` (le micrologiciel chargé par btd, au démarrage à froid comme après
   Windows) ; `nofw` : le fichier manque (son nom est donné) ; `error` : le journal du noyau.
2. `musegadget pair` ([MUSEGADGET.md](MUSEGADGET.md)) ; sur le téléphone, une app de scan BLE (nRF Connect…)
   doit voir `MuseGadgetXXXXXX` et ses deux caractéristiques ; puis l'app Muse.
3. En cas d'échec : le journal du noyau (lignes `btd :`, `btintel :`, `bthost :`, `hwmanager :`), `btdev status`.

`etc/drivers.txt` est un fichier `config` de `pc` (docs/PAQUETS.md) : resté tel que `pc` .159 l'a posé, il est
remplacé ; modifié à la main, le nouveau arrive en `/etc/drivers.txt.new` et une ligne `usb:e0/01/01` restée dans
`drivers.txt` ne gêne pas (même pilote).

Construire le paquet : `sh tools/bt/ibtfw.sh ibt-19-0-4` (déjà fait : `firmware/pc/intel`, dans git),
`wsl sh tools/pc/sysroot.sh`, `wsl sh tools/bt/pkgroot.sh`, puis
`python tools/pkg/pub.py bluetooth --tree build/pc/bluetooth/root`.
