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

## Essayer (Korin PC sous QEMU)

Vérifié le 29/11/2026 dans le cloud, sur Korin PC (QEMU q35, disque NVMe d'essai), en Givre et en Onyx Noir :
premier carnet, titre, conteneurs, styles, listes tapées, indicateurs, lien, nouvelle page, page relue depuis son
fichier, recherche ; image et PDF insérés, image copiée puis collée par le presse-papiers, page relue avec ses objets. Pas encore essayé sur le Pi : la carte du Pi ne se construit pas dans le cloud aujourd'hui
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

Ce qui manque à UIKit et les étapes suivantes sont dans l'étude (§10 et §13) : images collées, fichiers joints,
tableaux, liens `[[page]]`, résumé des indicateurs, modèles, versions, corbeille visible, export PDF, encre, chiffrement
d'un passage, morceaux de documents, mode poche. Le texte collé est celui de Letters (son propre format entre ses
fenêtres, sinon du texte brut) : le texte riche d'autres apps (`rtf`, `html`) attend que Letters, Jet et clipd le
donnent. Les médias que plus rien ne cite ne sont pas encore effacés (le ramasse-miettes vient avec la corbeille).
