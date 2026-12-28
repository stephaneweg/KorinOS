---
name: armpi-grimoire
description: Grimoire, le jeu de rôle de table avec un MJ LLM qui parle (src/apps/grimoire, games/) ; décisions de l'utilisateur et état
---

Grimoire (28/12/2026) : docs/GRIMOIRE.md. Moteur `src/apps/grimoire`, jeux dans `games/` (le premier : `corbeaux`).

Décisions de l'utilisateur :
- toute la narration est **parlée** ; on n'interrompt pas le MJ (micro ignoré sauf quand il attend une réponse) ;
- la mémoire du MJ est un **condensé** (statistiques, décisions, comportement observé), cinq minutes de paroles au plus ;
- les règles dépendent du jeu ; vue du dessus, une scène à la fois, défilement vers la voisine (Zelda sur Game Boy) ;
- **moteur et jeu séparés**, comme Doom et ses .wad (dossier ou archive `.grim`, mods empilables).

État : vérifié sur le banc Linux et contre un faux Mistral et un faux Claude (`tools/grimoire/mock.py`) ; lié pour le Pi.
Jamais lancé sous Korin, ni avec une vraie clé, ni avec un vrai micro.

Pièges :
- le rendu, l'interface et la fenêtre sont ceux de Korinville, inclus : `Ui::mark/turn` y ont été ajoutés pour Grimoire ;
- Claude ne rend pas en texte ce qu'il écrit entre deux outils : le récit d'avant un outil passe par `parler` (« narrateur ») ;
- l'historique envoyé ne se modifie jamais (blocs de réflexion, cache) : il s'allonge, ou repart du condensé.
