# Diagrammes de Korin : étude de design

Étude du 30/11/2026, pour la ligne **Diagrammes** de `docs/BUREAUTIQUE.md` (« À venir », demandée le 19/11) et pour la
décision du 29/11 (`DESIGN-CARNET.md`, §12 bis, question 11) : **une app de bureautique** de la classe de **Microsoft
Visio** et de **draw.io** (diagrams.net), native pour Korin (C++ sur l'UIKit de l'OS), Pi et PC, **et un objet
Diagramme** dans les pages de Folio. Les deux partagent un seul moteur (modèle, formes, liens et leur routage, mise en
page automatique, dessin, fichier), rangé dans une bibliothèque commune et pas dans Folio. Elle suit la forme de
`docs/DESIGN-CARNET.md` (§1 à §14). Le nom de l'app est à choisir (question 1) ; les maquettes l'appellent
**Schema**, la recommandation. **Rien n'est validé** : l'étude et les maquettes attendent la réponse de l'utilisateur.

Hors du sujet pour l'instant, comme décidé le 29/11 : le diagramme écrit en texte (façon Mermaid) et l'insertion d'un
SVG quelconque. Ils restent des pistes (§13, étape 6), sans écran.

**Maquettes** : [maquettes/diagrammes/maquettes.html](maquettes/diagrammes/maquettes.html) (un seul fichier, sans
ressource externe ; à ouvrir dans un navigateur ; pas encore publié en ligne). Quatorze écrans, de **a** à **n**, plus
un écran des jetons (**t**) ; 1920 × 1080, sauf le Pi et le mode poche de Folio (800 × 600) ; un sélecteur d'écran, un
bouton *État* (quarante-six états en tout), Givre / Onyx Noir / Auto en haut à droite, *Taille réelle* ou *ajustée*,
et un bouton qui montre la zone `FRAME_CAP_W`. Les 92 captures de vérification (Playwright, chaque état dans les deux
thèmes) ne sont pas dans le dépôt : la page les refait.

**Niveau de preuve.** HTML aux pixels réels ; couleurs de l'interface par des variables CSS nommées comme les jetons,
aux valeurs de `uk_theme.c` (`uk_jet_givre`, `uk_jet_noir`, `uk_jet_more`) ; géométrie de Givre calme et de
`uk_mt_tab` (`uk_widgets.c` : texte 14, petit 13, ligne 30, contrôle 32, menu 28 à la grande échelle ; 36 partout en
densité tactile). Polices DejaVu Sans, Serif, Mono en tailles entières. Les diagrammes des maquettes sont dessinés par
un petit moteur écrit pour l'étude (formes, liens coudés à coins ronds, pointes, étiquettes), aux couleurs du
document (§9). Chaque capture a été vérifiée par un script : aucun texte ni élément cliquable dans les 112 px du haut à
droite (sur les 32 px du haut de la fenêtre), aucun texte coupé sans le vouloir (une ligne ou une boîte de hauteur
fixe), aucun débordement, et un contraste d'au moins 4,5:1 pour **tout** texte, y compris le texte posé dans une forme
(calculé sur la couleur réelle du texte et sur le remplissage réel de la forme, dans le thème de l'élément). Résultat :
**zéro défaut**. Les icônes sont dessinées pour l'étude ; les vraies viendront de `tools/icons`.

**Écarts avec la consigne et avec les études précédentes, vérifiés dans le code :**

* `FRAME_CAP_W` vaut **3 × 28 + 18 = 102 px** (`src/inc/armpi.inc`), plus une marge de 5 : les boutons du cadre
  occupent 107 px. Les maquettes en laissent **112** libres, comme celles du carnet.
* **`pdfwrite.h` ne sait pas tracer de chemin.** Le `Writer` de Letters n'a que `fill_rect`, `glyph`, `image` et
  `image_jpeg` (`src/apps/letters/pdfwrite.h`) : de quoi écrire du texte et des images, pas un trait oblique, une
  courbe ni un losange. PrinterKit, lui, a `print_path_move`, `_line`, `_curve`, `_close`, `_fill`, `_stroke`
  (`printerkit.abi`), mais son `PrintWriter` (`include/pdfprint.h`) ne les relaie pas. L'export PDF d'un diagramme (et
  celui de l'objet Diagramme par Folio) demande d'ajouter les chemins au `Writer` et au `PrintWriter` (§10, §14). Le
  chemin de PrinterKit n'a ni tirets, ni bouts ni jointures réglables, ni transparence (`PJR_PATH` : couleur,
  épaisseur, verbes) : le moteur fera ses tirets et ses jointures lui-même.
* **Un format de presse-papiers n'est pas dans `KITS.md`** : Vector copie et colle `image/svg+xml`
  (`src/apps/vector/ui/commands.cpp`). L'app s'en sert (une copie de Schema se colle modifiable dans Vector).
  **Letters, Slides et Sheet ne collent pas d'image** : seuls Folio et Paint lisent `ui_clip_get_image`. Une copie de
  diagramme n'arrive donc chez eux qu'en texte (§4 l, §10).
* **Folio 1.0.0, publié, jette un objet qu'il ne connaît pas.** Son lecteur de page refuse un `<Embedded>` dont le
  genre n'est pas `sheet` (`src/apps/folio/store.h` : `box_free`, puis `continue`). Un carnet qui contient un objet
  Diagramme, ouvert par un Folio 1.0, perdrait l'objet au prochain enregistrement de la page. Folio doit d'abord
  apprendre à **garder** un objet inconnu (§11, §13 étape 0).
* **Elegant garde F10 et F11** avant l'application (`src/sys/elegant/core.inc` : F10 recompose, F11 donne l'état et
  cache la barre en mode poche). La « pleine page » par F11 de `DESIGN-CARNET.md` §8 ne peut pas marcher ; l'app de
  diagrammes cache ses panneaux par **Ctrl+F1**, comme le ruban d'Office.
* `ui_menu` a des sous-menus (`menubar.c` : « un menu d'application ou un de ses sous-menus ») et 16 Ko de texte
  (`WS_MENU_MAX`) : les faits F2 et F3 de `UX-VECTOR.md` (pas de sous-menu, 2 048 octets) ne sont plus vrais.
* L'outil Connecteur de Vector existe (`src/apps/vector/ui/tools3.cpp`) : il relie le **centre** d'un objet au centre
  d'un autre, droit ou en un seul coude, avec les attributs d'Inkscape (`inkscape:connector-type`,
  `inkscape:connection-start`, `-end`), et se recalcule à la fin d'un glisser. Pas de point d'accroche, pas
  d'évitement. C'est un départ pour Vector, pas un moteur de diagrammes (§2, §14.11).
* UIKit charge **Inter** quand le fichier est là, DejaVu Sans sinon (`uk_core.c`). Les maquettes sont en DejaVu ; les
  textes des formes sont mesurés avec la police du **document** (DejaVu Sans, gardée dans le fichier), pas celle de
  l'interface, pour qu'un diagramme coupe ses lignes de la même façon partout.

---

## 1. Les principes

1. **La page d'abord.** À 1920 × 1080, la planche fait 1306 × 912 px et montre une page A4 paysage entière à 100 % ;
   la bibliothèque (272 px) et les propriétés (320 px) se replient (Ctrl+F1 les cache toutes les deux). Le ruban fait
   84 px, la barre des pages 32.
2. **Les liens tiennent.** Un lien est attaché à des formes, pas à des coordonnées : on déplace une forme, ses liens
   suivent et se retracent ; rien ne se détache sans qu'on le voie (un bout libre est dessiné creux). C'est ce qui
   sépare cette app de Vector.
3. **Ranger sans effort.** Grille de 5 mm, repères d'alignement pendant le glisser, ajout rapide d'une forme reliée,
   mise en page automatique (arbre, couches, radiale). On ne règle pas un pixel à la main pour qu'un schéma soit net.
4. **Des formes qui savent ce qu'elles sont.** Une carte d'organigramme connaît son responsable, une décision ses
   sorties, un couloir ses formes : les gestes suivent (Entrée ajoute un subordonné, Tab la sortie suivante).
5. **Rien à enregistrer.** Comme Folio : l'état est dit en un mot (« Enregistré »), les versions rattrapent les
   erreurs (question 3).
6. **Givre calme.** L'accent marque le choix ; les repères ont une couleur à part (magenta) pour ne pas se confondre
   avec lui. Les couleurs du **document** sont des données nommées d'après son thème, avec une valeur pour Givre et une
   pour Onyx Noir, lisibles dans les deux (§9). Aucun fondu ; réponse sous 50 ms, y compris pendant un glisser.
7. **Un moteur, deux portes.** L'app et l'objet Diagramme de Folio dessinent, routent et enregistrent de la même
   façon ; un diagramme passe de l'un à l'autre par le presse-papiers ou par « Ouvrir dans Schema ». Sur le Pi, un
   panneau à la fois, des cibles de 36 px.

## 2. Visio, draw.io, les autres, Korin

| Sujet | Visio | draw.io, Lucidchart, yEd, Excalidraw | **Korin** | Pourquoi |
|---|---|---|---|---|
| Fenêtre | Ruban complet, gabarits à gauche, volet Forme à droite, pages en onglets | draw.io : formes à gauche, format à droite, pages en bas. Lucidchart : de même. Excalidraw : une barre flottante | **Comme draw.io** : bibliothèque à gauche, planche, propriétés à droite, pages en bas ; **ruban léger** (5 onglets texte, une rangée d'outils, des onglets de contexte) | La disposition que tout le monde connaît ; le ruban léger est celui de Folio |
| Bibliothèque de formes | Gabarits par métier (des centaines), recherche | draw.io : bibliothèques à cocher, recherche ; yEd : palettes | **Huit catégories** (Favoris, De base, Logigramme, Organigramme, Flèches, Réseau, UML simple, Plan simple), environ 60 formes en v1 ; recherche dans toutes | Peu, mais bien faites ; « Plus de bibliothèques… » pour la suite (BPMN, électricité…) |
| Liens | Connecteurs « dynamiques » : collés à la forme ou à un point | draw.io : points fixes ou contour flottant ; Lucidchart : de même | **Deux attaches** : sur un point (fixe), sur la forme (au plus court, le bout glisse sur le bord) | Les deux usages existent ; on les distingue au lâcher, sans réglage |
| Routage | Coudé, droit, courbe ; contourne les formes ; sauts aux croisements | draw.io : coudé sans vrai évitement ; yEd : routage orthogonal très bon (à la demande) | **Coudé par défaut, avec évitement** (graphe de visibilité, §14.4), droit, courbe ; segments déplaçables ; sauts en option | Un lien coudé qui traverse une forme est le défaut le plus visible des outils gratuits |
| Ajout rapide | Flèches bleues autour d'une forme (« Connexion automatique ») | draw.io et Lucidchart : de même | **Quatre flèches** à 18 px des côtés ; clic : une forme reliée et alignée ; Ctrl+flèche au clavier | Le geste le plus rapide pour faire un logigramme |
| Mise en page automatique | Disposition de page (arbre, flux, radiale…) | yEd : la référence (hiérarchique, arbre, organique) ; draw.io : quelques-unes | **Arbre** (organigramme), **couches** (logigramme, Sugiyama), **radiale** (carte mentale), **compacte** | Les trois dont les modèles ont besoin ; l'organique (forces) n'aide pas un schéma de bureau |
| Organigramme | Modèle spécial, assistant depuis Excel, photos | Lucidchart : import CSV ; draw.io : par une liste ou un CSV | **Cartes** (nom, fonction, photo), subordonné / collègue / assistant, **depuis une liste à retraits** et **depuis une plage de Sheet** | La suite a Sheet : coller une plage suffit |
| Couloirs | Diagramme de processus inter-fonctionnel | draw.io : « swimlane » | **Couloirs** et phases ; une forme glissée change d'acteur | Le processus « qui fait quoi » est courant dans une petite entreprise |
| Styles | Thèmes, variantes, styles rapides | draw.io : palette de styles ; Lucidchart : thèmes | **Six thèmes du document**, sept teintes × trois intensités ; pinceau | Un thème change tout le document d'un coup ; les couleurs ont un nom |
| Thème sombre | Page blanche | draw.io : thème sombre de l'interface, page sombre en option | **La page suit le bureau** (comme Folio) ; export et impression sur papier blanc | Une page blanche éblouit dans Onyx Noir |
| Calques | Calques (visible, verrouillé, imprimé) | draw.io : calques ; Lucidchart : calques | **Comme Visio** | Le cartouche verrouillé et les notes de travail non imprimées |
| Fichier | `.vsdx` (Office Open XML) | draw.io : XML `mxfile`, aussi dans un `.drawio.svg` ou un `.drawio.png` | **Un SVG qui garde le diagramme** (`.schema.svg`, §14.1) | Le fichier est sa propre image : Fichiers, Jet, Vector et Folio le montrent sans l'app |
| Échange | `.vsdx`, `.vsd`, SVG, PDF | draw.io lit `.vsdx`, Gliffy, Lucidchart | **Import de draw.io** (étape 4), **lecture de `.vsdx`** (étape 6) ; export PNG, SVG, PDF | draw.io est libre et répandu ; Visio vient ensuite si l'utilisateur a des fichiers à reprendre |
| Diagramme en texte | Non | draw.io et Lucidchart : Mermaid, PlantUML | **Plus tard** (piste) | Décision du 29/11 |
| Tactile | Médiocre | Excalidraw : bon ; draw.io : correct | **Mode poche** : un panneau à la fois, appui long pour relier (§7) | Le Pi |

**Ce qu'on refuse, et pourquoi.** La « ShapeSheet » de Visio (une feuille de formules par forme : puissant, mais
c'est un langage à soi, et personne ne s'en sert au bureau). Le trait « à main levée » d'Excalidraw (charmant, mais
le thème Crayon donne des contours sans couleur, nets). La collaboration en direct (un seul écrivain, comme Folio :
verrou et lecture seule). Les « graphiques de données » de Visio (des formes colorées selon une source de données) :
seul l'organigramme depuis une plage de Sheet est retenu. Des centaines de formes : on préfère soixante formes bien
dessinées, avec des points d'accroche justes.

**Vector et Schema.** Vector (`src/apps/vector`, `docs/UX-VECTOR.md`) est un éditeur de dessin à la Inkscape : des
chemins, des nœuds, des dégradés, des filtres, du SVG complet, rendu par Skia. Schema est un éditeur de **structure** :
des formes qui ont un sens, des liens qui suivent, une mise en page calculée, peu de styles. Ce n'est pas un doublon,
et les deux se parlent : un diagramme copié se colle dans Vector comme dessin modifiable (`image/svg+xml`, que Vector
lit déjà) ; un fichier `.schema.svg` s'ouvre dans Vector comme un SVG ordinaire (on y perd le diagramme : §14.1).
Ce qu'on peut partager est au §14.11.

## 3. La fenêtre

| Zone | 1920 × 1080 (ZBook) | 800 × 600 (Pi, mode poche) |
|---|---|---|
| Barre de menus d'Elegant | 30 px : Korin OS, **Schema**, Fichier, Édition, Affichage, Insertion, Format, Disposition, Page, Fenêtre, Aide | 36 px : ◆, Schema, Fichier, Édition, Insertion, Disposition, Aide ; compteur, Wi-Fi, heure |
| Ruban, rangée 1 | 40 px : bibliothèque (32), annuler, rétablir, **nom du document** (clic : renommer, emplacement, versions), **onglets** Accueil, Insertion, Création, Disposition, Affichage et l'onglet de contexte (Organigramme, Couloirs), champ « Forme, texte, commande (Ctrl+K) » de 320 px, « Enregistré » ; **112 px libres** | 44 px : ☰ (formes), annuler, nom, chercher, style (contrôles 36) ; 112 px libres |
| Ruban, rangée 2 | 44 px : les outils de l'onglet, contrôles de 32, glyphes 20 | 44 px : segmenté Accueil / Insertion / Disposition (300 px), puis 7 outils de 36 |
| Bibliothèque | 272 px, SUNKEN : recherche, catégories repliables (lignes de 30), tuiles de 58 × 50 ; pied de 48 px « Plus de bibliothèques… » | tiroir de 320 px (☰) : lignes de 36, mêmes tuiles au pas de 74 px |
| Planche | 1328 × 934 : règles de 22 px en millimètres, bureau (`x-desk`), page A4 paysage 1123 × 794 à 100 %, grille de 5 mm | 800 × 475, sans règles, page à 80 %, pastille « 80 % · Page 1/3 » |
| Propriétés | 320 px, FACE : Style / Texte / Disposition pour une forme ; Lien ; Page quand rien n'est choisi ; Calques à la demande | panneau de droite de 380 px (bouton de style), un seul à la fois |
| Barre des pages | 32 px : « + », onglets des pages, ce qui est choisi (taille, position en mm), zoom, ajuster, « Page 1/3 » | aucune (la pastille) |

Les 32 px du haut déplacent la fenêtre (glisser de 8 px) ; les onglets et le champ de recherche y sont, comme dans
Sheet et Folio : un clic simple arrive au widget.

## 4. Les écrans, un par un

### a. L'app au démarrage

À gauche (300 px, SUNKEN) : le nom de l'app, **Diagramme vierge** (bouton principal), Ouvrir… (Ctrl+O), les
emplacements (`HOME:/documents/schema`, `PUBLIC:/documents/schema`, une clé, un partage `/net`), et « Prendre en
main ». À droite : « Commencer un diagramme », huit catégories en pastilles, huit modèles (vierge, organigramme,
logigramme, processus en couloirs, schéma réseau, carte mentale, plan simple, UML simple) avec leur aperçu, puis les
**récents** (aperçu, nom, emplacement, date). L'aperçu d'un récent est le fichier lui-même (un SVG). *État 2* : une
catégorie choisie montre ses variantes (organigramme empilé, côte à côte, avec photos, depuis une liste, depuis des
données) ; un clic ouvre le panneau du modèle : grand aperçu, une phrase, thème du document, page, « Créer ».

### b. La fenêtre de travail

La page « Devis » du document *Procédures de l'atelier* : un logigramme de onze formes. *État 1* : une forme choisie,
huit poignées et la poignée de rotation ; le panneau **Style** : styles rapides (sept teintes du thème), intensité
(Clair, Plein, Contour), remplissage (couleur nommée, plein ou aucun, transparence, ombre), trait (couleur, épaisseur,
tirets, coins arrondis), puis Texte et Données repliés. La bulle d'une tuile donne le nom et l'usage de la forme.
*État 2* : la recherche « donn » trouve cinq formes dans trois bibliothèques ; on glisse « Base de données » : elle suit
le pointeur, alignée ; au-dessus d'un lien, le lien s'allume et la forme s'y **insère** au lâcher. Rien n'est choisi :
le panneau montre la **page** (taille, orientation, grille, aimantation, repères, points d'accroche, arrière-plan,
thème du document, liens par défaut). *État 3* : le menu d'un onglet de page (renommer, dupliquer, insérer,
arrière-plan, taille, déplacer, supprimer) ; le panneau **Disposition** d'une forme (X, Y, L, H en millimètres,
proportions, rotation, aligner, ordre, calque, verrouiller).

### c. Relier

*État 1* : le pointeur sur une forme montre ses quatre **points d'accroche** (cercles de 8 px) et quatre **flèches
d'ajout rapide**. Le survol d'une flèche dessine en fantôme la forme qui viendrait ; un clic l'ajoute, reliée,
alignée, du même genre, à 48 px. *État 2* : on tire un lien d'un point (ou avec l'outil Relier, L). La forme visée
prend un contour accent ; dans un rayon de 20 px, le point le plus proche grossit (12 px, halo) : c'est l'**accroche
magnétique**. Lâcher sur le point : attache fixe ; sur la forme : attache au plus court ; dans le vide : un bout libre
(creux), et la bibliothèque propose une forme à poser là. Alt tenu : pas d'accroche. *État 3* : un lien **coudé** qui
contourne la décision qu'il traverserait ; choisi, il montre son bout de début (carré), son bout de fin (rond plein :
attaché), une poignée au milieu de chaque segment intérieur. Glisser un segment le déplace, le lien reste coudé et
garde ce tracé jusqu'à « Redresser le tracé ». *État 4* : la galerie des **extrémités**, chacune dessinée avec son
usage (flèche pleine, ouverte, triangle vide, losange plein ou vide, rond, patte d'oie) ; l'**étiquette** se tape sur
le lien (double-clic ou F2), sur un fond de la couleur de la page.

### d. Organigramme

L'organigramme de l'Atelier Ferrand (onze personnes, une assistante). *État 1* : une carte choisie ; l'onglet de
contexte **Organigramme** (subordonné, collègue, assistant, disposition, changer de responsable, photo, champs
affichés, depuis une liste, depuis Sheet, exporter la liste) ; trois boutons « + » autour de la carte (dessous : un
subordonné, Entrée ; côtés : un collègue, Tab). Le panneau montre aussi les **données de la personne**. *État 2* :
Disposition › **côte à côte**, empilé, mixte, de gauche à droite ; l'espacement ; tout l'arbre ou la branche ; le
résultat est montré tout de suite, Ctrl+Z l'annule. *État 3* : la **fiche** d'une personne : photo facultative (un
cercle, rognée au centre), nom, fonction, service, téléphone, courriel, responsable ; ce que la carte montre. *État 4* :
**depuis une liste à retraits** : une ligne par personne, une tabulation par niveau, « Nom, fonction », « + » pour un
assistant ; l'aperçu suit la frappe ; la même liste peut donner une carte mentale ou un arbre.

### e. Logigramme

*État 1* : les formes du logigramme (début et fin, étape, décision, données, document, base de données, étape
prédéfinie, saisie manuelle) ; une décision choisie : **Tab** ajoute la sortie suivante, déjà étiquetée (« Oui »,
« Non », puis « Autre »). *État 2* : Disposition › Mise en page auto › **Couches** : niveaux dans le sens des liens,
croisements réduits, liens retracés ; direction de haut en bas ou de gauche à droite ; formes verrouillées gardées ;
une bulle dit le résultat (« 7 niveaux, 0 croisement »). *État 3* : les **couloirs** (Client, Bureau, Atelier) d'un
processus « du devis à la facture » ; une forme glissée du Bureau vers l'Atelier : le couloir visé se teinte, la forme
change d'acteur ; onglet de contexte **Couloirs** (couloir au-dessus, au-dessous, phase, tourner, renommer, couleur).

### f. Styles

*État 1* : onglet **Création**, la galerie des **thèmes du document** (Korin, Contraste, Crayon, Ardoise, Pastel,
Terre) ; le survol de « Contraste » montre le diagramme dans ce thème sans le changer ; un clic l'applique. *État 2* :
les **styles rapides** d'une forme : sept teintes × trois intensités, aperçu au survol ; « Revenir au style par
défaut », « Style des nouvelles formes ». *État 3* : **reproduire la mise en forme** (le pinceau) : la forme source en
pointillé, le pointeur pinceau ; un clic applique remplissage, trait et texte ; double-clic sur le pinceau : jusqu'à
Échap.

### g. Le texte

*État 1* : le texte d'une forme **édité sur place** (double-clic, F2, ou une lettre tapée) : cadre en pointillé,
retour à la ligne à la largeur de la forme, mot choisi sur un fond franc (`x-sel-strong`, visible sur le remplissage
clair), mini-barre au-dessus (gras, italique, souligné, couleur, alignement, puces, taille). Entrée : nouvelle ligne ;
Échap ou clic dehors : fini. Le panneau **Texte** : police, taille, couleur (automatique), position du texte en 3 × 3,
marges, retour à la ligne, « Agrandir la forme ». *État 2* : un **texte libre** (T, ou double-clic dans le vide), sans
contour, coupé à la largeur choisie ; une **bulle** dont la pointe désigne ce qu'elle commente.

### h. Choisir, aligner, disposer

*État 1* : quatre formes choisies (Maj+clic, ou un rectangle qui prend ce qu'il contient entièrement) : chacune un
contour accent, l'ensemble un cadre en pointillé. Disposition › Aligner : six alignements, deux répartitions, et la
référence (la sélection, la première forme choisie, la page). *État 2* : un glisser avec **repères d'alignement**
(magenta) : centrée sous une voisine, distance annoncée (« 47 mm »), l'ancienne place en pointillé, la position en
millimètres dans la barre des pages. *État 3* : le panneau **Calques** : visible, verrouillé, imprimé ; calque actif ;
« seulement le calque actif », « estomper les autres » ; le **cartouche** sur un calque verrouillé : un clic dessus ne
le prend pas, un cadenas et une bulle disent pourquoi.

### i. Exporter et imprimer

*État 1* : Fichier › Exporter (Ctrl+Maj+E) en **PDF** : cette page, toutes, une liste ; la feuille (comme la page, ou
ajustée à A4 ou A3) ; polices incluses et texte sélectionnable ; un signet par page ; « Garder le diagramme dans le
PDF » (en pièce jointe du PDF : il se rouvre modifiable). L'aperçu est **toujours sur papier blanc** : couleurs Givre
du document, comme l'export de Folio. *État 2* : **PNG** : 1 ×, 2 × (défaut), 3 ×, points par pouce ; fond
transparent (damier) ; seulement la sélection ; « Garder le diagramme dans le PNG » (comme `.drawio.png`) ; taille du
fichier annoncée. Le **SVG** a les mêmes choix (avec ou sans le diagramme). *État 3* : **Imprimer** (Ctrl+P) :
ajuster à la feuille, taille réelle sur plusieurs feuilles (marques de raccord), ou une échelle ; « Imprimer… » passe au
dialogue de PrinterKit, avec le même dessin que le PDF.

### j. Le Pi, mode poche

Barre de 36, fenêtre de 800 × 564, deux rangées de 44, contrôles de 36. *État 1* : une forme touchée : poignées de
14 px, une **barre d'actions** au-dessus (relier, texte, style, dupliquer, supprimer, …), un « + » de 36 px pour
l'étape suivante. *État 2* : le **tiroir des formes** (☰, 320 px) : toucher une tuile pose la forme au centre de la vue
et ferme le tiroir. *État 3* : le **panneau de style** (380 px, à droite). *État 4* : **relier au doigt** : appui long
sur une forme puis glisser ; la forme visée et son point s'allument ; une bulle l'explique la première fois.

### k. Dans Folio

La page « Organisation du chantier » de la section *Maison Lemaire* : l'équipe du chantier en diagramme. *État 1* :
l'objet **au repos** : étiquette « Diagramme · incorporé » (22 px, SUNKEN, comme le morceau de Sheet), cadre LINE,
couleurs du document (sombres en Onyx Noir, comme la page). *État 2* : **édité sur place** (double-clic) : cadre
accent, grille, l'onglet de contexte **Diagramme** dans le ruban de Folio (outils, cinq formes, « Formes… »,
remplissage, trait, extrémités, quatre styles rapides, disposer, aligner, « Ouvrir dans Schema », taille) et un
**petit panneau de formes** de 44 px à gauche de l'objet ; Échap rend la main à la page. *État 3* : Insertion ›
**Diagramme** : vierge, organigramme, logigramme, carte mentale, depuis une liste, depuis un fichier, coller le
diagramme copié ; l'objet choisi d'un clic a huit poignées, qui le mettent à l'échelle comme une image. *État 4* :
**ouvert dans Schema** : l'objet estompé, un bandeau ; chaque enregistrement de Schema met la page à jour ;
« Reprendre ici ». *État 5* : le **mode poche de Folio** : la page en colonne, l'objet à sa largeur ; un double-toucher
l'active, la deuxième rangée devient celle du diagramme (Terminé, outils de 36), poignées de 14 px.

### l. Copier, coller

*État 1* : une **liste à retraits** collée dans Schema devient un organigramme ; le bouton de collage (46 × 28, le même
que dans Folio) propose carte mentale, logigramme, une forme par ligne, texte seul (Ctrl+Maj+V). *État 2* : une
**copie de Schema collée dans Folio** : un objet Diagramme modifiable (le défaut), lié au fichier, une image, ou le
texte des formes. *État 3* : **Coller spécial** (Ctrl+Alt+V) dans Schema, avec une **plage de Sheet** (`x-sheet`) :
on dit quelle colonne donne le nom, la fonction, le responsable, la photo ; les quatre premières lignes et l'aperçu
suivent ; une personne sans responsable connu est mise à part, avec un repère.

Ce que reçoit chaque app (§14.8 pour les formats) :

| Copié dans | Collé dans Schema | Dans Folio | Dans Vector | Dans Paint | Dans Letters, Slides, Sheet |
|---|---|---|---|---|---|
| **Schema** | les formes, les liens, leurs styles (`x-schema`) | un objet Diagramme modifiable ; image ; texte | un dessin vectoriel modifiable (`image/svg+xml`) | une image (`image`, 2 ×) | le texte des formes, dans l'ordre de lecture (une image quand ils sauront la coller : §10) |
| Sheet (une plage) | un organigramme ou un tableau de formes (dialogue) | un morceau de Sheet (déjà fait) | — | — | — |
| Folio (un objet Diagramme) | les formes (`x-schema`) | l'objet | le dessin | l'image | le texte |
| Vector | une image vectorielle (forme image) | une image | — | une image | — |
| l'Éditeur, Letters (du texte) | une liste à retraits : organigramme, carte mentale… ; sinon une forme de texte | du texte | du texte | — | — |
| Fichiers | un `.schema.svg` : ses formes ; une image : une forme image | une pièce jointe (déjà fait) | — | — | — |

### m. Menus contextuels

*État 1* : **une forme** : couper, copier, coller, dupliquer ; modifier le texte, style rapide ›, reproduire la mise en
forme ; **ajouter une forme reliée ›** (à droite, dessous, à gauche, au-dessus : Ctrl+flèche), remplacer la forme ›
(texte, style et liens gardés) ; ordre ›, grouper (grisé, avec sa raison), verrouiller ; données de la forme…, lien
hypertexte… ; supprimer (rouge, à la fin). *État 2* : **un lien** : tracé (droit, coudé, courbe), extrémité de début ›,
de fin › (avec plus grande, plus petite), inverser le sens, ajouter une étiquette, redresser le tracé, détacher les
bouts, style du trait ›, supprimer. *État 3* : **la planche vide** : coller, coller ici, coller spécial, tout choisir,
ajouter une forme ici ›, du texte ici, mise en page auto ›, grille, repères, zoom ›, propriétés de la page.

### n. La barre de menus

Trois menus ouverts tour à tour. **Fichier** : nouveau, nouveau depuis un modèle, ouvrir, récents ›, enregistrer une
copie, renommer, montrer dans Fichiers, versions, **importer (draw.io, Visio)**, exporter, imprimer, propriétés,
fermer. **Édition** : annuler, rétablir, couper, copier, coller, sans mise en forme, spécial, dupliquer, supprimer,
tout choisir, choisir ›, chercher, remplacer, le pinceau. **Disposition** : mise en page auto ›, refaire la mise en
page, aligner ›, répartir ›, même taille ›, premier plan, arrière-plan, grouper, dissocier, rotation ›, retourner ›,
verrouiller, calques, magnétisme. Chaque menu tient sous 19 entrées.

## 5. Choisir et déplacer

* **Un clic** sur une forme la choisit ; sur un lien (à 6 px près), le lien ; dans le vide, rien. **Glisser dans le
  vide** : un rectangle, qui prend les formes entièrement dedans (Alt : celles qu'il touche). Maj+clic ajoute ou
  retire. Ctrl+A : tout ; Édition › Choisir : les formes du même genre, les liens, un calque.
* **Glisser une forme** : elle s'aimante à la grille de 5 mm et aux repères (bords, centres, écarts égaux des voisines)
  dans un rayon de 6 px ; Alt tenu : rien ; Maj : tout droit ; Ctrl : une copie. Ses liens se retracent pendant le
  glisser (§14.4). Lâchée sur un lien, elle s'y insère ; dans un conteneur ou un couloir, elle y entre.
* **Les flèches** : 1 px ; Maj : la grille. **Suppr** : la forme et ses liens ; un lien dont un seul bout part reste,
  avec un bout libre (creux, puis rouge s'il est choisi).
* **Une poignée** : la taille (Maj : proportions ; Alt : depuis le centre) ; la poignée ronde au-dessus : la rotation,
  par pas de 15° avec Maj.
* **Un lien** : ses bouts se reprennent (accroche magnétique) ; ses segments se glissent ; un double-clic sur le trait
  pose l'étiquette.
* **Zoom** : Ctrl+molette autour du pointeur, Ctrl+0 ajuster, Ctrl+1 100 % ; défilement : molette, Maj+molette de
  côté, Espace+glisser.
* **Le Pi** : toucher = clic ; appui long puis glisser = relier ; appui long lâché sans bouger = menu ; deux doigts =
  défiler.

## 6. Le stockage, en bref

Un diagramme est **un fichier `Nom.schema.svg`** (§14.1) : un SVG valide qui montre la première page, avec le
diagramme entier (toutes les pages, les formes, les liens, les styles, les données) dans ses métadonnées. Rangement par
défaut `HOME:/documents/schema`, `PUBLIC:/documents/schema` pour le dossier partagé. **Enregistrement automatique**
une seconde après le dernier changement et à la fermeture (question 3), par un fichier à côté puis `rename`. Un nouveau
diagramme s'appelle « Diagramme sans titre » jusqu'à ce qu'on le renomme (clic sur le nom). Un fichier verrou
(`.Nom.schema.svg.lock`) dit qu'une fenêtre écrit ; une seconde fenêtre l'ouvre en lecture seule, avec un bandeau. Les
**versions** (une par session de travail) vont dans `HOME:/.schema/versions/`. Le fichier est son propre aperçu
(Fichiers le montrera quand il saura dessiner un SVG, §10) ; un double-clic ouvre Schema (double extension, §10).

Dans Folio, l'objet Diagramme est le même fichier, rangé dans le carnet : `embed/<id>.schema.svg` (§14.9).

## 7. Le tactile et le Pi

Densité tactile de `uk_mt_tab` (36 / 36 / 36, texte 14). Barre de 36 ; ‒ du cadre ramène à l'accueil, × ferme. **Un
volet à la fois** : le tiroir des formes (☰) ou le panneau de style ; ils se ferment au toucher de la planche. Pas de
survol : les points d'accroche et l'ajout rapide paraissent au **toucher** d'une forme, avec une barre d'actions
au-dessus. **Relier** : appui long sur une forme puis glisser (gt911 change un doigt tenu en glisser) ; **menu** : appui
long lâché sans bouger (l'app doit savoir que l'appui vient du doigt : `UI_MOD_TOUCH`, §10) ; deux doigts : défiler ;
pas de pincement (zoom par la pastille ou Ctrl+molette au clavier). La page s'ouvre à 80 % (texte de 11 px). Le clavier
du PocketTerm garde les raccourcis qui ne demandent pas de touche absente (pas de crochets : §8).

## 8. Les raccourcis

Ceux de Visio et de draw.io là où ils ne gênent pas Korin (Super, Alt+Tab, F10, F11 restent au système). Une touche
seule n'agit que si aucun champ et aucun texte n'a le clavier.

| Touche | Action | Touche | Action |
|---|---|---|---|
| **V** | pointeur | **L** | relier (lien) |
| **T** | texte libre | **R**, **E**, **D** | rectangle, ellipse, décision |
| **Ctrl+→ ↓ ← ↑** | ajouter une forme reliée dans ce sens | **Entrée** (carte) | ajouter un subordonné |
| **Tab** (carte, décision) | un collègue ; la sortie suivante | **F2** | modifier le texte (forme ou lien) |
| **Échap** | finir le texte, quitter l'outil, vider le choix | **Suppr** | supprimer |
| **Ctrl+D** | dupliquer | **Ctrl+G / Ctrl+Maj+G** | grouper / dissocier |
| **Ctrl+Maj+F / Ctrl+Maj+B** | premier plan / arrière-plan | **Ctrl+L** | verrouiller, déverrouiller |
| **Ctrl+Maj+C** | reproduire la mise en forme | **Ctrl+Maj+R** | refaire la mise en page |
| **Flèches / Maj+flèches** | déplacer de 1 px / de la grille | glisser avec **Alt / Maj / Ctrl** | sans aimant / tout droit / copie |
| **Ctrl+X / C / V** | couper, copier, coller | **Ctrl+Maj+V / Ctrl+Alt+V** | coller sans mise en forme / spécial |
| **Ctrl+Z / Ctrl+Y** | annuler / rétablir | **Ctrl+A** | tout choisir |
| **Ctrl+F / Ctrl+H** | chercher / remplacer (textes et données) | **Ctrl+K** | chercher une forme ou une commande |
| **Ctrl+0 / Ctrl+1** | ajuster à la fenêtre / 100 % | **Ctrl+molette**, **Espace+glisser** | zoom / main |
| **Ctrl+Pg.préc / Pg.suiv** | page précédente / suivante | **Ctrl+Maj+Inser** | nouvelle page |
| **Ctrl+Maj+E** | exporter | **Ctrl+P** | imprimer |
| **Ctrl+N / Ctrl+O / Ctrl+W** | nouveau / ouvrir / fermer | **Ctrl+F1** | cacher les panneaux |

Écarts avec Visio : Ctrl+L verrouille (Visio : rotation), Ctrl+Maj+R refait la mise en page (Visio : Ctrl+Maj+L, que
Folio prend déjà pour « Sécuriser »). Le clavier du PocketTerm n'a ni crochets ni flèches (la croix les donne) :
aucune commande ne dépend des crochets. Les touches sont listées dans *Aide › Raccourcis*.

## 9. Les jetons et les couleurs du document

### 9.1 Jetons d'UIKit, tels quels

`uk_theme.c` (Givre / Onyx Noir) : FACE `F5F6F8` / `15171B`, SURFACE `FFFFFF` / `1B1E23`, SUNKEN `ECEEF2` /
`101216`, RAISED `FFFFFF` / `262A31`, LINE `E2E5EA` / `2A2E36`, LINE_STRONG `B8BFC9` / `525966`, TEXT1 `14171C` /
`ECEEF2`, TEXT2 `4C5563` / `B0B6C0`, TEXT3 `5F6877` / `8B929D`, ACCENT `2563D8` / `2F72DC`, ACCENT_LIGHT `E4ECFB` /
`1C2F4D`, ACCENT_VIVID `2563D8` / `7DB4F2`, DANGER `D93A3F`, MENU `FFFFFF` / `262A31`, BAR `F7F8FA` / `15171B`, HOVER
`E9ECF1` / `23272E` (`uk_jet_more`). Usage : bibliothèque et règles SUNKEN ; ruban, propriétés et barre des pages
FACE ; menus et mini-barres MENU ; choix ACCENT (contours, poignées, outil actif sur ACCENT_LIGHT) ; bulle TEXT1 sur
FACE. Les deux règles relevées pour Folio valent ici : en Noir, TEXT3 sur ACCENT_LIGHT passe sous 4,5 (le secondaire
d'une ligne choisie prend TEXT2) ; le texte dangereux prend `C0262D` / `F07174`.

### 9.2 Calculés dans l'app

| Couleur | Givre | Noir | Règle |
|---|---|---|---|
| bureau autour de la page (`x-desk`) | `D6DEE9` | `1A1E26` | comme Folio |
| grille de 5 mm (`x-grid`) | `E3E8EF` | `262B34` | `ui_mix(page, LINE_STRONG, …)` |
| traits des règles | `B8BFC9` | `525966` | LINE_STRONG ; chiffres TEXT3 sur SUNKEN (4,8 / 6,0) |
| repères d'alignement (`x-guide`) | `C42B7D` | `F07BBE` | magenta, ≥ 3:1 sur la page (5,3 / 6,6), jamais l'accent |
| texte choisi dans une forme (`x-sel-strong`) | `BFD3F7` | `2D4E80` | ACCENT_LIGHT se confond avec un remplissage bleu clair ; TEXT1 dessus 11,9 / 7,2 |
| en-tête de couloir (`x-lane-head`) | `EEF1F5` | `22262D` | TEXT1 dessus 15,9 / 13,1 |
| point d'accroche | SURFACE, bord ACCENT | idem ; visé : ACCENT plein, halo | |
| poignées | SURFACE, bord ACCENT ; 8 px, 14 px en tactile | idem | |
| fantôme d'ajout, couloir visé | ACCENT à 10 % | ACCENT_VIVID à 12 % | |

### 9.3 Couleurs du document

Ce sont des **données**. Une forme garde le **nom** de sa couleur dans le thème du document (« bleu, clair »), pas une
valeur : changer de thème change les formes. Le fichier garde aussi la valeur Givre (pour un autre logiciel) ; la
valeur Noir vient de la table du thème, comme `doc_color` de Folio (`src/apps/folio/page.h`). Toutes ont été vérifiées
dans les deux thèmes ; le tableau complet, avec les contrastes calculés, est l'écran **t** des maquettes.

* **Thème Korin** (le défaut) : sept teintes (bleu, vert, ambre, rouge, violet, sarcelle, gris), chacune un
  **remplissage clair** et un **trait franc**. Givre : remplissages pastel (`E4EEFC`…), texte automatique `14171C`
  dessus (14,9 à 16,0:1), traits ≥ 3,9:1 sur la page blanche. Noir : remplissages sombres teintés (`1D2F4A`…), texte
  `ECEEF2` dessus (11,6 à 12,9:1), traits clairs ≥ 5,9:1 sur la page sombre.
* **Intensités** d'une teinte : *clair* (ci-dessus), *plein* (le remplissage du thème Contraste, texte blanc : 5,3 à
  7,9:1 dans les deux thèmes), *contour* (remplissage de la page, trait de la teinte).
* **Thème Contraste** : tout en plein, texte blanc. **Crayon** : sans remplissage, traits et texte automatiques.
  **Ardoise**, **Pastel**, **Terre** : d'autres palettes, chacune avec ses deux valeurs.
* **Le texte automatique** (`k-ink`) est noir en Givre, presque blanc en Noir ; le texte secondaire (fonction d'une
  carte) `4C5563` / `B0B6C0` reste au-dessus de 6:1 sur les remplissages clairs. Le **trait automatique** des liens est
  TEXT2 (7,5 / 8,2 sur la page).
* **Une couleur libre** (sélecteur, collage, import draw.io) n'a pas de valeur Noir : l'app garde sa teinte et inverse
  sa clarté si un texte posé dessus passe sous 4,5:1, ou un trait sous 3:1 sur la page.
* **La page** suit le thème du bureau (comme Folio) ; « Arrière-plan » peut forcer le papier. L'**export, l'impression
  et le presse-papiers en image** prennent toujours les valeurs Givre : le papier est blanc.

## 10. Ce qui manque à UIKit (et autour)

Ce qui existe et servira : `ui_view` (la planche ; Folio la dessine déjà à la main), `ui_vp_line` / `ui_vp_poly` /
`ui_vp_disc` (formes anticrénelées en 1/16 px), `ui_toolbar` (`UTB_TOGGLE`, `UTB_SEP`), `ui_segmented`, `ui_dropdown`,
`ui_textbox`, `ui_checkbox`, `ui_radio`, `ui_list` + `ui_list_cell`, `ui_tree`, `ui_splitter`, `ui_scrollbar`,
`ui_tabstrip`, `ui_menu` (avec sous-menus) + `ui_menu_states`, `ui_popup_ex` / `ui_popup_local`, `ui_dialog_*`,
`ui_tip_at`, `ui_color_dialog`, `ui_colorpicker`, `ui_file_open` / `ui_file_save` / `ui_file_filter`, `ui_assoc_open` / `ui_open_with`,
`ui_clip_put` / `ui_clip_take` (plusieurs représentations par copie), `ui_clip_set_image` / `_get_image`, `ui_drag_start`,
`WEV_DROP`, `ui_image_*` (PNG, BMP), `ui_font_get`, `ui_text_width`, `ui_metric` (`UMT_TOUCH`), `ui_mix`, `ui_ink`,
l'annulation d'UIKit. Autour : `pdfwrite.h` de Letters, PrinterKit (`pdfprint.h`, chemins `print_path_*`),
`png_encode` et `jpeg.c` de Slides, `VPath` de `slides/render.h` (couverture à aire signée), DocumentKit (`dk_xml_*`,
couleurs), ArchiveKit (inflate, ZIP).

**Manques, du plus bloquant au plus petit** (nouvelles fonctions en fin de `uikit.abi`) :

1. **Une planche qui tient la cadence.** `ui_view` suffit pour dessiner, mais tout repeindre à chaque mouvement de
   souris ne tiendra pas sur le Pi avec deux cents formes (c'est le défaut connu de Vector : « déplacer un objet refait
   la scène à chaque image »). Proposé : une **couche gardée** par vue (`ui_view_layer` : une surface où l'app a dessiné
   le fond et les formes immobiles, recopiée telle quelle sous ce qui bouge) et le repeint d'un rectangle
   (`ui_view_dirty_rect`). Le reste (zoom, défilement, poignées, repères) reste dans le moteur.
2. **Une galerie en grille** : des tuiles dessinées par l'app, en sections repliables, avec recherche, survol et
   **glisser vers la planche** (bibliothèque de formes, modèles de l'accueil, styles rapides). Proposé : `UL_GRID` sur
   `ui_list` (tuiles de taille fixe, `ui_list_cell` pour le dessin) et une notification `UN_DRAG_OUT` quand une tuile
   quitte la liste en glissant, pour que la vue voisine (même fenêtre) prenne la suite.
3. **Le popover** (manque 4 de `DESIGN-CARNET.md`) : la mini-barre du texte, la galerie des styles rapides, celle des
   extrémités, le bouton de collage, la barre d'actions du Pi.
4. **Le ruban avec onglets de contexte** (manque 5 du carnet) : Organigramme, Couloirs ; dans Folio, Diagramme.
5. **Des menus plus riches** (manque 3 du carnet) : glyphe **et** raccourci, titres de section, ligne d'aide sous une
   entrée (raison d'un grisé), entrée dangereuse, et une **entrée dessinée** par l'app (la pointe d'un lien, une
   pastille de couleur) dans `ui_popup_ex`.
6. **Des panneaux ancrés repliables** : bibliothèque et propriétés, avec leur largeur retenue, repliés d'un clic ou par
   Ctrl+F1 ; sur le Pi, le **tiroir** (`UPN_DRAWER`, manque 13 du carnet).
7. **Le toucher** : `UI_MOD_TOUCH` dans `EV_MODS` (manque 8 du carnet), pour distinguer l'appui long lâché sans bouger
   (menu) de l'appui long suivi d'un glisser (relier).
8. **Le presse-papiers** : documenter `image/svg+xml` (déjà échangé par Vector) dans `KITS.md`, et `x-schema` ;
   apprendre à **Letters, Slides et Sheet** à coller une image (`ui_clip_get_image`), puis un SVG.
9. **Les fichiers** : une **double extension** dans l'association (`schema.svg` avant `svg` dans `ui_assoc_app` et
   `fileassoc.ini`), pour qu'un double-clic ouvre Schema et qu'un SVG ordinaire reste à Vector ; l'aperçu d'un SVG dans
   le dialogue d'ouverture et dans Fichiers.
10. **Les curseurs** : pinceau, croix de liaison, main (`UC_*` n'a pas le pinceau).
11. **Les touches** : `ui_menu_key` doit connaître Ctrl+flèches, Ctrl+Maj+lettre, F2, Suppr, Ctrl+F1, Ctrl+Maj+Inser
   (manque 9 du carnet).
12. **Le bandeau et la bulle de résultat** (`ui_notice`, manque 10 du carnet) : lecture seule, fichier modifié
   ailleurs, résultat d'une mise en page.

**Ce qui reste dans l'app ou dans le moteur** : le modèle, les formes et leurs points d'accroche, le routage, la mise
en page automatique, le dessin des formes et des liens, les poignées et les repères, l'édition du texte dans une forme
(une ligne coupée à la largeur : le moteur de Letters n'est pas nécessaire), le lecteur et l'écrivain du format,
l'import de draw.io et de Visio.

**Hors d'UIKit, mais demandé :**

* **Des chemins dans `pdfwrite.h`** : `path_move`, `path_line`, `path_curve`, `path_close`, `path_fill (couleur)`,
  `path_stroke (épaisseur, couleur)` dans le `Writer` (opérateurs PDF `m`, `l`, `c`, `h`, `f`, `S`), et leur relais
  dans le `PrintWriter` de PrinterKit vers `print_path_*`. Letters et Folio en profitent (filets, formes de Slides).
* **Un encodeur PNG partagé** : `png_encode` vit dans Slides ; le moteur et Folio en ont besoin (comme `jpeg.c`, sa place
  serait un kit d'images).
* **Folio** : garder un objet inconnu (écart ci-dessus), puis le genre `diagram` (§14.9).

## 11. Les risques

* **Le routage.** Un routage orthogonal qui évite les formes, sépare les segments parallèles et reste stable d'un
  glisser à l'autre est le cœur de l'app et sa partie la plus difficile. Mal fait, les liens sautent d'un côté à
  l'autre pendant qu'on déplace une forme. Il faut un banc d'essai sans écran (des diagrammes de référence, un score :
  longueur, coudes, croisements, chevauchements) dès l'étape 1.
* **La vitesse sur le Pi.** Retracer les liens d'une forme à chaque mouvement de souris, sur une page de deux cents
  formes : budget de 8 ms par image pour le routage, le reste pour le dessin. D'où le routage incrémental (§14.4) et la
  couche gardée (§10, manque 1). À mesurer sur le Pi à l'étape 2, pas après.
* **Le fichier modifié ailleurs.** Un `.schema.svg` ouvert et enregistré par Vector (ou un autre éditeur SVG) a un
  dessin qui ne correspond plus aux données. L'app le voit (empreinte du dessin) et le dit ; elle ne mélange jamais les
  deux en silence (§14.1).
* **Le texte qui ne tient pas.** Le texte d'une forme se coupe à sa largeur ; une autre police (Inter, ou la police
  d'un autre système qui ouvre le SVG) le couperait ailleurs. Le document garde sa police (DejaVu Sans) ; le SVG
  exporté peut changer le texte en chemins (option) pour un autre ordinateur.
* **Les imports.** Un fichier draw.io peut utiliser des centaines de formes et de réglages ; un `.vsdx` encore plus.
  Mal fait, un import perd des choses en silence. Règle : une forme inconnue devient un rectangle qui garde son nom et
  son style d'origine, et l'import dit ce qu'il n'a pas su lire (« 3 formes inconnues, 1 image externe »).
* **Folio 1.0 et l'objet inconnu** : écart ci-dessus. À corriger et publier **avant** que des carnets contiennent des
  diagrammes.
* **L'ampleur.** Visio a trente ans de fonctions. Le risque est d'en ouvrir trop à la fois ; les étapes (§13)
  livrent une app utile dès l'étape 2, et les bibliothèques par paquets ensuite.
* **L'écriture sur la carte du Pi** (lente) : un fichier par diagramme, écrit une seconde après le dernier changement,
  en tâche de fond ; les images collées sont gardées une fois (par empreinte) dans le fichier.

## 12. Questions à l'utilisateur

1. **Le nom de l'app.** Un mot anglais ou neutre, court, comme `letters`, `sheet`, `slides`, `folio`. Propositions :
   **Schema** (`schema.app`, fichiers `.schema.svg`, presse-papiers `x-schema` : le mot de tous les jours, « un
   schéma », qui couvre organigramme, logigramme et schéma réseau ; seul défaut, « schéma » est aussi un mot de base de
   données, et l'app Base de données viendra), **Diagram** (le plus clair, plus long), **Flow** (court, mais fait penser
   au seul logigramme), **Plan** (le même mot en français et en anglais, mais trop général, et c'est déjà un modèle),
   **Atlas** (évocateur, peu parlant). *Recommandation : **Schema**.* Le nom affiché pourrait prendre l'accent
   (« Schéma ») si l'utilisateur le préfère ; l'exécutable reste `schema`.
2. **Le format de fichier** (§14.1) : (a) un XML à soi ; (b) le format de draw.io ; (c) **un SVG qui garde le
   diagramme**. *Recommandation : (c)*, avec notre vocabulaire dedans, et draw.io en import (étape 4) puis en export.
3. **L'enregistrement** : automatique, comme Folio (« Enregistré », versions, renommer par le nom du document), ou un
   bouton Enregistrer, comme Letters et Sheet ? *Recommandation : automatique*, avec « Enregistrer une copie… » et les
   versions.
4. **L'emplacement par défaut** : `HOME:/documents/schema` (et `PUBLIC:/documents/schema` pour le dossier partagé),
   comme `HOME:/documents/folio` ? *Recommandation : oui.*
5. **La page en Onyx Noir** : sombre (elle suit le bureau, comme Folio) ou blanche comme du papier ?
   *Recommandation : sombre*, avec « Arrière-plan » pour forcer le papier ; l'export reste sur papier blanc.
6. **Les liens par défaut** : coudés (Visio, draw.io) ou droits ? *Recommandation : coudés*, avec évitement des formes ;
   le réglage est par document (panneau Page).
7. **Les imports** : draw.io (`.drawio`, `.drawio.svg`, `.drawio.png`) et Visio (`.vsdx`, lecture). *Recommandation :
   draw.io à l'étape 4, puis l'export vers draw.io ; `.vsdx` en lecture à l'étape 6, seulement si l'utilisateur a des
   fichiers Visio à reprendre ; pas d'écriture de `.vsdx` ni de lecture de l'ancien `.vsd`.*
8. **Le moteur commun** : une **bibliothèque C++** dans `src/lib/diagram`, compilée dans l'app et dans Folio, ou tout
   de suite un **kit** (`.so`, table `.abi`, en C) ? *Recommandation : la bibliothèque C++ d'abord* ; un kit
   `diagramkit` (une petite ABI : ouvrir, dessiner, enregistrer) quand une troisième app en aura besoin (§14.2).
9. **L'objet dans Folio** : incorporé par défaut, lié sur demande, comme le morceau de Sheet ? Édition sur place réduite
   et « Ouvrir dans Schema » pour le reste ? *Recommandation : oui aux deux.*
10. **Vector** : « Ouvrir avec Vector » sur un diagramme, en sachant que ses changements ne reviennent pas dans le
    diagramme ? *Recommandation : oui, avec un avertissement à l'ouverture* ; et à terme, le routeur de Schema dans
    l'outil Connecteur de Vector (§14.11).
11. **Les bibliothèques de la première version** : De base, Logigramme, Organigramme, Flèches, Réseau, UML simple, Plan
    simple. Ensuite : BPMN, électricité, baie réseau, entité-relation complète ? *Recommandation : les sept d'abord,
    BPMN et entité-relation ensuite, à la demande.*
12. **Le diagramme écrit en texte** (Mermaid) et l'**insertion d'un SVG quelconque** : décidés « plus tard » le 29/11.
    *Recommandation : les garder en pistes (étape 6)* ; le collage d'une liste à retraits couvre déjà le cas le plus
    courant.

## 12 bis. Réponses de l'utilisateur (30/11)

**Maquettes validées le 30/11** (« elles me conviennent »).

1. **Nom : Diagram** (pas Schema, la recommandation) : `diagram.app`, fichiers **`.diagram.svg`**, presse-papiers
   **`x-diagram`**, dossier `HOME:/documents/diagram`. Les maquettes disent encore « Schema » : lire « Diagram »
   partout (« Ouvrir dans Diagram »).
2. **Format : le SVG qui garde le diagramme** (recommandation), draw.io en import puis en export.
3. **Enregistrement automatique** (recommandation), avec « Enregistrer une copie… » et les versions.
7. **Visio plus tard, si besoin** (recommandation) : `.vsdx` en lecture à l'étape 6 seulement.

Les autres questions suivent la recommandation : `HOME:/documents/diagram`, planche sombre en Onyx Noir et export sur
papier blanc, liens coudés avec évitement, bibliothèque C++ commune dans `src/lib/diagram`, objet incorporé dans Folio
(lié sur demande), « Ouvrir avec Vector » avec un avertissement, sept bibliothèques de formes, Mermaid et SVG quelconque
en pistes.

**Étape 0 commencée le 30/11** : Folio garde tout objet qu'il ne connaît pas (`<Embedded>` d'un autre genre, tout autre
élément de la page), tel qu'il a été écrit (`BK_OTHER`, `Box::raw`), montré comme « objet d'une version plus
récente » ; publié dans folio 1.0.2.

## 13. Étapes proposées

| Étape | Contenu | Effort |
|---|---|---|
| 0 | Préalables : Folio garde un objet inconnu (publié avant tout) ; chemins dans `pdfwrite.h` et relais dans `pdfprint.h` ; `png_encode` partagé ; UIKit : popover, ruban à onglets de contexte, menus riches, `UL_GRID` et `UN_DRAG_OUT`, couche gardée de `ui_view`, double extension dans l'association, `UI_MOD_TOUCH`, touches | M |
| 1 | **Le moteur** (`src/lib/diagram`) : modèle, formes De base et Logigramme avec leurs points d'accroche, liens droits et coudés, **routage orthogonal avec évitement**, dessin (planche, PNG, PDF, SVG), lecture et écriture du format, annulation ; banc d'essai sans écran (diagrammes de référence, score du routage, temps sur le Pi) | L |
| 2 | **L'app, première version utile** : accueil, fenêtre, bibliothèque, planche (règles, grille, zoom), propriétés, relier (accroche magnétique, ajout rapide), texte sur place, styles rapides du thème Korin, aligner, répartir, grouper, ordre, pages, export PNG, SVG, PDF, impression, presse-papiers (`x-schema`, `image/svg+xml`, `image`, `text`), enregistrement automatique | L |
| 3 | **Organigramme** (cartes, données, mise en page en arbre, depuis une liste, depuis Sheet), **logigramme** (sorties, couches de Sugiyama), **couloirs**, **carte mentale** (radiale) | L |
| 3 bis | **L'objet Diagramme dans Folio** : `embed/<id>.schema.svg`, dessin aux couleurs du document, édition sur place, insertion, collage, « Ouvrir dans Schema », export PDF de Folio, texte dans l'index de recherche | M |
| 4 | Calques, verrouiller, six thèmes du document, liens courbes, sauts aux croisements, segments déplacés à la main, **mode poche** (Pi), **import de draw.io** puis export | L |
| 5 | Bibliothèques Réseau, UML simple, Plan simple ; versions ; chercher et remplacer ; données des formes ; conteneurs | M |
| 6 | Lecture de `.vsdx` (si l'utilisateur a des fichiers), BPMN, entité-relation ; pistes : diagramme écrit en texte (Mermaid), insertion d'un SVG ; un kit `diagramkit` si une troisième app le demande | L |

S : moins d'un jour, M : quelques jours, L : une à deux semaines.

## 14. Partie technique : format, moteur, routage, mise en page, échanges, objet dans Folio

### 14.1 Le format de fichier

| | (a) Un XML à soi (`.schema`) | (b) Le format de draw.io (`.drawio`) | (c) **Un SVG qui garde le diagramme** (`.schema.svg`) |
|---|---|---|---|
| Lisible sans l'app | non (un XML à lire) | par draw.io seulement | **oui** : Jet, Vector, Folio, tout navigateur montrent le dessin (Fichiers aussi, quand il saura en faire l'aperçu) |
| Échange | aucun | avec draw.io (libre, très répandu) | avec tout ce qui lit du SVG ; draw.io par import et export |
| Ce qu'on maîtrise | tout | rien : le sens d'un fichier `mxfile` est défini par le code JavaScript de draw.io (des centaines de clés de style, des formes par nom) | tout : le vocabulaire est le nôtre, le SVG n'est qu'une image |
| Coût | le plus petit | gros : il faut suivre draw.io, et un fichier qu'on écrit sans tout comprendre abîme les fichiers de l'utilisateur | le XML à soi, plus l'écrivain SVG (qui sert de toute façon à l'export) |
| Risque | aucun | des pertes silencieuses à chaque aller-retour | un dessin modifié ailleurs qui ne correspond plus aux données (détecté, dit) |

**Recommandation : (c).** C'est ce que fait draw.io lui-même avec ses `.drawio.svg`, et ce que l'utilisateur a demandé
pour Folio (« enregistré en SVG dans le carnet », §12 bis du carnet). Le fichier est un SVG 1.1 valide :

```xml
<?xml version="1.0" encoding="UTF-8"?>
<svg xmlns="http://www.w3.org/2000/svg" xmlns:sc="urn:korin:schema:1"
     width="297mm" height="210mm" viewBox="0 0 1123 794">
  <metadata>
    <sc:diagram version="1" theme="korin" links="orthogonal" font="DejaVu Sans" drawing="sha1:5d41402a…">
      <sc:page id="p1" name="Devis" w="1123" h="794" grid="18.9">
        <sc:layer id="l1" name="Formes"/>
        <sc:layer id="l2" name="Cartouche" locked="1"/>
        <sc:shape id="s6" type="flow.process" layer="l1" x="200" y="336" w="200" h="56"
                  fill="blue.light" line="blue" givre="#E4EEFC #2F6FD0">
          <sc:text>Visite sur place</sc:text>
          <sc:data key="acteur">Bureau</sc:data>
        </sc:shape>
        <sc:link id="k5" from="s3" from-port="s" to="s6" to-port="n" route="orthogonal" end="arrow">
          <sc:label at="0.5">Oui</sc:label>
          <sc:fixed segment="2" y="318"/>
        </sc:link>
      </sc:page>
      <sc:page id="p2" name="Facturation" …/>
      <sc:image id="i1" sha1="…" type="image/png">…base64…</sc:image>
    </sc:diagram>
  </metadata>
  <g id="p1" font-family="DejaVu Sans, sans-serif"> … le dessin de la page 1 : chemins, textes … </g>
</svg>
```

* **Le dessin** (`<g>`) montre la **première page**, aux couleurs **Givre** du document (le papier). Les autres pages
  ne sont que dans les données ; Jet, Vector et Fichiers voient la page 1, comme pour un `.drawio.svg`. Les textes
  restent des `<text>` (cherchables, lisibles par un lecteur d'écran) ; les images sont incluses une fois (`data:`).
* **Les données** (`<sc:diagram>`, dans `<metadata>`, que tout lecteur SVG ignore) sont la vérité. Le vocabulaire suit
  les idées de draw.io (formes et liens, conteneurs par parent, points de passage, étiquettes) pour que l'import et
  l'export soient une traduction de noms, comme Folio suit celui de OneNote.
* **L'empreinte** `drawing` est celle du dessin écrit par l'app. À l'ouverture, si le dessin ne correspond plus (un
  autre éditeur l'a changé), l'app le dit : « Ce fichier a été modifié par un autre logiciel. Garder le diagramme (les
  changements faits ailleurs sont perdus) ou garder le dessin (il devient une image dans un diagramme neuf) ? ».
* Les identifiants des formes et des liens sont stables : ils servent aux attaches, au presse-papiers, à l'objet de
  Folio et à un futur outil de comparaison.
* Lu et écrit par DocumentKit (`dk_xml_*`, échappement, couleurs) ; écriture dans un fichier à côté, puis `rename`.
* Le PNG exporté peut garder les mêmes données dans un bloc `iTXt` (« Garder le diagramme dans le PNG »), et le PDF en
  pièce jointe : ils se rouvrent alors modifiables.

### 14.2 Où vit le moteur commun

| | Un kit (`src/kits/diagramkit`, C, table `.abi`) | **Des sources C++ partagées** (`src/lib/diagram`) |
|---|---|---|
| Mémoire | une copie pour tout le système | une copie par app (environ 200 Ko × 2 ; à mesurer) |
| ABI | figée : on ajoute à la fin, on ne retire rien ; une ABI en C sur des structures C++ en mouvement | aucune : les deux apps se construisent ensemble (`tools/office/build.sh`), une casse se voit tout de suite |
| Langage | C (ou C++ derrière une façade C) | C++ comme toute la suite (Letters, Sheet, Slides, Folio) |
| Clients | toute app, même en C#, en BASIC, en assembleur | les apps C++ de la suite |
| Précédent | — | Folio prend le moteur de Letters (`../letters`) et celui de Sheet (`../sheet`) ; `BUREAUTIQUE.md` : « pas de `dk_doc` ni de `dk_book` : les moteurs de documents restent dans les apps… une ABI les gèlerait » |

**Recommandation : des sources C++ partagées, dans `src/lib/diagram`** (espace de noms `dg`), et **pas** dans le
dossier d'une app : c'est la leçon du couplage entre Folio et Letters (un changement de Letters peut casser Folio ; ici,
le moteur n'appartient à aucune des deux). Les fichiers :

```
src/lib/diagram/model.h      document, pages, calques, formes, liens, styles nommés, annulation
src/lib/diagram/shapes.h     les genres de forme : contour, points d'accroche, zone du texte (un tableau par bibliothèque)
src/lib/diagram/route.h      routage droit, coudé (graphe de visibilité, A*, séparation), courbe ; sauts
src/lib/diagram/layout.h     arbre, couches (Sugiyama), radiale, compacte
src/lib/diagram/canvas.h     l'interface de dessin et ses réalisations : vue UIKit, PNG, PDF, impression, SVG
src/lib/diagram/editor.h     la souris et le clavier sur une zone : choix, poignées, repères, relier, texte sur place
src/lib/diagram/svgio.h      lecture et écriture du format (§14.1)
src/lib/diagram/drawio.h     import et export de draw.io (étape 4) ; vsdx.h plus tard
```

`editor.h` est ce qui permet l'édition sur place dans Folio : l'app et Folio lui donnent un rectangle, la souris, les
touches, et reçoivent ce qu'il faut redessiner. **Un kit plus tard** : quand une troisième app voudra des diagrammes
(Slides pour un organigramme sur une diapositive, Letters pour une figure, PocketQI qui dessine un schéma, une app en
C#), on exposera une petite ABI en C sur des poignées opaques (`dg_open`, `dg_load`, `dg_save`, `dg_render` vers des
pixels, `dg_to_svg`, `dg_hit`), pas le modèle entier.

### 14.3 Le dessin

Le moteur dessine par une interface (`Canvas`) : remplir un chemin, tracer un chemin (épaisseur, tirets, bouts,
jointures), poser un texte (une ligne déjà coupée), poser une image. Les tirets, les bouts et les jointures sont
**changés en polygones par le moteur** : chaque réalisation n'a qu'à remplir des polygones, ce que savent tous les
destinataires, y compris PrinterKit.

| Réalisation | Comment |
|---|---|
| La planche | dans les pixels de la `ui_view`, par le rastériseur à couverture de `VPath` (`slides/render.h`, 1/16 px), sorti dans le moteur ; le texte par UIKit (`ui_text`, police du document) |
| PNG | le même rastériseur dans un tampon, `png_encode` |
| PDF | `pdfw::Writer` avec les chemins ajoutés (§10) ; le texte en glyphes avec les polices DejaVu incluses, comme l'export de Folio (`export.h` : `ex_ttf`) |
| Impression | le `PrintWriter` de PrinterKit (même dessin que le PDF), chemins relayés vers `print_path_*` |
| SVG | un écrivain de texte : `<path>`, `<text>`, `<image>` |

**La vitesse.** Pendant un glisser, la couche gardée (§10, manque 1) contient tout ce qui ne bouge pas ; on ne
redessine que la forme tirée, ses liens et les repères. Les contours des formes et les tracés des liens sont gardés
entre deux images, refaits seulement quand la forme ou le zoom changent.

### 14.4 Le routage des liens

* **Les points d'accroche** : quatre par forme (milieux des côtés), plus ceux de son genre (les coins d'un losange, le
  bas d'une carte). Une attache **sur la forme** choisit à chaque tracé le côté qui donne le chemin le plus court et
  le moins coudé ; une attache **sur un point** le garde.
* **Coudé (le défaut)** : d'après Wybrow, Marriott et Stuckey, *Orthogonal Connector Routing* (Graph Drawing 2009),
  réécrit pour Korin. (1) Les formes, agrandies de 12 px, sont des obstacles ; (2) un **graphe de visibilité
  orthogonale** est fait des lignes qui partent de leurs bords et des points d'accroche ; (3) un **A*** y cherche le
  chemin de coût le plus bas : longueur + 50 par coude (+ une pénalité par croisement d'un autre lien) ; (4) une
  passe de **séparation** écarte les segments parallèles qui se chevauchent (6 px) et centre les segments dans leur
  couloir libre. libavoid (Adaptagrams) fait cela, mais sous LGPL et en C++ lourd : un routeur à nous (environ 1 500
  lignes) reste à la taille du besoin.
* **Incrémental** : pendant un glisser, seuls les liens des formes déplacées sont retracés, avec une recherche bornée et
  sans la séparation ; tout est refait au lâcher. Budget : 8 ms par image sur le Pi, à mesurer à l'étape 1 sur le banc
  d'essai.
* **Segments déplacés à la main** : gardés comme contraintes (« le segment 2 est à y = 318 ») ; le routeur les respecte
  tant qu'ils restent possibles, sinon il les oublie et le dit. « Redresser le tracé » les efface.
* **Droit** : de point à point ; une attache sur la forme vise le centre de l'autre bout, et le bout est l'intersection
  avec le contour. **Courbe** : une Bézier cubique dont les tangentes sont perpendiculaires aux côtés ; par des points
  de passage, une courbe de Catmull-Rom.
* **Sauts aux croisements** (option) : un petit arc sur le lien le plus récent. **Étiquettes** : sur le plus long
  segment, ou à la place glissée (gardée en fraction de la longueur).

### 14.5 La mise en page automatique

* **Arbre** (organigramme) : Reingold-Tilford, en temps linéaire (Walker, amélioré par Buchheim, Jünger et Leipert).
  Variantes : côte à côte, empilé (les feuilles en colonne sous leur responsable, décalées), mixte (le dernier niveau
  empilé), de gauche à droite. Les assistants sont posés à côté du tronc, au-dessus des subordonnés.
* **Couches** (logigramme, Sugiyama) : retournement des liens qui font une boucle (parcours en profondeur ; la flèche
  garde son sens à l'écran), niveaux (le plus long chemin, puis le simplexe réseau pour serrer), points fictifs pour
  les liens longs, réduction des croisements (barycentres, 4 à 8 passes), coordonnées (Brandes-Köpf), puis routage
  coudé. Avec des **couloirs** : une forme reste dans son couloir (contrainte sur une coordonnée).
* **Radiale** (carte mentale) : un arbre à deux côtés équilibrés autour du centre, liens courbes.
* **Compacte** : rapproche les formes sans changer leur ordre ni créer de chevauchement.
* Les formes verrouillées ne bougent pas. Une mise en page est **une seule action** pour l'annulation. Pas
  d'animation (Givre calme : aucun fondu) : le résultat paraît d'un coup. Budget : 200 formes en moins de 100 ms sur le
  Pi (à mesurer).

### 14.6 L'export

* **PNG** : 1 ×, 2 ×, 3 ×, ou des points par pouce ; fond transparent ; la page, toutes (un fichier par page :
  `Nom-1.png`, `Nom-2.png`), ou la sélection ; le diagramme gardé dans un bloc `iTXt` sur demande.
* **SVG** : le dessin seul (un SVG propre, pour le web), ou avec les données (modifiable) ; une page par fichier ;
  option « texte en chemins » pour un ordinateur sans DejaVu.
* **PDF** : vectoriel, texte sélectionnable, polices incluses (sous-ensembles, comme Letters), un signet par page, une
  page PDF par page du diagramme ; feuille comme la page ou ajustée (A4, A3) ; le diagramme en pièce jointe sur
  demande.
* **Impression** : PrinterKit, même dessin ; ajuster, taille réelle sur plusieurs feuilles avec marques de raccord, ou
  une échelle.
* Toujours en couleurs Givre ; les calques non imprimables, la grille et les repères ne sortent pas.

### 14.7 L'import

* **draw.io** (étape 4, M) : `.drawio` et `.xml` (`<mxfile>`), `.drawio.svg` (attribut `content`), `.drawio.png`
  (bloc `zTXt`/`tEXt` « mxfile »). Un `<diagram>` compressé est en base64, puis deflate brut, puis encodé pour URL :
  ArchiveKit sait l'inflate. Les `mxCell` (`vertex`, `edge`, `parent`), leur `mxGeometry` et leurs points ; le style
  (`shape=`, `rounded`, `fillColor`, `strokeColor`, `fontColor`, `dashed`, `edgeStyle=orthogonalEdgeStyle`,
  `endArrow`, `swimlane`, `container`) traduit vers nos genres et nos couleurs ; les étiquettes HTML ramenées au texte
  (gras, italique, retours). Une forme inconnue devient un rectangle qui garde son style d'origine, pour l'export vers
  draw.io. **Réaliste.** L'export vers draw.io suit (S à M), puisque le vocabulaire est voisin.
* **Visio `.vsdx`** (étape 6, L) : un paquet Office Open XML (ArchiveKit, DocumentKit). Les pages (`visio/pages/
  pageN.xml`), les formes et leurs cellules (`PinX`, `PinY`, `Width`, `Height`, en pouces), les maîtres
  (`masters/`), le texte, les liaisons (`<Connects>` : `FromSheet`, `ToSheet`), les couleurs du thème. Chaque cellule
  garde sa **valeur calculée** (`V=`) à côté de sa formule : on lit les valeurs sans écrire d'évaluateur de
  ShapeSheet. Les sections de géométrie des maîtres donnent les contours. **Réaliste pour les logigrammes et les
  organigrammes simples**, avec des pertes (formes « intelligentes » de Visio, graphiques de données, calques
  complexes) : l'import les dit. **Pas d'écriture de `.vsdx`** (les maîtres et les thèmes à produire sont un gros
  travail pour peu de gain : PDF et SVG suffisent pour donner un schéma), **pas de `.vsd`** (binaire, ancien).
* Pistes : `.graphml` de yEd ; Mermaid (décision du 29/11 : plus tard).

### 14.8 Le presse-papiers

`clipd` garde plusieurs représentations par copie (`ui_clip_put` / `ui_clip_take`). Ce que l'app y met et y prend :

| Copié depuis | Formats mis dans la copie | Collé dans Schema |
|---|---|---|
| **Schema** | `x-schema` (le fragment XML : formes, liens, styles, images), `image/svg+xml` (le dessin, pour Vector et Jet), `image` (pixels à 2 ×, couleurs Givre, pour Paint, Folio et les autres), `text` (les textes des formes dans l'ordre de lecture ; un organigramme en liste à retraits) | à l'identique, décalé de 10 px s'il recouvre l'original |
| Folio (objet Diagramme) | les mêmes, plus `x-folio` | les formes |
| Sheet | `x-sheet` (un `.xlsx` de la plage, déjà fait pour Folio), `text` | le dialogue « Coller spécial » : organigramme ou tableau de formes |
| Vector | `image/svg+xml` | une forme image vectorielle |
| Fichiers | `files` | un `.schema.svg` : ses formes ; une image : une forme image ; un `.drawio` : importé |
| Paint, captures | `image` | une forme image |
| Jet | `url`, `text` | un texte avec lien |
| l'Éditeur, Letters, Folio (texte) | `text` (`rtf`) | une liste à retraits : le bouton de collage (organigramme, carte mentale, logigramme, une forme par ligne) ; sinon une forme de texte |

Ordre de préférence au collage : `x-schema`, `x-sheet`, `image/svg+xml`, `files`, `image`, `url`, `text`. Ctrl+Maj+V
ne prend que `text`. **Dans Folio**, `x-schema` prend place juste après `x-folio` et avant `x-sheet` dans l'ordre de
`paste` (`src/apps/folio/main.cpp`) : il donne un objet Diagramme. Letters, Slides et Sheet recevront `image` quand ils
sauront coller une image (§10, manque 8) ; d'ici là, le texte.

### 14.9 L'objet Diagramme dans Folio

Comme le morceau de Sheet (`src/apps/folio/sheetobj.h`), étape 3 bis :

* **Stockage** : le diagramme est un fichier entier du format de l'app, rangé dans le carnet :
  `embed/<id>.schema.svg`. La page le cite :
  `<Embedded kind="diagram" id="d7" x="86" y="220" w="696" h="316" scale="1" src="embed/d7.schema.svg" name="Équipe"/>`.
  Lié (sur demande) : en plus `link="HOME:/documents/schema/Organigramme 2027.schema.svg"`, la date et l'empreinte du
  fichier ; à l'ouverture de la page, un fichier changé donne le bandeau « Mettre à jour / Garder » du carnet (§4 q).
* **Dans Folio** : un genre de boîte `BK_DIAGRAM` à côté de `BK_SHEET` (`store.h`), avec les mêmes crochets que le
  morceau de Sheet (`g_sheetLayout`, `g_sheetDraw`, `g_sheetMouse`, `g_sheetKey`, `g_sheetMenu` dans `page.h`) : une
  `diagobj.h` les remplit avec le moteur. La taille de l'objet est celle du diagramme × l'échelle ; les poignées de
  l'objet choisi changent l'échelle, comme pour une image.
* **Le dessin** : le moteur dessine dans la `ui_view` de la page, au décalage de l'objet ; en Onyx Noir, il prend les
  valeurs Noir de sa table (le même principe que `doc_color`). L'aperçu SVG du fichier ne sert que si le moteur ne
  peut pas lire les données (un fichier abîmé) : on montre alors l'image, avec l'étiquette « lecture seule ».
* **Sur place** : un double-clic donne le clavier et la souris à `dg::Editor`, borné au cadre de l'objet ; l'onglet de
  contexte **Diagramme** du ruban de Folio et le petit panneau de formes appellent le moteur. Glisser une forme hors du
  cadre agrandit l'objet. Échap rend la main ; l'annulation de Folio reçoit une seule action par modification.
* **« Ouvrir dans Schema »** : `schema --embed <chemin>` (l'option que le carnet propose déjà pour Sheet et Slides),
  qui n'enregistre que dans ce fichier ; Folio surveille sa date et son empreinte et relit l'objet à chaque
  enregistrement.
* **Export PDF de Folio** (`export.h`) : un `ex_diagram` à côté d'`ex_sheet`, qui donne le `Writer` au moteur par
  l'interface `Canvas` (§14.3), à l'échelle `e.k`, en couleurs Givre ; le texte reste du texte. Coupé entre deux
  feuilles A4 seulement s'il est plus haut qu'une feuille, comme une image.
* **Recherche** : les textes et les données des formes vont dans l'index du carnet. **Copier** l'objet : `x-schema`,
  `image/svg+xml`, `image`, `text`. Le ramasse-miettes de Folio garde `embed/` comme il garde `media/`.
* **Compatibilité** : Folio doit d'abord garder un `<Embedded>` inconnu tel quel (étape 0) ; la version de paquet de
  Folio et celle du format de page augmentent ensemble.

### 14.10 Construire

`src/apps/schema/` (nom selon la question 1), en C++ comme le reste de la suite, ajouté à la liste de
`tools/office/build.sh` ; `src/lib/diagram` compilé dans l'app et dans Folio. Manifeste : `opens = schema.svg drawio
vsdx` (avec la double extension de §10), catégorie Bureautique. Paquet dans `tools/pkg/versions.ini` ; Folio augmente
sa version quand l'objet arrive. `docs/BUREAUTIQUE.md` gagne une ligne.

### 14.11 Ce que Vector et Schema peuvent partager

* **Le presse-papiers** : `image/svg+xml` dans les deux sens, dès l'étape 2.
* **Les calculs de chemins** : aplatir une Bézier, décaler un trait, tester un point sur un chemin (`vector/geom`). Le
  moteur ne prend pas Skia (la suite bureautique n'en dépend pas, et le Pi n'a pas à le charger pour un organigramme) :
  on partagera du code de géométrie, pas le rendu.
* **Le routeur** : l'outil Connecteur de Vector relie aujourd'hui des centres, d'un seul coude, sans évitement ; il
  pourra appeler `route.h` (une fonction pure : des obstacles, deux bouts, un tracé) et garder ses attributs
  d'Inkscape dans le SVG.
* **Ouvrir avec Vector** : un `.schema.svg` s'y ouvre comme un SVG ordinaire. Si Vector garde les éléments d'un autre
  espace de noms (à vérifier : son README dit seulement qu'il les prend pour du SVG quand le nom coïncide), les
  données restent dans le fichier, mais plus à jour : à la réouverture, Schema le voit (empreinte) et demande quoi
  garder (§14.1). S'il ne les garde pas, le fichier redevient un simple SVG, ce que l'avertissement d'ouverture dit.
