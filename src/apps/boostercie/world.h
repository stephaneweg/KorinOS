// world.h -- Booster & Cie : le complexe dessiné (world.cpp). Lit l'état de house.h, n'y change rien.
#pragma once
#include <string>
#include <vector>
#include "house.h"
#include "../korinville/gfx.h"

namespace kv {

struct Bit { v3 p, v; float life, max, size, grow, grav; uint32_t col; int kind; };
struct World {
	int hover = -1, hidden = -1, sale = -1;	// un objet sous la souris, un objet en main, une pièce à vendre montrée
	int tryZone = -1, tryStyle = 0; bool tryWall = false;	// (l'essai d'un sol ou d'un mur, au survol)
	int look (const House &h, int zone, bool wall) const { return tryZone >= 0 && tryWall == wall && tryZone == zone ? tryStyle : (wall ? h.wallS : h.floorS)[zone]; }
	bool saleMode = false, dirty = true, low = false;	// low : murs tous bas (poser des objets)
	float dusk = -1;			// les lampes de la rue : 0 le jour, 1 la nuit
	float density = 1;
	static void hooks ();			// avant G.init
	void reset ();				// après G.init, et quand la partie change
	void update (House &h, float dt, float time, const View &v);
	Light light (const House &h, float time, float yaw) const;
	void draw (House &h, float time, float dt, float yaw);
	void burst (v3 p, int n, uint32_t col, float speed, int kind, float size);
	void dust (v3 p, float w, float d);
	void pose (Inst &i, int pose, bool active = false) const { i.tint[0] = (uint8_t) pose, i.tint[1] = active ? 255 : 0; }
	int modelOf (int def) const; int variantOf (const House &h, const Item &i) const;
	float top (const Item &i) const;
	v3 at (v2 p, float y = 0) const { return { OX + p.x, y, OZ + p.y }; }
	Inst place (const House &h, int def, v2 mid, int r, int variant = 0) const;	// l'instance d'un objet posé
	void drawItem (House &h, const Item &q, float time, bool ghost = false, bool ok = true);
private:
	struct Still { int m; Inst i; float r; };
	std::vector<Still> scene; std::vector<uint8_t> cells, fine, lights, moving;
	struct Wall { int hi, lo; Inst i; int dir; };
	std::vector<Wall> walls; std::vector<Still> sign;
	std::vector<Bit> bits;
	struct Car { int m, v; float x, z, sp; }; std::vector<Car> cars;
	std::vector<int> defM;
	struct Stock { int m[3] = { -1, -1, -1 }; }; std::vector<Stock> stockM;
	int seenRev = -1; std::string seenName; bool seenShow = false;
	float spark = 0, busX = -99, lightT = 0;
	Rng r;
	void paint (House &h);
	void lamp (std::vector<uint8_t> &t, float x, float z, float rad, float R, float Gg, float B);
	void put (const char *m, v3 p, float ry, float s = 1, float ph = 0, int var = 0);
	bool isHigh (int dir, float yaw) const;
	void piles (const House &h, const Item &q), pallets (const House &h);
};
extern World W;

}
