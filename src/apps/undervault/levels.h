/*
 * levels.h -- les quatre niveaux d'Undervault, dessines a la main (une ligne de texte par rangee de cases) :
 *
 *   #  mur            T  mur a torche      L  mur a levier      F  mur a fontaine    R  mur a runes
 *   S  mur secret (s'ouvre quand on le pousse)                  %  mur, l'autre pierre du monde
 *   .  sol            <  le depart          >  l'escalier qui descend                _  dalle a pression
 *   D  porte          1 2 3  porte a serrure (fer, or, rouge)   G  grille (levee par un levier ou une dalle)
 *   h  potion de soin m  potion de mana     k o r  cle de fer, d'or, rouge           $  gemme
 *   n  inscription    w  l'arme du niveau
 *   a  gelee   b  rat   c  squelette   d  araignee   e  spectre   f  golem   z  Vorgath
 *
 * Les leviers et les dalles, dans l'ordre de lecture, levent les grilles dans le meme ordre (le premier levier ou
 * la premiere dalle leve la premiere grille). Verification : sh tools/undervault/run.sh check.
 */

struct level
{
	const char *name;		/* le nom affiche a l'arrivee */
	int theme;			/* 0 pierre grise, 1 ossuaire, 2 mousse, 3 basalte */
	int dir;			/* le regard au depart : 0 nord, 1 est, 2 sud, 3 ouest */
	int weapon;			/* l'arme posee (w) : WP_* */
	const char *notes[3];		/* les inscriptions (n), dans l'ordre de lecture */
	const char *rows[24];
};

enum { WP_SWORD, WP_STAFF, WP_DAGGERS, WP_SCEPTER, WP_N };

static const struct level levels[] = {
	{ "Les Caves d'Ombrelune", 0, 1, WP_SWORD,
	  { "Gravé dans la pierre : « Ceux qui descendent cherchent la Braise. Ceux qui remontent l'ont éteinte. »" },
	  {
		"############T###########",
		"#<..n#.............#..h#",
		"#....D.............D...#",
		"#....#..a..#####...#...#",
		"##D###.....#$..#...##D##",
		"#....#.....D...#.......#",
		"#.h..##T####...#..b....#",
		"#....#.....#####...k...#",
		"##1###..b..#############",
		"#....#.....D.....#.....#",
		"#.$..#.....#..c..#..m..#",
		"#.a..#.....#.....G.....#",
		"#....##L####..w..#.....#",
		"#....D.......#...#..>..#",
		"#########F##############",
		0 } },
	{ "Les Ossuaires", 1, 1, WP_STAFF,
	  { "Un carnet déchiré : « Dans la salle du gardien, le mur fendu sonne creux. »",
	    "« Le Seigneur des Cendres dort sous les Halles. Ses golems veillent sur lui. »" },
	  {
		"####T########T##########",
		"#<.....#.......#.......#",
		"#......D...d...D...c...#",
		"#..n...#.......#.......#",
		"###D####.#.#####S#####.#",
		"#......#.#.#.....#..$..#",
		"#..b...#.#.#..o..#..k..#",
		"#......#...#.....#..d..#",
		"###1####.###############",
		"#..w..##.......c.......#",
		"#.....##..#...#...#....#",
		"#...c.##.....b..._.....#",
		"#..h..##..#...#...#....#",
		"#.....##.......c.......#",
		"##########G######2######",
		"#########.m.#.......####",
		"#########.n.#...>...####",
		"#########.h.#.......####",
		"########################",
		0 } },
	{ "Les Halles Englouties", 2, 1, WP_DAGGERS,
	  { "« Le levier des Halles est derrière la porte de fer, au sud-ouest. »",
	    "« Le levier lève la grille du nord. Le gardien de pierre garde la clé d'or. »" },
	  {
		"###########T############",
		"#<....#...........#....#",
		"#.....D....e......G..f.#",
		"#..n..#...........#....#",
		"###D#######S#######....#",
		"#.....####..h.#####.o..#",
		"#..d..####..m.#####....#",
		"#.....####....#####..w.#",
		"###D####################",
		"#.....#....e.....#.....#",
		"#.....D..........D..k..#",
		"#..d..#..#..#..#.#.d...#",
		"#.....#..........#.....#",
		"#.....#..#..#..#.#.....#",
		"#.....#....e.....#.....#",
		"###1###########2########",
		"#..n..##...............#",
		"#.....##......>........#",
		"#.h...##...m...........#",
		"###L####################",
		0 } },
	{ "Le Cœur de Cendre", 3, 1, WP_SCEPTER,
	  { "« La clé rouge repose derrière la grille de l'est. Une dalle, sous la poussière, la lève. »" },
	  {
		"######T######T##########",
		"#<...#.......#.........#",
		"#....D...e...D....f....#",
		"#.n..#.......#....w....#",
		"###D#####.##############",
		"#.....#...........#....#",
		"#..h..#..L........#..r.#",
		"#.....G...........G....#",
		"#..m..#.....e.....#..c.#",
		"#######.._.......#######",
		"#######.........########",
		"###########3############",
		"#......................#",
		"#...#.....z.......#....#",
		"#......................#",
		"#...#.............#....#",
		"#...........h..........#",
		"######T#########T#######",
		0 } },
};

#define NLEVELS		((int) (sizeof levels / sizeof levels[0]))
