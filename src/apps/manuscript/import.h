//
// import.h -- un roman depuis des fichiers .md ou .txt. Sans UIKit.
//
// Chaque ligne recoit un genre (titre #, ##, ###, separateur, texte...) ; une regle par genre dit ce qu'il devient, et
// se corrige avant de valider : la correction vaut pour toutes les lignes du genre. Les fichiers ne sont que lus.
//
#ifndef _manuscript_import_h
#define _manuscript_import_h

#include "novel.h"

namespace ms {

enum LineKind
{
	LK_BLANK, LK_TEXT, LK_H1, LK_H2, LK_H3, LK_H4,
	LK_SEP,				// ***, ---, * * *, #
	LK_CHAPTER,			// « Chapitre 3 », sans #
	LK_IMAGE, LK_TABLE, LK_HTML, LK_HEAD,	// (image, tableau, balise, en-tete du fichier)
	LK_COUNT
};
enum Role { RO_TEXT, RO_TITLE, RO_PART, RO_CHAPTER, RO_SCENE, RO_SKIP, RO_NOTE, RO_COUNT };

struct Line { Str text; int kind; };
struct Source { Str path, name; std::vector<Line> lines; bool lineIsParagraph; };
struct Import
{
	std::vector<Source> files;
	int count[LK_COUNT];
	int rule[LK_COUNT];		// Role
	int links;			// les liens : leur texte est garde, l'adresse va dans la note de la scene
	Str title;			// du premier « titre », sinon du fichier ou du dossier
};
bool importable (const Str &path);			// .md, .markdown, .txt
void list_folder (const Str &dir, std::vector<Str> &paths);	// ses fichiers importables, en ordre naturel (2 avant 10)
const char *read_import (const std::vector<Str> &paths, const Str &folder, Import &im);	// 0, ou pourquoi ; regles proposees
void guess_rules (Import &im);
Novel build_import (const Import &im);			// le roman selon les regles
Str line_role_word (const Import &im, const Line &l);	// « Chapitre », « Scène »... ; vide : du texte

} // namespace ms

#endif
