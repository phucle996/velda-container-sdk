#!/usr/bin/env bash
set -euo pipefail

# Build a C or C++ Velda Container / Custom Script to bare wasm32-freestanding (zero WASI).
# Usage: build-c.sh <source.c|cpp> -o <out.wasm> [--script --headers=ref_mut --body=none]
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
SRC="${1:-}"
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

if [[ -z "$SRC" || -z "$OUT" ]]; then
  echo "Usage: $0 <source.c|cpp> -o <out.wasm> [--script --headers=ref_mut --body=none]" >&2
  exit 2
fi

mkdir -p "$(dirname "$OUT")"
if command -v zig >/dev/null 2>&1; then
  CC=(zig cc)
  [[ "$SRC" == *.cpp || "$SRC" == *.cc ]] && CC=(zig c++)
  "${CC[@]}" -target wasm32-freestanding -Oz \
    -mcpu=mvp+sign_ext+nontrapping_fptoint \
    -I"$ROOT_DIR/c/include" \
    -Wl,--no-entry -Wl,-z,stack-size=32768 -Wl,--export-memory -Wl,--gc-sections -Wl,--strip-all \
    -ffunction-sections -fdata-sections \
    "$SRC" -o "$OUT"
elif command -v clang >/dev/null 2>&1; then
  clang --target=wasm32 -Oz -nostdlib \
    -I"$ROOT_DIR/c/include" \
    -Wl,--no-entry -Wl,-z,stack-size=32768 -Wl,--export-memory -Wl,--gc-sections -Wl,--strip-all \
    "$SRC" -o "$OUT"
else
  echo "error: zig or clang is required to compile C/C++ Velda containers" >&2
  exit 1
fi

if [[ "$SCRIPT_MODE" -eq 1 ]]; then
  python3 "$SCRIPT_DIR/append-velda-meta.py" "$OUT" --headers "$HEADERS" --body "$BODY"
fi

echo "[velda-build-c] $SRC -> $OUT ($(wc -c < "$OUT")B)"
