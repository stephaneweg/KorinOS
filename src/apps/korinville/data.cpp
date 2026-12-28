// data.cpp -- Korinville : les tables du jeu (data.h).
#include "data.h"
#include <math.h>
#include <string.h>

namespace kv {

#define M0 { 0, 0, 0, 0 }
// id, nom, texte, catégorie, l, p, niveau, pièces, gemmes, habitants, gain, durée, xp, marchandises, coups, matières, sol, bonus, rayon, produit, nombre
const Def DEFS[] = {
	{ "road", "Route", "Les maisons et les commerces ouvrent sur une route.", ROAD, 1, 1, 1, 10, 0, 0, 0, 0, 0, 0, 0, M0, ROADG, 0, 0, 0, 0 },
	{ "field", "Champ", "Semez, attendez, récoltez : des marchandises pour vos commerces.", FIELD, 2, 2, 1, 60, 0, 0, 0, 0, 0, 0, 0, M0, SOIL, 0, 0, 0, 0 },

	{ "house1", "Chaumière", "Un toit simple pour les premiers habitants.", HOUSE, 2, 2, 1, 80, 0, 5, 18, 60, 1, 0, 2, M0, LAWN, 0, 0, 0, 0 },
	{ "house2", "Maison à pignons", "Trois toits, un jardin.", HOUSE, 2, 2, 1, 180, 0, 8, 38, 180, 2, 0, 3, M0, LAWN, 0, 0, 0, 0 },
	{ "house3", "Pavillon fleuri", "Ses massifs font l'envie du quartier.", HOUSE, 2, 2, 3, 320, 0, 11, 62, 300, 2, 0, 3, M0, LAWN, 0, 0, 0, 0 },
	{ "house4", "Maison familiale", "De la place pour les enfants et le chien.", HOUSE, 2, 2, 5, 600, 0, 16, 105, 600, 3, 0, 4, { 2, 0, 0, 0 }, LAWN, 0, 0, 0, 0 },
	{ "house5", "Bungalow", "De plain-pied, loyers rapides.", HOUSE, 2, 2, 6, 750, 0, 12, 46, 120, 2, 0, 4, { 2, 1, 0, 0 }, LAWN, 0, 0, 0, 0 },
	{ "house6", "Grande maison", "Un étage de plus, une vue de plus.", HOUSE, 2, 2, 8, 1200, 0, 24, 190, 1200, 4, 0, 4, { 3, 2, 0, 0 }, LAWN, 0, 0, 0, 0 },
	{ "house7", "Maison d'artiste", "Un grand toit de travers et de la lumière.", HOUSE, 2, 2, 10, 1700, 0, 22, 145, 600, 4, 0, 5, { 3, 2, 2, 0 }, LAWN, 0, 0, 0, 0 },
	{ "house8", "Villa à piscine", "Un plongeon avant le petit-déjeuner.", HOUSE, 2, 2, 12, 2600, 0, 30, 330, 2700, 6, 0, 5, { 2, 4, 3, 0 }, LAWN, 0, 0, 0, 0 },
	{ "house12", "Maisons de ville", "Deux façades de pierre blonde, mitoyennes.", HOUSE, 2, 2, 14, 3400, 0, 42, 300, 1800, 6, 0, 6, { 2, 6, 2, 0 }, PAVED, 0, 0, 0, 0 },
	{ "house9", "Demeure", "Large façade, longue allée.", HOUSE, 3, 2, 15, 4200, 0, 44, 540, 5400, 8, 0, 6, { 6, 5, 3, 0 }, LAWN, 0, 0, 0, 0 },
	{ "house13", "Résidence du Marché", "Des appartements au-dessus des arcades.", HOUSE, 2, 2, 18, 5600, 0, 66, 480, 2700, 8, 0, 7, { 2, 8, 4, 2 }, PAVED, 0, 0, 0, 0 },
	{ "house10", "Domaine", "Deux ailes, un bassin, des massifs.", HOUSE, 3, 3, 20, 7800, 0, 70, 1100, 10800, 12, 0, 8, { 8, 8, 5, 1 }, LAWN, 0, 0, 0, 0 },
	{ "house15", "Immeuble du Parc", "Quatre étages au calme.", HOUSE, 2, 2, 22, 9500, 0, 105, 860, 3600, 11, 0, 8, { 0, 10, 8, 4 }, PAVED, 0, 0, 0, 0 },
	{ "house14", "Tour Émeraude", "On la reconnaît à son toit vert.", HOUSE, 2, 2, 25, 13500, 0, 135, 1150, 5400, 14, 0, 9, { 0, 12, 10, 6 }, PAVED, 0, 0, 0, 0 },
	{ "house11", "Manoir", "Son jardin est ouvert le dimanche.", HOUSE, 3, 3, 27, 17000, 0, 100, 2700, 21600, 22, 0, 10, { 14, 14, 8, 2 }, LAWN, 0, 0, 0, 0 },
	{ "house16", "Grand ensemble", "Tout un quartier dans un immeuble.", HOUSE, 3, 2, 30, 24000, 0, 230, 2300, 10800, 20, 0, 11, { 0, 20, 14, 10 }, PAVED, 0, 0, 0, 0 },
	{ "house17", "Tour Ivoire", "Des appartements jusqu'aux nuages.", HOUSE, 2, 2, 33, 36000, 0, 290, 2700, 9000, 24, 0, 12, { 0, 18, 22, 18 }, PAVED, 0, 0, 0, 0 },
	{ "house18", "Tour Panorama", "Chaque salon a sa baie vitrée.", HOUSE, 2, 2, 37, 56000, 0, 380, 4300, 14400, 32, 0, 14, { 0, 20, 34, 26 }, PAVED, 0, 0, 0, 0 },
	{ "house19", "Les Tours jumelles", "Le sommet de la ville, ou presque.", HOUSE, 3, 3, 42, 98000, 0, 720, 9200, 21600, 55, 0, 18, { 0, 36, 60, 48 }, PAVED, 0, 0, 0, 0 },

	{ "shop_bakery", "Boulangerie", "Le croissant du matin fait la ville.", SHOP, 2, 2, 1, 150, 0, 0, 75, 90, 3, 15, 3, M0, PAVED, 0, 0, 0, 0 },
	{ "shop_florist", "Fleuriste", "Un bouquet pour chaque occasion.", SHOP, 2, 2, 3, 350, 0, 15, 125, 180, 3, 25, 3, M0, PAVED, 0, 0, 0, 0 },
	{ "shop_cafe", "Café des Arts", "On y refait le monde en terrasse.", SHOP, 2, 2, 4, 600, 0, 30, 180, 300, 4, 35, 4, { 1, 1, 0, 0 }, PAVED, 0, 0, 0, 0 },
	{ "shop_grocer", "Primeur", "Tout vient des champs d'à côté.", SHOP, 2, 2, 6, 950, 0, 50, 250, 420, 5, 45, 4, { 3, 1, 0, 0 }, PAVED, 0, 0, 0, 0 },
	{ "shop_icecream", "Glacier", "Trois boules, une cerise.", SHOP, 2, 2, 7, 1300, 0, 65, 215, 240, 4, 40, 4, { 2, 2, 1, 0 }, PAVED, 0, 0, 0, 0 },
	{ "shop_pizzeria", "Pizzeria", "Four à bois, pâte fine.", SHOP, 2, 2, 9, 2000, 0, 95, 400, 600, 6, 70, 5, { 3, 4, 1, 0 }, PAVED, 0, 0, 0, 0 },
	{ "shop_books", "Librairie", "Un chat dort au rayon poésie.", SHOP, 2, 2, 11, 2800, 0, 130, 520, 900, 7, 85, 5, { 4, 3, 3, 0 }, PAVED, 0, 0, 0, 0 },
	{ "shop_fish", "Poissonnerie", "La pêche de la nuit, sur la glace.", SHOP, 2, 2, 13, 3700, 0, 170, 640, 1200, 8, 100, 5, { 4, 4, 3, 0 }, PAVED, 0, 0, 0, 0 },
	{ "shop_clothes", "Boutique de mode", "La collection change avec les saisons.", SHOP, 2, 2, 16, 5400, 0, 260, 900, 1800, 10, 130, 6, { 3, 5, 5, 1 }, PAVED, 0, 0, 0, 0 },
	{ "shop_burger", "Burger de la place", "Il se voit de loin.", SHOP, 2, 2, 17, 6400, 0, 310, 740, 900, 9, 120, 6, { 4, 6, 4, 2 }, PAVED, 0, 0, 0, 0 },
	{ "shop_toys", "Magasin de jouets", "Les grands y entrent « pour les petits ».", SHOP, 2, 2, 19, 8200, 0, 400, 1250, 2700, 12, 170, 7, { 6, 5, 6, 2 }, PAVED, 0, 0, 0, 0 },
	{ "shop_music", "Disquaire", "Des vinyles et un piano dans l'arrière-salle.", SHOP, 2, 2, 21, 10500, 0, 520, 1450, 2700, 13, 190, 7, { 6, 6, 7, 3 }, PAVED, 0, 0, 0, 0 },
	{ "shop_electro", "Électronique", "Tout ce qui clignote.", SHOP, 2, 2, 24, 15000, 0, 750, 2150, 3600, 16, 260, 8, { 0, 8, 12, 8 }, PAVED, 0, 0, 0, 0 },
	{ "shop_jewelry", "Bijouterie", "Une vitrine, un vigile, mille reflets.", SHOP, 2, 2, 26, 20000, 0, 950, 2700, 5400, 20, 290, 9, { 0, 10, 16, 8 }, PAVED, 0, 0, 0, 0 },
	{ "shop_cinema", "Cinéma", "Séance à toute heure, pop-corn compris.", SHOP, 3, 3, 28, 29000, 0, 1250, 4000, 7200, 28, 400, 10, { 6, 16, 14, 12 }, PAVED, 0, 0, 0, 0 },
	{ "shop_hotel", "Grand Hôtel", "Quatre étoiles, une piscine, un groom.", SHOP, 3, 3, 32, 46000, 0, 1900, 6200, 10800, 38, 560, 12, { 10, 22, 24, 16 }, PAVED, 0, 0, 0, 0 },
	{ "shop_market", "Grand magasin", "Cinq étages d'escaliers roulants.", SHOP, 3, 3, 35, 68000, 0, 2600, 7600, 10800, 45, 680, 13, { 0, 28, 34, 24 }, PAVED, 0, 0, 0, 0 },
	{ "shop_mall", "Galeries Korin", "Une coupole de verre et cent boutiques.", SHOP, 4, 4, 40, 120000, 0, 4000, 14500, 14400, 80, 1200, 18, { 10, 45, 70, 45 }, PAVED, 0, 0, 0, 0 },

	{ "fac_wood", "Scierie", "Des marchandises, elle fait du bois d'œuvre.", FACTORY, 3, 3, 4, 700, 0, 0, 0, 300, 4, 20, 5, M0, TARMAC, 0, 0, WOOD, 4 },
	{ "fac_brick", "Briqueterie", "Son four ne s'éteint jamais.", FACTORY, 3, 3, 7, 1800, 0, 0, 0, 480, 6, 35, 6, { 5, 0, 0, 0 }, TARMAC, 0, 0, BRICK, 4 },
	{ "fac_glass", "Verrerie", "Du sable, du feu et du souffle.", FACTORY, 3, 3, 10, 4000, 0, 0, 0, 720, 8, 55, 7, { 6, 8, 0, 0 }, TARMAC, 0, 0, GLASS, 4 },
	{ "fac_steel", "Aciérie", "Des poutres pour voir plus haut.", FACTORY, 3, 3, 16, 9000, 0, 0, 0, 1200, 12, 90, 9, { 8, 14, 6, 0 }, TARMAC, 0, 0, STEEL, 5 },

	{ "sto_shed", "Remise", "+100 places pour les marchandises.", STORE, 2, 2, 2, 200, 0, 0, 0, 0, 0, 100, 2, M0, DIRT, 0, 0, 0, 0 },
	{ "sto_silo", "Silos", "+250 places.", STORE, 2, 2, 8, 1200, 0, 0, 0, 0, 0, 250, 4, { 4, 3, 0, 0 }, DIRT, 0, 0, 0, 0 },
	{ "sto_barn", "Grange", "+500 places.", STORE, 3, 3, 14, 4500, 0, 0, 0, 0, 0, 500, 6, { 12, 5, 0, 0 }, DIRT, 0, 0, 0, 0 },
	{ "sto_warehouse", "Entrepôt", "+1000 places.", STORE, 3, 3, 23, 14000, 0, 0, 0, 0, 0, 1000, 8, { 8, 14, 4, 8 }, TARMAC, 0, 0, 0, 0 },
	{ "sto_yard", "Terminal de conteneurs", "+2500 places.", STORE, 3, 3, 34, 45000, 0, 0, 0, 0, 0, 2500, 12, { 0, 20, 8, 30 }, TARMAC, 0, 0, 0, 0 },

	{ "civ_townhall", "Mairie", "Le cœur de la ville : elle abrite les premiers habitants.", FIXED, 4, 4, 1, 0, 0, 40, 120, 600, 5, 0, 0, M0, PAVED, 0, 0, 0, 0 },
	{ "civ_school", "École", "+60 habitants possibles. Toute la ville : +2 % de recettes.", CIVIC, 3, 3, 2, 400, 0, 60, 90, 1200, 5, 0, 5, M0, LAWN, 2, 0, 0, 0 },
	{ "civ_post", "Poste", "+80 habitants possibles.", CIVIC, 2, 2, 5, 900, 0, 80, 120, 1800, 6, 0, 5, { 4, 1, 0, 0 }, PAVED, 1, 0, 0, 0 },
	{ "civ_fire", "Caserne de pompiers", "+130 habitants possibles.", CIVIC, 3, 2, 8, 2200, 0, 130, 220, 2700, 8, 0, 6, { 6, 6, 0, 0 }, TARMAC, 2, 0, 0, 0 },
	{ "civ_police", "Commissariat", "+180 habitants possibles.", CIVIC, 3, 2, 11, 4000, 0, 180, 320, 3600, 10, 0, 7, { 4, 8, 4, 0 }, PAVED, 2, 0, 0, 0 },
	{ "civ_library", "Bibliothèque", "+260 habitants possibles.", CIVIC, 3, 3, 14, 6500, 0, 260, 500, 5400, 13, 0, 8, { 10, 10, 5, 0 }, PAVED, 3, 0, 0, 0 },
	{ "civ_clinic", "Hôpital", "+420 habitants possibles.", CIVIC, 3, 3, 18, 12000, 0, 420, 800, 7200, 17, 0, 10, { 5, 16, 12, 6 }, PAVED, 3, 0, 0, 0 },
	{ "civ_solar", "Ferme solaire", "+350 habitants possibles.", CIVIC, 3, 3, 21, 16000, 0, 350, 1000, 7200, 18, 0, 10, { 0, 6, 20, 12 }, GRASS, 3, 0, 0, 0 },
	{ "civ_theatre", "Théâtre", "+550 habitants possibles.", CIVIC, 3, 3, 23, 22000, 0, 550, 1300, 9000, 22, 0, 11, { 14, 22, 10, 8 }, PAVED, 4, 0, 0, 0 },
	{ "civ_bank", "Banque centrale", "+650 habitants possibles. Toute la ville : +5 % de recettes.", CIVIC, 3, 3, 26, 32000, 0, 650, 2400, 14400, 28, 0, 12, { 0, 32, 12, 18 }, PAVED, 5, 0, 0, 0 },
	{ "civ_museum", "Musée", "+900 habitants possibles.", CIVIC, 4, 3, 29, 45000, 0, 900, 2400, 10800, 34, 0, 13, { 12, 40, 22, 16 }, PAVED, 4, 0, 0, 0 },
	{ "civ_wind", "Parc éolien", "+1000 habitants possibles.", CIVIC, 3, 3, 31, 52000, 0, 1000, 2700, 10800, 36, 0, 13, { 0, 16, 20, 40 }, GRASS, 4, 0, 0, 0 },
	{ "civ_univ", "Université", "+1500 habitants possibles.", CIVIC, 4, 4, 34, 78000, 0, 1500, 4200, 14400, 48, 0, 15, { 24, 56, 36, 24 }, LAWN, 5, 0, 0, 0 },
	{ "civ_observatory", "Observatoire", "+1400 habitants possibles.", CIVIC, 3, 3, 36, 88000, 0, 1400, 5200, 18000, 52, 0, 15, { 10, 36, 56, 40 }, GRASS, 5, 0, 0, 0 },
	{ "civ_stadium", "Grand Stade", "+3000 habitants possibles.", CIVIC, 5, 5, 39, 150000, 0, 3000, 12000, 21600, 90, 0, 20, { 20, 90, 50, 80 }, PAVED, 7, 0, 0, 0 },

	{ "won_light", "Phare du large", "Merveille. Les bateaux rapportent +25 %.", WONDER, 3, 3, 13, 9000, 0, 150, 800, 14400, 25, 0, 8, { 10, 14, 6, 0 }, GRASS, 4, 0, 0, 0 },
	{ "won_wheel", "Grande roue", "Merveille. Dix nacelles et toute la baie.", WONDER, 4, 3, 20, 26000, 0, 400, 1900, 14400, 45, 0, 10, { 20, 16, 14, 18 }, PAVED, 6, 0, 0, 0 },
	{ "won_opera", "Opéra des Voiles", "Merveille. Ses coques blanches se voient du large.", WONDER, 4, 4, 28, 65000, 0, 900, 4200, 18000, 80, 0, 12, { 18, 48, 36, 24 }, PAVED, 8, 0, 0, 0 },
	{ "won_coaster", "Grand Huit", "Merveille. Il fait crier jusqu'à la mairie.", WONDER, 5, 4, 33, 110000, 0, 1200, 7000, 18000, 110, 0, 14, { 60, 30, 24, 60 }, PAVED, 9, 0, 0, 0 },
	{ "won_tower", "Tour de Cuivre", "Merveille. Cinq cents marches ou l'ascenseur.", WONDER, 3, 3, 38, 180000, 0, 1800, 12000, 21600, 160, 0, 16, { 30, 40, 50, 130 }, PAVED, 11, 0, 0, 0 },
	{ "won_rocket", "Centre spatial", "Merveille. La ville vise plus haut que le ciel.", WONDER, 4, 4, 45, 350000, 0, 3000, 26000, 28800, 300, 0, 20, { 40, 100, 140, 220 }, TARMAC, 15, 0, 0, 0 },

	{ "dec_tree", "Arbre", "", DECOR, 1, 1, 1, 30, 0, 0, 0, 0, 0, 0, 0, M0, GRASS, 1, 2, 0, 0 },
	{ "dec_flowers", "Parterre de fleurs", "", DECOR, 1, 1, 1, 50, 0, 0, 0, 0, 0, 0, 0, M0, GRASS, 2, 2, 0, 0 },
	{ "dec_pine", "Sapin", "", DECOR, 1, 1, 2, 60, 0, 0, 0, 0, 0, 0, 0, M0, GRASS, 2, 2, 0, 0 },
	{ "dec_hedge", "Haie taillée", "", DECOR, 1, 1, 3, 80, 0, 0, 0, 0, 0, 0, 0, M0, GRASS, 2, 2, 0, 0 },
	{ "dec_bench", "Banc public", "", DECOR, 1, 1, 4, 140, 0, 0, 0, 0, 0, 0, 0, M0, PAVED, 3, 2, 0, 0 },
	{ "dec_oak", "Grand chêne", "", DECOR, 1, 1, 5, 180, 0, 0, 0, 0, 0, 0, 0, M0, GRASS, 3, 2, 0, 0 },
	{ "dec_lamp", "Réverbère", "", DECOR, 1, 1, 6, 260, 0, 0, 0, 0, 0, 0, 0, M0, PAVED, 3, 3, 0, 0 },
	{ "dec_planter", "Bac de buis", "", DECOR, 1, 1, 7, 300, 0, 0, 0, 0, 0, 0, 0, M0, PAVED, 4, 2, 0, 0 },
	{ "dec_autumn", "Érable d'automne", "", DECOR, 1, 1, 8, 380, 0, 0, 0, 0, 0, 0, 0, M0, GRASS, 4, 2, 0, 0 },
	{ "dec_pond", "Étang", "", DECOR, 2, 2, 9, 800, 0, 0, 0, 0, 0, 0, 0, M0, GRASS, 7, 3, 0, 0 },
	{ "dec_flag", "Mât et drapeau", "", DECOR, 1, 1, 10, 600, 0, 0, 0, 0, 0, 0, 0, M0, PAVED, 5, 3, 0, 0 },
	{ "dec_topiary", "Buis taillés", "", DECOR, 1, 1, 11, 700, 0, 0, 0, 0, 0, 0, 0, M0, PAVED, 5, 2, 0, 0 },
	{ "dec_fountain", "Fontaine", "", DECOR, 2, 2, 12, 1800, 0, 0, 0, 0, 0, 0, 0, M0, PAVED, 10, 3, 0, 0 },
	{ "dec_play", "Terrain de jeux", "", DECOR, 2, 2, 13, 2200, 0, 0, 0, 0, 0, 0, 0, M0, LAWN, 11, 3, 0, 0 },
	{ "dec_plaza", "Placette", "", DECOR, 1, 1, 15, 1300, 0, 0, 0, 0, 0, 0, 0, M0, PAVED, 7, 2, 0, 0 },
	{ "dec_stall1", "Marchand de saucisses", "", DECOR, 1, 1, 16, 1600, 0, 0, 0, 0, 0, 0, 0, M0, PAVED, 8, 2, 0, 0 },
	{ "dec_stall2", "Marchand de sodas", "", DECOR, 1, 1, 18, 1900, 0, 0, 0, 0, 0, 0, 0, M0, PAVED, 8, 2, 0, 0 },
	{ "dec_statue", "Statue du fondateur", "", DECOR, 1, 1, 19, 2600, 0, 0, 0, 0, 0, 0, 0, M0, PAVED, 9, 3, 0, 0 },
	{ "dec_kiosk", "Kiosque à musique", "", DECOR, 2, 2, 21, 4800, 0, 0, 0, 0, 0, 0, 0, M0, LAWN, 14, 3, 0, 0 },
	{ "dec_clock", "Horloge publique", "", DECOR, 1, 1, 22, 3600, 0, 0, 0, 0, 0, 0, 0, M0, PAVED, 10, 3, 0, 0 },
	{ "dec_mill", "Moulin à vent", "", DECOR, 2, 2, 24, 7000, 0, 0, 0, 0, 0, 0, 0, M0, LAWN, 16, 3, 0, 0 },
	{ "dec_greenhouse", "Serre botanique", "", DECOR, 2, 2, 27, 11000, 0, 0, 0, 0, 0, 0, 0, M0, LAWN, 18, 3, 0, 0 },
	{ "dec_obelisk", "Obélisque", "", DECOR, 1, 1, 30, 9000, 0, 0, 0, 0, 0, 0, 0, M0, PAVED, 14, 3, 0, 0 },
	{ "dec_cherry", "Cerisier du Japon", "Toujours en fleurs.", DECOR, 1, 1, 4, 0, 5, 0, 0, 0, 0, 0, 0, M0, GRASS, 7, 3, 0, 0 },
	{ "dec_arch", "Arche de roses", "On s'y dit oui.", DECOR, 1, 1, 8, 0, 8, 0, 0, 0, 0, 0, 0, M0, PAVED, 9, 3, 0, 0 },
	{ "dec_carousel", "Carrousel", "Huit chevaux de bois, un air d'orgue.", DECOR, 2, 2, 14, 0, 20, 0, 0, 0, 0, 0, 0, M0, PAVED, 22, 4, 0, 0 },

	{ "station", "Gare", "", FIXED, 6, 3, 1, 0, 0, 0, 0, 0, 0, 0, 0, M0, PAVED, 0, 0, 0, 0 },
	{ "harbor", "Port", "", FIXED, 5, 4, 1, 0, 0, 0, 0, 0, 0, 0, 0, M0, PLANKS, 0, 0, 0, 0 },
};
const int NDEFS = sizeof DEFS / sizeof DEFS[0];

int defOf (const char *id)
{
	for (int i = 0; i < NDEFS; i++) if (!strcmp (DEFS[i].id, id)) return i;
	return -1;
}

const Crop CROPS[] = {
	{ "berry", "Fraises", 1, 10, 18, 60, 1 },
	{ "carrot", "Carottes", 2, 16, 30, 240, 2 },
	{ "wheat", "Blé", 4, 28, 48, 720, 3 },
	{ "tomato", "Tomates", 7, 45, 66, 1500, 4 },
	{ "corn", "Maïs", 10, 70, 95, 3600, 6 },
	{ "sun", "Tournesols", 14, 100, 130, 7200, 8 },
	{ "pumpkin", "Citrouilles", 18, 150, 190, 14400, 12 },
	{ "grape", "Raisin", 23, 230, 290, 28800, 18 },
	{ "lavender", "Lavande", 28, 320, 400, 43200, 25 },
};
const int NCROPS = sizeof CROPS / sizeof CROPS[0];

// nom, destination, niveau, pièces et marchandises emportées, durée ; rapporté : pièces, marchandises, xp, matière, nombre, permis
const Trip TRAINS[] = {
	{ "Tortillard des primeurs", "Valverte", 5, 60, 0, 120, 0, 60, 4, 0, 0, 0 },
	{ "Convoi de grumes", "Hautebois", 5, 120, 0, 480, 0, 40, 6, WOOD, 5, 0 },
	{ "Train du marché", "Brévaux", 8, 0, 90, 900, 420, 0, 9, 0, 0, 0 },
	{ "Rame de briques", "Rougeterre", 10, 260, 40, 1800, 0, 0, 12, BRICK, 8, 0 },
	{ "Express régional", "Montclair", 15, 0, 240, 3600, 1500, 0, 20, 0, 0, 1 },
	{ "Train des verriers", "Cristalline", 18, 700, 120, 5400, 0, 0, 26, GLASS, 14, 0 },
	{ "Fret lourd", "Forgemont", 24, 1500, 260, 10800, 0, 0, 40, STEEL, 18, 0 },
	{ "Flèche bleue", "Capitale", 30, 0, 900, 21600, 9500, 0, 90, 0, 0, 2 },
};
const int NTRAINS = sizeof TRAINS / sizeof TRAINS[0];
const Trip SHIPS[] = {
	{ "Pêche côtière", "les Récifs", 9, 120, 0, 600, 0, 170, 8, 0, 0, 0 },
	{ "Cabotage", "Port-aux-Mouettes", 11, 0, 160, 1800, 850, 0, 14, 0, 0, 0 },
	{ "Bois des îles", "Île Verte", 14, 500, 100, 3600, 0, 0, 20, WOOD, 18, 0 },
	{ "Sable blanc", "Dunes d'Or", 19, 900, 200, 7200, 0, 200, 32, GLASS, 20, 0 },
	{ "Grande traversée", "Nouvelle-Rive", 25, 0, 800, 14400, 7000, 0, 70, 0, 0, 2 },
	{ "Minerai du Nord", "Fjord d'Acier", 29, 3000, 500, 21600, 0, 0, 95, STEEL, 45, 0 },
	{ "Tour du monde", "sept escales", 36, 0, 2200, 43200, 27000, 0, 220, 0, 0, 4 },
};
const int NSHIPS = sizeof SHIPS / sizeof SHIPS[0];

const Collection COLLS[] = {
	{ "Gourmandises", SRC_HOUSE, { { "i_s_croissant", "Croissant" }, { "i_s_ice", "Glace" }, { "i_s_pizza", "Part de pizza" }, { "i_s_burger", "Burger" }, { "i_s_cup", "Chocolat chaud" } }, 400, 20, 1, 0, 15 },
	{ "Course de côte", SRC_SHOP, { { "i_c_drag", "Dragster" }, { "i_c_monster", "Tout-terrain" }, { "i_c_vintage", "Voiture ancienne" }, { "i_c_racer", "Coupé" }, { "i_c_speedster", "Bolide" } }, 700, 30, 1, 1, 0 },
	{ "Au jardin", SRC_CROP, { { "i_c_axe", "Hache" }, { "i_c_mallet", "Maillet" }, { "i_c_hoe", "Binette" }, { "i_c_pick", "Pioche" }, { "i_c_shovel", "Pelle" } }, 300, 25, 1, 1, 10 },
	{ "Sur les rails", SRC_TRAIN, { { "i_c_steam", "Vapeur" }, { "i_c_bullet", "Grande vitesse" }, { "i_c_tram", "Tramway" }, { "i_c_diesel", "Diesel" }, { "i_c_subway", "Métro" } }, 1200, 60, 2, 1, 0 },
	{ "Grand large", SRC_SHIP, { { "i_c_buoy", "Balise" }, { "i_c_sail", "Voilier" }, { "i_c_row", "Barque" }, { "i_c_fan", "Hydroglisseur" }, { "i_c_pearl", "Poisson doré" } }, 1600, 80, 2, 1, 0 },
	{ "Bivouac", SRC_WILD, { { "i_c_tent", "Tente" }, { "i_c_fire", "Feu de camp" }, { "i_c_bed", "Couchage" }, { "i_c_bottle", "Gourde" }, { "i_c_bucket", "Seau" } }, 250, 25, 1, 1, 20 },
	{ "Fête foraine", SRC_CIVIC, { { "i_c_flume", "Bûche" }, { "i_c_mono", "Monorail" }, { "i_c_coaster", "Wagonnet" }, { "i_c_swing", "Sièges volants" }, { "i_c_cart", "Chariot de bois" } }, 900, 50, 2, 0, 20 },
	{ "Trésor oublié", SRC_FACTORY, { { "i_c_sword", "Épée" }, { "i_c_shield", "Rondache" }, { "i_c_bow", "Arc" }, { "i_c_goldc", "Écu d'or" }, { "i_c_mystery", "Dé enchanté" } }, 1500, 60, 3, 0, 0 },
};
const int NCOLLS = sizeof COLLS / sizeof COLLS[0];

const Person PEOPLE[] = {
	{ "girl_b", "Léa", "adjointe au maire", 0x6b4fd8 },
	{ "man_b", "Gus", "fermier", 0x3f9a4a },
	{ "girl_e", "Nina", "commerçante", 0xe0567a },
	{ "worker", "Théo", "chef de chantier", 0xe08a20 },
	{ "man_g", "Capitaine Marec", "transports", 0x2f7fc8 },
};

#define T0 { 0, nullptr, 0, nullptr }
// qui, niveau, titre, texte, tâches, pièces, xp, gemmes, permis, énergie
const Quest QUESTS[] = {
	{ 0, 1, "Bienvenue à Korinville", "Bonjour ! Cette vallée n'attend que vous. Commençons par loger quelqu'un.", { { G_PLACE, "house1", 1, "Bâtir une chaumière" }, T0, T0 }, 60, 5, 0, 0, 0 },
	{ 1, 1, "Les premières fraises", "Moi, c'est Gus. Un champ, un peu de patience, et la ville mangera !", { { G_PLANT, nullptr, 2, "Semer 2 champs" }, { G_HARVEST, nullptr, 2, "Récolter 2 champs" }, T0 }, 40, 6, 0, 0, 0 },
	{ 2, 1, "Ça sent le pain chaud", "Une ville sans boulangerie ? Impensable. Bâtissez, livrez, encaissez !", { { G_PLACE, "shop_bakery", 1, "Bâtir une boulangerie" }, { G_SUPPLY, nullptr, 1, "Livrer des marchandises à un commerce" }, T0 }, 80, 8, 1, 0, 0 },
	{ 0, 1, "Les loyers", "Une bulle au-dessus d'une maison ? Le loyer est prêt.", { { G_COLLECT, "house", 4, "Encaisser 4 loyers" }, { G_PLACE, "road", 4, "Poser 4 routes" }, T0 }, 80, 8, 0, 0, 5 },
	{ 1, 2, "Des carottes pour tous", "Les carottes demandent plus de temps, mais elles remplissent mieux les cageots.", { { G_CROP, "carrot", 3, "Récolter 3 champs de carottes" }, { G_PLACE, "sto_shed", 1, "Bâtir une remise" }, T0 }, 120, 12, 0, 0, 0 },
	{ 0, 2, "L'école du coin", "Pour accueillir plus d'habitants, il nous faut des services publics.", { { G_PLACE, "civ_school", 1, "Bâtir une école" }, { G_BUILT, "civ_school", 1, "La terminer au marteau" }, T0 }, 180, 15, 1, 0, 0 },
	{ 3, 2, "On défriche", "Théo, chef de chantier. Ces arbres et ces rochers cachent de bonnes choses.", { { G_CLEAR, nullptr, 4, "Déblayer 4 arbres ou rochers" }, T0, T0 }, 90, 10, 0, 1, 0 },
	{ 2, 3, "Dites-le avec des fleurs", "Un fleuriste, et tout le quartier sourit.", { { G_PLACE, "shop_florist", 1, "Bâtir un fleuriste" }, { G_PLACECAT, "decor", 4, "Poser 4 décorations" }, T0 }, 200, 18, 0, 0, 0 },
	{ 0, 3, "Un village", "Quarante habitants : ce sera officiellement un village !", { { G_POP, nullptr, 40, "Atteindre 40 habitants" }, { G_COLLECT, "house", 10, "Encaisser 10 loyers" }, T0 }, 220, 22, 1, 0, 0 },
	{ 3, 3, "Voir plus grand", "La ville est à l'étroit. Achetez la parcelle d'à côté.", { { G_EXPAND, nullptr, 1, "Acheter un terrain" }, T0, T0 }, 200, 20, 0, 1, 0 },
	{ 3, 4, "Du bois d'œuvre", "Pour bâtir sérieux, il faut du bois. Une scierie, vite !", { { G_PLACE, "fac_wood", 1, "Bâtir une scierie" }, { G_MAKE, "0", 6, "Produire 6 bois" }, T0 }, 260, 24, 1, 0, 0 },
	{ 1, 4, "La saison des blés", "Rien de plus beau qu'un champ de blé qui ondule.", { { G_CROP, "wheat", 4, "Récolter 4 champs de blé" }, { G_PLACE, "field", 3, "Labourer 3 champs de plus" }, T0 }, 240, 24, 0, 0, 0 },
	{ 2, 4, "En terrasse", "Un café, trois parasols, et la place s'anime.", { { G_PLACE, "shop_cafe", 1, "Bâtir le Café des Arts" }, { G_COLLECT, "shop", 6, "Encaisser 6 commerces" }, T0 }, 320, 28, 0, 0, 10 },
	{ 4, 5, "En voiture !", "Capitaine Marec, transports en tout genre. La gare est à vous !", { { G_TRAIN, nullptr, 2, "Faire partir 2 trains" }, T0, T0 }, 300, 30, 1, 0, 0 },
	{ 0, 5, "Le courrier arrive", "Les habitants veulent des nouvelles du monde.", { { G_BUILT, "civ_post", 1, "Bâtir une poste" }, { G_POP, nullptr, 70, "Atteindre 70 habitants" }, T0 }, 400, 34, 0, 1, 0 },
	{ 3, 6, "Rénovation", "Un bâtiment amélioré rapporte bien plus. Un clic droit dessus, puis Améliorer.", { { G_UPGRADE, nullptr, 2, "Améliorer 2 bâtiments" }, T0, T0 }, 400, 36, 1, 0, 0 },
	{ 1, 6, "Circuit court", "Du champ à l'étal, sans détour.", { { G_PLACE, "shop_grocer", 1, "Bâtir un primeur" }, { G_SUPPLY, nullptr, 8, "Livrer 8 commerces" }, T0 }, 450, 38, 0, 0, 0 },
	{ 2, 7, "Carnet de commandes", "Les villes voisines ont besoin de nous. Regardez les commandes !", { { G_ORDER, nullptr, 3, "Honorer 3 commandes" }, T0, T0 }, 500, 42, 1, 1, 0 },
	{ 3, 7, "Rouge brique", "Le bois, c'est bien. La brique, ça tient.", { { G_PLACE, "fac_brick", 1, "Bâtir une briqueterie" }, { G_MAKE, "1", 9, "Produire 9 briques" }, T0 }, 550, 44, 0, 0, 0 },
	{ 1, 7, "Tomates anciennes", "Ma grand-mère en avait quarante sortes.", { { G_CROP, "tomato", 6, "Récolter 6 champs de tomates" }, T0, T0 }, 420, 40, 0, 0, 10 },
	{ 0, 8, "Au feu !", "Des pompiers, et tout le monde dort mieux.", { { G_BUILT, "civ_fire", 1, "Bâtir une caserne" }, { G_POP, nullptr, 150, "Atteindre 150 habitants" }, T0 }, 800, 55, 1, 1, 0 },
	{ 2, 9, "Quattro stagioni", "Le four chauffe, il manque les murs autour.", { { G_PLACE, "shop_pizzeria", 1, "Bâtir une pizzeria" }, { G_COLLECT, "shop", 15, "Encaisser 15 commerces" }, T0 }, 900, 60, 0, 0, 0 },
	{ 4, 9, "L'appel du large", "Le port est rénové : à nous les îles !", { { G_SHIP, nullptr, 2, "Faire partir 2 bateaux" }, T0, T0 }, 900, 65, 2, 0, 0 },
	{ 1, 9, "Un étang, des canards", "Il faut aussi un coin pour ne rien faire.", { { G_PLACE, "dec_pond", 1, "Creuser un étang" }, { G_HARVEST, nullptr, 20, "Récolter 20 champs" }, T0 }, 700, 58, 0, 0, 15 },
	{ 3, 10, "Transparence", "Le verre ouvre la voie aux belles façades.", { { G_PLACE, "fac_glass", 1, "Bâtir une verrerie" }, { G_MAKE, "2", 9, "Produire 9 verres" }, T0 }, 1200, 72, 1, 0, 0 },
	{ 0, 11, "Force tranquille", "Un commissariat pour une ville qui grandit.", { { G_BUILT, "civ_police", 1, "Bâtir un commissariat" }, { G_POP, nullptr, 260, "Atteindre 260 habitants" }, T0 }, 1500, 85, 1, 1, 0 },
	{ 2, 11, "Rayon poésie", "Il était une fois une librairie…", { { G_PLACE, "shop_books", 1, "Bâtir une librairie" }, { G_ORDER, nullptr, 5, "Honorer 5 commandes" }, T0 }, 1400, 85, 0, 0, 0 },
	{ 1, 11, "Le maïs monte", "Plus haut que moi, je vous dis !", { { G_CROP, "corn", 8, "Récolter 8 champs de maïs" }, { G_PLACE, "sto_silo", 1, "Bâtir des silos" }, T0 }, 1300, 85, 0, 0, 0 },
	{ 4, 12, "Collectionneur", "Une série complète s'échange contre un beau cadeau.", { { G_COLLECTION, nullptr, 1, "Échanger une collection" }, { G_TRAIN, nullptr, 6, "Faire partir 6 trains" }, T0 }, 1500, 90, 2, 0, 0 },
	{ 3, 13, "Une lumière en mer", "Votre première merveille : un phare, en trois étapes.", { { G_BUILT, "won_light", 1, "Achever le Phare du large" }, T0, T0 }, 3000, 160, 5, 1, 0 },
	{ 2, 13, "Criée du matin", "Qui a dit que le poisson n'avait pas la cote ?", { { G_PLACE, "shop_fish", 1, "Bâtir une poissonnerie" }, { G_SHIP, nullptr, 4, "Faire partir 4 bateaux" }, T0 }, 1900, 110, 0, 0, 0 },
	{ 0, 14, "Le savoir pour tous", "Des livres pour toute la ville.", { { G_BUILT, "civ_library", 1, "Bâtir une bibliothèque" }, { G_POP, nullptr, 450, "Atteindre 450 habitants" }, T0 }, 2600, 130, 1, 1, 0 },
	{ 1, 14, "Face au soleil", "Des tournesols à perte de vue.", { { G_CROP, "sun", 8, "Récolter 8 champs de tournesols" }, { G_PLACE, "sto_barn", 1, "Bâtir une grange" }, T0 }, 2300, 125, 0, 0, 20 },
	{ 3, 16, "L'âge de l'acier", "Avec de l'acier, on touche le ciel.", { { G_PLACE, "fac_steel", 1, "Bâtir une aciérie" }, { G_MAKE, "3", 12, "Produire 12 aciers" }, T0 }, 3200, 160, 2, 0, 0 },
	{ 2, 16, "Haute couture", "La mode est arrivée jusqu'ici.", { { G_PLACE, "shop_clothes", 1, "Bâtir une boutique de mode" }, { G_UPGRADE, nullptr, 5, "Améliorer 5 bâtiments" }, T0 }, 3000, 150, 0, 0, 0 },
	{ 4, 17, "Cadeau du ciel", "Une montgolfière passe parfois. Touchez-la !", { { G_GIFT, nullptr, 3, "Attraper 3 cadeaux" }, { G_TRAIN, nullptr, 8, "Faire partir 8 trains" }, T0 }, 3000, 160, 2, 0, 0 },
	{ 0, 18, "En bonne santé", "Une ville de cette taille mérite son hôpital.", { { G_BUILT, "civ_clinic", 1, "Bâtir un hôpital" }, { G_POP, nullptr, 800, "Atteindre 800 habitants" }, T0 }, 5000, 220, 2, 1, 0 },
	{ 1, 18, "La plus grosse citrouille", "Le concours a lieu à l'automne.", { { G_CROP, "pumpkin", 8, "Récolter 8 champs de citrouilles" }, { G_EXPAND, nullptr, 2, "Acheter 2 terrains" }, T0 }, 4200, 200, 0, 0, 0 },
	{ 3, 20, "Dix nacelles", "Une grande roue ! Je n'en dors plus.", { { G_BUILT, "won_wheel", 1, "Achever la Grande roue" }, T0, T0 }, 9000, 380, 8, 1, 0 },
	{ 2, 20, "Au rayon des petits", "Et des grands, soyons honnêtes.", { { G_PLACE, "shop_toys", 1, "Bâtir un magasin de jouets" }, { G_COLLECT, "shop", 40, "Encaisser 40 commerces" }, T0 }, 6000, 260, 0, 0, 0 },
	{ 4, 21, "Trafic fluvial", "Les quais ne désemplissent plus.", { { G_SHIP, nullptr, 8, "Faire partir 8 bateaux" }, { G_COLLECTION, nullptr, 2, "Échanger 2 collections" }, T0 }, 6500, 280, 2, 1, 0 },
	{ 0, 23, "Les trois coups", "Le rideau se lève sur la vie culturelle.", { { G_BUILT, "civ_theatre", 1, "Bâtir un théâtre" }, { G_POP, nullptr, 1500, "Atteindre 1500 habitants" }, T0 }, 9500, 380, 2, 1, 0 },
	{ 1, 23, "Vendanges", "Les grappes sont mûres, à vos paniers !", { { G_CROP, "grape", 10, "Récolter 10 champs de raisin" }, T0, T0 }, 7000, 320, 0, 0, 25 },
	{ 3, 24, "Façades rénovées", "Trois étoiles, sinon rien.", { { G_UPGRADE, nullptr, 10, "Améliorer 10 bâtiments" }, { G_MAKE, "3", 30, "Produire 30 aciers" }, T0 }, 9000, 380, 1, 0, 0 },
	{ 2, 26, "Mille reflets", "Une bijouterie, un vigile et du goût.", { { G_PLACE, "shop_jewelry", 1, "Bâtir une bijouterie" }, { G_ORDER, nullptr, 12, "Honorer 12 commandes" }, T0 }, 12000, 460, 2, 0, 0 },
	{ 0, 26, "Coffre-fort", "La Banque centrale s'installe chez nous.", { { G_BUILT, "civ_bank", 1, "Bâtir la Banque centrale" }, { G_POP, nullptr, 2500, "Atteindre 2500 habitants" }, T0 }, 15000, 540, 2, 1, 0 },
	{ 3, 28, "Les voiles blanches", "Un opéra au bord de l'eau, ça vous dit ?", { { G_BUILT, "won_opera", 1, "Achever l'Opéra des Voiles" }, T0, T0 }, 26000, 900, 12, 1, 0 },
	{ 2, 28, "Silence, ça tourne", "La salle est pleine dès le premier soir.", { { G_PLACE, "shop_cinema", 1, "Bâtir un cinéma" }, { G_COLLECT, "shop", 60, "Encaisser 60 commerces" }, T0 }, 17000, 620, 0, 0, 0 },
	{ 1, 28, "Champs de Provence", "Toute la vallée sent la lavande.", { { G_CROP, "lavender", 12, "Récolter 12 champs de lavande" }, T0, T0 }, 15000, 600, 1, 0, 30 },
	{ 4, 30, "La Flèche bleue", "Le plus beau train du pays s'arrête ici.", { { G_TRAIN, nullptr, 15, "Faire partir 15 trains" }, { G_SHIP, nullptr, 10, "Faire partir 10 bateaux" }, T0 }, 20000, 750, 3, 2, 0 },
	{ 0, 31, "L'air du temps", "Une ville moderne tourne avec le vent.", { { G_BUILT, "civ_wind", 1, "Bâtir un parc éolien" }, { G_POP, nullptr, 4000, "Atteindre 4000 habitants" }, T0 }, 28000, 900, 3, 1, 0 },
	{ 3, 33, "Sensations fortes", "Plus haut, plus vite, plus rouge !", { { G_BUILT, "won_coaster", 1, "Achever le Grand Huit" }, T0, T0 }, 45000, 1400, 15, 1, 0 },
	{ 2, 33, "Quatre étoiles", "Les voyageurs ne veulent plus repartir.", { { G_PLACE, "shop_hotel", 1, "Bâtir le Grand Hôtel" }, { G_COLLECTION, nullptr, 4, "Échanger 4 collections" }, T0 }, 32000, 1100, 2, 0, 0 },
	{ 0, 35, "Cap sur l'avenir", "Une université, et la ville pense à demain.", { { G_BUILT, "civ_univ", 1, "Bâtir l'université" }, { G_POP, nullptr, 6500, "Atteindre 6500 habitants" }, T0 }, 50000, 1600, 4, 2, 0 },
	{ 3, 38, "Cinq cents marches", "La Tour de Cuivre sera notre signature.", { { G_BUILT, "won_tower", 1, "Achever la Tour de Cuivre" }, T0, T0 }, 80000, 2400, 20, 2, 0 },
	{ 4, 38, "Tour du monde", "Sept escales, et retour avant la nuit.", { { G_SHIP, nullptr, 15, "Faire partir 15 bateaux" }, { G_GIFT, nullptr, 8, "Attraper 8 cadeaux" }, T0 }, 60000, 1900, 4, 2, 0 },
	{ 2, 40, "La coupole de verre", "Cent boutiques sous un seul toit.", { { G_PLACE, "shop_mall", 1, "Bâtir les Galeries Korin" }, { G_COLLECT, "shop", 100, "Encaisser 100 commerces" }, T0 }, 90000, 2800, 5, 0, 0 },
	{ 0, 40, "Le grand match", "La finale se jouera chez nous.", { { G_BUILT, "civ_stadium", 1, "Bâtir le Grand Stade" }, { G_POP, nullptr, 10000, "Atteindre 10000 habitants" }, T0 }, 110000, 3200, 6, 2, 0 },
	{ 3, 45, "Compte à rebours", "Trois, deux, un… Korinville a rendez-vous avec les étoiles.", { { G_BUILT, "won_rocket", 1, "Achever le Centre spatial" }, T0, T0 }, 250000, 6000, 50, 0, 0 },
};
const int NQUESTS = sizeof QUESTS / sizeof QUESTS[0];

const Medal MEDALS[] = {
	{ "i_coin", "Percepteur", "recettes encaissées", S_COLLECT, { 50, 500, 3000 } },
	{ "i_farm", "Pouce vert", "champs récoltés", S_HARVEST, { 30, 300, 1500 } },
	{ "i_goods", "Fournisseur", "commerces livrés", S_SUPPLY, { 20, 200, 1000 } },
	{ "i_hammer", "Bâtisseur", "bâtiments terminés", S_BUILT, { 15, 60, 150 } },
	{ "i_chart", "Fortune", "pièces gagnées", S_EARNED, { 10000, 500000, 10000000 } },
	{ "i_people", "Terre d'accueil", "habitants", S_POP, { 100, 1500, 8000 } },
	{ "i_land", "Pionnier", "terrains achetés", S_EXPAND, { 3, 15, 40 } },
	{ "i_train", "Chef de gare", "trains revenus", S_TRAIN, { 5, 50, 200 } },
	{ "i_ship", "Loup de mer", "bateaux revenus", S_SHIP, { 5, 40, 150 } },
	{ "i_orders", "Parole tenue", "commandes honorées", S_ORDER, { 5, 50, 200 } },
	{ "i_wood", "Bûcheron", "arbres et rochers déblayés", S_CLEAR, { 10, 80, 250 } },
	{ "i_album", "Collectionneur", "collections échangées", S_COLL, { 1, 10, 40 } },
	{ "i_star", "Rénovateur", "améliorations", S_UPGRADE, { 5, 40, 120 } },
	{ "i_gift", "Tête en l'air", "cadeaux attrapés", S_GIFT, { 3, 25, 100 } },
	{ "i_factory", "Industriel", "matières produites", S_MAKE, { 30, 500, 3000 } },
	{ "i_wonder", "Visionnaire", "merveilles achevées", S_WONDER, { 1, 3, 6 } },
	{ "i_energy", "Mains agiles", "meilleure série de récoltes", S_COMBO, { 10, 25, 50 } },
};
const int NMEDALS = sizeof MEDALS / sizeof MEDALS[0];

const Rank RANKS[] = { { "Hameau", 0, 0 }, { "Village", 40, 2 }, { "Bourg", 150, 3 }, { "Petite ville", 450, 4 }, { "Ville", 1200, 6 }, { "Grande ville", 3000, 8 }, { "Métropole", 6500, 12 }, { "Mégapole", 12000, 25 } };
const int NRANKS = sizeof RANKS / sizeof RANKS[0];

int xpFor (int l) { return (int) (14 * powf ((float) l, 1.72f)) + 4 * l; }

}
