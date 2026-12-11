#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
LUA_VER="${LUA_VER:-5.4.7}"
CACHE_DIR="${VELDA_ENGINE_CACHE:-/tmp/velda-engines}"
LUA_DIR="$CACHE_DIR/lua-$LUA_VER/src"

if [[ ! -f "$LUA_DIR/lua.h" ]]; then
  mkdir -p "$CACHE_DIR"
  echo "[velda-lua-runtime] Downloading Lua $LUA_VER..."
  curl -fsSL "https://www.lua.org/ftp/lua-$LUA_VER.tar.gz" | tar -xz -C "$CACHE_DIR"
fi

echo "[velda-lua-runtime] Compiling Lua $LUA_VER to bare wasm32..."
CORE_SRCS=(
  lapi.c lcode.c lctype.c ldebug.c ldo.c ldump.c lfunc.c lgc.c llex.c lmem.c
  lobject.c lopcodes.c lparser.c lstate.c lstring.c ltable.c ltm.c lundump.c
  lvm.c lzio.c lauxlib.c lbaselib.c lstrlib.c ltablib.c lmathlib.c lutf8lib.c
)
SRC_PATHS=()
for f in "${CORE_SRCS[@]}"; do
  SRC_PATHS+=("$LUA_DIR/$f")
done

zig cc -target wasm32-wasi -Oz \
  -mcpu=mvp+sign_ext+nontrapping_fptoint \
  -mexec-model=reactor \
  -Dexit=velda_lua_exit -DLUA_USE_C89 \
  -I"$SCRIPT_DIR/include" -I"$LUA_DIR" \
  -Wl,-z,stack-size=32768 \
  -Wl,--initial-memory=2097152 \
  -Wl,--export-memory -Wl,--gc-sections -Wl,--strip-all \
  -ffunction-sections -fdata-sections \
  "$SCRIPT_DIR/wasi_stub.c" "$SCRIPT_DIR/velda_lua_runtime.c" \
  "${SRC_PATHS[@]}" \
  -o "$SCRIPT_DIR/velda-lua-runtime.wasm"

ls -lh "$SCRIPT_DIR/velda-lua-runtime.wasm"
