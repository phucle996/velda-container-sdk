# Velda Container ABI v1 Specification

Frozen host/guest binary contract between `velda-edge` (`velda-container`) and guest `.wasm` artifacts compiled via `velda-container-sdk`.

## 1. Required Guest Exports

| Export | Kind | Signature | Purpose |
|---|---|---|---|
| `memory` | Memory | 1 linear memory | Guest linear memory (static `initial_pages`, `memory.grow` always returns `-1`) |
| `velda_arena_ptr` | Func | `() -> i32` | Base address of mutable guest exchange arena (`>= __velda_rodata_end`) |
| `velda_arena_len` | Func | `() -> i32` | Byte length of guest exchange arena |
| `velda_handle` | Func | `(ctx_ptr: i32) -> i32` | Request entrypoint returning `0` (`Continue`), `1` (`Respond`), or `2` (`Reject`) |
| `_initialize` | Func (optional) | `() -> ()` | Standard Wasm Reactor one-time initializer called once at instance creation (used by TinyGo, QuickJS-NG, PocketPy, C/Zig) |

Optional custom section for `custom_script` plugins (mandatory for middleware plugins, omitted for serverless containers):
- Section name: `velda_meta` (16 bytes)
- `[0..4]`: magic `b"VLDM"`
- `[4]`: `abi_version = 1`
- `[5]`: `header_mode` (`0=None, 1=Ref, 2=RefMut, 3=Clone, 4=CloneMut`)
- `[6]`: `body_mode` (`0=None, 1=Clone, 2=CloneMut`)
- `[7]`: `reserved = 0`
- `[8..12]`: `header_max_bytes: u32` (LE)
- `[12..16]`: `body_max_bytes: u32` (LE)

## 2. Allowed Host Imports (`module = "velda"`)

All other imports (WASI, POSIX FD, sockets) are rejected statically at load time.

| Name | Signature | Notes |
|---|---|---|
| `header_get` | `(name_ptr, name_len, out_ptr, out_cap) -> i32` | Returns bytes written (`>= 0`) or negative error |
| `header_set` | `(name_ptr, name_len, val_ptr, val_len) -> i32` | Requires `RefMut` header mode |
| `header_del` | `(name_ptr, name_len) -> i32` | Requires `RefMut` header mode |
| `etp_call` | `(binding_idx, req_ptr, req_len, out_ptr, out_cap) -> i32` | Non-blocking stackful fiber yield; hard cap 64 calls/request; single-shot (no automatic host retry) |

### `etp_call` Return Codes
- `>= 0`: byte length of binary Response Envelope written into `[out_ptr .. out_ptr + rv]`
- `-1`: invalid `binding_idx`
- `-2`: ETP calls disabled in this context
- `-3`: invalid memory range or read-only write
- `-4`: malformed Request Envelope or request > 1 MiB
- `-5`: response larger than `out_cap`
- `-6`: exceeded hard cap of 64 ETP calls per request
- `-7`: internal host error

## 3. Exchange Arena & `CtxHeader` (96 bytes at `ctx_ptr`, all `u32` LE)

| Offset | Field | Description |
|---|---|---|
| `0` | `phase` | `0=pre_route`, `1=pre_upstream`, `2=post_response` |
| `4` | `method` | Canonical HTTP method enum (`1=GET, 2=POST, 3=PUT, 4=DELETE, 5=HEAD, 6=OPTIONS, 7=PATCH, ...`) |
| `8` | `status` | Response status code (`post_response` only) |
| `12..20` | `path_ptr`, `path_len` | UTF-8 request path |
| `20..28` | `query_ptr`, `query_len` | Raw query string (without `?`) |
| `28..36` | `client_ip_ptr`, `client_ip_len` | Formatted client IP |
| `36..44` | `header_buf_ptr`, `header_buf_len` | Flat cloned header table (if `header_mode` is `Clone`/`CloneMut`) |
| `44..52` | `body_ptr`, `body_len` | Cloned request/response body (if `body_mode` is `Clone`/`CloneMut`) |
| `52..64` | `mut_log_ptr`, `mut_log_cap`, `mut_log_len` | Guest writes mutation records and stores total byte length in `mut_log_len` |
| `64..80` | `log_buf_ptr`, `log_buf_cap`, `log_written`, `log_flags` | Zero-hostcall log buffer (`bit 0` of `log_flags` = truncated) |
| `80..88` | `env_buf_ptr`, `env_buf_len` | Read-only `BakedEnvTable` |
| `88..96` | `etp_buf_ptr`, `etp_buf_len` | Read-only `BakedEtpTable` |

## 4. Read-Only Tables

### `BakedEnvTable`
- `[0..4]`: `count: u32`
- `[4 .. 4 + count * 16]`: entries `(name_len: u32, val_len: u32, name_off: u32, val_off: u32)` (offsets relative to `env_buf_ptr`)
- Followed by contiguous UTF-8 bytes

### `BakedEtpTable`
- `[0..4]`: `count: u32`
- `[4 .. 4 + count * 16]`: entries `(id_off: u32, id_len: u16, kind_len: u16, kind_off: u32, binding_idx: u16, reserved: u16)` (offsets relative to `etp_buf_ptr`)
- Followed by contiguous UTF-8 bytes (`etp_id` and canonical `EtpKind` string such as `"postgres"`, `"redis"`, `"valkey"`, `"http_faas"`)

## 5. Unified Binary ETP Envelope

### Request Envelope
- `[0..2]`: `verb: u16`
- `[2..4]`: `flags: u16`
- `[4..8]`: `target_len: u32`
- `[8..12]`: `meta_count: u32`
- `[12..16]`: `body_len: u32`
- `target[target_len]`
- `meta_count` entries of `(k_len: u16, v_len: u32, key[k_len], val[v_len])`
- `body[body_len]`

### Response Envelope
- `[0..2]`: `status: u16` (`0=OK, 1=NotFound, 2=InvalidRequest, 3=PermissionDenied, 4=Timeout, 5=BackendError, 6=Unavailable`, or HTTP status `100..599`)
- `[2..4]`: `flags: u16`
- `[4..8]`: `meta_count: u32`
- `[8..12]`: `body_len: u32`
- `meta_count` entries of `(k_len: u16, v_len: u32, key[k_len], val[v_len])`
- `body[body_len]`

## 6. Mutation Log Opcodes

- `1` (`OP_HEADER_SET`): `[1u8][klen: u16][vlen: u16][key][val]`
- `2` (`OP_HEADER_DEL`): `[2u8][klen: u16][key]`
- `3` (`OP_BODY_SET`): `[3u8][blen: u32][body]`
- `4` (`OP_RESPOND`): `[4u8][status: u16][blen: u32][body]`
- `5` (`OP_REJECT`): `[5u8][status: u16][mlen: u32][msg]`
- `6` (`OP_SET_STATUS`): `[6u8][status: u16]`
