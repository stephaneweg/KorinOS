; Module de demarrage (initramfs) : le service ext4fs (src/svc/ext4fs, en C : tools/svc/build_c.sh), pour une
; carte dont / est en ext4 sur la partition 2 (faite par l'installateur de Windows, src/windows/piinstaller ;
; docs/etude/INSTALLATEUR-PI.md). Une carte FAT32 ne le charge pas (pas dans sa ligne initramfs).
include '../inc/module.inc'
module 'ext4fs', '../../../build/svc/aarch64/ext4fs'
