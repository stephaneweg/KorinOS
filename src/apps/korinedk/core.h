//
// core.h -- Korin EDK : le moteur d'un client eD2k / Kad complet (docs/etude/KORINEDK.md), sans interface.
//
// Un fil, le moteur, tient tout l'état : la connexion au serveur, les clients (TCP), l'UDP, Kad, les files d'attente. Il
// ne se bloque pas : les connexions sortantes (connect attend toujours sous Korin) sont faites par quelques fils à part,
// les lectures et écritures de fichiers par un autre, l'empreinte des fichiers partagés par un autre encore.
// L'interface appelle les fonctions publiques (elles prennent le verrou) et reçoit des copies.
//
#pragma once
#include "kad.h"
#include <atomic>
#include <condition_variable>
#include <functional>
#include <list>
#include <memory>
#include <mutex>
#include <set>
#include <thread>
#include <unordered_map>

namespace edk {

typedef std::vector<bool> Bits;
typedef std::vector<std::pair<u64, u64>> Ranges;	// [début, fin[, triés, disjoints

enum Prio { PR_VERYLOW, PR_LOW, PR_NORMAL, PR_HIGH, PR_VERYHIGH, PR_AUTO };	// (téléchargements : LOW, NORMAL, HIGH, AUTO)
enum FileState { FS_WAITING, FS_RUNNING, FS_PAUSED, FS_STOPPED, FS_COMPLETING, FS_DONE, FS_ERROR };
enum DlState { DS_IDLE, DS_CONNECTING, DS_ASKING, DS_HASHSET, DS_QUEUED, DS_LOADING, DS_NONEEDED, DS_CALLBACK, DS_LOWID, DS_UNREACHABLE };
enum UpState { US_NONE, US_QUEUED, US_CONNECTING, US_ACTIVE };
enum Origin { SRC_SERVER, SRC_GLOBAL, SRC_KAD, SRC_EXCHANGE, SRC_PASSIVE, SRC_LINK, SRC_SAVED };
enum SearchType { ST_LOCAL, ST_GLOBAL, ST_KAD, ST_CLIENT };

struct Category { std::string name, folder; u32 color = 0; };	// (la première, « Tous », n'est pas gardée)

struct Prefs
{
	std::string nick = "Korin EDK";
	int tcpPort = 4662, udpPort = 4672;
	int maxDown = 0, maxUp = 0;			// Ko/s, 0 : sans limite
	int maxConns = 40, maxSources = 300, slots = 0;	// slots 0 : automatique
	int queueSize = 1000;
	std::string incoming, temp;
	std::vector<std::string> shared;		// dossiers partagés, avec leurs sous-dossiers
	std::vector<Category> cats;
	bool ed2k = true, kad = true, autoConnect = true, reconnect = true, upnp = true;
	bool serversFromServer = false, removeDead = false, updateServers = false;
	int deadTries = 5;
	bool filterLan = true, ipFilter = true, obfuscate = true;
	bool addPaused = false, previewFirst = true, nextPaused = false, autoClear = false;
	int seeShares = 1;				// 0 tout le monde, 1 les amis, 2 personne
	bool messagesFriendsOnly = false;
	std::string serverUrl = "http://upd.emule-security.org/server.met";
	std::string nodesUrl = "http://upd.emule-security.org/nodes.dat";
	std::string filterUrl = "http://upd.emule-security.org/ipfilter.zip";
};

struct Server
{
	u32 ip = 0;
	u16 port = 0;
	std::string name, desc, version, host, auxPorts;	// host : un nom (adresse dynamique), sinon vide
	u32 users = 0, files = 0, maxUsers = 0, soft = 0, hard = 0, lowIds = 0, ping = 0, fails = 0, udpFlags = 0, tcpFlags = 0;
	int prio = PR_NORMAL;				// LOW, NORMAL, HIGH
	bool fixed = false;				// « statique » : jamais retiré
	// (l'état, non gardé)
	u32 challenge = 0;
	u64 pinged = 0, descAsked = 0, srcAsked = 0;
	bool connected = false, connecting = false;
	std::string title () const { return !name.empty () ? name : !host.empty () ? host : ipText (ip); }
};

struct SourceRow
{
	u64 id = 0;
	std::string nick, soft, file, ip, origin;
	int state = 0, rank = 0;
	double speed = 0;
	u64 got = 0, total = 0;
	int parts = 0, partCount = 0;
	Bits have;
	bool lowId = false, friend_ = false, obfuscated = false;
};

struct FileRow
{
	u32 id = 0;
	Hash hash {};
	std::string name, path, error;			// path : le fichier .part, ou le fichier fini
	u64 size = 0, done = 0, transferred = 0, up = 0;
	double speed = 0;
	int state = 0, prio = 0, cat = 0;
	bool autoPrio = false, preview = false, verified = false;
	int sources = 0, usable = 0, active = 0, queued = 0, elsewhere = 0;	// elsewhere : sources occupées à un autre de nos fichiers
	u64 added = 0, lastRecv = 0, lastComplete = 0;	// secondes (epoch) ; 0 : jamais
	std::vector<u16> avail;				// sources par partie
	Ranges gaps, asked;
	u32 partsOk = 0, partsTotal = 0;
	u64 corrupt = 0, gained = 0;			// octets perdus (parties fausses), gagnés (compression)
	int rating = 0, comments = 0;
	std::string queueText;
};

struct UploadRow
{
	u64 id = 0;
	std::string nick, soft, file, ip;
	int state = 0, rank = 0, prio = PR_NORMAL;
	double speed = 0, ratio = 1;
	u64 sent = 0, total = 0, wait = 0, since = 0;	// ms
	bool lowId = false, friend_ = false;
	Bits have;
};

struct SharedRow
{
	Hash hash {};
	std::string name, path, comment;
	u64 size = 0, up = 0, upAll = 0;
	u32 reqs = 0, reqsAll = 0, accepts = 0, acceptsAll = 0, complete = 0;
	int prio = PR_NORMAL, rating = 0;
	bool autoPrio = false, part = false, ed2k = false, kad = false;
};

struct SearchParams
{
	std::string text, ext;
	int type = ST_LOCAL, kind = K_ANY;
	u64 minSize = 0, maxSize = 0;
	u32 avail = 0;
};
struct SearchHit
{
	Hash hash {};
	std::string name, type, dir;
	u64 size = 0;
	u32 sources = 0, complete = 0, length = 0, bitrate = 0;
	int rating = 0;
	std::string artist, album, codec;
	std::vector<std::string> names;			// les autres noms du même fichier
	int known = 0;					// 1 en téléchargement, 2 déjà partagé ou fini, 3 annulé
};
struct SearchRow { int id = 0, type = 0, kad = 0; std::string title; bool running = false, more = false; int count = 0; double progress = 0; SearchParams params; };

struct Friend { Hash hash {}; std::string name; u32 ip = 0; u16 port = 0; bool slot = false, online = false; u64 seen = 0; };
struct ChatLine { u64 time; bool mine; std::string text; };
struct ChatRow { u64 peer = 0; std::string name; bool unread = false; std::vector<ChatLine> lines; };

struct Comment { std::string who, name, text; int rating = 0; };

struct Totals { u64 down = 0, up = 0; u32 done = 0; u64 seconds = 0; double peakDown = 0, peakUp = 0; };
struct Sample { float down, up, conns, active; };
struct Stats
{
	Totals now, all;				// session, depuis toujours (session comprise)
	double down = 0, up = 0;			// octets/s
	int conns = 0, uploads = 0, queue = 0, sources = 0, downloads = 0, loading = 0, peakConns = 0;
	u64 overDown = 0, overUp = 0, corrupt = 0, gained = 0;
	std::map<std::string, int> softs;		// logiciels des clients connus
	std::map<int, int> origins;
	u64 sharedSize = 0;
	int sharedCount = 0, hashing = 0;
	std::string hashingName;
	u64 udpUsers = 0, udpFiles = 0;			// tous les serveurs
	int filtered = 0, ranges = 0;
};

struct Status
{
	bool connecting = false, connected = false, lowId = false, wanted = false;
	std::string server, serverIp;
	u32 id = 0, users = 0, files = 0, publicIp = 0;
	u64 since = 0;
	bool kadOn = false, kadConnected = false, kadFirewalled = false, kadFwKnown = false;
	size_t kadContacts = 0, kadSearches = 0, kadIndexed = 0;
	u64 kadUsers = 0;
	std::string map;				// l'ouverture de port (UPnP, NAT-PMP)
	std::string userHash;
};

class Engine
{
public:
	// url -> le corps (faux : err) ; donnée par l'app (HTTPS), appelée dans un fil à part
	std::function<bool (const std::string &url, std::string &body, std::string &err)> fetch;
	std::function<bool (u32 &ip, u32 &gateway)> localNet;	// l'adresse de la machine et la passerelle (ordre eD2k)

	bool start (const std::string &dir);		// le dossier de l'app (réglages, server.met, téléchargements en cours)
	void stop ();
	const std::string &dir () const { return m_dir; }

	Prefs prefs ();
	void setPrefs (const Prefs &p);

	// le réseau
	void connect ();				// au meilleur serveur, et à Kad (selon les réglages)
	void connectTo (u32 ip, u16 port);
	void disconnect (bool ed2k = true, bool kad = true);
	void startKad ();
	void kadBootstrap (u32 ip, u16 port);
	Status status ();
	std::vector<Server> servers ();
	bool addServer (const std::string &host, u16 port, const std::string &name = "");	// host : une adresse ou un nom
	void removeServer (u32 ip, u16 port, bool all = false);
	void setServer (u32 ip, u16 port, int prio, bool fixed);
	int importServerMet (const std::vector<u8> &data);	// -> serveurs ajoutés, -1 : pas un server.met
	int importNodes (const std::vector<u8> &data);
	int importFilter (const std::vector<u8> &data);		// ipfilter.dat (ou .p2p, .zip, .gz) -> plages
	void downloadList (int what, const std::string &url);	// 0 server.met, 1 nodes.dat, 2 ipfilter : par fetch, puis import
	std::vector<KadContact> kadContacts ();
	std::string log (int which, u64 &version);	// 0 le journal de l'app, 1 les messages du serveur
	void clearLog (int which);

	// les recherches
	int search (const SearchParams &p);
	void searchMore (int id);
	void stopSearch (int id);
	void closeSearch (int id);
	std::vector<SearchRow> searches ();
	std::vector<SearchHit> hits (int id, u64 &version);

	// les téléchargements
	u32 download (const std::string &name, u64 size, const Hash &hash, int cat = 0, bool paused = false);
	bool addLink (const std::string &link, int cat, std::string &message);	// ed2k:// : fichier, serveur, liste
	std::vector<FileRow> files ();
	std::vector<SourceRow> sources (u32 file);
	std::vector<Comment> comments (u32 file);
	void askNotes (u32 file);			// cherche les commentaires dans Kad
	void pause (u32 file), resume (u32 file), stopFile (u32 file), cancel (u32 file);
	void setPrio (u32 file, int prio);
	void setCat (u32 file, int cat);
	void rename (u32 file, const std::string &name);
	void setPreview (u32 file, bool on);
	void findSources (u32 file);
	int clearDone (int cat);
	bool isCancelled (const Hash &h);

	// l'envoi et le partage
	std::vector<UploadRow> uploads (bool queue);
	std::vector<SharedRow> shared ();
	void rescan ();
	void setSharedPrio (const Hash &h, int prio);
	void setComment (const Hash &h, const std::string &text, int rating);
	bool unshare (const std::string &path);		// le fichier supprimé du disque sort du partage

	// les clients, les amis, les messages
	void addFriend (u64 peer);
	void addFriend (const Friend &f);
	void removeFriend (const Hash &h);
	void friendSlot (const Hash &h, bool on);
	std::vector<Friend> friends ();
	u64 friendPeer (const Hash &h);			// un client pour cet ami (0 : adresse inconnue)
	void sendMessage (u64 peer, const std::string &text);
	std::vector<ChatRow> chats ();
	void readChat (u64 peer);
	void closeChat (u64 peer);
	void askShared (u64 peer);			// sa liste de fichiers : une recherche ST_CLIENT

	Stats stats ();
	std::vector<Sample> history ();			// un point toutes les 3 s, 1200 au plus
	void resetStats ();
	std::atomic<u32> finished { 0 };		// fichiers terminés depuis le départ (l'interface prévient)
	std::string lastFinished ();

private:
	struct Impl;
	std::shared_ptr<Impl> m;
	std::string m_dir;
};

u64 nowMs ();					// (l'horloge du moteur)

// la traduction des messages du journal (donnée par l'app : ui_tr)
extern const char *(*translate) (const char *);

// ---- store.cpp : les fichiers du client ----------------------------------------------------------------------------------

bool readFile (const std::string &path, std::vector<u8> &out);
bool writeFile (const std::string &path, const void *p, size_t n);	// par un fichier voisin, puis rename
void makeDirs (const std::string &dir);
bool fileInfo (const std::string &path, u64 &size, u64 &mtime, bool &dir);
std::string safeName (std::string name);				// un nom de fichier que FAT accepte
std::vector<u8> unpackList (const std::vector<u8> &data);		// .zip ou .gz : le premier fichier ; sinon tel quel

bool parseServerMet (const std::vector<u8> &data, std::vector<Server> &out);
std::vector<u8> buildServerMet (const std::vector<Server> &v);

struct IpRange { u32 a, b; };						// (ordre de l'hôte)
std::vector<IpRange> parseFilter (const std::vector<u8> &data);

struct PartMeta								// <temp>/<NNN>.part.met (texte) ; lit aussi celui du prototype
{
	Hash hash {};
	std::string name;
	u64 size = 0, transferred = 0, up = 0, added = 0, lastRecv = 0, lastComplete = 0, corrupt = 0, gained = 0;
	std::vector<Hash> parts;
	Ranges gaps;
	std::vector<u8> verified;
	int state = FS_WAITING, prio = PR_AUTO, cat = 0;
	bool preview = false;
	std::vector<std::pair<u32, u16>> sources;
};
std::string partMetaText (const PartMeta &m);
bool parsePartMeta (const std::string &text, PartMeta &m);

struct KnownFile							// un fichier dont on a l'empreinte (known.txt)
{
	std::string path, name, comment;
	u64 size = 0, mtime = 0, up = 0;
	Hash hash {};
	std::vector<Hash> parts;
	u32 reqs = 0, accepts = 0;
	int prio = PR_AUTO, rating = 0;
};
std::string knownText (const std::vector<KnownFile> &v);
std::vector<KnownFile> parseKnown (const std::string &text);

std::string prefsText (const Prefs &p);
void parsePrefs (const std::string &text, Prefs &p);
std::string joinHashes (const std::vector<Hash> &v);
std::vector<Hash> splitHashes (const std::string &s);
std::string iniGet (const std::string &text, const char *key);

void rangeCut (Ranges &r, u64 a, u64 b);				// retire [a, b[
void rangeAdd (Ranges &r, u64 a, u64 b);
u64 rangeSum (const Ranges &r);

// ---- upnp.cpp : ouvrir les ports de la box -------------------------------------------------------------------------------

// ip, gateway : ordre eD2k ; -> ce qui a marché (« UPnP », « NAT-PMP »), "" sinon ; publicIp : si la box la donne
std::string mapPorts (u32 ip, u32 gateway, u16 tcp, u16 udp, u32 &publicIp, const std::atomic<bool> &quit);
void unmapPorts (u32 ip, u32 gateway, u16 tcp, u16 udp);

} // namespace edk
