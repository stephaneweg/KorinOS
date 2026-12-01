//
// model.h -- Base's model (docs/DESIGN-BASE-DE-DONNEES.md, docs/etude/BASE-DE-DONNEES.md §4): a base is an ordinary
// SQLite file opened by DBKit (src/lib/dbkit); what SQLite cannot keep (a field's kind as the designer shows it, its
// validation message, its caption) goes in Base's own tables, korin_meta and korin_fields, hidden in the app.
// A table as the designer edits it (struct Table), read from the file and written back: CREATE TABLE for a new one,
// ALTER TABLE ADD COLUMN when only nullable fields were added at the end, otherwise the 12-step rebuild of SQLite
// ("Making Other Kinds Of Table Schema Changes": §4.4 of the study).
//
#ifndef _base_model_h
#define _base_model_h

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include <dbkit.h>

namespace bm {

// ---- the kinds of fields (study §4.3) ------------------------------------------------------------------------------
enum Kind { K_AUTO, K_TEXT, K_MEMO, K_INT, K_REAL, K_MONEY, K_DATE, K_DATETIME, K_BOOL, K_LINK, K_BLOB, NKINDS };
struct KindInfo { const char *key, *label, *sql; };
static const KindInfo KINDS[NKINDS] = {
	{ "auto", "Num\xC3\xA9roAuto", "INTEGER" },
	{ "text", "Texte court", "TEXT" },
	{ "memo", "Texte long", "TEXT" },
	{ "int", "Nombre entier", "INTEGER" },
	{ "real", "Nombre d\xC3\xA9" "cimal", "REAL" },
	{ "money", "Mon\xC3\xA9taire", "INTEGER" },
	{ "date", "Date", "TEXT" },
	{ "datetime", "Date et heure", "TEXT" },
	{ "bool", "Oui/Non", "INTEGER" },
	{ "link", "Lien vers une table", "INTEGER" },
	{ "blob", "Pi\xC3\xA8" "ce jointe", "BLOB" },
};
static int kind_of_key (const std::string &k) { for (int i = 0; i < NKINDS; i++) if (k == KINDS[i].key) return i; return -1; }
// A column with no korin_fields line (a base made elsewhere): its kind guessed from its declared type.
static int kind_of_decl (const std::string &decl, bool pk)
{
	std::string d;
	for (char c : decl) d += (char) toupper ((unsigned char) c);
	if (pk && d.find ("INT") != std::string::npos) return K_AUTO;
	if (d.find ("INT") != std::string::npos) return K_INT;
	if (d.find ("CHAR") != std::string::npos || d.find ("CLOB") != std::string::npos || d.find ("TEXT") != std::string::npos) return K_TEXT;
	if (d.find ("BLOB") != std::string::npos || d.empty ()) return d.empty () ? K_TEXT : K_BLOB;
	if (d.find ("REAL") != std::string::npos || d.find ("FLOA") != std::string::npos || d.find ("DOUB") != std::string::npos) return K_REAL;
	if (d.find ("DATE") != std::string::npos || d.find ("TIME") != std::string::npos) return K_DATE;
	if (d.find ("BOOL") != std::string::npos) return K_BOOL;
	return K_REAL;			// (NUMERIC, DECIMAL)
}

static const char *ON_DELETE[3] = { "RESTRICT", "CASCADE", "SET NULL" };

struct Field
{
	std::string name, orig;		// orig: its name in the file ("" : a new field)
	int kind = K_TEXT;
	bool required = false;
	int size = 0;			// text: maximum length (0: none)
	std::string dflt;		// the default value, as SQL (a number, 'text')
	std::string check;		// "Valide si", as SQL with the field's name ("total >= 0")
	std::string msg;		// the message shown when the check refuses a value
	std::string caption;
	std::string fkTable;		// K_LINK: the table it points to (its key)
	int onDelete = 0;		// K_LINK: ON_DELETE[]
	std::vector<std::pair<std::string, std::string>> choices;	// a text's choice list: (the value kept, the text shown)
	int index = 0;			// 0 none, 1 indexed, 2 indexed without duplicates (an index « ix_<table>_<field> »)
};

struct Table
{
	std::string name, orig;		// orig: "" for a new table
	std::vector<Field> fields;
	bool strict = true;
	int key () const { for (size_t i = 0; i < fields.size (); i++) if (fields[i].kind == K_AUTO) return (int) i; return -1; }
};

// A relation seen from a table (the designer's boxes): a parent it points to, or a child that points to it.
struct Rel { std::string table, field; bool parent; int onDelete; };

// ---- SQL helpers ----------------------------------------------------------------------------------------------------
static std::string qi (const std::string &s) { std::string o = "\""; for (char c : s) { if (c == '"') o += '"'; o += c; } return o + "\""; }
static std::string qt (const std::string &s) { std::string o = "'"; for (char c : s) { if (c == '\'') o += '\''; o += c; } return o + "'"; }
static std::string str_of (db_stmt *s, int i) { const char *t = db_col_text (s, i); return t ? std::string (t) : std::string (); }

struct Db
{
	db_conn *c = 0;
	std::string path, error;
	bool open (const std::string &p, bool create)
	{
		close ();
		int r = db_open (p.c_str (), create ? DB_OPEN_CREATE : 0, &c);
		if (r != DB_OK) { error = db_error (c); db_close (c); c = 0; return false; }
		path = p;
		return true;
	}
	void close () { if (c) db_close (c); c = 0; path.clear (); }
	bool exec (const std::string &sql) { if (db_exec (c, sql.c_str ()) == DB_OK) return true; error = db_error (c); return false; }
	// Base's own tables, made the first time Base writes a definition in a file (study, question 3: asked first by the app)
	bool has_meta ()
	{
		db_stmt *s; bool ok = false;
		if (db_prepare (c, "SELECT 1 FROM sqlite_schema WHERE name = 'korin_fields'", &s) == DB_OK) { ok = db_step (s) == DB_ROW; db_finalize (s); }
		return ok;
	}
	bool ensure_meta ()
	{
		// (korin_objects: the queries, later the forms and reports, their definition in JSON: study §4.2)
		static const char OBJ[] = "CREATE TABLE IF NOT EXISTS korin_objects (id INTEGER PRIMARY KEY, kind TEXT NOT NULL, name TEXT NOT NULL, "
					  "def TEXT NOT NULL, created TEXT, modified TEXT, UNIQUE (kind, name)) STRICT;";
		if (has_meta ()) return exec (OBJ);
		return exec (std::string ("CREATE TABLE IF NOT EXISTS korin_meta (key TEXT PRIMARY KEY, value TEXT) STRICT;"
			     "INSERT OR IGNORE INTO korin_meta VALUES ('format', '1'), ('app', 'Base');"
			     "CREATE TABLE IF NOT EXISTS korin_fields (tbl TEXT, col TEXT, kind TEXT, props TEXT, PRIMARY KEY (tbl, col)) STRICT;") + OBJ);
	}
	// Base's objects of a kind (« query »…), by name
	std::vector<std::string> named_objects (const char *kind)
	{
		std::vector<std::string> v;
		db_stmt *s;
		if (db_prepare (c, "SELECT name FROM korin_objects WHERE kind = ?1 ORDER BY name", &s) != DB_OK) return v;
		db_bind_text (s, 1, kind, -1);
		while (db_step (s) == DB_ROW) v.push_back (str_of (s, 0));
		db_finalize (s);
		return v;
	}
	std::string object_def (const char *kind, const std::string &name)
	{
		std::string d;
		db_stmt *s;
		if (db_prepare (c, "SELECT def FROM korin_objects WHERE kind = ?1 AND name = ?2", &s) != DB_OK) return d;
		db_bind_text (s, 1, kind, -1); db_bind_text (s, 2, name.c_str (), -1);
		if (db_step (s) == DB_ROW) d = str_of (s, 0);
		db_finalize (s);
		return d;
	}
	bool save_object (const char *kind, const std::string &name, const std::string &def, const std::string &was)
	{
		if (!ensure_meta ()) return false;
		db_stmt *s;
		const char *sql = was.empty () || was == name
			? "INSERT INTO korin_objects (kind, name, def, created, modified) VALUES (?1, ?2, ?3, datetime('now'), datetime('now')) "
			  "ON CONFLICT (kind, name) DO UPDATE SET def = excluded.def, modified = excluded.modified"
			: "UPDATE korin_objects SET name = ?2, def = ?3, modified = datetime('now') WHERE kind = ?1 AND name = ?4";
		if (db_prepare (c, sql, &s) != DB_OK) { error = db_error (c); return false; }
		db_bind_text (s, 1, kind, -1); db_bind_text (s, 2, name.c_str (), -1); db_bind_text (s, 3, def.c_str (), -1);
		if (!(was.empty () || was == name)) db_bind_text (s, 4, was.c_str (), -1);
		int r = db_step (s);
		if (r != DB_DONE) error = db_error (c);
		db_finalize (s);
		return r == DB_DONE;
	}
	bool drop_object (const char *kind, const std::string &name)
	{
		db_stmt *s;
		if (db_prepare (c, "DELETE FROM korin_objects WHERE kind = ?1 AND name = ?2", &s) != DB_OK) return false;
		db_bind_text (s, 1, kind, -1); db_bind_text (s, 2, name.c_str (), -1);
		int r = db_step (s);
		db_finalize (s);
		return r == DB_DONE;
	}
	std::vector<std::pair<std::string, std::string>> objects ()		// (name, "table" / "view")
	{
		std::vector<std::pair<std::string, std::string>> v;
		db_stmt *s;
		if (db_tables (c, &s) != DB_OK) return v;
		while (db_step (s) == DB_ROW) v.push_back ({ str_of (s, 0), str_of (s, 1) });
		db_finalize (s);
		return v;
	}
	long long count (const std::string &table)
	{
		db_stmt *s; long long n = -1;
		if (db_prepare (c, ("SELECT count(*) FROM " + qi (table)).c_str (), &s) == DB_OK) { if (db_step (s) == DB_ROW) n = db_col_int (s, 0); db_finalize (s); }
		return n;
	}
	// the korin_fields properties of a column: "key=value" lines (props), its kind
	void meta_of (const std::string &t, const std::string &col, Field &f)
	{
		if (!has_meta ()) return;
		db_stmt *s;
		if (db_prepare (c, "SELECT kind, props FROM korin_fields WHERE tbl = ?1 AND col = ?2", &s) != DB_OK) return;
		db_bind_text (s, 1, t.c_str (), -1); db_bind_text (s, 2, col.c_str (), -1);
		if (db_step (s) == DB_ROW)
		{
			int k = kind_of_key (str_of (s, 0));
			if (k >= 0 && !(k == K_LINK && f.fkTable.empty ())) f.kind = k;
			std::string p = str_of (s, 1);
			for (size_t a = 0; a < p.size ();)
			{
				size_t e = p.find ('\n', a); if (e == std::string::npos) e = p.size ();
				std::string line = p.substr (a, e - a); a = e + 1;
				size_t eq = line.find ('=');
				if (eq == std::string::npos) continue;
				std::string k2 = line.substr (0, eq), v = line.substr (eq + 1);
				if (k2 == "msg") f.msg = v; else if (k2 == "caption") f.caption = v;
				else if (k2 == "choice")				// « choice=valeur<TAB>texte » : the text shown for a value
				{
					size_t tb = v.find ('\t');
					std::string val = v.substr (0, tb), lab = tb == std::string::npos ? val : v.substr (tb + 1);
					for (auto &ch : f.choices) if (ch.first == val) ch.second = lab;
				}
			}
		}
		db_finalize (s);
	}
	bool read_table (const std::string &name, Table &t)
	{
		t = Table (); t.name = t.orig = name;
		db_stmt *s;
		std::string sql;
		if (db_prepare (c, "SELECT sql FROM sqlite_schema WHERE type = 'table' AND name = ?1", &s) == DB_OK)
		{
			db_bind_text (s, 1, name.c_str (), -1);
			if (db_step (s) == DB_ROW) sql = str_of (s, 0);
			db_finalize (s);
		}
		if (sql.empty ()) return false;
		std::string up; for (char ch : sql) up += (char) toupper ((unsigned char) ch);
		t.strict = up.find (") STRICT") != std::string::npos || up.find (")STRICT") != std::string::npos;
		if (db_columns (c, name.c_str (), &s) != DB_OK) return false;
		while (db_step (s) == DB_ROW)
		{
			Field f;
			f.name = f.orig = str_of (s, 0);
			std::string decl = str_of (s, 1);
			f.required = db_col_int (s, 2) != 0;
			f.dflt = str_of (s, 3);
			bool pk = db_col_int (s, 4) != 0;
			f.kind = kind_of_decl (decl, pk);
			if (f.kind == K_AUTO) f.required = false;
			t.fields.push_back (f);
		}
		db_finalize (s);
		if (db_foreign_keys (c, name.c_str (), &s) == DB_OK)
		{
			while (db_step (s) == DB_ROW)
			{
				std::string col = str_of (s, 0), ref = str_of (s, 1), od = str_of (s, 4);
				for (Field &f : t.fields) if (f.name == col)
				{
					f.kind = K_LINK; f.fkTable = ref;
					f.onDelete = od == "CASCADE" ? 1 : od == "SET NULL" ? 2 : 0;
				}
			}
			db_finalize (s);
		}
		// CHECK constraints named ck_<column> (Base writes them so): their text from the CREATE statement
		for (Field &f : t.fields)
		{
			std::string tag = "CONSTRAINT " + qi ("ck_" + f.name) + " CHECK (";
			size_t p = sql.find (tag);
			if (p == std::string::npos) continue;
			p += tag.size ();
			int depth = 1; size_t e = p;
			while (e < sql.size () && depth) { if (sql[e] == '(') depth++; else if (sql[e] == ')') depth--; if (depth) e++; }
			// the parts Base wrote, « (a) AND (b) … » (column_sql): the length of a short text, yes/no, the date,
			// the choice list are its own; what is left is the field's « Valide si »
			std::vector<std::string> rest;
			for (std::string part : check_parts (sql.substr (p, e - p)))
			{
				std::string lenTag = "length(" + qi (f.name) + ") <= ", inTag = qi (f.name) + " IN (";
				if (part.compare (0, lenTag.size (), lenTag) == 0) f.size = atoi (part.c_str () + lenTag.size ());
				else if (part == qi (f.name) + " IN (0, 1)") f.kind = K_BOOL;
				else if (part == qi (f.name) + " IS date(" + qi (f.name) + ")") f.kind = K_DATE;
				else if (part == qi (f.name) + " IS datetime(" + qi (f.name) + ")") f.kind = K_DATETIME;
				else if (part.compare (0, inTag.size (), inTag) == 0 && part.back () == ')' && part[inTag.size ()] == '\'')
				{
					for (size_t a = inTag.size (); a < part.size ();)		// 'a', 'b''c' …
					{
						if (part[a] != '\'') { a++; continue; }
						std::string v; a++;
						while (a < part.size ()) { if (part[a] == '\'') { if (a + 1 < part.size () && part[a + 1] == '\'') { v += '\''; a += 2; continue; } break; } v += part[a++]; }
						a++;
						f.choices.push_back ({ v, v });
					}
				}
				else rest.push_back (part);
			}
			for (size_t k = 0; k < rest.size (); k++) f.check += (k ? " AND " : "") + rest[k];
		}
		for (Field &f : t.fields) meta_of (name, f.orig, f);
		// the indexes of one column: « Indexé » (1), without duplicates (2); those made by a UNIQUE clause are not ours
		db_stmt *s2;
		if (db_indexes (c, name.c_str (), &s2) == DB_OK)
		{
			while (db_step (s2) == DB_ROW)
			{
				std::string ix = str_of (s2, 0), cols = str_of (s2, 2);
				if (ix.compare (0, 16, "sqlite_autoindex") == 0 || cols.find (',') != std::string::npos) continue;
				for (Field &f : t.fields) if (f.name == cols) f.index = db_col_int (s2, 1) ? 2 : 1;
			}
			db_finalize (s2);
		}
		return true;
	}
	// « (a) AND (b) AND (c) » -> a, b, c (the top level's AND only); a check written elsewhere: one part
	static std::vector<std::string> check_parts (const std::string &ck)
	{
		std::vector<std::string> v;
		int depth = 0; size_t start = 0;
		bool q = false;
		for (size_t i = 0; i <= ck.size (); i++)
		{
			if (i < ck.size ())
			{
				char ch = ck[i];
				if (ch == '\'') q = !q;
				if (q) continue;
				if (ch == '(') depth++; else if (ch == ')') depth--;
				if (!(depth == 0 && ck.compare (i, 5, " AND ") == 0)) continue;
			}
			std::string part = ck.substr (start, i - start);
			while (!part.empty () && part[0] == ' ') part.erase (0, 1);
			// « (x) »: its outer parentheses off, if they wrap all of it
			if (part.size () >= 2 && part[0] == '(' && part.back () == ')')
			{
				int d = 0; bool all = true;
				for (size_t k = 0; k + 1 < part.size (); k++) { if (part[k] == '(') d++; else if (part[k] == ')') d--; if (d == 0) { all = false; break; } }
				if (all) part = part.substr (1, part.size () - 2);
			}
			if (!part.empty ()) v.push_back (part);
			start = i + 5;
			i += 4;
		}
		return v;
	}
	// the relations of a table: the tables it points to, those that point to it
	std::vector<Rel> relations (const std::string &name)
	{
		std::vector<Rel> v;
		for (auto &o : objects ())
		{
			if (o.second != "table") continue;
			db_stmt *s;
			if (db_foreign_keys (c, o.first.c_str (), &s) != DB_OK) continue;
			while (db_step (s) == DB_ROW)
			{
				std::string col = str_of (s, 0), ref = str_of (s, 1), od = str_of (s, 4);
				int odk = od == "CASCADE" ? 1 : od == "SET NULL" ? 2 : 0;
				if (o.first == name) v.push_back ({ ref, col, true, odk });
				else if (ref == name) v.push_back ({ o.first, col, false, odk });
			}
			db_finalize (s);
		}
		return v;
	}
	// a CHECK refused a value: the message Base keeps for it ("" : none)
	std::string message_for (const std::string &err)
	{
		size_t p = err.find ("ck_");
		if (p == std::string::npos || !has_meta ()) return "";
		std::string col = err.substr (p + 3);
		std::string msg;
		db_stmt *s;
		if (db_prepare (c, "SELECT tbl, props FROM korin_fields WHERE col = ?1", &s) == DB_OK)
		{
			db_bind_text (s, 1, col.c_str (), -1);
			while (db_step (s) == DB_ROW && msg.empty ())
			{
				std::string pr = str_of (s, 1);
				size_t a = pr.find ("msg=");
				if (a != std::string::npos) { size_t e = pr.find ('\n', a); msg = pr.substr (a + 4, e == std::string::npos ? std::string::npos : e - a - 4); }
			}
			db_finalize (s);
		}
		return msg;
	}
};

// ---- writing a table -------------------------------------------------------------------------------------------------
static std::string column_sql (const Table &t, const Field &f)
{
	std::string s = qi (f.name) + " " + KINDS[f.kind].sql;
	if (f.kind == K_AUTO) return s + " PRIMARY KEY";
	if (f.required) s += " NOT NULL";
	if (!f.dflt.empty ()) s += " DEFAULT " + f.dflt;
	std::string ck;				// (each part in parentheses: read_table finds them again, check_parts)
	auto add = [&ck] (const std::string &x) { ck += (ck.empty () ? "(" : " AND (") + x + ")"; };
	if (f.kind == K_TEXT && f.size > 0) add ("length(" + qi (f.name) + ") <= " + std::to_string (f.size));
	if (f.kind == K_BOOL) add (qi (f.name) + " IN (0, 1)");
	if (f.kind == K_DATE) add (qi (f.name) + " IS date(" + qi (f.name) + ")");
	if (f.kind == K_DATETIME) add (qi (f.name) + " IS datetime(" + qi (f.name) + ")");
	if ((f.kind == K_TEXT || f.kind == K_MEMO) && !f.choices.empty ())
	{
		std::string in;
		for (size_t i = 0; i < f.choices.size (); i++) in += (i ? ", " : "") + qt (f.choices[i].first);
		add (qi (f.name) + " IN (" + in + ")");
	}
	if (!f.check.empty ()) add (f.check);
	if (!ck.empty ()) s += " CONSTRAINT " + qi ("ck_" + f.name) + " CHECK (" + ck + ")";
	if (f.kind == K_LINK && !f.fkTable.empty ()) s += " REFERENCES " + qi (f.fkTable) + " ON DELETE " + ON_DELETE[f.onDelete];
	(void) t;
	return s;
}
static std::string create_sql (const Table &t, const std::string &as)
{
	std::string s = "CREATE TABLE " + qi (as) + " (";
	for (size_t i = 0; i < t.fields.size (); i++) s += (i ? ", " : "") + column_sql (t, t.fields[i]);
	return s + (t.strict ? ") STRICT" : ")");
}
static std::string props_of (const Field &f)
{
	std::string p;
	if (!f.msg.empty ()) p += "msg=" + f.msg + "\n";
	if (!f.caption.empty ()) p += "caption=" + f.caption + "\n";
	for (auto &ch : f.choices) if (ch.second != ch.first) p += "choice=" + ch.first + "\t" + ch.second + "\n";
	return p;
}

// What saving the design will do, said before doing it.
struct Plan { bool create = false, rebuild = false; long long rows = 0; std::string sql; };
static Plan plan_of (Db &db, const Table &now)
{
	Plan p;
	if (now.orig.empty ()) { p.create = true; p.sql = create_sql (now, now.name); return p; }
	Table was;
	if (!db.read_table (now.orig, was)) { p.create = true; p.sql = create_sql (now, now.name); return p; }
	p.rows = db.count (now.orig);
	// only new nullable fields at the end, the others untouched: ALTER TABLE ADD COLUMN
	bool same = now.name == now.orig && now.fields.size () >= was.fields.size () && now.strict == was.strict;
	for (size_t i = 0; same && i < was.fields.size (); i++)
	{
		const Field &a = was.fields[i], &b = now.fields[i];
		same = b.orig == a.name && b.name == a.name && column_sql (now, b) == column_sql (was, a);	// (a message, a caption, an index: no rebuild)
	}
	for (size_t i = was.fields.size (); same && i < now.fields.size (); i++)
	{
		const Field &b = now.fields[i];
		same = b.orig.empty () && b.kind != K_AUTO && (!b.required || !b.dflt.empty ());
	}
	if (same)
	{
		for (size_t i = was.fields.size (); i < now.fields.size (); i++) p.sql += "ALTER TABLE " + qi (now.orig) + " ADD COLUMN " + column_sql (now, now.fields[i]) + ";";
		return p;
	}
	p.rebuild = true;
	std::string tmp = "korin_new_" + now.name, cols, from;
	for (const Field &f : now.fields)
		if (!f.orig.empty ())
		{
			cols += (cols.empty () ? "" : ", ") + qi (f.name);
			std::string src = qi (f.orig);
			if (f.kind == K_INT || f.kind == K_MONEY || f.kind == K_BOOL || f.kind == K_LINK) src = "CAST(" + src + " AS INTEGER)";
			else if (f.kind == K_REAL) src = "CAST(" + src + " AS REAL)";
			else if (f.kind == K_TEXT || f.kind == K_MEMO || f.kind == K_DATE || f.kind == K_DATETIME) src = "CAST(" + src + " AS TEXT)";
			from += (from.empty () ? "" : ", ") + src;
		}
	p.sql = create_sql (now, tmp) + ";";
	if (!cols.empty ()) p.sql += "INSERT INTO " + qi (tmp) + " (" + cols + ") SELECT " + from + " FROM " + qi (now.orig) + ";";
	p.sql += "DROP TABLE " + qi (now.orig) + ";ALTER TABLE " + qi (tmp) + " RENAME TO " + qi (now.name) + ";";
	return p;
}
// The fields' indexes as the designer wants them (Indexé : non, oui, sans doublons): Base's own, « ix_<table>_<field> »,
// made or dropped; an index of one column made elsewhere counts as there. -> "" or the reason (a duplicate value).
static std::string sync_indexes (Db &db, const Table &t)
{
	Table now;
	if (!db.read_table (t.name, now)) return "";
	for (const Field &f : t.fields)
	{
		int have = 0;
		for (const Field &g : now.fields) if (g.name == f.name) have = g.index;
		if (have == f.index) continue;
		std::string ix = qi ("ix_" + t.name + "_" + f.name);
		db.exec ("DROP INDEX IF EXISTS " + ix);
		if (f.index && !db.exec (std::string ("CREATE ") + (f.index == 2 ? "UNIQUE " : "") + "INDEX " + ix + " ON " + qi (t.name) + " (" + qi (f.name) + ")"))
			return f.index == 2 ? "Le champ " + f.name + " a des valeurs en double : il ne peut pas \xC3\xAAtre sans doublons." : db.error;
	}
	return "";
}
// -> "" when done, else the reason (nothing changed then)
static std::string apply (Db &db, const Table &t)
{
	if (!db.ensure_meta ()) return db.error;
	Plan p = plan_of (db, t);
	std::vector<std::string> indexes;			// (a rebuilt table's indexes: made again)
	if (p.rebuild)
	{
		db_stmt *s;
		if (db_prepare (db.c, "SELECT sql FROM sqlite_schema WHERE type = 'index' AND tbl_name = ?1 AND sql IS NOT NULL", &s) == DB_OK)
		{
			db_bind_text (s, 1, t.orig.c_str (), -1);
			while (db_step (s) == DB_ROW) indexes.push_back (str_of (s, 0));
			db_finalize (s);
		}
		db.exec ("PRAGMA foreign_keys = OFF");
	}
	std::string err;
	if (!db.exec ("BEGIN IMMEDIATE")) return db.error;
	if (!db.exec (p.sql)) err = db.error;
	if (err.empty () && p.rebuild)
	{
		for (const std::string &ix : indexes) db.exec (ix);	// (an index on a removed field: refused, left out)
		db_stmt *s;
		if (db_prepare (db.c, "PRAGMA foreign_key_check", &s) == DB_OK)
		{
			if (db_step (s) == DB_ROW) err = "Des lignes pointent vers des enregistrements qui n'existent pas (table " + str_of (s, 0) + ").";
			db_finalize (s);
		}
	}
	if (err.empty ())
	{
		db.exec ("DELETE FROM korin_fields WHERE tbl = " + qt (t.orig.empty () ? t.name : t.orig));
		for (const Field &f : t.fields)
			if (!db.exec ("INSERT INTO korin_fields VALUES (" + qt (t.name) + ", " + qt (f.name) + ", " + qt (KINDS[f.kind].key) + ", " + qt (props_of (f)) + ")")) { err = db.error; break; }
	}
	if (err.empty ()) { if (!db.exec ("COMMIT")) err = db.error; }
	else db.exec ("ROLLBACK");
	if (p.rebuild) db.exec ("PRAGMA foreign_keys = ON");
	if (err.empty ()) err = sync_indexes (db, t);
	return err;
}
static std::string drop_table (Db &db, const std::string &name)
{
	if (!db.exec ("DROP TABLE " + qi (name))) return db.error;
	if (db.has_meta ()) db.exec ("DELETE FROM korin_fields WHERE tbl = " + qt (name));
	return "";
}

// ---- values as the datasheet shows them, and back (dates jj/mm/aaaa, money in cents) --------------------------------
static std::string show (int kind, db_stmt *s, int col)
{
	int t = db_col_type (s, col);
	if (t == DB_NULL) return "";
	if (kind == K_MONEY && t == DB_INTEGER)
	{
		long long v = db_col_int (s, col);
		char b[48]; long long a = v < 0 ? -v : v;
		std::string i = std::to_string (a / 100), g;
		for (size_t k = 0; k < i.size (); k++) { if (k && (i.size () - k) % 3 == 0) g += "\xC2\xA0"; g += i[k]; }
		snprintf (b, sizeof b, "%s%s,%02lld \xE2\x82\xAC", v < 0 ? "-" : "", g.c_str (), a % 100);
		return b;
	}
	// (a real: with its comma ; also one of a column of no known kind, a query's expression)
	if ((kind == K_REAL && t != DB_TEXT) || (t == DB_FLOAT && kind != K_MONEY && kind != K_DATE && kind != K_DATETIME)) { char b[48]; snprintf (b, sizeof b, "%.10g", db_col_real (s, col)); std::string r = b; for (char &c : r) if (c == '.') c = ','; return r; }
	if (kind == K_BOOL) return db_col_int (s, col) ? "1" : "0";
	if ((kind == K_DATE || kind == K_DATETIME) && t == DB_TEXT)
	{
		std::string v = str_of (s, col);
		if (v.size () >= 10 && v[4] == '-' && v[7] == '-') return v.substr (8, 2) + "/" + v.substr (5, 2) + "/" + v.substr (0, 4) + (v.size () > 10 ? " " + v.substr (11, 5) : "");
		return v;
	}
	if (t == DB_BLOB) return "(" + std::to_string (db_col_bytes (s, col)) + " octets)";
	return str_of (s, col);
}
// typed text -> bound value (false: not a value of this kind; why in err)
static bool bind_typed (db_stmt *s, int i, int kind, const std::string &v, std::string &err)
{
	if (v.empty ()) { db_bind_null (s, i); return true; }
	std::string w; for (char c : v) if (c != ' ' && c != (char) 0xC2 && c != (char) 0xA0) w += c;
	if (kind == K_INT || kind == K_AUTO || kind == K_LINK)
	{
		char *e; long long x = strtoll (w.c_str (), &e, 10);
		if (*e) { err = "un nombre entier est attendu"; return false; }
		db_bind_int (s, i, x); return true;
	}
	if (kind == K_REAL || kind == K_MONEY)
	{
		std::string n;
		for (size_t k = 0; k < w.size (); k++) { char c = w[k]; if (c == ',') c = '.'; if ((c >= '0' && c <= '9') || c == '.' || c == '-' || c == '+' || c == 'e' || c == 'E') n += c; else if ((unsigned char) c < 0x80) { err = "un nombre est attendu"; return false; } }
		char *e; double x = strtod (n.c_str (), &e);
		if (n.empty () || *e) { err = "un nombre est attendu"; return false; }
		if (kind == K_MONEY) db_bind_int (s, i, (long long) (x * 100 + (x < 0 ? -0.5 : 0.5)));
		else db_bind_real (s, i, x);
		return true;
	}
	if (kind == K_BOOL)
	{
		std::string l; for (char c : w) l += (char) tolower ((unsigned char) c);
		int b = l == "1" || l == "oui" || l == "vrai" || l == "x" || l == "yes" || l == "true" ? 1 : l == "0" || l == "non" || l == "faux" || l == "no" || l == "false" ? 0 : -1;
		if (b < 0) { err = "oui ou non est attendu"; return false; }
		db_bind_int (s, i, b); return true;
	}
	if (kind == K_DATE || kind == K_DATETIME)
	{
		int d = 0, m = 0, y = 0, hh = 0, mm = 0, n = 0;
		std::string iso;
		if (sscanf (v.c_str (), "%d/%d/%d %d:%d%n", &d, &m, &y, &hh, &mm, &n) >= 3 || sscanf (v.c_str (), "%d-%d-%d", &y, &m, &d) == 3)
		{
			if (y < 100) y += 2000;
			if (y > 9999 || m < 1 || m > 12 || d < 1 || d > 31 || hh > 23 || mm > 59) { err = "une date jj/mm/aaaa est attendue"; return false; }
			char b[32];
			if (kind == K_DATE) snprintf (b, sizeof b, "%04d-%02d-%02d", y, m, d);
			else snprintf (b, sizeof b, "%04d-%02d-%02d %02d:%02d:00", y, m, d, hh, mm);
			iso = b;
		}
		if (iso.empty ()) { err = "une date jj/mm/aaaa est attendue"; return false; }
		db_bind_text (s, i, iso.c_str (), -1); return true;
	}
	db_bind_text (s, i, v.c_str (), -1);
	return true;
}

} // namespace bm
#endif
