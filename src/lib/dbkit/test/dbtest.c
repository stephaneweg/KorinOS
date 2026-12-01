/*
 * dbtest -- essai de DBKit (docs/etude/BASE-DE-DONNEES.md §2, §3) : l'API, puis plusieurs process qui écrivent la
 * même base en même temps. Sans les verrous de fichiers (étape 0), la base finit abîmée ou des lignes manquent ;
 * avec eux, integrity_check rend « ok » et le compte est exact.
 *
 *   dbtest [dossier] [écrivains] [lignes]     (défaut : /tmp, 4, 300)
 * Sortie : PASS / FAIL par essai, puis « dbtest: n passed, n failed » ; code de sortie = échecs.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <time.h>
#include "dbkit.h"

static int s_pass, s_fail;
static int s_retries;			/* (écrivains : reprises après DB_BUSY) */
#define CHECK(name, cond, ...) do { if (cond) { s_pass++; printf ("PASS  %s\n", name); } \
	else { s_fail++; printf ("FAIL  %s : ", name); printf (__VA_ARGS__); printf ("\n"); } fflush (stdout); } while (0)

static long long ms (void)
{
	struct timespec t;
	clock_gettime (CLOCK_MONOTONIC, &t);
	return (long long) t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static void api (const char *dir)
{
	char path[512];
	snprintf (path, sizeof path, "%s/dbtest-api.base.db", dir);
	unlink (path);
	db_conn *c;
	int r = db_open (path, DB_OPEN_CREATE, &c);
	CHECK ("db_open creates the file", r == DB_OK, "%d %s", r, db_error (c));
	if (r != DB_OK)
	{
		db_close (c);
		return;
	}
	r = db_exec (c, "CREATE TABLE clients (id INTEGER PRIMARY KEY, nom TEXT NOT NULL, ville TEXT) STRICT;"
			"CREATE TABLE commandes (id INTEGER PRIMARY KEY, client INTEGER NOT NULL REFERENCES clients(id), "
			"total INTEGER CONSTRAINT ck_total CHECK (total >= 0)) STRICT;"
			"CREATE INDEX ix_ville ON clients(ville);");
	CHECK ("db_exec: STRICT tables, a foreign key, a CHECK, an index", r == DB_OK, "%d %s", r, db_error (c));
	db_stmt *s;
	db_prepare (c, "INSERT INTO clients (nom, ville) VALUES (:nom, :ville)", &s);
	int bi = db_bind_index (s, ":ville");
	db_bind_text (s, 1, "Lefèvre", -1);
	db_bind_text (s, bi, "Liège", -1);
	r = db_step (s);
	db_finalize (s);
	CHECK ("db_prepare, named binding, db_step, db_last_id", r == DB_DONE && db_last_id (c) == 1, "%d id %lld", r,
	       (long long) db_last_id (c));
	r = db_exec (c, "INSERT INTO commandes (client, total) VALUES (99, 10)");
	CHECK ("foreign keys are enforced (DB_CONSTRAINT)", (r & 0xFF) == DB_CONSTRAINT, "%d %s", r, db_error (c));
	r = db_exec (c, "INSERT INTO commandes (client, total) VALUES (1, -5)");
	CHECK ("a CHECK is enforced, its name in the message", (r & 0xFF) == DB_CONSTRAINT && strstr (db_error (c), "ck_total"),
	       "%d %s", r, db_error (c));
	r = db_exec (c, "INSERT INTO clients (nom, ville) VALUES (12, 'x')");	/* STRICT : 12 devient '12' (TEXT accepte un entier) */
	int r2 = db_exec (c, "INSERT INTO commandes (client, total) VALUES (1, 'beaucoup')");
	CHECK ("STRICT refuses a text in an INTEGER column", (r2 & 0xFF) == DB_CONSTRAINT, "%d %s", r2, db_error (c));
	db_prepare (c, "SELECT c.nom, c.ville, 1 + 1 AS deux FROM clients c WHERE c.id = 1", &s);
	r = db_step (s);
	const char *t, *col;
	int o = db_col_origin (s, 0, &t, &col);
	int e = db_col_origin (s, 2, &t, &col);
	CHECK ("columns: text (UTF-8), type, origin of a column, none for an expression",
	       r == DB_ROW && !strcmp (db_col_text (s, 1), "Liège") && db_col_type (s, 2) == DB_INTEGER && db_col_int (s, 2) == 2 &&
	       o && !e && db_cols (s) == 3, "%d", r);
	db_finalize (s);
	db_begin (c, DB_IMMEDIATE);
	db_exec (c, "INSERT INTO clients (nom) VALUES ('annulé')");
	db_savepoint (c, "sp");
	db_exec (c, "INSERT INTO clients (nom) VALUES ('aussi')");
	db_rollback_to (c, "sp");
	int in = db_in_transaction (c);
	db_rollback (c);
	db_prepare (c, "SELECT count(*) FROM clients", &s);
	db_step (s);
	CHECK ("transactions and savepoints", in && !db_in_transaction (c) && db_col_int (s, 0) == 2, "count %lld",
	       (long long) db_col_int (s, 0));
	db_finalize (s);
	int n = 0, kinds = 0;
	db_tables (c, &s);
	while (db_step (s) == DB_ROW)
		n++;
	db_finalize (s);
	db_foreign_keys (c, "commandes", &s);
	if (db_step (s) == DB_ROW && !strcmp (db_col_text (s, 0), "client") && !strcmp (db_col_text (s, 1), "clients"))
		kinds++;
	db_finalize (s);
	db_indexes (c, "clients", &s);
	if (db_step (s) == DB_ROW && !strcmp (db_col_text (s, 2), "ville"))
		kinds++;
	db_finalize (s);
	CHECK ("schema: tables, foreign keys, indexes", n == 2 && kinds == 2, "tables %d fk/ix %d", n, kinds);
	char q[64];
	CHECK ("db_quote_ident, db_quote_text", db_quote_ident ("a\"b", q, sizeof q) == 6 && !strcmp (q, "\"a\"\"b\"") &&
	       db_quote_text ("l'eau", q, sizeof q) > 0 && !strcmp (q, "'l''eau'"), "%s", q);
	char bk[512];
	snprintf (bk, sizeof bk, "%s/dbtest-copy.base.db", dir);
	unlink (bk);
	r = db_backup (c, bk);
	db_conn *c2;
	int r3 = db_open (bk, DB_OPEN_READONLY, &c2);
	db_prepare (c2, "SELECT count(*) FROM clients", &s);
	db_step (s);
	CHECK ("db_backup, then the copy opened read-only", r == DB_OK && r3 == DB_OK && db_col_int (s, 0) == 2, "%d %d", r, r3);
	db_finalize (s);
	r = db_exec (c2, "DELETE FROM clients");
	CHECK ("read-only refuses a write", (r & 0xFF) == DB_READONLY, "%d", r);
	db_close (c2);
	unlink (bk);
	r = db_exec (c, "PRAGMA journal_mode = WAL");
	db_prepare (c, "PRAGMA journal_mode", &s);
	db_step (s);
	CHECK ("no WAL (Korin: journal_mode stays delete)", strcmp (db_col_text (s, 0), "wal") != 0, "%s", db_col_text (s, 0));
	db_finalize (s);
	CHECK ("db_close", db_close (c) == DB_OK, "busy");
	unlink (path);
}

/* un écrivain : lignes transactions d'une ligne chacune ; -> 0, ou le nombre d'échecs */
static int writer (const char *path, int id, int rows)
{
	db_conn *c;
	if (db_open (path, 0, &c) != DB_OK)
		return 100;
	db_busy_timeout (c, 30000);
	db_stmt *s;
	if (db_prepare (c, "INSERT INTO t (w, n, pad) VALUES (?1, ?2, ?3)", &s) != DB_OK)
		return 101;
	char pad[300];
	memset (pad, 'a' + id, sizeof pad - 1);
	pad[sizeof pad - 1] = 0;
	int bad = 0;
	for (int i = 0; i < rows; i++)
	{
		/* une écriture : BEGIN IMMEDIATE (dbkit.h, db_begin) ; sinon SQLite peut rendre DB_BUSY sans attendre */
		long long t0 = ms ();
		int r = db_begin (c, DB_IMMEDIATE);
		/* (SQLite n'a pas de file d'attente équitable : sous forte charge, un écrivain peut attendre au-delà du
		 * délai pendant que les autres reprennent la base ; une app réessaie, l'essai aussi, et compte) */
		for (int k = 0; r == DB_BUSY && k < 5; k++)
		{
			s_retries++;
			r = db_begin (c, DB_IMMEDIATE);
		}
		int where = r == DB_OK ? 0 : 1;
		if (r == DB_OK)
		{
			db_bind_int (s, 1, id);
			db_bind_int (s, 2, i);
			db_bind_text (s, 3, pad, -1);
			r = db_step (s);
			db_reset (s);
			if (r == DB_DONE)
			{
				r = db_commit (c);
				where = 3;
				if (r == DB_OK)
					r = DB_DONE;
			}
			else
			{
				where = 2;
				db_rollback (c);
			}
		}
		if (r != DB_DONE)
		{
			if (bad < 3)
				fprintf (stderr, "dbtest: writer %d row %d: %d (%d) %s, %s, after %lld ms\n", id, i, r, db_errcode (c), db_error (c),
					 where == 1 ? "BEGIN" : where == 2 ? "INSERT" : "COMMIT", ms () - t0);
			bad++;
		}
	}
	db_finalize (s);
	db_close (c);
	if (s_retries)
		fprintf (stderr, "dbtest: writer %d: %d retries after DB_BUSY\n", id, s_retries);
	return bad > 99 ? 99 : bad;
}

/* le lecteur : count(*) jusqu'au signal (un fichier) ; un compte qui recule ou une erreur : échec */
static int reader (const char *path, const char *stop)
{
	db_conn *c;
	if (db_open (path, DB_OPEN_READONLY, &c) != DB_OK)
		return 100;
	db_busy_timeout (c, 30000);
	long long last = 0;
	int bad = 0, loops = 0;
	while (access (stop, 0) != 0 && loops < 100000)
	{
		db_stmt *s;
		if (db_prepare (c, "SELECT count(*) FROM t", &s) == DB_OK)
		{
			int r = db_step (s);
			long long n = r == DB_ROW ? db_col_int (s, 0) : -1;
			if (r != DB_ROW || n < last)
				bad++;
			if (n > last)
				last = n;
			db_finalize (s);
		}
		else
			bad++;
		loops++;
		usleep (2000);
	}
	db_close (c);
	return bad > 99 ? 99 : bad;
}

static void concurrent (const char *dir, int writers, int rows)
{
	char path[512], stop[512];
	snprintf (path, sizeof path, "%s/dbtest-conc.base.db", dir);
	snprintf (stop, sizeof stop, "%s/dbtest-conc.stop", dir);
	unlink (path);
	unlink (stop);
	db_conn *c;
	db_open (path, DB_OPEN_CREATE, &c);
	db_exec (c, "CREATE TABLE t (id INTEGER PRIMARY KEY, w INTEGER, n INTEGER, pad TEXT)");
	db_close (c);
	fflush (stdout);
	long long t0 = ms ();
	pid_t rp = fork ();
	if (rp == 0)
		_exit (reader (path, stop));
	pid_t pids[16];
	for (int i = 0; i < writers; i++)
	{
		pids[i] = fork ();
		if (pids[i] == 0)
			_exit (writer (path, i, rows));
	}
	int wbad = 0;
	for (int i = 0; i < writers; i++)
	{
		int st = 0;
		waitpid (pids[i], &st, 0);
		wbad += WIFEXITED (st) ? WEXITSTATUS (st) : 50;
	}
	FILE *f = fopen (stop, "w");
	if (f)
		fclose (f);
	int st = 0;
	waitpid (rp, &st, 0);
	int rbad = WIFEXITED (st) ? WEXITSTATUS (st) : 50;
	long long dt = ms () - t0;
	db_open (path, DB_OPEN_READONLY, &c);
	db_stmt *s;
	db_prepare (c, "PRAGMA integrity_check", &s);
	int r = db_step (s);
	char ic[128];
	snprintf (ic, sizeof ic, "%s", r == DB_ROW ? db_col_text (s, 0) : db_error (c));
	db_finalize (s);
	db_prepare (c, "SELECT count(*), count(DISTINCT w * 100000 + n) FROM t", &s);
	db_step (s);
	long long n = db_col_int (s, 0), distinct = db_col_int (s, 1);
	db_finalize (s);
	db_close (c);
	char name[160];
	snprintf (name, sizeof name, "%d processes x %d transactions, one reader (%lld ms)", writers, rows, dt);
	CHECK (name, wbad == 0 && rbad == 0, "writers %d reader %d", wbad, rbad);
	CHECK ("PRAGMA integrity_check = ok", !strcmp (ic, "ok"), "%s", ic);
	CHECK ("every row is there, once", n == (long long) writers * rows && distinct == n, "%lld rows, %lld distinct, %d expected",
	       n, distinct, writers * rows);
	unlink (stop);
	unlink (path);
}

int main (int argc, char **argv)
{
	const char *dir = argc > 1 ? argv[1] : "/tmp";
	int writers = argc > 2 ? atoi (argv[2]) : 4, rows = argc > 3 ? atoi (argv[3]) : 300;
	if (writers < 1 || writers > 16)
		writers = 4;
	setvbuf (stdout, 0, _IOLBF, 0);
	printf ("dbtest: %s, %s\n", db_version (), dir);
	api (dir);
	concurrent (dir, writers, rows);
	printf ("dbtest: %d passed, %d failed\n", s_pass, s_fail);
	return s_fail;
}
