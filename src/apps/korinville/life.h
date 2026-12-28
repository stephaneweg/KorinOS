// life.h -- Korinville : ce qu'on voit de la ville. Les textures du sol, les bâtiments, la végétation, et tout ce qui
// bouge : voitures, passants, train, bateaux, oiseaux, montgolfière, particules, jour et nuit.
#pragma once
#include <vector>
#include "city.h"
#include "gfx.h"

namespace kv {

struct Car { int x, z, d, nd; float t, v, grow, wait; int model, variant; float len; bool dead; };
struct Ped { int x, z, cx, cz, tx, tz, tcx, tcz; float t, grow, speed; int model; float phase; bool dead; float ry; };
struct Boat { int model; float a, r, cx, cz, sp, scale; };
struct Bit { v3 p, v; float life, max, size, grow, grav; uint32_t col; int kind; };

struct Life {
	std::vector<Car> cars;
	std::vector<Ped> peds;
	std::vector<Boat> boats;
	std::vector<Bit> bits;
	float day = 0.30f;			// l'heure : 0 minuit, 0,5 midi
	int dayMode = 0;			// 0 cycle, 1 toujours jour, 2 toujours nuit
	bool landMode = false; int hoverPlot = -1;
	int hidden = -1;			// bâtiment en main (on le déplace)
	int hover = -1;				// bâtiment sous la souris
	bool balloonOn = false; v3 balloon, balloonV; int balloonCol = 0;
	float density = 1;			// (qualité) proportion de passants, voitures, touffes

	void reset (City &c);
	void update (City &c, float dt, float time, const View &v);
	Light light (float time, float yaw) const;
	void draw (City &c, float time);
	void burst (v3 p, int n, uint32_t col, float speed = 2, int kind = 1, float size = 0.07f);
	void dust (v3 mid, float w, float d);
	void puff (v3 p, uint32_t col, float size, float life, v3 vel);
	void paint (City &c);
	bool trainMoving () const { return trPhase == 1 || trPhase == 3; }
	v3 balloonAt () const { return balloon; }
private:
	struct Obj { int model; Inst i; float r; };
	std::vector<Obj> scene;			// végétation, réverbères, rails : refait quand la ville change
	int trPhase = 0, shPhase = 0;		// 0 à quai, 1 part, 2 absent, 3 revient
	float trZ = 0, trV = 0, shT = 0; int trTrip = 0, shTrip = 0;
	std::vector<v3> birds; v3 birdV; float birdT = 0;
	Rng r;
	int mTree[7] = {}, mRock[3] = {};
	void spawnCar (City &c), spawnPed (City &c);
	void ids ();
};
extern Life L;

float angleTo (float dx, float dz);

}
