#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PKPY_VER="${PKPY_VER:-2.2.0}"
CACHE_DIR="${VELDA_ENGINE_CACHE:-/tmp/velda-engines}"
PKPY_DIR="$CACHE_DIR/pocketpy-$PKPY_VER"

if [[ ! -f "$PKPY_DIR/pocketpy.c" ]]; then
  mkdir -p "$PKPY_DIR"
  echo "[velda-py-runtime] Downloading PocketPy v$PKPY_VER..."
  curl -fsSL "https://github.com/pocketpy/pocketpy/releases/download/v$PKPY_VER/pocketpy.h" -o "$PKPY_DIR/pocketpy.h"
  curl -fsSL "https://github.com/pocketpy/pocketpy/releases/download/v$PKPY_VER/pocketpy.c" -o "$PKPY_DIR/pocketpy.c"
fi

echo "[velda-py-runtime] Compiling PocketPy v$PKPY_VER to bare wasm32..."
zig cc -target wasm32-wasi -Oz \
  -mcpu=mvp+sign_ext+nontrapping_fptoint \
  -mexec-model=reactor \
  -std=c11 -D_GNU_SOURCE -D_WASI_EMULATED_PROCESS_CLOCKS -DPK_ENABLE_OS=0 -DPK_ENABLE_THREADS=0 \
  -I"$PKPY_DIR" \
  -c "$SCRIPT_DIR/wasi_stub.c" -o /tmp/velda_py_wasi_stub.o

zig cc -target wasm32-wasi -Oz \
  -mcpu=mvp+sign_ext+nontrapping_fptoint \
  -mexec-model=reactor \
  -std=c11 -D_GNU_SOURCE -D_WASI_EMULATED_PROCESS_CLOCKS -DPK_ENABLE_OS=0 -DPK_ENABLE_THREADS=0 \
  -I"$PKPY_DIR" \
  -c "$SCRIPT_DIR/velda_py_runtime.c" -o /tmp/velda_py_runtime.o

zig cc -target wasm32-wasi -Oz \
  -mcpu=mvp+sign_ext+nontrapping_fptoint \
  -mexec-model=reactor \
  -std=c11 -D_GNU_SOURCE -D_WASI_EMULATED_PROCESS_CLOCKS -DPK_ENABLE_OS=0 -DPK_ENABLE_THREADS=0 \
  -Dexit=velda_py_exit \
  -I"$PKPY_DIR" \
  -ffunction-sections -fdata-sections \
  -c "$PKPY_DIR/pocketpy.c" -o /tmp/velda_pocketpy.o

zig cc -target wasm32-wasi -Oz \
  -mcpu=mvp+sign_ext+nontrapping_fptoint \
  -mexec-model=reactor \
  -Wl,-z,stack-size=65536 \
  -Wl,--initial-memory=8388608 \
  -Wl,--export-memory -Wl,--gc-sections -Wl,--strip-all \
  /tmp/velda_py_wasi_stub.o /tmp/velda_py_runtime.o /tmp/velda_pocketpy.o \
  -o "$SCRIPT_DIR/velda-py-runtime.wasm"

ls -lh "$SCRIPT_DIR/velda-py-runtime.wasm"
