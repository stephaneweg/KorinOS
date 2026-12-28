# Booster & Cie : la gestion d'un éditeur de jeu de cartes

Booster & Cie (`src/apps/boostercie`, `/apps/boostercie.app`) est un jeu de gestion en 3D isométrique : un atelier de conception,
une imprimerie, un magasin et une salle de jeu dans un seul complexe. Le joueur ne dessine pas les cartes et n'y joue pas : il
donne la direction, juge la maquette, choisit le tirage, tranche quand on vient le voir, et agrandit la maison. Il partage le
moteur de Korinville (docs/KORINVILLE.md). L'aide du joueur est dans `help_fr.md` et `help_en.md` ; l'analyse et la
proposition d'origine, dans `docs/etude/TCG-TYCOON.md`.

## 1. Les fichiers

| Fichier | Rôle |
|---|---|
| `house.h`, `house.cpp` | le complexe : objets, clients, équipe, déplacements, machines, tables. Ni GL, ni Korin |
| `trade.cpp` | l'entreprise : extensions, ventes, presse, commandes, vie des cartes, événements, étoiles, sauvegarde |
| `defs.h`, `defs.cpp` | les tables : 80 meubles et machines, pièces, métiers, publics, événements, clients |
| `tales.cpp` | ce qui se raconte : thèmes, noms des cartes, trouvailles, dilemmes, 39 histoires, 30 quêtes, médailles |
| `world.h`, `world.cpp` | le complexe en 3D : murs, sols, personnages, rue, lumières |
| `state.h`, `game.cpp` | la partie : caméra, outils, gestes, bulles, effets, autotest |
| `panels.cpp` | le tableau de bord, les fiches, les panneaux, la main de l'apprentissage |
| `audio.cpp` | la musique et les effets, calculés |
| `gfx.cpp`, `ui.cpp`, `main.cpp` | quelques lignes : ils incluent ceux de `src/apps/korinville` |

**Un changement de `gfx`, `ui` ou `main` dans Korinville touche les quatre jeux** (Korinville, Korin Arcade, Donjon SARL,
Booster & Cie) : reconstruire et essayer les quatre.

## 2. Les règles à connaître

* Une journée va de 10 h à 22 h, en `DAYLEN` secondes. La nuit attend le bilan.
* Une extension passe par `PH_DEV` (l'atelier avance, trouve des cartes, pose des questions), `PH_READY` (la maquette attend le
  joueur), puis un travail d'impression. Elle sort quand le premier tiers du tirage est en cartons.
* Trois notes, plaisir, dessins, équilibre, et l'accord du thème et de l'intention ; l'accord se découvre à la sortie.
* Presse, massicot, ensacheuse : feuilles, cartes, boosters. Une pile avance par un imprimeur, par le joueur, ou à moitié seule
  si les machines se touchent. Sans place sur les palettes, l'ensacheuse s'arrête.
* L'envie du public pour une extension baisse avec le temps et selon sa note ; les histoires et les retirages la font bouger.
* Chaque carte a une force, une renommée et un état (`CARDSTATES`) ; une histoire (`STORIES`) dépend de cet état. Une même
  histoire attend au moins douze jours avant de revenir.
* Une étoile demande trois objectifs sur cinq et un niveau.
* Les noms des extensions et des cartes sont gardés dans la sauvegarde, dans la langue où ils ont été inventés.
* **Une petite table au magasin** (`FL_SHOP` : table de jeu, d'initiation, des échanges) : elle attire un peu de monde, et une
  partie sur deux donne envie d'acheter (`Guest::keen` : le client repasse devant les rayons, + 25 %). Au garage : environ
  + 15 % de clients et + 20 % de boosters pour une table, bien moins pour la deuxième. Elle ne compte pas pour les tournois.
* Les palettes sont la réserve commune : garnir un présentoir y puise (des cartons volent de l'une à l'autre, `hopFrom`), le camion
  aussi. Pleines, elles portent une bulle rouge et le jeu dit quoi faire, une fois par remplissage.
* Chaque présentoir a un choix (`Item::pin`, `House::setPin`) : une extension, ou l'équipe décide. Épuisée, une autre la remplace
  jusqu'au retirage. Ces choix sont à la fin de la sauvegarde ; ils manquent dans les parties d'avant la 1.0.2.

## 3. Lancer, sauvegarder

`boostercie [--full] [--size LxH] [--quality 0..3] [--direct | --copy] [--flat] [--selftest [s]]` : comme Korinville. Les
parties : `HOME:/boostercie/booster1.txt` à `booster3.txt`, du texte. Un fichier tronqué ou abîmé est refusé et laissé en place.

## 4. Le banc d'essai Linux

```sh
sh tools/boostercie/host.sh                 # construit build/boostercie/host, bot et demo
printf 'load partie.txt\nshot vue.ppm\n' | build/boostercie/host 1280 720 src/apps/boostercie/data /tmp/saves
```

Les commandes du script sont dans `tools/boostercie/host.cpp`. `bot.cpp` joue seul la vraie simulation (`[jours] [graine]
[préfixe] [une sauvegarde tous les N jours]`, `FUZZ=1` pour des gestes au hasard, `EV=1` pour lire les nouvelles). Mesuré avec
lui, en temps de jeu à vitesse normale : 2ᵉ étoile vers 30 minutes, 3ᵉ vers 1 h 35, 4ᵉ vers 5 h, 5ᵉ vers 10 h (pas encore atteinte
à 10 h 50 dans une partie sur trois). En 60 jours, 31 à 35 histoires, dont 22 à 24 différentes ; aucune plus de deux fois.

## 5. Les modèles, l'écran titre, les langues

* `data/booster.pak` vient de `tools/boostercie/pack.py`, `pieces.py` (meubles et machines) et `beasts.py` (les 60 créatures des
  cartes), et des modèles communs de Korin Arcade. Les kits CC0 de Kenney et de KayKit sont hors du dépôt :
  `KENNEY_KITS=/chemin/des/kits python3 tools/boostercie/pack.py`. Changer `pieces.py` sans refaire le paquet ne change rien au jeu.
* `data/demo.txt`, le complexe de l'écran titre : `build/boostercie/demo 1 > src/apps/boostercie/data/demo.txt`.
* Les textes sont en français dans le code, en anglais dans `data/lang/en.txt`, avec ceux du menu et des messages d'UIKit : l'app installée n'a qu'un `lang/en.txt`, et un
  `src/apps/boostercie/lang/en.txt` serait écrasé par lui.

## 6. Construire

```sh
sh tools/pc/apps.sh boostercie           # PC
sh tools/office/build.sh boostercie      # Pi
```

## 7. Ce qui est vérifié

- Banc Linux (llvmpipe) : `--selftest` 15 sur 15 ; la direction, la maquette, le tirage, la sortie, les histoires et leur suite,
  l'album, les commandes, les événements regardés en français et en anglais ; quatre panneaux aussi en 1024×600 et en 760×900 ;
  six parties de gestes au hasard dans l'interface et deux dans les règles sous ASan et UBSan, aucune faute du jeu.
- Les 27 effets et la musique, calculés hors du jeu : aucun muet, aucun saturé. **Pas écoutés.**
- Korin PC sous QEMU q35 (`tools/boostercie/pctest.py`) : lancement, `--selftest` 15 sur 15 et écran titre, sans GPU (`--flat`).
- Pi : compilé et lié en AArch64, jamais lancé.
- **Pas confirmé** : l'essai sur un vrai PC (images par seconde, son), tout sur le Pi. Un grand complexe demande environ 410 000
  triangles par image ; la qualité « Légère » est là pour les petites machines. Le paquet PC `boostercie` 1.0.2 est publié (28/12/2026, korin-package).
