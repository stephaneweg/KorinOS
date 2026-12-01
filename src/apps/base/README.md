# Base

La base de données de la bureautique, comme Access (docs/DESIGN-BASE-DE-DONNEES.md ; étude technique
docs/etude/BASE-DE-DONNEES.md). Une base est un fichier SQLite (`.base.db`, dans `HOME:/documents/base`), ouvert par
DBKit (`src/lib/dbkit`, bibliothèque statique avec SQLite). C++ sur l'UIKit de l'OS, le PC d'abord.

## Fichiers

| Fichier | Contenu |
|---|---|
| `model.h` | le modèle : genres de champs (§4.3 de l'étude), lecture d'une table (colonnes, clés étrangères, contraintes `ck_<champ>`, `korin_fields`), écriture (`CREATE TABLE` `STRICT`, `ALTER TABLE ADD COLUMN`, ou reconstruction en douze étapes), valeurs montrées et tapées (euros, dates jj/mm/aaaa, oui/non) |
| `ui.h` | UIKit, jetons du thème, traduction, aides de dessin, la base ouverte, dialogues |
| `grid.h` | la feuille de données (écran b) : grille dessinée dans une `ui_view`, lue par pages, champ de saisie posé sur la cellule, ligne `*`, tri par l'en-tête |
| `designer.h` | le concepteur de table à la LightSwitch (écran c) : la table au centre, ses tables liées autour, les propriétés à droite ; la relation dite en phrases |
| `query.h` | le modèle des requêtes (étape 3) : grille, variante simple ou SQL ; sélection, mise à jour, suppression ; totaux ; critères d'Access (`Entre … Et …`, `Comme "D*"`, `Dans (…)`, `Est Null`, `Pas`, en français et en anglais) traduits en SQL ; paramètres `[Nom]` devenus `?N` avec leur genre ; JSON dans `korin_objects` |
| `qdesigner.h` | le concepteur de requête : bandeau Création, SQL, Résultats ; tables posées et jointures tirées, grille d'Access (Champ, Table, Opération, Tri, Afficher, Critères, Ou, Mise à jour) ; la variante simple en puces ; le SQL en lecture ou modifiable |
| `main.cpp` | la fenêtre : accueil et modèles (Base vide, Contacts, Ventes), volet de navigation (tables, vues, requêtes), onglets, schéma en lecture (écran d), import et export CSV et XLSX, exécution des requêtes (paramètres demandés, nombre de lignes annoncé), menus |

## Construire

Dans WSL, depuis la racine du dépôt : `sh tools/dbkit/build.sh` (DBKit), puis `sh tools/pc/apps.sh base`.

## État (01/12/2026, étape 3 faite)

Étape 3, **les requêtes** : Création > Nouvelle requête (ou le menu), un nom, puis Grille, Simple ou SQL. Exécuter
(F5) demande les paramètres (une date mal écrite redemande), montre les résultats dans la feuille (en lecture) ;
l'onglet SQL montre ce que la grille fabrique (« Modifier en SQL » le reprend, les `?N` devenus `:noms`) ; Ctrl+S
enregistre dans `korin_objects` ; « Enregistrer comme vue » crée une vue SQLite (sans paramètres) que les autres
outils voient. Une requête de mise à jour ou de suppression annonce d'abord le nombre de lignes touchées.

Vérifié : le modèle sur l'hôte (jointure, critères et Ou, deux paramètres de date, totaux avec HAVING et Où, Comme,
Dans, Pas, Est Null, expression nommée, variante simple avec paramètre facultatif, mise à jour et suppression, SQL
écrit et ses paramètres, JSON relu à l'identique) ; sous QEMU PC : grille Clients + Commandes (jointure venue de la
clé étrangère), `Entre [Du] Et [Au]`, dialogue des paramètres, résultats, onglet SQL, Ctrl+S ; variante simple ; SQL
avec `:ville`.

Reste de l'étape 3 : l'analyse croisée, l'analyseur du SQL vers la grille. Pas essayé sous QEMU : mise à jour et
suppression (essayées sur l'hôte), totaux dans l'app, « Enregistrer comme vue ».

### Fin de l'étape 2

Ajouté le 01/12 (fin de l'étape 2) : **listes de choix** (« valeur = texte affiché », une contrainte `IN` de la base,
les textes dans `korin_fields` ; un menu dans la feuille), **index** par champ (Indexé : non, oui, sans doublons :
`ix_<table>_<champ>`), **filtre** par colonne (▾ de l'en-tête ou clic droit : trier, égal à, différent de, contient,
vide, pas vide, effacer), **import XLSX** (la première feuille d'un classeur : chaînes partagées, nombres, texte en
ligne ; ArchiveKit et DocumentKit). Les contraintes s'écrivent en morceaux « (a) AND (b) » pour être relues
(`check_parts`).

Vérifié en plus : le modèle sur l'hôte (DBKit et SQLite pour Linux, AddressSanitizer : liste relue avec apostrophes et
refusée hors liste, « Valide si » composé, index unique, reconstruction qui garde liste et index d'un champ renommé,
`ALTER TABLE` pour un ajout) ; sous QEMU PC : import d'un CSV et d'un XLSX par le dialogue de fichiers, liste de
choix créée, enregistrée et choisie dans la feuille, filtre en **Onyx Noir**.

Reste hors de l'étape 2 : la grille dans UIKit (`ui_grid`), les dates d'Excel (des nombres de série : importées
comme nombres), le Pi.

### Première version (même jour)

Fait : accueil, modèles, ouverture, récents ; tables et vues dans le volet ; feuille de données (saisie, nouvel
enregistrement, suppression, tri, valeurs refusées par la base avec le message du champ) ; concepteur (champs, types,
obligatoire, taille, valeur par défaut, « Valide si » à la manière d'Access, message, légende, lien vers une table et
comportement à la suppression, ajout et retrait de champs, renommer la table, enregistrement avec reconstruction
annoncée) ; relation entre deux tables dite en phrases ; schéma en lecture ; import CSV (types devinés) et export CSV.

Vérifié sous QEMU PC (q35, bureau Givre) : accueil, base Ventes depuis son modèle, feuille de données (modification,
ajout par la ligne `*`, refus d'un prix négatif avec le message du champ), concepteur de Commandes (tables liées,
propriétés, ajout d'un champ, enregistrement), dialogue des relations, schéma.

Pas essayé (encore aujourd'hui) : l'export CSV, une très grande table, le Pi. Requêtes, formulaires, états et le
web viennent aux étapes suivantes.
