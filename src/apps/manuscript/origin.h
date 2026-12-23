//
// origin.h -- les fichiers du depot d'ou vient le roman : y remettre ce qui a change, y prendre ce que d'autres ont change.
// Sans UIKit (banc : tools/manuscript/check.sh).
//
// Chaque scene garde le nom de son fichier (Scene::source), le roman les regles de son import. Le fichier relu avec ces
// regles donne une suite de morceaux (titres, coupures, paragraphes), la scene en donne une autre : la ou elles sont
// pareilles le fichier garde ses lignes au signe pres, ailleurs il recoit celles du roman. Dans l'autre sens, la fusion se
// fait a trois (le fichier avant, le roman, le fichier apres), paragraphe par paragraphe ; rien n'est jamais perdu : un
// passage change des deux cotes garde la version du roman, l'autre va dans une remarque.
//
#ifndef _manuscript_origin_h
#define _manuscript_origin_h

#include "import.h"

namespace ms {

Str pack_rules (const Import &im);
Str origin_root (const Str &dir);			// « .../depot/manuscript » -> « .../depot » ; vide : ce roman n'est pas dans un depot importe
bool read_origin (const Str &root, const Novel &n, Import &im);	// les fichiers, avec les regles du roman ; faux : aucun
int link_sources (Novel &n, const Import &im);		// un roman importe avant que les scenes gardent leur fichier : les relie par leur texte -> combien

struct FileChange { Str path, data; int paras; bool fresh; };	// paras : combien de paragraphes et de titres changent
std::vector<FileChange> to_files (Novel &n, const Import &im, int *loose = 0);	// range d'abord les scenes neuves ; loose : celles qui n'ont pas de fichier

struct Taken { int changed = 0, added = 0, removed = 0, both = 0; };	// des scenes ; both : des passages changes des deux cotes
Taken take_files (Novel &n, const Import &before, const Import &after, const char *remark);	// remark : le debut de la remarque

} // namespace ms

#endif
