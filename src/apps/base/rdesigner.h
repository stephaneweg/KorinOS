//
// rdesigner.h -- the report designer (docs/DESIGN-BASE-DE-DONNEES.md, screen h ; study §6.3): Access's bands, each
// with its grey bar (report header, page header, a header and a footer by group, detail, page footer, report
// footer), the controls placed in points (decision of 01/12: positions for the reports ; a 1 mm step). On the left the
// source's fields: a click adds the field's box to the chosen band (and, in the detail, its label to the page header,
// as Access does). A control is moved by dragging it, sized by its corner, a band by its bar's foot ; a double click
// opens its properties (source or expression, size, bold, alignment, can grow, hide duplicates) ; « Regrouper,
// trier » the groups and sorts ; « Page » the paper, its orientation, its margins. The paper is white (the document's
// colours), what is around it follows the theme.
//
#ifndef _base_rdesigner_h
#define _base_rdesigner_h

#include "report.h"

namespace bu {

static const int RD_DATA = 210, RD_BAR = 22;
static const float RD_SNAP = 2.8346f;		// (1 mm, in points)

struct RDesigner
{
	bf::Report r;
	std::string orig;			// its name in the base ("" : not saved yet)
	bm::Table t;				// (the source's fields)
	std::string sourceProblem;
	bool dirty = false, shown = false;
	long view = 0;
	long bSave = 0, bRun = 0, bLabel = 0, bCalc = 0, bLine = 0, bDel = 0, bGroups = 0, bPage = 0;
	int sx = 0, sy = 0;
	int band = -1, ctl = -1;		// the chosen band (a slot, see bands ()) and control
	int scrollY = 0;
	void (*on_save) () = 0;
	void (*on_run) () = 0;
	// (the layout of the canvas: each band's slot at y, its height in px)
	struct Slot { bf::RSection *s; std::string name; int y, bar, h; };
	std::vector<Slot> slots;
	struct FieldHit { int y; std::string name; };
	std::vector<FieldHit> fhits;
	double sc = 1.33;
	int ox = 0;
	// dragging: 0 none, 1 move, 2 size, 3 a band's height
	int drag = 0; int dx0 = 0, dy0 = 0; bf::RCtl orig0; float h0 = 0;

	void build ()
	{
		bSave = ui_pushbutton (-2000, -2000, 120, 32, (long) TR ("Enregistrer"), UB_DEFAULT);
		bRun = ui_pushbutton (-2000, -2000, 110, 32, (long) TR ("\xE2\x96\xA4 Aper\xC3\xA7u"), 0); ui_w_tip (bRun, (long) TR ("L'aper\xC3\xA7u avant impression (enregistr\xC3\xA9 d'abord)"));
		bLabel = ui_pushbutton (-2000, -2000, 90, 32, (long) TR ("+ Texte"), 0);
		bCalc = ui_pushbutton (-2000, -2000, 96, 32, (long) TR ("+ Calcul"), 0); ui_w_tip (bCalc, (long) TR ("=Somme([Montant]) \xC2\xB7 =\"Page \" & [Page] & \" sur \" & [Pages]"));
		bLine = ui_pushbutton (-2000, -2000, 90, 32, (long) TR ("+ Trait"), 0);
		bDel = ui_pushbutton (-2000, -2000, 90, 32, (long) TR ("Retirer"), 0);
		bGroups = ui_pushbutton (-2000, -2000, 170, 32, (long) TR ("Regrouper, trier\xE2\x80\xA6"), 0);
		bPage = ui_pushbutton (-2000, -2000, 90, 32, (long) TR ("Page\xE2\x80\xA6"), 0);
		show (false);
	}
	long *widgets (int &k)
	{
		static long w[8];
		long a[] = { bSave, bRun, bLabel, bCalc, bLine, bDel, bGroups, bPage };
		k = 8; memcpy (w, a, sizeof a);
		return w;
	}
	void show (bool on)
	{
		shown = on;
		if (on) return;
		int k; long *w = widgets (k);
		for (int i = 0; i < k; i++) ui_w_show (w[i], 0);
		if (view) ui_w_show (view, 0);
	}
	void place (int x, int y, int w, int h)
	{
		sx = x; sy = y;
		ui_fill (x, y, w, RP_STRIP, jet (J_FACE));
		ui_fill (x, y + RP_STRIP - 1, w, 1, jet (J_LIGNE));
		int bx = x + 10, by = y + 7;
		auto put = [&] (long wd, int wid, int gap) { bool on = bx + gap + wid <= x + w - 8; if (on) { bx += gap; ui_w_move (wd, bx, by, wid, 32); bx += wid; } ui_w_show (wd, on); };
		put (bSave, 120, 0); put (bRun, 110, 6);
		put (bLabel, 90, 18); put (bCalc, 96, 6); put (bLine, 90, 6); put (bDel, 90, 6);
		put (bGroups, 170, 18); put (bPage, 90, 6);
		ui_w_move (view, x, y + RP_STRIP, w, h - RP_STRIP);
		ui_w_show (view, 1);
		ui_view_dirty (view);
	}

	// ---- opening ---------------------------------------------------------------------------------------------------
	void load_source ()
	{
		FSource s = data_source (g_db, r.source, r.sourceQuery);
		t = s.t; sourceProblem = s.problem;
	}
	void open (const std::string &name)
	{
		r = bf::Report (); r.name = orig = name;
		bf::from_json (g_db.object_def ("report", name), r);
		r.name = name;
		band = -1; ctl = -1; dirty = false; scrollY = 0;
		load_source ();
		if (view) ui_view_dirty (view);
	}
	void open_new (const bf::Report &nr)
	{
		r = nr; orig.clear (); band = -1; ctl = -1; dirty = true; scrollY = 0;
		load_source ();
		if (view) ui_view_dirty (view);
	}
	void changed () { dirty = true; ui_view_dirty (view); }

	// the bands in order (the slots of the canvas)
	std::vector<std::pair<bf::RSection *, std::string>> bands ()
	{
		std::vector<std::pair<bf::RSection *, std::string>> v;
		v.push_back ({ &r.rhead, TR ("En-t\xC3\xAAte d'\xC3\xA9tat") });
		v.push_back ({ &r.phead, TR ("En-t\xC3\xAAte de page") });
		for (bf::RGroup &g : r.groups) if (g.header) v.push_back ({ &g.head, std::string (TR ("En-t\xC3\xAAte de groupe : ")) + g.field });
		v.push_back ({ &r.detail, TR ("D\xC3\xA9tail") });
		for (size_t i = r.groups.size (); i-- > 0;) if (r.groups[i].footer) v.push_back ({ &r.groups[i].foot, std::string (TR ("Pied de groupe : ")) + r.groups[i].field });
		v.push_back ({ &r.pfoot, TR ("Pied de page") });
		v.push_back ({ &r.rfoot, TR ("Pied d'\xC3\xA9tat") });
		return v;
	}
	bf::RSection *sel_band () { auto b = bands (); return band >= 0 && band < (int) b.size () ? b[(size_t) band].first : 0; }
	bf::RCtl *sel_ctl () { bf::RSection *s = sel_band (); return s && ctl >= 0 && ctl < (int) s->ctls.size () ? &s->ctls[(size_t) ctl] : 0; }
	int band_of (bf::RSection *s) { auto b = bands (); for (size_t i = 0; i < b.size (); i++) if (b[i].first == s) return (int) i; return -1; }
	static float snap (float v) { return roundf (v / RD_SNAP) * RD_SNAP; }

	// ---- adding ----------------------------------------------------------------------------------------------------
	// a control in the chosen band (the detail when none), at its first free place on the left, under the others
	void add (bf::RCtl c, bf::RSection *into = 0)
	{
		bf::RSection *s = into ? into : sel_band ();
		if (!s) s = &r.detail;
		if (c.y < 0)
		{
			float y = 2;
			for (const bf::RCtl &o : s->ctls) if (o.x < c.x + c.w && c.x < o.x + o.w && o.y + o.h + 2 > y) y = o.y + o.h + 2;
			c.y = snap (y);
		}
		if (s->h < c.y + c.h + 2) s->h = c.y + c.h + 2;
		s->ctls.push_back (c);
		band = band_of (s); ctl = (int) s->ctls.size () - 1;
		changed ();
	}
	void add_field (const bm::Field &f)
	{
		bf::RSection *s = sel_band ();
		if (!s) s = &r.detail;
		bool num = f.kind == bm::K_INT || f.kind == bm::K_REAL || f.kind == bm::K_MONEY;
		float w = f.kind == bm::K_MEMO ? 160 : f.kind == bm::K_DATE ? 62 : f.kind == bm::K_MONEY ? 72 : num ? 50 : 110;
		if (s == &r.detail)
		{
			// (in the detail: the next column, and its label in the page header above it)
			float x = 0;
			for (const bf::RCtl &o : s->ctls) if (o.x + o.w + 6 > x) x = o.x + o.w + 6;
			if (x + w > r.bodyW ()) x = 0;
			bf::RCtl c = r_text (f.name, snap (x), 1, w, 14, 9, false, num ? bf::RA_RIGHT : bf::RA_LEFT);
			c.canGrow = f.kind == bm::K_MEMO;
			if (s->h < 16) s->h = 16;
			s->ctls.push_back (c);
			bf::RCtl l = r_label (f.caption.empty () ? f.name : f.caption, c.x, 2, w, 14, 9, true, c.align);
			if (r.phead.h < 20) r.phead.h = 20;
			r.phead.ctls.push_back (l);
			band = band_of (s); ctl = (int) s->ctls.size () - 1;
			changed ();
			return;
		}
		bf::RCtl c = r_text (f.name, 0, -1, w, 14, 10, false, num ? bf::RA_RIGHT : bf::RA_LEFT);
		add (c, s);
	}
	void remove ()
	{
		bf::RSection *s = sel_band ();
		if (!s || ctl < 0 || ctl >= (int) s->ctls.size ()) return;
		s->ctls.erase (s->ctls.begin () + ctl);
		ctl = -1;
		changed ();
	}

	// ---- the dialogs ------------------------------------------------------------------------------------------------
	void ctl_props ()
	{
		bf::RCtl *c = sel_ctl ();
		if (!c) return;
		bool txt = c->kind == bf::R_TEXT || c->kind == bf::R_LABEL;
		long d = ui_dialog_begin (520, txt ? 400 : 250, (long) TR ("Propri\xC3\xA9t\xC3\xA9s"));
		dlg_title (TR (c->kind == bf::R_TEXT ? "La zone de texte" : c->kind == bf::R_LABEL ? "Le texte" : "Le trait"));
		memset (s_dlgFields, 0, sizeof s_dlgFields);
		int y = 56;
		long src = 0, size = 0, bold = 0, ital = 0, al = 0, grow = 0, dup = 0;
		if (txt)
		{
			ui_label (20, y, 480, 20, (long) TR (c->kind == bf::R_TEXT ? "Source : un champ, ou =une expression (=Somme([Montant]), [Page], [Pages])" : "Texte"), ULB_DIM);
			src = ui_textbox (20, y + 22, 480, 32, 0);
			ui_w_set_text (src, (long) c->text.c_str ());
			s_dlgFields[0] = src;
			y += 66;
			ui_label (20, y, 120, 20, (long) TR ("Taille (points)"), ULB_DIM);
			size = ui_textbox (20, y + 22, 100, 32, 0);
			char b[32]; snprintf (b, sizeof b, "%g", c->size); ui_w_set_text (size, (long) b);
			s_dlgFields[1] = size;
			bold = ui_checkbox (140, y + 24, 90, 28, (long) TR ("Gras"), c->bold);
			ital = ui_checkbox (240, y + 24, 100, 28, (long) TR ("Italique"), c->italic);
			al = ui_dropdown (350, y + 22, 150, 32, (long) TR ("\xC3\x80 gauche|Au centre|\xC3\x80 droite"));
			ui_w_set_value (al, c->align);
			y += 66;
			if (c->kind == bf::R_TEXT)
			{
				grow = ui_checkbox (20, y, 480, 28, (long) TR ("Peut grandir : un long texte passe \xC3\xA0 la ligne, la bande s'allonge"), c->canGrow);
				dup = ui_checkbox (20, y + 32, 480, 28, (long) TR ("Masquer les doublons (comme l'enregistrement d'avant)"), c->hideDup);
				y += 70;
			}
		}
		ui_label (20, y, 480, 20, (long) TR ("Position et taille (points) : X, Y, largeur, hauteur"), ULB_DIM);
		long nb[4];
		float v[4] = { c->x, c->y, c->w, c->h };
		for (int i = 0; i < 4; i++)
		{
			nb[i] = ui_textbox (20 + i * 120, y + 22, 110, 32, 0);
			char b[32]; snprintf (b, sizeof b, "%g", roundf (v[i] * 10) / 10); ui_w_set_text (nb[i], (long) b);
			if (2 + i < 6) s_dlgFields[2 + i] = nb[i];
		}
		long e = ui_dialog_button (d, 0, (long) TR ("OK"), 1, UB_DEFAULT, 500);
		ui_dialog_button (d, 1, (long) TR ("Annuler"), 0, 0, e);
		ui_dialog_cancel (d, 0);
		ui_w_focus (src ? src : nb[0]);
		long res = ui_dialog_run (d, (long) dlg_fn, 0);
		if (res == 1)
		{
			if (src) c->text = (const char *) ui_w_get_text (src);
			if (size) { float s = (float) atof ((const char *) ui_w_get_text (size)); if (s >= 4 && s <= 96) c->size = s; }
			if (bold) c->bold = ui_w_get_value (bold) != 0;
			if (ital) c->italic = ui_w_get_value (ital) != 0;
			if (al) c->align = (int) ui_w_get_value (al);
			if (grow) c->canGrow = ui_w_get_value (grow) != 0;
			if (dup) c->hideDup = ui_w_get_value (dup) != 0;
			float *p[4] = { &c->x, &c->y, &c->w, &c->h };
			for (int i = 0; i < 4; i++)
			{
				const char *s = (const char *) ui_w_get_text (nb[i]);
				for (std::string q = s; !q.empty ();) { for (char &ch : q) if (ch == ',') ch = '.'; *p[i] = (float) atof (q.c_str ()); break; }
			}
			if (c->w < 2) c->w = 2;
			if (c->h < 0) c->h = 0;
			bf::RSection *sb = sel_band ();
			if (sb && sb->h < c->y + c->h) sb->h = c->y + c->h;
			changed ();
		}
		ui_dialog_end (d);
		if (res == 1 && c->kind == bf::R_TEXT && !c->text.empty () && c->text[0] == '=')
		{
			ReportRun rr (g_db);		// (an expression that does not translate: said now, as for the forms)
			if (rr.load (r)) { rr.expr (c->text); if (!rr.problem.empty ()) say (TR ("Expression"), std::string (TR ("Cette expression ne se calcule pas : ")) + rr.problem); }
		}
	}
	void band_props ()
	{
		bf::RSection *s = sel_band ();
		if (!s) return;
		auto b = bands ();
		long d = ui_dialog_begin (480, 300, (long) TR ("Propri\xC3\xA9t\xC3\xA9s"));
		dlg_title (b[(size_t) band].second.c_str ());
		memset (s_dlgFields, 0, sizeof s_dlgFields);
		ui_label (20, 56, 300, 20, (long) TR ("Hauteur (points)"), ULB_DIM);
		long hb = ui_textbox (20, 78, 120, 32, 0);
		char t[32]; snprintf (t, sizeof t, "%g", roundf (s->h * 10) / 10); ui_w_set_text (hb, (long) t);
		s_dlgFields[0] = hb;
		long vis = ui_checkbox (20, 122, 440, 28, (long) TR ("Visible"), s->visible);
		long keep = ui_checkbox (20, 154, 440, 28, (long) TR ("Garder ensemble sur une page"), s->keep);
		long bef = ui_checkbox (20, 186, 440, 28, (long) TR ("Nouvelle page avant"), s->pageBefore);
		long aft = ui_checkbox (20, 218, 440, 28, (long) TR ("Nouvelle page apr\xC3\xA8s"), s->pageAfter);
		long e = ui_dialog_button (d, 0, (long) TR ("OK"), 1, UB_DEFAULT, 460);
		ui_dialog_button (d, 1, (long) TR ("Annuler"), 0, 0, e);
		ui_dialog_cancel (d, 0);
		ui_w_focus (hb);
		if (ui_dialog_run (d, (long) dlg_fn, 0) == 1)
		{
			std::string v = (const char *) ui_w_get_text (hb); for (char &ch : v) if (ch == ',') ch = '.';
			float h = (float) atof (v.c_str ()); if (h >= 0 && h < r.pageH) s->h = h;
			s->visible = ui_w_get_value (vis) != 0; s->keep = ui_w_get_value (keep) != 0;
			s->pageBefore = ui_w_get_value (bef) != 0; s->pageAfter = ui_w_get_value (aft) != 0;
			changed ();
		}
		ui_dialog_end (d);
	}
	// « Regrouper, trier » : three group levels and two sorts, each a field of the source (« — » : none)
	void groups_dialog ()
	{
		std::string items = "\xE2\x80\x94";
		for (const bm::Field &f : t.fields) { std::string n = f.name; for (char &c : n) if (c == '|') c = '/'; items += "|" + n; }
		auto at = [&] (const std::string &f) { for (size_t i = 0; i < t.fields.size (); i++) if (t.fields[i].name == f) return (long) i + 1; return 0L; };
		long d = ui_dialog_begin (560, 420, (long) TR ("Regrouper, trier"));
		dlg_title (TR ("Regrouper, trier, totaliser"));
		memset (s_dlgFields, 0, sizeof s_dlgFields);
		long gf[3], gd[3], gh[3], gfo[3], sf[2], sd[2];
		int y = 56;
		for (int i = 0; i < 3; i++)
		{
			char lab[64]; snprintf (lab, sizeof lab, TR ("Regrouper par (niveau %d)"), i + 1);
			ui_label (20, y, 220, 20, (long) lab, ULB_DIM);
			gf[i] = ui_dropdown (20, y + 22, 200, 32, (long) items.c_str ());
			bool have = i < (int) r.groups.size ();
			ui_w_set_value (gf[i], have ? at (r.groups[(size_t) i].field) : 0);
			gd[i] = ui_checkbox (232, y + 24, 90, 28, (long) TR ("D\xC3\xA9" "croissant"), have && r.groups[(size_t) i].desc);
			gh[i] = ui_checkbox (334, y + 24, 100, 28, (long) TR ("En-t\xC3\xAAte"), !have || r.groups[(size_t) i].header);
			gfo[i] = ui_checkbox (440, y + 24, 100, 28, (long) TR ("Pied"), !have || r.groups[(size_t) i].footer);
			y += 62;
		}
		for (int i = 0; i < 2; i++)
		{
			ui_label (20, y, 220, 20, (long) TR (i ? "Puis trier par" : "Trier les enregistrements par"), ULB_DIM);
			sf[i] = ui_dropdown (20, y + 22, 200, 32, (long) items.c_str ());
			bool have = i < (int) r.sorts.size ();
			ui_w_set_value (sf[i], have ? at (r.sorts[(size_t) i].field) : 0);
			sd[i] = ui_checkbox (232, y + 24, 120, 28, (long) TR ("D\xC3\xA9" "croissant"), have && r.sorts[(size_t) i].desc);
			y += 62;
		}
		long e = ui_dialog_button (d, 0, (long) TR ("OK"), 1, UB_DEFAULT, 540);
		ui_dialog_button (d, 1, (long) TR ("Annuler"), 0, 0, e);
		ui_dialog_cancel (d, 0);
		if (ui_dialog_run (d, (long) dlg_fn, 0) == 1)
		{
			std::vector<bf::RGroup> ng;
			for (int i = 0; i < 3; i++)
			{
				long k = ui_w_get_value (gf[i]);
				if (k <= 0 || k > (long) t.fields.size ()) continue;
				std::string fld = t.fields[(size_t) k - 1].name;
				bf::RGroup g;
				for (const bf::RGroup &o : r.groups) if (o.field == fld) g = o;	// (kept: its bands)
				if (g.field.empty ())		// (a new group: its header shows the field, its footer counts)
				{
					g.field = fld;
					g.head.h = 22; g.head.ctls = { r_text (fld, 0, 3, 250, 16, 11, true) };
					g.foot.h = 20; g.foot.ctls = { r_text ("=Compte(*) & \" enregistrement(s)\"", 0, 3, 250, 14, 9, false) };
				}
				g.desc = ui_w_get_value (gd[i]) != 0; g.header = ui_w_get_value (gh[i]) != 0; g.footer = ui_w_get_value (gfo[i]) != 0;
				ng.push_back (g);
			}
			r.groups = ng;
			r.sorts.clear ();
			for (int i = 0; i < 2; i++)
			{
				long k = ui_w_get_value (sf[i]);
				if (k <= 0 || k > (long) t.fields.size ()) continue;
				bf::RSort s; s.field = t.fields[(size_t) k - 1].name; s.desc = ui_w_get_value (sd[i]) != 0;
				r.sorts.push_back (s);
			}
			band = -1; ctl = -1;
			changed ();
		}
		ui_dialog_end (d);
	}
	void page_dialog ()
	{
		long d = ui_dialog_begin (480, 330, (long) TR ("Page"));
		dlg_title (TR ("La page"));
		memset (s_dlgFields, 0, sizeof s_dlgFields);
		ui_label (20, 56, 200, 20, (long) TR ("Format"), ULB_DIM);
		long fm = ui_dropdown (20, 78, 200, 32, (long) "A4|A5|A3|Letter");
		float a = wmin (r.pageW, r.pageH), b = wmax (r.pageW, r.pageH);
		ui_w_set_value (fm, fabsf (a - 419.5f) < 3 ? 1 : fabsf (a - 841.9f) < 3 ? 2 : fabsf (a - 612) < 3 ? 3 : 0);
		ui_label (240, 56, 200, 20, (long) TR ("Orientation"), ULB_DIM);
		long or_ = ui_dropdown (240, 78, 200, 32, (long) TR ("Portrait|Paysage"));
		ui_w_set_value (or_, r.pageW > r.pageH ? 1 : 0);
		(void) b;
		ui_label (20, 126, 440, 20, (long) TR ("Marges en mm : haut, droite, bas, gauche"), ULB_DIM);
		long mg[4];
		float m[4] = { r.mTop, r.mRight, r.mBottom, r.mLeft };
		for (int i = 0; i < 4; i++)
		{
			mg[i] = ui_textbox (20 + i * 110, 148, 100, 32, 0);
			char t2[32]; snprintf (t2, sizeof t2, "%g", roundf (m[i] / RD_SNAP * 10) / 10); ui_w_set_text (mg[i], (long) t2);
			s_dlgFields[i] = mg[i];
		}
		long e = ui_dialog_button (d, 0, (long) TR ("OK"), 1, UB_DEFAULT, 460);
		ui_dialog_button (d, 1, (long) TR ("Annuler"), 0, 0, e);
		ui_dialog_cancel (d, 0);
		if (ui_dialog_run (d, (long) dlg_fn, 0) == 1)
		{
			static const float F[4][2] = { { 595.3f, 841.9f }, { 419.5f, 595.3f }, { 841.9f, 1190.6f }, { 612, 792 } };
			long k = wmax (0L, wmin (3L, ui_w_get_value (fm)));
			bool land = ui_w_get_value (or_) == 1;
			r.pageW = F[k][land ? 1 : 0]; r.pageH = F[k][land ? 0 : 1];
			float *mp[4] = { &r.mTop, &r.mRight, &r.mBottom, &r.mLeft };
			for (int i = 0; i < 4; i++)
			{
				std::string v = (const char *) ui_w_get_text (mg[i]); for (char &ch : v) if (ch == ',') ch = '.';
				float mm = (float) atof (v.c_str ());
				if (mm >= 0 && mm < 80) *mp[i] = mm * RD_SNAP;
			}
			changed ();
		}
		ui_dialog_end (d);
	}

	// ---- drawing ----------------------------------------------------------------------------------------------------
	void paint (long w, long h)
	{
		ui_fill (0, 0, w, h, jet (J_SURFACE));
		// the data: the source's fields
		ui_fill (0, 0, RD_DATA, h, jet (J_FACE));
		ui_fill (RD_DATA - 1, 0, 1, h, jet (J_LIGNE));
		text (TR ("Donn\xC3\xA9" "es de l'\xC3\xA9tat"), 14, 26, jet (J_TEXTE1), 13, true);
		text (std::string (r.sourceQuery ? "\xE2\x89\xA1  " : "\xE2\x96\xA6  ") + r.source, 14, 52, accent_text (), 13, true, RD_DATA - 24);
		fhits.clear ();
		int y = 66;
		if (!sourceProblem.empty ()) { text (sourceProblem, 14, y + 16, jet (J_DANGER), 11, false, RD_DATA - 24); y += 30; }
		for (const bm::Field &f : t.fields)
		{
			if (y > h - 60) break;
			text (f.name, 30, y + 18, jet (J_TEXTE1), 13, false, RD_DATA - 40);
			fhits.push_back ({ y, f.name });
			y += 26;
		}
		text (TR ("Un clic : le champ dans la bande choisie"), 14, (int) h - 16, jet (J_TEXTE3), 11, false, RD_DATA - 20);
		// the page: its bands, at the page's width (zoomed to fit, at most 133 %, the paper's 96 px an inch)
		int cw = (int) w - RD_DATA;
		sc = wmin (96.0 / 72, (double) (cw - 60) / r.bodyW ());
		if (sc < 0.5) sc = 0.5;
		int pw = (int) lround (r.bodyW () * sc);
		ox = RD_DATA + wmax (30, (cw - pw) / 2);
		ui_fill (RD_DATA, 0, cw, h, desk ());
		slots.clear ();
		auto b = bands ();
		y = 16 - scrollY;
		for (size_t i = 0; i < b.size (); i++)
		{
			bf::RSection *s = b[i].first;
			int bh = (int) lround (s->h * sc);
			Slot sl { s, b[i].second, y, RD_BAR, bh };
			slots.push_back (sl);
			bool on = (int) i == band;
			ui_fill (ox - 1, y, pw + 2, RD_BAR, on ? jet (J_ACCENT_CLAIR) : jet (J_FACE));
			ui_fill (ox - 1, y + RD_BAR - 1, pw + 2, 1, jet (J_LIGNE_FORTE));
			text (std::string (s->visible ? "" : "(") + b[i].second + (s->visible ? "" : ")"), ox + 8, y + 16, on ? accent_text () : jet (J_TEXTE2), 12, true, pw - 16);
			y += RD_BAR;
			ui_fill (ox, y, pw, bh, 0xFFFFFF);			// (the paper)
			for (int gy = 0; gy < bh; gy += (int) lround (RD_SNAP * 5 * sc))	// (a grid of 5 mm, faint)
				for (int gx = 0; gx < pw; gx += (int) lround (RD_SNAP * 5 * sc))
					ui_fill (ox + gx, y + gy, 1, 1, ui_mix (0xFFFFFF, jet (J_ACCENT), 45));
			ui_clip (ox, wmax (0, y), pw, bh);
			for (size_t k = 0; k < s->ctls.size (); k++)
			{
				const bf::RCtl &c = s->ctls[k];
				int x0 = ox + (int) lround (c.x * sc), y0 = y + (int) lround (c.y * sc), x1 = ox + (int) lround ((c.x + c.w) * sc), y1 = y + (int) lround ((c.y + c.h) * sc);
				bool sel = on && (int) k == ctl;
				if (c.kind == bf::R_LINE)
				{
					if (y0 == y1) ui_fill (x0, y0, x1 - x0, wmax (1, (int) lround (c.lineW * sc)), c.rgb);
					else ui_vp_line (x0 * 16, y0 * 16, x1 * 16, y1 * 16, 16, c.rgb);
				}
				else if (c.kind == bf::R_RECT) { ui_frame (x0, y0, x1 - x0, y1 - y0, c.rgb); }
				else
				{
					if (c.kind == bf::R_TEXT) ui_frame (x0, y0, x1 - x0, y1 - y0, ui_mix (0xFFFFFF, jet (J_ACCENT), 90));	// (a box: its frame, faint ; a label: its text alone)
					int px = wmax (6, (int) lround (c.size * sc));
					std::string sh = c.text;
					long f = r_font (c.bold, c.italic);
					int tw = (int) ui_text_width ((long) sh.c_str (), px, f);
					int tx = c.align == bf::RA_RIGHT ? x1 - 3 - tw : c.align == bf::RA_CENTER ? (x0 + x1 - tw) / 2 : x0 + 3;
					ui_clip (wmax (ox, x0), wmax (0, wmax (y, y0)), wmax (1, x1 - wmax (ox, x0)), wmax (1, wmin (y + bh, y1) - wmax (y, y0)));
					ui_text ((long) sh.c_str (), tx, y0 + (int) lround (((c.h * sc - px) / 2) + px * 0.82), c.kind == bf::R_TEXT && sh[0] != '=' ? jet (J_ACCENT) : c.rgb, px, f, 0);
					ui_clip (ox, wmax (0, y), pw, bh);
				}
				if (sel)
				{
					ui_frame (x0 - 2, y0 - 2, x1 - x0 + 4, y1 - y0 + 4, jet (J_ACCENT));
					ui_fill (x1 - 3, y1 - 3, 7, 7, jet (J_ACCENT));		// (the corner: size it)
				}
			}
			ui_clip (0, 0, 0, 0);
			y += bh;
		}
		ui_fill (ox - 1, y, pw + 2, 1, jet (J_LIGNE_FORTE));
		text (TR ("Double-clic : propri\xC3\xA9t\xC3\xA9s \xC2\xB7 tirer : d\xC3\xA9placer, le coin : la taille, le pied d'une bande : sa hauteur \xC2\xB7 Suppr : retirer"),
		      RD_DATA + 16, (int) h - 12, jet (J_TEXTE3), 11, false, cw - 32);
		docH = y + scrollY + 40;
	}
	int docH = 0;

	// ---- the mouse, the keys, the widgets ------------------------------------------------------------------------------
	long mouse (long kind, long mx, long my, long info)
	{
		int clicks = (int) (info & 255);
		if (kind == 1)
		{
			ui_w_focus (view);
			if (mx < RD_DATA)
			{
				for (const FieldHit &fh : fhits)
					if (my >= fh.y && my < fh.y + 24)
						for (const bm::Field &f : t.fields) if (f.name == fh.name) { add_field (f); return 0; }
				return 0;
			}
			for (size_t i = 0; i < slots.size (); i++)
			{
				const Slot &s = slots[i];
				int top = s.y + s.bar, bottom = top + s.h;
				// a band's foot (its last 5 px, or the next bar's first 4): its height
				if (my >= bottom - 5 && my < bottom + 4 && mx >= ox && mx < ox + (int) lround (r.bodyW () * sc))
				{
					band = (int) i; ctl = -1; drag = 3; dy0 = (int) my; h0 = s.s->h;
					ui_view_dirty (view);
					return 0;
				}
				if (my >= s.y && my < top)		// its bar: chosen ; a double click: its properties
				{
					band = (int) i; ctl = -1; drag = 0;
					ui_view_dirty (view);
					if (clicks >= 2) band_props ();
					return 0;
				}
				if (my >= top && my < bottom)
				{
					band = (int) i;
					float px = (float) ((mx - ox) / sc), py = (float) ((my - top) / sc);
					// (the corner of the chosen control first, then the controls from the top)
					bf::RCtl *c = sel_ctl ();
					if (c && fabsf (px - (c->x + c->w)) * sc < 7 && fabsf (py - (c->y + c->h)) * sc < 7) { drag = 2; dx0 = (int) mx; dy0 = (int) my; orig0 = *c; return 0; }
					ctl = -1;
					for (size_t k = s.s->ctls.size (); k-- > 0;)
					{
						const bf::RCtl &o = s.s->ctls[k];
						float hh = wmax (o.h, 4.f), ww = wmax (o.w, 4.f);
						if (px >= o.x - 2 && px <= o.x + ww + 2 && py >= o.y - 2 && py <= o.y + hh + 2) { ctl = (int) k; break; }
					}
					drag = ctl >= 0 ? 1 : 0; dx0 = (int) mx; dy0 = (int) my;
					if (ctl >= 0) orig0 = s.s->ctls[(size_t) ctl];
					ui_view_dirty (view);
					if (clicks >= 2 && ctl >= 0) { drag = 0; ctl_props (); }
					return 0;
				}
			}
			band = -1; ctl = -1;
			ui_view_dirty (view);
			return 0;
		}
		if (kind == 0 && drag && (info >> 8 & 1))
		{
			float ddx = (float) ((mx - dx0) / sc), ddy = (float) ((my - dy0) / sc);
			if (drag == 3) { bf::RSection *s = sel_band (); if (s) { s->h = wmax (0.f, snap (h0 + ddy)); changed (); } return 0; }
			bf::RCtl *c = sel_ctl ();
			if (!c) return 0;
			if (drag == 1)
			{
				c->x = wmax (0.f, wmin (snap (orig0.x + ddx), r.bodyW () - c->w));
				c->y = wmax (0.f, snap (orig0.y + ddy));
			}
			else { c->w = wmax (4.f, snap (orig0.w + ddx)); c->h = wmax (c->kind == bf::R_LINE ? 0.f : 6.f, snap (orig0.h + ddy)); }
			bf::RSection *s = sel_band ();
			if (s && s->h < c->y + c->h) s->h = c->y + c->h;
			changed ();
			return 0;
		}
		if (kind == 2) drag = 0;
		return 0;
	}
	long wheel (long n)
	{
		scrollY = wmax (0, wmin (scrollY - (int) n * 40, wmax (0, docH - 200)));
		ui_view_dirty (view);
		return 0;
	}
	long key (long hid, long, long mods)
	{
		bf::RCtl *c = sel_ctl ();
		float step = (mods & UI_MOD_SHIFT) ? RD_SNAP * 5 : RD_SNAP;
		switch (hid)
		{
		case KEY_DELETE: remove (); return 0;
		case KEY_ENTER: if (c) ctl_props (); else if (sel_band ()) band_props (); return 0;
		case KEY_LEFT: if (c) { c->x = wmax (0.f, c->x - step); changed (); } return 0;
		case KEY_RIGHT: if (c) { c->x = wmin (r.bodyW () - c->w, c->x + step); changed (); } return 0;
		case KEY_UP: if (c) { c->y = wmax (0.f, c->y - step); changed (); } return 0;
		case KEY_DOWN: if (c) { c->y += step; bf::RSection *s = sel_band (); if (s && s->h < c->y + c->h) s->h = c->y + c->h; changed (); } return 0;
		}
		return -1;
	}
	bool widget (long w, long code)
	{
		int k; long *all = widgets (k);
		bool mine = false;
		for (int i = 0; i < k; i++) if (all[i] == w) mine = true;
		if (!mine) return false;
		if (code != UN_ACTIVATE) return true;
		if (w == bSave) { if (on_save) on_save (); }
		else if (w == bRun) { if (on_run) on_run (); }
		else if (w == bLabel) { add (r_label (TR ("Un texte"), 0, -1, 150, 16, 10, false)); ctl_props (); }
		else if (w == bCalc) { add (r_text ("=", 0, -1, 150, 16, 10, false)); ctl_props (); }
		else if (w == bLine) { bf::RCtl l = r_line (0, 0, r.bodyW ()); l.y = -1; l.h = 0; add (l); }
		else if (w == bDel) remove ();
		else if (w == bGroups) groups_dialog ();
		else if (w == bPage) page_dialog ();
		ui_w_focus (view);
		return true;
	}
	std::string status () const
	{
		return std::string (TR ("\xC3\x89tat ")) + r.name + " \xC2\xB7 " + TR ("source : ") + r.source + (dirty ? std::string (" \xC2\xB7 ") + TR ("modifi\xC3\xA9, pas enregistr\xC3\xA9") : "");
	}
};

} // namespace bu
#endif
