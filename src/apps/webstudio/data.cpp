//
// data.cpp -- les bases du site (data.h), par DBKit
//
#include "data.h"
#include <algorithm>
#include <dbkit.h>
#include <string.h>

namespace ws {

Str ident (const Str &n) { return "\"" + replaced (n, "\"", "\"\"") + "\""; }
static Str quoted (const Str &n) { return "'" + replaced (n, "'", "''") + "'"; }
bool Base::fail () { error = m_db ? db_error (m_db) : "?"; return false; }
bool Base::open (const Str &p, bool create)
{
	close ();
	error.clear ();
	path = p;
	int r = db_open (p.c_str (), create ? DB_OPEN_CREATE : 0, &m_db);
	if (r != DB_OK) { fail (); close (); return false; }
	db_busy_timeout (m_db, 1500);
	db_stmt *s = 0;
	r = db_prepare (m_db, "select count(*) from sqlite_master", &s);		// (un fichier qui n'est pas une base ne se voit qu'a la lecture)
	if (r == DB_OK) r = db_step (s);
	if (r != DB_ROW) fail ();
	if (s) db_finalize (s);
	if (r != DB_ROW) { close (); return false; }
	return true;
}
void Base::close () { if (m_db) db_close (m_db); m_db = 0; }
static Cell cell (db_stmt *s, int i)
{
	Cell c;
	int t = db_col_type (s, i);
	c.null = t == DB_NULL;
	c.number = t == DB_INTEGER || t == DB_FLOAT;
	if (t == DB_BLOB) { c.blob = true; c.v = size_text (db_col_bytes (s, i)); }
	else if (!c.null) { const char *p = db_col_text (s, i); int n = db_col_bytes (s, i); if (p) c.v.assign (p, (size_t) n); }
	return c;
}
std::vector<TableInfo> Base::tables ()
{
	std::vector<TableInfo> v;
	db_stmt *s = 0;
	if (!m_db) return v;
	if (db_prepare (m_db, "select name, type from sqlite_master where type in ('table', 'view') and name not like 'sqlite\\_%' escape '\\' order by type, name collate nocase", &s) == DB_OK)
		while (db_step (s) == DB_ROW) { TableInfo t; t.name = db_col_text (s, 0); t.view = !strcmp (db_col_text (s, 1), "view"); v.push_back (t); }
	if (s) db_finalize (s);
	for (TableInfo &t : v)
	{
		s = 0;
		if (db_prepare (m_db, ("select count(*) from " + ident (t.name)).c_str (), &s) == DB_OK && db_step (s) == DB_ROW) t.rows = db_col_int (s, 0);
		if (s) db_finalize (s);
	}
	return v;
}
std::vector<Column> Base::columns (const Str &table)
{
	std::vector<Column> v;
	db_stmt *s = 0;
	if (m_db && db_prepare (m_db, ("select name, type, \"notnull\", dflt_value, pk from pragma_table_info(" + quoted (table) + ")").c_str (), &s) == DB_OK)
		while (db_step (s) == DB_ROW)
		{
			Column c;
			c.name = cell (s, 0).v; c.type = cell (s, 1).v; c.must = db_col_int (s, 2) != 0; c.def = cell (s, 3).v; c.key = (int) db_col_int (s, 4);
			v.push_back (c);
		}
	if (s) db_finalize (s);
	return v;
}
Str Base::create_sql (const Str &t)
{
	Str o;
	db_stmt *s = 0;
	if (m_db && db_prepare (m_db, "select sql from sqlite_master where name = ?1", &s) == DB_OK) { db_bind_text (s, 1, t.c_str (), -1); if (db_step (s) == DB_ROW) o = cell (s, 0).v; }
	if (s) db_finalize (s);
	return o;
}
bool Base::page (const Str &table, const Str &sort, bool desc, const Str &filter, long long at, int most, Grid &g)
{
	g = Grid ();
	std::vector<Column> cols = columns (table);
	if (cols.empty ()) return fail ();
	for (const Column &c : cols) g.cols.push_back (c.name);
	Str where;
	if (!filter.empty ()) { for (const Column &c : cols) where += (where.empty () ? " where " : " or ") + ident (c.name) + " like ?1 escape '\\'"; }
	const Str like = "%" + replaced (replaced (replaced (filter, "\\", "\\\\"), "%", "\\%"), "_", "\\_") + "%";
	db_stmt *s = 0;
	bool ids = true;
	auto bind = [&] { if (!filter.empty ()) db_bind_text (s, 1, like.data (), (int) like.size ()); };
	if (db_prepare (m_db, ("select count(*) from " + ident (table) + where).c_str (), &s) != DB_OK) { fail (); if (s) db_finalize (s); return false; }
	bind ();
	if (db_step (s) == DB_ROW) g.total = db_col_int (s, 0);
	db_finalize (s);
	s = 0;
	Str list;
	for (const Column &c : cols) list += ", " + ident (c.name);
	Str tail = " from " + ident (table) + where + (sort.empty () ? Str () : " order by " + ident (sort) + (desc ? " desc" : "")) + fmt (" limit %d offset %lld", most, at);
	if (db_prepare (m_db, ("select rowid" + list + tail).c_str (), &s) != DB_OK)	// (une vue, une table sans rowid)
	{
		ids = false;
		if (s) db_finalize (s);
		s = 0;
		if (db_prepare (m_db, ("select 0" + list + tail).c_str (), &s) != DB_OK) { fail (); if (s) db_finalize (s); return false; }
	}
	bind ();
	int r;
	while ((r = db_step (s)) == DB_ROW)
	{
		std::vector<Cell> row;
		if (db_col_type (s, 0) != DB_INTEGER) ids = false;
		for (int i = 1; i < db_cols (s); i++) row.push_back (cell (s, i));
		if (ids) g.ids.push_back (db_col_int (s, 0));
		g.rows.push_back (row);
	}
	if (r != DB_DONE) fail ();
	db_finalize (s);
	if (!ids) g.ids.clear ();
	return r == DB_DONE;
}
static void put (db_stmt *s, int i, const Cell &v) { if (v.null) db_bind_null (s, i); else db_bind_text (s, i, v.v.data (), (int) v.v.size ()); }	// (l'affinite de la colonne en fait un nombre s'il le faut)
bool Base::set (const Str &t, long long id, const Str &col, const Cell &v)
{
	db_stmt *s = 0;
	bool ok = db_prepare (m_db, ("update " + ident (t) + " set " + ident (col) + " = ?1 where rowid = ?2").c_str (), &s) == DB_OK;
	if (ok) { put (s, 1, v); db_bind_int (s, 2, id); ok = db_step (s) == DB_DONE; }
	if (!ok) fail ();
	if (s) db_finalize (s);
	return ok;
}
bool Base::add (const Str &t, const std::vector<std::pair<Str, Cell> > &v, long long *id)
{
	Str a, b;
	for (size_t i = 0; i < v.size (); i++) { a += (i ? ", " : "") + ident (v[i].first); b += (i ? ", ?" : "?") + num ((long long) i + 1); }
	db_stmt *s = 0;
	bool ok = db_prepare (m_db, ("insert into " + ident (t) + (v.empty () ? Str (" default values") : " (" + a + ") values (" + b + ")")).c_str (), &s) == DB_OK;
	for (size_t i = 0; ok && i < v.size (); i++) put (s, (int) i + 1, v[i].second);
	ok = ok && db_step (s) == DB_DONE;
	if (!ok) fail ();
	else if (id) *id = db_last_id (m_db);
	if (s) db_finalize (s);
	return ok;
}
bool Base::drop_rows (const Str &t, const std::vector<long long> &ids)
{
	db_stmt *s = 0;
	if (db_begin (m_db, DB_IMMEDIATE) != DB_OK) return fail ();
	bool ok = db_prepare (m_db, ("delete from " + ident (t) + " where rowid = ?1").c_str (), &s) == DB_OK;
	for (long long id : ids) { if (!ok) break; db_reset (s); db_bind_int (s, 1, id); ok = db_step (s) == DB_DONE; }
	if (!ok) fail ();
	if (s) db_finalize (s);
	if (ok) ok = db_commit (m_db) == DB_OK || fail ();
	if (!ok) { Str e = error; db_rollback (m_db); error = e; }
	return ok;
}
bool Base::exec (const Str &sql) { return m_db && db_exec (m_db, sql.c_str ()) == DB_OK ? true : fail (); }

static Strs statements (const Str &sql)					// separees par « ; », hors des chaines, des commentaires et des declencheurs
{
	Strs out;
	Str cur;
	int begin = 0;
	bool trigger = false, some = false;
	for (size_t i = 0; i < sql.size (); )
	{
		char c = sql[i];
		size_t e = i + 1;
		if (c == '\'' || c == '"' || c == '`') { while (e < sql.size () && sql[e] != c) e++; e = std::min (e + 1, sql.size ()); some = true; }
		else if (c == '-' && i + 1 < sql.size () && sql[i + 1] == '-') { e = sql.find ('\n', i); if (e == Str::npos) e = sql.size (); }
		else if (c == '/' && i + 1 < sql.size () && sql[i + 1] == '*') { e = sql.find ("*/", i + 2); e = e == Str::npos ? sql.size () : e + 2; }
		else if (ident_char ((unsigned char) c) && c != '-')
		{
			while (e < sql.size () && ident_char ((unsigned char) sql[e]) && sql[e] != '-') e++;
			Str w = lower (sql.substr (i, e - i));
			if (w == "trigger" && begins (lower (trim (cur)), "create")) trigger = true;
			if (trigger && (w == "begin" || w == "case")) begin++;
			if (trigger && w == "end" && begin) begin--;
			some = true;
		}
		else if (c == ';' && !begin) { if (some) out.push_back (trim (cur)); cur.clear (); some = trigger = false; i = e; continue; }
		else if (!blank (c)) some = true;
		cur += sql.substr (i, e - i);
		i = e;
	}
	if (some) out.push_back (trim (cur));
	return out;
}
bool Base::query (const Str &sql, Grid &g, long long *changed, int most)
{
	g = Grid ();
	*changed = 0;
	error.clear ();
	if (!m_db) return fail ();
	for (const Str &one : statements (sql))
	{
		db_stmt *s = 0;
		if (db_prepare (m_db, one.c_str (), &s) != DB_OK) { fail (); if (s) db_finalize (s); return false; }
		int n = db_cols (s), r;
		if (n) { g = Grid (); for (int i = 0; i < n; i++) g.cols.push_back (db_col_name (s, i)); }
		while ((r = db_step (s)) == DB_ROW)
		{
			if (++g.total > most) { if (g.total > 1000000) { r = DB_DONE; break; } continue; }
			std::vector<Cell> row;
			for (int i = 0; i < n; i++) row.push_back (cell (s, i));
			g.rows.push_back (row);
		}
		if (r != DB_DONE) { fail (); db_finalize (s); return false; }
		if (!n && !begins (lower (one), "create") && !begins (lower (one), "drop") && !begins (lower (one), "alter") && !begins (lower (one), "begin") && !begins (lower (one), "commit")) *changed += db_changes (m_db);
		db_finalize (s);
	}
	return true;
}

// ---- CSV --------------------------------------------------------------------------------------------------------------------------------
Str csv_line (const Strs &v)
{
	Str o;
	for (size_t i = 0; i < v.size (); i++)
	{
		if (i) o += ',';
		if (v[i].find_first_of (",\"\n\r;") != Str::npos) o += "\"" + replaced (v[i], "\"", "\"\"") + "\"";
		else o += v[i];
	}
	return o + "\r\n";
}
std::vector<Strs> csv_read (const Str &s0)
{
	std::vector<Strs> out;
	Str s = begins (s0, "\xEF\xBB\xBF") ? s0.substr (3) : s0;
	int n[3] = { 0, 0, 0 };
	bool in = false;
	for (char c : s) { if (c == '"') in = !in; else if (!in && c == '\n') break; else if (!in) { n[0] += c == ','; n[1] += c == ';'; n[2] += c == '\t'; } }
	const char sep = n[2] > n[0] && n[2] > n[1] ? '\t' : n[1] > n[0] ? ';' : ',';
	Strs row;
	Str f;
	bool q = false, any = false;
	auto end = [&] { row.push_back (f); f.clear (); if (row.size () > 1 || !row[0].empty ()) out.push_back (row); row.clear (); any = false; };
	for (size_t i = 0; i < s.size (); i++)
	{
		char c = s[i];
		if (q) { if (c != '"') f += c; else if (i + 1 < s.size () && s[i + 1] == '"') { f += '"'; i++; } else q = false; }
		else if (c == '"' && f.empty ()) q = any = true;
		else if (c == sep) { row.push_back (f); f.clear (); any = true; }
		else if (c == '\n') end ();
		else if (c != '\r') { f += c; any = true; }
	}
	if (any || !f.empty () || !row.empty ()) end ();
	return out;
}
static int kind_of (const Str &v)						// 0 entier, 1 nombre, 2 texte
{
	size_t i = v[0] == '-' ? 1 : 0;
	int dots = 0, digits = 0;
	if (v.size () > i + 1 && v[i] == '0' && v[i + 1] != '.') return 2;	// (un code postal, un telephone)
	for (; i < v.size (); i++) { if (v[i] == '.') dots++; else if (v[i] >= '0' && v[i] <= '9') digits++; else return 2; }
	return !digits || dots > 1 || digits > 18 ? 2 : dots;
}
bool Base::import_csv (const Str &csv, const Str &table, long long *rows)
{
	*rows = 0;
	std::vector<Strs> v = csv_read (csv);
	if (v.empty ()) { error = "CSV"; return false; }
	std::vector<Column> cols = columns (table);
	Strs names;
	std::vector<size_t> from;
	Str make;
	if (cols.empty ())
	{
		for (size_t i = 0; i < v[0].size (); i++)
		{
			Str n = trim (v[0][i]), base = n.empty () ? "colonne_" + num ((long long) i + 1) : n;
			n = base;
			for (int k = 2; std::any_of (names.begin (), names.end (), [&] (const Str &x) { return lower (x) == lower (n); }); k++) n = base + "_" + num (k);
			int kind = 0;
			bool some = false;
			for (size_t r = 1; r < v.size (); r++) if (i < v[r].size () && !v[r][i].empty ()) { kind = std::max (kind, kind_of (v[r][i])); some = true; }
			names.push_back (n);
			from.push_back (i);
			make += (i ? ", " : "") + ident (n) + (!some || kind == 2 ? " TEXT" : kind ? " REAL" : " INTEGER");
		}
		make = "create table " + ident (table) + " (" + make + ")";
	}
	else for (size_t i = 0; i < v[0].size (); i++) for (const Column &c : cols) if (lower (c.name) == lower (trim (v[0][i]))) { names.push_back (c.name); from.push_back (i); }
	if (names.empty ()) { error = "no column in common"; return false; }
	if (db_begin (m_db, DB_IMMEDIATE) != DB_OK) return fail ();
	bool ok = make.empty () || exec (make);
	db_stmt *s = 0;
	if (ok)
	{
		Str a, b;
		for (size_t i = 0; i < names.size (); i++) { a += (i ? ", " : "") + ident (names[i]); b += (i ? ", ?" : "?") + num ((long long) i + 1); }
		ok = db_prepare (m_db, ("insert into " + ident (table) + " (" + a + ") values (" + b + ")").c_str (), &s) == DB_OK || fail ();
	}
	for (size_t r = 1; ok && r < v.size (); r++)
	{
		db_reset (s);
		for (size_t i = 0; i < from.size (); i++) { Cell c; c.null = from[i] >= v[r].size () || v[r][from[i]].empty (); if (!c.null) c.v = v[r][from[i]]; put (s, (int) i + 1, c); }
		ok = db_step (s) == DB_DONE || fail ();
		if (ok) ++*rows;
		else error = "line " + num ((long long) r + 1) + ": " + error;
	}
	if (s) db_finalize (s);
	if (ok) ok = db_commit (m_db) == DB_OK || fail ();
	if (!ok) { Str e = error; db_rollback (m_db); error = e; *rows = 0; }
	return ok;
}
bool Base::export_csv (const Str &sql, Str &out)
{
	Grid g;
	long long n;
	if (!query (sql, g, &n, 1000000)) return false;
	out = csv_line (g.cols);
	for (auto &r : g.rows) { Strs v; for (const Cell &c : r) v.push_back (c.null ? Str () : c.v); out += csv_line (v); }
	return true;
}
Str html_table (const Grid &g)
{
	auto e = [] (const Str &s) { return replaced (replaced (replaced (s, "&", "&amp;"), "<", "&lt;"), ">", "&gt;"); };
	Str o = "<table>\n\t<thead>\n\t\t<tr>";
	for (const Str &c : g.cols) o += "<th scope=\"col\">" + e (c) + "</th>";
	o += "</tr>\n\t</thead>\n\t<tbody>\n";
	for (auto &r : g.rows) { o += "\t\t<tr>"; for (const Cell &c : r) o += "<td>" + (c.null || c.blob ? Str () : e (c.v)) + "</td>"; o += "</tr>\n"; }
	return o + "\t</tbody>\n</table>\n";
}

} // namespace ws
