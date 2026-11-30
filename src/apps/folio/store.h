//
// store.h -- Folio's notebooks on the disk (docs/DESIGN-CARNET.md §14): a notebook is a folder "<name>.folio";
// notebook.xml keeps its name, colour and the tree of its sections (sections, and groups of sections one level
// deep); each section is a folder "s<id>" with section.xml (its pages, in order, with their level and title) and
// one file per page, "<id>.xml". A page is written alone, to "<id>.xml.tmp" then renamed: a power cut leaves the old
// page or the new one, never half of one.
//
// A page's text is kept as Letters' documents (one per note container, the title's too): the paragraphs ("OE",
// with their style, alignment, list, indents and note tag) and their runs of characters ("T", with their format).
// The names follow OneNote's XML schema (Page, Title, Outline, OE, T), so a reader of OneNote's files has only
// names to translate.
//
#ifndef _folio_store_h
#define _folio_store_h

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <map>
#include <string>
#include <vector>
#include "../letters/edit.h"

namespace fo {

using namespace wr;

// ---- small things -------------------------------------------------------------------------------------------------
static std::string home_dir ()
{
	const char *h = getenv ("HOME");
	return std::string (h && *h ? h : "/home");
}
// Folio's own folder: HOME:/documents/folio (the user's choice, 29/11/2026), where new notebooks go.
static std::string folio_root () { return home_dir () + "/documents/folio"; }

static void make_dirs (const std::string &path)
{
	std::string p;
	size_t i = 0;
	while (i <= path.size ())
	{
		size_t j = path.find ('/', i);
		if (j == std::string::npos) j = path.size ();
		p = path.substr (0, j);
		if (!p.empty ()) mkdir (p.c_str (), 0755);
		i = j + 1;
	}
}
static bool is_dir (const std::string &p) { struct stat st; return stat (p.c_str (), &st) == 0 && S_ISDIR (st.st_mode); }
static long long file_mtime (const std::string &p) { struct stat st; return stat (p.c_str (), &st) == 0 ? (long long) st.st_mtime : 0; }

// A new identifier: 8 hexadecimal digits from the system's randomness.
static void new_id (char out[12])
{
	unsigned v = 0;
	if (getrandom (&v, sizeof v, 0) != (ssize_t) sizeof v) v = (unsigned) time (0) * 2654435761u ^ (unsigned) getpid ();
	snprintf (out, 12, "%08x", v);
}

static char *read_all (const std::string &path, int *len)
{
	int f = open (path.c_str (), O_RDONLY);
	if (f < 0) return 0;
	struct stat st;
	if (fstat (f, &st) < 0 || S_ISDIR (st.st_mode)) { close (f); return 0; }
	long sz = st.st_size, got = 0;
	char *b = new char[sz + 1];
	while (got < sz) { long k = read (f, b + got, sz - got); if (k <= 0) break; got += k; }
	close (f);
	b[got] = 0; *len = (int) got;
	return b;
}
// Written whole: to path.tmp, then renamed over path.
static bool write_all (const std::string &path, const std::string &data)
{
	std::string tmp = path + ".tmp";
	int f = open (tmp.c_str (), O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (f < 0) return false;
	size_t done = 0;
	while (done < data.size ())
	{
		long k = write (f, data.data () + done, data.size () - done);
		if (k <= 0) { close (f); unlink (tmp.c_str ()); return false; }
		done += (size_t) k;
	}
	close (f);
	if (rename (tmp.c_str (), path.c_str ()) != 0) { unlink (tmp.c_str ()); return false; }
	return true;
}

// ---- XML: writing ---------------------------------------------------------------------------------------------------
static void xesc (std::string &o, const char *s, int n = -1)
{
	for (int i = 0; n < 0 ? s[i] != 0 : i < n; i++)
		switch (s[i])
		{
		case '&': o += "&amp;"; break;
		case '<': o += "&lt;"; break;
		case '>': o += "&gt;"; break;
		case '"': o += "&quot;"; break;
		default: o += s[i];
		}
}
static void xattr (std::string &o, const char *name, const char *v) { o += ' '; o += name; o += "=\""; xesc (o, v); o += '"'; }
static void xattr (std::string &o, const char *name, int v) { char t[16]; snprintf (t, sizeof t, "%d", v); xattr (o, name, t); }
static void xattr_color (std::string &o, const char *name, unsigned c) { char t[8]; snprintf (t, sizeof t, "%06X", c & 0xFFFFFF); xattr (o, name, t); }

// ---- XML: reading (DocumentKit) ---------------------------------------------------------------------------------
struct Xml
{
	long r;
	const char *base;			// (its buffer: an element kept as it is, raw())
	Xml (const char *b, int n) : r (dk_xml_open ((long) b, n)), base (b) {}
	// The element whose START was just read, as written (its END passed): an object this version does not know.
	std::string raw ()
	{
		long end = dk_xml_pos (r), start = end;
		while (start > 0 && base[start - 1] != '<') start--;
		if (start > 0) start--;
		if (!empty ()) { skip (); end = dk_xml_pos (r); }
		return std::string (base + start, (size_t) (end - start));
	}
	~Xml () { if (r > 0) dk_xml_close (r); }
	int next () { return (int) dk_xml_next (r); }
	bool is (const char *n) { return dk_xml_is (r, (long) n) != 0; }
	bool empty () { return dk_xml_empty (r) != 0; }
	void skip () { dk_xml_skip (r); }
	int num (const char *n, int def) { return (int) dk_xml_attr_int (r, (long) n, def); }
	std::string str (const char *n)
	{
		long k = dk_xml_attr (r, (long) n, 0, 0);
		if (k <= 0) return std::string ();
		std::string s ((size_t) k + 1, '\0');
		dk_xml_attr (r, (long) n, (long) &s[0], k + 1);
		s.resize ((size_t) k);
		return s;
	}
	unsigned color (const char *n, unsigned def)
	{
		std::string s = str (n);
		return s.empty () ? def : (unsigned) dk_color_parse ((long) s.c_str (), def);
	}
	std::string text ()
	{
		long k = dk_xml_text (r, 0, 0);
		if (k <= 0) return std::string ();
		std::string s ((size_t) k + 1, '\0');
		dk_xml_text (r, (long) &s[0], k + 1);
		s.resize ((size_t) k);
		return s;
	}
};

// ---- the notebooks ----------------------------------------------------------------------------------------------
struct PageRef
{
	char id[12];
	std::string title;
	int level;			// 0: a page; 1: a subpage of the page before it
	long long mtime;		// its file's (the list's date)
};
struct Section
{
	char id[12];
	std::string name;
	unsigned color;			// a section colour (Givre's value: theme.h maps it for Onyx Noir)
	std::string group;		// the group it is in ("": none)
	std::vector<PageRef> pages;
	bool loaded;			// its section.xml read
	std::string tpl;		// the template of its new pages ("": a blank page; "b:<key>" built in, "u:<file>" the user's)
};
struct Notebook
{
	std::string path;		// its folder ("…/Travail.folio")
	std::string name;
	unsigned color;
	std::vector<Section> secs;	// in their order; a group's sections follow one another
	std::vector<std::string> closedGroups;	// (the groups folded in the tree)
	int lockFd;
};

static std::string sec_dir (const Notebook &nb, const Section &s) { return nb.path + "/s" + s.id; }
static std::string page_file (const Notebook &nb, const Section &s, const char *pid) { return sec_dir (nb, s) + "/" + pid + ".xml"; }

static bool notebook_save (const Notebook &nb)
{
	std::string o = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<Notebook";
	xattr (o, "name", nb.name.c_str ()); xattr_color (o, "color", nb.color);
	o += " version=\"1\">\n";
	std::string group;
	for (const Section &s : nb.secs)
	{
		if (s.group != group)
		{
			if (!group.empty ()) o += " </Group>\n";
			group = s.group;
			if (!group.empty ())
			{
				o += " <Group"; xattr (o, "name", group.c_str ());
				for (const std::string &g : nb.closedGroups) if (g == group) { o += " open=\"0\""; break; }
				o += ">\n";
			}
		}
		o += group.empty () ? " <Section" : "  <Section";
		xattr (o, "id", s.id); xattr (o, "name", s.name.c_str ()); xattr_color (o, "color", s.color);
		o += "/>\n";
	}
	if (!group.empty ()) o += " </Group>\n";
	o += "</Notebook>\n";
	return write_all (nb.path + "/notebook.xml", o);
}

static bool section_save (const Notebook &nb, const Section &s)
{
	std::string o = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<Section";
	xattr (o, "id", s.id);
	if (!s.tpl.empty ()) xattr (o, "template", s.tpl.c_str ());
	o += ">\n";
	for (const PageRef &p : s.pages)
	{
		o += " <PageRef"; xattr (o, "id", p.id); xattr (o, "level", p.level); xattr (o, "title", p.title.c_str ());
		o += "/>\n";
	}
	o += "</Section>\n";
	make_dirs (sec_dir (nb, s));
	return write_all (sec_dir (nb, s) + "/section.xml", o);
}

static void section_load (const Notebook &nb, Section &s)
{
	if (s.loaded) return;
	s.loaded = true;
	s.pages.clear ();
	int n = 0;
	char *b = read_all (sec_dir (nb, s) + "/section.xml", &n);
	if (!b) return;
	{
		Xml x (b, n);
		for (int e; (e = x.next ()) != DKX_EOF; )
		{
			if (e == DKX_START && x.is ("Section")) { s.tpl = x.str ("template"); continue; }
			if (e != DKX_START || !x.is ("PageRef")) continue;
			PageRef p;
			std::string id = x.str ("id");
			if (id.empty () || id.size () > 10) continue;
			snprintf (p.id, sizeof p.id, "%s", id.c_str ());
			p.level = x.num ("level", 0) ? 1 : 0;
			p.title = x.str ("title");
			p.mtime = file_mtime (page_file (nb, s, p.id));
			s.pages.push_back (p);
		}
	}
	delete[] b;
	if (!s.pages.empty ()) s.pages[0].level = 0;		// (a first page has nothing to be the subpage of)
}

// A notebook's folder read (0: not a notebook). lock: kept open while the notebook is (lock file in its folder).
static Notebook *notebook_load (const std::string &path)
{
	int n = 0;
	char *b = read_all (path + "/notebook.xml", &n);
	if (!b) return 0;
	Notebook *nb = new Notebook;
	nb->path = path; nb->color = 0x2F6FD0; nb->lockFd = -1;
	{
		Xml x (b, n);
		std::string group;
		for (int e; (e = x.next ()) != DKX_EOF; )
		{
			if (e == DKX_END && x.is ("Group")) { group.clear (); continue; }
			if (e != DKX_START) continue;
			if (x.is ("Notebook")) { nb->name = x.str ("name"); nb->color = x.color ("color", 0x2F6FD0); }
			else if (x.is ("Group"))
			{
				group = x.str ("name");
				if (!x.num ("open", 1)) nb->closedGroups.push_back (group);
				if (x.empty ()) group.clear ();
			}
			else if (x.is ("Section"))
			{
				Section s;
				std::string id = x.str ("id");
				if (id.empty () || id.size () > 10) continue;
				snprintf (s.id, sizeof s.id, "%s", id.c_str ());
				s.name = x.str ("name"); s.color = x.color ("color", 0xC85A12); s.group = group; s.loaded = false;
				nb->secs.push_back (s);
			}
		}
	}
	delete[] b;
	if (nb->name.empty ())
	{
		size_t a = path.find_last_of ('/'), e = path.rfind (".folio");
		nb->name = path.substr (a == std::string::npos ? 0 : a + 1, e != std::string::npos && e > a ? e - a - 1 : std::string::npos);
	}
	return nb;
}

// The lock: a file in the folder while a Folio has the notebook open (another one opens it read-only: later).
static void notebook_lock (Notebook &nb)
{
	nb.lockFd = open ((nb.path + "/.lock").c_str (), O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (nb.lockFd >= 0) { char t[32]; int k = snprintf (t, sizeof t, "%d\n", (int) getpid ()); if (write (nb.lockFd, t, (size_t) k) < 0) { } }
}
static void notebook_unlock (Notebook &nb)
{
	if (nb.lockFd < 0) return;
	close (nb.lockFd); nb.lockFd = -1;
	unlink ((nb.path + "/.lock").c_str ());
}

// ---- a page: its note containers (Letters' documents) -------------------------------------------------------------
enum { BK_TEXT, BK_IMAGE, BK_FILE, BK_SHEET, BK_OTHER, BK_DIAGRAM };	// a box's kind: note container (or the title), image, attached file, a piece of Sheet,
						// an object of a later version of Folio (kept as written, raw), a diagram (diagobj.h)
struct Box
{
	int kind;			// BK_*
	char id[12];
	int x, y, w;			// on the page (px at 100 %): its text's left, top, width
	int h;				// its text's height (laid out)
	Doc doc;			// its text (while the box is edited, it is in wr::g_doc and this one is empty)
	Pos caret, anchor;		// its selection, kept while another box is edited
	bool title;			// the page's title
	std::vector<int> py;		// each paragraph's top (1/64 px from the box's top), laid out
	// an image, a file: its copy in the notebook ("media/<hash>/<name>"), its name, its size (bytes)
	std::string src, name;
	long long size;
	unsigned *px; int iw, ih;	// an image's pixels (0xAARRGGBB), read when first drawn
	unsigned *cache; int cw, ch;	// ... scaled to its size on the page
	bool pxTried;			// (read once: 0 pixels after it, a file it cannot read)
	void *ext;			// a piece of Sheet: its workbook (sheetobj.h), 0 until read
	long long extMtime;		// ... its file's date when read (changed by Sheet: read again)
	std::string raw;		// BK_OTHER: its element, written back as it was read
	// the pocket layout (page.h, g_column): the box shown in one column, its own place kept here and written
	bool inCol;
	int hx, hy, hw, hh;
};
static inline int box_x (const Box *b) { return b->inCol ? b->hx : b->x; }	// (its place on the page, as written)
static inline int box_y (const Box *b) { return b->inCol ? b->hy : b->y; }
static inline int box_w (const Box *b) { return b->inCol ? b->hw : b->w; }
static inline int box_h (const Box *b) { return b->inCol ? b->hh : b->h; }
static void (*g_extFree) (Box *b);		// (sheetobj.h: a workbook freed)
// A secured passage (DESIGN-CARNET.md §14): Argon2id of the password and its salt, AES-256-GCM; all in base64. Its
// place in the text is a field (Letters' FK_APP) whose argument is its id; the page keeps the passages by id.
struct Secret
{
	std::string salt, nonce, ct;	// 16 bytes, 12 bytes, the text encrypted with its tag (16 bytes) at the end
	std::string hint;		// (readable by anyone: the user's choice)
	int mkib, iter;			// Argon2id's memory (KiB) and passes
};
struct Page
{
	char id[12];
	Notebook *nb; int sec;		// where it is (the section's index in nb->secs)
	long long created;		// (seconds)
	std::vector<Box *> boxes;	// boxes[0]: the title
	bool dirty;			// changed since it was written
	unsigned changedAt;		// (ticks of the last change: written a second later)
	std::map<std::string, Secret> secrets;	// its secured passages, by id
	int color;			// its paper (PAGE_COLORS, 0: the theme's)
	int rules;			// its rule lines: 0 none, 1 lined, 2 a 5 mm grid, 3 a 1 cm grid
	bool readOnly;			// (a version, a page in the recycle bin: looked at, not changed)
};
static const Page *s_ioPage;			// (the page being written or read: its secured passages)
static Page *s_inPage;

// ---- base64 (RFC 4648) ----------------------------------------------------------------------------------------------
static std::string b64_encode (const unsigned char *b, size_t n)
{
	static const char A[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	std::string o;
	for (size_t i = 0; i < n; i += 3)
	{
		unsigned v = (unsigned) b[i] << 16 | (i + 1 < n ? (unsigned) b[i + 1] << 8 : 0) | (i + 2 < n ? b[i + 2] : 0);
		o += A[v >> 18 & 63]; o += A[v >> 12 & 63];
		o += i + 1 < n ? A[v >> 6 & 63] : '='; o += i + 2 < n ? A[v & 63] : '=';
	}
	return o;
}
static std::string b64_decode (const std::string &s)
{
	std::string o;
	unsigned v = 0; int k = 0;
	for (char c : s)
	{
		int d = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1;
		if (d < 0) continue;
		v = v << 6 | (unsigned) d;
		if (++k == 4) { o += (char) (v >> 16); o += (char) (v >> 8 & 255); o += (char) (v & 255); v = 0; k = 0; }
	}
	if (k == 2) o += (char) (v >> 4);
	else if (k == 3) { o += (char) (v >> 10); o += (char) (v >> 2 & 255); }
	return o;
}

static Box *box_new (bool title)
{
	Box *b = new Box;
	b->kind = BK_TEXT;
	new_id (b->id);
	b->x = b->y = 0; b->w = 600; b->h = 0;
	doc_init (b->doc);
	b->caret = b->anchor = mkpos (0, 0);
	b->title = title;
	b->size = 0; b->px = 0; b->iw = b->ih = 0; b->cache = 0; b->cw = b->ch = 0; b->pxTried = false; b->ext = 0; b->extMtime = 0;
	b->inCol = false; b->hx = b->hy = b->hw = b->hh = 0;
	return b;
}
static void box_free (Box *b) { if (b->ext && g_extFree) g_extFree (b); doc_clear (b->doc); delete[] b->px; delete[] b->cache; delete b; }
static void page_free (Page *p) { if (!p) return; for (Box *b : p->boxes) box_free (b); delete p; }

// The text of a box as plain UTF-8 (paragraphs on lines): the page's title, the search.
static std::string doc_plain (const Doc &d)
{
	std::string o;
	for (int i = 0; i < d.n; i++)
	{
		if (i) o += '\n';
		const Para *q = d.p[i];
		for (int k = 0; k < q->len; k++)
		{
			unsigned c = q->ch[k];
			if (c == OBJ_CHAR || c == FIELD_CHAR) continue;
			char u[8]; int m = tf_utf8 (c, u); o.append (u, (size_t) m);
		}
	}
	return o;
}

// ---- a page written --------------------------------------------------------------------------------------------
static const char *const STYLE_KEYS[] = { "p", "h1", "h2", "h3", "title", "subtitle", "quote", "code" };
enum { NSTYLE_KEYS = 8 };

static void para_write (std::string &o, const Doc &d, const Para *q, const char *indent)
{
	o += indent; o += "<OE";
	int st = q->pf.style < NSTYLE_KEYS ? q->pf.style : 0;
	if (st) xattr (o, "style", STYLE_KEYS[st]);
	if (q->pf.align) xattr (o, "align", q->pf.align == AL_CENTER ? "center" : q->pf.align == AL_RIGHT ? "right" : "justify");
	if (q->pf.list) { xattr (o, "list", q->pf.list == LS_BULLET ? "bullet" : "number"); xattr (o, "level", q->pf.level); }
	if (q->pf.left) xattr (o, "left", q->pf.left);
	if (q->pf.first) xattr (o, "first", q->pf.first);
	if (q->pf.tag) { xattr (o, "tag", q->pf.tag & 0x7F); if (q->pf.tag & 0x80) o += " done=\"1\""; }
	if (q->len == 0)
	{
		const CharFmt &f = d.fmt[q->endCf];
		if (f.size != STYLES[st].size) xattr (o, "sz", f.size);
		o += "/>\n";
		return;
	}
	o += '>';
	for (int i = 0; i < q->len; )
	{
		const CharFmt &f = d.fmt[q->cf[i]];
		if (q->ch[i] == FIELD_CHAR)						// (a secured passage: its encrypted text)
		{
			if (f.fld > 0 && f.fld <= d.nfld && d.fld[f.fld - 1].kind == FK_APP && s_ioPage)
			{
				auto it = s_ioPage->secrets.find (d.fld[f.fld - 1].arg);
				if (it != s_ioPage->secrets.end ())
				{
					const Secret &k = it->second;
					o += "<Secure"; xattr (o, "id", d.fld[f.fld - 1].arg); xattr (o, "salt", k.salt.c_str ()); xattr (o, "nonce", k.nonce.c_str ());
					char t[48]; snprintf (t, sizeof t, "argon2id:%d:%d:1", k.mkib, k.iter); xattr (o, "kdf", t);
					if (!k.hint.empty ()) xattr (o, "hint", k.hint.c_str ());
					o += '>'; o += k.ct; o += "</Secure>";
				}
			}
			i++;
			continue;
		}
		int j = i;
		while (j < q->len && q->cf[j] == q->cf[i] && q->ch[j] != FIELD_CHAR) j++;
		o += "<T";
		const Style &sty = STYLES[st];
		if (sicmp (d.fontName[f.font], sty.font) != 0) xattr (o, "font", d.fontName[f.font]);
		if (f.size != sty.size) xattr (o, "sz", f.size);
		if ((f.flags & CF_BOLD) != (sty.flags & CF_BOLD)) xattr (o, "b", f.flags & CF_BOLD ? 1 : 0);
		if ((f.flags & CF_ITALIC) != (sty.flags & CF_ITALIC)) xattr (o, "i", f.flags & CF_ITALIC ? 1 : 0);
		if (f.flags & CF_UNDER) o += " u=\"1\"";
		if (f.flags & CF_STRIKE) o += " s=\"1\"";
		if (f.flags & CF_SUPER) o += " sup=\"1\"";
		if (f.flags & CF_SUB) o += " sub=\"1\"";
		if (f.color != sty.color) { if (f.color == AUTO) o += " color=\"auto\""; else xattr_color (o, "color", f.color); }
		if (f.hilite != AUTO) xattr_color (o, "hl", f.hilite);
		o += '>';
		std::string t;
		for (int k = i; k < j; k++)
		{
			unsigned c = q->ch[k];
			if (c == OBJ_CHAR || c == FIELD_CHAR) continue;
			if (c == 0x0B) { t += '\n'; continue; }			// (a line break)
			if (c < 32 && c != '\t') continue;
			char u[8]; int m = tf_utf8 (c, u); t.append (u, (size_t) m);
		}
		xesc (o, t.c_str (), (int) t.size ());
		o += "</T>";
		i = j;
	}
	o += "</OE>\n";
}

// A table (its run from paragraph i) as OneNote writes one, in an <OE> of its own: <Table> (its lines' kind, width,
// colour), <Columns> (their widths: OneNote's in points, ours in twips), <Row>s of <Cell>s (spans, shading; a cell
// under another's span: covered="1", empty), each with its paragraphs in <OEChildren>. -> the paragraph after it.
static int table_write (std::string &o, const Doc &d, int i)
{
	const Table *t = para_table (d, d.p[i]);
	int j = i + 1;
	while (j < d.n && d.p[j]->pf.tbl == d.p[i]->pf.tbl) j++;
	o += "  <OE><Table";
	xattr (o, "bordersVisible", t->border == TB_NONE ? "false" : "true");
	xattr (o, "border", t->border == TB_ALL ? "all" : t->border == TB_NONE ? "none" : t->border == TB_OUTER ? "outer" : "rows");
	xattr (o, "bw", t->bw);
	if (t->bcolor != AUTO) xattr_color (o, "bcolor", t->bcolor);
	if (t->header) o += " header=\"1\"";
	if (t->indent) xattr (o, "indent", t->indent);
	o += ">\n   <Columns>";
	for (int c = 0; c < t->ncols; c++)
	{
		char w[24]; snprintf (w, sizeof w, "%.2f", t->colW[c] / 20.0);
		o += "<Column"; xattr (o, "index", c); xattr (o, "width", w); xattr (o, "tw", t->colW[c]); o += "/>";
	}
	o += "</Columns>\n";
	for (int r = 0; r < t->nrows; r++)
	{
		o += "   <Row";
		if (t->rowH[r]) xattr (o, "h", t->rowH[r]);
		o += ">\n";
		for (int c = 0; c < t->ncols; c++)
		{
			const TCell &k = tcell (t, r, c);
			if (k.covered) { o += "    <Cell covered=\"1\"/>\n"; continue; }
			o += "    <Cell";
			if (k.cs > 1) xattr (o, "colSpan", k.cs);
			if (k.rs > 1) xattr (o, "rowSpan", k.rs);
			if (k.fill != AUTO) xattr_color (o, "shadingColor", k.fill);
			o += ">\n     <OEChildren>\n";
			for (int m = i; m < j; m++) if (d.p[m]->pf.row == r && d.p[m]->pf.col == c) para_write (o, d, d.p[m], "      ");
			o += "     </OEChildren>\n    </Cell>\n";
		}
		o += "   </Row>\n";
	}
	o += "  </Table></OE>\n";
	return j;
}

static std::string page_xml (const Page &pg)
{
	s_ioPage = &pg;
	std::string o = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<Page";
	xattr (o, "id", pg.id);
	char t[24]; snprintf (t, sizeof t, "%lld", pg.created); xattr (o, "created", t);
	if (pg.color) xattr (o, "color", pg.color);
	if (pg.rules) xattr (o, "rules", pg.rules);
	o += ">\n";
	for (const Box *b : pg.boxes)
	{
		const Doc &d = b->doc;
		if (b->kind == BK_OTHER) { o += " "; o += b->raw; o += "\n"; continue; }	// (as it was read)
		if (b->kind == BK_DIAGRAM)
		{
			o += " <Embedded kind=\"diagram\""; xattr (o, "id", b->id); xattr (o, "x", box_x (b)); xattr (o, "y", box_y (b));
			xattr (o, "w", box_w (b)); xattr (o, "h", box_h (b)); xattr (o, "src", b->src.c_str ()); xattr (o, "name", b->name.c_str ());
			o += "/>\n";
			continue;
		}
		if (b->kind == BK_SHEET)
		{
			o += " <Embedded kind=\"sheet\""; xattr (o, "id", b->id); xattr (o, "x", box_x (b)); xattr (o, "y", box_y (b));
			xattr (o, "src", b->src.c_str ()); xattr (o, "name", b->name.c_str ());
			o += "/>\n";
			continue;
		}
		if (b->kind != BK_TEXT)
		{
			o += b->kind == BK_IMAGE ? " <Image" : " <InsertedFile";
			xattr (o, "id", b->id); xattr (o, "x", box_x (b)); xattr (o, "y", box_y (b));
			if (b->kind == BK_IMAGE) { xattr (o, "w", box_w (b)); xattr (o, "h", box_h (b)); }
			xattr (o, "src", b->src.c_str ()); xattr (o, "name", b->name.c_str ());
			char t[24]; snprintf (t, sizeof t, "%lld", b->size); xattr (o, "size", t);
			o += "/>\n";
			continue;
		}
		if (b->title) o += " <Title>\n";
		else
		{
			o += " <Outline"; xattr (o, "id", b->id); xattr (o, "x", box_x (b)); xattr (o, "y", box_y (b)); xattr (o, "w", box_w (b));
			o += ">\n";
		}
		for (int i = 0; i < d.n; )
		{
			if (in_table (d.p[i]) && para_table (d, d.p[i])) { i = table_write (o, d, i); continue; }
			para_write (o, d, d.p[i], "  ");
			i++;
		}
		o += b->title ? " </Title>\n" : " </Outline>\n";
	}
	o += "</Page>\n";
	return o;
}

// ---- a page read ---------------------------------------------------------------------------------------------------
static int style_key (const std::string &s)
{
	for (int i = 0; i < NSTYLE_KEYS; i++) if (s == STYLE_KEYS[i]) return i;
	return ST_NORMAL;
}
static int utf8_cps (const std::string &s, unsigned *out, int cap)
{
	int n = 0;
	for (size_t i = 0; i < s.size () && n < cap; )
	{
		unsigned c = (unsigned char) s[i];
		int k = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
		if (k == 1) { out[n++] = c == '\n' ? 0x0B : c; i++; continue; }
		unsigned v = c & (k == 2 ? 0x1F : k == 3 ? 0x0F : 0x07);
		for (int j = 1; j < k && i + j < s.size (); j++) v = v << 6 | ((unsigned char) s[i + j] & 0x3F);
		out[n++] = v; i += (size_t) k;
	}
	return n;
}

// One <OE> (its START just read): a paragraph of d.
static void table_read (Xml &x, Doc &d);
static bool s_inTable;				// (a table's cell being read: no table in it)
static Para *para_read (Xml &x, Doc &d)
{
	int st = style_key (x.str ("style"));
	Para *q = para_styled (d, st);
	std::string al = x.str ("align");
	if (al == "center") q->pf.align = AL_CENTER; else if (al == "right") q->pf.align = AL_RIGHT; else if (al == "justify") q->pf.align = AL_JUSTIFY;
	std::string li = x.str ("list");
	if (li == "bullet" || li == "number")
	{
		q->pf.list = li == "bullet" ? LS_BULLET : LS_NUMBER;
		q->pf.level = (unsigned char) wclamp (x.num ("level", 0), 0, 5);
	}
	q->pf.left = (short) wclamp (x.num ("left", q->pf.left), 0, 20000);
	q->pf.first = (short) wclamp (x.num ("first", q->pf.first), -10000, 10000);
	int tag = wclamp (x.num ("tag", 0), 0, 127);
	q->pf.tag = (unsigned char) (tag | (tag && x.num ("done", 0) ? 0x80 : 0));
	CharFmt base = style_fmt (d, st);
	int sz = x.num ("sz", 0);
	if (sz > 0) { CharFmt f = base; f.size = (short) wclamp (sz, 8, 600); q->endCf = doc_fmt (d, f); }
	if (x.empty ()) { x.next (); return q; }
	for (int e; (e = x.next ()) != DKX_EOF; )
	{
		if (e == DKX_END && x.is ("OE")) break;
		if (e != DKX_START) continue;
		if (x.is ("Secure"))
		{
			std::string id = x.str ("id");
			Secret k;
			k.salt = x.str ("salt"); k.nonce = x.str ("nonce"); k.hint = x.str ("hint");
			std::string kdf = x.str ("kdf");
			k.mkib = 65536; k.iter = 3;
			if (sscanf (kdf.c_str (), "argon2id:%d:%d", &k.mkib, &k.iter) != 2 || k.mkib < 8 || k.mkib > (1 << 22) || k.iter < 1 || k.iter > 64) { x.skip (); continue; }
			if (!x.empty ())
				for (int e2; (e2 = x.next ()) != DKX_EOF; )
				{
					if (e2 == DKX_TEXT) k.ct += x.text ();
					else if (e2 == DKX_END && x.is ("Secure")) break;
				}
			else x.next ();
			if (id.empty () || id.size () > 40 || !s_inPage) continue;
			s_inPage->secrets[id] = k;
			CharFmt f = base; f.fld = doc_field (d, FK_APP, id.c_str ());
			unsigned fc = FIELD_CHAR;
			para_insert (q, q->len, &fc, 1, doc_fmt (d, f));
			continue;
		}
		if (x.is ("Table") && !s_inTable) { table_read (x, d); q->pf.tbl = -1; continue; }	// (its paragraphs put in d: this one dropped)
		if (!x.is ("T")) { x.skip (); continue; }
		CharFmt f = base;
		std::string font = x.str ("font");
		if (!font.empty ()) f.font = (short) doc_font (d, font.c_str ());
		int s2 = x.num ("sz", 0); if (s2 > 0) f.size = (short) wclamp (s2, 8, 600);
		int b = x.num ("b", -1); if (b >= 0) f.flags = (unsigned short) (b ? f.flags | CF_BOLD : f.flags & ~CF_BOLD);
		int it = x.num ("i", -1); if (it >= 0) f.flags = (unsigned short) (it ? f.flags | CF_ITALIC : f.flags & ~CF_ITALIC);
		if (x.num ("u", 0)) f.flags |= CF_UNDER;
		if (x.num ("s", 0)) f.flags |= CF_STRIKE;
		if (x.num ("sup", 0)) f.flags |= CF_SUPER;
		if (x.num ("sub", 0)) f.flags |= CF_SUB;
		std::string c = x.str ("color");
		if (c == "auto") f.color = AUTO; else if (!c.empty ()) f.color = (unsigned) dk_color_parse ((long) c.c_str (), 0);
		std::string h = x.str ("hl");
		if (!h.empty ()) f.hilite = (unsigned) dk_color_parse ((long) h.c_str (), 0xFFF07A);
		unsigned short cf = doc_fmt (d, f);
		if (x.empty ()) { x.next (); continue; }
		std::string text;
		for (int e2; (e2 = x.next ()) != DKX_EOF; )
		{
			if (e2 == DKX_TEXT) text += x.text ();
			else if (e2 == DKX_END && x.is ("T")) break;
			else if (e2 == DKX_START) x.skip ();
		}
		unsigned *u = new unsigned[text.size () + 1];
		int n = utf8_cps (text, u, (int) text.size () + 1);
		para_insert (q, q->len, u, n, cf);
		delete[] u;
		q->endCf = cf;
	}
	return q;
}

// The boxes of a page file (0: not read).
static Page *page_load_path (Notebook *nb, int sec, const char *pid, const std::string &path);
static Page *page_load (Notebook *nb, int sec, const char *pid) { return page_load_path (nb, sec, pid, page_file (*nb, nb->secs[sec], pid)); }
// A page read from a file of its own (a version, a page in the recycle bin): from path.
// A <Table> (its START just read) -> its paragraphs, put at the end of d, in a new table of d.
static void table_read (Xml &x, Doc &d)
{
	struct RCell { int cs, rs; bool covered; unsigned fill; std::vector<Para *> p; };
	std::vector<std::vector<RCell>> rows;
	std::vector<int> cols, rowH;
	std::string bd = x.str ("border"), bv = x.str ("bordersVisible");
	int border = bd == "none" ? TB_NONE : bd == "outer" ? TB_OUTER : bd == "rows" ? TB_ROWS : bd == "all" ? TB_ALL : bv == "false" ? TB_NONE : TB_ALL;
	int bw = wclamp (x.num ("bw", 4), 1, 48), indent = wclamp (x.num ("indent", 0), 0, 20000);
	std::string bc = x.str ("bcolor");
	unsigned bcolor = bc.empty () ? 0x9AA3AF : (unsigned) dk_color_parse ((long) bc.c_str (), 0x9AA3AF);
	bool header = x.num ("header", 0) != 0;
	if (x.empty ()) { x.next (); return; }
	s_inTable = true;
	for (int e; (e = x.next ()) != DKX_EOF; )
	{
		if (e == DKX_END && x.is ("Table")) break;
		if (e != DKX_START) continue;
		if (x.is ("Columns") || x.is ("OEChildren")) continue;
		if (x.is ("Column"))
		{
			int tw = x.num ("tw", 0);
			if (tw <= 0) tw = (int) (atof (x.str ("width").c_str ()) * 20);
			if (cols.size () < (size_t) MAXCOLS) cols.push_back (wclamp (tw > 0 ? tw : 1440, 120, 40000));
			if (x.empty ()) x.next ();
		}
		else if (x.is ("Row")) { if (rows.size () < 500) { rows.push_back ({}); rowH.push_back (wclamp (x.num ("h", 0), 0, 30000)); } else x.skip (); }
		else if (x.is ("Cell") && !rows.empty ())
		{
			RCell k; k.cs = wclamp (x.num ("colSpan", 1), 1, (int) MAXCOLS); k.rs = wclamp (x.num ("rowSpan", 1), 1, 500);
			k.covered = x.num ("covered", 0) != 0;
			std::string sc = x.str ("shadingColor");
			k.fill = sc.empty () ? AUTO : (unsigned) dk_color_parse ((long) sc.c_str (), 0xFFFFFF);
			rows.back ().push_back (k);
			if (x.empty ()) x.next ();
		}
		else if (x.is ("OE") && !rows.empty () && !rows.back ().empty ()) rows.back ().back ().p.push_back (para_read (x, d));
		else x.skip ();
	}
	s_inTable = false;
	int nr = (int) rows.size (), nc = (int) cols.size ();
	for (auto &r : rows) nc = wmax (nc, (int) r.size ());
	nc = wmin (nc, (int) MAXCOLS);
	if (nr == 0 || nc == 0) { for (auto &r : rows) for (auto &k : r) for (Para *q : k.p) para_free (q); return; }
	Table *t = table_alloc (nr, nc);
	for (int c = 0; c < nc; c++) t->colW[c] = c < (int) cols.size () ? cols[(size_t) c] : 1440;
	for (int r = 0; r < nr; r++) t->rowH[r] = (short) wmin (rowH[(size_t) r], 30000);
	for (int r = 0; r < nr; r++)					// (the spans, clamped; the cells under them: covered)
		for (int c = 0; c < nc && c < (int) rows[(size_t) r].size (); c++)
		{
			const RCell &k = rows[(size_t) r][(size_t) c];
			TCell &tc = tcell (t, r, c);
			tc.fill = k.fill;
			if (tc.covered || k.covered) continue;
			tc.cs = (unsigned char) wmin (k.cs, nc - c); tc.rs = (unsigned char) wmin (wmin (k.rs, nr - r), 255);
			for (int rr = r; rr < r + tc.rs; rr++) for (int cc = c; cc < c + tc.cs; cc++) if (rr != r || cc != c) tcell (t, rr, cc).covered = true;
		}
	t->border = (unsigned char) border; t->bw = (unsigned char) bw; t->bcolor = bcolor; t->header = header; t->indent = indent;
	int idx = doc_table (d, t);
	for (int r = 0; r < nr; r++)
		for (int c = 0; c < nc; c++)
		{
			std::vector<Para *> ps;
			if (c < (int) rows[(size_t) r].size ()) ps.swap (rows[(size_t) r][(size_t) c].p);
			if (tcell (t, r, c).covered) { for (Para *q : ps) para_free (q); continue; }
			if (ps.empty ()) { Para *e = para_styled (d, ST_NORMAL); e->pf.after = 0; ps.push_back (e); }
			for (Para *q : ps) { q->pf.tbl = (short) idx; q->pf.row = (short) r; q->pf.col = (short) c; q->pf.after = 0; q->pf.line = 100; doc_put (d, d.n, q); }	// (a cell's spacing: as Insert > Table makes it)
		}
}

static Page *page_parse (Notebook *nb, int sec, const char *pid, const char *buf, int n);
static Page *page_load_path (Notebook *nb, int sec, const char *pid, const std::string &path)
{
	int n = 0;
	char *buf = read_all (path, &n);
	if (!buf) return 0;
	Page *pg = page_parse (nb, sec, pid, buf, n);
	delete[] buf;
	return pg;
}
// A page from its XML (a file's, a template's).
static Page *page_parse (Notebook *nb, int sec, const char *pid, const char *buf, int n)
{
	Page *pg = new Page;
	snprintf (pg->id, sizeof pg->id, "%s", pid);
	pg->nb = nb; pg->sec = sec; pg->created = 0; pg->dirty = false; pg->changedAt = 0; pg->color = pg->rules = 0; pg->readOnly = false;
	s_inPage = pg;
	{
		Xml x (buf, n);
		Box *cur = 0;
		for (int e; (e = x.next ()) != DKX_EOF; )
		{
			if (e == DKX_END && (x.is ("Title") || x.is ("Outline"))) { cur = 0; continue; }
			if (e != DKX_START) continue;
			if (x.is ("Page")) { pg->created = atoll (x.str ("created").c_str ()); pg->color = wclamp (x.num ("color", 0), 0, 6); pg->rules = wclamp (x.num ("rules", 0), 0, 3); }
			else if (x.is ("Title") || x.is ("Outline"))
			{
				bool title = x.is ("Title");
				if (title && !pg->boxes.empty () && pg->boxes[0]->title) { x.skip (); continue; }
				cur = box_new (title);
				if (!title)
				{
					std::string id = x.str ("id");
					if (!id.empty () && id.size () <= 10) snprintf (cur->id, sizeof cur->id, "%s", id.c_str ());
					cur->x = wclamp (x.num ("x", 40), 0, 20000);
					cur->y = wclamp (x.num ("y", 120), 0, 200000);
					cur->w = wclamp (x.num ("w", 600), 80, 8000);
				}
				if (title) pg->boxes.insert (pg->boxes.begin (), cur); else pg->boxes.push_back (cur);
				if (x.empty ()) { x.next (); cur = 0; }
			}
			else if (x.is ("OE") && cur)
			{
				Para *q = para_read (x, cur->doc);
				if (q->pf.tbl == -1) para_free (q);			// (an <OE> holding a table)
				else doc_put (cur->doc, cur->doc.n, q);
			}
			else if (x.is ("Embedded") && !cur)
			{
				Box *o = box_new (false);
				o->kind = BK_SHEET;
				std::string id = x.str ("id");
				if (!id.empty () && id.size () <= 10) snprintf (o->id, sizeof o->id, "%s", id.c_str ());
				o->x = wclamp (x.num ("x", 40), 0, 20000); o->y = wclamp (x.num ("y", 120), 0, 200000);
				o->w = 200; o->h = 60;
				o->src = x.str ("src"); o->name = x.str ("name");
				bool diagram = x.str ("kind") == "diagram" && o->src.compare (0, 6, "embed/") == 0 && o->src.find ("..") == std::string::npos;
				if (diagram)							// (a diagram: src/lib/diagram's format, drawn at w x h)
				{
					o->kind = BK_DIAGRAM;
					o->w = wclamp (x.num ("w", 480), 40, 8000); o->h = wclamp (x.num ("h", 240), 30, 8000);
					pg->boxes.push_back (o);
					if (!x.empty ()) x.skip ();
					continue;
				}
				if (x.str ("kind") != "sheet" || o->src.compare (0, 6, "embed/") != 0 || o->src.find ("..") != std::string::npos)
				{									// (an object of a later Folio: kept as it is, never lost)
					o->kind = BK_OTHER; o->name = x.str ("kind");
					o->w = wclamp (x.num ("w", 240), 40, 8000); o->h = wclamp (x.num ("h", 120), 30, 8000);
					o->raw = x.raw ();
					pg->boxes.push_back (o);
					continue;
				}
				pg->boxes.push_back (o);
				if (!x.empty ()) x.skip ();
			}
			else if ((x.is ("Image") || x.is ("InsertedFile")) && !cur)
			{
				Box *o = box_new (false);
				o->kind = x.is ("Image") ? BK_IMAGE : BK_FILE;
				std::string id = x.str ("id");
				if (!id.empty () && id.size () <= 10) snprintf (o->id, sizeof o->id, "%s", id.c_str ());
				o->x = wclamp (x.num ("x", 40), 0, 20000); o->y = wclamp (x.num ("y", 120), 0, 200000);
				o->w = wclamp (x.num ("w", 132), 8, 8000); o->h = wclamp (x.num ("h", 112), 8, 8000);
				o->src = x.str ("src"); o->name = x.str ("name"); o->size = atoll (x.str ("size").c_str ());
				if (o->src.compare (0, 6, "media/") != 0 || o->src.find ("..") != std::string::npos) { box_free (o); x.skip (); continue; }
				pg->boxes.push_back (o);
				if (!x.empty ()) x.skip ();
			}
			else if (!cur)							// (anything else of a later Folio, on the page: kept as written)
			{
				char nm[64]; long k = dk_xml_name (x.r, (long) nm, sizeof nm - 1); nm[k > 0 && k < (long) sizeof nm ? k : 0] = 0;
				Box *o = box_new (false);
				o->kind = BK_OTHER; o->name = nm;
				bool placed = !x.str ("x").empty ();
				o->x = wclamp (x.num ("x", 40), 0, 20000); o->y = wclamp (x.num ("y", 120), 0, 200000);
				o->w = placed ? wclamp (x.num ("w", 240), 40, 8000) : 0; o->h = placed ? wclamp (x.num ("h", 120), 30, 8000) : 0;	// (no place: not shown)
				o->raw = x.raw ();
				pg->boxes.push_back (o);
			}
			else x.skip ();
		}
	}
	s_inPage = 0;
	if (pg->boxes.empty () || !pg->boxes[0]->title) pg->boxes.insert (pg->boxes.begin (), box_new (true));
	for (Box *b : pg->boxes)					// (a box that ends with a table: a paragraph after it, to write on)
		if (b->kind == BK_TEXT && b->doc.n && in_table (b->doc.p[b->doc.n - 1])) doc_put (b->doc, b->doc.n, para_styled (b->doc, ST_NORMAL));
	for (Box *b : pg->boxes) if (b->kind == BK_TEXT && b->doc.n == 0) doc_put (b->doc, 0, para_styled (b->doc, b->title ? ST_TITLE : ST_NORMAL));
	return pg;
}

static bool page_save (Page &pg)
{
	Section &s = pg.nb->secs[pg.sec];
	make_dirs (sec_dir (*pg.nb, s));
	bool ok = write_all (page_file (*pg.nb, s, pg.id), page_xml (pg));
	if (ok) pg.dirty = false;
	return ok;
}

// A new empty page (its title: the box at boxes[0]).
static Page *page_new (Notebook *nb, int sec)
{
	Page *pg = new Page;
	new_id (pg->id);
	pg->nb = nb; pg->sec = sec; pg->created = (long long) time (0); pg->dirty = true; pg->changedAt = 0; pg->color = pg->rules = 0; pg->readOnly = false;
	Box *t = box_new (true);
	doc_put (t->doc, 0, para_styled (t->doc, ST_TITLE));
	pg->boxes.push_back (t);
	return pg;
}

// A new notebook in folder dir: "<dir>/<name>.folio", with a first section ("Notes rapides") and its first page.
static Notebook *notebook_create (const std::string &dir, const std::string &name, unsigned color, const char *firstSection)
{
	std::string clean;
	for (char c : name) clean += (c == '/' || c == ':' || c == '\\' || (unsigned char) c < 32) ? '-' : c;
	if (clean.empty ()) clean = "Carnet";
	std::string path = dir + "/" + clean + ".folio";
	for (int k = 2; is_dir (path) && k < 100; k++) path = dir + "/" + clean + " " + std::to_string (k) + ".folio";
	make_dirs (path);
	Notebook *nb = new Notebook;
	nb->path = path; nb->name = name; nb->color = color; nb->lockFd = -1;
	Section s;
	new_id (s.id); s.name = firstSection; s.color = 0xA87A00; s.loaded = true;
	nb->secs.push_back (s);
	if (!notebook_save (*nb) || !section_save (*nb, nb->secs[0])) { delete nb; return 0; }
	return nb;
}

// ---- the media: images and files, copied into the notebook -------------------------------------------------------
// SHA-1 (FIPS 180-4) of the bytes: a file's place in media/ (the same image pasted twice is kept once).
static std::string sha1_hex (const unsigned char *m, size_t n)
{
	unsigned h[5] = { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0 };
	auto rol = [] (unsigned v, int k) { return v << k | v >> (32 - k); };
	unsigned long long bits = (unsigned long long) n * 8;
	size_t total = ((n + 8) / 64 + 1) * 64;
	unsigned char blk[64];
	for (size_t off = 0; off < total; off += 64)
	{
		for (int i = 0; i < 64; i++)
		{
			size_t k = off + (size_t) i;
			blk[i] = k < n ? m[k] : k == n ? 0x80 : 0;
			if (k >= total - 8) blk[i] = (unsigned char) (bits >> (8 * (total - 1 - k)));
		}
		unsigned w[80];
		for (int i = 0; i < 16; i++) w[i] = (unsigned) blk[4 * i] << 24 | (unsigned) blk[4 * i + 1] << 16 | (unsigned) blk[4 * i + 2] << 8 | blk[4 * i + 3];
		for (int i = 16; i < 80; i++) w[i] = rol (w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
		unsigned a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
		for (int i = 0; i < 80; i++)
		{
			unsigned f, k;
			if (i < 20) { f = (b & c) | (~b & d); k = 0x5A827999; }
			else if (i < 40) { f = b ^ c ^ d; k = 0x6ED9EBA1; }
			else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDC; }
			else { f = b ^ c ^ d; k = 0xCA62C1D6; }
			unsigned t = rol (a, 5) + f + e + k + w[i];
			e = d; d = c; c = rol (b, 30); b = a; a = t;
		}
		h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
	}
	char o[41];
	for (int i = 0; i < 5; i++) snprintf (o + 8 * i, 9, "%08x", h[i]);
	return std::string (o, 40);
}
// A file's name made safe for the notebook's folder (no folder, no control character).
static std::string safe_name (const std::string &name)
{
	std::string s;
	size_t a = name.find_last_of ('/');
	for (char c : name.substr (a == std::string::npos ? 0 : a + 1)) s += (c == ':' || c == '\\' || (unsigned char) c < 32) ? '-' : c;
	if (s.empty () || s == "." || s == "..") s = "fichier";
	return s;
}
// The bytes kept in the notebook: "media/<hash>/<name>" (written once; the same bytes reuse it).
static std::string media_add (const Notebook &nb, const unsigned char *b, size_t n, const std::string &name)
{
	std::string rel = "media/" + sha1_hex (b, n).substr (0, 20) + "/" + safe_name (name);
	std::string abs = nb.path + "/" + rel;
	struct stat st;
	if (stat (abs.c_str (), &st) != 0 || (size_t) st.st_size != n)
	{
		make_dirs (abs.substr (0, abs.find_last_of ('/')));
		if (!write_all (abs, std::string ((const char *) b, n))) return std::string ();
	}
	return rel;
}

// ---- the recycle bin of a notebook: trash/<id>.xml (a page) or trash/s<id>/ (a section), and <id>.info -------------
// .info: one value a line, « key=value »: kind (page, section), sec (the section the page was in), title, when (s), level.
struct TrashEntry { bool section; std::string id, sec, title; long long when; int level; };
static std::string trash_dir (const Notebook &nb) { return nb.path + "/trash"; }
static void trash_note (const Notebook &nb, const TrashEntry &e)
{
	std::string o = std::string ("kind=") + (e.section ? "section" : "page") + "\nsec=" + e.sec + "\ntitle=" + e.title
	              + "\nwhen=" + std::to_string (e.when) + "\nlevel=" + std::to_string (e.level) + "\n";
	make_dirs (trash_dir (nb));
	write_all (trash_dir (nb) + "/" + e.id + ".info", o);
}
static std::vector<TrashEntry> trash_list (const Notebook &nb)
{
	std::vector<TrashEntry> v;
	DIR *d = opendir (trash_dir (nb).c_str ());
	if (!d) return v;
	for (struct dirent *de; (de = readdir (d)) != 0; )
	{
		std::string n = de->d_name;
		if (n.size () < 6 || n.compare (n.size () - 5, 5, ".info") != 0) continue;
		int len = 0;
		char *b = read_all (trash_dir (nb) + "/" + n, &len);
		if (!b) continue;
		TrashEntry e; e.id = n.substr (0, n.size () - 5); e.section = false; e.when = 0; e.level = 0;
		std::string all (b, (size_t) len);
		delete[] b;
		size_t a = 0;
		while (a < all.size ())
		{
			size_t z = all.find ('\n', a); if (z == std::string::npos) z = all.size ();
			std::string line = all.substr (a, z - a); a = z + 1;
			size_t eq = line.find ('=');
			if (eq == std::string::npos) continue;
			std::string k = line.substr (0, eq), val = line.substr (eq + 1);
			if (k == "kind") e.section = val == "section";
			else if (k == "sec") e.sec = val;
			else if (k == "title") e.title = val;
			else if (k == "when") e.when = atoll (val.c_str ());
			else if (k == "level") e.level = atoi (val.c_str ());
		}
		v.push_back (e);
	}
	closedir (d);
	for (size_t i = 1; i < v.size (); i++) for (size_t j = i; j > 0 && v[j].when > v[j - 1].when; j--) std::swap (v[j], v[j - 1]);
	return v;
}
// A file or a folder and all it holds, gone.
static void rm_rf (const std::string &p)
{
	struct stat st;
	if (stat (p.c_str (), &st) != 0) return;
	if (S_ISDIR (st.st_mode))
	{
		DIR *d = opendir (p.c_str ());
		if (d)
		{
			std::vector<std::string> names;
			for (struct dirent *de; (de = readdir (d)) != 0; ) { std::string n = de->d_name; if (n != "." && n != "..") names.push_back (n); }
			closedir (d);
			for (const std::string &n : names) rm_rf (p + "/" + n);
		}
		rmdir (p.c_str ());
	}
	else unlink (p.c_str ());
}
static void trash_forget (const Notebook &nb, const TrashEntry &e)
{
	rm_rf (trash_dir (nb) + "/" + (e.section ? "s" + e.id : e.id + ".xml"));
	unlink ((trash_dir (nb) + "/" + e.id + ".info").c_str ());
}
enum { TRASH_DAYS = 60, VERSION_DAYS = 30 };
static void trash_purge (const Notebook &nb)
{
	long long now = (long long) time (0);
	for (const TrashEntry &e : trash_list (nb)) if (e.when && now - e.when > (long long) TRASH_DAYS * 86400) trash_forget (nb, e);
}

// ---- the versions of a page: s<sec>/versions/<page>/<seconds>.xml ------------------------------------------------
static std::string versions_dir (const Notebook &nb, const Section &s, const char *pid) { return sec_dir (nb, s) + "/versions/" + pid; }
static std::vector<long long> versions_list (const Notebook &nb, const Section &s, const char *pid)
{
	std::vector<long long> v;
	DIR *d = opendir (versions_dir (nb, s, pid).c_str ());
	if (!d) return v;
	for (struct dirent *de; (de = readdir (d)) != 0; )
	{
		std::string n = de->d_name;
		if (n.size () > 4 && n.compare (n.size () - 4, 4, ".xml") == 0) v.push_back (atoll (n.c_str ()));
	}
	closedir (d);
	for (size_t i = 1; i < v.size (); i++) for (size_t j = i; j > 0 && v[j] > v[j - 1]; j--) std::swap (v[j], v[j - 1]);
	return v;
}
// The page's file as it is kept as a version (the newest one: 5 minutes old at least).
static void version_take (const Notebook &nb, const Section &s, const char *pid)
{
	long long now = (long long) time (0);
	std::vector<long long> v = versions_list (nb, s, pid);
	if (!v.empty () && now - v[0] < 300) return;
	int n = 0;
	char *b = read_all (page_file (nb, s, pid), &n);
	if (!b) return;
	make_dirs (versions_dir (nb, s, pid));
	write_all (versions_dir (nb, s, pid) + "/" + std::to_string (now) + ".xml", std::string (b, (size_t) n));
	delete[] b;
}
static void versions_purge (const Notebook &nb)
{
	long long now = (long long) time (0);
	for (const Section &s : nb.secs)
	{
		DIR *d = opendir ((sec_dir (nb, s) + "/versions").c_str ());
		if (!d) continue;
		std::vector<std::string> pages;
		for (struct dirent *de; (de = readdir (d)) != 0; ) { std::string n = de->d_name; if (n != "." && n != "..") pages.push_back (n); }
		closedir (d);
		for (const std::string &p : pages)
			for (long long t : versions_list (nb, s, p.c_str ()))
				if (now - t > (long long) VERSION_DAYS * 86400) unlink ((versions_dir (nb, s, p.c_str ()) + "/" + std::to_string (t) + ".xml").c_str ());
	}
}

// The notebooks opened at the last run (one folder per line), in HOME:/documents/folio/.open.
static std::string open_list_file () { return folio_root () + "/.open"; }
static std::vector<std::string> open_list_read ()
{
	std::vector<std::string> v;
	int n = 0;
	char *b = read_all (open_list_file (), &n);
	if (!b) return v;
	std::string line;
	for (int i = 0; i <= n; i++)
	{
		if (i == n || b[i] == '\n') { if (!line.empty () && is_dir (line)) v.push_back (line); line.clear (); }
		else if (b[i] != '\r') line += b[i];
	}
	delete[] b;
	return v;
}
static void open_list_write (const std::vector<Notebook *> &nbs)
{
	std::string o;
	for (const Notebook *nb : nbs) { o += nb->path; o += '\n'; }
	make_dirs (folio_root ());
	write_all (open_list_file (), o);
}

} // namespace fo

#endif
