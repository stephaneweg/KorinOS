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
  au démarrage, il n'est lancé que si l'utilisateur l'a choisi (« Le service au démarrage » ci-dessous).

## L'assistant

**MuseGadget** (`/apps/musesetup.app`, catégorie Internet ; `src/apps/musesetup/main.c`, C sur l'UIKit) appaire
le PC sans commande, en quatre étapes : Bienvenue (ce qu'il faut, ce que la Muse pourra faire sur le PC) ; la clé
du SDK (facultative, vérifiée comme `config.py` du SDK, écrite en 0600 dans `~/.musegadget/sdk_token`, jamais
affichée ni passée en argument) ; l'appairage (`musegadget pair` lancé par l'assistant, `--force` si le PC est
déjà appairé ; ses lignes font avancer cinq étapes : annonce Bluetooth et nom à choisir dans l'app, téléphone
connecté, confirmation, Wi-Fi et compte, terminé ; Annuler l'arrête) ; Terminé : « Relier ce PC à la Muse à
chaque ouverture de session » (la ligne du service dans `session.auto`, comme Réglages) et « Démarrer
maintenant » (le service relancé s'il tournait), et un bouton vers Muse Chat. Un PC déjà appairé peut sauter
directement à la dernière étape. L'app s'appelle `musesetup.app` et non `musegadget.app` : son process porterait
le nom du service (`musegadget`), et Réglages ou l'assistant l'auraient pris pour lui.

## Le service au démarrage

Le paquet pose `/etc/startup.d/musegadget.txt` : `musegadget run` apparaît dans **Réglages › Démarrage**, parmi les
programmes de la session (« MuseGadget »), en **Manuel** : il ne part pas tout seul. Passé en **Automatique** (puis
Appliquer), init2 le lance à chaque ouverture de la session, sous le compte de l'utilisateur (jamais en root) ;
**Démarrer** et **Arrêter** agissent tout de suite. Sa sortie va au journal du noyau. Tant qu'il tourne, la Muse
peut lancer des commandes sur le PC avec les droits de ce compte. `/etc/startup.d` : [DEMARRAGE.md](DEMARRAGE.md).

## Ce que Korin change au SDK

Le SDK est repris tel quel (commit `dfff3ea`, Apache 2.0, licence et avis dans `/lib/musegadget/LICENSE` et
`NOTICE.korin`), avec :

| | |
|---|---|
| `ble_server_korin.py` (ajouté) | le serveur BLE de l'installation sur `btdev` : même service GATT (`7fdd3d1c-…`, RX en écriture avec et sans réponse, TX en lecture et notification), même annonce que BlueZ pour `ble_server.py` (drapeaux, UUID de 128 bits, données du fabricant `0xFFFF` = drapeau d'appairage, nom en réponse au scan et en nom GAP), notifications espacées de 50 ms, MTU supposée 163 avant la négociation |
| `pair.py` (corrigé) | prend `ble_server_korin` quand `/sys/svc/btd` existe |
| `service.py` (corrigé) | tourne sans sa prise locale (Korin n'a pas de prise `AF_UNIX` nommée : `send-user-msg` et `chat` ne joignent pas le service ; Muse Chat ouvre sa propre session, [MUSECHAT.md](MUSECHAT.md)) et sans gestionnaire de signaux asyncio là où il n'y en a pas |
| `muse_api.py` (corrigé) | la recherche des VM (`fetch_vms`) est reprise 3 fois (4,5 s chacune, 15 s en tout comme avant) quand aucune réponse HTTP n'est venue : sur le ZBook en Wi-Fi, sous Korin, environ une négociation TLS sur quatre avec `api.muse.ai` finit par un RST ou ne finit pas (23/12/2026, `net_probe.py`), et l'installation échouait (« VM fetch failed : handshake timed out »). Un 401 ou une réponse illisible n'est pas repris. Essai : `tools/musegadget/test_fetch_retry.py` |
| `cli.py` (corrigé) | sans clé, le message dit où l'écrire (`~/.musegadget/sdk_token` ou `MUSEGADGET_SDK_TOKEN`) au lieu de `install.sh`, absent de Korin |
| `korin_trust.py` (ajouté) | le magasin de certificats : `/etc/ca-bundle` contient encore « emSign ECC Root CA - G3 », que le SDK juge compromise (il refuse alors toute connexion). La commande donne au SDK une copie sans les racines que `tls.py` récuse (`~/.musegadget/trust/ca-bundle.pem`, par `SSL_CERT_FILE`) ; `/etc/ca-bundle` n'est pas touché et la vérification du SDK reste entière |

Le correctif est `tools/musegadget/korin.patch` ; `tools/musegadget/build.sh` assemble le tout
(`build/pc/musegadget/root` : `lib/musegadget/`, `bin/musegadget`, `etc/startup.d/musegadget.txt`,
`apps/musesetup.app/`, `apps/musechat.app/`) depuis un dépôt du SDK (`MUSE_SDK=…`), après
`sh tools/pc/apps.sh musesetup musechat`.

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
**Version 1.1.2** (27/12/2026) : la fenêtre de Muse Chat se déplace de nouveau par le panneau de l'avatar ; accueil et champ de saisie sans la liste des humeurs.

**Version 1.1.1** (26/12/2026) : Muse Chat avec les yeux de PocketQI, dessinés dans un back buffer (plus de scintillement).

**Version 1.1.0** (publiée le 26/12/2026, avec pc 2026.11.165) : l'assistant d'appairage (« L'assistant » ci-dessus), Muse Chat
(`apps/musechat.app`, [MUSECHAT.md](MUSECHAT.md)) et le service dans Réglages › Démarrage (`/etc/startup.d`, demande `pc` 2026.11.165). `musegadget run` est celui de la 1.0.3. Avec la
1.0.3, l'appairage a réussi sur le ZBook le 23/12/2026 et `musegadget run` sert la Muse (commandes, apps, captures
d'écran par le MCP de Korin). La fenêtre MuseGadget écrite le 24/12 n'a pas été gardée : le client lui préfère Muse Chat.

`cryptography`, `cffi` et `websockets`, dont le SDK a besoin, sont déjà construits pour Korin mais livrés dans
le paquet `vibe` (tout `site-packages`) : `musegadget` demande donc `python` et `vibe`. À décider : un paquet à
part pour ces trois modules.

btd, btdev, leur ligne de pilote et le micrologiciel sont au paquet `bluetooth` ([BLUETOOTH.md](BLUETOOTH.md)).

## Essais

| | |
|---|---|
| **WSL** : `tools/musegadget/test_wsl.py` | `ble_server_korin.py` et le `SetupController` du SDK contre un faux btdev (`fake_btdev.py`) : annonce (octets), service, nom, `get_device_info` rendu en notifications découpées à la MTU, refus en clair d'une commande sensible, déconnexion, fermeture |
| **WSL** : `tools/musegadget/test_trust.py` | hors ligne : `tls.py` du SDK refuse le magasin de Korin (`skel/sd0/etc/ca-bundle` : emSign ECC Root CA - G3), `korin_trust` écarte 3 racines (121 → 118), `tls.py` accepte la copie et en fait son contexte ; jamais essayé contre un vrai serveur |
| **QEMU PC** : le service, Muse Chat | 25/12/2026, sur `build/pc/sysroot` avec init2 et Réglages reconstruits (`qemu_test.py --add`, puis `pctest.py --persist`, quatre démarrages) : MuseGadget dans Réglages › Démarrage en Manuel, Arrêté ; passé en Automatique, `session.auto` écrit ; au démarrage suivant `init2 : /bin/musegadget run -> 36` sous l'uid 1000, le volet le montre En cours. Muse Chat sans appairage : « Pas appaire : lance `musegadget pair` d'abord. » dans l'historique |
| **QEMU PC** : `tools/musegadget/qemu_test.py` | sur Korin : `btd sim`, `musegadget pair` (réseau coupé par un mandataire fermé), un téléphone simulé (`phone_sim.py`) : annonce, connexion, MTU, découverte GATT par ATT, abonnement, `get_device_info`, nom GAP, refus SMP, déconnexion, reprise de l'annonce |
| **QEMU PC** : l'assistant | 26/12/2026 : les quatre étapes ; avec `btd sim`, le vrai `musegadget pair` et le téléphone simulé (`phone_sim.py`) : nom Bluetooth lu, « annonce » et « téléphone connecté » cochés, déconnexion signalée, Annuler ; PC déjà appairé (faux `pairing.json`) : saut à la fin, « Relier… » coché, Terminer : `session.auto` écrit, `musegadget run` lancé sous le nom `musegadget`, Réglages › Démarrage le montre En cours, Automatique. L'appairage complet (ECDH, app Muse) ne se simule pas |
| **ZBook, par le client** | 26/12/2026 (musegadget 1.1.0, pc 2026.11.165) : le service lancé à l'ouverture de session ; PC tout juste allumé, la Muse du téléphone y a accès |
| **À essayer par le client** | l'assistant avec le vrai téléphone jusqu'au bout, une réponse dans la fenêtre de Muse Chat |

Essai QEMU du 22/12/2026 : 18 vérifications sur 18 ; `get_device_info` rendu en 0,20 s. Détail dans l'étude
([etude/MUSE-GADGET.md](etude/MUSE-GADGET.md) § 9). Sous QEMU, `btd sim` se lance par `/etc/services.txt` (`pctest.py prep --service`) : un
programme de `/sys` lancé depuis le shell de telnet est refusé (E_PERM).
