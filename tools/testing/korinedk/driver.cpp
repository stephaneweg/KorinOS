//
// driver.cpp -- le moteur de Korin EDK sans interface, pour les essais sur un PC (voir run.sh) : une commande par ligne
// sur l'entrée, des lignes de texte en réponse.
//
#include "../../../src/apps/korinedk/core.h"
#include <iostream>
#include <sstream>
#include <unistd.h>
using namespace edk;

int main (int argc, char **argv)
{
	if (argc > 3 && !strcmp (argv[1], "--links"))
	{					// --links ip:port fichier… : leurs liens ed2k, avec cette source
		for (int i = 3; i < argc; i++)
		{
			std::vector<u8> d;
			readFile (argv[i], d);
			std::vector<Hash> h;
			for (u32 p = 0; p < ed2kPartCount (d.size ()); p++) { u64 a = p * PART_SIZE; h.push_back (md4Of (d.data () + a, (size_t) (std::min<u64> (d.size (), a + PART_SIZE) - a))); }
			std::string n = argv[i], l = fileLink (n.substr (n.rfind ('/') + 1), d.size (), hashOfParts (h));
			l.pop_back ();
			printf ("%s/|sources,%s|/\n", l.c_str (), argv[2]);
		}
		return 0;
	}
	if (argc < 4) return 2;
	std::string dir = argv[1], nick = argc > 4 ? argv[4] : "essai";
	makeDirs (dir);
	std::vector<u8> b;
	if (!readFile (dir + "/settings.ini", b))
	{
		Prefs p;
		p.tcpPort = atoi (argv[2]);
		p.udpPort = atoi (argv[3]);
		p.nick = nick;
		p.upnp = p.autoConnect = p.filterLan = false;
		p.incoming = dir + "/in";
		p.temp = dir + "/temp";
		p.seeShares = 0;
		std::string t = prefsText (p);
		writeFile (dir + "/settings.ini", t.data (), t.size ());
	}
	Engine e;
	e.start (dir);
	std::string line;
	while (std::getline (std::cin, line))
	{
		std::istringstream s (line);
		std::string c, a;
		s >> c;
		auto rest = [&] { std::getline (s, a); while (!a.empty () && a[0] == ' ') a.erase (0, 1); return a; };
		if (c == "sleep") { double t; s >> t; usleep ((useconds_t) (t * 1e6)); }
		else if (c == "server") { std::string h; int p; s >> h >> p; printf ("add %d\n", e.addServer (h, (u16) p)); }
		else if (c == "met") { std::vector<u8> d; readFile (rest (), d); printf ("met %d\n", e.importServerMet (d)); }
		else if (c == "connect") e.connect ();
		else if (c == "disconnect") e.disconnect ();
		else if (c == "set") { std::string t = prefsText (e.prefs ()) + rest () + "\n"; Prefs p; parsePrefs (t, p); e.setPrefs (p); }
		else if (c == "kad") { std::string h; int p; u32 ip = 0; s >> h >> p; ipParse (h, ip); e.kadBootstrap (ip, (u16) p); }
		else if (c == "link") { std::string m; bool ok = e.addLink (rest (), 0, m); printf ("link %d %s\n", ok, m.c_str ()); }
		else if (c == "search") { SearchParams p; s >> p.type; p.text = rest (); printf ("search %d\n", e.search (p)); }
		else if (c == "hits") { int id; u64 v = 0; s >> id; for (auto &h : e.hits (id, v)) printf ("hit %s %llu %u %s\n", toHex (h.hash).c_str (), (unsigned long long) h.size, h.sources, h.name.c_str ()); }
		else if (c == "getall") { int id; u64 v = 0; s >> id; for (auto &h : e.hits (id, v)) e.download (h.name, h.size, h.hash); }
		else if (c == "pause" || c == "resume") { for (auto &f : e.files ()) if (c == "pause") e.pause (f.id); else e.resume (f.id); }
		else if (c == "waitdone")
		{
			double t;
			s >> t;
			bool all = false;
			for (int i = 0; i < t * 10 && !all; i++)
			{
				usleep (100000);
				auto f = e.files ();
				all = !f.empty ();
				for (auto &x : f) all &= x.state == FS_DONE;
			}
			printf ("waitdone %d\n", all);
		}
		else if (c == "status")
		{
			Status t = e.status ();
			Stats k = e.stats ();
			printf ("status ed2k %d low %d id %u kad %d/%d contacts %zu fw %d idx %zu users %u | down %.0f up %.0f conns %d ups %d queue %d src %d shared %d\n", t.connected, t.lowId, t.id, t.kadOn,
				t.kadConnected, t.kadContacts, t.kadFirewalled, t.kadIndexed, t.users, k.down, k.up, k.conns, k.uploads, k.queue, k.sources, k.sharedCount);
		}
		else if (c == "files")
			for (auto &f : e.files ())
			{
				printf ("file %u st %d %llu/%llu %.0f o/s src %d act %d parts %u/%u corrupt %llu gain %llu %s %s\n", f.id, f.state, (unsigned long long) f.done, (unsigned long long) f.size,
					f.speed, f.sources, f.active, f.partsOk, f.partsTotal, (unsigned long long) f.corrupt, (unsigned long long) f.gained, f.name.c_str (), f.error.c_str ());
				for (auto &x : e.sources (f.id)) printf ("  src %s %s [%s] st %d rank %d %.0f got %llu parts %d/%d %s low %d obf %d\n", x.nick.c_str (), x.ip.c_str (), x.soft.c_str (), x.state,
					x.rank, x.speed, (unsigned long long) x.got, x.parts, x.partCount, x.origin.c_str (), x.lowId, x.obfuscated);
				for (auto &x : e.comments (f.id)) printf ("  comment %s %d %s\n", x.who.c_str (), x.rating, x.text.c_str ());
			}
		else if (c == "shared") for (auto &f : e.shared ()) printf ("shared %d %d %s\n", f.ed2k, f.kad, fileLink (f.name, f.size, f.hash).c_str ());
		else if (c == "comment") { int r; s >> r; std::string t = rest (); for (auto &f : e.shared ()) e.setComment (f.hash, t, r); }
		else if (c == "uploads") for (int q = 0; q < 2; q++) for (auto &u : e.uploads (q)) printf ("up %d %s [%s] %s %.0f sent %llu ratio %.1f\n", q, u.nick.c_str (), u.soft.c_str (), u.file.c_str (), u.speed, (unsigned long long) u.sent, u.ratio);
		else if (c == "say") { std::string t = rest (); for (auto &f : e.files ()) for (auto &x : e.sources (f.id)) e.sendMessage (x.id, t); }
		else if (c == "view") for (auto &f : e.files ()) for (auto &x : e.sources (f.id)) e.askShared (x.id);
		else if (c == "tabs") for (auto &t : e.searches ()) printf ("tab %d type %d run %d more %d n %d %s\n", t.id, t.type, t.running, t.more, t.count, t.title.c_str ());
		else if (c == "chats") for (auto &t : e.chats ()) for (auto &l : t.lines) printf ("chat %s %d %s\n", t.name.c_str (), l.mine, l.text.c_str ());
		else if (c == "servers") for (auto &x : e.servers ()) printf ("server %s:%u %s users %u ping %u fails %u\n", ipText (x.ip).c_str (), x.port, x.title ().c_str (), x.users, x.ping, x.fails);
		else if (c == "log") for (int k = 0; k < 2; k++) { u64 v = 0; printf ("%s", e.log (k, v).c_str ()); }
		else if (c == "quit") break;
		fflush (stdout);
	}
	e.stop ();
	printf ("fin\n");
	fflush (stdout);
	_exit (0);
}
