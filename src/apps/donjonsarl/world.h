// world.h -- Donjon SARL : le donjon dessiné (world.cpp). Lit l'état de dungeon.h, n'y change rien.
#pragma once
#include <functional>
#include <string>
#include <vector>
#include "dungeon.h"
#include "../korinville/gfx.h"

namespace kv {

struct Bit { v3 p, v; float life, max, size, grow, grav; uint32_t col; int kind; };
struct Prop { const char *m; float u, v, y = 0, ry = 0, s = 1; int var = -1; float P = -1; };	// var -1 : la pierre du donjon ; P : la position de ce qui bouge
struct World {
	int hover = -1, hoverPlace = -1, hidden = -1, hoverBody = 0;	// une salle, un lieu sous la souris ; la salle qu'on déplace ; un groupe
	bool dirty = true, low = false, signs = true; int slotsOn = 0;	// slotsOn : 1 les places des salles se montrent, 2 celles des coulisses ; signs : les icônes 3D de ce qui est à remettre (l'écran titre ; en jeu, des bulles)
	float density = 1, power = 1;
	static void hooks ();			// avant G.init
	void reset ();
	void update (Dungeon &h, float dt, float time);
	Light light (const Dungeon &h, float time, float yaw) const;
	void draw (Dungeon &h, float time, float yaw);
	void burst (v3 p, int n, uint32_t col, float speed, int kind, float size);
	void puff (v3 p, int n, uint32_t col, float size, float up);
	v3 at (v2 p, float y = 0) const { return { OX + p.x, y, OZ + p.y }; }
	void roomGhost (int slot, const Room &q, bool ok);
	void placeGhost (int k, int kind, bool ok);
	void body (const Body &b, float yaw, int var = -1);
	static int model (const char *n), clip (const char *n);	// (gardés par nom)
private:
	struct Still { int m; Inst i; float r; };
	std::vector<Still> scene; std::vector<uint8_t> cells, fine, lights;
	struct Wall { int hi, lo; Inst i; int dir; };
	std::vector<Wall> walls; std::vector<Bit> bits;
	int seenRev = -1, seenOn = 0; std::string seenName; float spark = 0, cartZ = -8;
	Rng r;
	void paint (Dungeon &h);
	void lamp (float x, float z, float rad, float R, float Gg, float B), dark (float x0, float z0, float x1, float z1, float a);
	void put (const char *m, v3 p, float ry = 0, float s = 1, float ph = 0, int var = 0);
	bool isHigh (int dir, float yaw) const;
	void prop (int slot, const Prop &p, int stone, int ghost, int glow);
};
extern World W;
void propsOf (const Room &q, float time, const std::function<void (const Prop &)> &f);
void propsOfPlace (int kind, float time, const std::function<void (const Prop &)> &f);

}
