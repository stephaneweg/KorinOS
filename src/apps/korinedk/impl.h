//
// impl.h -- Korin EDK : l'intérieur du moteur (voir core.h), partagé par core.cpp (boucle, serveurs, fichiers, fonctions
// publiques) et peers.cpp (le protocole entre clients : demander, recevoir, envoyer).
//
#pragma once
#include "core.h"

namespace edk {

#define T(s)	(translate ? translate (s) : (s))
std::string fmt (const char *f, ...) __attribute__ ((format (printf, 1, 2)));
void trace (const char *f, ...) __attribute__ ((format (printf, 1, 2)));
u64 nowMs ();
u64 epoch ();
u32 rnd ();

struct Peer;

struct Conn
{
	int fd = -1;
	u32 ip = 0;
	u16 port = 0;
	bool server = false, incoming = false, dead = false;
	std::vector<u8> in, out, wait, neg;		// wait : les paquets d'avant la fin de la poignée de main obfusquée
	size_t inAt = 0, outAt = 0;
	enum { CLEAR, UNKNOWN, IN_KEY, IN_NEG, OUT_NEG, ON } crypt = CLEAR;
	Rc4 rx, tx;
	Peer *peer = 0;
	u64 born = 0, last = 0;
	size_t pending () const { return out.size () - outAt; }
};

struct Block
{
	u64 a = 0, b = 0, got = 0, out = 0;		// out : octets décompressés
	z_stream *z = 0;
	Block () {}
	Block (u64 x, u64 y) : a (x), b (y) {}
	Block (const Block &) = delete;
	Block &operator= (const Block &) = delete;
	~Block () { if (z) { inflateEnd (z); delete z; } }
};

struct Rate					// une vitesse lissée
{
	u64 acc = 0;
	double v = 0;
	void add (u64 n) { acc += n; }
	void tick (double dt) { v += ((double) acc / dt - v) * .28; acc = 0; if (v < 20) v = 0; }
};

struct PartFile;

struct Peer
{
	u64 id = 0;
	u32 ip = 0, userId = 0, srvIp = 0;		// ip : 0 si inconnue (Low ID)
	u16 port = 0, udpPort = 0, kadPort = 0, srvPort = 0;
	bool lowId = false, hasHash = false, friend_ = false;
	Hash hash {};
	std::string nick, soft;
	// ce que son logiciel sait faire
	bool emule = false, large = false, sx2 = false, canCrypt = false, wantCrypt = false, needCrypt = false;
	int comp = 0, udpVer = 0, sx = 0, extReq = 0, comments = 0, kadVer = 0;
	Conn *conn = 0;
	bool connecting = false, hello = false;
	int fails = 0;
	u64 born = 0, seen = 0, connectAt = 0;
	bool bad = false;				// il a donné des données fausses
	bool noCrypt = false, plainNext = false;				// l'obfuscation a échoué : en clair la fois d'après

	// en réception
	PartFile *file = 0;
	std::vector<u32> others;			// les autres fichiers qu'il a et que nous voulons
	int ds = DS_IDLE, origin = SRC_SERVER, rank = 0;
	bool queueFull = false, partsKnown = false, udpTried = false;
	Bits parts;
	u64 nextAsk = 0, lastAsk = 0, lastSx = 0, lastBlock = 0, lastUdp = 0;
	std::list<Block> blocks;
	Rate down;
	u64 got = 0;
	std::string theirName, comment;
	int rating = 0;

	// en envoi
	int us = US_NONE;
	Hash upHash {};
	bool upFile = false;
	Bits upParts;
	u64 waitStart = 0, upLast = 0, upStart = 0, upSent = 0, lastSrcReq = 0;
	std::deque<std::pair<u64, u64>> upReq;
	std::deque<std::pair<u64, u64>> upDone;
	bool upReading = false, descSent = false;
	std::vector<u8> upBuf;				// le bloc en cours d'envoi (compressé ou non)
	size_t upAt = 0;
	u64 upA = 0, upB = 0;
	bool upPacked = false;
	Rate up;

	std::deque<std::string> say;			// messages à envoyer
	int wantShared = 0;				// la recherche qui attend sa liste (0 : aucune)
	bool fwAck = false;
};

struct PartFile
{
	u32 id = 0;
	PartMeta m;
	std::string path;				// <temp>/<NNN>.part
	int state = FS_WAITING;
	std::string error;
	std::vector<bool> checking;
	std::set<u32> ich;				// parties fausses dont on garde les octets
	std::map<u32, std::set<u64>> from;		// qui a donné chaque partie
	std::vector<u16> avail;
	Rate down;
	int sources = 0, usable = 0, active = 0, queued = 0;
	u64 nextServer = 0, nextKad = 0, saved = 0, notesAt = 0;
	bool dirty = false;
	std::vector<Comment> notes;
	std::string donePath;
	u64 done () const { return m.size - rangeSum (m.gaps); }
	bool running () const { return state == FS_WAITING || state == FS_RUNNING; }
	u32 parts () const { return partCount (m.size); }
	bool partDone (u32 p) const { return p < m.verified.size () && m.verified[p]; }
	bool partFull (u32 p) const
	{
		u64 a = (u64) p * PART_SIZE, b = partEnd (m.size, p);
		for (auto &g : m.gaps) if (g.first < b && g.second > a) return false;
		return true;
	}
	int prio () const { return m.prio != PR_AUTO ? m.prio : sources > 100 ? PR_LOW : sources > 20 ? PR_NORMAL : PR_HIGH; }
};

struct SharedFile
{
	KnownFile k;
	u64 up = 0;					// cette session
	u32 reqs = 0, accepts = 0, complete = 0;
	bool ed2k = false;
	u64 kadAt = 0, noteAt = 0;
	int prio () const { return k.prio != PR_AUTO ? k.prio : reqs > 60 ? PR_LOW : reqs > 15 ? PR_NORMAL : PR_HIGH; }
};

struct Credit { u64 up = 0, down = 0, last = 0; };

struct SearchTab
{
	SearchRow r;
	std::vector<SearchHit> hits;
	std::map<Hash, size_t> index;
	std::vector<std::map<std::string, u32>> votes;	// les noms de chaque fichier, par nombre de sources
	std::vector<u8> expr;
	u64 version = 1, started = 0, nextServer = 0;
	std::vector<std::pair<u32, u16>> left;		// serveurs à interroger (recherche globale)
	size_t total = 0;
	Hash client {};
};

struct Engine::Impl : std::enable_shared_from_this<Engine::Impl>
{
	Engine *owner = 0;
	std::string dir;
	std::mutex mu;
	std::atomic<int> waiters { 0 };		// l'interface attend le verrou
	std::atomic<bool> quit { false };
	std::thread loopThread, ioThread, hashThread;
	Prefs prefs;
	Hash user {};
	u32 localIp = 0, gateway = 0, publicIp = 0;
	std::string mapState;

	// ---- les fils à part
	std::mutex ioMu;
	std::condition_variable ioCv;
	std::deque<std::function<void ()>> ioQueue;
	std::atomic<u64> ioBytes { 0 };
	std::map<std::string, std::pair<int, u64>> ioFiles;	// (au fil des fichiers seul)
	std::mutex postMu;
	std::deque<std::function<void ()>> posted;	// à faire par le moteur, sous le verrou
	std::mutex connMu;
	std::condition_variable connCv;
	struct Dial { u64 peer; u32 ip; u16 port; };	// peer 0 : le serveur
	std::deque<Dial> dials;
	int dialing = 0;
	std::mutex hashMu;
	std::condition_variable hashCv;
	bool scanWanted = false;

	void io (std::function<void ()> f, u64 bytes = 0);
	void post (std::function<void ()> f) { std::lock_guard<std::mutex> l (postMu); posted.push_back (std::move (f)); }
	void ioLoop ();
	int ioOpen (const std::string &path, bool create);
	void ioClose (const std::string &path);
	bool ioWrite (const std::string &path, u64 at, const u8 *p, size_t n);
	bool ioRead (const std::string &path, u64 at, u8 *p, size_t n);
	void dialLoop ();
	void hashLoop ();
	bool hashFile (const std::string &path, KnownFile &k);
	void task (std::function<void (std::shared_ptr<Impl>)> f);

	// ---- la boucle
	int listenFd = -1, udpFd = -1;
	int boundTcp = 0, boundUdp = 0;
	std::list<std::unique_ptr<Conn>> conns;
	u64 now = 0, lastSecond = 0, lastRate = 0, lastSample = 0, lastSave = 0;
	double downTok = 0, upTok = 0;
	void loop ();
	void openPorts ();
	void second ();
	void readConn (Conn *c);
	void flushConn (Conn *c);
	void feed (Conn *c, u8 *p, size_t n);
	void parse (Conn *c);
	void kill (Conn *c, const char *why = "");
	Conn *newConn (int fd, u32 ip, u16 port, bool incoming);
	void sendPacket (Conn *c, u8 proto, u8 op, const Buf &b, bool pack = false);
	void put (Conn *c, const u8 *p, size_t n);
	void startCrypt (Conn *c, const Hash &h);
	void acceptAll ();
	void udpAll ();
	void sendUdp (u32 ip, u16 port, const u8 *p, size_t n);
	void sendUdp (u32 ip, u16 port, u8 proto, u8 op, const Buf &b);
	void doMap ();

	// ---- le journal
	std::string logs[2];
	u64 logVersion[2] = { 1, 1 };
	void say (int which, const std::string &s);
	void log (const std::string &s) { say (0, s); }

	// ---- les serveurs
	std::vector<Server> servers;
	bool serversDirty = false, wanted = false;
	int srvState = 0;				// 0 non, 1 connexion, 2 identification, 3 connecté
	Conn *srv = 0;
	u32 srvIp = 0;
	u16 srvPort = 0;
	u32 myId = 0;
	u64 srvSince = 0, srvRetry = 0, srvKeep = 0, offerAt = 0, nextSrcReq = 0, nextGlobal = 0, nextPing = 0;
	bool offerDirty = false, srvLast = false;	// srvLast : un serveur choisi à la main (pas de repli)
	std::vector<std::pair<u32, u16>> tried;
	std::deque<u32> srcQueue;
	std::set<Hash> offered;				// déjà annoncés au serveur en cours
	size_t globalAt = 0, pingAt = 0;
	std::map<std::string, u32> resolved;
	Server *findServer (u32 ip, u16 port);
	Server *current () { return srvState ? findServer (srvIp, srvPort) : 0; }
	Server *addServer (const Server &s, bool announce = false);
	void dialServer (Server &s);
	void nextServer ();
	void serverGone (const char *why);
	void serverPacket (Conn *c, u8 proto, u8 op, Buf &b);
	void serverUdp (u32 ip, u16 port, u8 op, Buf &b);
	void offerFiles ();
	void serverSecond ();
	void askGlobalSources ();
	void pingServer (Server &s);
	void foundSources (Buf &b, bool obfu, int origin, u32 sip, u16 sport);

	// ---- Kad
	Kad kad;
	std::map<int, int> kadTabs;			// recherche Kad -> onglet
	std::map<std::string, u64> wordAt;
	u64 kadPubAt = 0;
	void setupKad ();
	void kadSecond ();

	// ---- les filtres
	std::vector<IpRange> ranges;
	int filtered = 0;
	bool blocked (u32 ip);
	bool usableIp (u32 ip) { return isGoodIp (ip, !prefs.filterLan) && !blocked (ip); }

	// ---- les fichiers
	std::list<std::unique_ptr<PartFile>> files;
	u32 nextFile = 1;
	std::map<Hash, SharedFile> shared;
	std::map<std::string, KnownFile> known;		// par chemin (les empreintes déjà faites)
	bool knownDirty = false;
	int hashing = 0;
	std::string hashingName, lastDone;
	std::set<Hash> cancelled;
	PartFile *findFile (u32 id);
	PartFile *findFile (const Hash &h);
	void loadParts ();
	void importOld ();
	void saveFile (PartFile &f, bool wait = false);
	void removeFile (PartFile &f, bool erase);
	void setState (PartFile &f, int state);
	void checkParts (PartFile &f);
	void verify (PartFile &f, u32 part, bool ich);
	void verified (u32 id, u32 part, bool ok, bool ich, bool readable);
	void complete (PartFile &f);
	bool partHash (PartFile &f, u32 part, Hash &h);
	void scan ();
	void fileSecond ();
	std::string incomingOf (int cat);
	bool sharePath (const Hash &h, std::string &path, u64 &size, PartFile **pf);
	std::vector<Hash> hashesOf (const Hash &h);

	// ---- les clients (peers.cpp)
	std::map<u64, std::unique_ptr<Peer>> peers;
	u64 nextPeer = 1;
	std::unordered_map<std::string, Credit> credits;
	std::vector<Friend> friends;
	std::vector<ChatRow> chats;
	u64 lastSlot = 0;
	Peer *newPeer ();
	Peer *findPeer (u64 id) { auto i = peers.find (id); return i == peers.end () ? 0 : i->second.get (); }
	Peer *findPeer (u32 ip, u16 port);
	bool addSource (PartFile &f, u32 userId, u32 ip, u16 port, u32 sip, u16 sport, const Hash *h, int origin, u8 crypt = 0);
	void leave (Peer &p, bool lost);
	void dropFile (Peer &p, PartFile &f);
	void swapFile (Peer &p);
	bool dial (Peer &p);
	void dialed (u64 id, int fd, u32 ip, u16 port);
	void peerGone (Peer &p, const char *why);
	void sendHello (Peer &p, bool answer);
	bool readHello (Peer &p, Buf &b);
	void sendInfo (Peer &p, bool answer);
	void readInfo (Peer &p, Buf &b);
	void ready (Peer &p);
	void peerPacket (Conn *c, u8 proto, u8 op, Buf &b);
	void peerUdp (u32 ip, u16 port, u8 op, Buf &b);
	void askPeer (Peer &p);
	void sendFileRequest (Peer &p);
	void writeStatus (Buf &b, PartFile *f);
	void readStatus (Peer &p, Buf &b);
	void decide (Peer &p);
	bool needs (Peer &p, PartFile &f);
	void requestBlocks (Peer &p);
	bool pickBlock (Peer &p, PartFile &f, u64 &a, u64 &b);
	void received (Peer &p, PartFile &f, u64 at, const u8 *d, size_t n);
	void blockData (Peer &p, u8 op, Buf &b);
	void cancelBlocks (Peer &p) { p.blocks.clear (); }
	void answerSources (Peer &p, PartFile *f, const Hash &h, int version, bool two);
	void readSources (Peer &p, Buf &b, bool two);
	bool uploadAsked (Peer &p, const Hash &h, Buf *ext);
	void enqueue (Peer &p);
	void startUpload (Peer &p);
	void stopUpload (Peer &p, bool requeue);
	void sendRank (Peer &p);
	int rankOf (Peer &p);
	double score (Peer &p);
	double ratio (Peer &p);
	Credit &credit (Peer &p) { return credits[std::string ((const char *) p.hash.data (), 16)]; }
	void pumpUploads ();
	void uploadSecond ();
	void peersSecond ();
	void sendDesc (Peer &p);
	void chat (Peer &p, const std::string &text, bool mine);
	void sharedAnswer (Peer &p, Buf &b);
	Friend *friendOf (const Peer &p);

	// ---- les recherches
	std::list<SearchTab> tabs;
	int nextTab = 1, localTab = 0;
	u64 localAt = 0;
	SearchTab *findTab (int id);
	void addHit (SearchTab &t, SearchHit h, const std::string &name, u32 weight);
	bool readHit (Buf &b, SearchHit &h);
	void searchSecond ();

	// ---- les chiffres
	Stats st;
	std::deque<Sample> samples;
	Rate downRate, upRate;
	void saveAll ();
	void loadStats ();
};

std::vector<u8> searchExpr (const SearchParams &p, const std::string &skipWord, bool kad);

} // namespace edk
