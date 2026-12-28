//
// Grimoire -- un moteur de jeu de rôle de table : une image projetée sur la table, un maître du jeu joué par un LLM qui parle,
// et les joueurs qui lui répondent à la voix. Le moteur garde l'état, les règles et les dés ; le MJ n'agit que par ses outils.
// Un jeu (histoire, cartes, règles, modèles) est un dossier ou une archive .grim, à part du moteur. docs/GRIMOIRE.md
//
//   grimoire [--game X] [--mod Y]…  un jeu, et des dossiers ou archives posés par-dessus (le dernier l'emporte)
//   --tools                         les outils appelés par le MJ et leurs réponses, sur la sortie
//   (et les options de la fenêtre : --full, --size LxH, --quality 0..3, --direct | --copy, --trace, --selftest [s])
//
// La fenêtre, le GPU, les entrées et la sortie du son sont ceux de Korinville ; s'y ajoutent le micro et la voix.
//
#include "../korinville/audio.h"
#include "voice.h"
namespace kv { void audioRenderMixed (short *out, int n, const AudioMood &m); }
#define APP_ID "grimoire"
#define APP_TITLE "Grimoire"
#define APP_PAK "font.bin"
#define APP_COLOR 0x231A2E
#define APP_MENU "MPartie\nI1\tSauver\tCtrl+S\nI2\tPlein écran\tF9\n"
#define audioRender audioRenderMixed
#define main windowMain
#include "../korinville/main.cpp"
#undef main
#undef audioRender
#include "../../lib/keyvault/keyvault.h"
#include "game.h"

void kv::audioRenderMixed (short *out, int n, const AudioMood &m)
{
	static float duck = 1;
	float want = gr::speech::level () > .01f ? .35f : 1;	// (la musique se retire sous la voix, et revient doucement)
	duck += (want - duck) * (want < duck ? .12f : .012f);
	AudioMood a = m;
	a.music *= duck;
	audioRender (out, n, a);
	gr::speech::mix (out, n, (float) gr::T.cfg.volume / 10);
}

static long g_mic = -1;
static bool micOpen () { if (!audiokit_kit_open ()) return false; g_mic = ak_rec_open (0); return g_mic >= 0; }
static int micRead (short *b, int frames) { long n = g_mic < 0 ? 0 : ak_rec_read (g_mic, (long) b, frames * 4L); return n > 0 ? (int) (n / 4) : 0; }
static void micClose () { if (g_mic >= 0) ak_rec_close (g_mic); g_mic = -1; }

// les clés d'API : lues dans le coffre à secrets ; celles écrites dans config.ini y sont rangées, et quittent le fichier
static bool vaultKeys (std::string &s)
{
	long st = kv_status ();
	if (st < 0) return false;
	static const char *const NAMES[2] = { "mistral_key", "claude_key" };
	std::string in = s, out;
	for (const char *n : NAMES) {
		std::string val;
		for (size_t p = 0; p < in.size ();) {
			size_t e = std::min (in.find ('\n', p), in.size ()), q = in.find ('=', p);
			std::string k = q < e ? in.substr (p, q - p) : "", v = q < e ? in.substr (q + 1, e - q - 1) : "";
			auto trim = [] (std::string &x) { while (!x.empty () && (unsigned char) x.back () <= ' ') x.pop_back (); while (!x.empty () && (unsigned char) x[0] <= ' ') x.erase (0, 1); };
			trim (k), trim (v), p = e + 1;
			if (k == n) val = v;
		}
		if (!val.empty ()) { if (kv_set (n, val.data (), (long) val.size ()) < 0) return false; }
		else if (st != KVS_NONE) {
			char b[512];
			long k = kv_get (n, b, sizeof b);
			if (k > 0 && k <= (long) sizeof b) val.assign (b, (size_t) k);
		}
		if (!val.empty ()) out += std::string (n) + " = " + val + "\n";
	}
	if (out.empty ()) return false;
	s = out;
	return true;
}

int main (int argc, char **argv)
{
	std::vector<char *> rest { argc > 0 ? argv[0] : (char *) "grimoire" };
	std::vector<std::string> mods;
	bool test = false;
	for (int i = 1; i < argc; i++) {
		std::string a = argv[i];
		if (a == "--game" && i + 1 < argc) gr::plat.games.insert (gr::plat.games.begin (), argv[++i]);
		else if (a == "--mod" && i + 1 < argc) mods.push_back (argv[++i]);
		else if (a == "--tools") gr::traceTools = true;
		else test |= a == "--selftest", rest.push_back (argv[i]);
	}
	gr::plat.mods = mods;
	gr::plat.micOpen = micOpen, gr::plat.micRead = micRead, gr::plat.micClose = micClose;
	gr::plat.focused = [] { return g_focus; };
	if (!test) gr::plat.keys = vaultKeys;
	gr::plat.lost = [] { return armgl_lost () != 0; };
	rest.push_back (nullptr);
	int r = windowMain ((int) rest.size () - 1, rest.data ());
	gr::T.leave (), gr::speech::stop (), gr::ear::stop (), micClose ();
	return r;
}
