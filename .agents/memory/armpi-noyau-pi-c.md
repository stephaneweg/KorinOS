---
name: armpi-noyau-pi-c
description: "Chantier « noyau du Pi sur le noyau commun en C » lancé le 07/12 : état des jalons, outils, pièges"
metadata:
  node_type: memory
  type: project
  modified: 2026-12-19T12:00:00.000Z
---

**19/12/2026 : chantier fini, noyau asm retiré** (l'utilisateur a validé le noyau C sur le vrai Pi le 17/12 : « oui »
à la question du retrait ; jalon 4 = les corrections du 09-15/12 sur le Pi). Supprimés : `src/kernel/*.asm`, `inc/`,
`arch/common`, `arch/pi4`, `arch/pi5` ; police dans `src/kernel/core/font8x16.inc`. build.ps1/build.bat : noyau C
seulement (`build/pi/card`, `build/pi/kernel8.img` pour run/test, sinon arrêt). `tools/ci/carte_linux.py` retiré
(l'asm seul ne démarre pas sur le noyau C : asm init, « / ne repond pas »). **CI passée sous Linux** (ubuntu-24.04 :
setup.sh root, `X86_TC=0` base toolchains qemu pwsh, `sh tools/ci/pi_build.sh`, boot_test.py) ; elle échouait sous
Windows depuis le 18/11 (modules\ext4fs.asm sans le C). `X86_TC=0` (nouveau, setup.sh) : sans la chaîne x86-64.
Dans le cloud : pi_build.sh ≈ 3 min sur 4 cœurs, démarrage 5 s ; `git checkout -- prebuilt/` après (posix/build.sh
réécrit prebuilt/dltest). kernel_compare.py : `--ref` (noyau de référence, défaut = `--c`), sert à l'asm contre le C
d'un service. Publiés le 19/12 depuis le cloud (pub.py --only) : armpi 2026.11.60 (bin/selfhost), pc 2026.11.155
(korin/initrd.tar publié, membre selfhost seul remplacé : le reste de l'initrd vient du gcc de l'utilisateur),
agent-skills 1.0.2, korin-srcs 1.0.16 (Release : --api --manual-upload --add-new, --drop des 108 fichiers retirés :
src/kernel asm, src/kits/uikit et t/kits/uikit ; archive poussée sur une branche orpheline release-upload/…, puis
workflow release-upload.yml lancé par gh api …/dispatches : il l'envoie et efface la branche, pub.py vérifie). La carte de pi_build.sh n'est pas celle publiée (apps de base en asm, pas en C) : ne
jamais publier armpi en entier depuis elle. Restent : selfhost du noyau (GCC de l'OS), F12 (diag.asm) pas repris.

Lancé le 07/12/2026 à la demande de l'utilisateur : « on utilise tout ce qui est possible de garder en commun, et
le moins de code spécifique possible » ; d'abord **sans selfhost** (le noyau se construit sur la machine de build).
Étude et état : `docs/etude/NOYAU-PI-C.md` (§ 6).

- Couches : `src/kernel/core` (commun avec le PC), `src/kernel/arch/aarch64` (CPU : entry.S, vectors.S, vm, mmu,
  gic, traps, sigframe), `src/kernel/arch/pi` (carte : pi_main.c, board.h, kernel.ld). GNU as (.S), pas FASMARM.
- Construction : `sh tools/pi/kernel.sh` → `build/pi/kernel8.img` et `kernel_2712.img` ; `KORIN_TEST=1` : moniteur et
  `build/pi/initrd.mod` (programmes d'essai du PC pour AArch64, module ARMPIMOD `initrd.tar`).
- Essai : `python3 -I tools/pi/qemu_kernel.py --modules build/pi/initrd.mod --type "run ktest"` (raspi4b : 4 cœurs
  obligatoires). `urun` pour ptest, itest et mtest (fork interdit aux process avec droits).
- Jalon 1 (07/12, ec2f7cd) : démarrage. Jalon 2 (08/12) : process EL0, tous les essais passent (Pi et PC).
- Jalon 3 (08/12) : le vrai système démarre sous QEMU (bureau, USB, réseau) ; boot_test.py --kernel passe.
  Comparaison : `python3 -I tools/pi/kernel_compare.py --bin build/pi/tools` (asm : copie dans
  build/kernel8-asm.img ; sorties des test.txt de /bin sur les deux noyaux) ; mesures : `--script tools/pi/bench.sh
  --serial` (la machine du cloud a 4 cœurs : deux QEMU ensemble faussent les durées). Lancement d'un programme
  ~50 % plus lent en C sous QEMU (cause non trouvée ; à mesurer sur le vrai Pi).
- Pièges : prebuilt/bash (et le paquet bash 1.0.4) est périmé (RAM0:/tmp, SD0:/) : la redirection vers /tmp
  échoue ; bash reconstruit dans build/pi/tools (tools/posix/build.sh puis tools/bash/build.sh, qui écrasent
  prebuilt/ : le remettre par git checkout). Pas de `seq` sur la carte. preload.txt du Pi épingle des /bin que le
  noyau C refuse (décision du 25/11 : /apps seulement).
- Reste : stest pour AArch64, table des capacités de vfs pour le Pi, Pi 5 non essayé, jalon 4 (vrai Pi, par
  l'utilisateur).
- L'ABI du Pi asm est gardée à l'octet (trame d'exception 272 o, trame de signal Linux arm64, adresses 0x40_…,
  pile principale 0x7F_FFFF_0000) : les binaires du Pi ne sont pas reconstruits.
- `src/kernel/*.asm` n'était retiré qu'après validation sur le vrai Pi (jalon 4) : fait le 19/12 (ci-dessus). Voir
  [[armpi-retrait-asm-remplace]], [[armpi-x86-pc]].
- **Décisions de l'utilisateur (08/12)** : les pilotes propres au Pi restent en asm (sd, genet, wifi, gpio,
  gpiowatch, gt911, pwmaudio, hdmiaudio, i2smic, v3d) ; les services déjà écrits en C mais encore en asm sur le Pi
  passent en C : **sound** (vérifié identique sous QEMU, sur les deux noyaux ; seul le compteur de génération
  diffère, ordre du démarrage) et **usbd** (08/12 : DWC2 en C, dwc2_aarch64.c + iso.c ; identique à l'asm sous
  QEMU, `--usb-full --script tools/pi/usbcheck.sh --serial` ; xHCI du VL805 = vrai Pi seulement).
  Piège du cloud : `export ARMPI_QEMU=/root/korin-cloud/qemu/bin/qemu-system-aarch64` (le QEMU du système n'a
  pas raspi4b : « unsupported machine type », QEMU sort en 2 s).
  Comparer : `python3 -I tools/pi/kernel_compare.py --svc-c "sound usbd" [--c build/kernel8-asm.img]`.
- **But fixé par l'utilisateur (08/12) : « sur papier ce doivent être les mêmes OS »** : tous les nouveaux services
  du PC qui ne dépendent pas du matériel tournent aussi sur le Pi (login, authd, auditd, keyvault, pkgd, oauthd,
  smbd, webd, mcp, setup, printd, quickmenu, ext4fs…), table des capacités de vfs complétée pour le Pi
  (caps_enforce = 1), **liblinux si possible** (hôte Linux arm64 : la capture de svc marche déjà dans le noyau C,
  traps.c ; reste liblinux en AArch64 : numéros d'appels et structures génériques d'arm64, TLS par TPIDR_EL0,
  relogements AArch64) et **peut-être win16** (déjà interprété : cœur i486 de MAME ; surtout une affaire de
  construction aarch64).
- **Propositions de l'utilisateur (08/12, à faire)** : GCC, Python et Rust remis à niveau sur le Pi (le Pi a eu
  GCC et Python d'abord, puis le PC a pris de l'avance : gcc Pi 1.0.10 / PC 1.0.16, paquet python et rustc/cargo
  dans l'OS : PC seulement) ; **carte SD : boot en FAT32, le reste en ext4, agrandi automatiquement** après
  l'écriture de l'image (au premier démarrage). Le FAT32 reste obligatoire pour le micrologiciel du Pi
  (config.txt, start4.elf, kernel8.img, modules) ; ext4 est ce qui donne propriétaires et droits (FAT n'en a pas) :
  nécessaire aux comptes et aux droits sur le Pi. ext4fs écrit sans journal (src/lib/ext4/ext4w.c) ; mkext4.c
  formate ; pas d'agrandissement d'ext4 encore. Ne jamais toucher /media/sd1 de la carte actuelle (exFAT de
  l'utilisateur) : la nouvelle disposition vaut pour les cartes neuves.
- **Idée de l'utilisateur (08/12) : un installateur Windows pour la carte du Pi** (à la Raspberry Pi Imager) : crée
  les partitions (FAT32 de démarrage + ext4 à la taille de la carte : plus besoin d'agrandir au démarrage),
  configure comme Setup (clavier, réseau, utilisateurs), télécharge les paquets choisis et les installe sur la carte.
  Proposé en réponse : réutiliser le PLAN d'osinstall (src/bin/osinstall : [system], [user] avec empreintes
  pbkdf2, [packages]) et src/lib/ext4 + pkglib compilés pour Windows ; la configuration appliquée au premier
  démarrage par le code d'osinstall (une seule implémentation) ; disques amovibles seulement. **Réponse (08/12)** : d'accord, à faire APRÈS les services du PC sur le Pi ; pas
  d'image brute (.img) : la carte n'est construite que par l'installateur (pas d'agrandissement au démarrage).
  Aussi pour des cartes **déjà utilisées** (08/12) : effacement après une **double confirmation** de l'utilisateur
  (montrer modèle, taille et partitions trouvées). Toujours seulement des disques amovibles.
- **Services du PC sur le Pi (08/12, tâche en cours)** : login, authcard, authd, auditd construits pour AArch64 ;
  users.ini, elevate.ini, keyvault/, oauth/ passés de skel/pc/etc à skel/sd0/etc ; `ARCH=aarch64 sh tools/pc/apps.sh`
  (webd smbd smbfs oauthd keyvault gdrivefs) → build/pi/apps/sdroot, posé par build.ps1 ; paquets webd et smbd du
  Pi ; ext4fs dans $svc_c ; table_caps_pi dans vfs ; `caps=enforce` (options.txt) l'applique sur le Pi, journal
  seulement sinon. vfs : 6 threads sur le noyau C du Pi (1 sur l'asm) : avec 1, smbfs sur le smbd local bloquait
  vfs 30 s. Essai : `kernel_compare.py --c-only --bin build/pi/tools --overlay DOSSIER --mods build/pi/cmp/mods_c`
  (modules refaits avec -d APPKIT_C=1 -d INIT_C=1 -d FILES_C=1). Sans `--bin build/pi/tools`, le bash périmé
  n'écrit pas dans /tmp. Le noyau asm n'ouvre pas de session (pas d'uid) : sans objet, voir plus bas.
- **Retrait du noyau asm (décision de l'utilisateur, 08/12)** : « on retirera le noyau asm, qui ne servira plus ».
  La carte prend le noyau C : `tools/pi/kernel.sh` construit aussi build/pi/card (800x600) ; build.ps1 sd/min,
  run/test, publish.sh (paquet armpi) l'utilisent ; `ecran=LxH` dans options.txt (boot.c screen_option),
  `no_sd_dma` porté (arch_irq_is_sd), `no_highmem` abandonné. Les comptes (authd, auditd, login, authcard) sur la
  carte avec le noyau C seulement. build.ps1 garde l'asm en repli sans build/pi/card (la CI Windows n'a pas de
  chaîne AArch64). Ensuite : retirer les replis asm du C (catégorie 3 : E_NOSYS de SYS_PROC_UID dans vfs, pids,
  path ; PIPE_RINGS 0 du Pi ; FT_N 1 et petits caches de fatfs) ; les sources asm du noyau seulement après le
  jalon 4 (vrai Pi, à confirmer avec l'utilisateur).
- **Replis asm retirés du C (08/12)** : E_NOSYS de SYS_PROC_UID/EXE (vfs, caller.h, fsowner, init2, authd, vterm,
  notifyd, Elegant : refusent), vfs sans repli 1 thread, PIPE_RINGS 24, anneaux de netd comme le PC, fatfs
  identique au PC (FT_N 8, caches ; demande « fatfs doit être identique sur le pi que sur le pc »). build.ps1
  refuse des services C sans build/pi/card. **Piège GCC** : `while (readers) ft_cond_wait();` compilé sans
  relecture (ipa-reference, GCC AArch64 qui n'insère pas ft_cond_wait ; le x86 l'insère : pas touché ; les atomiques et
  le clobber « memory » n'y changent rien) → fatfs du / bloqué au démarrage du Pi, recv tenu. `ft_cond_wait`
  est `noipa`. Toute attente de condition sur une statique, appelée dans la même unité de compilation, doit
  être opaque (noipa) ou relire une volatile. Plus un réveil perdu (op_end : broadcast à chaque fin d'écrivain).
  « fatfs ne s'est pas inscrit (3 s) » pour /media/img0 sous QEMU de temps en temps : lenteur du PIO, déjà là
  avec 1 fil.
- **Bancs de la carte (08/12)** : avec les comptes sur la carte, startup.txt tourne en uid 1000 (plus d'écriture
  dans /etc ni à la racine). `kernel_compare.py` lance les essais en root par services.txt (attend
  /tmp/session.ini) ; `--session` les garde sous le compte (essais de sudo, comptes, réseau). Comparaison du
  08/12 : 185 PASS, 4 FAIL déjà là sous l'asm, 74 lignes d'écart (préchargement -1, minutage). Les autres
  outils par startup.txt (tools/sys/compare.sh, rg/cardtest.py, gcc/test/artest.py) tournent en uid 1000.
- **Binaires périmés (08/12)** : ce qui a été lié avec une libposix d'avant l'arbre unique renvoie /tmp vers
  « RAM0:/tmp » (création de fichiers dans /tmp en échec) : prebuilt/bash et prebuilt/rg reconstruits (15c6b4b) ;
  50 paquets publiés du Pi contenaient la chaîne ; après la publication du 09/12, plus que testing_prep_nodejs
  (posixtest) et le texte d'une compétence de vibe. Vérifier par `grep -c 'RAM0:/tmp' binaire`. Les essais sous QEMU :
  `. ~/korin-cloud/env.sh` d'abord (sinon « PAS FINI en 2 s »), `--bin build/pi/tools` pour le bash neuf.
- **Délai des appels de service : 30 s** (SVC_CALL_MS). Sous QEMU, lancer Jet (110 Mo) pendant l'ouverture de la
  session sature le pilote sd : init2 met plus de 30 s à répondre et menubar, clockd sortent en « kit absent ou
  trop ancien : /lib/audiokit » (f_kit_load par init2 hors délai). Pas une panne : lancer les gros programmes
  après l'ouverture de la session.
- **Outils du Pi refaits (08-09/12)** : Python 3.14.10 dans /devtools/python (section [python] de packages.ini, 1.1.0 ;
  le 1.0.0 publié était dans /python) ; .NET : `sh tools/dotnet/setup.sh`, `build.sh -j 3`, `stage.sh`, `kits.sh`, puis
  Skia (`tools/avalonia/build-skia.sh`, `tools/mesa/build-skia.sh`), `tools/avalonia/build-desktop.sh`, `build-host.sh`,
  et les projets C# (avdemo, xamlload, studio) compilés ici par le SDK x64 (`~/armpi-dotnet/sdk/dotnet build …
  --artifacts-path build/avalonia/<nom>-art`), puis `tools/avalonia/stage.sh` : le même contenu que dotnet 1.0.3 publié
  (qui était dans /dotnet, liée à l'ancienne libposix), sous /devtools/dotnet. Rust pour le Pi : pas encore (place disque).
- **Publication du 09/12** : `MKREPO_EXTRA=--keep-unbuilt sh tools/pkg/publish.sh` (armpi 2026.11.46, noyau C de
  build/pi/card, 137 paquets ; main 34d2c91d), puis les -dev, Qt et MuseScore (165 paquets ; armpi-musescore.md).
  Avant : un contrôle des fichiers publiés absents de l'arbre (gcc/ dotnet/ python/ passés sous devtools/, les
  exemples sous home/public/ : attendus) a trouvé libgcc_mod.a perdu du GCC du Pi (tools/gcc/build.sh ne le copiait
  que pour x86_64 ; corrigé, 6cb7f121). Pièges : checkrepo s'arrête sur les archives de la Release gardées telles
  quelles mais absentes de build/pkg-release (supertux…) après un redémarrage du conteneur : publish.sh ne commite
  pas, finir à la main (git add packages versions.ini). vibe : pas de section [vibe] dans packages.ini, l'app seule
  (apps/vibe.app) ferait un paquet automatique de 2 fichiers à la place du publié (34 fichiers, .vibe/) : sortie de
  l'arbre le temps de la publication ; à régler (section [vibe] du Pi, compétences dans res/agents comme le PC).
  Les 163 fichiers de site-packages en plus (cffi, yaml, tree_sitter, watchfiles) restent sans paquet.

**09/12/2026 (après la publication), deux pannes sur le vrai Pi (8 Go, PocketTerm) :**
- Pages de Jet blanches : le noyau C effaçait `BUF_LOW` et `BUF_NOCACHE` de BUF_CREATE (ws.asm les respectait) ; le
  GPU compose « straight into the surface » sur le Pi (QEMU : par le CPU, rien ne se voit). Corrigé dans mm.c
  (pages sous arch_dma_limit, vue VM_WC), armpi 2026.11.49 ; pas encore confirmé sur le Pi.
  Seconde cause (journal du Pi : « compositing failed (-4) ») : BUF_INFO ne rendait l'adresse physique qu'aux
  pilotes (RU_BUF_PHYS) ; GpuKit (asm, dans l'app) n'en avait aucune, gk_render rendait GK_E_NOMEM. Le créateur
  d'un tampon BUF_LOW la reçoit de nouveau (champ `low` de struct buf), GpuKit prend 0 pour un refus : armpi
  2026.11.50 (651acd33). Les accords E47 n'y étaient pour rien (« target: surface » au journal = surface mappée).
- Démarrage arrêté après « init fini » : la mise à jour d'armpi avait remplacé le config.txt de la carte ext4 de
  l'installateur par celui du paquet (list.mod, fatfs : / sur la partition de démarrage). Réparé à la main depuis
  Windows (ligne initramfs de INSTALLATEUR-PI.md). pkg garde maintenant, au commit, un réglage de démarrage changé
  (.new à côté) : pkgman 1.0.12. Cause exacte à l'étage pas trouvée (lecture de /boot avant le redémarrage ?).
