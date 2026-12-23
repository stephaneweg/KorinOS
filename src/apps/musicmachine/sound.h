//
// sound.h -- le son de MusicMachine : un thread rend le morceau et l'ecrit dans un flux d'AudioKit. Un .mid et un .fms
// passent par le decodeur d'AudioKit, un .kson par le moteur de Koton. L'horloge de l'image est ce que l'on entend.
//
#ifndef MUSICMACHINE_SOUND_H
#define MUSICMACHINE_SOUND_H

#include "song.h"
#include <pthread.h>

namespace mm {

// un morceau rendu bloc par bloc (44,1 kHz, stereo) ; sert aussi hors du temps reel (l'export, a venir)
struct Source
{
	virtual ~Source () {}
	virtual int read (short *out, int frames) = 0;		// -> trames ; 0 : la fin
	virtual void seek (double seconds) = 0;
};
enum { SOUND_RATE = 44100 };
Source *open_source (const Song &s);				// 0 : pas de son pour ce morceau

class Player
{
public:
	Player ();
	bool start ();
	void quit ();
	void open (const Song &s);		// a l'arret, au debut ; le son se charge en fond
	void play (bool on);
	void seek (double seconds);
	void volume (int percent);
	bool playing () const { return m_on; }
	bool ready () const { return m_ready; }
	bool silent () const { return m_silent; }	// ni sortie, ni source : l'image avance quand meme
	double position ();			// ce que l'on entend, en secondes
	bool ended ();				// vrai une fois a la fin du morceau

private:
	enum { BLOCK = 512, AHEAD = 4096 };	// trames : un bloc ; ce qui attend dans le flux (93 ms : le son ne craque pas sur une machine chargee)
	static void *entry (void *p) { ((Player *) p)->run (); return 0; }
	void run ();
	long pending ();
	pthread_mutex_t m_lk;
	pthread_t m_thread;
	bool m_have;
	volatile bool m_quit, m_on, m_ready, m_silent, m_ended;
	int m_gen, m_volume;			// (sous le verrou, comme ce qui suit)
	Song m_song;
	double m_length;
	bool m_seek;
	double m_base;				// la position du bloc 0 de m_written
	long long m_written;			// trames ecrites depuis
	long m_stream;
	double m_shown, m_shownAt;		// (la fenetre) la position lissee, et quand
};

double clock_now ();				// secondes

} // namespace mm

#endif
