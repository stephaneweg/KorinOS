---
name: korin-dev-packages
description: Faire et publier des paquets de Korin OS depuis le dépôt (sur le PC) — tools/pkg/packages.ini, versions.ini, mkrepo.py, publish.sh, paquets d'apps, gros paquets découpés ou en Release. À charger pour ajouter une app à un paquet, changer une version ou publier ; pour installer sur la machine, voir korin-sys-packages.
---

# Paquets : construire et publier (dépôt)

Référence : `docs/PAQUETS.md`, et l'en-tête de `tools/pkg/packages.ini`.

## Où publier : le dépôt `stephaneweg/korin-package` (depuis le 09/12/2026)

**Les paquets se publient dans `stephaneweg/korin-package`** (GitHub Pages :
`https://stephaneweg.github.io/korin-package`), **plus dans `packages/` de KorinOS** : cet ancien dépôt ne sert plus
qu'à faire migrer les systèmes installés ; n'y publiez rien.

- À la racine : `index-pi4.txt`, `index-pi5.txt`, `index-pc.txt` et leurs `.sig` (même clé).
- Archives : `pi/` (Pi 4 et Pi 5), `pi/pi4/` ou `pi/pi5/` (un paquet propre à un modèle : `model = pi4|pi5` dans
  `packages.ini`), `pc/` (le PC). Les gros paquets (`release = 1`) restent dans la Release `packages` de KorinOS.
- L'outil : **`tools/pkg/pub.py`**, sur un clone de korin-package (`KORIN_PKG_REPO_DIR`, sinon `../korin-package`) :
  `python3 tools/pkg/pub.py NOM [--pi] [--tree DOSSIER] [--only FICHIERS…] [--add-new] --dry-run`, puis sans
  `--dry-run` avec `--yes`. Il signe, vérifie (checkrepo), committe et pousse korin-package, puis `versions.ini`
  dans KorinOS. Avant : `git fetch origin main` et fusionner.
- `publish.sh` et `mkrepo.py --pkgrepo` (reconstruction complète d'un système) visent korin-package depuis le 09/12/2026 ;
  `pub.py` reste le chemin ordinaire (un paquet à la fois).
- Si le dépôt redevient trop gros (GitHub Pages : 1 Go), l'utilisateur le scindera en deux (Pi, PC).

## Ce qui fait un paquet

- **`tools/pkg/packages.ini` :** une section `[nom]` par paquet, qui prend des fichiers de `build/sdroot/`.
  - `title`, `category`, `summary`, `author`.
  - `files` : un fichier, un `dossier/` (tout ce qu'il contient) ou un motif ; `!motif` laisse ces fichiers à un
    paquet plus loin. **Un fichier va à la première section qui le nomme.**
  - `config` : les fichiers de l'utilisateur, écrits une fois et jamais écrasés s'ils ont changé.
  - `needs = autre >= 1.0` ; la ligne `abi >= N` est ajoutée d'office depuis les tables des kits.
  - `required = 1` : le paquet ne se retire pas. `restart = 1` : il est mis en place au prochain démarrage.
  - `replaces`, `root`, `split = MOTIF MO` (découpe en `<nom>-data-N`), `release = 1` (archives dans la Release
    `packages` de KorinOS, au-delà de la limite de GitHub Pages).
- **`[*apps]`** fait un paquet de chaque app restante (titre et catégorie pris dans son `app.txt`). `[app.<nom>]` lui
  ajoute des extras.
- **`home/`** n'est jamais écrasé. `var/` et `etc/wifi*` ne vont dans aucun paquet.
- **`tools/pkg/versions.ini`** porte les versions : `armpi = AAAA.MM.N` pour le système, `1.0.0` par défaut pour un
  nouveau paquet. **Changer les fichiers d'un paquet sans augmenter sa version est une erreur** de `mkrepo.py` ;
  `--bump` augmente le dernier nombre.

## Publication complète d'un système (publish.sh)

1. `wsl sh tools/pkg/build.sh` : pkg, pkgd et pkgman.
2. Construire ce qui a changé : `wsl sh tools/office/build.sh <app>` pour une app en C ou C++.
3. `.\build.ps1` : prépare `build/sdroot` et la base `var/pkg/db` (PC : `ARCH=x86_64`, `build/pc/sysroot`).
4. `ONYX_PKG_KEY_FILE=<clé.pem> sh tools/pkg/publish.sh [--push]` :
   - le clone de korin-package : `KORIN_PKG_REPO_DIR` ou `../korin-package` (cloné s'il manque, à jour, propre) ;
   - `mkrepo.py --pkgrepo --bump --db` : `index-pi4.txt` et `index-pi5.txt` + `pi/` (PC : `index-pc.txt` + `pc/`) ;
     un paquet `model = pi4|pi5` de `packages.ini` va dans `pi/<modèle>/` et le seul index de ce modèle ;
   - `checkrepo.py DOSSIER CLE.pub INDEX --release-absent-ok` sur chaque index ;
   - un commit dans korin-package, un autre dans KorinOS (`versions.ini`) ;
   - **il ne pousse qu'avec `--push`**.

Sans clé, il ne fait rien ; avec une clé qui n'est pas celle des cartes, il s'arrête avant le commit.

Depuis une machine qui n'a pas construit les gros paquets de WSL (WebKit, .NET…), `mkrepo.py --keep-unbuilt` garde
tels quels ceux déjà publiés.

## Règles

- **Publier est visible de toutes les cartes :** ne lancez `publish.sh --push` que si l'utilisateur le demande, et dites
  quels paquets changent de version.
- **La clé de signature est un secret :** ne la lisez pas et ne la recopiez pas. Demandez son chemin à l'utilisateur.
- **N'augmentez que les paquets dont les fichiers ont changé.** Les commits du dépôt le disent, par exemple
  « Paquets : budget 1.0.2 (…), seul paquet changé ».
