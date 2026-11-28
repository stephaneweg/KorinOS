/* Options du LZMA SDK (src/kits/archivekit/lzma, repris tel quel) dans
 * ArchiveKit, mises devant chacun de ses fichiers (-include, kit.conf) et
 * devant ar_7z.c : tout est caché (accès relatifs au compteur ordinal, aucune
 * table d'adresses), PPMd décodé. */
#ifndef AR_LZMA_CONF_H
#define AR_LZMA_CONF_H
#pragma GCC visibility push(hidden)
#define Z7_PPMD_SUPPORT
#endif
