declare global {
  interface VeldaAbiHost {
    phase(): number;
    method(): number;
    status(): number;
    path(): string;
    query(): string;
    clientIp(): string;
    bodyBytes(): Uint8Array;
    env(key: string): string | null;
    log(msg: string): void;
    headerGet(name: string): string | null;
    headerSet(name: string, val: string): void;
    headerDel(name: string): void;
    respond(status: number, body: Uint8Array | string): number;
    reject(status: number, msg: Uint8Array | string): number;
    etpLookup(etpId: string): { bindingIdx: number; kind: string } | null;
    etpCall(bindingIdx: number, req: Uint8Array, outCap: number): Uint8Array | number;
  }
  var __velda_abi: VeldaAbiHost;
  var __velda_dispatch: (() => number) | undefined;
}

const DEFAULT_OUT_CAP = 65536;

const VERB_GET = 1;
const VERB_SET = 2;
const VERB_DEL = 3;
const VERB_INCR = 4;
const VERB_EXPIRE = 5;
const VERB_HGET = 6;
const VERB_HSET = 7;
const VERB_QUERY = 10;
const VERB_EXEC = 11;
const VERB_PUBLISH = 31;
const VERB_INVOKE = 40;
const VERB_HTTP_GET = 41;
const VERB_HTTP_POST = 42;
const VERB_HTTP_PUT = 43;
const VERB_HTTP_DELETE = 44;
const VERB_HTTP_PATCH = 45;
const VERB_RAW = 255;

const STATUS_OK = 0;
const STATUS_NOT_FOUND = 1;
const STATUS_INVALID_REQUEST = 2;
const STATUS_PERMISSION_DENIED = 3;
const STATUS_TIMEOUT = 4;
const STATUS_BACKEND_ERROR = 5;
const STATUS_UNAVAILABLE = 6;

const METHOD_NAMES: Record<number, string> = {
  1: "GET",
  2: "POST",
  3: "PUT",
  4: "DELETE",
  5: "HEAD",
  6: "OPTIONS",
  7: "PATCH",
};

export function encodeUtf8(str: string): Uint8Array {
  const out: number[] = [];
  for (let i = 0; i < str.length; i++) {
    let cp = str.charCodeAt(i);
    if (cp >= 0xd800 && cp <= 0xdbff && i + 1 < str.length) {
      const lo = str.charCodeAt(++i);
      cp = ((cp - 0xd800) << 10) + (lo - 0xdc00) + 0x10000;
    }
    if (cp < 0x80) {
      out.push(cp);
    } else if (cp < 0x800) {
      out.push(0xc0 | (cp >> 6), 0x80 | (cp & 0x3f));
    } else if (cp < 0x10000) {
      out.push(0xe0 | (cp >> 12), 0x80 | ((cp >> 6) & 0x3f), 0x80 | (cp & 0x3f));
    } else {
      out.push(
        0xf0 | (cp >> 18),
        0x80 | ((cp >> 12) & 0x3f),
        0x80 | ((cp >> 6) & 0x3f),
        0x80 | (cp & 0x3f),
      );
    }
  }
  return new Uint8Array(out);
}

export function decodeUtf8(bytes: Uint8Array): string {
  let out = "";
  for (let i = 0; i < bytes.length; ) {
    const b0 = bytes[i++];
    if (b0 < 0x80) {
      out += String.fromCharCode(b0);
    } else if ((b0 & 0xe0) === 0xc0 && i < bytes.length) {
      const b1 = bytes[i++];
      out += String.fromCharCode(((b0 & 0x1f) << 6) | (b1 & 0x3f));
    } else if ((b0 & 0xf0) === 0xe0 && i + 1 < bytes.length) {
      const b1 = bytes[i++];
      const b2 = bytes[i++];
      out += String.fromCharCode(((b0 & 0x0f) << 12) | ((b1 & 0x3f) << 6) | (b2 & 0x3f));
    } else if ((b0 & 0xf8) === 0xf0 && i + 2 < bytes.length) {
      const b1 = bytes[i++];
      const b2 = bytes[i++];
      const b3 = bytes[i++];
      const cp = (((b0 & 0x07) << 18) | ((b1 & 0x3f) << 12) | ((b2 & 0x3f) << 6) | (b3 & 0x3f)) - 0x10000;
      out += String.fromCharCode(0xd800 + (cp >> 10), 0xdc00 + (cp & 0x3ff));
    }
  }
  return out;
}

export class EtpError extends Error {
  readonly code: string;
  readonly httpStatus: number;

  constructor(code: string, message: string, httpStatus = 502) {
    super(message);
    this.name = "EtpError";
    this.code = code;
    this.httpStatus = httpStatus;
  }
}

export class Request {
  get phase(): number {
    return __velda_abi.phase();
  }
  get method(): string {
    return METHOD_NAMES[__velda_abi.method()] ?? "UNKNOWN";
  }
  get status(): number {
    return __velda_abi.status();
  }
  get path(): string {
    return __velda_abi.path();
  }
  get query(): string {
    return __velda_abi.query();
  }
  get clientIp(): string {
    return __velda_abi.clientIp();
  }
  bodyBytes(): Uint8Array {
    return __velda_abi.bodyBytes();
  }
  text(): string {
    return decodeUtf8(__velda_abi.bodyBytes());
  }
  json<T = unknown>(): T {
    return JSON.parse(this.text()) as T;
  }
  env(key: string): string | null {
    return __velda_abi.env(key);
  }
  header(name: string): string | null {
    return __velda_abi.headerGet(name);
  }
  setHeader(name: string, value: string): void {
    __velda_abi.headerSet(name, value);
  }
  delHeader(name: string): void {
    __velda_abi.headerDel(name);
  }
}

export interface VeldaResponse {
  status: number;
  body: Uint8Array | string;
}

export const Response = {
  bytes(status: number, body: Uint8Array): VeldaResponse {
    return { status, body };
  },
  text(status: number, body: string): VeldaResponse {
    return { status, body };
  },
  ok(body: string): VeldaResponse {
    return { status: 200, body };
  },
  json(status: number, value: unknown): VeldaResponse {
    return { status, body: JSON.stringify(value) };
  },
};

export type VeldaAction =
  | { kind: "continue" }
  | { kind: "respond"; response: VeldaResponse }
  | { kind: "reject"; status: number; message: string };

export const Action = {
  continue(): VeldaAction {
    return { kind: "continue" };
  },
  respond(response: VeldaResponse): VeldaAction {
    return { kind: "respond", response };
  },
  reject(status: number, message: string): VeldaAction {
    return { kind: "reject", status, message };
  },
};

export function env(key: string): string | null {
  return __velda_abi.env(key);
}

export function log(msg: string): void {
  __velda_abi.log(msg);
}

export function defineContainer(handler: (req: Request) => VeldaResponse): void {
  globalThis.__velda_dispatch = () => {
    try {
      const resp = handler(new Request());
      return __velda_abi.respond(resp.status, resp.body);
    } catch (err) {
      const status = err instanceof EtpError ? err.httpStatus : 500;
      const msg = err instanceof Error ? err.message : String(err);
      return __velda_abi.respond(status, JSON.stringify({ error: msg }));
    }
  };
}

export function defineScript(handler: (req: Request) => VeldaAction): void {
  globalThis.__velda_dispatch = () => {
    const act = handler(new Request());
    if (act.kind === "continue") return 0;
    if (act.kind === "reject") return __velda_abi.reject(act.status, act.message);
    return __velda_abi.respond(act.response.status, act.response.body);
  };
}

/* --- ETP Binary Envelope Codec --- */

type MetaEntry = [Uint8Array, Uint8Array];

interface RawEtpResponse {
  status: number;
  flags: number;
  meta: MetaEntry[];
  body: Uint8Array;
}

function encodeEtpRequest(
  verb: number,
  flags: number,
  target: Uint8Array,
  meta: MetaEntry[],
  body: Uint8Array,
): Uint8Array {
  let metaBytes = 0;
  for (const [k, v] of meta) metaBytes += 6 + k.length + v.length;
  const out = new Uint8Array(16 + target.length + metaBytes + body.length);
  const dv = new DataView(out.buffer);
  dv.setUint16(0, verb, true);
  dv.setUint16(2, flags, true);
  dv.setUint32(4, target.length, true);
  dv.setUint32(8, meta.length, true);
  dv.setUint32(12, body.length, true);
  let cur = 16;
  out.set(target, cur);
  cur += target.length;
  for (const [k, v] of meta) {
    dv.setUint16(cur, k.length, true);
    dv.setUint32(cur + 2, v.length, true);
    cur += 6;
    out.set(k, cur);
    cur += k.length;
    out.set(v, cur);
    cur += v.length;
  }
  out.set(body, cur);
  return out;
}

function decodeEtpResponse(buf: Uint8Array): RawEtpResponse {
  if (buf.length < 12) throw new EtpError("protocol", "response envelope truncated");
  const dv = new DataView(buf.buffer, buf.byteOffset, buf.byteLength);
  const status = dv.getUint16(0, true);
  const flags = dv.getUint16(2, true);
  const metaCount = dv.getUint32(4, true);
  const bodyLen = dv.getUint32(8, true);
  let cur = 12;
  const meta: MetaEntry[] = [];
  for (let i = 0; i < metaCount; i++) {
    const klen = dv.getUint16(cur, true);
    const vlen = dv.getUint32(cur + 2, true);
    cur += 6;
    meta.push([buf.slice(cur, cur + klen), buf.slice(cur + klen, cur + klen + vlen)]);
    cur += klen + vlen;
  }
  return { status, flags, meta, body: buf.slice(cur, cur + bodyLen) };
}

function connectBinding(etpId: string, expectedKind: string): number {
  const found = __velda_abi.etpLookup(etpId);
  if (!found) {
    throw new EtpError("not_bound", `etp '${etpId}' is not bound to this container`, 500);
  }
  if (found.kind !== expectedKind) {
    throw new EtpError(
      "kind_mismatch",
      `etp '${etpId}' has kind '${found.kind}', expected '${expectedKind}'`,
      500,
    );
  }
  return found.bindingIdx;
}

function callEtp(
  bindingIdx: number,
  verb: number,
  target: Uint8Array,
  meta: MetaEntry[],
  body: Uint8Array,
  outCap = DEFAULT_OUT_CAP,
): RawEtpResponse {
  const req = encodeEtpRequest(verb, 0, target, meta, body);
  const res = __velda_abi.etpCall(bindingIdx, req, outCap);
  if (typeof res === "number") {
    if (res === -6) throw new EtpError("budget_exceeded", "etp call budget exceeded (max 64)", 429);
    if (res === -5) throw new EtpError("output_too_small", "etp response exceeded guest buffer", 502);
    throw new EtpError("host", `etp hostcall failed (${res})`, 502);
  }
  return decodeEtpResponse(res);
}

function checkStatus(resp: RawEtpResponse): void {
  if (resp.status === STATUS_OK) return;
  const msg = decodeUtf8(resp.body);
  switch (resp.status) {
    case STATUS_NOT_FOUND:
      throw new EtpError("not_found", "etp resource not found", 404);
    case STATUS_INVALID_REQUEST:
      throw new EtpError("invalid_request", msg, 400);
    case STATUS_PERMISSION_DENIED:
      throw new EtpError("permission_denied", msg, 403);
    case STATUS_TIMEOUT:
      throw new EtpError("timeout", "etp call timed out", 504);
    case STATUS_UNAVAILABLE:
      throw new EtpError("unavailable", msg, 503);
    case STATUS_BACKEND_ERROR:
    default:
      throw new EtpError("backend", msg || `status ${resp.status}`, 502);
  }
}

/* --- Explicit Typed ETP Clients --- */

export class Postgres {
  private readonly idx: number;
  private outCap = DEFAULT_OUT_CAP;

  constructor(idx: number) {
    this.idx = idx;
  }

  withResponseCap(bytes: number): this {
    this.outCap = Math.max(256, bytes);
    return this;
  }

  query<T = Record<string, string | null>>(sql: string, params: unknown[] = []): T[] {
    const meta: MetaEntry[] = params.map((p) => [encodeUtf8("p"), encodeUtf8(String(p))]);
    const resp = callEtp(this.idx, VERB_QUERY, encodeUtf8(sql), meta, new Uint8Array(0), this.outCap);
    checkStatus(resp);
    if (resp.body.length === 0) return [];
    return JSON.parse(decodeUtf8(resp.body)) as T[];
  }

  queryOne<T = Record<string, string | null>>(sql: string, params: unknown[] = []): T | null {
    const rows = this.query<T>(sql, params);
    return rows.length > 0 ? rows[0] : null;
  }

  exec(sql: string, params: unknown[] = []): number {
    const meta: MetaEntry[] = params.map((p) => [encodeUtf8("p"), encodeUtf8(String(p))]);
    const resp = callEtp(this.idx, VERB_EXEC, encodeUtf8(sql), meta, new Uint8Array(0), this.outCap);
    checkStatus(resp);
    for (const [k, v] of resp.meta) {
      if (decodeUtf8(k).toLowerCase() === "tag") {
        const parts = decodeUtf8(v).trim().split(/\s+/);
        const n = Number(parts[parts.length - 1]);
        return Number.isFinite(n) ? n : 0;
      }
    }
    return 0;
  }
}

export function connectPostgres(etpId: string): Postgres {
  return new Postgres(connectBinding(etpId, "postgres"));
}

class Resp2Client {
  private readonly idx: number;
  private outCap = DEFAULT_OUT_CAP;

  constructor(idx: number) {
    this.idx = idx;
  }

  get(key: string): string | null {
    const resp = callEtp(this.idx, VERB_GET, encodeUtf8(key), [], new Uint8Array(0), this.outCap);
    if (resp.status === STATUS_NOT_FOUND) return null;
    checkStatus(resp);
    return decodeUtf8(resp.body);
  }

  set(key: string, value: string | Uint8Array, ttlSecs?: number): void {
    const meta: MetaEntry[] = ttlSecs !== undefined ? [[encodeUtf8("ttl"), encodeUtf8(String(ttlSecs))]] : [];
    const body = typeof value === "string" ? encodeUtf8(value) : value;
    const resp = callEtp(this.idx, VERB_SET, encodeUtf8(key), meta, body, 256);
    checkStatus(resp);
  }

  del(key: string): number {
    const resp = callEtp(this.idx, VERB_DEL, encodeUtf8(key), [], new Uint8Array(0), 256);
    checkStatus(resp);
    return Number(decodeUtf8(resp.body).trim());
  }

  incr(key: string, delta?: number): number {
    const body = delta !== undefined ? encodeUtf8(String(delta)) : new Uint8Array(0);
    const resp = callEtp(this.idx, VERB_INCR, encodeUtf8(key), [], body, 256);
    checkStatus(resp);
    return Number(decodeUtf8(resp.body).trim());
  }

  expire(key: string, ttlSecs: number): boolean {
    const resp = callEtp(this.idx, VERB_EXPIRE, encodeUtf8(key), [], encodeUtf8(String(ttlSecs)), 256);
    checkStatus(resp);
    return Number(decodeUtf8(resp.body).trim()) === 1;
  }

  hget(key: string, field: string): string | null {
    const resp = callEtp(this.idx, VERB_HGET, encodeUtf8(key), [[encodeUtf8("field"), encodeUtf8(field)]], new Uint8Array(0), this.outCap);
    if (resp.status === STATUS_NOT_FOUND) return null;
    checkStatus(resp);
    return decodeUtf8(resp.body);
  }

  hset(key: string, field: string, value: string | Uint8Array): number {
    const body = typeof value === "string" ? encodeUtf8(value) : value;
    const resp = callEtp(this.idx, VERB_HSET, encodeUtf8(key), [[encodeUtf8("field"), encodeUtf8(field)]], body, 256);
    checkStatus(resp);
    return Number(decodeUtf8(resp.body).trim());
  }

  raw(cmd: string, args: (string | Uint8Array)[] = []): Uint8Array | null {
    const meta: MetaEntry[] = args.map((a) => [encodeUtf8("a"), typeof a === "string" ? encodeUtf8(a) : a]);
    const resp = callEtp(this.idx, VERB_RAW, encodeUtf8(cmd), meta, new Uint8Array(0), this.outCap);
    if (resp.status === STATUS_NOT_FOUND) return null;
    checkStatus(resp);
    return resp.body;
  }
}

export class Redis extends Resp2Client {}
export class Valkey extends Resp2Client {}
export class Dragonfly extends Resp2Client {}
export class AwsElastiCache extends Resp2Client {}
export class GcpMemorystore extends Resp2Client {}

export const connectRedis = (etpId: string) => new Redis(connectBinding(etpId, "redis"));
export const connectValkey = (etpId: string) => new Valkey(connectBinding(etpId, "valkey"));
export const connectDragonfly = (etpId: string) => new Dragonfly(connectBinding(etpId, "dragonfly"));
export const connectAwsElastiCache = (etpId: string) => new AwsElastiCache(connectBinding(etpId, "aws_elasticache"));
export const connectGcpMemorystore = (etpId: string) => new GcpMemorystore(connectBinding(etpId, "gcp_memorystore"));

export class Memcached {
  private readonly idx: number;
  constructor(idx: number) {
    this.idx = idx;
  }
  get(key: string): string | null {
    const resp = callEtp(this.idx, VERB_GET, encodeUtf8(key), [], new Uint8Array(0));
    if (resp.status === STATUS_NOT_FOUND) return null;
    checkStatus(resp);
    return decodeUtf8(resp.body);
  }
  set(key: string, value: string | Uint8Array, ttlSecs?: number): void {
    const meta: MetaEntry[] = ttlSecs !== undefined ? [[encodeUtf8("ttl"), encodeUtf8(String(ttlSecs))]] : [];
    const body = typeof value === "string" ? encodeUtf8(value) : value;
    checkStatus(callEtp(this.idx, VERB_SET, encodeUtf8(key), meta, body, 256));
  }
  del(key: string): boolean {
    const resp = callEtp(this.idx, VERB_DEL, encodeUtf8(key), [], new Uint8Array(0), 256);
    if (resp.status === STATUS_NOT_FOUND) return false;
    checkStatus(resp);
    return true;
  }
}
export const connectMemcached = (etpId: string) => new Memcached(connectBinding(etpId, "memcached"));

export class ClickHouse {
  private readonly idx: number;
  constructor(idx: number) {
    this.idx = idx;
  }
  query(sql: string): string {
    const resp = callEtp(this.idx, VERB_QUERY, new Uint8Array(0), [], encodeUtf8(sql));
    if (resp.status >= 200 && resp.status < 300) return decodeUtf8(resp.body);
    if (resp.status >= 100) throw new EtpError("backend", `clickhouse http ${resp.status}: ${decodeUtf8(resp.body)}`, 502);
    checkStatus(resp);
    return decodeUtf8(resp.body);
  }
  exec(sql: string): void {
    const resp = callEtp(this.idx, VERB_EXEC, new Uint8Array(0), [], encodeUtf8(sql), 4096);
    if (resp.status >= 200 && resp.status < 300) return;
    if (resp.status >= 100) throw new EtpError("backend", `clickhouse http ${resp.status}: ${decodeUtf8(resp.body)}`, 502);
    checkStatus(resp);
  }
}
export const connectClickHouse = (etpId: string) => new ClickHouse(connectBinding(etpId, "clickhouse"));

export class Nats {
  private readonly idx: number;
  constructor(idx: number) {
    this.idx = idx;
  }
  publish(subject: string, payload: string | Uint8Array): void {
    const body = typeof payload === "string" ? encodeUtf8(payload) : payload;
    checkStatus(callEtp(this.idx, VERB_PUBLISH, encodeUtf8(subject), [], body, 256));
  }
}
export const connectNats = (etpId: string) => new Nats(connectBinding(etpId, "nats"));

export interface HttpReply {
  status: number;
  headers: Record<string, string>;
  body: Uint8Array;
  text(): string;
  json<T = unknown>(): T;
}

export class HttpCall {
  private readonly idx: number;
  private readonly verb: number;
  private readonly path: string;
  private readonly headers: MetaEntry[] = [];
  private bodyBuf: Uint8Array = new Uint8Array(0);
  private outCap = DEFAULT_OUT_CAP;

  constructor(idx: number, verb: number, path: string) {
    this.idx = idx;
    this.verb = verb;
    this.path = path;
  }

  header(name: string, value: string): this {
    this.headers.push([encodeUtf8(name), encodeUtf8(value)]);
    return this;
  }

  body(data: string | Uint8Array): this {
    this.bodyBuf = typeof data === "string" ? encodeUtf8(data) : data;
    return this;
  }

  json(value: unknown): this {
    this.bodyBuf = encodeUtf8(JSON.stringify(value));
    this.headers.push([encodeUtf8("content-type"), encodeUtf8("application/json")]);
    return this;
  }

  send(): HttpReply {
    const resp = callEtp(this.idx, this.verb, encodeUtf8(this.path), this.headers, this.bodyBuf, this.outCap);
    if (resp.status < 100) checkStatus(resp);
    const headers: Record<string, string> = {};
    for (const [k, v] of resp.meta) headers[decodeUtf8(k).toLowerCase()] = decodeUtf8(v);
    const body = resp.body;
    return {
      status: resp.status,
      headers,
      body,
      text: () => decodeUtf8(body),
      json: <T = unknown>() => JSON.parse(decodeUtf8(body)) as T,
    };
  }
}

export class HttpFaas {
  private readonly idx: number;
  constructor(idx: number) {
    this.idx = idx;
  }
  get = (path: string) => new HttpCall(this.idx, VERB_HTTP_GET, path);
  post = (path: string) => new HttpCall(this.idx, VERB_HTTP_POST, path);
  put = (path: string) => new HttpCall(this.idx, VERB_HTTP_PUT, path);
  delete = (path: string) => new HttpCall(this.idx, VERB_HTTP_DELETE, path);
  patch = (path: string) => new HttpCall(this.idx, VERB_HTTP_PATCH, path);
  invoke = (path: string) => new HttpCall(this.idx, VERB_INVOKE, path);
}
export const connectHttpFaas = (etpId: string) => new HttpFaas(connectBinding(etpId, "http_faas"));

export class Vault {
  private readonly idx: number;
  constructor(idx: number) {
    this.idx = idx;
  }
  get = (path: string) => new HttpCall(this.idx, VERB_HTTP_GET, path);
  post = (path: string) => new HttpCall(this.idx, VERB_HTTP_POST, path);
  put = (path: string) => new HttpCall(this.idx, VERB_HTTP_PUT, path);
  delete = (path: string) => new HttpCall(this.idx, VERB_HTTP_DELETE, path);
}
export const connectVault = (etpId: string) => new Vault(connectBinding(etpId, "vault"));
