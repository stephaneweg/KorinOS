// stage.h -- Grimoire : ce qu'on voit. La scène joue les événements du monde dans l'ordre (marcher, dire, lancer les dés,
// frapper…) ; la caméra, vue du dessus, montre une scène à la fois et défile vers la voisine quand le groupe y passe.
#pragma once
#include <functional>
#include "../korinville/gfx.h"
#include "world.h"
#include "voice.h"

namespace gr {

constexpr int OX = 8, OZ = 5;		// la place de la zone dans le monde de gfx (80 x 72 cases)

struct Vis {			// un personnage à l'écran
	std::string model; std::vector<std::string> held;
	float tall = 1.35f;		// où s'affichent ses points de vie
	kv::v3 p { 0, 0, 0 };
	float face = 0, want = 0, t = 0, once0 = 0, alpha = 1, flash = 0;
	std::string base = "idle", once;	// le clip de fond, le clip joué une fois
	std::vector<Cell> path; float step = 0;
	bool shown = true, seen = false;
	float hp = 1, hpMax = 1, hpAt = -9;
	std::string weapon, got; std::vector<World::Slot> bag, quest; float gotAt = -9;	// ce que montre sa fiche, au rythme de l'image
};
struct Pop { std::string text; kv::v3 p; uint32_t col; float t0, size; };
struct Subtitle { std::string who, text; bool npc = false; float t0 = -99; };
struct DiceShow { std::string who, name, why; std::vector<Die> dice; int total = 0, dc = 0, first = 0; bool ok = false, on = false, attack = false, crit = false; float t0 = 0; };

class Stage
{
public:
	World *w = nullptr;
	Config *cfg = nullptr;
	std::vector<std::string> sounds;	// à jouer

	void reset ();			// une partie s'ouvre
	void update (float dt, float time, bool hurry = false);
	void draw (int fbo, int vw, int vh);
	bool busy () const { return cur.on || !w->ev.empty () || walking (); }
	std::string spot;	// le héros qui a la parole : son cercle au sol
	bool cellAt (float x, float y, Cell &c) const;
	bool walking () const { for (auto &v : vis) if (!v.second.path.empty ()) return true; return false; }
	void skip ();			// passe ce qui se joue (tests, impatience)

	// pour l'interface
	std::map<std::string, Vis> vis;
	std::vector<Pop> pops;
	Subtitle sub;
	DiceShow dice;
	std::vector<std::string> choices;
	std::string toast, banner, endText, turnOf;
	float toastAt = -99, bannerAt = -99, time = 0;
	bool combat = false, quest = false, ended = false;
	std::vector<std::string> order;
	std::string voiceError;
	std::string effect;		// le dernier effet, pour les essais
	int walked = 0;
	bool attract = false;		// l'écran titre : la caméra flotte
	float mouth () const { return sub.npc ? speech::level () : 0; }
	static kv::v3 pos (Cell c) { return { (float) (OX + c.x) + .5f, 0, (float) (OZ + c.y) + .5f }; }

private:
	struct Cur { bool on = false; Ev e; float t = 0, len = 0; bool hit = false; } cur;
	struct Prop { int model; kv::Inst i; float r; };
	struct Lamp { float x, z, r; kv::v3 c; };
	struct Spark { kv::v3 p, v; float life, max, size; uint32_t col; int kind; float grav; };
	std::vector<Prop> props;
	std::vector<Lamp> lamps;
	std::vector<Spark> sparks;
	std::map<std::string, float> opening;	// objet -> 0 fermé … 1 ouvert
	std::map<std::string, float> showing;	// objet, zone révélée -> 0 … 1
	std::string shownArea, light, lightFrom;
	float lightT = 1, shake = 0;
	kv::v3 cam { 0, 0, 0 }, camFrom, camTo;
	float camT = 1;
	std::string camScene;
	kv::Light lit;

	void begin (Ev &e);
	void apply (const Ev &e);
	void buildArea ();
	void aim (bool snap);
	Vis *of (const std::string &id) { auto i = vis.find (id); return i == vis.end () ? nullptr : &i->second; }
	Vis &make (const Actor &a);
	static int clipOf (const Vis &v, const std::string &name);	// le geste propre à son modèle (« dragon_hit »), sinon celui de tous
	void play (Vis &v, const std::string &clip) { v.once = clip, v.once0 = time; }
	void rest (Vis &v, const Actor &a);
	void burst (const std::string &fx, kv::v3 p, float scale = 1);
	float height (Cell c) const;
	kv::Light preset (const std::string &n) const;
};
void stageHooks ();		// les sols et les objets animés du moteur : à appeler avant G.init
int model (const std::string &name);	// -> son rang, -1 : le jeu ne l’a pas

}
