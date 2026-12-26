//
// files.cpp -- Korin EDK : les fichiers du moteur : téléchargements en cours (leur état, la vérification des parties, la
// fin), fichiers partagés (parcours des dossiers, empreintes), et ce qui se garde d'une fois à l'autre.
//
#include "impl.h"
#include <dirent.h>
#include <unistd.h>

namespace edk {

static std::string trimSlash (std::string s) { while (s.size () > 1 && s.back () == '/') s.pop_back (); return s; }

PartFile *Engine::Impl::findFile (u32 id)
{
	for (auto &f : files) if (f->id == id) return f.get ();
	return 0;
}
PartFile *Engine::Impl::findFile (const Hash &h)
{
	for (auto &f : files) if (f->m.hash == h && f->state != FS_DONE) return f.get ();
	return 0;
}

std::string Engine::Impl::incomingOf (int cat)
{
	if (cat > 0 && cat <= (int) prefs.cats.size () && !prefs.cats[(size_t) cat - 1].folder.empty ()) return trimSlash (prefs.cats[(size_t) cat - 1].folder);
	return trimSlash (prefs.incoming);
}

void Engine::Impl::loadParts ()
{
	std::string t = trimSlash (prefs.temp);
	makeDirs (t);
	DIR *d = opendir (t.c_str ());
	if (!d) return;
	std::vector<std::string> names;
	while (dirent *e = readdir (d))
	{
		std::string n = e->d_name;
		if (n.size () > 9 && n.compare (n.size () - 9, 9, ".part.met") == 0) names.push_back (n);
	}
	closedir (d);
	std::sort (names.begin (), names.end ());
	for (auto &n : names)
	{
		std::vector<u8> b;
		PartMeta m;
		if (!readFile (t + "/" + n, b) || !parsePartMeta (std::string (b.begin (), b.end ()), m))
		{
			log (fmt (T ("État de téléchargement illisible : %s"), n.c_str ()));
			continue;
		}
		if (findFile (m.hash)) continue;
		auto f = std::make_unique<PartFile> ();
		f->id = nextFile++;
		f->path = t + "/" + n.substr (0, n.size () - 4);
		f->m = m;
		u64 size, mtime;
		bool dir;
		if (!fileInfo (f->path, size, mtime, dir))
		{				// (les données ont disparu : tout est à refaire)
			f->m.gaps = { { 0, m.size } };
			f->m.verified.clear ();
		}
		else if (size < m.size) rangeAdd (f->m.gaps, size, m.size);
		f->state = m.state == FS_PAUSED || m.state == FS_STOPPED || m.state == FS_DONE ? m.state : FS_WAITING;
		if (f->state == FS_DONE) f->state = FS_WAITING;
		f->m.verified.resize (f->parts ());
		for (u32 p = 0; p < f->parts (); p++) if (!f->partFull (p)) f->m.verified[p] = 0;
		f->checking.assign (f->parts (), false);
		f->avail.assign (f->parts (), 0);
		PartFile &r = *f;
		files.push_back (std::move (f));
		checkParts (r);
		for (auto &s : r.m.sources) addSource (r, s.first, s.first, s.second, 0, 0, 0, SRC_SAVED);
	}
}

// les fichiers du prototype (~/projects/korinedk/downloads) : pris là où ils sont, en pause
void Engine::Impl::importOld ()
{
	std::string from = dir.substr (0, dir.rfind ('/')) + "/projects/korinedk/downloads";
	DIR *d = opendir (from.c_str ());
	if (!d) return;
	std::vector<std::string> names;
	while (dirent *e = readdir (d))
	{
		std::string n = e->d_name;
		if (n.size () > 9 && n.compare (n.size () - 9, 9, ".part.met") == 0) names.push_back (n);
	}
	closedir (d);
	for (auto &n : names)
	{
		std::vector<u8> b;
		PartMeta m;
		if (!readFile (from + "/" + n, b) || !parsePartMeta (std::string (b.begin (), b.end ()), m) || findFile (m.hash)) continue;
		auto f = std::make_unique<PartFile> ();
		f->id = nextFile++;
		f->path = from + "/" + n.substr (0, n.size () - 4);
		f->m = m;
		f->state = m.state;
		f->m.added = epoch ();
		f->m.verified.resize (f->parts ());
		f->checking.assign (f->parts (), false);
		f->avail.assign (f->parts (), 0);
		u64 size, mtime;
		bool isDir;
		if (!fileInfo (f->path, size, mtime, isDir)) continue;
		if (size < m.size) rangeAdd (f->m.gaps, size, m.size);
		checkParts (*f);
		files.push_back (std::move (f));
	}
}

void Engine::Impl::saveFile (PartFile &f, bool)
{
	if (f.state == FS_DONE || f.state == FS_COMPLETING) return;
	f.m.state = f.state;
	f.m.sources.clear ();
	for (auto &e : peers)
	{
		Peer &p = *e.second;
		if (p.file == &f && p.ip && !p.lowId && p.port && p.partsKnown && f.m.sources.size () < 20) f.m.sources.push_back ({ p.ip, p.port });
	}
	f.saved = now;
	f.dirty = false;
	std::string path = f.path + ".met", text = partMetaText (f.m);
	io ([path, text] { writeFile (path, text.data (), text.size ()); });
}

void Engine::Impl::setState (PartFile &f, int state)
{
	if (f.state == FS_DONE || f.state == FS_COMPLETING || f.state == state) return;
	bool was = f.running ();
	f.state = state;
	f.dirty = true;
	if (was && !f.running ())
	{
		for (auto &e : peers)
		{
			Peer &p = *e.second;
			if (p.file == &f) dropFile (p, f);
			else p.others.erase (std::remove (p.others.begin (), p.others.end (), f.id), p.others.end ());
		}
	}
	else if (!was && f.running ())
	{
		f.error = "";
		f.nextServer = f.nextKad = now;
		for (auto &s : f.m.sources) addSource (f, s.first, s.first, s.second, 0, 0, 0, SRC_SAVED);
		checkParts (f);
	}
}

void Engine::Impl::removeFile (PartFile &f, bool erase)
{
	for (auto &e : peers)
	{
		Peer &p = *e.second;
		if (p.file == &f) dropFile (p, f);
		p.others.erase (std::remove (p.others.begin (), p.others.end (), f.id), p.others.end ());
	}
	if (erase)
	{
		std::string path = f.path;
		io ([this, path] { ioClose (path); ::remove (path.c_str ()); ::remove ((path + ".met").c_str ()); });
	}
	for (auto i = files.begin (); i != files.end (); ++i) if (i->get () == &f) { files.erase (i); return; }
}

// ---- la vérification --------------------------------------------------------------------------------------------------------

bool Engine::Impl::partHash (PartFile &f, u32 part, Hash &h)
{
	if (f.m.parts.size () == ed2kPartCount (f.m.size) && f.m.parts.size () > 1) { h = f.m.parts[part]; return true; }
	if (f.m.size < PART_SIZE) { h = f.m.hash; return true; }
	return false;
}

void Engine::Impl::checkParts (PartFile &f)
{
	bool all = true;
	for (u32 p = 0; p < f.parts (); p++)
	{
		if (f.partDone (p)) continue;
		all = false;
		if (!f.checking[p] && f.partFull (p)) verify (f, p, false);
	}
	if (all && f.running ()) complete (f);
}

void Engine::Impl::verify (PartFile &f, u32 part, bool ich)
{
	Hash want;
	if (f.checking[part] || !partHash (f, part, want)) return;
	f.checking[part] = true;
	u32 id = f.id;
	std::string path = f.path;
	u64 a = (u64) part * PART_SIZE, b = partEnd (f.m.size, part);
	io ([this, id, part, path, a, b, want, ich] {
		static std::vector<u8> d (262144);
		Md4 m;
		bool ok = true;
		for (u64 at = a; ok && at < b && !quit;)
		{
			size_t n = (size_t) std::min<u64> (d.size (), b - at);
			ok = ioRead (path, at, d.data (), n);
			m.update (d.data (), n);
			at += n;
		}
		if (quit) return;
		bool good = ok && m.finish () == want;
		post ([this, id, part, good, ich, ok] { verified (id, part, good, ich, ok); });
	});
}

void Engine::Impl::verified (u32 id, u32 part, bool ok, bool ich, bool)
{
	PartFile *f = findFile (id);
	if (!f || part >= f->checking.size ()) return;
	f->checking[part] = false;
	u64 a = (u64) part * PART_SIZE, b = partEnd (f->m.size, part);
	f->dirty = true;
	if (ok)
	{
		if (ich) f->m.gained += rangeSum (f->m.gaps);
		rangeCut (f->m.gaps, a, b);
		if (ich) f->m.gained -= std::min (f->m.gained, rangeSum (f->m.gaps));
		f->ich.erase (part);
		f->from.erase (part);
		f->m.verified[part] = 1;
		offerDirty = true;
		if (ich) log (fmt (T ("Partie %u de « %s » réparée."), part + 1, f->m.name.c_str ()));
		checkParts (*f);
		return;
	}
	if (ich)
	{					// (pas encore : un autre bloc la refera essayer)
		if (f->partFull (part)) { f->ich.erase (part); verify (*f, part, false); }
		return;
	}
	log (fmt (T ("Partie %u de « %s » abîmée : on la reprend."), part + 1, f->m.name.c_str ()));
	f->m.corrupt += b - a;
	st.corrupt += b - a;
	f->ich.insert (part);
	rangeAdd (f->m.gaps, a, b);
	auto from = f->from[part];
	f->from.erase (part);
	if (from.size () != 1) return;
	if (Peer *p = findPeer (*from.begin ()))
	{					// (un seul a tout donné : c'est lui, on ne lui demande plus rien)
		log (fmt (T ("Source écartée, ses données sont fausses : %s"), p->nick.c_str ()));
		p->bad = true;
		leave (*p, true);
	}
}

void Engine::Impl::complete (PartFile &f)
{
	if (f.state == FS_COMPLETING || f.state == FS_DONE) return;
	for (auto &e : peers)
	{
		Peer &p = *e.second;
		if (p.file == &f) dropFile (p, f);
		p.others.erase (std::remove (p.others.begin (), p.others.end (), f.id), p.others.end ());
	}
	f.state = FS_COMPLETING;
	u32 id = f.id;
	std::string from = f.path, folder = incomingOf (f.m.cat), name = safeName (f.m.name);
	io ([this, id, from, folder, name] {
		ioClose (from);
		makeDirs (folder);
		std::string to = folder + "/" + name, ext = extensionOf (name);
		u64 size = 0, mtime = 0;
		bool dir;
		for (int i = 1; fileInfo (to, size, mtime, dir) && i < 1000; i++)
		{
			std::string base = ext.empty () ? name : name.substr (0, name.size () - ext.size () - 1);
			to = folder + "/" + base + " (" + std::to_string (i) + ")" + (ext.empty () ? "" : "." + ext);
		}
		bool ok = ::rename (from.c_str (), to.c_str ()) == 0;
		if (!ok)
		{				// (un autre volume)
			FILE *i = fopen (from.c_str (), "rb"), *o = i ? fopen (to.c_str (), "wb") : 0;
			std::vector<u8> d (1u << 20);
			size_t n;
			ok = i && o;
			while (ok && !quit && (n = fread (d.data (), 1, d.size (), i)) > 0) ok = fwrite (d.data (), 1, n, o) == n;
			if (i) fclose (i);
			if (o) ok = fclose (o) == 0 && ok;
			if (ok && !quit) ::remove (from.c_str ());
			else if (o) { ::remove (to.c_str ()); ok = false; }
		}
		if (ok) ::remove ((from + ".met").c_str ());
		fileInfo (to, size, mtime, dir);
		post ([this, id, ok, to, mtime] {
			PartFile *f = findFile (id);
			if (!f) return;
			if (!ok)
			{
				f->state = FS_ERROR;
				f->error = T ("impossible de ranger le fichier (disque plein ?)");
				log (f->m.name + " : " + f->error);
				return;
			}
			f->state = FS_DONE;
			f->donePath = to;
			f->m.lastComplete = epoch ();
			KnownFile k;
			k.path = to;
			k.name = to.substr (to.rfind ('/') + 1);
			k.size = f->m.size;
			k.mtime = mtime;
			k.hash = f->m.hash;
			k.parts = f->m.parts.size () > 1 ? f->m.parts : std::vector<Hash> { f->m.hash };
			k.up = f->m.up;
			known[to] = k;
			shared[k.hash].k = k;
			offered.erase (k.hash);
			knownDirty = offerDirty = true;
			st.now.done++;
			st.all.done++;
			lastDone = f->m.name;
			owner->finished++;
			log (fmt (T ("Terminé : %s"), f->m.name.c_str ()));
			if (prefs.nextPaused) for (auto &x : files) if (x->state == FS_PAUSED) { setState (*x, FS_WAITING); break; }
			if (prefs.autoClear) removeFile (*f, false);
		});
	});
}

void Engine::Impl::fileSecond ()
{
	for (auto &fp : files)
	{
		PartFile &f = *fp;
		f.sources = f.usable = f.active = f.queued = 0;
		f.avail.assign (f.parts (), 0);
	}
	for (auto &e : peers)
	{
		Peer &p = *e.second;
		if (!p.file) continue;
		PartFile &f = *p.file;
		f.sources++;
		f.active += p.ds == DS_LOADING;
		f.queued += p.ds == DS_QUEUED;
		if (!p.partsKnown) continue;
		f.usable += p.ds != DS_NONEEDED;
		for (size_t i = 0; i < f.avail.size (); i++) if (p.parts.empty () || (i < p.parts.size () && p.parts[i])) f.avail[i]++;
	}
	for (auto &fp : files)
	{
		PartFile &f = *fp;
		if (f.running ()) f.state = f.active ? FS_RUNNING : FS_WAITING;
		if (f.sources && f.usable)
		{
			bool all = true;
			for (u16 a : f.avail) all &= a > 0;
			if (all) f.m.lastComplete = epoch ();
		}
		if (f.dirty && now - f.saved > 20000) saveFile (f);
	}
}

// ---- le partage ------------------------------------------------------------------------------------------------------------------

bool Engine::Impl::sharePath (const Hash &h, std::string &path, u64 &size, PartFile **pf)
{
	*pf = 0;
	auto i = shared.find (h);
	if (i != shared.end ()) { path = i->second.k.path; size = i->second.k.size; return true; }
	PartFile *f = findFile (h);
	if (!f || f->state == FS_STOPPED || f->state == FS_ERROR || f->state == FS_COMPLETING) return false;
	bool any = false;
	for (u8 v : f->m.verified) any |= v != 0;
	if (!any) return false;
	path = f->path;
	size = f->m.size;
	*pf = f;
	return true;
}

std::vector<Hash> Engine::Impl::hashesOf (const Hash &h)
{
	auto i = shared.find (h);
	if (i != shared.end ()) return i->second.k.parts;
	PartFile *f = findFile (h);
	return f ? f->m.parts : std::vector<Hash> ();
}

bool Engine::Impl::hashFile (const std::string &path, KnownFile &k)
{
	FILE *f = fopen (path.c_str (), "rb");
	if (!f) return false;
	std::vector<u8> d (262144);
	u64 left = k.size;
	k.parts.clear ();
	bool ok = true;
	for (u32 p = 0; ok && p < ed2kPartCount (k.size); p++)
	{
		Md4 m;
		for (u64 n = std::min<u64> (left, PART_SIZE); ok && n;)
		{
			size_t want = (size_t) std::min<u64> (n, d.size ());
			ok = fread (d.data (), 1, want, f) == want && !quit;
			m.update (d.data (), want);
			n -= want;
			left -= want;
		}
		k.parts.push_back (m.finish ());
	}
	fclose (f);
	k.hash = hashOfParts (k.parts);
	return ok;
}

void Engine::Impl::scan ()
{
	std::vector<std::pair<std::string, bool>> dirs;	// dossier, avec ses sous-dossiers
	{
		std::lock_guard<std::mutex> l (mu);
		dirs.push_back ({ trimSlash (prefs.incoming), false });
		for (auto &c : prefs.cats) if (!c.folder.empty ()) dirs.push_back ({ trimSlash (c.folder), false });
		for (auto &s : prefs.shared) dirs.push_back ({ trimSlash (s), true });
	}
	struct Found { std::string path; u64 size, mtime; };
	std::vector<Found> found;
	std::set<std::string> seen;
	for (size_t i = 0; i < dirs.size () && !quit && found.size () < 20000; i++)
	{
		auto cur = dirs[i];
		if (!seen.insert (cur.first).second) continue;
		DIR *d = opendir (cur.first.c_str ());
		if (!d) continue;
		while (dirent *e = readdir (d))
		{
			std::string n = e->d_name;
			if (n.empty () || n[0] == '.' || extensionOf (n) == "part" || (n.size () > 9 && n.compare (n.size () - 9, 9, ".part.met") == 0)) continue;
			std::string p = cur.first + "/" + n;
			Found f;
			bool dir;
			if (!fileInfo (p, f.size, f.mtime, dir)) continue;
			f.path = p;
			if (dir) { if (cur.second && dirs.size () < 2000) dirs.push_back ({ p, true }); }
			else if (f.size && f.size <= MAX_FILE && seen.insert (p).second) found.push_back (f);
		}
		closedir (d);
	}
	std::vector<Found> todo;
	{
		std::lock_guard<std::mutex> l (mu);
		std::set<std::string> paths;
		for (auto &f : found)
		{
			paths.insert (f.path);
			auto k = known.find (f.path);
			if (k == known.end () || k->second.size != f.size || k->second.mtime != f.mtime) { todo.push_back (f); continue; }
			auto s = shared.find (k->second.hash);
			if (s == shared.end ()) { shared[k->second.hash].k = k->second; offerDirty = true; }
		}
		for (auto i = shared.begin (); i != shared.end ();)
			if (!paths.count (i->second.k.path)) { offered.erase (i->first); i = shared.erase (i); } else ++i;
		hashing = (int) todo.size ();
	}
	for (auto &f : todo)
	{
		if (quit) return;
		KnownFile k;
		k.path = f.path;
		k.name = f.path.substr (f.path.rfind ('/') + 1);
		k.size = f.size;
		k.mtime = f.mtime;
		{
			std::lock_guard<std::mutex> l (mu);
			hashingName = k.name;
		}
		bool ok = hashFile (f.path, k);
		if (quit) return;
		std::lock_guard<std::mutex> l (mu);
		hashing--;
		if (!ok) continue;
		auto old = known.find (f.path);
		if (old != known.end () && old->second.hash == k.hash)
		{				// (la date seule a changé : ses chiffres restent)
			KnownFile o = old->second;
			o.mtime = k.mtime;
			k = o;
		}
		known[f.path] = k;
		if (!shared.count (k.hash)) shared[k.hash].k = k;
		knownDirty = offerDirty = true;
	}
	std::lock_guard<std::mutex> l (mu);
	hashing = 0;
	hashingName = "";
}

void Engine::Impl::hashLoop ()
{
	while (!quit)
	{
		{
			std::unique_lock<std::mutex> l (hashMu);
			hashCv.wait_for (l, std::chrono::minutes (15), [this] { return quit || scanWanted; });
			if (quit) return;
			scanWanted = false;
		}
		scan ();
	}
}

// ---- ce qui se garde ----------------------------------------------------------------------------------------------------------------

void Engine::Impl::loadStats ()
{
	auto text = [&] (const char *n) { std::vector<u8> b; readFile (dir + "/" + n, b); return std::string (b.begin (), b.end ()); };
	auto lines = [] (const std::string &t, std::function<void (std::vector<std::string> &)> f) {
		for (size_t i = 0; i < t.size ();)
		{
			size_t e = std::min (t.find ('\n', i), t.size ());
			std::vector<std::string> v;
			for (size_t k = i; k <= e;)
			{
				size_t q = std::min (t.find ('\t', k), e);
				v.push_back (t.substr (k, q - k));
				k = q + 1;
			}
			i = e + 1;
			f (v);
		}
	};
	std::string s = text ("stats.txt");
	st.all.down = strtoull (iniGet (s, "down").c_str (), 0, 10);
	st.all.up = strtoull (iniGet (s, "up").c_str (), 0, 10);
	st.all.done = (u32) atoi (iniGet (s, "done").c_str ());
	st.all.seconds = strtoull (iniGet (s, "seconds").c_str (), 0, 10);
	st.all.peakDown = atof (iniGet (s, "peakdown").c_str ());
	st.all.peakUp = atof (iniGet (s, "peakup").c_str ());
	lines (text ("clients.txt"), [&] (std::vector<std::string> &v) {
		Hash h;
		if (v.size () < 4 || !fromHex (v[0], h)) return;
		Credit c { strtoull (v[1].c_str (), 0, 10), strtoull (v[2].c_str (), 0, 10), strtoull (v[3].c_str (), 0, 10) };
		if (c.last + 150ull * 86400 > epoch ()) credits[std::string ((const char *) h.data (), 16)] = c;
	});
	lines (text ("friends.txt"), [&] (std::vector<std::string> &v) {
		Friend f;
		if (v.size () < 6 || (!fromHex (v[0], f.hash) && v[0] != "-")) return;
		ipParse (v[1], f.ip);
		f.port = (u16) atoi (v[2].c_str ());
		f.slot = v[3] == "1";
		f.seen = strtoull (v[4].c_str (), 0, 10);
		f.name = v[5];
		friends.push_back (f);
	});
	lines (text ("cancelled.txt"), [&] (std::vector<std::string> &v) { Hash h; if (fromHex (v[0], h)) cancelled.insert (h); });
	for (auto &k : parseKnown (text ("known.txt"))) known[k.path] = k;
}

void Engine::Impl::saveAll ()
{
	auto put = [this] (const char *n, std::string t) {
		std::string p = dir + "/" + n;
		io ([p, t] { writeFile (p, t.data (), t.size ()); });
	};
	put ("stats.txt", "down=" + std::to_string (st.all.down) + "\nup=" + std::to_string (st.all.up) + "\ndone=" + std::to_string (st.all.done) +
		"\nseconds=" + std::to_string (st.all.seconds) + "\npeakdown=" + std::to_string ((u64) st.all.peakDown) + "\npeakup=" + std::to_string ((u64) st.all.peakUp) + "\n");
	std::string s;
	for (auto &e : credits) if (e.second.up || e.second.down)
	{
		Hash h;
		memcpy (h.data (), e.first.data (), 16);
		s += toHex (h) + "\t" + std::to_string (e.second.up) + "\t" + std::to_string (e.second.down) + "\t" + std::to_string (e.second.last) + "\n";
	}
	put ("clients.txt", s);
	if (serversDirty)
	{
		serversDirty = false;
		auto b = buildServerMet (servers);
		put ("server.met", std::string (b.begin (), b.end ()));
	}
	if (kad.contactCount () > 10)
	{
		auto b = kad.saveNodes ();
		put ("nodes.dat", std::string (b.begin (), b.end ()));
	}
	if (knownDirty)
	{
		knownDirty = false;
		std::vector<KnownFile> v;
		for (auto &e : shared) { auto i = known.find (e.second.k.path); if (i != known.end ()) i->second = e.second.k; }
		for (auto &e : known) v.push_back (e.second);
		put ("known.txt", knownText (v));
	}
	for (auto &f : files) if (f->dirty) saveFile (*f);
}

} // namespace edk
