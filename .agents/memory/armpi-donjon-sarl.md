# Donjon SARL (jeu de gestion, 27/12/2026)

- Demande : un autre jeu de simulation « un peu déjanté », avec des modèles de Kenney ou de KayKit, « complet, pas un
  prototype ». L'utilisateur a choisi « Donjon SARL » parmi six idées et accepté la proposition (`docs/etude/DONJON-SARL.md`) le
  27/12 : les héros ne savent pas que tout est joué, parcours en ligne droite puis raccourcis à l'étoile 3.
- L'angle : du théâtre (scène et coulisses), pour se distinguer de *Dungeon Tycoon* (Steam, 2024).
- État : jeu complet écrit (`src/apps/donjonsarl`, `docs/DONJONSARL.md`), français et anglais, PC et Pi compilés ; essayé au banc
  Linux et sous QEMU PC. **1.0.0 publiée pour le PC le 27/12/2026 ; pas encore essayée par l'utilisateur.**
- Moteur partagé avec Korinville et Korin Arcade (`gfx`, `ui`, `main` de `src/apps/korinville`) : tout changement s'essaie sur les
  trois jeux. `Ui::rescale` : un grand panneau tient dans une petite fenêtre (pas encore pris par les deux autres).
- Les sept kits (CC0) sont venus de l'utilisateur et ne sont pas dans le dépôt : `dungeon.pak` y est, mais refaire les modèles
  demande de les redonner. Sites de Kenney et d'itch.io inaccessibles depuis le bac à sable du cloud.
- Pièges : ne pas chercher à ranger devant les héros (`sweep` refuse) ; les menus publiés d'UIKit attendent la prochaine version de `pc`.
