//
// player.cpp -- la page Lecteur : un aperçu des fichiers son et vidéo, en cours de téléchargement ou finis. Un fichier en
// cours a des trous : la lecture s'arrête au premier que le décodeur ne sait pas passer.
//
#include "ui.h"
#include <audiokit_abi.h>
#include <mediakit.h>
#include <mediakit_abi.h>
using namespace edk;

bool playable (const std::string &name)
{
	std::string e = " " + extensionOf (name) + " ";
	return e.size () > 2 && std::string (" mp3 wav ogg oga opus flac aac m4a mid webm mkv mp4 m4v avi mov mpg mpeg ts ").find (e) != std::string::npos;
}

struct PlayerPage : Page
{
	long play = 0, stopb = 0, openb = 0, title = 0, info = 0;
	long audio = -1, media = -1, sound = -1;	// AudioKit seul ; ou MediaKit et sa sortie son
	struct mk_info mi {};
	struct mk_frame frame {};
	bool have = false, paused = false, soundEnd = true;
	u64 t0 = 0, pausedAt = 0;
	std::string path, name;

	void build () override
	{
		openb = add (ui_pushbutton (0, 0, 10, 30, (long) TR ("Ouvrir un fichier reçu…"), 0));
		play = add (ui_pushbutton (0, 0, 10, 30, (long) TR ("Lecture"), UB_DEFAULT));
		stopb = add (ui_pushbutton (0, 0, 10, 30, (long) TR ("Arrêter"), 0));
		title = add (ui_label (0, 0, 10, 22, (long) TR ("Aucun fichier. L'aperçu d'un téléchargement : menu Transferts, Aperçu."), ULB_BOLD));
		info = add (ui_label (0, 0, 10, 20, (long) "", ULB_DIM));
	}
	void area (int &ax, int &ay, int &aw, int &ah) { ax = x; ay = y + 66; aw = w; ah = h - 66; }
	void layout () override
	{
		ui_w_move (play, x, y, 100, 30);
		ui_w_move (stopb, x + 108, y, 90, 30);
		ui_w_move (openb, x + w - 210, y, 210, 30);
		ui_w_move (title, x + 212, y + 5, w - 212 - 224, 22);
		ui_w_move (info, x, y + 40, w, 20);
		blank ();
	}
	void blank ()
	{
		int ax, ay, aw, ah;
		area (ax, ay, aw, ah);
		ui_rbox (ax, ay, aw, ah, 8, jet (TJ_SUNKEN), jet (TJ_SUNKEN));
		if (media < 0) ui_glyph ((long) (audio >= 0 ? "glyph-place-music" : "glyph-tb-play"), ax + aw / 2 - 32, ay + ah / 2 - 32, 64, jet (TJ_TEXT3));
		ui_update (ax, ay, aw, ah);
	}
	void setInfo (const std::string &s) { ui_w_set_text (info, (long) s.c_str ()); }
	void stop ()
	{
		if (audio >= 0) ak_play_stop (audio);
		if (sound >= 0) ak_close (sound);
		if (media >= 0) mk_close (media);
		audio = sound = media = -1;
		have = paused = false;
		ui_w_set_text (play, (long) TR ("Lecture"));
	}
	void open (const std::string &p, const std::string &n)
	{
		stop ();
		path = p;
		name = n;
		ui_w_set_text (title, (long) name.c_str ());
		std::string e = " " + extensionOf (name) + " ";
		bool video = std::string (" webm mkv mp4 m4v avi mov mpg mpeg ts ").find (e) != std::string::npos;
		if (video)
		{
			if (!mediakit_kit_open ()) { setInfo (TR ("La vidéo demande MediaKit (mediakit.so), absent de ce système.")); blank (); return; }
			long hnd = mk_open ((long) path.c_str ());
			if (hnd < 0) { setInfo (fmt (TR ("Pas encore lisible : %s"), (const char *) mk_error_text (hnd))); blank (); return; }
			mk_info (hnd, (long) &mi);
			if (mi.vtrack < 0 || !mi.vok) { mk_close (hnd); setInfo (fmt (TR ("Vidéo non prise en charge (%s)."), mi.vname)); blank (); return; }
			media = hnd;
			std::string t = fmt ("%s, %s, %d × %d", mi.container, mi.vname, (int) mi.width, (int) mi.height);
			if (mi.atrack >= 0 && mi.aok && audiokit_kit_open () && mk_audio_open (media, 44100) == 0) sound = ak_open (44100, 2, 16, 0);
			if (sound < 0) mk_select (media, mi.vtrack, -1); else t += std::string (", ") + mi.aname;
			soundEnd = sound < 0;
			setInfo (t);
			have = mk_video_next (media, (long) &frame) == 1;
			t0 = nowMs ();
		}
		else
		{
			if (audiokit_kit_open ()) audio = ak_play ((long) path.c_str (), 0);
			if (audio < 0) { setInfo (TR ("Ce fichier ne se lit pas (encore) : format inconnu, ou début pas encore reçu.")); blank (); return; }
			setInfo (TR ("Lecture du son"));
		}
		ui_w_set_text (play, (long) TR ("Pause"));
		blank ();
	}
	void toggle ()
	{
		if (audio < 0 && media < 0) { if (!path.empty ()) open (path, name); return; }
		paused = !paused;
		if (audio >= 0) ak_play_pause (audio, paused);
		else if (paused) pausedAt = nowMs ();
		else t0 += nowMs () - pausedAt;
		ui_w_set_text (play, (long) (paused ? TR ("Lecture") : TR ("Pause")));
	}
	void ended () { stop (); setInfo (TR ("Fin de la lecture (ou de ce qui est déjà reçu).")); blank (); }
	void tick () override
	{
		if (audio >= 0) { long s = ak_play_state (audio); if (s == 3 || s == 4) ended (); return; }
		if (media < 0 || paused) return;
		static short pcm[1024 * 2];
		while (!soundEnd && ak_space (sound) >= (long) sizeof pcm)
		{
			long n = mk_audio_read (media, (long) pcm, 1024, 0);
			if (n <= 0) { soundEnd = true; break; }
			ak_write (sound, (long) pcm, n * 4);
		}
		long long at = (long long) (nowMs () - t0) * 1000;
		bool shown = false;
		for (int i = 0; have && frame.pts <= at && i < 8; i++)
		{
			if (!shown) draw ();
			shown = true;
			have = mk_video_next (media, (long) &frame) == 1;
		}
		if (!have) ended ();
	}
	void draw ()
	{
		int ax, ay, aw, ah;
		area (ax, ay, aw, ah);
		if (mi.width <= 0 || mi.height <= 0) return;
		long vw = aw, vh = vw * mi.height / mi.width;
		if (vh > ah) { vh = ah; vw = vh * mi.width / mi.height; }
		long vx = ax + (aw - vw) / 2, vy = ay + (ah - vh) / 2;
		if (vw < 16 || vh < 16 || vx < 0 || vy < 0 || vx + vw > ui.w || vy + vh > ui.h) return;
		if (mk_video_convert (media, (long) (ui.surf + vy * ui.w + vx), ui.w * 4, vw, vh) == 0) ui_update (vx, vy, vw, vh);
	}
	void leave () override { if ((audio >= 0 || media >= 0) && !paused) toggle (); }	// (une autre page devant : pause)
	void refresh () override { ui_w_enable (stopb, audio >= 0 || media >= 0); }
	void event (long wd, long code) override
	{
		if (code != UN_ACTIVATE) return;
		if (wd == play) toggle ();
		else if (wd == stopb) { stop (); blank (); }
		else if (wd == openb)
		{
			char p[1024] = "";
			if (ui_file_open ((long) g_engine.prefs ().incoming.c_str (), (long) p, sizeof p) == 1) open (p, std::string (p).substr (std::string (p).rfind ('/') + 1));
		}
	}
};
static PlayerPage *s_player;
Page *makePlayer () { return s_player = new PlayerPage; }
void playFile (const std::string &path, const std::string &name) { showPage (P_PLAYER); s_player->open (path, name); }
