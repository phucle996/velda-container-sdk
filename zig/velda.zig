const std = @import("std");

pub const ACTION_CONTINUE: i32 = 0;
pub const ACTION_RESPOND: i32 = 1;
pub const ACTION_REJECT: i32 = 2;

const OP_HEADER_SET: u8 = 1;
const OP_HEADER_DEL: u8 = 2;
const OP_BODY_SET: u8 = 3;
const OP_RESPOND: u8 = 4;
const OP_REJECT: u8 = 5;
const OP_SET_STATUS: u8 = 6;

pub const VERB_GET: u16 = 1;
pub const VERB_SET: u16 = 2;
pub const VERB_DEL: u16 = 3;
pub const VERB_INCR: u16 = 4;
pub const VERB_EXPIRE: u16 = 5;
pub const VERB_HGET: u16 = 6;
pub const VERB_HSET: u16 = 7;
pub const VERB_QUERY: u16 = 10;
pub const VERB_EXEC: u16 = 11;
pub const VERB_PUBLISH: u16 = 31;
pub const VERB_INVOKE: u16 = 40;
pub const VERB_HTTP_GET: u16 = 41;
pub const VERB_HTTP_POST: u16 = 42;
pub const VERB_HTTP_PUT: u16 = 43;
pub const VERB_HTTP_DELETE: u16 = 44;
pub const VERB_HTTP_PATCH: u16 = 45;
pub const VERB_RAW: u16 = 255;

extern "velda" fn header_get(np: i32, nl: i32, op: i32, oc: i32) i32;
extern "velda" fn header_set(np: i32, nl: i32, vp: i32, vl: i32) i32;
extern "velda" fn header_del(np: i32, nl: i32) i32;
extern "velda" fn etp_call(bidx: i32, rp: i32, rl: i32, op: i32, oc: i32) i32;

pub const CtxHeader = extern struct {
    phase: u32,
    method: u32,
    status: u32,
    path_ptr: u32,
    path_len: u32,
    query_ptr: u32,
    query_len: u32,
    client_ip_ptr: u32,
    client_ip_len: u32,
    header_buf_ptr: u32,
    header_buf_len: u32,
    body_ptr: u32,
    body_len: u32,
    mut_log_ptr: u32,
    mut_log_cap: u32,
    mut_log_len: u32,
    log_buf_ptr: u32,
    log_buf_cap: u32,
    log_written: u32,
    log_flags: u32,
    env_buf_ptr: u32,
    env_buf_len: u32,
    etp_buf_ptr: u32,
    etp_buf_len: u32,
};

pub const ARENA_LEN: usize = 131_072;
pub var exchange_arena: [ARENA_LEN]u8 = undefined;
var scratch_buf: [131_072]u8 = undefined;
var scratch_fba = std.heap.FixedBufferAllocator.init(&scratch_buf);

pub fn resetScratch() void {
    scratch_fba.reset();
}

pub fn allocator() std.mem.Allocator {
    return scratch_fba.allocator();
}

fn ptrSlice(ptr: u32, len: u32) []const u8 {
    if (ptr == 0 or len == 0) return &[_]u8{};
    const p: [*]const u8 = @ptrFromInt(ptr);
    return p[0..len];
}

fn rd16(b: []const u8, off: usize) u16 {
    return std.mem.readInt(u16, b[off..][0..2], .little);
}

fn rd32(b: []const u8, off: usize) u32 {
    return std.mem.readInt(u32, b[off..][0..4], .little);
}

pub const Request = struct {
    ctx: *CtxHeader,

    pub fn methodName(self: *const Request) []const u8 {
        return switch (self.ctx.method) {
            1 => "GET",
            2 => "POST",
            3 => "PUT",
            4 => "DELETE",
            5 => "HEAD",
            6 => "OPTIONS",
            7 => "PATCH",
            else => "UNKNOWN",
        };
    }

    pub fn path(self: *const Request) []const u8 {
        return ptrSlice(self.ctx.path_ptr, self.ctx.path_len);
    }

    pub fn query(self: *const Request) []const u8 {
        return ptrSlice(self.ctx.query_ptr, self.ctx.query_len);
    }

    pub fn clientIp(self: *const Request) []const u8 {
        return ptrSlice(self.ctx.client_ip_ptr, self.ctx.client_ip_len);
    }

    pub fn body(self: *const Request) []const u8 {
        return ptrSlice(self.ctx.body_ptr, self.ctx.body_len);
    }

    pub fn env(self: *const Request, key: []const u8) ?[]const u8 {
        const raw = ptrSlice(self.ctx.env_buf_ptr, self.ctx.env_buf_len);
        if (raw.len < 4) return null;
        const count = rd32(raw, 0);
        var i: usize = 0;
        while (i < count) : (i += 1) {
            const off = 4 + i * 16;
            if (off + 16 > raw.len) return null;
            const kl = rd32(raw, off);
            const vl = rd32(raw, off + 4);
            const ko = rd32(raw, off + 8);
            const vo = rd32(raw, off + 12);
            if (kl == key.len and ko + kl <= raw.len and std.mem.eql(u8, raw[ko .. ko + kl], key)) {
                if (vo + vl <= raw.len) return raw[vo .. vo + vl];
                return null;
            }
        }
        return null;
    }

    pub fn log(self: *Request, msg: []const u8) void {
        if (self.ctx.log_buf_ptr == 0 or self.ctx.log_buf_cap == 0) return;
        const cap: usize = self.ctx.log_buf_cap;
        var w: usize = @min(@as(usize, self.ctx.log_written), cap);
        const avail = cap - w;
        if (avail == 0) {
            self.ctx.log_flags |= 1;
            return;
        }
        const dst: [*]u8 = @ptrFromInt(self.ctx.log_buf_ptr);
        if (msg.len + 1 <= avail) {
            @memcpy(dst[w .. w + msg.len], msg);
            w += msg.len;
            dst[w] = '\n';
            w += 1;
        } else {
            const cp = @min(if (avail > 1) avail - 1 else 0, msg.len);
            if (cp > 0) {
                @memcpy(dst[w .. w + cp], msg[0..cp]);
                w += cp;
            }
            if (w < cap) {
                dst[w] = '\n';
                w += 1;
            }
            self.ctx.log_flags |= 1;
        }
        self.ctx.log_written = @intCast(w);
    }

    pub fn header(self: *const Request, name: []const u8) ?[]const u8 {
        if (self.ctx.header_buf_ptr != 0 and self.ctx.header_buf_len >= 8) {
            const raw = ptrSlice(self.ctx.header_buf_ptr, self.ctx.header_buf_len);
            const count = rd32(raw, 0);
            const entries_off = 8 + ((count + 3) & ~@as(usize, 3));
            var i: usize = 0;
            while (i < count) : (i += 1) {
                const eo = entries_off + i * 12;
                if (eo + 12 > raw.len) break;
                const no = rd32(raw, eo);
                const vo = rd32(raw, eo + 4);
                const nl = rd16(raw, eo + 8);
                const vl = rd16(raw, eo + 10);
                if (no + nl <= raw.len and vo + vl <= raw.len and
                    std.ascii.eqlIgnoreCase(raw[no .. no + nl], name))
                {
                    return raw[vo .. vo + vl];
                }
            }
            return null;
        }
        const buf = allocator().alloc(u8, 4096) catch return null;
        const n = header_get(
            @intCast(@intFromPtr(name.ptr)),
            @intCast(name.len),
            @intCast(@intFromPtr(buf.ptr)),
            @intCast(buf.len),
        );
        if (n < 0) return null;
        return buf[0..@intCast(n)];
    }

    pub fn setHeader(self: *Request, name: []const u8, val: []const u8) void {
        if (self.ctx.header_buf_ptr != 0) {
            var hdr: [5]u8 = undefined;
            hdr[0] = OP_HEADER_SET;
            std.mem.writeInt(u16, hdr[1..3], @intCast(name.len), .little);
            std.mem.writeInt(u16, hdr[3..5], @intCast(val.len), .little);
            self.appendMut(&.{ &hdr, name, val });
        } else {
            _ = header_set(
                @intCast(@intFromPtr(name.ptr)),
                @intCast(name.len),
                @intCast(@intFromPtr(val.ptr)),
                @intCast(val.len),
            );
        }
    }

    pub fn delHeader(self: *Request, name: []const u8) void {
        if (self.ctx.header_buf_ptr != 0) {
            var hdr: [3]u8 = undefined;
            hdr[0] = OP_HEADER_DEL;
            std.mem.writeInt(u16, hdr[1..3], @intCast(name.len), .little);
            self.appendMut(&.{ &hdr, name });
        } else {
            _ = header_del(@intCast(@intFromPtr(name.ptr)), @intCast(name.len));
        }
    }

    pub fn respond(self: *Request, status: u16, resp_body: []const u8) i32 {
        var hdr: [7]u8 = undefined;
        hdr[0] = OP_RESPOND;
        std.mem.writeInt(u16, hdr[1..3], status, .little);
        std.mem.writeInt(u32, hdr[3..7], @intCast(resp_body.len), .little);
        self.appendMut(&.{ &hdr, resp_body });
        return ACTION_RESPOND;
    }

    pub fn reject(self: *Request, status: u16, msg: []const u8) i32 {
        var hdr: [7]u8 = undefined;
        hdr[0] = OP_REJECT;
        std.mem.writeInt(u16, hdr[1..3], status, .little);
        std.mem.writeInt(u32, hdr[3..7], @intCast(msg.len), .little);
        self.appendMut(&.{ &hdr, msg });
        return ACTION_REJECT;
    }

    fn appendMut(self: *Request, chunks: []const []const u8) void {
        if (self.ctx.mut_log_ptr == 0) return;
        var total: usize = 0;
        for (chunks) |c| total += c.len;
        const cur: usize = self.ctx.mut_log_len;
        const cap: usize = self.ctx.mut_log_cap;
        if (cur + total > cap) return;
        const dst: [*]u8 = @ptrFromInt(self.ctx.mut_log_ptr);
        var off = cur;
        for (chunks) |c| {
            @memcpy(dst[off .. off + c.len], c);
            off += c.len;
        }
        self.ctx.mut_log_len = @intCast(off);
    }

    pub fn connect(self: *const Request, comptime Client: type, etp_id: []const u8) EtpError!Client {
        const raw = ptrSlice(self.ctx.etp_buf_ptr, self.ctx.etp_buf_len);
        if (raw.len < 4) return EtpError.NotBound;
        const count = rd32(raw, 0);
        var i: usize = 0;
        while (i < count) : (i += 1) {
            const off = 4 + i * 16;
            if (off + 16 > raw.len) return EtpError.NotBound;
            const id_off = rd32(raw, off);
            const id_len = rd16(raw, off + 4);
            const kind_len = rd16(raw, off + 6);
            const kind_off = rd32(raw, off + 8);
            const bidx = rd16(raw, off + 12);
            if (id_len == etp_id.len and id_off + id_len <= raw.len and
                std.mem.eql(u8, raw[id_off .. id_off + id_len], etp_id))
            {
                if (kind_off + kind_len <= raw.len and
                    std.mem.eql(u8, raw[kind_off .. kind_off + kind_len], Client.KIND))
                {
                    return Client{ .binding_idx = bidx };
                }
                return EtpError.KindMismatch;
            }
        }
        return EtpError.NotBound;
    }
};

pub const EtpError = error{
    NotBound,
    KindMismatch,
    BudgetExceeded,
    OutputTooSmall,
    HostError,
    OutOfMemory,
};

pub const MetaKV = struct { key: []const u8, val: []const u8 };

pub const EtpReply = struct {
    status: u16,
    flags: u16,
    body: []const u8,
};

pub fn invokeEtp(
    binding_idx: u16,
    verb: u16,
    target: []const u8,
    meta: []const MetaKV,
    body: []const u8,
    out_cap: usize,
) EtpError!EtpReply {
    var meta_bytes: usize = 0;
    for (meta) |m| meta_bytes += 6 + m.key.len + m.val.len;
    const req = try allocator().alloc(u8, 16 + target.len + meta_bytes + body.len);
    std.mem.writeInt(u16, req[0..2], verb, .little);
    std.mem.writeInt(u16, req[2..4], 0, .little);
    std.mem.writeInt(u32, req[4..8], @intCast(target.len), .little);
    std.mem.writeInt(u32, req[8..12], @intCast(meta.len), .little);
    std.mem.writeInt(u32, req[12..16], @intCast(body.len), .little);
    var cur: usize = 16;
    @memcpy(req[cur .. cur + target.len], target);
    cur += target.len;
    for (meta) |m| {
        std.mem.writeInt(u16, req[cur..][0..2], @intCast(m.key.len), .little);
        std.mem.writeInt(u32, req[cur + 2 ..][0..4], @intCast(m.val.len), .little);
        cur += 6;
        @memcpy(req[cur .. cur + m.key.len], m.key);
        cur += m.key.len;
        @memcpy(req[cur .. cur + m.val.len], m.val);
        cur += m.val.len;
    }
    @memcpy(req[cur .. cur + body.len], body);

    const out = try allocator().alloc(u8, @max(out_cap, 256));
    const rc = etp_call(
        @intCast(binding_idx),
        @intCast(@intFromPtr(req.ptr)),
        @intCast(req.len),
        @intCast(@intFromPtr(out.ptr)),
        @intCast(out.len),
    );
    if (rc == -6) return EtpError.BudgetExceeded;
    if (rc == -5) return EtpError.OutputTooSmall;
    if (rc < 12) return EtpError.HostError;

    const rlen: usize = @intCast(rc);
    const status = rd16(out, 0);
    const flags = rd16(out, 2);
    const mcnt = rd32(out, 4);
    const blen = rd32(out, 8);
    var pos: usize = 12;
    var i: usize = 0;
    while (i < mcnt and pos + 6 <= rlen) : (i += 1) {
        const kl = rd16(out, pos);
        const vl = rd32(out, pos + 2);
        pos += 6 + kl + vl;
    }
    const rbody = if (pos + blen <= rlen) out[pos .. pos + blen] else &[_]u8{};
    return EtpReply{ .status = status, .flags = flags, .body = rbody };
}

fn EtpHandle(comptime kind: []const u8) type {
    return struct {
        pub const KIND = kind;
        binding_idx: u16,

        pub fn invoke(self: @This(), verb: u16, target: []const u8, meta: []const MetaKV, body: []const u8) EtpError!EtpReply {
            return invokeEtp(self.binding_idx, verb, target, meta, body, 65_536);
        }
    };
}

pub const Postgres = EtpHandle("postgres");
pub const Redis = EtpHandle("redis");
pub const Valkey = EtpHandle("valkey");
pub const Dragonfly = EtpHandle("dragonfly");
pub const AwsElastiCache = EtpHandle("aws_elasticache");
pub const GcpMemorystore = EtpHandle("gcp_memorystore");
pub const Memcached = EtpHandle("memcached");
pub const ClickHouse = EtpHandle("clickhouse");
pub const Nats = EtpHandle("nats");
pub const HttpFaas = EtpHandle("http_faas");
pub const Vault = EtpHandle("vault");

pub fn exportHandler(comptime handler: fn (*Request) i32) void {
    const S = struct {
        export fn velda_arena_ptr() i32 {
            return @intCast(@intFromPtr(&exchange_arena[0]));
        }
        export fn velda_arena_len() i32 {
            return @intCast(ARENA_LEN);
        }
        export fn velda_handle(ctx_ptr: i32) i32 {
            resetScratch();
            var req = Request{ .ctx = @ptrFromInt(@as(u32, @bitCast(ctx_ptr))) };
            const rc = handler(&req);
            resetScratch();
            return rc;
        }
    };
    _ = S;
}
