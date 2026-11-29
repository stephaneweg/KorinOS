/*
 * thumb.h -- Machines virtuelles : la miniature de l'écran d'une machine. QEMU écrit son écran en PPM (P6 : QMP
 * screendump) ; il est lu et réduit (moyenne par blocs) en une petite image BMP de 24 bits, que UIKit sait décoder
 * (ui_image_decode). POSIX seul : il s'essaie sur l'hôte (tools/vmmanager/hosttest.sh).
 */
#ifndef THUMB_H
#define THUMB_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* le PPM de path réduit pour tenir dans maxw × maxh (proportions gardées) -> la BMP (malloc, *bytes), ses
 * dimensions dans *w, *h, et celles de l'écran dans *sw, *sh ; 0 : illisible */
unsigned char *thumb_ppm_to_bmp (const char *path, int maxw, int maxh, size_t *bytes, int *w, int *h, int *sw, int *sh);

#ifdef __cplusplus
}
#endif

#endif
