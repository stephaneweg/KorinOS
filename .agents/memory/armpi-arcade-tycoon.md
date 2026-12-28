# Korin Arcade (salle d'arcade, 27/12/2026)

- Demande : un tycoon de salle d'arcade « dans le même style » que Korinville. Proposition (`docs/etude/ARCADE-TYCOON.md`)
  acceptée, nom **Korin Arcade** (« Arcade Tycoon » existe sur Steam). Fait dans `src/apps/korinarcade`, doc `docs/KORINARCADE.md`.
- L'utilisateur trouvait son GDD « un peu poussif » : pas de stocks détaillés, trois crans de prix, un geste pour tout ramasser.
- **Sols et murs homogènes dans la section jeu** (demande de l'utilisateur) : `Hall::zone ()` ; ne pas revenir à un style par pièce.
- Le moteur (`gfx`, `ui`, `main`) est celui de `src/apps/korinville`, inclus : le toucher demande d'essayer les deux jeux.
- Banc : `tools/korinarcade/host.sh`, `bot.cpp`, `demo.cpp` (salle de l'écran titre), `pctest.py` (Korin PC sous QEMU, `--flat`).
- État : jeu complet, branche `claude/confident-mccarthy-vciz70`. Paquet PC 1.0.1 publié le 27/12 (comme Korinville). Essayé par
  l'utilisateur : « génial », « très fluide », boucle de jeu « addictive », « un sans-faute ». Reste : le son à confirmer, le Pi.

**Avis de l'utilisateur (28/12/2026)** sur Korinville, Korin Arcade et Donjon SARL : « superbes », la bonne direction artistique, les
assets marchent très bien ; les deux tycoons donnent l'impression de gérer son entreprise, et c'est amusant de voir les
personnages aller et venir. Il se demande si Korin Arcade peut simuler plus finement : salaires et factures périodiques,
puissance électrique maximale à faire augmenter (les kVA d'ORES), consommation facturée, commandes du snack à un fournisseur.
Proposé, pas commencé. Aujourd'hui : salaires et courant payés chaque soir (`Hall::power` : une part du prix), sans limite de
puissance ; ingrédients payés au plat, sans stock.
