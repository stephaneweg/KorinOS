//
// page.h -- la page ou l'on ecrit : le texte mis en forme d'une scene, en lignes, son curseur, sa selection. Sans UIKit :
// la largeur d'un bout de texte vient d'une fonction (banc : tools/manuscript/check.sh).
//
// La page ne montre jamais de Markdown : `text` est le texte seul, `style` un octet par octet, `blocks` un par paragraphe.
// `md` est la meme chose en Markdown, ce que gardent la scene, les recherches et le copilote. Un paragraphe que l'on ne
// touche pas garde sa source au signe pres. Les places du dehors sont dans `md` : md_at, at_md.
//
#ifndef _manuscript_page_h
#define _manuscript_page_h

#include "md.h"

namespace ms {

typedef int (*Measure) (const char *s, int bytes, int style);	// largeur des premiers octets

struct Block
{
	int kind = BK_TEXT, depth = 0, level = 0;	// level : les # d'un intertitre
	int start = 0, num = 0;				// BK_NUMBER : le premier numero voulu (0 : 1) ; celui qui se montre
	Str src;
	bool dirty = true;				// src est a refaire
};
struct Span { int a, b, x, w, style; };			// octets [a, b[ dans le paragraphe
struct Row { int a, b, x; std::vector<Span> spans; };	// une ligne ; b : apres ses espaces de fin
struct Para { Str s, st; size_t at; int kind, depth, num; bool first; int x0, row; std::vector<Row> rows; };	// row : sa premiere ligne dans la page ; x0 : sa marge

class Page
{
public:
	Str text, md;
	size_t caret = 0, anchor = 0;			// anchor != caret : une selection
	int width = 600, indent = 28, row_h = 30, step = 30;	// step : un cran de retrait
	Measure measure = 0;
	std::vector<Para> paras;

	void set (const Str &markdown, size_t mdAt = 0);
	void layout ();					// apres un changement de texte ou de largeur
	void forget () { paras.clear (); }		// (la police a change)
	int rows () const;
	bool selected () const { return caret != anchor; }
	size_t from () const { return caret < anchor ? caret : anchor; }
	size_t to () const { return caret < anchor ? anchor : caret; }
	Str selection () const { return text.substr (from (), to () - from ()); }

	size_t md_at (size_t at, bool end = false) const;	// end : la fin d'un passage (ses marques fermantes comprises)
	size_t at_md (size_t mdAt) const;
	Str selection_md () const;			// tel qu'il est dans md : une citation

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

	void insert (const Str &s);			// du texte, dans le style du curseur, a la place de la selection
	void paste (const Str &markdown);
	Str copy (bool markdown) const;			// la selection ; markdown : pour paste
	void enter ();
	bool erase (bool forward, bool word);		// faux : rien a effacer
	bool shortcut ();				// apres un signe tape : « - », « 1. », « > », « # » en tete, *mot* ; vrai : mis en forme

	int style_now () const;				// ce que la barre montre
	int kind_now () const;				// -1 : plusieurs genres
	bool in_word () const;				// le curseur est dans un mot, sans selection
	void toggle (int bit);				// PS_* ; sans selection : le mot, ou ce que l'on va taper
	void make (int kind);				// les paragraphes choisis ; deja ainsi : du texte
	bool shift (int by);				// le retrait ; faux : rien a faire
	void clear_format ();
private:
	Str m_st;					// un style par octet de text
	std::vector<Block> m_blocks = std::vector<Block> (1);	// (toujours un paragraphe, meme avant set)
	std::vector<size_t> m_mdAt = { 0 };			// ou commence chaque paragraphe dans md
	int m_goalX = -1, m_width = 0, m_pen = -1;	// m_pen : le style voulu ici, -1 : celui d'a cote
	size_t para_no (size_t at) const;		// (sur text, sans la mise en lignes)
	void bounds (size_t p, size_t *a, size_t *b) const;
	void chosen (size_t *a, size_t *b) const;	// les paragraphes de la selection, [a, b]
	void splice (size_t a, size_t b, const Str &s, const Str &st);
	void number (bool loaded);
	void finish ();					// apres un changement : listes, md, lignes
	const Para *para_of (size_t at) const;
	void break_para (Para &p);
	int span_x (const Para &p, const Row &r, int at) const;
	size_t word_left (size_t at) const;
	size_t word_right (size_t at) const;
};

} // namespace ms

#endif
