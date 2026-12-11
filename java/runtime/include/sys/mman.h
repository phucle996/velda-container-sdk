#ifndef VELDA_SYS_MMAN_H
#define VELDA_SYS_MMAN_H

#include <stddef.h>
#include <stdlib.h>

#define PROT_NONE  0
#define PROT_READ  1
#define PROT_WRITE 2
#define MAP_PRIVATE   0x02
#define MAP_ANON      0x20
#define MAP_ANONYMOUS 0x20
#define MAP_FAILED ((void *)-1)

static inline void *mmap(void *addr, size_t len, int prot, int flags, int fd, long off) {
    (void)addr; (void)prot; (void)flags; (void)fd; (void)off;
    void *p = calloc(1, len);
    return p ? p : MAP_FAILED;
}
static inline int mprotect(void *addr, size_t len, int prot) {
    (void)addr; (void)len; (void)prot;
    return 0;
}
static inline int munmap(void *addr, size_t len) {
    (void)len;
    free(addr);
    return 0;
}

#endif
