// game.h -- l'objet « Game » (porté de l'autoload scripts/core/game.gd) : possède l'état, fait avancer le temps
// réel et expose les actions du joueur. Toute action valide ses préconditions et rend "" ou un message d'erreur.
#pragma once
#include <functional>
#include <map>
#include "core/common.h"

// petit équivalent des signaux de Godot
template <typename... A>
struct Signal
{
	std::vector<std::function<void (A...)>> slots;
	void connect (std::function<void (A...)> f) { slots.push_back (std::move (f)); }
	void emit (A... a)
	{
		auto copy = slots;
		for (auto &f : copy) f (a...);
	}
};

class Game
{
public:
	static constexpr double TICK = 0.25;
	static constexpr double AUTOSAVE = 20.0;

	Signal<> tick;
	Signal<long> colony_changed;
	Signal<> colony_switched;
	Signal<> global_changed;
	Signal<std::string, std::string> notify;	// texte, genre
	Signal<Var> offline_report;
	// événements mis en scène dans la vue de la base (partie en direct, jamais pendant un rattrapage)
	Signal<long, Var> fleet_launched;
	Signal<long, Var> fleet_returned;
	Signal<long, Var> raid_happened;

	Var state;
	Var pending_summary;			// résumé d'absence calculé au lancement
	std::map<std::string, std::string> args;	// arguments (profile=NOM, fresh, seed=N, lang=xx...)
	bool persist = true;
	double last_save_time = -1;		// instant (horloge monotone, s) de la dernière sauvegarde

	static bool dev_tools ();
	void ready (int argc, char **argv);	// _ready
	void quit ();				// fermeture : sauvegarde
	double now () const;
	void save ();
	void new_game ();
	void process (double delta);		// _process
	void advance_live ();

	Var colony () const;
	Var rates () const;
	void switch_colony (long id);

	std::string check_build (const std::string &type, int q, int r);
	std::string build (const std::string &type, int q, int r);
	std::string check_upgrade (long bid);
	std::string upgrade (long bid);
	std::string demolish (long bid);
	Var repair_cost (const Var &b);
	std::string repair (long bid);
	Var move_cost (long bid);
	double move_time (long bid);
	int move_dir (long bid, int q, int r);
	std::string check_move (long bid, int q, int r);
	std::string move_building (long bid, int q, int r);
	std::string cancel_job (long job_id);
	std::string set_power (long bid, long percent);

	std::string check_explore (int q, int r);
	std::string explore (int q, int r);
	std::string check_clear (int q, int r);
	std::string clear_tile (int q, int r);
	std::string check_terraform (int q, int r);
	std::string terraform (int q, int r);

	std::string check_research (const std::string &id);
	std::string research (const std::string &id);
	std::string cancel_research ();

	long max_ships_affordable (const std::string &type);
	std::string check_ships (const std::string &type, long count);
	std::string build_ships (const std::string &type, long count);

	Var fleet_preview (long target_id, const Var &ships);
	std::string check_fleet (const std::string &mission, long target_id, const Var &ships, const Var &cargo);
	std::string send_fleet (const std::string &mission, long target_id, const Var &ships, const Var &cargo);
	std::string recall_fleet (long fleet_id);

	std::string propose_alliance (long empire_id);
	std::string break_alliance (long empire_id);

	std::pair<long, long> quest_progress (const Var &q);
	bool quest_done (const Var &q);
	Array active_quests (int limit = 3);
	std::string claim_quest (const std::string &id);
	void mark_reports_read ();
	long unread_reports ();

	void debug_skip (double seconds);
	void set_raids (bool enabled);
	Var debug_doom_battle ();
	void debug_raid_soon ();
	void debug_resources ();
	void debug_finish_all ();
	void reset_game ();

	bool has_arg (const std::string &k) const { return args.count (k) != 0; }
	std::string arg (const std::string &k, const std::string &def = "") const
	{
		auto it = args.find (k);
		return it == args.end () ? def : it->second;
	}

private:
	double acc = 0.0, save_acc = 0.0;
	void emit_changed (const Var &changed);
	Var catch_up (double t0, double t1);
	std::string fail (const std::string &msg);
	void changed (const Var &c);
	Var add_job (Var &c, const std::string &kind, int q, int r, long building_id, long level, double duration, const Var &cost);
	std::string check_tile_work (const Var &c, const Var &tile);
	void emit_log (const Var &log);
};

extern Game G;	// l'unique partie (l'autoload Game)
double mono_now ();	// horloge monotone en secondes
