# Réseau en services — netd, ses pilotes, le Wi-Fi, l'accès à distance

Section 5 de la feuille de route. Comme pour l'USB (docs/USB.md), on sépare **la mécanique de
la politique**, et la pile quitte le noyau (docs/MICRO-NOYAU.md, 3.2) :

```
 pilotes d'interface                    netd (la pile)                     programmes
 genet   (SoC, Ethernet)  ─┐ anneau   · ARP, IPv4, ICMP, UDP, TCP,   ◀──▶ NetKit (netkit.so) :
 wifi    (SoC, CYW43455)  ─┼─ de ───▶   DHCP, DNS ; sockets              socket, connect, send...
 usbnet  (usbd, ECM)      ─┘ trames   · choix de l'interface active       wifi_* (service « wifi »)
     ▲                                · service « net »
 hwmanager : lance genet / wifi (carte), usbnet (annonce de usbd) ; drivers.txt
```

## 1. Ce qui existe

| Fichier | Lignes | Contenu | Dépend du noyau par |
|---|---:|---|---|
| `src/kernel/net.asm` | 3 447 | pile IPv4 complète, 32 sockets, appels 40–52, file `net_rxq`, `netif_set` (priorité GENET > Wi-Fi > ECM) | `pmm_alloc_n`, `net_lock` (spinlock), `thread_sleep`, `time_ms`, `check_user` |
| `src/kernel/frames.asm` | 131 | canal de trames 90–92 (`trame_lire/ecrire`, `netif_info`) : un netd peut déjà lire/envoyer | `net_rxq`, `netif_send` |
| `src/kernel/wifi.asm` | 2 406 | CYW43455 : backplane, firmware, SDPCM/BCDC, WPA2 (supplicant de la puce), un seul réseau dans `wifi.txt`, appels 36–39 | `kload_file`, `mbox_*`, `netq_push`, `netif_set` |
| `src/kernel/arch/pi4/sdio.asm` | 483 | hôte Arasan (EMMC1, `0xFE300000`), GPIO 34–39 ALT3 | `gpio_fsel/pull`, `mbox_get_clock` |
| `src/kernel/arch/pi4/genet.asm` | 820 | GENET v5 (`0xFD580000`) + PHY, 1 anneau RX/TX, lien sondé toutes les 2 s | `pmm_alloc_n`, `dcache_flush_range`, `mbox_get_board_mac` |

Constats :
* **Sous QEMU il n'y a plus de réseau** : l'ECM USB est parti avec la pile USB (USB.md,
  « Transition ») ; GENET et Wi-Fi ne démarrent pas sous QEMU (`board_is_emulated`).
* Le Wi-Fi n'a **jamais tourné** sur un vrai Pi (docs/WIFI.md) ; il sera mis au point en service.
* `dev_map` accepte déjà tout ce qu'il faut : GENET `0xFD580000`, Arasan `0xFE300000`, GPIO
  `0xFE200000`, PM `0xFE100000` sont dans `DEV_ZONE1` (`0xFC000000–0xFF800000`).
* Programmes concernés : `browser`, `httpget`, `httpd`, `ping`, `dltest`, `ultest`, `wifi`,
  `menubar` (appel 51 pour l'icône), NetKit (`wait_dhcp`). NetKit n'a que 3 fonctions : les
  programmes font les appels eux-mêmes.
* `futex_wake` ne réveille que les threads **du même process** : pas de futex entre process.

## 2. Architecture (décisions)

### 2.1 Un service par interface, netd à part

| Service | Rôle | Lancé par |
|---|---|---|
| `/sys/svc/netd` | la pile, service « net » ; aucune ligne de pilote | `services.txt` (init2, relance ×3) |
| `/sys/svc/genet` | Ethernet du Pi 4 (`genet.asm` inclus) | hwmanager, clé `soc:genet` |
| `/sys/svc/wifi` | CYW43455 (`wifi.asm` + `sdio.asm` inclus), service « wifi » | hwmanager, clé `soc:wifi` |
| `/sys/svc/usbnet` | pilote de classe ECM (repris de `usb_ecm.asm`, historique git), client de usbd | hwmanager, `usb:02/06` |

**Un process par interface** (et non un « netdrv » unique) : c'est le modèle de usbd ; le Wi-Fi,
encore instable, peut planter et être relancé sans couper l'Ethernet ; usbnet est de toute façon
un pilote de usbd. Le code commun (anneau, enregistrement) est `src/svc/inc/netif.inc`. Le nom
« netdrv » désigne cette famille.

### 2.2 L'anneau de trames

À l'enregistrement d'un pilote, netd crée un tampon partagé (appel 70), l'autorise au pilote
(71) ; chacun le mappe (72). Un producteur, un consommateur par sens : ni verrou ni appel système.

| Décalage | Contenu |
|---|---|
| +0 | en-tête 4 Ko : `rx_tete` (pilote), `rx_queue` (netd), `tx_tete` (netd), `tx_queue` (pilote) — compteurs monotones ; `netd_dort` ; MTU ; compteurs de pertes |
| +4 Ko | RX : 64 emplacements de 2 Ko (longueur sur 8 octets + trame ≤ 1 544) |
| +132 Ko | TX : 64 emplacements de 2 Ko |

Barrières `dmb ish` entre la trame et le compteur. **Réveils** :
* pilote → netd : le pilote écrit la trame ; si `netd_dort` vaut 1, il envoie un **avis**
  `IF_SONNETTE` au service « net » (svc_call sans attente) ; netd, endormi dans `svc_next`, se
  réveille aussitôt. Sous charge, netd ne dort pas : aucun message.
* netd → pilote : rien ; les pilotes scrutent déjà leur matériel toutes les 1 ms et regardent
  l'anneau TX à chaque tour.
* Plus tard (optimisation) : un `futex_wake` entre process pour la fenêtre des tampons partagés
  (`0x68_0000_0000`), qui remplacerait l'avis.

Une copie par trame côté pilote (anneau ↔ DMA), comme aujourd'hui (`netq_push`).

### 2.3 Enregistrement des interfaces, choix de l'interface active

| Op (service « net ») | Entrée | Réponse |
|---|---|---|
| 20 `IF_ENREGISTRER` | a type (1 Ethernet, 2 Wi-Fi, 3 USB), b MAC, c priorité ; données : nom (`eth0`, `wlan0`, `usb0`) | a = n° d'interface, b = n° du tampon de l'anneau |
| 21 `IF_ETAT` | a interface, b lien (0/1), c débit Mb/s ; données : SSID (Wi-Fi) | 0 |
| 22 `IF_SONNETTE` | a interface | (avis) |

netd est enregistré avec `SVF_ENDS` : un pilote qui meurt fait disparaître son interface.
**Chaque interface a son DHCP** (variables `net_ip`, `dhcp_*`... rangées dans une structure
d'interface) ; la **route par défaut** est l'interface de plus haute priorité qui a un lien et
un bail : GENET (30) > Wi-Fi (20) > usbnet (10), comme `netif_set`. Les connexions TCP d'une
interface perdue sont remises à zéro.

### 2.4 hwmanager et le SoC

Au démarrage, hwmanager lit la **révision de la carte** (`fw_call`, tag `0x00010002`, comme
`hwtest`) et la version du firmware (< `0x50000000` : QEMU, rien du SoC) :

| Type (bits 4–11) | Carte | Clés retenues |
|---|---|---|
| `0x11` | Pi 4 B (PocketTerm) | `soc:genet`, `soc:wifi` |
| `0x13` | Pi 400 | `soc:genet`, `soc:wifi` |
| `0x14` | CM4 | `soc:genet`, `soc:wifi` (le pilote dira si la puce est là) |

Le device tree n'est pas utile (la révision suffit). Chaque pilote **vérifie lui-même** :
`wifi` sort avec le code 0 (pas de relance) si l'Arasan ou la puce SDIO ne répondent pas ;
`genet` sort avec 0 si `GE_SYS_REV` n'est pas un GENET v5 ; sans câble, il reste et sonde le
lien toutes les 2 s (coût nul). hwmanager relance un pilote du SoC qui sort en erreur (3 fois,
comme init2). Une ligne retirée de `drivers.txt` désactive un pilote.

## 3. Sockets : NetKit ↔ service « net »

Les programmes appellent **NetKit** (ABI en ajout seul) ; mêmes arguments que les appels
40–52, pour une conversion mécanique (`sys SYS_SEND` → `bl net_send`).

| Fonction NetKit | Op | Entrée (message) | Réponse | Différée |
|---|---|---|---|---|
| (première utilisation) | 1 `OUVRIR` | — | b = n° du tampon du process | |
| `net_socket` | 2 | a type | sd | |
| `net_connect` | 3 | a sd, b ip, c port | 0 / erreur | oui (SYN) |
| `net_bind`, `net_listen` | 4, 5 | a sd, b port / file | 0 | |
| `net_accept` | 6 | a sd, b délai | sd | oui |
| `net_send` | 7 | a sd, b zone, c n | n | si l'anneau est plein |
| `net_recv` | 8 | a sd, b zone, c n, d délai | n (0 : fermée) | oui |
| `net_close` | 9 | a sd | (avis) | |
| `net_shutdown` | 24 | a sd | 0 | FIN après ce qui reste en file ; le socket reste au process et reçoit toujours |
| `net_sendto`, `net_recvfrom` | 10, 11 | + ip, port | + c ip, d port | 11 oui |
| `net_resolve` | 12 | données : nom | ip | oui (DNS) |
| `net_ping` | 13 | a ip, b délai | RTT ms | oui (plusieurs à la fois) |
| `net_info` | 14 | — | données : 32 o de l'appel 51 + nom et type de l'interface active | |
| `net_ifaces` | 15 | — | données : interfaces (nom, type, lien, ip) | |
| `net_sockets` | 25 `SOCKETS` | a premier emplacement | nombre (14 au plus), b emplacement suivant ; données : entrées `NSK_ENT` (type, état TCP, ports, adresse distante, pid, octets en attente) : les sockets de tout le système, pour `netstat` | |

* **Réponses différées** : netd garde le n° de requête dans la socket et appelle `svc_reply`
  quand les données, la connexion ou la réponse DNS arrivent (comme `USB_OP_INTR_LIRE`).
  `svc_call` abandonne à 30 s (`SVC_CALL_MS`) : netd répond `E_AGAIN` à 25 s et NetKit
  recommence tant que le délai demandé n'est pas écoulé (délai infini compris).
* **Données** : ≤ 448 octets dans le message ; au-delà, par le **tampon du process** (128 Ko,
  créé par netd à `OUVRIR`, autorisé à ce pid) découpé en 16 zones de 8 Ko ; NetKit prend une
  zone libre par appel (bitmap, `ldaxr/stlxr`) : plusieurs threads d'un programme peuvent
  appeler en même temps. Un `send` de 64 Ko = 8 allers-retours (≈ 6 µs chacun sur le Pi 4).
* **Sockets** : 64 (au lieu de 32), numérotées dans netd, `SK_OWNER` = pid (vérifié à chaque op).
* **Fin d'un process** (`SVC_OP_END`) : `net_close_all(pid)` (FIN envoyé, orphelins finis par
  le protocole), tampon libéré, réponses différées de ce pid abandonnées.
* **Threads de netd** : la pile dans **un seul thread** (ni verrou, ni course : les réponses
  différées rendent l'attente gratuite) qui boucle sur `svc_next` (échéance = prochaine
  minuterie, ≤ 10 ms), les anneaux et les minuteries ; un **second thread** pour ce qui peut
  bloquer : lecture de `/etc/net.txt` (nom d'hôte, IP fixe éventuelle), notifications à
  notifyd. C'est la lecture de « plusieurs threads » retenue.
* `net_lock` disparaît ; `pmm_alloc_n` → `sbrk` ; `thread_sleep` → l'échéance de `svc_next`.

## 4. Wi-Fi

### 4.1 Réseaux connus : `/etc/wifi.txt`

```
country=FR                 # ancien réglage : seulement si options.txt n'a pas de pays=
ssid="Maison"              # chaque ssid= ouvre un réseau
key="phrase secrète"       # absente : réseau ouvert
priority=10                # défaut 0 ; le plus grand d'abord
ssid=MonReseau
key=MotDePasse
proto=RSN                  # facultatif : RSN (WPA2), WPA
key_mgmt=WPA-PSK           # facultatif : WPA-PSK, NONE
priority=5
```

Au plus 16 réseaux ; guillemets acceptés (déjà le cas) ; `#` commentaire.

**Pays** (décision de l'utilisateur) : il ne se règle pas dans l'applet Wi-Fi mais dans l'applet
**« Région et langue »** du panneau (l'applet clavier `keyboard.inc`, étendu : disposition,
langue d'affichage, pays ; feuille de route, « Localisation »). Proposé : rangé dans
`/etc/options.txt` à côté de `keyb=`, en **`pays=FR`** et **`fuseau=Europe/Paris`** (pas de
mot anglais dans les options) ; le pilote `wifi` le lit au démarrage ; `country=` de `wifi.txt`
ne sert plus que de repli (anciennes cartes).

### 4.2 Connexion

1. Mise en route (firmware lu par AppKit dans `/firmware/`), pays (`pays=` d'`options.txt`).
2. **Balayage** ; on garde les réseaux connus présents, triés par **priorité puis signal**.
3. On essaie chacun ; clé refusée (`EACCES`) ou délai : le suivant.
4. Associé : `IF_ETAT` lien 1 → netd lance le DHCP de `wlan0`.
5. **Perte** (événement DEAUTH / LINK) : `IF_ETAT` lien 0 ; on retente le même réseau après
   2 s, puis le cycle 2–3 ; ensuite un balayage toutes les 5 s, 10 s... jusqu'à 60 s.
6. Un `REJOINDRE` explicite (applet, menu) passe avant la liste.

### 4.3 Service « wifi » (servi par le pilote `wifi`)

| Op | Entrée | Réponse |
|---|---|---|
| 1 `ETAT` | — | données 64 o (format de l'appel 38 : état, RSSI, MAC, SSID) |
| 2 `BALAYER` | a première entrée | **différée** (≈ 3 s) ; a = nombre ; données : ≤ 9 entrées de 48 o (format de l'appel 36) ; b ≠ 0 : résultat du dernier balayage sans en refaire |
| 3 `REJOINDRE` | données : SSID, 0, clé, 0 ; a 1 = mémoriser ; b priorité | **différée** : 0, `ENOENT`, `EACCES`, `ETIMEDOUT` |
| 4 `QUITTER` | — | 0 (et pas de reconnexion automatique jusqu'au prochain `REJOINDRE`) |
| 5 `OUBLIER` | données : SSID | 0 (retiré de `wifi.txt`) |
| 6 `CONNUS` | a première | données : (SSID, priorité, sécurité) — **jamais les clés** |
| 7 `PRIORITE` | données : SSID ; a priorité | 0 |
| 8 `PAYS` | données : « FR » | 0 : réappliqué tout de suite (appelé par l'applet Région et langue après avoir écrit `pays=`) |

C'est le pilote qui réécrit `wifi.txt` (programme de `/sys`). NetKit : `wifi_scan`,
`wifi_join`, `wifi_status`, `wifi_leave` (les appels 36–39), plus `wifi_forget`, `wifi_known`,
`wifi_priority`, `wifi_country` (pour l'applet Région et langue).

### 4.4 Notifications (`inc/notify.inc`, seulement aux changements)

| Qui | Titre | Texte |
|---|---|---|
| netd | Réseau connecté | « Wi-Fi « Maison » — 192.168.1.20 » / « Ethernet — 10.0.0.5 » |
| netd | Réseau perdu | « Wi-Fi « Maison » » |
| wifi | Wi-Fi | « Clé refusée pour « X » » ; « Aucun réseau connu » (une fois par démarrage) |

### 4.5 Applet Wi-Fi du panneau (`src/apps/control/applets/wifi.inc`)

Dessin propre (`ap_dessin` / `ap_clic`, comme le Dock) :
* **État** : réseau, adresse, passerelle, signal (`ETAT` + `net_info`), bouton Déconnecter.
* **Réseaux visibles** (`BALAYER`, bouton Actualiser) : SSID, barres de signal, cadenas si
  sécurisé, coche sur le réseau courant ; un clic déplie la ligne : champ **clé** (masqué) si le
  réseau est inconnu et sécurisé, **Se connecter** (`REJOINDRE`, mémoriser = 1).
* **Réseaux connus** (`CONNUS`) : priorité (± → `PRIORITE`), **Oublier** (`OUBLIER`).
* Rafraîchi chaque seconde tant que l'applet est ouvert.

### 4.6 Menu Wi-Fi de la barre de menus (`/sys/wifimenu`)

Comme `wifimenu` d'Onyx : la barre (`menubar`) dessine une icône **Wi-Fi** (barres selon le RSSI,
croix si non connecté ; l'icône filaire si l'interface active est Ethernet / USB) ; un clic lance
(ou ramène devant) **`wifimenu`**, une petite fenêtre sans cadre sous l'icône :
* les réseaux visibles, du plus fort au plus faible (`BALAYER` ; « Recherche... » pendant le
  balayage), signal, cadenas, **coche** sur le réseau courant ;
* un clic : connu ou ouvert → `REJOINDRE` aussitôt ; inconnu et sécurisé → la ligne s'ouvre avec
  un champ clé et **Se connecter** ; « Connexion... » puis fermeture une fois connecté ;
* en bas, **« Paramètres Wi-Fi... »** : lance `control` sur l'applet Wi-Fi ;
* se ferme sur Échap, ou quand une autre fenêtre prend le clavier.
La barre de menus passe de l'appel 51 à `net_info` + `wifi_status` (une fois par seconde).

## 5. Étapes

Chaque étape démarre, se teste sous QEMU (`-device usb-net`, déjà dans `build.ps1` avec
`hostfwd 8080:80`) et/ou sur le PocketTerm, et se défait en retirant une ligne de
`services.txt` / `drivers.txt` (ou en revenant à l'ancien programme).

| # | Étape | QEMU | PocketTerm | Retour arrière |
|---|---|---|---|---|
| 1 | **usbd** : lecture bulk **non bloquante** (NAK → 0 octet, comme `INTR_LIRE`) ; **usbnet** (ECM : `SET_INTERFACE` alt 1, MAC par la chaîne `iMACAddress`, filtre de paquets ; état du lien par l'extrémité d'interruption) | oui : première interface testable | avec un adaptateur USB-Ethernet ECM (RTL8153...) s'il y en a un | ligne `usb:02/06` |
| 2 | **netd** + `netif.inc` + NetKit (op 1–15) ; `ping`, `httpget`, `httpd`, `dltest`, `ultest` convertis | `ping 10.0.2.2`, `httpd` vu de l'hôte, débits de dltest/ultest vs l'ancien noyau | idem si étape 1 possible | ancienne version des programmes (le noyau garde 40–52) |
| 3 | `browser`, `menubar`, `wifi` (programme) passent à NetKit ; `wait_dhcp` sur `net_info` | bureau complet | — | idem |
| 4 | **genet** en service (hwmanager `soc:genet`) | rien (pas émulé) : hwmanager ne le lance pas | seulement si le RJ45 est accessible ; sinon un Pi 4 nu | ligne `soc:genet` |
| 5 | **wifi** en service : mise en route (WIFI.md), un réseau, puis plusieurs (§4.1–4.2), service « wifi », notifications | rien | **la mise au point du Wi-Fi** (journal `/journal.txt`) | ligne `soc:wifi` |
| 6 | **Élagage** : `net.asm`, `frames.asm`, `wifi.asm`, `sdio.asm`, `genet.asm` quittent le noyau ; appels 36–52 et 90–92 → `ENOSYS` (numéros réservés) | non-régression | non-régression | branche git **`reseau-noyau`** posée avant |
| 7 | Applet Wi-Fi, `wifimenu`, icône Wi-Fi de la barre ; pays dans l'applet Région et langue | applet sans Wi-Fi (« pas de Wi-Fi ») | tout | applet retiré de `app.txt` |
| 7b | **NTP** : client SNTP (UDP 123, `pool.ntp.org` ou `ntp=` d'`options.txt`) dans le second thread de netd, au premier bail DHCP puis toutes les 6 h ; heure locale par `fuseau=` : un nom IANA dont la règle POSIX (heure d'été comprise) vient de `/res/tz.txt`, fait par `tools/tz/mktz.py` depuis tzdata, ou `UTC±h` | oui (le NAT de QEMU atteint `pool.ntp.org`) | horloge de la barre juste | ligne `ntp=non` |

Ce qui sort du noyau à l'étape 6 : **≈ 7 290 lignes** (3 447 + 131 + 2 406 + 483 + 820), 20
appels système, 2 threads noyau, ≈ 200 Ko de files et de sockets alloués au démarrage.
L'élagage peut avancer avant l'étape 5 si l'on accepte d'abandonner un Wi-Fi noyau qui n'a
jamais fonctionné (question 3).

### 5.1 Accès à distance (après l'étape 7) : tester le vrai Pi depuis le PC

But (utilisateur) : **automatiser les essais sur le PocketTerm** — lancer des commandes, envoyer
les binaires fraîchement assemblés, redémarrer sur un nouveau noyau, prendre des captures,
injecter touches et clics, rapatrier journaux et fichiers.

| # | Étape | Contenu |
|---|---|---|
| 8 | **telnetd** (port 23) | un interpréteur de commandes par connexion (8 au plus), son entrée et sa sortie par des tubes ; Ctrl-C, NOP toutes les 5 min, connexion perdue = session finie (comme Onyx) |
| 9 | **ftpd** (port 21) | transfert de fichiers (§5.2) |
| 10 | **`reboot`** et **`screenshot`** | §5.3 ; `screenshot /tmp/screen.bmp` (op Elegant `WS_OP_SCREEN`) |
| 11 | **vncd** (port 5900, RFB 3.8, codage Raw + CopyRect, sans mot de passe) | écran composé + injection ; tout client VNC, et `vncdotool` (Python) pour les scripts |
| 12 | **rdpd** (port 3390, protocole d'Onyx) | fenêtres une à une vers **Onyx Remote** (`pc/OnyxRemote` d'Onyx), §5.4 |
| 13 | **TLS : mbedTLS** (retiré le 30/10/2026 au profit d'OpenSSL, voir 10.4 ; Apache-2.0, `third_party/mbedtls-3.6.3` d'Onyx, sa glue `user/Libs/tls/onyx_tls.hpp`) | compilé par la **chaîne d'outils d'Onyx** (`aarch64-onyx-elf`, WSL) en code libre de tout OS, enveloppé dans un kit (`tlskit`) dont la table `kit_fn` appelle le C ; transport par NetKit ; **entropie** : dans Onyx, tout accès au RNG200 du BCM2711 figeait le bus (« not enabled/clocked », `kernel/sys/kapi.cpp`), d'où un simple PRNG amorcé sur l'horloge, trop faible pour TLS. À l'essai dans ARMPI : vérifier l'adresse et la mise en route du RNG200 (registres propres au RNG200, pas ceux de l'ancien RNG du BCM2835), sur le PocketTerm, par un service isolé ; sinon un mélange de sources. **Générateur dans le noyau** (décision de l'utilisateur, 29/10/2026) : il ne dépend d'aucune valeur venue d'un service (ni fichier de graine, ni données de paquets ou de touches transmises par un pilote), seulement de ce que le noyau voit lui-même : le RNG200 (s'il marche), la gigue du compteur de cycles et du compteur générique, l'instant de chaque interruption reçue (le noyau les reçoit toutes, y compris celles des pilotes en service), les commutations ; le Cortex-A72 n'a pas l'instruction `RNDR`. Appel « octets aléatoires » pour mbedTLS et les autres ; HTTPS dans le client HTTP de NetKit. Le C n'est pas réassemblable sous ARMPI (binaire précompilé) : **les programmes tiers portés (mbedTLS, plus tard WebKit…) ne sont pas auto-hébergés** ; les apps natives d'Onyx, réécrites en assembleur, le sont (décision de l'utilisateur, 29/10/2026) |

**Ordre** : telnetd + ftpd + `reboot`/`screenshot` d'abord (ils suffisent à la boucle complète,
sans rien sur le PC qu'un script Python) ; vncd ensuite (clics et touches scriptables, client
standard) ; rdpd enfin (confort d'usage, compatibilité Onyx, plus de travail dans Elegant).

**Décision (utilisateur) : pas de mot de passe** pour telnetd, ftpd, vncd, rdpd : ce sont des
outils de développement pour les essais automatiques. Ils sont lancés par des lignes de
`services.txt` (la carte de développement de `build.ps1 sd` les a). **L'authentification vient à
la toute fin du projet** (dernier point, hors des étapes de cette section).

### 5.2 Transfert de fichiers : ftpd (recommandé)

Un **ftpd minimal** plutôt qu'un protocole maison : le PC n'a besoin de rien (Python `ftplib`,
`curl`, l'Explorateur Windows, WinSCP) ; Onyx en a un ; la connaissance du protocole (réponses,
mode passif) resservira à **FtpFS** (le client). Commandes : `USER` (tout nom accepté), `PASV`,
`TYPE I`, `RETR`, `STOR`, `LIST`, `NLST`, `SIZE`, `MKD`, `DELE`, `CWD`, `PWD`, `QUIT`, plus
`XCRC` (CRC32 d'un fichier, pour n'envoyer que ce qui a changé). Les chemins sont ceux d'ARMPI
(`/SD0/sys/svc/netd` ↔ `/sys/svc/netd`). Écrire `kernel8.img` ou un `.mod` sur `/`
(la partition de démarrage, FAT32) suffit pour le prochain démarrage.

### 5.3 Redémarrage à distance

Il n'existe aujourd'hui aucun redémarrage dans le noyau. Le Pi 4 redémarre par le bloc PM
(`0xFE100000`, dans `DEV_ZONE1`) : `PM_WDOG` (+0x24) = `0x5A000000 | 10`, puis `PM_RSTC` (+0x1C)
= `0x5A000020` (réinitialisation complète). **Un service suffit** (pas d'appel noyau) :
* **init2** sert l'op `REDEMARRER` du service « systeme » : demande à `vfs` de vider tous les
  volumes (op de synchronisation, à ajouter au protocole FS), puis `dev_map(0xFE100000)` et les
  deux écritures ; commande `/bin/reboot` ;
* **essai d'un noyau sans risque** (à vérifier sur le Pi 4) : le firmware connaît **`tryboot`** —
  un drapeau de redémarrage posé par `fw_call` (tag `0x00038064`, SET_REBOOT_FLAGS) fait lire
  `tryboot.txt` (`kernel=kernel8-essai.img`) **une seule fois** ; si le noyau d'essai fige,
  couper/remettre l'alimentation relance l'ancien. On promeut ensuite l'essai en `kernel8.img` ;
* **chien de garde** (proposé) : le noyau arme `PM_WDOG` (option `chien=15` de `options.txt`)
  et le nourrit depuis le minuteur ; un Pi figé redémarre seul (comme `hangreboot` d'Onyx).

### 5.4 Ce que demandent vncd et rdpd

**Elegant** (nouvelles ops, réservées aux programmes de `/sys` : le noyau marque le message
de ce droit) :

| Op | Pour | Rôle |
|---|---|---|
| `WS_OP_SCREEN` | vncd, `screenshot` | composer l'écran (fenêtres, fond, curseur) dans un tampon partagé de l'appelant ; rend une **génération** (inchangée : rien copié) et la liste des rectangles changés |
| `WS_OP_LIST` (existe) étendu | rdpd | + génération du contenu, du cadre, état (réduite, autre bureau), fenêtre au clavier |
| `WS_OP_WIN_LIRE` | rdpd | un rectangle du contenu d'une fenêtre (ou de son cadre actif/inactif) dans le tampon de l'appelant |
| `WS_OP_DEPLACER`, `WS_OP_FERMER` (d'une autre app), `WS_OP_RAISE` (existe) | rdpd | déplacer, fermer comme la case de fermeture, passer devant |
| `WS_OP_CURSEUR` | rdpd | forme du pointeur (message 11 d'Onyx) |

**HIDManager** : vncd et rdpd sont des **pilotes virtuels** (op `HID_OP_PILOTE`, anneau du
pilote) : pointeur **absolu** (comme le GT911), boutons, molette ; touches : soit un usage HID,
soit un **caractère déjà traduit** (drapeau dans l'événement : la disposition du PC a déjà été
appliquée ; RFB envoie des keysyms X11, rdpd des caractères et touches spéciales).

**Protocole de rdpd (Onyx, `user/BinUtils/rdpd.c`, client `pc/OnyxRemote/Connection.cs`)** :
TCP 3390 ; le serveur salue par `ONYXRDP1` + largeur, hauteur, DPI (u16) ; le client répond
`ONYXRDP1` + un octet d'options (1 : 16 bits, 2 : sans cadres, 4 : rondes en pipeline, 8 : COPY).
Puis des messages `type (u8) + longueur (u32) + charge`, petit-boutistes :
* serveur → client : 1 `WIN` (id, place, taille, cadre, drapeaux, alpha, titre), 2 `GONE`,
  3 `ZORDER`, 4 `PIXELS` (id, partie 0 contenu / 1-2 cadre, 16/32 bits, LZ4 ou brut, rectangle),
  5 `END` (fin de ronde), 8 `SCREEN` (nouvelle taille), 9 `CAPS`, 10 `PING`, 11 curseur,
  12 `COPY` (rectangle déplacé) ;
* client → serveur : 1 `READY` (ronde suivante ; jusqu'à 3 en vol), 2 `PTR` (id, x, y,
  boutons, molette), 3 `KEY`, 4 `RAISE`, 5 `CLOSE`, 6 `CHAR`, 7 `DESKTOP`, 8 `PONG`, 9 `MOVE`.
Le bureau est la pseudo-fenêtre `0xFFFFFFFF`. rdpd ARMPI fait une ronde à chaque `READY` :
`WS_OP_LIST`, pour chaque fenêtre dont la génération a bougé `WS_OP_WIN_LIRE` des bandes
changées, compression **LZ4** (codeur simple, en assembleur), `END`. Les essais Python d'Onyx
(`tools/tests/rdpd/`, `fake_rdpd.py`) servent de référence.

### 5.5 Une séance d'essai automatique (script PC `tools/armpi_distant.py`)

1. `.\build.ps1` sur le PC.
2. **Envoi** par FTP des fichiers changés (`XCRC` comparé) : services, applications, kits,
   `.mod`, `kernel8.img`.
3. Noyau ou module changé : `reboot` (ou `tryboot`) par telnet ; attendre que le port 23
   réponde de nouveau (60 s ; sinon : « couper l'alimentation »).
4. **Commandes** par telnet ; chaque commande suivie d'un repère (`echo @FIN <code>`) pour lire
   sa sortie et son code de sortie.
5. **Interface** : touches et clics par VNC (`vncdotool`), captures (`screenshot` puis FTP `RETR`,
   ou une image VNC), comparées à des images de référence.
6. **Rapatrier** : `/journal.txt`, `klog > /tmp/klog.txt`, captures, fichiers produits.

## 6. Dépendances

**Section 4 (fichiers)** :
* les pilotes lisent leur firmware (`brcmfmac43455-sdio.bin`, `.txt`, `.clm_blob`, ≈ 600 Ko)
  par AppKit (`open`/`read` : relais 12–22 aujourd'hui, descripteurs dans appkit ensuite —
  même interface) ; le mappage sans copie d'un fichier entier serait bienvenu ;
* `wifi` réécrit `wifi.txt` : sans `rename` dans le protocole FS, une coupure pendant
  l'écriture abîme le fichier → demander `rename` (ou écriture atomique) à la section 4 ;
  ftpd en profiterait (`RNFR/RNTO`) ;
* `reboot` : une op « tout vider » de `vfs` vers les services FS ;
* telnetd : un processus fils avec **entrée et sortie** en tubes (aujourd'hui `spawn_pipe` ne
  donne que la sortie) — « descripteurs transmis au fils » de la section 4 — et un
  interpréteur de commandes en programme (le « terminal virtuel » demandé) ;
* aucun blocage au démarrage : netd et ses pilotes se chargent après `vfs` ; netd lit ses
  fichiers dans son second thread (pas d'interblocage avec un futur FtpFS client de netd).

**usbd** : lecture bulk non bloquante (étape 1) — aujourd'hui `xx_bulk` bloque jusqu'à 5 s dans
l'unique thread de usbd ; DWC2 : un NAK rend 0 ; xHCI : un TRB IN laissé en attente et regardé
dans `xx_scruter`. Débit de usbnet limité par les allers-retours vers usbd (sans gravité).

**Noyau** : `SR_MAX` (64 requêtes en cours pour tout le système) est trop bas avec des réponses
différées (une par `recv` bloqué) → 256 ; le droit `/sys` visible des services dans le
message (pour Elegant) ; plus tard le futex entre process.

## 7. Risques

* **Wi-Fi** : jamais validé ; SDIO en PIO par l'Arasan depuis l'espace utilisateur (attentes
  après écriture : à mesurer) ; firmware de 600 Ko poussé en CMD53.
* **QEMU** : la carte SD y est sur l'**Arasan**, le contrôleur du Wi-Fi sur le vrai Pi : le
  pilote `wifi` ne doit jamais y être lancé (hwmanager s'en charge) ; un `dev_map` **exclusif**
  (refus d'une zone déjà mappée par un autre process vivant) protégerait de cette erreur.
* **GPIO partagés** : `gt911` (GPIO 2/3) et `wifi` (34–39, 48–53) écrivent des registres
  `GPFSEL`/pull différents : pas de conflit aujourd'hui, mais aucun arbitre.
* **Mémoire** : 128 Ko par process client + 260 Ko par interface + 64 sockets × 32 Ko ; tout
  dans le premier Go tant que le noyau n'en gère pas plus.
* **Accès à distance sans mot de passe** : un shell, l'écriture de `/` et le redémarrage pour
  quiconque atteint le Pi ; acceptable seulement sur le réseau de la maison (décision assumée).
* Noyau poussé par FTP qui ne démarre pas : il faut retirer la carte (d'où `tryboot`).

## 8. Questions ouvertes (pour l'utilisateur)

1. **Le RJ45 du PocketTerm est-il accessible ?** Sinon l'étape 4 (GENET) se teste sur un Pi 4
   nu ou attend ; et avez-vous un **adaptateur USB-Ethernet ECM** pour l'étape 1 sur le Pi ?
2. Faut-il un **pilote par interface** (proposé) ou un seul `netdrv` comme l'écrit la feuille
   de route ?
3. **Élaguer le Wi-Fi noyau** avant de l'avoir fait marcher en service (il n'a jamais marché) ?
4. Les **clés Wi-Fi** en clair dans `wifi.txt`, lisible par tout programme : acceptable (comme
   Onyx), ou un fichier lisible des seuls services ?
5. `tryboot` et le **chien de garde du noyau** : les mettre en place avec l'étape 10 ?
6. Serveurs d'accès à distance : **lancés par défaut** sur la carte de développement, ou
   seulement à la demande (`services.txt` à éditer) ? Limités au **réseau local** (refus des
   adresses hors du sous-réseau) en attendant l'authentification ?
7. vncd avant rdpd (proposé, pour `vncdotool`) — ou rdpd d'abord pour Onyx Remote ?
8. IP fixe, nom d'hôte (`/etc/net.txt`) : utile maintenant, ou DHCP seul ?
9. **Où vit l'heure** donnée par NTP (le Pi n'a pas d'horloge sauvegardée ; l'ABI n'a que
   `time_ms`) : un appel noyau « heure UTC » (régler / lire), ou un petit service ? Et
   `pays=` / `fuseau=` dans `options.txt` (proposé) ou un `/etc/region.ini` à part ?

## Dernier point du projet (hors section 5)

* **Authentification** des serveurs d'accès à distance (telnetd, ftpd, vncd, rdpd) — à la toute
  fin du projet, une fois les phases d'essai validées (décision de l'utilisateur).

## 9. Réponses de l'utilisateur (29/10/2026)

1. Le PocketTerm a le **RJ45 du Pi 4** accessible : l'étape 4 (GENET) se teste directement dessus.
   **Pas d'adaptateur USB-Ethernet** : l'étape 1 (usbnet) se valide seulement dans QEMU ; sur le
   PocketTerm, le réseau se teste à partir de l'étape 4 (GENET).

## 10. Tel qu'écrit (29-30/10/2026, branche de travail ; QEMU, PocketTerm pas encore essayé)

Retour arrière : la branche **`reseau-noyau`** est posée sur le dernier commit avant
l'élagage (noyau avec `net.asm`, `wifi.asm`... et les services déjà présents).

### 10.1 Ce qui existe

| Pièce | Fichiers | État |
|---|---|---|
| **usbd** : op 7 `USB_OP_BULK_NB` (lecture bulk IN sans attente) | `src/svc/usbd/dwc2.inc` (canal 6 armé en permanence, le contrôleur relance sur NAK), `usbd.asm` | DWC2 : fait ; xHCI : `E_NOSYS` (aucun adaptateur USB-Ethernet sur le PocketTerm) |
| **usbnet** (ECM) | `src/svc/usbnet/usbnet.asm` | QEMU : OK. Clés `usb:02/06` et `usb:02/02/ff` : QEMU `usb-net` présente d'abord RNDIS, usbnet lit chaque configuration et choisit l'ECM (`SET_CONFIGURATION`). Lien supposé monté (l'extrémité d'interruption n'est pas lue) |
| **netd** | `src/svc/netd/` : `netd.asm` (threads, interfaces, tampons des process), `stack.inc` + `macros.inc` + `stackdata.inc` (pile de `net.asm`, générée une fois puis éditée), `ops.inc` (ops 2-15, reprises des appels 40-52), `background.inc` (notifications, NTP, fuseau) | QEMU : DHCP, ARP, ping, DNS, TCP (httpd, navigateur, dltest 4 Mo, ultest 300 Ko), UDP, NTP |
| **anneau de trames** | `src/inc/netd.inc` (ops, disposition), `src/svc/inc/netif.inc` (côté pilote) | 64 + 64 emplacements de 2 Ko, compteurs monotones, `dmb`/`ldar`/`stlr` ; le pilote redit son état toutes les 2 s et se réinscrit si netd a été relancé |
| **NetKit** version 30 | `src/kits/netkit/` | `net_*` (sockets, DNS, ping, `net_info`, `net_active`, `net_ifaces`, `net_time`, `net_ntp_sync`), `wifi_*` ; macro `netcall` (garde x30) ; tous les registres sauf x0 gardés (conversion mécanique `sys SYS_x` -> `netcall net_x`) |
| Programmes convertis | `ping`, `httpget`, `httpd`, `dltest`, `ultest`, `wifi`, `browser`, `menubar` | QEMU : OK (navigateur : info.cern.ch) |
| **genet** | `src/svc/genet/genet.asm` (repris de `arch/pi4/genet.asm`) | QEMU : sort aussitôt (code 0). **Pi : à essayer** |
| **hwmanager** : SoC | `src/svc/hwmanager/hwmanager.asm` | révision de la carte (Pi 4 B 0x11, Pi 400 0x13, CM4 0x14) ; `soc:genet`, `soc:wifi` ; relance ×3 d'un pilote sorti en erreur ; options `no_wifi`, `no_ethernet` |
| **wifi** | `src/svc/wifi/` : `wifi.asm` (service, réseaux connus, connexion automatique, simulation), `chip.inc` + `sdio.inc` (repris de `wifi.asm` / `sdio.asm` du noyau), `sdhci.inc` | QEMU : sort aussitôt ; `wifi test` (simulation) pour l'applet et le menu. Puce : fonctionne sur le PocketTerm (performances : plus bas) |
| **Élagage** | noyau sans `net.asm`, `frames.asm`, `wifi.asm`, `sdio.asm`, `genet.asm` ; appels 36-52, 90-92 -> `E_NOSYS` ; `bf_noms` = `options.txt` seul | noyau Pi 4 : 88 968 -> 57 696 octets (avec `random.asm`) |
| Applet **Wi-Fi**, **Région** (pays, fuseau), **wifimenu**, icône de la barre | `src/apps/control/applets/wifi.inc`, `keyboard.inc`, `src/sys/wifimenu/`, `src/sys/menubar/`, `src/inc/wifidraw.inc` | QEMU avec `wifi test` |
| **NTP** | `background.inc` de netd | QEMU : heure juste, `clock.cfg` écrit (la barre et l'Horloge la montrent) |
| **sh**, **telnetd**, **ftpd** | `src/bin/sh/`, `src/svc/telnetd/`, `src/svc/ftpd/` | QEMU : OK (Python) |
| **reboot**, **screenshot** | `src/bin/reboot/`, `src/bin/screenshot/`, init2 op 3, Elegant op 13 (`snapshot.inc`) | QEMU : OK (QEMU redémarre ; BMP juste) |
| **vncd** | `src/svc/vncd/vncd.asm` | QEMU : image (8 et 32 bits), clics, touches |
| **Aléa du noyau** | `src/kernel/random.asm`, `src/inc/chacha20.inc`, appel 101 `getrandom`, `src/bin/rngtest` | QEMU : ChaCha20 conforme à la RFC 8439, 1 Mo en 214 ms |
| **rdpd** | `src/svc/rdpd/rdpd.asm`, Elegant `remote.inc` (ops 14-17) | QEMU : protocole d'Onyx Remote (voir 10.7) |
| **TLS** | OpenSSL ([OPENSSL.md](OPENSSL.md)), dans curl, WebKit et Jet | QEMU et Pi : HTTPS dans Jet (voir 10.4) |

### 10.2 Choix faits (questions de la section 8 sans réponse : la proposition du document)

1. (répondu) RJ45 accessible ; pas d'adaptateur USB-Ethernet.
2. **Un pilote par interface** (`usbnet`, `genet`, `wifi`), comme proposé.
3. **Wi-Fi du noyau élagué** avant d'avoir marché en service (il n'avait jamais marché).
4. **Clés en clair** dans `wifi.txt` (comme Onyx) ; jamais écrites au journal ni rendues par
   le service (`CONNUS` : SSID, priorité, sécurité seulement).
5. **`tryboot`** : `reboot tryboot` (drapeau `SET_REBOOT_FLAGS` du firmware) ; **chien de garde
   du noyau : pas fait**.
6. Serveurs d'accès à distance **lancés par défaut** (lignes de `services.txt` ; `build.ps1 sd`
   les ajoute à la carte) ; **pas** de limite au réseau local (pas de mot de passe non plus :
   décision de l'utilisateur).
7. **vncd avant rdpd** (rdpd fait ensuite : 10.7).
8. **DHCP seul** : pas de `/etc/net.txt` (ni IP fixe, ni nom d'hôte).
9. **L'heure vit dans netd** (op 16 `NET_OP_TIME`, `net_time` de NetKit) et dans
   `/etc/clock.cfg` (le décalage déjà lu par la barre et l'Horloge, écrit après chaque
   synchronisation) : pas d'appel noyau. **`pays=`, `fuseau=`, `ntp=` dans `options.txt`**.

### 10.3 Écarts avec le document

* **netd n'a pas un seul thread** : la pile tourne dans un thread (anneaux, minuteries), mais
  les requêtes sont servies par **24 threads** qui attendent eux-mêmes (connect, recv, accept,
  DNS, ping), sans le verrou de la pile, comme les appels 40-52 du noyau : la pile du noyau a
  été reprise presque telle quelle. Les « réponses différées » sont remplacées par cette attente
  bornée à 25 s (`E_AGAIN` : NetKit redemande tant que le délai demandé n'est pas écoulé). Un
  thread de fond lit les fichiers et parle à notifyd.
* **Pas d'avis `IF_SONNETTE`** (l'op 22 est acceptée, sans effet) : le thread de la pile dort dans le
  service `net.rx` quand tout est vide, après avoir posé `NR_SLEEP` dans chaque anneau ; le pilote qui
  pose une trame voit ce drapeau et lève `NR_SIG_RX` (`netif_rx_put`). Sous charge, aucun appel. Elle
  dort jusqu'au prochain temporisateur (`net_wait_ms`) ; pendant une longue attente, `net_long` fait
  réveiller la pile par chaque requête, qui a pu armer un temporisateur plus proche.
* **Boucle locale** : `ip_output` rend à `netd` lui-même ce qui va vers 127.0.0.0/8 ou sa propre adresse
  (`ip_is_local`), par `lo_ring` (256 trames de 2 Ko, sans passer par une interface ni par ARP),
  vidée en tête de boucle par `lo_drain`. L'adresse source suit (`ip_src`) : 127.x vers 127.x, `net_ip`
  sinon. `dns_resolve` rend 127.0.0.1 pour `localhost`. `connect`, `bind`, `accept` et `ping` y
  passent ; `posixtest net` y fait passer 2 Mo vérifiés. Le chemin ne dépend pas d'une interface : netd
  en C le fait tourner sur PC sans aucune interface (`netdtest`, 12/11).
  **Défaut de l'asm, corrigé dans netd en C (12/11)** : une connexion locale perdue « une fois sur deux »
  ne venait pas de la boucle locale mais de `op_accept` : un `accept` en attente (25 s) d'un process mort
  ou d'un socket fermé continuait de regarder la même place de la table ; reprise par l'écoute d'un autre
  process (même place, état `LISTEN`), il lui volait sa connexion et la donnait au pid mort (connexion
  jamais servie, socket jamais rendu). Le C vérifie à chaque tour que le socket est encore à l'appelant
  (`sko_find`), aussi dans les attentes de `send` et `connect`. Voir docs/etude/PC-PILOTES.md, « Réseau et
  accès distant en C ».
* **Une seule adresse à la fois** : l'interface active (lien monté, plus haute priorité) a le
  DHCP ; quand elle change, l'adresse est oubliée et le DHCP relancé (comme `netif_set`). Pas
  de DHCP par interface, pas de renouvellement du bail (comme avant).
* `WS_OP_SCREEN` existait déjà (taille de l'écran) : l'op de capture s'appelle
  **`WS_OP_SNAPSHOT`** (13) ; elle n'est pas réservée aux programmes de `/sys` (le noyau ne
  marque pas le message).
* vncd : **Raw seulement** (pas de CopyRect).
* Wi-Fi : `proto=` et `key_mgmt=` sont lus et ignorés (le firmware choisit WPA/WPA2 d'après le
  balayage) ; les commentaires de `wifi.txt` sont perdus quand le service le réécrit ; une
  copie `wifi.bak` est écrite d'abord (pas de renommage dans le protocole des fichiers).
* Les sous-commandes de `wifi` passent à l'anglais (`join`, `leave`, `known`, `forget`,
  `priority`, `country` ; `connecter` et `quitter` restent acceptés).

### 10.4 TLS (étape 13) : OpenSSL

Le TLS du système est **OpenSSL** ([OPENSSL.md](OPENSSL.md)), lié en statique dans curl, WebKit et
Jet, avec les certificats vérifiés par `/etc/ca-bundle`. TLSKit (mbedTLS, certificats non vérifiés)
et son essai `httpsget` ont été retirés le 30/10/2026. **Les programmes en assembleur n'ont plus de
TLS**.

### 10.5 Essais sous QEMU (`tools/qemu_drive.py --fwd`, `tools/armpi_remote.py`)

* `ping` sans argument (passerelle et `example.com`) ; `ping HOTE [N]` (N pings, 4 par défaut, et le
  bilan), `ping -t HOTE` (jusqu'à Ctrl+C) ; `httpget`, `httpd` vu de l'hôte, navigateur,
  `dltest` 4 Mo (somme juste), `ultest` 300 Ko (motif juste) ; NTP ; démarrage complet après
  l'élagage.
* telnet : `pwd`, `ls`, `hello un deux`, `cd`, `mem`, une commande inconnue (code −2) ;
  ftp (`ftplib`) : racine (volumes), `CWD` relatifs et absolus, `LIST`, `NLST`, `SIZE`,
  `RETR`, `STOR` de 300 Ko relu identique, `XCRC` égal au CRC32 du PC, `MKD`, `DELE` ;
  `screenshot` puis `RETR` ; `reboot` (QEMU redémarre).
* VNC : capture 1024×768 en 8 et 32 bits, clics (fermer Bienvenue, ouvrir le Terminal),
  touches (`ls` + Entrée).
* Débit d'émission sous QEMU : **≈ 50-80 Ko/s** (le DWC2 émulé envoie `usb-net` en pleine
  vitesse) : une image VNC entière prend 18 s en 8 bits. La réception va à ≈ 800 Ko/s. Sur le
  Pi, l'Ethernet (GENET) n'a pas cette limite.
* Wi-Fi simulé (`/sys/svc/wifi test` dans `startup.txt`) : menu de la barre, connexion à
  un réseau connu, clé saisie pour un inconnu, applet (état, listes, priorité, oubli),
  lecture de `wifi.txt` avec les anciennes clés, commentaires, guillemets, `#` dans une clé.

### 10.6 À essayer sur le PocketTerm

1. `.uild.ps1 sd E:` (ajoute à la carte les lignes de `services.txt` et `drivers.txt` sans
   toucher aux réglages) ; retirer `no_wifi` / `no_ethernet` d'`options.txt` s'ils y sont ;
   RNG200 : actif par défaut depuis l'essai sur le PocketTerm (il répond) ; `no_rng200` le coupe.
2. Journal (`/journal.txt`, ou `cat` par telnet) : `hwmanager : carte, révision ...`,
   `hwmanager : soc:genet -> pid`, `genet : Ethernet GENET v5 prêt, MAC ...`, `netd :
   interface eth0`, `genet : lien 1000 Mb/s ...`, `NET : DHCP ok, adresse ...`, `netd : NTP
   ...`, `Aléa : ...` (RNG200), `wifi : N réseau(x) connu(s)`, `WIFI : puce 00004345 ...`
   (docs/WIFI.md pour la suite), `wifi : connexion automatique à ...`.
3. Câble RJ45 : `ping`, puis depuis le PC `python -I tools/armpi_remote.py telnet IP "mem"`,
   `... ftp IP list /SD0/etc`, `... vnc IP capture.png`, `/bin/curltest https://example.com/`.
4. Sans câble : le Wi-Fi seul (`wifi`, `wifi scan`, l'applet, le menu de la barre).
5. Client telnet de Windows : `telnet` puis `set localecho`, `open IP` (le serveur n'a pas
   d'écho ni d'édition de ligne) ; PuTTY en Telnet fonctionne tel quel.
6. **rdpd** (10.7) : `python -I tools/rdp_test.py IP --capture ...` puis le vrai client
   **Onyx Remote** (`pc/OnyxRemote` d'Onyx) vers `IP`, port 3390 : fenêtres avec et sans
   cadres Onyx, 16 et 32 bits, bureau coché ; clic, saisie (Bienvenue, Terminal : `ls`,
   Ctrl-C), Entrée, flèches ; fermer une fenêtre depuis le PC ; la déplacer ; la passer devant
   (clic sur une fenêtre couverte sur le Pi) ; débrancher le câble 20 s puis le rebrancher
   (le client se reconnecte, rdpd prend le nouveau client) ; débit d'une fenêtre animée.

### 10.7 rdpd (étape 12)

* **Serveur** `/sys/svc/rdpd` (ligne de `services.txt`, ajoutée aussi par `build.ps1 sd`),
  port 3390, protocole d'Onyx (`user/BinUtils/rdpd.c`) **sans rien changer au client** Onyx
  Remote : salut `ONYXRDP1` + largeur, hauteur, **96** (le client y lit la version de l'ABI
  d'Onyx et veut au moins 56 : 96 convient aux deux lectures, « DPI » du §5.4) ; options du
  client 1 (16 bits), 2 (sans cadres), 4 (pipeline : `CAPS` protocole 2, 3 rondes en vol) ;
  messages `WIN`, `GONE`, `ZORDER`, `PIXELS`, `END`, `SCREEN`, `CAPS`, `PING` (client en
  pipeline silencieux 2 s ; fin de session après 12 s sans rien), `CURSOR` (la flèche, une
  fois) ; entrées `READY`, `PTR`, `KEY`, `CHAR`, `RAISE`, `CLOSE`, `DESKTOP`, `PONG`, `MOVE`.
* **Rondes** : une par crédit, seulement si quelque chose a changé ; `WS_OP_WIN_LIST`, puis pour
  chaque fenêtre dont la génération du contenu a bougé, lecture par bandes (`WS_OP_WIN_READ`
  dans le tampon partagé d'Elegant), comparaison par carrés de 64 × 64 avec la copie du client,
  les carrés changés côte à côte envoyés en un rectangle ; le cadre (deux copies, 32 bits) quand
  sa génération bouge. **LZ4** (codeur d'Onyx, en assembleur) quand il raccourcit, sinon brut ;
  16 bits RGB565 si demandé, sauf cadres et fenêtres `WF_ALPHA`. Drapeaux d'Onyx : sans cadre
  1, fond 2, dessus 4 (les mêmes bits que `WF_*`), `ALPHA` 32 ; état 1 (au clavier), 4
  (réduite).
* **Entrées** : pilote virtuel de HIDManager (comme vncd) ; le pointeur revient à sa place
  (la fenêtre + le point ; au clic, `WS_OP_RAISE` d'abord si elle n'a pas le clavier) ;
  `CHAR` = caractère déjà traduit (appui + relâche ; Ctrl + lettre : 1..26 → la lettre, Ctrl
  tenu) ; `KEY` = touches spéciales et modificateurs (table de vncd).
* **Écarts** :
  - **Pas d'op curseur** (`WS_OP_CURSEUR`) : Elegant n'a que la flèche, rdpd l'annonce une fois.
  - Ops nommées en anglais : `WS_OP_WIN_LIST` (14 ; `WS_OP_LIST` 7 reste tel quel pour le
    dock), `WS_OP_WIN_READ` (15), `WS_OP_WIN_MOVE` (16), `WS_OP_WIN_CLOSE` (17) ; **pas
    réservées à `/sys`** (comme `WS_OP_SNAPSHOT` : le noyau ne marque pas le message).
  - Les fenêtres `WF_BACK` (fond d'écran) ne sont pas dites une à une (le client ne les montre
    pas) : elles sont dans le **bureau** (`0xFFFFFFFF`, composé par Elegant : fond + couche du
    fond), envoyé seulement si le client le demande.
  - Pas de `COPY` (option 8 ignorée : le client envoie les pixels), pas de sondes `PING`
    rapprochées après une perte (seulement le `PING` d'inactivité), pas de mode PocketUI ni
    plein écran (Elegant n'en a pas), pas de journal de statistiques.
  - Un nouveau client prend la place de l'ancien (`net_accept` sans attente toutes les
    500 ms), sans thread d'acceptation.
  - `malloc` d'AppKit n'a pas de `free` : la copie du contenu d'une fenêtre est gardée par sa
    place (34) et réutilisée ; elle n'est remplacée (l'ancienne perdue) que pour une fenêtre
    plus grande.
* **Essais (QEMU)** : `tools/rdp_test.py` (poignée de main, une ronde, contenu de la fenêtre
  de devant comparé à une capture : 47 564 / 47 600 points égaux pour Bienvenue (le pointeur),
  91 200 / 91 200 pour le Terminal ; clic + texte + Entrée : `ls` tapé dans le Terminal, ses
  pixels reviennent ; 16 bits) ; **`Connection.cs` et `Lz4.cs` du vrai client**, copiés tels
  quels dans un petit programme console (.NET 4.8, hors du dépôt) : 0 message abîmé, pipeline
  (3 en vol, protocole 2), `PONG`, bureau, saisie dans Bienvenue, `MOVE` (la fenêtre bouge sur
  le Pi, `WIN` revient avec la nouvelle place), `CLOSE` (Bienvenue se ferme, `GONE`), 32 et
  16 bits. La première ronde (3 fenêtres et leurs cadres) part en 1,7 s sous QEMU. Le client
  graphique Onyx Remote se compile (SDK .NET 10) mais n'a pas été lancé (interface à piloter à
  la main).

## Performances du Wi-Fi (30/10/2026)

Mesures sur le PocketTerm, `/bin/tcpbench` et `tools/tcpbench.py` : aller-retour et débit TCP
sans disque, avec les compteurs de `NET_OP_STATS` (temps par trame, tours du pilote, retransmissions,
état de la liaison). Le Wi-Fi varie beaucoup : plusieurs tours, la médiane.

| Étape | Aller-retour | Le Pi envoie | Le Pi reçoit |
|---|---|---|---|
| Référence | 10,5 ms | 0,72 Mo/s | 0,64 Mo/s |
| Écritures SDIO : 2 cycles SD, sans les 2 µs de plus | 6,1 ms | 1,60 | 1,64 |
| + 5 GHz d'abord, sondage par `Intpend`, bus à 50 MHz, `ampdu_tx` 0, *frame bursting* | 2,1 ms | 2,49 | 2,37 |
| + tampons et fenêtre TCP de 64 Ko | 2,4 ms | 4,77 | 3,72 |
| + RTO minimal de 1 s | 3,0 ms | 5,07 | 4,10 |
| + NewReno, retransmission rapide, accusés retardés | 3,0 ms | 4,63 | 3,80 |
| + *window scaling*, tampons de 256 Ko (deux séries de 6 tours) | 2,1 à 2,6 ms | 4,55 à 5,80 (8,75 au mieux) | 6,66 à 7,83 (8,76 au mieux) |
| + cœur 0 libéré (`hdmiaudio` y prenait 84 %, ABI.md, 8 tours) | 3,0 ms | 7,56 (10,02 au mieux) | 5,84 (9,19 au mieux) |
| Essai du 31/10, sans les sondes (16 tours, en alternance avec la ligne suivante) | 2,3 ms | 1,21 (0,03 à 6,69 ; 2 à 3 RTO par tour) | 2,29 |
| + sondes de fin de rafale (16 tours) | 2,2 ms | 5,97 (1,02 à 8,29 ; moins de 0,5 RTO par tour) | 2,62 |
| + banc corrigé (8 tours) | **3,0 ms** | **6,60** (1,92 à 7,77) | **5,18** (1,38 à 6,32) |
| Sans sondage, interruption SDIO (quatre séries de 6 tours, médianes) | 2,0 à 3,0 ms | 6,3 à 8,9 | 4,8 à 8,6 |

Le même jour, 40 pings et 5 connexions FTP après chaque redémarrage (A/B, option `no_irq`) : 7 et 2
pings perdus, FTP 5/5 avec l'interruption ; 31 et 28 perdus, FTP 3/5 et 5/5 sans elle. Une série de
6 tours a donné 9,63 et 9,29 Mo/s, mais sur une version en sondage installée par erreur (`reboot` non
exécuté) : état non contrôlé, à ne pas retenir sans refaire la mesure.

* **L'économie d'énergie de la puce** : `WLC_SET_PM` donné avant la connexion ne suffisait pas : la
  puce y revenait selon les démarrages (aller-retour de 130 à 400 ms, l'intervalle des balises, avec
  un Pi inoccupé). Elle est coupée à nouveau après la connexion, et lue toutes les 2 s dans les
  compteurs. C'était la cause des coupures et des mesures incohérentes de la journée.
* **Connexion visée (09/12/2026)** : chez l'utilisateur, le Pi recevait 0,3 Mo/s, en 2,4 GHz (canal 11,
  -71 dBm, débits de 5,5 à 21,5 Mb/s), alors que son réseau était visible en 5 GHz à -66 dBm (canal 42) et le
  pays réglé (BE). L'essai en 5 GHz forcé, sans cible, échouait en 2 s (« aucun réseau », statut 3 de
  `SET_SSID`) ; la reprise sur toutes les bandes laissait la puce choisir, et elle prenait le 2,4 GHz. Le
  pilote vise maintenant le point d'accès du dernier balayage (BSSID et canal de contrôle en 20 MHz, les
  `wl_join_params` de brcmfmac) ; le balayage garde pour chaque réseau son point d'accès 5 GHz s'il passe
  -78 dBm (comme le pilote du PC) ; sans balayage, le 5 GHz forcé, puis un balayage et la connexion visée,
  puis toutes les bandes. Journal : « point d'accès visé, canal N, -X dBm ».
* **La puce est remise à zéro au démarrage** (`WL_ON`, ligne 129 du firmware) : `reboot` ne l'atteint pas.
* **5 GHz d'abord** : même SSID sur les deux bandes, `WLC_SET_BAND` à 5 GHz pour le premier essai ;
  un échec rend le choix à la puce. Le canal est au journal.
* **Pas de cœur réservé** : essayé (thread de la puce seul sur le cœur 3), aucun gain mesurable sur
  six tours avec et sans, donc retiré. `netd` et les pilotes restent des process séparés.
* Le sondage serré doit passer par `Intpend` (une commande courte) : sans cela, marteler `INTSTATUS`
  sur le bus interne fait tomber le débit.
* **TCP de `netd`** : contrôle de congestion NewReno, retransmission rapide, RTO minimal de 1 s (200 ms
  provoquait de fausses expirations avec les accusés retardés de Windows), un accusé pour 8 segments
  pleins (20 ms au plus), *window scaling* (décalage 3), sondes de fin de rafale (plus bas).
* Le débit suivait la fenêtre : 16, 32, 64 Ko donnaient 2,5, 3,2, 4,8 Mo/s. Le pilote passe 99 % de
  ses tours à vide : le passage par l'anneau entre pilote et `netd` n'est pas la limite.
* **Pourquoi le débit était irrégulier (31/10) : les accusés du PC, pas nos données.** Trace de chaque
  segment dans `netd` : au moment du silence, 130 Ko en vol (la fenêtre du PC) ; 1 s plus tard le RTO
  renvoie le premier segment et, 7 ms après, l'accusé couvre **tout** : le PC avait tout reçu. Le PC
  ne parle plus (il n'a plus rien à accuser), le Pi attend : c'est une coupure de quelques dizaines de
  millisecondes qui coûte 1 s, et aucun accusé dupliqué ne peut exister, d'où `rapides` à 0.
* **Ces coupures ne viennent ni de `netd` ni du pilote `wifi`.** Le sens PC vers Pi s'interrompt par
  tranches de 100 à 200 ms, environ une par seconde, 2 à 55 % du temps selon le moment, au repos comme
  en charge. Sondes ICMP numérotées : sur 184 perdues, aucune n'a atteint `netd`. Le pilote lit tout ce
  que donne la puce (`rx_n` égale le compte de `netd`). Pendant ces coupures l'UDP du Pi vers le PC passe
  (5253 datagrammes sur 5254) et les balises arrivent (98 sur 100). Sans effet : `roam_off`, `ampdu_rx` 0,
  `txbf_bfe_cap` 0, ni plus aucune lecture périodique de la puce. Depuis le Pi : 12 pings sur 12 vers
  la box et chaque appareil de la maison, mais 9 sur 12 vers le PC. Depuis le PC : 0 % vers la box et
  le décodeur (sans doute en câble), 5 à 65 % vers ce qui est en Wi-Fi, même Pi éteint ; un
  second PC identique fait pareil. Restent en cause le relais de la box entre deux appareils en Wi-Fi,
  ou le couple Intel AX201 et Windows de ces deux PC : non tranché, il faut un autre appareil que ces PC.
  Une télé ou une imprimante en veille répond mal : seule la cible Pi (`PM` 0) est probante.
* **Sondes de fin de rafale** (idée de RFC 8985, TLP) : pour ne plus payer 1 s, `tcp_timers` renvoie le
  dernier segment au bout de max(2 × SRTT, 60 ms), puis du double, quatre fois au plus avant le RTO. Un
  segment déjà reçu force un accusé immédiat ; la fenêtre de congestion n'est pas touchée (rien n'est
  perdu), et aucune sonde pendant une récupération. Compteur `sondes` de `NET_OP_STATS` : 0 à 29 par tour.
  Le RTO minimal reste à 1 s.
* **Réception** : le PC perd ses propres segments dans les mêmes coupures et se rattrape seul, à son
  rythme : on n'y peut rien côté Pi (`netd` ne proposait pas SACK ; fait le 19/12/2026, plus bas).
* **Banc** : `tcpbench` ne servait qu'une connexion à la fois et s'arrêtait sur le RST du client. Ce RST
  perdu dans une coupure, le tour suivant restait en attente : 0,06 Mo/s en réception (les 256 Ko de
  fenêtre en 5 s) et « compteurs illisibles » n'étaient pas des mesures. `S` prend maintenant une durée.

## TCP de netd : SACK et reprise des pertes (19/12/2026)

Mesure de l'utilisateur sur le ZBook (speedtest dans Jet, même PC, même Wi-Fi) : Windows 195,5 Mb/s en
réception et 7,4 Mb/s en envoi, Korin 67,7 et 0,9. L'envoi de Windows dit que la ligne de la box monte à
7,4 Mb/s : là, le goulot est la box, pas le Wi-Fi, et c'est le comportement de TCP devant un goulot (file
d'attente qui déborde, pertes en rafale) qui fait la différence.

**Banc sur l'hôte** (`tools/nettest/tcpsim`, `sh tools/nettest/tcpsim/run.sh`) : `stack.c` compilé tel quel
pour Linux, face à un pair TCP simulé qui se conduit comme Linux (accusé toutes les 2 trames, SACK, RTO de
200 ms au moins, NewReno avec SACK), à travers un goulot (débit, file d'attente en trames, perte en queue),
un délai et des pertes au hasard ; horloge simulée, minuteries de netd toutes les 10 ms comme `netd.c`.
Chaque octet est vérifié à sa place dans le flux. `sim up` : Korin envoie ; `sim down` : Korin reçoit.

Ce que le banc a montré dans l'ancien `stack.c` :

* **Pas de SACK** : quand le démarrage lent dépasse la file de la box ou du point d'accès, une rafale perd
  une trame sur deux ; sans SACK, l'émetteur (le serveur, ou netd en envoi) ne répare qu'**un trou par
  aller-retour**. Téléchargement à 200 Mb/s, aller-retour 20 ms, file de 200 : 0,29 Mb/s pendant 20 s,
  puis 190 Mb/s.
* **4 plages hors ordre** seulement en réception : au-delà, les données reçues n'étaient pas suivies et
  devaient être renvoyées.
* **Un segment qui comble un trou** pouvait attendre l'accusé retardé (20 ms et plus), alors que
  l'émetteur en récupération l'attend (RFC 5681 §4.2).
* **RTO d'1 s au moins** : une perte sans trois accusés dupliqués arrêtait l'envoi une seconde ; après
  une expiration, un trou par aller-retour.
* **La fenêtre de congestion** grandissait d'un MSS par accusé en évitement de congestion, donc deux fois
  moins vite face à un récepteur qui accuse une trame sur deux.

Changé (`stack.c`, `netd.h`) :

1. **SACK (RFC 2018)** proposé dans nos SYN, accepté dans le SYN-ACK si le pair le propose. En réception :
   les accusés seuls portent jusqu'à 4 blocs, d'abord celui du dernier segment hors ordre ; 64 plages hors
   ordre au lieu de 4, fusionnées quand elles se touchent ; accusé immédiat quand un segment comble un trou.
2. **Émission avec SACK (RFC 6675, simplifié)** : les plages du pair (256 au plus, triées), la récupération
   rapide au 3ᵉ accusé dupliqué ou dès 3 MSS acquittés par SACK ; les octets sans SACK sous la borne de
   perte (3 MSS acquittés au-dessus) sont renvoyés dès que le « pipe » (ce qui est encore sur le réseau)
   passe sous la fenêtre de congestion, qui reste au seuil pendant la récupération. Sans SACK chez le pair :
   NewReno comme avant.
3. **Après une expiration** : démarrage lent, et tout ce qui était en vol sans SACK est renvoyé à mesure que
   la fenêtre s'ouvre (comme Linux), au lieu d'un trou par aller-retour.
4. **RTO de la RFC 6298** : SRTT + max(4 × RTTVAR, 200 ms), 300 ms au moins (au lieu de 2 × SRTT + 50 et
   1 s au moins). Les 200 ms couvrent les accusés retardés de Windows (la raison de l'ancien minimum).
5. **Évitement de congestion en octets acquittés** (RFC 3465) ; plus de petit segment envoyé tant que des
   données sont en vol (la fenêtre qui grandissait de quelques octets par accusé faisait partir des
   segments de quelques dizaines d'octets).

Le banc, 5 graines, 15 s, moyenne dès la première seconde (Mb/s) :

| Sens, goulot, aller-retour, file, pertes au hasard | Avant | Après |
|---|---|---|
| envoi, 7,4 Mb/s, 20 ms, 64 trames, 0 % | 6,89 | 7,12 |
| envoi, 7,4 Mb/s, 20 ms, 400 trames, 0 % | 4,87 | 7,12 |
| envoi, 7,4 Mb/s, 20 ms, 64 trames, 0,5 % | 3,88 | 6,92 |
| envoi, 7,4 Mb/s, 20 ms, 64 trames, 2 % | 2,01 | 4,55 |
| réception, 200 Mb/s, 20 ms, 128 trames, 0 % | 82,06 | 175,21 |
| réception, 200 Mb/s, 15 ms, 128 trames, 0,05 % | 9,47 | 45,92 |
| réception, 400 Mb/s, 10 ms, 256 trames, 0,1 % | 39,95 | 43,99 |

En réception avec des pertes au hasard, le débit reste borné par le contrôle de congestion du serveur
(formule de Mathis : 31 Mb/s à 0,05 % et 15 ms) : seul le serveur y peut quelque chose.

**Pilote Wi-Fi du PC** (`iwl`) : une trame reçue n'est plus jetée quand l'anneau vers netd (64 places) est
plein ; `netif_rx_put_wait` cède le processeur à netd 2 ms au plus (la puce garde les trames suivantes
dans ses 512 tampons). Une perte locale coûtait au serveur la moitié de sa fenêtre.

**Pas vérifié** : sur le ZBook et sur le Pi (même `netd`). Le banc ne remplace pas le vrai Wi-Fi : comparer
au speedtest de Jet, puis séparer le navigateur du reste avec `tcpbench` (le ZBook) et
`python -I tools/tcpbench.py ADRESSE` (le PC Windows du même réseau), dans les deux sens. Compteurs affichés
par `tools/tcpbench.py` : `rtx` (expirations) devrait rester rare, `frtx` compte maintenant aussi les
récupérations par SACK, `ooofull` (plages hors ordre non suivies) devrait rester à 0.
Si le Pi montre de fausses expirations avec un PC Windows (le cas du 30/10), remonter `TCP_RTO_MIN`.
Émission agrégée (A-MPDU) dans `iwl` le même jour : la puce ouvrait déjà les sessions d'elle-même (TLC), mais le
pilote ne rendait pas les places des trames agrégées (notification de block ack ignorée), d'où des attentes de
200 ms et des trames jetées en émission ; voir `docs/etude/PC-PILOTES.md`, « l'émission agrégée ». Puis l'A-MSDU
à l'émission (les trames d'un même tour groupées dans une MPDU, si la puce le permet ; `amsdu=0` dans
`/etc/iwl.txt` pour l'enlever), et 802.11ax (HE) quand le point d'accès l'offre (`norme=ac` pour s'en passer).

**Deuxième mesure de l'utilisateur (19/12, ZBook)** : envoi **4,5 Mb/s** (contre 0,9 ; Windows 7,4), réception
**62,7 Mb/s** (contre 67,7 ; Windows 195,5) : l'envoi a suivi, la réception non. Elle ne bouge pas avec les
changements de TCP : la limite est ailleurs (débit du point d'accès vers la puce, trames perdues avant netd,
réordonnancement, ou le navigateur lui-même). Pour la trouver, `iwl` écrit au journal, toutes les 10 s tant que
la réception dépasse 1 Mo, une ligne « réception : X Mb/s sur 10 s (N trames), débit du point d'accès …, signal …
; jetées : anneau de netd, sécurité, doublons ; réordonnancement : retenues, anciennes, doublons, réserve pleine ».
À lire pendant le speedtest :
* « débit du point d'accès » bas (HT, MCS faible, 20 MHz) : la radio ; 802.11ax et la largeur aident ;
* « anneau de netd » au-dessus de 0 : netd ne suit pas (processeur) ;
* « réserve pleine » au-dessus de 0 : trames remises dans le désordre par le pilote (réserve portée de 256 à 512) ;
* rien de tout cela et Mb/s du pilote proche du speedtest : le serveur ou le navigateur ; comparer avec `tcpbench`
  (`python -I tools/tcpbench.py ADRESSE` depuis le PC Windows) et `wget -O /dev/null http://…` dans le shell.

## Wi-Fi du Pi : réception en une commande, émission agrégée (20/12/2026)

Mesure de l'utilisateur après armpi 2026.11.62 (SACK de `netd`) : **60 à 90 Mb/s** en réception (10 Mo/s au mieux),
contre 3,8 à 5,8 Mo/s au banc fin octobre. SACK est donc déjà sur le Pi : c'est `netd`, le même que sur le PC.
Reste le pilote `wifi` (asm, `src/svc/wifi/`), où la puce (CYW43455, FullMAC) décide seule de l'agrégation :
* **réception agrégée (A-MPDU)** : celle du firmware, jamais coupée (`ampdu_rx` 0 n'avait rien changé le 31/10) ;
* **le bus SDIO** est en PIO (un mot de 32 bits à la fois) à 50 MHz sur 4 bits : 25 Mo/s bruts. Chaque trame reçue
  coûtait **deux** commandes CMD53 : l'en-tête SDPCM (12 octets), puis le reste. Vers 10 Mo/s, cela fait environ
  6 700 trames et 13 400 commandes par seconde. Or l'en-tête donne déjà la longueur de la trame suivante (octet 6,
  en unités de 16 octets) quand la puce l'a en file : `wl_rx_frame` la lit alors **en une seule commande**, comme
  brcmfmac (`len_nxtfrm`). Si la trame est plus longue que l'annonce, le reste est lu ensuite. Une erreur remet à
  zéro la longueur annoncée. Au journal, une fois : « réception en une commande par trame (longueur annoncée par
  la puce) ». Sans cette ligne, le firmware ne donne pas la longueur et rien n'a changé ;
* **émission agrégée (A-MPDU)** : `ampdu_tx` était à 0, d'après la recette d'Onyx (« des trames se perdent après
  l'accusé de réception »), jamais mesurée ici. Elle est remise (journal : « émission agrégée (A-MPDU) »). Elle sert
  l'envoi, et aussi la réception : les accusés TCP partent groupés. `ampdu_tx=0` dans `/etc/wifi.txt` revient à
  l'ancien réglage (journal : « émission sans agrégation (ampdu_tx=0) »). La puce ne l'accepte qu'avant `WLC_UP` :
  il faut redémarrer. Le service garde la ligne quand il réécrit le fichier.

Au passage : les clés de `wifi.txt` qui contiennent `_` ne pouvaient pas être reconnues (la mise en minuscules
faisait de `_` le caractère 0x7F). Et `wifi country` en simulation (`/sys/svc/wifi test`) faisait tomber le service
(pas de puce, tampon nul). Essai QEMU (simulation) : `AMPDU_TX=0 # essai` est lu, puis réécrit `ampdu_tx=0` par
`wifi priority`. Sans la ligne, rien n'est écrit.

**Pas vérifié sur le Pi** : QEMU n'a pas la puce, donc ni la lecture en une commande ni l'émission agrégée n'ont
tourné. À regarder : les deux lignes du journal ci-dessus, puis le débit (speedtest, `tcpbench`). Si les pertes de
la recette d'Onyx reviennent (envoi irrégulier, `rtx` qui monte dans `tools/tcpbench.py`), mettre `ampdu_tx=0`.
Si la réception casse (trames incohérentes, DHCP qui n'aboutit plus), c'est la lecture anticipée : revenir à
armpi .62.

**armpi 2026.11.63 cassé (20/12)** : le pilote tombait à la mise en route, juste après l'heure du message
« émission agrégée » (faute à l'adresse 0, trois relances par hwmanager puis abandon). Le message était choisi
dans `x0` avant `stamp`, qui ne garde pas `x0`. Corrigé dans la version suivante. La simulation QEMU ne passe pas
par `wl_setup`, d'où l'erreur passée inaperçue.

**Réparer sans réseau** : sur le Pi de l'utilisateur, `/` est en ext4 (Windows ne l'écrit pas), seul `/boot` est en
FAT32. `init` (module de `/boot`) lit maintenant un module `fix.txt` s'il existe (lignes « module /chemin ») et
recopie chaque module nommé vers ce chemin de `/`, avant init2, une seule fois (le texte appliqué est gardé dans
`/etc/bootfix.done`). `python3 -I tools/pi/mkfix.py SORTIE /sys/svc/wifi=build/sdroot/sys/svc/wifi` fait
`fix.txt.mod` et `fix0.mod`. Ils peuvent suivre `init` dans le même `init.mod` (`cat init.mod fix.txt.mod fix0.mod`),
sans toucher à `config.txt` : le noyau lit les modules à la suite, 16 au plus. Journal : « init : reparation
/sys/svc/wifi <- fix0 (25192 octets) -> 0 ». Essayé sous QEMU : la copie est identique au fichier donné, et un
second démarrage ne recopie rien. La prochaine mise à jour qui remplace `init.mod` retire les modules de réparation.

## Le mot de passe de l'accès à distance

telnet, FTP, VNC et RDP demandent le même mot de passe, choisi au premier démarrage (Setup) ou dans Réglages, entrée
Accès à distance. Il est dans `/etc/remote.txt` (`password = ...`), relu à chaque connexion (`src/inc/remotepw.inc`),
et n'entre dans aucun paquet. Sans lui, toute connexion est refusée. Les décisions plus haut, « sans mot de passe », sont
remplacées par celle-ci (3 novembre 2026).

| Service | Comment |
|---|---|
| telnet (23) | `Mot de passe :`, écho coupé par IAC WILL ECHO ; 3 essais, 2 s entre chacun |
| FTP (21) | `USER` libre, `PASS` vérifié ; avant, seules USER, PASS, SYST, FEAT, OPTS, QUIT et AUTH répondent |
| VNC (5900) | l'authentification VNC (type 2) : défi DES, `src/svc/vncd/des.inc` ; seuls les 8 premiers caractères comptent |
| RDP (3390) | salut `ONYXRDP2`, défi de 16 octets, réponse HMAC-SHA256 (`src/svc/rdpd/sha256.inc`) ; client : Korin Remote (`tools/remote`) |

Il n'y a pas de chiffrement : telnet et FTP font passer le mot de passe en clair. À garder sur un réseau de confiance.

**Le mode comptes (25/11/2026, E70 du plan de sécurité).** Dès qu'un compte d'uid 1000 ou plus a un mot de passe
(et que `/etc/remote.txt` ne dit pas `shared = 1`), telnet et FTP ne prennent plus le secret commun : telnet demande
`Compte :` puis `Mot de passe :` (vérifié par authd) et ouvre le shell sous ce compte ; FTP prend `USER` et son mot de
passe, et le client ne voit que le dossier du compte (`/` pour lui). Sans compte à mot de passe (le Pi, les images
d'essai), le secret commun reste, comme avant. Après 5 mots de passe faux, un service refuse tout essai pendant 30 s,
puis le double à chaque nouvel échec (dix minutes au plus). `tools/armpi_remote.py` : `ARMPI_REMOTE_USER` et
`ARMPI_REMOTE_PW`. `/etc/remote.txt` ne s'écrit qu'en uid 0 (Réglages élevé). Le compteur d'échecs vaut aussi pour VNC
et RDP.

**RDP et VNC en mode comptes (26/11/2026).**

* **RDP** : Korin Remote a un champ « Compte ». Le client répond `ONYXRDP3` avec le nom ; le serveur envoie le sel et
  le nombre de tours PBKDF2 du compte (authd `AUTH_SALT`, un faux sel stable pour un compte inconnu) ; le client
  envoie HMAC-SHA256(PBKDF2-SHA256(mot de passe), défi), vérifié par authd (`AUTH_PROOF`). Le compte doit être celui
  de la session ouverte, ou un administrateur. Le secret commun (`ONYXRDP2`) est refusé en mode comptes. Un client
  qui arrive pendant une session s'authentifie à côté ; il ne prend la place qu'une fois accepté. Essai :
  `tools/remote/rdp_account_test.py`.
* **VNC** : le défi DES ne garde que 8 caractères et ne connaît pas les comptes. VNC a donc son propre mot de passe
  (Réglages, Accès à distance, « Mot de passe VNC », 8 caractères au plus). Il est le secret `remote-vnc` du coffre,
  et `remote.txt` dit `vnc_vault = 1`. Sans lui, VNC prend le secret commun, sauf en mode comptes : il refuse alors
  toute connexion. Essai : `tools/remote/vnc_auth_test.py`.

