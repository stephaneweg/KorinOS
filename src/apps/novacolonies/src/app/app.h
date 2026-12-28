// app.h -- l'application : fenêtre UIKit (ou rendu sans fenêtre pour les captures), contexte GL, boucle d'images,
// événements, et la scène principale (main.gd).
#pragma once

namespace App {
int run (int argc, char **argv);
void request_reload ();		// reconstruit la scène et l'interface (changement de langue, comme reload_current_scene)
void request_quit ();
bool fullscreen_available ();
bool is_fullscreen ();
void toggle_fullscreen ();
}
