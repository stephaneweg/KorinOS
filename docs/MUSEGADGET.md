# MuseGadget : le PC sous Korin en « Muse Link »

Le [Muse Gadget SDK](https://github.com/meta/muse-gadget-sdk) de Meta fait d'un ordinateur Linux un gadget de
la Muse (« Muse Link ») : l'app Muse du téléphone l'appaire par Bluetooth LE, puis le gadget reste relié à la Muse
par Internet (HTTPS, WebSocket) et exécute ses commandes. Ce portage fait tourner le gadget Linux du SDK (Python)
sur Korin PC, avec la pile Bluetooth de Korin ([BLUETOOTH.md](BLUETOOTH.md)) à la place de BlueZ. Étude :
[etude/MUSE-GADGET.md](etude/MUSE-GADGET.md).

## Utilisation

```
musegadget pair        # ouvre l'installation Bluetooth 10 minutes : dans l'app Muse, ajouter un appareil,
                       # choisir MuseGadgetXXXXXX
musegadget run         # reste relié à la Muse et sert ses commandes (après l'appairage)
musegadget info | unpair | doctor
```

- **La clé du SDK** (`mgst_…`, donnée par gadgets.muse.ai) n'est dans aucun fichier de Korin ni du paquet :
  l'utilisateur la donne par `MUSEGADGET_SDK_TOKEN` ou l'écrit dans `~/.musegadget/sdk_token`. Sans elle, le SDK
  appaire encore mais prévient que les gadgets sans clé cesseront de l'être.
- **L'état** (identité du gadget, appairage, jetons du compte reçus à l'appairage) : `~/.musegadget`
  (`MUSEGADGET_STATE_DIR` pour un autre dossier) ; à protéger comme un mot de passe.
- `musegadget run` sous l'uid 0 demande `--run-as` (le compte dont les commandes de la Muse prennent les droits) ;
  il n'est lancé par aucun service au démarrage : c'est à l'utilisateur de le décider.

## L'app

`/apps/musegadget.app` (paquet `musegadget` depuis la 1.1.0, catégorie Internet) : la fenêtre du gadget, en C sur
l'UIKit (`src/apps/musegadget/main.c`). Elle lance `musegadget ui` (`korin_ui.py`) et lui parle en lignes JSON :
ses commandes sur l'entrée du programme d'aide, les événements sur sa sortie. Le programme d'aide tient tout ce qui touche à la Muse.

- **À gauche, l'écran rond** : l'avatar de la Muse, l'image fixe que montre le firmware ESP32 (`/api/gadget/identity`,
  rapportée par `korin_service.py` dans `~/.musegadget/avatar.jpg`, 0600), découpé en disque. Tant qu'il n'y en a
  pas, c'est un visage neutre dessiné par l'app (rien de la mascotte de Meta). Autour, un anneau d'état aux couleurs
  du thème : gris quand le service est arrêté, orange et tournant pendant la connexion, couleur d'accent quand la
  Muse est reliée, rouge en erreur, vert pendant l'écoute. Il s'épaissit avec le micro quand elle écoute et bat
  quand elle parle ; trois points y tournent quand elle réfléchit. Dessous : le nom de la Muse, ce qu'elle fait
  (`agent.status`), **Parler / Raccrocher**, et l'avertissement que la Muse lance des commandes sur ce PC.
- **Conversation** : les messages en bulles, qui se remplissent au fil de la réponse ; Entrée ou Envoyer.
- **Installation** : la clé du SDK (champ masqué, écrite en 0600 par le programme d'aide, jamais renvoyée à la
  fenêtre), le nom Bluetooth, Appairer / Annuler / Oublier l'appairage, Démarrer / Arrêter le service, le journal
  (les jetons `mgst_` y sont masqués).
- Fermer la fenêtre ferme l'entrée du programme d'aide : il arrête l'appel, l'appairage et le service qu'il avait
  lancés. Un `musegadget run` déjà lancé ailleurs (en 1.1.0) est repris tel quel, sans en lancer un second.
- **Le lien local** : Korin n'a pas de prise `AF_UNIX` nommée, alors le service écoute sur un port de 127.0.0.1
  tiré au hasard. Le port et un secret sont écrits dans `~/.musegadget/local.json` (0600). Un client envoie
  « auth <secret> », puis le protocole local du SDK suit tel quel (`korin_local.py`). Le port est tiré par le
  programme lui-même parce que `getsockname()` rend 0 sur Korin. `send-user-msg` et `chat` reviennent ainsi.
- **La voix** : `voice-call --live` passe par AudioKit (`korin_audio.py`, `/bin/akpipe rec|play RATE`) au lieu de
  PortAudio : PCM 16 bits mono à 24 kHz, sans Opus. Le micro interne du ZBook (DMIC) n'est pas pris en charge : il
  faut un casque USB.

## Ce que Korin change au SDK

Le SDK est repris tel quel (commit `dfff3ea`, Apache 2.0, licence et avis dans `/lib/musegadget/LICENSE` et
`NOTICE.korin`), avec :

| | |
|---|---|
| `ble_server_korin.py` (ajouté) | le serveur BLE de l'installation sur `btdev` : même service GATT (`7fdd3d1c-…`, RX en écriture avec et sans réponse, TX en lecture et notification), même annonce que BlueZ pour `ble_server.py` (drapeaux, UUID de 128 bits, données du fabricant `0xFFFF` = drapeau d'appairage, nom en réponse au scan et en nom GAP), notifications espacées de 50 ms, MTU supposée 163 avant la négociation |
| `pair.py` (corrigé) | prend `ble_server_korin` quand `/sys/svc/btd` existe |
| `service.py` (corrigé) | sans gestionnaire de signaux asyncio là où il n'y en a pas ; `run_service` prend la classe du service (`make_service`) |
| `korin_local.py`, `korin_service.py` (ajoutés) | le lien local sur 127.0.0.1 (ci-dessus) et ce que la fenêtre demande au service : `korin_status` (relié, nom, VM), `korin_avatar` |
| `korin_ui.py`, `korin_audio.py`, `korin_voice.py` (ajoutés) | le programme d'aide de la fenêtre (`musegadget ui`, commande cachée), le son par AudioKit, l'appel vocal lancé pour la fenêtre |
| `terminal_chat.py` (corrigé) | joint le service par `korin_local.py` |
| `muse_api.py` (corrigé) | la recherche des VM (`fetch_vms`) est reprise 3 fois (4,5 s chacune, 15 s en tout comme avant) quand aucune réponse HTTP n'est venue : sur le ZBook en Wi-Fi, sous Korin, environ une négociation TLS sur quatre avec `api.muse.ai` finit par un RST ou ne finit pas (23/12/2026, `net_probe.py`), et l'installation échouait (« VM fetch failed : handshake timed out »). Un 401 ou une réponse illisible n'est pas repris. Essai : `tools/musegadget/test_fetch_retry.py` |
| `cli.py` (corrigé) | sans clé, le message dit où l'écrire (`~/.musegadget/sdk_token` ou `MUSEGADGET_SDK_TOKEN`) au lieu de `install.sh`, absent de Korin ; `run` construit `KorinService`, `send-user-msg` passe par `korin_local`, `voice-call --live` par `korin_audio`, la commande `ui` |
| `korin_trust.py` (ajouté) | le magasin de certificats : `/etc/ca-bundle` contient encore « emSign ECC Root CA - G3 », que le SDK juge compromise (il refuse alors toute connexion). La commande donne au SDK une copie sans les racines que `tls.py` récuse (`~/.musegadget/trust/ca-bundle.pem`, par `SSL_CERT_FILE`) ; `/etc/ca-bundle` n'est pas touché et la vérification du SDK reste entière |

Le correctif est `tools/musegadget/korin.patch` ; `tools/musegadget/build.sh` assemble le tout
(`build/pc/musegadget/root` : `lib/musegadget/`, `bin/musegadget`, `bin/akpipe`, `apps/musegadget.app/`) depuis un
dépôt du SDK (`MUSE_SDK=…`), après `sh tools/pc/apps.sh musegadget` et `sh tools/bin/build_c.sh akpipe`.

Ce qui reste du SDK sans changement et n'a pas d'équivalent sur Korin : `doctor` (systemd, OpenRC), les appels
vidéo (Opus), le mot d'éveil, `chat` (curses absent de Python sur Korin).

## Paquets

Entrée `[musegadget]` de `tools/pkg/packages-pc.ini`, **publiée le 22/12/2026** à la demande du client
(`pub.py musegadget --new --tree build/pc/musegadget/root`) : version 1.0.0, 58 fichiers plus le manifeste
(`lib/musegadget/`, `bin/musegadget`), 0,2 Mo, ni `__pycache__` ni clé ; besoins `pc >= 2026.11.159, python,
vibe, abi >= 633`. Le système `pc` 2026.11.159 (btd, btperiph, `drivers.txt`) a été publié juste avant.
**Version 1.0.1** (22/12/2026) : `btperiph` renommé `btdev` ; besoins `bluetooth, python, vibe` (le Bluetooth a
quitté `pc` pour son paquet, [BLUETOOTH.md](BLUETOOTH.md)).
**Version 1.0.2** (publiée le 23/12/2026 ; sur le ZBook : `sudo pkg update musegadget`) : la recherche des VM reprise après une connexion coupée
(`muse_api.py` ci-dessus). La cause des coupures (Korin sur le ZBook en Wi-Fi : pilote ou pile TCP) reste à
trouver : depuis un PC Windows, aucun RST sur 80 essais.
**Version 1.0.3** (publiée le 23/12/2026 ; `sudo pkg update musegadget`) : `ble_server_korin.py` écrit la taille et le rang de morceau de chaque écriture du téléphone (« BLE : écriture de N octets (commande), morceau i/n », jamais le contenu, qui porte des jetons) et signale un message en morceaux resté incomplet ; le SDK tait ces pertes. Pour l'appairage qui s'arrête après `TX wifi_scan_result` sur le ZBook (23/12/2026) : il dira si le téléphone envoie la commande `provision_v2` et si un morceau manque. Essai : `tools/musegadget/test_rx_trace.py`.
**Version 1.1.0** (à publier) : la fenêtre (« L'app » ci-dessus), Muse Chat (`apps/musechat.app`, [MUSECHAT.md](MUSECHAT.md)), `bin/akpipe`, le lien local, la voix par AudioKit. Avec la 1.0.3, l'appairage a réussi sur le ZBook le 23/12/2026 et `musegadget run` sert la Muse (commandes, apps, captures d'écran par le MCP de Korin).

`cryptography`, `cffi` et `websockets`, dont le SDK a besoin, sont déjà construits pour Korin mais livrés dans
le paquet `vibe` (tout `site-packages`) : `musegadget` demande donc `python` et `vibe`. À décider : un paquet à
part pour ces trois modules.

btd, btdev, leur ligne de pilote et le micrologiciel sont au paquet `bluetooth` ([BLUETOOTH.md](BLUETOOTH.md)).

## Essais

| | |
|---|---|
| **WSL** : `tools/musegadget/test_wsl.py` | `ble_server_korin.py` et le `SetupController` du SDK contre un faux btdev (`fake_btdev.py`) : annonce (octets), service, nom, `get_device_info` rendu en notifications découpées à la MTU, refus en clair d'une commande sensible, déconnexion, fermeture |
| **WSL** : `tools/musegadget/test_trust.py` | hors ligne : `tls.py` du SDK refuse le magasin de Korin (`skel/sd0/etc/ca-bundle` : emSign ECC Root CA - G3), `korin_trust` écarte 3 racines (121 → 118), `tls.py` accepte la copie et en fait son contexte ; jamais essayé contre un vrai serveur |
| **WSL** : `tools/musegadget/test_ui.py` | `musegadget ui` contre un faux service sur le lien local : info, clé refusée puis écrite en 0600 et jamais renvoyée, port tiré et `local.json` en 0600, secret faux refusé, service relié et nom, avatar absent, message envoyé, réponse en morceaux puis finie (UTF-8 entier), activité, fin propre (20 vérifications) |
| **QEMU PC** : la fenêtre | `MUSEGADGET_BRIDGE=/home/mgtest/fake_bridge.py /apps/musegadget.app/main` (`qemu_test.py --cmd`, `fake_bridge.py` rejoue connexion, avatar d'essai, réflexion, réponse, écoute, parole ; `FAKE_MODE=setup` : le volet Installation) : captures en Givre et en Onyx Noir le 24/12/2026, message tapé puis envoyé par Entrée (une bulle, sans doublon), Parler |
| **QEMU PC** : `tools/musegadget/qemu_test.py` | sur Korin : `btd sim`, `musegadget pair` (réseau coupé par un mandataire fermé), un téléphone simulé (`phone_sim.py`) : annonce, connexion, MTU, découverte GATT par ATT, abonnement, `get_device_info`, nom GAP, refus SMP, déconnexion, reprise de l'annonce |
| **À essayer par le client** | la fenêtre avec la vraie Muse : l'avatar (que la Muse donne son identité à un gadget Linux est à confirmer), la conversation, la voix (`akpipe` n'a encore tourné nulle part ; un casque USB), le service lancé par la fenêtre |

Essai QEMU du 22/12/2026 : 18 vérifications sur 18 ; `get_device_info` rendu en 0,20 s. Détail dans l'étude
([etude/MUSE-GADGET.md](etude/MUSE-GADGET.md) § 9). Sous QEMU, `btd sim` se lance par `/etc/services.txt` (`pctest.py prep --service`) : un
programme de `/sys` lancé depuis le shell de telnet est refusé (E_PERM).
