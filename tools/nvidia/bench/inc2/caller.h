/* (banc d'essai) caller.h : l'appelant d'une requête */
extern int fake_admin;
static inline int svc_from_kernel(const void *msg) { return *(const volatile unsigned int *)((const char *)msg + 44) == 0; }
static inline int caller_admin(long pid, long req) { (void)pid; (void)req; return fake_admin; }
