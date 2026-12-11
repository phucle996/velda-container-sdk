#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "quickjs.h"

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

/*
 * Keeping script[] strictly before arena[] guarantees that active data segments
 * patched into script[] always finish <= velda_arena_ptr() (rodata invariant).
 */
static struct {
    uint8_t script[VELDA_SCRIPT_CAP];
    uint8_t arena[VELDA_ARENA_LEN];
} g_velda_mem;

typedef struct {
    uint8_t  magic[8];
    const uint8_t *ptr;
    uint32_t cap;
    uint32_t len;
} VeldaScriptSlot;

__attribute__((used))
volatile VeldaScriptSlot g_velda_script_slot = {
    { 'V', 'L', 'D', 'J', 'S', '0', '0', '1' },
    g_velda_mem.script,
    VELDA_SCRIPT_CAP,
    0
};

static CtxHeader *g_ctx = NULL;
static JSRuntime *g_rt  = NULL;
static JSContext *g_js  = NULL;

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

/* --- JS native bindings --- */

static JSValue js_phase(JSContext *ctx, JSValue this_val, int argc, JSValue *argv) {
    (void)this_val; (void)argc; (void)argv;
    return JS_NewUint32(ctx, g_ctx ? g_ctx->phase : 1);
}
static JSValue js_method(JSContext *ctx, JSValue this_val, int argc, JSValue *argv) {
    (void)this_val; (void)argc; (void)argv;
    return JS_NewUint32(ctx, g_ctx ? g_ctx->method : 0);
}
static JSValue js_status(JSContext *ctx, JSValue this_val, int argc, JSValue *argv) {
    (void)this_val; (void)argc; (void)argv;
    return JS_NewUint32(ctx, g_ctx ? g_ctx->status : 0);
}
static JSValue js_str_field(JSContext *ctx, uint32_t ptr, uint32_t len) {
    if (!ptr || !len) return JS_NewStringLen(ctx, "", 0);
    return JS_NewStringLen(ctx, (const char *)(uintptr_t)ptr, len);
}
static JSValue js_path(JSContext *ctx, JSValue this_val, int argc, JSValue *argv) {
    (void)this_val; (void)argc; (void)argv;
    return g_ctx ? js_str_field(ctx, g_ctx->path_ptr, g_ctx->path_len) : JS_NewString(ctx, "");
}
static JSValue js_query(JSContext *ctx, JSValue this_val, int argc, JSValue *argv) {
    (void)this_val; (void)argc; (void)argv;
    return g_ctx ? js_str_field(ctx, g_ctx->query_ptr, g_ctx->query_len) : JS_NewString(ctx, "");
}
static JSValue js_client_ip(JSContext *ctx, JSValue this_val, int argc, JSValue *argv) {
    (void)this_val; (void)argc; (void)argv;
    return g_ctx ? js_str_field(ctx, g_ctx->client_ip_ptr, g_ctx->client_ip_len) : JS_NewString(ctx, "");
}
static JSValue js_body_bytes(JSContext *ctx, JSValue this_val, int argc, JSValue *argv) {
    (void)this_val; (void)argc; (void)argv;
    if (!g_ctx || !g_ctx->body_ptr || !g_ctx->body_len) {
        return JS_NewUint8ArrayCopy(ctx, (const uint8_t *)"", 0);
    }
    return JS_NewUint8ArrayCopy(ctx, (const uint8_t *)(uintptr_t)g_ctx->body_ptr, g_ctx->body_len);
}

static JSValue js_env(JSContext *ctx, JSValue this_val, int argc, JSValue *argv) {
    (void)this_val;
    if (!g_ctx || !g_ctx->env_buf_ptr || g_ctx->env_buf_len < 4 || argc < 1) return JS_NULL;
    size_t klen = 0;
    const char *key = JS_ToCStringLen(ctx, &klen, argv[0]);
    if (!key) return JS_NULL;
    const uint8_t *raw = (const uint8_t *)(uintptr_t)g_ctx->env_buf_ptr;
    uint32_t rlen = g_ctx->env_buf_len;
    uint32_t count = rd_u32(raw);
    JSValue ret = JS_NULL;
    for (uint32_t i = 0; i < count; i++) {
        uint32_t off = 4 + i * 16;
        if (off + 16 > rlen) break;
        uint32_t kl = rd_u32(raw + off);
        uint32_t vl = rd_u32(raw + off + 4);
        uint32_t ko = rd_u32(raw + off + 8);
        uint32_t vo = rd_u32(raw + off + 12);
        if (kl == klen && ko + kl <= rlen && memcmp(raw + ko, key, klen) == 0) {
            if (vo + vl <= rlen) ret = JS_NewStringLen(ctx, (const char *)(raw + vo), vl);
            break;
        }
    }
    JS_FreeCString(ctx, key);
    return ret;
}

static JSValue js_log(JSContext *ctx, JSValue this_val, int argc, JSValue *argv) {
    (void)this_val;
    if (argc < 1) return JS_UNDEFINED;
    size_t len = 0;
    const char *s = JS_ToCStringLen(ctx, &len, argv[0]);
    if (s) {
        write_log((const uint8_t *)s, len);
        JS_FreeCString(ctx, s);
    }
    return JS_UNDEFINED;
}

static JSValue js_header_get(JSContext *ctx, JSValue this_val, int argc, JSValue *argv) {
    (void)this_val;
    if (!g_ctx || argc < 1) return JS_NULL;
    size_t nlen = 0;
    const char *name = JS_ToCStringLen(ctx, &nlen, argv[0]);
    if (!name) return JS_NULL;
    JSValue ret = JS_NULL;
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
                eq_ascii_icase(raw + no, nl, (const uint8_t *)name, nlen)) {
                ret = JS_NewStringLen(ctx, (const char *)(raw + vo), vl);
                break;
            }
        }
    } else {
        uint8_t buf[4096];
        int32_t n = velda_host_header_get((int32_t)(uintptr_t)name, (int32_t)nlen,
                                          (int32_t)(uintptr_t)buf, (int32_t)sizeof(buf));
        if (n >= 0) ret = JS_NewStringLen(ctx, (const char *)buf, (size_t)n);
    }
    JS_FreeCString(ctx, name);
    return ret;
}

static JSValue js_header_set(JSContext *ctx, JSValue this_val, int argc, JSValue *argv) {
    (void)this_val;
    if (!g_ctx || argc < 2) return JS_UNDEFINED;
    size_t kl = 0, vl = 0;
    const char *k = JS_ToCStringLen(ctx, &kl, argv[0]);
    const char *v = JS_ToCStringLen(ctx, &vl, argv[1]);
    if (k && v) {
        if (g_ctx->header_buf_ptr) {
            uint8_t hdr[5];
            hdr[0] = OP_HEADER_SET;
            hdr[1] = (uint8_t)(kl & 0xff); hdr[2] = (uint8_t)((kl >> 8) & 0xff);
            hdr[3] = (uint8_t)(vl & 0xff); hdr[4] = (uint8_t)((vl >> 8) & 0xff);
            append_mut(hdr, 5, (const uint8_t *)k, kl, (const uint8_t *)v, vl);
        } else {
            velda_host_header_set((int32_t)(uintptr_t)k, (int32_t)kl,
                                  (int32_t)(uintptr_t)v, (int32_t)vl);
        }
    }
    if (k) JS_FreeCString(ctx, k);
    if (v) JS_FreeCString(ctx, v);
    return JS_UNDEFINED;
}

static JSValue js_header_del(JSContext *ctx, JSValue this_val, int argc, JSValue *argv) {
    (void)this_val;
    if (!g_ctx || argc < 1) return JS_UNDEFINED;
    size_t kl = 0;
    const char *k = JS_ToCStringLen(ctx, &kl, argv[0]);
    if (k) {
        if (g_ctx->header_buf_ptr) {
            uint8_t hdr[3];
            hdr[0] = OP_HEADER_DEL;
            hdr[1] = (uint8_t)(kl & 0xff); hdr[2] = (uint8_t)((kl >> 8) & 0xff);
            append_mut(hdr, 3, (const uint8_t *)k, kl, NULL, 0);
        } else {
            velda_host_header_del((int32_t)(uintptr_t)k, (int32_t)kl);
        }
        JS_FreeCString(ctx, k);
    }
    return JS_UNDEFINED;
}

static const uint8_t *get_bytes_arg(JSContext *ctx, JSValue val, size_t *out_len, const char **free_str) {
    *free_str = NULL;
    size_t len = 0;
    uint8_t *buf = JS_GetUint8Array(ctx, &len, val);
    if (buf) {
        *out_len = len;
        return buf;
    }
    const char *s = JS_ToCStringLen(ctx, &len, val);
    if (s) {
        *free_str = s;
        *out_len = len;
        return (const uint8_t *)s;
    }
    *out_len = 0;
    return (const uint8_t *)"";
}

static JSValue js_respond(JSContext *ctx, JSValue this_val, int argc, JSValue *argv) {
    (void)this_val;
    uint32_t status = 200;
    if (argc >= 1) JS_ToUint32(ctx, &status, argv[0]);
    size_t blen = 0;
    const char *fs = NULL;
    const uint8_t *body = argc >= 2 ? get_bytes_arg(ctx, argv[1], &blen, &fs) : (const uint8_t *)"";
    uint8_t hdr[7];
    hdr[0] = OP_RESPOND;
    hdr[1] = (uint8_t)(status & 0xff); hdr[2] = (uint8_t)((status >> 8) & 0xff);
    hdr[3] = (uint8_t)(blen & 0xff);   hdr[4] = (uint8_t)((blen >> 8) & 0xff);
    hdr[5] = (uint8_t)((blen >> 16) & 0xff); hdr[6] = (uint8_t)((blen >> 24) & 0xff);
    append_mut(hdr, 7, body, blen, NULL, 0);
    if (fs) JS_FreeCString(ctx, fs);
    return JS_NewInt32(ctx, ACTION_RESPOND);
}

static JSValue js_reject(JSContext *ctx, JSValue this_val, int argc, JSValue *argv) {
    (void)this_val;
    uint32_t status = 403;
    if (argc >= 1) JS_ToUint32(ctx, &status, argv[0]);
    size_t blen = 0;
    const char *fs = NULL;
    const uint8_t *msg = argc >= 2 ? get_bytes_arg(ctx, argv[1], &blen, &fs) : (const uint8_t *)"";
    uint8_t hdr[7];
    hdr[0] = OP_REJECT;
    hdr[1] = (uint8_t)(status & 0xff); hdr[2] = (uint8_t)((status >> 8) & 0xff);
    hdr[3] = (uint8_t)(blen & 0xff);   hdr[4] = (uint8_t)((blen >> 8) & 0xff);
    hdr[5] = (uint8_t)((blen >> 16) & 0xff); hdr[6] = (uint8_t)((blen >> 24) & 0xff);
    append_mut(hdr, 7, msg, blen, NULL, 0);
    if (fs) JS_FreeCString(ctx, fs);
    return JS_NewInt32(ctx, ACTION_REJECT);
}

static JSValue js_etp_lookup(JSContext *ctx, JSValue this_val, int argc, JSValue *argv) {
    (void)this_val;
    if (!g_ctx || !g_ctx->etp_buf_ptr || g_ctx->etp_buf_len < 4 || argc < 1) return JS_NULL;
    size_t ilen = 0;
    const char *id = JS_ToCStringLen(ctx, &ilen, argv[0]);
    if (!id) return JS_NULL;
    const uint8_t *raw = (const uint8_t *)(uintptr_t)g_ctx->etp_buf_ptr;
    uint32_t rlen = g_ctx->etp_buf_len;
    uint32_t count = rd_u32(raw);
    JSValue ret = JS_NULL;
    for (uint32_t i = 0; i < count; i++) {
        uint32_t off = 4u + i * 16u;
        if (off + 16u > rlen) break;
        uint32_t id_off   = rd_u32(raw + off);
        uint16_t id_len   = rd_u16(raw + off + 4);
        uint16_t kind_len = rd_u16(raw + off + 6);
        uint32_t kind_off = rd_u32(raw + off + 8);
        uint16_t bidx     = rd_u16(raw + off + 12);
        if (id_len == ilen && id_off + id_len <= rlen && memcmp(raw + id_off, id, ilen) == 0) {
            if (kind_off + kind_len <= rlen) {
                ret = JS_NewObject(ctx);
                JS_SetPropertyStr(ctx, ret, "bindingIdx", JS_NewUint32(ctx, bidx));
                JS_SetPropertyStr(ctx, ret, "kind",
                                  JS_NewStringLen(ctx, (const char *)(raw + kind_off), kind_len));
            }
            break;
        }
    }
    JS_FreeCString(ctx, id);
    return ret;
}

static JSValue js_etp_call(JSContext *ctx, JSValue this_val, int argc, JSValue *argv) {
    (void)this_val;
    if (argc < 2) return JS_NewInt32(ctx, -4);
    uint32_t bidx = 0;
    JS_ToUint32(ctx, &bidx, argv[0]);
    size_t rlen = 0;
    const char *fs = NULL;
    const uint8_t *req = get_bytes_arg(ctx, argv[1], &rlen, &fs);
    uint32_t cap = 65536;
    if (argc >= 3) JS_ToUint32(ctx, &cap, argv[2]);
    if (cap < 256) cap = 256;
    if (cap > 524288) cap = 524288;

    uint8_t *out = (uint8_t *)js_malloc(ctx, cap);
    if (!out) {
        if (fs) JS_FreeCString(ctx, fs);
        return JS_NewInt32(ctx, -7);
    }
    int32_t rc = velda_host_etp_call((int32_t)bidx, (int32_t)(uintptr_t)req, (int32_t)rlen,
                                     (int32_t)(uintptr_t)out, (int32_t)cap);
    if (fs) JS_FreeCString(ctx, fs);
    if (rc < 0) {
        js_free(ctx, out);
        return JS_NewInt32(ctx, rc);
    }
    JSValue arr = JS_NewUint8ArrayCopy(ctx, out, (size_t)rc);
    js_free(ctx, out);
    return arr;
}

static const JSCFunctionListEntry k_velda_abi_funcs[] = {
    JS_CFUNC_DEF("phase", 0, js_phase),
    JS_CFUNC_DEF("method", 0, js_method),
    JS_CFUNC_DEF("status", 0, js_status),
    JS_CFUNC_DEF("path", 0, js_path),
    JS_CFUNC_DEF("query", 0, js_query),
    JS_CFUNC_DEF("clientIp", 0, js_client_ip),
    JS_CFUNC_DEF("bodyBytes", 0, js_body_bytes),
    JS_CFUNC_DEF("env", 1, js_env),
    JS_CFUNC_DEF("log", 1, js_log),
    JS_CFUNC_DEF("headerGet", 1, js_header_get),
    JS_CFUNC_DEF("headerSet", 2, js_header_set),
    JS_CFUNC_DEF("headerDel", 1, js_header_del),
    JS_CFUNC_DEF("respond", 2, js_respond),
    JS_CFUNC_DEF("reject", 2, js_reject),
    JS_CFUNC_DEF("etpLookup", 1, js_etp_lookup),
    JS_CFUNC_DEF("etpCall", 3, js_etp_call),
};

__attribute__((constructor))
static void velda_js_init(void) {
    g_rt = JS_NewRuntime();
    if (!g_rt) __builtin_trap();
    JS_SetMaxStackSize(g_rt, 0);
    g_js = JS_NewContext(g_rt);
    if (!g_js) __builtin_trap();

    JSValue global = JS_GetGlobalObject(g_js);
    JSValue abi = JS_NewObject(g_js);
    JS_SetPropertyFunctionList(g_js, abi, k_velda_abi_funcs,
                               sizeof(k_velda_abi_funcs) / sizeof(k_velda_abi_funcs[0]));
    JS_SetPropertyStr(g_js, global, "__velda_abi", abi);
    JS_FreeValue(g_js, global);

    uint32_t slen = g_velda_script_slot.len;
    if (slen > 0 && slen < VELDA_SCRIPT_CAP) {
        /* QUIRK: script[] sits in read-only rodata; bundler appends trailing NUL byte. */
        JSValue val = JS_Eval(g_js, (const char *)g_velda_script_slot.ptr, slen,
                              "bundle.js", JS_EVAL_TYPE_GLOBAL);
        JS_FreeValue(g_js, val);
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

    JSValue global = JS_GetGlobalObject(g_js);
    JSValue fn = JS_GetPropertyStr(g_js, global, "__velda_dispatch");
    if (JS_IsFunction(g_js, fn)) {
        JSValue res = JS_Call(g_js, fn, global, 0, NULL);
        if (JS_IsException(res)) {
            JSValue exc = JS_GetException(g_js);
            const char *emsg = JS_ToCString(g_js, exc);
            const char *msg = emsg ? emsg : "js exception";
            size_t mlen = strlen(msg);
            uint8_t hdr[7] = { OP_RESPOND, 244, 1,
                (uint8_t)(mlen & 0xff), (uint8_t)((mlen >> 8) & 0xff),
                (uint8_t)((mlen >> 16) & 0xff), (uint8_t)((mlen >> 24) & 0xff) };
            append_mut(hdr, 7, (const uint8_t *)msg, mlen, NULL, 0);
            if (emsg) JS_FreeCString(g_js, emsg);
            JS_FreeValue(g_js, exc);
            code = ACTION_RESPOND;
        } else {
            int32_t out = ACTION_RESPOND;
            JS_ToInt32(g_js, &out, res);
            code = out;
        }
        JS_FreeValue(g_js, res);
    } else {
        const char *msg = "{\"error\":\"__velda_dispatch not defined\"}";
        size_t mlen = strlen(msg);
        uint8_t hdr[7] = { OP_RESPOND, 244, 1,
            (uint8_t)(mlen & 0xff), (uint8_t)((mlen >> 8) & 0xff),
            (uint8_t)((mlen >> 16) & 0xff), (uint8_t)((mlen >> 24) & 0xff) };
        append_mut(hdr, 7, (const uint8_t *)msg, mlen, NULL, 0);
    }
    JS_FreeValue(g_js, fn);
    JS_FreeValue(g_js, global);
    g_ctx = NULL;
    return code;
}
