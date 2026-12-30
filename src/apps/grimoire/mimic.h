// mimic.h -- Grimoire : le MJ imite ses personnages. Sa voix de synthèse est transformée au fil de son arrivée : hauteur et
// timbre ensemble (rééchantillonnage), débit (recouvrement de fenêtres), puis grain, tremblement, étouffement et écho.
#pragma once
#include <string>
#include <vector>

namespace gr {
struct Mimicry { const char *name, *help; float pitch, tempo, grit, shake, dull, echo, gain, wpitch, wtempo; };	// wpitch, wtempo : par une voix de femme (0 : pas elle)
const std::vector<Mimicry> &mimicries ();
const Mimicry *mimicry (const std::string &name);	// nullptr : la voix du MJ telle quelle

class Mimic {			// un son mono à 24 kHz, donné par morceaux
public:
	Mimic (const Mimicry *m, bool woman) : m (m), pitch (!m ? 1 : woman ? m->wpitch : m->pitch), tempo (!m ? 1 : woman ? m->wtempo : m->tempo) {}
	std::vector<short> push (const std::vector<short> &in, bool last = false);
private:
	const Mimicry *m;
	float pitch, tempo;
	std::vector<float> raw, x, tail, wet;	// l'arrivée, à la nouvelle hauteur, la fenêtre en cours, ce qui a été dit (pour l'écho)
	double at = 0, pos = 0;			// où en est la lecture de raw, de x
	long n = 0;
	float low = 0, low2 = 0;
	void emit (float v, std::vector<short> &out);
};
}
