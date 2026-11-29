# llama.cpp : les gros blocs par mmap (pour une session cloud)

But : faire entrer dans le dépôt, proprement, le correctif qui permet à llama.cpp de charger un modèle dont un
bloc dépasse 2 Go (Gemma 4 26B-A4B : 16,9 Go). La session cloud **ne peut pas construire ni tester** (ni Korin,
ni cmake de Korin) : elle prépare les fichiers, la vérification se fait ensuite sous Korin PC par l'utilisateur.

## Le problème (constaté le 29/11/2026 sous Korin PC)

`llama-server -m gemma-4-26B-A4B-it-UD-Q4_K_M.gguf` échoue :

```
ggml_aligned_malloc: insufficient memory (attempted to allocate 7979.84 MB)
llama_model_load: error loading model: unable to allocate CPU buffer
```

La RAM est libre (30 Go sur 32). Mesures :

| Essai | Résultat |
|---|---|
| `sbrk (2 Go)` direct | réussit : le noyau (`sys_sbrk`, 64 bits) n'est pas en cause |
| `malloc (2047 Mo)` | réussit |
| `malloc (2048 Mo)` et plus | renvoie 0 |
| Python `bytearray` de 2 Go | refusé (même cause), 3 blocs de 1 Go : réussis |

Cause : le `malloc` de newlib (`mallocr.c`, `request2size`) convertit la taille en `int` et refuse tout bloc
de 2^31 octets ou plus. Rien à voir avec la mémoire de Korin. `mmap` anonyme (`SYS_VM_MAP`, paresseux) n'a pas
cette limite. À noter pour plus tard : tout programme de Korin est borné à 2 Go par `malloc` ; une correction
dans newlib ou `libposix` serait plus générale, mais demande de relier tous les programmes.

## Le correctif (déjà écrit, sur la machine de l'utilisateur)

Trois fichiers de `tools/llamacpp/` :

1. `0001-ggml-gros-blocs-par-mmap.patch` (patch de llama.cpp au commit `af5c583`, fichier `ggml/src/ggml.c`) :
   si `GGML_KORIN_BIGALLOC` est défini, `ggml_aligned_malloc` prend par `mmap` (`MAP_PRIVATE | MAP_ANONYMOUS`)
   tout bloc de `GGML_KORIN_BIGALLOC` octets ou plus, et `ggml_aligned_free` le rend par `munmap (ptr, size)`
   (ggml passe la même taille aux deux). Les petits blocs gardent `posix_memalign` / `free`.
2. `toolchain-korin.cmake` : `-DGGML_KORIN_BIGALLOC=0x40000000UL` ajouté aux `CMAKE_C_FLAGS_INIT` et
   `CMAKE_CXX_FLAGS_INIT` (seuil de 1 Go) ; une ligne de commentaire l'explique.
3. `build.sh` : après `git checkout -q -f "$LLAMA_COMMIT"`, `git -C "$S" apply "$HERE/0001-ggml-gros-blocs-par-mmap.patch"` ;
   l'en-tête ne dit plus « aucun patch » mais « un seul correctif ».

Le contenu exact est dans la copie de travail (`git status` : ces trois fichiers, dont le patch non suivi). Si le
dépôt de la session cloud ne les a pas, les recréer d'après la description ci-dessus ; le patch fait 24 lignes
ajoutées dans `ggml.c` (un `#include <sys/mman.h>` sous `#ifdef GGML_KORIN_BIGALLOC`, la branche `mmap` au début
de la partie `posix_memalign`, la branche `munmap` / `free` dans `ggml_aligned_free`).

## À faire dans la session cloud

1. Vérifier que le patch s'applique : cloner llama.cpp au commit `af5c583` et lancer `git apply --check` avec le
   patch (sur Linux, sans construire).
2. `tools/llamacpp/README.md` : corriger toute phrase disant « aucun patch » ; ajouter un paragraphe
   « Blocs de 2 Go et plus » avec le tableau et la cause ci-dessus ; ajouter au passage le piège
   « `malloc` de newlib plafonné à 2 Go » à la liste des pièges.
3. `.agents/memory/armpi-llamacpp-openjarvis.md` : ajouter, avec la date du 29/11/2026, le piège du `malloc` à
   2 Go et la solution (un fichier par sujet, pas de nouveau fichier).
4. Paquet : le contenu du paquet `llamacpp` change (binaires reconstruits) : `llamacpp = 1.0.1` dans
   `tools/pkg/versions.ini` (`mkrepo.py --bump`, voir `korin-dev-packages`). **Ne pas publier** : les binaires
   se construisent sous Korin (`bash tools/llamacpp/build.sh`, `JOBS=3`), pas dans le cloud.
5. Commit en français, « llama.cpp : les blocs de 2 Go et plus par mmap (malloc de newlib plafonné) ».

## Vérification (par l'utilisateur, sous Korin PC)

```bash
bash tools/llamacpp/build.sh            # une demi-heure ; remplace build/pc/llamacpp/tree/bin
# garder une copie de /bin/llama-server et /bin/llama-cli avant de les remplacer
llama-server -m ~/models/gemma-4-26B-A4B-it-UD-Q4_K_M.gguf -c 32768 -t 8 --port 8080
```

Attendu : plus d'erreur « insufficient memory », « model loaded » dans le journal. Tuer le serveur par SIGKILL
(il ne se termine pas sur SIGTERM, voir le README). Ne pas tester par des allocations géantes : un essai à
40 Go a gelé le PC.

## Pas dans ce chantier

Le choix du modèle (Gemma 4 26B-A4B, repli E4B), la configuration de Vibe (`~/.local/vibe/config.toml`) et
Colibri sont des suites à faire sous Korin avec l'utilisateur.
