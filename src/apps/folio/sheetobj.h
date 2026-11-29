//
// sheetobj.h -- a piece of Sheet on a page (docs/DESIGN-CARNET.md, screen q): a table that still computes. It is a
// workbook of its own, kept in the notebook as "embed/<id>.xlsx" (Sheet opens it as any other file), computed by
// Sheet's own engine (../sheet: the book, the formulas, the functions, the number formats, XLSX; none of them draws),
// drawn here at the theme's colours.
//
// It comes from Sheet's Copy (the clipboard's "x-sheet": the block as an .xlsx, sheet/main.cpp: clip_xlsx), or from
// Insert > Calculated table. Chosen by a click, it shows its rows' and columns' headings: a cell is chosen by a click
// or the arrows, edited in place (typing, Enter, F2, a double click; Enter or Tab keeps it, Escape forgets it), and
// the book computed again and written. Its menu (the right button): Open in Sheet (the file then read again as Sheet
// writes it), Compute again, Copy the table, Delete the table.
//
#ifndef _folio_sheetobj_h
#define _folio_sheetobj_h

#include "../sheet/condfmt.h"
#include "../sheet/ops.h"
#include "page.h"

namespace fo {

enum { SH_HX = 36, SH_HY = 22, SH_TAB = 24, SH_MAXR = 200, SH_MAXC = 40 };

struct SheetObj
{
	ss::Book book;
	int r, c;			// the cell chosen (-1: none)
	bool editing;
	std::string edit; int caret;	// the text being typed, its caret (bytes)
};
static Box *s_editBox;			// (the table whose cell is being edited)

static std::string sheet_path (const Box *b) { return g_page->nb->path + "/" + b->src; }
static ss::Sheet *sheet_of (SheetObj *o) { return o->book.ns > 0 ? o->book.sh[0] : 0; }

static void sheet_obj_free (Box *b)
{
	SheetObj *o = (SheetObj *) b->ext;
	if (!o) return;
	ss::book_clear (o->book);
	delete o;
	b->ext = 0;
	if (s_editBox == b) s_editBox = 0;
}
// Its workbook, read when first needed (a file that cannot be read: an empty table).
static SheetObj *sheet_obj (Box *b)
{
	if (b->ext) return (SheetObj *) b->ext;
	SheetObj *o = new SheetObj;
	ss::book_init (o->book);
	const char *why = 0;
	std::string p = sheet_path (b);
	if (!ss::book_load (o->book, p.c_str (), &why) || o->book.ns == 0)
	{
		ss::book_clear (o->book); ss::book_init (o->book);
		ss::book_add_sheet (o->book, "Feuil1");
	}
	ss::recalc (o->book);
	o->r = o->c = -1; o->editing = false; o->caret = 0;
	b->ext = o;
	b->extMtime = file_mtime (p);
	return o;
}
static bool sheet_save (Box *b)
{
	SheetObj *o = sheet_obj (b);
	int n = 0;
	char *d = ss::xlsx_write (o->book, &n);
	if (!d) return false;
	std::string p = sheet_path (b);
	make_dirs (p.substr (0, p.find_last_of ('/')));
	bool ok = write_all (p, std::string (d, (size_t) n));
	free (d);
	b->extMtime = file_mtime (p);
	page_touch ();
	return ok;
}

// The range shown: the used one (one row and one column more while it is chosen: room to grow).
static void sheet_extent (Box *b, SheetObj *o, int *R, int *C)
{
	ss::Sheet *s = sheet_of (o);
	ss::sheet_bounds (s);
	int r = s->maxR + 1, c = s->maxC + 1;
	if (s->maxR < 0) { r = 3; c = 4; }				// (an empty table: room to type)
	if (g_obj == b) { r++; c++; }
	*R = wclamp (wmax (r, o->r + 1), 1, (int) SH_MAXR); *C = wclamp (wmax (c, o->c + 1), 1, (int) SH_MAXC);
}
static void sheet_layout (Box *b)
{
	SheetObj *o = sheet_obj (b);
	ss::Sheet *s = sheet_of (o);
	int R, C; sheet_extent (b, o, &R, &C);
	bool heads = g_obj == b;
	int w = heads ? SH_HX : 0, h = heads ? SH_HY : 0;
	for (int c = 0; c < C; c++) w += ss::col_w (s, c);
	for (int r = 0; r < R; r++) h += ss::row_h (s, r);
	b->w = w + 1; b->h = h + 1;
}
// The cell under (x, y) of the box (false: the headings, or outside).
static bool sheet_cell_at (Box *b, int x, int y, int *rr, int *cc)
{
	SheetObj *o = sheet_obj (b);
	ss::Sheet *s = sheet_of (o);
	int R, C; sheet_extent (b, o, &R, &C);
	int x0 = g_obj == b ? SH_HX : 0, y0 = g_obj == b ? SH_HY : 0;
	if (x < x0 || y < y0) return false;
	int c = 0, cx = x0;
	while (c < C && cx + ss::col_w (s, c) <= x) cx += ss::col_w (s, c++);
	int r = 0, ry = y0;
	while (r < R && ry + ss::row_h (s, r) <= y) ry += ss::row_h (s, r++);
	if (c >= C || r >= R) return false;
	*rr = r; *cc = c;
	return true;
}

// The label's width, and « Open in Sheet »'s place (from the table's left; after the label when the table is narrow).
static int sheet_tag_w (bool chosen)
{
	const char *tag = chosen ? TR ("Sheet \xC2\xB7 incorpor\xC3\xA9 \xC2\xB7 en modification") : TR ("Sheet \xC2\xB7 incorpor\xC3\xA9");
	return (int) ui_text_width ((long) tag, 12, (long) (chosen ? ui.font_b : ui.font)) + 20;
}
static int open_btn_w () { return (int) ui_text_width ((long) TR ("Ouvrir dans Sheet"), 12, (long) ui.font) + 20; }
static int open_btn_x (Box *b) { return wmax (b->w - open_btn_w (), sheet_tag_w (true) + 6); }
static void sheet_draw (Box *b, int x, int y)
{
	SheetObj *o = sheet_obj (b);
	ss::Sheet *s = sheet_of (o);
	if (y > g_vh || y + b->h + SH_TAB < 0) return;
	bool chosen = g_obj == b;
	if (!chosen && o->editing) { o->editing = false; o->edit.clear (); }	// (left: what was typed is forgotten)
	int R, C; sheet_extent (b, o, &R, &C);
	// the label above: what it is
	char tag[96];
	snprintf (tag, sizeof tag, "%s", chosen ? TR ("Sheet \xC2\xB7 incorpor\xC3\xA9 \xC2\xB7 en modification") : TR ("Sheet \xC2\xB7 incorpor\xC3\xA9"));
	int tw = (int) ui_text_width ((long) tag, 12, (long) (chosen ? ui.font_b : ui.font)) + 20;
	unsigned tbg = chosen ? jet (J_ACCENT) : jet (J_CREUX), tink = chosen ? (s_jet[TJ_ACCENT_INK / 4] & 0xFFFFFF) : jet (J_TEXTE2);
	ui_rbox (x, y - SH_TAB + 2, tw, SH_TAB - 2, 6, tbg, tbg);
	ui_fill (x, y - 6, tw, 6, tbg);
	ui_text ((long) tag, x + 10, y - 7, tink, 12, (long) (chosen ? ui.font_b : ui.font), 0);
	if (chosen)						// « Open in Sheet », at the right of the label
	{
		const char *t = TR ("Ouvrir dans Sheet");
		int bw = open_btn_w (), bx = x + open_btn_x (b);
		ui_rbox (bx, y - SH_TAB, bw, SH_TAB - 3, 6, jet (J_LIGNE_FORTE), jet (J_LIGNE_FORTE));
		ui_rbox (bx + 1, y - SH_TAB + 1, bw - 2, SH_TAB - 5, 5, jet (J_SURFACE), jet (J_SURFACE));
		ui_text ((long) t, bx + 10, y - 8, jet (J_TEXTE1), 12, (long) ui.font, 0);
	}
	int x0 = x + (chosen ? SH_HX : 0), y0 = y + (chosen ? SH_HY : 0);
	unsigned line = doc_color (0xC9D0DA), head = jet (J_CREUX);
	ui_fill (x, y, b->w, b->h, jet (J_SURFACE));
	if (chosen)						// the headings: A, B, C... and 1, 2, 3...
	{
		ui_fill (x, y, b->w, SH_HY, head); ui_fill (x, y, SH_HX, b->h, head);
		int cx = x0;
		for (int c = 0; c < C; c++)
		{
			int w = ss::col_w (s, c);
			char nm[8]; ss::col_name (c, nm); nm[7] = 0;
			if (c == o->c) ui_fill (cx, y, w, SH_HY, jet (J_ACCENT_CLAIR));
			int nw = (int) ui_text_width ((long) nm, 12, (long) ui.font);
			ui_text ((long) nm, cx + (w - nw) / 2, y + 16, jet (J_TEXTE2), 12, (long) ui.font, 0);
			ui_fill (cx + w, y, 1, SH_HY, jet (J_LIGNE));
			cx += w;
		}
		int ry = y0;
		for (int r = 0; r < R; r++)
		{
			int h = ss::row_h (s, r);
			char nm[12]; snprintf (nm, sizeof nm, "%d", r + 1);
			if (r == o->r) ui_fill (x, ry, SH_HX, h, jet (J_ACCENT_CLAIR));
			int nw = (int) ui_text_width ((long) nm, 12, (long) ui.font);
			ui_text ((long) nm, x + (SH_HX - nw) / 2, ry + h / 2 + 5, jet (J_TEXTE2), 12, (long) ui.font, 0);
			ui_fill (x, ry + h, SH_HX, 1, jet (J_LIGNE));
			ry += h;
		}
	}
	// the cells: their fill, their text as Sheet shows it, the grid
	int ry = y0;
	for (int r = 0; r < R; r++)
	{
		int h = ss::row_h (s, r), cx = x0;
		for (int c = 0; c < C; c++)
		{
			int w = ss::col_w (s, c);
			ss::Cell *xc = s->cells.get (r, c);
			const ss::Style &st = ss::cell_style (o->book, s, xc, r, c);
			if (st.fill != ss::AUTO) ui_fill (cx, ry, w, h, doc_color (st.fill & 0xFFFFFF, true));
			bool editHere = o->editing && r == o->r && c == o->c;
			ss::Shown sh;
			ss::cell_shown (o->book, s, xc, sh, 24);
			const char *text = editHere ? o->edit.c_str () : sh.text;
			if (text[0])
			{
				int px = wclamp (st.size * 4 / 30, 9, 40);
				long font = st.bold ? (long) ui.font_b : st.italic ? ui_font_get (UFN_ITALIC) : (long) ui.font;
				unsigned col = st.color != ss::AUTO ? doc_color (st.color & 0xFFFFFF) : sh.color != ss::AUTO ? doc_color (sh.color & 0xFFFFFF)
				             : sh.err ? jet (J_DANGER) : jet (J_TEXTE1);
				int tw2 = (int) ui_text_width ((long) text, px, font);
				int ha = st.ha;
				if (ha == ss::HA_GENERAL) ha = (sh.number || sh.boolean) && !editHere ? ss::HA_RIGHT : ss::HA_LEFT;
				int tx = ha == ss::HA_RIGHT ? cx + w - 6 - tw2 : ha == ss::HA_CENTER ? cx + (w - tw2) / 2 : cx + 6;
				ui_clip (cx + 1, ry, w - 2, h);
				ui_text ((long) text, tx, ry + h / 2 + px / 2 - 1, col, px, font, 0);
				if (st.under) ui_fill (tx, ry + h / 2 + px / 2 + 1, tw2, 1, col);
				ui_clip (0, 0, 0, 0);
				if (editHere)
				{
					int cxp = tx + (int) ui_text_prefix ((long) text, o->caret, px, font);
					ui_fill (cxp, ry + 3, 1, h - 6, jet (J_TEXTE1));
				}
			}
			else if (editHere) ui_fill (cx + 6, ry + 3, 1, h - 6, jet (J_TEXTE1));
			ui_fill (cx + w, ry, 1, h, line);
			cx += w;
		}
		ui_fill (x0, ry + h, cx - x0, 1, line);
		ry += h;
	}
	ui_fill (x0, y0, b->w - (x0 - x), 1, line);
	ui_fill (x0, y0, 1, b->h - (y0 - y), line);
	ui_frame (x - 1, y - 1, b->w + 2, b->h + 2, chosen ? jet (J_ACCENT) : b == g_hover ? jet (J_LIGNE_FORTE) : line);
	if (chosen && o->r >= 0 && o->c >= 0)			// the cell chosen
	{
		int cx = x0, cy = y0;
		for (int c = 0; c < o->c; c++) cx += ss::col_w (s, c);
		for (int r = 0; r < o->r; r++) cy += ss::row_h (s, r);
		int w = ss::col_w (s, o->c), h = ss::row_h (s, o->r);
		ui_frame (cx - 1, cy - 1, w + 2, h + 2, jet (J_ACCENT));
		ui_frame (cx, cy, w, h, jet (J_ACCENT));
	}
}

// ---- editing ----------------------------------------------------------------------------------------------------
static void sheet_choose (Box *b, int r, int c)
{
	SheetObj *o = sheet_obj (b);
	o->r = wclamp (r, 0, (int) SH_MAXR - 1); o->c = wclamp (c, 0, (int) SH_MAXC - 1);
	o->editing = false;
	ui_view_dirty (g_pview);
}
static void sheet_edit_start (Box *b, const char *with)
{
	SheetObj *o = sheet_obj (b);
	if (o->r < 0) { o->r = 0; o->c = 0; }
	ss::Sheet *s = sheet_of (o);
	if (with) o->edit = with;
	else
	{
		ss::Buf t;
		ss::cell_edit_text (o->book, s, s->cells.get (o->r, o->c), t);
		o->edit = t.str ();
	}
	o->caret = (int) o->edit.size ();
	o->editing = true;
	s_editBox = b;
	ui_view_dirty (g_pview);
}
// The text typed kept: the cell set, the book computed again and written (false: a formula it cannot read).
static bool sheet_commit (Box *b)
{
	SheetObj *o = sheet_obj (b);
	if (!o->editing) return true;
	ss::Sheet *s = sheet_of (o);
	const char *why = 0; int where = 0;
	if (!ss::cell_input (o->book, s, o->r, o->c, o->edit.c_str (), &why, &where))
	{
		std::string m = std::string (TR ("Cette formule ne se lit pas : ")) + (why ? why : "");
		ui_message ((long) TR ("Tableau calcul\xC3\xA9"), (long) m.c_str (), UM_OK);
		return false;
	}
	o->editing = false;
	ss::sheet_touched (s);
	ss::recalc (o->book);
	sheet_save (b);
	ui_view_dirty (g_pview);
	return true;
}
static int utf8_prev (const std::string &s, int i) { if (i <= 0) return 0; i--; while (i > 0 && ((unsigned char) s[(size_t) i] & 0xC0) == 0x80) i--; return i; }
static int utf8_next (const std::string &s, int i) { int n = (int) s.size (); if (i >= n) return n; i++; while (i < n && ((unsigned char) s[(size_t) i] & 0xC0) == 0x80) i++; return i; }

// A key on the table chosen (true: taken).
static bool sheet_key (Box *b, long hid, long ch, long mods)
{
	SheetObj *o = sheet_obj (b);
	bool shift = (mods & UI_MOD_SHIFT) != 0, ctrl = (mods & UI_MOD_CTRL) != 0;
	if (o->editing)
	{
		switch (hid)
		{
		case KEY_ENTER: if (sheet_commit (b)) sheet_choose (b, o->r + (shift ? -1 : 1), o->c); return true;
		case KEY_TAB: if (sheet_commit (b)) sheet_choose (b, o->r, o->c + (shift ? -1 : 1)); return true;
		case KEY_ESC: o->editing = false; o->edit.clear (); ui_view_dirty (g_pview); return true;
		case KEY_LEFT: o->caret = utf8_prev (o->edit, o->caret); break;
		case KEY_RIGHT: o->caret = utf8_next (o->edit, o->caret); break;
		case KEY_HOME: o->caret = 0; break;
		case KEY_END: o->caret = (int) o->edit.size (); break;
		case KEY_BACKSPACE: if (o->caret > 0) { int p = utf8_prev (o->edit, o->caret); o->edit.erase ((size_t) p, (size_t) (o->caret - p)); o->caret = p; } break;
		case KEY_DELETE: if (o->caret < (int) o->edit.size ()) { int p = utf8_next (o->edit, o->caret); o->edit.erase ((size_t) o->caret, (size_t) (p - o->caret)); } break;
		default:
			if ((ctrl && !(mods & UI_MOD_ALT)) || ch < 32 || ch >= 0x110000 || (ch >= 127 && ch < 0xA0)) return hid != KEY_UP && hid != KEY_DOWN ? false : true;
			{ char u[8]; int n = tf_utf8 ((unsigned) ch, u); o->edit.insert ((size_t) o->caret, u, (size_t) n); o->caret += n; }
		}
		ui_view_dirty (g_pview);
		return true;
	}
	if (o->r < 0)						// (no cell chosen: the arrows, Enter choose A1; the rest is the object's)
	{
		if (hid == KEY_UP || hid == KEY_DOWN || hid == KEY_LEFT || hid == KEY_RIGHT || hid == KEY_ENTER || hid == KEY_TAB) { sheet_choose (b, 0, 0); return true; }
		return false;
	}
	switch (hid)
	{
	case KEY_UP: sheet_choose (b, wmax (0, o->r - 1), o->c); return true;
	case KEY_DOWN: sheet_choose (b, o->r + 1, o->c); return true;
	case KEY_LEFT: sheet_choose (b, o->r, wmax (0, o->c - 1)); return true;
	case KEY_RIGHT: case KEY_TAB: sheet_choose (b, o->r, o->c + (shift && hid == KEY_TAB ? -1 : 1)); return true;
	case KEY_ENTER: sheet_edit_start (b, 0); return true;
	case KEY_ESC: o->r = o->c = -1; ui_view_dirty (g_pview); return true;
	case KEY_DELETE: case KEY_BACKSPACE:
	{
		ss::Sheet *s = sheet_of (o);
		ss::Rect r = { o->r, o->c, o->r, o->c };
		ss::clear_range (o->book, s, r, ss::CLR_CONTENT);
		ss::sheet_touched (s);
		ss::recalc (o->book);
		sheet_save (b);
		ui_view_dirty (g_pview);
		return true;
	}
	default:
		if (hid == 0x3B) { sheet_edit_start (b, 0); return true; }		// F2
		if ((!ctrl || (mods & UI_MOD_ALT)) && ch >= 32 && ch < 0x110000 && !(ch >= 127 && ch < 0xA0))
		{
			char u[8]; int n = tf_utf8 ((unsigned) ch, u); u[n] = 0;
			sheet_edit_start (b, u);
			return true;
		}
	}
	return false;
}

// ---- the table's file opened in Sheet, and read again when Sheet writes it -------------------------------------
static void sheet_open_in_sheet (Box *b)
{
	if (sheet_obj (b)->editing) sheet_commit (b);
	std::string p = sheet_path (b);
	char *argv[] = { (char *) "/apps/sheet.app/main", (char *) p.c_str (), 0 };
	pid_t pid;
	posix_spawn (&pid, argv[0], 0, 0, argv, environ);
}
static void sheet_tick ()
{
	static unsigned last;
	if (!g_page || ticks () - last < 100) return;
	last = ticks ();
	for (Box *b : g_page->boxes)
	{
		if (b->kind != BK_SHEET || !b->ext) continue;
		SheetObj *o = (SheetObj *) b->ext;
		long long m = file_mtime (sheet_path (b));
		if (m == b->extMtime || o->editing) continue;
		int r = o->r, c = o->c;
		sheet_obj_free (b);
		SheetObj *n = sheet_obj (b);
		n->r = r; n->c = c;
		ui_view_dirty (g_pview);
	}
}

// ---- the mouse ---------------------------------------------------------------------------------------------------
// A click in the table (x, y from its top left; the label above has y < 0): a cell chosen, edited when clicked twice,
// Open in Sheet.
static void sheet_mouse (Box *b, int x, int y, int clicks)
{
	SheetObj *o = sheet_obj (b);
	if (y < 0)
	{
		int bx = open_btn_x (b);
		if (x >= bx && x < bx + open_btn_w ()) sheet_open_in_sheet (b);
		return;
	}
	int r, c;
	if (!sheet_cell_at (b, x, y, &r, &c)) return;
	if (o->editing && (r != o->r || c != o->c) && !sheet_commit (b)) return;
	sheet_choose (b, r, c);
	if (clicks >= 2) sheet_edit_start (b, 0);
}

// The table's text, as shown (tabs and lines: for the other apps).
static std::string sheet_text (Box *b)
{
	SheetObj *o = sheet_obj (b);
	ss::Sheet *s = sheet_of (o);
	ss::sheet_bounds (s);
	std::string t;
	for (int r = 0; r <= s->maxR; r++)
	{
		for (int c = 0; c <= s->maxC; c++)
		{
			if (c) t += '\t';
			ss::Shown sh; ss::cell_shown (o->book, s, s->cells.get (r, c), sh, 24);
			t += sh.text;
		}
		t += '\n';
	}
	return t;
}
// Copy the table: its text, and itself ("x-sheet": pasted on another page, it is a table again).
static void sheet_copy (Box *b)
{
	std::string t = sheet_text (b);
	long id = ui_clip_put ((long) "text", (long) t.c_str (), (long) t.size (), 0);
	int n = 0;
	char *d = ss::xlsx_write (sheet_obj (b)->book, &n);
	if (d && id > 0) ui_clip_put ((long) "x-sheet", (long) d, n, id);
	free (d);
}
static void sheet_menu (Box *b, int vx, int vy)
{
	static const char ITEMS[] = "Ouvrir dans Sheet\0Recalculer\0-\0Copier le tableau\0Supprimer le tableau\0";
	char t[256]; int n = 0;
	for (const char *p = ITEMS; *p; p += strlen (p) + 1) { const char *s = TR (p); size_t l = strlen (s); memcpy (t + n, s, l + 1); n += (int) l + 1; }
	t[n] = 0;
	long k = ui_popup_local (vx + g_pvx, vy + g_pvy, (long) t, 260);
	if (k == 0) sheet_open_in_sheet (b);
	else if (k == 1) { SheetObj *o = sheet_obj (b); ss::Sheet *s = sheet_of (o); for (int i = 0; i < s->cells.cap; i++) if (s->cells.t[i]) s->cells.t[i]->epoch = 0; ss::recalc (o->book); ui_view_dirty (g_pview); }
	else if (k == 3) sheet_copy (b);
	else if (k == 4) obj_delete ();
}

// ---- a table put on the page -----------------------------------------------------------------------------------
// From the bytes of an .xlsx (Sheet's copy), at (x, y); it is chosen. 0: not kept.
static Box *sheet_add (const char *data, size_t n, int x, int y)
{
	if (!g_page) return 0;
	Box *o = box_new (false);
	o->kind = BK_SHEET;
	o->src = std::string ("embed/") + o->id + ".xlsx";
	o->name = TR ("Tableau");
	o->x = x; o->y = y + SH_TAB;
	std::string p = sheet_path (o);
	make_dirs (p.substr (0, p.find_last_of ('/')));
	if (!write_all (p, std::string (data, n))) { box_free (o); return 0; }
	g_page->boxes.push_back (o);
	column_adopt (o);
	g_obj = o;
	sheet_layout (o);
	if (o->x + o->w > g_vw - 24) o->x = wmax (24, g_vw - 24 - o->w);	// (inside the page's width when it fits)
	if (o->y + wmin (o->h, 200) > g_sy + g_vh || o->y < g_sy) g_sy = wmax (0, o->y - 80);
	page_touch ();
	ui_view_dirty (g_pview);
	return o;
}
// Insert > Calculated table: an empty one (4 columns, 3 rows), its first cell chosen.
static void sheet_insert_new ()
{
	if (!g_page) return;
	int x, y; insert_point (&x, &y);
	ss::Book bk; ss::book_init (bk);
	ss::book_add_sheet (bk, "Feuil1");
	int n = 0;
	char *d = ss::xlsx_write (bk, &n);
	ss::book_clear (bk);
	if (!d) return;
	Box *o = sheet_add (d, (size_t) n, x, y);
	free (d);
	if (o) sheet_choose (o, 0, 0);
}

} // namespace fo

#endif
