# Le noyau du Pi sur le noyau commun en C

Chantier lancé le 07/12/2026 (décision de l'utilisateur du 13/11, « tout à la fin du plan ») : le Pi 4 (et le Pi 5,
préparé à l'aveugle) quitte le noyau en assembleur FASMARM (`src/kernel/*.asm`, ≈ 20 000 lignes) pour le noyau
portable en C du PC (`src/kernel/core`), avec une **couche Pi aussi mince que possible**. Consigne de l'utilisateur :
« tout ce qui est possible de garder en commun, et le moins de code spécifique possible » ; **sans selfhost pour
commencer** (le noyau C du Pi se construit sur la machine de construction ; le construire dans Korin viendra après).

## 1. Ce qui existe

* `src/kernel/core/*.c` : le noyau portable (≈ 11 000 lignes) : pages, tas, ordonnanceur SMP, process, threads,
  futex, signaux, fork/exec, mémoire des process (régions paresseuses, copie sur écriture, ASLR, W^X), services
  `SVC_*`, IPC `0x70`, kits, images préchargées, démarrage (`MOD_*`, `BOOT_FILE`), canal graphique `WS_*`, pilotes en
  service (`DEV_MAP`, `IRQ_*`), console, moniteur. **Il sert tous les appels `0x00`–`0x7D` du Pi** sauf `FW_CALL`.
* `src/kernel/include/korin/arch.h`, `vm.h`, `hw.h` : l'interface vers une architecture.
* `src/kernel/arch/x86_64` (processeur) et `arch/pc` (machine) : la seule architecture branchée.
* Compilé tel quel par `aarch64-onyx-elf-gcc` (07/12) : **les 22 fichiers de `core/` passent sans un
  avertissement** ; il leur manque exactement les fonctions de l'interface (liste au § 3), plus la police
  (`font_glyphs`) et deux fonctions de l'hyperviseur du PC (`sys_hv`, `nvmm_korin_proc_exit`).

## 2. Ce que le Pi doit garder (l'ABI que ses programmes connaissent)

Les programmes du Pi (asm de `/bin`, `/sys`, apps, kits, libposix reliée dans les programmes C) ne sont **pas
reconstruits** pour le nouveau noyau : il doit leur offrir exactement ce qu'offre `src/kernel/*.asm`.

| Point | Noyau asm du Pi | Dans le noyau commun |
|---|---|---|
| Appel système | `svc 0`, `x8` = numéro, `x0`–`x5`, résultat dans `x0` (négatif = erreur) | entrée `svc` de `arch/aarch64`, puis `syscall_dispatch` (commun) |
| Trame d'exception | 272 octets, `x0`–`x30`, `sp_el0`, `elr`, `spsr` (`vectors.asm`) | la même (`struct regs` d'AArch64) |
| Signaux | trame de Linux arm64 sur la pile (siginfo, ucontext, `fpsimd_context` si le thread a touché au FP), `x30` = retour donné à `SIG_ACTION` (`signal.asm`) | `arch/aarch64/sigframe.c`, même disposition |
| FP/SIMD | piégé au premier usage (registres à zéro), sauvé à la bascule seulement s'il a servi | pareil, `arch/aarch64` |
| TLS | `TPIDR_EL0` | `arch_set_tls` |
| Entrée d'un programme, d'un thread | `elr` = entrée, `sp_el0` = pile, `x0` = argument, le reste à 0 | `arch_enter_user`, `arch_exec_frame` |
| Adresses | programmes liés à `0x40_0000_0000` (`USER_BASE`), kits à `0x50_0000_0000`, tampons `0x68_0000_0000`, **pile du thread principal sous `0x7F_FFFF_0000`** (libposix : `ARMPI_USER_STACK_TOP`) | `mm.h` les a déjà, sauf la pile (le PC : `0x7FFF_FFFF_0000`) : **constante par architecture** |
| EL0 | lit `CNTPCT`/`CNTVCT` (`CNTKCTL_EL1`), `CTR_EL0` (`SCTLR.UCT`), fait `DC CVAC` et `IC IVAU` (`SCTLR.UCI` : JIT, tampon d'Elegant) | mêmes réglages |
| `DEV_MAP` | seulement les zones de la carte (`DEV_ZONE1/2` de `board.inc`), jamais la RAM ni le GIC | `arch_phys_is_ram` + une liste de zones permises |
| `DMA_ALLOC` | pages contiguës **sous 1 Go** (DMA 30 bits, VideoCore), **non cachées** ; bit 63 (`DMA_CACHED`) : cachées, nettoyées par le programme | le PC est cohérent : deux crochets d'architecture (limite d'adresse, attribut non caché) |
| `FW_CALL` | message « property tags » au firmware (canal 8), 1 Ko au plus | `arch/pi`, l'appel rend `E_NOSYS` ailleurs |
| `IRQ_*` | ligne = INTID du GIC-400 (SD du Pi 4 : 158 ; du Pi 5 : 305), jusqu'à 256 (Pi 4) ou 512 (Pi 5) | `hw.c` commun ; `IRQ_MSI_BASE` (256 sur PC) devient propre à l'architecture : le Pi n'a pas de MSI au noyau |
| Modules de démarrage | fichiers `ARMPIMOD` (en-tête de 64 octets) mis bout à bout à `0x02000000` par le firmware (`initramfs` de `config.txt`) | lecture des modules ajoutée à `core/initrd.c` (le PC garde son `initrd.tar`) ; la carte ne change pas |
| Options | `/sd/etc/options.txt` du firmware, `cmdline.txt` | `kernel_option` commun |
| Écran | framebuffer demandé au firmware (mailbox), `ECRAN_W`×`ECRAN_H`, alpha opaque sur le Pi 5 | `arch/pi/fb.c` → `console_init` et `arch_fb_info` (communs) |

Ce qui **change pour les programmes** (voulu) : les droits du PC (uid, capacités de `vfs`, `rights_used`) arrivent
sur le Pi avec le noyau commun (SECURITE.md : « rien de ce plan ne s'y applique avant le noyau commun en C ») ; les
services C du Pi parlent déjà ce protocole (ils sont communs au PC) ; les services asm propres au Pi (`sd`, `wifi`,
`genet`, `gpio`, `gt911`, son, `v3d`) sont à revoir un à un au jalon 3.

## 3. La couche Pi : ce qu'il faut écrire

Le partage se fait en trois étages :

* `src/kernel/core` : **commun** (rien d'autre n'y est ajouté que des crochets d'architecture génériques) ;
* `src/kernel/arch/aarch64` : **le processeur ARMv8-A** (servira aussi à toute autre carte ARM) : entrée, vecteurs,
  bascule des threads, FP paresseux, tables de pages 4 Ko à 4 niveaux (48 bits, `TTBR0` par process + ASID, noyau
  dans `TTBR1`), invalidation des TLB (diffusée par `TLBI …IS` : pas d'interruption entre cœurs, contrairement au
  PC), copie rattrapée vers/depuis EL0, trame de signal arm64, minuterie générique, GIC-400 (GICv2) ;
* `src/kernel/arch/pi` : **la carte**, Pi 4 et Pi 5 dans les mêmes sources (`board.h` choisi par `-DBOARD_PI5`, comme
  `board.inc` aujourd'hui) : UART PL011, mailbox et framebuffer, mémoire (mailbox + DTB), réveil des cœurs (spin table
  du Pi 4, PSCI du Pi 5), zones de `DEV_MAP`, `FW_CALL`, alea RNG200, redémarrage par le chien de garde, `kmain`.

Fonctions à fournir (sortie de `nm -u` sur `core/` compilé pour AArch64) :

* `arch.h` : `arch_phys_to_virt`, `arch_ticks_ms`, `arch_counter_hz`, `arch_wait`, `arch_irq_enable/disable/save/
  restore`, `arch_debug_putc`, `arch_getc`, `arch_reboot`, `arch_power_off`, `arch_print_info`, `arch_halt_forever`,
  `arch_elf_machine`, `arch_cpu_relax/id/count/kick/mhz`, `arch_thread_setup/init/free`, `arch_kstack_alloc/free`,
  `arch_context_switch`, `arch_set_tls/get_tls`, `arch_hw_random`, `arch_cycles`, `arch_rtc_seconds`,
  `arch_fork_setup`, `arch_exec_frame`, `arch_enter_user`, `arch_frame_sp`, `arch_signal_frame/_syscall`,
  `arch_signal_return`, `arch_copy_user`, `arch_fb_info` ;
* `vm.h` : `vm_create`, `vm_destroy`, `vm_map_page(_replace)`, `vm_unmap_page`, `vm_protect_page`, `vm_page_flags`,
  `vm_translate`, `vm_activate`, `vm_tlb_shootdown`, `vm_tlb_poll`, `vm_table_pages`, `vm_next_candidate`, `vm_fork`,
  `vm_cow_break(_keep)`, `vm_user_top` ;
* `hw.h` : `arch_irq_line_valid/enable`, `arch_phys_is_ram`, `arch_phys_is_fw_ram`, `arch_power_profile`,
  `arch_irq_msi_*` (`E_NOSYS`), `arch_firmware_table` (0), `arch_io_port` (`E_NOSYS`).

`vm.c` d'x86-64 et celui d'AArch64 ont la même logique (arbre à 4 niveaux, pages `VM_*`, copie sur écriture) : ce
qui ne dépend pas du format des entrées pourra passer dans `core` plus tard ; au premier jalon on les garde à part.

**Assembleur** : les quelques morceaux d'AArch64 (vecteurs, bascule, entrée) sont en `.S` assemblés par le GCC de la
chaîne `aarch64-onyx-elf`, comme le C (le PC assemble les siens avec FASM, qui fait des objets ELF64 x86 ; FASMARM n'est
pas sûr pour des objets relogeables AArch64). Le jour du selfhost, le GCC de l'OS les assemble.

## 4. Jalons

1. **Démarrage** sous QEMU `raspi4b` : entrée à `0x80000`, EL2 → EL1, MMU (noyau en haut, toute la RAM à
   `0xFFFF_0000_0000_0000`), UART, framebuffer, console, pages physiques, GIC, minuterie à 1000 Hz, threads du
   noyau, moniteur (build d'essai). Outil : `tools/pi/kernel.sh` → `build/pi/kernel8.img` (et `kernel_2712.img`).
2. **Process** : espaces d'adresses, appels système, signaux, fork/exec, SMP (4 cœurs) ; les programmes d'essai du PC
   (`ktest`, `ptest`, `itest`, `mtest`, `btest`, `wtest`) construits aussi pour AArch64 et lancés depuis le moniteur.
3. **Le vrai système du Pi** sous QEMU : modules `ARMPIMOD`, `FW_CALL`, `DMA_ALLOC` du Pi, `DEV_MAP` par zones, `init`
   puis services et bureau ; `tools/ci/boot_test.py` passe avec le noyau C. Comparaison avec le noyau asm (mêmes
   marqueurs, temps de démarrage mesuré).
4. **Le vrai Pi** (par l'utilisateur) : carte avec `kernel8.img` en C, le noyau asm gardé à côté pour revenir en
   arrière ; démarrage chronométré, apps lourdes (Jet, .NET, émulateurs, GPU V3D).
5. **Retrait** de `src/kernel/*.asm` (et `arch/pi4`, `arch/pi5`, `arch/common` en asm) une fois le C validé sur le
   Pi ; puis le selfhost (construire le noyau dans Korin par le GCC de l'OS).

## 5. Essais

* QEMU `raspi4b` (QEMU ≥ 9.0) : pas de GPU, pas de fautes de cache du JIT, un seul modèle de carte (Pi 4) ; le Pi 5
  reste non essayé (pas de machine QEMU, pas de Pi 5 chez l'utilisateur).
* Ce qui n'est vrai que sur le matériel (caches et DMA, VideoCore, PCIe/xHCI, Wi-Fi SDIO, GT911) est essayé par
  l'utilisateur au jalon 4 ; le noyau asm est resté construit et posé à côté jusque-là (retiré le 19/12/2026).

## 6. État

* 07/12/2026 : étude ; inventaire de l'interface (§ 3) ; `core/` compile pour AArch64.
* 07/12/2026, **jalon 1** : le noyau commun démarre sous QEMU `raspi4b` (4 cœurs, 2 Go pris du numéro de
  carte, GIC-400, minuterie à 1000 Hz, console sur le framebuffer, moniteur). Commit `ec2f7cd`.
* 08/12/2026, **jalon 2** : process EL0 sous QEMU `raspi4b` (4 cœurs ; QEMU n'en permet pas moins) :
  `ktest` 48/48 (sans les essais ACPI, MSI et horloge RTC du PC), `ptest` 22/22, `itest` 29/29, `mtest` 9/9
  (`urun`) et 17/17 (`run`), `btest` 10/10, `wtest` 12/12. Le PC, avec les mêmes sources : `ktest` 59/59 et le
  reste inchangé.
  * Les programmes d'essai de `src/kernel/arch/pc/initrd` sont communs : l'appel système est dans `lib/sc.h`
    (`syscall` ou `svc 0`), le reste en `#if` (ELF minuscules de `ptest` et `mtest`, pc de l'ucontext).
    `hello` et `testkit.so` (en FASM x86 sur le PC) ont leur version AArch64 dans `src/kernel/arch/pi/initrd`.
  * `KORIN_TEST=1 sh tools/pi/kernel.sh` les construit dans `build/pi/initrd.mod` : un module `ARMPIMOD`
    (`tools/pi/mkmod.py`) nommé `initrd.tar`. Le noyau en C lit les modules (`modules_scan`, `pi_main.c`) :
    un nom en `.tar` est l'initrd, les autres des fichiers nommés (`initrd_add_file`, `core/initrd.c`).
    Essai : `python3 -I tools/pi/qemu_kernel.py --modules build/pi/initrd.mod --type "run ktest" --after 10
    --type "urun ptest"…`.
  * Propre à l'architecture dans `core` : `USER_STACK_TOP` (`0x7F_FFFF_0000` sur le Pi, comme
    `ARMPI_USER_STACK_TOP`) et `IRQ_MSI_BASE` (`0x200` sur le Pi : le GIC du Pi 5 a 512 lignes).
  * Essais périmés corrigés au passage (ils échouaient aussi sur le PC) : la liste de `BOOT_FILE` dans `btest`
    (`/etc/options.txt`, plus `SD0:`), l'image épinglée de `mtest` (uid 0 avec droits, dans `/apps`, décision
    du 25/11/2026 ; ce que `run` ou `urun` ne permet pas est sauté et dit).
* 08/12/2026, **jalon 3** : le vrai système du Pi démarre sur le noyau C sous QEMU `raspi4b` (modules de
  `boot/config.txt`, `init`, vfs, Elegant avec le DMA 2D, panel, bureau, clavier et tablette USB, usbnet en DHCP,
  telnetd, ftpd, vncd, rdpd) ; `tools/ci/boot_test.py --kernel build/pi/kernel8.img` passe, en 6 à 7 s comme
  l'asm (mesure à la seconde ; l'asm précharge en plus trois images de `/bin`, environ 1 s, que le C refuse).
  * Appels propres au Pi, par des crochets de l'architecture (`include/korin/hw.h`, `ws.h`) : `FW_CALL`
    (`arch_fw_call`, droit `RU_DEV_MAP` dans `core/hw.c`), `DEV_MAP` par zones (`arch_dev_map_allowed`, les zones
    de `board.inc` du Pi 4 et du Pi 5), `DMA_ALLOC` (`arch_dma_limit` : sous 1 Go ; `arch_dma_coherent` : non sur
    le Pi, donc non caché et nettoyé, `arch_dma_clean` ; `pmm_alloc_contig_below`), `WS_MODE` (`arch_fb_set_mode` :
    le framebuffer est redemandé au firmware puis remappé à la même adresse ; essayé par Elegant, 800x600 puis
    1024x768, et par `wtest`, 14/14 sur le Pi),
    `arch_hw_random` par le RNG200 (un thread du noyau l'allume après le démarrage ; rien sous QEMU).
    Le PC rend `E_NOSYS` ou garde son comportement (`pc_main.c`).
  * `membarrier` (`MB_PRIVATE`) : `arch_membarrier` ; sur ARM une IPI (SGI 1) aux cœurs qui font tourner le
    process, avec accusé de réception ; sur le PC, l'invalidation des TLB comme avant.
  * Copie sur écriture : `VS_COWS` compte les copies (`mm->cows`), `VS_SHARED` les pages partagées projetées
    (avant : les seuls tampons) ; `VM_PAGEINFO` dit `PI_SHARED` d'une page de données d'image pas encore copiée
    (`image_has_page`), comme l'asm et `docs/ABI.md`. `cowtest` passe en entier (39/39 ; l'asm : 37/39).
  * Invalidation des TLB : `vm_fork` ne fait plus de `tlbi` par page (`mm_fork` invalide l'ASID après) ;
    `vm_unmap_page_deferred` pour les retraits en série suivis de `vm_tlb_shootdown` (vues des services, tampons,
    `munmap`, fenêtre d'image, framebuffer) : sous QEMU, chaque `tlbi …is` arrête les quatre cœurs.
  * Construction asm réparée au passage (elle échouait sur main) : `ui_menu_states`, `ui_frame_glyphs` et
    `ui_elevate_system` absents de `uikit_frame.inc` (rendent `E_NOSYS`), `WS_MENU_MAX` (16384) trop grand pour un
    immédiat dans `uikit_misc.inc`, `pipe_chemins` hors de portée d'`adr` dans `pipes.inc` de vfs.
  * Comparaison : `tools/pi/kernel_compare.py` lance les essais des commandes de `/bin` (les `test.txt`,
    `tools/bin/mkfixtures.py` : 112 commandes, 1987 essais) au démarrage de la même carte, sur chaque noyau, et
    compare les sorties ; `--script tools/pi/bench.sh --serial` mesure. Écarts qui restent : `memtest` et
    `preload` (préchargement refusé hors de `/apps`), `SHM` de `cowtest` (deux essais réussis en C, ratés en asm),
    `svcfault` (la réponse dans une page en lecture seule : `E_FAULT` en C, le process tué en asm ; l'essai dit
    maintenant lequel), `svctest` (service arrêté : `E_PIPE` en C comme le dit `docs/ABI.md`, `E_NOENT` en asm),
    `threadtest` (priorité haute à 126 % au lieu de 150 %, comme sur le PC), `kittest` juste après le démarrage
    (mémoire libre bruitée, aussi en asm), les numéros de pid et des sorties mêlées.
  * Mesures sous QEMU (`bench.sh`, un noyau après l'autre ; asm / C) : 200 `/bin/true` 4,8 / 7,5 s ; 200 `( : )`
    2,3 / 2,9 s ; 50 `cat | grep | wc` 12,3 / 18,1 s ; 100 `cp` + `rm` sur `/tmp` 7,4 / 11,4 s, sur `/`
    11,1 / 14,5 s ; `forktest 500` 5,0 / 5,5 s (et 4,7 contre 9,3 s quand les deux QEMU tournent ensemble) ; une
    boucle de calcul de bash 2,0 / 2,3 s. Le lancement d'un programme (`exec`) coûte environ 16 ms en C contre 11
    sous l'asm. Le bruit d'une mesure à l'autre est de 20 % ; l'échantillonnage du PC par le moniteur de QEMU
    (biaisé vers les fins de blocs traduits) montre surtout les lectures de `cntpct_el0`, les IPI de réveil et
    l'attente des verrous. À reprendre sur le vrai Pi (jalon 4), où ces coûts propres à QEMU disparaissent.
  * Reste : `/etc/preload.txt` du Pi précharge `/bin/fasmarm`, `/bin/memtest`, `/bin/hello`, que le noyau commun
    refuse (images épinglées seulement dans `/apps`, décision du 25/11/2026) : `memtest` y perd deux essais
    (images) ; la table des capacités de vfs n'a pas les services du Pi (`caps_enforce = 0` : seulement
    journalisé) ; `stest` (services en C pour AArch64) ; le Pi 5 compile mais n'est pas essayé.
  * Essais du jalon 2 refaits avec ces changements : Pi `ktest` 48, `ptest` 22, `itest` 29, `mtest` 9, `btest` 10,
    `wtest` 14 ; PC `ktest` 59, `ptest` 22, `itest` 29, `mtest` 9, `btest` 10, `wtest` 12 ; tous passent.

* 09/12 au 15/12/2026, **jalon 4** : le noyau C tourne sur le vrai Pi (8 Go, PocketTerm) depuis la publication du
  09/12 (armpi 2026.11.46) ; corrections faites là : tampons `BUF_LOW` du GPU (pages de Jet blanches), pages des
  programmes et des objets partagés au-dessus de 1 Go, code de l'initrd copié avant la projection (init tombait sur
  le Pi 4 de 8 Go), délai des appels de service (90 s). Considéré validé par l'utilisateur le 17/12/2026.
* 19/12/2026, **jalon 5** : le noyau asm est retiré du dépôt : `src/kernel/*.asm` (33 fichiers), `src/kernel/inc`,
  `arch/common`, `arch/pi4`, `arch/pi5` (≈ 21 200 lignes) ; la police de la console passe dans
  `core/font8x16.inc`. `build.ps1` et `build.bat` ne savent plus que copier le noyau C (`build/pi/card`, et
  `build/pi/kernel8.img` pour `run` et `test`) ; `check_constants.py` ne suit plus le noyau ; `selfhost` ne
  l'assemble plus ; `tools/ci/carte_linux.py` (l'asm seul sur la carte `sdcard/`) est retiré : il ne démarre pas
  sans les services en C. La CI passe sous Linux (`tools/ci/pi_build.sh`, [CI.md](../CI.md)) ; elle échouait sous
  Windows depuis le 18/11. `tools/pi/kernel_compare.py` compare maintenant l'asm et le C d'un service sur le même
  noyau (ou deux noyaux C, `--ref`). Restent : le selfhost du noyau (le construire dans Korin par le GCC de l'OS), le
  diagnostic F12 (`diag.asm`) que le noyau C n'a pas repris.

## 7. Les mêmes OS sur le Pi et le PC (décisions du 08/12/2026)

« Sur le papier, ce doivent être les mêmes OS. » Le noyau devient commun ; le reste suit :

* **Pilotes** : ceux du matériel du Pi restent en asm (`sd`, `genet`, `wifi`, `gpio`, `gpiowatch`, `gt911`,
  `pwmaudio`, `hdmiaudio`, `i2smic`, `v3d`). Les services déjà écrits en C pour le PC mais encore en asm sur le Pi
  passent en C :
  * `sound` : fait (comparé sous QEMU sur les deux noyaux ; [PC-PILOTES.md](PC-PILOTES.md), « Son du PC ») ;
  * `usbd` : fait. Le DWC2 (port USB-C du Pi 4, le seul contrôleur de QEMU `raspi4b`) est repris pas à pas de
    `dwc2.inc` dans `src/svc/usbd/dwc2_aarch64.c` ; ses poignées portent `DW_HANDLE` (bit 40) et `usbd.c` choisit
    le contrôleur de chaque appel (`hc_*`) ; son isochrone est dans `iso.c`, avec un thread comme l'asm (canaux 3
    et 4, toutes les ms, ISO_LEAD = 4 ms). Comparé à l'asm sous QEMU, sur le noyau asm puis sur le noyau C
    (`tools/pi/kernel_compare.py --usb-full --script tools/pi/usbcheck.sh --svc-c usbd --serial`) : hub de QEMU,
    clavier, tablette, usb-net (`ping` 4 sur 4), clé de 8 Mo (`usbtest` sans erreur, copie identique, 300 000
    octets relus), carte son USB (`play` : 38 403 trames jouées, RMS 3 033, aucun trou, comme l'asm) ; sorties
    identiques. Sans `--serial`, les deux QEMU sur 4 cœurs font des trous de quelques ms dans le son (le
    thread isochrone n'a pas son tour). Pas essayé : des touches tapées (les pilotes s'attachent, lisent leurs
    tuyaux d'interruption, mais le script n'envoie rien), le xHCI du VL805 (ports USB-A : vrai Pi seulement),
    l'option `usb_noyau` d'`options.txt` (la pile USB du noyau asm ; le noyau C n'en a pas : le C l'ignore).
* **Services nouveaux du PC** qui ne dépendent pas du matériel : construits pour AArch64 et essayés sous QEMU avec
  le noyau C (08/12/2026) :
  * `login`, `authcard` (`tools/sys/build_c.sh`), `authd`, `auditd` (`tools/svc/build_c.sh`) : leur `arch = x86_64`
    retiré ; les comptes (`users.ini`, `elevate.ini`), le coffre (`keyvault/`) et les fournisseurs OAuth (`oauth/`)
    passent de `skel/pc/etc` à `skel/sd0/etc`, communs aux deux (`tools/pc/sysroot.sh` les copie pour le PC ;
    `build.ps1` remplit `providers.ini` par `tools/secrets.py`) ;
  * `keyvault`, `oauthd`, `smbfs`, `gdrivefs`, `smbd`, `webd`, leurs commandes (`secret`, `oauth`) et leurs volets de
    Réglages : `ARCH=aarch64 sh tools/pc/apps.sh` (défaut : ces six ; libposix, OpenSSL et libsmb2 du Pi) →
    `build/pi/apps/sdroot`, que `build.ps1` pose sur la carte ; `webd` et `smbd` sont des paquets à part, comme sur
    le PC (`tools/pkg/packages.ini`) ;
  * `ext4fs` (disques USB en ext4) dans `$svc_c` ; `quickmenu`, `pkgd`, `setup` et `printd` y étaient déjà ;
    `korin-mcp` se construit pour le Pi (`ARCH=aarch64 sh tools/mcp/build.sh`) mais va avec Claude Code (paquet
    `claude-code` du PC) : sur le Pi, avec l'hôte Linux arm64.

  Essai (`tools/pi/kernel_compare.py --c-only --overlay … --mods …`, noyau C, `--bin build/pi/tools` pour le bash
  reconstruit) : `/sys/login` ouvre la session (connexion automatique, uid 1000, `TMPDIR=/tmp/1000`) ; authd,
  keyvault, auditd tournent ; `sudo` accordé avec le bon mot de passe, refusé avec un mauvais (trois essais, puis
  le compte bloqué 30 s : voulu) ; `useradd`, `userdel` ; l'écriture de `/etc` par l'uid 1000 refusée ; auditd écrit
  `/var/log/auth.log` ; `secret status`, `secret set` ; `webd --dev` sert une page (`wget`) ; `smbd` partage `/bt`,
  `smbfs` le monte (`//127.0.0.1:4450/Pub`) : `ls`, glob, `wc`, copie identique de 99 000 octets ; `oauth`.
  **Correction** au passage : vfs n'avait qu'**un thread sur le Pi** (`VFS_THREADS 1`, le noyau asm n'a pas été
  essayé avec plusieurs) : smbfs monté sur le smbd de la même machine bloquait tout vfs (smbd attendait vfs, qui
  attendait smbfs) jusqu'au délai de 30 s de `SVC_CALL`. vfs prend maintenant 6 threads, comme le PC, sur le noyau
  C, et un seul sur le noyau asm (`SYS_PROC_UID` : `E_NOSYS`). Jamais vu sur le PC : smbfs n'y a été essayé que
  contre un smbd extérieur.
* **Capacités** : `table_caps_pi` (vfs, `path.c`) ajoute ce que les services du Pi demandent de plus (`FW_CALL`
  compté comme `DEV_MAP` : `G_MMIO` ; ses pilotes asm : relevé des sources). Sous QEMU, plus aucune ligne
  « hors de sa table » (bureau, USB, réseau, son, v3d, gpio). Le Pi **note seulement** (le PC applique, `caps=log`
  pour noter) jusqu'à l'essai sur le vrai Pi, où `genet`, `wifi`, `gt911`, `hdmiaudio`, `i2smic`, `gpiowatch` et le
  vrai V3D servent : `caps=enforce` dans `/etc/options.txt` l'applique (lu à `BOOT_READY`, `core/boot.c`). Au
  jalon 4 : démarrer, chercher « capacités : » dans le journal du noyau, compléter la table, puis `caps=enforce`.
* **Le noyau asm est retiré** (« on retirera le noyau asm, qui ne servira plus », 08/12/2026). La carte prend le
  noyau C : `tools/pi/kernel.sh` construit aussi, sans `KORIN_TEST`, les noyaux de la carte à 800 x 600 dans
  `build/pi/card` (ceux des essais, `build/pi`, restent à 1024 x 768) ; `build.ps1 sd` et `min` les posent, `run` et
  `test` démarrent `build/pi/kernel8.img`, `tools/pkg/publish.sh` les met dans le paquet `armpi`. Une autre taille :
  la ligne `ecran=LxH` de `/etc/options.txt` (le volet Écran de Réglages l'écrit ; `build.ps1 -Ecran` l'ajoute s'il
  n'y en a pas), appliquée à `BOOT_READY` comme `screen_option` de l'asm. Les options de l'asm : `no_irq`,
  `no_preload`, `no_rng200`, `ecran=` et maintenant `no_sd_dma` (l'attente de la ligne de la carte refusée,
  `arch_irq_is_sd`) ; `no_highmem` n'a plus d'objet (le noyau C prend toute la RAM dès le démarrage). Les comptes
  vont sur la carte avec lui (`authd`, `auditd`, `login`, `authcard` ; `auditd` dans `services.txt`) : la carte
  construite démarre sous QEMU jusqu'au bureau, session ouverte (compte `user` sans mot de passe). Sans
  `build/pi/card` (la CI de Windows, sans chaîne AArch64), `build.ps1` assemble encore l'asm, sans les comptes.
  Ce qui ne servait qu'au noyau asm est retiré des services en C : les replis « `E_NOSYS` : uid 0, permis » de
  `SYS_PROC_UID` et `SYS_PROC_EXE` (vfs, `caller.h`, `fsowner.c`, init2, authd, vterm, notifyd, Elegant : ils
  refusent maintenant), le thread unique de vfs, le fil unique de fatfs (`FT_N` 8, comme le PC) et les tubes sans
  anneau partagé (`PIPE_RINGS` 24 : le noyau commun a les futex partagés), les anneaux de netd réduits. fatfs est
  le même que sur le PC, ses caches aussi (`BC_N`, `CC_*`, l'index des dossiers ; demande du 08/12/2026, qui
  remplace la décision mémoire du 01/11/2026 : le cache rend sa mémoire quand elle manque). Passer à 8 fils a
  montré deux défauts de fatfs : un lecteur endormi derrière un écrivain n'était réveillé que si un autre écrivain
  attendait (aussi sur le PC), et le GCC d'AArch64, qui n'insère pas `ft_cond_wait` en ligne, compilait
  `while (readers) ft_cond_wait();` sans relire `readers` (son analyse entre fonctions ignore les autres fils :
  `ft_cond_wait` est maintenant `noipa`). `build.ps1` refuse
  des services en C sans le noyau C. Restent, après le jalon 4 : les sources de `src/kernel/*.asm`.
* **Hôte Linux** (`liblinux`, `linuxhost` ; [LINUX-HOST.md](LINUX-HOST.md) § 4quater) : sur le Pi, des programmes
  Linux **arm64** : fait le 08/12/2026 sous QEMU (`sh tools/linux/exectest/pi.sh`, tous les essais du PC plus TLS
  des modules et C++) ; paquet `linuxhost` du Pi.
* **Win16** ([WIN16.md](WIN16.md)) : déjà interprété (cœur i486 de MAME) ; sur le Pi, surtout une construction
  AArch64 de `win16.app` (et de FreeCOM, qui est du code x86 exécuté par l'interpréteur : inchangé).

Ordre proposé : les services nouveaux et la table des capacités, win16, puis l'hôte Linux arm64.

Ajouts de l'utilisateur (08/12/2026) :

* **GCC, Python, Rust** au niveau du PC sur le Pi (le Pi les a eus en premier ; le PC a pris de l'avance : GCC,
  paquet `python`, `rustc` et `cargo` dans l'OS).
* **Carte SD** : partition de démarrage en FAT32 (le micrologiciel du Pi n'en lit pas d'autre), le reste en ext4
  (propriétaires et droits : indispensables aux comptes ; c'est déjà le cas du PC installé), agrandi
  automatiquement au premier démarrage après l'écriture de l'image. Deux façons :
  1. racine ext4 de taille fixe dans l'image, et au premier démarrage une partition `/home` créée dans le reste de
     la carte et formatée (`mkext4.c` existe) : rien à agrandir ;
  2. une seule racine ext4 agrandie jusqu'à la fin de la carte (table MBR, puis groupes de blocs ajoutés : à
     écrire dans `src/lib/ext4`, l'image faite avec des blocs de descripteurs réservés).
