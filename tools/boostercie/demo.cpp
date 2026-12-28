// demo.cpp -- Booster & Cie : le complexe de l'écran titre (data/demo.txt), composé ici case par case.
//   demo > src/apps/boostercie/data/demo.txt
#include "house.h"
#include <stdio.h>
#include <string.h>
namespace kv { const char *tr (const char *s) { return s; } }
using namespace kv;

static void put (const char *id, int x, int z, int r = -1)
{
	int d = defOf (id), i = A.place (d, x, z, r < 0 ? A.autoRot (d, x, z, 0) : r);
	if (i < 0) fprintf (stderr, "refusé : %s %d %d %d (%s)\n", id, x, z, r, A.why.c_str ());
}
int main (int n, char **a)
{
	A.fresh ("Booster & Cie", 11);
	A.items.clear (), A.quests.clear (), A.rebuild ();
	A.level = 30, A.star = 5, A.rooms = (1 << NROOMS) - 1, A.rep = 4.6f, A.day = 6, A.money = 100000000, A.ideas = 500;
	A.rebuild ();
	A.floorS[Z_PLAY] = 5, A.floorS[Z_STUDIO] = 6;
	// le magasin et son aile
	put ("till", 17, 17, 2), put ("till", 21, 17, 2), put ("rack_c", 13, 14, 0), put ("rack_b", 17, 14, 0), put ("rack_a", 10, 14, 0), put ("shelf_start", 11, 14, 0), put ("gacha", 10, 20, 1), put ("acc_b", 13, 17, 0), put ("limit", 14, 20), put ("rug_a", 12, 19), put ("knight", 10, 21, 0), put ("cutout", 13, 21, 0);
	put ("case_b", 21, 14, 0), put ("case_a", 25, 14, 0), put ("goods", 27, 14, 0), put ("goods", 28, 14, 0), put ("start_b", 24, 17, 0), put ("rack_s", 26, 17, 0), put ("dragon", 25, 19, 0), put ("sofa", 21, 20, 2), put ("plant_c", 29, 21), put ("plant_c", 20, 21), put ("shelf_acc", 29, 17, 3), put ("shelf_acc", 29, 18, 3), put ("bin", 23, 21), put ("lamp", 28, 21);
	// la salle de jeu, la grande salle, l'arène
	for (int i = 0; i < 3; i++) for (int j = 0; j < 2; j++) put (j ? "table_c" : "table_a", 1 + i * 3, 16 + j * 3, 0);
	put ("buvette", 1, 14, 0), put ("cookies", 4, 14, 0), put ("vending", 5, 14, 0), put ("icecart", 6, 14, 0), put ("table2", 8, 21), put ("table2", 5, 21), put ("bin", 3, 21), put ("plant_c", 0, 21), put ("trophies", 0, 18, 1), put ("n_star", 0, 16, 1);
	put ("film", 4, 9, 0), put ("bleacher", 2, 12, 2), put ("bleacher", 4, 12, 2), put ("bleacher", 6, 12, 2), put ("table_b", 0, 8), put ("table_b", 8, 8), put ("board", 0, 11, 1), put ("demo", 8, 11);
	put ("table_d", 1, 2), put ("table_d", 4, 2), put ("table_d", 7, 2), put ("podium", 4, 0, 0), put ("wscreen", 1, 0, 0), put ("bunting", 7, 0, 0), put ("banner", 3, 0, 0), put ("banner", 6, 0, 0), put ("trade", 1, 5), put ("trade", 4, 5), put ("trade", 7, 5);
	// l'atelier et le grand atelier
	put ("desk_c", 11, 8), put ("desk_c", 14, 8), put ("desk_a", 11, 11), put ("desk_a", 14, 11), put ("testtab", 18, 8), put ("lightbox", 18, 11), put ("coffee", 10, 13), put ("plant_c", 19, 12);
	put ("ideas", 11, 0, 0), put ("library", 14, 0, 0), put ("frames", 17, 0, 0), put ("desk_a", 11, 3), put ("desk_c", 14, 3), put ("desk_a", 17, 3), put ("armchair", 10, 5, 1), put ("rug_b", 12, 5), put ("aquarium", 15, 5), put ("bookshelf", 19, 0, 0);
	// l'imprimerie et sa halle
	put ("press_a", 21, 7, 0), put ("cut_a", 23, 7, 0), put ("pack_a", 24, 7, 0), put ("pallet", 25, 7, 0), put ("pallet", 26, 7, 0), put ("pallet_b", 26, 12, 2), put ("pallet_b", 24, 12, 2), put ("paper", 20, 12), put ("qc", 22, 12, 2);
	put ("press_c", 21, 1, 0), put ("cut_c", 24, 1, 0), put ("pack_c", 25, 1, 0), put ("pallet", 27, 1, 0), put ("press_b", 21, 4, 0), put ("cut_b", 23, 4, 0), put ("pack_b", 24, 4, 0), put ("pallet", 25, 4, 0), put ("pallet_b", 28, 1, 0), put ("paper", 20, 0);
	// des extensions, pour garnir les rayons
	static const int TH[5] = { 0, 1, 2, 4, 7 };
	for (int i = 0; i < 5; i++) { Ext e = A.exts[0]; e.theme = TH[i], e.name = A.extName (TH[i], 3), e.out = true, e.day = 1 + i, e.score = 70 + 5 * i, e.stock = 700; for (Card &c : e.cards) c.name = THEMES[TH[i]].noun[c.noun]; if (i) A.exts.push_back (e); else A.exts[0] = e; }
	int k = 0; for (Item &q : A.items) if (q.shelf ()) q.n = q.cap (), q.ext = q.D ().fam == P_BOOST ? 4 - k++ % 5 : -1;
	static const int T[13] = { T_SELL, T_SELL, T_SELL, T_REF, T_REF, T_CONCEPT, T_CONCEPT, T_CONCEPT, T_ARTIST, T_ARTIST, T_PRINT, T_PRINT, T_PRINT };
	A.staff.clear (); for (int i = 0; i < 13; i++) { Worker w; w.trade = T[i], w.level = 3, w.first = i * 2 % NFIRST, w.model = TRADES[T[i]].model, w.trait = i % 3, w.variant = i % 3, w.p = { 14.f + (float) (i % 4), 18.f + (float) (i % 3) }; A.staff.push_back (w); }
	Job j; j.ext = 4, j.qty = 6000, j.kind = 1; A.jobs.push_back (j), A.rush = 40, A.proj.phase = PH_NONE;
	A.rebuild (); std::string s = A.save ();
	for (int i = 0; i < 3000; i++) { A.tick (.05f); A.ev.clear (); } if (n > 1 && a) { int in = 0, un = 0; for (auto &g : A.guests) in += g.inside; for (auto &q : A.items) un += q.def >= 0 && !q.reach; fprintf (stderr, "%zu objets, %d clients, %d hors d'atteinte\n", A.items.size (), in, un); for (auto &q : A.items) if (q.def >= 0 && !q.reach) fprintf (stderr, "  %s %d %d\n", q.D ().id, q.x, q.z); }
	fwrite (s.data (), 1, s.size (), stdout);
	return 0;
}
