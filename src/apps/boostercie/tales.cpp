// tales.cpp -- Booster & Cie : les extensions, la vie des cartes, les quêtes (defs.h).
#include "defs.h"

namespace kv {

// nom, image, couleurs, six créatures (modèles c<thème><n>), quatre titres d'extension
const ThemeDef THEMES[NTHEMES] = {
	{ "Dragons", "c00", 0xe0503c, 0x7c1f2c, { "Le Dragon", "La Vouivre", "Le Dragonnet", "L'Hydre", "La Salamandre", "Le Vieux Ver" }, { "Souffle de Braise", "Le Nid interdit", "Écailles et Légendes", "Le Réveil des dragons" } },
	{ "Pirates", "c10", 0x2fa8a0, 0x1a4f66, { "Le Capitaine", "Le Kraken", "Le Perroquet", "La Moussaillonne", "Le Crabe armé", "Le Requin" }, { "Cap sur le trésor", "La Marée noire", "Sabres et Biscuits", "L'Île qui n'existe pas" } },
	{ "Robots", "c20", 0x6f8fc8, 0x33456e, { "Le Robot", "La Machine", "L'Automate", "Le Drone", "La Sentinelle", "Le Grille-pain" }, { "Boulons et Merveilles", "Le Jour des machines", "Tension maximale", "Rouille éternelle" } },
	{ "Cuisine", "c30", 0xff9a3c, 0xb04a1c, { "Le Burger", "La Tarte", "Le Sushi", "Le Piment", "La Soupe", "Le Fromage" }, { "À table !", "La Recette interdite", "Le Grand Banquet", "Pain, beurre et trahison" } },
	{ "Magie", "c40", 0x9a5ff0, 0x46258c, { "Le Sorcier", "La Sorcière", "Le Chat noir", "Le Grimoire", "La Chouette", "Le Balai" }, { "Le Treizième Sort", "L'École de minuit", "Formules et Bobards", "La Tour sans porte" } },
	{ "Forêt", "c50", 0x58b85a, 0x1f5a3c, { "Le Renard", "L'Ours", "Le Champignon", "La Souche", "Le Hérisson", "La Fée" }, { "Les Bois qui murmurent", "Racines", "Le Peuple des feuilles", "La Clairière perdue" } },
	{ "Espace", "c60", 0x3f58d8, 0x161c4a, { "L'Astronaute", "Le Martien", "La Comète", "Le Satellite", "La Planète", "Le Trou noir" }, { "Orbite", "Le Neuvième Monde", "Silence radio", "Poussière d'étoiles" } },
	{ "Fantômes", "c70", 0xb4c4e8, 0x4a4a78, { "Le Fantôme", "La Citrouille", "Le Squelette", "La Chauve-souris", "Le Vampire", "La Bougie" }, { "La Maison du fond", "Bouh !", "Minuit moins une", "Le Manoir sans clé" } },
	{ "Dinosaures", "c80", 0x8cc84a, 0x3c6428, { "Le Tyranno", "Le Diplo", "L'Œuf", "Le Volcan", "La Raptore", "Le Fossile" }, { "Avant la comète", "Grandes Dents", "Le Dernier Œuf", "Jurassique et Cie" } },
	{ "Océan", "c90", 0x38b0f0, 0x14508c, { "La Baleine", "La Pieuvre", "La Sirène", "Le Poisson-lune", "La Méduse", "La Tortue" }, { "Les Abysses", "Marée haute", "Le Chant des profondeurs", "Sel et Écume" } },
};
const char *const SUFFIX[NSUFFIX] = { "%s de Minuit", "%s des Brumes", "%s du Dimanche", "%s de l'Aurore", "%s du Troisième Étage", "%s sans Nom", "%s d'Argent", "%s des Tempêtes", "%s à Rayures", "%s du Bout du Monde", "%s de Cristal", "%s en Colère", "%s des Mille Nuits", "%s à Lunettes", "%s de la Dernière Chance", "%s sous la Pluie", "%s du Roi", "%s de Papier" };
const IntentDef INTENTS[NINTENTS] = {
	{ "Grand public", "Des règles simples, des sourires, des kits de départ.", "i_people", { .55f, .30f, .15f } }, { "Compétition", "De l'équilibre avant tout. Les tournois se rempliront.", "trophy", { .35f, .10f, .55f } }, { "Collection", "Des dessins à encadrer et des cartes à chercher.", "i_star", { .20f, .62f, .18f } },
};
const TouchDef TOUCHES[NTOUCHES] = {
	{ "Cartes dorées", "Ça brille, ça coûte, ça se cherche.", "goldpack", { 0, -1, 2 }, 0, .10f, 0, .10f, .25f }, { "Humour", "Une blague par carte. Certaines sont bonnes.", "i_happy", { 2, 0, 0 }, .12f, 0, 0, .04f, 0 },
	{ "Grande saga", "À suivre au prochain épisode.", "library", { 1, 0, 1 }, .05f, .03f, 0, .14f, .10f }, { "Artiste invité", "Un grand nom, un petit retard.", "artist", { 0, 0, 2 }, 0, .15f, 0, .06f, .20f },
	{ "Règles malines", "Trois mots de règle, trois ans de discussions.", "i_bulb", { -1, 2, 0 }, .06f, 0, .12f, 0, .05f }, { "Cartes secrètes", "Il y en aurait une que personne n'a vue.", "i_lock", { 1, 1, 2 }, .04f, .02f, -.05f, .16f, .10f },
};
const PaperDef PAPERS[NPAPERS] = { { "Papier simple", "Il se corne, mais on l'aime.", .55f, 1, 0, 1 }, { "Papier nacré", "Doux au toucher. On le vend un tiers plus cher.", .95f, 1.35f, .05f, 7 }, { "Papier de luxe", "Épais comme une promesse. Presque deux fois le prix.", 1.6f, 1.85f, .10f, 15 } };
const uint8_t MATCH[NTHEMES][NINTENTS] = {	// public, compétition, collection
	{ 2, 1, 3 }, { 3, 1, 1 }, { 1, 3, 1 }, { 3, 0, 2 }, { 1, 3, 2 }, { 2, 1, 2 }, { 0, 2, 3 }, { 2, 2, 1 }, { 3, 2, 0 }, { 1, 0, 3 },
};

// %1 : qui ; %2 : la carte
const FindDef FINDS[] = {
	{ "%s a créé « %s ». L'équipe l'adore. Les testeurs, moins.", T_CONCEPT, .10f, 0, -.08f, .05f, .4f },
	{ "%s a dessiné « %s » en une nuit. Personne n'ose demander combien de cafés.", T_ARTIST, 0, .13f, 0, .04f, .1f },
	{ "« %2$s » a fait rire tout l'atelier. Même %1$s, qui l'avait inventée.", T_CONCEPT, .11f, 0, 0, .02f, -.1f },
	{ "%s a épinglé « %s » au mur. On passe devant en ralentissant.", T_ARTIST, 0, .10f, 0, .06f, 0 },
	{ "Trois tests, trois victoires : « %2$s » est trop forte. %1$s hésite à la retoucher.", T_CONCEPT, .05f, 0, -.12f, .10f, .8f },
	{ "%s a trouvé l'accord parfait entre « %s » et tout le reste.", T_CONCEPT, .04f, 0, .12f, 0, .1f },
	{ "%s a renversé son thé sur « %s ». C'est mieux qu'avant.", T_ARTIST, .02f, .11f, 0, .03f, 0 },
	{ "Au déjeuner, tout le monde a parlé de « %2$s ». %1$s a rougi.", T_CONCEPT, .07f, 0, .02f, .06f, .2f },
	{ "%s a réécrit « %s » onze fois. La onzième tient en quatre mots.", T_CONCEPT, .06f, 0, .08f, 0, 0 },
	{ "Le livreur a vu « %2$s » et il est resté une heure. %1$s lui en a offert une.", T_ARTIST, .03f, .06f, 0, .10f, 0 },
	{ "%s jure que « %s » lui est apparue en rêve. Le comptable note « rêve » dans le budget.", T_CONCEPT, .06f, .02f, -.02f, .05f, .3f },
	{ "« %2$s » a un regard. %1$s a tourné la feuille contre le mur pour finir sa journée.", T_ARTIST, 0, .12f, 0, .05f, 0 },
	{ "Personne ne comprend « %2$s ». %1$s dit que c'est exprès.", T_CONCEPT, -.03f, 0, -.04f, .12f, -.3f },
	{ "%s a prévu « %s » pour les débutants. Les autres veulent la jouer aussi.", T_CONCEPT, .09f, 0, .04f, 0, 0 },
};
const int NFINDS = (int) (sizeof FINDS / sizeof *FINDS);

const Dilemma DILEMMAS[] = {
	{ "coder", "Deux cartes ensemble gagnent en un tour. On les sépare ?", { { "Les séparer", "Tout le monde respire.", .15f, -.02f, 0, .12f, 0, 0 }, { "Les laisser", "Quelqu'un s'en rendra compte. Un jour.", 0, .06f, 0, -.12f, .10f, 0 } } },
	{ "artist", "Je peux refaire tous les fonds. TOUS. Il me faut deux nuits et des biscuits.", { { "Des biscuits !", "Les fonds ont des fonds.", .20f, 0, .13f, 0, 0, 6 }, { "Ils sont très bien", "Les biscuits aussi.", 0, 0, 0, 0, 0, 0 } } },
	{ "coder", "Le stagiaire a eu une idée cette nuit. Elle est… spéciale.", { { "Écouter le stagiaire", "Contre toute attente…", 0, .10f, 0, -.05f, .06f, 0 }, { "Garder le plan", "Le stagiaire boude.", 0, 0, 0, .04f, 0, 0 } } },
	{ "ines", "Je peux filmer l'atelier ? Mes abonnés vont adorer.", { { "Laisser filmer", "Tout le monde en parle déjà.", .05f, 0, 0, 0, .16f, 0 }, { "Garder le secret", "On travaille au calme.", -.08f, .03f, .02f, .02f, 0, 0 } } },
	{ "coder", "Les règles tiennent sur quatre pages. On coupe ?", { { "Une page, pas plus", "On a jeté trois pages. Personne ne les a réclamées.", .10f, .10f, 0, .03f, 0, 0 }, { "Tout est important", "Page deux, alinéa trois…", 0, -.03f, 0, .07f, 0, 0 } } },
	{ "worker", "J'ai de l'encre dorée au fond de la réserve. Elle date un peu.", { { "Tout dorer", "Ça brille. Ça colle un peu.", 0, 0, .11f, 0, .06f, 10 }, { "La garder", "Pour une grande occasion.", 0, 0, 0, 0, 0, 0 } } },
	{ "girl_a", "Moi, je mettrais un chat.", { { "Mettre un chat", "Il y a un chat. Il est parfait.", .05f, .10f, .03f, 0, .04f, 0 }, { "Pas de chat", "Léa s'en souviendra.", 0, 0, 0, .02f, 0, 0 } } },
	{ "coder", "On a perdu un classeur. Deux jours de notes.", { { "Tout refaire, en mieux", "Finalement, c'est mieux.", .25f, .08f, 0, .08f, 0, 0 }, { "Improviser", "Ça tient. À peu près.", 0, .02f, 0, -.08f, 0, 0 } } },
	{ "victor", "Joli projet. Je vous le rachète avant qu'il ne vous ruine ?", { { "Refuser poliment", "L'équipe est remontée à bloc.", -.05f, .06f, 0, .02f, .02f, 0 }, { "Lui montrer la porte", "On en parle dans tout le quartier.", 0, 0, 0, 0, .12f, 0 } } },
	{ "artist", "La plus belle carte ne sert à rien en jeu. C'est grave ?", { { "La rendre utile", "Belle et utile. Rare.", .10f, .06f, 0, .04f, 0, 0 }, { "Elle est belle, ça suffit", "On l'encadrera.", 0, 0, .07f, 0, .05f, 0 } } },
	{ "coder", "Les testeurs veulent une revanche. Et une autre. Ils sont là depuis hier.", { { "Commander des pizzas", "Quarante parties de plus.", .10f, .02f, 0, .11f, 0, 8 }, { "Les renvoyer chez eux", "Ils ont emporté les brouillons.", 0, 0, 0, 0, .06f, 0 } } },
	{ "worker", "On pourrait faire des cartes rondes ?", { { "Allez, des rondes", "La découpe pleure. Les clients, non.", .15f, .08f, .05f, -.03f, .08f, 12 }, { "Elles roulent", "Très juste.", 0, 0, 0, .02f, 0, 0 } } },
	{ "host", "Les clients demandent tous la même chose : c'est pour quand ?", { { "« Bientôt »", "Un mot, mille rumeurs.", 0, 0, 0, 0, .13f, 0 }, { "Donner une date", "Et on la tiendra.", -.10f, -.03f, 0, -.02f, .09f, 0 } } },
	{ "coder", "Une carte dit « piochez jusqu'à demain ». Quelqu'un l'a fait.", { { "La corriger", "« Piochez deux cartes. » Dommage.", .05f, 0, 0, .10f, 0, 0 }, { "C'est l'esprit du jeu", "Il pioche encore.", 0, .09f, 0, -.07f, .06f, 0 } } },
	{ "rosa", "Je signe un dessin pour vous, si vous me laissez choisir le monstre.", { { "Carte blanche", "C'est un canard. Il est superbe.", .10f, .02f, .14f, 0, .05f, 14 }, { "Pas cette fois", "Rosa a dessiné le canard quand même. Chez elle.", 0, 0, 0, 0, 0, 0 } } },
	{ "referee", "J'ai relu les règles. J'ai 212 questions.", { { "Répondre aux 212", "Il en a trouvé trois de plus.", .20f, 0, 0, .16f, 0, 0 }, { "Répondre aux dix premières", "Les plus polies.", .05f, 0, 0, .06f, 0, 0 } } },
};
const int NDILEMMAS = (int) (sizeof DILEMMAS / sizeof *DILEMMAS);

const char *const CARDSTATES[NCARDSTATES] = { "Nouvelle", "Jouée", "Dominante", "Culte", "On s'en lasse", "Boudée", "Interdite", "Légendaire", "Ratée hors de prix" };

// quand, qui, étoile, texte (%s : la carte), deux réponses : confiance, renommée, engouement, argent (% d'une journée), état, idées
const Story STORIES[] = {
	{ N_STRONG, W_TOM, 1, "« %s » est dans tous les paquets. Les tournois se ressemblent.", { { "L'interdire en tournoi", "Les compétiteurs soufflent. Les autres soupirent.", .03f, -.30f, -.05f, 0, C_BANNED, 0 }, { "Laisser faire", "Quelqu'un finira bien par trouver la parade.", -.04f, .25f, .08f, 0, C_DOMIN, 0 } } },
	{ N_STRONG, W_INES, 1, "J'ai fait une vidéo : « Comment gagner avec %s sans réfléchir ». Elle marche trop bien.", { { "Publier une parade", "Une petite carte offerte, et le jeu repart.", .05f, -.05f, .05f, -8, C_PLAYED, 0 }, { "Partager la vidéo", "Les ventes montent. Les profs de maths aussi.", -.03f, .20f, .20f, 0, C_DOMIN, 0 } } },
	{ N_STRONG, W_NADIA, 2, "On a trouvé un combo infini avec « %s ». Un joueur y est depuis mardi.", { { "Corriger la règle", "Il a fini. Il est reposé.", .04f, -.10f, 0, -5, C_PLAYED, 1 }, { "En faire un record", "Il est dans le journal. Il pioche.", -.02f, .30f, .12f, 0, C_DOMIN, 0 } } },
	{ N_STRONG, W_LEA, 1, "Tout le monde joue « %s » à l'école. La maîtresse aussi.", { { "Un tournoi d'école", "La maîtresse a gagné.", .05f, .10f, .08f, -6, C_DOMIN, 0 }, { "Conseiller autre chose", "Ils ont essayé. Un peu.", .02f, -.08f, 0, 0, C_PLAYED, 0 } } },
	{ N_LOVED, W_MARCEL, 1, "On m'a proposé une voiture contre « %s ». J'ai gardé la carte. Et le vélo.", { { "Ne rien réimprimer", "Elle devient introuvable. Marcel dort mal.", 0, .35f, .05f, 0, C_CULT, 0 }, { "La rééditer", "Tout le monde en veut une. Tout le monde l'aura.", .06f, -.10f, .15f, 6, C_PLAYED, 0 } } },
	{ N_LOVED, W_ROSA, 1, "Un petit garçon m'a demandé de signer « %s » sur son plâtre.", { { "L'inviter à l'atelier", "Il a dessiné un monstre. On le garde.", .05f, .15f, 0, -2, C_CULT, 3 }, { "Lui envoyer une affiche", "Encadrée au-dessus de son lit.", .03f, .08f, 0, 0, C_CULT, 0 } } },
	{ N_LOVED, W_SAM, 1, "Quelqu'un a tatoué « %s » sur son bras. Avec la faute d'orthographe.", { { "Corriger la carte", "Le tatouage, lui, reste.", .02f, .05f, 0, 0, C_CULT, 0 }, { "Garder la faute", "C'est lui qui a raison, maintenant.", .04f, .20f, .05f, 0, C_CULT, 0 } } },
	{ N_LOVED, W_INES, 2, "On réclame « %s » en peluche. J'ai compté : quatre mille messages.", { { "Une peluche géante", "Elle ne passe pas la porte. On l'aime.", .04f, .20f, .10f, 10, C_CULT, 0 }, { "Pas de peluche", "Quatre mille soupirs.", -.02f, .05f, 0, 0, -1, 0 } } },
	{ N_LOVED, W_NADIA, 1, "Des fans ont écrit une chanson sur « %s ». Elle a dix-sept couplets.", { { "La passer au magasin", "On siffle le refrain. Même Victor.", .04f, .18f, .05f, 0, C_CULT, 0 }, { "Seulement le refrain", "Un compromis raisonnable.", .02f, .08f, 0, 0, -1, 0 } } },
	{ N_FLOP, W_SAM, 1, "« %s » sert de sous-verre à la buvette. Je l'ai vu.", { { "L'offrir en marque-page", "Une seconde vie, plus littéraire.", .03f, .05f, 0, -2, C_FLOP, 0 }, { "En rire avec eux", "« La carte la plus nulle du monde. » On se l'arrache.", .02f, .40f, .05f, 0, C_CULT, 0 } } },
	{ N_FLOP, W_TOM, 1, "Personne n'a joué « %s » en tournoi. Personne. J'ai vérifié deux fois.", { { "Une récompense à qui gagne avec", "Quelqu'un a essayé. Quel panache.", .03f, .25f, .05f, -5, C_PLAYED, 0 }, { "Elle a sa chance ailleurs", "Dans un tiroir, par exemple.", 0, -.10f, 0, 0, C_FLOP, 1 } } },
	{ N_FLOP, W_LEA, 1, "J'ai échangé « %s » contre une gomme. J'ai gagné au change.", { { "Lui en offrir une autre", "Elle a deux gommes.", .03f, 0, 0, 0, C_FLOP, 0 }, { "Noter l'idée de la gomme", "Une carte Gomme. Pourquoi pas.", 0, 0, 0, 0, C_FLOP, 3 } } },
	{ N_FLOP, W_NADIA, 1, "« %s » était mon idée. On peut en parler ?", { { "On en parle", "Une heure, deux thés, trois idées.", 0, 0, 0, 0, -1, 4 }, { "Tout le monde se trompe", "Même la carte 12. Surtout la carte 12.", .02f, .05f, 0, 0, -1, 1 } } },
	{ N_OLD, W_MARCEL, 2, "« %s » s'est vendue une fortune aux enchères. J'en avais trois. J'en AVAIS.", { { "La mettre en vitrine", "On vient la voir de loin.", .06f, .30f, .06f, 0, C_LEGEND, 0 }, { "Vendre les vôtres", "Un beau chèque, un petit pincement.", 0, .10f, 0, 60, C_LEGEND, 0 } } },
	{ N_OLD, W_INES, 1, "Vous vous souvenez de « %s » ? Moi non. Mais internet, oui.", { { "Une édition anniversaire", "Les anciens ont la larme à l'œil.", .05f, .20f, .10f, 15, C_LEGEND, 0 }, { "Laisser dormir", "Les souvenirs, c'est bien aussi.", 0, .05f, 0, 0, -1, 0 } } },
	{ N_OLD, W_BRUNO, 1, "J'ai retrouvé un carton de « %s » derrière la presse. On en fait quoi ?", { { "Un grand cadeau surprise", "Une carte offerte à chaque client.", .08f, .15f, 0, 0, -1, 0 }, { "Les vendre au poids", "Au poids de l'or, presque.", -.02f, 0, 0, 25, -1, 0 } } },
	{ N_SHORT, W_SAM, 1, "Le présentoir est vide. Ils me regardent. Ils ne clignent pas des yeux.", { { "Promettre un retirage", "Ils clignent des yeux.", .03f, 0, .12f, 0, -1, 0 }, { "« Édition épuisée »", "Les collectionneurs jubilent. Les autres, moins.", -.05f, .30f, -.10f, 0, C_CULT, 0 } } },
	{ N_SHORT, W_MARCEL, 2, "Un monsieur revend nos boosters devant la porte. Trois fois le prix.", { { "En offrir aux enfants", "Le monsieur plie sa table.", .08f, 0, .04f, -6, -1, 0 }, { "Lui acheter la table", "Il est parti. La table est très bien.", .03f, .05f, 0, -4, -1, 1 } } },
	{ N_UNSOLD, W_BRUNO, 1, "On a des cartons jusqu'au plafond. J'ai fait un fauteuil avec.", { { "Tout solder", "Ça part. Le fauteuil aussi.", .02f, -.15f, .20f, 0, -1, 0 }, { "Attendre", "C'est un bon fauteuil.", 0, .05f, 0, 0, -1, 0 } } },
	{ N_UNSOLD, W_VICTOR, 2, "Des invendus ? Quel dommage. Je vous les prends pour caler mes meubles.", { { "Lui en vendre un carton", "Cartamax ne penche plus.", -.02f, 0, 0, 12, -1, 0 }, { "Les offrir à l'hôpital", "Trois étages jouent maintenant.", .10f, .10f, .05f, 0, -1, 0 } } },
	{ N_NEW, W_LEA, 1, "J'ai ouvert dix boosters et j'ai eu dix fois « %s ». Je l'aime bien, maintenant.", { { "Lui en échanger neuf", "Elle garde la dixième.", .04f, .10f, 0, 0, -1, 0 }, { "« Une collection rare »", "Dix fois la même. C'est vrai que c'est rare.", .01f, .12f, 0, 0, -1, 0 } } },
	{ N_NEW, W_VICTOR, 1, "Étonnant. Cartamax sort demain une carte qui ressemble à « %s ». En plus gris.", { { "En rire publiquement", "« L'original est plus coloré. »", .03f, .15f, .08f, 0, -1, 0 }, { "Écrire à l'avocat", "Trois pages, un timbre, un certain plaisir.", 0, 0, 0, 10, -1, 0 } } },
	{ N_NEW, W_ROSA, 1, "Des gens reconnaissent leur voisin sur « %s ». Leur voisin aussi.", { { "Inviter le voisin", "Il signe des cartes. Il a acheté un chapeau.", .04f, .18f, .06f, -2, -1, 0 }, { "Toute ressemblance…", "Il a l'air déçu.", 0, .04f, 0, 0, -1, 0 } } },
	{ N_NEW, W_TOM, 1, "Deux joueurs se disputent sur une virgule de « %s ». Depuis le déjeuner.", { { "Ajouter la virgule", "La paix. Provisoirement.", .02f, 0, 0, 0, -1, 1 }, { "Tirer à pile ou face", "La pièce est tombée sur la tranche.", .01f, .10f, 0, 0, -1, 0 } } },
	{ N_BANNED, W_LEA, 1, "Ma carte préférée, c'était « %s ». C'EST encore ma carte préférée.", { { "L'autoriser à nouveau", "Léa a crié. De joie, cette fois.", .03f, .20f, .05f, 0, C_PLAYED, 0 }, { "Autorisée à la maison", "Elle a fait une affiche : « Ici, on joue ce qu'on veut. »", .02f, .12f, 0, 0, -1, 0 } } },
	{ N_BANNED, W_SAM, 2, "Un tournoi clandestin joue « %s » dans un garage. Il est complet.", { { "Y aller, pour voir", "Bonne ambiance. Mauvais café.", .03f, .30f, .05f, 0, C_CULT, 2 }, { "Fermer les yeux", "Un garage. Ça vous rappelle quelque chose.", 0, .15f, 0, 0, C_CULT, 0 } } },
	{ N_CULT, W_INES, 2, "Un musée veut exposer « %s ». Entre une amphore et un tableau.", { { "La prêter", "Un gardien, une corde, une carte à deux sous.", .08f, .30f, .06f, 0, C_LEGEND, 0 }, { "La vendre au musée", "Une étiquette : « don à titre onéreux ».", .02f, .15f, 0, 40, C_LEGEND, 0 } } },
	{ N_CULT, W_VICTOR, 3, "Cartamax achète « %s ». Le nom, l'image, le chat. Votre prix ?", { { "Elle n'est pas à vendre", "Victor a gardé la carte de visite. Il l'a mangée.", .08f, .25f, .06f, 0, C_LEGEND, 0 }, { "Lui vendre une copie", "Signée. Par Bruno.", .02f, .05f, 0, 50, -1, 0 } } },
	{ N_CULT, W_SAM, 1, "Une cliente appelle sa fille comme la carte. « %s ». En entier.", { { "Offrir le berceau", "En carton. Très solide.", .06f, .15f, 0, -3, -1, 0 }, { "Suggérer un diminutif", "Ouf.", .03f, .05f, 0, 0, -1, 0 } } },
	{ N_MISPRINT, W_BRUNO, 1, "Un drame. Le texte de « %s » est imprimé à l'envers. Sur tout un carton.", { { "Vendre quand même", "On la lit en faisant le poirier.", -.02f, .30f, .06f, 0, C_MISPRINT, 0 }, { "Tout remplacer", "Des excuses, un sachet neuf. On apprécie.", .06f, 0, 0, -8, -1, 0 } } },
	{ N_MISPRINT, W_BRUNO, 1, "Alors. « %s » a la photo du chat de Nadia à la place du dessin. Je peux expliquer.", { { "Le chat reste", "Personne n'a jamais vu une carte pareille.", -.01f, .35f, .10f, 0, C_MISPRINT, 0 }, { "Rappeler les cartes", "Trois personnes refusent de rendre le chat.", .05f, .05f, 0, -8, -1, 0 } } },
	{ N_MISPRINT, W_SAM, 1, "« %s » est sortie toute rose. Toute. Un monsieur en a pris douze sans un mot.", { { "En mettre une en vitrine", "Le monsieur revient. Avec des amis.", 0, .35f, .06f, 0, C_MISPRINT, 0 }, { "Réimprimer proprement", "Dommage. Le rose lui allait bien.", .04f, 0, 0, -6, -1, 0 } } },
	{ N_MISPRINT, W_MARCEL, 2, "Il n'y a RIEN au dos de « %s ». Rien ! Je vous en donne ce que vous voulez.", { { "Les vendre une par une", "Marcel a vendu le vélo.", 0, .40f, .05f, 15, C_MISPRINT, 0 }, { "Lui en offrir une", "Il l'a déjà plastifiée deux fois.", .05f, .20f, 0, 0, C_MISPRINT, 0 } } },
	{ N_ANY, W_SAM, 1, "On m'a rendu un booster vide. Avec un mot : « Bien joué. »", { { "En rendre deux pleins", "Le client revient avec sa famille.", .05f, 0, 0, -1, -1, 0 }, { "Encadrer le mot", "Il est très beau, à côté de la caisse.", 0, 0, 0, 0, -1, 2 } } },
	{ N_ANY, W_BRUNO, 1, "La presse fait un bruit de chat. C'est peut-être un chat.", { { "Vérifier", "C'était un chat. Il s'appelle Offset.", .04f, 0, 0, 0, -1, 1 }, { "Imprimer autour", "Le chat dort. La presse aussi, un peu.", 0, 0, 0, 0, -1, 0 } } },
	{ N_ANY, W_LEA, 1, "J'ai inventé une extension. Il y a un dragon, mais gentil. Je vous la laisse ?", { { "L'accrocher au mur", "Au milieu des vraies. Elle tient très bien la place.", .04f, 0, 0, 0, -1, 4 }, { "Jouer avec", "Elle a gagné. C'est elle qui a fait les règles.", .03f, 0, 0, 0, -1, 2 } } },
	{ N_ANY, W_VICTOR, 2, "Je passais par là. Avec un photographe. Et un mètre.", { { "Offrir la visite", "Il a pris des notes sur la cloche.", .02f, 0, .04f, 0, -1, 0 }, { "Offrir un booster", "Il l'a ouvert dans sa voiture. On l'a vu sourire.", .05f, 0, 0, 0, -1, 1 } } },
	{ N_ANY, W_MARCEL, 1, "J'ai trié ma collection par odeur. Vos cartes sentent très bon.", { { "Garder la même encre", "C'est donc ça, l'odeur du bonheur.", .03f, .05f, 0, 0, -1, 0 }, { "Lui demander un rapport", "Quatorze pages. On apprend des choses.", 0, 0, 0, 0, -1, 3 } } },
	{ N_ANY, W_TOM, 2, "Deux finalistes ont oublié leurs cartes. Ils miment la partie.", { { "Les laisser mimer", "La plus belle finale de l'année.", .05f, 0, .04f, 0, -1, 0 }, { "Leur prêter des paquets", "Le mime était mieux.", .03f, 0, 0, -1, -1, 0 } } },
};
const int NSTORIES = (int) (sizeof STORIES / sizeof *STORIES);

#define G0 { 0, nullptr, 0, nullptr }
const StarDef STARS[5] = {
	{ "Le garage", "Une presse, trois amis et une odeur d'encre.", { G0, G0, G0, G0, G0 } },
	{ "La boutique du quartier", "On ne vient plus par hasard.", { { ST_EXTS, nullptr, 2, "Sortir 2 extensions" }, { S_DAYGUESTS, nullptr, 50, "50 clients en une journée" }, { ST_BOOST, nullptr, 500, "Vendre 500 boosters" }, { S_TABLES, nullptr, 4, "Avoir 4 tables de jeu" }, { S_RATING, nullptr, 34, "Une confiance de 3,4" } } },
	{ "La maison d'édition", "Vos cartes voyagent sans vous.", { { S_BESTEXT, nullptr, 65, "Une extension notée 6,5" }, { S_DAYGUESTS, nullptr, 160, "160 clients en une journée" }, { ST_ORDERS, nullptr, 5, "Livrer 5 commandes" }, { ST_EVENTS, nullptr, 4, "Organiser 4 événements" }, { ST_BOOST, nullptr, 4000, "Vendre 4 000 boosters" } } },
	{ "Le complexe", "Ça ne s'arrête jamais. On ne voudrait pas.", { { S_BESTEXT, nullptr, 78, "Une extension notée 7,8" }, { ST_CULTS, nullptr, 2, "Deux cartes cultes" }, { S_DAYGUESTS, nullptr, 240, "240 clients en une journée" }, { ST_ORDERS, nullptr, 25, "Livrer 25 commandes" }, { S_DAYMONEY, nullptr, 20000, "20 000 de recette en une journée" } } },
	{ "La légende", "On en parlera encore dans trente ans.", { { ST_CHAMPS, nullptr, 1, "Organiser le grand championnat" }, { ST_WEEKS, nullptr, 6, "Battre Cartamax six semaines" }, { S_BESTEXT, nullptr, 90, "Une extension notée 9" }, { S_DAYGUESTS, nullptr, 310, "310 clients en une journée" }, { S_RATING, nullptr, 43, "Une confiance de 4,3" } } },
};

const PersonDef PEOPLE[NPEOPLE] = {
	{ "Nadia", "Conceptrice", "coder", 0 }, { "Léa", "Dix ans, bientôt championne", "girl_a", 0 }, { "Victor", "Patron de Cartamax", "victor", 0 }, { "Inès", "Vidéaste", "ines", 0 }, { "Sam", "Vendeur", "host", 0 },
	{ "Bruno", "Imprimeur", "worker", 0 }, { "Rosa", "Illustratrice", "rosa", 0 }, { "Marcel", "Collectionneur", "man_b", 2 }, { "Tom", "Arbitre", "referee", 0 },
};

const QuestDef QUESTS[] = {
	{ W_NADIA, 1, 1, -1, "On ouvre !", "J'ai dessiné des monstres, Bruno a réparé la vieille presse, Sam a trouvé une cloche. Il ne manque qu'un deuxième rayon et des clients !", { { ST_PLACED, nullptr, 1, "Installer un meuble au magasin" }, { ST_SALES, nullptr, 3, "Servir 3 clients" }, G0 }, 120, 10, 0, "Quelqu'un a acheté une carte. EXPRÈS." },
	{ W_SAM, 1, 1, 0, "Il reste des trous", "Quand un rayon se vide, passe la souris dessus : je le regarnis. Et vide la caisse, on dirait un mille-feuille.", { { ST_REFILL, nullptr, 3, "Regarnir 3 rayons" }, { ST_COLLECT, nullptr, 2, "Vider la caisse 2 fois" }, G0 }, 120, 10, 0, "Tu as le coup de main." },
	{ W_NADIA, 1, 1, 1, "La première vraie extension", "Donne-nous une direction : un thème, une intention, une touche. On s'occupe des cartes. Tu diras quand c'est prêt.", { { ST_EXTS, nullptr, 2, "Sortir une nouvelle extension" }, G0, G0 }, 300, 24, 3, "Elle existe. On peut la tenir dans la main." },
	{ W_BRUNO, 2, 1, 2, "Chlac, chlac", "La presse, le massicot, l'ensacheuse. Je porte les piles de l'une à l'autre. Un petit coup de main fait gagner du temps.", { { ST_PRINTED, nullptr, 150, "Mettre 150 boosters en paquet" }, { ST_REPAIR, nullptr, 1, "Débloquer une machine" }, G0 }, 220, 16, 2, "J'ai de l'encre dans les oreilles. Tout va bien." },
	{ W_LEA, 2, 1, 3, "On joue où ?", "J'ai acheté trois boosters et j'ai joué par terre. Il vous faudrait une salle. Avec des chaises.", { { S_ROOM, "3", 1, "Ouvrir la salle de jeu" }, { S_TABLES, nullptr, 2, "Installer 2 tables" }, G0 }, 320, 26, 0, "J'ai gagné ! Maman dit que c'était une réussite. Le jeu." },
	{ W_SAM, 3, 1, -1, "Un peu de chaleur", "Trois murs gris et une ampoule. Les gens chuchotent. Mets de la vie !", { { ST_DECOR, nullptr, 4, "Installer 4 décors" }, { S_BEAUTY, nullptr, 9, "Un charme de 9" }, G0 }, 260, 24, 0, "On dirait un vrai magasin. C'est un vrai magasin !" },
	{ W_TOM, 4, 1, -1, "Silence, on joue", "Un tournoi ! Des inscriptions, un tableau, un vainqueur. J'ai déjà le sifflet.", { { ST_EVENTS, nullptr, 1, "Organiser un tournoi" }, { ST_GAMES, nullptr, 40, "40 parties jouées" }, G0 }, 450, 34, 2, "J'ai sifflé trois fois. Pour rien. C'était merveilleux." },
	{ W_MARCEL, 5, 1, -1, "À la pièce", "Je ne veux pas un booster. Je veux LA carte. Celle du milieu. Vous avez une vitrine ?", { { S_HAVE, "case_a", 1, "Installer une vitrine à l'unité" }, { ST_SINGLES, nullptr, 15, "Vendre 15 cartes à l'unité" }, G0 }, 600, 40, 0, "Je la range dans le coffre. Avec les photos de mariage." },
	{ W_INES, 5, 1, -1, "Le chiffre qui fait cliquer", "Trouvez-moi une extension qui plaît. Au moins 5,5. En dessous, je fais une vidéo sur le chat.", { { S_BESTEXT, nullptr, 55, "Une extension notée 5,5" }, { ST_EXTS, nullptr, 3, "Sortir 3 extensions" }, G0 }, 700, 45, 3, "Cent mille vues. Le chat est vexé." },
	{ W_VICTOR, 6, 1, -1, "Une visite de courtoisie", "Charmant, votre petit magasin. Cartamax a QUATRE usines. Bon courage pour le classement.", { { ST_WEEKS, nullptr, 1, "Battre Cartamax une semaine" }, G0, G0 }, 900, 55, 0, "Une erreur de comptage, sans doute." },
	{ W_SAM, 6, 1, -1, "Les gens bizarres", "Il y en a un qui SECOUE les boosters. Un autre les PÈSE. Touche-les pour les raisonner, ou prends un vigile.", { { ST_CAUGHT, nullptr, 3, "Raisonner 3 peseurs ou scalpeurs" }, G0, G0 }, 700, 45, 0, "Il avait une balance de cuisine. Dans son sac. Avec une cuillère." },
	{ W_ROSA, 7, 2, -1, "Un vrai atelier", "Un bureau pour écrire, une table pour dessiner. Et une fenêtre. Non ? Bon, un mur d'idées.", { { S_HAVE, "desk_a", 1, "Installer une table à dessin" }, { S_HAVE, "ideas", 1, "Installer un mur d'idées" }, { ST_HIRED, nullptr, 3, "Embaucher 3 personnes" } }, 1200, 70, 3, "J'ai dessiné sur la table. Elle est faite pour." },
	{ W_BRUNO, 8, 2, -1, "Les autres magasins appellent", "Un certain Dé Pipé veut vos cartons. Un vrai camion va venir. Un CAMION.", { { ST_ORDERS, nullptr, 2, "Livrer 2 commandes" }, G0, G0 }, 1500, 80, 0, "J'ai fait coucou au camion. Il a klaxonné." },
	{ W_NADIA, 9, 2, -1, "On pousse les murs", "Les clients font la queue dehors, et moi je dessine sur mes genoux.", { { S_ROOM, "4", 1, "Ouvrir l'aile du magasin" }, { S_SHELVES, nullptr, 8, "Avoir 8 rayons" }, G0 }, 2200, 95, 0, "Je me suis perdue. Dans NOTRE magasin." },
	{ W_BRUNO, 10, 2, -1, "Offset", "Quatre couleurs. Quatre ! La vieille presse peut enfin dormir.", { { S_HAVE, "press_b", 1, "Installer une presse offset" }, { ST_PRINTED, nullptr, 2500, "Mettre 2 500 boosters en paquet" }, G0 }, 2600, 110, 3, "Elle ronronne. Le chat est jaloux." },
	{ W_LEA, 10, 2, -1, "Une finale, une vraie", "J'ai perdu en demi-finale. Contre un monsieur. Il avait une cravate.", { { ST_EVENTS, nullptr, 6, "Organiser 6 événements" }, { S_TABLES, nullptr, 8, "Avoir 8 tables" }, G0 }, 3000, 120, 0, "Deuxième ! Et j'ai gardé la cravate." },
	{ W_MARCEL, 11, 2, -1, "Une carte pour la vie", "Donnez-moi une carte qu'on n'oublie pas. Celle dont on parlera à table.", { { ST_CULTS, nullptr, 1, "Une carte culte" }, { ST_STORIES, nullptr, 6, "Trancher 6 histoires" }, G0 }, 3400, 130, 0, "On en a parlé à table. On a mangé froid." },
	{ W_INES, 12, 3, -1, "Montrez-moi les coulisses", "Je veux filmer l'encre, les ciseaux et les gens qui râlent.", { { S_ROOM, "6", 1, "Ouvrir le grand atelier" }, { S_BESTEXT, nullptr, 70, "Une extension notée 7" }, G0 }, 5000, 170, 4, "J'ai coupé la scène du café. Presque." },
	{ W_TOM, 13, 3, -1, "Sous les projecteurs", "Une table, trois caméras. Les joueurs ajustent leur col. Moi aussi.", { { S_HAVE, "film", 1, "Installer la table filmée" }, { ST_FINALS, nullptr, 3, "Trois finales filmées" }, G0 }, 6000, 190, 0, "On voit mon coude. Ma mère a enregistré." },
	{ W_SAM, 14, 3, -1, "Cent mains, un présentoir", "Huit cents boosters en un jour. On me dit que c'est impossible. On me le dit de moins en moins fort.", { { S_DAYBOOST, nullptr, 800, "800 boosters vendus en une journée" }, { ST_SALES, nullptr, 2500, "Servir 2 500 clients" }, G0 }, 7000, 210, 0, "Je rêve de codes-barres. Ils me parlent." },
	{ W_BRUNO, 15, 3, -1, "La halle", "Pousse le mur du fond. Il y a la place pour une rotative. Et pour moi, dansant.", { { S_ROOM, "7", 1, "Ouvrir la halle d'impression" }, { ST_ORDERS, nullptr, 12, "Livrer 12 commandes" }, G0 }, 9000, 240, 4, "J'ai dansé. Personne n'a rien vu. Le chat a tout vu." },
	{ W_ROSA, 16, 3, -1, "Des dessins qui restent", "J'aimerais qu'on arrête de tourner les pages et qu'on regarde. Une minute.", { { S_BESTEXT, nullptr, 80, "Une extension notée 8" }, { S_HAVE, "lightbox", 1, "Installer une table lumineuse" }, { S_MATCHES, nullptr, 10, "Découvrir 10 accords" } }, 11000, 270, 5, "Une dame a pleuré. De la bonne façon." },
	{ W_VICTOR, 17, 3, -1, "Une offre généreuse", "Je rachète tout. La presse, le chat, la cloche. Non ? Alors réglons cela au classement.", { { ST_WEEKS, nullptr, 3, "Battre Cartamax trois semaines" }, G0, G0 }, 14000, 300, 0, "Mon comptable a pleuré. Il ne pleure jamais." },
	{ W_MARCEL, 18, 4, -1, "Les cartes ratées", "Une carte à l'envers. Une carte rose. Une carte sans dos. Mon cœur a trois ans de moins.", { { ST_MISPRINTS, nullptr, 2, "Garder 2 erreurs d'impression" }, { ST_SINGLES, nullptr, 800, "Vendre 800 cartes à l'unité" }, G0 }, 16000, 330, 0, "Je les ai rangées à l'envers. Par respect." },
	{ W_TOM, 19, 4, -1, "Des gradins", "Des gens veulent regarder des gens jouer aux cartes. Je vis un rêve.", { { S_ROOM, "8", 1, "Ouvrir l'arène" }, { S_HAVE, "bleacher", 3, "Installer 3 gradins" }, G0 }, 22000, 380, 0, "Ils ont fait la vague. Pour une pioche." },
	{ W_LEA, 20, 4, -1, "Le grand jour", "J'ai onze ans maintenant. Je suis prête. Vous, vous êtes prêts ?", { { ST_CHAMPS, nullptr, 1, "Organiser le grand championnat" }, G0, G0 }, 28000, 430, 0, "J'ai gagné. J'AI GAGNÉ. Quelqu'un tient ma coupe ?" },
	{ W_INES, 22, 4, -1, "Rotation", "On me demande des chiffres. Énormes, si possible.", { { ST_BOOST, nullptr, 60000, "Vendre 60 000 boosters" }, { S_HAVE, "press_c", 1, "Installer une rotative" }, G0 }, 32000, 470, 5, "Ça fait une pile plus haute que la mairie. J'ai demandé à la mairie." },
	{ W_NADIA, 24, 4, -1, "Celle dont on rêvait", "Au garage, sur un carton, j'avais écrit : « un jour, une extension parfaite ». J'ai gardé le carton.", { { S_BESTEXT, nullptr, 90, "Une extension notée 9" }, { ST_CULTS, nullptr, 6, "Six cartes cultes" }, G0 }, 42000, 520, 0, "J'ai barré « un jour »." },
	{ W_VICTOR, 26, 4, -1, "La dernière manche", "Une semaine. Vous et moi. Le perdant porte la casquette de l'autre.", { { ST_WEEKS, nullptr, 7, "Battre Cartamax sept semaines" }, { S_DAYGUESTS, nullptr, 300, "300 clients en une journée" }, G0 }, 70000, 600, 0, "Elle est… seyante, votre casquette." },
	{ W_NADIA, 28, 5, -1, "La carte en or", "Une seule, tirée à la main, un dimanche. On la mettra près de la porte. Pour ceux qui sont venus le premier jour.", { { S_HAVE, "goldcard", 1, "Installer la carte en or" }, { S_RATING, nullptr, 45, "Une confiance de 4,5" }, G0 }, 100000, 700, 0, "Bon. Et la suite, on l'appelle comment ?" },
};
const int NQUESTS = (int) (sizeof QUESTS / sizeof *QUESTS);

const MedalDef MEDALS[NMEDALS] = {
	{ "Merci, au revoir", "Clients servis", "till", ST_SALES, { 100, 1500, 10000 } }, { "Ouvre-en encore un", "Boosters vendus", "pack", ST_BOOST, { 500, 10000, 120000 } }, { "La main dans la caisse", "Caisses vidées", "i_coin", ST_COLLECT, { 30, 250, 1200 } },
	{ "Rien ne dépasse", "Rayons regarnis", "i_box", ST_REFILL, { 40, 400, 2000 } }, { "Bonne tape", "Machines débloquées", "i_wrench", ST_REPAIR, { 10, 60, 200 } }, { "Sol qui brille", "Emballages ramassés", "i_broom", ST_CLEAN, { 50, 400, 2000 } },
	{ "Portes ouvertes", "Clients accueillis", "i_people", ST_GUESTS, { 300, 3000, 15000 } }, { "Pioche encore", "Parties jouées", "table_a", ST_GAMES, { 200, 3000, 20000 } }, { "Tiroir-caisse", "Gagné en tout", "i_coin", ST_EARNED, { 10000, 200000, 2000000 } },
	{ "Éditeur", "Extensions sorties", "i_bulb", ST_EXTS, { 3, 12, 30 } }, { "Chef-d'œuvre", "Extensions notées 8 ou plus", "i_star", ST_HITS, { 1, 4, 10 } }, { "Culte", "Cartes cultes", "i_crown", ST_CULTS, { 1, 6, 15 } },
	{ "Maître de cérémonie", "Événements organisés", "trophy", ST_EVENTS, { 3, 15, 50 } }, { "Orfèvre", "Améliorations", "i_up", ST_UPGRADES, { 5, 30, 90 } }, { "Que du bonheur", "Clients repartis ravis", "i_happy", ST_HAPPY, { 100, 1200, 6000 } },
	{ "Ça roule", "Commandes livrées", "van", ST_ORDERS, { 3, 30, 120 } }, { "Tête d'affiche", "Semaines gagnées sur Cartamax", "i_trophy", ST_WEEKS, { 1, 5, 15 } }, { "Fidèle au poste", "Journées ouvertes", "i_clock", ST_DAYS, { 7, 40, 120 } },
	{ "Œil de lynx", "Peseurs et scalpeurs raisonnés", "guard", ST_CAUGHT, { 5, 40, 150 } }, { "Fin gourmet", "Goûters vendus", "i_food", ST_SNACKS, { 100, 1500, 8000 } },
};

}
