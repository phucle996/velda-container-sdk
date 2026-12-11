#!/usr/bin/env bash
set -euo pipefail

# Build a Zig Velda Container / Custom Script to bare wasm32-freestanding (zero WASI).
# Usage: build-zig.sh <source.zig> -o <out.wasm> [--script --headers=ref_mut --body=none]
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
  echo "Usage: $0 <source.zig> -o <out.wasm> [--script --headers=ref_mut --body=none]" >&2
  exit 2
fi

mkdir -p "$(dirname "$OUT")"
# Provide velda module to the Zig compilation unit seamlessly
zig build-exe \
  -target wasm32-freestanding \
  -mcpu=mvp+sign_ext+nontrapping_fptoint \
  -OReleaseSmall \
  -fno-entry \
  --export-memory \
  -rdynamic \
  --stack 32768 \
  --dep velda \
  -Mroot="$SRC" \
  -Mvelda="$ROOT_DIR/zig/velda.zig" \
  -femit-bin="$OUT"

if [[ "$SCRIPT_MODE" -eq 1 ]]; then
  python3 "$SCRIPT_DIR/append-velda-meta.py" "$OUT" --headers "$HEADERS" --body "$BODY"
fi

echo "[velda-build-zig] $SRC -> $OUT ($(wc -c < "$OUT")B)"
