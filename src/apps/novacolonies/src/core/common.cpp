// common.cpp -- Hex, Fmt, I18n (portés de hex.gd, fmt.gd, i18n.gd) et quelques fonctions de fichier.
#include "core/common.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <dirent.h>
#include <map>
#include <sys/stat.h>
#include <unistd.h>

// ---------------------------------------------------------------- fichiers

static std::string s_game_root, s_conv_root;

void set_res_roots (const std::string &game, const std::string &converted)
{
	s_game_root = game;
	s_conv_root = converted;
}

std::string res (const std::string &path)
{
	if (!starts_with (path, "res://")) return path;
	std::string rel = path.substr (6);
	if (ends_with (rel, ".fbx")) return s_conv_root + "/" + rel.substr (0, rel.size () - 4) + ".gltf";
	return s_game_root + "/" + rel;
}

double unix_now ()
{
	struct timespec t;
	clock_gettime (CLOCK_REALTIME, &t);
	return (double) t.tv_sec + t.tv_nsec / 1e9;
}

std::string user_dir ()
{
	static std::string dir;
	if (dir.empty ())
	{
		const char *h = getenv ("HOME");
		dir = std::string (h && *h ? h : "/home") + "/.novacolonies";
		mkdir (dir.c_str (), 0755);
	}
	return dir;
}

std::string read_text (const std::string &path, bool *ok)
{
	FILE *f = fopen (path.c_str (), "rb");
	if (!f)
	{
		if (ok) *ok = false;
		return "";
	}
	std::string s;
	char b[65536];
	size_t n;
	while ((n = fread (b, 1, sizeof b, f)) > 0) s.append (b, n);
	fclose (f);
	if (ok) *ok = true;
	return s;
}

bool write_text (const std::string &path, const std::string &text)
{
	FILE *f = fopen (path.c_str (), "wb");
	if (!f) return false;
	size_t n = fwrite (text.data (), 1, text.size (), f);
	bool ok = fclose (f) == 0 && n == text.size ();
	return ok;
}

bool file_exists (const std::string &path)
{
	struct stat st;
	return stat (path.c_str (), &st) == 0;
}

// ---------------------------------------------------------------- I18n

namespace I18n {
std::string language = "fr";
static const char *SOURCE = "fr";
static const char *DEFAULT = "en";
static std::string s_dir;
static std::map<std::string, std::string> s_table;
static std::vector<std::string> s_available;

void set_locale_dir (const std::string &dir)
{
	s_dir = dir;
	s_available.clear ();
}

static std::string po_unquote (const std::string &line)
{
	size_t a = line.find ('"'), b = line.rfind ('"');
	if (a == std::string::npos || b <= a) return "";
	std::string s = line.substr (a + 1, b - a - 1), o;
	for (size_t n = 0; n < s.size (); n++)
	{
		if (s[n] == '\\' && n + 1 < s.size ())
		{
			char c = s[++n];
			o += c == 'n' ? '\n' : c == 't' ? '\t' : c;
		}
		else o += s[n];
	}
	return o;
}

// lit un .po (msgid / msgstr, lignes continuées)
static void load_po (const std::string &code)
{
	s_table.clear ();
	std::string text = read_text (s_dir + "/" + code + ".po");
	std::string id, str, *cur = nullptr;
	auto flush = [&] () {
		if (!id.empty () && !str.empty ()) s_table[id] = str;
		id.clear ();
		str.clear ();
		cur = nullptr;
	};
	for (auto &raw : split (text, "\n"))
	{
		std::string l = strip (raw);
		if (starts_with (l, "msgid "))
		{
			flush ();
			id = po_unquote (l);
			cur = &id;
		}
		else if (starts_with (l, "msgstr "))
		{
			str = po_unquote (l);
			cur = &str;
		}
		else if (!l.empty () && l[0] == '"' && cur) *cur += po_unquote (l);
		else if (l.empty ()) { if (cur == &str) flush (); }
	}
	flush ();
}

std::string t (const std::string &text)
{
	if (language == SOURCE) return text;
	auto it = s_table.find (text);
	return it == s_table.end () ? text : it->second;
}

std::string display_name (const std::string &code)
{
	static const std::map<std::string, std::string> names = {
		{ "fr", "Français" }, { "en", "English" }, { "nl", "Nederlands" }, { "de", "Deutsch" }, { "es", "Español" },
		{ "it", "Italiano" }, { "pt", "Português" }, { "pl", "Polski" }, { "sv", "Svenska" }, { "da", "Dansk" },
		{ "ja", "日本語" },
	};
	auto it = names.find (code);
	return it == names.end () ? code : it->second;
}

std::vector<std::string> available ()
{
	if (!s_available.empty ()) return s_available;
	std::vector<std::string> out = { SOURCE };
	if (DIR *d = opendir (s_dir.c_str ()))
	{
		while (struct dirent *e = readdir (d))
		{
			std::string n = e->d_name;
			if (ends_with (n, ".po"))
			{
				std::string c = n.substr (0, n.size () - 3);
				c = c.substr (0, c.find ('_'));
				if (std::find (out.begin (), out.end (), c) == out.end ()) out.push_back (c);
			}
		}
		closedir (d);
	}
	std::sort (out.begin (), out.end (), [] (const std::string &a, const std::string &b) { return display_name (a) < display_name (b); });
	s_available = out;
	return out;
}

static std::string settings_path () { return user_dir () + "/settings.json"; }

void set_language (const std::string &code, bool remember)
{
	language = code;
	if (code != SOURCE) load_po (code);
	else s_table.clear ();
	if (remember)
	{
		Var cfg = json_parse (read_text (settings_path ()));
		if (!cfg.is_dict ()) cfg = D ();
		cfg["language"] = code;
		write_text (settings_path (), json_stringify (cfg, "\t"));
	}
}

void load_saved ()
{
	Var cfg = json_parse (read_text (settings_path ()));
	std::string code = cfg.is_dict () ? cfg.get ("language", DEFAULT).s () : DEFAULT;
	auto av = available ();
	if (std::find (av.begin (), av.end (), code) == av.end ())
		code = std::find (av.begin (), av.end (), DEFAULT) != av.end () ? DEFAULT : SOURCE;
	set_language (code, false);
}

std::string thousands_separator ()
{
	if (language == "en" || language == "ja") return ",";
	if (language == "fr" || language == "sv" || language == "pl") return " ";
	return ".";
}

std::string decimal_separator () { return (language == "en" || language == "ja") ? "." : ","; }
}

// ---------------------------------------------------------------- Hex

namespace Hex {
const V2i DIRS[6] = { { 1, 0 }, { 0, 1 }, { -1, 1 }, { -1, 0 }, { 0, -1 }, { 1, -1 } };

std::string key (int q, int r) { return std::to_string (q) + "," + std::to_string (r); }

V2i parse_key (const std::string &k)
{
	size_t c = k.find (',');
	return { atoi (k.c_str ()), c == std::string::npos ? 0 : atoi (k.c_str () + c + 1) };
}

int distance (V2i a, V2i b)
{
	int dq = a.x - b.x, dr = a.y - b.y;
	return (std::abs (dq) + std::abs (dq + dr) + std::abs (dr)) / 2;
}

V3 to_world (int q, int r, double size) { return { size * SQRT3 * (q + r * 0.5), 0.0, size * 1.5 * r }; }

V2i from_world (V3 p, double size)
{
	double qf = (SQRT3 / 3.0 * p.x - p.z / 3.0) / size;
	double rf = (2.0 / 3.0 * p.z) / size;
	return round_axial (qf, rf);
}

V2i round_axial (double qf, double rf)
{
	double sf = -qf - rf;
	double q = std::round (qf), r = std::round (rf), s = std::round (sf);
	double dq = std::fabs (q - qf), dr = std::fabs (r - rf), ds = std::fabs (s - sf);
	if (dq > dr && dq > ds) q = -r - s;
	else if (dr > ds) r = -q - s;
	return { (int) q, (int) r };
}

V3 corner (int i, double size)
{
	double a = (60.0 * i - 30.0) * M_PI / 180.0;
	return { size * std::cos (a), 0.0, size * std::sin (a) };
}

std::vector<V2i> ring (V2i center, int radius)
{
	std::vector<V2i> out;
	if (radius <= 0)
	{
		out.push_back (center);
		return out;
	}
	V2i h = center + DIRS[4] * radius;
	for (int i = 0; i < 6; i++)
		for (int j = 0; j < radius; j++)
		{
			out.push_back (h);
			h += DIRS[i];
		}
	return out;
}

std::vector<V2i> spiral (V2i center, int radius)
{
	std::vector<V2i> out;
	for (int k = 0; k <= radius; k++)
	{
		auto r = ring (center, k);
		out.insert (out.end (), r.begin (), r.end ());
	}
	return out;
}
}

// ---------------------------------------------------------------- Fmt

namespace Fmt {
std::string num (double v)
{
	double a = std::fabs (v);
	std::string dec = I18n::decimal_separator ();
	if (a >= 1e6) return replace_all (fmt ("%.2fM", { v / 1e6 }), ".", dec);
	if (a >= 1e5) return fmt ("%dk", { (long) (v / 1000.0) });
	if (a >= 1e4) return replace_all (fmt ("%.1fk", { v / 1000.0 }), ".", dec);
	return group ((long) std::floor (v));
}

std::string group (long n)
{
	bool neg = n < 0;
	std::string s = std::to_string (std::labs (n));
	std::string sep = I18n::thousands_separator ();
	std::string out;
	while (s.size () > 3)
	{
		out = sep + s.substr (s.size () - 3) + out;
		s = s.substr (0, s.size () - 3);
	}
	out = s + out;
	return neg ? "-" + out : out;
}

std::string rate (double v) { return std::string (v >= 0.0 ? "+" : "") + num (v) + I18n::t ("/h"); }

std::string dur (double seconds)
{
	long s = (long) std::ceil (maxf (0.0, seconds));
	long d = s / 86400, h = (s / 3600) % 24, m = (s / 60) % 60, sec = s % 60;
	if (d > 0) return fmt (I18n::t ("%dj %02dh"), { d, h });
	if (h > 0) return fmt (I18n::t ("%dh %02dm"), { h, m });
	if (m > 0) return fmt ("%d:%02d", { m, sec });
	return fmt ("%ds", { sec });
}

std::string cost (const Var &c)
{
	std::vector<std::string> parts;
	for (auto &res : Defs::RES.arr ())
		if (c.get (res, 0.0).f () > 0.0)
			parts.push_back (num (c.at (res).f ()) + " " + I18n::t (Defs::RES_INFO.at (res).at ("name").s ()));
	return parts.empty () ? I18n::t ("Gratuit") : join (parts, " · ");
}

std::string clock (double unix)
{
	time_t t = (time_t) unix;
	struct tm tm;
	gmtime_r (&t, &tm);
	return fmt ("%02d:%02d", { tm.tm_hour, tm.tm_min });
}
}
