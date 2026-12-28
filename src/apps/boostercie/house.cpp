// house.cpp -- Booster & Cie : le complexe (house.h). Le plan, les meubles, les machines, les clients, l'équipe. Portable : ni
// image, ni son, ni horloge du système. Les extensions, les commandes, les histoires et le temps qui passe : trade.cpp.
#include "house_in.h"
#include <queue>

namespace kv {

House A;

// --- le plan ----------------------------------------------------------------------------------------------------------

int House::roomAt (int x, int z) { for (int i = 0; i < NROOMS; i++) { const RoomDef &q = ROOMS[i]; if (x >= q.x && z >= q.z && x < q.x + q.w && z < q.z + q.d) return i; } return -1; }

int House::edge (int x, int z, int dir) const	// la case (x, z) est à nous
{
	int a = roomAt (x, z), nx = x + DX[dir], nz = z + DZ[dir], b = roomAt (nx, nz);
	if (b >= 0 && !open (b)) b = -1;
	if (a == b) return 0;
	if (b < 0) return dir == 0 && z == GH - 1 ? (x == DOOR || x == DOOR + 1 ? 4 : 3) : dir == 1 && x == DOCKX && (z == DOCKZ || z == DOCKZ - 1) ? 5 : 1;
	int za = ROOMS[a].zone, zb = ROOMS[b].zone, hx = std::min (x, nx), hz = std::min (z, nz);
	if (za == zb) return 0;
	if (dir & 1) return hx == 9 && z >= 17 && z <= 19 ? 0 : hx == 19 && z == 10 ? 2 : 1;	// le passage vers la salle de jeu ; la porte de l'imprimerie
	return hz == 13 && (x == 12 || x == 24) ? 2 : 1;
}
bool House::walk (int x, int z, bool staffer) const
{
	if (z == GH && (x == DOOR || x == DOOR + 1)) return true;
	if (!inGrid (x, z) || cell[z][x] >= 0) return false;
	int q = roomAt (x, z);
	return q >= 0 && open (q) && (staffer || ROOMS[q].zone < Z_STUDIO);
}
bool House::pass (int x, int z, int dir, bool staffer) const
{
	int nx = x + DX[dir], nz = z + DZ[dir];
	if (!walk (nx, nz, staffer)) return false;
	if (z == GH || nz == GH) return dir == 0 || dir == 2;
	int e = edge (x, z, dir);
	return e == 0 || (e == 2 && staffer);
}

std::vector<Place> House::places (const Item &it) const
{
	std::vector<Place> v;
	const Def &d = it.D ();
	float hd = d.d * .5f;
	v2 c = it.mid ();
	auto add = [&] (float ax, float az, float px, float pz, float y, float ry) {
		v2 a = turned ({ ax, az }, it.r), p = turned ({ px, pz }, it.r);
		Place q;
		q.cx = (int) floorf (c.x + a.x), q.cz = (int) floorf (c.y + a.y), q.p = c + p, q.y = y, q.ry = ry + (float) it.r * PI / 2, q.pose = d.pose;
		q.ok = walk (q.cx, q.cz);
		if (!q.ok && (d.seat == S_PAIR || d.seat == S_FOUR || d.seat == S_FILM || d.seat == S_BENCH))	// on y vient par n'importe quel côté
			for (int z = it.z - 1; z <= it.z + it.d () && !q.ok; z++) for (int x = it.x - 1; x <= it.x + it.w (); x++) {
				bool cx = x >= it.x && x < it.x + it.w (), cz = z >= it.z && z < it.z + it.d ();
				if (cx != cz && walk (x, z)) { q.cx = x, q.cz = z, q.ok = true; break; }
			}
		v.push_back (q);
	};
	switch (d.seat) {
	case S_FRONT: add (0, hd + .5f, 0, hd + .24f, 0, PI); break;
	case S_TWO: for (int s : { -1, 1 }) add (d.w == 3 ? s : s * .5f, hd + .5f, s * (d.w == 3 ? .8f : .45f), hd + .24f, 0, PI); break;
	case S_PAIR: for (int s : { -1, 1 }) add (s * .5f, 1, s * .60f, 0, .16f, s < 0 ? PI / 2 : -PI / 2); break;
	case S_FOUR: for (int s : { -1, 1 }) for (int k : { -1, 1 }) add (s * 1.5f, k * .5f, s * .66f, k * .42f, .16f, s < 0 ? PI / 2 : -PI / 2); break;
	case S_FILM: for (int s : { -1, 1 }) add (s, hd + .5f, s * .66f, .1f, .30f, s < 0 ? PI / 2 : -PI / 2); break;
	case S_BENCH:
		if (!strcmp (d.id, "armchair")) add (0, 1, 0, .06f, .12f, 0);
		else if (!strcmp (d.id, "bleacher")) for (int k : { 0, 1 }) for (int s : { -1, 1 }) add (s * .5f, 1, s * (k ? .30f : .55f), k ? -.20f : .22f, k ? .42f : .16f, 0);
		else for (int s : { -1, 1 }) add (d.w == 2 ? s * .5f : 0, 1, s * (d.w == 2 ? .3f : .22f), .05f, .14f, 0);
		break;
	case S_COUNTER: add (-.5f, hd + .5f, -.42f, .74f, 0, PI); break;
	default: break;
	}
	return v;
}
Place House::behind (const Item &it, int k) const
{
	Place q;
	const Def &d = it.D ();
	v2 a { d.w == 2 ? .5f : 0, d.d * .5f + .5f }, p { 0, d.d * .5f + .28f }; float ry = PI;
	if (d.seat == S_COUNTER) a = { -.5f, -1 }, p = { -.42f, -.60f }, ry = 0;
	else if (d.seat == S_DESK) p = { 0, .42f };
	else if (d.seat == S_MACH && d.w > 1) a.x = k ? .5f : -.5f, p.x = a.x;
	if (d.w == 3) a.x = k ? 1 : 0, p.x = a.x;
	v2 c = it.mid (), A2 = turned (a, it.r), P2 = turned (p, it.r);
	q.cx = (int) floorf (c.x + A2.x), q.cz = (int) floorf (c.y + A2.y), q.p = c + P2, q.ry = ry + (float) it.r * PI / 2, q.ok = walk (q.cx, q.cz, true);
	if (!q.ok) for (int z = it.z - 1; z <= it.z + it.d () && !q.ok; z++) for (int x = it.x - 1; x <= it.x + it.w (); x++) {
		bool cx = x >= it.x && x < it.x + it.w (), cz = z >= it.z && z < it.z + it.d ();
		if (cx != cz && walk (x, z, true)) { q.cx = x, q.cz = z, q.p = { x + .5f, z + .5f }, q.ry = face (c.x - q.p.x, c.y - q.p.y), q.ok = true; break; }
	}
	return q;
}
v2 House::linePos (const Item &q, int k) const	// la file : droit devant la caisse, puis elle tourne
{
	auto v = places (q); if (v.empty ()) return q.mid ();
	v2 f = turned ({ 0, 1 }, q.r), s = turned ({ -1, 0 }, q.r), p { v[0].cx + .5f, v[0].cz + .5f };
	for (; k >= 0; k--) {
		v2 n = p + f; int x = (int) floorf (n.x), z = (int) floorf (n.y);
		if (!walk (x, z) || z >= GH - 1 || x == DOOR || x == DOOR + 1) { n = p + s, x = (int) floorf (n.x), z = (int) floorf (n.y), f = s; if (!walk (x, z) || z >= GH) { n = p; } }
		p = n;
	}
	return p;
}

void House::rebuild ()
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
		float b = (float) d.beauty;
		if (b != 0 || d.noise) for (int z = 0; z < GH; z++) for (int x = 0; x < GW; x++) {
			float l = len ({ x + .5f - q.mid ().x, z + .5f - q.mid ().y }), k = 1 - l / 4.5f;
			if (k > 0 && (d.noise == 0 || zoneAt (x, z) == zoneAt (q.x, q.z))) charm[z][x] += b * k, loud[z][x] += (float) d.noise * k;
		}
		q.sit.resize (places (q).size (), 0);
	}
	for (int z = 0; z < GH; z++) for (int x = 0; x < GW; x++) if (owned (x, z)) { int q = zoneAt (x, z); charm[z][x] += 1.5f * (float) (FLOORS[floorS[q]].beauty + WALLS[wallS[q]].beauty); }
	// ce qu'on atteint vraiment depuis l'entrée : les clients, puis l'équipe
	static int seen[2][GH + 1][GW]; memset (seen, 0, sizeof seen);
	for (int s = 0; s < 2; s++) {
		std::vector<std::pair<int, int>> st { { DOOR, GH }, { DOOR + 1, GH } };
		seen[s][GH][DOOR] = seen[s][GH][DOOR + 1] = 1;
		while (!st.empty ()) {
			auto [x, z] = st.back (); st.pop_back ();
			for (int k = 0; k < 4; k++) if (pass (x, z, k, s)) { int nx = x + DX[k], nz = z + DZ[k]; if (!seen[s][nz][nx]) seen[s][nz][nx] = 1, st.push_back ({ nx, nz }); }
		}
	}
	for (Item &q : items) if (q.def >= 0) {
		const Def &d = q.D (); bool ok = d.seat == S_NONE;
		for (auto &p : places (q)) ok |= p.ok && p.cz >= 0 && seen[0][p.cz][p.cx];
		if (d.seat == S_MACH || d.seat == S_DESK || d.seat == S_COUNTER || (d.cat == K_PRESS && d.cap)) { Place p = behind (q, 0); bool b = p.ok && seen[1][p.cz][p.cx]; ok = d.seat == S_COUNTER ? ok && b : b; }
		q.reach = ok;
	}
	rev++;
}

// --- chemins ----------------------------------------------------------------------------------------------------------

bool House::route (v2 from, int cx, int cz, bool staffer, std::vector<v2> &out)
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

int64_t House::costOf (int def) const { return (int64_t) ((float) DEFS[def].cost * LINES[line].build + .5f); }

int House::autoRot (int def, int x, int z, int rot) const	// dos au mur s'il y en a un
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

bool House::canPlace (int def, int x, int z, int rot, int self)
{
	const Def &d = DEFS[def];
	int w = rot & 1 ? d.d : d.w, h = rot & 1 ? d.w : d.d;
	bool wall = d.flags & FL_WALL, rug = d.flags & FL_RUG;
	why.clear ();
	for (int j = z; j < z + h; j++) for (int i = x; i < x + w; i++) {
		if (!inGrid (i, j) || !owned (i, j)) return why = tr ("Cette place n'est pas à vous."), false;
		int q = zoneAt (i, j);
		if (d.cat == K_STUDIO && q != Z_STUDIO) return why = tr ("Ce meuble va dans l'atelier."), false;
		if (d.cat == K_PRESS && q != Z_PRESS) return why = tr ("Cette machine va dans l'imprimerie."), false;
		if (d.cat == K_SHOP && q != Z_SHOP) return why = tr ("Ce meuble va dans le magasin."), false;
		if (!wall && q != zoneAt (x, z)) return why = tr ("Il y a un mur au milieu."), false;
		if (d.cat == K_PLAY && q != Z_PLAY && !((d.flags & FL_SHOP) && q == Z_SHOP)) return why = tr (open (R_PLAY) ? "Ce meuble va dans la salle de jeu." : "Il faut d'abord ouvrir la salle de jeu (catalogue, Agrandir)."), false;
		if (d.cat == K_SNACK && q >= Z_STUDIO) return why = tr ("Les clients n'entrent pas ici."), false;
		if (wall) { int o = wallc[j][i]; if (o >= 0 && o != self) return why = tr ("Il y a déjà quelque chose au mur."), false; if (edge (i, j, (rot + 2) & 3) != 1) return why = tr ("Il faut un mur derrière."), false; }
		else if (rug) { for (size_t k = 0; k < items.size (); k++) { const Item &o = items[k]; if (o.def >= 0 && (int) k != self && (o.D ().flags & FL_RUG) && i >= o.x && j >= o.z && i < o.x + o.w () && j < o.z + o.d ()) return why = tr ("Il y a déjà un tapis."), false; } }
		else {
			int o = cell[j][i];
			if (o >= 0 && o != self) return why = tr ("La place est prise."), false;
			if (j == GH - 1 && (i == DOOR || i == DOOR + 1)) return why = tr ("Laissez l'entrée libre."), false;
			for (int k = 0; k < 4; k++) { int e = edge (i, j, k); if (e == 2 || e == 5) return why = tr (e == 2 ? "Laissez la porte libre." : "Laissez le quai libre : les cartons sortent par là."), false; }
		}
	}
	return true;
}

int House::place (int def, int x, int z, int rot, int from)
{
	const Def &d = DEFS[def];
	if (from < 0) {
		if (d.level > level) return why = tr ("Pas encore : montez de niveau."), say (E_NO), -1;
		if (money < costOf (def)) return why = tr ("Pas assez d'argent."), say (E_NO), -1;
	}
	if (!canPlace (def, x, z, rot)) return say (E_NO), -1;
	Item q;
	if (from >= 0) q = stock[(size_t) from], stock.erase (stock.begin () + from); else money -= costOf (def), q.def = def;
	q.x = x, q.z = z, q.r = rot, q.sit.clear (), q.line.clear (), q.staffed = 0;
	size_t i = 0;
	while (i < items.size () && items[i].def >= 0) i++;
	if (i == items.size ()) items.push_back (q); else items[i] = q;
	if (from < 0 && items[i].shelf () && d.fam != P_BOOST) items[i].n = d.cap;	// (il arrive garni)
	rebuild ();
	if (items[i].shelf () && d.fam == P_BOOST) refill ((int) i, false);
	if (from < 0) { if (d.cat == K_DECOR) stat[ST_DECOR]++, addXp (1 + d.cost / 500); else stat[ST_PLACED]++, addXp (3 + d.cost / 400); }
	say (E_PLACED, q.mid (), costOf (def), (int) i);
	quests_ (), medals_ ();
	return (int) i;
}
bool House::move (int i, int x, int z, int rot)
{
	if (!canPlace (items[(size_t) i].def, x, z, rot, i)) return false;
	Item &q = items[(size_t) i];
	for (Guest &g : guests) if (g.item == i) { bool on = g.st != GS_WALK && g.st != GS_WAIT; v2 p { floorf (g.p.x) + .5f, floorf (g.p.y) + .5f }; free_ (g); if (on) g.p = p; g.y = 0, g.st = GS_LOOK, g.t = .3f, g.path.clear (); }
	for (Worker &w : staff) if (w.item == i || w.to == i) w.item = w.to = -1, w.task = w.job = 0, w.spot = -1, w.path.clear ();
	q.x = x, q.z = z, q.r = rot;
	rebuild ();
	say (E_PLACED, q.mid (), 0, i);
	quests_ (), medals_ ();
	return true;
}
void House::remove (int i)
{
	Item &q = items[(size_t) i];
	for (Guest &g : guests) if (g.item == i) { free_ (g); g.y = 0, g.st = GS_LOOK, g.t = .3f, g.path.clear (); }
	for (Worker &w : staff) if (w.item == i || w.to == i) w.item = w.to = -1, w.task = w.job = 0, w.spot = -1, w.path.clear ();
	if (q.shelf () && q.D ().fam == P_BOOST && q.ext >= 0) exts[(size_t) q.ext].stock += q.n;
	if (q.mach ()) for (Job &j : jobs) if (int k = std::min (q.in + q.out, j.begun - j.done); k > 0) { j.begun -= k, q.in = q.out = 0; break; }	// (sa pile sera réimprimée)
	q = Item ();
	while (!items.empty () && items.back ().def < 0) items.pop_back ();
	rebuild ();
}
int64_t House::resale (const Item &i) const { return costOf (i.def) * 6 / 10; }
void House::sell (int i) { collect (i, false); int64_t n = resale (items[(size_t) i]); v2 p = items[(size_t) i].mid (); money += n; remove (i); say (E_SOLD, p, n); }
void House::store (int i) { collect (i, false); Item q = items[(size_t) i]; v2 p = q.mid (); remove (i); q.n = q.D ().fam == P_BOOST ? 0 : q.n, q.ext = q.pin = -1, q.in = q.out = 0; stock.push_back (q); say (E_SOLD, p, 0); }

int64_t House::roomCost (int k) const { return (int64_t) ((float) ROOMS[k].cost * LINES[line].build + .5f); }
bool House::roomReady (int k, std::string *y) const
{
	const RoomDef &q = ROOMS[k];
	auto no = [&] (const char *s, int n = 0) { if (y) { char t[200]; snprintf (t, sizeof t, tr (s), n); *y = t; } return false; };
	if (open (k)) return no ("Déjà à vous.");
	if (star < q.star) return no ("À partir de %d étoiles.", q.star);
	if (level < q.level) return no ("À partir du niveau %d.", q.level);
	if (!(rooms & q.needs)) return no ("Achetez d'abord la pièce voisine.");
	return true;
}
bool House::buyRoom (int k)
{
	if (!roomReady (k, &why)) return say (E_NO), false;
	if (money < roomCost (k)) return why = tr ("Pas assez d'argent."), say (E_NO), false;
	money -= roomCost (k), rooms |= 1 << k, stat[ST_ROOMS]++;
	rebuild ();
	addXp (20 + ROOMS[k].level * 6);
	say (E_ROOM, { ROOMS[k].x + ROOMS[k].w * .5f, ROOMS[k].z + ROOMS[k].d * .5f }, 0, k);
	quests_ ();
	return true;
}
int64_t House::styleCost (int k, bool wall, int s) const { int a = 0; for (int i = 0; i < NROOMS; i++) if (open (i) && ROOMS[i].zone == k) a += ROOMS[i].w * ROOMS[i].d; return (int64_t) (wall ? WALLS[s].cost : FLOORS[s].cost) * a / 10; }
bool House::setStyle (int k, bool wall, int s)
{
	int64_t c = styleCost (k, wall, s); int &v = (wall ? wallS : floorS)[k];
	if (v == s) return true;
	if ((wall ? WALLS : FLOORS)[s].level > level || money < c) return why = tr (money < c ? "Pas assez d'argent." : "Pas encore : montez de niveau."), say (E_NO), false;
	money -= c, v = s, rebuild (), stat[ST_DECOR]++, quests_ ();
	return true;
}

// --- les rayons, les tables, les machines -----------------------------------------------------------------------------

float House::fun (const Item &i) const
{
	const Def &D = i.D ();
	float f = (float) D.fun * (i.up & 1 ? 1.14f : 1) * (i.table () && (i.up & 2) ? 1.08f : 1);
	if (D.fam == P_BOOST) f *= i.ext < 0 || !i.n ? .15f : clampf (.35f + .65f * interest (exts[(size_t) i.ext]), .2f, 1.9f);
	else if (i.shelf () && !i.n) f *= .15f;
	if (D.fam == P_SINGLE) f *= .75f + .25f * heat ();
	return f;
}
int House::priceOf (const Item &i) const
{
	static const float K[3] = { .8f, 1, 1.3f };
	const Def &D = i.D ();
	float p = (float) D.price * LINES[line].money * (1 + .15f * (float) bonus) * K[price[D.fam == P_BOOST ? 0 : i.shelf () ? 1 : 2]];
	if (D.fam == P_BOOST && i.ext >= 0) { const Ext &e = exts[(size_t) i.ext]; p *= PAPERS[e.paper].price * (e.touch == 0 ? 1.12f : 1); }
	if (D.fam == P_SINGLE) p *= heat ();
	if (i.table () && (i.up & 4)) p *= 1.25f;
	if (i.snack () && (i.up & 4)) p *= 1.18f;
	return std::max (1, (int) (p + .5f));
}
int64_t House::collect (int i, bool byHand)
{
	Item &q = items[(size_t) i];
	int64_t n = q.box;
	if (n <= 0) return 0;
	if (byHand) {
		combo = comboT > 0 ? combo + 1 : 1, comboT = 2.2f, bestCombo = std::max (bestCombo, combo);
		if (combo > 1) { int64_t b = n * std::min (combo - 1, 10) * 3 / 100; n += b, d.other += b, stat[ST_EARNED] += b; }
		stat[ST_COLLECT]++, addXp (1);
		say (E_COMBO, q.mid (), combo);
	}
	money += n, q.box = 0, q.boxN = 0;
	say (E_MONEY, q.mid (), n, byHand);
	if (byHand) quests_ (), medals_ ();
	return n;
}
int House::pickExt (const Item &i) const	// l'extension que ce présentoir devrait montrer
{
	if (i.pin >= 0 && (size_t) i.pin < exts.size () && exts[(size_t) i.pin].out && (exts[(size_t) i.pin].stock > 0 || (i.ext == i.pin && i.n > 0))) return i.pin;	// (épuisée : une autre la remplace, en attendant)
	int best = -1; float bs = 0;
	for (size_t e = 0; e < exts.size (); e++) if (exts[e].out && (exts[e].stock > 0 || (i.ext == (int) e && i.n > 0))) {
		float s = interest (exts[e]) + .02f;
		for (const Item &o : items) if (&o != &i && o.def >= 0 && o.D ().fam == P_BOOST && o.ext == (int) e && o.n > 0) s *= .72f;
		if (s > bs) bs = s, best = (int) e;
	}
	return best;
}
void House::setPin (int i, int e)	// le joueur choisit ce que montre un présentoir ; le changement se voit tout de suite
{
	Item &q = items[(size_t) i];
	if (!q.shelf () || q.D ().fam != P_BOOST || e >= (int) exts.size () || (e >= 0 && !exts[(size_t) e].out)) return;
	q.pin = e;
	if (e < 0 || q.ext == e || exts[(size_t) e].stock <= 0) return;
	if (q.ext >= 0) exts[(size_t) q.ext].stock += q.n;
	q.n = 0, q.ext = -1, refill (i, false);
}
bool House::canRefill (const Item &q) const
{
	if (q.shelf () && q.D ().fam == P_BOOST && q.pin >= 0 && q.ext != q.pin && pickExt (q) == q.pin) return true;	// (la voilà réimprimée)
	if (!q.shelf () || q.n * 2 > q.cap ()) return false;
	if (q.D ().fam != P_BOOST) return true;
	int e = pickExt (q); return e >= 0 && exts[(size_t) e].stock > 0;
}
bool House::refill (int i, bool byHand, int most)
{
	Item &q = items[(size_t) i];
	if (!q.shelf () || (q.n >= q.cap () && !(q.pin >= 0 && q.ext != q.pin && canRefill (q)))) return false;
	int k = std::min (q.cap () - q.n, most);
	if (q.D ().fam == P_BOOST) {
		int e = pickExt (q);
		if (e < 0) return false;
		if (q.ext != e) { if (q.ext >= 0) exts[(size_t) q.ext].stock += q.n; q.n = 0, q.ext = e, k = std::min (q.cap (), most); }
		k = std::min (k, exts[(size_t) e].stock);
		if (k <= 0) return false;
		exts[(size_t) e].stock -= k;
	}
	q.n += k, q.hit = 1;
	if (byHand) {
		combo = comboT > 0 ? combo + 1 : 1, comboT = 2.2f, bestCombo = std::max (bestCombo, combo);
		addXp (1), say (E_COMBO, q.mid (), combo);
	}
	stat[ST_REFILL] += byHand;
	say (E_REFILL, q.mid (), k, byHand);
	if (byHand) quests_ (), medals_ ();
	return true;
}
int House::nextMach (int i, bool near) const
{
	const Item &q = items[(size_t) i];
	int f = q.D ().fam;
	if (f == M_PACK) return near ? -1 : -2;
	int best = -1; float bs = 1e9f;
	for (size_t k = 0; k < items.size (); k++) {
		const Item &o = items[k];
		if (o.def < 0 || o.D ().fam != f + 1 || o.state == 1 || o.in >= std::max (o.D ().cap, q.D ().cap) * 3) continue;
		int gx = std::max ({ q.x - (o.x + o.w ()), o.x - (q.x + q.w ()), 0 }), gz = std::max ({ q.z - (o.z + o.d ()), o.z - (q.z + q.d ()), 0 });
		if (near && gx + gz > (q.up & 4 ? 4 : 0)) continue;
		float s = (float) o.in / (float) o.D ().cap * 4 + len (o.mid () - q.mid ()) * .3f;
		if (s < bs) bs = s, best = (int) k;
	}
	return best;
}
bool House::push (int i, bool byHand)
{
	Item &q = items[(size_t) i];
	if (!q.mach () || q.out <= 0) return false;
	int to = nextMach (i), k = q.out;
	if (to == -1) return false;
	if (to == -2) { bool own = false; for (Job &j : jobs) if (j.done < j.qty) { own = j.kind == 2; break; } if (!own) k = std::min (k, palletMax () - palletN ()); if (k <= 0) return why = tr ("Plus de place sur les palettes : vendez, livrez, ou ajoutez-en."), false; q.out -= k, stored (k); }
	else items[(size_t) to].in += k, q.out = 0;
	if (byHand) combo = comboT > 0 ? combo + 1 : 1, comboT = 2.2f, bestCombo = std::max (bestCombo, combo), addXp (1), say (E_COMBO, items[(size_t) i].mid (), combo);
	say (E_PUSH, items[(size_t) i].mid (), k, to);
	return true;
}
void House::stepMach (int i, float dt)
{
	Item &q = items[(size_t) i];
	const Def &D = q.D ();
	if (q.state == 1) return;
	int k = 0; Job *j = nullptr;
	if (q.out > D.cap * 2) return;
	if (D.fam == M_PRESS) { for (Job &o : jobs) if (o.begun < o.qty) { j = &o; break; } if (!j) { q.prog = 0; return; } k = std::min (D.cap, j->qty - j->begun); }
	else if (!(k = std::min (q.in, D.cap))) { q.prog = 0; return; }
	q.busy = .5f, q.prog += dt / D.dur * (q.up & 1 ? 1.22f : 1);
	if (q.prog < 1) return;
	q.prog = 0;
	if (j) j->begun += k; else q.in -= k;
	q.out += k, q.uses++;
	if (int to = nextMach (i, true); to >= 0) { int n = q.up & 4 ? q.out : (q.out + 1) / 2; q.out -= n, items[(size_t) to].in += n, say (E_PUSH, q.mid (), n, to); }
	else if (D.fam == M_PACK && (q.up & 4)) push (i, false);
	q.wear = std::min (1.0f, q.wear + .010f * (q.up & 2 ? .5f : 1) * (count ("qc") ? .5f : 1));
	if (r.f () < .002f + .05f * powf (q.wear, 2.2f) || (stat[ST_REPAIR] == 0 && stat[ST_PRINTED] > 40 && level > 1 && level < 4 && r.i (6) == 0)) breakDown (i);
}
void House::breakDown (int i) { Item &q = items[(size_t) i]; q.state = 1, q.taps = 3, q.hit = 1; say (E_BROKEN, q.mid (), 0, i); }
bool House::tap (int i)
{
	Item &q = items[(size_t) i];
	if (q.state != 1) return false;
	q.hit = 1, q.taps--;
	say (E_TAP, q.mid (), q.taps, i);
	if (q.taps > 0) return true;
	q.state = 0, q.wear = std::min (q.wear, .15f), stat[ST_REPAIR]++, addXp (3, q.mid ());
	say (E_FIXED, q.mid (), 0, i);
	quests_ (), medals_ ();
	return true;
}
int House::upCost (const Item &i, int s, int64_t &c) const
{
	static const int K[3] = { 3, 2, 4 };
	c = (int64_t) (40 + i.D ().cost * (.12f + .04f * (float) s));
	return K[s] + i.D ().cost / 4000;
}
bool House::upgrade (int i, int s)
{
	Item &q = items[(size_t) i];
	int64_t c; int p = upCost (q, s, c);
	if (q.up >> s & 1) return false;
	if (ideas < p) return why = tr ("Il manque des idées : quêtes, concours et extensions oubliées en donnent."), say (E_NO), false;
	if (money < c) return why = tr ("Pas assez d'argent."), say (E_NO), false;
	ideas -= p, money -= c, q.up |= 1 << s, stat[ST_UPGRADES]++, addXp (6 + p, q.mid ());
	say (E_FIXED, q.mid (), 1, i);
	quests_ (), medals_ ();
	return true;
}
bool House::cleanAt (v2 p, float rad, bool byHand)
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
int House::count (const char *id) const { int k = defOf (id), n = 0; for (const Item &q : items) n += q.def == k; return n; }
int House::countFam (int f) const { int n = 0; for (const Item &q : items) n += q.def >= 0 && q.D ().fam == f; return n; }
int House::tables () const { return countFam (F_PLAY); }
int House::shelves () const { int n = 0; for (const Item &q : items) n += q.shelf (); return n; }
int House::palletMax () const { int n = 160; for (const Item &q : items) if (q.def >= 0 && q.D ().cat == K_PRESS && q.D ().fam == F_NONE) n += q.D ().cap; return n; }
int House::palletN () const { int n = 0; for (const Ext &e : exts) n += e.stock; return n; }
int House::capacity () const
{
	int n = 0, k = 0;
	for (int z = 0; z < GH; z++) for (int x = 0; x < GW; x++) n += walk (x, z);
	for (const Item &q : items) if (q.def >= 0 && q.reach && q.D ().seat != S_BENCH) k += (int) q.sit.size ();
	return std::min (150, 5 + n * 22 / 100 + k * 90 / 100);
}

// --- les clients ------------------------------------------------------------------------------------------------------

Guest *House::guest (int id) { if (id) for (Guest &g : guests) if (g.id == id) return &g; return nullptr; }

float House::arrivals () const
{
	float a = 0; int same[256] = {};
	for (const Item &q : items) {
		if (q.def < 0 || !q.reach || (!q.shelf () && !q.table () && !(q.snack () && q.D ().fun))) continue;
		int n = same[q.def & 255]++;
		a += fun (q) / 50 * (n == 0 ? 1 : n == 1 ? .72f : n < 5 ? .5f : .35f) * (shopTable (q) ? .3f : q.table () ? .75f : 1);
	}
	a = 25 * powf (a / 3, .76f);
	int food = 0; for (const Item &q : items) food += q.snack () && (q.D ().flags & (FL_FOOD | FL_DRINK)) && q.reach;
	a += (float) std::min (food, 6) * 2 + std::min (beauty (), 60.0f) * .30f;
	int st = 0; for (const Item &q : items) st += q.def >= 0 && q.reach && shopTable (q);
	a *= 1 + (st ? .05f : 0) + (st > 1 ? .03f : 0);	// (une partie dans la vitrine, on entre voir)
	a *= (.32f + .22f * rep) * LINES[line].guests;
	static const float W[7] = { .85f, .9f, 1.15f, .95f, 1.1f, 1.45f, 1.3f }, H[12] = { .8f, .8f, .9f, .8f, 1.0f, 1.2f, 1.4f, 1.4f, 1.3f, 1.1f, .8f, .4f };
	a *= W[weekday ()] * H[std::clamp ((int) hour () - 10, 0, 11)];
	if (evNow == EV_VIRAL) a *= 2.2f; else if (evNow == EV_RAIN) a *= 1.35f; else if (evNow == EV_SCHOOL || evNow == EV_DRAW || evNow == EV_SIGN) a *= 1.5f; else if (evNow == EV_OPEN) a *= 2; else if (evNow) a *= 1.5f;
	if (day == 1) a = std::max (a, 34.0f);	// (le premier jour ne se passe pas à attendre)
	return a / DAYLEN;
}

void House::spawnGuest (int type, float delay, int person, bool inside, int shady, int reg)
{
	Guest g;
	if (reg >= 0) type = REGS[reg].type, regs[reg].here = true;
	const TypeDef &T = TYPES[type];
	g.id = nextId++, g.type = type, g.first = r.i (NFIRST), g.person = person, g.reg = reg, g.shady = shady;
	g.model = person >= 0 ? PEOPLE[person].model : reg >= 0 ? REGS[reg].model : shady ? "shady" : T.models[r.i (5)], g.variant = person >= 0 ? PEOPLE[person].variant : reg >= 0 ? REGS[reg].variant : shady ? shady - 1 : r.i (5);
	static const float M[5] = { 25, 32, 45, 62, 84 };
	g.money = M[std::clamp (star, 1, 5) - 1] * r.f (.6f, 1.5f) * T.money * LINES[line].money * (1 + .15f * (float) bonus) * (1 + .02f * (float) level) * (shady == SH_SCALP ? 12 : 1);
	g.stay = r.f (62, 130) * (evNow == EV_RAIN ? 1.5f : 1), g.hunger = r.f (0, .45f), g.mood = 62 + r.f (0, 12), g.speed = shady == SH_SCALP ? 3.4f : r.f (1.5f, 2.0f), g.lane = r.f (-.20f, .20f), g.phase = r.f ();
	bool left = r.i (2);
	float door = r.f (DOOR + .3f, DOOR + 1.7f), side = GH + r.f (1.9f, 2.7f);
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

void House::free_ (Guest &g)	// quitter sa place ou sa file
{
	if (g.item >= 0 && (size_t) g.item < items.size ()) {
		Item &q = items[(size_t) g.item];
		for (int &s : q.sit) if (s == g.id) s = 0;
		q.line.erase (std::remove (q.line.begin (), q.line.end (), g.id), q.line.end ());
	}
	g.item = g.seat = -1;
}
void House::stand (Guest &g, const Place &p) { free_ (g); if (p.ok) g.p = { p.cx + .5f, p.cz + .5f }; g.y = 0, g.st = GS_LOOK, g.pose = PO_IDLE; }

bool House::goSeat (Guest &g, int item, int seat, int then)
{
	auto v = places (items[(size_t) item]);
	if ((size_t) seat >= v.size () || !v[(size_t) seat].ok) return false;
	std::vector<v2> path;
	if (!route (g.p, v[(size_t) seat].cx, v[(size_t) seat].cz, false, path)) return false;
	free_ (g);
	g.path = path, g.at = 0, g.item = item, g.seat = seat, items[(size_t) item].sit[(size_t) seat] = g.id, g.st = GS_WALK, g.next = then;
	return true;
}
bool House::wander (Guest &g, int next)
{
	int cx = (int) g.p.x, cz = (int) g.p.y;
	for (int k = 0; k < 14; k++) {
		int x = cx + r.i (11) - 5, z = cz + r.i (11) - 5;
		if (!walk (x, z) || z >= GH || crowd[z][x] > 1 || (z > GH - 3 && x > DOOR - 2 && x < DOOR + 3)) continue;
		if (route (g.p, x, z, false, g.path)) { g.at = 0, g.st = GS_WALK, g.next = next; return true; }
	}
	return false;
}
bool House::goWatch (Guest &g, int item)	// se serrer autour d'une table
{
	v2 c = items[(size_t) item].mid ();
	for (int k = 0; k < 16; k++) {
		float a = r.f (0, 6.28f), l = r.f (1.7f, 3.2f); int x = (int) (c.x + l * cosf (a)), z = (int) (c.y + l * sinf (a));
		if (!walk (x, z) || z >= GH || crowd[z][x] > 1) continue;
		if (route (g.p, x, z, false, g.path)) { free_ (g); g.at = 0, g.item = item, g.st = GS_WALK, g.next = GS_WATCH, g.t = r.f (8, 16); return true; }
	}
	return false;
}

void House::leave (Guest &g)
{
	free_ (g);
	if (g.basket) {	// (il repose ce qu'il n'a pas payé)
		if (g.ext >= 0 && g.basketN) exts[(size_t) g.ext].stock += g.basketN;
		g.basket = g.cost = g.basketN = 0, g.hand = nullptr;
	}
	g.next = GS_GONE, g.st = GS_WALK, g.at = 0, g.y = 0;
	int cx = r.i (2) + DOOR;
	if (!g.inside) g.path.clear ();
	else if (!route (g.p, cx, GH, false, g.path)) g.path = { { cx + .5f, GH + .5f } };
	float side = GH + r.f (1.9f, 2.7f);
	g.path.push_back ({ cx + .5f, side }), g.path.push_back ({ r.i (2) ? -15.0f : GW + 15.0f, side });
	if (g.reg >= 0) {
		Reg &q = regs[g.reg]; q.here = false;
		if (g.inside) { q.visits++; int k = q.visits == 1 ? 0 : q.visits == 4 ? 1 : q.visits == 9 ? 2 : q.visits == 16 ? 3 : -1; if (k >= 0) say (E_REG, g.p, k, g.reg), addXp (5 + 5 * k), ideas += k; }
	}
	if (!g.inside) return;
	g.inside = false;
	if (g.shady) return;
	g.mood = clampf (g.mood, 0, 100);
	rep += (1.2f + 3.8f * powf (g.mood / 100, 1.15f) - rep) * (g.person >= 0 || (evNow == EV_CRITIC && g.type == G_COLLECTOR) ? .02f : .0055f);
	rep = clampf (rep, .5f, 5);
	if (g.mood >= 76) { d.happy++, stat[ST_HAPPY]++; emote (g, "i_happy"), say (E_HAPPY, g.p); } else if (g.mood < 38) emote (g, "i_sad");
}

void House::wantFood (Guest &g)
{
	int best = -1; float bs = 1e9f; bool any = false;
	for (size_t i = 0; i < items.size (); i++) {
		Item &q = items[i];
		if (!q.snack () || !q.reach || !(q.D ().flags & (FL_FOOD | FL_DRINK))) continue;
		any = true;
		if (q.boxN >= boxCap () || (float) priceOf (q) > g.money) continue;
		bool room = false; for (int s : q.sit) room |= s == 0;
		if (!room) continue;
		float s = len (q.mid () - g.p) * .6f + (q.D ().flags & FL_FOOD ? 0.0f : 4) - (float) q.D ().beauty + r.f (0, 5);
		if (s < bs) bs = s, best = (int) i;
	}
	g.hunger = .5f;
	if (best >= 0) for (size_t s = 0; s < items[(size_t) best].sit.size (); s++) if (!items[(size_t) best].sit[s] && goSeat (g, best, (int) s, GS_SNACK)) return;
	g.mood -= any ? 2 : 4, g.stay -= any ? 4 : 12, g.t = .5f, g.st = GS_LOOK;
	if (!any) emote (g, "i_food");
}

bool House::toTill (Guest &g)
{
	int best = -1; float bs = 1e9f;
	for (size_t i = 0; i < items.size (); i++) if (items[i].till () && items[i].reach) { float s = len (items[i].mid () - g.p) * .3f + (float) (items[i].line.size () + (items[i].sit[0] != 0)) * 2 + (items[i].staffed ? 0 : 5); if (s < bs) bs = s, best = (int) i; }
	if (best < 0) return false;
	Item &q = items[(size_t) best];
	if (!q.sit[0] && q.line.empty ()) return goSeat (g, best, 0, GS_PAY);
	v2 p = linePos (q, (int) q.line.size ());
	if (!route (g.p, (int) p.x, (int) p.y, false, g.path)) return false;
	free_ (g), g.at = 0, g.item = best, g.st = GS_WALK, g.next = GS_WAIT, g.wait = 0, q.line.push_back (g.id);
	return true;
}

void House::decide (Guest &g)
{
	const TypeDef &T = TYPES[g.type];
	int cx = std::clamp ((int) g.p.x, 0, GW - 1), cz = std::clamp ((int) g.p.y, 0, GH - 1);
	g.pose = PO_IDLE;
	g.mood += clampf ((charm[cz][cx] - 4) * .06f, -.6f, 1.3f);
	int dirty = 0; for (auto &t : trash) dirty += len (t.p - g.p) < 3.5f;
	if (dirty) { g.mood -= (float) std::min (dirty, 4) * .8f * T.dirt; if (dirty > 2 && r.i (3) == 0) emote (g, "i_broom"); }
	bool out = g.stay <= 0 || closing || g.fails > 3 || g.money < 3;
	if (g.shady == SH_WEIGH || g.shady == SH_SCALP) {	// droit au présentoir
		if (!out && !g.basket && g.tries++ < 3) for (size_t k = 0, o = (size_t) r.i (64); k < items.size (); k++) {
			size_t i = (k + o) % items.size (); Item &q = items[i];
			if (q.def < 0 || q.D ().fam != P_BOOST || q.n < 1 || !q.reach || (g.shady == SH_WEIGH && (q.D ().flags & FL_SAFE))) continue;
			for (size_t s = 0; s < q.sit.size (); s++) if (!q.sit[s] && goSeat (g, (int) i, (int) s, GS_BROWSE)) return;
		}
		if (g.basket && toTill (g)) return;
		leave (g); return;
	}
	int bits = 0; for (int f = P_BOOST; f <= P_GOODS; f++) bits += g.got >> f & 1;
	if (g.basket && (out || r.f () < .22f + .24f * (float) bits)) { if (toTill (g)) return; g.mood -= 9; emote (g, "i_sad"); leave (g); return; }
	if (out) { leave (g); return; }
	if (g.hunger > .72f && g.money > 5) { wantFood (g); return; }
	if (evNow && EVENTS[evNow].match && evPhase == 2 && !g.basket && r.f () < .8f) if (Guest *f = guest (fin[0])) if (f->item >= 0 && goWatch (g, f->item)) return;
	if (r.f () < .16f) for (size_t i = 0; i < items.size (); i++) if (items[i].def >= 0 && (items[i].D ().flags & FL_WATCH) && items[i].sit[0] && items[i].sit[1] && goWatch (g, (int) i)) return;
	static float w[1024]; float sum = 0; size_t n = std::min<size_t> (items.size (), 1024);
	int open_ = 0;
	for (size_t i = 0; i < n; i++) {
		Item &q = items[i];
		w[i] = 0;
		bool sh = q.shelf (), tb = q.table (), ga = q.snack () && q.D ().fun;
		if ((!sh && !tb && !ga) || !q.reach) continue;
		if (sh && (g.got >> q.D ().fam & 1)) continue;
		if (tb && g.basket) continue;
		if (!sh && (q.boxN >= boxCap () || (float) priceOf (q) > g.money)) continue;
		if (sh && (float) priceOf (q) > g.money) continue;
		if (q.D ().fam == F_PLAY && (q.D ().flags & FL_WATCH) && evNow && EVENTS[evNow].match) continue;	// (réservée à la finale)
		open_++;
		int fr = 0, occ = 0; for (int s : q.sit) if (s) occ++; else fr++;
		if (!fr) continue;
		float f = fun (q) / 55 * (ga ? .5f : T.fam[std::min (q.D ().fam, 6)]);
		if (tb) {
			if (!strcmp (q.D ().id, "demo")) f *= g.type == G_NEW || g.type == G_PARENT ? 2 : .4f;
			f *= occ & 1 ? 1.7f : 1;		// quelqu'un attend un adversaire
			f *= price[2] == 0 ? 1.12f : price[2] == 2 ? .75f : 1;
			if (evNow && EVENTS[evNow].match) f *= g.type == G_PRO || g.type == G_CREA || g.type == G_NEW ? 3 : 1;
			for (int k = 0; k < 3; k++) if (g.last[k] == (int) i) f *= .45f;
		} else if (sh) f *= price[q.D ().fam == P_BOOST ? 0 : 1] == 2 ? .85f : 1;
		if (ga) for (int k = 0; k < 3; k++) if (g.last[k] == (int) i) f *= .1f;
		f *= expf (-len (q.mid () - g.p) * (tb ? .035f : .07f));
		w[i] = f * f, sum += w[i];
	}
	if (sum <= 0) {
		if (!open_) g.fails++; g.mood -= open_ ? .5f : (g.plays + g.bought ? 0.0f : 4), g.stay -= 8;
		if (g.basket && toTill (g)) return;
		if (!wander (g, GS_LOOK)) g.st = GS_LOOK, g.t = 1.5f;
		return;
	}
	if (r.f () < .07f) for (size_t i = 0; i < items.size (); i++) if (items[i].def >= 0 && items[i].D ().seat == S_BENCH && items[i].reach && r.i (3) == 0) for (size_t s = 0; s < items[i].sit.size (); s++) if (!items[i].sit[s] && goSeat (g, (int) i, (int) s, GS_REST)) return;
	float k = r.f () * sum; size_t b = 0;
	while (b + 1 < n && (k -= w[b]) > 0) b++;
	while (w[b] <= 0 && b > 0) b--;
	Item &q = items[b];
	int first = r.i ((int) q.sit.size ());
	for (size_t s = 0; s < q.sit.size (); s++) { int j = (first + (int) s) % (int) q.sit.size (); if (!q.sit[(size_t) j] && goSeat (g, (int) b, j, q.shelf () ? GS_BROWSE : q.table () ? GS_PLAY : GS_SNACK)) { g.fails = 0; return; } }
	g.st = GS_LOOK, g.t = 1, g.fails++;
}

void House::sitDown (Guest &g)	// arrivé à sa place
{
	Item &q = items[(size_t) g.item];
	auto v = places (q);
	const Place p = v[(size_t) g.seat];
	g.p = p.p, g.y = p.y, g.ry = p.ry, g.pose = p.pose, g.st = g.next;
	switch (g.next) {
	case GS_BROWSE:
		g.t = q.D ().dur * r.f (.8f, 1.3f);
		if (g.shady == SH_WEIGH) g.t = 13, g.pose = PO_SHAKE, say (E_SHADY, g.p, SH_WEIGH, g.id); else if (g.shady == SH_SCALP) g.t = 1.6f, say (E_SHADY, g.p, SH_SCALP, g.id);
		return;
	case GS_PLAY: {
		int pr = priceOf (q);
		if (!g.final && ((float) pr > g.money || q.boxN >= boxCap ())) { stand (g, p); g.t = .4f, g.mood -= 2; if (q.boxN >= boxCap ()) emote (g, "i_coin"); return; }
		if (!g.final) g.money -= (float) pr, g.spent += pr, q.box += pr, q.boxN++, q.today += pr, q.earned += pr, d.play += pr, stat[ST_EARNED] += pr, evGain += evNow ? pr : 0;
		g.t = g.final ? std::max (4.0f, evT) : q.D ().dur * r.f (.85f, 1.15f), q.uses++, q.usesToday++;
		say (E_PLAY, q.mid (), pr, g.item);
		return;
	}
	case GS_SNACK: g.t = q.D ().dur; return;
	case GS_PAY: g.wait = 0, g.pose = PO_IDLE; return;
	default: g.st = GS_REST, g.t = r.f (6, 11), g.pose = q.D ().pose == PO_EATSIT ? PO_EATSIT : PO_SIT; return;
	}
}

void House::endBrowse (Guest &g)
{
	Item &q = items[(size_t) g.item];
	const TypeDef &T = TYPES[g.type]; const Def &D = q.D ();
	Place p = places (q)[(size_t) g.seat];
	int f = D.fam, pr = priceOf (q), k = 0;
	g.got |= 1 << f;
	if (g.shady == SH_WEIGH) {
		if (q.ext >= 0) { Ext &e = exts[(size_t) q.ext]; e.buzz -= .03f; if (q.n) q.n--, g.basket = pr, g.basketN = 1, g.ext = q.ext, g.hand = "pack", g.handV = 1 + e.theme; }
		rep = std::max (.5f, rep - .006f), stand (g, p), g.t = .3f; return;
	}
	if (q.n <= 0) { d.miss++, g.mood -= f == P_BOOST ? 6 : 3; emote (g, "i_boxno"); stand (g, p), g.t = .8f, g.pose = PO_SAD; return; }
	float K = price[f == P_BOOST ? 0 : 1] == 0 ? 1.15f : price[f == P_BOOST ? 0 : 1] == 2 ? .78f : 1;
	if (f == P_BOOST) {
		const Ext &e = exts[(size_t) q.ext];
		float ap = clampf ((.35f + .65f * interest (e)) * T.intent[e.intent] * T.fam[f] * K * (g.keen ? 1.25f : 1), .1f, 2.4f);
		if (g.shady == SH_SCALP) k = count ("limit") ? 3 : std::min (q.n, 40 + 20 * star);
		else if (r.f () < .30f + .55f * ap) k = std::max (1, (int) (g.money * r.f (.25f, .60f) * std::min (ap, 1.5f) / (float) pr + r.f () * .8f));
		k = std::min ({ k, q.n, (int) (g.money / (float) pr) });
		if (k > 0) g.basketN += k, g.ext = q.ext, g.hand = "pack", g.handV = 1 + e.theme;
		if (g.shady == SH_SCALP && k > 5) { for (Guest &o : guests) if (o.inside && &o != &g && len (o.p - g.p) < 5) o.mood -= 3, emote (o, "i_soso"); rep = std::max (.5f, rep - .01f); }
	} else {
		float ap = T.fam[f] * K * fun (q) / 60 * (g.keen ? 1.25f : 1);
		if (r.f () < .25f + .5f * ap) k = f == P_ACC && r.i (3) == 0 ? 2 : f == P_SINGLE ? 1 + r.i (1 + star / 2) : 1;
		k = std::min ({ k, q.n, (int) (g.money / (float) pr) });
		if (k > 0) { g.hand = f == P_START ? "startbox" : f == P_ACC ? "binder" : f == P_SINGLE ? "card" : "plush", g.handV = f == P_SINGLE || f == P_GOODS ? r.i (5) : 0; if (f == P_SINGLE) stat[ST_SINGLES] += k; }
	}
	if (k > 0) g.keen = false;
	if (k > 0) q.n -= k, q.uses += k, q.usesToday += k, q.today += k * pr, q.earned += k * pr, g.basket += k * pr, g.cost += (int) ((float) (k * pr) * (1 - FAMS[f].margin)), g.money -= (float) (k * pr), g.bought += k, g.mood += 3 + (K > 1.1f ? 1 : K < .9f ? -2 : 0);
	else g.mood -= .5f;
	stand (g, p), g.t = .3f;
}

void House::checkout (Item &q, Guest &g)
{
	auto v = places (q); Place p = v[0];
	q.box += g.basket, q.boxN++, q.today += g.basket, q.earned += g.basket, q.uses++, q.usesToday++;
	d.shop += g.basket, d.goods += g.cost, money -= g.cost, stat[ST_EARNED] += g.basket, d.sales++, stat[ST_SALES]++, evGain += evNow ? g.basket - g.cost : 0;
	if (g.basketN) {
		d.boost += g.basketN, weekG += g.basketN, stat[ST_BOOST] += g.basketN;
		if (g.ext >= 0) exts[(size_t) g.ext].sold += g.basketN, exts[(size_t) g.ext].earned += g.basket;
	}
	addXp (1 + g.basket / 22);
	say (E_SERVED, g.p, g.basket, q.boxN);
	g.spent += g.basket, g.mood += 3, g.basket = g.cost = 0;
	stand (g, p), g.t = .3f;
	if (g.shady) { g.shady = SH_CAUGHT, g.stay = 0; return; }
	if (g.basketN && r.f () < .55f) {	// il ouvre tout de suite
		float lucky = r.f ();
		g.t = 2.6f, g.pose = lucky > .55f ? PO_CHEER : PO_LOOK, g.mood += lucky > .55f ? 6 : 1;
		if (lucky > .55f) emote (g, "i_star"); say (E_OPENPACK, g.p, lucky > .9f, g.ext);
		float dirt = .16f; for (const Item &b : items) if (b.def >= 0 && (b.D ().flags & FL_BIN) && len (b.mid () - g.p) < 6) dirt *= .4f;
		if (trash.size () < 60 && r.f () < dirt) trash.push_back ({ g.p + v2 { r.f (-.35f, .35f), r.f (-.35f, .35f) }, r.i (3), r.f (0, 6.28f), trashId++ });
	}
	g.basketN = 0, g.hand = "bag", g.handV = 0;
}
int House::serve (int i)
{
	Item &q = items[(size_t) i];
	if (q.till ()) if (Guest *g = guest (q.sit[0])) if (g->st == GS_PAY) { checkout (q, *g); stat[ST_SERVED]++; quests_ (), medals_ (); return 1; }
	return 0;
}
bool House::catch_ (int id, bool byHand)
{
	Guest *g = guest (id);
	if (!g || !g->inside || (g->shady != SH_WEIGH && g->shady != SH_SCALP)) return false;
	int was = g->shady;
	g->shady = SH_CAUGHT; if (g->basket) { if (g->ext >= 0) exts[(size_t) g->ext].stock += std::max (0, g->basketN - 3); int k = std::min (3, g->basketN), pr = g->basket / std::max (1, g->basketN); g->basketN = k, g->basket = k * pr; }
	if (g->st == GS_BROWSE) { Place p = places (items[(size_t) g->item])[(size_t) g->seat]; stand (*g, p); g->t = 1.6f, g->pose = PO_SAD; }
	g->stay = 0, g->speed = 1.7f, emote (*g, "i_soso"), stat[ST_CAUGHT]++, rep = std::min (5.0f, rep + .012f);
	addXp (byHand ? 5 : 2, g->p, byHand), say (E_CAUGHT, g->p, was, byHand), quests_ (), medals_ ();
	return true;
}

bool House::follow (v2 &p, float &ry, std::vector<v2> &path, size_t &at, float v, float dt, float lane)	// vrai : arrivé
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

void House::stepGuest (Guest &g, float dt)
{
	g.emoT -= dt;
	if (g.inside) g.hunger += dt * .0075f * TYPES[g.type].hunger, g.stay -= dt;
	switch (g.st) {
	case GS_QUEUE:	// devant la porte, avant l'ouverture ou un jour de sortie
		g.pose = r.f () < dt * .1f ? PO_CHEER : g.pose, g.ry = PI;
		if ((g.t -= dt) <= 0) { float door = r.f (DOOR + .3f, DOOR + 1.7f); g.path = { { door, g.p.y }, { door, GH + .4f } }, g.at = 0, g.st = GS_WALK, g.next = GS_LOOK; }
		return;
	case GS_WALK: {
		int cx = (int) floorf (g.p.x), cz = (int) floorf (g.p.y);
		int n = inGrid (cx, cz) ? crowd[cz][cx] : 1;
		float v = g.speed * (n > 2 ? .55f : n > 1 ? .8f : 1);
		g.walk += v * dt, g.pose = g.speed > 3 ? PO_RUN : PO_WALK;
		if (n > 3) g.mood -= dt * .6f;
		if (!g.inside && g.next != GS_GONE && g.p.y < GH + .7f) {	// à la porte
			int in = 0; for (Guest &q : guests) in += q.inside;
			if (in >= capacity () || closing) { d.away += !closing; emote (g, "i_door"); if (g.reg >= 0) regs[g.reg].here = false; g.path = { { g.p.x, GH + 2.2f }, { r.i (2) ? -15.0f : GW + 15.0f, GH + 2.2f } }, g.at = 0, g.next = GS_GONE; return; }
			g.inside = true, d.guests++, stat[ST_GUESTS]++;
			if (evNow && EVENTS[evNow].match && (g.type == G_PRO || g.type == G_CREA || g.type == G_NEW) && evPhase < 2) {	// l'inscription
				static const float F[3] = { 0, 1, 2.4f }; int64_t fee = (int64_t) ((2 + (float) level * .8f) * (float) star * .6f * F[fmt_]);
				money += fee, d.play += fee, evGain += fee, stat[ST_EARNED] += fee;
			}
		}
		if (!follow (g.p, g.ry, g.path, g.at, v, dt, g.lane)) return;
		g.path.clear (), g.at = 0;
		if (g.next == GS_GONE) { g.st = GS_GONE; return; }
		if (g.next == GS_WAIT || g.next == GS_WATCH) { g.st = g.next, g.pose = PO_IDLE; return; }
		if (g.item >= 0 && g.seat >= 0) { sitDown (g); return; }
		if (g.next == GS_EAT) { g.st = GS_EAT, g.t = r.f (6, 9), g.pose = PO_EAT; return; }
		g.st = GS_LOOK, g.t = r.f (.3f, 1.2f), g.pose = PO_IDLE;
		return;
	}
	case GS_LOOK: g.t -= dt; if (g.t <= 0) decide (g); return;
	case GS_WAIT: {	// la file de la caisse
		if (g.item < 0) { g.st = GS_LOOK, g.t = .2f; return; }
		Item &q = items[(size_t) g.item];
		int k = 0; while (k < (int) q.line.size () && q.line[(size_t) k] != g.id) k++;
		if (k == 0 && !q.sit[0]) { if (goSeat (g, g.item, 0, GS_PAY)) return; }
		v2 to = linePos (q, k), e = to - g.p; float l = len (e), s = g.speed * dt;
		if (l > .06f) g.p = g.p + e * (std::min (s, l) / l), g.pose = PO_WALK, g.walk += std::min (s, l), g.ry = face (e.x, e.y); else { v2 m = q.mid () - g.p; g.pose = PO_IDLE, g.ry = face (m.x, m.y); }
		g.wait += dt, g.mood -= dt * .35f / TYPES[g.type].patience;
		if (g.wait > 45 * TYPES[g.type].patience) { g.mood -= 9, emote (g, "i_clock"), g.got |= 62, free_ (g), leave (g); d.miss++; }
		return;
	}
	case GS_PAY:
		g.wait += dt;
		if (g.wait > 12) g.mood -= dt * .7f;
		if (g.wait > 40 * TYPES[g.type].patience) { Place p = places (items[(size_t) g.item])[0]; stand (g, p); emote (g, "i_sad"), g.mood -= 12, d.miss++, leave (g); }
		return;
	case GS_BROWSE: g.t -= dt; if (g.shady == SH_WEIGH && r.f () < dt * .4f) emote (g, "i_weigh"); if (g.t <= 0) endBrowse (g); return;
	case GS_PLAY: {
		Item &q = items[(size_t) g.item];
		g.t -= dt, q.busy = std::max (q.busy, .3f);
		if (g.t > 0) return;
		Place p = places (q)[(size_t) g.seat];
		bool vs = false; for (size_t s = 0; s < q.sit.size (); s++) if ((int) s != g.seat && q.sit[s]) if (Guest *o = guest (q.sit[s])) vs |= o->st == GS_PLAY;
		bool win = vs && r.f () < .5f, dom = false; int la = latest (); if (la >= 0) for (auto &c : exts[(size_t) la].cards) dom |= c.state == C_DOMIN;
		float f = fun (q) / 60 * TYPES[g.type].fam[6];
		g.mood += clampf ((f - .55f) * 9, -2, 7) * (vs ? 1 : .35f) + (win ? 3 : 0) - (dom && g.type == G_PRO ? 2.5f : 0) + (price[2] == 0 ? 1 : price[2] == 2 ? -1.5f : 0);
		g.plays++, d.games++, stat[ST_GAMES]++, addXp (1 + q.D ().price / 4), g.stay += 6;
		for (int k = 2; k > 0; k--) g.last[k] = g.last[k - 1];
		g.last[0] = g.item;
		if (shopTable (q) && !g.keen && r.i (2)) g.keen = true, g.got &= ~(1 << P_BOOST | 1 << P_START | 1 << P_ACC);	// (il repasse devant les rayons)
		if (win && r.f () < .5f) emote (g, pick<const char *> (r, { "i_happy", "i_star", "i_heart" }));
		if (!g.final && vs && f > .6f && r.f () < .42f && g.stay > 0 && !closing && g.money >= (float) priceOf (q) && q.boxN < boxCap ()) { g.next = GS_PLAY; sitDown (g); return; }	// « La revanche ! »
		g.final = false, stand (g, p), g.t = win ? 1.6f : .7f, g.pose = win ? PO_CHEER : r.i (3) ? PO_IDLE : PO_SAD;
		return;
	}
	case GS_SNACK: {
		if ((g.t -= dt) > 0) return;
		Item &q = items[(size_t) g.item]; Place p = places (q)[(size_t) g.seat];
		int pr = priceOf (q); bool food = q.D ().flags & (FL_FOOD | FL_DRINK); int it = g.item;
		if ((float) pr <= g.money && q.boxN < boxCap ()) {
			int c = (int) ((float) pr * (1 - FAMS[F_SNACK].margin) + .5f);
			g.money -= (float) pr, g.spent += pr, q.box += pr, q.boxN++, q.today += pr, q.earned += pr, q.uses++, q.usesToday++, d.play += pr, d.goods += c, money -= c, stat[ST_EARNED] += pr, addXp (1);
			if (food) d.snacks++, stat[ST_SNACKS]++, g.hunger = std::max (0.0f, g.hunger - (q.D ().flags & FL_FOOD ? .6f : .45f)), g.stay += 8, g.hand = q.D ().flags & FL_FOOD ? strcmp (q.D ().id, "icecart") ? "f_donut" : "f_icecream" : "f_soda", g.handV = 0;
			g.mood += 2.5f + (float) (q.D ().beauty > 2);
		}
		for (int k = 2; k > 0; k--) g.last[k] = g.last[k - 1];
		g.last[0] = it;
		stand (g, p), g.t = .4f;
		if (!food) { if (r.i (3) == 0) g.pose = PO_CHEER, g.t = 1.4f, g.mood += 3, emote (g, "i_star"); return; }
		for (size_t i = 0; i < items.size (); i++) if (items[i].def >= 0 && items[i].reach && !strcmp (items[i].D ().id, "table2")) for (size_t s = 0; s < items[i].sit.size (); s++) if (!items[i].sit[s] && goSeat (g, (int) i, (int) s, GS_REST)) { g.mood += 3; return; }
		if (!wander (g, GS_EAT)) g.st = GS_EAT, g.t = 7, g.pose = PO_EAT;
		return;
	}
	case GS_WATCH: {
		if (g.item >= 0 && items[(size_t) g.item].def >= 0) { v2 e = items[(size_t) g.item].mid () - g.p; g.ry = face (e.x, e.y); }
		bool fin_ = evNow && EVENTS[evNow].match && evPhase == 2;
		if (g.pose == PO_IDLE && r.f () < dt * (fin_ ? .3f : .10f)) g.pose = PO_CHEER, g.wait = 1.3f;
		if (g.pose == PO_CHEER && (g.wait -= dt) <= 0) g.pose = PO_IDLE;
		g.mood += dt * (fin_ ? .5f : .25f);
		if (!fin_) g.t -= dt;
		if (g.t <= 0 || closing) free_ (g), g.st = GS_LOOK, g.t = .3f;
		return;
	}
	case GS_EAT: case GS_REST:
		g.t -= dt;
		if (g.t > 0) return;
		if (g.st == GS_REST) g.mood += 3, g.stay += 8;
		if (g.item >= 0) { Item &q = items[(size_t) g.item]; auto v = places (q); if ((size_t) g.seat < v.size ()) stand (g, v[(size_t) g.seat]); }
		else if (r.f () < .2f && trash.size () < 60) { bool bin = false; for (const Item &b : items) bin |= b.def >= 0 && (b.D ().flags & FL_BIN) && len (b.mid () - g.p) < 5; if (!bin || r.i (3) == 0) trash.push_back ({ g.p + v2 { r.f (-.3f, .3f), r.f (-.3f, .3f) }, r.i (3), r.f (0, 6.28f), trashId++ }); }
		if (g.hand && g.hand[0] == 'f') g.hand = g.spent > 20 ? "bag" : nullptr;
		free_ (g), g.y = 0, g.st = GS_LOOK, g.t = .3f, g.pose = PO_IDLE;
		return;
	default: return;
	}
}

// --- l'équipe ---------------------------------------------------------------------------------------------------------

int Worker::wage () const { return (int) ((name.empty () ? 1 : .4f) * (float) TRADES[trade].wage * (1 + .35f * (float) (level - 1)) * (trait == 2 ? .7f : 1) + .5f); }
int House::staffMax () const { static const int N[5] = { 5, 10, 16, 23, 30 }; return N[std::clamp (star, 1, 5) - 1]; }
int House::places (int trade) const { return trade == T_CONCEPT ? count ("desk_c") : trade == T_ARTIST ? count ("desk_a") : 99; }
int House::team (int trade, int *best) const { int n = 0, b = 0; for (auto &w : staff) if (w.trade == trade) n++, b = std::max (b, w.level); if (best) *best = b; return n; }
void House::candidates ()
{
	cand.clear ();
	for (int i = 0; i < NTRADES; i++) {
		Worker w;
		w.trade = i, w.level = 1 + (level > 12 && r.i (4) == 0) + (level > 20 && r.i (5) == 0), w.trait = r.i (NTRAITS), w.first = r.i (NFIRST), w.model = TRADES[i].model, w.variant = r.i (4);
		if (i != T_CONCEPT && i != T_ARTIST && w.trait == 6) w.trait = 0;
		cand.push_back (w);
	}
}
bool House::hire (int c)
{
	if (c < 0 || (size_t) c >= cand.size ()) return false;
	Worker w = cand[(size_t) c];
	if (TRADES[w.trade].level > level) return why = tr ("Pas encore : montez de niveau."), say (E_NO), false;
	if ((int) staff.size () >= staffMax ()) return why = tr ("L'équipe est au complet : une étoile de plus l'agrandit."), say (E_NO), false;
	if (team (w.trade) >= places (w.trade)) return why = tr (w.trade == T_CONCEPT ? "Il faut un bureau de conception libre dans l'atelier." : "Il faut une table à dessin libre dans l'atelier."), say (E_NO), false;
	if (money < w.wage ()) return why = tr ("Pas assez d'argent."), say (E_NO), false;
	money -= w.wage (), d.wages += w.wage ();
	w.p = { DOOR + .6f, 20.5f };
	staff.push_back (w), stat[ST_HIRED]++;
	Worker k = w; k.first = r.i (NFIRST), k.trait = r.i (NTRAITS), k.level = 1, k.variant = r.i (4); cand[(size_t) c] = k;
	addXp (10), quests_ ();
	return true;
}
void House::fire (int s) { if (s >= 0 && (size_t) s < staff.size ()) staff.erase (staff.begin () + s); for (auto &w : staff) w.item = w.to = w.spot = -1, w.task = w.job = w.load = 0; }

bool House::sendTo (Worker &w, int item, bool back)	// y aller ; il s'y mettra à sa place
{
	const Item &q = items[(size_t) item];
	Place p = back || places (q).empty () ? behind (q, w.spot > 0 ? w.spot : 0) : places (q)[0];
	if (!back) for (auto &o : places (q)) if (o.ok) { p = o; break; }
	if (!p.ok || !route (w.p, p.cx, p.cz, true, w.path)) return false;
	w.at = 0, w.task = 1, w.t = 0;
	return true;
}
void House::idle (Worker &w, bool staffer)
{
	w.pose = PO_IDLE;
	if (r.i (5)) return;
	int x = (int) w.p.x + r.i (9) - 4, z = (int) w.p.y + r.i (9) - 4;
	if (inGrid (x, z) && walk (x, z, staffer) && zoneAt (x, z) == zoneAt ((int) w.p.x, (int) w.p.y) && route (w.p, x, z, true, w.path)) w.at = 0, w.task = 1, w.job = 0, w.item = -1;
}

void House::stepWorker (Worker &w, float dt)
{
	float rate = w.rate ();
	auto gain = [&] (float n) { w.xp += n * (w.has (3) ? 2 : 1); static const float L[3] = { 80, 300, 1e9f }; if (w.xp > L[std::min (w.level, 3) - 1] && w.level < 3) w.level++, say (E_LEVELSTAFF, w.p, w.level, 0, who (w)); };
	auto done = [&] () { w.item = w.to = w.trash = -1, w.task = w.job = 0, w.load = 0, w.ext = -1, w.phase = .2f; };
	auto taken = [&] (int i, bool to = false) { for (auto &o : staff) if (&o != &w && ((to ? o.to : o.item) == i || (!to && o.to == i))) return true; return false; };
	if (w.has (1) && !closing) for (Guest &g : guests) if (g.inside && len (g.p - w.p) < 2.5f) g.mood += dt * .16f;
	if (w.has (5) && w.task == 1 && cleanAt (w.p, .7f, false)) gain (.5f);
	if (w.has (7) && r.f () < dt / 600) ideas++, say (E_IDEAS, w.p, 1);
	if ((w.item >= 0 && ((size_t) w.item >= items.size () || items[(size_t) w.item].def < 0)) || (w.to >= 0 && ((size_t) w.to >= items.size () || items[(size_t) w.to].def < 0))) done ();
	if (w.task == 1) {
		w.pose = w.load ? PO_CARRY : w.job == 9 ? PO_RUN : PO_WALK, w.walk += dt * 1.6f * rate;
		if (!follow (w.p, w.ry, w.path, w.at, 1.55f * std::min (rate, 1.7f) * (w.job == 9 ? 1.5f : 1), dt, 0)) return;
		w.path.clear (), w.at = 0, w.task = 2, w.t = 0;
	}
	auto look = [&] (int i) { v2 e = items[(size_t) i].mid () - w.p; w.ry = face (e.x, e.y); };
	// les travaux communs : 1 à son poste, 2 regarnir (la réserve puis le rayon), 3 vider, 4 ramasser, 5 porter une pile, 6 réparer, 7 charger le camion, 9 rattraper quelqu'un
	auto refillJob = [&] () {
		int b = -1; float bs = .52f;
		for (size_t i = 0; i < items.size (); i++) if (canRefill (items[i]) && !taken ((int) i, true)) { float s = (float) items[i].n / (float) items[i].cap (); if (s < bs) bs = s, b = (int) i; }
		if (b < 0 || !route (w.p, 12, 14, true, w.path)) return false;
		w.to = b, w.item = -1, w.job = 2, w.task = 1, w.at = 0, w.load = 0;
		return true;
	};
	auto emptyJob = [&] (bool tills) {
		int b = -1; float bs = 1e9f;
		for (size_t i = 0; i < items.size (); i++) { Item &q = items[i]; if (q.def < 0 || q.boxN < (q.till () ? 14 : 10) || !q.reach || (q.till () && !tills) || taken ((int) i)) continue; float s = len (q.mid () - w.p) - (float) q.boxN; if (s < bs) bs = s, b = (int) i; }
		if (b < 0) return false;
		if (!sendTo (w, b, false)) return false;
		w.item = b, w.job = 3; return true;
	};
	auto cleanJob = [&] () {
		int bt = -1; float bs = 1e9f; v2 p;
		for (auto &t : trash) { bool tk = false; for (auto &o : staff) tk |= &o != &w && o.trash == t.id; float s = len (t.p - w.p); if (!tk && s < bs && walk ((int) t.p.x, (int) t.p.y)) bs = s, bt = t.id, p = t.p; }
		if (bt < 0 || !route (w.p, (int) p.x, (int) p.y, true, w.path)) return false;
		w.trash = bt, w.job = 4, w.task = 1, w.at = 0; return true;
	};
	if (w.task == 2) switch (w.job) {
	case 2:
		if (!w.load) { w.pose = PO_WORK; if ((w.t += dt * rate) < .5f) return; w.load = 1; if (w.to < 0 || !sendTo (w, w.to, false)) { done (); return; } return; }
		if (w.to < 0) { done (); return; }
		look (w.to), w.pose = PO_WORK; if ((w.t += dt * rate) < 1.3f) return;
		if (refill (w.to, false, w.has (4) ? 1 << 30 : 40 + 30 * star)) gain (1);
		done (); return;
	case 3: if (w.item < 0) { done (); return; } look (w.item), w.pose = PO_WORK; if ((w.t += dt * rate) < 1) return; collect (w.item, false), gain (1), done (); return;
	case 4: w.pose = PO_WORK; if ((w.t += dt * rate) < .7f) return; if (cleanAt (w.p, .9f, false)) gain (1); done (); return;
	case 5: {
		if (!w.load) {	// prendre la pile
			if (w.item < 0) { done (); return; }
			Item &q = items[(size_t) w.item]; look (w.item), w.pose = PO_WORK;
			if ((w.t += dt * rate) < .6f) return;
			w.load = std::min (q.out, std::max (24, q.D ().cap) * (w.has (4) ? 3 : 2));
			if (w.load <= 0) { done (); return; }
			int to = nextMach (w.item); bool ok = false;
			if (to >= 0) ok = sendTo (w, to, true);
			else if (to == -2) { for (size_t i = 0; i < items.size (); i++) if (items[i].def >= 0 && items[i].D ().cat == K_PRESS && items[i].D ().fam == F_NONE && items[i].D ().cap && (ok = sendTo (w, (int) i, true))) { to = (int) i; break; } if (!ok) { ok = true, w.task = 2, w.t = 0; } }
			if (!ok) { done (); return; }
			w.to = to, w.trash = q.D ().fam, w.ext = q.D ().fam, q.out -= w.load;
			return;
		}
		int n = w.load, f = w.ext; if (w.to >= 0) look (w.to); w.pose = PO_WORK;
		if ((w.t += dt * rate) < .5f) return;
		if (f == M_PACK) { int room = palletMax () - palletN (); bool own = false; for (Job &j : jobs) if (j.done < j.qty) { own = j.kind == 2; break; } if (own) room = n; if (room <= 0) { w.pose = PO_IDLE; return; } stored (n); }	// (il attend une place)
		else if (w.to >= 0) items[(size_t) w.to].in += n;
		gain (1), done (); return;
	}
	case 6: {
		if (w.item < 0) { done (); return; }
		Item &q = items[(size_t) w.item]; look (w.item), w.pose = PO_HIT;
		if ((w.t += dt * rate) < (q.state == 1 ? 4 : 2.5f)) return;
		if (q.state == 1) q.state = 0, stat[ST_REPAIR]++, say (E_FIXED, q.mid (), 0, w.item), gain (3), quests_ ();
		q.wear *= .3f, done (); return;
	}
	case 7:
		if (w.load <= 0) { w.pose = PO_WORK; if ((w.t += dt * rate) < .7f) return; w.load = 1; if (!route (w.p, DOCKX, DOCKZ, true, w.path)) { done (); return; } w.at = 0, w.task = 1; return; }
		w.pose = PO_WORK, w.ry = PI / 2; if ((w.t += dt * rate) < .8f) return;
		if (++w.spot >= 3) { w.spot = -1; for (size_t o = 0; o < orders.size (); o++) if (orders[o].state == 1 && canShip (orders[o])) { ship ((int) o); break; } gain (4), done (); return; }
		w.load = 0; { bool ok = false; for (size_t i = 0; i < items.size () && !ok; i++) if (items[i].def >= 0 && items[i].D ().cat == K_PRESS && items[i].D ().fam == F_NONE && items[i].D ().cap) ok = sendTo (w, (int) i, true); if (!ok) w.task = 2, w.t = 0; }
		return;
	case 9: { Guest *g = guest (w.trash); if (g && len (g->p - w.p) < 1.6f) { if (catch_ (g->id, false)) gain (3); w.pose = PO_WAVE; } done (); return; }
	default: break;
	}
	switch (w.trade) {
	case T_SELL: {
		if (w.job == 1 && w.item >= 0) {
			Item &q = items[(size_t) w.item];
			if (!q.till ()) { done (); return; }
			Place p = behind (q, 0); w.p = p.p, w.ry = p.ry, q.staffed = 2;
			Guest *c = guest (q.sit[0]);
			if (c && c->st == GS_PAY) { w.pose = PO_WORK, w.phase = 1.2f; if ((w.t += dt * rate) < 2.6f) return; w.t = 0, checkout (q, *c), gain (1); if (q.boxN >= 14) collect (w.item, false); return; }
			w.pose = PO_IDLE, w.t = 0;
			if (q.sit[0] || !q.line.empty ()) return;
			if ((w.phase -= dt) > 0) return;
			w.phase = 1; v2 back { p.cx + .5f, p.cz + .5f }, was = w.p; w.p = back; if (!refillJob ()) w.p = was;
			return;
		}
		w.task = 0;
		if ((w.phase -= dt) > 0) return;
		w.phase = .4f;
		for (size_t i = 0; i < items.size (); i++) if (items[i].till () && items[i].reach) { bool tk = false; for (auto &o : staff) tk |= &o != &w && o.trade == T_SELL && o.item == (int) i && o.job == 1; if (tk) continue; if (sendTo (w, (int) i, true)) { w.item = (int) i, w.job = 1; return; } }
		if (refillJob () || emptyJob (true) || cleanJob ()) return;
		idle (w, false); return;
	}
	case T_REF:
		w.task = 0;
		for (Guest &g : guests) if (g.st == GS_PLAY && len (g.p - w.p) < 3.2f) g.mood += dt * .22f;
		if ((w.phase -= dt) > 0) return;
		w.phase = .4f;
		if (emptyJob (false) || cleanJob ()) return;
		if (r.i (4) == 0) for (int k = 0; k < 8; k++) { int i = r.i ((int) items.size ()); if (items[(size_t) i].table () && items[(size_t) i].sit[0]) { int x = items[(size_t) i].x + r.i (4) - 1, z = items[(size_t) i].z + r.i (3) - 1; if (inGrid (x, z) && walk (x, z) && route (w.p, x, z, true, w.path)) { w.at = 0, w.task = 1; return; } } }
		w.pose = PO_IDLE; return;
	case T_GUARD: {
		w.task = 0;
		if ((w.phase -= dt) > 0) return;
		w.phase = .3f;
		for (Guest &g : guests) if (g.inside && (g.shady == SH_WEIGH || g.shady == SH_SCALP) && len (g.p - w.p) < 5 + 2 * (float) w.level) { if (len (g.p - w.p) < 1.6f) { if (catch_ (g.id, false)) gain (3); return; } if (route (w.p, (int) g.p.x, (int) std::min (g.p.y, GH - 1.f), true, w.path)) { w.at = 0, w.task = 1, w.job = 9, w.trash = g.id; return; } }
		if (r.i (6) == 0) for (int k = 0; k < 10; k++) { int i = r.i ((int) items.size ()); if (items[(size_t) i].def >= 0 && items[(size_t) i].D ().fam == P_BOOST) { int x = items[(size_t) i].x + r.i (5) - 2, z = items[(size_t) i].z + r.i (5) - 2; if (inGrid (x, z) && walk (x, z) && route (w.p, x, z, true, w.path)) { w.at = 0, w.task = 1; return; } } }
		w.pose = PO_IDLE; return;
	}
	case T_COURIER:
		w.task = 0;
		if ((w.phase -= dt) > 0) return;
		w.phase = .5f;
		if (truck < 0) for (auto &o : orders) if (o.state == 1 && canShip (o)) {
			bool tk = false; for (auto &c : staff) tk |= &c != &w && c.job == 7;
			if (tk) break;
			for (size_t i = 0; i < items.size (); i++) if (items[i].def >= 0 && items[i].D ().cat == K_PRESS && items[i].D ().fam == F_NONE && items[i].D ().cap && sendTo (w, (int) i, true)) { w.job = 7, w.spot = 0, w.load = 0, w.item = -1; return; }
		}
		if (refillJob ()) return;
		idle (w, true); return;
	case T_PRINT: {
		w.task = 0;
		if ((w.phase -= dt) > 0) return;
		w.phase = .4f;
		int b = -1, job = 0; float bs = 0;
		for (size_t i = 0; i < items.size (); i++) {
			Item &q = items[i];
			if (!q.mach () || !q.reach || taken ((int) i)) continue;
			float s = 0; int j = 0;
			if (q.state == 1) s = 100, j = 6;
			else if (q.out > 0 && nextMach ((int) i) != -1 && (q.out >= q.D ().cap || (q.D ().fam != M_PRESS ? q.in == 0 : q.busy <= 0))) s = 4 + (float) q.out / (float) q.D ().cap * 6 - len (q.mid () - w.p) * .3f, j = 5;
			else if (q.wear > .5f && q.busy <= 0) s = 2, j = 6;
			if (s > bs) bs = s, b = (int) i, job = j;
		}
		if (b >= 0 && sendTo (w, b, true)) { w.item = b, w.job = job, w.load = 0; return; }
		idle (w, true); return;
	}
	default: {	// T_CONCEPT, T_ARTIST : à leur bureau
		const char *id = w.trade == T_CONCEPT ? "desk_c" : "desk_a";
		if (w.job != 1 || w.item < 0) {
			w.task = 0;
			if ((w.phase -= dt) > 0) return;
			w.phase = 1, w.pose = PO_IDLE;
			for (size_t i = 0; i < items.size (); i++) if (items[i].def >= 0 && !strcmp (items[i].D ().id, id) && !taken ((int) i) && sendTo (w, (int) i, true)) { w.item = (int) i, w.job = 1; return; }
			return;
		}
		Place p = behind (items[(size_t) w.item], 0);
		w.p = p.p, w.ry = p.ry, w.pose = proj.phase == PH_DEV && proj.dil < 0 ? w.trade == T_ARTIST ? PO_DRAW : PO_WORK : PO_SIT;
		if (proj.phase == PH_DEV && proj.dil < 0) gain (dt * .12f);
		return;
	}
	}
}

}
