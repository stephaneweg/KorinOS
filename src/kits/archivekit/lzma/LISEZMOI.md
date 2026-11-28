# LZMA SDK (décodeur du 7z) dans ArchiveKit

Ces fichiers sont ceux du **LZMA SDK d'Igor Pavlov**, version **26.06** (dépôt `ip7z/7zip`, dossier `C/`,
commit `d3296e39e1f1f92c7b41c0c3848e65640428d42d` du 07/11/2026), **repris tels quels** : ne pas les modifier ici,
les remplacer par ceux d'une version plus récente. Chacun porte la mention « Public domain » en tête (vérifié pour tous) : d'après
`DOC/License.txt` du SDK, un fichier qui le dit est dans le domaine public (les autres seraient sous LGPL : n'en
ajouter aucun sans cette mention).

Ce qui est pris : la lecture de l'en-tête du 7z (`7zArcIn.c`, `7zBuf.c`, `7zStream.c`, `7zDec.c` pour l'en-tête
compressé et BCJ2), les décodeurs (`LzmaDec.c`, `Lzma2Dec.c`, `Ppmd7.c`, `Ppmd7Dec.c`), les filtres (`Bra.c`,
`Bra86.c`, `Bcj2.c`, `Delta.c`) et leurs en-têtes. Ni l'encodeur, ni les threads, ni AES, ni `7zCrc.c` : la somme
`CrcCalc` est celle du kit (`ar_7z.c`).

Construction : la clé `vendor` de `src/kits/archivekit/kit.conf` (`tools/kits/build_c.sh`) les compile sans
avertissements (`-w`), avec `-include src/kits/archivekit/lzma_conf.h` (symboles cachés : aucune table d'adresses dans
le kit ; PPMd). Le décodage en flux des blocs, l'ouverture et la liste sont dans `src/kits/archivekit/ar_7z.c`.
