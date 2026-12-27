// sfx.h -- sons du jeu (porté de scripts/audio/sfx.gd) : packs Kenney (assets/audio/scifi, ui), musiques
// d'ambiance jouées au hasard avec fondu enchaîné. Par AudioKit : effets décodés au démarrage et mélangés dans
// un thread vers un flux, musique par le lecteur d'AudioKit. Sans effet tant que start() n'a pas réussi.
#pragma once
#include <string>
#include "gfx/math3d.h"

namespace Sfx {
bool start ();
void stop ();
void apply_settings ();		// réglages music / sounds de la partie
void ui (const std::string &sound, float volume_offset = 0.0f, float pitch_var = 0.05f);
// son placé dans la scène : volume selon la distance à la caméra (pas de spatialisation fine)
void at (const std::string &sound, Vec3 pos, float volume_offset = 0.0f, float pitch_var = 0.08f);
void set_listener (const Transform &camera);	// la caméra (position et orientation)
void set_flat (bool flat);	// sons placés joués sans position (cinématique)
void process (float delta);	// musique, ambiance des chantiers
void on_notify (const std::string &kind);
void on_colony_changed ();
}
