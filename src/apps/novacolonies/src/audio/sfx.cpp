// sfx.cpp -- sons du jeu, porté de scripts/audio/sfx.gd, sur AudioKit.
// Packs Kenney CC0 « Sci-fi Sounds » et « Interface Sounds » (assets/audio/scifi, ui) et musiques d'ambiance du
// jeu (assets/audio/music), jouées au hasard (jamais deux fois de suite la même) avec un fondu enchaîné.
// Un thread de chargement décode les effets du catalogue en mémoire (s16 stéréo 44,1 kHz) ; un thread de mélange
// additionne les voix et la musique (lue par un décodeur d'AudioKit) et écrit dans un flux d'AudioKit.
// Sons placés (at) : atténuation en distance inverse et panoramique comme l'AudioStreamPlayer3D de Godot
// (unit_size 30, max_distance 800, +3 dB au plus). Pendant une cinématique, ils sont joués sans position (-2 dB),
// comme dans le jeu Godot où la cinématique vit dans un autre monde.
#include "audio/sfx.h"
#include <atomic>
#include <audiokit_abi.h>
#include <chrono>
#include <condition_variable>
#include <cmath>
#include <cstdio>
#include <map>
#include <memory>
#include <mutex>
#include <random>
#include <thread>
#include <vector>
#include "core/game.h"

namespace Sfx {

static const int RATE = 44100;
static const float MUSIC_CROSSFADE = 6.0f, MUSIC_FADE_IN = 4.0f, MUSIC_SILENT_DB = -40.0f, MUSIC_BUS_DB = -12.0f;
static const std::vector<std::string> MUSIC_TRACKS = { "horizon", "derive", "colonie", "nebuleuse", "aube" };
static const std::vector<std::string> NOISY_JOBS = { "build", "upgrade", "demolish", "repair", "move", "clear", "terraform" };
static const int MAX_SITES = 3;

struct Entry { std::vector<std::string> files; float db, interval; };
// nom -> variantes (tirées au hasard), volume dB, intervalle minimal entre deux lectures (s)
static const std::map<std::string, Entry> SOUNDS = {
	{ "click", { { "ui/click_002", "ui/click_003" }, -10.0f, 0.04f } },
	{ "tick", { { "ui/tick_001", "ui/tick_002" }, -16.0f, 0.08f } },
	{ "open", { { "ui/open_001", "ui/open_002" }, -12.0f, 0.1f } },
	{ "close", { { "ui/close_001", "ui/close_002" }, -12.0f, 0.1f } },
	{ "error", { { "ui/error_004", "ui/error_006" }, -8.0f, 0.3f } },
	{ "info", { { "ui/tick_001", "ui/tick_004" }, -14.0f, 0.2f } },
	{ "build_done", { { "ui/confirmation_001", "ui/confirmation_002" }, -8.0f, 0.3f } },
	{ "research", { { "ui/maximize_006", "ui/maximize_008" }, -8.0f, 0.3f } },
	{ "quest", { { "ui/confirmation_004", "ui/maximize_003" }, -6.0f, 0.5f } },
	{ "explore", { { "scifi/computerNoise_000", "scifi/computerNoise_002" }, -12.0f, 0.5f } },
	{ "alarm", { { "ui/error_008", "ui/glitch_002" }, -4.0f, 1.0f } },
	{ "pop", { { "ui/drop_002", "ui/drop_003", "ui/pluck_001", "ui/pluck_002" }, -16.0f, 0.03f } },
	{ "build_start", { { "scifi/impactMetal_001", "scifi/impactMetal_003" }, -6.0f, 0.15f } },
	{ "build_tap", { { "scifi/impactMetal_000", "scifi/impactMetal_002", "scifi/impactMetal_004" }, -20.0f, 0.2f } },
	{ "laser_small", { { "scifi/laserSmall_000", "scifi/laserSmall_001", "scifi/laserSmall_002", "scifi/laserSmall_003", "scifi/laserSmall_004" }, -14.0f, 0.045f } },
	{ "laser_large", { { "scifi/laserLarge_000", "scifi/laserLarge_001", "scifi/laserLarge_002", "scifi/laserLarge_003", "scifi/laserLarge_004" }, -12.0f, 0.07f } },
	{ "shield", { { "scifi/forceField_000", "scifi/forceField_001", "scifi/forceField_002" }, -18.0f, 0.08f } },
	{ "explosion", { { "scifi/explosionCrunch_000", "scifi/explosionCrunch_001", "scifi/explosionCrunch_002", "scifi/explosionCrunch_003", "scifi/explosionCrunch_004" }, -8.0f, 0.06f } },
	{ "explosion_big", { { "scifi/lowFrequency_explosion_000", "scifi/lowFrequency_explosion_001" }, -4.0f, 0.2f } },
	{ "thruster", { { "scifi/thrusterFire_000", "scifi/thrusterFire_001", "scifi/thrusterFire_002" }, -10.0f, 0.25f } },
	{ "engine", { { "scifi/spaceEngineSmall_000", "scifi/spaceEngineSmall_001", "scifi/spaceEngineSmall_002" }, -12.0f, 0.4f } },
};

using Clip = std::vector<int16_t>;	// stéréo entrelacé, 44,1 kHz

struct Voice { std::shared_ptr<const Clip> clip; double pos, step; float gl, gr; };

// une piste de musique lue par un décodeur d'AudioKit, rééchantillonnée à la volée
struct Track
{
	long dec = 0;
	int rate = RATE, channels = 2;
	double duration = 0;		// s
	long long frames_read = 0;	// trames de la source lues
	std::vector<int16_t> buf;	// trames source décodées, pas encore consommées
	size_t buf_pos = 0;
	double frac = 0;
	bool ended = false;
	// volume en dB, animé (courbe sinus de Godot)
	float db_from = MUSIC_SILENT_DB, db_to = MUSIC_SILENT_DB, t = 0, dur = 0;
	bool stop_at_end = false;
	float db () const { if (dur <= 0 || t >= dur) return db_to; float k = 0.5f - 0.5f * std::cos (3.14159265f * t / dur); return db_from + (db_to - db_from) * k; }
	double position () const { return (double) (frames_read - (long long) ((buf.size () - buf_pos) / channels)) / rate; }
};

static std::mutex s_mx;			// voix, pistes, clips
static std::condition_variable s_cv;
static std::map<std::string, std::shared_ptr<const Clip>> s_clips;
static std::vector<Voice> s_voices;
static std::unique_ptr<Track> s_music, s_music_other;
static std::atomic<bool> s_run (false), s_sounds_on (true), s_music_on (true), s_flat (false);
static std::thread s_mixer, s_loader;
static long s_stream = 0;
static std::string s_track;		// morceau en cours
static bool s_fading = false;
static std::string s_request;		// morceau à ouvrir (thread de chargement)
static float s_request_fade = 0;
static std::map<std::string, double> s_last;
static double s_time = 0;
static Transform s_listener;
static std::mt19937 s_rng (12345);
static std::map<long, double> s_jobs;	// travaux bruyants : id -> heure du prochain coup
static bool s_jobs_ready = false;

static double frand (double a, double b) { return a + (b - a) * std::uniform_real_distribution<double> (0, 1) (s_rng); }
static float db_to_lin (float db) { return std::pow (10.0f, db / 20.0f); }

// ---------------------------------------------------------------- chargement

static std::string audio_path (const std::string &f) { return res ("res://assets/audio/" + f + ".ogg"); }

// décode un fichier entier en s16 stéréo 44,1 kHz
static std::shared_ptr<const Clip> decode_clip (const std::string &path)
{
	long d = ak_dec_open ((long) path.c_str ());
	if (d <= 0) return nullptr;
	long info[AKI_SIZE / 8] = {};
	ak_dec_info (d, (long) info);
	int rate = (int) info[AKI_RATE / 8], ch = (int) std::max (1L, info[AKI_CHANNELS / 8]);
	std::vector<int16_t> src;
	std::vector<int16_t> tmp (4096 * ch);
	for (;;)
	{
		long n = ak_dec_read (d, (long) tmp.data (), 4096);
		if (n <= 0) break;
		src.insert (src.end (), tmp.begin (), tmp.begin () + n * ch);
	}
	ak_dec_close (d);
	size_t frames = src.size () / ch;
	if (!frames || rate <= 0) return nullptr;
	auto clip = std::make_shared<Clip> ();
	double step = (double) rate / RATE;
	size_t out_frames = (size_t) (frames / step);
	clip->resize (out_frames * 2);
	for (size_t i = 0; i < out_frames; i++)
	{
		double p = i * step;
		size_t a = (size_t) p, b = std::min (a + 1, frames - 1);
		float f = (float) (p - a);
		for (int c = 0; c < 2; c++)
		{
			int sc = ch == 1 ? 0 : c;
			float v = src[a * ch + sc] * (1 - f) + src[b * ch + sc] * f;
			(*clip)[i * 2 + c] = (int16_t) v;
		}
	}
	return clip;
}

static std::unique_ptr<Track> open_track (const std::string &name)
{
	std::string path = res ("res://assets/audio/music/" + name + ".wav");
	long d = ak_dec_open ((long) path.c_str ());
	if (d <= 0) return nullptr;
	auto t = std::make_unique<Track> ();
	long info[AKI_SIZE / 8] = {};
	ak_dec_info (d, (long) info);
	t->dec = d;
	t->rate = (int) info[AKI_RATE / 8];
	t->channels = (int) std::max (1L, info[AKI_CHANNELS / 8]);
	t->duration = info[AKI_DURATION / 8] / 1000.0;
	if (t->rate <= 0) t->rate = RATE;
	// test du fondu enchaîné (`music_seek=N` : premier morceau lancé à N s de sa fin)
	if (G.has_arg ("music_seek") && !s_music)
	{
		double seek = std::max (0.0, t->duration - atof (G.arg ("music_seek").c_str ()));
		ak_dec_seek (d, (long) (seek * 1000));
		t->frames_read = (long long) (seek * t->rate);
	}
	return t;
}

static void loader_main ()
{
	// les effets, dans l'ordre du catalogue (les sons d'interface d'abord)
	for (auto &kv : SOUNDS)
		for (auto &f : kv.second.files)
		{
			if (!s_run) return;
			{
				std::lock_guard<std::mutex> lk (s_mx);
				if (s_clips.count (f)) continue;
			}
			auto c = decode_clip (audio_path (f));
			if (!c) fprintf (stderr, "novacolonies : son illisible %s\n", f.c_str ());
			std::lock_guard<std::mutex> lk (s_mx);
			s_clips[f] = c;
		}
	// puis les demandes de morceaux de musique
	while (s_run)
	{
		std::string want;
		float fade;
		{
			std::unique_lock<std::mutex> lk (s_mx);
			s_cv.wait_for (lk, std::chrono::milliseconds (200), [] { return !s_request.empty () || !s_run; });
			want.swap (s_request);
			fade = s_request_fade;
		}
		if (want.empty ()) continue;
		auto t = open_track (want);
		if (!t) continue;
		t->db_from = MUSIC_SILENT_DB;
		t->db_to = 0;
		t->dur = fade;
		std::lock_guard<std::mutex> lk (s_mx);
		// le lecteur libre prend le nouveau morceau ; l'ancien (s'il y en a un) s'éteint
		if (s_music_other && s_music_other->dec) ak_dec_close (s_music_other->dec);
		s_music_other = std::move (s_music);
		s_music = std::move (t);
		printf ("[musique] %s\n", want.c_str ());
	}
}

// ---------------------------------------------------------------- mélange

// ajoute `frames` trames de la piste à mix (gain linéaire), faux quand elle est finie
static void mix_track (Track &t, float *mix, int frames, float bus)
{
	float g0 = db_to_lin (t.db ()) * bus;
	double step = (double) t.rate / RATE;
	for (int i = 0; i < frames; i++)
	{
		// deux trames source disponibles (interpolation)
		while ((t.buf.size () - t.buf_pos) / t.channels < 2 && !t.ended)
		{
			std::vector<int16_t> rest (t.buf.begin () + t.buf_pos, t.buf.end ());
			t.buf.swap (rest);
			t.buf_pos = 0;
			size_t old = t.buf.size ();
			t.buf.resize (old + 2048 * t.channels);
			long n = ak_dec_read (t.dec, (long) (t.buf.data () + old), 2048);
			if (n <= 0)
			{
				t.buf.resize (old);
				t.ended = true;
			}
			else
			{
				t.buf.resize (old + n * t.channels);
				t.frames_read += n;
			}
		}
		size_t avail = (t.buf.size () - t.buf_pos) / t.channels;
		if (avail < 2) return;
		const int16_t *a = &t.buf[t.buf_pos], *b = a + t.channels;
		float f = (float) t.frac;
		for (int c = 0; c < 2; c++)
		{
			int sc = t.channels == 1 ? 0 : c;
			mix[i * 2 + c] += (a[sc] * (1 - f) + b[sc] * f) * g0;
		}
		t.frac += step;
		while (t.frac >= 1.0)
		{
			t.frac -= 1.0;
			t.buf_pos += t.channels;
		}
	}
}

static void mixer_main ()
{
	const int CHUNK = 512;
	std::vector<float> mix (CHUNK * 2);
	std::vector<int16_t> out (CHUNK * 2);
	float bus = db_to_lin (MUSIC_BUS_DB);
	while (s_run)
	{
		if (ak_space (s_stream) < CHUNK * 4)
		{
			std::this_thread::sleep_for (std::chrono::milliseconds (4));
			continue;
		}
		std::fill (mix.begin (), mix.end (), 0.0f);
		{
			std::lock_guard<std::mutex> lk (s_mx);
			bool sounds = s_sounds_on;
			for (size_t v = 0; v < s_voices.size ();)
			{
				Voice &vo = s_voices[v];
				const Clip &c = *vo.clip;
				size_t frames = c.size () / 2;
				int i = 0;
				for (; i < CHUNK; i++)
				{
					size_t a = (size_t) vo.pos;
					if (a + 1 >= frames) break;
					float f = (float) (vo.pos - a);
					if (sounds)
					{
						mix[i * 2] += (c[a * 2] * (1 - f) + c[a * 2 + 2] * f) * vo.gl;
						mix[i * 2 + 1] += (c[a * 2 + 1] * (1 - f) + c[a * 2 + 3] * f) * vo.gr;
					}
					vo.pos += vo.step;
				}
				if (i < CHUNK)
				{
					s_voices[v] = s_voices.back ();
					s_voices.pop_back ();
				}
				else v++;
			}
			float dt = (float) CHUNK / RATE;
			for (auto *tp : { &s_music, &s_music_other })
			{
				Track *t = tp->get ();
				if (!t) continue;
				mix_track (*t, mix.data (), CHUNK, bus);
				t->t += dt;
				bool silent = t->stop_at_end && t->t >= t->dur;
				if (t->ended || silent)
				{
					ak_dec_close (t->dec);
					tp->reset ();
				}
			}
		}
		for (int i = 0; i < CHUNK * 2; i++) out[i] = (int16_t) std::max (-32768.0f, std::min (32767.0f, mix[i]));
		ak_write (s_stream, (long) out.data (), CHUNK * 4);
	}
}

// ---------------------------------------------------------------- API

bool start ()
{
	if (s_run) return true;
	if (!audiokit_kit_open ()) return false;
	s_stream = ak_open (RATE, 2, 16, 0);
	if (s_stream < 0) return false;	// 0 est un numéro de flux valide (erreurs négatives)
	ak_latency (s_stream, 8192);
	s_run = true;
	s_loader = std::thread (loader_main);
	s_mixer = std::thread (mixer_main);
	G.colony_changed.connect ([] (long) { on_colony_changed (); });
	G.colony_switched.connect ([] () {
		s_jobs.clear ();
		s_jobs_ready = false;
		on_colony_changed ();
	});
	on_colony_changed ();
	apply_settings ();
	return true;
}

void stop ()
{
	if (!s_run) return;
	s_run = false;
	s_cv.notify_all ();
	if (s_loader.joinable ()) s_loader.join ();
	if (s_mixer.joinable ()) s_mixer.join ();
	for (auto *tp : { &s_music, &s_music_other })
		if (*tp)
		{
			ak_dec_close ((*tp)->dec);
			tp->reset ();
		}
	ak_close (s_stream);
	s_stream = 0;
}

// morceau suivant, tiré au hasard parmi les autres, avec un fondu d'entrée
static void play_next_track (float fade)
{
	std::vector<std::string> choices;
	for (auto &n : MUSIC_TRACKS)
		if (n != s_track) choices.push_back (n);
	s_track = choices[s_rng () % choices.size ()];
	std::lock_guard<std::mutex> lk (s_mx);
	s_request = s_track;
	s_request_fade = fade;
	s_cv.notify_all ();
}

static void stop_music ()
{
	std::lock_guard<std::mutex> lk (s_mx);
	for (auto *tp : { &s_music, &s_music_other })
		if (*tp)
		{
			ak_dec_close ((*tp)->dec);
			tp->reset ();
		}
	s_request.clear ();
	s_fading = false;
}

// réglages du menu : musique et sons (activés par défaut)
void apply_settings ()
{
	if (!s_run) return;
	Var st = G.state.get ("settings", D ());
	s_sounds_on = st.get ("sounds", true).b ();
	bool music = st.get ("music", true).b ();
	bool playing;
	{
		std::lock_guard<std::mutex> lk (s_mx);
		playing = s_music != nullptr || !s_request.empty ();
	}
	if (music && !playing) play_next_track (MUSIC_FADE_IN);
	else if (!music) stop_music ();
	s_music_on = music;
}

static bool allowed (const std::string &sound)
{
	auto it = SOUNDS.find (sound);
	if (it == SOUNDS.end ()) return false;
	auto l = s_last.find (sound);
	if (l != s_last.end () && s_time - l->second < it->second.interval) return false;
	s_last[sound] = s_time;
	return true;
}

static void play (const std::string &sound, float db, float pitch_var, float gl, float gr)
{
	if (!s_run || !s_sounds_on) return;
	const Entry &e = SOUNDS.at (sound);
	const std::string &f = e.files[s_rng () % e.files.size ()];
	float g = db_to_lin (e.db + db);
	double step = 1.0 + frand (-pitch_var, pitch_var);
	std::lock_guard<std::mutex> lk (s_mx);
	auto it = s_clips.find (f);
	if (it == s_clips.end () || !it->second) return;	// pas encore chargé
	if (s_voices.size () >= 48) return;
	s_voices.push_back ({ it->second, 0.0, step, g * gl, g * gr });
}

void ui (const std::string &sound, float volume_offset, float pitch_var)
{
	if (!s_run || !allowed (sound)) return;
	play (sound, volume_offset, pitch_var, 1.0f, 1.0f);
}

void at (const std::string &sound, Vec3 pos, float volume_offset, float pitch_var)
{
	if (!s_run || !allowed (sound)) return;
	if (s_flat)
	{
		play (sound, volume_offset - 2.0f, pitch_var, 1.0f, 1.0f);
		return;
	}
	// atténuation en distance inverse (unit_size 30, au plus +3 dB, muet au-delà de 800) et panoramique
	Vec3 local = s_listener.affine_inverse ().xform (pos);
	float dist = local.length ();
	if (dist > 800.0f) return;
	float att = std::min (30.0f / std::max (dist, 0.001f), 1.4125f);
	float pan = dist > 0.001f ? clampff (local.x / dist, -1, 1) : 0.0f;
	float gl = std::sqrt (std::max (0.0f, 1.0f - pan * 0.5f)), gr = std::sqrt (1.0f + pan * 0.5f);
	play (sound, volume_offset, pitch_var, att * gl, att * gr);
}

void set_listener (const Transform &xf) { s_listener = xf; }
void set_flat (bool flat) { s_flat = flat; }

void on_notify (const std::string &kind)
{
	if (kind == "error") ui ("error");
	else if (kind == "build" || kind == "ship") ui ("build_done");
	else if (kind == "research") ui ("research");
	else if (kind == "quest") ui ("quest");
	else if (kind == "explore") ui ("explore");
	else if (kind == "raid") ui ("alarm");
	else ui ("info");
}

static Vec3 site (const Var &j)
{
	V3 w = Hex::to_world (j ("q").ii (), j ("r").ii ());
	return Vec3 ((float) w.x, (float) w.y + 1.0f, (float) w.z);
}

static bool noisy (const Var &j)
{
	for (auto &k : NOISY_JOBS)
		if (j ("kind").sref () == k) return true;
	return false;
}

// nouveaux travaux : choc métallique à l'emplacement du chantier
void on_colony_changed ()
{
	if (!s_run || G.state.empty ()) return;
	Var c = G.colony ();
	std::map<long, bool> seen;
	for (auto &j : c ("jobs").arr ())
	{
		if (!noisy (j)) continue;
		long id = j ("id").i ();
		seen[id] = true;
		if (!s_jobs.count (id))
		{
			s_jobs[id] = s_time + frand (1.5, 3.0);
			if (s_jobs_ready) at ("build_start", site (j));
		}
	}
	for (auto it = s_jobs.begin (); it != s_jobs.end ();)
		it = seen.count (it->first) ? std::next (it) : s_jobs.erase (it);
	s_jobs_ready = true;
}

// fin du morceau en vue : le suivant monte pendant que celui-ci s'éteint
static void update_music ()
{
	if (!s_music_on) return;
	bool next = false, restart = false;
	{
		std::lock_guard<std::mutex> lk (s_mx);
		if (!s_music)
		{
			restart = s_request.empty () && !s_fading;
		}
		else if (!s_fading && s_music->duration > 0 && s_music->duration - s_music->position () <= MUSIC_CROSSFADE)
		{
			Track &t = *s_music;
			t.db_from = t.db ();
			t.db_to = MUSIC_SILENT_DB;
			t.t = 0;
			t.dur = MUSIC_CROSSFADE;
			t.stop_at_end = true;
			s_fading = true;
			next = true;
		}
		if (s_fading && s_request.empty () && (!s_music || !s_music->stop_at_end)) s_fading = false;
	}
	if (next) play_next_track (MUSIC_CROSSFADE);
	else if (restart) play_next_track (MUSIC_FADE_IN);
}

// ambiance de chantier : coups discrets et irréguliers sur les travaux en cours
void process (float delta)
{
	if (!s_run) return;
	s_time += delta;
	update_music ();
	if (s_jobs.empty () || G.state.empty ()) return;
	int heard = 0;
	for (auto &j : G.colony () ("jobs").arr ())
	{
		long id = j ("id").i ();
		auto it = s_jobs.find (id);
		if (it == s_jobs.end ()) continue;
		if (++heard > MAX_SITES) break;
		if (s_time >= it->second)
		{
			it->second = s_time + frand (2.2, 4.5);
			at ("build_tap", site (j));
		}
	}
}
}
