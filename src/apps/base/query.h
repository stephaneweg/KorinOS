//
// query.h -- Base's queries (docs/DESIGN-BASE-DE-DONNEES.md, screen e ; technical study §5): an object of Base, kept in
// korin_objects (kind « query », its definition in JSON), in one of three forms:
//   * the grid of Access (M_GRID): tables, joins drawn between their fields, a column per field or expression, its
//     sort, shown or not, its total (with « Totaux »), its criteria written as in Access, in French or English
//     (« > 100 », « Entre 1 Et 10 », « Comme "Dup*" », « Est Null », « [Date début] » : a parameter) on two rows (Ou);
//   * the simple variant of LightSwitch (M_SIMPLE): one table, conditions (where, and, or), sorts, parameters;
//   * SQL (M_SQL): written by hand, its parameters SQLite's (:nom, ?).
// A select query, totalled or not; an update or a delete query on one table (it says first how many lines it touches).
// The SQL made here uses ?N for the parameters; their names (and kinds, found from the column they are compared to)
// go with it (Built).
//
#ifndef _base_query_h
#define _base_query_h

#include <map>
#include "model.h"

namespace bq {

enum { M_GRID, M_SIMPLE, M_SQL };
enum { Q_SELECT, Q_UPDATE, Q_DELETE };
enum { T_GROUP, T_SUM, T_AVG, T_MIN, T_MAX, T_COUNT, T_WHERE, NTOTALS };
static const char *TOTALS[NTOTALS] = { "Regrouper", "Somme", "Moyenne", "Min", "Max", "Compte", "O\xC3\xB9" };
static const char *AGG[NTOTALS] = { "", "sum", "avg", "min", "max", "count", "" };
enum { J_INNER, J_LEFT, J_RIGHT };
// the simple variant's operators
enum { O_EQ, O_NE, O_GT, O_LT, O_GE, O_LE, O_CONTAINS, O_BEGINS, O_EMPTY, O_NOTEMPTY, NOPS };
static const char *OPS[NOPS] = { "= (\xC3\xA9gal \xC3\xA0)", "<> (diff\xC3\xA9rent de)", "> (plus grand que)", "< (plus petit que)", ">= (au moins)",
				 "<= (au plus)", "contient", "commence par", "est vide", "n'est pas vide" };

struct QTable { std::string name; int x = 20, y = 20; };
struct QJoin { std::string lt, lf, rt, rf; int type = J_INNER; };
struct QCol { std::string field, table, crit, orc, update; int sort = 0, total = T_GROUP; bool show = true; };	// sort: 0, 1 asc, 2 desc
struct QCond { int conj = 0; std::string field; int op = O_EQ; bool param = false; std::string value; };	// conj: 0 and, 1 or
struct QSort { std::string field; bool desc = false; };

struct Query
{
	std::string name;
	int mode = M_GRID, kind = Q_SELECT;
	bool totals = false;
	std::vector<QTable> tables;
	std::vector<QJoin> joins;
	std::vector<QCol> cols;
	std::string sql;			// M_SQL
	std::string stable;			// M_SIMPLE: its table
	std::vector<QCond> conds;
	std::vector<QSort> sorts;
};

// ---- JSON (Base's own definitions only: objects, arrays, strings, numbers, true / false) -------------------------------
struct J
{
	int type = 0;				// 0 null, 1 bool, 2 number, 3 string, 4 array, 5 object
	double num = 0; bool b = false; std::string s;
	std::vector<J> a;
	std::vector<std::pair<std::string, J>> o;
	const J *get (const char *k) const { for (auto &p : o) if (p.first == k) return &p.second; return 0; }
	std::string str (const char *k, const char *d = "") const { const J *x = get (k); return x && x->type == 3 ? x->s : d; }
	int num_ (const char *k, int d = 0) const { const J *x = get (k); return x && x->type == 2 ? (int) x->num : x && x->type == 1 ? x->b : d; }
	bool bool_ (const char *k, bool d = false) const { const J *x = get (k); return x && x->type == 1 ? x->b : d; }
};
static void jstr (std::string &o, const std::string &s)
{
	o += '"';
	for (unsigned char c : s)
	{
		if (c == '"' || c == '\\') { o += '\\'; o += (char) c; }
		else if (c == '\n') o += "\\n"; else if (c == '\t') o += "\\t"; else if (c == '\r') o += "\\r";
		else if (c < 0x20) { char b[8]; snprintf (b, sizeof b, "\\u%04x", c); o += b; }
		else o += (char) c;
	}
	o += '"';
}
static void jskip (const char *&p) { while (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t') p++; }
static bool jparse (const char *&p, J &v)
{
	jskip (p);
	if (*p == '{')
	{
		v.type = 5; p++; jskip (p);
		if (*p == '}') { p++; return true; }
		for (;;)
		{
			J k; if (!jparse (p, k) || k.type != 3) return false;
			jskip (p); if (*p != ':') return false; p++;
			J x; if (!jparse (p, x)) return false;
			v.o.push_back ({ k.s, x });
			jskip (p); if (*p == ',') { p++; continue; } if (*p == '}') { p++; return true; } return false;
		}
	}
	if (*p == '[')
	{
		v.type = 4; p++; jskip (p);
		if (*p == ']') { p++; return true; }
		for (;;)
		{
			J x; if (!jparse (p, x)) return false;
			v.a.push_back (x);
			jskip (p); if (*p == ',') { p++; continue; } if (*p == ']') { p++; return true; } return false;
		}
	}
	if (*p == '"')
	{
		v.type = 3; p++;
		while (*p && *p != '"')
		{
			if (*p == '\\')
			{
				p++;
				if (*p == 'n') v.s += '\n'; else if (*p == 't') v.s += '\t'; else if (*p == 'r') v.s += '\r';
				else if (*p == 'u') { unsigned c = (unsigned) strtoul (std::string (p + 1, 4).c_str (), 0, 16); p += 4; if (c < 0x80) v.s += (char) c; else if (c < 0x800) { v.s += (char) (0xC0 | c >> 6); v.s += (char) (0x80 | (c & 63)); } else { v.s += (char) (0xE0 | c >> 12); v.s += (char) (0x80 | (c >> 6 & 63)); v.s += (char) (0x80 | (c & 63)); } }
				else v.s += *p;
				if (*p) p++;
				continue;
			}
			v.s += *p++;
		}
		if (*p != '"') return false;
		p++;
		return true;
	}
	if (!strncmp (p, "true", 4)) { v.type = 1; v.b = true; p += 4; return true; }
	if (!strncmp (p, "false", 5)) { v.type = 1; v.b = false; p += 5; return true; }
	if (!strncmp (p, "null", 4)) { v.type = 0; p += 4; return true; }
	char *e; v.num = strtod (p, &e);
	if (e == p) return false;
	v.type = 2; p = e;
	return true;
}

static std::string to_json (const Query &q)
{
	std::string o = "{\"mode\":";
	o += q.mode == M_SQL ? "\"sql\"" : q.mode == M_SIMPLE ? "\"simple\"" : "\"grid\"";
	o += ",\"kind\":"; o += q.kind == Q_UPDATE ? "\"update\"" : q.kind == Q_DELETE ? "\"delete\"" : "\"select\"";
	o += ",\"totals\":"; o += q.totals ? "true" : "false";
	o += ",\"sql\":"; jstr (o, q.sql);
	o += ",\"tables\":[";
	for (size_t i = 0; i < q.tables.size (); i++) { o += i ? ",{" : "{"; o += "\"name\":"; jstr (o, q.tables[i].name); o += ",\"x\":" + std::to_string (q.tables[i].x) + ",\"y\":" + std::to_string (q.tables[i].y) + "}"; }
	o += "],\"joins\":[";
	for (size_t i = 0; i < q.joins.size (); i++)
	{
		const QJoin &j = q.joins[i];
		o += i ? ",{" : "{";
		o += "\"lt\":"; jstr (o, j.lt); o += ",\"lf\":"; jstr (o, j.lf); o += ",\"rt\":"; jstr (o, j.rt); o += ",\"rf\":"; jstr (o, j.rf);
		o += ",\"type\":" + std::to_string (j.type) + "}";
	}
	o += "],\"columns\":[";
	for (size_t i = 0; i < q.cols.size (); i++)
	{
		const QCol &c = q.cols[i];
		o += i ? ",{" : "{";
		o += "\"field\":"; jstr (o, c.field); o += ",\"table\":"; jstr (o, c.table);
		o += ",\"sort\":" + std::to_string (c.sort) + ",\"show\":" + (c.show ? "true" : "false") + ",\"total\":" + std::to_string (c.total);
		o += ",\"criteria\":"; jstr (o, c.crit); o += ",\"or\":"; jstr (o, c.orc); o += ",\"update\":"; jstr (o, c.update);
		o += "}";
	}
	o += "],\"table\":"; jstr (o, q.stable);
	o += ",\"conditions\":[";
	for (size_t i = 0; i < q.conds.size (); i++)
	{
		const QCond &c = q.conds[i];
		o += i ? ",{" : "{";
		o += "\"or\":"; o += c.conj ? "true" : "false";
		o += ",\"field\":"; jstr (o, c.field); o += ",\"op\":" + std::to_string (c.op) + ",\"param\":" + (c.param ? "true" : "false");
		o += ",\"value\":"; jstr (o, c.value); o += "}";
	}
	o += "],\"sorts\":[";
	for (size_t i = 0; i < q.sorts.size (); i++) { o += i ? ",{" : "{"; o += "\"field\":"; jstr (o, q.sorts[i].field); o += ",\"desc\":"; o += q.sorts[i].desc ? "true}" : "false}"; }
	return o + "]}";
}
static bool from_json (const std::string &s, Query &q)
{
	J v; const char *p = s.c_str ();
	if (!jparse (p, v) || v.type != 5) return false;
	std::string m = v.str ("mode", "grid"), k = v.str ("kind", "select");
	q.mode = m == "sql" ? M_SQL : m == "simple" ? M_SIMPLE : M_GRID;
	q.kind = k == "update" ? Q_UPDATE : k == "delete" ? Q_DELETE : Q_SELECT;
	q.totals = v.bool_ ("totals");
	q.sql = v.str ("sql");
	q.stable = v.str ("table");
	if (const J *a = v.get ("tables")) for (const J &x : a->a) { QTable t; t.name = x.str ("name"); t.x = x.num_ ("x", 20); t.y = x.num_ ("y", 20); q.tables.push_back (t); }
	if (const J *a = v.get ("joins")) for (const J &x : a->a) { QJoin j; j.lt = x.str ("lt"); j.lf = x.str ("lf"); j.rt = x.str ("rt"); j.rf = x.str ("rf"); j.type = x.num_ ("type"); q.joins.push_back (j); }
	if (const J *a = v.get ("columns"))
		for (const J &x : a->a)
		{
			QCol c; c.field = x.str ("field"); c.table = x.str ("table"); c.sort = x.num_ ("sort"); c.show = x.bool_ ("show", true); c.total = x.num_ ("total");
			c.crit = x.str ("criteria"); c.orc = x.str ("or"); c.update = x.str ("update");
			q.cols.push_back (c);
		}
	if (const J *a = v.get ("conditions"))
		for (const J &x : a->a) { QCond c; c.conj = x.bool_ ("or"); c.field = x.str ("field"); c.op = x.num_ ("op"); c.param = x.bool_ ("param"); c.value = x.str ("value"); q.conds.push_back (c); }
	if (const J *a = v.get ("sorts")) for (const J &x : a->a) { QSort t; t.field = x.str ("field"); t.desc = x.bool_ ("desc"); q.sorts.push_back (t); }
	return true;
}

// ---- making the SQL -----------------------------------------------------------------------------------------------------
struct Built
{
	std::string sql, count;			// the statement; for an action query, the count of the lines it touches
	std::vector<std::string> params;	// ?1 ... in order
	std::vector<int> pkinds;		// their kinds (the column compared to them), K_TEXT by default
	std::vector<std::string> names;		// the result's columns
	std::vector<int> kinds;			// and their kinds (money, date…), when they come from a field
	std::string error;
};

struct Ctx
{
	bm::Db *db;
	std::vector<bm::Table> tables;		// the query's tables, read from the base
	Built *b;
	const bm::Field *field (const std::string &t, const std::string &f) const
	{
		for (const bm::Table &x : tables) if (t.empty () || x.name == t) for (const bm::Field &y : x.fields) if (y.name == f) return &y;
		return 0;
	}
	std::string table_of (const std::string &f) const { for (const bm::Table &x : tables) for (const bm::Field &y : x.fields) if (y.name == f) return x.name; return ""; }
	int param (const std::string &name, int kind)
	{
		for (size_t i = 0; i < b->params.size (); i++)
			if (!strcasecmp (b->params[i].c_str (), name.c_str ())) { if (b->pkinds[i] == bm::K_TEXT) b->pkinds[i] = kind; return (int) i + 1; }
		b->params.push_back (name); b->pkinds.push_back (kind);
		return (int) b->params.size ();
	}
};

static std::string lower (const std::string &s) { std::string o; for (char c : s) o += (char) tolower ((unsigned char) c); return o; }
static std::string trim (std::string s) { while (!s.empty () && s[0] == ' ') s.erase (0, 1); while (!s.empty () && s.back () == ' ') s.pop_back (); return s; }
static bool starts (const std::string &s, const char *w) { size_t n = strlen (w); return s.size () >= n && !strncasecmp (s.c_str (), w, n) && (s.size () == n || s[n] == ' ' || s[n] == '(' || s[n] == '"' || s[n] == '\''); }

// An expression of Access (« [Quantité]*[Prix unitaire] », « [Clients].[Nom] », « [Date début] » a parameter) as SQL.
static std::string expr_sql (Ctx &x, const std::string &e, int kindHint = bm::K_TEXT)
{
	std::string o;
	for (size_t i = 0; i < e.size ();)
	{
		char c = e[i];
		if (c == '"' || c == '\'')					// a text: SQL's single quotes
		{
			size_t j = i + 1; std::string t;
			while (j < e.size () && e[j] != c) t += e[j++];
			o += bm::qt (t); i = j + 1; continue;
		}
		if (c != '[') { o += c; i++; continue; }
		size_t j = e.find (']', i);
		if (j == std::string::npos) { o += e.substr (i); break; }
		std::string a = e.substr (i + 1, j - i - 1);
		i = j + 1;
		if (i + 1 < e.size () && e[i] == '.' && e[i + 1] == '[')		// [Table].[Champ]
		{
			size_t k = e.find (']', i + 2);
			std::string f = e.substr (i + 2, k - i - 2);
			o += bm::qi (a) + "." + bm::qi (f);
			i = k + 1; continue;
		}
		std::string t = x.table_of (a);
		if (!t.empty ()) o += x.tables.size () > 1 ? bm::qi (t) + "." + bm::qi (a) : bm::qi (a);
		else o += "?" + std::to_string (x.param (a, kindHint));		// (not a field: a parameter)
	}
	return o;
}
// A value written in a criterion, as SQL, for a column of this kind.
static std::string value_sql (Ctx &x, std::string v, int kind)
{
	v = trim (v);
	if (v.empty ()) return "NULL";
	if (v[0] == '[') return expr_sql (x, v, kind);
	if (v[0] == '"' || v[0] == '\'') { std::string t = v.substr (1, v.size () >= 2 && v.back () == v[0] ? v.size () - 2 : v.size () - 1); v = t; if (kind == bm::K_TEXT || kind == bm::K_MEMO) return bm::qt (t); }
	std::string l = lower (v);
	if (kind == bm::K_BOOL)
	{
		if (l == "oui" || l == "vrai" || l == "yes" || l == "true" || l == "1") return "1";
		if (l == "non" || l == "faux" || l == "no" || l == "false" || l == "0") return "0";
	}
	int d, m, y; char tail;
	if ((kind == bm::K_DATE || kind == bm::K_DATETIME || kind == bm::K_TEXT) && sscanf (v.c_str (), "%d/%d/%d%c", &d, &m, &y, &tail) == 3)
	{
		char b[16]; snprintf (b, sizeof b, "%04d-%02d-%02d", y < 100 ? y + 2000 : y, m, d);
		return bm::qt (b);
	}
	std::string n; bool num = !v.empty ();
	for (char c : v) { if (c == ',') c = '.'; if ((c >= '0' && c <= '9') || c == '.' || c == '-' || c == '+') n += c; else if (c != ' ') num = false; }
	if (num && !n.empty () && kind != bm::K_TEXT && kind != bm::K_MEMO)
	{
		if (kind == bm::K_MONEY) { char b[32]; snprintf (b, sizeof b, "%lld", (long long) (strtod (n.c_str (), 0) * 100 + (n[0] == '-' ? -0.5 : 0.5))); return b; }
		return n;
	}
	return bm::qt (v);
}
// A criterion of Access on the expression e (a field of this kind) -> a SQL condition ("" : none).
static std::string crit_sql (Ctx &x, const std::string &e, int kind, std::string c)
{
	c = trim (c);
	if (c.empty ()) return "";
	std::string l = lower (c);
	if (l == "est null" || l == "is null") return e + " IS NULL";
	if (l == "est pas null" || l == "is not null" || l == "pas null" || l == "not null") return e + " IS NOT NULL";
	if (starts (c, "pas") || starts (c, "not")) return "NOT (" + crit_sql (x, e, kind, c.substr (l[0] == 'p' ? 3 : 3)) + ")";
	if (starts (c, "entre") || starts (c, "between"))
	{
		std::string r = c.substr (l[0] == 'e' ? 5 : 7);
		std::string rl = lower (r);
		size_t et = rl.find (" et "); size_t n = 4;
		if (et == std::string::npos) { et = rl.find (" and "); n = 5; }
		if (et == std::string::npos) return e + " = " + value_sql (x, r, kind);
		std::string lo = value_sql (x, r.substr (0, et), kind);		// (in this order: the parameters' numbers follow it)
		std::string hi = value_sql (x, r.substr (et + n), kind);
		return e + " BETWEEN " + lo + " AND " + hi;
	}
	if (starts (c, "comme") || starts (c, "like"))
	{
		std::string v = trim (c.substr (l[0] == 'c' ? 5 : 4));
		if (!v.empty () && v[0] == '[') return e + " LIKE " + expr_sql (x, v, kind);
		if (!v.empty () && (v[0] == '"' || v[0] == '\'')) v = v.substr (1, v.size () >= 2 ? v.size () - 2 : 0);
		for (char &ch : v) { if (ch == '*') ch = '%'; else if (ch == '?') ch = '_'; }
		return e + " LIKE " + bm::qt (v);
	}
	if (starts (c, "dans") || starts (c, "in"))
	{
		std::string r = trim (c.substr (l[0] == 'd' ? 4 : 2));
		if (!r.empty () && r[0] == '(') r = r.substr (1, r.size () >= 2 ? r.size () - 2 : 0);
		std::string o;
		size_t a = 0;
		for (size_t i = 0; i <= r.size (); i++)
			if (i == r.size () || r[i] == ';' || (r[i] == ',' && kind == bm::K_TEXT))
			{
				std::string part = r.substr (a, i - a); a = i + 1;
				if (!trim (part).empty ()) o += (o.empty () ? "" : ", ") + value_sql (x, part, kind);
			}
		return e + " IN (" + o + ")";
	}
	static const char *OPS2[] = { "<=", ">=", "<>", "=", "<", ">" };
	for (const char *op : OPS2)
		if (!c.compare (0, strlen (op), op)) return e + " " + op + " " + value_sql (x, c.substr (strlen (op)), kind);
	return e + " = " + value_sql (x, c, kind);
}

// The query's tables read; then its SQL.
static bool load_tables (Ctx &x, const std::vector<std::string> &names)
{
	for (const std::string &n : names)
	{
		bool have = false;
		for (const bm::Table &t : x.tables) if (t.name == n) have = true;
		if (have) continue;
		bm::Table t;
		if (!x.db->read_table (n, t))
		{
			// a view: its columns, untyped
			db_stmt *s;
			if (db_prepare (x.db->c, ("SELECT * FROM " + bm::qi (n) + " LIMIT 0").c_str (), &s) != DB_OK) { x.b->error = "La table ou la vue \xC2\xAB " + n + " \xC2\xBB n'existe pas."; return false; }
			t.name = n;
			for (int i = 0; i < db_cols (s); i++) { bm::Field f; f.name = db_col_name (s, i); f.kind = bm::K_TEXT; t.fields.push_back (f); }
			db_finalize (s);
		}
		x.tables.push_back (t);
	}
	return true;
}
static std::string from_sql (const Query &q, Built &b)
{
	if (q.tables.empty ()) { b.error = "Ajoutez une table \xC3\xA0 la requ\xC3\xAAte."; return ""; }
	std::vector<std::string> in = { q.tables[0].name };
	std::string o = bm::qi (q.tables[0].name);
	std::vector<bool> used (q.joins.size (), false);
	auto has = [&in] (const std::string &t) { for (auto &x : in) if (x == t) return true; return false; };
	for (bool more = true; more;)
	{
		more = false;
		for (size_t i = 0; i < q.joins.size (); i++)
		{
			if (used[i]) continue;
			const QJoin &j = q.joins[i];
			std::string other; bool flip = false;
			if (has (j.lt) && !has (j.rt)) other = j.rt;
			else if (has (j.rt) && !has (j.lt)) { other = j.lt; flip = true; }
			else if (has (j.lt) && has (j.rt))				// (a second link between two tables already in: AND)
			{
				o += " AND " + bm::qi (j.lt) + "." + bm::qi (j.lf) + " = " + bm::qi (j.rt) + "." + bm::qi (j.rf);
				used[i] = true; continue;
			}
			else continue;
			int type = j.type;
			if (flip && type != J_INNER) type = type == J_LEFT ? J_RIGHT : J_LEFT;
			o += type == J_LEFT ? " LEFT JOIN " : type == J_RIGHT ? " RIGHT JOIN " : " JOIN ";
			o += bm::qi (other) + " ON " + bm::qi (j.lt) + "." + bm::qi (j.lf) + " = " + bm::qi (j.rt) + "." + bm::qi (j.rf);
			in.push_back (other); used[i] = true; more = true;
		}
	}
	for (const QTable &t : q.tables) if (!has (t.name)) { o += ", " + bm::qi (t.name); in.push_back (t.name); }	// (no link: every pair)
	return o;
}
// « Total : [Quantité]*[Prix] » -> alias « Total », expression ; « Nom » -> the field
static void col_parts (const QCol &c, std::string &alias, std::string &expr)
{
	size_t colon = c.field.find (':');
	if (colon != std::string::npos && c.field.find ('[') != std::string::npos && colon < c.field.find ('['))
	{ alias = trim (c.field.substr (0, colon)); expr = trim (c.field.substr (colon + 1)); }
	else { alias.clear (); expr.clear (); }
}
static Built build (bm::Db &db, const Query &q)
{
	Built b;
	Ctx x { &db, {}, &b };
	if (q.mode == M_SQL)
	{
		b.sql = q.sql;
		while (!b.sql.empty () && (b.sql.back () == ';' || b.sql.back () == ' ' || b.sql.back () == '\n')) b.sql.pop_back ();
		db_stmt *s;
		if (db_prepare (db.c, b.sql.c_str (), &s) != DB_OK) { b.error = db_error (db.c); return b; }
		for (int i = 1; i <= db_bind_count (s); i++) { const char *n = db_bind_name (s, i); b.params.push_back (n ? std::string (n + 1) : "?" + std::to_string (i)); b.pkinds.push_back (bm::K_TEXT); }
		// (a column taken straight from a table: its field's kind — a box for Oui/Non, euros...)
		std::map<std::string, bm::Table> seen;
		for (int i = 0; i < db_cols (s); i++)
		{
			b.names.push_back (db_col_name (s, i));
			const char *t = 0, *c = 0;
			int k = -1;
			if (db_col_origin (s, i, &t, &c) && c)
			{
				if (!seen.count (t)) db.read_table (t, seen[t]);
				for (const bm::Field &f : seen[t].fields) if (f.name == c) k = f.kind;
			}
			b.kinds.push_back (k);
		}
		db_finalize (s);
		return b;
	}
	if (q.mode == M_SIMPLE)
	{
		if (q.stable.empty ()) { b.error = "Choisissez la table de la requ\xC3\xAAte."; return b; }
		if (!load_tables (x, { q.stable })) return b;
		std::string w;
		for (const QCond &c : q.conds)
		{
			const bm::Field *f = x.field (q.stable, c.field);
			if (!f) continue;
			std::string e = bm::qi (c.field), v = c.param ? "?" + std::to_string (x.param (c.value, f->kind)) : value_sql (x, c.value, f->kind), cond;
			switch (c.op)
			{
			case O_EQ: cond = e + " = " + v; break;
			case O_NE: cond = e + " <> " + v; break;
			case O_GT: cond = e + " > " + v; break;
			case O_LT: cond = e + " < " + v; break;
			case O_GE: cond = e + " >= " + v; break;
			case O_LE: cond = e + " <= " + v; break;
			case O_CONTAINS: cond = e + " LIKE '%' || " + v + " || '%'"; break;
			case O_BEGINS: cond = e + " LIKE " + v + " || '%'"; break;
			case O_EMPTY: cond = "(" + e + " IS NULL OR " + e + " = '')"; break;
			default: cond = "(" + e + " IS NOT NULL AND " + e + " <> '')"; break;
			}
			// a parameter left empty filters nothing (« facultatif »)
			if (c.param) cond = "(" + v + " IS NULL OR " + v + " = '' OR " + cond + ")";
			w += w.empty () ? cond : (c.conj ? " OR " : " AND ") + cond;
		}
		b.sql = "SELECT * FROM " + bm::qi (q.stable) + (w.empty () ? "" : " WHERE " + w);
		std::string ord;
		for (const QSort &s : q.sorts) if (x.field (q.stable, s.field)) ord += (ord.empty () ? "" : ", ") + bm::qi (s.field) + (s.desc ? " DESC" : "");
		if (!ord.empty ()) b.sql += " ORDER BY " + ord;
		for (const bm::Field &f : x.tables[0].fields) { b.names.push_back (f.name); b.kinds.push_back (f.kind); }
		return b;
	}
	// the grid of Access
	std::vector<std::string> names;
	for (const QTable &t : q.tables) names.push_back (t.name);
	if (!load_tables (x, names)) return b;
	if (q.kind != Q_SELECT && q.tables.size () != 1) { b.error = "Une requ\xC3\xAAte de mise \xC3\xA0 jour ou de suppression porte sur une seule table."; return b; }
	std::string from = from_sql (q, b);
	if (!b.error.empty ()) return b;
	std::string sel, w1, w2, hav1, hav2, grp, ord, set;
	bool multi = q.tables.size () > 1;
	for (const QCol &c : q.cols)
	{
		if (c.field.empty ()) continue;
		std::string alias, ex, e; int kind = bm::K_TEXT;
		col_parts (c, alias, ex);
		if (!ex.empty ()) e = expr_sql (x, ex), kind = bm::K_REAL;
		else if (c.field == "*") e = c.table.empty () ? "*" : bm::qi (c.table) + ".*";
		else
		{
			std::string t = c.table.empty () ? x.table_of (c.field) : c.table;
			const bm::Field *f = x.field (t, c.field);
			if (!f) { b.error = "Le champ \xC2\xAB " + c.field + " \xC2\xBB n'existe pas" + (t.empty () ? std::string (".") : " dans " + t + "."); return b; }
			e = multi ? bm::qi (t) + "." + bm::qi (c.field) : bm::qi (c.field);
			kind = f->kind;
			alias = c.field;
		}
		bool agg = q.totals && c.total != T_GROUP && c.total != T_WHERE;
		std::string out = agg ? std::string (AGG[c.total]) + "(" + e + ")" : e;
		if (agg && c.total == T_COUNT) kind = bm::K_INT;
		if (agg && c.total == T_AVG && kind != bm::K_MONEY) kind = bm::K_REAL;
		if (c.show && !(q.totals && c.total == T_WHERE) && q.kind == Q_SELECT)
		{
			sel += (sel.empty () ? "" : ", ") + out + (alias.empty () || c.field == "*" ? std::string () : " AS " + bm::qi (agg && alias == c.field ? std::string (TOTALS[c.total]) + " de " + alias : alias));
			if (c.field == "*") { for (const bm::Table &t : x.tables) if (c.table.empty () || t.name == c.table) for (const bm::Field &f : t.fields) { b.names.push_back (f.name); b.kinds.push_back (f.kind); } }
			else { b.names.push_back (agg && alias == c.field ? std::string (TOTALS[c.total]) + " de " + alias : alias); b.kinds.push_back (kind); }
		}
		if (c.field == "*") continue;
		std::string k1 = crit_sql (x, agg ? out : e, kind, c.crit), k2 = crit_sql (x, agg ? out : e, kind, c.orc);
		if (agg) { if (!k1.empty ()) hav1 += (hav1.empty () ? "" : " AND ") + k1; if (!k2.empty ()) hav2 += (hav2.empty () ? "" : " AND ") + k2; }
		else { if (!k1.empty ()) w1 += (w1.empty () ? "" : " AND ") + k1; if (!k2.empty ()) w2 += (w2.empty () ? "" : " AND ") + k2; }
		if (q.totals && c.total == T_GROUP) grp += (grp.empty () ? "" : ", ") + e;
		if (c.sort) ord += (ord.empty () ? "" : ", ") + (agg ? out : e) + (c.sort == 2 ? " DESC" : "");
		if (q.kind == Q_UPDATE && !trim (c.update).empty ()) set += (set.empty () ? "" : ", ") + bm::qi (c.field) + " = " + value_sql (x, c.update, kind);
	}
	std::string where = w1.empty () && w2.empty () ? "" : w2.empty () ? w1 : w1.empty () ? w2 : "(" + w1 + ") OR (" + w2 + ")";
	std::string having = hav1.empty () && hav2.empty () ? "" : hav2.empty () ? hav1 : hav1.empty () ? hav2 : "(" + hav1 + ") OR (" + hav2 + ")";
	std::string wsql = where.empty () ? "" : " WHERE " + where;
	if (q.kind == Q_UPDATE)
	{
		if (set.empty ()) { b.error = "Remplissez la ligne \xC2\xAB Mise \xC3\xA0 jour \xC2\xBB d'au moins un champ."; return b; }
		b.sql = "UPDATE " + from + " SET " + set + wsql;
		b.count = "SELECT count(*) FROM " + from + wsql;
		return b;
	}
	if (q.kind == Q_DELETE)
	{
		b.sql = "DELETE FROM " + from + wsql;
		b.count = "SELECT count(*) FROM " + from + wsql;
		return b;
	}
	if (sel.empty ()) { b.error = "Ajoutez au moins un champ affich\xC3\xA9 \xC3\xA0 la grille."; return b; }
	b.sql = "SELECT " + sel + " FROM " + from + wsql;
	if (q.totals && !grp.empty ()) b.sql += " GROUP BY " + grp;
	if (!having.empty ()) b.sql += " HAVING " + having;
	if (!ord.empty ()) b.sql += " ORDER BY " + ord;
	return b;
}
// A parameter's value as typed -> bound (dates jj/mm/aaaa, money in euros, oui/non); empty: NULL
static bool bind_param (db_stmt *s, int i, int kind, const std::string &v, std::string &err)
{
	return bm::bind_typed (s, i, kind == bm::K_AUTO || kind == bm::K_LINK ? bm::K_INT : kind, v, err);
}

} // namespace bq
#endif
