# Manuscrit (atelier de roman avec copilote IA)

Commencé le 23/12/2026, `src/apps/manuscript`, `docs/DESIGN-MANUSCRIT.md`. Demandé par l'utilisateur : import `.md`, copilote
comme Koton et KorinStudio, avec accès au manuscrit ouvert et passages référencés pour des modifications ou des relectures.

* Essayé dans QEMU (PC et Pi) avec un FAUX `claude` ; jamais avec le vrai compte dans Korin, ni sur une vraie machine.
* Publié le 23/12/2026 : manuscript 1.2.0, PC et Pi. Les versions suivantes, à sa demande seulement.
* La 1.2.0 a les tomes, l'import récursif d'un dossier, l'import depuis un dépôt git, envoyer et récupérer (Ctrl+G).
  Le roman importé d'un dépôt va dans `manuscript/` du dépôt.
* « Pas dans Bureautique » : le lanceur s'arrêtait à 128 apps (`AP_MAX`, porté à 250), corrigé dans pc 2026.11.162 et armpi 2026.11.67, publiés ;
  on ne sait pas si sa machine en a plus de 128. Ensuite : export docx, pdf, epub.
* Page mise en forme (façon Word, barre d'outils, menu Format ; jamais de signes Markdown à l'écran, demande de l'utilisateur) : faite le
  23/12, publiée en 1.3.0 (PC et Pi). L'import de son dépôt de roman a marché chez lui (tomes, parties, chapitres).
* 1.4.0 (publiée le 23/12/2026, PC et Pi) : « Publier sur git » réécrit les passages changés dans les fichiers d'origine
  (`origin.*`), et mode lecture (F4, `read.cpp`) ; les deux demandés par l'utilisateur. Corrige aussi un défaut de la 1.3.0 :
  les titres gardés dans le texte à l'import devenaient du gras au lieu d'intertitres.
* Essai de git sous QEMU à plusieurs machines : une publication avec fusion prend près d'une minute, ce n'est pas un blocage.
* `ui_rbox (…, c1, c2)` : c1 et c2 sont un dégradé, pas un fond et un bord.
* Le moteur du copilote est `src/lib/copilot` (Koton garde sa copie, `ui/copilot.h`).
* Pièges : UIKit lit un raccourci de menu par sa première lettre (« Ctrl+Entrée » = Ctrl+E, « Alt+Haut » = Alt+H) : l'app les
  traite elle-même ; F11 est pris par Elegant (diagnostic). QEMU a un clavier AZERTY : `ctrl-w` y fait Ctrl+Z ; `type:` envoie Entrée.
* `pub.py` refuse un paquet tant que le précédent (même index) n'est pas poussé ; `tools/office/build.sh` ne copie pas `help_*.md` :
  les poser dans `build/sdroot/apps/<app>.app` avant `--pi`.
* 1.5.0 (publiée le 23/12/2026, PC et Pi) : l'**entretien** (« grilling ») : `ask_question`, journal `interviews/*.md`, bilan, rangement après
  accord seulement (verrou dans `Tools::call`). Vérifié contre un faux Claude (banc et QEMU), pas encore avec le vrai.
* Publier pour le Pi : `tools/office/build.sh` construit dans `build/office/sdroot`, `pub.py --pi` lit `build/sdroot` : copier `main` de l'un à
  l'autre, sinon l'ancien programme part (vu à l'essai à blanc de la 1.5.0).
