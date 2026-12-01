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
| `form.h` | le formulaire en service (écran g, étape 4) : l'arbre de `src/lib/dbforms` mis en page à la largeur de la fenêtre, de vrais widgets d'UIKit sur ses rectangles (faits dans l'ordre de tabulation), les étiquettes dessinées dessous ; navigation, enregistrement en quittant l'enregistrement, bandeau rouge, sous-formulaires, formulaire double ; source table ou requête (`form_source`, en lecture) ; contrôles calculés (`calc_translate`, `recalc`) ; « Formulaire rapide » (`quick_form`) |
| `fdesigner.h` | le concepteur de formulaire à la LightSwitch (écran f, état 2) : données à gauche, arbre au centre (pastilles Lignes, Colonnes, Zone de texte, Liste déroulante, Case, Grille, Bouton, Calcul), aperçu à droite (à l'échelle, ou « Téléphone » à 400 px), propriétés par double-clic (source ou expression, rang de tabulation, trois actions par bouton) |
| `main.cpp` | la fenêtre : accueil et modèles (Base vide, Contacts, Ventes), volet de navigation (tables, vues, requêtes), onglets, schéma en lecture (écran d), import et export CSV et XLSX, exécution des requêtes (paramètres demandés, nombre de lignes annoncé), menus |

## Construire

Dans WSL, depuis la racine du dépôt : `sh tools/dbkit/build.sh` (DBKit), puis `sh tools/pc/apps.sh base`.

## État (01/12/2026, étape 4 finie)

Fin de l'étape 4. **Contrôles calculés** (§6.4 de l'étude) : « + Calcul » dans le concepteur, ou une source qui
commence par `=` : `=[Prix]*[Quantité]`, `=VraiFaux([Payée];"Oui";"Non")`, `=Format([Date];"jjjj j mmmm aaaa")`,
`=Somme([Lignes de commande].[Quantité])` (les lignes du sous-formulaire de cet enregistrement ; sans table : les
enregistrements du formulaire). `src/lib/dbforms/dbforms.h` (`translate`) traduit en SQL : un champ devient un
paramètre lié (la valeur montrée, tapée : le calcul suit la saisie), un montant est en euros, les fonctions d'Access
en français et en anglais (`VraiFaux`/`IIf`, `Nz`, `Date`, `Maintenant`, `Année`, `Mois`, `Jour`, `JourSem`,
`Gauche`, `Droite`, `ExtracChaîne`, `NbCar`, `Majuscule`, `Minuscule`, `SupprEspace`, `Arrondi`, `Ent`, `Abs`,
`Format`, `DiffDate`, `Somme`, `Moyenne`, `Compte`, `Min`, `Max`), `Et Ou Pas Mod Comme Entre Est Null`, `&` (après le calcul, comme dans Access : `"Total : " & [Prix]*[Quantité]`), `#jj/mm/aaaa#`,
la façon française (`;`, `1,5`) ou anglaise (`,`, `1.5`). Une expression qui ne se traduit pas, ou que SQLite refuse,
est en rouge dans l'arbre avec son message ; en service, `#Erreur`. **Formulaire sur une requête** de sélection : en
lecture, ses paramètres demandés à l'ouverture, ses enregistrements dans son ordre (Nouveau formulaire propose les
tables puis « Requête : … »). **Ordre de tabulation** : l'ordre de l'arbre, ou un rang (propriété) ; les widgets
sont faits dans cet ordre (UIKit suit leur ordre de création), Tab sort d'un texte long. **Trois actions par
bouton** dans le concepteur. **Feuilles de données** : un lien montre le texte de l'enregistrement lié (jusqu'à 5000)
et se choisit dans un menu (jusqu'à 40 ; au-delà, son texte ou son numéro tapé). Le modèle Ventes a maintenant le
formulaire Commande (Articles, Le : calculés) et la requête Commandes à encaisser.

Vérifié : les expressions sur l'hôte avec SQLite (`dbforms.h` et DBKit compilés pour Linux, ASan : 39 calculs et 13
refus) ; sous QEMU PC : Commande (Articles 3, « samedi 14 novembre 2026 »), le calcul refait pendant la saisie d'une
date et après une quantité changée dans le sous-formulaire, la navigation ; un formulaire Liste et détails sur la
requête (lecture seule) ; « + Calcul » refusé en rouge puis `=Mois([Date]) * 10` ; un bouton Suivant puis Montrer un
message ; un bouton Ouvrir un formulaire ; Tab de Date à Payée ; le modèle Grille modifiable et le menu d'un lien.
Pas essayé : le défilement d'un long formulaire, une requête à paramètres comme source (le dialogue est celui des
requêtes), le Pi. Reste hors de l'étape : Exécuter une requête action depuis un bouton (elle s'ouvre comme depuis le
volet), le tri d'une feuille par le texte d'un lien (par son numéro).

### Étape 4, première partie (même jour)

Étape 4, **les formulaires** (première partie). Le modèle, son JSON (`korin_objects`, genre `form`) et la mise en
page sont dans `src/lib/dbforms/dbforms.h`, sans UIKit : `baseweb` (étape 6) écrira le même arbre en HTML. Pas de
position libre (décision du 01/12) : des groupes en lignes ou en colonnes (repassées en lignes quand la largeur
manque), des champs, des textes, des boutons, des sous-formulaires.

Création > Nouveau formulaire (un nom, une table, un modèle : Fiche, Grille modifiable, Liste et détails) ouvre le
concepteur ; Formulaire rapide en fait un tout de suite depuis la table choisie (ses champs en deux colonnes, un
sous-formulaire par table qui la désigne). Les modèles Contacts et Ventes ont maintenant un formulaire (Fiche contact
en liste et détails, Fiche client). En service : ⇤ ◀ n sur N ▶ ⇥, Nouveau, Enregistrer (Maj+Entrée), Supprimer ;
l'enregistrement s'écrit quand on le quitte ; une valeur refusée revient dans un bandeau rouge avec le message du
champ, Échap rend l'ancienne valeur. Un lien vers une table est une liste déroulante de ses enregistrements (le
premier champ texte), une liste de choix ses textes.

Vérifié : `dbforms.h` sur l'hôte (JSON relu à l'identique, échappements, mise en page à 1100, 400 et 280 px) ; sous
QEMU PC : Fiche client (deux colonnes, case, commandes du client), navigation, modification écrite puis relue, Nom
vidé refusé (bandeau, champs décalés dessous), Échap, concepteur (arbre, aperçu réduit et Téléphone, bouton ajouté,
enregistré, en service), Formulaire rapide sur Produits, Liste et détails sur Commandes (la liste fait suivre la fiche,
le client en liste déroulante, ses lignes en sous-formulaire), Ctrl+S, passage en création et retour sans perdre la
saisie, une commande ajoutée par la ligne `*` du sous-formulaire (rattachée au client, relue après navigation).
Seuls les champs changés sont écrits (une valeur montrée qui ne revient pas exactement, une date-heure et ses
secondes, n'est pas réécrite) ; une liste obligatoire commence par « (choisir) ».

Reste de l'étape 4 : contrôles calculés (`=[Prix]*[Quantité]`, §6.4 de l'étude), formulaire sur une requête (en
lecture), ordre de tabulation, plusieurs actions par bouton dans le concepteur, le texte des liens dans les grilles
(elles montrent le numéro). Pas essayé sous QEMU : le modèle Grille modifiable, les actions « ouvrir un formulaire »
et « exécuter une requête », le défilement d'un long formulaire.

### Étape 3 (même jour)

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
