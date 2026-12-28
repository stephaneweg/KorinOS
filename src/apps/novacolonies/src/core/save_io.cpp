// save_io.cpp -- porté de scripts/core/save_io.gd.
#include "core/save_io.h"
#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>

namespace SaveIO {
std::string path;
std::string restored_from;
static const int BACKUP_COUNT = 3;
static const int BACKUP_INTERVAL = 600;
static const char *REQUIRED[] = { "version", "seed", "colonies", "planets", "fleets", "research", "research_job", "raid", "stats", "settings" };

static std::string cur ()
{
	if (path.empty ()) path = user_dir () + "/savegame.json";
	return path;
}

static bool replace (const std::string &from, const std::string &to)
{
	if (file_exists (to)) unlink (to.c_str ());
	return rename (from.c_str (), to.c_str ()) == 0;
}

static double mtime (const std::string &f)
{
	struct stat st;
	return stat (f.c_str (), &st) == 0 ? (double) st.st_mtime : 0.0;
}

static void copy_file (const std::string &from, const std::string &to)
{
	bool ok;
	std::string s = read_text (from, &ok);
	if (ok) write_text (to, s);
}

// copies espacées : la sauvegarde actuelle devient .bak1 si la dernière copie a plus de 10 minutes
static void rotate_backups ()
{
	std::string p = cur ();
	std::string newest = p + ".bak1";
	if (file_exists (newest) && unix_now () - mtime (newest) < BACKUP_INTERVAL) return;
	for (int i = BACKUP_COUNT - 1; i > 0; i--)
	{
		std::string from = p + ".bak" + std::to_string (i);
		if (file_exists (from)) replace (from, p + ".bak" + std::to_string (i + 1));
	}
	copy_file (p, newest);
}

bool save_state (const Var &state)
{
	std::string p = cur ();
	std::string tmp = p + ".tmp";
	std::string text = json_stringify (state);
	if (!write_text (tmp, text))
	{
		fprintf (stderr, "Sauvegarde impossible : %s\n", tmp.c_str ());
		return false;
	}
	// fichier temporaire relu avant de remplacer quoi que ce soit (disque plein, écriture coupée...)
	if (read_text (tmp).size () != text.size ())
	{
		fprintf (stderr, "Sauvegarde incomplète, fichier précédent conservé.\n");
		return false;
	}
	if (file_exists (p))
	{
		rotate_backups ();
		replace (p, p + ".prev");
	}
	return replace (tmp, p);
}

Var load_state ()
{
	restored_from = "";
	std::string p = cur ();
	std::vector<std::string> candidates = { p, p + ".prev" };
	for (int i = 1; i <= BACKUP_COUNT; i++) candidates.push_back (p + ".bak" + std::to_string (i));
	for (auto &file : candidates)
	{
		if (!file_exists (file)) continue;
		Var data = read_file (file);
		if (data.empty ())
		{
			fprintf (stderr, "Sauvegarde illisible : %s\n", file.c_str ());
			continue;
		}
		if (file != p)
		{
			restored_from = file;
			// la sauvegarde principale abîmée est mise de côté (jamais écrasée par la suite)
			if (file_exists (p)) replace (p, p + ".corrupt");
		}
		return data;
	}
	if (file_exists (p)) replace (p, p + ".corrupt");
	return D ();
}

Var read_file (const std::string &file) { return read_file_text (read_text (file)); }

Var read_file_text (const std::string &text)
{
	bool ok = false;
	Var data = json_parse (text, &ok);
	if (!ok || !data.is_dict ()) return D ();
	for (const char *key : REQUIRED)
		if (!data.has (key)) return D ();
	long version = data ("version").i ();
	if (version < 1 || version > Defs::SAVE_VERSION || !data ("colonies").is_arr () || data ("colonies").empty ()) return D ();
	for (auto &c : data ("colonies").arr ())
		if (!c.is_dict () || !(c.has ("tiles") && c.has ("buildings") && c.has ("jobs"))) return D ();
	migrate (data);
	normalize (data);
	return data;
}

void migrate (Var &data)
{
	while (data ("version").i () < Defs::SAVE_VERSION) data["version"] = data ("version").i () + 1;
}

void delete_save (bool keep_copy)
{
	std::string p = cur ();
	if (keep_copy && file_exists (p))
	{
		replace (p, p + ".old");
		return;
	}
	for (const char *suffix : { "", ".prev", ".tmp", ".bak1", ".bak2", ".bak3" })
		if (file_exists (p + suffix)) unlink ((p + suffix).c_str ());
}

static void ints (Var d, std::initializer_list<const char *> keys)
{
	for (const char *k : keys)
		if (d.has (k)) d[k] = d (k).i ();
}

static void int_values (Var d)
{
	for (auto &p : d.dct ().items) p.second = p.second.i ();
}

void normalize (Var &s)
{
	ints (s, { "version", "seed", "next_id", "rng_counter", "current_colony" });
	int_values (s ("research"));
	if (!s ("research_job").empty ()) ints (s ("research_job"), { "level", "colony_id" });
	ints (s ("raid"), { "colony_id" });
	int_values (s ("stats"));
	for (auto &c : s ("colonies").arr ())
	{
		ints (c, { "id", "planet_id", "radius" });
		for (auto &t : c ("tiles").dct ().items) ints (t.second, { "q", "r", "s", "b", "v" });
		for (auto &bp : c ("buildings").dct ().items)
		{
			Var b = bp.second;
			// sauvegardes d'avant les bâtiments sur plusieurs cases : une case, orientation 0
			if (!b.has ("size")) b["size"] = 1;
			if (!b.has ("dir")) b["dir"] = 0;
			ints (b, { "id", "level", "q", "r", "power", "size", "dir" });
		}
		for (auto &j : c ("jobs").arr ()) ints (j, { "id", "q", "r", "building_id", "level", "from_q", "from_r", "from_dir" });
		for (auto &item : c ("ship_queue").arr ()) ints (item, { "id", "count", "remaining" });
		int_values (c ("ships"));
	}
	for (auto &p : s ("planets").arr ())
	{
		ints (p, { "id", "size", "level", "seed", "colony_id", "turrets", "empire_id" });
		int_values (p ("garrison"));
		if (p ("spy").has ("garrison")) int_values (p ("spy") ("garrison"));
	}
	for (auto &f : s ("fleets").arr ())
	{
		ints (f, { "id", "origin_colony", "origin_planet", "target_planet", "owner" });
		int_values (f ("ships"));
	}
	ints (s, { "empire_serial" });
	if (s.has ("tutorial")) ints (s ("tutorial"), { "step" });
	for (auto &e : s ("empires").arr ())
	{
		ints (e, { "id", "eco", "tech", "defense", "grudge" });
		int_values (e ("fleet"));
		Var planets = e ("planets");
		for (auto &v : planets.arr ()) const_cast<Var &> (v) = v.i ();
	}
}
}
