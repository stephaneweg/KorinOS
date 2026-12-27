// main.cpp -- Nova Colonies pour Korin OS : le jeu Godot porté en C++ (rendu par GlKit, OpenGL ES 3).
// Lancement : main [arguments du jeu : profile=NOM fresh seed=N lang=xx shot=chemin.png frames=N headless ...]
#include <cstdio>
#include <cstring>
#include <unistd.h>
#include <armgl.h>
#include "app/app.h"

int main (int argc, char **argv)
{
	return App::run (argc, argv);
}
