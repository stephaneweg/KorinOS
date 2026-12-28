// defs.cpp -- Booster & Cie : les tables du jeu (defs.h) ; les extensions, les histoires et les quêtes sont dans tales.cpp.
#include "defs.h"
#include <string.h>

namespace kv {

// id, nom, texte, rayon, famille, l, p, niveau, prix, attrait, prix de vente, durée, contenance, bruit, charme, place, pose, drapeaux, entretien
const Def DEFS[] = {
	// le magasin
	{ "till", "Caisse", "On y paie, on y bavarde. Il faut un vendeur, ou votre coup de main.", K_SHOP, F_NONE, 2, 1, 1, 220, 0, 0, 3, 0, 0, 0, S_COUNTER, PO_IDLE, 0, .02f },
	{ "rack_a", "Présentoir à boosters", "Votre dernière extension, bien en vue.", K_SHOP, P_BOOST, 1, 1, 1, 140, 50, 4, 3, 30, 0, 1, S_FRONT, PO_LOOK, 0, .01f },
	{ "shelf_start", "Étagère des kits de départ", "Tout pour commencer : un paquet, une règle, un sourire.", K_SHOP, P_START, 1, 1, 1, 180, 42, 11, 4, 12, 0, 1, S_FRONT, PO_LOOK, 0, .01f },
	{ "shelf_acc", "Étagère d'accessoires", "Pochettes, dés et boîtes. Une carte nue est une carte triste.", K_SHOP, P_ACC, 1, 1, 3, 260, 45, 8, 4, 16, 0, 1, S_FRONT, PO_LOOK, 0, .01f },
	{ "case_a", "Vitrine des cartes à l'unité", "Une carte aimée s'y vend très bien. Une carte oubliée aussi, mais moins cher.", K_SHOP, P_SINGLE, 2, 1, 5, 700, 60, 9, 5, 14, 0, 2, S_TWO, PO_LOOK, 0, .01f },
	{ "goods", "Peluches et figurines", "Les créatures de vos cartes, mais douces.", K_SHOP, P_GOODS, 1, 1, 7, 900, 56, 17, 4, 12, 0, 2, S_FRONT, PO_LOOK, 0, .01f },
	{ "rack_b", "Grand présentoir", "Deux fois plus de boosters, deux fois plus de doigts.", K_SHOP, P_BOOST, 2, 1, 8, 1100, 62, 4, 3, 80, 0, 2, S_TWO, PO_LOOK, 0, .01f },
	{ "acc_b", "Gondole d'accessoires", "Classeurs, tapis de jeu et boîtes à trésors.", K_SHOP, P_ACC, 2, 1, 11, 2200, 58, 12, 4, 36, 0, 2, S_TWO, PO_LOOK, 0, .01f },
	{ "case_b", "Vitrine aux raretés", "On ne touche pas. On respire à côté.", K_SHOP, P_SINGLE, 2, 1, 15, 6500, 78, 24, 6, 20, 0, 5, S_TWO, PO_LOOK, 0, .015f },
	{ "rack_s", "Présentoir fermé à clé", "Une vitre, une clé. Fini de secouer et de peser les boosters.", K_SHOP, P_BOOST, 2, 1, 10, 1900, 60, 4, 4, 70, 0, 2, S_TWO, PO_LOOK, FL_SAFE, .01f },
	{ "limit", "Pancarte « Trois par personne »", "Les scalpeurs la lisent. Ils soupirent. Ils en prennent trois.", K_SHOP, F_NONE, 1, 1, 6, 300, 0, 0, 0, 0, 0, 0, S_NONE, 0, 0, 0 },
	{ "rack_c", "Mur de boosters", "Du sol au plafond. Des gens s'y prennent en photo.", K_SHOP, P_BOOST, 3, 1, 17, 7800, 76, 5, 3, 220, 0, 5, S_TWO, PO_LOOK, 0, .01f },
	{ "start_b", "Îlot des débutants", "Des kits, une table basse et zéro jugement.", K_SHOP, P_START, 2, 1, 13, 3000, 60, 15, 4, 32, 0, 3, S_TWO, PO_LOOK, 0, .01f },
	{ "gacha", "Boule surprise", "On tourne, ça tombe, on en veut une autre.", K_SHOP, F_SNACK, 1, 1, 4, 380, 34, 4, 5, 0, 0, 1, S_FRONT, PO_PLAY, 0, .02f },

	// la salle de jeu
	{ "table_a", "Table de jeu", "Un tapis, deux chaises, une amitié en suspens.", K_PLAY, F_PLAY, 2, 1, 2, 160, 48, 2, 24, 0, 0, 1, S_PAIR, PO_CARDS, FL_SHOP, .01f },
	{ "table_b", "Grande table", "Quatre places. Quelqu'un explique les règles à quelqu'un d'autre.", K_PLAY, F_PLAY, 2, 2, 5, 480, 54, 3, 26, 0, 1, 1, S_FOUR, PO_CARDS, 0, .01f },
	{ "demo", "Table d'initiation", "Des cartes géantes pour apprendre. Les débutants l'adorent.", K_PLAY, F_PLAY, 2, 1, 6, 620, 58, 2, 22, 0, 0, 2, S_PAIR, PO_CARDS, FL_SHOP, .01f },
	{ "trade", "Table des échanges", "« Deux contre une ? » « Trois. » « Tope là. »", K_PLAY, F_PLAY, 2, 1, 8, 900, 60, 3, 18, 0, 0, 2, S_PAIR, PO_CARDS, FL_SHOP, .01f },
	{ "table_c", "Table de tournoi", "Un tapis brodé, un chronomètre, un silence.", K_PLAY, F_PLAY, 2, 1, 12, 1900, 72, 6, 25, 0, 0, 2, S_PAIR, PO_CARDS, 0, .01f },
	{ "table_d", "Longue table de tournoi", "Quatre joueurs, deux duels, quatre mines graves.", K_PLAY, F_PLAY, 2, 2, 18, 5200, 80, 8, 25, 0, 1, 3, S_FOUR, PO_CARDS, 0, .01f },
	{ "film", "Table filmée", "Deux chaises, trois caméras. Les finales s'y jouent, et la foule se serre autour.", K_PLAY, F_PLAY, 3, 2, 14, 6000, 86, 9, 26, 0, 1, 6, S_FILM, PO_CARDS, FL_WATCH, .015f },
	{ "bleacher", "Gradins", "Pour regarder les autres transpirer.", K_PLAY, F_NONE, 2, 1, 10, 900, 0, 0, 0, 0, 0, 2, S_BENCH, PO_SIT, 0, 0 },
	{ "board", "Tableau des rondes", "Qui joue contre qui. Il y a toujours quelqu'un devant.", K_PLAY, F_NONE, 2, 1, 6, 350, 0, 0, 0, 0, 0, 3, S_NONE, 0, FL_WALL, 0 },
	{ "wscreen", "Écran géant", "La table filmée, en trois mètres de large.", K_PLAY, F_NONE, 2, 1, 16, 5000, 0, 0, 0, 0, 1, 6, S_NONE, 0, FL_WALL, .02f },
	{ "trophies", "Vitrine à coupes", "Les compétiteurs s'y arrêtent, et rêvent.", K_PLAY, F_NONE, 1, 1, 9, 1300, 0, 0, 0, 0, 0, 5, S_NONE, 0, 0, 0 },
	{ "podium", "Podium", "Trois marches. Tout le monde veut essayer la plus haute.", K_PLAY, F_NONE, 2, 1, 20, 9000, 0, 0, 0, 0, 0, 9, S_NONE, 0, 0, 0 },

	// la buvette
	{ "vending", "Distributeur", "Des sodas frais, sans personne derrière.", K_SNACK, F_SNACK, 1, 1, 2, 300, 0, 3, 3, 0, 0, 0, S_FRONT, PO_PLAY, FL_DRINK, .02f },
	{ "cookies", "Chariot à goûters", "Donuts, gaufres et doigts collants. Pas sur les cartes !", K_SNACK, F_SNACK, 1, 1, 5, 800, 0, 5, 4, 0, 0, 2, S_FRONT, PO_IDLE, FL_FOOD, .02f },
	{ "buvette", "Buvette", "Chocolats chauds, sandwichs et stratégies à voix basse.", K_SNACK, F_SNACK, 2, 1, 9, 2300, 0, 9, 4, 0, 0, 3, S_TWO, PO_IDLE, FL_FOOD | FL_DRINK, .02f },
	{ "icecart", "Chariot de glaces", "Trois parfums. On hésite toujours entre les trois.", K_SNACK, F_SNACK, 1, 1, 12, 3000, 0, 12, 4, 0, 0, 3, S_FRONT, PO_IDLE, FL_FOOD | FL_DRINK, .02f },
	{ "table2", "Table et deux chaises", "Pour manger assis, donc pour rester plus longtemps.", K_SNACK, F_NONE, 2, 1, 4, 200, 0, 0, 0, 0, 0, 1, S_PAIR, PO_EATSIT, 0, 0 },

	// l'imprimerie : la presse, la découpe, la mise en paquet
	{ "press_a", "Vieille presse", "Elle tousse, elle fume, elle imprime. Un héritage.", K_PRESS, M_PRESS, 2, 1, 1, 400, 0, 0, 6.5f, 12, 1, 0, S_MACH, PO_WORK, 0, .02f },
	{ "cut_a", "Massicot", "Chlac. Une feuille devient neuf cartes.", K_PRESS, M_CUT, 1, 1, 1, 250, 0, 0, 5.5f, 12, 1, 0, S_MACH, PO_WORK, 0, .02f },
	{ "pack_a", "Ensacheuse", "Dix cartes, un sachet, un petit bruit de surprise.", K_PRESS, M_PACK, 1, 1, 1, 300, 0, 0, 5.5f, 12, 1, 0, S_MACH, PO_WORK, 0, .02f },
	{ "press_b", "Presse offset", "Quatre couleurs et presque pas de fumée.", K_PRESS, M_PRESS, 2, 1, 9, 3200, 0, 0, 6, 32, 1, 0, S_MACH, PO_WORK, 0, .015f },
	{ "cut_b", "Découpe automatique", "Elle ne se trompe jamais de coin. Presque jamais.", K_PRESS, M_CUT, 1, 1, 9, 2000, 0, 0, 5, 32, 1, 0, S_MACH, PO_WORK, 0, .015f },
	{ "pack_b", "Ensacheuse rapide", "Elle avale des cartes et rend des boosters.", K_PRESS, M_PACK, 1, 1, 10, 2300, 0, 0, 5, 32, 1, 0, S_MACH, PO_WORK, 0, .015f },
	{ "press_c", "Rotative", "Un rouleau, un rugissement, une montagne de cartes.", K_PRESS, M_PRESS, 3, 1, 17, 16000, 0, 0, 5, 90, 2, 0, S_MACH, PO_WORK, 0, .012f },
	{ "cut_c", "Découpe au laser", "On sent à peine le roussi.", K_PRESS, M_CUT, 1, 1, 18, 9500, 0, 0, 4.5f, 90, 1, 0, S_MACH, PO_WORK, 0, .012f },
	{ "pack_c", "Ligne d'ensachage", "Un bras robot très consciencieux.", K_PRESS, M_PACK, 2, 1, 19, 12000, 0, 0, 4.5f, 90, 1, 0, S_MACH, PO_WORK, 0, .012f },
	{ "pallet", "Palette", "Les boosters prêts à vendre. Le magasin se sert ici tout seul : garnir un présentoir vide la palette. Le camion des commandes aussi.", K_PRESS, F_NONE, 1, 1, 1, 60, 0, 0, 0, 400, 0, 0, S_NONE, 0, 0, 0 },
	{ "pallet_b", "Rayonnage à cartons", "Trois étages de boosters prêts à vendre. Les présentoirs et le camion s'y servent tout seuls.", K_PRESS, F_NONE, 2, 1, 12, 1500, 0, 0, 0, 3000, 0, 0, S_NONE, 0, 0, 0 },
	{ "paper", "Réserve de papier", "En gros, le papier coûte 10 % de moins.", K_PRESS, F_NONE, 1, 1, 6, 600, 0, 0, 0, 0, 0, 0, S_NONE, 0, 0, 0 },
	{ "qc", "Table de contrôle", "Une loupe, une lampe, moitié moins de pannes.", K_PRESS, F_NONE, 1, 1, 11, 1800, 0, 0, 0, 0, 0, 0, S_NONE, 0, 0, .01f },

	// l'atelier
	{ "desk_c", "Bureau de conception", "Une place pour un concepteur, et pour ses vingt brouillons.", K_STUDIO, F_NONE, 2, 1, 1, 350, 0, 0, 0, 0, 0, 0, S_DESK, PO_WORK, 0, .01f },
	{ "desk_a", "Table à dessin", "Une place pour un illustrateur, et de l'encre jusqu'aux coudes.", K_STUDIO, F_NONE, 2, 1, 2, 400, 0, 0, 0, 0, 0, 0, S_DESK, PO_DRAW, 0, .01f },
	{ "ideas", "Mur d'idées", "Des bouts de papier et une ficelle rouge. Les cartes y gagnent en plaisir.", K_STUDIO, F_NONE, 2, 1, 5, 600, 0, 0, 0, 0, 0, 2, S_NONE, 0, FL_WALL, 0 },
	{ "testtab", "Table de test", "On y casse les règles avant les joueurs. Un meilleur équilibre.", K_STUDIO, F_NONE, 1, 1, 7, 1100, 0, 0, 0, 0, 0, 0, S_NONE, 0, 0, 0 },
	{ "coffee", "Coin café", "L'atelier avance un peu plus vite.", K_STUDIO, F_NONE, 1, 1, 8, 1200, 0, 0, 0, 0, 0, 1, S_NONE, 0, 0, .01f },
	{ "lightbox", "Table lumineuse", "Les dessins y prennent des couleurs.", K_STUDIO, F_NONE, 1, 1, 12, 2600, 0, 0, 0, 0, 0, 1, S_NONE, 0, 0, .01f },
	{ "library", "Bibliothèque des mondes", "Trois mille légendes. On en emprunte une par extension.", K_STUDIO, F_NONE, 2, 1, 16, 5200, 0, 0, 0, 0, 0, 3, S_NONE, 0, 0, 0 },

	// les décors
	{ "bin", "Poubelle", "Deux fois moins d'emballages par terre.", K_DECOR, F_NONE, 1, 1, 2, 60, 0, 0, 0, 0, 0, 0, S_NONE, 0, FL_BIN, 0 },
	{ "bench_s", "Banc", "On y ouvre ses boosters, tout de suite, là.", K_DECOR, F_NONE, 1, 1, 1, 70, 0, 0, 0, 0, 0, 1, S_BENCH, PO_SIT, 0, 0 },
	{ "plant_a", "Cactus", "Le seul client qui ne demande rien.", K_DECOR, F_NONE, 1, 1, 1, 40, 0, 0, 0, 0, 0, 2, S_NONE, 0, 0, 0 },
	{ "plant_c", "Grande plante", "Un peu de vert entre deux rayons.", K_DECOR, F_NONE, 1, 1, 3, 110, 0, 0, 0, 0, 0, 3, S_NONE, 0, 0, 0 },
	{ "lamp", "Lampadaire", "Une lumière chaude, un coin tranquille.", K_DECOR, F_NONE, 1, 1, 4, 160, 0, 0, 0, 0, 0, 3, S_NONE, 0, 0, 0 },
	{ "rug_a", "Tapis rond", "On marche dessus, on ne s'en plaint pas.", K_DECOR, F_NONE, 2, 1, 3, 100, 0, 0, 0, 0, 0, 1, S_NONE, 0, FL_RUG, 0 },
	{ "rug_b", "Tapis carré", "Le même, avec des angles.", K_DECOR, F_NONE, 2, 1, 4, 120, 0, 0, 0, 0, 0, 1, S_NONE, 0, FL_RUG, 0 },
	{ "armchair", "Fauteuil", "Une place pour les parents fatigués.", K_DECOR, F_NONE, 1, 1, 6, 300, 0, 0, 0, 0, 0, 3, S_BENCH, PO_SIT, 0, 0 },
	{ "sofa", "Canapé", "Trois coussins, deux places, une sieste.", K_DECOR, F_NONE, 2, 1, 8, 520, 0, 0, 0, 0, 0, 4, S_BENCH, PO_SIT, 0, 0 },
	{ "poster0", "Affiche « Le dragon »", "Au mur.", K_DECOR, F_NONE, 1, 1, 1, 40, 0, 0, 0, 0, 0, 1, S_NONE, 0, FL_WALL, 0 },
	{ "poster1", "Affiche « Le fantôme »", "Au mur.", K_DECOR, F_NONE, 1, 1, 2, 50, 0, 0, 0, 0, 0, 1, S_NONE, 0, FL_WALL, 0 },
	{ "poster2", "Affiche « Le robot »", "Au mur.", K_DECOR, F_NONE, 1, 1, 4, 70, 0, 0, 0, 0, 0, 1, S_NONE, 0, FL_WALL, 0 },
	{ "poster3", "Affiche « Le dino »", "Au mur.", K_DECOR, F_NONE, 1, 1, 5, 80, 0, 0, 0, 0, 0, 1, S_NONE, 0, FL_WALL, 0 },
	{ "frames", "Cartes encadrées", "Les toutes premières. Avec la faute d'orthographe.", K_DECOR, F_NONE, 2, 1, 6, 260, 0, 0, 0, 0, 0, 3, S_NONE, 0, FL_WALL, 0 },
	{ "clockw", "Grande horloge", "Elle avance toujours trop vite.", K_DECOR, F_NONE, 1, 1, 5, 130, 0, 0, 0, 0, 0, 2, S_NONE, 0, FL_WALL, 0 },
	{ "bookshelf", "Étagère", "Des livres que tout le monde a promis de lire.", K_DECOR, F_NONE, 1, 1, 6, 150, 0, 0, 0, 0, 0, 2, S_NONE, 0, FL_WALL, 0 },
	{ "n_star", "Enseigne étoile", "Au mur. Elle brille vraiment le soir.", K_DECOR, F_NONE, 1, 1, 3, 180, 0, 0, 0, 0, 0, 3, S_NONE, 0, FL_WALL, 0 },
	{ "n_cards", "Enseigne « Cartes »", "Au mur. Tout est dit.", K_DECOR, F_NONE, 2, 1, 7, 420, 0, 0, 0, 0, 0, 4, S_NONE, 0, FL_WALL, 0 },
	{ "n_open", "Enseigne « Open »", "Au mur, de préférence près de l'entrée.", K_DECOR, F_NONE, 2, 1, 9, 560, 0, 0, 0, 0, 0, 4, S_NONE, 0, FL_WALL, 0 },
	{ "bunting", "Guirlande de fanions", "Au mur. C'est la fête, même le mardi.", K_DECOR, F_NONE, 2, 1, 4, 150, 0, 0, 0, 0, 0, 2, S_NONE, 0, FL_WALL, 0 },
	{ "balloons", "Bouquet de ballons", "Pour les anniversaires et les autres jours.", K_DECOR, F_NONE, 1, 1, 6, 200, 0, 0, 0, 0, 0, 3, S_NONE, 0, 0, 0 },
	{ "banner", "Bannière d'extension", "Aux couleurs de votre dernière sortie.", K_DECOR, F_NONE, 1, 1, 3, 140, 0, 0, 0, 0, 0, 3, S_NONE, 0, 0, 0 },
	{ "cutout", "Silhouette en carton", "On passe la tête, on prend la photo, on s'excuse.", K_DECOR, F_NONE, 1, 1, 8, 480, 0, 0, 0, 0, 0, 4, S_NONE, 0, 0, 0 },
	{ "knight", "Le chevalier de l'entrée", "Il garde la porte. Personne ne sait contre quoi.", K_DECOR, F_NONE, 1, 1, 10, 1100, 0, 0, 0, 0, 0, 5, S_NONE, 0, 0, 0 },
	{ "bigpack", "Booster géant", "Il est plein. On ne l'ouvrira pas.", K_DECOR, F_NONE, 1, 1, 13, 2200, 0, 0, 0, 0, 0, 6, S_NONE, 0, 0, 0 },
	{ "dragon", "Le grand dragon", "Il s'appelle Gérard. Il aime les enfants, dans le bon sens.", K_DECOR, F_NONE, 2, 2, 16, 5200, 0, 0, 0, 0, 0, 11, S_NONE, 0, 0, 0 },
	{ "aquarium", "Aquarium", "Les poissons regardent les gens jouer.", K_DECOR, F_NONE, 2, 1, 19, 6800, 0, 0, 0, 0, 0, 10, S_NONE, 0, 0, .01f },
	{ "fountain", "Fontaine à jetons", "On y jette un jeton pour tirer la bonne carte.", K_DECOR, F_NONE, 2, 2, 22, 11000, 0, 0, 0, 0, 0, 13, S_NONE, 0, 0, .01f },
	{ "goldcard", "La carte en or", "Un exemplaire. Hors tournoi. Hors de prix.", K_DECOR, F_NONE, 1, 1, 28, 300000, 0, 0, 0, 0, 0, 20, S_NONE, 0, 0, 0 },
};
const int NDEFS = (int) (sizeof DEFS / sizeof *DEFS);
int defOf (const char *id) { for (int i = 0; i < NDEFS; i++) if (!strcmp (DEFS[i].id, id)) return i; return -1; }

const FamDef FAMS[NFAM] = {
	{ "Divers", 0xa9b4c8, "i_coin", 1 }, { "Boosters", 0x7a5cf0, "pack", 1 }, { "Kits de départ", 0x37b0ff, "startbox", .5f }, { "Accessoires", 0x3cc48a, "binder", .5f }, { "Cartes à l'unité", 0xffb52e, "case_a", .5f },
	{ "Peluches", 0xff7ab0, "goods", .5f }, { "Tables", 0x5fb84a, "table_a", 1 }, { "Buvette", 0xff9a3c, "i_food", .6f }, { "Presse", 0x5d7df0, "press_a", 1 }, { "Découpe", 0xf0705a, "cut_a", 1 }, { "Mise en paquet", 0x2fa89a, "pack_a", 1 },
};

const char *const ZONES[NZONES] = { "Le magasin", "La salle de jeu", "L'atelier", "L'imprimerie" };
const RoomDef ROOMS[NROOMS] = {
	{ "Le magasin", "Une vitrine, une caisse et une cloche au-dessus de la porte.", 10, 14, 10, 8, 0, 1, 1, Z_SHOP, 0 },
	{ "L'atelier", "Là où naissent les cartes.", 10, 7, 10, 7, 0, 1, 1, Z_STUDIO, 0 },
	{ "L'imprimerie", "De la feuille au booster.", 20, 7, 10, 7, 0, 1, 1, Z_PRESS, 0 },
	{ "La salle de jeu", "Des tables, des duels, des amitiés.", 0, 14, 10, 8, 700, 2, 1, Z_PLAY, 1 },
	{ "L'aile du magasin", "Deux fois plus de vitrine sur la rue.", 20, 14, 10, 8, 7000, 7, 2, Z_SHOP, 1 },
	{ "La grande salle", "Assez de place pour un vrai tournoi.", 0, 7, 10, 7, 14000, 9, 2, Z_PLAY, 8 },
	{ "Le grand atelier", "De la lumière pour les illustrateurs, du silence pour les autres.", 10, 0, 10, 7, 24000, 12, 3, Z_STUDIO, 2 },
	{ "La halle d'impression", "Ici, une rotative tient à l'aise.", 20, 0, 10, 7, 38000, 14, 3, Z_PRESS, 4 },
	{ "L'arène", "Des gradins, des caméras et un championnat.", 0, 0, 10, 7, 95000, 19, 4, Z_PLAY, 32 },
};
const StyleDef FLOORS[NFLOORS] = {
	{ "Parquet clair", 0, 1, 1 }, { "Béton ciré", 0, 1, 0 }, { "Moquette de tournoi", 0, 1, 1 }, { "Damier", 40, 2, 1 }, { "Carrelage clair", 60, 4, 1 }, { "Moquette étoilée", 90, 6, 2 }, { "Parquet à chevrons", 100, 8, 2 },
	{ "Moquette lagune", 110, 9, 2 }, { "Bois sombre", 120, 11, 2 }, { "Losanges violets", 150, 13, 3 }, { "Marbre", 200, 16, 3 }, { "Tapis rouge", 240, 19, 4 }, { "Terrazzo", 220, 21, 3 }, { "Mosaïque d'or", 400, 24, 5 },
};
const StyleDef WALLS[NWALLS] = {
	{ "Crème et bois", 0, 1, 1 }, { "Gris atelier", 0, 1, 0 }, { "Nuit de tournoi", 0, 1, 1 }, { "Lagon", 80, 5, 1 }, { "Bleu nuit", 100, 7, 2 }, { "Briques", 120, 9, 2 }, { "Bonbon", 160, 12, 3 }, { "Jungle", 180, 14, 3 }, { "Or et nuit", 260, 18, 4 }, { "Boiseries", 220, 20, 3 },
};

const TypeDef TYPES[NTYPES] = {
	//                                                                                         -    boos  kits  acc   unit  pelu  table
	{ "Débutants", "Les kits, les tables d'initiation, les cartes drôles", "Les parties trop dures", { .5f, 1.0f, 1.7f, .7f, .3f, 1.0f, 1.0f }, .75f, .9f, 1.2f, .7f, { 1.4f, .7f, .8f }, 1, { "girl_a", "man_a", "girl_c", "man_f", "girl_f" } },
	{ "Parents", "Un cadeau tout trouvé, un fauteuil, la propreté", "Les prix forts, le désordre", { .5f, 1.1f, 1.6f, .6f, .2f, 1.6f, .3f }, 1.3f, 1.0f, 1.3f, 1.6f, { 1.4f, .6f, .9f }, 1, { "man_b", "girl_b", "man_d", "girl_d", "girl_e" } },
	{ "Compétiteurs", "Les tournois, l'équilibre, les cartes à l'unité", "Une carte trop forte", { .5f, 1.0f, .2f, 1.3f, 1.4f, .3f, 1.8f }, 1.1f, .9f, .9f, .6f, { .7f, 1.6f, .8f }, 1, { "man_a", "girl_c", "man_c", "girl_e", "man_f" } },
	{ "Créatifs", "L'humour, les idées bizarres, les habitués", "Que tout le monde joue pareil", { .5f, 1.2f, .5f, 1.2f, .8f, .9f, 1.4f }, .95f, 1.2f, 1.0f, .8f, { 1.2f, .9f, 1.1f }, 2, { "girl_f", "man_e", "girl_a", "man_c", "girl_d" } },
	{ "Collectionneurs", "Les beaux dessins, les cartes dorées, les vitrines", "Une rupture, un coin corné", { .5f, 1.6f, .2f, 1.2f, 1.8f, 1.1f, .5f }, 1.7f, 1.3f, .8f, 1.0f, { .8f, .7f, 1.7f }, 2, { "man_e", "girl_e", "man_b", "girl_b", "man_d" } },
	{ "Spéculateurs", "Ce qui sera rare demain", "Les rééditions", { .3f, 1.7f, .1f, .5f, 2.0f, .4f, .1f }, 2.4f, .8f, .6f, .5f, { .5f, .8f, 1.6f }, 3, { "man_d", "girl_d", "man_c", "girl_b", "man_b" } },
};
const char *const FIRST[] = { "Adam", "Agathe", "Alix", "Amine", "Anouk", "Aya", "Basile", "Camille", "Chloé", "Côme", "Diane", "Eden", "Élias", "Emma", "Farah", "Gaspard", "Hugo", "Isaac", "Jade", "Jules", "Karim", "Lena", "Lina", "Louis", "Lucie", "Maël", "Malo", "Mina", "Naël", "Nora", "Noé", "Olga", "Oscar", "Paul", "Rania", "Robin", "Rose", "Sacha", "Salomé", "Sami", "Simon", "Tess", "Théo", "Victor", "Yanis", "Zoé", "Gabin", "Iris" };
const int NFIRST = 48;

const RegDef REGS[NREGS] = {
	{ "Léa", G_NEW, "girl_a", 0, { "« C'est quoi, un booster ? »", "« J'ai compris les règles. Presque toutes. »", "« Hier, j'ai battu mon grand frère. Il a dit que ça ne comptait pas. »", "« Je m'entraîne pour le championnat. Tous les soirs. »" } },
	{ "Marcel", G_COLLECTOR, "man_b", 2, { "« Je regarde, seulement. »", "« Bon. Un classeur. Un seul. »", "« Ma femme demande où est passée la table de la salle à manger. Elle est dessous. »", "« Toutes. Je les ai toutes. Sauf une. »" } },
	{ "Inès", G_CREA, "girl_f", 1, { "« Je filme, ne faites pas attention à moi. »", "« Mes abonnés veulent voir l'atelier. »", "« La vidéo sur la presse a mieux marché que celle sur mon mariage. »", "« On m'a reconnue ici. ICI ! »" } },
	{ "Karl", G_PRO, "man_c", 1, { "« Où sont les tables ? »", "« Votre équilibre est presque bon. »", "« J'ai perdu contre une enfant de dix ans. Je préfère ne pas en parler. »", "« Je lui ai demandé des leçons. À l'enfant. »" } },
	{ "Mamie Jo", G_PARENT, "girl_d", 3, { "« C'est pour mon petit-fils. »", "« C'est encore pour mon petit-fils. »", "« Mon petit-fils n'aime pas les cartes, en fait. »", "« J'ai un tournoi samedi. Mon petit-fils me garde le chat. »" } },
	{ "Sofiane", G_NEW, "man_f", 2, { "« Vous avez des cartes avec des chats ? »", "« J'en ai trouvé une ! »", "« J'ai fait un paquet avec seulement des chats. Il perd toujours. Il est magnifique. »", "« Il a gagné ! LES CHATS ONT GAGNÉ ! »" } },
	{ "Élise", G_SPEC, "girl_e", 2, { "« Ça prend combien par an, une carte ? »", "« J'en garde dix au coffre. »", "« J'ai ouvert un booster, pour voir. C'était… bien. »", "« Je ne revends plus. J'échange. Je ne me reconnais pas. »" } },
	{ "Oscar et sa boîte", G_COLLECTOR, "man_e", 0, { "« Ne touchez pas la boîte. »", "« Vous pouvez regarder la boîte. »", "« Il y a une photo de classe dans la boîte. Et une carte, la même que la vôtre. »", "« Tenez. Je vous donne la carte. Gardez-la bien. »" } },
	{ "Tess", G_CREA, "girl_c", 3, { "« Et si on pouvait jouer les cartes à l'envers ? »", "« J'ai écrit une règle maison. Elle fait douze pages. »", "« On est huit à jouer avec mes règles. »", "« Une de mes idées est dans votre extension. Je l'ai vue. Merci. »" } },
	{ "Les jumeaux", G_PRO, "man_a", 3, { "« On joue l'un contre l'autre. »", "« On fait toujours match nul. »", "« On a fait un paquet différent. C'est la guerre. »", "« Match nul. En finale. »" } },
};

const TradeDef TRADES[NTRADES] = {
	{ "Vendeur", "Tient la caisse et regarnit les rayons.", "host", 30, 1 }, { "Imprimeur", "Porte les cartes d'une machine à l'autre, et répare.", "worker", 34, 1 }, { "Concepteur", "Invente les cartes à son bureau.", "coder", 46, 1 },
	{ "Illustrateur", "Dessine les cartes à sa table.", "artist", 46, 2 }, { "Arbitre", "Aide les joueurs, vide les tables et ramasse les emballages.", "referee", 40, 5 }, { "Coursier", "Charge les commandes et rapporte des cartons au magasin.", "courier", 42, 7 }, { "Vigile", "Arrête les peseurs de boosters et raisonne les scalpeurs.", "guard", 38, 6 },
};
const TraitDef TRAITS[NTRAITS] = {
	{ "Rapide", "Marche et travaille plus vite." }, { "Souriant", "Les clients autour sont plus contents." }, { "Économe", "Son salaire est plus bas." }, { "Apprenti", "Apprend deux fois plus vite." },
	{ "Costaud", "Porte deux fois plus." }, { "Maniaque", "Ramasse les emballages en passant." }, { "Inspiré", "Ses cartes sont meilleures." }, { "Rêveur", "Trouve parfois une idée." },
};

const EventDef EVENTS[NEVENTS] = {
	{ "", "", "", 0, 0, 0, 0, false, false },
	{ "Tournoi du quartier", "Les compétiteurs accourent, l'inscription est payante. Il faut quatre places de jeu.", "trophy", 4, 1, 25, 70, true, true },
	{ "Avant-première", "On ouvre les boosters avant tout le monde. Il faut une extension sortie depuis deux jours au plus.", "pack", 6, 1, 20, 55, true, false },
	{ "Séance de dédicaces", "Un illustrateur, un feutre, une longue file. Les collectionneurs adorent.", "artist", 8, 2, 25, 60, true, false },
	{ "Concours de dessin", "Tous les enfants du quartier. L'atelier y trouve des idées.", "desk_a", 10, 2, 20, 60, true, false },
	{ "Portes ouvertes", "On montre la presse. Tout le monde veut appuyer sur le bouton.", "press_a", 12, 2, 35, 65, true, false },
	{ "Tournoi à thème", "Rien que des cartes de la dernière extension. Il faut huit places de jeu.", "trophy", 13, 3, 35, 75, true, true },
	{ "Grand championnat", "Les meilleurs du pays, des caméras, une coupe. Il faut l'arène et une table filmée.", "bigcup", 20, 4, 60, 95, true, true },
	{ "Vidéo virale", "Quelqu'un a ouvert la carte dorée en direct. Il a crié. On l'a entendu partout.", "i_photo", 5, 1, 0, 70, false, false },
	{ "Bus de touristes", "Vingt touristes, vingt boosters souvenirs.", "bus", 7, 1, 0, 45, false, false },
	{ "Sortie d'école", "Deux classes et un seul professeur.", "i_people", 5, 1, 0, 60, false, false },
	{ "Averse", "On s'abrite chez vous, et on fait une partie.", "i_door", 4, 1, 0, 80, false, false },
	{ "Le magazine", "Le journaliste de « Pioche » prend des notes. Il a déjà corné une carte.", "man_d", 9, 2, 0, 60, false, false },
	{ "Bourrage général", "Toutes les machines ont avalé la même feuille. Trois tapes chacune !", "i_wrench", 6, 1, 0, 40, false, false },
	{ "Une vedette masquée", "Lunettes noires, grand chapeau, trois classeurs. Tout le monde fait semblant de ne rien voir.", "shady", 12, 2, 0, 55, false, false },
};

const char *const CLIENTS[NCLIENTS] = { "Le Dé Pipé", "Librairie Plume", "Au Bon Tirage", "Jeux du Port", "La Pioche", "Kiosque de la gare", "Grand Bazar", "Chez Momo", "La Tour de Cartes", "Supermarché Tutti", "Le Troll Joufflu", "Aéroport, porte 12" };

const LineDef LINES[NLINES] = {
	{ "La même rue", "On connaît les voisins. Ils connaissent la cloche.", "bld1", 1, 1, 1 }, { "Le bord de mer", "Les vacanciers dépensent plus, mais tout coûte plus cher.", "palm", 1.25f, 1, 1.15f }, { "La montagne", "Moins de monde, des travaux à petit prix.", "pine", 1.1f, .9f, .75f }, { "La capitale", "La foule, la vraie. Et les loyers qui vont avec.", "bld3", 1, 1.3f, 1.3f },
};

}
