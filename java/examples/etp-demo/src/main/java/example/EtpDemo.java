package example;

import dev.velda.sdk.EtpClient;
import dev.velda.sdk.EtpReply;
import dev.velda.sdk.Response;
import dev.velda.sdk.Velda;

public final class EtpDemo {
    public static void main(String[] args) {
        Velda.handleContainer(req -> {
            EtpClient faas = req.connectHttpFaas("echo-faas");
            if (!faas.ok()) {
                return Response.text(500, "{\"error\":\"" + faas.error + "\"}");
            }
            EtpReply reply = faas.httpPost(
                "/java-sdk-echo",
                new String[][] { { "x-velda-sdk", "java-0.1" } },
                "hello from velda-sdk-java"
            );
            if (!reply.ok()) {
                return Response.text(502, "{\"error\":\"" + reply.error + "\"}");
            }
            req.log("java-etp-demo status=" + reply.status);
            return Response.bytes(reply.status, reply.body);
        });
    }
}
