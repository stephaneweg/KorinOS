// trade.cpp -- Booster & Cie : les extensions, l'impression, les commandes, les histoires des cartes, les événements, la
// progression, le temps qui passe et la sauvegarde (house.h). Portable, comme house.cpp.
#include "house_in.h"
#include <stdlib.h>
#include <type_traits>

namespace kv {

// --- les extensions ---------------------------------------------------------------------------------------------------

static float ageOf (const House &h, const Ext &e) { return (float) (h.day - e.day) + h.t / DAYLEN; }
int House::latest () const { int b = -1; for (size_t i = 0; i < exts.size (); i++) if (exts[i].out && (b < 0 || exts[i].day >= exts[(size_t) b].day)) b = (int) i; return b; }
float House::interest (const Ext &e) const	// l'envie : la nouveauté d'abord, la qualité ensuite
{
	float a = ageOf (*this, e), s = (float) e.score / 100;
	float v = (.25f + 1.35f * powf (s, 1.25f)) * (1 + .9f * e.hype * expf (-a / 1.3f)) * (.16f + .84f * expf (-a / (3.5f + 8 * s))) + e.buzz;
	return clampf (v * (e.theme == trend ? 1.15f : 1), .04f, 3);
}
float House::heat () const	// ce que valent les cartes à l'unité : la renommée des cinq plus belles
{
	float b[5] = {};
	for (auto &e : exts) if (e.out) for (auto &c : e.cards) { float f = c.fame + (c.state == C_LEGEND ? .8f : c.state == C_CULT ? .5f : c.state == C_MISPRINT ? .7f : 0); for (float &x : b) if (f > x) std::swap (f, x); }
	float s = 0; for (float x : b) s += x;
	return clampf (.65f + .22f * s, .6f, 2.6f);
}
float House::dayDemand () const
{
	float n = 0, w = 0;
	for (size_t i = hist.size () > 4 ? hist.size () - 4 : 0; i < hist.size (); i++) n += (float) std::max (hist[i].boost + hist[i].miss, hist[i].guests * 6 / 10), w++;
	return std::max (34.0f, w ? n / w : 0);
}
int64_t House::boosterPrice (int e) const { return (int64_t) (4 * LINES[line].money * (1 + .15f * (float) bonus) * PAPERS[exts[(size_t) e].paper].price + .5f); }

int64_t House::projCost (int s, int touch) const { static const float K[3] = { .7f, 1, 1.6f }; return (int64_t) ((50 + 100 * powf ((float) star, 2.6f) + 30 * powf ((float) star, 1.6f) * (float) std::min<int> ((int) exts.size (), 14)) * K[s] * (1 + TOUCHES[touch].cost) * LINES[line].build) / 5 * 5; }
float House::devRate () const
{
	float v = 0; int n = 0;
	for (auto &w : staff) if (w.trade == T_CONCEPT || w.trade == T_ARTIST) v += w.rate () * (n++ ? .55f : 1);
	return v * (count ("coffee") ? 1.12f : 1);
}
std::string House::extName (int t, uint32_t k) const { return tr (THEMES[t].title[k % 4]); }
bool House::startExt (int theme, int intent, int touch, int size, int parent, const std::string &nm)
{
	if (proj.phase != PH_NONE) return why = tr ("Une extension est déjà sur les bureaux."), say (E_NO), false;
	if (!team (T_CONCEPT)) return why = tr ("Il faut un concepteur à son bureau."), say (E_NO), false;
	int64_t c = projCost (size, touch);
	if (money < c) return why = tr ("Pas assez d'argent."), say (E_NO), false;
	money -= c, d.other -= c;
	proj = Project ();
	static const float D[3] = { .8f, 1.25f, 1.9f };
	proj.phase = PH_DEV, proj.cost = (int) c, proj.days = D[size], proj.parent = parent;
	Ext &e = proj.e;
	e.theme = theme, e.intent = intent, e.touch = touch, e.size = size, e.name = nm.empty () ? extName (theme, r.next ()) : nm;
	// ce que l'équipe sait faire, ce que l'atelier lui apporte
	int C = 0, I = 0, nc = team (T_CONCEPT, &C), na = team (T_ARTIST, &I);
	bool inv = false; for (auto &w : staff) inv |= (w.trade == T_CONCEPT || w.trade == T_ARTIST) && w.has (6);
	const TouchDef &T = TOUCHES[touch];
	float all = .05f * (float) (MATCH[theme][intent] - 1) + .022f * (float) T.with[intent] + (inv ? .03f : 0) + (count ("library") ? .03f : 0) + .015f * (float) size + (theme == trend ? .03f : 0);
	bool again = false; for (auto &o : exts) again |= o.theme == theme && parent < 0 && day - o.day < 12;
	if (again) all -= .09f;
	e.fun = .24f + .06f * (float) C + .018f * (float) std::min (nc - 1, 3) + (count ("ideas") ? .05f : 0) + T.fun * .6f + all;
	e.art = .17f + .075f * (float) I + .018f * (float) std::min (na, 4) + (count ("lightbox") ? .06f : 0) + T.art * .6f + all;
	e.bal = .25f + .055f * (float) C + .015f * (float) std::min (nc - 1, 3) + (count ("testtab") ? .06f : 0) + T.bal * .6f + all;
	e.hype = .12f + T.hype + .06f * (float) size;
	if (parent >= 0) {
		Ext &o = exts[(size_t) parent];
		e.part = o.part + 1; float k = (float) (o.score - 55) / 100;
		e.hype += .10f + std::max (0.0f, k), e.fun += k * .12f, e.art += k * .12f, e.bal += k * .08f;
		if (e.part > 2) e.fun -= .04f * (float) (e.part - 2), e.hype -= .06f * (float) (e.part - 2);	// (la cinquième suite lasse)
	}
	return true;
}
void House::answer (int c)
{
	if (proj.phase != PH_DEV || proj.dil < 0) return;
	const Choice &k = DILEMMAS[proj.dil].c[c];
	int64_t n = (int64_t) proj.cost * k.cost / 100;
	money -= n, d.other -= n;
	proj.prog *= proj.days, proj.days = std::max (.4f, proj.days + k.days * .6f), proj.prog = std::min (.99f, proj.prog / proj.days);
	Ext &e = proj.e; e.fun += k.fun * r.f (.6f, 1), e.art += k.art * r.f (.6f, 1), e.bal += k.bal * r.f (.6f, 1), e.hype += k.hype;
	e.log.push_back (tr (k.result)), proj.dil = -1;
}
bool House::genius ()
{
	if (proj.phase != PH_DEV) return false;
	if (ideas < geniusCost ()) return why = tr ("Il manque des idées : quêtes, concours et extensions oubliées en donnent."), say (E_NO), false;
	ideas -= geniusCost (), proj.gen++;
	int w = weakest (); (w == 0 ? proj.e.fun : w == 1 ? proj.e.art : proj.e.bal) += .07f;
	proj.prog = std::min (.99f, proj.prog + .15f), proj.e.hype += .02f, stat[ST_UPGRADES]++;
	return true;
}
int House::weakest () const
{
	const Ext &e = proj.e; const float *w = INTENTS[e.intent].w; float g[3] = { (1 - e.fun) * w[0], (1 - e.art) * w[1], (1 - e.bal) * w[2] };
	return g[0] >= g[1] && g[0] >= g[2] ? 0 : g[1] >= g[2] ? 1 : 2;
}
int64_t House::polishCost () const { return proj.cost * (3 + proj.more) / 10; }
bool House::polish ()
{
	if (proj.phase != PH_READY) return false;
	if (money < polishCost ()) return why = tr ("Pas assez d'argent."), say (E_NO), false;
	int64_t c = polishCost (); money -= c, d.other -= c;
	int w = weakest (); float k = .11f / (1 + .55f * (float) proj.more);
	(w == 0 ? proj.e.fun : w == 1 ? proj.e.art : proj.e.bal) += k;
	proj.e.hype += proj.more == 0 ? .05f : -.08f;	// l'attente monte, puis lasse
	proj.more++, proj.phase = PH_DEV, proj.prog = 1 - .45f / proj.days, proj.asked = 9, proj.found = 99;
	proj.e.log.push_back (tr ("L'équipe a repris la maquette.")); return true;
}
void House::drop ()
{
	if (proj.phase != PH_READY) return;
	int n = 4 + 2 * proj.e.size + star; ideas += n, stat[ST_DROPPED]++, proj = Project ();
	say (E_IDEAS, { -1, -1 }, n);
}
static Card makeCard (House &h, const Ext &e, float str)
{
	Card c; int n = 0;
	do c.noun = h.r.i (NNOUNS), n++; while (n < 20 && std::any_of (e.cards.begin (), e.cards.end (), [&] (const Card &o) { return o.noun == c.noun; }));
	c.name = form (tr (SUFFIX[h.r.i (NSUFFIX)]), tr (THEMES[e.theme].noun[c.noun])), c.str = clampf (.45f + str * .5f + h.r.f (-.2f, .2f), 0, 1), c.fame = .15f;
	return c;
}
// (« %1$s » et « %2$s » : posés à la main, le printf de Korin ne connaît pas les arguments numérotés)
std::string findLine (int k, const std::string &by, const std::string &card)
{
	std::string o; int n = 0;
	for (const char *f = tr (FINDS[k].text); *f;) {
		if (f[0] == '%' && f[1] == 's') o += n++ ? card : by, f += 2;
		else if (f[0] == '%' && (f[1] == '1' || f[1] == '2') && f[2] == '$' && f[3] == 's') o += f[1] == '1' ? by : card, f += 4;
		else o += *f++;
	}
	return o;
}
// les phrases qu'une 1.0.0 a gardées sans leurs noms (« $s ») : la carte d'abord, puis la personne
static void mend (Ext &e)
{
	size_t m = 0;
	for (auto &s : e.log) {
		size_t p = s.find ("$s");
		if (p != std::string::npos) {
			s.replace (p, 2, m < e.cards.size () ? e.cards[m].name : e.name), m++;
			if ((p = s.find ("$s")) != std::string::npos) s.replace (p, 2, "Nadia");
		} else if (m < e.cards.size () && s.find (e.cards[m].name) != std::string::npos) m++;
	}
}
void House::stepProj (float dt)
{
	if (proj.phase != PH_DEV || proj.dil >= 0) return;
	proj.prog += dt / DAYLEN * std::max (.25f, devRate ()) / 1.35f / proj.days;
	Ext &e = proj.e;
	static const int F[3] = { 3, 4, 6 };
	int nf = F[e.size];
	if (proj.found < nf && proj.prog > ((float) proj.found + .6f) / ((float) nf + .6f)) {	// une trouvaille
		int k = 0; bool art = team (T_ARTIST); static int last[3] = { -1, -1, -1 };
		do k = r.i (NFINDS); while (k == last[0] || k == last[1] || k == last[2] || (FINDS[k].trade == T_ARTIST && !art && r.i (3)));
		last[2] = last[1], last[1] = last[0], last[0] = k;
		const FindDef &f = FINDS[k]; Card c = makeCard (*this, e, f.str);
		std::string by = "Nadia"; int n = 0; for (auto &w : staff) if (w.trade == f.trade && r.i (++n) == 0) by = who (w);
		e.fun += f.fun * .35f, e.art += f.art * .35f, e.bal += f.bal * .35f, e.hype += f.hype * .6f, c.fame += f.hype + r.f (0, .15f);
		e.cards.push_back (c), proj.found++;
		std::string s = findLine (k, by, c.name);
		e.log.push_back (s), say (E_FIND, { -1, -1 }, (int64_t) e.cards.size () - 1, k, s);
	}
	int nd = e.size ? 2 : 1;
	if (proj.asked < nd && proj.prog > (proj.asked ? .74f : .38f)) { static int last[4] = { -1, -1, -1, -1 }; int k; do k = r.i (NDILEMMAS); while (k == last[0] || k == last[1] || k == last[2] || k == last[3]); for (int i = 3; i > 0; i--) last[i] = last[i - 1]; last[0] = k, proj.dil = k, proj.asked++, say (E_DILEMMA, { -1, -1 }, k); return; }
	if (proj.prog >= 1) { while ((int) e.cards.size () < 3) e.cards.push_back (makeCard (*this, e, 0)); proj.phase = PH_READY, proj.prog = 1, say (E_READY); }
}

int House::runQty (int k) const { static const float K[3] = { 3.5f, 7, 14 }; float q = dayDemand () * K[k] * (proj.phase == PH_READY ? .85f + .5f * proj.e.hype : 1); int s = q < 1000 ? 20 : q < 10000 ? 100 : 500; return std::max (s, (int) (q / (float) s + .5f) * s); }
int64_t House::runCost (int q, int paper) const { static const float B[3] = { 1.08f, 1, .88f }; (void) B; return (int64_t) ((float) q * PAPERS[paper].cost * LINES[line].build * (count ("paper") ? .9f : 1) * (q > 5000 ? .88f : 1) + .5f); }
bool House::print (int k, int paper)
{
	if (proj.phase != PH_READY) return false;
	if (PAPERS[paper].level > level) return why = tr ("Pas encore : montez de niveau."), say (E_NO), false;
	if (jobs.size () > 12) return why = tr ("Le carnet de la presse est plein."), say (E_NO), false;
	int q = runQty (k); int64_t c = runCost (q, paper);
	if (money < c) return why = tr ("Pas assez d'argent."), say (E_NO), false;
	money -= c, d.paper += c;
	Ext e = proj.e;
	e.paper = paper, e.art += PAPERS[paper].art;
	const float *w = INTENTS[e.intent].w;
	float s = clampf (e.fun, 0, 1) * w[0] + clampf (e.art, 0, 1) * w[1] + clampf (e.bal, 0, 1) * w[2];
	e.score = std::clamp ((int) (100 * s + r.f (-3, 3)), 8, 100), e.hype = clampf (e.hype, 0, 1.2f);
	proj = Project ();
	exts.push_back (e);
	Job j; j.ext = (int) exts.size () - 1, j.qty = q, j.mis = r.f () < .16f && exts.size () > 3;
	size_t at = 0; while (at < jobs.size () && (jobs[at].kind == 0 || jobs[at].begun > 0)) at++;
	jobs.insert (jobs.begin () + (long) at, j);
	return true;
}
int House::extJob (int e) const { int n = 0; for (auto &j : jobs) if (j.ext == e && j.kind < 2) n += j.qty - j.done; return n; }
bool House::reprint (int e, int k)
{
	if (e < 0 || (size_t) e >= exts.size () || !exts[(size_t) e].out) return false;
	int q = runQty (k); int64_t c = runCost (q, exts[(size_t) e].paper);
	if (money < c) return why = tr ("Pas assez d'argent."), say (E_NO), false;
	if (jobs.size () > 7) return why = tr ("Le carnet de la presse est plein."), say (E_NO), false;
	money -= c, d.paper += c;
	Job j; j.ext = e, j.qty = q, j.kind = 1, j.mis = r.f () < .10f; jobs.push_back (j);
	return true;
}
void House::stored (int n)	// des boosters emballés arrivent sur les palettes
{
	for (size_t i = 0; i < jobs.size () && n > 0; i++) {
		Job &j = jobs[i];
		int k = std::min (n, j.qty - j.done); if (k <= 0) continue;
		j.done += k, n -= k, stat[ST_PRINTED] += k;
		if (j.kind < 2) exts[(size_t) j.ext].stock += k, exts[(size_t) j.ext].printed += k;
		if (j.kind == 0 && !exts[(size_t) j.ext].out && (j.done >= j.qty * 35 / 100 || palletN () >= palletMax () * 9 / 10)) release (j.ext);
		if (j.done >= j.qty) {
			Job o = j; jobs.erase (jobs.begin () + (long) i), i--;
			if (o.kind == 2) money += o.pay, d.trade += o.pay, stat[ST_EARNED] += o.pay, stat[ST_ORDERS]++, addXp (12 + level * 2);
			else if (o.mis) misprint (o.ext);
			say (E_JOBDONE, { -1, -1 }, o.pay, o.kind), quests_ (), medals_ ();
		}
	}
}
void House::release (int i)	// la sortie : la foule, et la note
{
	Ext &e = exts[(size_t) i];
	e.out = true, e.day = day;
	bool first = !known[e.theme][e.intent];
	known[e.theme][e.intent] = (uint8_t) (MATCH[e.theme][e.intent] + 1);
	stat[ST_EXTS]++, stat[ST_HITS] += e.score >= 80;
	for (auto &c : e.cards) c.fame = clampf (c.fame + (float) (e.score - 50) * .006f + r.f (-.05f, .15f), .02f, 1);
	addXp (24 + e.score / 2 + level * 6 + (first ? 12 : 0));
	rep = clampf (rep + (float) (e.score - 48) * .0022f, .5f, 5);
	int n = std::clamp ((int) ((float) capacity () * .35f * (.4f + e.hype) * (.6f + (float) e.score / 120)), 4, 46);
	if (closing || night || t > DAYLEN - 50) rush = n; else for (int k = 0; k < n; k++) spawnGuest (k % 3 ? r.i (star > 1 ? 5 : 3) : G_CREA, (float) k * .5f);
	if (level >= 6 && e.hype > .35f) spawnGuest (star > 2 ? G_SPEC : G_PRO, 0, -1, false, SH_SCALP);
	for (Item &q : items) if (q.shelf () && q.D ().fam == P_BOOST && q.ext != i && q.pin < 0 && q.n * 3 < q.cap ()) { if (q.ext >= 0) exts[(size_t) q.ext].stock += q.n; q.n = 0, q.ext = -1; }	// (le présentoir se libère pour la nouveauté)
	say (E_OUT, { -1, -1 }, e.score, i);
	quests_ (), medals_ ();
}
void House::queue (int n)	// ceux qui attendent devant la porte, à l'ouverture
{
	for (int k = 0; k < n && guests.size () < 190; k++) {
		size_t was = guests.size (); spawnGuest (k % 4 == 3 && star > 1 ? G_COLLECTOR : r.i (3));
		if (guests.size () == was) return;
		Guest &g = guests.back (); g.p = { DOOR + 2.4f + (float) k * .62f, GH + .95f + .12f * (float) (k & 1) };
		if (g.p.x > GW + 9) g.p = { DOOR - .6f - (float) (k - 28) * .62f, GH + 1.0f };
		g.path.clear (), g.st = GS_QUEUE, g.t = 1.2f + (float) k * .55f, g.ry = -PI / 2;
	}
}

// --- les commandes des autres magasins --------------------------------------------------------------------------------

void House::offers ()
{
	for (size_t i = 0; i < orders.size ();) {
		Order &o = orders[i];
		if (o.state == 1 && day > o.due) { rep = std::max (.5f, rep - .05f), say (E_ORDER, { -1, -1 }, 0, o.client, tr ("Commande en retard : le client a acheté ailleurs.")); orders.erase (orders.begin () + (long) i); continue; }
		if (o.state == 0 && day > o.due) { orders.erase (orders.begin () + (long) i); continue; }
		i++;
	}
	if (level < 4) return;
	int prop = 0; for (auto &o : orders) prop += o.state == 0;
	static const float M[5] = { 0, 1, 1.6f, 2.6f, 3.4f };
	while (prop < (star < 2 ? 1 : 3) && r.f () < .75f) {
		Order o; o.kind = level < 8 || r.i (3) == 0, o.client = r.i (NCLIENTS);
		float dd = dayDemand ();
		if (o.kind) {	// du travail pour la presse : des affiches, des cartes de visite
			int cap = 0; for (auto &q : items) if (q.def >= 0 && q.D ().fam == M_PRESS) cap += (int) ((float) q.D ().cap * DAYLEN / q.D ().dur);
			o.n = std::max (40, (int) ((float) cap * r.f (.25f, .8f)) / 20 * 20), o.pay = (int64_t) ((float) o.n * r.f (.55f, .80f) * LINES[line].money) + 30;
		} else o.n = std::max (40, (int) (dd * M[star - 1 + (star == 1)] * r.f (.5f, 1.4f)) / 20 * 20), o.pay = (int64_t) ((float) o.n * 4 * r.f (.62f, .85f) * LINES[line].money * (1 + .1f * (float) bonus));
		o.due = day + 2 + r.i (3), orders.push_back (o), prop++;
	}
}
bool House::accept (int k)
{
	Order &o = orders[(size_t) k]; int n = 0; for (auto &q : orders) n += q.state == 1;
	if (o.kind) {
		if (jobs.size () > 6) return why = tr ("Le carnet de la presse est plein."), say (E_NO), false;
		Job j; j.qty = o.n, j.kind = 2, j.pay = o.pay; jobs.push_back (j), orders.erase (orders.begin () + k); return true;
	}
	if (n >= 3) return why = tr ("Trois commandes à la fois, pas plus."), say (E_NO), false;
	o.state = 1, o.due += 2; return true;
}
bool House::canShip (const Order &o) const { int n = 0; for (auto &e : exts) if (e.out) n += e.stock; return n >= o.n; }
bool House::ship (int k)
{
	Order o = orders[(size_t) k];
	if (!canShip (o)) return why = tr ("Pas assez de cartons sur les palettes."), say (E_NO), false;
	if (truck >= 0) return why = tr ("Le camion est en route. Un instant."), say (E_NO), false;
	int n = o.n; int la = latest ();
	for (int pass = 0; pass < 2; pass++) for (size_t i = 0; i < exts.size () && n; i++) if (exts[i].out && ((int) i != la || pass)) { int q = std::min (n, exts[i].stock); exts[i].stock -= q, exts[i].sold += q, exts[i].earned += o.pay * q / std::max (1, o.n), n -= q; }	// (les invendus d'abord)
	orders.erase (orders.begin () + k);
	money += o.pay, d.trade += o.pay, stat[ST_EARNED] += o.pay, stat[ST_ORDERS]++, stat[ST_BOOST] += o.n, weekG += o.n, rep = std::min (5.0f, rep + .01f), truck = 0;
	addXp (14 + level * 3), say (E_TRUCK, { DOCKX + .5f, DOCKZ + 0.f }, o.pay, o.client), quests_ (), medals_ ();
	return true;
}

// --- la vie des cartes ------------------------------------------------------------------------------------------------

void House::misprint (int e)
{
	if (news.story >= 0) return;
	std::vector<int> v; for (int i = 0; i < NSTORIES; i++) if (STORIES[i].when == N_MISPRINT && STORIES[i].star <= star && (!storyDay[i] || day - storyDay[i] > 12)) v.push_back (i);
	if (v.empty () || exts[(size_t) e].cards.empty ()) return;
	news.story = v[(size_t) r.i ((int) v.size ())], news.ext = e, news.card = r.i ((int) exts[(size_t) e].cards.size ()), storyDay[news.story] = day;
	say (E_NEWS, { -1, -1 }, 0, news.story);
}
void House::pickNews ()
{
	if (news.story >= 0) return;
	struct K { int s, e, c; float w; }; std::vector<K> v; float sum = 0;
	for (int i = 0; i < NSTORIES && i < 64; i++) {
		const Story &S = STORIES[i];
		if (S.star > star || S.when == N_MISPRINT || (storyDay[i] && day - storyDay[i] < 26)) continue;
		if (S.when == N_ANY) { v.push_back ({ i, -1, -1, .35f }); continue; }
		for (size_t e = 0; e < exts.size (); e++) if (exts[e].out) {
			const Ext &x = exts[e]; int a = day - x.day; bool any = false;
			for (size_t c = 0; c < x.cards.size (); c++) {
				const Card &k = x.cards[c]; bool fresh = k.state == C_NEW || k.state == C_PLAYED, ok = false;
				switch (S.when) {
				case N_STRONG: ok = fresh && k.str > .66f && a >= 1 && a < 12; break;
				case N_LOVED: ok = fresh && k.fame > .48f && a >= 1 && a < 14; break;
				case N_FLOP: ok = k.state == C_NEW && k.fame < .26f && a >= 2 && a < 12; break;
				case N_OLD: ok = a >= 20 && k.fame > .35f && k.state != C_LEGEND; break;
				case N_SHORT: ok = !any && a < 7 && x.stock == 0 && interest (x) > .5f; break;
				case N_UNSOLD: ok = !any && a > 5 && (float) x.stock > dayDemand () * 4; break;
				case N_NEW: ok = !any && a <= 2; break;
				case N_BANNED: ok = k.state == C_BANNED && a > 3; break;
				case N_CULT: ok = k.state == C_CULT && a > 4; break;
				default: break;
				}
				if (ok) v.push_back ({ i, (int) e, (int) c, S.when == N_NEW || S.when == N_UNSOLD ? .6f : 1 }), any = true;
			}
		}
	}
	for (auto &k : v) sum += k.w;
	if (v.empty ()) return;
	float x = r.f () * sum; size_t b = 0; while (b + 1 < v.size () && (x -= v[b].w) > 0) b++;
	news.story = v[b].s, news.ext = v[b].e, news.card = v[b].c, storyDay[news.story] = day;
	say (E_NEWS, { -1, -1 }, 0, news.story);
}
void House::tell (int c)
{
	if (news.story < 0) return;
	const Answer &a = STORIES[news.story].a[c]; Card *k = newsCard ();
	int64_t in = hist.empty () ? 150 : std::max<int64_t> (150, hist.back ().in ()), n = in * a.money / 100;
	money += n, d.other += n, ideas += a.ideas, rep = clampf (rep + a.rep, .5f, 5);
	if (k) {
		Ext &e = exts[(size_t) news.ext]; e.buzz = clampf (e.buzz + a.buzz, -.4f, .6f), k->fame = clampf (k->fame + a.fame, 0, 1.2f);
		if (a.state >= 0) { bool was = k->state == C_CULT || k->state == C_LEGEND, now = a.state == C_CULT || a.state == C_LEGEND; if (now && !was) stat[ST_CULTS]++, say (E_CULT, { -1, -1 }, 0, news.ext, k->name); if (a.state == C_MISPRINT && k->state != C_MISPRINT) stat[ST_MISPRINTS]++; k->state = a.state; }
		if (e.log.size () < 40) e.log.push_back (form (tr ("Jour %d. « %s » : %s"), day, k->name.c_str (), tr (a.result)));
	}
	stat[ST_STORIES]++, addXp (8 + level), news = News ();
	quests_ (), medals_ ();
}

// --- ce qui se passe --------------------------------------------------------------------------------------------------

int64_t House::eventCost (int e) const { static const float K[3] = { .7f, 1, 1.8f }; int64_t in = hist.empty () ? 300 : hist.back ().in (); return (int64_t) ((float) std::max<int64_t> (150, in) * (float) EVENTS[e].cost / 100 * (EVENTS[e].match ? K[fmt_] : 1)); }
bool House::canLaunch (int e, std::string *y) const
{
	const EventDef &q = EVENTS[e];
	auto no = [&] (const char *s, int n = 0) { if (y) *y = form (tr (s), n); return false; };
	if (level < q.level) return no ("À partir du niveau %d.", q.level);
	if (star < q.star) return no ("À partir de %d étoiles.", q.star);
	if (night || closing || t > DAYLEN - q.dur) return no ("Trop tard pour aujourd'hui.");
	if (evNow) return no ("Un événement à la fois.");
	if (cool[e] > day) return cool[e] - day == 1 ? no ("De nouveau possible demain.") : no ("De nouveau possible dans %d jours.", cool[e] - day);
	int seats = 0; for (auto &i : items) if (i.table () && i.reach && !shopTable (i)) seats += (int) i.sit.size ();
	if (e == EV_TOURNEY && seats < 4) return no ("Il faut quatre places de jeu.");
	if (e == EV_THEME && seats < 8) return no ("Il faut huit places de jeu.");
	if (e == EV_PREVIEW) { int l = latest (); if (l < 0 || day - exts[(size_t) l].day > 2) return no ("Il faut une extension sortie depuis deux jours au plus."); }
	if (e == EV_SIGN && !team (T_ARTIST)) return no ("Il faut un illustrateur dans l'équipe.");
	if (e == EV_CHAMP && (!open (R_ARENA) || !count ("film"))) return no ("Il faut l'arène et une table filmée.");
	if (money < eventCost (e)) return no ("Pas assez d'argent.");
	return true;
}
bool House::launch (int e)
{
	if (!canLaunch (e, &why)) return say (E_NO), false;
	int64_t c = eventCost (e); money -= c, d.other -= c, cool[e] = day + (e == EV_CHAMP ? 7 : e == EV_TOURNEY ? 2 : 4), stat[ST_EVENTS]++;
	startEvent (e), quests_ (), medals_ ();
	return true;
}
void House::startEvent (int e)
{
	evNow = e, evT = EVENTS[e].dur, evGain = 0, evPhase = 0, evExt = latest (), fin[0] = fin[1] = 0, evWin.clear ();
	auto crowd_ = [&] (int n, int a, int b) { for (int i = 0; i < n; i++) spawnGuest (i % 3 ? a : b, 1 + (float) i * .5f); };
	switch (e) {
	case EV_TOURNEY: crowd_ (8 + 2 * star, G_PRO, G_CREA); break;
	case EV_THEME: crowd_ (14 + 2 * star, G_PRO, G_CREA); break;
	case EV_CHAMP: crowd_ (34, G_PRO, G_CREA); break;
	case EV_PREVIEW: crowd_ (6 + 3 * star, star > 1 ? G_COLLECTOR : G_NEW, G_CREA); break;
	case EV_SIGN: crowd_ (6 + 3 * star, G_COLLECTOR, G_CREA); break;
	case EV_DRAW: crowd_ (12, G_NEW, G_PARENT); break;
	case EV_OPEN: crowd_ (14, G_PARENT, G_NEW); break;
	case EV_BUS: crowd_ (20, G_PARENT, G_NEW); break;
	case EV_SCHOOL: crowd_ (14, G_NEW, G_CREA); break;
	case EV_CRITIC: spawnGuest (G_COLLECTOR); break;
	case EV_FAMOUS: spawnGuest (star > 1 ? G_COLLECTOR : G_CREA), guests.back ().money *= 12; break;
	case EV_JAM: for (size_t i = 0; i < items.size (); i++) if (items[i].mach () && items[i].state == 0) breakDown ((int) i); break;
	default: break;
	}
	say (E_EVENT, { -1, -1 }, 0, e);
}
void House::startFinal ()
{
	int tb = -1; for (size_t i = 0; i < items.size (); i++) if (items[i].table () && items[i].reach && !shopTable (items[i]) && items[i].sit.size () >= 2 && (tb < 0 || (items[i].D ().flags & FL_WATCH) > (items[(size_t) tb].D ().flags & FL_WATCH) || (!(items[(size_t) tb].D ().flags & FL_WATCH) && items[i].D ().fun > items[(size_t) tb].D ().fun))) tb = (int) i;
	if (tb < 0) return;
	std::vector<std::pair<float, int>> v;
	for (Guest &g : guests) if (g.inside && !g.basket && !g.shady && g.st != GS_PAY && (g.type == G_PRO || g.type == G_CREA || g.type == G_NEW)) v.push_back ({ r.f () + (g.type == G_PRO ? .3f : 0) + (g.reg >= 0 ? .5f : 0) + (g.item == tb ? .4f : 0), g.id });
	std::sort (v.rbegin (), v.rend ());
	if (v.size () < 2) return;
	auto pl = places (items[(size_t) tb]);
	for (int &s : items[(size_t) tb].sit) if (Guest *g = guest (s)) { size_t k = (size_t) (&s - items[(size_t) tb].sit.data ()); g->path.clear (); if (g->st == GS_WALK) free_ (*g), g->st = GS_LOOK; else stand (*g, pl[k]); g->t = .5f; }
	int n = 0;
	for (auto &q : v) { Guest *g = guest (q.second); if (!g) continue; if (g->st != GS_WALK && g->item >= 0) { auto p = places (items[(size_t) g->item]); if ((size_t) g->seat < p.size () && g->st != GS_WATCH) stand (*g, p[(size_t) g->seat]); } if (goSeat (*g, tb, n, GS_PLAY)) { g->final = true, g->stay = std::max (g->stay, evT + 20), fin[n] = g->id; if (++n == 2) break; } }
	if (n == 2 && (items[(size_t) tb].D ().flags & FL_WATCH)) stat[ST_FINALS]++;
	say (E_FINAL, items[(size_t) tb].mid (), 0, tb);
	if (n == 2) for (Guest &g : guests) if (g.inside && !g.final && !g.shady && (g.st == GS_LOOK || g.st == GS_REST) && !g.basket && r.f () < .7f) goWatch (g, tb);
}
void House::endEvent ()
{
	int e = evNow; std::string b = tr ("C'était une belle affluence.");
	int64_t n = evGain; int l = evExt;
	evNow = 0;
	if (EVENTS[e].match) {
		Guest *a = guest (fin[0]), *c = guest (fin[1]), *w = !a ? c : !c ? a : r.f () < .5f + (a->reg >= 0 ? .1f : 0) ? a : c;
		std::string who = w ? w->reg >= 0 ? REGS[w->reg].name : FIRST[w->first] : FIRST[r.i (NFIRST)];
		if (w) { w->pose = PO_CHEER, w->mood = 98, emote (*w, "trophy"), w->hand = "bigcup"; if (w->reg >= 0) regs[w->reg].wins++; }
		for (Guest &g : guests) if (g.st == GS_WATCH) g.mood += 5, g.pose = PO_CHEER, g.wait = 2, g.t = std::min (g.t, 3.0f);
		for (int f : fin) if (Guest *g = guest (f)) { if (g->st == GS_PLAY) g->t = std::min (g->t, .3f); g->final = false; }
		if (l >= 0 && !exts[(size_t) l].cards.empty ()) {
			Ext &x = exts[(size_t) l]; Card &k = x.cards[(size_t) r.i ((int) x.cards.size ())];
			k.fame = clampf (k.fame + .12f, 0, 1.2f), k.str = clampf (k.str + .06f, 0, 1), x.buzz += .06f; if (k.state == C_NEW || k.state == C_FLOP) k.state = C_PLAYED;
			b = form (tr ("%s l'emporte, grâce à « %s » !"), who.c_str (), k.name.c_str ());
			if (x.log.size () < 40) x.log.push_back (form (tr ("Jour %d. %s gagne le tournoi avec « %s »."), day, who.c_str (), k.name.c_str ()));
		} else b = form (tr ("%s l'emporte sous les applaudissements !"), who.c_str ());
		evWin = who, rep = std::min (5.0f, rep + (e == EV_CHAMP ? .12f : .03f + .01f * (float) fmt_)), addXp (18 + level * 6);
		if (e == EV_CHAMP) stat[ST_CHAMPS]++, ideas += 10;
	} else switch (e) {
	case EV_CRITIC: n = 0; if (rep > 3.4f && trash.size () < 6) rep = std::min (5.0f, rep + .14f), b = tr ("« Une adresse à retenir. » Il est reparti avec deux boosters."); else rep = std::max (.5f, rep - .05f), b = tr ("« Du potentiel. » C'est dit poliment."); break;
	case EV_JAM: { int k = 0; for (auto &q : items) k += q.def >= 0 && q.state == 1; n = 0, b = tr (k ? "Il reste du papier un peu partout." : "Débourrage général. L'équipe applaudit."); if (!k) addXp (10 + level * 2); break; }
	case EV_DRAW: ideas += 3 + star, b = form (tr ("Quarante dessins, dont onze dragons. L'atelier y trouve %d idées."), 3 + star); addXp (12 + level * 4); break;
	case EV_FAMOUS: ideas += 2, rep = std::min (5.0f, rep + .05f), b = tr ("La vedette est repartie. Elle a oublié ses lunettes et tenu sa langue."); break;
	case EV_SIGN: case EV_PREVIEW: if (l >= 0) exts[(size_t) l].buzz += .12f; addXp (14 + level * 5), rep = std::min (5.0f, rep + .03f); break;
	default: if (EVENTS[e].launched) rep = std::min (5.0f, rep + .05f), addXp (15 + level * 5); break;
	}
	say (E_EVENTEND, { -1, -1 }, n, e, b);
	fin[0] = fin[1] = 0, evPhase = 0, quests_ ();
}
void House::stepEvent (float dt)
{
	if (evNow) {
		evT -= dt;
		if (EVENTS[evNow].match) { float T = EVENTS[evNow].dur; if (evPhase == 0 && evT < T * .52f) evPhase = 1; else if (evPhase == 1 && evT < T * .33f) evPhase = 2, startFinal (); }
		if (evNow == EV_JAM) { bool any = false; for (auto &q : items) any |= q.def >= 0 && q.state == 1; if (!any) evT = 0; }
		if (evT <= 0) endEvent ();
	} else if (evPlan && t > evAt && !closing) { int e = evPlan; evPlan = 0; startEvent (e); }
}

// --- la progression ---------------------------------------------------------------------------------------------------

int64_t House::need (int lv) const { return (int64_t) (52 * powf ((float) lv, 2.05f) + 10) / 5 * 5; }
void House::addXp (int n, v2 p, bool show)
{
	xp += n;
	if (show) say (E_XP, p, n);
	while (level < cap () && xp >= need (level)) {
		xp -= need (level), level++;
		int64_t g = 60 + 18 * level * level;
		money += g, ideas += level % 3 == 0 ? 2 : 1;
		say (E_LEVEL, { -1, -1 }, level);
		quests_ ();
	}
	if (level >= cap ()) xp = std::min (xp, need (level));
}
float House::beauty () const
{
	float s = 0; int n = 0;
	for (int z = 0; z < GH; z++) for (int x = 0; x < GW; x++) if (walk (x, z)) s += charm[z][x], n++;
	return n ? s / (float) n * 3.2f : 0;
}
int64_t House::value (const Goal &g, const QRun *q, int k) const
{
	if (g.stat < ST_COUNTERS) return stat[g.stat] - (q ? q->base[k] : 0);
	int64_t n = 0;
	switch (g.stat) {
	case S_TABLES: return tables ();
	case S_SHELVES: return shelves ();
	case S_STOCK: return palletN ();
	case S_DAYGUESTS: return std::max (bestDay, d.guests);
	case S_DAYMONEY: return std::max (bestMoney, d.in ());
	case S_DAYBOOST: return std::max (bestBoost, d.boost);
	case S_RATING: return (int64_t) (rep * 10 + .001f);
	case S_STAFF: return (int64_t) staff.size ();
	case S_BESTEXT: for (auto &e : exts) if (e.out) n = std::max<int64_t> (n, e.score); return n;
	case S_LEVEL: return level;
	case S_HAVE: return count (g.what);
	case S_BEAUTY: return (int64_t) beauty ();
	case S_STAR: return star;
	case S_COMBO: return bestCombo;
	case S_ROOM: return open (g.what[0] - '0');
	case S_MATCHES: for (auto &a : known) for (uint8_t b : a) n += b > 0; return n;
	case S_REGULARS: for (auto &a : regs) n += a.visits >= 4; return n;
	default: return 0;
	}
}
int House::goalsDone () const { if (star >= 5) return 0; int n = 0; for (auto &g : STARS[star].g) n += value (g) >= g.n; return n; }
bool House::starReady () const { return star < 5 && goalsDone () >= 3 && level >= starLevel (); }
void House::nextStar ()
{
	if (!starReady ()) return;
	star++;
	int64_t g = 300 * star * star * star;
	money += g, ideas += 4 * star;
	say (E_STAR, { -1, -1 }, g, star);
	addXp (0), candidates (), quests_ ();
}
bool House::questReady (const QRun &q) const { const QuestDef &Q = QUESTS[q.q]; for (int k = 0; k < 3; k++) if (Q.g[k].text && value (Q.g[k], &q, k) < Q.g[k].n) return false; return true; }
void House::claim (int qi)
{
	QRun q = quests[(size_t) qi];
	if (!questReady (q)) return;
	const QuestDef &Q = QUESTS[q.q];
	money += Q.coins, d.other += Q.coins, ideas += Q.ideas, questDone[(size_t) q.q] = 1;
	quests.erase (quests.begin () + qi);
	say (E_QUEST, { -1, -1 }, Q.coins, q.q);
	addXp (Q.xp, { -1, -1 }, true);
	quests_ ();
}
void House::quests_ ()
{
	questDone.resize ((size_t) NQUESTS, 0);
	for (int i = 0; i < NQUESTS && quests.size () < 3; i++) {
		const QuestDef &Q = QUESTS[i];
		if (questDone[(size_t) i] || Q.level > level || Q.star > star || (Q.after >= 0 && !questDone[(size_t) Q.after])) continue;
		if (std::any_of (quests.begin (), quests.end (), [&] (const QRun &q) { return q.q == i; })) continue;
		QRun q; q.q = i;
		for (int k = 0; k < 3; k++) if (int s = Q.g[k].stat; Q.g[k].text && Q.g[k].n <= 60 && (s == ST_PLACED || s == ST_SALES || s == ST_COLLECT || s == ST_REFILL || s == ST_REPAIR || s == ST_DECOR || s == ST_GAMES || s == ST_SINGLES)) q.base[k] = stat[s];	// (les autres comptent depuis le début)
		quests.push_back (q);
		say (E_NEWQUEST, { -1, -1 }, i);
	}
}
void House::medals_ ()
{
	for (int i = 0; i < NMEDALS; i++) while (medal[i] < 3 && value ({ MEDALS[i].stat, nullptr, 0, nullptr }) >= MEDALS[i].n[medal[i]]) {
		medal[i]++;
		int64_t g = 120 * medal[i] * medal[i] * std::max (1, level / 2);
		money += g, ideas += medal[i];
		say (E_MEDAL, { -1, -1 }, g, i);
	}
}
int64_t House::borrowable () const { return loan > 0 ? 0 : 400 * star * star + 100 * level; }
bool House::borrow () { int64_t n = borrowable (); if (!n) return false; money += n, loan = n * 11 / 10; return true; }

// --- le temps ---------------------------------------------------------------------------------------------------------

void House::tick (float dt)
{
	played += dt, comboT -= dt;
	if (night) return;
	t += dt;
	if (truck >= 0 && (truck += dt) > 14) truck = -1;
	memset (crowd, 0, sizeof crowd);
	int in = 0;
	for (Guest &g : guests) { in += g.inside; int x = (int) floorf (g.p.x), z = (int) floorf (g.p.y); if (x >= 0 && x < GW && z >= 0 && z <= GH) crowd[z][x]++; }
	for (Item &q : items) if (q.staffed) q.staffed--;
	if (t >= DAYLEN && !closing) {
		closing = true, say (E_CLOSE);
		if (evNow) evT = 0;
		for (Guest &g : guests) { if (g.st == GS_QUEUE) g.st = GS_GONE; if (g.st == GS_LOOK || g.st == GS_REST || g.st == GS_WATCH) g.stay = 0, g.t = std::min (g.t, .5f); }
	}
	if (!closing && t < DAYLEN - 14) {
		spawn += arrivals () * dt;
		while (spawn >= 1) {
			spawn--;
			float w[NTYPES], sum = 0;
			for (int k = 0; k < NTYPES; k++) {
				w[k] = TYPES[k].star <= star ? 1 : 0;
				if (k == G_NEW) w[k] *= 1.2f; else if (k == G_PARENT) w[k] *= .7f + .10f * (float) (countFam (P_START) + countFam (P_GOODS)); else if (k == G_PRO) w[k] *= .45f + .06f * (float) tables (); else if (k == G_COLLECTOR) w[k] *= .5f + .12f * (float) countFam (P_SINGLE); else if (k == G_SPEC) w[k] *= .2f + .25f * std::max (0.0f, heat () - .8f);
				if (evNow && EVENTS[evNow].match && (k == G_PRO || k == G_CREA)) w[k] = w[k] * 3 + .3f;
				sum += w[k];
			}
			float x = r.f () * sum; int k = 0; while (k + 1 < NTYPES && (x -= w[k]) > 0) k++;
			if (guests.size () >= 190) continue;
			int g = -1; if (r.f () < .045f) { int c = r.i (NREGS); if (!regs[c].here && TYPES[REGS[c].type].star <= star) g = c; }
			spawnGuest (k, 0, -1, false, 0, g);
		}
		if (!spoken && t > 40 && !quests.empty ()) { spoken = true; int w = QUESTS[quests[(size_t) r.i ((int) quests.size ())].q].who; if (w == W_LEA || w == W_VICTOR || w == W_INES || w == W_ROSA || w == W_MARCEL) spawnGuest (w == W_LEA ? G_NEW : G_CREA, 0, w); }
		if (level >= 5 && (shadyT -= dt) <= 0) {	// les gens bizarres
			shadyT = r.f (55, 130);
			bool open_ = false; for (auto &q : items) open_ |= q.def >= 0 && q.D ().fam == P_BOOST && !(q.D ().flags & FL_SAFE) && q.n > 0;
			int l = latest (); bool hot = l >= 0 && day - exts[(size_t) l].day < 3 && interest (exts[(size_t) l]) > .8f;
			if (hot && level >= 6 && r.i (2)) spawnGuest (G_PRO, 0, -1, false, SH_SCALP); else if (open_) spawnGuest (G_PRO, 0, -1, false, SH_WEIGH);
		}
	}
	for (size_t i = 0; i < guests.size (); i++) stepGuest (guests[i], dt);
	for (size_t i = 0; i < guests.size ();) if (guests[i].st == GS_GONE) { free_ (guests[i]); if (i + 1 < guests.size ()) guests[i] = std::move (guests.back ()); guests.pop_back (); } else i++;
	for (size_t i = 0; i < staff.size (); i++) stepWorker (staff[i], dt);
	for (size_t i = 0; i < items.size (); i++) { Item &q = items[i]; if (q.def < 0) continue; if (q.mach ()) stepMach ((int) i, dt); q.hit = std::max (0.0f, q.hit - dt * 3), q.busy = std::max (0.0f, q.busy - dt); }
	stepEvent (dt), stepProj (dt);
	static float slow; if ((slow += dt) > 1) slow = 0, quests_ (), medals_ ();
	if (closing && (in == 0 || t > DAYLEN + 24)) endDay ();
}

void House::endDay ()
{
	for (Guest &g : guests) { if (g.inside) leave (g); free_ (g); }
	for (auto &q : regs) q.here = false;
	guests.clear ();
	for (size_t i = 0; i < items.size (); i++) if (items[i].def >= 0) collect ((int) i, false);
	ev.erase (std::remove_if (ev.begin (), ev.end (), [] (const Ev &e) { return e.k == E_MONEY || e.k == E_HAPPY; }), ev.end ());
	for (auto &w : staff) { d.wages += w.wage (), money -= w.wage (), w.path.clear (); if (w.job == 5 && w.load > 0) { if (w.ext == M_PACK) stored (w.load); else if (w.item >= 0) items[(size_t) w.item].out += w.load; } w.task = w.job = w.load = 0, w.item = w.to = w.trash = w.spot = w.ext = -1, w.pose = PO_IDLE; }
	int64_t pw = 0; for (auto &q : items) if (q.def >= 0) pw += (int64_t) ((float) q.D ().cost * q.D ().power);
	d.power = pw, money -= pw;
	if (loan > 0) { int64_t n = std::min (loan, std::max<int64_t> (d.in () / 5, 20)); loan -= n, money -= n, d.other -= n; }
	d.day = day, d.rep = rep;
	bestDay = std::max (bestDay, d.guests), bestBoost = std::max (bestBoost, d.boost), bestMoney = std::max<int64_t> (bestMoney, d.in ());
	hist.push_back (d); if (hist.size () > 21) hist.erase (hist.begin ());
	stat[ST_DAYS]++, night = true, closing = false;
	if (weekday () == 6) {
		lastWeek[0] = weekG, lastWeek[1] = rivalG;
		bool win = weekG > rivalG; weeks++;
		if (win) { stat[ST_WEEKS]++; int64_t g = 250 * star * star * star; money += g, ideas += 2 + star; }
		say (E_WEEK, { -1, -1 }, win);
	}
	for (Item &q : items) if (q.def >= 0) q.age++;
	say (E_NIGHT), quests_ (), medals_ ();
}

void House::nextDay ()
{
	if (!night) return;
	night = closing = false, day++, t = 0, d = DaySum (), spawn = std::min (7.0f, 1.2f + (float) capacity () * .05f), spoken = false, truck = -1, shadyT = r.f (40, 100);
	for (Item &q : items) q.today = 0, q.usesToday = 0, q.line.clear (), q.sit.assign (q.sit.size (), 0);
	for (auto &w : staff) if (w.trade != T_PRINT) w.p = { DOOR + r.f (.4f, 1.6f), 20.5f };
	for (Ext &e : exts) {	// la vie des cartes, d'un jour sur l'autre
		e.buzz *= .72f;
		if (!e.out) continue;
		for (Card &c : e.cards) {
			int a = day - e.day;
			if (c.state == C_NEW && a >= 4) c.state = c.fame < .22f ? C_FLOP : C_PLAYED;
			else if (c.state == C_DOMIN && a >= 10 && r.f () < .15f) c.state = C_TIRED, c.fame *= .7f;
			else if (c.state == C_PLAYED && a >= 18 && r.f () < .08f) c.state = C_TIRED;
			if (c.state != C_CULT && c.state != C_LEGEND && c.state != C_MISPRINT) c.fame *= .985f;
		}
	}
	if (weekday () == 0) {
		static const int F[5] = { 600, 1500, 3400, 6000, 9000 };
		rivalG = std::max<int64_t> ((int64_t) ((float) F[std::clamp (star, 1, 5) - 1] * r.f (.9f, 1.1f)), (int64_t) ((float) lastWeek[0] * r.f (.80f, 1.05f))), weekG = 0;
		int was = trend; while (trend == was) trend = r.i (NTHEMES);
	}
	candidates (), offers ();
	if (day > 2 && r.f () < .55f) pickNews ();
	evNow = evPlan = 0;
	if (day > 3 && r.f () < .5f) {
		std::vector<int> v;
		for (int e = 1; e < NEVENTS; e++) if (!EVENTS[e].launched && EVENTS[e].level <= level && EVENTS[e].star <= star && cool[e] <= day) v.push_back (e);
		if (!v.empty ()) evPlan = v[(size_t) r.i ((int) v.size ())], evAt = r.f (50, 190), cool[evPlan] = day + 6;
	}
	rebuild (), quests_ ();
	int l = latest (), n = rush; rush = 0;
	if (!n && l >= 0 && day - exts[(size_t) l].day == 1) n = (int) (8 * exts[(size_t) l].hype * (float) star);
	if (n) queue (std::min (n, 44));
	say (E_MORNING);
}

void House::starters ()
{
	auto put = [&] (const char *id, int x, int z, int k) { Item q; q.def = defOf (id), q.x = x, q.z = z, q.r = k; items.push_back (q); };
	put ("till", 16, 16, 0), put ("rack_a", 13, 15, 0);
	put ("desk_c", 14, 8, 0);
	put ("poster0", 11, 14, 0), put ("rug_a", 12, 19, 0), put ("plant_a", 19, 21, 0), put ("bench_s", 18, 21, 2), put ("poster0", 17, 7, 0), put ("plant_a", 10, 8, 0);	// (de quoi se sentir chez soi)
	put ("press_a", 22, 7, 0), put ("cut_a", 24, 7, 0), put ("pack_a", 25, 7, 0), put ("pallet", 27, 7, 0);
	static const struct { const char *n; int t, tr, f; } W[3] = { { "Nadia", T_CONCEPT, 6, 0 }, { "Sam", T_SELL, 1, 0 }, { "Bruno", T_PRINT, 4, 0 } };
	for (auto &k : W) { Worker w; w.name = k.n, w.trade = k.t, w.trait = k.tr, w.model = TRADES[k.t].model, w.p = { DOOR + .5f, 19.5f }; if (k.t == T_PRINT) w.p = { 23.5f, 9.5f }; if (k.t == T_CONCEPT) w.p = { 15.5f, 10.5f }; staff.push_back (w); }
	Ext e; e.name = tr ("Les Premiers Monstres"), e.theme = 0, e.intent = 0, e.touch = 1, e.size = 0, e.out = true, e.day = 1, e.score = 40, e.fun = .45f, e.art = .3f, e.bal = .35f, e.hype = .2f, e.stock = 150, e.printed = 150;
	for (int i = 0; i < 3; i++) e.cards.push_back (makeCard (*this, e, 0));
	e.log.push_back (tr ("Tirée à 150 exemplaires, dans un garage, un dimanche de pluie."));
	exts.push_back (e), stat[ST_EXTS] = 1;
}
void House::fresh (const std::string &nm, uint32_t sd, int lin, int bon)
{
	*this = House ();
	name = nm, seed = sd, r.s = sd * 2654435761u | 1, line = lin, bonus = bon;
	money = 350 + 300 * bon, ideas = 3, rep = 3.0f;
	floorS[Z_SHOP] = 0, floorS[Z_PLAY] = 2, floorS[Z_STUDIO] = 6, floorS[Z_PRESS] = 1, wallS[Z_SHOP] = 0, wallS[Z_PLAY] = 2, wallS[Z_STUDIO] = 0, wallS[Z_PRESS] = 1;
	trend = r.i (NTHEMES);
	rebuild (), starters (), rebuild ();
	for (size_t i = 0; i < items.size (); i++) if (items[i].shelf ()) refill ((int) i, false);
	candidates (), quests_ ();
	rivalG = 420, spawn = 3.2f;
	ev.clear ();
}

// --- la sauvegarde : une seule description pour écrire et relire ------------------------------------------------------

struct Ar {
	bool in; std::string s; size_t p = 0; bool bad = false;
	void num (double &v) { if (!in) { char t[40]; snprintf (t, sizeof t, "%.9g ", v); s += t; return; } if (p >= s.size ()) { bad = true; v = 0; return; } char *e; const char *b = s.c_str () + p; v = strtod (b, &e); if (e == b) bad = true; p = (size_t) (e - s.c_str ()) + 1; }
	template<class T> void io (T &v) { if constexpr (std::is_integral_v<T> && sizeof (T) == 8) { if (!in) { s += std::to_string (v) + " "; return; } char *e; const char *b = s.c_str () + std::min (p, s.size ()); v = (T) strtoll (b, &e, 10); if (e == b) bad = true; p = (size_t) (e - s.c_str ()) + 1; } else { double q = (double) v; num (q); if (in) v = std::is_same_v<T, bool> ? (T) (q != 0) : (T) q; } }
	void io (std::string &v) { int n = (int) v.size (); io (n); if (!in) { s += v + " "; return; } if (n < 0 || n > 400 || p + (size_t) n > s.size ()) { bad = true; return; } v = s.substr (p, (size_t) n), p += (size_t) n + 1; }
	template<class T, class F> void vec (std::vector<T> &v, F f, int max = 2000) { int n = (int) v.size (); io (n); if (in) { if (bad || n < 0 || n > max) { bad = true, v.clear (); return; } v.assign ((size_t) n, T ()); } for (auto &q : v) if (!bad) f (q); }
	template<class T, size_t N> void arr (T (&v)[N]) { for (T &q : v) io (q); }
	template<class... T> void all (T &...v) { (io (v), ...); }
	void lim (int &v, int lo, int hi) { io (v); if (in && (v < lo || v > hi)) bad = true, v = lo; }
	void def (int &v) { std::string id = !in && v >= 0 ? DEFS[v].id : "-"; io (id); if (in) { v = id == "-" ? -1 : defOf (id.c_str ()); if (v < 0 && id != "-") bad = true; } }	// (par nom : la table peut grandir)
};
static void item (Ar &a, Item &q, size_t n)
{
	a.def (q.def), a.lim (q.x, 0, GW), a.lim (q.z, 0, GH), a.lim (q.r, 0, 3), a.lim (q.ext, -1, (int) n - 1), a.lim (q.n, 0, 10000), a.lim (q.in, 0, 1000000), a.lim (q.out, 0, 1000000), a.lim (q.up, 0, 7);
	a.all (q.prog, q.wear, q.age, q.box, q.earned, q.today, q.boxN, q.uses, q.usesToday), a.lim (q.state, 0, 1), a.lim (q.taps, 0, 3);
}
static void ext (Ar &a, Ext &e)
{
	a.io (e.name), a.lim (e.theme, 0, NTHEMES - 1), a.lim (e.intent, 0, NINTENTS - 1), a.lim (e.touch, 0, NTOUCHES - 1), a.lim (e.size, 0, 2), a.lim (e.paper, 0, NPAPERS - 1);
	a.all (e.part, e.day, e.score, e.out, e.dead, e.fun, e.art, e.bal, e.hype, e.buzz, e.stock, e.sold, e.printed, e.earned);
	a.vec (e.cards, [&] (Card &c) { a.io (c.name), a.lim (c.noun, 0, NNOUNS - 1), a.lim (c.state, 0, NCARDSTATES - 1), a.all (c.str, c.fame); }, 20);
	a.vec (e.log, [&] (std::string &s) { a.io (s); }, 60);
	if (a.in) mend (e);
}
static void body (Ar &a, House &h)
{
	a.io (h.name), a.lim (h.line, 0, NLINES - 1), a.lim (h.bonus, 0, 1000), a.all (h.seed, h.r.s, h.money, h.loan, h.ideas), a.lim (h.level, 1, 30), a.lim (h.star, 1, 5), a.all (h.xp, h.rep, h.day, h.t, h.night, h.closing);
	a.arr (h.stat), a.all (h.bestCombo, h.rooms);
	for (int i = 0; i < NZONES; i++) a.lim (h.floorS[i], 0, NFLOORS - 1), a.lim (h.wallS[i], 0, NWALLS - 1);
	for (int &k : h.price) a.lim (k, 0, 2);
	a.lim (h.trend, 0, NTHEMES - 1);
	a.vec (h.exts, [&] (Ext &e) { ext (a, e); }, 1000);
	int n = (int) h.exts.size ();
	a.vec (h.items, [&] (Item &q) { item (a, q, h.exts.size ()); }), a.vec (h.stock, [&] (Item &q) { item (a, q, h.exts.size ()); if (a.in && q.def < 0) a.bad = true; });
	auto wk = [&] (Worker &w) { a.lim (w.trade, 0, NTRADES - 1), a.lim (w.level, 1, 3), a.lim (w.trait, 0, NTRAITS - 1), a.lim (w.first, 0, NFIRST - 1), a.lim (w.variant, 0, 4), a.all (w.xp, w.name); if (a.in) w.model = TRADES[w.trade].model; };
	a.vec (h.staff, wk, 60), a.vec (h.cand, wk, 60);
	for (auto &k : h.known) a.arr (k);
	Project &p = h.proj;
	a.lim (p.phase, 0, 2), a.all (p.asked, p.found, p.more, p.gen), a.lim (p.dil, -1, NDILEMMAS - 1), a.lim (p.parent, -1, n - 1), a.all (p.prog, p.days, p.cost), ext (a, p.e);
	a.vec (h.jobs, [&] (Job &j) { a.lim (j.ext, -1, n - 1), a.all (j.qty, j.begun, j.done), a.lim (j.kind, 0, 2), a.all (j.pay, j.mis); if (a.in && j.kind < 2 && j.ext < 0) a.bad = true; }, 500);
	a.vec (h.orders, [&] (Order &o) { a.lim (o.kind, 0, 1), a.lim (o.client, 0, NCLIENTS - 1), a.all (o.n, o.due), a.lim (o.state, 0, 1), a.io (o.pay); }, 30);
	a.lim (h.news.story, -1, NSTORIES - 1), a.lim (h.news.ext, -1, n - 1), a.io (h.news.card), a.arr (h.storyDay);
	for (auto &q : h.regs) a.all (q.visits, q.wins);
	a.vec (h.quests, [&] (QRun &q) { a.lim (q.q, 0, NQUESTS - 1), a.arr (q.base); }, 10), a.vec (h.questDone, [&] (uint8_t &q) { a.io (q); }, 500);
	for (int &k : h.medal) a.lim (k, 0, 3);
	a.all (h.weekG, h.rivalG), a.arr (h.lastWeek), a.io (h.weeks);
	auto sum = [&] (DaySum &d) { a.all (d.day, d.guests, d.happy, d.boost, d.games, d.snacks, d.away, d.sales, d.miss, d.shop, d.play, d.trade, d.goods, d.paper, d.wages, d.power, d.other, d.rep); };
	sum (h.d), a.vec (h.hist, sum, 60);
	a.lim (h.evPlan, 0, NEVENTS - 1), a.io (h.evAt), a.arr (h.cool), a.lim (h.fmt_, 0, 2), a.all (h.finale, h.bestDay, h.bestBoost, h.bestMoney, h.rush, h.played);
	a.vec (h.trash, [&] (Trash &q) { a.all (q.p.x, q.p.y, q.kind, q.a), q.id = h.trashId++; }, 100);
	if (!a.in || a.p < a.s.size ()) { std::vector<int> v; for (Item &q : h.items) v.push_back (q.pin); a.vec (v, [&] (int &k) { a.lim (k, -1, n - 1); }); if (a.in && !a.bad) for (size_t i = 0; i < std::min (v.size (), h.items.size ()); i++) h.items[i].pin = v[i]; }	// (absent des parties d'avant la 1.0.2)
}
std::string House::save () { Ar a { false, "BC1 ", 0, false }; body (a, *this); uint32_t c = 7; for (char k : a.s) c = c * 31 + (uint8_t) k; return a.s + "fin " + std::to_string (c) + "\n"; }
bool House::load (const std::string &s)
{
	size_t e = s.rfind ("fin ");
	if (s.compare (0, 4, "BC1 ") || e == std::string::npos) return false;
	uint32_t c = 7; for (size_t i = 0; i < e; i++) c = c * 31 + (uint8_t) s[i];
	if (strtoul (s.c_str () + e + 4, nullptr, 10) != c) return false;
	Ar a { true, s.substr (0, e), 4, false };
	House h; h.trashId = 1;
	body (a, h);
	if (a.bad || !(h.rooms & 1)) return false;
	*this = h;
	rebuild ();
	uint32_t rs = r.s;	// (les clients du retour ne changent pas la suite)
	if (!night && !closing) { int n = (int) (arrivals () * 70); for (int i = 0; i < std::min (n, capacity () * 3 / 4); i++) spawnGuest (std::min (r.i (3), 2), 0, -1, true); }
	r.s = rs;
	return true;
}

}
