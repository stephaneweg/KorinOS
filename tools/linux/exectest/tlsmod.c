/* tlsmod : variables __thread d'un module de Linux arm64 (TLSDESC par défaut, ou __tls_get_addr en
   -mtls-dialect=trad), lues dans le fil principal et dans 3 threads */
#include <pthread.h>
#include <stdio.h>

static __thread int t_count = 7;
static __thread char t_buf[64];

static void *worker (void *arg)
{
	long id = (long) arg;
	int ok = t_count == 7;
	t_count += (int) id;
	snprintf (t_buf, sizeof t_buf, "fil %ld", id);
	return (void *) (long) (ok && t_count == 7 + id);
}

int tls_run (int argc, char **argv)
{
	(void) argc; (void) argv;
	int fails = 0;
	if (t_count != 7) fails++;
	t_count = 100;
	pthread_t th[3];
	for (long i = 0; i < 3; i++)
		pthread_create (&th[i], 0, worker, (void *) (i + 1));
	for (int i = 0; i < 3; i++)
	{
		void *r = 0;
		pthread_join (th[i], &r);
		if (!r) fails++;
	}
	if (t_count != 100) fails++;
	printf ("tlsmod : %s (%d échec(s))\n", fails ? "ÉCHEC" : "RÉUSSI", fails);
	return fails;
}
