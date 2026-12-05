/* acpdrive.c -- l'essai de libacp avec Cortex (tools/cortex/acptest.py) : sur l'hôte (Linux), acp_home d'un profil
 * (CORTEX_AGENT, CORTEX_BRIEF_FILE, et KORIN_VIBE_BASE_PROMPT pour Vibe ou CLAUDE_ACP_BRIEF pour claude-acp), puis
 * une séance ouverte (session/new) avec l'agent, jusqu'à ce qu'elle soit ouverte ou que l'agent parte ; avec
 * ACPDRIVE_PROMPT, un tour : les appels d'outils et le texte de l'agent écrits, chaque accord donné (allow_once).
 *
 *     [ACPDRIVE_PROFILE=vibe|claude|mai] [ACPDRIVE_PROMPT=texte] acpdrive DOSSIER_DE_SEANCE COMMANDE [ARG...]
 *
 * Construit par acptest.py : cc -DACP_SYS_ROOT=\"RACINE\" (RACINE/bin/cortex, RACINE/res/agents/vibe/…). */
#include "acp.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static acp_t *A;
static int ended;

static void on_text (void *ud, int kind, const char *text)
{
	if (kind == ACP_AGENT_TEXT)
		printf ("text: %s\n", text);
}

static void on_tool (void *ud, const acp_tool *t)
{
	printf ("tool: %s [%s] %s\n", t->title ? t->title : "", t->status ? t->status : "", t->text ? t->text : "");
}

static void on_permission (void *ud, long req, const acp_tool *t, int n, const acp_option *opts)
{
	for (int i = 0; i < n; i++)
		if (!strcmp (opts[i].kind, "allow_once"))
		{
			printf ("permission: %s -> %s\n", t && t->title ? t->title : "", opts[i].id);
			acp_permit (A, req, opts[i].id);
			return;
		}
	acp_permit (A, req, NULL);
}

static void on_turn_end (void *ud, const char *stop)
{
	printf ("turn_end: %s\n", stop ? stop : "");
	ended = 1;
}

static void on_error (void *ud, const char *message)
{
	printf ("error: %s\n", message);
}

int main (int argc, char **argv)
{
	if (argc < 3)
	{
		fprintf (stderr, "acpdrive DOSSIER COMMANDE [ARG...]\n");
		return 2;
	}
	const char *prof = getenv ("ACPDRIVE_PROFILE");
	int profile = !prof || !strcmp (prof, "vibe") ? ACP_PROFILE_VIBE : !strcmp (prof, "claude") ? ACP_PROFILE_CLAUDE : ACP_PROFILE_MAI;
	char home[600];
	if (acp_home (profile, home, sizeof home) != 0)
	{
		fprintf (stderr, "acpdrive : acp_home\n");
		return 1;
	}
	printf ("HOME_OF_AGENT=%s\n", home);
	printf ("CORTEX_AGENT=%s\n", getenv ("CORTEX_AGENT") ? getenv ("CORTEX_AGENT") : "");
	printf ("CORTEX_BRIEF_FILE=%s\n", getenv ("CORTEX_BRIEF_FILE") ? getenv ("CORTEX_BRIEF_FILE") : "");
	printf ("KORIN_VIBE_BASE_PROMPT=%s\n", getenv ("KORIN_VIBE_BASE_PROMPT") ? getenv ("KORIN_VIBE_BASE_PROMPT") : "");
	printf ("CLAUDE_ACP_BRIEF=%s\n", getenv ("CLAUDE_ACP_BRIEF") ? getenv ("CLAUDE_ACP_BRIEF") : "");
	fflush (stdout);
	acp_options o = { 0 };
	o.argv = argv + 2;
	o.cwd = argv[1];
	o.client = "acpdrive";
	o.log = getenv ("ACPDRIVE_LOG");
	acp_events ev = { 0 };
	ev.text = on_text;
	ev.tool = on_tool;
	ev.permission = on_permission;
	ev.turn_end = on_turn_end;
	ev.error = on_error;
	acp_t *a = A = acp_start (&o, &ev, NULL);
	if (!a)
	{
		fprintf (stderr, "acpdrive : acp_start\n");
		return 1;
	}
	for (int i = 0; i < 600 && acp_state (a) != ACP_IDLE && acp_state (a) != ACP_DEAD; i++)
		acp_pump (a, 100);
	int st = acp_state (a);
	printf ("state=%s session=%s\n", st == ACP_IDLE ? "idle" : st == ACP_DEAD ? "dead" : "other", acp_session_id (a) ? acp_session_id (a) : "");
	const char *prompt = getenv ("ACPDRIVE_PROMPT");
	if (st == ACP_IDLE && prompt && *prompt)
	{
		if (!acp_prompt (a, prompt))
			printf ("error: acp_prompt\n");
		else
			for (int i = 0; i < 1200 && !ended && acp_state (a) != ACP_DEAD; i++)
				acp_pump (a, 100);
		st = ended ? ACP_IDLE : acp_state (a);
	}
	fflush (stdout);
	acp_close (a);
	return st == ACP_IDLE ? 0 : 1;
}
