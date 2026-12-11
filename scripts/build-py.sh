#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
if [[ ! -f "$ROOT_DIR/python/runtime/velda-py-runtime.wasm" ]]; then
  "$ROOT_DIR/python/runtime/build-runtime.sh"
fi
exec python3 "$ROOT_DIR/python/velda_sdk/velda_build_py.py" "$@"
