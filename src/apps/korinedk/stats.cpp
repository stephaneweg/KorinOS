//
// stats.cpp -- la page Statistiques : l'arbre des chiffres à gauche, les courbes (réception, envoi, connexions) à droite.
//
#include "ui.h"
using namespace edk;

struct StatsPage : Page
{
	struct Line { std::string name, value; bool head; };
	long view = 0, span = 0, reset = 0;
	List list;
	std::vector<Line> lines;
	std::vector<Sample> hist;
	static StatsPage *self;

	void build () override
	{
		self = this;
		list.create ({ { "Statistique", 230 }, { "Valeur", 170, true } }, UL_NOSORT);
		add (list.w);
		list.text = [this] (int r, int c) -> std::string { const Line &l = lines[(size_t) r]; return c ? l.value : (l.head ? "" : "    ") + l.name; };
		list.cell = [this] (int r, int c, int x, int y, int w, int h, bool sel) {
			const Line &l = lines[(size_t) r];
			if (!l.head || c || sel) return false;
			ui_text_fit ((long) l.name.c_str (), x + 8, y + h / 2 + 5, jet (TJ_TEXT1), 13, ui_font_get (UFN_BOLD), w - 12);
			return true;
		};
		span = add (ui_segmented (0, 0, 300, 28, (long) "5 min|20 min|1 h"));
		ui_w_set_value (span, 1);
		reset = add (ui_pushbutton (0, 0, 10, 28, (long) TR ("Remettre à zéro…"), UB_GHOST));
		view = add (ui_view (0, 0, 10, 10, 0));
		ui_view_on (view, (long) paint, 0, 0, 0);
	}
	void layout () override
	{
		int lw = std::min (430, w * 42 / 100);
		ui_w_move (list.w, x, y, lw, h);
		ui_w_move (span, x + lw + 12, y, segmentsWidth (span), 28);
		ui_w_move (reset, x + w - 150, y, 150, 28);
		ui_w_move (view, x + lw + 12, y + 38, w - lw - 12, h - 38);
	}
	// une courbe et sa légende ; second : une deuxième série (0 : aucune)
	void graph (int gx, int gy, int gw, int gh, const char *title, float Sample::*a, float Sample::*b, unsigned ca, unsigned cb, const char *la, const char *lb, bool rate)
	{
		static const int spans[3] = { 100, 400, 1200 };
		int n = spans[std::max (0L, std::min (2L, ui_w_get_value (span)))];
		long font = ui_font_get (UFN_SANS);
		ui_rbox (gx, gy, gw, gh, 8, jet (TJ_SURFACE), jet (TJ_SURFACE));
		ui_text ((long) title, gx + 12, gy + 20, jet (TJ_TEXT1), 13, ui_font_get (UFN_BOLD), 0);
		size_t from = hist.size () > (size_t) n ? hist.size () - (size_t) n : 0;
		double top = rate ? 10240 : 10;
		for (size_t i = from; i < hist.size (); i++) top = std::max (top, (double) std::max (hist[i].*a, b ? hist[i].*b : 0.f));
		double step = rate ? 10240 : 10;	// (une échelle ronde : 1, 2, 5…)
		for (int k = 1; step * 4 < top && k < 40; k++) step *= rate && k == 6 ? 2.048 : k % 3 == 2 ? 2.5 : 2;
		top = step * 4;
		int px = gx + 74, py = gy + 32, pw = gw - 86, ph = gh - 44;
		if (pw < 20 || ph < 20) return;
		for (int i = 0; i <= 4; i++)
		{
			int ly = py + ph - ph * i / 4;
			ui_fill (px, ly, pw, 1, jet (TJ_LINE));
			std::string t = rate ? sizeOf (step * i) + "/s" : fmt ("%.0f", step * i);
			ui_text ((long) t.c_str (), px - 8 - ui_text_width ((long) t.c_str (), 11, font), ly + 4, jet (TJ_TEXT3), 11, font, 0);
		}
		auto draw = [&] (float Sample::*m, unsigned col) {
			long ox = 0, oy = 0;
			size_t stepi = std::max<size_t> (1, (size_t) n / (size_t) pw);
			for (size_t i = from; i < hist.size (); i += stepi)
			{
				double v = 0;
				for (size_t j = i; j < std::min (hist.size (), i + stepi); j++) v = std::max (v, (double) (hist[j].*m));
				long qx = (long) ((px + pw - (double) (hist.size () - 1 - i) * pw / n) * 16), qy = (long) ((py + ph - v / top * ph) * 16);
				if (i > from) ui_vp_line (ox, oy, qx, qy, 28, col);
				ox = qx;
				oy = qy;
			}
		};
		if (b) draw (b, cb);
		draw (a, ca);
		int lx = gx + gw - 12;			// la légende : les noms et la valeur du moment
		auto legend = [&] (const char *name, float v, unsigned col) {
			std::string t = std::string (name) + " " + (rate ? sizeOf (v) + "/s" : fmt ("%.0f", (double) v));
			lx -= (int) ui_text_width ((long) t.c_str (), 12, font);
			ui_text ((long) t.c_str (), lx, gy + 20, jet (TJ_TEXT2), 12, font, 0);
			ui_vp_disc ((lx - 9) * 16, (gy + 16) * 16, 4 * 16, col);
			lx -= 28;
		};
		Sample last = hist.empty () ? Sample { 0, 0, 0, 0 } : hist.back ();
		if (b) legend (lb, last.*b, cb);
		legend (la, last.*a, ca);
	}
	static void paint (long, long w, long h)
	{
		ui_fill (0, 0, w, h, jet (TJ_FACE));
		int g = ((int) h - 20) / 3;
		unsigned a = jet (TJ_ACCENT), s = jet (TJ_SUCCESS), o = jet (TJ_WARNING);
		self->graph (0, 0, (int) w, g, TR ("Réception"), &Sample::down, nullptr, s, 0, TR ("maintenant"), "", true);
		self->graph (0, g + 10, (int) w, g, TR ("Envoi"), &Sample::up, nullptr, a, 0, TR ("maintenant"), "", true);
		self->graph (0, 2 * g + 20, (int) w, g, TR ("Connexions"), &Sample::conns, &Sample::active, a, o, TR ("ouvertes"), TR ("transferts actifs"), false);
	}
	void refresh () override
	{
		if (g_engine.dir ().empty ()) return;
		Stats s = g_engine.stats ();
		Status t = g_engine.status ();
		hist = g_engine.history ();
		lines.clear ();
		auto head = [&] (const char *n) { lines.push_back ({ TR (n), "", true }); };
		auto line = [&] (const char *n, const std::string &v) { lines.push_back ({ TR (n), v, false }); };
		auto totals = [&] (const Totals &a) {
			line ("Reçu", sizeOf ((double) a.down));
			line ("Envoyé", sizeOf ((double) a.up));
			line ("Rapport envoyé / reçu", a.down ? comma ((double) a.up / (double) a.down, 2) : "—");
			line ("Fichiers terminés", std::to_string (a.done));
			line ("Durée", timeOf ((double) a.seconds));
			line ("Réception la plus rapide", sizeOf (a.peakDown) + "/s");
			line ("Envoi le plus rapide", sizeOf (a.peakUp) + "/s");
		};
		head ("Cette session");
		totals (s.now);
		head ("Depuis toujours");
		totals (s.all);
		head ("Transferts");
		line ("Téléchargements", fmt (TR ("%d, dont %d actifs"), s.downloads, s.loading));
		line ("Sources connues", countOf ((u64) s.sources));
		line ("Envois en cours", std::to_string (s.uploads));
		line ("File d'attente", std::to_string (s.queue));
		line ("Perdu (parties abîmées)", sizeOf ((double) s.corrupt));
		line ("Gagné par la compression", sizeOf ((double) s.gained));
		head ("Connexions");
		line ("Ouvertes", fmt (TR ("%d (au plus : %d)"), s.conns, s.peakConns));
		line ("Protocole, reçu", sizeOf ((double) s.overDown));
		line ("Protocole, envoyé", sizeOf ((double) s.overUp));
		line ("Adresses refusées par le filtre", countOf ((u64) s.filtered));
		line ("Plages du filtre", countOf ((u64) s.ranges));
		head ("Réseaux");
		line ("Utilisateurs eD2k", countOf (s.udpUsers));
		line ("Fichiers eD2k", countOf (s.udpFiles));
		line ("Utilisateurs Kad (estimation)", countOf (t.kadUsers));
		line ("Contacts Kad", countOf (t.kadContacts));
		head ("Partage");
		line ("Fichiers", std::to_string (s.sharedCount));
		line ("Taille", sizeOf ((double) s.sharedSize));
		if (!s.softs.empty ()) head ("Logiciels des clients");
		for (auto &k : s.softs) lines.push_back ({ k.first, std::to_string (k.second), false });
		list.update ((int) lines.size ());
		ui_view_dirty (view);
	}
	void event (long wd, long) override
	{
		if (wd == span) ui_view_dirty (view);
		else if (wd == reset && confirm (TR ("Statistiques"), TR ("Remettre à zéro les totaux depuis toujours ?"))) { g_engine.resetStats (); refresh (); }
	}
};
StatsPage *StatsPage::self;
Page *makeStats () { return new StatsPage; }
