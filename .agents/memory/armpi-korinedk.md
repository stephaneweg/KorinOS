# Korin EDK (client eD2k et Kad)

26/12/2026, `src/apps/korinedk`, `docs/etude/KORINEDK.md`. L'utilisateur a poussé un prototype et demandé les fonctions et
l'interface d'eMule/aMule, l'ajout de serveurs par `.met`, puis la publication.

* Moteur réécrit, vérifié contre aMule 2.3.3 (`tools/testing/korinedk/*.sh`, en root : adresse privée sur lo) et sous QEMU.
  Jamais essayé sur le vrai réseau avec ce moteur, ni sur une vraie machine, ni pour le Pi.
* Piège : pas d'accès au disque dans le fil de la fenêtre (17 s d'attente vues pendant qu'un gros fichier s'agrandit).
* Piège : un widget caché laisse ses pixels ; repeindre le fond avant `ui_w_draw (0)`.
* Pas fait : AICH, SecIdent, obfuscation des serveurs, intermédiaire Kad.
