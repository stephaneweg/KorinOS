// world.h -- Korin Arcade : la salle dessinée (world.cpp). Lit l'état de hall.h, n'y change rien.
#pragma once
#include <string>
#include <vector>
#include "hall.h"
#include "../korinville/gfx.h"

namespace kv {

struct Bit { v3 p, v; float life, max, size, grow, grav; uint32_t col; int kind; };
struct World {
	int hover = -1, hidden = -1, sale = -1;	// un objet sous la souris, un objet en main, une pièce à vendre montrée
	int tryZone = -1, tryStyle = 0; bool tryWall = false;	// (l'essai d'un sol ou d'un mur, au survol)
	int look (const Hall &h, int q, bool wall) const { return tryZone >= 0 && tryWall == wall && tryZone == Hall::zone (q) ? tryStyle : (wall ? h.wallS : h.floorS)[q]; }
	bool heat = false;		// la salle colorée par ce que chaque machine rapporte
	bool saleMode = false, dirty = true, low = false;	// low : murs tous bas (poser des objets)
	float density = 1, power = 1;
	static void hooks ();			// avant G.init
	void reset ();				// après G.init, et quand la partie change
	void update (Hall &h, float dt, float time, const View &v);
	Light light (const Hall &h, float time, float yaw) const;
	void draw (Hall &h, float time, float dt, float yaw);
	void burst (v3 p, int n, uint32_t col, float speed, int kind, float size);
	void dust (v3 p, float w, float d);
	void pose (Inst &i, int pose, bool active = false) const { i.tint[0] = (uint8_t) pose, i.tint[1] = active ? 255 : 0; }
	int modelOf (int def) const; int variantOf (const Item &i) const; int modelOf (const Item &i) const;
	float top (const Item &i) const;
	v3 at (v2 p, float y = 0) const { return { OX + p.x, y, OZ + p.y }; }
	Inst place (const Hall &h, int def, v2 mid, int r, int variant = 0) const;	// l'instance d'un objet posé
	void drawItem (Hall &h, const Item &q, float time, bool ghost = false, bool ok = true);
private:
	struct Still { int m; Inst i; float r; };
	std::vector<Still> scene; std::vector<uint8_t> cells, fine, lights, moving;
	struct Wall { int hi, lo; Inst i; int dir; };
	std::vector<Wall> walls; std::vector<Still> sign;
	std::vector<Bit> bits;
	struct Car { int m, v; float x, z, sp; }; std::vector<Car> cars;
	std::vector<int> defM;
	int seenRev = -1, seenCity = -1, seenWalls = 0; std::string seenName; bool seenDisco = false;
	float spark = 0, busX = -99, lightT = 0;
	Rng r;
	void paint (Hall &h);
	void lamp (std::vector<uint8_t> &t, float x, float z, float rad, float R, float Gg, float B);
	void put (const char *m, v3 p, float ry, float s = 1, float ph = 0, int var = 0);
	bool isHigh (int dir, float yaw) const;
	friend struct WorldTest;
};
extern World W;

}
