//
// bars.h -- around the grid: the ribbon (Excel's tabs and groups: src/lib/ribbon), the formula bar (the Name Box: the cell or range chosen, a reference typed there goes
// to it; the function wizard and AutoSum; while a cell is edited Cancel / Accept; the input line, a
// ui_textbox that holds the cell's content, edited there as in the cell), the sheets' tabs (ui_tabstrip: a
// click shows one, "+" adds one, the right button its menu), the status bar (a small view: the sheet, the
// mode, the sum / average / count of the selection, the zoom).
//
#ifndef _sheet_bars_h
#define _sheet_bars_h

#include "grid.h"
#include "../../lib/ribbon/ribbon.h"

namespace ss {

// The commands: the menus' ids, the buttons'.
enum {	M_NEW = 1, M_OPEN, M_SAVE, M_SAVEAS, M_EXPCSV, M_EXPPDF, M_PRINT,
	M_UNDO = 10, M_REDO, M_CUT, M_COPY, M_PASTE, M_PASTESP, M_CLEAR, M_FILLD, M_FILLR, M_SELALL, M_FIND, M_GOTO,
	M_ZOOMIN = 30, M_ZOOMOUT, M_ZOOM100, M_FREEZE, M_GRIDL, M_FORMULAS,
	M_INSROW = 40, M_INSCOL, M_FUNC, M_NAMES, M_SUM, M_CHART, M_INSSHEET, M_DATE, M_TIME,
	M_FORMAT = 50, M_COND, M_BOLD, M_ITALIC, M_UNDER, M_STRIKE, M_MERGE, M_WRAP, M_ROWH, M_COLW, M_OPTW, M_HIDER, M_HIDEC, M_SHOW, M_CLRFMT,
	M_NOFILL, M_AUTOCOL, M_LEFT, M_CENTER, M_RIGHT, M_VTOP, M_VMID, M_VBOT, M_CURRENCY, M_PERCENT, M_THOUSANDS, M_DECP, M_DECM, M_BORDERS,
	M_DELROW = 80, M_DELCOL, M_DELSHEET, M_RENSHEET, M_DUPSHEET, M_SHLEFT, M_SHRIGHT,
	M_SORTA = 90, M_SORTD, M_SORT, M_FILTER, M_RECALC,
	M_ACCEPT = 100, M_CANCEL,
	M_BORD0 = 110,							// (the ribbon's: the borders' presets, 11)
	M_CUR0 = 125,							// (the currencies, 5)
	M_GROW = 130, M_SHRINK, M_INDENT, M_OUTDENT, M_CSTYLE, M_CLEARALL,
	M_ZOOM0 = 140,							// (the zooms, NZOOMS)
	M_COUNT = 160 };

static const char MENUS[] =
	"MFile\n"
	"I1\tNew\tCtrl+N\n" "I2\tOpen...\tCtrl+O\n" "I3\tSave\tCtrl+S\n" "I4\tSave As...\n" "I5\tExport as CSV...\n" "I6\tExport as PDF...\n" "-\n" "I7\tPrint...\tCtrl+P\n"
	"MEdit\n"
	"I10\tUndo\tCtrl+Z\n" "I11\tRedo\tCtrl+Y\n" "-\n" "I12\tCut\tCtrl+X\n" "I13\tCopy\tCtrl+C\n" "I14\tPaste\tCtrl+V\n" "I15\tPaste Special...\n" "I16\tDelete Contents\tDel\n" "-\n"
	"I17\tFill Down\tCtrl+D\n" "I18\tFill Right\tCtrl+R\n" "I19\tSelect All\tCtrl+A\n" "I20\tFind and Replace...\tCtrl+F\n" "I21\tGo To...\tCtrl+G\n"
	"MView\n"
	"I30\tZoom In\n" "I31\tZoom Out\n" "I32\tActual Size (100%)\n" "-\n" "I33\tFreeze Panes\n" "I34\tGridlines\n" "I35\tFormulas\n"
	"MInsert\n"
	"I40\tRows Above\n" "I41\tColumns Before\n" "-\n" "I42\tFunction...\n" "I43\tNames...\n" "I44\tAutoSum\n" "I45\tChart...\n" "I46\tSheet\n" "-\n" "I47\tCurrent Date\n" "I48\tCurrent Time\n"
	"MFormat\n"
	"I50\tCells...\n" "I51\tConditional Formatting...\n" "-\n" "I52\tBold\tCtrl+B\n" "I53\tItalic\tCtrl+I\n" "I54\tUnderline\tCtrl+U\n" "I56\tMerge and Centre\n" "I57\tWrap Text\n" "-\n"
	"I58\tRow Height...\n" "I59\tColumn Width...\n" "I60\tOptimal Column Width\n" "I61\tHide Rows\n" "I62\tHide Columns\n" "I63\tShow Rows and Columns\n" "-\n"
	"I64\tClear Formatting\n" "I65\tNo Fill\n" "I66\tAutomatic Text Colour\n"
	"MSheet\n"
	"I80\tDelete Rows\n" "I81\tDelete Columns\n" "-\n" "I46\tInsert Sheet\n" "I82\tDelete Sheet\n" "I83\tRename Sheet...\n" "I84\tDuplicate Sheet\n" "I85\tMove Sheet Left\n" "I86\tMove Sheet Right\n"
	"MData\n"
	"I90\tSort Ascending\n" "I91\tSort Descending\n" "I92\tSort...\n" "I93\tAutoFilter\n" "I94\tRecalculate\tF9\n";

struct Tool { int id; const char *glyph; const char *tip; int fl; };	// (fl: UTB_*)
static const Tool TOOLSF[] = {
	{ M_FUNC, "\xC6\x92", "Insert Function...", 0 }, { M_SUM, "\xCE\xA3", "AutoSum: the sum of the numbers above or at the left", 0 },
	{ M_CANCEL, "\xE2\x9C\x95", "Cancel (Esc)", 0 }, { M_ACCEPT, "\xE2\x9C\x93", "Accept (Enter)", 0 } };

enum { TABS_H = 28, STATUS_H = 22 };
static long g_btn[M_COUNT];
static rb::Ribbon g_rib;
static long g_fbar, g_fbarb, g_font, g_size, g_numfmt, g_cText, g_cFill, g_name, g_fline, g_tabs, g_status;
static const int ZOOMS[] = { 25, 50, 75, 90, 100, 110, 125, 150, 175, 200, 250, 300, 400 };
enum { NZOOMS = 13 };
static const char *const SIZE_NAMES[] = { "6", "7", "8", "9", "10", "10.5", "11", "12", "14", "16", "18", "20", "22", "24", "26", "28", "32", "36", "40", "48", "54", "60", "72" };
static const int SIZE_VALS[] = { 60, 70, 80, 90, 100, 105, 110, 120, 140, 160, 180, 200, 220, 240, 260, 280, 320, 360, 400, 480, 540, 600, 720 };
enum { NSIZES = 23 };
// The fonts offered: names that map on the card's three families (the file keeps the name).
static const char *const FONT_NAMES[] = { "Calibri", "Arial", "Verdana", "Times New Roman", "Georgia", "Cambria", "Courier New", "Consolas" };
enum { NFONTNAMES = 8 };
// Home > Number: Excel's list of formats (Currency: the currency chosen last; the last one: the dialog).
static const char *const NUMFMT_NAMES[] = { "General", "Number", "Currency", "Short Date", "Long Date", "Time", "Percentage", "Fraction", "Scientific", "Text", "More Number Formats..." };
static const char *const NUMFMT_CODES[] = { "General", "0.00", 0, "dd/mm/yyyy", "dddd d mmmm yyyy", "hh:mm:ss", "0.00%", "# ?/?", "0.00E+00", "@", 0 };
enum { NNUMFMT = 11, NF_CURRENCY = 2, NF_MORE = 10 };
// Home > Cell Styles: Excel's first ones (a fill, an ink, bold, a size, the borders of Total).
struct CellStyle { const char *name; unsigned fill, ink; bool bold; int size; bool total; };
static const CellStyle CELL_STYLES[] = {
	{ "Normal", AUTO, AUTO, false, 0, false }, { "Good", 0xC6EFCE, 0x006100, false, 0, false }, { "Bad", 0xFFC7CE, 0x9C0006, false, 0, false },
	{ "Neutral", 0xFFEB9C, 0x9C5700, false, 0, false }, { "Note", 0xFFFFCC, AUTO, false, 0, false }, { "Title", AUTO, 0x44546A, true, 180, false },
	{ "Heading 1", AUTO, 0x44546A, true, 150, false }, { "Heading 2", AUTO, 0x44546A, true, 130, false }, { "Total", AUTO, AUTO, true, 0, true },
	{ "Input", 0xFFCC99, 0x3F3F76, false, 0, false }, { "Output", 0xF2F2F2, 0x3F3F3F, true, 0, false }, { "Warning Text", AUTO, 0xFF0000, false, 0, false } };
enum { NCELLSTYLES = 12 };

// Home > Borders, Home > Number's currencies: the menus' entries (BP_* order; CURRENCIES' order).
static const char *const BP_LABELS[] = { "No Border", "All Borders", "Outside Borders", "Thick Outside Borders", "Bottom Border", "Top Border", "Left Border", "Right Border", "Bottom Double Border", "Thick Bottom Border", "Inside Borders" };
static const char *const CUR_LABELS[] = { "\xE2\x82\xAC Euro", "$ Dollar", "\xC2\xA3 Pound", "\xC2\xA5 Yen", "CHF Franc" };

// A list of names into a drop-down (tr: the app's words; not the fonts, nor the sheet's own texts).
static void dd_fill (long dd, const char *const *names, int n, bool tr = false)
{
	ui_list_clear (dd);
	for (int i = 0; i < n; i++) ui_list_add (dd, (long) (tr ? TR (names[i]) : names[i]), 0);
}
static long dd_make (int x, int y, int w, int h, const char *const *names, int n, int sel, bool tr = false)
{
	long dd = ui_dropdown (x, y, w, h, (long) "");
	dd_fill (dd, names, n, tr);
	ui_w_set_value (dd, sel);
	return dd;
}

static void tool_row (long bar, const Tool *t, int n)
{
	for (int i = 0; i < n; i++)
	{
		long b = ui_toolbar_add (bar, (long) t[i].glyph, 0, t[i].fl);
		ui_w_tip (b, (long) t[i].tip);
		g_btn[t[i].id] = b;
	}
}

// Excel's ribbon: the tabs, their groups, their commands (the menus' ids). The lists and colours are UIKit's
// widgets, made after the ribbon (they are its children).
static void ribbon_build (void (*moved) (), void (*info) ())
{
	using namespace rb;
	Ribbon &r = g_rib;
	r.create (&ui, "Spreadsheet");
	r.recent_file ("HOME:/sheet/recent.txt");
	r.on_layout = moved;
	r.on_file = info;
	r.qat (M_SAVE, "glyph-tb-save", "Save (Ctrl+S)");
	r.qat (M_UNDO, "glyph-tb-undo", "Undo (Ctrl+Z)");
	r.qat (M_REDO, "glyph-tb-redo", "Redo (Ctrl+Y)");
	// File: the Backstage
	r.file_page ("New", "glyph-tb-new", "New");
	r.file_card (M_NEW, "glyph-tb-new", "Blank workbook", "One empty sheet");
	r.file_recent ("Open", "glyph-tb-open", "Open");
	r.file_card (M_OPEN, "glyph-tb-open", "Browse", "A workbook of yours: .xlsx, .ods, .csv");
	r.file_info ("Info", "glyph-tb-info", "Info");
	r.file_sep ();
	r.file_command ("Save", "glyph-tb-save", M_SAVE);
	r.file_command ("Save As", "glyph-tb-save", M_SAVEAS);
	r.file_page ("Print", "glyph-tb-print", "Print");
	r.file_card (M_PRINT, "glyph-tb-print", "Print...", "The sheet on a printer of the system, or as a PDF (Ctrl+P)");
	r.file_page ("Export", "glyph-tb-export", "Export");
	r.file_card (M_EXPPDF, "glyph-tb-export", "Create a PDF document", "Print to the PDF printer");
	r.file_card (M_EXPCSV, "glyph-tb-export", "CSV (comma delimited)", "The values of the sheet, for any program");

	int c = ctl_h ();
	bool fr = !strcmp ((const char *) ui_lang (), "fr");		// (G, I, S as Excel in French)
	// Home
	r.tab ("Home");
	r.group ("Clipboard", "glyph-tb-paste");
	Item &paste = r.large (M_PASTE, "glyph-tb-clipboard|glyph-tb-clipboard-a", "Paste", "Paste (Ctrl+V)", F_SPLIT);
	r.menu (paste, M_PASTE, "Paste"); r.menu (paste, M_PASTESP, "Paste Special...");
	r.small (M_CUT, "glyph-tb-cut", "Cut", "Cut (Ctrl+X)");
	r.small (M_COPY, "glyph-tb-copy", "Copy", "Copy (Ctrl+C)");
	r.group ("Font", "A", M_FORMAT);
	r.rows (2);
	g_font = dd_make (0, 0, 132, c, FONT_NAMES, NFONTNAMES, 0); ui_w_tip (g_font, (long) "Font");
	r.widget (g_font, 136, 96, "Font", M_FORMAT);
	g_size = dd_make (0, 0, 60, c, SIZE_NAMES, NSIZES, 6); ui_w_tip (g_size, (long) "Font size");
	r.widget (g_size, 60, 56, "Font size", M_FORMAT);
	r.icon (M_GROW, "A\xE2\x81\xBA", "Increase Font Size", "Increase the font size");
	r.icon (M_SHRINK, "A\xE2\x81\xBB", "Decrease Font Size", "Decrease the font size");
	r.next_row ();
	r.icon (M_BOLD, fr ? "G" : "B", "Bold", "Bold (Ctrl+B)", F_BOLD);
	r.icon (M_ITALIC, "I", "Italic", "Italic (Ctrl+I)", F_ITALIC);
	r.icon (M_UNDER, fr ? "S" : "U", "Underline", "Underline (Ctrl+U)", F_UNDER);
	r.icon (M_STRIKE, "abc", "Strikethrough", "Strikethrough", F_STRIKE);
	Item &bd = r.icon (M_BORDERS, "glyph-tb-borders", "Borders", "Borders", F_SPLIT);
	for (int i = 0; i < 11; i++) { if (i == 1 || i == 4 || i == 8) r.sep (bd); r.menu (bd, M_BORD0 + i, BP_LABELS[i]); }
	r.sep (bd); r.menu (bd, M_FORMAT, "More Borders...");
	g_cFill = ui_colorpicker (0, 0, 34, c - 6, 0xFFF2CC); ui_w_tip (g_cFill, (long) "Fill Colour");
	r.widget (g_cFill, 34, 34, "Fill Colour", M_NOFILL);
	g_cText = ui_colorpicker (0, 0, 34, c - 6, 0xC00000); ui_w_tip (g_cText, (long) "Font Colour");
	r.widget (g_cText, 34, 34, "Font Colour", M_AUTOCOL);
	r.group ("Alignment", "glyph-tb-alignc", M_FORMAT);
	r.rows (2);
	r.icon (M_VTOP, "glyph-tb-vtop", "Top Align", "Align the text to the top of the cell");
	r.icon (M_VMID, "glyph-tb-vmid", "Middle Align", "Centre the text between the top and the bottom");
	r.icon (M_VBOT, "glyph-tb-vbot", "Bottom Align", "Align the text to the bottom of the cell");
	r.next_row ();
	r.icon (M_LEFT, "glyph-tb-alignl", "Align Left", "Align the text to the left");
	r.icon (M_CENTER, "glyph-tb-alignc", "Centre", "Centre the text");
	r.icon (M_RIGHT, "glyph-tb-alignr", "Align Right", "Align the text to the right");
	r.icon (M_OUTDENT, "glyph-tb-outdent", "Decrease Indent", "Move the text closer to the border");
	r.icon (M_INDENT, "glyph-tb-indent", "Increase Indent", "Move the text away from the border");
	r.cols ();
	r.small (M_WRAP, "glyph-tb-wrap", "Wrap Text", "Long text on several lines in the cell", F_TOGGLE);
	r.small (M_MERGE, "glyph-tb-merge", "Merge & Centre", "Join the selected cells into one, centred (again: unmerge)", F_TOGGLE);
	r.group ("Number", "glyph-tb-numbers", M_FORMAT);
	r.rows (2);
	g_numfmt = dd_make (0, 0, 150, c, NUMFMT_NAMES, NNUMFMT, 0, true); ui_w_tip (g_numfmt, (long) "Number Format");
	r.widget (g_numfmt, 150, 100, "Number Format", M_FORMAT);
	r.next_row ();
	Item &cur = r.icon (M_CURRENCY, "\xE2\x82\xAC", "Accounting Number Format", "Currency format", F_SPLIT);
	for (int i = 0; i < 5; i++) r.menu (cur, M_CUR0 + i, CUR_LABELS[i]);
	r.sep (cur); r.menu (cur, M_FORMAT, "More Number Formats...");
	r.icon (M_PERCENT, "%", "Percent Style", "Percent format");
	r.icon (M_THOUSANDS, "000", "Comma Style", "Thousands' separator, two decimals");
	r.icon (M_DECP, "\xE2\x86\x90.00", "Increase Decimal", "Show one more decimal");
	r.icon (M_DECM, "\xE2\x86\x92.0", "Decrease Decimal", "Show one decimal less");
	r.group ("Styles", "glyph-tb-cellstyle");
	r.large (M_COND, "glyph-tb-condfmt|glyph-tb-condfmt-a", "Conditional Formatting", "Colours, data bars by the cells' values");
	Item &gal = r.gallery (M_CSTYLE, "Cell Styles", 70, 4);
	for (int i = 0; i < NCELLSTYLES; i++)
	{
		const CellStyle &cs = CELL_STYLES[i];
		long f = ui_font_get (cs.bold ? UFN_BOLD : UFN_SANS);
		r.gal_add (gal, cs.name, "", f, 12, cs.ink == AUTO ? 0xFF000000 : cs.ink);
		if (cs.fill != AUTO) { unsigned sw = cs.fill; r.gal_swatches (gal, i, &sw, 1); }
		else { GalEntry &e = gal.gal.back (); e.sample = "Abc"; e.px = cs.size ? cs.size / 10 + 2 : 12; }
	}
	r.group ("Cells", "glyph-tb-inscells");
	Item &ins = r.large (M_INSROW, "glyph-tb-inscells|glyph-tb-inscells-a", "Insert Cells", "Insert rows, columns or a sheet", F_SPLIT);
	r.menu (ins, M_INSROW, "Insert Sheet Rows"); r.menu (ins, M_INSCOL, "Insert Sheet Columns"); r.sep (ins); r.menu (ins, M_INSSHEET, "Insert Sheet");
	Item &del = r.large (M_DELROW, "glyph-tb-delcells|glyph-tb-delcells-a", "Delete Cells", "Delete rows, columns or the sheet", F_SPLIT);
	r.menu (del, M_DELROW, "Delete Sheet Rows"); r.menu (del, M_DELCOL, "Delete Sheet Columns"); r.sep (del); r.menu (del, M_DELSHEET, "Delete Sheet");
	Item &fm = r.large (M_FORMAT, "glyph-tb-cellformat", "Format", "Rows, columns, sheets, cells", F_MENU);
	r.menu (fm, M_ROWH, "Row Height..."); r.menu (fm, M_COLW, "Column Width..."); r.menu (fm, M_OPTW, "AutoFit Column Width");
	r.sep (fm); r.menu (fm, M_HIDER, "Hide Rows"); r.menu (fm, M_HIDEC, "Hide Columns"); r.menu (fm, M_SHOW, "Unhide Rows and Columns");
	r.sep (fm); r.menu (fm, M_RENSHEET, "Rename Sheet..."); r.menu (fm, M_DUPSHEET, "Duplicate Sheet"); r.menu (fm, M_SHLEFT, "Move Sheet Left"); r.menu (fm, M_SHRIGHT, "Move Sheet Right");
	r.sep (fm); r.menu (fm, M_FORMAT, "Format Cells...");
	r.group ("Editing", "glyph-tb-find");
	Item &as = r.small (M_SUM, "\xCE\xA3", "AutoSum", "The sum of the numbers above or at the left", F_SPLIT);
	r.menu (as, M_SUM, "Sum"); r.menu (as, M_FUNC, "More Functions...");
	Item &fl = r.small (M_FILLD, "glyph-tb-filldown", "Fill", "Copy into the cells next to it", F_MENU);
	r.menu (fl, M_FILLD, "Down"); r.menu (fl, M_FILLR, "Right");
	Item &cl = r.small (M_CLEARALL, "glyph-tb-eraser", "Clear", "Clear the contents, the formats or both", F_MENU);
	r.menu (cl, M_CLEARALL, "Clear All"); r.menu (cl, M_CLRFMT, "Clear Formats"); r.menu (cl, M_CLEAR, "Clear Contents");
	Item &so = r.large (M_SORT, "glyph-tb-sortaz", "Sort & Filter", "Sort or filter the data", F_MENU);
	r.menu (so, M_SORTA, "Sort A to Z"); r.menu (so, M_SORTD, "Sort Z to A"); r.menu (so, M_SORT, "Custom Sort..."); r.sep (so); r.menu (so, M_FILTER, "Filter");
	Item &fs = r.large (M_FIND, "glyph-tb-find", "Find & Select", "Find, replace, go to a cell", F_MENU);
	r.menu (fs, M_FIND, "Find..."); r.menu (fs, M_FIND, "Replace..."); r.menu (fs, M_GOTO, "Go To..."); r.sep (fs); r.menu (fs, M_SELALL, "Select All");

	// Insert
	r.tab ("Insert");
	r.group ("Charts", "glyph-tb-chart");
	r.large (M_CHART, "glyph-tb-chart", "Chart", "A chart of the selection: columns, bars, lines, pie...");
	r.group ("Cells", "glyph-tb-inscells");
	r.small (M_INSROW, "glyph-tb-inscells", "Rows Above", "Insert rows above");
	r.small (M_INSCOL, "glyph-tb-inscells", "Columns Before", "Insert columns before");
	r.small (M_INSSHEET, "glyph-tb-plus", "Sheet", "Insert a sheet");
	r.group ("Text", "glyph-tb-datetime");
	r.small (M_DATE, "glyph-tb-datetime", "Current Date", "Today's date into the cell");
	r.small (M_TIME, "glyph-tb-datetime", "Current Time", "The time now into the cell");
	r.group ("Symbols", "\xCE\xA3");
	r.large (M_FUNC, "\xC6\x92", "Function", "Insert a function from the list");

	// Page Layout
	r.tab ("Page Layout");
	r.group ("Page Setup", "glyph-tb-pagesize");
	r.large (M_PRINT, "glyph-tb-print", "Print", "Paper, orientation, margins, then print (Ctrl+P)");
	r.group ("Sheet Options", "glyph-tb-grid");
	r.small (M_GRIDL, "glyph-tb-grid", "Gridlines", "Show the gridlines of the sheet", F_TOGGLE);
	r.small (M_FORMULAS, "glyph-tb-braces", "Formulas", "Show the formulas in the cells", F_TOGGLE);

	// Formulas
	r.tab ("Formulas");
	r.group ("Function Library", "\xC6\x92");
	r.large (M_FUNC, "\xC6\x92", "Insert Function", "Insert a function from the list, with its arguments");
	Item &as2 = r.large (M_SUM, "\xCE\xA3", "AutoSum", "The sum of the numbers above or at the left", F_SPLIT);
	r.menu (as2, M_SUM, "Sum"); r.menu (as2, M_FUNC, "More Functions...");
	r.small (M_DATE, "glyph-tb-datetime", "Date", "Today's date into the cell");
	r.small (M_TIME, "glyph-tb-datetime", "Time", "The time now into the cell");
	r.group ("Defined Names", "glyph-tb-tag");
	r.large (M_NAMES, "glyph-tb-tag", "Name Manager", "Names of cells and ranges, to use in formulas");
	r.group ("Formula Auditing", "glyph-tb-braces");
	r.large (M_FORMULAS, "glyph-tb-braces", "Show Formulas", "The formulas in the cells, not their values", F_TOGGLE);
	r.group ("Calculation", "glyph-tb-calc");
	r.large (M_RECALC, "glyph-tb-calc", "Calculate Now", "Calculate the workbook again (F9)");

	// Data
	r.tab ("Data");
	r.group ("Sort & Filter", "glyph-tb-filter");
	r.small (M_SORTA, "glyph-tb-sortaz", "Sort A to Z", "Sort by the cursor's column, ascending");
	r.small (M_SORTD, "glyph-tb-sortza", "Sort Z to A", "Sort by the cursor's column, descending");
	r.large (M_SORT, "glyph-tb-sortaz", "Sort", "Sort by several columns...");
	r.large (M_FILTER, "glyph-tb-filter", "Filter", "Buttons on the table's headers to show some rows only", F_TOGGLE);
	r.group ("Data Tools", "glyph-tb-filldown");
	r.small (M_FILLD, "glyph-tb-filldown", "Fill Down", "Copy the first cell down (Ctrl+D)");
	r.small (M_FILLR, "glyph-tb-right", "Fill Right", "Copy the first cell right (Ctrl+R)");

	// View
	r.tab ("View");
	r.group ("Show", "glyph-tb-grid");
	r.small (M_GRIDL, "glyph-tb-grid", "Gridlines", "Show the gridlines of the sheet", F_TOGGLE);
	r.small (M_FORMULAS, "glyph-tb-braces", "Formulas", "Show the formulas in the cells", F_TOGGLE);
	r.group ("Zoom", "glyph-tb-zoom");
	Item &zm = r.large (M_ZOOMIN, "glyph-tb-zoom", "Zoom", "Zoom", F_MENU);
	for (int i = 0; i < NZOOMS; i++) { static char zn[NZOOMS][8]; snprintf (zn[i], sizeof zn[i], "%d %%", ZOOMS[i]); r.menu (zm, M_ZOOM0 + i, zn[i]); }
	r.large (M_ZOOM100, "100", "100 %", "Actual size (100 %)");
	r.small (M_ZOOMIN, "glyph-tb-plus", "Zoom In");
	r.small (M_ZOOMOUT, "glyph-tb-minus", "Zoom Out");
	r.group ("Window", "glyph-tb-freeze");
	r.large (M_FREEZE, "glyph-tb-freeze", "Freeze Panes", "Freeze the rows above and the columns left of the cursor", F_TOGGLE);
}

// The formula bar, under the ribbon.
static void bars_create (int w, int top)
{
	int H = ctl_h () + 6, c = ctl_h ();
	g_fbar = ui_toolbar (0, top, w, H);
	g_name = ui_textbox (6, top + 3, 100, c, 0);
	ui_w_set_parent (g_name, g_fbar);
	ui_w_tip (g_name, (long) "Name Box: the cell chosen; type a reference (B7, C2:F9, Sheet2!A1) and press Enter to go there");
	int fw = 4 * (c + 2) + 16;
	g_fbarb = ui_toolbar (108, top, fw, H);
	ui_w_set_parent (g_fbarb, g_fbar);
	tool_row (g_fbarb, TOOLSF, 4);
	g_fline = ui_textbox (108 + fw, top + 3, w - 114 - fw, c, 0);
	ui_w_set_parent (g_fline, g_fbar);
	ui_w_set_range (g_fline, 0, 32000, 0, 0);
}
static int fbar_h () { return ctl_h () + 6; }

static void bars_layout (int w, int h)
{
	g_rib.place (w, h);
	int top = g_rib.height (), H = fbar_h (), fw = 4 * (ctl_h () + 2) + 16;
	ui_w_move (g_fbar, 0, top, w, H);
	ui_w_move (g_name, 6, top + 3, 100, ctl_h ());
	ui_w_move (g_fbarb, 108, top, fw, H);
	ui_w_move (g_fline, 108 + fw, top + 3, w - 114 - fw, ctl_h ());
	ui_w_move (g_tabs, 0, h - TABS_H - STATUS_H, w, TABS_H);
	ui_w_move (g_status, 0, h - STATUS_H, w, STATUS_H);
}

// ---- the formula bar's text --------------------------------------------------------------------------------
static char g_flShown[4096 * 2]; static bool g_flValid;
static bool fline_focused () { return ui_w_get_focus () == g_fline; }
// What the input line must show: the text being typed, else the cell's. (Not while it is the one typed in.)
static void fline_sync ()
{
	if (fline_focused ()) return;
	Sheet *s = S ();
	Buf t;
	if (g_ed.on) t.puts (g_ed.t.str ()); else cell_edit_text (g_b, s, s->cells.get (s->curR, s->curC), t);
	for (char *p = (char *) t.str (); *p; p++) if (*p == '\n') *p = ' ';
	if (g_flValid && !strncmp (t.str (), g_flShown, sizeof g_flShown - 1)) return;
	scpy (g_flShown, t.str (), sizeof g_flShown); g_flValid = true;
	ui_w_set_text (g_fline, (long) t.str ());
}
// The Name Box: the cell or range (a defined name for exactly this range: its name, as Excel does).
static void name_sync ()
{
	if (ui_w_get_focus () == g_name) return;
	Sheet *s = S ();
	Rect r = gv_sel ();
	char t[80];
	bool wc = g_wholeCols, wr = g_wholeRows;
	int mi = merge_at (s, r.r0, r.c0);
	if (g_ed.on) cell_name (g_ed.r, g_ed.c, t);
	else if (r.r0 == r.r1 && r.c0 == r.c1) cell_name (s->curR, s->curC, t);
	else if (mi >= 0 && s->merges[mi].r1 == r.r1 && s->merges[mi].c1 == r.c1) cell_name (r.r0, r.c0, t);
	else if (wc && !wr) { char a[8], c2[8]; col_name (r.c0, a); col_name (r.c1, c2); snprintf (t, sizeof t, "%s:%s", a, c2); }
	else if (wr && !wc) snprintf (t, sizeof t, "%d:%d", r.r0 + 1, r.r1 + 1);
	else if (wr && wc) scpy (t, "A1:XFD1048576", sizeof t);
	else { char a[20], c2[20]; cell_name (r.r0, r.c0, a); cell_name (r.r1, r.c1, c2); snprintf (t, sizeof t, "%s:%s", a, c2); }
	if (!g_ed.on)
		for (int i = 0; i < g_b.nnames; i++)
		{
			const DefName &d = g_b.names[i];
			if (!d.f || d.f->nd[d.f->root].k != N_TOK) continue;
			const Tok &k = d.f->tok[d.f->nd[d.f->root].tok];
			if ((k.t != TK_REF && k.t != TK_AREA) || (k.fl & TF_BAD) || (k.sheet ? k.sheet : d.scope) != s->id) continue;
			if (k.r0 == r.r0 && k.c0 == r.c0 && k.r1 == r.r1 && k.c1 == r.c1 && (!d.scope || d.scope == s->id)) { scpy (t, d.name, sizeof t); break; }
		}
	static char was[80];
	if (strcmp (t, was)) { scpy (was, t, sizeof was); ui_w_set_text (g_name, (long) t); }
}

// ---- the sheets' tabs ----------------------------------------------------------------------------------------
static void tabs_sync ()
{
	static char was[1024]; static int wasActive = -1;
	Buf k;
	for (int i = 0; i < g_b.ns; i++) { k.puts (g_b.sh[i]->name); k.put ('\n'); }
	if (strncmp (k.str (), was, sizeof was - 1))
	{
		scpy (was, k.str (), sizeof was);
		ui_list_clear (g_tabs);
		for (int i = 0; i < g_b.ns; i++) ui_tabstrip_add (g_tabs, (long) g_b.sh[i]->name, i);
		wasActive = -1;
	}
	if (wasActive != g_b.active) { wasActive = g_b.active; ui_w_set_value (g_tabs, g_b.active); ui_w_draw (g_tabs); }
}

// ---- the status bar ------------------------------------------------------------------------------------------
static char g_stL[64], g_stM[160]; static bool g_stForce;
static void (*g_stZoom) (int dir);				// -1, +1; 0: back to 100 %
static long st_paint (long v, long w, long h)
{
	cv_begin (v);
	int W = (int) w, Hh = (int) h, px = ui_px ();
	unsigned face = jet (J_FACE), ink = jet (J_TEXTE2), line = jet (J_LIGNE);
	cv_fill (0, 0, W, Hh, face);
	cv_fill (0, 0, W, 1, line);
	Font f = ui_font (px);
	int base = Hh / 2 + px * 37 / 100;
	text_at (f, 10, base, g_stL, ink, 0, Rect { 0, 0, Hh - 1, W / 3 });
	text_at (f, W - 110, base, g_stM, ink, 2, Rect { 0, W / 3, Hh - 1, W - 104 });
	char z[16]; snprintf (z, sizeof z, "%d%%", g_z);
	cv_fill (W - 102, 4, 1, Hh - 8, line);
	text_at (f, W - 88, base, "\xE2\x88\x92", ink, 1, Rect { 0, W - 100, Hh - 1, W - 76 });
	text_at (f, W - 50, base, z, ink, 1, Rect { 0, W - 76, Hh - 1, W - 24 });
	text_at (f, W - 13, base, "+", ink, 1, Rect { 0, W - 24, Hh - 1, W - 1 });
	cv_end ();
	return 0;
}
static long st_mouse (long v, long kind, long x, long y, long info)
{
	(void) v; (void) y; (void) info;
	if (kind != 1 || !g_stZoom) return 0;
	int mx = (int) x, W = (int) ui.w;
	if (mx >= W - 98 && mx < W - 76) g_stZoom (-1);
	else if (mx >= W - 24) g_stZoom (1);
	else if (mx >= W - 76) g_stZoom (0);
	return 0;
}
static void status_set (const char *l, const char *m)
{
	if (!strcmp (l, g_stL) && !strcmp (m, g_stM) && !g_stForce) return;
	g_stForce = false;
	scpy (g_stL, l, sizeof g_stL); scpy (g_stM, m, sizeof g_stM);
	ui_view_dirty (g_status);
}
static void bars_create2 (int w, int h)
{
	g_tabs = ui_tabstrip (0, h - TABS_H - STATUS_H, w, TABS_H, UTS_PLUS);
	g_status = ui_view (0, h - STATUS_H, w, STATUS_H, 0);
	ui_view_on (g_status, (long) st_paint, (long) st_mouse, 0, 0);
}

} // namespace ss

#endif
