import json
import _velda_abi as _abi

DEFAULT_OUT_CAP = 65536

_VERB_GET = 1
_VERB_SET = 2
_VERB_DEL = 3
_VERB_INCR = 4
_VERB_EXPIRE = 5
_VERB_HGET = 6
_VERB_HSET = 7
_VERB_QUERY = 10
_VERB_EXEC = 11
_VERB_PUBLISH = 31
_VERB_INVOKE = 40
_VERB_HTTP_GET = 41
_VERB_HTTP_POST = 42
_VERB_HTTP_PUT = 43
_VERB_HTTP_DELETE = 44
_VERB_HTTP_PATCH = 45
_VERB_RAW = 255

_STATUS_OK = 0
_STATUS_NOT_FOUND = 1
_STATUS_INVALID_REQUEST = 2
_STATUS_PERMISSION_DENIED = 3
_STATUS_TIMEOUT = 4
_STATUS_BACKEND_ERROR = 5
_STATUS_UNAVAILABLE = 6

_METHODS = {
    1: "GET",
    2: "POST",
    3: "PUT",
    4: "DELETE",
    5: "HEAD",
    6: "OPTIONS",
    7: "PATCH",
}


class EtpError(Exception):
    def __init__(self, code: str, message: str, http_status: int = 502):
        super().__init__(message)
        self.code = code
        self.message = message
        self.http_status = http_status


class Request:
    @property
    def phase(self) -> int:
        return _abi.phase()

    @property
    def method(self) -> str:
        return _METHODS.get(_abi.method(), "UNKNOWN")

    @property
    def status(self) -> int:
        return _abi.status()

    @property
    def path(self) -> str:
        return _abi.path()

    @property
    def query(self) -> str:
        return _abi.query()

    @property
    def client_ip(self) -> str:
        return _abi.client_ip()

    def body_bytes(self) -> bytes:
        return _abi.body_bytes()

    def text(self) -> str:
        return _abi.body_bytes().decode("utf-8")

    def json(self):
        return json.loads(self.text())

    def env(self, key: str, default=None):
        v = _abi.env(key)
        return default if v is None else v

    def header(self, name: str, default=None):
        v = _abi.header_get(name)
        return default if v is None else v

    def set_header(self, name: str, value: str) -> None:
        _abi.header_set(name, value)

    def del_header(self, name: str) -> None:
        _abi.header_del(name)


class Response:
    def __init__(self, status: int, body):
        self.status = status
        self.body = body

    @staticmethod
    def bytes(status: int, body: bytes):
        return Response(status, body)

    @staticmethod
    def text(status: int, body: str):
        return Response(status, body)

    @staticmethod
    def ok(body: str):
        return Response(200, body)

    @staticmethod
    def json(status: int, value):
        return Response(status, json.dumps(value))


class Action:
    def __init__(self, kind: str, status: int = 200, body=""):
        self.kind = kind
        self.status = status
        self.body = body

    @staticmethod
    def cont():
        return Action("continue")

    @staticmethod
    def respond(resp: Response):
        return Action("respond", resp.status, resp.body)

    @staticmethod
    def reject(status: int, message: str):
        return Action("reject", status, message)


def env(key: str, default=None):
    v = _abi.env(key)
    return default if v is None else v


def log(msg: str) -> None:
    _abi.log(str(msg))


_handler_fn = None
_handler_mode = "container"


def container(fn):
    global _handler_fn, _handler_mode
    _handler_fn = fn
    _handler_mode = "container"
    return fn


def script(fn):
    global _handler_fn, _handler_mode
    _handler_fn = fn
    _handler_mode = "script"
    return fn


def __velda_dispatch() -> int:
    if _handler_fn is None:
        return _abi.respond(500, '{"error":"no handler registered"}')
    req = Request()
    if _handler_mode == "script":
        act = _handler_fn(req)
        if act.kind == "continue":
            return 0
        if act.kind == "reject":
            return _abi.reject(act.status, act.body)
        return _abi.respond(act.status, act.body)
    try:
        resp = _handler_fn(req)
        return _abi.respond(resp.status, resp.body)
    except EtpError as e:
        return _abi.respond(e.http_status, json.dumps({"error": e.message}))
    except Exception as e:
        return _abi.respond(500, json.dumps({"error": str(e)}))


def _to_bytes(v) -> bytes:
    if isinstance(v, bytes):
        return v
    return str(v).encode("utf-8")


def _u16le(v: int) -> bytes:
    return bytes([v & 0xFF, (v >> 8) & 0xFF])


def _u32le(v: int) -> bytes:
    return bytes([v & 0xFF, (v >> 8) & 0xFF, (v >> 16) & 0xFF, (v >> 24) & 0xFF])


def _rd_u16le(b: bytes, off: int) -> int:
    return b[off] | (b[off + 1] << 8)


def _rd_u32le(b: bytes, off: int) -> int:
    return b[off] | (b[off + 1] << 8) | (b[off + 2] << 16) | (b[off + 3] << 24)


def _encode_request(verb: int, target: bytes, meta: list, body: bytes) -> bytes:
    parts = [
        _u16le(verb),
        _u16le(0),
        _u32le(len(target)),
        _u32le(len(meta)),
        _u32le(len(body)),
        target,
    ]
    for k, v in meta:
        kb = _to_bytes(k)
        vb = _to_bytes(v)
        parts.append(_u16le(len(kb)))
        parts.append(_u32le(len(vb)))
        parts.append(kb)
        parts.append(vb)
    parts.append(body)
    return b"".join(parts)


def _decode_response(buf: bytes):
    if len(buf) < 12:
        raise EtpError("protocol", "response envelope truncated")
    status = _rd_u16le(buf, 0)
    flags = _rd_u16le(buf, 2)
    meta_count = _rd_u32le(buf, 4)
    body_len = _rd_u32le(buf, 8)
    cur = 12
    meta = []
    for _ in range(meta_count):
        klen = _rd_u16le(buf, cur)
        vlen = _rd_u32le(buf, cur + 2)
        cur += 6
        k = buf[cur : cur + klen]
        cur += klen
        v = buf[cur : cur + vlen]
        cur += vlen
        meta.append((k, v))
    body = buf[cur : cur + body_len]
    return status, flags, meta, body


def _connect_binding(etp_id: str, expected_kind: str) -> int:
    found = _abi.etp_lookup(etp_id)
    if found is None:
        raise EtpError("not_bound", f"etp '{etp_id}' is not bound to this container", 500)
    bidx, actual_kind = found
    if actual_kind != expected_kind:
        raise EtpError(
            "kind_mismatch",
            f"etp '{etp_id}' has kind '{actual_kind}', expected '{expected_kind}'",
            500,
        )
    return bidx


def _call_etp(bidx: int, verb: int, target: bytes, meta: list, body: bytes, out_cap: int = 65536):
    req = _encode_request(verb, target, meta, body)
    res = _abi.etp_call(bidx, req, out_cap)
    if isinstance(res, int):
        if res == -6:
            raise EtpError("budget_exceeded", "etp call budget exceeded (max 64)", 429)
        if res == -5:
            raise EtpError("output_too_small", "etp response exceeded guest buffer", 502)
        raise EtpError("host", f"etp hostcall failed ({res})", 502)
    return _decode_response(res)


def _check_status(status: int, body: bytes) -> None:
    if status == _STATUS_OK:
        return
    msg = body.decode("utf-8") if body else ""
    if status == _STATUS_NOT_FOUND:
        raise EtpError("not_found", "etp resource not found", 404)
    if status == _STATUS_INVALID_REQUEST:
        raise EtpError("invalid_request", msg, 400)
    if status == _STATUS_PERMISSION_DENIED:
        raise EtpError("permission_denied", msg, 403)
    if status == _STATUS_TIMEOUT:
        raise EtpError("timeout", "etp call timed out", 504)
    if status == _STATUS_UNAVAILABLE:
        raise EtpError("unavailable", msg, 503)
    raise EtpError("backend", msg or f"status {status}", 502)


class Postgres:
    def __init__(self, idx: int):
        self._idx = idx
        self._out_cap = DEFAULT_OUT_CAP

    def with_response_cap(self, n: int):
        self._out_cap = max(256, n)
        return self

    def query(self, sql: str, params=None) -> list:
        meta = [("p", str(p)) for p in (params or [])]
        st, _, _, body = _call_etp(self._idx, _VERB_QUERY, sql.encode("utf-8"), meta, b"", self._out_cap)
        _check_status(st, body)
        return json.loads(body.decode("utf-8")) if body else []

    def query_one(self, sql: str, params=None):
        rows = self.query(sql, params)
        return rows[0] if rows else None

    def exec(self, sql: str, params=None) -> int:
        meta = [("p", str(p)) for p in (params or [])]
        st, _, rmeta, body = _call_etp(self._idx, _VERB_EXEC, sql.encode("utf-8"), meta, b"", self._out_cap)
        _check_status(st, body)
        for k, v in rmeta:
            if k.decode("utf-8").lower() == "tag":
                parts = v.decode("utf-8").strip().split()
                if parts and parts[-1].isdigit():
                    return int(parts[-1])
        return 0


def connect_postgres(etp_id: str) -> Postgres:
    return Postgres(_connect_binding(etp_id, "postgres"))


class _Resp2Client:
    def __init__(self, idx: int):
        self._idx = idx
        self._out_cap = DEFAULT_OUT_CAP

    def get(self, key: str):
        st, _, _, body = _call_etp(self._idx, _VERB_GET, key.encode("utf-8"), [], b"", self._out_cap)
        if st == _STATUS_NOT_FOUND:
            return None
        _check_status(st, body)
        return body.decode("utf-8")

    def set(self, key: str, value, ttl=None) -> None:
        meta = [("ttl", str(ttl))] if ttl is not None else []
        st, _, _, body = _call_etp(self._idx, _VERB_SET, key.encode("utf-8"), meta, _to_bytes(value), 256)
        _check_status(st, body)

    def delete(self, key: str) -> int:
        st, _, _, body = _call_etp(self._idx, _VERB_DEL, key.encode("utf-8"), [], b"", 256)
        _check_status(st, body)
        return int(body.decode("utf-8").strip())

    def incr(self, key: str, delta=None) -> int:
        b = str(delta).encode("utf-8") if delta is not None else b""
        st, _, _, body = _call_etp(self._idx, _VERB_INCR, key.encode("utf-8"), [], b, 256)
        _check_status(st, body)
        return int(body.decode("utf-8").strip())

    def expire(self, key: str, ttl: int) -> bool:
        st, _, _, body = _call_etp(self._idx, _VERB_EXPIRE, key.encode("utf-8"), [], str(ttl).encode("utf-8"), 256)
        _check_status(st, body)
        return int(body.decode("utf-8").strip()) == 1

    def hget(self, key: str, field: str):
        st, _, _, body = _call_etp(self._idx, _VERB_HGET, key.encode("utf-8"), [("field", field)], b"", self._out_cap)
        if st == _STATUS_NOT_FOUND:
            return None
        _check_status(st, body)
        return body.decode("utf-8")

    def hset(self, key: str, field: str, value) -> int:
        st, _, _, body = _call_etp(self._idx, _VERB_HSET, key.encode("utf-8"), [("field", field)], _to_bytes(value), 256)
        _check_status(st, body)
        return int(body.decode("utf-8").strip())

    def raw(self, cmd: str, args=None):
        meta = [("a", _to_bytes(a)) for a in (args or [])]
        st, _, _, body = _call_etp(self._idx, _VERB_RAW, cmd.encode("utf-8"), meta, b"", self._out_cap)
        if st == _STATUS_NOT_FOUND:
            return None
        _check_status(st, body)
        return body


class Redis(_Resp2Client):
    pass


class Valkey(_Resp2Client):
    pass


class Dragonfly(_Resp2Client):
    pass


class AwsElastiCache(_Resp2Client):
    pass


class GcpMemorystore(_Resp2Client):
    pass


def connect_redis(etp_id: str) -> Redis:
    return Redis(_connect_binding(etp_id, "redis"))


def connect_valkey(etp_id: str) -> Valkey:
    return Valkey(_connect_binding(etp_id, "valkey"))


def connect_dragonfly(etp_id: str) -> Dragonfly:
    return Dragonfly(_connect_binding(etp_id, "dragonfly"))


def connect_aws_elasticache(etp_id: str) -> AwsElastiCache:
    return AwsElastiCache(_connect_binding(etp_id, "aws_elasticache"))


def connect_gcp_memorystore(etp_id: str) -> GcpMemorystore:
    return GcpMemorystore(_connect_binding(etp_id, "gcp_memorystore"))


class Memcached:
    def __init__(self, idx: int):
        self._idx = idx

    def get(self, key: str):
        st, _, _, body = _call_etp(self._idx, _VERB_GET, key.encode("utf-8"), [], b"")
        if st == _STATUS_NOT_FOUND:
            return None
        _check_status(st, body)
        return body.decode("utf-8")

    def set(self, key: str, value, ttl=None) -> None:
        meta = [("ttl", str(ttl))] if ttl is not None else []
        st, _, _, body = _call_etp(self._idx, _VERB_SET, key.encode("utf-8"), meta, _to_bytes(value), 256)
        _check_status(st, body)

    def delete(self, key: str) -> bool:
        st, _, _, body = _call_etp(self._idx, _VERB_DEL, key.encode("utf-8"), [], b"", 256)
        if st == _STATUS_NOT_FOUND:
            return False
        _check_status(st, body)
        return True


def connect_memcached(etp_id: str) -> Memcached:
    return Memcached(_connect_binding(etp_id, "memcached"))


class ClickHouse:
    def __init__(self, idx: int):
        self._idx = idx

    def query(self, sql: str) -> str:
        st, _, _, body = _call_etp(self._idx, _VERB_QUERY, b"", [], sql.encode("utf-8"))
        if 200 <= st < 300:
            return body.decode("utf-8")
        if st >= 100:
            raise EtpError("backend", f"clickhouse http {st}: {body.decode('utf-8')}", 502)
        _check_status(st, body)
        return body.decode("utf-8")

    def exec(self, sql: str) -> None:
        st, _, _, body = _call_etp(self._idx, _VERB_EXEC, b"", [], sql.encode("utf-8"), 4096)
        if 200 <= st < 300:
            return
        if st >= 100:
            raise EtpError("backend", f"clickhouse http {st}: {body.decode('utf-8')}", 502)
        _check_status(st, body)


def connect_clickhouse(etp_id: str) -> ClickHouse:
    return ClickHouse(_connect_binding(etp_id, "clickhouse"))


class Nats:
    def __init__(self, idx: int):
        self._idx = idx

    def publish(self, subject: str, payload) -> None:
        st, _, _, body = _call_etp(self._idx, _VERB_PUBLISH, subject.encode("utf-8"), [], _to_bytes(payload), 256)
        _check_status(st, body)


def connect_nats(etp_id: str) -> Nats:
    return Nats(_connect_binding(etp_id, "nats"))


class HttpReply:
    def __init__(self, status: int, headers: dict, body: bytes):
        self.status = status
        self.headers = headers
        self.body = body

    def text(self) -> str:
        return self.body.decode("utf-8")

    def json(self):
        return json.loads(self.text())


class HttpCall:
    def __init__(self, idx: int, verb: int, path: str):
        self._idx = idx
        self._verb = verb
        self._path = path
        self._headers = []
        self._body = b""
        self._out_cap = DEFAULT_OUT_CAP

    def header(self, name: str, value: str):
        self._headers.append((name, value))
        return self

    def body(self, data):
        self._body = _to_bytes(data)
        return self

    def json(self, value):
        self._body = json.dumps(value).encode("utf-8")
        self._headers.append(("content-type", "application/json"))
        return self

    def send(self) -> HttpReply:
        st, _, rmeta, body = _call_etp(
            self._idx, self._verb, self._path.encode("utf-8"), self._headers, self._body, self._out_cap
        )
        if st < 100:
            _check_status(st, body)
        hdrs = {k.decode("utf-8").lower(): v.decode("utf-8") for k, v in rmeta}
        return HttpReply(st, hdrs, body)


class HttpFaas:
    def __init__(self, idx: int):
        self._idx = idx

    def get(self, path: str) -> HttpCall:
        return HttpCall(self._idx, _VERB_HTTP_GET, path)

    def post(self, path: str) -> HttpCall:
        return HttpCall(self._idx, _VERB_HTTP_POST, path)

    def put(self, path: str) -> HttpCall:
        return HttpCall(self._idx, _VERB_HTTP_PUT, path)

    def delete(self, path: str) -> HttpCall:
        return HttpCall(self._idx, _VERB_HTTP_DELETE, path)

    def patch(self, path: str) -> HttpCall:
        return HttpCall(self._idx, _VERB_HTTP_PATCH, path)

    def invoke(self, path: str) -> HttpCall:
        return HttpCall(self._idx, _VERB_INVOKE, path)


def connect_http_faas(etp_id: str) -> HttpFaas:
    return HttpFaas(_connect_binding(etp_id, "http_faas"))


class Vault:
    def __init__(self, idx: int):
        self._idx = idx

    def get(self, path: str) -> HttpCall:
        return HttpCall(self._idx, _VERB_HTTP_GET, path)

    def post(self, path: str) -> HttpCall:
        return HttpCall(self._idx, _VERB_HTTP_POST, path)

    def put(self, path: str) -> HttpCall:
        return HttpCall(self._idx, _VERB_HTTP_PUT, path)

    def delete(self, path: str) -> HttpCall:
        return HttpCall(self._idx, _VERB_HTTP_DELETE, path)


def connect_vault(etp_id: str) -> Vault:
    return Vault(_connect_binding(etp_id, "vault"))
