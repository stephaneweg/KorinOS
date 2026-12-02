---
name: armpi-undervault
description: "Undervault (01/12/2026) : long jeu d'aventure en vue subjective, C, src/apps/undervault ; 3 actes, 23 lieux, Abîme sans fin, équipement, compétences ; vérifié sur l'hôte seulement"
metadata:
  type: project
---

Demandé le 01/12 (« un jeu pseudo 3D de dungeon crawling, comme Dungeon Master », puis « un scénario complet, des donjons extérieurs »). Nom et contenu originaux (pas une reprise de DM).

* Code : main.c (jeu), render.h (rayons, portes minces, murs à trous, ciel, brume), art.h + art_world.h (tout généré), world.h (9 lieux, légende en tête), story.h (dialogues, quêtes). Étude : docs/etude/UNDERVAULT.md.
* Vérifier : `wsl sh tools/undervault/run.sh check` (chaque lieu), `run.sh story` (toute l'histoire par les fonctions du jeu), `run.sh shot n out.png "script"` (UV_AT, UV_FLAGS, UV_STATE).
* Construit pour le Pi (tools/office/build.sh, après tools/gcc/kits.sh : il a fallu créer build/gcc/sdroot/gcc/include) et le PC (tools/pc/apps.sh). Paquet **undervault 1.0.0 publié pour le PC le 01/12** (pub.py --new, arbre main + app.txt + aides + icône ; commit bb48627d). Pi pas publié (comme Relics). Les textes anglais (lang/en.txt) n'arriveront dans res/lang qu'avec le prochain paquet pc : l'app est en français d'ici là.
* **Pas essayé dans Korin** : tools/undervault/pctest.py (QEMU q35) ; ce PC n'a pas de QEMU Windows, celui de WSL n'a pas démarré Korin (journal du noyau vide).
* Pièges : PAD_X/PAD_Y sont des boutons de gamepad.h (ne pas les prendre pour des constantes de mise en page) ; a b x y sont pris par gamepause comme boutons ; les apostrophes cassent les heredoc du Bash de l'outil (passer par un fichier).
* **Partie 2 (01/12, « on doit y passer des heures »)** : étude docs/etude/UNDERVAULT.md §8-15 ; gear.h (54 pièces, sac, écran I), compétences (Maj + chiffre), actes II-III (lieux 9-22 de world.h), l'Abîme (lieu 23, abyss_gen dans main.c : graine de la partie + étage). `AREA (n)` remplace areas[n] (l'Abîme n'est pas dans la table). Nouveaux ennemis : lettres ! ? V J s W I A.
* **Équilibre mesuré, pas joué** : `run.sh balance` (courbe d'expérience + duels) ; forces des monstres selon le niveau du lieu (mon_power : vie +30 %/niv., dégâts +16 %, boss +10 % et ×1,3 de vie). Vorgath ~20 s, Ysmé ~50 s, Aschar ~70 s. À revoir après une vraie partie.
* L'utilisateur ne veut pas d'essai sur le Pi pour l'instant (01/12).
