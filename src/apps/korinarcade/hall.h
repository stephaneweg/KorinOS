// hall.h -- Korin Arcade : la salle et tout ce qui s'y passe, sans image ni son (hall.cpp). Les coordonnées sont en cases
// du bâtiment (GW x GH, l'entrée en bas) ; world.cpp les pose dans le monde du moteur.
#pragma once
#include <string>
#include <vector>
#include "defs.h"
#include "../korinville/vmath.h"

namespace kv {

struct Item {
	int def = -1, x = 0, z = 0, r = 0, skin = 0;
	int game = -1, rare = -1;		// un jeu du studio, une rareté
	int up = 0;				// améliorations : 1 écran, 2 son, 4 monnayeur
	float wear = 0, age = 0;		// usure (0 à 1), jours depuis la pose
	int64_t box = 0, earned = 0, today = 0;	// la caisse, le total, la journée
	int boxN = 0, plays = 0, playsToday = 0;
	int state = 0, taps = 0;		// 0 marche, 1 en panne, 2 déréglée (elle donne trop)
	bool off = false; float kwh = 0, net = 0;	// éteinte ; le courant du jour ; ce qu'elle a rapporté hier, tout compris
	// le moment
	std::vector<int> sit, line;		// les clients (id) assis et ceux qui attendent
	int corner = -1; bool reach = true; float hit = 0, busy = 0;
	const Def &D () const { return DEFS[def]; }
	int w () const { return r & 1 ? D ().d : D ().w; }
	int d () const { return r & 1 ? D ().w : D ().d; }
	v2 mid () const { return { x + w () * .5f, z + d () * .5f }; }
	bool machine () const { return def >= 0 && (D ().cat == K_ARCADE || D ().cat == K_HIDDEN); }
	bool shop () const { return def >= 0 && (D ().flags & (FL_FOOD | FL_DRINK)); }	// chariots et distributeurs
};
struct Place { int cx = 0, cz = 0; v2 p; float y = 0, ry = 0; int pose = 0; bool ok = false; };	// une place : la case d'où on y va, où l'on est

enum GState { GS_WALK, GS_WAIT, GS_PLAY, GS_ORDER, GS_EAT, GS_REST, GS_LOOK, GS_LEAVE, GS_GONE };
struct Guest {
	int id = 0, type = 0, first = 0, person = -1, variant = 0; const char *model = "";
	v2 p; float y = 0, ry = 0, speed = 1, lane = 0, phase = 0;
	std::vector<v2> path; size_t at = 0;
	int st = GS_WALK, next = GS_LOOK;	// ce qu'il fera arrivé
	int item = -1, seat = -1;
	float t = 0, money = 0, stay = 0, hunger = 0, mood = 70, wait = 0;
	int tickets = 0, plays = 0, spent = 0, fails = 0;
	int last[4] = { -1, -1, -1, -1 };
	int pose = PO_IDLE, food = -1, prize = -1; float walk = 0;
	const char *emo = nullptr; float emoT = 0;
	bool ate = false, inside = false;
};
struct Worker {
	int trade = 0, level = 1, trait = 0, first = 0, variant = 0; float xp = 0; const char *model = "host";
	v2 p { 12.5f, 20 }; float ry = 0, t = 0, phase = 0, walk = 0; std::vector<v2> path; size_t at = 0;
	int task = 0, item = -1, pose = PO_IDLE, spot = -1;	// task : 0 libre, 1 y va, 2 fait
	int trash = -1;
	bool has (int k) const { return trait == k; }
	int wage () const;
	float rate () const { return (.8f + .35f * (float) level) * (trait == 0 ? 1.2f : 1) * (trait == 4 ? 1.15f : 1); }
};
struct Trash { v2 p; int kind = 0; float a = 0; int id = 0; };

struct Game { std::string name; int genre = 0, theme = 0, touch = 0, diff = 1, score = 50, day = 0, copies = 0, sequel = 0, sold = 0; float bugs = 0, hype = 0; };
struct Project { bool on = false; std::string name; int genre = 0, theme = 0, touch = 0, diff = 1, sequel = 0, asked = 0, dil = -1; float prog = 0, days = 2, score = 0, bugs = .15f, hype = 0; int cost = 0; };
struct Lot { int kind = 0, def = -1, rare = -1, n = 0, bid = 0, value = 0, limit = 0; int state = 0; };	// kind : 0 borne usée, 1 rareté, 2 caisse de pièces ; state : 0 en vente, 1 à vous, 2 perdu, 3 votre offre tient
struct Resto { int def = -1, rare = -1; float prog = 0; };
struct QRun { int q = 0; int64_t base[3] = {}; };
struct DaySum { int day = 0, guests = 0, happy = 0, plays = 0, dishes = 0, prizes = 0, away = 0; int64_t games = 0, snack = 0, lots = 0, wages = 0, power = 0, other = 0, rent = 0; float rep = 0, kwh = 0, peak = 0; int waste = 0; int64_t net () const { return games + snack + other - lots - wages - power - rent; } int64_t in () const { return games + snack; } };

// la réserve, les livraisons, les factures (econ.cpp)
struct Batch { int g = 0, n = 0, until = 0; };	// until : le dernier jour où l'on peut le vendre
struct Order { int sup = 0, day = 0; float at = 0; int n[NGOODS] = {}; int units () const { int k = 0; for (int q : n) k += q; return k; } };	// n : des unités
struct Bill { int day = 0; int64_t a[NBL] = {}; bool late = false; int64_t total () const { int64_t k = 0; for (int64_t q : a) k += q; return k; } int limit () const { return day + 5; } };
enum { V_COURIER, V_ELEC, V_POST };
struct Visitor { int kind = 0, phase = 0, trips = 0, good = -1, pose = PO_WALK, variant = 0; v2 p; float ry = 0, t = 0; std::vector<v2> path; size_t at = 0; int load[NGOODS] = {}; };
struct Van { float x = -99; int st = 0, sup = 0; };	// 0 absente, 1 arrive, 2 garée, 3 repart

enum EvK { E_MONEY, E_XP, E_LEVEL, E_STAR, E_QUEST, E_NEWQUEST, E_MEDAL, E_BROKEN, E_FIXED, E_TAP, E_PLACED, E_SOLD, E_CLEANED, E_SERVED, E_COMBO, E_JACKPOT, E_PRIZE, E_EVENT, E_EVENTEND, E_CORNER, E_GAME, E_DILEMMA, E_RESTORED,
	E_PARTS, E_CLOSE, E_NIGHT, E_MORNING, E_ROOM, E_NO, E_HAPPY, E_PLAY, E_BUG, E_BREAKER, E_WEEK, E_LEVELSTAFF, E_TOAST, E_COIN,
	E_TRIP, E_GRID, E_BILL, E_PAID, E_LATE, E_DELIVERED, E_OUT, E_TELL, E_OVER, E_WASTE };
struct Ev { int k = 0; v2 p { -1, -1 }; int64_t n = 0; int a = 0; std::string s; };

struct Corner { int fam = 0, n = 0; v2 p; };

struct Hall {
	std::string name = "Korin Arcade";
	int city = 0, bonus = 0;			// la ville ; les départs déjà faits (chacun : + 15 % de recette)
	uint32_t seed = 1;
	int64_t money = 0, loan = 0; int parts = 0, level = 1, star = 1; int64_t xp = 0; float rep = 3;
	int day = 1; float t = 0; bool night = false, closing = false;
	int64_t stat[ST_COUNTERS] = {};
	int bestCombo = 0;
	int rooms = 1, floorS[NROOMS] = {}, wallS[NROOMS] = {};
	std::vector<Item> items, stock;
	int price[3] = { 1, 1, 1 };
	int menu[6] = { 0, 1, 2, -1, -1, -1 };
	int shelf[12] = { 0, 1, 2, -1, -1, -1, -1, -1, -1, -1, -1, -1 };
	std::vector<Worker> staff, cand;
	std::vector<Game> games; uint8_t known[NGENRES][NTHEMES] = {};
	Project proj;
	std::vector<Lot> lots; std::vector<Resto> resto;
	std::vector<QRun> quests; std::vector<uint8_t> questDone;
	int medal[NMEDALS] = {};
	int64_t weekG = 0, rivalG = 0, lastWeek[2] = {}; int weeks = 0;
	DaySum d; std::vector<DaySum> hist;
	int evNow = 0, evFam = 0, evItem = -1, evPlan = 0, breakers = 0; float evT = 0, evAt = 0; int64_t evGain = 0; int cool[NEVENTS] = {};
	bool finale = false, spoken = false;		// (la fin a été montrée ; l'habitué du jour est passé)
	int bestDay = 0; int64_t bestMoney = 0;
	double played = 0;
	// la gestion (econ.cpp)
	bool assist = false, autoPay = true, autoOrder = true, old = false;	// assist : Gilda s'occupe de tout ; old : une partie d'avant la refonte
	int cover = 2, autoSup = 0, hold[NGOODS];			// jours d'avance, fournisseur, et par article : - 1 selon les ventes, sinon des caisses
	std::vector<Batch> pantry; std::vector<Order> orders; std::vector<Bill> bills;
	int64_t due[NBL] = {}, lastBill = 0; int billsN = 0, trust = 0;	// trust : semaines sans retard
	float sold[NGOODS] = {}; int soldDay[NGOODS] = {}; uint32_t seen = 0, told = 0; int promo = -1;
	int grid = 0, gridNext = -1, gridDay = 0, led = 0, gadgets = 0, solar = 0, contracts = 0;
	float loadH[12] = {}, loadY[12] = {}, battery = 0, energy = 0;	// energy : le prix du courant du jour

	// le moment
	std::vector<Guest> guests; std::vector<Trash> trash; std::vector<Ev> ev; std::vector<Corner> corners;
	int cell[GH][GW], wallc[GH][GW]; float charm[GH][GW], loud[GH][GW]; uint8_t crowd[GH + 1][GW];
	int rev = 0;					// change avec le plan (world.cpp refait ses textures)
	float kva = 0, sun = 0, heat = 0, loadT = 0, slowT = 0, tripT = 0, alertBad = 0, restless = 0; bool trip = false, over = false; int cargo[NGOODS] = {}, posted = 0; uint32_t outSaid = 0;
	std::vector<Visitor> visitors; Van van;
	float spawn = 0; int nextId = 1, trashId = 1, combo = 0; float comboT = 0;
	std::string why;				// pourquoi un geste est refusé
	Rng r;

	void fresh (const std::string &nm, uint32_t sd, int cty = 0, int bon = 0, bool help = false);
	void tick (float dt);
	std::string save (); bool load (const std::string &s);

	// le plan
	static int roomAt (int x, int z);
	bool open (int room) const { return rooms >> room & 1; }
	bool owned (int x, int z) const { int q = roomAt (x, z); return q >= 0 && open (q); }
	bool walk (int x, int z, bool staffer = false) const;	// une case où l'on marche
	int edge (int x, int z, int dir) const;			// ce qui sépare la case de sa voisine : 0 rien, 1 mur, 2 porte, 3 vitrine, 4 entrée ; dir : 0 +z 1 +x 2 -z 3 -x
	bool pass (int x, int z, int dir, bool staffer) const;
	void rebuild ();
	std::vector<Place> places (const Item &i) const;
	Place behind (const Item &i, int k) const;		// la place du cuisinier, du créateur…
	int autoRot (int def, int x, int z, int rot) const;
	bool canPlace (int def, int x, int z, int rot, int self = -1);
	int place (int def, int x, int z, int rot, int skin = 0, int fromStock = -1);
	bool move (int i, int x, int z, int rot);
	void remove (int i);
	int64_t resale (const Item &i) const;
	void sell (int i), store (int i);
	int recycleParts (const Item &i) const;
	void recycle (int i);
	int64_t costOf (int def) const;
	bool buyRoom (int k); bool roomReady (int k, std::string *why = nullptr) const; int64_t roomCost (int k) const;
	static int zone (int room) { return ROOMS[room].staff || room == R_EAST ? room : R_HALL; }	// (la section jeu n'a qu'un sol et qu'un mur ; l'aile est, celle du snack, peut avoir les siens)
	void style (bool wall, int room, int s) { for (int i = 0; i < NROOMS; i++) if (zone (i) == zone (room)) (wall ? wallS : floorS)[i] = s; }
	bool setFloor (int room, int s), setWall (int room, int s); int64_t styleCost (int room, bool wall, int s) const;

	// les machines
	std::string itemName (const Item &i) const;
	float fun (const Item &i) const; int priceOf (const Item &i) const; float novelty (const Item &i) const;
	int boxCap () const { return 26; }
	int64_t collect (int i, bool byHand);
	bool tap (int i);					// une tape sur une machine en panne
	bool upgrade (int i, int slot); int upCost (const Item &i, int slot, int64_t &coins) const;
	bool debug (int i, bool fix);
	bool cleanAt (v2 p, float rad, bool byHand);
	int serve (int i);					// un coup de main au comptoir -> clients servis
	bool snackOk () const; int count (const char *id) const; int countFam (int f, bool ok = false) const; int menuN () const, shelfN () const, shelfMax () const;
	bool dishOk (int k) const; bool dishReady (int k) const { return dishOk (k) && have (k) > 0; } int readyN () const { int n = 0; for (int k : menu) n += k >= 0 && dishReady (k); return n; }
	int capacity () const;

	// l'équipe
	bool hire (int c); void fire (int s); int staffMax () const; int places (int trade) const;
	// le studio
	int64_t projCost (int sequelOf = -1) const; bool startGame (int g, int t, int touch, int diff, int sequelOf); void answer (int c);
	std::string gameName (int g, int t, int touch, uint32_t k) const;
	int64_t copyCost (int g) const; bool copy (int g); int64_t licence (int g) const; bool sellLicence (int g);
	float devRate () const;
	// le marché
	void market (); bool bid (int l); void settle (int l); int64_t bidOf (int l) const; bool polish (int i);	// polish : un coup de main à l'établi
	// ce qui se passe
	bool canLaunch (int e, std::string *why = nullptr) const; int64_t eventCost (int e) const; bool launch (int e); void breaker ();
	float arrivals () const;				// clients par seconde
	// l'électricité
	float cap () const { return GRIDS[grid].kva; } float draw () const, lightKva (int room) const, sunKva () const, tariff () const; float standby () const;
	bool dark () const { return trip || evNow == EV_POWER; } int shed (); void setOff (int i, bool off); int offN () const;
	bool askGrid (); int64_t ledCost (int room) const, solarCost () const { return 2000 + 700 * solar; } bool buyLed (int room), buySolar (), buyGadget (int g); static int64_t gadgetCost (int g) { return g == GR_ECO ? 2500 : 6000; } static int gadgetStar (int g) { return g == GR_ECO ? 3 : 4; }
	bool toggleContract (int c);
	// la réserve
	int have (int g) const, incoming (int g) const, storeMax () const, stored () const, lastDay (int g) const; bool active (int g) const; static int goodOfItem (const Item &i);
	int64_t cratePrice (int g, int sup) const; bool order (const int *crates, int sup, bool ask = true); bool supplierOk (int s, std::string *why = nullptr) const; int targetOf (int g) const; int64_t autoBuy (); int take (int g);
	bool credit () const { return trust >= 3 && !overdue (); } const Worker *manager () const { for (auto &w : staff) if (w.trade == T_MANAGER) return &w; return nullptr; }
	// les factures
	int64_t rentWeek () const, owed () const, maintenance () const; bool overdue () const { for (auto &b : bills) if (day > b.limit ()) return true; return false; } bool strike () const { for (auto &b : bills) if (day > b.day + 7) return true; return false; }
	bool payBill (int i); void tell (int k) { if (!(told >> k & 1)) told |= 1u << k, say (E_TELL, { -1, -1 }, 0, k); }
	int64_t netOf (const Item &i, bool yesterday = false) const;	// ce qu'elle rapporte vraiment
	int64_t dayNeed () const;		// ce qu'une journée ajoute à la facture
	// la progression
	int64_t value (const Goal &g, const QRun *q = nullptr, int k = 0) const;
	int goalsDone () const; bool starReady () const; void nextStar ();
	bool questReady (const QRun &q) const; void claim (int qi);
	int64_t need (int lv) const; int maxLevel () const { return star * 6; }
	bool borrow (); int64_t borrowable () const;
	void nextDay (); void endDay ();
	float hour () const { return 10 + 12 * (t < DAYLEN ? t / DAYLEN : 1); }
	int weekday () const { return (day - 1) % 7; }
	float beauty () const;

	void say (int k, v2 p = { -1, -1 }, int64_t n = 0, int a = 0, const std::string &s = "") { if (ev.size () < 400) ev.push_back ({ k, p, n, a, s }); }
	void earn (int64_t n, v2 p, int why); void pay (int64_t n) { money -= n; }
	void addXp (int n, v2 p = { -1, -1 }, bool show = false);
	Guest *guest (int id);
	bool route (v2 from, int cx, int cz, bool staffer, std::vector<v2> &out);
private:
	void spawnGuest (int type, float delay = 0, int person = -1, bool fast = false);
	void stepGuest (Guest &g, float dt), decide (Guest &g), leave (Guest &g), release (Guest &g), endPlay (Guest &g), sitDown (Guest &g), wantFood (Guest &g), wantPrize (Guest &g);
	bool goSeat (Guest &g, int item, int seat, int then); bool wander (Guest &g, int next);
	void stepWorker (Worker &w, float dt);
	bool follow (v2 &p, float &ry, std::vector<v2> &path, size_t &at, float v, float dt, float lane);
	void serveOne (Item &it, Guest &g, float rate);
	void startEvent (int e), endEvent (), stepEvent (float dt), release (Project &p);
	void quests_ (), medals_ (), candidates (); void emote (Guest &g, const char *ic) { g.emo = ic, g.emoT = 1.8f; }
	void breakDown (int i);
	bool powered (const Item &i) const { return !i.off && (!dark () || i.D ().fam == FLIP); }
	void econTick (float dt), econNight (), econMorning (), cut (int i), stepPower (float dt), stepVisitors (float dt), deliver (Visitor &v), addStock (int g, int n, int more), migrate (), applyGrid (), newGoods (), makeBill (), picket (Worker &w, float dt);
	uint32_t pathStamp = 0;
};

extern Hall A;

}
