//
// designer.h -- Base's table designer, in the manner of Visual Studio LightSwitch (docs/DESIGN-BASE-DE-DONNEES.md,
// screen c, validated on 01/12): the table in the middle as a card (name, type, required ; « <Ajouter un champ> »),
// its links in it (« Client → Clients », the children as a « collection » line), the tables linked to it around it
// (a click opens one), the chosen field's properties on the right. A relation is made by a dialog that says it in
// sentences. Saving writes the table (model.h: plan_of, apply): a rebuild is said before it is done.
//
#ifndef _base_designer_h
#define _base_designer_h

#include "ui.h"

namespace bu {

static const int D_ROW = 30, D_HEAD = 36, D_COLH = 28, D_BOXW = 210, D_BOXH = 52;

struct Box { int x, y, w, h; std::string table; bool parent; };

struct Designer
{
	long view = 0;
	int vx = 0, vy = 0, vw = 0, vh = 0;
	bm::Table t;
	std::vector<bm::Rel> rels;
	int sel = -1;
	bool dirty = false;
	int cx = 0, cy = 0, cw = 0;			// the card
	std::vector<Box> boxes;
	// the properties (created once by build, laid out by place)
	long p_title = 0, p_name, p_kind, p_req, p_size, p_dflt, p_check, p_msg, p_caption, p_fk, p_ondel, p_index, b_choices, p_lab[11], b_save, b_add, b_rel, b_del;
	int px = 0, py = 0, pw = 0, ph = 0;
	bool shown = false, filling = false;
	std::vector<std::string> tables;		// (the other tables: the link's choices)
	void (*on_open) (const std::string &table) = 0;	// (a linked table clicked)
	void (*on_saved) (const std::string &table) = 0;

	void build ()
	{
		p_title = ui_label (0, 0, 10, 24, (long) "", ULB_TITLE);
		static const char *L[11] = { "Nom", "Type", "", "Taille (caract\xC3\xA8res)", "Valeur par d\xC3\xA9" "faut", "Valide si", "Message", "L\xC3\xA9gende", "Table li\xC3\xA9" "e", "\xC3\x80 la suppression", "Index\xC3\xA9" };
		for (int i = 0; i < 11; i++) p_lab[i] = ui_label (0, 0, 10, 20, (long) TR (L[i]), ULB_DIM);
		p_index = ui_dropdown (0, 0, 10, 30, (long) TR ("Non|Oui|Oui, sans doublons"));
		b_choices = ui_pushbutton (0, 0, 10, 30, (long) TR ("Liste de choix\xE2\x80\xA6"), 0);
		p_name = ui_textbox (0, 0, 10, 30, 0);
		std::string kinds;
		for (int i = 0; i < bm::NKINDS; i++) kinds += (i ? "|" : "") + std::string (TR (bm::KINDS[i].label));
		p_kind = ui_dropdown (0, 0, 10, 30, (long) kinds.c_str ());
		p_req = ui_checkbox (0, 0, 10, 24, (long) TR ("Obligatoire"), 1);
		p_size = ui_textbox (0, 0, 10, 30, 0);
		p_dflt = ui_textbox (0, 0, 10, 30, 0);
		p_check = ui_textbox (0, 0, 10, 30, 0);
		p_msg = ui_textbox (0, 0, 10, 30, 0);
		p_caption = ui_textbox (0, 0, 10, 30, 0);
		p_fk = ui_dropdown (0, 0, 10, 30, (long) "-");
		p_ondel = ui_dropdown (0, 0, 10, 30, (long) TR ("Refuser|Supprimer aussi les enfants|Laisser sans parent"));
		ui_textbox_hint (p_check, (long) TR ("par exemple : >= 0"));
		b_save = ui_pushbutton (0, 0, 10, 32, (long) TR ("Enregistrer la table"), UB_DEFAULT);
		show (false);
	}
	void show (bool on)
	{
		shown = on;
		long all[] = { p_title, p_name, p_kind, p_req, p_size, p_dflt, p_check, p_msg, p_caption, p_fk, p_ondel, p_index, b_choices, b_save };
		for (long w : all) ui_w_show (w, on);
		for (long w : p_lab) ui_w_show (w, on);
		if (on) fill ();
	}
	void place (int x, int y, int w, int h)
	{
		px = x; py = y; pw = w; ph = h;
		if (!shown) return;
		ui_fill (x, y, w, h, jet (J_FACE));			// (le panneau repeint : un widget déplacé n'y laisse pas son image)
		ui_fill (x, y, 1, h, jet (J_LIGNE));
		int lx = x + 16, fw = w - 32, yy = y + 14;
		ui_w_move (p_title, lx, yy, fw, 26); yy += 40;
		auto row = [&] (int li, long wd, int hgt) { ui_w_move (p_lab[li], lx, yy, fw, 20); yy += 21; ui_w_move (wd, lx, yy, fw, hgt); yy += hgt + 10; };
		row (0, p_name, 30); row (1, p_kind, 30);
		ui_w_move (p_lab[2], lx, yy, 1, 1); ui_w_move (p_req, lx, yy, fw, 24); yy += 34;
		bool link = sel >= 0 && sel < (int) t.fields.size () && t.fields[sel].kind == bm::K_LINK;
		bool text = sel >= 0 && sel < (int) t.fields.size () && t.fields[sel].kind == bm::K_TEXT;
		ui_w_show (p_size, shown && text); ui_w_show (p_lab[3], shown && text);
		if (text) row (3, p_size, 30);
		ui_w_show (b_choices, shown && text);
		if (text)
		{
			std::string lab = std::string (TR ("Liste de choix\xE2\x80\xA6"));
			if (!t.fields[sel].choices.empty ()) lab += " (" + std::to_string (t.fields[sel].choices.size ()) + ")";
			ui_w_set_text (b_choices, (long) lab.c_str ());
			ui_w_move (b_choices, lx, yy, fw, 30); yy += 40;
		}
		bool canIndex = sel >= 0 && sel < (int) t.fields.size () && t.fields[sel].kind != bm::K_AUTO && t.fields[sel].kind != bm::K_BLOB;
		ui_w_show (p_index, shown && canIndex); ui_w_show (p_lab[10], shown && canIndex);
		if (canIndex) row (10, p_index, 30);
		ui_w_show (p_fk, shown && link); ui_w_show (p_lab[8], shown && link);
		ui_w_show (p_ondel, shown && link); ui_w_show (p_lab[9], shown && link);
		if (link) { row (8, p_fk, 30); row (9, p_ondel, 30); }
		row (4, p_dflt, 30); row (5, p_check, 30); row (6, p_msg, 30); row (7, p_caption, 30);
		ui_w_move (b_save, lx, wmin (yy + 6, y + h - 46), fw, 32);
		ui_w_draw (0);
		ui_update (x, y, w, h);
	}
	std::string singular (const std::string &s) const
	{
		std::string r = s;
		if (r.size () > 3 && r.back () == 's') r.pop_back ();
		return r;
	}

	// ---- the table ----------------------------------------------------------------------------------------------
	void open (const std::string &name)
	{
		t = bm::Table ();
		if (!g_db.read_table (name, t)) { t.name = name; }
		after_load ();
	}
	void open_new (const std::string &name)
	{
		t = bm::Table (); t.name = name;
		bm::Field f; f.name = "N\xC2\xB0"; f.kind = bm::K_AUTO;
		t.fields.push_back (f);
		after_load ();
		dirty = true;
	}
	void after_load ()
	{
		rels = t.orig.empty () ? std::vector<bm::Rel> () : g_db.relations (t.orig);
		tables.clear ();
		for (auto &o : g_db.objects ()) if (o.second == "table") tables.push_back (o.first);
		std::string fks;
		for (size_t i = 0; i < tables.size (); i++) fks += (i ? "|" : "") + tables[i];
		ui_w_destroy (p_fk);
		p_fk = ui_dropdown (0, 0, 10, 30, (long) (fks.empty () ? "-" : fks.c_str ()));
		sel = t.fields.size () > 1 ? 1 : t.fields.empty () ? -1 : 0;
		dirty = false;
		fill ();
		place (px, py, pw, ph);
		ui_view_dirty (view);
	}
	void fill ()
	{
		if (!p_title) return;
		filling = true;
		std::string tt = std::string (TR ("Champ : ")) + (sel >= 0 && sel < (int) t.fields.size () ? t.fields[sel].name : std::string ("-"));
		ui_w_set_text (p_title, (long) tt.c_str ());
		bool ok = sel >= 0 && sel < (int) t.fields.size ();
		bm::Field e;
		const bm::Field &f = ok ? t.fields[sel] : e;
		ui_w_set_text (p_name, (long) f.name.c_str ());
		ui_w_set_value (p_kind, f.kind);
		ui_w_set_value (p_req, f.required);
		ui_w_set_text (p_size, (long) (f.size ? std::to_string (f.size) : std::string ()).c_str ());
		ui_w_set_text (p_dflt, (long) f.dflt.c_str ());
		ui_w_set_text (p_check, (long) f.check.c_str ());
		ui_w_set_text (p_msg, (long) f.msg.c_str ());
		ui_w_set_text (p_caption, (long) f.caption.c_str ());
		for (size_t i = 0; i < tables.size (); i++) if (tables[i] == f.fkTable) ui_w_set_value (p_fk, (long) i);
		ui_w_set_value (p_ondel, f.onDelete);
		ui_w_set_value (p_index, f.index);
		long all[] = { p_name, p_kind, p_req, p_size, p_dflt, p_check, p_msg, p_caption, p_fk, p_ondel, p_index };
		for (long w : all) ui_w_enable (w, ok && !(f.kind == bm::K_AUTO && w != p_name && w != p_caption));
		filling = false;
	}
	// a property widget changed -> true if it was one of ours
	bool changed (long w)
	{
		long all[] = { p_name, p_kind, p_req, p_size, p_dflt, p_check, p_msg, p_caption, p_fk, p_ondel, p_index, b_choices };
		bool ours = false;
		for (long x : all) if (x == w) ours = true;
		if (!ours || filling || sel < 0 || sel >= (int) t.fields.size ()) return ours;
		bm::Field &f = t.fields[sel];
		if (w == p_name) f.name = (const char *) ui_w_get_text (p_name);
		else if (w == p_kind)
		{
			int k = (int) ui_w_get_value (p_kind);
			if (k == bm::K_AUTO && t.key () >= 0 && t.key () != sel) { ui_w_set_value (p_kind, f.kind); say ("Base", TR ("La table a d\xC3\xA9j\xC3\xA0 un NumeroAuto (sa cl\xC3\xA9).")); return true; }
			f.kind = k;
			if (k == bm::K_LINK && f.fkTable.empty () && !tables.empty ()) f.fkTable = tables[0];
			place (px, py, pw, ph);
		}
		else if (w == p_req) f.required = ui_w_get_value (p_req) != 0;
		else if (w == p_size) f.size = atoi ((const char *) ui_w_get_text (p_size));
		else if (w == p_dflt) f.dflt = (const char *) ui_w_get_text (p_dflt);
		else if (w == p_check) f.check = check_sql ((const char *) ui_w_get_text (p_check), f.name);
		else if (w == p_msg) f.msg = (const char *) ui_w_get_text (p_msg);
		else if (w == p_caption) f.caption = (const char *) ui_w_get_text (p_caption);
		else if (w == p_fk) { long i = ui_w_get_value (p_fk); if (i >= 0 && i < (long) tables.size ()) f.fkTable = tables[(size_t) i]; }
		else if (w == p_ondel) f.onDelete = (int) ui_w_get_value (p_ondel);
		else if (w == p_index) f.index = (int) ui_w_get_value (p_index);
		else if (w == b_choices) { choices_dialog (f); place (px, py, pw, ph); }
		dirty = true;
		ui_view_dirty (view);
		return true;
	}
	// « >= 0 », « Est Pas Null », « < 100 » (Access) -> SQL on the field ; what is already SQL stays
	static std::string check_sql (const std::string &in, const std::string &field)
	{
		std::string s = in;
		while (!s.empty () && s[0] == ' ') s.erase (0, 1);
		if (s.empty ()) return s;
		if (s[0] == '<' || s[0] == '>' || s[0] == '=' || (s[0] == '!' && s.size () > 1 && s[1] == '=')) return bm::qi (field) + " " + s;
		std::string l; for (char c : s) l += (char) tolower ((unsigned char) c);
		if (l == "est pas null" || l == "is not null") return bm::qi (field) + " IS NOT NULL";
		if (l.compare (0, 5, "entre") == 0 || l.compare (0, 7, "between") == 0)
		{
			std::string r = s.substr (l[0] == 'e' ? 5 : 7);
			size_t et = r.find (" Et "); if (et == std::string::npos) et = r.find (" et ");
			if (et != std::string::npos) r.replace (et, 4, " AND ");
			return bm::qi (field) + " BETWEEN" + r;
		}
		return s;
	}
	// A text's choice list (screen c, state 3): one value per line, « valeur gardée = texte affiché » or just the text.
	void choices_dialog (bm::Field &f)
	{
		long d = ui_dialog_begin (520, 470, (long) TR ("Liste de choix"));
		std::string title = std::string (TR ("Liste de choix : ")) + f.name;
		dlg_title (title.c_str ());
		ui_label (20, 50, 480, 40, (long) TR ("Une valeur par ligne. \xC2\xAB valeur = texte affich\xC3\xA9 \xC2\xBB garde la valeur et montre le texte. La base refuse toute autre valeur."), ULB_DIM);
		long ta = ui_textarea (20, 96, 480, 290, 0);
		std::string cur;
		for (auto &c : f.choices) cur += c.first + (c.second != c.first ? " = " + c.second : "") + "\n";
		ui_w_set_text (ta, (long) cur.c_str ());
		long e = ui_dialog_button (d, 0, (long) TR ("OK"), 1, UB_DEFAULT, 500);
		ui_dialog_button (d, 1, (long) TR ("Annuler"), 0, 0, e);
		ui_dialog_cancel (d, 0);
		memset (s_dlgFields, 0, sizeof s_dlgFields);
		ui_w_focus (ta);
		long r = ui_dialog_run (d, (long) dlg_fn, 0);
		std::string txt = (const char *) ui_w_get_text (ta);
		ui_dialog_end (d);
		if (r != 1) return;
		auto trim = [] (std::string s) { while (!s.empty () && (s[0] == ' ' || s[0] == '\t')) s.erase (0, 1); while (!s.empty () && (s.back () == ' ' || s.back () == '\r' || s.back () == '\t')) s.pop_back (); return s; };
		f.choices.clear ();
		for (size_t a = 0; a <= txt.size ();)
		{
			size_t e2 = txt.find ('\n', a); if (e2 == std::string::npos) e2 = txt.size ();
			std::string line = trim (txt.substr (a, e2 - a)); a = e2 + 1;
			if (line.empty ()) continue;
			size_t eq = line.find (" = ");
			std::string v = trim (eq == std::string::npos ? line : line.substr (0, eq)), l = eq == std::string::npos ? v : trim (line.substr (eq + 3));
			f.choices.push_back ({ v, l });
		}
		dirty = true;
		ui_view_dirty (view);
	}
	void add_field (const std::string &name)
	{
		bm::Field f; f.name = name; f.kind = bm::K_TEXT;
		t.fields.push_back (f);
		sel = (int) t.fields.size () - 1;
		dirty = true;
		fill (); place (px, py, pw, ph);
		ui_view_dirty (view);
	}
	void delete_field ()
	{
		if (sel < 0 || sel >= (int) t.fields.size ()) return;
		if (t.fields[sel].kind == bm::K_AUTO) { say ("Base", TR ("Le NumeroAuto est la cl\xC3\xA9 de la table : il reste.")); return; }
		t.fields.erase (t.fields.begin () + sel);
		if (sel >= (int) t.fields.size ()) sel = (int) t.fields.size () - 1;
		dirty = true;
		fill (); place (px, py, pw, ph);
		ui_view_dirty (view);
	}
	// -> true when written
	bool save ()
	{
		if (t.name.empty ()) return false;
		for (const bm::Field &f : t.fields) if (f.name.empty ()) { say ("Base", TR ("Un champ n'a pas de nom.")); return false; }
		for (size_t i = 0; i < t.fields.size (); i++) for (size_t j = i + 1; j < t.fields.size (); j++)
			if (!strcasecmp (t.fields[i].name.c_str (), t.fields[j].name.c_str ())) { say ("Base", std::string (TR ("Deux champs ont le m\xC3\xAAme nom : ")) + t.fields[i].name); return false; }
		bm::Plan p = bm::plan_of (g_db, t);
		if (p.rebuild)
		{
			char b[400];
			snprintf (b, sizeof b, TR ("Enregistrer va reconstruire la table %s (%lld lignes recopi\xC3\xA9" "es, les valeurs converties vers leur nouveau type). Continuer ?"), t.orig.c_str (), p.rows);
			if (ui_message ((long) "Base", (long) b, UM_YESNO) != 1) return false;
		}
		std::string err = bm::apply (g_db, t);
		if (!err.empty ()) { say (TR ("La table n'est pas enregistr\xC3\xA9" "e"), err); return false; }
		std::string name = t.name;
		open (name);
		if (on_saved) on_saved (name);
		return true;
	}

	// ---- a relation, said in sentences ---------------------------------------------------------------------------
	long r_dir = 0, r_tab = 0, r_req = 0, r_del = 0, r_name = 0, r_says = 0, r_says2 = 0, r_says3 = 0;
	static Designer *s_me;
	static long rel_change (long w)
	{
		(void) w;
		s_me->rel_sentences ();
		return 0;
	}
	void rel_sentences ()
	{
		if (tables.empty ()) return;
		long ti = ui_w_get_value (r_tab);
		std::string other = ti >= 0 && ti < (long) tables.size () ? tables[(size_t) ti] : "";
		bool here = ui_w_get_value (r_dir) == 0;		// 0: this table points to the other (it is the child)
		std::string child = here ? t.name : other, parent = here ? other : t.name;
		bool req = ui_w_get_value (r_req) != 0;
		int od = (int) ui_w_get_value (r_del);
		// (des phrases sans genre : « une ligne de Clients », pas « un(e) Client »)
		const char *Q1 = "\xC2\xAB\xC2\xA0", *Q2 = "\xC2\xA0\xC2\xBB";
		std::string C = Q1 + child + Q2, P = Q1 + parent + Q2;
		std::string s1 = std::string (TR ("Chaque ligne de ")) + C + (req ? TR (" doit avoir son parent dans ") : TR (" peut avoir un parent dans ")) + P + ".";
		std::string s2 = std::string (TR ("Une ligne de ")) + P + TR (" peut avoir plusieurs lignes dans ") + C + ".";
		std::string s3 = od == 0 ? std::string (TR ("Une ligne de ")) + P + TR (" qui en a ne peut pas \xC3\xAAtre supprim\xC3\xA9" "e.")
			       : od == 1 ? std::string (TR ("Supprimer une ligne de ")) + P + TR (" supprime aussi ses lignes de ") + C + "."
			       : std::string (TR ("Supprimer une ligne de ")) + P + TR (" laisse ses lignes de ") + C + TR (" sans parent.");
		ui_w_set_text (r_says, (long) s1.c_str ());
		ui_w_set_text (r_says2, (long) s2.c_str ());
		ui_w_set_text (r_says3, (long) s3.c_str ());
		std::string nm = here ? singular (other) : singular (t.name);
		if (!filling) ui_w_set_text (r_name, (long) nm.c_str ());
	}
	void relation_dialog ()
	{
		if (t.orig.empty ()) { say ("Base", TR ("Enregistrez d'abord la table.")); return; }
		if (tables.size () < 2) { say ("Base", TR ("Il faut au moins deux tables pour une relation.")); return; }
		long d = ui_dialog_begin (620, 470, (long) TR ("Nouvelle relation"));
		dlg_title (TR ("Nouvelle relation"));
		ui_label (20, 52, 580, 20, (long) TR ("Ce qui est reli\xC3\xA9"), ULB_DIM);
		std::string dirs = std::string (TR ("Cette table pointe vers")) + "|" + TR ("Cette table est point\xC3\xA9" "e par");
		r_dir = ui_dropdown (20, 74, 280, 32, (long) dirs.c_str ());
		std::string tl;
		for (size_t i = 0; i < tables.size (); i++) tl += (i ? "|" : "") + tables[i];
		r_tab = ui_dropdown (310, 74, 290, 32, (long) tl.c_str ());
		for (size_t i = 0; i < tables.size (); i++) if (tables[i] != t.orig) { ui_w_set_value (r_tab, (long) i); break; }
		ui_label (20, 118, 280, 20, (long) TR ("Nom du champ de lien"), ULB_DIM);
		r_name = ui_textbox (20, 140, 280, 32, 0);
		ui_label (310, 118, 290, 20, (long) TR ("\xC3\x80 la suppression du parent"), ULB_DIM);
		r_del = ui_dropdown (310, 140, 290, 32, (long) TR ("Refuser|Supprimer aussi les enfants|Laisser sans parent"));
		r_req = ui_checkbox (20, 186, 580, 24, (long) TR ("Obligatoire (chaque enfant doit avoir un parent)"), 1);
		ui_w_set_value (r_req, 0);
		ui_label (20, 226, 580, 20, (long) TR ("Ce que dit la relation"), ULB_DIM);
		r_says = ui_label (20, 252, 580, 24, (long) "", 0);
		r_says2 = ui_label (20, 280, 580, 24, (long) "", 0);
		r_says3 = ui_label (20, 308, 580, 24, (long) "", 0);
		long e = ui_dialog_button (d, 0, (long) TR ("Cr\xC3\xA9" "er la relation"), 1, UB_DEFAULT, 600);
		ui_dialog_button (d, 1, (long) TR ("Annuler"), 0, 0, e);
		ui_dialog_cancel (d, 0);
		s_me = this; s_dlgChange = rel_change;
		rel_sentences ();
		memset (s_dlgFields, 0, sizeof s_dlgFields); s_dlgFields[0] = r_name;
		long r = ui_dialog_run (d, (long) dlg_fn, 0);
		bool here = ui_w_get_value (r_dir) == 0;
		long ti = ui_w_get_value (r_tab);
		std::string other = ti >= 0 && ti < (long) tables.size () ? tables[(size_t) ti] : "";
		std::string name = (const char *) ui_w_get_text (r_name);
		bool req = ui_w_get_value (r_req) != 0;
		int od = (int) ui_w_get_value (r_del);
		ui_dialog_end (d);
		s_dlgChange = 0;
		if (r != 1 || other.empty () || name.empty ()) return;
		// the link field goes in the child: this table, or the other one (written at once)
		bm::Field f; f.name = name; f.kind = bm::K_LINK; f.fkTable = here ? other : t.orig; f.onDelete = od; f.required = req;
		if (here)
		{
			t.fields.push_back (f); sel = (int) t.fields.size () - 1; dirty = true;
			fill (); place (px, py, pw, ph); ui_view_dirty (view);
			return;
		}
		bm::Table o;
		if (!g_db.read_table (other, o)) return;
		o.fields.push_back (f);
		bm::Plan p = bm::plan_of (g_db, o);
		if (p.rebuild)
		{
			char b[300]; snprintf (b, sizeof b, TR ("La table %s va \xC3\xAAtre reconstruite (%lld lignes). Continuer ?"), other.c_str (), p.rows);
			if (ui_message ((long) "Base", (long) b, UM_YESNO) != 1) return;
		}
		std::string err = bm::apply (g_db, o);
		if (!err.empty ()) { say (TR ("La relation n'est pas cr\xC3\xA9\xC3\xA9" "e"), err); return; }
		rels = g_db.relations (t.orig);
		ui_view_dirty (view);
		if (on_saved) on_saved (other);
	}

	// ---- drawing ------------------------------------------------------------------------------------------------
	void paint (long w, long h)
	{
		vw = (int) w; vh = (int) h;
		ui_fill (0, 0, w, h, jet (J_SURFACE));
		std::vector<const bm::Rel *> parents, children;
		for (const bm::Rel &r : rels) (r.parent ? parents : children).push_back (&r);
		int rows = (int) t.fields.size () + (int) children.size () + 1;
		cw = wmin (640, wmax (360, (int) w - (children.empty () ? 80 : D_BOXW + 150)));
		cx = 40;
		cy = parents.empty () ? 60 : 60 + D_BOXH + 50;
		int chh = D_HEAD + D_COLH + rows * D_ROW;
		text (TR ("Les tables li\xC3\xA9" "es \xC3\xA0 celle-ci : un clic ouvre la table. Double-clic sur le nom de la table : le renommer."), 40, 30, jet (J_TEXTE2), 13);
		boxes.clear ();
		unsigned line = jet (J_TEXTE3);
		for (size_t i = 0; i < parents.size (); i++)
		{
			Box b { cx + 60 + (int) i * (D_BOXW + 30), 60, D_BOXW, D_BOXH, parents[i]->table, true };
			boxes.push_back (b);
			int lx = b.x + 40;
			ui_fill (lx, b.y + b.h, 2, cy - b.y - b.h, line);
			text ("1", lx + 6, b.y + b.h + 16, jet (J_TEXTE1), 12, true);
			text ("\xE2\x88\x9E", lx + 6, cy - 6, jet (J_TEXTE1), 13, true);
		}
		for (size_t i = 0; i < children.size (); i++)
		{
			int ry = cy + D_HEAD + D_COLH + (int) (t.fields.size () + i) * D_ROW + D_ROW / 2;
			Box b { wmin (cx + cw + 70, (int) w - D_BOXW - 12), cy + (int) i * (D_BOXH + 24), D_BOXW, D_BOXH, children[i]->table, false };
			boxes.push_back (b);
			int by = b.y + b.h / 2;
			ui_fill (cx + cw, ry, 35, 2, line);
			ui_fill (cx + cw + 35, wmin (ry, by), 2, abs (by - ry) + 2, line);
			ui_fill (cx + cw + 35, by, 35, 2, line);
			text ("1", cx + cw + 6, ry - 6, jet (J_TEXTE1), 12, true);
			text ("\xE2\x88\x9E", b.x - 18, by - 6, jet (J_TEXTE1), 13, true);
		}
		for (const Box &b : boxes)
		{
			ui_rbox (b.x - 1, b.y - 1, b.w + 2, b.h + 2, 8, jet (J_LIGNE_FORTE), jet (J_LIGNE_FORTE));
			ui_rbox (b.x, b.y, b.w, b.h, 7, jet (J_SURFACE), jet (J_SURFACE));
			ui_fill (b.x, b.y + 4, b.w, 22, jet (J_FACE));
			text (b.table, b.x + 10, b.y + 20, jet (J_TEXTE1), 13, true, b.w - 20);
			std::string sub;
			for (const bm::Rel &r : rels) if (r.table == b.table) sub = b.parent ? std::string (TR ("vers ")) + r.field : r.field + " \xE2\x86\x92 " + t.name;
			text (sub, b.x + 10, b.y + 44, jet (J_TEXTE2), 12, false, b.w - 20);
		}
		// the card
		ui_rbox (cx - 1, cy - 1, cw + 2, chh + 2, 10, jet (J_LIGNE_FORTE), jet (J_LIGNE_FORTE));
		ui_rbox (cx, cy, cw, chh, 9, jet (J_SURFACE), jet (J_SURFACE));
		ui_rbox (cx, cy, cw, D_HEAD, 9, jet (J_ACCENT), jet (J_ACCENT));
		ui_fill (cx, cy + D_HEAD - 9, cw, 9, jet (J_ACCENT));
		text (t.name + (dirty ? " *" : ""), cx + 14, cy + 24, 0xFFFFFF, 15, true, cw - 160);
		if (!t.orig.empty ())
		{
			char nb[48]; snprintf (nb, sizeof nb, TR ("%lld lignes"), g_db.count (t.orig));
			text (nb, cx + cw - 14 - text_w (nb, 12), cy + 23, 0xFFFFFF, 12);
		}
		int y = cy + D_HEAD;
		ui_fill (cx, y, cw, D_COLH, jet (J_FACE));
		int c1 = cx + 40, c2 = cx + 40 + (cw - 120) / 2, c3 = cx + cw - 64;
		text (TR ("Nom"), c1, y + 19, jet (J_TEXTE2), 12, true);
		text (TR ("Type"), c2, y + 19, jet (J_TEXTE2), 12, true);
		text (TR ("Oblig."), c3, y + 19, jet (J_TEXTE2), 12, true);
		y += D_COLH;
		for (size_t i = 0; i < t.fields.size (); i++, y += D_ROW)
		{
			const bm::Field &f = t.fields[i];
			if ((int) i == sel) ui_fill (cx, y, cw, D_ROW, jet (J_ACCENT_CLAIR));
			ui_fill (cx, y, cw, 1, jet (J_LIGNE));
			if (f.kind == bm::K_AUTO) text ("\xE2\x98\x85", cx + 12, y + 20, jet (J_ALERTE), 14);		// (★ : la clé)
			else if (f.kind == bm::K_LINK) text ("\xE2\x86\x92", cx + 12, y + 20, accent_text (), 14);	// (→ : un lien)
			text (f.name, c1, y + 20, jet (J_TEXTE1), 14, false, c2 - c1 - 10);
			std::string ty = f.kind == bm::K_LINK ? "\xE2\x86\x92 " + f.fkTable : std::string (TR (bm::KINDS[f.kind].label));
			if (f.kind == bm::K_TEXT && f.size) ty += " (" + std::to_string (f.size) + ")";
			if (!f.choices.empty ()) ty += std::string (" \xC2\xB7 ") + TR ("liste de choix");
			if (f.index) ty += f.index == 2 ? std::string (" \xC2\xB7 ") + TR ("unique") : std::string (" \xC2\xB7 ") + TR ("index\xC3\xA9");
			text (ty, c2, y + 20, f.kind == bm::K_LINK ? accent_text () : jet (J_TEXTE1), 14, false, c3 - c2 - 10);
			if (f.kind != bm::K_AUTO)
			{
				int bx = c3 + 10, by = y + 6;
				ui_rbox (bx, by, 18, 18, 4, f.required ? jet (J_ACCENT) : jet (J_LIGNE_FORTE), f.required ? jet (J_ACCENT) : jet (J_LIGNE_FORTE));
				if (!f.required) ui_rbox (bx + 2, by + 2, 14, 14, 3, jet (J_SURFACE), jet (J_SURFACE));
				else text ("\xE2\x9C\x93", bx + 3, by + 14, 0xFFFFFF, 13, true);
			}
		}
		for (const bm::Rel *r : children)
		{
			ui_fill (cx, y, cw, 1, jet (J_LIGNE));
			text ("\xE2\x87\x8A", cx + 12, y + 20, accent_text (), 13);
			text (r->table, c1, y + 20, jet (J_TEXTE1), 14, false, c2 - c1 - 10);
			text (std::string (TR ("collection")) + " (" + r->field + ")", c2, y + 20, accent_text (), 14, false, c3 - c2 + 50);
			y += D_ROW;
		}
		ui_fill (cx, y, cw, 1, jet (J_LIGNE));
		ui_text ((long) TR ("<Ajouter un champ>"), c1, y + 20, jet (J_TEXTE3), 14, (long) ui.font, 0);
	}
	long mouse (long kind, long mx, long my, long info)
	{
		int clicks = (int) (info & 255);
		if (kind != 1) return 0;
		ui_w_focus (view);
		for (const Box &b : boxes) if (mx >= b.x && mx < b.x + b.w && my >= b.y && my < b.y + b.h) { if (on_open) on_open (b.table); return 0; }
		if (mx < cx || mx >= cx + cw) return 0;
		if (my >= cy && my < cy + D_HEAD && clicks >= 2) { rename_table (); return 0; }
		int y0 = cy + D_HEAD + D_COLH;
		if (my < y0) return 0;
		int i = (my - y0) / D_ROW;
		int nchild = 0; for (const bm::Rel &r : rels) if (!r.parent) nchild++;
		if (i < (int) t.fields.size ())
		{
			sel = i; fill (); place (px, py, pw, ph); ui_view_dirty (view);
			if (mx >= cx + cw - 54 && t.fields[i].kind != bm::K_AUTO) { t.fields[i].required = !t.fields[i].required; dirty = true; fill (); }
			return 0;
		}
		i -= (int) t.fields.size ();
		if (i < nchild) { int k = 0; for (const bm::Rel &r : rels) if (!r.parent && k++ == i && on_open) on_open (r.table); return 0; }
		if (i == nchild) ask_field ();
		return 0;
	}
	void ask_field ()
	{
		char b[128] = "";
		if (ui_ask ((long) TR ("Nouveau champ"), (long) TR ("Nom du champ :"), (long) b, sizeof b) == 1 && b[0]) add_field (b);
	}
	void rename_table ()
	{
		char b[128]; snprintf (b, sizeof b, "%s", t.name.c_str ());
		if (ui_ask ((long) TR ("Renommer la table"), (long) TR ("Nouveau nom :"), (long) b, sizeof b) == 1 && b[0] && t.name != b) { t.name = b; dirty = true; ui_view_dirty (view); }
	}
	long key (long hid, long ch, long mods)
	{
		(void) ch; (void) mods;
		if (hid == KEY_UP && sel > 0) { sel--; fill (); place (px, py, pw, ph); ui_view_dirty (view); return 0; }
		if (hid == KEY_DOWN && sel + 1 < (int) t.fields.size ()) { sel++; fill (); place (px, py, pw, ph); ui_view_dirty (view); return 0; }
		if (hid == KEY_DELETE) { delete_field (); return 0; }
		return -1;			// (Entrée n'ajoute pas de champ : celle qui ferme la question du nom en rouvrait une)
	}
};
Designer *Designer::s_me;

} // namespace bu
#endif
