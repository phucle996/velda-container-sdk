# Velda Container SDK

Polyglot SDKs, unified Wasm build scripts (`scripts/velda-build`), and the frozen ABI v1 specification for **Velda Edge** Serverless Containers and `custom_script` Plugins.

Every supported language — **Rust, Go (TinyGo), JavaScript/TypeScript ("Node.js" style), and Python 3** — compiles down to the **exact same zero-WASI, zero-`memory.grow` `.wasm` ABI v1 artifact**, AOT-compiled to `native_x86_64` by `velda-container`.

## Supported Languages & Measured Performance (`native_x86_64`)

| Language | Compiler / Embedded Engine | Build Command | `.wasm` (zstd) | `auth-guard` p50 | `hello-worker` p50 |
|---|---|---|---|---|---|
| **Rust** | `rustc` (`wasm32-unknown-unknown`) | `scripts/velda-build rust <pkg> -o out.wasm` | 4.8 – 17 KB | **0.70 µs** | **3.53 µs** |
| **Go** | TinyGo (`-target=wasm-unknown`) | `scripts/velda-build go <dir> -o out.wasm` | 8.5 – 245 KB | **6.30 µs** | **68.76 µs** |
| **JS / TS** | `esbuild` + QuickJS-NG v0.18.0 | `scripts/velda-build js <entry.ts> -o out.wasm` | ~280 KB | **10.99 µs** | **63.38 µs** |
| **Python 3** | `velda-build-py` + PocketPy v2.2.0 | `scripts/velda-build py <main.py> -o out.wasm` | ~218 KB | **19.59 µs** | **35.68 µs** |

> JS/TS and Python builds inject your bundled code directly into the prebuilt zero-WASI bare-Wasm runtime (`js/runtime/velda-js-runtime.wasm`, `python/runtime/velda-py-runtime.wasm`) in **< 50 ms** — no C/Rust/Zig compiler needed on developer machines. Both runtimes are reproducibly buildable from source via `*/runtime/build-runtime.sh`.

## Shared Architecture Principles

- **Zero raw sockets, zero filesystem, zero WASI**: Only the 4 `velda::*` ABI imports are permitted (`header_get`, `header_set`, `header_del`, `etp_call`).
- **Explicit capability-based ETP bindings**: Every external service (databases, caches, queues, HTTP FaaS, Vault) is bound by `etp_id` on Control Plane and resolved in ~1 ns from read-only `BakedEtpTable`.
- **Exact ETP types**: No generic `Kv` or `Db` wrappers — connect explicitly to `Postgres`, `Redis`, `Valkey`, `Dragonfly`, `AwsElastiCache`, `GcpMemorystore`, `Memcached`, `ClickHouse`, `Nats`, `HttpFaas`, or `Vault`.
- **Single-shot hostcalls, dev-owned retries**: `velda::etp_call` never retries silently; containers control their own retry/backoff logic within the hard ceiling of **64 ETP calls/request**.

---

## Quickstart by Language

### Rust (`rust/`)

```rust
use velda_sdk::{HttpFaas, Request, Response, Result, connect, container};

#[container]
fn handle(req: Request) -> Result<Response> {
    let faas = connect::<HttpFaas>("echo-faas")?;
    let reply = faas.post("/sdk-echo").body(b"hello".to_vec()).send()?;
    Ok(Response::ok(reply.text().unwrap_or("")))
}
```

```bash
./scripts/velda-build rust rust/examples/etp-demo -o dist/etp-demo.wasm
```

### Go (`go/` — TinyGo)

```go
package main

import "github.com/phucle996/velda-container-sdk/go/velda"

func init() {
	velda.HandleContainer(func(req *velda.Request) velda.Response {
		faas, err := velda.ConnectHttpFaas("echo-faas")
		if err != nil {
			return velda.ErrResponse(err)
		}
		reply, err := faas.Post("/go-sdk-echo").Body([]byte("hello")).Send()
		if err != nil {
			return velda.ErrResponse(err)
		}
		return velda.OK(string(reply.Body))
	})
}

func main() {}
```

```bash
./scripts/velda-build go go/examples/etp-demo -o dist/etp-demo.wasm
# For custom_script plugins (appends velda_meta section):
./scripts/velda-build go go/examples/auth-guard -o dist/auth-guard.wasm --script --headers=ref_mut --body=none
```

### JavaScript / TypeScript (`js/`)

```ts
import { Response, connectHttpFaas, defineContainer, log } from "@velda/sdk";

defineContainer((req) => {
  const faas = connectHttpFaas("echo-faas");
  const reply = faas.post("/js-sdk-echo").body("hello from ts").send();
  log(`status=${reply.status}`);
  return Response.json(200, { status: reply.status, body: reply.text() });
});
```

```bash
./scripts/velda-build js js/examples/etp-demo/index.ts -o dist/etp-demo.wasm
./scripts/velda-build js js/examples/auth-guard/index.ts -o dist/auth-guard.wasm --script --headers=ref_mut --body=none
```

### Python 3 (`python/`)

```python
import velda
from velda import Request, Response, connect_http_faas

@velda.container
def handle(req: Request) -> Response:
    faas = connect_http_faas("echo-faas")
    reply = faas.post("/py-sdk-echo").body("hello from python").send()
    velda.log(f"status={reply.status}")
    return Response.json(200, {"status": reply.status, "body": reply.text()})
```

```bash
./scripts/velda-build py python/examples/etp-demo/main.py -o dist/etp-demo.wasm
./scripts/velda-build py python/examples/auth-guard/main.py -o dist/auth-guard.wasm --script --headers=ref_mut --body=none
```

---

## Build All 12 Example `.wasm` Artifacts

```bash
./scripts/build-all-examples.sh ./dist
```

## Repository Layout

- `spec/abi-v1.md` — Frozen ABI v1 binary specification.
- `scripts/` — Unified `velda-build` CLI and per-language build scripts (`rust`, `go`, `js`, `py`).
- `rust/` — Rust SDK (`velda-sdk`, `velda-sdk-macros`, `BumpAllocator`, 3 examples).
- `go/` — Go SDK for TinyGo (`velda` package, 3 examples).
- `js/` — TypeScript/JS SDK (`@velda/sdk`), `esbuild` Wasm packer, QuickJS-NG bare-Wasm runtime + source, 3 examples.
- `python/` — Python 3 SDK (`velda.py`), `velda-build-py` packer, PocketPy bare-Wasm runtime + source, 3 examples.
