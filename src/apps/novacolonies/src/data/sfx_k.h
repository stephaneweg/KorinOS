// sfx_k.h -- généré par tools/gen_consts.py depuis sfx.json : ne pas modifier à la main.
#pragma once
#include <string>
#include "core/var.h"

namespace SfxK {
inline std::string DIR = "res://assets/audio/%s.ogg";
inline std::string MUSIC = "res://assets/audio/music/%s.wav";
extern Var MUSIC_TRACKS;
inline double MUSIC_CROSSFADE = 6.0;
inline double MUSIC_FADE_IN = 4.0;
inline double MUSIC_SILENT_DB = -40.0;
extern Var SOUNDS;
extern Var NOISY_JOBS;
inline long MAX_SITES = 3;
void load_consts ();
}
