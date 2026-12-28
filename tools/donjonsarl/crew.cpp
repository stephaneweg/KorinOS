// crew.cpp -- Donjon SARL : ce que tient une équipe de régisseurs seule, sans le joueur, à partir d'une sauvegarde de bot.
//   crew sauvegarde N [N...]   N : le nombre de régisseurs, + 100 par niveau au-dessus du premier (205 : cinq au niveau 3)
#include <map>
#include <string>
#include <vector>
#include <deque>
#include <functional>
#include <algorithm>
#include <sstream>
#define private public
#include "dungeon.h"
#undef private
#include <stdio.h>
#include <stdlib.h>
#include <fstream>
#include <sstream>
using namespace kv;
namespace kv { const char *tr (const char *f) { return f; } void sfx (const char *) {} }
int main (int n, char **a) {
	std::ifstream f (a[1]); std::stringstream s; s << f.rdbuf (); std::string sv = s.str ();
	for (int i = 2; i < n; i++) { int N = atoi (a[i]) % 100, lv = atoi (a[i]) / 100 + 1;
		int ent = 0, bad = 0, left = 0, gr = 0; float note = 0; int nn = 0; double busy = 0, tot = 0, ready = 0, rt = 0;
		for (int k = 0; k < 4; k++) { A.load (sv); A.r = Rng ((unsigned) k * 77 + 5); std::vector<Worker> o; for (auto &w : A.staff) if (w.trade != T_SETTER) o.push_back (w);
			A.staff.clear (); for (int j = 0; j < N; j++) { Worker w = A.cand[0]; w.trade = T_SETTER; w.level = lv; w.trait = TR_DISCREET; w.id = 9000 + j; w.slot = -1; w.b.model = "gob_a"; w.b.p = { 3.f * (float) j + 2, 9.5f }; A.staff.push_back (w); } for (auto &w : o) A.staff.push_back (w); A.rebuild ();
			for (int d = 0; d < 3; d++) { if (A.night) A.nextDay (); if (A.dil >= 0) A.answer (0); A.evPlan = 0; int was[NSLOT] = {};
				for (int q = 0; q < NSLOT; q++) was[q] = A.room[q].group;
				while (!A.night) { int dob[NSLOT]; for (int q = 0; q < NSLOT; q++) dob[q] = A.doable (q); A.tick (.05f); A.ev.clear ();
					for (int q = 0; q < NSLOT; q++) { if (A.room[q].def >= 0) { rt++; ready += !A.doable (q); } if (A.room[q].group > 0 && was[q] <= 0) ent++, bad += dob[q] > 0, left += dob[q]; was[q] = A.room[q].group; }
					for (auto &w : A.staff) if (w.trade == T_SETTER) tot++, busy += w.st > 0; }
				gr += A.hist.back ().groups, note += A.hist.back ().stars, nn += A.hist.back ().notes; } }
		printf ("étoile %d, %d salles, %d régisseurs niv %d : %3.0f %% des entrées dans une salle pas prête, occupés %2.0f %%, salles prêtes %2.0f %%, groupes/j %.1f, note %.2f\n", A.star, A.courseN (), N, lv, 100. * bad / std::max (1, ent), tot ? 100 * busy / tot : 0, 100 * ready / rt, gr / 12., note / (float) std::max (1, nn)); fflush (stdout); }
}
