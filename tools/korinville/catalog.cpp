// catalog.cpp -- les modèles d'un pak, rangés en grille, pour les voir : catalog x.pak out.ppm [premier] [nombre] [pas] [variante]
#include "host_egl.h"
#include "../../src/apps/korinville/gfx.h"
using namespace kv;
int main (int c, char **v)
{
	int first = c > 3 ? atoi (v[3]) : 0, n = c > 4 ? atoi (v[4]) : 40, var = c > 6 ? atoi (v[6]) : 0;
	float step = c > 5 ? (float) atof (v[5]) : 2.4f;
	if (!hostGL (1600, 1000)) return puts ("pas d'EGL"), 1;
	auto pak = hostFile (v[1]);
	std::string e;
	if (!G.init (pak.data (), pak.size (), e)) return puts (e.c_str ()), 1;
	float fit = c > 7 ? (float) atof (v[7]) : 0;
	int cols = c > 8 ? atoi (v[8]) : 10, cnt = 0;
	View w; w.w = 1600, w.h = 1000, w.yaw = 0.45f, w.at = { 0, 0, 0 };
	int rows = (n + cols - 1) / cols;
	w.half = std::max (rows * step * 0.42f + 0.5f, cols * step * 0.5f * 0.625f + .4f);
	Light l; l.sunDir = norm ({ 0.75f, 1.0f, 0.35f }), l.sunCol = { 1.0f, .95f, .85f }, l.sky = { .45f, .52f, .66f }, l.ground = { .36f, .34f, .33f };
	G.begin (w, l);
	float cy = cosf (w.yaw), sy = sinf (w.yaw);
	for (int i = first; i < first + n && i < (int) G.models.size (); i++, cnt++) {
		float x = (cnt % cols - cols * .5f + .5f) * step, z = (cnt / cols - rows * .5f + .5f) * step * 1.35f;
		G.add (i, inst ({ x * cy + z * sy, 0, -x * sy + z * cy }, 0, fit > 0 ? fit / std::max (.05f, length (G.models[(size_t) i].hi - G.models[(size_t) i].lo)) : 1.0f, 0, var));
		printf ("%s%s", G.models[(size_t) i].name, cnt % cols == cols - 1 ? "\n" : "  ");
	}
	G.render ((int) hostFbo, 0, {}, {});
	puts ("");
	hostShot (v[2]);
	return glGetError () != 0;
}
