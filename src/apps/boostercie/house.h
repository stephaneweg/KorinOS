// house.h -- Booster & Cie : le complexe et tout ce qui s'y passe, sans image ni son (house.cpp). Les coordonnées sont en
// cases du bâtiment (GW x GH, l'entrée en bas) ; world.cpp les pose dans le monde du moteur.
#pragma once
#include <string>
#include <vector>
#include "defs.h"
#include "../korinville/vmath.h"

namespace kv {

struct Item {
	int def = -1, x = 0, z = 0, r = 0;
	int ext = -1, n = 0;			// un rayon : l'extension présentée, ce qu'il reste
	int pin = -1;				// l'extension que le joueur y veut ; -1 : l'équipe choisit
	int in = 0, out = 0; float prog = 0;	// une machine : la pile qui attend, la pile faite, le cycle (0 à 1)
	int up = 0;				// améliorations : trois bits
	float wear = 0, age = 0;
	int64_t box = 0, earned = 0, today = 0; int boxN = 0, uses = 0, usesToday = 0;
	int state = 0, taps = 0;		// 0 marche, 1 en panne
	// le moment
	std::vector<int> sit, line; bool reach = true; float hit = 0, busy = 0; int staffed = 0;
	const Def &D () const { return DEFS[def < 0 ? 0 : def]; }
	int w () const { return r & 1 ? D ().d : D ().w; }
	int d () const { return r & 1 ? D ().w : D ().d; }
	v2 mid () const { return { x + w () * .5f, z + d () * .5f }; }
	bool shelf () const { return def >= 0 && D ().fam >= P_BOOST && D ().fam <= P_GOODS; }
	bool table () const { return def >= 0 && D ().fam == F_PLAY; }
	bool snack () const { return def >= 0 && D ().fam == F_SNACK; }
	bool mach () const { return def >= 0 && D ().fam >= M_PRESS; }
	bool till () const { return def >= 0 && D ().seat == S_COUNTER; }
	int cap () const { return D ().cap * (shelf () && (up & 2) ? 3 : 2) / 2; }
};
struct Place { int cx = 0, cz = 0; v2 p; float y = 0, ry = 0; int pose = 0; bool ok = false; };	// une place : la case d'où on y va, où l'on est

enum GState { GS_WALK, GS_WAIT, GS_BROWSE, GS_PAY, GS_PLAY, GS_SNACK, GS_EAT, GS_REST, GS_LOOK, GS_WATCH, GS_QUEUE, GS_GONE };
enum { SH_NONE, SH_WEIGH, SH_SCALP, SH_CAUGHT };
struct Guest {
	int id = 0, type = 0, first = 0, reg = -1, person = -1, variant = 0; const char *model = "";
	v2 p; float y = 0, ry = 0, speed = 1, lane = 0, phase = 0;
	std::vector<v2> path; size_t at = 0;
	int st = GS_WALK, next = GS_LOOK;	// ce qu'il fera arrivé
	int item = -1, seat = -1;
	float t = 0, money = 0, stay = 0, hunger = 0, mood = 70, wait = 0;
	int basket = 0, cost = 0, basketN = 0, got = 0, bought = 0, ext = -1;	// le panier : à payer, prix d'achat, boosters ; rayons déjà vus (bits)
	int plays = 0, spent = 0, fails = 0, shady = 0, tries = 0;
	int last[3] = { -1, -1, -1 };
	int pose = PO_IDLE; const char *hand = nullptr; int handV = 0; float walk = 0;
	const char *emo = nullptr; float emoT = 0;
	bool inside = false, final = false, keen = false;	// keen : une partie au magasin lui a donné envie
};
struct Worker {
	int trade = 0, level = 1, trait = 0, first = 0, variant = 0; float xp = 0; const char *model = "host";
	v2 p { DOOR + .6f, 19 }; float ry = 0, t = 0, phase = 0, walk = 0; std::vector<v2> path; size_t at = 0;
	int task = 0, item = -1, to = -1, pose = PO_IDLE, spot = -1, job = 0;	// task : 0 libre, 1 y va, 2 fait ; job : ce qu'il fait (selon le métier)
	int trash = -1, load = 0, ext = -1;	// ce qu'il porte
	std::string name;			// (les trois amis du début)
	bool has (int k) const { return trait == k; }
	int wage () const;
	float rate () const { return (.8f + .35f * (float) level) * (trait == 0 ? 1.2f : 1); }
};
struct Trash { v2 p; int kind = 0; float a = 0; int id = 0; };

struct Card { std::string name; int noun = 0, state = C_NEW; float str = 0, fame = 0; };
struct Ext {
	std::string name; int theme = 0, intent = 0, touch = 0, size = 1, paper = 0, part = 0, day = 0, score = 50; bool out = false, dead = false;
	float fun = 0, art = 0, bal = 0, hype = 0, buzz = 0;	// buzz : ce que les histoires ajoutent, et qui passe
	int stock = 0, sold = 0, printed = 0; int64_t earned = 0;
	std::vector<Card> cards; std::vector<std::string> log;
};
enum Phase { PH_NONE, PH_DEV, PH_READY };
struct Project { int phase = PH_NONE, asked = 0, dil = -1, found = 0, more = 0, gen = 0, trend = 0, parent = -1; float prog = 0, days = 2; int cost = 0; Ext e; };
struct Job { int ext = -1, qty = 0, begun = 0, done = 0, kind = 0; int64_t pay = 0; bool mis = false; };	// kind : 0 sortie, 1 retirage, 2 travail pour quelqu'un d'autre
struct Order { int kind = 0, client = 0, n = 0, due = 0, state = 0; int64_t pay = 0; };	// kind : 0 des cartons de boosters, 1 un travail d'impression ; state : 0 proposée, 1 acceptée
struct News { int story = -1, ext = -1, card = -1; };
struct Reg { int visits = 0, wins = 0; bool here = false; };
struct QRun { int q = 0; int64_t base[3] = {}; };
struct DaySum { int day = 0, guests = 0, happy = 0, boost = 0, games = 0, snacks = 0, away = 0, sales = 0, miss = 0; int64_t shop = 0, play = 0, trade = 0, goods = 0, paper = 0, wages = 0, power = 0, other = 0; float rep = 0; int64_t in () const { return shop + play + trade; } int64_t net () const { return in () + other - goods - paper - wages - power; } };

enum EvK { E_MONEY, E_XP, E_LEVEL, E_STAR, E_QUEST, E_NEWQUEST, E_MEDAL, E_BROKEN, E_FIXED, E_TAP, E_PLACED, E_SOLD, E_CLEANED, E_SERVED, E_COMBO, E_EVENT, E_EVENTEND, E_FIND, E_DILEMMA, E_READY, E_OUT, E_REFILL, E_PUSH, E_JOBDONE,
	E_IDEAS, E_CLOSE, E_NIGHT, E_MORNING, E_ROOM, E_NO, E_HAPPY, E_PLAY, E_WEEK, E_LEVELSTAFF, E_TOAST, E_TRUCK, E_NEWS, E_REG, E_SHADY, E_CAUGHT, E_CULT, E_ORDER, E_FINAL, E_OPENPACK };
struct Ev { int k = 0; v2 p { -1, -1 }; int64_t n = 0; int a = 0; std::string s; };

constexpr int DOCKX = GW - 1, DOCKZ = 10;	// le quai : la case de l'imprimerie qui donne sur la cour

struct House {
	std::string name = "Booster & Cie";
	int line = 0, bonus = 0;			// la gamme ; les départs déjà faits (chacun : + 15 % de recette)
	uint32_t seed = 1;
	int64_t money = 0, loan = 0; int ideas = 0, level = 1, star = 1; int64_t xp = 0; float rep = 3;
	int day = 1; float t = 0; bool night = false, closing = false;
	int64_t stat[ST_COUNTERS] = {};
	int bestCombo = 0;
	int rooms = 1 | 2 | 4, floorS[NZONES] = {}, wallS[NZONES] = {};
	std::vector<Item> items, stock;
	int price[3] = { 1, 1, 1 };			// boosters, le reste du magasin, tables et buvette
	std::vector<Worker> staff, cand;
	std::vector<Ext> exts; uint8_t known[NTHEMES][NINTENTS] = {};
	Project proj; std::vector<Job> jobs; std::vector<Order> orders;
	int trend = 0;					// le thème à la mode cette semaine
	News news; int storyDay[64] = {};
	Reg regs[NREGS];
	std::vector<QRun> quests; std::vector<uint8_t> questDone;
	int medal[NMEDALS] = {};
	int64_t weekG = 0, rivalG = 0, lastWeek[2] = {}; int weeks = 0;
	DaySum d; std::vector<DaySum> hist;
	int evNow = 0, evPlan = 0, evPhase = 0, evExt = -1; float evT = 0, evAt = 0; int64_t evGain = 0; int cool[NEVENTS] = {}; int fin[2] = { 0, 0 };
	int fmt_ = 1; std::string evWin;					// la formule du tournoi : amical, classique, gros lots
	bool finale = false, spoken = false;
	int bestDay = 0, bestBoost = 0; int64_t bestMoney = 0;
	int rush = 0;					// ceux qui attendront devant la porte
	double played = 0;

	// le moment
	std::vector<Guest> guests; std::vector<Trash> trash; std::vector<Ev> ev;
	int cell[GH][GW], wallc[GH][GW]; float charm[GH][GW], loud[GH][GW]; uint8_t crowd[GH + 1][GW];
	int rev = 0;					// change avec le plan (world.cpp refait ses textures)
	float spawn = 0, truck = -1; int nextId = 1, trashId = 1, combo = 0; float comboT = 0, shadyT = 60;
	std::string why;				// pourquoi un geste est refusé
	Rng r;

	void fresh (const std::string &nm, uint32_t sd, int lin = 0, int bon = 0);
	void tick (float dt);
	std::string save (); bool load (const std::string &s);

	// le plan
	static int roomAt (int x, int z);
	bool shopTable (const Item &q) const { return q.table () && zoneAt (q.x, q.z) == Z_SHOP; }	// une petite table au milieu des rayons
	static int zoneAt (int x, int z) { int q = roomAt (x, z); return q < 0 ? -1 : ROOMS[q].zone; }
	bool open (int room) const { return rooms >> room & 1; }
	bool owned (int x, int z) const { int q = roomAt (x, z); return q >= 0 && open (q); }
	bool walk (int x, int z, bool staffer = false) const;	// une case où l'on marche
	int edge (int x, int z, int dir) const;			// ce qui sépare la case de sa voisine : 0 rien, 1 mur, 2 porte de service, 3 vitrine, 4 entrée, 5 quai ; dir : 0 +z 1 +x 2 -z 3 -x
	bool pass (int x, int z, int dir, bool staffer) const;
	void rebuild ();
	std::vector<Place> places (const Item &i) const;
	Place behind (const Item &i, int k) const;		// la place du vendeur, du concepteur, de l'imprimeur
	int autoRot (int def, int x, int z, int rot) const;
	bool canPlace (int def, int x, int z, int rot, int self = -1);
	int place (int def, int x, int z, int rot, int fromStock = -1);
	bool move (int i, int x, int z, int rot);
	void remove (int i);
	int64_t resale (const Item &i) const;
	void sell (int i), store (int i);
	int64_t costOf (int def) const;
	bool buyRoom (int k); bool roomReady (int k, std::string *why = nullptr) const; int64_t roomCost (int k) const;
	bool setStyle (int zone, bool wall, int s); int64_t styleCost (int zone, bool wall, int s) const;

	// les rayons, les tables, les machines
	std::string itemName (const Item &i) const { return tr (i.D ().name); }
	float fun (const Item &i) const; int priceOf (const Item &i) const; int boxCap () const { return 26; }
	int64_t collect (int i, bool byHand);
	bool refill (int i, bool byHand, int most = 1 << 30); bool canRefill (const Item &i) const; int pickExt (const Item &i) const; void setPin (int i, int e);
	bool push (int i, bool byHand);				// faire avancer la pile d'une machine à la suivante
	int nextMach (int i, bool near = false) const;		// où va sa pile : un objet, -2 les palettes, -1 nulle part
	bool tap (int i);
	bool upgrade (int i, int slot); int upCost (const Item &i, int slot, int64_t &coins) const;
	bool cleanAt (v2 p, float rad, bool byHand);
	int serve (int i);					// un coup de main à la caisse -> clients servis
	bool catch_ (int guest, bool byHand);			// raisonner un peseur ou un scalpeur
	int count (const char *id) const, countFam (int f) const, tables () const, shelves () const;
	int capacity () const; int palletMax () const, palletN () const;

	// l'équipe
	bool hire (int c); void fire (int s); int staffMax () const; int places (int trade) const; std::string who (const Worker &w) const { return w.name.empty () ? FIRST[w.first] : w.name; }
	int team (int trade, int *best = nullptr) const;
	// les extensions
	int64_t projCost (int size, int touch) const; float devRate () const;
	std::string extName (int theme, uint32_t k) const;
	bool startExt (int theme, int intent, int touch, int size, int parent, const std::string &nm); void answer (int c);
	int weakest () const;					// ce qui pèche dans la maquette : 0 plaisir, 1 dessins, 2 équilibre
	bool polish (); int64_t polishCost () const; void drop ();
	int runQty (int k) const; int64_t runCost (int qty, int paper) const; bool print (int k, int paper);	// k : 0 prudent, 1 normal, 2 énorme
	bool reprint (int e, int k); int extJob (int e) const;
	float interest (const Ext &e) const; int latest () const; float dayDemand () const; float heat () const;	// heat : ce que valent les cartes à l'unité
	bool genius (); int geniusCost () const { return 4 + 3 * proj.gen; } int64_t boosterPrice (int e) const;
	// les commandes
	bool accept (int o), ship (int o); bool canShip (const Order &o) const; void offers ();
	// les histoires
	void pickNews (); void tell (int c); Card *newsCard () { return news.ext >= 0 && (size_t) news.ext < exts.size () && news.card >= 0 && (size_t) news.card < exts[(size_t) news.ext].cards.size () ? &exts[(size_t) news.ext].cards[(size_t) news.card] : nullptr; }
	// ce qui se passe
	bool canLaunch (int e, std::string *why = nullptr) const; int64_t eventCost (int e) const; bool launch (int e);
	float arrivals () const;				// clients par seconde
	// la progression
	int64_t value (const Goal &g, const QRun *q = nullptr, int k = 0) const;
	int goalsDone () const; bool starReady () const; void nextStar (); int starLevel () const { return cap () - (star == 1 ? 2 : 3); }
	bool questReady (const QRun &q) const; void claim (int qi);
	int64_t need (int lv) const; int cap () const { return star * 6; }
	bool borrow (); int64_t borrowable () const;
	void nextDay (); void endDay ();
	float hour () const { return 10 + 12 * (t < DAYLEN ? t / DAYLEN : 1); }
	int weekday () const { return (day - 1) % 7; }
	float beauty () const;

	void say (int k, v2 p = { -1, -1 }, int64_t n = 0, int a = 0, const std::string &s = "") { if (ev.size () < 400) ev.push_back ({ k, p, n, a, s }); }
	void addXp (int n, v2 p = { -1, -1 }, bool show = false);
	Guest *guest (int id);
	bool route (v2 from, int cx, int cz, bool staffer, std::vector<v2> &out);
private:
	void spawnGuest (int type, float delay = 0, int person = -1, bool inside = false, int shady = 0, int reg = -1);
	void stepGuest (Guest &g, float dt), decide (Guest &g), leave (Guest &g), free_ (Guest &g), sitDown (Guest &g), endBrowse (Guest &g), checkout (Item &i, Guest &g), wantFood (Guest &g), stand (Guest &g, const Place &p);
	bool goSeat (Guest &g, int item, int seat, int then); bool wander (Guest &g, int next); bool toTill (Guest &g); bool goWatch (Guest &g, int item);
	void stepWorker (Worker &w, float dt); void idle (Worker &w, bool staffer);
	bool follow (v2 &p, float &ry, std::vector<v2> &path, size_t &at, float v, float dt, float lane);
	void stepMach (int i, float dt), stored (int n), stepProj (float dt), release (int e);
	void queue (int n), misprint (int e);
	void startEvent (int e), endEvent (), stepEvent (float dt); void startFinal ();
	void quests_ (), medals_ (), candidates (); void emote (Guest &g, const char *ic) { g.emo = ic, g.emoT = 1.8f; }
	void breakDown (int i); void starters ();
	v2 linePos (const Item &q, int k) const;
	void sellTo (Item &q, Guest &g), collectFrom (Worker &w);
	bool sendTo (Worker &w, int item, bool behindIt);
	uint32_t pathStamp = 0;
};

extern House A;

std::string findLine (int k, const std::string &by, const std::string &card);	// une trouvaille de l'atelier, avec ses noms
}
