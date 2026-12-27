// audio.h -- Korinville : la musique et les effets, calculés ici (aucun fichier son). Le synthé ne dépend de rien ; le
// thread et la sortie AudioKit sont dans main.cpp, le banc d'essai écrit un fichier WAV.
#pragma once

namespace kv {

struct AudioMood { float night = 0, busy = 0.5f, sfx = 0.7f, music = 0.5f, sea = 0; };

void audioInit (unsigned seed);
void audioPlay (const char *name);		// à appeler du thread du son (ou verrouillé)
void audioRender (short *out, int frames, const AudioMood &m);	// s16 stéréo, 44,1 kHz

}
