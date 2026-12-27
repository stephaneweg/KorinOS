// rivals.cpp -- porté de scripts/core/rivals.gd (même ordre des fonctions).
#include "core/rivals.h"
#include "core/combat.h"
#include "core/rules.h"
#include "core/sim.h"
#include <algorithm>
#include <cstdio>

namespace Rivals {
bool debug = false;
static const char *ACTIONS[9] = { "eco", "tech", "defense", "fleet", "colonize", "pirates", "attack", "spy", "war" };
// vaisseaux construits par les empires : type, niveau de technologie requis
static const std::pair<const char *, int> FLEET_TIERS[8] = {
	{ "fighter", 0 }, { "heavy_fighter", 2 }, { "corvette", 3 }, { "cruiser", 5 }, { "battleship", 8 },
	{ "tracker", 10 }, { "destroyer", 12 }, { "reaper", 14 },
};

static double hours (Var &state, const Var &span)
{
	return lerpf (span.at (0).f (), span.at (1).f (), Rules::rand01 (state)) * 3600.0 / Defs::TIME_SPEED;
}

static double move_toward (double from, double to, double delta)
{
	return std::fabs (to - from) <= delta ? to : from + signf (to - from) * delta;
}

// ================================================================ Création

static Var pick_home (const Var &state);
static void claim (Var &p, long empire_id);

void setup (Var &state, double now)
{
	state["empires"] = A ();
	state["news"] = A ();
	state["empire_serial"] = 0;
	state["stats"]["empire_attacks"] = state ("stats").get ("empire_attacks", 0).i ();
	for (auto &p : state ("planets").arr ()) const_cast<Var &> (p)["empire_id"] = p.get ("empire_id", -1).i ();
	const Array &order = Defs::PERSONALITY_ORDER.arr ();
	for (long i = 0; i < Defs::EMPIRE_START_COUNT; i++) spawn (state, now, order[i % order.size ()].s (), true);
	state["empire_spawn_at"] = now + hours (state, Defs::EMPIRE_SPAWN_HOURS);
}

Var spawn (Var &state, double now, const std::string &personality, bool initial)
{
	Var home = pick_home (state);
	if (home.empty ()) return D ();
	long serial = state ("empire_serial").i ();
	state["empire_serial"] = serial + 1;
	long n_names = Defs::EMPIRE_NAMES.size ();
	std::string name = Defs::EMPIRE_NAMES.at ((int) (serial % n_names)).s () + (serial < n_names ? std::string () : fmt (" %d", { serial / n_names + 1 }));
	const Var &col = Defs::EMPIRE_COLORS.at ((int) (serial % Defs::EMPIRE_COLORS.size ()));
	const Var &d = Defs::PERSONALITIES (personality.c_str ());
	long lv = initial ? 2 : 1;
	Var fleet = D ({ { "fighter", 5 * lv + (personality == "conqueror" ? 8 : 0) } });
	if (initial || personality == "conqueror") fleet["corvette"] = 1 + (personality == "conqueror" ? 2 : 0);
	long id = Rules::new_id (state);
	double first = now + hours (state, d ("interval"));
	// (Color de Godot : composantes en float)
	Var e = D ({
		{ "id", id }, { "name", name }, { "color", A ({ (double) (float) col.at (0).f (), (double) (float) col.at (1).f (), (double) (float) col.at (2).f () }) },
		{ "personality", personality }, { "planets", A ({ home ("id").i () }) },
		{ "eco", lv + (personality == "explorer" ? 1 : 0) }, { "tech", lv },
		{ "defense", 1 + (personality == "defender" ? 2 : 0) },
		{ "wealth", initial ? 1500.0 : 600.0 }, { "wealth_at", now }, { "fleet", fleet },
		{ "relation", d ("relation").f () }, { "allied", false }, { "alliance_cd", 0.0 }, { "grudge", 0 },
		{ "intel_at", -1.0e12 }, { "last_attack_at", -1.0e12 }, { "founded_at", now },
		{ "next_action_at", first },
	});
	claim (home, id);
	state["empires"].append (e);
	return e;
}

// Planète libre la plus éloignée du joueur et des autres empires (jamais parmi les 6 plus proches).
static Var pick_home (const Var &state)
{
	Var player_home = state ("planets").at (0);
	if (state ("colonies").size () > 0) player_home = Rules::colony_planet (state, state ("colonies").at (0));
	Var best = D ();
	double best_d = -1.0;
	for (int i = 0; i < state ("planets").size (); i++)
	{
		const Var &p = state ("planets").at (i);
		if (i < 7 || p ("kind").sref () != "free" || p ("colony_id").i () >= 0) continue;
		double dmin = Rules::planet_distance (p, player_home);
		for (auto &e : state ("empires").arr ())
			dmin = minf (dmin, Rules::planet_distance (p, Rules::planet_by_id (state, e ("planets").at (0).i ())));
		if (dmin > best_d)
		{
			best_d = dmin;
			best = p;
		}
	}
	return best;
}

static void claim (Var &p, long empire_id)
{
	p["kind"] = "empire";
	p["empire_id"] = empire_id;
	p["garrison"] = D ();
	p["turrets"] = 0;
	p["loot"] = D ();
	p["regen_at"] = 0.0;
}

void spawn_event (Var &state, double t, Var &log)
{
	if (state ("empires").size () < Defs::EMPIRE_MAX)
	{
		const Array &order = Defs::PERSONALITY_ORDER.arr ();
		std::string personality = order[(long) (Rules::rand01 (state) * order.size ()) % order.size ()].s ();
		Var e = spawn (state, t, personality, false);
		if (!e.empty ())
		{
			Var home = Rules::planet_by_id (state, e ("planets").at (0).i ());
			news (state, log, fmt (tr ("Un nouvel empire apparaît : %s (%s) sur %s."), { tr (e ("name")), tr (Defs::PERSONALITIES (personality.c_str ()) ("name")), home ("name") }), t);
		}
	}
	state["empire_spawn_at"] = t + hours (state, Defs::EMPIRE_SPAWN_HOURS);
}

// ================================================================ Outils

Var by_id (const Var &state, long id)
{
	for (auto &e : state ("empires").arr ())
		if (e ("id").i () == id) return e;
	return D ();
}

Var of_planet (const Var &state, const Var &p) { return by_id (state, p.get ("empire_id", -1).i ()); }

bool is_home (const Var &state, const Var &p)
{
	Var e = of_planet (state, p);
	return !e.empty () && e ("planets").at (0).i () == p ("id").i ();
}

void relate (Var &e, double delta) { e["relation"] = clampf (e ("relation").f () + delta, -100.0, 100.0); }

void news (Var &state, Var &log, const std::string &text, double t, const std::string &kind)
{
	state["news"].push_front (D ({ { "text", text }, { "time", t } }));
	while (state ("news").size () > Defs::MAX_NEWS) state["news"].pop_back ();
	Sim::log_event (log, -1, kind, text, t);
}

static Var share (const Var &fleet, double ratio)
{
	Var out = D ();
	for (auto &p : fleet.dct ().items)
	{
		long n = (long) std::ceil (p.second.i () * ratio);
		if (n > 0) out[p.first] = mini (n, p.second.i ());
	}
	return out;
}

static double distance_to (const Var &state, const Var &e, const Var &p)
{
	double best = INF_F;
	for (auto &id : e ("planets").arr ()) best = minf (best, Rules::planet_distance (Rules::planet_by_id (state, id.i ()), p));
	return best;
}

static Var nearest_planet (const Var &state, const Var &e, const Var &p)
{
	Var best = D ();
	double best_d = INF_F;
	for (auto &id : e ("planets").arr ())
	{
		Var own = Rules::planet_by_id (state, id.i ());
		double d = Rules::planet_distance (own, p);
		if (d < best_d)
		{
			best_d = d;
			best = own;
		}
	}
	return best;
}

// ================================================================ Économie et puissance

double income (const Var &e)
{
	return (Defs::EMPIRE_BASE_INCOME + Defs::EMPIRE_ECO_INCOME * e ("eco").i ()) * (1.0 + 0.4 * (e ("planets").size () - 1));
}

void accrue (Var &e, double t)
{
	double dt = t - e ("wealth_at").f ();
	if (dt > 0.0)
	{
		e["wealth"] = e ("wealth").f () + income (e) * dt / 3600.0 * Defs::PROD_SPEED;
		e["wealth_at"] = t;
	}
}

double eco_cost (const Var &e) { return 400.0 * std::pow (1.6, (double) e ("eco").i ()); }
double tech_cost (const Var &e) { return 500.0 * std::pow (1.7, (double) e ("tech").i ()); }
double defense_cost (const Var &e) { return 300.0 * std::pow (1.5, (double) e ("defense").i ()); }
double colonize_cost (const Var &e) { return 4000.0 * std::pow (1.3, (double) (e ("planets").size () - 1)); }

double fleet_value (const Var &fleet)
{
	double v = 0.0;
	for (auto &p : fleet.dct ().items)
	{
		const Var &c = Defs::SHIPS (p.first) ("cost");
		v += p.second.i () * (c.get ("metal", 0).f () + c.get ("crystal", 0).f ());
	}
	return v;
}

double power (const Var &e)
{
	return e ("eco").i () * 8.0 + e ("tech").i () * 5.0 + e ("defense").i () * 4.0 + e ("planets").size () * 6.0 + fleet_value (e ("fleet")) / 2000.0;
}

Var stacks (const Var &e, const Var &ships, long turrets)
{
	double mult = 1.0 + 0.1 * e ("tech").i ();
	Var out = A ();
	for (auto &type : Defs::SHIP_ORDER.arr ())
	{
		long n = ships.get (type, 0).i ();
		if (n <= 0) continue;
		const Var &d = Defs::SHIPS (type);
		out.append (Combat::stack (type.s (), tr (d ("name")), n, d ("atk").f () * mult, d ("shield").f () * mult, d ("hull").f () * mult));
	}
	if (turrets > 0)
	{
		const Var &tur = Defs::PIRATE_TURRET;
		out.append (Combat::stack ("turret", tr ("Tourelle de défense"), turrets, tur ("atk").f () * mult * 1.2, tur ("shield").f () * mult * 1.2, tur ("hull").f () * mult * 1.2));
	}
	return out;
}

double strength (const Var &stacks_list)
{
	double s = 0.0;
	for (auto &st : stacks_list.arr ()) s += st ("count").i () * (st ("atk").f () * 3.0 + st ("hull").f () * 0.1 + st ("shield").f ());
	return s;
}

Var player_style (const Var &state)
{
	return D ({
		{ "aggression", state ("stats").get ("empire_attacks", 0).i () * 3.0 + state ("stats").get ("victories", 0).i () * 0.5 },
		{ "colonies", state ("colonies").size () },
		{ "power", Rules::player_power (state) },
	});
}

Var ranking (const Var &state)
{
	Array rows = { D ({ { "name", tr ("Vous") }, { "power", Rules::player_power (state) }, { "planets", state ("colonies").size () }, { "empire_id", -1 } }) };
	for (auto &e : state ("empires").arr ())
		rows.push_back (D ({ { "name", tr (e ("name")) }, { "power", power (e) }, { "planets", e ("planets").size () }, { "empire_id", e ("id").i () } }));
	std::stable_sort (rows.begin (), rows.end (), [] (const Var &a, const Var &b) { return a ("power").f () > b ("power").f (); });
	return Var::array_of (std::move (rows));
}

// ================================================================ Décisions

static Var weights (const Var &state, const Var &e, const Var &style, double t);
static std::string choose (Var &state, const Var &w);
static void build_fleet (Var &e);
static void colonize (Var &state, Var &e, Var target, double t, Var &log);
static void attack_pirates (Var &state, Var &e, Var target, double t, Var &log);
static void attack_player (Var &state, Var &e, Var colony, double t, Var &log);
static void spy_player (Var &state, Var &e, double t, Var &log);
static void attack_empire (Var &state, Var &e, Var target, double t, Var &log);
static void gift (Var &state, Var &e, double t, Var &log, Var &changed);

void act (Var &state, Var e, double t, Var &log, Var &changed)
{
	accrue (e, t);
	const Var &d = Defs::PERSONALITIES (e ("personality"));
	Var style = player_style (state);
	// l'opinion revient lentement vers sa valeur de départ ; les défenseurs se méfient des agresseurs
	e["relation"] = move_toward (e ("relation").f (), d ("relation").f (), 1.0);
	if (e ("personality").sref () == "defender" && style ("aggression").f () >= 6.0 && !e ("allied").b ()) relate (e, -1.0);
	std::string choice = choose (state, weights (state, e, style, t));
	if (debug) printf ("  [%s] %s : %s (richesse %d)\n", Fmt::dur (t - e ("founded_at").f ()).c_str (), e ("name").s ().c_str (), choice.c_str (), (int) e ("wealth").f ());
	if (choice == "eco")
	{
		e["wealth"] = e ("wealth").f () - eco_cost (e);
		e["eco"] = e ("eco").i () + 1;
	}
	else if (choice == "tech")
	{
		e["wealth"] = e ("wealth").f () - tech_cost (e);
		e["tech"] = e ("tech").i () + 1;
	}
	else if (choice == "defense")
	{
		e["wealth"] = e ("wealth").f () - defense_cost (e);
		e["defense"] = e ("defense").i () + 1;
	}
	else if (choice == "fleet") build_fleet (e);
	else if (choice == "colonize") colonize (state, e, colony_target (state, e, t), t, log);
	else if (choice == "pirates") attack_pirates (state, e, pirate_target (state, e), t, log);
	else if (choice == "attack") attack_player (state, e, attack_target (state, e, t), t, log);
	else if (choice == "spy") spy_player (state, e, t, log);
	else if (choice == "war") attack_empire (state, e, war_target (state, e, t), t, log);
	if (e ("allied").b ())
	{
		const std::string &pers = e ("personality").sref ();
		if (e ("relation").f () < -10.0)
		{
			e["allied"] = false;
			e["alliance_cd"] = t + Defs::ALLIANCE_COOLDOWN;
			news (state, log, fmt (tr ("%s rompt son alliance avec vous."), { tr (e ("name")) }), t, "raid");
		}
		else if ((pers == "explorer" || pers == "colonist") && Rules::rand01 (state) < 0.25) gift (state, e, t, log, changed);
	}
	e["next_action_at"] = t + hours (state, d ("interval"));
	changed[-1] = true;
}

static Var weights (const Var &state, const Var &e, const Var &style, double t)
{
	const Var &base = Defs::PERSONALITIES (e ("personality")) ("weights");
	double wealth = e ("wealth").f ();
	double mine = power (e);
	double aggression = style ("aggression").f ();
	const std::string &pers = e ("personality").sref ();
	Var w = D ();
	for (const char *a : ACTIONS) w[a] = 0.0;
	if (wealth >= eco_cost (e)) w["eco"] = base ("eco").f ();
	if (wealth >= tech_cost (e)) w["tech"] = base ("tech").f ();
	if (wealth >= defense_cost (e))
	{
		w["defense"] = base ("defense").f ();
		if (pers == "defender") w["defense"] = w ("defense").f () * (1.0 + 0.2 * minf (10.0, aggression));
	}
	if (wealth >= 1400.0)
	{
		w["fleet"] = base ("fleet").f ();
		if (pers == "conqueror" && aggression >= 6.0) w["fleet"] = w ("fleet").f () * 1.5;
	}
	double colonize_cd = pers == "colonist" ? Defs::COLONIST_COLONIZE_COOLDOWN : Defs::EMPIRE_COLONIZE_COOLDOWN;
	if (t - e.get ("last_colonize_at", -1.0e12).f () >= colonize_cd && wealth >= colonize_cost (e) && e ("tech").i () >= 2
		&& can_colonize (e) && !colony_target (state, e, t).empty ())
	{
		w["colonize"] = base ("colonize").f ();
		if (pers == "colonist") w["colonize"] = w ("colonize").f () * (1.0 + 0.3 * style ("colonies").i ());
	}
	if (!pirate_target (state, e).empty ()) w["pirates"] = base ("pirates").f ();
	if (!attack_target (state, e, t).empty ())
	{
		w["attack"] = base ("attack").f ();
		if (pers == "conqueror" && style ("power").f () < mine) w["attack"] = w ("attack").f () * 1.6;
	}
	if (!e ("allied").b () && state ("colonies").size () > 0)
	{
		w["spy"] = base ("spy").f ();
		if (pers == "explorer" && style ("power").f () > mine) w["spy"] = w ("spy").f () * 1.5;
	}
	if (!war_target (state, e, t).empty ()) w["war"] = base.get ("war", 0.0).f ();
	return w;
}

static std::string choose (Var &state, const Var &w)
{
	double total = 0.0;
	for (const char *a : ACTIONS) total += w (a).f ();
	if (total <= 0.0) return "";
	double r = Rules::rand01 (state) * total;
	std::string last;
	for (const char *a : ACTIONS)
	{
		if (w (a).f () <= 0.0) continue;
		last = a;
		r -= w (a).f ();
		if (r <= 0.0) return a;
	}
	return last;
}

static bool buy_ships (Var &e, const std::string &type, double amount)
{
	const Var &c = Defs::SHIPS (type.c_str ()) ("cost");
	double unit = c.get ("metal", 0).f () + c.get ("crystal", 0).f ();
	long n = (long) (amount / unit);
	if (n <= 0) return false;
	e["fleet"][Var (type)] = e ("fleet").get (type, 0).i () + n;
	e["wealth"] = e ("wealth").f () - n * unit;
	return true;
}

static void build_fleet (Var &e)
{
	std::vector<std::string> types;
	for (auto &tier : FLEET_TIERS)
		if (e ("tech").i () >= tier.second) types.push_back (tier.first);
	// budget réparti sur les 4 modèles les plus avancés accessibles
	if (types.size () > 4) types.erase (types.begin (), types.end () - 4);
	double budget = e ("wealth").f () * 0.6;
	bool bought = false;
	for (auto &type : types) bought = buy_ships (e, type, budget / types.size ()) || bought;
	// parts trop petites pour un seul vaisseau : tout le budget sur le modèle le moins cher
	if (!bought) buy_ships (e, types[0], budget);
}

bool can_colonize (const Var &e)
{
	long max_planets = Defs::EMPIRE_MAX_PLANETS + (e ("personality").sref () == "colonist" ? 1 : 0);
	return e ("planets").size () < max_planets;
}

Var colony_target (const Var &state, const Var &e, double t)
{
	Var best = D ();
	double best_d = INF_F;
	for (auto &p : state ("planets").arr ())
	{
		const std::string &kind = p ("kind").sref ();
		bool open = kind == "free" || (kind == "pirate" && p ("garrison").empty () && p ("turrets").i () == 0 && p ("regen_at").f () > t);
		if (!open || p ("colony_id").i () >= 0) continue;
		double d = distance_to (state, e, p);
		if (d < best_d)
		{
			best_d = d;
			best = p;
		}
	}
	return best;
}

static void colonize (Var &state, Var &e, Var target, double t, Var &log)
{
	if (target.empty () || !can_colonize (e)) return;
	e["wealth"] = e ("wealth").f () - colonize_cost (e);
	e["last_colonize_at"] = t;
	claim (target, e ("id").i ());
	e["planets"].append (target ("id").i ());
	news (state, log, fmt (tr ("%s colonise %s."), { tr (e ("name")), target ("name") }), t);
}

Var pirate_target (const Var &state, const Var &e)
{
	double fleet_s = strength (stacks (e, e ("fleet"), 0));
	Var best = D ();
	double best_d = INF_F;
	for (auto &p : state ("planets").arr ())
	{
		if (p ("kind").sref () != "pirate" || (p ("garrison").empty () && p ("turrets").i () == 0)) continue;
		if (strength (Combat::pirate_stacks (p ("level").i (), p ("garrison"), p ("turrets").i ())) * 1.5 >= fleet_s) continue;
		double d = distance_to (state, e, p);
		if (d < best_d)
		{
			best_d = d;
			best = p;
		}
	}
	return best;
}

static void attack_pirates (Var &state, Var &e, Var target, double t, Var &log)
{
	if (target.empty ()) return;
	Sim::regen_planet (target, t);
	Var att = stacks (e, e ("fleet"), 0);
	Var def = Combat::pirate_stacks (target ("level").i (), target ("garrison"), target ("turrets").i ());
	Var result = Combat::resolve (att, def);
	e["fleet"] = Combat::survivors (att);
	target["garrison"] = Combat::survivors (def);
	long turrets_left = 0;
	for (auto &s : def.arr ())
		if (s ("key").sref () == "turret") turrets_left = s ("count").i ();
	target["turrets"] = turrets_left;
	target["regen_at"] = t + Defs::PIRATE_REGEN_SECONDS;
	if (result ("winner").sref () == "attacker")
	{
		double gain = 0.0;
		Var loot = target ("loot");
		for (auto &k : loot.keys ())
		{
			double take = std::floor (loot (k).f () * 0.5);
			loot[k] = loot (k).f () - take;
			gain += take;
		}
		e["wealth"] = e ("wealth").f () + gain;
		news (state, log, fmt (tr ("%s écrase l'avant-poste pirate de %s."), { tr (e ("name")), target ("name") }), t);
	}
	else news (state, log, fmt (tr ("%s est repoussé par les pirates de %s."), { tr (e ("name")), target ("name") }), t);
}

Var attack_target (const Var &state, const Var &e, double t)
{
	if (e ("allied").b () || t - e ("last_attack_at").f () < Defs::EMPIRE_ATTACK_COOLDOWN || t - e ("intel_at").f () > Defs::EMPIRE_INTEL_TTL) return D ();
	double limit = e ("personality").sref () == "defender" ? -30.0 : 10.0;
	if (e ("relation").f () >= limit) return D ();
	for (auto &f : state ("fleets").arr ())
		if (f.get ("owner", -1).i () == e ("id").i ()) return D ();
	double fleet_s = strength (stacks (e, share (e ("fleet"), 0.7), 0));
	Var best = D ();
	double best_s = INF_F;
	for (auto &c : state ("colonies").arr ())
	{
		if (Rules::hq_level (c) < Defs::EMPIRE_ATTACK_MIN_HQ) continue;
		double def_s = strength (Combat::colony_defense_stacks (state, c));
		if (def_s < best_s)
		{
			best_s = def_s;
			best = c;
		}
	}
	if (best.empty () || fleet_s < best_s * 1.2 + 1.0) return D ();
	return best;
}

static void attack_player (Var &state, Var &e, Var colony, double t, Var &log)
{
	if (colony.empty ()) return;
	Var target = Rules::colony_planet (state, colony);
	Var ships = share (e ("fleet"), 0.7);
	double speed = INF_F;
	Var fleet = e ("fleet");
	for (auto &p : ships.dct ().items)
	{
		fleet[p.first] = fleet (p.first).i () - p.second.i ();
		if (fleet (p.first).i () <= 0) fleet.erase (p.first);
		speed = minf (speed, Defs::SHIPS (p.first) ("speed").f ());
	}
	speed *= 1.0 + 0.1 * e ("tech").i ();
	Var origin = nearest_planet (state, e, target);
	double duration = maxf (60.0, Rules::planet_distance (origin, target) / speed * 3600.0 / Defs::TIME_SPEED);
	state["fleets"].append (D ({
		{ "id", Rules::new_id (state) }, { "owner", e ("id").i () }, { "mission", "attack" }, { "origin_colony", -1 },
		{ "origin_planet", origin ("id").i () }, { "target_planet", target ("id").i () }, { "ships", ships }, { "cargo", D () },
		{ "depart_at", t }, { "arrive_at", t + duration }, { "return_at", 0.0 }, { "phase", "out" },
	}));
	e["last_attack_at"] = t;
	news (state, log, fmt (tr ("Alerte : une flotte de %s fait route vers %s (arrivée dans %s)."), { tr (e ("name")), colony ("name"), Fmt::dur (duration) }), t, "raid");
}

static void spy_player (Var &state, Var &e, double t, Var &log)
{
	e["intel_at"] = t;
	if (Rules::rand01 (state) < 0.5)
	{
		const Array &cols = state ("colonies").arr ();
		const Var &c = cols[(long) (Rules::rand01 (state) * cols.size ()) % cols.size ()];
		news (state, log, fmt (tr ("Une sonde de %s a été repérée au-dessus de %s."), { tr (e ("name")), c ("name") }), t);
	}
}

static void gift (Var &state, Var &e, double t, Var &log, Var &changed)
{
	double amount = std::floor (e ("wealth").f () * 0.05);
	if (amount < 100.0 || state ("colonies").empty ()) return;
	Var c = state ("colonies").at (0);
	Var g = D ({ { "metal", std::floor (amount * 0.4) }, { "crystal", std::floor (amount * 0.3) }, { "hydrogen", std::floor (amount * 0.15) }, { "biomass", std::floor (amount * 0.15) } });
	e["wealth"] = e ("wealth").f () - amount;
	Rules::add_resources (c, g);
	changed[Var (c ("id").i ())] = true;
	news (state, log, fmt (tr ("Cadeau de votre allié %s : %s"), { tr (e ("name")), Fmt::cost (g) }), t);
}

// ================================================================ Guerres entre empires

static Var planet_defense (const Var &e, bool home)
{
	return stacks (e, home ? share (e ("fleet"), 0.5) : D (), roundi (e ("defense").i () * (home ? 1.0 : 0.4)));
}

Var war_target (const Var &state, const Var &e, double t)
{
	if (e ("fleet").empty () || t - e.get ("last_war_at", -1.0e12).f () < Defs::EMPIRE_WAR_COOLDOWN) return D ();
	double fleet_s = strength (stacks (e, share (e ("fleet"), 0.7), 0));
	Var best = D ();
	double best_d = INF_F;
	for (auto &other : state ("empires").arr ())
	{
		if (other ("id").i () == e ("id").i ()) continue;
		for (auto &id : other ("planets").arr ())
		{
			Var p = Rules::planet_by_id (state, id.i ());
			bool home = other ("planets").at (0).i () == id.i ();
			if (strength (planet_defense (other, home)) * 1.3 >= fleet_s) continue;
			double d = distance_to (state, e, p);
			if (d < best_d)
			{
				best_d = d;
				best = p;
			}
		}
	}
	return best;
}

static void apply_losses (Var fleet, const Var &sent, const Var &kept)
{
	for (auto &p : sent.dct ().items)
	{
		fleet[p.first] = fleet.get (p.first, 0).i () - (p.second.i () - kept.get (p.first, 0).i ());
		if (fleet (p.first).i () <= 0) fleet.erase (p.first);
	}
}

Var near_player (const Var &state, const Var &p)
{
	Var best = D ();
	double best_d = Defs::EMPIRE_NEAR_DISTANCE;
	for (auto &c : state ("colonies").arr ())
	{
		double d = Rules::planet_distance (Rules::colony_planet (state, c), p);
		if (d < best_d)
		{
			best_d = d;
			best = c;
		}
	}
	return best;
}

static void attack_empire (Var &state, Var &e, Var target, double t, Var &log)
{
	if (target.empty ()) return;
	Var foe = of_planet (state, target);
	accrue (foe, t);
	bool home = foe ("planets").at (0).i () == target ("id").i ();
	Var ships = share (e ("fleet"), 0.7);
	Var garrison = home ? share (foe ("fleet"), 0.5) : D ();
	Var att = stacks (e, ships, 0);
	Var def = stacks (foe, garrison, roundi (foe ("defense").i () * (home ? 1.0 : 0.4)));
	Var result = Combat::resolve (att, def);
	e["last_war_at"] = t;
	apply_losses (e ("fleet"), ships, Combat::survivors (att));
	apply_losses (foe ("fleet"), garrison, Combat::survivors (def));
	std::string text;
	const std::string &pers = e ("personality").sref ();
	if (result ("winner").sref () == "attacker")
	{
		double take = std::floor (foe ("wealth").f () * 0.15);
		foe["wealth"] = foe ("wealth").f () - take;
		e["wealth"] = e ("wealth").f () + take;
		if (!home && (pers == "conqueror" || pers == "colonist"))
		{
			foe["planets"].erase (Var (target ("id").i ()));
			claim (target, e ("id").i ());
			e["planets"].append (target ("id").i ());
			text = fmt (tr ("%s conquiert %s, colonie de %s !"), { tr (e ("name")), target ("name"), tr (foe ("name")) });
		}
		else text = fmt (tr ("%s pille %s (%s)."), { tr (e ("name")), target ("name"), tr (foe ("name")) });
	}
	else text = fmt (tr ("%s échoue à prendre %s à %s."), { tr (e ("name")), target ("name"), tr (foe ("name")) });
	Var near = near_player (state, target);
	bool allied = foe ("allied").b ();
	if (near.empty () && !allied)
	{
		news (state, log, text, t);
		return;
	}
	// près du joueur ou chez un allié : alerte et rapport d'observation avec cinématique
	std::string where = !near.empty () ? fmt (tr ("près de %s"), { near ("name") }) : fmt (tr ("chez votre allié %s"), { tr (foe ("name")) });
	news (state, log, fmt (tr ("Bataille %s : %s"), { where, text }), t, "raid");
	Var lines = A ({ fmt (tr ("Vos capteurs ont suivi une bataille %s."), { where }),
		fmt (tr ("Attaquant : %s (%s)"), { tr (e ("name")), tr (Defs::PERSONALITIES (e ("personality")) ("name")) }),
		fmt (tr ("Défenseur : %s (%s) sur %s"), { tr (foe ("name")), tr (Defs::PERSONALITIES (foe ("personality")) ("name")), target ("name") }),
		fmt (tr ("Rounds : %d"), { result ("rounds").i () }), "", fmt (tr ("Forces de %s :"), { tr (e ("name")) }) });
	for (auto &l : Combat::summary_lines (att).arr ()) lines.append (l);
	lines.append (fmt (tr ("Forces de %s :"), { tr (foe ("name")) }));
	for (auto &l : Combat::summary_lines (def).arr ()) lines.append (l);
	lines.append ("");
	lines.append (text);
	Var battle = Combat::record (result, "pirate", "pirate", target ("name").s ());
	battle["names"] = D ({ { "att", D ({ { "name", e ("name") }, { "color", e ("color") } }) }, { "def", D ({ { "name", foe ("name") }, { "color", foe ("color") } }) } });
	Sim::add_report (state, "watch", fmt (tr ("Bataille observée : %s contre %s"), { tr (e ("name")), tr (foe ("name")) }), lines, t, battle);
}

// ================================================================ Flottes d'empire

void fleet_arrive (Var &state, Var &f, double t, Var &log, Var &changed)
{
	Var e = by_id (state, f ("owner").i ());
	Var target = Rules::planet_by_id (state, f ("target_planet").i ());
	Var colony = Rules::colony_by_id (state, target.get ("colony_id", -1).i ());
	if (e.empty () || colony.empty () || e ("allied").b ()) return;
	long cid = colony ("id").i ();
	Var att = stacks (e, f ("ships"), 0);
	Var def = Combat::colony_defense_stacks (state, colony);
	Var result = Combat::resolve (att, def);
	f["ships"] = Combat::survivors (att);
	colony["ships"] = Combat::survivors (def);
	for (auto &s : def.arr ())
		if (s ("key").sref () == "turret" && s ("count").i () == 0)
		{
			Var tb = Rules::building (colony, s ("bid").i ());
			if (!tb.empty ()) tb["damaged"] = true;
		}
	Var lines = A ({ fmt (tr ("La flotte de %s attaque %s !"), { tr (e ("name")), colony ("name") }), fmt (tr ("Rounds : %d"), { result ("rounds").i () }), "", tr ("Assaillants :") });
	for (auto &l : Combat::summary_lines (att).arr ()) lines.append (l);
	lines.append (tr ("Vos défenses :"));
	for (auto &l : Combat::summary_lines (def).arr ()) lines.append (l);
	std::string title;
	if (result ("winner").sref () == "attacker")
	{
		double capacity = 0.0;
		for (auto &p : f ("ships").dct ().items) capacity += p.second.i () * Defs::SHIPS (p.first) ("cargo").f ();
		Var res = colony ("resources");
		double wanted = 0.0;
		for (auto &r : Defs::RES.arr ()) wanted += std::floor (res.get (r, 0.0).f () * 0.2);
		double ratio = (wanted <= capacity || wanted <= 0.0) ? 1.0 : capacity / wanted;
		Var loot = D ();
		for (auto &r : Defs::RES.arr ())
		{
			double take = std::floor (res.get (r, 0.0).f () * 0.2 * ratio);
			loot[r] = take;
			res[r] = res.get (r, 0.0).f () - take;
		}
		f["cargo"] = loot;
		Array candidates;
		for (auto &b : colony ("buildings").values ())
			if (b ("level").i () > 0 && !b.get ("damaged", false).b ()) candidates.push_back (b);
		if (!candidates.empty ())
		{
			Var hit = candidates[(long) (Rules::rand01 (state) * candidates.size ()) % candidates.size ()];
			hit["damaged"] = true;
			lines.append (fmt (tr ("Bâtiment endommagé : %s"), { tr (Defs::BUILDINGS (hit ("type")) ("name")) }));
		}
		lines.append ("");
		lines.append (fmt (tr ("Les assaillants ont pillé : %s"), { Fmt::cost (loot) }));
		title = fmt (tr ("Attaque de %s : %s pillée"), { tr (e ("name")), colony ("name") });
	}
	else
	{
		state["stats"]["raids_repelled"] = state ("stats") ("raids_repelled").i () + 1;
		Var salvage = Rules::multiply (Combat::losses_value (att), 0.3);
		Rules::add_resources (colony, salvage);
		lines.append ("");
		lines.append (fmt (tr ("ATTAQUE REPOUSSÉE ! Épaves récupérées : %s"), { Fmt::cost (salvage) }));
		title = fmt (tr ("Attaque de %s repoussée sur %s"), { tr (e ("name")), colony ("name") });
		if (e ("personality").sref () == "conqueror") relate (e, 5.0);
	}
	Var battle = Combat::record (result, "pirate", "player", colony ("name").s ());
	Var names = D ();
	names[battle ("attacker") ("side").sref () != "player" ? "att" : "def"] = D ({ { "name", e ("name") }, { "color", e ("color") } });
	battle["names"] = names;
	battle["colony_id"] = cid;
	battle["pillage"] = result ("winner").sref () == "attacker";
	Sim::add_report (state, "raid", title, lines, t, battle);
	Sim::log_event (log, cid, "raid", title, t);
	log[-1]["event"] = "raid";
	log[-1]["battle"] = battle;
	changed[Var (cid)] = true;
	changed[-1] = true;
}

void fleet_home (Var &state, const Var &f)
{
	Var e = by_id (state, f ("owner").i ());
	if (e.empty ()) return;
	for (auto &p : f ("ships").dct ().items) e["fleet"][p.first] = e ("fleet").get (p.first, 0).i () + p.second.i ();
	for (auto &p : f ("cargo").dct ().items) e["wealth"] = e ("wealth").f () + p.second.f ();
}

// ================================================================ Actions du joueur

void player_attack (Var &state, Var &f, Var &target, double t, Var &log)
{
	Var e = of_planet (state, target);
	if (e.empty ())
	{
		Sim::log_event (log, -1, "fleet", fmt (tr ("Aucune cible hostile sur %s"), { target ("name") }), t);
		return;
	}
	accrue (e, t);
	bool home = e ("planets").at (0).i () == target ("id").i ();
	long turrets = roundi (e ("defense").i () * (home ? 1.0 : 0.4));
	Var garrison = home ? share (e ("fleet"), 0.5) : D ();
	Var att = Combat::fleet_stacks (state, f ("ships"));
	Var def = stacks (e, garrison, turrets);
	Var result = Combat::resolve (att, def);
	f["ships"] = Combat::survivors (att);
	Var kept = Combat::survivors (def);
	Var fleet = e ("fleet");
	for (auto &p : garrison.dct ().items)
	{
		fleet[p.first] = fleet.get (p.first, 0).i () - (p.second.i () - kept.get (p.first, 0).i ());
		if (fleet (p.first).i () <= 0) fleet.erase (p.first);
	}
	long turrets_left = 0;
	for (auto &s : def.arr ())
		if (s ("key").sref () == "turret") turrets_left = s ("count").i ();
	Var lines = A ({ fmt (tr ("Cible : %s (%s, %s)"), { target ("name"), tr (e ("name")), tr (Defs::PERSONALITIES (e ("personality")) ("name")) }), fmt (tr ("Rounds : %d"), { result ("rounds").i () }), "", tr ("Vos forces :") });
	for (auto &l : Combat::summary_lines (att).arr ()) lines.append (l);
	lines.append (tr ("Défenseurs :"));
	for (auto &l : Combat::summary_lines (def).arr ()) lines.append (l);
	std::string title;
	if (result ("winner").sref () == "attacker")
	{
		state["stats"]["victories"] = state ("stats") ("victories").i () + 1;
		double take = minf (e ("wealth").f () * 0.1, Rules::cargo_capacity (state, f ("ships")));
		e["wealth"] = e ("wealth").f () - take;
		Var loot = D ({ { "metal", std::floor (take * 0.4) }, { "crystal", std::floor (take * 0.3) }, { "hydrogen", std::floor (take * 0.15) }, { "biomass", std::floor (take * 0.15) } });
		Var cargo = f ("cargo");
		if (!cargo.is_dict ()) { cargo = D (); f["cargo"] = cargo; }
		for (auto &p : loot.dct ().items) cargo[p.first] = cargo.get (p.first, 0.0).f () + p.second.f ();
		lines.append ("");
		lines.append (fmt (tr ("VICTOIRE ! Butin : %s"), { Fmt::cost (loot) }));
		if (!home)
		{
			target["regen_at"] = t + Defs::PIRATE_REGEN_SECONDS;
			lines.append (fmt (tr ("La colonie est sans défense : elle peut être conquise pendant %s."), { Fmt::dur (Defs::PIRATE_REGEN_SECONDS) }));
		}
		title = fmt (tr ("Victoire sur %s (%s)"), { target ("name"), tr (e ("name")) });
	}
	else if (result ("winner").sref () == "defender")
	{
		state["stats"]["defeats"] = state ("stats") ("defeats").i () + 1;
		lines.append ("");
		lines.append (tr ("DÉFAITE. Votre flotte a été détruite."));
		title = fmt (tr ("Défaite sur %s (%s)"), { target ("name"), tr (e ("name")) });
	}
	else
	{
		lines.append ("");
		lines.append (tr ("MATCH NUL. Vos survivants rentrent à la base."));
		title = fmt (tr ("Combat indécis sur %s (%s)"), { target ("name"), tr (e ("name")) });
	}
	// Étoile de la mort : les installations de la planète sont rasées (défenses et économie de l'empire)
	bool superlaser = Sim::fire_superlaser (state, f, lines, target ("name").s ());
	if (superlaser)
	{
		turrets_left = 0;
		long lost_def = home ? 2 : 1;
		e["defense"] = maxi (0, e ("defense").i () - lost_def);
		e["eco"] = maxi (1, e ("eco").i () - 1);
		lines.append (fmt (tr ("%s perd 1 niveau d'économie et %d de défense."), { tr (e ("name")), lost_def }));
		if (!home) target["regen_at"] = t + Defs::PIRATE_REGEN_SECONDS;
	}
	Sim::debris_lines (lines, target, Rules::add_debris (target, att, def));
	target["spy"] = D ({ { "time", t }, { "garrison", kept.duplicate () }, { "turrets", turrets_left }, { "loot", D () } });
	// conséquences diplomatiques
	relate (e, -40.0);
	e["grudge"] = e ("grudge").i () + 1;
	state["stats"]["empire_attacks"] = state ("stats").get ("empire_attacks", 0).i () + 1;
	for (auto &other : state ("empires").arr ())
	{
		if (other ("id").i () == e ("id").i ()) continue;
		Var o = other;
		if (o ("personality").sref () == "defender") relate (o, -10.0);
		else if (o ("personality").sref () == "conqueror") relate (o, 5.0);
	}
	Var battle = Combat::record (result, "player", "pirate", target ("name").s ());
	Var names = D ();
	names[battle ("attacker") ("side").sref () != "player" ? "att" : "def"] = D ({ { "name", e ("name") }, { "color", e ("color") } });
	battle["names"] = names;
	battle["superlaser"] = superlaser;
	Sim::add_report (state, "combat", title, lines, t, battle);
	Sim::log_event (log, -1, "combat", title, t);
}

void lose_planet (Var &state, Var &p, double t, Var &log)
{
	Var e = of_planet (state, p);
	p["empire_id"] = -1;
	if (e.empty ()) return;
	accrue (e, t);
	e["planets"].erase (Var (p ("id").i ()));
	relate (e, -20.0);
	news (state, log, fmt (tr ("%s perd la colonie de %s."), { tr (e ("name")), p ("name") }), t);
}

double alliance_score (const Var &state, const Var &e)
{
	Var style = player_style (state);
	double ratio = style ("power").f () / maxf (1.0, power (e));
	double score = Defs::PERSONALITIES (e ("personality")) ("openness").f () + e ("relation").f () - 30.0 * e ("grudge").i ();
	const std::string &pers = e ("personality").sref ();
	if (pers == "defender") score += minf (30.0, 20.0 * (ratio - 1.0)) - 2.0 * style ("aggression").f ();
	else if (pers == "conqueror") score += 25.0 * (ratio - 1.0);
	else if (pers == "explorer")
	{
		score += 10.0 * (ratio - 1.0);
		if (style ("aggression").f () < 3.0) score += 10.0;
	}
	else if (pers == "colonist")
	{
		score += 10.0 * (ratio - 1.0);
		if (style ("colonies").i () >= e ("planets").size ()) score -= 15.0;
	}
	return score;
}

std::string check_proposal (const Var &e, double t)
{
	if (e ("allied").b ()) return tr ("Déjà allié.");
	if (t < e ("alliance_cd").f ()) return fmt (tr ("Nouvelle proposition possible dans %s."), { Fmt::dur (e ("alliance_cd").f () - t) });
	return "";
}

bool propose_alliance (Var &state, Var &e, double t, Var &log)
{
	if (alliance_score (state, e) >= Defs::ALLIANCE_THRESHOLD)
	{
		e["allied"] = true;
		relate (e, 20.0);
		news (state, log, fmt (tr ("%s accepte votre alliance !"), { tr (e ("name")) }), t, "colony");
		return true;
	}
	relate (e, -3.0);
	e["alliance_cd"] = t + Defs::ALLIANCE_COOLDOWN;
	news (state, log, fmt (tr ("%s refuse votre proposition d'alliance."), { tr (e ("name")) }), t, "error");
	return false;
}

void break_alliance (Var &state, Var &e, double t, Var &log)
{
	e["allied"] = false;
	e["alliance_cd"] = t + Defs::ALLIANCE_COOLDOWN;
	relate (e, -50.0);
	for (auto &other : state ("empires").arr ())
	{
		Var o = other;
		if (o ("id").i () != e ("id").i () && o ("personality").sref () == "defender") relate (o, -10.0);
	}
	news (state, log, fmt (tr ("Vous rompez votre alliance avec %s."), { tr (e ("name")) }), t, "raid");
}
}
