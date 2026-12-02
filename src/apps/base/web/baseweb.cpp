//
// baseweb.cpp -- the web module of Base (docs/etude/BASE-DE-DONNEES.md §9, §10 ; design screens j, k): a FastCGI
// program that webd runs (src/lib/fcgi ; a handler of a site: « handler = / fastcgi /apps/base.app/web/baseweb
// db=/home/documents/base/Ventes.base.db user=user »), with the account of the base's publisher. It shows the forms
// and reports of the base that its author exposed (korin_web, web.h), to whom he allowed it:
//
//   /  /Forms/  /Reports/          the lists of what this visitor may open
//   /Forms/<nom>                   a record (?id=<rowid>, ?n=<rang> for a query, ?new), its subforms in tables
//   POST /Forms/<nom>              save (a new record, or the one shown) or delete ; again with the base's message
//   /Reports/<nom>[.pdf|.csv]      the report in HTML (pages laid out in points, as the PDF), in PDF, its details in CSV
//
// What is not exposed, or not for this visitor, is a 404 (never a 403) ; a visitor not signed in whom a sign-in would
// let in is sent to webd's sign-in page (401, X-Korin-Login). The mode (read, add, edit, delete) is checked here for
// each operation (the HTML is not trusted) ; the columns written are only the form's editable fields, never names
// from the request ; a record is reached by its rowid within the form's filter. Webd checks the CSRF token.
//
// The texts are measured from DejaVu itself (ttfmetrics.h), as the PDF draws them: the same pages as the app's
// (UIKit's DejaVu, the same advances). The colours of the pages: Givre and Onyx Noir's tokens (src/kits/uikit/
// uk_theme.c, uk_jet_givre and uk_jet_noir), by prefers-color-scheme ; a report's paper stays white.
//
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <map>
#include <fcgi.h>
#include <archivekit_abi.h>
#include <ttfmetrics.h>
#include <dbreports.h>
#include "../reportrun.h"
#include "../web.h"
#include "../../letters/pdfwrite.h"

using namespace bu;

static bm::Db g_db;
static std::string g_path, g_name, g_openError;
static bf::Ttf g_ttf[4];		// DejaVu Sans: regular, bold, oblique, bold oblique

// ---- small helpers -------------------------------------------------------------------------------------------------------
static std::string H (const std::string &s)		// (HTML: a text, an attribute's value)
{
	std::string o;
	for (char c : s)
		switch (c)
		{
		case '&': o += "&amp;"; break;
		case '<': o += "&lt;"; break;
		case '>': o += "&gt;"; break;
		case '"': o += "&quot;"; break;
		case '\'': o += "&#39;"; break;
		default: o += c;
		}
	return o;
}
static std::string U (const std::string &s)		// (a part of an address)
{
	std::string o;
	for (unsigned char c : s)
	{
		if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') o += (char) c;
		else { char b[4]; snprintf (b, sizeof b, "%%%02X", c); o += b; }
	}
	return o;
}
static int hexv (int c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }
static std::string unpct (const std::string &s)
{
	std::string o;
	for (size_t i = 0; i < s.size (); i++)
		if (s[i] == '%' && i + 2 < s.size () && hexv (s[i + 1]) >= 0 && hexv (s[i + 2]) >= 0) { o += (char) (hexv (s[i + 1]) << 4 | hexv (s[i + 2])); i += 2; }
		else o += s[i];
	return o;
}
// a strict integer (a rowid) -> true
static bool int_of (const std::string &s, long long &v)
{
	if (s.empty () || s.size () > 18) return false;
	for (size_t i = 0; i < s.size (); i++) if (!(isdigit ((unsigned char) s[i]) || (i == 0 && s[i] == '-' && s.size () > 1))) return false;
	v = atoll (s.c_str ());
	return true;
}
static float measure (const std::string &s, float size, bool bold) { return g_ttf[bold ? 1 : 0].width (s, size); }

// ---- a request ---------------------------------------------------------------------------------------------------------
struct Req
{
	fcgi_req *r;
	std::string pi, method, user, groups, prefix;
	std::string q (const char *name) const { char b[2048]; return fcgi_query (r, name, b, sizeof b) >= 0 ? std::string (b) : std::string (); }
	bool has_q (const char *name) const { char b[8]; return fcgi_query (r, name, b, sizeof b) >= 0; }
	bool has_f (const char *name) const { char b[8]; return fcgi_form (r, name, b, sizeof b) >= 0; }
	std::string f (const char *name) const { std::vector<char> b (65536); return fcgi_form (r, name, b.data (), b.size ()) >= 0 ? std::string (b.data ()) : std::string (); }
	std::string link (const char *kind, const std::string &name) const { return prefix + "/" + kind + "/" + U (name); }
};

// ---- the page around: the site's header, the colours of Korin ---------------------------------------------------------------
static const char CSS[] =
	":root{--face:#F5F6F8;--surface:#FFFFFF;--creux:#ECEEF2;--ligne:#E2E5EA;--forte:#B8BFC9;--t1:#14171C;--t2:#4C5563;--t3:#5F6877;"
	"--accent:#2563D8;--accentc:#E4ECFB;--danger:#D93A3F;--succes:#1E8A5A;color-scheme:light dark}"
	"@media(prefers-color-scheme:dark){:root{--face:#15171B;--surface:#1B1E23;--creux:#101216;--ligne:#2A2E36;--forte:#525966;--t1:#ECEEF2;"
	"--t2:#B0B6C0;--t3:#8B929D;--accent:#2F72DC;--accentc:#1C2F4D;--danger:#D93A3F;--succes:#46A758}}"
	"*{box-sizing:border-box}body{margin:0;font-family:'DejaVu Sans',system-ui,sans-serif;font-size:15px;background:var(--face);color:var(--t1)}"
	"header{display:flex;flex-wrap:wrap;gap:6px 18px;align-items:center;padding:10px 20px;background:var(--surface);border-bottom:1px solid var(--ligne)}"
	"header b{font-size:17px}header a{color:var(--accent);text-decoration:none}header .who{margin-left:auto;color:var(--t2)}"
	"header form{display:inline}header button{background:none;border:0;color:var(--accent);cursor:pointer;font:inherit;padding:0}"
	"main{max-width:1100px;margin:0 auto;padding:20px}h1{font-size:24px;margin:4px 0 14px}h2{font-size:18px;margin:6px 0}"
	".rows{display:flex;flex-direction:column;gap:12px}.cols{display:grid;grid-template-columns:repeat(auto-fit,minmax(280px,1fr));gap:12px 28px}"
	".field{display:grid;grid-template-columns:minmax(90px,180px) 1fr;align-items:center;gap:8px}.field label{color:var(--t2);font-size:13px}"
	"input,select,textarea{font:inherit;color:var(--t1);background:var(--surface);border:1px solid var(--forte);border-radius:6px;padding:6px 8px;width:100%}"
	"input[type=checkbox]{width:auto}input[readonly],textarea[readonly],select:disabled{background:var(--creux);color:var(--t2)}textarea{min-height:90px}"
	"button,.btn{font:inherit;border:1px solid var(--forte);background:var(--surface);color:var(--t1);border-radius:6px;padding:6px 14px;cursor:pointer;text-decoration:none;display:inline-block}"
	"button.main{background:var(--accent);border-color:var(--accent);color:#fff}button.danger{color:var(--danger)}"
	".nav{display:flex;flex-wrap:wrap;gap:6px;align-items:center;margin:0 0 16px}.nav span{padding:0 8px;color:var(--t2)}"
	".bar{display:flex;flex-wrap:wrap;gap:8px;margin-top:18px}.err{background:var(--accentc);border:1px solid var(--danger);color:var(--t1);border-radius:8px;padding:10px 14px;margin:0 0 14px}"
	".ok{border-color:var(--succes)}table{border-collapse:collapse;width:100%;background:var(--surface)}th,td{border:1px solid var(--ligne);padding:5px 8px;text-align:left}"
	"th{background:var(--creux);font-size:13px}td.n{text-align:right}tr.cur td{background:var(--accentc)}td a{color:var(--accent)}td input,td select{min-width:90px}"
	"ul.list{list-style:none;padding:0}ul.list li{padding:6px 0}ul.list a{color:var(--accent)}"
	"@media(max-width:600px){.field{grid-template-columns:1fr}main{padding:12px}}"
	// (a report: white paper whatever the theme, the document's colours ; pages in points, as the PDF)
	".sheets{overflow:auto}.sheet{position:relative;background:#fff;color:#000;margin:0 auto 18px;box-shadow:0 1px 4px rgba(0,0,0,.25);overflow:hidden}"
	".sheet span{position:absolute;white-space:pre;line-height:1}.sheet i{position:absolute;display:block}"
	"@media print{header,.bar,.nav{display:none}main{padding:0;max-width:none}body{background:#fff}.sheet{box-shadow:none;margin:0;break-after:page}}";

static void page_top (const Req &q, const std::string &title, int status = 200)
{
	fcgi_status (q.r, status);
	fcgi_header (q.r, "Content-Type", "text/html; charset=utf-8");
	fcgi_header (q.r, "Cache-Control", "no-store");
	fcgi_header (q.r, "X-Frame-Options", "SAMEORIGIN");
	fcgi_printf (q.r, "<!doctype html><html lang=\"fr\"><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
		"<title>%s</title><style>%s</style><body><header><b>%s</b><a href=\"%s/Forms/\">Formulaires</a><a href=\"%s/Reports/\">\xC3\x89tats</a><span class=\"who\">",
		H (title).c_str (), CSS, H (g_name).c_str (), H (q.prefix).c_str (), H (q.prefix).c_str ());
	if (!q.user.empty ())
	{
		fcgi_printf (q.r, "%s \xC2\xB7 <form method=\"post\" action=\"/_korin/logout\">", H (q.user).c_str ());
		fcgi_csrf_field (q.r);
		fcgi_printf (q.r, "<input type=\"hidden\" name=\"next\" value=\"%s/\"><button>Se d\xC3\xA9" "connecter</button></form>", H (q.prefix).c_str ());
	}
	else fcgi_printf (q.r, "<a href=\"/_korin/login?next=%s\">Se connecter</a>", H (U (q.prefix + "/" + q.pi.substr (q.pi.empty () ? 0 : 1))).c_str ());
	fcgi_puts (q.r, "</span></header><main>");
}
static void page_end (const Req &q) { fcgi_printf (q.r, "</main><script src=\"%s/base.js\"></script></body></html>\n", H (q.prefix).c_str ()); }
static void not_found (const Req &q)
{
	page_top (q, "Introuvable", 404);
	fcgi_puts (q.r, "<h1>Introuvable</h1><p>Cette page n'existe pas, ou vous ne pouvez pas l'ouvrir.</p>");
	page_end (q);
}
static void problem_page (const Req &q, int status, const std::string &title, const std::string &msg)
{
	page_top (q, title, status);
	fcgi_printf (q.r, "<h1>%s</h1><p class=\"err\">%s</p>", H (title).c_str (), H (msg).c_str ());
	page_end (q);
}

// ---- the objects and their access -------------------------------------------------------------------------------------------
// the object of this kind named so (case: none, as Access) -> its real name ; its settings ; CS_OK / CS_LOGIN / CS_HIDDEN
static int object (const Req &q, const char *kind, const std::string &name, std::string &real, WebPub &w)
{
	real.clear ();
	for (const std::string &o : g_db.named_objects (kind)) if (!strcasecmp (o.c_str (), name.c_str ())) real = o;
	if (real.empty ()) return CS_HIDDEN;
	web_get (g_db, kind, real, w);
	return can_see (w, q.user, q.groups);
}
static bool refused (const Req &q, int cs)
{
	if (cs == CS_OK) return false;
	if (cs == CS_LOGIN)
	{
		fcgi_login (q.r);
		fcgi_header (q.r, "Content-Type", "text/plain; charset=utf-8");
		fcgi_puts (q.r, "Connexion demand\xC3\xA9" "e.\n");
	}
	else not_found (q);
	return true;
}
static void list_page (const Req &q, bool forms, bool reports)
{
	std::vector<std::pair<std::string, std::string>> f, r;
	const char *K[2] = { "form", "report" };
	for (int k = 0; k < 2; k++)
	{
		if ((k == 0 && !forms) || (k == 1 && !reports)) continue;
		for (const std::string &o : g_db.named_objects (K[k]))
		{
			WebPub w;
			if (!web_get (g_db, K[k], o, w) || can_see (w, q.user, q.groups) != CS_OK) continue;
			if (k == 0) f.push_back ({ o, q.link ("Forms", o) }); else r.push_back ({ o, q.link ("Reports", o) });
		}
	}
	if (f.empty () && r.empty ())
	{
		// (nothing for this visitor: perhaps something once signed in)
		if (q.user.empty ())
		{
			bool any = false;
			for (int k = 0; k < 2; k++) for (const std::string &o : g_db.named_objects (K[k])) { WebPub w; if (web_get (g_db, K[k], o, w) && can_see (w, "", "") == CS_LOGIN) any = true; }
			if (any) { refused (q, CS_LOGIN); return; }
		}
		not_found (q);
		return;
	}
	page_top (q, g_name);
	fcgi_printf (q.r, "<h1>%s</h1>", H (g_name).c_str ());
	if (!f.empty ())
	{
		fcgi_puts (q.r, "<h2>Formulaires</h2><ul class=\"list\">");
		for (auto &x : f) fcgi_printf (q.r, "<li><a href=\"%s\">%s</a></li>", H (x.second).c_str (), H (x.first).c_str ());
		fcgi_puts (q.r, "</ul>");
	}
	if (!r.empty ())
	{
		fcgi_puts (q.r, "<h2>\xC3\x89tats</h2><ul class=\"list\">");
		for (auto &x : r) fcgi_printf (q.r, "<li><a href=\"%s\">%s</a></li>", H (x.second).c_str (), H (x.first).c_str ());
		fcgi_puts (q.r, "</ul>");
	}
	page_end (q);
}

// ---- a query's parameters: from the address, or asked by a small form ---------------------------------------------------------
// -> true: all given (vals) ; false: the form to ask them was sent
static bool params (const Req &q, const FSource &src, const std::string &title, std::vector<std::string> &vals)
{
	vals.clear ();
	if (!src.query || src.b.params.empty ()) return true;
	bool all = true;
	for (const std::string &p : src.b.params)
	{
		char b[1024];
		if (fcgi_query (q.r, p.c_str (), b, sizeof b) >= 0) vals.push_back (b); else { vals.push_back (""); all = false; }
	}
	if (all) return true;
	page_top (q, title);
	fcgi_printf (q.r, "<h1>%s</h1><form method=\"get\" class=\"rows\" style=\"max-width:480px\">", H (title).c_str ());
	for (size_t i = 0; i < src.b.params.size (); i++)
	{
		int k = src.b.pkinds[i];
		const char *hint = k == bm::K_DATE || k == bm::K_DATETIME ? " (jj/mm/aaaa)" : k == bm::K_MONEY ? " (en euros)" : "";
		fcgi_printf (q.r, "<div class=\"field\"><label>%s%s</label><input name=\"%s\" value=\"%s\"></div>", H (src.b.params[i]).c_str (), hint,
			H (src.b.params[i]).c_str (), H (vals[i]).c_str ());
	}
	fcgi_puts (q.r, "<div class=\"bar\"><button class=\"main\">Afficher</button></div></form>");
	page_end (q);
	return false;
}
static void bind_params (db_stmt *s, const FSource &src, const std::vector<std::string> &vals)
{
	for (size_t i = 0; i < vals.size () && (int) i < db_bind_count (s); i++) { std::string e; bm::bind_typed (s, (int) i + 1, src.b.pkinds[i], vals[i], e); }
}

// ---- forms ------------------------------------------------------------------------------------------------------------------
struct FCtx
{
	const Req *q;
	bf::Form f;
	std::string real;
	WebPub w;
	FSource src;
	std::vector<std::string> pv;
	std::string pq;					// the query's parameters, for the links (« &Ville=Li%C3%A8ge »)
	std::vector<const bf::Node *> fields;		// the field nodes, in the tree's order: « c<k> » in the HTML
	std::vector<const bf::Node *> subs;		// the subforms, in the tree's order: « sub=<k> » of a row's form
	std::vector<std::pair<int, std::string>> rowForms;	// (subform, child's rowid or « new »): a <form> each, after the record's
	long long n = 0, cur = 0, rowid = -1;		// records, the one shown (cur == n: a new one)
	long long page = 0;				// a datasheet's page (from 0)
	bool isNew = false, ro = false, listOnly = false, subEdit = false, subDel = false;
	std::map<std::string, std::string> raw, shown;	// the record: as the base keeps it, as the form shows it
	std::map<int, std::string> typed;		// (a value refused: what the visitor typed, shown again)
	std::string error, notice;
	std::string where () const { return f.filter.empty () ? std::string () : " WHERE (" + f.filter + ")"; }
	const bm::Field *field (const std::string &nm) const { for (const bm::Field &x : src.t.fields) if (x.name == nm) return &x; return 0; }
	bool editable (const bf::Node &nd) const
	{
		if (ro || bf::is_calc (nd) || nd.locked) return false;
		const bm::Field *x = field (nd.field);
		return x && x->kind != bm::K_AUTO && x->kind != bm::K_BLOB;
	}
};
static bool form_load (FCtx &c, const Req &q, const std::string &real, const WebPub &w)
{
	c.q = &q; c.real = real; c.w = w;
	c.f = bf::Form (); c.f.name = real;
	if (!bf::from_json (g_db.object_def ("form", real), c.f)) { problem_page (q, 500, real, "La d\xC3\xA9" "finition de ce formulaire ne se lit pas."); return false; }
	c.src = data_source (g_db, c.f.source, c.f.sourceQuery);
	if (!c.src.problem.empty ()) { problem_page (q, 500, real, c.src.problem); return false; }
	c.ro = c.src.query || w.mode == MD_READ || (!c.f.allowEdit && !c.f.allowAdd);
	bf::walk (c.f.root, [&] (const bf::Node &nd, const bf::Path &, int)
	{
		if (nd.kind == bf::N_FIELD) c.fields.push_back (&nd);
		if (nd.kind == bf::N_SUBFORM) c.subs.push_back (&nd);
	});
	return true;
}
// euros typed as a number: no spaces, no sign
static std::string money_input (const std::string &v) { std::string o; for (char ch : v) if ((ch >= '0' && ch <= '9') || ch == ',' || ch == '-') o += ch; return o; }
// a field's list: its choices, or the records of the table it points to (empty: not a list)
static std::vector<std::pair<std::string, std::string>> list_items (const bm::Field &x, int max)
{
	std::vector<std::pair<std::string, std::string>> items;
	if (!x.choices.empty ()) return x.choices;
	link_items (g_db, x, items, max);
	return items;
}
static const int LIST_MAX = 2000, LIST_SEARCH = 30;		// (a list longer than LIST_SEARCH: base.js adds a search box)
// a list's options ; the value kept, even beyond the LIST_MAX first (else saving would empty it)
static void put_options (fcgi_req *r, const std::vector<std::pair<std::string, std::string>> &items, const std::string &raw)
{
	bool found = false;
	for (auto &it : items)
	{
		if (it.first == raw) found = true;
		fcgi_printf (r, "<option value=\"%s\"%s>%s</option>", H (it.first).c_str (), it.first == raw ? " selected" : "", H (it.second.empty () ? it.first : it.second).c_str ());
	}
	if (!found && !raw.empty ()) fcgi_printf (r, "<option value=\"%s\" selected>%s</option>", H (raw).c_str (), H (raw).c_str ());
}
// a cell's text, read only (a link's name, a choice's text, a box)
static std::string cell_text (const bm::Field &x, db_stmt *s, int col, const std::map<std::string, std::string> &names)
{
	std::string v = bm::show (x.kind, s, col);
	auto it = names.find (bm::str_of (s, col));
	if (it != names.end ()) return it->second;
	if (x.kind == bm::K_BOOL) return v == "1" ? "\xE2\x9C\x93" : "";
	return v;
}
static bool numeric (const bm::Field &x, bool named) { return !named && (x.kind == bm::K_INT || x.kind == bm::K_REAL || x.kind == bm::K_MONEY || x.kind == bm::K_AUTO); }
// a subform's columns: the child's fields shown, never the link to the parent
static std::vector<const bm::Field *> sub_cols (const bf::Node &nd, const bm::Table &ct)
{
	std::vector<const bm::Field *> cols;
	for (const bm::Field &x : ct.fields)
		if (x.name != nd.link && (nd.fields.empty () || std::find (nd.fields.begin (), nd.fields.end (), x.name) != nd.fields.end ())) cols.push_back (&x);
	return cols;
}
static bool sub_editable (const bm::Field &x) { return x.kind != bm::K_AUTO && x.kind != bm::K_BLOB; }
// the parent's value in the child's link: an integer when it is one
static void bind_master (db_stmt *s, int at, const std::string &m)
{
	long long v;
	if (int_of (m, v)) db_bind_int (s, at, v); else db_bind_text (s, at, m.c_str (), -1);
}
static void form_count (FCtx &c)
{
	c.n = 0;
	db_stmt *s;
	if (db_prepare (g_db.c, ("SELECT count(*) FROM " + c.src.from () + c.where ()).c_str (), &s) == DB_OK)
	{
		bind_params (s, c.src, c.pv);
		if (db_step (s) == DB_ROW) c.n = db_col_int (s, 0);
		db_finalize (s);
	}
}
// the record at cur (by rowid for a table ; by its rank for a query)
static void form_fetch (FCtx &c)
{
	c.raw.clear (); c.shown.clear (); c.rowid = -1;
	if (c.isNew || c.cur >= c.n)
	{
		c.isNew = true;
		for (const bm::Field &x : c.src.t.fields)		// (a new record: the plain defaults)
		{
			std::string d = x.dflt;
			if (d.size () >= 2 && d[0] == '\'') d = d.substr (1, d.size () - 2);
			else if (!d.empty () && !isdigit ((unsigned char) d[0]) && d[0] != '-') d.clear ();
			c.raw[x.name] = d; c.shown[x.name] = d;
		}
		return;
	}
	std::string sql = std::string (c.src.query ? "SELECT NULL, *" : "SELECT rowid, *") + " FROM " + c.src.from () + c.where () + (c.src.query ? "" : " ORDER BY rowid") + " LIMIT 1 OFFSET " + std::to_string (c.cur);
	db_stmt *s;
	if (db_prepare (g_db.c, sql.c_str (), &s) != DB_OK) return;
	bind_params (s, c.src, c.pv);
	if (db_step (s) == DB_ROW)
	{
		c.rowid = c.src.query ? -1 : db_col_int (s, 0);
		for (int k = 1; k < db_cols (s); k++)
		{
			std::string nm = db_col_name (s, k);
			const bm::Field *x = c.field (nm);
			c.raw[nm] = db_col_type (s, k) == DB_NULL ? std::string () : bm::str_of (s, k);
			c.shown[nm] = bm::show (x ? x->kind : bm::K_TEXT, s, k);
		}
	}
	db_finalize (s);
}
// a calculated control's value on the record shown
static std::string calc_value (FCtx &c, const bf::Node &nd)
{
	bf::ExprOut o = calc_translate (g_db, nd.field, c.src.t, c.f.root, c.src.from () + c.where (), (int) c.pv.size () + 1);
	if (!o.error.empty ()) return "#Erreur";
	db_stmt *s;
	if (db_prepare (g_db.c, ("SELECT " + o.sql).c_str (), &s) != DB_OK) return "#Erreur";
	bind_params (s, c.src, c.pv);
	for (size_t i = 0; i < o.params.size (); i++)
	{
		int at = o.first + (int) i;
		const std::string &v = c.raw[o.params[i]];
		const bm::Field *x = c.field (o.params[i]);
		char *e;
		if (v.empty ()) db_bind_null (s, at);
		else if (x && (x->kind == bm::K_TEXT || x->kind == bm::K_MEMO || x->kind == bm::K_DATE || x->kind == bm::K_DATETIME)) db_bind_text (s, at, v.c_str (), -1);
		else { long long n = strtoll (v.c_str (), &e, 10); if (!*e) db_bind_int (s, at, n); else { double d = strtod (v.c_str (), &e); if (!*e) db_bind_real (s, at, d); else db_bind_text (s, at, v.c_str (), -1); } }
	}
	std::string r = db_step (s) == DB_ROW ? result_text (s, 0, o.money) : "#Erreur";
	db_finalize (s);
	return r;
}
static void form_node (FCtx &c, const bf::Node &nd, int depth)
{
	fcgi_req *r = c.q->r;
	switch (nd.kind)
	{
	case bf::N_ROWS: case bf::N_COLS:
		fcgi_puts (r, nd.kind == bf::N_ROWS ? "<div class=\"rows\">" : "<div class=\"cols\">");
		if (!nd.caption.empty () && depth > 0) fcgi_printf (r, "<h2>%s</h2>", H (nd.caption).c_str ());
		for (const bf::Node &ch : nd.items)
		{
			if (nd.kind == bf::N_COLS) fcgi_puts (r, "<div class=\"rows\">");
			form_node (c, ch, depth + 1);
			if (nd.kind == bf::N_COLS) fcgi_puts (r, "</div>");
		}
		fcgi_puts (r, "</div>");
		return;
	case bf::N_LABEL:
		fcgi_printf (r, "<p>%s</p>", H (nd.caption).c_str ());
		return;
	case bf::N_BUTTON:
		for (const bf::Action &a : nd.actions)		// (on the web: a link to another exposed form, or nothing)
			if (a.kind == bf::A_OPEN_FORM)
			{
				std::string real; WebPub w;
				if (object (*c.q, "form", a.arg, real, w) == CS_OK)
					fcgi_printf (r, "<p><a class=\"btn\" href=\"%s\">%s</a></p>", H (c.q->link ("Forms", real)).c_str (), H (nd.caption.empty () ? real : nd.caption).c_str ());
			}
		return;
	case bf::N_SUBFORM:
	{
		// (the child's records of this one, in a table ; changed here when the form may be changed: a row is a <form> of
		// its own, after the record's, its controls tied to it by form=)
		std::string m = c.raw[nd.master];
		if (c.isNew || m.empty ()) return;
		int si = 0;
		for (size_t i = 0; i < c.subs.size (); i++) if (c.subs[i] == &nd) si = (int) i;
		bm::Table ct;
		if (!g_db.read_table (nd.table, ct)) return;
		std::vector<const bm::Field *> cols = sub_cols (nd, ct);
		bool ed = c.subEdit;
		fcgi_printf (r, "<div><h2>%s</h2><div style=\"overflow:auto\"><table><tr>", H (nd.caption.empty () ? nd.table : nd.caption).c_str ());
		std::string sel = "rowid";
		for (const bm::Field *x : cols) { fcgi_printf (r, "<th>%s</th>", H (x->name).c_str ()); sel += ", " + bm::qi (x->name); }
		if (ed) fcgi_puts (r, "<th></th>");
		fcgi_puts (r, "</tr>");
		std::vector<std::vector<std::pair<std::string, std::string>>> items (cols.size ());
		std::vector<std::map<std::string, std::string>> names (cols.size ());
		for (size_t i = 0; i < cols.size (); i++) { items[i] = list_items (*cols[i], LIST_MAX); for (auto &l : items[i]) names[i][l.first] = l.second; }
		// one control of a row (rid: the child's rowid, or « new »)
		auto control = [&] (size_t i, const std::string &rid, const std::string &raw, const std::string &shown)
		{
			const bm::Field &x = *cols[i];
			std::string fm = "s" + std::to_string (si) + "_" + rid, nm = "s" + std::to_string (i);
			if (!items[i].empty ())
			{
				fcgi_printf (r, "<select form=\"%s\" name=\"%s\" aria-label=\"%s\"><option value=\"\">\xE2\x80\x94</option>", fm.c_str (), nm.c_str (), H (x.name).c_str ());
				put_options (r, items[i], raw);
				fcgi_puts (r, "</select>");
			}
			else if (x.kind == bm::K_BOOL)
				fcgi_printf (r, "<input type=\"checkbox\" form=\"%s\" name=\"%s\" value=\"1\" aria-label=\"%s\"%s>", fm.c_str (), nm.c_str (), H (x.name).c_str (), raw == "1" ? " checked" : "");
			else
				fcgi_printf (r, "<input form=\"%s\" name=\"%s\" aria-label=\"%s\" value=\"%s\"%s>", fm.c_str (), nm.c_str (), H (x.name).c_str (),
					H (x.kind == bm::K_MONEY ? money_input (shown) : shown).c_str (), x.required ? " required" : "");
		};
		db_stmt *s;
		if (db_prepare (g_db.c, ("SELECT " + sel + " FROM " + bm::qi (ct.name) + " WHERE " + bm::qi (nd.link) + " = ?1 ORDER BY rowid LIMIT 500").c_str (), &s) == DB_OK)
		{
			bind_master (s, 1, m);
			while (db_step (s) == DB_ROW)
			{
				std::string rid = std::to_string (db_col_int (s, 0));
				fcgi_puts (r, "<tr>");
				for (size_t i = 0; i < cols.size (); i++)
				{
					int col = (int) i + 1;
					if (ed && sub_editable (*cols[i]))
					{
						fcgi_puts (r, "<td>");
						control (i, rid, db_col_type (s, col) == DB_NULL ? std::string () : bm::str_of (s, col), bm::show (cols[i]->kind, s, col));
						fcgi_puts (r, "</td>");
						continue;
					}
					bool named = names[i].count (bm::str_of (s, col)) > 0;
					fcgi_printf (r, "<td%s>%s</td>", numeric (*cols[i], named) ? " class=\"n\"" : "", H (cell_text (*cols[i], s, col, names[i])).c_str ());
				}
				if (ed)
				{
					std::string fm = "s" + std::to_string (si) + "_" + rid;
					fcgi_printf (r, "<td style=\"white-space:nowrap\"><button form=\"%s\" name=\"action\" value=\"subsave\">Enregistrer</button>", fm.c_str ());
					if (c.subDel) fcgi_printf (r, " <button form=\"%s\" class=\"danger\" name=\"action\" value=\"subdelete\" formnovalidate>Supprimer</button>", fm.c_str ());
					fcgi_puts (r, "</td>");
					c.rowForms.push_back ({ si, rid });
				}
				fcgi_puts (r, "</tr>");
			}
			db_finalize (s);
		}
		if (ed)		// (a new row: the child's defaults, the link set from this record)
		{
			fcgi_puts (r, "<tr>");
			for (size_t i = 0; i < cols.size (); i++)
			{
				if (!sub_editable (*cols[i])) { fcgi_puts (r, "<td></td>"); continue; }
				std::string d = cols[i]->dflt;
				if (d.size () >= 2 && d[0] == '\'') d = d.substr (1, d.size () - 2);
				else if (!d.empty () && !isdigit ((unsigned char) d[0]) && d[0] != '-') d.clear ();
				fcgi_puts (r, "<td>");
				control (i, "new", d, d);
				fcgi_puts (r, "</td>");
			}
			fcgi_printf (r, "<td><button form=\"s%d_new\" name=\"action\" value=\"subsave\">+ Ajouter</button></td></tr>", si);
			c.rowForms.push_back ({ si, "new" });
		}
		fcgi_puts (r, "</table></div></div>");
		return;
	}
	case bf::N_FIELD:
	{
		int k = 0;
		for (size_t i = 0; i < c.fields.size (); i++) if (c.fields[i] == &nd) k = (int) i;
		const bm::Field *x = c.field (nd.field);
		std::string label = nd.label ();
		if (bf::is_calc (nd) && nd.caption.empty ()) label = nd.field.substr (1);
		bool ed = c.editable (nd);
		auto tv = c.typed.find (k);
		std::string val = tv != c.typed.end () ? tv->second : bf::is_calc (nd) ? calc_value (c, nd) : c.shown[nd.field];
		std::string raw = tv != c.typed.end () ? tv->second : c.raw[nd.field];
		std::string id = "c" + std::to_string (k);
		fcgi_printf (r, "<div class=\"field\"><label for=\"%s\">%s</label>", id.c_str (), H (label).c_str ());
		if (!x && !bf::is_calc (nd)) { fcgi_puts (r, "<input readonly value=\"#Erreur\"></div>"); return; }
		std::vector<std::pair<std::string, std::string>> items;
		if (x && nd.control == bf::C_LIST) items = list_items (*x, LIST_MAX);
		bool list = !items.empty ();
		if (list)
		{
			std::string look;		// (a long list of records: searched by base.js, /lookup)
			if (ed && x->choices.empty () && items.size () > (size_t) LIST_SEARCH)
				look = " data-lookup=\"" + H (c.q->link ("Forms", c.real) + "/lookup/" + id) + "\"";
			fcgi_printf (r, "<select id=\"%s\" name=\"%s\"%s%s>", id.c_str (), id.c_str (), ed ? "" : " disabled", look.c_str ());
			fcgi_printf (r, "<option value=\"\">%s</option>", x->required ? "(choisir)" : "\xE2\x80\x94");
			put_options (r, items, raw);
			fcgi_puts (r, "</select>");
		}
		else if (x && x->kind == bm::K_BOOL)
			fcgi_printf (r, "<input type=\"checkbox\" id=\"%s\" name=\"%s\" value=\"1\"%s%s>", id.c_str (), id.c_str (), raw == "1" ? " checked" : "", ed ? "" : " disabled");
		else if (nd.control == bf::C_MEMO)
			fcgi_printf (r, "<textarea id=\"%s\" name=\"%s\"%s>%s</textarea>", id.c_str (), id.c_str (), ed ? "" : " readonly", H (val).c_str ());
		else
		{
			if (x && x->kind == bm::K_MONEY && tv == c.typed.end ()) val = money_input (val);
			fcgi_printf (r, "<input id=\"%s\" name=\"%s\" value=\"%s\"%s%s>", id.c_str (), id.c_str (), H (val).c_str (), ed ? "" : " readonly",
				x && x->required && ed ? " required" : "");
		}
		fcgi_puts (r, "</div>");
		return;
	}
	}
}
// a datasheet (§9.2, « formulaires continus en tableau paginé »): the form's fields, a page of the records, each a link to
// its record ; the one shown marked (split view)
static const long long PAGE = 50;
static void form_table (FCtx &c)
{
	fcgi_req *r = c.q->r;
	std::string self = c.q->link ("Forms", c.real);
	std::vector<const bf::Node *> cols;
	for (const bf::Node *nd : c.fields)
	{
		bool dup = false;
		for (const bf::Node *o : cols) if (o->field == nd->field) dup = true;
		if (!dup && !bf::is_calc (*nd) && c.field (nd->field)) cols.push_back (nd);
	}
	std::vector<std::map<std::string, std::string>> names (cols.size ());
	for (size_t i = 0; i < cols.size (); i++)
		if (cols[i]->control == bf::C_LIST) for (auto &l : list_items (*c.field (cols[i]->field), LIST_MAX)) names[i][l.first] = l.second;
	fcgi_puts (r, "<div style=\"overflow:auto;margin:0 0 16px\"><table><tr>");
	for (const bf::Node *nd : cols) fcgi_printf (r, "<th>%s</th>", H (nd->label ()).c_str ());
	fcgi_puts (r, "</tr>");
	std::string sql = std::string (c.src.query ? "SELECT NULL, *" : "SELECT rowid, *") + " FROM " + c.src.from () + c.where () + (c.src.query ? "" : " ORDER BY rowid")
		+ " LIMIT " + std::to_string (PAGE) + " OFFSET " + std::to_string (c.page * PAGE);
	db_stmt *s;
	if (db_prepare (g_db.c, sql.c_str (), &s) == DB_OK)
	{
		bind_params (s, c.src, c.pv);
		std::vector<int> at (cols.size (), -1);
		for (int k = 1; k < db_cols (s); k++) for (size_t i = 0; i < cols.size (); i++) if (cols[i]->field == db_col_name (s, k)) at[i] = k;
		for (long long row = c.page * PAGE; db_step (s) == DB_ROW; row++)
		{
			std::string href = c.src.query ? self + "?n=" + std::to_string (row + 1) + c.pq : self + "?id=" + std::to_string (db_col_int (s, 0));
			fcgi_printf (r, "<tr%s>", !c.listOnly && row == c.cur ? " class=\"cur\"" : "");
			for (size_t i = 0; i < cols.size (); i++)
			{
				const bm::Field &x = *c.field (cols[i]->field);
				std::string v = at[i] < 0 ? std::string () : cell_text (x, s, at[i], names[i]);
				bool named = at[i] >= 0 && names[i].count (bm::str_of (s, at[i])) > 0;
				if (i == 0) fcgi_printf (r, "<td><a href=\"%s\">%s</a></td>", H (href).c_str (), H (v.empty () ? "\xE2\x80\xBA" : v).c_str ());
				else fcgi_printf (r, "<td%s>%s</td>", numeric (x, named) ? " class=\"n\"" : "", H (v).c_str ());
			}
			fcgi_puts (r, "</tr>");
		}
		db_finalize (s);
	}
	fcgi_puts (r, "</table></div>");
	long long pages = (c.n + PAGE - 1) / PAGE;
	if (pages > 1)
	{
		// (a datasheet: ?page= ; a split view: the first record of that page)
		auto at = [&] (long long p) { return c.listOnly ? self + "?page=" + std::to_string (p + 1) + c.pq : self + "?n=" + std::to_string (p * PAGE + 1) + c.pq; };
		fcgi_puts (r, "<nav class=\"nav\">");
		if (c.page > 0) fcgi_printf (r, "<a class=\"btn\" href=\"%s\" data-nav=\"pprev\">\xE2\x97\x80 Page pr\xC3\xA9" "c\xC3\xA9" "dente</a>", H (at (c.page - 1)).c_str ());
		fcgi_printf (r, "<span>Page %lld sur %lld</span>", c.page + 1, pages);
		if (c.page + 1 < pages) fcgi_printf (r, "<a class=\"btn\" href=\"%s\" data-nav=\"pnext\">Page suivante \xE2\x96\xB6</a>", H (at (c.page + 1)).c_str ());
		fcgi_puts (r, "</nav>");
	}
}
static void form_page (FCtx &c)
{
	const Req &q = *c.q;
	fcgi_req *r = q.r;
	std::string self = q.link ("Forms", c.real);
	bool canAdd = !c.src.query && mode_allows (c.w.mode, OP_ADD) && c.f.allowAdd;
	bool canEdit = !c.src.query && mode_allows (c.w.mode, OP_EDIT) && c.f.allowEdit;
	bool canDel = !c.src.query && mode_allows (c.w.mode, OP_DELETE) && c.f.allowDelete;
	bool addOnly = c.w.mode == MD_ADD;
	if (c.isNew) c.ro = !canAdd; else c.ro = !canEdit;
	c.subEdit = canEdit && !c.isNew;
	c.subDel = c.subEdit && canDel;
	page_top (q, c.real);
	fcgi_printf (r, "<h1>%s</h1>", H (c.f.root.caption.empty () ? c.real : c.f.root.caption).c_str ());
	if (c.listOnly)		// (a datasheet: the table only ; a record opens on its own)
	{
		fcgi_puts (r, "<nav class=\"nav\">");
		fcgi_printf (r, "<span>%lld enregistrement%s</span>", c.n, c.n > 1 ? "s" : "");
		if (canAdd) fcgi_printf (r, "<a class=\"btn\" href=\"%s?new\">+ Nouveau</a>", H (self).c_str ());
		fcgi_puts (r, "</nav>");
		if (c.n == 0) fcgi_puts (r, "<p>Aucun enregistrement.</p>"); else form_table (c);
		page_end (q);
		return;
	}
	if (!addOnly)
	{
		long long last = c.n ? c.n - 1 : 0;
		auto at = [&] (long long k) { return self + "?n=" + std::to_string (k + 1) + c.pq; };
		fcgi_puts (r, "<nav class=\"nav\">");
		if (c.f.view == bf::V_DATASHEET) fcgi_printf (r, "<a class=\"btn\" href=\"%s\">\xE2\x98\xB0 Liste</a>", H (self + "?page=" + std::to_string ((c.isNew ? last : c.cur) / PAGE + 1) + c.pq).c_str ());
		fcgi_printf (r, "<a class=\"btn\" href=\"%s\" data-nav=\"first\">\xE2\x87\xA4</a><a class=\"btn\" href=\"%s\" data-nav=\"prev\">\xE2\x97\x80</a>", H (at (0)).c_str (), H (at (c.cur > 0 ? c.cur - 1 : 0)).c_str ());
		if (c.isNew) fcgi_printf (r, "<span>Nouveau (%lld)</span>", c.n); else fcgi_printf (r, "<span>%lld sur %lld</span>", c.cur + 1, c.n);
		fcgi_printf (r, "<a class=\"btn\" href=\"%s\" data-nav=\"next\">\xE2\x96\xB6</a><a class=\"btn\" href=\"%s\" data-nav=\"last\">\xE2\x87\xA5</a>", H (at (c.cur + 1 < c.n ? c.cur + 1 : last)).c_str (), H (at (last)).c_str ());
		if (canAdd) fcgi_printf (r, "<a class=\"btn\" href=\"%s?new\">+ Nouveau</a>", H (self).c_str ());
		fcgi_puts (r, "</nav>");
		if (c.f.view == bf::V_SPLIT && c.n > 0) { c.page = (c.isNew ? last : c.cur) / PAGE; form_table (c); }
	}
	if (!c.notice.empty ()) fcgi_printf (r, "<p class=\"err ok\">%s</p>", H (c.notice).c_str ());
	if (!c.error.empty ()) fcgi_printf (r, "<p class=\"err\">\xE2\x9A\xA0 %s</p>", H (c.error).c_str ());
	if (!c.isNew && c.n == 0) { fcgi_puts (r, "<p>Aucun enregistrement.</p>"); page_end (q); return; }
	fcgi_printf (r, "<form method=\"post\" action=\"%s\">", H (self).c_str ());
	fcgi_csrf_field (r);
	fcgi_printf (r, "<input type=\"hidden\" name=\"id\" value=\"%s\">", c.isNew ? "new" : std::to_string (c.rowid).c_str ());
	form_node (c, c.f.root, 0);
	fcgi_puts (r, "<div class=\"bar\">");
	if (!c.ro) fcgi_puts (r, "<button class=\"main\" name=\"action\" value=\"save\">Enregistrer</button>");
	if (!c.ro && !c.isNew) fcgi_printf (r, "<a class=\"btn\" href=\"%s?id=%lld\">Annuler les changements</a>", H (self).c_str (), c.rowid);
	if (canDel && !c.isNew) fcgi_puts (r, "<button class=\"danger\" name=\"action\" value=\"delete\" formnovalidate>Supprimer</button>");
	fcgi_puts (r, "</div></form>");
	for (auto &rf : c.rowForms)		// (the subforms' rows: a form each, outside the record's: forms do not nest)
	{
		fcgi_printf (r, "<form id=\"s%d_%s\" method=\"post\" action=\"%s\" hidden>", rf.first, rf.second.c_str (), H (self).c_str ());
		fcgi_csrf_field (r);
		fcgi_printf (r, "<input type=\"hidden\" name=\"id\" value=\"%lld\"><input type=\"hidden\" name=\"sub\" value=\"%d\"><input type=\"hidden\" name=\"rid\" value=\"%s\"></form>",
			c.rowid, rf.first, rf.second.c_str ());
	}
	page_end (q);
}
static void form_get (const Req &q, const std::string &real, const WebPub &w)
{
	FCtx c;
	if (!form_load (c, q, real, w)) return;
	if (!params (q, c.src, real, c.pv)) return;
	if (c.src.query) for (size_t i = 0; i < c.src.b.params.size () && i < c.pv.size (); i++) c.pq += "&" + U (c.src.b.params[i]) + "=" + U (c.pv[i]);
	form_count (c);
	long long id;
	if (w.mode != MD_ADD && c.f.view == bf::V_DATASHEET && !q.has_q ("new") && !q.has_q ("id") && !q.has_q ("n"))
	{
		if (!mode_allows (w.mode, OP_READ)) { not_found (q); return; }
		long long p = 1;
		if (int_of (q.q ("page"), p)) p = p < 1 ? 1 : p;
		long long pages = (c.n + PAGE - 1) / PAGE;
		c.page = pages && p > pages ? pages - 1 : p - 1;
		c.listOnly = true;
		form_page (c);
		return;
	}
	if (w.mode == MD_ADD || q.has_q ("new")) { c.isNew = true; c.cur = c.n; if (q.has_q ("ok")) c.notice = "Enregistr\xC3\xA9, merci."; }
	else if (!c.src.query && int_of (q.q ("id"), id))
	{
		// (its rank among the form's records ; outside the filter: not found)
		db_stmt *s;
		c.cur = -1;
		if (db_prepare (g_db.c, ("SELECT (SELECT count(*) FROM " + c.src.from () + c.where () + (c.f.filter.empty () ? " WHERE" : " AND") + " rowid < ?1), "
			"EXISTS (SELECT 1 FROM " + c.src.from () + c.where () + (c.f.filter.empty () ? " WHERE" : " AND") + " rowid = ?1)").c_str (), &s) == DB_OK)
		{
			db_bind_int (s, 1, id);
			if (db_step (s) == DB_ROW && db_col_int (s, 1)) c.cur = db_col_int (s, 0);
			db_finalize (s);
		}
		if (c.cur < 0) { not_found (q); return; }
	}
	else if (int_of (q.q ("n"), id)) c.cur = id < 1 ? 0 : id - 1 >= c.n ? (c.n ? c.n - 1 : 0) : id - 1;
	if (!mode_allows (w.mode, OP_READ) && !c.isNew) { not_found (q); return; }
	form_fetch (c);
	form_page (c);
}
static std::string db_message (const std::string &e, const std::string &field)
{
	std::string m = g_db.message_for (e);
	if (e.find ("NOT NULL") != std::string::npos) { size_t d = e.rfind ('.'); m = "Ce champ est obligatoire : " + (d != std::string::npos ? e.substr (d + 1) : e); }
	if (e.find ("FOREIGN KEY") != std::string::npos) m = "Une valeur ne correspond \xC3\xA0 aucun enregistrement de la table li\xC3\xA9" "e.";
	(void) field;
	return m.empty () ? e : m;
}
// a subform's row (the record id, its parent, is in the form's filter and may be changed: checked by form_post): saved,
// added (the link set from the parent), or deleted (the mode allows it) ; only a row of this parent, only the subform's
// columns that may be changed
static void sub_post (FCtx &c, long long id, bool del)
{
	const Req &q = *c.q;
	std::string self = q.link ("Forms", c.real);
	long long k;
	if (!int_of (q.f ("sub"), k) || k < 0 || k >= (long long) c.subs.size ()) { problem_page (q, 400, c.real, "Sous-formulaire inconnu."); return; }
	const bf::Node &nd = *c.subs[k];
	std::string m = c.raw[nd.master];
	bm::Table ct;
	if (m.empty () || !g_db.read_table (nd.table, ct)) { not_found (q); return; }
	std::vector<const bm::Field *> cols = sub_cols (nd, ct);
	std::string srid = q.f ("rid");
	bool add = srid == "new";
	long long rid = -1;
	if (!add && !int_of (srid, rid)) { problem_page (q, 400, c.real, "Ligne inconnue."); return; }
	if (del && (add || !(mode_allows (c.w.mode, OP_DELETE) && c.f.allowDelete))) { not_found (q); return; }
	std::string T = bm::qi (ct.name), L = bm::qi (nd.link);
	if (db_begin (g_db.c, DB_IMMEDIATE) != DB_OK) { problem_page (q, 503, c.real, "La base est occup\xC3\xA9" "e : r\xC3\xA9" "essayez dans un moment."); return; }
	std::string err, sql;
	std::vector<std::pair<const bm::Field *, std::string>> wr;
	if (del) sql = "DELETE FROM " + T + " WHERE rowid = ?1 AND " + L + " = ?2";
	else
	{
		// (the row as it is: a value not changed is not written again)
		std::map<std::string, std::string> raw, shown;
		if (!add)
		{
			std::string sel;
			for (const bm::Field *x : cols) sel += (sel.empty () ? "" : ", ") + bm::qi (x->name);
			db_stmt *s;
			bool found = false;
			if (!sel.empty () && db_prepare (g_db.c, ("SELECT " + sel + " FROM " + T + " WHERE rowid = ?1 AND " + L + " = ?2").c_str (), &s) == DB_OK)
			{
				db_bind_int (s, 1, rid);
				bind_master (s, 2, m);
				if (db_step (s) == DB_ROW)
				{
					found = true;
					for (size_t i = 0; i < cols.size (); i++)
					{
						raw[cols[i]->name] = db_col_type (s, (int) i) == DB_NULL ? std::string () : bm::str_of (s, (int) i);
						shown[cols[i]->name] = bm::show (cols[i]->kind, s, (int) i);
					}
				}
				db_finalize (s);
			}
			if (!found) { db_rollback (g_db.c); not_found (q); return; }
		}
		for (size_t i = 0; i < cols.size (); i++)
		{
			const bm::Field &x = *cols[i];
			if (!sub_editable (x)) continue;
			std::string nm = "s" + std::to_string (i);
			bool list = !list_items (x, 1).empty ();
			std::string v = x.kind == bm::K_BOOL && !list ? (q.has_f (nm.c_str ()) ? "1" : "0") : q.f (nm.c_str ());
			std::string before = x.kind == bm::K_BOOL || list ? raw[x.name] : shown[x.name];
			if (x.kind == bm::K_MONEY) before = money_input (before);
			if (!add && v == before) continue;
			wr.push_back ({ &x, v });
		}
		if (add)
		{
			std::string names = L, qs = "?1";
			for (size_t i = 0; i < wr.size (); i++) { names += ", " + bm::qi (wr[i].first->name); qs += ", ?" + std::to_string (i + 2); }
			sql = "INSERT INTO " + T + " (" + names + ") VALUES (" + qs + ")";
		}
		else if (!wr.empty ())
		{
			sql = "UPDATE " + T + " SET ";
			for (size_t i = 0; i < wr.size (); i++) sql += (i ? ", " : "") + bm::qi (wr[i].first->name) + " = ?" + std::to_string (i + 1);
			sql += " WHERE rowid = ?" + std::to_string (wr.size () + 1) + " AND " + L + " = ?" + std::to_string (wr.size () + 2);
		}
	}
	if (!sql.empty ())
	{
		db_stmt *s;
		int rc = db_prepare (g_db.c, sql.c_str (), &s);
		if (rc == DB_OK)
		{
			int at = 1;
			if (del) { db_bind_int (s, 1, rid); bind_master (s, 2, m); }
			else
			{
				if (add) bind_master (s, at++, m);
				for (size_t i = 0; i < wr.size () && err.empty (); i++, at++)
				{
					std::string e;
					if (!bm::bind_typed (s, at, wr[i].first->kind, wr[i].second, e)) err = wr[i].first->name + " : " + e;
				}
				if (!add) { db_bind_int (s, at++, rid); bind_master (s, at, m); }
			}
			rc = err.empty () ? db_step (s) : DB_ERROR;
			db_finalize (s);
		}
		if (err.empty () && rc != DB_DONE)
		{
			std::string e = db_error (g_db.c);
			err = del && e.find ("FOREIGN KEY") != std::string::npos ? "Des enregistrements d'une autre table pointent vers cette ligne : elle ne peut pas \xC3\xAAtre supprim\xC3\xA9" "e." : db_message (e, "");
		}
		if (err.empty () && !add && db_changes (g_db.c) == 0) { db_rollback (g_db.c); not_found (q); return; }
	}
	if (!err.empty ())
	{
		db_rollback (g_db.c);
		c.error = (nd.caption.empty () ? nd.table : nd.caption) + " : " + err;
		form_page (c);
		return;
	}
	db_commit (g_db.c);
	fcgi_status (q.r, 303);
	fcgi_header (q.r, "Location", (self + "?id=" + std::to_string (id)).c_str ());
}
static void form_post (const Req &q, const std::string &real, const WebPub &w)
{
	FCtx c;
	if (!form_load (c, q, real, w)) return;
	if (c.src.query) { problem_page (q, 405, real, "Ce formulaire est en lecture seule."); return; }
	std::string action = q.f ("action"), sid = q.f ("id");
	long long id = -1;
	bool isNew = sid == "new";
	if (!isNew && !int_of (sid, id)) { problem_page (q, 400, real, "Enregistrement inconnu."); return; }
	std::string self = q.link ("Forms", real);
	std::string inFilter = c.f.filter.empty () ? std::string () : " AND (" + c.f.filter + ")";
	if (action == "delete")
	{
		if (isNew || !mode_allows (w.mode, OP_DELETE) || !c.f.allowDelete) { not_found (q); return; }
		db_stmt *s;
		int rc = DB_ERROR;
		if (db_prepare (g_db.c, ("DELETE FROM " + bm::qi (c.f.source) + " WHERE rowid = ?1" + inFilter).c_str (), &s) == DB_OK)
		{
			db_bind_int (s, 1, id);
			rc = db_step (s);
			db_finalize (s);
		}
		if (rc != DB_DONE)
		{
			std::string e = db_error (g_db.c);
			problem_page (q, (rc & 0xFF) == DB_BUSY ? 503 : 409, real, e.find ("FOREIGN KEY") != std::string::npos ?
				"Des enregistrements d'une autre table pointent vers celui-ci : il ne peut pas \xC3\xAAtre supprim\xC3\xA9." : db_message (e, ""));
			return;
		}
		if (db_changes (g_db.c) == 0) { not_found (q); return; }
		fcgi_status (q.r, 303);
		fcgi_header (q.r, "Location", self.c_str ());
		return;
	}
	bool sub = action == "subsave" || action == "subdelete";
	if (sub && isNew) { not_found (q); return; }
	if (isNew ? !(mode_allows (w.mode, OP_ADD) && c.f.allowAdd) : !(mode_allows (w.mode, OP_EDIT) && c.f.allowEdit)) { not_found (q); return; }
	// the record as it is (a field not changed is not written again: a date-time keeps its seconds)
	form_count (c);
	if (!isNew)
	{
		db_stmt *s;
		c.cur = -1;
		if (db_prepare (g_db.c, ("SELECT (SELECT count(*) FROM " + c.src.from () + c.where () + (c.f.filter.empty () ? " WHERE" : " AND") + " rowid < ?1), EXISTS (SELECT 1 FROM "
			+ bm::qi (c.f.source) + " WHERE rowid = ?1" + inFilter + ")").c_str (), &s) == DB_OK)
		{
			db_bind_int (s, 1, id);
			if (db_step (s) == DB_ROW && db_col_int (s, 1)) c.cur = db_col_int (s, 0);
			db_finalize (s);
		}
		if (c.cur < 0) { not_found (q); return; }
		form_fetch (c);
	}
	else { c.isNew = true; c.cur = c.n; form_fetch (c); }
	if (sub) { sub_post (c, id, action == "subdelete"); return; }
	c.ro = false;
	std::vector<std::pair<const bf::Node *, std::string>> wr;
	for (size_t k = 0; k < c.fields.size (); k++)
	{
		const bf::Node &nd = *c.fields[k];
		if (!c.editable (nd)) continue;
		const bm::Field *x = c.field (nd.field);
		std::string nm = "c" + std::to_string (k);
		std::string v = x->kind == bm::K_BOOL && !(nd.control == bf::C_LIST) ? (q.has_f (nm.c_str ()) ? "1" : "0") : q.f (nm.c_str ());
		c.typed[(int) k] = v;
		std::string before = x->kind == bm::K_BOOL || nd.control == bf::C_LIST ? c.raw[nd.field] : c.shown[nd.field];
		if (x->kind == bm::K_MONEY) { std::string o; for (char ch : before) if ((ch >= '0' && ch <= '9') || ch == ',' || ch == '-') o += ch; before = o; }
		if (!isNew && v == before) continue;
		bool dup = false;
		for (auto &p : wr) if (p.first->field == nd.field) dup = true;	// (a field twice in the tree: once)
		if (!dup) wr.push_back ({ &nd, v });
	}
	if (wr.empty () && !isNew)
	{
		fcgi_status (q.r, 303);
		fcgi_header (q.r, "Location", (self + "?id=" + std::to_string (id)).c_str ());
		return;
	}
	std::string sql;
	if (isNew)
	{
		std::string names, qs;
		for (size_t i = 0; i < wr.size (); i++) { names += (i ? ", " : "") + bm::qi (wr[i].first->field); qs += (i ? ", ?" : "?") + std::to_string (i + 1); }
		sql = wr.empty () ? "INSERT INTO " + bm::qi (c.f.source) + " DEFAULT VALUES" : "INSERT INTO " + bm::qi (c.f.source) + " (" + names + ") VALUES (" + qs + ")";
	}
	else
	{
		sql = "UPDATE " + bm::qi (c.f.source) + " SET ";
		for (size_t i = 0; i < wr.size (); i++) sql += (i ? ", " : "") + bm::qi (wr[i].first->field) + " = ?" + std::to_string (i + 1);
		sql += " WHERE rowid = ?" + std::to_string (wr.size () + 1) + inFilter;
	}
	// one transaction, IMMEDIATE (the app holding the base: DBKit waits 5 s, then 503)
	if (db_begin (g_db.c, DB_IMMEDIATE) != DB_OK) { problem_page (q, 503, real, "La base est occup\xC3\xA9" "e (ouverte en cr\xC3\xA9" "ation dans Base ?) : r\xC3\xA9" "essayez dans un moment."); return; }
	db_stmt *s;
	std::string err;
	int rc = db_prepare (g_db.c, sql.c_str (), &s);
	if (rc == DB_OK)
	{
		for (size_t i = 0; i < wr.size () && err.empty (); i++)
		{
			std::string e;
			const bm::Field *x = c.field (wr[i].first->field);
			if (!bm::bind_typed (s, (int) i + 1, x->kind, wr[i].second, e)) err = wr[i].first->label () + " : " + e;
		}
		if (!isNew) db_bind_int (s, (int) wr.size () + 1, id);
		rc = err.empty () ? db_step (s) : DB_ERROR;
		db_finalize (s);
	}
	if (err.empty () && rc != DB_DONE) err = db_message (db_error (g_db.c), "");
	if (err.empty () && !isNew && db_changes (g_db.c) == 0) { db_rollback (g_db.c); not_found (q); return; }
	if (!err.empty ())
	{
		db_rollback (g_db.c);
		c.error = err;
		form_page (c);
		return;
	}
	long long nid = isNew ? db_last_id (g_db.c) : id;
	db_commit (g_db.c);
	fcgi_status (q.r, 303);
	std::string loc = w.mode == MD_ADD ? self + "?new&ok=1" : self + "?id=" + std::to_string (nid);
	fcgi_header (q.r, "Location", loc.c_str ());
}

// ---- the search of a list: /Forms/<nom>/lookup/c<k>?q=Dup (JSON, for base.js) -------------------------------------------------
static std::string J (const std::string &s)		// (a JSON string)
{
	std::string o = "\"";
	for (unsigned char ch : s)
		if (ch == '"' || ch == '\\') { o += '\\'; o += (char) ch; }
		else if (ch < 0x20) { char b[8]; snprintf (b, sizeof b, "\\u%04x", ch); o += b; }
		else o += (char) ch;
	return o + "\"";
}
static std::string fold (const std::string &s)		// (case ignored: ASCII and the accented letters of Latin-1, in UTF-8)
{
	std::string o;
	for (size_t i = 0; i < s.size (); i++)
	{
		unsigned char ch = (unsigned char) s[i];
		if (ch == 0xC3 && i + 1 < s.size () && (unsigned char) s[i + 1] >= 0x80 && (unsigned char) s[i + 1] <= 0x9E && (unsigned char) s[i + 1] != 0x97)
			{ o += (char) 0xC3; o += (char) (s[i + 1] + 0x20); i++; }
		else o += (char) tolower (ch);
	}
	return o;
}
static void lookup (const Req &q, const std::string &real, const WebPub &w, const std::string &ctl)
{
	FCtx c;
	if (!form_load (c, q, real, w)) return;
	long long k;
	if (ctl.size () < 2 || ctl[0] != 'c' || !int_of (ctl.substr (1), k) || k < 0 || k >= (long long) c.fields.size ()) { not_found (q); return; }
	const bf::Node &nd = *c.fields[k];
	const bm::Field *x = c.field (nd.field);
	if (!x || nd.control != bf::C_LIST) { not_found (q); return; }
	std::vector<std::pair<std::string, std::string>> items = list_items (*x, 1000000);
	std::string want = fold (q.q ("q")), out = "[";
	int n = 0;
	for (auto &it : items)
	{
		const std::string &t = it.second.empty () ? it.first : it.second;
		if (!want.empty () && fold (t).find (want) == std::string::npos) continue;
		out += (n ? "," : "") + std::string ("{\"v\":") + J (it.first) + ",\"t\":" + J (t) + "}";
		if (++n == 50) break;
	}
	out += "]";
	fcgi_header (q.r, "Content-Type", "application/json; charset=utf-8");
	fcgi_header (q.r, "Cache-Control", "no-store");
	fcgi_write (q.r, out.data (), out.size ());
}
// base.js: optional (the pages work without it) ; a search box above a long list, a warning when leaving a record
// changed and not saved, Ctrl+S to save, Alt+Page up / down for the previous / next record
static const char BASE_JS[] =
	"(function(){'use strict';\n"
	"document.querySelectorAll('select[data-lookup]').forEach(function(s){\n"
	" var d=document.createElement('div');d.style.cssText='display:grid;gap:4px';s.parentNode.insertBefore(d,s);\n"
	" var i=document.createElement('input');i.type='search';i.className='look';i.placeholder='Chercher\\u2026';i.setAttribute('aria-label','Chercher');\n"
	" d.appendChild(i);d.appendChild(s);var t,n=0;\n"
	" i.addEventListener('input',function(){clearTimeout(t);t=setTimeout(function(){var me=++n;\n"
	"  fetch(s.dataset.lookup+'?q='+encodeURIComponent(i.value),{credentials:'same-origin'}).then(function(r){return r.json()}).then(function(a){\n"
	"   if(me!==n)return;var cur=s.value,keep=s.selectedIndex>0?s.options[s.selectedIndex]:null,has=false;\n"
	"   while(s.options.length>1)s.remove(1);\n"
	"   a.forEach(function(o){var e=new Option(o.t,o.v);if(o.v===cur){e.selected=true;has=true}s.add(e)});\n"
	"   if(keep&&!has){s.add(keep,1);keep.selected=true}\n"
	"  }).catch(function(){})},200)});\n"
	"});\n"
	"var dirty=false;\n"
	"function mark(e){if(e.target.classList&&e.target.classList.contains('look'))return;if(e.target.closest&&e.target.closest('header'))return;dirty=true}\n"
	"document.addEventListener('input',mark);document.addEventListener('change',mark);\n"
	"document.addEventListener('submit',function(){dirty=false},true);\n"
	"window.addEventListener('beforeunload',function(e){if(dirty){e.preventDefault();e.returnValue=''}});\n"
	"document.addEventListener('keydown',function(e){\n"
	" if((e.ctrlKey||e.metaKey)&&(e.key==='s'||e.key==='S')){var b=document.querySelector('main button[value=save]');if(b){e.preventDefault();b.click()}}\n"
	" if(e.altKey&&(e.key==='PageDown'||e.key==='PageUp')){var a=document.querySelector(e.key==='PageDown'?'a[data-nav=next]':'a[data-nav=prev]');if(a){e.preventDefault();location.href=a.href}}\n"
	"});\n"
	"})();\n";

// ---- reports ----------------------------------------------------------------------------------------------------------------
static void report_pdf (fcgi_req *r, const bf::Report &rep, const std::vector<bf::RPage> &pages)
{
	pdfw::Writer w;
	w.info (rep.name.c_str (), 0, 0, "Base (Korin OS)");
	int fid[4] = { -2, -2, -2, -2 };
	for (const bf::RPage &pg : pages)
	{
		w.begin_page (rep.pageW, rep.pageH);
		for (const bf::ROp &o : pg.ops)
		{
			if (o.kind == bf::RO_LINE || o.kind == bf::RO_FRAME)
			{
				float l[4] = { o.x, o.y, o.x + o.w, o.y + o.h };
				float f[10] = { o.x, o.y, o.x + o.w, o.y, o.x + o.w, o.y + o.h, o.x, o.y + o.h, o.x, o.y };
				unsigned char vl[2] = { 0, 1 }, vf[5] = { 0, 1, 1, 1, 1 };
				if (o.kind == bf::RO_LINE) w.path_ex (l, vl, 2, o.rgb, o.lw, 0, 0, false); else w.path_ex (f, vf, 5, o.rgb, o.lw, 0, 0, false);
				continue;
			}
			int face = (o.bold ? 1 : 0) + (o.italic ? 2 : 0);
			const bf::Ttf &t = g_ttf[face];
			if (fid[face] == -2) fid[face] = t.ok () ? w.add_font (t.data.data (), (unsigned) t.data.size ()) : -1;
			if (fid[face] < 0) continue;
			float x = o.x;
			for (size_t i = 0; i < o.s.size ();)
			{
				unsigned cp = bf::Ttf::next_cp (o.s, i), g = t.gid (cp);
				if (cp != ' ' && cp != 0xA0) w.glyph (fid[face], o.size, x, o.base, g, cp, o.rgb, false, false);
				x += (float) t.advance (g) * o.size / (float) t.upem;
			}
		}
		w.end_page ();
	}
	unsigned n = 0;
	unsigned char *pdf = w.finish (&n);
	fcgi_header (r, "Content-Type", "application/pdf");
	std::string disp = "inline; filename=\"" + U (rep.name) + ".pdf\"";
	fcgi_header (r, "Content-Disposition", disp.c_str ());
	if (pdf && n) fcgi_write (r, pdf, n);
	delete[] pdf;
}
static void report_html (const Req &q, const std::string &real, const bf::Report &rep, const std::vector<bf::RPage> &pages, const WebPub &w, bool hasParams)
{
	fcgi_req *r = q.r;
	page_top (q, real);
	std::string self = q.link ("Reports", real);
	char qs[2048] = "";
	const char *qsv = fcgi_param (r, "QUERY_STRING");
	if (qsv && *qsv) snprintf (qs, sizeof qs, "?%s", qsv);
	fcgi_printf (r, "<div class=\"bar\" style=\"margin:0 0 16px\"><b style=\"font-size:20px;margin-right:12px\">%s</b>", H (real).c_str ());
	if (w.pdf) fcgi_printf (r, "<a class=\"btn\" href=\"%s.pdf%s\">PDF</a>", H (self).c_str (), H (qs).c_str ());
	fcgi_puts (r, "<button onclick=\"print()\">Imprimer</button>");
	if (w.csv) fcgi_printf (r, "<a class=\"btn\" href=\"%s.csv%s\">CSV</a>", H (self).c_str (), H (qs).c_str ());
	if (hasParams) fcgi_printf (r, "<a class=\"btn\" href=\"%s\">Changer les param\xC3\xA8tres</a>", H (self).c_str ());
	fcgi_puts (r, "</div><div class=\"sheets\">");
	for (const bf::RPage &pg : pages)
	{
		fcgi_printf (r, "<div class=\"sheet\" style=\"width:%.1fpt;height:%.1fpt\">", rep.pageW, rep.pageH);
		for (const bf::ROp &o : pg.ops)
		{
			char col[8]; snprintf (col, sizeof col, "%06X", o.rgb & 0xFFFFFF);
			if (o.kind == bf::RO_LINE)
			{
				if (o.h == 0) fcgi_printf (r, "<i style=\"left:%.1fpt;top:%.1fpt;width:%.1fpt;border-top:%.2fpt solid #%s\"></i>", o.x, o.y - o.lw / 2, o.w, o.lw, col);
				else if (o.w == 0) fcgi_printf (r, "<i style=\"left:%.1fpt;top:%.1fpt;height:%.1fpt;border-left:%.2fpt solid #%s\"></i>", o.x - o.lw / 2, o.y, o.h, o.lw, col);
				continue;
			}
			if (o.kind == bf::RO_FRAME)
			{
				fcgi_printf (r, "<i style=\"left:%.1fpt;top:%.1fpt;width:%.1fpt;height:%.1fpt;border:%.2fpt solid #%s\"></i>", o.x, o.y, o.w, o.h, o.lw, col);
				continue;
			}
			// (anchored in its control's box, as aligned: a wider font of the browser stays in its column)
			const char *al = o.align == bf::RA_RIGHT ? "right" : o.align == bf::RA_CENTER ? "center" : "left";
			float bx = o.bw > 0 ? o.bx : o.x, bw = o.bw > 0 ? o.bw : o.w;
			fcgi_printf (r, "<span style=\"left:%.1fpt;width:%.1fpt;text-align:%s;top:%.1fpt;font-size:%.1fpt;color:#%s%s%s\">%s</span>",
				bx, bw, al, o.base - o.size * bf::R_ASCENT, o.size, col, o.bold ? ";font-weight:bold" : "", o.italic ? ";font-style:italic" : "", H (o.s).c_str ());
		}
		fcgi_puts (r, "</div>");
	}
	fcgi_puts (r, "</div>");
	page_end (q);
}
static void report_csv (fcgi_req *r, const bf::Report &rep, ReportRun &rr)
{
	std::vector<const bf::RCtl *> cs;
	for (const bf::RCtl &c : rep.detail.ctls) if (c.kind == bf::R_TEXT) cs.push_back (&c);
	auto qv = [] (std::string v)
	{
		// (a formula for a spreadsheet: =, +, @, a tab, or - not followed by a number: an apostrophe before, it stays text)
		if (!v.empty () && (strchr ("=+@\t\r", v[0]) || (v[0] == '-' && !(v.size () > 1 && (isdigit ((unsigned char) v[1]) || v[1] == ','))))) v = "'" + v;
		if (v.find_first_of (";\"\n\r") == std::string::npos) return v;
		std::string o = "\"";
		for (char c : v) { if (c == '"') o += '"'; o += c; }
		return o + "\"";
	};
	std::string out = "\xEF\xBB\xBF";
	for (size_t i = 0; i < cs.size (); i++) out += (i ? ";" : "") + qv (cs[i]->text[0] == '=' ? cs[i]->text.substr (1) : cs[i]->text);
	out += "\r\n";
	int G = (int) rep.groups.size ();
	for (int row = 0; row < rr.rows (); row++)
	{
		bf::RScope sc { bf::RB_DETAIL, G - 1, row, row, row + 1, 1, 1 };
		for (size_t i = 0; i < cs.size (); i++) out += (i ? ";" : "") + qv (rr.value (*cs[i], sc));
		out += "\r\n";
	}
	fcgi_header (r, "Content-Type", "text/csv; charset=utf-8");
	std::string disp = "attachment; filename=\"" + U (rep.name) + ".csv\"";
	fcgi_header (r, "Content-Disposition", disp.c_str ());
	fcgi_write (r, out.data (), out.size ());
}
static void report (const Req &q, const std::string &real, const WebPub &w, const std::string &ext)
{
	if ((ext == "pdf" && !w.pdf) || (ext == "csv" && !w.csv)) { not_found (q); return; }
	bf::Report rep; rep.name = real;
	if (!bf::from_json (g_db.object_def ("report", real), rep)) { problem_page (q, 500, real, "La d\xC3\xA9" "finition de cet \xC3\xA9tat ne se lit pas."); return; }
	rep.name = real;
	FSource src = data_source (g_db, rep.source, rep.sourceQuery);
	if (!src.problem.empty ()) { problem_page (q, 500, real, src.problem); return; }
	ReportRun rr (g_db);
	rr.meas = measure;
	if (!params (q, src, real, rr.pvals)) return;
	if (!rr.load (rep)) { problem_page (q, 500, real, rr.problem); return; }
	if (ext == "csv") { report_csv (q.r, rep, rr); return; }
	std::vector<bf::RPage> pages = bf::layout_report (rep, rr);
	if (ext == "pdf") report_pdf (q.r, rep, pages);
	else report_html (q, real, rep, pages, w, src.query && !src.b.params.empty ());
}

// ---- the requests -----------------------------------------------------------------------------------------------------------
static void handle (fcgi_req *r)
{
	Req q;
	q.r = r;
	const char *v;
	q.pi = (v = fcgi_param (r, "PATH_INFO")) ? v : "";
	q.method = (v = fcgi_param (r, "REQUEST_METHOD")) ? v : "GET";
	q.user = (v = fcgi_param (r, "REMOTE_USER")) ? v : "";
	q.groups = (v = fcgi_param (r, "KORIN_GROUPS")) ? v : "";
	q.prefix = (v = fcgi_param (r, "SCRIPT_NAME")) ? v : "";
	if (!g_db.c)
	{
		if (!g_db.open (g_path, false)) g_openError = g_db.error;
		if (!g_db.c) { fcgi_log (r, "baseweb : %s : %s", g_path.c_str (), g_openError.c_str ()); problem_page (q, 503, "Base", "La base ne s'ouvre pas."); return; }
	}
	if (q.pi == "/base.js")
	{
		fcgi_header (r, "Content-Type", "text/javascript; charset=utf-8");
		fcgi_header (r, "Cache-Control", "max-age=3600");
		fcgi_write (r, BASE_JS, sizeof BASE_JS - 1);
		return;
	}
	if (q.pi.empty () || q.pi == "/") { list_page (q, true, true); return; }
	if (q.pi == "/Forms" || q.pi == "/Forms/") { list_page (q, true, false); return; }
	if (q.pi == "/Reports" || q.pi == "/Reports/") { list_page (q, false, true); return; }
	bool post = q.method == "POST";
	if (q.pi.compare (0, 7, "/Forms/") == 0)
	{
		std::string name = q.pi.substr (7), real, ctl;
		size_t lk = name.rfind ("/lookup/");
		if (lk != std::string::npos) { ctl = name.substr (lk + 8); name.resize (lk); }
		WebPub w;
		if (refused (q, object (q, "form", name, real, w))) return;
		if (lk != std::string::npos) { if (post) not_found (q); else lookup (q, real, w, ctl); }
		else if (post) form_post (q, real, w);
		else if (q.method == "GET" || q.method == "HEAD") form_get (q, real, w);
		else not_found (q);
		return;
	}
	if (q.pi.compare (0, 9, "/Reports/") == 0 && !post)
	{
		std::string name = q.pi.substr (9), real, ext;
		WebPub w;
		int cs = object (q, "report", name, real, w);
		if (cs == CS_HIDDEN && name.size () > 4 && (name.compare (name.size () - 4, 4, ".pdf") == 0 || name.compare (name.size () - 4, 4, ".csv") == 0))
		{
			ext = name.substr (name.size () - 3);
			cs = object (q, "report", name.substr (0, name.size () - 4), real, w);
		}
		if (refused (q, cs)) return;
		report (q, real, w, ext);
		return;
	}
	not_found (q);
}

int main ()
{
	// the base: db= of the handler's line (KORIN_HANDLER_ARGS, a path percent-encoded: a space is %20)
	const char *args = getenv ("KORIN_HANDLER_ARGS");
	std::string a = args ? args : "";
	for (size_t p = 0; p < a.size ();)
	{
		size_t e = a.find (' ', p);
		std::string t = a.substr (p, e == std::string::npos ? std::string::npos : e - p);
		if (t.compare (0, 3, "db=") == 0) g_path = unpct (t.substr (3));
		if (t.compare (0, 6, "fonts=") == 0) setenv ("BASEWEB_FONTS", unpct (t.substr (6)).c_str (), 1);	// (another font folder: the tests)
		if (e == std::string::npos) break;
		p = e + 1;
	}
	g_name = g_path;
	size_t sl = g_name.find_last_of ('/');
	if (sl != std::string::npos) g_name = g_name.substr (sl + 1);
	static const char *EXT[] = { ".base.db", ".sqlite3", ".sqlite", ".db" };
	for (const char *e : EXT) { size_t n = strlen (e); if (g_name.size () > n && g_name.compare (g_name.size () - n, n, e) == 0) { g_name.resize (g_name.size () - n); break; } }
	const char *fd = getenv ("BASEWEB_FONTS");
#if defined(__x86_64__)
	std::string dir = fd ? fd : "/res/fonts";
#else
	std::string dir = fd ? fd : "/fonts";
#endif
	static const char *FACE[4] = { "DejaVuSans", "DejaVuSans-Bold", "DejaVuSans-Oblique", "DejaVuSans-BoldOblique" };
	for (int i = 0; i < 4; i++) g_ttf[i].load (dir + "/" + FACE[i] + ".ttf");
	archivekit_kit_open ();			// (the PDF's streams deflated)
	fcgi_req *r;
	while (fcgi_accept (&r) == 0)
	{
		handle (r);
		fcgi_finish (r);
	}
	g_db.close ();
	return 0;
}
