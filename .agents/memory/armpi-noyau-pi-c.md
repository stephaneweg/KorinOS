---
name: armpi-noyau-pi-c
description: "Chantier « noyau du Pi sur le noyau commun en C » lancé le 07/12 : état des jalons, outils, pièges"
metadata:
  node_type: memory
  type: project
  modified: 2026-12-08T12:00:00.000Z
---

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
- `src/kernel/*.asm` n'est retiré qu'après validation sur le vrai Pi (jalon 4, par l'utilisateur). Voir
  [[armpi-retrait-asm-remplace]], [[armpi-x86-pc]].
