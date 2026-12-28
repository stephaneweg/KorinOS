// defs.cpp -- Korin Arcade : les tables du jeu (defs.h).
#include "defs.h"
#include <string.h>

namespace kv {

// id, nom, texte, rayon, famille, l, p, niveau, prix, agrément, partie, durée, tickets, bruit, charme, place, pose, drapeaux, entretien
const Def DEFS[] = {
	{ "cab_shoot", "Cosmo Blaster", "Des rangées d'envahisseurs, un canon, trois vies. Tout a commencé là.", K_ARCADE, RETRO, 1, 1, 1, 250, 42, 4, 11, 0, 1, 0, S_FRONT, PO_PLAY, 0, .02f },
	{ "cab_maze", "Glouton", "Un labyrinthe, des fantômes et un appétit sans fond.", K_ARCADE, RETRO, 1, 1, 1, 320, 46, 5, 12, 0, 1, 0, S_FRONT, PO_PLAY, 0, .02f },
	{ "cab_block", "Briques & Blocs", "Encore une ligne, et j'arrête. Promis.", K_ARCADE, RETRO, 1, 1, 2, 420, 50, 6, 13, 0, 1, 0, S_FRONT, PO_PLAY, 0, .02f },
	{ "cab_fight", "Rue de la Baston", "Deux joueurs, un tapis de boutons, zéro pitié.", K_ARCADE, RETRO, 1, 1, 4, 950, 58, 7, 12, 0, 2, 0, S_TWO, PO_HIT, 0, .02f },
	{ "cab_race", "Turbo 86", "La route, le coucher de soleil et une cassette de synthé.", K_ARCADE, RETRO, 1, 1, 6, 1350, 60, 10, 12, 0, 2, 0, S_FRONT, PO_PLAY, 0, .02f },
	{ "cab_table", "La table du bar", "On joue assis, face à face, un soda à la main.", K_ARCADE, RETRO, 1, 1, 8, 1700, 60, 9, 14, 0, 0, 1, S_ENDX, PO_PLAY, 0, .025f },

	{ "pin_a", "Flipper Volcan", "Une bille, des ressorts et une montagne en colère.", K_ARCADE, FLIP, 1, 1, 3, 700, 54, 8, 13, 0, 1, 0, S_FRONT, PO_PLAY, 0, .02f },
	{ "pin_b", "Flipper Pirate", "Trois rampes, un trésor, et le capitaine qui râle.", K_ARCADE, FLIP, 1, 1, 9, 2000, 64, 13, 13, 0, 1, 0, S_FRONT, PO_PLAY, 0, .02f },
	{ "pin_c", "Flipper Cosmos", "Multibille en apesanteur. La légende des flippers.", K_ARCADE, FLIP, 1, 1, 14, 4300, 72, 19, 14, 0, 1, 0, S_FRONT, PO_PLAY, 0, .02f },

	{ "claw", "Pince à peluches", "Elle l'avait. Elle l'AVAIT !", K_ARCADE, TICKETS, 1, 1, 5, 900, 55, 8, 9, 6, 0, 1, S_FRONT, PO_PLAY, FL_CLAW, .02f },
	{ "mole", "Tape-taupe", "Cinq taupes, un maillet, beaucoup de rancune.", K_ARCADE, TICKETS, 1, 1, 7, 1250, 58, 7, 9, 12, 2, 0, S_FRONT, PO_HIT, 0, .02f },
	{ "skee", "Roule-boule", "On vise le trou du haut. On a toujours visé le trou du haut.", K_ARCADE, TICKETS, 1, 2, 8, 1700, 62, 9, 10, 16, 1, 0, S_FRONT, PO_THROW, 0, .02f },
	{ "basket", "Panier fou", "Quarante secondes, un ballon, tout le monde regarde.", K_ARCADE, TICKETS, 1, 2, 10, 2400, 66, 12, 10, 18, 2, 0, S_FRONT, PO_THROW, 0, .02f },
	{ "wheel", "Roue de la chance", "Le clic-clic-clic qui fait battre les cœurs.", K_ARCADE, TICKETS, 1, 1, 11, 2700, 62, 12, 7, 26, 1, 1, S_FRONT, PO_HIT, 0, .02f },
	{ "hammer", "Marteau de force", "Faites sonner la cloche. Ou faites semblant d'avoir mal au dos.", K_ARCADE, TICKETS, 1, 1, 12, 2900, 65, 12, 8, 20, 3, 0, S_FRONT, PO_HIT, 0, .02f },
	{ "pusher", "Cascade de jetons", "Le prochain jeton fait tout tomber. C'est sûr.", K_ARCADE, TICKETS, 1, 1, 13, 3800, 68, 14, 9, 30, 1, 0, S_FRONT, PO_PLAY, 0, .02f },

	{ "foosball", "Baby-foot", "Les roulettes sont interdites. Tout le monde fait des roulettes.", K_ARCADE, DUO, 1, 1, 4, 850, 56, 5, 14, 0, 2, 0, S_ENDX, PO_PLAY, 0, .02f },
	{ "hockey", "Air hockey", "Un palet, un souffle d'air, une amitié en péril.", K_ARCADE, DUO, 2, 1, 5, 1300, 62, 7, 13, 0, 2, 0, S_ENDX, PO_PLAY, 0, .025f },
	{ "billiard", "Billard", "On frotte la craie d'un air expert, puis on rate la blanche.", K_ARCADE, DUO, 1, 2, 9, 2200, 62, 11, 18, 0, 0, 1, S_ENDX, PO_PLAY, 0, .02f },
	{ "bowling", "Mini-bowling", "Une vraie piste, de vraies quilles, de fausses chaussures.", K_ARCADE, DUO, 1, 4, 16, 6500, 76, 20, 15, 10, 3, 0, S_TWO, PO_THROW, 0, .025f },

	{ "racer", "Grand Prix", "Le siège tremble, le volant tire, le cousin crie.", K_ARCADE, SIMU, 1, 2, 15, 5600, 76, 27, 13, 0, 2, 0, S_RIDE, PO_DRIVE, 0, .02f },
	{ "moto", "Moto Fury", "On se penche dans les virages. Même les spectateurs.", K_ARCADE, SIMU, 1, 2, 17, 7000, 78, 31, 13, 0, 2, 0, S_RIDE, PO_DRIVE, 0, .02f },
	{ "ski", "Descente 3000", "La neige sans le froid ni la queue au tire-fesses.", K_ARCADE, SIMU, 1, 2, 19, 8600, 80, 35, 13, 0, 1, 0, S_RIDE, PO_PLAY, 0, .02f },
	{ "cockpit", "Escadron Oméga", "Un cockpit sur vérins. Attachez vos lunettes.", K_ARCADE, SIMU, 2, 2, 22, 13000, 87, 47, 14, 0, 2, 1, S_RIDE, PO_DRIVE, 0, .02f },
	{ "vr", "Arène virtuelle", "Un casque, un ring, et des gens qui boxent le vide.", K_ARCADE, SIMU, 2, 2, 25, 18000, 92, 60, 14, 0, 1, 1, S_RIDE, PO_HIT, 0, .02f },

	{ "dance", "Dance Fever", "Quatre flèches, une foule, et plus aucune dignité.", K_ARCADE, MUSIC, 1, 2, 12, 3500, 74, 17, 12, 0, 3, 1, S_RIDE, PO_DANCE, FL_MUSIC, .02f },
	{ "drums", "Tambours de feu", "Deux tambours, deux amis, un tympan de moins.", K_ARCADE, MUSIC, 2, 1, 18, 7800, 80, 22, 12, 0, 3, 0, S_TWO, PO_HIT, FL_MUSIC, .02f },
	{ "guitar", "Rock Star", "Cinq boutons de couleur et on se croit au stade.", K_ARCADE, MUSIC, 2, 1, 20, 9800, 83, 26, 13, 0, 3, 0, S_TWO, PO_PLAY, FL_MUSIC, .02f },
	{ "karaoke", "Scène karaoké", "Le courage se vend au snack, juste à côté.", K_ARCADE, MUSIC, 2, 2, 24, 16500, 90, 36, 18, 0, 3, 2, S_RIDE, PO_DANCE, FL_MUSIC | FL_BIG, .025f },

	{ "gacha", "Boule surprise", "On tourne, ça tombe, on en veut une autre.", K_ARCADE, F_NONE, 1, 1, 3, 480, 40, 7, 6, 0, 0, 1, S_FRONT, PO_PLAY, 0, .02f },
	{ "photobooth", "Photomaton", "Quatre poses, quatre grimaces.", K_ARCADE, F_NONE, 1, 1, 11, 2300, 66, 17, 9, 0, 0, 2, S_FRONT, PO_WAVE, 0, .02f },

	// le snack
	{ "vending", "Distributeur", "Des sodas frais, sans personne derrière.", K_SNACK, F_NONE, 1, 1, 2, 350, 0, 4, 3, 0, 0, 0, S_FRONT, PO_PLAY, FL_DRINK, .025f },
	{ "popcorn", "Chariot à pop-corn", "L'odeur fait la moitié de la vente.", K_SNACK, F_NONE, 1, 1, 4, 800, 0, 6, 4, 0, 0, 2, S_FRONT, PO_IDLE, FL_FOOD, .025f },
	{ "icecart", "Chariot de glaces", "Trois parfums. On hésite toujours entre les trois.", K_SNACK, F_NONE, 1, 1, 10, 2000, 0, 11, 4, 0, 0, 3, S_FRONT, PO_IDLE, FL_FOOD | FL_DRINK, .025f },
	{ "snackbar", "Comptoir du snack", "Votre carte, vos plats. Il faut un cuisinier, ou votre coup de main.", K_SNACK, F_NONE, 3, 1, 5, 1100, 0, 0, 5, 0, 0, 0, S_COUNTER, PO_IDLE, 0, .02f },
	{ "stove", "Fourneau", "Burgers, frites et tacos.", K_SNACK, F_NONE, 1, 1, 6, 700, 0, 0, 0, 0, 0, 0, S_NONE, 0, FL_MOD, .02f },
	{ "fountain_s", "Fontaine à sodas", "Trois goûts, et le quatrième qu'on fait en mélangeant.", K_SNACK, F_NONE, 1, 1, 7, 600, 0, 0, 0, 0, 0, 0, S_NONE, 0, FL_MOD, .02f },
	{ "oven", "Four", "Pizzas et gaufres.", K_SNACK, F_NONE, 1, 1, 9, 1500, 0, 0, 0, 0, 0, 0, S_NONE, 0, FL_MOD, .02f },
	{ "fridge", "Grand frigo", "Glaces, coupes et sushis. Douze caisses de plus en réserve.", K_SNACK, F_NONE, 1, 1, 13, 2800, 0, 0, 0, 0, 0, 0, S_NONE, 0, FL_MOD, .02f },
	{ "kitchen", "Plan de travail", "Le cuisinier va plus vite avec un évier.", K_SNACK, F_NONE, 1, 1, 8, 900, 0, 0, 0, 0, 0, 0, S_NONE, 0, FL_MOD, .01f },
	{ "shelf_s", "Étagère de réserve", "Douze caisses de plus pour le snack.", K_SNACK, F_NONE, 1, 1, 5, 280, 0, 0, 0, 0, 0, 0, S_NONE, 0, 0, 0 },
	{ "table2", "Table et deux chaises", "Pour manger assis, donc pour rester plus longtemps.", K_SNACK, F_NONE, 2, 1, 5, 220, 0, 0, 0, 0, 0, 1, S_CHAIRS, PO_EATSIT, 0, 0 },
	{ "stools", "Bar et tabourets", "Deux places, peu de sol.", K_SNACK, F_NONE, 1, 1, 7, 320, 0, 0, 0, 0, 0, 1, S_STOOLS, PO_EATSIT, 0, 0 },
	{ "booth", "Banquette", "Le rouge des vrais dîners américains.", K_SNACK, F_NONE, 2, 1, 9, 650, 0, 0, 0, 0, 0, 3, S_BOOTH, PO_EATSIT, 0, 0 },
	{ "menuboard", "Ardoise lumineuse", "Le snack vend un peu plus par personne.", K_SNACK, F_NONE, 2, 1, 6, 450, 0, 0, 0, 0, 0, 2, S_NONE, 0, FL_WALL, 0 },
	{ "snacksign", "Enseigne « Snack »", "Des lettres rouges qui donnent faim.", K_SNACK, F_NONE, 2, 1, 7, 500, 0, 0, 0, 0, 0, 3, S_NONE, 0, FL_WALL, 0 },

	// les lots
	{ "prizebar", "Comptoir à lots", "Six lots en vitrine : les tickets ont enfin un but.", K_PRIZE, F_NONE, 3, 2, 7, 1600, 0, 0, 5, 0, 0, 2, S_SERVE, PO_IDLE, 0, .02f },

	// les coulisses
	{ "bench", "Établi", "Restaurer les bornes du marché, et réparer plus vite.", K_STAFF, F_NONE, 2, 1, 10, 1800, 0, 0, 0, 0, 1, 0, S_NONE, PO_WORK, FL_WORK, .01f },
	{ "rack", "Rayonnage", "Un technicien rend une pièce de plus par recyclage.", K_STAFF, F_NONE, 1, 1, 10, 500, 0, 0, 0, 0, 0, 0, S_NONE, 0, FL_WORK, 0 },
	{ "press", "Presse à pièces", "Fabrique une pièce détachée chaque matin.", K_STAFF, F_NONE, 1, 1, 14, 4200, 0, 0, 0, 0, 2, 0, S_NONE, 0, FL_WORK, .01f },
	{ "desk", "Bureau de création", "Une place pour un créateur.", K_STAFF, F_NONE, 2, 1, 11, 1500, 0, 0, 0, 0, 0, 0, S_NONE, PO_WORK, FL_STUDIO, .01f },
	{ "whiteboard", "Tableau blanc", "Les idées y restent. Certaines sont bonnes.", K_STAFF, F_NONE, 2, 1, 12, 900, 0, 0, 0, 0, 0, 1, S_NONE, 0, FL_STUDIO, 0 },
	{ "coffee", "Coin café", "Le studio avance un peu plus vite.", K_STAFF, F_NONE, 1, 1, 13, 1400, 0, 0, 0, 0, 0, 1, S_NONE, 0, FL_STUDIO, .01f },
	{ "server", "Serveur", "Moins de bugs, plus de petites lumières.", K_STAFF, F_NONE, 1, 1, 17, 5200, 0, 0, 0, 0, 1, 0, S_NONE, 0, FL_STUDIO, .02f },

	// les décors
	{ "bin", "Poubelle", "Deux fois moins de déchets autour.", K_DECOR, F_NONE, 1, 1, 2, 60, 0, 0, 0, 0, 0, 0, S_NONE, 0, FL_BIN, 0 },
	{ "bench_s", "Banc néon", "On souffle, puis on repart jouer.", K_DECOR, F_NONE, 1, 1, 2, 90, 0, 0, 0, 0, 0, 1, S_BENCH, PO_SIT, 0, 0 },
	{ "plant_a", "Cactus", "Le seul client qui ne demande rien.", K_DECOR, F_NONE, 1, 1, 1, 50, 0, 0, 0, 0, 0, 2, S_NONE, 0, 0, 0 },
	{ "plant_c", "Grande plante", "Un peu de vert entre deux écrans.", K_DECOR, F_NONE, 1, 1, 3, 110, 0, 0, 0, 0, 0, 3, S_NONE, 0, 0, 0 },
	{ "lamp", "Lampadaire", "Une lumière chaude, un coin tranquille.", K_DECOR, F_NONE, 1, 1, 4, 160, 0, 0, 0, 0, 0, 3, S_NONE, 0, 0, 0 },
	{ "rug_a", "Tapis rond", "On marche dessus, on ne s'en plaint pas.", K_DECOR, F_NONE, 2, 1, 3, 100, 0, 0, 0, 0, 0, 1, S_NONE, 0, FL_RUG, 0 },
	{ "rug_b", "Tapis carré", "Le même, avec des angles.", K_DECOR, F_NONE, 2, 1, 4, 120, 0, 0, 0, 0, 0, 1, S_NONE, 0, FL_RUG, 0 },
	{ "rope", "Cordon de velours", "Pour faire la queue avec élégance.", K_DECOR, F_NONE, 1, 1, 6, 180, 0, 0, 0, 0, 0, 2, S_NONE, 0, 0, 0 },
	{ "armchair", "Fauteuil", "Une place assise pour les parents fatigués.", K_DECOR, F_NONE, 1, 1, 6, 320, 0, 0, 0, 0, 0, 3, S_BENCH, PO_SIT, 0, 0 },
	{ "sofa", "Canapé", "Trois coussins, deux places, une sieste.", K_DECOR, F_NONE, 2, 1, 8, 520, 0, 0, 0, 0, 0, 4, S_BENCH, PO_SIT, 0, 0 },
	{ "poster0", "Affiche « Envahisseurs »", "Au mur.", K_DECOR, F_NONE, 1, 1, 1, 40, 0, 0, 0, 0, 0, 1, S_NONE, 0, FL_WALL, 0 },
	{ "poster1", "Affiche « Saut et pièces »", "Au mur.", K_DECOR, F_NONE, 1, 1, 2, 50, 0, 0, 0, 0, 0, 1, S_NONE, 0, FL_WALL, 0 },
	{ "poster2", "Affiche « Pleins gaz »", "Au mur.", K_DECOR, F_NONE, 1, 1, 4, 70, 0, 0, 0, 0, 0, 1, S_NONE, 0, FL_WALL, 0 },
	{ "poster3", "Affiche « Le grand duel »", "Au mur.", K_DECOR, F_NONE, 1, 1, 5, 80, 0, 0, 0, 0, 0, 1, S_NONE, 0, FL_WALL, 0 },
	{ "clockw", "Grande horloge", "Elle avance toujours trop vite.", K_DECOR, F_NONE, 1, 1, 5, 130, 0, 0, 0, 0, 0, 2, S_NONE, 0, FL_WALL, 0 },
	{ "bookshelf", "Étagère", "Des livres que tout le monde a promis de lire.", K_DECOR, F_NONE, 1, 1, 6, 150, 0, 0, 0, 0, 0, 2, S_NONE, 0, FL_WALL, 0 },
	{ "n_star", "Néon étoile", "Au mur. Il brille vraiment le soir.", K_DECOR, F_NONE, 1, 1, 3, 180, 0, 0, 0, 0, 0, 3, S_NONE, 0, FL_WALL, 0 },
	{ "n_heart", "Néon cœur", "Au mur. Les photos viennent toutes seules.", K_DECOR, F_NONE, 1, 1, 5, 240, 0, 0, 0, 0, 0, 3, S_NONE, 0, FL_WALL, 0 },
	{ "n_play", "Néon « Play »", "Au mur. Un ordre, presque.", K_DECOR, F_NONE, 2, 1, 7, 420, 0, 0, 0, 0, 0, 4, S_NONE, 0, FL_WALL, 0 },
	{ "n_insert", "Néon « Insert coin »", "Au mur. Tout est dit.", K_DECOR, F_NONE, 2, 1, 9, 600, 0, 0, 0, 0, 0, 5, S_NONE, 0, FL_WALL, 0 },
	{ "n_ghost", "Néon fantôme", "Au mur. Il ne poursuit personne.", K_DECOR, F_NONE, 1, 1, 11, 560, 0, 0, 0, 0, 0, 4, S_NONE, 0, FL_WALL, 0 },
	{ "n_open", "Néon « Open »", "Au mur, de préférence près de l'entrée.", K_DECOR, F_NONE, 2, 1, 6, 380, 0, 0, 0, 0, 0, 4, S_NONE, 0, FL_WALL, 0 },
	{ "speaker", "Enceinte géante", "Les machines de musique plaisent plus autour.", K_DECOR, F_NONE, 1, 1, 10, 900, 0, 0, 0, 0, 2, 1, S_NONE, 0, FL_MUSIC, .01f },
	{ "jukebox", "Juke-box", "Chaque minute, un tube. Tout le monde chante faux.", K_DECOR, F_NONE, 1, 1, 9, 1200, 0, 0, 0, 0, 1, 5, S_NONE, 0, FL_MUSIC, .01f },
	{ "disco", "Boule à facettes", "Elle tourne. On danse.", K_DECOR, F_NONE, 1, 1, 12, 1600, 0, 0, 0, 0, 0, 6, S_NONE, 0, 0, .01f },
	{ "balloons", "Bouquet de ballons", "Pour les anniversaires et les autres jours.", K_DECOR, F_NONE, 1, 1, 6, 200, 0, 0, 0, 0, 0, 3, S_NONE, 0, 0, 0 },
	{ "hero", "Le petit héros", "Poing levé, cape au vent, socle en plastique.", K_DECOR, F_NONE, 1, 1, 8, 900, 0, 0, 0, 0, 0, 5, S_NONE, 0, 0, 0 },
	{ "robot", "Robot d'accueil", "Il dit bonjour. Il ne sait dire que ça.", K_DECOR, F_NONE, 1, 1, 13, 2200, 0, 0, 0, 0, 0, 6, S_NONE, 0, 0, .01f },
	{ "pad", "Manette géante", "Les boutons ne marchent pas. On essaie quand même.", K_DECOR, F_NONE, 2, 1, 10, 1500, 0, 0, 0, 0, 0, 6, S_NONE, 0, 0, 0 },
	{ "trophies", "Vitrine à trophées", "Les compétiteurs s'y arrêtent, et rêvent.", K_DECOR, F_NONE, 1, 1, 14, 2600, 0, 0, 0, 0, 0, 6, S_NONE, 0, 0, 0 },
	{ "dino", "Dino vert", "Il s'appelle Gérard.", K_DECOR, F_NONE, 2, 1, 16, 4800, 0, 0, 0, 0, 0, 9, S_NONE, 0, 0, 0 },
	{ "aquarium", "Aquarium", "Les poissons regardent les gens jouer.", K_DECOR, F_NONE, 2, 1, 18, 6500, 0, 0, 0, 0, 0, 10, S_NONE, 0, 0, .01f },
	{ "fountain", "Fontaine à jetons", "On y jette des jetons. On les ramasse le soir.", K_DECOR, F_NONE, 2, 2, 20, 9500, 0, 0, 0, 0, 0, 12, S_NONE, 0, 0, .01f },
	{ "goldcab", "La borne en or", "Elle ne marche pas. Elle n'en a pas besoin.", K_DECOR, F_NONE, 1, 1, 28, 400000, 0, 0, 0, 0, 0, 20, S_NONE, 0, 0, 0 },

	// ce qui ne s'achète pas ici : les jeux du studio, les raretés
	{ "stu0", "Jeu maison", "", K_HIDDEN, RETRO, 1, 1, 1, 1000, 60, 10, 12, 0, 1, 1, S_FRONT, PO_PLAY, 0, .025f },
	{ "rare0", "Borne rare", "", K_HIDDEN, RETRO, 1, 1, 1, 3000, 80, 20, 12, 0, 1, 4, S_FRONT, PO_PLAY, 0, .02f },
};
const int NDEFS = (int) (sizeof DEFS / sizeof *DEFS);
int defOf (const char *id) { for (int i = 0; i < NDEFS; i++) if (!strcmp (DEFS[i].id, id)) return i; return -1; }

static const struct { const char *id; float k; } KVA[] = {
	{ "cab_shoot", .3f }, { "cab_maze", .3f }, { "cab_block", .3f }, { "cab_fight", .4f }, { "cab_race", .5f }, { "cab_table", .3f }, { "pin_a", .4f }, { "pin_b", .4f }, { "pin_c", .5f }, { "stu0", .4f }, { "rare0", .4f },
	{ "claw", .5f }, { "mole", .5f }, { "skee", .4f }, { "basket", .4f }, { "wheel", .5f }, { "hammer", .4f }, { "pusher", .8f }, { "hockey", .9f }, { "billiard", .1f }, { "bowling", 1.5f },
	{ "racer", 1.8f }, { "moto", 1.8f }, { "ski", 1.5f }, { "cockpit", 3 }, { "vr", 2.5f }, { "dance", 1.5f }, { "drums", 1.2f }, { "guitar", 1.2f }, { "karaoke", 2.5f }, { "gacha", .1f }, { "photobooth", .6f },
	{ "vending", .6f }, { "popcorn", 1.2f }, { "icecart", .8f }, { "snackbar", .6f }, { "stove", 4 }, { "fountain_s", 1 }, { "oven", 5 }, { "fridge", .8f }, { "kitchen", .5f }, { "prizebar", .3f },
	{ "bench", .5f }, { "press", 2 }, { "desk", .4f }, { "coffee", .8f }, { "server", 1.2f }, { "speaker", .5f }, { "jukebox", .5f }, { "disco", .3f }, { "robot", .2f }, { "aquarium", .6f }, { "fountain", .8f },
	{ "lamp", .1f }, { "n_star", .1f }, { "n_heart", .1f }, { "n_play", .1f }, { "n_insert", .1f }, { "n_ghost", .1f }, { "n_open", .1f },
};
float kvaOf (int def)
{
	static float t[256]; static bool ok;
	if (!ok) { ok = true; for (auto &q : KVA) { int k = defOf (q.id); if (k >= 0) t[k] = q.k; } }
	return def >= 0 && def < 256 ? t[def] : 0;
}

const FamDef FAMS[NFAM] = {
	{ "Divers", "", 0xa9b4c8, "i_coin" }, { "Rétro", "Coin rétro", 0x37d0ff, "cab_shoot" }, { "Flippers", "Galerie des flippers", 0xff9a3c, "pin_a" }, { "Tickets", "Fête foraine", 0xffd23c, "i_tick" },
	{ "À deux", "Coin des duels", 0x5fe07a, "hockey" }, { "Simulateurs", "Circuit", 0xff5a5a, "racer" }, { "Musique", "Dancefloor", 0xff62d0, "dance" },
};

const RoomDef ROOMS[NROOMS] = {
	{ "Le garage", "Là où tout commence.", 8, 14, 10, 8, 0, 1, 1, false, 0, 400 },
	{ "L'aile ouest", "De la place pour les coins à thème.", 0, 14, 8, 8, 3000, 4, 1, false, 1, 500 },
	{ "L'aile est", "Côté rue : idéale pour le snack.", 18, 14, 8, 8, 6500, 6, 2, false, 1, 600 },
	{ "La grande salle", "Le cœur du bâtiment.", 8, 7, 10, 7, 14000, 9, 2, false, 1, 900 },
	{ "Le salon ouest", "Calme, au fond.", 0, 7, 8, 7, 28000, 13, 3, false, 2 | 8, 1200 },
	{ "Le salon est", "Assez grand pour une piste de bowling.", 18, 7, 8, 7, 42000, 15, 3, false, 4 | 8, 1400 },
	{ "Le studio", "Créer ses propres jeux.", 0, 0, 9, 7, 22000, 11, 3, true, 8 | 16, 1100 },
	{ "L'atelier", "Restaurer les trouvailles du marché.", 9, 0, 8, 7, 17000, 10, 3, true, 8, 1000 },
	{ "La scène", "Un grand plateau pour les soirs de fête.", 17, 0, 9, 7, 120000, 20, 4, false, 8 | 32, 2400 },
};
const StyleDef FLOORS[NFLOORS] = {
	{ "Moquette cosmique", 0, 1, 1 }, { "Béton ciré", 0, 1, 0 }, { "Damier rouge", 40, 2, 1 }, { "Parquet", 60, 3, 1 }, { "Carrelage clair", 60, 4, 1 }, { "Moquette néon", 90, 6, 2 }, { "Damier noir et blanc", 90, 8, 2 },
	{ "Moquette océan", 110, 9, 2 }, { "Bois sombre", 120, 11, 2 }, { "Losanges violets", 150, 13, 3 }, { "Marbre", 200, 16, 3 }, { "Grille lumineuse", 280, 19, 4 }, { "Terrazzo", 220, 21, 3 }, { "Piste de danse", 400, 24, 5 },
};
const StyleDef WALLS[NWALLS] = {
	{ "Nuit néon", 0, 1, 1 }, { "Gris atelier", 0, 1, 0 }, { "Dîner américain", 60, 3, 1 }, { "Lagon", 80, 5, 1 }, { "Bleu profond", 100, 7, 2 }, { "Briques", 120, 9, 2 }, { "Bonbon", 160, 12, 3 }, { "Jungle", 180, 14, 3 }, { "Or et nuit", 260, 18, 4 }, { "Boiseries", 220, 20, 3 },
};

const Dish DISHES[NDISHES] = {
	{ "f_hotdog", "Hot-dog", "f_hotdog", 3, 9, 1, "", 3, 0, 0, 40 }, { "f_soda", "Soda géant", "f_soda", 1, 6, 1, "", 0, 2, 3, 15 }, { "f_donut", "Donut", "f_donut", 2, 7, 1, "", 0, 3, 0, 25 },
	{ "f_nachos", "Nachos", "f_nachos", 3, 11, 6, "", 3, 0, 0, 35 }, { "f_fries", "Frites", "f_fries", 3, 12, 6, "stove", 3, 0, 0, 35 }, { "f_burger", "Burger", "f_burger", 6, 19, 7, "stove", 3, 0, 0, 60 },
	{ "f_shake", "Milk-shake", "f_shake", 5, 17, 8, "fountain_s", 0, 3, 3, 25 }, { "f_pizza", "Pizza", "f_pizza", 8, 25, 9, "oven", 3, 0, 0, 65 }, { "f_waffle", "Gaufre", "f_waffle", 5, 20, 10, "oven", 0, 3, 0, 35 },
	{ "f_taco", "Tacos", "f_taco", 9, 29, 12, "stove", 3, 0, 1, 60 }, { "f_icecream", "Cornet glacé", "f_icecream", 6, 24, 13, "fridge", 0, 3, 3, 20 }, { "f_sushi", "Sushis", "f_sushi", 16, 46, 16, "fridge", 2, 0, 3, 50 },
	{ "f_sundae", "Coupe géante", "f_sundae", 13, 42, 18, "fridge", 0, 4, 3, 40 }, { "f_ribs", "Ribs au miel", "f_ribs", 22, 64, 21, "oven", 4, 1, 0, 80 },
};
static const int KEEP[NDISHES] = { 6, 40, 4, 15, 12, 5, 7, 7, 6, 5, 25, 3, 14, 5 };
Good goodOf (int g)
{
	if (g == G_CAN) return { "Canettes", "f_can", 1, 60, 2 };
	if (g == G_CORN) return { "Pop-corn", "f_popcorn", 2, 30, 4 };
	const Dish &d = DISHES[g];
	return { d.name, d.model, d.cost, KEEP[g], d.level };
}
const Supplier SUPPLIERS[NSUPPLIERS] = {
	{ "Le marché du quartier", "Livré demain matin. Tout se garde un jour de plus.", "courier", 0, 1, 1, 1, 1, 1 },
	{ "Le grossiste", "15 % moins cher, mais après-demain, et six caisses au moins.", "courier", 1, .85f, 2, 6, 0, 2 },
	{ "Flash", "Dans l'heure, 40 % plus cher. Pour rattraper une rupture.", "courier", 2, 1.4f, 0, 1, 0, 1 },
};
const GridDef GRIDS[NGRIDS] = { { 9.2f, 0 }, { 17.3f, 450 }, { 27.7f, 900 }, { 43.6f, 2400 }, { 55.4f, 4000 }, { 80, 7500 }, { 110, 12000 }, { 160, 20000 } };
const ContractDef CONTRACTS[NCONTRACTS] = {
	{ "Assurance", "3 % de plus sur la facture. Rembourse les amendes et la moitié des invendus.", "i_heart" },
	{ "Tarif de nuit", "Le courant coûte 25 % de moins après 18 h, 12 % de plus avant.", "i_clock" },
	{ "Courant vert", "10 % plus cher. Les clients l'apprécient : la réputation monte un peu chaque jour.", "i_plug" },
};
const char *const BILLNAMES[NBL] = { "Salaires", "Électricité", "Entretien", "Loyer", "Fournisseurs", "Assurance" }, *const BILLICONS[NBL] = { "i_people", "i_bolt", "i_wrench", "i_door", "i_truck", "i_heart" };
const TellDef TELLS[NTELLS] = {
	{ "worker", "Le compteur", "Chaque machine tire sur la ligne, et la ligne a une limite : la jauge, sous l'heure. Si elle déborde trop longtemps, tout saute. Touchez la jauge pour demander plus de puissance." },
	{ "gilda", "L'enveloppe du dimanche", "Chaque dimanche soir, la facture : salaires, courant, entretien, loyer. La pastille de votre argent dit ce qu'il faut garder de côté. Et la première, je t'en paie la moitié." },
	{ "cook", "Le stock du snack", "Ce qu'on vend, il faut l'avoir ! Je t'ai pris de quoi commencer. Ensuite, la commande type repart toute seule chaque soir ; règle-la, ou commande toi-même, dans « Le stock »." },
	{ "worker", "Ça a sauté", "Trop de machines à la fois. Relancez les disjoncteurs, éteignez les plus gourmandes, ou demandez une ligne plus grosse : deux jours de délai." },
	{ "worker", "Deux étoiles, deux idées", "Le grossiste accepte de nous livrer : moins cher, mais un jour plus tard. Et dans « L'énergie », des ampoules LED pour alléger la ligne." },
	{ "host", "Voir plus grand", "Un intendant peut prendre la réserve et les prix en main. Et l'énergie a du neuf : veille automatique, ombrières solaires, contrats. La touche G colore la salle : vert, ça rapporte ; rouge, ça coûte." },
	{ "barnabe", "Bravo. Vraiment.", "Une batterie garde le soleil pour le soir et efface les coupures. Je vous le dis parce que vous l'auriez trouvé. À Mégafun, nous avons un groupe électrogène. Il fume." },
	{ "gilda", "Du nouveau dans la boutique", "Pendant ton absence, j'ai mis de l'ordre : la facture passe le dimanche, le snack a une réserve, et la ligne électrique une limite. Ta puissance et trois jours de réserve sont offerts, et je t'aide pour tout. Pour gérer toi-même : « L'argent »." },
	{ "host", "On fait la grève", "La facture est en retard, chef, et nos salaires sont dessus. On revient dès qu'elle est payée. Gilda prête, si besoin." },
};
const Duo DUOS[] = { { 5, 4, "Le classique" }, { 0, 1, "Le stade" }, { 7, 1, "La soirée film" }, { 8, 10, "La fête foraine" }, { 9, 3, "La fiesta" }, { 2, 6, "Le goûter" }, { 13, 4, "Le grand ranch" }, { 11, 12, "Le chic" } };
const int NDUOS = 8;

const Prize PRIZES[NPRIZES] = {
	{ "Bonbon", "p_candy", 15, 1, 1 }, { "Autocollant", "p_sticker", 25, 2, 1 }, { "Balle rebondissante", "p_ball", 40, 3, 1 }, { "Yo-yo", "p_yoyo", 70, 6, 7 }, { "Porte-clés", "p_keyring", 90, 8, 7 }, { "Ourson", "p_bear", 140, 14, 8 },
	{ "Lunettes de star", "p_glasses", 180, 18, 9 }, { "Frisbee", "p_frisbee", 220, 22, 10 }, { "Casquette", "p_cap", 300, 32, 11 }, { "Lampe à lave", "p_lava", 420, 48, 12 }, { "Ours géant", "p_bigbear", 600, 72, 13 }, { "Skateboard", "p_skate", 800, 98, 15 },
	{ "Casque audio", "p_headset", 1000, 125, 17 }, { "Console de poche", "p_console", 1400, 180, 19 }, { "Drone", "p_drone", 1800, 235, 21 }, { "Guitare", "p_guitar", 2400, 320, 23 }, { "Trottinette", "p_scooter", 3000, 410, 25 }, { "Télé géante", "p_tv", 5000, 700, 28 },
};

const TypeDef TYPES[NTYPES] = {
	//                                                                                       -    rétro flip  tick  duo   simu  music
	{ "Ados", "La danse, la nouveauté, les prix bas", "Attendre", { .8f, .8f, .7f, .8f, 1.2f, 1.2f, 1.5f }, .85f, .6f, 1.1f, .6f, .1f, 1, { "girl_a", "man_a", "girl_f", "man_f", "girl_c" } },
	{ "Familles", "Les tickets, le snack, la propreté", "Le bruit", { 1.2f, .7f, .7f, 1.5f, 1.2f, .8f, .8f }, 1.15f, 1.1f, 1.4f, 1.6f, 1.4f, 1, { "girl_b", "man_b", "girl_d", "man_d", "girl_e" } },
	{ "Nostalgiques", "Les bornes rétro, les flippers, les raretés", "Les prix forts", { .6f, 1.6f, 1.5f, .6f, 1.0f, .7f, .6f }, 1.0f, 1.2f, .9f, 1.0f, .9f, 1, { "man_b", "man_e", "girl_d", "man_d", "girl_b" } },
	{ "Compétiteurs", "Les jeux corsés, les records, les tournois", "Les bugs et les pannes", { .4f, 1.2f, 1.3f, .7f, 1.3f, 1.4f, 1.1f }, 1.2f, .9f, .8f, .8f, .2f, 2, { "man_a", "girl_c", "man_f", "girl_e", "man_c" } },
	{ "Vidéastes", "Les jeux maison, les beaux décors", "Une salle vide", { 1.0f, .9f, .8f, .8f, 1.0f, 1.3f, 1.4f }, 1.1f, .8f, 1.0f, 1.2f, .3f, 3, { "girl_f", "man_e", "girl_a", "girl_d", "man_c" } },
	{ "Collectionneurs", "Les gros lots", "Une vitrine dégarnie", { .8f, .9f, .8f, 1.9f, .6f, .6f, .6f }, 1.4f, 1.3f, .8f, 1.0f, .8f, 2, { "man_e", "girl_e", "man_b", "girl_b", "man_d" } },
};
const char *const FIRST[] = { "Adam", "Agathe", "Alix", "Amine", "Anouk", "Aya", "Basile", "Camille", "Chloé", "Côme", "Diane", "Eden", "Élias", "Emma", "Farah", "Gaspard", "Hugo", "Inès", "Isaac", "Jade", "Jules", "Karim", "Lena", "Lina", "Louis", "Lucie", "Maël", "Malo", "Mina", "Naël", "Nora", "Noé", "Olga", "Oscar", "Paul", "Rania", "Robin", "Rose", "Sacha", "Salomé", "Sami", "Simon", "Tess", "Théo", "Tom", "Victor", "Yanis", "Zoé" };
const int NFIRST = 48;

const TradeDef TRADES[NTRADES] = {
	{ "Animateur", "Vide les caisses et nettoie la salle.", "host", 38, 5 }, { "Technicien", "Répare, entretient et restaure.", "worker", 48, 7 }, { "Cuisinier", "Sert au comptoir du snack.", "cook", 44, 5 }, { "Créateur", "Invente vos jeux au studio.", "coder", 85, 11 }, { "Intendant", "Négocie les prix, évite les ruptures et coupe les veilles inutiles. Hors de l'effectif.", "manager", 95, 13 },
};
const TraitDef TRAITS[NTRAITS] = {
	{ "Rapide", "Marche et travaille plus vite." }, { "Souriant", "Les clients autour sont plus contents." }, { "Économe", "Son salaire est plus bas." }, { "Apprenti", "Apprend deux fois plus vite." },
	{ "Musclé", "Répare ou sert plus vite." }, { "Maniaque", "Nettoie aussi en passant." }, { "Inventif", "Donne de meilleures notes aux jeux." }, { "Chanceux", "Trouve parfois une pièce détachée." },
};

const GenreDef GENRES[NGENRES] = { { "Baston", "Baston" }, { "Course", "Rallye" }, { "Blocs", "Blocs" }, { "Rythme", "Tempo" }, { "Tir", "Blaster" }, { "Plateforme", "Saut" }, { "Aventure", "Quête" }, { "Sport", "Cup" } };
const ThemeDef THEMES[NTHEMES] = { { "Pizza", "Pizza", "f_pizza" }, { "Ninjas", "Ninja", "i_bolt" }, { "Espace", "Cosmo", "i_star" }, { "Pirates", "Pirate", "pin_b" }, { "Zombies", "Zombie", "i_sad" }, { "Bonbons", "Candy", "p_candy" }, { "Robots", "Robo", "robot" }, { "Fantômes", "Fantôme", "n_ghost" }, { "Far West", "Western", "hero" }, { "Plage", "Surf", "p_glasses" } };
const TouchDef TOUCHES[NTOUCHES] = {
	{ "Coop", "On joue à deux, on se dispute à deux.", "Duo", { 2, 0, 1, 1, 2, 1, 2, 1 } }, { "Boss géants", "Ils remplissent l'écran.", "Titan", { 2, 0, 0, 0, 2, 2, 2, 0 } }, { "Secrets", "Des salles cachées partout.", "X", { 0, 1, 0, 0, 1, 2, 2, 0 } },
	{ "Humour", "Le game over fait rire.", "Folie", { 1, 1, 1, 2, 0, 1, 0, 2 } }, { "Musique", "Un thème qu'on siffle pendant trois jours.", "Remix", { 0, 2, 2, 2, 1, 1, 0, 0 } }, { "Classement", "Trois lettres pour l'éternité.", "Champion", { 1, 2, 2, 1, 1, 0, 0, 2 } },
};
const uint8_t MATCH[NGENRES][NTHEMES] = {	// pizza ninja espace pirates zombies bonbons robots fantômes ouest plage
	{ 2, 3, 1, 2, 2, 1, 3, 0, 2, 0 }, { 3, 1, 3, 1, 1, 1, 2, 0, 1, 3 }, { 2, 0, 1, 1, 0, 3, 2, 3, 0, 1 }, { 2, 1, 1, 1, 3, 2, 3, 1, 0, 3 },
	{ 0, 1, 3, 2, 3, 0, 2, 1, 3, 0 }, { 1, 3, 1, 1, 0, 3, 2, 2, 1, 2 }, { 0, 2, 2, 3, 2, 0, 0, 3, 3, 1 }, { 3, 1, 2, 0, 1, 2, 1, 0, 1, 3 },
};
const Dilemma DILEMMAS[NDILEMMAS] = {
	{ "coder", "Il reste des bugs, mais le jeu est jouable. On sort plus tôt ?", { { "Sortir tôt", "Ouvert plus tôt, avec ses surprises.", -.30f, 0, .30f, .1f, 0 }, { "Prendre le temps", "Chaque recoin est poli.", .20f, .4f, -.15f, 0, 0 } } },
	{ "leo", "Et si on ajoutait un boss final ? Un ÉNORME ?", { { "Un boss énorme", "Il fait trois écrans.", .22f, .7f, .10f, .1f, 10 }, { "Rester simple", "Clair et net.", 0, .1f, -.05f, 0, 0 } } },
	{ "coder", "Le stagiaire a eu une idée cette nuit. Elle est… spéciale.", { { "Écouter le stagiaire", "Contre toute attente…", .10f, .6f, .15f, .2f, 0 }, { "Garder le plan", "Le stagiaire boude.", 0, .15f, 0, 0, 0 } } },
	{ "dj", "J'ai un thème génial pour votre jeu. Il me faut juste un vrai studio.", { { "Payer le studio", "Le morceau reste en tête.", .05f, .7f, 0, .15f, 30 }, { "Bip bip maison", "Charmant, dans son genre.", 0, .05f, 0, 0, 0 } } },
	{ "nina", "Je peux filmer les coulisses ? Mes abonnés vont adorer.", { { "Laisser filmer", "Tout le monde en parle déjà.", .12f, 0, 0, .45f, 0 }, { "Garder le secret", "On travaille au calme.", -.08f, .15f, 0, 0, 0 } } },
	{ "coder", "Le jeu est trop dur. Même pour nous.", { { "L'adoucir", "On sourit de nouveau.", .10f, .35f, 0, .05f, 0 }, { "Le laisser tel quel", "Les vrais apprécieront.", 0, .2f, 0, 0, 0 } } },
	{ "worker", "La borne chauffe. Je mets un plus gros ventilateur ?", { { "Un gros ventilateur", "Elle ronronne.", .05f, .1f, -.20f, 0, 15 }, { "Ça ira", "On croise les doigts.", 0, 0, .15f, 0, 0 } } },
	{ "gilda", "De mon temps, il y avait des chats dans les jeux. Mettez des chats.", { { "Mettre des chats", "Tante Gilda est ravie. Les joueurs aussi.", .08f, .45f, .05f, .15f, 0 }, { "Pas de chats", "Tante Gilda s'en souviendra.", 0, .1f, 0, 0, 0 } } },
	{ "coder", "On a perdu une sauvegarde. Deux jours de travail.", { { "Tout refaire, en mieux", "Finalement, c'est mieux.", .25f, .55f, -.10f, 0, 0 }, { "Recoller les morceaux", "Ça tient. À peu près.", .05f, -.1f, .15f, 0, 0 } } },
	{ "barnabe", "Joli projet. Je vous le rachète avant qu'il ne vous ruine ?", { { "Refuser poliment", "L'équipe est remontée à bloc.", -.05f, .35f, 0, .1f, 0 }, { "Lui montrer la porte", "On en parle dans tout le quartier.", 0, .15f, 0, .3f, 0 } } },
	{ "coder", "On ajoute un écran titre animé ?", { { "Avec des étincelles", "Ça brille.", .10f, .4f, .05f, .1f, 8 }, { "Appuyez sur Start", "Sobre.", 0, .05f, 0, 0, 0 } } },
	{ "leo", "J'ai trouvé une astuce pour gagner à tous les coups !", { { "La corriger", "Merci Léo.", .08f, .3f, -.20f, 0, 0 }, { "En faire un secret", "Tout le monde la cherche.", 0, .25f, .10f, .15f, 0 } } },
};

const RareDef RARES[NRARES] = {
	{ "Pionnier", "La toute première du quartier. Son écran grésille en noir et blanc.", 1976, 78, 18 }, { "Fusée 9", "Un compte à rebours, un seul bouton, un silence.", 1978, 80, 20 }, { "Grenouille Express", "Traverser la route. Rater. Recommencer.", 1981, 82, 22 }, { "Le Roi des Tuiles", "On dit que le niveau 256 n'existe pas.", 1982, 84, 24 },
	{ "Disco Dragon", "Un dragon, une boule à facettes, aucune explication.", 1983, 85, 25 }, { "Taxi de Nuit", "Le compteur tourne, la radio aussi.", 1984, 86, 27 }, { "Mamie Kung-Fu", "Interdite dans trois maisons de retraite.", 1985, 88, 29 }, { "Turbo Escargot", "La course la plus lente jamais programmée. Un chef-d'œuvre.", 1986, 89, 31 },
	{ "Marécage", "Personne n'a vu la fin. Personne.", 1987, 90, 33 }, { "Nébuleuse", "Un seul exemplaire connu. Celui-ci.", 1988, 92, 36 }, { "Glacier Zéro", "Le givre sur l'écran n'est pas un effet.", 1989, 93, 38 }, { "La Couronne", "Le prototype perdu. On croyait à une légende.", 1990, 96, 45 },
};

#define G0 { 0, nullptr, 0, nullptr }
#define FP(f) ((int) ST_FAMPLAYS + (int) f)
const StarDef STARS[5] = {
	{ "Le garage", "Quelques bornes, un rideau de fer et une idée.", { G0, G0, G0, G0, G0 } },
	{ "La salle de quartier", "On ne vient plus par hasard.", { { S_MACHINES, nullptr, 14, "Avoir 14 machines" }, { S_DAYGUESTS, nullptr, 75, "75 clients en une journée" }, { S_RATING, nullptr, 36, "Une réputation de 3,6" }, { S_CORNERS, nullptr, 1, "Former un coin à thème" }, { ST_EARNED, nullptr, 12000, "Gagner 12 000 en tout" } } },
	{ "L'arcade", "Une adresse que l'on se donne.", { { S_DAYGUESTS, nullptr, 170, "170 clients en une journée" }, { S_DAYDISHES, nullptr, 90, "90 plats servis en une journée" }, { S_CORNERS, nullptr, 4, "Quatre coins à thème" }, { ST_PRIZES, nullptr, 250, "250 lots remis" }, { S_RATING, nullptr, 39, "Une réputation de 3,9" } } },
	{ "Le palace du jeu", "On traverse la ville pour y jouer.", { { S_BESTGAME, nullptr, 80, "Sortir un jeu noté 8" }, { ST_RARES, nullptr, 3, "Restaurer trois raretés" }, { S_DAYGUESTS, nullptr, 260, "260 clients en une journée" }, { S_FAMILIES, nullptr, 6, "Des machines des six familles" }, { S_DAYMONEY, nullptr, 28000, "28 000 de recette en une journée" } } },
	{ "La légende", "On en parlera encore dans trente ans.", { { ST_WEEKS, nullptr, 8, "Battre Mégafun huit semaines" }, { S_BESTGAME, nullptr, 95, "Sortir un jeu noté 9,5" }, { S_CORNERS, nullptr, 8, "Huit coins à thème" }, { S_DAYGUESTS, nullptr, 330, "330 clients en une journée" }, { S_RATING, nullptr, 45, "Une réputation de 4,5" } } },
};

const PersonDef PEOPLE[NPEOPLE] = {
	{ "Tante Gilda", "Propriétaire du garage", "gilda", 0 }, { "Léo", "Le record du quartier", "leo", 0 }, { "Nina", "Vidéaste", "nina", 0 }, { "Barnabé", "Patron de Mégafun", "barnabe", 0 }, { "Zoé", "Animatrice", "host", 0 },
	{ "Marcel", "Cuisinier", "cook", 0 }, { "Isa", "Technicienne", "worker", 0 }, { "Robert", "Collectionneur", "man_b", 2 }, { "DJ Pixel", "DJ", "dj", 0 },
};

const QuestDef QUESTS[] = {
	{ W_GILDA, 1, 1, -1, "Le garage de tante Gilda", "Mon garage prend la poussière et mes deux vieilles bornes aussi. Installe-en une de plus, et ouvre la porte !", { { ST_PLACED, nullptr, 1, "Installer une machine" }, { ST_PLAYS, nullptr, 5, "Laisser jouer 5 parties" }, G0 }, 150, 10, 0, "Ça sent déjà moins le renfermé." },
	{ W_GILDA, 1, 1, 0, "La monnaie, s'il te plaît", "Une borne pleine ne prend plus de pièces. Passe la souris d'une machine à l'autre pour tout ramasser d'un coup.", { { ST_COLLECT, nullptr, 5, "Vider 5 caisses" }, { S_COMBO, nullptr, 2, "Vider 2 caisses d'affilée" }, G0 }, 150, 10, 0, "Tu as le coup de main de ton oncle." },
	{ W_ISA, 1, 1, 1, "Une bonne tape", "Une machine qui fume, c'est une machine qui veut une tape. Trois petits coups au bon endroit.", { { ST_REPAIR, nullptr, 1, "Réparer une machine" }, { ST_CLEAN, nullptr, 3, "Ramasser 3 déchets" }, G0 }, 200, 15, 2, "Tu tapes bien. Je garde ton numéro." },
	{ W_GILDA, 2, 1, 2, "Un peu de tenue", "Des murs nus, un sol nu… On dirait un parking. Mets un peu de décor.", { { ST_DECOR, nullptr, 3, "Poser 3 décors" }, { S_HAVE, "bin", 1, "Installer une poubelle" }, G0 }, 250, 15, 0, "Voilà, on dirait presque chez moi." },
	{ W_LEO, 2, 1, 3, "Léo a soif", "Votre salle est cool, mais j'ai soif. Le Mégafun a des sodas, lui.", { { S_HAVE, "vending", 1, "Installer un distributeur" }, { ST_DISHES, nullptr, 8, "Vendre 8 boissons ou plats" }, G0 }, 300, 20, 0, "Ça, c'est du soda." },
	{ W_LEO, 3, 1, 4, "Quatre à la suite", "Quatre bornes du même genre côte à côte, ça fait un coin. Et dans un coin, on reste.", { { S_CORNERS, nullptr, 1, "Former un coin à thème" }, { FP (RETRO), nullptr, 30, "30 parties rétro" }, G0 }, 450, 30, 0, "Même les néons par terre. La classe." },
	{ W_ISA, 4, 1, 5, "Un écran tout neuf", "Avec quelques pièces détachées, je rends une borne plus belle qu'au premier jour. Clique dessus, puis « Améliorer ».", { { ST_UPGRADES, nullptr, 1, "Améliorer une machine" }, { ST_REPAIR, nullptr, 3, "Réparer 3 machines" }, G0 }, 500, 30, 4, "Pas un pixel mort." },
	{ W_GILDA, 4, 1, 6, "Pousser les murs", "Le voisin me cède l'aile ouest. Enfin, il TE la cède. Moi, je lis mon magazine.", { { S_ROOM, "1", 1, "Acheter l'aile ouest" }, { S_MACHINES, nullptr, 9, "Avoir 9 machines" }, G0 }, 700, 40, 0, "Ton oncle voulait en faire une serre." },
	{ W_ZOE, 5, 1, 7, "De l'aide", "Je ramasse les pièces et les gobelets plus vite que mon ombre. Vous embauchez ?", { { ST_HIRED, nullptr, 1, "Embaucher quelqu'un" }, { ST_GUESTS, nullptr, 120, "Accueillir 120 clients" }, G0 }, 700, 40, 0, "Merci chef ! Je commence où ?" },
	{ W_MARCEL, 5, 1, 8, "Ça sent bon", "Un comptoir, trois plats et des gens qui restent deux fois plus longtemps. Faites-moi confiance.", { { S_HAVE, "snackbar", 1, "Installer le comptoir du snack" }, { ST_DISHES, nullptr, 40, "Servir 40 plats" }, { S_HAVE, "table2", 2, "Deux tables" } }, 900, 50, 0, "Ils ont repris deux fois des frites." },
	{ W_LEO, 6, 1, 9, "Les jeux à deux", "Gagner tout seul, c'est bien. Gagner contre ma sœur, c'est mieux.", { { FP (DUO), nullptr, 40, "40 parties à deux" }, { S_HAVE, "foosball", 1, "Installer un baby-foot" }, G0 }, 900, 60, 2, "Elle dit que j'ai triché. J'ai triché." },
	{ W_ROBERT, 7, 1, 10, "Des tickets contre une balle", "Je collectionne les lots. Tous les lots. Il me faut une vitrine et beaucoup, beaucoup de tickets.", { { S_HAVE, "prizebar", 1, "Installer le comptoir à lots" }, { ST_PRIZES, nullptr, 15, "Remettre 15 lots" }, { FP (TICKETS), nullptr, 40, "40 parties à tickets" } }, 1200, 70, 0, "Celle-ci, je ne l'avais pas en vert." },
	{ W_GILDA, 8, 2, 11, "Une carte digne de ce nom", "Hot-dog, soda, donut. C'est mince. De mon temps, une carte avait au moins cinq plats.", { { S_MENU, nullptr, 5, "Cinq plats à la carte" }, { S_HAVE, "stove", 1, "Installer un fourneau" }, { S_DAYDISHES, nullptr, 40, "40 plats en une journée" } }, 1600, 90, 0, "Les frites sont un légume." },
	{ W_LEO, 8, 2, 12, "Mon premier tournoi", "Un tournoi ! Avec un public ! Et moi au milieu ! Lancez-le quand la salle est pleine.", { { ST_EVENTS, nullptr, 1, "Lancer un événement" }, { S_RATING, nullptr, 36, "Une réputation de 3,6" }, G0 }, 1800, 100, 3, "Deuxième. Mais dans mon cœur, premier." },
	{ W_BARNABE, 9, 2, 13, "Une visite de courtoisie", "Charmant, votre petit garage. À Mégafun, nous avons QUATRE étages. Bon courage pour le classement.", { { ST_WEEKS, nullptr, 1, "Battre Mégafun une semaine" }, { S_DAYGUESTS, nullptr, 110, "110 clients en une journée" }, G0 }, 2500, 120, 0, "Une erreur de comptage, sans doute." },
	{ W_ROBERT, 10, 2, 14, "La peluche de trop", "Il me manque un ourson. Et un yo-yo. Et le porte-clés. Et des lunettes. Vous avez une vitrine, oui ou non ?", { { S_SHELF, nullptr, 6, "Six lots en vitrine" }, { ST_PRIZES, nullptr, 80, "Remettre 80 lots" }, G0 }, 2800, 130, 0, "Je vais devoir pousser les murs, moi aussi." },
	{ W_ISA, 10, 3, 15, "L'odeur du fer chaud", "Un atelier, un établi, et je vous remets sur pied n'importe quelle épave du marché.", { { S_ROOM, "7", 1, "Ouvrir l'atelier" }, { S_HAVE, "bench", 1, "Installer un établi" }, { ST_AUCTIONS, nullptr, 1, "Gagner une enchère" } }, 4000, 160, 5, "Regardez-moi ces soudures. De la dentelle." },
	{ W_NINA, 11, 3, 16, "Faites-moi rêver", "Des salles avec les mêmes bornes, j'en filme dix par mois. Montrez-moi un jeu que personne n'a.", { { S_ROOM, "6", 1, "Ouvrir le studio" }, { S_HAVE, "desk", 1, "Installer un bureau" }, { ST_GAMES, nullptr, 1, "Sortir un jeu" } }, 5000, 180, 0, "Un million de vues. Enfin, bientôt." },
	{ W_DJ, 12, 3, 17, "Fièvre du samedi", "Un sol qui brille, une machine qui hurle, et moi aux platines. On fait danser le quartier ?", { { S_HAVE, "dance", 1, "Installer Dance Fever" }, { FP (MUSIC), nullptr, 80, "80 parties de musique" }, G0 }, 5000, 200, 0, "Mes oreilles sifflent. C'est bon signe." },
	{ W_ROBERT, 13, 3, 18, "La borne perdue", "Une vraie rareté est passée au marché. Je l'ai vue. Mon cœur s'est arrêté, puis il est reparti.", { { ST_RARES, nullptr, 1, "Restaurer une rareté" }, { ST_AUCTIONS, nullptr, 3, "Gagner 3 enchères" }, G0 }, 7000, 240, 8, "Elle marche. ELLE MARCHE." },
	{ W_NINA, 14, 3, 19, "Critique du mois", "Mon rédacteur veut un jeu noté 7 au moins. Cherchez le bon accord entre le genre et le thème.", { { S_BESTGAME, nullptr, 70, "Sortir un jeu noté 7" }, { S_MATCHES, nullptr, 8, "Découvrir 8 accords" }, G0 }, 8000, 260, 0, "En couverture. Avec votre meilleur profil." },
	{ W_LEO, 15, 3, 20, "Pleins gaz", "Un vrai volant, un vrai siège, un vrai klaxon. Surtout le klaxon.", { { FP (SIMU), nullptr, 80, "80 parties de simulateur" }, { S_HAVE, "racer", 1, "Installer Grand Prix" }, G0 }, 9000, 280, 4, "J'ai doublé papa. En klaxonnant." },
	{ W_MARCEL, 16, 3, 21, "Le grand service", "Cent plats en une journée. On dit que c'est impossible. On le dit moins fort depuis hier.", { { S_DAYDISHES, nullptr, 120, "120 plats en une journée" }, { S_MENU, nullptr, 6, "Six plats à la carte" }, G0 }, 11000, 300, 0, "Je ne sens plus mes bras. Encore !" },
	{ W_BARNABE, 17, 4, 22, "Une offre généreuse", "Je vous rachète tout. Le garage, la tante, le cactus. Non ? Alors réglons cela au classement.", { { ST_WEEKS, nullptr, 3, "Battre Mégafun trois semaines" }, { S_DAYMONEY, nullptr, 20000, "20 000 de recette en une journée" }, G0 }, 16000, 340, 0, "Mon comptable a pleuré. Il ne pleure jamais." },
	{ W_NINA, 18, 4, 23, "Le coup de la licence", "D'autres salles veulent vos jeux. Vendez-leur une licence, et faites une suite.", { { ST_LICENCES, nullptr, 2, "Vendre 2 licences" }, { ST_GAMES, nullptr, 4, "Sortir 4 jeux" }, G0 }, 18000, 360, 0, "On m'a demandé un autographe. À MOI." },
	{ W_DJ, 20, 4, 24, "La grande scène", "Il y a un plateau vide derrière ce mur. Un plateau ! Vide ! Ça me rend malade.", { { S_ROOM, "8", 1, "Ouvrir la scène" }, { S_HAVE, "guitar", 1, "Installer Rock Star" }, { ST_EVENTS, nullptr, 8, "Lancer 8 événements" } }, 26000, 420, 0, "Plus fort ! PLUS FORT !" },
	{ W_ISA, 21, 4, 25, "Aux petits oignons", "Trente améliorations, et plus personne ne pourra dire que c'est du bricolage.", { { ST_UPGRADES, nullptr, 25, "25 améliorations" }, { ST_REPAIR, nullptr, 120, "120 réparations" }, G0 }, 26000, 440, 15, "Du travail d'orfèvre. Le mien, un peu." },
	{ W_ROBERT, 22, 4, 26, "Le musée vivant", "Six raretés qui jouent, sous le même toit. On viendra en pèlerinage. Moi, tous les jours.", { { ST_RARES, nullptr, 6, "Restaurer 6 raretés" }, { S_BEAUTY, nullptr, 60, "Un charme de 60" }, G0 }, 34000, 480, 0, "J'apporte mon lit de camp." },
	{ W_GILDA, 24, 4, 27, "Le secret de l'oncle Paul", "Ton oncle dessinait des bornes. Il n'en a jamais construit une seule. Fais un jeu dont il serait fier.", { { S_BESTGAME, nullptr, 90, "Sortir un jeu noté 9" }, { ST_HAPPY, nullptr, 1500, "1 500 clients ravis" }, G0 }, 45000, 520, 0, "Il aurait râlé. Donc il aurait adoré." },
	{ W_BARNABE, 26, 4, 28, "Le dernier duel", "Une semaine. Vous et moi. Le perdant porte la casquette de l'autre.", { { ST_WEEKS, nullptr, 5, "Battre Mégafun cinq semaines" }, { S_DAYGUESTS, nullptr, 300, "300 clients en une journée" }, G0 }, 80000, 600, 0, "Elle est… seyante, votre casquette." },
	{ W_GILDA, 28, 5, 29, "La borne en or", "Une dernière chose, et après je te laisse tranquille. Offre-toi la borne en or. Tu l'as bien méritée.", { { S_HAVE, "goldcab", 1, "Installer la borne en or" }, { S_RATING, nullptr, 47, "Une réputation de 4,7" }, G0 }, 100000, 700, 0, "Bon. Et le grenier, tu en ferais quoi ?" },
	{ W_MARCEL, 6, 1, -1, "Le quai de livraison", "Un snack sans caisses, c'est un comptoir. Règle ta commande, et regarde le camion travailler.", { { ST_CRATES, nullptr, 25, "Recevoir 25 caisses" }, G0, G0 }, 800, 50, 0, "Rien de tel que l'odeur du carton le matin." },
	{ W_ISA, 7, 2, -1, "Plus de jus", "Le tableau chauffe, chef. Appelle le réseau avant qu'il ne nous appelle.", { { ST_GRID, nullptr, 1, "Faire augmenter la puissance" }, { S_MACHINES, nullptr, 18, "Avoir 18 machines" }, G0 }, 1500, 80, 3, "Écoute ça : plus un seul néon qui tremble." },
	{ W_GILDA, 9, 2, -1, "Les bons comptes", "Une facture payée, c'est une facture qu'on ne relit pas. Ton oncle, lui, les collectionnait.", { { ST_BILLS, nullptr, 3, "Payer 3 factures à l'heure" }, G0, G0 }, 2500, 110, 0, "Je les ai encadrées. Dans l'entrée." },
	{ W_NINA, 14, 3, -1, "La salle au soleil", "Des panneaux sur un parking d'arcade ! Mes abonnés vont fondre. Au sens propre.", { { ST_SOLAR, nullptr, 2, "Installer 2 ombrières solaires" }, G0, G0 }, 8000, 240, 0, "Le titre : « Ils jouent au soleil sans bronzer »." },
};
const int NQUESTS = (int) (sizeof QUESTS / sizeof *QUESTS);

const MedalDef MEDALS[NMEDALS] = {
	{ "Partie gratuite", "Parties jouées", "cab_maze", ST_PLAYS, { 500, 5000, 30000 } }, { "La main dans le sac", "Caisses vidées", "i_coin", ST_COLLECT, { 50, 400, 2000 } }, { "Bonne tape", "Machines réparées", "i_wrench", ST_REPAIR, { 15, 100, 400 } },
	{ "Sol qui brille", "Déchets ramassés", "i_broom", ST_CLEAN, { 50, 400, 2000 } }, { "Portes ouvertes", "Clients accueillis", "i_people", ST_GUESTS, { 300, 3000, 15000 } }, { "Toqué", "Plats servis", "i_food", ST_DISHES, { 100, 1500, 8000 } },
	{ "Père Noël", "Lots remis", "i_prize", ST_PRIZES, { 50, 500, 2500 } }, { "Tiroir-caisse", "Gagné en tout", "i_coin", ST_EARNED, { 20000, 300000, 3000000 } }, { "Déménageur", "Machines installées", "i_build", ST_PLACED, { 15, 40, 90 } },
	{ "Auteur", "Jeux sortis", "i_studio", ST_GAMES, { 2, 8, 20 } }, { "Chef-d'œuvre", "Jeux notés 8 ou plus", "i_star", ST_HITS, { 1, 4, 10 } }, { "Archéologue", "Raretés restaurées", "rare0", ST_RARES, { 1, 5, 12 } },
	{ "Maître de fête", "Événements lancés", "i_event", ST_EVENTS, { 3, 15, 50 } }, { "Orfèvre", "Améliorations", "i_up", ST_UPGRADES, { 5, 30, 90 } }, { "Que du bonheur", "Clients repartis ravis", "i_happy", ST_HAPPY, { 100, 1200, 6000 } },
	{ "Chasseur", "Enchères gagnées", "i_market", ST_AUCTIONS, { 2, 10, 25 } }, { "Tête d'affiche", "Semaines gagnées sur Mégafun", "i_trophy", ST_WEEKS, { 1, 5, 15 } }, { "Fidèle au poste", "Journées ouvertes", "i_clock", ST_DAYS, { 7, 40, 120 } },
	{ "Enfilade", "Plus longue série de caisses", "i_bolt", S_COMBO, { 5, 12, 25 } }, { "Urbaniste", "Coins à thème en même temps", "i_bulb", S_CORNERS, { 2, 4, 7 } },
};

const EventDef EVENTS[NEVENTS] = {
	{ "", "", "", 0, 0, 0, 0, false },
	{ "Happy hour", "Une heure à moitié prix : la foule arrive et les caisses se remplissent.", "i_clock", 4, 1, 0, 50, true },
	{ "Tournoi", "Les compétiteurs accourent. Il faut trois machines d'une même famille, en état.", "i_trophy", 8, 2, 12, 70, true },
	{ "Battle de danse", "Les ados envahissent la piste. Il faut une machine de musique.", "dance", 12, 3, 16, 70, true },
	{ "Anniversaire", "Dix familles, un gâteau. Il faut un comptoir et trois tables.", "f_cake", 7, 2, 10, 65, true },
	{ "Nuit rétro", "Les nostalgiques sortent. Il faut cinq bornes rétro ou flippers.", "cab_shoot", 6, 1, 8, 65, true },
	{ "Vidéo virale", "Une vidéo de votre salle fait le tour de la ville.", "i_photo", 6, 1, 0, 70, false },
	{ "Coupure de courant", "Tout s'éteint, sauf les flippers. Relancez les trois disjoncteurs !", "i_bolt", 5, 1, 0, 40, false },
	{ "Bus de touristes", "Vingt touristes, vingt appareils photo.", "bus", 7, 1, 0, 45, false },
	{ "L'inspecteur", "Il regarde les pannes et la propreté. Vous avez une heure.", "man_d", 5, 1, 0, 45, false },
	{ "Un point du record", "Quelqu'un s'approche du record. Pourvu que la machine tienne.", "i_crown", 6, 1, 0, 30, false },
	{ "Canicule", "Tout ce qui est frais part deux fois plus vite.", "p_glasses", 8, 1, 0, 90, false },
	{ "Averse", "On s'abrite chez vous, et on reste.", "i_door", 5, 1, 0, 80, false },
	{ "La critique", "Elle prend des notes. Elle ne sourit pas. Elle a faim.", "girl_d", 9, 2, 0, 60, false },
	{ "Sortie d'école", "Deux classes et un seul professeur.", "i_people", 9, 2, 0, 60, false },
	{ "Alerte du réseau", "Restez sous 70 % de votre puissance : le réseau vous dira merci en pièces.", "i_plug", 9, 2, 0, 60, false },
	{ "Grève des camions", "Rien ne roule : les livraisons prévues demain prendront un jour de plus.", "i_truck", 8, 2, 0, 40, false },
};

const CityDef CITIES[NCITIES] = {
	{ "Centre-ville", "Des immeubles, des bus et du monde toute l'année.", 1, 1, 1 }, { "Bord de mer", "Les vacanciers dépensent plus, mais tout coûte plus cher.", 1.25f, 1, 1.15f }, { "Montagne", "Moins de monde, des travaux à petit prix.", 1.1f, .9f, .75f }, { "Mégapole", "La foule, la vraie. Et les loyers qui vont avec.", 1, 1.3f, 1.3f },
};

}
