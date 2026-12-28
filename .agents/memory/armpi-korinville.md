---
name: armpi-korinville
description: "27/12 : Korinville, construction de ville en 3D isométrique (genre CityVille) sur GlKit, sans Godot ; modèles de Kenney (CC0), bot d'équilibrage, banc d'essai Linux"
metadata:
  type: project
---

Demandé le 26/12/2026 : « un CityBuilder, façon CityVille […] vraiment qualitatif niveau rendu, en 3D, projection
isométrique (caméra orthographique), sans godot mais sur glkit […] un jeu complet, pas un prototype, avec une vraie
progression », avec les kits de Kenney (kits.zip, hors du dépôt). Fait dans `src/apps/korinville`, doc `docs/KORINVILLE.md`.

- Cœur portable (`city`, `data`, `gfx`, `life`, `ui`, `game`, `panels`, `audio`) ; Korin seulement dans `main.cpp`. Mettre au
  point sur Linux : `tools/korinville/host.sh` (script de clics et captures), `bot.cpp` (économie). Bien plus rapide que QEMU.
- Interface entièrement en GL (pas d'UIKit par-dessus) ; un clic dans les 36 px du haut arrive **après** son relâché
  (`ui_event` le retient pour déplacer la fenêtre) : appui et relâché d'affilée, `events ()` rend une image entre les deux.
- PC : image relue et copiée par défaut (comme TerraCube) ; Pi : `armgl_window`. `--direct`, `--copy` pour comparer.
- Dictionnaire à part : `data/lang/en.txt` (tout texte ajouté y va).
- `data/city.pak` se refait avec `pack.py` et `KENNEY_KITS` ; changer `models.py` sans le refaire ne change rien au jeu.
- État au 27/12/2026 : jeu complet, branche `claude/confident-mccarthy-vciz70`. Essayé sur Linux et sous QEMU q35 (`pctest.py`,
  `--flat` : 30 à 80 s par image sinon) ; lié pour le Pi, jamais lancé. Essayé ensuite par l'utilisateur sur son PC : « très fluide », « très qualitatif ». **À faire** : son à confirmer, Pi,
  paquet du Pi. Paquet PC 1.0.0 publié le 27/12 (`pub.py korinville --new --no-push --api`, arbre `build/pc/sysroot` : celui
  de `build/pc/apps/sdroot` n'a pas l'icône ; sans `--no-push`, pub.py pousse la branche en cours sur main de KorinOS).
- Souris : la place d'un appui se compare à celle de la **dernière image**, pas du dernier événement (clics perdus sinon).
