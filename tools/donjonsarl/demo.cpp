// demo.cpp -- Donjon SARL : le donjon de l'écran titre (data/demo.txt), composé ici salle par salle.
//   demo > src/apps/donjonsarl/data/demo.txt
#include "dungeon.h"
#include <stdio.h>
namespace kv { const char *tr (const char *s) { return s; } }
using namespace kv;

int main ()
{
	A.fresh ("Donjon SARL", 11);
	A.quests.clear (), A.chores.clear (), A.staff.clear ();
	A.level = 30, A.star = 5, A.cols = 6, A.rep = 4.6f, A.day = 6, A.money = 1000000000, A.tavern = A.shop = 3;
	for (Room &q : A.room) q = Room ();
	static const int R[NSLOT] = { RK_PATROL, RK_CHEST, RK_BOULDER, RK_CAMP, RK_CRYPT, RK_LEVERS, RK_DRAGON, RK_GOLD, RK_FLAMES, RK_ARENA, RK_FOUNTAIN, RK_LAB };
	for (int i = 0; i < NSLOT; i++) { if (!A.install (i, R[i])) fprintf (stderr, "refusé : salle %d (%s)\n", i, A.why.c_str ()); A.room[i].level = 1 + i % 3; }
	static const int K[NPLACE] = { PK_LODGE, PK_VAULT, PK_WORKSHOP, PK_COSTUMES, PK_CONTROL, PK_CANTEEN, PK_LODGE, PK_COMPLAINTS, PK_WORKSHOP, PK_INFIRMARY, PK_SCHOOL, PK_LODGE };
	for (int i = 0; i < NPLACE; i++) if (!A.setPlace (i, K[i])) fprintf (stderr, "refusé : coulisses %d (%s)\n", i, A.why.c_str ());
	for (int t = 0; t < NTRADES; t++) for (int k = 0; k < (t == T_SETTER ? 7 : t == T_ACTOR ? 5 : t == T_STAR ? 1 : 3); k++) { int c = -1; for (size_t i = 0; i < A.cand.size (); i++) if (A.cand[i].trade == t) c = (int) i; if (c < 0) continue; A.cand[(size_t) c].level = 3; if (!A.hire (c)) fprintf (stderr, "équipe %d : %s\n", t, A.why.c_str ()); }
	A.cand.clear ();
	A.money = 12345, A.level = 12, A.t = 60, A.evPlan = 0, A.ev.clear ();
	fprintf (stderr, "%d salles, %d genres, %zu personnes\n", A.courseN (), A.famsN (), A.staff.size ());
	fputs (A.save ().c_str (), stdout);
}
