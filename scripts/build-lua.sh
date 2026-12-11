#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
if [[ ! -f "$ROOT_DIR/lua/runtime/velda-lua-runtime.wasm" ]]; then
  "$ROOT_DIR/lua/runtime/build-runtime.sh"
fi
exec python3 "$ROOT_DIR/lua/velda_sdk/velda_build_lua.py" "$@"
