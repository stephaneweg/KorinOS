// Banc de Manuscrit sur le PC : modele, dossier, import, outils du copilote, conversation (tools/manuscript/check.sh)
#include "import.h"
#include "origin.h"
#include "git.h"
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
	im.rule[LK_H3] = RO_TEXT; Novel r = build_import (im); OK (chapter_at (r, 2)->scenes.size () == 2 && chapter_at (r, 2)->scenes[1].text->find ("#### La clé") != Str::npos);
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
	// ---- plusieurs tomes : des dossiers, imbriques
	auto from = [&] (const Str &d) { std::vector<Str> q; list_folder (tmp + "/" + d, q); return import (q, im, tmp + "/" + d); };
	auto shape = [&] (const Novel &m) { Str o; for (const Part &q : m.parts) { if (q.opens) o += "[" + q.book + "]"; if (!q.title.empty ()) o += "(" + q.title + ")"; for (const Chapter &c : q.chapters) { o += c.title + ":" + std::to_string (c.scenes.size ()) + ";"; } } return o; };
	#define SHAPE(m, want) { Str is = shape (m); if (is != want) printf ("     %s\n", is.c_str ()); OK (is == want); }
	file ("saga/README.md", "# La saga du fleuve\n\nLe dépôt."); file ("saga/.git/x.md", "non");
	file ("saga/tome-1-les-vannes/00-titre.md", "# Tome 1 : Les Vannes\n"); file ("saga/tome-1-les-vannes/02-la-crue.md", "# La crue\n\nEau.\n\n***\n\nBoue.\n"); file ("saga/tome-1-les-vannes/01-l-aube.md", "# L'aube\n\nJour.\n");
	file ("saga/tome-2/01.md", "# Reprise\n\nOui.\n"); file ("saga/tome-10/fin.md", "Rien d'autre.\n");
	file ("saga/personnages/hana.md", "# Hana Korr\n\nLa cadette.\n\n- têtue\n"); file ("saga/lieux/ecluse.md", "Au nord.\n"); file ("saga/notes/idees.md", "secret");
	v = from ("saga"); SHAPE (v, "[Les Vannes]L'aube:1;La crue:2;[]Reprise:1;[Tome 10]Fin:1;");
	OK (v.title == "La saga du fleuve" && v.people.size () == 1 && v.people[0].name == "Hana Korr" && v.people[0].text.find ("têtue") != Str::npos && v.places.size () == 1 && v.places[0].name == "Ecluse");
	OK (chapter_shown (v, 1, 0) == 1 && chapter_number (v, 1, 0) == 3 && book_number (v, 2) == 3 && !part_shown (v, 1));
	OK (search (v, "secret").empty () && search (v, "Le dépôt").empty ());
	for (Source &f : im.files) if (f.name == "idees.md") f.use = US_TEXT;
	tally (im); OK (search (build_import (im), "secret").size () == 1);
	Novel saga = v;
	{ // le dossier, relu ; les tomes que l'on deplace, joint, coupe
		Store st; Str d = tmp + "/saga.out"; st.opened (d, v); OK (st.save (v));
		Novel b; OK (!load_novel (d, b)); SHAPE (b, shape (v)); OK (b.parts[0].opens && b.people.size () == 1);
		OK (move_book (b, 2, -1)); SHAPE (b, "[Les Vannes]L'aube:1;La crue:2;[Tome 10]Fin:1;[]Reprise:1;"); OK (!move_book (b, 0, -1) && !move_book (b, 2, 1) && move_book (b, 0, 1) && b.parts[0].opens);
		OK (move_book (b, 1, -1)); OK (join_book (b, 1)); SHAPE (b, "[Les Vannes]L'aube:1;La crue:2;Fin:1;[]Reprise:1;"); OK (b.parts.size () == 2 && !join_book (b, 0));
		start_book (b, 0, 2, "Deux"); SHAPE (b, "[Les Vannes]L'aube:1;La crue:2;[Deux]Fin:1;[]Reprise:1;");
		b.parts[0].book = ""; join_book (b, 1); join_book (b, 1); OK (!has_books (b)); SHAPE (b, "L'aube:1;La crue:2;Fin:1;Reprise:1;");
		start_book (b, 0, 1, "Suite"); OK (has_books (b) && b.parts.size () == 2 && b.parts[0].book.empty ());
		Store s2; s2.opened (tmp + "/n2", b); s2.save (b); Novel c; OK (!load_novel (tmp + "/n2", c)); SHAPE (c, "[]L'aube:1;[Suite]La crue:2;Fin:1;Reprise:1;");
	}
	file ("one.md", export_markdown (saga)); v = import ({ tmp + "/one.md" }, im); SHAPE (v, "[Les Vannes]L'aube:1;La crue:2;[]Reprise:1;[Tome 10]Fin:1;"); OK (v.title == saga.title);
	file ("r/Livre I/1.md", "a"); file ("r/Livre V/1.md", "e"); file ("r/Livre IX/1.md", "i"); file ("r/Livre IV/1.md", "d"); v = from ("r"); SHAPE (v, "[]1:1;[Livre IV]1:1;[Livre V]1:1;[Livre IX]1:1;");
	// un fichier par tome
	file ("t/tome1.md", "# Les Vannes\n## Un\na\n## Deux\nb\n"); file ("t/tome2.md", "# La Brèche\n## Un\nc\n"); v = from ("t"); SHAPE (v, "[Les Vannes]Un:1;Deux:1;[La Brèche]Un:1;");
	file ("u/Tome 1.md", "# Un\na\n# Deux\nb\n"); file ("u/Tome 2 - La Brèche.md", "# Un\nc\n# Deux\nd\n"); v = from ("u"); SHAPE (v, "[]Un:1;Deux:1;[La Brèche]Un:1;Deux:1;");
	// tome / partie / chapitre / scene.md ; des dossiers sans nom parlant ; un seul dossier ne dit rien
	file ("w/Livre I/Partie 1/Chapitre 1/a.md", "x"); file ("w/Livre I/Partie 1/Chapitre 1/b.md", "# La clé\n\ny"); file ("w/Livre I/Partie 2/Chapitre 2/a.md", "z"); file ("w/Livre II/Partie 1/Chapitre 1/a.md", "t");
	v = from ("w"); SHAPE (v, "[](Partie 1)Chapitre 1:2;(Partie 2)Chapitre 2:1;[](Partie 1)Chapitre 1:1;"); OK (chapter_at (v, 1)->scenes[1].title == "La clé" && chapter_at (v, 1)->scenes[0].title == "A");
	file ("x/manuscrit/les-vannes/1.md", "x"); file ("x/manuscrit/les-vannes/2.md", "x"); file ("x/manuscrit/la-breche/1.md", "y"); v = from ("x"); OK (im.dirRule[0] == RO_SKIP && im.dirRule[1] == RO_BOOK); SHAPE (v, "[La breche]1:1;[Les vannes]1:1;2:1;");
	im.dirRule[1] = RO_PART; SHAPE (build_import (im), "(La breche)1:1;(Les vannes)1:1;2:1;"); im.dirRule[1] = RO_SKIP; SHAPE (build_import (im), "1:1;1:1;2:1;");
	// un seul fichier, avec ses tomes
	v = import ({ file ("k.md", "# T\n## Tome 1 : A\n### Un\na\n### Deux\nb\n## Tome 2 : B\n### Un\nc\n") }, im); SHAPE (v, "[A]Un:1;Deux:1;[B]Un:1;"); OK (v.title == "T");
	v = import ({ file ("k2.md", "# Tome 1\n## Partie 1\n### Chapitre 1\na\n# Tome 2\n## Partie 1\n### Chapitre 1\nb\n") }, im); SHAPE (v, "[](Partie 1)Chapitre 1:1;[](Partie 1)Chapitre 1:1;");
	{ Tools t; t.novel = &saga; Str out; json::Doc d; d.parse ("{}"); OK (t.call ("get_outline", d.root (), out) && out.find ("\"book_title\":\"Les Vannes\"") != Str::npos && out.find ("\"number_in_book\":1") != Str::npos);
	  Ref r; r.kind = RF_CHAPTER; r.scene = 3; OK (ref_label (saga, r) == "T2, 1. Reprise"); Str p = build_prompt (saga, { r }, "x", 0, ""); OK (p.find ("chapitre 3 (pour l'auteur : T2, 1. Reprise)") != Str::npos); }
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
static Str shape (const char *md) { Shape l; parse_line (md, l); Str o = std::to_string (l.kind) + "/" + l.s + "/"; for (char c : l.st) o += (char) ('0' + c); return o; }
static Str again (const char *md) { Shape l; parse_line (md, l); return write_line (l.kind, is_list (l.kind) ? l.indent / 4 : l.depth, l.num, l.s, l.st); }
static void lines ()
{
	OK (shape ("a *b* **c** ~~d~~ ***e***") == "0/a b c d e/001020403"); OK (shape ("2 * 3 * 4") == "0/2 * 3 * 4/000000000"); OK (shape ("*a* *b*") == "0/a b/111");
	OK (shape ("\\*a\\* **b") == "0/*a* **b/0000000"); OK (shape ("**** x") == "0/**** x/000000"); OK (shape ("**a*b*c**") == "0/abc/232"); OK (shape ("*a***b**") == "0/ab/12");
	OK (shape ("#### Titre") == "1/Titre/00000" && shape ("#hashtag")[0] == '0' && shape ("> oui") == "2/oui/000" && shape ("- a") == "3/a/0" && shape ("    - a") == "3/a/0" && shape ("12. a") == "4/a/0" && shape ("1914. a")[0] == '0' && shape ("***") == "5//" && shape ("- - -") == "5//" && shape ("-- a")[0] == '0' && shape ("1.5 a")[0] == '0');
	for (const char *m : { "a *b* **c** ~~d~~ ***e***", "\\- a", "1\\. a", "\\# a", "\\> a", "\\---", "> \\> a", "- \\- -", "#### # a", "    - a", "3. *a*", "\\*", "a \\\\ b", "l'*été* — « **oui** »", "> > a", "- " }) { Str r = again (m); Shape x, y; parse_line (m, x); parse_line (r, y); OK (x.s == y.s && x.st == y.st && x.kind == y.kind); OK (again (r.c_str ()) == r); }
	OK (again ("- a") == "- a" && again ("- - -") == "***" && plain_text ("- a **b**\n\n> c") == "a b\n\nc");
	size_t a, l; Str m = "- un **mot *de* plus** ici\nfin"; OK (find_bare (m, "mot de plus", &a, &l) && m.substr (a, l) == "mot *de* plus"); OK (find_bare (m, "un mot **de", &a, &l) && m.substr (a, l) == "un **mot *de"); OK (find_bare (m, "ici\nfin", &a, &l) && a == m.find ("ici")); OK (!find_bare (m, "rien", &a, &l) && !find_bare (m, "", &a, &l));
}
static void page ()
{
	{ Page z; OK (z.kind_now () == BK_TEXT && !z.style_now () && !z.md_at (0) && !z.at_md (0)); }
	Page p; p.measure = ten; p.width = 200; p.indent = 20; p.step = 30;
	p.set ("Un deux trois quatre cinq.\n— *Été* fini\n");
	OK (p.paras.size () == 3 && p.paras[0].rows.size () == 2 && p.rows () == 4);		// « Un deux trois quatre » = 20
	OK (p.paras[0].rows[0].b == 21 && p.paras[1].rows[0].x == 20);
	int x, r; p.where (21, &x, &r); OK (x == 0 && r == 1); OK (p.hit (0, 1) == 21 && p.hit (9999, 0) == 20 && p.hit (52, 0) == 5);
	// jamais de signes, ou que soit le curseur
	size_t e = p.text.find ("Été"); OK (p.text == "Un deux trois quatre cinq.\n— Été fini\n"); p.where (e, &x, &r); OK (x == 40 && r == 2); p.go (e, false); p.where (e, &x, &r); OK (x == 40);
	size_t me = p.md.find ("*Été*"); OK (p.at_md (me) == e && p.at_md (me + 1) == e && p.at_md (me + 7) == e + 5 && p.md_at (e) == me && p.md_at (e + 5, true) == me + 7);
	p.go (e + 5, true); OK (p.selection_md () == "*Été*" && p.style_now () == PS_ITALIC); p.toggle (PS_ITALIC); OK (p.md.find ("— Été fini") != Str::npos); p.toggle (PS_BOLD); OK (p.md.find ("— **Été** fini") != Str::npos && p.selection () == "Été"); p.toggle (PS_BOLD); p.toggle (PS_ITALIC);
	p.go (0, false); p.end (false); OK (p.caret == 20); p.right (false, false); OK (p.caret == 21); p.vertical (1, false); OK (p.caret == p.paras[1].at || p.caret > 21); p.vertical (-9, false); OK (p.caret == 0);
	p.vertical (99, false); OK (p.caret == p.text.size ()); p.left (true, false); OK (p.text.substr (p.caret) == "fini\n");
	p.word_at (e + 1); OK (p.selection () == "Été"); p.erase (false, false); OK (p.md.find ("—  fini") != Str::npos); p.go (0, false); OK (!p.erase (false, false) && p.erase (true, true) && p.text.compare (0, 4, "deux") == 0);
	p.para_at (2); OK (p.selection () == "deux trois quatre cinq."); p.insert ("a\nb"); OK (p.text.compare (0, 4, "a\nb\n") == 0 && p.caret == 3);
	int x0, x1; p.go (0, false); p.go (3, true); p.range (p.from (), p.to (), 0, &x0, &x1); OK (x0 == 0 && x1 == 18); p.range (p.from (), p.to (), 1, &x0, &x1); OK (x0 == 20 && x1 == 30);
	p.set ("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"); OK (p.rows () == 3); p.set (""); OK (p.rows () == 1 && p.hit (5, 0) == 0); p.vertical (1, false); p.erase (true, false); p.insert ("é"); OK (p.caret == 2);
	auto type = [&] (const char *t) { Str s = t; for (size_t i = 0; i < s.size (); ) { size_t n = utf8_next (s, i); if (s[i] == '\n') p.enter (); else { p.insert (s.substr (i, n - i)); if (strchr (" *~", s[i])) p.shortcut (); } i = n; } };
	auto fresh = [&] (const char *m, size_t at = 0) { p.set (m, at); };
	// taper en gras, avec des espaces
	fresh (""); p.toggle (PS_BOLD); type ("un mot"); p.toggle (PS_BOLD); type (" fin"); OK (p.md == "**un mot** fin"); p.toggle (PS_ITALIC); type (" x"); OK (p.md == "**un mot** fin *x*");
	fresh (""); type ("dit *oui* et **non** 2*3"); OK (p.md == "dit *oui* et **non** 2\\*3" && p.text == "dit oui et non 2*3");
	fresh ("un mot, là"); p.go (4, false); p.toggle (PS_BOLD); OK (p.md == "un **mot**, là" && p.caret == 4 && !p.selected () && p.style_now () == PS_BOLD); p.toggle (PS_BOLD); OK (p.md == "un mot, là"); p.go (6, false); p.toggle (PS_BOLD); OK (p.md == "un mot, là" && p.style_now () == PS_BOLD);
	// les listes
	fresh (""); type ("- a\nb"); OK (p.md == "- a\n- b" && p.text == "a\nb"); OK (p.shift (1)); OK (p.md == "- a\n    - b" && !p.shift (1)); type ("\n"); OK (p.md == "- a\n    - b\n    - "); type ("\n"); OK (p.md == "- a\n    - b\n- "); type ("\nfin"); OK (p.md == "- a\n    - b\nfin");
	fresh ("1. a\n2. b\n3. c"); p.go (1, false); type ("\nz"); OK (p.md == "1. a\n2. z\n3. b\n4. c"); p.go (2, false); OK (p.erase (false, false) && p.md == "1. a\nz\n1. b\n2. c"); p.go (0, false); p.go (p.text.size (), true); p.make (BK_BULLET); OK (p.md == "- a\n- z\n- b\n- c" && p.kind_now () == BK_BULLET); p.make (BK_BULLET); OK (p.md == "a\nz\nb\nc");
	fresh ("5. a\n6. b\n- x\n  - y\n    - z"); OK (p.md == "5. a\n6. b\n- x\n  - y\n    - z" && p.paras[1].num == 6 && p.paras[4].depth == 2); p.go (1, false); type ("!"); OK (p.md == "5. a!\n6. b\n- x\n    - y\n        - z");
	// titres, citations, traits
	fresh ("abc"); p.make (BK_HEAD); OK (p.md == "#### abc"); p.go (3, false); type ("\nsuite"); OK (p.md == "#### abc\nsuite"); p.go (0, false); p.make (BK_HEAD); OK (p.md == "abc\nsuite"); OK (p.shift (1) && p.md == "> abc\nsuite" && p.shift (1) && p.md == ">> abc\nsuite" && p.shift (-1) && p.shift (-1) && !p.shift (-1) && p.md == "abc\nsuite");
	fresh ("a\n***\nb"); OK (p.text == "a\n\nb"); p.go (3, false); OK (p.erase (false, false)); OK (p.md == "a\nb"); fresh ("a\n***\nb"); p.go (2, false); type ("x"); OK (p.md == "a\nx\nb");
	fresh (""); type ("-- oui"); OK (p.md == "-- oui"); fresh (""); p.insert ("- a"); OK (p.md == "\\- a");
	// couper, coller
	fresh ("- a **b**\n1. c\nd"); p.go (0, false); p.go (p.text.size (), true); OK (p.copy (true) == "- a **b**\n1. c\nd" && p.copy (false) == "- a b\n\n1. c\n\nd"); Str c = p.copy (true); fresh ("x"); p.go (1, false); type ("\n"); p.paste (c); OK (p.md == "x\n" + c); p.paste ("*k*"); OK (p.md == "x\n" + c + "*k*");
	fresh ("- abc"); p.go (1, false); p.go (2, true); c = p.copy (true); OK (c == "b"); p.erase (true, false); OK (p.md == "- ac"); p.go (0, false); p.go (2, true); p.erase (true, false); OK (p.md == "");
	fresh ("**a**\n- b\nc"); p.go (0, false); p.go (4, true); p.clear_format (); OK (p.md == "a\nb\nc");
	// un paragraphe que l'on ne touche pas garde sa source
	fresh ("* a\n__x__ [y](z) **q **\nfin"); p.go (p.text.size (), false); type ("."); OK (p.md == "* a\n__x__ [y](z) **q **\nfin.");
	// au hasard : la mise en lignes par morceaux vaut celle refaite en entier, chaque place se retrouve, et md dit la meme page
	unsigned seed = 7; auto rnd = [&] (unsigned n) { seed = seed * 1103515245 + 12345; return (seed >> 8) % n; };
	static const char *const W[] = { "mot ", "é", "*", "**", "\n", "\\", "long-mot-qui-depasse-la-ligne ", " ", "— ", "- ", "1. ", "~~", "#", "> " };
	int wrong = 0;
	for (int i = 0; i < 6000; i++)
	{
		size_t at = rnd ((unsigned) p.text.size () + 1); while (at && at < p.text.size () && ((unsigned char) p.text[at] & 0xC0) == 0x80) at--;
		p.go (at, rnd (4) == 0);
		switch (rnd (12))
		{
		case 0: case 1: p.erase (rnd (2), rnd (2)); break; case 2: p.toggle (1 << rnd (3)); break; case 3: p.vertical ((int) rnd (7) - 3, rnd (2)); break;
		case 4: p.make ((int) rnd (5)); break; case 5: p.shift (rnd (2) ? 1 : -1); break; case 6: p.enter (); break; case 7: { Str k = p.copy (true); p.go (0, false); if (k.size () < 60) p.paste (k); break; }
		case 8: if (!rnd (4)) p.clear_format (); break; default: p.insert (W[rnd (14)]); if (rnd (2)) p.shortcut ();
		}
		if (p.text.size () > 600) { p.go (0, false); p.go (400, true); while (((unsigned char) p.text[p.caret] & 0xC0) == 0x80) p.right (false, true); p.erase (true, false); }
		Page q; q.measure = ten; q.width = p.width; q.indent = p.indent; q.step = p.step; q.set (p.md);
		if (q.text != p.text || q.md != p.md || q.rows () != p.rows () || q.paras.size () != p.paras.size () || p.caret > p.text.size () || (p.caret < p.text.size () && ((unsigned char) p.text[p.caret] & 0xC0) == 0x80)) { if (!wrong++) printf ("     %d :\n%s\n--\n%s\n", i, p.md.c_str (), q.text.c_str ()); break; }
		for (size_t k = 0; k < p.paras.size (); k++) { const Para &a = p.paras[k], &b = q.paras[k]; if (a.at != b.at || a.row != b.row || a.st != b.st || a.kind != b.kind || a.depth != b.depth || a.num != b.num || a.rows.size () != b.rows.size ()) { if (!wrong++) printf ("     %d, paragraphe %d :\n%s\n", i, (int) k, p.md.c_str ()); } int c = 0; for (auto &row : a.rows) { if (row.a != c) wrong++; c = row.b; } if (c != (int) a.s.size ()) wrong++; }
		p.where (p.caret, &x, &r); int x2, r2; p.where (p.hit (x, r), &x2, &r2); if (x2 != x || r2 != r) wrong++;
		if (p.at_md (p.md_at (p.caret)) != p.caret) { if (!wrong++) printf ("     place %d\n%s\n", (int) p.caret, p.md.c_str ()); }
		if (wrong) break;
	}
	OK (!wrong);
}
static void keep_novel (const Str &dir, Novel &v) { Store s; s.opened (dir, v); OK (s.save (v)); }
// ---- le roman et les fichiers du depot
static void put_files (const Str &root, const std::vector<FileChange> &v) { for (auto &c : v) write_file (root + "/" + c.path, c.data); }
static Scene *with (Novel &nv, const char *text) { for (int id : scene_ids (nv)) if (scene_at (nv, id)->text->find (text) != Str::npos) return scene_at (nv, id); return 0; }
static void replace (Scene *s, const Str &a, const Str &b) { Str t = *s->text; size_t k = t.find (a); if (k == Str::npos) { printf ("     absent : %s\n", a.c_str ()); return; } s->text = text_of (t.replace (k, a.size (), b)); }
static void origins ()
{
	Match m = align ({ "a", "b", "c", "d" }, { "x", "a", "c", "y", "d" }); OK (m == (Match { 1, -1, 2, 4 }));
	Str R = tmp + "/orig";
	for (const char *d : { "/.git", "/tome-1", "/tome-2" }) make_dirs (R + d);
	const Str f1 = "---\ntag: x\n---\n# La crue\n\nHana _descend_ vers la berge, sans hâte et sans un mot, puis\nattend au bord, dans le froid, avant le jour qui vient, et\nregarde les barques tourner lentement au bout de leurs chaînes.\n\n- Tu viens ?\n- Non.\n\n![carte](carte.png)\n\nElle lit [le registre](http://x/y) des eaux de la vallée du haut,\ntous les soirs sans faute, puis le referme sans rien en dire.\n\nPersonne ne lui a demandé ce que disent les chiffres, ni pourquoi\nles plus vieux sont à l'encre rouge, ni qui les écrivait avant\nelle, du temps où la vanne du haut se manœuvrait à la main.\n\n***\n\nLe soir.\n\n* farine\n    * grise\n* sel\n\n> cite\n\n#### Au quai\n\nFin.\n";
	const Str f2 = "# Le bief\r\n\r\nDeux.\r\n\r\nTrois.\r\n", f3 = "# L'aube\n\nQuatre.\n";
	auto fresh = [&] { remove_tree (R + "/tome-1"); remove_tree (R + "/tome-2"); make_dirs (R + "/tome-1"); make_dirs (R + "/tome-2"); write_file (R + "/.git/HEAD", "x"); write_file (R + "/README.md", "# Le fleuve\n"); write_file (R + "/tome-1/01-la-crue.md", f1); write_file (R + "/tome-1/02-le-bief.md", f2); write_file (R + "/tome-2/01-l-aube.md", f3); };
	fresh ();
	OK (origin_root (R + "/manuscript") == R && origin_root (R).empty ());
	Novel e; Import im; OK (read_origin (R, e, im));
	Novel nv = build_import (im); nv.rules = pack_rules (im);
	OK (has_books (nv) && chapter_count (nv) == 3 && with (nv, "Tu viens") && with (nv, "Tu viens")->source == "tome-1/01-la-crue.md");
	OK (*with (nv, "farine")->text == "Le soir.\n- farine\n    - grise\n- sel\n> cite\n#### Au quai\nFin.");
	{ Novel k; keep_novel (R + "/manuscript", nv); OK (!load_novel (R + "/manuscript", k) && same (nv, k) && k.rules == nv.rules && with (k, "farine")->source == "tome-1/01-la-crue.md"); nv = k; }
	OK (read_origin (R, nv, im)); int loose = -1; OK (to_files (nv, im, &loose).empty () && loose == 0);
	// un mot change : un paragraphe du fichier, le reste au signe pres
	Novel w = nv; replace (with (w, "Tu viens"), "avant le jour", "bien avant l'aube"); auto v = to_files (w, im);
	OK (v.size () == 1 && v[0].paras == 1 && v[0].path == "tome-1/01-la-crue.md" && !v[0].fresh);
	OK (v[0].data == "---\ntag: x\n---\n# La crue\n\nHana *descend* vers la berge, sans hâte et sans un mot, puis\nattend au bord, dans le froid, bien avant l'aube qui vient, et\nregarde les barques tourner lentement au bout de leurs chaînes.\n" + f1.substr (f1.find ("\n- Tu viens")));
	// un lien, un dialogue, une liste, un titre, une coupure
	w = nv; Scene *s = with (w, "Tu viens"); replace (s, "Non.", "Oui.\n— Bien."); replace (s, "tous les soirs", "chaque soir"); replace (with (w, "farine"), "- sel", "- sel\n- **poivre**"); replace (with (w, "farine"), "Fin.", "");
	w.parts[0].chapters[1].title = "Le grand bief"; replace (with (w, "Deux."), "Trois.", "Trois et demi."); v = to_files (w, im); OK (v.size () == 2);
	if (v.size () == 2) { const Str &d = v[0].data; OK (d.find ("- Tu viens ?\n- Oui.\n- Bien.\n\n![carte](carte.png)\n") != Str::npos); OK (d.find ("[le registre](http://x/y)") != Str::npos && d.find ("\nchaque soir sans") != Str::npos); OK (d.find ("* sel\n* **poivre**\n\n> cite\n\n#### Au quai\n") != Str::npos && d.find ("Fin.") == Str::npos); OK (v[1].data == "# Le grand bief\r\n\r\nDeux.\r\n\r\nTrois et demi.\r\n"); }
	put_files (R, v); { Import i2; OK (read_origin (R, w, i2)); OK (to_files (w, i2).empty ()); }
	// une scene, un chapitre de plus ; une scene de moins
	fresh (); w = nv; Scene t; t.text = text_of ("Neuve."); add_scene (w, 1, 1, t); add_chapter (w, 0, 1, "La clé"); t.text = text_of ("Une clé.\n— Oui."); add_scene (w, 2, 0, t); remove_scene (w, with (w, "farine")->id);
	v = to_files (w, im, &loose); OK (v.size () == 2 && loose == 0);
	if (v.size () == 2) { OK (v[0].data.find ("à la main.\n\n***\n\nNeuve.\n") != Str::npos && v[0].data.find ("farine") == Str::npos); OK (v[1].fresh && v[1].path == "tome-1/01b-la-cle.md" && v[1].data == "# La clé\n\nUne clé.\n\n— Oui.\n"); }
	put_files (R, v); { Import i2; OK (read_origin (R, w, i2)); Novel k = build_import (i2); OK (chapter_count (k) == 4 && k.parts[0].chapters[1].title == "La clé" && to_files (w, i2).empty ()); }
	// un roman importe par l'app d'avant : relie par son texte, mis aux formes d'aujourd'hui, ses changements gardes
	fresh (); for (int form = 1; form <= 2; form++)
	{
		im.form = form; Novel o = build_import (im); im.form = 0; o.rules.clear (); for (int id : scene_ids (o)) scene_at (o, id)->source.clear ();
		replace (with (o, "Tu viens"), "Non.", "Jamais."); Import i2; OK (read_origin (R, o, i2)); OK (link_sources (o, i2) == (int) scene_ids (nv).size ());
		OK (with (o, "farine") && *with (o, "farine")->text == *with (nv, "farine")->text); OK (read_origin (R, o, i2)); v = to_files (o, i2); OK (v.size () == 1 && v[0].paras == 1 && v[0].data.find ("- Tu viens ?\n- Jamais.\n") != Str::npos); OK (!link_sources (o, i2));
	}
	// le depot change : dans le roman, a sa place
	w = nv; replace (with (w, "Tu viens"), "Non.", "Jamais."); replace (with (w, "Deux."), "Deux.", "Deux ici.");
	Str g = f1; g.replace (g.find ("Le soir."), 8, "La nuit."); write_file (R + "/tome-1/01-la-crue.md", g); write_file (R + "/tome-1/02-le-bief.md", "# Le bief noir\n\nDeux ailleurs.\n\nTrois.\n\n***\n\nPlus loin.\n"); write_file (R + "/tome-1/03-la-breche.md", "# La brèche\n\nCinq.\n"); write_file (R + "/tome-2/01-l-aube.md", "# L'aube\n\nQuatre.\n\nEt plus.\n");
	Import after; OK (read_origin (R, w, after)); Taken k = take_files (w, im, after, "Dans le dépôt :");
	OK (k.changed == 3 && k.added == 2 && k.both == 1 && !k.removed); OK (with (w, "Jamais.") && with (w, "La nuit.") && with (w, "Et plus.")); OK (*with (w, "Deux ici.")->text == "Deux ici.\nTrois." && with (w, "Deux ici.")->remarks.size () == 1 && with (w, "Deux ici.")->remarks[0].text == "Dans le dépôt : Deux ailleurs.");
	OK (chapter_count (w) == 4 && w.parts[0].chapters[1].title == "Le bief noir" && w.parts[0].chapters[1].scenes.size () == 2 && w.parts[0].chapters[2].title == "La brèche" && w.parts[1].chapters.size () == 1);
	OK (read_origin (R, w, after)); v = to_files (w, after); OK (v.size () == 2); put_files (R, v); OK (read_origin (R, w, after) && to_files (w, after).empty ());
	OK (take_files (w, after, after, "").changed == 0);
	write_file (R + "/tome-1/02-le-bief.md", "# Le bief noir\n\nDeux ici.\n\nTrois.\n"); Import less; OK (read_origin (R, w, less)); OK (take_files (w, after, less, "").removed == 1 && !with (w, "Plus loin"));
	// au hasard : ce que l'on ecrit se relit pareil, et une fusion sans dispute garde les deux
	unsigned seed = 5; auto rnd = [&] (unsigned q) { seed = seed * 1103515245 + 12345; return (seed >> 8) % q; };
	static const char *const P[] = { "Un mot.", "— Oui.", "- puce", "    - fille", "1. un", "> cite", "#### Titre", "Le **grand** *fleuve* de l_eau", "Une phrase assez longue pour devoir être coupée à la main - et encore 12 mots de plus, voilà.", "2 \\* 3", "\\- pas une puce", "« Bonjour »", "\\# non", "3\\. non", "***", "a \\~ b" };
	int wrong = 0;
	for (int i = 0; i < 400 && !wrong; i++)
	{
		if (i % 10 == 0) { fresh (); w = nv; }
		OK (read_origin (R, w, im));
		for (int q = 0; q < 4; q++)
		{
			std::vector<int> ids = scene_ids (w); Scene *x = scene_at (w, ids[rnd ((unsigned) ids.size ())]); std::vector<Str> ps = split (*x->text, '\n');
			size_t at = rnd ((unsigned) ps.size ());
			switch (rnd (7)) { case 0: case 1: ps[at] = P[rnd (16)]; break; case 2: case 3: ps.insert (ps.begin () + at, P[rnd (16)]); break; case 4: if (ps.size () > 1) ps.erase (ps.begin () + at); break;
			case 5: { Scene y; y.text = text_of (P[rnd (16)]); Where p = find_scene (w, x->id); add_scene (w, chapter_number (w, p.part, p.chapter), p.scene + 1, y); continue; } default: if (ids.size () > 5) { Where p = find_scene (w, x->id); if (w.parts[p.part].chapters[p.chapter].scenes.size () > 1) remove_scene (w, x->id); } continue; }
			Str o; for (const Str &y : ps) o += (o.empty () ? "" : "\n") + y; x->text = text_of (o);
		}
		v = to_files (w, im, &loose); if (loose) { wrong++; printf ("     %d : %d scenes perdues\n", i, loose); }
		put_files (R, v); Import i2; read_origin (R, w, i2); auto z = to_files (w, i2);
		// (ce qui se relirait autrement : le fichier, lui, ne doit plus bouger)
		if (!z.empty ()) { put_files (R, z); Import i3; read_origin (R, w, i3); auto y = to_files (w, i3); if (!y.empty () && y[0].data != z[0].data) { wrong++; printf ("     %d : %s\n%s\n--\n%s\n", i, y[0].path.c_str (), z[0].data.c_str (), y[0].data.c_str ()); } }
		static int again; again += !z.empty (); if (i == 399) { OK (again < 8); if (again) printf ("     relus autrement : %d sur 400\n", again); }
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
// ---- l'entretien : son fichier, ce qui est refuse avant l'accord, la reprise
static void interview ()
{
	Interview i; i.topic = "Élise :\nses peurs"; i.asked = { { "Que craint-elle ?", { "L'eau", "Son frère" }, "L'eau.\n\n- pas la crue\n## surtout la nuit" }, { "Pourquoi ?", {}, "" } };
	auto eq = [] (const Interview &a, const Interview &b) { bool k = a.topic == b.topic && a.summary == b.summary && a.done == b.done && a.asked.size () == b.asked.size (); for (size_t j = 0; k && j < a.asked.size (); j++) k = a.asked[j].question == b.asked[j].question && a.asked[j].choices == b.asked[j].choices && a.asked[j].answer == b.asked[j].answer; return k; };
	Interview j = interview_of (interview_text (i)); i.topic = "Élise : ses peurs"; OK (eq (i, j)); OK (j.waiting () && j.answers () == 1);
	j.summary = "# Décidé\n\n- l'eau\n\n## Ouvert\n\n> pourquoi"; j.asked[1].answer = "Enfant."; j.done = true; OK (eq (j, interview_of (interview_text (j)))); OK (!j.waiting () && j.answers () == 2);
	Str d = tmp + "/iv"; make_dirs (d); OK (load_interviews (d).empty ()); OK (save_interview (d, i) && i.file == "interviews/0001-elise-ses-peurs.md"); OK (save_interview (d, i)); OK (save_interview (d, j) && j.file == "interviews/0002-elise-ses-peurs.md");
	auto v = load_interviews (d); OK (v.size () == 2 && eq (v[0], i) && eq (v[1], j) && v[1].file == j.file); remove_interview (d, i); OK (load_interviews (d).size () == 1);
	OK (interview_prompt (IV_ASK, i, false, "x").find ("Deja dit") == Str::npos); OK (interview_prompt (IV_ASK, i, true, "x").find ("pas la crue") != Str::npos); OK (interview_prompt (IV_SUM, j, true, "x").rfind ("[Entretien : bilan] Sujet : Élise", 0) == 0);
	int a; Novel v2 = sample (a); size_t people = v2.people.size (); std::vector<Interview> all = { j }; Tools t; t.novel = &v2; t.interviews = &all; Str q, ans; std::vector<Str> ch; int asked = 0;
	t.asked = [&] (const Str &x, const std::vector<Str> &c) { q = x; ch = c; asked++; };
	copilot::Session s (t); t.phase = IV_ASK;
	OK (s.send ("a", interview_prompt (IV_ASK, i, false, "Interroge-moi."), {}) && wait (s)); OK (q == "Que veut Bruno ?" && ch == std::vector<Str> ({ "La cle", "Partir" }) && asked == 1 && v2.people.size () == people && !t.edits);
	OK (s.alive ()); s.reset (); OK (!s.alive ()); s.recalled = true; s.msgs.push_back ({ copilot::AI, "avant", {} });
	OK (s.send ("a", interview_prompt (IV_ASK, i, true, "Reprenons."), {}) && wait (s)); OK (q == "Que veut Bruno encore ?" && asked == 2); for (auto &m : s.msgs) OK (m.role != copilot::INFO && m.role != copilot::ERROR);
	t.phase = IV_SUM; OK (s.send ("a", interview_prompt (IV_SUM, i, false, ""), {}) && wait (s) && s.msgs.back ().role == copilot::AI && v2.people.size () == people);
	t.phase = IV_STORE; Str was = *scene_at (v2, a)->text; OK (s.send ("a", interview_prompt (IV_STORE, i, false, ""), {}) && wait (s) && s.msgs.back ().text == "C'est range." && sheet_named (v2.people, "Bruno") && *scene_at (v2, a)->text == was);
	json::Doc none; none.parse ("{}"); OK (t.call ("get_interviews", none.root (), ans) && ans.find ("Enfant.") != Str::npos);
}
// ---- git : un depot « distant » dans un dossier, deux ecrivains
static void sh (const Str &c) { if (system (("cd '" + tmp + "' && " + c + " >/dev/null 2>&1").c_str ()) != 0) printf ("     sh : %s\n", c.c_str ()); }
static int go (Git &g, int what, const Str &dir, const Str &url, const Str &msg = "essai") { GitTask t; t.what = what; t.dir = dir; t.url = url; t.message = msg; t.author = "Hana"; g.start (t); g.wait (); return g.why; }
static void git ()
{
	OK (git_url (" git@github.com:hana/roman.git ") == "https://github.com/hana/roman.git" && git_url ("github.com/hana/roman/") == "https://github.com/hana/roman" && git_url ("https://github.com/hana/roman/tree/main/tome-1") == "https://github.com/hana/roman");
	OK (git_name ("https://github.com/hana/roman.git") == "roman" && git_url ("/tmp/x") == "/tmp/x");
	setenv ("GIT_CONFIG_NOSYSTEM", "1", 1); setenv ("HOME", tmp.c_str (), 1);
	Str url = tmp + "/remote.git", a = tmp + "/ga", b = tmp + "/gb";
	sh ("git init -q --bare -b main remote.git");
	Git g;
	Novel v; v.title = "Le fleuve"; add_chapter (v, 0, -1, "Un"); Scene s; s.title = "A"; s.text = text_of ("Un.\nDeux.\nTrois."); int id = add_scene (v, 1, -1, s); s.title = "B"; int id2 = add_scene (v, 1, -1, s);
	keep_novel (a, v); make_dirs (a + "/removed"); write_file (a + "/removed/x.md", "x");
	OK (go (g, GT_SEND, a, url) == GW_OK && g.sent && !g.changed); OK (git_remote (a) == url);
	OK (go (g, GT_SEND, a, url) == GW_OK && !g.sent);			// (rien de neuf)
	OK (go (g, GT_CLONE, b, url) == GW_OK); Novel w; OK (!load_novel (b, w) && same (v, w)); Str z; OK (!read_file (b + "/removed/x.md", z));
	// chacun change une scene : une fusion
	scene_at (w, id)->text = text_of ("Un.\nDeux.\nTrois et demi."); keep_novel (b, w); OK (go (g, GT_SEND, b, "") == GW_OK && g.sent);
	scene_at (v, id2)->text = text_of ("Tout autre."); keep_novel (a, v);
	OK (go (g, GT_GET, a, "") == GW_OK && g.changed && !g.sent); OK (!load_novel (a, v)); OK (*scene_at (v, id)->text == "Un.\nDeux.\nTrois et demi." && *scene_at (v, id2)->text == "Tout autre.");
	OK (go (g, GT_SEND, a, "") == GW_OK && g.sent && !g.changed);
	// la meme phrase des deux cotes : rien n'est perdu, l'app le dit
	OK (go (g, GT_GET, b, "") == GW_OK && !load_novel (b, w));
	scene_at (w, id)->text = text_of ("Version B."); keep_novel (b, w); OK (go (g, GT_SEND, b, "") == GW_OK);
	scene_at (v, id)->text = text_of ("Version A."); keep_novel (a, v); OK (go (g, GT_SEND, a, "") == GW_CONFLICT && g.detail.find ("scenes/") != Str::npos && !g.sent);
	OK (!load_novel (a, v) && *scene_at (v, id)->text == "Version A."); OK (system (("test ! -e " + a + "/.git/MERGE_HEAD").c_str ()) == 0);
	// un depot d'autre chose : le roman dans manuscript/, le reste intact, meme modifie
	sh ("git clone -q remote.git gc && cd gc && git rm -q -r . && mkdir t1 && echo '# Un' > t1/1.md && git add . && git -c user.name=x -c user.email=x@x commit -q -m vide && git push -q -f origin HEAD:main");
	Str c = tmp + "/gd"; OK (go (g, GT_CLONE, c, url) == GW_OK); write_file (c + "/t1/1.md", "# Un\n\nchange\n"); Novel n2 = v; keep_novel (c + "/manuscript", n2);
	OK (git_remote (c + "/manuscript") == url && go (g, GT_SEND, c + "/manuscript", "") == GW_OK && g.sent); OK (system (("cd " + c + " && test \"$(git status --porcelain)\" = ' M t1/1.md'").c_str ()) == 0);
	{
		Str u = tmp + "/or.git", p = tmp + "/oa", q = tmp + "/ob"; sh ("git init -q --bare -b main or.git && git clone -q or.git ow && cd ow && mkdir t1 && printf '# Un\n\nUn.\n\nDeux.\n' > t1/1.md && git add . && git -c user.name=x -c user.email=x@x commit -q -m un && git push -q origin HEAD:main");
		OK (go (g, GT_CLONE, p, u) == GW_OK && go (g, GT_CLONE, q, u) == GW_OK); keep_novel (p + "/manuscript", v);
		GitTask t; t.what = GT_SEND; t.dir = p + "/manuscript"; t.root = p; t.own = false; t.message = "chapitre"; t.files = { { "t1/1.md", "# Un\n\nUn.\n\nTrois.\n" }, { "t1/1b.md", "# Neuf\n" } };
		g.start (t); g.wait (); OK (g.why == GW_OK && g.sent); OK (system (("cd " + p + " && test \"$(git status --porcelain)\" = '?? manuscript/' && test \"$(git show --name-only --format=%s origin/main | tr '\\n' ' ')\" = 'chapitre  t1/1.md t1/1b.md '").c_str ()) == 0); OK (!git_tracks (p, "manuscript/novel.md") && git_tracks (p, "t1/1b.md"));
		// le depot a bouge depuis : a refaire ; un serveur qui refuse : rien ne reste a moitie
		sh ("cd ob && git pull -q && echo x > y.md && git add . && git -c user.name=x -c user.email=x@x commit -q -m y && git push -q origin HEAD:main");
		t.files = { { "t1/1.md", "# Un\n" }, { "t1/2.md", "# Deux\n" } }; g.start (t); g.wait (); OK (g.why == GW_AGAIN && g.changed && !g.sent && !read_file (p + "/t1/2.md", z));
		sh ("printf '#!/bin/sh\\nexit 1\\n' > or.git/hooks/pre-receive && chmod +x or.git/hooks/pre-receive"); g.start (t); g.wait (); OK (g.why == GW_REFUSED && !g.sent && !read_file (p + "/t1/2.md", z) && read_file (p + "/t1/1.md", z) && z == "# Un\n\nUn.\n\nTrois.\n"); OK (system (("cd " + p + " && test \"$(git status --porcelain)\" = '?? manuscript/' && test $(git rev-parse HEAD) = $(git rev-parse origin/main)").c_str ()) == 0);
		sh ("rm or.git/hooks/pre-receive"); t.own = true; g.start (t); g.wait (); OK (g.why == GW_OK && g.sent && git_tracks (p, "manuscript/novel.md")); OK (system (("cd " + p + " && test -z \"$(git status --porcelain)\"").c_str ()) == 0);
	}
	// un depot neuf qui a deja un README : deux histoires sans lien
	sh ("git init -q --bare -b main r2.git && git clone -q r2.git gr && cd gr && echo x > README.md && git add . && git -c user.name=x -c user.email=x@x commit -q -m un && git push -q origin HEAD:main");
	Str e = tmp + "/ge"; Novel n3 = v; keep_novel (e, n3); OK (go (g, GT_SEND, e, tmp + "/r2.git") == GW_OK && g.sent && read_file (e + "/README.md", z));
	// les refus
	OK (go (g, GT_CLONE, tmp + "/gx", tmp + "/absent.git") == GW_NOTFOUND); if (g.why != GW_NOTFOUND) printf ("     %d %s\n", g.why, g.detail.c_str ());
	OK (go (g, GT_CLONE, tmp + "/gy", "http://127.0.0.1:9/x.git") == GW_NET);
	OK (remove_tree (c) && !read_file (c + "/t1/1.md", z));
	setenv ("MANUSCRIPT_GIT_USER", "hana", 1); OK (git_answer ("Username for 'https://x': ") == 0); OK (git_answer ("Password: ") == 1);
}
int main (int, char **v)
{
	tmp = v[1];
	text (); disk (); undo (); imports (); tools (); refs (); lines (); page (); origins (); git (); interview (); talk ();
	printf ("%d controles, %d echecs\n", n, bad);
	return bad != 0;
}
