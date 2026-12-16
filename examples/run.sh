#!/usr/bin/env bash
set -e

SRC="${1:?Usage: bash examples/run.sh <source.Uplus>}"
COMPILER="./build/cmake/uplus"
OUT_DIR="out/uplus_run"
mkdir -p "$OUT_DIR"

"$COMPILER" --emit-llvm -o "${OUT_DIR}/prog.ll" "$SRC" > /dev/null
clang -Wno-override-module "${OUT_DIR}/prog.ll" -o "${OUT_DIR}/prog"

# echo "=== Output: $SRC ==="
"${OUT_DIR}/prog"