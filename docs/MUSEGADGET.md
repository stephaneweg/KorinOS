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

## Ce que Korin change au SDK

Le SDK est repris tel quel (commit `dfff3ea`, Apache 2.0, licence et avis dans `/lib/musegadget/LICENSE` et
`NOTICE.korin`), avec :

| | |
|---|---|
| `ble_server_korin.py` (ajouté) | le serveur BLE de l'installation sur `btdev` : même service GATT (`7fdd3d1c-…`, RX en écriture avec et sans réponse, TX en lecture et notification), même annonce que BlueZ pour `ble_server.py` (drapeaux, UUID de 128 bits, données du fabricant `0xFFFF` = drapeau d'appairage, nom en réponse au scan et en nom GAP), notifications espacées de 50 ms, MTU supposée 163 avant la négociation |
| `pair.py` (corrigé) | prend `ble_server_korin` quand `/sys/svc/btd` existe |
| `service.py` (corrigé) | tourne sans sa prise locale (Korin n'a pas de prise `AF_UNIX` nommée : `send-user-msg` et `chat` ne joignent pas le service) et sans gestionnaire de signaux asyncio là où il n'y en a pas |
| `muse_api.py` (corrigé) | la recherche des VM (`fetch_vms`) est reprise 3 fois (4,5 s chacune, 15 s en tout comme avant) quand aucune réponse HTTP n'est venue : sur le ZBook en Wi-Fi, sous Korin, environ une négociation TLS sur quatre avec `api.muse.ai` finit par un RST ou ne finit pas (23/12/2026, `net_probe.py`), et l'installation échouait (« VM fetch failed : handshake timed out »). Un 401 ou une réponse illisible n'est pas repris. Essai : `tools/musegadget/test_fetch_retry.py` |
| `cli.py` (corrigé) | sans clé, le message dit où l'écrire (`~/.musegadget/sdk_token` ou `MUSEGADGET_SDK_TOKEN`) au lieu de `install.sh`, absent de Korin |
| `korin_trust.py` (ajouté) | le magasin de certificats : `/etc/ca-bundle` contient encore « emSign ECC Root CA - G3 », que le SDK juge compromise (il refuse alors toute connexion). La commande donne au SDK une copie sans les racines que `tls.py` récuse (`~/.musegadget/trust/ca-bundle.pem`, par `SSL_CERT_FILE`) ; `/etc/ca-bundle` n'est pas touché et la vérification du SDK reste entière |

Le correctif est `tools/musegadget/korin.patch` ; `tools/musegadget/build.sh` assemble le tout
(`build/pc/musegadget/root` : `lib/musegadget/`, `bin/musegadget`) depuis un dépôt du SDK (`MUSE_SDK=…`).

Ce qui reste du SDK sans changement et n'a pas d'équivalent sur Korin : `doctor` (systemd, OpenRC), les appels
voix et vidéo (`sounddevice`, Opus), le mot d'éveil, `chat` (curses absent de Python sur Korin).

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

`cryptography`, `cffi` et `websockets`, dont le SDK a besoin, sont déjà construits pour Korin mais livrés dans
le paquet `vibe` (tout `site-packages`) : `musegadget` demande donc `python` et `vibe`. À décider : un paquet à
part pour ces trois modules.

btd, btdev, leur ligne de pilote et le micrologiciel sont au paquet `bluetooth` ([BLUETOOTH.md](BLUETOOTH.md)).

## Essais

| | |
|---|---|
| **WSL** : `tools/musegadget/test_wsl.py` | `ble_server_korin.py` et le `SetupController` du SDK contre un faux btdev (`fake_btdev.py`) : annonce (octets), service, nom, `get_device_info` rendu en notifications découpées à la MTU, refus en clair d'une commande sensible, déconnexion, fermeture |
| **WSL** : `tools/musegadget/test_trust.py` | hors ligne : `tls.py` du SDK refuse le magasin de Korin (`skel/sd0/etc/ca-bundle` : emSign ECC Root CA - G3), `korin_trust` écarte 3 racines (121 → 118), `tls.py` accepte la copie et en fait son contexte ; jamais essayé contre un vrai serveur |
| **QEMU PC** : `tools/musegadget/qemu_test.py` | sur Korin : `btd sim`, `musegadget pair` (réseau coupé par un mandataire fermé), un téléphone simulé (`phone_sim.py`) : annonce, connexion, MTU, découverte GATT par ATT, abonnement, `get_device_info`, nom GAP, refus SMP, déconnexion, reprise de l'annonce |
| **À essayer par le client** | la radio et le transport USB (ZBook), l'app Muse sur un vrai téléphone, l'appairage v5 complet (ECDH, confirmation dans l'app), l'échange avec l'API Muse et la Muse (`run`) |

Essai QEMU du 22/12/2026 : 18 vérifications sur 18 ; `get_device_info` rendu en 0,20 s. Détail dans l'étude
([etude/MUSE-GADGET.md](etude/MUSE-GADGET.md) § 9). Sous QEMU, `btd sim` se lance par `/etc/services.txt` (`pctest.py prep --service`) : un
programme de `/sys` lancé depuis le shell de telnet est refusé (E_PERM).
