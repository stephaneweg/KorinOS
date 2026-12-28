// save_io.h -- sauvegarde JSON locale (porté de scripts/core/save_io.gd) : même format que le jeu Godot, avec
// les copies de secours (.prev, .bak1 à .bak3, .corrupt). normalize() remet les champs entiers après lecture.
#pragma once
#include "core/common.h"

namespace SaveIO {
extern std::string path;		// chemin courant (profile=NOM le change)
extern std::string restored_from;	// copie de secours chargée au dernier chargement ("" : la principale)
bool save_state (const Var &state);
Var load_state ();
Var read_file (const std::string &file);
Var read_file_text (const std::string &text);
void migrate (Var &data);
void delete_save (bool keep_copy = false);
void normalize (Var &s);
}
