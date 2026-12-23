//
// interview.h -- l'entretien : le copilote interroge l'auteur sur son roman, une question a la fois. Sans UIKit.
//
// Un entretien est un fichier Markdown du roman, interviews/0001-sujet.md, relisible sans l'app : une question par titre, ses
// reponses proposees en puces, celle de l'auteur en citation, puis le bilan. C'est lui qui permet de reprendre plus tard :
// Claude recoit ce qui a deja ete dit.
//
#ifndef _manuscript_interview_h
#define _manuscript_interview_h

#include "novel.h"

namespace ms {

// IV_ASK : les questions ; IV_SUM : le bilan, soumis a l'auteur ; IV_STORE : l'auteur a dit oui, le copilote range.
// Hors de IV_STORE, les outils qui changent le roman sont refuses (tools.cpp) ; meme la, jamais le texte.
enum Phase { IV_OFF, IV_ASK, IV_SUM, IV_STORE };

struct Asked { Str question; std::vector<Str> choices; Str answer; };	// answer vide : elle attend
struct Interview
{
	Str file, topic, summary;			// file : relatif au dossier du roman ; vide : pas encore ecrit
	bool done = false;
	std::vector<Asked> asked;
	Asked *waiting () { return !asked.empty () && asked.back ().answer.empty () ? &asked.back () : 0; }
	int answers () const { return (int) asked.size () - (!asked.empty () && asked.back ().answer.empty ()); }
};
Str interview_text (const Interview &i);
Interview interview_of (const Str &text);
std::vector<Interview> load_interviews (const Str &dir);
bool save_interview (const Str &dir, Interview &i);		// lui donne son fichier la premiere fois
void remove_interview (const Str &dir, const Interview &i);

// ce qu'on dit a Claude : la phase, tout ce qui precede s'il ne s'en souvient pas (all), puis le message
Str interview_prompt (int phase, const Interview &i, bool all, const Str &message);

} // namespace ms

#endif
