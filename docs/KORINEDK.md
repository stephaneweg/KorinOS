# Korin EDK : client eD2k/eDonkey

`/apps/korinedk.app` (sources : `src/apps/korinedk`, C++20 sur l'UIKit ; construite pour le PC par `tools/pc/apps.sh`,
paquet `korinedk` par `[*apps]` de `tools/pkg/packages-pc.ini`) est un client natif du réseau eD2k, écrit de zéro pour
Korin : ni portage d'aMule, ni Python. Seules les constantes d'interopérabilité du protocole (opcodes, tags) suivent le
comportement public des clients eMule/aMule et des serveurs Lugdunum. Le prototype a été écrit et essayé le
26/12/2026 dans `~/projects/korinedk`, puis repris ici.

## Les sources

| Fichier | Rôle |
|---|---|
| `md4.h` | MD4 (RFC 1320) : le hash eD2k d'un fichier et de ses parties de 9 728 000 octets |
| `ed2k.h` | le moteur, sans interface : tampons, tags, paquets, client serveur (login, recherche typée, sources), pair à pair (HELLO, demande de fichier, file d'attente, blocs de 180 Ko, parties compressées par zlib), liens `ed2k://`, types de fichiers |
| `multi.h` | le téléchargement multi-sources : plusieurs pairs en parallèle, blocs attribués et réattribués, vérification par partie (une partie corrompue est refaite), reprise persistante `.part` + `.part.met`, demandes de sources périodiques |
| `main.cpp` | la fenêtre à onglets façon aMule/eMule/Shareaza (Serveurs, Recherches, Transferts, Lecteur), le lecteur intégré (MediaKit pour la vidéo, AudioKit pour le son, fichiers partiels compris) et les modes console |
| `data/lang-en.txt`, `help_*.md` | la traduction anglaise (`ui_tr_load`) et l'aide du menu Aide |

Le réseau tourne dans des threads ; la fenêtre se redessine sur `g_dirty` et toutes les 700 ms pendant un transfert.
La mise en page est calculée par `layout` (fenêtre `WF_RESIZABLE`, au moins 760 × 520, plein écran en mode poche) ; la
barre d'outils s'arrête avant les boutons de la fenêtre (`FRAME_CAP_W`).

## Les fichiers de l'utilisateur

Les téléchargements vont dans `HOME/downloads/korinedk/` (le dossier Téléchargements des accès rapides de Fichiers),
créé au besoin ; `KORINEDK_DIR` en donne un autre. Un fichier en cours y est `<nom>.part` avec son état dans
`<nom>.part.met` (blocs présents, parties vérifiées, hashset, sources connues) : au lancement, chaque `.part.met`
redevient un transfert en pause.

## Modes console et variables

```
main --selftest                         MD4 (vecteurs RFC 1320), liens, types, aller-retour .part.met
main --search "mots"                    connexion au premier serveur qui répond, recherche
main --search-type Audio "mots"         recherche filtrée par type
main --download-link "ed2k://|file|..." télécharge ou reprend en multi-sources
main --part-info fichier.part.met       état d'une reprise
main --download-test "mots"             recherche, puis télécharge le plus petit fichier qui a des sources complètes
```

`KORINEDK_SERVER` (rang du serveur), `KORINEDK_TAB` (`servers`, `search`, `transfers`, `player`), `KORINEDK_TYPE`,
`KORINEDK_DEMO` (recherche au lancement), `KORINEDK_AUTODL`, `KORINEDK_LINK`, `KORINEDK_RESUME`, `KORINEDK_PLAY` :
pour les essais scriptés.

## Les bancs

`bash tools/korinedk/check.sh`, dans Korin : `tools/korinedk/test_multi.cpp` (le moteur seul, sans UIKit) sert un
fichier de 22 Mo par trois faux pairs sur 127.0.0.1 ; phase A, téléchargement interrompu vers 50 % et `.part.met`
vérifié ; phase B, reprise avec un pair en file d'attente qui corrompt une partie, un pair qui se déconnecte en plein
bloc et un pair propre ; le hash complet doit être juste. Puis le `--selftest` de l'app si elle est construite. Il
n'est pas dans le dossier de l'app : `tools/pc/apps.sh` et `pibuild` y compilent tous les `.cpp`.

## Essais

- 26/12/2026, prototype : login réel sur des serveurs eD2k (Low ID derrière la box), recherches typées, un fichier
  téléchargé en entier et vérifié partie par partie, multi-sources prouvé par le banc, reprise après relance.
- 26/12/2026, dans le dépôt : `pibuild app src/apps/korinedk korinedk` sur Korin PC (compilation sans avertissement
  hors `uikit.h`), `--selftest` et `check.sh` OK, fenêtre ouverte et connectée à eMule Sunrise (Low ID).
  L'installation dans `/apps` n'a pas été faite (session sans droits sur `/apps`). Pas construite par la chaîne croisée
  (`tools/pc/apps.sh`), ni pour le Pi.

## Limites

- Pas de Kad, pas d'upload ni de partage (rien n'est publié), pas d'AICH, d'obfuscation, d'échange de sources, de
  crédits ni de Secure User Identification.
- Low ID : seules les sources High ID sont joignables (pas de rappel par le serveur, pas d'UPnP).
- Le hash de l'utilisateur est refait à chaque lancement ; la liste des serveurs est codée en dur (pas de
  `server.met`) ; une recherche ne vise que le serveur connecté.
- Le lecteur dépend de MediaKit : ni H.264, ni H.265, ni AAC.
- Les journaux du moteur et les états qui contiennent un nombre restent en français.

## Reste à faire

1. Une identité stable (hash de l'utilisateur gardé dans `HOME/.config/korinedk`), la liste des serveurs éditable et
   `server.met`.
2. Le partage d'un dossier et l'upload (OP_OFFERFILES, file d'attente montante).
3. Kad (nodes.dat, recherche par mot-clé et par hash), puis le rappel des Low ID, AICH, l'obfuscation.
4. Publier le paquet `korinedk` (nouveau : 1.0.0) avec la prochaine publication des paquets du PC.
