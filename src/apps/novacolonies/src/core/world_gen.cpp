// world_gen.cpp -- porté de scripts/core/world_gen.gd (mêmes tirages : GdRng = RandomNumberGenerator de Godot).
#include "core/world_gen.h"
#include "core/gd_random.h"
#include "core/rivals.h"
#include "core/rules.h"
#include <algorithm>

namespace WorldGen {
static const char *ROMAN[7] = { "I", "II", "III", "IV", "V", "VI", "VII" };

static std::string planet_name (GdRng &rng, Var &used)
{
	for (int i = 0; i < 50; i++)
	{
		const Array &pre = Defs::PLANET_PREFIX.arr (), &suf = Defs::PLANET_SUFFIX.arr ();
		std::string n = pre[rng.randi () % pre.size ()].s ();
		n += suf[rng.randi () % suf.size ()].s ();
		n += std::string (" ") + ROMAN[rng.randi () % 7];
		if (!used.has (Var (n)))
		{
			used[Var (n)] = true;
			return n;
		}
	}
	return fmt ("Planète %d", { used.size () });
}

// point tiré uniformément dans le disque de la galaxie, autour du monde natal
static V2 random_pos (GdRng &rng)
{
	// (Vector2 de Godot est en float : mêmes arrondis)
	double r = GALAXY_RADIUS * std::sqrt (rng.randf ());
	float a = (float) (rng.randf () * 2 * M_PI);
	float x = (float) HOME_POS.x + cosf (a) * (float) r, y = (float) HOME_POS.y + sinf (a) * (float) r;
	return V2 (x, y);
}

// emplacement libre : assez loin du monde natal et des autres planètes
static bool free_spot (V2 pos, const std::vector<V2> &positions, V2 home, double gap = PLANET_GAP)
{
	if (pos.distance_to (home) < 110.0) return false;
	for (auto &p : positions)
		if (pos.distance_to (p) < gap) return false;
	return true;
}

// niveau d'un avant-poste pirate : croît avec la distance au monde natal
static long pirate_level (GdRng &rng, double dist)
{
	return clampi ((long) std::round (dist / 95.0) + rng.randi_range (-1, 1), 1, 10);
}

static Var make_planet (Var &state, GdRng &rng, Var &used, V2 pos, const std::string &kind, long level)
{
	Array biomes = Defs::BIOMES.keys ();
	long id = Rules::new_id (state);
	std::string name = planet_name (rng, used);
	Var biome = biomes[rng.randi () % biomes.size ()];
	long size = rng.randi_range (4, 6);
	int64_t seed = rng.randi ();
	Var p = D ({
		{ "id", id }, { "name", name }, { "pos", A ({ pos.x, pos.y }) },
		{ "biome", biome }, { "size", size }, { "kind", kind },
		{ "level", kind == "pirate" ? level : 0L }, { "seed", seed }, { "colony_id", -1 },
		{ "garrison", D () }, { "turrets", 0 }, { "loot", D () }, { "regen_at", 0.0 }, { "spy", D () }, { "debris", D () },
	});
	if (kind == "pirate")
	{
		p["garrison"] = pirate_garrison (level);
		p["turrets"] = level;
		p["loot"] = pirate_loot (level);
	}
	return p;
}

// count emplacements libres autour du monde natal, triés du plus proche au plus lointain
static std::vector<V2> scatter (GdRng &rng, int count)
{
	std::vector<V2> positions = { HOME_POS };
	double gap = PLANET_GAP;
	long tries = 0;
	while ((int) positions.size () < count + 1)
	{
		tries++;
		// filet de sécurité : l'écart minimal se resserre si la place manque
		if (tries % 4000 == 0) gap *= 0.85;
		V2 pos = random_pos (rng);
		if (free_spot (pos, positions, HOME_POS, gap)) positions.push_back (pos);
	}
	std::vector<V2> out (positions.begin () + 1, positions.end ());
	std::stable_sort (out.begin (), out.end (), [] (V2 a, V2 b) { return a.distance_to (HOME_POS) < b.distance_to (HOME_POS); });
	return out;
}

static Var gen_planets (Var &state, GdRng &rng)
{
	Var used = D ();
	Var planets = A ();
	long id = Rules::new_id (state);
	std::string name = planet_name (rng, used);
	std::string biome = rng.randf () < 0.5 ? "desert" : "lush";
	int64_t seed = rng.randi ();
	planets.append (D ({
		{ "id", id }, { "name", name }, { "pos", A ({ HOME_POS.x, HOME_POS.y }) },
		{ "biome", biome }, { "size", Defs::HOME_RADIUS }, { "kind", "home" },
		{ "level", 0 }, { "seed", seed }, { "colony_id", -1 },
		{ "garrison", D () }, { "turrets", 0 }, { "loot", D () }, { "regen_at", 0.0 }, { "spy", D () }, { "debris", D () },
	}));
	// triées par distance au monde natal : les plus proches alternent pirates / planètes libres
	auto others = scatter (rng, PLANET_COUNT - 1);
	for (size_t i = 0; i < others.size (); i++)
	{
		V2 pos = others[i];
		std::string kind = "pirate";
		if (i < 6) kind = i % 2 == 0 ? "pirate" : "free";
		else kind = rng.randf () < 0.55 ? "pirate" : "free";
		long level = pirate_level (rng, pos.distance_to (HOME_POS));
		if (i < 2) level = 1;
		planets.append (make_planet (state, rng, used, pos, kind, level));
	}
	return planets;
}

Var new_game (int64_t seed_value, double now)
{
	GdRng rng ((uint64_t) seed_value);
	Var state = D ({
		{ "version", Defs::SAVE_VERSION },
		{ "seed", seed_value },
		{ "galaxy_layout", GALAXY_LAYOUT },
		// première planète repérée par les scanners (voir Sim::schedule_discovery)
		{ "planet_discovery_at", now + Defs::PLANET_DISCOVERY_HOURS.at (0).f () * 3600.0 },
		{ "created_at", now },
		{ "last_update", now },
		{ "clock_offset", 0.0 },
		{ "next_id", 1 },
		{ "rng_counter", 0 },
		{ "research", D () },
		{ "research_job", D () },
		{ "colonies", A () },
		{ "current_colony", -1 },
		{ "planets", A () },
		{ "fleets", A () },
		{ "reports", A () },
		{ "raid", D ({ { "next_at", -1.0 }, { "colony_id", -1 } }) },
		{ "stats", D ({ { "explored", 0 }, { "victories", 0 }, { "defeats", 0 }, { "ships_built", 0 }, { "spied", 0 }, { "raids_repelled", 0 },
			{ "empire_attacks", 0 }, { "repairs", 0 }, { "cleared", 0 }, { "terraformed", 0 }, { "recycled", 0 }, { "superlasers", 0 } }) },
		{ "quests_claimed", A () },
		{ "settings", D ({ { "raids", true } }) },
		// didacticiel du nouveau joueur : étape en cours, terminé, conseils déjà montrés
		{ "tutorial", D ({ { "step", 0 }, { "done", false }, { "tips", A () } }) },
	});
	state["planets"] = gen_planets (state, rng);
	Var home = state ("planets").at (0);
	Var colony = create_colony (state, home, true, now);
	state["current_colony"] = colony ("id");
	Rivals::setup (state, now);
	return state;
}

int extend_galaxy (Var &state)
{
	if (state.get ("galaxy_layout", 1).i () >= GALAXY_LAYOUT) return 0;
	int missing = PLANET_COUNT - state ("planets").size ();
	if (missing <= 0 || state ("planets").empty ()) return 0;
	GdRng rng ((uint64_t) (state ("seed").i () * 31 + 977));
	Var used = D ();
	std::vector<V2> positions;
	for (auto &p : state ("planets").arr ())
	{
		used[p ("name")] = true;
		positions.push_back (Rules::planet_pos (p));
	}
	V2 home = Rules::planet_pos (state ("planets").at (0));
	int added = 0, tries = 0;
	while (added < missing && tries < 8000)
	{
		tries++;
		V2 pos = random_pos (rng);
		if (!free_spot (pos, positions, home)) continue;
		positions.push_back (pos);
		std::string kind = rng.randf () < 0.55 ? "pirate" : "free";
		long lvl = pirate_level (rng, pos.distance_to (home));
		state["planets"].append (make_planet (state, rng, used, pos, kind, lvl));
		added++;
	}
	return added;
}

Var discover_planet (Var &state, double t)
{
	if (state ("planets").size () >= Defs::PLANET_MAX) return D ();
	GdRng rng ((uint64_t) (state ("seed").i () * 7 + state ("planets").size () * 131 + (int64_t) t));
	std::vector<V2> positions;
	for (auto &p : state ("planets").arr ()) positions.push_back (Rules::planet_pos (p));
	V2 home = Rules::planet_pos (state ("planets").at (0));
	Var used = D ();
	for (auto &p : state ("planets").arr ()) used[p ("name")] = true;
	for (int i = 0; i < 400; i++)
	{
		V2 pos = random_pos (rng);
		if (!free_spot (pos, positions, home)) continue;
		Var planet = make_planet (state, rng, used, pos, "free", 0);
		state["planets"].append (planet);
		return planet;
	}
	return D ();
}

bool spread_galaxy (Var &state)
{
	if (state.get ("galaxy_layout", 1).i () >= GALAXY_LAYOUT) return false;
	state["galaxy_layout"] = GALAXY_LAYOUT;
	if (state ("planets").empty ()) return false;
	Var home = state ("planets").at (0);
	for (auto &p : state ("planets").arr ())
		if (p.get ("kind", "").s () == "home") { home = p; break; }
	V2 old_home = Rules::planet_pos (home);
	std::vector<Var> others;
	for (auto &p : state ("planets").arr ())
		if (!p.same_ref (home)) others.push_back (p);
	std::stable_sort (others.begin (), others.end (), [&] (const Var &a, const Var &b) {
		return Rules::planet_pos (a).distance_to (old_home) < Rules::planet_pos (b).distance_to (old_home);
	});
	GdRng rng ((uint64_t) (state ("seed").i () * 53 + 4099));
	auto positions = scatter (rng, (int) others.size ());
	home["pos"] = A ({ HOME_POS.x, HOME_POS.y });
	for (size_t i = 0; i < others.size (); i++) others[i]["pos"] = A ({ positions[i].x, positions[i].y });
	return true;
}

Var pirate_garrison (long level)
{
	Var g = D ({ { "fighter", 2 + 3 * level } });
	if (level >= 2) g["corvette"] = (long) (1.5 * level - 2);
	if (level >= 5) g["cruiser"] = level - 4;
	if (level >= 8) g["battleship"] = level - 7;
	return g;
}

Var pirate_loot (long level)
{
	return D ({
		{ "metal", std::floor (1200.0 * std::pow ((double) level, 1.4)) },
		{ "crystal", std::floor (700.0 * std::pow ((double) level, 1.4)) },
		{ "hydrogen", std::floor (250.0 * std::pow ((double) level, 1.3)) },
		{ "biomass", std::floor (150.0 * level) },
	});
}

Var create_colony (Var &state, Var &planet, bool is_home, double now)
{
	int radius = is_home ? (int) Defs::HOME_RADIUS : planet ("size").ii ();
	int start_r = is_home ? (int) Defs::HOME_START_RADIUS : (int) Defs::COLONY_START_RADIUS;
	long id = Rules::new_id (state);
	Var colony = D ({
		{ "id", id },
		{ "planet_id", planet ("id").i () },
		{ "name", planet ("name") },
		{ "biome", planet ("biome") },
		{ "radius", radius },
		{ "founded_at", now },
		{ "tiles", gen_tiles (planet ("seed").i (), radius, start_r) },
		{ "buildings", D () },
		{ "resources", Defs::START_RESOURCES.duplicate () },
		{ "ships", D () },
		{ "ship_queue", A () },
		{ "jobs", A () },
	});
	// départ minimal : seul le QG niveau 1 ; les ressources de départ servent à bâtir le reste
	add_building (state, colony, "hq", 0, 0, 1);
	planet["colony_id"] = colony ("id");
	if (!is_home) planet["kind"] = "colony";
	planet["garrison"] = D ();
	planet["turrets"] = 0;
	planet["loot"] = D ();
	state["colonies"].append (colony);
	return colony;
}

Var add_building (Var &state, Var &colony, const std::string &type, int q, int r, long level)
{
	long id = Rules::new_id (state);
	Var b = D ({ { "id", id }, { "type", type }, { "level", level }, { "q", q }, { "r", r }, { "damaged", false }, { "size", 1 }, { "dir", 0 } });
	colony["buildings"][Var (std::to_string (id))] = b;
	colony["tiles"][Var (Hex::key (q, r))]["b"] = id;
	return b;
}

Var gen_tiles (int64_t seed_value, int radius, int start_r)
{
	GdNoise n1 ((int) seed_value, 0.16f), n2 ((int) (seed_value + 17), 0.22f);
	GdRng rng ((uint64_t) (seed_value * 31 + 7));
	Var tiles = D ();
	for (auto c : Hex::spiral ({ 0, 0 }, radius))
	{
		int d = Hex::distance (c, { 0, 0 });
		V3 p = Hex::to_world (c.x, c.y, 1.0);
		double v1 = n1.get2 (p.x, p.z), v2 = n2.get2 (p.x, p.z);
		std::string t = "plain";
		if (v1 > 0.36) t = "water";
		else if (v1 < -0.34) t = "fertile";
		else if (v2 > 0.28) t = "rock";
		if (t != "water")
		{
			double roll = rng.randf ();
			if (roll < 0.07) t = "metal";
			else if (roll < 0.12) t = "crystal";
			else if (roll < 0.15 && d >= 3) t = "ruins";
		}
		if (d < start_r && t != "fertile") t = "plain";
		int s = 0;
		if (d <= start_r) s = 2;
		else if (d == start_r + 1) s = 1;
		double rich = snappedf (rng.randf_range (0.8, 1.6), 0.05);
		long v = rng.randi () % 1000;
		tiles[Var (Hex::key (c.x, c.y))] = D ({ { "q", c.x }, { "r", c.y }, { "t", t }, { "s", s }, { "b", -1 }, { "rich", rich }, { "v", v } });
	}
	tiles["0,0"]["t"] = "plain";
	// garantit des gisements dans la zone de départ
	auto edge = Hex::ring ({ 0, 0 }, start_r);
	std::vector<std::pair<std::string, int>> need;
	if (start_r >= 2) need = { { "metal", 2 }, { "crystal", 1 }, { "water", 1 } };
	else need = { { "metal", 1 }, { "crystal", 1 } };
	for (auto &kn : need)
	{
		int have = 0;
		for (auto c : edge)
			if (tiles (Hex::key (c.x, c.y).c_str ()) ("t").sref () == kn.first) have++;
		int guard = 0;
		while (have < kn.second && guard < 100)
		{
			guard++;
			V2i c = edge[rng.randi () % edge.size ()];
			Var tile = tiles (Hex::key (c.x, c.y).c_str ());
			const std::string &tt = tile ("t").sref ();
			if (tt == "plain" || tt == "fertile" || tt == "rock" || tt == "ruins")
			{
				tile["t"] = kn.first;
				have++;
			}
		}
	}
	// les autres cases de départ restent constructibles
	for (auto c : edge)
	{
		Var tile = tiles (Hex::key (c.x, c.y).c_str ());
		if (tile ("t").sref () == "rock" || tile ("t").sref () == "ruins") tile["t"] = "plain";
	}
	return tiles;
}
}
