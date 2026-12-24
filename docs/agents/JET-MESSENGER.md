# Jet : Messenger et la vitesse (02/12/2026) : où on en est

Session sur le ZBook, interrompue (ordinateur coupé). **Publié pour le PC le 24/12/2026** : jet 1.4.24 (patchs 0021 à
0023) et gcc 1.0.17 (libposix neuve), construits dans le cloud et essayés sous QEMU. Le Pi : pas construit.
Les mesures et les causes : `docs/WEBKIT.md` (« Messenger lent ») et `docs/POSIX.md` (« La réserve par thread »).

## Fait

| Quoi | Où | Essayé |
|---|---|---|
| WebSocket `wss` : messages retenus, envoi retardé | patch 0021 | ZBook, `tools/webkit/tests/latency/run.sh` |
| Worker : `WebAssembly.instantiate` sans réponse (messagerie chiffrée bloquée) | patch 0022 | ZBook, `feat.sh`, Messenger |
| Cache disque toujours vide, puis processus réseau mort en le relisant | patch 0023 (les deux) | ZBook, `many.sh` |
| Modèle de cache d'un navigateur | `engine_webkit.cpp` | ZBook |
| libposix : réserve par thread de malloc, verrous à attente active | `malloc_cache.c`, `pthread*.c` | ZBook : `test/malloctest.c`, `posixtest` ; QEMU PC : les mêmes, avec `dl` et `posixtest-cxx` ; **pas** le Pi |
| Jet retrouve son fichier par `/proc/self/exe` | `engine_webkit.cpp` (`self_path`) | QEMU : **sans effet pour un chemin relatif** (voir « Reste ») |

L'utilisateur : avec tous les correctifs (hors `self_path`), les conversations arrivaient instantanément.

## Les derniers essais « lents » n'étaient pas la bonne version

Lancé par un chemin relatif ou par son seul nom, un Jet d'essai démarre ses processus web et réseau avec
`/apps/jet.app/main` (le Jet installé, sans aucun correctif) : au journal du noyau, la fenêtre est `jet-main` et les
autres processus `jet`. D'où la correction de `self_path`. En attendant, lancer par le chemin complet et vérifier les
noms des processus ; fermer les autres fenêtres de Jet (même profil). Dans ces essais mélangés, ouvrir une
conversation restait très long : à remesurer avec la bonne version avant d'y chercher autre chose.

## Reste

1. `self_path` : `main.cpp` fait `chdir ("/")` avant le premier appel, et libposix ne déduit le chemin du programme
   qu'à ce moment : `./main` lancé d'un autre dossier retombe sur `/apps/jet.app/main`. Lire `/proc/self/exe` avant
   le `chdir`. En attendant, lancer un Jet d'essai par son chemin complet.
2. Pi : reconstruire et publier jet et gcc, après un essai de la réserve de malloc sur la carte. Le paquet `pc` et les
   autres programmes gardent l'ancienne libposix (liée en statique) jusqu'à leur reconstruction. Aussi : corriger `std::filesystem::space` dans libstdc++ ; envisager `-Werror=return-type`.
3. Idées non faites : `poll` de libposix sur un ensemble mêlé (environ 5 ms par attente), netd (vu à 96 % d'un
   cœur), `WTF::numberOfProcessorCores` qui rend 1, défilement sur un fil à part.

## Sur le ZBook (hors dépôt)

`~/jet-sdk` (SDK 1.4.8, sources patchées ; originaux dans `~/projects/jetbench/patchwork/`),
`~/projects/jetbench/jetlink-s` (la liaison : Skia du paquet `skia-dev`, `cdmclient.o`), libposix neuve dans
`~/projects/posixbuild` : `SPECS=-B$HOME/projects/posixbuild/B/ bash jetlink-s /tmp/jet-main`. `/tmp` (256 Mo) ne
tient qu'un Jet.
