/*
 * story.h -- l'histoire d'Undervault, « La Braise de Valcendre » (docs/etude/UNDERVAULT.md) : ce que disent les
 * habitants, a quelles conditions, et ce que cela change ; les quetes du journal.
 *
 * Pour un habitant, la premiere replique dont les conditions tiennent est dite : need (drapeau leve, -1 : aucun),
 * nneed (drapeau baisse), item et n (le groupe a au moins n de cet objet). Ses effets : set (lever un drapeau),
 * give / gn, take / tn (objets), gold, xp, act (la boutique, l'auberge, la forge, la benediction, la fin). Le
 * texte est coupe en pages par « | ».
 */

enum { ACT_NONE, ACT_SHOP, ACT_INN, ACT_FORGE, ACT_BLESS, ACT_END };

struct say { int who, need, nneed, item, n; const char *text; int set, give, gn, take, tn, gold, xp, act; };

static const struct say says[] = {
	/* Maud, l'Ancienne */
	{ N_MAUD, F_BOSS, -1, -1, 0, "Écoutez… la pluie ! La première depuis l'automne. La Braise est éteinte, je le sens dans mes vieux os.|Valcendre vous doit tout. Tant qu'il y aura un bourg au pied de Hautebraise, on chantera vos noms.", F_END, -1, 0, -1, 0, 0, 0, ACT_END },
	{ N_MAUD, F_HEALED, F_LETTER, -1, 0, "Edric est rentré, grâce à vous. Alors c'est vrai : la grotte passe sous les murailles.|Voici une lettre scellée pour le sergent Aldo : il vous ouvrira le portail du nord.|Descendez sous Hautebraise, trouvez la Braise et éteignez-la. Que la lumière vous garde.", F_LETTER, IT_LETTER, 1, -1, 0, 0, 20, ACT_NONE },
	{ N_MAUD, F_LETTER, -1, -1, 0, "Le portail du nord vous attend, et sous le château, Undervault. Hilde la forgeronne peut renforcer vos armes : allez la voir.", -1, -1, 0, -1, 0, 0, 0, ACT_NONE },
	{ N_MAUD, F_TALKED_MAUD, -1, -1, 0, "Edric est parti vers l'ouest, dans la forêt de Brumesaule, il y a trois jours. Ramenez-le, je vous en prie.", -1, -1, 0, -1, 0, 0, 0, ACT_NONE },
	{ N_MAUD, -1, -1, -1, 0, "Enfin, vous voilà. Je suis Maud, l'Ancienne de Valcendre.|Depuis l'automne, la terre sèche, les bêtes deviennent folles, et une lueur rouge monte la nuit des soupiraux de Hautebraise.|Les anciens l'appelaient la Braise : un feu que les nains avaient scellé sous le château. Il s'est rallumé.|Edric, notre chasseur, est parti voir d'où viennent les bêtes, dans la forêt à l'ouest. Il n'est pas revenu. Retrouvez-le.|Prenez ces potions. Pim vend le reste, sur la place.", F_TALKED_MAUD, IT_HEAL, 2, -1, 0, 0, 0, ACT_NONE },
	/* Pim le colporteur */
	{ N_PIM, -1, -1, -1, 0, "Potions, herbes et bonnes affaires ! Je reprends aussi les gemmes, à bon prix.", -1, -1, 0, -1, 0, 0, 0, ACT_SHOP },
	/* Berthe, l'aubergiste */
	{ N_BERTHE, -1, -1, -1, 0, "Bienvenue au Sanglier ! Une chambre chaude et un bon repas : 10 pièces d'or. Au matin, plus une égratignure.", -1, -1, 0, -1, 0, 0, 0, ACT_INN },
	/* Hilde la forgeronne */
	{ N_HILDE, F_BLADE, -1, -1, 0, "Elle vous va bien, cette lame. Frappez fort, et frappez juste.", -1, -1, 0, -1, 0, 0, 0, ACT_NONE },
	{ N_HILDE, -1, -1, IT_ORE, 1, "Du minerai d'étoile ! On n'en avait plus vu depuis mon grand-père.|Laissez-moi la nuit… Voilà : la Lame de l'aube. Contre un démon des cendres, il n'y a pas mieux.", F_BLADE, -1, 0, IT_ORE, 1, 0, 30, ACT_FORGE },
	{ N_HILDE, F_ORE_ASKED, -1, -1, 0, "Sans minerai d'étoile, je ne forgerai rien qui blesse un démon. Cherchez dans la grotte des Murmures.", -1, -1, 0, -1, 0, 0, 0, ACT_NONE },
	{ N_HILDE, -1, -1, -1, 0, "Vous descendez sous Hautebraise ? Avec ces lames-là, vous n'irez pas loin.|On dit que la grotte des Murmures cache du minerai d'étoile, un métal tombé du ciel. Rapportez-m'en, et je vous forgerai une lame digne de ce nom.", F_ORE_ASKED, -1, 0, -1, 0, 0, 0, ACT_NONE },
	/* le sergent Aldo */
	{ N_ALDO, F_GATE, -1, -1, 0, "Le portail est ouvert. Revenez vivants, c'est un ordre.", -1, -1, 0, -1, 0, 0, 0, ACT_NONE },
	{ N_ALDO, -1, -1, IT_LETTER, 1, "Une lettre de l'Ancienne ? Voyons… Bien. Le portail est à vous.|Ce que vous trouverez là-haut, je n'en sais rien : aucun de mes hommes n'est revenu.", F_GATE, -1, 0, IT_LETTER, 1, 0, 0, ACT_NONE },
	{ N_ALDO, -1, -1, -1, 0, "Halte. Personne ne passe le portail du nord sans l'accord de l'Ancienne. Ordre du conseil.", -1, -1, 0, -1, 0, 0, 0, ACT_NONE },
	/* Tobin */
	{ N_TOBIN, F_BOSS, -1, -1, 0, "Il pleut ! Il pleut ! Je savais que vous y arriveriez !", -1, -1, 0, -1, 0, 0, 0, ACT_NONE },
	{ N_TOBIN, F_HEALED, -1, -1, 0, "Edric dit qu'un nain est mort au fond de la grotte, avec une clé dans la main. Brrr…", -1, -1, 0, -1, 0, 0, 0, ACT_NONE },
	{ N_TOBIN, -1, -1, -1, 0, "Maman dit que les loups de la forêt ont les yeux jaunes, maintenant. Edric, lui, n'a peur de rien : c'est le meilleur chasseur du bourg !", -1, -1, 0, -1, 0, 0, 0, ACT_NONE },
	/* Edric le chasseur : dans la foret, puis au bourg */
	{ N_EDRIC, F_HEALED, -1, -1, 0, "Le passage de l'est est ouvert. La clé de la poterne est au fond de la grotte, dans la main du nain. Et méfiez-vous de la grosse araignée.", -1, -1, 0, -1, 0, 0, 0, ACT_NONE },
	{ N_EDRIC, -1, -1, IT_HERB, 3, "Les herbes de lune ! Je les mâche… Ah, ça brûle, mais ça fait du bien.|Je rentre au bourg. Le chemin de l'est est bouché par un éboulis, mais je connais un passage : je vous l'ouvre.|La grotte au bout passe sous les murailles de Hautebraise. Un nain y est mort avec la clé de la poterne : je l'ai vu, de loin. Prenez ceci, pour la peine.", F_HEALED, -1, 0, IT_HERB, 3, 40, 25, ACT_NONE },
	{ N_EDRIC, F_FOUND_EDRIC, -1, -1, 0, "Il me faut trois herbes de lune : des fleurs pâles qui luisent, dans les coins sombres du bois.", -1, -1, 0, -1, 0, 0, 0, ACT_NONE },
	{ N_EDRIC, -1, -1, -1, 0, "Vous… vous venez du bourg ? Maud vous envoie ? Un loup m'a mordu la jambe, je ne peux plus marcher.|Les bêtes viennent de l'est, d'une grotte qui passe sous le château. Mais d'abord, soignez-moi : trois herbes de lune, elles poussent dans ce bois.", F_FOUND_EDRIC, -1, 0, -1, 0, 0, 10, ACT_NONE },
	/* Wenna la druidesse */
	{ N_WENNA, F_BLESSED, -1, -1, 0, "Les pierres veillent sur vous. Allez.", -1, -1, 0, -1, 0, 0, 0, ACT_NONE },
	{ N_WENNA, -1, -1, -1, 0, "Le cercle vous attendait. La Braise souffle sur la forêt une fièvre que je ne peux guérir.|Approchez. Que les pierres vous donnent ce qu'elles m'ont donné : un esprit clair, et du souffle pour vos sorts.", F_BLESSED, -1, 0, -1, 0, 0, 15, ACT_BLESS },
};
#define NSAYS		((int) (sizeof says / sizeof says[0]))

struct quest { const char *name, *todo; int start, done; };
static const struct quest quests[] = {
	{ "Le chasseur perdu", "Retrouver Edric dans la forêt de Brumesaule, à l'ouest du bourg.", F_TALKED_MAUD, F_FOUND_EDRIC },
	{ "Les herbes de lune", "Rapporter trois herbes de lune à Edric.", F_FOUND_EDRIC, F_HEALED },
	{ "Le portail du nord", "Retourner voir Maud, puis montrer sa lettre au sergent Aldo.", F_HEALED, F_GATE },
	{ "La poterne", "Trouver la clé de la poterne au fond de la grotte des Murmures, et ouvrir la poterne de la cour.", F_HEALED, F_POSTERN },
	{ "Le minerai d'étoile", "Rapporter du minerai d'étoile de la grotte à Hilde la forgeronne.", F_ORE_ASKED, F_BLADE },
	{ "La bénédiction des pierres", "Parler à Wenna, au cercle de pierres de la forêt.", F_BLESSED, F_BLESSED },
	{ "La Braise", "Descendre sous Hautebraise et vaincre Vorgath, le Seigneur des Cendres.", F_TALKED_MAUD, F_BOSS },
	{ "Le retour", "Annoncer la nouvelle à Maud, à Valcendre.", F_BOSS, F_END },
};
#define NQUESTS		((int) (sizeof quests / sizeof quests[0]))

/* la boutique de Pim */
struct ware { int item, price; };
static const struct ware wares[] = { { IT_HEAL, 20 }, { IT_MANA, 25 } };
#define GEM_PRICE	15
#define INN_PRICE	10

/* les marchands d'equipement : qui, le rang des niveaux de ses pieces, s'il vend des armes */
struct shopdef { int who, lmin, lmax, weapons; };
static const struct shopdef shops[] = { { N_PIM, 2, 5, 1 } };
#define NSHOPS		((int) (sizeof shops / sizeof shops[0]))
