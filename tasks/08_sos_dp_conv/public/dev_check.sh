#!/usr/bin/env bash
set -euo pipefail

CXX="${CXX:-clang++}"
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
TMP="$(mktemp -d "${TMPDIR:-/tmp}/consteval_dev_08.XXXXXX")"
trap 'rm -rf "$TMP"' EXIT

echo "[1/2] Building and running dev_verify (ASan/UBSan, -O1 -g)..."
VFLAGS=(-std=c++20 -O1 -g -fno-lto -fsanitize=address,undefined -fno-sanitize-recover=all -I"$SCRIPT_DIR")
"$CXX" "${VFLAGS[@]}" -DTASK_NS=ref -c "$SCRIPT_DIR/ref.cpp" -o "$TMP/v_ref.o"
"$CXX" "${VFLAGS[@]}" -DTASK_NS=cand -c "$SCRIPT_DIR/cand.cpp" -o "$TMP/v_cand.o"
"$CXX" "${VFLAGS[@]}" -c "$SCRIPT_DIR/dev_verify.cpp" -o "$TMP/v_main.o"
"$CXX" "${VFLAGS[@]}" "$TMP/v_main.o" "$TMP/v_ref.o" "$TMP/v_cand.o" -o "$TMP/dev_verify"
"$TMP/dev_verify"

echo "[2/2] Building and running dev_bench (-O3 -DNDEBUG)..."
BFLAGS=(-std=c++20 -O3 -DNDEBUG -fno-lto -I"$SCRIPT_DIR")
"$CXX" "${BFLAGS[@]}" -DTASK_NS=ref -c "$SCRIPT_DIR/ref.cpp" -o "$TMP/b_ref.o"
"$CXX" "${BFLAGS[@]}" -DTASK_NS=cand -c "$SCRIPT_DIR/cand.cpp" -o "$TMP/b_cand.o"
"$CXX" "${BFLAGS[@]}" -c "$SCRIPT_DIR/dev_bench.cpp" -o "$TMP/b_main.o"
"$CXX" "${BFLAGS[@]}" "$TMP/b_main.o" "$TMP/b_ref.o" "$TMP/b_cand.o" -o "$TMP/dev_bench"
"$TMP/dev_bench"
