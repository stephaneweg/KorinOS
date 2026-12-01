/*
 * world.h -- le monde d'Undervault : neuf lieux dessines a la main (une ligne de texte par rangee de cases),
 * relies par des passages (docs/etude/UNDERVAULT.md). La legende, commune a tous les lieux :
 *
 *   murs   #  le mur du lieu   %  l'autre pierre   T L F R S  le mur a torche, a levier, a fontaine, a runes, secret
 *          H  maison (colombages)   E  maison et sa porte   N  maison et sa fenetre   M  rempart (creneaux)
 *          Y  arbres   K  roche   P  palissade
 *   sols   .  le sol du lieu   ,  l'herbe   :  la terre   ;  les paves   ~  l'eau (infranchissable)   =  planches
 *          _  dalle a pression
 *   portes D  porte   1 2 3 4  a serrure (fer, or, rouge, la poterne)   G  grille (levier ou dalle)
 *   passages  < > ^ v ( ) { }  : la table exits du lieu dit ou ils menent ; < et > sont des escaliers
 *   decor  t arbre  u buisson  q rocher  O puits  x tonneaux  y panneau  X enclume  Q pierre levee  C cristal
 *          B coffre (la table chests, dans l'ordre de lecture)  U etal  Z statue
 *   objets h soin  m mana  k o r cles de fer, d'or, rouge  $ gemme  n inscription  w l'arme du lieu  v herbe de lune
 *          * or  + minerai d'etoile  j cle de la poterne
 *   ennemis  a gelee  b rat  c squelette  d araignee  e spectre  f golem  z Vorgath  g loup  i chauve-souris
 *          l garde  p araignee geante
 *   habitants  5 6 7 8 9 0 @ : la table npcs du lieu
 *
 * Les leviers et les dalles, dans l'ordre de lecture, levent les grilles dans le meme ordre. Verification :
 * sh tools/undervault/run.sh check.
 */

/* les drapeaux de l'histoire */
enum { F_TALKED_MAUD, F_FOUND_EDRIC, F_HEALED, F_LETTER, F_GATE, F_ORE_ASKED, F_BLADE, F_BLESSED, F_POSTERN, F_BOSS,
       F_END, NFLAGS };
#define F_NEVER		(-2)

enum { AK_IN, AK_OUT, AK_CAVE };
enum { A_VILLAGE, A_FOREST, A_CAVE, A_COURT, A_KEEP, A_UV1, A_UV2, A_UV3, A_UV4, NAREAS };

struct exitdef { char ch; int to; char to_ch; int need; const char *msg; };
struct npcdef { char ch; int who, show, hide; };	/* show : visible si ce drapeau est leve (-1 : toujours) ; hide : cache s'il l'est */
struct chestdef { int item, n, gold; };

struct area
{
	const char *name;
	int kind, theme, weapon, respawn;		/* respawn : les ennemis reviennent quand on revient */
	int wall, floor, ceil;				/* les textures de #, de . et du plafond */
	struct skydef sky;
	uint32_t fog;					/* la couleur de la brume (dehors) */
	float fogk, ambient;
	const char *notes[3], *signs[3];
	struct exitdef exits[6];
	struct npcdef npcs[8];
	struct chestdef chests[4];
	const char *rows[34];
};

#define NOSKY		{ 0, 0, 0, 0 }

static const struct area areas[NAREAS] = {
	/* ---- 0 : Valcendre, le bourg ---- */
	{ "Valcendre", AK_OUT, 0, -1, 0, TX_HOUSE, TX_GRASS, 0,
	  { 0x3E6EB8, 0xC8D8E8, 0xF4F4F8, 0x5A7A6A }, 0xB8C8D8, 0.045f, 1.0f,
	  { 0 }, { "Valcendre. Ouest : la forêt de Brumesaule. Est : la grotte des Murmures. Nord : le château de Hautebraise." },
	  { { '^', A_COURT, 'v', F_GATE, "Le sergent Aldo garde le portail du nord : personne ne passe sans l'accord de l'Ancienne." },
	    { '(', A_FOREST, ')', -1, 0 },
	    { ')', A_CAVE, '(', F_HEALED, "Un éboulis récent bouche le chemin de l'est. Edric le chasseur connaît peut-être un passage." },
	    { 'v', A_VILLAGE, 'v', F_NEVER, "La route du sud ramène chez vous. Pas avant d'avoir sauvé Valcendre." } },
	  { { '6', N_MAUD, -1, -1 }, { '7', N_PIM, -1, -1 }, { '8', N_BERTHE, -1, -1 }, { '9', N_HILDE, -1, -1 },
	    { '5', N_ALDO, -1, -1 }, { '0', N_TOBIN, -1, -1 }, { '@', N_EDRIC, F_HEALED, -1 } },
	  { { 0 } },
	  {
		"YYYYYYYYYYYYYMM^MMYYYYYYYYYY",
		"Y,,,t,,,,,,,,M5:,MY,,,t,,,,Y",
		"Y,HNHNH,,,,,,,,:,,,,,HNHNH,Y",
		"Y,HHHHH,,t,,,,,:,,,,,HHHHH,Y",
		"Y,HHEHH,,,,,;;;;;,,,,HHEHH,Y",
		"Y,,,6,,,,,,,;;O;;,,,,,,7,U,Y",
		"(::::::::::;;;;;;;:::::::::)",
		"Y,,,,,,,0,,,;;;;;@,,,,,,,,,Y",
		"Y,HHHHHH,,,,,,:,,,,,HHHHHH,Y",
		"Y,HNHHNH,,,u,,:,,,,,HNHHNH,Y",
		"Y,HHHEHH,,,,,,:,,,,,HHEHHH,Y",
		"Y,,,,8,,,,,,,,:,,,,,X,9,,,,Y",
		"Y,,t,,,,,,,,,,:,,,,,,,,,t,,Y",
		"Y,,,,,,,,,,,,y:,,,,,,,,,,,,Y",
		"YYYYYYYYYYYYYYvYYYYYYYYYYYYY",
		0 } },
	/* ---- 1 : la foret de Brumesaule ---- */
	{ "La forêt de Brumesaule", AK_OUT, 0, -1, 1, TX_TREES, TX_FOREST, 0,
	  { 0x5A7A8A, 0xA8B8A0, 0xD8E0D0, 0x3A5A3A }, 0x8A9A80, 0.11f, 0.82f,
	  { 0 }, { 0 },
	  { { ')', A_VILLAGE, '(', -1, 0 } },
	  { { '5', N_EDRIC, -1, F_HEALED }, { '6', N_WENNA, -1, -1 } },
	  { { IT_MANA, 1, 40 } },
	  {
		"YYYYYYYYYYYYYYYYYYYYYYYYYYYYYY",
		"Y,,,,,,YYYY,,,,,,,,YYYYY,,,,,Y",
		"Y,Q,Q,,YYY,,,g,,,,,,YYY,,v,,,Y",
		"Y,,6,,,,YY,,,YYYY,,,,,,,,YY,,Y",
		"Y,Q,Q,,,,,,,,YYYYY,,,t,,,YYY,Y",
		"YY,,,,,,YY,,,,YY,,,,,,,,,,,,,)",
		"Y,,,,t,,YYY,,,,,,,,,,t,,,,,,,Y",
		"YYYYYYYY~~~~~~=~~~~~~~~~~~~~YY",
		"Y,,,,,,,,,,,,,:,,,,,d,,,,,,,,Y",
		"Y,,YYY,,,,v,,,:,,,,YYYY,,,,,,Y",
		"Y,,YYY,,g,,,,,:,,,,YYYY,,B,,,Y",
		"Y,,,,,,,,,,,,,:,,,,,,,,,,,,,,Y",
		"YYYYY,,,t,,,YY:YY,,,,t,,,YYYYY",
		"Y,,,,,,,,,,YYY:YYY,,,,,,,,,,,Y",
		"Y,p,,,,YY,,,,,:,,,,,YY,,,,v,,Y",
		"Y,,,,,YY,,,,,,:,,,,,,YY,,,,,,Y",
		"Y,,,,,,,,,,,,,5,,,,,,,,,,,,,,Y",
		"Y,,,,,,,,,,HHHEHHH,,,,,,,,,,,Y",
		"YYYYYYYYYYYHHHHHHHYYYYYYYYYYYY",
		0 } },
	/* ---- 2 : la grotte des Murmures ---- */
	{ "La grotte des Murmures", AK_CAVE, 0, -1, 0, TX_ROCK, TX_CAVEFLOOR, TX_CAVECEIL,
	  NOSKY, 0, 0, 0,
	  { 0 }, { 0 },
	  { { '(', A_VILLAGE, ')', -1, 0 }, { '^', A_COURT, '{', -1, 0 } },
	  { { 0 } },
	  { { IT_HEAL, 1, 60 } },
	  {
		"KKKKKKKKKKKKKKKKKKKKKKKKKK",
		"K....KKKKK.....KKKK...C..K",
		"K.i..KKKK...a....KK......K",
		"K....K......KKK.....K..i.K",
		"KK..KK.C....KKK..KKK...KKK",
		"(.....K......a.....KKK...K",
		"K.....K..KKKKK.....K+K...K",
		"KK.KKK..KK...d.....K.K..KK",
		"K..C.....KK.........i....K",
		"K..KKKKK....KKKKKK..KKK..K",
		"K.a.....B..KK.p..K..K...^K",
		"K...KKK.....K.....C...j..K",
		"KKKKKKKKKKKKKKKKKKKKKKKKKK",
		0 } },
	/* ---- 3 : la cour de Hautebraise ---- */
	{ "La cour de Hautebraise", AK_OUT, 0, -1, 0, TX_RAMPART, TX_COBBLE, 0,
	  { 0x4A2830, 0xD08050, 0x8A5048, 0x3A2A2A }, 0x8A5A48, 0.07f, 0.85f,
	  { 0 }, { 0 },
	  { { 'v', A_VILLAGE, '^', -1, 0 }, { '{', A_CAVE, '^', -1, 0 }, { '}', A_KEEP, 'v', -1, 0 } },
	  { { 0 } },
	  { { 0 } },
	  {
		"MMMMMMMMMMMM}MMMMMMMLMMMMM",
		"M.....l....;....l........M",
		"M..Z.......;.......Z.....M",
		"M..........;.............M",
		"M..Z.......;.......Z..c..M",
		"M..........;e............M",
		"M..........;.............M",
		"MMMMM4MMMMMGMMMMMMMMMMMMMM",
		"M..........;.........xx..M",
		"M..c.......;.............M",
		"M....{.....;......l......M",
		"M..........;.............M",
		"M...t......;.......c.....M",
		"MMMMMMMMMMMvMMMMMMMMMMMMMM",
		0 } },
	/* ---- 4 : le donjon de Hautebraise ---- */
	{ "Le donjon de Hautebraise", AK_IN, 0, -1, 0, TX_WALL + 1, TX_PLANKS, TX_CEIL,
	  NOSKY, 0, 0, 0,
	  { "Chronique de Hautebraise : « Les nains scellèrent la Braise sous le château. Vorgath, le Seigneur des Cendres, s'en nourrit. Seule une lame forgée dans le minerai d'étoile le blesse vraiment. »",
	    "Sur le trône, une lettre du seigneur disparu : « La Braise me parle. Je descends. »" }, { 0 },
	  { { 'v', A_COURT, '}', -1, 0 }, { '>', A_UV1, '<', -1, 0 } },
	  { { 0 } },
	  { { IT_HEAL, 2, 40 } },
	  {
		"##########T#########",
		"#..n....#.....#...>#",
		"#.......D..c..D....#",
		"#..B....#.....#..l.#",
		"####D#######D#######",
		"#........Z.........#",
		"#..l...............#",
		"#.......n..........#",
		"#........c.........#",
		"#########v##########",
		0 } },
	/* ---- 5 a 8 : Undervault ---- */
	{ "Les Caves d'Ombrelune", AK_IN, 0, WP_SWORD, 0, TX_WALL, TX_FLOOR, TX_CEIL,
	  NOSKY, 0, 0, 0,
	  { "Gravé dans la pierre : « Ceux qui descendent cherchent la Braise. Ceux qui remontent l'ont éteinte. »" }, { 0 },
	  { { '<', A_KEEP, '>', -1, 0 }, { '>', A_UV2, '<', -1, 0 } },
	  { { 0 } }, { { 0 } },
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
	{ "Les Ossuaires", AK_IN, 1, WP_STAFF, 0, TX_WALL + 2, TX_FLOOR + 1, TX_CEIL + 1,
	  NOSKY, 0, 0, 0,
	  { "Un carnet déchiré : « Dans la salle du gardien, le mur fendu sonne creux. »",
	    "« Le Seigneur des Cendres dort sous les Halles. Ses golems veillent sur lui. »" }, { 0 },
	  { { '<', A_UV1, '>', -1, 0 }, { '>', A_UV3, '<', -1, 0 } },
	  { { 0 } }, { { 0 } },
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
	{ "Les Halles Englouties", AK_IN, 2, WP_DAGGERS, 0, TX_WALL + 4, TX_FLOOR + 2, TX_CEIL + 2,
	  NOSKY, 0, 0, 0,
	  { "« Le levier des Halles est derrière la porte de fer, au sud-ouest. »",
	    "« Le levier lève la grille du nord. Le gardien de pierre garde la clé d'or. »" }, { 0 },
	  { { '<', A_UV2, '>', -1, 0 }, { '>', A_UV4, '<', -1, 0 } },
	  { { 0 } }, { { 0 } },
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
	{ "Le Cœur de Cendre", AK_IN, 3, WP_SCEPTER, 0, TX_WALL + 6, TX_FLOOR + 3, TX_CEIL + 3,
	  NOSKY, 0, 0, 0,
	  { "« La clé rouge repose derrière la grille de l'est. Une dalle, sous la poussière, la lève. »" }, { 0 },
	  { { '<', A_UV3, '>', -1, 0 } },
	  { { 0 } }, { { 0 } },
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

/* le depart d'une partie : le bourg, au bout de la route du sud */
#define START_AREA	A_VILLAGE
#define START_EXIT	'v'
