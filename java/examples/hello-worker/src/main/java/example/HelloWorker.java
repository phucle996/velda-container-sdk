package example;

import dev.velda.sdk.Response;
import dev.velda.sdk.Velda;

public final class HelloWorker {
    public static void main(String[] args) {
        Velda.handleContainer(req -> {
            String mode = req.envOr("APP_MODE", "default");
            req.log("java-hello method=" + req.method() + " path=" + req.path() + " mode=" + mode);
            String json = "{\"runtime\":\"velda-sdk-java\",\"method\":\"" + req.method()
                + "\",\"path\":\"" + req.path()
                + "\",\"client_ip\":\"" + req.clientIp()
                + "\",\"mode\":\"" + mode + "\"}";
            return Response.ok(json);
        });
    }
}
