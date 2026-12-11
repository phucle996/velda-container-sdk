#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"

#define VELDA_SCRIPT_CAP 131072u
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
    uint32_t phase, method, status;
    uint32_t path_ptr, path_len;
    uint32_t query_ptr, query_len;
    uint32_t client_ip_ptr, client_ip_len;
    uint32_t header_buf_ptr, header_buf_len;
    uint32_t body_ptr, body_len;
    uint32_t mut_log_ptr, mut_log_cap, mut_log_len;
    uint32_t log_buf_ptr, log_buf_cap, log_written, log_flags;
    uint32_t env_buf_ptr, env_buf_len;
    uint32_t etp_buf_ptr, etp_buf_len;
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
    { 'V', 'L', 'D', 'L', 'U', 'A', '0', '1' },
    g_velda_mem.script,
    VELDA_SCRIPT_CAP,
    0
};

static CtxHeader *g_ctx = NULL;
static lua_State *g_L = NULL;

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

static int l_phase(lua_State *L) { lua_pushinteger(L, g_ctx ? g_ctx->phase : 1); return 1; }
static int l_method(lua_State *L) { lua_pushinteger(L, g_ctx ? g_ctx->method : 0); return 1; }
static int l_status(lua_State *L) { lua_pushinteger(L, g_ctx ? g_ctx->status : 0); return 1; }
static int l_path(lua_State *L) {
    if (g_ctx && g_ctx->path_ptr) lua_pushlstring(L, (const char *)(uintptr_t)g_ctx->path_ptr, g_ctx->path_len);
    else lua_pushliteral(L, "");
    return 1;
}
static int l_query(lua_State *L) {
    if (g_ctx && g_ctx->query_ptr) lua_pushlstring(L, (const char *)(uintptr_t)g_ctx->query_ptr, g_ctx->query_len);
    else lua_pushliteral(L, "");
    return 1;
}
static int l_client_ip(lua_State *L) {
    if (g_ctx && g_ctx->client_ip_ptr) lua_pushlstring(L, (const char *)(uintptr_t)g_ctx->client_ip_ptr, g_ctx->client_ip_len);
    else lua_pushliteral(L, "");
    return 1;
}
static int l_body(lua_State *L) {
    if (g_ctx && g_ctx->body_ptr) lua_pushlstring(L, (const char *)(uintptr_t)g_ctx->body_ptr, g_ctx->body_len);
    else lua_pushliteral(L, "");
    return 1;
}

static int l_env(lua_State *L) {
    size_t klen = 0;
    const char *key = luaL_checklstring(L, 1, &klen);
    if (!g_ctx || !g_ctx->env_buf_ptr || g_ctx->env_buf_len < 4) { lua_pushnil(L); return 1; }
    const uint8_t *raw = (const uint8_t *)(uintptr_t)g_ctx->env_buf_ptr;
    uint32_t rlen = g_ctx->env_buf_len;
    uint32_t count = rd_u32(raw);
    for (uint32_t i = 0; i < count; i++) {
        uint32_t off = 4 + i * 16;
        if (off + 16 > rlen) break;
        uint32_t kl = rd_u32(raw + off), vl = rd_u32(raw + off + 4);
        uint32_t ko = rd_u32(raw + off + 8), vo = rd_u32(raw + off + 12);
        if (kl == klen && ko + kl <= rlen && memcmp(raw + ko, key, klen) == 0) {
            if (vo + vl <= rlen) { lua_pushlstring(L, (const char *)(raw + vo), vl); return 1; }
            break;
        }
    }
    lua_pushnil(L);
    return 1;
}

static int l_log(lua_State *L) {
    size_t len = 0;
    const char *msg = luaL_checklstring(L, 1, &len);
    if (!g_ctx || !g_ctx->log_buf_ptr || !g_ctx->log_buf_cap) return 0;
    size_t cap = g_ctx->log_buf_cap;
    size_t w = g_ctx->log_written < cap ? g_ctx->log_written : cap;
    size_t avail = cap - w;
    if (avail == 0) { g_ctx->log_flags |= 1; return 0; }
    uint8_t *buf = (uint8_t *)(uintptr_t)g_ctx->log_buf_ptr;
    if (len + 1 <= avail) {
        memcpy(buf + w, msg, len); w += len; buf[w++] = '\n';
    } else {
        size_t cp = avail > 1 ? avail - 1 : 0;
        if (cp > len) cp = len;
        if (cp) { memcpy(buf + w, msg, cp); w += cp; }
        if (w < cap) buf[w++] = '\n';
        g_ctx->log_flags |= 1;
    }
    g_ctx->log_written = (uint32_t)w;
    return 0;
}

static int l_header_get(lua_State *L) {
    size_t nlen = 0;
    const char *name = luaL_checklstring(L, 1, &nlen);
    if (!g_ctx) { lua_pushnil(L); return 1; }
    if (g_ctx->header_buf_ptr && g_ctx->header_buf_len >= 8) {
        const uint8_t *raw = (const uint8_t *)(uintptr_t)g_ctx->header_buf_ptr;
        uint32_t rlen = g_ctx->header_buf_len;
        uint32_t count = rd_u32(raw);
        uint32_t entries_off = 8u + ((count + 3u) & ~3u);
        for (uint32_t i = 0; i < count; i++) {
            uint32_t eo = entries_off + i * 12u;
            if (eo + 12u > rlen) break;
            uint32_t no = rd_u32(raw + eo), vo = rd_u32(raw + eo + 4);
            uint16_t nl = rd_u16(raw + eo + 8), vl = rd_u16(raw + eo + 10);
            if (no + nl <= rlen && vo + vl <= rlen &&
                eq_ascii_icase(raw + no, nl, (const uint8_t *)name, nlen)) {
                lua_pushlstring(L, (const char *)(raw + vo), vl);
                return 1;
            }
        }
        lua_pushnil(L);
        return 1;
    }
    uint8_t buf[4096];
    int32_t n = velda_host_header_get((int32_t)(uintptr_t)name, (int32_t)nlen,
                                      (int32_t)(uintptr_t)buf, (int32_t)sizeof(buf));
    if (n >= 0) lua_pushlstring(L, (const char *)buf, (size_t)n);
    else lua_pushnil(L);
    return 1;
}

static int l_header_set(lua_State *L) {
    size_t kl = 0, vl = 0;
    const char *k = luaL_checklstring(L, 1, &kl);
    const char *v = luaL_checklstring(L, 2, &vl);
    if (!g_ctx) return 0;
    if (g_ctx->header_buf_ptr) {
        uint8_t hdr[5] = { OP_HEADER_SET, (uint8_t)(kl & 0xff), (uint8_t)((kl >> 8) & 0xff),
                           (uint8_t)(vl & 0xff), (uint8_t)((vl >> 8) & 0xff) };
        append_mut(hdr, 5, (const uint8_t *)k, kl, (const uint8_t *)v, vl);
    } else {
        velda_host_header_set((int32_t)(uintptr_t)k, (int32_t)kl,
                              (int32_t)(uintptr_t)v, (int32_t)vl);
    }
    return 0;
}

static int l_header_del(lua_State *L) {
    size_t kl = 0;
    const char *k = luaL_checklstring(L, 1, &kl);
    if (!g_ctx) return 0;
    if (g_ctx->header_buf_ptr) {
        uint8_t hdr[3] = { OP_HEADER_DEL, (uint8_t)(kl & 0xff), (uint8_t)((kl >> 8) & 0xff) };
        append_mut(hdr, 3, (const uint8_t *)k, kl, NULL, 0);
    } else {
        velda_host_header_del((int32_t)(uintptr_t)k, (int32_t)kl);
    }
    return 0;
}

static int l_respond(lua_State *L) {
    uint32_t st = (uint32_t)luaL_optinteger(L, 1, 200);
    size_t blen = 0;
    const char *body = luaL_optlstring(L, 2, "", &blen);
    uint8_t hdr[7] = { OP_RESPOND,
        (uint8_t)(st & 0xff), (uint8_t)((st >> 8) & 0xff),
        (uint8_t)(blen & 0xff), (uint8_t)((blen >> 8) & 0xff),
        (uint8_t)((blen >> 16) & 0xff), (uint8_t)((blen >> 24) & 0xff) };
    append_mut(hdr, 7, (const uint8_t *)body, blen, NULL, 0);
    lua_pushinteger(L, ACTION_RESPOND);
    return 1;
}

static int l_reject(lua_State *L) {
    uint32_t st = (uint32_t)luaL_optinteger(L, 1, 403);
    size_t blen = 0;
    const char *msg = luaL_optlstring(L, 2, "", &blen);
    uint8_t hdr[7] = { OP_REJECT,
        (uint8_t)(st & 0xff), (uint8_t)((st >> 8) & 0xff),
        (uint8_t)(blen & 0xff), (uint8_t)((blen >> 8) & 0xff),
        (uint8_t)((blen >> 16) & 0xff), (uint8_t)((blen >> 24) & 0xff) };
    append_mut(hdr, 7, (const uint8_t *)msg, blen, NULL, 0);
    lua_pushinteger(L, ACTION_REJECT);
    return 1;
}

static int l_etp_lookup(lua_State *L) {
    size_t ilen = 0;
    const char *id = luaL_checklstring(L, 1, &ilen);
    if (!g_ctx || !g_ctx->etp_buf_ptr || g_ctx->etp_buf_len < 4) { lua_pushnil(L); return 1; }
    const uint8_t *raw = (const uint8_t *)(uintptr_t)g_ctx->etp_buf_ptr;
    uint32_t rlen = g_ctx->etp_buf_len;
    uint32_t count = rd_u32(raw);
    for (uint32_t i = 0; i < count; i++) {
        uint32_t off = 4u + i * 16u;
        if (off + 16u > rlen) break;
        uint32_t id_off = rd_u32(raw + off), kind_off = rd_u32(raw + off + 8);
        uint16_t id_len = rd_u16(raw + off + 4), kind_len = rd_u16(raw + off + 6);
        uint16_t bidx = rd_u16(raw + off + 12);
        if (id_len == ilen && id_off + id_len <= rlen && memcmp(raw + id_off, id, ilen) == 0) {
            if (kind_off + kind_len <= rlen) {
                lua_pushinteger(L, bidx);
                lua_pushlstring(L, (const char *)(raw + kind_off), kind_len);
                return 2;
            }
            break;
        }
    }
    lua_pushnil(L);
    return 1;
}

static int l_etp_call(lua_State *L) {
    int32_t bidx = (int32_t)luaL_checkinteger(L, 1);
    size_t rlen = 0;
    const char *req = luaL_checklstring(L, 2, &rlen);
    uint32_t cap = (uint32_t)luaL_optinteger(L, 3, 65536);
    if (cap < 256u) cap = 256u;
    if (cap > 262144u) cap = 262144u;
    uint8_t *out = (uint8_t *)malloc(cap);
    if (!out) { lua_pushinteger(L, -7); return 1; }
    int32_t rc = velda_host_etp_call(bidx, (int32_t)(uintptr_t)req, (int32_t)rlen,
                                     (int32_t)(uintptr_t)out, (int32_t)cap);
    if (rc < 0) {
        free(out);
        lua_pushinteger(L, rc);
        return 1;
    }
    lua_pushlstring(L, (const char *)out, (size_t)rc);
    free(out);
    return 1;
}

static const luaL_Reg k_abi_funcs[] = {
    {"phase", l_phase}, {"method", l_method}, {"status", l_status},
    {"path", l_path}, {"query", l_query}, {"client_ip", l_client_ip},
    {"body", l_body}, {"env", l_env}, {"log", l_log},
    {"header_get", l_header_get}, {"header_set", l_header_set}, {"header_del", l_header_del},
    {"respond", l_respond}, {"reject", l_reject},
    {"etp_lookup", l_etp_lookup}, {"etp_call", l_etp_call},
    {NULL, NULL}
};

static void *lua_alloc_fn(void *ud, void *ptr, size_t osize, size_t nsize) {
    (void)ud; (void)osize;
    if (nsize == 0) { free(ptr); return NULL; }
    return realloc(ptr, nsize);
}

__attribute__((constructor))
static void velda_lua_init(void) {
    g_L = lua_newstate(lua_alloc_fn, NULL);
    if (!g_L) __builtin_trap();
    luaL_requiref(g_L, "_G", luaopen_base, 1); lua_pop(g_L, 1);
    luaL_requiref(g_L, LUA_STRLIBNAME, luaopen_string, 1); lua_pop(g_L, 1);
    luaL_requiref(g_L, LUA_TABLIBNAME, luaopen_table, 1); lua_pop(g_L, 1);
    luaL_requiref(g_L, LUA_MATHLIBNAME, luaopen_math, 1); lua_pop(g_L, 1);
    luaL_requiref(g_L, LUA_UTF8LIBNAME, luaopen_utf8, 1); lua_pop(g_L, 1);

    luaL_newlib(g_L, k_abi_funcs);
    lua_setglobal(g_L, "_velda_abi");

    uint32_t slen = g_velda_script_slot.len;
    if (slen > 0 && slen < VELDA_SCRIPT_CAP) {
        if (luaL_loadbufferx(g_L, (const char *)g_velda_script_slot.ptr, slen, "main.lua", "t") == LUA_OK) {
            lua_pcall(g_L, 0, 0, 0);
        }
    }
}

__attribute__((export_name("velda_arena_ptr")))
int32_t velda_arena_ptr(void) { return (int32_t)(uintptr_t)g_velda_mem.arena; }

__attribute__((export_name("velda_arena_len")))
int32_t velda_arena_len(void) { return (int32_t)VELDA_ARENA_LEN; }

__attribute__((export_name("velda_handle")))
int32_t velda_handle(int32_t ctx_ptr) {
    g_ctx = (CtxHeader *)(uintptr_t)(uint32_t)ctx_ptr;
    int32_t code = ACTION_RESPOND;
    lua_getglobal(g_L, "__velda_dispatch");
    if (lua_isfunction(g_L, -1)) {
        if (lua_pcall(g_L, 0, 1, 0) == LUA_OK) {
            code = (int32_t)lua_tointeger(g_L, -1);
            lua_pop(g_L, 1);
        } else {
            size_t mlen = 0;
            const char *msg = lua_tolstring(g_L, -1, &mlen);
            uint8_t hdr[7] = { OP_RESPOND, 244, 1,
                (uint8_t)(mlen & 0xff), (uint8_t)((mlen >> 8) & 0xff),
                (uint8_t)((mlen >> 16) & 0xff), (uint8_t)((mlen >> 24) & 0xff) };
            append_mut(hdr, 7, (const uint8_t *)(msg ? msg : "lua error"), msg ? mlen : 9, NULL, 0);
            lua_pop(g_L, 1);
        }
    } else {
        lua_pop(g_L, 1);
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
