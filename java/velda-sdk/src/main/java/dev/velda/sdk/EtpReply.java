package dev.velda.sdk;

import java.nio.charset.StandardCharsets;

public final class EtpReply {
    public final int status;
    public final byte[] body;
    public final String error;

    EtpReply(int status, byte[] body, String error) {
        this.status = status;
        this.body = body;
        this.error = error;
    }

    public boolean ok() { return error == null; }
    public String text() { return new String(body, StandardCharsets.UTF_8); }
}
