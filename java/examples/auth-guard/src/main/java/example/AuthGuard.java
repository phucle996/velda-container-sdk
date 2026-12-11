package example;

import dev.velda.sdk.Action;
import dev.velda.sdk.Velda;

public final class AuthGuard {
    public static void main(String[] args) {
        Velda.handleScript(req -> {
            String expected = req.envOr("API_KEY", "demo-key");
            String got = req.header("x-api-key");
            if (got != null && got.equals(expected)) {
                req.setHeader("x-auth-verified", "1");
                return Action.cont();
            }
            return Action.reject(401, "missing or invalid x-api-key");
        });
    }
}
