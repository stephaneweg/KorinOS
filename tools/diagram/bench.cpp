// bench.cpp -- the diagrams' engine (src/lib/diagram) on the host, without a screen (docs/DESIGN-DIAGRAMMES.md, stage 1):
// reference diagrams built, routed, written as .diagram.svg, read back and written again (the same bytes), the routing
// timed. Their drawings are looked at in a browser (tools/diagram/shoot.js).
//
//   g++ -std=c++17 -O2 -I src/lib -o build/diagram/bench tools/diagram/bench.cpp && build/diagram/bench build/diagram
//
#include <chrono>
#include <stdio.h>
#include "diagram/svgio.h"

using namespace dg;

static Shape &add (Doc &d, Page &p, const char *type, float x, float y, float w, float h, const char *text, unsigned fill = 0xE4EEFC, unsigned line = 0x2F6FD0)
{
	Shape s = shape_new (d, type, { x, y, w, h }, text);
	s.st.fill = fill; s.st.line = line;
	p.shapes.push_back (s);
	return p.shapes.back ();
}

// The flowchart of the mock-up b (« Procédures de l'atelier », page Devis).
static Doc flowchart ()
{
	Doc d = doc_new ();
	Page &p = d.pages[0];
	p.name = "Devis";
	const unsigned G = 0xE3F4EA, GL = 0x1E8A5A, Y = 0xFFF1D6, YL = 0xB07A00, V = 0xEEE6FB, VL = 0x7448D0;
	std::string a = add (d, p, "flow.terminator", 190, 24, 220, 44, "Demande de devis re\xC3\xA7ue", G, GL).id;
	std::string b = add (d, p, "flow.process", 200, 104, 200, 56, "Lire la demande").id;
	std::string c = add (d, p, "flow.decision", 190, 196, 220, 104, "Chantier dans la zone ?", Y, YL).id;
	std::string e = add (d, p, "flow.process", 520, 220, 200, 56, "R\xC3\xA9pondre : hors de notre zone", 0xF1F3F6, 0x4C5563).id;
	std::string f = add (d, p, "flow.terminator", 860, 226, 120, 44, "Fin", G, GL).id;
	std::string g = add (d, p, "flow.process", 200, 336, 200, 56, "Visite sur place").id;
	std::string h = add (d, p, "flow.decision", 190, 428, 220, 104, "Plans fournis ?", Y, YL).id;
	std::string i = add (d, p, "flow.process", 520, 452, 200, 56, "Relever les cotes").id;
	std::string j = add (d, p, "flow.process", 200, 568, 200, 56, "Chiffrer le devis").id;
	std::string k = add (d, p, "flow.document", 200, 660, 200, 60, "Envoyer le devis", V, VL).id;
	std::string m = add (d, p, "flow.terminator", 860, 670, 120, 44, "Fin", G, GL).id;
	auto L = [&] (const std::string &x, const std::string &y, const char *t = "") { Link l = link_new (d, x, y); l.label = t; p.links.push_back (l); };
	L (a, b); L (b, c); L (c, e, "Non"); L (e, f); L (c, g, "Oui"); L (g, h); L (h, i, "Non"); L (h, j, "Oui"); L (i, j); L (j, k); L (k, m);
	return d;
}
// An organisation chart (positions by hand: the tree layout comes in layout.h).
static Doc orgchart ()
{
	Doc d = doc_new ();
	Page &p = d.pages[0];
	p.name = "Chantier";
	std::string top = add (d, p, "basic.rounded", 420, 40, 220, 64, "M. et Mme Lemaire\nMa\xC3\xAEtres d'ouvrage", 0xE3F4EA, 0x1E8A5A).id;
	std::string arch = add (d, p, "basic.rounded", 420, 160, 220, 64, "Julien Ferrand\nArchitecte").id;
	const char *lots[4] = { "Plomberie\nKarim Sanchez", "\xC3\x89lectricit\xC3\xA9\n\xC3\x89lodie Marchal", "Menuiserie\nBruno Petit", "Gros \xC5\x93uvre\nAtelier Ferrand" };
	Link l0 = link_new (d, top, arch); l0.fromPort = PORT_S; l0.toPort = PORT_N; p.links.push_back (l0);
	for (int i = 0; i < 4; i++)
	{
		std::string id = add (d, p, "basic.rounded", 60 + i * 250.0f, 300, 200, 64, lots[i], 0xEEE6FB, 0x7448D0).id;
		Link l = link_new (d, arch, id); l.endEnd = END_NONE; l.fromPort = PORT_S; l.toPort = PORT_N; p.links.push_back (l);
	}
	return d;
}
// Routing under load: a grid of shapes, links across it (they must go round the others).
static Doc maze (int n)
{
	Doc d = doc_new ();
	Page &p = d.pages[0];
	p.w = 120.0f * n + 100; p.h = 100.0f * n + 100;
	std::vector<std::string> ids;
	for (int r = 0; r < n; r++) for (int c = 0; c < n; c++) ids.push_back (add (d, p, "flow.process", 50 + c * 120.0f, 50 + r * 100.0f, 80, 50, "").id);
	for (int k = 0; k < n * 2; k++)
	{
		int a = (k * 7) % (n * n), b = (k * 13 + n * n / 2) % (n * n);
		if (a == b) continue;
		Link l = link_new (d, ids[(size_t) a], ids[(size_t) b]); p.links.push_back (l);
	}
	return d;
}

// Checks: no orthogonal link's inner segment goes through a shape (other than its ends).
static int crossings (const Page &p)
{
	int bad = 0;
	for (const Link &l : p.links)
	{
		if (l.route != ROUTE_ORTHO) continue;
		for (size_t i = 1; i + 2 < l.path.size (); i++)
			for (const Shape &s : p.shapes)
			{
				if (s.id == l.from || s.id == l.to) continue;
				Pt a = l.path[i], b = l.path[i + 1];
				Rect r = s.r;
				for (int k = 1; k < 8; k++)
				{
					Pt q = { a.x + (b.x - a.x) * k / 8, a.y + (b.y - a.y) * k / 8 };
					if (q.x > r.x + 0.5f && q.x < r.r () - 0.5f && q.y > r.y + 0.5f && q.y < r.b () - 0.5f) { bad++; k = 8; }
				}
			}
	}
	return bad;
}
static int bends (const Page &p) { int n = 0; for (const Link &l : p.links) if (l.route == ROUTE_ORTHO && l.path.size () > 2) n += (int) l.path.size () - 2; return n; }

static bool save (const std::string &path, const std::string &s) { FILE *f = fopen (path.c_str (), "wb"); if (!f) return false; fwrite (s.data (), 1, s.size (), f); fclose (f); return true; }

int main (int argc, char **argv)
{
	std::string out = argc > 1 ? argv[1] : ".";
	int fails = 0;
	struct Case { const char *name; Doc d; } cases[] = { { "flowchart", flowchart () }, { "orgchart", orgchart () }, { "maze8", maze (8) } };
	for (Case &c : cases)
	{
		auto t0 = std::chrono::steady_clock::now ();
		route_all (c.d.pages[0]);
		double ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now () - t0).count ();
		std::string s1 = svg_write (c.d);
		Doc back;
		bool ok = svg_read (s1.data (), s1.size (), back);
		std::string s2 = ok ? svg_write (back) : "";
		bool same = ok && s1 == s2;
		int cr = crossings (c.d.pages[0]);
		printf ("%-10s %3zu formes %3zu liens  routage %7.2f ms  coudes %3d  traversées %d  aller-retour %s\n", c.name, c.d.pages[0].shapes.size (), c.d.pages[0].links.size (), ms, bends (c.d.pages[0]), cr, same ? "identique" : "DIFFÉRENT");
		if (!same || cr) fails++;
		save (out + "/" + c.name + ".diagram.svg", s1);
	}
	return fails ? 1 : 0;
}
