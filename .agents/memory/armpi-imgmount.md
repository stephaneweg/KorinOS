---
name: armpi-imgmount
description: "29/11 : FAT12 et FAT16 dans fatfs, isofs (ISO 9660, Joliet, Rock Ridge, UDF, lecture seule), app Images disque et commande imgmount, imgblk -r/-t/-s et BLK_STATS, secteurs de 2048 dans blkserv ; vérifié sous Linux et QEMU PC ; pas publié"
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
* isofs (src/svc/isofs : isor.c la lecture, isofs.c le protocole) : UDF > Rock Ridge > Joliet > ISO ; liens sautés ;
  E_ROFS ; FS_T_ISO9660 8, FS_T_UDF 9 ; vfs le connaît (fs_svcs). Bancs : src/svc/isofs/test/hosttest.py (isohost : la
  lecture ; isofshost : le service à 512 et 2048) ; --big (4,5 Go), --pycdlib (venv avec pycdlib). `.iso` : fileassoc.ini
  la donne à imgmount, qui passe un disque GameCube/Wii à gcemu. Hybride : disque entier (num 0) + partitions, la p1 qui
  recouvre l'ISO n'est pas montée en plus (dp_redundant).
* Taille des secteurs : BLK_INFO c (déjà au protocole) ; blkserv accepte sector_size 2048/4096 (unités du protocole =
  celles annoncées, pas de table) ; fatfs et ext4fs refusent c != 512 ; `imgblk -s 2048` / `imgmount -s 2048` pour essayer.
* Reste : le Pi pas essayé ; UDF à partition virtuelle (VAT) non lu ; métadonnées UDF 2.50 essayées seulement sur une
  image fabriquée par le banc ; pas de vraie ISO de Windows essayée ; mcp/files.c ne nomme pas FAT12/16/ISO.
