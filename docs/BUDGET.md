# Budget mensuel

Le port, en C++ sur UIKit, de l'app Windows de l'utilisateur (`C:\Projects\gestion\BudgetApp`, C# WinForms), elle-même
tirée de son classeur Excel `Prévisions_Budget.xlsx`. Mêmes données, mêmes calculs, même fichier : un `budget.json`
passe de Windows à Korin et retour sans conversion.

| | |
|---|---|
| Sources | `src/apps/budget` : `model.h` (données, calculs, saisie, JSON), `grid.h` (la grille éditable), `main.cpp` (la fenêtre) |
| Sur la carte | `/apps/budget.app` ; tiroir **Bureautique** |
| Données | `HOME:/budget/budget.json`, copies du jour dans `HOME:/budget/sauvegardes` (les 60 dernières), largeurs des colonnes dans `budget.ini` |
| Construire | `sh tools/office/build.sh budget` (WSL), puis `build.ps1` (`pibuild app /src/apps/budget budget` sous Korin : pas essayé) |
| Essai des calculs sur le PC | `g++ -std=c++17 -I src/apps/budget tools/budget/calctest.cpp -o /tmp/calctest && /tmp/calctest budget.json 2026-11-07` |
| Paquet | `budget` (section `[app.budget]` de `tools/pkg/packages.ini`), version 1.0.0 |

## Ce qui est repris de l'app Windows

* **Le modèle** (`Models.cs`) : jour de début (23), catégories des dépenses courantes, lignes récurrentes (Jour,
  Libellé, Revenu, Dépense, Chèque repas). Mois créés depuis le modèle (début = fin du mois précédent, fin = +1 mois,
  nom = mois du milieu, revenus cochés reçus), modifiables librement ; copier un mois dans le modèle ; supprimer un mois ;
  dates de période ; catégories par mois, renommées par position (les colonnes retirées vont dans la dernière).
* **La case « Utiliser » du modèle** (ajoutée le 7/11 dans les deux apps, à la demande de l'utilisateur) : une ligne
  décochée reste dans le modèle mais n'est pas recopiée dans les nouveaux mois ; les totaux du bas du dialogue ne
  comptent que les lignes cochées et suivent chaque clic (plus « 21 lignes utilisées sur 23 » sous les totaux à Korin,
  au bout de la ligne sous Windows). Les lignes décochées sont grisées. Dans le JSON : `"Skip": true`, écrit seulement
  quand la ligne est décochée (`JsonIgnore WhenWritingDefault`), entre `MealVoucher` et `Planned` ; un fichier sans
  `Skip` garde toutes ses lignes. Les largeurs des colonnes du modèle passent sous `model2=` dans `budget.ini`.
* **La ligne automatique des chèques repas** (7/11, dans les deux apps) : première ligne des dépenses courantes, grisée,
  ni saisissable ni supprimable, « Chèques repas utilisés (auto) » dans la première colonne (Courses) : ch. repas prévus
  au budget du mois − ceux pas encore reçus − solde ch. repas du suivi (`MealUsed` de `Calc.cs`, déjà compté dans les
  totaux, d'où « dont ch. repas »). Calculée, jamais écrite dans le JSON. Sans solde ch. repas saisi : pas de montant.
  Côté Korin, la grille a pour cela `GridModel::locked (r)`.
* **Dépenses exceptionnelles** (7/11, dans les deux apps) : case « Exceptionnelle » en dernière colonne des dépenses
  courantes (`"Exceptional": true` dans le JSON, seulement si cochée). Sous les totaux : « Exceptionnelles : total (nombre),
  sans elles : moyenne / jour ». La tuile Écart montre leur total et l'écart sans elles (écart + leur total).
* **Ligne des sommes et défilement horizontal** (8/11, dans les deux apps) : sous la grille des charges (Revenu,
  Dépense, Déjà payé, Reste à payer) et sous les dépenses courantes (chaque catégorie, la première avec les chèques
  repas, et le total des exceptionnelles), une ligne « Total » alignée sur les colonnes ; quand les colonnes ne tiennent
  pas, une barre horizontale sous cette ligne fait défiler la grille et les sommes ensemble. Sous les dépenses : deux
  cases en lecture seule, « Total général » et « Moyenne / jour » (avec le nombre de jours et la moyenne sans les
  exceptionnelles). La colonne Solde (solde courant) des charges est retirée. Windows : `GridFooter.cs` (une seconde
  grille d'une ligne, la grille sans sa barre horizontale, colonnes à `MinimumWidth`) ; Korin : `GridModel::has_footer`
  / `footer (c)` et la barre à tirer dans `grid.h`.
* **Catégories du mois** : bouton « Catégories du mois… » sur l'onglet Dépenses courantes (et au menu contextuel de la
  grille) ; quand le Modèle change de catégories, l'app propose de les appliquer aussi au mois affiché.
* **Catégories et enveloppes** (17/12, Korin seulement pour l'instant) : la liste « séparée par ; » est remplacée par un
  dialogue à grille, Catégorie et Enveloppe (le montant à ne pas dépasser dans le mois, vide : aucune), avec le total
  des enveloppes, Monter / Descendre / Supprimer (et Inser, Ctrl+Suppr, le menu de la ligne). Le même dialogue sert au
  mois (« Catégories du mois… ») et au Modèle (bouton « Catégories et enveloppes… », les noms à côté). Dans un mois,
  chaque catégorie garde ses montants même déplacée ou renommée (rang d'origine suivi, `remap_categories`) ; ceux d'une
  catégorie supprimée vont dans la dernière. Le Modèle montre, sous « Disponible pour les dépenses », la somme des
  enveloppes et le « Disponible après dépenses » (≈ par jour). Sous les dépenses courantes, une seconde ligne
  « Enveloppe » sous les totaux (s'il y en a au moins une) ; un total est vert dans son enveloppe (≤), rouge au-delà
  (la première colonne compte les chèques repas utilisés). JSON : `"Envelopes": { "Courses": 400 }` après
  `Categories` (modèle et mois), écrit seulement s'il y a une enveloppe ; l'app Windows ignore cette propriété à la
  lecture mais la perd si elle enregistre. Grille : `GridModel::footer_rows`, `footer_at`, `footer_style`.
* **Réserves** (17/12, Korin seulement pour l'instant) : l'argent mis de côté sur un compte d'épargne pour des
  factures espacées (ex. 80 € par mois pour l'eau, facture de 240 € par trimestre). Une charge fixe cochée
  « Réserve » (colonne du mois et du Modèle) y met ce qui est payé (`paid`, ou la dépense si la ligne est réglée) ;
  son libellé est le nom de la réserve. Les dépenses courantes ont une colonne « Réserve » (liste déroulante avec ce
  qu'il reste dans chacune) : une ligne liée à une réserve y puise si son montant est négatif (le virement depuis
  l'épargne, −240) et y met de côté s'il est positif. Elle compte dans les totaux comme toute opération du compte
  courant : la facture (+240, dans sa colonne) et le virement (−240, même colonne) s'annulent, les deux restent
  visibles (choix de l'utilisateur, 17/12 ; une première version sortait la facture des totaux). Au pied de la
  colonne, le total des lignes liées. Le solde = départ + mis de côté − utilisé, sur tous les mois (`reserves_of`). Le
  « Reste disponible (réel) » ne change pas : l'épargne est un autre compte. Dialogue « Réserves… » (Mois, Ctrl+R,
  menu de la grille) : Mis de côté, Utilisé, Reste, et le solde de départ à saisir ; sous les dépenses courantes,
  « Réserves — Eau : 110,00 € ». Banque : un groupe « Réserves (virement de l'épargne) » dans « Classer dans » ; le
  virement classé dans « Réserve : Eau » devient une ligne liée (−240), dans la colonne de l'opération qui fait la
  paire (même montant de l'autre côté, à 10 jours au plus, classée dans une colonne), sinon celle du nom de la
  réserve, sinon la dernière ; il n'est pas retenu en règle (le compte d'épargne sert à toutes les réserves).
* **Puiser dans la réserve, charges périodiques** (17/12) : sur une charge (la facture d'eau, 240), « Puiser dans la
  réserve… » (menu Lignes, menu de la ligne) demande combien prendre dans sa réserve (celle du même nom, sinon au
  choix ; par défaut ce qu'il y reste, au plus la facture) et ajoute juste sous elle « Eau (réserve) », un revenu à
  recevoir (le virement depuis l'épargne) cochée « Réserve » : seule la différence (80) pèse sur le compte courant, et
  le « Reste disponible » attend le virement comme un revenu pas encore reçu. Une ligne cochée « Réserve » est donc une
  mise de côté si c'est une dépense, une ponction si c'est un revenu ; « Eau (réserve) » compte pour la réserve
  « Eau » (`reserve_name`). Dans le Modèle, une charge peut être **périodique** : colonnes « Tous les » (mois) et
  « Échéance » (la prochaine facture, ex. 3/2027 ; « 3 » : le prochain mars) ; le Modèle n'en compte que la part du mois
  (240 / 3 = 80). Nouveau mois : hors échéance, une ligne « Eau » de 80 cochée Réserve ; le mois de l'échéance (le mois
  du milieu de la période), la facture de 240 et « Eau (réserve) » de 160 (la part des autres mois) : le net du mois ne
  bouge pas. À la synchro, le virement classé dans « Réserve : Eau » règle la ligne « Eau (réserve) » du mois s'il y en
  a une. « Copier ce mois dans le modèle » garde les charges périodiques du modèle et saute les lignes « (réserve) ».
  JSON : `"Period": 3, "Due": "2027-03"` sur une ligne du modèle. Largeurs du modèle : `model3=` dans budget.ini.
  JSON : `"Reserve": true` sur une ligne, `"Reserve": "Eau"` sur une dépense, `"Reserves": { "Eau": 100 }` (soldes de
  départ) à la racine, chacun seulement s'il sert.
* **La banque, par Enable Banking** (14/11 ; `Bank/` de l'app Windows, ici `bank.h` et `bankui.h`) : accès en lecture
  au compte (open banking PSD2). Menu **Banque** : **Synchroniser la banque** (F5, ou le bouton de l'onglet Soldes et
  résumé) met le solde réel dans le suivi du mois, puis montre ses nouvelles opérations à classer : un poste fixe (le
  montant s'ajoute à « Déjà payé », un remboursement s'en retire), une colonne des dépenses courantes, Ignorer, ou à
  classer plus tard ; « Retenir » garde le mot-clé (ex. COLRUYT) pour les fois suivantes. Les opérations en attente à la
  banque ne sont proposées qu'une fois comptabilisées. **Réglages de la banque…** : l'identifiant de l'application
  Enable Banking, sa clé privée (.pem), l'adresse de retour, la banque et le pays, l'accès (relier, oublier), les règles.
  - Le fichier : `banque.json` à côté de `budget.json`, **le même que sous Windows** (mêmes champs, dates écrites
    comme `DateTime.Now`, mêmes clés d'opérations « id:… » ou « h:… » à empreinte SHA-256) : un accès relié sous
    Windows sert tel quel ; une opération classée d'un côté n'est plus proposée de l'autre. La clé .pem : son chemin,
    sinon le même nom dans HOME:/budget (le chemin de Windows n'existe pas ici).
  - Relier le compte : la page de la banque s'ouvre dans Jet s'il est installé (le retour sur http://localhost:… est
    écouté par l'app), sinon l'adresse se copie vers un autre appareil et l'adresse de retour (« code= ») se colle.
  - Le client : JWT RS256 signé par OpenSSL, HTTPS de PocketQI (`../pocketqi/http.h`, certificats du système),
    réponses lues par le JSON de `model.h`. Requêtes bloquantes (quelques secondes, message dans la barre d'état).
  - Classer (23/11, à la demande de l'utilisateur : « pas de drop down affiché ») : la cellule « Classer dans » est une
    **liste déroulante** (une flèche ▾ à droite). Un clic (ou un toucher) sur la cellule, Alt+Bas ou F4 l'ouvre ;
    Menu, Maj+F10 et le clic droit aussi. Elle montre d'un coup les postes fixes, puis les colonnes des dépenses
    courantes, chacun sous son titre, puis « Autres choix » (Ignorer, à classer plus tard), le choix actuel coché ;
    flèches, Page, Début / Fin, Entrée ou Tab pour choisir, Échap ou F4 pour fermer, la molette fait défiler. Taper
    le nom (« Orange », « Courses », « plus tard ») marche toujours, avec la complétion. La liste est dessinée par la
    grille elle-même (`grid.h` : `GridModel::has_choices`, `choices`, `choose`), dans sa vue, sans fonction de kit
    nouvelle ; la même dans la colonne « … classer dans » des règles (Réglages de la banque). Avant, la liste ne
    venait que du clic droit ou de la touche Menu, en deux menus de suite (`ui_popup_local`), sans rien à l'écran qui
    le dise : au doigt (PocketTerm) ou sans touche Menu, rien ne s'ouvrait. Essayé sous Linux seulement
    (`linux-ports/`), pas sous Korin.
  - Corrigé en même temps : la complétion d'un libellé accentué (« me » tapé, « Médical » proposé) coupait le « é »
    (« meddical »).
  - Essais : `--bank-api URL` (un faux serveur), `--bank-follow` (l'autorisation suivie sans navigateur) ;
    `tools/budget/banktest.cpp` sur le PC.
* **Les calculs** (`Calc.cs`) : formule pour formule. Montants en dix-millièmes entiers (le `decimal` de C#), prorata en
  double, arrondi loin de zéro à l'affichage comme `N2`.
* **La saisie** (`GridKit.cs`) : `12,50`, `1 234,56 €`, `22*8`, `=50+30` ; `+75` dans « Déjà payé » s'ajoute, et la
  ligne se coche quand le montant est atteint ; dates `7` (jour dans la période), `7/11`, `07/11/2026`.
* **Le stockage** (`Storage.cs`) : le JSON de System.Text.Json (PascalCase, `WriteIndented`, dates
  `yyyy-MM-ddT00:00:00`, `Planned` et `Remaining` écrits aussi), écriture dans un `.tmp` puis renommage, une copie par
  jour. Enregistrement 0,7 s après la dernière modification et à la fermeture. Un fichier illisible n'est jamais touché.
* **Les écrans** : la barre (mois, Nouveau mois, période, Modèle…), les quatre indicateurs, la grille des charges
  (Réglé, Jour, Libellé, Revenu, Dépense, Déjà payé, Reste à payer, Ch. repas, puis la ligne des sommes ; réglées
  grisées, non réglées en gras, paiement partiel en orange), le suivi (soldes, jours couverts, Budget initial /
  Prévision / Réel), les dépenses courantes (complétion des libellés, totaux par catégorie avec les chèques repas dans
  la première, total, moyenne par jour, tri par date), le dialogue du modèle, Enregistrer un paiement.

## Sous Linux

Budget se construit aussi pour Linux (Fedora), sans changer ses sources : `linux-ports/` (`make`, `bin/budget`,
paquet `korin-budget`), UIKit sur GTK 4, `HOME:/budget` dans `~/Korin/budget`, la page de la banque dans le
navigateur du système, la clé et la session dans le trousseau du bureau (libsecret). Voir `linux-ports/README.md`.

## Ce qui change pour Korin

* **800 x 600** : l'écran Windows met tout côte à côte. Ici, les indicateurs restent en haut et le reste va dans trois
  onglets en capsule (`ui_segmented`) : **Charges** (Ctrl+1), **Dépenses courantes** (Ctrl+2) et **Soldes et résumé**
  (Ctrl+3 ; soldes banque et ch. repas, jours couverts, Budget initial / Prévision / Réel), pour laisser aux deux
  grilles toute la hauteur ; Ctrl+B va aux soldes, Ctrl+G revient à la grille des charges. La fenêtre
  s'ouvre agrandie sur un écran de 1024 de large ou moins ; la barre du haut laisse `FRAME_CAP_W` libre.
* **La grille** (`grid.h`), à la manière du tableur : une `ui_view` avec en-têtes de colonnes et de lignes, ligne
  nouvelle « * », saisie dans la cellule. Clavier : flèches, Début / Fin (Ctrl : coins), Page ; Tab / Maj+Tab ; Entrée ;
  taper remplace, F2 modifie, Retour arrière vide, Échap annule ; Espace coche ; Suppr vide la cellule ; **Inser** insère
  une ligne au-dessus, **Ctrl+Suppr** la retire ; Ctrl+C / Ctrl+V (blocs d'Excel, tabulations) ; Menu ou Maj+F10 : le
  menu de la ligne ; Ctrl+Tab sort de la grille. Souris : clic, double-clic, bouton droit, **bord d'un en-tête glissé :
  la largeur** (gardée dans `budget.ini`), molette.
* **Menus** : Fichier (Dossier des données), Mois (Nouveau Ctrl+N, Supprimer, précédent / suivant Ctrl+PgPréc /
  Ctrl+PgSuiv, Période, Catégories…, Modèle… Ctrl+M, Copier dans le modèle), Lignes (Paiement Ctrl+P, Payé Ctrl+D, Non
  payé Ctrl+U, Insérer, Supprimer, Trier), Présentation (Ctrl+1, Ctrl+2, Soldes Ctrl+B, Retour au tableau Ctrl+G).
  Entrée dans un champ passe au suivant.
* Le menu déroulant des mois ne montre que le nom quand la place manque (la période est dans les deux champs à côté).
* Arguments : `--today AAAA-MM-JJ` et `--month Novembre` (le mois montré au départ), pour les essais.

## Essayé

* **Calculs** : `calctest` sur le `budget.json` réel et sur sa sauvegarde du 7/11, comparé au `Calc.cs` d'origine
  compilé par dotnet : mêmes chiffres. Sur la sauvegarde, novembre 2026 au 07/11/2026 : reste à payer 160,00 €,
  prévision 435,70 €, réel −4,67 €, −0,67 €/jour, écart −440,37 €, dépenses courantes 1 088,10 € et 68,01 €/jour.
  Aller-retour JSON identique ; le fichier écrit sous Korin, relu par `Models.cs` / `Calc.cs`, redonne les mêmes chiffres.
* **Sous QEMU, en 800 x 600** (`kernel8_800.img`) : les chiffres ci-dessus à l'écran ; saisie d'une ligne, `22*8`,
  paiement partiel puis `+76` qui coche la ligne, refus d'un montant invalide (contour rouge), insertion et suppression
  de ligne, menu contextuel, largeur d'une colonne à la souris, complétion « Col » → « Colruyt », date `7`, Ctrl+P,
  Ctrl+B, Ctrl+M (dialogue du modèle), Ctrl+N (Décembre 2026 depuis le modèle), Ctrl+PgPréc / PgSuiv,
  enregistrement automatique et copie du jour.
* **Case « Utiliser »** : `calctest` sur un fichier écrit par `Models.cs` avec une ligne décochée (nouveau mois sans
  elle, aller-retour identique) ; sous QEMU, Espace sur la case de Salaire puis de Maison (totaux mis à jour, lignes
  grisées), Enregistrer le modèle, Ctrl+N : janvier 2027 sans ces deux lignes ; le fichier écrit par Korin relu par
  `Models.cs` donne les deux lignes décochées. Sous Windows : compilé, JSON vérifié, dialogue pas ouvert à l'écran.
* **Ligne des chèques repas** : sous QEMU, 176,00 € sur novembre (le « dont ch. repas » des totaux), x, Suppr et
  Ctrl+Suppr sans effet sur elle. Sous Windows : compilé, pas regardé à l'écran.
* **Exceptionnelles, écart, catégories** : `calctest` donne les chiffres du `Calc.cs` d'origine (236,18 € pour 7 dépenses,
  51,38 €/jour sans elles, écart −427,24 € et −191,06 € sans elles) ; sous QEMU, case cochée par Espace, tuile Écart, bouton
  Catégories du mois qui ouvre le dialogue du mois. Sous Windows : compilé, pas regardé à l'écran.
* **Ligne des sommes** : sous QEMU (800 x 600), sommes des charges (3 938,63 / 2 823,84 / 165,00 / 222,63, comme la
  ligne des totaux) et des dépenses (289,31 avec les 176,00 de ch. repas… 475,41 d'exceptionnelles), poignée tirée
  jusqu'au bout : grille et sommes défilent ensemble. Sous Windows : capture `--capture` (1500 x 900, rien d'écrit),
  sommes alignées et barre sous les sommes des dépenses.
* **Banque** (contre le faux serveur d'Enable Banking des essais de l'app Windows, aucune donnée réelle) :
  `banktest` sur le PC (normalisation et mots-clés, banque trouvée, autorisation, state refusé s'il diffère, session,
  solde ITAV, deux pages d'opérations, classement, banque.json relu à l'identique) ; le banque.json écrit par Korin lu
  par `BankStore.cs`, puis celui réécrit par Windows relu par Korin, qui ne propose plus que l'opération non classée.
  Sous QEMU (800 x 600, faux serveur sur 10.0.2.2) : F5 sans réglages → Réglages, Relier mon compte (suivi par
  `--bank-follow`) → « Relié », Enregistrer, F5 → solde 1 210,10 €, six opérations (Orange, Hello Fresh, Luminus
  reconnus par leurs postes), « courses » et « hello » tapés, Appliquer : Orange 146,00 € payés, Colruyt 45,20 € en
  Courses, cinq règles et cinq opérations vues dans banque.json. Pas essayé : la vraie API, Jet, l'écoute du retour
  local, plusieurs comptes, le PC (construit seulement).

## Pas essayé, ou qui reste

* **Rien sur le vrai Pi** (tactile, clavier du PocketTerm, vitesse de la carte).
* Le **pavé numérique** ne donne aucun caractère sous QEMU (à voir sur le Pi : les chiffres de la rangée du haut
  marchent).
* `ui_menu_key` ne lit que lettres, chiffres et F1-F12 : « Ctrl+PgUp » y serait pris pour Ctrl+P. Inser, Ctrl+Suppr,
  Ctrl+PgPréc / PgSuiv sont donc traités par la grille et la boucle, et écrits dans le libellé du menu, pas dans sa
  colonne des raccourcis.
* Pas encore essayés : Ctrl+V d'un bloc venu d'Excel, Catégories…, Copier ce mois dans le modèle, Supprimer ce mois,
  modifier la période, mode poche.
* Pas d'annuler / rétablir (l'app Windows non plus) ; pas de `lang-en.txt` (les textes passent par `TR`).
* Comme sous Windows, le mois montré au départ est le dernier créé, pas celui d'aujourd'hui.
* Pas de sélection de plusieurs lignes : « Marquer comme payé » agit sur la ligne courante.
