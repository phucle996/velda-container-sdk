#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <time.h>

#define VELDA_HEAP_BYTES (1024 * 1024)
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
    if (size == 0) { free(ptr); return NULL; }
    BlockHdr *blk = ((BlockHdr *)ptr) - 1;
    uint32_t need = (uint32_t)ALIGN16(size);
    if (blk->size >= need) return ptr;
    void *np = malloc(size);
    if (!np) return NULL;
    memcpy(np, ptr, blk->size < size ? blk->size : size);
    free(ptr);
    return np;
}

FILE *const stdin = NULL;
FILE *const stdout = NULL;
FILE *const stderr = NULL;
void abort(void) { __builtin_trap(); }
void velda_lua_exit(int c) { (void)c; __builtin_trap(); }
time_t time(time_t *t) { if (t) *t = 0; return 0; }
clock_t clock(void) { return 0; }
FILE *fopen(const char *p, const char *m) { (void)p;(void)m; return NULL; }
FILE *freopen(const char *p, const char *m, FILE *f) { (void)p;(void)m;(void)f; return NULL; }
int fclose(FILE *f) { (void)f; return 0; }
size_t fread(void *p, size_t s, size_t n, FILE *f) { (void)p;(void)s;(void)n;(void)f; return 0; }
int getc(FILE *f) { (void)f; return EOF; }
int fgetc(FILE *f) { (void)f; return EOF; }
int ungetc(int c, FILE *f) { (void)c;(void)f; return EOF; }
int feof(FILE *f) { (void)f; return 1; }
int ferror(FILE *f) { (void)f; return 0; }
void clearerr(FILE *f) { (void)f; }
int fputs(const char *s, FILE *f) { (void)s;(void)f; return 0; }
int fputc(int c, FILE *f) { (void)f; return c; }
int fflush(FILE *f) { (void)f; return 0; }
int fprintf(FILE *f, const char *fmt, ...) { (void)f;(void)fmt; return 0; }
int printf(const char *fmt, ...) { (void)fmt; return 0; }
char *getenv(const char *n) { (void)n; return NULL; }
