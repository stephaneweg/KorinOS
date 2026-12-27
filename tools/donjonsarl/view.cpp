// view.cpp -- regarde des modèles et des clips sur le banc d'essai : view pak sortie.ppm demi yaw [modèle clip temps variante]...
//   « clip* » : dix instants du clip, à la suite.
#include "../korinville/host_egl.h"
#include "../korinville/gfx.h"
#include <string.h>
using namespace kv;
int main (int n, char **a)
{
	const int W = 1280, H = 720;
	if (n < 6 || !hostGL (W, H)) return 1;
	auto pak = hostFile (a[1]); std::string e;
	if (!G.init (pak.data (), pak.size (), e)) return puts (e.c_str ()), 1;
	std::vector<uint8_t> c ((size_t) (MAPW * MAPH * 4)), f ((size_t) (MAPW * MAPH * FINE * FINE * 4)), l (f.size ());
	for (size_t i = 0; i < c.size (); i += 4) c[i] = 7;
	for (size_t i = 0; i < f.size (); i += 4) f[i] = 255;
	G.setCells (c.data ()), G.setFine (f.data ()), G.setLights (l.data ());
	View v; v.w = W, v.h = H, v.half = (float) atof (a[3]), v.yaw = (float) atof (a[4]); v.at = { 40, .5f, 36 };
	Light li; li.sunCol = { .95f, .88f, .78f }, li.sky = { .34f, .36f, .44f }, li.ground = { .35f, .32f, .3f }; li.sunDir = norm ({ .3f, .8f, .5f }); li.glow = .6f;
	G.begin (v, li);
	v3 R { cosf (v.yaw), 0, -sinf (v.yaw) }, F { -sinf (v.yaw), 0, -cosf (v.yaw) };
	float gap = v.half > 6 ? 2.9f : v.half > 3 ? 1.35f : 1.0f; int per = (int) (v.half * 2 * W / H / gap); int k = 0, row = 0;
	auto put = [&] (const char *m, float ph, int var) {
		if (k == per) k = 0, row++;
		int id = G.model (m); if (id < 0) { printf ("? %s\n", m); return; }
		v3 p = v.at + R * ((k - (per - 1) * .5f) * gap) + F * ((v.half - 1.2f) * 1.5f - row * gap * 1.5f); p.y = 0;
		G.add (id, inst (p, 0, 1, ph, var)), k++;
	};
	for (int i = 5; i + 3 < n; i += 4) {
		std::string cl = a[i + 1]; bool strip = cl.back () == '*'; if (strip) cl.pop_back ();
		int q = G.clip (cl.c_str ()); if (q < 0 && cl != "-") printf ("clip ? %s\n", cl.c_str ());
		if (strip) { if (k) k = 0, row++; for (int j = 0; j < per; j++) put (a[i], q < 0 ? 0 : (float) G.clips[(size_t) q].first + (float) (G.clips[(size_t) q].count - 1.01f) * (float) j / (float) (per - 1), atoi (a[i + 3])); }
		else put (a[i], q < 0 ? (float) atof (a[i + 2]) : G.clipRow (q, (float) atof (a[i + 2])), atoi (a[i + 3]));
	}
	G.render ((int) hostFbo, 0, {}, {});
	hostShot (a[2]); GLenum er = glGetError (); if (er) printf ("GL %x\n", er);
	printf ("%d triangles\n", G.tris);
}
