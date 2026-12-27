// demo.cpp -- Korin Arcade : la salle de l'écran titre (data/demo.txt), composée ici case par case.
//   demo > src/apps/korinarcade/data/demo.txt
#include "hall.h"
#include <stdio.h>
#include <string.h>
namespace kv { const char *tr (const char *s) { return s; } }
using namespace kv;

static void put (const char *id, int x, int z, int r = 0, int skin = 0)
{
	int i = A.place (defOf (id), x, z, r, skin);
	if (i < 0) fprintf (stderr, "refusé : %s %d %d %d (%s)\n", id, x, z, r, A.why.c_str ());
}
int main (int n, char **a)
{
	A.fresh ("Korin Arcade", 11);
	A.items.clear (), A.quests.clear (), A.rebuild ();
	A.level = 30, A.star = 5, A.rooms = 511, A.rep = 4.6f, A.day = 6, A.money = 100000000, A.parts = 500;
	A.rebuild ();
	static const int F[NROOMS] = { 0, 5, 2, 9, 7, 11, 3, 1, 13 }, L[NROOMS] = { 0, 0, 2, 4, 3, 4, 7, 5, 8 };
	for (int i = 0; i < NROOMS; i++) A.floorS[i] = F[i], A.wallS[i] = L[i];
	// le garage : les bornes rétro, de part et d'autre de l'allée
	const char *R[4] = { "cab_shoot", "cab_maze", "cab_block", "cab_fight" };
	for (int i = 0; i < 4; i++) put (R[i], 8 + i, 15), put (R[(i + 2) & 3], 14 + i, 15), put (i & 1 ? "cab_race" : R[(i + 1) & 3], 8 + i, 18), put (i & 1 ? R[i] : "cab_race", 14 + i, 18);
	put ("plant_c", 8, 21), put ("plant_c", 17, 21), put ("hero", 10, 21), put ("gacha", 15, 21, 2), put ("rug_b", 12, 19);
	// l'aile ouest : les flippers
	const char *Q[3] = { "pin_a", "pin_b", "pin_c" };
	for (int i = 0; i < 6; i++) put (Q[i % 3], 0, 15 + i, 1), put (Q[(i + 1) % 3], 4, 15 + i, 1);
	put ("n_star", 0, 18, 1), put ("lamp", 7, 21), put ("bench_s", 2, 21, 2), put ("bin", 6, 21);
	// l'aile est : le snack
	put ("snackbar", 19, 15), put ("stove", 23, 14), put ("oven", 24, 14), put ("fridge", 25, 14), put ("fountain_s", 18, 14), put ("popcorn", 25, 16, 3), put ("vending", 25, 17, 3);
	put ("booth", 18, 19), put ("booth", 21, 19), put ("table2", 18, 21), put ("table2", 21, 21), put ("table2", 24, 19), put ("plant_a", 25, 21), put ("bin", 24, 21);
	// la grande salle
	put ("hockey", 9, 8), put ("hockey", 9, 11), put ("billiard", 16, 11, 0), put ("foosball", 13, 11), put ("foosball", 15, 8), put ("jukebox", 17, 7), put ("fountain", 12, 8), put ("disco", 13, 13), put ("aquarium", 14, 7), put ("plant_c", 8, 7);
	// à l'ouest : les tickets et les lots
	put ("prizebar", 1, 7), put ("claw", 0, 10, 1, 0), put ("claw", 0, 11, 1, 1), put ("claw", 0, 12, 1, 2), put ("skee", 4, 10), put ("skee", 5, 10), put ("basket", 6, 10), put ("wheel", 6, 7), put ("hammer", 7, 7), put ("mole", 5, 7), put ("n_heart", 0, 9, 1);
	// à l'est : les simulateurs et le bowling
	put ("racer", 18, 7), put ("racer", 19, 7), put ("moto", 20, 7), put ("ski", 21, 7), put ("cockpit", 23, 7), put ("bowling", 25, 9), put ("bowling", 24, 9), put ("vr", 19, 11);
	// au fond : le studio, l'atelier, la scène
	put ("desk", 1, 1), put ("desk", 4, 1), put ("desk", 1, 4), put ("whiteboard", 6, 0), put ("server", 0, 0), put ("coffee", 8, 1, 3), put ("plant_c", 0, 6);
	put ("bench", 10, 0), put ("rack", 12, 0), put ("press", 14, 0), put ("rack", 9, 0);
	put ("karaoke", 20, 1), put ("guitar", 17, 0), put ("drums", 23, 1), put ("dance", 18, 4, 0), put ("dance", 23, 4), put ("speaker", 19, 0), put ("speaker", 22, 0), put ("speaker", 25, 0), put ("n_play", 20, 0);
	A.menu[0] = 0, A.menu[1] = 1, A.menu[2] = 2, A.menu[3] = 4, A.menu[4] = 5, A.menu[5] = 7;
	for (int i = 0; i < A.shelfMax (); i++) A.shelf[i] = i + 2;
	for (int t = 0; t < 4; t++) for (int k = 0; k < (t == 0 ? 4 : t == 1 ? 3 : 2); k++) { A.cand.clear (); Worker w; w.trade = t, w.first = t * 5 + k, w.level = 3, w.trait = 0, w.model = TRADES[t].model; A.cand.push_back (w); if (!A.hire (0)) fprintf (stderr, "équipe %d : %s\n", t, A.why.c_str ()); }
	A.cand.clear ();
	for (size_t i = 0; i < A.items.size (); i++) { auto &q = A.items[i]; if (!q.reach) fprintf (stderr, "hors d'atteinte : %s %d %d\n", q.D ().id, q.x, q.z); if (q.machine () && i % 3 == 0) q.up = 1; }
	A.money = 12345, A.level = 12, A.t = 200, A.ev.clear ();
	fprintf (stderr, "%zu objets, %d places, charme %.0f, %zu coins\n", A.items.size (), A.capacity (), A.beauty (), A.corners.size ());
	fputs (A.save ().c_str (), stdout);
	(void) n, (void) a;
}
