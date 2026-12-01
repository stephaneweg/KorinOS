//
// dbforms.h -- the forms of Base (docs/etude/BASE-DE-DONNEES.md §6.1, §6.2): the model, its JSON (kept in the base's
// korin_objects, kind "form") and its layout. No UIKit, no DBKit here: the app draws a form with UIKit's widgets,
// baseweb (step 6) will write it as HTML, both from this same model.
//
// A form has no free positions (decision of 01/12, design question 14): it is a tree, as in LightSwitch. Groups lay
// their items out in rows (one under the other) or in columns (side by side, back to rows when the width is too
// small: the same form fits a window, a narrow window, a phone); the leaves are controls bound to the source's fields,
// labels, buttons (their actions: §6.5) and subforms (the records of a child table, as a grid).
//
// The layout is a pure function: the tree, a width and a way to measure text -> rectangles.
//
#ifndef _dbforms_h
#define _dbforms_h

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include <algorithm>

namespace bf {

// ---- a small JSON reader (the forms' definitions) -------------------------------------------------------------------
struct JV
{
	enum { NUL, BOOL, NUM, STR, ARR, OBJ } t = NUL;
	bool b = false;
	double n = 0;
	std::string s;
	std::vector<JV> a;
	std::vector<std::pair<std::string, JV>> o;
	const JV *get (const char *k) const { for (auto &p : o) if (p.first == k) return &p.second; return 0; }
	std::string str (const char *k, const char *d = "") const { const JV *v = get (k); return v && v->t == STR ? v->s : std::string (d); }
	int num (const char *k, int d = 0) const { const JV *v = get (k); return v && v->t == NUM ? (int) v->n : d; }
	bool flag (const char *k, bool d = false) const { const JV *v = get (k); return v && v->t == BOOL ? v->b : d; }
};
struct JParse
{
	const char *p, *e;
	bool ok = true;
	void ws () { while (p < e && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) p++; }
	static void utf8 (std::string &o, unsigned c)
	{
		if (c < 0x80) o += (char) c;
		else if (c < 0x800) { o += (char) (0xC0 | c >> 6); o += (char) (0x80 | (c & 63)); }
		else { o += (char) (0xE0 | c >> 12); o += (char) (0x80 | (c >> 6 & 63)); o += (char) (0x80 | (c & 63)); }
	}
	std::string string ()
	{
		std::string o;
		p++;
		while (p < e && *p != '"')
		{
			if (*p == '\\' && p + 1 < e)
			{
				p++;
				switch (*p)
				{
				case 'n': o += '\n'; break;
				case 't': o += '\t'; break;
				case 'r': o += '\r'; break;
				case 'b': o += '\b'; break;
				case 'f': o += '\f'; break;
				case 'u': { unsigned c = p + 4 < e ? (unsigned) strtoul (std::string (p + 1, 4).c_str (), 0, 16) : 0; utf8 (o, c); p += 4; break; }
				default: o += *p;
				}
				p++;
			}
			else o += *p++;
		}
		if (p >= e) { ok = false; return o; }
		p++;
		return o;
	}
	JV value (int depth = 0)
	{
		JV v;
		ws ();
		if (p >= e || depth > 64) { ok = false; return v; }
		if (*p == '{')
		{
			v.t = JV::OBJ; p++; ws ();
			if (p < e && *p == '}') { p++; return v; }
			while (ok && p < e)
			{
				ws ();
				if (p >= e || *p != '"') { ok = false; break; }
				std::string k = string ();
				ws ();
				if (p >= e || *p != ':') { ok = false; break; }
				p++;
				v.o.push_back ({ k, value (depth + 1) });
				ws ();
				if (p < e && *p == ',') { p++; continue; }
				if (p < e && *p == '}') { p++; break; }
				ok = false;
			}
		}
		else if (*p == '[')
		{
			v.t = JV::ARR; p++; ws ();
			if (p < e && *p == ']') { p++; return v; }
			while (ok && p < e)
			{
				v.a.push_back (value (depth + 1));
				ws ();
				if (p < e && *p == ',') { p++; continue; }
				if (p < e && *p == ']') { p++; break; }
				ok = false;
			}
		}
		else if (*p == '"') { v.t = JV::STR; v.s = string (); }
		else if (!strncmp (p, "true", 4)) { v.t = JV::BOOL; v.b = true; p += 4; }
		else if (!strncmp (p, "false", 5)) { v.t = JV::BOOL; p += 5; }
		else if (!strncmp (p, "null", 4)) p += 4;
		else { char *q; v.n = strtod (p, &q); if (q == p) ok = false; else { v.t = JV::NUM; p = q; } }
		return v;
	}
};
static bool json_parse (const std::string &s, JV &out)
{
	JParse j { s.data (), s.data () + s.size () };
	out = j.value ();
	j.ws ();
	return j.ok && j.p == j.e;
}
static std::string json_str (const std::string &s)
{
	std::string o = "\"";
	for (unsigned char c : s)
	{
		if (c == '"' || c == '\\') { o += '\\'; o += (char) c; }
		else if (c == '\n') o += "\\n";
		else if (c == '\t') o += "\\t";
		else if (c == '\r') o += "\\r";
		else if (c < 0x20) { char b[8]; snprintf (b, sizeof b, "\\u%04x", c); o += b; }
		else o += (char) c;
	}
	return o + "\"";
}

// ---- the model ------------------------------------------------------------------------------------------------------
enum NodeKind { N_ROWS, N_COLS, N_FIELD, N_LABEL, N_BUTTON, N_SUBFORM, NNODES };
static const char *NODE_KEYS[NNODES] = { "rows", "cols", "field", "label", "button", "subform" };
// A field whose name starts with « = » is calculated: an expression (§6.4, translate below), shown, never written.
// the control of a field: a text box, a long text, a list (a link to a table, a choice list), a box (yes/no)
enum Control { C_TEXT, C_MEMO, C_LIST, C_CHECK, NCONTROLS };
static const char *CONTROL_KEYS[NCONTROLS] = { "text", "memo", "list", "check" };
// what a button does (study §6.5): one action, or several in a row
enum ActionKind { A_NEW, A_SAVE, A_DELETE, A_FIRST, A_PREV, A_NEXT, A_LAST, A_OPEN_FORM, A_RUN_QUERY, A_MESSAGE, A_CLOSE, NACTIONS };
static const char *ACTION_KEYS[NACTIONS] = { "new", "save", "delete", "first", "previous", "next", "last", "open_form", "run_query", "message", "close" };
// how a form shows its records: one at a time, as a datasheet, or both (the list above, the record below)
enum View { V_SINGLE, V_DATASHEET, V_SPLIT, NVIEWS };
static const char *VIEW_KEYS[NVIEWS] = { "single", "datasheet", "split" };

static int key_index (const char *const *keys, int n, const std::string &k, int d) { for (int i = 0; i < n; i++) if (k == keys[i]) return i; return d; }

struct Action { int kind = A_SAVE; std::string arg; };	// arg: a form's or a query's name, a message

struct Node
{
	int kind = N_ROWS;
	std::string caption;		// a group's heading, a label's text, a button's text, a field's label ("" : the field's name)
	std::string field;		// N_FIELD
	int control = C_TEXT;		// N_FIELD
	bool locked = false;		// N_FIELD: shown, not changed
	int tab = 0;			// N_FIELD, N_BUTTON, N_SUBFORM: its rank in the tab order (0: the tree's order, after those ranked)
	std::vector<Action> actions;	// N_BUTTON
	std::string table, link, master;	// N_SUBFORM: the child table, its field that points here, this form's field it points to
	std::vector<std::string> fields;	// N_SUBFORM: the child's fields shown (empty: all but the link)
	int rows = 6;			// N_SUBFORM: the records shown
	std::vector<Node> items;	// N_ROWS, N_COLS
	bool group () const { return kind == N_ROWS || kind == N_COLS; }
	std::string label () const { return caption.empty () ? field : caption; }
};

struct Form
{
	std::string name;
	std::string source;		// a table (or a query: then read only)
	bool sourceQuery = false;
	std::string filter, sort;	// SQL, added to the source (WHERE, ORDER BY)
	int view = V_SINGLE;
	bool allowAdd = true, allowEdit = true, allowDelete = true;
	Node root;
};

// ---- JSON -----------------------------------------------------------------------------------------------------------
static void node_json (const Node &n, std::string &o)
{
	o += "{\"type\":" + json_str (NODE_KEYS[n.kind]);
	if (!n.caption.empty ()) o += ",\"caption\":" + json_str (n.caption);
	switch (n.kind)
	{
	case N_FIELD:
		o += ",\"field\":" + json_str (n.field) + ",\"control\":" + json_str (CONTROL_KEYS[n.control]);
		if (n.locked) o += ",\"locked\":true";
		if (n.tab) o += ",\"tab\":" + std::to_string (n.tab);
		break;
	case N_BUTTON:
		if (n.tab) o += ",\"tab\":" + std::to_string (n.tab);
		o += ",\"actions\":[";
		for (size_t i = 0; i < n.actions.size (); i++)
		{
			o += std::string (i ? "," : "") + "{\"do\":" + json_str (ACTION_KEYS[n.actions[i].kind]);
			if (!n.actions[i].arg.empty ()) o += ",\"arg\":" + json_str (n.actions[i].arg);
			o += "}";
		}
		o += "]";
		break;
	case N_SUBFORM:
		o += ",\"table\":" + json_str (n.table) + ",\"link\":" + json_str (n.link) + ",\"master\":" + json_str (n.master) + ",\"rows\":" + std::to_string (n.rows);
		if (n.tab) o += ",\"tab\":" + std::to_string (n.tab);
		if (!n.fields.empty ()) { o += ",\"fields\":["; for (size_t i = 0; i < n.fields.size (); i++) o += (i ? "," : "") + json_str (n.fields[i]); o += "]"; }
		break;
	case N_ROWS: case N_COLS:
		o += ",\"items\":[";
		for (size_t i = 0; i < n.items.size (); i++) { if (i) o += ","; node_json (n.items[i], o); }
		o += "]";
		break;
	}
	o += "}";
}
static std::string to_json (const Form &f)
{
	std::string o = "{\"version\":1,\"source\":" + json_str (f.source);
	if (f.sourceQuery) o += ",\"sourceQuery\":true";
	if (!f.filter.empty ()) o += ",\"filter\":" + json_str (f.filter);
	if (!f.sort.empty ()) o += ",\"sort\":" + json_str (f.sort);
	o += ",\"view\":" + json_str (VIEW_KEYS[f.view]);
	o += std::string (",\"allow\":\"") + (f.allowAdd ? "a" : "") + (f.allowEdit ? "e" : "") + (f.allowDelete ? "d" : "") + "\"";
	o += ",\"root\":";
	node_json (f.root, o);
	return o + "}";
}
static bool node_of (const JV &v, Node &n, int depth = 0)
{
	if (v.t != JV::OBJ || depth > 32) return false;
	n = Node ();
	n.kind = key_index (NODE_KEYS, NNODES, v.str ("type"), -1);
	if (n.kind < 0) return false;
	n.caption = v.str ("caption");
	n.field = v.str ("field");
	n.control = key_index (CONTROL_KEYS, NCONTROLS, v.str ("control", "text"), C_TEXT);
	n.locked = v.flag ("locked");
	n.tab = v.num ("tab");
	n.table = v.str ("table"); n.link = v.str ("link"); n.master = v.str ("master");
	n.rows = v.num ("rows", 6);
	if (const JV *a = v.get ("actions"))
		for (const JV &x : a->a)
		{
			int k = key_index (ACTION_KEYS, NACTIONS, x.str ("do"), -1);
			if (k >= 0) { Action ac; ac.kind = k; ac.arg = x.str ("arg"); n.actions.push_back (ac); }
		}
	if (const JV *a = v.get ("fields")) for (const JV &x : a->a) if (x.t == JV::STR) n.fields.push_back (x.s);
	if (const JV *a = v.get ("items"))
		for (const JV &x : a->a) { Node c; if (node_of (x, c, depth + 1)) n.items.push_back (c); }
	return true;
}
static bool from_json (const std::string &s, Form &f)
{
	JV v;
	if (!json_parse (s, v) || v.t != JV::OBJ) return false;
	std::string name = f.name;
	f = Form ();
	f.name = name;
	f.source = v.str ("source");
	f.sourceQuery = v.flag ("sourceQuery");
	f.filter = v.str ("filter");
	f.sort = v.str ("sort");
	f.view = key_index (VIEW_KEYS, NVIEWS, v.str ("view", "single"), V_SINGLE);
	std::string a = v.str ("allow", "aed");
	f.allowAdd = a.find ('a') != std::string::npos; f.allowEdit = a.find ('e') != std::string::npos; f.allowDelete = a.find ('d') != std::string::npos;
	const JV *r = v.get ("root");
	return r && node_of (*r, f.root) && f.root.group ();
}

// ---- the tree: walking, finding a node by its path ------------------------------------------------------------------
// A node's path: the indexes from the root ({} : the root, {0, 2} : the third item of the first item).
typedef std::vector<int> Path;
static Node *at (Node &root, const Path &p)
{
	Node *n = &root;
	for (int i : p) { if (!n->group () || i < 0 || i >= (int) n->items.size ()) return 0; n = &n->items[(size_t) i]; }
	return n;
}
// every node in order, with its depth and path (the designer's tree, the tab order)
template <class F> static void walk (const Node &n, F fn, Path &p, int depth = 0)
{
	fn (n, p, depth);
	if (n.group ())
		for (size_t i = 0; i < n.items.size (); i++) { p.push_back ((int) i); walk (n.items[i], fn, p, depth + 1); p.pop_back (); }
}
template <class F> static void walk (const Node &n, F fn) { Path p; walk (n, fn, p, 0); }

// ---- the layout ----------------------------------------------------------------------------------------------------
struct Rect { int x = 0, y = 0, w = 0, h = 0; };
struct Placed
{
	const Node *n;
	Path path;
	Rect label;		// a field's label, a group's heading, a label's text (w == 0: none)
	Rect ctl;		// the control: a field's box, a button, a subform's grid (w == 0: none)
	int size = 14;		// the label's text: its size, bold or not
	bool bold = false;
	Placed (const Node *node, const Path &p) : n (node), path (p) {}
};
struct Metrics
{
	int (*text_w) (const std::string &s, int px, bool bold, void *ctx) = 0;
	void *ctx = 0;
	int ctlH = 32;		// a text box, a list
	int memoH = 96;
	int rowH = 30;		// a subform's row (its header too)
	int gap = 12;		// between items of a group
	int colGap = 28;	// between columns
	int minCol = 300;	// narrower columns go back to rows
	int labelMax = 180;	// a label beside its control: at most this wide
	int sideMin = 320;	// narrower: the label above its control
	int tw (const std::string &s, int px, bool bold) const { return text_w ? text_w (s, px, bold, ctx) : (int) s.size () * px / 2; }
};

static int node_h (const Node &n, const Metrics &m)
{
	switch (n.control) { case C_MEMO: return m.memoH; case C_CHECK: return 28; default: return m.ctlH; }
}
static int button_w (const Node &n, const Metrics &m) { int w = m.tw (n.caption.empty () ? std::string ("Bouton") : n.caption, 14, false) + 36; return w < 96 ? 96 : w; }

static int lay (const Node &n, Path &path, int x, int y, int w, const Metrics &m, std::vector<Placed> &out, int labelW, bool top);

// A group's items: in rows, or in columns (equal widths) when each gets at least minCol; buttons side by side.
static int lay_group (const Node &n, Path &path, int x, int y, int w, const Metrics &m, std::vector<Placed> &out, bool top)
{
	int y0 = y;
	if (!n.caption.empty ())
	{
		Placed p { &n, path };
		int px = top ? 20 : 15;
		p.label = { x, y, w, top ? 34 : 28 }; p.size = px; p.bold = true;
		out.push_back (p);
		y += p.label.h + 4;
	}
	// the labels beside their controls: as wide as the longest of this group's fields (one column, like Access)
	int lw = 0;
	for (const Node &c : n.items) if (c.kind == N_FIELD && c.control != C_CHECK) { int t = m.tw (c.label (), 14, false) + 14; if (t > lw) lw = t; }
	for (const Node &c : n.items) if (c.kind == N_FIELD && c.control == C_CHECK) { int t = m.tw (c.label (), 14, false) + 14; if (t > lw) lw = t; }
	if (lw > m.labelMax) lw = m.labelMax;
	size_t k = n.items.size ();
	bool buttons = k > 0;
	for (const Node &c : n.items) if (c.kind != N_BUTTON) buttons = false;
	if (buttons)		// (a bar of buttons: their own widths, the next line when full)
	{
		int bx = x, rowH = 34, bottom = y;
		for (size_t i = 0; i < k; i++)
		{
			int bw = button_w (n.items[i], m);
			if (bw > w) bw = w;
			if (bx > x && bx + bw > x + w) { bx = x; y += rowH + 8; }
			path.push_back ((int) i);
			Placed p { &n.items[i], path };
			p.ctl = { bx, y, bw, rowH };
			out.push_back (p);
			path.pop_back ();
			bx += bw + 8;
			bottom = y + rowH;
		}
		return bottom - y0;
	}
	int cw = k ? (w - m.colGap * (int) (k - 1)) / (int) k : w;
	if (n.kind == N_COLS && k > 1 && cw >= m.minCol)
	{
		int bottom = y;
		for (size_t i = 0; i < k; i++)
		{
			path.push_back ((int) i);
			int h = lay (n.items[i], path, x + (int) i * (cw + m.colGap), y, cw, m, out, -1, false);
			path.pop_back ();
			if (y + h > bottom) bottom = y + h;
		}
		return bottom - y0;
	}
	for (size_t i = 0; i < k; i++)
	{
		if (i) y += m.gap;
		path.push_back ((int) i);
		y += lay (n.items[i], path, x, y, w, m, out, lw, false);
		path.pop_back ();
	}
	return y - y0;
}

// one node at (x, y), w wide -> its height. labelW: its group's labels' width (-1: its own)
static int lay (const Node &n, Path &path, int x, int y, int w, const Metrics &m, std::vector<Placed> &out, int labelW, bool top)
{
	if (n.group ()) return lay_group (n, path, x, y, w, m, out, top);
	Placed p { &n, path };
	switch (n.kind)
	{
	case N_FIELD:
	{
		int ch = node_h (n, m);
		if (labelW < 0) { labelW = m.tw (n.label (), 14, false) + 14; if (labelW > m.labelMax) labelW = m.labelMax; }
		if (w >= m.sideMin)
		{
			p.label = { x, y, labelW, ch };
			p.ctl = { x + labelW, y, w - labelW, ch };
			if (n.control == C_CHECK) p.ctl.w = 28;
			out.push_back (p);
			return ch;
		}
		p.label = { x, y, w, 20 };
		p.ctl = { x, y + 22, n.control == C_CHECK ? 28 : w, ch };
		out.push_back (p);
		return 22 + ch;
	}
	case N_LABEL:
	{
		p.label = { x, y, w, 24 };
		out.push_back (p);
		return 24;
	}
	case N_BUTTON:
	{
		int bw = button_w (n, m);
		p.ctl = { x, y, bw < w ? bw : w, 34 };
		out.push_back (p);
		return 34;
	}
	case N_SUBFORM:
	{
		int hh = 0;
		std::string t = n.caption.empty () ? n.table : n.caption;
		if (!t.empty ()) { p.label = { x, y, w, 26 }; p.bold = true; p.size = 14; hh = 30; }
		int rows = n.rows < 2 ? 2 : n.rows > 30 ? 30 : n.rows;
		p.ctl = { x, y + hh, w, m.rowH * (rows + 2) + 2 };	// (the header, the rows, the new record « * »)
		out.push_back (p);
		return hh + p.ctl.h;
	}
	}
	return 0;
}
// The whole form, w wide from (x, y) -> its height; out: every node placed (groups only when they have a heading).
static int layout (const Node &root, int x, int y, int w, const Metrics &m, std::vector<Placed> &out)
{
	out.clear ();
	Path p;
	return lay (root, p, x, y, w, m, out, -1, true);
}

// ---- expressions (study §6.4): written as in Access, translated to SQL, calculated by SQLite -------------------------
// « =[Prix]*[Quantité] », « =VraiFaux([Payé];"Oui";"Non") », « =Somme([Lignes].[Montant]) », « =Format([Date];"mmmm
// aaaa") » : a field of the record becomes a bound parameter (?N, its value as shown in the form, typed), a function
// of Access (French or English names) its SQLite form, an aggregate a sub-select on the form's records or on a
// subform's. The French way (« ; » between arguments, « 1,5 ») and the English one (« , », « 1.5 ») both read. The
// same translation serves the app, the web (step 6) and the reports (step 7): the same result everywhere.
struct ExprOut
{
	std::string sql;			// an SQL expression (SELECT <sql>)
	std::vector<std::string> params;	// ?first, ?first+1… : the record's fields, in order
	int first = 1;
	bool money = false;			// (a money field in it: the result shown in euros)
	std::string error;			// (why it does not translate: shown in the designer)
	// ?N for the record's field f (the same N each time it comes back)
	std::string param (const std::string &f)
	{
		for (size_t i = 0; i < params.size (); i++) if (params[i] == f) return "?" + std::to_string (first + (int) i);
		params.push_back (f);
		return "?" + std::to_string (first + (int) params.size () - 1);
	}
};
struct ExprEnv
{
	// the kind of the record's field f: -1 none, 0 a value, 1 money (in cents: shown /100)
	int (*field) (const std::string &f, void *ctx) = 0;
	// an aggregate's rows: table "" (the form's records) or a subform's table, a table of the base -> "FROM … [WHERE …]"
	// ("" : no such table) ; it may add the record's fields it needs (o.param)
	std::string (*from) (const std::string &table, ExprOut &o, void *ctx) = 0;
	// a column of those rows: -1 none, 0 a value, 1 money
	int (*column) (const std::string &table, const std::string &f, void *ctx) = 0;
	// (a report, dbreports.h) an aggregate over the records of a group, or of the whole report: func 0 Somme, 1
	// Moyenne, 2 Compte, 3 Min, 4 Max ; inner: the expression of one record (its SQL, its fields: ?1...) -> what stands
	// for its result in the outer expression (o.param of a name the app knows), "" : refused here. Without it, an
	// aggregate is a sub-select (forms: from).
	std::string (*aggregate) (int func, const ExprOut &inner, ExprOut &o, void *ctx) = 0;
	void *ctx = 0;
};

static bool is_calc (const Node &n) { return n.kind == N_FIELD && !n.field.empty () && n.field[0] == '='; }

struct ETok { enum { NUM, STR, DATE, REF, WORD, OP, LP, RP, SEP, END } t = END; std::string s, table; };

static std::string e_lower (const std::string &s)
{
	std::string o;
	for (size_t i = 0; i < s.size (); i++)
	{
		unsigned char c = (unsigned char) s[i];
		if (c == 0xC3 && i + 1 < s.size () && (unsigned char) s[i + 1] >= 0x80 && (unsigned char) s[i + 1] <= 0x9E && (unsigned char) s[i + 1] != 0x97)
		{ o += (char) c; o += (char) (s[i + 1] + 0x20); i++; }	// (À…Þ -> à…þ)
		else o += (char) tolower (c);
	}
	return o;
}

struct ETrans
{
	std::vector<ETok> tk;
	const ExprEnv *env;
	ExprOut *o;
	bool french = false;
	std::string err;
	// an aggregate being written: its rows' table (-> its columns instead of the record's parameters)
	bool agg = false; bool aggSet = false; std::string aggTable;

	bool lex (const std::string &s)
	{
		// (the French way: a « ; » outside the texts and the names)
		{
			bool q = false, b = false;
			for (char c : s) { if (c == '"' && !b) q = !q; else if (c == '[' && !q) b = true; else if (c == ']' && !q) b = false; else if (c == ';' && !q && !b) french = true; }
		}
		size_t i = 0, n = s.size ();
		int depth = 0;
		if (i < n && s[i] == '=') i++;
		while (i < n)
		{
			unsigned char c = (unsigned char) s[i];
			if (c == ' ' || c == '\t' || c == '\n' || c == '\r') { i++; continue; }
			ETok t;
			if (c == '[')
			{
				size_t e = s.find (']', i);
				if (e == std::string::npos) { err = "un [ sans son ]"; return false; }
				t.t = ETok::REF; t.s = s.substr (i + 1, e - i - 1); i = e + 1;
				if (i + 1 < n && (s[i] == '.' || s[i] == '!') && s[i + 1] == '[')
				{
					size_t e2 = s.find (']', i + 1);
					if (e2 == std::string::npos) { err = "un [ sans son ]"; return false; }
					t.table = t.s; t.s = s.substr (i + 2, e2 - i - 2); i = e2 + 1;
				}
				if (t.s.empty ()) { err = "un nom vide entre [ ]"; return false; }
			}
			else if (c == '"' || c == '\'')
			{
				t.t = ETok::STR; i++;
				for (;;)
				{
					if (i >= n) { err = "un texte sans son guillemet de fin"; return false; }
					if ((unsigned char) s[i] == c) { if (i + 1 < n && (unsigned char) s[i + 1] == c) { t.s += (char) c; i += 2; continue; } i++; break; }
					t.s += s[i++];
				}
			}
			else if (c == '#')
			{
				size_t e = s.find ('#', i + 1);
				if (e == std::string::npos) { err = "une date sans son # de fin"; return false; }
				std::string d = s.substr (i + 1, e - i - 1);
				int a = 0, b = 0, y = 0;
				if (sscanf (d.c_str (), "%d-%d-%d", &y, &a, &b) == 3 && y > 31) {}
				else if (sscanf (d.c_str (), "%d/%d/%d", &b, &a, &y) == 3) { if (y < 100) y += 2000; }
				else { err = "une date #jj/mm/aaaa# est attendue"; return false; }
				if (a < 1 || a > 12 || b < 1 || b > 31) { err = "une date #jj/mm/aaaa# est attendue"; return false; }
				char buf[16]; snprintf (buf, sizeof buf, "%04d-%02d-%02d", y, a, b);
				t.t = ETok::DATE; t.s = buf; i = e + 1;
			}
			else if (isdigit (c) || (c == '.' && i + 1 < n && isdigit ((unsigned char) s[i + 1])))
			{
				t.t = ETok::NUM;
				// (« 1,21 »: a decimal in the French way, and outside any function's parentheses in both)
				while (i < n && (isdigit ((unsigned char) s[i]) || ((s[i] == '.' || ((french || depth == 0) && s[i] == ',')) && i + 1 < n && isdigit ((unsigned char) s[i + 1]))))
				{ t.s += s[i] == ',' ? '.' : s[i]; i++; }
			}
			else if (isalpha (c) || c == '_' || c >= 0x80)
			{
				t.t = ETok::WORD;
				while (i < n && (isalnum ((unsigned char) s[i]) || s[i] == '_' || (unsigned char) s[i] >= 0x80)) t.s += s[i++];
			}
			else if (c == '(') { t.t = ETok::LP; i++; depth++; }
			else if (c == ')') { t.t = ETok::RP; i++; depth--; }
			else if (c == ';' || (c == ',' && !french)) { t.t = ETok::SEP; i++; }
			else if ((c == '<' || c == '>') && i + 1 < n && (s[i + 1] == '=' || (c == '<' && s[i + 1] == '>'))) { t.t = ETok::OP; t.s = s.substr (i, 2); i += 2; }
			else if (strchr ("+-*/&=<>\\", (int) c)) { t.t = ETok::OP; t.s = std::string (1, (char) c); i++; }
			else { err = std::string ("le signe « ") + (char) c + " » ne se comprend pas"; return false; }
			tk.push_back (t);
		}
		if (tk.empty ()) { err = "l'expression est vide"; return false; }
		return true;
	}

	struct Arg { std::string sql; bool isStr = false; std::string str; };

	// the record's field (or, in an aggregate, a column of its rows)
	std::string ref (const ETok &t)
	{
		if (agg)
		{
			if (!aggSet) { aggTable = t.table; aggSet = true; }
			else if (t.table != aggTable) { err = "un calcul sur des lignes ne prend qu'une table"; return ""; }
			int k = env->column ? env->column (t.table, t.s, env->ctx) : -1;
			if (k < 0) { err = "[" + (t.table.empty () ? t.s : t.table + "].[" + t.s) + "] : ce champ n'existe pas"; return ""; }
			std::string q = "\""; for (char ch : t.s) { if (ch == '"') q += '"'; q += ch; } q += "\"";
			if (k == 1) { o->money = true; return "(" + q + " / 100.0)"; }
			return q;
		}
		if (!t.table.empty ()) { err = "[" + t.table + "].[" + t.s + "] : les champs d'une autre table vont dans Somme, Moyenne, Compte, Min ou Max"; return ""; }
		int k = env->field ? env->field (t.s, env->ctx) : -1;
		if (k < 0) { err = "[" + t.s + "] : ce champ n'existe pas"; return ""; }
		std::string p = o->param (t.s);
		if (k == 1) { o->money = true; return "(" + p + " / 100.0)"; }
		return p;
	}

	static std::string sqlstr (const std::string &s) { std::string r = "'"; for (char c : s) { if (c == '\'') r += '\''; r += c; } return r + "'"; }

	// Format(x ; "motif") : the pattern read now, SQL that writes it
	std::string format (const std::string &x, const std::string &pattern)
	{
		std::string pat0 = pattern, pat = e_lower (pat0);
		auto num = [&] (int dec, const std::string &suffix, bool pct) {
			std::string v = pct ? "(" + x + ") * 100.0" : x;
			return "CASE WHEN (" + x + ") IS NULL THEN NULL ELSE replace(printf('%." + std::to_string (dec) + "f', " + v + "), '.', ',')" + (suffix.empty () ? std::string () : " || " + sqlstr (suffix)) + " END";
		};
		if (pat == "mon\xC3\xA9taire" || pat == "euro" || pat == "currency") return num (2, " \xE2\x82\xAC", false);
		if (pat == "fixe" || pat == "fixed" || pat == "standard") return num (2, "", false);
		if (pat == "pourcentage" || pat == "percent") return num (2, " %", true);
		if (pat == "date, courte" || pat == "date courte" || pat == "short date") pat = pat0 = "jj/mm/aaaa";
		if (pat == "date, compl\xC3\xA8te" || pat == "date compl\xC3\xA8te" || pat == "long date") pat = pat0 = "jjjj j mmmm aaaa";
		if (pat.find_first_of ("0#") != std::string::npos)	// (a number: its decimals, what follows it)
		{
			size_t last = pat.find_last_of ("0#");
			int dec = 0;
			size_t dot = pat.find_last_of (".,", last);
			if (dot != std::string::npos && dot < last && pat.find_first_of ("0#") < dot) dec = (int) (last - dot);
			std::string suffix = pat0.substr (last + 1);
			bool pct = suffix.find ('%') != std::string::npos;
			return num (dec, suffix, pct);
		}
		static const char *MONTHS = "'janvier','f\xC3\xA9vrier','mars','avril','mai','juin','juillet','ao\xC3\xBBt','septembre','octobre','novembre','d\xC3\xA9" "cembre'";
		static const char *MON3 = "'janv.','f\xC3\xA9vr.','mars','avr.','mai','juin','juil.','ao\xC3\xBBt','sept.','oct.','nov.','d\xC3\xA9" "c.'";
		static const char *DAYS = "'dimanche','lundi','mardi','mercredi','jeudi','vendredi','samedi'";
		static const char *DAY3 = "'dim.','lun.','mar.','mer.','jeu.','ven.','sam.'";
		auto pick = [&] (const char *list, const std::string &idx) {
			std::string r = "CASE " + idx;
			const char *p = list; int k = 0;
			while (*p) { const char *e = strchr (p + 1, '\''); r += " WHEN " + std::to_string (k++) + " THEN " + std::string (p, (size_t) (e - p + 1)); p = e + 1; if (*p == ',') p++; }
			return r + " END";
		};
		std::string mon = "(CAST(strftime('%m'," + x + ") AS INTEGER) - 1)", wd = "CAST(strftime('%w'," + x + ") AS INTEGER)";
		std::vector<std::string> parts;
		std::string lit;
		auto flush = [&] () { if (!lit.empty ()) { parts.push_back (sqlstr (lit)); lit.clear (); } };
		auto run = [&] (size_t i, char c) { size_t k = i; while (k < pat.size () && pat[k] == c) k++; return k - i; };
		for (size_t i = 0; i < pat.size ();)
		{
			char c = pat[i];
			size_t k = run (i, c);
			std::string p;
			if (c == 'a' || c == 'y') p = k >= 3 ? "strftime('%Y'," + x + ")" : "substr(strftime('%Y'," + x + "),3)";
			else if (c == 'm') p = k >= 4 ? pick (MONTHS, mon) : k == 3 ? pick (MON3, mon) : k == 2 ? "strftime('%m'," + x + ")" : "CAST(strftime('%m'," + x + ") AS INTEGER)";
			else if (c == 'j' || c == 'd') p = k >= 4 ? pick (DAYS, wd) : k == 3 ? pick (DAY3, wd) : k == 2 ? "strftime('%d'," + x + ")" : "CAST(strftime('%d'," + x + ") AS INTEGER)";
			else if (c == 'h') p = k >= 2 ? "strftime('%H'," + x + ")" : "CAST(strftime('%H'," + x + ") AS INTEGER)";
			else if (c == 'n') p = "strftime('%M'," + x + ")";
			else if (c == 's') p = "strftime('%S'," + x + ")";
			else if (c == '\\' && i + 1 < pat.size ()) { lit += pat0[i + 1]; i += 2; continue; }
			else { lit += pat0[i]; i++; continue; }
			flush ();
			parts.push_back (p);
			i += k;
		}
		flush ();
		if (parts.empty ()) return "''";
		std::string r;
		for (size_t i = 0; i < parts.size (); i++) r += (i ? " || " : "") + parts[i];
		return "CASE WHEN (" + x + ") IS NULL THEN NULL ELSE " + r + " END";
	}

	std::string call (const std::string &name, std::vector<Arg> &a, size_t ai, size_t ae)
	{
		std::string f = e_lower (name);
		size_t n = a.size ();
		auto need = [&] (size_t lo, size_t hi) { if (n < lo || n > hi) { err = name + " : " + (lo == hi ? std::to_string (lo) : std::to_string (lo) + " \xC3\xA0 " + std::to_string (hi)) + " argument" + (hi > 1 ? "s" : "") + " attendu" + (hi > 1 ? "s" : ""); return false; } return true; };
		auto A = [&] (size_t i) { return a[i].sql; };
		(void) ai; (void) ae;
		if (f == "vraifaux" || f == "iif") return need (3, 3) ? "iif(" + A (0) + ", " + A (1) + ", " + A (2) + ")" : "";
		if (f == "nz") return need (1, 2) ? "ifnull(" + A (0) + ", " + (n > 1 ? A (1) : std::string ("0")) + ")" : "";
		if (f == "date") return need (0, 0) ? "date('now')" : "";
		if (f == "maintenant" || f == "now") return need (0, 0) ? "datetime('now')" : "";
		if (f == "ann\xC3\xA9" "e" || f == "annee" || f == "year") return need (1, 1) ? "CAST(strftime('%Y'," + A (0) + ") AS INTEGER)" : "";
		if (f == "mois" || f == "month") return need (1, 1) ? "CAST(strftime('%m'," + A (0) + ") AS INTEGER)" : "";
		if (f == "jour" || f == "day") return need (1, 1) ? "CAST(strftime('%d'," + A (0) + ") AS INTEGER)" : "";
		if (f == "joursem" || f == "weekday") return need (1, 1) ? "(CAST(strftime('%w'," + A (0) + ") AS INTEGER) + 1)" : "";
		if (f == "gauche" || f == "left") return need (2, 2) ? "substr(" + A (0) + ", 1, " + A (1) + ")" : "";
		if (f == "droite" || f == "right") return need (2, 2) ? "CASE WHEN (" + A (1) + ") <= 0 THEN '' ELSE substr(" + A (0) + ", -(" + A (1) + ")) END" : "";
		if (f == "extraccha\xC3\xAE" "ne" || f == "extracchaine" || f == "mid") return need (2, 3) ? "substr(" + A (0) + ", " + A (1) + (n > 2 ? ", " + A (2) : std::string ()) + ")" : "";
		if (f == "nbcar" || f == "len") return need (1, 1) ? "length(" + A (0) + ")" : "";
		if (f == "majuscule" || f == "ucase") return need (1, 1) ? "upper(" + A (0) + ")" : "";
		if (f == "minuscule" || f == "lcase") return need (1, 1) ? "lower(" + A (0) + ")" : "";
		if (f == "supprespace" || f == "trim") return need (1, 1) ? "trim(" + A (0) + ")" : "";
		if (f == "arrondi" || f == "round") return need (1, 2) ? "round(" + A (0) + (n > 1 ? ", " + A (1) : std::string ()) + ")" : "";
		if (f == "ent" || f == "int") return need (1, 1) ? "(CAST(" + A (0) + " AS INTEGER) - ((" + A (0) + ") < CAST(" + A (0) + " AS INTEGER)))" : "";
		if (f == "abs") return need (1, 1) ? "abs(" + A (0) + ")" : "";
		if (f == "format") { if (!need (2, 2)) return ""; if (!a[1].isStr) { err = "Format : le motif est un texte entre guillemets"; return ""; } return format (A (0), a[1].str); }
		if (f == "diffdate" || f == "datediff")
		{
			if (!need (3, 3)) return "";
			if (!a[0].isStr) { err = name + " : l'unit\xC3\xA9 est un texte (\"j\", \"m\", \"aaaa\")"; return ""; }
			std::string u = e_lower (a[0].str);
			if (u == "j" || u == "d") return "CAST(julianday(" + A (2) + ") - julianday(" + A (1) + ") AS INTEGER)";
			if (u == "m") return "((CAST(strftime('%Y'," + A (2) + ") AS INTEGER) - CAST(strftime('%Y'," + A (1) + ") AS INTEGER)) * 12 + CAST(strftime('%m'," + A (2) + ") AS INTEGER) - CAST(strftime('%m'," + A (1) + ") AS INTEGER))";
			if (u == "aaaa" || u == "yyyy") return "(CAST(strftime('%Y'," + A (2) + ") AS INTEGER) - CAST(strftime('%Y'," + A (1) + ") AS INTEGER))";
			err = name + " : unit\xC3\xA9 \"j\", \"m\" ou \"aaaa\""; return "";
		}
		err = name + " : cette fonction n'existe pas";
		return "";
	}
	static int aggregate (const std::string &f)
	{
		static const char *A[] = { "somme", "sum", "moyenne", "avg", "compte", "count", "min", "max" };
		static const int K[] = { 0, 0, 1, 1, 2, 2, 3, 4 };
		for (int i = 0; i < 8; i++) if (f == A[i]) return K[i];
		return -1;
	}

	// a comparison or a logical word: where « & » stops (Access: arithmetic, then &, then comparisons, then Et Ou Pas)
	static bool boundary (const ETok &t)
	{
		if (t.t == ETok::OP) return t.s == "=" || t.s == "<" || t.s == ">" || t.s == "<=" || t.s == ">=" || t.s == "<>";
		if (t.t != ETok::WORD) return false;
		std::string w = e_lower (t.s);
		static const char *K[] = { "et", "and", "ou", "or", "pas", "not", "comme", "like", "entre", "between", "est", "is" };
		for (const char *k : K) if (w == k) return true;
		return false;
	}
	// tokens [i, e) -> SQL. SQLite's || binds tighter than * and +, Access's & looser: the pieces between two « & » (and
	// between comparisons) are written in parentheses first.
	std::string emit (size_t i, size_t e)
	{
		std::string r;
		size_t s = i;
		int d = 0;
		for (size_t k = i; k <= e && err.empty (); k++)
		{
			if (k < e && tk[k].t == ETok::LP) { d++; continue; }
			if (k < e && tk[k].t == ETok::RP) { d--; continue; }
			if (k < e && (d != 0 || !boundary (tk[k]))) continue;
			r += emit_amp (s, k);
			if (k == e) break;
			size_t to = k + 1;		// (Comme "D*" : its pattern with it)
			std::string w = e_lower (tk[k].s);
			if ((w == "comme" || w == "like") && to < e && tk[to].t == ETok::STR) to++;
			r += emit_flat (k, to);
			s = to; k = to - 1;
		}
		return err.empty () ? r : "";
	}
	std::string emit_amp (size_t i, size_t e)
	{
		std::vector<size_t> amps;
		int d = 0;
		for (size_t k = i; k < e; k++)
		{
			if (tk[k].t == ETok::LP) d++;
			else if (tk[k].t == ETok::RP) d--;
			else if (d == 0 && tk[k].t == ETok::OP && tk[k].s == "&") amps.push_back (k);
		}
		if (amps.empty ()) return emit_flat (i, e);
		std::string r;
		size_t s = i;
		amps.push_back (e);
		for (size_t a : amps)
		{
			if (a == s) { err = "un & sans valeur d'un c\xC3\xB4t\xC3\xA9"; return ""; }
			r += (s == i ? "(" : " || (") + emit_flat (s, a) + ")";
			s = a + 1;
		}
		return r;
	}
	std::string emit_flat (size_t i, size_t e)
	{
		std::string r;
		for (; i < e && err.empty (); i++)
		{
			const ETok &t = tk[i];
			switch (t.t)
			{
			case ETok::NUM: r += t.s; break;
			case ETok::STR: r += sqlstr (t.s); break;
			case ETok::DATE: r += sqlstr (t.s); break;
			case ETok::REF: r += ref (t); break;
			case ETok::OP:
				if (t.s == "&") r += " || ";
				else if (t.s == "/") r += " * 1.0 / ";	// (/ : a real division, as in Access ; \ : the integer one)
				else if (t.s == "\\") r += " / ";
				else r += " " + t.s + " ";
				break;
			case ETok::LP:
			{
				size_t m = close (i, e);
				if (!err.empty ()) return "";
				r += "(" + emit (i + 1, m) + ")";
				i = m;
				break;
			}
			case ETok::RP: err = "une ) de trop"; return "";
			case ETok::SEP: err = "un « ; » hors d'une fonction"; return "";
			case ETok::WORD:
			{
				std::string w = e_lower (t.s);
				if (i + 1 < e && tk[i + 1].t == ETok::LP)
				{
					size_t m = close (i + 1, e);
					if (!err.empty ()) return "";
					int ag = aggregate (w);
					if (ag >= 0)
					{
						if (agg) { err = t.s + " : un calcul sur des lignes dans un autre"; return ""; }
						if (env->aggregate)	// (a report: the inner expression per record, the app sums it)
						{
							ExprOut sub;
							sub.first = 1;
							ExprOut *keep = o;
							o = &sub;
							std::string inner = (ag == 2 && m == i + 3 && tk[i + 2].t == ETok::OP && tk[i + 2].s == "*") ? std::string ("1") : emit (i + 2, m);
							o = keep;
							if (!err.empty ()) return "";
							if (inner.empty ()) { err = t.s + " : que compter ?"; return ""; }
							sub.sql = inner;
							if (sub.money) o->money = true;
							std::string p = env->aggregate (ag, sub, *o, env->ctx);
							if (p.empty ()) { err = t.s + " : pas de calcul sur des lignes ici"; return ""; }
							r += p;
							i = m;
							break;
						}
						std::string inner;
						if (ag == 2 && m == i + 3 && tk[i + 2].t == ETok::OP && tk[i + 2].s == "*") { inner = "*"; aggSet = false; aggTable.clear (); }
						else
						{
							agg = true; aggSet = false; aggTable.clear ();
							inner = emit (i + 2, m);
							agg = false;
							if (!err.empty ()) return "";
							if (inner.empty ()) { err = t.s + " : que compter ?"; return ""; }
						}
						std::string from = env->from ? env->from (aggTable, *o, env->ctx) : "";
						if (from.empty ()) { err = "[" + aggTable + "] : ni la table d'un sous-formulaire, ni une table de la base"; return ""; }
						static const char *F[] = { "sum", "avg", "count", "min", "max" };
						std::string sel = std::string (F[ag]) + "(" + inner + ")";
						if (ag == 0) sel = "ifnull(" + sel + ", 0)";
						r += "(SELECT " + sel + " " + from + ")";
					}
					else
					{
						std::vector<Arg> args;
						size_t s = i + 2;
						if (s < m)
							for (size_t k = s, depth = 0; k <= m; k++)
							{
								if (k < m && tk[k].t == ETok::LP) depth++;
								else if (k < m && tk[k].t == ETok::RP) depth--;
								else if (k == m || (tk[k].t == ETok::SEP && depth == 0))
								{
									if (k == s) { err = t.s + " : un argument manque"; return ""; }
									Arg a;
									a.sql = emit (s, k);
									if (!err.empty ()) return "";
									if (k == s + 1 && tk[s].t == ETok::STR) { a.isStr = true; a.str = tk[s].s; }
									args.push_back (a);
									s = k + 1;
								}
							}
						std::string c = call (t.s, args, i, m);
						if (!err.empty ()) return "";
						r += c;
					}
					i = m;
					break;
				}
				if (w == "et" || w == "and") r += " AND ";
				else if (w == "ou" || w == "or") r += " OR ";
				else if (w == "pas" || w == "not") r += " NOT ";
				else if (w == "mod") r += " % ";
				else if (w == "est" || w == "is") r += " IS ";
				else if (w == "null") r += "NULL";
				else if (w == "vrai" || w == "true") r += "1";
				else if (w == "faux" || w == "false") r += "0";
				else if (w == "comme" || w == "like")
				{
					r += " LIKE ";
					if (i + 1 < e && tk[i + 1].t == ETok::STR)		// (Access's * and ? -> % and _)
					{
						std::string p; for (char c : tk[i + 1].s) p += c == '*' ? '%' : c == '?' ? '_' : c;
						r += sqlstr (p); i++;
					}
				}
				else if (w == "entre" || w == "between") r += " BETWEEN ";
				else { err = t.s + " : nom inconnu (un champ s'\xC3\xA9" "crit entre [ ])"; return ""; }
				break;
			}
			default: break;
			}
		}
		return r;
	}
	// the ) that closes the ( at i -> its index
	size_t close (size_t i, size_t e)
	{
		int d = 0;
		for (size_t k = i; k < e; k++)
		{
			if (tk[k].t == ETok::LP) d++;
			else if (tk[k].t == ETok::RP && --d == 0) return k;
		}
		err = "une ( sans sa )";
		return e;
	}
};

// An expression (with or without its « = ») -> SQL ; first: the number of its first parameter (after the source's own)
static ExprOut translate (const std::string &expr, const ExprEnv &env, int first = 1)
{
	ExprOut o;
	o.first = first;
	ETrans tr;
	tr.env = &env; tr.o = &o;
	if (tr.lex (expr)) o.sql = tr.emit (0, tr.tk.size ());
	if (!tr.err.empty ()) { o.error = tr.err; o.sql.clear (); }
	else if (o.sql.empty ()) o.error = "l'expression est vide";
	return o;
}

// The tab order: the controls ranked (tab > 0) by their rank, then the others in the tree's order -> their paths.
static std::vector<Path> tab_order (const Node &root)
{
	std::vector<std::pair<long, Path>> v;
	long k = 0;
	walk (root, [&] (const Node &n, const Path &p, int) {
		if (n.kind == N_FIELD || n.kind == N_BUTTON || n.kind == N_SUBFORM) v.push_back ({ n.tab > 0 ? n.tab : 1000000 + k, p });
		k++;
	});
	std::stable_sort (v.begin (), v.end (), [] (const std::pair<long, Path> &a, const std::pair<long, Path> &b) { return a.first < b.first; });
	std::vector<Path> o;
	for (auto &x : v) o.push_back (x.second);
	return o;
}

} // namespace bf
#endif
