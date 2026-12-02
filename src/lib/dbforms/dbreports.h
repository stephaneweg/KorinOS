//
// dbreports.h -- the reports of Base (docs/etude/BASE-DE-DONNEES.md §6.3 ; design screen h): the model, its JSON (in
// the base's korin_objects, kind "report") and the layout engine. No UIKit, no DBKit: the app gives the data, the
// values and a way to measure text (RData) ; the engine gives pages of positioned drawing (ROp), that the preview,
// the PDF, the printer (and baseweb, later) draw alike: the same pagination everywhere the same measure is used.
//
// A report is laid out in points on a page (decision of 01/12: positions in points for the reports, a printed page
// is drawn to the millimetre), in Access's bands: report header (page 1), page header (every page), group headers
// and footers (each group: a field, its sort), the detail (a record), page footer (the page's foot), report footer.
// A band grows with its text (can grow: a long text wraps). Two passes: the first counts the pages, the second
// draws with [Pages] known. A group's header never stays alone at a page's foot (it goes with its first record).
// Aggregates (Somme, Moyenne...) are the app's: over a group's records in its header or footer, over all in the
// report's header or footer ; none in the page bands (as Access).
//
#ifndef _dbreports_h
#define _dbreports_h

#include "dbforms.h"

namespace bf {

// ---- the model ------------------------------------------------------------------------------------------------------
enum RCtlKind { R_TEXT, R_LABEL, R_LINE, R_RECT, NRCTL };
static const char *RCTL_KEYS[NRCTL] = { "text", "label", "line", "rect" };
enum RAlign { RA_LEFT, RA_CENTER, RA_RIGHT };

struct RCtl
{
	int kind = R_TEXT;
	float x = 0, y = 0, w = 100, h = 16;		// points, from the band's top left (in the page's margins)
	std::string text;			// R_TEXT: a field's name or « =expression » ; R_LABEL: its text
	float size = 10;
	bool bold = false, italic = false;
	int align = RA_LEFT;
	bool canGrow = false;			// (R_TEXT: a long value wraps, the band grows)
	bool hideDup = false;			// (the detail: a value like the record before's is not shown again)
	unsigned rgb = 0x000000;		// (the document's colours: the paper is white whatever the theme)
	float lineW = 0.75f;			// R_LINE, R_RECT
};
struct RSection
{
	float h = 0;				// its height (0 with no control: not drawn)
	bool visible = true;
	bool keep = true;			// kept together on a page
	bool pageBefore = false, pageAfter = false;
	std::vector<RCtl> ctls;
};
struct RGroup
{
	std::string field;
	bool desc = false;
	bool header = true, footer = true;
	RSection head, foot;
};
struct RSort { std::string field; bool desc = false; };
struct Report
{
	std::string name;
	std::string source;			// a table or a select query
	bool sourceQuery = false;
	std::string filter;			// SQL, added to the source (WHERE)
	float pageW = 595.3f, pageH = 841.9f;	// A4 portrait
	float mTop = 42.5f, mBottom = 42.5f, mLeft = 42.5f, mRight = 42.5f;	// (1,5 cm)
	RSection rhead, phead, detail, pfoot, rfoot;
	std::vector<RGroup> groups;
	std::vector<RSort> sorts;
	float bodyW () const { return pageW - mLeft - mRight; }
};

// ---- JSON -----------------------------------------------------------------------------------------------------------
static std::string jnum (float v) { char b[32]; snprintf (b, sizeof b, "%.2f", v); std::string s = b; while (s.size () > 1 && s.back () == '0') s.pop_back (); if (s.back () == '.') s.pop_back (); return s; }
static void sec_json (const RSection &s, std::string &o)
{
	o += "{\"h\":" + jnum (s.h);
	if (!s.visible) o += ",\"visible\":false";
	if (!s.keep) o += ",\"keep\":false";
	if (s.pageBefore) o += ",\"before\":true";
	if (s.pageAfter) o += ",\"after\":true";
	o += ",\"ctls\":[";
	for (size_t i = 0; i < s.ctls.size (); i++)
	{
		const RCtl &c = s.ctls[i];
		o += std::string (i ? "," : "") + "{\"type\":" + json_str (RCTL_KEYS[c.kind]) + ",\"x\":" + jnum (c.x) + ",\"y\":" + jnum (c.y) + ",\"w\":" + jnum (c.w) + ",\"h\":" + jnum (c.h);
		if (!c.text.empty ()) o += ",\"text\":" + json_str (c.text);
		if (c.size != 10) o += ",\"size\":" + jnum (c.size);
		if (c.bold) o += ",\"bold\":true";
		if (c.italic) o += ",\"italic\":true";
		if (c.align) o += ",\"align\":" + std::to_string (c.align);
		if (c.canGrow) o += ",\"grow\":true";
		if (c.hideDup) o += ",\"hidedup\":true";
		if (c.rgb) o += ",\"rgb\":" + std::to_string (c.rgb);
		if (c.lineW != 0.75f) o += ",\"lw\":" + jnum (c.lineW);
		o += "}";
	}
	o += "]}";
}
static std::string to_json (const Report &r)
{
	std::string o = "{\"version\":1,\"source\":" + json_str (r.source);
	if (r.sourceQuery) o += ",\"sourceQuery\":true";
	if (!r.filter.empty ()) o += ",\"filter\":" + json_str (r.filter);
	o += ",\"page\":[" + jnum (r.pageW) + "," + jnum (r.pageH) + "],\"margins\":[" + jnum (r.mTop) + "," + jnum (r.mRight) + "," + jnum (r.mBottom) + "," + jnum (r.mLeft) + "]";
	const char *K[5] = { "rhead", "phead", "detail", "pfoot", "rfoot" };
	const RSection *S[5] = { &r.rhead, &r.phead, &r.detail, &r.pfoot, &r.rfoot };
	for (int i = 0; i < 5; i++) { o += ",\"" + std::string (K[i]) + "\":"; sec_json (*S[i], o); }
	o += ",\"groups\":[";
	for (size_t i = 0; i < r.groups.size (); i++)
	{
		const RGroup &g = r.groups[i];
		o += std::string (i ? "," : "") + "{\"field\":" + json_str (g.field);
		if (g.desc) o += ",\"desc\":true";
		if (!g.header) o += ",\"header\":false";
		if (!g.footer) o += ",\"footer\":false";
		o += ",\"head\":"; sec_json (g.head, o);
		o += ",\"foot\":"; sec_json (g.foot, o);
		o += "}";
	}
	o += "],\"sorts\":[";
	for (size_t i = 0; i < r.sorts.size (); i++) o += std::string (i ? "," : "") + "{\"field\":" + json_str (r.sorts[i].field) + (r.sorts[i].desc ? ",\"desc\":true}" : "}");
	return o + "]}";
}
static float jf (const JV &v, const char *k, float d) { const JV *x = v.get (k); return x && x->t == JV::NUM ? (float) x->n : d; }
static void sec_of (const JV *v, RSection &s)
{
	s = RSection ();
	if (!v || v->t != JV::OBJ) return;
	s.h = jf (*v, "h", 0);
	s.visible = v->flag ("visible", true); s.keep = v->flag ("keep", true);
	s.pageBefore = v->flag ("before"); s.pageAfter = v->flag ("after");
	if (const JV *a = v->get ("ctls"))
		for (const JV &x : a->a)
		{
			RCtl c;
			c.kind = key_index (RCTL_KEYS, NRCTL, x.str ("type", "text"), R_TEXT);
			c.x = jf (x, "x", 0); c.y = jf (x, "y", 0); c.w = jf (x, "w", 100); c.h = jf (x, "h", 16);
			c.text = x.str ("text"); c.size = jf (x, "size", 10);
			c.bold = x.flag ("bold"); c.italic = x.flag ("italic"); c.align = x.num ("align", 0);
			c.canGrow = x.flag ("grow"); c.hideDup = x.flag ("hidedup");
			c.rgb = (unsigned) jf (x, "rgb", 0); c.lineW = jf (x, "lw", 0.75f);
			s.ctls.push_back (c);
		}
}
static bool from_json (const std::string &js, Report &r)
{
	JV v;
	if (!json_parse (js, v) || v.t != JV::OBJ) return false;
	std::string name = r.name;
	r = Report ();
	r.name = name;
	r.source = v.str ("source");
	r.sourceQuery = v.flag ("sourceQuery");
	r.filter = v.str ("filter");
	if (const JV *p = v.get ("page")) if (p->a.size () == 2) { r.pageW = (float) p->a[0].n; r.pageH = (float) p->a[1].n; }
	if (const JV *m = v.get ("margins")) if (m->a.size () == 4) { r.mTop = (float) m->a[0].n; r.mRight = (float) m->a[1].n; r.mBottom = (float) m->a[2].n; r.mLeft = (float) m->a[3].n; }
	sec_of (v.get ("rhead"), r.rhead); sec_of (v.get ("phead"), r.phead); sec_of (v.get ("detail"), r.detail);
	sec_of (v.get ("pfoot"), r.pfoot); sec_of (v.get ("rfoot"), r.rfoot);
	if (const JV *a = v.get ("groups"))
		for (const JV &x : a->a)
		{
			RGroup g; g.field = x.str ("field"); g.desc = x.flag ("desc");
			g.header = x.flag ("header", true); g.footer = x.flag ("footer", true);
			sec_of (x.get ("head"), g.head); sec_of (x.get ("foot"), g.foot);
			r.groups.push_back (g);
		}
	if (const JV *a = v.get ("sorts")) for (const JV &x : a->a) { RSort s; s.field = x.str ("field"); s.desc = x.flag ("desc"); r.sorts.push_back (s); }
	return r.pageW > 50 && r.pageH > 50;
}

// ---- the layout ----------------------------------------------------------------------------------------------------
enum { RO_TEXT, RO_LINE, RO_FRAME };
struct ROp
{
	int kind = RO_TEXT;
	float x = 0, y = 0, w = 0, h = 0;	// points of the page (a text: its box ; a line: from (x, y) to (x + w, y + h))
	float base = 0;				// a text's baseline
	std::string s;
	float size = 10;
	bool bold = false, italic = false;
	unsigned rgb = 0;
	float lw = 0.75f;
	int align = 0;				// a text: its control's alignment and box (bx, bw): the web anchors it there (a
	float bx = 0, bw = 0;			// browser's font may be wider than the measure)
};
struct RPage { std::vector<ROp> ops; };
// What the engine asks the app: the records (sorted already: by the groups' fields, then the sorts), a group's
// value, a control's text, the width of a text.
enum { RB_RHEAD, RB_PHEAD, RB_GHEAD, RB_DETAIL, RB_GFOOT, RB_PFOOT, RB_RFOOT };
struct RScope { int band; int group; int row; int from, to; int page, pages; };	// (from, to: the aggregates' records ; -1: none)
struct RData
{
	virtual ~RData () {}
	virtual int rows () = 0;
	virtual std::string key (int row, int group) = 0;
	virtual std::string value (const RCtl &c, const RScope &s) = 0;
	virtual float measure (const std::string &s, float size, bool bold) = 0;	// points
};
static const float R_ASCENT = 0.93f, R_LINEH = 1.17f;	// (DejaVu: the baseline under a line's top, a line's height, of the size)

struct RLayout
{
	const Report &r;
	RData &d;
	int pages = 0;				// (pass 2: the count of pass 1)
	std::vector<RPage> out;
	float y = 0, limit = 0;
	bool bodyEmpty = true;			// (nothing yet on this page under its header: a band too tall is placed anyway)
	std::vector<std::string> prevDup;	// (hide duplicates: the detail's values before, by control)
	RLayout (const Report &rep, RData &data) : r (rep), d (data) {}

	// a text cut into lines of width w (spaces, then characters ; « \n » kept)
	std::vector<std::string> wrap (const std::string &s, float w, float size, bool bold)
	{
		std::vector<std::string> lines;
		size_t a = 0;
		while (a <= s.size ())
		{
			size_t e = s.find ('\n', a);
			std::string para = s.substr (a, e == std::string::npos ? std::string::npos : e - a);
			std::string line;
			size_t p = 0;
			while (p < para.size ())
			{
				size_t q = para.find (' ', p);
				std::string word = para.substr (p, q == std::string::npos ? std::string::npos : q - p);
				std::string tryl = line.empty () ? word : line + " " + word;
				if (d.measure (tryl, size, bold) <= w || line.empty ())
				{
					if (line.empty () && d.measure (word, size, bold) > w)		// (a word too long: by characters)
					{
						std::string part;
						for (size_t k = 0; k < word.size ();)
						{
							size_t n = 1; unsigned char c = (unsigned char) word[k];
							if (c >= 0xF0) n = 4; else if (c >= 0xE0) n = 3; else if (c >= 0xC0) n = 2;
							std::string next = part + word.substr (k, n);
							if (!part.empty () && d.measure (next, size, bold) > w) { lines.push_back (part); part = word.substr (k, n); }
							else part = next;
							k += n;
						}
						tryl = part;
					}
					line = tryl;
				}
				else { lines.push_back (line); line = word; }
				if (q == std::string::npos) break;
				p = q + 1;
			}
			lines.push_back (line);
			if (e == std::string::npos) break;
			a = e + 1;
		}
		return lines;
	}
	// a band's instance: its controls' ops at (0, 0), its height (grown)
	float build (const RSection &sec, const RScope &sc, std::vector<ROp> &ops, bool detail)
	{
		float h = sec.h;
		for (size_t i = 0; i < sec.ctls.size (); i++)
		{
			const RCtl &c = sec.ctls[i];
			if (c.kind == R_LINE || c.kind == R_RECT)
			{
				ROp o; o.kind = c.kind == R_LINE ? RO_LINE : RO_FRAME; o.x = c.x; o.y = c.y; o.w = c.w; o.h = c.h; o.rgb = c.rgb; o.lw = c.lineW;
				ops.push_back (o);
				continue;
			}
			std::string v = c.kind == R_LABEL ? c.text : d.value (c, sc);
			if (detail && c.hideDup && c.kind == R_TEXT)
			{
				if (prevDup.size () < sec.ctls.size ()) prevDup.resize (sec.ctls.size ());
				bool same = prevDup[i] == v && !v.empty ();
				prevDup[i] = v;
				if (same) continue;
			}
			std::vector<std::string> lines;
			if (c.canGrow) lines = wrap (v, c.w, c.size, c.bold);
			else lines.push_back (v);
			float lh = c.size * R_LINEH;
			for (size_t k = 0; k < lines.size (); k++)
			{
				if (lines[k].empty ()) continue;
				ROp o; o.kind = RO_TEXT; o.s = lines[k]; o.size = c.size; o.bold = c.bold; o.italic = c.italic; o.rgb = c.rgb;
				float tw = d.measure (lines[k], c.size, c.bold);
				o.x = c.align == RA_RIGHT ? c.x + c.w - tw : c.align == RA_CENTER ? c.x + (c.w - tw) / 2 : c.x;
				o.y = c.y + k * lh; o.w = tw; o.h = lh;
				o.align = c.align; o.bx = c.x; o.bw = c.w;
				// (one line in a taller box: in its middle)
				o.base = o.y + (c.h > lh && lines.size () == 1 ? (c.h - lh) / 2 : 0) + c.size * R_ASCENT;
				ops.push_back (o);
			}
			float need = c.y + (float) lines.size () * lh;
			if (c.canGrow && need > h) h = need;
		}
		return h;
	}
	void put (std::vector<ROp> &ops, float dy)
	{
		for (ROp &o : ops) { o.x += r.mLeft; o.bx += r.mLeft; o.y += dy; o.base += dy; out.back ().ops.push_back (o); }
	}
	float body_top () const { return r.mTop; }
	void page_foot ()
	{
		if (!r.pfoot.visible || r.pfoot.h <= 0) return;
		std::vector<ROp> ops;
		RScope sc { RB_PFOOT, -1, -1, -1, -1, (int) out.size (), pages };
		build (r.pfoot, sc, ops, false);
		put (ops, r.pageH - r.mBottom - r.pfoot.h);
	}
	void page_head ()
	{
		if (!r.phead.visible || r.phead.h <= 0) return;
		std::vector<ROp> ops;
		RScope sc { RB_PHEAD, -1, -1, -1, -1, (int) out.size (), pages };
		float h = build (r.phead, sc, ops, false);
		put (ops, y);
		y += h;
	}
	// a new page, its page header (head: false on page 1, where the report header comes first)
	void new_page (bool head = true)
	{
		if (!out.empty ()) page_foot ();
		out.push_back (RPage ());
		y = r.mTop;
		limit = r.pageH - r.mBottom - (r.pfoot.visible ? r.pfoot.h : 0);
		bodyEmpty = true;
		if (head) page_head ();
	}
	// a band placed at the current y (a new page first when it does not fit, or when it asks)
	void place (const RSection &sec, const RScope &sc0, bool detail, float reserve = 0)
	{
		if (!sec.visible || (sec.h <= 0 && sec.ctls.empty ())) return;
		if (sec.pageBefore && !bodyEmpty) new_page ();
		RScope sc = sc0;
		sc.page = (int) out.size (); sc.pages = pages;
		std::vector<ROp> ops;
		float h = build (sec, sc, ops, detail);
		if (y + h + reserve > limit && !bodyEmpty)
		{
			new_page ();
			sc.page = (int) out.size ();
			ops.clear ();
			std::vector<std::string> keepDup = prevDup;
			h = build (sec, sc, ops, detail);		// (the page number may be in it)
			prevDup = keepDup;
		}
		put (ops, y);
		y += h;
		bodyEmpty = false;
		if (sec.pageAfter) new_page ();
	}
	// the height of a band (for « keep the header with the first record »)
	float height_of (const RSection &sec, const RScope &sc)
	{
		if (!sec.visible || (sec.h <= 0 && sec.ctls.empty ())) return 0;
		std::vector<ROp> ops;
		std::vector<std::string> keepDup = prevDup;
		float h = build (sec, sc, ops, false);
		prevDup = keepDup;
		return h;
	}
	void run ()
	{
		out.clear ();
		prevDup.clear ();
		int n = d.rows ();
		size_t G = r.groups.size ();
		// each group level's ranges: start[i] -> its end
		std::vector<std::vector<int>> endOf (G, std::vector<int> ((size_t) n + 1, n));
		for (size_t g = 0; g < G; g++)
			for (int i = n - 1, end = n; i >= 0; i--)
			{
				if (i + 1 < n)
				{
					bool brk = false;
					for (size_t k = 0; k <= g && !brk; k++) if (d.key (i, (int) k) != d.key (i + 1, (int) k)) brk = true;
					if (brk) end = i + 1;
				}
				endOf[g][(size_t) i] = end;
			}
		std::vector<int> start (G, 0);
		// page 1: the report header, then the page header (unless the report header has its own page)
		new_page (false);
		{
			RScope sc { RB_RHEAD, -1, -1, 0, n, 1, pages };
			place (r.rhead, sc, false);
			if (!r.rhead.pageAfter && out.size () == 1) page_head ();
		}
		for (int i = 0; i < n; i++)
		{
			// the groups that begin here: their headers (with the first record: never alone at a page's foot)
			size_t first = G;
			for (size_t g = 0; g < G; g++)
				if (i == 0 || d.key (i, (int) g) != d.key (i - 1, (int) g)) { first = g; break; }
			if (first < G)
			{
				prevDup.clear ();
				float need = 0;
				for (size_t g = first; g < G; g++)
				{
					RScope sc { RB_GHEAD, (int) g, i, i, endOf[g][(size_t) i], (int) out.size (), pages };
					if (r.groups[g].header) need += height_of (r.groups[g].head, sc);
				}
				RScope ds { RB_DETAIL, (int) G - 1, i, G ? i : 0, G ? endOf[G - 1][(size_t) i] : n, (int) out.size (), pages };
				need += height_of (r.detail, ds);
				if (y + need > limit && !bodyEmpty) new_page ();
				for (size_t g = first; g < G; g++)
				{
					start[g] = i;
					RScope sc { RB_GHEAD, (int) g, i, i, endOf[g][(size_t) i], 0, 0 };
					if (r.groups[g].header) place (r.groups[g].head, sc, false);
				}
			}
			RScope ds { RB_DETAIL, (int) G - 1, i, G ? start[G - 1] : 0, G ? endOf[G - 1][(size_t) start[G - 1]] : n, 0, 0 };
			place (r.detail, ds, true);
			// the groups that end here: their footers, the deepest first
			for (size_t g = G; g-- > 0;)
			{
				if (endOf[g][(size_t) start[g]] != i + 1) continue;
				RScope sc { RB_GFOOT, (int) g, i, start[g], i + 1, 0, 0 };
				if (r.groups[g].footer) place (r.groups[g].foot, sc, false);
			}
		}
		RScope sc { RB_RFOOT, -1, -1, 0, n, 0, 0 };
		place (r.rfoot, sc, false);
		page_foot ();
	}
};

// The report laid out: its pages (the first pass counts them, the second draws with [Pages] known).
static std::vector<RPage> layout_report (const Report &r, RData &d)
{
	RLayout a (r, d);
	a.run ();
	int n = (int) a.out.size ();
	RLayout b (r, d);
	b.pages = n;
	b.run ();
	if ((int) b.out.size () != n)		// (a text that grows with [Pages]: once more, with the count of the second)
	{
		RLayout c (r, d);
		c.pages = (int) b.out.size ();
		c.run ();
		return c.out;
	}
	return b.out;
}

} // namespace bf
#endif
