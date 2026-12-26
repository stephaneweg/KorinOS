/*
 * clipsecret.h -- copier un secret (un mot de passe) sans qu'il entre dans l'historique du presse-papiers : clipd le garde à
 * part (CLIP_SECRET, src/sys/common/clip.h), Ctrl+V le colle, et il s'efface seul après `seconds`, ou à la copie suivante.
 *
 *   clip_secret (text, len, seconds)   0 ; < 0 : refusé (-22 : un clipd d'avant, sans cette opération)
 *   clip_secret (0, 0, 0)              l'efface tout de suite
 *
 * Même transport que keyvault.h, qu'il inclut.
 */
#ifndef KORIN_CLIPSECRET_H
#define KORIN_CLIPSECRET_H
#include "keyvault.h"

static inline long clip_secret (const char *text, long len, long seconds)
{
	static long chan;		/* canal + 1 */
	unsigned long m[64];
	for (int tries = 0; tries < 2; tries++) {
		if (!chan) {
			long c = KV_SYSCALL (KV_SVC_OPEN, "clipboard", 1000);
			if (c < 0)
				return c;
			chan = c + 1;
		}
		for (int i = 0; i < 64; i++)
			m[i] = 0;
		m[0] = 9;		/* CLIP_SECRET */
		m[1] = (unsigned long) text;
		m[2] = (unsigned long) len;
		m[3] = (unsigned long) seconds;
		long r = KV_SYSCALL (KV_SVC_CALL, chan - 1, m);
		if (r == KV_E_PIPE) {	/* (relancé) */
			chan = 0;
			continue;
		}
		return r >= 0 ? (long) m[0] : r;
	}
	return KV_E_PIPE;
}

#endif
