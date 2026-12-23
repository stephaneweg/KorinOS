//
// code.h -- un fichier dans l'editeur : ses lignes, leurs couleurs, le curseur, la selection, l'annulation, et l'aide a la
// frappe (retrait, paires, balises fermees). Sans UIKit ; les colonnes sont des octets, `cells` les compte en cases.
//
#ifndef _webstudio_code_h
#define _webstudio_code_h

#include "lex.h"

namespace ws {

struct Pos { int line = 0, col = 0; bool operator== (const Pos &o) const { return line == o.line && col == o.col; } bool operator< (const Pos &o) const { return line != o.line ? line < o.line : col < o.col; } };

class Code
{
public:
	Lang lang = L_TEXT;
	Strs lines { "" };
	Pos caret, anchor;				// anchor == caret : pas de selection
	int tab = 4;
	bool spaces = false;				// le retrait du fichier : des espaces, ou des tabulations
	int unit = 4;					// largeur d'un retrait fait d'espaces

	void set (const Str &text);			// un fichier : oublie l'annulation
	Str text () const;				// avec ses fins de ligne d'origine
	bool dirty () const { return m_at != m_saved; }
	void saved () { m_saved = m_at; m_open = false; }
	int version () const { return m_version; }

	// les couleurs
	const std::vector<Tok> &toks (int line);
	int state (int line);				// a l'entree de la ligne
	Lang lang_at_line (int line) { return lang_in (lang, state (line), "", 0); }	// au debut de la ligne
	Lang here ();					// le langage la ou est le curseur

	// des places
	Pos clamp (Pos p) const;
	bool selected () const { return !(anchor == caret); }
	Pos from () const { return anchor < caret ? anchor : caret; }
	Pos to () const { return anchor < caret ? caret : anchor; }
	void go (Pos p, bool keep);
	void left (bool word, bool keep);
	void right (bool word, bool keep);
	void vertical (int by, bool keep);
	void home (bool keep);
	void end (bool keep);
	void word_at (Pos p);
	Str word_before (Pos *start = 0) const;		// ce qui precede le curseur : lettres, chiffres, - _
	int cells (int line, int col) const;		// la case de cet octet
	int col_at (int line, int cell) const;
	Str slice (Pos a, Pos b) const;
	Str selection () const { return slice (from (), to ()); }
	size_t offset (Pos p) const;			// dans text () a fins de ligne simples
	Pos place (size_t offset) const;
	Str plain () const;				// le texte, fins de ligne simples

	// changer
	void insert (const Str &s);			// a la place de la selection
	void replace (Pos a, Pos b, const Str &s, bool own = true);	// own : une etape a soi
	void type (const Str &ch);			// une touche : paires, balises
	void enter ();
	void erase (bool ahead, bool word);
	void indent (int by);				// les lignes choisies ; sans selection, +1 : une tabulation
	void move_lines (int by);
	void copy_lines ();
	void drop_lines ();
	void comment ();
	void format ();					// le retrait, d'apres les balises et les accolades
	bool undo ();
	bool redo ();
	int find (const Str &what, bool same_case, bool back, bool move = true);	// -> 0 rien, 1 trouve, 2 en repassant par le bout
	int replace_all (const Str &what, const Str &with, bool same_case);
	int count (const Str &what, bool same_case) const;
	Str indent_of (int line) const;
	Str one_indent () const { return spaces ? Str ((size_t) unit, ' ') : Str ("\t"); }

private:
	struct Edit { Pos at, end, after; Str was, now; Pos caret, anchor; bool open; };	// open : la suite de la precedente
	std::vector<Edit> m_edits;
	size_t m_at = 0, m_saved = 0;
	int m_version = 0, m_goal = -1;
	bool m_open = false, m_crlf = false;
	Str m_last;					// le genre de la derniere frappe, pour grouper
	std::vector<int> m_states { 0 };		// a l'entree de chaque ligne ; valables jusqu'a m_good
	int m_good = 0;
	std::vector<Tok> m_toks;
	int m_tokLine = -1;
	Pos put (Pos a, Pos b, const Str &s);		// change, sans annulation -> la fin de ce qui est mis
	void changed (int line);
};

} // namespace ws

#endif
