//
// source.h -- the records of a form or a report: a table, or a select query (its SQL, its parameters, its columns as
// fields, their kinds when they come from a field) ; a link's records (a list's choices) ; the calculated controls'
// expressions (CalcEnv). No UIKit, the base given: the app (form.h, grid.h, report.h) and baseweb share them.
//
#ifndef _base_source_h
#define _base_source_h

#include <dbforms.h>
#include "query.h"

#ifndef TR
#define TR(s) (s)
#endif

namespace bu {

struct FSource
{
	bm::Table t;			// the fields (a query's: its columns, their kinds when they come from a field)
	bool query = false;
	bq::Built b;			// a query's SQL, parameters, columns
	std::string problem;
	std::string from () const { return query ? "(" + b.sql + ")" : bm::qi (t.name); }
};
static FSource data_source (bm::Db &db, const std::string &source, bool sourceQuery)
{
	FSource s;
	bq::Query q;
	q.name = source;
	if (!sourceQuery)
	{
		if (db.read_table (source, s.t)) return s;
		// a view: read as a query of it (read only ; its columns' kinds by their origin)
		bool view = false;
		db_stmt *v;
		if (db_prepare (db.c, "SELECT 1 FROM sqlite_schema WHERE type = 'view' AND name = ?1", &v) == DB_OK)
		{
			db_bind_text (v, 1, source.c_str (), -1);
			view = db_step (v) == DB_ROW;
			db_finalize (v);
		}
		if (!view) { s.problem = std::string (TR ("La table ")) + source + TR (" n'existe pas (ou plus)."); return s; }
		q.mode = bq::M_SQL;
		q.sql = "SELECT * FROM " + bm::qi (source);
	}
	else if (!bq::from_json (db.object_def ("query", source), q)) { s.problem = std::string (TR ("La requ\xC3\xAAte ")) + source + TR (" n'existe pas (ou plus)."); return s; }
	s.query = true;
	if (q.kind != bq::Q_SELECT) { s.problem = TR ("Un formulaire ou un \xC3\xA9tat montre une requ\xC3\xAAte de s\xC3\xA9lection, pas une requ\xC3\xAAte qui modifie ou supprime."); return s; }
	s.b = bq::build (db, q);
	if (!s.b.error.empty ()) { s.problem = std::string (TR ("La requ\xC3\xAAte ne s'ex\xC3\xA9" "cute pas : ")) + s.b.error; return s; }
	s.t.name = source;
	for (size_t i = 0; i < s.b.names.size (); i++)
	{
		bm::Field x; x.name = s.b.names[i];
		x.kind = i < s.b.kinds.size () && s.b.kinds[i] >= 0 ? s.b.kinds[i] : bm::K_TEXT;
		if (x.kind == bm::K_AUTO || x.kind == bm::K_LINK) x.kind = bm::K_INT;	// (no list of a query's link: its number)
		s.t.fields.push_back (x);
	}
	return s;
}

// a value as a form or a report shows it: a number with its comma, euros, a date jj/mm/aaaa (an SQL result: the type
// of the value ; money: the expression named a money field)
static std::string money_text (double euros)
{
	long long v = (long long) (euros * 100 + (euros < 0 ? -0.5 : 0.5)), a = v < 0 ? -v : v;
	std::string i = std::to_string (a / 100), g;
	for (size_t k = 0; k < i.size (); k++) { if (k && (i.size () - k) % 3 == 0) g += "\xC2\xA0"; g += i[k]; }
	char b[64]; snprintf (b, sizeof b, "%s%s,%02lld \xE2\x82\xAC", v < 0 ? "-" : "", g.c_str (), a % 100);
	return b;
}
static std::string result_text (db_stmt *s, int col, bool money)
{
	int ty = db_col_type (s, col);
	if (ty == DB_NULL) return "";
	if (ty == DB_INTEGER || ty == DB_FLOAT)
	{
		double d = db_col_real (s, col);
		if (money) return money_text (d);
		if (ty == DB_INTEGER) return std::to_string (db_col_int (s, col));
		char b[48]; snprintf (b, sizeof b, "%.10g", d);
		std::string v = b; for (char &ch : v) if (ch == '.') ch = ',';
		return v;
	}
	std::string v = bm::str_of (s, col);
	if (v.size () >= 10 && v[4] == '-' && v[7] == '-' && (v.size () == 10 || v[10] == ' '))	// (a date)
		v = v.substr (8, 2) + "/" + v.substr (5, 2) + "/" + v.substr (0, 4) + (v.size () > 10 ? " " + v.substr (11, 5) : "");
	return v;
}

// A link to a table: its records as (key, text: the first text field), in the order of their texts ; false when the
// table has more than limit (shown then by their number).
static bool link_items (bm::Db &db, const bm::Field &f, std::vector<std::pair<std::string, std::string>> &out, int limit)
{
	out.clear ();
	bm::Table pt;
	if (f.kind != bm::K_LINK || f.fkTable.empty () || !db.read_table (f.fkTable, pt) || pt.key () < 0) return false;
	std::string key = pt.fields[(size_t) pt.key ()].name, show = key;
	for (const bm::Field &x : pt.fields) if (x.kind == bm::K_TEXT) { show = x.name; break; }
	db_stmt *s;
	std::string sql = "SELECT " + bm::qi (key) + ", " + bm::qi (show) + " FROM " + bm::qi (pt.name) + " ORDER BY 2 LIMIT " + std::to_string (limit + 1);
	if (db_prepare (db.c, sql.c_str (), &s) != DB_OK) return false;
	while (db_step (s) == DB_ROW) out.push_back ({ bm::str_of (s, 0), bm::str_of (s, 1) });
	db_finalize (s);
	if ((int) out.size () > limit) { out.clear (); return false; }
	return true;
}

// ---- calculated controls: what their expressions name (src/lib/dbforms translates, SQLite calculates) ------------------
struct CalcEnv
{
	bm::Db *db;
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
		if (r.empty ()) { bm::Table x; if (e->db->read_table (table, x)) r = "FROM " + bm::qi (x.name); }	// (a whole table)
		return r;
	}
	static int column (const std::string &table, const std::string &f, void *c)
	{
		CalcEnv *e = (CalcEnv *) c;
		std::string tn = table;
		if (table.empty ()) return field (f, c);
		bf::walk (*e->root, [&] (const bf::Node &n, const bf::Path &, int) { if (n.kind == bf::N_SUBFORM && n.caption == table) tn = n.table; });
		bm::Table x;
		if (!e->db->read_table (tn, x)) return -1;
		for (const bm::Field &y : x.fields) if (y.name == f) return y.kind == bm::K_MONEY ? 1 : 0;
		return -1;
	}
	bf::ExprEnv env () { bf::ExprEnv v; v.field = field; v.from = rows; v.column = column; v.ctx = this; return v; }
};
// an expression translated, then tried by SQLite (prepared, not run) -> its SQL, or why not (the designer shows it)
static bf::ExprOut calc_translate (bm::Db &db, const std::string &expr, const bm::Table &t, const bf::Node &root, const std::string &from, int first)
{
	CalcEnv ce { &db, &t, &root, from };
	bf::ExprEnv env = ce.env ();
	bf::ExprOut o = bf::translate (expr, env, first);
	if (o.error.empty ())
	{
		db_stmt *s;
		if (db_prepare (db.c, ("SELECT " + o.sql).c_str (), &s) != DB_OK) o.error = db_error (db.c);
		else db_finalize (s);
	}
	return o;
}

} // namespace bu
#endif
