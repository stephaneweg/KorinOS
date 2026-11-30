# La base de données de Korin : étude de design

Étude du 30/11/2026, pour la ligne **Base de données** de [BUREAUTIQUE.md](BUREAUTIQUE.md) (« À venir », demandée le
19/11) : une app de bureautique de la classe de **Microsoft Access**, native pour Korin (C++ sur l'UIKit de l'OS), Pi
et PC, dont chaque base est **un fichier SQLite**. Elle sait créer des **tables**, des **vues**, des **requêtes**, des
**formulaires** et des **états** ; et, demande du 30/11, elle sait **exposer** un formulaire ou un état sur le serveur
web de Korin (`site/Forms/<nom>`, `site/Reports/<nom>`), seulement ceux qui sont cochés, pour les visiteurs que la
**connexion Korin** autorise.

La partie technique (DBKit, verrous de fichiers, format, moteur des formulaires et des états, gestionnaires de webd,
connexion) est dans [etude/BASE-DE-DONNEES.md](etude/BASE-DE-DONNEES.md). Elle suit la forme de
[DESIGN-DIAGRAMMES.md](DESIGN-DIAGRAMMES.md). Le nom de l'app est **Base** (`base.app`, choix de l'utilisateur du 30/11, §12 bis). **Rien n'est validé** : l'étude et les maquettes attendent la réponse de l'utilisateur.

**Maquettes** : [maquettes/base/maquettes.html](maquettes/base/maquettes.html) (un seul fichier, sans ressource
externe ; à ouvrir dans un navigateur). Treize écrans, de **a** à **m**, vingt-six états en tout ; 1920 × 1080, sauf le Pi
(800 × 600) ; un sélecteur d'écran (flèches gauche et droite), un bouton *État* (Espace), Givre / Onyx Noir / Auto,
*Taille réelle* ou *ajustée*, et un bouton qui montre la zone `FRAME_CAP_W`. Une base d'exemple, **Atelier Lumen**
(une boutique de luminaires : clients, commandes, produits), sert dans tous les écrans.

**Niveau de preuve.** HTML aux pixels réels ; couleurs de l'interface par des variables CSS nommées comme les jetons, aux
valeurs de `uk_theme.c` (`uk_jet_givre`, `uk_jet_noir`, `uk_jet_more`), et quelques mélanges calculés comme le ferait
l'app (`ui_mix`) ; géométrie de Givre calme (texte 14, petit 13, ligne 30, contrôle 32, menu 28 ; 36 en densité
tactile) ; polices DejaVu. Chaque écran a été regardé à l'œil dans les deux thèmes (pas chaque état dans les deux) ; contrairement à l'étude de Diagram, **pas
de vérification par script** (contraste, débordements, zone `FRAME_CAP_W`) : à faire si les maquettes sont retenues.
Les glyphes sont dessinés pour l'étude ; les vrais viendront de `tools/icons`.

## 1. Les principes

1. **Les données d'abord.** La feuille de données est l'écran qu'on voit le plus : une grille qui se tape comme un
   tableur (Tab, Entrée, flèches, la ligne `*` pour ajouter), mais où chaque colonne a un **type** que la base fait
   respecter. Une base vide commence par une table, pas par un assistant.
2. **Trois vues d'un même objet.** Chaque objet a ses vues, au même endroit de la barre : une table a **Feuille** et
   **Création** ; une requête **Création**, **SQL**, **Résultats** ; un formulaire **Formulaire**, **Feuille**,
   **Création** ; un état **État**, **Aperçu**, **Création**. On passe de l'une à l'autre sans fermer (Ctrl+Maj+V).
3. **Le fichier reste à tout le monde.** Une base est un vrai fichier SQLite ; les tables et les vues se lisent avec
   n'importe quel outil. Ce que Base ajoute est rangé à part et ne gêne personne (technique §4).
4. **La base fait respecter ses règles.** Types, champs obligatoires, « Valide si », relations : écrits **dans la
   base** (contraintes), pas seulement dans le formulaire. Un message clair et à côté du champ, jamais « CHECK
   constraint failed ».
5. **Ce qu'on publie, on le choisit objet par objet.** Rien n'est sur le web par défaut ; un interrupteur
   « Exposer » par formulaire et par état, qui dit à qui et pour faire quoi. Le globe dans le volet de navigation
   montre ce qui est exposé, toujours.
6. **Givre calme.** L'accent marque le choix et ce qui est exposé ; chaque genre d'objet a sa couleur de glyphe
   (tables bleues, requêtes violettes, vues sarcelle, formulaires orange, états verts), lisible dans les deux thèmes.
   Les **états s'impriment sur papier blanc** ; les formulaires suivent le thème.
7. **Un moteur, deux portes.** Le formulaire du bureau et celui du web sont le **même objet**, dessiné par le même
   moteur (technique §6) : ce qu'on voit dans le concepteur est ce que le visiteur reçoit, mis en page pour le
   navigateur.

## 2. Access, LibreOffice Base, les autres, Korin

| Sujet | Access | LibreOffice Base, FileMaker, Airtable | **Korin** | Pourquoi |
|---|---|---|---|---|
| Fichier | `.accdb` (moteur ACE, propriétaire) | LO Base : un `.odb` (HSQLDB ou Firebird dans un zip) ; FileMaker : `.fmp12` ; Airtable : en ligne | **Un fichier SQLite** (`.base.db`), plus des tables `korin_` | Le format le plus répandu et le plus durable ; lisible par Python, `sqlite3`, DB Browser |
| Fenêtre | Ruban, volet de navigation à gauche, objets en onglets | LO Base : une fenêtre par objet ; Airtable : une seule grille | **Comme Access** : volet de navigation (272 px), objets en onglets, ruban léger | La disposition qu'on connaît ; une fenêtre par objet perd l'utilisateur |
| Feuille de données | Grille modifiable, filtres par colonne | Airtable : la référence (types riches, vues) | **Grille modifiable**, filtre par colonne, totaux, ligne `*` | La porte d'entrée |
| Types | Une vingtaine, dont Monétaire, NuméroAuto, Pièce jointe | Airtable : beaucoup, très visuels | **Douze types** montrés (technique §4.3), traduits en SQLite `STRICT` et contraintes | Ceux qui servent ; Monétaire exact en centimes |
| Relations | Fenêtre Relations, intégrité référentielle | LO Base : de même ; LightSwitch : la table et ses relations directes dans le même concepteur, relation dite en phrases | **Comme LightSwitch** (écran c), et un schéma d'ensemble en lecture (écran d, gardé le 01/12) | Décision du 30/11 : tout ce qui concerne une table au même endroit |
| Requêtes | Grille QBE, SQL, analyse croisée, requêtes action | LO Base : grille plus pauvre | **Grille QBE** avec jointures tirées, **SQL**, résultats ; paramètres, totaux, analyse croisée, actions | La force d'Access, gardée telle quelle |
| Vues | Pas de vue SQL à part (les requêtes en tiennent lieu) | LO Base : vues SQL | **Les deux** : requête (objet de Base) et vue SQL (objet de la base) | Demandé : une vue sert aux autres outils |
| Formulaires | Concepteur riche, VBA, macros | LO Base : formulaires Writer, macros Basic ; FileMaker : excellent | **Concepteur** à sections, sous-formulaires, listes de choix, **actions** (pas de code d'abord) | 90 % des formulaires d'Access n'ont pas de code |
| États | Bandes, groupes, cumuls | LO Base : Report Builder ; FileMaker : bon | **Comme Access** : bandes, groupes, cumuls, aperçu, PDF | La deuxième force d'Access |
| Web | Plus rien (Access Services abandonné) | FileMaker WebDirect ; Airtable : tout en ligne | **Exposer** un formulaire ou un état sur **webd**, connexion Korin | Demandé ; aucune app de bureau ne le fait simplement |
| Plusieurs bases | Tables liées (ODBC) | LO Base : connexions JDBC | **Plus tard** : tables liées par DBKit (SQL Server, MySQL, PostgreSQL) | Étape 8 de la technique |

**Ce qu'on refuse, et pourquoi.** VBA (un langage, un éditeur, un débogueur : un autre projet ; les actions couvrent
l'usage courant, question 6). Les 300 propriétés d'un contrôle d'Access (on garde celles qu'on règle vraiment). Le
« mode Page » des formulaires d'Access en plus du mode Création (un seul concepteur, qui montre les données sur
demande). Les vues « galerie » et « kanban » d'Airtable (pas une base relationnelle ; une piste pour plus tard). La
collaboration en direct dans l'app (un seul écrivain à la fois sur le bureau ; le web écrit à côté, par transactions).

## 3. La fenêtre

| Zone | 1920 × 1080 (ZBook) | 800 × 600 (Pi, mode poche) |
|---|---|---|
| Barre de menus d'Elegant | 30 px : Korin OS, **Base**, Fichier, Édition, Affichage, Insertion, Création, Données, Outils, Fenêtre, Aide | 36 px : ◆, Base, Fichier, Édition, Données, Aide |
| Ruban, rangée 1 | 40 px : volet de navigation, annuler, rétablir, **nom de la base**, onglets **Accueil**, **Créer**, **Données externes**, **Outils de la base**, et l'onglet de contexte (Création de table, de requête, Formulaire…), recherche « Objet, champ, commande (Ctrl+K) » de 300 px, « Enregistré » ; **112 px libres** | 44 px : ☰ (objets), retour, nom de l'objet, chercher ; 112 px libres |
| Ruban, rangée 2 | 44 px : les vues de l'objet (à gauche, toujours au même endroit), puis les outils de l'onglet | aucune : actions en bas |
| Volet de navigation | 272 px, SUNKEN : recherche, cinq groupes repliables (Tables, Requêtes, Vues, Formulaires, États) avec leur nombre ; lignes de 30 ; globe à droite d'un objet exposé ; pied de 44 px « Publiée sur korin.local · 4 objets exposés » | tiroir (☰) de 320 px, lignes de 36 |
| Onglets des objets | 34 px : glyphe coloré du genre, nom, croix | aucun : un objet à la fois |
| Espace de l'objet | le reste (environ 1648 × 860) | plein écran |
| Panneau de droite | 360 px, à la demande : propriétés (concepteurs), Web | aucun (feuille du bas) |
| Barre d'état | 28 px : navigation dans les enregistrements (premier, précédent, « 4 sur 248 », suivant, dernier, nouveau), filtre en cours, ce que contient l'objet | 52 px : navigation en boutons de 36 et « Nouveau » |

Les 32 px du haut de la fenêtre la déplacent (glisser de 8 px), comme dans Sheet et Folio ; un clic simple sur un
onglet ou dans la recherche arrive au widget.

## 4. Les écrans, un par un

### a. L'accueil

À gauche (300 px, SUNKEN) : **Base vide** (bouton principal), Ouvrir… (Ctrl+O), les emplacements
(`HOME:/documents/base`, `PUBLIC:/documents/base`, une clé, un partage `/net`), « Importer (CSV, Excel)… », « Prendre en main ». À droite : **huit modèles** (Base vide, Contacts, Ventes, Inventaire, Bibliothèque,
Rendez-vous, Association, Projets) : chacun donne ses tables, ses relations, deux ou trois formulaires et états ; puis
les **récents** (nom, emplacement, date), avec une pastille **Publiée** pour une base sur le web.

### b. La feuille de données

La table **Clients** (248 enregistrements). *État 1* : triée par nom (▲ dans l'en-tête), l'enregistrement 4 choisi
(▸ dans la marge, cellule courante encadrée) ; la ligne `*` « (Nouveau) » en bas ; les cases Oui/Non dessinées ; la
barre d'état navigue. *État 2* : filtrée par **Ville = Liège** (entonnoir dans l'en-tête, pastille « Filtré » en bas,
7 lignes). *État 3* : le **menu de la colonne** (clic sur la flèche de l'en-tête ou clic droit) : trier, effacer le
filtre, filtres de texte (contient, commence par…, ou de date, de nombre selon le type), la liste des valeurs à cocher
avec sa recherche.

Comportement : une cellule se modifie en tapant ; Échap annule la cellule, Échap encore l'enregistrement ;
l'enregistrement s'écrit **quand on le quitte** (ou Maj+Entrée), comme Access ; une valeur refusée par la base garde
le curseur dans la cellule, avec le message (écran g). Ctrl+F cherche, Ctrl+Maj+F filtre par la sélection. Colonnes
déplaçables, largeurs retenues (dans `korin_objects`, par table). Une **requête** ou une **vue** s'ouvre dans la même
grille ; elle est modifiable si chaque colonne vient d'une table qui a une clé (technique §5.3), sinon le bandeau le dit.

### c. La table et ses relations, au même endroit (à la LightSwitch)

Demande de l'utilisateur du 30/11 : reprendre le concepteur de données de **Visual Studio LightSwitch** (2011-2016),
où l'on édite **une table et ses relations au même endroit**, au lieu d'un concepteur de table et d'une fenêtre
Relations séparés comme dans Access. Ce qu'on en reprend, d'après la documentation et les captures d'origine (voir
« Sources » en fin de section) ; l'apparence, elle, reste celle de Korin :

* **La table au centre**, en carte : un bandeau à son nom (et son nombre de lignes), puis une ligne par champ,
  **Nom**, **Type**, **Obligatoire** (une case), et en bas la ligne **`<Ajouter un champ>`** où l'on tape
  directement le nom du champ suivant (Entrée, puis Tab vers le type). Pas de grille à part, pas de description dans
  la liste (elle passe dans les propriétés).
* **Les liens dans la table** : un champ qui pointe vers une autre table s'écrit **`Client → Clients`** (glyphe de
  lien, en couleur d'accent) ; une table qui a des enfants montre une ligne **collection** (`Lignes : Lignes de
  commande (collection)`), comme les « propriétés de navigation » de LightSwitch. Un clic sur l'une ou l'autre ouvre la
  table liée.
* **Les tables liées autour**, en petites cartes reliées à la table par un trait (1 et ∞) : le parent au-dessus, les
  enfants à droite. Seulement les relations **directes** de la table ouverte : on voit tout ce qui la concerne, et rien
  d'autre. Un clic ouvre la table liée (elle prend la place, avec Précédent), un double-clic sur le trait ouvre la
  relation.
* **Les propriétés du champ à droite** (360 px), en sections : Général (nom, type et ce qui dépend du type : devise,
  décimales, format, taille ; valeur par défaut, légende, description) et Validation (obligatoire, **Valide si**,
  message, indexé, unique). Le lien **Liste de choix…** pour un texte.
* **La barre** : Champ, **Relation…**, Champ calculé, Requête (une requête sur cette table), Nouvelle table, Index…,
  Règle de la table…, Lier une table externe… (plus tard), Voir le SQL.

*État 1* : **Commandes**, le champ **Frais de port** choisi, Clients au-dessus et Lignes de commande à droite. *État
2* : **Nouvelle relation**, le dialogue de LightSwitch traduit : deux colonnes **De** et **Vers** (table, combien :
un, zéro ou un, plusieurs ; à la suppression : **refuser**, **supprimer aussi les enfants**, **laisser les enfants sans
parent** ; le nom du lien de chaque côté), un petit schéma, et surtout **la relation dite en phrases** : « Une commande
doit avoir un client. Un client peut avoir plusieurs commandes. Un client qui a des commandes ne peut pas être
supprimé. » C'est l'idée la plus utile de LightSwitch : on vérifie qu'on a compris avant de valider. En pied : ce que
fait la relation à la table (« Ajoute le champ Client (→ Clients) à Commandes »). *État 3* : la **liste de choix**
d'un champ texte (valeur gardée, texte affiché), qui devient une contrainte de la base.

Quand l'enregistrement va **reconstruire** la table (un type qui change, une relation dont on change le comportement
à la suppression), un bandeau le dit avant, et un aperçu montre les valeurs qui ne passeraient pas (technique §4.4,
§4.5).

*Sources* (archives de Microsoft, consultées le 30/11) : la série « Beginning LightSwitch in VS 2013 » de Beth Massi,
[partie 1, les tables](https://learn.microsoft.com/en-us/archive/blogs/bethmassi/beginning-lightswitch-in-vs-2013-part-1-whats-in-a-table-describing-your-data),
[partie 2, les relations](https://learn.microsoft.com/en-us/archive/blogs/bethmassi/beginning-lightswitch-in-vs-2013-part-2-feel-the-love-defining-data-relationships),
[partie 3, les écrans](https://learn.microsoft.com/en-us/archive/blogs/bethmassi/beginning-lightswitch-in-vs-2013-part-3-screen-templates-which-one-do-i-choose),
[partie 4, les requêtes](https://learn.microsoft.com/en-us/archive/blogs/bethmassi/beginning-lightswitch-in-vs-2013-part-4-too-much-information-sorting-and-filtering-data-with-queries)
(les images de ces pages ne s'affichent plus ; leurs copies sont dans la Wayback Machine, `blogs.msdn.com/b/bethmassi`) ;
[How to: Define Data Relationships](https://learn.microsoft.com/en-us/previous-versions/visualstudio/visual-studio-2012/ff852044(v=vs.110))
et [Walkthrough: Designing a Screen](https://learn.microsoft.com/en-us/previous-versions/visualstudio/visual-studio-2013/ff851978(v=vs.120)).
Aucune capture n'est gardée dans le dépôt.

### d. Le schéma de la base (vue d'ensemble)

Toutes les tables et leurs relations sur un bureau quadrillé, **en lecture** : un double-clic ouvre une table dans son
concepteur (écran c), « Disposer » range les tables (la mise en couches de Diagram, `src/lib/diagram`, si elle est
prête), « Imprimer le schéma ». On n'y crée plus les relations : c'est le travail de l'écran c. LightSwitch n'avait
pas cette vue ; Access n'avait qu'elle. Gardé, en lecture seule (réponse du 01/12).

### e. La requête

**Total par commande**, en trois vues. *État 1, Création* : les tables en haut (jointures tirées d'un champ à l'autre ;
double-clic sur un trait : interne, gauche, droite), la **grille** en bas (Champ, Table, Opération quand Totaux est
allumé, Tri, Afficher, Critères, Ou). Un champ calculé s'écrit `Total : [Quantité]*[Prix unitaire]` ; les critères à
la manière d'Access, en français ou en anglais (`Entre [Date début] Et [Date fin]`) ; **[Date début]** est un
paramètre. *État 2, SQL* : le même objet en SQL, coloré, numéroté ; la pastille dit s'il est valide et si le
concepteur peut le montrer (sinon, Création est grisé avec la raison). *État 3, Résultats* : les **paramètres** sont
demandés (avec un calendrier pour une date), puis la grille, le nombre de lignes et le temps.

La barre choisit le genre : Sélection, Analyse croisée, Mise à jour, Ajout, Suppression, Création de table. Une
requête action montre d'abord **combien de lignes** elle touchera (« 37 lignes vont être modifiées »), comme Access.
**Enregistrer comme vue** crée la vue SQL du même nom (seulement pour une sélection sans paramètre).

*État 4, la variante de LightSwitch* : **Clients de Liège**, une requête sur **une seule table**, décrite sans SQL ni
grille, en trois sections : **Filtre** (une ligne par condition : Où / Et / Ou, le champ, l'opérateur dit en clair,
« valeur », « paramètre » ou « autre champ », la valeur), **Tri**, **Paramètres** (nom, type, facultatif : vide = pas
de filtre). C'est plus simple que la grille pour le cas le plus courant, mais LightSwitch ne savait pas **joindre**,
**regrouper** ni **totaliser** : le bouton « Passer à la grille » garde ce qui est écrit et ouvre la grille d'Access.
Retenu le 01/12 : les deux (question 13).

### f. Le concepteur de formulaire

**Fiche client**. À gauche, la **liste des champs** de la source (tirer un champ pose l'étiquette et le contrôle lié) ;
au centre, le formulaire sur une grille de 6 px, en **sections** (en-tête, détail, pied), avec le sous-formulaire des
commandes ; à droite, la **feuille de propriétés**, en quatre onglets : **Format** (police, couleurs, ancrage),
**Données** (source, format, valeur par défaut, validation, activé, verrouillé), **Actions** (ce que fait un bouton,
ou un événement : technique §6.5), **Web** (écran j). La boîte à outils est la rangée 2 du ruban. **Formulaire rapide**
fait un formulaire en un clic depuis la table choisie (deux colonnes de champs, puis un sous-formulaire par table liée).

Gestes : tirer pour déplacer (aimanté à la grille et aux autres contrôles : repères), poignée pour redimensionner,
Maj pour plusieurs, flèches pour pousser d'un pixel, Ctrl+flèches d'une case ; Aligner, Même taille, Répartir ;
l'ordre de tabulation se règle dans un dialogue (liste à réordonner, « automatique » de gauche à droite et de haut en
bas).

*État 1 (écarté le 01/12, question 14 : pas de position libre)* : l'ancienne proposition, gardée dans les maquettes
pour mémoire.

*État 2, retenu* : le formulaire n'est plus dessiné à positions libres mais décrit par un **arbre**
(le « screen content tree » de LightSwitch). À gauche, les **données du formulaire** (la table et ses champs, les
tables liées, les paramètres) ; au centre, l'arbre : des groupes en **Lignes** ou en **Colonnes**, et dans chaque groupe
des contrôles, chacun avec une pastille qui dit son genre (Zone de texte, Liste déroulante, Case, Grille, Bouton) et
qu'un clic change ; on tire une donnée dans l'arbre pour ajouter un contrôle, on tire un nœud pour le déplacer. À
droite, un **aperçu** vivant (avec un bouton « Téléphone » qui le montre à 400 px), puis les propriétés. Un modèle de
départ (« Liste et détails », « Fiche », « Grille modifiable », comme les modèles d'écran de LightSwitch) remplit l'arbre.

Pourquoi c'est important ici : **un arbre se met en page seul**. Le même formulaire s'adapte à une fenêtre étroite, au
web et à un téléphone sans règle spéciale (technique §6.1) ; il ne déborde pas quand une étiquette est plus longue en
anglais. Ce qu'on perd : le placement au pixel près (un logo à un endroit précis, un formulaire qui imite un papier).
**Retenu le 01/12** : l'arbre pour les formulaires (piles et grilles, sans position libre) ; les positions en points
pour les états (une page imprimée se dessine au millimètre).

### g. Le formulaire en service

*État 1* : la **Fiche client** de Nina Lefèvre, ses champs en deux colonnes, puis le **sous-formulaire** de ses
commandes (pastilles de statut), « 4 commandes · 3 612,40 € en 2026 » (un champ calculé du pied) ; un bouton ouvre
l'état « Ventes de ce client » filtré sur elle. La barre d'état navigue entre les clients. *État 2* : une **valeur
refusée** : le courriel n'a pas d'@ ; le bandeau rouge dit le **message du champ** (celui de « Valide si ») et comment
sortir (corriger, ou Échap) ; le champ est encadré en rouge ; la barre d'état dit « Modifié, pas enregistré ».

### h. Le concepteur d'état

**Ventes par client** sur une page A4 : les **bandes** (en-tête d'état, en-tête de page, en-tête de groupe Client,
détail, pied de groupe, pied de page, pied d'état), chacune avec sa barre grise ; les expressions (`=Somme([Montant])`,
`="Page " & [Page] & " sur " & [Pages]`). En bas, **Regrouper, trier, totaliser** : un groupe sur Client (en-tête,
pied, garder ensemble), un tri sur Date, « Ajouter un groupe », « Ajouter un tri ». À droite, les propriétés du
contrôle choisi (peut grandir, masquer les doublons…). **État rapide** fait un état en liste depuis une table ou une
requête.

### i. L'aperçu avant impression

La page telle qu'elle sortira, **sur papier blanc** quel que soit le thème : imprimer (PrinterKit), exporter en PDF,
taille, orientation, marges, zoom, une ou deux pages ; la barre d'état navigue entre les pages.

### j. Publier sur le web

*État 1* : l'onglet **Web** des propriétés d'un formulaire : l'interrupteur **Exposer ce formulaire**, son **adresse**
(copier, ouvrir dans Jet), **qui peut l'ouvrir** (tout visiteur, avec un avertissement ; tout compte Korin de la
machine ; des groupes ; des comptes), **ce qu'ils peuvent faire** (lire, ajouter seulement, modifier, modifier et
supprimer), et **ce qui vient avec lui** (le sous-formulaire, lu avec lui ; un bouton qui ouvre un état, qui doit être
exposé aussi : sinon un avertissement). Cocher ne demande rien : c'est écrit dans la base. *État 2* : **Publier la
base**, une fois par base : le site (ceux de webd, ou « Nouveau site… »), le préfixe des adresses (`/` pour une base
seule), le **compte avec lequel le serveur lit la base** (le sien par défaut, ou un autre compte du système, par
exemple « web » : réponse du 30/11 ; l'app vérifie que ce compte peut lire et écrire la base et son dossier, sinon elle
propose `PUBLIC:/documents/base` ou une règle d'accès, technique §8.3), les adresses qui en sortent, et un avertissement
quand le site a une liaison http (la connexion y marche, mais le mot de passe passe en clair) ; « Publier » demande le
mot de passe (élévation : la configuration du serveur est au système). Cocher « Exposer » sur un objet ouvre ses choix
(qui, ce qu'il peut faire) sans réponse faite d'avance (réponse du 30/11).

### k. Sur le web, dans Jet

Ce que voit un visiteur. *État 1* : la page de **connexion** de webd (pas de l'app) : nom du compte, mot de passe,
« Votre compte Korin, celui de l'écran de connexion ». *État 2* : le **formulaire** : en-tête du site (nom de la base,
Formulaires · États, le compte connecté, Se déconnecter), la navigation dans les enregistrements, les champs (le N°,
calculé, en lecture seule), le sous-formulaire en tableau, Enregistrer et Annuler les changements, le bouton vers
l'état. *État 3* : l'**état** en page web, avec PDF (la mise en page exacte) et Imprimer, et le lien pour changer les
paramètres (dates). *État 4* : la même connexion **en http** : un avertissement dit que le mot de passe passe en clair
et propose https, mais la connexion reste possible (technique §8.4, réponse du 30/11).

Les pages web suivent `prefers-color-scheme` (Givre ou Onyx Noir), passent en une colonne sous 600 px de large
(téléphone), et marchent sans JavaScript.

### l. Le Pi, mode poche (plus tard)

**Plus tard** : le PC d'abord (décision du 30/11). L'écran reste pour mémoire. Un formulaire en plein écran (800 × 600) : barre de 44 px (☰, retour, nom, chercher), champs de 36 px sur deux
colonnes, le sous-formulaire en liste (« Ouvrir » le montre en plein écran), navigation et **Nouveau** en bas en
boutons de 36. Le mode poche **utilise** une base (feuilles, formulaires, états) ; on la **conçoit** sur un grand
écran (les concepteurs restent accessibles, à 800 × 600 avec défilement, sans promesse de confort).

### m. Importer un CSV

Un assistant en trois étapes (Fichier, Colonnes, Destination). L'étape Colonnes : séparateur, codage, première ligne
d'en-têtes, format des dates et des décimales ; l'aperçu avec le **type deviné** de chaque colonne (modifiable) ; les
lignes qui ne passent pas vont dans une table **Erreurs d'importation** avec la raison (comme Access), et un lien
propose de changer le type de la colonne fautive. La destination : une nouvelle table, ou l'ajout à une table
existante (colonnes appariées par nom). L'onglet **Données externes** a aussi Excel (XLSX, par le moteur de Sheet),
une autre base SQLite, **Cardfile** (`.card` : une fiche devient une ligne), et les exports CSV, Excel, PDF.

## 5. Le volet de navigation et les objets

* **Ouvrir** : double-clic ou Entrée (la vue par défaut : Feuille, Formulaire, Aperçu pour un état) ; Ctrl+Entrée :
  Création. Glisser un objet sur un formulaire en création : un sous-formulaire, un bouton qui l'ouvre.
* **Menu d'un objet** (clic droit) : Ouvrir, Création, Renommer (F2), Dupliquer, Supprimer (avec ce qui en dépend :
  « 2 formulaires et 1 état utilisent la requête Clients de Liège »), Exporter, **Publier sur le web…** (formulaires
  et états), **Dépendances** (ce qui l'utilise, ce qu'il utilise), Propriétés (description).
* **Renommer** une table, un champ ou une requête met à jour ce qui les nomme (requêtes, formulaires, états, vues) et
  dit ce qui a été changé ; Ctrl+Z annule.
* **Recherche** (Ctrl+K) : les objets, les champs (« Courriel » trouve la colonne et les formulaires qui la montrent),
  et les commandes du ruban.

## 6. L'enregistrement

Deux choses différentes, comme dans Access :

* **Les données** s'écrivent dans la base enregistrement par enregistrement (en quittant la ligne ou la fiche). Il n'y
  a pas de bouton « Enregistrer la base » ; Ctrl+S enregistre l'enregistrement en cours.
* **Les objets** (une table modifiée, un formulaire en création) s'enregistrent par Ctrl+S, et fermer un concepteur
  modifié demande « Enregistrer les changements de Fiche client ? ». Une **table** modifiée montre le plan avant
  d'agir (écran c). L'annulation (Ctrl+Z) vaut pour le concepteur ouvert ; dans une feuille de données, elle défait la
  dernière saisie d'un enregistrement pas encore écrit (Access ne fait pas mieux : ce qui est écrit dans la base l'est).
* **Copie de sûreté** : « Enregistrer une copie… » (copie à chaud, technique §2.3), et une **copie automatique** à
  l'ouverture, gardée sept jours dans `HOME:/.cache/base/` (question 5).
* La pastille « Enregistré » de la rangée 1 dit l'état de l'objet courant.

## 7. Le tactile et le Pi

Cibles de 36 px en densité tactile ; la feuille de données a des lignes de 36 ; un appui long ouvre le menu d'une
cellule ou d'un objet ; le clavier virtuel suit le type du champ (chiffres pour un nombre, calendrier pour une date).
Le mode poche (écran l) passe tout objet ouvert en plein écran, un à la fois. La conception de formulaires et d'états
n'est pas pensée pour le tactile.

## 8. Les raccourcis

| Touches | Effet |
|---|---|
| Ctrl+K | chercher un objet, un champ, une commande |
| F11 | montrer ou cacher le volet de navigation |
| Ctrl+Maj+V | vue suivante de l'objet (Feuille, Création…) |
| Ctrl+Entrée | ouvrir en Création (volet) ; exécuter (requête en SQL) |
| F2 | renommer (volet) ; modifier la cellule (feuille) |
| Tab, Maj+Tab, Entrée | champ suivant, précédent (feuille, formulaire) |
| Échap | annuler la cellule, puis l'enregistrement |
| Maj+Entrée, Ctrl+S | enregistrer l'enregistrement ; dans un concepteur, l'objet |
| Ctrl++ , Ctrl+- | nouvel enregistrement, supprimer l'enregistrement |
| Ctrl+F, Ctrl+Maj+F | rechercher ; filtrer par la sélection |
| Ctrl+; | la date du jour dans un champ date |
| Ctrl+' | la valeur du même champ dans l'enregistrement précédent (Access) |
| F4 | la feuille de propriétés (concepteurs) |
| F6 | passer de la grille aux propriétés (concepteur de table) |
| Ctrl+P | imprimer (état, formulaire) |

Les raccourcis passent par `ui_menu_key` ; en AZERTY, Ctrl suit la lettre imprimée (correctif du 22/11 de hidmanager).

## 9. Les jetons et les couleurs

* **Jetons d'UIKit, tels quels** : FACE (fenêtre, panneaux), SURFACE (grille, formulaire), SUNKEN (volet, champs en
  lecture seule), RAISED (boutons), LINE et LINE_STRONG (filets, contours), TEXT1 à TEXT3, ACCENT (choix, exposé),
  ACCENT_LIGHT (ligne choisie, pastilles), DANGER, SUCCESS, WARNING, TITLE_ACTIVE (rangée 1, en-têtes de table du
  concepteur), MENU, HOVER.
* **Calculés dans l'app** (`ui_mix`) : le texte d'accent (ACCENT en Givre, ACCENT_VIVID en Onyx Noir), les fonds de
  bandeau (danger, avertissement, succès mélangés à FACE), la ligne paire de la grille (`x-row-alt`), le bureau des
  concepteurs (`x-desk`), la grille d'aimantation, les barres de bandes des états.
* **Couleurs des genres d'objets** : tables (bleu de l'accent « bleu »), requêtes (« violet »), vues (« sarcelle »),
  formulaires (orange), états (vert), chacune avec sa valeur Onyx Noir plus claire ; ce sont des glyphes, jamais du
  texte sur fond.
* **Les formulaires de l'utilisateur** prennent les jetons par défaut (ils suivent le thème, sur le bureau comme sur
  le web) ; une couleur choisie dans le concepteur est une **couleur du document** nommée, avec une valeur par thème,
  comme Diagram (§9.3 de son étude).
* **Les états** sont sur papier blanc, encre `#14171C`, filets `#B8BFC9` : ils sont faits pour l'imprimante.

## 10. Ce qui manque à UIKit (et autour)

Ce qui existe et servira : `ui_view` (concepteurs, aperçu), `ui_list` + `ui_list_cell` + `UL_HSCROLL` et
`ui_list_virtual` (base de la grille), `ui_textbox`, `ui_dropdown`, `ui_checkbox`, `ui_radio`, `ui_date_popup`,
`ui_tabstrip`, `ui_splitter`, `ui_toolbar`, `ui_menu` et `ui_popup_ex`, `ui_dialog_*`, `ui_tip_at`, `ui_elevate`
(publier), `ui_file_open` / `ui_file_save`, `ui_assoc_*`, `ui_clip_*`, l'annulation d'UIKit, `UTA_FORMTAB`. Autour :
PrinterKit, `pdfwrite.h`, DocumentKit (CSV), le moteur XLSX de Sheet.

**Manques, du plus bloquant au plus petit** (nouvelles fonctions en fin de `uikit.abi`) :

1. **Une grille modifiable** (`ui_grid`) : virtuelle (des millions de lignes, l'app fournit les cellules par page),
   colonnes typées (texte, nombre aligné à droite, case, liste déroulante, date avec calendrier), éditeur de cellule
   sur place, ligne courante et marge (▸, ✎, `*`), en-têtes avec tri, filtre et menu, colonnes déplaçables et
   redimensionnables, figées à gauche, Tab et Entrée qui avancent, copier-coller de plages (texte tabulé, comme
   Sheet). C'est le plus gros morceau ; Sheet a sa grille dessinée à la main dans une `ui_view` : on peut en partir.
2. **Une feuille de propriétés** (`ui_props`) : des lignes libellé / valeur, chaque valeur un éditeur choisi par son
   genre (texte, nombre, liste, couleur, case, « … » qui ouvre un dialogue), en sections repliables et en onglets.
   Servira aussi à Diagram, Vector, le Studio.
3. **Le ruban avec onglets de contexte** (manque 5 du carnet, 4 de Diagram).
4. **Les poignées et l'aimantation** d'un concepteur (déplacer, redimensionner, repères) : dans l'app ou dans
   `src/lib/diagram` (le même besoin que Diagram) ; à partager plutôt qu'à refaire.
5. **Un éditeur de code SQL** : `ui_textbox` multiligne avec coloration (UIKit sait colorer XML et C# pour WebStudio)
   et complétion des noms de tables et de champs ; ajouter le SQL aux langages colorés.
6. **Des menus plus riches** (manque 3 du carnet) : la liste de valeurs à cocher du filtre, avec sa recherche, dans un
   popover.
7. **Le bandeau** (`ui_notice`, manque 10 du carnet) : valeur refusée, table reconstruite, base ouverte en lecture
   seule, base modifiée depuis le web.
8. **La double extension** dans l'association (`base.db` avant `db`), déjà demandée par Diagram.
9. **Le clavier virtuel** selon le type du champ (Pi).

**Hors d'UIKit, mais demandé** : DBKit (technique §2), les verrous de vfs (technique §3), `pdfwrite.h` en
bibliothèque commune, le moteur XLSX de Sheet utilisable par une autre app (lecture et écriture de feuilles simples),
webd 1.1 (technique §7, §8).

## 11. Les risques

* **La grille** (manque 1) conditionne tout : feuille de données, résultats, sous-formulaires en feuille, import. À
  faire tôt, avec un banc d'essai de 100 000 lignes sur le Pi.
* **Le concepteur de requêtes** et son analyseur SQL (technique §5.2) : on borne ce qu'il sait montrer.
* **La fidélité de l'aperçu** : polices DejaVu seulement ; un état d'Access importé ne serait pas identique (on
  n'importe pas les états d'Access).
* **Le web** : un formulaire exposé par erreur publie des données. Exposer est un geste explicite, objet par objet ;
  le globe est visible partout ; « tout visiteur » avertit ; le panneau Web dit ce qui vient avec l'objet.
* **La taille du chantier** : Access est gros. Les étapes (§13) livrent une app utile à chaque fois : tables seules
  (comme un Cardfile multi-tables), puis requêtes, puis formulaires, puis le web.

## 12. Questions à l'utilisateur

1. **Le nom de l'app.** Un mot anglais court, comme `letters`, `sheet`, `slides`, `folio`, `diagram`. Propositions :
   **Records** (`records.app` : ce qu'on y range, des enregistrements ; pendant de *Letters*), **Tables** (clair, mais
   c'est aussi le nom d'un objet de l'app), **Base** (le mot de LibreOffice), **Ledger**, **Datum**. *Recommandation :
   **Records**.*
2. **Le format** : un fichier SQLite ordinaire, extension `.base.db`, ouvrable par tout outil, avec les tables
   `korin_` ? *Recommandation : oui* (technique, question 3).
3. **L'emplacement par défaut** : `HOME:/documents/base` (et `PUBLIC:/documents/base` pour une base partagée
   entre comptes) ? *Recommandation : oui.*
4. **Les modèles de l'accueil** : les huit de l'écran a (Contacts, Ventes, Inventaire, Bibliothèque, Rendez-vous,
   Association, Projets, et Base vide) ? *Recommandation : Base vide, Contacts et Ventes à l'étape 2 ; les autres à
   l'étape 4, avec leurs formulaires.*
5. **La copie automatique** à l'ouverture (sept jours, dans `HOME:/.cache/base/`) ? *Recommandation : oui*, une
   base n'a pas d'annulation une fois écrite.
6. **Le code** : des actions seulement d'abord, puis peut-être un BASIC des formulaires (technique §6.5) ?
   *Recommandation : actions d'abord.*
7. **Les formulaires suivent le thème** (Givre, Onyx Noir) sur le bureau et sur le web, et les états sont toujours
   blancs ? *Recommandation : oui.*
8. **Exposer** : par défaut « tout compte Korin de cette machine » et « lire » ; « tout visiteur » possible avec un
   avertissement ? *Recommandation : oui.*
9. **La page de connexion** est celle de webd, commune à tous les sites (et plus tard à PHP et C#), avec le nom du site
   et pas celui de l'app ? *Recommandation : oui.*
10. **Le mode poche** : utiliser une base (feuilles, formulaires, états) mais pas la concevoir ? *Recommandation : oui.*
11. **Cardfile** reste la base simple d'une table (décision du 19/11), avec un import Cardfile → Base ?
    *Recommandation : oui ; et « Ouvrir dans Base » dans Cardfile plus tard.*

## 12 bis. Réponses de l'utilisateur (30/11)

**Maquettes LightSwitch validées le 01/12** (« maquettes LS ok ») : l'utilisateur avait demandé le 30/11 de reprendre
l'ergonomie de **Visual Studio LightSwitch** pour le concepteur (« c'était plus pratique d'éditer la table et ses
relations en un seul endroit ») ; les écrans c à f refaits le même jour (§4) sont retenus. L'état 1 de f (positions
libres) est **écarté** (question 14).

1. **Nom : Base** (pas Records, la recommandation) : `base.app`, dossier `documents/base`. Extension **`.base.db`**
   (proposée par l'étude, double extension comme `.diagram.svg` ; « comme tu veux », 01/12). Dans le texte, « Base » en gras ou « l'app Base » désigne l'app, « une base » un fichier.
2. **Format : SQLite.** Question de l'utilisateur : *comment stocker les formulaires et les états ?* Réponse : **dans
   le même fichier SQLite**, une ligne par objet dans la table `korin_objects` (genre, nom, définition en JSON ; technique
   §4.2). Le fichier reste ouvrable par tout outil SQLite, qui voit les tables de l'utilisateur et, à part, les tables
   `korin_`.
3. **Emplacement : `HOME:/documents/base` et `PUBLIC:/documents/base`.**
4. **Modèles : oui** (Base vide, Contacts et Ventes d'abord, les autres ensuite).
5. **Copie automatique : oui** (confirmé le 01/12 : le premier « D8 : oui » répondait à D5).
6. **Code : le BASIC des formulaires plus tard** (actions d'abord ; le BASIC est prévu, plus conditionnel).
7. **Formulaires selon le thème, états blancs : oui, pour l'instant.**
8. **Exposer : une option au moment de cocher** « Exposer » (« partager ») : qui peut voir et ce qu'il peut faire
   sont demandés à ce moment. **Par défaut : le compte actuel** (celui qui publie) seulement ; on élargit ensuite
   (tout compte, des groupes, des comptes, tout visiteur). Précisé le 01/12.
9. **Connexion : la page de webd.**
10. **Le PC d'abord** : le Pi et le mode poche plus tard (écran l gardé pour mémoire).
11. **Cardfile reste** la base simple d'une table.

**Nouvelles questions (30/11), nées de LightSwitch :**

12. **Le schéma d'ensemble** (écran d) : le garder en lecture (vue de toute la base, impression), ou le retirer
    puisque l'écran c montre les relations de chaque table ? *Recommandation : le garder, en lecture.*
13. **Les requêtes** : la grille d'Access seule, ou aussi la variante simple de LightSwitch (filtre, tri, paramètres)
    pour une requête d'une seule table ? *Recommandation : les deux, la variante simple par défaut pour une table.*
14. **Les formulaires** : positions libres (Access, état 1 de f) ou arbre de lignes et de colonnes (LightSwitch,
    état 2) ? *Recommandation : l'arbre*, parce qu'il se met en page seul sur le web et dans une fenêtre étroite ; les
    états restent à positions libres.

**Réponses du 01/12 :**

12. **Le schéma d'ensemble est gardé, en lecture seule** (écran d).
13. **Les deux** : la grille d'Access et la **variante simple** de LightSwitch (filtre, tri, paramètres).
14. **Des mises en page simples, pas de position libre** : les formulaires se composent de conteneurs, comme une
    **pile** (`StackPanel` : lignes ou colonnes) et une **grille** (`GridView` : une table d'enregistrements, ou des
    cellules en lignes et colonnes), à la LightSwitch. *Lecture de l'étude* : la réponse vise les **formulaires** ;
    les **états** gardent leurs bandes et leurs contrôles placés en points, faits pour l'imprimante (à corriger si
    l'utilisateur veut aussi des états sans position libre).

## 13. Étapes proposées

Les étapes de la technique ([etude/BASE-DE-DONNEES.md](etude/BASE-DE-DONNEES.md), §12), vues du côté de
l'interface :

| Étape | Ce qu'on voit | Effort |
|---|---|---|
| 0, 1 | Rien encore : verrous, DBKit, `sqlite3` en ligne de commande | M |
| 2 | **Base, les tables** : écrans a, b, c (table et relations, à la LightSwitch), d si gardé, m ; la grille d'UIKit (manque 1), la feuille de propriétés (manque 2), le ruban de contexte (manque 3) | L |
| 3 | **Requêtes et vues** : écran e (grille, SQL, et la variante simple si oui) ; l'éditeur SQL coloré (manque 5) | L |
| 4 | **Formulaires** : écrans f, g ; l'arbre de piles et de grilles et son aperçu (question 14) | L |
| 5, 6 | **Le web** : écrans j, k ; webd 1.1, `baseweb` | M |
| 7 | **États** : écrans h, i ; et l'état sur le web (écran k, état 3) | L |
| 8 | Le BASIC des formulaires (décidé pour plus tard), tables liées ; puis le Pi et le mode poche (écran l) | L |

S : moins d'un jour, M : quelques jours, L : une à deux semaines.
