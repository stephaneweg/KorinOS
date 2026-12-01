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
| `source.h` | la source d'un formulaire ou d'un état (une table, une requête de sélection : son SQL, ses paramètres, ses colonnes et leur genre), sans UIKit ; une valeur montrée comme dans l'app (euros, dates) |
| `reportrun.h` | les données d'un état pour sa mise en page (`src/lib/dbforms/dbreports.h`) : les enregistrements lus une fois, triés par les groupes puis les tris ; un champ comme la feuille le montre, une expression par SQLite (préparée une fois) ; `Somme`, `Moyenne`, `Compte`, `Min`, `Max` sur les enregistrements du groupe (ou de tout l'état) ; `[Page]`, `[Pages]` ; sans UIKit |
| `report.h` | l'aperçu d'un état (écran i) : la page sur papier blanc, page par page, zoom ; Exporter en PDF (l'écrivain de Letters, DejaVu incorporée) et Imprimer (PrinterKit), la même mesure que la mise en page ; « État rapide » (`quick_report`) |
| `rdesigner.h` | le concepteur d'état (écran h) : les bandes d'Access et leur barre, les contrôles en points (pas de 1 mm), un champ ajouté d'un clic (sa zone dans la bande, son étiquette dans l'en-tête de page), tirer, le coin, le pied d'une bande, propriétés, Regrouper/trier, Page |
| `main.cpp` | la fenêtre : accueil et modèles (Base vide, Contacts, Ventes), volet de navigation (tables, vues, requêtes), onglets, schéma en lecture (écran d), import et export CSV et XLSX, exécution des requêtes (paramètres demandés, nombre de lignes annoncé), menus |

## Construire

Dans WSL, depuis la racine du dépôt : `sh tools/dbkit/build.sh` (DBKit), puis `sh tools/pc/apps.sh base`.

## État (01/12/2026, étape 7 faite : les états)

Étape 7, **les états** (§6.3 de l'étude ; écrans h et i du design). Le modèle, son JSON (`korin_objects`, genre
`report`) et la mise en page sont dans `src/lib/dbforms/dbreports.h`, sans UIKit ni DBKit : les bandes d'Access
(en-tête et pied d'état, de page, de groupe, détail), des **positions en points** (décision du 01/12), deux passes
(`[Pages]`), « peut grandir », masquer les doublons, l'en-tête de groupe jamais seul en bas d'une page, une bande trop
haute placée quand même. Les agrégats d'un état (`=Somme([Quantité]*[Prix])`) portent sur les enregistrements du
groupe, ou de tout l'état dans son en-tête et son pied, aucun dans les bandes de page (comme Access) : un crochet du
traducteur (`ExprEnv::aggregate`) laisse l'app calculer l'expression d'un enregistrement et l'additionner.

Création > État (un nom, une table ou une requête, Liste ou Vide) ouvre le concepteur ; État rapide fait l'état en
liste tout de suite (ses champs en colonnes, paysage au-delà de 7, un total sous chaque montant, le nombre
d'enregistrements, « Page n sur N »). La source : une table, une vue (lue comme une requête) ou une requête de
sélection. L'aperçu montre la page sur papier blanc quel que soit le thème ; un état rouvert (ou F5) relit ses
données ; Exporter en PDF ; Imprimer. Fermer la base efface ce que l'aperçu en gardait (ses instructions préparées
d'abord). Le modèle Ventes a la requête Lignes vendues et l'état Ventes par client (regroupé par client, trié
par date, montant par ligne, total par client, total général).

Vérifié : sur l'hôte, le moteur avec des données factices (page vide, 100 enregistrements en 15 groupes sur 4 pages
numérotées, pas d'en-tête de groupe seul, rien sous le pied de page, bande plus haute qu'une page, texte qui grandit,
doublons masqués puis remis à zéro, JSON relu à l'identique) et avec SQLite (`reportrun.h` : requête SQL, genre
« argent » gardé, montants, totaux par client et général, `Compte(*)`, `Moyenne`, filtre, expression refusée en
`#Erreur`, 123 enregistrements sur 4 pages) ; sous QEMU PC : Ventes par client dans l'aperçu (regroupé, euros,
totaux, « Page 1 sur 1 »), Exporter en PDF (le fichier sorti de l'image : PDF 1.7, une page, deux polices
incorporées), le concepteur (bandes, un contrôle tiré : sa bande s'allonge, enregistré, l'aperçu le suit), État rapide
sur Produits, le zoom Largeur, l'état rouvert après une quantité changée dans la feuille (total général 385,50 €
puis 652,50 €) ; une vue comme source (sur l'hôte).

Pas essayé : l'impression (pas d'imprimante sous QEMU), le rendu du PDF à l'œil (sa structure seulement), un état de
plusieurs pages dans l'app (sur l'hôte seulement), les dialogues Regrouper/trier, Page et les propriétés sous QEMU, le
Pi. Pas fait : les intervalles de groupe (par lettre, par mois), les sous-états, l'image, les couleurs par contrôle
dans le concepteur, `Format(…;"Monétaire")` avec l'espace des milliers (un `Somme` seul l'a), le texte d'un lien
(un état montre son numéro, la feuille de données son nom). Le rendu web des états
(HTML, PDF, CSV) va avec `baseweb` (étape 6) : les pages (`bf::RPage`) sont prêtes pour lui, avec une mesure des textes
tirée des largeurs de la police (sans UIKit), dont dépendra la pagination du PDF du web.

### Étape 4 finie (même jour)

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
