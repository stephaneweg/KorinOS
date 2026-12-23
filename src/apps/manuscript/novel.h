//
// novel.h -- le roman : son modele, son dossier, ses annulations. Sans UIKit (banc : tools/manuscript/check.sh).
//
// Un roman est un dossier de fichiers Markdown que l'on peut lire et corriger sans l'app :
//   novel.md                 le titre, l'auteur, puis le plan : « **Book: Tome** », « # Partie », « ## Chapitre », « - [Scene](scenes/0007-la-cle.md) »
//   scenes/0007-la-cle.md    un en-tete (titre, etat, resume...) puis le texte, un paragraphe par bloc
//   characters/*.md, places/*.md
// Le numero d'une scene ne change jamais ; la deplacer ne touche que novel.md.
//
// En memoire, le texte d'une scene a un paragraphe par ligne ('\n'), en Markdown leger (*italique*, **gras**). Il est
// partage entre les copies du roman : une etape d'annulation est une copie du Novel, sans recopier le texte.
//
#ifndef _manuscript_novel_h
#define _manuscript_novel_h

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace ms {

typedef std::string Str;
typedef std::shared_ptr<const Str> Text;
inline Text text_of (const Str &s) { return std::make_shared<const Str> (s); }

enum State { ST_TODO, ST_DRAFT, ST_DONE, ST_COUNT };	// a ecrire, brouillon, relue
const char *state_key (int st);				// "todo", "draft", "done" (dans les fichiers)
int state_of (const Str &key);				// -1 : inconnu

struct Remark { Str quote, text; };			// quote : le passage vise (vide : toute la scene)
struct Scene
{
	int id = 0;
	Str title, summary, place, when, note;
	std::vector<Str> people;			// noms des personnages
	std::vector<Remark> remarks;
	int state = ST_TODO;
	Text text = text_of ("");
	Str source;					// le fichier du depot d'ou elle vient (origin.h) ; vide : aucun
	Str extra;					// les lignes d'en-tete que l'app ne connait pas, gardees
};
struct Chapter { Str title; std::vector<Scene> scenes; };
struct Part						// title vide : un roman (un tome) sans parties
{
	Str title;
	std::vector<Chapter> chapters;
	bool opens = false;				// un tome commence a cette partie, et va jusqu'a la suivante qui en ouvre un
	Str book;					// son titre
};
struct Detail { Str key, value; };
struct Sheet						// un personnage ou un lieu
{
	Str name, role, file;				// file : son fichier, garde quand le nom change
	std::vector<Detail> details;
	Str text;
	Str extra;
};
struct Novel
{
	Str title, author, extra;
	std::vector<Part> parts;
	std::vector<Sheet> people, places;
	int nextId = 1;
	Str rules;					// les regles de l'import, si le roman vient d'un depot (origin.h)
};

// ---- parcours -------------------------------------------------------------------------------------------------------------
struct Where { int part = -1, chapter = -1, scene = -1; bool ok () const { return scene >= 0; } };
Where find_scene (const Novel &n, int id);
Scene *scene_at (Novel &n, int id);
const Scene *scene_at (const Novel &n, int id);
std::vector<int> scene_ids (const Novel &n);		// dans l'ordre de lecture
int chapter_count (const Novel &n);
Chapter *chapter_at (Novel &n, int number, Where *w = 0);	// numero de lecture, depuis 1
int chapter_number (const Novel &n, int part, int chapter);
int add_scene (Novel &n, int chapterNumber, int at, const Scene &s);	// at < 0 : a la fin -> id, 0 : refuse
bool move_scene (Novel &n, int id, int chapterNumber, int at);		// at : place voulue dans le chapitre une fois la scene retiree
bool remove_scene (Novel &n, int id);
int add_chapter (Novel &n, int part, int at, const Str &title);		// -> numero de lecture
// les tomes : aucun, ou tout le roman en est fait (la premiere partie en ouvre un)
bool has_books (const Novel &n);
int book_first (const Novel &n, int part);		// la premiere partie du tome (0 sans tomes)
int book_end (const Novel &n, int part);		// la partie apres la derniere du tome
int book_number (const Novel &n, int part);		// depuis 1 ; 0 : pas de tomes
int chapter_shown (const Novel &n, int part, int chapter);	// le numero que lit l'auteur : il repart a 1 a chaque tome
bool part_shown (const Novel &n, int part);		// son titre se montre : elle en a un, ou le tome a plusieurs parties
void start_book (Novel &n, int part, int chapter, const Str &title);	// un tome commence a ce chapitre (chapter 0 : a cette partie)
bool join_book (Novel &n, int part);			// le tome de cette partie rejoint le precedent
bool move_book (Novel &n, int part, int by);		// by -1, +1
bool move_chapter (Novel &n, int number, int part, int at);	// at : place voulue dans la partie une fois le chapitre retire
Sheet *sheet_named (std::vector<Sheet> &v, const Str &name);

Str scene_label (const Scene &s);			// son titre, sinon ses premiers mots ; vide : rien d'ecrit
int count_words (const Str &s);
int scene_words (const Scene &s);
int novel_words (const Novel &n);
int pages_of (int words);				// 250 mots par page

// ---- texte ------------------------------------------------------------------------------------------------------------------
Str fold (const Str &s, std::vector<int> *map = 0);	// minuscules sans accents, apostrophes droites ; map : octet -> octet d'origine
Str trim (const Str &s);
Str slug (const Str &s);
std::vector<Str> split (const Str &s, char c);
size_t utf8_next (const Str &s, size_t at);
size_t utf8_prev (const Str &s, size_t at);
struct Hit { int scene; size_t at, len; };
std::vector<Hit> search (const Novel &n, const Str &what, size_t max = 500);	// sans casse ni accents

// ---- le dossier ----------------------------------------------------------------------------------------------------------------
typedef std::vector<int> Match;				// pour chaque element de l'un, sa place dans l'autre, -1 : aucune
Match align (const std::vector<Str> &a, const std::vector<Str> &b);	// la plus longue suite commune
bool read_file (const Str &path, Str &out);
bool write_file (const Str &path, const Str &data, bool fresh = false);	// a cote, puis renomme : jamais un fichier a moitie ecrit
bool make_dirs (const Str &path);
const char *load_novel (const Str &dir, Novel &n);	// 0, ou pourquoi
class Store						// ecrit ce qui a change depuis la derniere fois
{
public:
	Str dir;
	void opened (const Str &d, const Novel &n);	// ce qui est deja sur le disque
	bool save (const Novel &n, int most = 0);	// faux : un fichier refuse (reessaye la fois suivante)
	bool more = false;				// save (n, most) s'est arrete apres « most » fichiers : il en reste, le plan aussi
private:
	std::map<Str, Str> m_disk;			// chemin relatif -> contenu
	std::map<int, Str> m_names;			// scene -> fichier
	void files (const Novel &n, std::map<Str, Str> &out);
};
Str export_markdown (const Novel &n);			// tout le roman dans un seul texte

// ---- annulation ------------------------------------------------------------------------------------------------------------------
struct Spot { int scene = 0; size_t at = 0; };
class History
{
public:
	void clear () { m_undo.clear (); m_redo.clear (); }
	void mark (const Novel &n, Spot s);		// avant un changement
	bool undo (Novel &n, Spot &s);
	bool redo (Novel &n, Spot &s);
	bool can_undo () const { return !m_undo.empty (); }
	bool can_redo () const { return !m_redo.empty (); }
private:
	struct Step { Novel n; Spot s; };
	std::vector<Step> m_undo, m_redo;
};

} // namespace ms

#endif
