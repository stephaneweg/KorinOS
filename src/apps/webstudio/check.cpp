//
// check.cpp -- les problemes d'un fichier : liens sans but, balises mal fermees, ce qui manque a une page (site.h)
//
#include "site.h"
#include "words.h"
#include <algorithm>
#include <string.h>

namespace ws {

const Rule RULES[] = {
	{ "link", CAT_LINKS, LV_ERROR, FX_CREATE, "Le lien vers %s ne mène nulle part", "Le visiteur qui suit ce lien voit « page introuvable ».", "Créez le fichier, ou corrigez l'adresse du lien." },
	{ "resource", CAT_LINKS, LV_ERROR, FX_NONE, "%s n'existe pas dans le site", "La page demande un fichier que le serveur n'a pas : une image vide, une mise en forme ou un script qui manque.", "Ajoutez le fichier au site, ou corrigez son adresse." },
	{ "anchor", CAT_LINKS, LV_WARN, FX_NONE, "L'ancre #%s n'existe pas dans la page", "Le lien ouvre la page, mais ne va pas à l'endroit voulu.", "Donnez cet id à l'élément visé, ou corrigez le lien." },
	{ "case", CAT_LINKS, LV_ERROR, FX_NONE, "%s : le fichier s'appelle %s", "La plupart des serveurs distinguent majuscules et minuscules : le lien marche ici, et pas une fois publié.", "Écrivez le nom exactement comme celui du fichier." },
	{ "link-empty", CAT_LINKS, LV_WARN, FX_NONE, "Un lien sans adresse", "Un lien au href vide recharge la page.", "Donnez-lui une adresse, ou faites-en un bouton." },
	{ "unclosed", CAT_HTML, LV_ERROR, FX_CLOSE, "<%s> n'est pas fermé", "Le navigateur devine où la balise se ferme : la mise en page peut changer d'un navigateur à l'autre.", "Ajoutez la balise fermante." },
	{ "extra", CAT_HTML, LV_ERROR, FX_DROP, "</%s> ne ferme rien", "Une balise fermante sans son début est ignorée : il manque souvent une balise plus haut.", "Retirez-la, ou ajoutez le début." },
	{ "broken", CAT_HTML, LV_ERROR, FX_NONE, "La balise <%s n'est pas terminée", "Il manque un « > » ou un guillemet : la suite de la page est prise pour des attributs.", "Terminez la balise." },
	{ "twice-attr", CAT_HTML, LV_WARN, FX_NONE, "L'attribut %s est écrit deux fois", "Seul le premier compte.", "Gardez-en un." },
	{ "twice-id", CAT_HTML, LV_ERROR, FX_NONE, "L'id %s est déjà pris dans la page", "Un id est unique : un lien, un label ou un script ne trouve que le premier.", "Donnez un autre id, ou employez une classe." },
	{ "unknown", CAT_HTML, LV_WARN, FX_NONE, "<%s> n'est pas une balise HTML", "Le navigateur l'affiche comme un simple <span>.", "Vérifiez son orthographe. Un composant à vous porte un tiret dans son nom." },
	{ "old", CAT_HTML, LV_WARN, FX_NONE, "<%s> est une balise d'autrefois", "Elle n'est plus dans la norme : la mise en forme va dans la feuille de style.", "Remplacez-la par du CSS." },
	{ "doctype", CAT_HTML, LV_WARN, FX_NONE, "La page ne commence pas par <!DOCTYPE html>", "Sans lui, les navigateurs imitent ceux de 1998 : les tailles et les marges changent.", "Écrivez <!DOCTYPE html> sur la première ligne." },
	{ "charset", CAT_HTML, LV_WARN, FX_NONE, "La page ne dit pas son encodage", "Les accents peuvent s'afficher de travers.", "Ajoutez <meta charset=\"utf-8\"> au début de <head>." },
	{ "css-brace", CAT_HTML, LV_ERROR, FX_NONE, "Accolades mal équilibrées : %s", "Les règles qui suivent sont ignorées.", "Fermez chaque bloc par une accolade." },
	{ "css-prop", CAT_HTML, LV_WARN, FX_NONE, "La propriété %s n'existe pas", "Le navigateur ignore la ligne.", "Vérifiez son orthographe." },
	{ "css-colon", CAT_HTML, LV_WARN, FX_NONE, "Il manque un « ; » avant %s", "Les deux déclarations sont lues comme une seule, et ignorées.", "Terminez la ligne d'avant par un point-virgule." },
	{ "js-pair", CAT_HTML, LV_ERROR, FX_NONE, "%s n'est pas fermé", "Le script entier est refusé par le navigateur.", "Fermez-le." },
	{ "js-extra", CAT_HTML, LV_ERROR, FX_NONE, "%s ne ferme rien", "Le script entier est refusé par le navigateur.", "Retirez-le, ou ajoutez son début." },
	{ "json", CAT_HTML, LV_ERROR, FX_NONE, "JSON incorrect : %s", "Le programme qui lit ce fichier le refuse.", "Corrigez la syntaxe à cet endroit." },
	{ "alt", CAT_ACCESS, LV_WARN, FX_ALT, "L'image %s n'a pas de texte de remplacement", "Un lecteur d'écran et une image qui ne se charge pas ne disent rien à sa place.", "Ajoutez alt=\"ce que montre l'image\". Pour une image décorative, alt=\"\"." },
	{ "lang", CAT_ACCESS, LV_WARN, FX_LANG, "La page ne dit pas sa langue", "Les lecteurs d'écran la lisent avec le mauvais accent, et le navigateur propose de la traduire.", "Écrivez <html lang=\"fr\">." },
	{ "label", CAT_ACCESS, LV_WARN, FX_NONE, "Le champ %s n'a pas d'étiquette", "Un lecteur d'écran ne dit pas ce qu'il faut y écrire.", "Ajoutez un <label for=\"…\"> qui porte l'id du champ." },
	{ "no-text", CAT_ACCESS, LV_WARN, FX_NONE, "Un <%s> sans texte", "Un lecteur d'écran ne peut pas l'annoncer.", "Écrivez un texte, ou donnez-lui un aria-label." },
	{ "heading", CAT_ACCESS, LV_NOTE, FX_NONE, "<%s> suit un <%s> : un niveau de titre est sauté", "Les titres forment le plan de la page.", "Descendez d'un niveau à la fois." },
	{ "title", CAT_SEARCH, LV_WARN, FX_NONE, "La page n'a pas de titre", "C'est ce qu'on lit dans l'onglet, dans les favoris et dans les résultats de recherche.", "Ajoutez <title>…</title> dans <head>." },
	{ "title-long", CAT_SEARCH, LV_NOTE, FX_NONE, "Le titre fait %s signes", "Les moteurs de recherche coupent au-delà de 60 environ.", "Raccourcissez-le." },
	{ "title-twice", CAT_SEARCH, LV_WARN, FX_NONE, "Le même titre que %s : « %s »", "Deux pages au même titre se distinguent mal dans les résultats.", "Donnez un titre à chaque page." },
	{ "description", CAT_SEARCH, LV_WARN, FX_NONE, "La page n'a pas de description", "Les moteurs de recherche montrent souvent ce texte sous le titre ; sans lui, ils prennent un bout de la page.", "Ajoutez <meta name=\"description\" content=\"…\">, une ou deux phrases." },
	{ "h1", CAT_SEARCH, LV_WARN, FX_NONE, "La page n'a pas de <h1>", "Le titre principal dit de quoi parle la page.", "Mettez le titre visible de la page dans un <h1>." },
	{ "h1-many", CAT_SEARCH, LV_NOTE, FX_NONE, "La page a %s <h1>", "Un seul titre principal se comprend mieux.", "Gardez-en un, les autres en <h2>." },
	{ "viewport", CAT_ACCESS, LV_WARN, FX_VIEWPORT, "La page ne s'adapte pas aux téléphones", "Sans cette ligne, un téléphone montre la page entière en tout petit.", "Ajoutez <meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">." },
	{ "heavy-image", CAT_SPEED, LV_WARN, FX_NONE, "%s pèse %s", "Une image lourde fait attendre, surtout au téléphone.", "Réduisez ses dimensions, ou enregistrez-la en WebP ou en JPEG plus léger." },
	{ "image-size", CAT_SPEED, LV_NOTE, FX_NONE, "L'image %s n'a pas width et height", "La page saute quand l'image arrive.", "Donnez-lui ses dimensions." },
	{ "script-head", CAT_SPEED, LV_NOTE, FX_NONE, "Le script %s bloque l'affichage", "Un script dans <head> est chargé avant que rien ne s'affiche.", "Ajoutez defer, ou placez-le à la fin de <body>." },
	{ "slow", CAT_SPEED, LV_WARN, FX_NONE, "La page a mis %s à répondre", "Au-delà d'une seconde, l'attente se sent.", "Regardez ce que fait le programme qui la fabrique." },
	{ "heavy-page", CAT_SPEED, LV_WARN, FX_NONE, "La page et ses fichiers pèsent %s", "C'est long sur une connexion lente.", "Allégez ses images, et retirez ce qui ne sert pas." },
	{ "status", CAT_LINKS, LV_ERROR, FX_NONE, "%s répond %s", "Le serveur refuse la page, ou ne la trouve pas.", "Vérifiez l'adresse et le journal du serveur." },
	{ "database", CAT_SAFETY, LV_ERROR, FX_NONE, "La base %s peut être téléchargée par tout visiteur", "Un fichier du site est servi à qui en demande l'adresse.", "Rangez-la dans le dossier .data, que le serveur de Korin ne sert pas, ou hors du site." },
	{ "opener", CAT_SAFETY, LV_NOTE, FX_NOOPENER, "Le lien vers %s ouvre un onglet sans rel=\"noopener\"", "Dans un vieux navigateur, la page ouverte peut changer celle d'où l'on vient.", "Ajoutez rel=\"noopener\"." },
};
const int RULE_COUNT = (int) (sizeof RULES / sizeof RULES[0]);
int rule (const char *id) { for (int i = 0; i < RULE_COUNT; i++) if (!strcmp (RULES[i].id, id)) return i; return 0; }
const char *cat_name (int c)
{
	static const char *const N[CAT_COUNT] = { "Liens", "HTML et code", "Accessibilité", "Référencement", "Vitesse", "Sécurité" };
	return N[c];
}

struct Out
{
	std::vector<Problem> &v;
	const Lines &at;
	void add (const char *id, size_t pos, size_t len, const Str &a = "", const Str &b = "")
	{
		if (v.size () >= 1000) return;
		Problem p;
		p.rule = rule (id); p.a = a; p.b = b; p.len = (int) std::min (len, (size_t) 4000);
		at.find (pos, &p.line, &p.col);
		v.push_back (p);
	}
};

// ---- le CSS --------------------------------------------------------------------------------------------------------------------------
static bool known_prop (const Str &p)
{
	if (begins (p, "-")) return true;
	for (const PropWord &w : PROPS) if (p == w.name) return true;
	return in_words ("block-overflow line-clamp font-synthesis font-palette font-size-adjust font-variant-ligatures font-variant-caps font-variant-east-asian font-language-override hanging-punctuation ruby-position text-combine-upright text-emphasis text-emphasis-color text-emphasis-style text-emphasis-position text-orientation text-size-adjust text-spacing-trim text-wrap-mode text-wrap-style white-space-collapse border-block-color border-block-end border-block-start border-block-style border-block-width border-inline-color border-inline-end border-inline-start border-inline-style border-inline-width border-end-end-radius border-end-start-radius border-start-end-radius border-start-start-radius inset-block-end inset-block-start inset-inline-end inset-inline-start column-rule-color column-rule-style column-rule-width border-image-outset border-image-repeat border-image-slice border-image-source border-image-width background-position-x background-position-y mask-border mask-clip mask-composite mask-mode mask-origin mask-type clip-rule fill-opacity fill-rule stroke-opacity stroke-miterlimit stop-color stop-opacity flood-color flood-opacity lighting-color color-interpolation color-rendering shape-rendering shape-image-threshold shape-margin text-anchor dominant-baseline alignment-baseline baseline-shift paint-order vector-effect marker marker-end marker-mid marker-start cx cy r rx ry x y d offset offset-anchor offset-distance offset-position offset-rotate perspective-origin overflow-clip-margin overflow-block overflow-inline overscroll-behavior-x overscroll-behavior-y overscroll-behavior-block overscroll-behavior-inline scroll-margin-bottom scroll-margin-left scroll-margin-right scroll-margin-block scroll-margin-inline scroll-padding-bottom scroll-padding-left scroll-padding-right scroll-padding-block scroll-padding-inline scroll-timeline scroll-timeline-name scroll-timeline-axis view-timeline view-timeline-name view-timeline-axis view-timeline-inset view-transition-class animation-range animation-range-start animation-range-end animation-composition timeline-scope anchor-name anchor-scope position-anchor position-area position-try position-try-fallbacks position-try-order position-visibility interpolate-size field-sizing math-style math-depth contain-intrinsic-size contain-intrinsic-width contain-intrinsic-height contain-intrinsic-block-size contain-intrinsic-inline-size page syntax inherits initial-value system symbols suffix prefix range pad fallback negative additive-symbols speak-as ascent-override descent-override line-gap-override size-adjust font-variant-alternates font-variant-position font-variant-emoji initial-letter tab-size object-view-box corner-shape reading-flow scroll-marker-group scroll-initial-target text-box text-box-trim text-box-edge text-decoration-skip-ink text-underline-position text-justify text-autospace image-orientation caret caret-shape speak bleed marks -ms-filter", p);
}
static void check_css (const Str &s, size_t from, size_t to, const Str &rel, const Site &site, Out &o, bool bare = false)
{
	struct Open { size_t at; };
	std::vector<Open> st;
	size_t i = from, word = from;
	auto statement = [&] (size_t end)					// une declaration, de word a end
	{
		if (st.empty () && !bare) return;
		size_t a = word;
		while (a < end && blank (s[a])) a++;
		while (a + 1 < end && s[a] == '/' && s[a + 1] == '*') { size_t e = s.find ("*/", a); if (e == Str::npos || e >= end) return; a = e + 2; while (a < end && blank (s[a])) a++; }
		if (a >= end || s[a] == '@') return;
		size_t c = a;
		while (c < end && ident_char ((unsigned char) s[c])) c++;
		Str p = lower (s.substr (a, c - a));
		size_t k = c;
		while (k < end && blank (s[k])) k++;
		if (p.empty () || k >= end || s[k] != ':') return;
		if (!known_prop (p)) o.add ("css-prop", a, c - a, p);
		// une autre « propriete: » plus loin, en tete de ligne : il manque un point-virgule
		for (size_t q = k + 1, d = 0; q < end; q++)
		{
			if (s[q] == '(') d++;
			if (s[q] == ')' && d) d--;
			if (s[q] == '"' || s[q] == '\'') { size_t e = s.find (s[q], q + 1); if (e == Str::npos || e >= end) break; q = e; continue; }
			if (s[q] != '\n' || d) continue;
			size_t b = q + 1;
			while (b < end && blank (s[b])) b++;
			size_t e = b;
			while (e < end && ident_char ((unsigned char) s[e])) e++;
			if (e > b && e < end && s[e] == ':' && known_prop (lower (s.substr (b, e - b)))) { o.add ("css-colon", b, e - b, s.substr (b, e - b)); break; }
		}
	};
	while (i < to)
	{
		char c = s[i];
		if (c == '/' && i + 1 < to && s[i + 1] == '*') { size_t e = s.find ("*/", i + 2); if (e == Str::npos || e >= to) { o.add ("js-pair", i, 2, "/*"); return; } i = e + 2; continue; }
		if (c == '"' || c == '\'') { size_t e = i + 1; while (e < to && s[e] != c && s[e] != '\n') e += s[e] == '\\' ? 2 : 1; i = e + 1; continue; }
		if (c == 'u' && s.compare (i, 4, "url(") == 0 && (i == from || !ident_char ((unsigned char) s[i - 1])))
		{
			size_t e = s.find (')', i);
			if (e == Str::npos || e >= to) { i += 4; continue; }
			size_t a = i + 4;
			Str u = trim (s.substr (a, e - a));
			if (u.size () > 1 && (u[0] == '"' || u[0] == '\'')) { u = u.substr (1, u.size () - 2); }
			Link l = follow (rel, u);
			if (l.kind == LK_FILE && target_of (site, l).empty ()) o.add ("resource", a, e - a, l.rel);
			i = e + 1;
			continue;
		}
		if (c == '{') { st.push_back ({ i }); word = i + 1; }
		else if (c == '}')
		{
			statement (i);
			if (st.empty ()) o.add ("css-brace", i, 1, "}");
			else st.pop_back ();
			word = i + 1;
		}
		else if (c == ';') { statement (i); word = i + 1; }
		i++;
	}
	if (bare) statement (to);
	for (const Open &x : st) o.add ("css-brace", x.at, 1, "{");
}

// ---- le JavaScript : les paires, les chaines ---------------------------------------------------------------------------------------------
static void check_js (const Str &s, size_t from, size_t to, Out &o, bool typed)
{
	(void) typed;
	std::vector<std::pair<char, size_t> > st;
	std::vector<Tok> t;
	int state = 0;
	size_t at = from;
	Str part = s.substr (from, to - from);
	std::vector<size_t> inTemplate;
	for (const Str &l : split (part, '\n'))
	{
		int was = state;
		state = lex_line (L_JS, state, l, t);
		if (state == 2 && was != 2) inTemplate.push_back (at + l.rfind ('`'));
		for (const Tok &x : t)
		{
			if (x.k == T_STRING && l[(size_t) x.at] != '`' && was != 2 && (x.len < 2 || l[(size_t) (x.at + x.len - 1)] != l[(size_t) x.at]) && x.at + x.len >= (int) l.size () && (l.empty () || l.back () != '\\'))
				o.add ("js-pair", at + (size_t) x.at, (size_t) x.len, "La chaîne");
			if (x.k != T_PUNCT) continue;
			for (int k = x.at; k < x.at + x.len; k++)
			{
				char c = l[(size_t) k];
				if (c == '(' || c == '[' || c == '{') st.push_back ({ c, at + (size_t) k });
				else if (c == ')' || c == ']' || c == '}')
				{
					char w = c == ')' ? '(' : c == ']' ? '[' : '{';
					if (!st.empty () && st.back ().first == w) { st.pop_back (); continue; }
					if (st.empty ()) o.add ("js-extra", at + (size_t) k, 1, Str (1, c));
					else o.add ("js-pair", st.back ().second, 1, Str (1, st.back ().first));
					return;						// (une seule erreur : la suite en decoule)
				}
			}
		}
		at += l.size () + 1;
	}
	if (state == 1) o.add ("js-pair", to ? to - 1 : 0, 1, "/*");
	else if (state == 2 && !inTemplate.empty ()) o.add ("js-pair", inTemplate.back (), 1, "`");
	else if (!st.empty ()) o.add ("js-pair", st.back ().second, 1, Str (1, st.back ().first));
}

// ---- le JSON ---------------------------------------------------------------------------------------------------------------------------
struct Json
{
	const Str &s; size_t i = 0; Str err = ""; int depth = 0;
	void ws () { while (i < s.size () && blank (s[i])) i++; }
	bool bad (const char *w) { if (err.empty ()) err = w; return false; }
	bool str ()
	{
		if (i >= s.size () || s[i] != '"') return bad ("un texte entre guillemets était attendu");
		for (i++; i < s.size (); i++) { if (s[i] == '\\') i++; else if (s[i] == '"') { i++; return true; } else if (s[i] == '\n') break; }
		return bad ("un guillemet manque");
	}
	bool value ()
	{
		ws ();
		if (++depth > 200) return bad ("trop de niveaux");
		bool ok = false;
		if (i >= s.size ()) ok = bad ("le fichier s'arrête trop tôt");
		else if (s[i] == '{')
		{
			i++; ws ();
			if (i < s.size () && s[i] == '}') { i++; ok = true; }
			else for (;;)
			{
				ws ();
				if (!str ()) break;
				ws ();
				if (i >= s.size () || s[i] != ':') { bad ("« : » était attendu"); break; }
				i++;
				if (!value ()) break;
				ws ();
				if (i < s.size () && s[i] == ',') { i++; continue; }
				if (i < s.size () && s[i] == '}') { i++; ok = true; break; }
				bad ("« , » ou « } » était attendu"); break;
			}
		}
		else if (s[i] == '[')
		{
			i++; ws ();
			if (i < s.size () && s[i] == ']') { i++; ok = true; }
			else for (;;)
			{
				if (!value ()) break;
				ws ();
				if (i < s.size () && s[i] == ',') { i++; continue; }
				if (i < s.size () && s[i] == ']') { i++; ok = true; break; }
				bad ("« , » ou « ] » était attendu"); break;
			}
		}
		else if (s[i] == '"') ok = str ();
		else
		{
			size_t a = i;
			while (i < s.size () && (ident_char ((unsigned char) s[i]) || strchr ("+.", s[i]))) i++;
			Str w = s.substr (a, i - a);
			ok = w == "true" || w == "false" || w == "null" || (!w.empty () && (w[0] == '-' || (w[0] >= '0' && w[0] <= '9')) && w.find_first_not_of ("0123456789+-.eE") == Str::npos);
			if (!ok) { i = a; bad ("une valeur était attendue"); }
		}
		depth--;
		return ok;
	}
};

// ---- la page ---------------------------------------------------------------------------------------------------------------------------
static bool may_miss (const Str &t) { return in_words ("li p dt dd option optgroup tr td th thead tbody tfoot colgroup html body head caption rp rt", t); }
bool tag_shuts (const Str &open, const Str &next);
static void check_link (const Site &site, const Str &rel, const Tag &t, const Attr &a, const Str &href, bool nav, Out &o, const Strs &ids)
{
	Link l = follow (rel, href);
	size_t at = a.vlen ? a.vat : a.at, len = a.vlen ? a.vlen : a.name.size ();
	if (l.kind == LK_EMPTY) { if (nav && t.name == "a") o.add ("link-empty", at, len); return; }
	if (l.kind == LK_ANCHOR || (l.kind == LK_FILE && !l.anchor.empty ()))
	{
		Str f = target_of (site, l);
		const Known *k = f.empty () || f == rel ? 0 : site.known (f);
		const Strs &v = k ? k->ids : ids;
		if ((l.kind == LK_ANCHOR || !f.empty ()) && !l.anchor.empty () && l.anchor != "top" && !begins (l.anchor, ":~:") && l.anchor[0] != '/' && l.anchor[0] != '!' && (l.kind == LK_ANCHOR || f == rel || k) && std::find (v.begin (), v.end (), l.anchor) == v.end ())
		{ o.add ("anchor", at, len, l.anchor); return; }
	}
	if (l.kind != LK_FILE || !target_of (site, l).empty ()) return;
	if (begins (l.rel, "_korin/")) return;
	Str low = lower (l.rel);
	for (const Entry &e : site.files) if (!e.dir && lower (e.rel) == low) { o.add ("case", at, len, l.rel, e.rel); return; }
	if (nav) o.add ("link", at, len, l.rel.empty () ? Str ("index.html") : l.rel, l.rel.empty () || l.rel.back () == '/' ? l.rel + "index.html" : ext_of (l.rel).empty () ? l.rel + "/index.html" : l.rel);
	else o.add ("resource", at, len, l.rel);
}
static void check_page (const Site &site, const Str &rel, const Str &s, Out &o, bool page)
{
	std::vector<Tag> t;
	parse_tags (s, t);
	Strs ids, labels;
	bool program = has (s, "<?") || ext_of (rel) == "cshtml" || ext_of (rel) == "razor";	// (une page faite par un programme : ce qui manque peut venir d'ailleurs)
	bool svg = false, whole = false;
	for (const Tag &x : t)
	{
		if (x.name == "html" || x.name == "head" || x.name == "body") whole = true;
		Str id = x.val ("id");
		if (!id.empty ()) { if (std::find (ids.begin (), ids.end (), id) != ids.end ()) { const Attr *a = x.get ("id"); if (!has (id, "<")) o.add ("twice-id", a->vat, a->vlen, id); } else ids.push_back (id); }
		if (x.name == "label") labels.push_back (x.val ("for"));
	}
	struct Open { size_t k; };
	std::vector<Open> st;
	int h1 = 0, last = 0, inLabel = 0;
	bool title = false, desc = false, view = false, charset = false, inHead = false;
	const size_t errors = o.v.size ();
	for (size_t i = 0; i < t.size (); i++)
	{
		const Tag &x = t[i];
		if (x.name == "svg" || x.name == "math") svg = !x.shut && !x.self;
		if (x.name == "head") inHead = !x.shut;
		if (x.name == "label") inLabel += x.shut ? -1 : 1;
		if (x.end > x.at && s[x.end - 1] != '>') { o.add ("broken", x.at, x.name.size () + 1, x.name); continue; }
		if (!program || page)
		{
			if (x.shut)
			{
				size_t k = st.size ();
				while (k > 0 && t[st[k - 1].k].name != x.name) k--;
				if (!k) { if (!may_miss (x.name) && !is_void (x.name)) o.add ("extra", x.at, x.end - x.at, x.name); continue; }
				for (size_t q = st.size (); q > k; q--) { const Tag &u = t[st[q - 1].k]; if (!may_miss (u.name)) o.add ("unclosed", u.at, u.name.size () + 1, u.name, num ((long long) x.at)); }
				st.resize (k - 1);
				continue;
			}
			if (!is_void (x.name) && !x.self)
			{
				while (!st.empty () && tag_shuts (t[st.back ().k].name, x.name)) st.pop_back ();
				st.push_back ({ i });
			}
		}
		else if (x.shut) continue;
		// la balise elle-meme
		if (!svg && !has (x.name, "-") && !has (x.name, ":"))
		{
			bool ok = false;
			for (const TagWord &w : TAGS) if (x.name == w.name) { ok = true; break; }
			if (!ok) o.add (in_words (OLD_TAGS, x.name) ? "old" : "unknown", x.at, x.name.size () + 1, x.name);
		}
		for (size_t a = 0; a < x.attrs.size (); a++) for (size_t b = 0; b < a; b++) if (x.attrs[a].name == x.attrs[b].name && !has (x.attrs[a].name, "<")) { o.add ("twice-attr", x.attrs[a].at, x.attrs[a].name.size (), x.attrs[a].name); break; }
		// ses liens
		for (const Attr &a : x.attrs)
		{
			bool img = a.name == "src" || a.name == "poster" || (a.name == "data" && x.name == "object");
			bool nav = (a.name == "href" && (x.name == "a" || x.name == "area")) || (a.name == "action" && x.name == "form") || (x.name == "iframe" && a.name == "src");
			if (nav && a.name == "action" && a.value.empty ()) continue;
			if (nav) check_link (site, rel, x, a, a.value, true, o, ids);
			else if (img || (a.name == "href" && x.name == "link" && !in_words ("canonical alternate preconnect dns-prefetch", x.val ("rel")))) { if (!a.value.empty ()) check_link (site, rel, x, a, a.value, false, o, ids); }
			else if (a.name == "srcset") for (const Str &c : split (a.value, ',')) { Str u = trim (c); size_t sp = u.find (' '); check_link (site, rel, x, a, sp == Str::npos ? u : u.substr (0, sp), false, o, ids); }
			else if (a.name == "style" && a.has) check_css (s, a.vat, a.vat + a.vlen, rel, site, o, true);
		}
		if (x.name == "style") check_css (s, x.textAt, x.textAt + x.text.size (), rel, site, o);
		if (x.name == "script" && !x.get ("src"))
		{
			Str ty = x.val ("type");
			if (ty.empty () || ty == "module" || ty == "text/javascript") { if (!has (x.text, "<?")) check_js (s, x.textAt, x.textAt + x.text.size (), o, false); }
			else if (ty == "application/ld+json") { Json j { x.text }; if (!j.value ()) o.add ("json", x.textAt + std::min (j.i, x.text.size ()), 1, j.err); }
		}
		// les gens
		if (x.name == "img" && !x.get ("alt")) o.add ("alt", x.at, 4, base_name (url_decode (x.val ("src"))));
		if (x.name == "html" && trim (x.val ("lang")).empty ()) o.add ("lang", x.at, 5);
		if (in_words ("input select textarea", x.name) && !in_words ("hidden submit reset button image", x.val ("type")) && inLabel <= 0 && !x.get ("aria-label") && !x.get ("aria-labelledby") && !x.get ("title") &&
			(x.val ("id").empty () || std::find (labels.begin (), labels.end (), x.val ("id")) == labels.end ())) o.add ("label", x.at, x.name.size () + 1, x.val ("name").empty () ? "<" + x.name + ">" : x.val ("name"));
		if ((x.name == "a" && x.get ("href")) || x.name == "button")
		{
			size_t e = s.find ("</" + x.name, x.end);
			if (e != Str::npos && !x.get ("aria-label") && !x.get ("title") && !x.get ("aria-labelledby") && trim (replaced (text_only (s, x.end, e), "\xC2\xA0", "")).empty ())
			{
				bool said = has (s.substr (x.end, e - x.end), "<?") || has (s.substr (x.end, e - x.end), "<title");
				for (size_t k = i + 1; k < t.size () && t[k].at < e; k++) if (!trim (t[k].val ("alt")).empty () || t[k].get ("aria-label") || t[k].get ("title")) said = true;
				if (!said) o.add ("no-text", x.at, x.name.size () + 1, x.name);
			}
		}
		if (x.name == "a" && x.val ("target") == "_blank" && !has (x.val ("rel"), "noopener") && !has (x.val ("rel"), "noreferrer") && follow (rel, x.val ("href")).kind == LK_OUT) o.add ("opener", x.at, 2, x.val ("href").substr (0, 60));
		if (x.name.size () == 2 && x.name[0] == 'h' && x.name[1] >= '1' && x.name[1] <= '6')
		{
			int l = x.name[1] - '0';
			if (l == 1) h1++;
			if (last && l > last + 1) o.add ("heading", x.at, 3, x.name, fmt ("h%d", last));
			last = l;
		}
		if (x.name == "title" && !svg) { title = !trim (x.text).empty (); size_t n = 0; for (char c : trim (entities (x.text))) n += ((unsigned char) c & 0xC0) != 0x80; if (page && n > 70) o.add ("title-long", x.at, 6, num ((long long) n)); }
		if (x.name == "meta")
		{
			Str n = lower (x.val ("name"));
			if (x.get ("charset") || same (x.val ("http-equiv"), "content-type")) charset = true;
			if (n == "description" && !trim (x.val ("content")).empty ()) desc = true;
			if (n == "viewport") view = true;
		}
		if (page && x.name == "script" && inHead && x.get ("src") && !x.get ("defer") && !x.get ("async") && x.val ("type") != "module") o.add ("script-head", x.at, 7, x.val ("src"));
		if (page && x.name == "img")
		{
			Link l = follow (rel, x.val ("src"));
			const Entry *e = l.kind == LK_FILE ? site.file (l.rel) : 0;
			if (e && e->size > 600 * 1024) o.add ("heavy-image", x.at, 4, l.rel, size_text (e->size));
			if (l.kind == LK_FILE && (!x.get ("width") || !x.get ("height"))) o.add ("image-size", x.at, 4, base_name (l.rel));
		}
	}
	if (!program || page) for (const Open &x : st) if (!may_miss (t[x.k].name)) o.add ("unclosed", t[x.k].at, t[x.k].name.size () + 1, t[x.k].name, num ((long long) s.size ()));
	if (!whole) return;							// (un bout de page, inclus par une autre)
	if (o.v.size () > errors + 900) return;
	size_t p = 0;
	while (p < s.size () && blank (s[p])) p++;
	if (begins (s, "\xEF\xBB\xBF")) p = 3;
	if ((!program || page) && lower (s.substr (p, 14)) != "<!doctype html" && s.compare (p, 2, "<?") != 0) o.add ("doctype", p, 1);
	if (program && !page) return;
	size_t h = 0;
	for (const Tag &x : t) if (x.name == "head" && !x.shut) h = x.at;
	if (!charset) o.add ("charset", h, 5);
	if (!title) o.add ("title", h, 5);
	if (!view) o.add ("viewport", h, 5);
	if (page && !desc) o.add ("description", h, 5);
	if (page && !h1) o.add ("h1", h, 5);
	if (page && h1 > 1) o.add ("h1-many", h, 5, num (h1));
}
void check_file (const Site &site, const Str &rel, const Str &s, std::vector<Problem> &out, bool page)
{
	out.clear ();
	Lines at (s);
	Out o = { out, at };
	switch (lang_of (rel))
	{
	case L_HTML: if (is_page (rel)) check_page (site, rel, s, o, page); break;
	case L_CSS: check_css (s, 0, s.size (), rel, site, o); break;
	case L_JS: { Str e = ext_of (rel); if (e == "js" || e == "mjs" || e == "cjs") check_js (s, 0, s.size (), o, false); break; }
	case L_JSON: { Str e = ext_of (rel); if (e == "json" || e == "webmanifest") { Json j { s }; bool ok = j.value (); j.ws (); if (ok && j.i < s.size ()) { ok = false; j.err = "du texte de trop"; } if (!ok) o.add ("json", std::min (j.i, s.size ()), 1, j.err); } break; }
	default: break;
	}
	std::stable_sort (out.begin (), out.end (), [] (const Problem &a, const Problem &b) { return a.line != b.line ? a.line < b.line : a.col < b.col; });
}

} // namespace ws
