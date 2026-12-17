---
name: armpi-korin-package
description: "Dépôt de paquets korin-package (09/12/2026) : arborescence, trois index signés, pub.py, migration depuis KorinOS/packages, Release pour les gros fichiers, limite de 1 Go"
metadata:
  node_type: memory
  type: project
  modified: 2026-12-09T16:10:00.000Z
---

**Depuis le 09/12/2026, les paquets se publient dans le dépôt `stephaneweg/korin-package`** (GitHub Pages :
`https://stephaneweg.github.io/korin-package`), plus dans `packages/` de KorinOS (demande de l'utilisateur : libérer
le site de KorinOS, qui dépassait 1 Go et dont les déploiements échouaient à « syncing_files »).

Arborescence (branche main) :
- racine : `index-pi4.txt`/`.sig`, `index-pi5.txt`/`.sig`, `index-pc.txt`/`.sig` (même clé ECDSA que
  avant ; `[repo] model = pi4|pi5|pc`) ;
- `pi/` : archives du Pi (communes Pi 4 et Pi 5), `pi/pi4/` et `pi/pi5/` : propres à un modèle ; `pc/` : archives du
  PC, plus `pc/installkey.txt`/`.sig` ; icônes dans `<dossier>/icons/<nom>.bmp` ;
- l'index du PC cite les archives `arch = any` du Pi par `pi/x.opk` ;
- les gros paquets (`release = 1`) restent dans la Release « packages » de **KorinOS** (adresse complète dans
  l'index ; PC : préfixe `pc-`). Envoi depuis le cloud : branche `release-upload/*` + workflow release-upload.yml.

Client (`src/lib/pkg/pkglib.h`) : `pkg.ini` a `repo = ` et `index = ` (`index-pi4.txt`, `index-pc.txt`…) ; la
signature est le nom de l'index avec `.sig` ; le numéro de série anti-retour est rangé sous `repo/index`. Sans
`index`, korin-package prend PKG_INDEX, tout autre dépôt (dossier local, clé d'installation du PC) `index.txt`.

**Migration** : pkgman 1.0.13 (Pi) et 1.0.31 (PC), publiés le 09/12 dans korin-package **et** dans l'ancien dépôt
(KorinOS/packages, packages/pc) : un pkg qui lit encore l'ancienne adresse dans `/etc/pkg/pkg.ini` la réécrit vers
korin-package (si root ou --root ; sinon il s'en sert en mémoire seulement). L'ancien dépôt n'est plus mis à jour
ensuite (sauf nouvelle migration) ; ne pas y republier.

Publier un paquet : `python3 tools/pkg/pub.py NOM [--pi] [--tree DIR] [--only …] [--dry-run] [--yes]`, clone de
korin-package dans `KORIN_PKG_REPO_DIR` ou `../korin-package` (dans le cloud : /home/user/korin-package, cloné avec
add_repo). Un paquet du Pi va dans les deux index du Pi sauf `model = pi4|pi5` dans packages.ini (archive alors dans
`pi/pi4` ou `pi/pi5`). L'ancienne archive n'est retirée que si plus aucun index ne la cite. versions.ini est commité
à part dans KorinOS (pub.py lit versions.ini dans HEAD). Toujours `git fetch origin main` et fusionner avant.

Installateur Windows du Pi (1.3.x) : lit `index-<modèle>.txt` de korin-package, choix Pi 4 / Pi 5, écrit
`etc/pkg/pkg.ini` avec l'index du modèle.

publish.sh/mkrepo.py --pkgrepo/checkrepo.py adaptés le 09/12 (c20b75cb ; essais sur une copie du dépôt : mêmes
sections, archives attendues ; un paquet déjà en Release et inchangé y reste cité ; une archive citée par un autre
index n'est pas effacée) ; publish.sh lui-même pas encore lancé de bout en bout. Reste : tools/pc/keyinfo.py, docs
(PAQUETS.md, INSTALLATEUR-PI.md, pages de téléchargement).

**Si la taille pose à nouveau problème, l'utilisateur scindera en deux dépôts (un pour le Pi, un pour le PC)**
(09/12).

Publier depuis le PC Windows (09/12) : pub.py dans WSL (le Python de Windows n'a pas cryptography), --key
/mnt/c/Projects/onyx_pkg-key.pem.txt --no-push, puis git push depuis Windows (WSL n'a pas d'accès GitHub) ; un seul
paquet non poussé à la fois (pub.py refuse un HEAD en avance). Le clone C:\Projects\korin-package doit avoir
core.autocrlf=false (sinon WSL voit tous les index changés) et user.name/email dans sa config locale.
