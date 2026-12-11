/*
 * velda.h — Single-header C11 / C++20 SDK for Velda Edge Containers & Custom Scripts (ABI v1)
 * Zero dependencies, zero WASI, zero memory.grow.
 */
#ifndef VELDA_SDK_H
#define VELDA_SDK_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifndef VELDA_ARENA_LEN
#define VELDA_ARENA_LEN 131072u
#endif

#ifndef VELDA_SCRATCH_LEN
#define VELDA_SCRATCH_LEN 131072u
#endif

#define VELDA_ACTION_CONTINUE 0
#define VELDA_ACTION_RESPOND  1
#define VELDA_ACTION_REJECT   2

#define VELDA_OP_HEADER_SET 1
#define VELDA_OP_HEADER_DEL 2
#define VELDA_OP_BODY_SET   3
#define VELDA_OP_RESPOND    4
#define VELDA_OP_REJECT     5
#define VELDA_OP_SET_STATUS 6

#define VELDA_VERB_GET         1
#define VELDA_VERB_SET         2
#define VELDA_VERB_DEL         3
#define VELDA_VERB_INCR        4
#define VELDA_VERB_EXPIRE      5
#define VELDA_VERB_HGET        6
#define VELDA_VERB_HSET        7
#define VELDA_VERB_QUERY       10
#define VELDA_VERB_EXEC        11
#define VELDA_VERB_PUBLISH     31
#define VELDA_VERB_INVOKE      40
#define VELDA_VERB_HTTP_GET    41
#define VELDA_VERB_HTTP_POST   42
#define VELDA_VERB_HTTP_PUT    43
#define VELDA_VERB_HTTP_DELETE 44
#define VELDA_VERB_HTTP_PATCH  45
#define VELDA_VERB_RAW         255

#define VELDA_ETP_OK               0
#define VELDA_ETP_NOT_FOUND        1
#define VELDA_ETP_INVALID_REQUEST  2
#define VELDA_ETP_PERMISSION       3
#define VELDA_ETP_TIMEOUT          4
#define VELDA_ETP_BACKEND_ERROR    5
#define VELDA_ETP_UNAVAILABLE      6

#ifdef __wasm__
__attribute__((import_module("velda"), import_name("header_get")))
extern int32_t velda_host_header_get(int32_t np, int32_t nl, int32_t op, int32_t oc);

__attribute__((import_module("velda"), import_name("header_set")))
extern int32_t velda_host_header_set(int32_t np, int32_t nl, int32_t vp, int32_t vl);

__attribute__((import_module("velda"), import_name("header_del")))
extern int32_t velda_host_header_del(int32_t np, int32_t nl);

__attribute__((import_module("velda"), import_name("etp_call")))
extern int32_t velda_host_etp_call(int32_t idx, int32_t rp, int32_t rl, int32_t op, int32_t oc);
#else
static inline int32_t velda_host_header_get(int32_t a, int32_t b, int32_t c, int32_t d) { (void)a;(void)b;(void)c;(void)d; return -2; }
static inline int32_t velda_host_header_set(int32_t a, int32_t b, int32_t c, int32_t d) { (void)a;(void)b;(void)c;(void)d; return -2; }
static inline int32_t velda_host_header_del(int32_t a, int32_t b) { (void)a;(void)b; return -2; }
static inline int32_t velda_host_etp_call(int32_t a, int32_t b, int32_t c, int32_t d, int32_t e) { (void)a;(void)b;(void)c;(void)d;(void)e; return -2; }
#endif

typedef struct {
    const uint8_t *ptr;
    uint32_t len;
} velda_str_t;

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
} velda_ctx_t;

typedef struct {
    uint16_t binding_idx;
    int32_t err; /* 0 = ok, -1 = not bound, -2 = kind mismatch */
} velda_etp_t;

typedef struct {
    velda_str_t key;
    velda_str_t val;
} velda_kv_t;

typedef struct {
    uint16_t status;
    uint16_t flags;
    velda_str_t body;
    int32_t host_err;
} velda_etp_resp_t;

static uint8_t g_velda_arena[VELDA_ARENA_LEN];
static uint8_t g_velda_scratch[VELDA_SCRATCH_LEN];
static uint32_t g_velda_scratch_pos = 0;
static velda_ctx_t *g_velda_ctx = NULL;

static inline uint32_t velda_strlen(const char *s) {
    uint32_t n = 0;
    while (s && s[n]) n++;
    return n;
}

static inline velda_str_t velda_cstr(const char *s) {
    velda_str_t r = { (const uint8_t *)s, velda_strlen(s) };
    return r;
}

static inline void velda_memcpy(void *dst, const void *src, uint32_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    for (uint32_t i = 0; i < n; i++) d[i] = s[i];
}

static inline int velda_memeq(const uint8_t *a, const uint8_t *b, uint32_t n) {
    for (uint32_t i = 0; i < n; i++) {
        if (a[i] != b[i]) return 0;
    }
    return 1;
}

static inline int velda_str_eq_icase(velda_str_t a, velda_str_t b) {
    if (a.len != b.len) return 0;
    for (uint32_t i = 0; i < a.len; i++) {
        uint8_t ca = a.ptr[i], cb = b.ptr[i];
        if (ca >= 'A' && ca <= 'Z') ca += 32;
        if (cb >= 'A' && cb <= 'Z') cb += 32;
        if (ca != cb) return 0;
    }
    return 1;
}

static inline uint16_t velda_rd16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static inline uint32_t velda_rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static inline void velda_wr16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xff); p[1] = (uint8_t)((v >> 8) & 0xff);
}

static inline void velda_wr32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xff); p[1] = (uint8_t)((v >> 8) & 0xff);
    p[2] = (uint8_t)((v >> 16) & 0xff); p[3] = (uint8_t)((v >> 24) & 0xff);
}

static inline uint8_t *velda_alloc(uint32_t n) {
    uint32_t pos = (g_velda_scratch_pos + 7u) & ~7u;
    if (pos + n > VELDA_SCRATCH_LEN) return NULL;
    g_velda_scratch_pos = pos + n;
    return g_velda_scratch + pos;
}

static inline const char *velda_method_name(uint32_t m) {
    switch (m) {
        case 1: return "GET";
        case 2: return "POST";
        case 3: return "PUT";
        case 4: return "DELETE";
        case 5: return "HEAD";
        case 6: return "OPTIONS";
        case 7: return "PATCH";
        default: return "UNKNOWN";
    }
}

static inline velda_str_t velda_req_path(const velda_ctx_t *ctx) {
    velda_str_t s = { (const uint8_t *)(uintptr_t)ctx->path_ptr, ctx->path_len };
    return s;
}

static inline velda_str_t velda_req_query(const velda_ctx_t *ctx) {
    velda_str_t s = { (const uint8_t *)(uintptr_t)ctx->query_ptr, ctx->query_len };
    return s;
}

static inline velda_str_t velda_req_client_ip(const velda_ctx_t *ctx) {
    velda_str_t s = { (const uint8_t *)(uintptr_t)ctx->client_ip_ptr, ctx->client_ip_len };
    return s;
}

static inline velda_str_t velda_req_body(const velda_ctx_t *ctx) {
    velda_str_t s = { (const uint8_t *)(uintptr_t)ctx->body_ptr, ctx->body_len };
    return s;
}

static inline int velda_env(const velda_ctx_t *ctx, const char *key, velda_str_t *out) {
    if (!ctx || !ctx->env_buf_ptr || ctx->env_buf_len < 4) return 0;
    const uint8_t *raw = (const uint8_t *)(uintptr_t)ctx->env_buf_ptr;
    uint32_t rlen = ctx->env_buf_len;
    uint32_t count = velda_rd32(raw);
    uint32_t klen = velda_strlen(key);
    for (uint32_t i = 0; i < count; i++) {
        uint32_t off = 4u + i * 16u;
        if (off + 16u > rlen) break;
        uint32_t kl = velda_rd32(raw + off);
        uint32_t vl = velda_rd32(raw + off + 4);
        uint32_t ko = velda_rd32(raw + off + 8);
        uint32_t vo = velda_rd32(raw + off + 12);
        if (kl == klen && ko + kl <= rlen && velda_memeq(raw + ko, (const uint8_t *)key, klen)) {
            if (vo + vl <= rlen) {
                out->ptr = raw + vo;
                out->len = vl;
                return 1;
            }
            return 0;
        }
    }
    return 0;
}

static inline void velda_log(velda_ctx_t *ctx, const uint8_t *msg, uint32_t len) {
    if (!ctx || !ctx->log_buf_ptr || !ctx->log_buf_cap) return;
    uint32_t cap = ctx->log_buf_cap;
    uint32_t w = ctx->log_written < cap ? ctx->log_written : cap;
    uint32_t avail = cap - w;
    if (avail == 0) { ctx->log_flags |= 1u; return; }
    uint8_t *buf = (uint8_t *)(uintptr_t)ctx->log_buf_ptr;
    if (len + 1u <= avail) {
        velda_memcpy(buf + w, msg, len);
        w += len;
        buf[w++] = '\n';
    } else {
        uint32_t cp = avail > 1u ? avail - 1u : 0u;
        if (cp > len) cp = len;
        if (cp) { velda_memcpy(buf + w, msg, cp); w += cp; }
        if (w < cap) buf[w++] = '\n';
        ctx->log_flags |= 1u;
    }
    ctx->log_written = w;
}

static inline int velda_append_mut(velda_ctx_t *ctx, const uint8_t *a, uint32_t al,
                                   const uint8_t *b, uint32_t bl, const uint8_t *c, uint32_t cl) {
    if (!ctx || !ctx->mut_log_ptr) return 0;
    uint32_t total = al + bl + cl;
    if (ctx->mut_log_len + total > ctx->mut_log_cap) return 0;
    uint8_t *dst = (uint8_t *)(uintptr_t)ctx->mut_log_ptr + ctx->mut_log_len;
    if (al) { velda_memcpy(dst, a, al); dst += al; }
    if (bl) { velda_memcpy(dst, b, bl); dst += bl; }
    if (cl) { velda_memcpy(dst, c, cl); }
    ctx->mut_log_len += total;
    return 1;
}

static inline int velda_header_get(const velda_ctx_t *ctx, const char *name, velda_str_t *out) {
    velda_str_t target = velda_cstr(name);
    if (ctx->header_buf_ptr && ctx->header_buf_len >= 8) {
        const uint8_t *raw = (const uint8_t *)(uintptr_t)ctx->header_buf_ptr;
        uint32_t rlen = ctx->header_buf_len;
        uint32_t count = velda_rd32(raw);
        uint32_t entries_off = 8u + ((count + 3u) & ~3u);
        for (uint32_t i = 0; i < count; i++) {
            uint32_t eo = entries_off + i * 12u;
            if (eo + 12u > rlen) break;
            uint32_t no = velda_rd32(raw + eo);
            uint32_t vo = velda_rd32(raw + eo + 4);
            uint16_t nl = velda_rd16(raw + eo + 8);
            uint16_t vl = velda_rd16(raw + eo + 10);
            velda_str_t cur = { raw + no, nl };
            if (no + nl <= rlen && vo + vl <= rlen && velda_str_eq_icase(cur, target)) {
                out->ptr = raw + vo;
                out->len = vl;
                return 1;
            }
        }
        return 0;
    }
    uint8_t *buf = velda_alloc(4096);
    if (!buf) return 0;
    int32_t n = velda_host_header_get((int32_t)(uintptr_t)target.ptr, (int32_t)target.len,
                                      (int32_t)(uintptr_t)buf, 4096);
    if (n < 0) return 0;
    out->ptr = buf;
    out->len = (uint32_t)n;
    return 1;
}

static inline void velda_header_set(velda_ctx_t *ctx, const char *name, const char *val) {
    uint32_t kl = velda_strlen(name), vl = velda_strlen(val);
    if (ctx->header_buf_ptr) {
        uint8_t hdr[5] = { VELDA_OP_HEADER_SET, 0, 0, 0, 0 };
        velda_wr16(hdr + 1, (uint16_t)kl);
        velda_wr16(hdr + 3, (uint16_t)vl);
        velda_append_mut(ctx, hdr, 5, (const uint8_t *)name, kl, (const uint8_t *)val, vl);
    } else {
        velda_host_header_set((int32_t)(uintptr_t)name, (int32_t)kl,
                              (int32_t)(uintptr_t)val, (int32_t)vl);
    }
}

static inline void velda_header_del(velda_ctx_t *ctx, const char *name) {
    uint32_t kl = velda_strlen(name);
    if (ctx->header_buf_ptr) {
        uint8_t hdr[3] = { VELDA_OP_HEADER_DEL, 0, 0 };
        velda_wr16(hdr + 1, (uint16_t)kl);
        velda_append_mut(ctx, hdr, 3, (const uint8_t *)name, kl, NULL, 0);
    } else {
        velda_host_header_del((int32_t)(uintptr_t)name, (int32_t)kl);
    }
}

static inline int32_t velda_respond(velda_ctx_t *ctx, uint16_t status, const uint8_t *body, uint32_t len) {
    uint8_t hdr[7] = { VELDA_OP_RESPOND, 0, 0, 0, 0, 0, 0 };
    velda_wr16(hdr + 1, status);
    velda_wr32(hdr + 3, len);
    velda_append_mut(ctx, hdr, 7, body, len, NULL, 0);
    return VELDA_ACTION_RESPOND;
}

static inline int32_t velda_reject(velda_ctx_t *ctx, uint16_t status, const char *msg) {
    uint32_t len = velda_strlen(msg);
    uint8_t hdr[7] = { VELDA_OP_REJECT, 0, 0, 0, 0, 0, 0 };
    velda_wr16(hdr + 1, status);
    velda_wr32(hdr + 3, len);
    velda_append_mut(ctx, hdr, 7, (const uint8_t *)msg, len, NULL, 0);
    return VELDA_ACTION_REJECT;
}

static inline velda_etp_t velda_connect_kind(const velda_ctx_t *ctx, const char *etp_id, const char *expected_kind) {
    velda_etp_t res = { 0, -1 };
    if (!ctx || !ctx->etp_buf_ptr || ctx->etp_buf_len < 4) return res;
    const uint8_t *raw = (const uint8_t *)(uintptr_t)ctx->etp_buf_ptr;
    uint32_t rlen = ctx->etp_buf_len;
    uint32_t count = velda_rd32(raw);
    uint32_t ilen = velda_strlen(etp_id);
    uint32_t klen = velda_strlen(expected_kind);
    for (uint32_t i = 0; i < count; i++) {
        uint32_t off = 4u + i * 16u;
        if (off + 16u > rlen) break;
        uint32_t id_off   = velda_rd32(raw + off);
        uint16_t id_len   = velda_rd16(raw + off + 4);
        uint16_t kind_len = velda_rd16(raw + off + 6);
        uint32_t kind_off = velda_rd32(raw + off + 8);
        uint16_t bidx     = velda_rd16(raw + off + 12);
        if (id_len == ilen && id_off + id_len <= rlen &&
            velda_memeq(raw + id_off, (const uint8_t *)etp_id, ilen)) {
            if (kind_len == klen && kind_off + kind_len <= rlen &&
                velda_memeq(raw + kind_off, (const uint8_t *)expected_kind, klen)) {
                res.binding_idx = bidx;
                res.err = 0;
            } else {
                res.err = -2;
            }
            return res;
        }
    }
    return res;
}

static inline velda_etp_t velda_connect_postgres(const velda_ctx_t *c, const char *id) { return velda_connect_kind(c, id, "postgres"); }
static inline velda_etp_t velda_connect_redis(const velda_ctx_t *c, const char *id) { return velda_connect_kind(c, id, "redis"); }
static inline velda_etp_t velda_connect_valkey(const velda_ctx_t *c, const char *id) { return velda_connect_kind(c, id, "valkey"); }
static inline velda_etp_t velda_connect_dragonfly(const velda_ctx_t *c, const char *id) { return velda_connect_kind(c, id, "dragonfly"); }
static inline velda_etp_t velda_connect_aws_elasticache(const velda_ctx_t *c, const char *id) { return velda_connect_kind(c, id, "aws_elasticache"); }
static inline velda_etp_t velda_connect_gcp_memorystore(const velda_ctx_t *c, const char *id) { return velda_connect_kind(c, id, "gcp_memorystore"); }
static inline velda_etp_t velda_connect_memcached(const velda_ctx_t *c, const char *id) { return velda_connect_kind(c, id, "memcached"); }
static inline velda_etp_t velda_connect_clickhouse(const velda_ctx_t *c, const char *id) { return velda_connect_kind(c, id, "clickhouse"); }
static inline velda_etp_t velda_connect_nats(const velda_ctx_t *c, const char *id) { return velda_connect_kind(c, id, "nats"); }
static inline velda_etp_t velda_connect_http_faas(const velda_ctx_t *c, const char *id) { return velda_connect_kind(c, id, "http_faas"); }
static inline velda_etp_t velda_connect_vault(const velda_ctx_t *c, const char *id) { return velda_connect_kind(c, id, "vault"); }

static inline velda_etp_resp_t velda_etp_invoke(
    velda_etp_t etp, uint16_t verb, velda_str_t target,
    const velda_kv_t *meta, uint32_t meta_count, velda_str_t body, uint32_t out_cap
) {
    velda_etp_resp_t resp = { 0, 0, { NULL, 0 }, 0 };
    if (etp.err != 0) { resp.host_err = etp.err; return resp; }
    uint32_t meta_bytes = 0;
    for (uint32_t i = 0; i < meta_count; i++) meta_bytes += 6u + meta[i].key.len + meta[i].val.len;
    uint32_t req_len = 16u + target.len + meta_bytes + body.len;
    uint8_t *req = velda_alloc(req_len);
    if (!req) { resp.host_err = -7; return resp; }
    velda_wr16(req + 0, verb);
    velda_wr16(req + 2, 0);
    velda_wr32(req + 4, target.len);
    velda_wr32(req + 8, meta_count);
    velda_wr32(req + 12, body.len);
    uint32_t cur = 16u;
    if (target.len) { velda_memcpy(req + cur, target.ptr, target.len); cur += target.len; }
    for (uint32_t i = 0; i < meta_count; i++) {
        velda_wr16(req + cur, (uint16_t)meta[i].key.len);
        velda_wr32(req + cur + 2, meta[i].val.len);
        cur += 6u;
        velda_memcpy(req + cur, meta[i].key.ptr, meta[i].key.len); cur += meta[i].key.len;
        velda_memcpy(req + cur, meta[i].val.ptr, meta[i].val.len); cur += meta[i].val.len;
    }
    if (body.len) velda_memcpy(req + cur, body.ptr, body.len);

    if (out_cap < 256u) out_cap = 256u;
    uint8_t *out = velda_alloc(out_cap);
    if (!out) { resp.host_err = -7; return resp; }

    int32_t rc = velda_host_etp_call((int32_t)etp.binding_idx, (int32_t)(uintptr_t)req,
                                     (int32_t)req_len, (int32_t)(uintptr_t)out, (int32_t)out_cap);
    if (rc < 12) { resp.host_err = rc < 0 ? rc : -7; return resp; }

    resp.status = velda_rd16(out + 0);
    resp.flags = velda_rd16(out + 2);
    uint32_t mcnt = velda_rd32(out + 4);
    uint32_t blen = velda_rd32(out + 8);
    uint32_t pos = 12u;
    for (uint32_t i = 0; i < mcnt && pos + 6u <= (uint32_t)rc; i++) {
        uint16_t kl = velda_rd16(out + pos);
        uint32_t vl = velda_rd32(out + pos + 2);
        pos += 6u + kl + vl;
    }
    if (pos + blen <= (uint32_t)rc) {
        resp.body.ptr = out + pos;
        resp.body.len = blen;
    }
    return resp;
}

/* Entrypoint macros */
#define VELDA_DEFINE_HANDLER(fn_name)                                       \
    __attribute__((export_name("velda_arena_ptr")))                         \
    int32_t velda_arena_ptr(void) { return (int32_t)(uintptr_t)g_velda_arena; } \
    __attribute__((export_name("velda_arena_len")))                         \
    int32_t velda_arena_len(void) { return (int32_t)VELDA_ARENA_LEN; }      \
    __attribute__((export_name("velda_handle")))                            \
    int32_t velda_handle(int32_t ctx_ptr) {                                 \
        g_velda_scratch_pos = 0;                                            \
        g_velda_ctx = (velda_ctx_t *)(uintptr_t)(uint32_t)ctx_ptr;          \
        int32_t rc = fn_name(g_velda_ctx);                                  \
        g_velda_ctx = NULL;                                                 \
        g_velda_scratch_pos = 0;                                            \
        return rc;                                                          \
    }

#ifdef __cplusplus
}
#endif
#endif /* VELDA_SDK_H */
