package dev.velda.sdk;

import java.nio.charset.StandardCharsets;

public final class Action {
    static final int KIND_CONTINUE = 0;
    static final int KIND_RESPOND = 1;
    static final int KIND_REJECT = 2;

    final int kind;
    final int status;
    final byte[] body;

    private Action(int kind, int status, byte[] body) {
        this.kind = kind;
        this.status = status;
        this.body = body;
    }

    public static Action cont() { return new Action(KIND_CONTINUE, 0, null); }
    public static Action respond(Response resp) { return new Action(KIND_RESPOND, resp.status, resp.body); }
    public static Action reject(int status, String message) {
        return new Action(KIND_REJECT, status, message.getBytes(StandardCharsets.UTF_8));
    }
}
