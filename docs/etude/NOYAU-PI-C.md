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
  l'utilisateur au jalon 4 ; le noyau asm reste construit et posé à côté jusque-là.

## 6. État

* 07/12/2026 : étude ; inventaire de l'interface (§ 3) ; `core/` compile pour AArch64.
