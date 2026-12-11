# Velda Container SDK

Polyglot SDKs, unified Wasm build scripts (`scripts/velda-build`), and the frozen ABI v1 specification for **Velda Edge** Serverless Containers and `custom_script` Plugins.

Every supported language — **C/C++, Rust, Zig, AssemblyScript, Go, JavaScript/TypeScript ("Node.js"), Lua 5.4, Python 3, and Java 21 / Kotlin (JVM)** — compiles down to the **exact same zero-WASI, zero-`memory.grow` `.wasm` ABI v1 artifact**, AOT-compiled to `native_x86_64` by `velda-container`.

## Supported Languages & Measured Performance (`native_x86_64`)

| Language | Compiler / Embedded Engine | Build Command | `.wasm` (zstd) | `auth-guard` p50 | `hello-worker` p50 |
|---|---|---|---|---:|---:|
| **C / C++** | `zig cc` / `clang` (`velda.h`) | `scripts/velda-build c <file.c\|cpp> -o out.wasm` | 0.8 – 1.1 KB | **0.29 µs** | **1.97 µs** |
| **Rust** | `rustc` (`wasm32-unknown-unknown`) | `scripts/velda-build rust <pkg> -o out.wasm` | 4.8 – 17 KB | **0.66 µs** | **3.67 µs** |
| **Zig** | `zig build-exe` (`wasm32-freestanding`) | `scripts/velda-build zig <file.zig> -o out.wasm` | 1.2 – 1.6 KB | **0.79 µs** | **3.28 µs** |
| **AssemblyScript** | `asc` (bare-Wasm TS) | `scripts/velda-build as <entry.ts> -o out.wasm` | ~2.4 KB | **2.88 µs** | **9.11 µs** |
| **Go** | TinyGo (`-target=wasm-unknown`) | `scripts/velda-build go <dir> -o out.wasm` | 8.6 – 245 KB | **6.19 µs** | **70.69 µs** |
| **JS / TS** | `esbuild` + QuickJS-NG v0.18.0 | `scripts/velda-build js <entry.ts> -o out.wasm` | ~286 KB | **11.15 µs** | **71.46 µs** |
| **Lua 5.4** | `velda-build-lua` + Lua 5.4.7 | `scripts/velda-build lua <file.lua> -o out.wasm` | ~91 KB | **14.33 µs** | **17.93 µs** |
| **Python 3** | `velda-build-py` + PocketPy v2.2.0 | `scripts/velda-build py <main.py> -o out.wasm` | ~218 KB | **19.68 µs** | **36.42 µs** |
| **Java 21 / JVM** | TeaVM 0.17.0 C → `zig cc` Wasm MVP | `scripts/velda-build java <mvn-dir> -o out.wasm` | 27 – 32 KB | **84.43 µs** | **104.34 µs** |

> For **JS/TS**, **Python**, and **Lua**, `scripts/velda-build` injects your code into prebuilt zero-WASI bare-Wasm runtimes (`*/runtime/velda-*-runtime.wasm`) in **10–50 ms** — no C/Rust/Zig compiler needed on developer machines. Every runtime is also reproducibly buildable from source via `*/runtime/build-runtime.sh`.

## Shared Architecture Principles

- **Zero raw sockets, zero filesystem, zero WASI**: Only the 4 `velda::*` ABI imports are permitted (`header_get`, `header_set`, `header_del`, `etp_call`).
- **Explicit capability-based ETP bindings**: External services (databases, caches, queues, HTTP FaaS, Vault) are bound by `etp_id` on Control Plane and resolved in ~1 ns from read-only `BakedEtpTable`.
- **Exact ETP types**: No generic `Kv` or `Db` wrappers — connect explicitly to `Postgres`, `Redis`, `Valkey`, `Dragonfly`, `AwsElastiCache`, `GcpMemorystore`, `Memcached`, `ClickHouse`, `Nats`, `HttpFaas`, or `Vault`.
- **Single-shot hostcalls, dev-owned retries**: `velda::etp_call` never retries silently; containers control their own retry/backoff logic within the hard ceiling of **64 ETP calls/request**.

## Build All 27 Example `.wasm` Artifacts

```bash
./scripts/build-all-examples.sh ./dist
```

## Repository Layout

- `spec/abi-v1.md` — Frozen ABI v1 binary specification.
- `scripts/` — Unified `velda-build` CLI and per-language build scripts (`rust`, `go`, `js`, `py`, `java`, `c`, `zig`, `as`, `lua`).
- `rust/` — Rust SDK (`velda-sdk`, `velda-sdk-macros`, `BumpAllocator`, 3 examples).
- `go/` — Go SDK for TinyGo (`velda` package, 3 examples).
- `js/` — TypeScript/JS SDK (`@velda/sdk`), `esbuild` packer, QuickJS-NG bare-Wasm runtime + source, 3 examples.
- `python/` — Python 3 SDK (`velda.py`), `velda-build-py` packer, PocketPy bare-Wasm runtime + source, 3 examples.
- `java/` — Java 21 / JVM SDK (`dev.velda.sdk`), TeaVM C → bare-Wasm MVP bridge + 3 Maven examples (compatible with Kotlin too).
- `c/` — Single-header C11/C++20 SDK (`c/include/velda.h`) + 3 examples.
- `zig/` — Idiomatic Zig SDK (`zig/velda.zig`) + 3 examples.
- `assemblyscript/` — Bare-Wasm TypeScript SDK (`assemblyscript/sdk/velda.ts`) + 3 examples.
- `lua/` — Lua 5.4 SDK (`velda.lua`), `velda-build-lua` packer, Lua 5.4.7 bare-Wasm runtime + source, 3 examples.
