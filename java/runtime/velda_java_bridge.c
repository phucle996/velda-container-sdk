#include <stdint.h>
#include <stddef.h>

#define VELDA_ARENA_LEN 131072u

__attribute__((import_module("velda"), import_name("header_get")))
extern int32_t velda_host_header_get(int32_t np, int32_t nl, int32_t op, int32_t oc);

__attribute__((import_module("velda"), import_name("header_set")))
extern int32_t velda_host_header_set(int32_t np, int32_t nl, int32_t vp, int32_t vl);

__attribute__((import_module("velda"), import_name("header_del")))
extern int32_t velda_host_header_del(int32_t np, int32_t nl);

__attribute__((import_module("velda"), import_name("etp_call")))
extern int32_t velda_host_etp_call(int32_t idx, int32_t rp, int32_t rl, int32_t op, int32_t oc);

extern int teavm_velda_main(int argc, char **argv);

typedef int32_t (*velda_dispatch_fn)(int32_t);

static uint8_t g_velda_arena[VELDA_ARENA_LEN];
static velda_dispatch_fn g_dispatch = NULL;

int32_t velda_c_set_dispatch(void *fn) {
    g_dispatch = (velda_dispatch_fn)fn;
    return 0;
}

int32_t velda_c_header_get(int32_t np, int32_t nl, int32_t op, int32_t oc) {
    return velda_host_header_get(np, nl, op, oc);
}

int32_t velda_c_header_set(int32_t np, int32_t nl, int32_t vp, int32_t vl) {
    return velda_host_header_set(np, nl, vp, vl);
}

int32_t velda_c_header_del(int32_t np, int32_t nl) {
    return velda_host_header_del(np, nl);
}

int32_t velda_c_etp_call(int32_t idx, int32_t rp, int32_t rl, int32_t op, int32_t oc) {
    return velda_host_etp_call(idx, rp, rl, op, oc);
}

void teavm_initFiber(void) {}
void teavm_waitFor(int64_t timeout) { (void)timeout; }
void teavm_interrupt(void) {}
void teavm_printString(uint16_t *s) { (void)s; }
void teavm_printWString(int *s) { (void)s; }
void teavm_printInt(int32_t v) { (void)v; }
void teavm_logchar(int32_t c) { (void)c; }
void teavm_logCodePoint(int32_t c) { (void)c; }
void teavm_logOutOfMemory(void) { __builtin_trap(); }

__attribute__((constructor))
static void velda_java_init(void) {
    static char *empty_argv[] = { NULL };
    teavm_velda_main(0, empty_argv);
}

__attribute__((export_name("velda_arena_ptr")))
int32_t velda_arena_ptr(void) {
    return (int32_t)(uintptr_t)g_velda_arena;
}

__attribute__((export_name("velda_arena_len")))
int32_t velda_arena_len(void) {
    return (int32_t)VELDA_ARENA_LEN;
}

__attribute__((export_name("velda_handle")))
int32_t velda_handle(int32_t ctx_ptr) {
    if (!g_dispatch) return 0;
    return g_dispatch(ctx_ptr);
}
