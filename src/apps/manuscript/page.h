//
// page.h -- la page ou l'on ecrit : le texte d'une scene mis en lignes, son curseur, sa selection. Sans UIKit : la
// largeur d'un bout de texte vient d'une fonction (banc : tools/manuscript/check.sh).
//
// *italique* et **gras** : les marques ne se voient que dans le paragraphe ou l'on est.
//
#ifndef _manuscript_page_h
#define _manuscript_page_h

#include "novel.h"

namespace ms {

enum { PS_ITALIC = 1, PS_BOLD = 2, PS_MARK = 4 };	// PS_MARK : une marque (grisee)
typedef int (*Measure) (const char *s, int bytes, int style);	// largeur des premiers octets

struct Span { int a, b, x, w, style; };			// octets [a, b[ dans le paragraphe
struct Row { int a, b, x; std::vector<Span> spans; };	// une ligne ; b : apres ses espaces de fin
struct Para { Str s; size_t at; bool marks, first; int row; std::vector<Row> rows; };	// row : sa premiere ligne dans la page

class Page
{
public:
	Str text;
	size_t caret = 0, anchor = 0;			// anchor != caret : une selection
	int width = 600, indent = 28, row_h = 30;
	Measure measure = 0;
	std::vector<Para> paras;

	void set (const Str &t, size_t at = 0);
	void layout ();					// apres un changement de texte, de curseur ou de largeur
	void forget () { paras.clear (); }		// (la police a change)
	int rows () const;
	bool selected () const { return caret != anchor; }
	size_t from () const { return caret < anchor ? caret : anchor; }
	size_t to () const { return caret < anchor ? anchor : caret; }
	Str selection () const { return text.substr (from (), to () - from ()); }

	void where (size_t at, int *x, int *row) const;	// la place d'un octet
	size_t hit (int x, int row) const;		// l'octet sous un point
	void range (size_t a, size_t b, int row, int *x0, int *x1) const;	// la partie de [a, b[ sur une ligne ; x1 <= x0 : rien

	void go (size_t at, bool select);
	void left (bool word, bool select);
	void right (bool word, bool select);
	void vertical (int rows, bool select);
	void home (bool select);
	void end (bool select);
	void word_at (size_t at);			// double clic
	void para_at (size_t at);			// triple clic

	void insert (const Str &s);			// a la place de la selection
	bool erase (bool forward, bool word);		// faux : rien a effacer
	void toggle (const char *mark);			// "*", "**" autour de la selection
private:
	int m_goalX = -1, m_width = 0;
	const Para *para_of (size_t at) const;
	void break_para (Para &p);
	int span_x (const Para &p, const Row &r, int at) const;
	size_t word_left (size_t at) const;
	size_t word_right (size_t at) const;
};

} // namespace ms

#endif
