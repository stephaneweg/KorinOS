// app.cpp -- la fenêtre (UIKit), le contexte GL (GlKit), la boucle d'images et les événements.
// Le GPU rend hors écran (une surface d'armgl), l'image finie est relue puis recopiée d'un coup dans la fenêtre,
// comme TerraCube : pas de scintillement. Sans fenêtre (argument headless), on rend des images à pas fixe et on
// enregistre une capture (shot=chemin.png, frames=N), comme les captures du jeu Godot.
#include "app/app.h"
#include <armgl.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <sys/stat.h>
#include <unistd.h>
#include <uikit.h>
#include "app/main_scene.h"
#include "audio/sfx.h"
#include "core/game.h"
#include "core/save_io.h"
#include "gfx/renderer.h"
#include "ui/hud.h"
#include "ui/ui.h"

void load_all_consts ();

namespace App {

static struct ui_vars ui;
static void *s_ctx, *s_surf;
static int s_cap_w, s_cap_h;
static RenderTarget s_out;
static MainScene *s_main;
static bool s_quit;
static double s_last_click_t;
static Vec2 s_last_click_p;
static std::vector<uint32_t> s_frame;
static bool s_reload, s_fullscreen;

void request_reload () { s_reload = true; }
void request_quit () { s_quit = true; }
bool fullscreen_available () { return true; }
bool is_fullscreen () { return s_fullscreen; }
void toggle_fullscreen ()
{
	s_fullscreen = !s_fullscreen;
	ui_maximize ();
}

static double now_s ()
{
	struct timespec t;
	clock_gettime (CLOCK_MONOTONIC, &t);
	return t.tv_sec + t.tv_nsec / 1e9;
}

static bool dir_exists (const std::string &p)
{
	struct stat st;
	return stat (p.c_str (), &st) == 0 && S_ISDIR (st.st_mode);
}

// les ressources : à côté du programme installé, sinon le projet Godot et les conversions du port
static void find_resources (const char *argv0)
{
	std::string exe = argv0 ? argv0 : "";
	std::string dir = exe.find ('/') != std::string::npos ? exe.substr (0, exe.find_last_of ('/')) : ".";
	const char *home = getenv ("HOME");
	std::string h = home ? home : "/home";
	// l'app installée (game/ à côté de main), puis le projet (build/main, game/ à la racine), puis le projet Godot
	std::string game = dir + "/game", conv = game;
	if (!dir_exists (game)) game = conv = dir + "/../game";
	if (!dir_exists (game))
	{
		game = h + "/projects/SpaceGame/game";
		conv = h + "/projects/novacolonies/build";
	}
	set_res_roots (game, conv);
	I18n::set_locale_dir (game + "/locale");
}

// une image complète : logique, rendu 3D, interface ; dans s_out
static void frame (float dt, int w, int h)
{
	G.process (dt);
	Tweens::update (dt);
	static float t = 0;
	t += dt;
	s_main->view_w = w;
	s_main->view_h = h;
	if (s_main->hud) s_main->hud->process (dt);
	s_main->process (dt);
	scene_update (*s_main->scene, dt, t);
	Sfx::process (dt);
	s_out.ensure (w, h, false, false);
	std::vector<ProjectedLabel> labels;
	UI::begin_frame (w, h);
	if (s_main->hud) s_main->hud->prepare (w, h);
	Renderer::render (*s_main->scene, s_main->camera_rig.camera, s_main->env, s_out, t, &labels);
	glBindFramebuffer (GL_FRAMEBUFFER, s_out.fbo);
	glViewport (0, 0, w, h);
	UI::draw_labels (labels);
	if (s_main->hud) s_main->hud->draw (w, h);
	UI::end_frame ();
}

static void read_frame (int w, int h, std::vector<uint32_t> &px)
{
	std::vector<uint8_t> raw ((size_t) w * h * 4);
	glBindFramebuffer (GL_FRAMEBUFFER, s_out.fbo);
	glPixelStorei (GL_PACK_ALIGNMENT, 4);
	glReadPixels (0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, raw.data ());
	px.resize ((size_t) w * h);
	for (int y = 0; y < h; y++)
	{
		const uint8_t *s = &raw[(size_t) (h - 1 - y) * w * 4];
		uint32_t *d = &px[(size_t) y * w];
		for (int x = 0; x < w; x++, s += 4) d[x] = (uint32_t) s[0] << 16 | (uint32_t) s[1] << 8 | s[2];
	}
}

static bool save_shot (const std::string &path, int w, int h)
{
	std::vector<uint32_t> px;
	read_frame (w, h, px);
	Image img;
	img.w = w;
	img.h = h;
	img.px.resize ((size_t) w * h * 4);
	for (size_t i = 0; i < px.size (); i++)
	{
		img.px[i * 4] = (px[i] >> 16) & 255;
		img.px[i * 4 + 1] = (px[i] >> 8) & 255;
		img.px[i * 4 + 2] = px[i] & 255;
		img.px[i * 4 + 3] = 255;
	}
	bool ok = img.save_png (path);
	printf ("Capture : %s%s\n", path.c_str (), ok ? "" : " (échec)");
	return ok;
}

static bool gl_start (int w, int h)
{
	if (armgl_init (0) == ARMGL_NONE)
	{
		fprintf (stderr, "novacolonies : pas d'OpenGL ES (GlKit)\n");
		return false;
	}
	s_ctx = armgl_context (3, 0, nullptr);
	s_cap_w = w;
	s_cap_h = h;
	s_surf = armgl_surface (w, h);
	if (!s_ctx || !s_surf || !armgl_make_current (s_ctx, s_surf))
	{
		fprintf (stderr, "novacolonies : pas de surface OpenGL\n");
		return false;
	}
	if (!Renderer::init ()) return false;
	printf ("novacolonies : rendu par %s\n", Renderer::gpu_name ());
	fflush (stdout);
	return true;
}

static void start_game (int argc, char **argv)
{
	load_all_consts ();
	G.ready (argc, argv);
	UI::init ();
	s_main = new MainScene ();
	s_main->ready ();
}

// ---------------------------------------------------------------- sans fenêtre (captures)

static int run_headless (int argc, char **argv)
{
	int w = atoi (G.arg ("width", "1600").c_str ()), h = atoi (G.arg ("height", "900").c_str ());
	if (!gl_start (w, h)) return 1;
	start_game (argc, argv);
	int frames = atoi (G.arg ("frames", "90").c_str ());
	std::string shot = G.arg ("shot", "/tmp/novacolonies.png");
	for (int i = 0; i < frames; i++) frame (1.0f / 60.0f, w, h);
	save_shot (shot, w, h);
	G.save ();
	return 0;
}

// ---------------------------------------------------------------- avec fenêtre

static int mods_of (long m) { return (int) m; }

static void handle_event (long t)
{
	if (t == WEV_CLOSE)
	{
		s_quit = true;
		return;
	}
	if (t == WEV_RESIZE)
	{
		long code = 0, taken = 0;
		uikit_w_event (&code, &taken);
		return;
	}
	if (t == WEV_FOCUS)
	{
		if (ui_ev_field (&ui, EV_KIND) == 0)
		{
			Input::release_all ();
			G.save ();
		}
		return;
	}
	Hud *hud = s_main->hud;
	InputEvent e;
	long mods = ui_ev_field (&ui, EV_MODS);
	e.shift = (mods & UI_MOD_SHIFT) != 0;
	e.ctrl = (mods & UI_MOD_CTRL) != 0;
	e.alt = (mods & UI_MOD_ALT) != 0;
	(void) mods_of;
	if (t == WEV_KEY)
	{
		int code = (int) ui_ev_field (&ui, EV_CODE) & 255;
		bool down = ui_ev_field (&ui, EV_KIND) == 1;
		e.echo = down && Input::key (code);
		Input::set_key (code, down);
		e.type = InputEvent::KEY;
		e.key = code;
		e.pressed = down;
		e.ch = (unsigned) ui_ev_field (&ui, EV_CHAR);
		if (down && code == Key::F11)
		{
			toggle_fullscreen ();
			s_main->hud->refresh_menu ();
			return;
		}
		if (!hud || !hud->input (e)) s_main->unhandled_input (e);
		return;
	}
	if (t == WEV_WHEEL)
	{
		long steps = (long) (int) ui_ev_field (&ui, EV_Y);
		e.type = InputEvent::MOUSE_BUTTON;
		e.pressed = true;
		e.pos = Input::mouse ();
		e.button = steps > 0 ? MB_WHEEL_UP : MB_WHEEL_DOWN;
		for (long i = 0; i < std::labs (steps); i++)
			if (!hud || !hud->input (e)) s_main->unhandled_input (e);
		return;
	}
	if (t == WEV_MOUSE)
	{
		long kind = ui_ev_field (&ui, EV_KIND);
		Vec2 p ((float) (int) ui_ev_field (&ui, EV_X), (float) (int) ui_ev_field (&ui, EV_Y));
		int b = (int) ui_ev_field (&ui, EV_CODE) & 7;
		Vec2 prev = Input::mouse ();
		int prev_b = Input::buttons ();
		Input::set_mouse (p);
		Input::set_buttons (b);
		e.pos = p;
		e.buttons = b;
		if (kind == 0)
		{
			e.type = InputEvent::MOUSE_MOTION;
			e.relative = p - prev;
			s_main->over_ui = hud && hud->hovered (p);
			if (!hud || !hud->input (e)) s_main->unhandled_input (e);
			return;
		}
		// appui ou relâche : les boutons qui changent
		int changed = b ^ prev_b;
		if (changed == 0) changed = kind == 1 ? (b ? b : 1) : (prev_b ? prev_b : 1);
		for (int bit = 0; bit < 3; bit++)
		{
			if (!(changed & (1 << bit))) continue;
			e.type = InputEvent::MOUSE_BUTTON;
			e.button = bit == 0 ? MB_LEFT : bit == 1 ? MB_RIGHT : MB_MIDDLE;
			e.pressed = kind == 1;
			if (e.pressed && e.button == MB_LEFT)
			{
				double tnow = now_s ();
				e.double_click = tnow - s_last_click_t < 0.4 && p.distance_to (s_last_click_p) < 6;
				s_last_click_t = e.double_click ? 0 : tnow;
				s_last_click_p = p;
			}
			if (!hud || !hud->input (e)) s_main->unhandled_input (e);
		}
	}
}

static void present (int w, int h)
{
	if (ui.w < 1 || ui.h < 1) return;
	read_frame (w, h, s_frame);
	int cw = std::min (w, (int) ui.w), ch = std::min (h, (int) ui.h);
	for (int y = 0; y < ch; y++) memcpy (ui.surf + (size_t) y * ui.w, &s_frame[(size_t) y * w], (size_t) cw * 4);
	ui_update_all ();
}

static int run_window (int argc, char **argv)
{
	if (!uikit_open (&ui)) return 1;
	long scr[4] = { 1920, 1080, 0, 0 };
	ui_screen ((long) scr);
	long sw = std::min (1600L, scr[0] - 40), sh = std::min (900L, scr[1] - 80);
	if (ui_window_ex (-1, -1, sw, sh, (long) "Nova Colonies", WF_RESIZABLE | WF_GLYPH_LIGHT) <= 0) return 1;
	ui_min_size (760, 520);
	if (!gl_start ((int) std::max (scr[0], sw), (int) std::max (scr[1], sh)))
	{
		ui_message ((long) "Nova Colonies", (long) "Nova Colonies demande OpenGL ES 3 (GlKit).", 0);
		return 1;
	}
	start_game (argc, argv);
	if (!Sfx::start ()) fprintf (stderr, "novacolonies : pas de son (AudioKit absent ou sans sortie)\n");
	double last = now_s (), last_save_check = last;
	while (!s_quit)
	{
		long t;
		while ((t = ui_event (0)) > 0)
		{
			handle_event (t);
			if (s_quit) break;
		}
		if (s_quit) break;
		if (s_reload)
		{
			// comme reload_current_scene : interface et scène reconstruites, la partie (G) est gardée
			s_reload = false;
			UIRoot::root ().clear_children ();
			Tweens::clear ();
			delete s_main->hud;
			delete s_main;
			s_main = new MainScene ();
			s_main->ready ();
		}
		double now = now_s ();
		float dt = (float) std::min (0.1, now - last);
		last = now;
		int w = std::min ((int) ui.w, s_cap_w), h = std::min ((int) ui.h, s_cap_h);
		if (w > 8 && h > 8)
		{
			frame (dt, w, h);
			present (w, h);
		}
		if (armgl_lost ()) fprintf (stderr, "novacolonies : GPU perdu\n");
		(void) last_save_check;
		// cadence de l'écran ; au plus 60 images par seconde
		double spent = now_s () - now;
		if (spent < 0.016) usleep ((useconds_t) ((0.016 - spent) * 1e6));
	}
	G.quit ();
	Sfx::stop ();
	return 0;
}

int run (int argc, char **argv)
{
	find_resources (argv[0]);
	// (les arguments sont lus une première fois pour savoir s'il y a une fenêtre)
	bool headless = false;
	for (int i = 1; i < argc; i++)
		if (!strcmp (argv[i], "headless") || !strncmp (argv[i], "shot=", 5)) headless = true;
	if (headless)
	{
		for (int i = 1; i < argc; i++)
		{
			std::string a = argv[i];
			size_t e = a.find ('=');
			G.args[e == std::string::npos ? a : a.substr (0, e)] = e == std::string::npos ? "1" : a.substr (e + 1);
		}
		return run_headless (argc, argv);
	}
	return run_window (argc, argv);
}
}
