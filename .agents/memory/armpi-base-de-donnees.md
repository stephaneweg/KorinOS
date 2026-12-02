---
name: armpi-base-de-donnees
description: "App Base (comme Access, SQLite, DBKit, concepteur à la LightSwitch) + exposer formulaires/états sur webd avec la connexion Korin : études et maquettes validées le 01/12, étapes 0 à 7 faites (01-02/12) : verrous, DBKit, tables, requêtes, formulaires, webd 1.1, baseweb, états"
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

**01/12 : étape 2, première version de l'app** (`src/apps/base`, README) : accueil + modèles Contacts/Ventes, volet,
onglets, feuille de données (grille dans l'app), concepteur LightSwitch, relation en phrases, schéma, CSV. Construite par
`tools/pc/apps.sh base` (EXTRA libdbkit.a). Vérifiée sous QEMU PC (Givre) par clics ; pas essayé : CSV, Onyx Noir, Pi.
Pièges : l'Entrée qui valide un dialogue ou une cellule arrive aussi à la vue (rouvrait la saisie) ; une ui_label ne
passe pas à la ligne ; DejaVu n'a pas 🔑 ni ⛓ ; TR("Table") rend « Tableau » (dictionnaire commun) ; repeindre le
panneau avant de déplacer des widgets. Essai : arbre réduit avec /apps/base.app et etc/startup.txt, tablette USB,
`qemu_nvme.py --step abs:/btn:` (écran 1280x800 : x*25.6, y*40.96).

**01/12 : étape 2 finie** : listes de choix (contrainte IN + textes dans korin_fields), index par champ (ix_<table>_<champ>),
filtre par colonne, import XLSX (ArchiveKit + DocumentKit) ; contraintes en morceaux « (a) AND (b) » (check_parts).
Essai du modèle sur l'hôte : DBKit + sqlite3.c compilés pour Linux, test C++ avec ASan (scratchpad, rapide). Thème
sombre sous QEMU : `theme = Onyx Noir` dans /etc/theme.txt. Le dialogue de fichiers d'UIKit se pilote par clics.

**01/12 : étape 3 faite** (query.h, qdesigner.h) : grille d'Access, variante simple, SQL à la main, paramètres
vérifiés, totaux, mise à jour/suppression, « Enregistrer comme vue ». Reste : analyse croisée, SQL -> grille. Pièges :
`ui_w_show(w,1)` redessine aussitôt là où est le widget (déplacer AVANT de montrer, sinon trace en (0,0)) ;
`qemu_nvme.py --step type:` ajoute toujours Entrée (valide un dialogue : taper au clavier par `key:` avant) ;
`[ ] { } @ # \ |` tapés par AltGr (`alt_r-…`, ajouté à qemu_pc.py) ; le disque d'essai garde l'état d'un passage à
l'autre (refaire l'image) ; heredoc du Bash abîme `\xC3` (écrire les scripts par Write).

**01/12 : étape 4, première partie** : src/lib/dbforms/dbforms.h (arbre rows/cols/field/label/button/subform, JSON,
mise en page pure ; -I dans apps.sh), form.h (en service), fdesigner.h (concepteur en arbre + aperçu à l'échelle).
Pièges : une ui_view redessinée seule (ui_view_flush) couvre les widgets posés dessus -> FormRun::repaint redessine
la page puis ui_w_draw de chaque widget visible ; ui_w_destroy existe ; grilles des sous-formulaires trouvées par leur
vue (callbacks communs) ; Grid : fixedWhere/fixedCol/listOnly.

**01/12 : étape 4 finie** : expressions d'Access -> SQL dans dbforms.h (`translate`, essai hôte etest), contrôles
calculés (champ « = », recalc à la saisie et quand une grille écrit : `s_fgridChanged`), formulaire sur requête
(`form_source`, lecture seule, paramètres par `ask_params`), ordre de tabulation = ordre de création des widgets
(`bf::tab_order`), 3 actions par bouton, texte des liens dans Grid (`link_items`). Pièges : la division `/` d'Access
est réelle (`* 1.0 /`) ; ctrl-a ne sélectionne pas dans une zone de texte d'UIKit (essai : Fin + Retour arrière) ;
le moniteur tape en AZERTY (`type:` traduit, `[ ]` par AltGr) ; les captures de qemu_nvme vont dans build/pc/.

**01/12 : étape 5 faite (webd 1.1)** : corps, ?, gestionnaires fastcgi (src/sys/webd/fcgic.c ; travailleurs par fork +
setuid + execve, fd 0 = socketpair connecté : essai préalable sous QEMU réussi), sessions et /_korin/login (auth.c),
AUTH_WEB 14 dans authd (pas de coffre, échecs par adresse ; la boucle d'authd efface les données de réponse : reponse_len
pour garder les groupes), src/lib/fcgi + hello.fcgi. Pièges : un programme sur FAT32 ne se lance que d'un dossier de
/etc/exec.txt (ou chmod +x) -> hello.fcgi dans /devtools/bin ; essai e2e : QEMU usb-net + hostfwd 18090->8080, curl de
WSL, le journal n'est écrit qu'à la fin de qemu_nvme (attendre, ne pas tuer) ; KORIN_TEST=1 de tools/pc/build.sh
met le moniteur dans build/pc/esp/korin/boot.cfg (refaire sans). L'utilisateur veut les états (étape 7) après.

**01/12 : étape 7 faite (états, avant la 6 à la demande de l'utilisateur)** : dbreports.h (modèle, JSON, mise en
page en deux passes ; essai hôte rtest), crochet ExprEnv::aggregate (agrégats par groupe), reportrun.h (SQLite ; essai
hôte rrtest), source.h (sorti de form.h, sans UIKit), report.h (aperçu, PDF par ../letters/pdfwrite.h, PrinterKit,
quick_report), rdesigner.h (bandes, points, pas de 1 mm). Pièges : vérifier un PDF de Korin : mcopy depuis la
partition FAT32 « KORIN OS » de l'image (pas la première FAT32 : l'ESP) ; pas de pdftoppm sur l'hôte. Le rendu web des
états est reporté à l'étape 6 (baseweb).

**02/12 : étape 6 faite (baseweb)** : web/baseweb.cpp (FastCGI), web.h (korin_web, can_see), publish.h (dialogues,
webd site handler élevé), ttfmetrics.h (mesure sans UIKit), source.h a link_items et CalcEnv. Essais : hôte btest.sh
(45, ASan) avec mkbase.cpp (base d'essai) et hostinc/archivekit_abi.h (zlib) ; QEMU e2e2.sh (12). Pièges : un compte sans
mot de passe ne s'élève pas (authd, 25/11) ; avec un mot de passe, l'image démarre sur l'écran de connexion (les
touches des étapes y partent) ; fcgi.c se compile en C (pas g++) ; un nom avec « : » n'est pas servi par webd ;
db= d'une ligne handler encodé (%20).

**02/12 après-midi, les « pas faits » du web** : sous-formulaires modifiables (une <form> par ligne, attribut form=),
feuille en pages et double, /lookup + base.js, CSV sans formules, db= absolu (alias HOME:/ remplacé), l'app relit sur
data_version. Essais : btest.sh (87) ; reload.sh (QEMU : les envois curl déclenchés par la ligne « capture » de
qemu_nvme.py lu avec python3 -u : --wait est une attente AVANT les étapes, pas une durée totale).

**How to apply:** les 8 étapes de l'étude sont faites, et `/etc/access.ini` (02/12, accepté par l'utilisateur : vfs
`homes.c`/`access.c`, `/sbin/access`, un fichier et ses -journal/-wal/-shm, pas un dossier ; piège : `str_cat` de
korinrt copie en d et rend la fin, comme stpcpy) ; restent https et le Pi ; ui_grid dans
UIKit reste à faire (manque 1 du design). Réponses dans §12 bis (design) et §13 bis (technique). Voir [[armpi-idee-web]] (webd),
[[armpi-a-faire]] (plan bureautique), [[armpi-pas-de-securite-attaquant]].
