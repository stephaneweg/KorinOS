---
name: armpi-grimoire
description: Grimoire, le jeu de rôle de table avec un MJ LLM qui parle (src/apps/grimoire, games/) ; décisions de l'utilisateur et état
---

Grimoire (29/12/2026) : docs/GRIMOIRE.md. Moteur `src/apps/grimoire`, jeux dans `games/` : `corbeaux` (30 min) et `braise`
(1 h 30 à 2 h, dehors enneigé, donjon, dragon).

Décisions de l'utilisateur :
- toute la narration est **parlée** ; on n'interrompt pas le MJ (micro ignoré sauf quand il attend une réponse) ;
- la mémoire du MJ est un **condensé** (statistiques, décisions, comportement observé), cinq minutes de paroles au plus ;
- le MJ a un ton chaleureux d'animateur, avec parfois de l'humour (consignes du moteur, et rappel près de chaque parole : la
  consigne seule ne suffit pas à voxtral-small) ;
- les règles dépendent du jeu ; vue du dessus, une scène à la fois, défilement vers la voisine (Zelda sur Game Boy) ;
- **moteur et jeu séparés**, comme Doom et ses .wad (dossier ou archive `.grim`, mods empilables).
- le MJ d'essai est Mistral (mistral-small, voxtral) ; **les essais se font d'abord sur Korin PC**, pas sur le Pi ;
- **le MJ interroge chacun à tour de rôle**, une proposition au groupe **se vote** (son auteur compte pour un oui), et chaque héros
  **se déplace seul** dans la scène ; le moteur le garantit (`party.cpp`), pas le modèle ;
- fonctionnement, vue, combats et façon de parler : l'utilisateur dit que c'est ce qu'il imaginait, ne pas les refondre ;
- plus tard : campagnes, sauvegarde sur serveur et rappel « Précédemment… » (docs/etude/GRIMOIRE-CAMPAGNES.md). Serveur en
  REST, d'abord natif de Korin et lançable sur la même machine (jeu sur localhost), portable ensuite ; sécurité de base
  seulement (pas de données personnelles, pas exposé à l'extérieur).

État : vérifié sur le banc Linux, contre un faux Mistral et un faux Claude (`tools/grimoire/mock.py`), et en partie avec le vrai
Mistral (voxtral-small) ; lié pour le Pi et le PC. **Publié pour le PC le 29/12 (grimoire 1.0.1, korin-package)**, pas pour le Pi. Essayé par
l'utilisateur sur son PC sous Korin : le conteur, la voix et le micro marchent. Jamais de clé dans le paquet : korin-package est public.

Pièges :
- un petit modèle raconte au lieu d'appeler l'outil, juge mal une énigme, dévoile l'intrigue : le corriger dans le moteur ou les
  données (`secrets`, `words`, actions listées), pas par une consigne de plus ;
- `Model.push()` rend l'objet : écrire `m.push (…) and … and m.pop ()`, jamais `or` (rien ne se dessinerait) ;
- le rendu, l'interface et la fenêtre sont ceux de Korinville, inclus : `Ui::mark/turn` y ont été ajoutés pour Grimoire ;
- Claude ne rend pas en texte ce qu'il écrit entre deux outils : le récit d'avant un outil passe par `parler` (« narrateur ») ;
- Claude Code (29/12, demande de l'utilisateur : « claude cli se connecte en MCP au jeu ») : `claudecode.cpp`, le jeu lance la CLI
  comme le copilote de Koton ; pas d'outil « demander » qui bloque, un tour = un message. La consigne passe par
  `--system-prompt-file` ; `/bin/claude` de Korin ajoute ses serveurs MCP (korin, cortex), cachés par `--disallowedTools`. Vrai
  Claude sur le banc : première phrase 1 à 2 s, 4 à 8 s quand il appelle des outils avant ; opus bien meilleur conteur que haiku.
  Pas essayé dans Korin ;
- sac (utilisateur, 29/12) : l'arme en main et 4 cases, en icônes ; la quête à part ; un objet trouvé ne se perd jamais ;
- voix (utilisateur, 29/12) : Baptiste est le MJ ; il **imite** les personnages (« trop génial »), par transformation du son dans le
  moteur (`mimic.cpp`) ; Marie en réserve pour les femmes et les enfants (`mimic = 2`) ;
- « vous avez les trois cloches », puis « tu ne l'as pas » (utilisateur, 29/12, pas reproduit à l'identique) : le MJ ne voyait les
  sacs qu'au condensé ; ils sont depuis joints à chaque parole. `brain = auto` prend Mistral dès que sa clé est là ;
- l'historique envoyé ne se modifie jamais (blocs de réflexion, cache) : il s'allonge, ou repart du condensé.
- vue (30/12/2026, demandé par l'utilisateur) : du dessus (85°) et **en perspective**, pas orthographique ; `View::fov` de
  Korinville (0 : orthographique, les autres jeux ne changent pas), `view` et `fov` dans config.ini, bouton « Vue » en pause : perspective,
  à plat (`fov = 0`, pour comparer), inclinée.
