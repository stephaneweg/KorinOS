// combat.cpp -- porté de scripts/core/combat.gd.
#include "core/combat.h"
#include "core/rules.h"

namespace Combat {

Var stack (const std::string &key, const std::string &name, long count, double atk, double shield, double hull)
{
	return D ({ { "key", key }, { "name", name }, { "count", count }, { "start", count }, { "atk", atk }, { "shield", shield },
		{ "hull", maxf (1.0, hull) }, { "hp", maxf (1.0, hull) * count } });
}

Var fleet_stacks (const Var &state, const Var &ships, double defense_mult)
{
	Var out = A ();
	for (auto &type : Defs::SHIP_ORDER.arr ())
	{
		long n = ships.get (type, 0).i ();
		if (n <= 0) continue;
		Var s = Rules::ship_stats (state, type.s ());
		out.append (stack (type.s (), tr (Defs::SHIPS (type) ("name")), n, s ("atk").f (), s ("shield").f () * defense_mult, s ("hull").f () * defense_mult));
	}
	return out;
}

Var colony_defense_stacks (const Var &state, const Var &colony)
{
	double mult = 1.0 + 0.15 * Rules::level_of (colony, "shield");
	Var out = fleet_stacks (state, colony ("ships"), mult);
	for (auto &b : Rules::buildings_of (colony, "turret"))
	{
		long lvl = b ("level").i ();
		if (lvl <= 0) continue;
		Var s = Rules::turret_stats (state, lvl);
		double dmg = b.get ("damaged", false).b () ? 0.5 : 1.0;
		Var st = stack ("turret", fmt (tr ("Tourelle niv. %d"), { lvl }), 1, s ("atk").f () * dmg, s ("shield").f () * mult, s ("hull").f () * mult);
		st["bid"] = b ("id").i ();
		out.append (st);
	}
	return out;
}

Var pirate_stacks (long level, const Var &garrison, long turrets)
{
	double tech = 1.0 + 0.08 * level;
	Var out = A ();
	for (auto &type : Defs::SHIP_ORDER.arr ())
	{
		long n = garrison.get (type, 0).i ();
		if (n <= 0) continue;
		const Var &d = Defs::SHIPS (type);
		out.append (stack (type.s (), tr (d ("name")), n, d ("atk").f () * tech, d ("shield").f () * tech, d ("hull").f () * tech));
	}
	if (turrets > 0)
	{
		const Var &t = Defs::PIRATE_TURRET;
		out.append (stack ("turret", tr (t ("name")), turrets, t ("atk").f () * tech, t ("shield").f () * tech, t ("hull").f () * tech));
	}
	return out;
}

long alive (const Var &stacks)
{
	long n = 0;
	for (auto &s : stacks.arr ()) n += s ("count").i ();
	return n;
}

double damage (const Var &stacks)
{
	double d = 0.0;
	for (auto &s : stacks.arr ()) d += s ("count").i () * s ("atk").f ();
	return d * DAMAGE_MULT;
}

double rapid_fire (const std::string &attacker_key, const std::string &target_key)
{
	const Var &rapid = Defs::SHIPS (attacker_key.c_str ()) ("rapid");
	return rapid.get (target_key, rapid.get ("*", 1.0)).f ();
}

// Dégâts reçus par chaque pile de targets : chaque pile de shooters répartit ses tirs au prorata de la coque restante.
static std::vector<double> incoming (const Var &shooters, const Var &targets)
{
	std::vector<double> out (targets.size (), 0.0);
	double total = 0.0;
	for (auto &s : targets.arr ())
		if (s ("count").i () > 0) total += s ("hp").f ();
	if (total <= 0.0) return out;
	for (auto &a : shooters.arr ())
	{
		double d = a ("count").i () * a ("atk").f () * DAMAGE_MULT;
		if (d <= 0.0) continue;
		for (int i = 0; i < targets.size (); i++)
		{
			const Var &s = targets.at (i);
			if (s ("count").i () > 0) out[i] += d * s ("hp").f () / total * rapid_fire (a ("key").s (), s ("key").s ());
		}
	}
	return out;
}

// Applique les dégâts reçus (le bouclier absorbe, 10 % passent toujours) ; rend le total infligé.
static double apply_damage (Var &stacks, const std::vector<double> &inc)
{
	double sum = 0.0;
	for (int i = 0; i < stacks.size (); i++)
	{
		Var s = stacks.at (i);
		double share = inc[i];
		if (s ("count").i () <= 0 || share <= 0.0) continue;
		sum += share;
		double absorbed = s ("count").i () * s ("shield").f ();
		double eff = maxf (share * 0.1, share - absorbed);
		s["hp"] = maxf (0.0, s ("hp").f () - eff);
		s["count"] = s ("hp").f () <= 0.001 ? 0L : ceili (s ("hp").f () / s ("hull").f () - 0.0001);
	}
	return sum;
}

static Var counts (const Var &stacks)
{
	Var out = A ();
	for (auto &s : stacks.arr ()) out.append (s ("count").i ());
	return out;
}

static Var snapshot (const Var &att, const Var &def, double att_dmg, double def_dmg)
{
	return D ({ { "att", counts (att) }, { "def", counts (def) }, { "att_dmg", att_dmg }, { "def_dmg", def_dmg } });
}

Var resolve (Var att, Var def)
{
	long rounds = 0;
	Var history = A ({ snapshot (att, def, 0.0, 0.0) });
	for (int i = 0; i < MAX_ROUNDS; i++)
	{
		if (alive (att) == 0 || alive (def) == 0) break;
		auto to_def = incoming (att, def);
		auto to_att = incoming (def, att);
		double da = apply_damage (def, to_def);
		double dd = apply_damage (att, to_att);
		rounds++;
		history.append (snapshot (att, def, da, dd));
	}
	bool a_alive = alive (att) > 0, d_alive = alive (def) > 0;
	std::string winner = "draw";
	if (a_alive && !d_alive) winner = "attacker";
	else if (d_alive && !a_alive) winner = "defender";
	return D ({ { "winner", winner }, { "rounds", rounds }, { "attacker", att }, { "defender", def }, { "history", history } });
}

static Var units (const Var &stacks)
{
	Var out = A ();
	for (auto &s : stacks.arr ()) out.append (D ({ { "key", s ("key") }, { "name", s ("name") }, { "start", s ("start").i () } }));
	return out;
}

Var record (const Var &result, const std::string &attacker_side, const std::string &defender_side, const std::string &place)
{
	return D ({
		{ "place", place },
		{ "winner", result ("winner") },
		{ "attacker", D ({ { "side", attacker_side }, { "units", units (result ("attacker")) } }) },
		{ "defender", D ({ { "side", defender_side }, { "units", units (result ("defender")) } }) },
		{ "rounds", result ("history") },
	});
}

Var survivors (const Var &stacks)
{
	Var out = D ();
	for (auto &s : stacks.arr ())
		if (s ("key").sref () != "turret" && s ("count").i () > 0) out[s ("key")] = s ("count").i ();
	return out;
}

Var summary_lines (const Var &stacks)
{
	Var out = A ();
	for (auto &s : stacks.arr ())
	{
		long lost = s ("start").i () - s ("count").i ();
		out.append ("  " + fmt (tr ("%s : %d → %d%s"), { s ("name"), s ("start").i (), s ("count").i (), lost > 0 ? fmt (" (-%d)", { lost }) : std::string () }));
	}
	if (out.empty ()) out.append ("  " + tr ("(aucune unité)"));
	return out;
}

Var losses_value (const Var &stacks)
{
	double m = 0.0, c = 0.0;
	for (auto &s : stacks.arr ())
	{
		if (s ("key").sref () == "turret" || !Defs::SHIPS.has (s ("key").sref ().c_str ())) continue;
		long lost = s ("start").i () - s ("count").i ();
		const Var &cost = Defs::SHIPS (s ("key")) ("cost");
		m += lost * cost.get ("metal", 0.0).f ();
		c += lost * cost.get ("crystal", 0.0).f ();
	}
	return D ({ { "metal", m }, { "crystal", c } });
}
}
