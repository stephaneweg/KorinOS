# Intégration continue

But : voir une régression dès le commit fautif. Le workflow `.github/workflows/ci.yml` (GitHub
Actions, exécuteur `ubuntu-24.04`) tourne à chaque push, à chaque pull request, et à la main (onglet
Actions, « Run workflow »).

Jusqu'au 19/12/2026, la CI tournait sous Windows et n'assemblait que l'asm (`build.ps1` seul) : elle démarrait le
noyau en assembleur, sans aucune partie en C. Elle échouait depuis le 18/11/2026 (le module `ext4fs`, en C, manquait),
et le noyau asm est retiré : elle construit maintenant la carte sous Linux, noyau C et parties en C comprises.

1. **Outils** : `tools/cloud/setup.sh` (étapes `root`, puis `base toolchains qemu pwsh` avec `X86_TC=0`) :
   FASMARM assemblé depuis les sources du dépôt, la chaîne `aarch64-onyx-elf-14.2`, QEMU ≥ 9.0 pour la machine
   `raspi4b` (Ubuntu 24.04 n'a que QEMU 8.2 : QEMU 10.2.1 construit), PowerShell pour `build.ps1`. Gardés en
   cache (`~/korin-cloud`, la chaîne ; clé : le contenu de `setup.sh`).
2. **La carte** : `sh tools/ci/pi_build.sh` : le noyau commun en C (`tools/pi/kernel.sh`), libposix, les kits,
   services et programmes du système en C (`tools/kits/build_c.sh`, `tools/svc/build_c.sh`,
   `tools/sys/build_c.sh`), puis `pwsh build.ps1` (l'assembleur, les modules de démarrage, `build/sd.img`). Les
   parties construites hors de la carte de base (WebKit, OpenSSL, bureautique, émulateurs, GCC, .NET, `pkg`…) ne
   sont pas refaites : `build.ps1` saute ce qui manque dans `build/<partie>/sdroot` (et `mkrepo` les paquets sans
   fichiers). Journaux : `build/ci-logs/`.
3. **Démarrage** : `tools/ci/boot_test.py` lance `build/pi/kernel8.img` dans QEMU raspi4b sans
   affichage, avec les modules de démarrage de la ligne `initramfs` de `boot/config.txt` (comme
   `tools/qemu_drive.py`) et `build/sd.img`, et attend sur l'UART, dans l'ordre :

   | marqueur | texte attendu | source |
   |---|---|---|
   | noyau lancé | `noyau commun en C` | `src/kernel/arch/pi/pi_main.c` |
   | noyau prêt | `Noyau prêt.` | `src/kernel/arch/pi/pi_main.c` |
   | init | `Init : services de démarrage (initramfs)` | `src/kernel/arch/pi/pi_main.c` |
   | / servi | `Démarrage prêt : / est servi` | `src/kernel/core/boot.c` |
   | Elegant | `elegant : ecran pris, en service` | `src/sys/elegant` |
   | fin du démarrage | `init2 : preload : ` | `src/svc/init2` |

   Échec immédiat sur une exception du noyau (`Exception du noyau`, `Exception inattendue`, `PANIQUE : `),
   `: faute, process tué` (un programme planté pendant le démarrage), framebuffer ou mémoire d'Elegant en échec ;
   échec aussi au-delà du délai (240 s en CI, 180 s par défaut ; il faut 5 s dans le cloud). Si un message change
   dans le code, mettre à jour `MARKERS` / `FATAL` du script.
4. **En cas d'échec** : le journal UART est affiché dans le job, et l'artefact
   `boot-failure-<commit>` (7 jours) garde `ci-uart.log`, `ci-logs/`, l'initramfs, les noyaux, les modules et
   `sd.img`, pour rejouer le démarrage en local.

## En local

Sous Windows :

```powershell
wsl sh tools/pi/kernel.sh   # et les parties en C (docs/CONSTRUIRE.md)
.\build.ps1 test            # assemble, puis tools/ci/boot_test.py
```

QEMU : `$env:ARMPI_QEMU` s'il est défini (pour `run` et `test`), sinon
`C:\Program Files\qemu\qemu-system-aarch64.exe`. Le journal est dans `build\ci-uart.log`.

Sous Linux (ou WSL), comme la CI :

```sh
sudo sh tools/cloud/setup.sh root
X86_TC=0 sh tools/cloud/setup.sh base toolchains qemu pwsh
. ~/korin-cloud/env.sh
sh tools/ci/pi_build.sh                       # ≈ 3 min sur 4 cœurs
python3 -I tools/ci/boot_test.py              # ARMPI_QEMU de env.sh
git checkout -- prebuilt/                     # (tools/posix/build.sh réécrit les essais de dlopen)
```

## Suite

* **Auto-hébergement** : pas encore en CI. `selfhost` s'exécute dans l'OS et assemble ses sources
  sur la carte (les programmes en asm ; le noyau, en C, pas encore) ; il faudrait le lancer par telnetd
  (redirection `hostfwd` du port 23), puis rapatrier les binaires par ftpd (port 21) et les comparer octet pour
  octet à ceux de `build\`.
* Essais fonctionnels pilotés (`tools/qemu_drive.py` : clics, captures) et réseau
  (`tools/nettest`) : à brancher de la même façon, sans jamais viser de serveur extérieur.
* Le vrai Pi (Wi-Fi, GPU, tactile) reste manuel.
