---
name: armpi-qemu
description: "QEMU 10.2.1 dans Korin PC (28-29/11) : tools/qemu, -display korin (UIKit), -audiodev korin (AudioKit), slirp, QMP TCP, nvmm ; vu marcher en TCG et en nvmm (29/11) sous QEMU"
metadata:
  type: project
---

Port de QEMU 10.2.1 pour le front end « Machines virtuelles » (src/apps/vmmanager) et l'hyperviseur du noyau
(-accel nvmm, docs/etude/HYPERVISEUR.md). Tout est dans docs/QEMU.md.

* Construire : `sh tools/qemu/deps.sh`, `sh tools/qemu/build.sh` (TCG), `NVMM_DIR=~/korin-nvmm/out sh tools/qemu/build.sh`
  (install-nvmm), `sh tools/qemu/stage.sh [arbre]` -> /apps/qemu (bin/, share/qemu/), /apps/qemu/bin dans etc/exec.txt.
  Travail hors dépôt : ~/korin-qemu (src/qemu-10.2.1 tenu sous git ; `tools/qemu/mkpatch.sh save` -> korin.patch).
* host_os = 'korin' (configure : __armpi__) ; ui/korin.c + korin-uikit.[ch], audio/korinaudio.c recopiés par build.sh.
* libposix : getcontext/makecontext/swapcontext (PC), sigsetjmp(env,0) sans appel noyau, daemon, IN_CLASSA_*.
* Essais : `python3 -I tools/qemu/pctest.py prep [--hv|--cmdline "hv hvdebug"]` puis `run` ; scripts
  /home/qemu/disp.sh et vm.sh (une ligne telnet > 255 caractères est coupée). Vu marcher sous QEMU (TCG) :
  qemu-img, hello.elf, fenêtre -display korin, iPXE + DHCP/TFTP de slirp, QMP (stop/cont/powerdown/quit), flux
  AudioKit ouvert. abort écrit sa pile (addr2line sur install*/bin/qemu-system-x86_64).

**29/11** : `-display korin,show=off` (pas de fenêtre ; SIGUSR2 = montre-toi ; fermer cache sans arrêter),
screendump PPM seulement (pas de libpng), vérifié sous QEMU avec nvmm.

**Pièges** : -nographic sous telnet perd la session ; pctest : sans `--qemu "-device usb-tablet,bus=xhci.0"` les
click: ne bougent pas le pointeur (l'appui arrive au dernier point vu : faux bogue du bouton fermer le 28/11) ; constructions du noyau
simultanées par deux agents : noyau/initrd abîmés (un seul agent à la fois sur build/pc).
**29/11 : -accel nvmm marche** avec la ligne du front end (vm.sh nvmm 2) après deux correctifs : alias
smram-region du q35 gardé sans SMM (korin.patch : sinon la RAM couvre la VGA, écran noir) et la parade du noyau
contre l'AMD-V émulé par QEMU (docs/etude/HYPERVISEUR.md §6). Voir [[armpi-hyperviseur]].
**29/11 : DNS dans la VM** (signalé par l'utilisateur, sur le ZBook : IP reçue mais « could not resolve host
name ») : libslirp lit /etc/resolv.conf, absent de Korin ; tools/qemu/slirp.patch prend NI_DNS de net_info.
Pour l'avoir : `sh tools/qemu/deps.sh slirp`, puis build.sh (avec et sans NVMM_DIR), stage.sh. Essai : dns.sh.
