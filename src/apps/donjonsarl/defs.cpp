// defs.cpp -- Donjon SARL : les tables (defs.h).
#include "defs.h"
#include <string.h>

namespace kv {

const FamDef FAMS[NFAM] = {
	{ "", "", 0, "" },
	{ "Combat", "i_fight", 0xe5484d, "Du danger. Les barbares adorent, les familles moins." },
	{ "Piège", "i_trap", 0xe0509a, "De la surprise. Plus drôle quand on ne s'y attend pas." },
	{ "Énigme", "i_puzzle", 0x8458e0, "De la surprise pour la tête. Le bonheur des magiciennes." },
	{ "Répit", "i_rest", 0x3fb58a, "Fait retomber la tension. Vaut bien plus après une frayeur." },
	{ "Trésor", "i_loot", 0xf0b020, "Ce qu'ils racontent en rentrant. Les voleurs ne viennent que pour ça." },
	{ "Final", "i_final", 0x2fa85a, "La dernière salle décide de la note. Gardez-la pour la fin." },
};

const RoomDef ROOMS[NROOMDEFS] = {
	{ "patrol", "La patrouille", "Deux squelettes font leur ronde. Ils tombent toujours à temps.", "sk_minion", FIGHT, 1, 220, 3, 2, 1, 0, 0, 8, nullptr },
	{ "chest", "Le coffre", "Un coffre, seul, au milieu d'une salle vide. Personne ne se méfie jamais.", "chest", LOOT, 1, 180, 3, 0, 1, 0, 2.5f, 7, nullptr },
	{ "spikes", "Les piques en mousse", "Elles jaillissent, ils hurlent. Lavables en machine.", "i_trap", TRAP, 2, 340, 3.5f, 1.5f, 2.5f, 0, 0, 7, nullptr },
	{ "camp", "Le feu de camp", "Trois bûches et une histoire de famille. Ils posent enfin les épées.", "campfire", REST, 3, 380, 3, 0, 0, 3, 0, 8, nullptr },
	{ "crypt", "La crypte", "Trois cercueils qui grincent sur commande. Huilez surtout pas.", "coffin", FIGHT, 4, 640, 5, 2.8f, 2, 0, 0, 9, nullptr },
	{ "bknight", "Le chevalier noir", "Intermittent du spectacle. Il exige de mourir face au public.", "knight", FINAL, 5, 950, 7, 3, 1.5f, 0, 0, 10, "Sire Courant d'Air" },
	{ "arrows", "Les flèches à ventouse", "Une gargouille les crache. Certains repartent avec une sur le front.", "arrowface", TRAP, 7, 1300, 6, 2, 3, 0, 0, 7.5f, nullptr },
	{ "goblins", "Les gobelins maladroits", "Ils se battent contre les héros, puis entre eux, puis contre une porte.", "gob_a", FIGHT, 8, 1700, 7, 2, 2.5f, 0, 0, 9, nullptr },
	{ "fountain", "La fontaine aux vœux", "Une pièce, un vœu. Vous ramassez les pièces le soir.", "fountain", REST, 7, 1400, 6, 0, .5f, 3.5f, 0, 8, nullptr },
	{ "levers", "Les trois leviers", "Deux ne servent à rien. Eux ne le sauront jamais.", "lever", PUZZLE, 9, 2100, 7.5f, 0, 2.5f, .5f, 0, 9, nullptr },
	{ "boulder", "La boule géante", "Quatre mètres de carton. Le bruit vient d'un tonneau.", "boulder", TRAP, 10, 2700, 8.5f, 3, 3.5f, 0, 0, 8, nullptr },
	{ "mimic", "Le mimic", "Un coffre qui mord. Il s'excuse après.", "mimic", LOOT, 11, 3300, 9, 1.5f, 3, 0, 2.5f, 8, nullptr },
	{ "duel", "Le duel d'honneur", "Un seul adversaire, mais il a fait le conservatoire.", "sk_warrior", FIGHT, 13, 4600, 11, 3.5f, 2, 0, 0, 10, nullptr },
	{ "merchant", "Le marchand égaré", "« Tiens, des aventuriers ! » Égaré ici depuis onze ans, tous les jours.", "merchant", REST, 12, 3900, 10, 0, 1, 3, 1, 8, nullptr },
	{ "statues", "Les statues tournantes", "Il faut qu'elles se regardent. Après, elles sont gênées.", "knight", PUZZLE, 14, 5400, 12, .5f, 3, 0, 0, 9, nullptr },
	{ "bridge", "Le pont qui s'écroule", "Il s'écroule derrière eux. Toujours derrière. On a insisté.", "plank", TRAP, 15, 6400, 13, 3.5f, 4, 0, 0, 8.5f, nullptr },
	{ "lich", "La liche dépressive", "Elle voulait conquérir le monde. Maintenant elle voudrait en parler.", "sk_mage", FINAL, 16, 8800, 17, 3.5f, 3, 1, 0, 11, "Mortimer" },
	{ "library", "La bibliothèque hantée", "Les livres volent. Rendez-les avant jeudi.", "bookset", FIGHT, 17, 8600, 15, 3, 3.5f, 0, 0, 9.5f, nullptr },
	{ "gold", "Le tas d'or de location", "Rendu le lundi, compté pièce par pièce par un nain.", "goldheap", LOOT, 18, 9800, 16, 0, 2, 0, 4.5f, 8, nullptr },
	{ "talkdoor", "La porte qui parle", "Elle pose des énigmes. Elle s'ennuie. Elle ne lâche plus personne.", "talkdoor", PUZZLE, 19, 11500, 18, 0, 3.5f, 1, 0, 9.5f, nullptr },
	{ "lab", "Le laboratoire", "Mélangez tout, attendez la fumée. Aucun produit n'est dangereux, sauf le vert.", "cauldron", PUZZLE, 21, 15500, 21, 1.5f, 4, 0, 0, 9, nullptr },
	{ "arena", "L'arène", "Quatre gladiateurs, et un public de crânes très bien élevé.", "arenaring", FIGHT, 22, 18500, 24, 4.5f, 2.5f, 0, 0, 11, nullptr },
	{ "panorama", "Le balcon panoramique", "La vue est peinte. Le vertige est vrai.", "panorama", REST, 20, 13500, 19, 0, 1.5f, 4.5f, 0, 8, nullptr },
	{ "flames", "Les cracheurs de feu", "Trois petites gueules de cuivre. Et une tisane tiède pour les effets.", "firehead", TRAP, 23, 21000, 26, 4, 4, 0, 0, 8.5f, nullptr },
	{ "golem", "Le golem de carton", "Haut, bas, fragile. Il pleure s'il pleut.", "golem", FINAL, 24, 27000, 31, 4, 3.5f, 0, 0, 11, "Cartonax" },
	{ "dragon", "Le dragon titulaire", "Il a un agent, une loge et des principes. Il crache quand il veut.", "dragon", FINAL, 26, 42000, 42, 5, 4.5f, 0, 1, 13, "Gérard" },
};
int roomOf (const char *id) { for (int i = 0; i < NROOMDEFS; i++) if (!strcmp (ROOMS[i].id, id)) return i; return -1; }

const PlaceDef PLACES[NPLACES] = {
	{ "lodge", "La loge", "Avec un café, les squelettes voisins se remontent tout seuls.", "coffee", 6, 900, true },
	{ "workshop", "L'atelier", "Les pièges et les énigmes voisins se réarment tout seuls.", "workbench", 7, 1400, true },
	{ "vault", "La réserve d'or", "Les coffres voisins se remplissent tout seuls.", "coins3", 8, 1800, true },
	{ "canteen", "La cantine", "Ventre plein : les régisseurs vont un quart plus vite.", "stove", 9, 2400, false },
	{ "infirmary", "L'infirmerie", "Les héros assommés se réveillent soignés, et ne demandent plus de remboursement.", "cot", 10, 3000, false },
	{ "complaints", "Les réclamations", "On les écoute, on tamponne. Les mauvaises notes font deux fois moins mal.", "desk", 13, 5200, false },
	{ "costumes", "Les costumes", "Des ourlets, enfin. Les salles voisines plaisent davantage.", "rack", 12, 4400, true },
	{ "control", "La régie", "Trois boules de cristal. La diversion revient deux fois plus vite, et le doute monte moins.", "crystals", 14, 6500, false },
	{ "tunnel", "Le raccourci", "Deux rideaux entre les rangées : les groupes craintifs coupent par là et payent leur part.", "tunnel", 13, 5800, false },
	{ "school", "L'école de théâtre", "« Meurs avec le ventre ! » L'équipe apprend deux fois plus vite.", "blackboard", 16, 9000, false },
};

const TypeDef TYPES[NTYPES] = {	//                                                                                                                 rien  combat piège énigme répit trésor final
	{ "Barbare", "Barbares", "Aime taper. Casse le décor, et c'est facturé.", { "barbarian", "barbarian2", "barbarian" }, 1, 4, 1, { 1, 1.40f, 1.0f, .60f, .85f, 1.0f, 1.10f }, { "h_axe2", nullptr }, "swing" },
	{ "Magicienne", "Magiciennes", "Aime les énigmes. Corrige les fautes sur les murs.", { "mage", "mage2", "mage" }, 1, 2, 1.1f, { 1, .85f, .90f, 1.45f, 1.05f, .90f, 1.05f }, { "h_staff", nullptr }, "cast" },
	{ "Voleur", "Voleurs", "Aime les coffres. Repart avec les couverts.", { "hooded", "rogue", "hooded" }, 1, 3, .9f, { 1, .85f, 1.05f, 1.0f, .75f, 1.50f, 1.0f }, { "h_dagger", nullptr }, "slash" },
	{ "Chevalier", "Chevaliers", "Aime les grands finals. Demande où est la princesse.", { "knight", "knight2", "knight" }, 1, 4, 1.3f, { 1, 1.10f, .90f, .85f, .85f, .85f, 1.45f }, { "h_sword", "h_shield" }, "slash" },
	{ "Rôdeuse", "Rôdeuses", "Aime les pièges : elle parie avec elle-même qu'elle les verra.", { "ranger", "ranger", "ranger" }, 2, 3, 1, { 1, .95f, 1.45f, 1.05f, 1.0f, .85f, 1.0f }, { nullptr, "h_bow" }, "cast" },
	{ "Famille", "Familles", "Aime les pièges doux et les répits. N'aime pas le vrai danger.", { "dad", "kid_a", "kid_b" }, 2, 1, 1.5f, { 1, .85f, 1.20f, 1.05f, 1.35f, 1.15f, 1.0f }, { nullptr, nullptr }, "throw" },
	{ "Vétéran", "Vétérans", "A tout vu. N'aime que les parcours variés.", { "veteran", "veteran", "veteran" }, 3, 5, 1.6f, { 1, .95f, .95f, .95f, .95f, .95f, 1.10f }, { "h_axe", nullptr }, "swing" },
	{ "Barde", "Bardes", "Aime les surprises, et le raconte à tout le monde.", { "bard", "bard", "bard" }, 3, 2, 1.1f, { 1, .85f, 1.20f, 1.05f, 1.20f, .85f, 1.30f }, { nullptr, "h_lute" }, "dance" },
};
const char *FIRST[NFIRST] = { "Brunehilde", "Eudes", "Gontran", "Isaure", "Thibaut", "Mahaut", "Enguerrand", "Aliénor", "Gauvain", "Yseult", "Bertrade", "Lancelin", "Cunégonde", "Perrin", "Oriane", "Godefroy", "Sibylle", "Anselme", "Hermine", "Clotaire", "Philippa", "Renaud", "Blanche", "Foulques", "Ermeline", "Guerric", "Rosemonde", "Amaury", "Mélisande", "Tancrède",
	"Jehanne", "Barnabé", "Ondine", "Hugues", "Pétronille", "Yvain", "Agnès", "Roland", "Guenièvre", "Bohémond" };

const ChainDef CHAINS[NCHAINS] = {
	{ "Le piège évident", "Un couloir vide, puis un coffre. Ils y vont. Ils y vont toujours.", { ".void", "chest", nullptr } },
	{ "La récompense", "Un combat, puis de l'or : l'aventure telle qu'on la raconte.", { ".fight", ".loot", nullptr } },
	{ "Le calme avant la tempête", "Un répit juste avant le final.", { ".rest", ".final", nullptr } },
	{ "La fuite héroïque", "Une bagarre, et le pont s'écroule derrière eux.", { ".fight", "bridge", nullptr } },
	{ "Le doute raisonnable", "Un vrai coffre, puis un qui mord. Plus jamais ils n'ouvriront un placard.", { "chest", "mimic", nullptr } },
	{ "Réveil difficile", "Ils s'assoient au feu, et les cercueils s'ouvrent.", { "camp", "crypt", nullptr } },
	{ "L'échauffement", "La patrouille, puis le maître d'armes.", { "patrol", "duel", nullptr } },
	{ "La douche froide", "Des flammes, puis une fontaine. Ils ne font plus de vœu, ils boivent.", { "flames", "fountain", nullptr } },
	{ "Le client idéal", "De l'or, puis un marchand. Quel hasard.", { ".loot", "merchant", nullptr } },
	{ "La méfiance", "Un piège, puis des leviers : plus personne n'ose toucher.", { ".trap", "levers", nullptr } },
	{ "Cours, cours !", "La boule derrière, le pont devant.", { "boulder", "bridge", nullptr } },
	{ "Tête et jambes", "Une énigme, puis un combat. Chacun son tour de briller.", { ".puzzle", ".fight", nullptr } },
	{ "La lecture du soir", "Le feu, puis les livres. Qui volent.", { "camp", "library", nullptr } },
	{ "Le regard des autres", "Des statues, puis une porte qui les commente.", { "statues", "talkdoor", nullptr } },
	{ "La vue d'en haut", "Le vertige peint, puis le vide pour de faux.", { "panorama", "bridge", nullptr } },
	{ "La potion de trop", "Le laboratoire, puis les flammes. C'était donc le vert.", { "lab", "flames", nullptr } },
	{ "Les frères ennemis", "Des gobelins, puis des gladiateurs. Le niveau monte.", { "goblins", "arena", nullptr } },
	{ "La thérapie", "On passe à la fontaine, puis on écoute la liche.", { "fountain", "lich", nullptr } },
	{ "Haut, bas, fragile", "La boule en carton, puis le golem en carton. Personne ne voit le lien.", { "boulder", "golem", nullptr } },
	{ "Le gardien du trésor", "L'or, puis son propriétaire. Il n'est pas content.", { "gold", "dragon", nullptr } },
	{ "Crescendo", "Un combat, un piège, un final : le souffle coupé.", { ".fight", ".trap", ".final" } },
	{ "Les trois actes", "Une énigme, un combat, un trésor. Aristote approuverait.", { ".puzzle", ".fight", ".loot" } },
	{ "La grande peur", "Deux pièges de suite, puis un répit. Ils pleurent de rire, ou presque.", { ".trap", ".trap", ".rest" } },
	{ "Le festin du brave", "Un combat, un répit, un combat.", { ".fight", ".rest", ".fight" } },
	{ "La chasse au trésor", "Une énigme qui mène à un coffre.", { ".puzzle", ".loot", nullptr } },
	{ "Morts et bien morts", "La crypte, puis la liche. Une affaire de famille.", { "crypt", "lich", nullptr } },
	{ "Le point sensible", "Des piques, puis des flèches. Toujours au même endroit.", { "spikes", "arrows", nullptr } },
	{ "Deux chevaliers", "Un duel, puis le chevalier noir. Ils se connaissent, ça se voit.", { "duel", "bknight", nullptr } },
	{ "La réclamation", "Un marchand, puis un mimic. Ni repris, ni échangé.", { "merchant", "mimic", nullptr } },
	{ "Le silence", "Un couloir vide avant le final. On entend leurs genoux.", { ".void", ".final", nullptr } },
};

const TradeDef TRADES[NTRADES] = {
	{ "Régisseur", "Remet les salles en place pendant que vous regardez ailleurs.", "gob_a", 30, 3 },
	{ "Figurant", "Tête d'affiche d'une salle : combat, piège ou énigme. Elle plaît davantage.", "sk_rogue", 34, 3 },
	{ "Doublure", "Seconde la vedette d'un final. Le bouquet n'en est que plus beau.", "sk_mage", 60, 10 },
	{ "Accueil", "Sert à la taverne, vend à la boutique, console à l'infirmerie.", "innkeeper", 32, 6 },
};
const TraitDef TRAITS[NTRAITS] = {
	{ "Cabotin", "Meurt en quinze secondes. Le public adore." }, { "Discret", "Jamais vu, jamais surpris." }, { "Rapide", "Va un tiers plus vite." }, { "Maladroit", "Fait tomber des choses. Parfois au bon moment." }, { "Bagout", "Vendrait une torche à un aveugle." },
	{ "Économe", "Demande un tiers de salaire en moins. Personne ne sait pourquoi." }, { "Doué", "Apprend deux fois plus vite." }, { "Drôle", "Tout le monde rit, même les héros." }, { "Zélé", "Commence avant qu'on le lui demande." }, { "Rêveur", "Un peu lent, mais il répare avec amour." },
};
const char *BUFFS[NBUFFS] = { "Le spectacle plaît davantage", "Plus de groupes", "Régisseurs plus rapides", "Doute réduit", "Salaires allégés" };

const Dilemma DILEMMAS[NDILEMMAS] = {
	{ W_OSCAR, "La pause-café", "« Chef, on a voté. On veut une pause à dix heures. On n'a pas d'estomac, c'est pour le principe. »", 1, { { "Accordé", "Ils boivent, ça coule par terre, tout le monde est ravi.", -6, 0, 0, B_FUN, 2 }, { "Le spectacle d'abord", "Ils obéissent. Avec des soupirs. Sans poumons, c'est impressionnant.", 0, 20, 0, -1 - B_SPEED, 1 } } },
	{ W_GRUMEAU, "La brocante", "« J'ai trouvé une épée maudite pas chère ! Elle hurle la nuit. On la met où ? »", 1, { { "À l'entrée", "Les héros la trouvent « très immersive ».", -8, 0, 0, B_CROWD, 2 }, { "Revends-la", "Le brocanteur la reprend. Elle hurle au revoir.", 10, 0, 0, NBUFFS, 0 } } },
	{ W_OSCAR, "Nouvelles rotules", "« Les anciennes grincent. Les héros croient que c'est l'ambiance, mais moi, ça m'empêche de dormir. »", 2, { { "Rotules neuves", "Ils se relèvent en silence. C'est presque plus inquiétant.", -14, 30, 0, B_SPEED, 3 }, { "Un peu de beurre", "Ça ne grince plus. Ça sent le croissant.", -2, 0, 0, B_FUN, 1 } } },
	{ W_THORVALD, "La note de frais", "« Je lis ici : quarante litres de faux sang. Le mois a trente jours. Expliquez. »", 2, { { "Tout déclarer", "Il tamponne. Il a presque souri.", 0, 60, 0, B_WAGE, 2 }, { "C'est du ketchup", "Il goûte. Il en reprend. L'affaire est classée.", 8, 0, 0, NBUFFS, 0 } } },
	{ W_GERARD, "Le caprice de la vedette", "« Je ne travaille pas sans coussins. En plumes. De ma plume préférée. »", 3, { { "Des coussins", "La vedette rayonne. Les coussins aussi : ils ont pris feu.", -15, 0, 0, B_FUN, 3 }, { "Non", "Elle joue quand même. En regardant le mur.", 0, 0, -.05f, -1 - B_FUN, 1 } } },
	{ W_PERCEVAL, "Onze ans de fidélité", "« Je viens sauver ma princesse chaque mardi depuis onze ans. J'ai perdu ma carte de fidélité. »", 1, { { "Entrée offerte", "Il pleure un peu. Il amène ses cousins.", -4, 0, .08f, B_CROWD, 1 }, { "Pas de carte, pas d'entrée", "Il paie. Il s'excuse. Vous vous sentez mal.", 5, 0, -.03f, NBUFFS, 0 } } },
	{ W_ROSE, "La princesse s'ennuie", "« Onze ans dans la tour. J'ai lu tous les livres. Je peux tenir la caisse ? »", 2, { { "À la caisse", "Les ventes doublent. Perceval ne la reconnaît pas.", 14, 0, 0, NBUFFS, 0 }, { "Sur scène !", "Elle joue le monstre. C'est la meilleure du groupe.", 0, 40, 0, B_FUN, 2 } } },
	{ W_OUBLIETTE, "Une offre du concurrent", "« Vendez-moi vos plans. Un petit rien. Juste le couloir du fond. Et le reste. »", 2, { { "Vendre de faux plans", "Il fait creuser pendant trois jours. Il tombe sur un égout.", 18, 0, 0, NBUFFS, 0 }, { "Le mettre dehors", "Toute l'équipe applaudit. Même la porte.", 0, 50, .03f, B_SPEED, 1 } } },
	{ W_GRUMEAU, "La fuite", "« Il pleut dans la salle du fond. J'ai mis un seau. Le seau fuit. »", 1, { { "Un plombier", "C'est réglé. Le plombier demande une photo avec un squelette.", -9, 0, 0, B_DOUBT, 2 }, { "Ajoutez des nénuphars", "« Marécage maudit, sans supplément. » Personne n'a rien dit.", 0, 30, 0, NBUFFS, 0 } } },
	{ W_MORTIMER, "Le mémoire", "« J'ai écrit mes mémoires. Huit cents pages. Je voudrais les lire. Aux héros. Pendant le combat. »", 3, { { "Une page par jour", "Trois héros pleurent. Un quatrième demande la suite.", 0, 40, 0, B_FUN, 2 }, { "Vendons-les en boutique", "Best-seller. Il est encore plus triste : maintenant, on l'attend.", 16, 0, 0, NBUFFS, 0 } } },
	{ W_PINCE, "Une mesure de sécurité", "« Vos piques sont trop pointues. Vos trous, trop profonds. Votre noir, trop noir. »", 2, { { "Tout corriger", "Des coins en mousse partout. Les familles accourent.", -12, 0, .05f, B_CROWD, 2 }, { "Contester", "Formulaire 27-B, en trois exemplaires. Elle respecte ça.", 0, 60, 0, NBUFFS, 0 } } },
	{ W_OSCAR, "La troupe veut répéter", "« On a une idée : si on tombait tous en même temps ? Il nous faudrait une demi-journée. »", 3, { { "Répétez", "Un seul bruit. Le public se lève.", -10, 60, 0, B_FUN, 3 }, { "On ouvre", "Ils essaient quand même. L'un d'eux tombe la veille.", 0, 0, 0, NBUFFS, 0 } } },
	{ W_THORVALD, "Un placement", "« Mon cousin vend des mines. Pas des mines d'or. Des mines de crayon. C'est l'avenir. »", 3, { { "Investir", "Les écoles de magie en commandent des tonnes. Il avait raison.", 20, 0, 0, NBUFFS, 0 }, { "Garder l'argent", "Il soupire et ferme son grand livre. Très lentement.", 0, 30, 0, B_WAGE, 1 } } },
	{ W_ALDRIC, "La photo de famille", "« Ta grand-mère viendra dimanche. Elle croit que tu es notaire. »", 2, { { "Lui dire la vérité", "Elle a voulu essayer la boule géante. Deux fois.", 0, 50, .05f, B_CROWD, 1 }, { "Se déguiser en notaire", "Trois héros vous ont demandé un testament. Vous avez facturé.", 12, 0, 0, NBUFFS, 0 } } },
	{ W_GERARD, "L'agent rappelle", "« Mon client reçoit des offres. Un volcan, vue sur mer. Parlons de sa loge. »", 4, { { "Une loge plus grande", "Il a de la place pour sa queue. Il est méconnaissable.", -20, 0, 0, B_FUN, 4 }, { "Bon vent", "Il reste. Le volcan, c'était un camping.", 0, 60, 0, NBUFFS, 0 } } },
	{ W_GUILDA, "Un cours particulier", "« La Guilde m'envoie ses débutants. Vous pourriez les laisser gagner ? »", 2, { { "Bien sûr", "Ils gagnent toujours. Mais là, on leur a remis un diplôme.", 0, 40, .06f, B_CROWD, 2 }, { "C'est plus cher", "La Guilde paie sans regarder. Elle ne regarde jamais.", 15, 0, 0, NBUFFS, 0 } } },
};

const StarDef STARS[5] = {
	{ "La cave de l'oncle Aldric", "Trois salles, quatre squelettes et beaucoup de poussière", {} },
	{ "L'attraction du village", "Les coulisses s'ouvrent : une vraie équipe, une taverne, des pièges", { { ST_GROUPS, nullptr, 20, "Recevoir 20 groupes" }, { S_ROOMS, nullptr, 5, "Avoir 5 salles différentes sur le parcours" }, { ST_CHORES, nullptr, 100, "Remettre 100 éléments en place" }, { S_DAYMONEY, nullptr, 700, "Encaisser 700 en une journée" }, { S_RATING, nullptr, 34, "Atteindre 3,4 de réputation" } } },
	{ "Le donjon conventionné", "Des énigmes, une boutique, un raccourci, et des héros exigeants", { { ST_HAPPY, nullptr, 150, "Renvoyer 150 héros ravis" }, { S_STAFF, nullptr, 5, "Employer 5 personnes" }, { ST_CHAINS, nullptr, 5, "Découvrir 5 enchaînements" }, { S_DAYMONEY, nullptr, 3500, "Encaisser 3 500 en une journée" }, { S_RATING, nullptr, 37, "Atteindre 3,7 de réputation" } } },
	{ "La destination de l'année", "La grande séance du soir, l'arène, le golem", { { ST_FINALS, nullptr, 120, "Jouer 120 finals" }, { S_COURSE, nullptr, 8, "Un parcours de 8 salles" }, { ST_CHAINS, nullptr, 12, "Découvrir 12 enchaînements" }, { S_DAYMONEY, nullptr, 14000, "Encaisser 14 000 en une journée" }, { S_RATING, nullptr, 41, "Atteindre 4,1 de réputation" } } },
	{ "La légende", "Le dragon titulaire, et maître Oubliette au premier rang", { { ST_FIVES, nullptr, 250, "Recevoir 250 avis à cinq étoiles" }, { S_ROOMLEVEL, nullptr, 6, "Six salles au niveau 3" }, { ST_CHAINS, nullptr, 20, "Découvrir 20 enchaînements" }, { S_DAYMONEY, nullptr, 32000, "Encaisser 32 000 en une journée" }, { ST_WEEKS, nullptr, 3, "Battre Oubliettes & Fils 3 semaines" } } },
};

const PersonDef PEOPLE[NPEOPLE] = {
	{ "Oncle Aldric", "fondateur en retraite", "aldric", 7, 0xb79cff }, { "Grumeau", "régisseur en chef", "gob_a", 5, 0x8fdc9a }, { "Os-car", "délégué du personnel", "sk_minion", 0, 0xe8dcc0 }, { "Thorvald", "nain comptable", "dwarf", 0, 0x6fc3ff }, { "Sire Perceval", "habitué du mardi", "romeo", 0, 0xc8d4ea }, { "Maître Oubliette", "Oubliettes & Fils", "rival", 1, 0xd9a0f0 },
	{ "Princesse Rose", "princesse (contrat longue durée)", "princess", 2, 0xffb0d0 }, { "Dame Pince", "inspectrice de la Guilde", "inspector", 7, 0xa8b4c8 }, { "Gérard", "dragon titulaire", "dragon", 0, 0x9ae08a }, { "Mortimer", "liche", "sk_mage", 2, 0xc0a0ff }, { "Guilda", "Guilde des aventuriers", "ranger", 1, 0xffc07a },
};

const QuestDef QUESTS[] = {
	{ W_ALDRIC, 1, 1, -1, "Ils ne se relèvent pas seuls", "Les héros ne doivent rien savoir : pour eux, c'est une vraie aventure ! Mais regarde mes squelettes : par terre. Garde le bouton enfoncé et passe sur les tas d'os, avant le prochain groupe.", { { ST_CHORES, nullptr, 6, "Remettre 6 éléments en place" } }, 90, 10, "Clac, clac, clac. J'avais oublié comme c'est satisfaisant. Mon dos, lui, n'a pas oublié." },
	{ W_ALDRIC, 1, 1, 0, "Une salle de plus", "Il reste une place vide sur le parcours. Une salle vide, c'est un couloir. Un couloir, c'est de l'ennui. Ouvre le catalogue, en bas à droite.", { { ST_BUILT, nullptr, 1, "Installer une salle" } }, 120, 15, "Voilà ! Ça commence à ressembler à quelque chose de dangereux. Sans l'être. Surtout, sans l'être." },
	{ W_GRUMEAU, 2, 1, 1, "Des pièges qui piquent pas", "Chef, chef ! J'ai cousu des piques. En mousse ! J'ai testé sur Os-car, il a rien senti. Il sent jamais rien.", { { S_HAVE, "spikes", 1, "Installer les piques en mousse" }, { ST_SWEEPS, nullptr, 1, "Faire une série de 4 d'un seul geste" } }, 160, 20, "Ils ont hurlé ! Tous ! J'ai pleuré de joie derrière le mur." },
	{ W_ALDRIC, 3, 1, 1, "Le souffle court", "Après une bagarre, il faut qu'ils s'assoient. Sinon ils se fatiguent, et un héros fatigué lit les étiquettes. Un répit vaut double après une frayeur.", { { S_HAVE, "camp", 1, "Installer le feu de camp" }, { ST_GROUPS, nullptr, 12, "Recevoir 12 groupes" } }, 200, 25, "Tu as vu ? L'un d'eux a chanté. Faux, mais avec le cœur." },
	{ W_OSCAR, 3, 1, 1, "Soufflez-moi mon texte", "Chef, j'ai un trou. Enfin, j'en ai plein, mais là c'est dans le texte. Quand une bulle apparaît sur la scène, cliquez vite, avant qu'ils remarquent.", { { ST_PROMPTS, nullptr, 3, "Souffler 3 fois" } }, 180, 25, "« Arrière, manants ! » C'était ça. Je l'avais sur le bout de la langue. Que je n'ai pas non plus." },
	{ W_ALDRIC, 4, 1, 2, "Voir plus grand", "Au bout du couloir, c'est de la terre. Deux salles de plus, si on creuse. J'ai une pelle quelque part. Enfin, j'avais une pelle.", { { S_COLS, nullptr, 3, "Creuser une nouvelle galerie" } }, 260, 30, "Ça résonne ! Avant, c'était mon ventre qui résonnait comme ça." },
	{ W_PERCEVAL, 5, 1, 3, "Un adversaire à ma mesure", "Voilà onze ans que je cherche ma princesse. Il me faudrait, juste avant la sortie, quelqu'un de noir, de grand, et qui tombe bien.", { { S_HAVE, "bknight", 1, "Installer le chevalier noir" }, { ST_FINALS, nullptr, 5, "Jouer 5 finals" } }, 400, 40, "Quel combat ! Je reviens mardi. Il sera guéri mardi ?" },
	{ W_GUILDA, 5, 1, 4, "La bonne réputation", "La Guilde note tout. À trois étoiles et demie de moyenne, je vous inscris sur nos dépliants. Entre la boue et les marais.", { { S_RATING, nullptr, 33, "Atteindre 3,3 de réputation" }, { ST_HAPPY, nullptr, 40, "Renvoyer 40 héros ravis" } }, 450, 45, "Page quatre, en bas, à gauche. C'est un début." },
	// l'attraction du village
	{ W_GRUMEAU, 3, 1, -1, "Mes cousins cherchent du travail", "Chef, on court trop. J'ai des cousins. Ils savent remonter un squelette les yeux fermés. Des fois la tête est à l'envers, mais bon.", { { S_STAFF, "setter", 1, "Embaucher un régisseur" } }, 220, 25, "Il a fini avant moi. Je lui ai fait un croche-patte. C'est la famille." },
	{ W_OSCAR, 6, 2, 8, "Un endroit à nous", "Entre deux morts, on s'assoit où ? Une loge, avec une machine à café, et les copains du quartier se remontent tout seuls. Parole d'os.", { { S_PLACE, "lodge", 1, "Installer une loge en coulisses" } }, 600, 50, "Il y a une affiche « 0 jour sans accident ». On est très fiers." },
	{ W_ALDRIC, 7, 2, 8, "Une taverne, évidemment", "Ils attendent debout, dans le froid, avec de l'argent dans les poches. Ça me fend le cœur. Sers-leur à boire.", { { S_TAVERN, nullptr, 1, "Ouvrir la taverne" }, { ST_BEERS, nullptr, 20, "Servir 20 chopes" } }, 700, 60, "Santé ! Ils attendent en chantant. J'en ai même vu un reprendre la file." },
	{ W_THORVALD, 7, 2, 8, "Le registre", "Je suis le comptable de la banque. Je resterai dans vos couloirs. Ne faites pas attention à moi. Vous dépensez beaucoup en os.", { { S_DAYMONEY, nullptr, 1200, "Encaisser 1 200 en une journée" } }, 800, 60, "Bénéfice. Quel joli mot. Je vous l'encadre." },
	{ W_GUILDA, 8, 2, 7, "Ils commencent à parler", "Un héros affirme avoir vu un squelette boire un café. Faites diversion : un cri, une chauve-souris, n'importe quoi. Tant qu'ils ne regardent plus.", { { ST_DIVERSIONS, nullptr, 3, "Faire diversion 3 fois" } }, 750, 60, "Il jure maintenant avoir vu une chauve-souris boire un café. On ne le croit plus du tout." },
	{ W_GRUMEAU, 9, 2, 9, "J'ai pas touché au levier", "Trois leviers, chef. Un seul marche. J'ai oublié lequel. C'est ça, l'énigme !", { { S_HAVE, "levers", 1, "Installer les trois leviers" }, { S_FAMS, nullptr, 5, "Cinq genres de salles sur le parcours" } }, 1100, 70, "Une magicienne y a passé une heure. Elle a trouvé un quatrième levier. On l'avait pas mis." },
	{ W_PERCEVAL, 9, 2, 6, "Mes cousins, mes amis", "J'ai parlé de vous au village. J'ai tout raconté : le noir, le froid, la mort. Ils ont adoré. Ils arrivent.", { { S_DAYGROUPS, nullptr, 16, "Recevoir 16 groupes en une journée" } }, 1200, 80, "Mon cousin a une marque de ventouse sur le front. Il ne veut plus se laver." },
	{ W_OUBLIETTE, 10, 2, 7, "Un confrère", "Charmante petite cave. Chez Oubliettes & Fils, nous avons quatre étages, savez-vous. Et un parking. La semaine se joue au nombre de héros.", { { ST_WEEKS, nullptr, 1, "Gagner une semaine contre Oubliettes" } }, 1800, 100, "Un coup de chance. Une épidémie. Un marais en crue. Nous recompterons." },
	{ W_ALDRIC, 11, 2, 13, "Bien raconter", "Une aventure, c'est un ordre. Le combat puis l'or. Le calme puis la peur. Déplace tes salles, essaie. Je notais tout dans un carnet.", { { ST_CHAINS, nullptr, 6, "Découvrir 6 enchaînements" } }, 1500, 90, "« La récompense » ! C'est comme ça que j'ai séduit ta tante. Avec un combat et un coffre." },
	{ W_PINCE, 12, 2, 13, "Contrôle de routine", "Dame Pince, Guilde, service des normes. Je veux des blessures raisonnables et des sorties signalées. Formez votre personnel.", { { S_SKILL, nullptr, 2, "Former quelqu'un au niveau 2" }, { S_RATING, nullptr, 36, "Atteindre 3,6 de réputation" } }, 2000, 100, "Conforme. Je l'écris à regret." },
	// le donjon conventionné
	{ W_ALDRIC, 13, 3, -1, "La sortie passe par la boutique", "Règle numéro un, mon enfant : on ne sort jamais par où on est entré. On sort par la boutique.", { { S_SHOP, nullptr, 1, "Ouvrir la boutique" }, { ST_SOUVENIRS, nullptr, 40, "Vendre 40 souvenirs" } }, 3500, 120, "Ils repartent avec un mimic en peluche. Il mord aussi. On a eu une réclamation. Et douze commandes." },
	{ W_MORTIMER, 16, 3, 18, "Quelqu'un à qui parler", "J'ai six cents ans. J'ai levé des armées. Ce matin, j'ai pleuré devant une chaussette. Auriez-vous une place ? J'ai mon propre divan.", { { S_HAVE, "lich", 1, "Installer la liche dépressive" }, { ST_FINALS, nullptr, 60, "Jouer 60 finals" } }, 6000, 160, "Un barbare m'a serré dans ses bras. Il a dit que ça passerait. J'ai lancé un sort de mort. Par émotion." },
	{ W_ROSE, 14, 3, 18, "Changer de décor", "Onze ans que je regarde ce mur. Je propose un salon de thé, des statues, une porte à qui parler. Quelque chose pour la tête.", { { S_HAVE, "statues", 1, "Installer les statues tournantes" }, { (int) ST_FAMSCENES + PUZZLE, nullptr, 60, "Jouer 60 énigmes" } }, 5000, 140, "L'une des statues m'a fait un clin d'œil. Ne la grondez pas." },
	{ W_GRUMEAU, 14, 3, 13, "Un trou dans le mur", "Chef, les petits et les papis, ils voudraient sortir avant la fin. On perce un raccourci ? J'ai déjà le rideau.", { { S_PLACE, "tunnel", 1, "Installer un raccourci" } }, 4500, 140, "Ils passent, ils ressortent, ils achètent. J'ai compris le commerce, je crois." },
	{ W_THORVALD, 15, 3, 11, "Le deuxième registre", "Le premier est plein. C'est bon signe. J'ai apporté le grand, celui qui a un cadenas.", { { S_DAYMONEY, nullptr, 9000, "Encaisser 9 000 en une journée" }, { S_COURSE, nullptr, 7, "Un parcours de 7 salles" } }, 7000, 180, "J'ai dû acheter de l'encre. C'est la première fois depuis la chute de Moria." },
	{ W_OSCAR, 15, 3, 9, "Les intermittents", "Il nous faut une tête d'affiche par salle. Un nom. Quelqu'un qui sache mourir en faisant pleurer.", { { S_STAFF, nullptr, 8, "Employer 8 personnes" }, { ST_FALLS, nullptr, 500, "500 chutes de squelettes" } }, 6500, 180, "Hier, l'un de nous est mort si bien qu'une dame a envoyé des fleurs. On les a mangées. Elles sont tombées par terre." },
	{ W_PERCEVAL, 17, 3, 14, "La prophétie", "Il est écrit qu'un élu viendra. J'ai vérifié : ce n'est pas moi. J'ai vérifié trois fois. Organisez quelque chose, que je me change les idées.", { { ST_EVENTS, nullptr, 3, "Lancer 3 événements" } }, 7500, 180, "Un tournoi ! J'ai fini deuxième. Sur deux. Quel mardi." },
	{ W_GUILDA, 18, 3, 16, "Le guide relié", "Nous publions un guide, avec une couverture en cuir. Il me faut des parcours sans un temps mort.", { { ST_FIVES, nullptr, 60, "Recevoir 60 avis à cinq étoiles" }, { ST_CHAINS, nullptr, 12, "Découvrir 12 enchaînements" } }, 9000, 220, "Vous êtes en couverture. Enfin, votre porte. La moins moche." },
	// la destination de l'année
	{ W_ALDRIC, 19, 4, -1, "La grande séance", "Chaque soir, le dernier groupe vient pour le grand jeu : ils paient double, et ils parlent double. Que tout soit prêt.", { { (int) ST_FAMSCENES + FINAL, nullptr, 200, "Jouer 200 finals" }, { S_COURSE, nullptr, 9, "Un parcours de 9 salles" } }, 14000, 260, "Debout ! Ils ont applaudi debout ! Il faut dire qu'il n'y a pas de chaises." },
	{ W_GRUMEAU, 22, 4, 26, "Jeux du cirque", "Une arène, chef. Avec du sable. Et des gradins. Le public, c'est mes oncles. Enfin, leurs crânes. Ils sont d'accord.", { { S_HAVE, "arena", 1, "Installer l'arène" }, { (int) ST_FAMSCENES + FIGHT, nullptr, 600, "Jouer 600 combats" } }, 22000, 300, "Mon oncle Morve a fait la ola. Tout seul. C'était beau." },
	{ W_PINCE, 21, 4, 17, "La norme 5-étoiles", "Il existe un formulaire que je n'ai jamais donné à personne. Je l'ai sur moi. Au cas où.", { { S_ROOMLEVEL, nullptr, 5, "Cinq salles au niveau 3" }, { S_RATING, nullptr, 43, "Atteindre 4,3 de réputation" } }, 20000, 300, "Signez ici. Et ici. J'ai une poussière dans l'œil. Les deux." },
	{ W_ROSE, 23, 4, 20, "Il ne m'a pas reconnue", "Perceval m'a demandé son chemin, hier. Onze ans, et il m'a demandé où était la sortie. Montez-moi un vrai spectacle.", { { ST_EVENTS, nullptr, 10, "Lancer 10 événements" }, { ST_HAPPY, nullptr, 1200, "Renvoyer 1 200 héros ravis" } }, 26000, 320, "Il m'a offert une chope. Il dit que je lui rappelle quelqu'un." },
	{ W_GERARD, 26, 5, -1, "Le contrat", "Je suis Gérard. Dragon. Quatre siècles de scène. Je demande une grande salle, la dernière, et le silence quand je m'échauffe.", { { S_HAVE, "dragon", 1, "Installer le dragon titulaire" }, { (int) ST_FAMSCENES + FINAL, nullptr, 500, "Jouer 500 finals" } }, 60000, 500, "Hier, un enfant m'a dit que j'étais « presque comme un vrai ». Je suis un vrai. Je n'ai pas su quoi répondre." },
	{ W_OUBLIETTE, 28, 5, 15, "La dernière manche", "Mon père a fondé Oubliettes. Mon fils veut être boulanger. Faites-moi une offre, un jour. En attendant, je viens. En client. Incognito.", { { ST_WEEKS, nullptr, 6, "Battre Oubliettes 6 semaines" }, { S_RATING, nullptr, 47, "Atteindre 4,7 de réputation" } }, 90000, 700, "J'ai eu peur. Pour de vrai. La dernière fois, j'avais six ans. Merci. Ne le répétez pas." },
};
const int NQUESTS = sizeof QUESTS / sizeof QUESTS[0];

const MedalDef MEDALS[NMEDALS] = {
	{ "Rebouteux", "Éléments remis en place", "i_bones", ST_CHORES, { 150, 1500, 8000 } }, { "Coup de main", "Séries de 4 et plus", "i_hand", ST_SWEEPS, { 10, 80, 400 } }, { "Virtuose", "La plus longue série", "i_bolt", S_COMBO, { 8, 14, 22 } }, { "Hôte de marque", "Groupes reçus", "i_people", ST_GROUPS, { 60, 500, 2500 } }, { "Marchand de rêve", "Héros ravis", "i_happy", ST_HAPPY, { 100, 1200, 6000 } },
	{ "Souffleur", "Répliques soufflées", "i_bubble", ST_PROMPTS, { 20, 150, 700 } }, { "Illusionniste", "Diversions", "i_bat", ST_DIVERSIONS, { 5, 40, 200 } }, { "Critique d'art", "Avis à cinq étoiles", "i_star", ST_FIVES, { 25, 250, 1500 } }, { "Conteur", "Enchaînements découverts", "i_chain", ST_CHAINS, { 5, 15, 30 } }, { "Trésorier", "Argent gagné", "i_coin", ST_EARNED, { 10000, 250000, 3000000 } },
	{ "Au bout du souffle", "Finals joués", "i_final", ST_FINALS, { 40, 400, 2000 } }, { "Tavernier", "Chopes servies", "i_beer", ST_BEERS, { 60, 800, 4000 } }, { "Colporteur", "Souvenirs vendus", "i_bag", ST_SOUVENIRS, { 50, 700, 3500 } }, { "Directeur de troupe", "Embauches", "i_mask", ST_HIRED, { 3, 9, 16 } }, { "Bâtisseur", "Salles installées", "i_build", ST_BUILT, { 6, 14, 26 } },
	{ "Rénovateur", "Améliorations", "i_up", ST_UPGRADES, { 4, 16, 36 } }, { "Maître de cérémonie", "Événements lancés", "i_event", ST_EVENTS, { 3, 15, 50 } }, { "Bon perdant", "Semaines gagnées", "i_trophy", ST_WEEKS, { 1, 5, 15 } }, { "Tas d'os", "Chutes de squelettes", "i_skull", ST_FALLS, { 200, 2500, 12000 } }, { "Balayeur", "Pièces tombées ramassées", "i_broom", ST_COINS, { 60, 600, 3000 } },
};

const EventDef EVENTS[NEVENTS] = {
	{ "", "", "", 0, 0, 0, 0, false },
	{ "Nuit de l'horreur", "Combats et pièges font deux fois plus d'effet. Les familles restent chez elles.", "i_skull", 7, 1, 30, 75, true },
	{ "Enterrement de vie de barbare", "Des barbares, de la bière, et le décor qui trinque.", "i_beer", 9, 2, 25, 70, true },
	{ "Tournoi", "Des chevaliers et des vétérans : ils ne regardent que les combats et le final.", "i_fight", 12, 2, 35, 80, true },
	{ "Journée des familles", "Des familles, rien que des familles. Doux, les pièges.", "i_gift", 8, 2, 25, 80, true },
	{ "Chasse au trésor", "Les salles aux trésors font le double d'effet. Les voleurs font la queue.", "i_loot", 14, 3, 40, 75, true },
	{ "Grande première", "Toute la presse, tous les bardes. Chaque avis compte triple.", "i_mask", 18, 3, 60, 80, true },
	{ "L'inspecteur est là", "Dame Pince, avec une fausse moustache. Si elle est ravie, la Guilde paie.", "inspector", 6, 2, 0, 90, false },
	{ "Un vrai monstre !", "Il s'est perdu. Les héros le trouvent « très réaliste ». Attirez-le dehors, ou laissez-le jouer.", "truemonster", 8, 2, 0, 60, false },
	{ "La grève des os", "Ils ne se relèvent plus seuls. Une prime, ou vos deux mains.", "sk_minion", 10, 2, 0, 60, false },
	{ "L'élu de la prophétie", "Il doit triompher du dernier adversaire. Que le final soit prêt !", "i_crown", 7, 2, 0, 90, false },
	{ "Panne de magie", "Les illusions s'éteignent : on voit le carton. Rallumez les trois cristaux !", "i_crystal", 9, 2, 0, 60, false },
	{ "Un car de touristes", "Cinq groupes d'un coup. Ils ont des appareils à dessin.", "i_photo", 6, 1, 0, 45, false },
	{ "Il pleut des cordes", "Tout le monde s'abrite dans la taverne, et finit par entrer.", "i_beer", 5, 1, 0, 70, false },
	{ "Le chroniqueur", "Il note tout dans la Gazette. Son avis compte dix fois.", "i_book", 11, 2, 0, 90, false },
};

const CityDef CITIES[NCITIES] = {
	{ "La cave d'Aldric", "Là où tout commence. Humide, mais on s'attache.", "skull", 0, 1, 1, 1 }, { "La pyramide", "Du sable, du soleil, des touristes par charrettes. Creuser coûte plus cher.", "goldheap", 1, 1.1f, 1.15f, 1.25f }, { "Le château hanté", "Des fantômes compris dans le bail. Les héros paient le frisson.", "crypt", 2, 1.3f, .92f, 1.1f }, { "La grotte de glace", "Peu de monde, mais il vient de loin et il a froid : la taverne ne désemplit pas.", "cave", 3, 1.2f, .95f, 1 },
};
const StoneDef STONES[NSTONES] = { { "Pierre brune", 0, 1 }, { "Grès doré", 800, 4 }, { "Améthyste", 2500, 9 }, { "Glace", 6000, 15 }, { "Granit", 400, 3 } };

const ReviewDef REVIEWS[NWHY] = {
	{ { "J'ai cru mourir. J'ai adoré. Je reviens samedi avec ma mère.", "Du début à la fin, le souffle coupé. J'ai perdu une botte, ça valait le coup.", "On a VAINCU. Ma vie a un sens, maintenant.", "Je n'ai qu'une chose à dire : encore." } },
	{ { "Quel final ! J'en tremble en écrivant. « %s », je vous aime.", "On m'avait parlé de « %s ». On ne m'avait pas assez prévenu.", "J'ai crié mon propre nom en gagnant. Merci à « %s ».", "Le final m'a fait oublier mon divorce." } },
	{ { "L'enchaînement au milieu… Celui qui a pensé à ça est un génie, ou un monstre.", "On croit que c'est fini, et non ! Très bien raconté.", "Tout se suit, tout monte. On se serait cru dans une chanson.", "Je ne sais pas qui range les salles dans cet ordre, mais qu'on l'augmente." } },
	{ { "Mention spéciale à « %s ». Le reste est bien aussi.", "Je ne parlerai que de « %s ». J'en parle déjà trop, dit ma femme.", "« %s », c'est exactement l'idée que je me fais du danger.", "Venez pour « %s », restez pour la bière." } },
	{ { "Correct. On a gagné, on est rentrés, il restait du ragoût.", "Une bonne petite aventure pour un mardi.", "Rien à redire. J'ai quand même cherché.", "Pas mal. Mon beau-frère a fait mieux, mais il ment." } },
	{ { "J'ai bâillé dans mon casque. Ça résonne.", "Trop facile. J'ai gagné en me grattant le nez.", "Je cherchais un défi, j'ai trouvé une promenade.", "On nous avait promis l'effroi. Il y avait un courant d'air." } },
	{ { "Encore la même chose, puis la même chose. Où est la surprise ?", "Trois fois le même genre de salle. J'ai fini par saluer.", "Variez un peu ! Même les rats avaient l'air las.", "J'avais deviné la salle suivante. Et celle d'après." } },
	{ { "Beaucoup trop dur. J'ai vu ma grand-mère, au bout d'un tunnel.", "« %s » m'a assommé. Je ne sens plus mon coude.", "On m'avait dit « pour débutants ».", "Ma fille veut revenir. Moi, je veux un médecin." } },
	{ { "Un squelette était déjà par terre quand on est arrivés. On l'a enjambé.", "« %s » n'était pas prête. Un coffre vide, c'est triste.", "Ça sentait la répétition générale.", "Un piège s'est excusé. Il n'était pas armé." } },
	{ { "J'ai vu quelqu'un remonter un monstre. Je n'en ai pas dormi.", "Pourquoi le gobelin portait-il un casque de chantier ?", "Le squelette buvait un café. Je sais ce que j'ai vu.", "Correct, mais il y avait une étiquette de prix sur le mur." } },
	{ { "Plus long d'attendre que de vaincre.", "J'ai fait la queue. J'ai fait la queue. J'ai vaincu. J'ai refait la queue.", "Prévoyez un livre.", "Mon épée a rouillé dans la file." } },
	{ { "Bien, mais à ce prix-là, je voulais garder la princesse.", "Cher. Très cher. Même le voleur a dit « quand même ».", "Pour ce prix, j'attendais un vrai dragon.", "J'ai dû vendre mon cheval. Il était d'accord." } },
	{ { "Et puis plus rien. Une porte, et dehors. Où est le grand méchant ?", "Ça s'arrête d'un coup. Il manque un final.", "Je cherche encore la dernière salle.", "Belle montée. Vers rien." } },
	{ { "C'est du CARTON. TOUT est en carton. Remboursez !", "Les monstres ont des contrats de travail !", "J'ai vu la fermeture éclair. J'ai vu la fermeture éclair !", "Ils jouent la comédie ! Tous ! Même les rats !" } },
	{ { "Trop d'attente. On est allés chez Oubliettes.", "Personne ne nous a ouvert. On a combattu un buisson.", "Je suis parti. La file, elle, y est encore.", "On a attendu si longtemps que mon apprenti est devenu maître." } },
};

}
