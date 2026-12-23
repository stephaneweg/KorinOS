# Manuscrit (atelier de roman avec copilote IA)

Commencé le 23/12/2026, `src/apps/manuscript`, `docs/DESIGN-MANUSCRIT.md`. Demandé par l'utilisateur : import `.md`, copilote
comme Koton et KorinStudio, avec accès au manuscrit ouvert et passages référencés pour des modifications ou des relectures.

* Essayé dans QEMU (PC et Pi) avec un FAUX `claude` ; jamais avec le vrai compte dans Korin, ni sur une vraie machine.
* Publié le 23/12/2026 : manuscript 1.1.0 (avec les fiches, F5), PC et Pi. Les versions suivantes, à sa demande seulement.
* Fait ensuite, PAS publié : les tomes, l'import récursif d'un dossier, l'import depuis un dépôt git, envoyer et récupérer (Ctrl+G).
  Le roman importé d'un dépôt va dans `manuscript/` du dépôt ; réécrire les chapitres d'origine : à lui demander.
* « Pas dans Bureautique » : le lanceur s'arrêtait à 128 apps (`AP_MAX`, porté à 250), corrigé dans le paquet système, pas publié ;
  on ne sait pas si sa machine en a plus de 128. Ensuite : export docx, pdf, epub.
* `ui_rbox (…, c1, c2)` : c1 et c2 sont un dégradé, pas un fond et un bord.
* Le moteur du copilote est `src/lib/copilot` (Koton garde sa copie, `ui/copilot.h`).
* Pièges : UIKit lit un raccourci de menu par sa première lettre (« Ctrl+Entrée » = Ctrl+E, « Alt+Haut » = Alt+H) : l'app les
  traite elle-même ; F11 est pris par Elegant (diagnostic). QEMU a un clavier AZERTY : `ctrl-w` y fait Ctrl+Z ; `type:` envoie Entrée.
