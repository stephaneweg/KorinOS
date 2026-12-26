# Korin EDK

Client eD2k et Kad écrit pour Korin OS, à la manière d'eMule et d'aMule (mêmes réseaux, même disposition). Aucun code
n'en vient : seules les constantes du protocole sont communes. Étude, choix et limites : `docs/etude/KORINEDK.md`.
Aide de l'utilisateur : `help_fr.md`, `help_en.md`.

| Fichier | Rôle |
|---|---|
| `md4.h`, `proto.h` | l'empreinte ; paquets, étiquettes, constantes |
| `core.h`, `impl.h`, `core.cpp`, `api.cpp` | le moteur : sa boucle, les serveurs ; les fonctions pour l'interface |
| `peers.cpp`, `files.cpp`, `store.cpp` | les clients ; les fichiers ; `server.met`, `nodes.dat`, filtres, réglages |
| `kad.h`, `kad.cpp`, `upnp.cpp` | Kad ; ouverture des ports |
| `ui.h`, `main.cpp`, `prefs.cpp` | la fenêtre, les menus, les préférences |
| `network`, `search`, `transfers`, `shared`, `messages`, `stats`, `player` (`.cpp`) | une page chacun |
| `lang/en.txt` | l'anglais (clés : les textes français du source) |

Construire : `sh tools/pc/apps.sh korinedk`. Essayer le moteur sans Korin : `tools/testing/korinedk/`.
