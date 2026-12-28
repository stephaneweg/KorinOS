# Mots de passe (gestionnaire au-dessus de keyvault)

26/12/2026, `src/apps/passwords`, `docs/MOTS-DE-PASSE.md`. Demande : ranger, montrer, copier ou coller directement, avec un
générateur. Première partie faite (app, générateur, copie secrète, sauvegarde), PC seulement ; pas publiée à cette date.

* Un fichier à l'app (`HOME:/passwords/vault.kpw`), pas un secret du coffre par fiche : keyvault se vide si le mot de
  passe de session est remis à zéro sans l'ancien ; le mot de passe de secours rouvre alors les fiches.
* `CLIP_SECRET` dans `clipd.c` (pas dans l'asm) : à publier avec le paquet `pc`, comme le dictionnaire anglais.
* Piège : `KV_UNLOCK` d'un compte sans coffre le crée avec n'importe quel mot de passe ; passer par `kv_get` (la carte).
* Piège : UIKit ne reconnaît que lettres, chiffres et F1-F12 dans les raccourcis, avec `Ctrl+`, `Maj+`, `Alt+` (pas
  « Shift+ », pas « Ctrl+, » : le raccourci des Préférences de Korin EDK ne marche donc pas).
* Piège : une vue non marquée (`ui_view_dirty`) garde son ancien dessin quand on la remontre ; dans un dialogue, il faut
  `ui_view_flush` soi-même ; Entrée dans un champ rend UN_ACTIVATE du champ, pas le bouton par défaut.
* Collage direct (28/12/2026) : Ctrl+Alt+P, `src/sys/elegant/fill.c` (`WS_OP_FILL`, cette app seule) et `fill.cpp` ; l'app
  est unique (fichier `request`). Elegant, le noyau (`WS_POST` sans événement) et le dictionnaire : paquet `pc`.
* Reste (validé par l'utilisateur comme suite) : import CSV ; remplissage dans Jet plus tard.
