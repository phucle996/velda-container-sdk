const velda = @import("velda");

fn handle(req: *velda.Request) i32 {
    const faas = req.connect(velda.HttpFaas, "echo-faas") catch {
        return req.respond(500, "{\"error\":\"etp 'echo-faas' not bound or wrong kind\"}");
    };
    const reply = faas.invoke(
        velda.VERB_HTTP_POST,
        "/zig-sdk-echo",
        &.{.{ .key = "x-velda-sdk", .val = "zig-0.1" }},
        "hello from velda-sdk-zig",
    ) catch {
        return req.respond(502, "{\"error\":\"etp call failed\"}");
    };
    return req.respond(reply.status, reply.body);
}

comptime {
    velda.exportHandler(handle);
}
