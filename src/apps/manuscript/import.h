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
enum Role { RO_TEXT, RO_TITLE, RO_PART, RO_CHAPTER, RO_SCENE, RO_SKIP, RO_NOTE, RO_BOOK, RO_COUNT };

struct Line { Str text; int kind; };
enum Use { US_TEXT, US_SKIP, US_PERSON, US_PLACE, US_COUNT };	// un fichier : du roman, laisse, ou la fiche d'un personnage, d'un lieu
struct Source { Str path, name; std::vector<Str> dirs; std::vector<Line> lines; bool lineIsParagraph; int use = US_TEXT; bool crlf = false, bom = false; };	// dirs : ses dossiers, sous celui que l'on importe
enum { MAX_DIRS = 3 };
struct Import
{
	std::vector<Source> files;
	int count[LK_COUNT];
	int rule[LK_COUNT];		// Role
	int dirRule[MAX_DIRS];		// ce qu'est un dossier du premier niveau, du deuxieme... : RO_BOOK, RO_PART, RO_CHAPTER, RO_SKIP (rien)
	int dirs[MAX_DIRS];		// combien de dossiers a chaque niveau
	int fileRule;			// RO_CHAPTER (s'il n'a pas de titre de chapitre), ou RO_BOOK
	int links;			// les liens : leur texte est garde, l'adresse va dans la note de la scene
	int form = 0;			// comment le texte est ecrit : 0, ou comme l'app 1.2 (1), 1.3 (2) : relier leurs romans (origin.cpp)
	Str title;			// du premier « titre », sinon du fichier ou du dossier
};
bool importable (const Str &path);			// .md, .markdown, .txt
void list_folder (const Str &dir, std::vector<Str> &paths);	// ses fichiers importables et ceux de ses sous-dossiers, en ordre naturel (2 avant 10)
const char *read_import (const std::vector<Str> &paths, const Str &folder, Import &im);	// 0, ou pourquoi ; regles proposees
void guess_rules (Import &im);
void tally (Import &im);				// recompte, apres un changement de « use »
enum PieceKind { PK_PARA, PK_SEP, PK_SCENE, PK_CHAPTER, PK_PART, PK_BOOK };
struct Piece { int kind, a, b; Str text; };		// ce que sont devenues les lignes [a, b] d'un fichier
typedef std::vector<std::vector<Piece> > Trace;		// un par fichier
Str source_path (const Source &f);			// dans le dossier importe : « tome-1/03-la-crue.md »
Novel build_import (const Import &im, Trace *trace = 0);			// le roman selon les regles
Str line_role_word (const Import &im, const Line &l);	// « Chapitre », « Scène »... ; vide : du texte

} // namespace ms

#endif
