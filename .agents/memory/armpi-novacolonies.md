# Nova Colonies (port natif du jeu Godot SpaceGame)

Demande de l'utilisateur (26/12/2026) : porter son jeu Godot `~/projects/SpaceGame` (« Nova Colonies », gestion
spatiale 3D, ~19 000 lignes de GDScript) en jeu natif Korin en C++, sans Godot : « mêmes assets, même mécanique,
règles, même GUI, son… bref, même jeu ». Fait dans `src/apps/novacolonies` (27/12/2026), version PC seulement
(GlKit / Mesa Intel), ajouté à main à sa demande.

- Construction propre au projet : `python3 -I tools/build.py` (deux tâches : plus épuise les 64 descripteurs ;
  `make -j` s'y bloquait), pas `pibuild`. `lib/libglkit.a` refait depuis `/lib/glkit.so` (`tools/make_glkit.sh` avec
  `tools/mesa/glkit`). App assemblée par `tools/install.sh` (sous Korin) ; depuis le 28/12/2026 aussi dans le cloud ou WSL : `sh tools/pc/apps.sh novacolonies` (zlib, libpng et FreeType par `tools/pc/ftlibs.sh`).
- Ressources dans `game/` (113 Mo), copiées du projet Godot par `tools/sync_game.sh` : KayKit, Kenney (CC0), polices
  OFL, musiques du jeu, **et** vaisseaux CraftPix et blocs `spaceship_blocks_collection` — l'utilisateur a choisi de
  tout mettre dans le dépôt public malgré la licence CraftPix (pas de redistribution des fichiers bruts) et celle,
  inconnue, des blocs.
- L'interface garde les couleurs du jeu (thème bleu nuit de Godot), pas les jetons du bureau : identité du jeu.
- Vérifié en captures sans fenêtre (`build/main headless … shot=`) et lancé une fois en fenêtre (rendu, musique) ;
  la souris et le son n'ont pas encore été essayés par l'utilisateur.
- Pièges : `ak_open` rend 0 pour le premier flux (erreurs négatives) ; un plantage aléatoire dans Mesa (faute à
  +0x14 dans glkit.so) après des dizaines de lancements a disparu au redémarrage : état du pilote, pas du code.
- **Publié : novacolonies 1.0.0 (28/12/2026)**, demande de l'utilisateur ; archive de 91,2 Mo : GitHub refuse un fichier de plus de
  100 Mo, à surveiller si `game/` grossit (sinon `release = 1`). Vérifié sous QEMU : une image sans fenêtre (softpipe, 170 s).
- 28/12/2026, **1.0.1 publiée** : les miniatures (barre de construction, fenêtres) étaient à l'envers. Un `RenderTarget` a sa première ligne
  en bas : `TextureRect` retourne maintenant toujours `gl_tex` ; `Canvas::texture_id` sur un rendu demande `flip_y = true`.
  Vérifié avant / après par une construction native Linux (EGL sans surface, llvmpipe : quelques secondes ; `sfx.cpp` remplacé par un
  bouchon, `armgl_*` par EGL, `-Uunix`) : sous QEMU sans KVM, softpipe n'a rien rendu en 15 min avec `scenario=demo`.
