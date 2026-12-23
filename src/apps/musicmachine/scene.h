//
// scene.h -- l'image de MusicMachine a un instant donne du morceau. render ne depend que du morceau, de l'instant et de la
// taille : l'ecran et l'export (a venir) donnent la meme image. Tout est dessine ici, au processeur, anticrenele, dans des
// pixels 0x00RRGGBB ; ni UIKit, ni horloge.
//
#ifndef MUSICMACHINE_SCENE_H
#define MUSICMACHINE_SCENE_H

#include "song.h"
#include <stdint.h>

namespace mm {

struct Pixels { uint32_t *p; int stride, w, h; };	// stride : en pixels

enum { NCOLORS = 12 };
extern const uint32_t VOICE_COLOR[NCOLORS];
enum : uint32_t { C_BACK = 0x0C2A2C, C_INK = 0xFBF3E4, C_DIM = 0x8FB0AC };

enum View { V_THREADS, V_BEADS, V_ROUND, NVIEWS };	// Fils : une trace ; Perles : une barre par note ; Ronde : le temps tourne

void render (const Pixels &px, const Song &s, double t, View view = V_THREADS);

} // namespace mm

#endif
