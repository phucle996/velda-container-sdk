#include "velda.h"

static int32_t handle(velda_ctx_t *ctx) {
    velda_str_t expected = velda_cstr("demo-key");
    velda_env(ctx, "API_KEY", &expected);
    velda_str_t got = { NULL, 0 };
    if (velda_header_get(ctx, "x-api-key", &got) &&
        got.len == expected.len && velda_memeq(got.ptr, expected.ptr, got.len)) {
        velda_header_set(ctx, "x-auth-verified", "1");
        return VELDA_ACTION_CONTINUE;
    }
    return velda_reject(ctx, 401, "missing or invalid x-api-key");
}

VELDA_DEFINE_HANDLER(handle)
