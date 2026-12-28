// econ.cpp -- Korin Arcade : la gestion (hall.h). Le courant et sa limite, la réserve et les livraisons, la facture de la
// semaine. Portable, comme hall.cpp. Ce qu'une journée coûte s'inscrit chaque soir dans due [], et se paie le dimanche.
#include "hall.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>

namespace kv {

static const float WEEK[7] = { .85f, .9f, 1.0f, .95f, 1.15f, 1.45f, 1.35f };	// (l'affluence, comme dans arrivals ())
constexpr float STREET = GH + 2.55f, STOP = 15.2f;				// le trottoir ; où la camionnette se gare

// --- l'électricité ----------------------------------------------------------------------------------------------------

float Hall::lightKva (int k) const { return open (k) ? (float) (ROOMS[k].w * ROOMS[k].d) * .008f * (led >> k & 1 ? .4f : 1) : 0; }
float Hall::standby () const { return STANDBY * (gadgets & GR_ECO ? .5f : 1) * (manager () && !strike () ? .8f : 1); }
float Hall::sunKva () const { float h = hour (); return h > 20 ? 0 : (float) solar * SOLARKVA * sinf ((h - 6) / 14 * PI) * (evNow == EV_RAIN ? .35f : 1); }
float Hall::tariff () const { return KWH * (contracts & CT_NIGHT ? hour () >= 18 ? .75f : 1.12f : 1) * (contracts & CT_GREEN ? 1.1f : 1); }
int Hall::offN () const { int n = 0; for (const Item &q : items) n += q.def >= 0 && q.off; return n; }

static float itemKva (const Hall &h, const Item &q, bool cooking, float sb)	// ce qu'un objet tire en ce moment
{
	float k = q.def >= 0 ? kvaOf (q.def) : 0;
	if (k <= 0 || q.off || q.state == 1) return 0;
	bool on = true;
	if (q.machine () || q.shop ()) { on = false; for (int id : q.sit) if (id) for (const Guest &g : h.guests) if (g.id == id) { on |= g.st == GS_PLAY || g.st == GS_ORDER; break; } }
	else if (q.D ().flags & FL_MOD) on = cooking;
	return on ? k : k * sb;
}
static bool cooks (const Hall &h) { for (const Guest &g : h.guests) if (g.st == GS_ORDER && g.item >= 0 && (size_t) g.item < h.items.size () && h.items[(size_t) g.item].def >= 0 && h.items[(size_t) g.item].D ().seat == S_COUNTER) return true; return false; }
float Hall::draw () const
{
	float s = 0, sb = standby (); bool c = cooks (*this);
	for (int k = 0; k < NROOMS; k++) s += lightKva (k);
	for (const Item &q : items) s += itemKva (*this, q, c, sb);
	return s;
}

void Hall::cut (int i)	// elle s'éteint : ceux qui y jouaient se relèvent
{
	Item &q = items[(size_t) i];
	auto v = places (q);
	for (Guest &g : guests) if (g.item == i && (g.st == GS_PLAY || g.st == GS_WAIT)) {
		bool on = g.st == GS_PLAY && g.seat >= 0;
		if (on && v[(size_t) g.seat].ok) g.p = { v[(size_t) g.seat].cx + .5f, v[(size_t) g.seat].cz + .5f };
		release (g), g.y = 0, g.st = GS_LOOK, g.t = 2, g.path.clear ();
		if (on) g.mood -= 3, emote (g, "i_bolt");
	}
}
void Hall::setOff (int i, bool off)
{
	Item &q = items[(size_t) i];
	if (!q.machine () && !q.shop ()) return;
	q.off = off;
	if (off) cut (i);
	loadT = 0;
}
int Hall::shed ()	// éteindre ce qui tire beaucoup et rapporte peu, jusqu'à repasser sous la limite
{
	int n = 0; float sb = standby (); bool c = cooks (*this);
	float l = 0; for (int k = 0; k < NROOMS; k++) l += lightKva (k);
	for (const Item &q : items) if (q.def >= 0 && !q.off) { float k = kvaOf (q.def); l += (q.machine () || q.shop () ? k * (sb + (1 - sb) * .45f) : itemKva (*this, q, c, sb)); }	// (près de la moitié jouent en même temps)
	while (l - sunKva () > cap () * .85f) {
		int b = -1; float bs = 0;
		for (size_t i = 0; i < items.size (); i++) { const Item &q = items[i]; if (q.def < 0 || q.off || (!q.machine () && !q.shop ()) || kvaOf (q.def) < .2f) continue; float s = kvaOf (q.def) / (20 + (float) std::max<int64_t> (0, q.today) + std::max (0.0f, q.net)); if (s > bs) bs = s, b = (int) i; }
		if (b < 0) break;
		l -= kvaOf (items[(size_t) b].def) * (sb + (1 - sb) * .45f), setOff (b, true), n++;
	}
	return n;
}

bool Hall::askGrid ()
{
	if (gridNext >= 0) return why = tr ("Une demande est déjà en cours."), say (E_NO), false;
	if (grid + 1 >= NGRIDS) return why = tr ("C'est la plus grosse ligne du quartier."), say (E_NO), false;
	if (money < GRIDS[grid + 1].cost) return why = tr ("Pas assez d'argent."), say (E_NO), false;
	pay (GRIDS[grid + 1].cost), gridNext = grid + 1, gridDay = day + 2;
	return true;
}
void Hall::applyGrid () { if (gridNext < 0) return; grid = gridNext, gridNext = -1, heat = 0, stat[ST_GRID]++; addXp (10 + level * 2); say (E_GRID, { 10.6f, GH + .2f }, (int64_t) (cap () * 10 + .5f)); quests_ (); }

int64_t Hall::ledCost (int k) const { return ROOMS[k].w * ROOMS[k].d * 6; }
bool Hall::buyLed (int k)
{
	if (!open (k) || (led >> k & 1)) return false;
	if (star < 2) return why = tr ("À partir de deux étoiles."), say (E_NO), false;
	if (money < ledCost (k)) return why = tr ("Pas assez d'argent."), say (E_NO), false;
	pay (ledCost (k)), led |= 1 << k, rebuild (), loadT = 0;
	return true;
}
bool Hall::buySolar ()
{
	if (solar >= 3) return false;
	if (star < 3) return why = tr ("À partir de trois étoiles."), say (E_NO), false;
	if (money < solarCost ()) return why = tr ("Pas assez d'argent."), say (E_NO), false;
	pay (solarCost ()), solar++, stat[ST_SOLAR]++, rev++, addXp (15 + level * 2), quests_ ();
	return true;
}
bool Hall::buyGadget (int g)
{
	if (gadgets & g) return false;
	if (star < gadgetStar (g)) return why = tr (g == GR_ECO ? "À partir de trois étoiles." : "À partir de quatre étoiles."), say (E_NO), false;
	if (money < gadgetCost (g)) return why = tr ("Pas assez d'argent."), say (E_NO), false;
	pay (gadgetCost (g)), gadgets |= g, rev++;
	if (g == GR_BATTERY) battery = 40;
	return true;
}
bool Hall::toggleContract (int c)
{
	if (star < 3) return why = tr ("À partir de trois étoiles."), say (E_NO), false;
	contracts ^= c;
	return true;
}

void Hall::stepPower (float dt)
{
	if ((loadT -= dt) <= 0) {
		const float STEP = .5f, H = STEP * 12 / DAYLEN;	// (une demi-seconde, en heures du jeu)
		loadT = STEP;
		float sb = standby (); bool c = cooks (*this), dk = dark ();
		kva = 0; sun = sunKva ();
		if (!dk) {
			for (int k = 0; k < NROOMS; k++) kva += lightKva (k);
			for (Item &q : items) { float k = itemKva (*this, q, c, sb); kva += k, q.kwh += k * H; }
		}
		float net = std::max (0.0f, kva - sun);
		if ((gadgets & GR_BATTERY) && t < DAYLEN) {	// elle prend le soleil en trop, et rend quand la ligne fatigue
			if (kva < sun) battery = std::min (40.0f, battery + (sun - kva) * H);
			else if (net > cap () * .8f && battery > 0) { float g = std::min ({ 12.0f, net - cap () * .8f, battery / H }); battery -= g * H, net -= g; }
		}
		kva = net;
		d.kwh += net * H, energy += net * H * tariff (), d.peak = std::max (d.peak, net);
		int h = std::clamp ((int) hour () - 10, 0, 11); loadH[h] = std::max (loadH[h], net);
		if (evNow == EV_ALERT && net > cap () * .7f) alertBad += STEP;
		bool o = net > cap ();
		if (o && !over && heat <= 0) say (E_OVER);
		over = o;
		heat = o ? heat + STEP * (net > cap () * 1.25f ? 4 : 1) : std::max (0.0f, heat - STEP);
		if (heat < 0) heat = std::min (0.0f, heat + STEP);
		if (assist) heat = std::min (heat, 6.0f);
		else if (heat > 12 && !dk && !closing) {
			trip = true, breakers = 3, tripT = 45, heat = 0;
			for (size_t i = 0; i < items.size (); i++) if (items[i].def >= 0 && !powered (items[i])) cut ((int) i);
			say (E_TRIP), tell (TL_TRIP);
		}
	}
	if (trip && (tripT -= dt) <= 0) trip = false, heat = -8, say (E_BREAKER);
}

// --- la réserve -------------------------------------------------------------------------------------------------------

int Hall::goodOfItem (const Item &i) { int f = i.D ().flags & (FL_FOOD | FL_DRINK); return f == FL_DRINK ? G_CAN : f == FL_FOOD ? G_CORN : G_ICE; }
int Hall::have (int g) const { int n = 0; for (const Batch &b : pantry) n += b.g == g ? b.n : 0; return n; }
int Hall::incoming (int g) const { int n = cargo[g]; for (const Order &o : orders) n += o.n[g]; for (const Visitor &v : visitors) n += v.load[g]; return n; }
int Hall::lastDay (int g) const { int k = 0; for (const Batch &b : pantry) if (b.g == g && b.n && (!k || b.until < k)) k = b.until; return k; }
int Hall::storeMax () const { return 8 + 12 * (count ("snackbar") + count ("shelf_s") + count ("fridge")); }
int Hall::stored () const { int n = 0; for (int g = 0; g < NGOODS; g++) n += (have (g) + incoming (g) + CRATE - 1) / CRATE; return n; }
bool Hall::active (int g) const
{
	if (g == G_CAN) return count ("vending");
	if (g == G_CORN) return count ("popcorn");
	if (g == G_ICE && count ("icecart")) return true;
	return count ("snackbar") && dishOk (g) && std::find (menu, menu + 6, g) != menu + 6;
}
int Hall::take (int g)
{
	for (;;) {	// le plus ancien d'abord
		int b = -1; for (size_t i = 0; i < pantry.size (); i++) if (pantry[i].g == g && (b < 0 || pantry[i].until < pantry[(size_t) b].until)) b = (int) i;
		if (b < 0) return 0;
		if (pantry[(size_t) b].n > 0) { if (!--pantry[(size_t) b].n) pantry.erase (pantry.begin () + b); break; }
		pantry.erase (pantry.begin () + b);
	}
	soldDay[g]++;
	if (!have (g) && !(outSaid >> g & 1)) outSaid |= 1u << g, say (E_OUT, { -1, -1 }, 0, g);
	return 1;
}
void Hall::addStock (int g, int n, int more)
{
	if (n <= 0) return;
	int u = day + goodOf (g).keep - 1 + more;
	for (Batch &b : pantry) if (b.g == g && b.until == u) { b.n += n; return; }
	pantry.push_back ({ g, n, u });
}

int64_t Hall::cratePrice (int g, int s) const
{
	const Worker *m = manager ();
	return std::max<int64_t> (1, (int64_t) ((float) (goodOf (g).cost * CRATE) * SUPPLIERS[s].price * (promo == g ? .7f : 1) * (m ? 1 - .03f * (float) m->level : 1) + .5f));
}
bool Hall::supplierOk (int s, std::string *y) const
{
	auto no = [&] (const char *k) { if (y) *y = tr (k); return false; };
	if (star < SUPPLIERS[s].star) return no ("À partir de deux étoiles.");
	if (overdue () && s != SU_FLASH) return no ("Il ne livre plus : une facture est en retard.");
	if (s == SU_FLASH && evNow == EV_TRUCKS) return no ("Les camions sont en grève.");
	if (s == SU_FLASH && t > DAYLEN - 45 && !night) return no ("Trop tard pour aujourd'hui.");
	return true;
}
bool Hall::order (const int *c, int s, bool ask)	// c : des caisses
{
	int n = 0; int64_t cost = 0;
	for (int g = 0; g < NGOODS; g++) if (c[g] > 0) n += c[g], cost += cratePrice (g, s) * c[g];
	auto no = [&] (const char *k) { why = tr (k); if (ask) say (E_NO); return false; };
	if (!n) return no ("Rien à commander.");
	if (!supplierOk (s, &why)) { if (ask) say (E_NO); return false; }
	if (n < SUPPLIERS[s].min) return no ("Le grossiste ne se déplace pas pour moins de six caisses.");
	if (stored () + n > storeMax ()) return no ("Plus de place : une étagère de réserve, ou un frigo ?");
	if (money < cost && !credit ()) return no ("Pas assez d'argent.");
	Order o; o.sup = s, o.day = day + (SUPPLIERS[s].days ? SUPPLIERS[s].days : night), o.at = o.day == day ? t + 12 : 4 + 6 * (float) s;
	for (int g = 0; g < NGOODS; g++) o.n[g] = std::max (0, c[g]) * CRATE;
	if (credit ()) due[BL_GOODS] += cost; else pay (cost);
	d.lots += cost, orders.push_back (o);
	return true;
}
int Hall::targetOf (int g) const	// combien on veut en avoir demain matin
{
	if (hold[g] >= 0) return hold[g] * CRATE;
	float a = std::max (sold[g], 5.0f) * std::clamp (WEEK[(weekday () + 1) % 7] / WEEK[weekday ()], .8f, 1.4f);
	int dys = cover + SUPPLIERS[autoSup].days - 1;
	return (int) (a * (float) std::min (dys, std::max (1, goodOf (g).keep - 1)) * 1.15f + 4);
}
int64_t Hall::autoBuy ()	// la commande type, chaque soir
{
	int c[NGOODS] = {}, n = 0, room = storeMax () - stored (), s = supplierOk (autoSup) && autoSup != SU_FLASH ? autoSup : (int) SU_MARKET;
	if (!supplierOk (s)) return 0;
	for (int g = 0; g < NGOODS; g++) if (active (g)) c[g] = std::max (0, (targetOf (g) - have (g) - incoming (g) + CRATE - 1) / CRATE), n += c[g];
	while (n > std::max (0, room)) { int b = 0; for (int g = 1; g < NGOODS; g++) if (c[g] > c[b]) b = g; c[b]--, n--; }
	if (!n) return 0;
	if (n < SUPPLIERS[s].min) s = SU_MARKET;
	int64_t m = d.lots;
	if (!order (c, s, false)) {	// (sans argent : ce qu'on peut, le moins cher d'abord)
		int64_t left = std::max<int64_t> (0, money);
		int e[NGOODS] = {}; bool any = true;
		while (any) { any = false; for (int g = 0; g < NGOODS; g++) if (e[g] < c[g] && cratePrice (g, SU_MARKET) <= left) left -= cratePrice (g, SU_MARKET), e[g]++, any = true; }
		order (e, SU_MARKET, false);
	}
	return d.lots - m;
}
void Hall::newGoods ()	// une nouveauté à la carte : les deux premières caisses sont offertes
{
	bool help = assist || (manager () && !strike ());
	for (int g = 0; g < NGOODS; g++) {
		if (!active (g)) continue;
		if (!(seen >> g & 1)) {
			seen |= 1u << g;
			Order o; o.sup = SU_FLASH, o.day = day, o.at = t + 1, o.n[g] = 2 * CRATE, orders.push_back (o);
			if (count ("snackbar")) tell (TL_STOCK);
		} else if (help && have (g) < 4 && !incoming (g) && t < DAYLEN - 60 && hold[g] != 0 && evNow != EV_TRUCKS) {	// un dépannage, au prix du marché
			int64_t c = cratePrice (g, SU_MARKET); int k = std::max (1, (int) (sold[g] * (1 - t / DAYLEN)) / CRATE);
			while (k > 0 && (stored () + k > storeMax () || (money < c * k && !credit ()))) k--;
			if (k <= 0) continue;
			Order o; o.sup = SU_FLASH, o.day = day, o.at = t + 4, o.n[g] = k * CRATE, orders.push_back (o), d.lots += c * k;
			if (credit ()) due[BL_GOODS] += c * k; else pay (c * k);
		}
	}
}

// --- ceux qui passent : le livreur, l'électricienne, la factrice --------------------------------------------------------

void Hall::deliver (Visitor &v) { int n = 0; for (int g = 0; g < NGOODS; g++) if (v.load[g]) addStock (g, v.load[g], SUPPLIERS[van.sup].keep), n += v.load[g], outSaid &= ~(1u << g), v.load[g] = 0; if (n) stat[ST_CRATES] += (n + CRATE - 1) / CRATE, say (E_DELIVERED, v.p, n, v.good); v.good = -1; }

void Hall::stepVisitors (float dt)
{
	// la camionnette
	if (van.st == 0 && !closing) {
		bool any = false; for (const Order &o : orders) any |= o.day < day || (o.day == day && o.at <= t);
		if (any) {
			for (size_t i = 0; i < orders.size ();) { Order &o = orders[i]; if (o.day < day || (o.day == day && o.at <= t)) { for (int g = 0; g < NGOODS; g++) cargo[g] += o.n[g]; van.sup = o.sup; orders.erase (orders.begin () + (long) i); } else i++; }
			van.st = 1, van.x = -19;
		}
	} else if (van.st == 1) {
		van.x += std::min (8.0f, (STOP - van.x) * 1.6f + .5f) * dt;
		if (van.x >= STOP - .05f) {
			van.st = 2; int n = 0; for (int k : cargo) n += k;
			Visitor v; v.kind = V_COURIER, v.variant = van.sup, v.trips = std::clamp (n / CRATE / 4 + 1, 1, 4), v.p = { STOP - 1.5f, STREET }, v.t = .6f; visitors.push_back (v);
		}
	} else if (van.st == 3) { van.x += std::min (8.0f, 1 + (van.x - STOP) * 1.4f) * dt; if (van.x > GW + 24) van = Van (); }
	// l'électricienne, le matin des travaux ; la factrice, le dimanche soir
	auto here = [&] (int k) { for (auto &v : visitors) if (v.kind == k) return true; return false; };
	if (gridNext >= 0 && day >= gridDay && t > 10 && !closing && !here (V_ELEC)) { Visitor v; v.kind = V_ELEC, v.p = { -14, STREET }, v.path = { { 10.6f, STREET }, { 10.6f, GH + 1.0f } }; visitors.push_back (v); }
	if (weekday () == 6 && t > DAYLEN - 52 && posted != day && !closing) { posted = day; Visitor v; v.kind = V_POST, v.p = { GW + 14.0f, STREET }, v.path = { { 13.8f, STREET }, { 13.4f, GH + .7f } }; visitors.push_back (v); }
	for (size_t i = 0; i < visitors.size ();) {
		Visitor &v = visitors[i]; bool gone = false;
		if (v.phase == 0 && v.kind == V_COURIER) {	// à la camionnette : prendre des caisses
			v.pose = PO_WORK, v.ry = 0;
			if ((v.t -= dt) <= 0) {
				int n = 0; for (int k : cargo) n += k;
				if (n <= 0 || v.trips <= 0) { van.st = 3, van.x = STOP; visitors.erase (visitors.begin () + (long) i); continue; }
				int want = v.trips == 1 ? n : (n / CRATE + v.trips - 1) / v.trips * CRATE; v.trips--;
				for (int g = 0; g < NGOODS && want > 0; g++) { int k = std::min (cargo[g], want); if (k) v.load[g] = k, cargo[g] -= k, want -= k, v.good = g; }
				// où poser : l'étagère, le comptoir, ou l'appareil
				int b = -1; float bs = 1e9f;
				for (size_t k = 0; k < items.size (); k++) { const Item &q = items[k]; if (q.def < 0) continue; float s = !strcmp (q.D ().id, "shelf_s") ? 0 : q.D ().seat == S_COUNTER ? 10 : q.shop () ? 20 : 1e9f; if (v.good >= NDISHES && q.shop () && goodOfItem (q) == v.good) s = -5; if (s < bs) bs = s, b = (int) k; }
				v.path = { { 13.5f, STREET }, { 13.5f, GH + .5f } }, v.at = 0, v.phase = 1;
				if (b >= 0) {
					const Item &q = items[(size_t) b]; std::vector<v2> p; Place h = behind (q, 0); bool ok = q.D ().seat == S_COUNTER && h.ok && route ({ 13.5f, GH + .5f }, h.cx, h.cz, true, p);
					for (int z = q.z - 1; z <= q.z + q.d () && !ok; z++) for (int x = q.x - 1; x <= q.x + q.w () && !ok; x++) ok = z < GH && walk (x, z, true) && route ({ 13.5f, GH + .5f }, x, z, true, p);
					if (ok) v.path.insert (v.path.end (), p.begin (), p.end ());
				}
			}
			i++; continue;
		}
		if (v.phase == 1 || v.phase == 3) {	// aller, revenir
			v.pose = v.good >= 0 && v.phase == 1 ? PO_CARRY : PO_WALK;
			if (!follow (v.p, v.ry, v.path, v.at, v.kind == V_COURIER ? 2.7f : 2.2f, dt, 0)) { i++; continue; }
			if (v.phase == 1) v.phase = 2, v.t = v.kind == V_ELEC ? 7 : v.kind == V_POST ? 2.5f : .7f;
			else if (v.kind == V_COURIER) v.phase = 0, v.t = .7f; else gone = true;
		} else if (v.phase == 0) v.phase = 1, v.at = 0;
		else if (v.phase == 2) {
			v.pose = v.kind == V_POST ? PO_WAVE : PO_WORK; if (v.kind != V_COURIER) v.ry = PI;
			if ((v.t -= dt) <= 0) {
				if (v.kind == V_ELEC) applyGrid (); else if (v.kind == V_COURIER) deliver (v);
				std::vector<v2> p;
				if (v.kind == V_COURIER) { if (v.p.y >= GH || !route (v.p, 13, GH, true, p)) p.clear (); p.push_back ({ 13.5f, STREET }), p.push_back ({ STOP - 1.5f, STREET }); }
				else p = { { v.p.x, STREET }, { v.kind == V_ELEC ? GW + 14.0f : -14.0f, STREET } };
				v.path = p, v.at = 0, v.phase = 3;
			}
		}
		if (gone) visitors.erase (visitors.begin () + (long) i); else i++;
	}
}

void Hall::picket (Worker &w, float dt)	// la grève : devant la porte, avec une pancarte
{
	int i = (int) (&w - staff.data ());
	if (!strike ()) { w.spot = -1, w.task = 0, w.item = -1, w.path.clear (), w.p = { 12.6f, 20.5f }; return; }
	if (w.spot != -9) {
		w.spot = -9, w.item = w.trash = -1, w.task = 0, w.at = 0;
		if (!route (w.p, 12, GH, true, w.path)) w.path.clear (), w.p = { 12.5f, GH + .5f };
		w.path.push_back ({ 12.5f, GH + .9f }), w.path.push_back ({ (i & 1 ? 14.6f + .75f * (float) (i / 2) : 11.4f - .75f * (float) (i / 2)), GH + 1.1f + .35f * (float) (i % 3) });
	}
	w.pose = PO_WALK, w.walk += dt;
	if (follow (w.p, w.ry, w.path, w.at, 1.7f, dt, 0)) w.pose = PO_WAVE, w.ry = 0;
}

// --- les factures -----------------------------------------------------------------------------------------------------

int64_t Hall::rentWeek () const { int n = 0; for (int k = 0; k < NROOMS; k++) if (open (k)) n += ROOMS[k].rent; return (int64_t) ((float) n * CITIES[city].build + .5f); }
int64_t Hall::maintenance () const { float m = 0; for (const Item &q : items) if (q.def >= 0 && q.D ().power > 0) m += (float) (q.rare >= 0 ? 3000 : q.D ().cost) * MAINT; return (int64_t) m; }
int64_t Hall::owed () const { int64_t n = 0; for (int64_t k : due) n += k; for (const Bill &b : bills) n += b.total (); return n; }
int64_t Hall::dayNeed () const { int64_t w = 0; for (auto &q : staff) w += q.wage (); return w + maintenance () + rentWeek () / 7 + (hist.empty () ? (int64_t) (draw () * 12 * KWH) + (int64_t) (cap () * SUBSCRIPTION / 7) : hist.back ().power - maintenance ()); }
int64_t Hall::netOf (const Item &q, bool y) const
{
	if (y) return (int64_t) q.net;
	float m = q.D ().power > 0 ? (float) (q.rare >= 0 ? 3000 : q.D ().cost) * MAINT * std::min (1.0f, t / DAYLEN) : 0, g = 0;
	if (q.shop ()) g = (float) (q.playsToday * goodOf (goodOfItem (q)).cost);
	return (int64_t) ((float) q.today - q.kwh * tariff () - m - g);
}
bool Hall::payBill (int i)
{
	if (i < 0 || (size_t) i >= bills.size ()) return false;
	Bill b = bills[(size_t) i];
	if (money < b.total ()) return why = tr ("Pas assez d'argent."), say (E_NO), false;
	pay (b.total ()), bills.erase (bills.begin () + i);
	if (!b.late) trust++, stat[ST_BILLS]++, addXp (10 + level * 2);
	say (E_PAID, { -1, -1 }, b.total ()), quests_ ();
	return true;
}
void Hall::makeBill ()	// le dimanche soir
{
	Bill b; b.day = day;
	for (int i = 0; i < NBL; i++) b.a[i] = due[i], due[i] = 0;
	if (contracts & CT_INSURE) b.a[BL_INSURE] = b.total () * 3 / 100, d.other -= b.a[BL_INSURE];
	if (!billsN) for (int64_t &k : b.a) k /= 2;	// (Gilda en paie la moitié)
	billsN++, lastBill = b.total (), bills.push_back (b);
	say (E_BILL, { -1, -1 }, b.total ()), tell (TL_BILL);
	if (autoPay || assist) while (!bills.empty () && money >= bills[0].total ()) payBill (0);
}

// --- le jour et la nuit -----------------------------------------------------------------------------------------------

void Hall::econTick (float dt)
{
	if (old) old = false, tell (TL_OLD);
	stepPower (dt), stepVisitors (dt);
	if ((slowT -= dt) > 0) return;
	slowT = 1;
	newGoods ();
	if (assist && gridNext < 0 && grid + 1 < NGRIDS && d.peak > cap () * .85f && money - owed () > GRIDS[grid + 1].cost) askGrid ();
	if (strike ()) tell (TL_STRIKE);
}

void Hall::econNight ()
{
	// ce qui roulait encore est rentré
	for (Visitor &v : visitors) { if (v.kind == V_COURIER) deliver (v); }
	if (gridNext >= 0 && day >= gridDay) applyGrid ();
	for (int g = 0; g < NGOODS; g++) if (cargo[g]) stat[ST_CRATES] += (cargo[g] + CRATE - 1) / CRATE, addStock (g, cargo[g], 0), cargo[g] = 0;
	for (size_t i = 0; i < orders.size ();) if (orders[i].day <= day) { for (int g = 0; g < NGOODS; g++) addStock (g, orders[i].n[g], 0); orders.erase (orders.begin () + (long) i); } else i++;
	visitors.clear (), van = Van (), trip = over = false, heat = 0;
	// ce que la journée a coûté
	int64_t w = 0; if (!strike ()) for (auto &q : staff) w += q.wage ();
	int64_t m = maintenance (), e = (int64_t) (energy + cap () * SUBSCRIPTION / 7), l = rentWeek () / 7;
	due[BL_WAGES] += w, due[BL_POWER] += e, due[BL_MAINT] += m, due[BL_RENT] += l;
	d.wages = w, d.power = e + m, d.rent = l;
	for (Item &q : items) if (q.def >= 0) q.net = (float) netOf (q);
	if ((contracts & CT_GREEN) && rep < 4.8f) rep += .012f;
	for (int g = 0; g < NGOODS; g++) if (active (g)) { float a = (float) soldDay[g] / WEEK[weekday ()] * WEEK[2]; sold[g] = sold[g] > 0 ? sold[g] * .55f + a * .45f : a; }
	if (assist || autoOrder) autoBuy ();
}

void Hall::econMorning ()
{
	for (int &k : soldDay) k = 0;
	for (int i = 0; i < 12; i++) loadY[i] = loadH[i], loadH[i] = 0;
	energy = 0, outSaid = 0, slowT = 0, battery = gadgets & GR_BATTERY ? 40 : 0;
	for (Item &q : items) q.kwh = 0;
	int n = 0; float c = 0;
	for (size_t i = 0; i < pantry.size ();) if (pantry[i].until < day) n += pantry[i].n, c += (float) (pantry[i].n * goodOf (pantry[i].g).cost), pantry.erase (pantry.begin () + (long) i); else i++;
	d.waste = n;
	if (n) { int64_t back = contracts & CT_INSURE ? (int64_t) (c / 2) : 0; money += back, d.other += back; say (E_WASTE, { -1, -1 }, n, (int) back); }
	for (Bill &b : bills) if (day > b.limit () && !b.late) { b.late = true, trust = 0; int64_t k = b.total () / 20; b.a[BL_RENT] += k, d.other -= k; say (E_LATE, { -1, -1 }, b.total ()); }
	if (autoPay || assist) while (!bills.empty () && money >= bills[0].total ()) payBill (0);
	if (weekday () == 0) { std::vector<int> v; for (int g = 0; g < NDISHES; g++) if (active (g)) v.push_back (g); promo = v.size () > 1 && r.f () < .6f ? v[(size_t) r.i ((int) v.size ())] : -1; }
	if (day == 2) tell (TL_POWER);
}

void Hall::migrate ()	// une partie d'avant la refonte : rien ne doit lui tomber dessus
{
	assist = old = true, told = (1u << TL_POWER) | (1u << TL_BILL) | (1u << TL_STOCK) | (1u << TL_STAR2) | (1u << TL_STAR3) | (1u << TL_STAR4), billsN = 1;
	float k = 0; for (int i = 0; i < NROOMS; i++) k += lightKva (i);
	for (const Item &q : items) if (q.def >= 0) k += kvaOf (q.def);
	while (grid + 1 < NGRIDS && cap () < k * 1.05f) grid++;
	int n = 0, m = 0; for (int g = 0; g < NGOODS; g++) m += active (g);
	for (const DaySum &h : hist) n = std::max (n, h.dishes);
	for (int g = 0; g < NGOODS; g++) if (active (g)) { seen |= 1u << g, sold[g] = std::max (6.0f, (float) n / (float) m); pantry.push_back ({ g, (int) (sold[g] * 3), day + std::max (3, goodOf (g).keep) }); }
}

}
