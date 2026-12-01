//
// source.h -- the records of a form or a report: a table, or a select query (its SQL, its parameters, its columns as
// fields, their kinds when they come from a field). No UIKit: forms (form.h), reports (report.h) and, later,
// baseweb read their sources through it.
//
#ifndef _base_source_h
#define _base_source_h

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

} // namespace bu
#endif
