#include "velda.h"

static int32_t handle(velda_ctx_t *ctx) {
    velda_etp_t faas = velda_connect_http_faas(ctx, "echo-faas");
    if (faas.err != 0) {
        const char *msg = "{\"error\":\"etp 'echo-faas' not bound or wrong kind\"}";
        return velda_respond(ctx, 500, (const uint8_t *)msg, velda_strlen(msg));
    }
    velda_kv_t hdr = { velda_cstr("x-velda-sdk"), velda_cstr("c-0.1") };
    velda_etp_resp_t r = velda_etp_invoke(
        faas, VELDA_VERB_HTTP_POST, velda_cstr("/c-sdk-echo"),
        &hdr, 1, velda_cstr("hello from velda-sdk-c"), 32768
    );
    if (r.host_err != 0) {
        const char *msg = "{\"error\":\"etp call failed\"}";
        return velda_respond(ctx, 502, (const uint8_t *)msg, velda_strlen(msg));
    }
    return velda_respond(ctx, r.status, r.body.ptr, r.body.len);
}

VELDA_DEFINE_HANDLER(handle)
