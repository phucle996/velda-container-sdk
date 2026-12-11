package dev.velda.sdk;

import org.teavm.interop.Address;
import java.nio.charset.StandardCharsets;

public final class Request {
    final Address ctx;

    Request(Address ctx) {
        this.ctx = ctx;
    }

    public int phase() { return VeldaAbi.rdU32(ctx, 0); }
    public int methodCode() { return VeldaAbi.rdU32(ctx, 4); }
    public int status() { return VeldaAbi.rdU32(ctx, 8); }

    public String method() {
        switch (methodCode()) {
            case 1: return "GET";
            case 2: return "POST";
            case 3: return "PUT";
            case 4: return "DELETE";
            case 5: return "HEAD";
            case 6: return "OPTIONS";
            case 7: return "PATCH";
            default: return "UNKNOWN";
        }
    }

    public String path() { return VeldaAbi.readUtf8(VeldaAbi.rdU32(ctx, 12), VeldaAbi.rdU32(ctx, 16)); }
    public String query() { return VeldaAbi.readUtf8(VeldaAbi.rdU32(ctx, 20), VeldaAbi.rdU32(ctx, 24)); }
    public String clientIp() { return VeldaAbi.readUtf8(VeldaAbi.rdU32(ctx, 28), VeldaAbi.rdU32(ctx, 32)); }
    public byte[] body() { return VeldaAbi.readBytes(VeldaAbi.rdU32(ctx, 44), VeldaAbi.rdU32(ctx, 48)); }
    public String bodyText() { return new String(body(), StandardCharsets.UTF_8); }

    public String env(String key) {
        int ptr = VeldaAbi.rdU32(ctx, 80);
        int rlen = VeldaAbi.rdU32(ctx, 84);
        if (ptr == 0 || rlen < 4) return null;
        Address base = Address.fromInt(ptr);
        int count = VeldaAbi.rdU32(base, 0);
        byte[] kb = key.getBytes(StandardCharsets.UTF_8);
        for (int i = 0; i < count; i++) {
            int off = 4 + i * 16;
            if (off + 16 > rlen) break;
            int kl = VeldaAbi.rdU32(base, off);
            int vl = VeldaAbi.rdU32(base, off + 4);
            int ko = VeldaAbi.rdU32(base, off + 8);
            int vo = VeldaAbi.rdU32(base, off + 12);
            if (kl == kb.length && ko + kl <= rlen && VeldaAbi.eqBytes(base.add(ko), kb)) {
                return vo + vl <= rlen ? VeldaAbi.readUtf8(ptr + vo, vl) : null;
            }
        }
        return null;
    }

    public String envOr(String key, String fallback) {
        String v = env(key);
        return v != null ? v : fallback;
    }

    public void log(String msg) {
        int ptr = VeldaAbi.rdU32(ctx, 64);
        int cap = VeldaAbi.rdU32(ctx, 68);
        if (ptr == 0 || cap <= 0) return;
        int w = VeldaAbi.rdU32(ctx, 72);
        if (w > cap) w = cap;
        int avail = cap - w;
        if (avail <= 0) {
            ctx.add(76).putInt(VeldaAbi.rdU32(ctx, 76) | 1);
            return;
        }
        byte[] mb = msg.getBytes(StandardCharsets.UTF_8);
        Address dst = Address.fromInt(ptr);
        if (mb.length + 1 <= avail) {
            for (int i = 0; i < mb.length; i++) dst.add(w++).putByte(mb[i]);
            dst.add(w++).putByte((byte) '\n');
        } else {
            int cp = Math.min(Math.max(avail - 1, 0), mb.length);
            for (int i = 0; i < cp; i++) dst.add(w++).putByte(mb[i]);
            if (w < cap) dst.add(w++).putByte((byte) '\n');
            ctx.add(76).putInt(VeldaAbi.rdU32(ctx, 76) | 1);
        }
        ctx.add(72).putInt(w);
    }

    public String header(String name) {
        int hptr = VeldaAbi.rdU32(ctx, 36);
        int hlen = VeldaAbi.rdU32(ctx, 40);
        byte[] nb = name.getBytes(StandardCharsets.UTF_8);
        if (hptr != 0 && hlen >= 8) {
            Address base = Address.fromInt(hptr);
            int count = VeldaAbi.rdU32(base, 0);
            int entriesOff = 8 + ((count + 3) & ~3);
            for (int i = 0; i < count; i++) {
                int eo = entriesOff + i * 12;
                if (eo + 12 > hlen) break;
                int no = VeldaAbi.rdU32(base, eo);
                int vo = VeldaAbi.rdU32(base, eo + 4);
                int nl = VeldaAbi.rdU16(base, eo + 8);
                int vl = VeldaAbi.rdU16(base, eo + 10);
                if (no + nl <= hlen && vo + vl <= hlen && VeldaAbi.eqAsciiIcase(base.add(no), nl, nb)) {
                    return VeldaAbi.readUtf8(hptr + vo, vl);
                }
            }
            return null;
        }
        byte[] out = new byte[4096];
        int n = VeldaAbi.hostHeaderGet(Address.ofData(nb).toInt(), nb.length, Address.ofData(out).toInt(), out.length);
        if (n < 0) return null;
        return new String(out, 0, n, StandardCharsets.UTF_8);
    }

    public void setHeader(String name, String value) {
        byte[] nb = name.getBytes(StandardCharsets.UTF_8);
        byte[] vb = value.getBytes(StandardCharsets.UTF_8);
        if (VeldaAbi.rdU32(ctx, 36) != 0) {
            byte[] hdr = new byte[5];
            hdr[0] = VeldaAbi.OP_HEADER_SET;
            hdr[1] = (byte) (nb.length & 0xff);
            hdr[2] = (byte) ((nb.length >>> 8) & 0xff);
            hdr[3] = (byte) (vb.length & 0xff);
            hdr[4] = (byte) ((vb.length >>> 8) & 0xff);
            VeldaAbi.appendMut(ctx, hdr, nb, vb);
        } else {
            VeldaAbi.hostHeaderSet(Address.ofData(nb).toInt(), nb.length, Address.ofData(vb).toInt(), vb.length);
        }
    }

    public void delHeader(String name) {
        byte[] nb = name.getBytes(StandardCharsets.UTF_8);
        if (VeldaAbi.rdU32(ctx, 36) != 0) {
            byte[] hdr = new byte[3];
            hdr[0] = VeldaAbi.OP_HEADER_DEL;
            hdr[1] = (byte) (nb.length & 0xff);
            hdr[2] = (byte) ((nb.length >>> 8) & 0xff);
            VeldaAbi.appendMut(ctx, hdr, nb, null);
        } else {
            VeldaAbi.hostHeaderDel(Address.ofData(nb).toInt(), nb.length);
        }
    }

    public EtpClient connectKind(String etpId, String expectedKind) {
        int ptr = VeldaAbi.rdU32(ctx, 88);
        int rlen = VeldaAbi.rdU32(ctx, 92);
        if (ptr == 0 || rlen < 4) return new EtpClient(-1, "etp '" + etpId + "' is not bound");
        Address base = Address.fromInt(ptr);
        int count = VeldaAbi.rdU32(base, 0);
        byte[] ib = etpId.getBytes(StandardCharsets.UTF_8);
        byte[] kb = expectedKind.getBytes(StandardCharsets.UTF_8);
        for (int i = 0; i < count; i++) {
            int off = 4 + i * 16;
            if (off + 16 > rlen) break;
            int idOff = VeldaAbi.rdU32(base, off);
            int idLen = VeldaAbi.rdU16(base, off + 4);
            int kindLen = VeldaAbi.rdU16(base, off + 6);
            int kindOff = VeldaAbi.rdU32(base, off + 8);
            int bidx = VeldaAbi.rdU16(base, off + 12);
            if (idLen == ib.length && idOff + idLen <= rlen && VeldaAbi.eqBytes(base.add(idOff), ib)) {
                if (kindLen == kb.length && kindOff + kindLen <= rlen && VeldaAbi.eqBytes(base.add(kindOff), kb)) {
                    return new EtpClient(bidx, null);
                }
                return new EtpClient(-2, "etp '" + etpId + "' kind mismatch (expected " + expectedKind + ")");
            }
        }
        return new EtpClient(-1, "etp '" + etpId + "' is not bound");
    }

    public EtpClient connectPostgres(String id) { return connectKind(id, "postgres"); }
    public EtpClient connectRedis(String id) { return connectKind(id, "redis"); }
    public EtpClient connectValkey(String id) { return connectKind(id, "valkey"); }
    public EtpClient connectDragonfly(String id) { return connectKind(id, "dragonfly"); }
    public EtpClient connectAwsElastiCache(String id) { return connectKind(id, "aws_elasticache"); }
    public EtpClient connectGcpMemorystore(String id) { return connectKind(id, "gcp_memorystore"); }
    public EtpClient connectMemcached(String id) { return connectKind(id, "memcached"); }
    public EtpClient connectClickHouse(String id) { return connectKind(id, "clickhouse"); }
    public EtpClient connectNats(String id) { return connectKind(id, "nats"); }
    public EtpClient connectHttpFaas(String id) { return connectKind(id, "http_faas"); }
    public EtpClient connectVault(String id) { return connectKind(id, "vault"); }
}
