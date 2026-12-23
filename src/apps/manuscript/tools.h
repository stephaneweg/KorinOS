//
// tools.h -- ce que le copilote peut lire et faire dans le roman ouvert, et les passages qu'on lui reference. Sans UIKit.
//
// Un message, une etape d'annulation : le premier outil qui change le roman prend la marque (Tools::before).
//
#ifndef _manuscript_tools_h
#define _manuscript_tools_h

#include "claude.h"
#include "interview.h"
#include "novel.h"
#include <functional>

namespace ms {

// un endroit du roman joint a un message : un passage, une scene, un personnage ou un lieu
enum RefKind { RF_PASSAGE, RF_SCENE, RF_CHAPTER, RF_PERSON, RF_PLACE };
struct Ref
{
	int kind = RF_PASSAGE, scene = 0;	// scene ; RF_CHAPTER : le numero de lecture
	size_t at = 0;				// RF_PASSAGE : ou il etait (une indication : text fait foi)
	Str text;				// le passage, ou le nom
};
Str ref_label (const Novel &n, const Ref &r);				// l'etiquette : « La clé : ses yeux gris... »
bool ref_place (const Novel &n, const Ref &r, size_t *at, size_t *len);	// ou est le passage maintenant ; faux : il a change
Str build_prompt (const Novel &n, const std::vector<Ref> &refs, const Str &message, int openScene, const Str &selection);

class Tools : public copilot::Host
{
public:
	Novel *novel = 0;
	std::function<void ()> before;			// avant le premier changement d'un message
	std::function<void ()> changed;			// apres chaque changement
	std::function<void (int, size_t, size_t)> show;	// montrer un passage
	std::function<Str ()> selection;		// l'etat de l'ecran, en mots
	std::function<const char * (const char *)> translate;
	int edits = 0;					// de ce message
	int phase = IV_OFF;				// l'entretien (interview.h) : avant l'accord de l'auteur, rien ne s'ecrit
	const std::vector<Interview> *interviews = 0;
	std::function<void (const Str &, const std::vector<Str> &)> asked;	// une question a l'auteur, et des reponses toutes pretes

	const char *name () override { return "manuscript"; }
	Str system () override;
	void list (json::Writer &w) override;
	bool call (const Str &tool, const json::Value &args, Str &text) override;
	void turn (bool begins) override { if (begins) { edits = 0; m_marked = m_asked = false; } }
	const char *tr (const char *s) override { return translate ? translate (s) : s; }
private:
	bool m_marked = false, m_asked = false;
};

} // namespace ms

#endif
