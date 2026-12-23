//
// test.cpp -- le banc du moteur de WebStudio (check.sh)
//
#include "code.h"
#include "site.h"
#include "test.h"
#include <stdlib.h>
#include <string.h>

int g_ok, g_bad;
Str g_work, g_root;

static Str show (Lang l, const Str &s, int st = 0)			// les genres des signes non blancs, une lettre chacun
{
	static const char K[] = ".TASCPEKNRLFMH";
	std::vector<Tok> t;
	lex_line (l, st, s, t);
	Str o ((size_t) s.size (), '?');
	int at = 0;
	for (const Tok &x : t) { if (x.at != at) o += "!"; at = x.at + x.len; for (int i = x.at; i < x.at + x.len; i++) o[(size_t) i] = s[(size_t) i] == ' ' ? ' ' : K[x.k]; }
	if (at != (int) s.size ()) o += "#";
	return o;
}
static void lexers ()
{
	SAME (show (L_HTML, "<a href=\"x\">b</a>"), "PT AAAAPSSSP.PPTP");
	SAME (show (L_HTML, "<p class='a b'>x &amp; y"), "PT AAAAAPSS SSP. EEEEE .");
	SAME (show (L_HTML, "<!DOCTYPE html><!-- a -->"), "MMMMMMMMM MMMMMCCCC C CCC");
	SAME (show (L_CSS, ".a { color: red; }"), "LL P RRRRRP ...P P");
	SAME (show (L_CSS, ".a:hover, b > c{margin:0 4px}"), "LLLLLLLLP L P LPRRRRRRPN NNNP");
	SAME (show (L_CSS, "  color: #fff;", 1 << 2), "  RRRRRP NNNNP");
	SAME (show (L_CSS, "  &:hover { a: b }", 1 << 2), "  LLLLLLL P RP . P");
	SAME (show (L_JS, "const a = /x\\/[/]/g.test (b); // c"), "KKKKK . P EEEEEEEEEPFFFF P.PP CC C");
	SAME (show (L_JS, "a = b / c / 2"), ". P . P . P N");
	SAME (show (L_JS, "f(`x`, 'y\\'')"), "FPSSSP SSSSSP");
	SAME (show (L_JSON, "{\"a\": [1, true, \"b\"]}"), "PRRRP PNP KKKKP SSSPP");
	SAME (show (L_SQL, "select a from b where c='d' -- e"), "KKKKKK . KKKK . KKKKK .PSSS CC C");
	// d'une ligne a l'autre
	std::vector<Tok> t;
	int s = lex_line (L_HTML, 0, "<style media=\"a\">", t);
	s = lex_line (L_HTML, s, ".a {", t);
	CHECK (t[0].k == T_SELECTOR);
	s = lex_line (L_HTML, s, " color: red", t);
	CHECK (t[1].k == T_PROP);
	s = lex_line (L_HTML, s, "}</style><p>x", t);
	CHECK (s == 0 && t.back ().k == T_TEXT);
	s = lex_line (L_HTML, 0, "<img src=\"a", t);
	s = lex_line (L_HTML, s, "b\" alt=\"c\">d", t);
	CHECK (t[0].k == T_STRING && s == 0);
	s = lex_line (L_JS, 0, "a = `x", t);
	s = lex_line (L_JS, s, "y ${b}`; const c", t);
	CHECK (s == 0 && t[0].k == T_STRING && t[3].k == T_KEYWORD);
	CHECK (lang_in (L_HTML, lex_line (L_HTML, 0, "<script>", t), "let a", 5) == L_JS);
	CHECK (lang_in (L_HTML, 0, "<style>a{</style><p>", 9) == L_CSS && lang_in (L_HTML, 0, "<style>a{</style><p>", 20) == L_HTML);
}
static Code code (Lang l, const Str &s)					// « | » : le curseur ; « [ » en plus : l'ancre
{
	Code c;
	c.lang = l;
	size_t k = s.find ('|');
	Str t = s;
	if (k != Str::npos) t.erase (k, 1);
	c.set (t);
	if (k != Str::npos) c.go (c.place (k), false);
	return c;
}
static Str at (const Code &c) { Str s = c.plain (); s.insert (c.offset (c.caret), "|"); return s; }
static Str typed (Lang l, const Str &s, const Str &keys) { Code c = code (l, s); for (char k : keys) if (k == '\n') c.enter (); else c.type (Str (1, k)); return at (c); }
static void editor ()
{
	SAME (typed (L_HTML, "|", "<p>a"), "<p>a|</p>");
	SAME (typed (L_HTML, "|", "<br>a"), "<br>a|");
	SAME (typed (L_HTML, "<div><b>x|", "</"), "<div><b>x</b>|");
	SAME (typed (L_HTML, "|", "<a href=x"), "<a href=\"x|\"");
	SAME (typed (L_HTML, "|", "<a href=\"x\">y"), "<a href=\"x\">y|</a>");
	SAME (typed (L_HTML, "<ul>|</ul>", "\na"), "<ul>\n\ta|\n</ul>");
	SAME (typed (L_HTML, "<p>l'e|", "'\""), "<p>l'e'\"|");
	SAME (typed (L_CSS, "|", ".a {\ncolor: red;\n}"), ".a {\n\tcolor: red;\n}|");
	SAME (typed (L_JS, "|", "f(\"a\")"), "f(\"a\")|");
	SAME (typed (L_JS, "|", "if (a) {\nb();\n}"), "if (a) {\n\tb();\n}|");
	SAME (typed (L_JS, "|", "l'"), "l'|");
	SAME (typed (L_TEXT, "|", "a(b"), "a(b|");
	Code c = code (L_CSS, "a { b: c|; }");
	c.type ("d"); c.type ("e");
	CHECK (c.dirty ());
	c.undo ();
	SAME (at (c), "a { b: c|; }");
	CHECK (!c.dirty ());
	c.redo ();
	SAME (at (c), "a { b: cde|; }");
	c.saved (); c.undo (); CHECK (c.dirty ()); c.type ("x"); c.undo (); CHECK (c.dirty ());
	c = code (L_JS, "a\n|b\nc");
	c.move_lines (-1); SAME (at (c), "|b\na\nc");
	c.move_lines (1); c.move_lines (1); SAME (at (c), "a\nc\n|b");
	c.undo (); c.undo (); c.undo (); SAME (c.plain (), "a\nb\nc");
	c.copy_lines (); SAME (c.plain (), "a\nb\nb\nc");
	c.drop_lines (); SAME (c.plain (), "a\nb\nc"); c.go ({ 1, 0 }, false);
	c.comment (); SAME (c.plain (), "a\n// b\nc"); c.comment (); SAME (c.plain (), "a\nb\nc");
	c.go ({ 0, 0 }, false); c.go ({ 2, 1 }, true); c.indent (1); SAME (c.plain (), "\ta\n\tb\n\tc"); c.indent (-1); SAME (c.plain (), "a\nb\nc"); c.undo (); SAME (c.plain (), "\ta\n\tb\n\tc");
	c = code (L_HTML, "<p>|\n</p>"); c.comment (); SAME (c.plain (), "<!-- <p> -->\n</p>"); c.comment (); SAME (c.plain (), "<p>\n</p>");
	c = code (L_TEXT, "\xC3\xA9t\xC3\xA9 bleu|"); c.erase (false, true); SAME (at (c), "\xC3\xA9t\xC3\xA9 |"); c.erase (false, false); c.erase (false, false); SAME (at (c), "\xC3\xA9t|");
	c = code (L_TEXT, "a\r\nb|"); c.insert ("x\r\ny"); SAME (c.text (), "a\r\nbx\r\ny");
	c = code (L_TEXT, "|Un un UN");
	CHECK (c.find ("un", false, false) == 1); SAME (c.selection (), "Un"); c.find ("un", false, false); SAME (c.selection (), "un"); CHECK (c.find ("Un", true, false) == 2 && c.caret.col == 2);
	CHECK (c.find ("un", false, true) == 2 && c.caret.col == 8);
	CHECK (c.replace_all ("un", "deux", false) == 3); SAME (c.plain (), "deux deux deux"); c.undo (); SAME (c.plain (), "Un un UN");
	c = code (L_TEXT, "\tab"); CHECK (c.cells (0, 1) == 4 && c.col_at (0, 1) == 0 && c.col_at (0, 3) == 1 && c.col_at (0, 5) == 2);
	c = code (L_HTML, "<!DOCTYPE html>\n<html>\n<head>\n<title>a</title>\n</head>\n<body>\n<ul>\n<li>a\n<li>b</li>\n</ul>\n<pre>\n x\n</pre>\n<script>\nif (a) {\nb();\n}\n</script>\n</body>\n</html>");
	c.format ();
	SAME (c.plain (), "<!DOCTYPE html>\n<html>\n<head>\n\t<title>a</title>\n</head>\n<body>\n\t<ul>\n\t\t<li>a\n\t\t\t<li>b</li>\n\t</ul>\n\t<pre>\n x\n</pre>\n\t<script>\n\t\tif (a) {\n\t\t\tb();\n\t\t}\n\t</script>\n</body>\n</html>");
	c = code (L_CSS, ".a {\ncolor: red;\n@media x {\nb { c: d }\n}\n}"); c.format ();
	SAME (c.plain (), ".a {\n\tcolor: red;\n\t@media x {\n\t\tb { c: d }\n\t}\n}");
	// une entree au hasard : rien ne tombe, annuler rend tout
	srand (7);
	for (int n = 0; n < 60; n++)
	{
		c = code ((Lang) (rand () % 8), "<div class=\"a\">\n\t<p>\xC3\xA9t\xC3\xA9 {a: 'b'}\n</div>\n|");
		Str was = c.plain ();
		for (int k = 0; k < 80; k++)
		{
			static const char *const T[] = { "a", "<", ">", "/", "\"", "'", "{", "}", "(", "\xC3\xA9", " ", "=", "`", "*", "-" };
			switch (rand () % 14)
			{
			case 0: c.enter (); break; case 1: c.erase (false, rand () & 1); break; case 2: c.erase (true, rand () & 1); break; case 3: c.indent (rand () & 1 ? 1 : -1); break;
			case 4: c.go ({ rand () % 8, rand () % 20 }, rand () & 1); break; case 5: c.comment (); break; case 6: c.move_lines (rand () & 1 ? 1 : -1); break; case 7: c.vertical (rand () % 5 - 2, rand () & 1); break;
			case 8: if (rand () % 4 == 0) c.format (); break;
			default: c.type (T[rand () % 15]);
			}
			for (int i = 0; i < (int) c.lines.size (); i++) c.toks (i);
			CHECK (c.offset (c.place (c.offset (c.caret))) == c.offset (c.caret));
		}
		while (c.undo ()) ;
		SAME (c.plain (), was);
	}
}

static Str ids_of (const std::vector<Problem> &p) { Str o; for (const Problem &x : p) o += (o.empty () ? "" : " ") + Str (RULES[x.rule].id); return o; }
static Site g_site;
static Str page (const Str &body, const Str &head = "") { return "<!DOCTYPE html>\n<html lang=\"fr\">\n<head><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"x\"><title>T</title>" + head + "</head>\n<body>" + body + "</body>\n</html>\n"; }
static Str bad (const Str &body, const Str &head = "", const Str &rel = "index.html") { std::vector<Problem> p; check_file (g_site, rel, page (body, head), p); return ids_of (p); }
static Str bad_file (const Str &rel, const Str &s, bool whole = false) { std::vector<Problem> p; check_file (g_site, rel, s, p, whole); return ids_of (p); }
static void put (const Str &rel, const Str &s) { CHECK (write_all (join (g_site.root, rel), s)); }
static void site ()
{
	g_site = Site ();
	g_site.root = g_work + "/site";
	put ("index.html", page ("<h1 id=\"haut\">A</h1><div class=\"carte rouge\"></div>"));
	put ("blog/index.html", page ("<p id=\"b\">B</p>"));
	put ("blog/Un article.html", page (""));
	put ("css/style.css", ":root { --fond: #123456; }\n.carte { color: red }\n.carte .titre, #menu > a { margin: 0 }\n");
	put ("js/app.js", "let a = 1;");
	put ("img/photo.png", Str ("\x89PNG\r\n\x1a\n\0\0\0\rIHDR\0\0\3\x20\0\0\2\x58\x08\2\0\0\0\0\0\0\0", 33));
	put (".git/config", "x"); put (".data/site.db", "x"); put ("img/dessin.svg", "<svg xmlns='x' viewBox=\"0 0 24 12\"></svg>");
	CHECK (g_site.scan ());
	CHECK (!g_site.scan ());
	CHECK (g_site.count () == 8 && !g_site.file (".git/config") && g_site.file (".data/site.db"));
	const Known *k = g_site.known ("img/photo.png");
	CHECK (k && k->w == 800 && k->h == 600);
	k = g_site.known ("img/dessin.svg");
	CHECK (k && k->w == 24 && k->h == 12);
	Spot sp;
	CHECK (g_site.style_of (".titre", sp) && sp.rel == "css/style.css" && sp.line == 2);
	CHECK (g_site.classes ().size () == 3 && g_site.ids ().size () == 3);
	// les liens
	auto to = [] (const char *from, const char *h) { return target_of (g_site, follow (from, h)); };
	SAME (to ("index.html", "blog/"), "blog/index.html"); SAME (to ("index.html", "blog"), "blog/index.html"); SAME (to ("blog/index.html", "../css/style.css?v=2#a"), "css/style.css");
	SAME (to ("blog/index.html", "/"), "index.html"); SAME (to ("blog/index.html", "Un%20article.html"), "blog/Un article.html"); SAME (to ("index.html", "../x.html"), ""); SAME (to ("index.html", "http://a.b/"), "");
	SAME (link_to ("blog/index.html", "img/photo.png"), "../img/photo.png"); SAME (link_to ("index.html", "blog/Un article.html"), "blog/Un%20article.html"); SAME (link_to ("blog/a.html", "blog/b.html"), "b.html");
	// les problemes
	SAME (bad ("<h1>A</h1><p>x<p>y<ul><li>a<li>b</ul><img src=\"img/photo.png\" alt=\"\"><a href=\"blog/\">b</a>"), "");
	SAME (bad ("<a href=\"tarifs.html\">x</a>"), "link"); SAME (bad ("<img src=\"img/non.png\" alt=\"a\">"), "resource"); SAME (bad ("<img src=\"img/Photo.png\" alt=\"a\">"), "case");
	SAME (bad ("<img src=\"img/photo.png\">"), "alt"); SAME (bad ("<div><b>x</div>"), "unclosed"); SAME (bad ("x</section>"), "extra"); SAME (bad ("<div>"), "unclosed");
	SAME (bad ("<a href=\"#rien\">x</a><a href=\"#b\" id=\"b\">x</a><a href=\"blog/#b\">y</a><a href=\"blog/#c\">y</a>"), "anchor anchor");
	SAME (bad ("<i id=\"a\"></i><i id=\"a\"></i>"), "twice-id"); SAME (bad ("<i class=\"a\" class=\"b\"></i>"), "twice-attr"); SAME (bad ("<titel>x</titel><mon-bloc></mon-bloc><center></center>"), "unknown old");
	SAME (bad ("<input name=\"a\"><label>x<input></label><label for=\"q\">y</label><input id=\"q\"><input type=\"submit\">"), "label");
	SAME (bad ("<a href=\"/\"></a><button><img src=\"img/photo.png\" alt=\"ok\"></button>"), "no-text"); SAME (bad ("<h1>a</h1><h3>b</h3>"), "heading");
	SAME (bad ("<p style=\"colr: red\">x</p>"), "css-prop"); SAME (bad ("", "<style>a { color: red } }</style>"), "css-brace"); SAME (bad ("", "<link rel=\"stylesheet\" href=\"css/x.css\">"), "resource");
	SAME (bad ("<script>if (a { b }</script>"), "js-pair"); SAME (bad ("<p>x <div class=\"a>y</div>"), "broken");
	SAME (bad ("<svg viewBox=\"0 0 1 1\"><path d=\"\"/><circle r=\"1\"/></svg>"), "");
	SAME (bad_file ("a.html", "<p>un bout</p>"), ""); SAME (bad_file ("a.html", "<html><body></body></html>"), "lang doctype charset title viewport");
	CHECK (has (bad_file ("a.html", "<html><body></body></html>"), "doctype") && has (bad_file ("a.html", "<html><body></body></html>"), "lang"));
	SAME (bad_file ("a.css", ".a { color: red;\n  margin: 0\n  padding: 1px;\n}"), "css-colon"); SAME (bad_file ("a.css", ".a { background: url(\"img/x.png\") }"), "resource"); SAME (bad_file ("css/a.css", ".a { background: url(../img/photo.png); & b { color: red } }"), "");
	SAME (bad_file ("a.css", ".a { color: red;"), "css-brace"); SAME (bad_file ("a.css", "@media (max-width: 10px) { a { grid-template-areas: \"a b\"\n\"c d\"; } }"), "");
	SAME (bad_file ("a.js", "f({a: [1, 2], b: `x ${c} (`, c: /[(]/})"), ""); SAME (bad_file ("a.js", "f({a: [1, 2)"), "js-pair"); SAME (bad_file ("a.js", "f())"), "js-extra"); SAME (bad_file ("a.js", "let a = 'b;\n"), "js-pair");
	SAME (bad_file ("a.json", "{\"a\": [1, 2, {\"b\": null}], \"c\": -1.5e3}\n"), ""); SAME (bad_file ("a.json", "{\"a\": 1,}"), "json"); SAME (bad_file ("a.json", "[1 2]"), "json"); SAME (bad_file ("a.json", "[1] x"), "json");
	SAME (bad_file ("a.php", "<html><body><?php if (a) { ?><div><?php } ?></body></html>"), "lang");
	CHECK (has (bad_file ("a.html", page ("<p>x</p>"), true), "description") && has (bad_file ("a.html", page ("<p>x</p>"), true), "h1"));
}
static Str words_at (const Str &s, const Str &rel = "index.html", int most = 4, bool asked = false)
{
	size_t k = s.find ('|');
	Offer o;
	Str t = s;
	t.erase (k, 1);
	Str r;
	if (!offer (g_site, rel, lang_of (rel), t, k, asked, o)) return "";
	for (int i = 0; i < most && i < (int) o.items.size (); i++) r += (i ? " " : "") + o.items[(size_t) i].text;
	return r;
}
static void completion ()
{
	SAME (words_at ("<sec|", "index.html", 1), "section"); SAME (words_at ("<b|", "index.html", 1), "b"); SAME (words_at ("<div><p>x</|"), "/p /div"); SAME (words_at ("<div><p>x</d|"), "/div");
	SAME (words_at ("<img s|", "index.html", 3), "src srcset sizes"); SAME (words_at ("<img src=\"a\" s|", "index.html", 2), "srcset sizes");
	SAME (words_at ("<img src=\"|\">"), "img/ img/dessin.svg img/photo.png"); SAME (words_at ("<img src=\"img/|"), "dessin.svg photo.png"); SAME (words_at ("<img src=\"pho|"), "img/photo.png");
	SAME (words_at ("<a href=\"b|"), "blog/"); SAME (words_at ("<a href=\"../|", "blog/index.html", 9), "blog/ css/ img/ js/ index.html");
	SAME (words_at ("<link rel=\"stylesheet\" href=\"css/|"), "style.css"); SAME (words_at ("<script src=\"js/a|"), "app.js"); SAME (words_at ("<div class=\"ca|"), "carte"); SAME (words_at ("<div class=\"x r|"), "rouge"); SAME (words_at ("<input type=\"em|"), "email");
	SAME (words_at ("<a href=\"#b|\"><i id=\"bas\">"), "#bas"); SAME (words_at ("<p style=\"col|", "index.html", 1), "color"); SAME (words_at ("<style>.a { disp|", "index.html", 1), "display"); SAME (words_at ("<style>.a { display: f|", "index.html", 2), "flex flow-root");
	SAME (words_at (".a { justify-content: sp|", "a.css"), "space-between space-around space-evenly"); SAME (words_at (".ca|", "a.css"), "carte"); SAME (words_at ("a:ho|", "a.css"), "hover"); SAME (words_at ("@me|", "a.css"), "media"); SAME (words_at (".a { color: cri|", "a.css"), "crimson"); SAME (words_at (".a { color: var(--f|", "a.css"), "--fond");
	SAME (words_at (".a { background: url(img/|", "a.css"), "dessin.svg photo.png"); SAME (words_at (".a { color: red } b|", "a.css", 1), "b");
	SAME (words_at ("document.getE|", "a.js", 1), "getElementById()"); SAME (words_at ("document.getElementById('m|", "a.js"), "menu"); SAME (words_at ("document.querySelector('.ti|", "a.js"), "titre"); SAME (words_at ("let monNombre = 1; mon|", "a.js", 1), "monNombre"); SAME (words_at ("// doc|", "a.js"), ""); SAME (words_at ("'doc|", "a.js"), "");
	SAME (words_at ("bonjour |"), ""); SAME (words_at ("<p>a &nb|"), "nbsp;"); SAME (words_at ("<!-- <di|"), "");
	unsigned c;
	CHECK (css_color ("#abc", &c) && c == 0xAABBCC); CHECK (css_color ("rgb(1, 2, 3)", &c) && c == 0x010203); CHECK (css_color ("hsl(0 100% 50%)", &c) && c == 0xFF0000); CHECK (css_color ("Teal", &c) && c == 0x008080); CHECK (!css_color ("#ab", &c) && !css_color ("bleu", &c));
	// partout dans une page : rien ne tombe
	Str s;
	read_all (g_root + "/src/apps/webstudio/data/templates/stage/index.html", s);
	CHECK (s.size () > 100);
	for (size_t i = 0; i <= s.size (); i += 7) { Offer o; offer (g_site, "index.html", L_HTML, s, i, i & 1, o); CHECK (o.from <= i); }
}
static void templates ()							// nos modeles sont sans faute
{
	std::vector<Entry> v;
	Str dir = g_root + "/src/apps/webstudio/data/templates";
	walk (dir, v);
	for (const Entry &e : v)
	{
		if (!e.dir || has (e.rel, "/")) continue;
		Site s;
		s.root = join (dir, e.rel);
		s.scan ();
		for (const Entry &f : s.files)
		{
			if (f.dir || !is_text (f.rel) || begins (f.rel, "palettes")) continue;
			Str t;
			read_all (s.path (f.rel), t);
			std::vector<Problem> p;
			check_file (s, f.rel, t, p);
			for (const Problem &x : p) if (RULES[x.rule].level != LV_NOTE) { printf ("  %s/%s:%d : %s [%s] [%s]\n", e.rel.c_str (), f.rel.c_str (), x.line + 1, RULES[x.rule].id, x.a.c_str (), x.b.c_str ()); g_bad++; }
			Code c;
			c.lang = lang_of (f.rel);
			c.set (t);
			CHECK (c.text () == t);
			for (int i = 0; i < (int) c.lines.size (); i++) c.toks (i);
			Str once; c.format (); once = c.plain (); c.format (); CHECK (once == c.plain ());
		}
	}
	SAME (sha256 (""), "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
	SAME (sha256 (Str (1000, 'a')), "41edece42d63e8d9bf515a9ba6932e1c20cbc9f5a5d134645adb5db1b9737ea3");
}
int main (int argc, char **argv)
{
	g_work = argc > 1 ? argv[1] : "/tmp";
	g_root = getenv ("ROOT") ? getenv ("ROOT") : ".";
	lexers ();
	editor ();
	site ();
	completion ();
	templates ();
	more ();
	yet_more ();
	printf ("%d controles, %d fautes\n", g_ok + g_bad, g_bad);
	return g_bad ? 1 : 0;
}
