#!/usr/bin/env bash
set -euo pipefail

# Build a Rust Velda Container / Custom Script crate to bare wasm32-unknown-unknown.
# Usage: build-rust.sh <crate-dir-or-package> -o <out.wasm>
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
TARGET="${1:-}"
shift || true
OUT=""
while [[ $# -gt 0 ]]; do
  case "$1" in
    -o|--out) OUT="$2"; shift 2 ;;
    *) shift ;;
  esac
done

if [[ -z "$TARGET" || -z "$OUT" ]]; then
  echo "Usage: $0 <package-name|crate-dir> -o <out.wasm>" >&2
  exit 2
fi

if [[ -f "$TARGET/Cargo.toml" ]]; then
  MANIFEST="$TARGET/Cargo.toml"
  PKG="$(python3 -c 'import tomllib,sys; print(tomllib.load(open(sys.argv[1],"rb"))["package"]["name"])' "$MANIFEST")"
  cargo build --manifest-path "$MANIFEST" --target wasm32-unknown-unknown --release
  TARGET_DIR="$(cargo metadata --manifest-path "$MANIFEST" --format-version 1 --no-deps | python3 -c 'import json,sys; print(json.load(sys.stdin)["target_directory"])')"
else
  PKG="$TARGET"
  (cd "$ROOT_DIR" && cargo build -p "$PKG" --target wasm32-unknown-unknown --release)
  TARGET_DIR="$ROOT_DIR/target"
fi

WASM_NAME="${PKG//-/_}.wasm"
SRC="$TARGET_DIR/wasm32-unknown-unknown/release/$WASM_NAME"
mkdir -p "$(dirname "$OUT")"
cp "$SRC" "$OUT"
echo "[velda-build-rust] $PKG -> $OUT ($(wc -c < "$OUT")B)"
