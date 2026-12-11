#!/usr/bin/env bash
set -euo pipefail

# Build a Go Velda Container / Custom Script package using TinyGo (wasm-unknown, zero WASI).
# Usage: build-go.sh <pkg-dir> -o <out.wasm> [--script --headers=ref_mut --body=none] [--initial-memory=1048576]
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PKG_DIR="${1:-}"
shift || true
OUT=""
INIT_MEM="1048576"
SCRIPT_MODE=0
HEADERS="ref_mut"
BODY="none"

while [[ $# -gt 0 ]]; do
  case "$1" in
    -o|--out) OUT="$2"; shift 2 ;;
    --initial-memory=*) INIT_MEM="${1#*=}"; shift ;;
    --script) SCRIPT_MODE=1; shift ;;
    --headers=*) HEADERS="${1#*=}"; shift ;;
    --body=*) BODY="${1#*=}"; shift ;;
    *) shift ;;
  esac
done

if [[ -z "$PKG_DIR" || -z "$OUT" ]]; then
  echo "Usage: $0 <go-pkg-dir> -o <out.wasm> [--script --headers=ref_mut --body=none]" >&2
  exit 2
fi

if ! command -v tinygo >/dev/null 2>&1; then
  echo "error: tinygo is required to compile Go Velda containers (https://tinygo.org)" >&2
  exit 1
fi

ABS_PKG="$(cd "$PKG_DIR" && pwd)"
ABS_OUT="$(mkdir -p "$(dirname "$OUT")" && cd "$(dirname "$OUT")" && pwd)/$(basename "$OUT")"
MOD_DIR="$ABS_PKG"
while [[ "$MOD_DIR" != "/" && ! -f "$MOD_DIR/go.mod" ]]; do
  MOD_DIR="$(dirname "$MOD_DIR")"
done

REL_PKG="./${ABS_PKG#"$MOD_DIR"/}"
[[ "$ABS_PKG" == "$MOD_DIR" ]] && REL_PKG="."

(cd "$MOD_DIR" && tinygo build \
  -target=wasm-unknown \
  -no-debug \
  -opt=z \
  -gc=conservative \
  -scheduler=none \
  -ldflags="-extldflags=--initial-memory=$INIT_MEM" \
  -o "$ABS_OUT" \
  "$REL_PKG")

if [[ "$SCRIPT_MODE" -eq 1 ]]; then
  python3 "$SCRIPT_DIR/append-velda-meta.py" "$ABS_OUT" --headers "$HEADERS" --body "$BODY"
fi

echo "[velda-build-go] $PKG_DIR -> $OUT ($(wc -c < "$ABS_OUT")B)"
