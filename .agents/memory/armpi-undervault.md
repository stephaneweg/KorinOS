---
name: armpi-undervault
description: "Undervault (01/12/2026) : jeu d'aventure en vue subjective, C, src/apps/undervault ; 9 lieux, histoire, quêtes ; vérifié sur l'hôte seulement"
metadata:
  type: project
---

Demandé le 01/12 (« un jeu pseudo 3D de dungeon crawling, comme Dungeon Master », puis « un scénario complet, des donjons extérieurs »). Nom et contenu originaux (pas une reprise de DM).

* Code : main.c (jeu), render.h (rayons, portes minces, murs à trous, ciel, brume), art.h + art_world.h (tout généré), world.h (9 lieux, légende en tête), story.h (dialogues, quêtes). Étude : docs/etude/UNDERVAULT.md.
* Vérifier : `wsl sh tools/undervault/run.sh check` (chaque lieu), `run.sh story` (toute l'histoire par les fonctions du jeu), `run.sh shot n out.png "script"` (UV_AT, UV_FLAGS, UV_STATE).
* Construit pour le Pi (tools/office/build.sh, après tools/gcc/kits.sh : il a fallu créer build/gcc/sdroot/gcc/include) et le PC (tools/pc/apps.sh). Paquet app.undervault inscrit, **jamais publié**.
* **Pas essayé dans Korin** : tools/undervault/pctest.py (QEMU q35) ; ce PC n'a pas de QEMU Windows, celui de WSL n'a pas démarré Korin (journal du noyau vide).
* Pièges : PAD_X/PAD_Y sont des boutons de gamepad.h (ne pas les prendre pour des constantes de mise en page) ; a b x y sont pris par gamepause comme boutons ; les apostrophes cassent les heredoc du Bash de l'outil (passer par un fichier).
