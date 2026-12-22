# Étude : un « Muse Gadget » comme application de Korin (Bluetooth LE)

*22/12/2026. État : étude seule, rien d'écrit. But du client : le PC sous Korin (HP ZBook Fury 17 G8) se présente
à l'appli Muse d'un téléphone Android comme un gadget, se met en service par Bluetooth LE, puis exécute ce que
Muse lui demande. Korin n'a aujourd'hui **aucun Bluetooth**.*

Sources : le SDK de Meta en lecture seule (`C:\Projects\Robot2\refs\muse-gadget-sdk`, Apache 2.0), le dossier
de l'émulateur du client (`C:\Projects\Robot2\emulateur_muse\README.md`), le code de Korin, et les pilotes
`btusb`/`btintel` de Linux 6.18.67 (copie dans WSL, `~/korin-build/linux/drivers/bluetooth/`). Ces pilotes sont
en GPL : ils servent de **référence des séquences**, comme iwlwifi pour `iwl` ([WIFI-PC.md](WIFI-PC.md)), et
aucun code n'en est repris. Aucun fichier n'a été téléchargé.

Marques : *(lu : fichier:ligne)* pour ce qui a été lu, *(mesuré)* pour ce qui a été relevé sur la machine, et
**à confirmer** pour le reste.

## 0. En bref

**Faisable, sans obstacle de principe.** Le Bluetooth ne sert qu'à la **mise en service**. Après, tout passe par
IP (HTTPS, puis WebSocket chiffré par Noise vers la VM Muse). Ce qu'il faut à Korin est donc un **petit
périphérique BLE** : une annonce, un service GATT à deux caractéristiques, l'échange de MTU, et pas d'appairage
SMP. Ce n'est pas une pile Bluetooth complète.

Le chemin le plus court passe par quatre briques :

1. un pilote USB HCI avec le chargeur de micrologiciel Intel ;
2. la partie hôte de **NimBLE** (Apache 2.0) dans un service `btd` *(mise à jour du 22/12/2026 : un hôte BLE
   périphérique écrit pour Korin à la place, § 9)* ;
3. un petit pont vers Python ;
4. un remplaçant de `ble_server.py`, environ 150 lignes, les autres modules Bluetooth du SDK étant gardés tels
   quels.

Le portage de la partie réseau du SDK est indépendant du Bluetooth. Il a **un bloquant trouvé pendant l'étude** :
le magasin de certificats de Korin contient une racine que le SDK juge compromise, et le SDK refuse alors toute
connexion (§ 2.3).

Effort : de 2 100 à 3 000 lignes de C et de Python à nous, plus NimBLE compilé, jusqu'au premier gadget mis en
service. C'est **nettement moins que le Wi-Fi du PC** (pas de supplicant ni de SoftMAC). La part incertaine est le chargement du micrologiciel Intel, qui ne s'essaie que sur le vrai ZBook
(QEMU n'a pas de Bluetooth). Il faut compter 5 à 10 allers-retours d'essai sur le ZBook (§ 5).

**Avant janvier, la voie la plus sûre n'est pas Korin.** L'étape 0 (§ 5) fait tourner le gadget Linux du SDK
**sans retouche**, sous BlueZ, sur l'un de ces supports :

- le Pi 4 avec Raspberry Pi OS (cas prévu par le SDK), **sur une carte SD à part** ;
- un Linux « live » démarré sur le ZBook.

Elle tranche la question de l'appli en quelques heures et donne les données exactes du Bluetooth Intel. Elle
demande l'accord du client pour les téléchargements.

Elle est d'autant plus utile que l'échec sous Windows a peut-être une autre cause que le nom (§ 1.3).

## 1. Ce qu'il faut savoir d'abord

### 1.1 Deux protocoles, un seul nous concerne

Le SDK décrit deux choses différentes :

| | Muse Link (« hatch link ») | musegadgets |
|---|---|---|
| Où | `linux/`, `esp32/main/link_pairing.c`, `ble_server.c`, `xplat/mg_link_setup` | `protocols/mgcommands.h` (3 176 lignes), `beken/`, `zephyr/` |
| Bluetooth | **mise en service seulement** : service `7fdd3d1c-…`, puis le gadget vit sur IP | **tout** passe par le téléphone en BLE : commandes, voix LC3/Opus, vidéo, interface, HID |
| Services GATT | un seul | musegadgets, Batterie, Device Information, Nordic UART, HOGP (qui demande un lien chiffré et lié) |

Le gadget Linux du SDK est un **Muse Link** *(lu : `linux/AGENTS.md`, tableau des modules)*. La voix, l'audio
LC3, le HID et la batterie de `mgcommands.h` concernent les gadgets sans Wi-Fi ; le client Linux n'en sert
aucun. Le présent chantier n'a donc **pas besoin d'audio Bluetooth**.

### 1.2 Le nom annoncé

- Le client Linux annonce **`MuseGadgetXXXXXX`, sans tiret** *(lu : `identity.py:79-84`)*. `XXXXXX` est la fin
  d'une adresse aléatoire, tirée une fois et gardée dans l'état du gadget. Ce n'est pas l'adresse Bluetooth de
  l'adaptateur.
- Le commentaire du même fichier dit que les applis acceptent aussi `MuseGadget-XXXXXX`, la forme des cartes
  ESP32.
- Le nom GAP (caractéristique `0x2A00`) doit être le même : BlueZ y met l'alias de l'adaptateur, et le téléphone
  lit les deux *(lu : `ble_server.py:332-333`)*.

### 1.3 L'échec sous Windows

L'appli « ne voit pas le PC » sous Windows (essai Android du 22/12). La cause donnée par le README de l'émulateur
n'est que **probable** : Windows impose le nom du PC dans l'annonce, et l'appli filtrerait sur le nom. Rien ne
prouve encore qu'une pile à nous suffise : c'est l'objet de l'étape 0.

Une autre cause est aussi plausible. L'ESP32 dit de son annonce « sûre », sans UUID ni données fabricant :
« nothing a Muse scan matches » *(lu : `esp32/main/ble_server.c:1486`)*. Le scan de l'appli regarde donc
l'UUID, l'octet de données fabricant, ou les deux. Or l'essai Windows (`relais_ble/Program.cs:92-124`) produisait
**deux annonces séparées** :

- celle du `GattServiceProvider`, avec l'UUID du service ;
- celle d'un `BluetoothLEAdvertisementPublisher`, avec les données fabricant `FF FF 00` et le nom, que Windows
  refuse.

Aucun paquet ne portait donc ensemble l'UUID et les données fabricant, comme le font l'ESP32 et le client Linux
(§ 3.1). Les deux annonces partent peut-être même de deux adresses différentes (**à confirmer**). Note : la
phrase « Clients scan by this UUID » de `mgcommands.h:115-116` vise le service musegadgets (`65E6635D-…`), pas
celui de Muse Link.

## 2. La base à porter : le gadget Linux du SDK

Le paquet Python `musegadget` 0.1.0 compte 15 353 lignes dans `src/musegadget/`. Ses dépendances déclarées sont
`cryptography>=3.3.2` et `websockets>=15` ; `sounddevice` est facultatif (extra `voice`) *(lu :
`linux/pyproject.toml`)*. Sur Linux, `dbus` et `gi` viennent de la distribution.

### 2.1 Module par module

« Tel quel » veut dire : la bibliothèque standard et ce que Korin a déjà suffisent, d'après la lecture. **Rien
n'a été essayé sous Korin.**

| Module | Rôle | Sous Korin |
|---|---|---|
| `ble_framing.py` (83 l.) | découpe et remontage des messages (`0xFE`, rang, total) | **tel quel** |
| `ble_setup.py` (381) | les commandes de mise en service derrière le GATT, sans BlueZ. Il ne demande au transport que `send_packets`, `mtu`, `disconnect` *(lu : 57-63)* | **tel quel** : c'est la jointure |
| `pairing.py` (490) | appairage v5 : ECDH P-256, HKDF-SHA256, AES-256-GCM, au niveau de l'application | **tel quel** (`cryptography`) |
| `pair.py` (220) | ouvre la mise en service et instancie `BleServer` *(lu : 154-176)* | une ligne : choisir le serveur Korin |
| **`ble_server.py` (434)** | BlueZ par D-Bus, boucle GLib, rfkill dans `/sys/class` | **à remplacer** (§ 4.4) : D-Bus et GLib n'existent pas sous Korin |
| `identity.py`, `config.py` | identité, fichiers d'état JSON, `fcntl.flock` | tel quel : `flock` est un vrai verrou de vfs *(lu : `docs/POSIX.md:632`)*. Seuls les chemins changent (`/var/lib`, `/run` → `HOME:/` ou `/etc`, **à décider**) |
| `muse_api.py`, `server_hosts.py`, `link_client.py`, `streaming.py`, `noise/` | HTTPS, WebSocket, Noise XX | tel quel (`websockets`, `cryptography`, `asyncio`, `ssl`) |
| `tls.py` | contexte TLS du magasin du système, refusé s'il contient une racine compromise | **bloquant**, § 2.3 |
| `service.py` (1 112) | `musegadget run` : reconnexion, rotation des jetons, **socket local** | à retoucher : `asyncio.start_unix_server` *(lu : 660)*, or Korin n'a pas d'`AF_UNIX` nommé (§ 2.3) |
| `executor.py`, `fileops.py` | `system.run` (`/bin/bash -c`), `file.read/write`, `device.health` | presque tel quel : `/bin/bash` existe (paquet bash), `killpg` et `setsid` aussi *(lu : `docs/POSIX.md:92`)*. Les lectures de `/proc` et `/sys` sont dans des `try` *(lu : `executor.py:419-443`)*, donc `device.health` sera pauvre sans planter. `pwd.getpwnam` et `os.getgrouplist` : **à confirmer** avec les comptes de Korin |
| `commands.py` | commandes du propriétaire (`/etc/musegadget/commands.d`) | tel quel ; le chemin est à décider |
| `network.py` | sonde réseau (`socket.create_connection`) ; SSID par `nmcli` ou `wpa_cli`, interfaces par `/sys/class/net` | la sonde marche telle quelle. Sans `nmcli`, le SSID tombe sur une étiquette fixe *(lu : 199-216)*, ce qui suffit pour la mise en service. Mieux : lire le SSID au service « wifi » de netd |
| `reaper.py` | ramasse les orphelins quand le service est PID 1 | inutile sous Korin (init2 lance les services) |
| `doctor.py` | `systemctl`, `rc-service`, `dinitctl`, `bluetoothctl` | à réécrire pour Korin, ou à ôter |
| `cli.py`, `terminal_chat*.py` | commandes ; `chat` en curses | `pair`, `run`, `info`, `unpair` marchent. `chat` est **à retoucher** : `terminal_chat.py` et `terminal_chat_ui.py` importent `curses` dès leur chargement, et **`_curses` est absent** *(lu : `docs/PYTHON-PORT.md:109`)*. L'import échoue avant tout repli texte. `send-user-msg` passe par le socket local (`cli.py:165`) |
| `voice_call.py`, `voice_audio.py`, `voice_gate.py` | appel vocal en temps réel (WAV, ou micro en direct par `sounddevice`) | le mode WAV marche tel quel. Le direct demande PortAudio, **absent** : remplacer `voice_audio.py` par AudioKit (§ 5, étape 6) |
| `video_call.py`, `rtc/` | appels vidéo, SRTP, Opus par `ctypes` (`rtc/opus.py`) | hors chantier. `ctypes.util.find_library` ne trouve rien sous Korin *(lu : `docs/PYTHON.md:232`)* |
| `wakeword*.py` | « Hey Muse », bibliothèque native du SDK | hors chantier |
| `data/` (systemd, OpenRC, dinit), `install.sh` | installation sous Linux | remplacés par un paquet Korin et une ligne de `/etc/services.txt` |

### 2.2 `cryptography` et `websockets` dans le Python de Korin

| Paquet | Demandé | Dans Korin PC | Comment |
|---|---|---|---|
| `cryptography` | ≥ 3.3.2 | **50.0.0** *(mesuré : `build/pc/python/site-packages/cryptography-50.0.0.dist-info`, `_rust.abi3.so`)* | extension Rust (pyo3) construite par `tools/python/build-rust-ext.sh` contre l'OpenSSL que `python3` exporte *(lu : `build-rust-ext.sh:22-23`, mémoire `armpi-python-rust-ext`)* |
| `websockets` | ≥ 15 | **16.0** *(mesuré : `websockets-16.0.dist-info`)* | roue pure Python *(lu : `docs/PYTHON.md:104`)* |
| `cffi` | (pour `cryptography`) | 2.0.0 *(mesuré)* | |

Deux réserves :

- Les deux paquets sont **dans l'arbre de construction**, pas essayés pour cet usage. Les suites
  `tests/hazmat/primitives` de `cryptography` sont passées sous QEMU (2 860 essais, *lu :
  `docs/PYTHON-PORT.md:371`*), mais pas avec ce SDK.
- Sur la carte, ils sont livrés par le paquet **`vibe`**, qui prend tout `site-packages`, et non par `python`
  *(lu : `tools/pkg/packages-pc.ini:607`, `:641`)*. L'appli doit donc dépendre de `vibe`, ou il faut sortir un
  petit paquet `python-crypto` (`cryptography`, `cffi`, `websockets`). **À décider.**

### 2.3 Les bloquants hors Bluetooth

1. **Le magasin de certificats.** `tls.py` refuse **toute** connexion HTTPS et WSS tant que le magasin contient
   une racine de `COMPROMISED_ROOTS` *(lu : `tls.py`, `trust_store_problem`)*. Le `skel/sd0/etc/ca-bundle` de
   Korin (121 racines) **contient « emSign ECC Root CA - G3 »**, compromise selon le SDK. Il contient aussi
   « emSign Root CA - C1 » et « emSign ECC Root CA - C3 », retirées, qui ne donnent qu'un avertissement
   *(mesuré : empreintes SHA-256 du DER comparées à la liste de `tls.py`)*. `tls.py` compare aussi
   l'empreinte de la clé (SPKI), que ce relevé n'a pas faite. Deux remèdes :
   - ôter la racine du magasin du système, ce qui est une décision qui touche tout Korin (Jet, curl, git) ;
   - donner au gadget une copie filtrée par `SSL_CERT_FILE`, ce qui ne touche que lui.

   Dans les deux cas, le tri se fait avec `tls.distrusted_name()` lui-même, pour couvrir les deux empreintes.

   **À décider par le client.**
2. **Le socket local** de `musegadget run` (`service.py:660`, `cli.py:165`). Korin n'a pas de socket `AF_UNIX`
   nommé : seulement `socketpair` *(lu : `src/lib/posix/ipc.c:9`, `socket.c:14`)*. Deux remèdes :
   - passer sur TCP en `127.0.0.1` avec un jeton dans un fichier lisible du seul compte ;
   - désactiver `send-user-msg` et `chat` dans un premier temps.
3. **L'installation** : `install.sh`, uv et les unités systemd sont remplacés par un paquet Korin et une ligne de
   `/etc/services.txt` pour `musegadget run`.

## 3. Ce que la pile Bluetooth doit offrir

Les exigences viennent de :

- la mise en service Linux : `ble_server.py`, `ble_setup.py`, `pairing.py`, `ble_framing.py` ;
- la version ESP32 : `esp32/main/ble_server.c` ;
- le contrat portable : `xplat/mg_link_setup/INTEGRATION.md` § 4.

### 3.1 L'annonce

Annonce **héritée** (« legacy », 31 octets), **connectable et scannable**, rôle périphérique.

| Paquet | Contenu | Octets |
|---|---|---|
| Annonce | Flags `02 01 06` (LE General Discoverable, BR/EDR non pris en charge) *(lu : `esp32/main/ble_server.c:1443`)* | 3 |
| | Liste **complète** des UUID 128 bits : `11 07` + `0c 24 5f cf 4e 31 46 8b cf 46 ea 38 1c 3d dd 7f` (`7fdd3d1c-38ea-46cf-8b46-314ecf5f240c`, petit-boutiste) | 18 |
| | Données fabricant : `04 FF` + société `FF FF` (non attribuée) + un octet d'état. Le client Linux envoie `00` *(lu : `ble_server.py:131-134`)* ; l'ESP32 met le bit 0 « en service » et le bit 1 « gadget sans Wi-Fi » *(lu : `ble_server.c:89-93`)* | 5 |
| | **Total** : 26 octets *(lu : `ble_server.c:1433` ; `INTEGRATION.md` : « 26 bytes »)* | 26 |
| Réponse au scan | Nom local complet `09` + `MuseGadgetXXXXXX` (16 caractères) | 18 |

Le nom ne tient pas dans l'annonce avec le reste : il va **dans la réponse au scan**, comme sur l'ESP32 *(lu :
`ble_server.c:1501-1507`)*. Ce que BlueZ fait des propriétés D-Bus du client Linux (où il range le nom, quels
Flags il pose) n'est pas visible dans le SDK. La pile de Korin reproduira la forme de l'ESP32. Intervalle : le SDK n'en impose pas pour l'annonce de mise en service
seule. 100 à 150 ms est la valeur que l'ESP32 prend pour son annonce musegadgets tant qu'elle alterne avec
celle de la mise en service *(lu : `ble_server.c:1470-1474`)* ; la reprendre est un choix, **à confirmer** à
l'étape 0.

### 3.2 Le serveur GATT

| | UUID | Propriétés | Sécurité |
|---|---|---|---|
| Service primaire | `7fdd3d1c-38ea-46cf-8b46-314ecf5f240c` | | |
| RX (le téléphone écrit) | `4d593029-28a2-4a6e-a1f0-3c2d5e8f9b01` | Write **et** Write Without Response | ouverte |
| TX (le gadget notifie) | `d75dc4ca-7b2b-4e9c-8f0a-1d2e3f4a5b6c` | Read, Notify, avec son **CCCD** | ouverte |

*(lu : `ble_server.py:54-56`, `338-342` ; `INTEGRATION.md` § 4)*. Il faut aussi les services obligatoires de toute
pile : GAP (nom `0x2A00`, apparence) et GATT (Service Changed). Une lecture de TX rend la dernière valeur
notifiée.

### 3.3 MTU, tailles et cadence

- Le client Linux suppose d'emblée une MTU de **163** (paquets de 160 octets + 3), car « phones running the Muse
  app negotiate at least that » *(lu : `ble_server.py:65-67`)*. Il reprend la MTU réelle dans les options de
  chaque écriture.
- La pile doit **négocier la plus grande MTU possible** (un `provision_v2` fait environ 3,5 Ko sur le fil,
  *lu : `INTEGRATION.md` § 4*) et **dire à l'application la MTU convenue**. La découpe s'en sert :
  `min(MTU - 3, 160)` *(lu : `ble_framing.py:35`)*.
- Une écriture RX fait au plus `MTU - 3` octets (Android écrit `negotiatedMtu - 3`).
- Les notifications partent **à 50 ms d'écart** (`CHUNK_STAGGER_S`), dans l'ordre : une file de notifications
  ordonnée suffit, sans débit particulier.
- Les messages font au plus 8 192 octets en 255 morceaux *(lu : `ble_framing.py:26-29`)*.
- L'appli abandonne `get_device_info` au bout d'environ **3 s** *(lu : `pair.py:64`)*, d'où une latence modeste
  entre la radio et Python.

### 3.4 L'appairage : pas de SMP

- Le client Linux met l'adaptateur **`Pairable = False`** *(lu : `ble_server.py:334`)*, et ses caractéristiques
  n'ont aucun drapeau de chiffrement.
- L'appairage « v5 » est fait **par l'application** : ECDH P-256 dans des messages JSON sur RX/TX, clés par HKDF,
  enregistrements AES-GCM, confirmation par l'appli (`confirm_app`) en mode communautaire *(lu : `pairing.py:15-25`)*.
- La pile n'a donc besoin **ni de SMP, ni de liaison (bonding), ni de stockage de clés**. Si le téléphone demande
  quand même l'appairage, la pile répond « Pairing Not Supported ».
- La sécurité est celle que le SDK annonce : protégé contre l'écoute, **pas contre un homme du milieu actif**
  *(lu : `linux/README.md`, « Set it up with Muse »)*.

### 3.5 Connexion et déconnexion

- **Une seule connexion** à la fois ; l'annonce s'arrête pendant la connexion et reprend à la déconnexion.
- La pile **remonte la déconnexion** (`on_disconnect` remet l'appairage à zéro, *lu : `ble_setup.py:160-165`*).
- L'application peut **demander une déconnexion** après un délai : 0,3 s après une erreur, 0,5 s après un échec
  *(lu : `ble_setup.py:54`, `338`)*.
- La fenêtre de mise en service dure **10 minutes** (`SETUP_WINDOW_S`), puis tout s'arrête. Le nom GAP et l'état
  de l'adaptateur sont rendus à la fin.

### 3.6 Ce qui n'est pas demandé

Pour ce chemin, il ne faut pas :

- l'audio Bluetooth (ni LE Audio, ni LC3, ni SCO) ;
- le HID (HOGP) ;
- les services Batterie, Device Information et Nordic UART ;
- l'annonce étendue, le rôle central ;
- le Bluetooth classique (BR/EDR).

Ces éléments ne serviraient que pour imiter un **gadget musegadgets sans Wi-Fi** (`mgcommands.h`), où la voix
passe en LC3 sur GATT. Ce serait un autre chantier, bien plus gros : HOGP demande SMP et la liaison
(`mgcommands.h:863-864`).

### 3.7 Ce que l'appli exige : à confirmer

L'appli Muse n'est pas dans le SDK (`android/` ne contient que des essais et LC3), donc ses filtres ne se lisent
pas. Les points à confirmer :

- un filtre sur l'UUID seul, ou aussi sur le nom ou sur les données fabricant. Faut-il les trois **dans la même
  annonce**, venue d'une même adresse ? L'essai Windows ne les réunissait pas (§ 1.3) ;
- l'acceptation des deux formes du nom ;
- la valeur attendue de l'octet d'état ;
- le délai de `get_device_info` ;
- l'option « Allow community devices » (Settings > Devices > Developer mode), exigée pour un gadget communautaire
  *(lu : `linux/README.md`)*.

**L'étape 0 les tranche toutes.**

## 4. La pile Bluetooth de Korin

### 4.1 Le matériel

**PC (ZBook Fury 17 G8).** Le Bluetooth du module AX201 (CNVi) est un périphérique **USB interne** :

- `USB\VID_8087&PID_0026`, « Intel(R) Wireless Bluetooth(R) », état OK sous Windows *(mesuré, 22/12)* ;
- dans `btusb`, `0x8087:0x0026` est `BTUSB_INTEL_COMBINED` *(lu : `btusb.c:497`)* ;
- la famille serait **HrP**, `hw_variant` = `0x13` = 19. C'est **déduit** de la radio Hr2 relevée dans
  `WIFI-PC.md` : `btintel.c` (lignes 2024, 3561) ne relie pas `0x13` à `8087:0026`. **À confirmer** par Read
  Version ;
- il est branché sur le xHCI du PCH, que `usbd` sert déjà sur le vrai ZBook (clé d'installation, mémoire
  `armpi-installateur`).

Trois points matériels sont à confirmer :

- **La coexistence avec le Wi-Fi.** La même radio sert les deux. `iwl` envoie déjà `BT_CONFIG` *(lu :
  `WIFI-PC.md` § 3, version 6)*. L'effet du Bluetooth actif sur le débit du Wi-Fi de Korin est **à mesurer**.
- **Les commandes de HP.** Un réglage du BIOS, ou la touche « sans fil », peut couper le Bluetooth.
- **Les interfaces USB.** Le contrôleur expose en principe **deux interfaces** de la classe `e0/01/01` : la 0
  (commandes, événements, ACL) et la 1 (SCO, isochrone). `usbd` annonce **chaque interface**, et hwmanager lance
  le pilote de la première clé qui correspond, à chaque annonce *(lu : `hwmanager.c:247-272`)*. Une clé
  `usb:8087:0026` correspondrait donc aux deux. Le pilote doit **se terminer aussitôt si son interface n'est
  pas la 0**. La réservation du périphérique par usbd au premier pilote (« E49 », même endroit) peut aussi
  refuser le second : **à vérifier**.

**Pi 4.** Le Bluetooth du CYW43455 passe par un **UART** :

- par défaut, le PL011 est câblé au Bluetooth *(lu : `01-coeur-systeme.md:968`)*. Si Korin s'en sert pour la
  console ou les broches GPIO 14/15, il y a **conflit** ;
- le micrologiciel est un fichier `.hcd` de Broadcom/Cypress (nom et licence **à confirmer**), distinct de celui
  du Wi-Fi de `firmware/wifi/` ;
- le transport est H4 (UART, contrôle de flux matériel) au lieu de l'USB. Le reste de la pile ne change pas.

### 4.2 Le pilote USB HCI et le micrologiciel Intel

Un service **`btusb`** en C, PC seulement au début, lancé par hwmanager (`usb:8087:0026 = /sys/svc/btusb`).
`usbd` a les opérations de base *(lu : `src/inc/usb.inc:7-22`, `src/svc/usbd/usbd.c:427-500`)* :

| HCI sur USB | Extrémité | Opération de `usbd` |
|---|---|---|
| commandes | contrôle (requête de classe, `bmRequestType 0x20`) | `USB_OP_CONTROLE` |
| événements | interruption IN | `USB_OP_INTR_OUVRIR` / `USB_OP_INTR_LIRE` (réponse différée) |
| ACL (données) | bulk IN / OUT | `USB_OP_BULK`, `USB_OP_BULK_NB` (IN sans attente, comme `usbnet`) |
| SCO | isochrone | inutile ici |

Ce qui est lu, et ce qu'il faudra sans doute étendre :

- **Contrôle** : les données voyagent dans le message, jusqu'à `CFG_MAX` = 464 octets *(lu : `usbd.h:35`,
  `usbd.c:427-441`)*. Une commande HCI (258 octets au plus) y tient. Que le contrôle **OUT avec données** passe
  bien par `xh_control` est **à confirmer** : les pilotes actuels s'en servent surtout en entrée.
- **Interruption** : une lecture en attente, réveillée à chaque rapport *(lu : `usbd.c:464-475`)*. Un événement
  HCI peut faire 257 octets, donc plusieurs paquets d'une seule transaction. Que le xHCI rende la transaction
  entière jusqu'au paquet court est **à confirmer**.
- **Bulk** : `USB_OP_BULK` est **bloquant dans la boucle d'usbd** (`hc_bulk`, *lu : `usbd.c:481-496`*). Une
  lecture bulk IN qui attend les données ACL du téléphone bloquerait usbd entier. `USB_OP_BULK_NB` est une
  lecture **par sondage**, et usbd n'en suit qu'**une à la fois** pour tout le système (`nb_pid`, *lu :
  `usbd.c:289`*), déjà prise par `usbnet` quand il tourne. Pour le Bluetooth, il faudra probablement **un
  bulk IN en attente, réveillé par l'interruption du xHCI**, comme `USB_OP_INTR_LIRE`. C'est une extension
  d'usbd, de taille petite à moyenne. Pour la seule mise en service, le sondage suffirait sans doute
  (quelques Ko en 10 minutes).

**Le démarrage Intel**, d'après `btintel_setup_combined` et `btintel_bootloader_setup` de Linux *(lu :
`btintel.c:3454`, `2204-2262`)* :

1. **Intel Read Version** (`0xFC05`). La réponse donne `hw_variant`, `hw_revision`, `fw_revision` et
   `fw_variant` :
   - `0x06` : le contrôleur est dans le chargeur d'amorçage ;
   - `0x23` : le micrologiciel opérationnel tourne déjà, par exemple après un redémarrage à chaud depuis Windows
     (que le contrôleur reste alimenté pendant ce redémarrage est **à confirmer**). Linux ne saute pas tout : il
     cherche quand même le fichier *(lu : `btintel.c:2065-2079`)*.
     - Si le fichier **manque**, il garde le micrologiciel en marche (« Firmware has already been loaded »,
       `btintel.c:2141-2146`).
     - Si le fichier porte **la même version**, il le garde aussi (`-EALREADY`, `btintel.c:1201-1210`).
     - Si la version **diffère**, il refuse (`-EINVAL`, `btintel.c:1222-1223`) et renvoie le contrôleur au
       chargeur d'amorçage pour recommencer (`btintel_reset_to_bootloader`, `btintel.c:2177-2181`).

     **Pour Korin**, c'est un raccourci possible : si le micrologiciel de Windows survit au redémarrage à chaud,
     `btusb` peut d'abord se contenter de le garder. On essaie alors HCI, NimBLE et le GATT **avant** d'avoir
     écrit le chargeur et obtenu le fichier `ibt`. Un démarrage à froid demandera ensuite le chargeur complet.
2. **Lire les paramètres d'amorçage** (`0xFC0D`, *lu : `btintel.c:962`*), puis choisir le fichier :
   **`intel/ibt-19-<hw_revision>-<fw_revision>.sfi`** et le **`.ddc`** du même nom *(lu : `btintel.c:2024-2029` ;
   les deux nombres sont **à lire sur le ZBook**)*.
3. **Secure Send** (`0xFC09`) par fragments : en-tête CSS, clé publique, signature, puis les commandes du
   fichier. Deux particularités dans le chargeur d'amorçage :
   - `0xFC09` part sur le **bulk OUT**, pas sur le contrôle *(lu : `btusb.c:2707-2712`)* ;
   - les **événements arrivent sur le bulk IN** *(lu : `btusb.c:2680-2703`)*.
4. **Intel Reset** (`0xFC01`) avec le paramètre d'amorçage. Il ne rend **pas** de Command Complete
   (`btusb.c:2714-2719`) : on attend l'événement fabricant « démarré ». Que le périphérique se réénumère ou non
   sur l'USB est **à confirmer**.
5. **Charger le `.ddc`** (`0xFC8B`) ; s'il manque, le contrôleur marche quand même (`btintel.c:2238-2246`).
6. Relire la version, poser le masque d'événements, puis **HCI Reset** standard. La pile hôte prend la main.

Ensuite, seul du HCI standard sert à la pile :

- LE Set Advertising Parameters / Data / Scan Response Data / Enable ;
- LE Read Buffer Size ;
- ACL ;
- Disconnect.

Sur le **micrologiciel**, il y a deux points à régler :

- **Sa licence est à confirmer.** C'est `LICENCE.ibt_firmware` de linux-firmware, distincte de celle d'iwlwifi.
  Son texte **n'a pas été lu** (la recherche web ne le reproduit pas), et il ne faut pas supposer qu'elle donne
  les mêmes droits.
- **Le fichier n'a pas été trouvé.** Une recherche par nom (`ibt-*`, `LICENCE.ibt*`) dans `C:\Projects` et dans
  le dossier personnel de WSL n'a rien donné, et aucune copie n'a été téléchargée. Il faut
  **l'accord du client** pour le prendre dans linux-firmware avec sa somme SHA-256. Sur le modèle d'`iwl`, il irait
  dans `firmware/pc/ibt/` avec sa licence et un `SOURCE.txt`, si la licence le permet. Sinon, il serait téléchargé
  par un script.

**Taille de `btusb`** : 700 à 1 200 lignes de C (transport et chargeur Intel). L'incertitude porte sur les cas
d'erreur du chargeur d'amorçage, qui ne s'essaient que sur le ZBook.

### 4.3 Le choix de la pile hôte

| | Licence | Langage, taille | Portage sur Korin | Pour ce chantier |
|---|---|---|---|---|
| **NimBLE** (Apache Mynewt) | **Apache 2.0** *(lu : `LICENSE` de la copie d'ESP-IDF 6.0.3)* | C. Hôte : 63 132 lignes brutes dans `nimble/host/src` de la copie d'Espressif *(mesuré)* ; on n'en compile qu'une partie (sans mesh, sans SMP) | couche de portage **NPL** prévue (`porting/npl/linux` : pthreads, sémaphores, horloge, minuteries) ; transports `socket`, `uart`, `usb` | **choix conseillé** : fait pour l'embarqué, rôle périphérique éprouvé (c'est la pile de l'ESP32 Muse), licence identique à celle du SDK |
| **BTstack** (BlueKitchen) | BSD modifiée : **gratuite pour un usage non commercial seulement**, licence payante sinon (sources secondaires, **à confirmer** sur le dépôt officiel) | C, très portable (boucle d'exécution sans OS) ; un chargeur Intel existerait dans ses ports libusb (**à confirmer**) | facile | écarté : usage non commercial seulement (**à confirmer**), alors que NimBLE fait le même travail sous Apache 2.0 |
| **Bumble** (Google) | **Apache 2.0** (README et `pyproject.toml` de Bumble, d'après la recherche) | **Python** pur, `asyncio` ; transports USB, UART, VHCI ; outils `bumble-intel-fw-download` et `bumble-intel-util` | demande le Python de Korin et un transport vers `btusb` ; dépendances **à confirmer** ; « alpha » selon son README | **prototype rapide** possible (même langage que le gadget, un seul process), pas une pile système |
| Zephyr (hôte) | Apache 2.0 | C, liée au noyau Zephyr | lourd hors Zephyr | non |
| BlueZ | GPL | noyau Linux + démon D-Bus | impossible sans Linux | non |

Pour NimBLE, la couche de portage Linux appelle `timer_create`, `timer_settime` et `timer_gettime` *(mesuré :
`porting/npl/linux/src/os_callout.c`)*. Or `timer_create`, `timer_settime` et `timer_gettime` rendent **`ENOSYS`** sous Korin *(lu :
`src/lib/posix/time.c:440-443`)*.
Il faut donc une NPL « korin » : un fil d'horloge avec une condition et un délai. Le reste existe dans libposix :

- pthreads, `pthread_mutex_timedlock`, `pthread_cancel` ;
- `sem_timedwait`, `sem_getvalue` ;
- `clock_gettime`, `nanosleep`.

Le transport `socket` de NimBLE vise `AF_BLUETOOTH` et `HCI_CHANNEL_USER` de Linux, absents de Korin. On écrit à
la place un **transport `korin`** qui parle à `btusb`.

**Recommandation : NimBLE, partie hôte seulement**, dans un service `btd`. Bumble reste une option pour un essai
rapide, si `btusb` sait exposer un flux HCI brut.

**Mise à jour du 22/12/2026** : la seule copie de NimBLE à portée est celle d'Espressif, liée à FreeRTOS et à son
journal ; l'essai de construction hors ESP-IDF a échoué (en-têtes de FreeRTOS, pools d'`os_mempool`, macros de
journal). Un hôte limité au rôle périphérique (HCI, L2CAP à canaux fixes, ATT/GATT, refus de SMP) a été écrit à la
place : environ 1 200 lignes, § 9.

### 4.4 La forme du service et l'API des applications

```
  appli Muse (téléphone)
        │ BLE
  [AX201] ─USB─ usbd ── btusb ──(HCI)── btd (hôte NimBLE) ──(service « bt »)── btperiph ─(stdin/stdout)─ musegadget (Python)
```

- **`btusb`** (pilote) : il possède le contrôleur, charge le micrologiciel et passe les paquets HCI à `btd` par un
  anneau partagé, comme `src/svc/netif` entre les pilotes réseau et netd. Sur le Pi, un service `bthci-uart`
  jouerait le même rôle.
- **`btd`** (service « bt », lancé par init2) : l'hôte NimBLE et l'état de l'adaptateur. Il offre aux applications
  un protocole de messages Korin. Pour ce chantier, les opérations sont :
  - `BT_ADV_START` / `BT_ADV_STOP` : nom, UUID, données fabricant, intervalle ;
  - `BT_GATT_REGISTER` : services et caractéristiques ;
  - les événements `connect`, `write` (valeur + MTU), `subscribe`, `disconnect` ;
  - `BT_NOTIFY`, `BT_DISCONNECT`, `BT_STATE` (présent, allumé, coupé).

  Un seul client possède l'annonce à la fois, et le service rend tout à la mort du client. C'est la place de
  BlueZ, en bien plus petit.
- **L'API des applications.** La règle du dépôt place ce qui sert à plusieurs programmes dans le kit du domaine.
  Deux choix sont possibles :
  - des fonctions `bt_*` ajoutées **à la fin** de `netkit.abi` ;
  - un nouveau **BtKit**.

  **À décider**, et pas nécessaire au premier jalon.
- **Le pont vers Python.** Le module `korin` de Python est prévu (`docs/PYTHON.md` § 6.2, étape 12) mais n'existe
  pas dans le dépôt, et il n'y a pas d'`AF_UNIX` nommé. Le plus simple est une **commande `btperiph`** en C :
  - elle parle au service « bt » ;
  - elle échange avec Python des **lignes JSON sur stdin/stdout** (`subprocess`, sans ABI ni `ctypes`) ;
  - le binaire reste tout petit : les valeurs passent en hexadécimal, et c'est Python qui fait le JSON.

  Le module Python `ble_server_korin.py` (environ 150 lignes) garde la même interface que `BleServer` (`open`,
  `run`, `stop`, `mtu`, `send_packets`, `disconnect`). `pair.py` le choisit sous Korin.

  Plus tard, une extension C (`_korinbt`, par `build-ext.sh`) ou le kit pourront remplacer `btperiph`.

**Le volet Réglages › Bluetooth et l'icône de la barre** ne sont pas nécessaires au gadget. Ils viendraient avec
l'appairage d'appareils (claviers, écouteurs), qui demande SMP et la liaison : hors de cette étude.

## 5. Le découpage

| Étape | Contenu | Taille | Essais |
|---|---|---|---|
| **0. Preuve côté appli, sans Korin** | Le gadget Linux du SDK, **sans retouche**, sous BlueZ, sur l'un de ces supports :<br>• le **Pi 4 sous Raspberry Pi OS** (cas prévu par le SDK), sur une **carte SD à part, jamais celle de Korin** : la partition personnelle du client (`/media/sd1`) ne doit être ni écrite ni formatée ;<br>• un **Linux en clé « live », démarré sans installation** sur le ZBook ;<br>• Korin Linux (Debian pour le Pi 4, `C:\Projects\korin-linux`, en pause), sans téléchargement d'image (présence de BlueZ **à confirmer**).<br>Vérifier que l'appli le voit et le met en service. Relever avec un scanner BLE générique ce que BlueZ annonce (paquet, réponse au scan, Flags), et pour comparer, l'annonce de Windows de `relais_ble`. Sur le ZBook, `dmesg` donne le nom exact `ibt-19-…` et la version du micrologiciel. Il faut le **jeton SDK** (gadgets.muse.ai), le mode développeur de l'appli, et **l'accord du client** pour télécharger l'image, BlueZ et le paquet | quelques heures | 1 séance du client |
| **1. Le réseau sous Korin** | Le gadget sans Bluetooth : magasin de certificats (§ 2.3, décision du client), socket local en TCP ou désactivé, chemins d'état, `doctor` et `reaper` ôtés, paquet ou dépendance à `vibe`. Essai de `musegadget run`, en déplaçant sur Korin une mise en service faite à l'étape 0 (fichiers d'état, une seule machine à la fois). **À confirmer** : `muse_api.py` fait tourner les jetons (le serveur ne tolère qu'**un** jeton de retard, *lu : 353-362*), et les conditions du SDK doivent permettre ce déplacement. C'est un **raccourci d'essai**, pas le but | petit (≈ 200 lignes de retouches) | QEMU PC, puis ZBook |
| **2. `btusb` et le micrologiciel Intel** | §§ 4.1-4.2, en deux temps. **2a** : transport HCI, bulk IN en attente dans usbd (ou sondage), `drivers.txt`, une commande d'essai (`bttest` : Read Version, HCI Reset, adresse), en gardant le micrologiciel laissé par Windows s'il survit au redémarrage à chaud. **2b** : le chargeur Intel complet pour le démarrage à froid, avec le fichier `ibt` | moyen (700 à 1 200 lignes, dont 100 à 300 dans usbd) ; incertitude sur le chargeur | **ZBook seulement**, 3 à 6 allers-retours |
| **3. `btd` avec NimBLE** | `tools/nimble/` (sources figées et somme), NPL « korin » (minuteries sans `timer_create`), transport `korin`, GAP en périphérique, serveur GATT, service « bt » | moyen (800 à 1 200 lignes à nous + NimBLE compilé) | annonce et GATT vus par nRF Connect ou équivalent ; ZBook |
| **4. `btperiph` et le gadget** | §§ 4.4 et 3 : `btperiph` (C), `ble_server_korin.py`, choix dans `pair.py` ; mise en service complète avec l'appli | petit (≈ 400 lignes) | ZBook + téléphone, 2 à 4 allers-retours |
| **5. L'application Korin** | une petite appli (UIKit, jetons du thème) : « Mettre en service » (nom à choisir dans l'appli, compte à rebours de 10 min), état de la liaison avec Muse, « Désappairer » ; `musegadget run` dans `/etc/services.txt` sous un **compte sans privilèges** ; paquet et version | petit à moyen | QEMU (sans radio) + ZBook |
| **6. La voix (facultatif)** | `voice-call --live` : remplacer `sounddevice` par AudioKit (sortie, micro), PCM16 mono **24 kHz**, sans rééchantillonnage *(lu : `linux/README.md`, « Realtime voice »)*, ou rééchantillonner. Le ZBook n'a que le **micro de la prise casque** ou un **micro USB** : les micros intégrés passent par le DSP, que Korin n'allume pas *(lu : `SON-PC.md:95-97`)*. Le mode WAV marche dès l'étape 1 | moyen | ZBook avec casque |
| **7. Le Pi 4** | transport H4 sur le PL011, micrologiciel `.hcd` de Broadcom, conflit avec la console. `btd` et le gadget sont communs | moyen | vrai Pi seulement |

Ordre : 0, puis 1 en parallèle de 2a, puis 3, 4, 2b, 5. Les étapes 6 et 7 sont indépendantes. **Jusqu'au
premier gadget mis en service sous Korin (étapes 1 à 4)**, il faut compter **2 100 à 3 000 lignes** à nous
(200 + 700 à 1 200 + 800 à 1 200 + 400), plus NimBLE compilé, et 5 à 10 allers-retours d'essai sur le ZBook. Les données qui font varier la fourchette sont :

- le chargeur Intel ;
- la latence entre la radio et Python, à tenir sous 3 s ;
- les exigences de l'appli, que l'étape 0 fixe.

## 6. Risques

| Risque | Gravité | Parade |
|---|---|---|
| L'appli exige autre chose que le nom (octet d'état, appareil déjà connu, modèle) | haute, inconnue | l'étape 0, **avant** d'écrire du code |
| Licence ou disponibilité du micrologiciel `ibt` | moyenne | lire `LICENCE.ibt_firmware` ; à défaut, téléchargement par script avec la somme, comme les variantes d'iwlwifi |
| Chargeur d'amorçage Intel mal compris (pas de QEMU) | moyenne | suivre la séquence de Linux pas à pas, tout écrire au journal, `bttest` |
| Coexistence Wi-Fi et Bluetooth sur l'AX201 (`iwl` et `btusb` sans dialogue) | moyenne | la mise en service ne dure que 10 min et peut couper la radio BT ensuite ; mesurer le débit |
| Magasin de certificats (§ 2.3) | **bloquant** jusqu'à décision | copie filtrée par `SSL_CERT_FILE` pour le seul gadget |
| Conditions du SDK de Meta (jeton, usage) | à lire par le client | *SDK Terms* sur gadgets.muse.ai, avant tout essai |
| Le SDK évolue (protocole v5 → v6, nouveaux champs) | faible à moyenne | figer une version du SDK, garder intacts les modules du protocole et n'en remplacer que le transport |
| Sécurité : Muse obtient un shell avec les droits du compte (`system.run`, `file.write`) *(lu : `linux/README.md`)* | réelle | un compte Korin dédié, sans `sudo` ; pas de compte « system » |

## 7. À confirmer

1. Ce que l'appli Muse filtre et exige à l'annonce (§ 3.7) : **étape 0**.
2. Le `hw_variant` (`0x13` déduit), le nom exact `ibt-19-<hw_revision>-<fw_revision>.sfi/.ddc` du ZBook, et le
   micrologiciel de Windows encore en marche (`fw_variant 0x23`) après un redémarrage à chaud.
3. Le texte de `LICENCE.ibt_firmware` (non lu), et l'accord du client pour télécharger le micrologiciel.
4. Les interfaces USB du `8087:0026` (une ou deux), et sa réénumération éventuelle après Intel Reset. Dans
   `usbd` : le contrôle OUT avec données sur le xHCI, les transactions d'interruption de plusieurs paquets, et un
   bulk IN en attente qui ne bloque pas la boucle.
5. L'effet du Bluetooth sur le Wi-Fi de Korin (coexistence de l'AX201).
6. `pwd` et `os.getgrouplist` avec les comptes de Korin ; `curses` absent pour `chat`.
7. La licence de BTstack (texte officiel) et les dépendances de Bumble, si l'une des deux est retenue.
8. Le micrologiciel Bluetooth du Pi 4 (nom, licence) et l'usage du PL011 par Korin.
9. Le déplacement d'une mise en service d'une machine à l'autre (rotation des jetons, conditions du SDK).
10. Les décisions du client : la racine emSign (système ou copie), le paquet (`vibe` ou `python-crypto`), le kit
    (NetKit ou BtKit).

## 8. Fichiers lus

- **SDK** : `linux/pyproject.toml`, `README.md`, `AGENTS.md`, `src/musegadget/` (`ble_server.py`,
  `ble_setup.py`, `ble_framing.py`, `pairing.py`, `pair.py`, `identity.py`, `tls.py`, `executor.py`,
  `network.py`, `service.py` en partie), `protocols/README.md`, `protocols/mgcommands.h` (annonce, GATT),
  `esp32/main/ble_server.c` (annonce), `xplat/mg_link_setup/INTEGRATION.md` § 4.
- **Client** : `C:\Projects\Robot2\emulateur_muse\README.md` (essai Windows et Android du 22/12).
- **Korin** :
  - Python et paquets : `docs/PYTHON.md`, `docs/PYTHON-PORT.md`, `tools/python/*.sh`, `tools/pkg/packages-pc.ini`,
    `build/pc/python/site-packages` ;
  - système : `docs/POSIX.md`, `src/lib/posix/ipc.c`, `socket.c`, `docs/OPENSSL.md`, `skel/sd0/etc/ca-bundle` ;
  - USB et matériel : `src/inc/usb.inc`, `skel/sd0/etc/drivers.txt`, `docs/etude/WIFI-PC.md`, `PC-PILOTES.md`,
    `SON-PC.md`, `01-coeur-systeme.md`.
- **Linux 6.18.67** (référence, GPL) : `drivers/bluetooth/btusb.c`, `btintel.c`.
- **NimBLE** (copie d'ESP-IDF 6.0.3) : `LICENSE`, `porting/npl/linux/src`, `nimble/transport/socket`.
- **Client, en plus** : `C:\Projects\Robot2\emulateur_muse\relais_ble\Program.cs` (les deux annonces de Windows).
- **Korin, en plus** : `src/svc/usbd/usbd.c`, `usbd.h`, `src/svc/hwmanager/hwmanager.c`, `src/lib/posix/time.c`.
- **Recherche web** (sans téléchargement) :
  - licence de BTstack, d'après des sources secondaires :
    [btstack-dev, « Licensing changes »](https://groups.google.com/g/btstack-dev/c/nLZzs7tPUhI) et
    [Hackaday, 15/06/2023](https://hackaday.com/2023/06/15/raspberry-pi-pico-w-now-supports-bluetooth) ;
  - Bumble : [README](https://android.googlesource.com/platform/external/python/bumble/+/refs/heads/upstream-main/README.md)
    et [pyproject.toml](https://android.googlesource.com/platform/external/python/bumble/+/refs/heads/upstream-main/pyproject.toml)
    (miroir d'Android) ;
  - le texte de `LICENCE.ibt_firmware` n'est pas reproduit dans les résultats : **non lu**.

## 9. Réalisation (nuit du 21 au 22/12/2026)

Fait à la suite de l'étude, à la demande du client (« tu fais tout jusqu'à livrer et publier le stack BT et
l'appli MuseGadget ») : [docs/BLUETOOTH.md](../BLUETOOTH.md) et [docs/MUSEGADGET.md](../MUSEGADGET.md).

| Brique | Où | État |
|---|---|---|
| Hôte BLE périphérique (HCI, L2CAP, ATT/GATT, refus SMP) | `src/svc/btd/bthost.c` | écrit pour Korin à la place de NimBLE (§ 4.3, mise à jour) ; essayé en WSL et sous QEMU |
| Chargeur Intel (AX201 : `ibt-19-*.sfi`, `.ddc`) | `src/svc/btd/btintel.c` | essayé contre un chargeur simulé ; **jamais sur le ZBook** |
| Pilote et service « bt » (transport USB HCI, contrôleur simulé) | `src/svc/btd/btd.c`, `bt.h` ; `etc/drivers.d/bluetooth.txt` : `usb:e0/01/01` ; paquet `bluetooth` | essayé sous QEMU avec le contrôleur simulé ; transport USB **jamais essayé** (QEMU n'a pas de Bluetooth) |
| Commande des applications | `src/bin/btdev` (`btperiph` jusqu'au 22/12/2026) | essayée sous QEMU |
| Le gadget du SDK porté | `src/apps/musegadget`, `tools/musegadget` (correctif, construction, essais), paquet `musegadget` 1.0.0, **publié** le 22/12/2026 | essayé en WSL et sous QEMU, hors radio et hors réseau |

Pas de « nom à choisir » ni d'app graphique : le gadget du SDK est une commande (`musegadget pair`, `run`) ; une
app UIKit autour (§ 5, étape 5) reste à faire.

### 9.1 Essais

- **WSL** (`tools/bt/test.sh`, ASan et UBSan) : hôte 135 vérifications et 40 000 PDU au hasard, chargeur Intel
  32 vérifications, 0 échec. `tools/musegadget/test_wsl.py` (le `SetupController` du SDK sur un faux btperiph) :
  16 sur 16. `tools/musegadget/test_trust.py` (hors ligne) : le magasin de Korin est refusé par `tls.py`, la copie
  filtrée (121 → 118 racines) acceptée.
- **QEMU PC** (`python -I tools/musegadget/qemu_test.py`, 22/12/2026 02:29) : Korin démarré (KVM de WSL), `btd sim`
  lancé par init2, `musegadget -v pair` (sans clé SDK, réseau coupé par un mandataire fermé), et un téléphone
  simulé (`tools/musegadget/phone_sim.py`) qui passe par le contrôleur simulé, donc par tout le chemin
  HCI → ACL → L2CAP → ATT → service « bt » → btperiph → `ble_server_korin.py` → `ble_setup.py` du SDK :
  **18 vérifications sur 18** — annonce (UUID du service, données 0xFFFF, nom `MuseGadgetDED7E7`), connexion,
  MTU (185 demandée, 517 offerte), service trouvé (poignées 7 à 12 ; RX écriture avec et sans réponse, TX
  lecture et notification), abonnement, `get_device_info` écrit puis rendu en 2 notifications (290 octets) en
  **0,20 s** (l'app abandonne vers 3 s), nom GAP égal au nom annoncé, SMP refusé (« Pairing Not Supported »),
  déconnexion, reprise de l'annonce.
- **QEMU PC sur le système publié** (`qemu_test.py --base-opk pc-2026.11.158.opk --add build/pc/btpub`, 22/12/2026
  09:17) : le noyau, l'initrd et les fichiers du `pc` .158 publié, avec par-dessus les seuls btd, btperiph et
  `drivers.txt` publiés ensuite en .159 : **18 sur 18** aussi.
- **Jamais essayé** : la radio et le transport USB du ZBook, le chargement du micrologiciel de l'AX201, l'app Muse
  sur un vrai téléphone, l'appairage v5 complet (ECDH, confirmation dans l'app, `wifi_scan`, `pair`), les échanges
  avec l'API Muse et `musegadget run`.

### 9.2 Ce qui reste au client

1. Sur le ZBook : `sudo pkg add bluetooth`, `sudo pkg update -a`, redémarrer (il redémarre une seconde fois
   tout seul), puis `btdev status` et `musegadget pair` (docs/BLUETOOTH.md, « Essayer sur le ZBook ») ; le
   micrologiciel est dans le paquet `bluetooth` (§ 9.3).
2. La clé du SDK (`mgst_`, gadgets.muse.ai), à poser dans `~/.musegadget/sdk_token`. Les conditions du SDK
   (gadgets.muse.ai/sdk-terms) et le nom « MuseGadget » : le client a fait publier le paquet sous ce nom le
   22/12/2026.
3. Le magasin de certificats : `musegadget` contourne la racine emSign ECC G3 pour lui seul (§ 2.3) ; retirer
   la racine de `/etc/ca-bundle` reste une décision à part.
4. Publication faite le 22/12/2026, à la demande du client : `pc` 2026.11.159 (btd, btperiph, `drivers.txt` ;
   rien d'autre du système, par `pub.py --only`) et `musegadget` 1.0.0. btd se lance donc tout seul sur tout PC
   à jour dès qu'un contrôleur Bluetooth USB est branché, sans avoir jamais tourné sur du vrai matériel.

### 9.3 Le paquet bluetooth (22/12/2026, à la demande du client)

« Un package bluetooth avec les services et utilitaires bluetooth (et pas dans pc), btperiph c'est btdev, et le
firmware » : publié le soir même, après accord du client pour le téléchargement et la publication.

- **`bluetooth` 1.0.0** : `/sys/svc/btd`, `/bin/btdev` (l'ancien `btperiph`), `/etc/drivers.d/bluetooth.txt`
  (`usb:e0/01/01 = /sys/svc/btd`) et `/lib/firmware/intel/` : `ibt-19-0-4.sfi` (linux-firmware, copie GitLab,
  non modifié, 801 412 octets), `LICENCE.ibt-firmware` (Intel : redistribution permise en binaire non modifié,
  avis et clause reproduits, pas de rétro-ingénierie) et `SOURCE.txt`. Pas de `.ddc` (celui de linux-firmware
  fait 9 octets ; sans lui le contrôleur garde ses réglages par défaut). Besoins : `pc >= 2026.11.160`.
- **`pc` 2026.11.160** : par `pub.py --only` depuis `pc` .159 publié, trois fichiers seulement changent (le
  manifeste, `etc/drivers.txt` revenu à celui de .158, `sys/svc/hwmanager`) et deux partent (btd, btperiph). Le
  hwmanager lit les `.txt` de `/etc/drivers.d` après `drivers.txt` : la ligne d'un paquet arrive et part avec
  lui. Il est construit depuis `main` et porte donc aussi a391fe3b (le balayage de l'I2C 1, sans effet sur PC :
  `plat_i2c_present` y rend 0).
- **`musegadget` 1.0.1** : `btdev` à la place de `btperiph` ; besoins `bluetooth, python, vibe`.
- Essais : le chargeur Intel avec le vrai fichier contre le chargeur simulé (WSL), hwmanager et `drivers.d` sous
  QEMU (une ligne `usb:03/01/01` de `drivers.d` a lancé le pilote du clavier), le rejeu de la mise à jour d'un PC
  en .159 (`tools/bt/update_test.py`). **Jamais essayé** : le micrologiciel sur l'AX201, la radio.
