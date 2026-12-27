# Korinville : la construction de ville

Korinville (`src/apps/korinville`, `/apps/korinville.app`) est un jeu de construction de ville dans l'esprit des jeux
sociaux des années 2010 : des maisons, des commerces à livrer, des champs, des usines, des services, des merveilles, un
train et un bateau. Il est en 3D, vu de biais par une caméra orthographique, et rendu par OpenGL ES 3.0 (GlKit), sans moteur
extérieur. L'aide du joueur est dans `help_fr.md` et `help_en.md`.

| Contenu | Nombre |
|---|---|
| bâtiments et décors (`DEFS`, data.cpp) | plus de 90, dont 6 merveilles en trois étapes |
| cultures, lignes de train, routes maritimes | 9, 8, 7 |
| quêtes, médailles (trois rangs chacune), collections de cinq objets | 59, 17, 8 |
| niveaux, rangs de la ville | 50, 8 (Hameau à Mégapole) |
| modèles 3D (`data/city.pak`) | 295, 337 000 triangles |

## 1. Les fichiers

| Fichier | Rôle |
|---|---|
| `city.h`, `city.cpp` | les règles : la carte, les bâtiments, l'argent, l'énergie, les quêtes, la sauvegarde. Ni GL, ni Korin |
| `data.h`, `data.cpp` | les tables : bâtiments, cultures, quêtes, médailles… |
| `gfx.h`, `gfx.cpp` | le rendu : instances, ombre portée, occlusion cuite dans les modèles, eau, terrain, lumières de nuit, halo, vignettes 3D |
| `life.h`, `life.cpp` | ce qui bouge : voitures, passants, train, bateau, grues, fumées, oiseaux, montgolfière ; le jour et la nuit |
| `ui.h`, `ui.cpp` | l'interface en GL (textes par champs de distance), redessinée à chaque image |
| `play.h`, `game.cpp` | la partie : caméra, outils, gestes, effets, écran titre, réglages |
| `panels.cpp` | le tableau de bord et les panneaux, la main de l'apprentissage |
| `audio.h`, `audio.cpp` | la musique et les effets, calculés (moins de 2 % d'un cœur) |
| `game.h` | ce que la plateforme appelle |
| `main.cpp` | Korin : la fenêtre, GlKit, AudioKit, le clavier et la souris |

Les couleurs du jeu sont des données du jeu ; il ne dessine pas de contrôles d'UIKit (seulement le menu et les messages).

**L'interface est en GL, pas en UIKit.** Tout est dans la même image : rien ne peut scintiller par-dessus la vue. La place des
trois boutons de la fenêtre reste libre en haut à droite (`gameCaps`, `FRAME_CAP_W`).

## 2. Lancer

`korinville [--full] [--size LxH] [--quality 0..3] [--direct | --copy] [--selftest [s]]`

* `--copy` : l'image est rendue hors écran, relue, puis copiée dans la fenêtre, comme TerraCube. C'est la façon par défaut
  sur le PC. `--direct` : le GPU rend dans la fenêtre (`armgl_window`). C'est la façon par défaut sur le Pi.
* `--selftest` : dix vérifications (poser, bâtir, encaisser, récolter, sauver, relire…), code 0 si tout passe. Les parties
  du joueur ne sont pas touchées (`/tmp/korinville`).
* Sans GPU (softpipe), la qualité est « Légère » par défaut.

Les parties : `HOME:/korinville/city1.txt` à `city3.txt`, du texte (`clé valeurs`), écrites dans un fichier provisoire puis
renommées. Une sauvegarde tronquée ou abîmée est refusée et laissée en place.

## 3. Le banc d'essai Linux

Les règles et l'interface se mettent au point sans Korin ni écran (EGL sans surface, Mesa llvmpipe) :

```sh
sh tools/korinville/host.sh                  # construit build/korinville/host
printf 'load partie.txt\nshot vue.ppm\n' | build/korinville/host 1280 720 src/apps/korinville/data /tmp/saves
```

Les commandes du script (clics, touches, panneaux, captures, `selftest`) sont en tête de `tools/korinville/host.cpp`.
`tools/korinville/bot.cpp` joue seul des semaines de partie pour régler l'économie : arguments `[jours] [parties par jour]
[minutes par partie] [graine] [sauvegarde]`. Il vérifie aussi, tous les dix jours, qu'une sauvegarde relue est identique.
Mesuré avec lui (trois parties de 20 minutes par jour) : niveau 5 en 5 à 7 minutes, 12 en 1 h 40, 20 en 4 h 50, 30 en
11 h, 50 en 26 à 31 h de jeu, selon la graine.

## 4. Les modèles et les polices

`data/city.pak` vient de `tools/korinville/pack.py` : les bâtiments, les personnages et les objets sont décrits dans
`models.py`, à partir de pièces des kits de Kenney (CC0) et de formes ajoutées ; `ao.cpp` y cuit l'occlusion ambiante.
Les kits ne sont pas dans le dépôt :

```sh
cd tools/korinville && KENNEY_KITS=/chemin/des/kits python3 pack.py      # ≈ 20 s
```

`data/font.bin` (Fredoka et Nunito, licence OFL) vient de `font.py`. Les licences sont dans `data/credits.txt` (`data/` est posé à la racine de l'app).
`data/demo.txt` est la ville de l'écran titre : une sauvegarde du bot.

## 5. Les langues

Les textes sont en français dans le code. L'anglais est dans `data/lang/en.txt`, lu par le jeu lui-même : ses mots courts
(« Port », « Glace », « Partir ») n'y ont pas le même sens que dans le dictionnaire commun. `lang/en.txt` n'a que ce que montre
UIKit.

## 6. Construire

```sh
sh tools/pc/apps.sh korinville           # PC (GlKit du PC d'abord : tools/mesa/build-iris.sh)
sh tools/office/build.sh korinville      # Pi
```

## 7. Ce qui est vérifié

- Banc Linux (llvmpipe) : `--selftest` 10 sur 10 ; tous les panneaux regardés, en français et en anglais, jusqu'à la métropole
  de niveau 50 en 1920×1080 ; cinq parties de gestes au hasard, dont deux sous ASAN et UBSAN : aucun plantage. Le calcul du
  jeu prend moins d'une demi-milliseconde par image ; le reste est au GPU.
- Korin PC sous QEMU q35 (`tools/korinville/pctest.py`) : lancement, `--selftest` 10 sur 10, écran titre complet, fonder une
  ville à la souris et au clavier, ville et options écrites dans `HOME:/korinville`, fermeture. Sans KVM ni GPU, une image y
  prend de 30 à 80 s : on n'y joue pas ; `--flat` (l'interface seule) sert à y essayer les entrées.
- Pi : compilé et lié en AArch64, jamais lancé.
- Vrai PC : essayé par l'utilisateur après la publication, « très fluide » et de bonne qualité (modèle du PC et images par
  seconde non relevés).
- **Pas confirmé** : le son sur de vrais haut-parleurs, `--direct` sur PC, et tout sur le Pi (V3D). Sans pilote GPU, le jeu
  passe par softpipe : il s'affiche, mais n'est pas jouable.
- Le paquet PC `korinville` 1.0.0 est publié (27/12/2026, korin-package) et installé sous QEMU par `sudo pkg add korinville`.
  Pas de paquet du Pi. Le menu et les messages d'UIKit en anglais attendent la prochaine version de `pc` (`res/lang/en.txt`).
