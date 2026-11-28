---
name: armpi-7z
description: "7z en lecture dans ArchiveKit (28/11) : LZMA SDK 26.06 repris tel quel (lzma/), ar_7z.c en flux, Archiveur ; pc 2026.11.134, help 1.0.8, archiver 1.0.10 publiés"
metadata:
  type: project
---

Demande de l'utilisateur (28/11/2026) : « activer 7z (en décompression) au logiciel d'archivage », puis pousser dans
main et publier pour le PC.

* **Kit en C seulement** (`archivekit.asm` n'a pas le 7z) : `AR_FMT_7Z` = 5, `ar_formats` en rend 5 (le 7z :
  `ARFI_WRITE` = 0, `ar_create` -> `AR_E_INVAL`). Aucune fonction ajoutée : version du kit 36, abi inchangée.
* `src/kits/archivekit/lzma/` : sous-ensemble du **LZMA SDK 26.06** (ip7z/7zip, `C/`), **inchangé** ; chaque fichier
  dit « Public domain » (sinon LGPL d'après `DOC/License.txt` : vérifier avant d'en ajouter un). `lzma/LISEZMOI.md`.
  Compilé par les nouvelles clés `vendor` / `vendor_cflags` de `kit.conf` (`tools/kits/build_c.sh`, `-w`,
  `-include lzma_conf.h` = visibilité cachée, sinon une GOT et le kit est refusé ; `Z7_PPMD_SUPPORT`). `CrcCalc` =
  `crc32_upd` du kit (pas de `7zCrc.c`). Pas de `__int128` (pas de libgcc dans un kit).
* `ar_7z.c` : en-tête par `SzArEx_Open` ; blocs décodés **en flux** (LzmaDec/Lzma2Dec `DecodeToBuf` avec un
  dictionnaire min(dict, bloc), PPMd par octet, filtres en place avec la queue gardée) ; l'état du bloc reste ouvert
  pour le fichier suivant (lecture dans l'ordre = un décodage par bloc). BCJ2 : `SzAr_DecodeFolder`, bloc entier en
  mémoire. AES -> `AR_E_CRYPT` (en-tête chiffré `-mhe` : à l'ouverture), BZip2/Deflate/Zstd -> `AR_E_METHOD`.
  `ARE_METHOD` d'une entrée 7z = identifiant de méthode du 7z (0x21 LZMA2, 0x30101 LZMA, 0x30401 PPMd).
* Archiveur : `opens = ... 7z`, nom des méthodes, `writable()` faux pour le 7z. `arc l/t/x` marchent tels quels.
* Essais : banc hôte (sources du kit + appels système et AppKit simulés, ASan/UBSan ; scratchpad de la session,
  pas commité) sur 21 archives de 7-Zip 23.01 (`apt install 7zip`) et 3000 archives abîmées ; `artest` a une partie
  7z (`test/z7data.h` fait par `test/mkz7.py`) : Korin PC sous QEMU q35, 1319 contrôles, 0 échec. Pas essayé sur le Pi
  ni dans l'Archiveur à l'écran.
* Publié (PC) : **pc 2026.11.134** (seuls `lib/archivekit.so` et l'`archivekit.so` de `korin/initrd.tar` remplacés :
  à version de kit égale, `pub.py` garde celui de l'initrd, que le noyau lit d'abord ; l'initrd publié refait membre
  par membre), **help 1.0.8** (guide de l'API), **archiver 1.0.10** (`setup.sh root`, `base toolchains` : 18 min sur 4 cœurs ; `ARCH=x86_64 tools/posix/build.sh`, `tools/pc/apps.sh archiver`, `pub.py archiver --tree build/pc/apps/sdroot` ; l'ancien source reconstruit ne retombe pas sur l'archiver 1.0.9 publié, lié à une libposix plus ancienne). Le kit publié avant était identique octet pour octet à celui de main
  recompilé (construction reproductible). Pi : rien de publié (versions.ini du Pi non monté).
* **28/11 après-midi** : l'« archive 7z » de l'utilisateur était un **ZIP LZMA** nommé `.7z` (`50 4B 03 04 3F 00 02 00 0E 00` :
  version 63, drapeau 1 = marque de fin, méthode 14 ; c'est ce qu'écrit 7-Zip par `-tzip -mm=LZMA`). Ajouté : `zip_lzma`
  (ar_7z.c, appelé par rd_entry d'ar_read.c). Indices : « Info » de l'Archiveur dit le format du kit ; un ancien kit (sans 7z)
  prend un 7z qui contient un ZIP rangé tel quel pour ce ZIP. Faits en chemin : PPMd du 7z à 5 octets de propriétés ou
  plus (py7zr en écrit 7 ; son PPMd a une marque de fin au milieu, 7-Zip échoue aussi) ; l'Archiveur 1.0.11 nomme les
  méthodes qu'il ne lit pas. Diagnostic chez l'utilisateur : `arc f` (le 7Z listé = nouveau kit), `hexdump -n 64`.
* **28/11 soir** (demande de l'utilisateur) : **Deflate64 et BZip2** (ZIP 9, 12 ; 7z 0x40109, 0x40202 ; le 7z lit aussi
  Deflate 0x40108) dans `ar_more.c`, décodeurs écrits ici, en flux (piège trouvé : les longueurs des distances de
  Deflate64 se recopient à rebours, les zones se recouvrent). **`ar_progress`** (kit 37, abi 633) : puits `SKK_PROG`
  qui enveloppe le vrai, `AR_E_CANCEL` -125 ; stub sans effet dans l'asm. **Archiveur** : bande de progression comme
  Fichiers (pied de 64 px), glisser une entrée -> `UDT_ARCHIVE` (3, `ws_ext.inc` : l'archive puis le nom, « / » =
  dossier, 464 octets au plus) ; **Fichiers** : `M_EXTRACT`, extrait dans son thread de copie (bande, Annuler,
  conflits). Le dépôt Fichiers -> Archiveur (ajouter) existait déjà ; pas de dépôt sur une ligne de dossier de la
  liste (UIKit n'a pas de test de ligne). Publiés : pc 2026.11.137, archiver 1.0.12, help 1.0.10.
* **Essai du bureau dans le cloud sans tout construire** : arbre fait du paquet `pc` publié (+ apps publiées) et des
  binaires changés, `korin.efi` et `kernel.elf` du paquet dans un `esp` à part, `mkkorindisk.py --esp --sysroot
  --korin-mb 400`, `qemu_nvme.py --boot-disk` avec OVMF à shell (`setup.sh qemu`, 4 min) et une tablette USB
  (`abs:`, `btn:`) ; `etc/session` de l'image lance les apps (chemin et argument). L'ordre d'ouverture des fenêtres
  varie d'un démarrage à l'autre : capture de départ. **`PC_QUICK=1` ne reconstruit pas les kits** (build_c.sh avant).
