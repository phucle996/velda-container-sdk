local abi = _velda_abi

local METHODS = {
  [1] = "GET", [2] = "POST", [3] = "PUT", [4] = "DELETE",
  [5] = "HEAD", [6] = "OPTIONS", [7] = "PATCH",
}

velda = {
  VERB_GET = 1, VERB_SET = 2, VERB_DEL = 3, VERB_INCR = 4, VERB_EXPIRE = 5,
  VERB_HGET = 6, VERB_HSET = 7, VERB_QUERY = 10, VERB_EXEC = 11, VERB_PUBLISH = 31,
  VERB_INVOKE = 40, VERB_HTTP_GET = 41, VERB_HTTP_POST = 42, VERB_HTTP_PUT = 43,
  VERB_HTTP_DELETE = 44, VERB_HTTP_PATCH = 45, VERB_RAW = 255,
}

function velda.env(key, default)
  local v = abi.env(key)
  if v == nil then return default end
  return v
end

function velda.log(msg) abi.log(tostring(msg)) end

local function make_request()
  return {
    phase = function() return abi.phase() end,
    method = function() return METHODS[abi.method()] or "UNKNOWN" end,
    status = function() return abi.status() end,
    path = function() return abi.path() end,
    query = function() return abi.query() end,
    client_ip = function() return abi.client_ip() end,
    body = function() return abi.body() end,
    env = function(_, key, default) return velda.env(key, default) end,
    header = function(_, name) return abi.header_get(name) end,
    set_header = function(_, name, val) abi.header_set(name, val) end,
    del_header = function(_, name) abi.header_del(name) end,
  }
end

function velda.respond(status, body) return { kind = "respond", status = status, body = body or "" } end
function velda.ok(body) return velda.respond(200, body) end
function velda.continue() return { kind = "continue" } end
function velda.reject(status, msg) return { kind = "reject", status = status, body = msg or "" } end

local function encode_req(verb, target, meta, body)
  target = target or ""
  body = body or ""
  meta = meta or {}
  local parts = { string.pack("<HHI4I4I4", verb, 0, #target, #meta, #body), target }
  for i = 1, #meta do
    local k, v = tostring(meta[i][1]), tostring(meta[i][2])
    parts[#parts + 1] = string.pack("<HI4", #k, #v)
    parts[#parts + 1] = k
    parts[#parts + 1] = v
  end
  parts[#parts + 1] = body
  return table.concat(parts)
end

local function decode_resp(buf)
  if #buf < 12 then return nil, "response truncated" end
  local st, flags, mcnt, blen, cur = string.unpack("<HHI4I4", buf)
  local meta = {}
  for i = 1, mcnt do
    local kl, vl
    kl, vl, cur = string.unpack("<HI4", buf, cur)
    local k = buf:sub(cur, cur + kl - 1); cur = cur + kl
    local v = buf:sub(cur, cur + vl - 1); cur = cur + vl
    meta[k:lower()] = v
  end
  local body = buf:sub(cur, cur + blen - 1)
  return { status = st, flags = flags, meta = meta, body = body }, nil
end

local function connect_kind(etp_id, expected_kind)
  local bidx, kind = abi.etp_lookup(etp_id)
  if bidx == nil then return nil, "etp '" .. etp_id .. "' is not bound" end
  if kind ~= expected_kind then
    return nil, "etp '" .. etp_id .. "' has kind '" .. kind .. "', expected '" .. expected_kind .. "'"
  end
  return {
    binding_idx = bidx,
    invoke = function(self, verb, target, meta, body, out_cap)
      local req = encode_req(verb, target, meta, body)
      local raw = abi.etp_call(self.binding_idx, req, out_cap or 65536)
      if type(raw) == "number" then return nil, "etp hostcall error " .. tostring(raw) end
      return decode_resp(raw)
    end,
    post = function(self, path, body, headers)
      return self:invoke(velda.VERB_HTTP_POST, path, headers, body)
    end,
    get = function(self, path, headers)
      return self:invoke(velda.VERB_HTTP_GET, path, headers, "")
    end,
  }, nil
end

function velda.connect_postgres(id) return connect_kind(id, "postgres") end
function velda.connect_redis(id) return connect_kind(id, "redis") end
function velda.connect_valkey(id) return connect_kind(id, "valkey") end
function velda.connect_dragonfly(id) return connect_kind(id, "dragonfly") end
function velda.connect_aws_elasticache(id) return connect_kind(id, "aws_elasticache") end
function velda.connect_gcp_memorystore(id) return connect_kind(id, "gcp_memorystore") end
function velda.connect_memcached(id) return connect_kind(id, "memcached") end
function velda.connect_clickhouse(id) return connect_kind(id, "clickhouse") end
function velda.connect_nats(id) return connect_kind(id, "nats") end
function velda.connect_http_faas(id) return connect_kind(id, "http_faas") end
function velda.connect_vault(id) return connect_kind(id, "vault") end

local _handler = nil
function velda.handle(fn) _handler = fn end

function __velda_dispatch()
  if not _handler then return abi.respond(500, '{"error":"no lua handler registered"}') end
  local res = _handler(make_request())
  if res.kind == "continue" then return 0 end
  if res.kind == "reject" then return abi.reject(res.status, res.body) end
  return abi.respond(res.status or 200, res.body or "")
end
