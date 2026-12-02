//
// web.h -- what a base shows on the web (docs/etude/BASE-DE-DONNEES.md §10 ; design screen j): the table korin_web
// of the base (one line by form or report: exposed or not, to whom, what may be done), written by the app (Publier
// sur le web), read by baseweb at each request. The access check is here, in one place (study §14): can_see (an
// object, a visitor) and mode_allows (a mode, an operation). No UIKit, no webd.
//
//   audience: anyone (any visitor, even not signed in), accounts (any Korin account of the machine), users (the
//             accounts and groups of « principals »: « anne, @compta ») — by default the publisher alone
//   mode:     read, add (a contact form: new records only, nothing else read), edit (add and change), delete (also)
//
#ifndef _base_web_h
#define _base_web_h

#include <strings.h>
#include "model.h"

namespace bu {

enum { AU_ANYONE, AU_ACCOUNTS, AU_USERS };
enum { MD_READ, MD_ADD, MD_EDIT, MD_DELETE };
static const char *AU_KEYS[3] = { "anyone", "accounts", "users" };
static const char *MD_KEYS[4] = { "read", "add", "edit", "delete" };

struct WebPub
{
	bool expose = false;
	int audience = AU_USERS;
	std::string principals;			// AU_USERS: names and @groups, separated by commas or spaces
	int mode = MD_READ;
	bool pdf = true, csv = false;		// (a report)
};

static int key_of (const char *const *keys, int n, const std::string &k, int d) { for (int i = 0; i < n; i++) if (k == keys[i]) return i; return d; }

static bool web_table (bm::Db &db)
{
	return db.exec ("CREATE TABLE IF NOT EXISTS korin_web (kind TEXT NOT NULL, name TEXT NOT NULL, expose INTEGER NOT NULL DEFAULT 0, "
			"audience TEXT NOT NULL DEFAULT 'users', principals TEXT NOT NULL DEFAULT '', mode TEXT NOT NULL DEFAULT 'read', "
			"pdf INTEGER NOT NULL DEFAULT 1, csv INTEGER NOT NULL DEFAULT 0, PRIMARY KEY (kind, name)) STRICT");
}
// an object's settings (none: not exposed ; no table: nothing exposed) ; the name as it is written (case: as Access, none)
static bool web_get (bm::Db &db, const std::string &kind, const std::string &name, WebPub &w)
{
	w = WebPub ();
	db_stmt *s;
	if (db_prepare (db.c, "SELECT expose, audience, principals, mode, pdf, csv FROM korin_web WHERE kind = ?1 AND name = ?2 COLLATE NOCASE", &s) != DB_OK) return false;
	db_bind_text (s, 1, kind.c_str (), -1);
	db_bind_text (s, 2, name.c_str (), -1);
	bool found = db_step (s) == DB_ROW;
	if (found)
	{
		w.expose = db_col_int (s, 0) != 0;
		w.audience = key_of (AU_KEYS, 3, bm::str_of (s, 1), AU_USERS);
		w.principals = bm::str_of (s, 2);
		w.mode = key_of (MD_KEYS, 4, bm::str_of (s, 3), MD_READ);
		w.pdf = db_col_int (s, 4) != 0;
		w.csv = db_col_int (s, 5) != 0;
	}
	db_finalize (s);
	return found;
}
static bool web_set (bm::Db &db, const std::string &kind, const std::string &name, const WebPub &w)
{
	if (!web_table (db)) return false;
	db_stmt *s;
	if (db_prepare (db.c, "INSERT INTO korin_web (kind, name, expose, audience, principals, mode, pdf, csv) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8) "
		       "ON CONFLICT (kind, name) DO UPDATE SET expose = excluded.expose, audience = excluded.audience, principals = excluded.principals, "
		       "mode = excluded.mode, pdf = excluded.pdf, csv = excluded.csv", &s) != DB_OK) { db.error = db_error (db.c); return false; }
	db_bind_text (s, 1, kind.c_str (), -1); db_bind_text (s, 2, name.c_str (), -1);
	db_bind_int (s, 3, w.expose); db_bind_text (s, 4, AU_KEYS[w.audience], -1); db_bind_text (s, 5, w.principals.c_str (), -1);
	db_bind_text (s, 6, MD_KEYS[w.mode], -1); db_bind_int (s, 7, w.pdf); db_bind_int (s, 8, w.csv);
	int r = db_step (s);
	db_finalize (s);
	if (r != DB_DONE) { db.error = db_error (db.c); return false; }
	return true;
}
// (an object renamed or deleted in the app: its line follows, or goes)
static void web_rename (bm::Db &db, const std::string &kind, const std::string &was, const std::string &now)
{
	db_stmt *s;
	if (db_prepare (db.c, now.empty () ? "DELETE FROM korin_web WHERE kind = ?1 AND name = ?2" : "UPDATE korin_web SET name = ?3 WHERE kind = ?1 AND name = ?2", &s) != DB_OK) return;
	db_bind_text (s, 1, kind.c_str (), -1); db_bind_text (s, 2, was.c_str (), -1);
	if (!now.empty ()) db_bind_text (s, 3, now.c_str (), -1);
	db_step (s);
	db_finalize (s);
}

// ---- the check -----------------------------------------------------------------------------------------------------
enum { CS_OK, CS_LOGIN, CS_HIDDEN };
static bool in_list (const std::string &list, const std::string &item)
{
	size_t a = 0;
	while (a < list.size ())
	{
		while (a < list.size () && (list[a] == ' ' || list[a] == ',' || list[a] == ';')) a++;
		size_t e = a;
		while (e < list.size () && list[e] != ' ' && list[e] != ',' && list[e] != ';') e++;
		if (e > a && !strcasecmp (list.substr (a, e - a).c_str (), item.c_str ())) return true;
		a = e;
	}
	return false;
}
// may this visitor (user: "" not signed in ; groups: « admin,compta ») see the object? -> CS_OK ; CS_LOGIN: signing in
// would do ; CS_HIDDEN: a 404 (never a 403: not even its existence is said)
static int can_see (const WebPub &w, const std::string &user, const std::string &groups)
{
	if (!w.expose) return CS_HIDDEN;
	if (w.audience == AU_ANYONE) return CS_OK;
	if (user.empty ()) return CS_LOGIN;
	if (w.audience == AU_ACCOUNTS) return CS_OK;
	if (in_list (w.principals, user)) return CS_OK;
	size_t a = 0;
	while (a < groups.size ())
	{
		size_t e = groups.find (',', a);
		if (e == std::string::npos) e = groups.size ();
		std::string g = groups.substr (a, e - a);
		if (!g.empty () && in_list (w.principals, "@" + g)) return CS_OK;
		a = e + 1;
	}
	return CS_HIDDEN;
}
enum { OP_READ, OP_ADD, OP_EDIT, OP_DELETE };
// add: new records only, nothing else read (OP_READ refused: a contact form shows no one's records)
static bool mode_allows (int mode, int op)
{
	switch (op)
	{
	case OP_READ: return mode != MD_ADD;
	case OP_ADD: return mode >= MD_ADD;
	case OP_EDIT: return mode >= MD_EDIT;
	case OP_DELETE: return mode >= MD_DELETE;
	}
	return false;
}

} // namespace bu
#endif
