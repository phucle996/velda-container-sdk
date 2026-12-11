#!/usr/bin/env bash
set -euo pipefail

# Build an AssemblyScript Velda Container / Custom Script to bare Wasm MVP (zero WASI).
# Usage: build-as.sh <entry.ts> -o <out.wasm> [--script --headers=ref_mut --body=none]
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
ENTRY="${1:-}"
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

if [[ -z "$ENTRY" || -z "$OUT" ]]; then
  echo "Usage: $0 <entry.ts> -o <out.wasm> [--script --headers=ref_mut --body=none]" >&2
  exit 2
fi

if [[ ! -d "$ROOT_DIR/assemblyscript/node_modules" ]]; then
  (cd "$ROOT_DIR/assemblyscript" && npm install --no-audit --no-fund)
fi

mkdir -p "$(dirname "$OUT")"
"$ROOT_DIR/assemblyscript/node_modules/.bin/asc" "$ENTRY" \
  -o "$OUT" \
  --runtime minimal \
  --optimize \
  --noAssert \
  --use abort= \
  --initialMemory 12 \
  --maximumMemory 12 \
  --disable reference-types \
  --disable simd

if [[ "$SCRIPT_MODE" -eq 1 ]]; then
  python3 "$SCRIPT_DIR/append-velda-meta.py" "$OUT" --headers "$HEADERS" --body "$BODY"
fi

echo "[velda-build-as] $ENTRY -> $OUT ($(wc -c < "$OUT")B)"
