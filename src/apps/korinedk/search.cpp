//
// search.cpp -- la page Recherches : le serveur, tous les serveurs, ou Kad ; un onglet par recherche ; les listes de
// fichiers demandées à un client y viennent aussi.
//
#include "ui.h"
using namespace edk;

struct Search : Page
{
	long text = 0, kind = 0, how = 0, go = 0, more = 0, stop = 0, tabs = 0, filter = 0, get = 0, cat = 0, info = 0;
	long lab[4] = {}, minBox = 0, maxBox = 0, ext = 0, avail = 0, reset = 0;
	List list;
	std::vector<SearchRow> rows;
	std::vector<SearchHit> all, hits;
	int cur = 0;
	u64 version = 0;
	std::string filterText, catText;

	void build () override
	{
		text = add (ui_textbox (0, 0, 10, 30, 0));
		ui_textbox_hint (text, (long) TR ("Mots à chercher"));
		std::string k;
		for (int i = 0; i < K_COUNT; i++) k += (i ? "|" : "") + std::string (TR (kinds ()[i].label));
		kind = add (ui_dropdown (0, 0, 10, 30, (long) k.c_str ()));
		how = add (ui_segmented (0, 0, 10, 30, (long) fmt ("%s|%s|Kad", TR ("Serveur"), TR ("Global")).c_str ()));
		ui_w_set_value (how, 1);
		ui_w_tip (how, (long) TR ("Serveur : celui où l'on est connecté ; Global : tous les serveurs de la liste ; Kad : le réseau sans serveur"));
		go = add (ui_pushbutton (0, 0, 10, 30, (long) TR ("Chercher"), UB_DEFAULT));
		static const char *const labels[4] = { "Taille min (Mo)", "max", "Extension", "Sources min" };
		for (int i = 0; i < 4; i++) lab[i] = add (ui_label (0, 0, 10, 20, (long) TR (labels[i]), ULB_DIM));
		minBox = add (ui_textbox (0, 0, 10, 28, 0));
		maxBox = add (ui_textbox (0, 0, 10, 28, 0));
		ext = add (ui_textbox (0, 0, 10, 28, 0));
		avail = add (ui_textbox (0, 0, 10, 28, 0));
		reset = add (ui_pushbutton (0, 0, 10, 28, (long) TR ("Effacer"), UB_GHOST));
		tabs = add (ui_tabstrip (0, 0, 10, 30, UTS_CLOSE));
		list.create ({ { "Nom", 400 }, { "Taille", 80, true }, { "Sources", 110, true }, { "Type", 104 }, { "Durée", 72, true }, { "Débit", 74, true }, { "État", 110 }, { "Dossier", 160 }, { "Empreinte", 250 } });
		add (list.w);
		list.id = [this] (int r) { u64 v; memcpy (&v, &hits[(size_t) r].hash[0], 8); return v | 1; };
		list.text = [this] (int r, int c) -> std::string {
			const SearchHit &h = hits[(size_t) r];
			switch (c)
			{
			case 0: return h.name;
			case 1: return sizeOf ((double) h.size);
			case 2: return h.complete ? fmt ("%u (%u)", h.sources, h.complete) : std::to_string (h.sources);
			case 3: return TR (kinds ()[kindOf (h.name)].label);	// (par le nom : les serveurs rangent les archives avec les programmes)
			case 4: return h.length ? fmt ("%u:%02u", h.length / 60, h.length % 60) : "";
			case 5: return h.bitrate ? fmt ("%u kb/s", h.bitrate) : "";
			case 6: return stateOf (h);
			case 7: return h.dir;
			}
			return toHex (h.hash);
		};
		list.cell = [this] (int r, int c, int x, int y, int w, int hh, bool sel) {
			const SearchHit &h = hits[(size_t) r];
			if (c || sel || (!h.known && h.rating != 1)) return false;	// (connu : en couleur, comme dans aMule)
			unsigned ink = h.known == 1 ? jet (TJ_ACCENT) : h.known == 2 ? jet (TJ_SUCCESS) : jet (TJ_DANGER);
			ui_text_fit ((long) clean (h.name).c_str (), x + 8, y + hh / 2 + 5, ink, 13, ui_font_get (UFN_SANS), w - 12);
			return true;
		};
		info = add (ui_label (0, 0, 10, 20, (long) "", ULB_DIM));
		filter = add (ui_textbox (0, 0, 10, 30, 0));
		ui_textbox_hint (filter, (long) TR ("Filtrer les résultats"));
		more = add (ui_pushbutton (0, 0, 10, 30, (long) TR ("Plus de résultats"), 0));
		stop = add (ui_pushbutton (0, 0, 10, 30, (long) TR ("Arrêter"), 0));
		cat = add (ui_dropdown (0, 0, 10, 30, (long) TR ("Sans catégorie")));
		get = add (ui_pushbutton (0, 0, 10, 30, (long) TR ("Télécharger"), UB_DEFAULT));
	}
	static std::string stateOf (const SearchHit &h)
	{
		if (h.known == 1) return TR ("En cours");
		if (h.known == 2) return TR ("Déjà là");
		if (h.known == 3) return TR ("Annulé avant");
		return h.rating ? ratingName (h.rating) : "";
	}
	void layout () override
	{
		int r = x + w;
		ui_w_move (go, r - 110, y, 110, 30);
		int sw = segmentsWidth (how);
		ui_w_move (how, r - 120 - sw, y, sw, 30);
		ui_w_move (kind, r - 130 - sw - 140, y, 140, 30);
		ui_w_move (text, x, y, w - 280 - sw, 30);
		int cx = x, ly = y + 42;
		static const int boxes[4] = { 70, 70, 70, 60 };
		long box[4] = { minBox, maxBox, ext, avail };
		for (int i = 0; i < 4; i++)
		{
			int lw = (int) ui_text_width ((long) ui_w_get_text (lab[i]), 14, ui_font_get (UFN_SANS)) + 8;
			ui_w_move (lab[i], cx, ly + 4, lw, 20);
			ui_w_move (box[i], cx + lw, ly, boxes[i], 28);
			cx += lw + boxes[i] + 14;
		}
		ui_w_move (reset, cx, ly, 90, 28);
		ui_w_move (tabs, x, y + 80, w, 30);
		ui_w_move (list.w, x, y + 114, w, h - 114 - 40);
		int b = y + h - 30;
		ui_w_move (get, r - 120, b, 120, 30);
		ui_w_move (cat, r - 120 - 170, b, 160, 30);
		ui_w_move (stop, r - 290 - 100, b, 90, 30);
		ui_w_move (more, r - 390 - 160, b, 150, 30);
		ui_w_move (filter, x, b, 180, 30);
		ui_w_move (info, x + 190, b + 6, std::max (10, w - 550 - 200), 20);
	}
	void refresh () override
	{
		auto v = g_engine.searches ();
		bool same = v.size () == rows.size ();
		for (size_t i = 0; same && i < v.size (); i++) same = v[i].id == rows[i].id && v[i].count == rows[i].count && v[i].title == rows[i].title;
		bool added = v.size () > rows.size ();
		if (!same)
		{
			rows = v;
			ui_list_clear (tabs);
			for (auto &s : rows) ui_tabstrip_add (tabs, (long) fmt ("%s (%d)", s.title.c_str (), s.count).c_str (), s.id);
			if (added && !rows.empty ()) cur = rows.back ().id;
			int at = -1;
			for (size_t i = 0; i < rows.size (); i++) if (rows[i].id == cur) at = (int) i;
			if (at < 0 && !rows.empty ()) { at = (int) rows.size () - 1; cur = rows.back ().id; }
			if (rows.empty ()) cur = 0;
			ui_w_set_value (tabs, at);
			ui_w_draw (tabs);
			version = 0;
		}
		rows = v;
		Prefs p = g_engine.prefs ();
		std::string ct = TR ("Sans catégorie");
		for (auto &c : p.cats) ct += "|" + c.name;
		if (ct != catText)
		{
			catText = ct;
			long old = ui_w_get_value (cat);
			ui_list_clear (cat);
			ui_list_add (cat, (long) TR ("Sans catégorie"), 0);
			for (auto &c : p.cats) ui_list_add (cat, (long) c.name.c_str (), 0);
			ui_w_set_value (cat, old < 0 || old > (long) p.cats.size () ? 0 : old);
		}
		load (false);
		SearchRow *s = row ();
		ui_w_enable (stop, s && s->running);
		ui_w_enable (more, s && s->more && !s->running);
		std::string t;
		if (s)
		{
			t = s->running ? s->progress > 0 && s->progress < 1 ? fmt (TR ("Recherche… %d %%"), (int) (s->progress * 100)) : TR ("Recherche…") : TR ("Recherche finie");
			t += " · " + fmt (TR ("%d fichiers"), (int) hits.size ());
		}
		if (t != (const char *) ui_w_get_text (info)) ui_w_set_text (info, (long) t.c_str ());
	}
	SearchRow *row ()
	{
		for (auto &s : rows) if (s.id == cur) return &s;
		return nullptr;
	}
	void load (bool force)
	{
		if (force) version = 0;
		u64 v = version;
		auto got = cur ? g_engine.hits (cur, v) : std::vector<SearchHit> ();
		if (cur && v == version && !force) return;
		version = v;
		all = std::move (got);
		filterRows ();
	}
	void filterRows ()
	{
		hits = all;
		std::string f = lower (filterText);
		if (!f.empty ()) hits.erase (std::remove_if (hits.begin (), hits.end (), [&] (const SearchHit &h) { return lower (h.name).find (f) == std::string::npos; }), hits.end ());
		sortRows (list, hits, [] (const SearchHit &h, int c) -> Key {
			switch (c)
			{
			case 0: return h.name;
			case 1: return (double) h.size;
			case 2: return h.sources;
			case 3: return kindOf (h.name);
			case 4: return h.length;
			case 5: return h.bitrate;
			case 6: return h.known * 10 + h.rating;
			case 7: return h.dir;
			}
			return toHex (h.hash);
		});
		list.update ((int) hits.size ());
	}
	static double number (long box)
	{
		std::string s = (const char *) ui_w_get_text (box);
		for (char &c : s) if (c == ',') c = '.';
		return std::max (0.0, atof (s.c_str ()));
	}
	void start ()
	{
		SearchParams p;
		p.text = (const char *) ui_w_get_text (text);
		if (p.text.find_first_not_of (' ') == std::string::npos) { say (TR ("Tapez d'abord les mots à chercher.")); return; }
		if (lower (p.text.substr (0, 5)) == "ed2k:") { if (openInput (p.text)) ui_w_set_text (text, (long) ""); return; }
		p.kind = (int) std::max (0L, ui_w_get_value (kind));
		p.type = (int) std::max (0L, ui_w_get_value (how));
		p.minSize = (u64) (number (minBox) * 1048576);
		p.maxSize = (u64) (number (maxBox) * 1048576);
		p.avail = (u32) number (avail);
		p.ext = (const char *) ui_w_get_text (ext);
		run (p);
	}
	void run (const SearchParams &p)
	{
		static u64 last;			// (Entrée tenue un peu longtemps se répète : une seule recherche)
		static std::string same;
		if (p.text == same && nowMs () - last < 1500) return;
		same = p.text;
		last = nowMs ();
		Status s = g_engine.status ();
		if (p.type == ST_KAD ? !s.kadConnected : !s.connected)
		{
			say (p.type == ST_KAD ? TR ("Kad n'est pas connecté.") : TR ("Pas de serveur connecté."));
			if (p.type != ST_GLOBAL || !s.wanted) return;
		}
		int id = g_engine.search (p);
		if (id > 0) cur = id;
		refresh ();
	}
	void download (int c)
	{
		int r = list.row ();
		if (r < 0) { say (TR ("Choisissez d'abord un résultat.")); return; }
		const SearchHit h = hits[(size_t) r];
		if (h.known == 1) { say (TR ("Ce fichier est déjà en téléchargement.")); return; }
		if (h.known == 2 && !confirm (TR ("Télécharger"), fmt (TR ("Vous avez déjà « %s ». Le télécharger de nouveau ?"), h.name.c_str ()))) return;
		if (g_engine.download (h.name, h.size, h.hash, c)) say (fmt (TR ("Ajouté aux transferts : %s"), h.name.c_str ()));
		else say (fmt (TR ("Non ajouté : %s"), h.name.c_str ()));
		load (true);
	}
	void event (long wd, long code) override
	{
		if ((wd == go || wd == text || wd == minBox || wd == maxBox || wd == ext || wd == avail) && code == UN_ACTIVATE) start ();
		else if (wd == reset) { for (long b : { minBox, maxBox, ext, avail }) ui_w_set_text (b, (long) ""); ui_w_set_value (kind, 0); }
		else if (wd == tabs && code == UN_CLOSE)
		{
			long i = ui_tabstrip_closing (tabs);
			if (i >= 0 && i < (long) rows.size ()) g_engine.closeSearch (rows[(size_t) i].id);
			refresh ();
			load (true);
		}
		else if (wd == tabs)
		{
			long i = ui_w_get_value (tabs);
			if (i >= 0 && i < (long) rows.size ()) cur = rows[(size_t) i].id;
			load (true);
			refresh ();
		}
		else if (wd == filter && code == UN_CHANGE) { filterText = (const char *) ui_w_get_text (filter); filterRows (); }
		else if (wd == more) g_engine.searchMore (cur);
		else if (wd == stop) g_engine.stopSearch (cur);
		else if (wd == get) download ((int) std::max (0L, ui_w_get_value (cat)));
		else if (wd == list.w)
		{
			if (code == UN_SORT) filterRows ();
			else if (code == UN_ACTIVATE) download ((int) std::max (0L, ui_w_get_value (cat)));
			else if (code == UN_CONTEXT && list.row () >= 0) menu ();
		}
	}
	void menu ()
	{
		SearchHit h = hits[(size_t) list.row ()];
		std::vector<std::string> v { TR ("Télécharger"), TR ("Télécharger dans une catégorie…"), "-", TR ("Copier le lien ed2k"), TR ("Copier le nom"), TR ("Chercher des fichiers semblables") };
		if (h.names.size () > 1) { v.push_back ("-"); v.push_back (TR ("Ses autres noms…")); }
		switch (popup (v, 280))
		{
		case 0: download (0); break;
		case 1: { int c = chooseCategory (); if (c >= 0) download (c); break; }
		case 3: copyText (fileLink (h.name, h.size, h.hash)); break;
		case 4: copyText (h.name); break;
		case 5:
		{
			SearchParams p;
			for (auto &t : words (h.name)) if (t.size () > 3 && p.text.size () < 40) p.text += (p.text.empty () ? "" : " ") + t;
			p.type = (int) std::max (0L, ui_w_get_value (how));
			ui_w_set_text (text, (long) p.text.c_str ());
			run (p);
			break;
		}
		case 7:
		{
			std::string t;
			for (size_t i = 0; i < h.names.size () && i < 15; i++) t += h.names[i] + "\n";
			ui_message ((long) TR ("Les noms de ce fichier"), (long) t.c_str (), UM_OK);
			break;
		}
		}
	}
	static std::vector<std::string> words (const std::string &s)
	{
		std::vector<std::string> v (1);
		std::string n = s.substr (0, s.rfind ('.'));
		for (char c : n) if ((unsigned char) c >= 128 || isalnum ((unsigned char) c)) v.back () += c; else if (!v.back ().empty ()) v.emplace_back ();
		return v;
	}
};
static Search *s_search;
Page *makeSearch () { return s_search = new Search; }
void startSearch (const SearchParams &p) { showPage (P_SEARCH); s_search->run (p); }
