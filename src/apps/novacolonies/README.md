# Nova Colonies, version native Korin

Port en C++ du jeu Godot **SpaceGame / Nova Colonies** (`~/projects/SpaceGame`), sans Godot : même jeu, mêmes règles,
mêmes ressources (modèles, textures, shaders, polices, sons, musiques, traductions), même interface.

## Ce qui vient de l'original

- **Les règles**, portées ligne à ligne depuis `scripts/core/*.gd` : bâtiments, recherches, vaisseaux, combats,
  simulation exacte hors ligne, raids, empires rivaux, objectifs, génération du monde. Le hasard reproduit celui de
  Godot (PCG32 de `RandomPCG`, `FastNoiseLite` copié des sources de Godot 4.4, licence MIT) : une même graine donne la
  même galaxie. Les sauvegardes sont du JSON compatible (`~/.novacolonies/`).
- **Les constantes** des scripts (tables de `defs.gd`, `models.gd`, `ui.gd`…), extraites en JSON puis en C++
  (`tools/gd_consts.py`, `tools/gen_consts.py`, `tools/gen_all.sh`).
- **Les shaders** `.gdshader` du jeu, lus tels quels et traduits en GLSL ES 3 au chargement (`src/gfx/shader.cpp`).
- **Les ressources** : KayKit (glTF), blocs de vaisseaux (OBJ), CraftPix (FBX convertis en glTF par
  `tools/fbx2gltf.py`), Kenney (sons), musiques et polices du jeu, traductions `locale/*.po`.

## Ce qui est écrit pour Korin

- **Rendu 3D** sur GlKit (OpenGL ES 3 par Mesa) : rendu hors écran recopié dans la fenêtre UIKit, ombre du soleil,
  lumières ponctuelles, transparences triées, HDR, lueur, tonemap Filmic de Godot (`src/gfx`).
- **Graphe de scène et Tween** à la façon de Godot (`src/gfx/scene.*`).
- **Interface** : les Control de Godot réécrits (ancres, conteneurs, StyleBoxFlat, thème, saisie), texte FreeType
  (`src/ui/control.*`, `canvas.*`), puis le HUD, les fenêtres, la galaxie 3D, la cinématique de combat, le
  didacticiel et l'écran d'accueil portés de leurs scripts (`src/ui`).
- **Son** sur AudioKit : effets décodés en mémoire et mélangés dans un thread, musique lue en flux avec fondu
  enchaîné, sons placés atténués comme l'AudioStreamPlayer3D de Godot (`src/audio/sfx.cpp`).

L'interface garde les couleurs du jeu (son thème bleu nuit fait partie de son identité), pas celles du thème du bureau.

## Ce qui manque ou diffère

- Pas de version AR (Quest), d'export web ni de Steam : seulement la version PC.
- Pas de préchargement derrière l'écran d'accueil : modèles et shaders se chargent à la première utilisation.
- Pas de SSAO ; lueur et ombres simplifiées par rapport au moteur Forward+ de Godot.
- Les sons placés n'ont qu'un panoramique gauche / droite.

## Construire, essayer, installer

Les ressources du jeu sont dans `game/` (refaites depuis le projet Godot par `tools/sync_game.sh`).
`lib/libglkit.a` (les relais de GlKit pour le PC) est refait depuis `/lib/glkit.so` à la première construction
(`tools/make_glkit.sh`, avec `tools/mesa/glkit` du dépôt).

```sh
python3 -I tools/build.py               # build/main (deux tâches : plus épuise les 64 descripteurs de Korin)
python3 -I tools/build.py test          # tests du cœur : RESULTAT : SUCCES
build/main headless profile=x fresh seed=42 shot=/tmp/a.png frames=60   # capture sans fenêtre
tools/install.sh                        # assemble build/novacolonies.app
tools/install.sh --install              # puis le copie dans /apps
```

Arguments de capture (comme ceux du jeu Godot) : `window=galaxy|research|…`, `cinematic=1|deathstar`,
`tutorial=<étape>`, `tip=<conseil>`, `splash=1|hold`, `intro=1`, `scenario=demo|multi`, `select=q,r`, `place=type`.
