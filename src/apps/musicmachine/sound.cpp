//
// sound.cpp -- voir sound.h.
//
#include "sound.h"
#include "../koton/engine/engine.h"
#include <audiokit_abi.h>
#include <algorithm>
#include <math.h>
#include <sched.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

namespace mm {

double clock_now ()
{
	struct timespec t;
	clock_gettime (CLOCK_MONOTONIC, &t);
	return (double) t.tv_sec + (double) t.tv_nsec / 1e9;
}

// ---- les deux sources ----------------------------------------------------------------------------------------------------
namespace {
struct DecSource : Source				// .mid, .fms
{
	long d;
	int chans;
	~DecSource () { ak_dec_close (d); }
	int read (short *out, int frames)
	{
		long n = ak_dec_read (d, (long) out, frames);
		if (n <= 0) return 0;
		if (chans == 1) for (long i = n - 1; i >= 0; i--) out[2 * i] = out[2 * i + 1] = out[i];
		return (int) n;
	}
	void seek (double s) { ak_dec_seek (d, (long) (s * 1000)); }
};

struct KotonSource : Source				// .kson
{
	kt::Engine e;
	long long pos, end;
	float l[512], r[512];
	~KotonSource () { for (kt::CompiledSong *s; (s = e.retired ()); ) delete s; }
	int read (short *out, int frames)
	{
		if (pos >= end) return 0;
		int n = std::min (frames, 512);
		e.render (l, r, n);
		kt::toS16 (l, r, out, n, 1.0f);
		pos += n;
		return n;
	}
	void seek (double s) { pos = (long long) (s * SOUND_RATE); e.post (kt::CMD_PLAY, pos); }
};
}

// les batteries de la SoundFont (banque 128), dans l'ordre ou Koton les numerote
static void drum_kits (long sf)
{
	kt::g_kitPrograms.clear ();
	if (sf <= 0) return;
	bool has[128] = { false };
	int n = (int) ak_sf_presets (sf);
	for (int i = 0; i < n; i++)
	{
		unsigned char p[AKSP_SIZE];
		if (ak_sf_preset (sf, i, (long) p) < 0) continue;
		int bank, prog;
		memcpy (&bank, p + AKSP_BANK, 4);
		memcpy (&prog, p + AKSP_PROGRAM, 4);
		if (bank == 128 && prog >= 0 && prog < 128) has[prog] = true;
	}
	for (int i = 0; i < 128; i++) if (has[i]) kt::g_kitPrograms.push (i);
}

Source *open_source (const Song &s)
{
	if (s.format != F_KSON)
	{
		long d = ak_dec_open ((long) s.path.c_str ());
		if (d <= 0) return 0;
		long in[AKI_SIZE / 8];
		if (ak_dec_info (d, (long) in) < 0 || in[AKI_RATE / 8] != SOUND_RATE || in[AKI_CHANNELS / 8] < 1 || in[AKI_CHANNELS / 8] > 2) { ak_dec_close (d); return 0; }
		DecSource *o = new DecSource;
		o->d = d;
		o->chans = (int) in[AKI_CHANNELS / 8];
		return o;
	}
	if (!s.project) return 0;
	const kt::Project &p = *s.project;
	long sf = ak_sf_default ();
	drum_kits (sf);
	KotonSource *o = new KotonSource;
	kt::CompiledSong *cs = 0;
	if (o->e.init (sf > 0 ? sf : (long) kt::SF_FM, SOUND_RATE)) cs = kt::compileSong (p, SOUND_RATE);
	if (!cs || !o->e.ensureTracks (cs->tracks.size ())) { delete cs; delete o; return 0; }
	for (int t = 0; t < p.tracks.size () && t < kt::ENGINE_MAX_TRACKS; t++)
	{
		const kt::Track &tr = p.tracks[t];
		kt::MixStrip &m = o->e.mix[t];
		m.volume = (float) tr.volume; m.pan = (float) tr.pan; m.mute = tr.mute; m.solo = tr.solo; m.reverb = tr.reverbSend ();
	}
	o->end = cs->totalSamples () + 2 * SOUND_RATE;
	o->e.post (kt::CMD_SONG, 0, 0, 0, 0, cs);
	o->seek (0);
	return o;
}

// ---- le lecteur --------------------------------------------------------------------------------------------------------
Player::Player () : m_have (false), m_quit (false), m_on (false), m_ready (false), m_silent (false), m_ended (false), m_gen (0), m_volume (80),
	m_length (0), m_seek (false), m_base (0), m_written (0), m_stream (-1), m_shown (0), m_shownAt (0)
{
	pthread_mutex_init (&m_lk, 0);
}
bool Player::start ()
{
	pthread_attr_t at;
	struct sched_param sp;
	pthread_attr_init (&at);
	pthread_attr_setstacksize (&at, 256 * 1024);
	pthread_attr_setinheritsched (&at, PTHREAD_EXPLICIT_SCHED);
	pthread_attr_setschedpolicy (&at, SCHED_FIFO);			// (la haute priorite de Korin, comme Koton)
	sp.sched_priority = 1;
	pthread_attr_setschedparam (&at, &sp);
	m_have = pthread_create (&m_thread, &at, entry, this) == 0;
	pthread_attr_destroy (&at);
	return m_have;
}
void Player::quit ()
{
	m_quit = true;
	if (m_have) pthread_join (m_thread, 0);
	m_have = false;
}
void Player::open (const Song &s)
{
	pthread_mutex_lock (&m_lk);
	m_on = m_ready = m_silent = m_ended = false;
	m_song = Song ();			// (de quoi l'ouvrir ; les notes restent a la fenetre)
	m_song.format = s.format; m_song.path = s.path; m_song.project = s.project;
	m_length = s.length;
	m_gen++;
	m_base = 0; m_written = 0; m_seek = false;
	pthread_mutex_unlock (&m_lk);
	m_shown = 0;
}
void Player::play (bool on)
{
	pthread_mutex_lock (&m_lk);
	m_on = on; m_ended = false;
	if (!on)			// (on reprendra a ce que l'on entendait)
	{
		m_base = m_shown; m_written = 0; m_seek = true;
	}
	pthread_mutex_unlock (&m_lk);
	m_shownAt = clock_now ();
}
void Player::seek (double s)
{
	s = std::max (0.0, std::min (s, m_length));
	pthread_mutex_lock (&m_lk);
	m_base = s; m_written = 0; m_seek = true; m_ended = false;
	pthread_mutex_unlock (&m_lk);
	m_shown = s; m_shownAt = clock_now ();
}
void Player::volume (int v)
{
	pthread_mutex_lock (&m_lk);
	m_volume = v;
	if (m_stream >= 0) ak_volume (m_stream, ak_volume_curve (v) / 256);
	pthread_mutex_unlock (&m_lk);
}
bool Player::ended () { bool e = m_ended; m_ended = false; return e; }
long Player::pending () { return m_stream >= 0 ? std::max (0L, (long) ak_pending (m_stream) / 4) : 0; }

double Player::position ()
{
	double now = clock_now ();
	if (!m_on || !m_ready) { m_shownAt = now; return m_shown; }
	pthread_mutex_lock (&m_lk);
	double heard = m_base + (double) std::max (0LL, m_written - pending ()) / SOUND_RATE;
	pthread_mutex_unlock (&m_lk);
	// le son avance par a-coups (la taille de ses blocs) : l'image suit l'horloge, ramenee doucement sur lui
	m_shown += now - m_shownAt;
	m_shownAt = now;
	double off = heard - m_shown;
	m_shown = fabs (off) > 0.15 ? heard : m_shown + off * 0.08;
	return m_shown = std::max (0.0, m_shown);
}

void Player::run ()
{
	long st = ak_open (SOUND_RATE, 2, 16, 0);
	if (st >= 0) ak_latency (st, AHEAD * 4);
	pthread_mutex_lock (&m_lk);
	m_stream = st;
	int vol = m_volume;
	pthread_mutex_unlock (&m_lk);
	volume (vol);
	Source *src = 0;
	int gen = 0;
	static short pcm[BLOCK * 2];
	double due = 0;				// (sans sortie : l'heure du bloc suivant)
	while (!m_quit)
	{
		pthread_mutex_lock (&m_lk);
		int want = m_gen;
		pthread_mutex_unlock (&m_lk);
		if (want != gen)
		{
			delete src;
			gen = want;
			pthread_mutex_lock (&m_lk);
			Song s = m_song;
			pthread_mutex_unlock (&m_lk);
			src = open_source (s);			// (la SoundFont : 31 Mo la premiere fois)
			pthread_mutex_lock (&m_lk);
			if (m_gen == gen) { m_silent = !src || st < 0; m_ready = true; m_seek = true; }
			pthread_mutex_unlock (&m_lk);
			continue;
		}
		if (!m_on || !m_ready) { usleep (4000); due = 0; continue; }
		if (st >= 0) { if (ak_pending (st) >= AHEAD * 4) { usleep (2000); continue; } }
		else
		{
			double now = clock_now ();
			if (due < now - 0.1) due = now;
			if (now < due) { usleep (2000); continue; }
			due += (double) BLOCK / SOUND_RATE;
		}
		// un bloc, sous le verrou : un deplacement n'arrive pas entre le rendu et le compte
		pthread_mutex_lock (&m_lk);
		int n = 0;
		if (m_gen == gen && m_on)
		{
			if (m_seek) { if (src) src->seek (m_base); m_seek = false; }
			if (src) n = src->read (pcm, BLOCK);
			double at = m_base + (double) m_written / SOUND_RATE;
			if (n == 0 && at < m_length + 1) { n = BLOCK; memset (pcm, 0, sizeof pcm); }	// (l'image va jusqu'au bout)
			if (n == 0 || at > m_length + 4) { n = 0; m_on = false; m_ended = true; }
			m_written += n;
		}
		pthread_mutex_unlock (&m_lk);
		const char *p = (const char *) pcm;
		for (long left = st >= 0 ? n * 4 : 0; left > 0 && !m_quit; )
		{
			long k = ak_write (st, (long) p, left);
			if (k > 0) { p += k; left -= k; } else if (k < 0) break; else usleep (1000);
		}
	}
	delete src;
	if (st >= 0) ak_close (st);
}

} // namespace mm
