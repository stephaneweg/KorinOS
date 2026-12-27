# Korin Arcade : la gestion d'une salle d'arcade

Korin Arcade (`src/apps/korinarcade`, `/apps/korinarcade.app`) est un jeu de gestion en 3D isométrique : une salle de jeux,
un snack, un comptoir des lots, un atelier et un studio. Il partage le moteur de Korinville (docs/KORINVILLE.md) : rendu
OpenGL ES 3.0 par GlKit, interface en GL, plateforme. L'aide du joueur est dans `help_fr.md` et `help_en.md` ; l'analyse et
la proposition d'origine, dans `docs/etude/ARCADE-TYCOON.md`.

## 1. Les fichiers

| Fichier | Rôle |
|---|---|
| `hall.h`, `hall.cpp` | les règles : la salle, les clients, l'équipe, l'argent, les événements, la sauvegarde. Ni GL, ni Korin |
| `defs.h`, `defs.cpp` | les tables : objets, pièces, plats, lots, quêtes, étoiles, événements… |
| `world.h`, `world.cpp` | la salle en 3D : murs, sols, personnages, lumières, rue, temps qu'il fait |
| `state.h`, `game.cpp` | la partie : caméra, outils, gestes, effets, écran titre |
| `panels.cpp` | le tableau de bord, les panneaux, la main de l'apprentissage |
| `audio.cpp` | la musique et les effets, calculés |
| `gfx.cpp`, `ui.cpp`, `main.cpp` | trois lignes : ils incluent ceux de `src/apps/korinville` |

**Un changement de `gfx`, `ui` ou `main` dans Korinville touche les deux jeux** : reconstruire et essayer les deux. Ne pas
inclure `city.h`, `data.h`, `play.h` ou `life.h` de Korinville dans un fichier de Korin Arcade (mêmes noms, autre contenu).

## 2. Les règles à connaître

* Une journée va de 10 h à 22 h, en 300 secondes (`DAYLEN`). La nuit attend le bilan.
* **La section jeu n'a qu'un sol et qu'un mur** (demande de l'utilisateur) : `Hall::zone ()` réunit le garage, l'aile ouest,
  la grande salle, les deux salons et la scène. L'aile est (celle du snack), le studio et l'atelier gardent les leurs. Le prix
  compte toute la zone ; une pièce achetée ensuite prend le style de la salle. Au survol, la salle montre le style essayé.
* Quatre machines d'une même famille, voisines, forment un coin à thème (+20 %).
* Une étoile demande trois objectifs sur cinq et un niveau.

## 3. Lancer, sauvegarder

`korinarcade [--full] [--size LxH] [--quality 0..3] [--direct | --copy] [--flat] [--selftest [s]]` : comme Korinville.
Les parties : `HOME:/korinarcade/arcade1.txt` à `arcade3.txt`, du texte. Un fichier tronqué ou abîmé est refusé et laissé en
place.

## 4. Le banc d'essai Linux

```sh
sh tools/korinarcade/host.sh                 # construit build/korinarcade/host et bot
printf 'load partie.txt\nshot vue.ppm\n' | build/korinarcade/host 1280 720 src/apps/korinarcade/data /tmp/saves
```

Les commandes du script sont en tête de `tools/korinarcade/host.cpp`. `bot.cpp` joue seul la vraie simulation pour régler
l'équilibre (`[jours] [graine] [préfixe] [une sauvegarde tous les N jours]`, `FUZZ=1` pour des gestes au hasard). Mesuré avec
lui, en temps de jeu à vitesse normale : 2ᵉ étoile vers 40 minutes, 3ᵉ vers 2 h, 5ᵉ vers 9 h ou plus selon la graine.

## 5. Les modèles, la salle de l'écran titre, les langues

* `data/arcade.pak` (306 modèles) vient de `tools/korinarcade/pack.py` et `models.py`, à partir des kits CC0 de Kenney et de
  KayKit, hors du dépôt : `KENNEY_KITS=/chemin/des/kits python3 tools/korinarcade/pack.py`. Changer `models.py` sans refaire
  le paquet ne change rien au jeu.
* `data/demo.txt`, la salle de l'écran titre, est écrite par `tools/korinarcade/demo.cpp`.
* Les textes sont en français dans le code, en anglais dans `data/lang/en.txt` ; `lang/en.txt` n'a que ce que montre UIKit.

## 6. Construire

```sh
sh tools/pc/apps.sh korinarcade           # PC
sh tools/office/build.sh korinarcade      # Pi
```

## 7. Ce qui est vérifié

- Banc Linux (llvmpipe) : `--selftest` 11 sur 11 ; les panneaux regardés en français, les principaux aussi en anglais ; huit
  parties de gestes au hasard sous ASAN et UBSAN (interface et règles, sans la vue 3D), aucune faute.
- Korin PC sous QEMU q35 (`tools/korinarcade/pctest.py`) : lancement, `--selftest` 11 sur 11, écran titre, ouverture de « Nouvelle
  partie » à la souris (`--flat`). Sans KVM ni GPU, une image y prend des dizaines de secondes : la partie n'y a pas été jouée.
- Pi : compilé et lié en AArch64, jamais lancé.
- Essayé par l'utilisateur après la publication : « très fluide », personnages et animations réussis, boucle de jeu
  « addictive » (modèle du PC et images par seconde non relevés).
- **Pas confirmé** : le son sur de vrais haut-parleurs, tout sur le Pi.
- Le paquet PC `korinarcade` 1.0.1 est publié (27/12/2026, korin-package) ; la 1.0.0 a été installée sous QEMU par `sudo pkg add korinarcade`.
  Pas de paquet du Pi. Le menu et les messages d'UIKit en anglais attendent la prochaine version de `pc`.
