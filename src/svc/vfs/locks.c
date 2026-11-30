/* locks.c : les verrous d'octets de POSIX (fcntl F_SETLK, F_SETLKW, F_GETLK ; flock et lockf de libposix
 * passent par eux), étape 0 de la base de données (docs/etude/BASE-DE-DONNEES.md §3) : sans eux, deux process
 * qui écrivent la même base SQLite l'abîment.
 *
 * V_LOCK (59) au nom de MSG_PID ; données : le chemin du fichier (comme V_STAT) ; a = genre (0 rendre, 1 lecture,
 * 2 écriture), b = premier octet, c = longueur (0 : jusqu'au bout, et au-delà), d = drapeaux :
 *   LKF_WAIT  attendre que la place se libère (F_SETLKW) : réponse différée ; au bout de LKW_MS, E_AGAIN avec
 *             d = 1 (libposix redemande : le noyau abandonne un appel au bout de 30 s) ;
 *   LKF_TEST  ne rien poser (F_GETLK) : a = genre du verrou qui gênerait (0 : aucun), b, c sa plage, d son pid ;
 *   LKF_CLOSE rendre tous les verrous de l'appelant sur ce fichier (close d'un descripteur, règle de POSIX).
 * -> 0 ; E_AGAIN : pris par un autre (sans attente) ; E_DEADLK : l'attente bouclerait ; E_NOLCK : tables pleines.
 *
 * Les verrous sont ceux d'un process (pas d'un thread, pas d'un descripteur), comme POSIX : poser sur une plage
 * remplace ce que le même process y tenait ; ils ne gênent que les autres process. Ils partent à la mort du
 * process (SVC_OP_END : locks_pid_gone) et quand libposix ferme un descripteur du fichier (LKF_CLOSE). Le fichier
 * est nommé par son chemin résolu (interne) : deux chemins qui mènent au même fichier par un chemin virtuel
 * différent restent deux fichiers (pas de liens sous Korin). Rien n'est écrit sur le disque : un redémarrage les
 * efface, comme partout. */
#include "vfs.h"

#define LK_UN 0
#define LK_RD 1
#define LK_WR 2
#define LKF_WAIT 1
#define LKF_TEST 2
#define LKF_CLOSE 4
#define E_DEADLK -35
#define E_NOLCK -37
#define LK_FILES 128  /* fichiers verrouillés en même temps */
#define LK_MAX 1024   /* plages tenues */
#define LKW_MAX 64    /* attentes (F_SETLKW) */
#define LKW_MS 20000  /* une attente rend E_AGAIN (d = 1) au bout de 20 s : le client redemande */
#define LK_NONE (~0ull)

struct lfile {
	char key[PATH_MAX]; /* chemin résolu ; vide : place libre */
};
struct lock {
	u64 pid; /* 0 : place libre */
	u32 file, type;
	u64 start, end; /* end compris */
};
struct lwait {
	long req; /* 0 : place libre */
	u64 pid;
	u32 file, type;
	u64 start, end, limit;
};

static struct lfile files[LK_FILES];
static struct lock locks[LK_MAX];
static struct lwait lwaits[LKW_MAX];
static vmsg lrep __attribute__((aligned(16)));

static long file_find(const char *key)
{
	for (int i = 0; i < LK_FILES; i++)
		if (files[i].key[0] && !strcmp(files[i].key, key))
			return i;
	return -1;
}

static long file_get(const char *key)
{
	long f = file_find(key);
	if (f >= 0)
		return f;
	for (int i = 0; i < LK_FILES; i++)
		if (!files[i].key[0]) {
			strcpy(files[i].key, key);
			return i;
		}
	return -1;
}

/* une place qui ne sert plus (ni verrou, ni attente) est rendue */
static void file_release(u32 f)
{
	for (int i = 0; i < LK_MAX; i++)
		if (locks[i].pid && locks[i].file == f)
			return;
	for (int i = 0; i < LKW_MAX; i++)
		if (lwaits[i].req && lwaits[i].file == f)
			return;
	files[f].key[0] = 0;
}

/* le verrou d'un autre process qui gêne (pid, genre, plage) -> son rang, -1 : aucun */
static long conflict(u64 pid, u32 f, u32 type, u64 s, u64 e)
{
	for (int i = 0; i < LK_MAX; i++) {
		struct lock *l = &locks[i];
		if (!l->pid || l->pid == pid || l->file != f || l->end < s || l->start > e)
			continue;
		if (type == LK_WR || l->type == LK_WR)
			return i;
	}
	return -1;
}

static long lock_slot(void)
{
	for (int i = 0; i < LK_MAX; i++)
		if (!locks[i].pid)
			return i;
	return -1;
}

static long free_slots(void)
{
	long n = 0;
	for (int i = 0; i < LK_MAX; i++)
		n += !locks[i].pid;
	return n;
}

/* pose (ou rend : LK_UN) [s, e] pour pid : ce qu'il y tenait est coupé ; -> 0, E_NOLCK */
static long lock_set(u64 pid, u32 f, u32 type, u64 s, u64 e)
{
	if (free_slots() < 2) /* (au pire : un morceau coupé en deux, plus le nouveau) */
		return E_NOLCK;
	for (int i = 0; i < LK_MAX; i++) {
		struct lock *l = &locks[i];
		if (l->pid != pid || l->file != f || l->end < s || l->start > e)
			continue;
		if (l->start < s && l->end > e) { /* la plage est au milieu : deux morceaux */
			long k = lock_slot();
			locks[k] = *l;
			locks[k].start = e + 1;
			l->end = s - 1;
		} else if (l->start < s) {
			l->end = s - 1;
		} else if (l->end > e) {
			l->start = e + 1;
		} else {
			l->pid = 0;
		}
	}
	if (type != LK_UN) {
		long k = lock_slot();
		locks[k].pid = pid;
		locks[k].file = f;
		locks[k].type = type;
		locks[k].start = s;
		locks[k].end = e;
	}
	return 0;
}

/* pid attend-il (de proche en proche) un verrou de cible ? (une attente qui bouclerait : E_DEADLK) */
static int waits_for(u64 pid, u64 cible, int depth)
{
	if (depth > 16)
		return 0;
	for (int i = 0; i < LKW_MAX; i++) {
		struct lwait *w = &lwaits[i];
		if (!w->req || w->pid != pid)
			continue;
		long c = conflict(w->pid, w->file, w->type, w->start, w->end);
		if (c < 0)
			continue;
		if (locks[c].pid == cible || waits_for(locks[c].pid, cible, depth + 1))
			return 1;
	}
	return 0;
}

static void wait_answer(struct lwait *w, long r, long retry)
{
	memset(&lrep, 0, sizeof lrep);
	lrep.op = r;
	lrep.d = retry;
	long req = w->req;
	w->req = 0;
	korin_sys2(SYS_SVC_REPLY, req, &lrep);
}

/* quelque chose a été rendu : les attentes qui peuvent passer passent (dans l'ordre d'arrivée des places) */
static void waits_retry(void)
{
	for (int i = 0; i < LKW_MAX; i++) {
		struct lwait *w = &lwaits[i];
		if (!w->req || conflict(w->pid, w->file, w->type, w->start, w->end) >= 0)
			continue;
		u32 f = w->file;
		wait_answer(w, lock_set(w->pid, f, w->type, w->start, w->end), 0);
		file_release(f);
	}
}

/* (verrou de vfs tenu) les attentes trop longues : E_AGAIN, d = 1 (le client redemande) */
void locks_tick(void)
{
	u64 now = (u64)korin_sys0(SYS_TIME_MS);
	for (int i = 0; i < LKW_MAX; i++) {
		struct lwait *w = &lwaits[i];
		if (w->req && now >= w->limit) {
			u32 f = w->file;
			wait_answer(w, E_AGAIN, 1);
			file_release(f);
		}
	}
}

long locks_any(void)
{
	for (int i = 0; i < LKW_MAX; i++)
		if (lwaits[i].req)
			return 1;
	return 0;
}

/* un process terminé : ses verrous et ses attentes partent */
void locks_pid_gone(long pid)
{
	int some = 0;
	for (int i = 0; i < LKW_MAX; i++)
		if (lwaits[i].req && lwaits[i].pid == (u64)pid)
			lwaits[i].req = 0; /* (il ne lira plus la réponse) */
	for (int i = 0; i < LK_MAX; i++)
		if (locks[i].pid == (u64)pid) {
			locks[i].pid = 0;
			some = 1;
		}
	if (some)
		waits_retry();
	for (int i = 0; i < LK_FILES; i++)
		if (files[i].key[0])
			file_release((u32)i);
}

/* (msg) V_LOCK au nom de MSG_PID -> résultat ; *deferred = 1 : réponse différée (attente) */
long ops_locks(long req, int *deferred)
{
	*deferred = 0;
	u64 pid = msg.pid;
	u32 type = (u32)msg.a;
	u64 flags = (u64)msg.d;
	if (type > LK_WR)
		return E_INVAL;
	((u8 *)&msg)[MSG_SIZE - 1] = 0;
	long r = resoudre((long)pid, (char *)msg.data, resolu);
	if (r)
		return r;
	u64 s = (u64)msg.b, len = (u64)msg.c;
	u64 e = len ? s + len - 1 : LK_NONE - 1;
	if (len && e < s) /* (dépassement) */
		e = LK_NONE - 1;
	if (flags & (LKF_TEST | LKF_CLOSE) || type == LK_UN) { /* rien à créer si le fichier n'a pas de verrou */
		long f = file_find(resolu);
		memset(&msg.a, 0, 4 * sizeof msg.a);
		if (f < 0)
			return 0;
		if (flags & LKF_TEST) {
			long c = conflict(pid, (u32)f, type ? type : LK_WR, s, e);
			if (c >= 0) {
				msg.a = locks[c].type;
				msg.b = (i64)locks[c].start;
				msg.c = locks[c].end >= LK_NONE - 1 ? 0 : (i64)(locks[c].end - locks[c].start + 1);
				msg.d = (i64)locks[c].pid;
			}
			return 0;
		}
		if (flags & LKF_CLOSE) {
			s = 0;
			e = LK_NONE - 1;
		}
		r = lock_set(pid, (u32)f, LK_UN, s, e);
		waits_retry();
		file_release((u32)f);
		return r;
	}
	long f = file_get(resolu);
	if (f < 0)
		return E_NOLCK;
	long c = conflict(pid, (u32)f, type, s, e);
	if (c < 0) {
		r = lock_set(pid, (u32)f, type, s, e);
		if (type == LK_RD) /* (une écriture rendue en lecture : des lecteurs attendent peut-être) */
			waits_retry();
		file_release((u32)f);
		return r;
	}
	if (!(flags & LKF_WAIT)) {
		file_release((u32)f);
		return E_AGAIN;
	}
	if (locks[c].pid == pid || waits_for(locks[c].pid, pid, 0)) {
		file_release((u32)f);
		return E_DEADLK;
	}
	for (int i = 0; i < LKW_MAX; i++) {
		struct lwait *w = &lwaits[i];
		if (w->req)
			continue;
		w->req = req;
		w->pid = pid;
		w->file = (u32)f;
		w->type = type;
		w->start = s;
		w->end = e;
		w->limit = (u64)korin_sys0(SYS_TIME_MS) + LKW_MS;
		*deferred = 1;
		return 0;
	}
	file_release((u32)f);
	return E_AGAIN; /* (table des attentes pleine : le client redemande) */
}
