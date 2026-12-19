//
// letters -- Onyx's word processor Letters on ARMPI (src/apps/letters/README.md), in the way of AbiWord / Word: the document
// laid out on pages (A4 by default) and drawn by the app in a ui_view with UIKit's fonts, at any zoom; Word's ribbon (src/lib/ribbon), a ruler
// (the margins, the paragraph's indents, a table's columns dragged), a status bar (the file, the page, the words, the zoom).
// Tables (rows, columns, merged cells, lines, shading, a heading row), headers and footers (the first page's own), page
// numbers and fields, tab stops with leaders, a table of contents, the pages kept whole (widows, orphans, headings with
// their text), a mail merge (a Cardfile's records into a letter).
//
// The pieces: doc.h (the document, its formats, tables, fields, stories, undo), layout.h (lines, tables, pages), font.h
// (UIKit's fonts, the advances kept), edit.h (the selection, the edits, the tables' changes, the clipboard, find), view.h
// (the pages drawn, the mouse, the keys), ui.h (the tools' row, the ruler, the status bar), office.h (files, DocumentKit and
// ArchiveKit, images), fileio.h (RTF, text, HTML), docx.h (Word), odt.h (OpenDocument), dialogs.h (Font, Paragraph, Tabs,
// Page Setup, Page Numbers, Insert Table, Table Properties, Field, Find & Replace, Special Character, Date and Time, Word
// Count), merge.h (the mail merge: its data, its fields, its documents).
//
// Files: .rtf (the default), .docx (Word), .odt (OpenDocument): read and written with the formats; .txt (plain text);
// anything else read as text; File > Export writes HTML or text. "letters HOME:/documents/a.odt" opens it; "letters --merge
// JOB" makes a mail merge's documents (Cardfile asks it: merge.h). Closed with unsaved changes, the document is kept in
// HOME:/letters/recovered.rtf and offered back at the next start.
//
#include <string.h>
#include <unistd.h>

#include "app.h"
#include "fileio.h"
#include "docx.h"
#include "odt.h"
#include "dialogs.h"
#include "merge.h"
#include "../../lib/ribbon/ribbon.h"

namespace wr {

#define W 1000
#define H 700
#define DOCK_H 96
static const char *RECOVER = APP_HOME "/recovered.rtf";
static const char *RECOVER_NAME = APP_HOME "/recovered.txt";

enum {	M_NEW = 1, M_OPEN, M_SAVE, M_SAVEAS, M_EXPHTML, M_EXPTXT, M_EXPPDF, M_PAGESETUP, M_PRINT,
	M_UNDO = 20, M_REDO, M_CUT, M_COPY, M_PASTE, M_PASTEPLAIN, M_SELALL, M_FIND,
	M_ZOOM100 = 40, M_ZOOMW, M_ZOOMP, M_HF, M_MARKS, M_UNITS,
	M_PBREAK = 50, M_TABLE, M_IMAGE, M_SYMBOL, M_PNUM, M_DATE, M_FIELD, M_TOC,
	M_FONT = 60, M_PARA, M_TABS, M_BOLD, M_ITALIC, M_UNDER, M_STRIKE, M_SUPER, M_SUB, M_CLEARF, M_LEFT, M_CENTER, M_RIGHT, M_JUSTIFY, M_BULLETS, M_NUMBERS,
	M_AUTOCOL, M_NOHILITE, M_INDENT, M_OUTDENT,
	M_ROWSA = 90, M_ROWSB, M_COLSL, M_COLSR, M_DELR, M_DELC, M_DELT, M_MERGEC, M_SPLIT, M_EVEN, M_SELT, M_TPROPS,
	M_COUNT = 110, M_TOCUP, M_MAIL,
	// (the ribbon's own: the styles' gallery, the page's presets, the font's size by steps)
	M_STYLE = 120, M_ZOOMIN, M_ZOOMOUT, M_GROW, M_SHRINK, M_PORTRAIT, M_LANDSCAPE,
	M_MNORMAL = 130, M_MNARROW, M_MMODERATE, M_MWIDE, M_SA4 = 135, M_SA5, M_SLETTER, M_SLEGAL, M_ORIENT };

static const char MENUS[] =
	"MFile\n"
	"I1\tNew\tCtrl+N\n" "I2\tOpen...\tCtrl+O\n" "-\n" "I3\tSave\tCtrl+S\n" "I4\tSave As...\n" "I5\tExport as HTML...\n" "I6\tExport as Text...\n" "I7\tExport as PDF...\n" "-\n"
	"I8\tPage Setup...\n" "I9\tPrint...\tCtrl+P\n"
	"MEdit\n"
	"I20\tUndo\tCtrl+Z\n" "I21\tRedo\tCtrl+Y\n" "-\n" "I22\tCut\tCtrl+X\n" "I23\tCopy\tCtrl+C\n" "I24\tPaste\tCtrl+V\n" "I25\tPaste Unformatted\n" "-\n"
	"I26\tSelect All\tCtrl+A\n" "I27\tFind and Replace...\tCtrl+F\n"
	"MView\n"
	"I40\tActual Size (100%)\n" "I41\tPage Width\n" "I42\tWhole Page\n" "-\n" "I43\tHeader and Footer\n" "I44\tFormatting Marks\n" "I45\tRuler in Inches / Centimetres\n"
	"MInsert\n"
	"I50\tPage Break\n" "I51\tTable...\n" "I52\tImage...\n" "I53\tSpecial Character...\n" "-\n" "I54\tPage Numbers...\n" "I55\tDate and Time...\n" "I56\tField...\n" "I57\tTable of Contents\n"
	"MFormat\n"
	"I60\tFont...\tCtrl+D\n" "I61\tParagraph...\n" "I62\tTabs...\n" "-\n" "I63\tBold\tCtrl+B\n" "I64\tItalic\tCtrl+I\n" "I65\tUnderline\tCtrl+U\n" "I66\tStrikethrough\n"
	"I67\tSuperscript\n" "I68\tSubscript\n" "I69\tClear Formatting\n" "I76\tAutomatic Colour\n" "I77\tNo Highlight\n" "-\n"
	"I70\tAlign Left\tCtrl+L\n" "I71\tCentre\tCtrl+E\n" "I72\tAlign Right\tCtrl+R\n" "I73\tJustify\tCtrl+J\n" "-\n" "I74\tBullets\n" "I75\tNumbering\n" "I78\tIncrease Indent\n" "I79\tDecrease Indent\n"
	"MTable\n"
	"I90\tInsert Rows Above\n" "I91\tInsert Rows Below\n" "I92\tInsert Columns Left\n" "I93\tInsert Columns Right\n" "-\n" "I94\tDelete Rows\n" "I95\tDelete Columns\n" "I96\tDelete Table\n" "-\n"
	"I97\tMerge Cells\n" "I98\tSplit Cell\n" "I99\tDistribute Columns Evenly\n" "I100\tSelect Table\n" "I101\tTable Properties...\n"
	"MTools\n"
	"I110\tWord Count...\n" "I111\tUpdate Table of Contents\n" "I112\tMail Merge...\n";

static rb::Ribbon g_rib;				// Word's ribbon
static int  T_TABLE, T_HF;				// its contextual tabs: Table Layout, Header & Footer
static long g_font, g_size, g_color, g_hilite;		// (the ribbon's widgets)
static int  g_rulerH;
static char g_path[200];			// "" : not saved yet
static unsigned g_saved;			// the document's edit count at its last save
static bool g_countDirty = true; static unsigned g_countT; static int g_words;
static bool g_fitWidth;				// the page follows the window's width (a small window; Page Width)
static char g_fontName[32][48]; static int g_nfontName;	// the font list's names
static int  s_fontShown = -1;				// (the font it shows)

static bool changed_doc () { return g_doc.changes != g_saved; }
static void focus_view () { if (g_view) ui_w_focus (g_view); }
static void after_edit () { if (g_view) { ensureVisible (); wake (); } refresh (); focus_view (); }
static void show_page () { refresh (); ensureVisible (); ui_view_dirty (g_view); bars_sync (); ui_view_flush (); }

static const char *base_name (const char *p)
{
	const char *b = p;
	for (const char *q = p; *q; q++) if (*q == '/' || *q == ':') b = q + 1;
	return b;
}
static bool has_ext (const char *p, const char *ext)
{
	int n = slen (p), e = slen (ext);
	if (n < e) return false;
	for (int i = 0; i < e; i++) if (lower ((unsigned char) p[n - e + i]) != lower ((unsigned char) ext[i])) return false;
	return true;
}
static bool rich_ext (const char *p) { return has_ext (p, ".rtf") || has_ext (p, ".docx") || has_ext (p, ".odt"); }

// ---- the font list -----------------------------------------------------------------------------------------
static void fonts_fill ()
{
	g_nfontName = 0; s_fontShown = -1;
	ui_list_clear (g_font);
	auto add = [&] (const char *n) {
		for (int i = 0; i < g_nfontName; i++) if (!sicmp (g_fontName[i], n)) return;
		if (g_nfontName >= 32) return;
		scpy (g_fontName[g_nfontName++], n, 48);
		ui_list_add (g_font, (long) n, 0);
	};
	for (int i = 0; i < NFONTS; i++) add (FONT_LIST[i]);
	for (int i = 0; i < g_doc.nfont; i++) add (g_doc.fontName[i]);
}

// ---- files -----------------------------------------------------------------------------------------------
static void doc_loaded ()
{
	L.d = &g_doc;
	layout_reset_fonts ();
	doc_dirty_all (g_doc);
	g_caret = g_anchor = mkpos (0, 0); g_atEnd = false; g_typeCf = -1; g_goalX = -1;
	g_bodyCaret = g_bodyAnchor = mkpos (0, 0); L.hfPage = 0;
	g_relayout = true;
	g_saved = g_doc.changes;
	g_countDirty = true;
	merge_doc_loaded ();
	fonts_fill ();
	sx = sy = 0;
	if (g_view) ui_view_dirty (g_view);
	refresh ();
}
static bool load_path (const char *path)
{
	int n = 0; char *b = file_read (path, &n);
	if (!b) { say ("Open", "The file could not be read."); return false; }
	bool ok = doc_from_bytes (g_doc, b, n);
	delete[] b;
	if (!ok) { doc_new (g_doc); say ("Open", "The document could not be read."); }
	if (g_doc.n == 0 && g_doc.cur == SY_BODY) doc_new (g_doc);
	scpy (g_path, ok ? path : "", sizeof g_path);
	if (ok) g_rib.recent_add (path);
	doc_loaded ();
	return ok;
}
static bool write_path (const char *path, bool asCopy = false)
{
	char *b = 0; unsigned n = 0;
	bool ok = doc_bytes (g_doc, path, &b, &n) && file_write (path, b, n);
	delete[] b;
	if (!ok) { say ("Save", "The file could not be written."); return false; }
	if (!asCopy) { scpy (g_path, path, sizeof g_path); g_saved = g_doc.changes; g_rib.recent_add (path); }
	refresh ();
	return true;
}
static void add_ext (char *path, int cap, const char *ext) { int k = slen (path); scpy (path + k, ext, cap - k); }
static void cmd_save_as ()
{
	char path[200] = "", def[80];
	scpy (def, g_path[0] ? base_name (g_path) : TR ("Untitled.rtf"), sizeof def);
	if (g_path[0] && !rich_ext (def) && !has_ext (def, ".txt"))
	{
		int n = slen (def); while (n > 0 && def[n - 1] != '.') n--;
		if (n > 0) def[n - 1] = 0;
		add_ext (def, sizeof def, ".rtf");
	}
	ui_file_filter ((long) "*.rtf;*.docx;*.odt;*.txt");
	long ok = ui_file_save ((long) DOCS_DIR, (long) def, (long) path, sizeof path);
	ui_file_filter (0);
	if (ok)
	{
		if (!rich_ext (path) && !has_ext (path, ".txt")) add_ext (path, sizeof path, ".rtf");
		write_path (path);
	}
	focus_view ();
}
static void cmd_save ()
{
	if (!g_path[0] || !(rich_ext (g_path) || has_ext (g_path, ".txt"))) { cmd_save_as (); return; }
	if (has_ext (g_path, ".txt"))					// (formats would be lost: only when plain)
	{
		bool plain = g_doc.ntbl == 0;
		CharFmt n0 = style_fmt (g_doc, ST_NORMAL);
		for (int i = 0; i < g_doc.nfmt && plain; i++) { const CharFmt &f = g_doc.fmt[i]; if (f.flags || f.color != AUTO || f.hilite != AUTO || (f.font != n0.font && f.size != n0.size)) plain = false; }
		if (!plain && ui_message ((long) TR ("Save"), (long) TR ("Plain text keeps no formats (bold, fonts, colours, tables...). Save as text anyway?"), UM_YESNO) != 1) { cmd_save_as (); return; }
	}
	write_path (g_path);
	focus_view ();
}
// Unsaved changes: saved, dropped, or the command given up.
static bool confirm ()
{
	if (!changed_doc ()) return true;
	char t[260]; snprintf (t, sizeof t, TR ("Save the changes to %s?"), g_path[0] ? base_name (g_path) : TR ("Untitled"));
	long r = ui_message ((long) TR ("Unsaved changes"), (long) t, UM_YESNOCANCEL);
	if (r == 0) return false;
	if (r == 1) { cmd_save (); return !changed_doc (); }
	return true;
}
static void cmd_new ()
{
	if (!confirm ()) { focus_view (); return; }
	doc_new (g_doc);
	g_path[0] = 0;
	doc_loaded ();
	focus_view ();
}
static void cmd_open ()
{
	if (!confirm ()) { focus_view (); return; }
	char path[200] = "";
	ui_file_filter ((long) "*.rtf;*.docx;*.odt;*.txt");
	long ok = ui_file_open ((long) DOCS_DIR, (long) path, sizeof path);
	ui_file_filter (0);
	if (ok) load_path (path);
	focus_view ();
}
static void cmd_export (const char *ext)
{
	char path[200] = "", def[80];
	scpy (def, g_path[0] ? base_name (g_path) : TR ("Untitled"), sizeof def);
	int n = slen (def), dot = n; while (dot > 0 && def[dot - 1] != '.') dot--;
	if (dot > 0) def[dot - 1] = 0;
	add_ext (def, sizeof def, ext);
	if (ui_file_save ((long) DOCS_DIR, (long) def, (long) path, sizeof path))
	{
		if (!has_ext (path, ext)) add_ext (path, sizeof path, ext);
		write_path (path, true);
	}
	focus_view ();
}
// ---- File > Export as PDF (pdfwrite.h: the pages at 100 %, UIKit's fonts embedded as subsets) ------------------------
static int utf8_put (char *o, unsigned c) { return tf_utf8 (c, o); }
// File > Print: the Print dialog (PrinterKit's, the same in every app), then the pages drawn into the job by the code that
// draws them into a PDF (pdfprint.h); the print service does the rest.
static void cmd_print ()
{
	if (g_doc.cur != SY_BODY) ed_story (SY_BODY);
	char name[200]; scpy (name, g_path[0] ? base_name (g_path) : TR ("Untitled"), sizeof name);
	long j = print_ask (name, L.npages, pageAt (viewH () / 2) + 1, L.d->page.w / 20.0f, L.d->page.h / 20.0f);
	if (!j) { focus_view (); return; }
	int zoom = L.zoom;					// (the pages at 100 %, as the PDF's)
	set_zoom (100); g_relayout = true; relayout ();
	{ PrintWriter w (j); exportPages (w, 0, L.npages - 1); }
	long id = print_end (j);
	set_zoom (zoom); g_relayout = true; relayout ();
	if (id < 0) say ("Print", "The document could not be put in the print queue.");
	focus_view ();
}
static void cmd_export_pdf ()
{
	if (g_doc.cur != SY_BODY) ed_story (SY_BODY);
	char def[200], title[120], author[80] = "", range[32] = "";
	scpy (def, g_path[0] ? base_name (g_path) : TR ("Untitled"), sizeof def);
	{ int n = slen (def), dot = n; while (dot > 0 && def[dot - 1] != '.') dot--; if (dot > 0) def[dot - 1] = 0; }
	scpy (title, def, sizeof title);
	add_ext (def, sizeof def, ".pdf");
	int cur = pageAt (viewH () / 2);
	enum { DW = 480, DH = 300 };
	long d = ui_dialog_begin (DW, DH, (long) "Export as PDF");
	int c = ctl_h () + 4, y = 12;
	char b[48]; snprintf (b, sizeof b, TR ("The current page (%d)"), cur + 1);
	long rAll = d_radio (16, y, 300, "All the pages", 1, true); y += c;
	long rCur = d_radio (16, y, 300, b, 1, false); y += c;
	long rRng = d_radio (16, y, 90, "Pages", 1, false); long tR = d_field (110, y, 120, ""); y += c;
	long cM = d_check (16, y, 340, "Bookmarks from the headings", true); y += c;
	d_label (16, y, 70, "Title:"); long tT = d_field (90, y, 374, title); y += c;
	d_label (16, y, 70, "Author:"); long tA = d_field (90, y, 374, "");
	d_ok_cancel (d, DW);
	(void) rAll;
	long r = ui_dialog_run (d, 0, 0);
	int mode = wval (rCur) ? 1 : wval (rRng) ? 2 : 0; bool marks = wval (cM) != 0;
	scpy (range, wtext (tR), sizeof range); scpy (title, wtext (tT), sizeof title); scpy (author, wtext (tA), sizeof author);
	ui_dialog_end (d);
	if (r != 1) { focus_view (); return; }
	int from = 0, to = 1 << 20;
	if (mode == 1) from = to = cur;
	if (mode == 2)
	{
		int a = atoi (range); const char *e = strchr (range, '-'); int z = e ? atoi (e + 1) : a;
		if (a < 1 || z < a) { say ("Export as PDF", "Type the pages as 2-5 (or one page: 3)."); focus_view (); return; }
		from = a - 1; to = z - 1;
	}
	char path[200] = "";
	ui_file_filter ((long) "*.pdf");
	long ok = ui_file_save ((long) DOCS_DIR, (long) def, (long) path, sizeof path);
	ui_file_filter (0);
	if (!ok) { focus_view (); return; }
	if (!has_ext (path, ".pdf")) add_ext (path, sizeof path, ".pdf");
	int zoom = L.zoom;					// (the pages at 100 %: a px is 0.75 point)
	set_zoom (100); g_relayout = true; relayout ();
	if (from >= L.npages) from = L.npages - 1;
	if (to >= L.npages) to = L.npages - 1;
	pdfw::Writer w;
	w.info (title, author, 0, "Letters (Korin OS)");
	exportPages (w, from, to);
	if (marks)
	{
		int n; Para **bp = story_p (g_doc, SY_BODY, &n);
		for (int i = 0; i < n; i++)
		{
			Para *q = bp[i];
			int lv = style_outline (q->pf.style);
			if (!lv || !q->nln || q->ln[0].page < from || q->ln[0].page > to) continue;
			char t[200]; int k = 0;
			for (int ci = 0; ci < q->len && k < 190; ci++) { unsigned ch = q->ch[ci]; if (ch < ' ' || ch == OBJ_CHAR || ch == FIELD_CHAR) ch = ' '; k += utf8_put (t + k, ch); }
			t[k] = 0;
			if (k) w.outline (lv - 1, t, q->ln[0].page - from, (q->ln[0].py64 >> 6) * PX2PT);
		}
	}
	unsigned len; unsigned char *pdf = w.finish (&len);
	set_zoom (zoom); g_relayout = true; relayout (); ui_view_dirty (g_view);
	if (!pdf || !file_write (path, pdf, len)) say ("Export as PDF", "The PDF could not be written there.");
	delete[] pdf;
	focus_view ();
}

// ---- edits, formats -----------------------------------------------------------------------------------------
static void cmd_select_all () { set_caret (mkpos (0, 0), false); set_caret (doc_end (g_doc), true); ui_view_dirty (g_view); focus_view (); }
static void toggle (unsigned short f) { ed_toggle (f); after_edit (); }
static void align (int a) { ed_para (pf_align, a); after_edit (); }
static void apply_color (unsigned c) { CfChange ch; ch.what = CH_COLOR; ch.color = c; ed_format (ch); after_edit (); }
static void apply_hilite (unsigned c) { CfChange ch; ch.what = CH_HILITE; ch.hilite = c; ed_format (ch); after_edit (); }
static void cmd_image ()
{
	char path[200] = "";
	ui_file_filter ((long) "*.png;*.bmp;*.jpg;*.jpeg");
	long ok = ui_file_open ((long) "/", (long) path, sizeof path);
	ui_file_filter (0);
	if (ok && !ed_insert_image (path, g_doc.page.w - g_doc.page.left - g_doc.page.right))
		say ("Insert Image", "That file is not an image Letters can read (PNG, BMP, JPEG).");
	after_edit ();
}
static void set_style (int st) { ed_para (pf_style, st); after_edit (); }
// The header / footer of the page at the caret edited (Esc, or a double click on the body: back).
static void cmd_header_footer ()
{
	if (g_doc.cur != SY_BODY) { ed_story (SY_BODY); after_edit (); return; }
	const Para *q = g_doc.p[g_caret.p];
	L.hfPage = q->nln ? q->ln[line_of (q, g_caret.o, g_atEnd)].page : 0;
	ed_story (hf_story (false, L.hfPage));
	after_edit ();
}
static bool in_tbl () { return g_doc.cur == SY_BODY && in_table (g_doc.p[sel_a ().p]); }
static void table_cmd (void (*fn) ()) { if (in_tbl ()) fn (); after_edit (); }
static void rows_above () { ed_table_rows (false); }
static void rows_below () { ed_table_rows (true); }
static void cols_left () { ed_table_cols (false); }
static void cols_right () { ed_table_cols (true); }
static void sel_table () { ed_table_select (SEL_TABLE); }

// ---- the zoom --------------------------------------------------------------------------------------------
static const int ZOOMS[] = { 25, 50, 75, 100, 125, 150, 200, 300, 400 };
static void zoom_to (int z)
{
	g_fitWidth = false;				// (a zoom chosen: kept)
	if (z == L.zoom) return;
	set_zoom (z);
	g_relayout = true;
	ensureVisible ();
	ui_view_dirty (g_view); ui_view_dirty (g_ruler); ui_view_dirty (g_status);
	refresh ();
	focus_view ();
}
static void zoom_by (int dir)
{
	int n = (int) (sizeof ZOOMS / sizeof ZOOMS[0]), z = L.zoom;
	if (dir > 0) { for (int i = 0; i < n; i++) if (ZOOMS[i] > z) { zoom_to (ZOOMS[i]); return; } }
	else { for (int i = n - 1; i >= 0; i--) if (ZOOMS[i] < z) { zoom_to (ZOOMS[i]); return; } }
}
static void cmd_zoom_width (bool keep = false) { int avail = viewW () - 2 * GAP; zoom_to (wclamp ((int) ((long long) avail * 1500 / g_doc.page.w), 10, 500)); g_fitWidth = keep; }
static void cmd_zoom_page ()
{
	int aw = viewW () - 2 * GAP, ah = viewH () - 2 * GAP;
	int zw = (int) ((long long) aw * 1500 / g_doc.page.w), zh = (int) ((long long) ah * 1500 / g_doc.page.h);
	zoom_to (wclamp (wmin (zw, zh), 10, 500));
}
static void pick_zoom ()
{
	static const char Z[] = "-\00025%\00050%\00075%\000100%\000125%\000150%\000200%\000300%\000400%\0";
	char T[200]; int n = snprintf (T, 80, "%s", TR ("Page Width")) + 1;
	n += snprintf (T + n, 80, "%s", TR ("Whole Page")) + 1;
	memcpy (T + n, Z, sizeof Z);
	long r = ui_popup_local (ui_ev_field (&ui, EV_X), ui_ev_field (&ui, EV_Y) + 8, (long) T, 130);
	if (r == 0) cmd_zoom_width (true); else if (r == 1) cmd_zoom_page (); else if (r >= 3) zoom_to (ZOOMS[r - 3]); else focus_view ();
}

// ---- the toolbar's lists -------------------------------------------------------------------------------------
static void pick_size (int hp) { CfChange c; c.what = CH_SIZE; c.size = (short) hp; ed_format (c); after_edit (); }
static void size_typed ()
{
	long h;
	if (parse_num (wtext (g_size), &h) && h >= 100 && h <= 163800) pick_size ((int) ((h * 2 + 50) / 100)); else focus_view ();
}

// ---- the commands ----------------------------------------------------------------------------------------
static void key_to_focus (int hid);
static void command (int id)
{
	switch (id)
	{
	case M_NEW: cmd_new (); break;
	case M_OPEN: cmd_open (); break;
	case M_SAVE: cmd_save (); break;
	case M_SAVEAS: cmd_save_as (); break;
	case M_EXPHTML: cmd_export (".html"); break;
	case M_EXPTXT: cmd_export (".txt"); break;
	case M_EXPPDF: cmd_export_pdf (); break;
	case M_PRINT: cmd_print (); break;
	case M_PAGESETUP: if (dlg_page_setup ()) { g_relayout = true; ui_view_dirty (g_view); ui_view_dirty (g_ruler); after_edit (); } else focus_view (); break;
	case M_UNDO: ed_undo (); after_edit (); break;
	case M_REDO: ed_redo (); after_edit (); break;
	case M_CUT: if (ui_w_get_focus () == g_view) { ed_cut (); after_edit (); } else key_to_focus (0x1B); break;
	case M_COPY: if (ui_w_get_focus () == g_view) { ed_copy (); focus_view (); } else key_to_focus (0x06); break;
	case M_PASTE: if (ui_w_get_focus () == g_view) { ed_paste (false); after_edit (); } else key_to_focus (0x19); break;
	case M_PASTEPLAIN: ed_paste (true); after_edit (); break;
	case M_SELALL: cmd_select_all (); break;
	case M_FIND: dlg_find (); after_edit (); break;
	case M_ZOOM100: zoom_to (100); break;
	case M_ZOOMW: cmd_zoom_width (true); break;
	case M_ZOOMP: cmd_zoom_page (); break;
	case M_HF: cmd_header_footer (); break;
	case M_MARKS: g_showMarks = !g_showMarks; g_rib.set_on (M_MARKS, g_showMarks); ui_menu_state (M_MARKS, g_showMarks ? UMS_CHECKED : 0); ui_view_dirty (g_view); focus_view (); break;
	case M_UNITS: g_inches = !g_inches; ui_view_dirty (g_ruler); focus_view (); break;
	case M_PBREAK: ed_page_break (); after_edit (); break;
	case M_TABLE: if (!in_tbl () && dlg_insert_table ()) after_edit (); else focus_view (); break;
	case M_IMAGE: cmd_image (); break;
	case M_SYMBOL: dlg_symbol (); after_edit (); break;
	case M_PNUM: if (dlg_page_numbers ()) { g_doc.changes++; after_edit (); } else focus_view (); break;
	case M_DATE: dlg_datetime (); after_edit (); break;
	case M_FIELD: dlg_field (); after_edit (); break;
	case M_TOC: ed_toc (false); after_edit (); break;
	case M_FONT: if (dlg_font ()) after_edit (); else focus_view (); break;
	case M_PARA: if (dlg_paragraph ()) after_edit (); else focus_view (); break;
	case M_TABS: if (dlg_tabs ()) after_edit (); else focus_view (); break;
	case M_BOLD: toggle (CF_BOLD); break;
	case M_ITALIC: toggle (CF_ITALIC); break;
	case M_UNDER: toggle (CF_UNDER); break;
	case M_STRIKE: toggle (CF_STRIKE); break;
	case M_SUPER: toggle (CF_SUPER); break;
	case M_SUB: toggle (CF_SUB); break;
	case M_CLEARF: ed_clear_format (); after_edit (); break;
	case M_AUTOCOL: apply_color (AUTO); break;
	case M_NOHILITE: apply_hilite (AUTO); break;
	case M_LEFT: align (AL_LEFT); break;
	case M_CENTER: align (AL_CENTER); break;
	case M_RIGHT: align (AL_RIGHT); break;
	case M_JUSTIFY: align (AL_JUSTIFY); break;
	case M_BULLETS: ed_para (pf_list, LS_BULLET); after_edit (); break;
	case M_NUMBERS: ed_para (pf_list, LS_NUMBER); after_edit (); break;
	case M_INDENT: ed_para (pf_indent, 1); after_edit (); break;
	case M_OUTDENT: ed_para (pf_indent, -1); after_edit (); break;
	case M_ROWSA: table_cmd (rows_above); break;
	case M_ROWSB: table_cmd (rows_below); break;
	case M_COLSL: table_cmd (cols_left); break;
	case M_COLSR: table_cmd (cols_right); break;
	case M_DELR: table_cmd (ed_table_del_rows); break;
	case M_DELC: table_cmd (ed_table_del_cols); break;
	case M_DELT: table_cmd (ed_table_delete); break;
	case M_MERGEC: table_cmd (ed_table_merge); break;
	case M_SPLIT: table_cmd (ed_table_split); break;
	case M_EVEN: table_cmd (ed_table_even); break;
	case M_SELT: table_cmd (sel_table); break;
	case M_TPROPS: if (in_tbl () && dlg_table_props ()) after_edit (); else focus_view (); break;
	case M_COUNT: dlg_word_count (); focus_view (); break;
	case M_TOCUP: ed_toc (true); after_edit (); break;
	case M_MAIL: dlg_mail_merge (); after_edit (); break;
	case M_ZOOMIN: zoom_by (1); break;
	case M_ZOOMOUT: zoom_by (-1); break;
	case M_GROW: case M_SHRINK: { CfChange c; c.what = CH_GROW; c.size = id == M_GROW ? 1 : -1; ed_format (c); after_edit (); break; }	// (each run by Word's steps)
	case M_PORTRAIT: case M_LANDSCAPE: case M_MNORMAL: case M_MNARROW: case M_MMODERATE: case M_MWIDE: case M_SA4: case M_SA5: case M_SLETTER: case M_SLEGAL:
	{	// Layout > Margins, Orientation, Size: Word's presets (twips)
		PageSetup ps = g_doc.page;
		bool land = ps.w > ps.h;
		switch (id)
		{
		case M_PORTRAIT: if (land) { int t = ps.w; ps.w = ps.h; ps.h = t; } break;
		case M_LANDSCAPE: if (!land) { int t = ps.w; ps.w = ps.h; ps.h = t; } break;
		case M_MNORMAL: ps.top = ps.bottom = ps.left = ps.right = 1417; break;
		case M_MNARROW: ps.top = ps.bottom = ps.left = ps.right = 720; break;
		case M_MMODERATE: ps.top = ps.bottom = 1440; ps.left = ps.right = 1080; break;
		case M_MWIDE: ps.top = ps.bottom = 1440; ps.left = ps.right = 2880; break;
		default:
		{
			static const int SZ[4][2] = { { 11906, 16838 }, { 8391, 11906 }, { 12240, 15840 }, { 12240, 20160 } };
			const int *z = SZ[id - M_SA4];
			ps.w = land ? z[1] : z[0]; ps.h = land ? z[0] : z[1];
		}
		}
		g_doc.page = ps;
		g_doc.changes++;
		doc_dirty_all (g_doc);
		g_relayout = true; ui_view_dirty (g_view); ui_view_dirty (g_ruler); after_edit ();
		break;
	}
	}
}
// (the menus' Cut, Copy, Paste for the field that has the focus)
static void key_to_focus (int hid)
{
	int e[8] = { WEV_KEY, 1, 0, 0, hid, 0, UI_MOD_CTRL, ui_ev_field (&ui, EV_WIN) };
	uikit_call3 ((long (*) ()) ui_w_event, (long) e, 0, 0, 0, 0, 0);
}

// ---- the context menu ------------------------------------------------------------------------------------
static void context_menu ()
{
	int a, b, head;
	bool tbl = in_tbl (), toc = g_doc.cur == SY_BODY && toc_find (&a, &b, &head) && sel_a ().p >= (head >= 0 ? head : a) && sel_a ().p < b;
	static int ids[24]; int nid = 0; char t[400]; int n = 0;
	auto add = [&] (const char *s, int id, bool on = true) {
		if (id && !on) t[n++] = 1;
		for (s = TR (s); *s; s++) t[n++] = *s;
		t[n++] = 0;
		ids[nid++] = id;
	};
	add ("Cut", M_CUT, has_sel ()); add ("Copy", M_COPY, has_sel ()); add ("Paste", M_PASTE); add ("-", 0);
	add ("Font...", M_FONT); add ("Paragraph...", M_PARA);
	if (tbl)
	{
		add ("-", 0);
		add ("Insert Row Below", M_ROWSB); add ("Insert Column Right", M_COLSR); add ("Delete Rows", M_DELR); add ("Delete Columns", M_DELC);
		add ("Merge Cells", M_MERGEC, has_sel ()); add ("Split Cell", M_SPLIT); add ("Table Properties...", M_TPROPS);
	}
	else if (toc) { add ("-", 0); add ("Update Table of Contents", M_TOCUP); }
	else if (g_doc.cur != SY_BODY) { add ("-", 0); add ("Close Header and Footer", M_HF); }
	else { add ("Bullets", M_BULLETS); add ("Numbering", M_NUMBERS); }
	add ("-", 0);
	add ("Select All", M_SELALL);
	t[n] = 0;
	long r = ui_popup_local (ui_ev_field (&ui, EV_X), ui_ev_field (&ui, EV_Y), (long) t, 210);
	if (r >= 0 && r < nid && ids[r]) command (ids[r]); else focus_view ();
}

// ---- the controls' states --------------------------------------------------------------------------------
// The styles of the ribbon's gallery (Home > Styles), in Word's order.
static const int GAL_ST[] = { ST_NORMAL, ST_H1, ST_H2, ST_H3, ST_TITLE, ST_SUBTITLE, ST_QUOTE, ST_CODE };
enum { NGAL = (int) (sizeof GAL_ST / sizeof GAL_ST[0]) };
static int gallery_of (int st) { for (int i = 0; i < NGAL; i++) if (GAL_ST[i] == st) return i; return -1; }
static void refresh ()
{
	if (!g_view) return;
	relayout ();
	CharFmt f = caret_fmt ();
	const Para *q = g_doc.p[sel_a ().p];
	static int eMU = -1, eMR = -1, sSz = -1;
	rb::Ribbon &r = g_rib;
	r.set_on (M_BOLD, f.flags & CF_BOLD); r.set_on (M_ITALIC, f.flags & CF_ITALIC); r.set_on (M_UNDER, f.flags & CF_UNDER);
	r.set_on (M_STRIKE, f.flags & CF_STRIKE); r.set_on (M_SUPER, f.flags & CF_SUPER); r.set_on (M_SUB, f.flags & CF_SUB);
	r.set_on (M_LEFT, q->pf.align == AL_LEFT); r.set_on (M_CENTER, q->pf.align == AL_CENTER);
	r.set_on (M_RIGHT, q->pf.align == AL_RIGHT); r.set_on (M_JUSTIFY, q->pf.align == AL_JUSTIFY);
	r.set_on (M_BULLETS, q->pf.list == LS_BULLET); r.set_on (M_NUMBERS, q->pf.list == LS_NUMBER);
	r.set_on (M_MARKS, g_showMarks);
	r.set_enabled (M_UNDO, g_doc.uptr > 0); r.set_enabled (M_REDO, g_doc.uptr < g_doc.nundo);
	r.set_enabled (M_CUT, has_sel ()); r.set_enabled (M_COPY, has_sel ());
	r.set_enabled (M_TABLE, !in_tbl () && g_doc.cur == SY_BODY);
	r.set_on (M_PORTRAIT, g_doc.page.w <= g_doc.page.h); r.set_on (M_LANDSCAPE, g_doc.page.w > g_doc.page.h);
	r.set_on (M_ZOOMW, g_fitWidth);
	r.set_gallery (M_STYLE, gallery_of (q->pf.style));
	r.show_tab (T_TABLE, in_tbl (), true);
	r.show_tab (T_HF, g_doc.cur != SY_BODY, true);
	{
		char t[240]; snprintf (t, sizeof t, "%s%s - Letters", g_path[0] ? base_name (g_path) : TR ("Untitled"), changed_doc () ? " *" : "");
		r.set_title (t);
	}
	if (eMU != (g_doc.uptr > 0)) { eMU = g_doc.uptr > 0; ui_menu_state (M_UNDO, eMU ? 0 : UMS_DISABLED); }
	if (eMR != (g_doc.uptr < g_doc.nundo)) { eMR = g_doc.uptr < g_doc.nundo; ui_menu_state (M_REDO, eMR ? 0 : UMS_DISABLED); }
	if (s_fontShown != f.font)
	{
		s_fontShown = f.font;
		for (int i = 0; i < g_nfontName; i++) if (!sicmp (g_fontName[i], g_doc.fontName[f.font])) ui_w_set_value (g_font, i);
	}
	if (sSz != f.size && (sSz < 0 || ui_w_get_focus () == g_view))
	{
		sSz = f.size;
		char b[16]; sprintf (b, "%d%s", f.size / 2, f.size & 1 ? ".5" : "");
		ui_w_set_text (g_size, (long) b);
	}
	ui_view_dirty (g_ruler);
	// the status bar: the file, the page, the words
	char l[220], m[100];
	snprintf (l, sizeof l, "%s%s%s", g_path[0] ? base_name (g_path) : TR ("Untitled"), changed_doc () ? "  " : "", changed_doc () ? TR ("(modified)") : "");
	int page = L.hfPage + 1;
	if (g_doc.cur == SY_BODY) { const Para *cq = g_doc.p[g_caret.p]; page = cq->nln ? cq->ln[line_of (cq, g_caret.o, g_atEnd)].page + 1 : 1; }
	snprintf (m, sizeof m, TR ("%s%sPage %d of %d     Words: %d"), g_doc.cur != SY_BODY ? TR (STORY_NAMES[g_doc.cur]) : "", g_doc.cur != SY_BODY ? " - " : "", page + g_doc.page.start - 1, L.npages, g_words);
	status_set (l, m);
	g_countDirty = true;
}

// ---- the window ------------------------------------------------------------------------------------------
static void layout (int w, int h)
{
	g_rib.place (w, h);
	int top = g_rib.height ();
	bool small = w < 720;
	g_rulerH = small ? 0 : RULER_H;
	ui_w_show (g_ruler, !small);
	int vy = top + g_rulerH;
	ui_w_move (g_ruler, 0, top, w, RULER_H);
	ui_w_move (g_view, 0, vy, w, h - vy - STATUS_H);
	ui_w_move (g_status, 0, h - STATUS_H, w, STATUS_H);
	s_x = 0; s_y = vy; s_w = w; s_h = h - vy - STATUS_H;
	ui_view_dirty (g_view); ui_view_dirty (g_ruler); ui_view_dirty (g_status);
}
static void on_resize (long w, long h)
{
	layout ((int) w, (int) h);
	if (g_fitWidth) cmd_zoom_width (true);
	ui_fill (0, 0, ui.w, ui.h, jet (J_FACE));
	ui_view_dirty (g_view);
	ui_w_draw (0);
	ui_update_all ();
}
static void ribbon_moved () { on_resize (ui.w, ui.h); }
// File > Info: what Word says of the document.
static void file_info ()
{
	char t[900];
	const char *dir = "";
	char d[200] = "";
	if (g_path[0]) { scpy (d, g_path, sizeof d); int n = slen (d); while (n > 0 && d[n - 1] != '/' && d[n - 1] != ':') n--; d[n > 1 && d[n - 1] == '/' ? n - 1 : n] = 0; dir = d; }
	snprintf (t, sizeof t, "%s\n%s\t%s\n%s\t%s\n%s\t%d\n%s\t%d\n%s\t%s",
		  g_path[0] ? base_name (g_path) : TR ("Untitled"),
		  TR ("Location"), dir[0] ? dir : TR ("Not saved yet"),
		  TR ("Format"), g_path[0] ? (has_ext (g_path, ".docx") ? "Word (.docx)" : has_ext (g_path, ".odt") ? "OpenDocument (.odt)" : has_ext (g_path, ".txt") ? TR ("Plain text") : "RTF") : "RTF",
		  TR ("Pages"), L.npages, TR ("Words"), g_words,
		  TR ("Changes"), changed_doc () ? TR ("Not saved") : TR ("All saved"));
	g_rib.set_info (t);
}
// Word's ribbon: the tabs, their groups, their commands (the menus' ids). The lists and colours are UIKit's widgets,
// made after the ribbon (they are its children).
static void build_ribbon ()
{
	using namespace rb;
	Ribbon &r = g_rib;
	r.create (&ui, "Letters");
	r.recent_file (APP_HOME "/recent.txt");
	r.on_layout = ribbon_moved;
	r.on_file = file_info;
	r.qat (M_SAVE, "glyph-tb-save", "Save (Ctrl+S)");
	r.qat (M_UNDO, "glyph-tb-undo", "Undo (Ctrl+Z)");
	r.qat (M_REDO, "glyph-tb-redo", "Redo (Ctrl+Y)");
	// File: the Backstage
	r.file_page ("New", "glyph-tb-new", "New");
	r.file_card (M_NEW, "glyph-tb-new", "Blank document", "An empty A4 page, the Normal style");
	r.file_recent ("Open", "glyph-tb-open", "Open");
	r.file_card (M_OPEN, "glyph-tb-open", "Browse", "A document of yours: .rtf, .docx, .odt, .txt");
	r.file_info ("Info", "glyph-tb-info", "Info");
	r.file_sep ();
	r.file_command ("Save", "glyph-tb-save", M_SAVE);
	r.file_command ("Save As", "glyph-tb-save", M_SAVEAS);
	r.file_page ("Print", "glyph-tb-print", "Print");
	r.file_card (M_PRINT, "glyph-tb-print", "Print...", "On a printer of the system, or as a PDF (Ctrl+P)");
	r.file_card (M_PAGESETUP, "glyph-tb-pagesize", "Page Setup...", "Paper, orientation, margins, header and footer");
	r.file_page ("Export", "glyph-tb-export", "Export");
	r.file_card (M_EXPPDF, "glyph-tb-export", "Create a PDF document", "Pages, bookmarks from the headings, title and author");
	r.file_card (M_EXPHTML, "glyph-tb-export", "Web page (HTML)", "The text, its formats and tables, for a browser");
	r.file_card (M_EXPTXT, "glyph-tb-export", "Plain text", "The words only, without any format");

	// Home
	r.tab ("Home");
	r.group ("Clipboard", "glyph-tb-paste");
	Item &paste = r.large (M_PASTE, "glyph-tb-clipboard|glyph-tb-clipboard-a", "Paste", "Paste (Ctrl+V)", F_SPLIT);
	r.menu (paste, M_PASTE, "Paste"); r.menu (paste, M_PASTEPLAIN, "Paste Unformatted");
	r.small (M_CUT, "glyph-tb-cut", "Cut", "Cut (Ctrl+X)");
	r.small (M_COPY, "glyph-tb-copy", "Copy", "Copy (Ctrl+C)");
	r.group ("Font", "A", M_FONT);
	r.rows (2);
	int c = ctl_h ();
	g_font = ui_dropdown (0, 0, 150, c, (long) "Liberation Serif"); ui_w_tip (g_font, (long) "Font");
	r.widget (g_font, 156, 104, "Font", M_FONT);
	g_size = ui_combobox (0, 0, 78, c, (long) "8|9|10|11|12|14|16|18|20|22|24|26|28|36|48|72"); ui_w_tip (g_size, (long) "Font size");
	r.widget (g_size, 78, 70, "Font size", M_FONT);
	r.icon (M_GROW, "A\xE2\x81\xBA", "Increase Font Size", "Increase the font size");
	r.icon (M_SHRINK, "A\xE2\x81\xBB", "Decrease Font Size", "Decrease the font size");
	r.icon (M_CLEARF, "glyph-tb-eraser", "Clear Formatting", "Clear all the formatting of the selection");
	r.next_row ();
	bool fr = !strcmp ((const char *) ui_lang (), "fr");		// (G, I, S as Word in French)
	r.icon (M_BOLD, fr ? "G" : "B", "Bold", "Bold (Ctrl+B)", F_BOLD);
	r.icon (M_ITALIC, "I", "Italic", "Italic (Ctrl+I)", F_ITALIC);
	r.icon (M_UNDER, fr ? "S" : "U", "Underline", "Underline (Ctrl+U)", F_UNDER);
	r.icon (M_STRIKE, "abc", "Strikethrough", "Strikethrough", F_STRIKE);
	r.icon (M_SUB, "x\xE2\x82\x82", "Subscript", "Subscript");
	r.icon (M_SUPER, "x\xC2\xB2", "Superscript", "Superscript");
	g_hilite = ui_colorpicker (0, 0, 34, c - 6, 0xFFFF00); ui_w_tip (g_hilite, (long) "Text Highlight Colour");
	r.widget (g_hilite, 34, 34, "Text Highlight Colour", M_NOHILITE);
	g_color = ui_colorpicker (0, 0, 34, c - 6, 0xC00000); ui_w_tip (g_color, (long) "Font Colour");
	r.widget (g_color, 34, 34, "Font Colour", M_AUTOCOL);
	r.group ("Paragraph", "glyph-tb-alignl", M_PARA);
	r.rows (2);
	r.icon (M_BULLETS, "glyph-tb-bullets", "Bullets", "Bullets");
	r.icon (M_NUMBERS, "glyph-tb-numbers", "Numbering", "Numbering");
	r.icon (M_OUTDENT, "glyph-tb-outdent", "Decrease Indent", "Decrease indent");
	r.icon (M_INDENT, "glyph-tb-indent", "Increase Indent", "Increase indent");
	r.icon (M_MARKS, "glyph-tb-marks", "Show/Hide \xC2\xB6", "Show the formatting marks (\xC2\xB6)");
	r.next_row ();
	r.icon (M_LEFT, "glyph-tb-alignl", "Align Left", "Align left (Ctrl+L)");
	r.icon (M_CENTER, "glyph-tb-alignc", "Centre", "Centre (Ctrl+E)");
	r.icon (M_RIGHT, "glyph-tb-alignr", "Align Right", "Align right (Ctrl+R)");
	r.icon (M_JUSTIFY, "glyph-tb-alignj", "Justify", "Justify (Ctrl+J)");
	r.icon (M_TABS, "glyph-tb-spacing", "Tabs...", "Tab stops...");
	r.group ("Styles", "glyph-tb-cellstyle", M_PARA);
	Item &gal = r.gallery (M_STYLE, "Styles", 84, 5);
	for (int i = 0; i < NGAL; i++)
	{
		const Style &st = STYLES[GAL_ST[i]];
		bool sans = strstr (st.font, "Sans") != 0, mono = strstr (st.font, "Mono") != 0, b = st.flags & CF_BOLD, it = st.flags & CF_ITALIC;
		int fn = mono ? UFN_MONO : sans ? (b ? UFN_BOLD : it ? UFN_ITALIC : UFN_SANS) : (b ? UFN_SERIFBOLD : it ? UFN_SERIFITALIC : UFN_SERIF);
		r.gal_add (gal, st.name, "AaBbCc", ui_font_get (fn), 9 + st.size / 6, st.color == AUTO ? 0xFF000000 : st.color);
	}
	r.group ("Editing", "glyph-tb-find");
	r.small (M_FIND, "glyph-tb-find", "Find", "Find (Ctrl+F)");
	r.small (M_FIND, "glyph-tb-replace", "Replace", "Find and Replace");
	r.small (M_SELALL, "glyph-tb-select", "Select All", "Select all (Ctrl+A)");

	// Insert
	r.tab ("Insert");
	r.group ("Pages", "glyph-tb-pagebreak");
	r.large (M_PBREAK, "glyph-tb-pagebreak", "Page Break", "Start the next page here (Ctrl+Enter)");
	r.group ("Tables", "glyph-tb-table");
	r.large (M_TABLE, "glyph-tb-table", "Table", "Insert a table");
	r.group ("Illustrations", "glyph-tb-image");
	r.large (M_IMAGE, "glyph-tb-image", "Pictures", "Insert a picture from a file (PNG, BMP, JPEG)");
	r.group ("Header & Footer", "glyph-tb-header");
	r.large (M_HF, "glyph-tb-header|glyph-tb-header-a", "Header", "Edit the header of the page");
	r.large (M_HF, "glyph-tb-footer|glyph-tb-footer-a", "Footer", "Edit the footer of the page");
	r.large (M_PNUM, "glyph-tb-pagenum|glyph-tb-pagenum-a", "Page Number", "Page numbers in the header or the footer");
	r.group ("Text", "glyph-tb-textbox");
	r.small (M_DATE, "glyph-tb-datetime", "Date & Time", "Insert the date or the time");
	r.small (M_FIELD, "glyph-tb-braces", "Field...", "Insert a field: page, pages, date, a mail merge's field");
	r.group ("Symbols", "\xCE\xA9");
	r.large (M_SYMBOL, "\xCE\xA9", "Symbol", "Insert a special character");

	// Layout
	r.tab ("Layout");
	r.group ("Page Setup", "glyph-tb-margins", M_PAGESETUP);
	Item &mar = r.large (M_PAGESETUP, "glyph-tb-margins", "Margins", "The page's margins", F_MENU);
	r.menu (mar, M_MNORMAL, "Normal (2.5 cm)"); r.menu (mar, M_MNARROW, "Narrow (1.27 cm)"); r.menu (mar, M_MMODERATE, "Moderate"); r.menu (mar, M_MWIDE, "Wide");
	r.sep (mar); r.menu (mar, M_PAGESETUP, "Custom Margins...");
	Item &ori = r.large (M_ORIENT, "glyph-tb-orient", "Orientation", "Portrait or landscape pages", F_MENU);
	r.menu (ori, M_PORTRAIT, "Portrait"); r.menu (ori, M_LANDSCAPE, "Landscape");
	Item &siz = r.large (M_SA4, "glyph-tb-pagesize", "Size", "The paper's size", F_MENU);
	r.menu (siz, M_SA4, "A4 (21 x 29.7 cm)"); r.menu (siz, M_SA5, "A5 (14.8 x 21 cm)"); r.menu (siz, M_SLETTER, "Letter (8.5 x 11 in)"); r.menu (siz, M_SLEGAL, "Legal (8.5 x 14 in)");
	r.sep (siz); r.menu (siz, M_PAGESETUP, "More Paper Sizes...");
	r.large (M_PBREAK, "glyph-tb-pagebreak", "Breaks", "A page break");
	r.group ("Paragraph", "glyph-tb-indent", M_PARA);
	r.small (M_INDENT, "glyph-tb-indent", "Increase Indent");
	r.small (M_OUTDENT, "glyph-tb-outdent", "Decrease Indent");
	r.small (M_PARA, "glyph-tb-spacing", "Spacing...", "Indents and spacing of the paragraph");

	// References
	r.tab ("References");
	r.group ("Table of Contents", "glyph-tb-toc");
	r.large (M_TOC, "glyph-tb-toc", "Table of Contents", "A table of contents from the headings");
	r.small (M_TOCUP, "glyph-tb-redo", "Update Table", "Update the table of contents");

	// Mailings
	r.tab ("Mailings");
	r.group ("Start Mail Merge", "glyph-tb-mail");
	r.large (M_MAIL, "glyph-tb-mail", "Start Mail Merge", "A letter for each record of a Cardfile");
	r.large (M_FIELD, "glyph-tb-braces", "Insert Merge Field", "A field of the records");

	// Review
	r.tab ("Review");
	r.group ("Proofing", "glyph-tb-wordcount");
	r.large (M_COUNT, "glyph-tb-wordcount", "Word Count", "Words, characters, paragraphs, pages");
	r.group ("Find", "glyph-tb-find");
	r.large (M_FIND, "glyph-tb-replace", "Find and Replace", "Find and Replace (Ctrl+F)");

	// View
	r.tab ("View");
	r.group ("Show", "glyph-tb-ruler");
	r.small (M_UNITS, "glyph-tb-ruler", "Ruler Units", "The ruler in inches or centimetres");
	r.small (M_MARKS, "glyph-tb-marks", "Formatting Marks", "Show the formatting marks", F_TOGGLE);
	r.small (M_HF, "glyph-tb-header", "Header and Footer");
	r.group ("Zoom", "glyph-tb-zoom");
	Item &zm = r.large (M_ZOOMIN, "glyph-tb-zoom", "Zoom", "Zoom", F_MENU);
	r.menu (zm, M_ZOOMIN, "Zoom In"); r.menu (zm, M_ZOOMOUT, "Zoom Out");
	r.large (M_ZOOM100, "100", "100 %", "Actual size (100 %)");
	r.small (M_ZOOMP, "glyph-tb-onepage", "One Page", "The whole page in the window");
	r.small (M_ZOOMW, "glyph-tb-pagewidth", "Page Width", "The page's width fills the window");

	// the contextual tabs: Table Layout (in a table), Header & Footer (while one is edited)
	T_TABLE = r.tab ("Table Layout", true);
	r.group ("Table", "glyph-tb-table");
	r.small (M_SELT, "glyph-tb-select", "Select Table");
	r.small (M_TPROPS, "glyph-tb-cellformat", "Properties", "Table Properties...");
	r.group ("Rows & Columns", "glyph-tb-inscells", M_TPROPS);
	Item &del = r.large (M_DELR, "glyph-tb-delcells|glyph-tb-delcells-a", "Delete", "Delete rows, columns or the table", F_MENU);
	r.menu (del, M_DELR, "Delete Rows"); r.menu (del, M_DELC, "Delete Columns"); r.menu (del, M_DELT, "Delete Table");
	r.large (M_ROWSA, "glyph-tb-inscells|glyph-tb-inscells-a", "Insert Above", "Insert a row above");
	r.small (M_ROWSB, "glyph-tb-down", "Insert Below", "Insert a row below");
	r.small (M_COLSL, "glyph-tb-left", "Insert Left", "Insert a column on the left");
	r.small (M_COLSR, "glyph-tb-right", "Insert Right", "Insert a column on the right");
	r.group ("Merge", "glyph-tb-merge");
	r.small (M_MERGEC, "glyph-tb-merge", "Merge Cells");
	r.small (M_SPLIT, "glyph-tb-columns", "Split Cells", "Split the merged cell");
	r.group ("Cell Size", "glyph-tb-columns");
	r.small (M_EVEN, "glyph-tb-columns", "Distribute Columns", "Give the columns the same width");
	T_HF = r.tab ("Header & Footer", true);
	r.group ("Header & Footer", "glyph-tb-header");
	r.large (M_PNUM, "glyph-tb-pagenum|glyph-tb-pagenum-a", "Page Number");
	r.large (M_DATE, "glyph-tb-datetime", "Date & Time");
	r.large (M_FIELD, "glyph-tb-braces", "Field");
	r.group ("Close", "glyph-tb-cross");
	r.large (M_HF, "glyph-tb-cross", "Close Header and Footer", "Back to the body of the document (Esc)", F_ACCENT);
}
static void build_window ()
{
	s_jet = (const unsigned *) ui_tokens ();
	int w = (int) ui.w, h = (int) ui.h;
	ui_fill (0, 0, w, h, jet (J_FACE));
	build_ribbon ();
	g_rib.place (w, h);
	int top = g_rib.height ();
	g_ruler = ui_view (0, top, w, RULER_H, 0);
	ui_view_on (g_ruler, (long) ruler_paint, (long) ruler_mouse, 0, 0);
	int vy = top + RULER_H;
	pv_create (0, vy, w, h - vy - STATUS_H);
	g_status = ui_view (0, h - STATUS_H, w, STATUS_H, 0);
	ui_view_on (g_status, (long) status_paint, (long) status_mouse, 0, 0);
	g_zoomBy = zoom_by;
	g_onChange = refresh;
	g_mergeShow = show_page;
	ui_menu ((long) MENUS);
}
static void control (long w, long code, long evType)
{
	if (pv_event (w, code)) return;
	if (w == g_font && code == UN_CHANGE)
	{
		int i = (int) wval (g_font);
		if (i >= 0 && i < g_nfontName) { CfChange c; c.what = CH_FONT; c.font = (short) doc_font (g_doc, g_fontName[i]); ed_format (c); after_edit (); }
		return;
	}
	if (w == g_size && code == UN_CHANGE) { if (evType != WEV_KEY) size_typed (); return; }	// (picked; typed: Enter)
	if (w == g_color && code == UN_CHANGE) { apply_color ((unsigned) wval (g_color) & 0xFFFFFF); return; }
	if (w == g_hilite && code == UN_CHANGE) { apply_hilite ((unsigned) wval (g_hilite) & 0xFFFFFF); return; }
}
// A command of the ribbon: the menus' ids, and its own.
static void ribbon_command (int id)
{
	if (id == rb::RB_RECENT) { if (confirm ()) load_path (g_rib.recent_pick ()); focus_view (); return; }
	if (id == M_STYLE) { int k = g_rib.gallery_pick (); if (k >= 0 && k < NGAL) set_style (GAL_ST[k]); return; }
	if (id == M_CUT || id == M_COPY || id == M_PASTE) focus_view ();
	command (id);
}
static void word_count ()
{
	unsigned t = ticks ();
	if (!g_countDirty || t - g_countT <= 40) return;			// (the words counted when typing pauses: the body's)
	g_countDirty = false; g_countT = t;
	int n; Para **p = story_p (g_doc, SY_BODY, &n);
	Counts c = para_count (p, mkpos (0, 0), mkpos (n - 1, p[n - 1]->len));
	if (c.words != g_words) { g_words = c.words; refresh (); g_countDirty = false; }
}

// A file dropped on the window is opened, dropped text inserted.
static void dropped ()
{
	static char b[1 << 16];
	long kind = 0, n = uikit_drop_get (b, sizeof b - 1, &kind);
	if (n <= 0) return;
	b[n] = 0;
	if (kind == UDT_TEXT)
	{
		unsigned *u = new unsigned[n + 1];
		int m = decode_text (b, (int) n, u, (int) n + 1);
		ed_type (u, m);
		delete[] u;
		after_edit ();
		return;
	}
	char *e = b; while (*e && *e != '\n') e++;
	*e = 0;
	if (kind == UDT_FILES && confirm ()) load_path (b);
	focus_view ();
}
static void now_hook (int *y, int *mo, int *d, int *h, int *mi, int *s) { now_datetime (y, mo, d, h, mi, s); }

static int run (int argc, char **argv)
{
	if (!uikit_open (&ui) || !documentkit_kit_open () || !archivekit_kit_open ()) return 1;
	{ char lang[80]; snprintf (lang, sizeof lang, "/apps/letters.app/lang-%s.txt", (const char *) ui_lang ()); ui_tr_load ((long) lang); }
	long scr[4] = { 1024, 768, 0, 0 };
	ui_screen ((long) scr);
	int ww = wmin (W, (int) scr[0] - 8), wh = wmin (H, (int) (scr[1] - scr[3] - scr[2]) - 32 - DOCK_H);
	if (ui_window_ex (0, scr[3], ww, wh, (long) "Letters", WF_RESIZABLE) <= 0) return 1;
	ui_min_size (620, 420);
	ui_on_resize ((long) on_resize, 0);
	mkdir ("HOME:", 0755); mkdir (APP_HOME, 0755); mkdir (DOCS_DIR, 0755);
	g_now = now_hook;
	doc_init (g_doc); doc_new (g_doc);
	L.d = &g_doc; L.zoom = 100;
	build_window ();
	layout ((int) ui.w, (int) ui.h);
	doc_loaded ();
	if (L.pageW + 2 * GAP > viewW ()) cmd_zoom_width (true);
	ui_w_focus (g_view);
	ui_view_dirty (g_view);
	ui_w_draw (0);
	ui_update_all ();

	// A mail merge's documents, a file named on the command line, else the one kept at the last close.
	if (argc > 2 && !strcmp (argv[1], "--merge"))
	{
		int r = merge_job (argv[2], g_path, sizeof g_path);
		if (r == 2) load_path (g_path);
		else { if (r != 1) doc_new (g_doc); g_path[0] = 0; doc_loaded (); if (r == 1) g_saved = g_doc.changes + 1; }
	}
	else if (argc > 1 && argv[1][0]) load_path (argv[1]);
	else
	{
		int n = 0; char *b = file_read (RECOVER, &n);
		if (b)
		{
			if (n > 0 && rtf_is (b, n) && ui_message ((long) "Letters", (long) TR ("Letters was closed with unsaved changes. Open the recovered document?"), UM_YESNO) == 1)
			{
				rtf_load (g_doc, b, n);
				if (g_doc.n == 0) doc_new (g_doc);
				int nn = 0; char *nb = file_read (RECOVER_NAME, &nn);
				g_path[0] = 0;
				if (nb) { scpy (g_path, nb, sizeof g_path); delete[] nb; }
				doc_loaded ();
				g_saved = g_doc.changes + 1;			// (still unsaved)
			}
			delete[] b;
			unlink (RECOVER); unlink (RECOVER_NAME);
		}
	}
	refresh ();
	ui_view_dirty (g_view);
	ui_w_draw (0);
	ui_update_all ();
	focus_view ();

	unsigned last = 0;
	for (;;)
	{
		long t = ui_event (50);
		if (t == WEV_CLOSE)
		{					// unsaved: the question (No: the changes are dropped, no recovery copy either)
			if (!confirm ()) { focus_view (); continue; }
			g_saved = g_doc.changes;
			break;
		}
		if (t == WEV_MENU) { command (ui_ev_field (&ui, EV_CODE)); ui_view_dirty (g_status); }
		else if (t == WEV_DROP) dropped ();
		else if (t > 0)
		{
			bool press = t == WEV_KEY && ui_ev_field (&ui, EV_KIND) != 0;
			int hid = ui_ev_field (&ui, EV_CODE);
			long code = 0, taken = 0;
			long w = uikit_w_event (&code, &taken);
			if (code)
			{
				int id = g_rib.event (w, code);
				if (id > 0) ribbon_command (id); else control (w, code, t);
				ui_view_dirty (g_status);
			}
			if (g_ctxX >= 0) { g_ctxX = -1; context_menu (); }
			if (press && hid == KEY_ENTER && ui_w_get_focus () != g_view) size_typed ();
			if (press && !taken && !g_rib.key (hid, ui_ev_field (&ui, EV_MODS))) { long id = ui_menu_key (0); if (id >= 0) command ((int) id); }
			if (t == WEV_KEY || t == WEV_MOUSE) refresh ();
		}
		else ui_w_idle ();
		unsigned now = ticks ();
		if (now - last >= 5) { last = now; pv_tick (); word_count (); }
		bars_sync ();
		ui_view_flush ();
	}

	// Still unsaved here (closing asks first, so this is a safety net): the document kept for the next start.
	if (g_doc.cur != SY_BODY) doc_story (g_doc, SY_BODY);
	if (changed_doc () && !(g_doc.n == 1 && g_doc.p[0]->len == 0))
	{
		Out o; o.init ();
		rtf_save (g_doc, o);
		file_write (RECOVER, o.b, o.n);
		o.free ();
		if (g_path[0]) file_write (RECOVER_NAME, g_path, slen (g_path));
	}
	return 0;
}

} // namespace wr

int main (int argc, char **argv) { return wr::run (argc, argv); }
