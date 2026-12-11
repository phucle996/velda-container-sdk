#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdlib.h>
#include "pocketpy.h"

#define VELDA_SCRIPT_CAP 262144u
#define VELDA_ARENA_LEN  131072u

#define OP_HEADER_SET 1
#define OP_HEADER_DEL 2
#define OP_BODY_SET   3
#define OP_RESPOND    4
#define OP_REJECT     5
#define OP_SET_STATUS 6

#define ACTION_CONTINUE 0
#define ACTION_RESPOND  1
#define ACTION_REJECT   2

__attribute__((import_module("velda"), import_name("header_get")))
extern int32_t velda_host_header_get(int32_t np, int32_t nl, int32_t op, int32_t oc);

__attribute__((import_module("velda"), import_name("header_set")))
extern int32_t velda_host_header_set(int32_t np, int32_t nl, int32_t vp, int32_t vl);

__attribute__((import_module("velda"), import_name("header_del")))
extern int32_t velda_host_header_del(int32_t np, int32_t nl);

__attribute__((import_module("velda"), import_name("etp_call")))
extern int32_t velda_host_etp_call(int32_t idx, int32_t rp, int32_t rl, int32_t op, int32_t oc);

typedef struct {
    uint32_t phase;
    uint32_t method;
    uint32_t status;
    uint32_t path_ptr;
    uint32_t path_len;
    uint32_t query_ptr;
    uint32_t query_len;
    uint32_t client_ip_ptr;
    uint32_t client_ip_len;
    uint32_t header_buf_ptr;
    uint32_t header_buf_len;
    uint32_t body_ptr;
    uint32_t body_len;
    uint32_t mut_log_ptr;
    uint32_t mut_log_cap;
    uint32_t mut_log_len;
    uint32_t log_buf_ptr;
    uint32_t log_buf_cap;
    uint32_t log_written;
    uint32_t log_flags;
    uint32_t env_buf_ptr;
    uint32_t env_buf_len;
    uint32_t etp_buf_ptr;
    uint32_t etp_buf_len;
} CtxHeader;

static struct {
    uint8_t script[VELDA_SCRIPT_CAP];
    uint8_t arena[VELDA_ARENA_LEN];
} g_velda_mem;

typedef struct {
    uint8_t magic[8];
    const uint8_t *ptr;
    uint32_t cap;
    uint32_t len;
} VeldaScriptSlot;

__attribute__((used))
volatile VeldaScriptSlot g_velda_script_slot = {
    { 'V', 'L', 'D', 'P', 'Y', '0', '0', '1' },
    g_velda_mem.script,
    VELDA_SCRIPT_CAP,
    0
};

static CtxHeader *g_ctx = NULL;
static char g_init_err[512] = {0};

static inline uint32_t rd_u32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static inline uint16_t rd_u16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static int eq_ascii_icase(const uint8_t *a, size_t alen, const uint8_t *b, size_t blen) {
    if (alen != blen) return 0;
    for (size_t i = 0; i < alen; i++) {
        uint8_t ca = a[i], cb = b[i];
        if (ca >= 'A' && ca <= 'Z') ca += 32;
        if (cb >= 'A' && cb <= 'Z') cb += 32;
        if (ca != cb) return 0;
    }
    return 1;
}

static int append_mut(const uint8_t *a, size_t alen, const uint8_t *b, size_t blen,
                      const uint8_t *c, size_t clen) {
    if (!g_ctx || !g_ctx->mut_log_ptr) return 0;
    size_t total = alen + blen + clen;
    if (g_ctx->mut_log_len + total > g_ctx->mut_log_cap) return 0;
    uint8_t *dst = (uint8_t *)(uintptr_t)g_ctx->mut_log_ptr + g_ctx->mut_log_len;
    if (alen) { memcpy(dst, a, alen); dst += alen; }
    if (blen) { memcpy(dst, b, blen); dst += blen; }
    if (clen) { memcpy(dst, c, clen); }
    g_ctx->mut_log_len += (uint32_t)total;
    return 1;
}

static void write_log(const uint8_t *msg, size_t len) {
    if (!g_ctx || !g_ctx->log_buf_ptr || !g_ctx->log_buf_cap) return;
    size_t cap = g_ctx->log_buf_cap;
    size_t w = g_ctx->log_written;
    if (w > cap) w = cap;
    size_t avail = cap - w;
    if (avail == 0) { g_ctx->log_flags |= 1; return; }
    uint8_t *buf = (uint8_t *)(uintptr_t)g_ctx->log_buf_ptr;
    if (len + 1 <= avail) {
        memcpy(buf + w, msg, len);
        w += len;
        buf[w++] = '\n';
    } else {
        size_t cp = avail > 1 ? avail - 1 : 0;
        if (cp > len) cp = len;
        if (cp) { memcpy(buf + w, msg, cp); w += cp; }
        if (w < cap) buf[w++] = '\n';
        g_ctx->log_flags |= 1;
    }
    g_ctx->log_written = (uint32_t)w;
}

static void py_ret_str_field(uint32_t ptr, uint32_t len) {
    if (!ptr || !len) {
        py_newstr(py_retval(), "");
        return;
    }
    char *dst = py_newstrn(py_retval(), (int)len);
    memcpy(dst, (const void *)(uintptr_t)ptr, len);
}

static bool abi_phase(int argc, py_StackRef argv) {
    (void)argc; (void)argv;
    py_newint(py_retval(), g_ctx ? g_ctx->phase : 1);
    return true;
}
static bool abi_method(int argc, py_StackRef argv) {
    (void)argc; (void)argv;
    py_newint(py_retval(), g_ctx ? g_ctx->method : 0);
    return true;
}
static bool abi_status(int argc, py_StackRef argv) {
    (void)argc; (void)argv;
    py_newint(py_retval(), g_ctx ? g_ctx->status : 0);
    return true;
}
static bool abi_path(int argc, py_StackRef argv) {
    (void)argc; (void)argv;
    if (g_ctx) py_ret_str_field(g_ctx->path_ptr, g_ctx->path_len);
    else py_newstr(py_retval(), "");
    return true;
}
static bool abi_query(int argc, py_StackRef argv) {
    (void)argc; (void)argv;
    if (g_ctx) py_ret_str_field(g_ctx->query_ptr, g_ctx->query_len);
    else py_newstr(py_retval(), "");
    return true;
}
static bool abi_client_ip(int argc, py_StackRef argv) {
    (void)argc; (void)argv;
    if (g_ctx) py_ret_str_field(g_ctx->client_ip_ptr, g_ctx->client_ip_len);
    else py_newstr(py_retval(), "");
    return true;
}
static bool abi_body_bytes(int argc, py_StackRef argv) {
    (void)argc; (void)argv;
    uint32_t len = (g_ctx && g_ctx->body_ptr) ? g_ctx->body_len : 0;
    unsigned char *dst = py_newbytes(py_retval(), (int)len);
    if (len) memcpy(dst, (const void *)(uintptr_t)g_ctx->body_ptr, len);
    return true;
}

static bool abi_env(int argc, py_StackRef argv) {
    if (!g_ctx || !g_ctx->env_buf_ptr || g_ctx->env_buf_len < 4 || argc < 1) {
        py_newnone(py_retval());
        return true;
    }
    int klen = 0;
    const char *key = py_tostrn(py_arg(0), &klen);
    const uint8_t *raw = (const uint8_t *)(uintptr_t)g_ctx->env_buf_ptr;
    uint32_t rlen = g_ctx->env_buf_len;
    uint32_t count = rd_u32(raw);
    for (uint32_t i = 0; i < count; i++) {
        uint32_t off = 4 + i * 16;
        if (off + 16 > rlen) break;
        uint32_t kl = rd_u32(raw + off);
        uint32_t vl = rd_u32(raw + off + 4);
        uint32_t ko = rd_u32(raw + off + 8);
        uint32_t vo = rd_u32(raw + off + 12);
        if ((int)kl == klen && ko + kl <= rlen && memcmp(raw + ko, key, (size_t)klen) == 0) {
            if (vo + vl <= rlen) {
                char *dst = py_newstrn(py_retval(), (int)vl);
                memcpy(dst, raw + vo, vl);
                return true;
            }
            break;
        }
    }
    py_newnone(py_retval());
    return true;
}

static bool abi_log(int argc, py_StackRef argv) {
    if (argc >= 1) {
        int len = 0;
        const char *s = py_tostrn(py_arg(0), &len);
        write_log((const uint8_t *)s, (size_t)len);
    }
    py_newnone(py_retval());
    return true;
}

static bool abi_header_get(int argc, py_StackRef argv) {
    if (!g_ctx || argc < 1) {
        py_newnone(py_retval());
        return true;
    }
    int nlen = 0;
    const char *name = py_tostrn(py_arg(0), &nlen);
    if (g_ctx->header_buf_ptr && g_ctx->header_buf_len >= 8) {
        const uint8_t *raw = (const uint8_t *)(uintptr_t)g_ctx->header_buf_ptr;
        uint32_t rlen = g_ctx->header_buf_len;
        uint32_t count = rd_u32(raw);
        uint32_t tags_aligned = (count + 3u) & ~3u;
        uint32_t entries_off = 8u + tags_aligned;
        for (uint32_t i = 0; i < count; i++) {
            uint32_t eo = entries_off + i * 12u;
            if (eo + 12u > rlen) break;
            uint32_t no = rd_u32(raw + eo);
            uint32_t vo = rd_u32(raw + eo + 4);
            uint16_t nl = rd_u16(raw + eo + 8);
            uint16_t vl = rd_u16(raw + eo + 10);
            if (no + nl <= rlen && vo + vl <= rlen &&
                eq_ascii_icase(raw + no, nl, (const uint8_t *)name, (size_t)nlen)) {
                char *dst = py_newstrn(py_retval(), (int)vl);
                memcpy(dst, raw + vo, vl);
                return true;
            }
        }
        py_newnone(py_retval());
        return true;
    }
    uint8_t buf[4096];
    int32_t n = velda_host_header_get((int32_t)(uintptr_t)name, (int32_t)nlen,
                                      (int32_t)(uintptr_t)buf, (int32_t)sizeof(buf));
    if (n >= 0) {
        char *dst = py_newstrn(py_retval(), (int)n);
        memcpy(dst, buf, (size_t)n);
    } else {
        py_newnone(py_retval());
    }
    return true;
}

static bool abi_header_set(int argc, py_StackRef argv) {
    if (g_ctx && argc >= 2) {
        int kl = 0, vl = 0;
        const char *k = py_tostrn(py_arg(0), &kl);
        const char *v = py_tostrn(py_arg(1), &vl);
        if (g_ctx->header_buf_ptr) {
            uint8_t hdr[5] = { OP_HEADER_SET, (uint8_t)(kl & 0xff), (uint8_t)((kl >> 8) & 0xff),
                               (uint8_t)(vl & 0xff), (uint8_t)((vl >> 8) & 0xff) };
            append_mut(hdr, 5, (const uint8_t *)k, (size_t)kl, (const uint8_t *)v, (size_t)vl);
        } else {
            velda_host_header_set((int32_t)(uintptr_t)k, (int32_t)kl,
                                  (int32_t)(uintptr_t)v, (int32_t)vl);
        }
    }
    py_newnone(py_retval());
    return true;
}

static bool abi_header_del(int argc, py_StackRef argv) {
    if (g_ctx && argc >= 1) {
        int kl = 0;
        const char *k = py_tostrn(py_arg(0), &kl);
        if (g_ctx->header_buf_ptr) {
            uint8_t hdr[3] = { OP_HEADER_DEL, (uint8_t)(kl & 0xff), (uint8_t)((kl >> 8) & 0xff) };
            append_mut(hdr, 3, (const uint8_t *)k, (size_t)kl, NULL, 0);
        } else {
            velda_host_header_del((int32_t)(uintptr_t)k, (int32_t)kl);
        }
    }
    py_newnone(py_retval());
    return true;
}

static const uint8_t *arg_bytes_or_str(py_Ref arg, size_t *out_len) {
    if (py_istype(arg, tp_bytes)) {
        int n = 0;
        unsigned char *b = py_tobytes(arg, &n);
        *out_len = (size_t)n;
        return (const uint8_t *)b;
    }
    int n = 0;
    const char *s = py_tostrn(arg, &n);
    *out_len = (size_t)n;
    return (const uint8_t *)s;
}

static bool abi_respond(int argc, py_StackRef argv) {
    uint32_t status = argc >= 1 ? (uint32_t)py_toint(py_arg(0)) : 200;
    size_t blen = 0;
    const uint8_t *body = argc >= 2 ? arg_bytes_or_str(py_arg(1), &blen) : (const uint8_t *)"";
    uint8_t hdr[7] = { OP_RESPOND,
        (uint8_t)(status & 0xff), (uint8_t)((status >> 8) & 0xff),
        (uint8_t)(blen & 0xff), (uint8_t)((blen >> 8) & 0xff),
        (uint8_t)((blen >> 16) & 0xff), (uint8_t)((blen >> 24) & 0xff) };
    append_mut(hdr, 7, body, blen, NULL, 0);
    py_newint(py_retval(), ACTION_RESPOND);
    return true;
}

static bool abi_reject(int argc, py_StackRef argv) {
    uint32_t status = argc >= 1 ? (uint32_t)py_toint(py_arg(0)) : 403;
    size_t blen = 0;
    const uint8_t *msg = argc >= 2 ? arg_bytes_or_str(py_arg(1), &blen) : (const uint8_t *)"";
    uint8_t hdr[7] = { OP_REJECT,
        (uint8_t)(status & 0xff), (uint8_t)((status >> 8) & 0xff),
        (uint8_t)(blen & 0xff), (uint8_t)((blen >> 8) & 0xff),
        (uint8_t)((blen >> 16) & 0xff), (uint8_t)((blen >> 24) & 0xff) };
    append_mut(hdr, 7, msg, blen, NULL, 0);
    py_newint(py_retval(), ACTION_REJECT);
    return true;
}

static bool abi_etp_lookup(int argc, py_StackRef argv) {
    if (!g_ctx || !g_ctx->etp_buf_ptr || g_ctx->etp_buf_len < 4 || argc < 1) {
        py_newnone(py_retval());
        return true;
    }
    int ilen = 0;
    const char *id = py_tostrn(py_arg(0), &ilen);
    const uint8_t *raw = (const uint8_t *)(uintptr_t)g_ctx->etp_buf_ptr;
    uint32_t rlen = g_ctx->etp_buf_len;
    uint32_t count = rd_u32(raw);
    for (uint32_t i = 0; i < count; i++) {
        uint32_t off = 4u + i * 16u;
        if (off + 16u > rlen) break;
        uint32_t id_off   = rd_u32(raw + off);
        uint16_t id_len   = rd_u16(raw + off + 4);
        uint16_t kind_len = rd_u16(raw + off + 6);
        uint32_t kind_off = rd_u32(raw + off + 8);
        uint16_t bidx     = rd_u16(raw + off + 12);
        if ((int)id_len == ilen && id_off + id_len <= rlen &&
            memcmp(raw + id_off, id, (size_t)ilen) == 0) {
            if (kind_off + kind_len <= rlen) {
                py_ObjectRef tup = py_newtuple(py_retval(), 2);
                py_newint(py_tuple_getitem(tup, 0), bidx);
                char *kd = py_newstrn(py_tuple_getitem(tup, 1), (int)kind_len);
                memcpy(kd, raw + kind_off, kind_len);
                return true;
            }
            break;
        }
    }
    py_newnone(py_retval());
    return true;
}

static bool abi_etp_call(int argc, py_StackRef argv) {
    if (argc < 2) {
        py_newint(py_retval(), -4);
        return true;
    }
    int32_t bidx = (int32_t)py_toint(py_arg(0));
    size_t rlen = 0;
    const uint8_t *req = arg_bytes_or_str(py_arg(1), &rlen);
    uint32_t cap = argc >= 3 ? (uint32_t)py_toint(py_arg(2)) : 65536u;
    if (cap < 256u) cap = 256u;
    if (cap > 524288u) cap = 524288u;

    uint8_t *out = (uint8_t *)malloc(cap);
    if (!out) {
        py_newint(py_retval(), -7);
        return true;
    }
    int32_t rc = velda_host_etp_call(bidx, (int32_t)(uintptr_t)req, (int32_t)rlen,
                                     (int32_t)(uintptr_t)out, (int32_t)cap);
    if (rc < 0) {
        free(out);
        py_newint(py_retval(), rc);
        return true;
    }
    unsigned char *dst = py_newbytes(py_retval(), (int)rc);
    memcpy(dst, out, (size_t)rc);
    free(out);
    return true;
}

static void noop_print(const char *s) { (void)s; }

static void capture_init_exc(void) {
    char *emsg = py_formatexc();
    if (emsg) {
        size_t n = strlen(emsg);
        if (n >= sizeof(g_init_err)) n = sizeof(g_init_err) - 1;
        memcpy(g_init_err, emsg, n);
        g_init_err[n] = 0;
        free(emsg);
    }
    py_clearexc(NULL);
}

__attribute__((constructor))
static void velda_py_init(void) {
    py_initialize();
    py_callbacks()->print = noop_print;

    py_GlobalRef mod = py_newmodule("_velda_abi");
    py_bindfunc(mod, "phase", abi_phase);
    py_bindfunc(mod, "method", abi_method);
    py_bindfunc(mod, "status", abi_status);
    py_bindfunc(mod, "path", abi_path);
    py_bindfunc(mod, "query", abi_query);
    py_bindfunc(mod, "client_ip", abi_client_ip);
    py_bindfunc(mod, "body_bytes", abi_body_bytes);
    py_bindfunc(mod, "env", abi_env);
    py_bindfunc(mod, "log", abi_log);
    py_bindfunc(mod, "header_get", abi_header_get);
    py_bindfunc(mod, "header_set", abi_header_set);
    py_bindfunc(mod, "header_del", abi_header_del);
    py_bindfunc(mod, "respond", abi_respond);
    py_bindfunc(mod, "reject", abi_reject);
    py_bindfunc(mod, "etp_lookup", abi_etp_lookup);
    py_bindfunc(mod, "etp_call", abi_etp_call);

    uint32_t slen = g_velda_script_slot.len;
    if (slen > 0 && slen < VELDA_SCRIPT_CAP) {
        /* QUIRK: script[] sits in read-only rodata; bundler writes sdk\0user\0 or user\0. */
        const char *base = (const char *)g_velda_script_slot.ptr;
        size_t first_len = strlen(base);
        if (first_len < slen) {
            py_GlobalRef velda_mod = py_newmodule("velda");
            if (!py_exec(base, "velda.py", EXEC_MODE, velda_mod)) {
                capture_init_exc();
                return;
            }
            const char *user_src = base + first_len + 1;
            if (!py_exec(user_src, "main.py", EXEC_MODE, NULL)) {
                capture_init_exc();
                return;
            }
        } else {
            if (!py_exec(base, "main.py", EXEC_MODE, NULL)) {
                capture_init_exc();
                return;
            }
        }
    }
}

__attribute__((export_name("velda_arena_ptr")))
int32_t velda_arena_ptr(void) {
    return (int32_t)(uintptr_t)g_velda_mem.arena;
}

__attribute__((export_name("velda_arena_len")))
int32_t velda_arena_len(void) {
    return (int32_t)VELDA_ARENA_LEN;
}

__attribute__((export_name("velda_handle")))
int32_t velda_handle(int32_t ctx_ptr) {
    g_ctx = (CtxHeader *)(uintptr_t)(uint32_t)ctx_ptr;
    int32_t code = ACTION_RESPOND;

    if (g_init_err[0] != 0) {
        size_t mlen = strlen(g_init_err);
        uint8_t hdr[7] = { OP_RESPOND, 244, 1,
            (uint8_t)(mlen & 0xff), (uint8_t)((mlen >> 8) & 0xff),
            (uint8_t)((mlen >> 16) & 0xff), (uint8_t)((mlen >> 24) & 0xff) };
        append_mut(hdr, 7, (const uint8_t *)g_init_err, mlen, NULL, 0);
        g_ctx = NULL;
        return ACTION_RESPOND;
    }

    py_GlobalRef fn = py_getglobal(py_name("__velda_dispatch"));
    if (!fn || !py_callable(fn)) {
        py_GlobalRef vmod = py_getmodule("velda");
        if (vmod) fn = py_getdict(vmod, py_name("__velda_dispatch"));
    }
    if (fn && py_callable(fn)) {
        if (!py_call(fn, 0, NULL)) {
            char *emsg = py_formatexc();
            const char *msg = emsg ? emsg : "python exception";
            size_t mlen = strlen(msg);
            uint8_t hdr[7] = { OP_RESPOND, 244, 1,
                (uint8_t)(mlen & 0xff), (uint8_t)((mlen >> 8) & 0xff),
                (uint8_t)((mlen >> 16) & 0xff), (uint8_t)((mlen >> 24) & 0xff) };
            append_mut(hdr, 7, (const uint8_t *)msg, mlen, NULL, 0);
            if (emsg) free(emsg);
            py_clearexc(NULL);
            code = ACTION_RESPOND;
        } else {
            code = (int32_t)py_toint(py_retval());
        }
    } else {
        const char *msg = "{\"error\":\"__velda_dispatch not defined\"}";
        size_t mlen = strlen(msg);
        uint8_t hdr[7] = { OP_RESPOND, 244, 1,
            (uint8_t)(mlen & 0xff), (uint8_t)((mlen >> 8) & 0xff),
            (uint8_t)((mlen >> 16) & 0xff), (uint8_t)((mlen >> 24) & 0xff) };
        append_mut(hdr, 7, (const uint8_t *)msg, mlen, NULL, 0);
    }

    g_ctx = NULL;
    return code;
}
