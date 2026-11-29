//
// watch.h -- a video playing, in two threads of its own (the loop of the assembly player, src/apps/mediaplayer,
// docs/MEDIAKIT.md, cut in two on 28/11/2026):
//  * the decoder (decode_main) has a MediaKit handle of its own for the picture (mk_select: the video track only); it
//    decodes ahead and converts each frame, at the surface's size, into a slot of a small queue (3 to 8 frames, 48 MB
//    at most): a frame that is long to decode (a key frame, a busy scene, a read from the disk) no longer delays the
//    next one;
//  * the player (run) keeps AudioKit's stream full from the first handle (the sound track only) and, when the clock
//    reaches a frame of the queue, copies it into the window's attached surface (a frame of another size, the window
//    just resized: scaled to the nearest pixel).
// The clock is the sound's (first packet's pts + frames played), the system's without sound. A frame more than
// 150 ms late is skipped (4 in a row at most), by the decoder before its conversion when it can. Pause: the stream
// closed, the clock stopped, the queue stays full; going on: a new stream, the clock from the first packet read. A
// seek: the queue emptied (a generation number tells the frames apart), the picture's handle goes to the key frame
// before the time asked, then the sound's handle to that frame (as the assembly player, which seeks once). The window's
// thread alone calls UIKit: it moves the surface (under `lk`) and signals the frames (frame_shown).
//
#ifndef _media_watch_h
#define _media_watch_h

#include "videos.h"

namespace media {

class VideoPlay
{
public:
	struct mk_info in;
	volatile int paused, ended, firstShown;		// the status
	volatile i64 posUs;				// the clock

	VideoPlay () : paused (0), ended (0), firstShown (0), posUs (0), m_h (0), m_hv (0), m_on (false), m_decOn (false),
		       m_surf (0), m_px (0), m_pitch (0), m_sw (0), m_sh (0)
	{
		memset (&in, 0, sizeof in); memset (m_slot, 0, sizeof m_slot);
		pthread_mutex_init (&m_lk, 0); pthread_mutex_init (&m_qlk, 0); pthread_cond_init (&m_qcv, 0);
	}
	~VideoPlay () { close (); }

	bool active () const { return m_on; }
	long long pos_ms () const { return posUs > 0 ? posUs / 1000 : 0; }
	long long len_ms () const { return in.duration > 0 ? in.duration / 1000 : 0; }

	// -> 0, or MK_E_* (the file cannot be read, not a container MediaKit knows, MediaKit absent)
	int open (const char *path, int startMs, int volume, bool muted)
	{
		close ();
		if (!mediakit_kit_open ()) return MK_E_NOENT;
		m_h = mk_open ((long) path);
		if (m_h <= 0) { int r = (int) m_h; m_h = 0; return r ? r : MK_E_BADMSG; }
		if (mk_info (m_h, (long) &in) != 0 || !in.vok) { mk_close (m_h); m_h = 0; return MK_E_UNSUP; }
		// the picture's handle: the video track alone; the first one keeps the sound alone
		m_hv = mk_open ((long) path);
		if (m_hv <= 0 || mk_select (m_hv, in.vtrack, -1) != 0)
		{
			if (m_hv > 0) mk_close (m_hv);
			m_hv = 0; mk_close (m_h); m_h = 0; memset (&in, 0, sizeof in);
			return MK_E_NOMEM;
		}
		mk_select (m_h, -1, in.atrack >= 0 && in.aok ? in.atrack : -1);
		m_quit = 0; m_cmdPause = 0; m_seekUs = startMs > 0 ? (i64) startMs * 1000 : -1; m_redraw = 0; m_frame = 0;
		m_vgen = m_seekUs >= 0 ? 0 : 1;			// (0: the decoder waits for the first seek)
		m_vTarget = -1; m_vSeekGen = 0; m_shownGen = 0; m_vSeekRes = -1; m_vEofGen = 0; m_shownSlot = -1; m_decDropped = 0; m_soundOk = false;
		m_convUs = 0; m_convN = 0;
		paused = 0; ended = 0; firstShown = 0; posUs = (i64) startMs * 1000;
		queue_reset ();
		set_volume (volume, muted);
		m_decOn = pthread_create (&m_dtid, 0, decode_thread, this) == 0;
		m_on = m_decOn && pthread_create (&m_tid, 0, thread_main, this) == 0;
		if (!m_on)
		{
			m_quit = 1;
			if (m_decOn) { pthread_cond_broadcast (&m_qcv); pthread_join (m_dtid, 0); m_decOn = false; }
			mk_close (m_hv); m_hv = 0; mk_close (m_h); m_h = 0;
			return MK_E_NOMEM;
		}
		return 0;
	}
	void close ()
	{
		if (m_on || m_decOn)
		{
			m_quit = 1;
			pthread_mutex_lock (&m_qlk); pthread_cond_broadcast (&m_qcv); pthread_mutex_unlock (&m_qlk);
			if (m_on) pthread_join (m_tid, 0);
			if (m_decOn) pthread_join (m_dtid, 0);
			m_on = m_decOn = false;
		}
		if (m_hv) mk_close (m_hv);
		if (m_h) mk_close (m_h);
		m_h = m_hv = 0; memset (&in, 0, sizeof in); paused = 0; ended = 0; posUs = 0;
		for (int i = 0; i < NQ_MAX; i++) { free (m_slot[i].px); memset (&m_slot[i], 0, sizeof m_slot[i]); }
	}
	void set_volume (int v, bool muted) { m_vol = muted ? 0 : v * v * 256 / 10000; }
	void play () { m_cmdPause = 0; }
	void pause () { m_cmdPause = 1; }
	void seek (long long ms) { if (in.duration > 0 && ms * 1000 > in.duration) ms = in.duration / 1000; m_seekUs = (i64) (ms < 0 ? 0 : ms) * 1000; posUs = m_seekUs; }

	// ---- the surface (the window's thread) ---------------------------------------------------------------
	// the picture fitted into (x, y, w, h) of the current window, centred; x, y, w, h: its place. The first call
	// makes the surface, the next ones move it.
	bool place (int zx, int zy, int zw, int zh)
	{
		if (in.width <= 0 || in.height <= 0 || zw < 2 || zh < 2) return false;
		int sw = zw, sh = (int) ((long long) zw * in.height / in.width);
		if (sh > zh) { sh = zh; sw = (int) ((long long) zh * in.width / in.height); }
		sw &= ~1; sh &= ~1; if (sw < 2) sw = 2; if (sh < 2) sh = 2;
		int x = zx + (zw - sw) / 2, y = zy + (zh - sh) / 2;
		pthread_mutex_lock (&m_lk);
		if (m_surf) ui_surface_move (m_surf, x, y, sw, sh);
		else { m_surf = ui_surface (x, y, sw, sh, WS_SF_XRGB8888); }
		if (m_surf)
		{
			long pitch = 0;
			long *p = (long *) uikit_call3 ((long (*) ()) ui_surface_pixels, m_surf, 0, 0, 0, &pitch, 0);
			m_px = (uint32_t *) p; m_pitch = pitch; m_sw = sw; m_sh = sh;
		}
		pthread_mutex_unlock (&m_lk);
		m_redraw = 1;
		return m_surf != 0;
	}
	void free_surface ()
	{
		pthread_mutex_lock (&m_lk);
		if (m_surf) ui_surface_free (m_surf);
		m_surf = 0; m_px = 0;
		pthread_mutex_unlock (&m_lk);
	}
	// a frame was put in the surface: Elegant told -> true if there was one
	bool frame_shown ()
	{
		if (!m_frame) return false;
		m_frame = 0;
		pthread_mutex_lock (&m_lk);
		if (m_surf) ui_surface_damage (m_surf, 0, 0, 0, 0);
		pthread_mutex_unlock (&m_lk);
		return true;
	}

private:
	enum { CHUNK = 1024, LATE_US = 150000, MAX_DROP = 4, STALL_MS = 1500, TAIL_BYTES = 16384,
	       NQ_MAX = 8, NQ_MIN = 3, NQ_BYTES = 48 << 20 };
	struct Slot { uint32_t *px; size_t cap; int w, h; i64 pts; unsigned gen; };
	long m_h, m_hv; bool m_on, m_decOn; pthread_t m_tid, m_dtid;
	volatile int m_quit, m_cmdPause, m_redraw, m_frame, m_vol;
	volatile i64 m_seekUs;
	pthread_mutex_t m_lk;					// the surface
	long m_surf; uint32_t *m_px; long m_pitch; volatile int m_sw, m_sh;
	// the queue (under m_qlk): the frames ready, in their order; the free slots; the one on the screen
	pthread_mutex_t m_qlk; pthread_cond_t m_qcv;
	Slot m_slot[NQ_MAX];
	int m_ready[NQ_MAX], m_rHead, m_rCount, m_free[NQ_MAX], m_nFree;
	volatile int m_shownSlot;
	volatile unsigned m_vgen, m_vEofGen;			// the seeks' generation; the one whose frames all came
	volatile i64 m_vTarget;					// the time asked by a seek
	volatile unsigned m_vSeekGen; volatile i64 m_vSeekRes;	// the decoder's seek done: the key frame reached
	volatile unsigned m_shownGen;				// the generation of the frame on the screen
	volatile int m_decDropped; i64 m_convUs; int m_convN;
	// (the player's)
	int m_shown, m_dropped;
	long m_stream; bool m_aFirst, m_aEof; i64 m_aBase, m_lastPos, m_lastMs, m_clkBase, m_clkT0; volatile bool m_soundOk; int m_volSet;

	static i64 now_us () { struct timespec t; clock_gettime (CLOCK_MONOTONIC, &t); return (i64) t.tv_sec * 1000000 + t.tv_nsec / 1000; }
	static void *thread_main (void *p) { ((VideoPlay *) p)->run (); return 0; }
	static void *decode_thread (void *p) { ((VideoPlay *) p)->decode_main (); return 0; }

	// ---- the queue -----------------------------------------------------------------------------------------
	void queue_reset ()
	{
		m_rHead = m_rCount = 0; m_nFree = 0;
		for (int i = 0; i < NQ_MAX; i++) m_free[m_nFree++] = i;
		m_shownSlot = -1;
	}
	// the slots in use for this size (the rest kept back): 3 to 8, NQ_BYTES at most
	static int slots_for (int w, int h)
	{
		long long b = (long long) w * h * 4;
		int n = b > 0 ? (int) (NQ_BYTES / b) : NQ_MAX;
		return n < NQ_MIN ? NQ_MIN : n > NQ_MAX ? NQ_MAX : n;
	}
	// (under m_qlk) the frames ready back to the free ones
	void queue_flush ()
	{
		while (m_rCount > 0) { m_free[m_nFree++] = m_ready[m_rHead]; m_rHead = (m_rHead + 1) % NQ_MAX; m_rCount--; }
	}

	// ---- the decoder's thread ------------------------------------------------------------------------------
	void decode_main ()
	{
		struct mk_frame fr;
		unsigned gen = 0; bool eof = false, held = false; int dropRun = 0;
		while (!m_quit)
		{
			unsigned g = m_vgen;
			if (g == 0) { sleep_ms (2); continue; }
			if (g != gen)
			{
				// a seek (or the start): the player emptied the queue and set where to go; it waits for the time
				// of the first frame decoded there (the key frame before the time asked), where the sound will
				// start -- that frame's, not mk_seek's answer (a Matroska whose Cues are still unread: 0, until
				// MediaKit of 28/11/2026)
				gen = g; eof = false; held = false; dropRun = 0;
				i64 t = m_vTarget, res = -1;
				if (t >= 0)
				{
					long r = mk_seek (m_hv, t);
					if (mk_video_next (m_hv, (long) &fr) == 1) { held = true; res = fr.pts; }
					else { eof = true; m_vEofGen = gen; res = r; }
				}
				m_vSeekRes = res;
				__atomic_store_n (&m_vSeekGen, gen, __ATOMIC_RELEASE);
			}
			if (eof || m_sw <= 0) { sleep_ms (eof ? 10 : 2); continue; }
			// a free slot, and fewer frames waiting than this size allows
			pthread_mutex_lock (&m_qlk);
			int lim = slots_for (m_sw, m_sh);
			while (!m_quit && m_vgen == gen && (m_nFree == 0 || m_rCount >= lim - 1))
			{
				struct timespec ts; clock_gettime (CLOCK_REALTIME, &ts);
				ts.tv_nsec += 20000000; if (ts.tv_nsec >= 1000000000) { ts.tv_sec++; ts.tv_nsec -= 1000000000; }
				pthread_cond_timedwait (&m_qcv, &m_qlk, &ts);
				lim = slots_for (m_sw, m_sh);
			}
			pthread_mutex_unlock (&m_qlk);
			if (m_quit) break;
			if (m_vgen != gen) continue;
			if (!held && mk_video_next (m_hv, (long) &fr) != 1) { eof = true; m_vEofGen = gen; continue; }
			held = false;
			if (m_vgen != gen) continue;
			// late already: not even converted (the player would skip it)
			// (not before a frame of this seek is on the screen: the clock is the player's again then)
			if (!paused && m_shownGen == gen && posUs - fr.pts >= LATE_US && dropRun < MAX_DROP)
			{
				dropRun++; m_decDropped++;
				continue;
			}
			dropRun = 0;
			pthread_mutex_lock (&m_qlk);
			if (m_nFree == 0 || m_vgen != gen) { pthread_mutex_unlock (&m_qlk); continue; }
			int s = m_free[--m_nFree];
			pthread_mutex_unlock (&m_qlk);
			Slot &sl = m_slot[s];
			int w = m_sw, h = m_sh;
			size_t need = (size_t) w * h;
			bool ok = true;
			if (sl.cap < need)
			{
				free (sl.px);
				sl.px = (uint32_t *) malloc (need * 4);
				sl.cap = sl.px ? need : 0;
				ok = sl.px != 0;
			}
			i64 c0 = now_us ();
			if (ok) ok = mk_video_convert (m_hv, (long) sl.px, (long) w * 4, w, h) == 0;
			m_convUs += now_us () - c0; m_convN++;
			sl.w = w; sl.h = h; sl.pts = fr.pts; sl.gen = gen;
			pthread_mutex_lock (&m_qlk);
			if (ok && m_vgen == gen) { m_ready[(m_rHead + m_rCount) % NQ_MAX] = s; m_rCount++; }
			else m_free[m_nFree++] = s;
			pthread_cond_broadcast (&m_qcv);
			pthread_mutex_unlock (&m_qlk);
		}
	}

	// ---- the player's thread -------------------------------------------------------------------------------
	void stream_open ()
	{
		m_stream = -1; m_aFirst = true; m_lastPos = 0; m_lastMs = 0;
		if (!m_soundOk) return;
		long s = ak_open (SOUND_RATE, 2, 16, 0);
		if (s >= 0) { m_stream = s; m_volSet = -1; }
	}
	void stream_close () { if (m_stream >= 0) ak_close (m_stream); m_stream = -1; }
	i64 sound_time (i64 pos) { return m_aBase + pos * 1000000 / SOUND_RATE; }
	i64 clock_now (bool running)
	{
		if (!running) return m_clkBase;
		if (m_stream >= 0 && !m_aFirst)
		{
			i64 pos = ak_position (m_stream), now = now_ms ();
			if (pos != m_lastPos) { m_lastPos = pos; m_lastMs = now; return sound_time (pos); }
			if (m_aEof) return sound_time (pos);
			if (!m_lastMs) { m_lastMs = now; return sound_time (pos); }
			if (now - m_lastMs < STALL_MS) return sound_time (pos);
			m_clkBase = sound_time (pos); m_clkT0 = now;		// (the sound does not move: the system's clock)
			stream_close ();
		}
		return m_clkBase + (now_ms () - m_clkT0) * 1000;
	}
	// a slot into the surface (the player's thread; the slot is not the decoder's while it is shown)
	void present (int s)
	{
		const Slot &sl = m_slot[s];
		pthread_mutex_lock (&m_lk);
		if (m_px && sl.px)
		{
			int dw = m_sw, dh = m_sh;
			if (sl.w == dw && sl.h == dh)
				for (int y = 0; y < dh; y++) memcpy ((char *) m_px + (size_t) y * m_pitch, sl.px + (size_t) y * sl.w, (size_t) dw * 4);
			else if (sl.w > 0 && sl.h > 0)
			{
				// (the window resized: the frames already converted, to the nearest pixel)
				for (int y = 0; y < dh; y++)
				{
					const uint32_t *r = sl.px + (size_t) ((long long) y * sl.h / dh) * sl.w;
					uint32_t *d = (uint32_t *) ((char *) m_px + (size_t) y * m_pitch);
					for (int x = 0; x < dw; x++) d[x] = r[(long long) x * sl.w / dw];
				}
			}
			m_frame = 1; firstShown = 1;
		}
		pthread_mutex_unlock (&m_lk);
	}
	void run ()
	{
		static short abuf[2 * CHUNK];
		i64 t0 = now_ms (); m_shown = m_dropped = 0;
		bool vEof = false, running = true, showOne = true; int dropRun = 0; i64 aPts = 0;
		m_soundOk = in.atrack >= 0 && in.aok && mk_audio_open (m_h, SOUND_RATE) == 0;
		m_aEof = !m_soundOk; m_clkBase = 0; m_clkT0 = now_ms (); m_stream = -1; m_aFirst = true; m_aBase = 0;
		bool clockFromFrame = !m_soundOk;			// (no sound: the clock starts at the first frame)
		stream_open ();
		while (!m_quit)
		{
			bool busy = false;
			i64 sk = m_seekUs;
			if (sk >= 0)
			{
				m_seekUs = -1;
				stream_close ();
				// the picture first: the decoder goes to the key frame before the time asked (the queue emptied)
				pthread_mutex_lock (&m_qlk);
				queue_flush ();
				m_vTarget = sk; unsigned g = ++m_vgen;
				pthread_cond_broadcast (&m_qcv);
				pthread_mutex_unlock (&m_qlk);
				i64 rv = -1;
				for (int i = 0; i < 1500 && !m_quit; i++)		// (it decodes a frame or two: 3 s at most)
				{
					if (__atomic_load_n (&m_vSeekGen, __ATOMIC_ACQUIRE) == g) { rv = m_vSeekRes; break; }
					sleep_ms (2);
				}
				// then the sound, from there (it reaches as far or a little before)
				i64 at = rv >= 0 ? rv : sk;
				long r = m_soundOk ? mk_seek (m_h, at) : at;
				vEof = false; m_aEof = !m_soundOk; showOne = true; dropRun = 0; ended = 0;
				m_clkBase = r >= 0 ? r : at; m_clkT0 = now_ms ();
				clockFromFrame = !m_soundOk;
				posUs = m_clkBase;
				if (running) stream_open ();
			}
			if (m_cmdPause && running && !ended) { m_clkBase = clock_now (true); running = false; stream_close (); paused = 1; }
			if (!m_cmdPause && !running) { running = true; m_clkT0 = now_ms (); paused = 0; stream_open (); }
			if (m_redraw) { m_redraw = 0; int s = m_shownSlot; if (firstShown && s >= 0) present (s); }
			if (ended || (!running && !showOne)) { sleep_ms (10); continue; }
			// the sound
			if (running && m_stream >= 0)
			{
				if (m_volSet != m_vol) { m_volSet = m_vol; ak_volume (m_stream, m_volSet); }
				while (!m_aEof && m_stream >= 0 && ak_space (m_stream) >= CHUNK * 4)
				{
					long n = mk_audio_read (m_h, (long) abuf, CHUNK, (long) &aPts);
					if (n <= 0) { m_aEof = true; break; }
					if (m_aFirst) { m_aFirst = false; m_aBase = aPts; }
					ak_write (m_stream, (long) abuf, n * 4);
					busy = true;
				}
			}
			// the frame due, from the queue
			unsigned gen = m_vgen;
			for (int k = 0; k < 8; k++)
			{
				pthread_mutex_lock (&m_qlk);
				if (m_rCount == 0)
				{
					if (m_vEofGen == gen) vEof = true;
					pthread_mutex_unlock (&m_qlk);
					break;
				}
				int s = m_ready[m_rHead];
				i64 pts = m_slot[s].pts;
				if (showOne && clockFromFrame) { m_clkBase = pts; m_clkT0 = now_ms (); clockFromFrame = false; }
				i64 d = clock_now (running) - pts;
				if (!showOne && d < 0) { pthread_mutex_unlock (&m_qlk); break; }
				m_rHead = (m_rHead + 1) % NQ_MAX; m_rCount--;
				if (!showOne && d >= LATE_US && m_rCount > 0 && dropRun < MAX_DROP)
				{
					m_free[m_nFree++] = s; dropRun++; m_dropped++;
					pthread_cond_broadcast (&m_qcv);
					pthread_mutex_unlock (&m_qlk);
					continue;
				}
				int prev = m_shownSlot;
				m_shownSlot = s; m_shownGen = m_slot[s].gen;
				if (prev >= 0) m_free[m_nFree++] = prev;
				pthread_cond_broadcast (&m_qcv);
				pthread_mutex_unlock (&m_qlk);
				present (s); dropRun = 0; showOne = false; m_shown++; busy = true;
				if (!running) break;
			}
			if (running) { i64 p = clock_now (true); posUs = in.duration > 0 && p > in.duration ? in.duration : p; }
			// the end: the frames gone and the sound played
			if (running && vEof)
			{
				bool done = m_stream < 0 || (m_aEof && (ak_pending (m_stream) <= TAIL_BYTES || (in.duration > 0 && posUs >= in.duration)));
				if (m_stream < 0 && in.duration > 0 && posUs < in.duration && m_soundOk == false) done = true;
				if (done)
				{
					stream_close ();
					if (in.duration > 0 && in.duration - posUs < 1500000) posUs = in.duration;	// (the last frame's span)
					m_clkBase = posUs; ended = 1;
				}
			}
			if (!busy) sleep_ms (2);
		}
		stream_close ();
		// (what the last video cost: how a film is judged on the Pi or the PC, which have no console)
		struct mk_stats ms; int ms_t = (int) (now_ms () - t0);
		if (mk_stats (m_hv, (long) &ms) == 0)
			if (FILE *rf = fopen ("HOME:/media/lastvideo.txt", "w"))
			{
				fprintf (rf, "%d images shown, %d skipped (%d before their conversion) in %d ms: %d.%d images/s; decoding %d us an image, "
					 "conversion %d us; %s; %d x %d -> %d x %d, %s\n",
					 m_shown, m_dropped + m_decDropped, (int) m_decDropped, ms_t, m_shown * 1000 / (ms_t ? ms_t : 1),
					 m_shown * 10000 / (ms_t ? ms_t : 1) % 10, ms.vframes ? (int) (ms.vdecode_us / ms.vframes) : 0,
					 m_convN ? (int) (m_convUs / m_convN) : 0, m_soundOk ? "sound" : "no sound",
					 (int) in.width, (int) in.height, (int) m_sw, (int) m_sh, in.vname);
				fclose (rf);
			}
	}
};

} // namespace media

#endif
