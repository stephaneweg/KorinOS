// rules.cpp -- formules du jeu (porté de scripts/core/rules.gd, même ordre).
#include "core/rules.h"
#include "core/combat.h"
#include <algorithm>

namespace Rules {

// ================================================================ Utilitaires d'état

long new_id (Var &state)
{
	long id = state.get ("next_id", 1).i ();
	state["next_id"] = id + 1;
	return id;
}

// Aléatoire déterministe stocké dans l'état (reproductible lors d'un rattrapage) : finaliseur de MurmurHash3.
double rand01 (Var &state)
{
	long c = state.get ("rng_counter", 0).i () + 1;
	state["rng_counter"] = c;
	uint64_t h = ((uint64_t) state.get ("seed", 0).i () * 0x9E3779B1ull + (uint64_t) c * 0x85EBCA77ull) & 0xFFFFFFFFull;
	h = ((h ^ (h >> 16)) * 0x85EBCA6Bull) & 0xFFFFFFFFull;
	h = ((h ^ (h >> 13)) * 0xC2B2AE35ull) & 0xFFFFFFFFull;
	h = h ^ (h >> 16);
	return (double) (h & 0xFFFFFF) / 16777216.0;
}

Var colony_by_id (const Var &state, long id)
{
	for (auto &c : state ("colonies").arr ())
		if (c ("id").i () == id) return c;
	return D ();
}

Var current_colony (const Var &state)
{
	Var c = colony_by_id (state, state.get ("current_colony", -1).i ());
	if (c.empty () && state ("colonies").size () > 0) return state ("colonies").at (0);
	return c;
}

Var planet_by_id (const Var &state, long id)
{
	for (auto &p : state ("planets").arr ())
		if (p ("id").i () == id) return p;
	return D ();
}

Var colony_planet (const Var &state, const Var &colony) { return planet_by_id (state, colony ("planet_id").i ()); }

long research_level (const Var &state, const std::string &id) { return state ("research").get (id, 0).i (); }

Var tile_at (const Var &colony, int q, int r)
{
	const Var &t = colony ("tiles").at (Hex::key (q, r).c_str ());
	return t.is_nil () ? D () : t;
}

Var building (const Var &colony, long id)
{
	const Var &b = colony ("buildings").at (std::to_string (id).c_str ());
	return b.is_nil () ? D () : b;
}

Var building_at (const Var &colony, int q, int r)
{
	Var t = tile_at (colony, q, r);
	if (t.empty () || t ("b").i () < 0) return D ();
	return building (colony, t ("b").i ());
}

// ================================================================ Emprise des bâtiments (plusieurs cases)

long footprint_size (const std::string &type, long level)
{
	long size = 1;
	for (auto &tier : Defs::FOOTPRINTS.at (type.c_str ()).arr ())
		if (level >= tier.at (0).i ()) size = tier.at (1).i ();
	return size;
}

std::vector<V2i> footprint_cells (int q, int r, int dir, int size)
{
	V2i anchor (q, r);
	std::vector<V2i> out = { anchor };
	if (size >= 2) out.push_back (anchor + Hex::DIRS[posmod (dir, 6)]);
	if (size >= 3) out.push_back (anchor + Hex::DIRS[posmod (dir + 1, 6)]);
	return out;
}

std::vector<V2i> building_cells (const Var &b)
{
	return footprint_cells (b ("q").ii (), b ("r").ii (), b.get ("dir", 0).ii (), b.get ("size", 1).ii ());
}

bool footprint_free (const Var &colony, int q, int r, int dir, int size, long bid)
{
	auto cells = footprint_cells (q, r, dir, size);
	for (size_t i = 1; i < cells.size (); i++)
	{
		V2i cell = cells[i];
		Var t = tile_at (colony, cell.x, cell.y);
		if (t.empty () || t ("s").i () != 2 || !Defs::EXTENSION_TERRAIN.has (t ("t"))) return false;
		if (t ("b").i () >= 0 && t ("b").i () != bid) return false;
		Var j = job_on_tile (colony, cell.x, cell.y);
		if (!j.empty () && j.get ("building_id", -1).i () != bid) return false;
	}
	return true;
}

int find_footprint_dir (const Var &colony, int q, int r, int size, long bid, int prefer)
{
	if (size <= 1) return prefer;
	for (int k = 0; k < 6; k++)
	{
		int d = (int) posmod (prefer + k, 6);
		if (footprint_free (colony, q, r, d, size, bid)) return d;
	}
	return -1;
}

void release_cells (Var &colony, long bid)
{
	for (auto &t : colony ("tiles").values ())
		if (t ("b").i () == bid) const_cast<Var &> (t)["b"] = -1;
}

void place_building (Var &colony, Var &b, int q, int r, int dir, int size)
{
	release_cells (colony, b ("id").i ());
	b["q"] = q;
	b["r"] = r;
	b["dir"] = maxi (0, dir);
	b["size"] = size;
	for (auto cell : footprint_cells (q, r, b ("dir").ii (), size))
	{
		Var t = tile_at (colony, cell.x, cell.y);
		if (!t.empty ()) t["b"] = b ("id").i ();
	}
}

Array buildings_of (const Var &colony, const std::string &type)
{
	Array out;
	for (auto &b : colony ("buildings").values ())
		if (b ("type").sref () == type) out.push_back (b);
	return out;
}

long level_of (const Var &colony, const std::string &type)
{
	long best = 0;
	for (auto &b : colony ("buildings").dct ().items)
		if (b.second ("type").sref () == type) best = maxi (best, b.second ("level").i ());
	return best;
}

long hq_level (const Var &colony) { return level_of (colony, "hq"); }

long best_level (const Var &state, const std::string &type)
{
	long best = 0;
	for (auto &c : state ("colonies").arr ()) best = maxi (best, level_of (c, type));
	return best;
}

Var job_for_building (const Var &colony, long building_id)
{
	for (auto &j : colony ("jobs").arr ())
		if (j.get ("building_id", -1).i () == building_id) return j;
	return D ();
}

Var job_on_tile (const Var &colony, int q, int r)
{
	for (auto &j : colony ("jobs").arr ())
		if (j ("q").i () == q && j ("r").i () == r) return j;
	return D ();
}

long owned_count (const Var &colony)
{
	long n = 0;
	for (auto &t : colony ("tiles").dct ().items)
		if (t.second ("s").i () == 2) n++;
	return n;
}

// ================================================================ Coûts & durées

Var scaled (const Var &base, double factor, long level)
{
	Var out = D ();
	for (auto &p : base.dct ().items) out[p.first] = std::floor (p.second.f () * std::pow (factor, level - 1));
	return out;
}

Var multiply (const Var &cost, double m)
{
	Var out = D ();
	for (auto &p : cost.dct ().items) out[p.first] = std::floor (p.second.f () * m);
	return out;
}

Var building_cost (const std::string &type, long level)
{
	const Var &d = Defs::BUILDINGS (type.c_str ());
	return scaled (d ("cost"), d ("cost_factor").f () + Defs::BUILDING_COST_BONUS, level);
}

static double time_factor (const Var &d, double bonus)
{
	double f = d ("time_factor").f ();
	if (Defs::TIME_FOLLOWS_COST) f = maxf (f, d ("cost_factor").f () + bonus);
	return f;
}

double building_time (const Var &state, const std::string &type, long level)
{
	const Var &d = Defs::BUILDINGS (type.c_str ());
	double robo = maxf (0.3, 1.0 - 0.07 * research_level (state, "robotics"));
	return maxf (3.0, d ("time").f () * std::pow (time_factor (d, Defs::BUILDING_COST_BONUS), level - 1) * robo / Defs::TIME_SPEED);
}

Var research_cost (const std::string &id, long level)
{
	const Var &d = Defs::RESEARCH (id.c_str ());
	return scaled (d ("cost"), d ("cost_factor").f () + Defs::RESEARCH_COST_BONUS, level);
}

double research_time (const Var &state, const std::string &id, long level)
{
	const Var &d = Defs::RESEARCH (id.c_str ());
	long lab = research_lab_level (state);
	return maxf (5.0, d ("time").f () * std::pow (time_factor (d, Defs::RESEARCH_COST_BONUS), level - 1) / (1.0 + 0.15 * lab) / Defs::TIME_SPEED);
}

long research_lab_level (const Var &state)
{
	std::vector<long> levels;
	for (auto &c : state ("colonies").arr ()) levels.push_back (level_of (c, "lab"));
	std::sort (levels.begin (), levels.end ());
	std::reverse (levels.begin (), levels.end ());
	long total = 0;
	long n = mini ((long) levels.size (), 1 + research_level (state, "research_network"));
	for (long i = 0; i < n; i++) total += levels[i];
	return total;
}

Var ship_cost (const std::string &type, long count) { return multiply (Defs::SHIPS (type.c_str ()) ("cost"), (double) count); }

double ship_time (const Var &state, const Var &colony, const std::string &type)
{
	(void) state;
	long yard = level_of (colony, "shipyard");
	return maxf (2.0, Defs::SHIPS (type.c_str ()) ("time").f () / (1.0 + 0.2 * maxi (0, yard - 1)) / Defs::TIME_SPEED);
}

bool can_afford (const Var &colony, const Var &cost)
{
	for (auto &p : cost.dct ().items)
		if (colony ("resources").get (p.first, 0.0).f () + EPS < p.second.f ()) return false;
	return true;
}

std::string missing_text (const Var &colony, const Var &cost)
{
	std::vector<std::string> parts;
	for (auto &res : Defs::RES.arr ())
	{
		double need = cost.get (res, 0.0).f () - colony ("resources").get (res, 0.0).f ();
		if (need > EPS) parts.push_back (Fmt::num (std::ceil (need)) + " " + tr (Defs::RES_INFO (res) ("name")));
	}
	return fmt (tr ("Ressources insuffisantes : il manque %s"), { join (parts, ", ") });
}

void pay (Var &colony, const Var &cost)
{
	Var res = colony ("resources");
	for (auto &p : cost.dct ().items) res[p.first] = maxf (0.0, res.get (p.first, 0.0).f () - p.second.f ());
}

void add_resources (Var &colony, const Var &amounts, double ratio)
{
	Var res = colony ("resources");
	for (auto &p : amounts.dct ().items) res[p.first] = res.get (p.first, 0.0).f () + std::floor (p.second.f () * ratio);
}

// ================================================================ Limites

long max_count (const Var &colony, const std::string &type)
{
	const Var &c = Defs::BUILDINGS (type.c_str ()) ("count");
	return c.at (0).i () + (long) std::floor (hq_level (colony) * c.at (1).f () + 0.001);
}

long allowed_level (const Var &colony, const std::string &type)
{
	const Var &d = Defs::BUILDINGS (type.c_str ());
	if (type == "hq") return d ("max_level").i ();
	return mini (d ("max_level").i (), maxi (2, hq_level (colony) * 2));
}

long builder_slots (const Var &state) { return 2 + research_level (state, "robotics") / 3; }

long busy_builders (const Var &colony)
{
	long n = 0;
	for (auto &j : colony ("jobs").arr ())
		if (j ("kind").sref () != "explore") n++;
	return n;
}

long drone_slots (const Var &colony) { return 1 + level_of (colony, "drone_bay"); }

long busy_drones (const Var &colony)
{
	long n = 0;
	for (auto &j : colony ("jobs").arr ())
		if (j ("kind").sref () == "explore") n++;
	return n;
}

long max_colonies (const Var &state) { return 1 + (long) std::ceil (research_level (state, "astrophysics") / 2.0); }

Var requirement_status (const Var &state, const Var &colony, const Var &req)
{
	Var out = A ();
	if (req.has ("hq"))
		out.append (D ({ { "text", fmt (tr ("QG niveau %d"), { req ("hq").i () }) }, { "ok", hq_level (colony) >= req ("hq").i () } }));
	if (req.has ("lab"))
		out.append (D ({ { "text", fmt (tr ("Laboratoire niveau %d"), { req ("lab").i () }) }, { "ok", best_level (state, "lab") >= req ("lab").i () } }));
	if (req.has ("shipyard"))
		out.append (D ({ { "text", fmt (tr ("Chantier spatial niveau %d"), { req ("shipyard").i () }) },
			{ "ok", level_of (colony, "shipyard") >= req ("shipyard").i () } }));
	if (req.has ("research"))
		for (auto &p : req ("research").dct ().items)
		{
			long lvl = p.second.i ();
			out.append (D ({ { "text", fmt (tr ("%s niveau %d"), { tr (Defs::RESEARCH (p.first) ("name")), lvl }) },
				{ "ok", research_level (state, p.first.s ()) >= lvl } }));
		}
	if (req.has ("energy"))
	{
		double e = colony_rates (state, colony) ("energy_prod").f ();
		out.append (D ({ { "text", fmt (tr ("Énergie produite sur la colonie : %s / %s"), { Fmt::num (e), Fmt::num (req ("energy").f ()) }) },
			{ "ok", e >= req ("energy").f () } }));
	}
	return out;
}

bool requirements_met (const Var &state, const Var &colony, const Var &req)
{
	for (auto &s : requirement_status (state, colony, req).arr ())
		if (!s ("ok").b ()) return false;
	return true;
}

// ================================================================ Effets par niveau

double growth (long level) { return level * std::pow (1.1, (double) level); }

double prod_at (const Var &def, const std::string &res, long level)
{
	if (def.get ("prod_flat", false).b ()) return def ("prod").get (res, 0.0).f () * (1.0 + 0.15 * (level - 1));
	return def ("prod").get (res, 0.0).f () * growth (level);
}

double consume_at (const Var &def, const std::string &res, long level)
{
	return def ("consume").get (res, 0.0).f () * growth (level);
}

double energy_at (const Var &def, long level)
{
	if (def.has ("energy_flat")) return def ("energy_flat").f () * level;
	return def.get ("energy", 0.0).f () * growth (level);
}

double colons_at (const Var &def, long level)
{
	if (def.has ("colons_flat")) return def ("colons_flat").f () + 5.0 * (level - 1);
	return def.get ("colons", 0.0).f () * level * std::pow (1.08, (double) level);
}

double workers_at (const Var &def, long level) { return def.get ("workers", 0).f () * level; }

double storage_at (const Var &def, long level)
{
	if (def.has ("storage_base")) return def ("storage_base").f () + def ("storage_per_level").f () * (level - 1);
	return def.get ("storage", 0.0).f () * std::pow (1.6, (double) (level - 1));
}

Var turret_stats (const Var &state, long level)
{
	const Var &d = Defs::BUILDINGS ("turret") ("defense");
	double g = growth (level);
	return D ({
		{ "atk", d ("atk").f () * g * (1.0 + 0.1 * research_level (state, "weapons") + 0.05 * research_level (state, "laser")) },
		{ "shield", d ("shield").f () * g * (1.0 + 0.1 * research_level (state, "shielding") + 0.05 * research_level (state, "ion")) },
		{ "hull", d ("hull").f () * g * (1.0 + 0.1 * research_level (state, "armor")) },
	});
}

double tile_multiplier (const std::string &type, const Var &tile)
{
	if (tile.empty ()) return 1.0;
	if (type == "metal_mine" || type == "crystal_mine" || type == "hydrogen_pump") return tile.get ("rich", 1.0).f ();
	if (type == "farm") return tile ("t").sref () == "fertile" ? 1.5 : 1.0;
	return 1.0;
}

double res_bonus (const Var &state, const std::string &res)
{
	if (res == "metal") return 1.0 + 0.08 * research_level (state, "mining") + 0.03 * research_level (state, "plasma");
	if (res == "crystal") return 1.0 + 0.08 * research_level (state, "mining") + 0.02 * research_level (state, "plasma");
	if (res == "hydrogen") return 1.0 + 0.01 * research_level (state, "plasma");
	if (res == "biomass") return 1.0 + 0.1 * research_level (state, "agronomy");
	return 1.0;
}

Var effect_lines (const Var &state, const std::string &type, long level, const Var &tile)
{
	const Var &d = Defs::BUILDINGS (type.c_str ());
	Var out = A ();
	if (level <= 0) return out;
	if (d.has ("prod"))
		for (auto &p : d ("prod").dct ().items)
		{
			std::string res = p.first.s ();
			double v = prod_at (d, res, level) * Defs::PROD_SPEED;
			if (!d.get ("prod_flat", false).b ()) v *= tile_multiplier (type, tile) * res_bonus (state, res);
			out.append (fmt (tr ("Production : %s %s"), { Fmt::rate (v), tr (Defs::RES_INFO (res.c_str ()) ("name")) }));
		}
	if (d.has ("consume"))
		for (auto &p : d ("consume").dct ().items)
		{
			std::string res = p.first.s ();
			out.append (fmt (tr ("Consomme : %s %s"), { Fmt::rate (consume_at (d, res, level) * Defs::PROD_SPEED), tr (Defs::RES_INFO (res.c_str ()) ("name")) }));
		}
	double e = energy_at (d, level);
	if (e > 0.0) out.append (fmt (tr ("Énergie : +%s"), { Fmt::num (e * (1.0 + 0.05 * research_level (state, "energy_tech"))) }));
	else if (e < 0.0) out.append (fmt (tr ("Énergie : -%s"), { Fmt::num (-e) }));
	if (d.has ("colons") || d.has ("colons_flat")) out.append (fmt (tr ("Logement : %s colons"), { Fmt::num (colons_at (d, level)) }));
	if (d.has ("workers")) out.append (fmt (tr ("Colons requis : %s"), { Fmt::num (workers_at (d, level)) }));
	if (d.has ("storage") || d.has ("storage_base"))
		out.append (fmt (tr ("Stockage : +%s"), { Fmt::num (storage_at (d, level) * (1.0 + 0.15 * research_level (state, "logistics"))) }));
	if (type == "drone_bay") out.append (fmt (tr ("Drones sondes : %d"), { 1 + level }));
	else if (type == "lab") out.append (fmt (tr ("Vitesse de recherche : +%d %%"), { 15 * level }));
	else if (type == "shipyard") out.append (fmt (tr ("Vitesse de production : +%d %%"), { 20 * (level - 1) }));
	else if (type == "turret")
	{
		Var s = turret_stats (state, level);
		out.append (fmt (tr ("Attaque %s · Bouclier %s · Coque %s"), { Fmt::num (s ("atk").f ()), Fmt::num (s ("shield").f ()), Fmt::num (s ("hull").f ()) }));
	}
	else if (type == "shield") out.append (fmt (tr ("Défenseurs : +%d %% bouclier et coque"), { 15 * level }));
	else if (type == "hq") out.append (fmt (tr ("Niveau max. des bâtiments : %d"), { level * 2 }));
	return out;
}

// ================================================================ Production

double caps (const Var &state, const Var &colony)
{
	double cap = 0.0;
	for (auto &p : colony ("buildings").dct ().items)
	{
		const Var &b = p.second;
		long lvl = b ("level").i ();
		if (lvl <= 0) continue;
		const Var &d = Defs::BUILDINGS (b ("type"));
		if (d.has ("storage") || d.has ("storage_base")) cap += storage_at (d, lvl);
	}
	return maxf (cap, 1000.0) * (1.0 + 0.15 * research_level (state, "logistics"));
}

static Var rates_pass (const Var &state, const Var &colony, double reactor_f, bool famine)
{
	static const char *RES4[4] = { "metal", "crystal", "hydrogen", "biomass" };
	double energy_bonus = 1.0 + 0.05 * research_level (state, "energy_tech");
	double prod[4] = { 0, 0, 0, 0 }, flat[4] = { 0, 0, 0, 0 };
	auto ri = [] (const std::string &r) { for (int k = 0; k < 4; k++) if (r == RES4[k]) return k; return 0; };
	double energy_prod = 0, energy_reactor = 0, energy_use = 0, workers = 0, colons = 0, reactor_h = 0;
	for (auto &p : colony ("buildings").dct ().items)
	{
		const Var &b = p.second;
		long lvl = b ("level").i ();
		if (lvl <= 0) continue;
		const std::string &type = b ("type").sref ();
		const Var &d = Defs::BUILDINGS (type.c_str ());
		double dmg = b.get ("damaged", false).b () ? 0.5 : 1.0;
		// Réglage de puissance du joueur (0–100 %) : tout le fonctionnement suit ce réglage.
		double pw = clampf (b.get ("power", 100).f () / 100.0, 0.0, 1.0);
		Var tile = tile_at (colony, b ("q").ii (), b ("r").ii ());
		if (d.has ("prod"))
			for (auto &pr : d ("prod").dct ().items)
			{
				std::string res = pr.first.s ();
				if (d.get ("prod_flat", false).b ()) flat[ri (res)] += prod_at (d, res, lvl) * dmg * pw;
				else prod[ri (res)] += prod_at (d, res, lvl) * dmg * pw * tile_multiplier (type, tile) * res_bonus (state, res);
			}
		double e = energy_at (d, lvl);
		if (e > 0.0)
		{
			if (type == "reactor") energy_reactor += e * energy_bonus * dmg * pw;
			else energy_prod += e * energy_bonus * dmg * pw;
		}
		else energy_use -= e * pw;
		colons += colons_at (d, lvl) * pw;
		workers += workers_at (d, lvl) * pw;
		if (d.has ("consume")) reactor_h += consume_at (d, "hydrogen", lvl) * pw;
	}
	// Satellites solaires en orbite : énergie fixe par satellite (bonus de Technologie énergétique compris).
	energy_prod += satellite_energy (state, colony);
	double worker_factor = workers <= 0.0 ? 1.0 : minf (1.0, colons / workers);
	if (famine) worker_factor *= 0.5;
	double reactor_eff = reactor_f * worker_factor;
	double e_total = energy_prod + energy_reactor * reactor_eff;
	double energy_factor = energy_use <= 0.0 ? 1.0 : minf (1.0, e_total / energy_use);
	double cons[4] = { 0.0, 0.0, reactor_h * reactor_eff * Defs::PROD_SPEED, colons * Defs::BIOMASS_PER_COLON * Defs::PROD_SPEED };
	Var gross = D (), vcons = D (), net = D ();
	vcons["metal"] = cons[0];
	vcons["crystal"] = cons[1];
	vcons["hydrogen"] = cons[2];
	vcons["biomass"] = cons[3];
	for (int k = 0; k < 4; k++)
	{
		double g = (flat[k] + prod[k] * energy_factor * worker_factor) * Defs::PROD_SPEED;
		gross[RES4[k]] = g;
		net[RES4[k]] = g - cons[k];
	}
	return D ({
		{ "gross", gross }, { "cons", vcons }, { "net", net }, { "cap", caps (state, colony) },
		{ "energy_prod", e_total }, { "energy_use", energy_use }, { "energy_factor", energy_factor },
		{ "colons", colons }, { "workers", workers }, { "worker_factor", worker_factor },
		{ "famine", famine }, { "reactor_f", reactor_f }, { "reactor_full", reactor_h * worker_factor * Defs::PROD_SPEED },
	});
}

// Taux instantanés d'une colonie (par heure) : énergie, main-d'œuvre, famine, pénurie d'hydrogène des réacteurs.
Var colony_rates (const Var &state, const Var &colony)
{
	Var r = rates_pass (state, colony, 1.0, false);
	bool famine = false;
	if (colony ("resources").get ("biomass", 0.0).f () <= EPS && r ("net") ("biomass").f () < 0.0)
	{
		famine = true;
		r = rates_pass (state, colony, 1.0, true);
	}
	if (colony ("resources").get ("hydrogen", 0.0).f () <= EPS && r ("net") ("hydrogen").f () < 0.0 && r ("reactor_full").f () > 0.0)
	{
		double f = clampf (r ("gross") ("hydrogen").f () / r ("reactor_full").f (), 0.0, 1.0);
		r = rates_pass (state, colony, f, famine);
	}
	return r;
}

// ================================================================ Terrain

long ring_distance (int q, int r) { return Hex::distance ({ q, r }, { 0, 0 }); }

bool is_explorable (const Var &colony, int q, int r)
{
	Var t = tile_at (colony, q, r);
	if (t.empty () || t ("s").i () == 2) return false;
	for (auto d : Hex::DIRS)
	{
		Var n = tile_at (colony, q + d.x, r + d.y);
		if (!n.empty () && n ("s").i () == 2) return true;
	}
	return false;
}

Var explore_cost (int q, int r)
{
	double d = (double) ring_distance (q, r);
	return D ({ { "metal", std::floor (30.0 * std::pow (d, 1.6)) }, { "hydrogen", std::floor (10.0 * std::pow (d, 1.4)) } });
}

double explore_time (const Var &state, int q, int r)
{
	double d = (double) ring_distance (q, r);
	double scan = maxf (0.3, 1.0 - 0.1 * research_level (state, "scanning"));
	return maxf (5.0, (20.0 + 20.0 * std::pow (d, 1.5)) * scan / Defs::TIME_SPEED);
}

Var clear_cost (const Var &tile)
{
	double d = (double) ring_distance (tile ("q").ii (), tile ("r").ii ());
	double m = tile ("t").sref () == "ruins" ? 2.0 : 1.0;
	return D ({ { "metal", std::floor (40.0 * (1.0 + d * 0.5) * m) }, { "hydrogen", std::floor (10.0 * (1.0 + d * 0.3) * m) } });
}

double clear_time (const Var &state, const Var &tile)
{
	double d = (double) ring_distance (tile ("q").ii (), tile ("r").ii ());
	double tf = maxf (0.5, 1.0 - 0.1 * research_level (state, "terraforming"));
	return maxf (5.0, (20.0 + 8.0 * d) * tf / Defs::TIME_SPEED);
}

Var terraform_cost (const Var &tile)
{
	double d = (double) ring_distance (tile ("q").ii (), tile ("r").ii ());
	return D ({ { "metal", std::floor (150.0 * (1.0 + d * 0.4)) }, { "crystal", std::floor (100.0 * (1.0 + d * 0.4)) }, { "biomass", 150.0 } });
}

double terraform_time (const Var &state, const Var &tile)
{
	double d = (double) ring_distance (tile ("q").ii (), tile ("r").ii ());
	double tf = maxf (0.5, 1.0 - 0.1 * research_level (state, "terraforming"));
	return maxf (5.0, (60.0 + 20.0 * d) * tf / Defs::TIME_SPEED);
}

// ================================================================ Flotte

Var ship_stats (const Var &state, const std::string &type)
{
	const Var &d = Defs::SHIPS (type.c_str ());
	return D ({
		{ "atk", d ("atk").f () * (1.0 + 0.1 * research_level (state, "weapons")) },
		{ "shield", d ("shield").f () * (1.0 + 0.1 * research_level (state, "shielding")) },
		{ "hull", d ("hull").f () * (1.0 + 0.1 * research_level (state, "armor")) },
	});
}

long ships_total (const Var &ships)
{
	long n = 0;
	for (auto &p : ships.dct ().items) n += p.second.i ();
	return n;
}

double ship_speed (const Var &state, const std::string &type)
{
	const Var &d = Defs::SHIPS (type.c_str ());
	double bonus = 0.1 * research_level (state, "propulsion");
	std::string drive = d.get ("drive", "fusion").s ();
	if (drive == "impulse") bonus += 0.2 * research_level (state, "impulse");
	else if (drive == "hyperspace") bonus += 0.3 * research_level (state, "hyperspace_drive");
	if (type == "probe") bonus += 0.25 * research_level (state, "espionage");
	return d ("speed").f () * (1.0 + bonus);
}

double fleet_speed (const Var &state, const Var &ships)
{
	double s = INF_F;
	for (auto &p : ships.dct ().items)
		if (p.second.i () > 0 && Defs::SHIPS (p.first) ("speed").f () > 0.0) s = minf (s, ship_speed (state, p.first.s ()));
	if (s == INF_F) return 1.0;
	return s;
}

long owned_ships (const Var &state, const std::string &type)
{
	long n = 0;
	for (auto &c : state ("colonies").arr ()) n += c ("ships").get (type, 0).i ();
	for (auto &f : state ("fleets").arr ())
		if (f.get ("owner", -1).i () < 0) n += f ("ships").get (type, 0).i ();
	return n;
}

double satellite_energy (const Var &state, const Var &colony)
{
	long n = colony ("ships").get ("solar_satellite", 0).i ();
	return n * Defs::SHIPS ("solar_satellite") ("energy").f () * (1.0 + 0.05 * research_level (state, "energy_tech"));
}

double raid_alert_seconds (const Var &state) { return 3600.0 * (1 + research_level (state, "espionage")); }

double debris_total (const Var &planet)
{
	const Var &d = planet ("debris");
	return d.get ("metal", 0.0).f () + d.get ("crystal", 0.0).f ();
}

Var add_debris (Var &planet, const Var &stacks_a, const Var &stacks_b)
{
	double added[2] = { 0.0, 0.0 };
	for (const Var *stacks : { &stacks_a, &stacks_b })
	{
		Var lost = Combat::losses_value (*stacks);
		added[0] += std::floor (lost ("metal").f () * Defs::DEBRIS_RATIO);
		added[1] += std::floor (lost ("crystal").f () * Defs::DEBRIS_RATIO);
	}
	if (added[0] + added[1] > 0.0)
	{
		Var d = planet.get ("debris", D ());
		if (!d.is_dict ()) d = D ();
		d["metal"] = d.get ("metal", 0.0).f () + added[0];
		d["crystal"] = d.get ("crystal", 0.0).f () + added[1];
		planet["debris"] = d;
	}
	return D ({ { "metal", added[0] }, { "crystal", added[1] } });
}

V2 planet_pos (const Var &p) { return { p ("pos").at (0).f (), p ("pos").at (1).f () }; }

double planet_distance (const Var &a, const Var &b) { return planet_pos (a).distance_to (planet_pos (b)); }

double travel_time (const Var &state, double dist, const Var &ships)
{
	return maxf (30.0, dist / fleet_speed (state, ships) * 3600.0 / Defs::TIME_SPEED);
}

double fuel_cost (double dist, const Var &ships)
{
	double f = 0.0;
	for (auto &p : ships.dct ().items) f += p.second.i () * Defs::SHIPS (p.first) ("fuel").f () * dist / 100.0;
	return std::ceil (f);
}

double cargo_capacity (const Var &state, const Var &ships)
{
	double c = 0.0;
	for (auto &p : ships.dct ().items) c += p.second.i () * Defs::SHIPS (p.first) ("cargo").f ();
	return c * (1.0 + 0.1 * research_level (state, "logistics") + 0.05 * research_level (state, "hyperspace"));
}

double player_power (const Var &state)
{
	double p = 0.0;
	for (auto &c : state ("colonies").arr ())
	{
		for (auto &b : c ("buildings").dct ().items) p += b.second ("level").i ();
		for (auto &s : c ("ships").dct ().items)
		{
			const Var &cost = Defs::SHIPS (s.first) ("cost");
			p += s.second.i () * (cost.get ("metal", 0).f () + cost.get ("crystal", 0).f ()) / 2000.0;
		}
	}
	return p;
}
}
