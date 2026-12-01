# Undervault : un scénario complet et des lieux à ciel ouvert

Étude du 01/12/2026. Point de départ : `src/apps/undervault` (commit 3fd042ef), un « dungeon crawler » en vue
subjective : quatre héros, quatre niveaux souterrains qui se suivent par l'escalier, rendu par rayons
(`render.h`), tout généré par le programme. Demande de l'utilisateur : un scénario complet, avec des
« donjons » extérieurs (cour, village, forêt, grotte…).

## 1. Ce qui change, en bref

| Aujourd'hui | Demain |
|---|---|
| 4 niveaux en file, l'escalier mène au suivant | un monde de 9 lieux reliés, qu'on parcourt dans les deux sens |
| tout est sous terre : plafond, torches | des lieux à ciel ouvert : ciel, lumière du jour, arbres, maisons |
| aucun personnage à qui parler | des habitants : dialogues, quêtes, un marchand, un forgeron, une auberge |
| un but : descendre | une histoire en quatre actes, un journal des quêtes, une fin |
| sauvegarde au début d'un niveau | sauvegarde du monde entier (ce qui est ouvert, ramassé, vaincu) |

## 2. Le scénario : « La Braise de Valcendre »

**Le monde.** Valcendre est un bourg au pied d'un vieux château, Hautebraise. Sous le château dorment des
souterrains creusés jadis par les nains (Undervault). Depuis l'automne, la terre se dessèche, les bêtes de la
forêt deviennent folles et une lueur rouge monte des soupiraux du château : la **Braise**, un feu ancien que les
nains avaient scellé, s'est rallumée. Vorgath, le Seigneur des Cendres, s'en nourrit.

**Le groupe.** Brenna, Corvin, Ilse et Orsolo, appelés par l'Ancienne du bourg.

### Acte I : Valcendre (le hub)
- On arrive par la route du sud. **Maud, l'Ancienne**, explique le mal et confie la première quête : retrouver
  **Edric le chasseur**, parti dans la forêt et pas revenu. Elle donne une potion.
- Le bourg : la place et son puits (fontaine), **l'auberge du Sanglier** (se reposer en sûreté, sauvegarde),
  **Hilde la forgeronne** (améliorer les armes contre du minerai), **Pim le colporteur** (acheter des potions
  contre de l'or), le **portail du nord** vers le château, gardé par le **sergent Aldo**, qui ne laisse passer
  personne sans l'accord de Maud.
- Des sorties : la route de l'ouest vers la forêt, le chemin de l'est vers la grotte (fermé par un éboulis
  tant qu'Edric n'a pas montré le passage).

### Acte II : la Forêt de Brumesaule, puis la Grotte des Murmures
- **La forêt** (extérieur) : sentiers entre des murs d'arbres, clairières, un ruisseau (des cases d'eau qu'on ne
  traverse pas), loups et araignées géantes. Edric est blessé, coincé dans une hutte au fond du bois : il demande
  trois **herbes de lune** (à ramasser dans la forêt) pour se soigner. Soigné, il revient au bourg, ouvre le
  chemin de l'est (l'éboulis) et dit que les bêtes viennent d'une grotte qui passe **sous les murailles** du
  château. Un **cercle de pierres** (une druidesse, Wenna) bénit le groupe : plus de mana pour Ilse et Orsolo.
- **La grotte** (souterrain naturel, sans torches : des cristaux qui luisent) : chauves-souris, gelées,
  araignées. Au fond, le **minerai d'étoile** (pour la forgeronne) et la **clé de la poterne** du château,
  serrée dans la main d'un nain mort. La grotte remonte dans la cour par une trappe (raccourci à sens unique).

### Acte III : Hautebraise
- **La cour du château** (extérieur, entre les remparts, ciel rougi) : squelettes en armure, la poterne (porte à
  la clé de la poterne), une herse qu'un levier du chemin de ronde soulève, le puits sec qui descend dans les
  souterrains, et la porte du donjon. Maud a donné son accord : le sergent Aldo ouvre le portail du nord ; ou
  l'on entre par la trappe de la grotte.
- **Le donjon** (intérieur, salles à tapisseries) : un petit lieu, la salle du trône et la bibliothèque, où l'on
  apprend le nom de Vorgath et le moyen de l'abattre (la **Lame de l'aube**, à demander à Hilde avec le
  minerai d'étoile). Il mène aux souterrains.

### Acte IV : Undervault
- Les quatre niveaux actuels, sous le château : les Caves d'Ombrelune, les Ossuaires, les Halles Englouties, le
  Cœur de Cendre. Ils gardent leurs énigmes ; leurs escaliers marchent dans les deux sens (on peut remonter au
  bourg vendre, acheter, se soigner).
- Vorgath vaincu, la Braise s'éteint ; on remonte : **épilogue** au bourg (Maud, la pluie revient), puis
  l'écran de fin et ses chiffres.

### Les quêtes (le journal)
| Quête | Donnée par | Fin | Récompense |
|---|---|---|---|
| Le chasseur perdu | Maud | parler à Edric | expérience, l'accès à la forêt profonde |
| Les herbes de lune | Edric | 3 herbes apportées | Edric ouvre le chemin de la grotte, de l'or |
| Le minerai d'étoile | Hilde | le minerai apporté | la Lame de l'aube (Brenna, gros dégâts contre Vorgath) |
| La poterne | Edric | la clé de la poterne | l'entrée du château |
| La bénédiction | Wenna | parler au cercle | +mana pour les deux lanceurs de sorts |
| La Braise | Maud | Vorgath vaincu | la fin |

## 3. Le monde : 9 lieux

| # | Lieu | Nature | Taille | Habitants, ennemis |
|---|---|---|---|---|
| 0 | Valcendre | extérieur, village | 32 × 28 | Maud, Pim, Hilde, l'aubergiste, Aldo, des villageois |
| 1 | Forêt de Brumesaule | extérieur, forêt | 32 × 32 | Edric, Wenna ; loups, araignées |
| 2 | Grotte des Murmures | souterrain naturel | 28 × 24 | chauves-souris, gelées, araignées |
| 3 | Cour de Hautebraise | extérieur, remparts | 28 × 24 | squelettes, spectres |
| 4 | Donjon de Hautebraise | intérieur | 20 × 16 | squelettes |
| 5-8 | Undervault (les 4 niveaux actuels) | souterrains | 24 × 20 | comme aujourd'hui |

Les lieux sont reliés par des **passages** : une case qui, quand le groupe y entre, l'emmène dans un autre lieu
(case, regard). Les escaliers, les chemins qui sortent d'une carte, les portes du château et la trappe sont des
passages. Un passage peut être **fermé** par un drapeau de l'histoire (l'éboulis tant qu'Edric n'est pas soigné,
le portail tant que Maud n'a pas donné son accord) : il dit alors pourquoi.

## 4. Le moteur

### 4.1 Le ciel et la lumière du jour
- Un lieu a une **nature** : `IN` (plafond, torche du groupe), `OUT` (ciel), `CAVE` (plafond de roche, cristaux).
- Dehors, les rangées au-dessus de l'horizon montrent le **ciel** au lieu du plafond : un dégradé, des nuages qui
  défilent avec l'angle du regard (une bande panoramique de 1024 points faite au démarrage, qui fait le tour en
  360°), des collines lointaines sur l'horizon. Les couleurs viennent du lieu (ciel clair du bourg, brume verte
  de la forêt, ciel rougi du château).
- La lumière : dehors, une **lumière ambiante** forte, une ombre légère avec la distance (brume) au lieu de la
  torche. Le calcul `light_at` prend un `ambient`, une `fog` et la couleur de la brume par lieu.
- Les murs vus de loin se fondent dans la brume du lieu (et non dans le noir).

### 4.2 Les textures par case
Aujourd'hui une case de mur a « la pierre du monde » ou « l'autre » ; une case de sol, le sol du monde. Demain :
- une **table de textures** de murs : pierre grise, ossuaire, mousse, basalte (les 4 actuelles × 2), puis
  **colombages** (mur de maison), **pierre de taille** (rempart), **mur d'arbres** (troncs et feuillage, le
  haut transparent sur le ciel : on voit les arbres découpés), **roche** (grotte), **palissade**, **tapisserie**
  (donjon), **haie** ;
- une **table de sols** : dalles (4), **herbe**, **terre battue**, **pavés**, **eau** (infranchissable, qui
  ondule), **plancher**, **roche** ;
- chaque caractère de la carte dit sa texture ; la légende devient propre à chaque lieu (une table par lieu,
  plus une légende commune).

### 4.3 Le décor en sprites
Des objets posés au sol, vus comme les monstres : **arbres** isolés, buissons, rochers, **puits**, tonneaux,
charrette, panneau, étal du marchand, enclume, pierres levées, cristaux (lumineux), statues. Certains bloquent le
passage (arbre, puits, rocher), d'autres non (herbes). Faits par le peintre de sprites d'`art.h` (ellipses,
capsules, triangles), comme les monstres.

### 4.4 Les habitants et les dialogues
- Un **habitant** est un sprite (son portrait aussi, pour le dialogue), à une case, qui ne bouge pas ou fait
  quelques pas. On lui parle en l'ayant devant soi : Espace, A ou un clic.
- Un **dialogue** : une boîte en bas de la vue, le portrait, le nom, le texte coupé en lignes ; Espace passe à la
  suite ; des **choix** (1, 2, 3 ou un clic) quand il y en a (« Accepter », « Plus tard », « Acheter »…).
- Les dialogues sont des **tables en C** (`story.h`) : pour chaque habitant, une liste de répliques, chacune avec
  sa **condition** (des drapeaux de l'histoire) et ses **effets** (lever un drapeau, donner ou prendre un objet,
  de l'or, de l'expérience, ouvrir un passage, commencer ou finir une quête). La première réplique dont la
  condition est vraie est dite. Pas de langage de script : des structures, comme les niveaux.
- Le **marchand** : une liste (potion de soin 20 or, potion de mana 25 or, herbes…). L'**auberge** : une nuit
  (10 or) rend toute la vie et le mana, relève les héros tombés, sauvegarde. La **forgeronne** : améliorer une
  arme (or + minerai).

### 4.5 L'or, les objets de quête, le journal
- L'**or** remplace les gemmes comme monnaie (les gemmes se vendent 15 or chez Pim). Il tombe de certains
  monstres et se trouve dans des coffres.
- **Objets de quête** dans le sac : herbes de lune, minerai d'étoile, clé de la poterne, lettre de Maud. Le sac
  du bas devient une rangée défilante : les potions, les clés, puis les objets de quête.
- **Le journal** (touche **L**, ou un bouton) : les quêtes en cours et finies, en une page par-dessus la vue.
- **Coffres** : un sprite qu'on ouvre (Espace) ; son contenu est dans la table du lieu.

### 4.6 L'état du monde et la sauvegarde
- Chaque lieu garde son état quand on le quitte : portes ouvertes, leviers, objets pris, monstres vaincus, cases
  vues (la carte). Un tableau d'états par lieu, en mémoire.
- La **sauvegarde** écrit le groupe, l'or, le sac, les drapeaux, le lieu et la case, et l'état de chaque lieu
  (les listes : portes, leviers, objets pris, monstres morts) : `HOME:/undervault/save.txt`, en texte. On
  sauvegarde à l'auberge, en changeant de lieu, et Continuer reprend là. La version 1 (le niveau seulement) est
  lue et menée au début du premier souterrain (compatibilité).
- Les monstres des lieux extérieurs **reviennent** quand on revient (loups de la forêt), ceux des souterrains
  non.

### 4.7 Les nouveaux ennemis
Loup (rapide, en meute), chauve-souris (vole, erratique), garde squelette (armure, plus de vie), araignée géante
(variante plus grosse), et ceux d'aujourd'hui. Mêmes règles de combat.

### 4.8 Ce qui ne change pas
Le déplacement case par case, le combat en temps réel et les rangs, les portes minces, les grilles et leviers,
le cadre des jeux (`gamefb.h`, pause), tout généré par le programme, la commande au clavier, à la souris et à la
manette. Clavier en plus : **L** le journal ; **1-3** les choix d'un dialogue.

## 5. Les fichiers

| Fichier | Contenu |
|---|---|
| `main.c` | la boucle, le groupe, le combat (comme aujourd'hui), les passages, l'état du monde, la sauvegarde |
| `render.h` | + le ciel, la brume, l'ambiance par lieu, les textures par case, les murs à trous (arbres) |
| `art.h` | + les textures extérieures, le décor, les habitants et leurs portraits, les nouveaux monstres |
| `world.h` (remplace `levels.h`) | les 9 lieux : cartes, légendes, ambiance, passages, coffres, habitants |
| `story.h` | les drapeaux, les quêtes, les dialogues, le marchand |
| `ui.h` | le tableau de bord (sorti de main.c), la boîte de dialogue, le journal, la boutique |
| `tools/undervault/` | `check` : chaque lieu, chaque passage aboutit, les quêtes peuvent se finir (un parcours qui suit les drapeaux) ; `shot` : les images, `UV_AREA` |

## 6. Les étapes

1. **Le moteur** : nature des lieux, ciel, brume, textures par case, murs à trous, décor en sprites. Vérifié par
   des images de l'hôte (un lieu d'essai).
2. **Le monde** : `world.h`, les passages, l'état des lieux, les escaliers dans les deux sens ; les 4 niveaux
   actuels deviennent les lieux 5 à 8.
3. **L'histoire** : drapeaux, habitants, dialogues, quêtes, journal, or, marchand, auberge, forge.
4. **Les lieux neufs** : bourg, forêt, grotte, cour, donjon ; leurs ennemis.
5. **La sauvegarde du monde**, l'épilogue, l'aide, l'anglais, la version 1.1.0 du paquet ; constructions du Pi
   et du PC ; essai dans Korin.

## 7. Risques
- **La place** : 9 lieux et leurs textures restent sous 16 Mo (textures 64 × 64 : 16 Ko chacune).
- **La vitesse** : le ciel coûte moins que le plafond (une colonne de la bande par colonne d'écran). Les murs à
  trous (arbres) demandent de continuer le rayon derrière eux, comme les grilles : jusqu'à 3 couches.
- **Les textes** : beaucoup de français à traduire (`lang/en.txt`) ; les dialogues restent courts.
- **L'essai dans Korin** : le QEMU de WSL n'a pas démarré Korin PC le 01/12 (journal du noyau vide) ; à reprendre
  avec un QEMU Windows ou sur le Pi.
