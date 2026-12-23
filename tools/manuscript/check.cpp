// Banc de Manuscrit sur le PC : modele, dossier, import, outils du copilote, conversation (tools/manuscript/check.sh)
#include "import.h"
#include "page.h"
#include "tools.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
using namespace ms;
static int bad, n;
#define OK(c) do { n++; if (!(c)) { bad++; printf ("ECHEC %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)
static Str tmp;
static Str file (const char *name, const Str &t) { Str p = tmp + "/" + name; make_dirs (p.substr (0, p.rfind ('/'))); write_file (p, t); return p; }

static void text ()
{
	OK (fold ("L’Été À CŒUR") == "l'ete a coeur");
	OK (fold ("ÿ Ç ñ ß") == "y c n s");
	OK (count_words ("L'eau — « Oui, dit-il. » 12") == 6);
	OK (slug ("La clé d'Élise !") == "la-cle-d-elise");
	Novel v; add_chapter (v, 0, -1, "Un"); Scene s; s.text = text_of ("Il vit l’été.\nÉTÉ encore."); add_scene (v, 1, -1, s);
	auto h = search (v, "ete");
	OK (h.size () == 2 && s.text->substr (h[0].at, h[0].len) == "été" && s.text->substr (h[1].at, h[1].len) == "ÉTÉ");
	OK (search (v, "l'ete").size () == 1);
	OK (search (v, "").empty ());
}
static bool same (const Novel &a, const Novel &b)
{
	return export_markdown (a) == export_markdown (b) && scene_ids (a) == scene_ids (b) && a.people.size () == b.people.size () && a.places.size () == b.places.size ();
}
static void disk ()
{
	Novel v; v.title = "Les Vannes: tome 1"; v.author = "A";
	v.parts.push_back (Part ()); v.parts[0].title = "Première partie";
	int c1 = add_chapter (v, 0, -1, "La crue"), c2 = add_chapter (v, 0, -1, "");
	Scene s; s.title = "La [clé] (bis)"; s.summary = "Ligne 1\nligne 2 \\ fin"; s.people = { "Élise", "Marc" }; s.place = "Le quai"; s.state = ST_DONE; s.note = "---";
	s.remarks = { { "yeux => gris", "à voir" }, { "", "scène entière" } }; s.remarks[0].quote = "yeux gris";
	s.text = text_of ("Un paragraphe.\n— Oui.\n\n*Trois*, après un blanc.");
	int a = add_scene (v, c1, -1, s);
	s = Scene (); s.title = "Vide"; int b = add_scene (v, c2, -1, s);
	Sheet p; p.name = "Élise"; p.role = "éclusière"; p.details = { { "Yeux", "Gris" } }; p.text = "Un.\nDeux."; v.people.push_back (p); p.name = "Elise"; v.people.push_back (p);
	Store st; Str d = tmp + "/roman";
	st.opened (d, v); OK (st.save (v));
	Novel w; const char *e = load_novel (d, w);
	OK (!e); if (e) { puts (e); return; }
	OK (same (v, w)); OK (w.title == v.title);
	const Scene *x = scene_at (w, a), *y = scene_at (v, a);
	OK (x->title == y->title && x->summary == y->summary && x->people == y->people && x->state == ST_DONE && *x->text == *y->text && x->note == "---");
	OK (x->remarks.size () == 2 && x->remarks[0].quote == "yeux gris" && x->remarks[1].quote.empty () && x->remarks[1].text == "scène entière");
	OK (w.people[0].details[0].value == "Gris" && w.people[0].text == "Un.\nDeux.");
	// rouvrir et enregistrer sans rien changer n'ecrit rien
	struct stat s0, s1; Str f = d + "/novel.md"; stat (f.c_str (), &s0);
	Store s2; s2.opened (d, w); OK (s2.save (w)); stat (f.c_str (), &s1); OK (s0.st_ino == s1.st_ino);
	// deplacer, renommer, retirer : le fichier retire est garde dans removed/
	move_scene (w, a, 2, 0); scene_at (w, a)->title = "Autre"; remove_scene (w, b); OK (s2.save (w));
	Novel z; OK (!load_novel (d, z)); OK (same (w, z) && scene_at (z, a) && !scene_at (z, b));
	OK (access ((d + "/removed/0002-vide.md").c_str (), F_OK) == 0);
	OK (z.nextId == 3);				// (le numero 2 ne resservira pas)
	// des lignes d'en-tete inconnues restent
	file ("roman/scenes/0001-la-cle-bis.md", "---\ntitle: T\nhumeur: gaie\n---\n\nTexte.\n");
	OK (!load_novel (d, z)); Store s3; s3.opened (d, z); scene_at (z, a)->summary = "r"; OK (s3.save (z));
	Str t; read_file (d + "/scenes/0001-la-cle-bis.md", t); OK (t.find ("humeur: gaie\n") != Str::npos && t.find ("summary: r\n") != Str::npos);
	// un fichier change par un autre programme : sa version est gardee
	file ("roman/scenes/0001-la-cle-bis.md", "---\ntitle: T\n---\n\nAilleurs.\n"); scene_at (z, a)->summary = "q"; OK (s3.save (z));
	read_file (d + "/removed/other-0001-la-cle-bis.md", t); OK (t.find ("Ailleurs.") != Str::npos);
	// une scene manquante : l'ouverture refuse, rien n'est efface
	remove ((d + "/scenes/0001-la-cle-bis.md").c_str ()); OK (load_novel (d, z) != 0);
	OK (load_novel (tmp + "/rien", z) != 0);
	file ("mechant/novel.md", "## A\n\n- [x](../../etc/passwd)\n"); OK (load_novel (tmp + "/mechant", z) != 0);
	// un dossier ou l'on ne peut pas ecrire
	file ("bouche", "x"); Store s4; s4.opened (tmp + "/bouche/r", w); OK (!s4.save (w));
}
static void undo ()
{
	Novel v; add_chapter (v, 0, -1, "Un"); int a = add_scene (v, 1, -1, Scene ()); History h; Spot s = { a, 3 };
	h.mark (v, s); int b = add_scene (v, 1, -1, Scene ()); s.scene = b;
	OK (h.undo (v, s) && s.scene == a && !scene_at (v, b) && v.nextId > b);
	OK (h.redo (v, s) && scene_at (v, b) && !h.can_redo ());
	OK (!move_scene (v, 99, 1, 0) && !move_scene (v, a, 9, 0) && move_scene (v, a, 1, 99) && scene_ids (v).back () == a);
}
static Novel import (std::vector<Str> p, Import &im, const Str &folder = "") { const char *e = read_import (p, folder, im); OK (!e); return e ? Novel () : build_import (im); }
static void imports ()
{
	Import im;
	Novel v = import ({ file ("a.md", "---\nlang: fr\n---\n# Les Vannes\n\nIntro courte.\n\n## La crue\n\nIl _marche_ dans mon_fichier.\nSuite.\n\n- Oui.\n- Non.\n\n***\n\nAprès [le mur](http://x.y/z).\n\n![plan](p.png)\n\n### La clé\n\nFin \\* ici&nbsp;!\n\n## L'aube\n") }, im);
	OK (im.rule[LK_H1] == RO_TITLE && im.rule[LK_H2] == RO_CHAPTER && im.rule[LK_H3] == RO_SCENE);
	OK (v.title == "Les Vannes" && chapter_count (v) == 3);
	OK (im.links == 1 && im.count[LK_IMAGE] == 1);
	Chapter &c = *chapter_at (v, 2);
	OK (c.title == "La crue" && c.scenes.size () == 3 && c.scenes[2].title == "La clé");
	OK (*c.scenes[0].text == "Il *marche* dans mon_fichier. Suite.\n— Oui.\n— Non." || *c.scenes[0].text == "Il *marche* dans mon_fichier.\nSuite.\n— Oui.\n— Non.");
	OK (*c.scenes[1].text == "Après le mur." && c.scenes[1].note.find ("http://x.y/z") != Str::npos && c.scenes[1].note.find ("p.png") != Str::npos);
	OK (*c.scenes[2].text == "Fin \\* ici\xC2\xA0!");
	OK (chapter_at (v, 3)->scenes.size () == 1);
	// corriger une regle : les ### deviennent du texte
	im.rule[LK_H3] = RO_TEXT; Novel r = build_import (im); OK (chapter_at (r, 2)->scenes.size () == 2 && chapter_at (r, 2)->scenes[1].text->find ("**La clé**") != Str::npos);
	// un .txt de Windows, lignes coupees, « Chapitre N »
	Str l; for (int i = 0; i < 6; i++) l += "Une ligne de texte coup\xE9" "e vers soixante-dix caract\xE8res pour l'essai,\r\n";
	v = import ({ file ("b.txt", "Chapitre 1\r\n\r\n" + l + "\r\nDeuxi\xE8me * paragraphe.\r\n\r\nCHAPITRE II : La nuit\r\n\r\nFin.\r\n") }, im);
	OK (chapter_count (v) == 2 && chapter_at (v, 2)->title == "CHAPITRE II : La nuit" && v.title == "b");
	OK (split (*chapter_at (v, 1)->scenes[0].text, '\n').size () == 2 && chapter_at (v, 1)->scenes[0].text->find ("coupée") != Str::npos && chapter_at (v, 1)->scenes[0].text->find ("\\*") != Str::npos);
	// un fichier par chapitre, 2 avant 10
	file ("livre/Chapitre 10.md", "Dix."); file ("livre/Chapitre 2.md", "Deux."); file ("livre/x.png", "");
	std::vector<Str> p; list_folder (tmp + "/livre", p); OK (p.size () == 2);
	v = import (p, im, tmp + "/livre"); OK (v.title == "livre" && chapter_count (v) == 2 && chapter_at (v, 1)->title == "Chapitre 2" && *chapter_at (v, 2)->scenes[0].text == "Dix.");
	// parties : plusieurs # et leurs ##
	v = import ({ file ("c.md", "# Un\n## A\nx\n## B\ny\n# Deux\n## C\nz\n") }, im); OK (v.parts.size () == 2 && v.parts[1].title == "Deux" && chapter_count (v) == 3);
	{ Novel m; m.parts.push_back (Part ()); m.parts.push_back (Part ()); m.parts[1].title = "II";
	  for (int i = 0; i < 3; i++) { add_chapter (m, 0, -1, Str (1, (char) ('A' + i))); Scene s; s.title = Str (1, (char) ('a' + i)); add_scene (m, i + 1, -1, s); }
	  auto order = [&] { Str o; for (const Part &p : m.parts) { for (const Chapter &c : p.chapters) o += c.title; o += '|'; } return o; };
	  OK (move_chapter (m, 1, 0, 1) && order () == "BAC||"); OK (move_chapter (m, 3, 0, 0) && order () == "CBA||");
	  OK (move_chapter (m, 2, 1, 0) && order () == "CA|B|"); OK (move_chapter (m, 1, 1, 1) && order () == "A|BC|" && scene_ids (m).size () == 3);
	  OK (!move_chapter (m, 4, 0, 0) && !move_chapter (m, 1, 2, 0) && order () == "A|BC|"); }
	{ Import bi; Str many = "# T\n"; for (int k = 0; k < 20; k++) many += "\n## C" + std::to_string (k) + "\n\nTexte " + std::to_string (k) + ".\n"; Novel w = import ({ file ("m.md", many) }, bi), r;
	  Str d = tmp + "/lots"; Store st; st.opened (d, w); int turns = 0; do { OK (st.save (w, 8)); turns++; Str p; OK (st.more != read_file (d + "/novel.md", p)); } while (st.more && turns < 9);
	  OK (turns == 3); OK (!load_novel (d, r) && scene_ids (r).size () == 20 && novel_words (r) == novel_words (w)); }
	Str big = "# T\n"; for (int k = 0; k < 3; k++) big += "\n## Chapitre " + std::to_string (k + 1) + "\n\n### Scène 1\n\nA.\n\n### Scène 2\n\nB.\n";
	v = import ({ file ("g.md", big) }, im); OK (v.title == "T" && v.parts.size () == 1 && chapter_count (v) == 3 && scene_ids (v).size () == 6);
	v = import ({ file ("h.md", "# Chapitre 1\n## a\nx\n## b\ny\n# Chapitre 2\n## c\nz\n## d\nt\n") }, im); OK (chapter_count (v) == 2 && scene_ids (v).size () == 4);
	v = import ({ file ("d.md", "Juste du texte.") }, im); OK (chapter_count (v) == 1 && *chapter_at (v, 1)->scenes[0].text == "Juste du texte.");
	v = import ({ file ("vide.md", "") }, im); OK (scene_ids (v).size () == 1);
	OK (read_import ({ file ("z.md", Str ("a\0b", 3)) }, "", im) != 0); OK (read_import ({}, "", im) != 0); OK (read_import ({ tmp + "/absent.md" }, "", im) != 0);
	// aller-retour : le roman exporte se reimporte pareil
	Novel w = import ({ file ("e.md", "# T\n\n## Un\n\nA.\n\n***\n\nB.\n\n## Deux\n\nC.\n") }, im), z = import ({ file ("f.md", export_markdown (w)) }, im);
	OK (export_markdown (w) == export_markdown (z) && scene_ids (z).size () == 3);
}
static bool call (Tools &t, const char *name, const char *args, Str *out = 0)
{
	json::Doc d; OK (d.parse (args)); Str s; bool r = t.call (name, d.root (), s); json::Doc e; if (r) OK (e.parse (s.c_str ())); if (out) *out = s; return r;
}
static Novel sample (int &a)
{
	Novel v; v.title = "Les Vannes"; add_chapter (v, 0, -1, "La crue"); add_chapter (v, 0, -1, "L'aube"); Scene s; s.title = "La clé";
	s.text = text_of ("Élise ouvrit la porte.\nSes yeux gris cherchaient l’eau.\nLe quai était vide."); a = add_scene (v, 1, -1, s); add_scene (v, 2, -1, Scene ()); return v;
}
static void tools ()
{
	int a, marks = 0; Novel v = sample (a); Tools t; t.novel = &v; Novel atMark; Str o;
	t.before = [&] { marks++; atMark = v; }; int seen = 0; size_t sAt = 0; t.show = [&] (int s, size_t p, size_t) { seen = s; sAt = p; };
	t.turn (true);
	OK (call (t, "get_outline", "{}", &o) && o.find ("La clé") != Str::npos);
	OK (call (t, "get_scene", "{\"scene\":1,\"from\":2,\"to\":2}", &o) && o.find ("2| Ses yeux") != Str::npos && o.find ("1| ") == Str::npos);
	OK (call (t, "search", "{\"query\":\"YEUX\"}", &o) && o.find ("\"paragraph\":2") != Str::npos);
	OK (!call (t, "replace_text", "{\"scene\":1,\"old\":\"absent\",\"new\":\"x\"}") && !marks);
	OK (!call (t, "replace_text", "{\"scene\":1,\"old\":\"i\",\"new\":\"x\"}", &o) && o.find ("times") != Str::npos);
	OK (call (t, "replace_text", "{\"scene\":1,\"old\":\"cherchaient l'eau\",\"new\":\"fixaient l’eau\"}") && marks == 1 && seen == a);
	OK (scene_at (v, a)->text->find ("gris fixaient l’eau.") != Str::npos && scene_at (atMark, a)->text->find ("cherchaient") != Str::npos);
	OK (call (t, "replace_text", "{\"scene\":1,\"old\":\"Le quai était vide.\",\"new\":\"\"}") && split (*scene_at (v, a)->text, '\n').size () == 2 && marks == 1);
	OK (call (t, "insert_text", "{\"scene\":1,\"text\":\"Avant.\\n\\nPuis.\",\"after_paragraph\":1}") && split (*scene_at (v, a)->text, '\n')[2] == "Puis.");
	OK (call (t, "insert_text", "{\"scene\":1,\"text\":\"Début\",\"after_paragraph\":0}") && call (t, "insert_text", "{\"scene\":1,\"text\":\"Fin\"}") && split (*scene_at (v, a)->text, '\n').back () == "Fin");
	OK (!call (t, "insert_text", "{\"scene\":1,\"text\":\"x\",\"after_paragraph\":99}"));
	OK (call (t, "insert_text", "{\"scene\":2,\"text\":\"Neuf\"}") && *scene_at (v, 2)->text == "Neuf" && scene_at (v, 2)->state == ST_DRAFT);
	OK (call (t, "update_scene", "{\"scene\":1,\"summary\":\"S\",\"people\":[\"Élise\"],\"state\":\"done\"}") && scene_at (v, a)->people.size () == 1);
	OK (!call (t, "update_scene", "{\"scene\":1,\"title\":\"perdu\",\"state\":\"zut\"}") && scene_at (v, a)->title == "La clé");
	OK (call (t, "add_chapter", "{\"title\":\"Entre\",\"after\":1}", &o) && chapter_at (v, 2)->title == "Entre" && chapter_count (v) == 3);
	OK (call (t, "add_chapter", "{\"title\":\"Avant\",\"after\":0}") && chapter_at (v, 1)->title == "Avant");
	OK (call (t, "add_scene", "{\"chapter\":1,\"title\":\"X\",\"position\":1}") && !call (t, "add_scene", "{\"chapter\":9,\"title\":\"X\"}"));
	OK (call (t, "move_scene", "{\"scene\":1,\"chapter\":1,\"position\":1}") && chapter_at (v, 1)->scenes[0].id == a);
	OK (call (t, "set_person", "{\"name\":\"Élise\",\"role\":\"éclusière\",\"details\":[{\"key\":\"Yeux\",\"value\":\"Gris\"}]}") && call (t, "set_person", "{\"name\":\"elise\",\"details\":[{\"key\":\"yeux\",\"value\":\"Verts\"}]}") && v.people.size () == 1 && v.people[0].details.size () == 1 && v.people[0].details[0].value == "Verts");
	OK (call (t, "get_people", "{}", &o) && o.find ("[1]") != Str::npos); OK (call (t, "get_places", "{}") && call (t, "get_selection", "{}"));
	OK (call (t, "add_remark", "{\"scene\":1,\"quote\":\"yeux gris\",\"text\":\"à voir\"}") && !call (t, "add_remark", "{\"scene\":1,\"quote\":\"nulle part\",\"text\":\"x\"}") && call (t, "remove_remark", "{\"scene\":1,\"index\":1}") && !call (t, "remove_remark", "{\"scene\":1,\"index\":1}"));
	OK (call (t, "delete_scene", "{\"scene\":2}") && !scene_at (v, 2)); OK (!call (t, "rm", "{}") && !call (t, "get_scene", "{}"));
	OK (marks == 1); t.turn (false); t.turn (true); OK (call (t, "rename_chapter", "{\"chapter\":1,\"title\":\"R\"}") && marks == 2);
	json::Writer w (false); t.list (w); json::Doc d; OK (d.parse (w.data ())); OK (d.root ()[18]["name"].asStr (0) && d.root ()[18]["inputSchema"]["type"].asStr (0));
}
static void refs ()
{
	int a; Novel v = sample (a); const Str &t = *scene_at (v, a)->text; size_t p = t.find ("Ses yeux gris"), at, len;
	Ref r; r.scene = a; r.at = p; r.text = "Ses yeux gris"; OK (ref_place (v, r, &at, &len) && at == p);
	Str s = build_prompt (v, { r }, "Trop long ?", a, ""); OK (s.find ("paragraphe 2") != Str::npos && s.find ("<passage>\nSes yeux gris\n</passage>") != Str::npos && s.find ("Trop long ?") != Str::npos);
	scene_at (v, a)->text = text_of ("Avant.\n" + t); OK (ref_place (v, r, &at, &len) && at == p + 7);		// (il suit le texte)
	scene_at (v, a)->text = text_of ("Tout autre."); OK (!ref_place (v, r, &at, &len) && build_prompt (v, { r }, "", a, "").find ("a change") != Str::npos);
	OK (ref_label (v, r) == "La clé : Ses yeux gris");
	s = build_prompt (v, {}, "M", a, "sel"); OK (s.find ("<passage>\nsel") != Str::npos);
}
static int ten (const char *s, int n, int) { int k = 0; for (int i = 0; i < n; i++) if (((unsigned char) s[i] & 0xC0) != 0x80) k += 10; return k; }
static void page ()
{
	Page p; p.measure = ten; p.width = 200; p.indent = 20;
	p.set ("Un deux trois quatre cinq.\n— *Été* fini\n");
	OK (p.paras.size () == 3 && p.paras[0].rows.size () == 2 && p.rows () == 4);		// « Un deux trois quatre » = 20
	OK (p.paras[0].rows[0].b == 21 && p.paras[1].rows[0].x == 20);
	int x, r; p.where (21, &x, &r); OK (x == 0 && r == 1); OK (p.hit (0, 1) == 21 && p.hit (9999, 0) == 20 && p.hit (52, 0) == 5);
	OK (!p.paras[1].marks); size_t e = p.text.find ("Été"); p.where (e, &x, &r); OK (x == 40 && r == 2);	// (marques cachees)
	p.go (e, false); OK (p.paras[1].marks && !p.paras[0].marks); p.where (e, &x, &r); OK (x == 50);
	p.go (0, false); p.end (false); OK (p.caret == 20); p.right (false, false); OK (p.caret == 21); p.vertical (1, false); OK (p.caret == p.paras[1].at || p.caret > 21); p.vertical (-9, false); OK (p.caret == 0);
	p.vertical (99, false); OK (p.caret == p.text.size ()); p.left (true, false); OK (p.text.substr (p.caret) == "fini\n");
	p.word_at (e + 1); OK (p.selection () == "Été"); p.toggle ("*"); OK (p.text.find ("— Été fini") != Str::npos && p.selection () == "Été"); p.toggle ("**"); OK (p.selection () == "**Été**"); p.toggle ("**"); OK (p.selection () == "Été");
	p.erase (false, false); OK (p.text.find ("—  fini") != Str::npos); p.go (0, false); OK (!p.erase (false, false) && p.erase (true, true) && p.text.compare (0, 4, "deux") == 0);
	p.para_at (2); OK (p.selection () == "deux trois quatre cinq."); p.insert ("a\nb"); OK (p.text.compare (0, 4, "a\nb\n") == 0 && p.caret == 3);
	int x0, x1; p.go (0, false); p.go (3, true); p.range (p.from (), p.to (), 0, &x0, &x1); OK (x0 == 0 && x1 == 18); p.range (p.from (), p.to (), 1, &x0, &x1); OK (x0 == 20 && x1 == 30);
	p.set ("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"); OK (p.rows () == 3); p.set (""); OK (p.rows () == 1 && p.hit (5, 0) == 0); p.vertical (1, false); p.erase (true, false); p.insert ("é"); OK (p.caret == 2);
	// au hasard : la mise en lignes par morceaux vaut celle refaite en entier, chaque place se retrouve
	unsigned seed = 7; auto rnd = [&] (unsigned n) { seed = seed * 1103515245 + 12345; return (seed >> 8) % n; };
	static const char *const W[] = { "mot ", "é", "*", "**", "\n", "\\*", "long-mot-qui-depasse-la-ligne ", " ", "— " };
	int wrong = 0;
	for (int i = 0; i < 3000; i++)
	{
		size_t at = rnd ((unsigned) p.text.size () + 1); while (at && at < p.text.size () && ((unsigned char) p.text[at] & 0xC0) == 0x80) at--;
		p.go (at, rnd (4) == 0);
		switch (rnd (6)) { case 0: p.erase (rnd (2), rnd (2)); break; case 1: p.toggle (rnd (2) ? "*" : "**"); break; case 2: p.vertical ((int) rnd (7) - 3, rnd (2)); break; default: p.insert (W[rnd (9)]); }
		if (p.text.size () > 600) { p.go (0, false); p.go (400, true); p.erase (true, false); }
		Page q; q.measure = ten; q.width = p.width; q.indent = p.indent; q.text = p.text; q.caret = p.caret; q.anchor = p.anchor; q.layout ();
		if (q.rows () != p.rows () || p.caret > p.text.size () || (p.caret < p.text.size () && ((unsigned char) p.text[p.caret] & 0xC0) == 0x80)) wrong++;
		for (size_t k = 0; k < p.paras.size (); k++) { const Para &a = p.paras[k], &b = q.paras[k]; if (a.at != b.at || a.row != b.row || a.rows.size () != b.rows.size ()) wrong++; int c = 0; for (auto &row : a.rows) { if (row.a != c) wrong++; c = row.b; } if (c != (int) a.s.size ()) wrong++; }
		p.where (p.caret, &x, &r); int x2, r2; p.where (p.hit (x, r), &x2, &r2); if (x2 != x || r2 != r) wrong++;
	}
	OK (!wrong);
}
static bool wait (copilot::Session &s) { for (int i = 0; i < 500 && s.busy; i++) { s.tick (); usleep (10000); } return !s.busy; }
static void talk ()
{
	int a, marks = 0; Novel v = sample (a); Tools t; t.novel = &v; History h; Spot sp = { a, 0 }; t.before = [&] { marks++; h.mark (v, sp); };
	copilot::Session s (t); Ref r; r.scene = a; r.text = "Ses yeux gris";
	OK (s.send ("Verts", build_prompt (v, { r }, "Verts, plutôt.", a, ""), { ref_label (v, r) })); OK (!s.send ("x", "x", {})); OK (wait (s));
	OK (scene_at (v, a)->text->find ("Ses yeux verts") != Str::npos && scene_at (v, a)->remarks.size () == 1 && marks == 1);
	int tools = 0, wrong = 0; Str ai; for (auto &m : s.msgs) { if (m.role == copilot::TOOL) { tools++; wrong += m.text[0] == '!'; } if (m.role == copilot::AI) ai += m.text; if (m.role == copilot::ERROR) puts (m.text.c_str ()); }
	OK (tools == 4 && wrong == 1 && ai.find ("**verts**") != Str::npos && ai.find ("**verts**") == ai.rfind ("**verts**"));
	OK (h.undo (v, sp) && scene_at (v, a)->text->find ("gris") != Str::npos && scene_at (v, a)->remarks.empty ());
	OK (s.send ("q", "combien ?", {})); OK (wait (s) && s.msgs.back ().text.find ("mots") != Str::npos);
	OK (s.send ("l", "LENT", {})); for (int i = 0; i < 20; i++) { s.tick (); usleep (10000); } s.interrupt (); OK (wait (s) && s.msgs.back ().role == copilot::INFO);
	OK (s.send ("c", "CONNEXION", {})); OK (wait (s) && s.msgs.back ().role == copilot::ERROR && s.msgs.back ().text.find ("terminal") != Str::npos);
	OK (s.send ("p", "PANNE", {})); OK (wait (s) && s.msgs.back ().text.find ("plus de place") != Str::npos);
	OK (s.send ("r", "encore", {})); OK (wait (s) && s.msgs.back ().role == copilot::AI);
	s.reset (); OK (s.msgs.empty () && !s.busy);
	setenv ("CLAUDECODE_CLI", "/nulle/part", 1); OK (!s.send ("a", "a", {}) || (wait (s) && true)); OK (s.msgs.back ().role == copilot::ERROR && s.msgs.back ().text.find ("claude-code") != Str::npos);
}
int main (int, char **v)
{
	tmp = v[1];
	text (); disk (); undo (); imports (); tools (); refs (); page (); talk ();
	printf ("%d controles, %d echecs\n", n, bad);
	return bad != 0;
}
