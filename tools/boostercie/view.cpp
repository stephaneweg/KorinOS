// view.cpp -- regarde des modèles sur le banc d'essai : view pak sortie.ppm demi écart yaw modèle[:variante]...
#include "../korinville/host_egl.h"
#include "../korinville/gfx.h"
#include <string.h>
using namespace kv;
int main (int n, char **a)
{
	const int W = 1400, H = 800;
	if (n < 7 || !hostGL (W, H)) return 1;
	auto pak = hostFile (a[1]); std::string e;
	if (!G.init (pak.data (), pak.size (), e)) return puts (e.c_str ()), 1;
	std::vector<uint8_t> c ((size_t) (MAPW * MAPH * 4)), f ((size_t) (MAPW * MAPH * FINE * FINE * 4)), l (f.size ());
	for (size_t i = 0; i < c.size (); i += 4) c[i] = 7;
	for (size_t i = 0; i < f.size (); i += 4) f[i] = 255;
	G.setCells (c.data ()), G.setFine (f.data ()), G.setLights (l.data ());
	View v; v.w = W, v.h = H, v.half = (float) atof (a[3]), v.yaw = (float) atof (a[5]); v.at = { 40, .5f, 36 };
	Light li; li.sunCol = { .95f, .88f, .78f }, li.sky = { .36f, .38f, .46f }, li.ground = { .35f, .32f, .3f }; li.sunDir = norm ({ .3f, .8f, .5f }); li.glow = .6f;
	G.begin (v, li);
	v3 R { cosf (v.yaw), 0, -sinf (v.yaw) }, F { -sinf (v.yaw), 0, -cosf (v.yaw) };
	float gap = (float) atof (a[4]); int per = (int) (v.half * 2 * W / H / gap);
	for (int i = 6, k = 0; i < n; i++, k++) {
		std::string m = a[i]; int var = 0; if (size_t q = m.find (':'); q != m.npos) var = atoi (m.c_str () + q + 1), m.resize (q);
		int id = G.model (m.c_str ()); if (id < 0) { printf ("? %s\n", m.c_str ()); continue; }
		v3 p = v.at + R * (((float) (k % per) - (float) (per - 1) * .5f) * gap) + F * ((v.half - gap * .8f) * 1.6f - (float) (k / per) * gap * 1.7f); p.y = 0;
		G.add (id, inst (p, 0, 1, 0, var));
	}
	G.render ((int) hostFbo, 0, {}, {});
	hostShot (a[2]);
}
