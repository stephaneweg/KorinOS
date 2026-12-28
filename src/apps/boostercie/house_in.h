// house_in.h -- Booster & Cie : ce que house.cpp et trade.cpp partagent.
#pragma once
#include "house.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>

namespace kv {
inline constexpr int DX[4] = { 0, 1, 0, -1 }, DZ[4] = { 1, 0, -1, 0 };
inline bool inGrid (int x, int z) { return x >= 0 && z >= 0 && x < GW && z < GH; }
inline float len (v2 a) { return sqrtf (a.x * a.x + a.y * a.y); }
inline float face (float dx, float dz) { return atan2f (dx, dz); }
inline v2 turned (v2 p, int r) { switch (r & 3) { case 1: return { p.y, -p.x }; case 2: return { -p.x, -p.y }; case 3: return { -p.y, p.x }; default: return p; } }
template<class T> T pick (Rng &r, std::initializer_list<T> l) { return *(l.begin () + r.i ((int) l.size ())); }
template<class... T> std::string form (const char *f, T... a) { char b[600]; snprintf (b, sizeof b, f, a...); return b; }
}
