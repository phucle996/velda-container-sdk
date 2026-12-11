#include "velda.h"

static uint32_t append_str(uint8_t *buf, uint32_t pos, uint32_t cap, velda_str_t s) {
    uint32_t n = (pos + s.len <= cap) ? s.len : (cap > pos ? cap - pos : 0);
    velda_memcpy(buf + pos, s.ptr, n);
    return pos + n;
}

static int32_t handle(velda_ctx_t *ctx) {
    velda_str_t mode = velda_cstr("default");
    velda_env(ctx, "APP_MODE", &mode);

    uint8_t logbuf[256];
    uint32_t lp = 0;
    lp = append_str(logbuf, lp, sizeof(logbuf), velda_cstr("c-hello path="));
    lp = append_str(logbuf, lp, sizeof(logbuf), velda_req_path(ctx));
    lp = append_str(logbuf, lp, sizeof(logbuf), velda_cstr(" mode="));
    lp = append_str(logbuf, lp, sizeof(logbuf), mode);
    velda_log(ctx, logbuf, lp);

    uint8_t out[512];
    uint32_t p = 0;
    p = append_str(out, p, sizeof(out), velda_cstr("{\"runtime\":\"velda-sdk-c\",\"method\":\""));
    p = append_str(out, p, sizeof(out), velda_cstr(velda_method_name(ctx->method)));
    p = append_str(out, p, sizeof(out), velda_cstr("\",\"path\":\""));
    p = append_str(out, p, sizeof(out), velda_req_path(ctx));
    p = append_str(out, p, sizeof(out), velda_cstr("\",\"client_ip\":\""));
    p = append_str(out, p, sizeof(out), velda_req_client_ip(ctx));
    p = append_str(out, p, sizeof(out), velda_cstr("\",\"mode\":\""));
    p = append_str(out, p, sizeof(out), mode);
    p = append_str(out, p, sizeof(out), velda_cstr("\"}"));
    return velda_respond(ctx, 200, out, p);
}

VELDA_DEFINE_HANDLER(handle)
