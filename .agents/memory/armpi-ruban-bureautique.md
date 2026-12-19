---
name: armpi-ruban-bureautique
description: "Ruban à la Office (Microsoft 365) pour Letters, Sheet, Slides, Base : src/lib/ribbon/ribbon.h partagé, glyphes tb-* en 32, docs/RUBAN.md ; 17/12/2026, branche claude/funny-feynman-x9zznr"
metadata:
  type: project
---

Le 17/12/2026, l'utilisateur a demandé « retravailler les apps de la suite bureautique (letters, slide, sheet et base)
pour avoir un menu ruban, comme dans Office, avec la même disposition », puis « que les rubans ressemblent vraiment à
ceux de Office ». Choix : l'aspect de Microsoft 365 (barre de titre avec barre d'accès rapide, titre et Rechercher
Alt+Q ; onglets soulignés de l'accent ; panneau en relief, groupes nommés, grands boutons 32 px, petits par trois,
lanceurs ↘, chevron Ctrl+F1 ; Fichier = Backstage), couleurs par les jetons du thème.

**Fait** : `src/lib/ribbon/ribbon.h` (en-tête C++, namespace rb ; pas dans UIKit : il faudrait le réécrire en C et
l'ajouter à la fin de uikit.abi pour les autres langages — l'utilisateur a noté que UIKit est en C, pas en asm) ;
`tools/icons/art.py` (~80 glyphes tb-* de plus), `build.py` TOOL_SIZES jusqu'à 32 ; Letters (Word), Sheet (Excel ;
bars.h, la barre de formule reste), Slides (PowerPoint ; lanceurs -> onglets du panneau latéral), Base (Access, en
français ; onglets contextuels table/requête/formulaire/état) ; traductions dans chaque lang-fr.txt et les mots du
ruban dans skel/sd0/res/lang/fr.txt ; aides help_*.md ; docs/RUBAN.md.

**Pièges** : une ligne `mot = trad` de l'app passe avant le dictionnaire commun pour toute l'app (« Insert » onglet
et bouton : un seul mot ; « Show » = « Diaporama » dans le commun, « Line » = « Ligne ») ; ui_tr_load enlève les
espaces de fin d'une clé (« More options: %s » plutôt que « More options: ») ; une ui_combobox ne rend pas
UN_ACTIVATE sur Entrée (son champ est un enfant) : noter la frappe (UN_CHANGE + WEV_KEY) puis Entrée ; les popups
s'ouvrent depuis la boucle, pas dans le rappel souris (le ruban rend le clic par event()).

**Essai** (19/12) : syntaxe sur l'hôte (g++ -fsyntax-only, en-têtes des kits par tools/kits/abi2c.py) ; construit
par tools/pc/apps.sh (Base demande DBKit, donc src/extra/sqlite-3.50.4) ; vu sous QEMU PC à 1280 et 1000 px : les
quatre rubans, le Backstage, les onglets, les groupes qui se replient ; Base avec une base Contacts ouverte. Pas
essayé sur le Pi ni avec une vraie souris. **Publié le 19/12 dans korin-package** (pub.py --no-push, korin-package poussé
à la main, KorinOS seulement sur la branche claude/funny-feynman-x9zznr, pas dans main) : PC letters 1.0.14, sheet
1.0.11, slides 1.0.10, base 1.0.1 (--abi 633), pc 2026.11.154 (--only res/lang/fr.txt et res/icons/glyph-tb-*,
--add-new ; repris par pc 2026.11.155 d'une autre session) ; Pi letters, sheet, slides 1.0.7, base 1.0.1, armpi
2026.11.61 (même --only). Construit pour le Pi dans le cloud : tools/cloud/setup.sh pwsh, tools/ci/pi_build.sh,
mkdir build/gcc/sdroot/gcc/include puis tools/gcc/kits.sh (pas besoin de GCC), ARCH=aarch64 tools/dbkit/build.sh,
tools/office/build.sh letters sheet slides base, pwsh build.ps1 (build/sdroot) ; git checkout -- prebuilt/ après.
Pas essayé sur le vrai Pi.
Sous QEMU, un clic sur une place vide de la barre de titre ou des onglets lance ui_window_drag : le geste dure jusqu'au
clic suivant, qui est perdu (le même partout : Paint, Files). Commencer un script de clics ailleurs.
Slides : la liste des polices ajoute la police du document (Liberation Sans…) si elle n'y est pas, comme Sheet.

**How to apply:** un nouvel onglet ou bouton : r.tab/group/large/small/icon dans build_ribbon de l'app, l'id d'un menu
existant ; un widget UIKit se crée APRÈS create() et se donne par widget() ; état par set_on/set_enabled dans le
refresh de l'app ; traduire le libellé et la bulle dans lang-fr.txt.
