/* (Korin) ce que libnvmm prend de <machine/vmparam.h> de NetBSD */
#ifndef PAGE_SIZE
#define PAGE_SIZE 4096
#endif
#ifndef PAGE_MASK
#define PAGE_MASK (PAGE_SIZE - 1)
#endif
