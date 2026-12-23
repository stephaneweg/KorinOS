//
// main.cpp -- Manuscrit : ecrire un roman, avec un copilote (docs/DESIGN-MANUSCRIT.md). La fenetre, les commandes, l'en-tete
// et la tranche ; write.cpp : la page et le plan ; side.cpp : la scene et le copilote ; home.cpp : mes romans et l'import.
//
#include "ui.h"
#include <algorithm>
#include <stdarg.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

struct ui_vars ui;
App g;
static const unsigned *s_jet;
unsigned jet (int tj) { return s_jet[tj / 4] & 0xFFFFFF; }
unsigned accent () { return jet (TJ_DARK) ? (unsigned) ui_mix (jet (TJ_ACCENT), jet (TJ_TEXT1), 110) & 0xFFFFFF : jet (TJ_ACCENT); }

enum { HEAD_H = 46, STRIP_H = 38, PLAN_W = 268, SIDE_W = 340 };
enum
{
	M_NEW = 1, M_OPEN, M_IMPORT, M_IMPORT_DIR, M_SAVE, M_EXPORT, M_HOME, M_ABOUT,
	M_UNDO, M_REDO, M_CUT, M_COPY, M_PASTE, M_ALL, M_ITALIC, M_BOLD, M_FIND,
	M_PLAN, M_SCENE, M_COPILOT, M_FOCUS, M_BIGGER, M_SMALLER,
	M_NSCENE, M_NCHAPTER, M_NPART, M_PREV, M_NEXT, M_PEOPLE, M_PLACES, M_TITLE,
	M_REF, M_REFSCENE, M_REMARK, M_STOP, M_NEWTALK, M_CARDS, M_IMPORT_GIT, M_GIT, M_NBOOK,
	M_FORMAT,						// + PF_*
	M_READ = M_FORMAT + (int) PF_COUNT, M_INTERVIEW
};
static const char MENUS[] =
	"MFichier\nI1\tNouveau roman...\tCtrl+N\nI2\tOuvrir un dossier de roman...\tCtrl+O\n-\nI3\tImporter des fichiers .md ou .txt...\nI4\tImporter un dossier et ses sous-dossiers...\nI38\tImporter depuis un dépôt git...\n-\n"
	"I5\tEnregistrer\tCtrl+S\nI6\tExporter en Markdown...\nI39\tPublier sur git...\tCtrl+G\n-\nI7\tMes romans\n"
	"MÉdition\nI9\tAnnuler\tCtrl+Z\nI10\tRétablir\tCtrl+Y\n-\nI11\tCouper\tCtrl+X\nI12\tCopier\tCtrl+C\nI13\tColler\tCtrl+V\nI14\tTout sélectionner\tCtrl+A\n-\nI17\tChercher dans le roman...\tCtrl+F\n"
	"MAffichage\nI52\tLire\tF4\nI37\tPlan en fiches\tF5\n-\nI18\tPlan\tF6\nI19\tCette scène\tF7\nI20\tCopilote\tF8\n-\nI21\tSeulement le texte\tF9\n-\nI22\tTexte plus grand\tCtrl++\nI23\tTexte plus petit\tCtrl+-\n"
	"MFormat\nI16\tGras\tCtrl+B\nI15\tItalique\tCtrl+I\nI43\tBarré\n-\nI44\tTexte\nI45\tIntertitre\nI46\tCitation\nI47\tListe à puces\nI48\tListe numérotée\n-\nI50\tAugmenter le retrait\nI49\tDiminuer le retrait\n-\nI51\tEffacer la mise en forme\n"
	"MRoman\nI24\tNouvelle scène\tCtrl+Entrée\nI25\tNouveau chapitre...\nI26\tNouvelle partie...\nI40\tNouveau tome...\n-\nI27\tScène précédente\tAlt+Haut\nI28\tScène suivante\tAlt+Bas\n-\n"
	"I29\tPersonnages...\nI30\tLieux...\nI31\tTitre et auteur...\n"
	"MCopilote\nI32\tRéférencer le passage\tCtrl+L\nI33\tRéférencer la scène\nI34\tAjouter une remarque...\tCtrl+M\n-\nI53\tEntretien...\nI35\tArrêter\nI36\tNouvelle conversation\n"
	"M*\nI8\tÀ propos de Manuscrit\n";

// ---- aides ---------------------------------------------------------------------------------------------------------------------
double now_s ()
{
	struct timespec t;
	clock_gettime (CLOCK_MONOTONIC, &t);
	return (double) t.tv_sec + (double) t.tv_nsec / 1e9;
}
Str fmt (const char *f, ...)
{
	char b[600];
	va_list a;
	va_start (a, f);
	vsnprintf (b, sizeof b, f, a);
	va_end (a);
	return b;
}
Str number (int n)
{
	Str s = std::to_string (n), o;
	for (size_t i = 0; i < s.size (); i++) { if (i && (s.size () - i) % 3 == 0) o += "\xC2\xA0"; o += s[i]; }
	return o;
}
static unsigned char s_fonts[4][UI_FONT_SIZE] __attribute__ ((aligned (16)));
static bool s_loaded[4];
long serif (int st)
{
	static const int SYS[4] = { UFN_SERIF, UFN_SERIFITALIC, UFN_SERIFBOLD, UFN_SERIFBOLDITALIC };
	st &= 3;
	if (s_loaded[st]) return (long) s_fonts[st];
	return s_loaded[0] ? (long) s_fonts[0] : ui_font_get (SYS[st]);
}
static void load_fonts ()
{
	static const char *const N[4] = { "Regular", "Italic", "Bold", "BoldItalic" };
	for (int i = 0; i < 4; i++) s_loaded[i] = ui_load_font ((long) fmt (APPDIR "fonts/Literata-%s.ttf", N[i]).c_str (), (long) s_fonts[i]) == 1;
}

bool Hots::hover (int x, int y, int w, int h) const { return mx >= x && mx < x + w && my >= y && my < y + h; }
long Hots::mouse (long view, long kind, long x, long y, long info)
{
	int b = (int) (info >> 8) & 0xFF, was = over;
	mx = kind == 3 ? -1 : (int) x; my = kind == 3 ? -1 : (int) y;
	over = -1;
	for (int i = (int) v.size () - 1; i >= 0 && over < 0; i--) if (hover (v[i].x, v[i].y, v[i].w, v[i].h)) over = i;
	if (over != was) { ui_w_cursor (view, over >= 0 ? UC_HAND : UC_ARROW); ui_view_dirty (view); }
	if (kind != 1 || over < 0) return 0;
	Hot h = v[over];
	if ((b & 2) && h.menu) later (h.menu);
	else if ((b & 1) && h.run) later (h.run);
	return 0;
}
static std::vector<std::function<void ()> > s_later;
void later (std::function<void ()> f) { s_later.push_back (f); }
int popup (long view, int x, int y, const std::vector<Str> &items)
{
	Str b;
	int w = 150;
	for (const Str &i : items)
	{
		bool off = i[0] == '!';
		Str t = i == "-" ? i : Str (TR (i.c_str () + (off ? 1 : 0)));
		w = std::max (w, (int) ui_text_width ((long) t.c_str (), 14, F_UI ()) + 44);
		if (off) b += '\x01';
		b += t;
		b += '\0';
	}
	b += '\0';
	(void) view;
	return (int) ui_popup_local (x, y, (long) b.data (), w);
}
void view_place (long v, int x, int y, int w, int h) { ui_w_move (v, x, y, std::max (w, 1), std::max (h, 1)); ui_view_dirty (v); }
void pill (int x, int y, int w, int h, const char *label, bool on, bool hot)
{
	unsigned bg = on ? ui_mix (jet (TJ_FACE), jet (TJ_ACCENT), 44) : hot ? jet (TJ_HOVER) : jet (TJ_FACE);
	ui_rbox (x, y, w, h, 7, bg, bg);
	int tw = (int) ui_text_width ((long) label, 13, F_UI ());
	ui_text ((long) label, x + (w - tw) / 2, y + h / 2 + 5, on ? accent () : jet (TJ_TEXT2), 13, F_UI (), 0);
}

// ---- le roman ouvert ---------------------------------------------------------------------------------------------------------------
void mark () { g.hist.mark (g.novel, { g.scene, g.page.md_at (g.page.caret) }); }
void touch () { if (!g.dirty) g.dirty = now_s (); plan_dirty (); }
bool save_now (int most)
{
	if (!g.dirty) return true;
	bool was = g.failed;
	g.failed = !g.store.save (g.novel, most);
	if (!g.failed && g.store.more) return true;
	g.dirty = g.failed ? now_s () + 8 : 0;			// (un refus : reessaye dans quelques secondes)
	if (g.failed != was) redraw_all ();
	return !g.failed;
}
static void note_place ()
{
	if (g.scene) remember (g.store.dir, g.scene, g.page.md_at (g.page.caret), g.day, g.base);
}
void open_scene (int id, size_t at, size_t len)
{
	if (!scene_at (g.novel, id)) return;
	bool other = id != g.scene;
	if (g.reading) { if (len) show_read (false); else { read_open (id, at); return; } }
	if (len && g.cards) show_cards (false);			// (un passage a montrer : la page)
	g.scene = id;
	page_sync ();
	g.page.go (g.page.at_md (at), false);
	if (len) g.page.go (g.page.at_md (at + len), true);
	page_reveal ();
	cards_reveal ();
	if (other) side_sync ();
	redraw_all ();
}
void refresh ()
{
	std::vector<int> ids = scene_ids (g.novel);
	if (!scene_at (g.novel, g.scene) && ids.size ()) g.scene = ids[0];
	page_sync ();
	side_sync ();
	touch ();
	redraw_all ();
}
static void begin_novel (const Str &dir, const Novel &n, const Store &st, int scene, size_t at);
bool open_novel (const Str &dir, int scene, size_t at)
{
	Novel n;
	const char *e = load_novel (dir, n);
	if (e) { ui_message ((long) "Manuscrit", (long) TR (e), UM_OK); return false; }
	close_novel ();
	Store st;
	st.opened (dir, n);
	begin_novel (dir, n, st, scene, at);
	return true;
}
static void begin_novel (const Str &dir, const Novel &n, const Store &st, int scene, size_t at)
{
	g.novel = n;
	g.store = st;
	if (n.parts.empty ()) g.novel.parts.push_back (Part ());
	if (!chapter_count (g.novel)) add_chapter (g.novel, 0, -1, "");
	if (st.more) g.dirty = 1;				// (un import : ses fichiers s'ecrivent petit a petit, tick)
	if (scene_ids (n).empty ()) { add_scene (g.novel, 1, -1, Scene ()); touch (); }
	std::vector<int> ids = scene_ids (g.novel);
	int s0 = 0, day = 0, base = 0, today = (int) (time (0) / 86400);
	size_t a0 = 0;
	recall (dir, &s0, &a0, &day, &base);
	if (!scene) { scene = s0; at = a0; }
	if (!scene_at (g.novel, scene)) { scene = ids[0]; at = 0; }
	g.day = today;
	g.base = day == today ? base : novel_words (g.novel);
	g.scene = 0;
	if (g.cards) { g.cards = false; std::swap (g.side, g.otherSide); }
	g.reading = false;
	asking_open ();
	cards_new ();
	go_screen (SC_WRITE);
	open_scene (scene, at);
	ui_title ((long) (g.novel.title.empty () ? Str ("Manuscrit") : g.novel.title + " \xE2\x80\x94 Manuscrit").c_str ());
	note_place ();
	page_focus ();
}
void close_novel ()
{
	if (g.store.dir.empty ()) return;
	if (!save_now ()) ui_message ((long) "Manuscrit", (long) TR ("Les derniers changements n'ont pas pu être enregistrés dans le dossier du roman."), UM_OK);
	note_place ();
	new_talk ();
	g.interviews.clear ();
	g.refs.clear ();
	g.touched.clear ();
	g.hist.clear ();
	g.novel = Novel ();
	g.store = Store ();
	g.scene = 0;
	g.dirty = 0;
	g.failed = false;
	ui_title ((long) "Manuscrit");
}
Str free_dir (const Str &title)
{
	Str s = slug (title), d = Str (HOMEDIR "/") + (s.empty () ? Str ("novel") : s), t = d;
	struct stat st;
	for (int i = 2; stat (t.c_str (), &st) == 0; i++) t = d + "-" + std::to_string (i);
	return t;
}
void create_novel (Novel &n, Str dir)
{
	Store st;
	if (dir.empty ()) dir = free_dir (n.title);
	st.opened (dir, n);
	if (!st.save (n, 8)) { ui_message ((long) "Manuscrit", (long) fmt (TR ("Le dossier %s n'a pas pu être créé."), dir.c_str ()).c_str (), UM_OK); return; }
	close_novel ();
	begin_novel (dir, n, st, 0, 0);
}

// ---- dialogues ---------------------------------------------------------------------------------------------------------------------
static bool ask_title (const char *head, Str &title, Str &author, const char *ok)
{
	long d = ui_dialog_begin (440, 190, (long) TR (head));
	ui_label (20, 30, 90, 20, (long) TR ("Titre"), 0);
	long a = ui_textbox (110, 24, 306, 30, 0);
	ui_w_set_text (a, (long) title.c_str ());
	ui_label (20, 74, 90, 20, (long) TR ("Auteur"), 0);
	long b = ui_textbox (110, 68, 306, 30, 0);
	ui_w_set_text (b, (long) author.c_str ());
	long e = ui_dialog_button (d, 0, (long) TR (ok), 1, UB_DEFAULT, 440 - 14);
	ui_dialog_button (d, 1, (long) TR ("Annuler"), 0, 0, e);
	ui_dialog_cancel (d, 0);
	ui_w_focus (a);
	long r = ui_dialog_run (d, 0, 0);
	title = trim ((const char *) ui_w_get_text (a));
	author = trim ((const char *) ui_w_get_text (b));
	ui_dialog_end (d);
	return r == 1;
}
static void new_novel ()
{
	Novel n;
	Str last = g.novel.author;
	n.author = last;
	if (!ask_title ("Nouveau roman", n.title, n.author, "Créer")) return;
	if (n.title.empty ()) n.title = TR ("Sans titre");
	add_chapter (n, 0, -1, "");
	add_scene (n, 1, -1, Scene ());
	create_novel (n);
}
static void find_words ()
{
	long d = ui_dialog_begin (620, 460, (long) TR ("Chercher dans le roman"));
	long f = ui_textbox (16, 40, 460, 30, 0), b = ui_pushbutton (486, 40, 118, 30, (long) TR ("Chercher"), UB_DEFAULT);
	static long s_f, s_b, s_l, s_n;
	static std::vector<Hit> s_hits;
	static int s_pick;
	ui_textbox_hint (f, (long) TR ("Un mot, une phrase (sans souci d'accents)"));
	s_f = f; s_b = b; s_hits.clear (); s_pick = -1;
	s_n = ui_label (16, 78, 588, 20, (long) "", ULB_DIM);
	s_l = ui_list (16, 102, 588, 300, UL_HEADER | UL_NOSORT);
	ui_list_column (s_l, (long) TR ("Scène"), 170, 0);
	ui_list_column (s_l, (long) TR ("Passage"), 400, 0);
	Str sel = g.page.selection ();
	if (!sel.empty () && sel.size () < 80 && sel.find ('\n') == Str::npos) ui_w_set_text (f, (long) sel.c_str ());
	long e = ui_dialog_button (d, 0, (long) TR ("Y aller"), 1, 0, 620 - 14);
	ui_dialog_button (d, 1, (long) TR ("Fermer"), 0, 0, e);
	ui_dialog_cancel (d, 0);
	ui_w_focus (f);
	struct L { static long on (long dlg, long w, long code)
	{
		if (code == UN_ACTIVATE && (w == s_f || w == s_b))
		{
			s_hits = search (g.novel, (const char *) ui_w_get_text (s_f));
			ui_list_clear (s_l);
			for (const Hit &h : s_hits)
			{
				const Scene *s = scene_at (g.novel, h.scene);
				size_t a = h.at > 30 ? h.at - 30 : 0;
				while (a && ((unsigned char) (*s->text)[a] & 0xC0) == 0x80) a--;
				size_t z = std::min (s->text->size (), h.at + h.len + 60);
				while (z < s->text->size () && ((unsigned char) (*s->text)[z] & 0xC0) == 0x80) z++;
				Str x = s->text->substr (a, z - a);
				x.erase (std::remove (x.begin (), x.end (), '*'), x.end ());
				for (char &c : x) if (c == '\n' || c == '\t') c = ' ';
				ui_list_add (s_l, (long) (scene_label (*s) + "\t" + x).c_str (), 0);
			}
			ui_w_set_text (s_n, (long) fmt (TR (s_hits.size () > 1 ? "%d passages" : "%d passage"), (int) s_hits.size ()).c_str ());
			if (s_hits.size ()) { ui_w_set_value (s_l, 0); s_pick = 0; }
		}
		else if (w == s_l) { s_pick = (int) ui_w_get_value (s_l); if (code == UN_ACTIVATE) ui_dialog_close (dlg, 1); }
		return 0;
	} };
	long r = ui_dialog_run (d, (long) L::on, 0);
	ui_dialog_end (d);
	if (r == 1 && s_pick >= 0 && s_pick < (int) s_hits.size ()) { Hit h = s_hits[s_pick]; open_scene (h.scene, h.at, h.len); page_focus (); }
}
// les personnages, ou les lieux : la liste, et la fiche choisie (les details : « Yeux : Gris », un par ligne)
static std::vector<Sheet> s_sheets;
static long s_sl, s_sn, s_sr, s_sd, s_st, s_add, s_del;
static int s_cur;
static void sheet_out ()
{
	if (s_cur < 0 || s_cur >= (int) s_sheets.size ()) return;
	Sheet &s = s_sheets[s_cur];
	Str n = trim ((const char *) ui_w_get_text (s_sn));
	if (!n.empty ()) s.name = n;
	s.role = trim ((const char *) ui_w_get_text (s_sr));
	s.text = (const char *) ui_w_get_text (s_st);
	s.details.clear ();
	for (const Str &l : split ((const char *) ui_w_get_text (s_sd), '\n'))
	{
		size_t k = l.find (':');
		if (trim (l).empty ()) continue;
		if (k == Str::npos) s.details.push_back ({ trim (l), "" });
		else s.details.push_back ({ trim (l.substr (0, k)), trim (l.substr (k + 1)) });
	}
}
static void sheet_in ()
{
	Sheet e;
	bool on = s_cur >= 0 && s_cur < (int) s_sheets.size ();
	const Sheet &s = on ? s_sheets[s_cur] : e;
	Str d;
	for (const Detail &x : s.details) d += x.key + (x.value.empty () ? "" : " : " + x.value) + "\n";
	ui_w_set_text (s_sn, (long) s.name.c_str ()); ui_w_set_text (s_sr, (long) s.role.c_str ());
	ui_w_set_text (s_sd, (long) d.c_str ()); ui_w_set_text (s_st, (long) s.text.c_str ());
	for (long w : { s_sn, s_sr, s_sd, s_st, s_del }) ui_w_enable (w, on);
}
static void sheet_list ()
{
	ui_list_clear (s_sl);
	for (const Sheet &s : s_sheets) ui_list_add (s_sl, (long) s.name.c_str (), 0);
	if (s_cur >= 0) ui_w_set_value (s_sl, s_cur);
}
static void sheets (bool places)
{
	std::vector<Sheet> &v = places ? g.novel.places : g.novel.people;
	s_sheets = v;
	s_cur = v.empty () ? -1 : 0;
	long d = ui_dialog_begin (720, 500, (long) TR (places ? "Lieux" : "Personnages"));
	s_sl = ui_list (16, 40, 210, 360, 0);
	s_add = ui_pushbutton (16, 408, 101, 30, (long) TR ("Ajouter"), 0);
	s_del = ui_pushbutton (125, 408, 101, 30, (long) TR ("Retirer"), 0);
	int x = 246, w = 720 - 246 - 16;
	ui_label (x, 46, 80, 20, (long) TR ("Nom"), 0); s_sn = ui_textbox (x + 80, 40, w - 80, 30, 0);
	ui_label (x, 84, 80, 20, (long) TR (places ? "En bref" : "Rôle"), 0); s_sr = ui_textbox (x + 80, 78, w - 80, 30, 0);
	ui_label (x, 118, w, 20, (long) TR ("Détails à retenir, un par ligne (Yeux : gris)"), ULB_DIM); s_sd = ui_textarea (x, 140, w, 116, UTA_VSCROLL);
	ui_label (x, 264, w, 20, (long) TR ("Description"), ULB_DIM); s_st = ui_textarea (x, 286, w, 152, UTA_VSCROLL);
	long e = ui_dialog_button (d, 0, (long) TR ("Enregistrer"), 1, UB_DEFAULT, 720 - 14);
	ui_dialog_button (d, 1, (long) TR ("Annuler"), 0, 0, e);
	ui_dialog_cancel (d, 0);
	sheet_list ();
	sheet_in ();
	struct L { static long on (long, long w, long code)
	{
		if (w == s_sl && code == UN_CHANGE) { int k = (int) ui_w_get_value (s_sl); if (k != s_cur) { sheet_out (); s_cur = k; sheet_in (); } }
		else if (w == s_sn && code == UN_CHANGE && s_cur >= 0) { sheet_out (); ui_list_set (s_sl, s_cur, (long) s_sheets[s_cur].name.c_str ()); }
		else if (w == s_add && code == UN_ACTIVATE)
		{
			sheet_out ();
			Sheet s;
			s.name = TR ("Sans nom");
			s_sheets.push_back (s);
			s_cur = (int) s_sheets.size () - 1;
			sheet_list (); sheet_in ();
			ui_w_focus (s_sn);
			ui_textbox_select (s_sn, 0, 200);
		}
		else if (w == s_del && code == UN_ACTIVATE && s_cur >= 0)
		{
			s_sheets.erase (s_sheets.begin () + s_cur);
			if (s_cur >= (int) s_sheets.size ()) s_cur--;
			sheet_list (); sheet_in ();
		}
		return 0;
	} };
	long r = ui_dialog_run (d, (long) L::on, 0);
	if (r == 1) { sheet_out (); mark (); v = s_sheets; touch (); }
	ui_dialog_end (d);
}
static void export_md ()
{
	char p[512] = "";
	ui_file_filter ((long) "*.md");
	Str name = (slug (g.novel.title).empty () ? Str ("novel") : slug (g.novel.title)) + ".md";
	long ok = ui_file_save ((long) "HOME:/documents", (long) name.c_str (), (long) p, sizeof p);
	ui_file_filter (0);
	if (ok == 1 && !write_file (p, export_markdown (g.novel))) ui_message ((long) "Manuscrit", (long) TR ("Le fichier n'a pas pu être écrit."), UM_OK);
}
static void import_files ()
{
	char p[512] = "";
	ui_file_filter ((long) "*.md;*.markdown;*.txt");
	long ok = ui_file_open ((long) "HOME:/", (long) p, sizeof p);
	ui_file_filter (0);
	if (ok == 1) start_import ({ p }, "");
}
static void import_folder ()
{
	char p[512] = "";
	if (ui_folder_choose ((long) "HOME:/", (long) p, sizeof p) != 1) return;
	Str d = p;
	while (d.size () > 1 && d.back () == '/') d.pop_back ();
	Str own = novel_in (d);
	if (!own.empty () && ui_message ((long) TR ("Importer un roman"), (long) TR ("Ce dossier est déjà un roman de Manuscrit. L'ouvrir tel quel ?"), UM_YESNO)) { open_novel (own); return; }
	std::vector<Str> v;
	list_folder (d, v);
	start_import (v, d);
}

// ---- commandes ------------------------------------------------------------------------------------------------------------------------
static void step (int by)
{
	std::vector<int> ids = scene_ids (g.novel);
	for (size_t i = 0; i < ids.size (); i++)
		if (ids[i] == g.scene && (int) i + by >= 0 && (int) i + by < (int) ids.size ()) { open_scene (ids[i + by]); return; }
}
void show_read (bool on)
{
	if (g.reading == on) return;
	if (on && g.cards) show_cards (false);
	g.reading = on;
	g.focus = false;
	size_t at = g.page.md_at (g.page.caret);
	layout_all ();
	if (on) read_open (g.scene, at); else { side_sync (); page_reveal (); }
	page_focus ();
}
void show_cards (bool on)
{
	if (g.reading) { g.reading = false; }
	if (g.cards != on) std::swap (g.side, g.otherSide);
	g.cards = on;
	g.focus = false;
	if (on) g.page.go (g.page.caret, false);
	layout_all ();
	side_sync ();
	if (on) cards_reveal (); else page_reveal ();
	page_focus ();
}
static void turn_back (int what);
void undo () { turn_back (UTE_UNDO); }
static void edit (int what)
{
	long f = ui_w_get_focus ();
	if (g.screen == SC_WRITE && f != g_pageView && f != g_cardsView && f != g_readView && f) { if (ui_textarea_edit (f, what)) side_event (f, UN_CHANGE); return; }
	if (g.screen != SC_WRITE) return;
	if (g.reading) return;
	if (what != UTE_UNDO && what != UTE_REDO) { if (!g.cards) page_edit (what); return; }
	turn_back (what);
}
static void turn_back (int what)					// annuler, retablir : dans le roman
{
	Spot s = { g.scene, g.page.md_at (g.page.caret) };
	if (what == UTE_UNDO ? !g.hist.undo (g.novel, s) : !g.hist.redo (g.novel, s)) return;
	g.touched.clear ();
	g.scene = s.scene;
	refresh ();
	g.page.go (g.page.at_md (s.at), false);
	page_reveal ();
}
void command (int id)
{
	bool w = g.screen == SC_WRITE;
	switch (id)
	{
	case M_NEW: new_novel (); break;
	case M_OPEN:
	{
		char p[512] = "";
		make_dirs (HOMEDIR);
		if (ui_folder_choose ((long) HOMEDIR, (long) p, sizeof p) == 1) { Str d = p; while (d.size () > 1 && d.back () == '/') d.pop_back (); Str in = novel_in (d); open_novel (in.empty () ? d : in); }
		break;
	}
	case M_IMPORT: import_files (); break;
	case M_IMPORT_DIR: import_folder (); break;
	case M_IMPORT_GIT: import_git (); break;
	case M_HOME: if (g.screen != SC_HOME) { close_novel (); go_screen (SC_HOME); } break;
	case M_ABOUT: ui_message ((long) "Manuscrit", (long) TR ("L'atelier du roman : le plan, le texte, et un copilote qui a le manuscrit sous les yeux.\n\nLe texte est composé en Literata (SIL Open Font License)."), UM_OK); break;
	default: break;
	}
	if (w && g.reading) switch (id)					// en lisant, rien ne change le texte
	{
	case M_FOCUS: g.focus = !g.focus; layout_all (); page_focus (); redraw_all (); return;
	case M_PLAN: read_contents (); page_focus (); redraw_all (); return;
	case M_SCENE: case M_COPILOT: show_read (false); if (g.side == (id == M_SCENE ? SD_SCENE : SD_COPILOT)) { redraw_all (); return; } break;
	case M_NSCENE: case M_NCHAPTER: case M_NPART: case M_NBOOK: case M_REF: case M_REFSCENE: case M_REMARK: case M_INTERVIEW: show_read (false); break;
	default: if (id >= M_FORMAT && id < M_READ) return; break;
	}
	if (w && id >= M_FORMAT && id < M_FORMAT + (int) PF_COUNT) page_format (id - M_FORMAT);
	if (w) switch (id)
	{
	case M_SAVE: g.dirty = g.dirty ? g.dirty : 1; save_now (); note_place (); break;
	case M_EXPORT: export_md (); break;
	case M_UNDO: edit (UTE_UNDO); break;
	case M_REDO: edit (UTE_REDO); break;
	case M_CUT: edit (UTE_CUT); break;
	case M_COPY: edit (UTE_COPY); break;
	case M_PASTE: edit (UTE_PASTE); break;
	case M_ALL: edit (UTE_ALL); break;
	case M_ITALIC: if (!g.reading) page_format (PF_ITALIC); break;
	case M_BOLD: if (!g.reading) page_format (PF_BOLD); break;
	case M_READ: show_read (!g.reading); break;
	case M_FIND: find_words (); break;
	case M_CARDS: show_cards (!g.cards); break;
	case M_PLAN: if (g.cards) { g.plan = true; show_cards (false); break; } g.plan = !g.plan; g.focus = false; layout_all (); break;
	case M_SCENE: g.side = g.side == SD_SCENE ? SD_NONE : SD_SCENE; g.focus = false; layout_all (); side_sync (); break;
	case M_COPILOT: g.side = g.side == SD_COPILOT ? SD_NONE : SD_COPILOT; g.focus = false; layout_all (); if (g.side == SD_COPILOT) copilot_focus (); else page_focus (); break;
	case M_FOCUS: if (g.cards) show_cards (false); g.focus = !g.focus; layout_all (); page_focus (); break;
	case M_BIGGER: if (g.size < 34) g.size++; page_font (); break;
	case M_SMALLER: if (g.size > 13) g.size--; page_font (); break;
	case M_NSCENE: new_scene (g.scene); break;
	case M_NCHAPTER: { Where p = find_scene (g.novel, g.scene); new_chapter (chapter_number (g.novel, p.part, p.chapter)); break; }
	case M_NPART: new_part (); break;
	case M_NBOOK: new_book (); break;
	case M_GIT: git_dialog (); break;
	case M_PREV: step (-1); break;
	case M_NEXT: step (1); break;
	case M_PEOPLE: sheets (false); break;
	case M_PLACES: sheets (true); break;
	case M_TITLE:
	{
		Str t = g.novel.title, a = g.novel.author;
		if (ask_title ("Titre et auteur", t, a, "Enregistrer")) { mark (); g.novel.title = t; g.novel.author = a; touch (); }
		break;
	}
	case M_REF: ref_selection (); break;
	case M_REFSCENE: { Ref r; r.kind = RF_SCENE; r.scene = g.scene; add_ref (r); break; }
	case M_REMARK: add_remark (); break;
	case M_STOP: g.talk.interrupt (); break;
	case M_NEWTALK: new_talk (); break;
	case M_INTERVIEW: side_menu (); break;
	}
	redraw_all ();
}

// ---- l'en-tete et la tranche -------------------------------------------------------------------------------------------------------------
static long s_head, s_strip;
static Hots s_headHots, s_stripHots;
static void head_paint (long, long w, long h)
{
	s_headHots.v.clear ();
	unsigned bg = g.focus ? jet (TJ_SURFACE) : jet (TJ_FACE);
	ui_fill (0, 0, w, h, bg);
	if (g.focus) return;
	ui_fill (0, h - 1, w, 1, jet (TJ_LINE));
	Hots &H = s_headHots;
	if (H.hover (8, 9, 28, 28)) ui_rbox (8, 9, 28, 28, 7, jet (TJ_HOVER), jet (TJ_HOVER));
	ui_vp_line (25 * 16, 17 * 16, 19 * 16, 23 * 16, 28, jet (TJ_TEXT1));
	ui_vp_line (19 * 16, 23 * 16, 25 * 16, 29 * 16, 28, jet (TJ_TEXT1));
	H.add (8, 9, 28, 28, [] { command (M_HOME); });
	int x = (int) w - FRAME_CAP_W - 12;
	struct { const char *t; bool on; int id; } B[] = { { "Copilote", g.side == SD_COPILOT, M_COPILOT }, { "Cette scène", g.side == SD_SCENE, M_SCENE }, { "Plan", g.plan, M_PLAN } };
	if (g.reading)						// le sommaire, la taille
	{
		struct { const char *t; bool on; int id; } R[] = { { "A+", false, M_BIGGER }, { "A\xE2\x88\x92", false, M_SMALLER }, { "Sommaire", read_contents_on (), M_PLAN } };
		for (auto &b : R)
		{
			const char *t = TR (b.t);
			int bw = (int) ui_text_width ((long) t, 13, F_UI ()) + 24, id = b.id;
			x -= bw;
			pill (x, 9, bw, 28, t, b.on, H.hover (x, 9, bw, 28));
			H.add (x, 9, bw, 28, [id] { command (id); });
			x -= 6;
		}
	}
	else for (auto &b : B)
	{
		if (g.cards && b.id == M_PLAN) continue;
		const char *t = TR (b.t);
		int bw = (int) ui_text_width ((long) t, 13, F_UI ()) + 24, id = b.id;
		x -= bw;
		pill (x, 9, bw, 28, t, b.on, H.hover (x, 9, bw, 28));
		H.add (x, 9, bw, 28, [id] { command (id); });
		x -= 6;
	}
	const char *t = g.novel.title.empty () ? TR ("Sans titre") : g.novel.title.c_str ();
	// au milieu : ecrire, ou voir tout le plan
	const char *tab[3] = { TR ("Écrire"), TR ("Fiches"), TR ("Lire") };
	int tw[3], all = 40;
	for (int i = 0; i < 3; i++) all += tw[i] = (int) ui_text_width ((long) tab[i], 14, F_BOLD ()) + 4;
	int tx = std::min (std::max (((int) w - all) / 2, 48 + (int) ui_text_width ((long) t, 17, serif ()) + 28), x - all - 20);
	ui_text_fit ((long) t, 48, 29, jet (TJ_TEXT1), 17, serif (), std::max (tx - 68, 20));
	const int now = g.reading ? 2 : g.cards ? 1 : 0;
	for (int i = 0; i < 3; i++)
	{
		bool on = now == i, hot = H.hover (tx - 8, 0, tw[i] + 16, (int) h - 1);
		ui_text ((long) tab[i], tx + 2, 28, jet (on || hot ? TJ_TEXT1 : TJ_TEXT2), 14, on ? F_BOLD () : F_UI (), 0);
		if (on) ui_fill (tx, h - 3, tw[i], 3, jet (TJ_ACCENT));
		else H.add (tx - 8, 0, tw[i] + 16, (int) h - 1, [i] { if (i == 2) show_read (true); else if (i == 1 || g.cards) show_cards (i == 1); else show_read (false); });
		tx += tw[i] + 20;
	}
}
static long head_mouse (long v, long k, long x, long y, long i) { return s_headHots.mouse (v, k, x, y, i); }
void draw_edge (const Novel &n, int current, int x, int y, int w, int h, Hots *hots)
{
	// un bloc par scene : sa largeur suit ses mots ; plein : relue, gris : brouillon, vide : a ecrire
	int scenes = 0, chapters = 0;
	double total = 0;
	for (const Part &p : n.parts) for (const Chapter &c : p.chapters) { chapters++; for (const Scene &s : c.scenes) { scenes++; total += std::max (scene_words (s), 250); } }
	if (!scenes) return;
	int gaps = (chapters - 1) * 3 + ((int) n.parts.size () - 1) * 6 + scenes;
	bool tight = gaps > w / 3;				// (beaucoup de scenes : les blancs entre chapitres s'en vont, puis ceux entre scenes)
	int gap = !tight || scenes < w / 3 ? 1 : 0;
	if (tight) gaps = scenes * gap;
	double unit = (w - gaps) / total, at = x;
	unsigned ink = jet (TJ_TEXT2), dim = ui_mix (jet (TJ_FACE), ink, 120), line = ui_mix (jet (TJ_FACE), ink, 90);
	for (size_t p = 0; p < n.parts.size (); p++)
	{
		if (p && !tight) at += 6;
		for (size_t c = 0; c < n.parts[p].chapters.size (); c++)
		{
			if (c && !tight) at += 3;
			for (const Scene &s : n.parts[p].chapters[c].scenes)
			{
				double bw = std::max (scene_words (s), 250) * unit;
				int a = (int) at, b = std::max (a + 1, (int) (at + bw));
				if (s.state == ST_TODO && b - a > 3) ui_frame (a, y, b - a, h, line);
				else ui_fill (a, y, b - a, h, s.state == ST_DONE ? ink : s.state == ST_DRAFT ? dim : line);
				if (s.id == current) ui_fill (b, y - 4, 3, h + 8, jet (TJ_ACCENT));
				int id = s.id;
				if (hots) hots->add (a, y - 6, b - a + 1, h + 12, [id] { open_scene (id); page_focus (); });
				at += bw + gap;
			}
		}
	}
}
static void strip_paint (long, long w, long h)
{
	s_stripHots.v.clear ();
	ui_fill (0, 0, w, h, jet (TJ_FACE));
	ui_fill (0, 0, w, 1, jet (TJ_LINE));
	const Scene *s = scene_at (g.novel, g.scene);
	if (!s) return;
	int before = 0, all = novel_words (g.novel);
	for (int id : scene_ids (g.novel)) { if (id == g.scene) break; before += scene_words (*scene_at (g.novel, id)); }
	before += count_words (g.page.text.substr (0, g.page.caret));
	Str l = fmt (TR ("Page %d sur %d"), before / 250 + 1, std::max (1, std::max (pages_of (all), before / 250 + 1)));
	Str r = g.failed ? Str (TR ("Non enregistré : le dossier du roman refuse l'écriture")) :
		fmt (TR ("%s mots dans la scène, %s aujourd'hui"), number (scene_words (*s)).c_str (), number (std::max (0, all - g.base)).c_str ());
	if (g.cards)
	{
		int todo = 0;
		std::vector<int> ids = scene_ids (g.novel);
		for (int id : ids) todo += scene_at (g.novel, id)->state == ST_TODO;
		l = fmt (TR ("Scènes : %d, chapitres : %d"), (int) ids.size (), chapter_count (g.novel));
		if (!g.failed) r = fmt (TR ("À écrire : %d"), todo);
	}
	if (g.reading) { Str rr; read_line (l, rr); if (!g.failed) r = rr; }
	int lw = (int) ui_text_width ((long) l.c_str (), 12, F_UI ()), rw = (int) ui_text_width ((long) r.c_str (), 12, F_UI ());
	ui_text ((long) l.c_str (), 16, 24, jet (TJ_TEXT2), 12, F_UI (), 0);
	ui_text ((long) r.c_str (), w - 16 - rw, 24, jet (g.failed ? TJ_DANGER : TJ_TEXT2), 12, F_UI (), 0);
	int x = 16 + lw + 18, ew = (int) w - 16 - rw - 18 - x;
	if (ew > 80) draw_edge (g.novel, g.scene, x, 13, ew, 12, &s_stripHots);
	for (const Hot &z : s_stripHots.v) if (s_stripHots.hover (z.x, z.y, z.w, z.h)) ui_fill (z.x, 27, z.w - 1, 2, jet (TJ_ACCENT));
}
static long strip_mouse (long v, long k, long x, long y, long i) { return s_stripHots.mouse (v, k, x, y, i); }

// ---- la place de chaque vue ------------------------------------------------------------------------------------------------------------------
void layout_all ()
{
	int w = ui.w, h = ui.h;
	bool wr = g.screen == SC_WRITE, f = g.focus;
	ui_w_show (s_head, wr);
	ui_w_show (s_strip, wr && !f);
	write_show (wr && !g.cards && !g.reading);
	ui_w_show (g_readView, wr && g.reading);
	ui_w_show (g_cardsView, wr && g.cards);
	home_show (g.screen == SC_HOME);
	import_show (g.screen == SC_IMPORT);
	bool small = w < 1100;					// (l'ecran 1024 du Pi : des volets plus etroits)
	int sw = small ? 312 : SIDE_W, side = wr && !f && !g.reading && g.side != SD_NONE ? sw : 0, plan = wr && !f && !g.cards && !g.reading && g.plan ? (small ? 212 : PLAN_W) : 0;
	if (w - side - plan < 360) plan = 0;
	ui_w_show (g_planView, plan > 0);
	ui_w_show (g_sideView, side > 0);
	if (wr)
	{
		int hh = f ? 32 : HEAD_H, bottom = f ? 0 : STRIP_H;
		view_place (s_head, 0, 0, w, hh);
		view_place (s_strip, 0, h - STRIP_H, w, STRIP_H);
		if (g.reading) read_place (0, hh, w, h - hh - bottom);
		else if (g.cards) cards_place (0, hh, w - side, h - hh - bottom);
		else write_place (plan, hh, w - plan - side, h - hh - bottom, plan);
		side_place (w - sw, HEAD_H, sw, h - HEAD_H - STRIP_H);
	}
	else home_place (0, 0, w, h);
	redraw_all ();
}
void go_screen (int s)
{
	g.screen = s;
	g.focus = false;
	if (s == SC_HOME) home_reload ();
	layout_all ();
}
static bool s_redraw;
void redraw_all () { s_redraw = true; }
static void redraw_now ()
{
	s_redraw = false;
	ui_view_dirty (s_head);
	ui_view_dirty (s_strip);
	page_dirty ();
	plan_dirty ();
	cards_dirty ();
	read_dirty ();
	side_dirty ();
	ui_w_draw (0);
	ui_update_all ();
}
static long resized (long, long) { ui_fill (0, 0, ui.w, ui.h, jet (TJ_FACE)); layout_all (); return 0; }

static bool handle (long t)
{
	if (t == WEV_CLOSE) return false;
	if (t == WEV_MENU) { int id = (int) ui_ev_field (&ui, EV_CODE); later ([id] { command (id); }); return true; }
	bool down = t == WEV_KEY && ui_ev_field (&ui, EV_KIND);
	if (down && g.screen == SC_WRITE && side_key ()) return true;
	long code = 0, taken = 0, w = uikit_w_event (&code, &taken);
	if (t == WEV_THEME) { page_font (); layout_all (); return true; }
	if (t == WEV_FOCUS && !ui_ev_field (&ui, EV_KIND)) save_now ();
	if (w && code && (side_event (w, code) || home_event (w, code))) return true;
	if (down && !taken)
	{
		long id = ui_menu_key (0);
		int key = (int) ui_ev_field (&ui, EV_CODE), mods = (int) ui_ev_field (&ui, EV_MODS);
		if (id == M_NSCENE || id == M_PREV || id == M_NEXT || id == M_BIGGER || id == M_SMALLER) id = -1;	// (UIKit lit « Ctrl+Entrée » comme Ctrl+E)
		if (id < 0 && (mods & UI_MOD_CTRL))
			id = key == KEY_ENTER ? M_NSCENE : key == 0x2E || key == 0x57 ? M_BIGGER : key == 0x2D || key == 0x56 ? M_SMALLER : -1;
		if (id < 0 && (mods & UI_MOD_ALT)) id = key == KEY_UP ? M_PREV : key == KEY_DOWN ? M_NEXT : -1;
		if (id < 0 && key == KEY_ESC && g.focus) id = M_FOCUS;
		if (id < 0 && key == KEY_ESC && g.reading) id = M_READ;
		if (id > 0) { int c = (int) id; later ([c] { command (c); }); }
	}
	return true;
}

int main (int argc, char **argv)
{
	if (getenv ("MANUSCRIPT_GIT_PASS")) return git_answer (argc > 1 ? argv[1] : 0);	// (git demande le nom, le mot de passe)
	if (!uikit_open (&ui)) return 1;
	ui_tr_load ((long) fmt (APPDIR "lang-%s.txt", (const char *) ui_lang ()).c_str ());
	s_jet = (const unsigned *) ui_tokens ();
	load_fonts ();
	long scr[4] = { 1280, 800, 0, 0 };
	ui_screen ((long) scr);
	long w = std::min (scr[0] - 60, 1320l), h = std::min (scr[1] - scr[2] - scr[3] - 50, 860l);
	if (ui_window_ex (-1, -1, w, h, (long) "Manuscrit", WF_RESIZABLE) <= 0) return 1;
	ui_min_size (760, 520);
	ui_on_resize ((long) resized, 0);
	s_head = ui_view (0, 0, 10, 10, 0); ui_view_on (s_head, (long) head_paint, (long) head_mouse, 0, 0);
	s_strip = ui_view (0, 0, 10, 10, 0); ui_view_on (s_strip, (long) strip_paint, (long) strip_mouse, 0, 0);
	write_init ();
	cards_init ();
	read_init ();
	side_init ();
	home_init ();
	ui_menu ((long) MENUS);
	go_screen (SC_HOME);
	redraw_now ();
	if (argc > 1)
	{
		Str p = argv[1];
		size_t k = p.rfind ('/');
		if (k != Str::npos && p.substr (k) == "/novel.md") open_novel (p.substr (0, k));
		else if (importable (p)) start_import ({ p }, "");
		else open_novel (p);
	}
	for (bool run = true; run; )
	{
		long t = ui_event (g.talk.busy || cards_moving () ? 30 : 100);
		if (t > 0) run = handle (t);
		else ui_w_idle ();
		std::vector<std::function<void ()> > now;
		now.swap (s_later);
		for (auto &f : now) { f (); s_redraw = true; }
		side_tick ();
		page_blink ();
		cards_tick ();
		if (g.dirty && now_s () - g.dirty > 2) { save_now (8); if (!g.store.more) { note_place (); ui_view_dirty (s_strip); } }
		if (s_redraw) redraw_now ();
		ui_view_flush ();
	}
	drop_import ();
	close_novel ();
	return 0;
}
