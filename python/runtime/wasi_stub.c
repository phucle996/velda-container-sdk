#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <stdarg.h>
#include <stdio.h>
#include <time.h>
#include <sys/time.h>

#define VELDA_HEAP_BYTES (6 * 1024 * 1024)
#define ALIGN16(x) (((x) + 15u) & ~15u)

typedef struct BlockHdr {
    uint32_t size;
    uint32_t free;
    struct BlockHdr *prev;
    struct BlockHdr *next;
} BlockHdr;

static _Alignas(16) uint8_t g_heap[VELDA_HEAP_BYTES];
static BlockHdr *g_head = NULL;
static BlockHdr *g_rover = NULL;

static void heap_init(void) {
    if (g_head) return;
    g_head = (BlockHdr *)g_heap;
    g_head->size = VELDA_HEAP_BYTES - sizeof(BlockHdr);
    g_head->free = 1;
    g_head->prev = NULL;
    g_head->next = NULL;
    g_rover = g_head;
}

void *malloc(size_t req) {
    heap_init();
    if (req == 0) req = 16;
    uint32_t need = (uint32_t)ALIGN16(req);
    BlockHdr *start = g_rover ? g_rover : g_head;
    BlockHdr *cur = start;
    do {
        if (cur->free && cur->size >= need) {
            if (cur->size >= need + sizeof(BlockHdr) + 32) {
                BlockHdr *split = (BlockHdr *)((uint8_t *)(cur + 1) + need);
                split->size = cur->size - need - sizeof(BlockHdr);
                split->free = 1;
                split->prev = cur;
                split->next = cur->next;
                if (cur->next) cur->next->prev = split;
                cur->size = need;
                cur->next = split;
                g_rover = split;
            } else {
                g_rover = cur->next ? cur->next : g_head;
            }
            cur->free = 0;
            return (void *)(cur + 1);
        }
        cur = cur->next ? cur->next : g_head;
    } while (cur != start);
    return NULL;
}

void free(void *ptr) {
    if (!ptr) return;
    BlockHdr *blk = ((BlockHdr *)ptr) - 1;
    blk->free = 1;
    if (blk->next && blk->next->free) {
        if (g_rover == blk->next) g_rover = blk;
        blk->size += sizeof(BlockHdr) + blk->next->size;
        blk->next = blk->next->next;
        if (blk->next) blk->next->prev = blk;
    }
    if (blk->prev && blk->prev->free) {
        BlockHdr *p = blk->prev;
        if (g_rover == blk) g_rover = p;
        p->size += sizeof(BlockHdr) + blk->size;
        p->next = blk->next;
        if (p->next) p->next->prev = p;
    }
}

void *calloc(size_t nmemb, size_t size) {
    size_t total = nmemb * size;
    if (nmemb != 0 && total / nmemb != size) return NULL;
    void *p = malloc(total);
    if (p) memset(p, 0, total);
    return p;
}

void *realloc(void *ptr, size_t size) {
    if (!ptr) return malloc(size);
    if (size == 0) {
        free(ptr);
        return NULL;
    }
    BlockHdr *blk = ((BlockHdr *)ptr) - 1;
    uint32_t need = (uint32_t)ALIGN16(size);
    if (blk->size >= need) return ptr;
    void *np = malloc(size);
    if (!np) return NULL;
    memcpy(np, ptr, blk->size < size ? blk->size : size);
    free(ptr);
    return np;
}

clock_t clock(void) { return 0; }
int clock_gettime(clockid_t clk, struct timespec *tp) {
    (void)clk;
    if (tp) { tp->tv_sec = 0; tp->tv_nsec = 0; }
    return 0;
}
int gettimeofday(struct timeval *tv, void *tz) {
    (void)tz;
    if (tv) { tv->tv_sec = 0; tv->tv_usec = 0; }
    return 0;
}
int getentropy(void *buf, size_t len) {
    uint8_t *p = (uint8_t *)buf;
    static uint32_t s = 0x9e3779b9u;
    for (size_t i = 0; i < len; i++) {
        s ^= s << 13; s ^= s >> 17; s ^= s << 5;
        p[i] = (uint8_t)s;
    }
    return 0;
}
void abort(void) { __builtin_trap(); }
void velda_py_exit(int code) { (void)code; __builtin_trap(); }
FILE *const stdin = NULL;
FILE *const stdout = NULL;
FILE *const stderr = NULL;
int ungetc(int c, FILE *f) { (void)c; (void)f; return EOF; }
int setvbuf(FILE *f, char *b, int m, size_t s) { (void)f; (void)b; (void)m; (void)s; return 0; }
int fputs(const char *s, FILE *stream) { (void)s; (void)stream; return 0; }
int fputc(int c, FILE *stream) { (void)stream; return c; }
int putchar(int c) { return c; }
int puts(const char *s) { (void)s; return 0; }
int fflush(FILE *stream) { (void)stream; return 0; }
int fprintf(FILE *stream, const char *fmt, ...) { (void)stream; (void)fmt; return 0; }
int printf(const char *fmt, ...) { (void)fmt; return 0; }
FILE *fopen(const char *p, const char *m) { (void)p; (void)m; return NULL; }
int fclose(FILE *f) { (void)f; return 0; }
size_t fread(void *p, size_t s, size_t n, FILE *f) { (void)p; (void)s; (void)n; (void)f; return 0; }
int fseek(FILE *f, long o, int w) { (void)f; (void)o; (void)w; return -1; }
long ftell(FILE *f) { (void)f; return -1; }
char *fgets(char *s, int n, FILE *f) { (void)s; (void)n; (void)f; return NULL; }
int fgetc(FILE *f) { (void)f; return EOF; }
int getc(FILE *f) { (void)f; return EOF; }
int getchar(void) { return EOF; }
time_t time(time_t *t) { if (t) *t = 0; return 0; }
char *getenv(const char *name) { (void)name; return NULL; }
void __assert_fail(const char *e, const char *f, int l, const char *fn) {
    (void)e; (void)f; (void)l; (void)fn; __builtin_trap();
}
