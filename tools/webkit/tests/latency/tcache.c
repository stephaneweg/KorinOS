/* essai B : une reserve par fil pour les petits blocs, devant malloc (-Wl,--wrap) */
#include <stddef.h>
#include <malloc.h>
void *__real_malloc(size_t); void __real_free(void *);
#define CLASSES 72
#define KEEP 64
static __thread void *list[CLASSES]; static __thread int count[CLASSES];
void *__wrap_malloc(size_t n) {
	size_t c = (n + 15) / 16;
	if (c < CLASSES) { if (list[c]) { void *p = list[c]; list[c] = *(void **)p; count[c]--; return p; } return __real_malloc(c ? c * 16 : 16); }
	return __real_malloc(n);
}
void __wrap_free(void *p) {
	if (!p) return;
	size_t c = malloc_usable_size(p) / 16;
	if (c > 0 && c < CLASSES && count[c] < KEEP) { *(void **)p = list[c]; list[c] = p; count[c]++; return; }
	__real_free(p);
}
