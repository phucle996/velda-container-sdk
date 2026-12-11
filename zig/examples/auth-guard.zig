const std = @import("std");
const velda = @import("velda");

fn handle(req: *velda.Request) i32 {
    const expected = req.env("API_KEY") orelse "demo-key";
    if (req.header("x-api-key")) |got| {
        if (std.mem.eql(u8, got, expected)) {
            req.setHeader("x-auth-verified", "1");
            return velda.ACTION_CONTINUE;
        }
    }
    return req.reject(401, "missing or invalid x-api-key");
}

comptime {
    velda.exportHandler(handle);
}
