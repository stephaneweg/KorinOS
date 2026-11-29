//
// templates.h -- Insert > Page templates (docs/DESIGN-CARNET.md screen h): a new page made from a template, Folio's
// (in categories) or the user's ("My templates": pages saved as templates, HOME:/documents/folio/.templates/*.xml). A
// section can have a default template: its new pages are made from it (Section::tpl, in section.xml).
//
// A template is a page's XML (store.h). Folio's are written in a small markup, a line a paragraph: the first line is
// the title; "## " a heading 2, "### " a heading 3, "- " a bullet, "1. " a numbered item, "[] " a to-do, "!! " important,
// "?? " a question, "** " to remember; "@x,y,w" begins a note container. A user's template keeps the text only (no
// image, file, table nor secured passage: those belong to their notebook).
//
#ifndef _folio_templates_h
#define _folio_templates_h

#include <algorithm>

namespace fo {

struct BuiltinTpl { const char *key, *cat, *name; int color, rules; const char *body; };
static const char *const TPL_CATS[] = { "Vierges", "R\xC3\xA9unions et projets", "Personnel", "Papier", "Mes mod\xC3\xA8les" };
enum { TPL_NCATS = 5, TPL_MINE = 4 };
static const BuiltinTpl BUILTIN_TPL[] = {
	{ "blank", "Vierges", "Page vierge", 0, 0, "" },
	{ "notes", "Vierges", "Notes simples", 0, 0, "\n@56,140,600\n## Notes\n" },
	{ "lecture", "Vierges", "Prise de notes de cours", 0, 1, "Cours : \n@56,140,600\n## Sujet\n\n## Notes\n- \n## Questions\n?? \n## \xC3\x80 retenir\n** " },
	{ "meeting", "R\xC3\xA9unions et projets", "Compte rendu de r\xC3\xA9union", 0, 0,
	  "R\xC3\xA9union : \n@56,140,600\n## Informations\nDate : \nLieu : \nParticipants : \n## Ordre du jour\n1. \n## Notes\n- \n## D\xC3\xA9" "cisions\n!! \n## Actions\n[] " },
	{ "project", "R\xC3\xA9unions et projets", "Suivi de projet", 0, 0,
	  "Projet : \n@56,140,600\n## Objectif\n\n## Jalons\n[] \n## Risques\n- \n## Prochaines \xC3\xA9tapes\n[] " },
	{ "tasks", "R\xC3\xA9unions et projets", "Liste de t\xC3\xA2" "ches", 0, 0,
	  "T\xC3\xA2" "ches\n@56,140,600\n## Aujourd'hui\n[] \n[] \n## Cette semaine\n[] \n## Plus tard\n[] " },
	{ "journal", "Personnel", "Journal", 3, 1,
	  "Journal\n@56,140,600\n## Ce qui s'est pass\xC3\xA9\n\n## Ce que j'ai appris\n- \n## Pour demain\n[] " },
	{ "shopping", "Personnel", "Liste de courses", 0, 0,
	  "Courses\n@56,140,600\n## Frais\n[] \n## \xC3\x89picerie\n[] \n## Maison\n[] " },
	{ "travel", "Personnel", "Pr\xC3\xA9paration de voyage", 1, 0,
	  "Voyage : \n@56,140,600\n## Destination\nDates : \nH\xC3\xA9" "bergement : \n## Documents\n[] Passeport ou carte d'identit\xC3\xA9\n[] Billets\n## Bagages\n[] " },
	{ "lined", "Papier", "Page lign\xC3\xA9" "e", 0, 1, "" },
	{ "grid5", "Papier", "Quadrill\xC3\xA9 5 mm", 0, 2, "" },
	{ "grid10", "Papier", "Quadrill\xC3\xA9 1 cm", 0, 3, "" },
	{ "blue", "Papier", "Papier bleu lign\xC3\xA9", 1, 1, "" },
	{ "yellow", "Papier", "Bloc jaune", 3, 1, "" },
	{ "sand", "Papier", "Papier sable", 6, 0, "" },
};
enum { NBUILTIN_TPL = (int) (sizeof BUILTIN_TPL / sizeof BUILTIN_TPL[0]) };

static std::string tpl_dir () { return folio_root () + "/.templates"; }

// The markup of a built-in template -> its page's XML.
static std::string tpl_xml (const BuiltinTpl &t)
{
	std::string o = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<Page";
	if (t.color) xattr (o, "color", t.color);
	if (t.rules) xattr (o, "rules", t.rules);
	o += ">\n";
	std::string body = t.body;
	size_t at = 0;
	bool inBox = false, first = true;
	while (at <= body.size ())
	{
		size_t nl = body.find ('\n', at);
		std::string ln = body.substr (at, nl == std::string::npos ? std::string::npos : nl - at);
		at = nl == std::string::npos ? body.size () + 1 : nl + 1;
		if (first)
		{
			first = false;
			std::string tt = ln.empty () ? "" : TR (ln.c_str ());
			o += " <Title><OE style=\"title\">";
			if (!tt.empty ()) { o += "<T>"; xesc (o, tt.c_str (), (int) tt.size ()); o += "</T>"; }
			o += "</OE></Title>\n";
			continue;
		}
		if (ln.size () > 1 && ln[0] == '@')
		{
			int x = 56, y = 140, w = 600;
			sscanf (ln.c_str () + 1, "%d,%d,%d", &x, &y, &w);
			if (inBox) o += " </Outline>\n";
			o += " <Outline"; xattr (o, "x", x); xattr (o, "y", y); xattr (o, "w", w); o += ">\n";
			inBox = true;
			continue;
		}
		if (!inBox) continue;
		std::string a;
		auto pre = [&] (const char *p) { size_t n = strlen (p); if (ln.compare (0, n, p) == 0) { ln = ln.substr (n); return true; } return false; };
		if (pre ("### ")) a = " style=\"h3\"";
		else if (pre ("## ")) a = " style=\"h2\"";
		else if (pre ("- ")) a = " list=\"bullet\" level=\"0\" left=\"720\" first=\"-360\"";
		else if (pre ("1. ")) a = " list=\"number\" level=\"0\" left=\"720\" first=\"-360\"";
		else if (pre ("[] ")) a = " tag=\"1\"";
		else if (pre ("!! ")) a = " tag=\"2\"";
		else if (pre ("?? ")) a = " tag=\"3\"";
		else if (pre ("** ")) a = " tag=\"4\"";
		o += "  <OE"; o += a;
		std::string tt = ln.empty () ? "" : TR (ln.c_str ());
		if (tt.empty ()) o += "/>\n";
		else { o += "><T>"; xesc (o, tt.c_str (), (int) tt.size ()); o += "</T></OE>\n"; }
	}
	if (inBox) o += " </Outline>\n";
	o += "</Page>\n";
	return o;
}

// A template: its key ("b:<key>", "u:<file>"), its name, its page (parsed: for its preview and to make a page).
struct Tpl { std::string key, name; Page *page; };
static std::string tpl_xml_of (const std::string &key)
{
	if (key.compare (0, 2, "b:") == 0)
	{
		for (int i = 0; i < NBUILTIN_TPL; i++) if (key.compare (2, std::string::npos, BUILTIN_TPL[i].key) == 0) return tpl_xml (BUILTIN_TPL[i]);
		return "";
	}
	if (key.compare (0, 2, "u:") == 0 && key.find ('/') == std::string::npos && key.find ("..") == std::string::npos)
	{
		int n = 0;
		char *b = read_all (tpl_dir () + "/" + key.substr (2), &n);
		if (!b) return "";
		std::string s (b, (size_t) n);
		delete[] b;
		return s;
	}
	return "";
}
static std::vector<Tpl> tpl_list (int cat)
{
	std::vector<Tpl> v;
	if (cat == TPL_MINE)
	{
		DIR *d = opendir (tpl_dir ().c_str ());
		std::vector<std::string> names;
		if (d) { for (dirent *e; (e = readdir (d)); ) { std::string n = e->d_name; if (n.size () > 4 && n.compare (n.size () - 4, 4, ".xml") == 0 && n[0] != '.') names.push_back (n); } closedir (d); }
		std::sort (names.begin (), names.end ());
		for (const std::string &n : names) v.push_back ({ "u:" + n, n.substr (0, n.size () - 4), 0 });
	}
	else for (int i = 0; i < NBUILTIN_TPL; i++) if (!strcmp (BUILTIN_TPL[i].cat, TPL_CATS[cat])) v.push_back ({ std::string ("b:") + BUILTIN_TPL[i].key, TR (BUILTIN_TPL[i].name), 0 });
	for (Tpl &t : v) { std::string x = tpl_xml_of (t.key); t.page = x.empty () ? 0 : page_parse (0, 0, "tpl", x.data (), (int) x.size ()); }
	return v;
}
static void tpl_free (std::vector<Tpl> &v) { for (Tpl &t : v) page_free (t.page); v.clear (); }

// A new page of section sec made from template key (its colour, rules: those given, -1 the template's). -> 0: no template.
static Page *tpl_make (Notebook *nb, int sec, const std::string &key, int color = -1, int rules = -1)
{
	std::string x = tpl_xml_of (key);
	if (x.empty ()) return 0;
	char id[12]; new_id (id);
	Page *p = page_parse (nb, sec, id, x.data (), (int) x.size ());
	if (!p) return 0;
	p->created = (long long) time (0);
	p->secrets.clear ();
	for (Box *b : p->boxes) new_id (b->id);
	if (color >= 0) p->color = wclamp (color, 0, 6);
	if (rules >= 0) p->rules = wclamp (rules, 0, 3);
	p->dirty = true;
	return p;
}

// The page shown, saved as the user's template "name" (its text only). -> false: not written.
static bool tpl_save (const Page &pg, const std::string &name)
{
	Page t;
	snprintf (t.id, sizeof t.id, "tpl");
	t.nb = pg.nb; t.sec = pg.sec; t.created = 0; t.dirty = false; t.changedAt = 0; t.color = pg.color; t.rules = pg.rules; t.readOnly = true;
	for (Box *b : pg.boxes) if (b->kind == BK_TEXT) t.boxes.push_back (b);	// (the boxes lent: not freed)
	std::string x = page_xml (t);
	t.boxes.clear ();
	make_dirs (tpl_dir ());
	return write_all (tpl_dir () + "/" + safe_name (name) + ".xml", x);
}

// ---- the dialog ------------------------------------------------------------------------------------------------------
enum { TPL_COLS = 3, TPL_TW = 204, TPL_TH = 190, TPL_GAP = 16 };
static struct
{
	long dlg, cats, grid, color, rules, isDefault, del, save;
	int cat, sel, cols, scroll;		// (scroll: the first row shown)
	std::vector<Tpl> tpls;
} TD;

// A template's preview: its page drawn small (a bar for a line of text), in the theme's colours.
static void tpl_preview (const Page *p, int x, int y, int w, int h, int color, int rules)
{
	unsigned paper = color > 0 && color < 7 ? PAGE_COLORS[color][dark () ? 1 : 0] : jet (J_SURFACE);
	ui_fill (x, y, w, h, paper);
	const float k = 0.3f;
	if (rules)
	{
		unsigned rc = dark () ? (rules == 1 ? 0x2E3440 : 0x262B34) : (rules == 1 ? 0xD5DCE7 : 0xE3E8EF);
		int step = (int) ((rules == 1 ? 22 : rules == 2 ? 19 : 38) * k + 0.5f), top = y + (int) (110 * k);
		if (step < 3) step = 3;
		for (int yy = top; yy < y + h; yy += step) ui_fill (x, yy, w, 1, rc);
		if (rules > 1) for (int xx = x; xx < x + w; xx += step) ui_fill (xx, top, 1, y + h - top, rc);
	}
	if (!p) return;
	ui_clip (x, y, w, h);
	ui_fill (x + (int) ((float) TITLE_X * k), y + (int) (88 * k), (int) ((float) TITLE_W * k), 1, jet (J_LIGNE_FORTE));
	for (const Box *b : p->boxes)
	{
		if (b->kind != BK_TEXT) continue;
		int by = b->title ? y + (int) ((float) TITLE_Y * k) + 4 : y + (int) (b->y * k), bx = x + (int) ((b->title ? (float) TITLE_X : (float) b->x) * k);
		for (int i = 0; i < b->doc.n; i++)
		{
			const Para *q = b->doc.p[i];
			int st = q->pf.style, px = STYLES[st < ST_COUNT ? st : 0].size * 2 / 3;
			int lh = wmax (4, (int) (px * 1.45f * k)), bh = wmax (2, (int) (px * 0.55f * k));
			int tw = q->len * px * 55 / 100;
			int lx = bx + (int) (((q->pf.list ? 720 : 0) / 15) * k);
			int tg = q->pf.tag & 0x7F;
			if (tg) { unsigned c = tg == TAG_TODO ? jet (J_TEXTE3) : doc_color (TAG_COLORS[tg < TAG_COUNT ? tg : 0]); ui_frame (bx - 9, by + 1, 6, 6, c); }
			if (q->pf.list) ui_fill (lx - 6, by + lh / 2 - 1, 2, 2, jet (J_TEXTE2));
			unsigned c = st == ST_H1 || st == ST_H2 || st == ST_H3 ? doc_color (0x1F5FC8) : st == ST_TITLE ? jet (J_TEXTE1) : jet (J_TEXTE3);
			int bw = wmin ((int) (tw * k), x + w - lx - 6);
			if (bw > 0) ui_rbox (lx, by + (lh - bh) / 2, bw, bh, 1, c, c);
			by += lh;
			if (by > y + h) break;
		}
	}
	ui_clip (0, 0, 0, 0);
}
static void td_paint (long, long w, long h)
{
	ui_fill (0, 0, w, h, jet (J_FACE));
	for (int i = 0; i < (int) TD.tpls.size (); i++)
	{
		int x = (i % TD.cols) * (TPL_TW + TPL_GAP), y = (i / TD.cols - TD.scroll) * (TPL_TH + TPL_GAP);
		if (y < 0 || y > h) continue;
		bool sel = i == TD.sel;
		int ph = TPL_TH - 30;
		if (sel) ui_rbox (x, y, TPL_TW, ph, 6, jet (J_ACCENT), jet (J_ACCENT));
		else ui_rbox (x, y, TPL_TW, ph, 6, jet (J_LIGNE), jet (J_LIGNE));
		const Tpl &t = TD.tpls[(size_t) i];
		int color = t.page ? t.page->color : 0, rules = t.page ? t.page->rules : 0;
		if (sel) { color = (int) ui_w_get_value (TD.color); rules = (int) ui_w_get_value (TD.rules); }
		tpl_preview (t.page, x + 2, y + 2, TPL_TW - 4, ph - 4, color, rules);
		ui_text_fit ((long) t.name.c_str (), x + 2, y + ph + 20, sel ? jet (J_ACCENT) : jet (J_TEXTE1), 13, sel ? (long) ui.font_b : (long) ui.font, TPL_TW - 4);
	}
	if (TD.tpls.empty ())
		ui_text_wrap ((long) TR ("Aucun mod\xC3\xA8le enregistr\xC3\xA9. Pour en faire un, ouvrez une page puis choisissez \xC2\xAB Enregistrer la page comme mod\xC3\xA8le\xE2\x80\xA6 \xC2\xBB."),
		              8, 28, (int) w - 16, jet (J_TEXTE2), (long) ui.font, 14, 0);
}
static void td_select (int i)
{
	TD.sel = wclamp (i, -1, (int) TD.tpls.size () - 1);
	if (TD.sel >= 0 && TD.tpls[(size_t) TD.sel].page)
	{
		ui_w_set_value (TD.color, TD.tpls[(size_t) TD.sel].page->color);
		ui_w_set_value (TD.rules, TD.tpls[(size_t) TD.sel].page->rules);
	}
	ui_w_show (TD.del, TD.cat == TPL_MINE);
	ui_w_enable (TD.del, TD.cat == TPL_MINE && TD.sel >= 0);
	ui_view_dirty (TD.grid);
}
static long td_mouse (long, long kind, long mx, long my, long info)
{
	if (kind != 1) return 0;
	int c = (int) mx / (TPL_TW + TPL_GAP), r = (int) my / (TPL_TH + TPL_GAP) + TD.scroll;
	int i = c < TD.cols && (int) mx % (TPL_TW + TPL_GAP) < TPL_TW ? r * TD.cols + c : -1;
	if (i >= (int) TD.tpls.size ()) i = -1;
	if (i >= 0 && i == TD.sel && (info & 255) >= 2) { ui_dialog_close (TD.dlg, 1); return 0; }
	if (i >= 0) td_select (i);
	return 0;
}
static long td_wheel (long, long n)
{
	int rows = ((int) TD.tpls.size () + TD.cols - 1) / TD.cols;
	TD.scroll = wclamp (TD.scroll - (int) n, 0, wmax (0, rows - 2));
	ui_view_dirty (TD.grid);
	return 0;
}
static void td_fill (int cat)
{
	TD.scroll = 0;
	tpl_free (TD.tpls);
	TD.cat = cat;
	TD.tpls = tpl_list (cat);
	td_select (TD.tpls.empty () ? -1 : 0);
}
static long td_fn (long d, long w, long code)
{
	if (w == TD.cats && code == UN_CHANGE) { int c = (int) ui_w_get_value (TD.cats); if (c >= 0 && c < TPL_NCATS && c != TD.cat) td_fill (c); }
	else if (w == TD.cats && code == UN_ACTIVATE) { }
	else if ((w == TD.color || w == TD.rules) && code == UN_CHANGE) ui_view_dirty (TD.grid);
	else if (w == TD.del && code == UN_ACTIVATE && TD.cat == TPL_MINE && TD.sel >= 0)
	{
		const Tpl &t = TD.tpls[(size_t) TD.sel];
		std::string q = fmt_s (TR ("Supprimer le mod\xC3\xA8le \xC2\xAB %s \xC2\xBB ?"), t.name.c_str ());
		if (ui_message ((long) TR ("Mod\xC3\xA8les de page"), (long) q.c_str (), UM_YESNO) == 1) { unlink ((tpl_dir () + "/" + t.key.substr (2)).c_str ()); td_fill (TPL_MINE); }
	}
	else if (w == TD.save && code == UN_ACTIVATE) ui_dialog_close (d, 3);
	ui_view_flush ();
	return 0;
}
// The dialog. -> 1: a page to make (key, colour, rules; isDefault: the section's default template from now on),
// 3: "Save the page as a template", 0: nothing.
static int tpl_dialog (const std::string &cur, std::string &key, int &color, int &rules, bool &isDefault, bool canSave)
{
	int W = wmin (960, (int) ui.w - 40), H = wmin (700, (int) ui.h - 60);
	long d = ui_dialog_begin (W, H, (long) TR ("Mod\xC3\xA8les de page"));
	TD.dlg = d;
	dlg_title (TR ("Mod\xC3\xA8les de page"));
	int top = 52, left = 264, gw = TPL_COLS * (TPL_TW + TPL_GAP);
	TD.cats = ui_list (20, top, 224, H - top - 150, UL_SIDEBAR | UL_NOSORT);
	for (int i = 0; i < TPL_NCATS; i++) ui_list_add (TD.cats, (long) TR (TPL_CATS[i]), i);
	TD.save = ui_pushbutton (20, H - 140, 224, 32, (long) TR ("Enregistrer comme mod\xC3\xA8le\xE2\x80\xA6"), 0);
	ui_w_tip (TD.save, (long) TR ("Enregistrer la page affich\xC3\xA9" "e comme mod\xC3\xA8le"));
	ui_w_enable (TD.save, canSave);
	TD.cols = wclamp ((W - left - 20 + TPL_GAP) / (TPL_TW + TPL_GAP), 1, (int) TPL_COLS);
	TD.grid = ui_view (left, top, wmin (gw, W - left - 20), H - top - 150, 0);
	ui_view_on (TD.grid, (long) td_paint, (long) td_mouse, 0, (long) td_wheel);
	int oy = H - 128;
	ui_label (left, oy, 160, 20, (long) TR ("Couleur de page"), ULB_DIM);
	TD.color = ui_dropdown (left, oy + 22, 180, 32, (long) TR ("Aucune|Bleu|Vert|Jaune|Rose|Gris|Sable"));
	ui_label (left + 200, oy, 160, 20, (long) TR ("Lignes de r\xC3\xA8gle"), ULB_DIM);
	TD.rules = ui_dropdown (left + 200, oy + 22, 200, 32, (long) TR ("Aucune|Lign\xC3\xA9" "es|Quadrill\xC3\xA9 5 mm|Quadrill\xC3\xA9 1 cm"));
	TD.isDefault = ui_checkbox (left, oy + 66, 420, 24, (long) TR ("Mod\xC3\xA8le par d\xC3\xA9" "faut de la section"), 1);
	TD.del = ui_pushbutton (left + 420, oy + 22, 140, 32, (long) TR ("Supprimer"), 0);
	long e = ui_dialog_button (d, 0, (long) TR ("Cr\xC3\xA9" "er la page"), 1, UB_DEFAULT, W - 20);
	ui_dialog_button (d, 1, (long) TR ("Annuler"), 0, 0, e);
	ui_dialog_cancel (d, 0);
	int cat = 0, sel = 0;										// (the section's default template shown first)
	if (!cur.empty ())
	{
		if (cur.compare (0, 2, "u:") == 0) cat = TPL_MINE;
		else for (int i = 0; i < NBUILTIN_TPL; i++) if (cur.compare (2, std::string::npos, BUILTIN_TPL[i].key) == 0) for (int c = 0; c < TPL_NCATS; c++) if (!strcmp (BUILTIN_TPL[i].cat, TPL_CATS[c])) cat = c;
	}
	TD.cat = -1;
	td_fill (cat);
	for (size_t i = 0; i < TD.tpls.size (); i++) if (TD.tpls[i].key == cur) sel = (int) i;
	td_select (TD.tpls.empty () ? -1 : sel);
	ui_w_set_value (TD.cats, cat);
	ui_w_set_value (TD.isDefault, !cur.empty () && TD.sel >= 0 && TD.tpls[(size_t) TD.sel].key == cur);
	long r = ui_dialog_run (d, (long) td_fn, 0);
	if (r == 1 && TD.sel >= 0) key = TD.tpls[(size_t) TD.sel].key;
	color = (int) ui_w_get_value (TD.color); rules = (int) ui_w_get_value (TD.rules);
	isDefault = ui_w_get_value (TD.isDefault) != 0;
	ui_dialog_end (d);
	tpl_free (TD.tpls);
	if (r == 1 && key.empty ()) return 0;
	return (int) r;
}

} // namespace fo

#endif
