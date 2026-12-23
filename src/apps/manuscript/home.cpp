//
// home.cpp -- mes romans (on retombe sur sa derniere phrase), et la verification d'un import
//
#include "ui.h"
#include <algorithm>
#include <dirent.h>
#include <stdlib.h>

// ---- ou l'on en etait : HOME:/documents/manuscript/.recent, un roman par ligne (dossier, scene, place, jour, mots du matin) ---------------
struct Seen { Str dir; int scene; size_t at; int day, base; };
static std::vector<Seen> seen ()
{
	std::vector<Seen> v;
	Str s;
	if (!read_file (HOMEDIR "/.recent", s)) return v;
	for (const Str &l : split (s, '\n'))
	{
		std::vector<Str> f = split (l, '\t');
		if (f.size () >= 5) v.push_back ({ f[0], atoi (f[1].c_str ()), (size_t) atol (f[2].c_str ()), atoi (f[3].c_str ()), atoi (f[4].c_str ()) });
	}
	return v;
}
void remember (const Str &dir, int scene, size_t at, int day, int base)
{
	std::vector<Seen> v = seen ();
	Str o = dir + fmt ("\t%d\t%d\t%d\t%d\n", scene, (int) at, day, base);
	int n = 1;
	for (const Seen &s : v) if (s.dir != dir && n++ < 20) o += s.dir + fmt ("\t%d\t%d\t%d\t%d\n", s.scene, (int) s.at, s.day, s.base);
	Str is;
	if (read_file (HOMEDIR "/.recent", is) && is == o) return;
	if (make_dirs (HOMEDIR)) write_file (HOMEDIR "/.recent", o);
}
void recall (const Str &dir, int *scene, size_t *at, int *day, int *base)
{
	for (const Seen &s : seen ()) if (s.dir == dir) { *scene = s.scene; *at = s.at; *day = s.day; *base = s.base; }
}

// ---- mes romans --------------------------------------------------------------------------------------------------------------------
struct Item { Str dir; Novel n; int scene; size_t at; };
static std::vector<Item> s_items;
static long s_home, s_import;
static Hots s_hots, s_iHots;
static int s_w = 10, s_h = 10;
void home_reload ()
{
	s_items.clear ();
	std::vector<Seen> v = seen ();
	DIR *d = opendir (HOMEDIR);
	if (d)
	{
		while (struct dirent *e = readdir (d))
		{
			Str p = Str (HOMEDIR "/") + e->d_name;
			bool in = e->d_name[0] == '.';
			for (const Seen &s : v) if (s.dir == p) in = true;
			if (!in) v.push_back ({ p, 0, 0, 0, 0 });
		}
		closedir (d);
	}
	for (const Seen &s : v)
	{
		Item i;
		if (s_items.size () >= 7 || load_novel (s.dir, i.n)) continue;
		i.dir = s.dir; i.scene = s.scene; i.at = s.at;
		s_items.push_back (i);
	}
}
static int button (Hots &H, int x, int y, const char *t, bool strong, std::function<void ()> run)	// -> son bord droit
{
	int w = (int) ui_text_width ((long) TR (t), 14, strong ? F_BOLD () : F_UI ()) + 34;
	bool hot = H.hover (x, y, w, 36);
	unsigned c = strong ? (hot ? jet (TJ_ACCENT_DARK) : jet (TJ_ACCENT)) : hot ? jet (TJ_HOVER) : jet (TJ_SURFACE);
	if (!strong) ui_rbox (x - 1, y - 1, w + 2, 38, 9, jet (TJ_LINE_STRONG), jet (TJ_LINE_STRONG));
	ui_rbox (x, y, w, 36, 8, c, c);
	ui_text ((long) TR (t), x + 17, y + 23, jet (strong ? TJ_ACCENT_INK : TJ_TEXT1), 14, strong ? F_BOLD () : F_UI (), 0);
	H.add (x, y, w, 36, run);
	return x + w;
}
static void home_paint (long, long w, long h)
{
	Hots &H = s_hots;
	H.v.clear ();
	ui_fill (0, 0, w, h, jet (TJ_FACE));
	int left = std::max (40, (int) w * 7 / 100), top = std::max (56, (int) h / 9);
	auto fresh = [] { command (1); }; auto file = [] { command (3); }; auto folder = [] { command (4); };
	if (s_items.empty ())
	{
		ui_text ((long) TR ("Votre roman commence ici."), left, top + 34, jet (TJ_TEXT1), 36, serif (), w - left * 2);
		int y = top + 60;
		y += (int) ui_text_wrap ((long) TR ("Partez d'une page blanche, ou importez ce que vous avez déjà : un fichier Markdown ou texte, ou un dossier avec un fichier par chapitre. Vos fichiers ne sont que lus."), left, y, std::min ((int) w - left * 2, 560), jet (TJ_TEXT2), F_UI (), 15, 0) + 24;
		int x = button (H, left, y, "Nouveau roman", true, fresh);
		x = button (H, x + 12, y, "Importer un fichier...", false, file);
		button (H, x + 12, y, "Importer un dossier...", false, folder);
		return;
	}
	const Item &i = s_items[0];
	bool two = w > 900;
	int lw = two ? (int) w * 45 / 100 : (int) w - left * 2, y = top;
	const Scene *s = scene_at (i.n, i.scene);
	int id = i.scene;
	if (!s) { std::vector<int> ids = scene_ids (i.n); id = ids.empty () ? 0 : ids[0]; s = scene_at (i.n, id); }
	ui_text ((long) TR ("Reprendre où vous étiez"), left, y, jet (TJ_TEXT2), 14, F_UI (), 0);
	ui_text_fit ((long) (i.n.title.empty () ? TR ("Sans titre") : i.n.title.c_str ()), left, y + 52, jet (TJ_TEXT1), 40, serif (), lw);
	y += 80;
	if (s)
	{
		Where p = find_scene (i.n, id);
		const Chapter &c = i.n.parts[p.part].chapters[p.chapter];
		Str l = fmt (TR ("Chapitre %d"), chapter_number (i.n, p.part, p.chapter)) + (c.title.empty () ? "" : ", " + c.title) + (s->title.empty () ? "" : ". " + s->title);
		ui_text_fit ((long) l.c_str (), left, y, jet (TJ_TEXT2), 14, F_UI (), lw);
		y += 28;
		// la fin de ce qui etait ecrit au curseur : deux paragraphes, coupes par le haut a une phrase
		size_t at = i.at && i.at <= s->text->size () ? i.at : s->text->size ();
		size_t end = s->text->find ('\n', at);
		Str t = s->text->substr (0, end == Str::npos ? s->text->size () : end), a, b;
		size_t k = t.rfind ('\n');
		b = k == Str::npos ? t : t.substr (k + 1);
		if (k != Str::npos) { a = t.substr (0, k); k = a.rfind ('\n'); if (k != Str::npos) a = a.substr (k + 1); }
		int room = std::max (90, (int) h - y - 200);
		for (Str *q : { &a, &b })
		{
			Str o;
			for (char ch : *q) if (ch != '*' && ch != '\\') o += ch;
			while ((int) ui_text_wrap ((long) o.c_str (), 0, 0, lw, 0, serif (), 19, 1) > room / 2)
			{
				size_t e = o.find (". ");
				if (e == Str::npos) { size_t cut = o.size () / 2; while (cut < o.size () && ((unsigned char) o[cut] & 0xC0) == 0x80) cut++; o = o.substr (cut); }
				else o = o.substr (e + 2);
			}
			if (!o.empty ()) y += (int) ui_text_wrap ((long) o.c_str (), left, y, lw, jet (q == &a ? TJ_TEXT2 : TJ_TEXT1), serif (), 19, 0) + 6;
		}
	}
	y += 20;
	button (H, left, y, "Reprendre l'écriture", true, [] { if (!s_items.empty ()) { Str d = s_items[0].dir; open_novel (d); } });
	button (H, left + (int) ui_text_width ((long) TR ("Reprendre l'écriture"), 14, F_BOLD ()) + 46, y, "Voir le plan", false, [] { if (!s_items.empty ()) { Str d = s_items[0].dir; if (open_novel (d)) show_cards (true); } });
	y += 62;
	draw_edge (i.n, id, left, y, lw, 15, 0);
	int written = 0, todo = 0;
	for (int k : scene_ids (i.n)) { if (scene_at (i.n, k)->state == ST_TODO) todo++; else written++; }
	int words = novel_words (i.n);
	Str l = fmt (TR (words > 250 ? "%s mots, environ %d pages" : "%s mots, environ %d page"), number (words).c_str (), pages_of (words)), r = fmt (TR ("Scènes écrites : %d, à écrire : %d"), written, todo);
	ui_text ((long) l.c_str (), left, y + 38, jet (TJ_TEXT2), 13, F_UI (), 0);
	ui_text ((long) r.c_str (), left + lw - ui_text_width ((long) r.c_str (), 13, F_UI ()), y + 38, jet (TJ_TEXT2), 13, F_UI (), 0);

	int x = two ? (int) w * 62 / 100 : left, rw = two ? (int) w - x - left : lw;
	y = two ? top + 14 : y + 70;
	if (s_items.size () > 1)
	{
		ui_text ((long) TR ("Mes autres romans"), x, y, jet (TJ_TEXT1), 14, F_BOLD (), 0);
		y += 14;
		for (size_t k = 1; k < s_items.size () && y < h - 150; k++)
		{
			const Item &o = s_items[k];
			ui_fill (x, y, rw, 1, jet (TJ_LINE));
			if (H.hover (x - 10, y + 6, rw + 20, 64)) ui_rbox (x - 10, y + 6, rw + 20, 64, 8, jet (TJ_HOVER), jet (TJ_HOVER));
			Str n = fmt (TR ("%s mots"), number (novel_words (o.n)).c_str ());
			int nw = (int) ui_text_width ((long) n.c_str (), 12, F_UI ());
			ui_text_fit ((long) (o.n.title.empty () ? TR ("Sans titre") : o.n.title.c_str ()), x, y + 32, jet (TJ_TEXT1), 20, serif (), rw - nw - 16);
			ui_text ((long) n.c_str (), x + rw - nw, y + 32, jet (TJ_TEXT2), 12, F_UI (), 0);
			draw_edge (o.n, 0, x, y + 48, rw, 8, 0);
			Str d = o.dir;
			H.add (x - 10, y + 6, rw + 20, 64, [d] { open_novel (d); });
			y += 76;
		}
		ui_fill (x, y, rw, 1, jet (TJ_LINE));
		y += 24;
	}
	button (H, x, y, "Nouveau roman", false, fresh);
	int e = button (H, x, y + 48, "Importer un fichier...", false, file);
	if (e + 200 < w) button (H, e + 12, y + 48, "Importer un dossier...", false, folder); else button (H, x, y + 96, "Importer un dossier...", false, folder);
}
static long home_mouse (long v, long k, long x, long y, long i) { return s_hots.mouse (v, k, x, y, i); }

// ---- l'import --------------------------------------------------------------------------------------------------------------------------
static Import s_im;
static Novel s_out;
static std::vector<std::pair<int, int> > s_rows;				// (fichier, ligne ; -1 : le nom du fichier)
static long w_title, w_rule[LK_COUNT];
static int s_first, s_planTop;
enum { LEFT = 250, RIGHT = 330, TOP = 46, FOOT = 60, ROW = 22 };
static const char *const KINDS[LK_COUNT] = { "", "", "Titres #", "Titres ##", "Titres ###", "Titres #### et plus", "Séparateurs", "Lignes « Chapitre... »", "Images", "Tableaux", "Balises HTML", "En-tête du fichier" };

static void rebuild () { s_out = build_import (s_im); redraw_all (); ui_view_dirty (s_import); }
void start_import (const std::vector<Str> &paths, const Str &folder)
{
	Import im;
	const char *e = read_import (paths, folder, im);
	if (e) { ui_message ((long) TR ("Importer un roman"), (long) TR (e), UM_OK); return; }
	close_novel ();
	s_im = im;
	s_rows.clear ();
	for (size_t f = 0; f < im.files.size (); f++) { s_rows.push_back ({ (int) f, -1 }); for (size_t l = 0; l < im.files[f].lines.size (); l++) s_rows.push_back ({ (int) f, (int) l }); }
	s_first = s_planTop = 0;
	ui_w_set_text (w_title, (long) im.title.c_str ());
	for (int k = 0; k < LK_COUNT; k++) if (w_rule[k]) ui_w_set_value (w_rule[k], im.rule[k]);
	go_screen (SC_IMPORT);
	rebuild ();
}
static int shown_rows () { return (s_h - TOP - FOOT - 16) / ROW; }
static void import_paint (long, long w, long h)
{
	Hots &H = s_iHots;
	H.v.clear ();
	ui_fill (0, 0, w, h, jet (TJ_FACE));
	ui_text ((long) TR ("Vérifier l'import"), 20, 29, jet (TJ_TEXT1), 16, F_BOLD (), 0);
	ui_fill (0, TOP - 1, w, 1, jet (TJ_LINE));
	// a gauche, le plan qui en sort
	int bottom = (int) h - FOOT;
	ui_fill (0, TOP, LEFT, bottom - TOP, jet (TJ_SUNKEN));
	ui_clip (0, TOP, LEFT, bottom - TOP);
	int y = TOP + 8 - s_planTop, k = 0;
	bool parts = s_out.parts.size () > 1 || (s_out.parts.size () && !s_out.parts[0].title.empty ());
	for (const Part &p : s_out.parts)
	{
		if (parts) { ui_text_fit ((long) (p.title.empty () ? TR ("Sans titre") : p.title.c_str ()), 16, y + 22, jet (TJ_TEXT1), 15, serif (PS_BOLD), LEFT - 24); y += 32; }
		for (const Chapter &c : p.chapters)
		{
			Str n = std::to_string (++k), s = fmt (TR (c.scenes.size () > 1 ? "%d scènes" : "%d scène"), (int) c.scenes.size ());
			int sw = (int) ui_text_width ((long) s.c_str (), 12, F_UI ());
			ui_text ((long) n.c_str (), 32 - ui_text_width ((long) n.c_str (), 13, F_UI ()), y + 18, jet (TJ_TEXT2), 13, F_UI (), 0);
			ui_text_fit ((long) (c.title.empty () ? TR ("Sans titre") : c.title.c_str ()), 40, y + 18, jet (c.title.empty () ? TJ_TEXT3 : TJ_TEXT1), 13, F_UI (), LEFT - 40 - sw - 20);
			ui_text ((long) s.c_str (), LEFT - 12 - sw, y + 18, jet (TJ_TEXT2), 12, F_UI (), 0);
			y += 26;
		}
	}
	// au milieu, les fichiers et ce que devient chaque ligne
	int x = LEFT, cw = (int) w - LEFT - RIGHT, n = shown_rows ();
	ui_clip (x, TOP, cw, bottom - TOP);
	ui_fill (x, TOP, cw, bottom - TOP, jet (TJ_SURFACE));
	s_first = std::max (0, std::min (s_first, (int) s_rows.size () - n));
	for (int i = 0; i < n && s_first + i < (int) s_rows.size (); i++)
	{
		auto [f, l] = s_rows[s_first + i];
		int ry = TOP + 8 + i * ROW;
		if (l < 0) { ui_text_fit ((long) s_im.files[f].name.c_str (), x + 16, ry + 16, jet (TJ_TEXT1), 13, F_BOLD (), cw - 32); continue; }
		const Line &ln = s_im.files[f].lines[l];
		Str role = line_role_word (s_im, ln), num = std::to_string (l + 1), t = ln.text.substr (0, 400);
		while (!t.empty () && t.size () == 400 && ((unsigned char) t.back () & 0x80)) t.pop_back ();
		int ru = s_im.rule[ln.kind];
		bool cut = ln.kind != LK_BLANK && ru != RO_TEXT, soft = ru == RO_SKIP || ru == RO_NOTE;
		if (cut) ui_fill (x + 6, ry, cw - 12, ROW, ui_mix (jet (TJ_SURFACE), jet (soft ? TJ_WARNING : TJ_ACCENT), 36));
		ui_text ((long) num.c_str (), x + 46 - ui_text_width ((long) num.c_str (), 12, F_UI ()), ry + 15, jet (TJ_TEXT3), 12, F_UI (), 0);
		if (!role.empty ()) ui_text_fit ((long) TR (role.c_str ()), x + 56, ry + 15, soft ? jet (TJ_TEXT2) : accent (), 12, F_UI (), 64);
		ui_text_fit ((long) t.c_str (), x + 124, ry + 15, jet (cut ? TJ_TEXT1 : TJ_TEXT2), 13, cut ? F_BOLD () : F_UI (), cw - 136);
	}
	ui_clip (0, 0, 0, 0);
	ui_fill (x, TOP, 1, bottom - TOP, jet (TJ_LINE));
	// a droite, les regles : une par genre de ligne
	x = (int) w - RIGHT;
	ui_fill (x, TOP, 1, bottom - TOP, jet (TJ_LINE));
	ui_text ((long) TR ("Titre du roman"), x + 16, TOP + 24, jet (TJ_TEXT2), 12, F_UI (), 0);
	y = TOP + 82;
	bool any = false;
	for (int i = LK_H1; i < LK_COUNT; i++)
	{
		if (!s_im.count[i]) continue;
		any = true;
		ui_text_fit ((long) TR (KINDS[i]), x + 16, y + 20, jet (TJ_TEXT1), 13, F_UI (), 130);
		Str c = std::to_string (s_im.count[i]);
		ui_text ((long) c.c_str (), x + 176 - ui_text_width ((long) c.c_str (), 12, F_UI ()), y + 20, jet (TJ_TEXT2), 12, F_UI (), 0);
		y += 38;
	}
	y += 8;
	Str info = any ? TR ("Changez ce que devient un genre de ligne : la règle vaut pour tous les fichiers, et le plan suit aussitôt.") : TR ("Aucun titre ni séparateur reconnu : chaque fichier devient un chapitre d'une seule scène.");
	if (s_im.links) info += Str ("\n\n") + fmt (TR ("Liens : %d. Leur texte reste, les adresses vont dans les notes des scènes."), s_im.links);
	if (s_im.count[LK_IMAGE]) info += Str ("\n\n") + TR ("Un roman n'a pas d'images : leur nom est gardé dans les notes.");
	ui_text_wrap ((long) info.c_str (), x + 16, y, RIGHT - 32, jet (TJ_TEXT2), F_UI (), 13, 0);
	// en bas
	ui_fill (0, bottom, w, 1, jet (TJ_LINE));
	Str sum = fmt (TR ("Chapitres : %d, scènes : %d, mots : %s. Vos fichiers ne sont que lus."), chapter_count (s_out), (int) scene_ids (s_out).size (), number (novel_words (s_out)).c_str ());
	ui_text ((long) sum.c_str (), 20, bottom + 35, jet (TJ_TEXT1), 13, F_UI (), 0);
	int b1 = (int) ui_text_width ((long) TR ("Importer le roman"), 14, F_BOLD ()) + 34, b2 = (int) ui_text_width ((long) TR ("Annuler"), 14, F_UI ()) + 34;
	button (H, (int) w - 20 - b1, bottom + 12, "Importer le roman", true, []
	{
		Str t = trim ((const char *) ui_w_get_text (w_title));
		s_out.title = t.empty () ? Str (TR ("Sans titre")) : t;
		Novel n = s_out;
		create_novel (n);
	});
	button (H, (int) w - 20 - b1 - 12 - b2, bottom + 12, "Annuler", false, [] { go_screen (SC_HOME); });
}
static long import_mouse (long v, long k, long x, long y, long i) { return s_iHots.mouse (v, k, x, y, i); }
static long import_wheel (long, long n)
{
	if (s_iHots.mx >= 0 && s_iHots.mx < LEFT) s_planTop = std::max (0, s_planTop - (int) n * 52);
	else s_first -= (int) n * 3;
	ui_view_dirty (s_import);
	return 0;
}
bool home_event (long w, long code)
{
	if (code != UN_CHANGE) return false;
	for (int k = LK_H1; k < LK_COUNT; k++) if (w == w_rule[k]) { s_im.rule[k] = (int) ui_w_get_value (w); rebuild (); return true; }
	return false;
}

// ----------------------------------------------------------------------------------------------------------------------------------------------
void home_init ()
{
	s_home = ui_view (0, 0, 10, 10, 0);
	ui_view_on (s_home, (long) home_paint, (long) home_mouse, 0, 0);
	s_import = ui_view (0, 0, 10, 10, 0);
	ui_view_on (s_import, (long) import_paint, (long) import_mouse, 0, (long) import_wheel);
	w_title = ui_textbox (0, 0, 10, 30, 0);
	ui_w_set_parent (w_title, s_import);
	for (int k = LK_H1; k < LK_COUNT; k++)
	{
		w_rule[k] = ui_dropdown (0, 0, 10, 30, (long) TR ("Texte|Titre|Partie|Chapitre|Scène|Laisser|Note"));	// (l'ordre de Role)
		ui_w_set_parent (w_rule[k], s_import);
	}
}
void home_show (bool on) { ui_w_show (s_home, on); }
void import_show (bool on)
{
	ui_w_show (s_import, on);
	ui_w_show (w_title, on);
	for (int k = LK_H1; k < LK_COUNT; k++) ui_w_show (w_rule[k], on && s_im.count[k] > 0);
}
void home_place (int x, int y, int w, int h)
{
	s_w = w; s_h = h;
	if (g.screen == SC_HOME) { view_place (s_home, x, y, w, h); return; }
	view_place (s_import, x, y, w, h);
	int rx = w - RIGHT, ry = TOP + 82;
	ui_w_move (w_title, rx + 16, TOP + 32, RIGHT - 32, 30);
	for (int k = LK_H1; k < LK_COUNT; k++) if (s_im.count[k]) { ui_w_move (w_rule[k], rx + 186, ry, RIGHT - 186 - 16, 30); ry += 38; }
}
