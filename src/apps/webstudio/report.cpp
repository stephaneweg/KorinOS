//
// report.cpp -- lire toutes les pages, et dire ce qui ne va pas (report.h)
//
#include "report.h"
#include <algorithm>
#include <set>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

namespace ws {

int Report::count (int level, int cat) const { int n = 0; for (const Finding &f : found) n += RULES[f.rule].level == level && (cat < 0 || RULES[f.rule].cat == cat); return n; }
static Str stamp ()
{
	time_t t = time (0);
	struct tm *m = localtime (&t);
	return fmt ("%04d-%02d-%02d %02d:%02d:%02d", m->tm_year + 1900, m->tm_mon + 1, m->tm_mday, m->tm_hour, m->tm_min, m->tm_sec);
}
static void add (Report &r, const char *id, const Str &page, const Str &a = "", const Str &b = "", int line = -1, int col = 0)
{
	Finding f;
	f.rule = rule (id); f.page = page; f.a = a; f.b = b; f.line = line; f.col = col;
	if (r.found.size () < 5000) r.found.push_back (f);
}
struct Title { Str text, page; };
static Str title_of (const std::vector<Tag> &t) { for (const Tag &x : t) if (x.name == "title") return trim (entities (x.text)); return ""; }
static void timing (Report &r, const Str &page, const Reply &a) { if (a.ms > 1000) add (r, "slow", page, fmt ("%d,%d s", a.ms / 1000, a.ms / 100 % 10)); }

void read_site (const Site &s, const Str &base, Job &j, Report &r)
{
	r = Report ();
	r.base = base; r.when = stamp ();
	double t0 = now ();
	std::vector<const Entry *> pages;
	for (const Entry &e : s.files)
	{
		if (e.dir) continue;
		if (is_page (e.rel) && !begins (e.rel, ".data/")) pages.push_back (&e);
		if (is_database (e.rel) && !begins (e.rel, ".")) add (r, "database", e.rel, e.rel);
	}
	j.total = (int) pages.size ();
	std::vector<Title> titles;
	for (const Entry *e : pages)
	{
		if (j.stop) { r.stopped = true; break; }
		j.say (e->rel);
		Reply a = http_get (base + url_encode (e->rel), &j.stop);
		if (!a.status) { if (a.error == NE_STOP) { r.stopped = true; break; } r.error = a.error; r.detail = a.detail; if (a.error == NE_CONNECT) break; }
		j.done++;
		Str src;
		read_all (s.path (e->rel), src);
		bool program = has (src, "<?");
		if (a.status >= 400 && !(program && a.status == 404)) add (r, "status", e->rel, e->rel, num (a.status));
		r.pages++;
		r.bytes += a.size;
		timing (r, e->rel, a);
		const Str &text = program ? a.body : src;
		std::vector<Problem> p;
		check_file (s, e->rel, text, p, true);
		const bool bit = !has (lower (text), "<body") && !has (lower (text), "<html"), lost = base_name (e->rel) == "404.html";
		for (const Problem &x : p)
		{
			if (lost && (x.rule == rule ("description") || x.rule == rule ("h1"))) continue;
			add (r, RULES[x.rule].id, e->rel, x.a, x.b, program ? -1 : x.line, x.col);
		}
		if (bit) continue;
		std::vector<Tag> t;
		parse_tags (text, t);
		Str title = title_of (t);
		if (!title.empty ()) { bool twice = false; for (const Title &q : titles) if (q.text == title) { add (r, "title-twice", e->rel, q.page, title); twice = true; break; } if (!twice) titles.push_back ({ title, e->rel }); }
		// son poids, avec ce qu'elle demande
		long long all = a.size;
		std::set<Str> seen;
		for (const Tag &x : t)
		{
			Str h = x.name == "img" || x.name == "script" ? x.val ("src") : x.name == "link" && has (x.val ("rel"), "stylesheet") ? x.val ("href") : Str ();
			if (h.empty ()) continue;
			Str f = target_of (s, follow (e->rel, h));
			const Entry *q = f.empty () ? 0 : s.file (f);
			if (q && seen.insert (f).second && x.val ("loading") != "lazy") all += q->size;
			if (!f.empty ()) r.links++;
		}
		for (const Tag &x : t) if (x.name == "a" && x.get ("href")) r.links++;
		if (all > 3 << 20) add (r, "heavy-page", e->rel, size_text (all));
	}
	// les feuilles de style, les scripts, les donnees
	if (!r.stopped) for (const Entry &e : s.files)
	{
		if (e.dir || is_page (e.rel) || e.size > 2 << 20 || begins (e.rel, ".")) continue;
		Lang l = lang_of (e.rel);
		if ((l != L_CSS && l != L_JS && l != L_JSON) || ends (e.rel, ".min.js") || ends (e.rel, ".min.css")) continue;
		Str src;
		std::vector<Problem> p;
		if (!read_all (s.path (e.rel), src)) continue;
		check_file (s, e.rel, src, p, true);
		for (const Problem &x : p) add (r, RULES[x.rule].id, e.rel, x.a, x.b, x.line, x.col);
	}
	r.ms = (int) ((now () - t0) * 1000);
}

static Str absolute (const Url &from, const Str &href)			// vide : ailleurs que des pages
{
	Link l = follow ("", href);
	if (l.kind == LK_OUT) return begins (href, "//") ? (from.https ? "https:" : "http:") + trim (href) : trim (href);
	if (l.kind != LK_FILE) return "";
	Str h = trim (href);
	h = h.substr (0, h.find ('#'));
	Url u = from;
	Str q = h.find ('?') == Str::npos ? Str () : h.substr (h.find ('?')), here = from.path.substr (1, from.path.find ('?') == Str::npos ? Str::npos : from.path.find ('?') - 1);
	Link f = follow (here, h);
	u.path = "/" + url_encode (f.rel) + q;
	return u.text ();
}
void read_web (const Str &url, Job &j, Report &r, int most)
{
	r = Report ();
	r.when = stamp ();
	double t0 = now ();
	Url home;
	r.base = url;
	if (!home.parse (url)) { r.error = NE_HOST; r.detail = url; return; }
	Strs todo { home.text () };
	std::set<Str> known { home.text () };
	std::vector<Title> titles;
	struct Ref { Str url, page; int line; bool nav; };
	std::vector<Ref> refs;
	std::map<Str, int> state;
	for (size_t i = 0; i < todo.size () && r.pages < most; i++)
	{
		if (j.stop) { r.stopped = true; break; }
		j.say (todo[i]);
		j.total = (int) std::min (todo.size (), (size_t) most);
		Reply a = http_get (todo[i], &j.stop);
		j.done = (int) i + 1;
		state[todo[i]] = a.status ? a.status : -1;
		if (!i && !a.status) { r.error = a.error; r.detail = a.detail; return; }
		Url at;
		at.parse (a.url);
		if (!i) { home = at; r.base = a.url; }
		if (at.host != home.host) continue;
		Str page = at.path;
		if (a.status >= 400) { if (!i || (a.status != 404 && a.status != 410)) add (r, "status", page, page, num (a.status)); continue; }	// (404 : dit plus bas, a la page qui y mene)
		if (!has (lower (a.head ("content-type")), "html")) continue;
		r.pages++;
		r.bytes += a.size;
		timing (r, page, a);
		Site none;
		std::vector<Problem> p;
		check_file (none, "index.html", a.body, p, true);
		for (const Problem &x : p) if (!in_words ("link resource case anchor", RULES[x.rule].id)) add (r, RULES[x.rule].id, page, x.a, x.b, x.line, x.col);
		std::vector<Tag> t;
		parse_tags (a.body, t);
		Lines at2 (a.body);
		Str title = title_of (t);
		if (!title.empty ()) { bool twice = false; for (const Title &q : titles) if (q.text == title) { add (r, "title-twice", page, q.page, title); twice = true; break; } if (!twice) titles.push_back ({ title, page }); }
		for (const Tag &x : t)
		{
			bool nav = x.name == "a" || x.name == "area";
			Str h = nav || x.name == "link" ? x.val ("href") : in_words ("img script source iframe video audio", x.name) ? x.val ("src") : Str ();
			if (h.empty () || (x.name == "link" && !in_words ("stylesheet icon", x.val ("rel")))) continue;
			Str to = absolute (at, h);
			Url u;
			if (to.empty () || !u.parse (to)) continue;
			int l, c;
			at2.find (x.at, &l, &c);
			refs.push_back ({ u.text (), page, l, nav });
			r.links++;
			if (nav && u.host == home.host && (is_page (u.path.substr (0, u.path.find ('?'))) || ext_of (u.path.substr (0, u.path.find ('?'))).empty ()) && known.insert (u.text ()).second) todo.push_back (u.text ());
		}
	}
	// les liens du site qui n'ont pas ete lus
	int asked = 0;
	for (const Ref &f : refs)
	{
		if (j.stop) { r.stopped = true; break; }
		Url u;
		u.parse (f.url);
		if (u.host != home.host) continue;
		if (!state.count (f.url))
		{
			if (asked++ >= 300) continue;
			j.say (f.url);
			Reply a = http_get (f.url, &j.stop, true);
			if (a.status == 405 || a.status == 501) a = http_get (f.url, &j.stop, false, 1024);
			state[f.url] = a.status ? a.status : -1;
		}
		int st = state[f.url];
		if (st == 404 || st == 410) add (r, f.nav ? "link" : "resource", f.page, u.path, "", f.line);
	}
	r.ms = (int) ((now () - t0) * 1000);
}

// ---- gardes ------------------------------------------------------------------------------------------------------------------------------
static Str clean (Str s) { for (char &c : s) if (c == '\t' || c == '\n' || c == '\r') c = ' '; return s; }
bool save_report (const Str &root, Report &r)
{
	Str s = fmt ("webstudio-report\t1\t%s\t%s\t%d\t%d\t%d\t%lld\t%d\t%d\t%d\n", r.when.c_str (), clean (r.base).c_str (), r.pages, r.links, r.ms, r.bytes, r.count (LV_ERROR), r.count (LV_WARN), r.count (LV_NOTE));
	for (const Finding &f : r.found) s += fmt ("%s\t%d\t%d\t%s\t%s\t%s\n", RULES[f.rule].id, f.line, f.col, clean (f.page).c_str (), clean (f.a).c_str (), clean (f.b).c_str ());
	r.file = root + "/.webstudio/reports/" + replaced (replaced (r.when, ":", ""), " ", "-") + ".tsv";
	bool ok = write_all (r.file, s);
	std::vector<Report> old = old_reports (root);				// (les trente derniers)
	for (size_t i = 30; i < old.size (); i++) unlink (old[i].file.c_str ());
	return ok;
}
bool load_report (const Str &file, Report &r, bool head)
{
	Str s;
	r = Report ();
	if (!read_all (file, s)) return false;
	Strs l = split (s, '\n');
	Strs h = split (l[0], '\t');
	if (h.size () < 11 || h[0] != "webstudio-report") return false;
	r.file = file; r.when = h[2]; r.base = h[3]; r.pages = atoi (h[4].c_str ()); r.links = atoi (h[5].c_str ()); r.ms = atoi (h[6].c_str ()); r.bytes = atoll (h[7].c_str ());
	(void) head;
	for (size_t i = 1; i < l.size (); i++)
	{
		Strs f = split (l[i], '\t');
		if (f.size () < 6) continue;
		bool ok = false;
		for (int k = 0; k < RULE_COUNT; k++) if (f[0] == RULES[k].id) ok = true;
		if (ok) add (r, f[0].c_str (), f[3], f[4], f[5], atoi (f[1].c_str ()), atoi (f[2].c_str ()));
	}
	return true;
}
std::vector<Report> old_reports (const Str &root)
{
	std::vector<Report> v;
	std::vector<Entry> e;
	walk (root + "/.webstudio/reports", e);
	for (size_t i = e.size (); i-- > 0; ) { Report r; if (!e[i].dir && load_report (root + "/.webstudio/reports/" + e[i].rel, r, true)) v.push_back (r); }
	return v;
}
void drop_report (const Str &file) { unlink (file.c_str ()); }

} // namespace ws
