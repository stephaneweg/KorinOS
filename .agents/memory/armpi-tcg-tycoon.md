# Tycoon d'éditeur de cartes à collectionner : Booster & Cie

28/12/2026 : **jeu complet écrit** (`src/apps/boostercie`, docs/BOOSTERCIE.md ; proposition : docs/etude/TCG-TYCOON.md), français et anglais, PC et Pi compilés,
essayé au banc Linux et sous QEMU PC ; **paquet PC 1.0.2 publié le 28/12/2026** (icône, table au magasin, palette expliquée, choix de l'extension par présentoir) ; l'utilisateur y joue. Choix de l'utilisateur : éditeur de TCG, avec
atelier de conception, imprimerie, magasin et salle de tournoi, dans **un seul complexe**. Il aime surtout « le côté vivant des
petites personnes qui vont et viennent ». 
**Décidé le 28/12/2026** : nom Booster & Cie ; on ne joue pas aux cartes et on ne les conçoit pas, c'est dans le scénario (« on a
créé telle extension, telle carte ») ; **vue hélicoptère**, sans entrer dans les détails. Une extension suit le studio de Korin Arcade : direction, développement avec dilemmes, puis
**il valide la sortie** (étape neuve : dans Korin Arcade, un jeu fini sort tout seul, `Hall::release`).

- Autres idées qu'il a aimées : **karting**, bar à jeux de société (et l'aquarium, qu'il a proposé). Écarté : le parc
  d'attractions, « déjà fait et refait ». Il préfère des activités qu'on pourrait vraiment ouvrir, pas forcément décalées.
- Essai `tools/tcgtycoon/metagame.cpp` : si tous copient le vainqueur, le métagame s'effondre sur une faction ; avec 3 joueurs
  sur 5 fidèles à la leur, il reste varié.
- **Demandes pendant la réalisation** : la salle de jeu à gauche du magasin, côté rue ; une ambiance propre à chacun ; pouvoir
  agrandir au fil du jeu ; des détails comiques (peseurs de boosters, scalpeurs, erreurs d'impression) ; le style graphique
  d'Arcade et de Donjon SARL.
- Moteur partagé avec trois autres jeux (`gfx`, `ui`, `main` de `src/apps/korinville`). `booster.pak` se refait avec les kits CC0 de
  l'utilisateur, absents du dépôt.
- Pièges : cache Mesa périmé au banc (« instruction illégale ») : `MESA_SHADER_CACHE_DIR` neuf. Les noms des cartes sont dans la
  sauvegarde, dans la langue où ils ont été inventés.
- Piège : le `printf` de Korin ignore les arguments numérotés (`%1$s`) et la glibc les accepte : le banc Linux ne montre rien.
