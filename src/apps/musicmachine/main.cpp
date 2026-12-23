//
// main.cpp -- MusicMachine : la musique en images (docs/DESIGN-POINTS-ET-VOIX.md). Un point suit chaque voix d'un morceau
// MIDI, FM Song ou Koton ; il avance et pulse en rythme, sa hauteur suit les notes.
//
//   song.*   le morceau : les trois lecteurs, le modele
//   scene.*  l'image a un instant donne, sans UIKit ni horloge
//   sound.*  le son, et l'horloge que suit l'image
//   koton_*  le moteur de Koton, compile tel quel
//
// La fenetre : l'image, et dessous une barre (Lire, la vue, la position, le volume, Ouvrir).
//
#include "scene.h"
#include "sound.h"
#include <audiokit_abi.h>
#include <stdio.h>
#include <string.h>
#include <uikit.h>

using namespace mm;

#define TR(s)	((const char *) ui_tr ((long) (s)))
#define APPDIR	"/apps/musicmachine.app/"
#define EXAMPLE	APPDIR "canon.mid"

enum { BAR = 56, MARGIN = 12, STEPS = 10000 };		// la barre ; les crans de la glissiere de position
enum { M_OPEN = 1, M_EXAMPLE, M_PLAY, M_START, M_BACK, M_FORWARD, M_ABOUT, M_THREADS, M_BEADS, M_ROUND };
static const char *const MENUS =
	"MFichier\n" "I1\tOuvrir...\tCtrl+O\n" "I2\tOuvrir l'exemple\n"
	"MLecture\n" "I3\tLire ou mettre en pause\tCtrl+P\n" "I4\tRevenir au début\tCtrl+D\n" "-\n"
	"I5\tReculer de 5 secondes\n" "I6\tAvancer de 5 secondes\n"
	"MAffichage\n" "I8\tFils\tCtrl+1\n" "I9\tPerles\tCtrl+2\n" "I10\tRonde\tCtrl+3\n"
	"MAide\n" "I7\tÀ propos de MusicMachine\n";

static struct ui_vars ui;
static const unsigned *s_jet;
static unsigned jet (int tj) { return s_jet[tj / 4] & 0xFFFFFF; }

static Song g_song;
static Player g_player;
static long g_play, g_view, g_pos, g_vol, g_open;
static bool g_dirty = true, g_wasOn;
static double g_dragged;			// quand la glissiere a ete tiree
static char g_dir[260] = "HOME:/", g_time[40];

// ---- l'image -------------------------------------------------------------------------------------------------------------
// Dessinee dans les pixels de la fenetre (le titre, par UIKit, vient dessus), puis copiee dans une surface de deux images :
// celle qu'Elegant ne lit pas, qu'on lui montre ensuite (sinon il la compose parfois a moitie dessinee).
static long g_sf;
static int g_sfW, g_sfH, g_back;
static bool g_double;
static int view_h () { return (int) ui.h - BAR; }

static void surface_for (int w, int h)
{
	if (g_sf && g_sfW == w && g_sfH == h) return;
	if (g_sf) ui_surface_free (g_sf);
	g_sf = 0; g_double = false; g_back = 0; g_sfW = w; g_sfH = h;
	if (2 * h <= 4096 && (g_sf = ui_surface (0, 0, w, 2 * h, WS_SF_XRGB8888)) != 0)
	{
		g_double = ui_surface_move (g_sf, 0, 0, w, h) != 0;
		if (!g_double) { ui_surface_free (g_sf); g_sf = 0; }
	}
	if (!g_sf) g_sf = ui_surface (0, 0, w, h, WS_SF_XRGB8888);
}
static void present (int w, int h)
{
	surface_for (w, h);
	long pitch = 0, x = 0;
	char *dst = g_sf ? (char *) uikit_call3 ((long (*) ()) ui_surface_pixels, g_sf, 0, 0, 0, &pitch, &x) : 0;
	if (!dst || pitch < w * 4) { ui_update (0, 0, w, h); return; }
	long at = g_double ? (long) g_back * pitch * h : 0;
	for (int y = 0; y < h; y++) memcpy (dst + at + (long) y * pitch, (uint32_t *) ui.surf + (long) y * ui.w, (size_t) w * 4);
	if (g_double)
	{
		if (ui_surface_source (g_sf, -1, pitch, at)) g_back ^= 1;
		else { g_double = false; ui_surface_source (g_sf, -1, 0, 0); }
	}
	ui_surface_damage (g_sf, 0, 0, w, h);
}
static void frame ()
{
	int w = (int) ui.w, h = view_h ();
	if (w < 8 || h < 8) return;
	Pixels px = { (uint32_t *) ui.surf, w, w, h };
	render (px, g_song, g_player.position (), (View) ui_w_get_value (g_view));
	long room = w - FRAME_CAP_W - 2 * MARGIN - 20;
	if (g_song.format == F_NONE)
	{
		const char *t = TR ("Ouvrez un morceau MIDI, FM Song ou Koton");
		ui_text ((long) t, (w - ui_text_width ((long) t, 18, (long) ui.font_b)) / 2, h / 2, C_INK, 18, (long) ui.font_b, 0);
	}
	else
	{
		ui_text_fit ((long) g_song.title.c_str (), 20, 40, C_INK, 24, (long) ui.font_b, room);
		char t[200];
		int n = (int) g_song.voices.size ();
		static const char *const KIND[] = { "", "MIDI", "FM Song", "Koton" };
		snprintf (t, sizeof t, TR (n > 1 ? "%s, %d voix" : "%s, %d voix seule"), KIND[g_song.format], n);
		if (!g_song.drums.empty ()) { strncat (t, " ", sizeof t - strlen (t) - 1); strncat (t, TR ("et percussions"), sizeof t - strlen (t) - 1); }
		const char *say = t;
		if (g_player.playing () && !g_player.ready ()) say = TR ("Chargement du son...");
		else if (g_player.ready () && g_player.silent ()) say = TR ("Sans son : aucune sortie audio, ou fichier illisible par AudioKit.");
		else if (g_song.missing) say = TR ("Des pistes calculées par un greffon de Koton ne sont ni montrées, ni jouées.");
		ui_text_fit ((long) say, 20, 62, C_DIM, 13, (long) ui.font, room);
	}
	present (w, h);
	g_dirty = false;
}

// ---- la barre --------------------------------------------------------------------------------------------------------------
enum { PLAY_W = 96, VIEW_W = 190, OPEN_W = 104, VOL_W = 110, TIME_W = 92, ROW_H = 32 };
static long time_x () { return ui.w - MARGIN - OPEN_W - MARGIN - VOL_W - MARGIN - TIME_W; }

static void draw_time (bool force)
{
	char t[40];
	int a = (int) g_player.position (), b = (int) (g_song.length + 0.5);
	snprintf (t, sizeof t, "%d:%02d / %d:%02d", a / 60, a % 60, b / 60, b % 60);
	if (!force && !strcmp (t, g_time)) return;
	strcpy (g_time, t);
	long x = time_x (), y = view_h () + (BAR - ROW_H) / 2;
	ui_fill (x, y, TIME_W, ROW_H, jet (TJ_FACE));
	ui_text ((long) t, x + TIME_W - ui_text_width ((long) t, 13, (long) ui.font), y + 21, jet (TJ_TEXT2), 13, (long) ui.font, 0);
	ui_update (x, y, TIME_W, ROW_H);
}
static void place ()
{
	long y = view_h () + (BAR - ROW_H) / 2, x = MARGIN;
	ui_fill (0, view_h (), ui.w, BAR, jet (TJ_FACE));
	ui_fill (0, view_h (), ui.w, 1, jet (TJ_LINE));
	ui_w_move (g_play, x, y, PLAY_W, ROW_H);
	x += PLAY_W + MARGIN;
	ui_w_move (g_view, x, y, VIEW_W, ROW_H);
	x += VIEW_W + MARGIN;
	ui_w_move (g_pos, x, y, time_x () - MARGIN - x, ROW_H);
	ui_w_move (g_vol, ui.w - MARGIN - OPEN_W - MARGIN - VOL_W, y, VOL_W, ROW_H);
	ui_w_move (g_open, ui.w - MARGIN - OPEN_W, y, OPEN_W, ROW_H);
}
static long redraw (long, long)
{
	place ();
	ui_w_draw (0);
	draw_time (true);
	frame ();
	ui_update (0, view_h (), ui.w, BAR);
	return 0;
}
static void show_state ()				// le bouton et la glissiere suivent le lecteur
{
	bool on = g_player.playing ();
	if (on != g_wasOn) { g_wasOn = on; ui_w_set_text (g_play, (long) TR (on ? "Pause" : "Lire")); }
	if (clock_now () - g_dragged > 0.3 && g_song.length > 0)
	{
		long v = (long) (g_player.position () / g_song.length * STEPS);
		if (v > STEPS) v = STEPS;
		if (v != ui_w_get_value (g_pos)) ui_w_set_value (g_pos, v);
	}
	draw_time (false);
}

// ---- les commandes -----------------------------------------------------------------------------------------------------------
static void toggle ()
{
	if (g_song.format == F_NONE) return;
	if (!g_player.playing () && g_player.position () >= g_song.length) g_player.seek (0);
	g_player.play (!g_player.playing ());
	g_dirty = true;
}
static void seek (double s) { g_player.seek (s); g_dirty = true; }

static void open_song (const char *path)
{
	Song s;
	const char *e = load_song (path, s);
	if (e)
	{
		const char *b = strrchr (path, '/');
		ui_message ((long) (b ? b + 1 : path), (long) TR (e), UM_OK);
		redraw (0, 0);
		return;
	}
	g_song = std::move (s);
	g_player.open (g_song);
	ui_w_set_value (g_pos, 0);
	g_dirty = true;
}
static void choose ()
{
	char p[260] = "";
	bool on = g_player.playing ();
	if (on) g_player.play (false);
	char types[120];
	snprintf (types, sizeof types, "%s|*.mid;*.midi;*.kar;*.rmi;*.fms;*.kson", TR ("Morceaux"));
	ui_file_filter ((long) types);
	long ok = ui_file_open ((long) g_dir, (long) p, sizeof p);
	ui_file_filter (0);
	if (ok == 1)
	{
		snprintf (g_dir, sizeof g_dir, "%s", p);
		char *b = strrchr (g_dir, '/');
		if (b) b[1] = 0;
		open_song (p);
	}
	else if (on) g_player.play (true);
	redraw (0, 0);
}
static void command (long id)
{
	switch (id)
	{
	case M_OPEN: choose (); break;
	case M_EXAMPLE: open_song (EXAMPLE); break;
	case M_PLAY: toggle (); break;
	case M_START: seek (0); break;
	case M_BACK: seek (g_player.position () - 5); break;
	case M_FORWARD: seek (g_player.position () + 5); break;
	case M_THREADS: case M_BEADS: case M_ROUND: ui_w_set_value (g_view, id - M_THREADS); g_dirty = true; break;
	case M_ABOUT:
		ui_message ((long) "MusicMachine", (long) TR ("La musique en images : un point suit chaque voix d'un morceau MIDI, FM Song ou Koton."), UM_OK);
		redraw (0, 0);
		break;
	}
}

static bool handle (long t)				// faux : quitter
{
	if (t == WEV_CLOSE) return false;
	if (t == WEV_MENU) { command (ui_ev_field (&ui, EV_CODE)); return true; }
	int kind = (int) ui_ev_field (&ui, EV_KIND), key = (int) ui_ev_field (&ui, EV_CODE);
	int x = (int) ui_ev_field (&ui, EV_X), y = (int) ui_ev_field (&ui, EV_Y);
	long code = 0, taken = 0, w = uikit_w_event (&code, &taken);
	if (t == WEV_THEME) { redraw (0, 0); return true; }
	if (w == g_play && code == UN_ACTIVATE) toggle ();
	else if (w == g_open && code == UN_ACTIVATE) choose ();
	else if (w == g_view && code == UN_CHANGE) g_dirty = true;
	else if (w == g_vol && code == UN_CHANGE) g_player.volume ((int) ui_w_get_value (g_vol));
	else if (w == g_pos && code == UN_CHANGE) { g_dragged = clock_now (); seek ((double) ui_w_get_value (g_pos) / STEPS * g_song.length); }
	else if (t == WEV_MOUSE && kind == 1 && !taken && y >= 32 && y < view_h () && x >= 0) toggle ();	// (un clic dans l'image)
	else if (t == WEV_KEY && kind && !taken)
	{
		enum { HID_SPACE = 0x2C, HID_HOME = 0x4A };
		long id = ui_menu_key (0);
		if (id >= 0) command (id);
		else if (key == HID_SPACE) toggle ();
		else if (key == KEY_LEFT) command (M_BACK);
		else if (key == KEY_RIGHT) command (M_FORWARD);
		else if (key == HID_HOME) command (M_START);
	}
	return true;
}

int main (int argc, char **argv)
{
	if (!uikit_open (&ui)) return 1;
	audiokit_kit_open ();
	char dict[96];
	snprintf (dict, sizeof dict, APPDIR "lang-%s.txt", (const char *) ui_lang ());
	ui_tr_load ((long) dict);
	s_jet = (const unsigned *) ui_tokens ();
	long scr[4] = { 1280, 800, 0, 0 };
	ui_screen ((long) scr);
	long w = scr[0] - 120 < 1100 ? scr[0] - 120 : 1100, h = scr[1] - scr[2] - scr[3] - 90 < 660 ? scr[1] - scr[2] - scr[3] - 90 : 660;
	if (ui_window_ex (-1, -1, w, h, (long) "MusicMachine", WF_RESIZABLE | WF_GLYPH_LIGHT) <= 0) return 1;
	ui_min_size (780, 340);
	ui_on_resize ((long) redraw, 0);
	g_play = ui_pushbutton (0, 0, PLAY_W, ROW_H, (long) TR ("Lire"), UB_DEFAULT);
	g_view = ui_segmented (0, 0, VIEW_W, ROW_H, (long) TR ("Fils|Perles|Ronde"));
	g_pos = ui_slider (0, 0, 100, ROW_H, 0, STEPS, 0);
	g_vol = ui_slider (0, 0, VOL_W, ROW_H, 0, 100, 80);
	g_open = ui_pushbutton (0, 0, OPEN_W, ROW_H, (long) TR ("Ouvrir..."), 0);
	ui_w_tip (g_pos, (long) TR ("Position dans le morceau"));
	ui_w_tip (g_vol, (long) TR ("Volume"));
	ui_menu ((long) MENUS);
	g_player.start ();
	g_player.volume (80);
	redraw (0, 0);
	open_song (argc > 1 ? argv[1] : EXAMPLE);

	for (bool run = true; run; )
	{
		bool on = g_player.playing () && g_player.ready ();		// (le son se charge : l'image attend, sans se redessiner)
		if (on || g_dirty) frame ();
		if (g_player.ended ()) { g_player.seek (0); g_dirty = true; }
		show_state ();
		// en lecture, l'image suivante quand Elegant a pris celle-ci ; sinon on attend un evenement
		bool wait = on && ui_frame_request () != 0;
		double t0 = clock_now ();
		for (;;)
		{
			long t = ui_event (on ? 8 : 100);
			if (t == WEV_FRAME) break;
			if (t > 0 && !handle (t)) { run = false; break; }
			if (!t && !on) ui_w_idle ();
			if (!wait || clock_now () - t0 > 0.1) break;
		}
	}
	g_player.quit ();
	return 0;
}
