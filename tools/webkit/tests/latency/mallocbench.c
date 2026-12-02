#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <time.h>
#define N 4000000
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
static void *work(void *arg) {
	void *slot[1024] = {0}; unsigned x = (unsigned)(size_t)arg + 1;
	for (int i = 0; i < N; i++) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; unsigned k = x & 1023; free(slot[k]); slot[k] = malloc(16 + (x >> 22)); *(char *)slot[k] = 1; }
	for (int k = 0; k < 1024; k++) free(slot[k]);
	return 0;
}
int main(void) {
	for (int n = 1; n <= 8; n *= 2) {
		pthread_t t[8]; double a = now();
		for (int i = 0; i < n; i++) pthread_create(&t[i], 0, work, (void *)(size_t)i);
		for (int i = 0; i < n; i++) pthread_join(t[i], 0);
		double d = now() - a;
		printf("%d fil(s) : %5.0f ns par malloc+free et par fil ; total %5.1f M/s\n", n, d * 1e9 / N, n * N / d / 1e6);
		fflush(stdout);
	}
}
