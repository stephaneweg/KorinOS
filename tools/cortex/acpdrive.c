/* acpdrive.c -- l'essai de libacp avec Cortex (tools/cortex/acptest.py) : sur l'hôte (Linux), acp_home du profil Vibe
 * (CORTEX_AGENT, CORTEX_BRIEF_FILE, KORIN_VIBE_BASE_PROMPT), puis une séance ouverte (session/new) avec un faux
 * agent ACP, jusqu'à ce qu'elle soit ouverte ou que l'agent parte.
 *
 *     acpdrive DOSSIER_DE_SEANCE COMMANDE_DE_L_AGENT [ARG...]
 *
 * Construit par acptest.py : cc -DACP_SYS_ROOT=\"RACINE\" (RACINE/bin/cortex, RACINE/res/agents/vibe/…). */
#include "acp.h"

#include <stdio.h>
#include <stdlib.h>

int main (int argc, char **argv)
{
	if (argc < 3)
	{
		fprintf (stderr, "acpdrive DOSSIER COMMANDE [ARG...]\n");
		return 2;
	}
	char home[600];
	if (acp_home (ACP_PROFILE_VIBE, home, sizeof home) != 0)
	{
		fprintf (stderr, "acpdrive : acp_home\n");
		return 1;
	}
	printf ("VIBE_HOME=%s\n", home);
	printf ("CORTEX_AGENT=%s\n", getenv ("CORTEX_AGENT") ? getenv ("CORTEX_AGENT") : "");
	printf ("CORTEX_BRIEF_FILE=%s\n", getenv ("CORTEX_BRIEF_FILE") ? getenv ("CORTEX_BRIEF_FILE") : "");
	printf ("KORIN_VIBE_BASE_PROMPT=%s\n", getenv ("KORIN_VIBE_BASE_PROMPT") ? getenv ("KORIN_VIBE_BASE_PROMPT") : "");
	acp_options o = { 0 };
	o.argv = argv + 2;
	o.cwd = argv[1];
	o.client = "acpdrive";
	acp_events ev = { 0 };
	acp_t *a = acp_start (&o, &ev, NULL);
	if (!a)
	{
		fprintf (stderr, "acpdrive : acp_start\n");
		return 1;
	}
	for (int i = 0; i < 600 && acp_state (a) != ACP_IDLE && acp_state (a) != ACP_DEAD; i++)
		acp_pump (a, 100);
	int st = acp_state (a);
	printf ("state=%s session=%s\n", st == ACP_IDLE ? "idle" : st == ACP_DEAD ? "dead" : "other", acp_session_id (a) ? acp_session_id (a) : "");
	acp_close (a);
	return st == ACP_IDLE ? 0 : 1;
}
