# Velda Container SDK

Language SDKs and the frozen ABI v1 specification for **Velda Edge** Serverless Containers and `custom_script` Plugins.

## Architecture Principles

- **Zero raw sockets, zero filesystem, zero network syscalls**: Containers run inside `velda-container`'s deterministic Wasm/x86-64 sandbox.
- **Explicit capability-based ETP bindings**: All external I/O (databases, caches, queues, HTTP FaaS, Vault) goes through pre-warmed Edge Transport Pools bound by `etp_id` on the Control Plane:
  ```rust
  let pg = velda_sdk::connect::<Postgres>("pg-orders")?;
  let cache = velda_sdk::connect::<Redis>("redis-edge")?;
  ```
- **Exact ETP types**: No generic `Kv`/`Db` abstractions—connect explicitly to `Postgres`, `Redis`, `Valkey`, `Dragonfly`, `AwsElastiCache`, `GcpMemorystore`, `Memcached`, `ClickHouse`, `Nats`, `HttpFaas`, or `Vault`.
- **Single-shot hostcalls, dev-owned retries**: `velda::etp_call` never retries silently; containers implement their own retry policy within the 64-call per-request budget.
- **Zero `memory.grow`**: `velda-sdk` ships a per-request static `BumpAllocator<N>` that resets cleanly at request boundaries, guaranteeing O(1) allocation and zero leaks across pooled instances.

## Quickstart (Rust)

### 1. Serverless Container (`#[container]`)

```rust
use serde::Serialize;
use velda_sdk::{FromRow, Postgres, Redis, Request, Response, Result, connect, container};

#[derive(FromRow, Serialize)]
struct Order {
    id: i64,
    total_cents: i64,
    status: String,
}

#[container]
fn handle(req: Request) -> Result<Response> {
    let pg = connect::<Postgres>("pg-orders")?;
    let redis = connect::<Redis>("redis-edge")?;

    let rows: Vec<Order> = pg.query_all(
        "WITH recent AS (
             SELECT id, total_cents, status FROM orders WHERE user_id = $1
             ORDER BY created_at DESC LIMIT 10
         )
         SELECT id, total_cents, status FROM recent",
        &[&42i64],
    )?;

    let hits = redis.incr("orders:hits")?;
    velda_sdk::log!("served {} orders (hits={})", rows.len(), hits);
    Ok(Response::json(200, &rows))
}
```

### 2. Inline Middleware (`#[script]`)

```rust
use velda_sdk::{Action, Request, script};

#[script(headers = ref_mut, body = none)]
fn handle(mut req: Request) -> Action {
    let expected = req.env("API_KEY").unwrap_or("demo-key");
    match req.header("x-api-key") {
        Some(ref key) if key == expected => {
            req.set_header("x-auth-verified", "1");
            Action::Continue
        }
        _ => Action::reject(401, "missing or invalid x-api-key"),
    }
}
```

### 3. Build `.wasm` Artifacts

```bash
rustup target add wasm32-unknown-unknown
cargo build --target wasm32-unknown-unknown --release
```

Artifacts are emitted to `target/wasm32-unknown-unknown/release/*.wasm` and can be uploaded directly to Velda Control Plane (or pulled from Git CI releases).

## Repository Layout

- `spec/abi-v1.md` — Frozen ABI v1 binary specification shared across all language SDKs.
- `rust/velda-sdk` — Rust SDK crate (`Request`, `Response`, `Action`, `connect::<T>`, ETP clients, `BumpAllocator`).
- `rust/velda-sdk-macros` — `#[container]`, `#[script(...)]`, and `#[derive(FromRow)]`.
- `rust/examples/` — Ready-to-deploy examples (`hello-worker`, `etp-demo`, `auth-guard`).
