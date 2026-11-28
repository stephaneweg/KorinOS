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
