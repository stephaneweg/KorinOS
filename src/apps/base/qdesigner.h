//
// qdesigner.h -- Base's query designer (docs/DESIGN-BASE-DE-DONNEES.md, screen e ; the model: query.h). A strip of its
// own at the top (Création | SQL | Résultats, Exécuter, Enregistrer, the query's kind, Totaux, a table, as a view, to the
// grid, to SQL), then:
//   * the grid of Access: the tables on a desk (moved by their title), a join drawn by dragging a field onto another
//     table's field (a click on its handle: inner, left, right, removed), a field dragged or double-clicked into the
//     grid below (Champ, Table, Opération, Tri, Afficher, Critères, Ou, Mise à jour);
//   * the simple variant (state 4): Filtre, Tri, Paramètres, each line a few words to click;
//   * SQL: the generated SQL read only (« Modifier en SQL » makes the query an SQL one), or the SQL written by hand.
// The results are the window's datasheet (grid.h, open_sql): main.cpp runs the query.
//
#ifndef _base_qdesigner_h
#define _base_qdesigner_h

#include "ui.h"
#include "query.h"

namespace bu {

static const int Q_STRIP = 46, Q_TOP = 250, Q_BOXW = 180, Q_BOXH = 28, Q_FROW = 22, Q_LAB = 120, Q_COLW = 170, Q_GROW = 30;
enum { QV_DESIGN, QV_SQL, QV_RESULTS };
enum { QR_FIELD, QR_TABLE, QR_TOTAL, QR_SORT, QR_SHOW, QR_CRIT, QR_OR, QR_UPDATE };

struct QDesigner
{
	long view = 0, edit = 0, sqlRO = 0, sqlEd = 0;
	long tabs = 0, bRun = 0, bSave = 0, bKind = 0, bTotals = 0, bTable = 0, bAsView = 0, bToGrid = 0, bToSql = 0;
	int vx = 0, vy = 0, vw = 0, vh = 0;		// the content (below the strip)
	int sx = 0, sy = 0, sw = 0;			// the strip
	int shown = -1;					// QV_*, or -1: hidden
	bq::Query q;
	std::string orig;				// its name in the base ("" : not saved yet)
	bool dirty = false;
	std::vector<std::string> tables;
	void (*on_view) (int v) = 0;			// (the strip's tab changed: main shows the results or the design)
	void (*on_run) () = 0;
	void (*on_save) () = 0;
	void (*on_as_view) () = 0;
	bool filling = false;
	bool focusSql = false;			// (a new SQL query: the cursor in its text)

	// ---- the strip --------------------------------------------------------------------------------------------
	void build ()
	{
		tabs = ui_segmented (0, 0, 300, 32, (long) TR ("Cr\xC3\xA9" "ation|SQL|R\xC3\xA9sultats"));
		bRun = ui_pushbutton (0, 0, 110, 32, (long) TR ("\xE2\x96\xB6 Ex\xC3\xA9" "cuter"), UB_DEFAULT);
		bSave = ui_pushbutton (0, 0, 110, 32, (long) TR ("Enregistrer"), 0);
		bKind = ui_dropdown (0, 0, 170, 32, (long) TR ("S\xC3\xA9lection|Mise \xC3\xA0 jour|Suppression"));
		bTotals = ui_checkbox (0, 0, 90, 32, (long) TR ("Totaux"), 1);
		bTable = ui_pushbutton (0, 0, 120, 32, (long) TR ("+ Table\xE2\x80\xA6"), 0);
		bAsView = ui_pushbutton (0, 0, 190, 32, (long) TR ("Enregistrer comme vue"), 0);
		bToGrid = ui_pushbutton (0, 0, 200, 32, (long) TR ("Passer \xC3\xA0 la grille (jointures)"), 0);
		bToSql = ui_pushbutton (0, 0, 160, 32, (long) TR ("Modifier en SQL"), 0);
		sqlRO = ui_textarea (0, 0, 10, 10, UTF_READONLY | UTF_MONO);
		sqlEd = ui_textarea (0, 0, 10, 10, UTF_MONO);
		edit = ui_textbox (0, 0, 10, 28, 0);
		show (-1);
	}
	void show (int v)
	{
		shown = v;
		bool on = v >= 0;
		long all[] = { tabs, bRun, bSave, bKind, bTotals, bTable, bAsView, bToGrid, bToSql };
		// (hidden here; shown by place, once moved: ui_w_show draws the widget where it is)
		for (long w : all) if (!on) ui_w_show (w, 0);
		if (!on || v != QV_DESIGN || q.mode == bq::M_SQL) ui_w_show (view, 0);
		if (!on || v != QV_SQL || q.mode == bq::M_SQL) ui_w_show (sqlRO, 0);
		if (!on || q.mode != bq::M_SQL || v == QV_RESULTS) ui_w_show (sqlEd, 0);
		if (!on || v != QV_DESIGN) ui_w_show (edit, 0);
		if (on) { filling = true; ui_w_set_value (tabs, v); ui_w_set_value (bKind, q.kind); ui_w_set_value (bTotals, q.totals); filling = false; }
	}
	void place (int x, int y, int w, int h)
	{
		sx = x; sy = y; sw = w;
		vx = x; vy = y + Q_STRIP; vw = w; vh = h - Q_STRIP;
		if (shown < 0) return;
		ui_fill (x, y, w, Q_STRIP, jet (J_FACE));
		ui_fill (x, y + Q_STRIP - 1, w, 1, jet (J_LIGNE));
		int bx = x + 10, by = y + 7;
		auto put = [&] (long wd, int wid, bool on) { if (on) { ui_w_move (wd, bx, by, wid, 32); bx += wid + 8; } ui_w_show (wd, on); };
		bool grid = q.mode == bq::M_GRID, simple = q.mode == bq::M_SIMPLE, sql = q.mode == bq::M_SQL;
		put (tabs, 300, true);
		put (bRun, 110, true);
		put (bSave, 110, true);
		put (bKind, 160, grid);
		put (bTotals, 90, grid && q.kind == bq::Q_SELECT);
		put (bTable, 110, grid && shown == QV_DESIGN);
		put (bToGrid, 220, simple && shown == QV_DESIGN);
		put (bToSql, 150, !sql && shown == QV_SQL);
		put (bAsView, 190, q.kind == bq::Q_SELECT && bx + 190 < x + w);
		ui_w_move (view, vx, vy, vw, vh);
		ui_w_move (sqlRO, vx + 12, vy + 12, vw - 24, vh - 24);
		ui_w_move (sqlEd, vx + 12, vy + 12, vw - 24, vh - 24);
		if (shown == QV_SQL || sql) ui_fill (vx, vy, vw, vh, jet (J_FACE));
		ui_w_show (view, shown == QV_DESIGN && !sql);
		ui_w_show (sqlRO, shown == QV_SQL && !sql);
		ui_w_show (sqlEd, sql && shown != QV_RESULTS);
		if (focusSql && sql && shown != QV_RESULTS) { focusSql = false; ui_w_focus (sqlEd); }
		ui_view_dirty (view);
	}

	// ---- opening -------------------------------------------------------------------------------------------------
	void open (const std::string &name)
	{
		q = bq::Query ();
		bq::from_json (g_db.object_def ("query", name), q);
		q.name = orig = name;
		after_load ();
	}
	void open_new (const std::string &name, int mode)
	{
		q = bq::Query (); q.name = name; q.mode = mode; orig.clear ();
		if (mode == bq::M_SQL) { q.sql = "SELECT *\nFROM "; focusSql = true; }
		after_load ();
		dirty = true;
	}
	void after_load ()
	{
		tables.clear ();
		for (auto &o : g_db.objects ()) tables.push_back (o.first);
		if (q.mode == bq::M_SQL) ui_w_set_text (sqlEd, (long) q.sql.c_str ());
		dirty = false;
		ui_view_dirty (view);
	}
	// the SQL tab of a grid or simple query: its SQL, made now
	void refresh_sql ()
	{
		if (q.mode == bq::M_SQL) return;
		bq::Built b = bq::build (g_db, q);
		std::string t = b.error.empty () ? b.sql : "-- " + b.error;
		if (b.error.empty ())
		{
			for (size_t i = 0; i < b.params.size (); i++) t += (i ? "" : "\n\n") + std::string ("-- ?") + std::to_string (i + 1) + " = [" + b.params[i] + "]\n";
			// (one clause a line: easier to read)
			static const char *KW[] = { " FROM ", " LEFT JOIN ", " RIGHT JOIN ", " JOIN ", " WHERE ", " GROUP BY ", " HAVING ", " ORDER BY ", " SET " };
			for (const char *k : KW) { size_t p = 0; while ((p = t.find (k, p)) != std::string::npos) { t.replace (p, 1, "\n"); p += strlen (k); } }
		}
		ui_w_set_text (sqlRO, (long) t.c_str ());
	}
	// before running or saving: the SQL written by hand taken
	void take_sql () { if (q.mode == bq::M_SQL) { std::string s = (const char *) ui_w_get_text (sqlEd); if (s != q.sql) { q.sql = s; dirty = true; } } }

	// ---- the widgets of the strip ---------------------------------------------------------------------------------
	bool widget (long w, long code)
	{
		if (shown < 0 || filling) return false;
		if (w == tabs && code == UN_CHANGE) { int v = (int) ui_w_get_value (tabs); if (v == QV_SQL) { take_sql (); refresh_sql (); } if (on_view) on_view (v); return true; }
		if (w == sqlEd && code == UN_CHANGE) { dirty = true; return true; }
		if (w == bKind && code == UN_CHANGE) { q.kind = (int) ui_w_get_value (bKind); dirty = true; if (on_view) on_view (shown); return true; }
		if (w == bTotals && (code == UN_CHANGE || code == UN_ACTIVATE)) { q.totals = ui_w_get_value (bTotals) != 0; dirty = true; ui_view_dirty (view); return true; }
		if (w == edit && code == UN_ACTIVATE) { commit (); return true; }
		if (code != UN_ACTIVATE) return false;
		if (w == bRun) { take_sql (); if (on_run) on_run (); return true; }
		if (w == bSave) { take_sql (); if (on_save) on_save (); return true; }
		if (w == bAsView) { take_sql (); if (on_as_view) on_as_view (); return true; }
		if (w == bTable) { add_table_menu (sx + 10, sy + Q_STRIP); return true; }
		if (w == bToGrid) { to_grid (); return true; }
		if (w == bToSql)
		{
			if (ui_message ((long) "Base", (long) TR ("La requ\xC3\xAAte passe en SQL : la grille ne la montrera plus. Continuer ?"), UM_YESNO) != 1) return true;
			bq::Built b = bq::build (g_db, q);
			if (!b.error.empty ()) { say ("Base", b.error); return true; }
			std::string s = b.sql;
			for (size_t i = 0; i < b.params.size (); i++)		// (?N -> :nom, the names SQLite keeps)
			{
				std::string nm = ":"; for (char c : b.params[i]) nm += isalnum ((unsigned char) c) ? c : '_';
				std::string tag = "?" + std::to_string (i + 1);
				size_t p = 0;
				while ((p = s.find (tag, p)) != std::string::npos) { if (p + tag.size () < s.size () && isdigit ((unsigned char) s[p + tag.size ()])) { p++; continue; } s.replace (p, tag.size (), nm); p += nm.size (); }
			}
			q.mode = bq::M_SQL; q.sql = s; dirty = true;
			ui_w_set_text (sqlEd, (long) s.c_str ());
			if (on_view) on_view (QV_SQL);
			return true;
		}
		return false;
	}
	void to_grid ()
	{
		bq::Query g; g.name = q.name; g.mode = bq::M_GRID;
		if (!q.stable.empty ()) g.tables.push_back ({ q.stable, 24, 20 });
		bq::QCol all; all.field = "*"; all.table = q.stable;
		g.cols.push_back (all);
		for (const bq::QCond &c : q.conds)
		{
			static const char *OP[] = { "= ", "<> ", "> ", "< ", ">= ", "<= " };
			bq::QCol k; k.field = c.field; k.show = false;
			std::string v = c.param ? "[" + c.value + "]" : "\"" + c.value + "\"";
			k.crit = c.op < 6 ? OP[c.op] + v : c.op == bq::O_CONTAINS ? "Comme \"*" + c.value + "*\"" : c.op == bq::O_BEGINS ? "Comme \"" + c.value + "*\"" : c.op == bq::O_EMPTY ? "Est Null" : "Est Pas Null";
			if (c.conj && !g.cols.empty ()) { k.orc = k.crit; k.crit.clear (); }
			g.cols.push_back (k);
		}
		for (const bq::QSort &s : q.sorts) { bq::QCol k; k.field = s.field; k.show = false; k.sort = s.desc ? 2 : 1; g.cols.push_back (k); }
		q = g; dirty = true;
		if (on_view) on_view (QV_DESIGN);
	}

	// ---- the grid of Access: the desk ----------------------------------------------------------------------------
	struct FHit { int x, y, w, h; std::string table, field; };
	struct JHit { int x, y; size_t join; };
	std::vector<FHit> fh, heads;
	std::vector<JHit> jh;
	int dragKind = 0, dragTable = -1, offx = 0, offy = 0, mx = 0, my = 0;
	std::string dragT, dragF;
	std::vector<std::string> fields_of (const std::string &t)
	{
		std::vector<std::string> v;
		bm::Table tb;
		if (g_db.read_table (t, tb)) { for (auto &f : tb.fields) v.push_back (f.name); return v; }
		db_stmt *s;
		if (db_prepare (g_db.c, ("SELECT * FROM " + bm::qi (t) + " LIMIT 0").c_str (), &s) == DB_OK) { for (int i = 0; i < db_cols (s); i++) v.push_back (db_col_name (s, i)); db_finalize (s); }
		return v;
	}
	void paint_desk (int w)
	{
		ui_fill (0, 0, w, Q_TOP, desk ());
		for (int x = 0; x < w; x += 24) ui_fill (x, 0, 1, Q_TOP, ui_mix (desk (), jet (J_LIGNE), 70));
		for (int y = 0; y < Q_TOP; y += 24) ui_fill (0, y, w, 1, ui_mix (desk (), jet (J_LIGNE), 70));
		fh.clear (); heads.clear (); jh.clear ();
		for (size_t i = 0; i < q.tables.size (); i++)
		{
			bq::QTable &t = q.tables[i];
			std::vector<std::string> f = fields_of (t.name);
			f.insert (f.begin (), "*");
			int n = wmin ((int) f.size (), 8), h = Q_BOXH + n * Q_FROW + 6;
			ui_rbox (t.x - 1, t.y - 1, Q_BOXW + 2, h + 2, 8, jet (J_LIGNE_FORTE), jet (J_LIGNE_FORTE));
			ui_rbox (t.x, t.y, Q_BOXW, h, 7, jet (J_SURFACE), jet (J_SURFACE));
			ui_fill (t.x, t.y + 4, Q_BOXW, Q_BOXH - 4, jet (J_FACE));
			text (t.name, t.x + 10, t.y + 19, jet (J_TEXTE1), 13, true, Q_BOXW - 20);
			heads.push_back ({ t.x, t.y, Q_BOXW, Q_BOXH, t.name, "" });
			for (int k = 0; k < n; k++)
			{
				int y = t.y + Q_BOXH + k * Q_FROW;
				bool hl = false;
				for (const bq::QCol &c : q.cols) if (c.field == f[k] && (c.table.empty () || c.table == t.name)) hl = true;
				if (hl) ui_fill (t.x + 1, y, Q_BOXW - 2, Q_FROW, jet (J_ACCENT_CLAIR));
				text (k == 7 && f.size () > 8 ? std::string ("\xE2\x80\xA6") : f[k], t.x + 12, y + 16, hl ? accent_text () : jet (J_TEXTE1), 13, false, Q_BOXW - 24);
				fh.push_back ({ t.x, y, Q_BOXW, Q_FROW, t.name, f[k] });
			}
		}
		// the joins: a line from field to field, a handle in its middle (its kind)
		for (size_t i = 0; i < q.joins.size (); i++)
		{
			const bq::QJoin &j = q.joins[i];
			const FHit *a = 0, *b = 0;
			for (const FHit &h : fh) { if (h.table == j.lt && h.field == j.lf) a = &h; if (h.table == j.rt && h.field == j.rf) b = &h; }
			if (!a || !b) continue;
			bool lr = a->x < b->x;
			int x1 = lr ? a->x + a->w : a->x, y1 = a->y + a->h / 2, x2 = lr ? b->x : b->x + b->w, y2 = b->y + b->h / 2;
			int xm = (x1 + x2) / 2;
			unsigned c = jet (J_TEXTE2);
			ui_fill (wmin (x1, xm), y1, abs (xm - x1) + 1, 2, c);
			ui_fill (xm, wmin (y1, y2), 2, abs (y2 - y1) + 2, c);
			ui_fill (wmin (xm, x2), y2, abs (x2 - xm) + 1, 2, c);
			int hy = (y1 + y2) / 2;
			ui_rbox (xm - 8, hy - 8, 18, 18, 4, jet (J_SURFACE), jet (J_SURFACE));
			ui_frame (xm - 8, hy - 8, 18, 18, c);
			text (j.type == bq::J_INNER ? "=" : (j.type == bq::J_LEFT) == lr ? "\xE2\x86\x92" : "\xE2\x86\x90", xm - 5, hy + 5, jet (J_TEXTE1), 12, true);
			jh.push_back ({ xm, hy, i });
		}
		if (q.tables.empty ()) text (TR ("+ Table\xE2\x80\xA6 ajoute une table. Tirez un champ sur un champ d'une autre table : une jointure ; dans la grille : une colonne."), 20, 30, jet (J_TEXTE2), 13);
		else text (TR ("Tirez un champ sur un autre : une jointure (son carr\xC3\xA9 : son genre) ; double-clic ou tir\xC3\xA9 dans la grille : une colonne."), 20, Q_TOP - 10, jet (J_TEXTE2), 12);
		if (dragKind == 2) { ui_fill (mx - 40, my - 10, 80, 20, jet (J_ACCENT)); text (dragF, mx - 36, my + 5, 0xFFFFFF, 12, false, 72); }
	}

	// ---- the grid of Access: the columns ---------------------------------------------------------------------------
	std::vector<int> rows () const
	{
		std::vector<int> r = { QR_FIELD, QR_TABLE };
		if (q.totals && q.kind == bq::Q_SELECT) r.push_back (QR_TOTAL);
		if (q.kind == bq::Q_SELECT) { r.push_back (QR_SORT); r.push_back (QR_SHOW); }
		if (q.kind == bq::Q_UPDATE) r.push_back (QR_UPDATE);
		r.push_back (QR_CRIT); r.push_back (QR_OR);
		return r;
	}
	std::string cell_text (const bq::QCol &c, int row) const
	{
		switch (row)
		{
		case QR_FIELD: return c.field;
		case QR_TABLE: return c.table;
		case QR_TOTAL: return TR (bq::TOTALS[c.total]);
		case QR_SORT: return c.sort == 1 ? TR ("Croissant") : c.sort == 2 ? TR ("D\xC3\xA9" "croissant") : "";
		case QR_SHOW: return c.show ? "\xE2\x9C\x93" : "";
		case QR_CRIT: return c.crit;
		case QR_OR: return c.orc;
		default: return c.update;
		}
	}
	int gy0 () const { return Q_TOP + 8; }
	void paint_grid (int w, int h)
	{
		static const char *LAB[] = { "Champ", "Table", "Op\xC3\xA9ration", "Tri", "Afficher", "Crit\xC3\xA8res", "Ou", "Mise \xC3\xA0 jour" };
		ui_fill (0, Q_TOP, w, h - Q_TOP, jet (J_SURFACE));
		ui_fill (0, Q_TOP, w, 1, jet (J_LIGNE_FORTE));
		std::vector<int> rs = rows ();
		int y0 = gy0 ();
		for (size_t r = 0; r < rs.size (); r++)
		{
			int y = y0 + (int) r * Q_GROW;
			ui_fill (0, y, Q_LAB, Q_GROW, jet (J_FACE));
			text (rs[r] == 1 ? "Table" : TR (LAB[rs[r]]), 10, y + 20, jet (J_TEXTE2), 13, true);
			ui_fill (0, y + Q_GROW - 1, w, 1, jet (J_LIGNE));
		}
		for (size_t c = 0; c <= q.cols.size (); c++)
		{
			int x = Q_LAB + (int) c * Q_COLW;
			if (x > w) break;
			ui_fill (x, y0, 1, (int) rs.size () * Q_GROW, jet (J_LIGNE));
			if (c == q.cols.size ()) { text (TR ("(un champ)"), x + 10, y0 + 20, jet (J_TEXTE3), 13); continue; }
			for (size_t r = 0; r < rs.size (); r++)
			{
				int y = y0 + (int) r * Q_GROW;
				ui_clip (x + 1, y, Q_COLW - 2, Q_GROW);
				std::string t = cell_text (q.cols[c], rs[r]);
				text (t, x + 8, y + 20, rs[r] == QR_SHOW ? accent_text () : jet (J_TEXTE1), 13, rs[r] == QR_SHOW, Q_COLW - 14);
				ui_clip (0, 0, 0, 0);
			}
		}
	}

	// ---- the simple variant -------------------------------------------------------------------------------------------
	struct SHit { int x, y, w, h, what, i; };		// what: 1 table, 2 conj, 3 field, 4 op, 5 kind, 6 value, 7 remove, 8 add cond, 9 sort field, 10 sort dir, 11 add sort, 12 remove sort
	std::vector<SHit> sh;
	int chip (int x, int y, const std::string &t, int what, int i, bool accent = false)
	{
		int w = text_w (t, 13) + 34;
		ui_rbox (x, y, w, 30, 6, jet (J_LIGNE_FORTE), jet (J_LIGNE_FORTE));
		ui_rbox (x + 1, y + 1, w - 2, 28, 5, jet (J_SURFACE), jet (J_SURFACE));
		text (t, x + 10, y + 20, accent ? accent_text () : jet (J_TEXTE1), 13);
		text ("\xE2\x96\xBE", x + w - 18, y + 20, jet (J_TEXTE3), 11);
		sh.push_back ({ x, y, w, 30, what, i });
		return x + w + 6;
	}
	void paint_simple (int w, int h)
	{
		ui_fill (0, 0, w, h, jet (J_SURFACE));
		sh.clear ();
		int y = 20;
		text ("Table", 24, y + 20, jet (J_TEXTE2), 13, true);
		chip (90, y, q.stable.empty () ? std::string (TR ("(choisir)")) : q.stable, 1, 0, true);
		y += 50;
		auto section = [&] (const char *t) { text (std::string ("\xE2\x96\xBE  ") + TR (t), 24, y + 18, jet (J_TEXTE1), 14, true); y += 34; };
		section ("Filtre");
		for (size_t i = 0; i < q.conds.size (); i++)
		{
			const bq::QCond &c = q.conds[i];
			text ("\xC3\x97", 30, y + 21, jet (J_DANGER), 15, true); sh.push_back ({ 24, y, 22, 30, 7, (int) i });
			int x = chip (56, y, i == 0 ? std::string (TR ("O\xC3\xB9")) : c.conj ? std::string (TR ("Ou")) : std::string (TR ("Et")), 2, (int) i);
			x = chip (x, y, c.field.empty () ? std::string (TR ("(champ)")) : c.field, 3, (int) i);
			x = chip (x, y, TR (bq::OPS[c.op]), 4, (int) i);
			if (c.op != bq::O_EMPTY && c.op != bq::O_NOTEMPTY)
			{
				x = chip (x, y, c.param ? TR ("Param\xC3\xA8tre") : TR ("Valeur"), 5, (int) i, c.param);
				x = chip (x, y, c.value.empty () ? std::string ("\xE2\x80\xA6") : c.value, 6, (int) i);
			}
			y += 40;
		}
		text (TR ("+ Ajouter une condition"), 56, y + 18, accent_text (), 13); sh.push_back ({ 56, y, 220, 26, 8, 0 }); y += 44;
		section ("Tri");
		for (size_t i = 0; i < q.sorts.size (); i++)
		{
			text ("\xC3\x97", 30, y + 21, jet (J_DANGER), 15, true); sh.push_back ({ 24, y, 22, 30, 12, (int) i });
			int x = chip (56, y, q.sorts[i].field.empty () ? std::string (TR ("(champ)")) : q.sorts[i].field, 9, (int) i);
			chip (x, y, q.sorts[i].desc ? TR ("D\xC3\xA9" "croissant") : TR ("Croissant"), 10, (int) i);
			y += 40;
		}
		text (TR ("+ Ajouter un tri"), 56, y + 18, accent_text (), 13); sh.push_back ({ 56, y, 200, 26, 11, 0 }); y += 44;
		section ("Param\xC3\xA8tres");
		bool any = false;
		for (const bq::QCond &c : q.conds)
			if (c.param && !c.value.empty ())
			{
				any = true;
				text (c.value + "  \xC2\xB7  " + TR ("demand\xC3\xA9 \xC3\xA0 l'ex\xC3\xA9" "cution ; vide : pas de filtre"), 56, y + 18, jet (J_TEXTE1), 13);
				y += 28;
			}
		if (!any) text (TR ("Aucun : une condition dont la valeur est \xC2\xAB Param\xC3\xA8tre \xC2\xBB en fait un."), 56, y + 18, jet (J_TEXTE3), 13);
	}

	// ---- drawing and the mouse -----------------------------------------------------------------------------------------
	void paint (long w, long h)
	{
		if (q.mode == bq::M_SIMPLE) { paint_simple ((int) w, (int) h); return; }
		paint_desk ((int) w);
		paint_grid ((int) w, (int) h);
	}
	std::string menu (const std::vector<std::string> &items, int wx, int wy, long &k)
	{
		std::string s;
		for (auto &i : items) { s += i; s += '\0'; }
		s += '\0';
		k = ui_popup_local (wx, wy, (long) s.data (), 260);
		return k >= 0 && k < (long) items.size () ? items[(size_t) k] : "";
	}
	void add_table_menu (int wx, int wy)
	{
		long k;
		std::string t = menu (tables, wx, wy, k);
		if (t.empty ()) return;
		int x = 24 + (int) q.tables.size () * (Q_BOXW + 60);
		q.tables.push_back ({ t, x, 20 });
		// the joins the base knows (its foreign keys) drawn at once
		for (const bm::Rel &r : g_db.relations (t))
			for (const bq::QTable &o : q.tables)
				if (o.name == r.table && o.name != t)
				{
					bq::QJoin j;
					if (r.parent) { j.lt = r.table; j.lf = key_of (r.table); j.rt = t; j.rf = r.field; }
					else { j.lt = t; j.lf = key_of (t); j.rt = r.table; j.rf = r.field; }
					q.joins.push_back (j);
				}
		dirty = true;
		ui_view_dirty (view);
	}
	std::string key_of (const std::string &t)
	{
		bm::Table tb;
		if (g_db.read_table (t, tb)) { int k = tb.key (); if (k >= 0) return tb.fields[(size_t) k].name; }
		return "rowid";
	}
	void add_column (const std::string &t, const std::string &f)
	{
		bq::QCol c; c.field = f; c.table = t;
		q.cols.push_back (c);
		dirty = true;
		ui_view_dirty (view);
	}
	// the text field over a cell of the grid (criteria, an expression, an update's value)
	int edCol = -1, edRow = -1;
	void begin_cell (int c, int row, int x, int y)
	{
		edCol = c; edRow = row;
		std::string t = c < (int) q.cols.size () ? cell_text (q.cols[(size_t) c], row) : "";
		ui_w_move (edit, vx + x + 1, vy + y + 1, Q_COLW - 2, Q_GROW - 2);
		ui_w_set_text (edit, (long) t.c_str ());
		ui_w_show (edit, 1);
		ui_w_focus (edit);
		ui_textbox_select (edit, 0, (long) t.size ());
	}
	void commit ()
	{
		if (edCol < 0) return;
		std::string t = (const char *) ui_w_get_text (edit);
		if (edCol >= (int) q.cols.size ()) { if (t.empty ()) { cancel (); return; } q.cols.push_back (bq::QCol ()); }
		bq::QCol &c = q.cols[(size_t) edCol];
		if (edRow == QR_FIELD) c.field = t; else if (edRow == QR_CRIT) c.crit = t; else if (edRow == QR_OR) c.orc = t; else if (edRow == QR_UPDATE) c.update = t;
		dirty = true;
		cancel ();
	}
	void cancel () { edCol = edRow = -1; ui_w_show (edit, 0); ui_w_focus (view); ui_view_dirty (view); }
	long mouse (long kind, long x, long y, long info)
	{
		int clicks = (int) (info & 255), buttons = (int) (info >> 8 & 255);
		mx = (int) x; my = (int) y;
		if (q.mode == bq::M_SIMPLE) { if (kind == 1) simple_click ((int) x, (int) y); return 0; }
		if (kind == 1 && edCol >= 0) commit ();
		if (kind == 0 && (buttons & 1) && dragKind == 1 && dragTable >= 0)
		{
			q.tables[(size_t) dragTable].x = wmax (0, (int) x - offx); q.tables[(size_t) dragTable].y = wmax (0, wmin (Q_TOP - 60, (int) y - offy));
			dirty = true; ui_view_dirty (view); return 0;
		}
		if (kind == 0 && dragKind == 2) { ui_view_dirty (view); return 0; }
		if (kind == 2)
		{
			if (dragKind == 2)
			{
				for (const FHit &h : fh)
					if (x >= h.x && x < h.x + h.w && y >= h.y && y < h.y + h.h && h.table != dragT && h.field != "*" && dragF != "*")
					{ q.joins.push_back ({ dragT, dragF, h.table, h.field, bq::J_INNER }); dirty = true; }
				if (y > Q_TOP) add_column (dragT, dragF);
			}
			dragKind = 0; ui_view_dirty (view);
			return 0;
		}
		if (kind != 1) return 0;
		ui_w_focus (view);
		if (y < Q_TOP)
		{
			for (const JHit &j : jh)
				if (abs ((int) x - j.x) <= 10 && abs ((int) y - j.y) <= 10)
				{
					long k;
					const bq::QJoin &jn = q.joins[j.join];
					menu ({ TR ("Les lignes qui ont un lien des deux c\xC3\xB4t\xC3\xA9s (interne)"), std::string (TR ("Toutes les lignes de ")) + jn.lt + TR (" (gauche)"),
						std::string (TR ("Toutes les lignes de ")) + jn.rt + TR (" (droite)"), "-", TR ("Supprimer la jointure") }, vx + (int) x, vy + (int) y, k);
					if (k >= 0 && k <= 2) q.joins[j.join].type = (int) k;
					else if (k == 4) q.joins.erase (q.joins.begin () + (long) j.join);
					dirty = true; ui_view_dirty (view);
					return 0;
				}
			for (size_t i = 0; i < heads.size (); i++)
				if (x >= heads[i].x && x < heads[i].x + heads[i].w && y >= heads[i].y && y < heads[i].y + heads[i].h)
				{
					if (buttons & 2)
					{
						long k; menu ({ TR ("Retirer la table de la requ\xC3\xAAte") }, vx + (int) x, vy + (int) y, k);
						if (k == 0)
						{
							std::string t = q.tables[i].name;
							q.tables.erase (q.tables.begin () + (long) i);
							for (size_t a = q.joins.size (); a-- > 0;) if (q.joins[a].lt == t || q.joins[a].rt == t) q.joins.erase (q.joins.begin () + (long) a);
							for (size_t a = q.cols.size (); a-- > 0;) if (q.cols[a].table == t) q.cols.erase (q.cols.begin () + (long) a);
							dirty = true; ui_view_dirty (view);
						}
						return 0;
					}
					dragKind = 1; dragTable = (int) i; offx = (int) x - heads[i].x; offy = (int) y - heads[i].y;
					return 0;
				}
			for (const FHit &h : fh)
				if (x >= h.x && x < h.x + h.w && y >= h.y && y < h.y + h.h)
				{
					if (clicks >= 2) { add_column (h.table, h.field); return 0; }
					dragKind = 2; dragT = h.table; dragF = h.field;
					return 0;
				}
			return 0;
		}
		// the grid
		std::vector<int> rs = rows ();
		int r = ((int) y - gy0 ()) / Q_GROW, c = ((int) x - Q_LAB) / Q_COLW;
		if (y < gy0 () || r >= (int) rs.size () || x < Q_LAB || c < 0 || c > (int) q.cols.size ()) return 0;
		int row = rs[(size_t) r], cx = Q_LAB + c * Q_COLW, cy = gy0 () + r * Q_GROW;
		if (buttons & 2 && c < (int) q.cols.size ())
		{
			long k; menu ({ TR ("Supprimer la colonne"), TR ("D\xC3\xA9placer \xC3\xA0 gauche") }, vx + (int) x, vy + (int) y, k);
			if (k == 0) q.cols.erase (q.cols.begin () + c);
			else if (k == 1 && c > 0) std::swap (q.cols[(size_t) c], q.cols[(size_t) c - 1]);
			dirty = true; ui_view_dirty (view);
			return 0;
		}
		cell_click (c, row, cx, cy);
		return 0;
	}
	void cell_click (int c, int row, int cx, int cy)
	{
		bool have = c < (int) q.cols.size ();
		long k;
		if (row == QR_FIELD)
		{
			std::vector<std::string> items;
			std::vector<std::pair<std::string, std::string>> map;
			for (const bq::QTable &t : q.tables) for (const std::string &f : fields_of (t.name)) { items.push_back (t.name + "." + f); map.push_back ({ t.name, f }); }
			items.push_back ("-"); items.push_back (TR ("Expression\xE2\x80\xA6 (Nom : [champ]*2)"));
			menu (items, vx + cx, vy + cy + Q_GROW, k);
			if (k >= 0 && k < (long) map.size ())
			{
				if (!have) q.cols.push_back (bq::QCol ());
				q.cols[(size_t) c].table = map[(size_t) k].first; q.cols[(size_t) c].field = map[(size_t) k].second;
				dirty = true;
			}
			else if (k == (long) items.size () - 1) begin_cell (c, row, cx, cy);
		}
		else if (!have) return;
		else if (row == QR_TABLE) { std::vector<std::string> ts; for (auto &t : q.tables) ts.push_back (t.name); std::string t = menu (ts, vx + cx, vy + cy + Q_GROW, k); if (!t.empty ()) { q.cols[(size_t) c].table = t; dirty = true; } }
		else if (row == QR_TOTAL) { std::vector<std::string> ts; for (const char *t : bq::TOTALS) ts.push_back (TR (t)); menu (ts, vx + cx, vy + cy + Q_GROW, k); if (k >= 0) { q.cols[(size_t) c].total = (int) k; dirty = true; } }
		else if (row == QR_SORT) { menu ({ TR ("(aucun)"), TR ("Croissant"), TR ("D\xC3\xA9" "croissant") }, vx + cx, vy + cy + Q_GROW, k); if (k >= 0) { q.cols[(size_t) c].sort = (int) k; dirty = true; } }
		else if (row == QR_SHOW) { q.cols[(size_t) c].show = !q.cols[(size_t) c].show; dirty = true; }
		else begin_cell (c, row, cx, cy);
		ui_view_dirty (view);
	}
	void simple_click (int x, int y)
	{
		for (const SHit &h : sh)
		{
			if (x < h.x || x >= h.x + h.w || y < h.y || y >= h.y + h.h) continue;
			long k;
			int wx = vx + h.x, wy = vy + h.y + h.h;
			std::vector<std::string> flds = q.stable.empty () ? std::vector<std::string> () : fields_of (q.stable);
			switch (h.what)
			{
			case 1: { std::string t = menu (tables, wx, wy, k); if (!t.empty () && t != q.stable) { q.stable = t; q.conds.clear (); q.sorts.clear (); } break; }
			case 2: if (h.i > 0) { menu ({ TR ("Et"), TR ("Ou") }, wx, wy, k); if (k >= 0) q.conds[(size_t) h.i].conj = (int) k; } break;
			case 3: { std::string f = menu (flds, wx, wy, k); if (!f.empty ()) q.conds[(size_t) h.i].field = f; break; }
			case 4: { std::vector<std::string> o; for (const char *s : bq::OPS) o.push_back (TR (s)); menu (o, wx, wy, k); if (k >= 0) q.conds[(size_t) h.i].op = (int) k; break; }
			case 5: menu ({ TR ("Valeur"), TR ("Param\xC3\xA8tre (demand\xC3\xA9 \xC3\xA0 l'ex\xC3\xA9" "cution)") }, wx, wy, k); if (k >= 0) q.conds[(size_t) h.i].param = k == 1; break;
			case 6:
			{
				char b[200]; snprintf (b, sizeof b, "%s", q.conds[(size_t) h.i].value.c_str ());
				const char *ask = q.conds[(size_t) h.i].param ? TR ("Nom du param\xC3\xA8tre (ce qui sera demand\xC3\xA9) :") : TR ("Valeur :");
				if (ui_ask ((long) TR ("Condition"), (long) ask, (long) b, sizeof b) == 1) q.conds[(size_t) h.i].value = b;
				break;
			}
			case 7: q.conds.erase (q.conds.begin () + h.i); break;
			case 8: { bq::QCond c; if (!flds.empty ()) c.field = flds.size () > 1 ? flds[1] : flds[0]; q.conds.push_back (c); break; }
			case 9: { std::string f = menu (flds, wx, wy, k); if (!f.empty ()) q.sorts[(size_t) h.i].field = f; break; }
			case 10: q.sorts[(size_t) h.i].desc = !q.sorts[(size_t) h.i].desc; break;
			case 11: { bq::QSort s; if (!flds.empty ()) s.field = flds.size () > 1 ? flds[1] : flds[0]; q.sorts.push_back (s); break; }
			case 12: q.sorts.erase (q.sorts.begin () + h.i); break;
			}
			dirty = true;
			ui_view_dirty (view);
			return;
		}
	}
	long key (long hid, long ch, long mods)
	{
		(void) ch; (void) mods;
		if (hid == KEY_ESC && edCol >= 0) { cancel (); return 0; }
		return -1;
	}
};

} // namespace bu
#endif
