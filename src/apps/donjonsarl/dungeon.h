// dungeon.h -- Donjon SARL : le donjon et tout ce qui s'y joue, sans image ni son (dungeon.cpp les règles, scenes.cpp la
// mise en scène). Les coordonnées sont en cases du donjon : la rangée du fond (z 0 à 6) va vers +x, les coulisses
// (z 6 à 13), la rangée de devant (z 13 à 19) revient vers -x ; à l'ouest la taverne et la boutique ; world.cpp pose le tout
// dans le monde du moteur.
#pragma once
#include <string>
#include <vector>
#include "defs.h"
#include "../korinville/vmath.h"

namespace kv {

// un corps : un personnage à l'écran, où il est et ce qu'il joue
struct Body {
	const char *model = "sk_minion"; int var = 0; float scale = 1;
	v2 p; float y = 0, ry = 0, want = 0;
	const char *clip = "idle", *then = "idle", *gait = "walk"; float ct = 0, dur = 0;	// dur > 0 : une seule fois, puis « then »
	const char *item[2] = { nullptr, nullptr }, *hat = nullptr;
	const char *emo = nullptr; float emoT = 0;
	std::vector<v2> way; float speed = 2.1f, delay = 0; v2 eye { -99, 0 };			// eye : ce qu'il regarde, arrivé
	bool hide = false;
	void play (const char *c, float d = 0, const char *t = "idle") { if (d <= 0 && clip == c) return; clip = c, ct = 0, dur = d, then = t; }
	void look (v2 q) { eye = q; if (way.empty ()) { float dx = q.x - p.x, dz = q.y - p.y; if (dx * dx + dz * dz > .01f) want = atan2f (dx, dz); } }
	void go (v2 q) { way.push_back (q); }
	void stop () { way.clear (); }
	bool moving () const { return !way.empty (); }
	void feel (const char *ic, float t = 1.8f) { emo = ic, emoT = t; }
	void step (float dt);
};

enum { AC_READY, AC_PLAY, AC_DOWN, AC_RISE };
struct Actor { Body b; v2 home; int st = AC_READY, fall = 0; float t = 0; bool bones = true; };
struct Fx { float v = 0, t = 0, s = 3; };			// un accessoire : sa position, où il va, sa vitesse
struct Room {
	int def = -1, level = 1, notch = 1;
	int64_t plays = 0; float avg = 0, by[NTYPES] = {};	// la note moyenne, et par type de héros (0 : jamais venu)
	// le moment
	int group = 0, u0 = 0; float t = -1, prompt = 0, promptAt = -1; int promptBy = -1; bool prompted = false, missed = false;
	std::vector<Actor> cast; Fx fx[6];
	const RoomDef &D () const { return ROOMS[def]; }
	void set (int i, float to, float speed = 3) { fx[i].t = to, fx[i].s = speed; }
};
enum { CH_BONES, CH_WAKE, CH_TRAP, CH_PUZZLE, CH_CHEST, CH_BOSS, CH_TIDY, CH_DIRT, CH_COIN };		// les deux derniers n'empêchent pas d'entrer
struct Chore { int id = 0, slot = 0, kind = 0, a = -1; v2 p; float age = 0; int who = 0, n = 0; bool must () const { return kind < CH_DIRT; } };

struct Track { float tension = 0; int last = 0, run = 0; unsigned fams = 0, rooms = 0; };		// ce qu'un groupe a déjà vécu
struct Hero {
	Body b; int type = 0, first = 0, person = -1; float courage = 3, purse = 1;
	float sum = 0, best = 0, last = 0, favS = -1, tight = 0; int n = 0, fav = -1, note = 0, why = WY_OK; bool out = false; Track k;
};
enum { G_ARRIVE, G_QUEUE, G_WALK, G_DOOR, G_SCENE, G_SHOP, G_LEAVE, G_GONE };
struct Step { int slot = 0; bool gap = false, cut = false; };	// gap : un couloir vide avant ; cut : on y arrive par le raccourci
struct Group {
	int id = 0, st = G_ARRIVE, at = 0, spot = -1; std::vector<Hero> h; std::vector<Step> path;
	float t = 0, wait = 0, doubt = 0, seen = 0, ticket = 0, delay = 0; int mess = 0, spy = 0, nchain = 0, ko = 0, hard = -1;
	bool grand = false, caught = false, angry = false; int special = 0;	// special : l'événement qui les amène
	int stars = 0;
	const Hero *lead () const { for (auto &q : h) if (!q.out) return &q; return nullptr; }
};
struct Place { int def = -1, level = 1; };
struct Worker {
	int trade = 0, level = 1, trait = 0, first = 0, var = 0, slot = -1; float xp = 0;
	Body b; int id = 0, chore = 0, st = 0; float t = 0;	// st : 0 libre, 1 y va, 2 à l'œuvre, 3 se sauve
	bool has (int k) const { return trait == k; }
};
struct Patient { Body b; float t = 0; int bed = 0; };
struct Shot { v2 a, b; float y0 = .5f, y1 = .5f, t = 0, dur = .4f; const char *model = "dart"; uint32_t col = 0; };	// ce qui vole ; sans modèle : une boule de couleur
struct QRun { int q = 0; int64_t base[3] = {}; };
struct Review { int day = 0, stars = 3, why = 0, k = 0, def = -1, type = 0, first = 0, person = -1; };
struct DaySum { int day = 0, groups = 0, heroes = 0, happy = 0, ko = 0, away = 0, beers = 0, gifts = 0, stars = 0, notes = 0; int64_t tickets = 0, tavern = 0, shop = 0, wages = 0, upkeep = 0, other = 0; float rep = 0; int64_t in () const { return tickets + tavern + shop; } int64_t net () const { return in () + other - wages - upkeep; } };

enum EvK { E_MONEY, E_XP, E_LEVEL, E_STAR, E_QUEST, E_NEWQUEST, E_MEDAL, E_CHORE, E_COMBO, E_FALL, E_HIT, E_SPELL, E_FIRE, E_TRAP, E_SCARE, E_CHEER, E_KO, E_CHAIN, E_PROMPT, E_PROMPTED, E_SEEN, E_CAUGHT, E_DIVERT, E_BUILT, E_NOTE, E_STARS, E_TICKET, E_BEER, E_GIFT, E_ENTER,
	E_EVENT, E_EVENTEND, E_BREAKER, E_TAP, E_CLOSE, E_NIGHT, E_MORNING, E_WEEK, E_SKILL, E_DILEMMA, E_COL, E_GRAND, E_NO, E_LAUGH, E_SMOKE, E_ROAR, E_COINS, E_TALK, E_PUZZLE, E_LOOT };
struct Ev { int k = 0; v2 p { -1, -1 }; int64_t n = 0; int a = 0; std::string s; };

struct Dungeon {
	std::string name = "Donjon SARL";
	int city = 0, bonus = 0;			// le lieu ; les départs déjà faits (chacun : + 15 % de recette)
	uint32_t seed = 1;
	int64_t money = 0, loan = 0, xp = 0; int level = 1, star = 1; float rep = 3;
	int day = 1; float t = 0; bool night = false, closing = false;
	int64_t stat[ST_COUNTERS] = {};
	int bestCombo = 0, bestNote = 0;
	int cols = 2; Room room[NSLOT]; std::vector<Room> store; Place place[NPLACE];
	int tavern = 0, shop = 0, stone = 0, price = 1; unsigned stones = 1;
	std::vector<Worker> staff, cand;
	uint8_t chain[NCHAINS] = {};			// découvert
	float buff[NBUFFS] = {};			// en jours ; négatif : à l'envers
	int dil = -1, dilDay = 0; unsigned dilSeen = 0;
	std::vector<QRun> quests; std::vector<uint8_t> questDone;
	int medal[NMEDALS] = {};
	int64_t weekG = 0, rivalG = 0, lastWeek[2] = {}; int weeks = 0;
	std::vector<Review> reviews;
	DaySum d; std::vector<DaySum> hist;
	int evNow = 0, evPlan = 0, breakers = 0, evA = 0; float evT = 0, evAt = 0; int64_t evGain = 0; int cool[NEVENTS] = {};
	bool finale = false;
	double played = 0;

	// le moment
	std::vector<Group> groups; std::vector<Chore> chores; std::vector<Patient> beds; std::vector<Shot> shots; std::vector<Ev> ev;
	Body monster; int monsterSlot = -1, monsterTaps = 0;
	int rev = 0;					// change avec le plan (world.cpp refait ses textures)
	float spawn = 0, divert = 0, divertT = 0; int nextId = 1, combo = 0, bus = 0; float comboT = 0; bool grandDone = false;
	std::string why;				// pourquoi un geste est refusé
	Rng r;

	void fresh (const std::string &nm, uint32_t sd, int cty = 0, int bon = 0);
	void tick (float dt);
	std::string save (); bool load (const std::string &s);

	// le plan
	static v2 loc (int slot, float u, float v) { float c = (float) (slot % NCOL) * 6; return slot < NCOL ? v2 { c + u, v } : v2 { c + 6 - u, 13 + v }; }
	static float turn (int slot, float ry) { return slot < NCOL ? ry : -ry; }		// un angle de la scène, dans le donjon
	static float tunnelX (int k) { return (float) k * 3 + 1.5f + (k & 1 ? -.15f : .15f); }
	bool owned (int slot) const { return slot >= 0 && slot < NSLOT && slot % NCOL < cols; }
	int slotAt (v2 p) const; static int placeAt (v2 p);
	std::vector<Step> course (float courage = 9) const;	// le parcours, dans l'ordre ; les craintifs prennent le raccourci
	int order (int slot) const;				// son rang parmi toutes les places
	bool near (int slot, int kind) const;		// un lieu des coulisses qui sert cette salle
	int count (int def) const, countPlace (int kind) const; int courseN () const; int famsN () const;
	bool busy (int slot) const { return slot >= 0 && slot < NSLOT && room[slot].group != 0; }
	int64_t costOf (int def) const; int64_t placeCost (int k) const, colCost () const, upCost (const Room &q) const, tavernCost () const, shopCost () const;
	bool install (int slot, int def, int from = -1); bool swap (int a, int b), stash (int slot), upgrade (int slot), sell (int stored); int64_t resale (const Room &q) const;
	bool setPlace (int k, int kind), clearPlace (int k), dig (), buyTavern (), buyShop (), setStone (int k);
	void dress (int slot), dressAll ();

	// le spectacle
	float fun (int def, int level, int notch, int type, float courage, Track &k, float extra, bool last) const;	// 0 à 100, et le groupe a vécu ça
	float extra (int slot) const;			// ce qu'apportent l'équipe et les lieux
	float valueOf (const Room &q) const { return q.D ().value * (1 + .30f * (float) (q.level - 1)) * (q.notch == 2 ? 1.08f : 1); }
	float ticket (const std::vector<Step> &p) const;
	int chainAt (const std::vector<Step> &p, size_t i) const;	// l'enchaînement qui se termine ici, ou -1
	int doable (int slot) const { int n = 0; for (auto &c : chores) n += c.slot == slot && c.must (); return n; }
	bool manned (int slot) const { for (auto &c : chores) if (c.slot == slot && c.must () && c.who) return true; return false; }	// un régisseur y est, ou y court : on patiente un peu plus
	int sweep (v2 p, float rad);			// la main du joueur passe là -> ce qu'elle a remis en place
	bool prompt (int slot);				// souffler
	bool diversion ();
	bool tapMonster (); void breaker (); bool payStrike (); int64_t strikeCost () const;

	// l'équipe
	bool hire (int c); void fire (int s); int staffMax () const, wage (const Worker &w) const; bool assign (int s, int slot); bool fits (const Worker &w, int slot) const;
	// ce qui se passe
	bool canLaunch (int e, std::string *why = nullptr) const; int64_t eventCost (int e) const; bool launch (int e);
	float interval () const;			// secondes entre deux groupes
	void answer (int c);
	// la progression
	int64_t value (const Goal &g, const QRun *q = nullptr, int k = 0) const;
	int goalsDone () const; int needLevel () const { static const int M[5] = { 1, 4, 2, 2, 2 }; return cap () - M[star - 1]; } bool starReady () const; void nextStar ();
	bool questReady (const QRun &q) const; void claim (int qi);
	int64_t need (int lv) const; int cap () const { return star * 6; }
	bool borrow (); int64_t borrowable () const;
	void nextDay (); void endDay ();
	float hour () const { return 9 + 12 * (t < DAYLEN ? t / DAYLEN : 1); }
	int weekday () const { return (day - 1) % 7; }
	int64_t goodDay () const;

	void say (int k, v2 p = { -1, -1 }, int64_t n = 0, int a = 0, const std::string &s = "") { if (ev.size () < 400) ev.push_back ({ k, p, n, a, s }); }
	void earn (int64_t n, v2 p, int why, bool show = false); void pay (int64_t n) { money -= n; }
	void addXp (int n, v2 p = { -1, -1 }, bool show = false);
	Group *group (int id); Worker *worker (int id);
private:
	void rebuild ();
	void spawnGroup (int special = 0, bool grand = false), stepGroup (Group &g, float dt), stepRoom (int slot, float dt), stepWorker (Worker &w, float dt), advance (Group &g), leaveRoom (Group &g), finish (Group &g), rate (Group &g), out (Group &g);
	void queue_ (), scene (int slot, Group &g, float a, float b), begin (int slot, Group &g), end (int slot, Group &g), knock (Group &g, int slot), topple (int slot, int k, v2 from);
	void add (int slot, int kind, v2 p, int a = -1); bool settle (int i, bool hand); void doubt (Group &g, float n, int why);
	void startEvent (int e), endEvent (), stepEvent (float dt); void quests_ (), medals_ (), candidates (); void home (Worker &w, bool now);
	bool idle_ = false;
};

extern Dungeon A;
extern const char *CHORE_ICON[9];

}
