package dev.velda.sdk;

import java.nio.charset.StandardCharsets;

public final class Response {
    public final int status;
    public final byte[] body;

    public Response(int status, byte[] body) {
        this.status = status;
        this.body = body;
    }

    public static Response text(int status, String body) {
        return new Response(status, body.getBytes(StandardCharsets.UTF_8));
    }

    public static Response ok(String body) {
        return text(200, body);
    }

    public static Response bytes(int status, byte[] body) {
        return new Response(status, body);
    }
}
