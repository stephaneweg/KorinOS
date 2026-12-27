// sim.cpp -- porté de scripts/core/sim.gd (même ordre des fonctions).
#include "core/sim.h"
#include "core/combat.h"
#include "core/rivals.h"
#include "core/rules.h"
#include "core/world_gen.h"

namespace Sim {

static void process_due (Var &state, double t, Var &log, Var &changed);
static void integrate (Var &state, const std::vector<Var> &all_rates, double dt);

Var advance (Var &state, double target, Var &log)
{
	Var changed = D ();
	process_due (state, state ("last_update").f (), log, changed);
	long guard = 0;
	while (state ("last_update").f () < target - 0.0001 && guard < MAX_ITER)
	{
		guard++;
		double t0 = state ("last_update").f ();
		double t1 = minf (target, next_event_time (state));
		std::vector<Var> all_rates;
		for (auto &c : state ("colonies").arr ())
		{
			Var r = Rules::colony_rates (state, c);
			all_rates.push_back (r);
			for (auto &res : Defs::RES.arr ())
			{
				double amt = c ("resources").get (res, 0.0).f ();
				double rate = r ("net") (res).f ();
				if (rate < 0.0 && amt > Rules::EPS) t1 = minf (t1, t0 + amt / -rate * 3600.0);
			}
		}
		t1 = maxf (t1, t0);
		integrate (state, all_rates, t1 - t0);
		state["last_update"] = t1;
		process_due (state, t1, log, changed);
	}
	return changed;
}

static void integrate (Var &state, const std::vector<Var> &all_rates, double dt)
{
	if (dt <= 0.0) return;
	double h = dt / 3600.0;
	for (int i = 0; i < state ("colonies").size (); i++)
	{
		Var c = state ("colonies").at (i);
		const Var &r = all_rates[i];
		double cap = r ("cap").f ();
		Var resources = c ("resources");
		for (auto &res : Defs::RES.arr ())
		{
			double amt = resources.get (res, 0.0).f ();
			double rate = r ("net") (res).f ();
			if (rate > 0.0)
			{
				if (amt < cap) amt = minf (cap, amt + rate * h);
			}
			else if (rate < 0.0) amt = maxf (0.0, amt + rate * h);
			resources[res] = amt;
		}
	}
}

static double fleet_time (const Var &f) { return f ("phase").sref () == "out" ? f ("arrive_at").f () : f ("return_at").f (); }

double next_event_time (const Var &state)
{
	double t = INF_F;
	for (auto &c : state ("colonies").arr ())
	{
		for (auto &j : c ("jobs").arr ()) t = minf (t, j ("end").f ());
		if (c ("ship_queue").size () > 0) t = minf (t, c ("ship_queue").at (0) ("next_at").f ());
	}
	if (!state ("research_job").empty ()) t = minf (t, state ("research_job") ("end").f ());
	for (auto &f : state ("fleets").arr ()) t = minf (t, fleet_time (f));
	if (state ("raid") ("next_at").f () > 0.0) t = minf (t, state ("raid") ("next_at").f ());
	for (auto &e : state ("empires").arr ()) t = minf (t, e ("next_action_at").f ());
	if (state.has ("empire_spawn_at")) t = minf (t, state ("empire_spawn_at").f ());
	if (state.has ("planet_discovery_at")) t = minf (t, state ("planet_discovery_at").f ());
	return t;
}

// ================================================================ Événements

static void complete_job (Var &state, Var &colony, Var job, Var &log, Var &changed);
static void complete_ship (Var &state, Var &colony, Var item, Var &log, Var &changed);
static void complete_research (Var &state, Var &log, Var &changed);
static void fleet_arrive (Var &state, Var f, Var &log, Var &changed);
static void fleet_return (Var &state, Var f, Var &log, Var &changed);
static void resolve_raid (Var &state, double t, Var &log, Var &changed);
static void discover_planet (Var &state, double t, Var &log, Var &changed);

static void process_due (Var &state, double t, Var &log, Var &changed)
{
	for (int guard = 0; guard < 10000; guard++)
	{
		double best_t = t + 0.000001;
		std::string kind;
		Var ref, owner;
		for (auto &c : state ("colonies").arr ())
		{
			for (auto &j : c ("jobs").arr ())
				if (j ("end").f () <= best_t)
				{
					best_t = j ("end").f ();
					kind = "job";
					ref = j;
					owner = c;
				}
			if (c ("ship_queue").size () > 0 && c ("ship_queue").at (0) ("next_at").f () <= best_t)
			{
				best_t = c ("ship_queue").at (0) ("next_at").f ();
				kind = "ship";
				ref = c ("ship_queue").at (0);
				owner = c;
			}
		}
		if (!state ("research_job").empty () && state ("research_job") ("end").f () <= best_t)
		{
			best_t = state ("research_job") ("end").f ();
			kind = "research";
		}
		for (auto &f : state ("fleets").arr ())
		{
			double ft = fleet_time (f);
			if (ft <= best_t)
			{
				best_t = ft;
				kind = "fleet";
				ref = f;
			}
		}
		if (state ("raid") ("next_at").f () > 0.0 && state ("raid") ("next_at").f () <= best_t)
		{
			best_t = state ("raid") ("next_at").f ();
			kind = "raid";
		}
		for (auto &e : state ("empires").arr ())
			if (e ("next_action_at").f () <= best_t)
			{
				best_t = e ("next_action_at").f ();
				kind = "empire";
				ref = e;
			}
		if (state.has ("empire_spawn_at") && state ("empire_spawn_at").f () <= best_t)
		{
			best_t = state ("empire_spawn_at").f ();
			kind = "spawn";
		}
		if (state.has ("planet_discovery_at") && state ("planet_discovery_at").f () <= best_t)
		{
			best_t = state ("planet_discovery_at").f ();
			kind = "discovery";
		}
		if (kind.empty ()) return;
		if (kind == "job") complete_job (state, owner, ref, log, changed);
		else if (kind == "ship") complete_ship (state, owner, ref, log, changed);
		else if (kind == "research") complete_research (state, log, changed);
		else if (kind == "fleet")
		{
			if (ref ("phase").sref () == "out") fleet_arrive (state, ref, log, changed);
			else fleet_return (state, ref, log, changed);
		}
		else if (kind == "raid") resolve_raid (state, best_t, log, changed);
		else if (kind == "empire") Rivals::act (state, ref, best_t, log, changed);
		else if (kind == "spawn")
		{
			Rivals::spawn_event (state, best_t, log);
			changed[-1] = true;
		}
		else if (kind == "discovery") discover_planet (state, best_t, log, changed);
	}
}

// Scanners : une nouvelle planète libre repérée, annoncée dans le journal et les rapports.
static void discover_planet (Var &state, double t, Var &log, Var &changed)
{
	schedule_discovery (state, t);
	Var planet = WorldGen::discover_planet (state, t);
	if (planet.empty ()) return;
	changed[-1] = true;
	log_event (log, -1, "info", fmt (tr ("Nouvelle planète repérée : %s."), { planet ("name") }), t);
	add_report (state, "info", tr ("Nouvelle planète repérée"),
		A ({ fmt (tr ("Vos scanners ont repéré %s, une planète libre à coloniser."), { planet ("name") }) }), t);
}

void schedule_discovery (Var &state, double t)
{
	if (state ("planets").size () >= Defs::PLANET_MAX)
	{
		state.erase ("planet_discovery_at");
		return;
	}
	const Var &hours = Defs::PLANET_DISCOVERY_HOURS;
	state["planet_discovery_at"] = t + lerpf (hours.at (0).f (), hours.at (1).f (), Rules::rand01 (state)) * 3600.0;
}

void log_event (Var &log, long colony_id, const std::string &kind, const std::string &text, double t)
{
	log.append (D ({ { "colony", colony_id }, { "kind", kind }, { "text", text }, { "t", t } }));
}

void count (Var &state, const std::string &key, long amount)
{
	state["stats"][Var (key)] = state ("stats").get (key, 0).i () + amount;
}

void add_report (Var &state, const std::string &kind, const std::string &title, const Var &lines, double t, const Var &battle)
{
	Var report = D ({ { "id", Rules::new_id (state) }, { "kind", kind }, { "title", title }, { "lines", lines }, { "time", t }, { "read", false } });
	if (battle.is_dict () && !battle.empty ()) report["battle"] = battle;
	state["reports"].push_front (report);
	while (state ("reports").size () > Defs::MAX_REPORTS) state["reports"].pop_back ();
}

static Var ruins_loot (Var &state, const Var &tile, double mult)
{
	double d = (double) maxi (1, Rules::ring_distance (tile ("q").ii (), tile ("r").ii ()));
	double m = std::floor (120.0 * d * (0.5 + Rules::rand01 (state)) * mult);
	double c = std::floor (80.0 * d * (0.5 + Rules::rand01 (state)) * mult);
	double h = std::floor (30.0 * d * Rules::rand01 (state) * mult);
	return D ({ { "metal", m }, { "crystal", c }, { "hydrogen", h } });
}

static std::string bname (const Var &b) { return tr (Defs::BUILDINGS (b ("type")) ("name")); }

static void complete_job (Var &state, Var &colony, Var job, Var &log, Var &changed)
{
	colony["jobs"].erase_ref (job);
	int q = job ("q").ii (), r = job ("r").ii ();
	double t = job ("end").f ();
	Var tile = Rules::tile_at (colony, q, r);
	long cid = colony ("id").i ();
	changed[Var (cid)] = true;
	const std::string &kind = job ("kind").sref ();
	if (kind == "build" || kind == "upgrade")
	{
		Var b = Rules::building (colony, job ("building_id").i ());
		if (b.empty ()) return;
		b["level"] = job ("level").i ();
		std::string text_fmt = kind == "build" ? tr ("%s construit (niveau %d)") : tr ("%s amélioré (niveau %d)");
		log_event (log, cid, "build", fmt (text_fmt, { bname (b), b ("level").i () }), t);
		if (b ("type").sref () == "hq") check_raid_schedule (state, t);
	}
	else if (kind == "demolish")
	{
		Var b = Rules::building (colony, job ("building_id").i ());
		if (b.empty ()) return;
		Rules::add_resources (colony, Rules::building_cost (b ("type").s (), maxi (1, b ("level").i ())), 0.5);
		colony["buildings"].erase (Var (std::to_string (b ("id").i ())));
		Rules::release_cells (colony, b ("id").i ());
		log_event (log, cid, "build", fmt (tr ("%s démonté (50 %% remboursés)"), { bname (b) }), t);
	}
	else if (kind == "move")
	{
		Var b = Rules::building (colony, job ("building_id").i ());
		if (!b.empty ()) log_event (log, cid, "build", fmt (tr ("%s déplacé"), { bname (b) }), t);
	}
	else if (kind == "repair")
	{
		Var b = Rules::building (colony, job ("building_id").i ());
		if (!b.empty ())
		{
			b["damaged"] = false;
			count (state, "repairs");
			log_event (log, cid, "build", fmt (tr ("%s réparé"), { bname (b) }), t);
		}
	}
	else if (kind == "clear")
	{
		count (state, "cleared");
		if (tile ("t").sref () == "ruins")
		{
			Var loot = ruins_loot (state, tile, 2.0);
			Rules::add_resources (colony, loot);
			log_event (log, cid, "explore", fmt (tr ("Ruines déblayées : %s récupérés"), { Fmt::cost (loot) }), t);
		}
		else log_event (log, cid, "build", tr ("Rochers déblayés"), t);
		tile["t"] = "plain";
	}
	else if (kind == "terraform")
	{
		tile["t"] = "fertile";
		count (state, "terraformed");
		log_event (log, cid, "build", tr ("Terraformation terminée : sol fertile"), t);
	}
	else if (kind == "explore")
	{
		tile["s"] = 2;
		state["stats"]["explored"] = state ("stats") ("explored").i () + 1;
		int radius = Rules::research_level (state, "scanning") >= 3 ? 2 : 1;
		for (auto c : Hex::spiral ({ q, r }, radius))
		{
			Var n = Rules::tile_at (colony, c.x, c.y);
			if (!n.empty () && n ("s").i () == 0) n["s"] = 1;
		}
		const std::string &tt = tile ("t").sref ();
		std::string text = fmt (tr ("Zone explorée : %s"), { tr (Defs::TERRAIN (tt.c_str ()) ("name")) });
		if (tt == "metal" || tt == "crystal" || tt == "water")
			text = fmt (tr ("%s découvert (richesse ×%s)"), { tr (Defs::TERRAIN (tt.c_str ()) ("name")), replace_all (tile ("rich").s (), ".", I18n::decimal_separator ()) });
		else if (tt == "ruins")
		{
			Var loot = ruins_loot (state, tile, 1.0);
			Rules::add_resources (colony, loot);
			text = fmt (tr ("Ruines xéno découvertes : %s"), { Fmt::cost (loot) });
		}
		log_event (log, cid, "explore", text, t);
	}
}

static void complete_ship (Var &state, Var &colony, Var item, Var &log, Var &changed)
{
	std::string type = item ("type").s ();
	colony["ships"][Var (type)] = colony ("ships").get (type, 0).i () + 1;
	state["stats"]["ships_built"] = state ("stats") ("ships_built").i () + 1;
	item["remaining"] = item ("remaining").i () - 1;
	double t = item ("next_at").f ();
	if (item ("remaining").i () <= 0)
	{
		colony["ship_queue"].remove_at (0);
		log_event (log, colony ("id").i (), "ship", fmt (tr ("Chantier : %d × %s terminé(s)"), { item ("count").i (), tr (Defs::SHIPS (type.c_str ()) ("name")) }), t);
		if (colony ("ship_queue").size () > 0)
		{
			Var next = colony ("ship_queue").at (0);
			next["next_at"] = t + next ("unit_time").f ();
		}
	}
	else item["next_at"] = t + item ("unit_time").f ();
	changed[Var (colony ("id").i ())] = true;
}

static void complete_research (Var &state, Var &log, Var &changed)
{
	Var job = state ("research_job");
	state["research"][job ("id")] = job ("level").i ();
	state["research_job"] = D ();
	log_event (log, -1, "research", fmt (tr ("Recherche terminée : %s niveau %d"), { tr (Defs::RESEARCH (job ("id")) ("name")), job ("level").i () }), job ("end").f ());
	changed[-1] = true;
	for (auto &c : state ("colonies").arr ()) changed[Var (c ("id").i ())] = true;
}

// ================================================================ Flottes

void regen_planet (Var &p, double t)
{
	if (p ("kind").sref () == "pirate" && p ("regen_at").f () > 0.0 && t >= p ("regen_at").f ())
	{
		long lvl = p ("level").i ();
		p["garrison"] = WorldGen::pirate_garrison (lvl);
		p["turrets"] = lvl;
		p["loot"] = WorldGen::pirate_loot (lvl);
		p["regen_at"] = 0.0;
	}
}

static void start_return (Var &state, Var &f, double t)
{
	if (Rules::ships_total (f ("ships")) <= 0)
	{
		state["fleets"].erase_ref (f);
		return;
	}
	f["phase"] = "back";
	f["turn_at"] = t;
	f["turn_frac"] = 1.0;
	f["return_at"] = t + (t - f ("depart_at").f ());
}

static void resolve_attack (Var &state, Var &f, Var &target, double t, Var &log);
static void resolve_spy (Var &state, Var &f, Var &target, double t, Var &log);
static void resolve_colonize (Var &state, Var &f, Var &target, double t, Var &log, Var &changed);
static void resolve_recycle (Var &state, Var &f, Var &target, double t, Var &log);

static void fleet_arrive (Var &state, Var f, Var &log, Var &changed)
{
	Var target = Rules::planet_by_id (state, f ("target_planet").i ());
	double t = f ("arrive_at").f ();
	changed[-1] = true;
	if (f.get ("owner", -1).i () >= 0)
	{
		Rivals::fleet_arrive (state, f, t, log, changed);
		start_return (state, f, t);
		return;
	}
	if (target.empty ())
	{
		start_return (state, f, t);
		return;
	}
	regen_planet (target, t);
	const std::string &m = f ("mission").sref ();
	if (m == "attack") resolve_attack (state, f, target, t, log);
	else if (m == "spy") resolve_spy (state, f, target, t, log);
	else if (m == "colonize") resolve_colonize (state, f, target, t, log, changed);
	else if (m == "recycle") resolve_recycle (state, f, target, t, log);
	else if (m == "transport" || m == "deploy")
	{
		Var dest = Rules::colony_by_id (state, target ("colony_id").i ());
		if (dest.empty ()) log_event (log, -1, "fleet", fmt (tr ("Transport annulé : %s n'est pas une de vos colonies"), { target ("name") }), t);
		else
		{
			Rules::add_resources (dest, f ("cargo"));
			f["cargo"] = D ();
			changed[Var (dest ("id").i ())] = true;
			if (m == "deploy")
			{
				for (auto &p : f ("ships").dct ().items)
					dest["ships"][p.first] = dest ("ships").get (p.first, 0).i () + p.second.i ();
				f["ships"] = D ();
				log_event (log, dest ("id").i (), "fleet", fmt (tr ("Flotte stationnée sur %s"), { target ("name") }), t);
			}
			else log_event (log, dest ("id").i (), "fleet", fmt (tr ("Cargaison livrée sur %s"), { target ("name") }), t);
		}
	}
	start_return (state, f, t);
}

static void fleet_return (Var &state, Var f, Var &log, Var &changed)
{
	state["fleets"].erase_ref (f);
	if (f.get ("owner", -1).i () >= 0)
	{
		Rivals::fleet_home (state, f);
		changed[-1] = true;
		return;
	}
	Var colony = Rules::colony_by_id (state, f ("origin_colony").i ());
	if (colony.empty ()) colony = state ("colonies").at (0);
	for (auto &p : f ("ships").dct ().items) colony["ships"][p.first] = colony ("ships").get (p.first, 0).i () + p.second.i ();
	Rules::add_resources (colony, f ("cargo"));
	std::string text = fmt (tr ("Flotte de retour sur %s"), { colony ("name") });
	double total = 0.0;
	for (auto &p : f ("cargo").dct ().items) total += p.second.f ();
	if (total > 0.0) text = fmt (tr ("Flotte de retour sur %s avec %s"), { colony ("name"), Fmt::cost (f ("cargo")) });
	log_event (log, colony ("id").i (), "fleet", text, f ("return_at").f ());
	// pour l'animation d'atterrissage dans la vue de la base (partie en direct)
	log[-1]["event"] = "fleet_return";
	log[-1]["ships"] = f ("ships").duplicate ();
	changed[Var (colony ("id").i ())] = true;
	changed[-1] = true;
}

static void append_all (Var &lines, const Var &more)
{
	for (auto &l : more.arr ()) lines.append (l);
}

static void resolve_attack (Var &state, Var &f, Var &target, double t, Var &log)
{
	if (target ("kind").sref () == "empire")
	{
		Rivals::player_attack (state, f, target, t, log);
		return;
	}
	if (target ("kind").sref () != "pirate")
	{
		log_event (log, -1, "fleet", fmt (tr ("Aucune cible hostile sur %s"), { target ("name") }), t);
		return;
	}
	Var att = Combat::fleet_stacks (state, f ("ships"));
	Var def = Combat::pirate_stacks (target ("level").i (), target ("garrison"), target ("turrets").i ());
	Var result = Combat::resolve (att, def);
	f["ships"] = Combat::survivors (att);
	target["garrison"] = Combat::survivors (def);
	long turrets_left = 0;
	for (auto &s : def.arr ())
		if (s ("key").sref () == "turret") turrets_left = s ("count").i ();
	target["turrets"] = turrets_left;
	Var lines = A ({ fmt (tr ("Cible : %s (avant-poste pirate niv. %d)"), { target ("name"), target ("level").i () }), fmt (tr ("Rounds : %d"), { result ("rounds").i () }), "", tr ("Vos forces :") });
	append_all (lines, Combat::summary_lines (att));
	lines.append (tr ("Défenseurs :"));
	append_all (lines, Combat::summary_lines (def));
	std::string title;
	if (result ("winner").sref () == "attacker")
	{
		state["stats"]["victories"] = state ("stats") ("victories").i () + 1;
		double capacity = Rules::cargo_capacity (state, f ("ships"));
		double avail = 0.0;
		for (auto &p : target ("loot").dct ().items) avail += p.second.f () * 0.5;
		double ratio = (avail <= capacity || avail <= 0.0) ? 1.0 : capacity / avail;
		Var loot = D ();
		Var tloot = target ("loot");
		Var cargo = f ("cargo");
		if (!cargo.is_dict ()) { cargo = D (); f["cargo"] = cargo; }
		for (auto &k : tloot.keys ())
		{
			double take = std::floor (tloot (k).f () * 0.5 * ratio);
			loot[k] = take;
			tloot[k] = tloot (k).f () - take;
			cargo[k] = cargo.get (k, 0.0).f () + take;
		}
		lines.append ("");
		lines.append (fmt (tr ("VICTOIRE ! Butin : %s"), { Fmt::cost (loot) }));
		lines.append (fmt (tr ("La planète est sans défense : elle peut être colonisée pendant %s."), { Fmt::dur (Defs::PIRATE_REGEN_SECONDS) }));
		title = fmt (tr ("Victoire sur %s"), { target ("name") });
	}
	else if (result ("winner").sref () == "defender")
	{
		state["stats"]["defeats"] = state ("stats") ("defeats").i () + 1;
		lines.append ("");
		lines.append (tr ("DÉFAITE. Votre flotte a été détruite."));
		title = fmt (tr ("Défaite sur %s"), { target ("name") });
	}
	else
	{
		lines.append ("");
		lines.append (tr ("MATCH NUL. Vos survivants rentrent à la base."));
		title = fmt (tr ("Combat indécis sur %s"), { target ("name") });
	}
	bool superlaser = fire_superlaser (state, f, lines, target ("name").s ());
	if (superlaser) target["turrets"] = 0;
	debris_lines (lines, target, Rules::add_debris (target, att, def));
	target["regen_at"] = t + Defs::PIRATE_REGEN_SECONDS;
	target["spy"] = D ({ { "time", t }, { "garrison", target ("garrison").duplicate () }, { "turrets", target ("turrets").i () }, { "loot", target ("loot").duplicate () } });
	Var battle = Combat::record (result, "player", "pirate", target ("name").s ());
	battle["superlaser"] = superlaser;
	add_report (state, "combat", title, lines, t, battle);
	log_event (log, -1, "combat", title, t);
}

bool fire_superlaser (Var &state, Var &f, Var &lines, const std::string &place)
{
	if (f ("ships").get ("deathstar", 0).i () <= 0) return false;
	count (state, "superlasers");
	lines.append ("");
	lines.append (fmt (tr ("SUPER-LASER ! L'Étoile de la mort fait feu sur %s : toutes les installations sont détruites."), { place }));
	return true;
}

void debris_lines (Var &lines, const Var &planet, const Var &added)
{
	if (added ("metal").f () + added ("crystal").f () > 0.0)
		lines.append (fmt (tr ("Champ de débris sur %s : %s (mission Recycler)"), { planet ("name"), Fmt::cost (added) }));
}

// Les recycleurs chargent le champ de débris dans la limite de leur soute.
static void resolve_recycle (Var &state, Var &f, Var &target, double t, Var &log)
{
	long n = f ("ships").get ("recycler", 0).i ();
	double total = Rules::debris_total (target);
	if (n <= 0 || total <= 0.0)
	{
		log_event (log, -1, "fleet", fmt (tr ("Recyclage impossible sur %s : %s"), { target ("name"), n <= 0 ? tr ("aucun recycleur") : tr ("aucun débris") }), t);
		return;
	}
	double used = 0.0;
	for (auto &p : f ("cargo").dct ().items) used += p.second.f ();
	double room = maxf (0.0, Rules::cargo_capacity (state, D ({ { "recycler", n } })) - used);
	double ratio = minf (1.0, room / total);
	Var debris = target ("debris");
	Var cargo = f ("cargo");
	if (!cargo.is_dict ()) { cargo = D (); f["cargo"] = cargo; }
	Var got = D ();
	for (const char *res : { "metal", "crystal" })
	{
		double take = std::floor (debris.get (res, 0.0).f () * ratio);
		got[res] = take;
		debris[res] = debris.get (res, 0.0).f () - take;
		cargo[res] = cargo.get (res, 0.0).f () + take;
	}
	count (state, "recycled", (long) (got ("metal").f () + got ("crystal").f ()));
	if (Rules::debris_total (target) < 1.0) target["debris"] = D ();
	add_report (state, "info", fmt (tr ("Recyclage sur %s"), { target ("name") }), A ({
		fmt (tr ("Recycleurs : %d"), { n }), fmt (tr ("Récupéré : %s"), { Fmt::cost (got) }), fmt (tr ("Débris restants : %s"), { Fmt::num (Rules::debris_total (target)) }) }), t);
	log_event (log, -1, "fleet", fmt (tr ("Recyclage sur %s : %s"), { target ("name"), Fmt::cost (got) }), t);
}

static void resolve_spy (Var &state, Var &f, Var &target, double t, Var &log)
{
	long probes = f ("ships").get ("probe", 0).i ();
	if (probes <= 0)
	{
		log_event (log, -1, "fleet", tr ("Espionnage impossible sans sonde"), t);
		return;
	}
	Var lines = A ({ fmt (tr ("Planète : %s"), { target ("name") }), fmt (tr ("Biome : %s · Taille : %d"), { tr (Defs::BIOMES (target ("biome")) ("name")), target ("size").i () }) });
	const std::string &kind = target ("kind").sref ();
	if (kind == "pirate")
	{
		long g = Rules::ships_total (target ("garrison")) + target ("turrets").i ();
		double chance = 0.5 * g / (g + probes * 8.0);
		lines.append (fmt (tr ("Avant-poste pirate niveau %d"), { target ("level").i () }));
		lines.append (tr ("Garnison :"));
		if (target ("garrison").empty ()) lines.append ("  " + tr ("aucune"));
		for (auto &p : target ("garrison").dct ().items)
			lines.append ("  " + fmt (tr ("%s : %d"), { tr (Defs::SHIPS (p.first) ("name")), p.second.i () }));
		lines.append ("  " + fmt (tr ("Tourelles : %d"), { target ("turrets").i () }));
		lines.append (fmt (tr ("Ressources : %s"), { Fmt::cost (target ("loot")) }));
		if (Rules::rand01 (state) < chance)
		{
			f["ships"].erase ("probe");
			lines.append ("");
			lines.append (tr ("Les sondes ont été détectées et détruites après transmission."));
		}
	}
	else if (kind == "free") lines.append (tr ("Planète libre : colonisable avec un vaisseau colonial."));
	else if (kind == "empire" && !Rivals::of_planet (state, target).empty ())
	{
		Var emp = Rivals::of_planet (state, target);
		Rivals::accrue (emp, t);
		bool home = Rivals::is_home (state, target);
		lines.append (fmt ("%s — %s", { tr (emp ("name")), tr (Defs::PERSONALITIES (emp ("personality")) ("name")) }));
		lines.append (fmt (tr ("Opinion envers vous : %d  ·  %s"), { (long) emp ("relation").f (), emp ("allied").b () ? tr ("allié") : tr ("non allié") }));
		lines.append (fmt (tr ("Planètes : %d  ·  puissance estimée : %s"), { emp ("planets").size (), Fmt::num (Rivals::power (emp)) }));
		lines.append (fmt (tr ("Économie niv. %d  ·  technologie niv. %d  ·  défenses niv. %d"), { emp ("eco").i (), emp ("tech").i (), emp ("defense").i () }));
		lines.append (fmt (tr ("Richesse estimée : %s"), { Fmt::num (emp ("wealth").f ()) }));
		lines.append (home ? tr ("Flotte de l'empire (la moitié défend ce monde) :") : tr ("Flotte de l'empire :"));
		if (emp ("fleet").empty ()) lines.append ("  " + tr ("aucune"));
		for (auto &p : emp ("fleet").dct ().items)
			lines.append ("  " + fmt (tr ("%s : %d"), { tr (Defs::SHIPS (p.first) ("name")), p.second.i () }));
		lines.append ("  " + fmt (tr ("Tourelles sur cette planète : %d"), { roundi (emp ("defense").i () * (home ? 1.0 : 0.4)) }));
		lines.append (home ? tr ("Monde natal : imprenable.") : tr ("Colonie : conquérable après une victoire."));
		if (Rules::rand01 (state) < 0.3)
		{
			Rivals::relate (emp, -5.0);
			lines.append ("");
			lines.append (fmt (tr ("Vos sondes ont été repérées : %s n'apprécie pas."), { tr (emp ("name")) }));
		}
	}
	else lines.append (tr ("Colonie joueur."));
	target["spy"] = D ({ { "time", t }, { "garrison", target ("garrison").duplicate () }, { "turrets", target ("turrets").i () }, { "loot", target ("loot").duplicate () } });
	state["stats"]["spied"] = state ("stats") ("spied").i () + 1;
	add_report (state, "spy", fmt (tr ("Rapport d'espionnage : %s"), { target ("name") }), lines, t);
	log_event (log, -1, "fleet", fmt (tr ("Rapport d'espionnage reçu : %s"), { target ("name") }), t);
}

static void resolve_colonize (Var &state, Var &f, Var &target, double t, Var &log, Var &changed)
{
	std::string fail;
	const std::string &kind = target ("kind").sref ();
	if (f ("ships").get ("colony", 0).i () <= 0) fail = tr ("aucun vaisseau colonial");
	else if (target ("colony_id").i () >= 0 || kind == "home" || kind == "colony") fail = tr ("planète déjà occupée");
	else if (kind == "pirate" && (Rules::ships_total (target ("garrison")) > 0 || target ("turrets").i () > 0)) fail = tr ("défenses pirates actives");
	else if (kind == "empire" && (Rivals::is_home (state, target) || target ("regen_at").f () <= t)) fail = tr ("défenses de l'empire actives");
	else if (state ("colonies").size () >= Rules::max_colonies (state)) fail = tr ("Astrophysique insuffisante pour une colonie de plus");
	if (!fail.empty ())
	{
		add_report (state, "info", fmt (tr ("Colonisation échouée : %s"), { target ("name") }), A ({ fmt (tr ("Raison : %s."), { fail }), tr ("La flotte fait demi-tour.") }), t);
		log_event (log, -1, "fleet", fmt (tr ("Colonisation échouée (%s)"), { fail }), t);
		return;
	}
	bool conquered = kind == "pirate";
	Var spoils = target ("loot").duplicate ();
	if (kind == "empire") Rivals::lose_planet (state, target, t, log);
	Var col = WorldGen::create_colony (state, target, false, t);
	f["ships"]["colony"] = f ("ships") ("colony").i () - 1;
	for (auto &p : f ("ships").dct ().items)
		if (p.second.i () > 0) col["ships"][p.first] = col ("ships").get (p.first, 0).i () + p.second.i ();
	f["ships"] = D ();
	Rules::add_resources (col, f ("cargo"));
	f["cargo"] = D ();
	Var lines = A ({ fmt (tr ("Nouvelle colonie fondée sur %s."), { target ("name") }), fmt (tr ("Biome : %s · Rayon : %d"), { tr (Defs::BIOMES (target ("biome")) ("name")), target ("size").i () }) });
	if (conquered)
	{
		Rules::add_resources (col, spoils);
		lines.append (fmt (tr ("Ancien avant-poste pirate conquis ! Butin récupéré : %s"), { Fmt::cost (spoils) }));
	}
	add_report (state, "colony", fmt (tr ("Colonie fondée : %s"), { target ("name") }), lines, t);
	log_event (log, col ("id").i (), "colony", fmt (tr ("Nouvelle colonie : %s"), { target ("name") }), t);
	changed[Var (col ("id").i ())] = true;
	changed[-1] = true;
}

// ================================================================ Raids pirates

void check_raid_schedule (Var &state, double t)
{
	Var raid = state ("raid");
	if (!state ("settings").get ("raids", true).b ())
	{
		raid["next_at"] = -1.0;
		return;
	}
	if (raid ("next_at").f () > 0.0) return;
	Array candidates;
	for (auto &c : state ("colonies").arr ())
		if (Rules::hq_level (c) >= 3) candidates.push_back (c);
	if (candidates.empty ()) return;
	const Var &target = candidates[(long) (Rules::rand01 (state) * candidates.size ()) % candidates.size ()];
	raid["next_at"] = t + lerpf (4.0, 9.0, Rules::rand01 (state)) * 3600.0;
	raid["colony_id"] = target ("id").i ();
}

Var raid_fleet (const Var &state)
{
	double power = Rules::player_power (state);
	Var g = D ({ { "fighter", (long) (3 + power * 0.12) } });
	if (power * 0.035 >= 1.0) g["corvette"] = (long) (power * 0.035);
	if (power * 0.012 - 1.0 >= 1.0) g["cruiser"] = (long) (power * 0.012 - 1.0);
	if (power * 0.004 - 1.0 >= 1.0) g["battleship"] = (long) (power * 0.004 - 1.0);
	return g;
}

static void resolve_raid (Var &state, double t, Var &log, Var &changed)
{
	state["raid"]["next_at"] = -1.0;
	Var colony = Rules::colony_by_id (state, state ("raid") ("colony_id").i ());
	if (colony.empty ()) colony = state ("colonies").at (0);
	long cid = colony ("id").i ();
	changed[Var (cid)] = true;
	changed[-1] = true;
	double power = Rules::player_power (state);
	long level = clampi ((long) (power / 25.0), 1, 10);
	Var att = Combat::pirate_stacks (level, raid_fleet (state), 0);
	Var def = Combat::colony_defense_stacks (state, colony);
	Var result = Combat::resolve (att, def);
	colony["ships"] = Combat::survivors (def);
	for (auto &s : def.arr ())
		if (s ("key").sref () == "turret" && s ("count").i () == 0)
		{
			Var b = Rules::building (colony, s ("bid").i ());
			if (!b.empty ()) b["damaged"] = true;
		}
	Var lines = A ({ fmt (tr ("Des pirates ont attaqué %s !"), { colony ("name") }), fmt (tr ("Rounds : %d"), { result ("rounds").i () }), "", tr ("Pirates :") });
	append_all (lines, Combat::summary_lines (att));
	lines.append (tr ("Vos défenses :"));
	append_all (lines, Combat::summary_lines (def));
	std::string title;
	if (result ("winner").sref () == "attacker")
	{
		Var loot = D ();
		Var res = colony ("resources");
		for (auto &r : Defs::RES.arr ())
		{
			double take = std::floor (res.get (r, 0.0).f () * 0.25);
			loot[r] = take;
			res[r] = res.get (r, 0.0).f () - take;
		}
		Array candidates;
		for (auto &b : colony ("buildings").values ())
			if (b ("level").i () > 0 && !b.get ("damaged", false).b ()) candidates.push_back (b);
		long n = mini (2, (long) candidates.size ());
		for (long i = 0; i < n; i++)
		{
			long idx = (long) (Rules::rand01 (state) * candidates.size ()) % (long) candidates.size ();
			candidates[idx]["damaged"] = true;
			lines.append (fmt (tr ("Bâtiment endommagé : %s"), { bname (candidates[idx]) }));
			candidates.erase (candidates.begin () + idx);
		}
		lines.append ("");
		lines.append (fmt (tr ("Les pirates ont pillé : %s"), { Fmt::cost (loot) }));
		title = fmt (tr ("Raid pirate : %s pillée"), { colony ("name") });
	}
	else
	{
		state["stats"]["raids_repelled"] = state ("stats") ("raids_repelled").i () + 1;
		Var salvage = Rules::multiply (Combat::losses_value (att), 0.3);
		Rules::add_resources (colony, salvage);
		lines.append ("");
		lines.append (fmt (tr ("RAID REPOUSSÉ ! Épaves récupérées : %s"), { Fmt::cost (salvage) }));
		title = fmt (tr ("Raid repoussé sur %s"), { colony ("name") });
	}
	Var battle = Combat::record (result, "pirate", "player", colony ("name").s ());
	// pour la cinématique : un raid réussi enchaîne sur le pillage mis en scène dans la colonie
	battle["colony_id"] = cid;
	battle["pillage"] = result ("winner").sref () == "attacker";
	add_report (state, "raid", title, lines, t, battle);
	log_event (log, cid, "raid", title, t);
	// pour la mise en scène du raid dans la vue de la base (partie en direct)
	log[-1]["event"] = "raid";
	log[-1]["battle"] = battle;
	check_raid_schedule (state, t);
}
}
