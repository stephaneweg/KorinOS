//
// grid.h -- Base's datasheet (docs/DESIGN-BASE-DE-DONNEES.md, screen b): a table or a view in a grid drawn by hand in a
// ui_view, read by pages from the base (a window of rows around what is shown: a table of any size), typed as the
// designer says (money in euros, dates dd/mm/yyyy, yes/no as boxes). A cell is changed in a text field laid over it;
// a record is written when the cell is left (UPDATE ... WHERE rowid), the last line « * » adds one. A view, or a
// table without rowid, is read-only. (The grid becomes UIKit's ui_grid later: design §10, gap 1.)
//
#ifndef _base_grid_h
#define _base_grid_h

#include <map>
#include "ui.h"

namespace bu {

static const int G_HEAD = 32, G_ROW = 30, G_RH = 30, G_PAGE = 200;

// A link to a table: its records as (key, text: the first text field), in the order of their texts ; false when the
// table has more than limit (shown then by their number).
static bool link_items (const bm::Field &f, std::vector<std::pair<std::string, std::string>> &out, int limit)
{
	out.clear ();
	bm::Table pt;
	if (f.kind != bm::K_LINK || f.fkTable.empty () || !g_db.read_table (f.fkTable, pt) || pt.key () < 0) return false;
	std::string key = pt.fields[(size_t) pt.key ()].name, show = key;
	for (const bm::Field &x : pt.fields) if (x.kind == bm::K_TEXT) { show = x.name; break; }
	db_stmt *s;
	std::string sql = "SELECT " + bm::qi (key) + ", " + bm::qi (show) + " FROM " + bm::qi (pt.name) + " ORDER BY 2 LIMIT " + std::to_string (limit + 1);
	if (db_prepare (g_db.c, sql.c_str (), &s) != DB_OK) return false;
	while (db_step (s) == DB_ROW) out.push_back ({ bm::str_of (s, 0), bm::str_of (s, 1) });
	db_finalize (s);
	if ((int) out.size () > limit) { out.clear (); return false; }
	return true;
}

struct GCol
{
	std::string name; int kind; bool required; int w; std::vector<std::pair<std::string, std::string>> choices; std::string filter;
	// a link: its records' texts (key -> text ; the list in the texts' order), shown instead of the number
	std::map<std::string, std::string> linkText;
	std::vector<std::pair<std::string, std::string>> links;
	std::string linkTable;
};

struct Grid
{
	long view = 0, edit = 0;		// the view, the text field of the cell being changed
	int vx = 0, vy = 0, vw = 0, vh = 0;	// the view in the window
	std::string table;
	bool readonly = false, editing = false;
	std::vector<GCol> cols;
	long long n = 0;			// records
	long long top = 0;			// the first record shown
	int hscroll = 0;
	long long cur = 0; int ccol = 0;	// the current cell (cur == n: the new record)
	int sortCol = -1; bool desc = false;
	long long cacheAt = -1;
	std::vector<long long> ids;
	std::vector<std::vector<std::string>> vals, raws;	// (shown; and as the base keeps it: the filters' values)
	std::vector<std::vector<bool>> nulls;
	std::string status, error;		// (the status bar's text; an error shown in red)
	unsigned skipEnterAt = 0;		// (the Entrée that wrote a cell: not a new edit; ui_ticks)
	void (*on_changed) () = 0;		// (a record written: the window refreshes its counts)
	// a form's subform (form.h): only the child's records of the parent shown (fixedWhere, which the column filters
	// leave), a new record given the parent's key (fixedCol = fixedVal) ; a split form's list: read, with rowid (listOnly)
	std::string fixedWhere, fixedCol, fixedVal;
	bool listOnly = false;
	bool locked () const { return readonly || listOnly; }

	// a query's results (query.h): its SQL as the source, its parameters' values (bound to ?1… each time)
	std::string source;
	std::vector<std::string> pvals;
	std::vector<int> pkinds;
	std::string from () const { return source.empty () ? bm::qi (table) : "(" + source + ")"; }
	db_stmt *prep (const std::string &sql)
	{
		db_stmt *s;
		if (db_prepare (g_db.c, sql.c_str (), &s) != DB_OK) { error = db_error (g_db.c); return 0; }
		for (size_t i = 0; i < pvals.size () && (int) i < db_bind_count (s); i++) { std::string e; bm::bind_typed (s, (int) i + 1, pkinds[i], pvals[i], e); }
		return s;
	}
	void open_sql (const std::string &name, const std::string &sql, const std::vector<std::string> &names, const std::vector<int> &kinds,
		       const std::vector<std::string> &values, const std::vector<int> &vkinds)
	{
		cancel ();
		table = name; source = sql; pvals = values; pkinds = vkinds; readonly = true;
		cols.clear (); top = cur = 0; ccol = 0; hscroll = 0; sortCol = -1; desc = false; error.clear ();
		for (size_t i = 0; i < names.size (); i++)
		{
			int k = i < kinds.size () && kinds[i] >= 0 ? kinds[i] : bm::K_TEXT;
			if (k == bm::K_AUTO || k == bm::K_LINK) k = bm::K_INT;
			cols.push_back ({ names[i], k, false, width_of (k, names[i]), {}, "" });
		}
		reload ();
	}
	int visible () const { return wmax (1, (vh - G_HEAD) / G_ROW); }
	void open (const std::string &name, bool isView)
	{
		cancel ();
		source.clear (); pvals.clear (); pkinds.clear ();
		table = name; readonly = isView; cols.clear (); top = cur = 0; ccol = 0; hscroll = 0; sortCol = -1; desc = false; error.clear ();
		bm::Table t;
		if (!isView && g_db.read_table (name, t))
			for (const bm::Field &f : t.fields)
			{
				GCol c { f.name, f.kind, f.required, width_of (f.kind, f.name), f.choices, "" };
				if (link_items (f, c.links, 5000))		// (a link: the name, not the number)
				{
					for (auto &l : c.links) c.linkText[l.first] = l.second.empty () ? l.first : l.second;
					c.linkTable = f.fkTable;
					c.w = wmax (c.w, 170);
				}
				cols.push_back (c);
			}
		else
		{
			db_stmt *s;
			if (db_prepare (g_db.c, ("SELECT * FROM " + bm::qi (name) + " LIMIT 0").c_str (), &s) == DB_OK)
			{
				for (int i = 0; i < db_cols (s); i++) { const char *d = db_col_decltype (s, i); int k = bm::kind_of_decl (d ? d : "", false); cols.push_back ({ db_col_name (s, i), k, false, width_of (k, db_col_name (s, i)) }); }
				db_finalize (s);
			}
		}
		reload ();
	}
	static int width_of (int kind, const std::string &name)
	{
		int w = kind == bm::K_AUTO || kind == bm::K_INT || kind == bm::K_LINK ? 90 : kind == bm::K_BOOL ? 70 : kind == bm::K_DATE ? 116 : kind == bm::K_DATETIME ? 150
		      : kind == bm::K_MONEY || kind == bm::K_REAL ? 120 : kind == bm::K_MEMO ? 280 : 170;
		return wmax (w, text_w (name, 13, true) + 30);
	}
	void reload ()
	{
		n = 0;
		if (!table.empty ())
		{
			if (db_stmt *s = prep ("SELECT count(*) FROM " + from () + where ())) { if (db_step (s) == DB_ROW) n = db_col_int (s, 0); db_finalize (s); }
		}
		if (n < 0) n = 0;
		cacheAt = -1;
		if (cur > n) cur = n;
		ui_view_dirty (view);
	}
	bool filtered () const { for (const GCol &c : cols) if (!c.filter.empty ()) return true; return false; }
	std::string where () const
	{
		std::string w;
		if (!fixedWhere.empty ()) w = " WHERE (" + fixedWhere + ")";
		for (const GCol &c : cols) if (!c.filter.empty ()) w += (w.empty () ? " WHERE (" : " AND (") + c.filter + ")";
		return w;
	}
	// The column's menu (screen b, state 3): sort, a filter on the current cell's value, « contient… », empty or not.
	void column_menu (int c, int wx, int wy)
	{
		const std::string *shown = cur < n ? cell (cur, c) : 0;
		bool have = shown && cur < n && cur - cacheAt >= 0 && cur - cacheAt < (long long) raws.size ();
		std::string raw = have ? raws[(size_t) (cur - cacheAt)][(size_t) c] : "";
		bool isNull = have && nulls[(size_t) (cur - cacheAt)][(size_t) c];
		std::string v = have ? *shown : "";
		if (v.size () > 30) v = v.substr (0, 30) + "\xE2\x80\xA6";
		std::string items;
		auto add = [&items] (const std::string &s) { items += s; items += '\0'; };
		add (TR ("Trier de A \xC3\xA0 Z")); add (TR ("Trier de Z \xC3\xA0 A")); add ("-");
		add (have ? std::string (TR ("\xC3\x89gal \xC3\xA0 \xC2\xAB ")) + v + " \xC2\xBB" : std::string (TR ("\xC3\x89gal \xC3\xA0 la valeur choisie")));
		add (have ? std::string (TR ("Diff\xC3\xA9rent de \xC2\xAB ")) + v + " \xC2\xBB" : std::string (TR ("Diff\xC3\xA9rent de la valeur choisie")));
		add (TR ("Contient\xE2\x80\xA6")); add (TR ("Vide")); add (TR ("Pas vide")); add ("-");
		add (TR ("Effacer le filtre de cette colonne")); add (TR ("Effacer tous les filtres"));
		items += '\0';
		long k = ui_popup_local (wx, wy, (long) items.data (), 280);
		std::string col = bm::qi (cols[c].name);
		switch (k)
		{
		case 0: sort (c, false); return;
		case 1: sort (c, true); return;
		case 3: if (have) cols[c].filter = isNull ? col + " IS NULL" : col + " = " + bm::qt (raw); break;
		case 4: if (have) cols[c].filter = isNull ? col + " IS NOT NULL" : "(" + col + " IS NULL OR " + col + " <> " + bm::qt (raw) + ")"; break;
		case 5:
		{
			char b[200] = "";
			if (ui_ask ((long) TR ("Filtrer"), (long) (std::string (TR ("Montrer les lignes o\xC3\xB9 ")) + cols[c].name + TR (" contient :")).c_str (), (long) b, sizeof b) != 1 || !b[0]) return;
			std::string like;
			for (const char *p = b; *p; p++) { if (*p == '%' || *p == '_' || *p == '\\') like += '\\'; like += *p; }
			cols[c].filter = col + " LIKE " + bm::qt ("%" + like + "%") + " ESCAPE '\\'";
			break;
		}
		case 6: cols[c].filter = "(" + col + " IS NULL OR " + col + " = '')"; break;
		case 7: cols[c].filter = "(" + col + " IS NOT NULL AND " + col + " <> '')"; break;
		case 9: cols[c].filter.clear (); break;
		case 10: for (GCol &g : cols) g.filter.clear (); break;
		default: return;
		}
		cur = 0; top = 0;
		reload ();
		if (on_changed) on_changed ();
	}
	std::string order () const
	{
		if (sortCol < 0 || sortCol >= (int) cols.size ()) return readonly ? "" : " ORDER BY rowid";
		return " ORDER BY " + bm::qi (cols[sortCol].name) + (desc ? " DESC" : "") + (readonly ? "" : ", rowid");
	}
	void fetch (long long first)
	{
		long long at = wmax (0LL, first - 50);
		if (cacheAt >= 0 && first >= cacheAt && first + visible () <= cacheAt + (long long) vals.size ()) return;
		ids.clear (); vals.clear (); cacheAt = at;
		std::string sql = "SELECT " + std::string (readonly ? "NULL" : "rowid");
		for (const GCol &c : cols) sql += ", " + bm::qi (c.name);
		sql += " FROM " + from () + where () + order () + " LIMIT " + std::to_string (G_PAGE) + " OFFSET " + std::to_string (at);
		raws.clear (); nulls.clear ();
		db_stmt *s = prep (sql);
		if (!s) return;
		while (db_step (s) == DB_ROW)
		{
			ids.push_back (db_col_int (s, 0));
			std::vector<std::string> r;
			std::vector<std::string> raw; std::vector<bool> nul;
			for (size_t i = 0; i < cols.size (); i++)
			{
				std::string v = bm::show (cols[i].kind, s, (int) i + 1);
				for (auto &ch : cols[i].choices) if (ch.first == v) { v = ch.second; break; }	// (a choice: its text)
				if (!cols[i].linkText.empty ()) { auto it = cols[i].linkText.find (v); if (it != cols[i].linkText.end ()) v = it->second; }
				r.push_back (v);
				raw.push_back (bm::str_of (s, (int) i + 1));
				nul.push_back (db_col_type (s, (int) i + 1) == DB_NULL);
			}
			vals.push_back (r); raws.push_back (raw); nulls.push_back (nul);
		}
		db_finalize (s);
	}
	const std::string *cell (long long row, int col)
	{
		if (row >= n) return 0;
		fetch (row);
		long long k = row - cacheAt;
		if (k < 0 || k >= (long long) vals.size ()) return 0;
		return &vals[(size_t) k][(size_t) col];
	}
	int col_x (int c) const { int x = G_RH - hscroll; for (int i = 0; i < c; i++) x += cols[i].w; return x; }

	void paint (long w, long h)
	{
		vw = (int) w; vh = (int) h;
		ui_fill (0, 0, w, h, jet (J_SURFACE));
		if (cols.empty ()) { text (TR ("Choisissez une table ou une vue dans le volet de gauche."), 24, 40, jet (J_TEXTE2)); return; }
		int rows = visible ();
		if (cur < top) top = cur;
		if (cur >= top + rows) top = cur - rows + 1;
		// the header
		ui_fill (0, 0, w, G_HEAD, jet (J_FACE));
		ui_fill (0, G_HEAD - 1, w, 1, jet (J_LIGNE_FORTE));
		for (int c = 0; c < (int) cols.size (); c++)
		{
			int x = col_x (c);
			if (x + cols[c].w < G_RH || x > w) continue;
			ui_clip (wmax (x, G_RH), 0, cols[c].w, h);
			std::string t = cols[c].name;
			text (t, x + 8, 21, jet (J_TEXTE1), 13, true, cols[c].w - 24);
			if (c == sortCol) text (desc ? "\xE2\x96\xBC" : "\xE2\x96\xB2", x + cols[c].w - 34, 21, jet (J_TEXTE3), 11);
			// the column's menu (sort, filter): ▾ at its right, the funnel when it is filtered
			text (cols[c].filter.empty () ? "\xE2\x96\xBE" : "\xE2\x96\xBC", x + cols[c].w - 18, 21, cols[c].filter.empty () ? jet (J_TEXTE3) : accent_text (), 12, !cols[c].filter.empty ());
			ui_clip (0, 0, 0, 0);
			ui_fill (x + cols[c].w - 1, 0, 1, h, jet (J_LIGNE));
		}
		ui_fill (0, 0, G_RH, h, jet (J_FACE));
		ui_fill (G_RH - 1, 0, 1, h, jet (J_LIGNE));
		long long last = locked () ? n : n + 1;
		for (int i = 0; i < rows && top + i < last; i++)
		{
			long long r = top + i;
			int y = G_HEAD + i * G_ROW;
			bool isNew = r == n, sel = r == cur;
			unsigned bg = sel ? jet (J_ACCENT_CLAIR) : (r & 1) ? row_alt () : jet (J_SURFACE);
			ui_fill (G_RH, y, w - G_RH, G_ROW, bg);
			ui_fill (G_RH, y + G_ROW - 1, w - G_RH, 1, jet (J_LIGNE));
			text (isNew ? "*" : sel ? "\xE2\x96\xB8" : "", 10, y + 20, jet (J_TEXTE3), 13);
			for (int c = 0; c < (int) cols.size (); c++)
			{
				int x = col_x (c);
				if (x + cols[c].w < G_RH || x > w) continue;
				ui_clip (wmax (x, G_RH), y, cols[c].w - 1, G_ROW);
				if (isNew) { if (c == 0) text (TR ("(Nouveau)"), x + 8, y + 20, jet (J_TEXTE3), 13); }
				else if (const std::string *v = cell (r, c))
				{
					int k = cols[c].kind;
					if (k == bm::K_BOOL && !v->empty ())
					{
						int bx = x + cols[c].w / 2 - 9, by = y + 6;
						bool on = *v == "1";
						ui_rbox (bx, by, 18, 18, 4, on ? jet (J_ACCENT) : jet (J_LIGNE_FORTE), on ? jet (J_ACCENT) : jet (J_LIGNE_FORTE));
						if (!on) ui_rbox (bx + 2, by + 2, 14, 14, 3, jet (J_SURFACE), jet (J_SURFACE));
						else text ("\xE2\x9C\x93", bx + 3, by + 14, 0xFFFFFF, 13, true);
					}
					else
					{
						bool right = k == bm::K_INT || k == bm::K_REAL || k == bm::K_MONEY || k == bm::K_AUTO || (k == bm::K_LINK && cols[c].linkText.empty ());
						int tw = right ? text_w (*v, 14) : 0;
						text (*v, right ? x + cols[c].w - 10 - tw : x + 8, y + 20, jet (J_TEXTE1), 14, false, cols[c].w - 16);
					}
				}
				ui_clip (0, 0, 0, 0);
				ui_fill (x + cols[c].w - 1, y, 1, G_ROW, jet (J_LIGNE));
				if (sel && c == ccol)
				{
					ui_frame (x, y, cols[c].w - 1, G_ROW - 1, jet (J_ACCENT));
					ui_frame (x + 1, y + 1, cols[c].w - 3, G_ROW - 3, jet (J_ACCENT));
				}
			}
		}
	}

	// ---- moving, changing ---------------------------------------------------------------------------------------
	void go (long long r, int c)
	{
		long long last = locked () ? wmax (0LL, n - 1) : n;
		cur = wmax (0LL, wmin (r, last));
		ccol = wmax (0, wmin (c, (int) cols.size () - 1));
		if (cols.empty ()) { ui_view_dirty (view); return; }
		int x = col_x (ccol) + hscroll;					// (the column brought into view)
		if (x - G_RH < hscroll) hscroll = wmax (0, x - G_RH);
		if (x + cols[ccol].w > hscroll + vw) hscroll = wmax (0, x + cols[ccol].w - vw);
		ui_view_dirty (view);
	}
	void cell_rect (int &x, int &y, int &w, int &h) const
	{
		x = vx + wmax (col_x (ccol), G_RH); y = vy + G_HEAD + (int) (cur - top) * G_ROW; w = cols[ccol].w - 1; h = G_ROW - 1;
	}
	bool can_edit () const
	{
		if (locked () || cols.empty ()) return false;
		int k = cols[ccol].kind;
		return k != bm::K_AUTO && k != bm::K_BLOB;
	}
	void begin_edit (const std::string *initial)
	{
		if (!can_edit ()) return;
		if (cols[ccol].kind == bm::K_BOOL && !initial) { toggle (); return; }
		// a choice list, a link to a small table: a menu of their texts
		const std::vector<std::pair<std::string, std::string>> &menu = !cols[ccol].choices.empty () ? cols[ccol].choices : cols[ccol].links;
		if (!cols[ccol].choices.empty () || (!cols[ccol].links.empty () && cols[ccol].links.size () <= 40 && !initial))
		{
			int x, y, w, h; cell_rect (x, y, w, h);
			std::string items;
			for (auto &ch : menu) { items += ch.second.empty () ? ch.first : ch.second; items += '\0'; }
			if (!cols[ccol].required) { items += TR ("(vide)"); items += '\0'; }
			items += '\0';
			long k = ui_popup_local (x, y + h, (long) items.data (), wmax (w, 200));
			if (k >= 0 && k < (long) menu.size ()) write (menu[(size_t) k].first, true);
			else if (k == (long) menu.size ()) write ("", true);
			ui_view_dirty (view);
			return;
		}
		int x, y, w, h; cell_rect (x, y, w, h);
		const std::string *v = cell (cur, ccol);
		std::string t = initial ? *initial : v ? *v : "";
		if (cols[ccol].kind == bm::K_MONEY && !initial && v)	// (euros typed as a number: no thousands' spaces, no sign)
		{
			std::string o; for (size_t i = 0; i < t.size (); i++) { unsigned char c = (unsigned char) t[i]; if ((c >= '0' && c <= '9') || c == ',' || c == '-') o += (char) c; }
			t = o;
		}
		ui_w_move (edit, x, y, w, h);
		ui_w_set_text (edit, (long) t.c_str ());
		ui_w_show (edit, 1);
		ui_w_focus (edit);
		ui_textbox_select (edit, initial ? (long) t.size () : 0, (long) t.size ());
		editing = true;
	}
	void cancel ()
	{
		if (!editing) return;
		editing = false;
		ui_w_show (edit, 0);
		ui_w_focus (view);
		ui_view_dirty (view);
	}
	// writes the value v in the current cell (or a new record) -> true when written ; a link's text typed: its record's
	// key (raw: v is the key already)
	bool write (const std::string &v0, bool raw = false)
	{
		std::string sql, err, v = v0;
		if (!raw && !cols[ccol].linkText.empty () && !v.empty ())
		{
			std::string key;
			for (auto &l : cols[ccol].links) if (!strcasecmp (l.second.c_str (), v.c_str ())) { key = l.first; break; }
			if (key.empty () && v.find_first_not_of ("0123456789") == std::string::npos) key = v;	// (its number)
			if (key.empty ()) { error = cols[ccol].name + " : " + TR ("aucun enregistrement de ") + cols[ccol].linkTable + TR (" ne s'appelle \xC2\xAB ") + v + " \xC2\xBB"; return false; }
			v = key;
		}
		bool isNew = cur == n;
		if (isNew && !fixedCol.empty ()) sql = "INSERT INTO " + bm::qi (table) + " (" + bm::qi (cols[ccol].name) + ", " + bm::qi (fixedCol) + ") VALUES (?1, " + bm::qt (fixedVal) + ")";
		else if (isNew) sql = "INSERT INTO " + bm::qi (table) + " (" + bm::qi (cols[ccol].name) + ") VALUES (?1)";
		else
		{
			fetch (cur);
			sql = "UPDATE " + bm::qi (table) + " SET " + bm::qi (cols[ccol].name) + " = ?1 WHERE rowid = ?2";
		}
		db_stmt *s;
		if (db_prepare (g_db.c, sql.c_str (), &s) != DB_OK) { error = db_error (g_db.c); return false; }
		if (!bm::bind_typed (s, 1, cols[ccol].kind, v, err)) { db_finalize (s); error = cols[ccol].name + " : " + TR (err.c_str ()); return false; }
		if (!isNew) db_bind_int (s, 2, ids[(size_t) (cur - cacheAt)]);
		int r = db_step (s);
		db_finalize (s);
		if (r != DB_DONE)
		{
			std::string e = db_error (g_db.c), m = g_db.message_for (e);
			if ((r & 0xFF) == DB_CONSTRAINT && e.find ("NOT NULL") != std::string::npos) m = std::string (TR ("Ce champ est obligatoire : ")) + cols[ccol].name;
			if ((r & 0xFF) == DB_CONSTRAINT && e.find ("FOREIGN KEY") != std::string::npos) m = TR ("Cette valeur ne correspond à aucun enregistrement de la table liée.");
			error = m.empty () ? e : m;
			return false;
		}
		error.clear ();
		long long at = cur;
		reload ();
		if (isNew && sortCol < 0) cur = n - 1; else cur = at;
		if (on_changed) on_changed ();
		return true;
	}
	bool commit ()
	{
		if (!editing) return true;
		std::string v = (const char *) ui_w_get_text (edit);
		const std::string *old = cell (cur, ccol);
		if (cur < n && old && v == *old) { cancel (); return true; }
		if (cur == n && v.empty ()) { cancel (); return true; }
		if (!write (v)) { ui_view_dirty (view); return false; }
		cancel ();
		return true;
	}
	void toggle ()
	{
		if (!can_edit ()) return;
		const std::string *v = cell (cur, ccol);
		write (v && *v == "1" ? "0" : "1");
		ui_view_dirty (view);
	}
	bool delete_record ()
	{
		if (locked () || cur >= n) return false;
		fetch (cur);
		std::string sql = "DELETE FROM " + bm::qi (table) + " WHERE rowid = " + std::to_string (ids[(size_t) (cur - cacheAt)]);
		if (!g_db.exec (sql))
		{
			error = g_db.error.find ("FOREIGN KEY") != std::string::npos ? std::string (TR ("Des enregistrements d'une autre table pointent vers celui-ci : il ne peut pas être supprimé.")) : g_db.error;
			return false;
		}
		error.clear ();
		reload ();
		if (on_changed) on_changed ();
		return true;
	}
	void sort (int c, bool d) { sortCol = c; desc = d; cacheAt = -1; ui_view_dirty (view); }

	long mouse (long kind, long mx, long my, long info)
	{
		int clicks = (int) (info & 255), buttons = (int) (info >> 8 & 255);
		if (kind != 1 || cols.empty ()) return 0;
		if (editing && !commit ()) return 0;
		ui_w_focus (view);
		int c = -1;
		for (int i = 0; i < (int) cols.size (); i++) { int x = col_x (i); if (mx >= wmax (x, G_RH) && mx < x + cols[i].w) c = i; }
		if (my < G_HEAD)
		{
			if (c < 0) return 0;
			// the right button, or ▾ at the column's right: its menu ; a click elsewhere: sort
			if ((buttons & 2) || mx >= col_x (c) + cols[c].w - 24) column_menu (c, vx + (int) mx, vy + G_HEAD);
			else if (buttons & 1) sort (c, c == sortCol ? !desc : false);
			return 0;
		}
		long long r = top + (my - G_HEAD) / G_ROW;
		if (c < 0) c = ccol;
		bool same = r == cur && c == ccol;
		go (r, c);
		if (cols[ccol].kind == bm::K_BOOL && cur < n && (buttons & 1)) { toggle (); return 0; }
		if ((clicks >= 2 || same) && (buttons & 1)) begin_edit (0);
		return 0;
	}
	long wheel (long notches)
	{
		long long nt = top - notches * 3;
		top = wmax (0LL, wmin (nt, (locked () ? n : n + 1) - 1));
		if (cur < top) cur = top;
		if (cur >= top + visible ()) cur = top + visible () - 1;
		ui_view_dirty (view);
		return 0;
	}
	long key (long hid, long ch, long mods)
	{
		if (cols.empty ()) return -1;
		bool shift = (mods & UI_MOD_SHIFT) != 0, ctrl = (mods & UI_MOD_CTRL) != 0;
		switch (hid)
		{
		case KEY_UP: go (cur - 1, ccol); return 0;
		case KEY_DOWN: go (cur + 1, ccol); return 0;
		case KEY_LEFT: go (cur, ccol - 1); return 0;
		case KEY_RIGHT: go (cur, ccol + 1); return 0;
		case KEY_TAB:
			if (shift) { if (ccol > 0) go (cur, ccol - 1); else go (cur - 1, (int) cols.size () - 1); }
			else { if (ccol + 1 < (int) cols.size ()) go (cur, ccol + 1); else go (cur + 1, 0); }
			return 0;
		case KEY_PGDN: go (cur + visible (), ccol); return 0;
		case 0x4B: go (cur - visible (), ccol); return 0;		// (Page précédente)
		case KEY_HOME: go (ctrl ? 0 : cur, 0); return 0;
		case 0x4D: go (ctrl ? n : cur, (int) cols.size () - 1); return 0;	// (Fin)
		case KEY_ENTER: case 0x3B:					// (Entrée, F2)
			if (hid == KEY_ENTER && skipEnterAt && ui_ticks () - skipEnterAt < 40) { skipEnterAt = 0; return 0; }	// (celle qui vient d'écrire)
			begin_edit (0);
			return 0;
		case KEY_DELETE:
			if (can_edit () && cur < n && !cols[ccol].required) { write (""); ui_view_dirty (view); }
			return 0;
		}
		if (ch >= ' ' && !ctrl && can_edit ())
		{
			char b[8]; int k = 0; unsigned c = (unsigned) ch;
			if (c < 0x80) b[k++] = (char) c; else if (c < 0x800) { b[k++] = (char) (0xC0 | c >> 6); b[k++] = (char) (0x80 | (c & 63)); }
			else { b[k++] = (char) (0xE0 | c >> 12); b[k++] = (char) (0x80 | (c >> 6 & 63)); b[k++] = (char) (0x80 | (c & 63)); }
			std::string s (b, (size_t) k);
			if (cols[ccol].kind == bm::K_BOOL) { toggle (); return 0; }
			begin_edit (&s);
			return 0;
		}
		return -1;
	}
	std::string record_text () const
	{
		char b[96];
		if (cols.empty ()) return "";
		if (cur >= n) snprintf (b, sizeof b, TR ("Nouvel enregistrement (%lld enregistrements)"), n);
		else snprintf (b, sizeof b, TR ("Enregistrement %lld sur %lld"), cur + 1, n);
		if (filtered ()) return std::string (b) + " \xC2\xB7 " + TR ("filtr\xC3\xA9");
		return b;
	}
};

} // namespace bu
#endif
