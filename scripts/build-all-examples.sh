#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT_DIR="${1:-$ROOT_DIR/dist}"
mkdir -p "$OUT_DIR"/{rust,go,js,python,java,c,zig,as,lua}

echo "=== Building Rust examples ==="
"$ROOT_DIR/scripts/velda-build" rust hello-worker -o "$OUT_DIR/rust/hello-worker.wasm"
"$ROOT_DIR/scripts/velda-build" rust etp-demo     -o "$OUT_DIR/rust/etp-demo.wasm"
"$ROOT_DIR/scripts/velda-build" rust auth-guard   -o "$OUT_DIR/rust/auth-guard.wasm"

echo "=== Building Go (TinyGo) examples ==="
"$ROOT_DIR/scripts/velda-build" go "$ROOT_DIR/go/examples/hello-worker" -o "$OUT_DIR/go/hello-worker.wasm"
"$ROOT_DIR/scripts/velda-build" go "$ROOT_DIR/go/examples/etp-demo"     -o "$OUT_DIR/go/etp-demo.wasm"
"$ROOT_DIR/scripts/velda-build" go "$ROOT_DIR/go/examples/auth-guard"   -o "$OUT_DIR/go/auth-guard.wasm" --script --headers=ref_mut --body=none

echo "=== Building JS/TS (QuickJS-NG) examples ==="
"$ROOT_DIR/scripts/velda-build" js "$ROOT_DIR/js/examples/hello-worker/index.ts" -o "$OUT_DIR/js/hello-worker.wasm"
"$ROOT_DIR/scripts/velda-build" js "$ROOT_DIR/js/examples/etp-demo/index.ts"     -o "$OUT_DIR/js/etp-demo.wasm"
"$ROOT_DIR/scripts/velda-build" js "$ROOT_DIR/js/examples/auth-guard/index.ts"   -o "$OUT_DIR/js/auth-guard.wasm" --script --headers=ref_mut --body=none

echo "=== Building Python 3 (PocketPy) examples ==="
"$ROOT_DIR/scripts/velda-build" py "$ROOT_DIR/python/examples/hello-worker/main.py" -o "$OUT_DIR/python/hello-worker.wasm"
"$ROOT_DIR/scripts/velda-build" py "$ROOT_DIR/python/examples/etp-demo/main.py"     -o "$OUT_DIR/python/etp-demo.wasm"
"$ROOT_DIR/scripts/velda-build" py "$ROOT_DIR/python/examples/auth-guard/main.py"   -o "$OUT_DIR/python/auth-guard.wasm" --script --headers=ref_mut --body=none

echo "=== Building Java 21 (TeaVM) examples ==="
"$ROOT_DIR/scripts/velda-build" java "$ROOT_DIR/java/examples/hello-worker" -o "$OUT_DIR/java/hello-worker.wasm"
"$ROOT_DIR/scripts/velda-build" java "$ROOT_DIR/java/examples/etp-demo"     -o "$OUT_DIR/java/etp-demo.wasm"
"$ROOT_DIR/scripts/velda-build" java "$ROOT_DIR/java/examples/auth-guard"   -o "$OUT_DIR/java/auth-guard.wasm" --script --headers=ref_mut --body=none

echo "=== Building C examples ==="
"$ROOT_DIR/scripts/velda-build" c "$ROOT_DIR/c/examples/hello-worker.c" -o "$OUT_DIR/c/hello-worker.wasm"
"$ROOT_DIR/scripts/velda-build" c "$ROOT_DIR/c/examples/etp-demo.c"     -o "$OUT_DIR/c/etp-demo.wasm"
"$ROOT_DIR/scripts/velda-build" c "$ROOT_DIR/c/examples/auth-guard.c"   -o "$OUT_DIR/c/auth-guard.wasm" --script --headers=ref_mut --body=none

echo "=== Building Zig examples ==="
"$ROOT_DIR/scripts/velda-build" zig "$ROOT_DIR/zig/examples/hello-worker.zig" -o "$OUT_DIR/zig/hello-worker.wasm"
"$ROOT_DIR/scripts/velda-build" zig "$ROOT_DIR/zig/examples/etp-demo.zig"     -o "$OUT_DIR/zig/etp-demo.wasm"
"$ROOT_DIR/scripts/velda-build" zig "$ROOT_DIR/zig/examples/auth-guard.zig"   -o "$OUT_DIR/zig/auth-guard.wasm" --script --headers=ref_mut --body=none

echo "=== Building AssemblyScript examples ==="
"$ROOT_DIR/scripts/velda-build" as "$ROOT_DIR/assemblyscript/examples/hello-worker.ts" -o "$OUT_DIR/as/hello-worker.wasm"
"$ROOT_DIR/scripts/velda-build" as "$ROOT_DIR/assemblyscript/examples/etp-demo.ts"     -o "$OUT_DIR/as/etp-demo.wasm"
"$ROOT_DIR/scripts/velda-build" as "$ROOT_DIR/assemblyscript/examples/auth-guard.ts"   -o "$OUT_DIR/as/auth-guard.wasm" --script --headers=ref_mut --body=none

echo "=== Building Lua 5.4 examples ==="
"$ROOT_DIR/scripts/velda-build" lua "$ROOT_DIR/lua/examples/hello-worker.lua" -o "$OUT_DIR/lua/hello-worker.wasm"
"$ROOT_DIR/scripts/velda-build" lua "$ROOT_DIR/lua/examples/etp-demo.lua"     -o "$OUT_DIR/lua/etp-demo.wasm"
"$ROOT_DIR/scripts/velda-build" lua "$ROOT_DIR/lua/examples/auth-guard.lua"   -o "$OUT_DIR/lua/auth-guard.wasm" --script --headers=ref_mut --body=none

echo "=== All 27 Wasm artifacts built in $OUT_DIR ==="
ls -lh "$OUT_DIR"/*/*.wasm
