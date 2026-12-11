#!/usr/bin/env bash
set -euo pipefail

# Build a Java 21 (or Kotlin) Velda Container / Custom Script via TeaVM C backend + zig cc -> bare Wasm MVP.
# Usage: build-java.sh <maven-module-dir> -o <out.wasm> [--script --headers=ref_mut --body=none]
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
MOD_DIR="${1:-}"
shift || true
OUT=""
SCRIPT_MODE=0
HEADERS="ref_mut"
BODY="none"

while [[ $# -gt 0 ]]; do
  case "$1" in
    -o|--out) OUT="$2"; shift 2 ;;
    --script) SCRIPT_MODE=1; shift ;;
    --headers=*) HEADERS="${1#*=}"; shift ;;
    --body=*) BODY="${1#*=}"; shift ;;
    *) shift ;;
  esac
done

if [[ -z "$MOD_DIR" || -z "$OUT" ]]; then
  echo "Usage: $0 <java-module-dir> -o <out.wasm> [--script --headers=ref_mut --body=none]" >&2
  exit 2
fi

ABS_MOD="$(cd "$MOD_DIR" && pwd)"
ABS_OUT="$(mkdir -p "$(dirname "$OUT")" && cd "$(dirname "$OUT")" && pwd)/$(basename "$OUT")"
RT_DIR="$ROOT_DIR/java/runtime"

(cd "$ROOT_DIR/java" && mvn -q -N install && mvn -q -pl velda-sdk install)
(cd "$ABS_MOD" && mvn -q package)

TEAVM_C="$ABS_MOD/target/teavm-c"
if [[ ! -f "$TEAVM_C/all.c" ]]; then
  echo "error: TeaVM C output not found at $TEAVM_C/all.c" >&2
  exit 1
fi

TMP_DIR="$(mktemp -d)"
trap 'rm -rf "$TMP_DIR"' EXIT

zig cc -target wasm32-wasi -Oz \
  -mcpu=mvp+sign_ext+nontrapping_fptoint \
  -mexec-model=reactor \
  -c "$RT_DIR/wasi_stub.c" -o "$TMP_DIR/wasi_stub.o"

zig cc -target wasm32-wasi -Oz \
  -mcpu=mvp+sign_ext+nontrapping_fptoint \
  -mexec-model=reactor \
  -c "$RT_DIR/velda_java_bridge.c" -o "$TMP_DIR/bridge.o"

sed -E '/#include "(fiber|file|log)\.c"/d' "$TEAVM_C/all.c" > "$TMP_DIR/velda_all.c"

zig cc -target wasm32-wasi -Oz \
  -mcpu=mvp+sign_ext+nontrapping_fptoint \
  -mexec-model=reactor \
  -Dmain=teavm_velda_main -Dexit=velda_java_exit \
  -DTEAVM_MEMORY_TRACE=0 -Dchar16_t=uint16_t \
  -Wno-everything \
  -I"$RT_DIR/include" -iquote "$TEAVM_C" \
  -ffunction-sections -fdata-sections \
  -c "$TMP_DIR/velda_all.c" -o "$TMP_DIR/teavm_all.o"

zig cc -target wasm32-wasi -Oz \
  -mcpu=mvp+sign_ext+nontrapping_fptoint \
  -mexec-model=reactor \
  -Wl,-z,stack-size=65536 \
  -Wl,--initial-memory=4194304 \
  -Wl,--export-memory -Wl,--gc-sections -Wl,--strip-all \
  "$TMP_DIR/wasi_stub.o" "$TMP_DIR/bridge.o" "$TMP_DIR/teavm_all.o" \
  -o "$ABS_OUT"

if [[ "$SCRIPT_MODE" -eq 1 ]]; then
  python3 "$SCRIPT_DIR/append-velda-meta.py" "$ABS_OUT" --headers "$HEADERS" --body "$BODY"
fi

echo "[velda-build-java] $MOD_DIR -> $OUT ($(wc -c < "$ABS_OUT")B)"
