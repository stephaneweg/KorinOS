//
// cards.cpp -- le plan en fiches : une rangee par chapitre, une fiche par scene, dans l'ordre de lecture ; on les deplace a la souris
//
#include "ui.h"
#include <algorithm>
#include <stdlib.h>

long g_cardsView;
enum { BAR = 48, PAD = 20, LABEL = 172, GAP = 14, PLUS = 40 };
struct Cell { int id, k, index, x, y; };				// en coordonnees du contenu (sous la barre, avant defilement)
struct Band { int k, part, chapter, y, h, head, cells, first, book; };	// k : numero de lecture (0 : une partie sans chapitre) ; head, book : haut du titre de partie, de tome, -1
static std::vector<Cell> s_cells;
static std::vector<Band> s_rows;
static Hots s_hots;
static int s_x, s_y, s_w = 10, s_h = 10, s_scroll, s_all, s_cw = 248, s_ch = 132, s_state = -1;
static bool s_small;
static Str s_who;							// le personnage montre (vide : tous)
static struct { int kind = 0, id = 0, x = 0, y = 0, gx = 0, gy = 0, mx = 0, my = 0; } s_drag;	// kind 1 : appuye sur une fiche, 2 : un chapitre, +2 : on la deplace

static bool moving () { return s_drag.kind > 2; }
bool cards_moving () { return moving (); }
void cards_dirty () { ui_view_dirty (g_cardsView); }
static bool filtered () { return s_state >= 0 || !s_who.empty (); }
static bool shown (const Scene &s)
{
	if (s_state >= 0 && s.state != s_state) return false;
	if (s_who.empty ()) return true;
	for (const Str &p : s.people) if (fold (trim (p)) == fold (s_who)) return true;
	return false;
}
static void arrange ()
{
	s_cells.clear ();
	s_rows.clear ();
	int left = PAD + LABEL, room = s_w - left - PLUS - 12, least = s_small ? 170 : 220;
	int cols = std::max (1, (room + GAP) / (least + GAP));
	s_cw = std::min ((room + GAP) / cols - GAP, s_small ? 220 : 280);
	s_ch = s_small ? 64 : 132;
	int y = 6, k = 0, book = -1;
	for (size_t p = 0; p < g.novel.parts.size (); p++)
	{
		int head = -1, y0 = y;
		if (g.novel.parts[p].opens) book = 0;			// (son titre : au-dessus de sa premiere rangee montree)
		if (book == 0) { book = y; y += 50; }
		if (part_shown (g.novel, (int) p)) { head = y; y += 42; }
		size_t made = s_rows.size ();
		for (size_t c = 0; c < g.novel.parts[p].chapters.size (); c++)
		{
			const Chapter &ch = g.novel.parts[p].chapters[c];
			int n = 0;
			k++;
			Band r = { k, (int) p, (int) c, y, 0, head, 0, (int) s_cells.size (), book };
			for (size_t i = 0; i < ch.scenes.size (); i++)
			{
				if (!shown (ch.scenes[i])) continue;
				s_cells.push_back ({ ch.scenes[i].id, k, (int) i, left + n % cols * (s_cw + GAP), y + n / cols * (s_ch + GAP) });
				n++;
			}
			if (!n && filtered ()) continue;
			r.cells = n;
			r.h = std::max (std::max (1, (n + cols - 1) / cols) * (s_ch + GAP), 92);
			s_rows.push_back (r);
			y += r.h + 4;
			head = book = -1;
		}
		if (s_rows.size () > made) continue;
		if (filtered ()) { y = y0; if (book > 0) book = 0; }		// (rien a montrer dans cette partie)
		else { s_rows.push_back ({ 0, (int) p, 0, y, 40, head, 0, (int) s_cells.size (), book }); y += 44; book = -1; }
	}
	s_all = y + 24;
	s_scroll = std::max (0, std::min (s_scroll, s_all - (s_h - BAR)));
}

// ---- ou ira ce que l'on tient -------------------------------------------------------------------------------------------------------
struct Drop { bool ok = false, same = false; int k = 0, at = 0, part = 0, x = 0, y = 0, shown = 0; };	// at : une fois la scene (le chapitre) retiree
static Drop drop_scene ()
{
	Drop d;
	int mx = s_drag.mx, my = s_drag.my - BAR + s_scroll, best = 1 << 30;
	const Band *row = 0;
	for (const Band &r : s_rows)
	{
		if (!r.k) continue;
		int far = my < r.y ? r.y - my : my > r.y + r.h ? my - r.y - r.h : 0;
		if (far < best) { best = far; row = &r; }
	}
	Where w = find_scene (g.novel, s_drag.id);
	if (!row || !w.ok ()) return d;
	d.ok = true;
	d.k = row->k;
	d.shown = chapter_shown (g.novel, row->part, row->chapter);
	d.x = PAD + LABEL - 9; d.y = row->y;
	if (row->cells)
	{
		const Cell *v = &s_cells[row->first];
		int line = std::max (0, std::min ((my - row->y) / (s_ch + GAP), (v[row->cells - 1].y - row->y) / (s_ch + GAP))), i = 0;
		while (i < row->cells && v[i].y < row->y + line * (s_ch + GAP)) i++;
		while (i < row->cells && v[i].y == row->y + line * (s_ch + GAP) && mx > v[i].x + s_cw / 2) i++;
		bool after = i == row->cells || v[i].y != row->y + line * (s_ch + GAP);
		const Cell &c = v[after ? i - 1 : i];
		d.at = c.index + (after ? 1 : 0);
		d.x = after ? c.x + s_cw + 5 : c.x - 9;
		d.y = c.y;
	}
	if (chapter_number (g.novel, w.part, w.chapter) == d.k)
	{
		if (d.at > w.scene) d.at--;
		d.same = d.at == w.scene;
	}
	return d;
}
static Drop drop_chapter ()
{
	Drop d;
	Where w;
	if (!chapter_at (g.novel, s_drag.id, &w) || s_rows.empty ()) return d;
	int my = s_drag.my - BAR + s_scroll;
	d.ok = true;
	const Band *t = 0, *prev = 0;
	for (const Band &r : s_rows)
	{
		if (my < r.y + r.h / 2 || !r.k) { t = &r; break; }
		prev = &r;
	}
	int top = !t ? -1 : t->book >= 0 ? t->book : t->head;
	if (t && t->k && top >= 0 && prev && my < top + 20) t = 0;	// (au-dessus du titre d'une partie, d'un tome : a la fin de la precedente)
	if (t) { d.part = t->part; d.at = t->chapter; d.y = t->y - 6; }
	else { d.part = prev->part; d.at = prev->chapter + 1; d.y = prev->y + prev->h - 4; }
	if (d.part == w.part)
	{
		if (d.at > w.chapter) d.at--;
		d.same = d.at == w.chapter;
	}
	int n = 0;
	for (int p = book_first (g.novel, d.part); p < d.part; p++) n += (int) g.novel.parts[p].chapters.size () - (p == w.part);
	d.k = n + d.at + 1;
	return d;
}
static void let_go ()
{
	int kind = s_drag.kind;
	Drop d;
	if (kind == 3) d = drop_scene ();
	if (kind == 4) d = drop_chapter ();
	s_drag.kind = 0;
	cards_dirty ();
	if (!d.ok || d.same) return;
	mark ();
	if (kind == 3) move_scene (g.novel, s_drag.id, d.k, d.at);
	else move_chapter (g.novel, s_drag.id, d.part, d.at);
	touch ();
	later ([] { cards_reveal (); });
}

// ---- dessin -----------------------------------------------------------------------------------------------------------------------------
static void boxed (int x, int y, int w, int h, int r, unsigned bg, unsigned edge)	// un fond et son bord
{
	ui_rbox (x, y, w, h, r, edge, edge);
	ui_rbox (x + 1, y + 1, w - 2, h - 2, r - 1, bg, bg);
}
static void dashes (int x, int y, int w, int h, unsigned c)
{
	for (int i = 0; i < w; i += 8) { int n = std::min (5, w - i); ui_fill (x + i, y, n, 1, c); ui_fill (x + i, y + h - 1, n, 1, c); }
	for (int i = 0; i < h; i += 8) { int n = std::min (5, h - i); ui_fill (x, y + i, 1, n, c); ui_fill (x + w - 1, y + i, 1, n, c); }
}
static void lines_of (const Str &t, int x, int y, int w, int most, int step, unsigned c, long font)	// quelques lignes, la derniere coupee par « … »
{
	Str line;
	size_t at = 0;
	for (int n = 1; at < t.size () && n <= most; n++)
	{
		if (n == most) { ui_text_fit ((long) t.c_str () + (long) at, x, y, c, 13, font, w); return; }
		size_t end = at, i = at;
		while (i < t.size ())
		{
			size_t e = t.find (' ', i);
			if (e == Str::npos) e = t.size ();
			line = t.substr (at, e - at);
			if (end > at && ui_text_width ((long) line.c_str (), 13, font) > w) break;
			end = e;
			i = e + 1;
		}
		ui_text_fit ((long) t.substr (at, end - at).c_str (), x, y, c, 13, font, w);
		at = end + 1;
		y += step;
	}
}
static Str opening (const Scene &s)					// ses premiers mots, sans les marques
{
	Str o;
	for (size_t i = 0; i < s.text->size () && o.size () < 260; i++) { char c = (*s.text)[i]; if (c != '*') o += c == '\n' ? ' ' : c; }
	while (!o.empty () && s.text->size () > 260 && ((unsigned char) o.back () & 0x80)) o.pop_back ();
	return trim (o);
}
static void card (const Scene &s, int x, int y, bool cur, bool hot, bool held)
{
	bool todo = s.state == ST_TODO && s.text->empty ();
	unsigned bg = jet (todo && !held ? TJ_SUNKEN : TJ_SURFACE);
	if (cur || held) boxed (x, y, s_cw, s_ch, 4, bg, jet (TJ_ACCENT));
	else if (todo) { ui_fill (x, y, s_cw, s_ch, hot ? jet (TJ_HOVER) : bg); dashes (x, y, s_cw, s_ch, jet (TJ_LINE_STRONG)); }
	else boxed (x, y, s_cw, s_ch, 4, bg, hot ? jet (TJ_TEXT3) : jet (TJ_LINE_STRONG));
	if (cur) ui_fill (x + 1, y + 1, s_cw - 2, 3, jet (TJ_ACCENT));
	int tw = s_cw - 24;
	ui_text_fit ((long) (s.title.empty () ? TR ("Scène sans titre") : s.title.c_str ()), x + 12, y + 25, jet (s.title.empty () ? TJ_TEXT2 : TJ_TEXT1), 15, serif (s.title.empty () ? 0 : PS_BOLD), tw);
	if (!s_small)
	{
		Str sum = s.summary;
		for (char &c : sum) if (c == '\n') c = ' ';
		if (!sum.empty ()) lines_of (sum, x + 12, y + 46, tw, 3, 18, jet (TJ_TEXT2), F_UI ());
		else if (!s.text->empty ()) lines_of (opening (s), x + 12, y + 46, tw, 3, 18, jet (TJ_TEXT2), serif (PS_ITALIC));
		else ui_text ((long) TR ("Sans résumé."), x + 12, y + 46, jet (TJ_TEXT3), 13, F_UI (), 0);
	}
	Str n = scene_words (s) ? number (scene_words (s)) : Str (TR ("à écrire"));
	int nw = (int) ui_text_width ((long) n.c_str (), 12, F_UI ()), by = y + s_ch - 12;
	state_dot (x + 17, by - 4, s.state, jet (TJ_TEXT2), bg);
	ui_text ((long) n.c_str (), x + s_cw - 12 - nw, by, jet (TJ_TEXT2), 12, F_UI (), 0);
	Str place = s.place;
	if (s_small && place.empty ()) for (const Str &p : s.people) place += (place.empty () ? "" : ", ") + p;
	ui_text_fit ((long) place.c_str (), x + 28, by, jet (TJ_TEXT2), 12, F_UI (), s_cw - 28 - 12 - nw - 10);
}
static int choice (int x, const char *label, std::function<void ()> run)		// une liste dessinee -> sa largeur
{
	int w = std::min ((int) ui_text_width ((long) label, 13, F_UI ()) + 40, 200);
	boxed (x, 9, w, 30, 7, s_hots.hover (x, 9, w, 30) ? jet (TJ_HOVER) : jet (TJ_SURFACE), jet (TJ_LINE_STRONG));
	ui_text_fit ((long) label, x + 12, 29, jet (TJ_TEXT1), 13, F_UI (), w - 36);
	int cx = x + w - 16;
	ui_vp_line ((cx - 4) * 16, 22 * 16, cx * 16, 26 * 16, 22, jet (TJ_TEXT2));
	ui_vp_line (cx * 16, 26 * 16, (cx + 4) * 16, 22 * 16, 22, jet (TJ_TEXT2));
	s_hots.add (x, 9, w, 30, run);
	return w;
}
static void tip (const Str &t)
{
	int w = (int) ui_text_width ((long) t.c_str (), 13, F_UI ()) + 24, x = std::max (4, std::min (s_drag.mx + 16, s_w - w - 6)), y = std::max ((int) BAR, std::min (s_drag.my + 22, s_h - 36));
	boxed (x, y, w, 30, 7, jet (TJ_SURFACE), jet (TJ_LINE_STRONG));
	ui_text ((long) t.c_str (), x + 12, y + 20, jet (TJ_TEXT1), 13, F_UI (), 0);
}
static void choose_state (int x)
{
	int r = popup (g_cardsView, s_x + x, s_y + 40, { "Toutes les scènes", "-", "Scènes à écrire", "Brouillons", "Scènes relues" });
	if (r >= 0) { s_state = r - 2 < 0 ? -1 : r - 2; s_scroll = 0; }
}
static void choose_who (int x)
{
	std::vector<Str> v = { "Tous les personnages", "-" };
	auto put = [&] (const Str &n) { if (n.empty () || v.size () > 24) return; for (size_t i = 2; i < v.size (); i++) if (fold (v[i]) == fold (n)) return; v.push_back (n); };
	for (const Sheet &p : g.novel.people) put (trim (p.name));
	for (int id : scene_ids (g.novel)) for (const Str &p : scene_at (g.novel, id)->people) put (trim (p));
	if (v.size () == 2) v.pop_back ();
	int r = popup (g_cardsView, s_x + x, s_y + 40, v);
	if (r >= 0) { s_who = r < 2 ? Str () : v[r]; s_scroll = 0; }
}
static void cards_paint (long, long w, long h)
{
	Hots &H = s_hots;
	H.v.clear ();
	arrange ();
	ui_fill (0, 0, w, h, jet (TJ_SUNKEN));
	ui_clip (0, BAR, w, h - BAR);
	int o = BAR - s_scroll;
	bool hold = moving ();
	auto over = [&] (int x, int y, int ww, int hh) { return !hold && s_hots.my >= BAR && H.hover (x, y, ww, hh); };
	auto hot = [&] (int x, int y, int ww, int hh, std::function<void ()> run) { int t = std::max (y, (int) BAR); if (y + hh > t) H.add (x, t, ww, y + hh - t, run); };
	for (const Band &r : s_rows)
	{
		if (r.head >= 0 && r.head + o + 42 > BAR && r.head + o < h)
		{
			const Str &t = g.novel.parts[r.part].title;
			const char *s = t.empty () ? TR ("Sans titre") : t.c_str ();
			int y = r.head + o, tw = std::min ((int) ui_text_width ((long) s, 19, serif ()), (int) w - 80), p = r.part;
			ui_text_fit ((long) s, PAD, y + 27, jet (TJ_TEXT1), 19, serif (), tw + 2);
			ui_fill (PAD + tw + 14, y + 21, std::max (0, (int) w - PAD * 2 - tw - 14), 1, jet (TJ_LINE_STRONG));
			hot (PAD, y + 6, tw, 30, [p, y] { part_menu (p, s_x + PAD, s_y + y + 38); });
		}
		if (r.book >= 0 && r.book + o + 50 > BAR && r.book + o < h)
		{
			Str t = book_label (g.novel, r.part);
			int y = r.book + o, tw = std::min ((int) ui_text_width ((long) t.c_str (), 26, serif ()), (int) w - 60), p = book_first (g.novel, r.part);
			if (over (PAD - 8, y + 8, tw + 16, 38)) ui_rbox (PAD - 8, y + 8, tw + 16, 38, 7, jet (TJ_HOVER), jet (TJ_HOVER));
			ui_text_fit ((long) t.c_str (), PAD, y + 36, jet (TJ_TEXT1), 26, serif (), tw + 2);
			hot (PAD - 8, y + 8, tw + 16, 38, [p, y] { book_menu (p, s_x + PAD, s_y + y + 48); });
		}
		int y = r.y + o;
		if (y + r.h < BAR || y > h || !r.k) continue;
		const Chapter &ch = g.novel.parts[r.part].chapters[r.chapter];
		if (over (8, y, LABEL + 2, 84)) ui_rbox (8, y, LABEL + 2, 84, 7, jet (TJ_HOVER), jet (TJ_HOVER));
		int words = 0;
		for (const Scene &s : ch.scenes) words += scene_words (s);
		ui_text ((long) std::to_string (chapter_shown (g.novel, r.part, r.chapter)).c_str (), PAD, y + 28, jet (TJ_TEXT1), 26, serif (), 0);
		ui_text_fit ((long) (ch.title.empty () ? TR ("Sans titre") : ch.title.c_str ()), PAD, y + 52, jet (ch.title.empty () ? TJ_TEXT3 : TJ_TEXT1), 16, serif (), LABEL - 18);
		ui_text ((long) (words ? fmt (TR ("%s mots"), number (words).c_str ()) : Str (TR ("à écrire"))).c_str (), PAD, y + 72, jet (TJ_TEXT2), 12, F_UI (), 0);
		int k = r.k, last = r.cells ? r.first + r.cells - 1 : -1;
		int px = last >= 0 ? s_cells[last].x + s_cw + 10 : PAD + LABEL, py = (last >= 0 ? s_cells[last].y : r.y) + o + s_ch / 2 - 14;
		if (over (px, py, 28, 28)) ui_rbox (px, py, 28, 28, 7, jet (TJ_HOVER), jet (TJ_HOVER));
		ui_fill (px + 8, py + 13, 12, 2, jet (TJ_TEXT2));
		ui_fill (px + 13, py + 8, 2, 12, jet (TJ_TEXT2));
		hot (px, py, 28, 28, [k]
		{
			Str t;
			if (!ask ("Nouvelle scène", "Titre de la scène :", t)) return;
			Scene s;
			s.title = t;
			mark ();
			int id = add_scene (g.novel, k, -1, s);
			touch ();
			s_state = -1; s_who.clear ();
			open_scene (id);
			page_focus ();
		});
	}
	for (const Cell &c : s_cells)
	{
		int y = c.y + o;
		if (y + s_ch < BAR || y > h) continue;
		if (s_drag.kind == 3 && c.id == s_drag.id) { dashes (c.x, y, s_cw, s_ch, jet (TJ_LINE_STRONG)); continue; }
		card (*scene_at (g.novel, c.id), c.x, y, c.id == g.scene, over (c.x, y, s_cw, s_ch), false);
	}
	if (s_rows.empty ()) ui_text ((long) TR ("Aucune scène ne correspond."), PAD, BAR + 40, jet (TJ_TEXT2), 14, F_UI (), 0);
	if (s_all > h - BAR) { int v = (int) h - BAR, bh = std::max (24, v * v / s_all); ui_rbox (w - 7, BAR + 2 + (v - 4 - bh) * s_scroll / std::max (1, s_all - v), 4, bh, 2, jet (TJ_LINE_STRONG), jet (TJ_LINE_STRONG)); }
	if (s_drag.kind == 3)
	{
		Drop d = drop_scene ();
		if (d.ok && !d.same) ui_rbox (d.x, d.y + o, 4, s_ch, 2, jet (TJ_ACCENT), jet (TJ_ACCENT));
		if (const Scene *s = scene_at (g.novel, s_drag.id)) card (*s, s_drag.mx - s_drag.gx, s_drag.my - s_drag.gy, false, false, true);
		if (d.ok) tip (d.same ? Str (TR ("Reste à sa place")) : fmt (TR ("Sera la scène %d du chapitre %d"), d.at + 1, d.shown));
	}
	if (s_drag.kind == 4)
	{
		Drop d = drop_chapter ();
		if (d.ok && !d.same) ui_rbox (PAD, d.y + o, w - PAD * 2, 4, 2, jet (TJ_ACCENT), jet (TJ_ACCENT));
		if (d.ok) tip (d.same ? Str (TR ("Reste à sa place")) : fmt (TR ("Sera le chapitre %d"), d.k));
	}
	ui_clip (0, 0, 0, 0);
	// la barre : ce que l'on montre, la taille des fiches
	ui_fill (0, 0, w, BAR, jet (TJ_SUNKEN));
	int x = PAD;
	static const char *const ST[] = { "Toutes les scènes", "Scènes à écrire", "Brouillons", "Scènes relues" };
	int a = x;
	x += choice (x, TR (ST[s_state + 1]), [a] { choose_state (a); }) + 10;
	int b = x;
	choice (x, s_who.empty () ? TR ("Tous les personnages") : s_who.c_str (), [b] { choose_who (b); });
	x = (int) w - PAD;
	for (int i = 1; i >= 0; i--)
	{
		const char *t = i ? TR ("Moyennes") : TR ("Petites");
		int bw = (int) ui_text_width ((long) t, 13, F_UI ()) + 24;
		x -= bw;
		bool on = s_small != (i == 1);
		unsigned bg = on ? ui_mix (jet (TJ_SUNKEN), jet (TJ_ACCENT), 44) : H.hover (x, 9, bw, 30) ? jet (TJ_HOVER) : jet (TJ_SUNKEN);
		ui_rbox (x, 9, bw, 30, 7, bg, bg);
		ui_text ((long) t, x + 12, 29, on ? accent () : jet (TJ_TEXT2), 13, F_UI (), 0);
		H.add (x, 9, bw, 30, [i] { s_small = !i; cards_reveal (); });
		x -= 4;
	}
}

// ---- souris, clavier -----------------------------------------------------------------------------------------------------------------------
static const Cell *cell_at (int x, int y)
{
	if (y < BAR) return 0;
	y += s_scroll - BAR;
	for (const Cell &c : s_cells) if (x >= c.x && x < c.x + s_cw && y >= c.y && y < c.y + s_ch) return &c;
	return 0;
}
static const Band *label_at (int x, int y)
{
	if (y < BAR || x < 8 || x >= LABEL + 10) return 0;
	y += s_scroll - BAR;
	for (const Band &r : s_rows) if (r.k && y >= r.y && y < r.y + 84) return &r;
	return 0;
}
static void write_it (int id) { show_cards (false); if (id != g.scene) open_scene (id); }
static long cards_mouse (long v, long kind, long lx, long ly, long info)
{
	int b = (int) (info >> 8) & 0xFF, clicks = (int) info & 0xFF, x = (int) lx, y = (int) ly;
	if (s_drag.kind)
	{
		if (kind != 3) { s_hots.mx = x; s_hots.my = y; }
		if (kind == 2 || (kind == 0 && !(b & 1))) { let_go (); ui_w_cursor (v, UC_ARROW); return 0; }
		if (kind != 0) return 0;
		s_drag.mx = x; s_drag.my = y;
		if (!moving () && abs (x - s_drag.x) + abs (y - s_drag.y) > 6) { s_drag.kind += 2; ui_w_cursor (v, UC_MOVE); }
		if (moving ()) cards_dirty ();
		return 0;
	}
	const Cell *c = cell_at (x, y);
	const Band *r = c ? 0 : label_at (x, y);
	if (c || r)
	{
		int id = c ? c->id : r->k;
		if (s_hots.mx < 0 || cell_at (s_hots.mx, s_hots.my) != c || label_at (s_hots.mx, s_hots.my) != r) cards_dirty ();
		s_hots.mx = kind == 3 ? -1 : x; s_hots.my = kind == 3 ? -1 : y;
		s_hots.over = -1;
		ui_w_cursor (v, UC_HAND);
		if (kind != 1) return 0;
		if (b & 2)
		{
			if (c) { open_scene (id); later ([id, x, y] { scene_menu (id, g_cardsView, s_x + x, s_y + y); }); }
			else later ([id, x, y] { chapter_menu (id, s_x + x, s_y + y); });
		}
		else if ((b & 1) && c && clicks == 2) later ([id] { write_it (id); });
		else if (b & 1)
		{
			s_drag.kind = c ? 1 : 2; s_drag.id = id;
			s_drag.x = s_drag.mx = x; s_drag.y = s_drag.my = y;
			s_drag.gx = c ? x - c->x : 0; s_drag.gy = c ? y - BAR + s_scroll - c->y : 0;
			if (c) open_scene (id);
		}
		return 0;
	}
	if (cell_at (s_hots.mx, s_hots.my) || label_at (s_hots.mx, s_hots.my)) cards_dirty ();
	return s_hots.mouse (v, kind, x, y, info);
}
static long cards_wheel (long, long n) { s_scroll -= (int) n * 60; arrange (); cards_dirty (); return 0; }
static long cards_key (long, long code, long, long mods)
{
	if (code == KEY_ESC && s_drag.kind) { s_drag.kind = 0; ui_w_cursor (g_cardsView, UC_ARROW); cards_dirty (); return 0; }
	if (mods & UI_MOD_CTRL) return -1;
	Where w = find_scene (g.novel, g.scene);
	if (!w.ok ()) return -1;
	int k = chapter_number (g.novel, w.part, w.chapter), id = g.scene;
	if (mods & UI_MOD_ALT)							// Alt+Gauche, Alt+Droite : la fiche change de place
	{
		int last = (int) g.novel.parts[w.part].chapters[w.chapter].scenes.size () - 1, by = code == KEY_LEFT ? -1 : code == KEY_RIGHT ? 1 : 0;
		if (!by) return -1;
		bool out = by < 0 ? w.scene == 0 : w.scene == last;
		if (out && (by < 0 ? k == 1 : k == chapter_count (g.novel))) return 0;
		mark ();
		if (out) move_scene (g.novel, id, k + by, by < 0 ? -1 : 0); else move_scene (g.novel, id, k, w.scene + by);
		touch ();
		later ([] { cards_reveal (); });
		return 0;
	}
	arrange ();
	int at = -1;
	for (size_t i = 0; i < s_cells.size (); i++) if (s_cells[i].id == id) at = (int) i;
	int to = at;
	switch (code)
	{
	case KEY_ENTER: later ([id] { write_it (id); }); return 0;
	case KEY_DELETE: later ([id] { scene_delete (id); }); return 0;
	case KEY_LEFT: to = at - 1; break;
	case KEY_RIGHT: to = at + 1; break;
	case KEY_HOME: to = 0; break;
	case KEY_END: to = (int) s_cells.size () - 1; break;
	case KEY_PGUP: s_scroll -= s_h - BAR - 80; arrange (); cards_dirty (); return 0;
	case KEY_PGDN: s_scroll += s_h - BAR - 80; arrange (); cards_dirty (); return 0;
	case KEY_UP: case KEY_DOWN:					// la fiche la plus proche dans la ligne voisine
	{
		if (at < 0) { to = 0; break; }
		int by = code == KEY_UP ? -1 : 1, line = -1, best = 1 << 30;
		for (int i = at + by; i >= 0 && i < (int) s_cells.size (); i += by)
		{
			if (s_cells[i].y == s_cells[at].y) continue;
			if (line < 0) line = s_cells[i].y;
			if (s_cells[i].y != line) break;
			int far = abs (s_cells[i].x - s_cells[at].x);
			if (far < best) { best = far; to = i; }
		}
		break;
	}
	default: return -1;
	}
	if (to >= 0 && to < (int) s_cells.size () && to != at) open_scene (s_cells[to].id);
	return 0;
}
void cards_reveal ()
{
	if (!g.cards) return;
	arrange ();
	int v = s_h - BAR;
	for (const Cell &c : s_cells) if (c.id == g.scene)
	{
		if (c.y - 8 < s_scroll) s_scroll = c.y - 8;
		if (c.y + s_ch + 12 > s_scroll + v) s_scroll = c.y + s_ch + 12 - v;
	}
	arrange ();
	cards_dirty ();
}
void cards_tick ()							// au bord, le plan defile sous la fiche que l'on tient
{
	if (!moving ()) return;
	int by = s_drag.my < BAR + 36 ? -18 : s_drag.my > s_h - 36 ? 18 : 0, was = s_scroll;
	if (!by) return;
	s_scroll += by;
	arrange ();
	if (s_scroll != was) cards_dirty ();
}
void cards_new () { s_state = -1; s_who.clear (); s_scroll = 0; s_drag.kind = 0; }
void cards_init ()
{
	g_cardsView = ui_view (0, 0, 10, 10, UVW_FOCUS);
	ui_view_on (g_cardsView, (long) cards_paint, (long) cards_mouse, (long) cards_key, (long) cards_wheel);
}
void cards_place (int x, int y, int w, int h) { s_x = x; s_y = y; s_w = w; s_h = h; view_place (g_cardsView, x, y, w, h); arrange (); }
