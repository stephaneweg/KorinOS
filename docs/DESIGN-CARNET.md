# Carnet de notes de Korin : étude de design

Étude du 29/11/2026, pour la ligne **Carnet de notes** de `docs/BUREAUTIQUE.md` (« À venir », demandé le 19/11) :
un carnet de la classe de **OneNote d'Office** (version bureau), natif pour Korin (C++ sur l'UIKit de l'OS), Pi et PC.
Elle suit la forme de `docs/DESIGN-CAO.md` (§1 à §14). **Maquettes et réponses validées par l'utilisateur le 29/11** (§12 bis) ; le code commence. **Réponses de l'utilisateur du 29/11 au §12** : nom **Folio**, navigation **B**, page **sombre** en Onyx Noir, import
de OneNote **prévu pour la compatibilité** (détail au §12 bis). Maquettes validées le même jour.

Le 29/11, trois exigences de l'utilisateur ont été ajoutées en cours d'étude : **couper, copier, coller partout**
(écran o), **chiffrer un passage** (écran p), **des morceaux de documents de la suite sur la page** (écran q). Le stockage, le moteur, le chiffrement et le format des objets incorporés sont dans la partie technique (§14).

**Maquettes** : https://claude.ai/artifact/MJTXVQNPANVdhUxQsyH3m8, et dans le dépôt [maquettes/carnet/maquettes.html](maquettes/carnet/maquettes.html) (un seul fichier, sans ressource externe ; à ouvrir dans un navigateur). Dix-sept écrans de l'app, de **a** à
**q**, plus un écran des jetons (**t**) ; 1920 × 1080 sauf le Pi (800 × 600) ; un sélecteur d'écran, un bouton
*État* (quarante états en tout), Givre / Onyx Noir / Auto en haut à droite, *Taille réelle* ou *ajustée*, et un bouton qui montre la
zone `FRAME_CAP_W`. Les 80 captures de vérification (Playwright) ne sont pas dans le dépôt : la page les refait.

**Niveau de preuve.** HTML aux pixels réels ; couleurs de l'interface par des variables CSS nommées comme les
jetons, aux valeurs de `uk_theme.c` (`uk_jet_givre`, `uk_jet_noir`, `uk_jet_more`) ; géométrie de Givre calme et de
`uk_mt_tab` (`uk_widgets.c` : texte 14, petit 13, ligne 30, contrôle 32, menu 28 à la grande échelle ; 36 partout en
densité tactile). Polices DejaVu Sans, Serif, Mono en tailles entières. Chaque capture a été vérifiée par un script
(Playwright) : aucun texte ni élément cliquable dans les 112 px du haut à droite, aucun texte coupé sans le vouloir,
aucun débordement, et un contraste d'au moins 4,5:1 pour tout le texte, dans les deux thèmes (le contraste est
calculé sur la couleur réelle et le fond réel de chaque texte). Les icônes sont dessinées pour l'étude ; les vraies
viendront de `tools/icons`.

**Trois écarts avec la consigne, vérifiés dans le code :**

* `FRAME_CAP_W` vaut **3 × 28 + 18 = 102 px** (`src/inc/armpi.inc`), plus une marge de 5 : les boutons du cadre
  occupent **107 px**, pas 96. La maquette laisse **112 px** libres (grille de 4) sur les 32 px du haut ; Sheet en
  laisse 115 (`bars.h`).
* La barre de menus fait **30 px** à la grande échelle (`menubar.c` : `30 − 2 × échelle`, texte 14), 36 en mode
  poche. Depuis le 23/11, le bureau par défaut est la **vue d'ensemble** : pas de panel en vue normale. La fenêtre
  agrandie fait donc **1920 × 1050**. En bureau classique, le panel prend le bas ; seule la page raccourcit.
* UIKit charge **Inter** pour l'interface quand le fichier est là, DejaVu Sans sinon (`uk_core.c`). Les maquettes
  sont en DejaVu, comme demandé ; Inter est environ 5 % plus étroit, toutes les cotes tiennent avec l'une ou l'autre.

---

## 1. Les principes

1. **La page d'abord.** À 1920 × 1080, la page fait 1344 × 942 px ; le reste est fixe et discret : deux colonnes de
   navigation, un ruban de 84 px, une barre d'état de 24 px. F11 (pleine page) cache les deux colonnes.
2. **On écrit n'importe où.** La page est une surface libre, comme dans OneNote : un clic dans le vide crée un
   conteneur de notes. Mais rien ne flotte au hasard : les conteneurs s'alignent sur la grille de 4 et sur leurs
   voisins pendant un glisser.
3. **Rien à enregistrer.** Pas de bouton Enregistrer. L'état est dit en un mot (« Enregistré », à gauche des 112 px
   libres) ; les versions et la corbeille rattrapent les erreurs.
4. **Le clavier partout.** Toutes les commandes ont une touche, celles de OneNote quand elles ne gênent pas Korin
   (§8). Ctrl+1 à Ctrl+9 posent les indicateurs ; Ctrl+E cherche partout ; Ctrl+F dans la page.
5. **Coller fait la bonne chose.** Ce que contient le presse-papiers décide de ce qui arrive : une URL devient un
   lien, une image un objet image, un fichier une pièce jointe, une plage de Sheet un tableau calculé. Un petit
   bouton de collage, sous ce qui vient d'arriver, propose les autres formes. Ctrl+Maj+V colle toujours du texte.
6. **Givre calme.** L'accent marque seulement le choix ou l'action principale. Les couleurs du carnet (sections,
   surligneur, encre, page) sont des **données** : elles ont une valeur pour chaque thème et restent lisibles dans
   les deux (§9). Aucun fondu ; réponse sous 50 ms.
7. **Un geste de moins sur le Pi.** À 800 × 600, un volet à la fois, des cibles de 36 px, le doigt dessine si on le
   demande.

## 2. OneNote, les autres, Korin

| Sujet | OneNote d'Office | Les autres | **Korin** | Pourquoi |
|---|---|---|---|---|
| Navigation | Volet des carnets à gauche (repliable), **onglets de sections en haut**, pages à droite | OneNote W10 et 2024 : **deux colonnes à gauche** (sections, pages). Notion, Obsidian, Apple Notes, Evernote : arbre ou colonnes à gauche | **B : deux colonnes à gauche** (carnets et sections 256 px, pages 320 px). A (onglets en haut) reste un réglage | Les onglets débordent dès 6 ou 7 sections et ne montrent qu'un carnet ; tous les autres ont convergé vers la gauche. A et B sont montrés (écran a) |
| Plusieurs carnets | Oui, dans le volet | Notion : espaces ; Obsidian : un coffre par fenêtre | **Un arbre pour tous les carnets ouverts**, chacun repliable ; Fenêtre › Nouvelle fenêtre pour deux pages côte à côte | On passe d'un carnet à l'autre sans menu |
| Couleur des sections | L'onglet entier | Notion : icône ; Evernote : rien | **Une pastille de 10 px** dans l'arbre, et l'en-tête de la colonne des pages teinté | La couleur aide à se repérer sans colorer l'interface |
| Pages, sous-pages | Deux niveaux, décalage dans la liste | Notion : profondeur sans fin ; Obsidian : dossiers | **Deux niveaux**, glisser à droite pour abaisser (Ctrl+Alt+]) | Assez pour classer, peu pour se perdre |
| La page | **Surface libre**, conteneurs de notes | Notion, Obsidian, Apple Notes, Evernote : un document qui coule | **Surface libre** (OneNote), conteneurs alignés sur la grille ; sur le Pi, les conteneurs sont **montrés** l'un sous l'autre sans changer la page | C'est ce qui fait un OneNote ; le flux des autres sert pour le Pi |
| Commandes | Ruban complet (Accueil, Insertion, Dessin, Historique, Révision, Affichage) | Notion : « / » ; Apple Notes : une barre | **Ruban léger** : 5 onglets texte (40 px) et une rangée d'outils (44 px) ; un onglet de contexte (« Tableau calculé ») | Les habitués de OneNote s'y retrouvent ; une seule rangée d'outils par onglet |
| Indicateurs | Tags, Ctrl+1 à 9, résumé dans un volet | Notion : propriétés ; Obsidian : #tags ; Evernote : étiquettes de note | **Ceux de OneNote**, même touches, résumé en volet de droite (écran f), indicateurs personnalisables | Le résumé des tâches non cochées est le grand atout de OneNote |
| Liens | Liens vers page, section, paragraphe ; `[[ ]]` | Obsidian : `[[ ]]`, rétroliens | **`[[ ]]` avec complétion** (écran c), lien vers page, section, paragraphe ; rétroliens en v2 | `[[` est plus rapide que le dialogue de OneNote |
| Recherche | Ctrl+E, résultats groupés, mots surlignés | Tous : recherche plein texte | **Comme OneNote**, résultats à la place de la liste des pages (écran e) | La page reste visible pendant qu'on parcourt |
| Encre | Très complète (stylos, règle, lasso, encre en forme, en maths) | Apple Notes : excellente au crayon | **Stylos rangés, surligneur sous le texte, gomme, lasso, formes, règle, encre en forme** ; pas de reconnaissance d'écriture | Korin n'a pas de stylet ni de pression : on vise le croquis net |
| Collage | Options de collage (garder, fusionner, texte seul, image) | Notion : URL en lien, signet ou incorporation | **Bouton de collage** qui garde la forme choisie ; carte de lien avec titre (Notion) | Coller est le geste le plus fréquent dans un carnet |
| Objets d'autres apps | Feuille Excel incorporée (aperçu, ouverture dans Excel), impression de fichier | Notion : blocs et incorporations web | **Morceaux de la suite** : plage de Sheet calculée sur place, graphique, diapositive, passage de Letters, fiche de Cardfile (écran q) | La suite est à nous : on peut aller plus loin que l'aperçu figé de OneNote |
| Protection | **Section entière** par mot de passe | Evernote : chiffrer un **texte choisi** ; Apple Notes : une note | **Un passage** (Evernote), la section entière plus tard (question 6) | Un code d'alarme ne doit pas fermer toute une section |
| Thème sombre | Page sombre en option | Apple Notes, Evernote : la page suit | **La page suit le thème** ; couleurs du document en deux valeurs ; « Thème de la page » pour forcer le papier clair | Une page blanche dans Onyx Noir éblouit ; Letters, lui, imite le papier |
| Stockage | `.one` par section dans OneDrive | Obsidian : dossiers Markdown ; Apple Notes, Evernote : base fermée | **Un dossier par carnet** (`Nom.folio`), une page par fichier, format documenté | Lisible sans l'app, sauvegardable avec une copie |
| Versions, corbeille | Versions de page, corbeille 60 jours | Notion : historique ; Obsidian : greffon | **Comme OneNote** (écran k) | Sans bouton Enregistrer, il faut pouvoir revenir |

**Ce qu'on refuse, et pourquoi.** Le ruban complet de OneNote (six onglets, des centaines de commandes : la moitié
sert rarement et cache le reste). Les blocs « / » de Notion comme seul chemin (excellent au clavier, introuvable à la
souris ; « [[ » suffit pour les liens). La reconnaissance d'écriture (pas de stylet sur Korin). La synchronisation en
ligne dans la v1 (le dossier peut vivre sur un partage `/net`, avec un seul écrivain à la fois).

## 3. La fenêtre

| Zone | 1920 × 1080 (ZBook) | 800 × 600 (Pi, mode poche) |
|---|---|---|
| Barre de menus d'Elegant | 30 px : Korin OS, **Folio**, Fichier, Édition, Affichage, Insertion, Format, Indicateurs, Dessin, Page, Fenêtre, Aide | 36 px : ◆, Folio, Fichier, Édition, Insertion, Page, Aide ; compteur, Wi-Fi, heure |
| Ruban, rangée 1 | 40 px : volet (32), retour et avance (32), recherche 420 px avec la portée, **onglets** Accueil, Insertion, Dessin, Historique, Affichage (texte 14, trait accent de 3 px sous l'onglet choisi), « Enregistré » ; **112 px libres** à droite | 44 px : ☰, retour, chemin « section › page », recherche, annuler (contrôles 36) ; 112 px libres |
| Ruban, rangée 2 | 44 px : les outils de l'onglet, contrôles de 32, glyphes 20 | 44 px : segmenté Accueil / Insertion / Dessin (276 px) puis 7 outils de 36 |
| Volet des carnets | 256 px, SUNKEN : arbre des carnets, groupes, sections (lignes de 30), corbeille ; pied 48 px « Section » et « Notes rapides » | tiroir (☰) de 560 px : sections 240 + pages 320, lignes de 36 |
| Liste des pages | 320 px, FACE : en-tête 52 px teinté de la section, « Ajouter une page », lignes de 30 (titre 14, date 12) | dans le tiroir |
| Page | 1344 × 942, une `ui_view` ; marge de 56 px, titre 26 px, date et heure 13 px, texte 15 / 22 | 800 × 475, marge 16 |
| Barre d'état | 24 px : enregistrement, chemin, aide du moment, zoom | aucune |

Les 32 px du haut déplacent la fenêtre (glisser de 8 px) ; les onglets et le champ de recherche y sont, comme dans
Sheet : un clic simple arrive au widget.

## 4. Les écrans, un par un

### a. Fenêtre principale (A et B)

**B**, recommandée : la page « Réunion de chantier n° 12 » du carnet *Atelier Ferrand*, section *Maison Lemaire*
(groupe *Chantiers 2026*). Deux colonnes de conteneurs : présents, avancement (liste à puces), décisions (liste
numérotée, avec un lien de page), actions (cases à cocher, indicateurs Important et Question dans la marge) ; à
droite, un enregistrement audio, un rappel surligné (indicateur À retenir) et une URL. Le pointeur survole
« Décisions » : son cadre (LINE) et sa barre de saisie paraissent. **A** : la même page avec les onglets de
sections en haut (teinte de la section à 20 %, l'onglet choisi prend la couleur de la page), le groupe de sections
par un onglet « ↑ Atelier Ferrand », les pages à droite.

### b. Édition et indicateurs

On écrit dans « Actions » : cadre LINE_STRONG, barre de saisie de 10 px (SUNKEN) avec trois points, poignée de
largeur à droite. Le mot choisi est sur ACCENT_LIGHT. Le ruban Accueil porte le style (Normal, Titre 1 à 6,
Citation, Code), la police, la taille, B I U S, la couleur du texte et le surligneur (petit trait de la couleur
courante), effacer la mise en forme, puces, numéros, retraits, alignement, la galerie des indicateurs, le résumé,
le lien et **le cadenas** (Sécuriser, écran p). Le menu des indicateurs : 11 indicateurs, leur glyphe en couleur du
document, Ctrl+1 à Ctrl+9, Ctrl+0, « Personnaliser ».

*État 2, glisser* : un conteneur se prend par sa barre ; avec **Maj** au-dessus d'un autre, le cadre accent annonce la
**fusion** (le texte va à la fin de l'autre). Sans Maj, il est seulement déplacé ; Échap annule.

### c. Image, fichiers, tableau, liens

Une capture collée est un objet image : cadre accent et 8 poignées quand il est choisi, sa taille dans une bulle ;
Maj garde les proportions. Trois fichiers joints : icône au type coloré, nom, taille ; double-clic, l'app du fichier
(`ui_assoc_open`). Un tableau : en-tête ombré, une ligne ombrée (couleur du document), Tab dans la dernière cellule
ajoute une ligne, tri par le menu du tableau. L'URL a été reconnue à la frappe ; un clic l'ouvre dans Jet, Ctrl+K la
modifie. *État 2* : « Impression de fichier » a posé les deux pages d'un devis PDF comme images ; « [[Plan » propose
les pages qui commencent ainsi, et « Créer la page « Plan » ».

### d. Dessin et encre

L'onglet Dessin : taper (retour au texte), lasso, gomme (trait entier ou partielle), **sept stylos rangés** (quatre
encres, trois surligneurs), « + », la palette, trait, flèche, rectangle, ellipse, règle, encre en forme, dessiner au
doigt, insérer de l'espace. La palette du stylo s'ouvre sous son bouton : 12 couleurs du document, 5 épaisseurs
(0,5 à 4 mm à 100 %) ; « Sensible à la pression » est grisé avec sa raison. Le surligneur passe **sous** le texte. La
règle est un objet d'interface posé en biais (−12°), que l'on tourne à deux doigts ou avec Alt+molette ; le trait la
suit. *État 2* : l'ovale tracé à main levée est devenu une ellipse (« Annuler » dans la bulle) ; le lasso a pris trois
traits, avec leur mini-barre.

### e. Recherche

Ctrl+E : le champ du ruban, la portée (« Tous les carnets », ou ce carnet, ce groupe, cette section), les résultats à
la place de la liste des pages, groupés par carnet et section, avec un extrait ; la page ouverte surligne les mots
(jaune pâle en Givre, ambre foncé en Noir ; le résultat courant en WARNING plein). *État 2* : Ctrl+F, une barre
flottante en haut à droite de la **vue** (sous le ruban), « 2 sur 3 », flèches, Échap.

### f. Résumé des indicateurs

Un volet de 380 px à droite : grouper par indicateur, section, page, date ou texte ; chercher dans cette section, ce
carnet, tous les carnets ; « Seulement les éléments non cochés ». Un clic ouvre la page et choisit le paragraphe ;
cocher dans le volet coche dans la page. « Créer une page de résumé » est le bouton principal.

### g. Nouveau carnet

Dialogue de 620 × 600 : nom, couleur (12 pastilles), emplacement (mon dossier `HOME:/documents/folio`, le dossier public
`PUBLIC:/documents/folio`, un autre dossier par `ui_folder_choose`), une phrase qui dit qu'un carnet est un dossier
« Nom.folio » montré comme un document. « Ouvrir un carnet existant… » en bas à gauche.

### h. Modèles de page

Dialogue de 960 × 700 : catégories (Vierges, Réunions et projets, Personnel, Papier, Mes modèles), six aperçus
dessinés aux couleurs du thème, couleur de page, lignes de règle (aucune, lignées, quadrillé 5 mm, 1 cm), « modèle par
défaut de la section ». « Enregistrer la page comme modèle… » à gauche.

### i. Menus d'une section et d'une page

Section : renommer, nouvelle section, nouveau groupe, **couleur** (une grille de 12 pastilles), déplacer ou copier,
fusionner, copier le lien, protéger la section, exporter, imprimer, supprimer (rouge, à la fin). Page : couper,
copier, coller, renommer, nouvelle page dessous, sous-page, abaisser (grisé avec sa raison), remonter, déplacer,
lien, versions, export, supprimer. *État 3* : une page glissée dans la liste, la ligne d'insertion accent décalée à
droite (elle deviendra une sous-page), l'origine en pointillé.

### j. Barre de menus

Quatre menus ouverts tour à tour : Fichier, Édition (avec « Coller sans mise en forme », « Coller spécial… »,
« Sécuriser la sélection… »), Insertion (avec « Morceau de document… » ; l'équation grisée « après la première
version »), Page (avec le sous-menu « Thème de la page »). Tout tient dans `ui_menu` (14 menus, un niveau de
sous-menu).

### k. Versions et corbeille

Historique › Versions : les versions se rangent sous la page dans la liste (date, auteur). La version choisie
s'affiche en lecture seule avec un bandeau : restaurer (la page actuelle devient elle-même une version : rien ne se
perd), copier, revenir. Une version par session de travail (5 min sans frappe). *État 2* : la corbeille du carnet,
dans l'arbre ; jours restants à droite ; restaurer, déplacer, supprimer pour de bon ; « Vider la corbeille… ».

### l. Le Pi, mode poche

Barre de 36, fenêtre de 800 × 564, deux rangées de 44 en haut, contrôles et lignes de 36. Les onglets deviennent un
segmenté ; les outils les moins fréquents passent dans « … ». Les conteneurs sont **montrés** dans une seule colonne
(la page n'est pas modifiée ; on revient à la surface libre sur le PC). *État 2* : le tiroir (sections et pages,
560 px), qui se ferme au toucher d'une page. *État 3* : dessin au doigt, l'interrupteur « Doigt : dessine » ; un doigt
trace, deux doigts font défiler (gt911 les change déjà en molette) ; une bulle l'explique la première fois.

**Codé le 29/11** (`src/apps/folio/main.cpp`, `page.h`) : sous 900 px de large, pas de barre d'état, le tiroir ☰
(sections 256 et pages, la page rétrécie à côté, refermé au choix d'une page ou au toucher de la page), « … » au bout
du ruban, les conteneurs montrés en une colonne (leurs places gardées et écrites). Pas encore : le segmenté du ruban,
le dessin au doigt (étape 3).

### m. Premier lancement, et Notes

Aucun carnet : une carte au milieu de la page, nom « Mon carnet », emplacement, un bouton principal ; « Ouvrir un
carnet existant », « Importer depuis OneNote » (selon la question 5) ; une phrase sur Notes. Le carnet créé a une
section « Notes rapides » et une page « Pour commencer ». *État 2* : dans **Notes** (l'app existante, `src/apps/notes`),
« Envoyer au carnet » (Ctrl+Maj+B) met la note dans une section choisie ; par défaut la note quitte Notes, une case la
garde. **Partage des rôles** : Notes reste le pense-bête du bureau (épinglé par l'applet *stickies*) ; Folio garde
ce qui se classe. Rien n'épingle de page sur le bureau ; une page peut seulement être « envoyée vers Notes »
(Page › Envoyer vers Notes, en texte simple) si l'utilisateur le veut (question 8).

### n. Exporter et imprimer

Dialogue de 640 × 600 : la page, la section ou le carnet ; PDF (le texte reste du texte, `pdfwrite.h` de Letters),
Markdown et images (pour un autre outil), paquet Folio (`.zip`, pour donner un carnet) ; feuilles A4 ou longue page,
sous-pages, couleur de page, fichiers joints ; les passages chiffrés **sortent masqués**. « Imprimer… » passe par
PrinterKit (`pdfprint.h`, même dessin).

**Codé le 29/11** (`src/apps/folio/export.h`) : la page, la section ou le carnet en PDF (signets par section et par
page, liens web, polices incluses) ; feuilles A4 coupées entre deux lignes, rangées ou objets, ou une longue page ;
couleur de page et lignes au choix ; passages masqués ; impression par le même dessin. Markdown, images et paquet
`.zip` : plus tard. Les modèles de l'écran h sont dans `src/apps/folio/templates.h` (15 modèles en 4 catégories, Mes
modèles, modèle par défaut de la section).

### o. Couper, copier, coller

Ce que fait **Ctrl+V** selon le presse-papiers (formats de `clipd`) :

| Dans le presse-papiers | Collé dans un conteneur | Le bouton de collage propose aussi |
|---|---|---|
| `text` seul | du texte, au style du paragraphe | — |
| une URL seule (`url`, ou un `text` qui est une URL) | **un lien** cliquable (Jet) | carte avec le titre et le site ; texte seul |
| `html` de Jet (à ajouter, §10) | texte riche : titres, gras, listes, liens, tableaux ; la source notée dessous | prendre le style de la page ; texte seul |
| `rtf` (Letters) | texte riche | prendre le style ; texte seul |
| `image` | **un objet image** | — (« Enregistrer l'image… » au clic droit) |
| `files` (copiés dans Fichiers) | **des pièces jointes**, copiées dans le carnet | images sur la page (si ce sont des images) ; impression de fichier (PDF) ; liens vers les fichiers, sans copie |
| `x-folio` (copié dans Folio) | les morceaux tels quels : conteneurs, encre, tableaux, objets, en gardant leurs places relatives | texte seul |
| `x-sheet` (une plage de Sheet, à définir) | **un tableau calculé** (formules) | lié au fichier ; tableau de valeurs ; image ; texte |
| `x-slides`, `x-letters`, `x-cardfile` (à définir) | une diapositive, un passage, une fiche, incorporés | image ; texte |

Dans le vide de la page, Ctrl+V crée un conteneur au point du dernier clic. **Ctrl+X / Ctrl+C** copient ce qui est
choisi en plusieurs formats à la fois (`x-folio`, `html`, `rtf`, `text`, et `image` pour de l'encre ou un objet),
pour que Letters, Jet, l'Éditeur ou Paint reçoivent chacun le meilleur. Un passage chiffré se copie **chiffré** dans
`x-folio` et masqué (« •••• ») dans les autres formats. Le **bouton de collage** (46 × 28, sous ce qui vient
d'arriver) reste jusqu'à la frappe suivante ; Ctrl seul l'ouvre au clavier (comme Office). La forme choisie devient
celle par défaut pour ce format jusqu'à la fin de la session. **Ctrl+Maj+V** : texte seul ; **Ctrl+Alt+V** : « Coller
spécial… », la liste des formats présents.

### p. Chiffrer un passage

On choisit un mot ou un passage, puis **Sécuriser** : menu contextuel, cadenas du ruban (Accueil), Édition ›
Sécuriser la sélection, **Ctrl+Maj+L**. Le dialogue demande le mot de passe deux fois et un indice facultatif (lisible
de tous), et dit ce que cela veut dire en une phrase. Le passage devient un **bloc masqué** : SUNKEN, cadenas,
autant de points que de caractères à 4 près (on ne dit pas la longueur exacte), au fil du texte. Survol : une bulle.
**Double-clic ou Entrée** : le mot de passe ; juste, le texte paraît en clair sur ACCENT_LIGHT avec un compte à
rebours ; il se **remasque seul** après 1 minute (réglable de 15 s à 10 min), en quittant la page, en réduisant la
fenêtre ou quand l'écran se verrouille. Une case affiche d'un coup les passages de la page qui ont le même mot de
passe. Menu du bloc : afficher, **copier le texte en clair sans l'afficher** (le presse-papiers l'oublie après 30 s,
et il n'entre pas dans l'historique de `clipd`), changer le mot de passe, **retirer la protection** (demande le mot
de passe), supprimer. **Mauvais mot de passe** : le champ en rouge (`UTF_ERROR`), « Mot de passe incorrect (2ᵉ
essai) », l'indice ; après 5 essais, 30 s d'attente, puis le double à chaque série. Personne ne peut le retrouver :
pas de « mot de passe oublié ».

Ce qui ne voit **jamais** le texte en clair : la recherche (ni Ctrl+E ni Ctrl+F : le bloc n'est pas indexé),
l'export et l'impression (masqué), le résumé des indicateurs, les versions écrites après la protection, la corbeille,
le disque (le clair reste en mémoire, effacé au remasquage). Le texte en clair n'est pas modifiable dans le bloc : on
retire la protection, on modifie, on sécurise de nouveau (plus simple, plus sûr ; à discuter, question 6).

### q. Morceaux de documents

Une plage de Sheet est posée au milieu des notes, avec son graphique. On reconnaît un objet incorporé à son
**étiquette** (« Sheet · incorporé », « Graphique · de la plage A1:D7 », « Slides · lié à … », « Letters »,
« Cardfile »), une languette SUNKEN de 22 px au-dessus de l'objet, et à son cadre LINE. **Double-clic** : l'objet
s'active **sur place** : en-têtes de colonnes et de lignes, cellule choisie, et un onglet de ruban de contexte,
« Tableau calculé », avec la barre de formule (D7 = SOMME(D2:D6)), Σ, format monétaire, tri, lignes, graphique,
« Recalculer », « Ouvrir dans Sheet », « Incorporé / Lié ». Échap rend la main à la page. Le graphique, fait de la
même plage, suit à chaque calcul. « Ouvrir dans Sheet » ouvre la plage dans Sheet ; quand Sheet l'enregistre, elle
revient dans la page.

**Incorporé ou lié.** *Incorporé* (le défaut) : une copie vit dans le carnet ; elle ne change que si on la modifie.
*Lié* : l'objet garde le chemin du fichier et une copie de ce qu'il montrait ; quand le fichier a changé (date et
empreinte, lues à l'ouverture de la page), un bandeau jaune dit quand, avec **Mettre à jour** et **Garder** ; rien ne
change seul. Fichier introuvable : la copie reste, l'étiquette le dit (« fichier introuvable »), « Chercher… »
propose de le retrouver. **Recommandation : incorporer par défaut**, lier sur demande (au collage ou par
« Incorporé / Lié ») : un carnet doit rester lisible quand on le copie ailleurs, et un fichier lié bouge souvent.

## 5. Choisir et déplacer

* **Un clic** dans du texte place le curseur ; dans le vide, il crée un conteneur au premier caractère tapé (un
  clic sans frappe ne laisse rien). **Glisser dans le vide** : un rectangle qui choisit les conteneurs et l'encre
  qu'il touche. **Ctrl+A** : le paragraphe, puis le conteneur, puis la page.
* **Un conteneur** se déplace par sa barre, s'élargit par sa poignée ; les autres s'écartent si on le pose dessus
  (« Insérer de l'espace » le fait pour toute la page, au glisser). Maj : fusionner.
* **Les objets** (image, tableau, fichier, objet incorporé, encre) se choisissent d'un clic ; flèches : 1 px, Maj :
  8 px ; Suppr.
* **Pages et sections** se glissent dans les deux colonnes (ligne d'insertion accent, décalage à droite pour une
  sous-page) ; une page lâchée sur une section y part ; Ctrl : copier. Fichiers déposés depuis Fichiers sur une
  page : pièces jointes à l'endroit du dépôt ; sur la liste des pages : une page par fichier (impression pour un PDF).
* **Le Pi** : un toucher = un clic ; appui long = clic droit (menu) ; deux doigts = défiler ; le doigt ne dessine
  qu'avec « Doigt : dessine ».

## 6. Le stockage, en bref

Un carnet est un dossier **`Nom.folio`** (dans `HOME:/documents/folio` par défaut). Le détail est au §14 : `notebook.xml` (nom, couleur, ordre), un sous-dossier par section (`section.xml` : nom, couleur, ordre des
pages), **un fichier par page** (seule la page touchée s'écrit), `media/` (images, fichiers joints, audio),
`versions/`, `trash/`. Noms de fichiers par identifiant, pas par titre (FAT32, exFAT, pas de liens symboliques).
Écriture dans un fichier à côté puis `rename`. Un fichier verrou dit qu'une fenêtre écrit ; un second écrivain
(un autre PC sur le même partage) ouvre le carnet en lecture seule, avec un bandeau. Fichiers montre `.folio` comme
un document (double-clic : Folio) ; « Montrer dans Fichiers » montre le dossier qui le contient.

## 7. Le tactile et le Pi

Densité tactile de `uk_mt_tab` (36 / 36 / 36, texte 14). Barre de 36 ; ‒ du cadre ramène à l'accueil, × ferme. Un
volet à la fois (le tiroir de l'état 2). Les menus sont ceux du bureau, à 36 px. Pas de survol : la barre d'un
conteneur paraît au premier toucher dans le conteneur. Le clavier du PocketTerm garde tous les raccourcis.

## 8. Les raccourcis

Ceux de OneNote là où ils ne gênent pas Korin (Super, Alt+Tab et Super+Tab restent au système). Une touche seule
n'agit que si aucun champ n'a le clavier.

| Touche | Action | Touche | Action |
|---|---|---|---|
| **Ctrl+N** | nouvelle page (fin de section) | **Ctrl+Alt+N** | nouvelle page sous la page choisie |
| **Ctrl+Maj+Alt+N** | nouvelle sous-page | **Ctrl+T** | nouvelle section |
| **Ctrl+Alt+] / [** | abaisser en sous-page / remonter | **Ctrl+Alt+M** | déplacer ou copier |
| **Ctrl+E** | chercher partout | **Ctrl+F** | chercher dans la page ; **F3** suivant |
| **Ctrl+1 … 9**, **Ctrl+0** | indicateurs ; les retirer | **Ctrl+Entrée** | cocher / décocher (À faire) |
| **Ctrl+X / C / V** | couper, copier, coller (§4 o) | **Ctrl+Maj+V** | coller sans mise en forme |
| **Ctrl+Alt+V** | coller spécial | **Ctrl+Maj+L** | sécuriser la sélection |
| **Ctrl+B / I / U** | gras, italique, souligné | **Ctrl+-** | barré |
| **Ctrl+Alt+1 … 6** | Titre 1 à 6 | **Ctrl+Maj+N** | Normal (efface la mise en forme) |
| **Ctrl+.** / **Ctrl+/** | puces / numéros | **Tab / Maj+Tab** | retrait (dans une liste ou un tableau) |
| **Ctrl+Alt+H** | surligner | **Ctrl+K** | lien ; **[[** lien vers une page |
| **Alt+Maj+D / T / F** | date / heure / date et heure | **Ctrl+Alt+A** | enregistrement audio |
| **Ctrl+Alt+T** | tableau | **Ctrl+Z / Ctrl+Y** | annuler / rétablir |
| **Alt+← / Alt+→** | page précédente / suivante vue | **Ctrl+Pg.préc / Pg.suiv** | page voisine dans la liste |
| **Ctrl+Tab** | section suivante | **F11** | pleine page |
| **F2** | renommer (page, section) | **Suppr** | supprimer la sélection (dans une liste : vers la corbeille) |
| **Ctrl+Maj+E** | exporter | **Ctrl+P** | imprimer |
| **Ctrl+M** | nouvelle fenêtre | **Échap** | quitter un mode (dessin, objet actif, recherche) |
| Dessin : **Ctrl+Alt+D** | onglet Dessin | Dessin : **Maj** tenu | trait droit, cercle, carré |

Écarts avec OneNote : Ctrl+Maj+L sécurise (OneNote : liste) ; les listes se font par Ctrl+. et Ctrl+/ comme dans
OneNote ; Ctrl+Maj+E exporte (OneNote : envoyer par courriel). Les touches sont listées dans *Aide › Raccourcis*.

## 9. Les jetons et les couleurs du document

### 9.1 Jetons d'UIKit, tels quels

`uk_theme.c` (Givre / Onyx Noir) : FACE `F5F6F8` / `15171B`, SURFACE `FFFFFF` / `1B1E23`, SUNKEN `ECEEF2` /
`101216`, RAISED `FFFFFF` / `262A31`, LINE `E2E5EA` / `2A2E36`, LINE_STRONG `B8BFC9` / `525966`, TEXT1 `14171C` /
`ECEEF2`, TEXT2 `4C5563` / `B0B6C0`, TEXT3 `5F6877` / `8B929D`, ACCENT `2563D8` / `2F72DC`, ACCENT_LIGHT `E4ECFB` /
`1C2F4D`, ACCENT_VIVID `2563D8` / `7DB4F2`, DANGER `D93A3F`, SUCCESS `1E8A5A` / `46A758`, WARNING `C4861C` /
`F1B33B`, MENU `FFFFFF` / `262A31`, BAR `F7F8FA` / `15171B`, HOVER `E9ECF1` / `23272E` (`uk_jet_more`). En Noir, un
texte accentué prend ACCENT_VIVID. Usage : volet des carnets SUNKEN, liste des pages et ruban FACE, page SURFACE
(par défaut), menus MENU, sélection ACCENT_LIGHT (ACCENT quand la liste a le clavier), bulle TEXT1 sur FACE.

Deux règles relevées par la vérification : **TEXT3 sur ACCENT_LIGHT fait 4,3:1 en Noir** (sous 4,5) : dans une
ligne choisie, le texte secondaire passe en TEXT2. **DANGER sur MENU fait 3,2:1 en Noir et 3,9:1 sur SUNKEN en
Givre** : le texte « dangereux » prend une couleur calculée, `C0262D` en Givre (5,6:1) et `F07174` en Noir (5,0:1 sur
MENU) ; DANGER reste pour les glyphes et les cadres.

### 9.2 Calculés dans l'app

| Couleur | Givre | Noir | Règle |
|---|---|---|---|
| surlignage de recherche | `FFE58A` | `6B5408` | TEXT1 dessus : 14,4 / 6,2 |
| résultat courant | `F7C948` | `F1B33B` (WARNING) | texte `14171C` toujours : 11,5 / 9,6 |
| lignes de règle, quadrillage | `D5DCE7`, `E3E8EF` | `2E3440`, `262B34` | `ui_mix(page, LINE_STRONG, …)` |
| en-tête de la colonne des pages | `ui_mix(FACE, section, 28)` | idem | TEXT1 dessus > 12:1 |
| poignées | SURFACE, bord ACCENT | idem | |
| texte dangereux | `C0262D` | `F07174` | voir ci-dessus |

### 9.3 Couleurs du document

Ce sont des **données** : le fichier garde le nom de la couleur et sa valeur Givre ; la valeur Noir vient d'une table
de l'app. Toutes ont été vérifiées dans les deux thèmes (le tableau complet, avec les contrastes calculés, est
l'écran **t** des maquettes) :

* **Sections** (12 : bleu, sarcelle, vert, olive, jaune, orange, rouge, rose, violet, lavande, brun, gris) : pastilles,
  au moins **3:1** sur FACE et SUNKEN dans les deux thèmes (Givre `2F6FD0`… ; Noir plus clair, `5E9BEF`…).
* **Texte** (rouge, orange, vert, bleu des titres, violet, sarcelle, gris, liens) : au moins **4,5:1** sur toutes les
  couleurs de page (Givre `C0262D` 5,9:1 ; Noir `F27A7A` 6,2:1…).
* **Surligneur** (jaune, vert, bleu, rose, orange) : clair sous TEXT1 en Givre (`FFF07A`, 15:1), foncé sous TEXT1 en
  Noir (`5E4E0B`, 7:1). Le surligneur ne change pas la couleur du texte.
* **Pages** (aucune, bleu, vert, jaune, rose, gris, sable) : pastels en Givre, sombres teintés en Noir ; TEXT1 > 13:1
  et TEXT3 > 5:1 sur chacune.
* **Encre et indicateurs** : l'encre « noire » est une encre **automatique** (TEXT1 : noire en Givre, presque blanche
  en Noir) ; les autres encres et glyphes d'indicateurs ≥ 3:1 sur la page.
* **Une couleur libre** (choisie au sélecteur, ou venue d'un collage) n'a pas de valeur Noir : l'app garde sa teinte
  et **inverse sa clarté** si son contraste sur la page passe sous 4,5:1 (texte) ou 3:1 (encre, pastille). Les images,
  les PDF imprimés et les objets incorporés gardent leurs couleurs.
* « Thème de la page » (Page ›) : suivre le bureau (défaut), toujours claire (papier), toujours sombre.

## 10. Ce qui manque à UIKit (et autour)

Ce qui existe et servira : `ui_view` (la page, les deux colonnes si besoin), `ui_toolbar` + `UTB_TOGGLE` /
`UTB_SEP`, `ui_textbox` (`UTF_PASSWORD`, `UTF_ERROR`), `ui_dropdown`, `ui_segmented`, `ui_checkbox`, `ui_radio`,
`ui_list` + `ui_list_cell` (lignes dessinées : pastilles de couleur), `ui_tree`, `ui_splitter`, `ui_scrollbar`,
`ui_menu` (S…E, `c`, `d`) + `ui_menu_states`, `ui_popup_local` / `ui_popup_ex`, `ui_dialog_*` +
`ui_dialog_timer` (compte à rebours), `ui_tip_at`, `ui_folder_choose`, `ui_file_filter`, `ui_assoc_open` /
`ui_open_with`, `ui_clip_*` (formats `text`, `image`, `files`, `url`, `rtf`, `x-<app>`), `ui_drag_start` +
`ui_drag_image`, `WEV_DROP`, `ui_image_*` (PNG, BMP), `ui_vp_line` / `ui_vp_poly` / `ui_vp_disc` (encre
anticrénelée), `ui_font_get` (italique, gras, Serif, Mono), `ui_metric` (`UMT_TOUCH`), `ui_mix`, `ui_ink`,
`TJ_HOVER`, l'annulation d'UIKit. Autour : PrinterKit (`pdfprint.h`), `pdfwrite.h` de Letters, AudioKit (capture
`ak_rec_*`), l'encodeur Opus de l'Enregistreur, NetKit, OpenSSL (`libcrypto`), KeyVault, DocumentKit (lecteur docx).

**Manques, du plus bloquant au plus petit** (nouvelles fonctions en fin de `uikit.abi`) :

1. **Un moteur de texte riche partagé.** UIKit n'a pas de texte riche (`richtextbox` n'existe pas) ; Letters a le
   sien dans l'app (`layout.h`, `edit.h`, `font.h`, `view.h` sur une `ui_view`). Folio en a besoin, paragraphe par
   paragraphe, dans plusieurs conteneurs, avec listes, indicateurs, liens, blocs masqués et objets au fil du texte.
   **Proposé : sortir le moteur de Letters dans une bibliothèque commune** (C++, statique d'abord), que Letters et
   Folio partagent ; un kit plus tard si une troisième app le veut.
2. **Des listes réordonnables.** `UL_DRAG` sort le texte d'une ligne vers une autre fenêtre ; il n'y a ni ligne
   d'insertion, ni niveau par décalage, ni dépôt sur une ligne. Proposé : `UL_REORDER` (ligne d'insertion, niveau 0
   ou 1 selon le décalage horizontal, dépôt « dans » une ligne) qui rend `UN_MOVE` (source, cible, niveau) ;
   `ui_list_rename` (champ sur place, F2) ; la même chose dans `ui_tree`. Fichiers, Slides (ordre des diapositives) et
   Sheet (onglets) en profitent.
3. **Des menus plus riches** (déjà le manque 6 de la CAO) : glyphe en couleur **et** raccourci dans `ui_popup_ex`
   (aujourd'hui l'un ou l'autre), titres de section, **une ligne d'aide sous une entrée** (raison d'un grisé), entrée
   dangereuse, et un **menu en grille** (pastilles des sections, couleurs du stylo).
4. **Un « popover »** : une petite fenêtre accrochée à un bouton, fermée par un clic dehors ou Échap, qui contient des
   widgets (palette du stylo, bouton de collage, mini-barre du lasso, complétion « [[ »). Proposé :
   `ui_popover (widget ou x, y, largeur, hauteur)` rendant un panneau, sur le modèle du volet de `/sys/quick`.
5. **Une barre d'outils de ruban** (manque 7 de la CAO, élargi) : onglets texte au-dessus d'une barre, **onglet de
   contexte**, bouton à menu (petit triangle), **trait de couleur sous le glyphe** (couleur du texte, surligneur),
   galerie (indicateurs, stylos), débordement « … » à 800 px.
6. **Le glisser-déposer pendant le survol.** Aujourd'hui la fenêtre dessous ne reçoit que `WEV_DROP`, au relâché :
   pas de ligne d'insertion quand on glisse un fichier de Fichiers sur la page. Proposé : `WEV_DRAG_OVER` (entrée,
   mouvement, sortie ; x, y, genre). `WS_DRAG_MAX` (464 octets) suffit pour des chemins, pas pour un texte riche :
   des types `UDT_URL` et `UDT_CLIP` (« les données sont dans clipd, copie n ») le contourneraient.
7. **Le presse-papiers.** Un format **`html`** (que Jet donne et que Folio lit) et l'URL de la source ; des formats
   de la suite à définir (`x-sheet` avec formules, `x-slides`, `x-letters`, `x-cardfile`, `x-folio`) ; et une copie
   **sensible** : `clipd` garde les dix dernières copies, or « copier le texte en clair » ne doit ni entrer dans
   l'historique ni durer : proposé `ui_clip_put` avec un drapeau « sensible, 30 s ».
8. **Le toucher.** gt911 change le doigt en souris : l'app ne sait pas si un appui vient du doigt ou de la souris.
   Proposé : un bit `UI_MOD_TOUCH` dans `EV_MODS` de `WEV_MOUSE` (et l'appui long en clic droit dans le service). Pas
   de pression, pas de pincement : on s'en passe (manques connus, §12 de la CAO).
9. **Les touches** : `ui_menu_key` doit savoir « Ctrl+Alt+] », « Ctrl+Maj+Alt+N », « Suppr », « F2 », « Ctrl+. »,
   « Ctrl+/ » (déjà le manque 4 de la CAO).
10. **Un bandeau** (`ui_notice`, manque 9 de la CAO) : versions, corbeille, objet lié changé, carnet en lecture
    seule ; et l'**infobulle riche** (nom et touche).
11. **Ouvrir une URL** : `ui_assoc_open` ouvre des fichiers ; il faut `ui_open_url` (Jet, ou le navigateur réglé).
12. **Le dossier-document** : Fichiers, `ui_file_open` et `fileassoc.ini` doivent traiter un dossier `*.folio` comme
    un fichier (comme les paquets `.app`).
13. **Un tiroir** (`UPN_DRAWER`, manque 11 de la CAO) pour le Pi.

**Ce qui reste dans l'app** : la page et ses conteneurs, l'encre (traits, gomme, lasso, formes, règle, encre en
forme), les tableaux, la complétion « [[ », le résumé des indicateurs, l'index de recherche, les versions, l'aperçu
des modèles.

**Hors d'UIKit, mais demandé par l'app :**

* **Objets incorporés** : le calcul de Sheet (formules, formats, graphiques) doit être appelable par Folio, donc sorti
  de l'app dans une bibliothèque commune ; de même le dessin d'une diapositive de Slides et le modèle de Cardfile
  (`model.h`, déjà partagé avec Letters). « Ouvrir dans Sheet » demande une ligne de commande (`sheet --range`), un
  retour (fichier surveillé, ou un message sur le bus) et un moyen de savoir qu'un fichier lié a changé (date et
  empreinte : il n'y a pas d'avis de changement dans le VFS).
* **Impression de fichier** : MuPDF est en **AGPL** et ne vit que dans le Lecteur PDF. Folio ne s'y lie pas : il
  demande au Lecteur de rendre les pages en PNG (ligne de commande à ajouter, `pdf --render`), dans son process.
* **Audio** : capture par AudioKit ; encodage par `ak_enc_*` d'AudioKit (WAV, MP3, Opus), comme l'Enregistreur.
* **Chiffrement** : `libcrypto` d'OpenSSL est déjà dans Korin (chiffrement authentifié et dérivation lente d'un mot de
  passe) ; détail laissé à la partie technique.
* **Carte de lien** : NetKit lit une fois le titre de la page ; sans réseau, un lien simple.

## 11. Les risques

* **Le moteur de texte.** C'est l'essentiel du travail ; si on le réécrit au lieu de partager celui de Letters, Folio
  coûte deux fois plus et les deux apps divergent.
* **La surface libre sur un petit écran.** Des conteneurs posés côte à côte ne tiennent pas dans 800 px : on les
  montre en colonne sur le Pi. La règle de mise en colonne (ordre de lecture) doit rester prévisible.
* **L'écriture sur la SD.** L'écriture est lente sur le Pi (« reste l'écriture lente », mémoire `armpi-chantier-perf`) :
  une page par fichier, écrite 1 s après la dernière frappe, en tâche de fond ; les versions sont faites par session,
  pas par frappe.
* **Le chiffrement et l'historique.** Une page avait le texte **en clair avant** sa protection : dans ses versions,
  dans la corbeille, dans l'index de recherche, dans l'annulation, dans le presse-papiers. Sécuriser doit purger ces
  copies (ou les chiffrer) et le dire (« 3 anciennes versions contenaient ce texte : elles sont effacées »). Le clair
  ne doit jamais toucher le disque. Un mot de passe perdu ne se
  retrouve pas : l'aide le dit.
* **Les objets incorporés.** Ils demandent que Sheet, Slides et Cardfile exposent leur calcul et leur dessin ; c'est un
  chantier de la suite autant que de Folio. On commence par Sheet (plage et graphique), le plus utile.
* **Deux écrivains sur un même carnet** (partage `/net`, clé USB passée d'un PC à l'autre) : verrou et lecture seule en
  v1 ; pas de fusion automatique.
* **L'import de OneNote** (question 5) : le format `.one` est documenté ([MS-ONESTORE]) mais long à lire ; mal fait,
  il perdrait des données en silence.

## 12. Questions à l'utilisateur

1. **Le nom de l'app.** Un mot anglais, comme `letters`, `sheet`, `slides`. *Recommandation : **Binder*** (le classeur
   à intercalaires de couleur, l'image même des sections ; `binder.app`, carnets en `.binder`). Autres : **Folio**
   (court, moins parlant), **Notebook** (le plus clair, mais trop proche de Notes et des carnets Jupyter de Python).
2. **La navigation : B (deux colonnes à gauche) ou A (onglets de sections en haut, comme OneNote 2016) ?**
   *Recommandation : B*, avec A en réglage (Affichage › Onglets de sections).
3. **La page dans Onyx Noir : sombre (elle suit le thème) ou blanche comme du papier (comme Letters) ?**
   *Recommandation : elle suit le thème*, avec « Thème de la page » pour forcer le papier clair par page ou partout.
4. **La page : surface libre (OneNote) ou document qui coule (Notion, Obsidian) ?** *Recommandation : surface libre*,
   avec l'alignement sur la grille ; montrée en colonne sur le Pi.
5. **Importer de OneNote : quoi ?** (a) rien en v1 ; (b) les exports de OneNote en **.docx** (une page par fichier,
   par le lecteur docx de Letters) et en **PDF** (impression de fichier) : réaliste, quelques jours ; (c) les fichiers
   **`.one` / `.onepkg`** eux-mêmes : format publié par Microsoft ([MS-ONESTORE], [MS-ONE]), un paquet `.onepkg`
   étant une archive CAB ; des lecteurs libres existent (à évaluer : licence, versions du format, OneNote 2016 contre
   OneDrive) ; plusieurs semaines, et des pertes probables (encre, mise en page). *Recommandation : (b) en v2, (c)
   seulement si l'utilisateur a de vrais carnets OneNote à reprendre.* Décision laissée à l'utilisateur.
6. **La protection.** Faut-il aussi protéger **une section entière**, comme OneNote ? *Recommandation : oui, mais
   après le passage* (étape 6) : elle touche la recherche, l'export, les versions et l'ouverture de la section. Et
   pour le passage : retenir le mot de passe pour la session (15 min, en mémoire seulement) ? *Recommandation :
   oui, jamais sur le disque* (KeyVault n'est pas utilisé pour ces mots de passe). Modifier le texte en clair dans le
   bloc sans retirer la protection ? *Recommandation : non en v1.*
7. **Les objets incorporés : incorporés par défaut, liés sur demande ?** *Recommandation : oui.* Et dans quel ordre ?
   *Recommandation : plage de Sheet et graphique d'abord, puis passage de Letters, fiche de Cardfile, diapositive de
   Slides.*
8. **Notes et Folio.** « Envoyer au carnet » **déplace** la note (elle va dans la corbeille de Notes) ou la
   **copie** ? *Recommandation : déplace, avec une case pour garder.* Et dans l'autre sens, « Envoyer vers Notes »
   (une page en texte simple, épinglable sur le bureau) ? *Recommandation : oui, plus tard.*
9. **L'emplacement par défaut** : `HOME:/carnets` ou `HOME:/documents/carnets` ? *Recommandation : `HOME:/carnets`*
   (un carnet n'est pas un document qu'on ouvre ailleurs ; Letters range ses fichiers dans `HOME:/documents`, son
   état dans `HOME:/letters`).
10. **Les équations** : dans quelle étape ? *Recommandation : après la version complète*, comme objet incorporé
    (saisie linéaire, Alt+=) ; c'est trop pour une première version.

## 12 bis. Réponses de l'utilisateur (29/11)

1. **Nom : Folio** (`folio.app`, carnets en `.folio`, format du presse-papiers `x-folio`). Ce n'est pas la
   recommandation (Binder) : c'est le choix de l'utilisateur.
2. **Navigation : B**, deux colonnes à gauche (carnets et sections, puis pages). A reste un réglage possible.
3. **Onyx Noir : la page est sombre.** Elle suit le thème du bureau. « Thème de la page » (menu Page) garde le choix du
   papier clair, comme dans les maquettes.
4. **Import de OneNote : à prévoir pour la compatibilité.** L'utilisateur n'a pas de carnet à reprendre. Le format des
   pages suit donc le vocabulaire du schéma XML de OneNote (§14), pour que l'import soit une traduction de noms. Les
   exports .docx et PDF de OneNote viennent en étape 5. Les fichiers `.one` et `.onepkg` viennent en étape 6, lus
   d'après [MS-ONESTORE] et [MS-ONE], avec le format CAB et LZX à ajouter à ArchiveKit.

5. **La page est une surface libre**, comme OneNote ; montrée en colonne sur le Pi.
6. **Protection** : le passage d'abord (étape 4), la **section entière ensuite** (étape 6). Le mot de passe d'un
   passage est **retenu 15 minutes, en mémoire seulement**, jamais sur le disque.
7. **Objets** : **incorporés par défaut, liés sur demande** ; Sheet et son graphique d'abord, puis Letters, Cardfile,
   Slides.
8. **Aucun lien entre Notes et Folio** : « ce sont deux finalités différentes », Notes sert aux post-its. Pas
   d'« Envoyer au carnet » ni d'« Envoyer vers Notes » ; le second état de l'écran m et l'encadré sur Notes du premier
   lancement sont abandonnés.
9. **Emplacement par défaut : `HOME:/documents/folio`** (pas `HOME:/carnets`, la recommandation) ; le dossier public est
   `PUBLIC:/documents/folio`.
10. **Équations : après la version complète**, comme objet incorporé.

**Maquettes validées par l'utilisateur le 29/11** (« les maquettes me conviennent »).

11. **Diagrammes (29/11, après la publication de folio 1.0.0)** : un **objet Diagramme** dans la page (formes avec
    texte, liens et flèches qui suivent les formes, enregistré en SVG dans le carnet, « Ouvrir » dans l'app de
    diagrammes ou dans Vector), **et une nouvelle app de bureautique** pour créer des diagrammes, organigrammes et
    schémas (boîtes, liens, flèches…). **Maquettes du designer d'abord**, à valider avant de coder ; **après le lot 4**
    de l'étape 2. Le moteur des diagrammes (modèle, connecteurs, dessin, SVG) sert aux deux : il va dans une
    bibliothèque commune, pas dans Folio. Le diagramme écrit en texte (façon Mermaid) et l'insertion d'un SVG ne sont
    pas retenus pour l'instant.

## 13. Étapes proposées

| Étape | Contenu | Effort |
|---|---|---|
| 0 | UIKit : listes réordonnables, menus riches et en grille, popover, ruban, bandeau, `WEV_DRAG_OVER`, `html` et copie sensible dans `clipd`, `UI_MOD_TOUCH`, `ui_open_url`, touches ; le moteur de texte de Letters en bibliothèque commune | M à L |
| 1 | **Première version utile** : stockage (dossier, une page par fichier, enregistrement auto, verrou), fenêtre B, carnets, sections, groupes, pages et sous-pages (créer, renommer, glisser), conteneurs, texte riche, styles, listes, indicateurs et Ctrl+1 à 9, URL reconnues et ouvertes dans Jet, couper-copier-coller (texte, riche, URL, image), Ctrl+F | L |
| 2 | Images, fichiers joints, tableaux, liens `[[ ]]`, recherche Ctrl+E (index), résumé des indicateurs, modèles, couleur et lignes de page, versions, corbeille, export PDF, impression, mode poche | L |
| 3 | Encre et dessin : stylos, surligneur, gomme, lasso, formes, règle, encre en forme, doigt sur le Pi | L |
| 3 bis | Diagrammes (question 11) : maquettes du designer, moteur commun, app de diagrammes, objet Diagramme dans Folio | L |
| 4 | Chiffrement d'un passage ; bouton de collage complet (cartes de lien, fichiers en pièces jointes ou images) | M |
| 5 | Audio ; impression de fichier (rendu par le Lecteur PDF) ; objets incorporés : plage de Sheet et graphique, puis Letters, Cardfile, Slides ; liés et mis à jour ; import des exports .docx et PDF de OneNote | L |
| 6 | Import des fichiers `.one` et `.onepkg` de OneNote (CAB et LZX dans ArchiveKit), protection d'une section, rétroliens, équations | M à L |

S : moins d'un jour, M : quelques jours, L : une à deux semaines.

## 14. Partie technique : stockage, moteur, chiffrement, objets incorporés

### Le stockage : un dossier par carnet

Comme dans OneNote, où un carnet est un dossier et une section un fichier `.one`. Ici, une section est un dossier, pour
que l'enregistrement automatique n'écrive que la page changée. ArchiveKit ne sait pas modifier une archive ZIP
existante, et réécrire une section pleine d'images à chaque frappe coûterait trop cher sur la carte du Pi.

```
HOME:/documents/folio/Travail.folio/      le carnet (Fichiers l'ouvre dans Folio)
    notebook.xml                          nom, couleur, sections et groupes de sections, dans l'ordre
    s<id>/section.xml                     les pages de la section : identifiant, niveau, titre
    s<id>/<id>.xml                        une page : titre, conteneurs, encre, objets
    s<id>/versions/<id>/<date>.xml        les versions d'une page (étape 2)
    media/<sha1>.<ext>                    images, fichiers joints, audio, partagés (étape 2)
    index/                                l'index de recherche (se refait, jamais indispensable)
    trash/                                la corbeille du carnet (pages et sections, 60 jours)
    .lock                                 tant qu'un Folio a le carnet ouvert
```

Les sections sont des dossiers nommés par leur identifiant, pas par leur nom : renommer une section ne déplace rien,
et un nom n'a pas à suivre les règles de FAT32 et d'exFAT. C'est ce qui est codé (`src/apps/folio/store.h`).

* **Une page est un fichier XML** lu et écrit par DocumentKit (`dk_xml_*`). Son vocabulaire suit celui du schéma XML
  publié de OneNote (`Page`, `Outline`, `OE` pour un paragraphe, `T`, `Image`, `InsertedFile`, `InkDrawing`, `Tag`,
  `Table`) : la conversion depuis ou vers OneNote restera une traduction de noms.
* **Écriture sûre** : chaque enregistrement écrit `pages/<id>.xml.tmp`, puis le renomme. Une panne de courant laisse
  l'ancienne page ou la nouvelle, jamais une page à moitié écrite. Enregistrement une seconde après la dernière
  frappe, comme Notes, et à la fermeture.
* **Les médias** sont nommés par leur empreinte SHA-1 : une image collée deux fois n'est stockée qu'une fois ; une
  version ancienne de la page garde ses images sans copie. Le ramasse-miettes passe à l'ouverture du carnet et ne
  supprime que ce qu'aucune page, version ni entrée de la corbeille ne cite.
* **Les identifiants** des pages, des conteneurs et des paragraphes sont stables : ce sont eux que visent les liens
  vers une page ou un paragraphe, et que suit un futur outil de synchronisation.
* **Les versions** : une copie de la page quand on la quitte après plus de 5 minutes de changements, et au plus une
  par heure. Elles sont gardées 30 jours, avec une limite de taille par carnet.
* **La corbeille** garde une page ou une section supprimée 60 jours, avec son chemin d'origine.
* **Plusieurs fenêtres, une seule app** : un carnet n'est ouvert que par un seul processus (un verrou dans le dossier).
  Un second lancement passe la demande à la fenêtre déjà ouverte, sans ouvrir de second processus.

### Le texte riche : le moteur de Letters

Le §10 propose de sortir le moteur dans une bibliothèque commune. La première marche est plus petite et ne ferme pas
cette porte.

Les paragraphes, leurs formats de caractère et de paragraphe, les listes, les tableaux, la coupure des lignes et
l'annulation existent dans Letters (`doc.h`, `layout.h`, `edit.h`, 3 000 lignes), comme Letters reprend déjà
`../cardfile/model.h` et `../slides/jpeg.c`. Un conteneur de notes est un « récit » de Letters (comme son en-tête et
son pied de page), mis en page à sa largeur, sans pagination. Il faut deux changements dans Letters :

* `layout.h` travaille sur un document global (`static Layout L`, `L.d`) : passer le document en argument, ou le
  changer avant chaque conteneur. Le plus sûr est de le changer avant chaque conteneur : c'est une petite modification, et
  Letters ne change pas de comportement. Ses tests de bout en bout le vérifient.
* La pagination (`paginate`) et les en-têtes ne servent pas : le carnet n'appelle que `layout_para`.

Ce qui n'est pas dans Letters : les indicateurs (une marque par paragraphe, dessinée dans la marge du conteneur), le
plan repliable (les niveaux d'un paragraphe se replient), les liens `[[page]]`, les URL reconnues en tapant.

Écrire un nouveau moteur prendrait plus de temps et donnerait deux comportements différents du texte dans la même
suite. Le risque, c'est le couplage avec Letters : un changement de Letters peut casser le carnet. Les deux apps se
construisent ensemble (`tools/office/build.sh`), donc la casse se voit tout de suite.

### Le reste, repris de la suite

| Besoin | Repris de | Remarque |
|---|---|---|
| JPEG | `../slides/jpeg.c` (stb_image) | comme Letters |
| PNG écrit, PDF | `png_encode` de Slides, `pdfwrite.h` de Letters | export PDF d'une page, d'une section ; texte sélectionnable comme dans Letters |
| Formes et encre lissée | `VPath` de `slides/render.h` (couverture à aire signée), `ui_vp_line` | un trait = une suite de points en 1/16 px, lissée à l'affichage |
| Impression | PrinterKit (`docs/IMPRESSION.md`) | |
| Audio | AudioKit, `ak_enc_*` comme Recorder (WAV, MP3, Opus) | Opus par défaut : petit, lisible partout |
| « Impression » d'un PDF | MuPDF de l'app PDF, dans un processus à part | MuPDF est sous AGPL : le carnet ne le lie pas. Il lance l'app PDF avec une option à ajouter (`pdf --render <fichier> <dossier>`), qui écrit une image PNG par page |
| Exports DOCX | `docx.h` de Letters | une page devient un document Letters |

### La recherche

* À l'ouverture d'un carnet, un fil (`std::thread`) lit les pages et garde leur texte brut en mémoire. Un carnet de
  2 000 pages représente environ 10 Mo de texte, et le parcourir prend moins de 50 ms sur le Pi.
* `index/` garde ce texte, par page, avec la date de la page. À l'ouverture, seules les pages plus récentes que leur
  entrée sont relues.
* Recherche sans casse ni accents (« reunion » trouve « Réunion »), par mots, guillemets pour une expression exacte.
  Le texte des images (OCR) n'est pas prévu.

### Importer de OneNote

* **Le format `.one`** est décrit par Microsoft dans ses spécifications ouvertes ([MS-ONESTORE] pour le magasin de
  révisions, [MS-ONE] pour le contenu), sous l'Open Specifications Promise. Un lecteur se réécrit d'après la
  spécification, comme les émulateurs de Korin. C'est un gros travail : plusieurs milliers de lignes, et des fichiers
  de test à trouver.
* **`.onepkg`** (un carnet exporté) est une archive CAB : il faut ajouter à ArchiveKit le format CAB et les
  compressions MSZIP (deflate, déjà là) et LZX (à écrire).
* **Chemin court** : OneNote sait exporter une page ou une section en `.docx`. Letters sait déjà lire ce format. Une
  importation DOCX donne le texte, les images et les tableaux, mais pas la disposition libre ni l'encre.
* Proposition : DOCX dès la version 1, `.one` et `.onepkg` plus tard, à la demande de l'utilisateur.

### Construire

`src/apps/<nom>/`, en C++ comme le reste de la suite, ajouté à la liste de `tools/office/build.sh` et au paquet
de la bureautique (`tools/pkg/versions.ini`). Les dossiers `../letters` et `../slides` doivent rester voisins, ce qui est déjà le cas sur la carte.

### Le presse-papiers : tout se copie, tout se colle

`clipd` garde déjà plusieurs représentations par copie (`ui_clip_put` / `ui_clip_take`) et connaît les formats
`text`, `image`, `files`, `files-cut`, `url`, `rtf` et `x-<app>`. Aujourd'hui, Sheet, Slides et Letters ne copient
que du texte brut (`ui_clip_set`). Le carnet en a besoin dans les deux sens :

| Copié depuis | Formats mis dans la copie | Collé dans le carnet |
|---|---|---|
| le carnet | `x-folio` (le XML des objets : texte riche, encre, tableaux, objets incorporés), `rtf`, `text`, `image` (si c'est un seul dessin ou une seule image) | à l'identique |
| Letters | **à ajouter** : `rtf` (Letters sait déjà écrire du RTF), `text` | texte riche |
| Sheet | **à ajouter** : `x-sheet` (la plage : valeurs, formules, formats, largeurs), `text` (séparé par des tabulations), `image` (l'aperçu) | un morceau de Sheet incorporé ; Ctrl+Maj+V : un tableau du carnet (valeurs seules) |
| Slides | **à ajouter** : `x-slides` (la diapositive), `image` | une diapositive incorporée, ou son image |
| Fichiers | `files` | une pièce jointe par fichier (une image : l'image elle-même, ou une pièce jointe si on préfère) |
| Jet, Mail | `url`, `text` | un lien cliquable, qui s'ouvre dans Jet |
| une capture d'écran | `image` | une image |

L'ordre de préférence au collage est `x-folio`, `x-sheet`, `x-slides`, `rtf`, `files`, `image`, `url`, `text`.
Ctrl+Maj+V ne prend que `text`. Une adresse reconnue dans du texte collé devient un lien.

### Le texte chiffré (« Sécuriser »)

**Codé le 29/11** (`src/apps/folio/secure.h`, détail et limites dans son README) : passage en texte simple, AAD = son
identifiant (un passage recopié ailleurs se lit encore), mot de passe retenu 15 minutes en mémoire.

Une portion de texte (quelques caractères ou plusieurs paragraphes) remplacée par un objet chiffré :

* **Clé** : Argon2id (RFC 9106) du mot de passe, avec un sel de 16 octets propre à chaque portion. Les réglages sont
  écrits avec la portion : 64 Mio et 3 passes, comme le coffre, ou 19 Mio et 2 passes sur le Pi s'il est trop lent.
  C'est à mesurer.
* **Chiffrement** : AES-256-GCM, avec un nonce de 12 octets au hasard (`getrandom`) et l'identifiant de la page et de
  la portion en données associées. Une portion recopiée ailleurs se lit encore, mais une portion modifiée est
  refusée.
* **Contenu chiffré** : le XML du texte riche de la portion, avec sa mise en forme. Le fichier de la page ne garde
  que `<Secure id salt nonce kdf="argon2id:65536:3:1">…base64…</Secure>` et rien en clair. Ni l'index de recherche,
  ni les versions, ni les exports n'ont le texte en clair.
* **Bibliothèque** : OpenSSL 3.5.9 (`EVP_aes_256_gcm`, `EVP_KDF` « ARGON2ID »), comme le coffre (`src/svc/keyvault`) et
  comme Mail. Le carnet se construit donc sur le PC (`tools/office/build.sh`), pas avec `pibuild`, comme Mail.
* **Les copies d'avant** : sécuriser un passage efface aussi le texte en clair des versions de la page, de la
  corbeille, de l'index et de la pile d'annulation, et le dit (« 3 anciennes versions contenaient ce texte : elles
  sont effacées »).
* **Mémoire** : le texte déchiffré n'existe que pendant l'affichage. Il est effacé (`explicit_bzero`) au remasquage,
  qui a lieu au bout d'un délai, en quittant la page ou en réduisant la fenêtre. Le mot de passe n'est jamais gardé,
  sauf si l'utilisateur coche « Retenir jusqu'à la fermeture du carnet ».
* **Mot de passe oublié** : rien ne permet de relire la portion, et l'app le dit au moment de sécuriser. Plus tard, sur
  le PC, une clé de secours pourrait être rangée dans le coffre (`kv_set`). Le Pi n'a pas de coffre.
* **Sections protégées** (comme OneNote) : le même mécanisme appliqué à tout le dossier de la section, plus tard.

### Les morceaux de documents incorporés

**Codé le 29/11 pour Sheet** (`src/apps/folio/sheetobj.h`, détail dans son README) : `embed/<id>.xlsx` dans le carnet,
`x-sheet` = un `.xlsx` de la plage ; pas encore les graphiques ni les morceaux liés.

Un objet incorporé est un petit document entier, rangé dans `media/` (un `.xlsx` d'une plage, un `.pptx` d'une
diapositive, un `.rtf`), avec une image de son dernier rendu. Il a deux états :

* **incorporé** (par défaut) : le morceau vit dans le carnet. Le modifier ne change aucun fichier ;
* **lié** : le morceau garde aussi le chemin du fichier d'origine et la plage (`Budget.xlsx`, `Feuil1!A1:D12`). À
  l'ouverture de la page, si le fichier a changé (date et empreinte), un bandeau propose « Mettre à jour ». La
  mise à jour n'est jamais automatique : un fichier déplacé ou modifié ne doit pas changer les notes sans le dire.

Le rendu et l'édition sur place viennent du moteur de l'app d'origine, inclus comme Letters inclut Cardfile :

* **Sheet** : `book.h`, `formula.h`, `eval.h`, `funcs.h` calculent la plage ; le carnet la dessine en grille.
  On peut modifier une cellule sur place, et la plage se recalcule. Le reste (graphiques, mises en forme
  conditionnelles, insertion de lignes) passe par « Ouvrir dans Sheet ». Sheet écrit alors le morceau, et le carnet
  le relit au retour.
* **Slides** : `render.h` dessine la diapositive. Pas d'édition sur place : « Ouvrir dans Slides ».
* **Letters** : un passage collé devient du texte riche du carnet, pas un objet. C'est le même moteur.
* **Un graphique de Sheet** : un objet Sheet qui ne montre que son graphique.

Avant le carnet, Sheet et Slides doivent apprendre à ouvrir un fichier temporaire et à le rendre (une option de
lancement `--embed <fichier>`, qui n'enregistre que dans ce fichier).

[MS-ONESTORE]: https://learn.microsoft.com/openspecs/office_file_formats/ms-onestore
[MS-ONE]: https://learn.microsoft.com/openspecs/office_file_formats/ms-one
