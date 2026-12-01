/*
 * dbkit.c -- DBKit (dbkit.h), le pilote SQLite (docs/etude/BASE-DE-DONNEES.md §2). SQLite 3.50.4 (src/extra) est
 * compilé à côté (tools/dbkit/build.sh) avec les réglages de Korin : clés étrangères par défaut, pas de WAL ni de
 * fichiers projetés en mémoire (§3.3), guillemets doubles = noms. Ses verrous sont ceux de POSIX, que libposix
 * passe à vfs (V_LOCK, étape 0).
 *
 * Une connexion et une instruction de DBKit enveloppent celles du pilote : l'appelant ne voit jamais sqlite3.h.
 * Les autres pilotes (SQL Server, MySQL, PostgreSQL) viendront derrière les mêmes fonctions.
 */
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "sqlite3.h"
#include "dbkit.h"

struct db_conn
{
	sqlite3 *h;
	const char *driver;
	char *msg;			/* message de DBKit (avant que le pilote ait une connexion) */
};

struct db_stmt
{
	sqlite3_stmt *h;
	db_conn *c;
};

#define BUSY_MS 5000

static int set_msg (db_conn *c, const char *m)
{
	free (c->msg);
	c->msg = m ? strdup (m) : 0;
	return DB_ERROR;
}

int db_open (const char *path, int flags, db_conn **out)
{
	*out = 0;
	db_conn *c = calloc (1, sizeof *c);
	if (c == 0)
		return DB_NOMEM;
	c->driver = "sqlite";
	*out = c;
	if (path == 0 || *path == 0)
		return set_msg (c, "no file name");
	int f = (flags & DB_OPEN_READONLY) ? SQLITE_OPEN_READONLY
		: SQLITE_OPEN_READWRITE | ((flags & DB_OPEN_CREATE) ? SQLITE_OPEN_CREATE : 0);
	f |= SQLITE_OPEN_NOMUTEX;	/* (une connexion sert un thread à la fois : dbkit.h) */
	int r = sqlite3_open_v2 (path, &c->h, f, 0);
	if (r != SQLITE_OK)
		return r;
	sqlite3_extended_result_codes (c->h, 1);
	sqlite3_busy_timeout (c->h, BUSY_MS);
	/* (déjà par défaut à la compilation ; redit pour une base ouverte par un SQLite d'ailleurs, à la même place) */
	sqlite3_exec (c->h, "PRAGMA foreign_keys = ON", 0, 0, 0);
	if (!(flags & DB_OPEN_READONLY))
		sqlite3_exec (c->h, "PRAGMA journal_mode = DELETE", 0, 0, 0);	/* (une base WAL d'ailleurs : rendue en journal) */
	return DB_OK;
}

int db_close (db_conn *c)
{
	if (c == 0)
		return DB_OK;
	int r = DB_OK;
	if (c->h)
	{
		sqlite3_stmt *s;
		while ((s = sqlite3_next_stmt (c->h, 0)) != 0)	/* (les instructions oubliées) */
			sqlite3_finalize (s);
		r = sqlite3_close (c->h);
	}
	free (c->msg);
	free (c);
	return r;
}

const char *db_driver (db_conn *c) { return c ? c->driver : "sqlite"; }

const char *db_version (void)
{
	static char v[32];
	if (!v[0])
		snprintf (v, sizeof v, "SQLite %s", sqlite3_libversion ());
	return v;
}

const char *db_error (db_conn *c)
{
	if (c == 0)
		return "out of memory";
	if (c->msg)
		return c->msg;
	return c->h ? sqlite3_errmsg (c->h) : "not open";
}

int db_errcode (db_conn *c) { return c && c->h ? sqlite3_extended_errcode (c->h) : DB_ERROR; }
int db_busy_timeout (db_conn *c, int ms) { return sqlite3_busy_timeout (c->h, ms); }
void db_interrupt (db_conn *c) { if (c && c->h) sqlite3_interrupt (c->h); }

static void clear_msg (db_conn *c)
{
	free (c->msg);
	c->msg = 0;
}

int db_exec (db_conn *c, const char *sql)
{
	clear_msg (c);
	return sqlite3_exec (c->h, sql, 0, 0, 0);
}

int db_prepare (db_conn *c, const char *sql, db_stmt **out)
{
	*out = 0;
	clear_msg (c);
	sqlite3_stmt *h = 0;
	int r = sqlite3_prepare_v2 (c->h, sql, -1, &h, 0);
	if (r != SQLITE_OK)
		return r;
	if (h == 0)				/* (que des espaces ou des commentaires) */
		return set_msg (c, "empty statement");
	db_stmt *s = malloc (sizeof *s);
	if (s == 0)
	{
		sqlite3_finalize (h);
		return DB_NOMEM;
	}
	s->h = h;
	s->c = c;
	*out = s;
	return DB_OK;
}

int db_step (db_stmt *s) { return sqlite3_step (s->h); }
int db_reset (db_stmt *s) { return sqlite3_reset (s->h); }
int db_clear (db_stmt *s) { return sqlite3_clear_bindings (s->h); }
const char *db_sql (db_stmt *s) { return sqlite3_sql (s->h); }

int db_finalize (db_stmt *s)
{
	if (s == 0)
		return DB_OK;
	int r = sqlite3_finalize (s->h);
	free (s);
	return r;
}

int64_t db_changes (db_conn *c) { return sqlite3_changes64 (c->h); }
int64_t db_last_id (db_conn *c) { return sqlite3_last_insert_rowid (c->h); }

int db_bind_null (db_stmt *s, int i) { return sqlite3_bind_null (s->h, i); }
int db_bind_int (db_stmt *s, int i, int64_t v) { return sqlite3_bind_int64 (s->h, i, v); }
int db_bind_real (db_stmt *s, int i, double v) { return sqlite3_bind_double (s->h, i, v); }
int db_bind_text (db_stmt *s, int i, const char *v, int len) { return sqlite3_bind_text (s->h, i, v, len, SQLITE_TRANSIENT); }
int db_bind_blob (db_stmt *s, int i, const void *v, int len) { return sqlite3_bind_blob (s->h, i, v, len, SQLITE_TRANSIENT); }
int db_bind_count (db_stmt *s) { return sqlite3_bind_parameter_count (s->h); }
int db_bind_index (db_stmt *s, const char *name) { return sqlite3_bind_parameter_index (s->h, name); }
const char *db_bind_name (db_stmt *s, int i) { return sqlite3_bind_parameter_name (s->h, i); }

int db_cols (db_stmt *s) { return sqlite3_column_count (s->h); }
const char *db_col_name (db_stmt *s, int i) { return sqlite3_column_name (s->h, i); }
const char *db_col_decltype (db_stmt *s, int i) { return sqlite3_column_decltype (s->h, i); }
int64_t db_col_int (db_stmt *s, int i) { return sqlite3_column_int64 (s->h, i); }
double db_col_real (db_stmt *s, int i) { return sqlite3_column_double (s->h, i); }
const char *db_col_text (db_stmt *s, int i) { return (const char *) sqlite3_column_text (s->h, i); }
const void *db_col_blob (db_stmt *s, int i) { return sqlite3_column_blob (s->h, i); }
int db_col_bytes (db_stmt *s, int i) { return sqlite3_column_bytes (s->h, i); }

int db_col_type (db_stmt *s, int i)
{
	switch (sqlite3_column_type (s->h, i))
	{
	case SQLITE_INTEGER:	return DB_INTEGER;
	case SQLITE_FLOAT:	return DB_FLOAT;
	case SQLITE_TEXT:	return DB_TEXT;
	case SQLITE_BLOB:	return DB_BLOB;
	default:		return DB_NULL;
	}
}

int db_col_origin (db_stmt *s, int i, const char **table, const char **column)
{
	*table = sqlite3_column_table_name (s->h, i);
	*column = sqlite3_column_origin_name (s->h, i);
	return *table != 0;
}

/* ---- transactions ---- */
int db_begin (db_conn *c, int mode) { return db_exec (c, mode == DB_IMMEDIATE ? "BEGIN IMMEDIATE" : "BEGIN"); }
int db_commit (db_conn *c) { return db_exec (c, "COMMIT"); }
int db_rollback (db_conn *c) { return db_exec (c, "ROLLBACK"); }
int db_in_transaction (db_conn *c) { return !sqlite3_get_autocommit (c->h); }

static int named (db_conn *c, const char *verb, const char *name)
{
	char q[300], sql[340];
	if (db_quote_ident (name, q, sizeof q) < 0)
		return set_msg (c, "name too long");
	snprintf (sql, sizeof sql, "%s %s", verb, q);
	return db_exec (c, sql);
}

int db_savepoint (db_conn *c, const char *name) { return named (c, "SAVEPOINT", name); }
int db_release (db_conn *c, const char *name) { return named (c, "RELEASE", name); }
int db_rollback_to (db_conn *c, const char *name) { return named (c, "ROLLBACK TO", name); }

/* ---- schéma ---- */
static int prep_table (db_conn *c, const char *sql, const char *table, db_stmt **out)
{
	int r = db_prepare (c, sql, out);
	if (r == DB_OK && table)
		db_bind_text (*out, 1, table, -1);
	return r;
}

int db_tables (db_conn *c, db_stmt **out)
{
	return db_prepare (c, "SELECT name, type FROM sqlite_schema WHERE type IN ('table', 'view') "
			   "AND name NOT LIKE 'sqlite\\_%' ESCAPE '\\' AND name NOT LIKE 'korin\\_%' ESCAPE '\\' "
			   "ORDER BY name", out);
}

int db_columns (db_conn *c, const char *table, db_stmt **out)
{
	return prep_table (c, "SELECT name, type, \"notnull\", dflt_value AS \"default\", pk FROM pragma_table_info(?1) "
			   "ORDER BY cid", table, out);
}

int db_indexes (db_conn *c, const char *table, db_stmt **out)
{
	return prep_table (c, "SELECT l.name, l.\"unique\", (SELECT group_concat(i.name, ',') FROM pragma_index_info(l.name) i) "
			   "AS columns FROM pragma_index_list(?1) l ORDER BY l.name", table, out);
}

int db_foreign_keys (db_conn *c, const char *table, db_stmt **out)
{
	return prep_table (c, "SELECT \"from\" AS \"column\", \"table\" AS ref_table, \"to\" AS ref_column, on_update, on_delete "
			   "FROM pragma_foreign_key_list(?1) ORDER BY id, seq", table, out);
}

int db_triggers (db_conn *c, db_stmt **out)
{
	return db_prepare (c, "SELECT name, tbl_name AS \"table\" FROM sqlite_schema WHERE type = 'trigger' ORDER BY name", out);
}

/* ---- divers ---- */
int db_backup (db_conn *src, const char *path)
{
	sqlite3 *dst = 0;
	int r = sqlite3_open_v2 (path, &dst, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, 0);
	if (r == SQLITE_OK)
	{
		sqlite3_backup *b = sqlite3_backup_init (dst, "main", src->h, "main");
		if (b)
		{
			do
				r = sqlite3_backup_step (b, 256);
			while (r == SQLITE_OK || r == SQLITE_BUSY || r == SQLITE_LOCKED);
			sqlite3_backup_finish (b);
			if (r == SQLITE_DONE)
				r = SQLITE_OK;
		}
		else
			r = sqlite3_errcode (dst);
		if (r != SQLITE_OK)
			set_msg (src, sqlite3_errmsg (dst));
	}
	sqlite3_close (dst);
	return r;
}

static int quote (const char *s, char q, char *out, size_t size)
{
	size_t k = 0;
	if (size < 3)
		return -1;
	out[k++] = q;
	for (; *s; s++)
	{
		if (k + 4 > size)	/* (au plus deux octets, puis le guillemet de fin et le 0) */
			return -1;
		if (*s == q)
			out[k++] = q;
		out[k++] = *s;
	}
	out[k++] = q;
	out[k] = 0;
	return (int) k;
}

int db_quote_ident (const char *name, char *out, size_t size) { return quote (name, '"', out, size); }
int db_quote_text (const char *text, char *out, size_t size) { return quote (text, '\'', out, size); }
