# Korin Arcade (salle d'arcade, 27/12/2026)

- Demande : un tycoon de salle d'arcade « dans le même style » que Korinville. Proposition (`docs/etude/ARCADE-TYCOON.md`)
  acceptée, nom **Korin Arcade** (« Arcade Tycoon » existe sur Steam). Fait dans `src/apps/korinarcade`, doc `docs/KORINARCADE.md`.
- L'utilisateur trouvait son GDD « un peu poussif » : pas de stocks détaillés, trois crans de prix, un geste pour tout ramasser.
- **Sols et murs homogènes dans la section jeu** (demande de l'utilisateur) : `Hall::zone ()` ; ne pas revenir à un style par pièce.
- Le moteur (`gfx`, `ui`, `main`) est celui de `src/apps/korinville`, inclus : le toucher demande d'essayer les deux jeux.
- Banc : `tools/korinarcade/host.sh`, `bot.cpp`, `demo.cpp` (salle de l'écran titre), `pctest.py` (Korin PC sous QEMU, `--flat`).
- État : jeu complet, branche `claude/confident-mccarthy-vciz70`. Paquet PC 1.0.1 publié le 27/12 (comme Korinville). Essayé par
  l'utilisateur : « génial », « très fluide », boucle de jeu « addictive », « un sans-faute ». Reste : le son à confirmer, le Pi.
- **Refonte de l'économie (28/12/2026, dans main, paquet PC 1.1.0 publié le 28/12 ; une 1.0.2 au même contenu est sortie par erreur quelques minutes avant)** : `econ.cpp`, étude
  `docs/etude/KORINARCADE-ECONOMIE.md`. Décisions de l'utilisateur : pour tous, avec une aide de gestion (pas de mode séparé) ; facture en
  fin de semaine ; surcharge = coupure ; stock de **produits finis**, pas d'ingrédients ; **loyer qui monte** à chaque pièce, travaux payés
  une fois. Essayée au banc Linux et sous QEMU PC (selftest, écran titre, une ancienne partie) : reste le Pi, et l'avis de l'utilisateur.
- Construire l'app dans le cloud sans l'OS ni Mesa : `setup.sh root base toolchains` (20 min), `tools/posix/build.sh`,
  `glkit-pc-from-pkg.sh` avec le `pc-*.opk` de korin-package, `apps.sh korinarcade` ; le sysroot d'essai se tire du même paquet.
- Kits redonnés le 28/12 (Mini Arcade, Mini Shop, Mini Characters, Food, Prototype, Restaurant, Furniture), hors du dépôt : il manque encore
  Road Block, Toy Car et City pour tout refaire ; `pack.py --add` suffit pour ajouter des modèles.

**Avis de l'utilisateur (28/12/2026)** sur Korinville, Korin Arcade et Donjon SARL : « superbes », la bonne direction artistique, les
assets marchent très bien ; les deux tycoons donnent l'impression de gérer son entreprise, et c'est amusant de voir les
personnages aller et venir. Il se demande si Korin Arcade peut simuler plus finement : salaires et factures périodiques,
puissance électrique maximale à faire augmenter (les kVA d'ORES), consommation facturée, commandes du snack à un fournisseur.
Fait : la refonte ci-dessus.
