---
name: armpi-carnet
description: Folio, carnet de notes classe OneNote : étude et maquettes validées le 29/11 ; étape 1, images et fichiers, passages chiffrés, morceaux de Sheet codés (src/apps/folio), essayés sous QEMU PC ; demandes de l'utilisateur (presse-papiers complet, chiffrement d'un passage, morceaux de documents)
metadata:
  type: project
---

Chantier commencé le 29/11/2026 à la demande de l'utilisateur : « une app type OneNote vraiment pro, comme celle de
MS Office », quatrième app de bureautique après Letters, Sheet et Slides (ligne « Carnet de notes » de
`docs/BUREAUTIQUE.md`, « À venir », demandée le 19/11).

**Méthode demandée par l'utilisateur** (29/11) : « comme pour les autres gros logiciels, un appel à un UX designer », et
des maquettes soumises à sa validation **avant le code**. Fait : un agent designer a écrit l'étude et les maquettes
(17 écrans a-q + jetons t, 40 états, Givre / Onyx Noir) ; la partie technique (§14) est de l'agent principal.
Étude : `docs/DESIGN-CARNET.md` ; maquettes : `docs/maquettes/carnet/maquettes.html` et
https://claude.ai/artifact/MJTXVQNPANVdhUxQsyH3m8. Validé le 29/11 ; le code commence par l'étape 0.

**Demandes de l'utilisateur, ajoutées en cours d'étude (29/11)** :
- Ctrl+X / C / V de tout : textes, images, URL (qui ouvrent Jet), fichiers…
- **Chiffrer une portion de texte** : sélection, « Sécuriser », mot de passe ; double-clic + mot de passe pour la voir
  en clair. Proposé : Argon2id + AES-256-GCM par OpenSSL, comme le coffre (`src/svc/keyvault`).
- **Morceaux de documents** sur la page (plage de Sheet calculée, diapositive, passage de Letters…) : « un conteneur de
  bouts de documents, un patchwork de données ». Proposé : incorporés par défaut, liés sur demande.

**Décisions de l'utilisateur (29/11, §12 bis)** : nom **Folio** (folio.app, .folio, x-folio ; pas Binder, la
recommandation) ; navigation **B** (deux colonnes à gauche) ; page **sombre en Onyx Noir** (suit le thème) ; import de
OneNote **prévu pour la compatibilité** sans carnet à reprendre (exports .docx/PDF étape 5, `.one`/`.onepkg` étape 6).
Aussi : surface libre ; protection du passage (étape 4) puis de la section (étape 6) ; mot de passe retenu 15 min en
mémoire ; objets incorporés par défaut, liés sur demande ; **aucun lien entre Notes et Folio** (« deux finalités
différentes », Notes = post-its) ; carnets par défaut dans **`HOME:/documents/folio`** ; équations après la version
complète. **Maquettes validées le 29/11** (« les maquettes me conviennent »).

**Écarts trouvés par le designer** : `FRAME_CAP_W` = 102 px + 5 de marge (pas 96) ; barre de menus de 30 px ; fenêtre
agrandie 1920 × 1050 (plus de panel en vue normale depuis le 23/11). Sheet, Slides et Letters ne copient que du texte
brut aujourd'hui (`ui_clip_set`) : les formats `x-sheet`, `rtf`… sont à ajouter.

**Code (29/11, étape 1 en cours)** : `src/apps/folio` (store.h, page.h, main.cpp ; README.md). Chaque conteneur de notes
est un `wr::Doc` de Letters, échangé avec `wr::g_doc` quand on le modifie : l'éditeur de Letters (edit.h) et sa mise en
page (layout_para) servent tels quels. Deux changements dans Letters (version de paquet augmentée) : `STYLES` est un
pointeur (Folio le fait pointer sur ses styles DejaVu Sans), `ParaFmt.tag` (indicateur ; 0 dans Letters). Folio doit
ouvrir DocumentKit et ArchiveKit au démarrage (`documentkit_kit_open`), sinon appel à 0. Tailles du texte en
pixels entiers (21 demi-points = 14 px). Essayé sous QEMU **PC** seulement : la carte du Pi ne se construit pas dans le
cloud (UIKit asm sans `ui_menu_states`, `vfs` : « Address cannot be reached ») ; le réseau `usb-net` de l'image
d'essai ne marche pas (usbnet : « pas une interface ECM ») : Folio lancé par etc/session, piloté par qemu_nvme.py.
Images et fichiers joints faits le 29/11 (media/<sha1>/<nom>, Ctrl+V fichiers > image > texte, dépôt, Insertion),
essayés sous QEMU PC (dialogue d'ouverture piloté en tapant le chemin dans « Nom »).
**Passages protégés faits le 29/11** (secure.h) : champ Letters `FK_APP` + crochet `g_appField` (doc.h), Argon2id
64 Mio/3 + AES-256-GCM par OpenSSL (Folio lié à OpenSSL : plus de pibuild, 3,8 Mo), `<Secure>` dans la page ; vérifié :
le clair absent de toute l'image disque. Pièges : Entrée dans un champ de dialogue maison ne valide pas (rappel
`dlg_fn`) ; le clic droit sur une `ui_view` arrive en UN_CONTEXT au programme, pas à sa fonction de souris ; ☐ (U+2610)
dans `ui_toolbar_add` devient l'icône « nouveau » ; DejaVu n'a pas de cadenas.
**Morceaux de Sheet faits le 29/11** (sheetobj.h) : moteur de Sheet inclus (`ss`, condfmt.h + ops.h, sans UI),
`embed/<id>.xlsx`, `x-sheet` = .xlsx de la plage ajouté au Copier de Sheet (`clip_xlsx`, version de sheet augmentée) ;
essayé sous QEMU PC, Sheet → Folio compris (Sheet lancé après Folio dans etc/session ; carnet d'essai préparé pour
éviter le dialogue). Pas encore : graphiques, fusions, bordures, morceaux liés. Reste : README de l'app et §13.
**Étape 2 (29/11)** : lot 1 (couleur et lignes de page, `[[page]]`, résumé des indicateurs), lot 2 (corbeille visible,
versions de page), lot 3 (`export.h` : export PDF page/section/carnet et impression par le même dessin ; `templates.h` :
modèles, Mes modèles, modèle par défaut de la section dans `section.xml`). Reste le lot 4 : tableaux dans le texte,
mode poche (800 × 600, tactile). Pièges : `ui_button` est l'ancien bouton **dessiné** (pas de poignée : `ui_w_*` dessus
fait tomber l'app) — le widget est `ui_pushbutton` ; `print_dialog` rend 0 sans rien dire s'il n'y a pas d'imprimante
(Folio teste `print_printers` avant) ; une clé de `lang-en.txt` ne peut pas contenir de `\n`. Essai : `NOSNAP=1` sur
`folio_run.py` (scratchpad) garde le disque, puis `dd` de la partition KORIN OS (secteur 145408) et `mcopy` pour
relire un PDF exporté (`pdftotext`, `pdftoppm`).
**Publié le 29/11** : branche fusionnée dans main (205e874, conflit seul : la liste des apps de tools/office/build.sh,
folio + imgmount gardés), puis **folio 1.0.0 PC** (`pub.py folio --new --tree build/pc/apps/sdroot --api`, abi 633,
6ed9a70 ; pub.py retire la ligne `folio = 1.0.0` de [pc] de versions.ini, 1.0.0 étant la valeur par défaut). Pas
publiés : folio pour le Pi (jamais lancé sur le Pi), sheet 1.0.10 PC / 1.0.6 Pi (le format `x-sheet` du Copier, pour
coller une plage dans Folio) et letters 1.0.13 / 1.0.6 (STYLES en pointeur, sans effet visible) : versions déjà
montées dans versions.ini.
**Diagrammes (décision du 29/11)** : objet Diagramme dans Folio (SVG dans le carnet) **et** une nouvelle app de
bureautique de diagrammes (organigrammes, schémas : boîtes, liens, flèches) ; maquettes du designer d'abord ; après le
lot 4 de l'étape 2 ; moteur commun aux deux (DESIGN-CARNET.md §12 bis question 11, étape 3 bis).
**Lot 4 fait (29/11, sur la branche, pas encore dans main ni publié)** : tableaux dans le texte (ceux de Letters ;
`table_layout`/`draw_table`/`box_hit` dans page.h, `<OE><Table>` dans store.h, export PDF) et mode poche (< 900 px :
tiroir, « … », colonne avec places gardées dans `Box::hx…`). Pièges : le clic droit sur la vue arrive tantôt en
UN_CONTEXT, tantôt à la fonction de souris (bouton 2) : les deux appellent `page_context` ; `ui_popup_local` d'un long
menu se remonte seul. **Essai à 800 × 600 sous QEMU PC** : `-vga none -device VGA,xres=800,yres=600,edid=on` et un
fichier de variables UEFI neuf (scratchpad/tools/pocket_run.py).
**Diagrammes (30/11)** : étude `docs/DESIGN-DIAGRAMMES.md` et maquettes `docs/maquettes/diagrammes/maquettes.html`
(designer, 15 écrans, 46 états) **validées**. Réponses : nom **Diagram** (pas Schema : les maquettes disent encore
Schema), `.diagram.svg` (SVG qui garde le diagramme), `x-diagram`, enregistrement automatique, Visio plus tard ; le reste
selon les recommandations (§12 bis), moteur C++ commun dans `src/lib/diagram`. Étape 0 : folio 1.0.2 garde les objets
inconnus (`BK_OTHER`, `Box::raw`, `Xml::raw` par `dk_xml_pos`). À faire ensuite à l'étape 0 : chemins dans
`letters/pdfwrite.h` (+ relais dans `pdfprint.h`), puis le moteur (étape 1).
**Diagrammes codés (30/11, sur la branche)** : moteur `src/lib/diagram` (dg ; banc `tools/diagram/bench.cpp` + `shoot.js`,
sur l'hôte), app `src/apps/diagram` (Diagram : bibliothèque, planche, propriétés, pages, PDF/SVG, `.last`, `--embed`),
objet `BK_DIAGRAM` de Folio (`diagobj.h`, crochets `g_diag*` de page.h, `embed/<id>.diagram.svg`). Essais : Diagram
sous QEMU par scratchpad/tools/diag_run.py (remplace folio par diagram dans etc/session de l'image d'essai : remettre
folio pour folio_run.py) ; un nom de fichier accentué dans l'image d'essai la casse (le disque ne démarre plus).
**Publié le 30/11** : main 7724bc7 (fusion de la branche : moteur, app Diagram, objet de Folio), puis **diagram 1.0.0 PC**
(`pub.py diagram --new --tree build/pc/apps/sdroot --api`, abi 633) et **folio 1.0.3 PC**. Pas sur le Pi. Pas encore
vérifiés à l'écran : Onyx Noir et le mode poche de Diagram.
