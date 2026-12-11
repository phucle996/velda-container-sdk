#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
if [[ ! -d "$ROOT_DIR/js/velda-sdk/node_modules" ]]; then
  (cd "$ROOT_DIR/js/velda-sdk" && npm install --no-audit --no-fund)
fi
if [[ ! -f "$ROOT_DIR/js/runtime/velda-js-runtime.wasm" ]]; then
  "$ROOT_DIR/js/runtime/build-runtime.sh"
fi
exec node "$ROOT_DIR/js/velda-sdk/bin/velda-build-js.mjs" "$@"
