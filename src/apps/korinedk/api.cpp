//
// api.cpp -- Korin EDK : les fonctions publiques du moteur (core.h) : chacune prend le verrou, agit ou copie.
//
#include "impl.h"
#include <csignal>
#include <unistd.h>

namespace edk {

// (le verrou n'est pas équitable : le moteur, qui le reprend sans cesse pendant un transfert, laisserait l'interface
// attendre longtemps ; il voit ici qu'on attend, et cède son tour, core.cpp loop)
struct Guard
{
	std::mutex &mu;
	Guard (std::mutex &m, std::atomic<int> &waiters) : mu (m) { waiters++; mu.lock (); waiters--; }
	~Guard () { mu.unlock (); }
};
#define LOCK	Guard lock (m->mu, m->waiters)

static std::string textOf (const std::string &path)
{
	std::vector<u8> b;
	readFile (path, b);
	return std::string (b.begin (), b.end ());
}

bool Engine::start (const std::string &d)
{
	signal (SIGPIPE, SIG_IGN);
	m_dir = d;
	makeDirs (d);
	m = std::make_shared<Impl> ();
	m->owner = this;
	m->dir = d;
	Prefs &p = m->prefs;
	std::string home = d.substr (0, d.rfind ('/'));
	parsePrefs (textOf (d + "/settings.ini"), p);
	if (p.incoming.empty ()) p.incoming = home + "/downloads/korinedk";
	if (p.temp.empty ()) p.temp = d + "/temp";
	makeDirs (p.incoming);
	makeDirs (p.temp);
	// l'identité du client, la même d'une fois à l'autre : la file d'attente et les crédits des autres y tiennent
	std::string id = textOf (d + "/identity.txt");
	Hash kadId;
	if (id.size () < 65 || !fromHex (id.substr (0, 32), m->user) || !fromHex (id.substr (33, 32), kadId))
	{
		for (Hash *h : { &m->user, &kadId }) for (u8 &b : *h) b = (u8) rnd ();
		m->user[5] = 14;
		m->user[14] = 111;
		id = toHex (m->user) + "\n" + toHex (kadId) + "\n" + std::to_string (rnd ()) + "\n";
		writeFile (d + "/identity.txt", id.data (), id.size ());
	}
	m->kad.id = kadId;
	m->kad.udpKey = (u32) strtoul (id.size () > 66 ? id.c_str () + 66 : "1", 0, 10);
	m->now = nowMs ();
	m->loadStats ();
	std::vector<u8> b;
	if (readFile (d + "/server.met", b)) parseServerMet (b, m->servers);
	readFile (d + "/ipfilter.dat", b);
	m->ranges = parseFilter (b);
	m->setupKad ();
	m->kad.lanOk = !p.filterLan;
	m->kad.tick (m->now);
	if (readFile (d + "/nodes.dat", b)) m->kad.loadNodes (b);
	m->loadParts ();
	m->importOld ();
	auto *i = m.get ();
	m->loopThread = std::thread ([i] { i->loop (); });
	m->ioThread = std::thread ([i] { i->ioLoop (); });
	m->hashThread = std::thread ([i] { i->hashLoop (); });
	for (int k = 0; k < 6; k++) { auto keep = m; std::thread ([keep] { keep->dialLoop (); }).detach (); }
	rescan ();
	if (p.updateServers) downloadList (0, p.serverUrl);
	if (p.autoConnect) connect ();
	return true;
}

void Engine::stop ()
{
	if (!m) return;
	{
		LOCK;
		m->saveAll ();
		for (auto &f : m->files) m->saveFile (*f);
	}
	m->quit = true;
	m->ioCv.notify_all ();
	m->connCv.notify_all ();
	m->hashCv.notify_all ();
	m->loopThread.join ();
	m->hashThread.join ();
	m->ioThread.join ();
	if (m->prefs.upnp && m->gateway) unmapPorts (m->localIp, m->gateway, (u16) m->boundTcp, (u16) m->boundUdp);
	m.reset ();
}

Prefs Engine::prefs () { LOCK; return m->prefs; }

void Engine::setPrefs (const Prefs &n)
{
	Prefs p;
	std::string t = prefsText (n);
	parsePrefs (t, p);				// (les bornes)
	bool scan, map;
	{
		LOCK;
		scan = p.incoming != m->prefs.incoming || p.shared != m->prefs.shared || p.cats.size () != m->prefs.cats.size ();
		map = p.upnp && !m->prefs.upnp;
		m->prefs = p;
		makeDirs (p.incoming);
		makeDirs (p.temp);
		t = prefsText (p);
		std::string path = m->dir + "/settings.ini";
		m->io ([path, t] { writeFile (path, t.data (), t.size ()); });
		if (map) m->doMap ();
		if (!p.kad && m->kad.running) m->kad.stop ();
	}
	if (scan) rescan ();
}

// ---- le réseau --------------------------------------------------------------------------------------------------------------

void Engine::connect ()
{
	bool nodes = false;
	std::string url;
	{
		LOCK;
		if (m->prefs.ed2k && m->srvState == 0)
		{
			m->wanted = true;
			m->srvLast = false;
			m->tried.clear ();
			m->srvRetry = 0;
		}
		if (m->prefs.kad)
		{
			if (!m->kad.running) m->kad.start ();
			nodes = !m->kad.contactCount () && fetch;
			url = m->prefs.nodesUrl;
		}
	}
	if (nodes) downloadList (1, url);
}

void Engine::connectTo (u32 ip, u16 port)
{
	LOCK;
	Server *s = m->findServer (ip, port);
	if (!s) return;
	m->wanted = true;
	m->srvLast = true;
	m->dialServer (*s);
}

void Engine::disconnect (bool ed2k, bool kad)
{
	LOCK;
	if (ed2k)
	{
		m->wanted = false;
		if (m->srv) m->kill (m->srv, T ("à votre demande"));
		else m->srvState = 0;
	}
	if (kad) m->kad.stop ();
}

void Engine::startKad ()
{
	std::string url;
	{
		LOCK;
		if (!m->kad.running) m->kad.start ();
		if (m->kad.contactCount () || !fetch) return;
		url = m->prefs.nodesUrl;
	}
	downloadList (1, url);
}

void Engine::kadBootstrap (u32 ip, u16 port)
{
	LOCK;
	if (!m->kad.running) m->kad.start ();
	m->kad.bootstrap (ip, port);
}

Status Engine::status ()
{
	LOCK;
	Status s;
	s.connecting = m->srvState == 1 || m->srvState == 2;
	s.connected = m->srvState == 3;
	s.wanted = m->wanted;
	s.id = m->myId;
	s.lowId = s.connected && isLowId (m->myId);
	if (Server *x = m->current ())
	{
		s.server = x->title ();
		s.serverIp = ipText (x->ip) + ":" + std::to_string (x->port);
		s.users = x->users;
		s.files = x->files;
	}
	s.publicIp = m->publicIp;
	s.since = s.connected ? (m->now - m->srvSince) / 1000 : 0;
	s.kadOn = m->kad.running;
	s.kadConnected = m->kad.connected ();
	s.kadFirewalled = m->kad.firewalled ();
	s.kadFwKnown = m->kad.fwKnown ();
	s.kadContacts = m->kad.contactCount ();
	s.kadSearches = m->kad.searchCount ();
	s.kadIndexed = m->kad.indexed ();
	s.kadUsers = m->kad.running ? m->kad.users () : 0;
	s.map = m->mapState;
	s.userHash = toHex (m->user);
	return s;
}

std::vector<Server> Engine::servers ()
{
	LOCK;
	auto v = m->servers;
	for (auto &s : v) if (s.ip == m->srvIp && s.port == m->srvPort) { s.connected = m->srvState == 3; s.connecting = m->srvState == 1 || m->srvState == 2; }
	return v;
}

bool Engine::addServer (const std::string &host, u16 port, const std::string &name)
{
	Server s;
	s.port = port;
	s.name = name;
	s.fixed = true;
	if (!ipParse (host, s.ip)) s.host = host;
	if (!port || (!s.ip && host.find ('.') == std::string::npos)) return false;
	LOCK;
	bool ok = m->addServer (s, true) != 0;
	if (ok) m->saveAll ();
	return ok;
}

void Engine::removeServer (u32 ip, u16 port, bool all)
{
	LOCK;
	if (all) m->servers.clear ();
	else for (auto i = m->servers.begin (); i != m->servers.end (); ++i) if (i->ip == ip && i->port == port) { m->servers.erase (i); break; }
	m->serversDirty = true;
	m->saveAll ();
}

void Engine::setServer (u32 ip, u16 port, int prio, bool fixed)
{
	LOCK;
	if (Server *s = m->findServer (ip, port)) { s->prio = prio; s->fixed = fixed; m->serversDirty = true; }
}

int Engine::importServerMet (const std::vector<u8> &data)
{
	std::vector<Server> v;
	if (!parseServerMet (data, v)) return -1;
	LOCK;
	int n = 0;
	for (auto &s : v) n += m->addServer (s) != 0;
	m->log (fmt (T ("server.met : %d serveurs lus, %d nouveaux."), (int) v.size (), n));
	m->saveAll ();
	if (n && !m->srvState) m->srvRetry = 0;		// (on attendait un serveur : tout de suite)
	return n;
}

int Engine::importNodes (const std::vector<u8> &raw)
{
	auto d = unpackList (raw);
	LOCK;
	int n = m->kad.loadNodes (d);
	m->log (n < 0 ? std::string (T ("Ce n'est pas un nodes.dat.")) : fmt (T ("nodes.dat : %d contacts Kad."), n));
	return n;
}

int Engine::importFilter (const std::vector<u8> &data)
{
	auto r = parseFilter (data);
	if (r.empty ()) return -1;
	std::string t;
	for (auto &x : r) t += ipText (bswap (x.a)) + " - " + ipText (bswap (x.b)) + " , 0 , \n";
	LOCK;
	int n = (int) r.size ();
	m->ranges.swap (r);
	std::string path = m->dir + "/ipfilter.dat";
	m->io ([path, t] { writeFile (path, t.data (), t.size ()); });
	m->log (fmt (T ("Filtre d'adresses : %d plages."), n));
	return n;
}

void Engine::downloadList (int what, const std::string &url)
{
	auto get = fetch;
	if (!get || url.empty ()) return;
	auto *self = this;
	{
		LOCK;
		m->log (fmt (T ("Téléchargement de %s…"), url.c_str ()));
	}
	m->task ([self, get, what, url] (std::shared_ptr<Impl> s) {
		std::string body, err;
		bool ok = get (url, body, err);
		if (s->quit) return;
		std::vector<u8> d (body.begin (), body.end ());
		int n = -1;
		if (ok) n = what == 0 ? self->importServerMet (d) : what == 1 ? self->importNodes (d) : self->importFilter (d);
		if (n >= 0) return;
		std::lock_guard<std::mutex> l (s->mu);
		s->log (fmt (T ("%s : %s"), url.c_str (), ok ? T ("ce fichier n'a pas le bon format") : err.empty () ? T ("échec") : err.c_str ()));
		if (what != 0 || !s->servers.empty ()) return;
		// (pas de liste et aucun serveur : quelques-uns connus le 26/12/2026, pour commencer ; ils donnent les autres)
		static const struct { const char *name, *ip; u16 port; } KNOWN[] = {
			{ "eMule Sunrise", "176.123.5.89", 4725 }, { "emule-qt.org eNode", "176.125.242.230", 5555 }, { "ed2k-rust", "85.17.116.222", 6082 },
			{ "eDonkey Server 1", "91.148.135.254", 9197 }, { "eMule Cosmic", "212.95.35.240", 4232 } };
		for (auto &k : KNOWN)
		{
			Server v;
			v.name = k.name;
			v.port = k.port;
			if (ipParse (k.ip, v.ip)) s->addServer (v);
		}
		s->log (T ("Quelques serveurs connus ont été ajoutés à la place."));
		s->saveAll ();
		if (!s->srvState) s->srvRetry = 0;
	});
}

std::vector<KadContact> Engine::kadContacts () { LOCK; return m->kad.contacts (); }

std::string Engine::log (int which, u64 &version)
{
	LOCK;
	if (version == m->logVersion[which & 1]) return "";
	version = m->logVersion[which & 1];
	return m->logs[which & 1];
}
void Engine::clearLog (int which) { LOCK; m->logs[which & 1] = ""; m->logVersion[which & 1]++; }

// ---- les recherches --------------------------------------------------------------------------------------------------------------

int Engine::search (const SearchParams &p)
{
	LOCK;
	SearchTab t;
	t.r.params = p;
	t.r.type = p.type;
	t.r.title = p.text.empty () ? T ("Recherche") : p.text;
	t.r.running = true;
	t.started = t.nextServer = m->now;
	int id = t.r.id = m->nextTab++;
	if (p.type == ST_KAD)
	{
		std::string word;
		std::string t0 = p.text;
		for (char &c : t0) if (c == '"') c = ' ';
		size_t i = 0;				// le mot le plus long est indexé par le moins de nœuds : il filtre le mieux
		while (i < t0.size ())
		{
			size_t e = std::min (t0.find (' ', i), t0.size ());
			std::string w = t0.substr (i, e - i);
			i = e + 1;
			if (w.empty () || w[0] == '-') continue;
			for (auto &k : Kad::words (w)) if (k.size () > word.size ()) word = k;
		}
		if (!m->kad.connected () || word.empty ()) return 0;
		t.expr = searchExpr (p, word, true);
		int s = m->kad.searchWords (word, t.expr);
		if (!s) return 0;
		t.r.kad = s;
		m->kadTabs[s] = id;
	}
	else
	{
		if (m->srvState != 3 || !m->srv) return 0;
		t.expr = searchExpr (p, "", false);
		if (t.expr.empty ()) return 0;
		if (SearchTab *o = m->findTab (m->localTab)) { o->r.running = false; o->r.more = false; }
		Buf b (t.expr.data (), t.expr.size ());
		m->sendPacket (m->srv, P_ED2K, S_SEARCH, b);
		m->localTab = id;
		if (p.type == ST_GLOBAL)
		{
			for (auto &s : m->servers) if (s.ip && !(s.ip == m->srvIp && s.port == m->srvPort) && s.fails < 5 && !m->blocked (s.ip)) t.left.push_back ({ s.ip, s.port });
			std::reverse (t.left.begin (), t.left.end ());
			t.total = t.left.size ();
		}
	}
	m->tabs.push_back (std::move (t));
	return id;
}

void Engine::searchMore (int id)
{
	LOCK;
	SearchTab *t = m->findTab (id);
	if (!t || !t->r.more || id != m->localTab || !m->srv) return;
	t->r.more = false;
	m->sendPacket (m->srv, P_ED2K, S_MORERESULTS, Buf ());
}

void Engine::stopSearch (int id)
{
	LOCK;
	SearchTab *t = m->findTab (id);
	if (!t) return;
	t->r.running = false;
	t->left.clear ();
	if (t->r.kad) { m->kad.cancel (t->r.kad); m->kadTabs.erase (t->r.kad); }
}

void Engine::closeSearch (int id)
{
	stopSearch (id);
	LOCK;
	m->tabs.remove_if ([id] (const SearchTab &t) { return t.r.id == id; });
	if (m->localTab == id) m->localTab = 0;
}

std::vector<SearchRow> Engine::searches ()
{
	LOCK;
	std::vector<SearchRow> v;
	for (auto &t : m->tabs) v.push_back (t.r);
	return v;
}

std::vector<SearchHit> Engine::hits (int id, u64 &version)
{
	LOCK;
	SearchTab *t = m->findTab (id);
	if (!t) { version = 0; return {}; }
	version = t->version;
	auto v = t->hits;
	for (auto &h : v)
	{
		h.known = m->shared.count (h.hash) ? 2 : m->cancelled.count (h.hash) ? 3 : 0;
		for (auto &f : m->files) if (f->m.hash == h.hash) h.known = f->state == FS_DONE ? 2 : 1;
	}
	return v;
}

// ---- les téléchargements ------------------------------------------------------------------------------------------------------------

u32 Engine::download (const std::string &name, u64 size, const Hash &hash, int cat, bool paused)
{
	LOCK;
	if (!size || size > MAX_FILE || isZero (hash)) return 0;
	for (auto &f : m->files) if (f->m.hash == hash && f->state != FS_DONE) return f->id;
	auto f = std::make_unique<PartFile> ();
	f->id = m->nextFile++;
	f->m.hash = hash;
	f->m.name = safeName (cleanText (name));
	f->m.size = size;
	f->m.cat = cat;
	f->m.added = epoch ();
	f->m.gaps = { { 0, size } };
	f->m.verified.resize (f->parts ());
	int k = kindOf (f->m.name);
	f->m.preview = m->prefs.previewFirst && (k == K_VIDEO || k == K_AUDIO);
	f->checking.assign (f->parts (), false);
	f->avail.assign (f->parts (), 0);
	f->state = paused || m->prefs.addPaused ? FS_PAUSED : FS_WAITING;
	f->nextServer = f->nextKad = m->now;
	std::string t = m->prefs.temp;
	while (t.size () > 1 && t.back () == '/') t.pop_back ();
	u64 a, b;
	bool d;
	for (int n = 1;; n++)
	{
		f->path = t + "/" + fmt ("%03d.part", n);
		bool used = fileInfo (f->path, a, b, d) || fileInfo (f->path + ".met", a, b, d);
		for (auto &o : m->files) used |= o->path == f->path && o->state != FS_DONE;
		if (!used) break;
	}
	m->cancelled.erase (hash);
	u32 id = f->id;
	PartFile &r = *f;
	m->files.push_back (std::move (f));
	m->saveFile (r);
	m->log (fmt (T ("Ajouté : %s"), r.m.name.c_str ()));
	return id;
}

bool Engine::addLink (const std::string &text, int cat, std::string &msg)
{
	Link l;
	if (!parseLink (text, l)) { msg = T ("Ce lien n'est pas un lien ed2k."); return false; }
	if (l.type == Link::Server)
	{
		bool ok = addServer (l.host, l.port);
		msg = ok ? T ("Serveur ajouté.") : T ("Ce serveur est déjà dans la liste.");
		return ok;
	}
	if (l.type == Link::ServerMet || l.type == Link::NodesDat) { downloadList (l.type == Link::ServerMet ? 0 : 1, l.url); msg = l.url; return true; }
	u32 id = download (l.name, l.size, l.hash, cat);
	if (!id) { msg = T ("Ce lien n'est pas un lien ed2k."); return false; }
	LOCK;
	PartFile *f = m->findFile (id);
	if (!f) return false;
	if (f->m.parts.empty () && l.parts.size () == ed2kPartCount (l.size) && hashOfParts (l.parts) == l.hash) f->m.parts = l.parts;
	for (auto &s : l.sources) { m->addSource (*f, s.first, s.first, s.second, 0, 0, 0, SRC_LINK); f->m.sources.push_back (s); }
	msg = f->m.name;
	return true;
}

std::vector<FileRow> Engine::files ()
{
	LOCK;
	std::vector<FileRow> v;
	std::map<const PartFile *, Ranges> asked;
	std::map<const PartFile *, std::pair<int, int>> notes;
	std::map<u32, int> elsewhere;
	for (auto &e : m->peers)
	{
		Peer &p = *e.second;
		for (u32 o : p.others) elsewhere[o]++;
		if (!p.file) continue;
		for (auto &b : p.blocks) asked[p.file].push_back ({ b.a, b.b });
		if (p.rating || !p.comment.empty ()) { auto &n = notes[p.file]; n.first++; n.second += p.rating; }
	}
	for (auto &fp : m->files)
	{
		PartFile &f = *fp;
		FileRow r;
		r.id = f.id;
		r.hash = f.m.hash;
		r.name = f.m.name;
		r.path = f.state == FS_DONE ? f.donePath : f.path;
		r.error = f.error;
		r.size = f.m.size;
		r.done = f.state == FS_DONE ? f.m.size : f.done ();
		r.transferred = f.m.transferred;
		r.up = f.m.up;
		r.speed = f.down.v;
		r.state = f.state;
		r.prio = f.prio ();
		r.autoPrio = f.m.prio == PR_AUTO;
		r.cat = f.m.cat;
		r.preview = f.m.preview;
		r.sources = f.sources;
		r.usable = f.usable;
		r.elsewhere = elsewhere.count (f.id) ? elsewhere[f.id] : 0;
		r.active = f.active;
		r.queued = f.queued;
		r.added = f.m.added;
		r.lastRecv = f.m.lastRecv;
		r.lastComplete = f.m.lastComplete;
		r.avail = f.avail;
		r.gaps = f.state == FS_DONE ? Ranges () : f.m.gaps;
		r.asked = asked[&f];
		r.partsTotal = f.parts ();
		for (u8 x : f.m.verified) r.partsOk += x != 0;
		for (bool c : f.checking) r.verified |= c;	// (une vérification en cours)
		r.corrupt = f.m.corrupt;
		r.gained = f.m.gained;
		auto n = notes[&f];
		for (auto &c : f.notes) { n.first++; n.second += c.rating; }
		r.comments = n.first;
		r.rating = n.first ? (n.second + n.first / 2) / n.first : 0;
		v.push_back (std::move (r));
	}
	return v;
}

static const char *originName (int o)
{
	switch (o)
	{
	case SRC_SERVER: return T ("Serveur");
	case SRC_GLOBAL: return T ("Autres serveurs");
	case SRC_KAD: return "Kad";
	case SRC_EXCHANGE: return T ("Échange");
	case SRC_PASSIVE: return T ("Passive");
	case SRC_LINK: return T ("Lien");
	}
	return T ("Gardée");
}

std::vector<SourceRow> Engine::sources (u32 file)
{
	LOCK;
	std::vector<SourceRow> v;
	PartFile *f = m->findFile (file);
	if (!f) return v;
	for (auto &e : m->peers)
	{
		Peer &p = *e.second;
		if (p.file != f) continue;
		SourceRow r;
		r.id = p.id;
		r.nick = p.nick;
		r.soft = p.soft;
		r.file = p.theirName;
		r.ip = p.ip ? ipText (p.ip) + ":" + std::to_string (p.port) : "";
		r.origin = originName (p.origin);
		r.state = p.ds;
		r.rank = p.queueFull ? -1 : p.rank;
		r.speed = p.down.v;
		r.got = p.got;
		if (p.hasHash) r.total = m->credit (p).down;
		r.partCount = p.partsKnown ? (int) f->parts () : 0;
		r.have = p.partsKnown && p.parts.empty () ? Bits (f->parts (), true) : p.parts;
		if (r.have.size () > f->parts ()) r.have.resize (f->parts ());
		for (bool b : r.have) r.parts += b;
		r.lowId = p.lowId;
		r.friend_ = p.friend_;
		r.obfuscated = p.conn && p.conn->crypt == Conn::ON;
		v.push_back (std::move (r));
	}
	return v;
}

std::vector<Comment> Engine::comments (u32 file)
{
	LOCK;
	std::vector<Comment> v;
	PartFile *f = m->findFile (file);
	if (!f) return v;
	for (auto &e : m->peers) if (e.second->file == f && (e.second->rating || !e.second->comment.empty ()))
		v.push_back ({ e.second->nick, e.second->theirName, e.second->comment, e.second->rating });
	v.insert (v.end (), f->notes.begin (), f->notes.end ());
	return v;
}

void Engine::askNotes (u32 file)
{
	LOCK;
	PartFile *f = m->findFile (file);
	if (!f || !m->kad.connected () || (f->notesAt && m->now - f->notesAt < 60000)) return;
	f->notesAt = m->now;
	f->notes.clear ();
	m->kad.searchNotes (f->m.hash, f->m.size);
}

void Engine::pause (u32 id) { LOCK; if (PartFile *f = m->findFile (id)) { m->setState (*f, FS_PAUSED); m->saveFile (*f); } }
void Engine::stopFile (u32 id) { LOCK; if (PartFile *f = m->findFile (id)) { m->setState (*f, FS_STOPPED); m->saveFile (*f); } }
void Engine::resume (u32 id)
{
	LOCK;
	PartFile *f = m->findFile (id);
	if (!f || f->running ()) return;
	m->setState (*f, FS_WAITING);
	m->saveFile (*f);
	m->checkParts (*f);
}

void Engine::cancel (u32 id)
{
	LOCK;
	PartFile *f = m->findFile (id);
	if (!f || f->state == FS_COMPLETING) return;
	bool done = f->state == FS_DONE;
	if (!done)
	{
		m->cancelled.insert (f->m.hash);
		std::string t, path = m->dir + "/cancelled.txt";
		for (auto &h : m->cancelled) t += toHex (h) + "\n";
		m->io ([path, t] { writeFile (path, t.data (), t.size ()); });
		m->log (fmt (T ("Annulé : %s"), f->m.name.c_str ()));
	}
	m->removeFile (*f, !done);
}

void Engine::setPrio (u32 id, int prio) { LOCK; if (PartFile *f = m->findFile (id)) { f->m.prio = prio; f->dirty = true; } }
void Engine::setCat (u32 id, int cat) { LOCK; if (PartFile *f = m->findFile (id)) { f->m.cat = cat; f->dirty = true; } }
void Engine::rename (u32 id, const std::string &n) { LOCK; if (PartFile *f = m->findFile (id)) { f->m.name = safeName (n); f->dirty = true; } }
void Engine::setPreview (u32 id, bool on) { LOCK; if (PartFile *f = m->findFile (id)) { f->m.preview = on; f->dirty = true; } }

void Engine::findSources (u32 id)
{
	LOCK;
	PartFile *f = m->findFile (id);
	if (!f) return;
	f->nextServer = std::min (f->nextServer, m->now);
	f->nextKad = m->now;
	for (auto &e : m->peers) if (e.second->file == f && e.second->ds != DS_LOADING && m->now - e.second->lastAsk > 10 * 60000) e.second->nextAsk = m->now;
}

int Engine::clearDone (int cat)
{
	LOCK;
	int n = 0;
	for (auto i = m->files.begin (); i != m->files.end ();)
		if ((*i)->state == FS_DONE && (cat <= 0 || (*i)->m.cat == cat)) { i = m->files.erase (i); n++; } else ++i;
	return n;
}
bool Engine::isCancelled (const Hash &h) { LOCK; return m->cancelled.count (h) != 0; }

// ---- l'envoi et le partage -------------------------------------------------------------------------------------------------------------

std::vector<UploadRow> Engine::uploads (bool queue)
{
	LOCK;
	std::vector<UploadRow> v;
	std::vector<std::pair<double, u64>> order;
	if (queue) for (auto &e : m->peers) if (e.second->us == US_QUEUED) order.push_back ({ -m->score (*e.second), e.first });
	std::sort (order.begin (), order.end ());
	std::map<u64, int> rank;
	for (size_t i = 0; i < order.size (); i++) rank[order[i].second] = (int) i + 1;
	for (auto &e : m->peers)
	{
		Peer &p = *e.second;
		if (queue ? p.us != US_QUEUED : p.us != US_ACTIVE && p.us != US_CONNECTING) continue;
		UploadRow r;
		r.id = p.id;
		r.nick = p.nick;
		r.soft = p.soft;
		r.ip = ipText (p.ip) + ":" + std::to_string (p.port);
		auto s = m->shared.find (p.upHash);
		if (s != m->shared.end ()) { r.file = s->second.k.name; r.prio = s->second.prio (); }
		else if (PartFile *f = m->findFile (p.upHash)) r.file = f->m.name;
		r.state = p.us;
		r.rank = rank[p.id];
		r.speed = p.up.v;
		r.ratio = m->ratio (p);
		r.sent = p.upSent;
		if (p.hasHash) r.total = m->credit (p).up;
		r.wait = p.waitStart ? m->now - p.waitStart : 0;
		r.since = p.us == US_ACTIVE ? m->now - p.upStart : 0;
		r.lowId = p.lowId;
		r.friend_ = p.friend_;
		r.have = p.upParts;
		v.push_back (std::move (r));
	}
	return v;
}

std::vector<SharedRow> Engine::shared ()
{
	LOCK;
	std::vector<SharedRow> v;
	bool on = m->srvState == 3;
	for (auto &e : m->shared)
	{
		SharedFile &s = e.second;
		SharedRow r;
		r.hash = e.first;
		r.name = s.k.name;
		r.path = s.k.path;
		r.comment = s.k.comment;
		r.rating = s.k.rating;
		r.size = s.k.size;
		r.up = s.up;
		r.upAll = s.k.up;
		r.reqs = s.reqs;
		r.reqsAll = s.k.reqs;
		r.accepts = s.accepts;
		r.acceptsAll = s.k.accepts;
		r.prio = s.prio ();
		r.autoPrio = s.k.prio == PR_AUTO;
		r.ed2k = on && m->offered.count (e.first);
		r.kad = s.kadAt != 0 && m->kad.connected ();
		v.push_back (std::move (r));
	}
	for (auto &f : m->files)
	{
		std::string path;
		u64 size;
		PartFile *pf;
		if (f->state == FS_DONE || !m->sharePath (f->m.hash, path, size, &pf) || !pf) continue;
		SharedRow r;
		r.hash = f->m.hash;
		r.name = f->m.name;
		r.path = path;
		r.size = size;
		r.up = r.upAll = f->m.up;
		r.part = true;
		r.ed2k = on && m->offered.count (r.hash);
		v.push_back (std::move (r));
	}
	return v;
}

void Engine::rescan ()
{
	{
		std::lock_guard<std::mutex> l (m->hashMu);
		m->scanWanted = true;
	}
	m->hashCv.notify_all ();
}

void Engine::setSharedPrio (const Hash &h, int prio)
{
	LOCK;
	auto i = m->shared.find (h);
	if (i == m->shared.end ()) return;
	i->second.k.prio = prio;
	m->knownDirty = true;
}
void Engine::setComment (const Hash &h, const std::string &text, int rating)
{
	LOCK;
	auto i = m->shared.find (h);
	if (i == m->shared.end ()) return;
	i->second.k.comment = text.substr (0, 128);
	i->second.k.rating = rating;
	i->second.noteAt = 0;
	m->knownDirty = true;
}
bool Engine::unshare (const std::string &path)
{
	LOCK;
	m->known.erase (path);
	m->knownDirty = true;
	for (auto i = m->shared.begin (); i != m->shared.end (); ++i) if (i->second.k.path == path) { m->shared.erase (i); return true; }
	return false;
}

// ---- les amis, les messages ---------------------------------------------------------------------------------------------------------------

static void saveFriends (Engine *e, std::vector<Friend> &v, const std::string &dir, std::function<void (std::function<void ()>)> io)
{
	(void) e;
	std::string t, path = dir + "/friends.txt";
	for (auto &f : v)
	{
		std::string n = f.name;
		for (char &c : n) if (c == '\t' || c == '\n') c = ' ';
		t += toHex (f.hash) + "\t" + ipText (f.ip) + "\t" + std::to_string (f.port) + "\t" + (f.slot ? "1" : "0") + "\t" + std::to_string (f.seen) + "\t" + n + "\n";
	}
	io ([path, t] { writeFile (path, t.data (), t.size ()); });
}
#define SAVE_FRIENDS	saveFriends (this, m->friends, m->dir, [this] (std::function<void ()> f) { m->io (f); })

void Engine::addFriend (u64 peer)
{
	Friend f;
	{
		LOCK;
		Peer *p = m->findPeer (peer);
		if (!p || !p->hasHash) return;
		p->friend_ = true;
		f.hash = p->hash;
		f.name = p->nick;
		f.ip = p->ip;
		f.port = p->port;
		f.seen = epoch ();
	}
	addFriend (f);
}
void Engine::addFriend (const Friend &n)
{
	LOCK;
	for (auto &f : m->friends) if (isZero (n.hash) ? f.ip == n.ip && f.port == n.port : f.hash == n.hash) { f = n; SAVE_FRIENDS; return; }
	m->friends.push_back (n);
	SAVE_FRIENDS;
}
void Engine::removeFriend (const Hash &h)
{
	LOCK;
	for (auto i = m->friends.begin (); i != m->friends.end (); ++i) if (i->hash == h) { m->friends.erase (i); break; }
	for (auto &e : m->peers) if (e.second->hash == h) e.second->friend_ = false;
	SAVE_FRIENDS;
}
void Engine::friendSlot (const Hash &h, bool on)
{
	LOCK;
	for (auto &f : m->friends) f.slot = f.hash == h && on;	// (un seul à la fois, comme eMule)
	SAVE_FRIENDS;
}
std::vector<Friend> Engine::friends ()
{
	LOCK;
	auto v = m->friends;
	for (auto &f : v) for (auto &e : m->peers) if (e.second->conn && e.second->hello && e.second->hash == f.hash) f.online = true;
	return v;
}
u64 Engine::friendPeer (const Hash &h)
{
	LOCK;
	for (auto &e : m->peers) if (e.second->hasHash && e.second->hash == h) return e.first;
	for (auto &f : m->friends) if (f.hash == h && f.ip && f.port)
	{
		Peer *p = m->findPeer (f.ip, f.port);
		if (!p) { p = m->newPeer (); p->ip = p->userId = f.ip; p->port = f.port; p->nick = f.name; p->friend_ = true; }
		return p->id;
	}
	return 0;
}

void Engine::sendMessage (u64 peer, const std::string &text)
{
	LOCK;
	Peer *p = m->findPeer (peer);
	if (!p) return;
	if (text.empty ())
	{					// (rien à envoyer : la conversation s'ouvre)
		for (auto &c : m->chats) if (c.peer == peer) return;
		ChatRow c;
		c.peer = peer;
		c.name = p->nick.empty () ? ipText (p->ip) : p->nick;
		m->chats.push_back (c);
		return;
	}
	std::string t = text.substr (0, 450);
	while (!t.empty () && !isUtf8 (t)) t.pop_back ();
	m->chat (*p, t, true);
	if (p->conn && p->hello) { Buf b; b.str (t); m->sendPacket (p->conn, P_ED2K, C_MESSAGE, b); return; }
	p->say.push_back (t);
	if (!m->dial (*p)) { p->say.clear (); m->chat (*p, T ("(ce client ne peut pas être joint)"), false); }
}
std::vector<ChatRow> Engine::chats () { LOCK; return m->chats; }
void Engine::readChat (u64 peer) { LOCK; for (auto &c : m->chats) if (c.peer == peer) c.unread = false; }
void Engine::closeChat (u64 peer)
{
	LOCK;
	for (auto i = m->chats.begin (); i != m->chats.end (); ++i) if (i->peer == peer) { m->chats.erase (i); return; }
}

void Engine::askShared (u64 peer)
{
	LOCK;
	Peer *p = m->findPeer (peer);
	if (!p) return;
	SearchTab t;
	t.r.id = m->nextTab++;
	t.r.type = t.r.params.type = ST_CLIENT;
	t.r.title = p->nick.empty () ? ipText (p->ip) : p->nick;
	t.r.running = true;
	t.started = m->now;
	p->wantShared = t.r.id;
	m->tabs.push_back (t);
	if (p->conn && p->hello) m->sendPacket (p->conn, P_ED2K, C_ASKSHARED, Buf ());
	else if (!m->dial (*p)) { m->tabs.back ().r.running = false; p->wantShared = 0; }
}

// ---- les chiffres ----------------------------------------------------------------------------------------------------------------------------

Stats Engine::stats ()
{
	LOCK;
	Stats s = m->st;
	s.down = m->downRate.v;
	s.up = m->upRate.v;
	s.conns = (int) m->conns.size ();
	for (auto &e : m->peers)
	{
		Peer &p = *e.second;
		s.uploads += p.us == US_ACTIVE;
		s.queue += p.us == US_QUEUED;
		s.loading += p.ds == DS_LOADING;
		if (p.file) { s.sources++; s.origins[p.origin]++; }
		if (!p.soft.empty ()) s.softs[p.soft]++;
	}
	for (auto &f : m->files) s.downloads += f->running ();
	for (auto &e : m->shared) s.sharedSize += e.second.k.size;
	s.sharedCount = (int) m->shared.size ();
	s.hashing = m->hashing;
	s.hashingName = m->hashingName;
	for (auto &x : m->servers) { s.udpUsers += x.users; s.udpFiles += x.files; }
	s.filtered = m->filtered;
	s.ranges = (int) m->ranges.size ();
	return s;
}
std::vector<Sample> Engine::history () { LOCK; return std::vector<Sample> (m->samples.begin (), m->samples.end ()); }
void Engine::resetStats () { LOCK; m->st.all = m->st.now; }
std::string Engine::lastFinished () { LOCK; return m->lastDone; }

} // namespace edk
