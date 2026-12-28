// state.h -- Donjon SARL : l'état de la partie à l'écran, partagé par game.cpp et panels.cpp.
#pragma once
#include "dungeon.h"
#include "world.h"
#include "../korinville/game.h"
#include "../korinville/ui.h"

namespace kv {

enum Mode { M_SELECT, M_ROOM, M_PLACE, M_MOVE };
enum Panel { PN_NONE, PN_SHOP, PN_COURSE, PN_STAFF, PN_REVIEWS, PN_EVENTS, PN_STAR, PN_STATS, PN_MEDALS, PN_MENU, PN_OPTIONS, PN_HELP, PN_WELCOME, PN_NEW, PN_DELETE, PN_LEVEL, PN_STARUP, PN_DAY, PN_WEEK, PN_QUEST, PN_LOAN, PN_CITY, PN_EVENT, PN_DILEMMA };
enum Tab { TB_ROOMS, TB_BACK, TB_GROW, TB_STOCK, NTABS };

struct Fly { std::string ico; v2 a, v; int hud; double t0; float up; int done; };
struct Pop { std::string s; v2 p; uint32_t col; double t; float size = 1; std::string ico; };
struct Toast { std::string s, ico; double t; };
struct Conf { v2 p, v; uint32_t col; float a, life, s; };
struct Wait { int panel, a, b; std::string s; };
struct Bub { int slot; v2 p; float r; };	// (slot : la salle, ou l'id de la chose à remettre)
struct Options { int quality = 2, sound = 7, music = 5, ui = 1; };

struct Play {
	int screen = 0;			// 0 titre, 1 partie
	bool demo = true, photo = false;
	int slot = -1, speed = 1;	// 0 pause, 1, 3
	double t = 0; float dt = 0;
	Options o;
	v3 at, want; float half = 8, wantHalf = 8, yaw = PI / 4, shake = 0; int quarter = 0;
	float mpx = -1, mpy = -1, gx = 0, gz = 0;
	int hs = -1, hp = -1, hg = 0, hbub = -1, hfix = -1;	// la salle, le lieu, le groupe (id), la bulle du souffleur, celle d'une chose à remettre (id) sous la souris
	bool hmonster = false;
	bool overUi = false, uiPress = false, rclick = false, sweeping = false;
	int mode = M_SELECT, def = 0, from = -1, held = -1; bool moveOnce = false;
	float caps = 0;
	int panel = PN_NONE, arg = 0, arg2 = 0, sel = -1, selP = -1, selG = 0, tab = TB_ROOMS, slotSel = -1; std::string args;
	double panelT = 0, saveT = 0, enterT = 0;
	std::vector<Wait> queue; std::vector<Bub> bubs, fixes;
	bool typing = false, enter = false; std::string input;
	std::vector<Fly> flies; std::vector<Pop> pops; std::vector<Toast> toasts; std::vector<Conf> conf;
	v2 hudPos[8]; double hudPop[8] = {};	// 0 argent, 2 niveau, 3 réputation, 4 réserve
	float shown = 0; bool shownInit = false;
	Rng r;
	bool modal () const { return panel != PN_NONE && panel != PN_SHOP; }
	void none () { sel = selP = -1, selG = 0; }
	void open (int p), close ();
};
extern Play P;

struct SlotInfo { bool used = false, bad = false; std::string name; int level = 0, star = 0, day = 0, city = 0; double played = 0; };
SlotInfo slotInfo (int i);
std::string slotPath (int i);
void startNew (int slot, const std::string &name, int city = 0, int bonus = 0);
bool startLoad (int slot);
void toTitle (), applyQuality (), saveOptions (), askQuit (), askFull ();
void toast (const std::string &s, const std::string &ico), confetti (int n), fail ();
void setMode (int m), setRoom (int def, int from = -1), setPlace (int kind), lookTo (v3 p, float half = 0);
v2 screenOf (v3 p);
void hud (), panels (), scare ();
void personPic (const char *model, int variant, float x, float y, float size);
std::string reviewText (const Review &q);
std::string reviewName (const Review &q);

}
