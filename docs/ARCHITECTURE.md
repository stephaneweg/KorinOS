# ARMPI OS — architecture

ARMPI (Korin OS sur le Raspberry Pi) est un système d'exploitation 64 bits pour Raspberry Pi 4 (Pi 5 : construit,
jamais essayé). Le noyau est le **noyau commun en C** de Korin, le même que celui du PC (`src/kernel/core`), avec
une couche du processeur AArch64 et une couche de la carte ([etude/NOYAU-PI-C.md](etude/NOYAU-PI-C.md)) ; les
programmes sont en assembleur FASMARM, en C, C++, C# ou BASIC. Le noyau en assembleur d'origine a servi jusqu'au
08/12/2026 et a été retiré du dépôt le 19/12/2026 (l'historique git le garde) : l'ABI des programmes est restée la
même à l'octet (trames, adresses, appels).

## Démarrage

1. Le firmware charge `kernel8.img` (Pi 4) ou `kernel_2712.img` (Pi 5) à `0x80000`, cœur 0 en EL2, et les
   modules de démarrage (ligne `initramfs` de `config.txt`) ; les cœurs 1-3 attendent dans la *spin table*
   (Pi 4) ou le firmware BL31 (Pi 5).
2. `arch/aarch64/entry.S` : passage EL2 → EL1, pile, BSS, tables provisoires, saut dans `arch_boot`.
3. `arch/pi/pi_main.c` : UART, mailbox (mémoire ARM, révision, framebuffer), RAM vue (mailbox, DTB, révision de
   la carte), tables définitives du noyau, console sur le framebuffer, pages physiques, modules, GIC-400,
   minuterie à 1 kHz, autres cœurs, puis `init`, le premier process (module `init` de l'initramfs).
4. `init` lance les services de l'initramfs (`sd`, `vfs`, `fatfs`, `ext4fs` sur une carte ext4) ; une fois `/`
   servi, `BOOT_READY` (le noyau lit alors `/etc/options.txt`), puis `init2` : services de `/etc/services.txt`,
   Elegant, la session, `/etc/startup.txt`.

## Organisation des sources (`src/`)

| Dossier | Contenu |
|---|---|
| `src/kernel/core/` | le noyau commun au Pi et au PC (portable) |
| `src/kernel/arch/aarch64/` | le processeur AArch64 : `entry.S`, `vectors.S`, tables de pages, GIC, exceptions, trame des signaux |
| `src/kernel/arch/pi/` | la carte : `pi_main.c` (démarrage, mailbox, framebuffer, mémoire, cœurs), `board.h` (Pi 4, ou Pi 5 par `-DBOARD_PI5`), `kernel.ld` |
| `src/kernel/arch/x86_64/`, `arch/pc/` | le processeur et la machine du PC ([etude/PC-PILOTES.md](etude/PC-PILOTES.md)) |
| `src/kernel/include/korin/` | les en-têtes du noyau |
| `src/inc/` | en-têtes communs à plusieurs catégories (`armpi.inc`, `syscalls.inc` : numéros des appels, dont le noyau C tire `korin/syscall_nr.h`, `kit.inc`, `applist.inc`, `notify.inc`, `sounddraw.inc`, `lib.inc`) et protocoles des services (`fs.inc`, `blk.inc`, `usb.inc`, `netd.inc`, `sound.inc`) |
| `src/lib/posix/` | la couche POSIX des programmes C (`libposix.a`, newlib, chaîne d'Onyx ; `tools/posix/build.sh`, hors du selfhost : [POSIX.md](POSIX.md)) |
| `src/kits/<kit>/` | un kit : `.asm` ou `.c`, `.abi`, `.inc` → `/lib/<kit>.so` |
| `src/apps/<nom>/` | une application : `<nom>.asm` ou du C, `app.txt` (manifeste), ses `.inc` → `/apps/<nom>.app` |
| `src/bin/<nom>/` | une commande → `/bin/<nom>` |
| `src/sys/<nom>/` | un programme du système (Elegant, session du bureau) → `/sys/<nom>` |
| `src/svc/<nom>/` | un service → `/sys/svc/<nom>` ; `src/svc/inc/` : code commun aux services ; `src/svc/modules/` : modules de démarrage |

Un programme par dossier, nommé comme lui : le dossier décide de sa place sur la carte (`build.ps1`). Un `.inc`
utilisé par un seul programme est dans son dossier.

Le noyau se construit par `sh tools/pi/kernel.sh` (dans WSL ou sous Linux : chaîne `aarch64-onyx-elf`, GNU as
pour les `.S`) : `build/pi/kernel8.img` et `kernel_2712.img` (1024 × 768, QEMU), `build/pi/card/` (800 × 600, la
carte ; un autre écran : `ecran=LxH` dans `/etc/options.txt`). Pas encore dans Korin : le selfhost n'assemble
que les programmes.

### Interface d'une carte (ce que `arch/pi/` fournit au noyau commun)

| Symboles | Rôle |
|---|---|
| `PERI_BASE`, `UART0_BASE`, `MBOX_BASE`, `GICD_BASE`, `GICC_BASE`, `DEVICE_RANGES` | adresses (`board.h`) |
| `arch_boot` | ordre du démarrage, appelé par `entry.S` |
| `uart_init`, console série | journal du noyau sur l'UART |
| `mbox_tag`, `fb_init` | firmware VideoCore (mémoire, horloges, MAC, framebuffer), `FW_CALL` des pilotes |
| réveil des cœurs | spin table (Pi 4), PSCI `CPU_ON` (Pi 5) |
| `arch_dma_limit`, `DMA_ALLOC`, `DEV_MAP` | mémoire visible du DMA (sous 1 Go), zones de registres données aux pilotes |
| modules de démarrage | les modules `ARMPIMOD` posés par le firmware, lus par `init` (`MOD_*`) |

Les pilotes du matériel du Pi (sd, genet, wifi, gpio, gt911, son, v3d…) sont des services en espace utilisateur
(`src/svc`), en assembleur ([pas de C pour ce qui ne sert qu'au Pi](etude/NOYAU-PI-C.md)).

### Fichiers du noyau

| Fichier | Rôle |
|---|---|
| `core/boot.c` | modules et fichiers de démarrage, `BOOT_READY`, options de `/etc/options.txt` |
| `core/pmm.c`, `core/kheap.c` | pages physiques (et leurs références : copie sur écriture), tas du noyau |
| `core/mm.c` | mémoire des process : régions paresseuses, `VM_*`, tampons partagés (`BUF_*`), copie sur écriture |
| `core/sched.c`, `core/thread.c` | ordonnanceur préemptif SMP à priorités, threads des process, futex |
| `core/proc.c`, `core/elf.c` | process (pids à génération), chargement ELF64, `spawn`, `fork`, `exec`, `wait` |
| `core/image.c` | images des exécutables (préchargement, `/etc/preload.txt`), empreinte SHA-256 (`core/sha256.c`) |
| `core/signal.c` | signaux POSIX, contrôle des tâches, alarmes |
| `core/svc.c`, `core/ipc.c` | services nommés et leurs requêtes, IPC entre process (poignées, canaux, mémoire partagée) |
| `core/kits.c` | kits partagés : table, chargement, mappage par process |
| `core/hw.c` | pilotes en espace utilisateur : IRQ, `DEV_MAP`, `DMA_ALLOC` |
| `core/ws.c` | mécanismes du serveur graphique (écran, tampons, événements) |
| `core/sys.c`, `core/syscall.c` | horloge, `SYSINFO`, aléa (ChaCha20), journal ; table des appels système |
| `core/console.c`, `core/font8x16.inc` | console texte du noyau (la police Spleen 8×16) |
| `core/initrd.c`, `core/monitor.c` | archive des premiers programmes (PC, builds d'essai), moniteur du noyau (builds d'essai) |
| `arch/aarch64/` | `cpu.c` (cœurs, bascule, FP/SIMD), `traps.c` (appels système, fautes), `vm.c` (tables à 4 niveaux, ASID), `mmu.c`, `gic.c` (GIC-400, minuterie générique), `sigframe.c`, `fdt.c` |

> Les sections suivantes (mémoire, ordonnancement, interface graphique) ont été écrites pour le noyau en
> assembleur ; le noyau C garde les mêmes adresses, zones et règles (ABI identique), mais les fichiers cités
> (`pmm.asm`, `vmspace.asm`, `sched.asm`…) sont maintenant ceux du tableau ci-dessus.

## Mémoire

* **RAM vue** (`memmap.asm`) : sous 1 Go, la mailbox (`GET_ARM_MEMORY` : la RAM ARM sous le
  VideoCore) ; au-delà, les nœuds `memory` du DTB (adresse donnée par le firmware dans `x0`) et
  ses réservations. Si la révision de la carte (taille de RAM, bits 20–22) en annonce plus que le
  DTB (DTB absent, ou celui de QEMU `raspi4b` : un seul nœud de 960 Mo pour 2 Go), la disposition
  du BCM2711 pour cette taille : `[1 Go, min(taille, 0xFC000000)[` puis `[4 Go, taille[` (Pi 4 de
  2, 4 ou 8 Go). Journal : `RAM vue : N Mo (source), zone basse … zone haute …` et
  `Plages de RAM : … ; révision …`.
* Noyau : **identité sur toute la RAM** (RAM ARM cacheable, mémoire VideoCore non cacheable,
  blocs de 1 Go au-delà du 1er Go, de 2 Mo dans le 4e Go à côté des périphériques) et
  `0xFC000000-0xFFFFFFFF` (périphériques), dans les entrées L1[0..255] partagées par tous : une
  page physique, basse ou haute, s'adresse directement.
* **Allocateur de pages** (`pmm.asm`) : une bitmap sur toute la RAM (après le noyau), suivie des
  compteurs de références (copie sur écriture, plus bas), deux zones.
  **Zone basse** (< 1 Go) : ce qui donne une adresse physique au matériel —
  `pmm_alloc_low(_n)` : `DMA_ALLOC` (DMA « lite » 30 bits, DMA 2D d'Elegant, `sound` et ses
  pilotes, `usbd`, `sd`, `genet`), tampons du V3D, piles des cœurs secondaires (lues MMU coupée),
  `BUF_CREATE` avec `BUF_LOW`. **Zone haute** : tout le reste la préfère (`pmm_alloc(_n)` : pages
  et tables des process, PCB, piles du noyau, kits, images, tampons partagés), puis se rabat sur la
  zone basse. Les tampons de la mailbox sont des variables du noyau (zone basse). La zone haute
  s'ouvre une fois `/etc/options.txt` lu (`Mémoire haute : +N Ko`), sauf option
  `no_highmem` (le 1er Go seul, pour un diagnostic).
* Pi 5 : même code (DTB du firmware) ; non essayé, la RAM du Pi 5 au-delà du 1er Go n'est prise
  que si son DTB la décrit (pas de repli par la révision : disposition du BCM2712 non codée).
* Process : `0x40_0000_0000 - 0x7F_FFFF_FFFF` (L1[256..511]), pages 4 Ko non globales,
  ASID propre. Code à `0x40_0000_0000`, tas par `sbrk` (jusqu'à `0x50_0000_0000`), kits à
  `0x50_0000_0000`, **régions de `VM_MAP`** (mmap) dans l'arène `0x58_0000_0000 - 0x68_0000_0000`,
  tampons partagés (surfaces de fenêtres) à `0x68_0000_0000 + n × 16 Mo`, framebuffer chez
  le serveur graphique à `0x70_0000_0000`, registres et DMA à `0x78_…`/`0x7A_…`, pile 256 Ko sous
  `0x7F_FFFF_0000`.
* **Pagination à la demande** (`vmspace.asm`) : régions réservées, peuplées à la première touche
  (faute de page résolue, l'accès reprend) — régions de `VM_MAP`, `.bss` de chaque exécutable, pile
  du thread principal (sauf ses 16 Ko du haut). `VM_UNMAP`, `VM_PROTECT`, `VM_ADVISE`, `VM_QUERY`,
  `VM_STATS`, `VM_PAGEINFO` ([ABI.md](ABI.md), 0x06–0x0C) pour la couche POSIX. Le noyau peuple
  un tampon avant d'y lire ou écrire (`check_user`) ; une faute EL1 sur une page paresseuse ou en
  copie sur écriture est résolue, jamais fatale.
* **Images des exécutables** (`preload.asm`) : tout lancement passe par une image, chargée une
  fois (clé : chemin résolu + taille) — le fichier est lu par AppKit directement dans les pages de
  l'image (`IMAGE_CREATE` / `IMAGE_SEAL`, sans tampon ni copie, sans limite de taille) ; un
  lancement reprend ses pages — code et lecture seule partagés (`PTE_SHARED`), données en **copie
  sur écriture** (`PTE_COW`, copiées page par page à la première écriture), `.bss` à la demande.
  Image épinglée (`/etc/preload.txt`, commande `preload`) ou passagère (rendue avec son dernier
  process) ; vfs fait oublier l'image d'un fichier ouvert en écriture ou supprimé (`unload` aussi).
  Option `no_preload` : l'ancien chemin (tampon de 16 Mo, `SPAWN_IMAGE`). [ABI.md](ABI.md),
  « Images des exécutables ».
* **`fork` en copie sur écriture** (`fork.asm`, `vmspace.asm`, 11/11/2026) : un **compteur de
  références par page** (`pmm.asm` : 16 bits par page de toute la RAM vue, après la bitmap, soit
  1 Mo pour 2 Go, 4 Mo pour 8 Go) compte les détenteurs **de plus** d'une page privée ; 0 pour
  toute autre page (un seul détenteur, comme avant). `pmm_ref`, `pmm_put` (libère au dernier) :
  atomiques (`LDAXRH`/`STLXRH`), sans verrou, appelables sous `P_VMLOCK`. Le compteur ne monte
  que sous `P_VMLOCK` d'un détenteur (`fork`, mapcaller) : une faute qui y lit 0 tient seule la
  page. Les trois bits logiciels d'une entrée :

  | Entrée | Ce que c'est | Fin de l'espace, `munmap`, `DONTNEED` | `fork` | Écriture |
  |---|---|---|---|---|
  | sans bit | page privée | `pmm_put` | partagée (+1) ; inscriptible : lecture seule + `PTE_COW` chez le père et le fils | permise si RW |
  | `PTE_COW` | privée partagée par `fork` (ou qui l'a été) | `pmm_put` | idem | compteur à 0 : inscriptible sur place ; sinon copiée, `pmm_put` de l'ancienne |
  | `PTE_PIN` (bit 58) | privée épinglée par mapcaller (l'entrée tient une référence) | `pmm_put` | **copie immédiate** (un service y écrit peut-être) | permise si RW ; avec `PTE_COW` : copiée |
  | `PTE_SHARED` (55) | page d'un objet : image, code d'un kit, mémoire partagée, tampon, écran, registres, DMA | jamais | telle quelle, une référence à l'objet | jamais si elle ne l'est pas |
  | `PTE_SHARED` + `PTE_COW` (56) | objet en copie sur écriture (données d'une image, `VM_COW`) | jamais | telle quelle | copiée, l'objet garde la sienne |

  `fork` passe les pages inscriptibles du père en lecture seule (droits seuls : pas de rupture
  avant construction), puis invalide les TLB de son ASID sur tous les cœurs avant de rendre
  `P_VMLOCK` et avant que le fils tourne ; les autres threads du père continuent (une écriture
  passée avant l'invalidation tombe dans la page encore commune, comme avant le `fork` ; après,
  elle fait une faute qui copie). `mprotect` garde les trois bits et met `PTE_COW` sur une page
  partagée qui devient inscriptible ; `sbrk` ne rend jamais inscriptible une page `PTE_COW`.
  `VM_PAGEINFO` : `PI_FORKED` (128). Mesures (QEMU) : un `fork` d'un process de 16 Mo passe de
  55 à 3–6 ms, 200 `fork` + `exit` de ce process de 8,3 à 2,3–2,7 s ; une boucle bash (tubes,
  `$(…)`, sous-shells) va 26 % plus vite. Une première écriture coûte une faute (sous QEMU,
  ~100–150 µs avec la TLBI diffusée ; un fils qui réécrit 16 Mo met 0,4–0,6 s au lieu de 0,06 s).
  Essai : `cowtest` (33 essais).

## Ordonnancement

* Une liste circulaire de threads par cœur, quantum 10 ms, tick 1 kHz par cœur ; trois
  priorités (normale, haute, temps réel souple) avec vieillissement : le plus prioritaire passe
  devant, aucun thread prêt n'attend indéfiniment ([ABI.md](ABI.md), threads).
* `TPIDR_EL0` (TLS d'EL0) sauvé et rechargé à chaque commutation ; `threads.asm` : création
  (TLS, priorité, nom), fin avec code, `join`, `kill` différé (au retour en EL0), liste, futex
  avec délai.
* Préemption au retour d'IRQ (noyau préemptible, verrous en `irqsave`).
* IPI (SGI 0) pour réveiller un cœur ; `thread_sleep`, futex, threads morts récupérés.
* FP/NEON : premier usage piégé (registres remis à zéro), puis sauvegarde complète
  q0-q31/FPCR/FPSR à chaque commutation des threads qui l'utilisent.

## Interface graphique

* En espace utilisateur, comme dans Onyx : **Elegant** (`/sys/elegant`,
  `src/sys/elegant/elegant.asm`) est le serveur graphique, lancé par le noyau au démarrage. Le noyau
  ne garde que des mécanismes (`ws.asm`) ; sans serveur, la console texte garde l'écran.
* Elegant : un cœur commun (`elegant/core.inc` : fenêtres, recomposition dans un tampon
  arrière, routage des entrées, requêtes) et un mode (`elegant/desktop.inc` : fond, barre des
  tâches, menu, horloge), choisi par `shell=` de `/etc/system.ini`.
* Une surface 32 bpp par fenêtre, dans un tampon partagé créé par le serveur et mappé chez le
  programme : il dessine sans appel système puis signale la zone (requête au serveur).
* Événements dans la file du process (64) : clavier traduit par le noyau (disposition
  active), souris (capture pendant un clic), molette, focus, fermeture.

## Construction et test

```powershell
wsl sh tools/pi/kernel.sh   # le noyau (build\pi\kernel8.img, build\pi\card)
.\build.ps1          # apps, modules, image SD de test (build\sd.img)
.\build.ps1 run      # QEMU raspi4b avec la carte, clavier et tablette USB
.\build.ps1 sd E:    # copie firmware + noyau sur une vraie carte (FAT32)
```

Sous Linux (la CI, le cloud) : `sh tools/ci/pi_build.sh` puis `python3 -I tools/ci/boot_test.py` ([CI.md](CI.md)).

Tests automatisés : `python -I tools/qemu_drive.py script.txt` (clics, frappes, captures).

## Diagnostic

* **F12** : le diagnostic du noyau asm (`diag.asm` : verrous, cœurs, piles des threads dans le journal) n'a pas
  été repris par le noyau C.
* **F11** (Elegant) : chaque fenêtre (rôle, géométrie, mises à jour reçues, pixels de contrôle)
  et l'historique des 64 derniers événements (requêtes, zones salies, recompositions) ;
  **F10** : tout recomposer.
* `tools/fas_sym.py` : retrouve l'étiquette d'une adresse à partir d'un `.fas`
  (`fasmarm -s`) ; `tools/qemu_drive.py` : `hmp <commande>` (ex. `pmemsave`).
