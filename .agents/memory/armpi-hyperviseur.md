---
name: armpi-hyperviseur
description: "Hyperviseur du noyau PC (28-29/11) : NVMM de NetBSD (AMD-V, VT-x) en module isolé, SYS_HV 0x9A, option hv, libnvmm, QEMU -accel nvmm ; vérifié sous AMD-V émulé, VT-x jamais essayé (ZBook)"
metadata:
  type: project
---

Demande de l'utilisateur (28/11) : QEMU « avec KVM par défaut » et un front end façon console Hyper-V. Il a
préféré **pas de modif du noyau si possible**, puis choisi (question posée) **un module isolé, éteint par défaut**.
L'équivalent de KVM sous Korin est `-accel nvmm` (QEMU l'a déjà ; l'API de KVM supposerait un émulateur
d'instructions dans le noyau).

* Code : src/kernel/arch/x86_64/nvmm (nvmm.c réécrit pour Korin ; nvmm_x86_svm.c / _vmx.c de NetBSD, retouches
  marquées « Korin » ; nvmm_korin.h = la compatibilité), src/lib/nvmm (libnvmm de NetBSD sur SYS_HV),
  tools/nvmm/build.sh (~/korin-nvmm/out = NVMM_DIR de tools/qemu/build.sh), initrd/hvtest.c. Étude :
  docs/etude/HYPERVISEUR.md.
* Points d'accroche seulement : SYS_HV 0x9A (syscalls.inc), syscall.c, proc_finished (nvmm_korin_proc_exit),
  pc_main (options **hv** et **hvdebug**), tools/pc/build.sh. mm.c inchangé (page de communication recopiée à
  chaque appel ; pages de l'invité épinglées par mm_pin_page).
* Vérifié (cloud, QEMU -cpu max = AMD-V émulé avec NPT, sans NRIPS) : hvtest 26/0, ktest 59/0, QEMU dans Korin
  -accel nvmm : hello.elf par -kernel, puis la ligne du front end (q35, 2 vCPU, iPXE/TFTP, fenêtre Korin).

**Pièges** : AMD-V émulé par QEMU (8.2 et 10.2.1) écrit parfois l'état de l'hôte dans le VMCB (RIP après VMRUN,
faute NPT en …ff8) : parade sans NRIPS (VMCB copié/remis) ; VMRUN doit voir IF = 1 (V_INTR_MASKING) sinon un
invité qui boucle ne sort jamais (sti dans svm_clgi) ; le q35 sans SMM cache la VGA (korin.patch).
**How to apply** : sur le ZBook (VT-x, jamais exécuté) : `cmdline = hv` (et `hvdebug` au besoin) dans
\korin\boot.cfg, `run hvtest` au moniteur, puis le front end ; journal du noyau (« hv : », « NVMM: »).
