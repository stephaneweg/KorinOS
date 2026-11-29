---
name: armpi-imgmount
description: "29/11 : FAT12 et FAT16 dans fatfs (C, aussi le Pi), app Images disque (src/apps/imgmount) et commande imgmount, imgblk -r/-t et BLK_STATS ; vérifié sous Linux (fathost) et QEMU PC ; pas commité par l'agent, pas publié"
metadata:
  type: project
---

Demande de l'utilisateur (29/11) : monter des images de disquettes et de vieux disques. Tout est dans docs/FICHIERS.md 4.7.

* fatfs : `src/svc/fatfs/fat32.c` lit et écrit FAT12/16 (racine fixe = `FAT_ROOT_FIXED` 1, FAT12 à cheval sur deux
  secteurs, libres comptés au montage) ; `FS_T_FAT16` 6, `FS_T_FAT12` 7. Changement pour tous les FAT : un nom 8.3
  valide s'écrit sans LFN (drapeaux de casse de l'octet 12), dates de « . » et « .. ».
* Essai hôte rapide : `python3 -I src/svc/fatfs/test/hosttest.py` (fathost.c : fatfs.c compilé pour Linux, appels
  système simulés ; fsck.fat, mtools) ; images : `tools/imgmount/mkimages.py`.
* QEMU : `tools/imgmount/pctest.py prep|run|extract` (build/pc/imgtest, verrou build/pc.lock pris par prep et run ;
  `run --persist` + `extract` pour fsck sur l'hôte). Le compte user y a le mot de passe « essai » (/etc/shadow.ini :
  sudo et la carte d'élévation) : telnetd passe alors en mode comptes, le banc répond « user ».
* imgblk : `[-r] [-t] nom fichier`, `-t` = fini par blkserv sans client 10 s (`BLK_DRIVER_V4`, `idle_exit_s`) ;
  `BLK_STATS` rend le chemin. Lancer imgblk = uid 0 (init2, E33) : l'app fait `ui_elevate` puis `setuid`, la commande
  demande `sudo`. Monter/démonter blk.img* : permis à un compte.
* Pièges : `str_cat` de korinrt copie à l'adresse donnée (pas de concaténation) ; HOME: vaut « / » pour l'uid 0
  (imgblk) : l'app et la commande résolvent « HOME:/ » par $HOME ; vfs ne tient que 8 volumes ; ne jamais `git stash`
  dans l'arbre partagé (un autre agent y travaille).
* Reste : le Pi pas essayé ; pas de service ISO 9660 (une ISO hybride se monte par sa partition FAT) ; mcp/files.c
  ne nomme pas FAT12/16.
