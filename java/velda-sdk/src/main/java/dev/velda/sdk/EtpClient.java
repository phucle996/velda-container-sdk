package dev.velda.sdk;

import org.teavm.interop.Address;
import java.nio.charset.StandardCharsets;

public final class EtpClient {
    public static final int VERB_GET = 1;
    public static final int VERB_SET = 2;
    public static final int VERB_DEL = 3;
    public static final int VERB_INCR = 4;
    public static final int VERB_EXPIRE = 5;
    public static final int VERB_HGET = 6;
    public static final int VERB_HSET = 7;
    public static final int VERB_QUERY = 10;
    public static final int VERB_EXEC = 11;
    public static final int VERB_PUBLISH = 31;
    public static final int VERB_INVOKE = 40;
    public static final int VERB_HTTP_GET = 41;
    public static final int VERB_HTTP_POST = 42;
    public static final int VERB_HTTP_PUT = 43;
    public static final int VERB_HTTP_DELETE = 44;
    public static final int VERB_HTTP_PATCH = 45;
    public static final int VERB_RAW = 255;

    public final int bindingIdx;
    public final String error;

    EtpClient(int bindingIdx, String error) {
        this.bindingIdx = bindingIdx;
        this.error = error;
    }

    public boolean ok() { return error == null && bindingIdx >= 0; }

    public EtpReply invoke(int verb, String target, String[][] meta, byte[] body, int outCap) {
        if (!ok()) return new EtpReply(500, new byte[0], error);
        byte[] tb = target != null ? target.getBytes(StandardCharsets.UTF_8) : new byte[0];
        byte[] bb = body != null ? body : new byte[0];
        int metaCount = meta != null ? meta.length : 0;
        byte[][] mk = new byte[metaCount][];
        byte[][] mv = new byte[metaCount][];
        int metaBytes = 0;
        for (int i = 0; i < metaCount; i++) {
            mk[i] = meta[i][0].getBytes(StandardCharsets.UTF_8);
            mv[i] = meta[i][1].getBytes(StandardCharsets.UTF_8);
            metaBytes += 6 + mk[i].length + mv[i].length;
        }
        byte[] req = new byte[16 + tb.length + metaBytes + bb.length];
        wr16(req, 0, verb);
        wr16(req, 2, 0);
        wr32(req, 4, tb.length);
        wr32(req, 8, metaCount);
        wr32(req, 12, bb.length);
        int cur = 16;
        System.arraycopy(tb, 0, req, cur, tb.length);
        cur += tb.length;
        for (int i = 0; i < metaCount; i++) {
            wr16(req, cur, mk[i].length);
            wr32(req, cur + 2, mv[i].length);
            cur += 6;
            System.arraycopy(mk[i], 0, req, cur, mk[i].length); cur += mk[i].length;
            System.arraycopy(mv[i], 0, req, cur, mv[i].length); cur += mv[i].length;
        }
        System.arraycopy(bb, 0, req, cur, bb.length);

        byte[] out = new byte[Math.max(outCap, 256)];
        int rc = VeldaAbi.hostEtpCall(
            bindingIdx,
            Address.ofData(req).toInt(), req.length,
            Address.ofData(out).toInt(), out.length
        );
        if (rc < 12) return new EtpReply(502, new byte[0], "etp hostcall failed: " + rc);

        int status = rd16(out, 0);
        int mcnt = rd32(out, 4);
        int blen = rd32(out, 8);
        int pos = 12;
        for (int i = 0; i < mcnt && pos + 6 <= rc; i++) {
            int kl = rd16(out, pos);
            int vl = rd32(out, pos + 2);
            pos += 6 + kl + vl;
        }
        byte[] rbody = new byte[0];
        if (pos + blen <= rc) {
            rbody = new byte[blen];
            System.arraycopy(out, pos, rbody, 0, blen);
        }
        return new EtpReply(status, rbody, null);
    }

    public EtpReply httpPost(String path, String[][] headers, String body) {
        return invoke(VERB_HTTP_POST, path, headers, body.getBytes(StandardCharsets.UTF_8), 65536);
    }

    public EtpReply httpGet(String path, String[][] headers) {
        return invoke(VERB_HTTP_GET, path, headers, new byte[0], 65536);
    }

    public EtpReply pgQuery(String sql, String... params) {
        String[][] meta = new String[params.length][2];
        for (int i = 0; i < params.length; i++) { meta[i][0] = "p"; meta[i][1] = params[i]; }
        return invoke(VERB_QUERY, sql, meta, new byte[0], 65536);
    }

    public EtpReply redisGet(String key) {
        return invoke(VERB_GET, key, null, new byte[0], 65536);
    }

    public EtpReply redisSet(String key, String value) {
        return invoke(VERB_SET, key, null, value.getBytes(StandardCharsets.UTF_8), 256);
    }

    private static void wr16(byte[] b, int o, int v) {
        b[o] = (byte) (v & 0xff); b[o + 1] = (byte) ((v >>> 8) & 0xff);
    }
    private static void wr32(byte[] b, int o, int v) {
        b[o] = (byte) (v & 0xff); b[o + 1] = (byte) ((v >>> 8) & 0xff);
        b[o + 2] = (byte) ((v >>> 16) & 0xff); b[o + 3] = (byte) ((v >>> 24) & 0xff);
    }
    private static int rd16(byte[] b, int o) {
        return (b[o] & 0xff) | ((b[o + 1] & 0xff) << 8);
    }
    private static int rd32(byte[] b, int o) {
        return (b[o] & 0xff) | ((b[o + 1] & 0xff) << 8) | ((b[o + 2] & 0xff) << 16) | ((b[o + 3] & 0xff) << 24);
    }
}
