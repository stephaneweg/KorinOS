// hall.cpp -- Korin Arcade : la salle (hall.h). Le plan, les clients, l'équipe, le studio, le marché, les événements, la
// progression et la sauvegarde. Portable : ni image, ni son, ni horloge du système.
#include "hall.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <queue>

namespace kv {

Hall A;

static const int DX[4] = { 0, 1, 0, -1 }, DZ[4] = { 1, 0, -1, 0 };
static bool inGrid (int x, int z) { return x >= 0 && z >= 0 && x < GW && z < GH; }
static float len (v2 a) { return sqrtf (a.x * a.x + a.y * a.y); }
static float face (float dx, float dz) { return atan2f (dx, dz); }
static v2 turned (v2 p, int r) { switch (r & 3) { case 1: return { p.y, -p.x }; case 2: return { -p.x, -p.y }; case 3: return { -p.y, p.x }; default: return p; } }
template<class T> static T pick (Rng &r, std::initializer_list<T> l) { return *(l.begin () + r.i ((int) l.size ())); }

// --- le plan ----------------------------------------------------------------------------------------------------------

int Hall::roomAt (int x, int z) { for (int i = 0; i < NROOMS; i++) { const RoomDef &q = ROOMS[i]; if (x >= q.x && z >= q.z && x < q.x + q.w && z < q.z + q.d) return i; } return -1; }

int Hall::edge (int x, int z, int dir) const	// la case (x, z) est à nous
{
	int a = roomAt (x, z), nx = x + DX[dir], nz = z + DZ[dir], b = roomAt (nx, nz);
	if (b >= 0 && !open (b)) b = -1;
	if (a == b) return 0;
	if (b < 0) return dir == 0 && z == GH - 1 ? (x == 12 || x == 13 ? 4 : 3) : 1;
	if (!ROOMS[a].staff && !ROOMS[b].staff) return 0;
	int hx = std::min (x, nx), hz = std::min (z, nz);
	if (dir == 0 || dir == 2) if (hz == 6 && (hx == 12 || (hx == 4 && open (R_NWEST)) || (hx == 8 && !open (R_NWEST)))) return 2;
	return 1;
}
bool Hall::walk (int x, int z, bool staffer) const
{
	if (z == GH && (x == 12 || x == 13)) return true;
	if (!inGrid (x, z) || cell[z][x] >= 0) return false;
	int q = roomAt (x, z);
	return q >= 0 && open (q) && (staffer || !ROOMS[q].staff);
}
bool Hall::pass (int x, int z, int dir, bool staffer) const
{
	int nx = x + DX[dir], nz = z + DZ[dir];
	if (!walk (nx, nz, staffer)) return false;
	if (z == GH || nz == GH) return dir == 0 || dir == 2;
	int e = edge (x, z, dir);
	return e == 0 || (e == 2 && staffer);
}

std::vector<Place> Hall::places (const Item &it) const
{
	std::vector<Place> v;
	const Def &d = it.D ();
	float hw = d.w * .5f, hd = d.d * .5f, f = hd + .16f;
	if (d.fam == FLIP) f = .84f;
	if (!strcmp (d.id, "skee")) f = 1.24f;
	if (!strcmp (d.id, "prizebar")) f = 1.22f;
	v2 c = it.mid ();
	auto add = [&] (float ax, float az, float px, float pz, float y, float ry) {
		v2 a = turned ({ ax, az }, it.r), p = turned ({ px, pz }, it.r);
		Place q;
		q.cx = (int) floorf (c.x + a.x), q.cz = (int) floorf (c.y + a.y), q.p = c + p, q.y = y, q.ry = ry + (float) it.r * PI / 2, q.pose = d.pose;
		q.ok = walk (q.cx, q.cz);
		if (!q.ok && (d.seat == S_CHAIRS || d.seat == S_BOOTH || d.seat == S_STOOLS || d.seat == S_BENCH || d.seat == S_ENDX))	// on y vient par n'importe quel côté
			for (int z = it.z - 1; z <= it.z + it.d () && !q.ok; z++) for (int x = it.x - 1; x <= it.x + it.w (); x++) {
				bool cx = x >= it.x && x < it.x + it.w (), cz = z >= it.z && z < it.z + it.d ();
				if (cx != cz && walk (x, z) && (d.seat != S_ENDX || len ({ x + .5f - q.p.x, z + .5f - q.p.y }) < 1.1f)) { q.cx = x, q.cz = z, q.ok = true; break; }
			}
		v.push_back (q);
	};
	switch (d.seat) {
	case S_FRONT: add (0, hd + .5f, 0, f, 0, PI); break;
	case S_TWO: for (int s : { -1, 1 }) { float px = d.w == 2 ? .35f : .22f, z = d.w == 2 ? .52f : d.d == 4 ? 2.1f : f; add (d.w == 2 ? s * .5f : 0, hd + .5f, s * px, z, 0, PI); } break;
	case S_ENDX: for (int s : { -1, 1 }) { float z = d.d == 2 ? s * .45f : 0; add (s * (hw + .5f), d.d == 2 ? s * .5f : 0, s * (hw + (!strcmp (d.id, "foosball") ? .24f : .13f)), z, 0, s < 0 ? PI / 2 : -PI / 2); } break;
	case S_RIDE:
		if (!strcmp (d.id, "karaoke")) { for (int s : { -1, 1 }) add (s * .5f, hd + .5f, s * .33f, .42f, .20f, 0); break; }
		if (!strcmp (d.id, "racer")) add (0, hd + .5f, 0, .36f, .13f, PI);
		else if (!strcmp (d.id, "moto")) add (0, hd + .5f, 0, .34f, .36f, PI);
		else if (!strcmp (d.id, "cockpit")) add (0, hd + .5f, 0, .18f, .50f, PI);
		else if (!strcmp (d.id, "ski")) add (0, hd + .5f, 0, .26f, .22f, PI);
		else if (!strcmp (d.id, "vr")) add (0, hd + .5f, 0, 0, .10f, 0);
		else add (0, hd + .5f, 0, .16f, .16f, PI);
		break;
	case S_CHAIRS: for (int s : { -1, 1 }) add (s * .5f, 1, s * .58f, 0, .16f, s < 0 ? PI / 2 : -PI / 2); break;
	case S_BOOTH: for (int s : { -1, 1 }) for (int k : { -1, 1 }) add (s * .5f, k, s * .55f, k * .21f, .12f, s < 0 ? PI / 2 : -PI / 2); break;
	case S_STOOLS: for (int s : { -1, 1 }) add (0, 1, s * .26f, .21f, .20f, PI); break;
	case S_BENCH: if (!strcmp (d.id, "armchair")) add (0, 1, 0, .06f, .12f, 0); else for (int s : { -1, 1 }) add (d.w == 2 ? s * .5f : 0, 1, s * (d.w == 2 ? .3f : .22f), .05f, .14f, 0); break;
	case S_COUNTER: case S_SERVE: for (int s : { 0, -1, 1 }) add (s, hd + .5f, s, d.seat == S_SERVE ? f : .62f, 0, PI); break;
	default: break;
	}
	return v;
}
Place Hall::behind (const Item &it, int k) const
{
	Place q;
	const Def &d = it.D ();
	v2 a { 0, 0 }, p { 0, 0 }; float ry = 0;
	if (d.seat == S_COUNTER) a = { k == 0 ? 0 : k == 1 ? -1.f : 1.f, -1 }, p = { a.x, -.62f };
	else if (!strcmp (d.id, "prizebar")) a = { 0, -.1f }, p = { 0, -.06f };
	else if (!strcmp (d.id, "bench")) a = { k ? .5f : -.5f, 1 }, p = { a.x, .62f }, ry = PI;
	else if (!strcmp (d.id, "desk")) a = { 0, 1 }, p = { 0, .42f }, ry = PI;
	v2 c = it.mid (), A2 = turned (a, it.r), P2 = turned (p, it.r);
	q.cx = (int) floorf (c.x + A2.x), q.cz = (int) floorf (c.y + A2.y), q.p = c + P2, q.ry = ry + (float) it.r * PI / 2, q.ok = walk (q.cx, q.cz, true);
	if (!q.ok) for (int z = it.z - 1; z <= it.z + it.d () && !q.ok; z++) for (int x = it.x - 1; x <= it.x + it.w (); x++) if (walk (x, z, true)) { q.cx = x, q.cz = z, q.ok = true; break; }
	return q;
}

void Hall::rebuild ()
{
	for (int z = 0; z < GH; z++) for (int x = 0; x < GW; x++) cell[z][x] = wallc[z][x] = -1, charm[z][x] = loud[z][x] = 0;
	for (size_t i = 0; i < items.size (); i++) {
		Item &q = items[i];
		if (q.def < 0) continue;
		const Def &d = q.D ();
		if (d.flags & FL_RUG) continue;
		for (int z = q.z; z < q.z + q.d (); z++) for (int x = q.x; x < q.x + q.w (); x++) if (inGrid (x, z)) (d.flags & FL_WALL ? wallc : cell)[z][x] = (int) i;
	}
	for (Item &q : items) {
		if (q.def < 0) continue;
		const Def &d = q.D ();
		float b = (float) d.beauty + (q.rare >= 0 ? 4 : 0);
		if (b != 0 || d.noise) for (int z = 0; z < GH; z++) for (int x = 0; x < GW; x++) {
			float l = len ({ x + .5f - q.mid ().x, z + .5f - q.mid ().y }), k = 1 - l / 4.5f;
			if (k > 0) charm[z][x] += b * k, loud[z][x] += (float) d.noise * k;
		}
		auto v = places (q);
		q.sit.resize (v.size (), 0);
		q.reach = v.empty () || std::any_of (v.begin (), v.end (), [] (const Place &p) { return p.ok; });
		q.corner = -1;
	}
	for (int z = 0; z < GH; z++) for (int x = 0; x < GW; x++) if (owned (x, z)) { int q = roomAt (x, z); charm[z][x] += 1.5f * (float) (FLOORS[floorS[q]].beauty + WALLS[wallS[q]].beauty) + (led >> q & 1 ? 1.0f : 0); }
	// ce qu'on atteint vraiment depuis l'entrée
	static int seen[GH + 1][GW]; memset (seen, 0, sizeof seen);
	std::vector<std::pair<int, int>> st { { 12, GH }, { 13, GH } };
	seen[GH][12] = seen[GH][13] = 1;
	while (!st.empty ()) {
		auto [x, z] = st.back (); st.pop_back ();
		for (int k = 0; k < 4; k++) if (pass (x, z, k, false)) { int nx = x + DX[k], nz = z + DZ[k]; if (!seen[nz][nx]) seen[nz][nx] = 1, st.push_back ({ nx, nz }); }
	}
	for (Item &q : items) if (q.def >= 0 && q.D ().seat != S_NONE) { bool ok = false; for (auto &p : places (q)) ok |= p.ok && p.cz >= 0 && seen[p.cz][p.cx]; q.reach = ok; }
	// les coins à thème : quatre machines d'une famille qui se touchent presque
	corners.clear ();
	for (size_t i = 0; i < items.size (); i++) {
		if (!items[i].machine () || items[i].corner >= 0 || items[i].D ().fam == F_NONE) continue;
		std::vector<size_t> c { i };
		items[i].corner = -2;
		for (size_t k = 0; k < c.size (); k++) for (size_t j = 0; j < items.size (); j++) {
			Item &a = items[c[k]], &b = items[j];
			if (!b.machine () || b.corner != -1 || b.D ().fam != a.D ().fam) continue;
			int gx = std::max ({ a.x - (b.x + b.w ()), b.x - (a.x + a.w ()), 0 }), gz = std::max ({ a.z - (b.z + b.d ()), b.z - (a.z + a.d ()), 0 });
			if (gx + gz <= 1) b.corner = -2, c.push_back (j);
		}
		if (c.size () >= 4) {
			v2 m;
			for (size_t k : c) items[k].corner = (int) corners.size (), m = m + items[k].mid ();
			corners.push_back ({ items[i].D ().fam, (int) c.size (), m * (1.0f / (float) c.size ()) });
		} else for (size_t k : c) items[k].corner = -3;
	}
	for (Item &q : items) if (q.corner < 0) q.corner = -1;
	rev++;
}

// --- chemins ----------------------------------------------------------------------------------------------------------

bool Hall::route (v2 from, int cx, int cz, bool staffer, std::vector<v2> &out)
{
	static float dist[(GH + 1) * GW]; static int prev[(GH + 1) * GW]; static uint32_t mark[(GH + 1) * GW];
	uint32_t m = ++pathStamp;
	int sx = std::clamp ((int) floorf (from.x), 0, GW - 1), sz = std::clamp ((int) floorf (from.y), 0, GH);
	if (cz < 0 || cz > GH || cx < 0 || cx >= GW) return false;
	int goal = cz * GW + cx, start = sz * GW + sx;
	auto h = [&] (int n) { return .95f * (float) (abs (n % GW - cx) + abs (n / GW - cz)); };
	std::priority_queue<std::pair<float, int>, std::vector<std::pair<float, int>>, std::greater<>> q;
	dist[start] = 0, prev[start] = -1, mark[start] = m, q.push ({ h (start), start });
	while (!q.empty ()) {
		auto [f, n] = q.top (); q.pop ();
		if (n == goal) break;
		if (f > dist[n] + h (n) + .01f) continue;
		int x = n % GW, z = n / GW;
		bool blocked = !walk (x, z, staffer);		// (parti d'une case occupée : on en sort par n'importe où, hors des murs)
		for (int k = 0; k < 4; k++) {
			int nx = x + DX[k], nz = z + DZ[k];
			if (blocked ? !walk (nx, nz, staffer) || (inGrid (x, z) && inGrid (nx, nz) && owned (x, z) && edge (x, z, k) == 1) : !pass (x, z, k, staffer)) continue;
			int p = nz * GW + nx;
			float c = dist[n] + 1 + .35f * (float) crowd[nz][nx] + (prev[n] >= 0 && n - prev[n] != p - n ? .08f : 0);
			if (mark[p] != m || c < dist[p] - .001f) dist[p] = c, prev[p] = n, mark[p] = m, q.push ({ c + h (p), p });
		}
	}
	if (mark[goal] != m) return false;
	std::vector<v2> v;
	for (int n = goal; n >= 0 && n != start; n = prev[n]) v.push_back ({ (float) (n % GW) + .5f, (float) (n / GW) + .5f });
	std::reverse (v.begin (), v.end ());
	// couper les angles : garder les coins, pas les points alignés
	out.clear ();
	for (size_t i = 0; i < v.size (); i++) {
		if (i && i + 1 < v.size ()) { v2 a = v[i] - v[i - 1], b = v[i + 1] - v[i]; if (a.x == b.x && a.y == b.y) continue; }
		out.push_back (v[i]);
	}
	return true;
}

// --- poser, déplacer, vendre ------------------------------------------------------------------------------------------

int64_t Hall::costOf (int def) const { return (int64_t) ((float) DEFS[def].cost * CITIES[city].build + .5f); }

int Hall::autoRot (int def, int x, int z, int rot) const	// dos au mur s'il y en a un
{
	const Def &d = DEFS[def];
	for (int k : { rot, 0, 1, 3, 2 }) {
		k &= 3;
		int w = k & 1 ? d.d : d.w, h = k & 1 ? d.w : d.d, b = (k + 2) & 3, n = 0, all = 0;
		for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) {
			bool back = b == 0 ? j == h - 1 : b == 1 ? i == w - 1 : b == 2 ? j == 0 : i == 0;
			if (!back) continue;
			all++;
			if (inGrid (x + i, z + j) && owned (x + i, z + j)) { int e = edge (x + i, z + j, b); n += d.flags & FL_WALL ? e == 1 : e == 1 || e == 3; }
		}
		if (n == all) return k;
	}
	return d.flags & FL_WALL ? -1 : rot;
}

bool Hall::canPlace (int def, int x, int z, int rot, int self)
{
	const Def &d = DEFS[def];
	int w = rot & 1 ? d.d : d.w, h = rot & 1 ? d.w : d.d;
	bool wall = d.flags & FL_WALL, rug = d.flags & FL_RUG;
	why.clear ();
	for (int j = z; j < z + h; j++) for (int i = x; i < x + w; i++) {
		if (!inGrid (i, j) || !owned (i, j)) return why = tr ("Cette place n'est pas à vous."), false;
		const RoomDef &q = ROOMS[roomAt (i, j)];
		if ((d.flags & FL_STUDIO) && roomAt (i, j) != R_STUDIO) return why = tr ("Ce meuble va dans le studio."), false;
		if ((d.flags & FL_WORK) && roomAt (i, j) != R_SHOP) return why = tr ("Ce meuble va dans l'atelier."), false;
		if (q.staff && d.cat != K_STAFF && d.cat != K_DECOR) return why = tr ("Les clients n'entrent pas ici."), false;
		if (wall) { int o = wallc[j][i]; if (o >= 0 && o != self) return why = tr ("Il y a déjà quelque chose au mur."), false; if (edge (i, j, (rot + 2) & 3) != 1) return why = tr ("Il faut un mur derrière."), false; }
		else if (rug) { for (size_t k = 0; k < items.size (); k++) { const Item &o = items[k]; if (o.def >= 0 && (int) k != self && (o.D ().flags & FL_RUG) && i >= o.x && j >= o.z && i < o.x + o.w () && j < o.z + o.d ()) return why = tr ("Il y a déjà un tapis."), false; } }
		else {
			int o = cell[j][i];
			if (o >= 0 && o != self) return why = tr ("La place est prise."), false;
			if (j == GH - 1 && (i == 12 || i == 13)) return why = tr ("Laissez l'entrée libre."), false;
			for (int k : { 0, 2 }) if (edge (i, j, k) == 2) return why = tr ("Laissez la porte libre."), false;
		}
	}
	return true;
}

int Hall::place (int def, int x, int z, int rot, int skin, int from)
{
	const Def &d = DEFS[def];
	if (from < 0) {
		if (d.level > level) return why = tr ("Pas encore : montez de niveau."), say (E_NO), -1;
		if (money < costOf (def)) return why = tr ("Pas assez d'argent."), say (E_NO), -1;
	}
	if (!canPlace (def, x, z, rot)) return say (E_NO), -1;
	Item q;
	if (from >= 0) q = stock[(size_t) from], stock.erase (stock.begin () + from); else pay (costOf (def)), q.def = def, q.skin = skin, q.off = false;
	q.x = x, q.z = z, q.r = rot, q.sit.clear (), q.line.clear ();
	size_t i = 0;
	while (i < items.size () && items[i].def >= 0) i++;
	if (i == items.size ()) items.push_back (q); else items[i] = q;
	size_t nc = corners.size ();
	rebuild ();
	if (from < 0) { if (q.machine ()) stat[ST_PLACED]++, addXp (4 + d.cost / 400); else if (d.cat == K_DECOR) stat[ST_DECOR]++, addXp (1 + d.cost / 500); else addXp (2 + d.cost / 400); }
	say (E_PLACED, q.mid (), costOf (def), (int) i);
	if (corners.size () > nc && items[i].corner >= 0) say (E_CORNER, corners[(size_t) items[i].corner].p, 0, corners[(size_t) items[i].corner].fam);
	quests_ (), medals_ ();
	return (int) i;
}
bool Hall::move (int i, int x, int z, int rot)
{
	Item &q = items[(size_t) i];
	if (!canPlace (q.def, x, z, rot, i)) return false;
	size_t nc = corners.size ();
	for (Guest &g : guests) if (g.item == i) { v2 p { floorf (g.p.x) + .5f, floorf (g.p.y) + .5f }; release (g); g.p = g.st == GS_PLAY || g.st == GS_EAT || g.st == GS_REST ? p : g.p, g.y = 0, g.st = GS_LOOK, g.t = .3f, g.path.clear (); }
	for (Worker &w : staff) if (w.item == i) w.item = -1, w.task = 0, w.spot = -1, w.path.clear ();
	q.x = x, q.z = z, q.r = rot;
	rebuild ();
	say (E_PLACED, q.mid (), 0, i);
	if (corners.size () > nc && q.corner >= 0) say (E_CORNER, corners[(size_t) q.corner].p, 0, corners[(size_t) q.corner].fam);
	quests_ (), medals_ ();
	return true;
}
void Hall::remove (int i)
{
	Item &q = items[(size_t) i];
	for (Guest &g : guests) if (g.item == i) { release (g); g.y = 0, g.st = GS_LOOK, g.t = .3f, g.path.clear (); }
	for (Worker &w : staff) if (w.item == i) w.item = -1, w.task = 0, w.spot = -1, w.path.clear ();
	if (evItem == i) evItem = -1;
	q = Item ();
	while (!items.empty () && items.back ().def < 0) items.pop_back ();
	rebuild ();
}
int64_t Hall::resale (const Item &i) const { return i.rare >= 0 ? RARES[i.rare].price * 160 : i.game >= 0 ? copyCost (i.game) / 3 : costOf (i.def) * 6 / 10; }
void Hall::sell (int i) { collect (i, false); int64_t n = resale (items[(size_t) i]); v2 p = items[(size_t) i].mid (); money += n; remove (i); say (E_SOLD, p, n); }
void Hall::store (int i) { collect (i, false); Item q = items[(size_t) i]; v2 p = q.mid (); remove (i); stock.push_back (q); say (E_SOLD, p, 0); }
int Hall::recycleParts (const Item &i) const { return 2 + (int) (sqrtf ((float) i.D ().cost) / 9) + (count ("rack") ? 1 : 0) + i.up % 2 + i.up / 2 % 2 + i.up / 4; }
void Hall::recycle (int i)
{
	collect (i, false);
	int n = recycleParts (items[(size_t) i]); v2 p = items[(size_t) i].mid ();
	remove (i); parts += n, stat[ST_RECYCLED]++; say (E_SOLD, p, 0); say (E_PARTS, p, n);
}

int64_t Hall::roomCost (int k) const { return (int64_t) ((float) ROOMS[k].cost * CITIES[city].build + .5f); }
bool Hall::roomReady (int k, std::string *y) const
{
	const RoomDef &q = ROOMS[k];
	auto no = [&] (const char *s, int n = 0) { if (y) { char t[200]; snprintf (t, sizeof t, tr (s), n); *y = t; } return false; };
	if (open (k)) return no ("Déjà à vous.");
	if (star < q.star) return no ("À partir de %d étoiles.", q.star);
	if (level < q.level) return no ("À partir du niveau %d.", q.level);
	if (!(rooms & q.needs)) return no ("Achetez d'abord la pièce voisine.");
	return true;
}
bool Hall::buyRoom (int k)
{
	if (!roomReady (k, &why)) return say (E_NO), false;
	if (money < roomCost (k)) return why = tr ("Pas assez d'argent."), say (E_NO), false;
	pay (roomCost (k)), rooms |= 1 << k, stat[ST_ROOMS]++;
	floorS[k] = ROOMS[k].staff ? (k == R_STUDIO ? 3 : 1) : floorS[R_HALL], wallS[k] = ROOMS[k].staff ? 1 : wallS[R_HALL];
	rebuild ();
	addXp (20 + ROOMS[k].level * 6);
	say (E_ROOM, { ROOMS[k].x + ROOMS[k].w * .5f, ROOMS[k].z + ROOMS[k].d * .5f }, 0, k);
	quests_ ();
	return true;
}
int64_t Hall::styleCost (int k, bool wall, int s) const { int a = 0; for (int i = 0; i < NROOMS; i++) if (open (i) && zone (i) == zone (k)) a += ROOMS[i].w * ROOMS[i].d; return (int64_t) (wall ? WALLS[s].cost : FLOORS[s].cost) * a / 10; }
bool Hall::setFloor (int k, int s) { int64_t c = styleCost (k, false, s); if (floorS[k] == s) return true; if (FLOORS[s].level > level || money < c) return why = tr (money < c ? "Pas assez d'argent." : "Pas encore : montez de niveau."), say (E_NO), false; pay (c), style (false, k, s), rebuild (), stat[ST_DECOR]++, quests_ (); return true; }
bool Hall::setWall (int k, int s) { int64_t c = styleCost (k, true, s); if (wallS[k] == s) return true; if (WALLS[s].level > level || money < c) return why = tr (money < c ? "Pas assez d'argent." : "Pas encore : montez de niveau."), say (E_NO), false; pay (c), style (true, k, s), rebuild (), stat[ST_DECOR]++, quests_ (); return true; }

// --- les machines -----------------------------------------------------------------------------------------------------

std::string Hall::itemName (const Item &i) const { return i.game >= 0 && (size_t) i.game < games.size () ? games[(size_t) i.game].name : i.rare >= 0 ? tr (RARES[i.rare].name) : tr (i.D ().name); }
float Hall::novelty (const Item &i) const
{
	if (i.game >= 0) { const Game &g = games[(size_t) i.game]; float a = (float) (day - g.day), keep = g.score >= 90 ? 1.10f : g.score >= 70 ? .92f : .72f; return keep + (1.35f + g.hype * .5f - keep) * expf (-a / 9); }
	return i.rare >= 0 ? 1.1f : 1 + .18f * expf (-i.age / 3);
}
float Hall::fun (const Item &i) const
{
	float f = i.game >= 0 ? 34 + .62f * (float) games[(size_t) i.game].score : i.rare >= 0 ? (float) RARES[i.rare].fun : (float) i.D ().fun;
	f *= novelty (i) * (1 + (i.up & 1 ? .14f : 0) + (i.up & 2 ? .08f : 0) + (i.corner >= 0 ? .20f : 0));
	if ((i.D ().flags & FL_MUSIC) && count ("speaker")) f *= 1.08f;
	return f * (1 - .25f * i.wear);
}
int Hall::priceOf (const Item &i) const
{
	static const float K[3] = { .7f, 1, 1.4f };
	float p = i.game >= 0 ? (7 + .20f * (float) games[(size_t) i.game].score) * (.7f + .3f * (float) std::min (star, 5)) : i.rare >= 0 ? (float) RARES[i.rare].price : (float) i.D ().price;
	if (i.up & 4) p *= 1.18f;
	if (i.corner >= 0) p *= 1.10f;
	p *= CITIES[city].money * (1 + .15f * (float) bonus) * K[price[i.shop () ? 1 : 0]];
	if (evNow == EV_HAPPY && !i.shop ()) p *= .6f;
	if (evNow == EV_HEAT && (i.D ().flags & FL_DRINK)) p *= 1.5f;
	if (((evNow == EV_TOURNEY || evNow == EV_DANCE) && i.D ().fam == evFam) || (evNow == EV_RETRO && (i.D ().fam == RETRO || i.D ().fam == FLIP))) p *= 1.5f;
	return std::max (1, (int) (p + .5f));
}
void Hall::earn (int64_t n, v2 p, int src)
{
	(src == 0 ? d.games : src == 1 ? d.snack : d.other) += n;
	stat[ST_EARNED] += n;
	if (evNow) evGain += n;
	(void) p;
}
int64_t Hall::collect (int i, bool byHand)
{
	Item &q = items[(size_t) i];
	int64_t n = q.box;
	if (n <= 0) return 0;
	if (byHand) {
		combo = comboT > 0 ? combo + 1 : 1, comboT = 2.2f, bestCombo = std::max (bestCombo, combo);
		if (combo > 1) { int64_t b = n * std::min (combo - 1, 10) * 4 / 100; n += b, earn (b, q.mid (), 0); }
		stat[ST_COLLECT]++, addXp (1);
		say (E_COMBO, q.mid (), combo);
	}
	money += n, q.box = 0, q.boxN = 0;
	say (E_MONEY, q.mid (), n, byHand);
	if (byHand) quests_ (), medals_ ();
	return n;
}
void Hall::breakDown (int i)
{
	Item &q = items[(size_t) i];
	q.state = 1, q.taps = 3, q.hit = 1;
	for (int id : q.sit) if (Guest *g = guest (id)) { g->mood -= g->type == G_PRO ? 22 : 13; emote (*g, "i_sad"); }
	for (Guest &g : guests) if (g.item == i) { bool on = g.st == GS_PLAY; release (g); if (on) { Place p = places (q)[0]; if (p.ok) g.p = { p.cx + .5f, p.cz + .5f }; } g.y = 0, g.st = GS_LOOK, g.t = 1.2f, g.pose = PO_SAD, g.path.clear (); }
	say (E_BROKEN, q.mid (), 0, i);
}
bool Hall::tap (int i)
{
	Item &q = items[(size_t) i];
	if (q.state != 1) return false;
	q.hit = 1, q.taps--;
	say (E_TAP, q.mid (), q.taps, i);
	if (q.taps > 0) return true;
	q.state = 0, q.wear = std::min (q.wear, .15f), stat[ST_REPAIR]++, addXp (3, q.mid ());
	say (E_FIXED, q.mid (), 0, i);
	if (r.f () < .22f) parts++, say (E_PARTS, q.mid (), 1);
	quests_ (), medals_ ();
	return true;
}
int Hall::upCost (const Item &i, int s, int64_t &c) const
{
	static const int K[3] = { 3, 2, 4 };
	int base = i.rare >= 0 ? 6000 : i.game >= 0 ? 2500 : i.D ().cost;
	c = (int64_t) (40 + base * (.08f + .03f * (float) s));
	return K[s] + base / 5000;
}
bool Hall::upgrade (int i, int s)
{
	Item &q = items[(size_t) i];
	int64_t c; int p = upCost (q, s, c);
	if (q.up >> s & 1) return false;
	if (parts < p) return why = tr ("Il manque des pièces détachées : recyclez une machine ou visitez le marché."), say (E_NO), false;
	if (money < c) return why = tr ("Pas assez d'argent."), say (E_NO), false;
	parts -= p, pay (c), q.up |= 1 << s, stat[ST_UPGRADES]++, addXp (6 + p, q.mid ());
	say (E_FIXED, q.mid (), 1, i);
	quests_ (), medals_ ();
	return true;
}
bool Hall::debug (int i, bool fix)
{
	Item &q = items[(size_t) i];
	if (q.state != 2) return false;
	if (fix) q.state = 0, addXp (5, q.mid ()), say (E_FIXED, q.mid (), 0, i);
	else q.state = 3, q.taps = 0, q.busy = 45;	// (on en profite : elle attire, puis se répare seule)
	if (q.game >= 0 && fix) games[(size_t) q.game].bugs *= .5f;
	return true;
}
bool Hall::cleanAt (v2 p, float rad, bool byHand)
{
	bool any = false;
	for (size_t i = 0; i < trash.size ();) {
		if (len (trash[i].p - p) > rad) { i++; continue; }
		say (E_CLEANED, trash[i].p, 1, byHand), any = true;
		trash.erase (trash.begin () + (long) i), stat[ST_CLEAN]++;
		if (byHand) addXp (1);
	}
	if (any && byHand) quests_ (), medals_ ();
	return any;
}
int Hall::count (const char *id) const { int k = defOf (id), n = 0; for (const Item &q : items) n += q.def == k; return n; }
int Hall::countFam (int f, bool ok) const { int n = 0; for (const Item &q : items) n += q.machine () && q.D ().fam == f && (!ok || (q.state != 1 && q.reach)); return n; }
int Hall::menuN () const { int n = 0; for (int k : menu) n += k >= 0 && dishOk (k); return n; }
int Hall::shelfMax () const { return std::min (12, count ("prizebar") * 6); }
int Hall::shelfN () const { int n = 0; for (int k = 0; k < shelfMax (); k++) n += shelf[k] >= 0; return n; }
bool Hall::dishOk (int k) const { return DISHES[k].level <= level && (!*DISHES[k].need || count (DISHES[k].need)); }
bool Hall::snackOk () const { for (const Item &q : items) if (q.def >= 0 && q.reach && (q.shop () || q.D ().seat == S_COUNTER)) return true; return false; }
int Hall::capacity () const
{
	int n = 0, k = 0;
	for (int z = 0; z < GH; z++) for (int x = 0; x < GW; x++) n += walk (x, z);
	for (const Item &q : items) if (q.def >= 0 && q.reach && q.D ().seat != S_BENCH) k += (int) q.sit.size ();
	return std::min (150, 4 + n * 24 / 100 + k * 90 / 100);
}

// --- les clients ------------------------------------------------------------------------------------------------------

Guest *Hall::guest (int id) { for (Guest &g : guests) if (g.id == id) return &g; return nullptr; }

float Hall::arrivals () const
{
	float a = 0; int same[256] = {};
	bool prizes = shelfN () > 0;
	for (const Item &q : items) {
		if (!q.machine () || q.state == 1 || !q.reach || q.off) continue;
		int key = q.game >= 0 ? NDEFS + q.game : q.rare >= 0 ? NDEFS + 64 + q.rare : q.def, n = same[key & 255]++;
		a += fun (q) / 55 * (n == 0 ? 1 : n == 1 ? .65f : .4f) * (q.D ().tickets && !prizes ? .7f : 1);
	}
	a = 34 * powf (a / 6, .72f);
	a += (float) std::min (menuN (), 6) * 1.5f * (count ("snackbar") > 0) + (float) shelfN () + std::min (beauty (), 60.0f) * .25f;
	a *= (.35f + .20f * rep) * CITIES[city].guests;
	static const float W[7] = { .85f, .9f, 1.0f, .95f, 1.15f, 1.45f, 1.35f }, H[12] = { .5f, .7f, .9f, .8f, 1.0f, 1.2f, 1.4f, 1.4f, 1.3f, 1.2f, .9f, .4f };
	a *= W[weekday ()] * H[std::clamp ((int) hour () - 10, 0, 11)];
	if (evNow == EV_VIRAL) a *= 2.2f; else if (evNow == EV_HAPPY) a *= 1.9f; else if (evNow == EV_RAIN) a *= 1.35f; else if (evNow == EV_TOURNEY || evNow == EV_DANCE || evNow == EV_RETRO) a *= 1.8f; else if (evNow == EV_BIRTHDAY || evNow == EV_SCHOOL) a *= 1.6f;
	if (day == 1) a = std::max (a, 36.0f);	// (le premier jour ne se passe pas à attendre)
	return a / DAYLEN;
}

void Hall::spawnGuest (int type, float delay, int person, bool inside)
{
	Guest g;
	const TypeDef &T = TYPES[type];
	g.id = nextId++, g.type = type, g.first = r.i (NFIRST), g.person = person;
	g.model = person >= 0 ? PEOPLE[person].model : T.models[r.i (5)], g.variant = person >= 0 ? PEOPLE[person].variant : r.i (5);
	static const float M[5] = { 34, 58, 105, 190, 300 };
	g.money = M[std::clamp (star, 1, 5) - 1] * r.f (.6f, 1.5f) * T.money * CITIES[city].money * (1 + .15f * (float) bonus) * (1 + .02f * (float) level);
	if (type == G_COLLECTOR) g.tickets = (int) (powf (r.f (), 2) * 260 * (float) star) + 30;
	g.stay = r.f (75, 145) * (evNow == EV_RAIN ? 1.5f : 1), g.hunger = r.f (0, .45f), g.mood = 62 + r.f (0, 12), g.speed = r.f (1.5f, 2.0f), g.lane = r.f (-.20f, .20f), g.phase = r.f ();
	bool left = r.i (2);
	float door = r.f (12.3f, 13.7f), side = GH + r.f (1.9f, 2.7f);
	if (inside) {
		for (int k = 0; k < 60; k++) { int x = r.i (GW), z = r.i (GH); if (walk (x, z)) { g.p = { x + .5f, z + .5f }; break; } }
		if (g.p.y == 0) return;
		g.st = GS_LOOK, g.t = r.f (0, 2), g.inside = true, g.stay *= r.f (.4f, 1);
	} else {
		g.p = { left ? -14 - delay * 1.4f : GW + 14 + delay * 1.4f, side };
		g.path = { { door, side }, { door, GH + .4f } }, g.st = GS_WALK, g.next = GS_LOOK;
	}
	guests.push_back (g);
}

void Hall::release (Guest &g)	// quitter sa place ou sa file
{
	if (g.item >= 0 && (size_t) g.item < items.size ()) {
		Item &q = items[(size_t) g.item];
		for (int &s : q.sit) if (s == g.id) s = 0;
		q.line.erase (std::remove (q.line.begin (), q.line.end (), g.id), q.line.end ());
	}
	g.item = g.seat = -1;
}

bool Hall::goSeat (Guest &g, int item, int seat, int then)
{
	Item &q = items[(size_t) item];
	auto v = places (q);
	if ((size_t) seat >= v.size () || !v[(size_t) seat].ok) return false;
	std::vector<v2> path;
	if (!route (g.p, v[(size_t) seat].cx, v[(size_t) seat].cz, false, path)) return false;
	release (g);
	g.path = path, g.at = 0, g.item = item, g.seat = seat, q.sit[(size_t) seat] = g.id, g.st = GS_WALK, g.next = then;
	return true;
}
bool Hall::wander (Guest &g, int next)
{
	int cx = (int) g.p.x, cz = (int) g.p.y;
	for (int k = 0; k < 14; k++) {
		int x = cx + r.i (11) - 5, z = cz + r.i (11) - 5;
		if (!walk (x, z) || z >= GH || crowd[z][x] > 1 || (z > GH - 3 && x > 10 && x < 15)) continue;
		if (route (g.p, x, z, false, g.path)) { g.at = 0, g.st = GS_WALK, g.next = next; return true; }
	}
	return false;
}

void Hall::leave (Guest &g)
{
	release (g);
	g.next = GS_GONE, g.st = GS_WALK, g.at = 0, g.y = 0;
	int cx = r.i (2) + 12;
	if (!g.inside) g.path.clear ();
	else if (!route (g.p, cx, GH, false, g.path)) g.path = { { cx + .5f, GH + .5f } };
	float side = GH + r.f (1.9f, 2.7f);
	g.path.push_back ({ cx + .5f, side }), g.path.push_back ({ r.i (2) ? -15.0f : GW + 15.0f, side });
	if (!g.inside) return;
	g.inside = false;
	g.mood = clampf (g.mood, 0, 100);
	rep += (1.2f + 3.8f * powf (g.mood / 100, 1.15f) - rep) * (g.person >= 0 || (evNow == EV_CRITIC && g.type == G_VIDEO) ? .02f : .0055f);
	rep = clampf (rep, .5f, 5);
	if (g.mood >= 76) { d.happy++, stat[ST_HAPPY]++; emote (g, "i_happy"), say (E_HAPPY, g.p); } else if (g.mood < 38) emote (g, "i_sad");
}

void Hall::wantFood (Guest &g)
{
	int best = -1; float bs = 1e9f;
	for (size_t i = 0; i < items.size (); i++) {
		Item &q = items[i];
		if (q.def < 0 || !q.reach || q.state == 1 || !powered (q)) continue;
		bool bar = q.D ().seat == S_COUNTER;
		if (!bar && !q.shop ()) continue;
		if (bar && !readyN ()) continue;
		if (q.shop () && !have (goodOfItem (q))) continue;
		if (q.shop () && (q.boxN >= boxCap () || priceOf (q) > g.money)) continue;
		int free_ = 0; for (int s : q.sit) free_ += s == 0;
		float s = len (q.mid () - g.p) * .6f + (float) q.line.size () * 5 + (free_ ? 0 : 6) - (bar ? 9 + 1.5f * (float) menuN () : 0) + (q.D ().flags & FL_FOOD ? 0.0f : 5) + r.f (0, 5);
		if ((int) q.line.size () >= (bar ? 5 : 2)) continue;
		if (s < bs) bs = s, best = (int) i;
	}
	if (best < 0) { g.hunger = .55f; g.mood -= snackOk () ? 3 : 5; if (snackOk ()) emote (g, "i_food"); else if (r.i (2)) emote (g, "i_food"); g.t = .5f, g.st = GS_LOOK; g.stay -= 14; return; }
	Item &q = items[(size_t) best];
	for (size_t s = 0; s < q.sit.size (); s++) if (!q.sit[s] && goSeat (g, best, (int) s, GS_ORDER)) return;
	if (wander (g, GS_WAIT)) { release (g); g.item = best, q.line.push_back (g.id), g.wait = 0; }
	else g.st = GS_LOOK, g.t = 1;
}

void Hall::wantPrize (Guest &g)	// le plus gros lot qu'il peut s'offrir
{
	static const float K[3] = { .8f, 1, 1.25f };
	int best = -1, bar = -1;
	for (int k = 0; k < shelfMax (); k++) if (shelf[k] >= 0 && (float) PRIZES[shelf[k]].tickets * K[price[2]] <= (float) g.tickets && (best < 0 || PRIZES[shelf[k]].tickets > PRIZES[best].tickets)) best = shelf[k];
	if (best >= 0) for (size_t i = 0; i < items.size (); i++) if (items[i].def >= 0 && items[i].D ().seat == S_SERVE && items[i].reach) { size_t f = 0; while (f < items[i].sit.size () && items[i].sit[f]) f++; if (f < items[i].sit.size () && (bar < 0 || r.i (2))) bar = (int) i; }
	if (bar < 0) return;
	for (size_t s = 0; s < items[(size_t) bar].sit.size (); s++) if (!items[(size_t) bar].sit[s] && goSeat (g, bar, (int) s, GS_ORDER)) { g.prize = best; return; }
}

void Hall::decide (Guest &g)
{
	const TypeDef &T = TYPES[g.type];
	int cx = std::clamp ((int) g.p.x, 0, GW - 1), cz = std::clamp ((int) g.p.y, 0, GH - 1);
	// l'air du lieu
	g.mood += clampf ((charm[cz][cx] - 4) * .06f, -.6f, 1.3f) - clampf (loud[cz][cx] - 5, 0, 8) * .25f * T.noise;
	int dirty = 0; for (auto &t : trash) dirty += len (t.p - g.p) < 3.5f;
	if (dirty) { g.mood -= (float) std::min (dirty, 4) * .8f * T.dirt; if (dirty > 2 && r.i (3) == 0) emote (g, "i_broom"); }
	bool out = g.stay <= 0 || closing || g.fails > 3;
	if ((out || g.money < 3 || r.f () < .18f) && g.tickets >= 12 && g.prize < 0 && !closing) { wantPrize (g); if (g.st == GS_WALK) return; }
	if (out) { leave (g); return; }
	if (g.hunger > .72f && g.money > 5) { wantFood (g); return; }
	static float w[1024]; float sum = 0; size_t n = std::min<size_t> (items.size (), 1024);
	int open_ = 0;
	for (size_t i = 0; i < n; i++) {
		Item &q = items[i];
		w[i] = 0;
		if (!q.machine () || !q.reach || q.state == 1 || !powered (q)) continue;
		int pr = priceOf (q), base = std::max (1, (int) ((float) pr / (price[0] == 0 ? .7f : price[0] == 2 ? 1.4f : 1)));
		bool give = q.state == 3;
		if (!give && ((float) pr > g.money || q.boxN >= boxCap ())) continue;
		open_++;
		int fr = 0, occ = 0; for (int s : q.sit) if (s) occ++; else fr++;
		if (!fr && (int) q.line.size () >= 2) continue;
		float f = fun (q) / 60 * T.fam[q.D ().fam];
		if (q.game >= 0) { if (g.type == G_VIDEO) f *= 1.5f; if (g.type == G_PRO) f *= .6f + .4f * (float) games[(size_t) q.game].diff; if (g.type == G_FAMILY) f *= 1.3f - .3f * (float) games[(size_t) q.game].diff; }
		if (q.rare >= 0 && (g.type == G_NOSTALGIC || g.type == G_COLLECTOR)) f *= 1.5f;
		if (g.type == G_TEEN || g.type == G_VIDEO) f *= .5f + .5f * novelty (q);
		if (q.D ().tickets && !shelfN () && !(q.D ().flags & FL_CLAW)) f *= .55f;
		if (price[0] == 2 && (g.type == G_TEEN || g.type == G_NOSTALGIC)) f *= .72f;
		if (price[0] == 0) f *= 1.12f;
		for (int k = 0; k < 4; k++) if (g.last[k] == (int) i) f *= .18f + .2f * (float) k;
		f *= 1 + .16f * (float) std::min (occ + (int) q.line.size (), 3);			// le monde attire le monde
		if (q.up & 2) f *= 1.2f;
		if (give) f *= 2.6f;
		if (q.state == 0 && base > (int) g.money / 2) f *= .7f;
		if (((evNow == EV_TOURNEY || evNow == EV_DANCE) && q.D ().fam == evFam) || (evNow == EV_RETRO && (q.D ().fam == RETRO || q.D ().fam == FLIP))) f *= 2.4f;
		if (!fr) f *= .30f;
		f *= expf (-len (q.mid () - g.p) * .085f);
		w[i] = f * f * f, sum += w[i];
	}
	if (sum <= 0) {
		g.fails++, g.mood -= open_ ? 3 : 6, g.stay -= 8;
		if (g.money < 4) { g.stay = 0, g.st = GS_LOOK, g.t = .2f; return; }
		if (!wander (g, GS_LOOK)) g.st = GS_LOOK, g.t = 1.5f;
		return;
	}
	if (r.f () < .06f) for (size_t i = 0; i < items.size (); i++) if (items[i].def >= 0 && items[i].D ().seat == S_BENCH && items[i].reach && r.i (3) == 0) for (size_t s = 0; s < items[i].sit.size (); s++) if (!items[i].sit[s] && goSeat (g, (int) i, (int) s, GS_REST)) return;
	float k = r.f () * sum; size_t b = 0;
	while (b + 1 < n && (k -= w[b]) > 0) b++;
	while (w[b] <= 0 && b > 0) b--;
	Item &q = items[b];
	int first = r.i ((int) q.sit.size ());
	for (size_t s = 0; s < q.sit.size (); s++) { int j = (first + (int) s) % (int) q.sit.size (); if (!q.sit[(size_t) j] && goSeat (g, (int) b, j, GS_PLAY)) { g.fails = 0; return; } }
	// une file : attendre à côté, en regardant
	auto v = places (q);
	for (int k2 = 0; k2 < 10; k2++) {
		int x = v[0].cx + r.i (5) - 2, z = v[0].cz + r.i (5) - 2;
		bool seat = false; for (auto &p : v) seat |= p.cx == x && p.cz == z;
		if (!walk (x, z) || z >= GH || seat || crowd[z][x] > 1) continue;
		if (route (g.p, x, z, false, g.path)) { release (g); g.at = 0, g.item = (int) b, g.st = GS_WALK, g.next = GS_WAIT, g.wait = 0, q.line.push_back (g.id); return; }
	}
	g.st = GS_LOOK, g.t = 1, g.fails++;
}

void Hall::sitDown (Guest &g)	// arrivé à sa place
{
	Item &q = items[(size_t) g.item];
	auto v = places (q);
	const Place &p = v[(size_t) g.seat];
	g.p = p.p, g.y = p.y, g.ry = p.ry, g.pose = p.pose;
	if (g.next == GS_PLAY) {
		int pr = q.state == 3 ? 0 : priceOf (q);
		if (q.state == 1 || (float) pr > g.money || !powered (q) || (pr && q.boxN >= boxCap ())) { release (g); g.p = { p.cx + .5f, p.cz + .5f }, g.y = 0, g.st = GS_LOOK, g.t = .4f; if (q.boxN >= boxCap ()) emote (g, "i_coin"), g.mood -= 2; return; }
		g.money -= (float) pr, g.spent += pr;
		q.box += pr, q.today += pr, q.earned += pr, q.boxN += pr > 0;
		earn (pr, q.mid (), 0);
		g.t = q.D ().dur * r.f (.88f, 1.12f), g.st = GS_PLAY;
		say (E_PLAY, q.mid (), pr, g.item);
	} else if (g.next == GS_ORDER) {
		g.st = GS_ORDER, g.wait = 0, g.pose = PO_IDLE, g.t = q.D ().seat == S_COUNTER ? 4.6f : q.D ().seat == S_SERVE ? 2.4f : q.D ().dur;
	} else if (g.next == GS_EAT) g.st = GS_EAT, g.t = r.f (9, 13), g.pose = PO_EATSIT;
	else g.st = GS_REST, g.t = r.f (6, 10), g.pose = PO_SIT;
}

void Hall::endPlay (Guest &g)
{
	int i = g.item; Item &q = items[(size_t) i];
	const TypeDef &T = TYPES[g.type];
	const Def &D = q.D ();
	Place p = places (q)[(size_t) g.seat];
	bool win = r.f () < .45f;
	float f = fun (q) / 60 * T.fam[D.fam];
	bool gen = q.state == 3;
	g.mood += clampf ((f - .72f) * 9.5f, -3, 7) * (g.mood > 80 ? .5f : 1) + (win ? 1 : -.4f) + (price[0] == 0 ? .8f : price[0] == 2 ? -1.6f : 0) + (gen ? 6 : 0);
	g.plays++, d.plays++, q.plays++, q.playsToday++, stat[ST_PLAYS]++, stat[ST_FAMPLAYS + D.fam]++;
	addXp (1 + D.price / 14);
	if (D.tickets) {
		int n = (int) ((float) D.tickets * r.f (.4f, 1.7f) * (gen ? 3 : 1));
		if (r.f () < .02f) n *= 8, say (E_JACKPOT, q.mid (), n), g.mood += 12;
		if (!(D.flags & FL_CLAW)) g.tickets += n;
		else if (r.f () < .16f) g.mood += 14, emote (g, "p_bear"), stat[ST_PRIZES]++, d.prizes++, d.lots += 6, money -= 6;
	}
	for (int k = 3; k > 0; k--) g.last[k] = g.last[k - 1];
	g.last[0] = i;
	if (win && r.f () < .5f) emote (g, pick<const char *> (r, { "i_happy", "i_star", "i_heart" }));
	else if (!win && f < .7f && r.i (3) == 0) emote (g, "i_soso");
	q.wear = std::min (1.0f, q.wear + .008f + .004f * r.f ());
	bool brk = q.state == 0 && r.f () < .003f + .05f * powf (q.wear, 2.2f) + (d.plays > 6 && stat[ST_REPAIR] == 0 && level < 3 && stat[ST_PLAYS] % 14 == 0 ? .6f : 0);
	bool bug = !brk && q.state == 0 && q.game >= 0 && r.f () < games[(size_t) q.game].bugs * .03f;
	bool bug2 = !brk && q.state == 0 && D.tickets && level > 7 && r.f () < .0008f;
	if (!brk && q.state != 1 && f > .75f && r.f () < (win ? .30f : .45f) && g.stay > 0 && !closing && q.line.empty () && powered (q) && (gen || (g.money >= (float) priceOf (q) && q.boxN < boxCap ()))) {	// « encore une ! »
		if (win && r.i (3) == 0) say (E_COIN, q.mid (), 0, i);
		g.next = GS_PLAY; sitDown (g); return;
	}
	release (g);
	g.p = p.ok ? v2 { p.cx + .5f, p.cz + .5f } : g.p, g.y = 0, g.st = GS_LOOK, g.t = win ? 1.5f : .7f, g.pose = win ? PO_CHEER : r.i (3) ? PO_IDLE : PO_SAD;
	if (win && r.f () < .3f) say (E_COIN, q.mid (), 0, i);
	if (brk) breakDown (i);
	else if (bug || bug2) q.state = 2, say (E_BUG, q.mid (), 0, i);
	// des miettes, des gobelets
	float dirt = .035f; for (const Item &b : items) if (b.def >= 0 && (b.D ().flags & FL_BIN) && len (b.mid () - g.p) < 5) dirt *= .5f;
	if (trash.size () < 60 && r.f () < dirt) trash.push_back ({ g.p + v2 { r.f (-.35f, .35f), r.f (-.35f, .35f) }, r.i (3), r.f (0, 6.28f), trashId++ });
}

void Hall::serveOne (Item &q, Guest &g, float rate)	// servi au comptoir : un plat, parfois deux
{
	(void) rate;
	int m[6], n = 0;
	for (int k : menu) if (k >= 0 && dishReady (k)) m[n++] = k;
	Place p = places (q)[(size_t) g.seat];
	static const float K[3] = { .75f, 1, 1.35f };
	float mul = K[price[1]] * CITIES[city].money * (1 + .15f * (float) bonus) * (evNow == EV_BIRTHDAY ? 1.4f : 1);
	int a = -1; float best = -1;
	for (int i = 0; i < n; i++) {
		const Dish &D = DISHES[m[i]];
		if ((float) D.price * mul > g.money) continue;
		float s = r.f () * 3 + (float) D.fill * .02f + (g.type == G_TEEN ? (float) D.sweet : g.type == G_FAMILY ? (float) D.salt + (float) D.sweet : (float) D.salt) * .4f + (evNow == EV_HEAT ? (float) D.fresh * 2 : 0);
		if (s > best) best = s, a = m[i];
	}
	if (a < 0) { release (g); g.p = { p.cx + .5f, p.cz + .5f }, g.hunger = .3f, g.st = GS_LOOK, g.t = .3f, g.mood -= 3; return; }
	int64_t pay_ = 0; int n2 = 0, b = -1; bool duo = false;
	auto one = [&] (int k) { int pr = std::max (1, (int) ((float) DISHES[k].price * mul * (evNow == EV_HEAT && DISHES[k].fresh ? 1.5f : 1) + .5f)); pay_ += pr, take (k), n2++; };
	one (a);
	for (int i = 0; i < NDUOS; i++) for (int j = 0; j < n; j++) if ((DUOS[i].a == a && DUOS[i].b == m[j]) || (DUOS[i].b == a && DUOS[i].a == m[j])) if (r.f () < .5f + (count ("menuboard") ? .15f : 0)) b = m[j], duo = true;
	if (b < 0 && n > 1 && r.f () < .22f + (count ("menuboard") ? .12f : 0)) { b = m[r.i (n)]; if (b == a) b = -1; }
	if (b >= 0 && (float) (DISHES[a].price + DISHES[b].price) * mul <= g.money) one (b); else duo = false;
	if (duo) pay_ += pay_ / 10;
	g.money -= (float) pay_, g.spent += (int) pay_, money += pay_, d.snack += pay_, stat[ST_EARNED] += pay_, q.today += pay_, q.earned += pay_, q.plays++;
	if (evNow) evGain += pay_;
	d.dishes += n2, stat[ST_DISHES] += n2, addXp (n2 + DISHES[a].price / 16);
	g.mood += (duo ? 7 : 4) + (price[1] == 0 ? 2 : price[1] == 2 ? -3 : 0) + std::min (3.0f, (float) n * .5f), g.hunger = 0, g.stay += 16, g.food = a, g.ate = true;
	say (E_SERVED, g.p, pay_, a);
	release (g);
	g.p = { p.cx + .5f, p.cz + .5f };
	// s'asseoir, ou manger debout
	int bi = -1; size_t bs = 0; float bd = 1e9f;
	for (size_t i = 0; i < items.size (); i++) if (items[i].def >= 0 && items[i].reach && (items[i].D ().seat == S_CHAIRS || items[i].D ().seat == S_BOOTH || items[i].D ().seat == S_STOOLS)) for (size_t s = 0; s < items[i].sit.size (); s++) if (!items[i].sit[s]) { float l = len (items[i].mid () - g.p) + r.f (0, 2); if (l < bd) bd = l, bi = (int) i, bs = s; }
	if (bi >= 0 && goSeat (g, bi, (int) bs, GS_EAT)) { g.mood += 3 + (float) items[(size_t) bi].D ().beauty; return; }
	g.mood -= 3;
	if (!wander (g, GS_EAT)) g.st = GS_EAT, g.t = 7, g.pose = PO_EAT;
}

int Hall::serve (int i)
{
	Item &q = items[(size_t) i];
	for (int id : q.sit) if (Guest *g = guest (id)) if (g->st == GS_ORDER) { serveOne (q, *g, 1); stat[ST_SERVED]++; quests_ (), medals_ (); return 1; }
	return 0;
}

bool Hall::follow (v2 &p, float &ry, std::vector<v2> &path, size_t &at, float v, float dt, float lane)	// vrai : arrivé
{
	float left = v * dt;
	while (at < path.size ()) {
		v2 to = path[at];
		if (lane != 0 && at + 1 < path.size () && to.y < GH) to = to + v2 { lane, -lane };
		v2 e = to - p; float l = len (e);
		if (l > .001f) { float a = face (e.x, e.y), k = a - ry; while (k > PI) k -= 2 * PI; while (k < -PI) k += 2 * PI; ry += k * std::min (1.0f, dt * 12); }
		if (l > left) { p = p + e * (left / l); return false; }
		left -= l, p = to, at++;
	}
	return true;
}

void Hall::stepGuest (Guest &g, float dt)
{
	g.emoT -= dt;
	if (g.inside) {
		g.hunger += dt * (.0085f * TYPES[g.type].hunger + (evNow == EV_HEAT ? .005f : 0)), g.stay -= dt;
	}
	switch (g.st) {
	case GS_WALK: {
		int cx = (int) floorf (g.p.x), cz = (int) floorf (g.p.y);
		int n = inGrid (cx, cz) ? crowd[cz][cx] : 1;
		float v = g.speed * (n > 2 ? .55f : n > 1 ? .8f : 1);
		g.walk += v * dt, g.pose = PO_WALK;
		if (n > 3) g.mood -= dt * .6f;
		if (!g.inside && g.next != GS_GONE && g.p.y < GH + .7f) {	// à la porte
			int in = 0; for (Guest &q : guests) in += q.inside;
			if (in >= capacity () || closing) { d.away += !closing; emote (g, "i_door"); g.path = { { g.p.x, GH + 2.2f }, { r.i (2) ? -15.0f : GW + 15.0f, GH + 2.2f } }, g.at = 0, g.next = GS_GONE; return; }
			g.inside = true, d.guests++, weekG++, stat[ST_GUESTS]++;
		}
		if (!follow (g.p, g.ry, g.path, g.at, v, dt, g.lane)) return;
		g.path.clear (), g.at = 0;
		if (g.next == GS_GONE) { g.st = GS_GONE; return; }
		if (g.next == GS_WAIT) { g.st = GS_WAIT, g.pose = PO_IDLE; return; }
		if (g.item >= 0 && g.seat >= 0) { sitDown (g); return; }
		if (g.next == GS_EAT) { g.st = GS_EAT, g.t = r.f (6, 9), g.pose = PO_EAT; return; }
		g.st = GS_LOOK, g.t = r.f (.3f, 1.2f), g.pose = PO_IDLE;
		return;
	}
	case GS_LOOK: g.t -= dt; if (g.t <= 0) decide (g); return;
	case GS_WAIT: {
		if (g.item < 0) { g.st = GS_LOOK, g.t = .2f; return; }
		Item &q = items[(size_t) g.item];
		v2 e = q.mid () - g.p; g.ry = face (e.x, e.y);
		g.wait += dt, g.mood -= dt * .55f / TYPES[g.type].patience;
		bool shop = q.shop () || q.D ().seat == S_COUNTER;
		if (q.state == 1 || g.wait > 17 * TYPES[g.type].patience || (!shop && q.boxN >= boxCap ())) { if (q.state != 1 && r.i (2)) emote (g, "i_clock"); g.mood -= 4, release (g), g.st = GS_LOOK, g.t = .3f; if (shop) g.hunger = .5f; return; }
		if (g.pose == PO_IDLE && r.f () < dt * .12f) g.pose = PO_CHEER, g.t = 1.4f;
		if (g.pose == PO_CHEER && (g.t -= dt) <= 0) g.pose = PO_IDLE;
		if (!q.line.empty () && q.line[0] == g.id) for (size_t s = 0; s < q.sit.size (); s++) if (!q.sit[s] && goSeat (g, g.item, (int) s, shop ? GS_ORDER : GS_PLAY)) return;
		return;
	}
	case GS_PLAY: g.t -= dt; items[(size_t) g.item].busy = std::max (items[(size_t) g.item].busy, .3f); if (g.t <= 0) endPlay (g); return;
	case GS_ORDER: {
		Item &q = items[(size_t) g.item];
		g.wait += dt;
		if (q.D ().seat == S_COUNTER) {	// un cuisinier s'en occupe (stepWorker)
			if (g.wait > 14) g.mood -= dt * .8f;
			if (g.wait > 30 * TYPES[g.type].patience) { Place p = places (q)[(size_t) g.seat]; release (g); g.p = { p.cx + .5f, p.cz + .5f }, g.hunger = .45f, g.mood -= 8, emote (g, "i_sad"), g.st = GS_LOOK, g.t = .4f; }
			return;
		}
		g.t -= dt;
		if (g.t > 0) return;
		Place p = places (q)[(size_t) g.seat];
		if (q.D ().seat == S_SERVE) {
			static const float K[3] = { .8f, 1, 1.25f };
			const Prize &z = PRIZES[g.prize];
			g.tickets -= (int) ((float) z.tickets * K[price[2]]), money -= z.cost, d.lots += z.cost, d.prizes++, stat[ST_PRIZES]++, q.plays++;
			g.mood += 9 + 2.2f * powf ((float) z.tickets, .34f) + (price[2] == 0 ? 4 : price[2] == 2 ? -4 : 0), emote (g, z.model), addXp (2 + z.tickets / 60);
			say (E_PRIZE, g.p, z.tickets, g.prize);
			g.prize = -2 - g.prize;		// (il l'emporte)
			release (g), g.p = { p.cx + .5f, p.cz + .5f }, g.st = GS_LOOK, g.t = 1.6f, g.pose = PO_CHEER;
			return;
		}
		int pr = priceOf (q);
		if ((float) pr <= g.money && q.boxN < boxCap () && q.state != 1 && take (goodOfItem (q))) {
			g.money -= (float) pr, g.spent += pr, q.box += pr, q.boxN++, q.today += pr, q.earned += pr, q.plays++, q.playsToday++, d.snack += pr, stat[ST_EARNED] += pr, d.dishes++, stat[ST_DISHES]++, addXp (1);
			g.hunger = std::max (0.0f, g.hunger - (q.D ().flags & FL_FOOD ? .6f : .45f)), g.mood += 2 + (float) (q.D ().beauty > 2), g.stay += 6, g.food = q.D ().flags & FL_DRINK ? 1 : 0;
			say (E_SERVED, g.p, pr, -1);
			q.wear += .006f;
			if (r.f () < .002f + .03f * q.wear * q.wear) { int i = g.item; release (g); g.p = { p.cx + .5f, p.cz + .5f }, g.st = GS_LOOK, g.t = 1; breakDown (i); return; }
		} else g.hunger = .4f;
		release (g), g.p = { p.cx + .5f, p.cz + .5f }, g.st = GS_EAT, g.t = 4, g.pose = PO_EAT;
		return;
	}
	case GS_EAT: case GS_REST:
		g.t -= dt;
		if (g.t > 0) return;
		if (g.st == GS_REST) g.mood += 3, g.stay += 8;
		if (g.item >= 0) { Item &q = items[(size_t) g.item]; auto v = places (q); if ((size_t) g.seat < v.size () && v[(size_t) g.seat].ok) g.p = { v[(size_t) g.seat].cx + .5f, v[(size_t) g.seat].cz + .5f }; }
		else if (g.st == GS_EAT && r.f () < .22f && trash.size () < 60) { bool bin = false; for (const Item &b : items) bin |= b.def >= 0 && (b.D ().flags & FL_BIN) && len (b.mid () - g.p) < 5; if (!bin || r.i (3) == 0) trash.push_back ({ g.p + v2 { r.f (-.3f, .3f), r.f (-.3f, .3f) }, r.i (3), r.f (0, 6.28f), trashId++ }); }
		release (g), g.y = 0, g.food = -1, g.st = GS_LOOK, g.t = .3f, g.pose = PO_IDLE;
		return;
	default: return;
	}
}

// --- l'équipe ---------------------------------------------------------------------------------------------------------

int Worker::wage () const { return (int) ((float) TRADES[trade].wage * (1 + .35f * (float) (level - 1)) * (trait == 2 ? .7f : 1) + .5f); }
int Hall::staffMax () const { static const int N[5] = { 2, 5, 10, 15, 20 }; return N[std::clamp (star, 1, 5) - 1]; }
int Hall::places (int trade) const { return trade == T_COOK ? count ("snackbar") * 2 : trade == T_DEV ? count ("desk") : trade == T_MANAGER ? 1 : 99; }
void Hall::candidates ()
{
	cand.clear ();
	for (int i = 0; i < NTRADES; i++) {
		Worker w;
		w.trade = i, w.level = 1 + (level > 12 && r.i (4) == 0) + (level > 20 && r.i (5) == 0), w.trait = r.i (NTRAITS), w.first = r.i (NFIRST), w.model = TRADES[i].model, w.variant = i == T_TECH || i == T_COOK ? r.i (5) : 0;
		if (i != T_DEV && w.trait == 6) w.trait = 0;
		cand.push_back (w);
	}
}
bool Hall::hire (int c)
{
	if (c < 0 || (size_t) c >= cand.size ()) return false;
	Worker w = cand[(size_t) c];
	if (TRADES[w.trade].level > level) return why = tr ("Pas encore : montez de niveau."), say (E_NO), false;
	if (w.trade != T_MANAGER && (int) staff.size () - (manager () != nullptr) >= staffMax ()) return why = tr ("L'équipe est au complet : une étoile de plus l'agrandit."), say (E_NO), false;
	int n = 0; for (auto &q : staff) n += q.trade == w.trade;
	if (n >= places (w.trade)) return why = tr (w.trade == T_COOK ? "Il faut un comptoir du snack (deux cuisiniers par comptoir)." : w.trade == T_MANAGER ? "Un seul intendant suffit." : "Il faut un bureau libre dans le studio."), say (E_NO), false;
	if (money < w.wage ()) return why = tr ("Pas assez d'argent."), say (E_NO), false;
	// (sa première journée se paie avec les autres, sur la facture)
	w.p = { 12.6f, 20.5f };
	staff.push_back (w), stat[ST_HIRED]++;
	Worker k = w; k.first = r.i (NFIRST), k.trait = r.i (NTRAITS), k.level = 1; cand[(size_t) c] = k;
	addXp (10), quests_ ();
	return true;
}
void Hall::fire (int s) { if (s >= 0 && (size_t) s < staff.size ()) staff.erase (staff.begin () + s); for (auto &w : staff) if (w.trade == T_COOK || w.trade == T_DEV) w.item = w.spot = -1, w.task = 0; }

void Hall::stepWorker (Worker &w, float dt)
{
	auto go = [&] (int cx, int cz) { if (!route (w.p, cx, cz, true, w.path)) return false; w.at = 0, w.task = 1; return true; };
	auto gain = [&] (float n) { w.xp += n * (w.has (3) ? 2 : 1); static const float L[3] = { 70, 260, 1e9f }; if (w.xp > L[std::min (w.level, 3) - 1] && w.level < 3) w.level++, say (E_LEVELSTAFF, w.p, w.level, 0, FIRST[w.first]); };
	if (strike () || w.spot == -9) { picket (w, dt); return; }
	float rate = w.rate ();
	if (w.has (1) && !closing) for (Guest &g : guests) if (g.inside && len (g.p - w.p) < 2.5f) g.mood += dt * .16f;
	if (w.has (5) && w.task == 1 && cleanAt (w.p, .7f, false)) gain (.5f);
	if (w.task == 1) {
		w.pose = w.has (0) ? PO_WALK : PO_WALK, w.walk += dt * 1.6f * rate;
		if (!follow (w.p, w.ry, w.path, w.at, 1.55f * std::min (rate, 1.7f), dt, 0)) return;
		w.path.clear (), w.at = 0, w.task = 2, w.t = 0;
	}
	bool ok = w.item >= 0 && (size_t) w.item < items.size () && items[(size_t) w.item].def >= 0;
	if (w.item >= 0 && !ok) w.item = w.spot = -1, w.task = 0;
	switch (w.trade) {
	case T_HOST:
		if (w.task == 2 && ok) {
			Item &q = items[(size_t) w.item]; v2 e = q.mid () - w.p; w.ry = face (e.x, e.y), w.pose = PO_WORK;
			if ((w.t += dt * rate) < 1.1f) return;
			if (q.box) collect (w.item, false), gain (1);
			w.item = -1, w.task = 0; return;
		}
		if (w.task == 2 && w.trash >= 0) { w.pose = PO_WORK; if ((w.t += dt * rate) < .7f) return; if (cleanAt (w.p, .9f, false)) gain (1); w.trash = -1, w.task = 0; return; }
		if (w.task == 2) { w.pose = PO_WAVE; if ((w.t += dt) < 2.5f) return; w.task = 0; }
		if ((w.phase -= dt) > 0) return;
		w.phase = .3f;
		{
			int bi = -1, bt = -1; float b = 1e9f;
			for (size_t i = 0; i < items.size (); i++) {
				Item &q = items[i];
				if (q.def < 0 || q.boxN < 9 || !q.reach) continue;
				bool taken = false; for (auto &o : staff) taken |= &o != &w && o.trade == T_HOST && o.item == (int) i;
				float s = len (q.mid () - w.p) - (float) q.boxN * .7f;
				if (!taken && s < b) b = s, bi = (int) i;
			}
			for (auto &t : trash) { bool taken = false; for (auto &o : staff) taken |= &o != &w && o.trash == t.id; float s = len (t.p - w.p) - 9; if (!taken && s < b) b = s, bi = -1, bt = t.id; }
			if (bi >= 0) { for (auto &p : places (items[(size_t) bi])) if (p.ok && go (p.cx, p.cz)) { w.item = bi; return; } }
			else if (bt >= 0) { for (auto &t : trash) if (t.id == bt && walk ((int) t.p.x, (int) t.p.y) && go ((int) t.p.x, (int) t.p.y)) { w.trash = bt; return; } }
			if (r.i (4) == 0) { int x = (int) w.p.x + r.i (9) - 4, z = (int) w.p.y + r.i (9) - 4; if (walk (x, z) && z < GH) go (x, z); } else w.pose = PO_IDLE;
		}
		return;
	case T_TECH:
		if (w.task == 2 && ok) {
			Item &q = items[(size_t) w.item]; v2 e = q.mid () - w.p; w.ry = face (e.x, e.y), w.pose = PO_WORK;
			w.t += dt * rate * (count ("bench") ? 1.25f : 1);
			if (q.state == 1 || q.state == 2) { if (w.t < 4) return; q.state = 0, q.wear *= .35f, stat[ST_REPAIR]++, addXp (3), gain (3), say (E_FIXED, q.mid (), 0, w.item); if (w.has (7) && r.i (4) == 0) parts++, say (E_PARTS, q.mid (), 1); quests_ (), medals_ (); }
			else if (!strcmp (q.D ().id, "bench")) {
				if (resto.empty ()) { w.item = -1, w.task = 0; return; }
				if (w.t > 6) for (auto &o : items) if (o.def >= 0 && o.state == 1) { w.item = -1, w.task = 0; return; }
				Resto &z = resto[0];
				z.prog += dt * rate / (z.rare >= 0 ? 190.0f : 80.0f), gain (dt * .15f);
				return;
			} else { if (w.t < 3) return; q.wear *= .3f, gain (1); }
			w.item = -1, w.task = 0; return;
		}
		w.task = 0;
		if ((w.phase -= dt) > 0) return;
		w.phase = .4f, w.pose = PO_IDLE;
		{
			int bi = -1; float b = 1e9f;
			for (size_t i = 0; i < items.size (); i++) {
				Item &q = items[i];
				if (q.def < 0) continue;
				bool bench = !strcmp (q.D ().id, "bench") && !resto.empty (), mach = q.machine () || q.shop ();
				if (!bench && (!mach || !q.reach)) continue;
				float s = len (q.mid () - w.p);
				if (bench) s += 40; else if (q.state == 1 || q.state == 2) s -= 100; else if (q.wear > .45f) s += 60 - q.wear * 30; else continue;
				int n = 0; for (auto &o : staff) n += &o != &w && o.item == (int) i;
				if (n < (bench ? 2 : 1) && s < b) b = s, bi = (int) i;
			}
			if (bi >= 0) {
				Item &q = items[(size_t) bi];
				if (!strcmp (q.D ().id, "bench")) { int k = 0; for (auto &o : staff) k += &o != &w && o.item == bi; Place p = behind (q, k); if (p.ok && go (p.cx, p.cz)) { w.item = bi; return; } }
				else for (auto &p : places (q)) if (p.ok && go (p.cx, p.cz)) { w.item = bi; return; }
			}
			if (r.i (6) == 0) { int x = (int) w.p.x + r.i (9) - 4, z = (int) w.p.y + r.i (9) - 4; if (walk (x, z, true) && z < GH) go (x, z); }
		}
		return;
	case T_MANAGER:
		gain (dt * .03f);
		if (w.task == 2) { w.pose = PO_WORK; if ((w.t += dt) < 3) return; w.task = 0; }
		if ((w.phase -= dt) > 0) { w.pose = PO_IDLE; return; }
		w.phase = 4;
		{
			std::vector<int> v; for (size_t i = 0; i < items.size (); i++) if (items[i].def >= 0 && (items[i].shop () || items[i].D ().seat == S_COUNTER || !strcmp (items[i].D ().id, "shelf_s") || (items[i].machine () && r.i (6) == 0))) v.push_back ((int) i);
			if (v.empty ()) return;
			const Item &q = items[(size_t) v[(size_t) r.i ((int) v.size ())]];
			for (int k = 0; k < 6; k++) { int x = q.x + r.i (q.w () + 2) - 1, z = q.z + r.i (q.d () + 2) - 1; if (walk (x, z, true) && z < GH && go (x, z)) return; }
		}
		return;
	case T_COOK: case T_DEV: {
		const char *id = w.trade == T_COOK ? "snackbar" : "desk"; int per = w.trade == T_COOK ? 2 : 1;
		if (w.item < 0) {
			if ((w.phase -= dt) > 0) return;
			w.phase = 1, w.pose = PO_IDLE;
			for (int s = 0; s < per; s++) for (size_t i = 0; i < items.size (); i++) {
				if (items[i].def < 0 || strcmp (items[i].D ().id, id)) continue;
				bool taken = false; for (auto &o : staff) taken |= &o != &w && o.trade == w.trade && o.item == (int) i && o.spot == s;
				if (taken) continue;
				Place p = behind (items[i], w.trade == T_COOK ? s + 1 : 0);
				if (p.ok && go (p.cx, p.cz)) { w.item = (int) i, w.spot = s; return; }
			}
			return;
		}
		Item &q = items[(size_t) w.item];
		Place p = behind (q, w.trade == T_COOK ? w.spot + 1 : 0);
		w.p = p.p, w.ry = p.ry;
		if (w.trade == T_DEV) { w.pose = PO_WORK; if (!proj.on || proj.dil >= 0) w.pose = PO_SIT; else gain (dt * .12f); return; }
		Guest *c = nullptr; for (int g : q.sit) if (Guest *o = guest (g)) if (o->st == GS_ORDER && (!c || o->wait > c->wait)) c = o;
		if (!c) { w.pose = PO_IDLE, w.t = 0; return; }
		w.pose = PO_WORK;
		if ((w.t += dt * rate * (count ("kitchen") ? 1.2f : 1)) < 4.2f) return;
		w.t = 0, serveOne (q, *c, rate), gain (1);
		return;
	}
	}
}

// --- le studio --------------------------------------------------------------------------------------------------------

std::string Hall::gameName (int g, int t, int touch, uint32_t k) const
{
	const char *G = tr (GENRES[g].word), *T = tr (THEMES[t].word), *O = tr (TOUCHES[touch].word);
	switch (k % 6) {
	case 0: return std::string (T) + " " + G;
	case 1: return std::string (O) + " " + T;
	case 2: return std::string (T) + " " + G + " " + O;
	case 3: return std::string ("Super ") + T + " " + G;
	case 4: return std::string (T) + " " + G + " 3000";
	default: return std::string ("Mega ") + T + " " + O;
	}
}
int64_t Hall::projCost (int s) const { return (int64_t) ((900 + 700 * star * star + 260 * std::min<int> ((int) games.size (), 12)) * (s >= 0 ? .8f : 1)); }
float Hall::devRate () const
{
	float v = 0; int n = 0;
	if (strike ()) return 0;
	for (auto &w : staff) if (w.trade == T_DEV) v += w.rate () * (n++ ? .7f : 1);
	return v * (count ("coffee") ? 1.12f : 1);
}
bool Hall::startGame (int g, int t_, int touch, int diff, int sequel)
{
	if (proj.on) return why = tr ("Un jeu est déjà en cours."), say (E_NO), false;
	if (!devRate ()) return why = tr ("Il faut un créateur à son bureau."), say (E_NO), false;
	int64_t c = projCost (sequel);
	if (money < c) return why = tr ("Pas assez d'argent."), say (E_NO), false;
	pay (c), d.other -= c;
	proj = Project ();
	proj.on = true, proj.genre = g, proj.theme = t_, proj.touch = touch, proj.diff = diff, proj.cost = (int) c, proj.days = 1.7f;
	proj.name = gameName (g, t_, touch, r.next ());
	if (sequel >= 0) { Game &o = games[(size_t) sequel]; proj.sequel = o.sequel + 1; std::string b = o.name; if (o.sequel) while (!b.empty () && b.back () != ' ') b.pop_back (); while (!b.empty () && b.back () == ' ') b.pop_back (); static const char *R[] = { "", " II", " III", " IV", " V", " VI", " VII", " VIII", " IX", " X" }; proj.name = b + R[std::min (proj.sequel, 9)]; proj.hype = .1f + .3f * (float) std::max (0, o.score - 60) / 40, proj.score = (float) (o.score - 60) * .06f; }
	return true;
}
void Hall::answer (int c)
{
	if (!proj.on || proj.dil < 0) return;
	const Choice &k = DILEMMAS[proj.dil].c[c];
	int64_t n = (int64_t) proj.cost * k.cost / 100;
	pay (n), d.other -= n;
	proj.days = std::max (.6f, proj.days + k.days), proj.score += k.score * 10 * r.f (.7f, 1.2f), proj.bugs = clampf (proj.bugs + k.bugs, 0, 1), proj.hype += k.hype;
	proj.dil = -1;
}
void Hall::release (Project &p)
{
	Game g;
	int m = MATCH[p.genre][p.theme], best = 0, n = 0; bool inv = false, seen = false;
	for (auto &w : staff) if (w.trade == T_DEV) best = std::max (best, w.level), n++, inv |= w.has (6);
	for (auto &o : games) seen |= o.genre == p.genre && o.theme == p.theme && !p.sequel && day - o.day < 14;
	float s = 27 + 13.5f * (float) m + 5 * (float) TOUCHES[p.touch].with[p.genre] + 4 * (float) best + 2.5f * (float) std::min (n - 1, 3) + (inv ? 5 : 0) + (count ("whiteboard") ? 3 : 0) + p.score - (seen ? 14 : 0) + r.f (-5, 5);
	g.name = p.name, g.genre = p.genre, g.theme = p.theme, g.touch = p.touch, g.diff = p.diff, g.sequel = p.sequel, g.day = day, g.copies = 1, g.score = std::clamp ((int) s, 12, 100), g.bugs = p.bugs * (count ("server") ? .4f : 1), g.hype = p.hype;
	known[p.genre][p.theme] = (uint8_t) (m + 1);
	games.push_back (g);
	Item q; q.def = defOf ("stu0"), q.game = (int) games.size () - 1, q.skin = p.theme;
	stock.push_back (q);
	p.on = false;
	stat[ST_GAMES]++, stat[ST_HITS] += g.score >= 80;
	addXp (30 + g.score + level * 6);
	rep = clampf (rep + (float) (g.score - 55) * .002f, .5f, 5);
	say (E_GAME, { -1, -1 }, g.score, (int) games.size () - 1);
	quests_ (), medals_ ();
}
int64_t Hall::copyCost (int g) const { const Game &q = games[(size_t) g]; return 500 + (int64_t) q.score * 14 * star; }
bool Hall::copy (int g)
{
	Game &q = games[(size_t) g];
	if (q.copies >= 3) return why = tr ("Trois bornes au plus par jeu."), say (E_NO), false;
	if (money < copyCost (g)) return why = tr ("Pas assez d'argent."), say (E_NO), false;
	pay (copyCost (g)), d.other -= copyCost (g), q.copies++;
	Item i; i.def = defOf ("stu0"), i.game = g, i.skin = q.theme; stock.push_back (i);
	return true;
}
int64_t Hall::licence (int g) const { const Game &q = games[(size_t) g]; float a = expf (-(float) (day - q.day) / 25); return (int64_t) ((float) projCost () * .32f * powf ((float) q.score / 55, 3.2f) * (.35f + .65f * a) * (1 + q.hype)); }
bool Hall::sellLicence (int g)
{
	Game &q = games[(size_t) g];
	if (q.sold) return false;
	int64_t n = licence (g);
	q.sold = 1, money += n, d.other += n, stat[ST_EARNED] += n, stat[ST_LICENCES]++, addXp (20 + level * 4);
	say (E_MONEY, { -1, -1 }, n, 1), quests_ ();
	return true;
}

// --- le marché --------------------------------------------------------------------------------------------------------

void Hall::market ()
{
	lots.clear ();
	int have = 0; bool own[NRARES] = {};
	auto mark = [&] (const Item &i) { if (i.rare >= 0) own[i.rare] = true, have++; };
	for (auto &i : items) mark (i);
	for (auto &i : stock) mark (i);
	for (auto &i : resto) if (i.rare >= 0) own[i.rare] = true, have++;
	for (int k = 0; k < 3; k++) {
		Lot l;
		std::vector<int> free_; for (int i = 0; i < NRARES; i++) if (!own[i]) free_.push_back (i);
		if (k == 0 && !free_.empty () && r.f () < .72f) l.kind = 1, l.rare = free_[(size_t) r.i (std::min<int> ((int) free_.size (), 3 + star))], l.value = RARES[l.rare].price * 260;
		else if (k == 2) l.kind = 2, l.n = 5 + r.i (4) + star * 2, l.value = l.n * 130;
		else { std::vector<int> v; for (int i = 0; i < NDEFS; i++) if (DEFS[i].cat == K_ARCADE && DEFS[i].level <= level + 2 && DEFS[i].level > level - 14) v.push_back (i); if (v.empty ()) continue; l.def = v[(size_t) r.i ((int) v.size ())], l.value = DEFS[l.def].cost * 55 / 100; }
		l.value = (int) ((float) l.value * CITIES[city].build), l.bid = l.value * 45 / 100, l.limit = (int) ((float) l.value * r.f (.6f, 1.25f));
		lots.push_back (l);
	}
}
int64_t Hall::bidOf (int l) const { const Lot &q = lots[(size_t) l]; return q.bid + std::max (10, q.value / 10); }
bool Hall::bid (int l)	// surenchérir ; l'autre suit, ou pas
{
	Lot &q = lots[(size_t) l];
	int64_t n = bidOf (l);
	if (q.state) return false;
	if (money < n) return why = tr ("Pas assez d'argent."), say (E_NO), false;
	q.bid = (int) n;
	if (q.bid + q.value / 12 < q.limit) { q.bid += q.value / 12; return true; }	// Barnabé remonte
	q.state = 3;
	return true;
}
void Hall::settle (int l)
{
	Lot &q = lots[(size_t) l];
	if (q.state != 3) { if (!q.state) q.state = 2; return; }
	q.state = 1, pay (q.bid), d.other -= q.bid, stat[ST_AUCTIONS]++, addXp (15 + level * 2);
	if (q.kind == 2) parts += q.n, say (E_PARTS, { -1, -1 }, q.n);
	else { Resto z; z.def = q.kind ? defOf ("rare0") : q.def, z.rare = q.rare; resto.push_back (z); }
	quests_ (), medals_ ();
}
bool Hall::polish (int i)
{
	(void) i;
	if (resto.empty ()) return false;
	resto[0].prog += resto[0].rare >= 0 ? .018f : .04f;
	return true;
}

// --- ce qui se passe --------------------------------------------------------------------------------------------------

int64_t Hall::eventCost (int e) const { int64_t in = hist.empty () ? 300 : hist.back ().in (); return std::max<int64_t> (100, in) * EVENTS[e].cost / 100; }
bool Hall::canLaunch (int e, std::string *y) const
{
	const EventDef &q = EVENTS[e];
	auto no = [&] (const char *s, int n = 0) { if (y) { char t[200]; snprintf (t, sizeof t, tr (s), n); *y = t; } return false; };
	if (level < q.level) return no ("À partir du niveau %d.", q.level);
	if (star < q.star) return no ("À partir de %d étoiles.", q.star);
	if (night || closing || t > DAYLEN - 60) return no ("Trop tard pour aujourd'hui.");
	if (evNow) return no ("Un événement à la fois.");
	if (cool[e] > day) return cool[e] - day == 1 ? no ("De nouveau possible demain.") : no ("De nouveau possible dans %d jours.", cool[e] - day);
	if (e == EV_TOURNEY) { bool ok = false; for (int f = 1; f < NFAM; f++) ok |= countFam (f, true) >= 3; if (!ok) return no ("Il faut trois machines d'une même famille, en état."); }
	if (e == EV_DANCE && !countFam (MUSIC, true)) return no ("Il faut une machine de musique en état.");
	if (e == EV_BIRTHDAY && (!count ("snackbar") || count ("table2") + count ("booth") + count ("stools") < 3)) return no ("Il faut un comptoir et trois tables.");
	if (e == EV_RETRO && countFam (RETRO, true) + countFam (FLIP, true) < 5) return no ("Il faut cinq bornes rétro ou flippers.");
	if (money < eventCost (e)) return no ("Pas assez d'argent.");
	return true;
}
bool Hall::launch (int e)
{
	if (!canLaunch (e, &why)) return say (E_NO), false;
	pay (eventCost (e)), d.other -= eventCost (e), cool[e] = day + (e == EV_HAPPY ? 2 : 4), stat[ST_EVENTS]++;
	startEvent (e), quests_ (), medals_ ();
	return true;
}
void Hall::startEvent (int e)
{
	evNow = e, evT = EVENTS[e].dur, evGain = 0, evItem = -1, evFam = MUSIC, breakers = 3;
	if (e == EV_TOURNEY) { evFam = RETRO; for (int f = 1; f < NFAM; f++) if (countFam (f, true) > countFam (evFam, true)) evFam = f; for (int i = 0; i < 6; i++) spawnGuest (G_PRO, (float) i); }
	else if (e == EV_DANCE) for (int i = 0; i < 7; i++) spawnGuest (G_TEEN, (float) i);
	else if (e == EV_BIRTHDAY) for (int i = 0; i < 10; i++) spawnGuest (G_FAMILY, (float) i);
	else if (e == EV_RETRO) for (int i = 0; i < 7; i++) spawnGuest (G_NOSTALGIC, (float) i);
	else if (e == EV_BUS) for (int i = 0; i < 20; i++) spawnGuest (r.i (NTYPES), 1 + (float) i * .5f);
	else if (e == EV_SCHOOL) for (int i = 0; i < 14; i++) spawnGuest (G_TEEN, 1 + (float) i * .5f);
	else if (e == EV_CRITIC) spawnGuest (G_VIDEO, 0);
	else if (e == EV_POWER) { trip = false; for (size_t i = 0; i < items.size (); i++) if (items[i].def >= 0 && !powered (items[i])) cut ((int) i); }
	else if (e == EV_ALERT) alertBad = 0;
	else if (e == EV_TRUCKS) { for (Order &o : orders) if (o.day > day) o.day++; }
	else if (e == EV_RECORD) { std::vector<int> v; for (size_t i = 0; i < items.size (); i++) if (items[i].machine () && items[i].state == 0 && items[i].reach) v.push_back ((int) i); if (v.empty ()) { evNow = 0; return; } evItem = v[(size_t) r.i ((int) v.size ())], items[(size_t) evItem].wear = std::max (items[(size_t) evItem].wear, .3f); }
	say (E_EVENT, { -1, -1 }, 0, e);
}
void Hall::breaker () { if (trip) { say (E_BREAKER, { -1, -1 }, --breakers); if (breakers <= 0) trip = false, heat = -8; return; } if (evNow != EV_POWER) return; breakers--, say (E_BREAKER, { -1, -1 }, breakers); if (breakers <= 0) evT = 0; }
void Hall::endEvent ()
{
	int e = evNow; std::string s;
	int64_t n = evGain;
	evNow = 0;
	char b[256] = "";
	switch (e) {
	case EV_INSPECT: {
		int bad = (int) trash.size (); for (auto &q : items) bad += q.def >= 0 && q.state == 1 ? 2 : 0;
		if (bad <= 3 + star) n = 60 * star * star + 100, money += n, d.other += n, rep = std::min (5.0f, rep + .12f), snprintf (b, sizeof b, "%s", tr ("Impeccable ! L'inspecteur a même souri."));
		else n = contracts & CT_INSURE ? 0 : -std::min<int64_t> (std::max<int64_t> (money, 0) / 10, 80 * star * star), money += n, d.other += n, rep = std::max (.5f, rep - .10f), snprintf (b, sizeof b, "%s", tr ("Trop de déchets ou de pannes : une amende."));
		break;
	}
	case EV_RECORD:
		if (evItem >= 0 && items[(size_t) evItem].state != 1) { rep = std::min (5.0f, rep + .08f), spawn += 6; n = 40 * star * star + 60, money += n, d.other += n; snprintf (b, sizeof b, tr ("Record battu sur %s ! On en parle partout."), itemName (items[(size_t) evItem]).c_str ()); }
		else n = 0, snprintf (b, sizeof b, "%s", tr ("La machine a lâché à un point du record. Quel silence."));
		evItem = -1;
		break;
	case EV_CRITIC: if (rep > 3.4f && trash.size () < 6) rep = std::min (5.0f, rep + .15f), n = 0, snprintf (b, sizeof b, "%s", tr ("« Une adresse à retenir. » Elle a repris un donut.")); else rep = std::max (.5f, rep - .06f), n = 0, snprintf (b, sizeof b, "%s", tr ("« Du potentiel. » C'est dit poliment.")); break;
	case EV_POWER: snprintf (b, sizeof b, "%s", tr (breakers <= 0 ? "Et la lumière fut. Bien joué !" : "Le courant est revenu tout seul.")); if (breakers <= 0) addXp (10 + level); n = 0; break;
	case EV_ALERT: if (alertBad < 15) n = (int64_t) (cap () * 12), money += n, d.other += n, snprintf (b, sizeof b, "%s", tr ("Le réseau a tenu, en partie grâce à vous.")); else n = 0, snprintf (b, sizeof b, "%s", tr ("Le réseau a tenu. Sans votre aide.")); break;
	case EV_TRUCKS: n = 0, snprintf (b, sizeof b, "%s", tr ("Les camions repartent. Les livraisons ont un jour de retard.")); break;
	default: snprintf (b, sizeof b, "%s", tr ("C'était une belle affluence.")); if (EVENTS[e].launched) rep = std::min (5.0f, rep + .04f), addXp (15 + level * 5); break;
	}
	say (E_EVENTEND, { -1, -1 }, n, e, b);
	quests_ ();
}
void Hall::stepEvent (float dt)
{
	if (evNow) {
		evT -= dt;
		if (evNow == EV_RECORD && evItem >= 0 && items[(size_t) evItem].state == 1) evT = 0;
		if (evT <= 0) endEvent ();
	} else if (evPlan && t > evAt && !closing) { int e = evPlan; evPlan = 0; startEvent (e); }
}

// --- la progression ---------------------------------------------------------------------------------------------------

int64_t Hall::need (int lv) const { return (int64_t) (46 * powf ((float) lv, 2.0f) + 10) / 5 * 5; }
void Hall::addXp (int n, v2 p, bool show)
{
	xp += n;
	if (show) say (E_XP, p, n);
	while (level < maxLevel () && xp >= need (level)) {
		xp -= need (level), level++;
		int64_t g = 60 + 18 * level * level;
		money += g, parts += level % 3 == 0 ? 2 : 0;
		say (E_LEVEL, { -1, -1 }, level);
		quests_ ();
	}
	if (level >= maxLevel ()) xp = std::min (xp, need (level));
}
float Hall::beauty () const
{
	float s = 0; int n = 0;
	for (int z = 0; z < GH; z++) for (int x = 0; x < GW; x++) if (walk (x, z)) s += charm[z][x], n++;
	return n ? s / (float) n * 3.2f : 0;
}
int64_t Hall::value (const Goal &g, const QRun *q, int k) const
{
	if (g.stat < ST_COUNTERS) return stat[g.stat] - (q ? q->base[k] : 0);
	int64_t n = 0;
	switch (g.stat) {
	case S_MACHINES: for (auto &i : items) n += i.machine (); return n;
	case S_DAYGUESTS: return std::max (bestDay, d.guests);
	case S_DAYMONEY: return std::max (bestMoney, d.in ());
	case S_DAYDISHES: n = d.dishes; for (auto &h : hist) n = std::max<int64_t> (n, h.dishes); return n;
	case S_RATING: return (int64_t) (rep * 10 + .001f);
	case S_CORNERS: return (int64_t) corners.size ();
	case S_STAFF: return (int64_t) staff.size ();
	case S_BESTGAME: for (auto &i : games) n = std::max<int64_t> (n, i.score); return n;
	case S_FAMILIES: for (int f = 1; f < NFAM; f++) n += countFam (f) > 0; return n;
	case S_LEVEL: return level;
	case S_HAVE: return count (g.what);
	case S_MENU: return menuN ();
	case S_SHELF: return shelfN ();
	case S_BEAUTY: return (int64_t) beauty ();
	case S_STAR: return star;
	case S_COMBO: return bestCombo;
	case S_ROOM: return open (g.what[0] - '0');
	case S_MATCHES: for (auto &a : known) for (uint8_t b : a) n += b > 0; return n;
	default: return 0;
	}
}
int Hall::goalsDone () const { if (star >= 5) return 0; int n = 0; for (auto &g : STARS[star].g) n += value (g) >= g.n; return n; }
bool Hall::starReady () const { return star < 5 && goalsDone () >= 3 && level >= maxLevel () - (star == 1 ? 1 : 2); }
void Hall::nextStar ()
{
	if (!starReady ()) return;
	star++;
	int64_t g = 300 * star * star * star;
	money += g, parts += 4 * star;
	say (E_STAR, { -1, -1 }, g, star);
	addXp (0), candidates (), quests_ ();
	if (star == 2) tell (TL_STAR2); else if (star == 3) tell (TL_STAR3); else if (star == 4) tell (TL_STAR4);
}
bool Hall::questReady (const QRun &q) const { const QuestDef &Q = QUESTS[q.q]; for (int k = 0; k < 3; k++) if (Q.g[k].text && value (Q.g[k], &q, k) < Q.g[k].n) return false; return true; }
void Hall::claim (int qi)
{
	QRun q = quests[(size_t) qi];
	if (!questReady (q)) return;
	const QuestDef &Q = QUESTS[q.q];
	money += Q.coins, d.other += Q.coins, parts += Q.parts, questDone[(size_t) q.q] = 1;
	quests.erase (quests.begin () + qi);
	say (E_QUEST, { -1, -1 }, Q.coins, q.q);
	addXp (Q.xp, { -1, -1 }, true);
	quests_ ();
}
void Hall::quests_ ()
{
	questDone.resize ((size_t) NQUESTS, 0);
	for (int i = 0; i < NQUESTS && quests.size () < 3; i++) {
		const QuestDef &Q = QUESTS[i];
		if (questDone[(size_t) i] || Q.level > level || Q.star > star || (Q.after >= 0 && !questDone[(size_t) Q.after] && i < 5)) continue;
		if (std::any_of (quests.begin (), quests.end (), [&] (const QRun &q) { return q.q == i; })) continue;
		QRun q; q.q = i;
		for (int k = 0; k < 3; k++) if (Q.g[k].text && Q.g[k].stat < ST_COUNTERS && Q.g[k].stat != ST_WEEKS && Q.g[k].stat != ST_RARES && Q.g[k].stat != ST_GAMES && Q.g[k].stat != ST_AUCTIONS && Q.g[k].stat != ST_LICENCES && Q.g[k].stat != ST_HIRED && Q.g[k].stat != ST_UPGRADES) q.base[k] = stat[Q.g[k].stat];
		quests.push_back (q);
		say (E_NEWQUEST, { -1, -1 }, i);
	}
}
void Hall::medals_ ()
{
	for (int i = 0; i < NMEDALS; i++) while (medal[i] < 3 && value ({ MEDALS[i].stat, nullptr, 0, nullptr }) >= MEDALS[i].n[medal[i]]) {
		medal[i]++;
		int64_t g = 150 * medal[i] * medal[i] * std::max (1, level / 2);
		money += g, parts += medal[i];
		say (E_MEDAL, { -1, -1 }, g, i);
	}
}
int64_t Hall::borrowable () const { return loan > 0 ? 0 : 400 * star * star + 100 * level + lastBill; }
bool Hall::borrow () { int64_t n = borrowable (); if (!n) return false; money += n, loan = n * 11 / 10; return true; }

// --- le temps ---------------------------------------------------------------------------------------------------------

void Hall::tick (float dt)
{
	played += dt;
	comboT -= dt;
	if (night) return;
	t += dt;
	memset (crowd, 0, sizeof crowd);
	int in = 0;
	for (Guest &g : guests) { in += g.inside; int x = (int) floorf (g.p.x), z = (int) floorf (g.p.y); if (x >= 0 && x < GW && z >= 0 && z <= GH) crowd[z][x]++; }
	if (t >= DAYLEN && !closing) { closing = true, say (E_CLOSE); for (Guest &g : guests) if (g.st == GS_LOOK || g.st == GS_WAIT || g.st == GS_REST) g.stay = 0, g.t = 0, g.st = g.st == GS_WAIT ? (release (g), GS_LOOK) : g.st; if (evNow) evT = 0; }
	if (!closing && t < DAYLEN - 14) {
		spawn += arrivals () * dt;
		while (spawn >= 1) {
			spawn--;
			float w[NTYPES], sum = 0;
			for (int k = 0; k < NTYPES; k++) {
				w[k] = TYPES[k].star <= star ? 1 : 0;
				if (k == G_NOSTALGIC) w[k] *= .5f + .12f * (float) (countFam (RETRO) + countFam (FLIP)); else if (k == G_FAMILY) w[k] *= .7f + .10f * (float) countFam (TICKETS) + (menuN () && count ("snackbar") ? .5f : 0); else if (k == G_TEEN) w[k] *= 1.1f + .15f * (float) countFam (MUSIC); else if (k == G_VIDEO) w[k] *= .3f + .12f * (float) games.size (); else if (k == G_COLLECTOR) w[k] *= shelfN () ? .25f + .05f * (float) shelfN () : 0; else if (k == G_PRO) w[k] *= .5f + .06f * (float) countFam (SIMU);
				if ((evNow == EV_VIRAL && k == G_VIDEO) || ((evNow == EV_SCHOOL || evNow == EV_DANCE || evNow == EV_HAPPY) && k == G_TEEN) || (evNow == EV_TOURNEY && k == G_PRO) || (evNow == EV_RETRO && k == G_NOSTALGIC) || (evNow == EV_BIRTHDAY && k == G_FAMILY)) w[k] = w[k] * 3 + .5f;
				sum += w[k];
			}
			float x = r.f () * sum; int k = 0; while (k + 1 < NTYPES && (x -= w[k]) > 0) k++;
			if (guests.size () < 190) spawnGuest (k);
		}
		if (!spoken && t > 40 && !quests.empty ()) { spoken = true; int who = QUESTS[quests[(size_t) r.i ((int) quests.size ())].q].who; if (who != W_ZOE && who != W_MARCEL && who != W_ISA) spawnGuest (who == W_ROBERT ? G_COLLECTOR : who == W_NINA ? G_VIDEO : who == W_LEO ? G_PRO : G_NOSTALGIC, 0, who); }
	}
	for (size_t i = 0; i < guests.size (); i++) stepGuest (guests[i], dt);
	for (size_t i = 0; i < guests.size ();) if (guests[i].st == GS_GONE) { release (guests[i]); if (i + 1 < guests.size ()) guests[i] = std::move (guests.back ()); guests.pop_back (); } else i++;
	for (size_t i = 0; i < staff.size (); i++) stepWorker (staff[i], dt);
	for (Item &q : items) { q.hit = std::max (0.0f, q.hit - dt * 3); if (q.state == 3) { if ((q.busy -= dt) <= 0) q.state = 0; } else q.busy = std::max (0.0f, q.busy - dt); }
	stepEvent (dt);
	econTick (dt);
	// le studio et l'atelier avancent pendant la journée
	if (proj.on && proj.dil < 0) {
		proj.prog += dt / DAYLEN * devRate () / proj.days;
		if (proj.asked < 2 && proj.prog > (proj.asked ? .70f : .32f)) { static int last = -1; int k; do k = r.i (NDILEMMAS); while (k == last); last = k, proj.dil = k, proj.asked++, say (E_DILEMMA, { -1, -1 }, k); }
		if (proj.prog >= 1) release (proj);
	}
	if (!resto.empty () && resto[0].prog >= 1) {
		Resto z = resto[0]; resto.erase (resto.begin ());
		Item q; q.def = z.def, q.rare = z.rare, q.skin = z.rare >= 0 ? NTHEMES + z.rare : 0, q.up = z.rare >= 0 ? 0 : 1;
		stock.push_back (q);
		if (z.rare >= 0) stat[ST_RARES]++, rep = std::min (5.0f, rep + .05f);
		addXp (z.rare >= 0 ? 60 + level * 5 : 15), say (E_RESTORED, { -1, -1 }, 0, z.rare >= 0 ? 1000 + z.rare : z.def), quests_ (), medals_ ();
	}
	static float slow; if ((slow += dt) > 1) slow = 0, quests_ (), medals_ ();
	if (closing && (in == 0 || t > DAYLEN + 22)) endDay ();
}

void Hall::endDay ()
{
	for (size_t i = 0; i < items.size (); i++) if (items[i].def >= 0) collect ((int) i, false);
	ev.erase (std::remove_if (ev.begin (), ev.end (), [] (const Ev &e) { return e.k == E_MONEY; }), ev.end ());
	for (Guest &g : guests) release (g);
	guests.clear ();
	for (auto &w : staff) w.path.clear (), w.task = 0, w.pose = PO_IDLE;
	econNight ();
	if (loan > 0) { int64_t n = std::min (loan, std::max<int64_t> (d.in () / 5, 20)); loan -= n, money -= n, d.other -= n; }
	d.day = day, d.rep = rep;
	bestDay = std::max (bestDay, d.guests), bestMoney = std::max<int64_t> (bestMoney, d.in ());
	hist.push_back (d); if (hist.size () > 21) hist.erase (hist.begin ());
	stat[ST_DAYS]++, night = true, closing = false;
	if (weekday () == 6) {
		lastWeek[0] = weekG, lastWeek[1] = rivalG;
		bool win = weekG > rivalG; weeks++;
		if (win) { stat[ST_WEEKS]++; int64_t g = 250 * star * star * star; money += g, parts += 2 + star; }
		say (E_WEEK, { -1, -1 }, win);
	}
	for (Item &q : items) if (q.def >= 0) q.age++;
	if (weekday () == 6) makeBill ();
	say (E_NIGHT), quests_ (), medals_ ();
}

void Hall::nextDay ()
{
	if (!night) return;
	night = closing = false, day++, t = 0, d = DaySum (), spawn = std::min (7.0f, 1.2f + (float) capacity () * .05f), spoken = false;
	for (Item &q : items) q.today = 0, q.playsToday = 0, q.line.clear (), q.sit.assign (q.sit.size (), 0);
	for (auto &w : staff) if (w.trade == T_HOST || w.trade == T_TECH) w.p = { 12.6f, 20.5f }, w.item = w.trash = -1; else if (w.item < 0) w.p = { 12.6f, 20.5f };
	if (weekday () == 0) {
		static const int F[5] = { 170, 480, 900, 1450, 1900 };
		int64_t last = lastWeek[0];
		rivalG = std::max<int64_t> ((int64_t) ((float) F[std::clamp (star, 1, 5) - 1] * r.f (.9f, 1.1f)), (int64_t) ((float) last * r.f (.82f, 1.06f))), weekG = 0;
		if (open (R_SHOP)) market ();
	}
	if (count ("press")) parts += count ("press");
	candidates ();
	evNow = evPlan = 0, evItem = -1;
	if (day > 3 && r.f () < .5f) {
		std::vector<int> v;
		for (int e = 1; e < NEVENTS; e++) if (!EVENTS[e].launched && EVENTS[e].level <= level && EVENTS[e].star <= star && cool[e] <= day && !(e == EV_POWER && (gadgets & GR_BATTERY)) && !(e == EV_ALERT && !grid) && !(e == EV_TRUCKS && !count ("snackbar"))) v.push_back (e);
		if (!v.empty ()) evPlan = v[(size_t) r.i ((int) v.size ())], evAt = r.f (50, 190), cool[evPlan] = day + 6;
	}
	econMorning ();
	rebuild (), quests_ ();
	say (E_MORNING);
}

void Hall::fresh (const std::string &nm, uint32_t sd, int cty, int bon, bool help)
{
	*this = Hall ();
	assist = help; for (int &k : hold) k = -1;
	name = nm, seed = sd, r.s = sd * 2654435761u | 1, city = cty, bonus = bon;
	money = 400 + 300 * bon, parts = 2, rep = 3.0f;
	for (int i = 0; i < NROOMS; i++) floorS[i] = 0, wallS[i] = 0;
	style (false, R_HALL, 1), style (true, R_HALL, 1);	// (le garage : béton et murs gris)
	rebuild ();
	auto put = [&] (const char *id, int x, int z, int k) { Item q; q.def = defOf (id), q.x = x, q.z = z, q.r = k, q.wear = .2f; items.push_back (q); };
	put ("cab_shoot", 10, 14, 0), put ("cab_maze", 11, 14, 0);
	rebuild ();
	candidates (), quests_ ();
	rivalG = 130, spawn = 3.2f;
	ev.clear ();
}

// --- la sauvegarde : une seule description pour écrire et relire ------------------------------------------------------

struct Ar {
	bool in; std::string s; size_t p = 0; bool bad = false; int v = 2;	// v : la version du fichier (KA1, KA2)
	void num (double &v) { if (!in) { char t[40]; snprintf (t, sizeof t, "%.9g ", v); s += t; return; } if (p >= s.size ()) { bad = true; v = 0; return; } char *e; const char *b = s.c_str () + p; v = strtod (b, &e); if (e == b) bad = true; p = (size_t) (e - s.c_str ()) + 1; }
	template<class T> void io (T &v) { if constexpr (std::is_integral_v<T> && sizeof (T) == 8) { if (!in) { s += std::to_string (v) + " "; return; } char *e; const char *b = s.c_str () + std::min (p, s.size ()); v = (T) strtoll (b, &e, 10); if (e == b) bad = true; p = (size_t) (e - s.c_str ()) + 1; } else { double q = (double) v; num (q); if (in) v = std::is_same_v<T, bool> ? (T) (q != 0) : (T) q; } }
	void io (std::string &v) { int n = (int) v.size (); io (n); if (!in) { s += v + " "; return; } if (n < 0 || n > 400 || p + (size_t) n > s.size ()) { bad = true; return; } v = s.substr (p, (size_t) n), p += (size_t) n + 1; }
	template<class T, class F> void vec (std::vector<T> &v, F f, int max = 2000) { int n = (int) v.size (); io (n); if (in) { if (bad || n < 0 || n > max) { bad = true, v.clear (); return; } v.assign ((size_t) n, T ()); } for (auto &q : v) if (!bad) f (q); }
	template<class T, size_t N> void arr (T (&v)[N]) { for (T &q : v) io (q); }
	template<class... T> void all (T &...v) { (io (v), ...); }
	void lim (int &v, int lo, int hi) { io (v); if (in && (v < lo || v > hi)) bad = true, v = lo; }
	void def (int &v) { std::string id = !in && v >= 0 ? DEFS[v].id : "-"; io (id); if (in) { v = id == "-" ? -1 : defOf (id.c_str ()); if (v < 0 && id != "-") bad = true; } }	// (par nom : la table peut grandir)
};
static void item (Ar &a, Item &q, size_t games)
{
	a.def (q.def), a.lim (q.x, 0, GW), a.lim (q.z, 0, GH), a.lim (q.r, 0, 3), a.lim (q.skin, 0, 32), a.lim (q.game, -1, (int) games - 1), a.lim (q.rare, -1, NRARES - 1), a.lim (q.up, 0, 7);
	a.all (q.wear, q.age, q.box, q.earned, q.today, q.boxN, q.plays, q.playsToday), a.lim (q.state, 0, 3), a.lim (q.taps, 0, 3);
	if (a.in && q.state == 3) q.state = 0;
	if (a.v >= 2) a.all (q.off, q.kwh, q.net);
}
static void body (Ar &a, Hall &h)
{
	a.io (h.name), a.lim (h.city, 0, NCITIES - 1), a.lim (h.bonus, 0, 1000), a.all (h.seed, h.r.s, h.money, h.loan, h.parts), a.lim (h.level, 1, 30), a.lim (h.star, 1, 5), a.all (h.xp, h.rep, h.day, h.t, h.night, h.closing);
	a.arr (h.stat), a.all (h.bestCombo, h.rooms);
	for (int i = 0; i < NROOMS; i++) a.lim (h.floorS[i], 0, NFLOORS - 1), a.lim (h.wallS[i], 0, NWALLS - 1);
	h.style (false, R_HALL, h.floorS[R_HALL]), h.style (true, R_HALL, h.wallS[R_HALL]);
	for (int &k : h.price) a.lim (k, 0, 2);
	for (int &k : h.menu) a.lim (k, -1, NDISHES - 1);
	for (int &k : h.shelf) a.lim (k, -1, NPRIZES - 1);
	a.vec (h.games, [&] (Game &g) { a.io (g.name), a.lim (g.genre, 0, NGENRES - 1), a.lim (g.theme, 0, NTHEMES - 1), a.lim (g.touch, 0, NTOUCHES - 1), a.lim (g.diff, 0, 2), a.all (g.score, g.day, g.copies, g.sequel, g.sold, g.bugs, g.hype); }, 500);
	a.vec (h.items, [&] (Item &q) { item (a, q, h.games.size ()); }), a.vec (h.stock, [&] (Item &q) { item (a, q, h.games.size ()); if (a.in && q.def < 0) a.bad = true; });
	auto wk = [&] (Worker &w) { a.lim (w.trade, 0, NTRADES - 1), a.lim (w.level, 1, 3), a.lim (w.trait, 0, NTRAITS - 1), a.lim (w.first, 0, NFIRST - 1), a.lim (w.variant, 0, 4), a.io (w.xp); if (a.in) w.model = TRADES[w.trade].model; };
	a.vec (h.staff, wk, 60), a.vec (h.cand, wk, 60);
	for (auto &k : h.known) a.arr (k);
	Project &p = h.proj;
	a.all (p.on, p.name), a.lim (p.genre, 0, NGENRES - 1), a.lim (p.theme, 0, NTHEMES - 1), a.lim (p.touch, 0, NTOUCHES - 1), a.lim (p.diff, 0, 2), a.all (p.sequel, p.asked), a.lim (p.dil, -1, NDILEMMAS - 1), a.all (p.prog, p.days, p.score, p.bugs, p.hype, p.cost);
	a.vec (h.lots, [&] (Lot &l) { a.lim (l.kind, 0, 2), a.def (l.def), a.lim (l.rare, -1, NRARES - 1), a.all (l.n, l.bid, l.value, l.limit), a.lim (l.state, 0, 3); }, 20);
	a.vec (h.resto, [&] (Resto &z) { a.def (z.def), a.lim (z.rare, -1, NRARES - 1), a.io (z.prog); if (a.in && z.def < 0) a.bad = true; }, 100);
	a.vec (h.quests, [&] (QRun &q) { a.lim (q.q, 0, NQUESTS - 1), a.arr (q.base); }, 10), a.vec (h.questDone, [&] (uint8_t &q) { a.io (q); }, 500);
	for (int &k : h.medal) a.lim (k, 0, 3);
	a.all (h.weekG, h.rivalG), a.arr (h.lastWeek), a.io (h.weeks);
	auto sum = [&] (DaySum &d) { a.all (d.day, d.guests, d.happy, d.plays, d.dishes, d.prizes, d.away, d.games, d.snack, d.lots, d.wages, d.power, d.other, d.rep); if (a.v >= 2) a.all (d.rent, d.kwh, d.peak, d.waste); };
	sum (h.d), a.vec (h.hist, sum, 60);
	a.lim (h.evPlan, 0, NEVENTS - 1), a.io (h.evAt); for (int k = 0; k < (a.v >= 2 ? (int) NEVENTS : 15); k++) a.io (h.cool[k]);	// (KA1 : quinze événements)
	a.all (h.finale, h.bestDay, h.bestMoney, h.played);
	a.vec (h.trash, [&] (Trash &q) { a.all (q.p.x, q.p.y, q.kind, q.a), q.id = h.trashId++; }, 100);
	if (a.v < 2) return;
	a.all (h.assist, h.autoPay, h.autoOrder), a.lim (h.cover, 1, 4), a.lim (h.autoSup, 0, NSUPPLIERS - 1);
	int ng = NGOODS; a.io (ng); if (ng != NGOODS) { a.bad = true; return; }
	for (int &k : h.hold) a.lim (k, -1, 99);
	a.vec (h.pantry, [&] (Batch &q) { a.lim (q.g, 0, NGOODS - 1), a.lim (q.n, 0, 100000), a.io (q.until); }, 600);
	std::vector<Order> o = h.orders;
	if (!a.in) { Order c; c.day = h.day; for (int i = 0; i < NGOODS; i++) c.n[i] = h.cargo[i]; for (auto &v : h.visitors) for (int i = 0; i < NGOODS; i++) c.n[i] += v.load[i]; if (c.units ()) o.push_back (c); }	// (ce qui est dans le camion ou en main)
	a.vec (o, [&] (Order &q) { a.lim (q.sup, 0, NSUPPLIERS - 1), a.all (q.day, q.at); for (int &k : q.n) a.lim (k, 0, 100000); }, 200);
	if (a.in) h.orders = o;
	a.vec (h.bills, [&] (Bill &q) { a.io (q.day), a.arr (q.a), a.io (q.late); }, 60);
	a.arr (h.due), a.all (h.lastBill, h.billsN, h.trust), a.arr (h.sold), a.arr (h.soldDay), a.all (h.seen, h.told), a.lim (h.promo, -1, NGOODS - 1);
	a.lim (h.grid, 0, NGRIDS - 1), a.lim (h.gridNext, -1, NGRIDS - 1), a.all (h.gridDay, h.led), a.lim (h.gadgets, 0, 3), a.lim (h.solar, 0, 3), a.lim (h.contracts, 0, 7);
	a.arr (h.loadH), a.arr (h.loadY), a.all (h.battery, h.energy, h.posted);
}
std::string Hall::save () { Ar a { false, "KA2 ", 0, false, 2 }; body (a, *this); uint32_t c = 7; for (char k : a.s) c = c * 31 + (uint8_t) k; return a.s + "fin " + std::to_string (c) + "\n"; }
bool Hall::load (const std::string &s)
{
	size_t e = s.rfind ("fin ");
	int v = !s.compare (0, 4, "KA1 ") ? 1 : !s.compare (0, 4, "KA2 ") ? 2 : 0;
	if (!v || e == std::string::npos) return false;
	uint32_t c = 7; for (size_t i = 0; i < e; i++) c = c * 31 + (uint8_t) s[i];
	if (strtoul (s.c_str () + e + 4, nullptr, 10) != c) return false;
	Ar a { true, s.substr (0, e), 4, false, v };
	Hall h; h.trashId = 1; for (int &k : h.hold) k = -1;
	body (a, h);
	if (a.bad || !(h.rooms & 1)) return false;
	*this = h;
	rebuild ();
	if (v < 2) migrate ();
	uint32_t rs = r.s;	// (les clients du retour ne changent pas la suite)
	if (!night && !closing) { int n = (int) (arrivals () * 70); for (int i = 0; i < std::min (n, capacity () * 3 / 4); i++) spawnGuest (std::min (r.i (3), 2), 0, -1, true); }
	r.s = rs;
	return true;
}

}
