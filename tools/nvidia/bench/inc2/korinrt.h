#include <stdio.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdlib.h>
#include <stdarg.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
#define O_READ 1
#define O_WRITE 2
#define O_CREATE 4
#define O_TRUNC 8
enum { SYS_DEV_MAP = 1, SYS_DMA_ALLOC, SYS_GETPID, SYS_PROC_FLAGS, SYS_WS_SIGNAL, SYS_PROC_UID, SYS_PROC_RIGHTS,
       SYS_SVC_REQ_INFO, SYS_BUF_CREATE, SYS_BUF_GRANT, SYS_BUF_MAP, SYS_BUF_FREE, SYS_BUF_INFO, SYS_SVC_REGISTER,
       SYS_SVC_OPEN, SYS_SVC_CALL, SYS_SVC_NEXT, SYS_SVC_REPLY, SYS_THREAD_CREATE, SYS_THREAD_EXIT };
#define E_PERM -1
#define E_NOENT -2
#define E_IO -5
#define E_AGAIN -11
#define E_NOMEM -12
#define E_EXIST -17
#define E_INVAL -22
long sys_open(const char *p, long fl); long sys_read(long fd, void *b, u64 n); long sys_write(long fd, const void *b, u64 n);
long sys_close(long fd); long sys_sleep(long ms);
long ksys(long n, long a, long b, long c);
#define korin_sys0(n) ksys((long)(n), 0, 0, 0)
#define korin_sys1(n, a) ksys((long)(n), (long)(a), 0, 0)
#define korin_sys2(n, a, b) ksys((long)(n), (long)(a), (long)(b), 0)
#define korin_sys3(n, a, b, c) ksys((long)(n), (long)(a), (long)(b), (long)(c))
static inline long mtx_lock(u32 *m) { (void)m; return 0; }
static inline long mtx_unlock(u32 *m) { (void)m; return 0; }
long sys_seek(long fd, long pos, long whence); long sys_time_ms(void);
static inline void slog_name(const char *n) { (void)n; }
void slog(const char *f, ...) __attribute__((format(printf, 1, 2)));
void vslog(const char *f, va_list a);
static inline int sysfront_rights(void){return 1;} static inline int sysfront_run(const char*a,int b,char**c,const char*d){(void)a;(void)b;(void)c;(void)d;return 0;}
