//
// reportrun.h -- a report's data for its layout (src/lib/dbforms/dbreports.h): the records of its source (a table, a
// select query and its parameters' values), read once, sorted by its groups' fields then its sorts ; the controls'
// texts: a field as the datasheet shows it, or an expression translated to SQL (dbforms: translate) and calculated by
// SQLite, prepared once ; the aggregates (Somme, Moyenne, Compte, Min, Max) calculated here over a group's records (or
// all of them in the report's header and footer), the inner expression per record. [Page] and [Pages] are the
// layout's. No UIKit (the measure of texts is given): the app's preview and PDF, and baseweb later, use it alike.
//
#ifndef _base_reportrun_h
#define _base_reportrun_h

#include <map>
#include <math.h>
#include <dbreports.h>
#include "source.h"

namespace bu {

struct RVal { int t = DB_NULL; long long i = 0; double d = 0; std::string s; };

struct RAgg { int func; bf::ExprOut inner; db_stmt *st = 0; };
struct RExpr
{
	bf::ExprOut o;
	db_stmt *st = 0;
	std::string error;
	std::vector<int> col;			// each parameter: a column (>= 0), -1 [Page], -2 [Pages], -3 - k: the aggregate k
};

struct ReportRun : bf::RData
{
	bm::Db &db;
	bf::Report r;
	FSource src;
	std::vector<std::string> pvals;		// a query's parameters' values (asked by the app)
	std::vector<std::string> names;
	std::vector<int> kinds;
	std::vector<std::vector<RVal>> raw;
	std::vector<std::vector<std::string>> shown;
	std::vector<int> gcol;			// each group's column
	std::map<std::string, RExpr> exprs;
	std::vector<RAgg> aggs;
	std::map<std::string, RVal> aggCache;		// (an aggregate over a range: asked several times by the layout)
	std::string problem;			// (why it cannot be laid out ; or the first expression refused)
	float (*meas) (const std::string &s, float size, bool bold) = 0;

	ReportRun (bm::Db &d) : db (d) {}
	~ReportRun () { clear (); }
	void clear ()
	{
		for (auto &e : exprs) if (e.second.st) db_finalize (e.second.st);
		exprs.clear ();
		for (RAgg &a : aggs) if (a.st) db_finalize (a.st);
		aggs.clear ();
		aggCache.clear ();
	}
	int col_of (const std::string &n) const { for (size_t i = 0; i < names.size (); i++) if (names[i] == n) return (int) i; return -1; }

	// the records (pvals: the query's parameters, asked by the app) -> false: problem says why
	bool load (const bf::Report &rep)
	{
		clear ();
		r = rep;
		raw.clear (); shown.clear (); names.clear (); kinds.clear (); gcol.clear (); problem.clear ();
		src = data_source (db, r.source, r.sourceQuery);
		if (!src.problem.empty ()) { problem = src.problem; return false; }
		for (const bm::Field &f : src.t.fields) { names.push_back (f.name); kinds.push_back (f.kind); }
		std::string order;
		for (const bf::RGroup &g : r.groups)
		{
			int c = col_of (g.field);
			if (c < 0) { problem = std::string (TR ("Le champ de regroupement ")) + g.field + TR (" n'est pas dans la source."); return false; }
			gcol.push_back (c);
			order += (order.empty () ? "" : ", ") + bm::qi (g.field) + (g.desc ? " DESC" : "");
		}
		for (const bf::RSort &s : r.sorts) if (col_of (s.field) >= 0) order += (order.empty () ? "" : ", ") + bm::qi (s.field) + (s.desc ? " DESC" : "");
		std::string sql = "SELECT * FROM " + src.from () + " AS korin_r" + (r.filter.empty () ? "" : " WHERE (" + r.filter + ")") + (order.empty () ? "" : " ORDER BY " + order);
		db_stmt *s;
		if (db_prepare (db.c, sql.c_str (), &s) != DB_OK) { problem = db_error (db.c); return false; }
		for (size_t i = 0; i < pvals.size () && (int) i < db_bind_count (s); i++) { std::string e; bm::bind_typed (s, (int) i + 1, src.b.pkinds[i], pvals[i], e); }
		while (db_step (s) == DB_ROW)
		{
			std::vector<RVal> rv;
			std::vector<std::string> sv;
			for (size_t k = 0; k < names.size () && (int) k < db_cols (s); k++)
			{
				RVal v; v.t = db_col_type (s, (int) k);
				if (v.t == DB_INTEGER) v.i = db_col_int (s, (int) k);
				else if (v.t == DB_FLOAT) v.d = db_col_real (s, (int) k);
				else if (v.t != DB_NULL) v.s = bm::str_of (s, (int) k);
				rv.push_back (v);
				sv.push_back (bm::show (kinds[k], s, (int) k));
			}
			raw.push_back (rv); shown.push_back (sv);
		}
		db_finalize (s);
		return true;
	}

	// ---- RData --------------------------------------------------------------------------------------------------
	int rows () override { return (int) raw.size (); }
	std::string key (int row, int g) override
	{
		if (row < 0 || row >= (int) raw.size () || g < 0 || g >= (int) gcol.size ()) return "";
		const RVal &v = raw[(size_t) row][(size_t) gcol[(size_t) g]];
		return v.t == DB_NULL ? std::string ("\x01") : shown[(size_t) row][(size_t) gcol[(size_t) g]];
	}
	float measure (const std::string &s, float size, bool bold) override { return meas ? meas (s, size, bold) : (float) s.size () * size * 0.5f; }

	static void bind_val (db_stmt *s, int at, const RVal &v)
	{
		if (v.t == DB_INTEGER) db_bind_int (s, at, v.i);
		else if (v.t == DB_FLOAT) db_bind_real (s, at, v.d);
		else if (v.t == DB_NULL) db_bind_null (s, at);
		else db_bind_text (s, at, v.s.c_str (), (int) v.s.size ());
	}
	// the translation's environment: the source's fields, [Page] and [Pages], the aggregates by the hook
	static int f_field (const std::string &f, void *c)
	{
		ReportRun *rr = (ReportRun *) c;
		if (f == "Page" || f == "Pages") return 0;
		int k = rr->col_of (f);
		return k < 0 ? -1 : rr->kinds[(size_t) k] == bm::K_MONEY ? 1 : 0;
	}
	static std::string f_agg (int func, const bf::ExprOut &inner, bf::ExprOut &o, void *c)
	{
		ReportRun *rr = (ReportRun *) c;
		RAgg a; a.func = func; a.inner = inner;
		rr->aggs.push_back (a);
		return o.param ("\x01" "agg" + std::to_string (rr->aggs.size () - 1));
	}
	RExpr &expr (const std::string &text)
	{
		auto it = exprs.find (text);
		if (it != exprs.end ()) return it->second;
		RExpr &e = exprs[text];
		bf::ExprEnv env; env.field = f_field; env.aggregate = f_agg; env.ctx = this;
		e.o = bf::translate (text, env);
		if (e.o.error.empty () && db_prepare (db.c, ("SELECT " + e.o.sql).c_str (), &e.st) != DB_OK) { e.o.error = db_error (db.c); e.st = 0; }
		for (const std::string &p : e.o.params)
		{
			if (p == "Page") e.col.push_back (-1);
			else if (p == "Pages") e.col.push_back (-2);
			else if (p.compare (0, 4, "\x01" "agg") == 0) e.col.push_back (-3 - atoi (p.c_str () + 4));
			else e.col.push_back (col_of (p));
		}
		if (!e.o.error.empty () && problem.empty ()) problem = text + " : " + e.o.error;
		return e;
	}
	// an aggregate over the records [from, to) -> its value (DB_NULL: none)
	RVal aggregate (int k, int from, int to)
	{
		RVal out;
		if (k < 0 || k >= (int) aggs.size () || from < 0 || to <= from) { if (k >= 0 && k < (int) aggs.size () && (aggs[(size_t) k].func == 0 || aggs[(size_t) k].func == 2)) out.t = DB_INTEGER; return out; }
		std::string ck = std::to_string (k) + ":" + std::to_string (from) + ":" + std::to_string (to);
		auto hit = aggCache.find (ck);
		if (hit != aggCache.end ()) return hit->second;
		RAgg &a = aggs[(size_t) k];
		if (!a.st && db_prepare (db.c, ("SELECT " + a.inner.sql).c_str (), &a.st) != DB_OK) { a.st = 0; return out; }
		double sum = 0, mn = 0, mx = 0; long long cnt = 0; bool allInt = true;
		for (int row = from; row < to && row < (int) raw.size (); row++)
		{
			db_reset (a.st);
			for (size_t i = 0; i < a.inner.params.size (); i++)
			{
				int c = col_of (a.inner.params[i]);
				if (c >= 0) bind_val (a.st, (int) i + 1, raw[(size_t) row][(size_t) c]); else db_bind_null (a.st, (int) i + 1);
			}
			if (db_step (a.st) != DB_ROW) continue;
			int ty = db_col_type (a.st, 0);
			if (ty == DB_NULL) continue;
			double v = ty == DB_INTEGER ? (double) db_col_int (a.st, 0) : db_col_real (a.st, 0);
			if (ty != DB_INTEGER) allInt = false;
			if (!cnt) mn = mx = v;
			sum += v; mn = v < mn ? v : mn; mx = v > mx ? v : mx; cnt++;
		}
		switch (a.func)
		{
		case 0: out.t = allInt ? DB_INTEGER : DB_FLOAT; out.i = (long long) sum; out.d = sum; break;
		case 1: if (cnt) { out.t = DB_FLOAT; out.d = sum / (double) cnt; } break;
		case 2: out.t = DB_INTEGER; out.i = cnt; break;
		case 3: if (cnt) { out.t = allInt ? DB_INTEGER : DB_FLOAT; out.i = (long long) mn; out.d = mn; } break;
		case 4: if (cnt) { out.t = allInt ? DB_INTEGER : DB_FLOAT; out.i = (long long) mx; out.d = mx; } break;
		}
		aggCache[ck] = out;
		return out;
	}
	std::string value (const bf::RCtl &c, const bf::RScope &sc) override
	{
		if (c.text.empty ()) return "";
		if (c.text[0] != '=')			// (a field: as the datasheet shows it)
		{
			int k = col_of (c.text);
			if (k < 0) return "#" + c.text;
			int row = sc.row >= 0 ? sc.row : sc.from >= 0 && sc.from < (int) raw.size () ? sc.from : -1;
			return row >= 0 && row < (int) shown.size () ? shown[(size_t) row][(size_t) k] : std::string ();
		}
		RExpr &e = expr (c.text);
		if (!e.o.error.empty () || !e.st) return TR ("#Erreur");
		db_reset (e.st);
		// (the aggregates: none in the page bands, as Access)
		bool pageBand = sc.band == bf::RB_PHEAD || sc.band == bf::RB_PFOOT;
		int row = sc.row >= 0 ? sc.row : -1;
		for (size_t i = 0; i < e.col.size (); i++)
		{
			int at = (int) i + 1, k = e.col[i];
			if (k == -1) db_bind_int (e.st, at, sc.page);
			else if (k == -2) db_bind_int (e.st, at, sc.pages);
			else if (k <= -3) bind_val (e.st, at, pageBand ? RVal () : aggregate (-3 - k, sc.from, sc.to));
			else if (k >= 0 && row >= 0 && row < (int) raw.size ()) bind_val (e.st, at, raw[(size_t) row][(size_t) k]);
			else db_bind_null (e.st, at);
		}
		if (db_step (e.st) != DB_ROW) return TR ("#Erreur");
		return result_text (e.st, 0, e.o.money);
	}
};

} // namespace bu
#endif
