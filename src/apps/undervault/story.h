/*
 * story.h -- l'histoire d'Undervault, « La Braise de Valcendre » (docs/etude/UNDERVAULT.md) : ce que disent les
 * habitants, a quelles conditions, et ce que cela change ; les quetes du journal.
 *
 * Pour un habitant, la premiere replique dont les conditions tiennent est dite : need (drapeau leve, -1 : aucun),
 * nneed (drapeau baisse), item et n (le groupe a au moins n de cet objet). Ses effets : set (lever un drapeau),
 * give / gn, take / tn (objets), gold, xp, act (la boutique, l'auberge, la forge, la benediction, la fin). Le
 * texte est coupe en pages par « | ».
 */

enum { ACT_NONE, ACT_SHOP, ACT_INN, ACT_FORGE, ACT_BLESS, ACT_END, ACT_GIFT, ACT_ABYSS };

/* (kmon, kn : le groupe a vaincu au moins kn monstres de l'espece kmon ; depth : il est descendu a cet etage de l'Abime) */
struct say { int who, need, nneed, item, n; const char *text; int set, give, gn, take, tn, gold, xp, act, kmon, kn, depth; };

static const struct say says[] = {
	/* Maud, l'Ancienne */
	{ N_MAUD, F_ASCHAR, -1, -1, 0, "Le Roi Cendré n'est plus. Les trois Braises sont éteintes, et le Grand Feu ne brûlera pas le monde.|Il pleut sur Valcendre, sur Fort-Gaël, sur les Monts Ardents. La terre reverdira partout.|Allez vous reposer, maintenant. Et si l'Abîme vous appelle encore… Bastien vous gardera une place.", F_END, -1, 0, -1, 0, 0, 200, ACT_END },
	{ N_MAUD, F_ACT2, -1, -1, 0, "Fort-Gaël est au nord, par le col des Corbeaux. La capitaine Rhéa vous attend. Que la lumière vous garde.", -1, -1, 0, -1, 0, 0, 0, ACT_NONE },
	{ N_MAUD, F_BOSS, -1, -1, 0, "Écoutez… la pluie ! La première depuis l'automne. La Braise de Hautebraise est éteinte.|Mais regardez ces cendres, rapportées sur vos bottes : le sceau d'Aschar, le Roi Cendré. Vorgath n'était que son gardien.|Il y avait trois Braises. Aschar veut les réunir pour rallumer le Grand Feu qui brûla le monde au temps des nains.|Montez au nord, par le col des Corbeaux, jusqu'à Fort-Gaël. La capitaine Rhéa saura où chercher. Aldo vous ouvre le sentier.", F_ACT2, IT_HEAL, 3, -1, 0, 100, 60, ACT_NONE },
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
	{ N_ALDO, F_ACT2, -1, -1, 0, "Le sentier du col est ouvert, au nord-ouest de la place. Gare aux brigands : ils détroussent même les héros.", -1, -1, 0, -1, 0, 0, 0, ACT_NONE },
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
	/* ==== Acte II ==== */
	/* Gorm l'ermite, au col */
	{ N_GORM, F_GORM_DONE, -1, -1, 0, "Mes vieux os vous remercient. Les brigands parlent d'un roi de cendre qui les paie en or noirci. Méfiez-vous.", -1, -1, 0, -1, 0, 0, 0, ACT_NONE },
	{ N_GORM, F_GORM_ASKED, -1, IT_HERB, 3, "Trois herbes de lune ! Mes jambes vont revivre.|Tenez : je n'en ai plus l'usage. Que ça vous serve mieux qu'à moi.", F_GORM_DONE, -1, 0, IT_HERB, 3, 60, 80, ACT_GIFT },
	{ N_GORM, F_GORM_ASKED, -1, -1, 0, "Les herbes de lune poussent aussi ici, au col, dans les coins d'herbe. Trois, pas une de moins.", -1, -1, 0, -1, 0, 0, 0, ACT_NONE },
	{ N_GORM, -1, -1, -1, 0, "Des voyageurs ! On n'en voit plus guère depuis que les brigands tiennent le col.|Je suis Gorm. Mes jambes ne me portent plus jusqu'aux herbes de lune. Si vous m'en trouvez trois, je saurai vous remercier.", F_GORM_ASKED, -1, 0, -1, 0, 0, 0, ACT_NONE },
	/* la capitaine Rhea */
	{ N_RHEA, F_ASCHAR, -1, -1, 0, "Le Nord vous doit sa survie. Fort-Gaël vous ouvrira toujours ses portes.", -1, -1, 0, -1, 0, 0, 0, ACT_NONE },
	{ N_RHEA, F_RING_ASKED, F_RING_DONE, IT_RING, 1, "L'anneau de ma mère ! Je n'espérais plus le revoir.|Prenez ceci, et ma reconnaissance. Fort-Gaël n'oublie pas.", F_RING_DONE, -1, 0, IT_RING, 1, 120, 80, ACT_GIFT },
	{ N_RHEA, F_ACT3, -1, -1, 0, "Barik m'a fait prévenir : la porte du nord est ouverte pour vous. Les Monts Ardents, puis le monastère des Veilleurs.", -1, -1, 0, -1, 0, 0, 0, ACT_NONE },
	{ N_RHEA, F_YSME, F_KHARN_ASK, -1, 0, "Ysmé n'est plus ! Les convois passeront de nouveau.|Mais si elle gardait une Braise, d'autres en gardent. Les nains de Kharn ont creusé ces montagnes : leur roi, Barik, sait ce qu'Aschar cherche.|La porte de l'est est ouverte. Suivez les mines jusqu'à la Forge profonde.", F_KHARN_ASK, -1, 0, -1, 0, 150, 120, ACT_NONE },
	{ N_RHEA, F_KHARN_ASK, -1, -1, 0, "Les mines de Kharn sont à l'est. Passez par les galeries jusqu'à la Forge profonde, et parlez au roi Barik.", -1, -1, 0, -1, 0, 0, 0, ACT_NONE },
	{ N_RHEA, F_RHEA, F_RING_ASKED, -1, 0, "Une chose encore, plus personnelle. L'anneau de ma mère est tombé dans les égouts, par la grille de la rue des Tanneurs.|Les rats l'ont emporté : on parle d'une reine des rats, grosse comme un chien. Si vous passez par là…", F_RING_ASKED, -1, 0, -1, 0, 0, 0, ACT_NONE },
	{ N_RHEA, F_RHEA, -1, -1, 0, "La tour d'Ysmé est au fond du marais des Brumes, par la porte de l'ouest. Prenez des potions : les noyés ne dorment jamais.", -1, -1, 0, -1, 0, 0, 0, ACT_NONE },
	{ N_RHEA, -1, -1, -1, 0, "Des héros de Valcendre ? On dit que vous avez éteint une Braise. Fort-Gaël a besoin de gens comme vous.|Une sorcière, Ysmé la Noyée, a pris la vieille tour du marais, à l'ouest. Ses noyés attaquent nos convois.|Je suis sûre qu'elle garde une Braise : l'eau du marais fume, la nuit. Débarrassez-nous d'elle.", F_RHEA, -1, 0, -1, 0, 0, 30, ACT_NONE },
	/* frere Anselme, le temple ; Ollo, la taverne */
	{ N_ANSELME, -1, -1, -1, 0, "Que la lumière soit avec vous. Le temple soigne les blessés et relève ceux qui sont tombés, contre une offrande.", -1, -1, 0, -1, 0, 0, 0, ACT_INN },
	{ N_OLLO, -1, -1, -1, 0, "Bienvenue à la Chope Fendue ! Une chambre, un ragoût, et les rumeurs du Nord en prime.", -1, -1, 0, -1, 0, 0, 0, ACT_INN },
	/* les marchands */
	{ N_MIRA, -1, -1, -1, 0, "Des lames et des armures forgées à Fort-Gaël. Rien de mieux au nord du col.", -1, -1, 0, -1, 0, 0, 0, ACT_SHOP },
	{ N_ZEPHYR, -1, -1, -1, 0, "Talismans, robes de mage et potions venues du sud. Regardez sans toucher… ou achetez !", -1, -1, 0, -1, 0, 0, 0, ACT_SHOP },
	/* Bastien, la guilde : les primes, puis l'Abime */
	{ N_BASTIEN, F_B1_ASKED, F_B1_DONE, -1, 0, "Cinq brigands du col ! La route du sud respire. Voici la prime.", F_B1_DONE, -1, 0, -1, 0, 150, 100, ACT_NONE, MO_BRIGAND, 5, 0 },
	{ N_BASTIEN, F_B2_ASKED, F_B2_DONE, -1, 0, "Six noyés renvoyés au fond du marais. Les pêcheurs vous bénissent. La prime.", F_B2_DONE, -1, 0, -1, 0, 250, 150, ACT_GIFT, MO_DROWNED, 6, 0 },
	{ N_BASTIEN, F_B3_ASKED, F_B3_DONE, -1, 0, "Quatre chevaliers cendrés ! Je n'y croyais pas. Voilà une prime digne de vous.", F_B3_DONE, -1, 0, -1, 0, 600, 400, ACT_GIFT, MO_ASHKNIGHT, 4, 0 },
	{ N_BASTIEN, F_GUILD, F_D10, -1, 0, "L'étage 10 de l'Abîme ! Peu de chercheurs en reviennent. La guilde vous offre ceci.", F_D10, -1, 0, -1, 0, 400, 300, ACT_GIFT, 0, 0, 10 },
	{ N_BASTIEN, F_D10, F_D20, -1, 0, "L'étage 20 ! Vous êtes entrés dans la légende de la guilde. Prenez ce que nous avons de plus précieux.", F_D20, -1, 0, -1, 0, 1000, 800, ACT_GIFT, 0, 0, 20 },
	{ N_BASTIEN, F_GUILD, F_B1_ASKED, -1, 0, "Une prime pour vous : cinq brigands, au col des Corbeaux. Revenez me voir quand ce sera fait.", F_B1_ASKED, -1, 0, -1, 0, 0, 0, ACT_NONE },
	{ N_BASTIEN, F_B1_ASKED, F_B2_ASKED, -1, 0, "Autre prime : six noyés, dans le marais des Brumes. Ils remontent les canaux jusqu'aux portes de la ville.", F_B2_ASKED, -1, 0, -1, 0, 0, 0, ACT_NONE },
	{ N_BASTIEN, F_B2_ASKED, F_B3_ASKED, -1, 0, "La plus grosse prime de la guilde : quatre chevaliers cendrés, les gardes d'Aschar. On les dit dans les Monts Ardents.", F_B3_ASKED, -1, 0, -1, 0, 0, 0, ACT_NONE },
	{ N_BASTIEN, F_GUILD, -1, -1, 0, "L'Abîme vous attend. Chaque descente est différente ; tous les cinq étages, un palier où reprendre.", -1, -1, 0, -1, 0, 0, 0, ACT_ABYSS },
	{ N_BASTIEN, -1, -1, -1, 0, "La guilde des chercheurs, pour vous servir. Nous payons les primes… et nous gardons l'Abîme.|Sous Fort-Gaël s'ouvre un gouffre que personne n'a jamais vu au fond. Ses salles changent à chaque descente, ses trésors aussi.|Voici la clé de la trappe, à côté de moi. Et revenez me voir : j'ai des primes.", F_GUILD, -1, 0, -1, 0, 0, 20, ACT_NONE },
	/* une passante */
	{ N_CITIZEN, F_ASCHAR, -1, -1, 0, "Il pleut sur Fort-Gaël ! On dansera ce soir sur la place.", -1, -1, 0, -1, 0, 0, 0, ACT_NONE },
	{ N_CITIZEN, F_YSME, -1, -1, 0, "On raconte que les nains de Kharn ont fermé leurs portes depuis des semaines. Leurs mines grouillent de bêtes.", -1, -1, 0, -1, 0, 0, 0, ACT_NONE },
	{ N_CITIZEN, -1, -1, -1, 0, "Vous allez au marais ? Mon cousin y est allé pêcher. On ne l'a jamais revu. Prenez garde aux lumières qui dansent sur l'eau.", -1, -1, 0, -1, 0, 0, 0, ACT_NONE },
	/* Loic le pecheur */
	{ N_LOIC, F_NET_DONE, -1, -1, 0, "Avec ce filet, je mangerai cet hiver. Que l'eau vous soit douce.", -1, -1, 0, -1, 0, 0, 0, ACT_NONE },
	{ N_LOIC, F_NET_ASKED, -1, IT_NET, 1, "Mon filet ! Les noyés l'avaient caché dans leur coffre.|Tenez, c'est tout ce que j'ai. Et merci.", F_NET_DONE, -1, 0, IT_NET, 1, 40, 60, ACT_GIFT },
	{ N_LOIC, -1, -1, -1, 0, "La tour d'Ysmé est au nord du marais. Les noyés viennent de là.|Ils m'ont volé mon filet et l'ont mis dans un coffre, là-bas, à l'est de ma cabane. Si vous le trouvez…", F_NET_ASKED, -1, 0, -1, 0, 0, 0, ACT_NONE },
	/* Hob le mineur, Pip son fils */
	{ N_HOB, F_SON_DONE, F_SON_REWARD, -1, 0, "Pip est rentré à la Forge ! Vous l'avez sauvé. Prenez ceci, je l'ai trouvé au fond d'une veine.", F_SON_REWARD, -1, 0, -1, 0, 150, 120, ACT_GIFT },
	{ N_HOB, F_SON_ASKED, -1, -1, 0, "Pip est descendu dans les galeries profondes. Il faut le retrouver avant les golems.", -1, -1, 0, -1, 0, 0, 0, ACT_NONE },
	{ N_HOB, -1, -1, -1, 0, "Des humains, ici ? Les mines sont pleines de bêtes depuis que la Braise a remué la montagne.|Mon fils Pip est descendu dans les galeries profondes chercher du minerai. Il n'est pas remonté. Je vous en prie…", F_SON_ASKED, -1, 0, -1, 0, 0, 0, ACT_NONE },
	{ N_PIP, F_SON_DONE, -1, -1, 0, "Merci de m'avoir sorti de là ! Papa est dans la mine du haut.", -1, -1, 0, -1, 0, 0, 0, ACT_NONE },
	{ N_PIP, -1, -1, -1, 0, "Vous… vous n'êtes pas des golems ? Ouf ! Les éboulis m'ont coincé ici.|Je file à la Forge profonde, par le passage de l'est. Dites à papa que je vais bien !", F_SON_DONE, -1, 0, -1, 0, 0, 50, ACT_NONE },
	/* Barik, roi de Kharn ; Dagna */
	{ N_BARIK, F_ACT3, -1, -1, 0, "Les Monts Ardents, au nord de Fort-Gaël. Le monastère des Veilleurs garde le sceau de la citadelle.", -1, -1, 0, -1, 0, 0, 0, ACT_NONE },
	{ N_BARIK, -1, -1, -1, 0, "Des grandes gens à la Forge profonde ! Vous avez tué Ysmé ? Alors vous avez ma confiance.|Écoutez : nos ancêtres ont scellé trois Braises, pour que le Grand Feu ne revienne jamais. Vous en avez éteint deux.|La troisième, Aschar la porte lui-même, dans sa citadelle des Monts Ardents. Sans elle, il n'est qu'un roi de cendre.|Je fais prévenir Rhéa : la porte du nord de Fort-Gaël vous sera ouverte. Les Veilleurs du monastère vous ouvriront la citadelle.", F_ACT3, -1, 0, -1, 0, 300, 250, ACT_GIFT },
	{ N_DAGNA, -1, -1, -1, 0, "Acier nain, trempé dans la Forge profonde. Ça ne casse pas, ça ne rouille pas, ça ne pardonne pas.", -1, -1, 0, -1, 0, 0, 0, ACT_SHOP },
	/* ==== Acte III ==== */
	/* l'abbesse Severine */
	{ N_SEVERINE, F_RELIC_ASKED, F_RELIC_DONE, IT_RELIC, 1, "Le calice des Veilleurs ! Volé il y a cent ans, rapporté par vous.|Que sa lumière vous accompagne, au plus profond de la cendre.", F_RELIC_DONE, -1, 0, IT_RELIC, 1, 300, 300, ACT_GIFT },
	{ N_SEVERINE, F_SEVERINE, F_RELIC_ASKED, -1, 0, "Une prière encore : le calice des Veilleurs est retenu dans les salles de cendre de la citadelle. Rapportez-le-nous.", F_RELIC_ASKED, -1, 0, -1, 0, 0, 0, ACT_NONE },
	{ N_SEVERINE, F_SEVERINE, -1, -1, 0, "Le sceau ouvre la porte de basalte, au nord des Monts. Aschar vous attend sur son trône.", -1, -1, 0, -1, 0, 0, 0, ACT_NONE },
	{ N_SEVERINE, -1, -1, -1, 0, "Les Veilleurs gardent ces montagnes depuis le temps des nains. Nous vous attendions.|Voici le sceau des Veilleurs : il ouvre la porte de la citadelle Cendrée, au nord. Et ces fioles, pour la route.|Aschar a pris la troisième Braise dans son corps même. Frappez fort : c'est le feu du monde qui brûle en lui.", F_SEVERINE, IT_MANA, 3, -1, 0, 0, 200, ACT_NONE },
	{ N_TIBURCE, -1, -1, -1, 0, "Les Veilleurs n'ont pas fait vœu de pauvreté : voici nos plus belles pièces.", -1, -1, 0, -1, 0, 0, 0, ACT_SHOP },
	{ N_ODON, -1, -1, -1, 0, "Une cellule, un lit dur, une soupe chaude. Le corps guérit, l'âme aussi.", -1, -1, 0, -1, 0, 0, 0, ACT_INN },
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
	{ "Le retour", "Annoncer la nouvelle à Maud, à Valcendre.", F_BOSS, F_ACT2 },
	{ "La route du nord", "Passer le col des Corbeaux et trouver la capitaine Rhéa, à Fort-Gaël.", F_ACT2, F_RHEA },
	{ "Ysmé la Noyée", "Traverser le marais des Brumes et vaincre Ysmé, au sommet de sa tour.", F_RHEA, F_YSME },
	{ "Les nains de Kharn", "Traverser les mines de Kharn jusqu'à la Forge profonde et parler au roi Barik.", F_KHARN_ASK, F_ACT3 },
	{ "Le sceau des Veilleurs", "Franchir les Monts Ardents jusqu'au monastère des Veilleurs.", F_ACT3, F_SEVERINE },
	{ "Le Roi Cendré", "Entrer dans la citadelle Cendrée et vaincre Aschar sur son trône.", F_SEVERINE, F_ASCHAR },
	{ "La dernière nouvelle", "Retourner à Valcendre, auprès de Maud.", F_ASCHAR, F_END },
	{ "Les herbes de l'ermite", "Trouver trois herbes de lune au col des Corbeaux pour Gorm.", F_GORM_ASKED, F_GORM_DONE },
	{ "L'anneau de Rhéa", "Retrouver l'anneau de Rhéa dans les égouts de Fort-Gaël, chez la reine des rats.", F_RING_ASKED, F_RING_DONE },
	{ "Le filet de Loïc", "Retrouver le filet de Loïc dans un coffre du marais.", F_NET_ASKED, F_NET_DONE },
	{ "Le fils du mineur", "Retrouver Pip dans les galeries profondes de Kharn, puis revoir Hob.", F_SON_ASKED, F_SON_REWARD },
	{ "Le calice des Veilleurs", "Rapporter le calice des salles de cendre à l'abbesse Sévérine.", F_RELIC_ASKED, F_RELIC_DONE },
	{ "Prime : les brigands", "Vaincre cinq brigands au col des Corbeaux, puis revoir Bastien.", F_B1_ASKED, F_B1_DONE },
	{ "Prime : les noyés", "Vaincre six noyés dans le marais des Brumes, puis revoir Bastien.", F_B2_ASKED, F_B2_DONE },
	{ "Prime : les chevaliers cendrés", "Vaincre quatre chevaliers cendrés, puis revoir Bastien.", F_B3_ASKED, F_B3_DONE },
	{ "L'Abîme : étage 10", "Descendre jusqu'à l'étage 10 de l'Abîme, puis revoir Bastien.", F_GUILD, F_D10 },
	{ "L'Abîme : étage 20", "Descendre jusqu'à l'étage 20 de l'Abîme, puis revoir Bastien.", F_D10, F_D20 },
};
#define NQUESTS		((int) (sizeof quests / sizeof quests[0]))

/* la boutique de Pim */
struct ware { int item, price; };
static const struct ware wares[] = { { IT_HEAL, 20 }, { IT_MANA, 25 } };
#define GEM_PRICE	15
#define INN_PRICE	10

/* les marchands d'equipement : qui, le rang des niveaux de ses pieces, s'il vend des armes */
struct shopdef { int who, lmin, lmax, weapons; };
static const struct shopdef shops[] = { { N_PIM, 2, 5, 1 }, { N_MIRA, 6, 13, 1 }, { N_ZEPHYR, 5, 14, 0 }, { N_DAGNA, 12, 19, 1 },
					{ N_TIBURCE, 17, 25, 1 } };

/* le prix d'une nuit (ou des soins du temple) */
static int inn_price (int who) { return who == N_OLLO ? 15 : who == N_ANSELME ? 25 : who == N_ODON ? 20 : INN_PRICE; }
#define NSHOPS		((int) (sizeof shops / sizeof shops[0]))
