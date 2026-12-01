//
// fdesigner.h -- the form designer in the manner of LightSwitch (docs/DESIGN-BASE-DE-DONNEES.md, screen f, state 2):
// on the left the form's data (its table's fields, the tables that point to it), in the middle the tree (groups in
// rows or in columns, controls, each with a pill that says its kind and that a click changes), on the right a live
// preview at the window's width or at a phone's (400 px). No free positions (decision of 01/12): the tree lays itself
// out (src/lib/dbforms). A click on a datum adds its control after the chosen node (or in the chosen group); a double
// click on a node opens its properties.
//
#ifndef _base_fdesigner_h
#define _base_fdesigner_h

#include "form.h"

namespace bu {

static const int FD_DATA = 220, FD_TREE = 360, FD_ROW = 30;

struct FDesigner
{
	bf::Form f;
	std::string orig;			// its name in the base ("" : not saved yet)
	bm::Table t;
	std::vector<bm::Rel> rels;
	bool dirty = false, phone = false;
	bf::Path sel;				// the chosen node (empty: the root)
	long view = 0;
	int sx = 0, sy = 0, sw = 0;
	long bSave = 0, bRun = 0, bGroup = 0, bButton = 0, bLabel = 0, bUp = 0, bDown = 0, bOut = 0, bIn = 0, bDel = 0, bView = 0, bPhone = 0;
	bool shown = false, filling = false;
	struct Hit { int x, y, w, h, what; bf::Path p; std::string s; };
	enum { H_FIELD, H_CHILD, H_NODE, H_PILL };
	std::vector<Hit> hits;
	void (*on_save) () = 0;
	void (*on_run) () = 0;

	void build ()
	{
		bSave = ui_pushbutton (-2000, -2000, 120, 32, (long) TR ("Enregistrer"), UB_DEFAULT);
		bRun = ui_pushbutton (-2000, -2000, 120, 32, (long) TR ("\xE2\x96\xA4 Formulaire"), 0); ui_w_tip (bRun, (long) TR ("Le formulaire en service (enregistr\xC3\xA9 d'abord)"));
		bGroup = ui_pushbutton (-2000, -2000, 100, 32, (long) TR ("+ Groupe"), 0); ui_w_tip (bGroup, (long) TR ("Un groupe : ses \xC3\xA9l\xC3\xA9ments en lignes ou en colonnes"));
		bButton = ui_pushbutton (-2000, -2000, 100, 32, (long) TR ("+ Bouton"), 0);
		bLabel = ui_pushbutton (-2000, -2000, 90, 32, (long) TR ("+ Texte"), 0);
		bUp = ui_pushbutton (-2000, -2000, 36, 32, (long) "\xE2\x96\xB2", UB_GHOST); ui_w_tip (bUp, (long) TR ("Monter"));
		bDown = ui_pushbutton (-2000, -2000, 36, 32, (long) "\xE2\x96\xBC", UB_GHOST); ui_w_tip (bDown, (long) TR ("Descendre"));
		bOut = ui_pushbutton (-2000, -2000, 36, 32, (long) "\xE2\x87\xA4", UB_GHOST); ui_w_tip (bOut, (long) TR ("Sortir du groupe"));
		bIn = ui_pushbutton (-2000, -2000, 36, 32, (long) "\xE2\x87\xA5", UB_GHOST); ui_w_tip (bIn, (long) TR ("Entrer dans le groupe au-dessus"));
		bDel = ui_pushbutton (-2000, -2000, 90, 32, (long) TR ("Retirer"), 0);
		bView = ui_dropdown (-2000, -2000, 180, 32, (long) TR ("Formulaire simple|Feuille de donn\xC3\xA9" "es|Liste et d\xC3\xA9tails"));
		bPhone = ui_checkbox (-2000, -2000, 110, 32, (long) TR ("T\xC3\xA9l\xC3\xA9phone"), 0);
		show (false);
	}
	long *widgets (int &k)
	{
		static long w[12];
		long a[] = { bSave, bRun, bGroup, bButton, bLabel, bUp, bDown, bOut, bIn, bDel, bView, bPhone };
		k = 12; memcpy (w, a, sizeof a);
		return w;
	}
	void show (bool on)
	{
		shown = on;
		if (on) return;		// (shown by place, once moved)
		int k; long *w = widgets (k);
		for (int i = 0; i < k; i++) ui_w_show (w[i], 0);
		if (view) ui_w_show (view, 0);
	}
	void place (int x, int y, int w, int h)
	{
		sx = x; sy = y; sw = w;
		ui_fill (x, y, w, F_STRIP, jet (J_FACE));
		ui_fill (x, y + F_STRIP - 1, w, 1, jet (J_LIGNE));
		int bx = x + 10, by = y + 7;
		auto put = [&] (long wd, int wid, int gap) { bool on = bx + gap + wid <= x + w - 8; if (on) { bx += gap; ui_w_move (wd, bx, by, wid, 32); bx += wid; } ui_w_show (wd, on); };
		put (bSave, 120, 0); put (bRun, 120, 6);
		put (bGroup, 100, 18); put (bButton, 100, 6); put (bLabel, 90, 6);
		put (bUp, 36, 14); put (bDown, 36, 2); put (bOut, 36, 2); put (bIn, 36, 2); put (bDel, 90, 6);
		put (bView, 180, 18); put (bPhone, 110, 10);
		filling = true; ui_w_set_value (bView, f.view); ui_w_set_value (bPhone, phone); filling = false;
		ui_w_move (view, x, y + F_STRIP, w, h - F_STRIP);
		ui_w_show (view, 1);
		ui_view_dirty (view);
	}

	// ---- opening ---------------------------------------------------------------------------------------------------
	void load_source ()
	{
		t = bm::Table (); rels.clear ();
		if (g_db.read_table (f.source, t)) rels = g_db.relations (f.source);
	}
	void open (const std::string &name)
	{
		f = bf::Form (); f.name = orig = name;
		bf::from_json (g_db.object_def ("form", name), f);
		f.name = name;
		sel.clear (); dirty = false;
		load_source ();
		if (view) ui_view_dirty (view);
	}
	void open_new (const bf::Form &nf)
	{
		f = nf; orig.clear (); sel.clear (); dirty = true;
		load_source ();
		if (view) ui_view_dirty (view);
	}

	// ---- the tree's changes ---------------------------------------------------------------------------------------
	bf::Node *node (const bf::Path &p) { return bf::at (f.root, p); }
	bf::Node *parent_of (const bf::Path &p) { if (p.empty ()) return 0; bf::Path q (p.begin (), p.end () - 1); return node (q); }
	void changed () { dirty = true; ui_view_dirty (view); }
	// a new node after the chosen one (in it, when it is a group) -> chosen
	void insert (const bf::Node &n)
	{
		bf::Node *s = node (sel);
		if (!s) { sel.clear (); s = &f.root; }
		if (s->group ()) { s->items.push_back (n); sel.push_back ((int) s->items.size () - 1); }
		else
		{
			bf::Node *p = parent_of (sel);
			int i = sel.back ();
			p->items.insert (p->items.begin () + i + 1, n);
			sel.back () = i + 1;
		}
		changed ();
	}
	void remove ()
	{
		if (sel.empty ()) return;
		bf::Node *p = parent_of (sel);
		int i = sel.back ();
		if (!p || i >= (int) p->items.size ()) return;
		p->items.erase (p->items.begin () + i);
		if (p->items.empty ()) sel.pop_back ();
		else sel.back () = wmin (i, (int) p->items.size () - 1);
		changed ();
	}
	void move (int d)
	{
		if (sel.empty ()) return;
		bf::Node *p = parent_of (sel);
		int i = sel.back (), j = i + d;
		if (!p || j < 0 || j >= (int) p->items.size ()) return;
		std::swap (p->items[(size_t) i], p->items[(size_t) j]);
		sel.back () = j;
		changed ();
	}
	void out ()		// (into the group's parent, after the group)
	{
		if (sel.size () < 2) return;
		bf::Path gp (sel.begin (), sel.end () - 1);
		bf::Node *g = node (gp), *gg = parent_of (gp);
		if (!g || !gg) return;
		bf::Node n = g->items[(size_t) sel.back ()];
		g->items.erase (g->items.begin () + sel.back ());
		int gi = gp.back ();
		gg->items.insert (gg->items.begin () + gi + 1, n);
		sel = gp; sel.back () = gi + 1;
		changed ();
	}
	void in ()		// (into the group just above, at its end)
	{
		if (sel.empty () || sel.back () == 0) return;
		bf::Node *p = parent_of (sel);
		bf::Node &prev = p->items[(size_t) sel.back () - 1];
		if (!prev.group ()) return;
		bf::Node n = p->items[(size_t) sel.back ()];
		p->items.erase (p->items.begin () + sel.back ());
		bf::Node &g = p->items[(size_t) sel.back () - 1];
		g.items.push_back (n);
		sel.back () -= 1;
		sel.push_back ((int) g.items.size () - 1);
		changed ();
	}
	void add_field (const std::string &name)
	{
		for (const bm::Field &x : t.fields) if (x.name == name) { insert (field_node (x)); return; }
	}
	void add_child (const bm::Rel &r)
	{
		bf::Node s; s.kind = bf::N_SUBFORM; s.table = r.table; s.link = r.field; s.caption = r.table;
		int key = t.key ();
		s.master = key >= 0 ? t.fields[(size_t) key].name : "rowid";
		insert (s);
	}

	// ---- the properties of a node (a dialog) -----------------------------------------------------------------------
	void properties ()
	{
		bf::Node *n = node (sel);
		if (!n) return;
		bool root = sel.empty ();
		int h = 150 + (n->kind == bf::N_FIELD ? 50 : 0) + (n->kind == bf::N_BUTTON ? 130 : 0) + (n->kind == bf::N_SUBFORM ? 70 : 0) + (root ? 50 : 0);
		long d = ui_dialog_begin (480, h, (long) TR ("Propri\xC3\xA9t\xC3\xA9s"));
		dlg_title (TR (root ? "Le formulaire" : n->kind == bf::N_FIELD ? "Le champ" : n->kind == bf::N_BUTTON ? "Le bouton" : n->kind == bf::N_SUBFORM ? "Le sous-formulaire" : n->kind == bf::N_LABEL ? "Le texte" : "Le groupe"));
		memset (s_dlgFields, 0, sizeof s_dlgFields);
		int y = 56;
		ui_label (20, y, 440, 20, (long) TR (n->kind == bf::N_FIELD ? "\xC3\x89tiquette (vide : le nom du champ)" : n->kind == bf::N_BUTTON ? "Texte du bouton" : n->kind == bf::N_LABEL ? "Texte" : "Titre (vide : aucun)"), ULB_DIM);
		long cap = ui_textbox (20, y + 22, 440, 32, 0);
		ui_w_set_text (cap, (long) n->caption.c_str ());
		s_dlgFields[0] = cap;
		y += 66;
		long lock = 0, act = 0, arg = 0, rows = 0, aAdd = 0, aEdit = 0, aDel = 0;
		if (n->kind == bf::N_FIELD) { lock = ui_checkbox (20, y, 440, 28, (long) TR ("Verrouill\xC3\xA9 : montr\xC3\xA9, pas modifiable"), n->locked); y += 44; }
		if (n->kind == bf::N_BUTTON)
		{
			ui_label (20, y, 440, 20, (long) TR ("Ce qu'il fait"), ULB_DIM);
			act = ui_dropdown (20, y + 22, 440, 32, (long) TR ("Nouvel enregistrement|Enregistrer|Supprimer l'enregistrement|Premier|Pr\xC3\xA9" "c\xC3\xA9" "dent|Suivant|Dernier|Ouvrir un formulaire|Ex\xC3\xA9" "cuter une requ\xC3\xAAte|Montrer un message|Fermer le formulaire"));
			ui_w_set_value (act, n->actions.empty () ? bf::A_SAVE : n->actions[0].kind);
			ui_label (20, y + 64, 440, 20, (long) TR ("Formulaire, requ\xC3\xAAte ou message"), ULB_DIM);
			arg = ui_textbox (20, y + 86, 440, 32, 0);
			ui_w_set_text (arg, (long) (n->actions.empty () ? "" : n->actions[0].arg.c_str ()));
			s_dlgFields[1] = arg;
			y += 130;
		}
		if (n->kind == bf::N_SUBFORM)
		{
			ui_label (20, y, 440, 20, (long) TR ("Lignes montr\xC3\xA9" "es"), ULB_DIM);
			rows = ui_textbox (20, y + 22, 120, 32, 0);
			ui_w_set_text (rows, (long) std::to_string (n->rows).c_str ());
			s_dlgFields[1] = rows;
			y += 70;
		}
		if (root)
		{
			aAdd = ui_checkbox (20, y, 140, 28, (long) TR ("Ajouter"), f.allowAdd);
			aEdit = ui_checkbox (160, y, 140, 28, (long) TR ("Modifier"), f.allowEdit);
			aDel = ui_checkbox (300, y, 140, 28, (long) TR ("Supprimer"), f.allowDelete);
			y += 50;
		}
		long e = ui_dialog_button (d, 0, (long) TR ("OK"), 1, UB_DEFAULT, 460);
		ui_dialog_button (d, 1, (long) TR ("Annuler"), 0, 0, e);
		ui_dialog_cancel (d, 0);
		ui_w_focus (cap);
		long r = ui_dialog_run (d, (long) dlg_fn, 0);
		if (r == 1)
		{
			n->caption = (const char *) ui_w_get_text (cap);
			if (lock) n->locked = ui_w_get_value (lock) != 0;
			if (act)
			{
				bf::Action a; a.kind = (int) ui_w_get_value (act); a.arg = (const char *) ui_w_get_text (arg);
				if (a.kind == bf::A_OPEN_FORM || a.kind == bf::A_RUN_QUERY || a.kind == bf::A_MESSAGE) {} else a.arg.clear ();
				n->actions = { a };
			}
			if (rows) n->rows = wmax (2, wmin (30, atoi ((const char *) ui_w_get_text (rows))));
			if (aAdd) { f.allowAdd = ui_w_get_value (aAdd) != 0; f.allowEdit = ui_w_get_value (aEdit) != 0; f.allowDelete = ui_w_get_value (aDel) != 0; }
			changed ();
		}
		ui_dialog_end (d);
	}

	// ---- drawing ---------------------------------------------------------------------------------------------------
	static const char *pill_of (const bf::Node &n)
	{
		switch (n.kind)
		{
		case bf::N_ROWS: return "Lignes";
		case bf::N_COLS: return "Colonnes";
		case bf::N_FIELD: return n.control == bf::C_MEMO ? "Texte long" : n.control == bf::C_LIST ? "Liste d\xC3\xA9roulante" : n.control == bf::C_CHECK ? "Case" : "Zone de texte";
		case bf::N_BUTTON: return "Bouton";
		case bf::N_SUBFORM: return "Grille";
		default: return "Texte";
		}
	}
	static const char *icon_of (const bf::Node &n)
	{
		switch (n.kind)
		{
		case bf::N_ROWS: return "\xE2\x98\xB0";
		case bf::N_COLS: return "\xE2\x96\xA5";
		case bf::N_FIELD: return n.control == bf::C_CHECK ? "\xE2\x98\x91" : n.control == bf::C_LIST ? "\xE2\x96\xBE" : "\xE2\x96\xAD";
		case bf::N_BUTTON: return "\xE2\x96\xA2";
		case bf::N_SUBFORM: return "\xE2\x96\xA6";
		default: return "T";
		}
	}
	std::string name_of (const bf::Node &n, bool root) const
	{
		if (root) return f.name;
		switch (n.kind)
		{
		case bf::N_FIELD: return n.label ();
		case bf::N_SUBFORM: return n.caption.empty () ? n.table : n.caption;
		case bf::N_BUTTON: case bf::N_LABEL: return n.caption.empty () ? std::string (TR ("(sans texte)")) : n.caption;
		default: return n.caption.empty () ? std::string (TR ("Groupe")) : n.caption;
		}
	}
	void paint (long w, long h)
	{
		hits.clear ();
		ui_fill (0, 0, w, h, jet (J_SURFACE));
		// the data
		ui_fill (0, 0, FD_DATA, h, jet (J_FACE));
		ui_fill (FD_DATA - 1, 0, 1, h, jet (J_LIGNE));
		text (TR ("Donn\xC3\xA9" "es du formulaire"), 14, 26, jet (J_TEXTE1), 13, true);
		int y = 42;
		text (std::string ("\xE2\x96\xA6  ") + f.source, 14, y + 18, accent_text (), 13, true, FD_DATA - 24);
		y += FD_ROW;
		for (const bm::Field &x : t.fields)
		{
			if (y > h - 120) break;
			text (x.name, 34, y + 19, jet (J_TEXTE1), 13, false, FD_DATA - 44);
			hits.push_back ({ 0, y, FD_DATA, FD_ROW - 2, H_FIELD, {}, x.name });
			y += FD_ROW - 4;
		}
		bool kids = false;
		for (const bm::Rel &r : rels) if (!r.parent) kids = true;
		if (kids)
		{
			y += 10;
			text (TR ("Tables li\xC3\xA9" "es"), 14, y + 16, jet (J_TEXTE2), 11, true);
			y += 24;
			for (size_t i = 0; i < rels.size (); i++)
			{
				if (rels[i].parent) continue;
				text (std::string ("\xE2\x96\xA6  ") + rels[i].table, 24, y + 19, jet (J_TEXTE1), 13, false, FD_DATA - 34);
				hits.push_back ({ 0, y, FD_DATA, FD_ROW - 2, H_CHILD, {}, std::to_string (i) });
				y += FD_ROW - 4;
			}
		}
		text (TR ("Un clic sur une donn\xC3\xA9" "e : son contr\xC3\xB4le,"), 14, (int) h - 34, jet (J_TEXTE3), 11, false, FD_DATA - 20);
		text (TR ("apr\xC3\xA8s le n\xC5\x93ud choisi."), 14, (int) h - 16, jet (J_TEXTE3), 11, false, FD_DATA - 20);
		// the tree
		int tx = FD_DATA, tw = wmin (FD_TREE, (int) w - FD_DATA - 320);
		ui_fill (tx + tw - 1, 0, 1, h, jet (J_LIGNE));
		y = 10;
		bf::walk (f.root, [&] (const bf::Node &n, const bf::Path &p, int depth) {
			if (y > h - FD_ROW) return;
			bool on = p == sel;
			if (on) ui_rbox (tx + 6, y, tw - 13, FD_ROW - 2, 6, jet (J_ACCENT_CLAIR), jet (J_ACCENT_CLAIR));
			int x = tx + 12 + depth * 20;
			text (icon_of (n), x, y + 20, n.group () ? jet (J_TEXTE2) : accent_text (), 13);
			std::string nm = name_of (n, p.empty ());
			int nw = wmin (text_w (nm, 13, p.empty () || n.group ()), tw - (x - tx) - 160);
			text (nm, x + 22, y + 20, on ? accent_text () : jet (J_TEXTE1), 13, p.empty () || n.group (), wmax (40, nw + 2));
			std::string pl = std::string (TR (pill_of (n))) + (n.kind == bf::N_FIELD || n.group () ? "  \xE2\x96\xBE" : "");
			int px = x + 22 + wmax (40, nw + 2) + 10, pw = text_w (pl, 11) + 16;
			if (px + pw < tx + tw - 6)
			{
				ui_rbox (px, y + 6, pw, 18, 9, jet (J_LIGNE), jet (J_ELEVE));
				text (pl, px + 8, y + 19, jet (J_TEXTE2), 11);
				hits.push_back ({ px, y + 4, pw, 22, H_PILL, p, "" });
			}
			hits.push_back ({ tx, y, tw, FD_ROW - 2, H_NODE, p, "" });
			y += FD_ROW;
		});
		text (TR ("Double-clic : propri\xC3\xA9t\xC3\xA9s \xC2\xB7 Suppr : retirer"), tx + 12, (int) h - 16, jet (J_TEXTE3), 11, false, tw - 24);
		// the preview: the form laid out at its width in use (the window's, or a phone's), shown smaller when it must
		int ax = tx + tw, aw = (int) w - ax;
		ui_fill (ax, 0, aw, h, desk ());
		int real = phone ? 400 : wmin (F_MAXW + 2 * 18, sw - 2 * F_PAD + 36);
		double sc = wmin (1.0, (double) (aw - 40) / real);
		auto S = [sc] (int v) { return (int) (v * sc + (v >= 0 ? 0.5 : -0.5)); };
		auto PX = [sc] (int px) { return wmax (7, (int) (px * sc + 0.5)); };
		char hd[96];
		snprintf (hd, sizeof hd, sc < 0.99 ? TR ("Aper\xC3\xA7u \xC2\xB7 %d px, r\xC3\xA9" "duit") : TR ("Aper\xC3\xA7u \xC2\xB7 %d px"), real - 36);
		text (hd, ax + 20, 24, jet (J_TEXTE2), 12);
		int cx = ax + 20, cy = 38;
		bf::Metrics m;
		m.text_w = [] (const std::string &s2, int px, bool bold, void *) { return text_w (s2, px, bold); };
		m.ctlH = (int) ui_metric (UMT_CTL);
		std::vector<bf::Placed> pl;
		int ch = bf::layout (f.root, 0, 0, real - 36, m, pl) + 36;
		int cw2 = S (real), chh = wmin (S (ch), (int) h - cy - 34);
		ui_rbox (cx, cy, cw2, chh, 8, jet (J_LIGNE), jet (J_FACE));
		ui_clip (cx + 1, cy + 1, cw2 - 2, chh - 2);
		int ox = cx + S (18), oy = cy + S (18);
		for (const bf::Placed &p : pl)
		{
			const bf::Node &n = *p.n;
			bool on = p.path == sel && !sel.empty ();
			if (p.label.w)
			{
				std::string t2 = n.kind == bf::N_FIELD ? n.label () : n.kind == bf::N_SUBFORM ? (n.caption.empty () ? n.table : n.caption) : n.caption;
				bool field = n.kind == bf::N_FIELD, beside = field && p.label.h > 22;
				int base = beside ? p.label.y + p.label.h / 2 + 5 : p.label.y + p.label.h - 7;
				if (p.bold && p.size >= 20) base = p.label.y + 26;
				text (t2, ox + S (p.label.x), oy + S (base), field ? jet (J_TEXTE2) : jet (J_TEXTE1), PX (field ? 13 : p.size), p.bold, wmax (8, S (p.label.w - 8)));
			}
			if (p.ctl.w)
			{
				int x = ox + S (p.ctl.x), yy = oy + S (p.ctl.y), ww = S (p.ctl.w), hh = S (p.ctl.h);
				if (n.kind == bf::N_BUTTON) { ui_rbox (x, yy, ww, hh, S (7), jet (J_LIGNE_FORTE), jet (J_ELEVE)); text (n.caption, x + S (16), yy + S (22), jet (J_TEXTE1), PX (13), false, wmax (8, ww - S (24))); }
				else if (n.kind == bf::N_SUBFORM)
				{
					ui_rbox (x, yy, ww, hh, S (6), jet (J_LIGNE), jet (J_SURFACE));
					ui_fill (x + 1, yy + 1, ww - 2, S (29), jet (J_FACE));
					bm::Table ct;
					if (g_db.read_table (n.table, ct))
					{
						int fx = x + S (10);
						for (const bm::Field &cf : ct.fields)
						{
							if (cf.name == n.link || (!n.fields.empty () && std::find (n.fields.begin (), n.fields.end (), cf.name) == n.fields.end ())) continue;
							if (fx > x + ww - S (60)) break;
							text (cf.name, fx, yy + S (20), jet (J_TEXTE1), PX (12), true, S (110));
							fx += S (120);
						}
					}
					for (int r = 1; r * 30 + 30 < p.ctl.h; r++) ui_fill (x + 1, yy + S (30 + r * 30), ww - 2, 1, jet (J_LIGNE));
				}
				else if (n.control == bf::C_CHECK) ui_rbox (x + S (4), yy + S (5), S (18), S (18), S (4), jet (J_LIGNE_FORTE), jet (J_SURFACE));
				else
				{
					ui_rbox (x, yy, ww, hh, S (6), jet (J_LIGNE_FORTE), jet (J_SURFACE));
					if (n.control == bf::C_LIST) text ("\xE2\x96\xBE", x + ww - S (20), yy + S (21), jet (J_TEXTE3), PX (12));
				}
				if (on) { ui_frame (x - 3, yy - 3, ww + 6, hh + 6, jet (J_ACCENT)); ui_frame (x - 2, yy - 2, ww + 4, hh + 4, jet (J_ACCENT)); }
			}
			else if (on && p.label.w) ui_frame (ox + S (p.label.x) - 3, oy + S (p.label.y) - 3, S (p.label.w) + 6, S (p.label.h) + 6, jet (J_ACCENT));
		}
		ui_clip (0, 0, 0, 0);
		if (f.view != bf::V_SINGLE)
			text (TR (f.view == bf::V_SPLIT ? "En service : la liste des enregistrements au-dessus, cet enregistrement en dessous." : "En service : une feuille de donn\xC3\xA9" "es (ce formulaire sert pour un enregistrement seul)."),
			      ax + 20, (int) h - 16, jet (J_TEXTE2), 12, false, aw - 40);
	}

	// ---- the mouse, the keys, the widgets ----------------------------------------------------------------------------
	long mouse (long kind, long mx, long my, long info)
	{
		if (kind != 1) return 0;
		ui_w_focus (view);
		int clicks = (int) (info & 255);
		for (const Hit &h : hits)
		{
			if (mx < h.x || mx >= h.x + h.w || my < h.y || my >= h.y + h.h) continue;
			switch (h.what)
			{
			case H_FIELD: add_field (h.s); return 0;
			case H_CHILD: add_child (rels[(size_t) atoi (h.s.c_str ())]); return 0;
			case H_PILL:
			{
				sel = h.p;
				bf::Node *n = node (sel);
				if (!n) return 0;
				std::string items;
				auto add = [&items] (const char *s) { items += TR (s); items += '\0'; };
				if (n->group ()) { add ("Lignes (l'un sous l'autre)"); add ("Colonnes (c\xC3\xB4te \xC3\xA0 c\xC3\xB4te)"); }
				else if (n->kind == bf::N_FIELD) { add ("Zone de texte"); add ("Texte long"); add ("Liste d\xC3\xA9roulante"); add ("Case"); }
				else { ui_view_dirty (view); return 0; }
				items += '\0';
				long k = ui_popup_local (sx + h.x, sy + F_STRIP + h.y + h.h, (long) items.data (), 240);
				if (k >= 0)
				{
					if (n->group ()) n->kind = k == 0 ? bf::N_ROWS : bf::N_COLS;
					else n->control = (int) k;
					changed ();
				}
				ui_view_dirty (view);
				return 0;
			}
			case H_NODE:
				sel = h.p;
				ui_view_dirty (view);
				if (clicks >= 2) properties ();
				return 0;
			}
		}
		return 0;
	}
	long key (long hid, long, long mods)
	{
		bool ctrl = (mods & UI_MOD_CTRL) != 0;
		std::vector<bf::Path> order;
		bf::walk (f.root, [&] (const bf::Node &, const bf::Path &p, int) { order.push_back (p); });
		size_t at = 0;
		for (size_t i = 0; i < order.size (); i++) if (order[i] == sel) at = i;
		switch (hid)
		{
		case KEY_UP: if (ctrl) move (-1); else if (at > 0) { sel = order[at - 1]; ui_view_dirty (view); } return 0;
		case KEY_DOWN: if (ctrl) move (1); else if (at + 1 < order.size ()) { sel = order[at + 1]; ui_view_dirty (view); } return 0;
		case KEY_DELETE: remove (); return 0;
		case KEY_ENTER: properties (); return 0;
		}
		return -1;
	}
	bool widget (long w, long code)
	{
		int k; long *all = widgets (k);
		bool mine = false;
		for (int i = 0; i < k; i++) if (all[i] == w) mine = true;
		if (!mine) return false;
		if (filling) return true;
		if (w == bView && code == UN_CHANGE) { f.view = (int) ui_w_get_value (bView); changed (); return true; }
		if (w == bPhone && (code == UN_CHANGE || code == UN_ACTIVATE)) { phone = ui_w_get_value (bPhone) != 0; ui_view_dirty (view); return true; }
		if (code != UN_ACTIVATE) return true;
		if (w == bSave) { if (on_save) on_save (); }
		else if (w == bRun) { if (on_run) on_run (); }
		else if (w == bGroup) { bf::Node g; g.kind = bf::N_COLS; insert (g); }
		else if (w == bButton)
		{
			bf::Node b; b.kind = bf::N_BUTTON; b.caption = TR ("Enregistrer");
			bf::Action a; a.kind = bf::A_SAVE; b.actions = { a };
			insert (b);
		}
		else if (w == bLabel) { bf::Node l; l.kind = bf::N_LABEL; l.caption = TR ("Un texte"); insert (l); }
		else if (w == bUp) move (-1);
		else if (w == bDown) move (1);
		else if (w == bOut) out ();
		else if (w == bIn) in ();
		else if (w == bDel) remove ();
		ui_w_focus (view);
		return true;
	}
};

} // namespace bu
#endif
