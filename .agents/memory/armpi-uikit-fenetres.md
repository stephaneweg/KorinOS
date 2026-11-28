---
name: armpi-uikit-fenetres
description: "UIKit multi-fenêtres (31/10/2026) — choix de conception et pièges d'essai QEMU ; prérequis du System.Windows.Forms maison"
metadata:
  node_type: memory
  type: project
  originSessionId: 4fdb9b70-0630-4240-84e1-02945b4a9889
  modified: 2026-10-31T11:08:52.864Z
---

Dans main depuis le 31/10/2026 (commit 2914de4, uikit.abi version 182) : un bloc d'état par fenêtre, échangé avec les variables courantes par `ui_window_use`.

Choix à garder : la poignée est l'id d'Elegant ; `ui_w_event` route puis **rend** la fenêtre d'avant ; un dialogue `WF_MODAL` bloque **tout le programme** (comme ShowDialog), pas seulement son parent ; `ui_dropdown`, `ui_combobox`, `ui_popup` restent des menus sans cadre.

**Why:** WinForms ouvre plusieurs Form ; viendront ensuite événements bruts par widget, dessin personnalisé, taille préférée ([[armpi-but-dotnet]]).

**How to apply:** essais QEMU : le démarrage varie de 12 à 17 s (attendre 24 s avant le premier clic). Koton charge sa SoundFont 26 s : un dialogue semble figé tant que `vfs` est occupé, ce n'est pas un blocage. Une image avec des apps récentes refuse un uikit.so plus ancien (table plus courte) : comparer à une image complète de référence, pas au seul kit.

## Dialogues : widgets cachés, menus longs (28/11/2026)

- `ui_w_show (w, 0)` ne repeint pas ce qu'il y avait sous le widget, et `ui_w_draw (0)` d'un dialogue ne repeint pas
  le fond : des widgets superposés qu'on montre et cache selon un choix laissent leurs pixels (le dialogue des tâches
  planifiées). Repeindre le fond (`ui_fill` du jeton TJ_FACE, puis le trait des boutons) avant `ui_w_draw (0)`.
- Le menu d'une liste déroulante ne défile pas : au-delà d'une vingtaine d'éléments, une liste (`ui_list`) dans un petit
  dialogue (filtre en tapant) ; voir `app_choose` de src/svc/taskd/applet/applet.cpp.
- `ui_dialog_run (d, fn, 0)` : `fn` reçoit aussi le UN_ACTIVATE des boutons du bas (après leur réponse) ; un
  `ui_dialog_close (d, 1)` sur tout UN_ACTIVATE fait enregistrer Annuler. Ne fermer que pour les widgets voulus.
- ui_popup_ex : un relâché ne choisit qu'après un appui dans le menu ou un déplacement (sinon le menu remonté sous le
  pointeur prenait le relâché du clic d'ouverture).
- Essai QEMU du PC : Réglages ouvert sur un volet par `/apps/control.app/main tasks` tapé au moniteur après la connexion.
- Depuis le 28/11, un menu (ui_popup_ex) plus haut que l'écran défile : bandes à flèche en haut et en bas (le pointeur
  dessus fait défiler), molette, flèches du clavier ; `uk.pp[12..13]` gardent le défilement d'un menu repris.
