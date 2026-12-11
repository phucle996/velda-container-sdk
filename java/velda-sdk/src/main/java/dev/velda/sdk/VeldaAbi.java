package dev.velda.sdk;

import org.teavm.interop.Address;
import org.teavm.interop.Function;
import org.teavm.interop.Import;
import java.nio.charset.StandardCharsets;

public final class VeldaAbi {
    static final int ACTION_CONTINUE = 0;
    static final int ACTION_RESPOND = 1;
    static final int ACTION_REJECT = 2;

    static final byte OP_HEADER_SET = 1;
    static final byte OP_HEADER_DEL = 2;
    static final byte OP_BODY_SET = 3;
    static final byte OP_RESPOND = 4;
    static final byte OP_REJECT = 5;
    static final byte OP_SET_STATUS = 6;

    public abstract static class DispatchFn extends Function {
        public abstract int invoke(int ctxPtr);
    }

    private static ContainerHandler containerHandler;
    private static ScriptHandler scriptHandler;

    @Import(name = "velda_c_set_dispatch")
    static native int hostSetDispatch(DispatchFn fn);

    @Import(name = "velda_c_header_get")
    static native int hostHeaderGet(int namePtr, int nameLen, int outPtr, int outCap);

    @Import(name = "velda_c_header_set")
    static native int hostHeaderSet(int namePtr, int nameLen, int valPtr, int valLen);

    @Import(name = "velda_c_header_del")
    static native int hostHeaderDel(int namePtr, int nameLen);

    @Import(name = "velda_c_etp_call")
    static native int hostEtpCall(int bindingIdx, int reqPtr, int reqLen, int outPtr, int outCap);

    static void registerContainer(ContainerHandler h) {
        containerHandler = h;
        scriptHandler = null;
        hostSetDispatch(Function.get(DispatchFn.class, VeldaAbi.class, "dispatch"));
    }

    static void registerScript(ScriptHandler h) {
        scriptHandler = h;
        containerHandler = null;
        hostSetDispatch(Function.get(DispatchFn.class, VeldaAbi.class, "dispatch"));
    }

    public static int dispatch(int ctxPtr) {
        Request req = new Request(Address.fromInt(ctxPtr));
        if (containerHandler != null) {
            Response resp = containerHandler.handle(req);
            return writeResponse(req.ctx, resp);
        }
        if (scriptHandler != null) {
            Action act = scriptHandler.handle(req);
            if (act.kind == Action.KIND_CONTINUE) return ACTION_CONTINUE;
            if (act.kind == Action.KIND_REJECT) return writeReject(req.ctx, act.status, act.body);
            return writeResponse(req.ctx, new Response(act.status, act.body));
        }
        byte[] err = "{\"error\":\"no handler registered\"}".getBytes(StandardCharsets.UTF_8);
        return writeResponse(req.ctx, new Response(500, err));
    }

    static int rdU16(Address base, int off) {
        int b0 = base.add(off).getByte() & 0xff;
        int b1 = base.add(off + 1).getByte() & 0xff;
        return b0 | (b1 << 8);
    }

    static int rdU32(Address base, int off) {
        return base.add(off).getInt();
    }

    static byte[] readBytes(int ptr, int len) {
        if (ptr == 0 || len <= 0) return new byte[0];
        byte[] out = new byte[len];
        Address src = Address.fromInt(ptr);
        for (int i = 0; i < len; i++) {
            out[i] = src.add(i).getByte();
        }
        return out;
    }

    static String readUtf8(int ptr, int len) {
        if (ptr == 0 || len <= 0) return "";
        return new String(readBytes(ptr, len), StandardCharsets.UTF_8);
    }

    static boolean eqBytes(Address addr, byte[] target) {
        for (int i = 0; i < target.length; i++) {
            if (addr.add(i).getByte() != target[i]) return false;
        }
        return true;
    }

    static boolean eqAsciiIcase(Address addr, int len, byte[] target) {
        if (len != target.length) return false;
        for (int i = 0; i < len; i++) {
            int a = addr.add(i).getByte() & 0xff;
            int b = target[i] & 0xff;
            if (a >= 'A' && a <= 'Z') a += 32;
            if (b >= 'A' && b <= 'Z') b += 32;
            if (a != b) return false;
        }
        return true;
    }

    static void appendMut(Address ctx, byte[] a, byte[] b, byte[] c) {
        int mutPtr = rdU32(ctx, 52);
        int mutCap = rdU32(ctx, 56);
        int mutLen = rdU32(ctx, 60);
        int total = a.length + (b != null ? b.length : 0) + (c != null ? c.length : 0);
        if (mutPtr == 0 || mutLen + total > mutCap) return;
        Address dst = Address.fromInt(mutPtr).add(mutLen);
        int off = 0;
        for (int i = 0; i < a.length; i++) dst.add(off++).putByte(a[i]);
        if (b != null) for (int i = 0; i < b.length; i++) dst.add(off++).putByte(b[i]);
        if (c != null) for (int i = 0; i < c.length; i++) dst.add(off++).putByte(c[i]);
        ctx.add(60).putInt(mutLen + total);
    }

    private static int writeResponse(Address ctx, Response resp) {
        byte[] body = resp.body != null ? resp.body : new byte[0];
        byte[] hdr = new byte[7];
        hdr[0] = OP_RESPOND;
        hdr[1] = (byte) (resp.status & 0xff);
        hdr[2] = (byte) ((resp.status >>> 8) & 0xff);
        hdr[3] = (byte) (body.length & 0xff);
        hdr[4] = (byte) ((body.length >>> 8) & 0xff);
        hdr[5] = (byte) ((body.length >>> 16) & 0xff);
        hdr[6] = (byte) ((body.length >>> 24) & 0xff);
        appendMut(ctx, hdr, body, null);
        return ACTION_RESPOND;
    }

    private static int writeReject(Address ctx, int status, byte[] msg) {
        byte[] m = msg != null ? msg : new byte[0];
        byte[] hdr = new byte[7];
        hdr[0] = OP_REJECT;
        hdr[1] = (byte) (status & 0xff);
        hdr[2] = (byte) ((status >>> 8) & 0xff);
        hdr[3] = (byte) (m.length & 0xff);
        hdr[4] = (byte) ((m.length >>> 8) & 0xff);
        hdr[5] = (byte) ((m.length >>> 16) & 0xff);
        hdr[6] = (byte) ((m.length >>> 24) & 0xff);
        appendMut(ctx, hdr, m, null);
        return ACTION_REJECT;
    }
}
