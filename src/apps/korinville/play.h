// play.h -- Korinville : l'état de la partie à l'écran, partagé par game.cpp et panels.cpp.
#pragma once
#include "city.h"
#include "game.h"
#include "life.h"
#include "ui.h"

namespace kv {

enum Mode { M_SELECT, M_BUILD, M_ROAD, M_MOVE, M_SELL, M_LAND, M_PLANT };
enum Panel { PN_NONE, PN_SHOP, PN_CROPS, PN_TRAIN, PN_SHIP, PN_ORDERS, PN_QUEST, PN_ALBUM, PN_MEDALS, PN_STATS, PN_MENU, PN_HELP, PN_LEVEL, PN_MEDAL, PN_RANK, PN_DAILY,
	PN_ENERGY, PN_CONFIRM, PN_WELCOME, PN_NEW, PN_OPTIONS, PN_DELETE, PN_SHOPMAT };

struct Fly { const char *ico; v2 a, v; int hud; double t0; float up; int done; };
struct Pop { std::string s; v2 p; uint32_t col; double t; float size = 1; };
struct Toast { std::string s; const char *ico; double t; };
struct Conf { v2 p, v; uint32_t col; float a, life, s; };
struct Wait { int panel, a, b; };
struct Options { int quality = 2, sound = 7, music = 5, ui = 1, day = 0; };

struct Play {
	int screen = 0;			// 0 titre, 1 partie
	bool demo = true, paused = false, photo = false;
	int slot = -1;
	double t = 0; float dt = 0;
	Options o;
	// caméra
	v3 at { 33, 0, 36 }, want { 33, 0, 36 };
	float half = 8, wantHalf = 8, yaw = PI / 4, shake = 0;
	int quarter = 0;
	// souris
	float mpx = -1, mpy = -1, gx = 0, gz = 0;
	double pressT = 0;
	int hx = 0, hz = 0, hb = -1;
	bool hwild = false, overUi = false, uiPress = false, rclick = false, sweeping = false, longDone = false;
	int swept = -1;
	// outils
	int mode = M_SELECT, def = 0, rot = 0, variant = 0, held = -1, crop = 0, rx = 0, rz = 0, toolCost = 0, toolWild = 0;
	float caps = 0;		// (gameCaps)
	bool rotLock = false, roadOn = false, moveOnce = false, ghostRoad = true;
	// panneaux
	int panel = PN_NONE, arg = 0, arg2 = 0, sel = -1, tab = HOUSE, confirm = -1;
	double panelT = 0, saveT = 0, newQuest = 0, enterT = 0;
	std::vector<Wait> queue;
	bool typing = false, enter = false;
	std::string input;
	// effets
	std::vector<Fly> flies; std::vector<Pop> pops; std::vector<Toast> toasts; std::vector<Conf> conf;
	v2 hudPos[12]; double hudPop[12] = {};
	float shown[4] = {}; bool shownInit = false;
	Rng r;
	bool modal () const;
	void open (int p);
	void close ();
};
extern Play P;
extern City C;

struct SlotInfo { bool used = false, bad = false; std::string name; int level = 0, pop = 0, rank = 0; double played = 0; };
SlotInfo slotInfo (int i);
std::string slotPath (int i);
void startNew (int slot, const std::string &name);
bool startLoad (int slot);
void toTitle ();
void applyQuality ();
void saveOptions ();
void askQuit ();
void askFull ();
void sfx (const char *n);
void toast (const std::string &s, const char *ico);
void confetti (int n);
void setMode (int m);
void setBuild (int def);
void lookTo (v3 p, float half = 0);
float buildingTop (const Bld &q);
void hud ();
void panels ();

}
