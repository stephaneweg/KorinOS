/* authcard : la carte de confirmation de l'élévation (docs/etude/MULTI-UTILISATEUR.md §2.6,
 * docs/DESIGN-CONNEXION.md §7 : la même carte que l'écran de connexion, sans pied). Lancée par authd en
 * uid 0, jamais par l'app qui demande : « Logiciels veut installer Tetris », le compte, son mot de passe (ou
 * un simple bouton Autoriser pour un compte sans mot de passe). La réponse va à authd (AUTH_CARD) ; fermer
 * la carte vaut un refus.
 *
 * Argument : « jeton|raison|compte|1 » (1 : mot de passe demandé). Avec un mot de passe, la case « Retenir
 * pendant 5 minutes » (décochée à chaque ouverture) : cochée, authd n'en redemande pas pendant 5 minutes à ce
 * compte pour la session graphique (maquette docs/maquettes/elevation-retenir.html).
 *
 * Mise à jour du système (docs/etude/MISES-A-JOUR-AB.md) : « jeton|raison|compte|1|system » : sans la case
 * « Retenir » ; « ...|system-ask » : avec la case « Garder la version actuelle comme version de secours »
 * (décochée), dont la réponse va à authd (AUTH_CARD d, bit 1), jamais à l'app.
 *
 * Le programme qui demande (N6, 28/11/2026) : authd ajoute « |exe:p<chemin> » (le chemin vérifié par l'empreinte
 * du noyau, comparée au fichier), « |exe:s<chemin> » (un interprète qui lance un script) ou « |exe:? » (pas
 * vérifié) ; la carte le montre sous la raison, qui n'est que le texte de l'app.
 *
 * Mode coffre (docs/KEYVAULT.md) : « jeton|raison|compte|1|keyvault », lancée par le service keyvault : ouvrir
 * le coffre fermé d'un compte (mot de passe), ou laisser ses secrets à un programme qui a changé (sans mot de
 * passe) ; la réponse va à keyvault (KV_CARD), sans la case « Retenir ».
 *
 * Elegant met ses fenêtres dans la couche sûre (au-dessus de tout, clavier gardé) et la carte montre le repère
 * secret de l'ordinateur (/etc/secure-mark), qu'une app ne peut pas lire : une imitation ne l'a pas (A5, E39). */
#include "sys_consts.h"
#include "uikit_import.h"

#define AUTH_CARD 6
#define KV_CARD 10
#define E_ACCES -13
#define M64(m, off) (*(u64 *)((u8 *)(m) + (off)))
#define M32(m, off) (*(u32 *)((u8 *)(m) + (off)))

static struct krt_ui ui;
static long chan;
static u64 token;
static int vault; /* mode coffre */
static int sys_mode; /* mise à jour du système : 1, 2 avec la case de la version de secours */
static long w_pw, w_msg, w_keep, w_backup;
static u8 msg[MSG_SIZE];

#define TR(s) ((const char *)ui_tr((long)(s)))

static long answer(int cancel, const char *pw, int keep)
{
	memset(msg, 0, MSG_SIZE);
	M64(msg, 0) = vault ? KV_CARD : AUTH_CARD;
	M64(msg, 8) = token;
	M64(msg, 16) = cancel ? 1 : 0;
	M64(msg, 24) = (u64)keep; /* (bit 0 : retenir 5 min ; bit 1 : la version de secours) */
	u64 n = pw ? (u64)str_len(pw) : 0;
	if (n > 400)
		n = 400;
	if (pw)
		memcpy(msg + MSG_DATA, pw, n);
	M32(msg, 40) = (u32)(n + 1);
	long r = korin_sys2(SYS_SVC_CALL, chan, msg);
	memset(msg, 0, MSG_SIZE);
	return r < 0 ? r : (long)M64(msg, 0);
}

/* Autoriser : le mot de passe à authd ; mauvais, la carte reste */
static long card_fn(long d, long w, long code)
{
	(void)w;
	if (code == UN_ACTIVATE && w == w_pw)
		ui_dialog_close(d, 1);
	return 0;
}

/* « a|b|c|d » -> les morceaux, coupés en place */
static int split(char *s, char **part, int max)
{
	int n = 0;
	part[n++] = s;
	for (; *s && n < max; s++)
		if (*s == '|') {
			*s = 0;
			part[n++] = s + 1;
		}
	return n;
}

int main(int argc, char **argv)
{
	(void)argc;
	(void)argv;
	static char line[512];
	/* (posix_spawn du coffre : un seul argument ; SYS_SPAWN d'authd : la ligne entière) */
	str_copy_n(line, krt_argc == 2 ? krt_argv[1] : krt_line ? krt_line : "", sizeof line);
	char *part[6];
	int np = split(line, part, 6);
	if (np < 4)
		return 1;
	const char *exe = 0; /* (N6) « exe:… », le dernier champ d'authd */
	if (np > 4 && part[np - 1][0] == 'e' && part[np - 1][1] == 'x' && part[np - 1][2] == 'e' && part[np - 1][3] == ':')
		exe = part[--np] + 4;
	vault = np == 5 && str_eq(part[4], "keyvault");
	sys_mode = np == 5 && str_eq(part[4], "system") ? 1 : np == 5 && str_eq(part[4], "system-ask") ? 2 : 0;
	token = parse_dec(part[0]);
	const char *raison = part[1], *compte = part[2];
	int need = part[3][0] == '1';
	chan = korin_sys2(SYS_SVC_OPEN, vault ? "keyvault" : "auth", 3000);
	if (chan < 0)
		return 1;
	ui_init((long)&ui);
	enum { DW = 420, M = 20 };
	long DH = (need ? 310 : 220) + (sys_mode == 2 ? 30 : 0) - (sys_mode && need ? 30 : 0) + (exe ? 38 : 0);
	/* le repère secret de cet ordinateur (A5) : une fausse carte ouverte par une app ne le connaît pas */
	static char mark[128];
	const char *ma, *mc, *mt;
	mark[0] = 0;
	if (secure_mark(&ma, &mc, &mt))
		str_cat(str_cat(str_cat(str_cat(str_cat(str_cat(mark, TR("Repère : ")), TR(ma)), " · "), TR(mc)), " · "), TR(mt));
	int keep = 0, backup = 0; /* (gardées d'un essai à l'autre après un mauvais mot de passe) */
	for (;;) {
		long d = ui_dialog_begin(DW, DH, (long)TR(vault ? "Coffre à secrets" : "Autorisation"));
		if (!d)
			return 1;
		long y = 20;
		ui_label(M, y, DW - 2 * M, 44, (long)raison, ULB_WRAP);
		y += 50;
		if (exe) { /* (N6) qui demande, vérifié par authd : la raison n'est que le texte de l'app */
			static char by[200];
			by[0] = 0;
			if (exe[0] == 'p' || exe[0] == 's')
				str_cat(str_cat(str_cat(str_cat(by, TR("Demandé par : ")), exe + 1), exe[0] == 's' ? " " : ""),
					exe[0] == 's' ? TR("(un script)") : "");
			else
				str_cat(by, TR("Demandé par un programme non vérifié : refusez si vous n'êtes pas à l'origine de la demande"));
			ui_label(M, y, DW - 2 * M, 34, (long)by, ULB_DIM | ULB_WRAP);
			y += 38;
		}
		static char who[96];
		who[0] = 0;
		str_cat(str_cat(who, TR("Compte : ")), compte);
		ui_label(M, y, DW - 2 * M, 20, (long)who, ULB_DIM);
		y += 30;
		w_pw = w_keep = w_backup = 0;
		if (need) {
			w_pw = ui_textbox(M, y, DW - 2 * M, 30, UTF_PASSWORD);
			ui_textbox_hint(w_pw, (long)TR("Mot de passe"));
			y += 40;
			if (!vault && !sys_mode) {
				w_keep = ui_checkbox(M, y, 0, 0, (long)TR("Retenir pendant 5 minutes"), keep);
				y += 30;
			}
		}
		if (sys_mode == 2) {
			w_backup = ui_checkbox(M, y, 0, 0, (long)TR("Garder la version actuelle comme version de secours"), backup);
			y += 30;
		}
		w_msg = ui_label(M, y, DW - 2 * M, 20, (long)"", ULB_DIM);
		y += 24;
		if (mark[0])
			ui_label(M, y, DW - 2 * M, 20, (long)mark, 0);
		long e = ui_dialog_button(d, 0, (long)TR(vault && need ? "Ouvrir" : "Autoriser"), 1, UB_DEFAULT, DW - 12);
		ui_dialog_button(d, 1, (long)TR("Annuler"), 0, 0, e);
		ui_dialog_cancel(d, 0);
		if (w_pw)
			ui_w_focus(w_pw);
		long r = ui_dialog_run(d, (long)card_fn, 0);
		static char pw[128];
		pw[0] = 0;
		if (w_pw)
			str_copy_n(pw, (const char *)ui_w_get_text(w_pw), sizeof pw);
		keep = w_keep && ui_w_get_value(w_keep) ? 1 : 0;
		backup = w_backup && ui_w_get_value(w_backup) ? 1 : 0;
		ui_dialog_end(d);
		if (r != 1) {
			answer(1, 0, 0);
			return 0;
		}
		long a = answer(0, pw, keep | (backup ? 2 : 0));
		memset(pw, 0, sizeof pw);
		if (a != E_ACCES)
			return 0;
		ui_message((long)TR(vault ? "Coffre à secrets" : "Autorisation"), (long)TR("Mot de passe incorrect."), UM_OK);
	}
}
