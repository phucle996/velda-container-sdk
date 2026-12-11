#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT_DIR="${1:-$ROOT_DIR/dist}"
mkdir -p "$OUT_DIR"/{rust,go,js,python}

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

echo "=== Building Python (PocketPy) examples ==="
"$ROOT_DIR/scripts/velda-build" py "$ROOT_DIR/python/examples/hello-worker/main.py" -o "$OUT_DIR/python/hello-worker.wasm"
"$ROOT_DIR/scripts/velda-build" py "$ROOT_DIR/python/examples/etp-demo/main.py"     -o "$OUT_DIR/python/etp-demo.wasm"
"$ROOT_DIR/scripts/velda-build" py "$ROOT_DIR/python/examples/auth-guard/main.py"   -o "$OUT_DIR/python/auth-guard.wasm" --script --headers=ref_mut --body=none

echo "=== All 12 Wasm artifacts built in $OUT_DIR ==="
ls -lh "$OUT_DIR"/*/*.wasm
