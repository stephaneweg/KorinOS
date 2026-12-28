/* fill.c : le remplissage par l'app Mots de passe (docs/MOTS-DE-PASSE.md) : elle tape dans la fenêtre où l'on était,
 * sans passer par le presse-papiers.
 *	Ctrl+Alt+P	retient la fenêtre au clavier, puis lance « /apps/passwords.app/main --fill »
 *	WS_OP_FILL	a = 0 : la fenêtre retenue -> a son pid, données : son titre, à +120 le chemin de son programme
 *			a = 1 : tape les données (UTF-8, 16 octets au plus par appel, caractères entiers ; \t : Tab) dans
 *			cette fenêtre ; E_AGAIN : elle n'a pas encore lu les frappes d'avant
 *			a = 2 : elle revient devant ; a = 3 : fini, elle est oubliée
 * Aucun programme ne peut écrire au clavier d'un autre (HIDManager, G3) ; ici, un seul le peut, reconnu par le chemin et
 * l'empreinte de son image (ws_is_exe), et seulement dans la fenêtre que l'utilisateur a désignée par le raccourci,
 * pendant 5 minutes au plus. Jamais dans une fenêtre sûre (carte d'élévation, connexion). Pas sur le Pi, où un
 * programme n'a pas d'identité (E_PERM). */
#include "elegant.h"

#define FILL_EXE "/apps/passwords.app/main"
#define FILL_MAX 16
#define FILL_BUSY 16 /* (la file d'un process garde 64 événements et perd les plus anciens ; 16 caractères en font 32) */
#define FILL_MS (5 * 60 * 1000)
#define KEY_P 0x13
#define KEY_TAB_ 0x2B

static u64 fill_id, fill_pid, fill_at; /* la fenêtre retenue (0 : aucune) */
static int fill_down;

/* entrée clavier -> 1 si c'est le raccourci (avalé, relâché compris) */
long fill_key(const u8 *in)
{
	u64 code = M64(in, 8), down = M64(in, 16), mods = M64(in, 24);
	if (code != KEY_P)
		return 0;
	if (!down) {
		int was = fill_down;
		fill_down = 0;
		return was;
	}
	if (!(mods & 0x11) || !(mods & 0x04) || (mods & 0x22)) /* (Ctrl ; Alt de gauche : AltGr écrit des caractères) */
		return 0;
	if (fill_down) /* (touche tenue) */
		return 1;
	struct win *t = key_target();
	static char line[] = FILL_EXE " --fill", l[sizeof line];
	long st[2];
	if (secure_top() || sys_stat(FILL_EXE, st) < 0)
		return 0;
	fill_down = 1;
	fill_id = fill_pid = 0;
	if (t && !(t->flags & (WF_BACK | WF_HOME | WF_OVERVIEW | WF_APPGRID)) && !t->sysui) {
		fill_id = t->id;
		fill_pid = t->pid;
		fill_at = (u64)korin_sys0(SYS_TIME_MS);
	}
	for (u64 i = 0; i < sizeof line; i++) /* (session_run coupe la ligne) */
		l[i] = line[i];
	session_run(l);
	return 1;
}

static struct win *fill_win(void)
{
	if (!fill_id || (u64)korin_sys0(SYS_TIME_MS) - fill_at > FILL_MS)
		return 0;
	struct win *w = win_by_id(fill_id, (long)fill_pid); /* (fermée, ou son numéro repris par un autre : 0) */
	return w && !w->secure ? w : 0;
}

static void fill_push(struct win *w, u32 code, u32 ch, u32 mods)
{
	for (u32 down = 1; down < 2; down--) { /* appui, relâché */
		for (int i = 0; i < 32; i++)
			evbuf[i] = 0;
		M32(evbuf, EV_TYPE) = WEV_KEY;
		M32(evbuf, 4) = down;
		M32(evbuf, EV_CODE) = code;
		M32(evbuf, EV_CHAR) = ch;
		M32(evbuf, EV_MODS) = mods;
		win_push(w, evbuf);
	}
	for (int i = 0; i < 32; i++)
		((volatile u8 *)evbuf)[i] = 0;
}

static void fill_char(struct win *w, u32 c)
{
	u32 l = (c | 0x20) - 'a', code = 0, mods = 0;
	if (l < 26 && c < 128) {
		code = l + 4;
		mods = c < 'a' ? 2 : 0;
	} else if (c - '1' < 9)
		code = c - '1' + 0x1E;
	else if (c == '0')
		code = 0x27;
	else if (c == ' ')
		code = 0x2C;
	else if (c == '\t')
		code = KEY_TAB_;
	fill_push(w, code, c, mods);
}

long req_fill(void)
{
	if (!ws_is_exe(FILL_EXE))
		return E_PERM;
	struct win *w = fill_win();
	u64 a = M64(msg, WM_A);
	u8 *d = msg + WM_DATA;
	if (a == 3) {
		fill_id = 0;
		return 0;
	}
	if (!w)
		return E_BADF;
	if (a == 0) {
		static u8 pex[296] __attribute__((aligned(8)));
		int known = korin_sys2(SYS_PROC_EXE, w->pid, pex) >= 0;
		M64(msg, WM_A) = w->pid;
		copy_title((char *)d, w->title, 120);
		copy_title((char *)d + 120, known ? (const char *)pex + 40 : "", 128);
		M32(msg, WM_LEN) = 248;
		return 0;
	}
	if (a == 1) {
		u32 n = M32(msg, WM_LEN);
		if (n > FILL_MAX || secure_top())
			return n > FILL_MAX ? E_INVAL : E_PERM;
		if (korin_sys2(SYS_WS_POST, w->pid, 0) > FILL_BUSY)
			return E_AGAIN;
		for (u32 i = 0; i < n;) {
			u32 c = d[i++];
			int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
			if (more)
				c &= 0x3F >> more;
			while (more-- && i < n && (d[i] & 0xC0) == 0x80)
				c = c << 6 | (d[i++] & 0x3F);
			if (c >= ' ' || c == '\t')
				fill_char(w, c);
		}
		for (u32 i = 0; i < FILL_MAX; i++) /* (rien ne reste ici) */
			((volatile u8 *)d)[i] = 0;
		return 0;
	}
	if (a == 2) {
		M64(msg, WM_A) = w->id;
		return req_raise();
	}
	return E_INVAL;
}
