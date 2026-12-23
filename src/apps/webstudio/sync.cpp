//
// sync.cpp -- comparer, publier, recuperer (sync.h)
//
#include "sync.h"
#include <algorithm>
#include <fnmatch.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

namespace ws {

Strs Settings::usual () { return { ".data/", "*.db", "*.sqlite", "*.sqlite3", "node_modules/", "*.psd", "*.bak" }; }
bool Settings::load (const Str &root)
{
	*this = Settings ();
	Ini i;
	bool ok = i.load (root + "/.webstudio/remote.ini");
	r.host = i.get ("host"); r.user = i.get ("user"); r.dir = i.get ("folder"); r.pin = i.get ("certificate");
	r.port = atoi (i.get ("port", "21").c_str ());
	if (r.port < 1 || r.port > 65535) r.port = 21;
	r.tls = i.get ("tls", "1") != "0";
	url = i.get ("url");
	skip = i.all ("skip");
	if (!ok) skip = usual ();
	return ok;
}
bool Settings::save (const Str &root) const
{
	Ini i;
	i.v = { { "host", r.host }, { "port", num (r.port) }, { "user", r.user }, { "folder", r.dir }, { "tls", r.tls ? "1" : "0" }, { "certificate", r.pin }, { "url", url } };
	for (const Str &s : skip) i.v.push_back ({ "skip", s });
	return i.save (root + "/.webstudio/remote.ini", "# WebStudio : le serveur ou ce site est publie. Le mot de passe est dans le coffre, pas ici.\n");
}
bool skipped (const Strs &skip, const Str &rel, bool dir)
{
	Str b = base_name (rel);
	if (ends (b, ".ws-new") || b == ".git" || b == ".webstudio" || b == ".DS_Store" || b == "Thumbs.db") return true;
	if (b[0] == '.' && b != ".htaccess" && b != ".well-known" && b != ".data") return true;
	for (const Str &s : skip)
	{
		if (s.empty ()) continue;
		if (s.back () == '/') { Str d = s.substr (0, s.size () - 1); if (dir && (rel == d || (!has (d, "/") && b == d))) return true; continue; }
		if (!dir && fnmatch (lower (s).c_str (), lower (has (s, "/") ? rel : b).c_str (), 0) == 0) return true;
	}
	return false;
}
static bool under_skipped (const Strs &skip, const Str &rel)		// un des dossiers au-dessus
{
	for (Str d = dir_name (rel); !d.empty (); d = dir_name (d)) if (skipped (skip, d, true)) return true;
	return false;
}

// ---- ce qui etait pareil la derniere fois ---------------------------------------------------------------------------------------------------
void Sync::load_base ()
{
	m_base.clear ();
	Str s;
	if (!read_all (root + "/.webstudio/remote-state.tsv", s)) return;
	bool first = true;
	for (const Str &l : split (s, '\n'))
	{
		Strs f = split (l, '\t');
		if (first) { first = false; if (f.size () < 2 || f[1] != set.key () + "/" + set.r.dir) return; continue; }	// (un autre serveur : on repart de rien)
		if (f.size () < 6) continue;
		Base b;
		b.hash = f[1]; b.size = atoll (f[2].c_str ()); b.time = atoll (f[3].c_str ()); b.farSize = atoll (f[4].c_str ()); b.farTime = atoll (f[5].c_str ());
		m_base[f[0]] = b;
	}
}
bool Sync::save_base ()
{
	Str s = "webstudio-remote\t" + set.key () + "/" + set.r.dir + "\n";
	for (auto &b : m_base) s += b.first + "\t" + b.second.hash + "\t" + num (b.second.size) + "\t" + num (b.second.time) + "\t" + num (b.second.farSize) + "\t" + num (b.second.farTime) + "\n";
	return write_all (root + "/.webstudio/remote-state.tsv", s);
}
bool Sync::begin (Job &j, Ftp &f)
{
	error = FE_OK; netError = NE_OK; detail.clear (); print.clear ();
	j.say (set.r.host);
	f.stop = &j.stop;
	return f.open (set.r) || end (f, false);
}
bool Sync::end (Ftp &f, bool ok)
{
	if (!ok)
	{
		error = f.why ? f.why : (int) FE_REFUSED;
		netError = error == FE_NET ? f.net ().error : (int) NE_OK;
		if (error == FE_NET && !netError) netError = NE_LOST;
		detail = error == FE_NET ? f.net ().detail : f.detail;
		if (netError == NE_CERT) print = f.net ().print;
	}
	f.close ();
	return ok;
}
bool Sync::far_files (Job &j, Ftp &f, std::map<Str, Far> &out)
{
	Strs todo { "" };
	for (size_t i = 0; i < todo.size () && i < 5000; i++)
	{
		if (j.stop) { f.why = FE_NET; return false; }
		Str dir = todo[i];
		j.say (dir.empty () ? set.r.host : dir + "/");
		std::vector<Far> v;
		if (!f.list (dir, v)) return false;
		for (const Far &x : v)
		{
			Str rel = join (dir, x.name);
			if (skipped (set.skip, rel, x.dir)) continue;
			if (x.dir) { if (split (rel, '/').size () < 24) todo.push_back (rel); }
			else out[rel] = x;
		}
	}
	return true;
}
static Str today () { time_t t = ::time (0); struct tm *m = localtime (&t); return fmt ("%04d-%02d-%02d %02d:%02d", m->tm_year + 1900, m->tm_mon + 1, m->tm_mday, m->tm_hour, m->tm_min); }

void Sync::compare (Job &j)
{
	{ Hold h (m_mx); changes.clear (); }
	Ftp f;
	if (!begin (j, f)) return;
	load_base ();
	std::map<Str, Far> far;
	if (!far_files (j, f, far)) { end (f, false); return; }
	std::vector<Entry> here;
	walk (root, here);
	std::map<Str, Entry> near;
	for (const Entry &e : here) if (!e.dir && !skipped (set.skip, e.rel, false) && !under_skipped (set.skip, e.rel)) near[e.rel] = e;
	j.total = (int) near.size ();
	std::vector<Change> v;
	for (auto &n : near)
	{
		if (j.stop) { f.why = FE_NET; end (f, false); netError = NE_STOP; return; }
		j.done++;
		const Entry &e = n.second;
		auto r = far.find (n.first);
		auto b = m_base.find (n.first);
		Change c;
		c.rel = e.rel; c.size = e.size; c.time = e.time;
		if (r != far.end ()) { c.farSize = r->second.size; c.farTime = r->second.time; }
		if (r == far.end ()) { c.kind = b == m_base.end () ? CH_NEW : CH_FAR_GONE; if (c.kind == CH_NEW) c.act = DO_SEND; v.push_back (c); continue; }
		Str s, h;
		bool mine = true, theirs = true;
		if (b != m_base.end ())
		{
			const Base &o = b->second;
			if (o.size == e.size && o.time == e.time) mine = false;
			else if (o.size == e.size) { read_all (join (root, e.rel), s); h = sha256 (s); mine = h != o.hash; }
			theirs = c.farSize != o.farSize || (o.farTime && c.farTime && c.farTime != o.farTime);
			if (!mine && !theirs) { b->second.time = e.time; continue; }
		}
		if (mine && theirs && e.size == c.farSize)			// peut-etre la meme chose
		{
			bool same = e.size > 1 << 20;
			if (!same) { Str t; j.say (e.rel); if (!f.get (e.rel, t)) { end (f, false); return; } if (s.empty ()) read_all (join (root, e.rel), s); same = s == t; }
			if (same)
			{
				if (s.empty ()) read_all (join (root, e.rel), s);
				Base o;
				o.hash = sha256 (s); o.size = e.size; o.time = e.time; o.farSize = c.farSize; o.farTime = c.farTime;
				m_base[e.rel] = o;
				continue;
			}
		}
		c.kind = mine && theirs ? CH_BOTH : mine ? CH_CHANGED : CH_FAR_CHANGED;
		if (c.kind == CH_CHANGED) c.act = DO_SEND;
		v.push_back (c);
	}
	for (auto &r : far)
	{
		if (near.count (r.first)) continue;
		auto b = m_base.find (r.first);
		Change c;
		c.rel = r.first; c.farSize = r.second.size; c.farTime = r.second.time;
		bool theirs = b == m_base.end () || c.farSize != b->second.farSize || (b->second.farTime && c.farTime && c.farTime != b->second.farTime);
		c.kind = b == m_base.end () ? CH_FAR_NEW : theirs ? CH_FAR_CHANGED : CH_GONE;
		v.push_back (c);
	}
	for (auto b = m_base.begin (); b != m_base.end (); ) if (!near.count (b->first) && !far.count (b->first)) b = m_base.erase (b); else ++b;
	save_base ();
	std::stable_sort (v.begin (), v.end (), [] (const Change &a, const Change &b) { return a.rel < b.rel; });
	{ Hold h (m_mx); changes = v; }
	when = today ();
	end (f, true);
}
void Sync::keep (const Str &rel)
{
	Str s, p = join (root, rel);
	if (!read_all (p, s)) return;
	static Str day;
	if (day.empty ()) day = replaced (replaced (today (), ":", "h"), " ", "_");
	write_all (root + "/.webstudio/kept/" + day + "/" + rel, s);
}
void Sync::apply (Job &j)
{
	sent = taken = dropped = 0;
	int n = 0;
	for (const Change &c : changes) n += c.act != DO_NOTHING;
	Ftp f;
	if (!n || !begin (j, f)) return;
	load_base ();
	j.total = n;
	bool ok = true;
	// les pages en dernier : une page neuve ne demande jamais un fichier qui n'est pas encore la
	std::vector<size_t> order;
	for (size_t i = 0; i < changes.size (); i++) if (changes[i].act != DO_NOTHING) order.push_back (i);
	std::stable_sort (order.begin (), order.end (), [&] (size_t a, size_t b) { auto k = [&] (size_t i) { return changes[i].act >= DO_DROP_FAR ? 2 : is_page (changes[i].rel) ? 1 : 0; }; return k (a) < k (b); });
	for (size_t i : order)
	{
		Change &c = changes[i];
		if (j.stop) { f.why = FE_NET; ok = false; break; }
		j.say (c.rel);
		const Str p = join (root, c.rel);
		Str s;
		Base b;
		if (c.act == DO_SEND)
		{
			if (!read_all (p, s)) { f.why = FE_REFUSED; f.detail = c.rel; ok = false; break; }
			if (!(ok = f.make_dir (dir_name (c.rel)) && f.put (c.rel, s))) break;
			b.hash = sha256 (s); b.size = (long long) s.size (); b.time = file_time (p);
			long long sz = 0, tm = 0;
			b.farSize = b.size;
			if (f.stat (c.rel, &sz, &tm)) { b.farSize = sz; b.farTime = tm; } else if (f.why == FE_NET) { ok = false; break; } else f.why = FE_OK;
			m_base[c.rel] = b;
			sent++;
		}
		else if (c.act == DO_TAKE)
		{
			if (!(ok = f.get (c.rel, s))) break;
			keep (c.rel);
			if (!write_all (p, s)) { f.why = FE_REFUSED; f.detail = c.rel; ok = false; break; }
			b.hash = sha256 (s); b.size = (long long) s.size (); b.time = file_time (p); b.farSize = c.farSize; b.farTime = c.farTime;
			m_base[c.rel] = b;
			taken++;
		}
		else if (c.act == DO_DROP_FAR)
		{
			if (!(ok = f.drop (c.rel))) break;
			for (Str d = dir_name (c.rel); !d.empty () && !exists (join (root, d)); d = dir_name (d)) { std::vector<Far> v; if (!f.list (d, v) || !v.empty () || !f.drop_dir (d)) break; }
			f.why = FE_OK;
			m_base.erase (c.rel);
			dropped++;
		}
		else if (c.act == DO_DROP_HERE) { keep (c.rel); unlink (p.c_str ()); m_base.erase (c.rel); dropped++; }
		c.act = -1;
		j.done++;
		if (j.done % 20 == 0) save_base ();
	}
	save_base ();
	bool stopped = j.stop;
	end (f, ok);
	if (stopped && !ok) { error = FE_NET; netError = NE_STOP; }
	Hold h (m_mx);
	changes.erase (std::remove_if (changes.begin (), changes.end (), [] (const Change &c) { return c.act == -1; }), changes.end ());
}
bool Sync::look (Job &j, const Str &rel, Str &far) { Ftp f; return begin (j, f) && end (f, f.get (rel, far)); }
bool Sync::test (Job &j)
{
	Ftp f;
	std::vector<Far> v;
	return begin (j, f) && end (f, f.list ("", v));
}
void Sync::pull (Job &j)
{
	compare (j);
	if (error) return;
	for (Change &c : changes) c.act = c.kind == CH_FAR_NEW ? DO_TAKE : DO_NOTHING;
	if (!changes.empty ()) apply (j);
}

} // namespace ws
