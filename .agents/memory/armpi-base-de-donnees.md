---
name: armpi-base-de-donnees
description: "App Base (comme Access, SQLite, DBKit, concepteur à la LightSwitch) + exposer formulaires/états sur webd avec la connexion Korin : études et maquettes validées le 01/12, étapes 0 (verrous) et 1 (DBKit) faites le 01/12"
metadata:
  type: project
---

Le 30/11/2026, l'utilisateur a demandé une étude technique et une étude de design pour l'app de base de données
(comme Access, données en SQLite : tables, vues, requêtes, formulaires, états), avec une fonction de plus : **exposer
un formulaire ou un état sur webd** (`site/Forms/<nom>`, `site/Reports/<nom>`), seulement ceux cochés « Exposer »,
l'autorisation par la **connexion Korin**. C'est aussi le début des **exécutables de webd** (natif d'abord, C# et PHP
plus tard) ; le module de la base de données est le premier.

Documents : `docs/etude/BASE-DE-DONNEES.md` (§13 bis : réponses), `docs/DESIGN-BASE-DE-DONNEES.md` (§12 bis : réponses
et questions 12 à 14), `docs/maquettes/base/maquettes.html` (13 écrans a–m, 26 états, Givre/Onyx Noir).

**Décisions de l'utilisateur (30/11)** : nom **Base** (`base.app`, `HOME:` / `PUBLIC:/documents/base` ; extension
`.base.db` retenue le 01/12) ; kit **DBKit** (préfixe `db_`) ; formulaires et états **dans le fichier
SQLite** (`korin_objects`, JSON) ; verrous de fichiers **dans vfs** en étape 0 ; tables STRICT ; expressions par
SQLite ; **BASIC des formulaires plus tard** ; FastCGI (natif, sur socketpair connecté ; PHP demandera un vrai socket
d'écoute) et proxy (.NET) ; **connexion aussi en http** (avertissement, cookie Secure seulement en https) ; `AUTH_WEB` ;
travailleur au compte du publieur **ou d'un autre compte** (base dans PUBLIC ou règle `/etc/access.ini`, élévation) ;
qui voit / mode **demandés au moment de cocher Exposer** ; **pas d'import Access** ; **PC d'abord**, Pi plus tard ;
Cardfile reste. Concepteur : **à la Visual Studio LightSwitch** (table et ses relations au même endroit, relation dite
en phrases), **maquettes validées le 01/12** ; schéma d'ensemble gardé en lecture seule ; requêtes : grille d'Access
**et** variante simple (filtre, tri, paramètres) ; **formulaires sans position libre** : piles et grilles (StackPanel,
GridView) ; les états gardent bandes et points (lecture de l'étude). Exposer : par défaut **le compte actuel** seul.

**Why:** ligne « À venir » de BUREAUTIQUE.md (19/11) ; même démarche que Diagram et Folio (étude puis maquettes
validées avant le code).

**01/12 : étape 0 faite (verrous)** : vfs `src/svc/vfs/locks.c` (V_LOCK 59), libposix `fd.c` (fcntl, flock, lockf,
close) ; vérifié sur l'hôte et sous QEMU PC (`posixtest lock` 14/14, pas de régression) ; pas essayé sur le Pi, pas
de paquet publié ; reste l'essai à deux sqlite3 (étape 1, DBKit) et `pdfwrite.h` commun. Recette d'essai PC : arbre
réduit (sans vkkit/glkit/mediakit/soundfonts/fonts : partition de 65 Mo), `EFI/BOOT/BOOTX64.EFI` dans l'arbre (OVMF
sans shell), programme à essayer en ligne de `etc/services.txt` (sortie au journal), `qemu_nvme.py --boot-disk --log`.
Piège : un script Python qui écrit en mode texte sous Windows passe le fichier en CRLF : `newline=''`.

**01/12 : étape 1 faite (DBKit)** : bibliothèque **statique** `src/lib/dbkit` (libdbkit.a sur libposix, SQLite
dedans, pas de kit .so : les kits sont sans libc ; réversible, API `db_*` seule visible), `tools/dbkit/build.sh` ->
build/pc/dbkit (sqlite3, dbtest). Correction de libposix trouvée par l'essai : taille d'un fichier ouvert = max(AppKit,
vfs) toujours (avant : seulement si deux descripteurs dans le même process) ; sans elle, SQLITE_CORRUPT à plusieurs
process. Écritures concurrentes : `db_begin(DB_IMMEDIATE)` et réessayer sur DB_BUSY (SQLite sans file équitable).
Vérifié sous QEMU PC : dbtest 17/17 (/tmp 4x300, FAT32 3x150), sqlite3, posixtest 129/0. Limite : ino_t 16 bits.

**How to apply:** prochaine étape : 2 (l'app Base, les tables : accueil, concepteur LightSwitch, feuille de données,
import CSV), avec la grille d'UIKit (manque 1 du design), quand l'utilisateur lance le code. Réponses dans §12 bis (design) et §13 bis (technique). Voir [[armpi-idee-web]] (webd),
[[armpi-a-faire]] (plan bureautique), [[armpi-pas-de-securite-attaquant]].
