//
// kadtest.cpp -- Kad de Korin EDK dans un réseau simulé (60 nœuds, une horloge à nous) : amorçage, table, publication et
// recherche de mots, de sources et de notes. Aucun socket.
//
#include "../../../src/apps/korinedk/kad.h"
#include <memory>
#include <random>
using namespace edk;

struct Packet { u32 from; u16 fp; u32 to; std::vector<u8> d; };
int main ()
{
	const int N = 60;
	std::mt19937 g (7);
	std::vector<std::unique_ptr<Kad>> k;
	std::vector<Packet> wire;
	std::vector<int> words (N), sources (N), notes (N), done (N);
	auto ipOf = [] (int i) { return 80u | 1u << 8 | (u32) (i + 1) << 24; };	// 80.1.0.i
	u64 now = 1000, bytes = 0, packets = 0;
	for (int i = 0; i < N; i++)
	{
		auto x = std::make_unique<Kad> ();
		for (u8 &b : x->id) b = (u8) g ();
		x->id[0] = 0x55;				// (proches : sinon 60 nœuds seraient trop loin de toute cible)
		for (u8 &b : x->user) b = (u8) g ();
		x->udpKey = g ();
		x->tcpPort = (u16) (4000 + i);
		x->udpPort = 4672;
		x->env.send = [&, i] (u32 ip, u16, const std::vector<u8> &d) { bytes += d.size (); packets++; wire.push_back ({ ipOf (i), 4672, ip, d }); };
		x->env.onFile = [&, i] (int, const KadFileHit &h) { words[i]++; if (words[i] == 1 && i == 9) printf ("  trouvé : %s, %llu octets, %s\n", h.name.c_str (), (unsigned long long) h.size, h.type.c_str ()); };
		x->env.onSource = [&, i] (const Hash &, const KadSourceHit &h) { sources[i]++; if (h.ip != ipOf (3) || h.tcp != 4003) printf ("  mauvaise source %s:%u\n", ipText (h.ip).c_str (), h.tcp); };
		x->env.onNote = [&, i] (const Hash &, const KadNote &n) { notes[i]++; if (n.rating != 5 || n.comment != "Très bien") printf ("  mauvaise note\n"); };
		x->env.onDone = [&, i] (int) { done[i]++; };
		x->tick (now);
		x->start ();
		k.push_back (std::move (x));
	}
	auto run = [&] (int seconds) {
		for (int t = 0; t < seconds * 10; t++)
		{
			now += 100;
			std::vector<Packet> w;
			w.swap (wire);
			for (auto &p : w)
			{
				u32 i = (p.to >> 24) - 1;
				if (i < (u32) N && g () % 50) { k[i]->tick (now); k[i]->packet (p.from, p.fp, p.d.data (), p.d.size ()); }	// (2 % de pertes)
			}
			for (auto &x : k) x->tick (now);
		}
	};
	for (int i = 1; i < N; i++) k[(size_t) i]->bootstrap (ipOf (i % 5 ? 0 : i / 5), 4672);
	run (180);
	std::vector<size_t> c;				// (quelques nœuds perdent leur unique paquet d'amorçage : pas eux)
	for (auto &x : k) c.push_back (x->contactCount ());
	std::sort (c.begin (), c.end ());
	size_t lo = c[(size_t) N / 5], hi = c.back ();
	printf ("contacts : %zu à %zu ; %llu paquets, %llu Ko\n", lo, hi, (unsigned long long) packets, (unsigned long long) bytes / 1024);
	Hash file = md4Of ("fichier", 7);
	file[0] = 0x55;
	k[3]->publishSource (file, 5000000000ull, 1);
	k[3]->publishNote (file, "Mon Film.avi", 5000000000ull, "Très bien", 5);
	std::string word;				// un mot dont l'empreinte tombe près des nœuds
	for (int i = 0; ; i++) { word = "mot" + std::to_string (i); if (md4Of (word.data (), word.size ())[0] == 0x55) break; }
	std::vector<KadPublish> v { { file, "Mon Film " + word + " essai.avi", 5000000000ull, 1 }, { md4Of ("b", 1), "autre " + word + ".txt", 1000, 3 } };
	k[3]->publishWord (word, v);
	run (60);
	size_t idx = 0;
	for (auto &x : k) idx += x->indexed ();
	Buf e;						// (« essai », et type vidéo)
	e.w8 (0); e.w8 (0); e.w8 (1); e.str ("essai"); e.w8 (2); e.str ("Video"); e.w16 (1); e.w8 (FT_TYPE);
	int s1 = k[9]->searchWords (word, e.d), s2 = k[40]->searchWords (word, {});
	k[20]->searchSources (file, 5000000000ull);
	k[30]->searchNotes (file, 5000000000ull);
	run (60);
	printf ("index %zu ; recherches %d %d ; mots filtrés %d, mots %d, sources %d, notes %d, finies %d %d\n", idx, s1, s2, words[9], words[40], sources[20], notes[30], done[9], done[40]);
	auto nodes = k[6]->saveNodes ();
	Kad z;
	for (u8 &b : z.id) b = (u8) g ();
	z.id[0] = 0x55;
	z.running = true;
	int n = z.loadNodes (nodes);
	printf ("nodes.dat : %d relus ; nœuds estimés %llu\n", n, (unsigned long long) k[6]->users ());
	bool ok = lo >= 20 && words[9] > 0 && words[40] > words[9] && sources[20] > 0 && notes[30] > 0 && n > 5;
	puts (ok ? "RÉUSSI" : "ÉCHEC");
	return !ok;
}
