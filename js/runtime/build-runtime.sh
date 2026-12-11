#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
QJS_VER="${QJS_VER:-0.18.0}"
CACHE_DIR="${VELDA_ENGINE_CACHE:-/tmp/velda-engines}"
QJS_DIR="$CACHE_DIR/quickjs-$QJS_VER"

if [[ ! -d "$QJS_DIR" ]]; then
  mkdir -p "$CACHE_DIR"
  echo "[velda-js-runtime] Downloading quickjs-ng v$QJS_VER..."
  curl -fsSL "https://github.com/quickjs-ng/quickjs/archive/refs/tags/v$QJS_VER.tar.gz" \
    | tar -xz -C "$CACHE_DIR"
fi

echo "[velda-js-runtime] Compiling QuickJS-NG v$QJS_VER to bare wasm32..."
zig cc -target wasm32-wasi -Oz \
  -mcpu=mvp+sign_ext+nontrapping_fptoint \
  -mexec-model=reactor \
  -D_GNU_SOURCE -DCONFIG_VERSION="\"$QJS_VER\"" -DJS_STRICT_NAN_BOXING=0 \
  -I"$QJS_DIR" \
  -Wl,-z,stack-size=65536 \
  -Wl,--initial-memory=4194304 \
  -Wl,--export-memory -Wl,--gc-sections -Wl,--strip-all \
  -ffunction-sections -fdata-sections \
  "$SCRIPT_DIR/wasi_stub.c" "$SCRIPT_DIR/velda_js_runtime.c" \
  "$QJS_DIR/quickjs.c" "$QJS_DIR/dtoa.c" "$QJS_DIR/libregexp.c" "$QJS_DIR/libunicode.c" \
  -o "$SCRIPT_DIR/velda-js-runtime.wasm"

ls -lh "$SCRIPT_DIR/velda-js-runtime.wasm"
