// models.h -- chargement des modèles (glTF 2.0 de KayKit et des vaisseaux CraftPix convertis, OBJ/MTL des blocs de
// vaisseaux), comme les importeurs de Godot : un StandardMaterial3D par matériau, faces remises dans le sens de Godot.
// Les modèles sont gardés en cache et instanciés par copie de l'arbre (maillages et matériaux partagés).
#pragma once
#include <string>
#include "gfx/scene.h"

namespace Models3D {
NodeRef gltf (const std::string &path);	// une instance du modèle
MeshRef obj (const std::string &path);	// un maillage (une surface par matériau)
NodeRef clone (const NodeRef &n);	// copie de l'arbre (maillages, matériaux partagés)
}
