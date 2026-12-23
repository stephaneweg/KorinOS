//
// starter.cpp -- un site neuf, un fichier neuf (starter.h ; leurs textes : starters.h)
//
#include "starter.h"
#include "starters.h"
#include <algorithm>
#include <stdlib.h>
#include <time.h>

namespace ws {

std::vector<Starter> starters (const Str &installed)
{
	std::vector<Starter> v;
	auto base = [&] (const char *id, const char *name, const char *about) { Starter s; s.id = id; s.name = name; s.about = about; v.push_back (s); };
	base ("empty", "Vide", "Un dossier et un index.html minimal.");
	base ("page", "Page simple", "Une page, sa feuille de style et son script.");
	base ("showcase", "Site vitrine", "Quatre pages au menu commun (accueil, services, contact, page 404) et une feuille de style.");
	std::vector<Entry> e;
	std::vector<Starter> more;
	walk (installed, e, 100000);
	for (const Entry &x : e)
	{
		if (base_name (x.rel) != "template.ini" || has (dir_name (x.rel), "/")) continue;
		Ini i;
		if (!i.load (join (installed, x.rel))) continue;
		Starter s;
		s.id = dir_name (x.rel); s.dir = join (installed, s.id);
		s.name = i.get ("name", s.id.c_str ()); s.about = i.get ("description");
		s.order = atoi (i.get ("order", "1000").c_str ());
		if (exists (s.dir + "/preview.png")) s.picture = s.dir + "/preview.png";
		for (const Str &p : i.all ("palette"))
		{
			Strs f = split (p, '|');
			if (f.size () < 3) continue;
			Palette q;
			q.id = trim (f[0]); q.name = trim (f[1]);
			for (const Str &c : split (f[2], '#')) if (trim (c).size () == 6) q.colors.push_back ((unsigned) strtoul (trim (c).c_str (), 0, 16));
			if (relative_ok (q.id)) s.palettes.push_back (q);
		}
		more.push_back (s);
	}
	std::stable_sort (more.begin (), more.end (), [] (const Starter &a, const Starter &b) { return a.order < b.order; });
	v.insert (v.end (), more.begin (), more.end ());
	return v;
}
static Str filled (Str t, const Str &site)
{
	time_t now = time (0);
	struct tm tm;
	gmtime_r (&now, &tm);
	size_t n = site.empty () ? 0 : 1;
	while (n && n < 4 && n < site.size () && ((unsigned char) site[n] & 0xC0) == 0x80) n++;
	Str first = site.substr (0, n);
	if (n == 1 && first[0] >= 'a' && first[0] <= 'z') first[0] -= 32;
	return replaced (replaced (replaced (t, "{{SITE}}", site), "{{YEAR}}", num (tm.tm_year + 1900)), "{{INITIAL}}", first);
}
static bool copy (const Str &from, const Str &to, const Str &site)
{
	Str s;
	return read_all (from, s) && write_all (to, is_text (from) ? filled (s, site) : s);
}
bool put_palette (const Starter &t, int k, const Str &dir)
{
	return k >= 0 && k < (int) t.palettes.size () && copy (t.dir + "/palettes/" + t.palettes[(size_t) k].id + ".css", dir + "/css/palette.css", base_name (dir));
}
bool palette_of (const Str &dir, Str &starter, Str &pal)
{
	Str s;
	if (!read_all (dir + "/css/palette.css", s)) return false;
	size_t k = s.find ("webstudio-palette:");
	if (k == Str::npos || k > 400) return false;
	for (k += 18; k < s.size () && s[k] == ' '; k++) ;
	Strs f = split (s.substr (k, s.find_first_of (" *\r\n", k) - k), '/');
	if (f.size () != 2) return false;
	starter = f[0]; pal = f[1];
	return true;
}
bool make_site (const Starter &t, int pal, const Str &dir, bool database)
{
	const Str site = base_name (dir);
	bool ok = make_dirs (dir);
	auto put = [&] (const char *rel, const Str &s) { ok = write_all (join (dir, rel), s) && ok; };
	if (!t.dir.empty ())
	{
		std::vector<Entry> e;
		walk (t.dir, e, 100000);
		for (const Entry &x : e)
		{
			if (x.rel == "template.ini" || x.rel == "preview.png" || x.rel == "palettes" || begins (x.rel, "palettes/")) continue;
			if (x.dir) ok = make_dirs (join (dir, x.rel)) && ok;
			else ok = copy (join (t.dir, x.rel), join (dir, x.rel), site) && ok;
		}
		if (!t.palettes.empty ()) ok = put_palette (t, std::max (pal, 0), dir) && ok;
	}
	else if (t.id == "empty") put ("index.html", fmt (T_EMPTY_INDEX, site.c_str (), site.c_str ()));
	else if (t.id == "page") { put ("index.html", fmt (T_PAGE_INDEX, site.c_str (), site.c_str ())); put ("css/style.css", T_STYLE); put ("js/app.js", T_SCRIPT); }
	else
	{
		static const struct { const char *file, *title, *body; } P[] = {
			{ "index.html", "Accueil", "    <h1>Bienvenue</h1>\n    <p>La page d'accueil du site.</p>\n" },
			{ "services.html", "Services", "    <h1>Services</h1>\n    <p>Ce que nous proposons.</p>\n" },
			{ "contact.html", "Contact", "    <h1>Contact</h1>\n    <p>\xC3\x89" "crivez-nous.</p>\n" },
			{ "404.html", "Page introuvable", "    <h1>Page introuvable</h1>\n    <p><a href=\"/\">Retour \xC3\xA0 l'accueil</a></p>\n" } };
		for (auto &p : P) put (p.file, fmt (T_SHOP_HEAD, (Str (p.title) + " - " + site).c_str (), site.c_str ()) + p.body + T_SHOP_FOOT);
		put ("css/style.css", T_STYLE);
	}
	if (database) ok = make_dirs (dir + "/.data") && ok;		// (la base elle-meme : data.cpp ; ce dossier n'est jamais servi)
	return ok;
}
Str new_file_text (const Str &rel)
{
	Str e = ext_of (rel), b = base_name (rel);
	b = b.substr (0, b.rfind ('.'));
	if (e == "html" || e == "htm") return fmt (T_NEW_HTML, b.c_str ());
	if (e == "json" || e == "webmanifest") return "{\n}\n";
	if (e == "svg") return "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 24 24\">\n</svg>\n";
	return "";
}
Str free_name (const Str &parent, const Str &wanted)
{
	Str n = wanted;
	for (int i = 2; exists (join (parent, n)); i++) n = wanted + "-" + num (i);
	return n;
}
Str site_name (const Str &typed)
{
	Str o;
	for (char c : fold (trim (typed)))
	{
		if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '_') o += c;
		else if (!o.empty () && o.back () != '-') o += '-';
	}
	while (!o.empty () && (o.back () == '-' || o.back () == '.')) o.pop_back ();
	while (!o.empty () && (o[0] == '.' || o[0] == '-')) o.erase (0, 1);
	return o;
}

} // namespace ws
