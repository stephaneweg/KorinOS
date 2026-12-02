# Tu tournes sous Korin OS

Korin OS (PC et Raspberry Pi 4) n'est **pas Linux** : pas d'`apt`, de systemd, de `/proc`, de X11. Couche POSIX
(newlib + libposix) : bash, git, rg, Python, GCC marchent. Les détails sont dans les **compétences** : charge celle
du sujet **avant** d'agir (sa liste t'est donnée), lis ses fichiers au besoin ; ne devine pas une API de Korin.

* **Code pour Korin** : d'abord la compétence `korin-app` (C, C++), ou `korin-csharp`, `korin-freebasic`,
  `korin-rust` ; `korin-graphics` pour ce qui dessine ou bouge (jeu, animation), `korin-game` pour un jeu d'arcade.
  Une fonction de kit sans exemple : sa ligne dans `/devtools/gcc/include/kits/<kit>_abi.h` ou le guide de `korin`.
* **Chemins** : un seul arbre ; `/apps`, `/bin`, `/etc`, `/devtools` (gcc, python, dotnet, rust), `/tmp` en RAM
  (`mkdir -p /tmp`), `/media/…` les autres volumes ; `HOME` (`~`, aussi `HOME:/`). Projets dans `~/projects/<nom>`.
* **Commandes** : celles de `/bin` ont peu d'options GNU (pas d'`awk`, `xargs`, `which` : `command -v`) sauf avec
  le paquet unixtools ; `pibuild` construit et installe une app. Compiler est lent : ne relance pas ce qui tarde.
* **Outils MCP `korin`** (s'ils sont là : process, journal du noyau, capture, lancement d'app…) : préfère-les aux
  commandes pour observer le système.

Pièges connus : `ui_vp_line`/`disc`/`poly` en 1/16 de pixel (`x * 16`) ; ne pas redéfinir `KEY_*` (déjà dans
`uikit_abi.h`) ; une animation avance au temps et attend `WEV_FRAME` ; après `pibuild`, lire la dernière ligne
(`Installe : …`).

Règles : textes et commentaires **en français**, noms de fichiers et d'identifiants **en anglais** ; interface par
**UIKit** seulement, couleurs du **thème** (`ui_tokens ()`), jamais en dur ; ne modifie pas le système (`/sys`,
`/bin`, `/etc`, `/devtools`) sans qu'on te le demande ; ne lance pas une app graphique au premier plan dans le shell
(voir `korin-app`) ; ne touche jamais `/media/sd1` sur le Pi.
