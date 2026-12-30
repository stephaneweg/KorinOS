// game.cpp -- Grimoire : la table. Le tour de parole (le micro n'est ouvert que lorsque le MJ attend), l'écran titre, les
// fiches des joueurs autour de la table et les sous-titres. Le contrat avec la fenêtre est celui de Korinville (game.h).
#include "../korinville/game.h"
#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <algorithm>
#include "../korinville/gfx.h"
#include "../korinville/ui.h"
#include "game.h"

using namespace kv;
namespace gr {

Platform plat;
Table T;
#define EACH(v, list) for (const Val *v = (list).first (); v; v = v->next)
static const uint32_t PC[8] = { 0xf2b84b, 0x5fb4f0, 0xe8735f, 0x86cf6e, 0xc48cf0, 0x5fd3c4, 0xf08cbc, 0xb9c06a };
static const uint32_t INK = 0x17131f, PAPER = 0xf4ead4, DIM = 0xb9adc4;

// --- ouvrir un jeu, une partie ----------------------------------------------------------------------------------------

static void findGames (const std::string &dir, std::vector<std::string> &out)
{
	DIR *d = opendir (dir.c_str ());
	if (!d) return;
	while (dirent *e = readdir (d)) {
		std::string n = e->d_name, p = dir + "/" + n;
		struct stat st;
		if (n[0] == '.') continue;
		if ((n.size () > 5 && !n.compare (n.size () - 5, 5, ".grim")) || !stat ((p + "/game.json").c_str (), &st)) out.push_back (p);
	}
	closedir (d);
	std::sort (out.begin (), out.end ());
}

bool Table::open (const std::vector<std::string> &paths, std::string &err)
{
	master.reset (), speech::hush ();
	auto f = std::make_unique<Files> ();
	for (auto &p : paths) if (!f->add (p, err)) return false;
	auto n = std::make_unique<World> ();
	if (!n->load (*f, err)) return false;
	std::string pak;
	if (!f->read ((*n->game)["models"]["pak"].asStr ("assets/models.pak"), pak)) { err = "les modèles du jeu manquent"; return false; }
	stageHooks ();
	std::string sh;		// (un jeu peut remplacer les sols du moteur)
	static std::string floor;
	if (f->read ("assets/floor.glsl", sh)) floor = sh, gfxFloor = floor.c_str ();
	if (!G.init ((const uint8_t *) pak.data (), pak.size (), err)) return false;
	Quality q;
	q.msaa = host.soft ? 1 : host.modest ? 2 : 4, q.shadow = host.soft ? 1024 : host.modest ? 1536 : 2048, q.bloom = !host.soft;
	if (host.quality >= 0) q.msaa = host.quality >= 2 ? 4 : host.quality ? 2 : 1, q.shadow = host.quality >= 2 ? 2048 : 1024, q.bloom = host.quality > 0, q.scale = host.quality ? 1 : .75f;
	G.setQuality (q);
	world = std::move (n), files = std::move (f);		// (dans cet ordre : le monde garde l'adresse de ses fichiers)
	world->files = files.get ();
	id = (*world->game)["id"].asStr ("jeu");
	save = host.saves + "/" + id + ".json";
	struct stat st;
	hasSave = !stat (save.c_str (), &st);
	heroes.clear ();
	EACH (h, (*world->rules)["heroes"]) if (heroes.size () < 8) heroes.push_back (h->key);
	picked.clear ();
	for (size_t i = 0; i < heroes.size () && i < 2; i++) picked.push_back (heroes[i]);
	backdrop ();
	return true;
}

void Table::backdrop ()	// derrière le titre : la première scène
{
	std::string err;
	screen = TITLE, phase = IDLE;
	world->start ({ heroes[0] }, err);
	stage.w = world.get (), stage.cfg = &cfg;
	stage.reset (), stage.attract = true;
	for (auto &a : world->actors) if (a.kind == "hero") a.hidden = true;
	while (!world->ev.empty () && world->ev.back ().k != E_AREA) world->ev.pop_back ();
}

bool Table::begin (bool resume, std::string &err)
{
	speech::hush ();
	stage.reset (), stage.attract = false;
	if (resume ? !world->resume (save, err) : !world->start (picked, err)) return false;
	if (resume && !world->ended.empty ()) { err = "cette partie est finie"; return false; }
	master = makeMaster (cfg, *world);
	for (auto &a : world->actors) if (a.kind == "hero" && a.voice.empty ()) a.voice = "";
	screen = PLAY, phase = IDLE, active = 1, notice.clear (), stage.voiceError.clear (), log = resume ? "" : "", firstSound = -1;
	{ UsageLock l; usage = Usage (); }
	served.clear (), bags = false;
	journal (std::string (resume ? "— partie reprise" : "— nouvelle partie") + ", maître du jeu : " + master->name () + " —");
	if (!micTried && plat.micOpen) micTried = true, mic = plat.micOpen ();
	std::string who;
	for (Actor *h : world->heroes ()) who += str ("\njoueur %d | %s, %s", h->player, h->name.c_str (), h->role.c_str ());
	tell (resume ? "[La partie reprend après une pause. En deux phrases, rappelle où en est le groupe, puis rends la parole.]" : "[La partie commence. Autour de la table :" + who + "\nOuvre l'aventure : " + (*world->game)["opening"].asStr () + "\nPlante le décor, présente la situation, puis rends la parole.]");
	return true;
}

void Table::tell (const std::string &what)
{
	stage.choices.clear (), notice.clear (), world->waiting.clear (), world->called.clear ();
	asked = now, firstSound = -1, nudged = false;
	master->turn (*world, what);
	phase = MJ;
}

// une parole de joueur, dite ou tapée
void Table::says (int player, const std::string &text)
{
	Actor *h = world->hero (player);
	if (!h || text.empty ()) { phase = IDLE; return; }
	h->spoke++;
	if (world->vote.open && player != world->vote.by) if (int v = World::ballot (text)) {	// un oui ou un non clair : pas besoin du MJ
		stage.sub = { h->name, text, false, now }, journal (h->name + " : " + text);
		ballot (player, v, text);
		return;
	}
	world->heard = text, world->wounded = false, world->speaker = player;
	if (!world->vote.open) world->agreed = false, world->spoken (*h);
	stage.sub = { h->name, text, false, now };
	journal (h->name + " : " + text);
	std::string over = world->handOver (*h), did = world->understand (*h, text);
	if (traceTools && !did.empty ()) printf ("  compris : %s\n", did.c_str ());
	tell (str ("joueur %d | %s a dit : « ", player, h->name.c_str ()) + text + " »" + (over.empty () ? "" : "\n[Le tour précédent est fini, raconte ce qui a suivi : " + over + "]") + (did.empty () ? "" : "\n[Le moteur a déjà fait : " + did + " Ne pas le refaire : en tenir compte et raconter.]"));
}

// une voix : le moteur compte et passe au suivant ; la dernière rend la main au MJ, avec le résultat
void Table::ballot (int player, int voice, const std::string &words)
{
	Reply r;
	std::string what = world->vote.what;
	phase = IDLE;
	if (!world->cast (player, voice, words, r)) { notice = r.err; return; }
	if (!world->vote.open) { tell ("[Vote terminé sur « " + what + " ». Réponse du moteur : " + r.json () + "\nAnnonce le résultat et raconte la suite.]"); return; }
	Actor *n = world->voters ()[0];
	static const char *const ASK[] = { "Et toi, %s ?", "Qu'en dis-tu, %s ?", "%s, ton avis ?", "%s, tu en es ?" };
	Ev &e = world->emit (E_SAY);
	e.text = str (ASK[world->vote.votes.size () & 3], n->name.c_str ()), e.extra = "neutral";
	journal ("MJ : " + e.text), active = n->player;
}

// le MJ a fini sans interroger celui à qui est la parole : le moteur le fait pour lui
bool Table::nudge ()
{
	if (world->turn >= 0 || !world->ended.empty () || world->heroes (true).size () < 2) return false;
	Actor *h = world->hero (world->whoseTurn ());
	if (!h || world->called == h->id) return false;
	static const char *const ASK[] = { "Et toi, %s, que fais-tu ?", "%s, à toi !", "Et %s, pendant ce temps ?", "%s, une idée ?" };
	Ev &e = world->emit (E_SAY);
	e.text = str (world->vote.open ? "%s, tu es d'accord ?" : ASK[world->speeches & 3], h->name.c_str ()), e.extra = "neutral", journal ("MJ : " + e.text);
	return true;
}

void Table::pass ()	// Tab : il n'a rien à dire, au suivant
{
	Actor *h = world->hero (active);
	if (!canTalk () || world->turn >= 0 || !h) return;
	if (world->vote.open) { if (h->player != world->vote.by && !world->vote.votes.count (h->player)) ballot (h->player, 0, ""); return; }
	world->spoken (*h), world->speaker = h->player, world->waiting.clear (), world->called.clear (), active = world->whoseTurn ();
	stage.sounds.push_back ("yourturn");
}

void Table::walk (int x, int y)	// un clic sur la table : le héros qui a la parole y va, seul
{
	Actor *h = world->hero (active);
	if (!canTalk () || world->turn >= 0 || !h || !h->up ()) return;
	world->speaker = h->player;
	std::string r = world->call ("deplacer", str ("{\"case\":[%d,%d],\"qui\":%d}", x, y, active));
	Json j;
	if (!j.d.parse (r.data (), r.size ())) return;
	if (!j->operator[] ("ok").asBool ()) { notice = j->operator[] ("erreur").asStr (); return; }
	notice.clear ();
	if (j->operator[] ("infos").size () || world->turn >= 0) world->spoken (*h), tell ("[" + h->name + " se déplace dans la scène. Réponse du moteur : " + r + "\nRaconte ce qui lui arrive.]");
}

void Table::journal (const std::string &l)
{
	std::string p = host.saves + "/" + id + ".log";
	if (FILE *f = fopen (p.c_str (), "ab")) fprintf (f, "%s\n", l.c_str ()), fclose (f);
}
void Table::account ()
{
	UsageLock l;
	journal (str ("— %s : %ld appels, %ld jetons lus dont %ld en cache, %ld écrits ; %.0f s écoutées, %.0f s dites (%ld caractères)%s —", master ? master->name () : "", usage.calls, usage.in, usage.cached, usage.out, usage.heard, usage.spoken, usage.chars, cfg.priceIn > 0 || cfg.priceStt > 0 || cfg.priceTts > 0 ? str (" ; environ %.3f $", usage.cost (cfg)).c_str () : " ; prix non réglés"));
}
void Table::store () { if (screen == PLAY && phase == IDLE && !world->save (save)) notice = "La sauvegarde a échoué."; hasSave = true; }
void Table::leave () { if (screen != PLAY) return; store (), account (), stopRec (false), speech::hush (), master.reset (), backdrop (); }

// --- le micro ---------------------------------------------------------------------------------------------------------

bool Table::canTalk () const { return screen == PLAY && phase == IDLE && !menu && !stage.busy () && world->ended.empty (); }
void Table::startRec ()
{
	if (!canTalk ()) return;
	if (!mic) { notice = "Pas de micro : appuyez sur Entrée pour écrire."; return; }
	rec.clear (), recT = 0, recPeak = 0, phase = REC, stage.sub = Subtitle ();
	stage.sounds.push_back ("micon");
}
void Table::stopRec (bool send)
{
	if (phase != REC) return;
	phase = IDLE, stage.sounds.push_back ("micoff");
	if (!send || rec.size () < 44100 * 2 * 3 / 10) { rec.clear (); return; }	// (moins de 0,3 s : un appui par erreur)
	ear::hear (ear::to16k (rec));
	std::vector<short> ().swap (rec);		// (rien n'est gardé)
	phase = HEAR;
}
void Table::listen (float dt)
{
	if (!mic || !plat.micRead) return;
	static short b[4096 * 2];
	for (int n; (n = plat.micRead (b, 4096)) > 0;) {	// (lu tout le temps, jeté quand personne n'a la parole)
		if (phase == REC) for (int i = 0; i < n * 2; i++) rec.push_back (b[i]), recPeak = std::max (recPeak, (float) abs (b[i]) / 32768);
		if (n < 4096) break;
	}
	recPeak *= powf (.05f, dt);
	if (phase == REC && (recT += dt) > 20) stopRec (true);
}

// --- chaque image -----------------------------------------------------------------------------------------------------

void Table::update (float dt)
{
	listen (dt);
	if (plat.focused && !plat.focused () && phase == REC) stopRec (true);
	if (plat.lost && plat.lost () && !gpuLost) gpuLost = true, store ();
	stage.update (dt, now, hurry);
	if (screen != PLAY) return;
	world->played += dt;
	if (phase == HEAR) {
		std::string t, e;
		if (ear::result (t, e)) {
			if (!e.empty ()) notice = e, phase = IDLE;
			else if (t.empty ()) notice = "Je n'ai rien entendu. Maintenez Espace en parlant.", phase = IDLE;
			else says (active, t);
		}
	} else if (phase == MJ) {
		size_t before = world->ev.size ();
		master->pump (*world);
		if (std::string m = master->model (); !m.empty () && m != served) served = m, journal ("(modèle : " + m + ")");
		for (size_t i = before; i < world->ev.size (); i++) if (world->ev[i].k == E_SAY) journal ((world->ev[i].who.empty () ? "MJ" : world->actor (world->ev[i].who) ? world->actor (world->ev[i].who)->name : world->ev[i].who) + " : " + world->ev[i].text);
		if (firstSound < 0 && speech::level () > .02f) firstSound = now - asked, journal (str ("(premier son après %.1f s)", firstSound));
		std::string e = master->error ();
		if (!e.empty ()) notice = std::string (master->name ()) + " : " + e + ". R pour réessayer.", failed = true, phase = IDLE, journal ("(" + e + ")");
		else if (!master->busy () && !nudged && (nudged = true, nudge ())) {}
		else if (!master->busy () && !stage.busy ()) {
			phase = IDLE, failed = false;
			if (world->vote.open && world->voters ().empty ()) world->vote = Vote ();	// (les votants sont tombés)
			if (int n = world->whoseTurn ()) active = n;
			stage.sounds.push_back ("yourturn"), store ();
			if (!world->ended.empty ()) account (), remove (save.c_str ()), hasSave = false;
		}
	}
	if (!stage.voiceError.empty ()) notice = stage.voiceError, journal ("(" + stage.voiceError + ")"), stage.voiceError.clear ();
}

void Table::go (const char *dir)	// les flèches : la scène voisine, sans attendre qu'on le dise
{
	if (!canTalk () || world->turn >= 0) return;
	Actor *h = world->hero (active);
	world->vote = Vote (), world->agreed = true;	// (la table a déjà décidé : pas de vote)
	if (h) world->speaker = h->player, world->spoken (*h);
	std::string r = world->call ("deplacer", std::string ("{\"vers\":\"") + dir + "\"}");
	if (!r.compare (0, 11, "{\"ok\":false")) { Json j; if (j.d.parse (r.data (), r.size ())) notice = j->operator[] ("erreur").asStr (); return; }
	tell (str ("[Le groupe%s part vers le %s. Réponse du moteur : ", h ? (" suit " + h->name + " et").c_str () : "", dir) + r + "\nRaconte ce qu'ils découvrent, puis rends la parole.]");
}

void Table::key (int k, unsigned ch, bool down)
{
	constexpr int SPACE = 300 + 0x2C, F2 = 300 + 0x3B;
	if (k == SPACE || (typing.on == false && ch == ' ')) {
		if (typing.on) { if (down) typing.text += ' '; return; }
		if (down && !held) held = true, startRec ();	// (la répétition du clavier est ignorée)
		if (!down) held = false, stopRec (true);
		return;
	}
	if (!down) return;
	if (k == F2) { calib = !calib; return; }
	if (k == K_F9 || k == K_F11) { wantFull = true, full = !full; return; }
	if (typing.on) {
		if (k == K_ENTER) { std::string t = typing.text; typing = Typing (); if (canTalk ()) says (active, t); }
		else if (k == K_ESC) typing = Typing ();
		else if (k == K_BACK) { while (!typing.text.empty ()) { char c = typing.text.back (); typing.text.pop_back (); if ((c & 0xC0) != 0x80) break; } }
		else if (ch >= 32 && typing.text.size () < 300) { if (ch < 0x80) typing.text += (char) ch; else if (ch < 0x800) typing.text += (char) (0xC0 | ch >> 6), typing.text += (char) (0x80 | (ch & 63)); else typing.text += (char) (0xE0 | ch >> 12), typing.text += (char) (0x80 | (ch >> 6 & 63)), typing.text += (char) (0x80 | (ch & 63)); }
		return;
	}
	if (calib) {
		if (k == K_ESC || k == K_ENTER) calib = false, storeConfig ();
		if (k == K_UP || k == K_RIGHT) cfg.margin = std::min (120.0f, cfg.margin + 4);
		if (k == K_DOWN || k == K_LEFT) cfg.margin = std::max (0.0f, cfg.margin - 4);
		return;
	}
	if (screen == TITLE) {
		if (ch >= '1' && ch <= '8' && ch - '1' < heroes.size ()) toggle (ch - '1');
		if (k == K_ENTER) act = NEW;
		if (k == K_ESC) quit = true;
		return;
	}
	if (k == K_ESC) { menu = !menu; return; }
	if (menu) return;
	if (ch >= '1' && ch <= '8' && phase == IDLE && world->hero ((int) (ch - '0'))) { active = (int) (ch - '0'); return; }
	if (k == K_ENTER && canTalk ()) { typing.on = true; return; }
	if ((ch == 'r' || ch == 'R') && failed && phase == IDLE) { failed = false, notice.clear (); if (master->retry ()) phase = MJ; return; }
	if (k == K_TAB) { pass (); return; }
	if (ch == 'i' || ch == 'I') { bags = !(bags || world->played < world->bagsUntil), world->bagsUntil = 0; return; }
	if (world->vote.open && canTalk () && strchr ("oOnN", ch < 128 ? (int) ch : 1) && ch) { if (active != world->vote.by && !world->vote.votes.count (active)) ballot (active, ch == 'o' || ch == 'O' ? 1 : -1, ""); return; }
	if (k == K_UP) go ("nord");
	if (k == K_DOWN) go ("sud");
	if (k == K_LEFT) go ("ouest");
	if (k == K_RIGHT) go ("est");
}
void Table::toggle (size_t i) { auto p = std::find (picked.begin (), picked.end (), heroes[i]); if (p != picked.end ()) { if (picked.size () > 1) picked.erase (p); } else if (picked.size () < 8) picked.push_back (heroes[i]); }
static const char *const VOICES[][2] = { { "", "celle du jeu" }, { "voice_3161", "Baptiste" }, { "voice_3159", "Julien" }, { "fr_marie", "Marie (avec ses émotions)" }, { "voice_592", "Marie (l'autre)" }, { "voice_3137", "Manon" }, { "voice_589", "Léa" }, { "voice_3141", "Camille" } };
const char *Table::voiceName () const { for (auto &v : VOICES) if (cfg.narrator == v[0]) return v[1]; return cfg.narrator.c_str (); }
void Table::nextVoice ()
{
	size_t n = std::size (VOICES), i = 0;
	while (i < n && cfg.narrator != VOICES[i][0]) i++;
	i = i < n ? (i + 1) % n : 0;
	cfg.narrator = VOICES[i][0], storeConfig ();
	if (stage.busy () || !world) return;	// (le MJ parle : la suite se dira avec la nouvelle voix)
	std::string v = i ? VOICES[i][0] : (*world->game)["voice"].asStr ("fr_marie");
	if (std::count (v.begin (), v.end (), '_') < 2 && !isdigit ((unsigned char) v.back ())) v += "_neutral";
	if (sample) speech::drop (sample);
	sample = speech::say ("Bonsoir ! Installez-vous, l'aventure commence !", v);
	if (sample) speech::play (sample);
}
std::vector<std::string> Table::brains () const
{
	std::vector<std::string> l;
	if (!claudeCli ().empty ()) l.push_back ("claude-code");
	if (!cfg.mistralKey.empty ()) l.push_back ("mistral");
	if (!cfg.claudeKey.empty ()) l.push_back ("claude");
	l.push_back ("conteur");
	return l;
}
void Table::storeConfig () { spit (host.saves + "/config.ini", cfg.ini (!vault)); }

// --- l'interface ------------------------------------------------------------------------------------------------------

static void plate (float x, float y, float w, float h, float a = .82f, float r = 14) { U.shadow (x, y, w, h, r, 14, .35f * a); U.rect (x, y, w, h, r, INK, a, 0x241c30); }

static bool push (float x, float y, float w, float h, const std::string &l) { return U.button (x, y, w, h, l, 0x8a5a2b); }

// ce qui se lit des deux longs côtés de la table : dessiné en bas, puis tourné d'un demi-tour pour l'autre côté
template<class F> static void sides (bool both, F f)
{
	f ();
	if (!both) return;
	size_t m = U.mark ();
	f ();
	U.turn (m, U.w / 2, U.h / 2, 2);
}

void Table::slot (float x, float y, float z, const World::Slot *s, int look, float pop)
{
	U.rect (x, y, z, z, z * .22f, look == 1 ? 0x57431f : look == 2 ? 0x2c4458 : look == 3 ? 0x6b2b30 : 0x3a3046, s ? 1 : .55f);
	if (look) U.border (x, y, z, z, z * .22f, 1.5f, look == 1 ? 0xe8b64a : look == 2 ? 0x7fd0f0 : 0xff8a7a, .9f);
	if (!s) return;
	const char *ic = (*world->rules)["items"][s->id.c_str ()]["icon"].asStr ();
	if (int m = *ic ? model (ic) : -1; m >= 0) U.icon (m, x + z / 2, y + z / 2, z * .94f * pop);
	else U.text (x + z / 2, y + z * .68f, z * .5f, world->itemName (s->id).substr (0, 1), PAPER, CENTER);
	if (s->n > 1) U.text (x + z - 2, y + z - 2, z * .42f, str ("%d", s->n), PAPER, RIGHT, kv::BODY, 1, INK, 2.5f);
}
void Table::cards ()
{
	// 1 en bas à gauche, 2 en face, 3 en bas à droite, 4 en face…, puis les petits côtés
	std::vector<Actor *> hs = world->heroes ();
	float M = cfg.margin + 14, W = 214, H = 104;
	for (Actor *h : hs) {
		int s = h->player - 1;
		bool top = s < 6 ? s & 1 : s == 7;
		size_t m = U.mark ();
		float x = s < 2 ? M : s < 4 ? U.w - M - W : s < 6 ? M : U.w - M - W, y = U.h - M - H - (s >= 4 ? H + 12 : 0);
		if (!cfg.turned && top) y -= (H + 10) * (s >= 4 ? 2 : 1);	// (sans texte tourné : tout le monde du même côté)
		Vis *v = stage.vis.count (h->id) ? &stage.vis[h->id] : nullptr;
		bool sel = h->player == active && (phase == IDLE || phase == REC || phase == HEAR), turn = stage.turnOf == h->id;
		float hp = v ? v->hp : (float) h->hp, mx = v ? v->hpMax : (float) h->hpMax;
		bool up = h->up () || (v && v->hp >= 1);	// (la fiche suit ce que l'image a déjà montré, pas l'état en avance)
		uint32_t c = PC[s & 7];
		plate (x, y, W, H, up ? .84f : .62f);
		if (sel || turn) U.border (x - 2, y - 2, W + 4, H + 4, 16, turn && !sel ? 1.5f : 3, c, sel ? .75f + .25f * sinf (now * 5) : .6f);
		U.icon (model (h->model), x + 34, y + 35, 62, 0, up ? 1 : .5f, !up);
		U.rect (x + 6, y + 6, 20, 20, 10, c), U.text (x + 16, y + 21, 14, str ("%d", h->player), INK, CENTER);
		U.fit (x + 70, y + 23, 17, W - 80, h->name, up ? PAPER : 0x9a90a5);
		U.bar (x + 70, y + 32, W - 84, 11, mx > 0 ? hp / mx : 0, hp * 4 <= mx ? 0xe0503f : hp * 2 <= mx ? 0xe6a23c : 0x6cc265, 0x3a3046);
		U.text (x + W - 14, y + 58, 12, str ("%d/%d", (int) hp, (int) mx), DIM, RIGHT);
		float rx = x + 70;
		for (auto &r : h->res) { const Val &d = (*world->rules)["resources"][r.first.c_str ()]; for (int i = 0; up && i < r.second && i < 6; i++) U.rect (rx, y + 50, 9, 9, 4.5f, (uint32_t) strtoul (d["color"].asStr ("7fb2ff"), nullptr, 16)), rx += 12; }
		if (!up) U.text (x + 70, y + 60, 12, h->dead ? "Mort" : "À terre", 0xff8a7a);
		else if (!h->conditions.empty ()) U.text (rx + 2, y + 59, 11, (*world->rules)["conditions"][h->conditions[0].c_str ()]["name"].asStr (), 0xd8b0ff);
		if (v) {	// en main, le sac, puis ce qui sert à la quête
			float z = 25, sx = x + 8, sy = y + 73;
			auto pop = [&] (const std::string &i) { float t = now - v->gotAt; return i == v->got && t < .6f ? 1 + .5f * sinf (t * 5.236f) : 1; };
			World::Slot arm { v->weapon, 1 };
			slot (sx, sy, z, v->weapon.empty () ? nullptr : &arm, 1), sx += z + 6;
			int lim = world->bagSize () ? world->bagSize () : (int) v->bag.size (), free = 7 - std::max (lim, (int) v->bag.size ());
			for (int i = 0; i < std::min (6, std::max (lim, (int) v->bag.size ())); i++, sx += z + 2) slot (sx, sy, z, i < (int) v->bag.size () ? &v->bag[(size_t) i] : nullptr, i < lim ? 0 : 3, i < (int) v->bag.size () ? pop (v->bag[(size_t) i].id) : 1);
			sx += 4;
			int q = (int) v->quest.size (), show = free < 1 ? 0 : q > free - 1 ? std::max (0, free - 2) : q;
			for (int i = 0; i < show; i++, sx += z + 2) slot (sx, sy, z, &v->quest[(size_t) i], 2, pop (v->quest[(size_t) i].id));
			if (q > show) U.text (sx + 1, sy + 18, 13, str ("+%d", q - show), 0x7fd0f0);
		}
		if (top && cfg.turned) U.turn (m, U.w / 2, U.h / 2, 2);
	}
}

void Table::overlay ()
{
	auto W = [&] (v3 p) { v2 q = G.project (p); return v2 { q.x / U.s, q.y / U.s }; };
	for (auto &k : stage.vis) {	// les barres de vie, en combat ou juste après un coup
		Vis &v = k.second;
		Actor *a = world->actor (k.first);
		if (!a || !v.shown || v.hp <= 0 || !(stage.combat || now - v.hpAt < 2) || a->side == "neutral") continue;
		v2 p = W (cfg.above () ? v3 { v.p.x, v.p.y + v.tall * .6f, v.p.z - (a->big ? 1.1f : .62f) } : v3 { v.p.x, v.p.y + v.tall - .1f, v.p.z });	// (du dessus : au bord de la tête, pas dessus)
		float bw = a->big ? 70 : 24;
		U.rect (p.x - bw, p.y - 4, bw * 2, 8, 4, INK, .8f), U.rect (p.x - bw + 2, p.y - 2, (bw * 2 - 4) * std::max (.05f, v.hp / v.hpMax), 4, 2, a->side == "foes" ? 0xe0503f : 0x6cc265);
		if (a->side == "foes") U.text (p.x, p.y - 8, 12, a->name, PAPER, CENTER, BODY, .95f, INK, 2);
	}
	if (cfg.above ()) for (Actor *h : world->heroes ()) if (stage.vis.count (h->id)) if (Vis *v = &stage.vis[h->id]; v->shown) {	// (du dessus on ne voit que des têtes : chacun retrouve son numéro)
		v2 p = W ({ v->p.x + .36f, v->p.y + .1f, v->p.z + .42f });
		U.pie (p.x, p.y, 10, 1, INK, .85f), U.pie (p.x, p.y, 8.5f, 1, PC[(h->player - 1) & 7]), U.text (p.x, p.y + 4.5f, 12, str ("%d", h->player), INK, CENTER);
	}
	for (auto &q : stage.pops) { float t = now - q.t0; v2 p = W (q.p); U.text (p.x, p.y - 34 * sqrtf (t), q.size, q.text, q.col, CENTER, kv::TITLE, clampf ((1.5f - t) * 2.5f, 0, 1), INK, 3); }
	if (stage.dice.on) {
		DiceShow &d = stage.dice;
		float t = now - d.t0, k = clampf ((t - .9f) * 5, 0, 1), a = clampf (((d.attack ? 2.0f : 2.6f) - t) * 5, 0, 1);
		int show = d.first ? d.first : d.dice.empty () ? d.total : d.dice[0].value;
		v2 p = W ({ G.view.at.x, 2.2f, G.view.at.z + .6f });
		if (k > 0) U.text (p.x, p.y + 13, 38, str ("%d", show), 0xffffff, CENTER, kv::TITLE, k * a, INK, 4);
		sides (cfg.turned, [&] {
			float y = U.h / 2 + 74;
			std::string head = (d.who.empty () ? "" : d.who + " — ") + d.name, tot = d.dc ? str ("%d contre %d", d.total, d.dc) : str ("Total : %d", d.total);
			float w = std::max (240.0f, std::max (U.width (head, 17), U.width (d.why, 13)) + 44);
			plate (U.w / 2 - w / 2, y, w, d.why.empty () ? 64 : 82, .86f * a);
			U.text (U.w / 2, y + 24, 17, head, PAPER, CENTER, BODY, a);
			if (!d.why.empty ()) U.text (U.w / 2, y + 43, 13, d.why, DIM, CENTER, BODY, a);
			float yy = y + (d.why.empty () ? 48 : 67);
			if (k > 0) U.text (U.w / 2, yy, 17, tot + (d.dc ? d.crit ? " : critique !" : d.ok ? (d.attack ? " : touché" : " : réussi") : (d.attack ? " : manqué" : " : raté") : ""), !d.dc ? PAPER : d.ok ? 0x9be08a : 0xff8a7a, CENTER, BODY, k * a);
		});
	}
}

void Table::hud ()
{
	stage.spot = canTalk () || phase == REC || phase == HEAR ? world->hero (active) ? world->hero (active)->id : "" : "";
	overlay ();
	cards ();
	float M = cfg.margin + 14, cw = std::min (U.w - 2 * (M + 214 + 24), 720.0f), cx = U.w / 2;
	bool both = cfg.turned;
	sides (both, [&] {	// au milieu de chaque long côté : le sous-titre, ou à qui est la parole
		float y = U.h - M;
		Actor *h = world->hero (active);
		bool mine = canTalk () || phase == REC || phase == HEAR;
		const Vote &V = world->vote;
		bool vote = V.open && active != V.by && !V.votes.count (active);
		if (typing.on) {
			plate (cx - cw / 2, y - 62, cw, 62);
			U.text (cx - cw / 2 + 20, y - 40, 13, (h ? h->name : "") + " dit :", PC[(active - 1) & 7]);
			U.fit (cx - cw / 2 + 20, y - 17, 18, cw - 40, typing.text + (fmodf (now, 1) < .5f ? "|" : " "), PAPER);
		} else if (mine && h && world->ended.empty ()) {
			std::string t = phase == REC ? h->name + " parle…" : phase == HEAR ? "J'écoute…" : h->name + (vote ? ", d'accord ?" : ", à toi !");
			std::string s = phase == REC ? "Relâcher Espace pour finir" : phase == HEAR ? "" : vote ? mic && !cfg.mistralKey.empty () ? "Espace pour répondre, ou O pour oui, N pour non" : "O pour oui, N pour non, Entrée pour écrire" : mic && !cfg.mistralKey.empty () ? "Maintenir Espace pour parler, Tab pour passer" : "Entrée pour écrire, Tab pour passer";
			float w = std::max (U.width (t, 22), U.width (s, 13)) + 90;
			plate (cx - w / 2, y - 62, w, 62);
			uint32_t c = PC[(active - 1) & 7];
			float r = phase == REC ? 10 + 9 * std::min (1.0f, recPeak * 3) : 9 + 1.5f * sinf (now * 4);
			U.pie (cx - w / 2 + 34, y - 31, r, 1, phase == REC ? 0xff5a4a : c);
			if (phase == REC) U.pie (cx - w / 2 + 34, y - 31, 25, 1 - recT / 20, 0xff5a4a, .8f, 22);
			U.text (cx + 14, y - (s.empty () ? 24 : 33), 22, t, PAPER, CENTER);
			U.text (cx + 14, y - 13, 13, s, DIM, CENTER);
			y -= 72;
			if (V.open) {	// la proposition, et la voix de chacun
				Actor *by = world->hero (V.by);
				std::string t2 = (by ? by->name : "") + " propose : " + V.what;
				auto hs = world->heroes (true);
				float ww = std::min (cw, std::max (U.width (t2, 17) + 48, (float) hs.size () * 122 + 24)), x0 = cx - (float) hs.size () * 61;
				plate (cx - ww / 2, y - 66, ww, 66, .86f);
				U.fit (cx - std::min (ww - 48, U.width (t2, 17)) / 2, y - 42, 17, ww - 48, t2, PAPER);
				for (size_t i = 0; i < hs.size (); i++) {
					auto q = V.votes.find (hs[i]->player);
					int k = hs[i]->player == V.by ? 1 : q == V.votes.end () ? 2 : q->second;
					float x = x0 + (float) i * 122 + 8;
					U.pie (x + 6, y - 20, 6, 1, k == 1 ? 0x6cc265 : k == -1 ? 0xe0503f : k ? 0x5a5066 : 0x9a90a5);
					U.fit (x + 17, y - 15, 13, 98, hs[i]->name + (k == 1 ? " : oui" : k == -1 ? " : non" : k ? "" : " : —"), k == 2 ? DIM : PAPER);
				}
			} else if (!stage.choices.empty () && phase == IDLE) {
				float hh = (float) stage.choices.size () * 26 + 18;
				float ww = 0;
				for (auto &k : stage.choices) ww = std::max (ww, U.width (k, 16));
				ww = std::min (cw, ww + 60);
				plate (cx - ww / 2, y - hh, ww, hh, .78f);
				for (size_t i = 0; i < stage.choices.size (); i++) U.pie (cx - ww / 2 + 22, y - hh + 21 + (float) i * 26, 3.5f, 1, 0xe8b64a), U.fit (cx - ww / 2 + 36, y - hh + 27 + (float) i * 26, 16, ww - 52, stage.choices[i], PAPER);
			}
		} else if (phase == MJ || stage.busy () || !world->ended.empty ()) {
			bool fresh = !stage.sub.text.empty () && (stage.busy () || now - stage.sub.t0 < 6 || !world->ended.empty ());
			if (fresh) {
				float hh = U.para (0, 0, cw - 48, 20, stage.sub.text, 0, CENTER, false, 5) + (stage.sub.who.empty () ? 22 : 44);
				plate (cx - cw / 2, y - hh, cw, hh);
				if (!stage.sub.who.empty ()) U.text (cx, y - hh + 25, 15, stage.sub.who, 0xe8b64a, CENTER);
				U.para (cx - cw / 2 + 24, y - hh + (stage.sub.who.empty () ? 9 : 31), cw - 48, 20, stage.sub.text, PAPER, CENTER, true, 5);
				y -= hh + 8;
			}
			if (phase == MJ && master && master->busy () && !stage.busy ()) {
				float w = 210;
				plate (cx - w / 2, y - 34, w, 34, .7f, 17);
				U.text (cx - 10, y - 12, 14, "Le maître du jeu réfléchit", DIM, CENTER);
				for (int i = 0; i < 3; i++) U.pie (cx + w / 2 - 34 + (float) i * 8, y - 16, 2.4f, 1, 0xe8b64a, .35f + .65f * std::max (0.0f, sinf (now * 5 - (float) i)));
			}
		}
	});
	if (bags || world->played < world->bagsUntil) sides (both, [&] {	// les sacs : ce que chacun a en main, puis le reste, avec les noms
		std::vector<Actor *> hs = world->heroes ();
		float bw = std::min (820.0f, U.w - 2 * M - 20), rh = std::min (46.0f, 212.0f / (float) hs.size ()), x = cx - bw / 2, y = U.h / 2 + 8, z = std::min (32.0f, rh - 4);
		int lim = std::max (4, world->bagSize ());
		float cw = (bw - 270) / (float) lim;
		std::vector<std::pair<Actor *, World::Slot>> quest;
		for (Actor *h : hs) for (auto &s : world->bag (*h, true)) quest.push_back ({ h, s });
		plate (x, y, bw, rh * (float) hs.size () + (quest.empty () ? 16 : 54), .94f);
		auto one = [&] (float px, float py, const World::Slot *s, int look, float w) { slot (px, py + (rh - z) / 2, z, s, look); if (s) U.fit (px + z + 5, py + rh / 2 + 5, 13, w - z - 10, world->itemName (s->id), look == 1 ? 0xffdf94 : PAPER); };
		for (size_t i = 0; i < hs.size (); i++) {
			float yy = y + 8 + rh * (float) i;
			World::Slot arm { hs[i]->weapon, 1 };
			auto b = world->bag (*hs[i]);
			U.pie (x + 22, yy + rh / 2, 7, 1, PC[(hs[i]->player - 1) & 7]);
			U.fit (x + 36, yy + rh / 2 + 6, 16, 74, hs[i]->name, PAPER);
			one (x + 118, yy, hs[i]->weapon.empty () ? nullptr : &arm, 1, 140);
			for (int k = 0; k < lim; k++) one (x + 264 + cw * (float) k, yy, k < (int) b.size () ? &b[(size_t) k] : nullptr, 0, cw);
			if ((int) b.size () > lim) U.text (x + bw - 8, yy + rh / 2 + 5, 13, str ("+%d", (int) b.size () - lim), 0xff8a7a, RIGHT);
		}
		if (!quest.empty ()) {
			float yy = y + 8 + rh * (float) hs.size (), qw = (bw - 90) / (float) std::max<size_t> (4, quest.size ());
			U.text (x + 16, yy + 24, 14, "Quête", 0x7fd0f0);
			for (size_t i = 0; i < quest.size (); i++) {
				float px = x + 74 + qw * (float) i;
				slot (px, yy + 4, 30, &quest[i].second, 2);
				U.fit (px + 35, yy + 18, 12, qw - 40, world->itemName (quest[i].second.id), PAPER), U.fit (px + 35, yy + 32, 11, qw - 40, quest[i].first->name, DIM);
			}
		}
	});
	float b = now - stage.bannerAt;	// le nom du lieu
	if (b < 3) { float a = std::min (1.0f, std::min (b * 3, (3 - b) * 1.5f)); sides (both, [&] { U.text (cx, U.h / 2 + (both ? 190 : -110), 44, stage.banner, 0xffeec2, CENTER, kv::TITLE, a, INK, 5); }); }
	float t = now - stage.toastAt;
	if (t < 4.5f && !stage.toast.empty ()) sides (both, [&] { float a = std::min (1.0f, (4.5f - t) * 2), w = U.width (stage.toast, 16) + 44, x = U.w - M - w, y = U.h - M - 104 - 50; plate (x, y, w, 36, .85f * a, 18); U.text (x + w / 2, y + 24, 16, stage.toast, 0xffdf94, CENTER, BODY, a); });
	if (!notice.empty ()) { float w = std::min (U.w - 2 * M, U.width (notice, 14) + 40); plate (cx - w / 2, U.h / 2 - 17, w, 34, .92f, 17); U.fit (cx, U.h / 2 + 5, 14, w - 30, notice, 0xffc6a0, CENTER); }
	if (!world->ended.empty () && phase == IDLE) {
		plate (cx - 260, U.h / 2 - 110, 520, 220, .92f, 20);
		U.text (cx, U.h / 2 - 62, 34, (*world->game)["endings"][world->ended.c_str ()]["title"].asStr ("Fin"), 0xffdf94, CENTER, kv::TITLE);
		U.para (cx - 225, U.h / 2 - 42, 450, 16, stage.endText, PAPER, CENTER, true, 4);
		if (push (cx - 90, U.h / 2 + 54, 180, 40, "Retour au titre")) act = HOME;
	}
	if (!menu && canTalk () && world->turn < 0 && !U.over && U.area (0, 0, U.w, U.h)) { Cell c; if (stage.cellAt (U.mx * U.s, U.my * U.s, c)) walk (c.x, c.y); }
	if (menu) {
		U.rect (0, 0, U.w, U.h, 0, INK, .55f);
		plate (cx - 200, U.h / 2 - 212, 400, 546, .96f, 20);
		U.text (cx, U.h / 2 - 148, 28, "Pause", 0xffdf94, CENTER, kv::TITLE);
		U.fit (cx, U.h / 2 + 322, 12, 370, std::string ("Maître du jeu : ") + (master ? master->name () : "") + (served.empty () ? "" : " (" + served + ")") + "   ·   I : les sacs", DIM, CENTER);
		float y = U.h / 2 - 126;
		if (push (cx - 150, y, 300, 40, "Reprendre")) menu = false;
		auto level = [&] (const char *n, int &v, float yy) { U.text (cx - 150, yy + 22, 15, n, PAPER); if (push (cx + 30, yy, 34, 30, "-")) v = std::max (0, v - 1), storeConfig (); U.text (cx + 90, yy + 22, 16, str ("%d", v), PAPER, CENTER); if (push (cx + 116, yy, 34, 30, "+")) v = std::min (10, v + 1), storeConfig (); };
		level ("Volume du MJ", cfg.volume, y + 54), level ("Musique", cfg.music, y + 90), level ("Effets", cfg.sound, y + 126);
		if (push (cx - 150, y + 170, 300, 36, cfg.turned ? "Textes : des deux côtés" : "Textes : d'un seul côté")) cfg.turned = !cfg.turned, storeConfig ();
		if (push (cx - 150, y + 214, 300, 36, std::string ("Voix du MJ : ") + voiceName ())) nextVoice ();
		if (push (cx - 150, y + 258, 300, 36, cfg.mimic == 1 ? "Personnages : le MJ les imite" : cfg.mimic ? "Personnages : à deux voix" : "Personnages : chacun sa voix")) cfg.mimic = (cfg.mimic + 1) % 3, storeConfig ();
		if (push (cx - 150, y + 302, 300, 36, !cfg.above () ? "Vue : inclinée" : cfg.fov > 0 ? "Vue : dessus, perspective" : "Vue : dessus, à plat")) {	// (perspective, à plat, inclinée)
			if (!cfg.above ()) cfg.view = 85, cfg.fov = 38;
			else if (cfg.fov > 0) cfg.fov = 0;
			else cfg.view = 58;
			storeConfig ();
		}
		if (push (cx - 150, y + 346, 300, 36, "Mire du projecteur")) menu = false, calib = true;
		if (push (cx - 150, y + 390, 300, 40, "Sauver et quitter")) menu = false, act = HOME;
	}
}

void Table::title ()
{
	const Val &g = *world->game;
	float cx = U.w / 2, M = cfg.margin;
	U.fade (0, 0, U.w, 260, INK, .75f, 0), U.fade (0, U.h - 380, U.w, 380, INK, 0, .88f);
	U.text (cx, M + 96, 64, g["title"].asStr (), 0xffe7b0, CENTER, kv::TITLE, 1, INK, 6);
	U.text (cx, M + 130, 18, g["subtitle"].asStr (), PAPER, CENTER, BODY, .9f, INK, 2);
	if (gameList.size () > 1) for (size_t i = 0; i < gameList.size (); i++) { std::string n = gameList[i].substr (gameList[i].rfind ('/') + 1); if (push (M + 20, M + 20 + (float) i * 40, 170, 32, n.c_str ())) act = GAME, actArg = i; }
	size_t n = heroes.size ();
	float w = std::min (168.0f, (U.w - 2 * M - 40) / (float) n), x0 = cx - w * (float) n / 2, y = U.h - M - 318;
	U.text (cx, y - 14, 16, "Qui joue ? Cliquez sur les héros, dans l'ordre des joueurs", PAPER, CENTER, BODY, 1, INK, 2);
	for (size_t i = 0; i < n; i++) {
		const Val &h = (*world->rules)["heroes"][heroes[i].c_str ()];
		float x = x0 + w * (float) i + 5, ww = w - 10;
		auto p = std::find (picked.begin (), picked.end (), heroes[i]);
		bool on = p != picked.end ();
		plate (x, y, ww, 196, on ? .92f : .6f);
		size_t k = (size_t) (p - picked.begin ());
		if (on) U.border (x, y, ww, 196, 14, 3, PC[k & 7]);
		U.icon (model (h["model"].asStr ()), x + ww / 2, y + 66, 122, 0, on ? 1 : .55f, !on);
		if (on) U.rect (x + 10, y + 10, 26, 26, 13, PC[k & 7]), U.text (x + 23, y + 29, 17, str ("%d", (int) k + 1), INK, CENTER);
		U.fit (x + ww / 2, y + 144, 18, ww - 16, h["name"].asStr (), PAPER, CENTER);
		U.fit (x + ww / 2, y + 162, 13, ww - 16, h["role"].asStr (), DIM, CENTER);
		U.fit (x + ww / 2, y + 181, 12, ww - 16, h["trait"].asStr (), DIM, CENTER);
		if (U.area (x, y, ww, 196)) toggle (i);
	}
	y = U.h - M - 100;
	if (hasSave) { if (push (cx - 250, y, 240, 46, "Reprendre la partie")) act = RESUME; if (push (cx + 10, y, 240, 46, "Nouvelle partie")) act = NEW; }
	else if (push (cx - 130, y, 260, 46, "Commencer l'aventure")) act = NEW;
	std::string p = cfg.provider (), s;
	std::vector<std::string> l = brains ();
	auto label = [] (const std::string &b) { return b == "mistral" ? "Mistral" : b == "claude" ? "Claude (clé d'API)" : b == "claude-code" ? "Claude Code (votre compte)" : "le conteur (sans réseau)"; };
	if (push (cx - 190, U.h - M - 46, 380, 28, (std::string ("Maître du jeu : ") + label (p) + (l.size () > 1 ? "   >" : "")).c_str ()) && l.size () > 1) cfg.brain = l[(size_t) (std::find (l.begin (), l.end (), p) - l.begin () + 1) % l.size ()], storeConfig ();
	if (p == "conteur" && l.size () == 1) s = "pour un vrai MJ : le paquet claude-code, ou une clé dans " + host.saves + "/config.ini   ·   ";
	else if (cfg.mistralKey.empty () && p != "conteur") s = "sans voix ni micro : il manque la clé Mistral (" + host.saves + "/config.ini)   ·   ";
	U.fit (cx, U.h - M - 4, 12, U.w - 60, s + "F2 mire du projecteur, F9 plein écran", DIM, CENTER);
	if (!notice.empty ()) U.text (cx, U.h / 2 - 40, 17, notice, 0xffb090, CENTER, BODY, 1, INK, 3);
}

void Table::pattern ()	// la mire : le bord utile, les diagonales, le centre
{
	float m = cfg.margin;
	U.rect (0, 0, U.w, U.h, 0, 0x101018);
	for (int i = 0; i <= 16; i++) U.line (m + (U.w - 2 * m) * (float) i / 16, m, m + (U.w - 2 * m) * (float) i / 16, U.h - m, 1, 0x4a5a80);
	for (int i = 0; i <= 9; i++) U.line (m, m + (U.h - 2 * m) * (float) i / 9, U.w - m, m + (U.h - 2 * m) * (float) i / 9, 1, 0x4a5a80);
	U.border (m, m, U.w - 2 * m, U.h - 2 * m, 0, 4, 0xffffff), U.line (m, m, U.w - m, U.h - m, 1.5f, 0xffcc55), U.line (U.w - m, m, m, U.h - m, 1.5f, 0xffcc55), U.pie (U.w / 2, U.h / 2, U.h / 2 - m, 1, 0xffcc55, 1, U.h / 2 - m - 2);
	sides (true, [&] { U.text (U.w / 2, U.h / 2 + 90, 20, str ("Marge : %d points. Flèches pour régler, Entrée pour garder.", (int) m), 0xffffff, CENTER, BODY, 1, 0x101018, 5); });
}

void Table::frame (int w, int h, double t, int fbo)
{
	float dt = clampf ((float) (t - last), 0, .1f);
	last = t, now = (float) t;
	U.begin (w, h, now, 1, mx, my);
	G.thumbBudget = host.soft ? 1 : 4;
	if (error.empty ()) {
		update (dt);
		stage.draw (fbo, w, h);
		if (calib) pattern ();
		else if (screen == TITLE) title ();
		else hud ();
	} else { glClearFbo (fbo, w, h); U.para (40, 60, U.w - 80, 20, error, 0xffffff, LEFT, true, 8); }
	U.end (fbo);
	std::string e;
	Act a = act;
	act = NONE;
	if (a == NEW || a == RESUME) { if (!begin (a == RESUME, e)) { backdrop (), notice = e; } }
	else if (a == HOME) leave ();
	else if (a == GAME) { std::vector<std::string> l { gameList[actArg] }; l.insert (l.end (), plat.mods.begin (), plat.mods.end ()); if (!open (l, e)) error = e; }
}

}

// --- le contrat de la fenêtre (../korinville/game.h) ------------------------------------------------------------------

#include <GLES3/gl3.h>
namespace gr { void Table::glClearFbo (int fbo, int w, int h) { glBindFramebuffer (GL_FRAMEBUFFER, (GLuint) fbo), glViewport (0, 0, w, h), glClearColor (.09f, .07f, .12f, 1), glClear (GL_COLOR_BUFFER_BIT); } }

namespace kv {
using gr::T;

bool gameInit (const GameHost &h, std::string &err)
{
	T.host = h;
	mkdir (h.saves.c_str (), 0755);
	std::string s, f;
	if (gr::slurp (h.saves + "/config.ini", s)) T.cfg.parse (s);
	if (gr::plat.keys && gr::plat.keys (s)) T.vault = true, T.cfg.parse (s);
	if (!gr::slurp (h.data + "/font.bin", f) || !U.init ((const uint8_t *) f.data (), f.size (), err)) { err = "font.bin manque"; return false; }
	struct stat st;
	if (stat ((h.saves + "/config.ini").c_str (), &st)) T.storeConfig ();	// (un modèle à remplir)
	else if (T.vault) T.storeConfig ();					// (les clés quittent le fichier)
	std::vector<std::string> g = gr::plat.games;
	gr::findGames (h.data + "/games", T.gameList), gr::findGames (h.saves + "/games", T.gameList);
	if (g.empty ()) { if (T.gameList.empty ()) { err = "aucun jeu : les fichiers .grim vont dans " + h.saves + "/games"; return false; } g.push_back (T.gameList[0]); }
	g.resize (1), g.insert (g.end (), gr::plat.mods.begin (), gr::plat.mods.end ());
	if (!T.open (g, err)) return false;
	gr::speech::start (T.cfg), gr::ear::start (T.cfg);
	return true;
}
void gameMouse (float x, float y) { T.mx = x, T.my = y; }
void gameButton (int b, bool d) { if (b == 0) { if (d) U.pressed = true; else U.released = true; U.down = d; } }
void gameWheel (float n) { U.wheel += n; }
void gameKey (int k, unsigned c, bool d) { if (T.error.empty ()) T.key (k, c, d); }
void gameFrame (int w, int h, double t, int fbo) { if (w > 15 && h > 15) T.frame (w, h, t, fbo); }
void gameCaps (float) {}
void gameSave () { if (T.screen == gr::Table::PLAY && T.phase == gr::Table::IDLE) T.store (); }
bool gameQuit () { return T.quit; }
bool gameFullscreen (bool &on) { if (!T.wantFull) return false; T.wantFull = false, on = T.full; return true; }
GameMood gameMood ()
{
	GameMood m { 0, 0, T.cfg.sound, T.cfg.music, T.screen == gr::Table::TITLE, 1, 0 };
	m.busy = T.stage.combat ? 1 : 0;
	if (T.world) m.night = (float) (*T.world->game)["lights"][T.world->light.c_str ()]["gloom"].asDouble ();
	return m;
}
std::vector<std::string> &gameSounds () { return T.stage.sounds; }
int gameSelftest (std::string &r) { return gr::selftest (T, r); }
}
