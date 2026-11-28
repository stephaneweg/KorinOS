/* nvmm_compat.h : ce que les en-têtes partagés avec le noyau (src/kernel/arch/x86_64/nvmm/abi) et la libnvmm de
 * NetBSD attendent, pour les programmes (libnvmm, QEMU) ; le noyau a le sien (nvmm_korin.h). */
#ifndef NVMM_COMPAT_H
#define NVMM_COMPAT_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>
#include <sys/cdefs.h>
#include <inttypes.h>

#ifndef __BIT
#define __BIT(n) (((uint64_t)1) << (n))
#endif
#ifndef __BITS
#define __BITS(m, n) ((((uint64_t)-1) >> (63 - ((m) > (n) ? (m) : (n)))) & ~(__BIT((m) < (n) ? (m) : (n)) - 1))
#endif
#ifndef __LOWEST_SET_BIT
#define __LOWEST_SET_BIT(mask) ((((mask) - 1) & (mask)) ^ (mask))
#endif
#ifndef __SHIFTOUT
#define __SHIFTOUT(x, mask) (((x) & (mask)) / __LOWEST_SET_BIT(mask))
#endif
#ifndef __SHIFTIN
#define __SHIFTIN(x, mask) ((x) * __LOWEST_SET_BIT(mask))
#endif
#ifndef __packed
#define __packed __attribute__((packed))
#endif
#ifndef __aligned
#define __aligned(n) __attribute__((aligned(n)))
#endif
#ifndef __CTASSERT
#define __CTASSERT(x) _Static_assert(x, #x)
#endif
#ifndef CTASSERT
#define CTASSERT(x) _Static_assert(x, #x)
#endif
#ifndef __predict_true
#define __predict_true(x) __builtin_expect(!!(x), 1)
#endif
#ifndef __predict_false
#define __predict_false(x) __builtin_expect(!!(x), 0)
#endif
#ifndef __unreachable
#define __unreachable() __builtin_unreachable()
#endif
#ifndef __arraycount
#define __arraycount(a) (sizeof(a) / sizeof((a)[0]))
#endif
#ifndef __KERNEL_RCSID
#define __KERNEL_RCSID(a, b)
#endif
#ifndef __RCSID
#define __RCSID(s)
#endif
typedef unsigned int u_int;

#include <sys/queue.h>
#ifndef LIST_FOREACH_SAFE
#define LIST_FOREACH_SAFE(var, head, field, tvar) \
	for ((var) = LIST_FIRST((head)); (var) && ((tvar) = LIST_NEXT((var), field), 1); (var) = (tvar))
#endif

#endif
