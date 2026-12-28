// state.h -- Korin Arcade : l'état de la partie à l'écran, partagé par game.cpp et panels.cpp.
#pragma once
#include "hall.h"
#include "world.h"
#include "../korinville/game.h"
#include "../korinville/ui.h"

namespace kv {

enum Mode { M_SELECT, M_BUILD, M_MOVE, M_SELL, M_FLOOR, M_WALL };
enum Panel { PN_NONE, PN_SHOP, PN_STAFF, PN_SNACK, PN_PRIZES, PN_STUDIO, PN_DILEMMA, PN_GAME, PN_MARKET, PN_EVENTS, PN_STAR, PN_STATS, PN_MEDALS, PN_MENU, PN_OPTIONS, PN_HELP, PN_WELCOME, PN_NEW, PN_DELETE,
	PN_LEVEL, PN_STARUP, PN_MEDAL, PN_DAY, PN_WEEK, PN_QUEST, PN_LOAN, PN_CITY, PN_RARE, PN_BUG, PN_EVENT, PN_ENERGY, PN_MONEY, PN_STOCK, PN_TELL };
enum Tab { TB_ARCADE, TB_SNACK, TB_PRIZE, TB_STAFF, TB_DECOR, TB_FLOOR, TB_WALL, TB_ROOM, TB_STOCK, NTABS };

struct Fly { std::string ico; v2 a, v; int hud; double t0; float up; int done; };
struct Pop { std::string s; v2 p; uint32_t col; double t; float size = 1; };
struct Toast { std::string s, ico; double t; };
struct Conf { v2 p, v; uint32_t col; float a, life, s; };
struct Wait { int panel, a, b; std::string s; };
struct Bub { int item; v2 p; float r; };
struct Options { int quality = 2, sound = 7, music = 5, ui = 1; };

struct Play {
	int screen = 0;			// 0 titre, 1 partie
	bool demo = true, photo = false;
	int slot = -1, speed = 1;	// 0 pause, 1, 3
	double t = 0; float dt = 0;
	Options o;
	v3 at, want; float half = 8, wantHalf = 8, yaw = PI / 4, shake = 0; int quarter = 0;
	float mpx = -1, mpy = -1, gx = 0, gz = 0; double pressT = 0;
	int hx = 0, hz = 0, hb = -1, hg = -1, swept = -1;	// la case, l'objet et le client (id) sous la souris
	bool overUi = false, uiPress = false, rclick = false, sweeping = false, longDone = false;
	int mode = M_SELECT, def = 0, rot = 0, skin = 0, held = -1, from = -1, style = 0;
	bool rotLock = false, moveOnce = false;
	float caps = 0;
	int panel = PN_NONE, arg = 0, arg2 = 0, sel = -1, selG = -1, tab = TB_ARCADE, slotSel = -1; std::string args;
	int genre = 0, theme = 0, touch = 0, diff = 1, sequel = -1;
	int cart[NGOODS] = {}, sup = 0; bool help = false;	// la commande en cours ; « Gilda m'aide » d'une nouvelle partie
	double panelT = 0, saveT = 0, enterT = 0, lastCorner = -99;
	std::vector<Wait> queue; std::vector<Bub> bubs;
	bool typing = false, enter = false; std::string input;
	std::vector<Fly> flies; std::vector<Pop> pops; std::vector<Toast> toasts; std::vector<Conf> conf;
	v2 hudPos[8]; double hudPop[8] = {};	// 0 argent, 1 pièces, 2 niveau, 3 réputation, 4 réserve
	float shown = 0; bool shownInit = false;
	Rng r;
	bool modal () const { return panel != PN_NONE && panel != PN_SHOP; }
	void open (int p), close ();
};
extern Play P;

struct SlotInfo { bool used = false, bad = false; std::string name; int level = 0, star = 0, day = 0, city = 0; double played = 0; };
SlotInfo slotInfo (int i);
std::string slotPath (int i);
void startNew (int slot, const std::string &name, int city = 0, int bonus = 0, bool help = false);
bool startLoad (int slot);
void toTitle (), applyQuality (), saveOptions (), askQuit (), askFull ();
void toast (const std::string &s, const std::string &ico), confetti (int n), fail ();
void setMode (int m), setBuild (int def, int from = -1), lookTo (v3 p, float half = 0);
v2 screenOf (v3 p);
void hud (), panels ();
void personPic (const char *model, int variant, float x, float y, float size);

}
