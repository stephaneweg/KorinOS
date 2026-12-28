// test_core.cpp -- essais du cœur de simulation, portés de tests/test_core.gd du jeu Godot.
//   make test   (doit finir par « RESULTAT : SUCCES »)
#include <cstdio>
#include <set>
#include "core/combat.h"
#include "core/game.h"
#include "core/rivals.h"
#include "core/rules.h"
#include "core/save_io.h"
#include "core/sim.h"
#include "core/world_gen.h"

static int failures = 0;

static void check (bool cond, const std::string &msg)
{
	if (cond) printf ("  OK   %s\n", msg.c_str ());
	else
	{
		failures++;
		printf ("  FAIL %s\n", msg.c_str ());
	}
}

static Var setup (double t0)
{
	Var s = WorldGen::new_game (12345, t0);
	// les sections « joueur » testent ses mécaniques sans empires rivaux (testés à part)
	for (auto &pr : s ("planets").arr ())
	{
		Var p = pr;
		if (p ("kind").sref () == "empire")
		{
			p["kind"] = "free";
			p["empire_id"] = -1;
		}
	}
	s["empires"].clear ();
	s.erase ("empire_spawn_at");
	Var c = s ("colonies").at (0);
	Var metal_tile = D ();
	for (auto &t : c ("tiles").values ())
		if (t ("t").sref () == "metal" && t ("s").i () == 2) { metal_tile = t; break; }
	Var b = WorldGen::add_building (s, c, "metal_mine", metal_tile ("q").ii (), metal_tile ("r").ii (), 0);
	c["jobs"].append (D ({ { "id", Rules::new_id (s) }, { "kind", "build" }, { "q", metal_tile ("q").i () }, { "r", metal_tile ("r").i () },
		{ "building_id", b ("id").i () }, { "level", 1 }, { "start", t0 }, { "end", t0 + 15.0 }, { "cost", D () } }));
	return s;
}

int main ()
{
	Defs::load_consts ();
	I18n::set_language ("fr", false);
	double t0 = 1700000000.0;
	printf ("== Génération\n");
	Var s = setup (t0);
	Var c = s ("colonies").at (0);
	check (c ("tiles").size () == 169, fmt ("169 cases pour un rayon 7 (%d)", { c ("tiles").size () }));
	check (Rules::owned_count (c) == 19, fmt ("19 cases possédées au départ (%d)", { Rules::owned_count (c) }));
	Var r = Rules::colony_rates (s, c);
	printf ("  taux nets : %s énergie %g/%g cap %g\n", json_stringify (r ("net")).c_str (), r ("energy_prod").f (), r ("energy_use").f (), r ("cap").f ());
	check (r ("net") ("metal").f () > 0.0, "production de métal positive");

	printf ("== Galaxie agrandie, didacticiel, aléatoire\n");
	check (s ("planets").size () == WorldGen::PLANET_COUNT, fmt ("%d planètes (%d)", { WorldGen::PLANET_COUNT, s ("planets").size () }));
	check (s.has ("tutorial") && !s ("tutorial") ("done").b (), "didacticiel prêt dans une nouvelle partie");
	Var small = WorldGen::new_game (99, t0);
	{
		Array a = small ("planets").arr ();
		a.resize (20);
		small["planets"] = Var::array_of (std::move (a));
	}
	small.erase ("galaxy_layout");
	int added = WorldGen::extend_galaxy (small);
	check (added == WorldGen::PLANET_COUNT - 20 && small ("planets").size () == WorldGen::PLANET_COUNT, fmt ("ancienne galaxie complétée (+%d)", { added }));
	std::set<long> ids;
	bool inside = true;
	for (auto &p : small ("planets").arr ())
	{
		ids.insert (p ("id").i ());
		V2 pp = Rules::planet_pos (p);
		inside = inside && pp.x >= 0 && pp.y >= 0 && pp.x <= WorldGen::MAP_SIZE.x && pp.y <= WorldGen::MAP_SIZE.y;
	}
	check ((int) ids.size () == small ("planets").size () && inside, "identifiants uniques, planètes dans la carte");
	check (WorldGen::extend_galaxy (small) == 0, "extension sans effet une fois complète");
	check (WorldGen::spread_galaxy (small) && !WorldGen::spread_galaxy (small), "galaxie redisposée une seule fois");
	Var rs = D ({ { "seed", 5 }, { "rng_counter", 0 } });
	double sum = 0, prev = -1;
	int close = 0;
	for (int i = 0; i < 2000; i++)
	{
		double v = Rules::rand01 (rs);
		sum += v;
		if (std::fabs (v - prev) < 0.01) close++;
		prev = v;
	}
	check (std::fabs (sum / 2000.0 - 0.5) < 0.03 && close < 100, fmt ("tirages uniformes et décorrélés (moyenne %.3f, voisins proches %d)", { sum / 2000.0, close }));

	printf ("== Rattrapage hors-ligne : 1 grand pas == 360 petits pas\n");
	Var log = A ();
	Sim::advance (s, t0 + 3600.0, log);
	Var s2 = setup (t0);
	for (int i = 0; i < 360; i++)
	{
		Var l2 = A ();
		Sim::advance (s2, t0 + 10.0 * (i + 1), l2);
	}
	for (auto &res : Defs::RES.arr ())
	{
		double a = s ("colonies").at (0) ("resources") (res).f (), b = s2 ("colonies").at (0) ("resources") (res).f ();
		check (std::fabs (a - b) < 0.05, fmt ("%s : %.3f vs %.3f", { res, a, b }));
	}
	check (log.size () == 1, fmt ("1 événement (mine construite) : %s", { json_stringify (log) }));
	check (Rules::level_of (s ("colonies").at (0), "metal_mine") == 1, "mine niveau 1 après rattrapage");

	printf ("== Combat\n");
	{
		Var st = WorldGen::new_game (12345, t0);
		Var att = Combat::fleet_stacks (st, D ({ { "fighter", 30 }, { "corvette", 5 } }));
		Var def = Combat::pirate_stacks (1, WorldGen::pirate_garrison (1), 1);
		Var res = Combat::resolve (att, def);
		check (res ("winner").sref () == "attacker", fmt ("30 chasseurs + 5 corvettes battent un avant-poste niv. 1 (%s, %d rounds)", { res ("winner"), res ("rounds").i () }));
		check (res ("history").size () == res ("rounds").i () + 1, "historique des rounds");
	}

	printf ("== Empires rivaux\n");
	s = WorldGen::new_game (12345, t0);
	check (s ("empires").size () == Defs::EMPIRE_START_COUNT, fmt ("%d empires au départ", { s ("empires").size () }));
	long before = 0, after = 0;
	for (auto &e : s ("empires").arr ()) before += e ("eco").i () + e ("tech").i () + e ("defense").i ();
	Sim::advance (s, s ("last_update").f () + 24.0 * 3600.0, log);
	for (auto &e : s ("empires").arr ()) after += e ("eco").i () + e ("tech").i () + e ("defense").i ();
	check (after > before, fmt ("les empires investissent en 24 h (niveaux %d → %d)", { before, after }));
	Var ga = WorldGen::new_game (777, t0), gb = WorldGen::new_game (777, t0);
	{
		Var l = A ();
		Sim::advance (ga, t0 + 72.0 * 3600.0, l);
		for (int i = 0; i < 72 * 6; i++)
		{
			Var l2 = A ();
			Sim::advance (gb, t0 + 600.0 * (i + 1), l2);
		}
	}
	check (json_stringify (ga ("empires")) == json_stringify (gb ("empires")), "empires identiques en 1 grand pas et 432 petits pas (72 h)");
	check (ga ("news").size () == gb ("news").size (), fmt ("fil d'actualité identique (%d nouvelles)", { ga ("news").size () }));
	for (int i = 0; i < 5 && i < ga ("news").size (); i++) printf ("    %s\n", ga ("news").at (i) ("text").s ().c_str ());
	Var ally, foe;
	for (auto &e : s ("empires").arr ())
	{
		if (e ("personality").sref () == "defender") ally = e;
		else if (e ("personality").sref () == "conqueror") foe = e;
	}
	ally["relation"] = 80.0;
	check (Rivals::propose_alliance (s, ally, s ("last_update").f (), log), "alliance acceptée par un défenseur bien disposé");
	foe["relation"] = -50.0;
	check (!Rivals::propose_alliance (s, foe, s ("last_update").f (), log), "alliance refusée par un conquérant hostile");
	foe["fleet"] = D ();
	ally["fleet"] = D ({ { "battleship", 50 } });
	check (!Rivals::war_target (s, ally, s ("last_update").f ()).empty (), "un empire puissant trouve une cible de guerre");

	printf ("== Objectifs\n");
	{
		std::set<std::string> qids;
		bool ok = true;
		for (auto &q : Defs::QUESTS.arr ())
		{
			qids.insert (q ("id").s ());
			ok = ok && q.has ("cond") && q.has ("reward") && q.has ("text");
		}
		check (Defs::QUESTS.size () == 69 && (int) qids.size () == 69 && ok, fmt ("69 objectifs complets (%d)", { Defs::QUESTS.size () }));
	}

	printf ("== Sauvegarde JSON aller-retour\n");
	{
		Var st = WorldGen::new_game (4242, t0);
		Var l = A ();
		Sim::advance (st, t0 + 48 * 3600.0, l);
		std::string text = json_stringify (st);
		Var back = SaveIO::read_file_text (text);
		check (!back.empty (), "sauvegarde relue");
		check (json_stringify (back) == text, "sauvegarde identique après relecture");
	}

	printf ("== Empreinte de la génération (graine 42, à comparer au jeu Godot)\n");
	{
		Var st = WorldGen::new_game (42, t0);
		Var home = st ("planets").at (0);
		printf ("  monde natal : %s (%s), 2e planète : %s %s\n", home ("name").s ().c_str (), home ("biome").s ().c_str (),
			st ("planets").at (1) ("name").s ().c_str (), json_stringify (st ("planets").at (1) ("pos")).c_str ());
		std::string row;
		for (auto cell : Hex::ring ({ 0, 0 }, 3)) row += st ("colonies").at (0) ("tiles") (Hex::key (cell.x, cell.y).c_str ()) ("t").s ().substr (0, 2) + " ";
		printf ("  anneau 3 : %s\n", row.c_str ());
	}

	printf (failures == 0 ? "RESULTAT : SUCCES\n" : "RESULTAT : %d ECHEC(S)\n", failures);
	return failures == 0 ? 0 : 1;
}
