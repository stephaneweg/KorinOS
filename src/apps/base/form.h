//
// form.h -- a form in use (docs/DESIGN-BASE-DE-DONNEES.md, screen g): its tree (src/lib/dbforms) laid out for the
// width of the window, real UIKit widgets on the layout's rectangles (text boxes, lists, boxes, buttons), the labels
// and headings drawn in a view under them, the subforms as grids (grid.h) showing the child's records of the record
// shown. A record is written when it is left (another record, another object, the tab closed), in one transaction;
// a value refused by the base comes back in a red band with the field's message. The source is a table (the records
// in its order: rowid) or a select query (read only, its parameters asked when the form opens, its records in its
// order). A calculated control (« =[Prix]*[Quantité] », src/lib/dbforms: translated to SQL) is calculated again as
// the record's fields change ; the widgets are made in the tab order (UIKit's Tab follows their order of making).
//
// Three views (bf::View): one record at a time, a datasheet, or both (the list above, the record below: « Liste et
// détails », the most useful every day).
//
#ifndef _base_form_h
#define _base_form_h

#include <ctype.h>
#include <algorithm>
#include <map>
#include <memory>
#include <dbforms.h>
#include "grid.h"
#include "query.h"

namespace bu {

static const int F_STRIP = 46, F_PAD = 28, F_MAXW = 1100;

// ---- the grids of the forms (subforms, a split form's list): their view's callbacks find them by the view ---------------
static std::vector<Grid *> s_fgrids;
static void (*s_fgridMoved) (Grid *g) = 0;		// (a grid's current record changed: the split form follows)
static void (*s_fgridChanged) () = 0;			// (a record written in a grid: the calculated controls again)
static void fg_changed () { if (s_fgridChanged) s_fgridChanged (); }
static Grid *fgrid_of (long v) { for (Grid *g : s_fgrids) if (g->view == v) return g; return 0; }
static void fg_paint (long v, long w, long h) { if (Grid *g = fgrid_of (v)) g->paint (w, h); }
static long fg_mouse (long v, long k, long x, long y, long i)
{
	Grid *g = fgrid_of (v);
	if (!g) return 0;
	long long was = g->cur;
	long r = g->mouse (k, x, y, i);
	if (g->cur != was && s_fgridMoved) s_fgridMoved (g);
	return r;
}
static long fg_key (long v, long hid, long ch, long m)
{
	Grid *g = fgrid_of (v);
	if (!g) return -1;
	long long was = g->cur;
	long r = g->key (hid, ch, m);
	if (g->cur != was && s_fgridMoved) s_fgridMoved (g);
	return r;
}
static long fg_wheel (long v, long n) { Grid *g = fgrid_of (v); return g ? g->wheel (n) : 0; }

// ---- a form made in one click from a table (« Formulaire rapide », design screen f) ---------------------------------
static bf::Node field_node (const bm::Field &f)
{
	bf::Node n;
	n.kind = bf::N_FIELD;
	n.field = f.name;
	n.control = f.kind == bm::K_MEMO ? bf::C_MEMO : f.kind == bm::K_BOOL ? bf::C_CHECK : (f.kind == bm::K_LINK || !f.choices.empty ()) ? bf::C_LIST : bf::C_TEXT;
	n.locked = f.kind == bm::K_AUTO;
	return n;
}
// The table's fields in two columns (long texts under them), then a subform for each table that points to it.
static bf::Form quick_form (const std::string &name, const bm::Table &t, const std::vector<bm::Rel> &rels, int view)
{
	bf::Form f;
	f.name = name; f.source = t.name; f.view = view;
	f.root.kind = bf::N_ROWS; f.root.caption = name;
	std::vector<const bm::Field *> shown, memos;
	for (const bm::Field &x : t.fields)
		if (x.kind == bm::K_MEMO) memos.push_back (&x);
		else if (x.kind != bm::K_AUTO && x.kind != bm::K_BLOB) shown.push_back (&x);
	bf::Node cols; cols.kind = bf::N_COLS;
	bf::Node left, right; left.kind = right.kind = bf::N_ROWS;
	size_t half = (shown.size () + 1) / 2;
	for (size_t i = 0; i < shown.size (); i++) (i < half ? left : right).items.push_back (field_node (*shown[i]));
	cols.items.push_back (left);
	if (!right.items.empty ()) cols.items.push_back (right);
	f.root.items.push_back (cols);
	for (const bm::Field *m : memos) f.root.items.push_back (field_node (*m));
	int key = t.key ();
	if (key >= 0)
		for (const bm::Rel &r : rels)
			if (!r.parent)
			{
				bf::Node s; s.kind = bf::N_SUBFORM; s.table = r.table; s.link = r.field; s.master = t.fields[(size_t) key].name; s.caption = r.table;
				f.root.items.push_back (s);
			}
	return f;
}

// ---- a form's source: a table, or a select query (its SQL, its parameters, its columns as fields) ----------------------
struct FSource
{
	bm::Table t;			// the fields (a query's: its columns, their kinds when they come from a field)
	bool query = false;
	bq::Built b;			// a query's SQL, parameters, columns
	std::string problem;
	std::string from () const { return query ? "(" + b.sql + ")" : bm::qi (t.name); }
};
static FSource form_source (const bf::Form &f)
{
	FSource s;
	if (!f.sourceQuery)
	{
		if (!g_db.read_table (f.source, s.t)) s.problem = std::string (TR ("La table ")) + f.source + TR (" n'existe pas (ou plus).");
		return s;
	}
	s.query = true;
	bq::Query q;
	q.name = f.source;
	if (!bq::from_json (g_db.object_def ("query", f.source), q)) { s.problem = std::string (TR ("La requ\xC3\xAAte ")) + f.source + TR (" n'existe pas (ou plus)."); return s; }
	if (q.kind != bq::Q_SELECT) { s.problem = TR ("Un formulaire montre une requ\xC3\xAAte de s\xC3\xA9lection, pas une requ\xC3\xAAte qui modifie ou supprime."); return s; }
	s.b = bq::build (g_db, q);
	if (!s.b.error.empty ()) { s.problem = std::string (TR ("La requ\xC3\xAAte ne s'ex\xC3\xA9" "cute pas : ")) + s.b.error; return s; }
	s.t.name = f.source;
	for (size_t i = 0; i < s.b.names.size (); i++)
	{
		bm::Field x; x.name = s.b.names[i];
		x.kind = i < s.b.kinds.size () && s.b.kinds[i] >= 0 ? s.b.kinds[i] : bm::K_TEXT;
		if (x.kind == bm::K_AUTO || x.kind == bm::K_LINK) x.kind = bm::K_INT;	// (no list of a query's link: its number)
		s.t.fields.push_back (x);
	}
	return s;
}

// ---- calculated controls: what their expressions name (src/lib/dbforms translates, SQLite calculates) ------------------
struct CalcEnv
{
	const bm::Table *t;		// the form's fields
	const bf::Node *root;		// (its subforms: an aggregate on a subform's table takes the current record's children)
	std::string from;		// the form's records (an aggregate without a table)
	static int field (const std::string &f, void *c)
	{
		for (const bm::Field &x : ((CalcEnv *) c)->t->fields) if (x.name == f) return x.kind == bm::K_MONEY ? 1 : 0;
		return -1;
	}
	static std::string rows (const std::string &table, bf::ExprOut &o, void *c)
	{
		CalcEnv *e = (CalcEnv *) c;
		if (table.empty ()) return "FROM " + e->from;
		std::string r;
		bf::walk (*e->root, [&] (const bf::Node &n, const bf::Path &, int) {
			if (r.empty () && n.kind == bf::N_SUBFORM && (n.table == table || n.caption == table))
				r = "FROM " + bm::qi (n.table) + " WHERE " + bm::qi (n.link) + " = " + o.param (n.master);
		});
		if (r.empty ()) { bm::Table x; if (g_db.read_table (table, x)) r = "FROM " + bm::qi (x.name); }	// (a whole table)
		return r;
	}
	static int column (const std::string &table, const std::string &f, void *c)
	{
		CalcEnv *e = (CalcEnv *) c;
		std::string tn = table;
		if (table.empty ()) return field (f, c);
		bf::walk (*e->root, [&] (const bf::Node &n, const bf::Path &, int) { if (n.kind == bf::N_SUBFORM && n.caption == table) tn = n.table; });
		bm::Table x;
		if (!g_db.read_table (tn, x)) return -1;
		for (const bm::Field &y : x.fields) if (y.name == f) return y.kind == bm::K_MONEY ? 1 : 0;
		return -1;
	}
	bf::ExprEnv env () { bf::ExprEnv v; v.field = field; v.from = rows; v.column = column; v.ctx = this; return v; }
};
// an expression translated, then tried by SQLite (prepared, not run) -> its SQL, or why not (the designer shows it)
static bf::ExprOut calc_translate (const std::string &expr, const bm::Table &t, const bf::Node &root, const std::string &from, int first)
{
	CalcEnv ce { &t, &root, from };
	bf::ExprEnv env = ce.env ();
	bf::ExprOut o = bf::translate (expr, env, first);
	if (o.error.empty ())
	{
		db_stmt *s;
		if (db_prepare (g_db.c, ("SELECT " + o.sql).c_str (), &s) != DB_OK) o.error = db_error (g_db.c);
		else db_finalize (s);
	}
	return o;
}
static std::string money_text (double euros)
{
	long long v = (long long) (euros * 100 + (euros < 0 ? -0.5 : 0.5)), a = v < 0 ? -v : v;
	std::string i = std::to_string (a / 100), g;
	for (size_t k = 0; k < i.size (); k++) { if (k && (i.size () - k) % 3 == 0) g += "\xC2\xA0"; g += i[k]; }
	char b[64]; snprintf (b, sizeof b, "%s%s,%02lld \xE2\x82\xAC", v < 0 ? "-" : "", g.c_str (), a % 100);
	return b;
}

// ---- the form in use ---------------------------------------------------------------------------------------------------
struct FCtl
{
	bf::Path path;
	const bf::Node *n = 0;
	long w = 0;			// the widget (a field's control, a button)
	int kind = bm::K_TEXT;		// a field's kind
	std::vector<std::string> ids;	// a list: the values kept, in the list's order
	bool ok = true;			// (the field is in the table)
	bool vis = false;		// (placed in sight)
	std::string loaded;		// (its value as shown: only a changed field is written)
	bool calc = false;		// a calculated control: its SQL, the fields it names (?first…), shown in euros
	std::string csql, cerr, cshown;
	std::vector<std::string> cparams;
	bool money = false;
};
struct FSub { bf::Path path; const bf::Node *n = 0; std::unique_ptr<Grid> g; };

struct FormRun
{
	bf::Form form;
	std::string orig;		// (the name it was opened by)
	bm::Table t;
	FSource source;			// (a query: its SQL, its parameters' values asked at the opening)
	std::vector<std::string> qvals;
	bool (*ask_params) (const bq::Built &b, std::vector<std::string> &vals) = 0;
	bool paramsMissing = false;	// (not given: the form opened again from the pane asks them again)
	long view = 0;			// the form's page: labels and headings drawn, the widgets on it
	int vx = 0, vy = 0, vw = 0, vh = 0;
	int scroll = 0, contentH = 0;
	std::vector<bf::Placed> placed;
	std::vector<FCtl> ctls;
	std::vector<FSub> subs;
	std::unique_ptr<Grid> list;	// the split form's list, or the datasheet
	long bFirst = 0, bPrev = 0, bNext = 0, bLast = 0, bNew = 0, bSave = 0, bDel = 0, lPos = 0;
	long long n = 0, cur = 0, rowid = -1;	// records, the one shown (cur == n: a new one), its rowid
	std::map<std::string, std::string> raw;	// the record's values, as the base keeps them
	bool dirty = false, filling = false, shown = false;
	bool needRepaint = false;	// (the page to draw again with its widgets: the window does it before its views)
	std::string error, problem;	// a refused value (the red band) ; why the form cannot show (no table...)
	void (*on_action) (const bf::Action &a) = 0;	// (open a form, run a query, close: the window does them)
	void (*on_state) () = 0;	// (the status bar, the tabs)

	// (a query: read only)
	bool can_add () const { return form.allowAdd && !source.query; }
	bool can_edit () const { return form.allowEdit && !source.query; }
	bool can_delete () const { return form.allowDelete && !source.query; }
	bf::Metrics metrics () const
	{
		bf::Metrics m;
		m.text_w = [] (const std::string &s, int px, bool bold, void *) { return text_w (s, px, bold); };
		m.ctlH = (int) ui_metric (UMT_CTL);
		return m;
	}

	// ---- opening, closing ----------------------------------------------------------------------------------------
	void build_strip ()
	{
		bFirst = ui_pushbutton (-200, -200, 36, 32, (long) "\xE2\x87\xA4", UB_GHOST); ui_w_tip (bFirst, (long) TR ("Premier enregistrement"));
		bPrev = ui_pushbutton (-200, -200, 36, 32, (long) "\xE2\x97\x80", UB_GHOST); ui_w_tip (bPrev, (long) TR ("Pr\xC3\xA9" "c\xC3\xA9" "dent"));
		lPos = ui_label (-200, -200, 120, 24, (long) "", 0);
		bNext = ui_pushbutton (-200, -200, 36, 32, (long) "\xE2\x96\xB6", UB_GHOST); ui_w_tip (bNext, (long) TR ("Suivant"));
		bLast = ui_pushbutton (-200, -200, 36, 32, (long) "\xE2\x87\xA5", UB_GHOST); ui_w_tip (bLast, (long) TR ("Dernier enregistrement"));
		bNew = ui_pushbutton (-200, -200, 110, 32, (long) TR ("+ Nouveau"), 0);
		bSave = ui_pushbutton (-200, -200, 120, 32, (long) TR ("Enregistrer"), 0); ui_w_tip (bSave, (long) TR ("Maj+Entr\xC3\xA9" "e"));
		bDel = ui_pushbutton (-200, -200, 110, 32, (long) TR ("Supprimer"), 0);
		long all[] = { bFirst, bPrev, lPos, bNext, bLast, bNew, bSave, bDel };
		for (long w : all) ui_w_show (w, 0);
	}
	void destroy ()
	{
		for (FCtl &c : ctls) if (c.w) ui_w_destroy (c.w);
		ctls.clear ();
		for (FSub &s : subs) drop_grid (s.g.get ());
		subs.clear ();
		if (list) drop_grid (list.get ());
		list.reset ();
		placed.clear ();
	}
	static void drop_grid (Grid *g)
	{
		for (size_t i = 0; i < s_fgrids.size (); i++) if (s_fgrids[i] == g) { s_fgrids.erase (s_fgrids.begin () + (long) i); break; }
		if (g->edit) ui_w_destroy (g->edit);
		if (g->view) ui_w_destroy (g->view);
	}
	static std::unique_ptr<Grid> make_grid ()
	{
		std::unique_ptr<Grid> g (new Grid ());
		g->view = ui_view (-2000, -2000, 10, 10, UVW_FOCUS);
		ui_w_show (g->view, 0);
		ui_view_on (g->view, (long) fg_paint, (long) fg_mouse, (long) fg_key, (long) fg_wheel);
		g->on_changed = fg_changed;
		g->edit = ui_textbox (-2000, -2000, 10, 28, 0);
		ui_w_show (g->edit, 0);
		s_fgrids.push_back (g.get ());
		return g;
	}
	bool open (const std::string &name)
	{
		destroy ();
		form = bf::Form (); form.name = orig = name;
		error.clear (); problem.clear (); dirty = false; scroll = 0; cur = 0; rowid = -1;
		if (!bf::from_json (g_db.object_def ("form", name), form)) { problem = TR ("La d\xC3\xA9" "finition de ce formulaire ne se lit pas."); return false; }
		form.name = name;
		return start ();
	}
	// (the definition in hand: from the base, or the designer's)
	bool start ()
	{
		destroy ();
		problem.clear (); error.clear ();
		source = form_source (form);
		t = source.t;
		qvals.clear ();
		problem = source.problem;
		paramsMissing = false;
		if (problem.empty () && source.query && !source.b.params.empty () && (!ask_params || !ask_params (source.b, qvals)))
			paramsMissing = true, problem = TR ("Les param\xC3\xA8tres de la requ\xC3\xAAte n'ont pas \xC3\xA9t\xC3\xA9 donn\xC3\xA9s : rouvrez le formulaire pour les donner.");
		if (!problem.empty ()) return false;
		build_controls ();
		if (form.view != bf::V_SINGLE)
		{
			list = make_grid ();
			if (source.query) list->open_sql (form.source, source.b.sql, source.b.names, source.b.kinds, qvals, source.b.pkinds);
			else list->open (form.source, false);
			list->listOnly = form.view == bf::V_SPLIT || !can_edit ();
			if (!form.filter.empty ()) list->fixedWhere = form.filter;
			list->reload ();
		}
		count ();
		load (wmin (cur, n));
		return true;
	}
	const bm::Field *field (const std::string &name) const { for (const bm::Field &f : t.fields) if (f.name == name) return &f; return 0; }
	// the controls, made in the tab order (ranked ones first, then the tree's order)
	void build_controls ()
	{
		CalcEnv ce { &t, &form.root, src () };
		for (const bf::Path &p : bf::tab_order (form.root))
		{
			const bf::Node &nd = *bf::at (form.root, p);
			if (bf::is_calc (nd))
			{
				FCtl c; c.path = p; c.n = &nd; c.calc = true;
				bf::ExprOut o = calc_translate (nd.field, t, form.root, src (), (int) qvals.size () + 1);
				c.csql = o.sql; c.cparams = o.params; c.money = o.money; c.cerr = o.error;
				c.w = ui_textbox (-2000, -2000, 200, 32, UTF_READONLY | (o.money ? UTF_RIGHT : 0));
				ui_w_show (c.w, 0);
				if (!c.cerr.empty ()) ui_w_tip (c.w, (long) c.cerr.c_str ());
				ctls.push_back (std::move (c));
			}
			else if (nd.kind == bf::N_FIELD)
			{
				FCtl c; c.path = p; c.n = &nd;
				const bm::Field *f = field (nd.field);
				c.ok = f != 0;
				c.kind = f ? f->kind : bm::K_TEXT;
				int ctl = f ? nd.control : bf::C_TEXT;
				// a list's entries: the choices, or the linked table's records (more than 2000: a text box, its number)
				std::vector<std::pair<std::string, std::string>> li;
				bool listed = ctl == bf::C_LIST && f && (!f->choices.empty () || link_items (*f, li, 2000));
				if (listed)
				{
					std::string items;
					// (first: none — or, for a required field, « (choisir) »: left so, the base refuses it, nothing is picked for the user)
					items = f->required ? TR ("(choisir)") : "\xE2\x80\x94"; c.ids.push_back ("");
					auto add = [&] (const std::string &id, std::string label) {
						for (char &ch : label) if (ch == '|') ch = '/';
						if (!items.empty () || !c.ids.empty ()) items += "|";
						items += label.empty () ? id : label; c.ids.push_back (id);
					};
					if (!f->choices.empty ()) for (auto &ch : f->choices) add (ch.first, ch.second);
					else for (auto &l : li) add (l.first, l.second);
					c.w = ui_dropdown (-2000, -2000, 200, 32, (long) items.c_str ());
				}
				else if (ctl == bf::C_LIST) c.w = ui_textbox (-2000, -2000, 200, 32, 0);
				else if (ctl == bf::C_CHECK) c.w = ui_checkbox (-2000, -2000, 28, 28, (long) "", 0);
				else if (ctl == bf::C_MEMO) c.w = ui_textarea (-2000, -2000, 200, 90, UTA_FORMTAB);	// (Tab: the next control)
				else c.w = ui_textbox (-2000, -2000, 200, 32, 0);
				ui_w_show (c.w, 0);
				ctls.push_back (std::move (c));
			}
			else if (nd.kind == bf::N_BUTTON)
			{
				FCtl c; c.path = p; c.n = &nd;
				c.w = ui_pushbutton (-2000, -2000, 120, 34, (long) (nd.caption.empty () ? TR ("Bouton") : nd.caption.c_str ()), 0);
				ui_w_show (c.w, 0);
				ctls.push_back (std::move (c));
			}
			else if (nd.kind == bf::N_SUBFORM)
			{
				FSub s; s.path = p; s.n = &nd;
				s.g = make_grid ();
				s.g->open (nd.table, false);
				// (the link to this form: not a column ; only the fields asked for, when there is a list)
				std::vector<GCol> keep;
				for (const GCol &gc : s.g->cols)
				{
					if (gc.name == nd.link) continue;
					if (!nd.fields.empty () && std::find (nd.fields.begin (), nd.fields.end (), gc.name) == nd.fields.end ()) continue;
					keep.push_back (gc);
				}
				s.g->cols = keep;
				s.g->fixedCol = nd.link;
				subs.push_back (std::move (s));
			}
		}
	}
	bool locked_field (const FCtl &c) const
	{
		return c.calc || !can_edit () || c.n->locked || !c.ok || c.kind == bm::K_AUTO || c.kind == bm::K_BLOB || (cur == n && !can_add ());
	}

	// ---- the records ---------------------------------------------------------------------------------------------
	std::string src () const { return source.from () + (form.filter.empty () ? std::string () : " WHERE (" + form.filter + ")"); }
	// a statement on the source (a query's parameters bound: ?1…)
	db_stmt *prep (const std::string &sql) const
	{
		db_stmt *s;
		if (db_prepare (g_db.c, sql.c_str (), &s) != DB_OK) return 0;
		for (size_t i = 0; i < qvals.size () && (int) i < db_bind_count (s); i++) { std::string e; bm::bind_typed (s, (int) i + 1, source.b.pkinds[i], qvals[i], e); }
		return s;
	}
	void count ()
	{
		n = 0;
		if (db_stmt *s = prep ("SELECT count(*) FROM " + src ())) { if (db_step (s) == DB_ROW) n = db_col_int (s, 0); db_finalize (s); }
	}
	// shows the record at i (n: a new one), its values in the controls, the subforms on its children
	void load (long long i)
	{
		cur = wmax (0LL, wmin (i, can_add () ? n : wmax (0LL, n - 1)));
		raw.clear (); rowid = -1;
		std::map<std::string, std::string> shownV;
		if (cur < n)
		{
			// (a query: its own order, no rowid)
			std::string sql = std::string (source.query ? "SELECT NULL, *" : "SELECT rowid, *") + " FROM " + src () + (source.query ? "" : " ORDER BY rowid") + " LIMIT 1 OFFSET " + std::to_string (cur);
			if (db_stmt *s = prep (sql))
			{
				if (db_step (s) == DB_ROW)
				{
					rowid = source.query ? -1 : db_col_int (s, 0);
					for (int k = 1; k < db_cols (s); k++)
					{
						std::string nm = db_col_name (s, k);
						const bm::Field *f = field (nm);
						raw[nm] = db_col_type (s, k) == DB_NULL ? std::string () : bm::str_of (s, k);
						shownV[nm] = bm::show (f ? f->kind : bm::K_TEXT, s, k);
					}
				}
				db_finalize (s);
			}
		}
		filling = true;
		for (FCtl &c : ctls)
		{
			if (c.n->kind != bf::N_FIELD || c.calc) continue;
			std::string r = raw[c.n->field], v = shownV[c.n->field];
			if (cur == n)			// (a new record: the field's default, when it is a plain value)
			{
				const bm::Field *f = field (c.n->field);
				std::string d = f ? f->dflt : "";
				if (d.size () >= 2 && d[0] == '\'') d = d.substr (1, d.size () - 2);
				else if (!d.empty () && !isdigit ((unsigned char) d[0]) && d[0] != '-') d.clear ();
				r = d; v = d;
				if (c.kind == bm::K_MONEY && !d.empty ()) { char b[32]; snprintf (b, sizeof b, "%.2f", atof (d.c_str ()) / 100); v = b; for (char &ch : v) if (ch == '.') ch = ','; }
			}
			if (!c.ids.empty ()) { long k = 0; for (size_t j = 0; j < c.ids.size (); j++) if (c.ids[j] == r) k = (long) j; ui_w_set_value (c.w, k); }
			else if (c.n->control == bf::C_CHECK && c.ok) ui_w_set_value (c.w, r == "1");
			else ui_w_set_text (c.w, (long) v.c_str ());
			ui_w_enable (c.w, !locked_field (c));
			c.loaded = value_of (c);
		}
		filling = false;
		dirty = false;
		recalc ();
		for (FSub &s : subs)
		{
			Grid &g = *s.g;
			g.cancel ();
			std::string m = cur < n ? raw[s.n->master] : "";
			if (cur < n && !m.empty ()) { g.fixedWhere = bm::qi (s.n->link) + " = " + bm::qt (m); g.fixedVal = m; g.readonly = false; }
			else { g.fixedWhere = "0"; g.fixedVal.clear (); g.readonly = true; }	// (a new record: its children once it is written)
			// (the child's link is an integer: compared as one)
			if (cur < n && !m.empty () && m.find_first_not_of ("-0123456789") == std::string::npos) g.fixedWhere = bm::qi (s.n->link) + " = " + m;
			g.cur = 0; g.top = 0;
			g.reload ();
		}
		// (the list follows when it is in the table's order: neither sorted nor filtered by its columns)
		if (list && list->cur != cur && list->sortCol < 0 && !list->filtered ()) { list->cur = cur; list->cacheAt = -1; ui_view_dirty (list->view); }
		pos_text ();
		if (view) ui_view_dirty (view);
		needRepaint = true;
	}
	// The calculated controls again: their expressions on the values shown (a field being typed counts), by SQLite.
	void recalc ()
	{
		for (FCtl &c : ctls)
		{
			if (!c.calc) continue;
			std::string v = "#Erreur";
			if (c.cerr.empty ())
				if (db_stmt *s = prep ("SELECT " + c.csql))
				{
					int first = (int) qvals.size () + 1;
					for (size_t i = 0; i < c.cparams.size (); i++)
					{
						int at = first + (int) i;
						const std::string &f = c.cparams[i];
						const FCtl *typed = 0;
						for (const FCtl &o : ctls) if (!o.calc && o.n->kind == bf::N_FIELD && o.ok && o.n->field == f) typed = &o;
						const bm::Field *fd = field (f);
						std::string e;
						if (typed) { if (!bm::bind_typed (s, at, typed->kind, value_of (*typed), e)) db_bind_null (s, at); }	// (the value typed)
						else
						{
							std::string r = raw[f];		// (a field not on the form: the record's)
							char *end;
							if (r.empty ()) db_bind_null (s, at);
							else if (fd && (fd->kind == bm::K_TEXT || fd->kind == bm::K_MEMO || fd->kind == bm::K_DATE || fd->kind == bm::K_DATETIME)) db_bind_text (s, at, r.c_str (), -1);
							else { long long x = strtoll (r.c_str (), &end, 10); if (!*end) db_bind_int (s, at, x); else { double d = strtod (r.c_str (), &end); if (!*end) db_bind_real (s, at, d); else db_bind_text (s, at, r.c_str (), -1); } }
						}
					}
					if (db_step (s) == DB_ROW)
					{
						int ty = db_col_type (s, 0);
						if (ty == DB_NULL) v.clear ();
						else if (ty == DB_INTEGER || ty == DB_FLOAT)
						{
							double d = db_col_real (s, 0);
							if (c.money) v = money_text (d);
							else if (ty == DB_INTEGER) v = std::to_string (db_col_int (s, 0));
							else { char b[48]; snprintf (b, sizeof b, "%.10g", d); v = b; for (char &ch : v) if (ch == '.') ch = ','; }
						}
						else
						{
							v = bm::str_of (s, 0);
							if (v.size () >= 10 && v[4] == '-' && v[7] == '-' && (v.size () == 10 || v[10] == ' '))	// (a date: as the form shows them)
								v = v.substr (8, 2) + "/" + v.substr (5, 2) + "/" + v.substr (0, 4) + (v.size () > 10 ? " " + v.substr (11, 5) : "");
						}
					}
					db_finalize (s);
				}
			if (v != c.cshown) { c.cshown = v; ui_w_set_text (c.w, (long) v.c_str ()); }
		}
	}
	void pos_text ()
	{
		char b[96];
		if (cur >= n) snprintf (b, sizeof b, TR ("Nouveau (%lld)"), n);
		else snprintf (b, sizeof b, TR ("%lld sur %lld"), cur + 1, n);
		if (lPos) ui_w_set_text (lPos, (long) b);
	}
	std::string value_of (const FCtl &c) const
	{
		if (!c.ids.empty ()) { long k = (long) ui_w_get_value (c.w); return k >= 0 && k < (long) c.ids.size () ? c.ids[(size_t) k] : std::string (); }
		if (c.n->control == bf::C_CHECK) return ui_w_get_value (c.w) ? "1" : "0";
		return (const char *) ui_w_get_text (c.w);
	}
	// writes the record shown when it was changed -> false (and the red band) when the base refuses it
	bool save ()
	{
		for (FSub &s : subs) if (!s.g->commit ()) { error = s.g->error; ui_view_dirty (view); return false; }
		if (list && !list->commit ()) { error = list->error; ui_view_dirty (view); return false; }
		if (!dirty) return true;
		bool isNew = cur >= n;
		std::vector<const FCtl *> w;		// (a new record: every field ; otherwise those changed)
		for (const FCtl &c : ctls) if (c.n->kind == bf::N_FIELD && !locked_field (c) && (isNew || value_of (c) != c.loaded)) w.push_back (&c);
		if (w.empty ()) { dirty = false; return true; }
		std::string sql;
		if (isNew)
		{
			std::string names, qs;
			for (size_t i = 0; i < w.size (); i++) { names += (i ? ", " : "") + bm::qi (w[i]->n->field); qs += (i ? ", ?" : "?") + std::to_string (i + 1); }
			sql = "INSERT INTO " + bm::qi (form.source) + " (" + names + ") VALUES (" + qs + ")";
		}
		else
		{
			sql = "UPDATE " + bm::qi (form.source) + " SET ";
			for (size_t i = 0; i < w.size (); i++) sql += (i ? ", " : "") + bm::qi (w[i]->n->field) + " = ?" + std::to_string (i + 1);
			sql += " WHERE rowid = " + std::to_string (rowid);
		}
		db_begin (g_db.c, DB_IMMEDIATE);
		db_stmt *s;
		int r = db_prepare (g_db.c, sql.c_str (), &s);
		std::string err;
		if (r == DB_OK)
		{
			for (size_t i = 0; i < w.size () && err.empty (); i++)
			{
				std::string e;
				if (!bm::bind_typed (s, (int) i + 1, w[i]->kind, value_of (*w[i]), e)) err = w[i]->n->label () + " : " + TR (e.c_str ());
			}
			r = err.empty () ? db_step (s) : DB_ERROR;
			db_finalize (s);
		}
		if (err.empty () && r != DB_DONE)
		{
			std::string e = db_error (g_db.c), m = g_db.message_for (e);
			if (e.find ("NOT NULL") != std::string::npos)
			{
				size_t d = e.rfind ('.');
				m = std::string (TR ("Ce champ est obligatoire : ")) + (d != std::string::npos ? e.substr (d + 1) : e);
			}
			if (e.find ("FOREIGN KEY") != std::string::npos) m = TR ("Une valeur ne correspond \xC3\xA0 aucun enregistrement de la table li\xC3\xA9" "e.");
			err = m.empty () ? e : m;
		}
		if (!err.empty ())
		{
			db_rollback (g_db.c);
			error = err;
			ui_view_dirty (view);
			needRepaint = true;
			if (on_state) on_state ();
			return false;
		}
		long long id = isNew ? db_last_id (g_db.c) : rowid;
		db_commit (g_db.c);
		error.clear ();
		dirty = false;
		count ();
		if (isNew)			// (the new record: shown, written ; its place among the others)
		{
			db_stmt *q;
			if (db_prepare (g_db.c, ("SELECT count(*) FROM " + src () + (form.filter.empty () ? " WHERE" : " AND") + " rowid < " + std::to_string (id)).c_str (), &q) == DB_OK)
			{ if (db_step (q) == DB_ROW) cur = db_col_int (q, 0); db_finalize (q); }
		}
		if (list) list->reload ();
		load (cur);
		if (on_state) on_state ();
		return true;
	}
	bool go (long long i)
	{
		if (!save ()) return false;
		load (i);
		layout_widgets ();
		repaint ();
		if (on_state) on_state ();
		return true;
	}
	void undo ()		// (Échap: the record as it was)
	{
		error.clear ();
		load (cur);
		if (on_state) on_state ();
	}
	void remove ()
	{
		if (!can_delete () || cur >= n) return;
		if (ui_message ((long) "Base", (long) TR ("Supprimer cet enregistrement ? Cela ne peut pas \xC3\xAAtre annul\xC3\xA9."), UM_YESNO) != 1) return;
		if (!g_db.exec ("DELETE FROM " + bm::qi (form.source) + " WHERE rowid = " + std::to_string (rowid)))
		{
			error = g_db.error.find ("FOREIGN KEY") != std::string::npos ? std::string (TR ("Des enregistrements d'une autre table pointent vers celui-ci : il ne peut pas \xC3\xAAtre supprim\xC3\xA9.")) : g_db.error;
			ui_view_dirty (view);
			return;
		}
		dirty = false;
		error.clear ();
		count ();
		if (list) list->reload ();
		load (wmin (cur, wmax (0LL, n - 1)));
		layout_widgets ();
		if (on_state) on_state ();
	}
	void run (const bf::Node &b)
	{
		for (const bf::Action &a : b.actions)
		{
			switch (a.kind)
			{
			case bf::A_NEW: if (!can_add () || !go (n)) return; break;
			case bf::A_SAVE: if (!save ()) return; break;
			case bf::A_DELETE: remove (); break;
			case bf::A_FIRST: if (!go (0)) return; break;
			case bf::A_PREV: if (!go (cur - 1)) return; break;
			case bf::A_NEXT: if (!go (cur + 1)) return; break;
			case bf::A_LAST: if (!go (wmax (0LL, n - 1))) return; break;
			case bf::A_MESSAGE: say ("Base", a.arg); break;
			default: if (!save ()) return; if (on_action) on_action (a); return;	// (open, run, close: the window)
			}
		}
	}

	// ---- placing ---------------------------------------------------------------------------------------------------
	void show (bool on)
	{
		shown = on;
		if (on) return;		// (shown by place, once moved)
		long strip[] = { bFirst, bPrev, lPos, bNext, bLast, bNew, bSave, bDel };
		for (long w : strip) ui_w_show (w, 0);
		for (FCtl &c : ctls) ui_w_show (c.w, 0);
		for (FSub &s : subs) { s.g->cancel (); ui_w_show (s.g->view, 0); }
		if (list) { list->cancel (); ui_w_show (list->view, 0); }
		if (view) ui_w_show (view, 0);
	}
	int listH () const { return form.view == bf::V_DATASHEET ? vh : form.view == bf::V_SPLIT ? wmax (150, vh * 2 / 5) : 0; }
	void place (int x, int y, int w, int h)
	{
		ui_fill (x, y, w, F_STRIP, jet (J_FACE));
		ui_fill (x, y + F_STRIP - 1, w, 1, jet (J_LIGNE));
		int bx = x + 10, by = y + 7;
		auto put = [&] (long wd, int wid, bool on) { if (on) { ui_w_move (wd, bx, by + (wd == lPos ? 5 : 0), wid, wd == lPos ? 24 : 32); bx += wid + 6; } ui_w_show (wd, on); };
		bool ok = problem.empty ();
		bool single = form.view != bf::V_DATASHEET;
		put (bFirst, 36, ok && single); put (bPrev, 36, ok && single); put (lPos, 110, ok && single); put (bNext, 36, ok && single); put (bLast, 36, ok && single);
		bx += 14;
		put (bNew, 110, ok && can_add ()); put (bSave, 120, ok && single && !source.query); put (bDel, 110, ok && can_delete ());
		vx = x; vy = y + F_STRIP; vw = w; vh = h - F_STRIP;
		int lh = ok ? listH () : 0;
		if (list)
		{
			ui_w_move (list->view, vx, vy, vw, lh);
			list->vx = vx; list->vy = vy;
			ui_w_show (list->view, 1);
			ui_view_dirty (list->view);
		}
		ui_w_move (view, vx, vy + lh, vw, vh - lh);
		ui_w_show (view, form.view != bf::V_DATASHEET || !ok);
		layout_widgets ();
	}
	// the tree laid out for the page's width: widgets on their rectangles (those out of sight hidden), scrolled
	void layout_widgets ()
	{
		if (!shown || !problem.empty () || form.view == bf::V_DATASHEET)
		{
			for (FCtl &c : ctls) { ui_w_show (c.w, 0); c.vis = false; }
			for (FSub &s : subs) ui_w_show (s.g->view, 0);
			if (view) ui_view_dirty (view);
			return;
		}
		int lh = listH ();
		int pw = wmin (F_MAXW, vw - 2 * F_PAD), ph = vh - lh;
		int top = error.empty () ? 20 : 74;		// (the red band above)
		contentH = bf::layout (form.root, 0, 0, pw, metrics (), placed) + top + 30;
		scroll = wmax (0, wmin (scroll, contentH - ph));
		int ox = vx + F_PAD, oy = vy + lh + top - scroll, y0 = vy + lh, y1 = vy + vh;
		for (const bf::Placed &p : placed)
		{
			if (p.ctl.w == 0) continue;
			int rx = ox + p.ctl.x, ry = oy + p.ctl.y, rw = p.ctl.w, rh = p.ctl.h;
			bool in = ry >= y0 && ry + rh <= y1;
			long w = 0;
			for (FCtl &c : ctls) if (c.path == p.path) w = c.w;
			for (FSub &s : subs)
				if (s.path == p.path)
				{
					w = s.g->view; s.g->vx = rx; s.g->vy = ry;
					// (a grid cut by the page's foot: shorter, it scrolls its own rows)
					if (!in && ry >= y0 && y1 - ry >= 3 * 30) { in = true; rh = y1 - ry - 4; }
				}
			if (!w) continue;
			if (in) ui_w_move (w, rx, ry, rw, rh);
			ui_w_show (w, in);
			for (FCtl &c : ctls) if (c.w == w) c.vis = in;
			if (in) for (FSub &s : subs) if (s.g->view == w) ui_view_dirty (w);
		}
		ui_view_dirty (view);
	}

	// ---- the page under the widgets: labels, headings, the red band ------------------------------------------------
	void paint (long w, long h)
	{
		ui_fill (0, 0, w, h, jet (J_FACE));		// (the widgets' own ground)
		if (!problem.empty ()) { text (problem, 28, 40, jet (J_TEXTE2), 14, false, (int) w - 56); return; }
		int lh = listH (), top = 20;
		if (!error.empty ())
		{
			int bw = wmin (F_MAXW, (int) w - 2 * F_PAD);
			ui_rbox (F_PAD, 12, bw, 48, 8, jet (J_DANGER), ui_mix (jet (J_SURFACE), jet (J_DANGER), 30));
			text ("\xE2\x9A\xA0", F_PAD + 14, 42, jet (J_DANGER), 16, true);
			text (error + TR (" \xE2\x80\x94 corrigez, ou \xC3\x89" "chap pour revenir \xC3\xA0 l'ancienne valeur."), F_PAD + 40, 41, jet (J_TEXTE1), 13, false, bw - 56);
			top = 74;
		}
		int ox = F_PAD, oy = top - scroll;
		(void) lh;
		for (const bf::Placed &p : placed)
		{
			if (p.label.w == 0) continue;
			int y = oy + p.label.y;
			if (y + p.label.h < 0 || y > h) continue;
			std::string t = p.n->kind == bf::N_FIELD ? p.n->label () : p.n->kind == bf::N_SUBFORM ? (p.n->caption.empty () ? p.n->table : p.n->caption) : p.n->caption;
			bool field = p.n->kind == bf::N_FIELD;
			bool beside = field && p.label.h > 22;
			int base = beside ? y + p.label.h / 2 + 5 : y + p.label.h - 7;
			if (p.bold && p.size >= 20) base = y + 26;
			text (t, ox + p.label.x, base, field ? jet (J_TEXTE2) : jet (J_TEXTE1), field ? 13 : p.size, p.bold, p.label.w - 8);
		}
		if (placed.empty () && form.root.items.empty ()) text (TR ("Ce formulaire est vide : ouvrez-le en cr\xC3\xA9" "ation pour y mettre des champs."), 28, 40, jet (J_TEXTE2), 14);
	}
	long wheel (long notches)
	{
		int ph = vh - listH ();
		int s = wmax (0, wmin (scroll - (int) notches * 40, contentH - ph));
		if (s != scroll) { scroll = s; layout_widgets (); repaint (); }
		return 0;
	}

	// The page drawn again, then the widgets on it (a view drawn alone covers them: UIKit draws the views
	// after the widgets only in a whole window's drawing).
	void repaint ()
	{
		needRepaint = false;
		if (!shown || !view) return;
		layout_widgets ();		// (the red band moves them down, or up again)
		ui_view_dirty (view);
		for (FSub &s : subs) ui_view_dirty (s.g->view);
		if (list) ui_view_dirty (list->view);
		ui_view_flush ();
		for (FCtl &c : ctls) if (c.vis) ui_w_draw (c.w);
	}
	bool widget (long w, long code) { bool r = widget_ (w, code); if (r) repaint (); return r; }
	bool key (int hid, int mods) { bool r = key_ (hid, mods); if (r) repaint (); return r; }

	// ---- the widgets' notes ----------------------------------------------------------------------------------------
	bool widget_ (long w, long code)
	{
		long strip[] = { bFirst, bPrev, bNext, bLast, bNew, bSave, bDel };
		for (long b : strip)
			if (b == w)
			{
				if (code != UN_ACTIVATE) return true;
				if (w == bFirst) go (0);
				else if (w == bPrev) go (cur - 1);
				else if (w == bNext) go (cur + 1);
				else if (w == bLast) go (wmax (0LL, n - 1));
				else if (w == bNew) { if (form.view == bf::V_DATASHEET && list) { list->commit (); list->go (list->n, 0); ui_w_focus (list->view); } else go (n); }
				else if (w == bSave) save ();
				else if (w == bDel)
				{
					if (form.view == bf::V_DATASHEET && list)
					{
						if (list->cur < list->n && ui_message ((long) "Base", (long) TR ("Supprimer cet enregistrement ? Cela ne peut pas \xC3\xAAtre annul\xC3\xA9."), UM_YESNO) == 1 && !list->delete_record ()) { error = list->error; }
						count ();
					}
					else remove ();
				}
				return true;
			}
		for (FCtl &c : ctls)
			if (c.w == w)
			{
				if (c.n->kind == bf::N_BUTTON) { if (code == UN_ACTIVATE) run (*c.n); return true; }
				if ((code == UN_CHANGE || code == UN_ACTIVATE) && !filling)
				{
					if (!dirty) { dirty = true; if (on_state) on_state (); }
					recalc ();		// (a field changed: what is calculated from it)
				}
				return true;
			}
		std::vector<Grid *> gs;
		for (FSub &s : subs) gs.push_back (s.g.get ());
		if (list) gs.push_back (list.get ());
		for (Grid *g : gs)
			if (w == g->edit)
			{
				if (code == UN_ACTIVATE) { if (g->commit ()) { g->go (g->cur + 1, g->ccol); g->skipEnterAt = ui_ticks (); } }
				if (!g->error.empty ()) { error = g->error; ui_view_dirty (view); }
				if (on_state) on_state ();
				return true;
			}
		return false;
	}
	// keys the window passes on (Échap, Tab of a grid's cell, Maj+Entrée) -> true when taken
	bool key_ (int hid, int mods)
	{
		std::vector<Grid *> gs;
		for (FSub &s : subs) gs.push_back (s.g.get ());
		if (list) gs.push_back (list.get ());
		for (Grid *g : gs)
		{
			if (g->editing && hid == KEY_ESC) { g->cancel (); return true; }
			if (g->editing && hid == KEY_TAB) { if (g->commit ()) g->key (KEY_TAB, 0, mods); return true; }
		}
		if (hid == KEY_ESC && (dirty || !error.empty ())) { undo (); return true; }
		if (hid == KEY_ENTER && (mods & UI_MOD_SHIFT)) { save (); return true; }
		return false;
	}
	// the split form's list moved: the record below follows (written first)
	void list_moved ()
	{
		if (!list || form.view != bf::V_SPLIT || list->cur >= list->n) return;
		if (source.query)		// (no rowid: by its place, when the list is in the query's order)
		{
			if (list->sortCol < 0 && !list->filtered () && list->cur != cur) go (list->cur);
			return;
		}
		// (by its rowid: the list may be sorted or filtered by its columns, the record below is in the table's order)
		list->fetch (list->cur);
		long long k = list->cur - list->cacheAt;
		if (k < 0 || k >= (long long) list->ids.size ()) return;
		long long id = list->ids[(size_t) k], want = -1;
		if (id == rowid) return;
		db_stmt *q;
		if (db_prepare (g_db.c, ("SELECT count(*) FROM " + src () + (form.filter.empty () ? " WHERE" : " AND") + " rowid < " + std::to_string (id)).c_str (), &q) == DB_OK)
		{ if (db_step (q) == DB_ROW) want = db_col_int (q, 0); db_finalize (q); }
		if (want >= 0) go (want);
	}
	std::string status () const
	{
		if (!problem.empty ()) return problem;
		if (form.view == bf::V_DATASHEET && list) return list->record_text ();
		std::string s = cur >= n ? std::string (TR ("Nouvel enregistrement")) : std::string (TR ("Enregistrement ")) + std::to_string (cur + 1) + TR (" sur ") + std::to_string (n);
		if (!error.empty ()) return s + " \xC2\xB7 " + TR ("valeur refus\xC3\xA9" "e, pas enregistr\xC3\xA9");
		if (source.query) return s + " \xC2\xB7 " + TR ("requ\xC3\xAAte ") + form.source + TR (", en lecture seule");
		return s + " \xC2\xB7 " + (dirty ? TR ("modifi\xC3\xA9, pas enregistr\xC3\xA9") : TR ("enregistr\xC3\xA9"));
	}
};

} // namespace bu
#endif
