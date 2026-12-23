//
// song.h -- un morceau pour MusicMachine : des voix, leurs notes et les temps, lus dans un fichier MIDI (.mid), FM Song
// (.fms) ou Koton (.kson). Rien ici ne dessine ni ne sonne : ce modele sert a l'ecran, a l'export et aux essais sur le PC
// (tools/musicmachine/check.sh). Les temps sont en secondes, les hauteurs en touches MIDI.
//
#ifndef MUSICMACHINE_SONG_H
#define MUSICMACHINE_SONG_H

#include <memory>
#include <string>
#include <vector>

namespace kt { struct Project; }

namespace mm {

struct Note { double on, off; int key, vel; };
typedef std::vector<Note> Line;			// une note a la fois, par debut croissant : ce qu'un point suit

struct Voice
{
	std::string name;
	std::vector<Note> notes;		// toutes, par debut croissant ; un accord : la plus aigue d'abord
	std::vector<Line> lines;		// les memes, separees en 1 a MAX_LINES fils
};

enum { MAX_LINES = 4 };
enum Format { F_NONE, F_MIDI, F_FMS, F_KSON };

struct Song
{
	Format format = F_NONE;
	std::string path, title;
	std::vector<Voice> voices;
	std::vector<Note> drums;		// key : la touche General MIDI de la percussion
	std::vector<double> beats;		// chaque temps, par ordre croissant
	double length = 0;			// la fin de la derniere note
	int low = 48, high = 72;		// l'etendue des voix (sans la percussion)
	int missing = 0;			// (.kson) les pistes dont un greffon calcule les notes : pas montrees
	std::shared_ptr<kt::Project> project;	// (.kson) ce que joue le moteur de Koton
};

// 0, ou pourquoi le fichier n'est pas lu (une cle de traduction) ; `s` n'est change qu'en cas de succes
const char *load_song (const char *path, Song &s);

// la derniere note commencee a `t` ou avant ; -1 : aucune
int note_at (const std::vector<Note> &v, double t);
int beat_at (const std::vector<double> &v, double t);

} // namespace mm

#endif
