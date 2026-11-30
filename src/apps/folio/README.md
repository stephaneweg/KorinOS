# Folio

Le carnet de notes de la bureautique, de la classe de OneNote (étude et maquettes validées le 29/11/2026 :
[docs/DESIGN-CARNET.md](../../../docs/DESIGN-CARNET.md)). Écrit pour Korin OS, en C++ sur UIKit, sans pont ; le
texte riche est le moteur de Letters, repris tel quel.

    folio [HOME:/documents/folio/Travail.folio]

## Les fichiers

| Fichier | Rôle |
|---|---|
| `store.h` | les carnets sur le disque : `notebook.xml`, `section.xml`, une page par fichier XML (écrit à côté puis renommé) |
| `page.h` | la page (une `ui_view`) : titre, date, conteneurs de notes posés librement, curseur, souris, clavier, indicateurs, liens |
| `secure.h` | les passages protégés : Argon2id et AES-256-GCM (OpenSSL), dialogues, affichage d'une minute, menu d'un passage |
| `sheetobj.h` | les morceaux de Sheet : un classeur dans le carnet, calculé par le moteur de Sheet, dessiné, modifié sur place |
| `export.h` | l'export PDF et l'impression : une page dessinée dans l'écrivain PDF de Letters (`pdfwrite.h`) ou dans `PrintWriter` |
| `diagobj.h` | l'objet Diagramme : un diagramme de l'app Diagram (`src/lib/diagram`) rangé dans `embed/<id>.diagram.svg`, dessiné dans la page, modifié sur place, ouvert dans Diagram |
| `templates.h` | les modèles de page : ceux de Folio (en catégories), ceux de l'utilisateur, le modèle par défaut d'une section |
| `main.cpp` | la fenêtre (disposition B) : ruban, volet des carnets, liste des pages, barre d'état, menus, recherche, enregistrement |

## Le moteur de Letters

Chaque conteneur de notes (et le titre) est un document de Letters (`../letters/doc.h`). Celui que l'on modifie est
échangé avec `wr::g_doc`, le document de l'éditeur de Letters (`edit.h`) : la frappe, l'effacement, les formats, les
listes, l'annulation et le presse-papiers sont ceux de Letters, sans changement. La mise en page est
`layout_para` de `layout.h`, à la largeur du conteneur ; le dessin est celui de `page.h`.

Deux changements dans Letters, sans effet sur lui : la table des styles est un pointeur (`STYLES`, que Folio fait
pointer sur ses polices DejaVu Sans), et `ParaFmt` a un champ `tag` (l'indicateur d'un paragraphe ; 0 dans Letters).

## Un carnet

```
HOME:/documents/folio/Travail.folio/
    notebook.xml          nom, couleur, sections et groupes de sections, dans l'ordre
    s<id>/section.xml     les pages de la section : identifiant, niveau (page ou sous-page), titre
    s<id>/<id>.xml        une page : <Page>, <Title>, <Outline x y w>, <OE> (paragraphe), <T> (texte et format)
    media/<empreinte>/<nom>  les images et fichiers joints, copiés dans le carnet (empreinte : SHA-1 des octets,
                          20 chiffres ; le même fichier collé deux fois n'est gardé qu'une fois, il garde son nom)
    trash/                les pages et sections supprimées (la corbeille de l'étape 2)
    .lock                 tant qu'un Folio a le carnet ouvert
```

Les noms suivent le schéma XML de OneNote (Page, Title, Outline, OE, T) : un import de OneNote n'aura que des noms à
traduire. `HOME:/documents/folio/.open` garde les carnets ouverts d'une fois sur l'autre.

## Fait (étape 1, en cours)

* Carnets, groupes de sections, sections (couleur, renommer, supprimer), pages et sous-pages (monter, descendre,
  abaisser, remonter, supprimer).
* La page libre : un clic sur la page commence un conteneur ; barre pour le déplacer, poignée pour sa largeur ; un
  conteneur vide disparaît.
* Le texte riche de Letters : gras, italique, souligné, barré, couleurs, surligneur, styles (Titre 1 à 3, Citation,
  Code), listes à puces et numérotées (aussi « * », « - » et « 1. » en début de ligne), retraits, alignements.
* Les indicateurs Ctrl+1 à Ctrl+9 (À faire, Important, Question, À retenir, Définition, Idée, Contact, Adresse,
  Téléphone), Ctrl+0 ; un clic coche une tâche ; le nombre de tâches non cochées dans la barre d'état.
* Les adresses web reconnues en tapant ; un clic les ouvre dans Jet.
* L'enregistrement automatique (une seconde après la dernière frappe, et en quittant).
* La recherche dans tous les carnets ouverts (Ctrl+E), sans casse ni accents.
* **Images et fichiers joints** (`<Image>`, `<InsertedFile>` dans la page) : Ctrl+V colle d'abord des fichiers copiés
  dans Fichiers (une image devient une image, le reste un fichier joint), puis une image du presse-papiers (gardée en
  PNG), puis du texte ; Insertion › Image… et Fichier joint… ; des fichiers déposés depuis Fichiers se posent là où on
  les lâche. Une image se choisit d'un clic (huit poignées ; celle du coin change sa taille, proportions gardées), se
  déplace à la souris ou aux flèches, se copie (Ctrl+C : l'image, ou le fichier pour Fichiers), se coupe, se supprime ;
  un double-clic ou Entrée ouvre le fichier dans son app (`ui_assoc_open`). JPEG par `jpeg.c` (celui de Slides).
* Les couleurs du document lisibles en Onyx Noir (la page suit le thème).
* **Étape 2, lot 1** : couleur de page (6 papiers, Givre et Onyx Noir) et lignes de règle (lignées, quadrillé 5 mm,
  1 cm), menu Page ; liens vers une page : `[[titre]]` (taper `[[` propose les pages du carnet, celles de la section
  d'abord, et « Nouvelle page… »), un clic ouvre la page du carnet qui porte ce titre, ou la crée dans la section ;
  résumé des indicateurs (Ctrl+Maj+S, volet de droite) : par indicateur, dans la section, le carnet ou tous les
  carnets, les éléments non cochés seulement si l'on veut ; un clic ouvre la page. Les caractères tapés avec AltGr
  (`[ { @ # €` en AZERTY) sont acceptés.
* **Étape 2, lot 2** : la corbeille du carnet, sous ses sections dans le volet : une page ou une section supprimée y
  reste 60 jours (`trash/<id>.xml` ou `trash/s<id>/`, et `<id>.info` : sa section, son titre, sa date), montrée en
  lecture seule sous un bandeau (Restaurer, Supprimer pour de bon) ; purgée à l'ouverture du carnet. Les versions d'une
  page : son état avant chaque visite où elle change, au plus une toutes les 5 minutes
  (`s<id>/versions/<page>/<secondes>.xml`, 30 jours) ; Page › Versions de la page… ; une version se lit sous un
  bandeau (Restaurer cette version : la page du moment devient une version elle aussi ; Revenir à l'actuelle).
  Sécuriser un passage efface les versions de la page (elles avaient le texte en clair).
* **Étape 2, lot 3** : Fichier › Exporter en PDF… (Ctrl+Maj+E) et Imprimer… (Ctrl+P), la page, la section ou le
  carnet : chaque page est redessinée dans l'écrivain PDF de Letters (polices DejaVu incluses en sous-ensembles, le
  texte reste du texte, les adresses web sont des liens, un signet par page et par section), aux couleurs de Givre ;
  la page est réduite à la largeur d'une feuille A4 si elle est plus large, puis coupée en feuilles entre deux lignes
  de texte, deux rangées de tableau ou deux objets (numéro « 2 / 3 » au pied), ou laissée en une longue page.
  Couleur de page et lignes de règle si on les veut ; les passages sécurisés sortent masqués. L'impression passe par
  le même dessin (`PrintWriter` de PrinterKit) ; sans imprimante, un message le dit. Modèles de page (Insertion ›
  Modèles de page…, écran h) : Vierges, Réunions et projets, Personnel, Papier (15 modèles, écrits dans une petite
  syntaxe dans `templates.h`) et Mes modèles (Page › Enregistrer comme modèle… : le texte de la page, dans
  `HOME:/documents/folio/.templates/<nom>.xml`) ; aperçus dessinés aux couleurs du thème ; couleur et lignes à
  choisir ; « Modèle par défaut de la section » (`template` dans `section.xml`) : Ctrl+N et « + Ajouter une page »
  le reprennent.
* **Étape 2, lot 4 (tableaux)** : les tableaux de Letters dans un conteneur (Insertion › Tableau…, Ctrl+Alt+T) : un
  tableau est une suite de paragraphes marqués de leur cellule (`ParaFmt.tbl/row/col`, `doc.h`), édités par les
  fonctions de Letters (`ed_insert_table`, `ed_table_rows`/`cols`, fusion, `ed_cell_tab`) ; Folio fait leur mise en
  page dans la boîte (`table_layout`, en pixels entiers ; le conteneur s'élargit au tableau), leur dessin (bordures
  toutes, lignes, contour ou aucune, ombrage), le clic dans une cellule, Haut et Bas d'une cellule à l'autre, le menu
  du clic droit, l'export PDF (une rangée n'est jamais coupée entre deux feuilles). Dans la page : `<OE><Table>` avec
  `<Columns>` (largeurs en points comme OneNote, et en twips), `<Row>`, `<Cell>` (`colSpan`, `rowSpan`,
  `shadingColor`, `covered`) et leurs `<OEChildren>`. Pas encore : tirer une bordure de colonne à la souris.
* **Étape 2, lot 4 (mode poche)** : sous 900 px de large (le Pi à 800 × 600, une fenêtre étroite), la disposition
  de poche (écran l) : pas de barre d'état ; ☰ ouvre le **tiroir** (carnets et sections, pages), qui se referme quand
  on choisit ou ajoute une page, ou qu'on touche la page ; les outils qui ne tiennent pas dans le ruban passent dans
  « … » ; les conteneurs sont **montrés en une colonne** (dans l'ordre de leur place, de haut en bas, puis de gauche à
  droite), sans changer la page : chaque boîte garde sa place (`Box::hx`, `hy`, `hw`, `hh`), écrite telle quelle,
  et la retrouve sur un écran large ; une boîte faite dans la colonne prend sa place sous les autres. Déplacer ou
  élargir une boîte : sur le PC. Essayé sous QEMU PC avec un écran de 800 × 600 (`-vga none -device
  VGA,xres=800,yres=600,edid=on`, des variables UEFI neuves).

* **Objets d'une version plus récente** (30/11, folio 1.0.2) : un `<Embedded>` d'un autre genre que `sheet` (le
  diagramme à venir, `kind="diagram"`) ou tout autre élément inconnu de la page est **gardé tel qu'il a été écrit**
  (`BK_OTHER`, son XML dans `Box::raw`, lu par `Xml::raw` d'après `dk_xml_pos`) et réécrit à l'identique ; s'il a une
  place (`x`, `y`, `w`, `h`), il est montré comme « objet d'une version plus récente », se choisit et se supprime, ne se
  déplace pas. Avant, folio 1.0.0 et 1.0.1 le perdaient au premier enregistrement de la page.

* **L'objet Diagramme** (30/11, DESIGN-DIAGRAMMES.md §14.9) : Insertion › Diagramme (ou le bouton ◇) pose un diagramme
  vide, aussitôt modifié sur place ; `<Embedded kind="diagram" w h src="embed/<id>.diagram.svg">`. Au repos, il se
  dessine dans sa boîte (son contenu, à l'échelle), se déplace et se redimensionne comme une image ; double-clic ou
  Entrée : l'éditeur du moteur (`dg::Editor`) reçoit la souris et les touches, dans son cadre (« Diagramme · en
  modification ») ; son menu (clic droit) ajoute des formes, relie, range en organigramme ou en logigramme, ouvre dans
  Diagram (`diagram --embed <fichier>` : Folio relit le fichier quand sa date change), copie (`x-diagram`) ; Échap ou un
  clic ailleurs rend la main à la page, et la boîte suit son contenu. Coller un `x-diagram` (des formes copiées dans
  Diagram) en fait un objet. Export PDF : vectoriel, le texte gardé. Pas encore : son texte dans la recherche.

## Les morceaux de Sheet (tableaux calculés)

Une plage copiée dans Sheet (Ctrl+C) se colle dans Folio (Ctrl+V) comme un tableau qui calcule encore ; Insertion ›
Tableau calculé en pose un vide. C'est un classeur à part, gardé dans le carnet en `embed/<id>.xlsx` (Sheet l'ouvre
comme un autre fichier) et dans la page en `<Embedded kind="sheet" src="embed/<id>.xlsx" x y/>`.

* **Sheet** copie maintenant, à côté du texte, la plage elle-même : un `.xlsx` de la plage posée en A1 (valeurs,
  formules, styles, largeurs des colonnes, hauteurs des lignes), format `x-sheet` du presse-papiers (`clip_xlsx`,
  `src/apps/sheet/main.cpp`). Ctrl+Maj+V dans Folio colle seulement le texte. Une formule qui visait une cellule hors
  de la plage la vise toujours, vide dans le morceau.
* **Le calcul** est celui de Sheet : `../sheet/condfmt.h` et `../sheet/ops.h` (classeur, formules, fonctions, formats
  de nombres, XLSX, ODS ; aucun ne dessine), inclus comme Letters ; `sheetobj.h` dessine aux couleurs du thème
  (remplissages et couleurs du classeur passés par `doc_color` en Onyx Noir).
* **Sur la page** : une étiquette « Sheet · incorporé » ; choisi d'un clic, le tableau montre ses en-têtes, une
  ligne et une colonne de plus pour grandir, et « Ouvrir dans Sheet ». Une cellule se choisit d'un clic ou aux flèches,
  se modifie en tapant (ou Entrée, F2, double-clic ; Entrée ou Tab garde, Échap oublie), Suppr la vide ; le classeur
  est recalculé et écrit. La barre d'état montre la cellule et sa formule. Clic droit : Ouvrir dans Sheet, Recalculer,
  Copier le tableau, Supprimer le tableau. Ctrl+C sur le tableau le copie (texte et `x-sheet`).
* **Ouvrir dans Sheet** lance Sheet sur `embed/<id>.xlsx` ; quand Sheet l'enregistre, Folio le relit (date du fichier,
  vue chaque seconde).

Pas encore : les graphiques de Sheet (`chart.h` dessine par UIKit : à reprendre pour Folio), les cellules fusionnées
et les bordures (une grille fine les remplace), les morceaux liés à un fichier d'origine (bandeau « Mettre à jour »),
les autres apps (Letters, Cardfile, Slides). Seule la première feuille d'un classeur collé est montrée.

## Les passages protégés

On choisit du texte dans une note, puis Édition › Sécuriser la sélection… (Ctrl+Maj+L, ou le bouton « Sécuriser » du
ruban) : un mot de passe (deux fois) et un indice facultatif, lisible de tous. Le texte devient un bloc masqué (un
cadenas, des points). Clic droit sur le bloc : Afficher… (une minute, puis masqué de lui-même ; masqué aussi en
changeant de page), Copier le texte en clair (sans l'afficher ; repris du presse-papiers 30 s après s'il est encore la
dernière copie), Retirer la protection…, Supprimer. Un double-clic l'affiche aussi.

* **Le chiffrement** : clé = Argon2id (RFC 9106) du mot de passe, sel de 16 octets propre au passage, 64 Mio,
  3 passes, 1 voie ; AES-256-GCM, nonce de 12 octets, l'identifiant du passage en données associées. OpenSSL 3.5,
  comme le coffre (`src/svc/keyvault`) et Mail. Dans la page : `<Secure id salt nonce kdf hint>…base64…</Secure>` au fil
  du `<OE>`.
* **Dans le texte**, le passage est un champ de Letters (`FK_APP`, son identifiant en argument) : son texte vient de
  Folio (`g_appField` : trois espaces pour le cadenas, des points, ou le texte en clair quand il est affiché).
* **Le texte en clair ne va jamais sur le disque** : vérifié sous QEMU, le mot de passe essayé n'apparaît nulle part
  dans l'image disque entière. Il n'est pas cherché (Ctrl+E ne lit que les `<T>`), et copier le texte autour copie les
  points. Sécuriser vide l'historique d'annulation du conteneur (il tenait le texte en clair).
* **Le mot de passe** est gardé 15 minutes en mémoire (jamais sur le disque) : afficher un autre passage protégé par lui
  ne le redemande pas. Cinq erreurs de suite : 30 secondes d'attente. Un mot de passe oublié ne se retrouve pas.

Limites : le texte protégé est du texte simple (sa mise en forme n'est pas gardée) et s'affiche sur une ligne (76
caractères au plus) ; clipd garde ses dix dernières copies, la copie en clair y reste même après 30 s (un drapeau
« copie sensible » est à ajouter à clipd : étude §10) ; une page enregistrée avant d'être sécurisée a pu laisser son
texte dans des blocs libres du disque (le système de fichiers, pas Folio). Folio lie OpenSSL : il se construit sur le
PC (`tools/office/build.sh`), pas avec `pibuild` sous Korin (OpenSSL n'est pas dans `/devtools/gcc`), comme Mail ; son
binaire passe de 440 Ko à 3,8 Mo. La protection d'une section entière vient à l'étape 6.

## Essayer (Korin PC sous QEMU)

Vérifié le 29/11/2026 dans le cloud, sur Korin PC (QEMU q35, disque NVMe d'essai), en Givre et en Onyx Noir :
premier carnet, titre, conteneurs, styles, listes tapées, indicateurs, lien, nouvelle page, page relue depuis son
fichier, recherche ; image et PDF insérés, image copiée puis collée par le presse-papiers, page relue avec ses objets ;
mot de passe sécurisé, affiché, masqué de lui-même, protection retirée, image disque fouillée ; tableau calculé saisi
(`=SUM`), relu de son `.xlsx`, copié-collé ; plage copiée dans Sheet (avec ses styles) collée dans Folio ; export PDF
d'une page et d'une section (relu par `pdftotext` et `pdftoppm` : texte, liens, image, fichier, tableau coupé entre
deux rangées, passage masqué), modèles (Réunions, Papier, défaut de la section, Mes modèles). L'impression elle-même
n'est pas essayée (pas d'imprimante dans QEMU). Pas encore essayé sur le Pi : la carte du Pi ne se construit pas dans le cloud aujourd'hui
(l'UIKit en assembleur n'a pas `ui_menu_states`, `vfs` ne s'assemble plus ; sans rapport avec Folio).

```sh
. ~/korin-cloud/env.sh
sh tools/pc/build.sh && ARCH=x86_64 sh tools/posix/build.sh
sh tools/pc/apps.sh folio && sh tools/pc/sysroot.sh && sh tools/pc/sysroot_apps.sh
# une copie de build/pc/sysroot, avec « /apps/folio.app/main » ajouté à la fin de etc/session, puis :
python3 -I tools/pc/mkkorindisk.py build/pc/folio.img --layout zbook --korin-mb 400 --sysroot <copie> \
    --cfg "$(printf 'default = korin\ntimeout = 0')"
python3 -I tools/pc/qemu_nvme.py build/pc/folio.img --boot-disk --snapshot --vars build/pc/vars_folio.fd \
    --qemu "-device qemu-xhci,id=x -device usb-tablet,bus=x.0" --wait 70 --step "abs:X Y" --step "btn:left 1" …
```

Les tailles du texte tombent sur des pixels entiers à 100 % (14, 18, 22, 26 px) : à 14,67 px, le rastériseur
arrondit et le texte dessiné déborde de la mise en page sur un long mot.

## Pas encore

Ce qui manque à UIKit et les étapes suivantes sont dans l'étude (§10 et §13) : diagrammes (étape 3 bis), encre, audio, morceaux de Letters, Cardfile et Slides, import OneNote, protection de section. Export
en Markdown et en paquet `.zip` (écran n) : plus tard. Un modèle de l'utilisateur ne garde que le texte ; le texte des
modèles de Folio est traduit ligne à ligne (`data/lang-en.txt`). Le texte collé est celui de Letters (son propre format entre ses
fenêtres, sinon du texte brut) : le texte riche d'autres apps (`rtf`, `html`) attend que Letters, Jet et clipd le
donnent. Les médias que plus rien ne cite ne sont pas encore effacés (le ramasse-miettes vient avec la corbeille).
