// game.cpp -- porté de scripts/core/game.gd (même ordre).
#include "core/game.h"
#include "core/combat.h"
#include "core/rivals.h"
#include "core/rules.h"
#include "core/save_io.h"
#include "core/sim.h"
#include "core/world_gen.h"
#include <algorithm>
#include <ctime>
#include <random>

Game G;

double mono_now ()
{
	struct timespec t;
	clock_gettime (CLOCK_MONOTONIC, &t);
	return (double) t.tv_sec + t.tv_nsec / 1e9;
}

// Outils de test (fenêtre F12) : coupés dans une version publiée par NOVA_NO_DEV_TOOLS.
bool Game::dev_tools ()
{
#ifdef NOVA_NO_DEV_TOOLS
	return false;
#else
	return true;
#endif
}

void Game::ready (int argc, char **argv)
{
	static bool defs_loaded = false;
	if (!defs_loaded)
	{
		Defs::load_consts ();
		defs_loaded = true;
	}
	for (int i = 1; i < argc; i++)
	{
		std::string a = argv[i];
		if (a == "--") continue;
		size_t e = a.find ('=');
		if (e == std::string::npos) args[a] = "1";
		else args[a.substr (0, e)] = a.substr (e + 1);
	}
	// langue de l'interface (mémorisée, anglais par défaut) ; lang=xx l'impose sans la mémoriser
	I18n::load_saved ();
	if (has_arg ("lang")) I18n::set_language (arg ("lang"), false);
	if (has_arg ("profile")) SaveIO::path = user_dir () + "/savegame_" + arg ("profile") + ".json";
	if (has_arg ("gallery"))
	{
		persist = false;
		state = WorldGen::new_game (1, unix_now ());
		return;
	}
	if (has_arg ("fresh")) SaveIO::delete_save ();
	Var loaded = SaveIO::load_state ();
	if (loaded.empty ()) new_game ();
	else
	{
		state = loaded;
		// sauvegarde abîmée : la copie de secours la plus récente a été chargée
		if (!SaveIO::restored_from.empty ())
			notify.emit (fmt (tr ("Sauvegarde endommagée : partie restaurée depuis la copie du %s."), { SaveIO::restored_from }), "error");
		// sauvegardes antérieures aux empires rivaux : ils sont créés à la date de la sauvegarde
		if (!state.has ("empires")) Rivals::setup (state, state ("last_update").f ());
		// galaxie agrandie : planètes ajoutées dans la nouvelle partie de la carte
		WorldGen::extend_galaxy (state);
		// monde natal au centre, planètes dispersées tout autour
		WorldGen::spread_galaxy (state);
		// sauvegardes d'avant les découvertes de planètes
		if (!state.has ("planet_discovery_at")) Sim::schedule_discovery (state, state ("last_update").f ());
		// partie commencée avant le didacticiel : considéré comme vu (Menu › Revoir le didacticiel)
		if (!state.has ("tutorial")) state["tutorial"] = D ({ { "step", 0 }, { "done", true }, { "tips", A ({ "*" }) } });
		pending_summary = catch_up (state ("last_update").f (), now ());
	}
	save ();
}

void Game::quit () { save (); }

double Game::now () const { return unix_now () + state.get ("clock_offset", 0.0).f (); }

void Game::save ()
{
	if (persist && !state.empty ())
	{
		SaveIO::save_state (state);
		last_save_time = mono_now ();
	}
}

void Game::new_game ()
{
	int64_t seed_value;
	if (has_arg ("seed")) seed_value = atoll (arg ("seed").c_str ());
	else
	{
		std::random_device rd;
		seed_value = (int64_t) (uint32_t) rd ();
	}
	state = WorldGen::new_game (seed_value, unix_now ());
	pending_summary = D ();
}

void Game::process (double delta)
{
	acc += delta;
	if (acc < TICK) return;
	acc = 0.0;
	advance_live ();
	save_acc += TICK;
	if (save_acc >= AUTOSAVE)
	{
		save_acc = 0.0;
		save ();
	}
}

void Game::advance_live ()
{
	Var log = A ();
	Var ch = Sim::advance (state, now (), log);
	for (auto &e : log.arr ())
	{
		notify.emit (e ("text").s (), e ("kind").s ());
		std::string ev = e.get ("event", "").s ();
		if (ev == "fleet_return") fleet_returned.emit (e ("colony").i (), e ("ships"));
		else if (ev == "raid") raid_happened.emit (e ("colony").i (), e ("battle"));
	}
	emit_changed (ch);
	tick.emit ();
}

void Game::emit_changed (const Var &ch)
{
	for (auto &p : ch.dct ().items)
	{
		if (p.first.i () < 0) global_changed.emit ();
		else colony_changed.emit (p.first.i ());
	}
}

// Rattrapage : simule de t0 à t1 et produit un résumé (ressources gagnées, événements).
Var Game::catch_up (double t0, double t1)
{
	Var before = D ();
	for (auto &c : state ("colonies").arr ()) before[Var (c ("id").i ())] = c ("resources").duplicate ();
	Sim::check_raid_schedule (state, t0);
	Var log = A ();
	Sim::advance (state, t1, log);
	Var gains = A ();
	for (auto &c : state ("colonies").arr ())
	{
		Var prev = before.get (Var (c ("id").i ()), D ());
		Var delta = D ();
		for (auto &res : Defs::RES.arr ()) delta[res] = c ("resources").get (res, 0.0).f () - prev.get (res, 0.0).f ();
		gains.append (D ({ { "name", c ("name") }, { "delta", delta } }));
	}
	if (t1 - t0 < 60.0) return D ();
	return D ({ { "away", t1 - t0 }, { "log", log }, { "gains", gains } });
}

// ================================================================ Accès

Var Game::colony () const { return Rules::current_colony (state); }
Var Game::rates () const { return Rules::colony_rates (state, colony ()); }

void Game::switch_colony (long id)
{
	if (Rules::colony_by_id (state, id).empty ()) return;
	state["current_colony"] = id;
	colony_switched.emit ();
}

std::string Game::fail (const std::string &msg)
{
	notify.emit (msg, "error");
	return msg;
}

void Game::changed (const Var &c)
{
	colony_changed.emit (c ("id").i ());
	tick.emit ();
}

Var Game::add_job (Var &c, const std::string &kind, int q, int r, long building_id, long level, double duration, const Var &cost)
{
	double t = now ();
	Var job = D ({ { "id", Rules::new_id (state) }, { "kind", kind }, { "q", q }, { "r", r }, { "building_id", building_id },
		{ "level", level }, { "start", t }, { "end", t + duration }, { "cost", cost } });
	c["jobs"].append (job);
	return job;
}

static std::string terrain_names (const Var &d)
{
	std::vector<std::string> names;
	for (auto &t : d ("terrain").arr ()) names.push_back (tr (Defs::TERRAIN (t) ("name")));
	return join (names, " / ");
}

// ================================================================ Bâtiments

std::string Game::check_build (const std::string &type, int q, int r)
{
	Var c = colony ();
	const Var &d = Defs::BUILDINGS (type.c_str ());
	if (!d.get ("buildable", true).b ()) return tr ("Ce bâtiment ne peut pas être construit.");
	Var tile = Rules::tile_at (c, q, r);
	if (tile.empty ()) return tr ("Hors de la carte.");
	if (tile ("s").i () != 2) return tr ("Case hors du territoire : explorez-la d'abord.");
	if (tile ("b").i () >= 0) return tr ("Case déjà occupée.");
	if (!Rules::job_on_tile (c, q, r).empty ()) return tr ("Travaux en cours sur cette case.");
	if (!d ("terrain").has (tile ("t"))) return fmt (tr ("Terrain incompatible : %s requis."), { terrain_names (d) });
	if (!Rules::requirements_met (state, c, d ("requires"))) return tr ("Prérequis manquants (voir Dépendances).");
	if ((long) Rules::buildings_of (c, type).size () >= Rules::max_count (c, type))
		return fmt (tr ("Limite de %d atteinte : améliorez le QG."), { Rules::max_count (c, type) });
	if (Rules::busy_builders (c) >= Rules::builder_slots (state)) return tr ("Tous les constructeurs sont occupés.");
	Var cost = Rules::building_cost (type, 1);
	if (!Rules::can_afford (c, cost)) return Rules::missing_text (c, cost);
	return "";
}

std::string Game::build (const std::string &type, int q, int r)
{
	std::string err = check_build (type, q, r);
	if (!err.empty ()) return fail (err);
	Var c = colony ();
	Var cost = Rules::building_cost (type, 1);
	Rules::pay (c, cost);
	Var b = WorldGen::add_building (state, c, type, q, r, 0);
	add_job (c, "build", q, r, b ("id").i (), 1, Rules::building_time (state, type, 1), cost);
	changed (c);
	return "";
}

std::string Game::check_upgrade (long bid)
{
	Var c = colony ();
	Var b = Rules::building (c, bid);
	if (b.empty ()) return tr ("Bâtiment introuvable.");
	if (!Rules::job_for_building (c, bid).empty ()) return tr ("Travaux déjà en cours.");
	std::string type = b ("type").s ();
	const Var &d = Defs::BUILDINGS (type.c_str ());
	if (b ("level").i () >= d ("max_level").i ()) return tr ("Niveau maximum atteint.");
	if (b ("level").i () >= Rules::allowed_level (c, type)) return fmt (tr ("Améliorez le QG pour dépasser le niveau %d."), { Rules::allowed_level (c, type) });
	long next_size = Rules::footprint_size (type, b ("level").i () + 1);
	if (next_size > b.get ("size", 1).i () && Rules::find_footprint_dir (c, b ("q").ii (), b ("r").ii (), (int) next_size, bid, b.get ("dir", 0).ii ()) < 0)
		return fmt (tr ("Pas assez de place : au niveau %d, ce bâtiment occupe %d cases (voisines libres, plates et dans le territoire). Déplacez-le ou libérez une case voisine."), { b ("level").i () + 1, next_size });
	if (Rules::busy_builders (c) >= Rules::builder_slots (state)) return tr ("Tous les constructeurs sont occupés.");
	Var cost = Rules::building_cost (type, b ("level").i () + 1);
	if (!Rules::can_afford (c, cost)) return Rules::missing_text (c, cost);
	return "";
}

std::string Game::upgrade (long bid)
{
	std::string err = check_upgrade (bid);
	if (!err.empty ()) return fail (err);
	Var c = colony ();
	Var b = Rules::building (c, bid);
	std::string type = b ("type").s ();
	long lvl = b ("level").i () + 1;
	Var cost = Rules::building_cost (type, lvl);
	Rules::pay (c, cost);
	// palier plus grand : les cases voisines sont réservées dès le début des travaux
	long size = Rules::footprint_size (type, lvl);
	if (size > b.get ("size", 1).i ())
	{
		int dir = Rules::find_footprint_dir (c, b ("q").ii (), b ("r").ii (), (int) size, bid, b.get ("dir", 0).ii ());
		Rules::place_building (c, b, b ("q").ii (), b ("r").ii (), dir, (int) size);
	}
	add_job (c, "upgrade", b ("q").ii (), b ("r").ii (), bid, lvl, Rules::building_time (state, type, lvl), cost);
	changed (c);
	return "";
}

std::string Game::demolish (long bid)
{
	Var c = colony ();
	Var b = Rules::building (c, bid);
	if (b.empty ()) return fail (tr ("Bâtiment introuvable."));
	if (b ("type").sref () == "hq") return fail (tr ("Le centre de commandement ne peut pas être démonté."));
	if (!Rules::job_for_building (c, bid).empty ()) return fail (tr ("Travaux déjà en cours."));
	if (Rules::busy_builders (c) >= Rules::builder_slots (state)) return fail (tr ("Tous les constructeurs sont occupés."));
	add_job (c, "demolish", b ("q").ii (), b ("r").ii (), bid, b ("level").i (), Rules::building_time (state, b ("type").s (), maxi (1, b ("level").i ())) * 0.5, D ());
	changed (c);
	return "";
}

Var Game::repair_cost (const Var &b) { return Rules::multiply (Rules::building_cost (b ("type").s (), maxi (1, b ("level").i ())), 0.3); }

std::string Game::repair (long bid)
{
	Var c = colony ();
	Var b = Rules::building (c, bid);
	if (b.empty () || !b.get ("damaged", false).b ()) return fail (tr ("Ce bâtiment n'est pas endommagé."));
	if (!Rules::job_for_building (c, bid).empty ()) return fail (tr ("Travaux déjà en cours."));
	if (Rules::busy_builders (c) >= Rules::builder_slots (state)) return fail (tr ("Tous les constructeurs sont occupés."));
	Var cost = repair_cost (b);
	if (!Rules::can_afford (c, cost)) return fail (Rules::missing_text (c, cost));
	Rules::pay (c, cost);
	add_job (c, "repair", b ("q").ii (), b ("r").ii (), bid, b ("level").i (), Rules::building_time (state, b ("type").s (), maxi (1, b ("level").i ())) * 0.25, cost);
	changed (c);
	return "";
}

// ================================================================ Déplacement de bâtiments

Var Game::move_cost (long bid)
{
	Var b = Rules::building (colony (), bid);
	if (b.empty ()) return D ();
	return Rules::multiply (Rules::building_cost (b ("type").s (), maxi (1, b ("level").i ())), Defs::MOVE_COST_FACTOR);
}

double Game::move_time (long bid)
{
	Var b = Rules::building (colony (), bid);
	if (b.empty ()) return 0.0;
	return Rules::building_time (state, b ("type").s (), maxi (1, b ("level").i ())) * Defs::MOVE_TIME_FACTOR;
}

int Game::move_dir (long bid, int q, int r)
{
	Var c = colony ();
	Var b = Rules::building (c, bid);
	if (b.empty ()) return 0;
	return (int) maxi (0, Rules::find_footprint_dir (c, q, r, b.get ("size", 1).ii (), bid, b.get ("dir", 0).ii ()));
}

std::string Game::check_move (long bid, int q, int r)
{
	Var c = colony ();
	Var b = Rules::building (c, bid);
	if (b.empty ()) return tr ("Bâtiment introuvable.");
	if (!Rules::job_for_building (c, bid).empty ()) return tr ("Travaux déjà en cours sur ce bâtiment.");
	if (q == b ("q").i () && r == b ("r").i ()) return tr ("Le bâtiment est déjà ici.");
	Var tile = Rules::tile_at (c, q, r);
	if (tile.empty ()) return tr ("Hors de la carte.");
	if (tile ("s").i () != 2) return tr ("Case hors du territoire : explorez-la d'abord.");
	if (tile ("b").i () >= 0 && tile ("b").i () != bid) return tr ("Case déjà occupée.");
	if (!Rules::job_on_tile (c, q, r).empty ()) return tr ("Travaux en cours sur cette case.");
	const Var &d = Defs::BUILDINGS (b ("type"));
	if (!d ("terrain").has (tile ("t"))) return fmt (tr ("Terrain incompatible : %s requis."), { terrain_names (d) });
	int size = b.get ("size", 1).ii ();
	if (Rules::find_footprint_dir (c, q, r, size, bid, b.get ("dir", 0).ii ()) < 0)
		return fmt (tr ("Pas assez de place ici : ce bâtiment occupe %d cases (voisines libres, plates et dans le territoire)."), { size });
	if (Rules::busy_builders (c) >= Rules::builder_slots (state)) return tr ("Tous les constructeurs sont occupés.");
	Var cost = move_cost (bid);
	if (!Rules::can_afford (c, cost)) return Rules::missing_text (c, cost);
	return "";
}

std::string Game::move_building (long bid, int q, int r)
{
	std::string err = check_move (bid, q, r);
	if (!err.empty ()) return fail (err);
	Var c = colony ();
	Var b = Rules::building (c, bid);
	Var cost = move_cost (bid);
	double duration = move_time (bid);
	Var from = D ({ { "from_q", b ("q").i () }, { "from_r", b ("r").i () }, { "from_dir", b.get ("dir", 0).i () } });
	int size = b.get ("size", 1).ii ();
	int dir = Rules::find_footprint_dir (c, q, r, size, bid, b.get ("dir", 0).ii ());
	Rules::pay (c, cost);
	Rules::place_building (c, b, q, r, dir, size);
	Var job = add_job (c, "move", q, r, bid, b ("level").i (), duration, cost);
	job.merge (from);
	changed (c);
	return "";
}

std::string Game::cancel_job (long job_id)
{
	Var c = colony ();
	for (auto &jr : c ("jobs").values ())
	{
		Var j = jr;
		if (j ("id").i () != job_id) continue;
		Rules::add_resources (c, j ("cost"));
		c["jobs"].erase_ref (j);
		Var jb = Rules::building (c, j.get ("building_id", -1).i ());
		const std::string &kind = j ("kind").sref ();
		if (kind == "build")
		{
			if (!jb.empty ())
			{
				c["buildings"].erase (Var (std::to_string (jb ("id").i ())));
				Rules::release_cells (c, jb ("id").i ());
			}
		}
		else if (kind == "upgrade" && !jb.empty ())
		{
			// rend les cases réservées pour le palier suivant
			long keep = mini (jb.get ("size", 1).i (), Rules::footprint_size (jb ("type").s (), maxi (1, jb ("level").i ())));
			Rules::place_building (c, jb, jb ("q").ii (), jb ("r").ii (), jb.get ("dir", 0).ii (), (int) keep);
		}
		else if (kind == "move" && !jb.empty () && j.has ("from_q"))
		{
			// retour à l'emplacement d'origine s'il est encore libre (sinon le bâtiment reste où il est)
			int fq = j ("from_q").ii (), fr = j ("from_r").ii ();
			Var ft = Rules::tile_at (c, fq, fr);
			int fsize = jb.get ("size", 1).ii ();
			if (!ft.empty () && (ft ("b").i () < 0 || ft ("b").i () == jb ("id").i ()) && Rules::footprint_free (c, fq, fr, j ("from_dir").ii (), fsize, jb ("id").i ()))
				Rules::place_building (c, jb, fq, fr, j ("from_dir").ii (), fsize);
		}
		notify.emit (tr ("Travaux annulés, ressources remboursées."), "info");
		changed (c);
		return "";
	}
	return fail (tr ("Travaux introuvables."));
}

// Puissance d'une installation (0 à 100 %, par pas de 10) : production, énergie et colons au prorata.
std::string Game::set_power (long bid, long percent)
{
	Var c = colony ();
	Var b = Rules::building (c, bid);
	if (b.empty ()) return fail (tr ("Bâtiment introuvable."));
	b["power"] = clampi ((long) std::round (percent / 10.0) * 10, 0, 100);
	changed (c);
	return "";
}

// ================================================================ Terrain

std::string Game::check_explore (int q, int r)
{
	Var c = colony ();
	if (!Rules::is_explorable (c, q, r)) return tr ("Case non adjacente au territoire.");
	if (!Rules::job_on_tile (c, q, r).empty ()) return tr ("Exploration déjà en cours.");
	if (Rules::busy_drones (c) >= Rules::drone_slots (c)) return tr ("Aucun drone sonde disponible (améliorez la station de drones).");
	Var cost = Rules::explore_cost (q, r);
	if (!Rules::can_afford (c, cost)) return Rules::missing_text (c, cost);
	return "";
}

std::string Game::explore (int q, int r)
{
	std::string err = check_explore (q, r);
	if (!err.empty ()) return fail (err);
	Var c = colony ();
	Var cost = Rules::explore_cost (q, r);
	Rules::pay (c, cost);
	add_job (c, "explore", q, r, -1, 0, Rules::explore_time (state, q, r), cost);
	changed (c);
	return "";
}

std::string Game::check_tile_work (const Var &c, const Var &tile)
{
	if (tile.empty () || tile ("s").i () != 2) return tr ("Case hors du territoire.");
	if (tile ("b").i () >= 0) return tr ("Case occupée par un bâtiment.");
	if (!Rules::job_on_tile (c, tile ("q").ii (), tile ("r").ii ()).empty ()) return tr ("Travaux déjà en cours.");
	if (Rules::busy_builders (c) >= Rules::builder_slots (state)) return tr ("Tous les constructeurs sont occupés.");
	return "";
}

std::string Game::check_clear (int q, int r)
{
	Var c = colony ();
	Var tile = Rules::tile_at (c, q, r);
	std::string err = check_tile_work (c, tile);
	if (!err.empty ()) return err;
	if (tile ("t").sref () != "rock" && tile ("t").sref () != "ruins") return tr ("Rien à déblayer.");
	Var cost = Rules::clear_cost (tile);
	if (!Rules::can_afford (c, cost)) return Rules::missing_text (c, cost);
	return "";
}

std::string Game::clear_tile (int q, int r)
{
	std::string err = check_clear (q, r);
	if (!err.empty ()) return fail (err);
	Var c = colony ();
	Var tile = Rules::tile_at (c, q, r);
	Var cost = Rules::clear_cost (tile);
	Rules::pay (c, cost);
	add_job (c, "clear", q, r, -1, 0, Rules::clear_time (state, tile), cost);
	changed (c);
	return "";
}

std::string Game::check_terraform (int q, int r)
{
	Var c = colony ();
	if (Rules::research_level (state, "terraforming") < 1) return tr ("Recherche Terraformation requise.");
	Var tile = Rules::tile_at (c, q, r);
	std::string err = check_tile_work (c, tile);
	if (!err.empty ()) return err;
	if (tile ("t").sref () != "rock" && tile ("t").sref () != "plain") return tr ("Seuls rochers et plaines peuvent être terraformés.");
	Var cost = Rules::terraform_cost (tile);
	if (!Rules::can_afford (c, cost)) return Rules::missing_text (c, cost);
	return "";
}

std::string Game::terraform (int q, int r)
{
	std::string err = check_terraform (q, r);
	if (!err.empty ()) return fail (err);
	Var c = colony ();
	Var tile = Rules::tile_at (c, q, r);
	Var cost = Rules::terraform_cost (tile);
	Rules::pay (c, cost);
	add_job (c, "terraform", q, r, -1, 0, Rules::terraform_time (state, tile), cost);
	changed (c);
	return "";
}

// ================================================================ Recherche

std::string Game::check_research (const std::string &id)
{
	if (!state ("research_job").empty ()) return tr ("Une recherche est déjà en cours.");
	Var c = colony ();
	const Var &d = Defs::RESEARCH (id.c_str ());
	long lvl = Rules::research_level (state, id) + 1;
	if (lvl > d ("max_level").i ()) return tr ("Niveau maximum atteint.");
	if (!Rules::requirements_met (state, c, d ("requires"))) return tr ("Prérequis manquants.");
	Var cost = Rules::research_cost (id, lvl);
	if (!Rules::can_afford (c, cost)) return Rules::missing_text (c, cost);
	return "";
}

std::string Game::research (const std::string &id)
{
	std::string err = check_research (id);
	if (!err.empty ()) return fail (err);
	Var c = colony ();
	long lvl = Rules::research_level (state, id) + 1;
	Var cost = Rules::research_cost (id, lvl);
	Rules::pay (c, cost);
	double t = now ();
	state["research_job"] = D ({ { "id", id }, { "level", lvl }, { "start", t }, { "end", t + Rules::research_time (state, id, lvl) }, { "colony_id", c ("id").i () }, { "cost", cost } });
	global_changed.emit ();
	tick.emit ();
	return "";
}

std::string Game::cancel_research ()
{
	if (state ("research_job").empty ()) return "";
	Var c = Rules::colony_by_id (state, state ("research_job") ("colony_id").i ());
	if (c.empty ()) c = colony ();
	Rules::add_resources (c, state ("research_job") ("cost"));
	state["research_job"] = D ();
	global_changed.emit ();
	tick.emit ();
	return "";
}

// ================================================================ Chantier

long Game::max_ships_affordable (const std::string &type)
{
	Var c = colony ();
	long best = 9999;
	for (auto &p : Defs::SHIPS (type.c_str ()) ("cost").dct ().items)
		if (p.second.f () > 0.0) best = mini (best, (long) std::floor (c ("resources").get (p.first, 0.0).f () / p.second.f ()));
	return best;
}

std::string Game::check_ships (const std::string &type, long n)
{
	Var c = colony ();
	if (Rules::level_of (c, "shipyard") < 1) return tr ("Chantier spatial requis.");
	if (n <= 0) return tr ("Quantité invalide.");
	if (!Rules::requirements_met (state, c, Defs::SHIPS (type.c_str ()) ("requires"))) return tr ("Prérequis manquants.");
	Var cost = Rules::ship_cost (type, n);
	if (!Rules::can_afford (c, cost)) return Rules::missing_text (c, cost);
	return "";
}

std::string Game::build_ships (const std::string &type, long n)
{
	std::string err = check_ships (type, n);
	if (!err.empty ()) return fail (err);
	Var c = colony ();
	Rules::pay (c, Rules::ship_cost (type, n));
	double unit = Rules::ship_time (state, c, type);
	Var item = D ({ { "id", Rules::new_id (state) }, { "type", type }, { "count", n }, { "remaining", n }, { "unit_time", unit }, { "next_at", 0.0 } });
	if (c ("ship_queue").empty ()) item["next_at"] = now () + unit;
	c["ship_queue"].append (item);
	changed (c);
	return "";
}

// ================================================================ Flottes

Var Game::fleet_preview (long target_id, const Var &ships)
{
	Var c = colony ();
	Var origin = Rules::colony_planet (state, c);
	Var target = Rules::planet_by_id (state, target_id);
	if (origin.empty () || target.empty ()) return D ();
	double dist = Rules::planet_distance (origin, target);
	return D ({
		{ "distance", dist },
		{ "duration", Rules::ships_total (ships) > 0 ? Rules::travel_time (state, dist, ships) : 0.0 },
		{ "fuel", Rules::fuel_cost (dist, ships) },
		{ "capacity", Rules::cargo_capacity (state, ships) },
	});
}

std::string Game::check_fleet (const std::string &mission, long target_id, const Var &ships, const Var &cargo)
{
	Var c = colony ();
	Var origin = Rules::colony_planet (state, c);
	Var target = Rules::planet_by_id (state, target_id);
	if (target.empty () || target ("id").i () == origin ("id").i ()) return tr ("Cible invalide.");
	if (Rules::ships_total (ships) <= 0) return tr ("Sélectionnez au moins un vaisseau.");
	for (auto &p : ships.dct ().items)
	{
		if (p.second.i () > c ("ships").get (p.first, 0).i ()) return fmt (tr ("Pas assez de %s."), { tr (Defs::SHIPS (p.first) ("name")) });
		if (Defs::SHIPS (p.first) ("speed").f () <= 0.0) return fmt (tr ("%s : reste en orbite de sa colonie."), { tr (Defs::SHIPS (p.first) ("name")) });
	}
	const std::string &kind = target ("kind").sref ();
	if (mission == "attack")
	{
		if (kind == "empire")
		{
			if (Rivals::of_planet (state, target).get ("allied", false).b ()) return tr ("Vous êtes allié à cet empire : rompez d'abord l'alliance.");
		}
		else if (kind != "pirate") return tr ("Seuls les avant-postes pirates et les empires peuvent être attaqués.");
	}
	else if (mission == "spy")
	{
		if (ships.get ("probe", 0).i () <= 0) return tr ("Au moins une sonde espion est requise.");
	}
	else if (mission == "colonize")
	{
		if (ships.get ("colony", 0).i () <= 0) return tr ("Un vaisseau colonial est requis.");
		if (target ("colony_id").i () >= 0) return tr ("Planète déjà colonisée.");
		if (kind == "empire" && (Rivals::is_home (state, target) || target ("regen_at").f () <= now ()))
			return tr ("Colonie d'empire défendue : remportez d'abord un combat (le monde natal est imprenable).");
		if (state ("colonies").size () >= Rules::max_colonies (state)) return tr ("Recherchez l'Astrophysique pour fonder une nouvelle colonie.");
	}
	else if (mission == "transport" || mission == "deploy")
	{
		if (target ("colony_id").i () < 0) return tr ("La cible doit être une de vos colonies.");
	}
	else if (mission == "recycle")
	{
		if (ships.get ("recycler", 0).i () <= 0) return tr ("Au moins un recycleur est requis.");
		if (Rules::debris_total (target) <= 0.0) return tr ("Aucun champ de débris sur cette planète.");
	}
	double total = 0.0;
	for (auto &p : cargo.dct ().items) total += p.second.f ();
	Var pv = fleet_preview (target_id, ships);
	if (total > pv ("capacity").f () + 0.5) return tr ("Cargaison supérieure à la capacité des soutes.");
	Var need = cargo.duplicate ();
	if (!need.is_dict ()) need = D ();
	need["hydrogen"] = need.get ("hydrogen", 0.0).f () + pv ("fuel").f ();
	if (!Rules::can_afford (c, need)) return Rules::missing_text (c, need);
	return "";
}

std::string Game::send_fleet (const std::string &mission, long target_id, const Var &ships, const Var &cargo)
{
	Var clean = D ();
	for (auto &p : ships.dct ().items)
		if (p.second.i () > 0) clean[p.first] = p.second.i ();
	std::string err = check_fleet (mission, target_id, clean, cargo);
	if (!err.empty ()) return fail (err);
	Var c = colony ();
	Var pv = fleet_preview (target_id, clean);
	Var need = cargo.duplicate ();
	if (!need.is_dict ()) need = D ();
	need["hydrogen"] = need.get ("hydrogen", 0.0).f () + pv ("fuel").f ();
	Rules::pay (c, need);
	Var cs = c ("ships");
	for (auto &p : clean.dct ().items)
	{
		cs[p.first] = cs (p.first).i () - p.second.i ();
		if (cs (p.first).i () <= 0) cs.erase (p.first);
	}
	double t = now ();
	Var cg = cargo.duplicate ();
	if (!cg.is_dict ()) cg = D ();
	state["fleets"].append (D ({
		{ "id", Rules::new_id (state) }, { "mission", mission }, { "origin_colony", c ("id").i () },
		{ "origin_planet", c ("planet_id").i () }, { "target_planet", target_id },
		{ "ships", clean }, { "cargo", cg }, { "depart_at", t },
		{ "arrive_at", t + pv ("duration").f () }, { "return_at", 0.0 }, { "phase", "out" },
	}));
	fleet_launched.emit (c ("id").i (), clean);
	notify.emit (fmt (tr ("Flotte envoyée : %s (%s)"), { tr (Defs::MISSIONS (mission.c_str ()) ("name")), Fmt::dur (pv ("duration").f ()) }), "fleet");
	global_changed.emit ();
	changed (c);
	return "";
}

std::string Game::recall_fleet (long fleet_id)
{
	for (auto &fr : state ("fleets").arr ())
	{
		Var f = fr;
		if (f ("id").i () == fleet_id && f ("phase").sref () == "out" && f.get ("owner", -1).i () < 0)
		{
			double t = now ();
			f["phase"] = "back";
			f["turn_at"] = t;
			f["turn_frac"] = clampf ((t - f ("depart_at").f ()) / maxf (0.001, f ("arrive_at").f () - f ("depart_at").f ()), 0.0, 1.0);
			f["return_at"] = t + (t - f ("depart_at").f ());
			global_changed.emit ();
			return "";
		}
	}
	return fail (tr ("Flotte impossible à rappeler."));
}

// ================================================================ Diplomatie

void Game::emit_log (const Var &log)
{
	for (auto &e : log.arr ()) notify.emit (e ("text").s (), e ("kind").s ());
	global_changed.emit ();
	tick.emit ();
}

std::string Game::propose_alliance (long empire_id)
{
	Var e = Rivals::by_id (state, empire_id);
	if (e.empty ()) return fail (tr ("Empire introuvable."));
	std::string err = Rivals::check_proposal (e, now ());
	if (!err.empty ()) return fail (err);
	Var log = A ();
	Rivals::propose_alliance (state, e, now (), log);
	emit_log (log);
	return "";
}

std::string Game::break_alliance (long empire_id)
{
	Var e = Rivals::by_id (state, empire_id);
	if (e.empty () || !e ("allied").b ()) return fail (tr ("Aucune alliance à rompre."));
	Var log = A ();
	Rivals::break_alliance (state, e, now (), log);
	emit_log (log);
	return "";
}

// ================================================================ Objectifs

std::pair<long, long> Game::quest_progress (const Var &q)
{
	const Var &cond = q ("cond");
	const std::string &type = cond ("type").sref ();
	if (type == "building") return { Rules::best_level (state, cond ("id").s ()), cond ("level").i () };
	if (type == "research") return { Rules::research_level (state, cond ("id").s ()), cond ("level").i () };
	if (type == "explored" || type == "ships_built" || type == "spied" || type == "victories")
		return { state ("stats").get (type, 0).i (), cond ("count").i () };
	if (type == "stat") return { state ("stats").get (cond ("id"), 0).i (), cond ("count").i () };
	if (type == "colonies") return { (long) state ("colonies").size (), cond ("count").i () };
	if (type == "ships") return { Rules::owned_ships (state, cond ("id").s ()), cond ("count").i () };
	if (type == "research_total")
	{
		long total = 0;
		for (auto &p : state ("research").dct ().items) total += p.second.i ();
		return { total, cond ("count").i () };
	}
	if (type == "energy")
	{
		double best = 0.0;
		for (auto &c : state ("colonies").arr ()) best = maxf (best, Rules::colony_rates (state, c) ("energy_prod").f ());
		return { (long) std::floor (best), cond ("count").i () };
	}
	if (type == "alliances")
	{
		long allies = 0;
		for (auto &e : state ("empires").arr ())
			if (e.get ("allied", false).b ()) allies++;
		return { allies, cond ("count").i () };
	}
	if (type == "rank")
	{
		Var rows = Rivals::ranking (state);
		for (int i = 0; i < rows.size (); i++)
			if (rows.at (i) ("empire_id").i () == -1) return { i + 1, cond ("count").i () };
	}
	return { 0, 1 };
}

bool Game::quest_done (const Var &q)
{
	auto p = quest_progress (q);
	if (q ("cond") ("type").sref () == "rank") return p.first <= p.second;
	return p.first >= p.second;
}

Array Game::active_quests (int limit)
{
	Array out;
	for (auto &q : Defs::QUESTS.arr ())
	{
		if (state ("quests_claimed").has (q ("id"))) continue;
		out.push_back (q);
		if ((int) out.size () >= limit) break;
	}
	return out;
}

std::string Game::claim_quest (const std::string &id)
{
	for (auto &q : Defs::QUESTS.arr ())
		if (q ("id").sref () == id && !state ("quests_claimed").has (Var (id)) && quest_done (q))
		{
			state["quests_claimed"].append (id);
			Var c = colony ();
			Rules::add_resources (c, q ("reward"));
			notify.emit (fmt (tr ("Objectif accompli : %s"), { Fmt::cost (q ("reward")) }), "quest");
			tick.emit ();
			return "";
		}
	return fail (tr ("Objectif non terminé."));
}

void Game::mark_reports_read ()
{
	for (auto &r : state ("reports").arr ()) const_cast<Var &> (r)["read"] = true;
}

long Game::unread_reports ()
{
	long n = 0;
	for (auto &r : state ("reports").arr ())
		if (!r ("read").b ()) n++;
	return n;
}

// ================================================================ Outils de test

void Game::debug_skip (double seconds)
{
	double t0 = now ();
	state["clock_offset"] = state ("clock_offset").f () + seconds;
	Var summary = catch_up (t0, now ());
	for (auto &c : state ("colonies").arr ()) colony_changed.emit (c ("id").i ());
	global_changed.emit ();
	tick.emit ();
	if (!summary.empty ()) offline_report.emit (summary);
}

void Game::set_raids (bool enabled)
{
	state["settings"]["raids"] = enabled;
	if (enabled) Sim::check_raid_schedule (state, now ());
	else state["raid"]["next_at"] = -1.0;
	global_changed.emit ();
}

Var Game::debug_doom_battle ()
{
	Var origin = Rules::colony_planet (state, colony ());
	Var target = D ();
	for (auto &p : state ("planets").arr ())
		if (p ("kind").sref () == "pirate" && (target.empty () || origin.empty () || Rules::planet_distance (origin, p) < Rules::planet_distance (origin, target))) target = p;
	long level = maxi (6, target.get ("level", 6).i ());
	Var att = Combat::fleet_stacks (state, D ({ { "deathstar", 1 }, { "reaper", 2 }, { "cruiser", 4 }, { "fighter", 10 } }));
	Var def = Combat::pirate_stacks (level, WorldGen::pirate_garrison (level), level);
	Var battle = Combat::record (Combat::resolve (att, def), "player", "pirate", target.get ("name", "Selion IV").s ());
	battle["superlaser"] = true;
	return battle;
}

void Game::debug_raid_soon ()
{
	state["settings"]["raids"] = true;
	state["raid"]["next_at"] = now () + 15.0;
	state["raid"]["colony_id"] = colony () ("id").i ();
	notify.emit (tr ("Raid pirate imminent (15 s) !"), "raid");
}

void Game::debug_resources ()
{
	Var c = colony ();
	Rules::add_resources (c, D ({ { "metal", 50000 }, { "crystal", 50000 }, { "hydrogen", 20000 }, { "biomass", 20000 } }));
	tick.emit ();
}

void Game::debug_finish_all ()
{
	double t = now ();
	for (auto &cr : state ("colonies").arr ())
	{
		Var c = cr;
		for (auto &j : c ("jobs").arr ()) const_cast<Var &> (j)["end"] = t;
		for (auto &item : c ("ship_queue").arr ()) const_cast<Var &> (item)["unit_time"] = 0.01;
		if (c ("ship_queue").size () > 0) c["ship_queue"][0]["next_at"] = t;
	}
	if (!state ("research_job").empty ()) state["research_job"]["end"] = t;
	for (auto &fr : state ("fleets").arr ())
	{
		Var f = fr;
		if (f ("phase").sref () == "out")
		{
			f["depart_at"] = t;
			f["arrive_at"] = t;
		}
		else f["return_at"] = t;
	}
	advance_live ();
}

void Game::reset_game ()
{
	// l'ancienne partie est gardée en .old (jamais perdue par erreur), les copies de secours restent
	SaveIO::delete_save (true);
	new_game ();
	save ();
	colony_switched.emit ();
	global_changed.emit ();
}
