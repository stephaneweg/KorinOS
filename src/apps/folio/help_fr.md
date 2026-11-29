# Folio

Folio garde vos notes dans des **carnets**. Un carnet a des **sections** (des onglets de couleur, rangés au besoin dans
des groupes), une section a des **pages**, et une page peut avoir des sous-pages.

## Écrire

* Cliquez n'importe où sur la page : un **conteneur de notes** apparaît là, et vous écrivez. Un conteneur vide disparaît
  quand vous le quittez.
* Glissez la barre du haut d'un conteneur pour le déplacer, sa poignée de droite pour changer sa largeur.
* Le titre de la page est en haut ; Entrée passe au premier conteneur.
* « * » ou « - » suivi d'une espace en début de ligne commence une liste à puces ; « 1. » une liste numérotée.

## Les indicateurs

Ctrl+1 À faire, Ctrl+2 Important, Ctrl+3 Question, Ctrl+4 À retenir, Ctrl+5 Définition, Ctrl+6 Idée, Ctrl+7 Contact,
Ctrl+8 Adresse, Ctrl+9 Téléphone ; Ctrl+0 les retire. Un clic sur la case d'une tâche la coche.

## Les raccourcis

| Touches | Action |
|---|---|
| Ctrl+N | Nouvelle page |
| Ctrl+T | Nouvelle section |
| Ctrl+E | Rechercher dans tous les carnets |
| Ctrl+B, Ctrl+I, Ctrl+U | Gras, italique, souligné |
| Ctrl+Alt+1, 2, 3 | Titre 1, 2, 3 ; Ctrl+Maj+N : Normal |
| Ctrl+., Ctrl+/ | Liste à puces, liste numérotée |
| Tab, Maj+Tab | Retrait |
| Ctrl+Maj+V | Coller sans mise en forme |
| Ctrl+Maj+L | Sécuriser le texte choisi |
| Ctrl+Maj+S | Résumé des indicateurs |
| Ctrl+Maj+E | Exporter en PDF (la page, la section ou le carnet) |
| Ctrl+P | Imprimer |
| Ctrl+Alt+T | Insérer un tableau dans le texte |

## Les tableaux

Insertion › Tableau… (Ctrl+Alt+T) pose un tableau dans le conteneur, au curseur. Tab passe à la cellule suivante (dans
la dernière, il ajoute une ligne), Maj+Tab revient ; les flèches passent d'une cellule à l'autre. Le clic droit dans un
tableau donne son menu : lignes, colonnes, fusion, bordures, ombrage. (Le « Tableau calculé » est autre chose : un
morceau de classeur, avec ses formules.)

## Les modèles

Insertion › Modèles de page… crée une page à partir d'un modèle : compte rendu de réunion, suivi de projet, liste de
tâches, journal, papiers lignés ou quadrillés… Cochez « Modèle par défaut de la section » pour que les nouvelles pages
de la section le reprennent. Page › Enregistrer comme modèle… garde le texte de la page affichée dans « Mes modèles ».

## Exporter et imprimer

Le PDF garde le texte (on peut le chercher et le copier) et les liens. Une page plus longue qu'une feuille A4 est
coupée entre deux lignes ; « Une longue page pour chaque page » la garde d'un seul tenant. Les passages sécurisés
sortent toujours masqués.

## Sur le Pi (écran étroit)

La page montre ses conteneurs l'un sous l'autre, sans les déplacer (sur un grand écran, ils retrouvent leur place). ☰
ouvre les sections et les pages ; il se referme quand vous choisissez une page. « … » au bout du ruban donne les outils
qui n'y tiennent pas.

## Les fichiers

Un carnet est un dossier « Nom.folio », dans `HOME:/documents/folio` par défaut. Chaque page s'enregistre seule, une
seconde après la dernière frappe. Ne modifiez pas le dossier à la main.
