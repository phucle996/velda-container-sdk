@external("velda", "header_get")
declare function hostHeaderGet(np: i32, nl: i32, op: i32, oc: i32): i32;

@external("velda", "header_set")
declare function hostHeaderSet(np: i32, nl: i32, vp: i32, vl: i32): i32;

@external("velda", "header_del")
declare function hostHeaderDel(np: i32, nl: i32): i32;

@external("velda", "etp_call")
declare function hostEtpCall(idx: i32, rp: i32, rl: i32, op: i32, oc: i32): i32;

export const ACTION_CONTINUE: i32 = 0;
export const ACTION_RESPOND: i32 = 1;
export const ACTION_REJECT: i32 = 2;

const OP_HEADER_SET: u8 = 1;
const OP_HEADER_DEL: u8 = 2;
const OP_RESPOND: u8 = 4;
const OP_REJECT: u8 = 5;

export const VERB_GET: u16 = 1;
export const VERB_SET: u16 = 2;
export const VERB_DEL: u16 = 3;
export const VERB_INCR: u16 = 4;
export const VERB_EXPIRE: u16 = 5;
export const VERB_HGET: u16 = 6;
export const VERB_HSET: u16 = 7;
export const VERB_QUERY: u16 = 10;
export const VERB_EXEC: u16 = 11;
export const VERB_PUBLISH: u16 = 31;
export const VERB_INVOKE: u16 = 40;
export const VERB_HTTP_GET: u16 = 41;
export const VERB_HTTP_POST: u16 = 42;
export const VERB_HTTP_PUT: u16 = 43;
export const VERB_HTTP_DELETE: u16 = 44;
export const VERB_HTTP_PATCH: u16 = 45;
export const VERB_RAW: u16 = 255;

const ARENA_LEN: i32 = 131072;
const SCRATCH_LEN: i32 = 131072;

// Static linear buffers allocated lazily on first init or fixed addresses in static memory
const exchangeArena = new StaticArray<u8>(ARENA_LEN);
const scratchBuf = new StaticArray<u8>(SCRATCH_LEN);
let scratchPos: i32 = 0;

export function arenaPtr(): i32 {
  return changetype<i32>(exchangeArena);
}

export function arenaLen(): i32 {
  return ARENA_LEN;
}

export function resetScratch(): void {
  scratchPos = 0;
}

function allocScratch(n: i32): i32 {
  const pos = (scratchPos + 7) & ~7;
  if (pos + n > SCRATCH_LEN) return 0;
  scratchPos = pos + n;
  return changetype<i32>(scratchBuf) + pos;
}

function readUtf8(ptr: u32, len: u32): string {
  if (ptr == 0 || len == 0) return "";
  return String.UTF8.decodeUnsafe(ptr as usize, len as usize, false);
}

function eqBytes(ptr: usize, bytes: ArrayBuffer): bool {
  const len = bytes.byteLength;
  const bptr = changetype<usize>(bytes);
  for (let i = 0; i < len; i++) {
    if (load<u8>(ptr + i) != load<u8>(bptr + i)) return false;
  }
  return true;
}

function eqAsciiIcase(ptr: usize, len: i32, bytes: ArrayBuffer): bool {
  if (len != bytes.byteLength) return false;
  const bptr = changetype<usize>(bytes);
  for (let i = 0; i < len; i++) {
    let a = load<u8>(ptr + i);
    let b = load<u8>(bptr + i);
    if (a >= 65 && a <= 90) a += 32;
    if (b >= 65 && b <= 90) b += 32;
    if (a != b) return false;
  }
  return true;
}

export class EtpHandle {
  constructor(public readonly bindingIdx: i32, public readonly err: i32) {}

  invoke(verb: u16, target: string, body: string, outCap: i32 = 32768): EtpReply {
    if (this.err != 0) return new EtpReply(0, "", this.err);
    const tb = String.UTF8.encode(target);
    const bb = String.UTF8.encode(body);
    const reqLen = 16 + tb.byteLength + bb.byteLength;
    const reqPtr = allocScratch(reqLen);
    if (reqPtr == 0) return new EtpReply(0, "", -7);
    store<u16>(reqPtr + 0, verb);
    store<u16>(reqPtr + 2, 0);
    store<u32>(reqPtr + 4, tb.byteLength as u32);
    store<u32>(reqPtr + 8, 0);
    store<u32>(reqPtr + 12, bb.byteLength as u32);
    memory.copy(reqPtr + 16, changetype<usize>(tb), tb.byteLength);
    memory.copy(reqPtr + 16 + tb.byteLength, changetype<usize>(bb), bb.byteLength);

    const cap = outCap < 256 ? 256 : outCap;
    const outPtr = allocScratch(cap);
    if (outPtr == 0) return new EtpReply(0, "", -7);
    const rc = hostEtpCall(this.bindingIdx, reqPtr, reqLen, outPtr, cap);
    if (rc < 12) return new EtpReply(0, "", rc < 0 ? rc : -7);

    const status = load<u16>(outPtr);
    const mcnt = load<u32>(outPtr + 4);
    const blen = load<u32>(outPtr + 8);
    let pos: u32 = 12;
    for (let i: u32 = 0; i < mcnt && pos + 6 <= (rc as u32); i++) {
      const kl = load<u16>(outPtr + pos) as u32;
      const vl = load<u32>(outPtr + pos + 2);
      pos += 6 + kl + vl;
    }
    const rbody = pos + blen <= (rc as u32) ? readUtf8((outPtr as u32) + pos, blen) : "";
    return new EtpReply(status, rbody, 0);
  }
}

export class EtpReply {
  constructor(
    public readonly status: u16,
    public readonly body: string,
    public readonly hostErr: i32,
  ) {}
}

export class Request {
  constructor(private readonly ctx: usize) {}

  get phase(): u32 { return load<u32>(this.ctx + 0); }
  get methodCode(): u32 { return load<u32>(this.ctx + 4); }
  get status(): u32 { return load<u32>(this.ctx + 8); }

  get method(): string {
    const m = this.methodCode;
    if (m == 1) return "GET";
    if (m == 2) return "POST";
    if (m == 3) return "PUT";
    if (m == 4) return "DELETE";
    if (m == 5) return "HEAD";
    if (m == 6) return "OPTIONS";
    if (m == 7) return "PATCH";
    return "UNKNOWN";
  }

  get path(): string { return readUtf8(load<u32>(this.ctx + 12), load<u32>(this.ctx + 16)); }
  get query(): string { return readUtf8(load<u32>(this.ctx + 20), load<u32>(this.ctx + 24)); }
  get clientIp(): string { return readUtf8(load<u32>(this.ctx + 28), load<u32>(this.ctx + 32)); }
  get bodyText(): string { return readUtf8(load<u32>(this.ctx + 44), load<u32>(this.ctx + 48)); }

  env(key: string): string | null {
    const ptr = load<u32>(this.ctx + 80) as usize;
    const rlen = load<u32>(this.ctx + 84);
    if (ptr == 0 || rlen < 4) return null;
    const count = load<u32>(ptr);
    const kb = String.UTF8.encode(key);
    for (let i: u32 = 0; i < count; i++) {
      const off: u32 = 4 + i * 16;
      if (off + 16 > rlen) break;
      const kl = load<u32>(ptr + off);
      const vl = load<u32>(ptr + off + 4);
      const ko = load<u32>(ptr + off + 8);
      const vo = load<u32>(ptr + off + 12);
      if (kl == (kb.byteLength as u32) && ko + kl <= rlen && eqBytes(ptr + ko, kb)) {
        if (vo + vl <= rlen) return readUtf8((ptr as u32) + vo, vl);
        return null;
      }
    }
    return null;
  }

  log(msg: string): void {
    const bufPtr = load<u32>(this.ctx + 64) as usize;
    const cap = load<u32>(this.ctx + 68);
    if (bufPtr == 0 || cap == 0) return;
    let w = load<u32>(this.ctx + 72);
    if (w > cap) w = cap;
    const avail = cap - w;
    if (avail == 0) {
      store<u32>(this.ctx + 76, load<u32>(this.ctx + 76) | 1);
      return;
    }
    const mb = String.UTF8.encode(msg);
    const mlen = mb.byteLength as u32;
    if (mlen + 1 <= avail) {
      memory.copy(bufPtr + w, changetype<usize>(mb), mlen);
      w += mlen;
      store<u8>(bufPtr + w, 10);
      w += 1;
    } else {
      const cp = avail > 1 ? (avail - 1 < mlen ? avail - 1 : mlen) : 0;
      if (cp > 0) {
        memory.copy(bufPtr + w, changetype<usize>(mb), cp);
        w += cp;
      }
      if (w < cap) {
        store<u8>(bufPtr + w, 10);
        w += 1;
      }
      store<u32>(this.ctx + 76, load<u32>(this.ctx + 76) | 1);
    }
    store<u32>(this.ctx + 72, w);
  }

  header(name: string): string | null {
    const hptr = load<u32>(this.ctx + 36) as usize;
    const hlen = load<u32>(this.ctx + 40);
    const nb = String.UTF8.encode(name);
    if (hptr != 0 && hlen >= 8) {
      const count = load<u32>(hptr);
      const entriesOff: u32 = 8 + ((count + 3) & ~3);
      for (let i: u32 = 0; i < count; i++) {
        const eo: u32 = entriesOff + i * 12;
        if (eo + 12 > hlen) break;
        const no = load<u32>(hptr + eo);
        const vo = load<u32>(hptr + eo + 4);
        const nl = load<u16>(hptr + eo + 8) as u32;
        const vl = load<u16>(hptr + eo + 10) as u32;
        if (no + nl <= hlen && vo + vl <= hlen && eqAsciiIcase(hptr + no, nl as i32, nb)) {
          return readUtf8((hptr as u32) + vo, vl);
        }
      }
      return null;
    }
    const outPtr = allocScratch(4096);
    if (outPtr == 0) return null;
    const n = hostHeaderGet(changetype<i32>(nb), nb.byteLength, outPtr, 4096);
    if (n < 0) return null;
    return readUtf8(outPtr as u32, n as u32);
  }

  setHeader(name: string, val: string): void {
    const nb = String.UTF8.encode(name);
    const vb = String.UTF8.encode(val);
    if (load<u32>(this.ctx + 36) != 0) {
      const cur = load<u32>(this.ctx + 60);
      const cap = load<u32>(this.ctx + 56);
      const ptr = load<u32>(this.ctx + 52) as usize;
      const need = (5 + nb.byteLength + vb.byteLength) as u32;
      if (ptr == 0 || cur + need > cap) return;
      store<u8>(ptr + cur, OP_HEADER_SET);
      store<u16>(ptr + cur + 1, nb.byteLength as u16);
      store<u16>(ptr + cur + 3, vb.byteLength as u16);
      memory.copy(ptr + cur + 5, changetype<usize>(nb), nb.byteLength);
      memory.copy(ptr + cur + 5 + nb.byteLength, changetype<usize>(vb), vb.byteLength);
      store<u32>(this.ctx + 60, cur + need);
    } else {
      hostHeaderSet(changetype<i32>(nb), nb.byteLength, changetype<i32>(vb), vb.byteLength);
    }
  }

  delHeader(name: string): void {
    const nb = String.UTF8.encode(name);
    if (load<u32>(this.ctx + 36) != 0) {
      const cur = load<u32>(this.ctx + 60);
      const cap = load<u32>(this.ctx + 56);
      const ptr = load<u32>(this.ctx + 52) as usize;
      const need = (3 + nb.byteLength) as u32;
      if (ptr == 0 || cur + need > cap) return;
      store<u8>(ptr + cur, OP_HEADER_DEL);
      store<u16>(ptr + cur + 1, nb.byteLength as u16);
      memory.copy(ptr + cur + 3, changetype<usize>(nb), nb.byteLength);
      store<u32>(this.ctx + 60, cur + need);
    } else {
      hostHeaderDel(changetype<i32>(nb), nb.byteLength);
    }
  }

  respond(status: u16, body: string): i32 {
    const bb = String.UTF8.encode(body);
    const cur = load<u32>(this.ctx + 60);
    const cap = load<u32>(this.ctx + 56);
    const ptr = load<u32>(this.ctx + 52) as usize;
    const need = (7 + bb.byteLength) as u32;
    if (ptr != 0 && cur + need <= cap) {
      store<u8>(ptr + cur, OP_RESPOND);
      store<u16>(ptr + cur + 1, status);
      store<u32>(ptr + cur + 3, bb.byteLength as u32);
      memory.copy(ptr + cur + 7, changetype<usize>(bb), bb.byteLength);
      store<u32>(this.ctx + 60, cur + need);
    }
    return ACTION_RESPOND;
  }

  reject(status: u16, msg: string): i32 {
    const bb = String.UTF8.encode(msg);
    const cur = load<u32>(this.ctx + 60);
    const cap = load<u32>(this.ctx + 56);
    const ptr = load<u32>(this.ctx + 52) as usize;
    const need = (7 + bb.byteLength) as u32;
    if (ptr != 0 && cur + need <= cap) {
      store<u8>(ptr + cur, OP_REJECT);
      store<u16>(ptr + cur + 1, status);
      store<u32>(ptr + cur + 3, bb.byteLength as u32);
      memory.copy(ptr + cur + 7, changetype<usize>(bb), bb.byteLength);
      store<u32>(this.ctx + 60, cur + need);
    }
    return ACTION_REJECT;
  }

  connectKind(etpId: string, expectedKind: string): EtpHandle {
    const ptr = load<u32>(this.ctx + 88) as usize;
    const rlen = load<u32>(this.ctx + 92);
    if (ptr == 0 || rlen < 4) return new EtpHandle(0, -1);
    const count = load<u32>(ptr);
    const ib = String.UTF8.encode(etpId);
    const kb = String.UTF8.encode(expectedKind);
    for (let i: u32 = 0; i < count; i++) {
      const off: u32 = 4 + i * 16;
      if (off + 16 > rlen) break;
      const idOff = load<u32>(ptr + off);
      const idLen = load<u16>(ptr + off + 4) as u32;
      const kindLen = load<u16>(ptr + off + 6) as u32;
      const kindOff = load<u32>(ptr + off + 8);
      const bidx = load<u16>(ptr + off + 12) as i32;
      if (idLen == (ib.byteLength as u32) && idOff + idLen <= rlen && eqBytes(ptr + idOff, ib)) {
        if (kindLen == (kb.byteLength as u32) && kindOff + kindLen <= rlen && eqBytes(ptr + kindOff, kb)) {
          return new EtpHandle(bidx, 0);
        }
        return new EtpHandle(0, -2);
      }
    }
    return new EtpHandle(0, -1);
  }

  connectPostgres(id: string): EtpHandle { return this.connectKind(id, "postgres"); }
  connectRedis(id: string): EtpHandle { return this.connectKind(id, "redis"); }
  connectValkey(id: string): EtpHandle { return this.connectKind(id, "valkey"); }
  connectDragonfly(id: string): EtpHandle { return this.connectKind(id, "dragonfly"); }
  connectAwsElastiCache(id: string): EtpHandle { return this.connectKind(id, "aws_elasticache"); }
  connectGcpMemorystore(id: string): EtpHandle { return this.connectKind(id, "gcp_memorystore"); }
  connectMemcached(id: string): EtpHandle { return this.connectKind(id, "memcached"); }
  connectClickHouse(id: string): EtpHandle { return this.connectKind(id, "clickhouse"); }
  connectNats(id: string): EtpHandle { return this.connectKind(id, "nats"); }
  connectHttpFaas(id: string): EtpHandle { return this.connectKind(id, "http_faas"); }
  connectVault(id: string): EtpHandle { return this.connectKind(id, "vault"); }
}
