# Korin Arcade : refonte de l'économie

28/12/2026. État : **réalisée** le même jour (étapes 0 à 5), publiée pour le PC en 1.1.0 ; ce texte est l'étude d'origine, la partie 12 dit ce qui
a été décidé et ce qui a changé. Demande de l'utilisateur : des salaires périodiques, une puissance
électrique limitée qu'on fait augmenter, des factures, un stock du snack commandé à des fournisseurs, et la suite dans le même
esprit. Code lu : `src/apps/korinarcade` (1.0.1). Mesures : le joueur automatique, voir l'annexe.

## 1. En bref

- **Une seule économie, refaite pour tous**, qui s'ouvre étoile par étoile, avec une **aide de gestion** qu'on coche ou décoche
  quand on veut. Pas de « mode Gérant » séparé (partie 3).
- **Des factures chaque semaine de jeu** (35 minutes), pas chaque mois (partie 4).
- **Même dépense totale qu'aujourd'hui**, mais elle devient visible, regroupée et négociable. Avec les nombres proposés, le bot
  dépense autant qu'avant (41 % de sa recette, contre 43) et arrive à la 3ᵉ étoile au jour 28 au lieu de 23.
- **La puissance est la meilleure des nouvelles idées** : elle donne une limite qui se voit, et c'est la cuisine qui la fait
  sauter la première, à la 2ᵉ étoile.
- **Le stock est la plus risquée** : l'utilisateur jugeait les stocks détaillés « poussifs » dans son propre document de
  conception. On le garde à six denrées et une commande type, qui se renouvelle seule.
- Les personnages, les gestes et le rythme d'une journée ne changent pas. Tout ce qui est neuf passe par quelqu'un qu'on voit
  venir : le livreur, l'électricienne, la factrice.

## 2. L'économie actuelle

### 2.1 Ce que fait le code

| Point | Vérifié dans le code |
|---|---|
| Journée | 300 s (`DAYLEN`), de 10 h à 22 h, puis le bilan |
| Salaires | payés chaque soir (`endDay`) ; Animateur 38, Technicien 48, Cuisinier 44, Créateur 85, +35 % par niveau |
| Courant et entretien | chaque soir, 1 à 2,5 % du **prix d'achat** des objets branchés (`Def::power`), même en panne ou sans client |
| Puissance | aucune limite ; `EV_POWER` est une coupure tirée au sort |
| Ingrédients | payés au plat servi (`serveOne`), sans stock ; `Hall::stock` contient les machines rangées |
| Pièces du bâtiment | **achetées**, sans loyer |
| Manque d'argent | rien ne se passe : la caisse peut être négative. Gilda prête 400 × étoile² + 100 × niveau, un prêt à la fois |

Trois défauts trouvés en chemin :

1. **Le jour de l'embauche est payé deux fois** : `hire ()` paie le salaire, `endDay ()` le repaie le soir. Au jour 7 d'une
   partie, deux employés à 82 par jour coûtent 164.
2. **Relancer les disjoncteurs donne de l'expérience** (`endEvent`). Sans conséquence tant que la coupure est tirée au sort ; ce
   serait une mine à expérience le jour où le joueur peut la provoquer.
3. **La boule surprise et le photomaton perdent de l'argent** ou presque, et rien ne le dit au joueur (tableau 2.3).

### 2.2 Ce que mesure le bot

Quatre parties de 100 jours. Moyennes par jour, selon l'étoile en cours :

| Étoile | Recette | dont snack | Ingrédients et lots | Salaires | Courant et entretien | Charges fixes / recette | Clients | Machines | Employés |
|---|---|---|---|---|---|---|---|---|---|
| 1 | 980 | 9 % | 12 | 21 | 93 | 12 % | 44 | 11 | 0,4 |
| 2 | 4 061 | 25 % | 367 | 231 | 558 | 19 % | 144 | 31 | 4,6 |
| 3 | 7 937 | 31 % | 974 | 590 | 1 949 | 32 % | 227 | 51 | 10 |
| 4 | 13 860 | 26 % | 1 632 | 1 062 | 3 718 | 34 % | 267 | 61 | 15 |

Étoiles atteintes, sur huit parties : la 2ᵉ au jour 7,6 en moyenne (6 à 10), la 3ᵉ au jour 23 (21 à 25), la 4ᵉ vers le jour 65
(60 à 73 ; une partie n'y est pas arrivée en 130 jours). La 5ᵉ, quand elle vient avant le jour 130, est au jour 122 à 125, soit
11 heures.

Ce qu'il faut en retenir :

- **Les charges existent déjà, et sont lourdes.** À partir de la 3ᵉ étoile, un tiers de la recette part chaque soir dans deux
  lignes du bilan sur lesquelles le joueur ne peut rien. Ajouter des factures par-dessus casserait le jeu : il faut **remplacer**.
- **Le « courant » est surtout un impôt sur le prix des machines.** À 2 % par jour, une machine recoûte son prix tous les
  50 jours, qu'elle serve ou non.
- **Les salaires pèsent peu** (6 à 8 % de la recette dès la 2ᵉ étoile) : embaucher n'est jamais une vraie question, c'est le plafond d'équipe qui
  décide.
- **Le snack est la machine la plus rentable** : 1 190 par jour et par comptoir à la 3ᵉ étoile, avant ingrédients et cuisinier,
  contre 164 pour la meilleure borne ordinaire. Il peut porter un système de plus.

### 2.3 Ce que rapporte une machine

Par jour, à la 3ᵉ étoile, courant et entretien actuels déduits :

| Machine | Parties | Recette | Courant et entretien | Net |
|---|---|---|---|---|
| Rareté restaurée | 12,6 | 370 | 60 | **310** |
| Rue de la Baston | 19,8 | 183 | 19 | **164** |
| Table du bar | 15,4 | 187 | 43 | 144 |
| Air hockey | 12,1 | 105 | 33 | 72 |
| Cosmo Blaster | 7,1 | 32 | 5 | 27 |
| Dance Fever | 4,9 | 91 | 70 | 21 |
| Grand Prix (peu de données) | 4,5 | 127 | 112 | 15 |
| Boule surprise | 1,3 | 7 | 10 | **−3** |
| Photomaton | 2,6 | 31 | 46 | **−15** |

Le bot n'est pas un bon joueur : il empile les machines et sa réputation baisse à la 3ᵉ étoile (de 3,8 à 3,0 dans une partie). Ces nombres servent à
comparer deux règles, pas à prédire une vraie partie.

## 3. Mode séparé ou refonte pour tous ?

| | Mode Gérant séparé | Refonte pour tous |
|---|---|---|
| Le jeu qui plaît aujourd'hui | intact | change, mais peu dans les deux premières heures |
| Équilibre | deux, à régler et à revérifier à chaque ajout | un seul |
| Code | chaque règle en double (`endDay`, `serveOne`, bilan, quêtes) | une seule règle |
| Le joueur | doit choisir avant de connaître le jeu | découvre au fil des étoiles |
| Contenu futur (quêtes, médailles, conseils) | à écrire pour deux règles | écrit une fois |

**Recommandation : la refonte pour tous, avec une « aide de gestion ».** Je reviens donc sur ma proposition de mode séparé. Ce qui
protège le joueur tranquille n'est pas un autre jeu, c'est quelqu'un qui fait le travail à sa place :

- **Aide cochée** : commandes, paiements et augmentations de puissance se font seuls, au tarif normal. Une surcharge fait
  clignoter les néons, sans couper. On ne perd que de l'optimisation, jamais du plaisir.
- **Aide décochée** : on décide de tout, et on gagne ce que l'aide laisse sur la table (remises, invendus, abonnement trop large).
- Le réglage se change en cours de partie, dans « Bilan et prix ». Il n'enlève ni quête, ni médaille.
- Il est proposé à la création : « Je gère tout » ou « Gilda m'aide ». Le premier est coché d'office pour une nouvelle partie, le second
  pour une partie d'avant la refonte.

## 4. Chaque semaine ou chaque mois ?

| | Semaine (7 jours, 35 min) | Mois (30 jours, 2 h 30) |
|---|---|---|
| Nombre de factures jusqu'à la 5ᵉ étoile (jour 122) | 17 | 4 |
| Première facture | jour 7, à la 1ʳᵉ étoile, pour environ 1 500 | jour 30, déjà à la 3ᵉ étoile |
| Montant à la 3ᵉ étoile | environ 1,8 jour de recette | environ 50 000 d'un coup, 7 à 8 jours de recette |
| Une erreur | se corrige la semaine suivante | peut ruiner deux heures de jeu |

**Recommandation : la semaine.** Le jeu bat déjà à ce rythme : Mégafun le dimanche, le marché le lundi. Pour garder le mot de
l'utilisateur, la première facture d'un nouveau mois (toutes les quatre semaines) peut s'accompagner d'un **bilan du mois**, sans rien
à payer de plus.

## 5. Les systèmes

### 5.1 L'électricité

**Règle.** Chaque machine a une puissance en kVA. Elle la prend entièrement quand on joue, 30 % en veille, rien éteinte. S'y ajoute
l'éclairage, selon la surface. Le total se lit sur une jauge ; la limite est celle du contrat.

| kVA | Machines |
|---|---|
| 0 à 0,1 | baby-foot (0), billard, boule surprise, néons, lampadaire |
| 0,3 à 0,6 | bornes, flippers, pinces et jeux d'adresse, distributeur, photomaton, jeux du studio et raretés (0,4) |
| 0,8 à 1,2 | air hockey, cascade de jetons, pop-corn (1,2), glaces, frigo, fontaine à sodas, serveur, tambours, guitares |
| 1,5 à 1,8 | bowling, danse, descente à ski, Grand Prix, moto |
| 2,5 à 5 | arène virtuelle (2,5), karaoké (2,5), cockpit (3), **fourneau (4), four (5)** |
| 0,8 par 100 cases | éclairage et ventilation |

**Les contrats.** L'idée vient d'[ORES](https://www.ores.be/particulier/augmenter-puissance) : on demande, on reçoit un devis, on
attend, on paie un abonnement plus cher. Les paliers imitent des calibres de disjoncteurs courants ; prix et délais sont **ceux du
jeu**. Dans le jeu, le gestionnaire du réseau s'appelle autrement (« Le Réseau »), sans marque réelle.

| Contrat | Limite | Devis | Abonnement par semaine | Quand le bot en a besoin |
|---|---|---|---|---|
| 1 | 9,2 kVA | (d'origine) | 110 | 1ʳᵉ étoile : pointe à 7,7 au plus |
| 2 | 17,3 | 430 | 210 | 2ᵉ étoile, à l'arrivée du fourneau |
| 3 | 27,7 | 690 | 330 | 2ᵉ étoile, four compris, tout juste (pointe à 28) |
| 4 | 43,6 | 1 090 | 520 | 3ᵉ étoile |
| 5 | 55,4 | 1 385 | 665 | 3ᵉ étoile, pointe à 55 au plus |
| 6 | 80 | 2 000 | 960 | 4ᵉ étoile, pointe à 76 au plus |
| 7 | 110 | 2 750 | 1 320 | la scène, les simulateurs, la 5ᵉ étoile (non mesuré) |

- **Énergie** : 1,5 pièce le kWh, de 35 kWh par jour (1ʳᵉ étoile) à 620 (4ᵉ).
- **Délai** : deux jours. Une électricienne passe le matin et change le compteur.
- **Surcharge** : au-delà de 100 %, la jauge rougit et les néons tremblent. Après 12 secondes (2 à 3 au-delà de 125 %), **ça
  disjoncte** : la scène des trois disjoncteurs, déjà dans le jeu. Le tableau propose alors « éteindre les plus gourmandes ».

**Mesuré.** En demandant l'augmentation à 80 % de charge, le bot disjoncte environ une fois par semaine à la 2ᵉ étoile, plus ensuite.
En attendant trois disjonctions pour se décider, quatre à cinq fois par semaine. La limite se sent donc au bon moment, sans harceler
qui la surveille.

**Réduire la charge**, par ordre d'arrivée :

| Moyen | Effet | Étoile |
|---|---|---|
| Interrupteur sur la fiche d'une machine | plus rien à payer, plus de clients non plus | 1 |
| Éclairage LED, par pièce | éclairage divisé par deux ; peu de kVA, mais du charme (+1) | 2 |
| **Veille automatique** | veille de 30 à 12 % : près d'un cinquième d'énergie en moins, mesuré à la 2ᵉ étoile | 3 |
| Ombrières solaires sur le parking | jusqu'à 6 kVA vers midi, rien le soir, moitié moins sous l'averse | 3 |
| Batterie | rend le soir ce que le soleil a donné, tient une coupure de quartier | 4 |

**Les décisions que cela crée** : un simulateur ou quatre bornes pour la même puissance ; le four maintenant, ou après
l'électricienne ; lancer un tournoi quand la jauge est à 90 %. **À corriger pendant le réglage** : le devis est trop bon marché à
partir de la 3ᵉ étoile (1,2 % de la recette du bot en tout). Essayer le double ou le triple pour les paliers 4 à 7.

### 5.2 Le stock du snack

**Règle.** Six denrées, partagées entre les plats. Les recettes retombent exactement sur les frais actuels (`Dish::cost`) : la
marge du snack ne bouge pas.

| Denrée | Prix | Se garde | Caisse | Plats |
|---|---|---|---|---|
| Boulange (pain, pâte, maïs) | 1 | 12 jours | 60 | hot-dog, donut, nachos, burger, pizza, gaufre, tacos |
| Sucre et sirops | 1 | 30 jours | 60 | soda, donut, milk-shake, gaufre, glaces, coupe, ribs |
| Fruits et légumes | 1 | 5 jours | 60 | frites (3), burger, pizza, tacos, sushis, coupe |
| Viande | 2 | 4 jours | 60 | hot-dog, burger, tacos (3), ribs (9) |
| Crémerie | 2 | 5 jours | 60 | nachos, burger, milk-shake, pizza, gaufre, glaces, coupe |
| Poisson | 7 | 2 jours | 20 | sushis (2) |

Exemples : burger = 1 boulange, 1 viande, 1 crémerie, 1 légume, soit 6, comme aujourd'hui. Pizza = 2, 2 crémerie, 2 légumes, soit 8.

- **Volumes** : 100 plats par jour à la 2ᵉ étoile, 140 à la 3ᵉ ; le bot reçoit environ 9 caisses par jour. C'est le bon ordre de
  grandeur pour un livreur qu'on regarde travailler.
- **Place** : le comptoir garde 8 caisses, une étagère 8 de plus, le grand frigo 8 de plus (il sert donc deux fois). Les denrées
  fraîches demandent un frigo au-delà de quatre caisses.
- **Rupture** : les plats concernés se grisent sur l'ardoise, le client en choisit un autre. Il ne râle que si la carte est vide.
- **Distributeur, pop-corn et glaces** restent hors du système : ils servent de secours.

**Trois fournisseurs**, un visage chacun :

| | Prix | Arrive | Particularité |
|---|---|---|---|
| **Le grossiste** | −15 % | le surlendemain | quatre caisses au moins |
| **Le marché du quartier** | normal | le lendemain à 10 h | se garde un jour de plus, clients un peu plus contents |
| **Flash** | +40 % | dans l'heure de jeu (25 s) | pour rattraper une rupture |

**La commande type** évite la corvée. On fixe une fois par denrée « garder deux jours d'avance » et un fournisseur ; la commande part
seule chaque soir. Le joueur n'y revient que pour changer la carte, préparer un événement ou profiter d'une promotion. Elle est là
**dès la première commande**, pas en récompense.

**Mesuré.** Avec deux jours d'avance, les invendus sont de 1 à 2 % ; avec trois ou quatre jours, 5 % de la viande. La péremption
pénalise donc l'excès, pas le jeu normal. Environ deux plats en rupture par semaine à la 2ᵉ étoile, moins d'un à la 3ᵉ, quand les ventes montent vite.

**Les décisions** : une carte courte qui partage ses denrées, ou une carte chère qui demande du poisson ; stocker avant la canicule ;
le grossiste contre le risque de rupture.

### 5.3 Les factures et la trésorerie

| Facture | Calcul proposé | Remplace |
|---|---|---|
| **Salaires** | les sept journées de travail | le paiement du soir |
| **Électricité** | énergie + abonnement | une moitié de `Def::power` |
| **Entretien** | 1 % du prix des machines par jour | l'autre moitié |
| **Charges du bâtiment** | 6 par case et par semaine (480 pour le garage, 3 430 pour tout) | nouveau |
| **Fournisseurs** | payés à la commande ; en fin de semaine à partir de trois semaines sans retard | les ingrédients au plat |
| **Assurance** | un contrat facultatif (5.5) | nouveau |

Pas de « loyer » : les pièces sont **achetées**, un loyer contredirait l'histoire et les prix. Des charges (eau, chauffage, taxes) donnent
le même poids. Gilda peut les remettre en main propre.

- **Le rythme** : la factrice passe le **lundi matin**, échéance le **vendredi soir**. Un bouton « Tout payer » ; le paiement
  automatique est coché d'office.
- **En retard** : rappel le samedi (+5 %), puis une conséquence **drôle et réversible** : l'équipe se met en grève avec des pancartes,
  Le Réseau bride le compteur à 9,2 kVA, le fournisseur ne livre plus. Jamais de fin de partie.
- **La trésorerie prévue** : une seule courbe sur sept jours, avec les factures en drapeaux. Dans la pastille d'argent, un petit
  « dont 4 200 à garder ».
- **Le prêt de Gilda doit suivre** : 4 800 à la 3ᵉ étoile, pour une facture de 8 000 à 20 000. Le monter à une semaine de charges.

**Mesuré.** Montant hebdomadaire hors denrées, chez le bot : environ 1 500 la première semaine, 4 000 à 7 500 à la 2ᵉ étoile, 8 000 à
20 000 à la 3ᵉ, 20 000 à 35 000 à la 4ᵉ, soit **22 à 37 % de la recette**. Il paie toujours, à condition de mettre de côté. Un premier
bot qui dépensait sans prévoir descendait à −13 000 : c'est la raison d'être du « à garder ».

### 5.4 La rentabilité

- **Sur la fiche** : recette, énergie, entretien, **net du jour**, et recette par kVA.
- **Dans le bilan** : les trois vedettes et la **lanterne rouge**, avec un conseil de Gilda (« Ton photomaton te coûte 15 par jour »).
- Une vue de la salle en couleurs, du rouge au vert, sur une touche. C'est l'outil qui rend tout le reste lisible.

Au passage, remonter le prix de la partie de la boule surprise et du photomaton, ou leur donner un effet propre.

### 5.5 Aller plus loin

Retenu, dans cet ordre :

1. **L'intendant**, cinquième métier à la 3ᵉ étoile, hors du plafond d'équipe. Il fait ce que fait l'aide, mais mieux avec
   l'expérience : il négocie (−3 % par niveau) et prévient avant la rupture. Salaire : 95 par jour.
2. **Les contrats**, à la 3ᵉ étoile, à cocher : assurance (3 % des factures, rembourse les denrées perdues et les amendes) ; tarif
   de nuit (énergie −20 % après 18 h, +15 % avant) ; énergie verte (+10 %, réputation un peu plus haute).
3. **La confiance d'un fournisseur** : des semaines sans retard ouvrent le paiement différé, puis des promotions.
4. **Des événements de gestion** : promotion sur la viande, grève des transports, alerte du réseau (« réduisez à 70 % jusqu'à 19 h
   contre une prime »).

Écarté :

| Idée | Pourquoi |
|---|---|
| Horaires, fatigue, congés de l'équipe | gestion de fiches, déjà refusée à la conception |
| TVA, amortissements, comptabilité complète | aucun choix intéressant |
| Prix libres | les trois crans marchent et changent le public |
| Stock détaillé des lots et des pièces détachées | le même système trois fois |
| Faillite | contraire au ton du jeu |

## 6. Amusant ou corvée ?

| Système | Ce qui amuse | Le risque | La parade |
|---|---|---|---|
| Puissance | frôler le rouge, voir tout s'éteindre | surveiller une jauge | alerte à 85 % seulement ; l'effet se voit à la pose |
| Stock | le camion, la carte bien pensée | recommander chaque soir | commande type dès le départ ; six denrées |
| Factures | la fierté de tout payer, le suspense | une pile de fenêtres | une seule enveloppe, un bouton, paiement automatique |
| Rentabilité | trouver la lanterne rouge | un tableau de chiffres | couleurs dans la salle, une phrase de Gilda |

**Trois garde-fous**, à vérifier à chaque étape : moins de **deux gestes de gestion par journée** en régime normal ; aucune fenêtre
qui s'ouvre seule pendant la journée ; rien à lire avant d'agir (l'ardoise grisée, la jauge rouge et la pancarte suffisent).

**Le déblocage** :

| Moment | Ce qui s'ouvre | Qui l'explique |
|---|---|---|
| Jours 1 à 6 | rien de neuf : le jeu d'aujourd'hui ; le compteur est au mur | — |
| Jour 7 | la première enveloppe | Gilda, qui paie la moitié |
| Le comptoir du snack (niveau 5) | la réserve, le marché du quartier, la première livraison offerte | Marcel |
| 2ᵉ étoile | augmentation de puissance, grossiste, Flash, LED | Isa |
| 3ᵉ étoile | intendant, contrats, veille automatique, solaire, vue de rentabilité | Zoé |
| 4ᵉ étoile | batterie, paiement différé, alertes du réseau | Barnabé, jaloux |

## 7. La mise en scène

Le plaisir de l'utilisateur vient des personnages « qui vont et viennent » : chaque règle a le sien.

| Scène | Modèles | État |
|---|---|---|
| **Le livreur** : camionnette dans la rue, 2 à 10 caisses portées jusqu'au comptoir | `van`, `pallet`, icônes `i_truck` et `i_box` ; `worker` ; pose `PO_CARRY` | **déjà dans le paquet** ; `vanX` est prévu dans `world.h`, jamais utilisé ; l'arrêt du bus sert d'exemple |
| Caisses de denrées visibles, qui montent et descendent | caisses ouvertes par denrée | à prendre dans KayKit Restaurant Bits (à vérifier dans l'archive), sinon boîtes et `f_…` |
| **L'électricienne** et le compteur | `worker` (Isa), `cone` | présents ; **compteur et armoire à faire** en primitives, comme `server` |
| Disjonction | panneau des disjoncteurs, éclairage de coupure, sons `powerdown` et `powerup` | **déjà faits** |
| Néons qui tremblent, machine éteinte | l'écran sombre d'une panne de courant | à relier dans `world.cpp` |
| **La factrice** le lundi | `girl_…` ou `man_…`, avec sacoche et casquette | variante à faire, comme la toque du cuisinier |
| Grève : pancartes devant la porte | `host`, `cook`, `worker` | pancarte à faire |
| Ombrières solaires | le parking à l'ouest, déjà dessiné | à faire en primitives |
| L'intendant à son pupitre | `coder` ou `man_e`, `desk` | présents |

- **Pas de panneaux sur le toit** : la salle est vue sans toit. Le parking est la bonne place.
- **Le trajet du livreur** passe par l'entrée (cases 12 et 13), donc par la foule. Il compte comme un employé dans `route ()`, et ne
  bloque personne.
- **Refaire `arcade.pak` demande les kits**, qui ne sont pas dans le dépôt : l'utilisateur doit les redonner (Kenney Mini Arcade, Mini
  Shop, Food, Mini Characters, Road Block, Toy Car, City Commercial, City Suburban, Coaster, Prototype ; KayKit Restaurant et
  Furniture). À faire **une seule fois**, tous les modèles d'un coup. Les étapes 1 à 3 s'en passent.

## 8. Les écrans

| Écran (`panels.cpp`) | Ce qui change |
|---|---|
| Barre du haut (`hud`) | la rangée est pleine : jauge de puissance **sous l'heure**, petite, qui grandit à 85 % ; « à garder » dans la pastille d'argent |
| Fiche d'une machine (`itemCard`) | kVA, net du jour, interrupteur ; cinq lignes au lieu de six, « Amusement » et « Usure » côte à côte |
| Catalogue (`shop`) | kVA de l'objet, en rouge s'il dépasse la marge |
| Le snack (`snack`) | deux onglets : La carte, **La réserve** (six denrées, jours restants, fournisseur) |
| Bilan et prix (`statsP`) | trois onglets : La salle, **L'argent** (prévision, factures), **L'énergie** (charge par heure, contrat) |
| Bilan du jour (`dayP`) | mêmes six lignes ; salaires et courant deviennent « mis de côté » |
| L'enveloppe | **nouveau** panneau du lundi, avec « Tout payer » |
| Nouvelle partie (`newP`) | « Je gère tout » ou « Gilda m'aide » |
| Prêt (`loanP`), équipe (`staff`) | nouveau montant ; l'intendant |

Chaque texte va aussi dans `data/lang/en.txt`, et l'aide dans `help_fr.md` et `help_en.md`.

## 9. Les sauvegardes

`Hall::save ()` écrit une suite de nombres **sans noms** : tout champ ajouté au milieu décale le reste.

- **Nouvel en-tête `KA2`** ; `load ()` accepte `KA1` et `KA2`. `Ar` porte le numéro de version, et chaque champ neuf se lit `if (a.v >= 2)`.
- **Ne pas agrandir en silence** : `cool[NEVENTS]` et `medal[NMEDALS]` ont la taille des tables. Un événement ou une médaille de plus
  rend une ancienne partie illisible ; `KA1` doit lire 15 et 20 valeurs. `stat[]` a encore huit places libres. Quêtes : ajouter à la
  fin, elles sont gardées par rang.
- **`Hall::stock` garde son nom**. Les denrées vont dans `Hall::pantry`, les factures dans `Hall::bills`.
- **`data/demo.txt`** est une partie `KA1` : la relire suffit à vérifier la compatibilité. En garder trois autres dans le banc, une par étoile.
- **Pas de retour en arrière** : la 1.0.1 refuse un fichier `KA2`, le montre abîmé et le laisse en place. À la première écriture,
  copier l'ancien fichier en `arcade1.ka1.txt`.

**Une partie en cours** ne doit pas être punie. À la reprise : aide de gestion cochée ; contrat du premier palier au-dessus de 1,3 fois
la charge installée, offert ; trois jours de denrées, offerts ; premières factures le lundi de la semaine suivante ; une page de Gilda
qui explique. Un joueur rapide verrait sinon sa salle de 60 machines s'éteindre au chargement.

## 10. L'équilibrage

**Règle : à dépense égale.** Comparaison du jeu actuel et des nombres proposés, sur huit graines :

| | Actuel | Proposé |
|---|---|---|
| Dépenses courantes / recette (4 graines, 11 semaines) | 43 % (37 à 51) | 41 % (39 à 42) |
| 2ᵉ étoile | jour 7,6 | jour 9,6 |
| 3ᵉ étoile | jour 23 | jour 27,6 |
| 4ᵉ étoile | jour 65 environ (7 sur 8) | jours 61 à 71 pour cinq parties ; trois pas arrivées en 75 à 80 jours |
| Avec énergie et charges doublées (4 graines) | — | 3ᵉ étoile du jour 25 au jour 34, jamais plus bas que −544 |

La marge est donc réelle : même deux fois trop cher, le jeu reste jouable. Le ralentissement de deux à cinq jours vient en partie de l'argent
mis de côté ; il se corrige par les quêtes de Gilda (5.3, première facture partagée).

**Répartition des dépenses du bot, version proposée** : denrées 28 %, électricité 20 %, entretien 18 %, salaires 18 %, charges 12 %,
raccordement 3 %.

**Ce que le bot doit apprendre** (`tools/korinarcade/bot.cpp`) :

1. garder les factures à venir avant tout achat ;
2. regarder la charge, demander un contrat à 80 %, éteindre en cas de surcharge ;
3. tenir une commande type ; composer la carte d'après la cuisine **et** la réserve. Une première version ne commandait que les
   denrées de sa carte, et ne mettait à la carte que ce qu'elle avait : elle n'a plus vendu que des donuts et des sodas. Le même piège guette le joueur : la
   commande type doit suivre la carte **voulue** ;
4. jouer trois profils : prévoyant, distrait (jamais d'avance), aidé ;
5. sortir un tableau par jour (CSV) et échouer si une borne est franchie.

**Les bornes à tenir** : 3ᵉ étoile entre les jours 21 et 28 pour le prévoyant, avant le jour 35 pour le distrait ; factures entre 20 et
35 % de la recette ; au plus une disjonction par semaine pour le prévoyant ; invendus sous 5 % ; écart entre l'aidé et le prévoyant de 5
à 15 %. `FUZZ=1` doit couvrir les nouveaux gestes.

## 11. Les étapes

Chaque étape laisse un jeu complet et publiable. L'ordre met le moins risqué et le plus demandé d'abord.

| Étape | Contenu | Risque principal | On continue si |
|---|---|---|---|
| **0. Le socle** | format `KA2`, parties témoins, bot à profils et CSV, embauche payée une seule fois | abîmer une partie | les parties témoins se relisent, l'équilibre n'a pas bougé |
| **1. Les factures** | salaires, entretien et charges à la semaine, enveloppe, « à garder », prévision, prêt, aide de gestion | la première facture surprend | le bot tient les bornes ; l'utilisateur comprend sa première enveloppe sans aide |
| **2. L'électricité** | kVA, jauge, contrats, surcharge, interrupteur, énergie sur la facture | disjonctions vécues comme une punition | une par semaine au plus pour le prévoyant |
| **3. Le stock** | six denrées, trois fournisseurs, commande type, livreur | la corvée | deux gestes par jour au plus, mesurés en jouant |
| **4. La rentabilité et l'intendant** | net par machine, vue en couleurs, cinquième métier | trop de chiffres | l'utilisateur s'en sert |
| **5. Pour aller loin** | LED, veille, solaire, batterie, contrats, événements, nouveaux modèles | s'éparpiller | à choisir selon les retours |

**Points techniques à prévoir**

- **La surcharge ne peut pas être `EV_POWER`** telle quelle : `evNow` ne contient qu'un événement, et une disjonction pendant un tournoi
  n'aurait pas lieu. Il faut un état à part, qui partage `powered ()` et le panneau des disjoncteurs. Sans expérience à la clé.
- **`DaySum`** garde le résultat du jour : y inscrire les sommes *dues*, pas les sommes payées, sinon le graphique fait des dents de scie.
- **`gfx`, `ui` et `main` viennent de Korinville** : ne pas y toucher ici. Sinon, essayer aussi Korinville et Donjon SARL.
- Le calcul de la charge se fait une fois par seconde de jeu : coût négligeable.

Si l'une devait sauter, ce serait l'étape 3 : les étapes 1 et 2 tiennent seules, et suffisent à changer l'impression de gestion.

## 12. Décidé, et ce qui a changé

Réponses de l'utilisateur (28/12/2026) : refonte pour tous avec aide de gestion ; factures en fin de semaine ; une surcharge coupe le
courant ; kits redonnés ; tout faire d'un coup.

| Sujet | Dans l'étude | Dans le jeu |
|---|---|---|
| Stock du snack (5.2) | six denrées partagées | **des produits finis** (demande de l'utilisateur) : 14 plats, canettes, pop-corn, par caisses de dix |
| Loyer (5.3) | des charges fixes par case | **un loyer qui monte à chaque pièce** (demande de l'utilisateur), de 400 à 9 500 par semaine ; les travaux se paient toujours une fois |
| Paliers de puissance (5.1) | 430 à 2 750 | 450 à 20 000, et un huitième palier (160 kVA) |
| Solaire, veille | 6 kVA, 30 à 12 % | trois ombrières de 4 kVA, 30 à 15 % : plus fort, la charge disparaissait |
| Rappel et grève | samedi | samedi : 5 % et livraisons arrêtées ; grève le lundi d'après |
| Distributeur et chariots | hors du système | ils ont leur stock |

Mesuré avec le bot sur le vrai jeu (douze parties) :

| Joueur | 2ᵉ étoile | 3ᵉ étoile | Coupures | Invendus |
|---|---|---|---|---|
| Prévoyant (8 parties) | jours 9 à 12 | jours 25 à 28 ; une à 40, bloquée par son plan de salle | 0 à 10 | 3 à 8 % |
| Distrait (2) | jour 7 | jours 21 et 24 | 14 et 23 en 45 jours | 2 % |
| Avec l'aide (2) | jour 9 | jours 24 et 25 | aucune | 2 % |

La 4ᵉ étoile vient entre les jours 62 et 71 (quatre parties). Charges fixes : 21 à 28 % de la recette, 12 à 34 % avant. **À surveiller en
jouant** : le distrait avance un peu plus vite que le prévoyant, parce qu'il n'épargne rien ; les coupures le gênent, mais ne le
ruinent pas. La 5ᵉ étoile n'est pas remesurée.

## Annexe : comment c'est mesuré

- **Le jeu actuel** : `tools/korinarcade/bot.cpp`, règles inchangées, plus un relevé par jour. Le relevé ne change pas la partie : mêmes
  journées que le bot d'origine. Graines 1 à 4 sur 100 jours pour les tableaux 2.2 et 2.3 ; graines 1 à 8, sur 75 à 130 jours, pour les étoiles.
- **La version proposée** : une surcouche du même bot, hors du dépôt. Elle rend chaque soir les salaires et le courant, puis fait payer
  la semaine le dimanche soir ; elle calcule la charge chaque seconde, coupe le courant, tient un stock livré le lendemain. Pour cela, trois
  points d'accroche dans une **copie** de `hall.cpp`. Le jeu du dépôt n'est pas modifié.
- **Ce qui n'est pas simulé** : le grossiste, Flash, la place en réserve, le délai du vendredi et les rappels, l'interrupteur, les LED, le solaire, la
  batterie, l'intendant, les contrats et la 5ᵉ étoile. Leurs nombres sont des points de départ.
- **Les kVA** sont des ordres de grandeur choisis pour le jeu. Les pages d'ORES n'ont pas été vérifiées en détail : seule l'idée est reprise.
- **Quatre à huit parties**, c'est peu : lire les écarts de moins de deux ou trois jours comme du bruit.
