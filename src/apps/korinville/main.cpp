//
// Korinville -- bâtir une ville, sur Korin OS : maisons, commerces, champs, usines, merveilles, un train, un bateau, des
// quêtes, cinquante niveaux. En 3D, vue de biais sans perspective (OpenGL ES 3 par GlKit).
//
//   korinville                      l'écran titre, trois parties (HOME:/korinville)
//   --full                          en plein écran
//   --size LxH                      la taille de la fenêtre
//   --flat                          l'interface seule, sans la vue 3D (essais sous un QEMU sans KVM)
//   --trace                         la durée de chaque image, sur la sortie
//   --quality 0..3                  la qualité de l'image (sinon celle des réglages)
//   --direct | --copy               l'image rendue dans la fenêtre par le GPU, ou relue puis copiée (voir present)
//   --selftest [s]                  des vérifications écrites sur la sortie, code 0 si tout passe ; s : reste ouvert s secondes
//
// Le jeu (game.cpp, city.cpp, life.cpp, panels.cpp), le rendu (gfx.cpp, ui.cpp) et le synthé (audio.cpp) ne connaissent
// pas Korin : ce fichier leur donne une fenêtre UIKit, un contexte GlKit, les entrées et une sortie AudioKit. Le même jeu
// tourne sur Linux, sans écran : tools/korinville/host.sh. docs/KORINVILLE.md.
//
// MIT License -- Copyright (c) 2026 Stéphane Wegener. Les modèles 3D partent de ceux de Kenney (CC0), voir credits.txt.
//
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <algorithm>
#include <string>
#include <vector>
#include <uikit.h>
#include <audiokit_abi.h>
#include <armgl.h>
#include <GLES3/gl3.h>
#include "audio.h"
#include "game.h"

// (Korin Arcade inclut ce fichier avec ses propres noms : src/apps/korinarcade/main.cpp)
#ifndef APP_ID
#define APP_ID "korinville"
#define APP_TITLE "Korinville"
#define APP_PAK "city.pak"
#define APP_COLOR 0x2B4C7E
#define APP_MENU "MVille\nI1\tSauver\tCtrl+S\nI2\tPlein écran\tF9\n-\nI3\tComment jouer\tF1\n"
#endif

#define TR(s) ((const char *) ui_tr ((long) (s)))

namespace {

struct ui_vars ui;
void *g_ctx, *g_surf;
int g_capW, g_capH;		// la taille de la surface : l'écran ; la vue en prend le coin
int g_mode;
bool g_direct, g_full, g_focus = true;
long g_winMain;
std::vector<uint32_t> g_px;

double nowS () { struct timespec t; clock_gettime (CLOCK_MONOTONIC, &t); return (double) t.tv_sec + (double) t.tv_nsec / 1e9; }

// --- le son : un thread rend des blocs et les écrit ; le jeu lui laisse les effets à jouer et l'ambiance --------------

pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
pthread_t g_thread;
volatile bool g_stop;
bool g_snd;
long g_out = -1;
kv::AudioMood g_mood;
std::vector<std::string> g_sfx;

void *soundLoop (void *)
{
	static int16_t buf[256 * 2];
	std::vector<std::string> q;
	while (!g_stop) {
		pthread_mutex_lock (&g_mu);
		kv::AudioMood m = g_mood;
		q.swap (g_sfx);
		pthread_mutex_unlock (&g_mu);
		for (auto &s : q) kv::audioPlay (s.c_str ());
		q.clear ();
		kv::audioRender (buf, 256, m);
		if (ak_write_all (g_out, (long) buf, sizeof buf) < 0) break;
	}
	return nullptr;
}

bool soundStart ()
{
	if (!audiokit_kit_open ()) return false;
	g_out = ak_open (44100, 2, 16, 0);
	if (g_out < 0) return false;
	ak_latency (g_out, 8192);	// (≈ 46 ms d'avance)
	kv::audioInit ((unsigned) time (nullptr));
	g_snd = pthread_create (&g_thread, nullptr, soundLoop, nullptr) == 0;
	if (!g_snd) ak_close (g_out);
	return g_snd;
}

void soundStop ()
{
	if (!g_snd) return;
	g_stop = true;
	pthread_join (g_thread, nullptr);
	ak_close (g_out);
	g_snd = false;
}

void soundFrame ()
{
	kv::GameMood m = kv::gameMood ();
	std::vector<std::string> &s = kv::gameSounds ();
	pthread_mutex_lock (&g_mu);
	g_mood.night = m.night, g_mood.busy = m.busy, g_mood.sea = m.sea;
	g_mood.sfx = (float) m.sound / 10, g_mood.music = g_focus ? (float) m.music / 10 : 0;	// (en arrière-plan : sans musique)
	if (g_snd && g_sfx.size () < 24) g_sfx.insert (g_sfx.end (), s.begin (), s.end ());
	pthread_mutex_unlock (&g_mu);
	s.clear ();
}

// --- la fenêtre -------------------------------------------------------------------------------------------------------

int viewW () { return std::clamp ((int) ui.w, 1, g_capW); }
int viewH () { return std::clamp ((int) ui.h, 1, g_capH); }

void place ()
{
	if (g_direct) armgl_window_zone (g_surf, ui.win, 0, 0, viewW (), viewH ());
	kv::gameCaps (g_full ? 0 : FRAME_CAP_W + 6);
}
long onResize (long, long) { place (); return 0; }

void fullscreen (bool on)
{
	if (on == g_full) return;
	if (on) {
		long scr[4] = { 1920, 1080, 0, 0 };
		ui_screen ((long) scr);
		if (ui_window_ex (0, 0, scr[0], scr[1], (long) APP_TITLE, WF_FRAMELESS | WF_TOP) <= 0) return;
	} else {
		if (g_direct) armgl_window_zone (g_surf, g_winMain, 0, 0, 16, 16);	// (la surface quitte la fenêtre avant sa fin)
		ui_window_close (0);
		ui_window_use (g_winMain);
	}
	g_full = on;
	place ();
}

// Deux façons de montrer l'image. Directe : armgl_window, le GPU rend dans la fenêtre (le Pi, comme les émulateurs).
// Copiée : une surface hors écran relue par glReadPixels, comme TerraCube et Cosmo Zoom (le PC : c'est la façon éprouvée
// sur son GPU Intel, et la seule quand le processeur rend).
void present (int w, int h)
{
	if (g_direct) {
		armgl_swap (g_surf);
		return;
	}
	g_px.resize ((size_t) w * (size_t) h);
	glPixelStorei (GL_PACK_ALIGNMENT, 4);
	glReadPixels (0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, g_px.data ());
	int cw = std::min (w, (int) ui.w), ch = std::min (h, (int) ui.h);
	uint32_t *surf = (uint32_t *) ui.surf;
	for (int y = 0; y < ch; y++) {
		const uint32_t *s = &g_px[(size_t) (h - 1 - y) * (size_t) w];	// (GL : la ligne du bas d'abord, R en tête)
		uint32_t *d = surf + (size_t) y * (size_t) ui.w;
		for (int x = 0; x < cw; x++) { uint32_t v = s[x]; d[x] = (v & 0xFF) << 16 | (v & 0xFF00) | (v >> 16 & 0xFF); }
	}
	ui_update_all ();
}

int mapKey (int c)
{
	switch (c) {
	case KEY_ENTER: case 0x58: return kv::K_ENTER;
	case KEY_ESC: return kv::K_ESC;
	case KEY_BACKSPACE: return kv::K_BACK;
	case KEY_TAB: return kv::K_TAB;
	case KEY_DELETE: return kv::K_DEL;
	case KEY_LEFT: return kv::K_LEFT;
	case KEY_RIGHT: return kv::K_RIGHT;
	case KEY_UP: return kv::K_UP;
	case KEY_DOWN: return kv::K_DOWN;
	case 0x3A: return kv::K_F1;
	case 0x42: return kv::K_F9;
	case 0x44: return kv::K_F11;
	default: return 300 + c;	// (les lettres comptent par leur caractère)
	}
}

const char *MENU = APP_MENU;

// -> faux : fermer. Un appui ou un relâché termine le tour : UIKit peut donner les deux d'affilée (un clic retenu en haut de
// la fenêtre), et le jeu veut voir chacun dans une image. Un appui là où la souris n'était pas (un écran tactile) attend une
// image de plus : le jeu sait alors ce qui est dessous.
int g_mx, g_my;		// la dernière place de la souris
bool events ()
{
	static unsigned last;
	static int late = -1;
	int seenX = g_mx, seenY = g_my;	// (sa place dans la dernière image)
	auto buttons = [] (unsigned b) {
		unsigned ch = b ^ last;
		last = b;
		for (int i = 0; i < 2; i++) if (ch >> i & 1) kv::gameButton (i, b >> i & 1);
		return ch != 0;
	};
	if (late >= 0) {
		buttons ((unsigned) late), late = -1;
		return true;
	}
	for (long t; (t = ui_event (0)) != 0;) {
		if (t == WEV_CLOSE) return false;
		if (t == WEV_MENU) {
			long id = (long) ui_ev_field (&ui, EV_CODE);
			if (id == 1) kv::gameSave ();
			if (id == 2) kv::gameKey (kv::K_F9, 0, true), kv::gameKey (kv::K_F9, 0, false);
			if (id == 3) kv::gameKey (kv::K_F1, 0, true), kv::gameKey (kv::K_F1, 0, false);
		} else if (t == WEV_RESIZE) {
			long code = 0, taken = 0;
			uikit_w_event (&code, &taken);
			place ();
		} else if (t == WEV_FOCUS) g_focus = ui_ev_field (&ui, EV_KIND) != 0;
		else if (t == WEV_KEY) {
			int c = (int) ui_ev_field (&ui, EV_CODE) & 255, mods = (int) ui_ev_field (&ui, EV_MODS);
			bool d = ui_ev_field (&ui, EV_KIND) != 0;
			if (d && (mods & UI_MOD_CTRL)) { if (c == 0x16) kv::gameSave (); continue; }
			kv::gameKey (mapKey (c), (unsigned) ui_ev_field (&ui, EV_CHAR), d);
		} else if (t == WEV_WHEEL) kv::gameWheel ((float) (int) ui_ev_field (&ui, EV_Y));
		else if (t == WEV_MOUSE) {
			int kind = (int) ui_ev_field (&ui, EV_KIND);
			if (kind == WEV_M_REL) continue;
			int x = (int) ui_ev_field (&ui, EV_X), y = (int) ui_ev_field (&ui, EV_Y);
			bool moved = abs (x - seenX) + abs (y - seenY) > 4;
			kv::gameMouse ((float) x, (float) y), g_mx = x, g_my = y;
			unsigned b = (unsigned) ui_ev_field (&ui, EV_CODE) & 3;
			if (b & ~last && moved) { late = (int) b; return true; }
			if (buttons (b)) return true;
		}
	}
	return true;
}

} // namespace

int main (int argc, char **argv)
{
	double selfSecs = -1;
	bool full = false;
	bool trace = false, flat = false;
	int direct = -1, quality = -1, sw = 1280, sh = 760;
	for (int i = 1; i < argc; i++) {
		std::string a = argv[i];
		if (a == "--selftest") selfSecs = i + 1 < argc && argv[i + 1][0] >= '0' && argv[i + 1][0] <= '9' ? atof (argv[++i]) : 0;
		else if (a == "--full") full = true;
		else if (a == "--direct") direct = 1;
		else if (a == "--copy") direct = 0;
		else if (a == "--trace") trace = true;
		else if (a == "--flat") flat = true;
		else if (a == "--size" && i + 1 < argc) sscanf (argv[++i], "%dx%d", &sw, &sh);
		else if (a == "--quality" && i + 1 < argc) quality = atoi (argv[++i]);
		else return fprintf (stderr, "usage : " APP_ID " [--full] [--size LxH] [--quality 0..3] [--direct | --copy] [--selftest [s]] [--trace] [--flat]\n"), 2;
	}
	if (!uikit_open (&ui)) return 1;
	g_mode = armgl_init (0);
	if (g_mode == ARMGL_NONE) {
		if (selfSecs < 0) ui_message ((long) APP_TITLE, (long) TR (APP_TITLE " demande OpenGL ES 3 (GlKit) : pas de GPU ni de rendu par le processeur ici."), UM_OK);
		else puts (APP_ID " : pas de GL");
		return 1;
	}
	long scr[4] = { 1920, 1080, 0, 0 };
	ui_screen ((long) scr);
	long w = std::min<long> (std::max (sw, 640), scr[0] - 60), h = std::min<long> (std::max (sh, 400), scr[1] - 110);
	g_winMain = ui_window_ex (-1, -1, w, h, (long) APP_TITLE, WF_RESIZABLE | WF_GLYPH_LIGHT);
	if (g_winMain <= 0) return 1;
	ui_min_size (640, 400);
	ui_on_resize ((long) onResize, 0);
	ui_menu ((long) MENU);
	{	// (la compilation des shaders prend un moment, la première fois : une fenêtre à la couleur du jeu)
		const char *t = APP_TITLE;
		ui_fill (0, 0, ui.w, ui.h, APP_COLOR);
		ui_text ((long) t, ((long) ui.w - ui_text_width ((long) t, 40, (long) ui.font_b)) / 2, (long) ui.h / 2, 0xFFFFFF, 40, (long) ui.font_b, 0);
		ui_update_all ();
	}
	g_ctx = armgl_context (3, 0, nullptr);
	g_capW = (int) std::max (scr[0], w), g_capH = (int) std::max (scr[1], h);
#ifdef __aarch64__
	g_direct = direct != 0 && g_mode == ARMGL_GPU;
#else
	g_direct = direct == 1 && g_mode == ARMGL_GPU;
#endif
	if (g_ctx && g_direct && !(g_surf = armgl_window (ui.win, 0, 0, g_capW, g_capH))) g_direct = false;
	if (g_ctx && !g_surf) g_surf = armgl_surface (g_capW, g_capH);
	if (!g_ctx || !g_surf || !armgl_make_current (g_ctx, g_surf)) {
		ui_message ((long) APP_TITLE, (long) TR ("Pas de surface OpenGL pour la fenêtre."), UM_OK);
		return 1;
	}
	kv::GameHost host;
	std::string dir = argc > 0 && strrchr (argv[0], '/') ? std::string (argv[0], (size_t) (strrchr (argv[0], '/') - argv[0])) : "";
	struct stat st;		// (data/ est posé à la racine de l'app)
	host.data = !dir.empty () && stat ((dir + "/" APP_PAK).c_str (), &st) == 0 ? dir : "/apps/" APP_ID ".app";
	host.saves = selfSecs >= 0 ? "/tmp/" APP_ID : "HOME:/" APP_ID;
	host.lang = ui_lang () ? (const char *) ui_lang () : "fr";	// (son dictionnaire : data/lang ; celui du système n'a que le menu)
	host.soft = g_mode == ARMGL_SOFT;
	host.quality = quality;
	host.flat = flat;
#ifdef __aarch64__
	host.modest = true;
#endif
	host.unixTime = (double) time (nullptr);
	std::string err;
	if (!kv::gameInit (host, err)) {
		fprintf (stderr, APP_ID " : %s\n", err.c_str ());
		if (selfSecs < 0) ui_message ((long) APP_TITLE, (long) err.c_str (), UM_OK);
		return 1;
	}
	printf (APP_ID " : %s, %s, image %s\n", g_mode == ARMGL_GPU ? "GPU" : "processeur", (const char *) glGetString (GL_RENDERER), g_direct ? "directe" : "copiée");
	fflush (stdout);
	place ();
	int bad = 0;
	if (selfSecs >= 0) {
		std::string rep;
		bad = kv::gameSelftest (rep);
		printf ("%s" APP_ID " : %d échec(s)\n", rep.c_str (), bad);
		fflush (stdout);
	}
	if (!soundStart ()) fprintf (stderr, APP_ID " : pas de son (AudioKit ou sa sortie absents)\n");
	if (full) fullscreen (true);
	double t0 = nowS (), fpsT = t0;
	long frames = 0;
	bool lost = false;
	while (events ()) {
		double t = nowS ();
		bool on;
		if (kv::gameFullscreen (on)) fullscreen (on);
		int vw = viewW (), vh = viewH ();
		kv::gameFrame (vw, vh, t - t0, 0);
		double t1 = nowS ();
		present (vw, vh);
		if (trace) printf ("%7.2f s : jeu %.2f, copie %.2f ; souris %d,%d\n", t - t0, t1 - t, nowS () - t1, g_mx, g_my), fflush (stdout);
		soundFrame ();
		if (kv::gameQuit ()) break;
		if (armgl_lost () && !lost) lost = true, fprintf (stderr, APP_ID " : une image refusée ou le GPU perdu\n");
		frames++;
		if (selfSecs >= 0 && t - fpsT > 5) printf ("%.1f images par seconde\n", (double) frames / (t - fpsT)), fflush (stdout), frames = 0, fpsT = t;
		if (selfSecs >= 0 && t - t0 > selfSecs) break;
		double spent = nowS () - t, want = g_focus ? 0.0162 : 0.066;	// (au plus 60 images par seconde ; 15 en arrière-plan)
		if (spent < want) usleep ((useconds_t) ((want - spent) * 1e6));
	}
	kv::gameSave ();
	soundStop ();
	return bad ? 1 : 0;
}
