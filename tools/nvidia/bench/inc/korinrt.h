#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <stdarg.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
#define O_READ 1
#define O_WRITE 2
#define O_CREATE 4
#define O_TRUNC 8
#define SYS_DEV_MAP 1
#define SYS_DMA_ALLOC 2
static inline void slog_name(const char *n) { (void)n; }
static inline void slog(const char *f, ...) { va_list a; va_start(a, f); printf("nvgpu : "); vprintf(f, a); va_end(a); }
long sys_open(const char *p, long fl); long sys_read(long fd, void *b, u64 n); long sys_write(long fd, const void *b, u64 n);
long sys_close(long fd); long sys_sleep(long ms); long korin_sys2(long n, long a, void *b);
