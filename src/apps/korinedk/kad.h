//
// kad.h -- Korin EDK : le réseau Kad (KADEMLIA2 d'eMule), sans serveur : la table des contacts, les recherches
// itératives (mots, sources, notes), la publication de nos fichiers, et notre part de l'index des autres.
// Tout tourne dans le fil du moteur (core.cpp), qui donne les paquets reçus et envoie les nôtres par Env.
//
#pragma once
#include "proto.h"
#include <deque>
#include <functional>
#include <map>
#include <set>

namespace edk {

struct KadContact
{
	Hash id {};
	u32 ip = 0;					// (ordre eD2k)
	u16 udp = 0, tcp = 0;
	u8 ver = 0;
	u32 key = 0;					// la clé qu'il nous a donnée (paquets obfusqués)
	bool verified = false;
	u64 seen = 0, asked = 0;			// ms ; seen 0 : jamais répondu
	int fails = 0;
};

struct KadFileHit { Hash hash; std::string name; u64 size = 0; u32 sources = 0; std::string type; int rating = 0; };
struct KadSourceHit { Hash user; int type = 0; u32 ip = 0; u16 tcp = 0, udp = 0; u32 buddyIp = 0; u16 buddyPort = 0; Hash buddy {}; u8 crypt = 0; };
struct KadNote { std::string name, comment; int rating = 0; };
struct KadPublish { Hash hash; std::string name; u64 size; u32 complete; };

class Kad
{
public:
	struct Env
	{
		std::function<void (u32 ip, u16 port, const std::vector<u8> &)> send;
		std::function<void (int search, const KadFileHit &)> onFile;
		std::function<void (const Hash &file, const KadSourceHit &)> onSource;
		std::function<void (const Hash &file, const KadNote &)> onNote;
		std::function<void (int search)> onDone;
		std::function<void (u32 ip, u16 tcp, const Hash &user, u8 options)> fwCheck;	// un nœud demande si son port est ouvert
		std::function<void (u32 publicIp)> onPublicIp;
		std::function<bool (u32 ip)> filtered;
		std::function<void (const std::string &)> log;
	};
	Env env;
	Hash id {}, user {};
	u32 udpKey = 0;
	u16 tcpPort = 4662, udpPort = 4672;
	bool running = false, lanOk = false;

	void start ();
	void stop ();
	void tick (u64 now);
	void packet (u32 ip, u16 port, const u8 *p, size_t n);	// un datagramme reçu, obfusqué ou non
	void bootstrap (u32 ip, u16 port);
	int loadNodes (const std::vector<u8> &file);		// nodes.dat -> contacts ajoutés (-1 : pas un nodes.dat)
	std::vector<u8> saveNodes () const;

	// words : le premier mot indexé est cherché, le reste filtre (expr : l'expression eD2k déjà écrite)
	int searchWords (const std::string &word, const std::vector<u8> &expr);
	void searchSources (const Hash &file, u64 size);
	void searchNotes (const Hash &file, u64 size);
	void publishSource (const Hash &file, u64 size, u32 complete);
	void publishWord (const std::string &word, const std::vector<KadPublish> &files);
	void publishNote (const Hash &file, const std::string &name, u64 size, const std::string &comment, int rating);
	void cancel (int search);
	bool busy () const { return m_searches.size () >= 12; }

	bool connected () const { return running && m_lastRecv && m_now - m_lastRecv < 20 * 60000; }
	bool firewalled () const { return m_fwAcks < 1; }
	bool fwKnown () const { return m_fwAcks >= 1 || m_fwAsked >= 4; }
	void fwAck (u32 ip) { if (m_fwIps.count (ip)) m_fwAcks++; }
	bool fwAskedTo (u32 ip) const { return m_fwIps.count (ip) != 0; }
	size_t contactCount () const { return m_contacts.size (); }
	size_t indexed () const { return m_words.size () + m_sources.size (); }
	size_t searchCount () const { return m_searches.size (); }
	u64 users () const;					// une estimation, par la densité des nœuds proches
	std::vector<KadContact> contacts () const;
	u64 sentPackets = 0, recvPackets = 0;

	static std::vector<std::string> words (const std::string &name);	// les mots clés d'un nom (3 octets au moins)

private:
	enum SType { NODE, WORD, FILE_, NOTES, STORE_FILE, STORE_WORD, STORE_NOTE };
	struct Cand { KadContact c; int state = 0; u64 at = 0; bool acted = false; };	// 0 à demander, 1 demandé, 2 a répondu, 3 muet
	struct Search
	{
		int id;
		SType type;
		Hash target;
		u64 born = 0, lastNew = 0;
		std::map<Hash, Cand> cands;			// par distance à la cible
		u64 size = 0;
		u32 complete = 0;
		std::vector<u8> expr;
		std::vector<KadPublish> files;
		std::string name, comment;
		int rating = 0, hits = 0, acted = 0;
	};
	struct Entry { Hash id; u32 ip = 0; u16 udp = 0; u64 size = 0, until = 0; std::string name; std::vector<u8> tags; int tagCount = 0; };
	typedef std::map<Hash, std::map<Hash, Entry>> Index;

	std::map<Hash, KadContact> m_contacts;			// par identifiant
	std::map<int, int> m_buckets;				// zone -> nombre de contacts
	std::map<int, Search> m_searches;
	std::deque<std::pair<u32, u16>> m_boot;
	Index m_words, m_sources, m_notes;
	std::map<u32, std::pair<u64, int>> m_flood;		// ip -> début de la minute, paquets
	std::set<u32> m_fwIps;
	int m_nextId = 1, m_fwAcks = 0, m_fwAsked = 0;
	u64 m_now = 0, m_lastRecv = 0, m_nextHello = 0, m_nextLookup = 0, m_nextBoot = 0, m_nextClean = 0;

	int zone (const Hash &h) const;
	bool add (KadContact c, bool heard);
	void drop (const Hash &h);
	std::vector<KadContact> closest (const Hash &target, size_t n) const;
	void send (u8 op, const Buf &b, u32 ip, u16 port, const Hash *to, u32 key);
	void sendTo (u8 op, const Buf &b, const KadContact &c) { send (op, b, c.ip, c.udp, c.ver >= 6 ? &c.id : 0, c.key); }
	void hello (u8 op, u32 ip, u16 port, const Hash *to, u32 key, bool ack);
	int begin (SType t, const Hash &target);
	void step (Search &s);
	void act (Search &s, Cand &c);
	void handle (u8 op, Buf &b, u32 ip, u16 port, bool validKey, u32 senderKey);
	void results (Buf &b);
	void sendEntries (Index &ix, const Hash &target, u32 ip, u16 port, u32 key, u32 from, u64 size, Buf *expr);
	void storeEntry (Index &ix, size_t maxTargets, size_t maxEach, const Hash &target, const Entry &e);
	u32 verifyKey (u32 ip) const;
};

void kadPut (Buf &b, const Hash &h);			// l'écriture de 128 bits de Kad : quatre mots de 32 bits retournés
Hash kadGet (Buf &b);

} // namespace edk
