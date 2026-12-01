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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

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
		break;
	case N_BUTTON:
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

} // namespace bf
#endif
