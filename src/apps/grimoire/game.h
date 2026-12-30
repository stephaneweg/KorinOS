// game.h -- Grimoire : la table (game.cpp).
#pragma once
#include "../korinville/game.h"
#include "master.h"
#include "plat.h"
#include "stage.h"

namespace gr {

struct Table {
	enum Screen { TITLE, PLAY } screen = TITLE;
	enum Phase { IDLE, REC, HEAR, MJ } phase = IDLE;	// attendre, enregistrer, transcrire, le tour du MJ (il pense, il parle, ça bouge)
	enum Act { NONE, NEW, RESUME, HOME, GAME } act = NONE;
	size_t actArg = 0;
	kv::GameHost host;
	Config cfg;
	std::unique_ptr<Files> files;
	std::unique_ptr<World> world;
	std::unique_ptr<Master> master;
	Stage stage;
	std::string id, save, notice, error, log;
	std::vector<std::string> gameList, heroes, picked;
	bool hasSave = false, menu = false, calib = false, quit = false, wantFull = false, full = false, vault = false, held = false, failed = false, hurry = false, gpuLost = false, nudged = false;
	int sample = 0;			// l'essai d'une voix
	bool bags = false;		// les sacs affichés (I)
	std::string served;		// le modèle déjà écrit dans le journal
	int active = 1;
	struct Typing { bool on = false; std::string text; } typing;
	bool mic = false, micTried = false;
	std::vector<short> rec;
	float recT = 0, recPeak = 0, now = 0, asked = 0, firstSound = -1, mx = 0, my = 0;
	double last = 0;

	bool open (const std::vector<std::string> &paths, std::string &err);
	bool begin (bool resume, std::string &err);
	void nextVoice ();		// une autre voix pour le MJ, et un essai
	const char *voiceName () const;
	std::vector<std::string> brains () const;	// les MJ possibles sur cette machine
	void backdrop (), leave (), store (), storeConfig (), account (), journal (const std::string &l);
	void tell (const std::string &what), says (int player, const std::string &text), ballot (int player, int voice, const std::string &words), pass (), walk (int x, int y);
	bool nudge ();
	bool canTalk () const;
	void startRec (), stopRec (bool send), listen (float dt);
	void update (float dt), frame (int w, int h, double t, int fbo), key (int k, unsigned ch, bool down), go (const char *dir), toggle (size_t i);
	void slot (float x, float y, float size, const World::Slot *s, int look, float pop = 1);	// une case de sac ; look : 0 sac, 1 en main, 2 quête, 3 en trop
	void cards (), overlay (), hud (), title (), pattern (), glClearFbo (int fbo, int w, int h);
};
extern Table T;
int selftest (Table &t, std::string &report);	// tests.cpp

}
