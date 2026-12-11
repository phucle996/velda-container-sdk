const std = @import("std");
const velda = @import("velda");

fn handle(req: *velda.Request) i32 {
    const mode = req.env("APP_MODE") orelse "default";
    var logbuf: [256]u8 = undefined;
    if (std.fmt.bufPrint(&logbuf, "zig-hello method={s} path={s} mode={s}", .{ req.methodName(), req.path(), mode })) |msg| {
        req.log(msg);
    } else |_| {}

    var out: [512]u8 = undefined;
    const body = std.fmt.bufPrint(
        &out,
        "{{\"runtime\":\"velda-sdk-zig\",\"method\":\"{s}\",\"path\":\"{s}\",\"client_ip\":\"{s}\",\"mode\":\"{s}\"}}",
        .{ req.methodName(), req.path(), req.clientIp(), mode },
    ) catch return req.respond(500, "{\"error\":\"format\"}");
    return req.respond(200, body);
}

comptime {
    velda.exportHandler(handle);
}
