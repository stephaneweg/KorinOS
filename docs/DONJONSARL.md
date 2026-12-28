# Donjon SARL : la gestion d'un donjon où tout est joué

Donjon SARL (`src/apps/donjonsarl`, `/apps/donjonsarl.app`) est un jeu de gestion en 3D isométrique : des groupes de héros
traversent un parcours de salles en croyant à une vraie aventure ; le joueur choisit les salles et leur ordre, remet tout en
place derrière eux et dirige la troupe. Il partage le moteur de Korinville (docs/KORINVILLE.md). L'aide du joueur est dans
`help_fr.md` et `help_en.md` ; l'analyse et la proposition d'origine, dans `docs/etude/DONJON-SARL.md`.

## 1. Les fichiers

| Fichier | Rôle |
|---|---|
| `dungeon.h`, `dungeon.cpp` | les règles : le parcours, les groupes, le doute, l'équipe, l'argent, les avis, les événements, la sauvegarde. Ni GL, ni Korin |
| `scenes.cpp` | la mise en scène de chaque salle : acteurs, accessoires, ce qui reste à remettre en place |
| `defs.h`, `defs.cpp` | les tables : 26 salles, 10 pièces de coulisses, 8 sortes de héros, 30 enchaînements, 32 quêtes, 16 décisions… |
| `world.h`, `world.cpp` | le donjon en 3D : murs, sols, personnages animés, lumières, dehors, temps qu'il fait |
| `state.h`, `game.cpp` | la partie : caméra, outils, gestes, bulles, effets, écran titre |
| `panels.cpp` | le tableau de bord, les fiches, les panneaux, la main de l'apprentissage |
| `audio.cpp` | la musique et les effets, calculés |
| `gfx.cpp`, `ui.cpp`, `main.cpp` | quelques lignes : ils incluent ceux de `src/apps/korinville` |

**Un changement de `gfx`, `ui` ou `main` dans Korinville touche les trois jeux** (Korinville, Korin Arcade, Donjon SARL) :
reconstruire et essayer les trois.

## 2. Les règles à connaître

* Une journée va de 9 h à 21 h, en `DAYLEN` secondes. La nuit attend le bilan.
* Le parcours suit la rangée du fond vers l'est, puis celle de devant vers l'ouest. Une place vide est un couloir ; un groupe
  attend devant une salle qui n'est pas prête, et son attente retient les suivants.
* Il finit par entrer quand même : 6 s après que la salle s'est vidée (10 s si un régisseur y est ou y court). Les régisseurs vont
  d'abord là où l'on attend à la porte. Cinq débutants seuls : 2 à 6 % d'entrées dans une salle pas prête, de 7 à 11 salles
  (`tools/donjonsarl/crew.cpp`). En 1.0.0 la patience courait dès l'arrivée à la porte : près de 50 %, quel que soit leur nombre.
* `Dungeon::fun ()` donne le plaisir d'une salle à une sorte de héros, selon la tension accumulée (`Track`), la répétition, le ton
  et le niveau. Le panneau du parcours s'en sert : ce qu'il prévoit est ce qui se joue.
* On ne remet pas une salle en place devant les héros qui y sont (`Dungeon::sweep`) ; les pièces tombées se ramassent toujours.
* `Dungeon::doubt ()` : ce que voient les héros fait monter le doute ; à 100, le groupe est démasqué et part fâché.
* Les régisseurs arrivent au niveau 3, avec la quête de Grumeau (`TRADES`, `QUESTS`) ; deux personnes au plus à la première étoile.
* Une étoile demande trois objectifs sur cinq et un niveau (`needLevel`) ; pour la 3ᵉ, 8 et non 10 : le niveau faisait attendre une
  demi-heure après les objectifs (retour de l'utilisateur, 28/12/2026).

## 3. Lancer, sauvegarder

`donjonsarl [--full] [--size LxH] [--quality 0..3] [--direct | --copy] [--flat] [--selftest [s]]` : comme Korinville. Les
parties : `HOME:/donjonsarl/dungeon1.txt` à `dungeon3.txt`, du texte. Un fichier tronqué ou abîmé est refusé et laissé en place.

## 4. Le banc d'essai Linux

```sh
sh tools/donjonsarl/host.sh                 # construit build/donjonsarl/host, bot et demo
printf 'load partie.txt\nshot vue.ppm\n' | build/donjonsarl/host 1280 720 src/apps/donjonsarl/data /tmp/saves
```

Les commandes du script sont en tête de `tools/donjonsarl/host.cpp` ; `stage SALLE NIVEAU T` montre une salle à l'instant T de sa
scène. `bot.cpp` joue seul la vraie simulation (`[jours] [graine] [préfixe] [une sauvegarde tous les N jours]`, `FUZZ=1` pour des
gestes au hasard, `LAZY=1` pour un joueur qui ne range rien). Mesuré avec lui, en temps de jeu à vitesse normale : 2ᵉ étoile
vers 12 minutes, 3ᵉ vers 50 minutes, 4ᵉ vers 3 h 45, 5ᵉ vers 7 h.

## 5. Les modèles, l'écran titre, les langues

* `data/dungeon.pak` vient de `tools/donjonsarl/pack.py` et `models.py`, à partir de sept kits CC0 de Kenney et de KayKit, hors du
  dépôt : `KENNEY_KITS=/chemin/des/kits python3 tools/donjonsarl/pack.py`. Les personnages gardent le squelette de KayKit ;
  `rig.py` cuit leurs animations. Changer `models.py` sans refaire le paquet ne change rien au jeu.
* `data/demo.txt`, le donjon de l'écran titre, est écrit par `tools/donjonsarl/demo.cpp`.
* Les textes sont en français dans le code, en anglais dans `data/lang/en.txt` ; `lang/en.txt` n'a que ce que montre UIKit.

## 6. Construire

```sh
sh tools/pc/apps.sh donjonsarl           # PC
sh tools/office/build.sh donjonsarl      # Pi
```

## 7. Ce qui est vérifié

- Les bulles de ce qui est à remettre (`bubbles`, `sweepFixes` dans `game.cpp`) se visent à l'écran, pas au sol : un clic au
  sol sur une icône en l'air tombait derrière elle et ouvrait la fiche. Essai : `fix` du banc clique chaque bulle.
- Banc Linux (llvmpipe) : `--selftest` 12 sur 12 ; les 26 salles vues en pleine scène, les quatre côtés de la caméra, la nuit, la
  panne de magie, la pluie ; les panneaux regardés en français et en anglais, aussi en 1024×600 et en 760×900 avec les grands
  textes ; cinq parties de gestes au hasard dans l'interface et deux dans les règles sous ASAN et UBSAN, aucune faute.
- Korin PC sous QEMU q35 (`tools/donjonsarl/pctest.py`) : lancement, `--selftest` 12 sur 12, écran titre, survol à la souris
  (`--flat`). Sans KVM ni GPU, une image y prend des dizaines de secondes : la partie n'y a pas été jouée.
- Korinville et Korin Arcade, après le changement du moteur commun : `--selftest` sans échec, écrans titre inchangés.
- Pi : compilé et lié en AArch64, jamais lancé.
- **Pas confirmé** : l'essai sur un vrai PC (images par seconde, son), tout sur le Pi. Le paquet `donjonsarl` 1.0.0 est publié pour le PC (27/12/2026).
